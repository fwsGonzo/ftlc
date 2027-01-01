#!/usr/bin/env bash
# Usage: tests/host-dyncall.sh <ftlc for riscv64-rva23-linux> <libriscv source directory> [build directory to keep]
# The attribute dyncall: the programs of host_dyncall call libriscv's host with inline instructions and through the
# functions' addresses. Needs cmake, ninja and a C++20 compiler; builds libriscv first. CMAKE_ARGS, for example
# "-DRISCV_ASMJIT=ON -DRISCV_BINARY_TRANSLATION=ON", adds options of libriscv: with these the programs run translated too.
set -u
cc=$(realpath "$1") lib=$(realpath "$2") || exit 2
here=$(realpath "$(dirname "$0")")/host_dyncall
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
build=${3:-$tmp/build}; mkdir -p "$build" && build=$(realpath "$build")
export FTLC_NOCACHE=1
{ cmake -G Ninja -S "$here" -B "$build" -DCMAKE_BUILD_TYPE=Release -DLIBRISCV="$lib" ${CMAKE_ARGS:-} && ninja -C "$build"; } > "$tmp/log" 2>&1 \
    || { tail -20 "$tmp/log"; echo "the host does not build"; exit 1; }
cd "$tmp" || exit 2
levels=("-O0" "-O1" "-O2" "-O3" "-Os" "-O0 -g" "-O2 -g" "-O2 -fno-omit-frame-pointer" "-O3 -mno-rvv")
for k in "${!levels[@]}"; do
    { "$cc" ${levels[k]} --host-callable "$here/guest.cpp" "$here/other.c" -o "g$k" && timeout 60 "$build/host" "g$k"; } > "$k.log" 2>&1 &
done
wait
pass=0 fail=0
ok() { if [ "$2" = 0 ]; then pass=$((pass + 1)); else echo "FAIL $1"; fail=$((fail + 1)); fi; }
for k in "${!levels[@]}"; do
    grep -Eq '^([0-9]+) of \1 right$' "$k.log" && ! grep -q FAIL "$k.log"; r=$?
    [ $r = 0 ] || tail -12 "$k.log"
    ok "${levels[k]}" $r
done
# objects, compiled one by one
{ "$cc" -O2 --host-callable -c "$here/guest.cpp" -o guest.o && "$cc" -O2 --host-callable -c "$here/other.c" -o other.o \
    && "$cc" -O2 --host-callable guest.o other.o -o objects && "$build/host" objects; } > objects.log 2>&1; r=$?
[ $r = 0 ] || tail -12 objects.log
ok "-c" $r
awk '{ n[$1] = $2 } END { exit !(n["i_leaf"] > 0 && n["i_leaf"] + 3 < n["a_leaf"] && n["i_ints"] < n["a_ints"]) }' 2.log; ok "-O2: inline dyncalls take fewer instructions" $?
awk '$1 == "keep" { n = $2 } END { exit !(n > 0 && n <= 3) }' 2.log; ok "-O2: an integer dyncall leaves fa0 alone" $?
# errors
reject() {   # name, text of the error, source
    echo "$3" > e.cpp
    "$cc" --host-callable e.cpp -o e > e.log 2>&1; [ $? = 1 ] && grep -qF "$2" e.log; r=$?
    [ $r = 0 ] || cat e.log
    ok "$1" $r
}
main=' int main() { f(1); }'
reject "no index" "takes the index" "extern \"C\" __attribute__((dyncall)) void f(int);$main"
reject "a large index" "from 0 to 4095" "extern \"C\" __attribute__((dyncall(4096))) void f(int);$main"
reject "two indices" "with 1 and with 2" "extern \"C\" __attribute__((dyncall(1))) void f(int); extern \"C\" __attribute__((dyncall(2))) void f(int);$main"
reject "a body" "also a body" "extern \"C\" __attribute__((dyncall(1))) void f(int) {}$main"
reject "variable arguments" "variable arguments" "extern \"C\" __attribute__((dyncall(1))) void f(int, ...);$main"
reject "a class by value" "class by value" "struct S { int a, b; }; extern \"C\" __attribute__((dyncall(1))) void f(S); int main() { f({1, 2}); }"
reject "too many arguments" "more arguments than registers" "extern \"C\" __attribute__((dyncall(1))) void g(int, int, int, int, int, int, int, int, int); void f(int x) { g(x, x, x, x, x, x, x, x, x); }$main"
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
