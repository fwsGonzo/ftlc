# RISC-V Linux

Experimental: a cross compiler, and a compiler that runs on RISC-V Linux itself. There is no released binary yet:
[build it from source](../build.md).

- Output: a static ELF executable for the RVA23 profile (RV64GC with V, Zba, Zbb, Zbs, Zcb, Zfa and Zicond). On an
  older core it ends with SIGILL; `-march=`, `-mcpu=`, `-mabi=` and `-mcmodel=` are accepted and ignored.
- `-mno-rvv`: no vector instructions, for cores and emulators without V; the runtime library's code has none either.
  It holds for the whole program when one of its files was compiled with it. Inline asm and `.s` files may still use
  them. `-mrvv` is the default.
- `--host-callable`: for a program that runs inside an emulator such as [libriscv](https://github.com/libriscv/libriscv),
  whose host calls into it and shares memory with it. Give it to every compile and to the link:
  - a function pointer is an address that the host can call, between `0x401000` and `0x481000`;
  - a `std::vector` is its begin, end and end of storage, as in libstdc++ and libc++ (`std::vector<bool>` is not:
    it has one byte per element);
  - vectors get their memory from `malloc` alone, which the program may define itself, for example as system calls;
  - `__attribute__((root))` or `[[ftlc::root]]` on an `extern "C"` function, which is then also `used`: what the host calls
    by the function's name has no caller to return to. It does not save `ra` or the callee-saved registers, and ends with
    libriscv's STOP instruction (`0x7ff00073`) in place of `ret`. A function that nothing else calls becomes a part of it.
    The host must reset `sp` for a call, and restore all registers after a call that interrupts another one, as
    `Machine::vmcall()` and `Machine::preempt()` do (not `preempt<Throw, false>()` on its own). Calls in the program, and
    calls through the function's address by either side, are ordinary ones. `__has_attribute(root)` is 1 with this option.
  - `__attribute__((dyncall(N)))` or `[[ftlc::dyncall(N)]]` on the declaration of an `extern "C"` function without a body:
    the host's function with index `N`, from 0 to 4095. A call of it is one instruction in the caller, libriscv's counted
    dyncall, with the arguments and the result in the registers of the C ABI, and is not a call to the register allocator.
    The host's function may change `a0`, `a1` and the registers of its arguments and of its result, and has to keep the
    others, also when it calls back in, as `Machine::preempt()` does. So it may change `fa0` only if the declaration has a
    floating-point argument or result, and `fa1` only if it has two of either: a declaration with integers alone keeps all
    floating-point registers, and its instruction says so (`riscv::Dyncall::floats()` is false). It sees only the
    arguments that the declaration has: eight integers and eight floating-point values at most, no variable arguments. The
    function's address is one of a stub that makes the same host call. Let `CPU::on_unimplemented_instruction` take what `riscv::Dyncall::valid()` accepts. In a
    libriscv whose translators do not write `sp` back before a dyncall, a host function that calls back in overwrites the
    caller's frame. `__has_attribute(dyncall)` is 1 with this option.

  The other library types keep FTLC's layouts. `std::string` is libc++'s with the alternate string layout, and
  `std::string_view` is a pointer and a length: build libriscv with `-DRISCV_GUEST_STRING=libc++-fltc`. The rest, such as
  `std::unordered_map`, is not something for a host to read.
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
