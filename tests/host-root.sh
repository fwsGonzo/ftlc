#!/usr/bin/env bash
# Usage: tests/host-root.sh <ftlc for riscv64-rva23-linux> <libriscv source directory> [build directory to keep]
# The attribute root: libriscv calls the functions of host_root/guest.cpp by name, by address and while another call is
# interrupted, and the program calls them too. Needs cmake, ninja, a C++20 compiler and readelf; builds libriscv first.
set -u
cc=$(realpath "$1") lib=$(realpath "$2") || exit 2
here=$(realpath "$(dirname "$0")")/host_root
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
build=${3:-$tmp/build}; mkdir -p "$build" && build=$(realpath "$build")
export FTLC_NOCACHE=1
{ cmake -G Ninja -S "$here" -B "$build" -DCMAKE_BUILD_TYPE=Release -DLIBRISCV="$lib" && ninja -C "$build"; } > "$tmp/log" 2>&1 \
    || { tail -20 "$tmp/log"; echo "the host does not build"; exit 1; }
cd "$tmp" || exit 2
levels=("-O0" "-O2" "-O3" "-Os" "-O2 -g" "-O2 -fno-omit-frame-pointer" "-O3 -mno-rvv")
for k in "${!levels[@]}"; do
    { "$cc" ${levels[k]} -std=c++23 --host-callable "$here/guest.cpp" -o "g$k" && timeout 60 "$build/host" "g$k"; } > "$k.log" 2>&1 &
done
wait
pass=0 fail=0
ok() { if [ "$2" = 0 ]; then pass=$((pass + 1)); else echo "FAIL $1"; fail=$((fail + 1)); fi; }
for k in "${!levels[@]}"; do
    grep -Eq '^([0-9]+) of \1 right$' "$k.log"; r=$?
    [ $r = 0 ] || tail -12 "$k.log"
    ok "${levels[k]}" $r
done
# instructions: a root does the same work in fewer
awk '{ n[$1] = $2 } END { exit !(n["rooted"] > 0 && n["rooted"] < n["plain"]) }' 1.log; ok "-O2: rooted takes fewer instructions than plain" $?
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
