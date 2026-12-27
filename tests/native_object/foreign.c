#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>

static _Thread_local int local = 7;
static pthread_key_t key;
static atomic_int done;

static void finish(void* p) {
    if (p)
        ++done;
}
__attribute__((constructor)) static void init(void) {
    if (pthread_key_create(&key, finish))
        abort();
}
__attribute__((destructor)) static void fini(void) {
    pthread_key_delete(key);
    write(1, "C cleanup\n", 10);
}

int exchange_value(int n) {
    int old = local;
    local = n;
    if (pthread_setspecific(key, &local))
        abort();
    return old;
}
int finished(void) {
    return done;
}
bool truth(int n) {
    return n == 42;
}
int8_t negative(int n) {
    return n;
}
uint16_t narrow(int n) {
    return n;
}
float mix(float a, double b, float c, int d) {
    return (a + b - c) / d;
}
static int triple(int n) {
    return 3 * n;
}
int (*tripler(void))(int) {
    return triple;
}
struct Table {
    double (*half)(double);
    long (*many)(long, long, long, long, long, long, long, long);
    int (*image)(unsigned, int, int, int, int, int, int, unsigned, unsigned, const void*);
};
static int image(unsigned a, int b, int c, int d, int e, int f, int g, unsigned h, unsigned i, const void* p) {
    return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h + 9 * i + 10 * *(const int*)p;
}
long many(long a, long b, long c, long d, long e, long f, long g, long h);
static double half(double x) {
    return x / 2;
}
void fill(struct Table* t) {
    t->half = half;
    t->many = many;
    t->image = image;
}
long many(long a, long b, long c, long d, long e, long f, long g, long h) {
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8;
}
