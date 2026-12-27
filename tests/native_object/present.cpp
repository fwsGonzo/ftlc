#include <vulkan/vulkan.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <thread>

#define CHECK(test)                                                                                                \
    do {                                                                                                           \
        if (!(test)) {                                                                                             \
            std::fprintf(stderr, "line %d failed: %s. %s\n", __LINE__, #test, SDL_GetError());                     \
            std::exit(1);                                                                                          \
        }                                                                                                          \
    } while (0)
#define VK(test)                                                                                                   \
    do {                                                                                                           \
        VkResult rc = (test);                                                                                      \
        if (rc != VK_SUCCESS) {                                                                                    \
            std::fprintf(stderr, "line %d: %s returned %d\n", __LINE__, #test, int(rc));                           \
            std::exit(1);                                                                                          \
        }                                                                                                          \
    } while (0)

alignas(4) constexpr unsigned char vs[] = {
#embed "vert.spv"
};
alignas(4) constexpr unsigned char fs[] = {
#embed "frag.spv"
};

int main(int argc, char** argv) {
    const unsigned frames = argc > 1 ? std::atoi(argv[1]) : 4;
    CHECK(SDL_Init(SDL_INIT_VIDEO));
    auto* win = SDL_CreateWindow("Hydrogen native link test", 960, 540, SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN);
    CHECK(win);
    VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    ici.ppEnabledExtensionNames = SDL_Vulkan_GetInstanceExtensions(&ici.enabledExtensionCount);
    CHECK(ici.ppEnabledExtensionNames);
    VkInstance instance;
    VK(vkCreateInstance(&ici, nullptr, &instance));
    VkSurfaceKHR surface;
    CHECK(SDL_Vulkan_CreateSurface(win, instance, nullptr, &surface));
    uint32_t n = 0;
    VK(vkEnumeratePhysicalDevices(instance, &n, nullptr));
    std::vector<VkPhysicalDevice> gpus(n);
    VK(vkEnumeratePhysicalDevices(instance, &n, gpus.data()));
    VkPhysicalDevice gpu = nullptr;
    uint32_t q = 0;
    for (auto g : gpus) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(g, &props);
        VkBool32 supported = 0;
        VK(vkGetPhysicalDeviceSurfaceSupportKHR(g, q, surface, &supported));
        if (!supported)
            continue;
        gpu = g;
        std::fprintf(stderr, "%s, %s\n", SDL_GetCurrentVideoDriver(), props.deviceName);
        break;
    }
    CHECK(gpu);
    float priority = 1;
    VkDeviceQueueCreateInfo qi = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = q;
    qi.queueCount = 1;
    qi.pQueuePriorities = &priority;
    VkPhysicalDeviceDynamicRenderingFeatures dyn = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
    dyn.dynamicRendering = VK_TRUE;
    VkDeviceCreateInfo di = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    const char* ext = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    di.pNext = &dyn;
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = 1;
    di.ppEnabledExtensionNames = &ext;
    VkDevice device;
    VK(vkCreateDevice(gpu, &di, nullptr, &device));
    VkQueue queue;
    vkGetDeviceQueue(device, q, 0, &queue);
    VkSurfaceCapabilitiesKHR caps;
    VK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu, surface, &caps));
    VkExtent2D size = caps.currentExtent;
    if (size.width == UINT32_MAX)
        size = {960, 540};
    auto fmt = VK_FORMAT_B8G8R8A8_UNORM;
    VkSwapchainCreateInfoKHR sci = {VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    sci.surface = surface;
    sci.minImageCount = caps.minImageCount;
    sci.imageFormat = fmt;
    sci.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    sci.imageExtent = size;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_MAILBOX_KHR;
    sci.clipped = VK_FALSE;
    VkSwapchainKHR chain;
    VK(vkCreateSwapchainKHR(device, &sci, nullptr, &chain));
    VK(vkGetSwapchainImagesKHR(device, chain, &n, nullptr));
    std::fprintf(stderr, "%ux%u, %u swapchain images\n", size.width, size.height, n);
    std::vector<VkImage> images(n);
    VK(vkGetSwapchainImagesKHR(device, chain, &n, images.data()));
    std::vector<VkImageView> views(n);
    VkImageSubresourceRange range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    std::vector<VkSemaphore> complete(n);
    VkSemaphoreCreateInfo si = {VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (unsigned i = 0; i < n; ++i) {
        VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = images[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = fmt;
        vi.subresourceRange = range;
        VK(vkCreateImageView(device, &vi, nullptr, &views[i]));
        VK(vkCreateSemaphore(device, &si, nullptr, &complete[i]));
    }
    VkSemaphore available;
    VK(vkCreateSemaphore(device, &si, nullptr, &available));
    const size_t bytes = size.width * size.height * 4;
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = bytes;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer buffer;
    VK(vkCreateBuffer(device, &bi, nullptr, &buffer));
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(device, buffer, &mr);
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
    uint32_t type = 0, required = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    while (type < mp.memoryTypeCount &&
           (!(mr.memoryTypeBits & (1u << type)) || (mp.memoryTypes[type].propertyFlags & required) != required))
        ++type;
    CHECK(type < mp.memoryTypeCount);
    VkMemoryAllocateInfo ma = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ma.allocationSize = mr.size;
    ma.memoryTypeIndex = type;
    VkDeviceMemory memory;
    VK(vkAllocateMemory(device, &ma, nullptr, &memory));
    VK(vkBindBufferMemory(device, buffer, memory, 0));
    void* pixels;
    VK(vkMapMemory(device, memory, 0, bytes, 0, &pixels));
    VkPushConstantRange push = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12};
    VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    li.pushConstantRangeCount = 1;
    li.pPushConstantRanges = &push;
    VkPipelineLayout layout;
    VK(vkCreatePipelineLayout(device, &li, nullptr, &layout));
    VkPipelineShaderStageCreateInfo stages[2] = {};
    for (unsigned i = 0; i < 2; ++i) {
        VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = i ? sizeof fs : sizeof vs;
        mi.pCode = reinterpret_cast<const uint32_t*>(i ? fs : vs);
        stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].pName = "main";
        VK(vkCreateShaderModule(device, &mi, nullptr, &stages[i].module));
    }
    VkPipelineVertexInputStateCreateInfo vin = {VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia = {VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkViewport viewport = {0, 0, float(size.width), float(size.height), 0, 1};
    VkRect2D area = {{0, 0}, size};
    VkPipelineViewportStateCreateInfo vp = {VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    vp.pViewports = &viewport;
    vp.pScissors = &area;
    VkPipelineRasterizationStateCreateInfo rs = {VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms = {VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ca = {};
    ca.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo cb = {VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ca;
    VkPipelineRenderingCreateInfo ri = {VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &fmt;
    VkGraphicsPipelineCreateInfo ci = {VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    ci.pNext = &ri;
    ci.stageCount = 2;
    ci.pStages = stages;
    ci.pVertexInputState = &vin;
    ci.pInputAssemblyState = &ia;
    ci.pViewportState = &vp;
    ci.pRasterizationState = &rs;
    ci.pMultisampleState = &ms;
    ci.pColorBlendState = &cb;
    ci.layout = layout;
    VkPipeline pipeline;
    std::thread compile([&] { VK(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline)); });
    VkCommandPoolCreateInfo pci = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex = q;
    VkCommandPool pool;
    VK(vkCreateCommandPool(device, &pci, nullptr, &pool));
    VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    ai.commandPool = pool;
    ai.commandBufferCount = 1;
    VkCommandBuffer cmd;
    VK(vkAllocateCommandBuffers(device, &ai, &cmd));
    compile.join();
    for (unsigned f = 0; f < frames; f++) {
        SDL_PumpEvents();
        uint32_t i;
        VK(vkAcquireNextImageKHR(device, chain, 2000000000, available, VK_NULL_HANDLE, &i));
        VK(vkResetCommandPool(device, pool, 0));
        VkCommandBufferBeginInfo begin = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        VK(vkBeginCommandBuffer(cmd, &begin));
        VkImageMemoryBarrier b = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = images[i];
        b.subresourceRange = range;
        b.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        b.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkRenderingAttachmentInfo att = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        att.imageView = views[i];
        att.imageLayout = b.newLayout;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        VkRenderingInfo render = {VK_STRUCTURE_TYPE_RENDERING_INFO};
        render.renderArea = area;
        render.layerCount = 1;
        render.colorAttachmentCount = 1;
        render.pColorAttachments = &att;
        vkCmdBeginRendering(cmd, &render);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        float values[] = {float(size.width), float(size.height), float(f) / float(frames)};
        vkCmdPushConstants(cmd, layout, push.stageFlags, 0, sizeof values, values);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        b.oldLayout = b.newLayout;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        b.srcAccessMask = b.dstAccessMask;
        b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                             0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy copy = {};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {size.width, size.height, 1};
        vkCmdCopyImageToBuffer(cmd, images[i], b.newLayout, buffer, 1, &copy);
        b.oldLayout = b.newLayout;
        b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        b.srcAccessMask = b.dstAccessMask;
        b.dstAccessMask = 0;
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        mb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, nullptr,
                             1, &b);
        VK(vkEndCommandBuffer(cmd));
        VkSubmitInfo sub = {VK_STRUCTURE_TYPE_SUBMIT_INFO};
        VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        sub.waitSemaphoreCount = 1;
        sub.pWaitSemaphores = &available;
        sub.pWaitDstStageMask = &stage;
        sub.commandBufferCount = 1;
        sub.pCommandBuffers = &cmd;
        sub.signalSemaphoreCount = 1;
        sub.pSignalSemaphores = &complete[i];
        VK(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
        VkPresentInfoKHR pi = {VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        pi.waitSemaphoreCount = 1;
        pi.pWaitSemaphores = &complete[i];
        pi.swapchainCount = 1;
        pi.pSwapchains = &chain;
        pi.pImageIndices = &i;
        VK(vkQueuePresentKHR(queue, &pi));
        VK(vkQueueWaitIdle(queue));
        if (argc > 2)
            CHECK(std::fwrite(pixels, 1, bytes, stdout) == bytes);
        const auto* p = static_cast<const unsigned char*>(pixels);
        CHECK(p[(size.height / 2 * size.width + size.width / 2) * 4] > p[0] + 20);
    }
    vkDestroyCommandPool(device, pool, nullptr);
    vkDestroyPipeline(device, pipeline, nullptr);
    for (auto s : stages)
        vkDestroyShaderModule(device, s.module, nullptr);
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkUnmapMemory(device, memory);
    vkDestroyBuffer(device, buffer, nullptr);
    vkFreeMemory(device, memory, nullptr);
    vkDestroySemaphore(device, available, nullptr);
    for (unsigned i = 0; i < n; ++i) {
        vkDestroySemaphore(device, complete[i], nullptr);
        vkDestroyImageView(device, views[i], nullptr);
    }
    vkDestroySwapchainKHR(device, chain, nullptr);
    vkDestroyDevice(device, nullptr);
    SDL_Vulkan_DestroySurface(instance, surface, nullptr);
    vkDestroyInstance(instance, nullptr);
    SDL_DestroyWindow(win);
    SDL_Quit();
    std::fprintf(stderr, "Verified %u frames\n", frames);
}
