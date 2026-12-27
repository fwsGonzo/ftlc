#!/bin/sh
# Run with a compiler built for a64-macos on Apple Silicon.
set -eu
ftlc=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/leaf.cpp" <<'CPP'
extern "C" double margin(double price, double cost) {
    return price > 0 ? (price - cost) * 100 / price : 0;
}
CPP
"$ftlc" --emit-function=margin -O3 "$tmp/leaf.cpp" -o "$tmp/leaf.bin"
test -s "$tmp/leaf.bin"
test ! -x "$tmp/leaf.bin"
cat > "$tmp/leaf.s" <<ASM
.text
.p2align 2
.globl _margin
_margin:
.incbin "$tmp/leaf.bin"
ASM
cat > "$tmp/check.c" <<'C'
extern double margin(double, double);
int main(void) { return margin(80, 20) != 75 || margin(0, 1) != 0; }
C
clang "$tmp/check.c" "$tmp/leaf.s" -o "$tmp/check"
"$tmp/check"

reject() {
    if "$ftlc" --emit-function="$1" "$tmp/leaf.cpp" -o "$tmp/bad.bin" 2>"$tmp/log"; then
        echo "unexpected success for $1" >&2
        exit 1
    fi
    grep -Fq -- "$2" "$tmp/log" || { cat "$tmp/log" >&2; exit 1; }
    test ! -e "$tmp/bad.bin"
}
reject absent "no emitted function"
cat > "$tmp/leaf.cpp" <<'CPP'
volatile int bias = 7;
extern "C" int data_ref(int n) { return n + bias; }
__attribute__((noinline)) int helper(int n) { return n * 3; }
extern "C" int call_ref(int n) { return helper(n) + 1; }
CPP
reject data_ref "data relocation"
reject call_ref "call relocation"

cat > "$tmp/leaf.cpp" <<'CPP'
int scale(int x) { return x + 1; }
double scale(double x) { return x * 2; }
CPP
reject scale "ambiguous function"
echo 'int main() { return 0; }' > "$tmp/leaf.cpp"
reject main "expects source without main"
"$ftlc" "$tmp/leaf.cpp" -o "$tmp/app"
"$tmp/app"
