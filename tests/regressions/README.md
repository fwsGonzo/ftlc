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

## Additional 0.4.23 cases

Each file below is independent. On Apple silicon with macOS, run
`sh check-extra.sh` in this directory. Set `CXX` to an absolute compiler
path to compare builds. The script uses a temporary directory, runs each
program at both `-O0` and `-O3`, and checks that a genuinely missing live
callback still fails to link.

For one case, use `ftlc -std=c++23 -O3 alias.cpp -o test && ./test`.
For `flags.cpp`, add `-fno-exceptions -fno-rtti`. When comparing with
Apple Clang, link `timezone.cpp` with `-framework CoreFoundation`.

| File | Behavior isolated |
| --- | --- |
| [address.cpp](address.cpp) | The address of a reference returned by a static function template is parsed as a pointer to the function. |
| [projection.cpp](projection.cpp) | A member pointer through `decltype(x)::value_type` loses its intermediate type. |
| [alias.cpp](alias.cpp) | An alias omitting a default argument makes two partial specializations appear ambiguous. |
| [nested.cpp](nested.cpp) | An alias hides the name used in an out-of-line definition of a nested class member. |
| [overload.cpp](overload.cpp) | A declaration of an explicit specialization fails to match a member template with an empty parameter pack. |
| [traits.cpp](traits.cpp) | An unevaluated type query requires a definition of a static member variable template. |
| [variable.cpp](variable.cpp) | A declaration-only explicit specialization supplies the type for a later type query. |
| [constinit.cpp](constinit.cpp) | An aligned mutable static atomic is treated as const. |
| [shadow.cpp](shadow.cpp) | An unrelated global namespace captures a qualified class name. |
| [tag.cpp](tag.cpp) | An elaborated type specifier finds a parameter hiding the tag. |
| [bind.cpp](bind.cpp) | A namespace re-export of `std::bind` resolves to the socket API in a template. |
| [using.cpp](using.cpp) | A block-scope overload disappears when a library template is imported. |
| [optional.cpp](optional.cpp) | Ref-qualified overload selection loses the lvalue category of a chained member access. |
| [insert.cpp](insert.cpp) | Range insertion tries to index a bidirectional iterator that provides subtraction. |
| [dead.cpp](dead.cpp) | A live indirect call acquires a missing target from an unused inline forwarder. |
| [flags.cpp](flags.cpp) | Feature checks still advertise disabled exception handling and RTTI. |
| [non_temporal.cpp](non_temporal.cpp) | Builtin availability checks select unimplemented load and store operations. |
| [counter.cpp](counter.cpp) | AArch64 rejects a single register read of `cntvct_el0`. |
| [neon.cpp](neon.cpp) | The ARM NEON header is missing. Check an unaligned copy and a bit-preserving reinterpretation. |
| [context.cpp](context.cpp) | A macOS signal handler cannot read the saved PC through the Darwin thread state. |
| [timezone.cpp](timezone.cpp) | CoreFoundation time-zone lookup and UTF-8 conversion are unavailable. |

### Scope

- The flags change covers feature reporting. It does not implement new diagnostics for language constructs.
- The dispatcher case is a linker compatibility test. The unused forwarder names a function with no definition, so the example makes no claim that the standard requires acceptance. Compile with `-DUSE_FORWARDER` to make that dependency live.
- The ARM additions cover the tested counter instruction, 128-bit integer loads and stores, and one reinterpretation. Other instructions and the rest of NEON remain outside this patch.
- On Apple silicon, `uc_mcontext` becomes a pointer to the host register state. Code using the former Linux-style `.pc` field on macOS will need to use the Darwin accessor. The time-zone example exercises only the listed CoreFoundation calls.
