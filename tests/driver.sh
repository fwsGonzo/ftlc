#!/usr/bin/env bash
# Usage: tests/driver.sh <ftlc>: checks of options and warnings, by issue number.
set -u
cc=$(realpath "$1") || exit 2
here=$(realpath "$(dirname "$0")")
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 2
exec < /dev/null
export FTLC_NOCACHE=1
pass=0 fail=0
check() { if [ "$2" = "$3" ]; then pass=$((pass + 1)); else echo "FAIL $1: expected '$3', got '$2'"; fail=$((fail + 1)); fi; }
printf 'int main() { unsigned u = 5; int n{u}; return n - 5; }\n' > narrow.cpp
"$cc" narrow.cpp -o narrow 2> log; check 45-default $? 0
"$cc" -fstrict-std narrow.cpp -o narrow 2> log; check 45-strict $? 1
"$cc" -fno-builtin -fno-builtin-memcpy -fno-builtin-strlen narrow.cpp -o narrow 2> log; check no-builtin-name $? 0
for h in bit charconv expected filesystem format ranges span ftl/sha256.h; do echo "#include <$h>"; done > inc.cpp
echo 'int main() { return 0; }' >> inc.cpp
"$cc" -std=c++23 -Winclude --color=never -fsyntax-only inc.cpp 2> log; check 66-exit $? 0; check 66 "$(grep -c 'unused include <' log)" 8
{
    printf '#include <cstddef>\n#include <string_view>\nstd::size_t caller(std::string_view s);\nint main() { return caller("ab") == 0; }\n'
    for i in $(seq 450); do echo "int pad$i(int x) { return x + $i; }"; done
    printf 'std::size_t helper(std::string_view s) {\n    std::size_t a = 0;\n    for (char c : s) {\n        switch (c) {\n'
    k=5; for c in a b c d e f g h i j k l m n o p q; do echo "        case '$c': a = (a * $k) ^ (a >> $((k % 7 + 1))); if (a % $k == 1) a += $k; break;"; k=$((k + 6)); done
    printf '        default: a += c; break;\n        }\n    }\n    return a;\n}\n'
    printf 'std::size_t caller(std::string_view s) {\n    std::size_t t = 0;\n    for (std::size_t i = 0; i < s.size(); ++i) {\n        t += helper(s.substr(i)); // call\n        t ^= helper(s.substr(0, i));\n    }\n    return t;\n}\n'
} > perf.cpp
"$cc" -O2 -Wperf --color=never perf.cpp -o perf 2> log
check 67 "$(sed -n 's/^perf.cpp:\([0-9]*\):.* not inlined.*/\1/p' log | head -1)" "$(grep -n '// call' perf.cpp | cut -d: -f1)"
printf '#include <iostream>\n\nint main(int argc, char** argv) {\n    std::cout << (argc > 1 ? argv[0] : "v=") << 7 << std::endl;\n    return 0;\n}\n' > facts.cpp
"$cc" -O3 --facts=facts.json facts.cpp -o facts 2> log; check 68-exit $? 0
check 68 "$(grep -o '"at": *"[^"]*"' facts.json | sed 's/.*:\([0-9]*\)"/\1/' | awk '$1 > 6' | wc -l)" 0
printf 'int tp(int x) {\n    return x * 3;\n    return -1;\n}\n' > tp.c
printf 'int tp(int x);\nint main(void) { return tp(7) - 21; }\n' > use.c
"$cc" -c -w tp.c -o tp.o 2> log
"$cc" -Wall -Werror use.c tp.o -o use 2> log && ./use; check 73-object $? 0
"$cc" -Wall -Werror use.c tp.c -o use 2> log; check 73-source $? 1
printf 'constexpr int limit = 0;\nstruct M {\n    bool a = false;\n    int n = limit;\n    bool b = false;\n};\nint main() { return sizeof(M) - 12; }\n' > pad.cpp
"$cc" -Wpadding --color=never -fsyntax-only pad.cpp 2> log; check 74-exit $? 0
check 74-warns "$(grep -c 'Wpadding' log)" 1; check 74 "$(grep -c 'no fix-it' log)" 0
printf '#include <stdio.h>\nint tp(int x);\nint main(int n, char** v) { printf("%%d %%d %%s", tp(1), n, n > 1 ? v[1] : ""); return 0; }\n' > args.c
"$cc" --diff-opt args.c tp.o > out 2> log; check 75-diff-opt $? 0
check 75-objects-first "$("$cc" run tp.o args.c -- foo 2> log)" "3 2 foo"
check 75-run "$("$cc" run args.c tp.o -- foo 2> log)" "3 2 foo"
printf 'int main() { signed char c{200}; return c; }\n' > nar2.cpp
"$cc" -fstrict-std nar2.cpp -o nar2 2> log; check 45-strict-constant $? 1
"$cc" -fmodule-only -fsyntax-only use.c 2> log; check 32-fmodule-only $? 0
printf '#ifdef __PIC__\n#error pic\n#endif\nint main() {}\n' > pic.cpp
"$cc" -U__PIC__ -fPIC pic.cpp -o pic 2> log; check 30-undef $? 0
printf '#if __has_feature(cxx_rtti) || defined __cpp_exceptions || defined __cpp_rtti || defined __cpp_char8_t || defined __cpp_lib_char8_t\n#error on\n#endif\nconst char* s = u8"a"; int f() { return s[0] - 97; }\n' > off.cpp
printf '#if !__has_feature(cxx_rtti) || !defined __cpp_exceptions || !defined __cpp_rtti || !defined __cpp_char8_t\n#error off\n#endif\nint f(); const char8_t* t = u8"a"; int main() { return f() + t[0] - 97; }\n' > on.cpp
"$cc" -std=c++20 -fno-exceptions -fno-rtti -fno-char8_t -c off.cpp -o off.o 2> log; "$cc" -std=c++20 -c on.cpp -o on.o 2>> log
"$cc" off.o on.o -o mixed 2>> log && ./mixed; check 72-objects $? 0
"$cc" on.o off.o -o mixed 2>> log && ./mixed; check 72-objects-swapped $? 0
printf '#pragma once\n#warning in the first header\nstatic inline int one(void) { int unused1; return 1; }\n' > h1.h
printf '#pragma once\nstatic inline int two(void) { int unused2; return 2; }\n' > h2.h
printf '#include "h1.h"\n#include "h2.h"\nint part(int x) { switch (x) { case 5 ... 1: return 9; } return one() + two(); }\n' > part.c
printf '#include "h2.h"\nint part(int); int main(void) { return part(1) - one_more(); }\n' | sed 's/one_more()/two() - 1/' > whole.c
"$cc" -Wall -c part.c -o part.o 2> log; check 73-compile "$(grep -c warning: log)" 4
"$cc" -Wall --color=never part.o whole.c -o whole 2> log; check 73-link "$(grep -c warning: log) $(grep -c 'warning:.*unused2' log)" "1 1"
printf '#include <ctype.h>\n#include <math.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\nstatic int down(const void* a, const void* b) { return *(const int*)b - *(const int*)a; }\nint work(char* out, unsigned n) {\n    int* v = malloc(3 * sizeof *v);\n    for (int i = 0; i < 3; ++i) v[i] = i;\n    qsort(v, 3, sizeof *v, down);\n    memset(out, 0, n);\n    snprintf(out, n, "n%%d", v[0]);\n    out[0] = (char)toupper(out[0]);\n    free(v);\n    return (int)strlen(out) + (int)sqrt(16.0);\n}\n' > lib.c
printf '#include <cstdio>\n#include <string>\nextern "C" int work(char* out, unsigned n);\nint main() { char b[8]; int r = work(b, sizeof b); std::string s = b; std::printf("%%s %%d", s.c_str(), r); }\n' > lib.cpp
check mixed-c-first "$("$cc" run lib.c lib.cpp -- 2> log)" "N2 6"
check mixed-c-last "$("$cc" run lib.cpp lib.c -- 2> log)" "N2 6"
printf '#pragma once\n#ifdef EXTRA\ninline int extra() { return EXTRA; }\n#endif\nnamespace n {\nstruct P { int x; };\nstatic inline bool operator!=(const P& a, const P& b) { return a.x != b.x; }\n}\n' > op.h
printf '#include "op.h"\nint first() { return n::P{1} != n::P{2}; }\n' > op1.cpp
printf '#define EXTRA 4\n#include "op.h"\nint first();\nextern "C" int tp(int);\nnamespace n { int second() { return P{1} != P{2}; } }\nint main() { return first() + n::second() + extra() + tp(1) - 9; }\n' > op2.cpp
"$cc" -w op1.cpp op2.cpp tp.c -o op 2> log && ./op; check mixed-static-operator $? 0
printf '#pragma once\nstruct Arena { int a = 1; int get() const NOTHROW { return a; } };\n' > cls.h
printf '#define NOTHROW\n#include "cls.h"\nint first() { return Arena{}.get(); }\n' > cls1.cpp
printf '#define NOTHROW noexcept\n#include "cls.h"\nint first();\nextern "C" int tp(int);\nint main() { return first() + Arena{}.get() + tp(1) - 5; }\n' > cls2.cpp
"$cc" -w cls1.cpp cls2.cpp tp.c -o cls 2> log && ./cls; check mixed-class $? 0
printf '#pragma once\nenum Level { Error = 1, Fatal, DFatal = NDEBUG ? Error : Fatal };\nint take(Level l);\n' > lev.h
printf '#define NDEBUG 1\n#include "lev.h"\nint take(Level l) { return l * 10 + DFatal; }\n' > lev1.cpp
printf '#define NDEBUG 0\n#include "lev.h"\nextern "C" int tp(int);\nint main() { return take(DFatal) + tp(1) - 24; }\n' > lev2.cpp
"$cc" -w lev1.cpp lev2.cpp tp.c -o lev 2> log && ./lev; check mixed-enumerators $? 0
printf '#include <string>\n#include <unordered_map>\nusing M = std::unordered_map<std::string, int>;\ntemplate <int W> int build(int x) {\n    extern int helper(const std::unordered_map<std::string, int>& m, int);\n    return helper({{"a", x}}, W);\n}\nextern "C" int pick(int);\nint helper(const M& m, int n) { return m.at("a") + n; }\nint main() { return build<3>(2) + pick(1) - 7; }\n' > blk.cpp
printf 'static const int K[2] = {1, 2};\nstatic const int V = 0;\nint pick(int i) { return K[i] + V; }\n' > pick.c
"$cc" -w blk.cpp pick.c -o blk 2> log && ./blk; check block-extern-type $? 0
printf '#pragma once\n#include <string>\nnamespace n {\nusing Name = std::string;\ntemplate <class M> struct Sink {\n    Name s;\n    virtual ~Sink() {}\n    const Name& name() const;\n    virtual void set(const Name& n);\n};\n}\n' > sink.h
printf '#pragma once\n#include "sink.h"\nnamespace n {\ntemplate <class M> const Name& Sink<M>::name() const { return s; }\ntemplate <class M> void Sink<M>::set(const Name& n) { s = n; }\n}\n' > sinkdef.h
printf '#include "sinkdef.h"\ntemplate struct n::Sink<int>;\n' > sink1.cpp
printf '#include "sink.h"\n#include <memory>\nextern "C" int tp(int);\nint main() { auto s = std::make_shared<n::Sink<int>>(); s->set("abc"); return s->name().size() + tp(1) - 6; }\n' > sink2.cpp
"$cc" -w sink1.cpp tp.c sink2.cpp -o sink 2> log && ./sink; check mixed-late-instance $? 0
printf '#include <string.h>\nint posix_r(void) { char b[80]; int r = strerror_r(1, b, 80); return r || b[0] != 79; }\n' > err_posix.c
printf '#define _GNU_SOURCE\n#include <string.h>\nint gnu_r(void) { char b[80]; char* s = strerror_r(9999, b, 80); return s != b; }\n' > err_gnu.c
printf '#include <cstring>\nextern "C" int posix_r(); extern "C" int gnu_r();\nint main() { char b[80]; char* s = strerror_r(9999, b, 80); return posix_r() + gnu_r() + (s != b); }\n' > err.cpp
"$cc" -w err.cpp err_posix.c err_gnu.c -o err 2> log && ./err; check mixed-strerror-r $? 0
if command -v ar > /dev/null; then
    printf 'template <int W> struct Mach { Mach(); ~Mach(); int run(); };\n' > mach.h
    printf '#include "mach.h"\ntemplate <int W> Mach<W>::Mach() {}\ntemplate <int W> Mach<W>::~Mach() {}\ntemplate <int W> int Mach<W>::run() { return W; }\ntemplate struct Mach<8>;\n' > mach.cpp
    printf '#include "mach.h"\nint main() { Mach<8> m; return m.run() - 8; }\n' > usemach.cpp
    "$cc" -c mach.cpp -o mach.o 2> log; "$cc" -c usemach.cpp -o usemach.o 2>> log; rm -f mach.a; ar qcS mach.a mach.o
    "$cc" usemach.o mach.a -o usemach 2>> log && ./usemach; check archive-explicit-instance $? 0
    for f in made main; do "$cc" -c "$here/multi/explicit_instance_of_header_members/$f.cpp" -o "$f.o" 2>> log; done; rm -f made.a; ar qcS made.a made.o
    "$cc" main.o made.a -o usemade 2>> log && ./usemade; check archive-instance-by-address $? 0
    # Members that only an address, an inline virtual function, or assembly's symbol asks for.
    printf 'struct Big { int a[8]; ~Big(); };\nusing Fn = Big (*)(int);\nBig one(int);\nextern "C" int two(int);\nint kept(Fn f);\nstruct V { virtual int f() { return two(1); } virtual ~V() {} };\nstatic int r = kept(one);\nint main() { V* v = new V; return r + v->f() - 3; }\n' > needs.cpp
    printf 'struct Big { int a[8]; ~Big(); };\nBig one(int v) { return {{v}}; }\n' > has1.cpp
    printf 'extern "C" int two(int v) { return v + 1; }\n' > has2.cpp
    printf 'struct Big { int a[8]; ~Big(); };\nBig::~Big() {}\nint kept(Big (*f)(int)) { return f(1).a[0]; }\n' > has3.cpp
    for f in needs has1 has2 has3; do "$cc" -c $f.cpp -o $f.o 2>> log; done; rm -f has.a; ar qcS has.a has1.o has2.o has3.o
    "$cc" needs.o has.a -o needs 2>> log && ./needs; check archive-by-use $? 0
    if [ "$(uname -m)" = x86_64 ]; then
        printf '.text\n.global add_asm\nadd_asm:\n    lea (%%rdi,%%rsi), %%rax\n    ret\n' > add.S
        printf 'long add_asm(long, long);\nint main(void) { return add_asm(40, 2) != 42; }\n' > useadd.c
        "$cc" -c add.S -o add.o 2>> log; "$cc" -c useadd.c -o useadd.o 2>> log; rm -f add.a; ar qcS add.a add.o
        "$cc" useadd.o add.a -o useadd 2>> log && ./useadd; check archive-asm $? 0
    fi
fi
# -fno-threadsafe-statics: no lock, in the files compiled with it only
st=$here/statics
for o in -O0 -O3; do
    "$cc" $o -fno-threadsafe-statics "$st/once.cpp" -o once 2> log && ./once; check statics-unlocked$o $? 0
    "$cc" $o -fno-threadsafe-statics -fthreadsafe-statics -DLOCKED "$st/once.cpp" -o once 2> log && ./once; check statics-locked$o $? 0
    "$cc" $o -fno-threadsafe-statics -c "$st/off.cpp" -o soff.o 2> log; "$cc" $o -c "$st/on.cpp" -o son.o 2>> log
    "$cc" $o soff.o son.o -o race 2>> log && ./race; check statics-objects$o $? 12
    "$cc" $o son.o soff.o -o race 2>> log && ./race; check statics-objects-swapped$o $? 12
done
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
