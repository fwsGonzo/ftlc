#!/usr/bin/env bash
# Usage: tests/jit/check.sh <ftlc> [compiles]
# Tests of src/jit (docs/jit.md), after tests/bootstrap.sh. Builds the compiler image and the test hosts, then:
# calls and refusals through both kinds of compiler; random signatures against the host compiler's calling
# convention; and in-process compiles (10000, or [compiles]) of the training programs and tests, each result compared
# with a fresh process's: most from four threads at once, 3000 at most from one. CXX: the host's compiler, or g++.
set -u
ftlc=$(realpath "$1") || exit 2
compiles=${2:-10000}
cd "$(dirname "$0")/../.." || exit 2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
export FTLC_NOCACHE=1
cxx="${CXX:-g++} -std=c++17 -Isrc -pthread"
src/jit/build.sh "$ftlc" "$tmp/ftlc-jit.img" > "$tmp/log" 2>&1 || { cat "$tmp/log"; exit 1; }
$cxx -O2 -Wall -Wextra -Werror src/jit/test.cpp -o "$tmp/test" || exit 1
one=$((compiles < 3000 ? compiles : 3000))
abi() { # seed
    python3 tests/jit/abi_fuzz.py "$1" 60 > "$tmp/abi$1.cpp" && $cxx -O1 -w "$tmp/abi$1.cpp" -o "$tmp/abi$1" || return 1
    for o in -O0 -O3; do timeout 120 "$tmp/abi$1" "$ftlc" $o || return 1; done
}
part() { # name, command...
    local name=$1; shift
    if "$@" > "$tmp/$name.out" 2>&1; then echo ok > "$tmp/$name.ok"; fi
}
files=(src/tools/train/*.c src/tools/train/*.cpp tests/ok/*.cpp tests/issues/*.c tests/issues/*.cpp)
part calls timeout 300 "$tmp/test" calls "$ftlc" "$tmp/ftlc-jit.img" &
part soak timeout 1200 "$tmp/test" soak "$ftlc" "$tmp/ftlc-jit.img" $one "${files[@]}" &
part many timeout 1200 "$tmp/test" many "$ftlc" "$tmp/ftlc-jit.img" "$compiles" "${files[@]}" &
seeds="1 2 3 4 5 6 7 8"
for s in $seeds; do
    while [ "$(jobs -rp | wc -l)" -ge $(($(nproc) + 2)) ]; do wait -n; done
    part "abi-$s" abi "$s" &
done
wait
fail=0
for p in calls soak many $(printf 'abi-%s ' $seeds); do
    sed "s/^/$p: /" "$tmp/$p.out" | tail -20
    [ -f "$tmp/$p.ok" ] || { echo "FAIL $p"; fail=1; }
done
[ $fail = 0 ] && echo "jit: passed"
exit $fail
