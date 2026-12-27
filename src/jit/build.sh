#!/usr/bin/env bash
# Usage: src/jit/build.sh [ftlc] [output]
# Builds the compiler as a JIT image, which FtlcJit::Compiler::in_process loads (docs/jit.md). Run it after a build of
# FTLC: it uses the files the build left in build/gen. Defaults: build/ftlc, build/ftlc-jit.img.
set -euo pipefail
cd "$(dirname "$0")/../.."
ftlc=${1:-build/ftlc} out=${2:-build/ftlc-jit.img}
[ -f build/gen/libimage_embed.cpp ] || { echo "$0: build ftlc first (docs/build.md)" >&2; exit 1; }
memo=()
[ -f build/gen/rtmemo.inc ] && memo=("-DFTLC_RTMEMO_IMAGE=$(sha256sum build/gen/rtmemo.inc | cut -c1-64)")
"$ftlc" -std=c++23 -O3 -DFTLC_SELF "${memo[@]}" -Isrc -Ibuild/gen src/unity.cpp \
    --emit=jit-image -Wl,--export=main -o "$out"
echo "built $out"
