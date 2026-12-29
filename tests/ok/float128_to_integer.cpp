// A _Float128 turned into an integer is cut off, not rounded, also where the rounding modes have other numbers (RISC-V).
int main() {
    volatile _Float128 a = 2.75f128, b = -2.75f128, half = 2.5f128;
    if (int(a) != 2 || int(b) != -2 || long(half) != 2 || (unsigned long)(a) != 2) return 1;
    if (__builtin_truncf128(a) != 2 || __builtin_truncf128(b) != -2) return 2;
    if (__builtin_roundf128(a) != 3 || __builtin_roundf128(half) != 3 || __builtin_roundf128(b) != -3) return 3;
}
