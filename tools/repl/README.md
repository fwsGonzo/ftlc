# Live C++ cells on Apple Silicon

Use trusted local input only. Generated native code runs inside the shell process with its full privileges. A bad pointer, an infinite loop or a trap can take down the session. Undo covers session data and definitions only.

## Start

Use native arm64 Python 3.9+, the Apple command line tools and an a64-macos FTLC 0.4.23 bootstrap compiler. From the repository root, with the bootstrap compiler on PATH, run these commands in a POSIX shell.

```sh
mkdir -p build/gen
ftlc -O3 -std=c++23 src/tools/mkembed.cpp -o build/mkembed
build/mkembed src build/gen a64-macos
build_ftlc() {
    ftlc -O3 -std=c++23 -DFTL_ARCH_A64 -DFTL_OS_MACOS -Isrc -Ibuild/gen "$@"
}
build_ftlc src/tools/mkimage.cpp -o build/mkimage
build/mkimage build/gen/libimage.bin build/gen/libimage_embed.cpp
build_ftlc src/unity.cpp -o build/ftlc
export FTLC="$PWD/build/ftlc"
python3 tools/repl/repl.py
```

If you have already built this fork, set FTLC to its executable and run the last command. Use `python3 tests/repl.py` and `sh tests/emit-function.sh "$FTLC"` to run the checks.

## Try changing a live object

Paste one cell at a time. Blocks may span lines if the opening brace is on the first line.

```cpp
struct Counter { int n; int tick() { return ++n; } };
Counter c{7};
c.tick()
struct Counter { int n; int tick() { return n += 10; } };
c.tick()
struct Counter { int step = 4; int n; int tick() { return n += step; } };
c.tick()
```

The results are 8, 18 and 22. The last definition adds a field ahead of n. Migration copies matching numeric fields by name for every live instance. New fields use aggregate defaults, removed fields disappear and a rename counts as removal and addition. Numeric type changes use C++ assignment. Redefining a variable explicitly initializes it again.

## Explore a column

For a CSV with a numeric column called amount, try the following.

```text
.csv xs amount sales.csv
double transform(double x) { return x; }
double total() { double s = 0; for (double x : xs) s += transform(x); return s; }
.watch total()
double transform(double x) { return x > 100 ? 1 : 0; }
.undo
.watch off
```

The watch switches from a sum to a count and back. It runs on a copy after each successful cell and undo. A failed watch turns itself off. CSV input requires a header and a nonempty column without missing values. The path can contain spaces.

- `.defs` lists declarations. `.source` prints the most recent generated translation unit.
- `.undo` goes back one successful cell, including expressions, with up to 32 steps.
- `.time` toggles cell timings excluding watch evaluation. `.status` shows process IDs, current worker request count and cumulative cache hits.
- `.quit` exits. Redirect a script to stdin for batch use. A rejected cell keeps the previous state and yields a nonzero exit status at the end of a batch.

## How it works

Python manages input, snapshots and source generation. A persistent FTLC worker recompiles the current declarations and cell together, so older callers see newly defined functions. The worker reads a temporary source file on each newline and reports success only after writing the raw ARM64 function. It reuses the embedded library image and interned names. The shell replaces it every 64 builds to bound accumulated compiler state and caches the last 128 successful compilations by source.

Apple Clang builds jit.c once per shell startup. The helper maps the FTLC output with MAP_JIT, switches the thread back to execute mode, flushes the instruction cache, calls the cell against a candidate state buffer and unmaps the code. Only successful cells commit their snapshots. Object values survive edits, but their addresses can change. Each edit runs at a cell boundary. Already running stack frames do not change.

This is a subset of C++. The shell recognizes named numeric variables, fixed numeric arrays, functions keyed by name, public aggregate classes with simple scalar fields and inline methods, numeric expressions and statement blocks. Use one declaration per cell, one field per declaration and equals signs for field defaults. The shell uses simple pattern matching and brace counting. Avoid constructors, virtual methods, persistent pointers, static locals, overload sets, templates, headers and owning objects. Ordinary variables have 4096 bytes each. Imported columns have their own size. Snapshots copy the data, which can be costly for large edits. Results print as doubles with 15 significant digits.

FTLC must reduce each evaluated cell to a single function with no call or data relocations. A definition can parse successfully and still fail that check on use. In particular, recursion, library calls and large non-inlined helpers can fail. A compiler diagnostic can be recovered from, but execution is unsandboxed.
