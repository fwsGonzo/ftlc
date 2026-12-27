#include <atomic>
struct Count {
    alignas(64) constinit static std::atomic<unsigned> n;
};
alignas(64) constinit std::atomic<unsigned> Count::n{0};
int main() { return Count::n.fetch_add(1) != 0 || Count::n.load() != 1; }
