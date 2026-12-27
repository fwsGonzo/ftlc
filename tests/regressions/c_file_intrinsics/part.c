#if defined(__x86_64__)
#include <emmintrin.h>
int low_byte_sum(int a, int b) {
    return _mm_cvtsi128_si32(_mm_add_epi8(_mm_set1_epi8((char)a), _mm_set1_epi8((char)b))) & 0xff;
}
#else
int low_byte_sum(int a, int b) { return (a + b) & 0xff; }
#endif
