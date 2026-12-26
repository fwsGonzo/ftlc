// Apple Silicon only. The single-threaded shell calls this between cells.
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <string.h>
#include <sys/mman.h>

int evaluate(const void *code, size_t size, void *state, double *result) {
    if (!size || size % 4) return -1;
    void *page = mmap(NULL, size, PROT_READ | PROT_WRITE | PROT_EXEC,
                      MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);
    if (page == MAP_FAILED) return -1;
    pthread_jit_write_protect_np(0);
    memcpy(page, code, size);
    pthread_jit_write_protect_np(1);
    sys_icache_invalidate(page, size);
    *result = ((double (*)(void *))page)(state);
    munmap(page, size);
    return 0;
}
