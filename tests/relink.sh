#!/usr/bin/env bash
# Usage: tests/relink.sh <ftlc> [dir...]: links that go on from the parsed files of the last one (src/driver/relink.cpp).
# For each file of each program in tests/multi: change it twice. The second link has to go on from the first one's
# files, and write the bytes of a link from the start. The program has to do what it does after the first link of all,
# which keeps the order of the files.
set -u
cc=$(realpath "$1") || exit 2; shift
here=$(realpath "$(dirname "$0")")
unset ${!FTLC_@}
if [ "${relink_one:-}" ]; then
    tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
    cp -r "$1" "$tmp/p" && mkdir -m 700 "$tmp/run" && cd "$tmp/p" || exit 2
    export XDG_RUNTIME_DIR=$tmp/run FTLC_RELINK=test
    name=$(basename "$1")
    flags=$(cat flags 2>/dev/null)
    files=$(ls *.cpp *.c 2>/dev/null)
    for f in $files; do "$cc" -w $flags -c "$f" 2> /dev/null || { echo "skip $name: $f"; exit 0; }; done
    "$cc" -w $flags *.o -o out > log 2>&1 || { echo "skip $name: link"; exit 0; }
    run() { timeout 10 ./out > "$1" 2>&1 < /dev/null; echo "status $?" >> "$1"; }
    run ran
    for f in $files; do
        o=${f%.*}.o; cp "$f" "$tmp/was"; "$cc" -w $flags *.o -o out > log 2>&1
        for k in 1 2; do
            printf '\nint relink_probe_%s(int x) { static const char* s = "probe %s"; return x + s[x]; }\n' $k $k >> "$f"
            "$cc" -w $flags -c "$f" 2> log || { echo "skip $name: $f changed"; continue 2; }
            "$cc" -w $flags *.o -o out > log$k 2>&1; rc=$?
        done
        if ! grep -q 'went on' log2; then echo "FAIL $name $f: not used ($(grep relink: log2 | head -1))"
        else
            cp out resumed 2>/dev/null; rm -rf "$tmp/run/ftlc/"*.sock
            "$cc" -w $flags *.o -o out > log3 2>&1; rc3=$?
            grep -v '^ftlc: relink' log2 > a; grep -v '^ftlc: relink' log3 > b
            if [ $rc != $rc3 ] || ! cmp -s a b; then echo "FAIL $name $f: status $rc and $rc3, or other messages"
            elif [ $rc = 0 ] && ! { run ran2; cmp -s ran ran2; }; then echo "FAIL $name $f: the program does something else"
            elif cmp -s out resumed; then echo "ok $name $f"; else echo "FAIL $name $f: other bytes"; fi
        fi
        cp "$tmp/was" "$f"; "$cc" -w $flags -c "$f"
    done
    exit 0
fi
[ $# -gt 0 ] || set -- "$here"/multi/*/
log=$(mktemp); trap 'rm -f "$log"' EXIT
relink_one=1 xargs -d '\n' -P "$((($(nproc) + 3) / 4))" -n 1 "$0" "$cc" < <(printf '%s\n' "$@") > "$log" 2>&1
grep -v '^ok' "$log"
echo "$(grep -c '^ok' "$log") passed, $(grep -c '^FAIL' "$log") failed, $(grep -c '^skip' "$log") skipped"
! grep -qv '^ok\|^skip' "$log"
