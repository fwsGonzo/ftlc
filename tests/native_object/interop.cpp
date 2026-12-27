#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vulkan/vulkan.h>

extern "C" {
int exchange_value(int);
int finished();
bool truth(int);
signed char negative(int);
unsigned short narrow(int);
float mix(float, double, float, int);
long many(long, long, long, long, long, long, long, long);
int (*tripler())(int);
struct Table {
    double (*half)(double);
    long (*many)(long, long, long, long, long, long, long, long);
    int (*image)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
};
void fill(Table*);
}

struct Cleanup {
    ~Cleanup() { std::puts("C++ cleanup"); }
} cleanup;
std::atomic<int> ready, done;
struct Local {
    int value = 19;
    ~Local() { ++done; }
};
thread_local Local local;

int main(int argc, char**) {
    if (!truth(42) || truth(77) || negative(255) != -1 || narrow(0x12345) != 0x2345)
        return 1;
    if (mix(4, 0.5, 1.5f, 2) != 1.5f || many(1, 2, 3, 4, 5, 6, 7, 8) != 204)
        return 2;
    Table table;
    fill(&table);
    if (tripler()(14) != 42 || table.half(3) != 1.5)
        return 6;
    int ten = 10;
    if (table.many(1, 2, 3, 4, 5, 6, 7, 8) != 204 || table.image(1, 2, 3, 4, 5, 6, 7, 8, 9, &ten) != 385)
        return 8;
    if (exchange_value(88) != 7)
        return 3;
    local.value = -1;
    constexpr int n = 4;
    for (int round = 1; round <= 4; ++round) {
        ready = 0;
        std::thread workers[n];
        std::thread::id ids[n];
        for (int i = 0; i < n; ++i) {
            workers[i] = std::thread([i, &ids] {
                ids[i] = std::this_thread::get_id();
                if (local.value != 19 || exchange_value(42 + i) != 7)
                    std::abort();
                local.value = i;
                ++ready;
                while (ready < n)
                    std::this_thread::yield();
                uint32_t version = 0;
                if (vkEnumerateInstanceVersion(&version) || version < VK_API_VERSION_1_3)
                    std::abort();
                if (exchange_value(0) != 42 + i || local.value != i)
                    std::abort();
            });
        }
        for (int i = 0; i < n; ++i) {
            auto id = workers[i].get_id();
            workers[i].join();
            if (id != ids[i] || id == std::this_thread::get_id())
                return 4;
        }
        if (local.value != -1 || exchange_value(88) != 88 || done != n * round || finished() != n * round)
            return 5;
    }
    if (argc > 1)
        std::exit(7);
}
