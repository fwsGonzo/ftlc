// Only count a call when its native return PC matches the compiler's call site.
// The local trampoline uses BR, which preserves the BL return address.
#include <stdint.h>
static int tracing, traced_version;
static unsigned long long hits;
static uintptr_t observed;
static unsigned previous_words, changed;
static void compare_body(uintptr_t start, unsigned length) {
    static uint32_t previous[65536/4];
    static unsigned saved;
    previous_words=saved;
    unsigned words=length/4;
    changed=0;
    for (unsigned i=0;i<words && i<saved;i++)
        changed+=memcmp(&previous[i],(void*)(start+i*4),4)!=0;
    memcpy(previous,(void*)start,length);
    saved=words;
}
__attribute__((noinline)) static void trace_call(void) {
    uintptr_t ret=(uintptr_t)__builtin_extract_return_addr(__builtin_return_address(0));
    uintptr_t base=(uintptr_t)run;
    if (!site.size || ret!=base+site.at+4) return;
    uint32_t word;
    memcpy(&word,(void *)(ret-4),4);
    if ((word>>26)!=0x25) return;  // AArch64 BL
    if (traced_version!=version) {
        hits=0;
        traced_version=version;
        observed=ret-4;
        compare_body(base+site.start,site.size);
        if (previous_words) printf("%u changed words at shared offsets, %u -> %u words\n",
                                   changed,previous_words,site.size/4);
        printf("FTLC v%d %s [%p, %p) BL %08x at %p, return %p\n",version,site.caller,
            (void*)(base+site.start),(void*)(base+site.start+site.size),word,(void*)observed,(void*)ret);
        fflush(stdout);
    }
    hits++;
}
