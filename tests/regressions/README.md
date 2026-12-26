# Regression cases

Each `.cpp` or `.c` file here is a complete program. Each directory is one program: compile all of its source files in
one command. Every program must build at `-O0` and `-O3` and exit with status 0.

## Standalone compiler regressions

Run each command from this directory with the compiler under test on PATH.
All programs should compile and exit with status zero. Replace `-O3` with
`-O0` to repeat without optimization.

## C++23

```sh
ftlc -std=c++23 -O3 span.cpp -o span && ./span
ftlc -std=c++23 -O3 span_check.cpp -o span_check && ./span_check
ftlc -std=c++23 -O3 callback.cpp -o control && ./control
ftlc -std=c++23 -O3 callback.cpp callback.c -o callback && ./callback
```

On 0.4.23 the read-only argument view fails its constructor constraint.
The additional checks cover conversions from a vector and another span,
plus invalid conversions that must remain rejected.

The callback control passes in isolation. Compiling the same program with
an unrelated C function pointer triggers a conversion from `E` to `int`
during dispatcher generation.

## macOS

```sh
ftlc -std=c++23 -O3 mach.cpp -o mach && ./mach
ftlc -std=c++23 -O3 trace.cpp -o trace && ./trace
ftlc -std=c++23 -O3 darwin_check.cpp -o darwin_check && ./darwin_check
```

On 0.4.23 the first two fail on a missing Mach header and an undeclared
`backtrace`. The additional check calls the thread policy API with a null
port and verifies that symbol strings can be read and freed.
