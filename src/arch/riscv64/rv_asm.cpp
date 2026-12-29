// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "arch/riscv64/rv_asm.h"
#include "arch/riscv64/riscv64_asm.h"

#include <cctype>

namespace Ftl {
namespace {
using namespace Rv64;

constexpr StringView x_names[] = {"zero", "ra", "sp", "gp", "tp",  "t0",  "t1", "t2", "s0", "s1", "a0",
                                  "a1",   "a2", "a3", "a4", "a5",  "a6",  "a7", "s2", "s3", "s4", "s5",
                                  "s6",   "s7", "s8", "s9", "s10", "s11", "t3", "t4", "t5", "t6"};
constexpr StringView f_names[] = {"ft0", "ft1", "ft2",  "ft3",  "ft4", "ft5", "ft6",  "ft7",  "fs0",  "fs1", "fa0",
                                  "fa1", "fa2", "fa3",  "fa4",  "fa5", "fa6", "fa7",  "fs2",  "fs3",  "fs4", "fs5",
                                  "fs6", "fs7", "fs8",  "fs9",  "fs10", "fs11", "ft8", "ft9", "ft10", "ft11"};
constexpr StringView v_names[] = {"v0",  "v1",  "v2",  "v3",  "v4",  "v5",  "v6",  "v7",  "v8",  "v9",  "v10",
                                  "v11", "v12", "v13", "v14", "v15", "v16", "v17", "v18", "v19", "v20", "v21",
                                  "v22", "v23", "v24", "v25", "v26", "v27", "v28", "v29", "v30", "v31"};

// The operands of an instruction, one letter each:
//   d s t   integer rd, rs1, rs2           D S T R  floating-point rd, rs1, rs2, rs3       e  rd and rs1, one register
//   c       integer rs1 and rs2, the same  C        floating-point rs1 and rs2, the same
//   j       12-bit immediate               > <      6- and 5-bit shift count               u  20-bit immediate
//   o q     offset(rs1), load and store    O        (rs1), a zero offset allowed           p  branch target
//   E Z     CSR, 5-bit immediate at rs1    m        optional rounding mode                 F  fli constant
//   v w x   vector vd, vs2, vs1            W        vs2 and vs1, the same register         M  optional v0.t
//   i y Y   signed, unsigned 5-bit immediate at rs1, unsigned 6-bit immediate (vror.vi)    0  v0
struct Insn {
    StringView name;
    const char* ops;
    u32 word;
};
constexpr u32 r_(u32 op, u32 f3, u32 f7) { return f7 << 25 | f3 << 12 | op; }
constexpr u32 i_(u32 op, u32 f3, u32 imm = 0) { return imm << 20 | f3 << 12 | op; }
constexpr u32 f_(u32 f7, u32 f3 = 0, u32 rs2 = 0) { return f7 << 25 | rs2 << 20 | f3 << 12 | 0x53; }
constexpr u32 amo_(u32 f5, u32 f3) { return f5 << 27 | f3 << 12 | 0x2F; }
constexpr Insn insns[] = {
    {"add", "dst", r_(0x33, 0, 0)}, {"add", "dsj", i_(0x13, 0)}, {"sub", "dst", r_(0x33, 0, 0x20)},
    {"sll", "dst", r_(0x33, 1, 0)}, {"sll", "ds>", i_(0x13, 1)}, {"slt", "dst", r_(0x33, 2, 0)}, {"slt", "dsj", i_(0x13, 2)},
    {"sltu", "dst", r_(0x33, 3, 0)}, {"sltu", "dsj", i_(0x13, 3)}, {"xor", "dst", r_(0x33, 4, 0)}, {"xor", "dsj", i_(0x13, 4)},
    {"srl", "dst", r_(0x33, 5, 0)}, {"srl", "ds>", i_(0x13, 5)}, {"sra", "dst", r_(0x33, 5, 0x20)},
    {"sra", "ds>", i_(0x13, 5, 0x400)}, {"or", "dst", r_(0x33, 6, 0)}, {"or", "dsj", i_(0x13, 6)},
    {"and", "dst", r_(0x33, 7, 0)}, {"and", "dsj", i_(0x13, 7)}, {"addw", "dst", r_(0x3B, 0, 0)}, {"addw", "dsj", i_(0x1B, 0)},
    {"subw", "dst", r_(0x3B, 0, 0x20)}, {"sllw", "dst", r_(0x3B, 1, 0)}, {"sllw", "ds<", i_(0x1B, 1)},
    {"srlw", "dst", r_(0x3B, 5, 0)}, {"srlw", "ds<", i_(0x1B, 5)}, {"sraw", "dst", r_(0x3B, 5, 0x20)},
    {"sraw", "ds<", i_(0x1B, 5, 0x400)},
    {"addi", "dsj", i_(0x13, 0)}, {"slti", "dsj", i_(0x13, 2)}, {"sltiu", "dsj", i_(0x13, 3)}, {"xori", "dsj", i_(0x13, 4)},
    {"ori", "dsj", i_(0x13, 6)}, {"andi", "dsj", i_(0x13, 7)}, {"slli", "ds>", i_(0x13, 1)}, {"srli", "ds>", i_(0x13, 5)},
    {"srai", "ds>", i_(0x13, 5, 0x400)}, {"addiw", "dsj", i_(0x1B, 0)}, {"slliw", "ds<", i_(0x1B, 1)},
    {"srliw", "ds<", i_(0x1B, 5)}, {"sraiw", "ds<", i_(0x1B, 5, 0x400)},
    {"lb", "do", i_(0x03, 0)}, {"lh", "do", i_(0x03, 1)}, {"lw", "do", i_(0x03, 2)}, {"ld", "do", i_(0x03, 3)},
    {"lbu", "do", i_(0x03, 4)}, {"lhu", "do", i_(0x03, 5)}, {"lwu", "do", i_(0x03, 6)},
    {"sb", "tq", i_(0x23, 0)}, {"sh", "tq", i_(0x23, 1)}, {"sw", "tq", i_(0x23, 2)}, {"sd", "tq", i_(0x23, 3)},
    {"flh", "Do", i_(0x07, 1)}, {"flw", "Do", i_(0x07, 2)}, {"fld", "Do", i_(0x07, 3)},
    {"fsh", "Tq", i_(0x27, 1)}, {"fsw", "Tq", i_(0x27, 2)}, {"fsd", "Tq", i_(0x27, 3)},
    {"beq", "stp", i_(0x63, 0)}, {"bne", "stp", i_(0x63, 1)}, {"blt", "stp", i_(0x63, 4)}, {"bge", "stp", i_(0x63, 5)},
    {"bltu", "stp", i_(0x63, 6)}, {"bgeu", "stp", i_(0x63, 7)}, {"bgt", "tsp", i_(0x63, 4)}, {"ble", "tsp", i_(0x63, 5)},
    {"bgtu", "tsp", i_(0x63, 6)}, {"bleu", "tsp", i_(0x63, 7)}, {"beqz", "sp", i_(0x63, 0)}, {"bnez", "sp", i_(0x63, 1)},
    {"bltz", "sp", i_(0x63, 4)}, {"bgez", "sp", i_(0x63, 5)}, {"bgtz", "tp", i_(0x63, 4)}, {"blez", "tp", i_(0x63, 5)},
    {"lui", "du", 0x37}, {"auipc", "du", 0x17},
    {"jalr", "s", i_(0x67, 0) | 1 << 7}, {"jalr", "o", i_(0x67, 0) | 1 << 7}, {"jalr", "ds", i_(0x67, 0)},
    {"jalr", "do", i_(0x67, 0)}, {"jalr", "dsj", i_(0x67, 0)}, {"jr", "s", i_(0x67, 0)}, {"jr", "o", i_(0x67, 0)},
    {"jr", "sj", i_(0x67, 0)}, {"ret", "", 0x00008067},
    {"mv", "ds", i_(0x13, 0)}, {"move", "ds", i_(0x13, 0)}, {"not", "ds", i_(0x13, 4, 0xFFF)}, {"neg", "dt", r_(0x33, 0, 0x20)},
    {"negw", "dt", r_(0x3B, 0, 0x20)}, {"sext.w", "ds", i_(0x1B, 0)}, {"seqz", "ds", i_(0x13, 3, 1)},
    {"snez", "dt", r_(0x33, 3, 0)}, {"sltz", "ds", r_(0x33, 2, 0)}, {"sgtz", "dt", r_(0x33, 2, 0)},
    {"sgt", "dts", r_(0x33, 2, 0)}, {"sgtu", "dts", r_(0x33, 3, 0)}, {"zext.b", "ds", i_(0x13, 7, 255)}, {"nop", "", 0x13},
    {"ecall", "", 0x73}, {"scall", "", 0x73}, {"ebreak", "", 0x00100073}, {"sbreak", "", 0x00100073},
    {"fence.i", "", 0x100F}, {"fence.tso", "", 0x8330000F}, {"pause", "", 0x0100000F},
    {"mret", "", 0x30200073}, {"sret", "", 0x10200073}, {"wfi", "", 0x10500073}, {"wrs.nto", "", 0x00D00073},
    {"wrs.sto", "", 0x01D00073}, {"sfence.vma", "", 0x12000073}, {"sfence.vma", "s", 0x12000073},
    {"sfence.vma", "st", 0x12000073}, {"ntl.p1", "", 0x00200033}, {"ntl.pall", "", 0x00300033}, {"ntl.s1", "", 0x00400033},
    {"ntl.all", "", 0x00500033},
    {"cbo.inval", "O", i_(0x0F, 2, 0)}, {"cbo.clean", "O", i_(0x0F, 2, 1)}, {"cbo.flush", "O", i_(0x0F, 2, 2)},
    {"cbo.zero", "O", i_(0x0F, 2, 4)}, {"prefetch.i", "P", i_(0x13, 6, 0)}, {"prefetch.r", "P", i_(0x13, 6, 1)},
    {"prefetch.w", "P", i_(0x13, 6, 3)},
    {"csrrw", "dEs", i_(0x73, 1)}, {"csrrs", "dEs", i_(0x73, 2)}, {"csrrc", "dEs", i_(0x73, 3)}, {"csrrw", "dEZ", i_(0x73, 5)},
    {"csrrs", "dEZ", i_(0x73, 6)}, {"csrrc", "dEZ", i_(0x73, 7)}, {"csrrwi", "dEZ", i_(0x73, 5)}, {"csrrsi", "dEZ", i_(0x73, 6)},
    {"csrrci", "dEZ", i_(0x73, 7)}, {"csrr", "dE", i_(0x73, 2)}, {"csrw", "Es", i_(0x73, 1)}, {"csrs", "Es", i_(0x73, 2)},
    {"csrc", "Es", i_(0x73, 3)}, {"csrw", "EZ", i_(0x73, 5)}, {"csrs", "EZ", i_(0x73, 6)}, {"csrc", "EZ", i_(0x73, 7)},
    {"csrwi", "EZ", i_(0x73, 5)}, {"csrsi", "EZ", i_(0x73, 6)}, {"csrci", "EZ", i_(0x73, 7)},
    {"rdcycle", "d", i_(0x73, 2, 0xC00)}, {"rdtime", "d", i_(0x73, 2, 0xC01)}, {"rdinstret", "d", i_(0x73, 2, 0xC02)},
    {"frcsr", "d", i_(0x73, 2, 3)}, {"frsr", "d", i_(0x73, 2, 3)}, {"fscsr", "s", i_(0x73, 1, 3)}, {"fscsr", "ds", i_(0x73, 1, 3)},
    {"frrm", "d", i_(0x73, 2, 2)}, {"fsrm", "s", i_(0x73, 1, 2)}, {"fsrm", "ds", i_(0x73, 1, 2)}, {"fsrmi", "Z", i_(0x73, 5, 2)},
    {"fsrmi", "dZ", i_(0x73, 5, 2)}, {"frflags", "d", i_(0x73, 2, 1)}, {"fsflags", "s", i_(0x73, 1, 1)},
    {"fsflags", "ds", i_(0x73, 1, 1)}, {"fsflagsi", "Z", i_(0x73, 5, 1)}, {"fsflagsi", "dZ", i_(0x73, 5, 1)},
    // M
    {"mul", "dst", r_(0x33, 0, 1)}, {"mulh", "dst", r_(0x33, 1, 1)}, {"mulhsu", "dst", r_(0x33, 2, 1)},
    {"mulhu", "dst", r_(0x33, 3, 1)}, {"div", "dst", r_(0x33, 4, 1)}, {"divu", "dst", r_(0x33, 5, 1)},
    {"rem", "dst", r_(0x33, 6, 1)}, {"remu", "dst", r_(0x33, 7, 1)}, {"mulw", "dst", r_(0x3B, 0, 1)},
    {"divw", "dst", r_(0x3B, 4, 1)}, {"divuw", "dst", r_(0x3B, 5, 1)}, {"remw", "dst", r_(0x3B, 6, 1)},
    {"remuw", "dst", r_(0x3B, 7, 1)},
    // A, Zacas; .aq, .rl and .aqrl are read apart
    {"lr.w", "dO", amo_(2, 2)}, {"lr.d", "dO", amo_(2, 3)}, {"sc.w", "dtO", amo_(3, 2)}, {"sc.d", "dtO", amo_(3, 3)},
    {"amoswap.w", "dtO", amo_(1, 2)}, {"amoadd.w", "dtO", amo_(0, 2)}, {"amoxor.w", "dtO", amo_(4, 2)},
    {"amoand.w", "dtO", amo_(12, 2)}, {"amoor.w", "dtO", amo_(8, 2)}, {"amomin.w", "dtO", amo_(16, 2)},
    {"amomax.w", "dtO", amo_(20, 2)}, {"amominu.w", "dtO", amo_(24, 2)}, {"amomaxu.w", "dtO", amo_(28, 2)},
    {"amoswap.d", "dtO", amo_(1, 3)}, {"amoadd.d", "dtO", amo_(0, 3)}, {"amoxor.d", "dtO", amo_(4, 3)},
    {"amoand.d", "dtO", amo_(12, 3)}, {"amoor.d", "dtO", amo_(8, 3)}, {"amomin.d", "dtO", amo_(16, 3)},
    {"amomax.d", "dtO", amo_(20, 3)}, {"amominu.d", "dtO", amo_(24, 3)}, {"amomaxu.d", "dtO", amo_(28, 3)},
    {"amocas.w", "dtO", amo_(5, 2)}, {"amocas.d", "dtO", amo_(5, 3)}, {"amocas.q", "dtO", amo_(5, 4)},
    // Zba, Zbb, Zbs, Zbc, Zicond
    {"add.uw", "dst", r_(0x3B, 0, 4)}, {"zext.w", "ds", r_(0x3B, 0, 4)}, {"sh1add", "dst", r_(0x33, 2, 0x10)},
    {"sh2add", "dst", r_(0x33, 4, 0x10)}, {"sh3add", "dst", r_(0x33, 6, 0x10)}, {"sh1add.uw", "dst", r_(0x3B, 2, 0x10)},
    {"sh2add.uw", "dst", r_(0x3B, 4, 0x10)}, {"sh3add.uw", "dst", r_(0x3B, 6, 0x10)}, {"slli.uw", "ds>", i_(0x1B, 1, 0x080)},
    {"andn", "dst", r_(0x33, 7, 0x20)}, {"orn", "dst", r_(0x33, 6, 0x20)}, {"xnor", "dst", r_(0x33, 4, 0x20)},
    {"clz", "ds", i_(0x13, 1, 0x600)}, {"ctz", "ds", i_(0x13, 1, 0x601)}, {"cpop", "ds", i_(0x13, 1, 0x602)},
    {"clzw", "ds", i_(0x1B, 1, 0x600)}, {"ctzw", "ds", i_(0x1B, 1, 0x601)}, {"cpopw", "ds", i_(0x1B, 1, 0x602)},
    {"sext.b", "ds", i_(0x13, 1, 0x604)}, {"sext.h", "ds", i_(0x13, 1, 0x605)}, {"zext.h", "ds", r_(0x3B, 4, 4)},
    {"min", "dst", r_(0x33, 4, 5)}, {"minu", "dst", r_(0x33, 5, 5)}, {"max", "dst", r_(0x33, 6, 5)}, {"maxu", "dst", r_(0x33, 7, 5)},
    {"rol", "dst", r_(0x33, 1, 0x30)}, {"ror", "dst", r_(0x33, 5, 0x30)}, {"ror", "ds>", i_(0x13, 5, 0x600)},
    {"rori", "ds>", i_(0x13, 5, 0x600)}, {"rolw", "dst", r_(0x3B, 1, 0x30)}, {"rorw", "dst", r_(0x3B, 5, 0x30)},
    {"rorw", "ds<", i_(0x1B, 5, 0x600)}, {"roriw", "ds<", i_(0x1B, 5, 0x600)}, {"orc.b", "ds", i_(0x13, 5, 0x287)},
    {"rev8", "ds", i_(0x13, 5, 0x6B8)},
    {"bclr", "dst", r_(0x33, 1, 0x24)}, {"bext", "dst", r_(0x33, 5, 0x24)}, {"binv", "dst", r_(0x33, 1, 0x34)},
    {"bset", "dst", r_(0x33, 1, 0x14)}, {"bclr", "ds>", i_(0x13, 1, 0x480)}, {"bext", "ds>", i_(0x13, 5, 0x480)},
    {"binv", "ds>", i_(0x13, 1, 0x680)}, {"bset", "ds>", i_(0x13, 1, 0x280)}, {"bclri", "ds>", i_(0x13, 1, 0x480)},
    {"bexti", "ds>", i_(0x13, 5, 0x480)}, {"binvi", "ds>", i_(0x13, 1, 0x680)}, {"bseti", "ds>", i_(0x13, 1, 0x280)},
    {"clmul", "dst", r_(0x33, 1, 5)}, {"clmulh", "dst", r_(0x33, 3, 5)}, {"clmulr", "dst", r_(0x33, 2, 5)},
    {"czero.eqz", "dst", r_(0x33, 5, 7)}, {"czero.nez", "dst", r_(0x33, 7, 7)},
    // F, D, Zfa, Zfhmin
    {"fadd.s", "DSTm", f_(0x00)}, {"fsub.s", "DSTm", f_(0x04)}, {"fmul.s", "DSTm", f_(0x08)}, {"fdiv.s", "DSTm", f_(0x0C)},
    {"fadd.d", "DSTm", f_(0x01)}, {"fsub.d", "DSTm", f_(0x05)}, {"fmul.d", "DSTm", f_(0x09)}, {"fdiv.d", "DSTm", f_(0x0D)},
    {"fsqrt.s", "DSm", f_(0x2C)}, {"fsqrt.d", "DSm", f_(0x2D)},
    {"fsgnj.s", "DST", f_(0x10)}, {"fsgnjn.s", "DST", f_(0x10, 1)}, {"fsgnjx.s", "DST", f_(0x10, 2)},
    {"fsgnj.d", "DST", f_(0x11)}, {"fsgnjn.d", "DST", f_(0x11, 1)}, {"fsgnjx.d", "DST", f_(0x11, 2)},
    {"fmv.s", "DC", f_(0x10)}, {"fneg.s", "DC", f_(0x10, 1)}, {"fabs.s", "DC", f_(0x10, 2)},
    {"fmv.d", "DC", f_(0x11)}, {"fneg.d", "DC", f_(0x11, 1)}, {"fabs.d", "DC", f_(0x11, 2)},
    {"fmin.s", "DST", f_(0x14)}, {"fmax.s", "DST", f_(0x14, 1)}, {"fmin.d", "DST", f_(0x15)}, {"fmax.d", "DST", f_(0x15, 1)},
    {"fminm.s", "DST", f_(0x14, 2)}, {"fmaxm.s", "DST", f_(0x14, 3)}, {"fminm.d", "DST", f_(0x15, 2)},
    {"fmaxm.d", "DST", f_(0x15, 3)}, {"feq.s", "dST", f_(0x50, 2)}, {"flt.s", "dST", f_(0x50, 1)}, {"fle.s", "dST", f_(0x50, 0)},
    {"feq.d", "dST", f_(0x51, 2)}, {"flt.d", "dST", f_(0x51, 1)}, {"fle.d", "dST", f_(0x51, 0)},
    {"fgt.s", "dTS", f_(0x50, 1)}, {"fge.s", "dTS", f_(0x50, 0)}, {"fgt.d", "dTS", f_(0x51, 1)}, {"fge.d", "dTS", f_(0x51, 0)},
    {"fleq.s", "dST", f_(0x50, 4)}, {"fltq.s", "dST", f_(0x50, 5)}, {"fleq.d", "dST", f_(0x51, 4)}, {"fltq.d", "dST", f_(0x51, 5)},
    {"fclass.s", "dS", f_(0x70, 1)}, {"fclass.d", "dS", f_(0x71, 1)},
    {"fcvt.w.s", "dSm", f_(0x60, 0, 0)}, {"fcvt.wu.s", "dSm", f_(0x60, 0, 1)}, {"fcvt.l.s", "dSm", f_(0x60, 0, 2)},
    {"fcvt.lu.s", "dSm", f_(0x60, 0, 3)}, {"fcvt.w.d", "dSm", f_(0x61, 0, 0)}, {"fcvt.wu.d", "dSm", f_(0x61, 0, 1)},
    {"fcvt.l.d", "dSm", f_(0x61, 0, 2)}, {"fcvt.lu.d", "dSm", f_(0x61, 0, 3)}, {"fcvt.s.w", "Dsm", f_(0x68, 0, 0)},
    {"fcvt.s.wu", "Dsm", f_(0x68, 0, 1)}, {"fcvt.s.l", "Dsm", f_(0x68, 0, 2)}, {"fcvt.s.lu", "Dsm", f_(0x68, 0, 3)},
    {"fcvt.d.w", "Ds", f_(0x69, 0, 0)}, {"fcvt.d.wu", "Ds", f_(0x69, 0, 1)}, {"fcvt.d.l", "Dsm", f_(0x69, 0, 2)},
    {"fcvt.d.lu", "Dsm", f_(0x69, 0, 3)}, {"fcvt.s.d", "DSm", f_(0x20, 0, 1)}, {"fcvt.d.s", "DS", f_(0x21, 0, 0)},
    {"fcvtmod.w.d", "dSm", f_(0x61, 0, 8)}, {"fmv.x.w", "dS", f_(0x70)}, {"fmv.x.s", "dS", f_(0x70)}, {"fmv.x.d", "dS", f_(0x71)},
    {"fmv.w.x", "Ds", f_(0x78)}, {"fmv.s.x", "Ds", f_(0x78)}, {"fmv.d.x", "Ds", f_(0x79)},
    {"fli.s", "DF", f_(0x78, 0, 1)}, {"fli.d", "DF", f_(0x79, 0, 1)},
    {"fround.s", "DSm", f_(0x20, 0, 4)}, {"froundnx.s", "DSm", f_(0x20, 0, 5)}, {"fround.d", "DSm", f_(0x21, 0, 4)},
    {"froundnx.d", "DSm", f_(0x21, 0, 5)},
    {"fmadd.s", "DSTRm", 0x43}, {"fmsub.s", "DSTRm", 0x47}, {"fnmsub.s", "DSTRm", 0x4B}, {"fnmadd.s", "DSTRm", 0x4F},
    {"fmadd.d", "DSTRm", 0x02000043}, {"fmsub.d", "DSTRm", 0x02000047}, {"fnmsub.d", "DSTRm", 0x0200004B},
    {"fnmadd.d", "DSTRm", 0x0200004F},
    {"fmv.x.h", "dS", f_(0x72)}, {"fmv.h.x", "Ds", f_(0x7A)}, {"fcvt.s.h", "DS", f_(0x20, 0, 2)},
    {"fcvt.h.s", "DSm", f_(0x22, 0, 0)}, {"fcvt.d.h", "DS", f_(0x21, 0, 2)}, {"fcvt.h.d", "DSm", f_(0x22, 0, 1)},
};

// The vector instructions of one major form: name, funct6 and the operand forms it has.
enum VForm : u32 {
    VV = 1, VX = 2, VI = 4, VF = 8, VU = 16 /* .vi with an unsigned immediate */, VS = 32, MM = 64, WV = 128, WX = 256,
    WI = 512, WF = 1024, Acc = 2048 /* vd, vs1, vs2 */, NoMask = 4096, Carry = 8192 /* .vvm: v0 is the last operand */,
    CarryOpt = 16384 /* .vv and .vvm */,
};
struct VInsn {
    StringView name;
    u8 group, f6;  // group: 0 OPI, 1 OPM, 2 OPF
    u32 forms;
};
constexpr u32 vxi = VV | VX | VI, vxu = VV | VX | VU, wxu = WV | WX | WI;
constexpr VInsn vinsns[] = {
    {"vadd", 0, 0x00, vxi}, {"vandn", 0, 0x01, VV | VX}, {"vsub", 0, 0x02, VV | VX}, {"vrsub", 0, 0x03, VX | VI},
    {"vminu", 0, 0x04, VV | VX}, {"vmin", 0, 0x05, VV | VX}, {"vmaxu", 0, 0x06, VV | VX}, {"vmax", 0, 0x07, VV | VX},
    {"vand", 0, 0x09, vxi}, {"vor", 0, 0x0A, vxi}, {"vxor", 0, 0x0B, vxi}, {"vrgather", 0, 0x0C, vxu},
    {"vrgatherei16", 0, 0x0E, VV}, {"vslideup", 0, 0x0E, VX | VU}, {"vslidedown", 0, 0x0F, VX | VU},
    {"vadc", 0, 0x10, vxi | Carry}, {"vmadc", 0, 0x11, vxi | CarryOpt}, {"vsbc", 0, 0x12, VV | VX | Carry},
    {"vmsbc", 0, 0x13, VV | VX | CarryOpt}, {"vror", 0, 0x14, VV | VX}, {"vrol", 0, 0x15, VV | VX},
    {"vmerge", 0, 0x17, vxi | Carry}, {"vmseq", 0, 0x18, vxi}, {"vmsne", 0, 0x19, vxi}, {"vmsltu", 0, 0x1A, VV | VX},
    {"vmslt", 0, 0x1B, VV | VX}, {"vmsleu", 0, 0x1C, vxi}, {"vmsle", 0, 0x1D, vxi}, {"vmsgtu", 0, 0x1E, VX | VI},
    {"vmsgt", 0, 0x1F, VX | VI}, {"vsaddu", 0, 0x20, vxi}, {"vsadd", 0, 0x21, vxi}, {"vssubu", 0, 0x22, VV | VX},
    {"vssub", 0, 0x23, VV | VX}, {"vsll", 0, 0x25, vxu}, {"vsmul", 0, 0x27, VV | VX}, {"vsrl", 0, 0x28, vxu},
    {"vsra", 0, 0x29, vxu}, {"vssrl", 0, 0x2A, vxu}, {"vssra", 0, 0x2B, vxu}, {"vnsrl", 0, 0x2C, wxu}, {"vnsra", 0, 0x2D, wxu},
    {"vnclipu", 0, 0x2E, wxu}, {"vnclip", 0, 0x2F, wxu}, {"vwredsumu", 0, 0x30, VS}, {"vwredsum", 0, 0x31, VS},
    {"vwsll", 0, 0x35, vxu},
    {"vredsum", 1, 0x00, VS}, {"vredand", 1, 0x01, VS}, {"vredor", 1, 0x02, VS}, {"vredxor", 1, 0x03, VS},
    {"vredminu", 1, 0x04, VS}, {"vredmin", 1, 0x05, VS}, {"vredmaxu", 1, 0x06, VS}, {"vredmax", 1, 0x07, VS},
    {"vaaddu", 1, 0x08, VV | VX}, {"vaadd", 1, 0x09, VV | VX}, {"vasubu", 1, 0x0A, VV | VX}, {"vasub", 1, 0x0B, VV | VX},
    {"vslide1up", 1, 0x0E, VX}, {"vslide1down", 1, 0x0F, VX}, {"vmandn", 1, 0x18, MM}, {"vmand", 1, 0x19, MM},
    {"vmor", 1, 0x1A, MM}, {"vmxor", 1, 0x1B, MM}, {"vmorn", 1, 0x1C, MM}, {"vmnand", 1, 0x1D, MM}, {"vmnor", 1, 0x1E, MM},
    {"vmxnor", 1, 0x1F, MM}, {"vdivu", 1, 0x20, VV | VX}, {"vdiv", 1, 0x21, VV | VX}, {"vremu", 1, 0x22, VV | VX},
    {"vrem", 1, 0x23, VV | VX}, {"vmulhu", 1, 0x24, VV | VX}, {"vmul", 1, 0x25, VV | VX}, {"vmulhsu", 1, 0x26, VV | VX},
    {"vmulh", 1, 0x27, VV | VX}, {"vmadd", 1, 0x29, VV | VX | Acc}, {"vnmsub", 1, 0x2B, VV | VX | Acc},
    {"vmacc", 1, 0x2D, VV | VX | Acc}, {"vnmsac", 1, 0x2F, VV | VX | Acc}, {"vwaddu", 1, 0x30, VV | VX},
    {"vwadd", 1, 0x31, VV | VX}, {"vwsubu", 1, 0x32, VV | VX}, {"vwsub", 1, 0x33, VV | VX}, {"vwaddu", 1, 0x34, WV | WX},
    {"vwadd", 1, 0x35, WV | WX}, {"vwsubu", 1, 0x36, WV | WX}, {"vwsub", 1, 0x37, WV | WX}, {"vwmulu", 1, 0x38, VV | VX},
    {"vwmulsu", 1, 0x3A, VV | VX}, {"vwmul", 1, 0x3B, VV | VX}, {"vwmaccu", 1, 0x3C, VV | VX | Acc},
    {"vwmacc", 1, 0x3D, VV | VX | Acc}, {"vwmaccus", 1, 0x3E, VX | Acc}, {"vwmaccsu", 1, 0x3F, VV | VX | Acc},
    {"vfadd", 2, 0x00, VV | VF}, {"vfredusum", 2, 0x01, VS}, {"vfsub", 2, 0x02, VV | VF}, {"vfredosum", 2, 0x03, VS},
    {"vfmin", 2, 0x04, VV | VF}, {"vfredmin", 2, 0x05, VS}, {"vfmax", 2, 0x06, VV | VF}, {"vfredmax", 2, 0x07, VS},
    {"vfsgnj", 2, 0x08, VV | VF}, {"vfsgnjn", 2, 0x09, VV | VF}, {"vfsgnjx", 2, 0x0A, VV | VF}, {"vfslide1up", 2, 0x0E, VF},
    {"vfslide1down", 2, 0x0F, VF}, {"vfmerge", 2, 0x17, VF | Carry}, {"vmfeq", 2, 0x18, VV | VF}, {"vmfle", 2, 0x19, VV | VF},
    {"vmflt", 2, 0x1B, VV | VF}, {"vmfne", 2, 0x1C, VV | VF}, {"vmfgt", 2, 0x1D, VF}, {"vmfge", 2, 0x1F, VF},
    {"vfdiv", 2, 0x20, VV | VF}, {"vfrdiv", 2, 0x21, VF}, {"vfmul", 2, 0x24, VV | VF}, {"vfrsub", 2, 0x27, VF},
    {"vfmadd", 2, 0x28, VV | VF | Acc}, {"vfnmadd", 2, 0x29, VV | VF | Acc}, {"vfmsub", 2, 0x2A, VV | VF | Acc},
    {"vfnmsub", 2, 0x2B, VV | VF | Acc}, {"vfmacc", 2, 0x2C, VV | VF | Acc}, {"vfnmacc", 2, 0x2D, VV | VF | Acc},
    {"vfmsac", 2, 0x2E, VV | VF | Acc}, {"vfnmsac", 2, 0x2F, VV | VF | Acc}, {"vfwadd", 2, 0x30, VV | VF},
    {"vfwredusum", 2, 0x31, VS}, {"vfwsub", 2, 0x32, VV | VF}, {"vfwredosum", 2, 0x33, VS}, {"vfwadd", 2, 0x34, WV | WF},
    {"vfwsub", 2, 0x36, WV | WF}, {"vfwmul", 2, 0x38, VV | VF}, {"vfwmacc", 2, 0x3C, VV | VF | Acc},
    {"vfwnmacc", 2, 0x3D, VV | VF | Acc}, {"vfwmsac", 2, 0x3E, VV | VF | Acc}, {"vfwnmsac", 2, 0x3F, VV | VF | Acc},
};
// Bit 25 is the instruction's "unmasked"; an M in the operands clears it for v0.t.
constexpr u32 v_(u32 f6, u32 f3, u32 rs2 = 0, u32 rs1 = 0) {
    return f6 << 26 | 1u << 25 | rs2 << 20 | rs1 << 15 | f3 << 12 | 0x57;
}
constexpr Insn vmisc[] = {
    {"vmv.v.v", "vx", v_(0x17, 0)}, {"vmv.v.x", "vs", v_(0x17, 4)}, {"vmv.v.i", "vi", v_(0x17, 3)},
    {"vfmv.v.f", "vS", v_(0x17, 5)}, {"vmv.x.s", "dw", v_(0x10, 2)}, {"vmv.s.x", "vs", v_(0x10, 6)},
    {"vfmv.f.s", "Dw", v_(0x10, 1)}, {"vfmv.s.f", "vS", v_(0x10, 5)}, {"vcpop.m", "dwM", v_(0x10, 2, 0, 16)},
    {"vpopc.m", "dwM", v_(0x10, 2, 0, 16)}, {"vfirst.m", "dwM", v_(0x10, 2, 0, 17)}, {"vmsbf.m", "vwM", v_(0x14, 2, 0, 1)},
    {"vmsof.m", "vwM", v_(0x14, 2, 0, 2)}, {"vmsif.m", "vwM", v_(0x14, 2, 0, 3)}, {"viota.m", "vwM", v_(0x14, 2, 0, 16)},
    {"vid.v", "vM", v_(0x14, 2, 0, 17)}, {"vcompress.vm", "vwx", v_(0x17, 2)}, {"vror.vi", "vwYM", v_(0x14, 3)},
    {"vzext.vf8", "vwM", v_(0x12, 2, 0, 2)}, {"vsext.vf8", "vwM", v_(0x12, 2, 0, 3)}, {"vzext.vf4", "vwM", v_(0x12, 2, 0, 4)},
    {"vsext.vf4", "vwM", v_(0x12, 2, 0, 5)}, {"vzext.vf2", "vwM", v_(0x12, 2, 0, 6)}, {"vsext.vf2", "vwM", v_(0x12, 2, 0, 7)},
    {"vbrev8.v", "vwM", v_(0x12, 2, 0, 8)}, {"vrev8.v", "vwM", v_(0x12, 2, 0, 9)}, {"vbrev.v", "vwM", v_(0x12, 2, 0, 10)},
    {"vclz.v", "vwM", v_(0x12, 2, 0, 12)}, {"vctz.v", "vwM", v_(0x12, 2, 0, 13)}, {"vcpop.v", "vwM", v_(0x12, 2, 0, 14)},
    {"vfsqrt.v", "vwM", v_(0x13, 1, 0, 0)}, {"vfrsqrt7.v", "vwM", v_(0x13, 1, 0, 4)}, {"vfrec7.v", "vwM", v_(0x13, 1, 0, 5)},
    {"vfclass.v", "vwM", v_(0x13, 1, 0, 16)}, {"vfcvt.xu.f.v", "vwM", v_(0x12, 1, 0, 0)}, {"vfcvt.x.f.v", "vwM", v_(0x12, 1, 0, 1)},
    {"vfcvt.f.xu.v", "vwM", v_(0x12, 1, 0, 2)}, {"vfcvt.f.x.v", "vwM", v_(0x12, 1, 0, 3)},
    {"vfcvt.rtz.xu.f.v", "vwM", v_(0x12, 1, 0, 6)}, {"vfcvt.rtz.x.f.v", "vwM", v_(0x12, 1, 0, 7)},
    {"vfwcvt.xu.f.v", "vwM", v_(0x12, 1, 0, 8)}, {"vfwcvt.x.f.v", "vwM", v_(0x12, 1, 0, 9)},
    {"vfwcvt.f.xu.v", "vwM", v_(0x12, 1, 0, 10)}, {"vfwcvt.f.x.v", "vwM", v_(0x12, 1, 0, 11)},
    {"vfwcvt.f.f.v", "vwM", v_(0x12, 1, 0, 12)}, {"vfwcvt.rtz.xu.f.v", "vwM", v_(0x12, 1, 0, 14)},
    {"vfwcvt.rtz.x.f.v", "vwM", v_(0x12, 1, 0, 15)}, {"vfncvt.xu.f.w", "vwM", v_(0x12, 1, 0, 16)},
    {"vfncvt.x.f.w", "vwM", v_(0x12, 1, 0, 17)}, {"vfncvt.f.xu.w", "vwM", v_(0x12, 1, 0, 18)},
    {"vfncvt.f.x.w", "vwM", v_(0x12, 1, 0, 19)}, {"vfncvt.f.f.w", "vwM", v_(0x12, 1, 0, 20)},
    {"vfncvt.rod.f.f.w", "vwM", v_(0x12, 1, 0, 21)}, {"vfncvt.rtz.xu.f.w", "vwM", v_(0x12, 1, 0, 22)},
    {"vfncvt.rtz.x.f.w", "vwM", v_(0x12, 1, 0, 23)},
    {"vneg.v", "vwM", v_(0x03, 4)}, {"vnot.v", "vwM", v_(0x0B, 3, 0, 31)}, {"vwcvt.x.x.v", "vwM", v_(0x31, 6)},
    {"vwcvtu.x.x.v", "vwM", v_(0x30, 6)}, {"vncvt.x.x.w", "vwM", v_(0x2C, 4)}, {"vfneg.v", "vWM", v_(0x09, 1)},
    {"vfabs.v", "vWM", v_(0x0A, 1)}, {"vmmv.m", "vW", v_(0x19, 2)}, {"vmnot.m", "vW", v_(0x1D, 2)},
    {"vmclr.m", "V", v_(0x1B, 2)}, {"vmset.m", "V", v_(0x1F, 2)},
    {"vmsgt.vv", "vxwM", v_(0x1B, 0)}, {"vmsgtu.vv", "vxwM", v_(0x1A, 0)}, {"vmsge.vv", "vxwM", v_(0x1D, 0)},
    {"vmsgeu.vv", "vxwM", v_(0x1C, 0)}, {"vmfgt.vv", "vxwM", v_(0x1B, 1)}, {"vmfge.vv", "vxwM", v_(0x19, 1)},
    {"vmv1r.v", "vw", v_(0x27, 3, 0, 0)}, {"vmv2r.v", "vw", v_(0x27, 3, 0, 1)}, {"vmv4r.v", "vw", v_(0x27, 3, 0, 3)},
    {"vmv8r.v", "vw", v_(0x27, 3, 0, 7)},
};

constexpr Pair<StringView, u32> csrs[] = {
    {"fflags", 1}, {"frm", 2}, {"fcsr", 3}, {"vstart", 8}, {"vxsat", 9}, {"vxrm", 10}, {"vcsr", 15}, {"seed", 0x15},
    {"cycle", 0xC00}, {"time", 0xC01}, {"instret", 0xC02}, {"vl", 0xC20}, {"vtype", 0xC21}, {"vlenb", 0xC22},
    {"sstatus", 0x100}, {"sie", 0x104}, {"stvec", 0x105}, {"scounteren", 0x106}, {"senvcfg", 0x10A}, {"sscratch", 0x140},
    {"sepc", 0x141}, {"scause", 0x142}, {"stval", 0x143}, {"sip", 0x144}, {"stimecmp", 0x14D}, {"satp", 0x180},
    {"mvendorid", 0xF11}, {"marchid", 0xF12}, {"mimpid", 0xF13}, {"mhartid", 0xF14}, {"mstatus", 0x300}, {"misa", 0x301},
    {"medeleg", 0x302}, {"mideleg", 0x303}, {"mie", 0x304}, {"mtvec", 0x305}, {"mcounteren", 0x306}, {"menvcfg", 0x30A},
    {"mscratch", 0x340}, {"mepc", 0x341}, {"mcause", 0x342}, {"mtval", 0x343}, {"mip", 0x344}, {"mcycle", 0xB00},
    {"minstret", 0xB02},
};

struct RvAssembler {
    struct Label {
        String name;
        u32 stmt;
        usize pos;
    };
    struct Value {
        i64 v = 0;
        int rel = 0;  // how many times the code's own start is in v
        String sym;
    };
    String& out;
    Vec<AsmSymRef>* ext = nullptr;
    Vec<Label> labels;
    Vec<u8> grown;  // per statement: the size its jump needs
    Vec<Pair<usize, Value>> pcrel;
    String err;
    usize err_stmt = 0, max_align = 1;
    u32 stmt = 0, line = 0;
    bool rvc = true, last = false, changed = false;
    bool relocated = false;  // a relocated immediate is filled in later: the instruction keeps its 32-bit form
    Vec<bool> saved_rvc;

    explicit RvAssembler(String& o) : out(o) {}

    bool fail(const String& why) {
        if (err.empty()) err = why, err_stmt = line;
        return false;
    }
    void raw(u64 v, usize n) {
        for (usize k = 0; k < n; ++k) out += char(v >> 8 * k);
    }
    void ins(u32 w) {
        if (u16 c = rvc ? compressed(w) : u16{0}) raw(c, 2);
        else raw(w, 4);
    }
    void ref(char kind, const Value& v) {
        relocated = true;
        if (!ext) return void(fail("symbol '" + v.sym + "'"));
        if (last) ext->push_back({v.sym, v.v, u32(out.size()), line, kind});
    }

    // Expressions: numbers, characters, labels, and one other symbol plus or minus a number.
    static bool name_char(char c) { return std::isalnum(u8(c)) || c == '_' || c == '.' || c == '$'; }
    bool symbol(StringView n, Value& r) {
        bool local = std::all_of(n.begin(), n.end() - 1, [](char c) { return std::isdigit(u8(c)); }) && n.size() > 1;
        if (local && (n.back() == 'f' || n.back() == 'b')) {
            const Label* found = nullptr;
            for (const Label& l : labels) {
                if (l.name != n.substr(0, n.size() - 1)) continue;
                if (n.back() == 'b' ? l.stmt > stmt : l.stmt <= stmt || found) continue;
                found = &l;
            }
            if (!found) return fail("label '" + String(n) + "' is not defined");
            return r.v = i64(found->pos), r.rel = 1, true;
        }
        if (n == ".") return r.v = i64(out.size()), r.rel = 1, true;
        for (const Label& l : labels)
            if (l.name == n) return r.v = i64(l.pos), r.rel = 1, true;
        return r.sym = String(n), true;
    }
    bool primary(StringView& s, Value& r) {
        s = asm_trim(s);
        if (s.empty()) return false;
        char c = s[0];
        if (c == '(') {
            s.remove_prefix(1);
            if (!expr(s, r, 0)) return false;
            s = asm_trim(s);
            if (s.empty() || s[0] != ')') return false;
            return s.remove_prefix(1), true;
        }
        if (c == '-' || c == '+' || c == '~') {
            s.remove_prefix(1);
            if (!primary(s, r) || (c != '+' && (r.rel || !r.sym.empty()))) return false;
            if (c != '+') r.v = i64(c == '-' ? 0 - u64(r.v) : ~u64(r.v));
            return true;
        }
        if (c == '\'' && s.size() > 1) {
            bool esc = s[1] == '\\' && s.size() > 2;
            char x = s[esc ? 2 : 1];
            if (esc) x = x == 'n' ? '\n' : x == 't' ? '\t' : x == 'r' ? '\r' : x == '0' ? '\0' : x;
            s.remove_prefix(esc ? 3 : 2);
            if (!s.empty() && s[0] == '\'') s.remove_prefix(1);
            return r.v = u8(x), true;
        }
        if (!name_char(c)) return false;
        usize e = 0;
        while (e < s.size() && name_char(s[e])) ++e;
        StringView w = s.substr(0, e);
        s.remove_prefix(e);
        if (!std::isdigit(u8(c))) return symbol(w, r);
        if (w.size() > 1 && (w.back() == 'f' || w.back() == 'b') && !w.starts_with("0x") && !w.starts_with("0X")
            && w.find_first_not_of("0123456789") == w.size() - 1)
            return symbol(w, r);
        String t(w);
        while (!t.empty() && (t.back() == 'U' || t.back() == 'L' || t.back() == 'u' || t.back() == 'l')) t.pop_back();
        int base = 0;
        usize from = 0;
        if (t.starts_with("0b") || t.starts_with("0B")) base = 2, from = 2;
        char* end = nullptr;
        errno = 0;
        r.v = i64(std::strtoull(t.c_str() + from, &end, base));
        return end != t.c_str() + from && *end == 0 && errno == 0;
    }
    bool expr(StringView& s, Value& r, int level) {
        static constexpr StringView ops[4][3] = {{"|", "^", "&"}, {"<<", ">>", ""}, {"+", "-", ""}, {"*", "/", "%"}};
        if (level == 4) return primary(s, r);
        if (!expr(s, r, level + 1)) return false;
        for (;;) {
            s = asm_trim(s);
            StringView op;
            for (StringView o : ops[level])
                if (!o.empty() && s.starts_with(o)) op = o;
            if (op.empty()) return true;
            s.remove_prefix(op.size());
            Value b;
            if (!expr(s, b, level + 1)) return false;
            bool plain = !r.rel && !b.rel && r.sym.empty() && b.sym.empty();
            u64 x = u64(r.v), y = u64(b.v);
            if (op == "+") {
                if (!r.sym.empty() && !b.sym.empty()) return false;
                r.v = i64(x + y), r.rel += b.rel, r.sym += b.sym;
            } else if (op == "-") {
                if (!b.sym.empty()) return false;
                r.v = i64(x - y), r.rel -= b.rel;
            } else if (!plain || ((op == "/" || op == "%") && (!y || (r.v == INT64_MIN && b.v == -1)))) {
                return false;
            } else {
                r.v = op == "*" ? i64(x * y) : op == "/" ? r.v / b.v : op == "%" ? r.v % b.v : op == "|" ? i64(x | y)
                    : op == "^" ? i64(x ^ y) : op == "&" ? i64(x & y) : op == "<<" ? i64(x << (y & 63)) : i64(x >> (y & 63));
            }
        }
    }
    bool value(StringView s, Value& r) {
        r = {};
        return expr(s, r, 0) && asm_trim(s).empty();
    }
    bool number(StringView s, i64& v) {
        Value r;
        if (!value(s, r) || r.rel || !r.sym.empty()) return false;
        return v = r.v, true;
    }

    static bool reg(StringView s, char cls, u32& r) {
        int n;
        char c;
        if (!rv_register(asm_trim(s), n, c) || c != cls) return false;
        return r = u32(n), true;
    }
    static Vec<StringView> operands(StringView s) {
        Vec<StringView> v;
        if ((s = asm_trim(s)).empty()) return v;
        int depth = 0;
        usize from = 0;
        for (usize k = 0; k < s.size(); ++k) {
            if (s[k] == '(') ++depth;
            if (s[k] == ')') --depth;
            if (s[k] == '\'' && k + 1 < s.size()) k += s[k + 1] == '\\' ? 2 : 1;
            else if (s[k] == ',' && depth == 0) v.push_back(asm_trim(s.substr(from, k - from))), from = k + 1;
        }
        v.push_back(asm_trim(s.substr(from)));
        return v;
    }

    // A 12-bit immediate, or %lo, %pcrel_lo or %tprel_lo.
    bool low(StringView s, bool store, i64& v) {
        v = 0;
        if ((s = asm_trim(s)).empty()) return true;
        if (s[0] != '%') return number(s, v) && (fits12(v) || (v >= 0xFFFFF800 && v <= 0xFFFFFFFF && (v = i32(v), true)));
        usize open = s.find('(');
        if (open == StringView::npos || s.back() != ')') return false;
        StringView f = s.substr(0, open), arg = s.substr(open + 1, s.size() - open - 2);
        Value x;
        if (!value(arg, x)) return false;
        if (f == "%lo" || f == "%tprel_lo") {
            if (x.rel) return fail("the absolute address of code label '" + String(arg) + "'");
            if (x.sym.empty()) return v = lo12(x.v), true;
            return ref(f == "%lo" ? (store ? 's' : 'l') : store ? 'S' : 'L', x), true;
        }
        if (f != "%pcrel_lo") return false;
        if (x.rel != 1) return fail("'%pcrel_lo' takes the label of its auipc");
        for (const auto& [at, target] : pcrel) {
            if (i64(at) != x.v) continue;
            if (target.sym.empty()) return v = lo12(target.v - i64(at)), true;
            return ref(store ? 's' : 'l', target), true;
        }
        return last ? fail("'%pcrel_lo' of a label with no '%pcrel_hi'") : true;
    }
    bool high(StringView s, u32& word) {
        s = asm_trim(s);
        i64 v;
        if (s.empty()) return false;
        if (s[0] != '%') {
            if (!number(s, v) || v < 0 || v > 0xFFFFF) return false;
            return word |= u32(v) << 12, true;
        }
        usize open = s.find('(');
        if (open == StringView::npos || s.back() != ')') return false;
        StringView f = s.substr(0, open);
        Value x;
        if (!value(s.substr(open + 1, s.size() - open - 2), x)) return false;
        if (f == "%pcrel_hi" && (word & 0x7F) == 0x17) {
            pcrel.push_back({out.size(), x});
            if (x.sym.empty() && x.rel == 1) return word |= hi20(x.v - i64(out.size())) << 12, true;
            if (x.sym.empty()) return false;
            // The code and the data have fixed addresses below 2 GiB, so the absolute address will do.
            word = (word & ~0x7Fu) | 0x37;
            return ref('h', x), true;
        }
        if (f != "%hi" && f != "%tprel_hi") return false;
        if (x.rel) return fail("the absolute address of a code label");
        if (x.sym.empty()) return word |= hi20(x.v) << 12, true;
        return ref(f == "%hi" ? 'h' : 'H', x), true;
    }
    // off(reg), (reg); a zero offset only for the atomics.
    bool address(StringView s, bool store, bool zero, u32& word) {
        if (s.empty() || s.back() != ')') return false;
        usize open = s.rfind('(');
        u32 base;
        i64 v;
        if (open == StringView::npos || !reg(s.substr(open + 1, s.size() - open - 2), 'x', base)) return false;
        if (!low(s.substr(0, open), store, v) || (zero && v)) return false;
        word |= base << 15 | (store ? imm_s(i32(v)) : zero ? 0 : u32(v) << 20);
        return true;
    }
    static int rounding(StringView s) {
        static constexpr StringView names[] = {"rne", "rtz", "rdn", "rup", "rmm", "", "", "dyn"};
        for (int k = 0; k < 8; ++k)
            if (!s.empty() && s == names[k]) return k;
        return -1;
    }
    bool csr(StringView s, u32& word) {
        i64 v = -1;
        for (auto [n, c] : csrs)
            if (n == s) v = c;
        if (s.starts_with("hpmcounter") && number(s.substr(10), v)) v = v >= 3 && v < 32 ? 0xC00 + v : -1;
        if (s.starts_with("pmpcfg") && number(s.substr(6), v)) v = v >= 0 && v < 16 ? 0x3A0 + v : -1;
        if (s.starts_with("pmpaddr") && number(s.substr(7), v)) v = v >= 0 && v < 64 ? 0x3B0 + v : -1;
        if (v < 0 && !(!s.empty() && std::isdigit(u8(s[0])) && number(s, v))) return false;
        return v < 0 || v > 0xFFF ? false : (word |= u32(v) << 20, true);
    }

    // The jump at the end of word's operands, in the size its distance needs.
    bool jump_to(u32 word, StringView s) {
        Value t;
        if (!value(s, t)) return fail("jump target '" + String(s) + "'");
        bool jmp = (word & 0x7F) == 0x6F;
        if (!t.sym.empty()) {
            if (!jmp) return fail("a conditional branch to '" + t.sym + "', which this assembly does not define");
            ref('j', t);
            return raw(word, 4), true;
        }
        i64 off = t.rel ? t.v - i64(out.size()) : t.v;
        if (off & 1) return fail("jump target '" + String(s) + "' is odd");
        auto reach = [&](int bits) { return off >= -(i64{1} << (bits - 1)) && off < (i64{1} << (bits - 1)); };
        u8& size = grown[stmt];
        u8 need = rvc && compressed_branch(word) && reach(jmp ? 12 : 9) ? 2 : reach(jmp ? 21 : 13) ? 4 : 8;
        if (need > size) size = need, changed = true;
        if (size == 2 && !(rvc && compressed_branch(word))) size = 4, changed = true;
        if (size == 2) return raw(u32(compressed_branch(word) | (jmp ? imm_cj(off) : imm_cb(off))), 2), true;
        if (size == 4) return raw(word | (jmp ? imm_j(off) : imm_b(off)), 4), true;
        if (jmp || !(off -= 4, reach(21))) return fail("jump target '" + String(s) + "' is out of reach");
        return raw((word ^ 1u << 12) | imm_b(8), 4), raw(jal(0, off), 4), true;
    }

    enum class Try : u8 { No, Yes, Error };
    Try encode(const char* f, u32 w, const Vec<StringView>& a) {
        usize k = 0, n = a.size();
        usize refs = ext ? ext->size() : 0;
        relocated = false;
        auto no = [&] {
            if (ext) ext->resize(refs);
            return err.empty() ? Try::No : Try::Error;
        };
        for (; *f; ++f) {
            u32 r = 0;
            i64 v = 0;
            if (*f == 'm') {
                int rm = k < n ? rounding(a[k]) : 7;
                if (rm < 0) return no();
                k += k < n, w |= u32(rm) << 12;
                continue;
            }
            if (*f == 'M') {
                if (k == n) continue;
                if (a[k] != "v0.t") return no();
                w &= ~(1u << 25), ++k;
                continue;
            }
            if (k >= n) return no();
            StringView s = a[k++];
            auto need = [&](char cls, u32 at) { return reg(s, cls, r) && (w |= r << at, true); };
            auto range = [&](i64 lo, i64 hi, u32 at, u32 mask) {
                return number(s, v) && v >= lo && v <= hi && (w |= (u32(v) & mask) << at, true);
            };
            bool ok = false;
            switch (*f) {
                case 'd': ok = need('x', 7); break;
                case 's': ok = need('x', 15); break;
                case 't': ok = need('x', 20); break;
                case 'D': ok = need('f', 7); break;
                case 'S': ok = need('f', 15); break;
                case 'T': ok = need('f', 20); break;
                case 'R': ok = need('f', 27); break;
                case 'C': ok = need('f', 15) && need('f', 20); break;
                case 'v': ok = need('v', 7); break;
                case 'w': ok = need('v', 20); break;
                case 'x': ok = need('v', 15); break;
                case 'W': ok = need('v', 15) && need('v', 20); break;
                case 'V': ok = need('v', 7) && need('v', 15) && need('v', 20); break;
                case '0': ok = s == "v0"; break;
                case 'j': ok = low(s, false, v) && (w |= u32(v) << 20, true); break;
                case '>': ok = range(0, 63, 20, 63); break;
                case '<': ok = range(0, 31, 20, 31); break;
                case 'Z':
                case 'y': ok = range(0, 31, 15, 31); break;
                case 'i': ok = range(-16, 15, 15, 31); break;
                case 'Y': ok = range(0, 63, 15, 31) && (w |= u32(v >> 5) << 26, true); break;
                case 'u': ok = high(s, w); break;
                case 'E': ok = csr(s, w); break;
                case 'o': ok = address(s, false, false, w); break;
                case 'q': ok = address(s, true, false, w); break;
                case 'O': ok = address(s, false, true, w); break;
                case 'P': {
                    u32 x = 0;
                    ok = address(s, true, false, x) && !(x >> 7 & 31);
                    w |= x;
                    break;
                }
                case 'F': {
                    if (s == "min") ok = true, w |= 1 << 15;
                    else if (s == "inf") ok = true, w |= 30 << 15;
                    else if (s == "nan") ok = true, w |= 31 << 15;
                    else {
                        String t(s);
                        char* end = nullptr;
                        i32 x = fli_index(std::strtod(t.c_str(), &end));
                        ok = !t.empty() && !*end && x >= 0;
                        if (ok) w |= u32(x) << 15;
                    }
                    break;
                }
                case 'p':
                    if (k != n) return no();
                    return jump_to(w, s) ? Try::Yes : Try::Error;
                default: break;
            }
            if (!ok) return no();
        }
        if (k != n) return no();
        if (relocated) raw(w, 4);
        else ins(w);
        return Try::Yes;
    }

    bool vtype_of(const Vec<StringView>& a, usize k, u32& vt) {
        i64 v;
        if (k + 1 == a.size() && number(a[k], v) && v >= 0 && v < 1024) return vt = u32(v), true;
        vt = 0;
        bool sew = false;
        for (; k < a.size(); ++k) {
            StringView s = a[k];
            static constexpr StringView sews[] = {"e8", "e16", "e32", "e64"}, lmuls[] = {"m1", "m2", "m4", "m8", "", "mf8", "mf4", "mf2"};
            usize x = usize(std::ranges::find(sews, s) - sews), y = usize(std::ranges::find(lmuls, s) - lmuls);
            if (x < 4) vt |= u32(x) << 3, sew = true;
            else if (y < 8 && !s.empty()) vt |= u32(y);
            else if (s == "ta") vt |= 0x40;
            else if (s == "ma") vt |= 0x80;
            else if (s != "tu" && s != "mu") return false;
        }
        return sew;
    }
    // A vector load or store: vle32.v, vlse8.v, vluxei16.v, vlseg3e8.v, vl2re64.v, vs4r.v, vle8ff.v, ...
    Try vector_memory(StringView n, const Vec<StringView>& a) {
        if (!n.ends_with(".v") || n.size() < 5 || (n[1] != 'l' && n[1] != 's')) return Try::No;
        bool store = n[1] == 's';
        n = n.substr(2, n.size() - 4);
        u32 w = (store ? 0x27 : 0x07) | 1u << 25;
        auto digits = [&](i64& v) {
            usize e = 0;
            while (e < n.size() && std::isdigit(u8(n[e]))) ++e;
            if (!e) return false;
            number(n.substr(0, e), v), n.remove_prefix(e);
            return true;
        };
        auto width = [&](i64 v) {
            if (v != 8 && v != 16 && v != 32 && v != 64) return false;
            return w |= (v == 8 ? 0u : v == 16 ? 5u : v == 32 ? 6u : 7u) << 12, true;
        };
        i64 v = 0, nf = 1;
        if (n == "m") return encode("vO", w | 11 << 20, a);
        if (n == "e1") return encode("vO", w | 11 << 20, a);
        if (!n.empty() && std::isdigit(u8(n[0]))) {
            if (!digits(v) || !std::has_single_bit(u64(v)) || v > 8 || !n.starts_with('r')) return Try::No;
            n.remove_prefix(1);
            w |= u32(v - 1) << 29 | 8 << 20;
            if (store || n.empty()) return n.empty() ? encode("vO", w, a) : Try::No;
            if (!n.starts_with('e')) return Try::No;
            n.remove_prefix(1);
            return digits(v) && n.empty() && width(v) ? encode("vO", w, a) : Try::No;
        }
        bool strided = n.starts_with("se") && !n.starts_with("seg"), ux = n.starts_with("ux"), ox = n.starts_with("ox");
        n.remove_prefix(strided ? 1 : ux || ox ? 2 : 0);
        if (n.starts_with("sseg")) strided = true, n.remove_prefix(1);
        if (n.starts_with("seg")) {
            n.remove_prefix(3);
            if (!digits(nf) || nf < 2 || nf > 8) return Try::No;
        }
        if ((ux || ox) && n.starts_with("ei")) n.remove_prefix(2);
        else if (!(ux || ox) && n.starts_with("e")) n.remove_prefix(1);
        else return Try::No;
        if (!digits(v) || !width(v)) return Try::No;
        bool ff = n == "ff" && !store && !strided && !ux && !ox;
        if (!n.empty() && !ff) return Try::No;
        w |= u32(nf - 1) << 29 | (ux ? 1u : strided ? 2u : ox ? 3u : 0u) << 26 | (ff ? 16u << 20 : 0);
        return encode(strided ? "vOtM" : ux || ox ? "vOwM" : "vOM", w, a);
    }
    Try vector(StringView n, const Vec<StringView>& a) {
        if (n == "vsetvli" || n == "vsetivli") {
            u32 rd, rs, vt;
            i64 v = 0;
            bool imm = n == "vsetivli";
            if (a.size() < 3 || !reg(a[0], 'x', rd) || !vtype_of(a, 2, vt)) return Try::No;
            if (imm ? !number(a[1], v) || v < 0 || v > 31 : !reg(a[1], 'x', rs)) return Try::No;
            raw(imm ? vsetivli(rd, u32(v), vt) : vsetvli(rd, rs, vt), 4);
            return Try::Yes;
        }
        if (n == "vsetvl") return encode("dst", 0x80007057, a);
        for (const Insn& i : vmisc)
            if (i.name == n)
                if (Try t = encode(i.ops, i.word, a); t != Try::No) return t;
        usize dot = n.find('.');
        if (dot == StringView::npos) return Try::No;
        StringView base = n.substr(0, dot), form = n.substr(dot + 1);
        for (const VInsn& i : vinsns) {
            if (i.name != base) continue;
            static constexpr u32 f3s[3][3] = {{0, 4, 3}, {2, 6, 0}, {1, 5, 0}};
            u32 v = f3s[i.group][0], x = f3s[i.group][1];
            struct Form {
                StringView name;
                u32 bit, f3;
                char operand;
            };
            const Form forms[] = {{"vv", VV, v, 'x'}, {"vx", VX, x, 's'}, {"vi", VI, 3, 'i'}, {"vi", VU, 3, 'y'}, {"vf", VF, x, 'S'},
                                  {"vs", VS, v, 'x'}, {"mm", MM, v, 'x'}, {"wv", WV, v, 'x'}, {"wx", WX, x, 's'}, {"wi", WI, 3, 'y'},
                                  {"wf", WF, x, 'S'}};
            bool carry = i.forms & (Carry | CarryOpt) && form.size() == 3 && form[2] == 'm';
            if (i.forms & Carry && !carry) continue;
            for (const Form& f : forms) {
                if (!(i.forms & f.bit) || f.name != (carry ? form.substr(0, 2) : form)) continue;
                char ops[6] = {'v', 'w', f.operand, 'M', 0, 0};
                if (i.forms & Acc) ops[1] = f.operand, ops[2] = 'w';
                if (i.forms & CarryOpt || f.bit == MM) ops[3] = 0;
                if (carry) ops[3] = '0';
                return encode(ops, v_(i.f6, f.f3) & ~(carry ? 1u << 25 : 0u), a);
            }
        }
        if (n[0] == 'v' && (form.starts_with("vx") || form.starts_with("vi")) && a.size() >= 3) {
            // vmslt.vi and the like: x < k is x <= k - 1; vmsge.vx has no single instruction.
            static constexpr Pair<StringView, StringView> less[] = {
                {"vmslt", "vmsle.vi"}, {"vmsltu", "vmsleu.vi"}, {"vmsge", "vmsgt.vi"}, {"vmsgeu", "vmsgtu.vi"}};
            i64 v;
            for (auto [from, to] : less)
                if (form == "vi" && base == from && number(a[2], v) && v >= -15 && v <= 16) {
                    String k = std::to_string(v - 1);
                    Vec<StringView> b = a;
                    b[2] = k;
                    return vector(to, b);
                }
        }
        return vector_memory(n, a);
    }
    // c.addi and the like: the 32-bit instruction, which must have a 16-bit form.
    Try compact(StringView n, const Vec<StringView>& a) {
        n.remove_prefix(2);
        if (n == "unimp") return a.empty() ? (raw(0, 2), Try::Yes) : Try::No;
        Vec<StringView> b = a;
        String name(n);
        static constexpr StringView two[] = {"add", "addi", "addiw", "addw", "sub", "subw", "and", "andi", "or", "xor", "slli",
                                             "srli", "srai", "mul"};
        if (contains(two, n) && a.size() == 2) b.insert(b.begin() + 1, a[0]);
        if ((n == "not" || n == "zext.b" || n == "zext.h" || n == "zext.w" || n == "sext.b" || n == "sext.h") && a.size() == 1)
            b.push_back(a[0]);
        if (n == "addi16sp" || n == "addi4spn") name = "addi";
        if (n == "addi16sp" && a.size() == 2) b.insert(b.begin() + 1, a[0]);
        if (n.ends_with("sp") && n != "addi16sp") name.resize(name.size() - 2);
        if (n == "jalr" || n == "jr" || n == "j" || n == "beqz" || n == "bnez") grown[stmt] = max<u8>(grown[stmt], 2);
        usize at = out.size();
        bool was = exchange(rvc, true), ok = instruction(name, b);
        rvc = was;
        if (!ok) return Try::Error;
        if (out.size() != at + 2 && last) return fail("'c." + String(n) + "' has no 16-bit form for these operands"), Try::Error;
        return Try::Yes;
    }
    bool load_imm(u32 rd, i64 v) {
        ImmSeq s = imm_seq(rd, v);
        for (int k = 0; k < s.n; ++k) ins(s.w[k]);
        return true;
    }
    // The address of a symbol in rd: absolute for data, pc-relative for this assembly's own code.
    bool load_address(u32 rd, StringView s) {
        Value t;
        if (!value(s, t)) return false;
        if (t.sym.empty() && !t.rel) return load_imm(rd, t.v);
        if (!t.sym.empty()) {
            ref('h', t), raw(lui(rd, 0), 4);
            return ref('l', t), raw(addi(rd, rd, 0), 4), true;
        }
        i64 off = t.v - i64(out.size());
        return raw(auipc(rd, hi20(off)), 4), raw(addi(rd, rd, lo12(off)), 4), true;
    }
    bool raw_insn(const Vec<StringView>& a, StringView arg) {
        i64 v;
        usize sp = arg.find_first_of(" \t");
        StringView kind = arg.substr(0, sp);
        if (a.size() == 1 && number(arg, v)) return raw(u64(v), (v & 3) == 3 ? 4 : 2), true;
        if (a.size() == 2 && number(a[0], v) && (v == 2 || v == 4)) {
            i64 w;
            return number(a[1], w) && (raw(u64(w), usize(v)), true);
        }
        if (sp == StringView::npos) return false;
        Vec<StringView> b = operands(arg.substr(sp));
        static constexpr Pair<StringView, u32> opcodes[] = {
            {"LOAD", 0x03}, {"LOAD_FP", 0x07}, {"CUSTOM_0", 0x0B}, {"MISC_MEM", 0x0F}, {"OP_IMM", 0x13}, {"AUIPC", 0x17},
            {"OP_IMM_32", 0x1B}, {"STORE", 0x23}, {"STORE_FP", 0x27}, {"CUSTOM_1", 0x2B}, {"AMO", 0x2F}, {"OP", 0x33},
            {"LUI", 0x37}, {"OP_32", 0x3B}, {"MADD", 0x43}, {"MSUB", 0x47}, {"NMSUB", 0x4B}, {"NMADD", 0x4F}, {"OP_FP", 0x53},
            {"OP_V", 0x57}, {"CUSTOM_2", 0x5B}, {"BRANCH", 0x63}, {"JALR", 0x67}, {"JAL", 0x6F}, {"SYSTEM", 0x73}, {"CUSTOM_3", 0x7B}};
        auto field = [&](usize k, i64 top, u32 at, u32& w) {
            if (k >= b.size()) return false;
            i64 x = -1;
            for (auto [n, c] : opcodes)
                if (k == 0 && n == b[0]) x = c;
            if (x < 0 && !number(b[k], x)) return false;
            return x >= 0 && x <= top && (w |= u32(x) << at, true);
        };
        // The registers may be of either file.
        auto regs = [&](usize from, InitList<u32> at, u32& w) {
            for (u32 p : at) {
                int r;
                char c;
                if (from >= b.size()) return false;
                if (!rv_register(b[from], r, c)) return false;
                w |= u32(r) << p, ++from;
            }
            return true;
        };
        u32 w = 0;
        if (!field(0, 127, 0, w)) return false;
        auto rest = [&](usize k) { return Vec<StringView>(b.begin() + i64(k), b.end()); };
        if (kind == "r" || kind == "r4") {
            bool four = b.size() == 7;
            if (b.size() < 6 || !field(1, 7, 12, w) || !field(2, four ? 3 : 127, 25, w)) return false;
            return (four ? regs(3, {7, 15, 20, 27}, w) : b.size() == 6 && regs(3, {7, 15, 20}, w)) && (raw(w, 4), true);
        }
        i64 imm;
        if (kind == "i") {
            if (!field(1, 7, 12, w) || !regs(2, {7}, w)) return false;
            if (b.size() == 4) return address(b[3], false, false, w) && (raw(w, 4), true);
            return b.size() == 5 && regs(3, {15}, w) && low(b[4], false, imm) && (raw(w | u32(imm) << 20, 4), true);
        }
        if (kind == "s") return b.size() == 4 && field(1, 7, 12, w) && regs(2, {20}, w) && address(b[3], true, false, w) && (raw(w, 4), true);
        if (kind == "u") return b.size() == 3 && regs(1, {7}, w) && high(b[2], w) && (raw(w, 4), true);
        if (kind == "b" || kind == "sb") {
            grown[stmt] = max<u8>(grown[stmt], 4);
            return b.size() == 5 && field(1, 7, 12, w) && encode("stp", w, rest(2)) == Try::Yes;
        }
        if (kind == "j" || kind == "uj") {
            grown[stmt] = max<u8>(grown[stmt], 4);
            return b.size() == 3 && regs(1, {7}, w) && jump_to(w, b[2]);
        }
        return false;
    }

    bool instruction(StringView n, const Vec<StringView>& a) {
        auto bad = [&] {
            String text(n);
            for (usize k = 0; k < a.size(); ++k) text += (k ? ", " : " ") + String(a[k]);
            return fail("instruction '" + text + "'");
        };
        auto result = [&](Try t) { return t == Try::Yes ? true : bad(); };
        u32 rd = 0;
        i64 v = 0;
        if (n == "li") {
            if (a.size() != 2 || !reg(a[0], 'x', rd)) return bad();
            if (a[1].starts_with('%')) return result(encode("dj", i_(0x13, 0), a));
            return number(a[1], v) ? load_imm(rd, v) : bad();
        }
        if (n == "la" || n == "lla") return a.size() == 2 && reg(a[0], 'x', rd) && load_address(rd, a[1]) ? true : bad();
        if (n == "j" || (n == "jal" && a.size() == 1) || (n == "jal" && a.size() == 2)) {
            rd = n == "j" ? ZR : RA;
            if (a.empty() || (n == "j" && a.size() != 1) || (a.size() == 2 && !reg(a[0], 'x', rd))) return bad();
            return jump_to(jal(rd, 0), a.back());
        }
        if (n == "call" || n == "tail" || n == "jump") {
            u32 link = n == "call" ? RA : ZR, t = n == "call" ? RA : 6;
            if (a.empty() || a.size() > 2) return bad();
            bool two = a.size() == 2, own = two && n == "call";
            if (two && (n == "tail" || !reg(a[own ? 0 : 1], 'x', t))) return bad();
            if (own) link = t;
            StringView s = a[own];
            if (s.ends_with("@plt")) s.remove_suffix(4);
            Value x;
            if (!value(s, x) || (x.sym.empty() && !x.rel)) return bad();
            i64 off = x.v - i64(out.size());
            if (!x.sym.empty()) ref('j', x), off = 0;
            return raw(auipc(t, hi20(off)), 4), raw(jalr(link, t, lo12(off)), 4), true;
        }
        if (n == "fence") {
            auto set = [&](StringView s, u32& m) {
                m = 0;
                if (s == "0") return true;
                for (char c : s) {
                    usize k = StringView("wroi").find(c);
                    if (k == StringView::npos) return false;
                    m |= 1u << k;
                }
                return !s.empty();
            };
            u32 p = 15, s = 15;
            if (!(a.empty() || (a.size() == 2 && set(a[0], p) && set(a[1], s)))) return bad();
            return raw(fence(p, s), 4), true;
        }
        if (n == "unimp" && a.empty()) return raw(rvc ? 0 : 0xC0001073, rvc ? 2 : 4), true;
        if (n.starts_with("c.")) return result(compact(n, a));
        StringView base = n;
        u32 order = 0;
        if (n.starts_with("amo") || n.starts_with("lr.") || n.starts_with("sc.")) {
            for (auto [suffix, bits] : {Pair<StringView, u32>{".aqrl", 3}, {".aq", 2}, {".rl", 1}})
                if (!order && base.ends_with(suffix)) order = bits << 25, base.remove_suffix(suffix.size());
        }
        // add rd, rs, tp, %tprel_add(x)
        if (n == "add" && a.size() == 4 && a[3].starts_with("%tprel_add(")) return result(encode("dst", r_(0x33, 0, 0), {a[0], a[1], a[2]}));
        for (const Insn& i : insns)
            if (i.name == base)
                if (Try t = encode(i.ops, i.word | order, a); t != Try::No) return result(t);
        // A load or store of a symbol: the address goes in rd, or in the register given last.
        for (const Insn& i : insns) {
            StringView f = i.ops;
            if (i.name != n || (f != "do" && f != "Do" && f != "tq" && f != "Tq")) continue;
            bool store = f[1] == 'q', own = f == "do";
            u32 r, t;
            Value x;
            if (a.size() != (own ? 2u : 3u) || !reg(a[0], std::isupper(u8(f[0])) ? 'f' : 'x', r)) break;
            if (own) t = r;
            else if (!reg(a[2], 'x', t)) break;
            if (!value(a[1], x) || (x.sym.empty() && !x.rel)) break;
            u32 w = i.word | r << (store ? 20 : 7) | t << 15;
            if (!x.sym.empty()) {
                ref('h', x), raw(lui(t, 0), 4);
                return ref(store ? 's' : 'l', x), raw(w, 4), true;
            }
            i64 off = x.v - i64(out.size());
            raw(auipc(t, hi20(off)), 4);
            return raw(w | (store ? imm_s(lo12(off)) : u32(lo12(off)) << 20), 4), true;
        }
        if (n[0] == 'v') return result(vector(n, a));
        return bad();
    }

    bool directive(StringView d, StringView arg) {
        if (d == ".option") {
            if (arg == "rvc" || arg == "norvc") rvc = arg == "rvc";
            else if (arg == "push") saved_rvc.push_back(rvc);
            else if (arg == "pop" && !saved_rvc.empty()) rvc = saved_rvc.back(), saved_rvc.pop_back();
            else if (arg == "pop") return fail("'.option pop' without '.option push'");
            return true;
        }
        Vec<StringView> a = operands(arg);
        if (d == ".insn") return raw_insn(a, arg) ? true : fail("'.insn " + String(arg) + "'");
        if (int width = asm_data_width(d)) {
            for (StringView s : a) {
                Value x;
                if (!value(s, x) || x.rel || !x.sym.empty()) return fail("'" + String(s) + "' in '" + String(d) + "'");
                raw(u64(x.v), usize(width));
            }
            return true;
        }
        if (d == ".align" || d == ".p2align" || d == ".balign") {
            i64 v, fill = -1;
            if (a.empty() || !number(a[0], v) || v < 0 || v > 4096 || (d == ".balign" ? (v & (v - 1)) != 0 : v > 12))
                return fail("'" + String(d) + " " + String(arg) + "'");
            if (a.size() > 1 && !a[1].empty() && !number(a[1], fill)) return fail("'" + String(d) + " " + String(arg) + "'");
            usize al = d == ".balign" ? max<usize>(usize(v), 1) : usize{1} << v;
            max_align = max(max_align, al);
            if (out.size() & 1) out += '\0';
            while (out.size() % al)
                if (fill >= 0) out += char(fill);
                else if (out.size() % 4 == 0 && al >= 4) raw(nop(), 4);
                else raw(1, 2);
            return true;
        }
        if (d == ".zero" || d == ".space" || d == ".skip") {
            i64 n, fill = 0;
            if (a.empty() || !number(a[0], n) || n < 0 || n > 1 << 24 || (a.size() > 1 && !number(a[1], fill)))
                return fail("'" + String(d) + " " + String(arg) + "'");
            return out.append(usize(n), char(fill)), true;
        }
        static constexpr StringView ignored[] = {".globl", ".global", ".local", ".weak", ".hidden", ".type", ".size", ".text",
                                                 ".attribute", ".file", ".loc", ".ident", ".variant_cc", ".func", ".endfunc"};
        if (contains(ignored, d) || d.starts_with(".cfi_")) return true;
        return fail("directive '" + String(d) + "'");
    }

    template <class F>
    bool statements(StringView text, F&& fn) {
        stmt = line = 0;
        for (StringView l : asm_split(text, '\n')) {
            for (usize k = 0; k < l.size(); ++k)
                if (l[k] == '#' && !(k && l[k - 1] == '\'')) l = l.substr(0, k);
            for (StringView s : asm_split(l, ';')) {
                s = asm_trim(s);
                for (usize c; (c = s.find(':')) != StringView::npos && c > 0 && std::all_of(s.begin(), s.begin() + i64(c), name_char);
                     s = asm_trim(s.substr(c + 1)))
                    if (!fn(s.substr(0, c), StringView())) return false;
                if (!s.empty() && !fn(StringView(), s)) return false;
                ++stmt;
            }
            ++line;
        }
        return true;
    }
    static String without_comments(StringView s) {
        String t(s);
        for (usize a; (a = t.find("/*")) != String::npos;) {
            usize e = t.find("*/", a + 2);
            e = e == String::npos ? t.size() : e + 2;
            for (; a < e; ++a)
                if (t[a] != '\n') t[a] = ' ';
        }
        return t;
    }
    // Each round places the labels where the one before it left them, until nothing moves.
    void run(StringView source) {
        String text = without_comments(source);
        statements(text, [&](StringView label, StringView) {
            if (!label.empty()) {
                if (!std::isdigit(u8(label[0])))
                    for (const Label& l : labels)
                        if (l.name == label) return fail("label '" + String(label) + "' is defined twice");
                labels.push_back({String(label), stmt, 0});
            }
            return true;
        });
        grown.assign(stmt + 1, 0);
        for (int round = 0; err.empty(); ++round) {
            usize next = 0;
            changed = false, rvc = true, saved_rvc.clear();
            out.clear();
            if (ext) ext->clear();
            pcrel.clear();
            statements(text, [&](StringView label, StringView s) {
                if (!label.empty()) {
                    changed |= exchange(labels[next++].pos, out.size()) != out.size();
                    return true;
                }
                usize sp = s.find_first_of(" \t");
                String name(s.substr(0, sp));
                StringView arg = sp == StringView::npos ? StringView() : asm_trim(s.substr(sp));
                if (name[0] == '.') return directive(name, arg);
                for (char& ch : name) ch = char(std::tolower(u8(ch)));
                return instruction(name, operands(arg));
            });
            if (last && !changed) return;
            last = !changed;
            if (round > 1000) fail("jumps that do not settle");
        }
    }
};

}

bool rv_register(StringView n, int& num, char& cls) {
    if (n == "fp") return num = 8, cls = 'x', true;
    for (auto [names, c] : {Pair<const StringView*, char>{x_names, 'x'}, {f_names, 'f'}, {v_names, 'v'}})
        for (int k = 0; k < 32; ++k)
            if (names[k] == n) return num = k, cls = c, true;
    if (n.size() < 2 || n.size() > 3 || (n[0] != 'x' && n[0] != 'f') || (n[1] == '0' && n.size() > 2)) return false;
    int v = 0;
    for (char c : n.substr(1)) {
        if (!std::isdigit(u8(c))) return false;
        v = v * 10 + (c - '0');
    }
    if (v > 31) return false;
    return num = v, cls = n[0], true;
}
StringView rv_register_name(int num, char cls) { return (cls == 'x' ? x_names : cls == 'f' ? f_names : v_names)[num]; }

String assemble_rv(StringView text, String& out, Vec<AsmSymRef>* ext, Vec<Pair<String, usize>>* labels, usize* align,
                   usize* failed_line) {
    RvAssembler a(out);
    a.ext = ext;
    a.run(text);
    if (labels)
        for (const RvAssembler::Label& l : a.labels)
            if (!std::isdigit(u8(l.name[0]))) labels->push_back({l.name, l.pos});
    if (align) *align = a.max_align;
    if (failed_line) *failed_line = a.err_stmt;
    return a.err;
}

}
