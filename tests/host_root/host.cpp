// host <elf>: calls each function; "plain" and "rooted" must agree; a nested preempt() must not disturb its caller.
#include <libriscv/machine.hpp>
#include <fstream>
#include <iostream>
#include <iterator>
#include <cstring>
using namespace riscv; using M = Machine<RISCV64>;
static int bad = 0, done = 0, depth = 0; static uint64_t nested = 0;
template <class A, class B> void eq(const char* n, A a, B b) { ++done; if (!(a == A(b))) ++bad, std::cout << "FAIL " << n << ": " << a << " != " << b << "\n"; }
struct Result { bool a = false, b = false; int n = 0; };
int main(int argc, char** argv) {
  std::ifstream f(argv[1], std::ios::binary); std::vector<uint8_t> bin((std::istreambuf_iterator<char>(f)), {});
  M m{bin, {.memory_max = 64ull << 20, .stack_size = 1ul << 20}};
  m.setup_linux_syscalls(); m.setup_linux({"guest"}, {"LC_ALL=C"});
  M::install_syscall_handler(500, [](M& m) {
    auto [a, b] = m.sysargs<long, long>();
    if (nested && depth < 3) { ++depth; long r = m.preempt(1000000ull, nested, depth, 2, 3, long(0), 1.5f); ++depth; depth -= 2; (void)r; }
    m.set_result(a * 7 + b);
  });
  auto call = [&](const char* n, auto... a) -> long {
    auto at = m.address_of(n); if (!at) { std::cout << "no " << n << "\n"; ++bad; return 0; }
    // what a call leaves in the saved registers is its own business: make them garbage first
    for (int r : {8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}) m.cpu.reg(r) = 0xDEAD0000DEAD0000ull + r;
    return m.vmcall<10000000ull>(at, a...); };
  auto count = [&] { return m.instruction_counter(); };
  m.simulate(50000000ull);
  for (int pass = 0; pass < 2; ++pass) {
    if (pass) nested = m.address_of("shared");
    Result r1, r2; const uint64_t at = m.memory.mmap_allocate(4096);
    auto with = [&](const char* n, Result& r, int x) { m.copy_to_guest(at, &r, sizeof r); long v = call(n, x, 5, 9, at, 2.5f); m.copy_from_guest(&r, at, sizeof r); return v; };
    for (int x = -3; x < 20; ++x) { long a = with("plain", r1, x), b = with("rooted", r2, x); eq("work", b, a); eq("work.n", r2.n, r1.n); eq("work.a", r2.a, r1.a); eq("work.b", r2.b, true); }
    eq("leaf", call("leaf", 5), 16);
    call("fp", 2.5, 4.0f); eq("fp", m.cpu.registers().getfl(10).f64, 10.0);
    call("nothing");
    eq("strings", call("strings", std::string("hello").c_str(), Result{true, false, 7}), 5007);
    call("pair", 1.25, 4); eq("pair.x", m.cpu.registers().getfl(10).f64, 2.5); eq("pair.y", int(m.cpu.reg(10)), 5);
    { m.cpu.reset_stack_pointer(); auto& c = m.cpu; c.reg(2) -= 16; m.memory.write<uint64_t>(c.reg(2), 9); m.memory.write<uint64_t>(c.reg(2) + 8, 10);
      for (int i = 0; i < 8; ++i) c.reg(10 + i) = i + 1; c.reg(1) = m.memory.exit_address();
      m.simulate_with<true>(1000000, 0, m.address_of("many")); eq("many", long(c.reg(10)), 385); }
    eq("aligned", call("aligned", 70l), 7); eq("big", call("big", 3l), 6);
    for (long x = 0; x < 9; ++x) {
      auto h = [](long a, long b) { return a * 7 + b; };
      auto sh = [&](long x) { return h(x, 1) * 3 + h(x, 2) * 5 + h(x, 3) * 7; }; auto by = [&](long x) { return h(x, 4) * h(x, 5) + x; };
      long rest = h(x, 9) * 11 + h(x, 8) * 13 + h(x, 7) * 17;
      eq("shared", call("shared", x), sh(x)); eq("calls_shared", call("calls_shared", x), sh(x) + sh(x + 1) + rest);
      eq("by_address", call("by_address", x), by(x)); eq("calls_address", call("calls_address", x), by(x) + by(x + 1) + rest);
      uint64_t p = m.vmcall<1000000ull>(m.address_of("address_of")); eq("pointer", long(m.vmcall<1000000ull>(p, x)), by(x));
      eq("catches", call("catches", x), h(x, 0) > 5 ? 102 : 1); eq("unwinds", call("unwinds", x), x ? 42 : 0);
    }
    eq("early", call("early", 3l), -3); eq("early 2", call("early", 12l), 5); eq("rec", call("rec", 15l), 610);
  }
  nested = 0;
  // another way out than a return would still be right, so count the instructions too
  Result r; for (const char* n : {"plain", "rooted", "leaf", "nothing", "shared", "early"}) { call(n, 3, 5, 9, r, 2.5f); std::cout << n << " " << count() << "\n"; }
  std::cout << done - bad << " of " << done << " right\n"; return bad != 0;
}
