#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// One class for each way the ABI passes them.
typedef struct { uint64_t count, max; } Counters;       // two integer registers
typedef struct { float x, y, z; } Vec3;                 // two SSE registers
typedef struct { double at; int id; } Mixed;            // one of each
typedef struct { int8_t a, b, c; } Small;               // part of a register
typedef struct { long v[5]; } Large;                    // memory

extern int shared_count;                                // variables of C's
extern const char* const shared_names[];
extern const Vec3 shared_corner;
void count_shared(void);
int call_named(int v);                                  // calls named_twice, that the program exports
int named_twice(int v);
extern __attribute__((weak)) void nowhere(int);         // defined by nobody

typedef Counters (*Block)(void* cpu, uint64_t count, uint64_t max, uint64_t pc);
typedef struct {
    uint8_t (*load)(void* cpu, uint64_t at);
    void (*store)(void* cpu, uint64_t at, uint8_t v);
    float (*root)(float);
    int8_t (*negate)(int8_t);
    void (**calls)(void* cpu);
    void* (*fill)(void*, int, size_t);
} Api;
typedef struct {
    Vec3 (*scale)(Vec3, float);
    Mixed (*mixed)(Mixed, long, long, long, long, long, Mixed);
    Small (*small)(Small);
    Large (*large)(Large, int);
    const int* (*pick)(const int*, const int*, bool);
    long double (*wide)(long double, int);
    long (*many)(long, long, long, long, long, long, long, long, long, long, long, long, long, long, long, long, long,
                 double, double, double, double, double, double, double, double, double);
} Shapes;

Block translate(const Api*);
void shapes(Shapes*);
long check_shapes(const Shapes*);                       // calls each, and says how many are right
Vec3 add(Vec3, Vec3);
Large make_large(long);
int sum(int n, int (*f)(void*, int), void* data);
int on_thread(int (*f)(int), int);
int (*echo(int (*f)(int)))(int);
int same_twice(int);
#ifdef __cplusplus
}
#endif
