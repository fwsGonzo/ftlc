#!/usr/bin/env bash
# Builds ftlc for the x86-64 Linux machine it runs on with Clang and a profile measured there: docs/build.md, "With Clang".
# Usage: src/tools/linux_clang.sh <build directory> [<ftlc to start from>]     (default: build/ftlc, else the one on PATH)
# The result is <build directory>/ftlc. It takes some minutes: Clang optimizes all of ftlc as one file, twice.
#   CLANG=clang++-21   the compiler; llvm-profdata of the same version must be beside it or on PATH
#   MARCH=native       the CPU to build for, such as x86-64-v3 for a binary that other machines run too
#   JOBS=8             how many training programs to compile at once
#   TARGET=x64-linux   what the built ftlc compiles for: riscv64-rva23-linux makes a cross compiler
set -euo pipefail
[ $# -ge 1 ] && [ $# -le 2 ] || { sed -n '2,8s/^# \{0,1\}//p' "$0" >&2; exit 2; }
die() { echo "linux_clang.sh: $*" >&2; exit 1; }
top=$(cd "$(dirname "$0")/../.." && pwd)
[ "$(uname -sm)" = "Linux x86_64" ] || die "this script is for x86-64 Linux"

first=${2:-}
if [ -z "$first" ]; then
    if [ -x "$top/build/ftlc" ]; then first=$top/build/ftlc; else first=$(command -v ftlc) || die "no ftlc to start from"; fi
fi
first=$(realpath "$first")
clang=${CLANG:-$(command -v clang++-21 || command -v clang++ || true)}
clang=$(command -v "$clang") || die "no clang++ (set CLANG)"
version=$("$clang" -dumpversion | cut -d. -f1)
[ "$version" -ge 18 ] || die "$clang is Clang $version; ftlc needs 18 or later"
profdata=$(dirname "$(realpath "$clang")")/llvm-profdata
[ -x "$profdata" ] || profdata=$(command -v "llvm-profdata-$version") || die "no llvm-profdata for Clang $version"
march=${MARCH:-native} jobs=${JOBS:-8} target=${TARGET:-x64-linux}
case $target in
    x64-linux) defines="" ;;
    riscv64-rva23-linux) defines="-DFTL_ARCH_RISCV64 -DFTL_OS_LINUX" ;;
    *) die "TARGET is x64-linux or riscv64-rva23-linux" ;;
esac

mkdir -p "$1"; cd "$1"; out=$PWD
# Everything is made in here, so that a build directory with other files in it stays as it was.
work=$out/clang-work
rm -rf "$work"; mkdir -p "$work"/{gen,rtmemo,raw}; cd "$work"
export FTLC_NOCACHE=1
unset FTLC_CACHE FTLC_PROFILE FTLC_RTMEMO_RECORD
step() { echo "[${SECONDS} s] $*"; }

step "1/5 ftlc with ftlc, and its cache of precompiled runtime code"
own="-std=c++23 -O3 -w $defines -I$top/src -Igen"
"$first" -std=c++23 -O3 -w "$top/src/tools/mkembed.cpp" -o mkembed
(cd "$top" && "$work/mkembed" src "$work/gen" $target)
"$first" $own "$top/src/tools/mkimage.cpp" -o mkimage
(cd "$top" && "$work/mkimage" "$work/gen/libimage.bin" "$work/gen/libimage_embed.cpp")
"$first" $own "$top/src/unity.cpp" -static -o stage1
n=0
for f in "$top"/src/tools/train/*.c "$top"/src/tools/train/*.cpp; do
    # (some have x86's intrinsics)
    if [ $target != x64-linux ] && ! ./stage1 -w -fsyntax-only "$f" 2> /dev/null; then continue; fi
    for o in -O0 -O3; do
        n=$((n + 1)); mkdir rtmemo/$n; printf '%s\0%s\0%s\0' $n $o "$f"
    done
done > jobs
memo=
if [ $target = x64-linux ]; then
    (cd rtmemo && xargs -0 -P "$jobs" -n 3 sh -c 'FTLC_RTMEMO_RECORD="$PWD/$0" ../stage1 -w "$1" "$2" -o /dev/null' < ../jobs)
    ./mkembed --rtmemo rtmemo gen
    memo=-DFTLC_RTMEMO_IMAGE=$(sha256sum gen/rtmemo.inc | cut -c1-64)
fi
itself="$own $memo $top/src/unity.cpp -static"
[ $target = x64-linux ] || itself="$itself -fsigned-char"
if [ $target = x64-linux ]; then ./stage1 $itself -o stage2; else mv stage1 stage2; fi

step "2/5 parse ftlc with Clang"
# -ffp-contract=off: constants are folded with the arithmetic the source states.
# ftlc's operator delete reads a header in front of the object: -fno-assume-sane-operator-new keeps Clang from taking that
# for a read of nothing.
"$clang" -std=c++23 -O2 -w -march=$march -ffp-contract=off -fno-math-errno -fno-assume-sane-operator-new \
    -fno-stack-protector $defines $memo -I"$top/src" -Igen -Xclang -disable-llvm-passes -emit-llvm -c "$top/src/unity.cpp" -o ftlc.bc
build="$clang -O2 -w -march=$march -ffp-contract=off -c ftlc.bc"

step "3/5 an instrumented ftlc (minutes)"
$build -fprofile-generate -o counted.o
"$clang" counted.o -static -fprofile-generate -o counted

step "4/5 the profile"
# FTLC_PROFILE makes ftlc leave through exit(), which writes the profile.
export FTLC_PROFILE=/dev/null
xargs -0 -P "$jobs" -n 3 sh -c 'LLVM_PROFILE_FILE=raw/$0.profraw ./counted -w "$1" "$2" -o /dev/null' < jobs
LLVM_PROFILE_FILE=raw/itself.profraw ./counted $itself -o counted-out
unset FTLC_PROFILE
"$profdata" merge -o ftlc.profdata raw/*.profraw

step "5/5 the fast ftlc (minutes)"
# Inline less where code is not hot, and place blocks for fewer jumps.
$build -fprofile-use=ftlc.profdata -mllvm -profile-summary-cutoff-hot=950000 -mllvm -inlinehint-threshold=100 \
    -mllvm -enable-ext-tsp-block-placement -o fast.o
"$clang" fast.o -static -o fast

# Its programs are not the bytes that stage2 writes: Clang evaluates the arguments of a call from the left, ftlc from the
# right, and some calls in the optimizer make an instruction in each argument. So compile ftlc with it: that ftlc must
# write the bytes that stage2 does.
if [ $target = x64-linux ]; then
    ./fast $itself -o through
    ./through $itself -o again
    cmp again stage2 || die "the ftlc that Clang built does not compile ftlc correctly"
    checked="checked: the ftlc it compiles is right"
elif qemu=$(command -v qemu-riscv64-static || command -v qemu-riscv64); then
    ./fast $itself -o through
    ./stage2 $itself -o straight
    "$qemu" ./through $itself -o again
    cmp again straight || die "the ftlc that Clang built does not compile ftlc correctly"
    checked="checked: the ftlc it compiles is right"
else
    checked="not checked: that needs qemu-riscv64"
fi
mv fast "$out/ftlc"
step "built $out/ftlc ($checked). Its parts are in $work"
