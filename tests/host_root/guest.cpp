#include <cstdio>
#include <cstring>
#include <stdexcept>
#define PUBLIC extern "C" __attribute__((used, retain))
#define ROOT extern "C" __attribute__((root, used, retain))
struct Result { bool a, b; int n; };
struct Pair { double x; int y; };
// A host call, which the host may answer by calling in again.
[[gnu::noinline]] static long host(long a, long b) {
  register long a0 asm("a0") = a; register long a1 asm("a1") = b; register long a7 asm("a7") = 500;
  asm volatile("ecall" : "+r"(a0) : "r"(a1), "r"(a7) : "memory"); return a0;
}
#define WORK \
  long s = 0, v[12]; double d = f; \
  for (int i = 0; i < 12; i++) v[i] = host(x + i, y) + z; \
  long p = v[0], q = v[1], r = v[2], t = v[3], u = v[4], w = v[5], k = v[6], l = v[7], m = v[8], n = v[9], o = v[10], j = v[11]; \
  for (int i = 0; i < 3; i++) { s += host(p ^ i, q); p += r; q += t; r ^= u; t += w; u += k; w ^= l; k += m; l += n; m ^= o; n += j; o += p; j ^= q; d = d * 1.5 + p; } \
  res.a = s & 1; res.b = true; res.n = int(d); return s + p + q + r + t + u + w + k + l + m + n + o + j;
PUBLIC long plain(int x, int y, int z, Result& res, float f) { WORK }
ROOT long rooted(int x, int y, int z, Result& res, float f) { WORK }
ROOT int leaf(int x) { return x * 3 + 1; }
ROOT double fp(double a, float b) { return a * b; }
ROOT void nothing() {}
ROOT long strings(const char* s, const Result& r) { return long(strlen(s)) * 1000 + r.n; }
ROOT Pair pair(double x, int y) { return {x * 2, y + 1}; }
ROOT long many(long a, long b, long c, long d, long e, long f, long g, long h, long i, long j) { host(1, 2); return a + 2*b + 3*c + 4*d + 5*e + 6*f + 7*g + 8*h + 9*i + 10*j; }
ROOT long aligned(long x) { alignas(64) volatile char b[256]; b[x & 255] = 7; host(long(&b[0]) & 63, 0); return (long(&b[0]) & 63) * 1000 + b[x & 255]; }
ROOT long big(long x) { volatile char b[20000]; for (int i = 0; i < 20000; i += 512) b[i] = char(x); host(x, x); return b[19968 / 512 * 512] + b[0]; }
// Called by the program too, directly and by its address: these calls must get their registers back.
ROOT long shared(long x) { long a = host(x, 1), b = host(x, 2), c = host(x, 3); return a * 3 + b * 5 + c * 7; }
PUBLIC long calls_shared(long x) { long a = host(x, 9), b = host(x, 8), c = host(x, 7); long s = shared(x) + shared(x + 1); return s + a * 11 + b * 13 + c * 17; }
ROOT long by_address(long x) { return host(x, 4) * host(x, 5) + x; }
long (*volatile ptr)(long) = by_address;
PUBLIC long calls_address(long x) { long a = host(x, 9), b = host(x, 8), c = host(x, 7); long s = ptr(x) + ptr(x + 1); return s + a * 11 + b * 13 + c * 17; }
PUBLIC long address_of() { return long(ptr); }
// early return and a path with a frame
ROOT long early(long x) { if (x < 10) return -x; char b[64]; snprintf(b, sizeof b, "%ld-%ld", x, host(x, 0)); return long(strlen(b)); }
ROOT long catches(long x) { try { if (host(x, 0) > 5) throw std::runtime_error("no"); return 1; } catch (const std::exception& e) { return 100 + long(strlen(e.what())); } }
// The host calls in while an exception is on its way out.
struct Calls { ~Calls() { host(-1, 77); } };
ROOT long unwinds(long x) { try { Calls c; if (x) throw 42; return 0; } catch (int v) { return v; } }
ROOT long rec(long x) { return x < 2 ? x : rec(x - 1) + rec(x - 2); }
int main() { puts("main"); return 0; }
