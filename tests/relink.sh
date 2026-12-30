#!/usr/bin/env bash
# Usage: tests/relink.sh <ftlc> [dir...]: links that go on from the parsed files of the last one (src/driver/relink.cpp).
# For each file of each program in tests/multi: change it twice. The second link has to go on from the first one's
# files, and write the bytes of a link from the start. So does the third, from the copy that the second leaves. The program has to do what it does after the first link of all,
# which keeps the order of the files. Then other changes, without and with a build cache, and when the link before left a near copy.
set -u
cc=$(realpath "$1") || exit 2; shift
here=$(realpath "$(dirname "$0")")
unset ${!FTLC_@}
# What else can change. Each case: a change, and how the link after it has to go on: "read only" the changed files,
# "read again" all of them, or "-": it may start over.
near_copy() {   # after a link that said that it has one made: waits for it
    [ "${2:-0}" = 0 ] && grep -q 'a near copy is made' "$1" || return 1
    local sock   # (not the one that an earlier link had made)
    for _ in $(seq 300); do sock=$(ls "$tmp"/run/ftlc/*.near.sock 2> /dev/null); [ -S "$sock" ] && ! [ "$1" -nt "$sock" ] && return; sleep 0.01; done
    echo "FAIL ${n:-$name}: a near copy is not made"
}
# With "+verify", each result that is kept from the link before (src/ir/kept.h) is made again, and has to be the same.
if [ "${relink_one:-}" ] && [[ $1 = *+verify ]]; then export FTLC_CACHE_VERIFY=1; set -- "${1%+verify}"; v=" verify"; fi
if [ "${relink_one:-}" ] && [[ $1 = cases* ]]; then
    tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
    mkdir -m 700 "$tmp/run" "$tmp/p" && cd "$tmp/p" || exit 2
    export XDG_RUNTIME_DIR=$tmp/run FTLC_RELINK=test
    [[ $1 != *+cache* ]] || export FTLC_CACHE=1 FTLC_CACHE_DIR=$tmp/cache
    mkdir lib
    cat > both.h <<< $'#pragma once\n#include <vector>\n#ifdef EXTRA\ninline int extra() { return 100; }\n#else\ninline int extra() { return 1; }\n#endif\nstruct V { std::vector<int> v; int sum() const { int s = 0; for (int x : v) s += x; return s; } };'
    cat > late.h <<< $'#pragma once\ninline const char* late() { return "late 0"; }\ntemplate <class T> T twice(T x) { return x * 2; }'
    cat > unused.h <<< $'#pragma once\ninline int unused() { return 77; }'
    cat > one.h <<< $'#define ONE 1\nint c_two(int);'
    cat > a.cpp <<< $'#include "both.h"\n#include <cstdio>\nint b(int); int c(int); extern "C" int d(int);\nint main() { V v{{1, 2, 3}}; std::printf("%d %d %d %d %s\\n", v.sum() + extra(), b(1), c(2), d(3), "shared"); }'
    cat > b.cpp <<< $'#include "both.h"\n#include "late.h"\n#include <cstdio>\nstatic int counted = __COUNTER__;\nint b(int x) { V v{{x, 4}}; std::puts(late()); std::puts("shared"); std::puts(SAID); return twice(v.sum()) + counted * GIVEN; }'
    cat > c.cpp <<< $'#include "late.h"\n#include "both.h"\n#include <cstdio>\nint in_archive(int);\nint c(int x) { std::puts(late()); return twice(x) + in_archive(x) + __LINE__ + GIVEN; }'
    cat > d.c <<< $'#include "one.h"\n#include <stdio.h>\nint d(int class) { puts("c " "d"); return class + ONE; }'
    cat > e.cpp <<< $'#include "both.h"\nint e(int x) { return x + extra(); }'
    cat > lib/m1.cpp <<< $'int in_archive(int x) { return x + 40; }'
    cat > lib/m2.cpp <<< $'int also_in_archive(int x) { return x + 50; }'
    build() { for f; do "$cc" -w -O2 -DGIVEN=3 -DSAID='"given"' -c "$f" -o "$(basename "${f%.*}").o" || exit 1; done; }
    archive() { build lib/m1.cpp lib/m2.cpp; rm -f lib.a; "$cc" ar rcs lib.a m1.o m2.o 2> /dev/null || ar rcs lib.a m1.o m2.o; }
    link() { "$cc" -w a.o e.o b.o c.o d.o lib.a -o out > "$1" 2>&1; }
    build a.cpp b.cpp c.cpp d.c e.cpp; archive; link log
    # (b, c and d come last from now on)
    for f in b.cpp c.cpp; do echo "int seen_$RANDOM;" >> $f; done; echo "/* */" >> d.c; build b.cpp c.cpp d.c; link log
    check() {   # name, how
        link log; rc=$?; cp out resumed 2> /dev/null; near_copy log $rc
        if [ "$2" != - ] && ! grep -q "$2" log; then echo "FAIL $n: $1: not '$2': $(grep relink: log | head -2 | tr '\n' ' ')"; fi
        rm -rf "$tmp/run/ftlc/"*.sock; rm -rf "$tmp/cache"; "$cc" -w a.o e.o b.o c.o d.o lib.a -o out > log2 2>&1; rc2=$?
        timeout 10 ./out > ran 2>&1; timeout 10 ./resumed > ran2 2>&1
        if [ $rc != $rc2 ]; then echo "FAIL $n: $1: status $rc and $rc2 ($(head -2 log | tr '\n' ' '))"
        elif [ $rc = 0 ] && ! cmp -s ran ran2; then echo "FAIL $n: $1: the program does something else"
        elif [ $rc = 0 ] && ! cmp -s out resumed; then echo "FAIL $n: $1: other bytes"
        else echo "ok $n: $1"; fi
        build b.cpp c.cpp d.c; echo "int again_$RANDOM;" >> b.cpp; build b.cpp; link log   # a copy that stays
        local c=${n% verify}; near=${c#*+near}; [ "$near" = "$c" ] && return   # and a near one, before b.cpp or c.cpp
        echo "int near_$RANDOM;" >> $near.cpp; build $near.cpp; link log; rc=$?
        near_copy log $rc || [ $near = b ] || [ $rc != 0 ] || echo "FAIL $n: $1: no near copy: $(grep relink: log | head -2 | tr '\n' ' ')"
    }
    n=$1${v:-}
    sed -i 's/late 0/late 1/' late.h; build b.cpp c.cpp; check "a header of the last files" "read only"
    echo 'inline int later(int x) { return x * 3; }' >> late.h; sed -i 's/twice(v/later(v/' b.cpp; build b.cpp c.cpp; check "a header with a new function" "read only"
    sed -i 's/ONE 1/ONE 5/' one.h; build d.c; check "a header of a C file" "read only"
    sed -i 's/class + ONE/class * ONE + sizeof(class)/' d.c; build d.c; check "a C file" "read only"
    sed -i '1i #define EXTRA' b.cpp; build b.cpp; check "a macro that a header tests" -
    sed -i '1d' b.cpp; build b.cpp; check "and without it" -
    sed -i '1i #include "unused.h"' b.cpp; sed -i 's/return later/return unused() + later/' b.cpp; build b.cpp; check "a header that no file had" -
    sed -i '1i #include <map>' b.cpp; echo 'int m() { std::map<int, int> m{{1, 2}}; return m[1]; } int m_ = m();' >> b.cpp; build b.cpp; check "a library header that no file had" -
    echo 'int t(int x) { try { if (x > 3) throw x; } catch (int y) { return y; } return 0; } int t_ = t(5);' >> c.cpp; build c.cpp; check "exceptions" -
    echo 'int also_in_archive(int); int al = also_in_archive(3);' >> c.cpp; build c.cpp; check "another member of an archive" -
    echo 'int x\' >> b.cpp; echo 'yz = 3; const char* split = "a\' >> b.cpp; echo 'b";' >> b.cpp; build b.cpp; check "a line that goes on inside a word" "read only"
    sed -i 's/x + 40/x + 41/' lib/m1.cpp; archive; check "a member of an archive" -
    sed -i 's/x + extra/x * extra/' e.cpp; build e.cpp; check "a file that is not among the last" -
    echo 'int nowhere(int); int nw = nowhere(1);' >> b.cpp; build b.cpp; check "a name that nothing defines" -
    if [ "$1${v:-}" = cases+cache ]; then
        sed -i '/nowhere/d; $d' b.cpp; build b.cpp; link log; cp out was; echo 'int q = 1;' >> b.cpp; build b.cpp; link log
        sed -i '$d' b.cpp; build b.cpp; link log
        if grep -q 'went on' log; then echo "FAIL $n: a link that was done before ran again"; elif cmp -s out was; then echo "ok $n: a link that was done before"; else echo "FAIL $n: a link that was done before: other bytes"; fi
    fi
    exit 0
fi
if [ "${relink_one:-}" ]; then
    tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
    cp -r "$1" "$tmp/p" && mkdir -m 700 "$tmp/run" && cd "$tmp/p" || exit 2
    export XDG_RUNTIME_DIR=$tmp/run FTLC_RELINK=test
    name=$(basename "$1")${v:-}
    flags=$(cat flags 2>/dev/null)
    files=$(ls *.cpp *.c 2>/dev/null)
    for f in $files; do "$cc" -w $flags -c "$f" 2> /dev/null || { echo "skip $name: $f"; exit 0; }; done
    "$cc" -w $flags *.o -o out > log 2>&1 || { echo "skip $name: link"; exit 0; }
    run() { timeout 10 ./out > "$1" 2>&1 < /dev/null; echo "status $?" >> "$1"; }
    run ran
    # Third links go on from a near copy only when other files can change too: half of all files can.
    k=0; for f in $files $files; do k=$((k + 1)); echo "int relink_filler_$k;" > filler_$k.cc; "$cc" -w $flags -c filler_$k.cc || exit 1; done
    for f in $files; do cp "$f" "$tmp/was"; echo "/* */" >> "$f"; "$cc" -w $flags -c "$f"; cp "$tmp/was" "$f"; done
    "$cc" -w $flags *.o -o out > log 2>&1
    for f in $files; do
      for last in 2 3; do
        o=${f%.*}.o; cp "$f" "$tmp/was"; "$cc" -w $flags *.o -o out > log 2>&1
        for k in $(seq $last); do
            printf '\nint relink_probe_%s(int x) { static const char* s = "probe %s"; return x + s[x]; }\n' $k $k >> "$f"
            "$cc" -w $flags -c "$f" 2> log || { echo "skip $name: $f changed"; continue 3; }
            "$cc" -w $flags *.o -o out > log$k 2>&1; rc=$?
            near_copy log$k $rc
        done
        [ $last = 2 ] || cp log$last log2
        if ! grep -q 'went on' log2; then echo "FAIL $name $f: not used ($(grep relink: log2 | head -1))"
        else
            cp out resumed 2>/dev/null; rm -rf "$tmp/run/ftlc/"*.sock
            "$cc" -w $flags *.o -o out > log3 2>&1; rc3=$?
            grep -v '^ftlc: relink' log2 > a; grep -v '^ftlc: relink' log3 > b
            if [ $rc != $rc3 ] || ! cmp -s a b; then echo "FAIL $name $f: status $rc and $rc3, or other messages"
            elif [ $rc = 0 ] && ! { run ran2; cmp -s ran ran2; }; then echo "FAIL $name $f: the program does something else"
            elif [ -z "${v:-}" ] && grep -q 'kept results: cleanup of 0 functions of [1-9]' log2; then echo "FAIL $name $f: no kept results"
            elif cmp -s out resumed; then echo "ok $name $f $last$(grep -q near log2 && echo " near")$(grep -q 'cleanup of [1-9]' log2 && echo " kept")$(grep -q 'read only' log2 || echo " (all read again: $(grep relink: log2 | head -1))")"; else echo "FAIL $name $f: other bytes"; fi
        fi
        cp "$tmp/was" "$f"; "$cc" -w $flags -c "$f"
      done
    done
    exit 0
fi
[ $# -gt 0 ] || { set -- cases cases+cache cases+nearb cases+nearc cases+cache+nearc "$here"/multi/*/; set -- "$@" "${@/%/+verify}"; }
log=$(mktemp); trap 'rm -f "$log"' EXIT
relink_one=1 xargs -d '\n' -P "$((($(nproc) + 3) / 4))" -n 1 "$0" "$cc" < <(printf '%s\n' "$@") > "$log" 2>&1
grep -v '^ok' "$log"
echo "$(grep -c '^ok.* 3 near' "$log") of $(grep -c '^ok.* 3\b' "$log") third links went on from a near copy, $(grep -c '^ok.* kept' "$log") used kept results"
echo "$(grep -c '^ok' "$log") passed, $(grep -c '^FAIL' "$log") failed, $(grep -c '^skip' "$log") skipped"
! grep -qv '^ok\|^skip' "$log"
