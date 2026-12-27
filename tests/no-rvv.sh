#!/usr/bin/env bash
# Usage: tests/no-rvv.sh <ftlc for riscv64-rva23-linux>: programs built with -mno-rvv run on a CPU without vectors,
# where a vector instruction ends them with SIGILL. Needs qemu-riscv64.
set -u
cc=$(realpath "$1") || exit 2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 2
export FTLC_NOCACHE=1
run() { timeout 60 qemu-riscv64 -cpu rv64,v=false,zba=true,zbb=true,zbs=true,zcb=true,zfa=true,zicond=true "$@"; }
pass=0 fail=0
check() { if [ "$2" = "$3" ]; then pass=$((pass + 1)); else echo "FAIL $1: expected '$3', got '$2'"; fail=$((fail + 1)); fi; }
cat > copy.c <<'C'
struct S { unsigned char b[151]; };
struct M { unsigned char b[47]; };
void copy_large(struct S* d, const struct S* s) { *d = *s; }
void copy_small(struct M* d, const struct M* s) { *d = *s; }
C
cat > main.c <<'C'
#include <stdio.h>
#include <string.h>
struct S { unsigned char b[151]; };
struct M { unsigned char b[47]; };
void copy_large(struct S* d, const struct S* s);
void copy_small(struct M* d, const struct M* s);
static unsigned char a[200], b[200], want[200];
static void fill(void) { for (int i = 0; i < 200; i++) a[i] = want[i] = (unsigned char)(i * 5 + 3), b[i] = 9; }
static int copied(int to, int from, int n) {
    for (int i = 0; i < 200; i++) if (b[i] != (i >= to && i < to + n ? a[from + i - to] : 9)) return 0;
    return 1;
}
__attribute__((noinline)) static void axpy(float* restrict x, const float* restrict y, int n) {
    for (int i = 0; i < n; i++) x[i] += 2 * y[i];
}
int main(void) {
    void* (*volatile move)(void*, const void*, size_t) = memmove;
    void* (*volatile copy)(void*, const void*, size_t) = memcpy;
    void* (*volatile set)(void*, int, size_t) = memset;
    for (int n = 0; n < 50; n++)
        for (int d = 0; d < 20; d++)
            for (int s = 0; s < 20; s++) {
                fill();
                if (copy(b + d, a + s, (size_t)n) != b + d || !copied(d, s, n)) return 1;
                for (int i = 0; i < n; i++) want[d + i] = a[s + i];
                if (move(a + d, a + s, (size_t)n) != a + d) return 2;
                for (int i = 0; i < 200; i++) if (a[i] != want[i]) return 3;
                if (set(a + d, 0x1A5, (size_t)n) != a + d) return 4;
                for (int i = 0; i < 200; i++) if (a[i] != (i >= d && i < d + n ? 0xA5 : want[i])) return 5;
            }
    fill(), copy_large((struct S*)(b + 1), (const struct S*)(a + 3));
    if (!copied(1, 3, 151)) return 6;
    fill(), copy_small((struct M*)(b + 1), (const struct M*)(a + 3));
    if (!copied(1, 3, 47)) return 7;
    static float x[101], y[101];
    for (int i = 0; i < 101; i++) y[i] = (float)i;
    axpy(x, y, 101);
    for (int i = 0; i < 101; i++) if (x[i] != (float)(2 * i)) return 8;
    puts("ok");
}
C
for o in -O0 -O3; do
    "$cc" $o -mno-rvv main.c copy.c -o a.out; check "$o" "$(run ./a.out 2>&1)" ok
    # One object compiled with it is enough, wherever it stands.
    "$cc" $o -c -mno-rvv copy.c -o copy.o; "$cc" $o -c main.c -o main.o
    "$cc" main.o copy.o -o a.out; check "$o object" "$(run ./a.out 2>&1)" ok
    "$cc" $o -mno-rvv -mrvv main.c copy.c -o a.out; run ./a.out > log 2>&1; check "$o -mrvv" $? 132
done
if command -v riscv64-linux-gnu-objdump > log; then   # -S needs it
    printf 'void add(int* p, long n) { for (long i = 0; i < n; i++) p[i] += 7; }\nint a[99];\nint main(int c, char** v) { add(a, 98 + c); return a[98] - 7; }\n' > loop.c
    "$cc" -O3 -S loop.c -o loop.s; check "loop with vectors" "$(grep -c 'vadd\.v' loop.s | sed 's/[1-9][0-9]*/some/')" some
    "$cc" -O3 -mno-rvv -S loop.c -o loop.s; check "loop without" "$(grep -cE '^\s+v[a-z0-9.]+\s' loop.s)" 0
fi
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
