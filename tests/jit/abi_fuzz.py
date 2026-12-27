#!/usr/bin/env python3
# MIT License, see LICENSE
# Copyright (c) 2026 Rysana, Inc.
"""Writes a host program that checks FTLC's JIT modules against the host compiler's calling convention.

Usage: abi_fuzz.py <seed> <functions> > host.cpp; build it with g++ -std=c++17 -Isrc and run: host <ftlc> <-O0|-O3>
Each random signature is called from the host, and calls a host function of the same signature with what it got.
"""
import random
import sys

seed, count = int(sys.argv[1]), int(sys.argv[2])
rng = random.Random(seed)
SCALARS = ["signed char", "unsigned char", "short", "unsigned short", "int", "unsigned", "long", "unsigned long",
           "float", "double", "_Bool", "long long", "float", "double"]
structs, shared = [], []


def scalar():
    return rng.choice(SCALARS)


def make_struct():
    k = len(structs)
    fields = []
    for i in range(rng.choice([1, 1, 2, 2, 2, 3, 3, 4, 5, 7])):
        r = rng.random()
        if r < 0.12 and structs:
            fields.append((f"struct S{rng.randrange(k)}", f"f{i}", 0))
        elif r < 0.17:
            fields.append(("long double", f"f{i}", 0))
        elif r < 0.30:
            fields.append((scalar(), f"f{i}", rng.randint(1, 5)))
        else:
            fields.append((scalar(), f"f{i}", 0))
    structs.append(fields)
    body = " ".join(f"{t} {n}{f'[{c}]' if c else ''};" for t, n, c in fields)
    kind = "struct"
    shared.append(f"{kind} S{k} {{ {body} }};")
    mix, fill = [], []
    for t, n, c in fields:
        for e in [f"[{j}]" for j in range(c)] or [""]:
            mix.append(mix_of(t, f"s.{n}{e}"))
            fill.append(f"s.{n}{e} = {fill_of(t)};")
    shared.append(f"static unsigned long mix_S{k}(unsigned long h, struct S{k} s) {{ {' '.join(mix)} return h; }}")
    shared.append(f"static struct S{k} fill_S{k}(unsigned long* r) {{ struct S{k} s; {' '.join(fill)} return s; }}")


def tag(t):
    return t.split()[1]


def mix_of(t, e):
    if t.startswith("struct"):
        return f"h = mix_{tag(t)}(h, {e});"
    return f"h = (h ^ (unsigned long)(long)({e})) * 0x9E3779B97F4A7C15ul; h ^= h >> 29;"


def fill_of(t):
    if t.startswith("struct"):
        return f"fill_{tag(t)}(r)"
    if t == "_Bool":
        return "(next(r) & 1) != 0"
    if "float" in t or "double" in t:
        return f"({t})((long)(next(r) % 2000001) - 1000000)"
    return f"({t})next(r)"


for _ in range(max(8, count // 3)):
    make_struct()


def any_type():
    r = rng.random()
    if r < 0.45:
        return f"struct S{rng.randrange(len(structs))}"
    if r < 0.50:
        return "long double"
    return scalar()


funcs = []
for k in range(count):
    funcs.append((any_type(), [any_type() for _ in range(rng.choice([0, 1, 2, 3, 4, 6, 8, 10, 14]))]))

module, host, calls = [], [], []
for k, (ret, ps) in enumerate(funcs):
    decl = ", ".join(f"{t} a{i}" for i, t in enumerate(ps)) or "void"
    names = ", ".join(f"a{i}" for i in range(len(ps)))
    mixes = " ".join(mix_of(t, f"a{i}") for i, t in enumerate(ps))
    shared.append(f"typedef {ret} F{k}({', '.join(ps) or 'void'});")
    module.append(f"extern {ret} host_{k}({decl});")
    module.append(f"{ret} mod_{k}({decl}) {{ unsigned long h = {k}; {mixes} module_saw = h; return host_{k}({names}); }}")
    # Pointers to host functions called by the module, and the module's called by the host.
    plain = all(t in SCALARS for t in [ret, *ps]) and sum(t in ("float", "double") for t in ps) <= 8
    if plain:
        module.append(f"{ret} back_{k}(F{k}* f{', ' + decl if ps else ''}) {{ return f({names}); }}")
    module.append(f"static {ret} own_{k}({decl}) {{ return mod_{k}({names}); }} F{k}* give_{k}(void) {{ return own_{k}; }}")
    module.append(f"extern {ret} take_{k}(F{k}*{', ' + ', '.join(ps) if ps else ''}); "
                  f"{ret} lend_{k}({decl}) {{ return take_{k}(own_{k}{', ' + names if ps else ''}); }}")
    host.append(f"extern \"C\" {ret} take_{k}(F{k}* f{', ' + decl if ps else ''}) {{ return f({names}); }}")
    host.append(f"extern \"C\" {ret} host_{k}({decl}) {{ unsigned long h = {k}; {mixes} host_saw = h; "
                f"unsigned long q = h, *r = &q; return {fill_of(ret)}; }}")
    fills = " ".join(f"{t} a{i} = {fill_of(t)};" for i, t in enumerate(ps))
    check = [f"unsigned long h = {k}; {mixes}", "module_reset(); host_saw = 0;",
             f"{ret} got = f({names});",
             "unsigned long q = h; r = &q;", f"{ret} want = {fill_of(ret)};",
             f"unsigned long g, w; {{ unsigned long h = 1; {mix_of(ret, 'got')} g = h; }}",
             f"{{ unsigned long h = 1; {mix_of(ret, 'want')} w = h; }}",
             f"report({k}, saw() == h, host_saw == h, g == w);"]
    ways = [f'm.get<F{k}>("mod_{k}")', f'm.get<F{k}*()>("give_{k}")()', f'm.get<F{k}>("lend_{k}")']
    if plain:
        back = f'm.get<{ret}(F{k}*{", " + ", ".join(ps) if ps else ""})>("back_{k}")(host_{k}{", " + names if ps else ""})'
        check.append(f"{{ {ret} got = {back}; unsigned long h = 1; {mix_of(ret, 'got')} report({k}, true, true, h == w); }}")
    calls.append(f"{{ unsigned long seed = {rng.getrandbits(60)}, *r = &seed; {fills} "
                 f"for (F{k}* f : {{ {', '.join(ways)} }}) {{ if (!f) {{ puts(m.why(\"mod_{k}\").c_str()); ++bad; continue; }} "
                 f"{' '.join(check)} }} }}")

COMMON = "static unsigned long next(unsigned long* r) { *r = *r * 6364136223846793005ul + 1442695040888963407ul; return *r >> 16; }\n"
common = COMMON + "\n".join(shared)
print('#include "jit/ftlc_jit.h"\n#include <cstdio>')
print("#define _Bool bool")
print(common)
print("static unsigned long host_saw; static int bad, done;")
print("static void report(int k, bool a, bool b, bool c) { ++done; if (!(a && b && c)) { ++bad; "
      'printf("mod_%d: arguments to the module %s, to the host %s, result %s\\n", k, a ? "ok" : "WRONG", '
      'b ? "ok" : "WRONG", c ? "ok" : "WRONG"); } }')
print("\n".join(host))
chunks = [common[i:i + 8000] for i in range(0, len(common), 8000)]
text = "\n".join(module)
chunks += ["\nunsigned long module_saw; unsigned long saw(void) { return module_saw; } void reset(void) { module_saw = 0; }\n"]
chunks += [text[i:i + 8000] for i in range(0, len(text), 8000)]
print("static const char* const parts[] = {")
for c in chunks:
    print(f'R"~~({c})~~",')
print("};")
print("int main(int argc, char** argv) {\n  if (argc < 3) return 2;\n  auto ftlc = FtlcJit::Compiler::helper(argv[1]);")
for k in range(count):
    for name in ("host", "take"):
        print(f'  ftlc->symbols["{name}_{k}"] = reinterpret_cast<void*>(&{name}_{k});')
print("""  std::string source;
  for (const char* p : parts) source += p;
  auto r = ftlc->compile(source, {"c", {argv[2], "-w"}});
  if (!r) return puts(r.log.c_str()), 1;
  FtlcJit::Module& m = *r.module;
  auto* saw = m.get<unsigned long()>("saw");
  auto* module_reset = m.get<void()>("reset");""")
print("\n".join("  " + c for c in calls))
print('  printf("%d calls, %d wrong\\n", done, bad);\n  return bad != 0;\n}')
