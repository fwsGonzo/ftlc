#include <signal.h>
#include <sys/ucontext.h>
static volatile sig_atomic_t seen;
void record(int, siginfo_t*, void* context) {
    auto c = static_cast<ucontext_t*>(context);
    seen = __darwin_arm_thread_state64_get_pc(c->uc_mcontext->__ss) != 0;
}
int main() {
    struct sigaction a{};
    sigemptyset(&a.sa_mask);
    a.sa_sigaction = record;
    a.sa_flags = SA_SIGINFO;
    if (sigaction(SIGUSR1, &a, nullptr) || raise(SIGUSR1))
        return 1;
    return !seen;
}
