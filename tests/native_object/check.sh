#!/usr/bin/env bash
# Tests --native-object: calls into C libraries, function pointers both ways, threads, callbacks and Vulkan.
# Usage: tests/native_object/check.sh [compiler]   (default: build/stage1)
# Needs a C compiler. The Vulkan tests need its headers, loader and a 1.3 driver; the last one SDL3, glslc and a display.
set -euo pipefail
compiler=$(realpath "${1:-$(dirname "$0")/../../build/stage1}")
cd "$(dirname "$0")"
ulimit -c 0
export FTLC_NOCACHE=1
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

has() { [ -e "/usr/include/$1" ]; }
# Isolate SDK headers from glibc's copies of FTLC's standard headers.
mkdir "$out/include"
for sdk in SDL3 vulkan vk_video; do
    if has "$sdk"; then ln -s "/usr/include/$sdk" "$out/include/$sdk"; fi
done
cc -O2 -shared -fPIC -pthread foreign.c -o "$out/libforeign.so"
printf 'C++ cleanup\nC cleanup\n' > "$out/expected.log"
build() { "$compiler" --native-object "${@:2}" -isystem "$out/include" -I"$out" "$level" "$1.cpp" -o "$out/$1.o"; }
vulkan=() skipped=()
if has vulkan/vulkan.h; then vulkan=(-lvulkan); else skipped+=(vulkan); fi
if has SDL3/SDL.h && command -v glslc > /dev/null; then
    glslc --target-env=vulkan1.3 test.vert -o "$out/vert.spv"
    glslc --target-env=vulkan1.3 test.frag -o "$out/frag.spv"
else
    skipped+=(present)
fi

for level in -O0 -O3; do
    build pointers -Wl,--export=named_twice
    for o in -O0 -O2; do
        cc $o -c pointers.c -o "$out/pointers_c.o"
        cc -no-pie -pthread "$out/pointers.o" "$out/pointers_c.o" -o "$out/pointers"
        timeout -k 1 10 "$out/pointers"
    done
    if [ ${#vulkan[@]} -gt 0 ]; then
        build interop
        cc -no-pie -pthread "$out/interop.o" -L"$out" -lforeign -Wl,-rpath,"$out" "${vulkan[@]}" -o "$out/interop"
        timeout -k 1 10 "$out/interop" > "$out/cleanup.log"
        cmp "$out/expected.log" "$out/cleanup.log"
        rc=0
        timeout -k 1 10 "$out/interop" exit > "$out/cleanup.log" || rc=$?
        test "$rc" = 7
        cmp "$out/expected.log" "$out/cleanup.log"

        build callback
        cc -no-pie -Wl,--export-dynamic-symbol=h2_debug "$out/callback.o" "${vulkan[@]}" -ldl -o "$out/callback"
        timeout -k 1 10 "$out/callback"
    fi
    if [ -e "$out/frag.spv" ]; then
        build present
        cc -no-pie -pthread "$out/present.o" -lSDL3 "${vulkan[@]}" -o "$out/present"
        timeout -k 1 30 "$out/present" 4 raw > "$out/$level.bgra"
        test -s "$out/$level.bgra"
    fi
done
# An archive member that only a template's explicit instance needs is linked, not imported.
printf 'template <int W> struct Mach { Mach(); ~Mach(); int run(); };\n' > "$out/mach.h"
printf '#include "mach.h"\ntemplate <int W> Mach<W>::Mach() {}\ntemplate <int W> Mach<W>::~Mach() {}\ntemplate <int W> int Mach<W>::run() { return W; }\ntemplate struct Mach<8>;\n' > "$out/mach.cpp"
printf '#include "mach.h"\nint main() { Mach<8> m; return m.run() - 8; }\n' > "$out/usemach.cpp"
for f in mach usemach; do "$compiler" -c "$out/$f.cpp" -o "$out/$f.o"; done
ar qcS "$out/mach.a" "$out/mach.o"
"$compiler" --native-object "$out/usemach.o" "$out/mach.a" -o "$out/whole.o"
cc -no-pie -pthread "$out/whole.o" -o "$out/whole"
"$out/whole"
# The build cache gives the same object back, and does not make it executable.
for i in 1 2; do
    rm -f "$out/whole.o"
    env -u FTLC_NOCACHE FTLC_CACHE=1 FTLC_CACHE_DIR="$out/cache" \
        "$compiler" --native-object "$out/usemach.o" "$out/mach.a" -o "$out/whole.o"
    test ! -x "$out/whole.o"
    cp "$out/whole.o" "$out/whole$i.o"
done
cmp "$out/whole1.o" "$out/whole2.o"
# Another output's link reuses the code of the functions, among them the entry of a thread.
printf '#include <thread>\nint main() { int r = 1; std::thread([&] { r = 0; }).join(); return r; }\n' > "$out/thread.cpp"
"$compiler" --native-object -O3 "$out/thread.cpp" -o "$out/thread0.o"
for i in 1 2; do
    env -u FTLC_NOCACHE FTLC_CACHE=1 FTLC_CACHE_DIR="$out/cache" \
        "$compiler" --native-object -O3 "$out/thread.cpp" -o "$out/thread$i.o"
    cmp "$out/thread0.o" "$out/thread$i.o"
done
cc -no-pie -pthread "$out/thread2.o" -o "$out/thread"
"$out/thread"
if [ -e "$out/-O3.bgra" ]; then cmp "$out/-O0.bgra" "$out/-O3.bgra"; fi
echo "native object: passed${skipped[*]:+ (not run here: ${skipped[*]})}"
