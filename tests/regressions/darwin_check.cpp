#include <execinfo.h>
#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#include <cstdlib>

int main() {
    if (!pthread_mach_thread_np(pthread_self())) return 1;
    // A null port must fail. This checks the bridge without changing thread policy.
    thread_affinity_policy_data_t policy{};
    if (thread_policy_set(0, THREAD_AFFINITY_POLICY, &policy.affinity_tag,
                          THREAD_AFFINITY_POLICY_COUNT) == KERN_SUCCESS) return 2;
    void* frames[8]{};
    int n = backtrace(frames, 8);
    if (n < 1 || n > 8) return 3;
    char** symbols = backtrace_symbols(frames, n);
    if (!symbols) return 4;
    bool valid = true;
    for (int i = 0; i < n; ++i) valid &= symbols[i] && symbols[i][0];
    std::free(symbols);
    return !valid;
}
