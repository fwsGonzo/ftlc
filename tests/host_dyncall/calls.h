// The host's functions: 0 to 13. What a call gives back is a hash of its index and arguments (host.cpp).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
struct two { const char* p; unsigned long n; };
struct cell { int x, z; };
struct big { long v[3]; };
struct mixed { long n; double d; };
struct vec { float x, y; };
struct tagged { int n; float f; };
extern __attribute__((dyncall(0))) void h_void(int);
extern __attribute__((dyncall(1))) int h_int(int, unsigned);
extern __attribute__((dyncall(2))) long h_eight(long, long, long, long, long, long, long, long);
extern __attribute__((dyncall(3))) float h_float(float, double, int);
extern __attribute__((dyncall(4))) double h_fps(double, double, double, double, double, double, double, double, long);
extern __attribute__((dyncall(5))) struct two h_two(const char*, unsigned long);
extern __attribute__((dyncall(6))) struct cell h_cell(int);
extern __attribute__((dyncall(7))) struct big h_big(int);
extern __attribute__((__dyncall__(8))) long h_fill(long*, int);
extern __attribute__((dyncall(10))) struct mixed h_mixed(int);
extern __attribute__((dyncall(11))) struct vec h_vec(int);
extern __attribute__((dyncall(12))) float h_one(int);
extern __attribute__((dyncall(13))) struct tagged h_tagged(int);
extern __attribute__((dyncall(4095))) long h_none();
#ifdef __cplusplus
}
#endif
