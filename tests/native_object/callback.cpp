#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstring>
extern "C" __attribute__((import_name("vkGetInstanceProcAddr"))) void* proc(VkInstance, const char*);
extern "C" __attribute__((export_name("h2_debug"))) VkBool32 debug(VkDebugUtilsMessageSeverityFlagBitsEXT,
                                                                   VkDebugUtilsMessageTypeFlagsEXT,
                                                                   const VkDebugUtilsMessengerCallbackDataEXT* msg,
                                                                   void* data) {
    if (msg->pMessage && !std::strcmp("FTLC extension call", msg->pMessage))
        ++*static_cast<int*>(data);
    return VK_FALSE;
}
int main() {
    VkApplicationInfo info{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    info.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &info;
    const char* extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    ci.enabledExtensionCount = 1;
    ci.ppEnabledExtensionNames = &extension;
    VkInstance instance;
    if (vkCreateInstance(&ci, nullptr, &instance) != VK_SUCCESS)
        return 3;
    auto submit =
        reinterpret_cast<PFN_vkSubmitDebugUtilsMessageEXT>(proc(instance, "vkSubmitDebugUtilsMessageEXT"));
    auto create =
        reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(proc(instance, "vkCreateDebugUtilsMessengerEXT"));
    auto destroy =
        reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(proc(instance, "vkDestroyDebugUtilsMessengerEXT"));
    if (!submit || !create || !destroy)
        return 4;
    int calls = 0;
    VkDebugUtilsMessengerCreateInfoEXT di{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
    di.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT;
    di.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
    di.pfnUserCallback = reinterpret_cast<PFN_vkDebugUtilsMessengerCallbackEXT>(dlsym(nullptr, "h2_debug"));
    if (!di.pfnUserCallback)
        return 5;
    di.pUserData = &calls;
    VkDebugUtilsMessengerEXT messenger;
    if (create(instance, &di, nullptr, &messenger) != VK_SUCCESS)
        return 6;
    VkDebugUtilsMessengerCallbackDataEXT message{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CALLBACK_DATA_EXT};
    message.pMessage = "FTLC extension call";
    submit(instance, VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT, VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT,
           &message);
    destroy(instance, messenger, nullptr);
    vkDestroyInstance(instance, nullptr);
    std::printf("VK_EXT_debug_utils received %d callback\n", calls);
    return calls != 1;
}
