# RISC-V Linux

Experimental: a cross compiler, and a compiler that runs on RISC-V Linux itself. There is no released binary yet:
[build it from source](../build.md).

- Output: a static ELF executable for the RVA23 profile (RV64GC with V, Zba, Zbb, Zbs, Zcb, Zfa and Zicond). On an
  older core it ends with SIGILL; `-march=`, `-mcpu=`, `-mabi=` and `-mcmodel=` are accepted and ignored.
- `-mno-rvv`: no vector instructions, for cores and emulators without V; the runtime library's code has none either.
  It holds for the whole program when one of its files was compiled with it. Inline asm and `.s` files may still use
  them. `-mrvv` is the default.
- To run one in QEMU: `qemu-riscv64 -cpu rv64,v=true,zba=true,zbb=true,zbs=true,zcb=true,zfa=true,zicond=true a.out`.
- `long double` has `double`'s precision in 16 bytes, not the 128-bit format GCC uses on RISC-V Linux.
- Integer and float loops use 128-bit vectors on every vector length; `memcpy`, `memmove` and `memset` use the whole
  registers. Straight-line code is not vectorized.
  No `<riscv_vector.h>`, so `__riscv_vector` and the other `__riscv_v*` macros are not defined.
- 16-byte atomics take a lock: Zacas is not in RVA23.
- Inline asm, `asm goto`, file-scope asm, naked functions and `.s` files take RV64GCV, the bit-manipulation extensions
  and the pseudo-instructions of GNU `as`. Operand constraints: `r`, `f`, `m`, `A`, `I`, `J`, `K`, `i` and register
  variables; not `vr`, so vector asm takes its operands in memory or names its registers.
- No x86 intrinsics.
- `-S` needs `riscv64-linux-gnu-objdump`.
- Plain `char` is unsigned, as with GCC.
