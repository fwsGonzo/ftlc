# Command line

```sh
ftlc [options] <file.c|file.cpp|file.o>...
ftlc run [options] <file> [args]...      # several files: ftlc run <files>... -- [args]...
ftlc upgrade [<version>] [--check] [--force]
ftlc help [<topic>]
```

Options follow GCC's spelling, so most build systems work with `CC=ftlc CXX=ftlc`. `ftlc help all` lists the main
ones.

## Output

```sh
ftlc -o app main.c util.c   # a static executable (default name: a.out)
ftlc -pie -o app main.c     # Linux: a static PIE, loaded at a random address
ftlc -c util.c              # an object, for a later ftlc link only
ftlc -S main.c              # writes main.s, an assembly listing for reading (needs objdump)
ftlc -E main.c              # preprocess only
ftlc -MD -MF dep.d main.c   # make dependencies (also -MMD -MT -MP)
```

`-lm`, `-lpthread`, `-lstdc++` need nothing; any other library: add its sources.

An object file (`-c`) and an archive of them hold the source text, absolute paths and the `-D` definitions:
treat them as source; only `ftlc` can link them. To share a program without its source, ship the linked executable.

### Experimental ARM64 function output

To get one function's machine code before executable linking, give its name and an explicit output path.
For example, put this in `margin.cpp` without a `main` function:

```cpp
extern "C" double margin(double price, double cost) {
    return price > 0 ? (price - cost) * 100 / price : 0;
}
```

```sh
ftlc -O3 --emit-function=margin margin.cpp -o margin.bin
```

The file contains just the emitted instructions, with no header, symbol table or runtime initialization.
Use a unique, externally visible name. The compiler rejects missing or ambiguous emitted names and
functions that still need call or data relocations after optimization. This check does not validate ABI
compatibility, pointer use or runtime assumptions. The caller must supply the correct signature and
alignment. This mode skips the build cache.

On Apple Silicon, run `tests/emit-function.sh /path/to/ftlc` to link the bytes into a native test
caller and check both the results and rejected inputs.

## Speed

```sh
ftlc main.c                 # optimized: -O3 is the default
ftlc -O0 main.c             # no optimization; -g alone also picks -O0
ftlc -Os main.c             # smaller code
ftlc -j 8 main.c            # threads (default: one per core, and one per CPU where a large program has much to do)
ftlc --cache main.c         # reuse unchanged compiles (FTLC_CACHE=1: always)
ftlc --pgo-train='{exe} input.txt' main.c   # profile-guided, in one step
ftlc --diff-opt main.c      # run at -O0 and -O3 and compare the output
ftlc --facts=facts.json main.c   # what the optimizer did, as JSON
```

On Linux, `FTLC_UNIT_JOBS=4 ftlc -j8 -c a.c b.c c.c d.c` compiles up to four of the sources at once (largest
first), each with its share of the threads (here two); `-fsyntax-only` too. The default is one source at a time.
Diagnostics show in the order the command names the sources, and the exit status is the worst. Each source
compiling at once takes its own memory. A command that writes other files (`-o` with `-c`, `-MD`, `--fix`,
`--plugin-out`), reads standard input or names one object twice (`a/x.c b/x.c`) compiles one source at a time.

`-g` adds debug information. On x86-64 Linux at `-O0`, gdb stops at a function or a `file:line`, `bt` shows
names and lines, and locals, arguments and class members print; library types such as `std::string` show their
raw fields.

`--facts=<file>` writes one JSON object, `{"ftlc_facts": 1, "opt": 3, "functions": [...]}`, with an entry for
each function in the program: its `name`, where it is defined (`at`, as `file:line`), its size before and after
optimization (`ir_before`, `ir_after`) and in machine code (`code_bytes`), the calls it inlined (`inlined`), the
calls left and why each was not inlined (`calls`, e.g. `"callee too large (76 > 60 IR instructions)"`), its loops
and whether each was vectorized, or why not (`loops`), and whether it may throw, allocate or make a system call
(`may_throw`, `allocates`, `syscall`: `null`, or the call or instruction that does). `runtime` is `true` for the
standard library's own functions. The program is the same as without `--facts`. The file is written at the link:
with `-c` there is nothing to write.

### Relinking a large program (Linux)

A link of objects parses the whole program. When parsing takes 0.4 seconds or more, a link that finds changed files
leaves a process, `ftlc-relink`, that keeps the parsed ones. The next link of the same command in the same directory
goes on from there, if only files changed that also changed lately: it reads and parses those, and generates the code.

- The first link only notes what the files say; the second one, after a change, leaves the process.
- Such links put the files that changed lately last. So objects with static storage can be constructed in another order
  than after a first link, and the output has other bytes. It has the same bytes as a full link of the same order.
- A changed header that other files read, other options, or the first use of a library header make it a full link.
- A new `#include` of a file that no other source includes, or a `#define` that a header tests, make it read all files
  again. It still parses only those that changed lately.
- After such a link, a second process gets ready in the background. It stands right before the files that changed since the
  link before, so changing one file again and again is quickest. It shares most of its memory with the first one.
- With `--cache`, only functions whose code can differ are optimized and generated again.
- Such links also keep what cleaning up each function and inlining into it gave, and do that again only where the code or
  something it depends on changed. These results take up to an eighth of the memory, less when little is
  available: about 1.3 GB for a program of a thousand files. `FTLC_CACHE_VERIFY=1` makes each of them again and stops
  if one differs.
- The process holds as much memory as the parser did: gigabytes for a program of a thousand files. It ends after an hour
  without a link, or within seconds when less than an eighth of the memory is available or `ftlc` is replaced.
- It works with `--cache` too: a link that was done before is copied from the cache, and others go on from the process.
- `FTLC_NOCACHE=1` turns this off, `FTLC_RELINK=trace` says why a link could not go on, and how long each step took.
  For programs that use plugins it is off.

## Language and target

```sh
ftlc -std=c17 main.c                    # C standard (default gnu23)
ftlc -std=c++26 main.cpp                # C++ is C++23; c++26 adds contracts
ftlc -I inc -D NAME=1 main.c            # headers from inc; define NAME as 1
ftlc -march=x86-64 main.c               # any x86-64 CPU (default: haswell)
ftlc -fsanitize=undefined main.c        # check for undefined behavior at run time
```

## Warnings and diagnostics

```sh
ftlc -Wall -Wextra main.c       # more warnings
ftlc -Wno-sign-compare main.c   # one warning off, by the [-W...] name it prints
ftlc -Werror main.c             # warnings as errors
ftlc --fix main.c               # apply the suggested fixes, build nothing (--fix-dry-run: a diff)
ftlc --diagnostics-format=json main.c   # one JSON object per diagnostic
```

See [diagnostics](diagnostics.md).

## Other commands

```sh
ftlc upgrade                    # install the newest release (x86-64 or arm64 Linux, macOS on Apple silicon)
ftlc upgrade --check            # only say whether there is one
```

`ftlc upgrade <version>` installs that release, newer or older. `--force` reinstalls this version, or installs
the latest release when it is older than this one.
