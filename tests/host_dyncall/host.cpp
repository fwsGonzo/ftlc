// host <elf>: each function of the guest with inline dyncalls (i_, and r_ for a root) and through the address of the
// stubs (a_) has to give the same: in the interpreter and in each translator that libriscv is built with, also when the
// host's functions call back in.
#include <libriscv/dyncall.hpp>
#include <libriscv/machine.hpp>
#include <libriscv/rv32i_instr.hpp>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace riscv; using M = Machine<RISCV64>;
static int bad = 0, done = 0, depth = 0; static const char* mode = ""; static uint64_t again = 0, counted = 0;
template <class A, class B> void eq(const std::string& n, A a, B b) { ++done; if (!(a == A(b))) { ++bad; if (bad < 20) std::cout << "FAIL " << n << " (" << mode << ")" << (again ? " (called back)" : "") << ": " << a << " != " << b << "\n"; } }
struct Shape { unsigned in, out, fp; };   // (fp: of the floating-point registers, how many the call may change)
static const Shape shapes[] = {{1, 0, 0}, {2, 1, 0}, {8, 1, 0}, {1, 1, 2}, {1, 1, 8}, {2, 2, 0}, {1, 1, 0}, {2, 0, 0}, {2, 1, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 2}, {1, 0, 1}, {1, 1, 1}, {0, 1, 0}};
static uint64_t hash(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; return h ^ h >> 29; }
static void call(CPU<RISCV64>& cpu, rv32i_instruction i) {
  M& m = cpu.machine(); const unsigned n = i.Itype.imm, k = n == 4095 ? 14 : n; const Shape& s = shapes[k];
  auto& r = cpu.registers(); uint64_t h = n + 1, a[8]; double f[8];
  if (Dyncall::is_counted(i.whole)) {   // (not in a stub)
    ++counted;
    // (a result that is not read need not be counted, and 4 is in fa0)
    if (Dyncall::inputs(i.whole) != s.in || Dyncall::outputs(i.whole) > s.out || Dyncall::floats(i.whole) != (s.fp > 0)) { ++bad; std::cout << "FAIL counts of " << n << "\n"; }
  }
  for (int j = 0; j < 8; ++j) a[j] = cpu.reg(10 + j), f[j] = r.getfl(10 + j).f64;
  const float f0 = r.getfl(10).f32[0];
  if (again && depth < 2) { ++depth; m.preempt(10000000ull, again, long(depth)); --depth; }
  // a0, a1 and the registers of floating-point arguments and results are the host's to change, whatever it gives back.
  cpu.reg(10) = 0xBAD00BAD00BAD0ull, cpu.reg(11) = 0xBAD11BAD11BAD1ull;
  for (unsigned j = 0; j < s.fp; ++j) r.getfl(10 + j).f64 = -7e77 - j * 1e77;
  for (unsigned j = 0; j < s.in && k != 5 && k != 7 && k != 8; ++j) h = hash(h, (k == 2 || k == 4) ? a[j] : uint64_t(int32_t(a[j])));
  switch (k) {
    case 0: break;
    case 1: cpu.reg(10) = int64_t(int32_t(h)); break;
    case 3: r.getfl(10).set_float(float(f0 * 0.5 + f[1] * 0.25 + int32_t(a[0]))); break;
    case 4: { double d = double(int64_t(a[0]) % 1000); for (int j = 0; j < 8; ++j) d = d * 0.5 + f[j] * (j + 1); r.getfl(10).set_double(d); break; }
    case 5: cpu.reg(10) = a[0] + 1, cpu.reg(11) = hash(a[1], m.memory.template read<uint8_t>(a[0] + 3)) >> 8; break;
    case 7: for (int j = 0; j < 3; ++j) m.memory.template write<uint64_t>(a[0] + 8 * j, hash(h + j, uint32_t(a[1]))); break;
    case 8: for (unsigned j = 0; j < uint32_t(a[1]); ++j) { auto v = m.memory.template read<uint64_t>(a[0] + 8 * j); h = hash(h, v); m.memory.template write<uint64_t>(a[0] + 8 * j, h); } cpu.reg(10) = h; break;
    case 9: cpu.reg(10) = h & 255; break;
    case 10: cpu.reg(10) = h >> 8, r.getfl(10).set_double(int32_t(h) * 0.5); break;
    case 11: r.getfl(10).set_float(int16_t(h)), r.getfl(11).set_float(int16_t(h >> 16)); break;
    case 12: r.getfl(10).set_float(int16_t(h)); break;
    case 13: cpu.reg(10) = uint32_t(h), r.getfl(10).set_float(int16_t(h)); break;
    default: cpu.reg(10) = h;
  }
}
static const Instruction<RISCV64> instruction{call, [](char* b, size_t n, const CPU<RISCV64>&, rv32i_instruction) { return snprintf(b, n, "dyncall"); }};
int main(int argc, char** argv) {
  std::ifstream f(argv[1], std::ios::binary); std::vector<uint8_t> bin((std::istreambuf_iterator<char>(f)), {});
  CPU<RISCV64>::on_unimplemented_instruction = [](rv32i_instruction i) -> const Instruction<RISCV64>& {
    return Dyncall::valid(i.whole) ? instruction : CPU<RISCV64>::get_unimplemented_instruction(); };
  for (const char* which : {"interpreter", "translation", "asmjit"}) {
    mode = which; const bool translate = mode[0] == 't', jit = mode[0] == 'a';
    MachineOptions<RISCV64> options; options.memory_max = 64ull << 20, options.stack_size = 1ul << 20, options.use_shared_execute_segments = false;
#ifdef RISCV_BINARY_TRANSLATION
    options.translate_enabled = translate, options.translation_cache = false, options.translate_enable_embedded = false;
#endif
#ifdef RISCV_ASMJIT
    options.asmjit_enabled = jit;
#endif
    M m{bin, options};
    const auto& code = m.cpu.current_execute_segment();
    if (translate != code.is_binary_translated() || jit != code.is_asmjit_translated()) { std::cout << "without " << mode << "\n"; continue; }
    m.setup_linux_syscalls(); m.setup_linux({"guest"}, {"LC_ALL=C"}); m.simulate(50000000ull);
    auto call = [&](const std::string& n, long x) -> long {
      auto at = m.address_of(n.c_str()); if (!at) { std::cout << "no " << n << "\n"; ++bad; return 0; }
      for (int r : {8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}) m.cpu.reg(r) = 0xDEAD0000DEAD0000ull + r;
      try { return m.vmcall<100000000ull>(at, x); } catch (const std::exception& e) { ++bad; std::cout << "FAIL " << n << " (" << mode << "): " << e.what() << "\n"; return -1; } };
    for (int pass = 0; pass < 2; ++pass) {
      again = pass ? m.address_of("again") : 0;
      for (const char* n : {"leaf", "ints", "floats", "structs", "memory", "frames", "branches", "partly"})
        for (long x = -6; x < 40; ++x) {
          const long want = call(std::string("a_") + n, x);
          eq(std::string("inline ") + n, call(std::string("i_") + n, x), want); eq(std::string("root ") + n, call(std::string("r_") + n, x), want);
        }
      again = 0;
    }
    eq("other file", call("other_file", 3), long(int32_t(hash(hash(2, 3), 5))) + 4096 - 3);
    for (const char* n : {"a_leaf", "i_leaf", "r_leaf", "a_ints", "i_ints", "r_ints"}) { call(n, 3); if (!translate && !jit) std::cout << n << " " << m.instruction_counter() << "\n"; }
    for (int x = -6; x < 40; ++x) {
      const double a = x * 1.5, b = 0.25 - x; const uint64_t v = uint64_t(int64_t(x));
      auto kept = [&](const char* n, double want) { m.vmcall<1000ull>(m.address_of(n), a, b, x); eq(n, m.cpu.registers().getfl(10).f64, want + a * 2 + b); };
      kept("keep_mixed", double(int64_t(hash(11, v) >> 8) % 1000)), kept("keep_vec", int16_t(hash(12, v))), kept("keep_one", int16_t(hash(13, v)));
      kept("keep_unread", 0), kept("keep_tagged", int32_t(hash(14, v))), kept("keep_int", int32_t(hash(hash(2, v), 1)));
    }
    m.vmcall<1000ull>(m.address_of("keep"), 1.5); eq("keep", m.cpu.registers().getfl(10).f64, 1.5);
    if (!translate && !jit) std::cout << "keep " << m.instruction_counter() << "\n";
  }
  if (!counted) ++bad, std::cout << "FAIL: no counted dyncalls\n";
  std::cout << done - bad << " of " << done << " right\n"; return bad != 0;
}
