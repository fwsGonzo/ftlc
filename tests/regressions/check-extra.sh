#!/bin/sh
# Run with a native Apple silicon FTLC build. Set CXX to select another build.
set -eu
cd "$(dirname "$0")"
compiler=${CXX:-ftlc}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
export FTLC_NOCACHE=1

for opt in -O0 -O3; do
    for test in address alias bind constinit context counter dead flags insert neon \
                nested non_temporal optional overload projection shadow tag timezone traits using variable; do
        set --
        if [ "$test" = flags ]; then set -- -fno-exceptions -fno-rtti; fi
        "$compiler" -std=c++23 "$opt" "$@" "$test.cpp" -o "$out/test"
        "$out/test"
        printf '%s %s passed\n' "$opt" "$test"
    done
    if "$compiler" -std=c++23 "$opt" -DUSE_FORWARDER dead.cpp -o "$out/live" >"$out/log" 2>&1; then
        echo 'expected an unresolved live callback' >&2
        exit 1
    fi
    grep -q 'missing(int).*never defined' "$out/log" || { cat "$out/log" >&2; exit 1; }
done
