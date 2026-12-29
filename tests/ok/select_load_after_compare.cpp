// A select that loads one of its values after the compare must not change the flags on the way: with a constant 0 as
// the index of the load, x86-64 zeroed the index register with xor between cmp and cmov.
typedef unsigned long U;
[[gnu::noinline]] static void test_reg(long* __restrict o, const long* __restrict a, const long* __restrict b, int n, long k) {
    for (int i = 0; i < n; i++)
        if (a[i] > k) o[i] = long(U(~k != (b[i] ^ b[i]) ? k : b[i]) << 8);
}
[[gnu::noinline]] static void not_equal(U* o, const U* a, const U* b, int n, U k) {
    for (int i = 0; i < n; i++)
        o[i] = (b[i] != b[i] ? 23 : a[i]) * (a[i] >= a[i] ? a[i] : k) != (k * 54) >> 30 ? b[i] : a[i];
}
[[gnu::noinline]] static void sign(long* __restrict o, const long* __restrict a, const long* __restrict b, int n, long k) {
    for (int i = 0; i < n; i++)
        o[i] = (long(U(a[i]) - U(a[i])) >> 4) > ((81 < b[i] ? 81 : b[i]) ^ (k != b[i] ? k : 31)) ? a[i] : k;
}
int main() {
    volatile long k = 5;
    long o = 0, a = 100, b = 77;
    test_reg(&o, &a, &b, 1, k);
    if (o != 5 << 8) return 1;
    U uo = 0, ua = 100, ub = 77;
    not_equal(&uo, &ua, &ub, 1, U(k));
    if (uo != 77) return 2;
    sign(&o, &a, &b, 1, k);
    if (o != 5) return 3;
    b = -77;
    sign(&o, &a, &b, 1, k);
    return o == 100 ? 0 : 4;
}
