# Build from source

With an installed `ftlc`, from the release's top directory:

```sh
flags="-std=c++23 -O3 -Wall -Wextra -Wno-unused-parameter"
mkdir -p build/gen
ftlc -std=c++23 -O3 src/tools/mkembed.cpp -o build/mkembed && build/mkembed src build/gen
ftlc -std=c++23 -O3 -Isrc -Ibuild/gen src/tools/mkimage.cpp -o build/mkimage
build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
ftlc $flags -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage1
```

`build/stage1` is a working compiler. The published binary also carries a cache of precompiled runtime code,
recorded by compiling the programs in `src/tools/train`, and is built twice:

```sh
top=$PWD; mkdir -p build/rtmemo && n=0
for f in src/tools/train/*.c src/tools/train/*.cpp; do for o in -O0 -O3; do n=$((n+1)); mkdir -p build/rtmemo/$n
  (cd build/rtmemo && FTLC_RTMEMO_RECORD="$PWD/$n" FTLC_NOCACHE=1 "$top/build/stage1" $o "$top/$f" -o /dev/null); done; done
build/mkembed --rtmemo build/rtmemo build/gen
memo=-DFTLC_RTMEMO_IMAGE=$(sha256sum build/gen/rtmemo.inc | cut -c1-64)
build/stage1 $flags $memo -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage2
build/stage2 $flags $memo -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage3 && cmp build/stage2 build/stage3
```

`build/stage2` is `ftlc-x64-linux`; its SHA-256 matches `checksums.txt`. Without an `ftlc`, build the first
compiler with GCC 14 or later: `g++ -std=c++23 -O0 -w -Isrc -Ibuild/gen src/unity.cpp -static -o build/stage0`
(and `mkembed`, `mkimage` with g++ the same way), then use `build/stage0` for stage 1.

`src/jit/build.sh build/stage2` then writes `build/ftlc-jit.img`, the compiler to load into a program ([JIT](jit.md)).

## With Clang

ftlc built by Clang with a profile is faster than ftlc built by itself. On x86-64 Linux, with Clang 18 or later:

```sh
src/tools/linux_clang.sh build/clang build/ftlc   # writes build/clang/ftlc
```

The arguments are a directory for the build and the `ftlc` to start from. The script builds ftlc as above, builds it with
Clang with counters in it, compiles the programs of `src/tools/train` and ftlc itself with that, and builds the final one
with the counts. Without the profile, Clang's build is the slower one for some programs.

- `TARGET=riscv64-rva23-linux` makes a cross compiler that runs on x86-64 Linux. With `qemu-riscv64` the script checks it too.
- The result is for the CPU it was built on. `MARCH=x86-64-v3` makes one for other machines; `CLANG` names the compiler.
- It can write other bytes than `build/stage2` for the same program, with instructions in another order: ftlc evaluates
  the arguments of a call from the right, Clang from the left. So the script has it compile ftlc, and that ftlc must
  write the bytes of `build/stage2`.

## Other targets

Targets: `x64-linux`, `a64-linux`, `riscv64-rva23-linux`, `a64-macos`, `x64-windows`, `wasm64-wasi`,
`wasm32-wasi`. For example `a64-linux`:

```sh
defines="-DFTL_ARCH_A64 -DFTL_OS_LINUX"; target=a64-linux; gen=build/gen/$target
build/mkembed src $gen $target
build/stage2 -std=c++23 -O3 $defines -Isrc -I$gen src/tools/mkimage.cpp -o build/mkimage-$target
build/mkimage-$target $gen/libimage.bin $gen/libimage_embed.cpp
build/stage2 $flags $defines -Isrc -I$gen src/unity.cpp -static -o build/cross-$target   # a cross compiler
mkdir -p build/$target
build/cross-$target $flags $defines -fsigned-char -Isrc -I$gen src/unity.cpp -o build/$target/ftlc   # runs there
```

For `target=riscv64-rva23-linux` the defines are `-DFTL_ARCH_RISCV64 -DFTL_OS_LINUX`.

`-fsigned-char` is needed for a compiler that runs on arm64 or RISC-V Linux: `build/a64-linux/ftlc` is `ftlc-a64-linux` of
`checksums.txt`. With `target=a64-macos` (`-DFTL_ARCH_A64 -DFTL_OS_MACOS`, no `-fsigned-char`),
`build/a64-macos/ftlc` is `ftlc-a64-macos` of `checksums.txt`. The other cross compilers take
`-DFTL_ARCH_X64 -DFTL_OS_WINDOWS` (`x64-windows`), `-DFTL_ARCH_WASM64 -DFTL_OS_WASI` (`wasm64-wasi`) and
`-DFTL_ARCH_WASM32 -DFTL_OS_WASI` (`wasm32-wasi`).
