// Operands of AArch64 inline assembly: registers, immediates, memory (read and written), clobbers and labels.
#if defined(__aarch64__)
typedef unsigned long u64;
typedef unsigned int u32;
static u64 add(u64 a, u64 b) { u64 r; __asm__("add %0, %1, %2" : "=r"(r) : "r"(a), "r"(b)); return r; }
static u32 addw(u32 a, u32 b) { u32 r; __asm__("add %w0, %w1, %w2" : "=r"(r) : "r"(a), "r"(b)); return r; }
static u64 addi(u64 a) { __asm__("add %0, %0, %1" : "+r"(a) : "I"(77)); return a; }
static void two(u64 a, u64 b, u64* x, u64* y) {
    __asm__("mul %0, %2, %3\n\teor %1, %2, %3" : "=&r"(*x), "=&r"(*y) : "r"(a), "r"(b));
}
static u64 swapped(u64 a, u64 b) {
    register u64 p __asm__("x1") = a;
    register u64 q __asm__("x0") = b;
    __asm__("sub %0, %0, %1" : "+r"(p) : "r"(q));
    return p;
}
static u64 load(u64* p) { u64 r; __asm__("ldr %0, %1" : "=r"(r) : "m"(*p)); return r; }
static void store(u64* p, u64 v) { __asm__("str %1, %0" : "=m"(*p) : "r"(v)); }
static void twice(u64* p) { u64 t; __asm__("ldr %0, %1\n\tadd %0, %0, %0\n\tstr %0, %1" : "=&r"(t), "+m"(*p)); }
static u64 callee_saved(u64 a) {
    u64 r;
    __asm__("mov x19, %1\n add x20, x19, #5\n mov %0, x20" : "=r"(r) : "r"(a) : "x19", "x20", "cc");
    return r;
}
static int nonzero(u64 a) {
    __asm__ goto("cbz %0, %l[zero]" : : "r"(a) : : zero);
    return 1;
zero:
    return 0;
}
static u64 sum(u64 n) {
    u64 s = 0;
    __asm__("1: add %0, %0, %1\n subs %1, %1, #1\n b.ne 1b" : "+r"(s), "+r"(n) : : "cc");
    return s;
}
int main(void) {
    u64 a = 11, b = 22, c = 33, x, y, m = 5;
    if (add(3, 4) != 7 || addw(0xffffffffu, 2) != 1 || addi(1) != 78) return 1;
    two(1ul << 40, 3, &x, &y);
    if (x != 3ul << 40 || y != ((1ul << 40) ^ 3)) return 2;
    if (swapped(100, 1) != 99) return 3;
    if (load(&m) != 5) return 4;
    store(&m, 99);
    if (m != 99) return 5;
    twice(&m);
    if (m != 198) return 6;
    if (callee_saved(7) + a != 23 || callee_saved(8) * b != 286 || callee_saved(40) - c != 12) return 7;
    if (nonzero(0) || !nonzero(5) || sum(100) != 5050) return 8;
    return 0;
}
#else
int main(void) { return 0; }
#endif
