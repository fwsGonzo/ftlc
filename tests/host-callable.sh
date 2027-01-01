#!/usr/bin/env bash
# Usage: tests/host-callable.sh <ftlc for riscv64-rva23-linux>: with --host-callable, an emulator that hosts the program
# reads its std::vectors as libstdc++'s and calls its function pointers. Needs qemu-riscv64 and readelf.
set -u
cc=$(realpath "$1") || exit 2
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
cd "$tmp" || exit 2
export FTLC_NOCACHE=1
run() { timeout 60 qemu-riscv64 -cpu rv64,v=true,vext_spec=v1.0,zba=true,zbb=true,zbs=true,zcb=true,zfa=true,zicond=true "$@"; }
pass=0 fail=0
check() { if [ "$2" = "$3" ]; then pass=$((pass + 1)); else echo "FAIL $1: expected '$3', got '$2'"; fail=$((fail + 1)); fi; }
# The words of a vector are its begin, end and end of storage after every operation. GCC's output is the expected one.
cat > vector.cpp <<'C'
#include <vector>
#include <string>
#include <memory>
#include <algorithm>
#include <list>
#include <cstdio>
#include <cstring>
#include <stdexcept>
static int live;
struct T { int a; std::string s; T(int x) : a(x), s(std::to_string(x)) { live++; } T(const T& o) : a(o.a), s(o.s) { live++; }
  T(T&& o) : a(o.a), s(std::move(o.s)) { live++; } T& operator=(const T&) = default; T& operator=(T&&) = default; ~T() { live--; }
  bool operator==(const T& o) const { return a == o.a && s == o.s; } bool operator<(const T& o) const { return a < o.a; } };
struct P { float x, y, z; bool operator==(const P&) const = default; };
template <class V> void check(const V& v, const char* w) {
  const char* q[3]; memcpy(q, &v, 24);
  using E = typename V::value_type;
  bool ok = q[0] == (const char*)v.data() && q[1] == q[0] + v.size() * sizeof(E) && q[2] == q[0] + v.capacity() * sizeof(E);
  if (!ok) printf("LAYOUT %s\n", w), exit(1);
}
template <class E, class F> void run(const char* name, F mk) {
  std::vector<E> v; check(v, "empty");
  for (int i = 0; i < 20; i++) { v.push_back(mk(i)); check(v, "push"); }
  v.emplace_back(mk(77)); v.pop_back(); check(v, "pop");
  v.insert(v.begin() + 3, mk(100)); check(v, "insert"); v.insert(v.end(), 5, mk(7)); check(v, "insert n");
  std::list<E> l{mk(1), mk(2), mk(3)}; v.insert(v.begin() + 1, l.begin(), l.end()); check(v, "insert range");
  v.erase(v.begin()); v.erase(v.begin() + 2, v.begin() + 5); check(v, "erase");
  auto w = v; check(w, "copy"); if (!(w == v)) puts("copy !="); w.resize(3, mk(0)); check(w, "shrink"); w.resize(50, mk(9)); check(w, "grow");
  w.shrink_to_fit(); check(w, "fit"); v = w; check(v, "assign"); w.clear(); check(w, "clear"); if (!w.empty() || w.size()) puts("not empty");
  w.assign(4, mk(5)); check(w, "assign n"); w.assign(l.begin(), l.end()); check(w, "assign range"); w = {mk(4), mk(2), mk(8), mk(6)}; check(w, "il");
  std::sort(w.begin(), w.end(), [](const E& a, const E& b) { if constexpr (requires { a < b; }) return a < b; else return a.x < b.x; });
  auto m = std::move(v); check(m, "move"); check(v, "moved"); m.swap(v); check(v, "swap"); v.reserve(200); check(v, "reserve");
  size_t n = 0; for (auto& x : v) n++, (void)x; for (auto i = v.rbegin(); i != v.rend(); ++i) n++;
  w.emplace(w.begin() + 1, mk(3)); w.emplace(w.end(), mk(1)); check(w, "emplace"); w.back() = mk(2); w.front() = mk(1);
  bool thrown = false; try { (void)v.at(v.size()); } catch (const std::out_of_range&) { thrown = true; }
  std::vector<std::vector<E>> vv(3, w); check(vv, "nested"); vv.push_back(v); vv = std::vector(vv); check(vv, "nested 2"); std::erase_if(v, [&](const E& e) { return e == mk(9); }); check(v, "erase_if");
  printf("%s %zu %zu %zu %zu %d\n", name, n, v.size(), w.size(), vv[3].size(), thrown);
}
int main() {
  run<int>("int", [](int i) { return i; }); run<char>("char", [](int i) { return (char)i; }); run<double>("double", [](int i) { return double(i); });
  run<P>("P", [](int i) { return P{float(i), 1, 2}; }); run<T>("T", [](int i) { return T(i); }); run<std::string>("string", [](int i) { return std::string(i, 'x') + "abc"; });
  std::vector<std::unique_ptr<int>> u; for (int i = 0; i < 9; i++) u.push_back(std::make_unique<int>(i)); u.erase(u.begin()); check(u, "u"); u.insert(u.begin(), std::make_unique<int>(4)); check(u, "u2");
  std::vector<bool> b(5); b.push_back(true); b.flip(); b.insert(b.begin(), true); int c = 0; for (bool x : b) c += x;
  static constexpr int ce = [] { std::vector<int> v; for (int i = 0; i < 30; i++) v.push_back(i); v.pop_back(); v.erase(v.begin()); std::vector<int> w = v; w.resize(40); int s = 0; for (int x : w) s += x; return s + int(w.size()); }();
  printf("%zu %d live %d consteval %d\n", u.size(), c, live, ce);
}
C
cat > want <<'T'
int 100 3 6 50 1
char 100 3 6 50 1
double 100 3 6 50 1
P 100 3 6 50 1
T 100 3 6 50 1
string 100 3 6 50 1
9 6 live 0 consteval 446
T
# The program has an allocator of its own, where an aligned block is expensive: vectors only ask for what malloc gives.
cat > alloc.cpp <<'C'
#include <cstdio>
#include <vector>
struct Big { long w[32]; };
static int aligned;
extern "C" void* aligned_alloc(unsigned long, unsigned long) { aligned++; return nullptr; }
int main() {
    std::vector<Big> v;
    for (long i = 0; i < 40; i++) v.push_back(Big{{i}});
    long sum = 0;
    for (auto& b : v) sum += b.w[0];
    printf("%ld %d\n", sum, aligned);
}
C
cat > function.cpp <<'C'
#include <cstdio>
static int twice(int x) { return 2 * x; }
struct Timer { int (*callback)(int); };
static const Timer table[] = {{twice}, {[](int x) { return x + 1; }}};
int main() {
    for (auto& t : table) {
        int (*volatile f)(int) = t.callback;
        unsigned long a = (unsigned long)f;
        printf("%d %d %d\n", f(20), a >= 0x401000 && a < 0x481000, (int)(a & 3));
    }
}
C
# size(), empty(), capacity() and clear() read two fields: a vector that a call returns is still made once.
cat > once.cpp <<'C'
#include <cstdio>
#include <vector>
struct Big { int w[5]; };
static int calls;
[[gnu::noinline]] static std::vector<Big> make(int n) { calls++; return std::vector<Big>(n); }
[[gnu::noinline]] static std::vector<Big>& same(std::vector<Big>& v) { calls++; return v; }
static const std::size_t global = make(5).size();
struct Holder { std::vector<Big> v; Holder* self() { calls++; return this; } };
int main() {
    printf("%zu %d\n", global, calls);
    calls = 0;
    const std::size_t& bound = make(3).size();
    printf("%zu %zu %d %d %d\n", bound, make(3).capacity(), make(2).empty(), make(0).empty(), calls);
    calls = 0;
    std::vector<Big> a(1), b(2);
    std::size_t n = (a.empty() ? a : same(b)).size();
    same(a).clear();
    printf("%zu %zu %d\n", n, a.size(), calls);
    std::vector<std::vector<Big>> rows{make(1), make(2)};
    int i = 0;
    n = rows[i++].size();
    printf("%zu %d\n", n, i);
    calls = 0;
    Holder h{make(4)};
    n = h.self()->self()->self()->self()->self()->self()->self()->self()->self()->self()->self()->self()->self()->self()
            ->self()->self()->self()->self()->v.size();
    printf("%zu %d\n", n, calls);
}
C
# The host finds data by its symbol, and tools that rewrite the file by the symbol's section.
section_of() {
    local n; n=$(readelf -sW "$1" | awk -v n="$2" '$8 == n { print $7 }')
    readelf -SW "$1" | sed -n "s/^ *\[ *$n\] \([^ ]*\).*/\1/p"
}
cat > data.cpp <<'C'
extern "C" {
__attribute__((used, retain)) extern const unsigned constant = 3;
__attribute__((used, retain)) unsigned variable = 4;
__attribute__((used, retain)) unsigned zero = 0;
}
int main() { return constant + variable + zero - 7; }
C
for o in -O0 -O2 -O3; do
    (
        "$cc" $o -w -std=c++23 --host-callable vector.cpp -o vector$o; run ./vector$o > vector$o.log 2>&1
        "$cc" $o -w -std=c++23 --host-callable -mno-rvv alloc.cpp -o alloc$o; run ./alloc$o > alloc$o.log 2>&1
        "$cc" $o -w -std=c++23 --host-callable function.cpp -o function$o; run ./function$o > function$o.log 2>&1
        "$cc" $o -w -std=c++23 --host-callable once.cpp -o once$o; run ./once$o > once$o.log 2>&1
        "$cc" $o -w --host-callable -Wl,--undefined=constant,--undefined=variable,--undefined=zero data.cpp -o data$o
        for n in constant variable zero; do echo "$n $(section_of data$o $n)"; done > data$o.log 2>&1
    ) &
done
wait
# A link that goes on from the last one's parsed files knows the functions the host calls, also those of the changed file.
mkdir -m 700 relink; mkdir relink/run
cat > relink/a.cpp <<'C'
extern "C" __attribute__((used)) int host_a(int x) { return x + 1; }
int c(int);
int main() { return c(0); }
C
echo 'extern "C" __attribute__((used)) int host_b(int x) { return x + 2; }' > relink/b.cpp
echo 'int c(int x) { return x; }' > relink/c.cpp
(
    cd relink || exit 2
    unset FTLC_NOCACHE; export XDG_RUNTIME_DIR=$PWD/run FTLC_RELINK=test; chmod 700 run
    each() { for f; do "$cc" -w --host-callable -c $f.cpp || exit 1; done; }
    link() { "$cc" -w --host-callable a.o b.o c.o -o out > log 2>&1; }
    each a b c; link
    for k in 1 2; do
        echo "extern \"C\" __attribute__((used)) int host_b$k(int x) { return x * $k; }" >> b.cpp; each b; link
    done
    # the attribute alone is a change
    sed -i 's/__attribute__((used)) int host_b1/__attribute__((root)) int host_b1/' b.cpp; each b; link
    grep -c 'went on' log; cp out resumed; rm -f run/ftlc/*.sock; link
    cmp out resumed && readelf -sW resumed | grep -o 'host_[ab][0-9]*$' | sort -u | tr '\n' ' '
    readelf -sW resumed | grep -o '__ftl_entry.root.*'
    rm -f run/ftlc/*.sock
) > relink.log 2>&1
check "relink" "$(cat relink.log)" $'1\nhost_a host_b host_b1 host_b2 __ftl_entry.root.host_b1'
# The attribute root: tests/host-root.sh runs such functions. It is for what the host can name, also on a declaration alone.
cat > root.cpp <<'C'
extern "C" [[ftlc::root]] int one(int);
extern "C" int one(int x) { return x; }
extern "C" __attribute__((used, root)) int two(int x) { return x; }
extern "C" __attribute__((used)) int not_root(int x) { return x; }
#if __has_attribute(root) && __has_cpp_attribute(ftlc::root)
int main() {}
#endif
C
"$cc" -Wall -Werror --host-callable root.cpp -o root > root.log 2>&1
readelf -sW root 2>&1 | grep -o '__ftl_entry.root.*' | sort | tr '\n' ' ' >> root.log
check "root" "$(cat root.log)" '__ftl_entry.root.one __ftl_entry.root.two '
echo '__attribute__((root)) int mangled(int x) { return x; } int main() {}' > mangled.cpp
"$cc" --host-callable mangled.cpp -o mangled > mangled.log 2>&1
check "root without a name" "$(grep -c "'mangled' has the attribute 'root', but no name" mangled.log)" 1
for o in -O0 -O2 -O3; do
    check "$o vector" "$(cat vector$o.log)" "$(cat want)"
    check "$o alloc" "$(cat alloc$o.log)" "780 0"
    check "$o function" "$(cat function$o.log)" $'40 1 0\n21 1 0'
    check "$o once" "$(cat once$o.log)" $'5 1\n3 3 0 1 4\n2 0 2\n1 1\n4 19'
    check "$o data" "$(cat data$o.log)" $'constant .rodata\nvariable .data\nzero .bss'
done
echo "$pass passed, $fail failed"
[ $fail -eq 0 ]
