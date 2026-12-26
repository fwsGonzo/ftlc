#include <mach/thread_act.h>
#include <mach/thread_policy.h>
#include <pthread.h>
int main() {
    return pthread_mach_thread_np(pthread_self()) == 0;
}
