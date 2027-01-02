#include <atomic>
#include <chrono>
#include <thread>
// The initializers that run at once when two threads come to the same static: 2 if nothing locks it.
struct Meet {
    explicit Meet(std::atomic<int>& in) {
        ++in;
        for (int i = 0; i < 200 && in < 2; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
};
template <class F> int at_once(F f) {
    std::atomic<int> in{0};
    std::thread a([&] { f(in); }), b([&] { f(in); });
    a.join(), b.join();
    return in;
}
