# FTLC as a JIT (experimental)

A program can compile C and C++ with FTLC while it runs and call the result. This works in x86-64 Linux programs built
with any C++17 compiler: include `src/jit/ftlc_jit.h` (with `src/jit/jit_image.h` next to it); there is nothing to link.

```cpp
#include "jit/ftlc_jit.h"

extern "C" void log_line(const char* s) { puts(s); }

std::string error;
auto ftlc = FtlcJit::Compiler::in_process("ftlc-jit.img", error);   // null: error says why
ftlc->symbols["log_line"] = reinterpret_cast<void*>(&log_line);     // what modules may call

FtlcJit::Result r = ftlc->compile(R"(
    #include <string>
    extern "C" void log_line(const char*);
    int twice(int x) { log_line(std::to_string(x).c_str()); return 2 * x; }
)", {"c++", {"-O3"}});
if (!r) puts(r.log.c_str());                                        // errors, as ftlc prints them
else r.module->get<int(int)>("twice")(21);
```

A `Module` has its functions, variables and memory until it is destroyed; its static destructors run then.

## Two ways to run the compiler

| | `Compiler::in_process(image, error, at_once)` | `Compiler::helper(path)` |
|---|---|---|
| Runs | the compiler as code inside this process | `ftlc` as a process for each compile |
| Needs | `ftlc-jit.img`, from `src/jit/build.sh` | the `ftlc` executable |
| If the compiler crashes | the program goes down with it | the compile fails |

Both give the same modules and messages, and neither uses the compile cache or the program's environment variables.
Any number of threads can call `compile`. In process, one compile runs at a time and the others wait, unless `at_once`
is more than 1: each compile at the same time has a copy of the compiler, of about 34 MB below 2 GiB and the memory it
works in. The compiler starts no threads, handles no signals, and leaves no memory or files open after a compile. Its
code uses AVX2.

`src/jit/build.sh build/ftlc` writes `build/ftlc-jit.img` after a [build from source](build.md). The image, `ftlc` and
`ftlc_jit.h` must be of one version of FTLC.

## What the program can call

`module->get<int(int)>("name")` finds a function with external linkage that the source defines, by its name with its
namespaces (`shapes::area`). It returns null for others, and `module->why("name")` says why. Not callable:

- an overloaded function: give it a name of its own, best with `extern "C"`;
- templates, member functions, `static` functions, and `inline` ones without `extern "C"`;
- a function with `...`, or one that takes or returns by value a class that is not trivially copyable, or a type
  larger than 4096 bytes, aligned to more than 16, a 32- or 64-byte vector or a pointer to member.

Numbers, pointers, references, `long double` and structs of any other size follow the system's calling convention. The
type given to `get` is not checked.

A module calls the program's functions the same way and within the same limits: declare the function `extern "C"`, and
put its address in `symbols`, or set `resolve`, which is asked for names not in `symbols`. A missing name makes
`compile` fail with `undefined reference to 'name'`. The program's variables are not visible: pass their address.

## Function pointers

Function pointers work both ways as arguments and as return values. Inside a module a pointer to one of its functions
is a small number, not an address, so one that the program reads from a struct or through a pointer needs
`module->pointer(p)` before a call.

## Exceptions

An exception that leaves a function the program called ends there: the call returns zero (a struct has no meaning), and
`module->take_error()` returns `"std::runtime_error: what"` once. One that leaves a constructor of a global makes
`compile` fail. Exceptions never cross in the other direction: a function of the program's that a module calls must not
throw. One that leaves a `noexcept` function ends the program, as always.

## Rules

- A module's C and C++ library is FTLC's, not the program's. Memory from one side's `malloc` or `new` must go back to
  the same side's `free` or `delete`.
- `std::` types differ between the two libraries. Pass a `std::string` or `std::vector` as pointer and length; a
  pointer to a module's own object can be kept and given back.
- `stdout`, `stdin` and `errno` of the two sides are separate; a module's `stdout` is flushed when it is destroyed.
- One thread at a time may be inside a module. Different modules can run at the same time. `thread_local` variables
  are ordinary ones there. A module that starts threads is refused.
- `exit`, `abort` and a crash in a module end the program, without the program's exit handlers. A module is not a
  sandbox: it can do anything the program can.
- A module is loaded below 2 GiB, and there is room for about that much code and static data at a time.
- `-g`, `-c`, `-S`, `-E`, `-fdlopen` and `--native-object` do not go with a JIT, and debuggers and profilers do not
  see a module's functions.

## The file format

`ftlc --emit=jit-image prog.cpp -o prog.img` writes what `compile` loads; `FtlcJit::Module::load` takes the bytes of such
a file, so a program can also ship compiled modules. `--jit-base=<address>` sets the address the image is written for
(0x40000000 by default; the loader moves it to where there is room), and `-Wl,--export=<name>` limits the callable
functions to the named ones, so that the rest can be removed. The layout is in `src/jit/jit_image.h`.

`tests/jit/check.sh build/ftlc` tests all this: calls against the host compiler's convention, and 10,000 compiles inside a
busy process against fresh ones.
