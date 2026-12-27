# Known bugs

Each was seen with FTLC on x86-64 Linux, where GCC gives the right result. Programs that fail for these and other reasons are in
`tests/corpus/known-failures.txt`. What FTLC does differently on purpose is in [differences.md](differences.md).

## C

- `_Complex int` is computed as `_Complex double`: its size is 16, not 8. There is a warning.
- `_Generic(1.0f64x, long double: 1, default: 0)` is 1: `_Float64x` is the same type as `long double`.
- Bit-fields of `_BitInt(65)` to `_BitInt(128)` are laid out differently from GCC:
  `struct { char c; _BitInt(100) b : 70; char d; }` has 32 bytes, not 16.
- `_Noreturn` and `noreturn` are macros, so `#` and `##` see their replacement: with `<stdnoreturn.h>`, stringizing an expanded
  `noreturn` gives `__attribute__((noreturn))`, not `_Noreturn`.
- A variadic function that file-scope asm defines (`long va(int, ...);`) does not find its arguments where the psABI has them.
  A function defined by asm that takes a structure by value is an error (`x86_asm_structs`).

## C++

- `(c ? plain() : make()).f()` with `A plain(); const A make();` calls the non-const `f` when `A` has its own copy or move
  constructor (`cxx/const_prvalues`).
- In a generic lambda that captures by reference, `const int& b = a;` with a constant `a` of the function binds to a copy
  (`cxx/constants_captured`). Other lambdas are right.
- A coroutine frame does not come from a program's own global `operator new`.
