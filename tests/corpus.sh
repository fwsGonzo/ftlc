#!/usr/bin/env bash
# Usage: tests/corpus.sh <ftlc>
# Every program of tests/corpus (*.c, cxx/*.cpp) must print its .expected at -O0 and -O2, on x86-64 Linux. A file a+b.cpp is
# another file of the program a.cpp. A first line "// flags: <flags>" adds flags, "// c23" sets -std=c23.
# The expected output is what GCC and Clang agree on (tests/expect.sh writes it), never FTLC's own.
# corpus/known-failures.txt names the programs that fail; one of them that passes is a failure too: take it off the list.
set -u
[ $# -eq 1 ] || { echo "usage: tests/corpus.sh <ftlc>" >&2; exit 2; }
cc=$(realpath "$1") || exit 2
cd "$(dirname "$0")/corpus" || exit 2
export FTLC_NOCACHE=1
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/cxx"
one() { # program, level: writes "ok", or what went wrong, to $tmp/<program><level>, and the log beside it
    local f=$1 o=$2 b=${1%.*} out="$tmp/$1$2" std= flags code
    flags=$(sed -n '1s,^// flags: ,,p' "$f")
    [ "$(head -1 "$f")" != "// c23" ] || std=-std=c23
    if ! timeout 60 "$cc" $o $std -w -I. $flags "$f" $(ls "$b"+*.cpp 2>/dev/null) -o "$out.exe" -lm -lpthread > "$out.log" 2>&1
    then echo "does not compile" > "$out"; return; fi
    { timeout 30 "$out.exe" < /dev/null > "$out.txt"; } 2> /dev/null; code=$?
    rm -f "$out.exe"
    if cmp -s "$out.txt" "$b.expected"; then echo ok > "$out"
    else diff -a "$out.txt" "$b.expected" > "$out.log"; echo "other output (exit code $code)" > "$out"; fi
}
programs=$(ls *.c cxx/*.cpp | grep -vF +)
for f in $programs; do
    for o in -O0 -O2; do
        while [ "$(jobs -rp | wc -l)" -ge "$(nproc)" ]; do wait -n; done
        one "$f" $o &
    done
done 2> /dev/null
wait
pass=0 fail=0 known=0
for f in $programs; do
    listed=0; ! grep -q "^$f:" known-failures.txt || listed=1
    for o in -O0 -O2; do
        r=$(cat "$tmp/$f$o" 2>/dev/null || echo "no result")
        if [ "$r" = ok ] && [ $listed = 1 ]; then echo "FAIL $f $o: passes, but is in known-failures.txt"; fail=$((fail + 1))
        elif [ "$r" = ok ]; then pass=$((pass + 1))
        elif [ $listed = 1 ]; then known=$((known + 1))
        else echo "FAIL $f $o: $r"; head -8 "$tmp/$f$o.log" | cut -c1-300 | sed 's/^/    /'; fail=$((fail + 1)); fi
    done
done
echo "$pass passed, $known known failures, $fail failed"
[ $fail -eq 0 ]
