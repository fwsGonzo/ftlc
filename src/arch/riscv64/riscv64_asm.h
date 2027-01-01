// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "support/common.h"

namespace Ftl::Rv64 {

constexpr u32 ZR = 0, RA = 1, SP = 2, TP = 4, FP = 8;

inline bool fits12(i64 v) { return v >= -2048 && v < 2048; }
inline bool fits32(i64 v) { return v == i32(v); }
inline u32 hi20(i64 v) { return u32((u64(v) + 0x800) >> 12) & 0xFFFFF; }
inline i32 lo12(i64 v) { return i32((u32(v) & 0xFFF) ^ 0x800) - 0x800; }

inline u32 enc_r(u32 op, u32 f3, u32 f7, u32 rd, u32 rs1, u32 rs2) {
    return f7 << 25 | rs2 << 20 | rs1 << 15 | f3 << 12 | rd << 7 | op;
}
inline u32 enc_i(u32 op, u32 f3, u32 rd, u32 rs1, i32 imm) {
    return (u32(imm) & 0xFFF) << 20 | rs1 << 15 | f3 << 12 | rd << 7 | op;
}
inline u32 imm_s(i32 imm) { return (u32(imm) >> 5 & 0x7F) << 25 | (u32(imm) & 31) << 7; }
inline u32 imm_b(i64 off) {
    u32 o = u32(off);
    return (o >> 12 & 1) << 31 | (o >> 5 & 0x3F) << 25 | (o >> 1 & 15) << 8 | (o >> 11 & 1) << 7;
}
inline u32 imm_j(i64 off) {
    u32 o = u32(off);
    return (o >> 20 & 1) << 31 | (o >> 1 & 0x3FF) << 21 | (o >> 11 & 1) << 20 | (o >> 12 & 0xFF) << 12;
}

inline u32 lui(u32 rd, u32 imm20) { return (imm20 & 0xFFFFF) << 12 | rd << 7 | 0x37; }
inline u32 auipc(u32 rd, u32 imm20) { return (imm20 & 0xFFFFF) << 12 | rd << 7 | 0x17; }
inline u32 jal(u32 rd, i64 off) { return imm_j(off) | rd << 7 | 0x6F; }
inline u32 jalr(u32 rd, u32 rs1, i32 imm = 0) { return enc_i(0x67, 0, rd, rs1, imm); }
inline u32 ret() { return jalr(ZR, RA); }

enum Cond : u32 { BEQ = 0, BNE = 1, BLT = 4, BGE = 5, BLTU = 6, BGEU = 7 };
inline u32 branch(u32 c, u32 rs1, u32 rs2, i64 off) { return imm_b(off) | rs2 << 20 | rs1 << 15 | c << 12 | 0x63; }

enum class Rr : u32 {
    Add = 0x000, Sub = 0x200, Sll = 0x001, Slt = 0x002, Sltu = 0x003, Xor = 0x004, Srl = 0x005, Sra = 0x205,
    Or = 0x006, And = 0x007, Mul = 0x010, Mulh = 0x011, Mulhu = 0x013, Div = 0x014, Divu = 0x015, Rem = 0x016,
    Remu = 0x017, Sh1add = 0x102, Sh2add = 0x104, Sh3add = 0x106, Andn = 0x207, Orn = 0x206, Xnor = 0x204,
    Rol = 0x301, Ror = 0x305, CzeroEqz = 0x075, CzeroNez = 0x077,
};
inline u32 rr(Rr op, u32 rd, u32 rs1, u32 rs2, bool word = false) {
    return enc_r(word ? 0x3B : 0x33, u32(op) & 7, u32(op) >> 4, rd, rs1, rs2);
}
inline u32 add_uw(u32 rd, u32 rs1, u32 rs2) { return enc_r(0x3B, 0, 4, rd, rs1, rs2); }
inline u32 zext_w(u32 rd, u32 rs) { return add_uw(rd, rs, ZR); }
inline u32 zext_h(u32 rd, u32 rs) { return enc_r(0x3B, 4, 4, rd, rs, ZR); }

inline u32 addi(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 0, rd, rs1, imm); }
inline u32 addiw(u32 rd, u32 rs1, i32 imm) { return enc_i(0x1B, 0, rd, rs1, imm); }
inline u32 slti(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 2, rd, rs1, imm); }
inline u32 sltiu(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 3, rd, rs1, imm); }
inline u32 xori(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 4, rd, rs1, imm); }
inline u32 ori(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 6, rd, rs1, imm); }
inline u32 andi(u32 rd, u32 rs1, i32 imm) { return enc_i(0x13, 7, rd, rs1, imm); }
inline u32 slli(u32 rd, u32 rs1, u32 s, bool word = false) { return enc_i(word ? 0x1B : 0x13, 1, rd, rs1, i32(s)); }
inline u32 srli(u32 rd, u32 rs1, u32 s, bool word = false) { return enc_i(word ? 0x1B : 0x13, 5, rd, rs1, i32(s)); }
inline u32 srai(u32 rd, u32 rs1, u32 s, bool word = false) {
    return enc_i(word ? 0x1B : 0x13, 5, rd, rs1, i32(0x400 | s));
}
inline u32 rori(u32 rd, u32 rs1, u32 s, bool word = false) {
    return enc_i(word ? 0x1B : 0x13, 5, rd, rs1, i32(0x600 | s));
}
inline u32 slli_uw(u32 rd, u32 rs1, u32 s) { return enc_i(0x1B, 1, rd, rs1, i32(0x080 | s)); }
inline u32 bclri(u32 rd, u32 rs1, u32 s) { return enc_i(0x13, 1, rd, rs1, i32(0x480 | s)); }
inline u32 bexti(u32 rd, u32 rs1, u32 s) { return enc_i(0x13, 5, rd, rs1, i32(0x480 | s)); }
inline u32 binvi(u32 rd, u32 rs1, u32 s) { return enc_i(0x13, 1, rd, rs1, i32(0x680 | s)); }
inline u32 bseti(u32 rd, u32 rs1, u32 s) { return enc_i(0x13, 1, rd, rs1, i32(0x280 | s)); }
inline u32 mv(u32 rd, u32 rs) { return addi(rd, rs, 0); }
inline u32 sext_w(u32 rd, u32 rs) { return addiw(rd, rs, 0); }
inline u32 seqz(u32 rd, u32 rs) { return sltiu(rd, rs, 1); }
inline u32 snez(u32 rd, u32 rs) { return rr(Rr::Sltu, rd, ZR, rs); }
enum class Bits : u32 { Clz = 0x600, Ctz = 0x601, Cpop = 0x602, SextB = 0x604, SextH = 0x605 };
inline u32 bits(Bits op, u32 rd, u32 rs1, bool word = false) { return enc_i(word ? 0x1B : 0x13, 1, rd, rs1, i32(op)); }
inline u32 rev8(u32 rd, u32 rs1) { return enc_i(0x13, 5, rd, rs1, 0x6B8); }

inline u32 load(u32 size, bool uns, u32 rd, u32 rs1, i32 imm) { return enc_i(0x03, size | u32{uns} << 2, rd, rs1, imm); }
inline u32 store(u32 size, u32 rs2, u32 rs1, i32 imm) { return imm_s(imm) | rs2 << 20 | rs1 << 15 | size << 12 | 0x23; }
inline u32 fload(u32 size, u32 rd, u32 rs1, i32 imm) { return enc_i(0x07, size, rd, rs1, imm); }
inline u32 fstore(u32 size, u32 rs2, u32 rs1, i32 imm) { return imm_s(imm) | rs2 << 20 | rs1 << 15 | size << 12 | 0x27; }
inline u32 prefetch(bool write, u32 rs1) { return enc_i(0x13, 6, ZR, rs1, write ? 3 : 1); }

enum class Amo : u32 { Add = 0, Swap = 1, Lr = 2, Sc = 3, Xor = 4, Or = 8, And = 12 };
inline u32 amo(Amo op, u32 size, u32 rd, u32 rs2, u32 rs1, bool aq = true, bool rl = true) {
    return enc_r(0x2F, size, u32(op) << 2 | u32{aq} << 1 | u32{rl}, rd, rs1, rs2);
}
enum Fence : u32 { FenceW = 1, FenceR = 2, FenceRw = 3, FenceIorw = 15 };
inline u32 fence(u32 pred, u32 succ) { return pred << 24 | succ << 20 | 0x0F; }
inline u32 fence_i() { return 0x100F; }
inline u32 pause_hint() { return 0x0100000F; }
inline u32 ecall() { return 0x73; }
inline u32 ebreak() { return 0x00100073; }
inline u32 stop() { return 0x7FF00073; }   // libriscv's: ends the host's call
// libriscv's counted dyncall (its dyncall.hpp): `in` integer arguments, `out` integer results, and whether there are others.
inline u32 dyncall(u32 index, u32 in, u32 out, bool fp) { return index << 20 | (fp ? 7u : 6u) << 17 | out << 15 | 15 << 11 | in << 7 | 0x5B; }
inline u32 nop() { return addi(ZR, ZR, 0); }
constexpr u32 csr_fflags = 1, csr_frm = 2;
inline u32 csrr(u32 rd, u32 csr) { return csr << 20 | 2 << 12 | rd << 7 | 0x73; }
inline u32 csrw(u32 csr, u32 rs) { return csr << 20 | rs << 15 | 1 << 12 | 0x73; }

enum Rm : u32 { RNE = 0, RTZ = 1, RDN = 2, RUP = 3, DYN = 7 };
enum class Fp : u32 { Add = 0x00, Sub = 0x04, Mul = 0x08, Div = 0x0C };
inline u32 fp_rr(Fp op, u32 dbl, u32 rd, u32 rs1, u32 rs2) { return enc_r(0x53, DYN, u32(op) | dbl, rd, rs1, rs2); }
inline u32 fsqrt(u32 dbl, u32 rd, u32 rs1) { return enc_r(0x53, DYN, 0x2C | dbl, rd, rs1, 0); }
enum class Sgn : u32 { J = 0, Jn = 1, Jx = 2 };
inline u32 fsgn(Sgn op, u32 dbl, u32 rd, u32 rs1, u32 rs2) { return enc_r(0x53, u32(op), 0x10 | dbl, rd, rs1, rs2); }
inline u32 fmv(u32 rd, u32 rs) { return fsgn(Sgn::J, 1, rd, rs, rs); }
// Leq and Ltq (Zfa) do not signal a quiet NaN.
enum class Fcmp : u32 { Eq = 2, Leq = 4, Ltq = 5 };
inline u32 fcmp(Fcmp op, u32 dbl, u32 rd, u32 rs1, u32 rs2) { return enc_r(0x53, u32(op), 0x50 | dbl, rd, rs1, rs2); }
inline u32 fcvt_d_s(u32 rd, u32 rs) { return enc_r(0x53, RNE, 0x21, rd, rs, 0); }
inline u32 fcvt_s_d(u32 rd, u32 rs) { return enc_r(0x53, DYN, 0x20, rd, rs, 1); }
inline u32 fcvt_to_int(bool wide, u32 dbl, u32 rd, u32 rs) { return enc_r(0x53, RTZ, 0x60 | dbl, rd, rs, wide ? 2 : 0); }
inline u32 fcvt_from_int(bool wide, bool uns, u32 dbl, u32 rd, u32 rs) {
    return enc_r(0x53, dbl && !wide ? RNE : DYN, 0x68 | dbl, rd, rs, u32{wide} << 1 | u32{uns});
}
inline u32 fround(bool inexact, u32 rm, u32 dbl, u32 rd, u32 rs) {
    return enc_r(0x53, rm, 0x20 | dbl, rd, rs, inexact ? 5 : 4);
}
inline u32 fmv_to_gpr(u32 dbl, u32 rd, u32 fs) { return enc_r(0x53, 0, 0x70 | dbl, rd, fs, 0); }
inline u32 fmv_from_gpr(u32 dbl, u32 fd, u32 rs) { return enc_r(0x53, 0, 0x78 | dbl, fd, rs, 0); }
inline u32 fli(u32 dbl, u32 fd, u32 index) { return enc_r(0x53, 0, 0x78 | dbl, fd, index, 1); }
inline u32 fmadd(u32 dbl, u32 rd, u32 rs1, u32 rs2, u32 rs3) {
    return rs3 << 27 | dbl << 25 | rs2 << 20 | rs1 << 15 | u32{DYN} << 12 | rd << 7 | 0x43;
}
inline i32 fli_index(f64 x) {
    static constexpr f64 table[] = {-1.0, 0x1p-1022, 0x1p-16, 0x1p-15, 0x1p-8, 0x1p-7, 0.0625, 0.125,
                                    0.25, 0.3125,    0.375,   0.4375,  0.5,    0.625,  0.75,   0.875,
                                    1.0,  1.25,      1.5,     1.75,    2.0,    2.5,    3.0,    4.0,
                                    8.0,  16.0,      128.0,   256.0,   32768.0, 65536.0};
    for (i32 k = 0; k < i32(std::size(table)); ++k)
        if (k != 1 && x == table[k]) return k;
    return -1;
}

enum Sew : u32 { E8 = 0, E16 = 1, E32 = 2, E64 = 3 };
enum Lmul : u32 { M1 = 0, M4 = 2, M8 = 3, MF8 = 5, MF4 = 6, MF2 = 7 };
inline u32 vtype(u32 sew, u32 lmul) { return 0xC0 | sew << 3 | lmul; }
inline u32 vsetivli(u32 rd, u32 avl, u32 vt) { return 0xC0000057u | vt << 20 | avl << 15 | 7 << 12 | rd << 7; }
inline u32 vsetvli(u32 rd, u32 rs1, u32 vt) { return vt << 20 | rs1 << 15 | 7 << 12 | rd << 7 | 0x57; }
inline u32 vle8(u32 vd, u32 rs1) { return 0x02000007u | rs1 << 15 | vd << 7; }
inline u32 vse8(u32 vs, u32 rs1) { return 0x02000027u | rs1 << 15 | vs << 7; }
inline u32 enc_v(u32 f6, u32 f3, u32 vd, u32 vs2, u32 s1) {
    return f6 << 26 | 1u << 25 | vs2 << 20 | s1 << 15 | f3 << 12 | vd << 7 | 0x57;
}
enum class Vf : u32 { Add = 0x00, Sub = 0x02, Div = 0x20, Mul = 0x24 };
inline u32 vf_vv(Vf op, u32 vd, u32 vs2, u32 vs1) { return enc_v(u32(op), 1, vd, vs2, vs1); }
inline u32 vfsqrt(u32 vd, u32 vs2) { return enc_v(0x13, 1, vd, vs2, 0); }
inline u32 vfmv_v_f(u32 vd, u32 fs) { return enc_v(0x17, 5, vd, 0, fs); }
inline u32 vmv_v_x(u32 vd, u32 rs) { return enc_v(0x17, 4, vd, 0, rs); }
inline u32 vmv_v_i0(u32 vd) { return enc_v(0x17, 3, vd, 0, 0); }
// Integer operations: vector with vector, with x[s1] and with a 5-bit immediate. Mul and the rest are of the OPM space.
enum class Vi : u32 {
    Add = 0x00, Sub = 0x02, Rsub = 0x03, Minu = 0x04, Min = 0x05, Maxu = 0x06, Max = 0x07, And = 0x09, Or = 0x0A,
    Xor = 0x0B, Gatherei16 = 0x0E, SlideUp = 0x0E, SlideDown = 0x0F, Seq = 0x18, Slt = 0x1B, Saddu = 0x20,
    Sadd = 0x21, Ssubu = 0x22, Ssub = 0x23, Sll = 0x25, Srl = 0x28, Sra = 0x29, Nsrl = 0x2C
};
enum class Vm : u32 { Slide1Up = 0x0E, Ext = 0x12, Mulhu = 0x24, Mul = 0x25, Mulh = 0x27, Waddu = 0x30, Wmaccu = 0x3C };
inline u32 vi_vv(Vi op, u32 vd, u32 vs2, u32 vs1) { return enc_v(u32(op), 0, vd, vs2, vs1); }
inline u32 vi_vx(Vi op, u32 vd, u32 vs2, u32 rs1) { return enc_v(u32(op), 4, vd, vs2, rs1); }
inline u32 vi_vi(Vi op, u32 vd, u32 vs2, i32 imm) { return enc_v(u32(op), 3, vd, vs2, u32(imm) & 31); }
inline u32 vm_vv(Vm op, u32 vd, u32 vs2, u32 vs1) { return enc_v(u32(op), 2, vd, vs2, vs1); }
inline u32 vm_vx(Vm op, u32 vd, u32 vs2, u32 rs1) { return enc_v(u32(op), 6, vd, vs2, rs1); }
// Where v0's bit is set the second operand, else the first.
inline u32 vmerge_vvm(u32 vd, u32 no, u32 yes) { return enc_v(0x17, 0, vd, no, yes) & ~(1u << 25); }
inline u32 vmerge_vim(u32 vd, u32 no, i32 yes) { return enc_v(0x17, 3, vd, no, u32(yes) & 31) & ~(1u << 25); }
inline u32 vmv_x_s(u32 rd, u32 vs) { return enc_v(0x10, 2, rd, vs, 0); }
inline u32 vfmv_f_s(u32 fd, u32 vs) { return enc_v(0x10, 1, fd, vs, 0); }
inline u32 vmv_s_x(u32 vd, u32 rs) { return enc_v(0x10, 6, vd, 0, rs); }
inline u32 vfcvt_f_x(u32 vd, u32 vs) { return enc_v(0x12, 1, vd, vs, 3); }
inline u32 vfcvt_rtz_x_f(u32 vd, u32 vs) { return enc_v(0x12, 1, vd, vs, 7); }
inline u32 vmflt(u32 vd, u32 a, u32 b) { return enc_v(0x1B, 1, vd, a, b); }
inline u32 vmv1r(u32 vd, u32 vs) { return enc_v(0x27, 3, vd, vs, 0); }

inline bool prime(u32 r) { return r >= 8 && r < 16; }
inline u32 cbit(u32 v, u32 from, u32 to, u32 n = 1) { return (v >> from & ((1u << n) - 1)) << to; }

// The 16-bit form (C and Zcb) of a 32-bit instruction; 0 when it has none. Branches and jumps are not asked here:
// their size depends on the distance (Rv64Asm::finish).
inline u16 compressed(u32 w) {
    u32 op = w & 0x7F, rd = w >> 7 & 31, f3 = w >> 12 & 7, rs1 = w >> 15 & 31, rs2 = w >> 20 & 31, f7 = w >> 25;
    i32 imm = i32(w) >> 20;
    u32 u = u32(imm), s = imm_s(-1) & w, st = (s >> 25 & 0x7F) << 5 | (s >> 7 & 31);
    bool fits6 = imm >= -32 && imm < 32, same = rd == rs1;
    u32 ci = (u >> 5 & 1) << 12 | (u & 31) << 2, rdp = (rd & 7) << 2, r1p = (rs1 & 7) << 7, r2p = (rs2 & 7) << 2;
    auto out = [](u32 v) { return u16(v); };
    auto wide_off = [](u32 v) { return cbit(v, 3, 10, 3) | cbit(v, 6, 5, 2); };
    auto word_off = [](u32 v) { return cbit(v, 3, 10, 3) | cbit(v, 2, 6) | cbit(v, 6, 5); };
    switch (op) {
        case 0x13: {
            u32 sh = u & 63, kind = u >> 6;
            if (f3 == 0) {
                if (rd == 0) return imm == 0 && rs1 == 0 ? out(0x0001) : u16{0};
                if (rs1 == 0 && fits6) return out(0x4001 | rd << 7 | ci);
                if (imm == 0) return out(0x8002 | rd << 7 | rs1 << 2);
                if (same && fits6) return out(0x0001 | rd << 7 | ci);
                if (rd == SP && rs1 == SP && !(imm & 15) && imm >= -512 && imm < 512)
                    return out(0x6101 | cbit(u, 9, 12) | cbit(u, 4, 6) | cbit(u, 6, 5) | cbit(u, 7, 3, 2) | cbit(u, 5, 2));
                if (prime(rd) && rs1 == SP && !(imm & 3) && imm > 0 && imm < 1024)
                    return out(cbit(u, 4, 11, 2) | cbit(u, 6, 7, 4) | cbit(u, 2, 6) | cbit(u, 3, 5) | rdp);
                return 0;
            }
            if (f3 == 1 && same && rd && kind == 0 && sh) return out(0x0002 | rd << 7 | ci);
            if (f3 == 1 && same && prime(rd) && (u & 0xFFF) == u32(Bits::SextB)) return out(0x9C65 | r1p);
            if (f3 == 1 && same && prime(rd) && (u & 0xFFF) == u32(Bits::SextH)) return out(0x9C6D | r1p);
            if (!same || !prime(rd)) return 0;
            if (f3 == 5 && sh && (u >> 6 & 63) == 0) return out(0x8001 | r1p | ci);
            if (f3 == 5 && sh && (u >> 6 & 63) == 0x10) return out(0x8401 | r1p | (ci & 0x107C));
            if (f3 == 7 && imm == 255) return out(0x9C61 | r1p);
            if (f3 == 7 && fits6) return out(0x8801 | r1p | ci);
            if (f3 == 4 && imm == -1) return out(0x9C75 | r1p);
            return 0;
        }
        case 0x1B: return f3 == 0 && same && rd && fits6 ? out(0x2001 | rd << 7 | ci) : u16{0};
        case 0x37: {
            i32 v = i32(w) >> 12;
            if (rd == 0 || rd == SP || v == 0 || v < -32 || v >= 32) return 0;
            return out(0x6001 | rd << 7 | (u32(v) >> 5 & 1) << 12 | (u32(v) & 31) << 2);
        }
        case 0x33: {
            u32 k = f7 << 4 | f3;
            if (k == 0) {
                if (!rd) return 0;
                if (rs1 == 0 && rs2) return out(0x8002 | rd << 7 | rs2 << 2);
                if (rs2 == 0) return rs1 ? out(0x8002 | rd << 7 | rs1 << 2) : u16{0};
                if (same) return out(0x9002 | rd << 7 | rs2 << 2);
                return rd == rs2 ? out(0x9002 | rd << 7 | rs1 << 2) : u16{0};
            }
            if (rd == rs2 && !same && (k == 4 || k == 6 || k == 7 || k == u32(Rr::Mul)))
                std::swap(rs1, rs2), r1p = (rs1 & 7) << 7, r2p = (rs2 & 7) << 2, same = true;
            if (!same || !prime(rd) || !prime(rs2)) return 0;
            if (k == u32(Rr::Sub)) return out(0x8C01 | r1p | r2p);
            if (k == u32(Rr::Xor)) return out(0x8C21 | r1p | r2p);
            if (k == u32(Rr::Or)) return out(0x8C41 | r1p | r2p);
            if (k == u32(Rr::And)) return out(0x8C61 | r1p | r2p);
            if (k == u32(Rr::Mul)) return out(0x9C41 | r1p | r2p);
            return 0;
        }
        case 0x3B: {
            u32 k = f7 << 4 | f3;
            if (k == 0x040 && same && prime(rd) && rs2 == 0) return out(0x9C71 | r1p);
            if (k == 0x044 && same && prime(rd) && rs2 == 0) return out(0x9C69 | r1p);
            if (k == 0 && rd == rs2 && !same) std::swap(rs1, rs2), r1p = (rs1 & 7) << 7, r2p = (rs2 & 7) << 2, same = true;
            if (!same || !prime(rd) || !prime(rs2)) return 0;
            if (k == 0) return out(0x9C21 | r1p | r2p);
            return k == u32(Rr::Sub) ? out(0x9C01 | r1p | r2p) : u16{0};
        }
        case 0x03:
        case 0x07: {
            bool fp = op == 0x07;
            if (imm < 0) return 0;
            if (rs1 == SP && (rd || fp)) {
                if (f3 == 3 && !(u & 7) && u < 512)
                    return out((fp ? 0x2002 : 0x6002) | rd << 7 | cbit(u, 5, 12) | cbit(u, 3, 5, 2) | cbit(u, 6, 2, 3));
                if (f3 == 2 && !fp && !(u & 3) && u < 256)
                    return out(0x4002 | rd << 7 | cbit(u, 5, 12) | cbit(u, 2, 4, 3) | cbit(u, 6, 2, 2));
            }
            if (!prime(rs1) || !prime(rd)) return 0;
            if (f3 == 3 && !(u & 7) && u < 256) return out((fp ? 0x2000 : 0x6000) | wide_off(u) | r1p | rdp);
            if (fp) return 0;
            if (f3 == 2 && !(u & 3) && u < 128) return out(0x4000 | word_off(u) | r1p | rdp);
            if (f3 == 4 && u < 4) return out(0x8000 | r1p | cbit(u, 0, 6) | cbit(u, 1, 5) | rdp);
            if (f3 == 5 && !(u & 1) && u < 4) return out(0x8400 | r1p | cbit(u, 1, 5) | rdp);
            if (f3 == 1 && !(u & 1) && u < 4) return out(0x8440 | r1p | cbit(u, 1, 5) | rdp);
            return 0;
        }
        case 0x23:
        case 0x27: {
            bool fp = op == 0x27;
            if (st & 0x800) return 0;
            if (rs1 == SP) {
                if (f3 == 3 && !(st & 7) && st < 512)
                    return out((fp ? 0xA002 : 0xE002) | cbit(st, 3, 10, 3) | cbit(st, 6, 7, 3) | rs2 << 2);
                if (f3 == 2 && !fp && !(st & 3) && st < 256)
                    return out(0xC002 | cbit(st, 2, 9, 4) | cbit(st, 6, 7, 2) | rs2 << 2);
            }
            if (!prime(rs1) || !prime(rs2)) return 0;
            if (f3 == 3 && !(st & 7) && st < 256) return out((fp ? 0xA000 : 0xE000) | wide_off(st) | r1p | r2p);
            if (fp) return 0;
            if (f3 == 2 && !(st & 3) && st < 128) return out(0xC000 | word_off(st) | r1p | r2p);
            if (f3 == 0 && st < 4) return out(0x8800 | r1p | cbit(st, 0, 6) | cbit(st, 1, 5) | r2p);
            if (f3 == 1 && !(st & 1) && st < 4) return out(0x8C00 | r1p | cbit(st, 1, 5) | r2p);
            return 0;
        }
        case 0x67:
            if (imm || !rs1) return 0;
            return rd == 0 ? out(0x8002 | rs1 << 7) : rd == RA ? out(0x9002 | rs1 << 7) : u16{0};
        case 0x73: return w == ebreak() ? out(0x9002) : u16{0};
        default: return 0;
    }
}
// c.j, c.beqz and c.bnez with a zero offset, or 0.
inline u16 compressed_branch(u32 w) {
    if ((w & 0xFFF) == 0x6F) return 0xA001;
    u32 f3 = w >> 12 & 7, rs1 = w >> 15 & 31, rs2 = w >> 20 & 31;
    if ((w & 0x7F) != 0x63 || f3 > 1) return 0;
    if (rs1 == 0) std::swap(rs1, rs2);
    return rs2 == 0 && prime(rs1) ? u16((f3 ? 0xE001 : 0xC001) | (rs1 & 7) << 7) : u16{0};
}
inline u16 imm_cj(i64 off) {
    u32 o = u32(off);
    return u16(cbit(o, 11, 12) | cbit(o, 4, 11) | cbit(o, 8, 9, 2) | cbit(o, 10, 8) | cbit(o, 6, 7) | cbit(o, 7, 6)
               | cbit(o, 1, 3, 3) | cbit(o, 5, 2));
}
inline u16 imm_cb(i64 off) {
    u32 o = u32(off);
    return u16(cbit(o, 8, 12) | cbit(o, 3, 10, 2) | cbit(o, 6, 5, 2) | cbit(o, 1, 3, 2) | cbit(o, 5, 2));
}

// The instructions that make a 64-bit constant in rd, from nothing but rd.
struct ImmSeq {
    u32 w[12];
    int n = 0;
    void add(u32 x) { w[n++] = x; }
};
inline void imm_steps(ImmSeq& s, u32 rd, i64 v) {
    if (fits12(v)) return s.add(addi(rd, ZR, i32(v)));
    if (fits32(v)) {
        s.add(lui(rd, hi20(v)));
        if (lo12(v)) s.add(addiw(rd, rd, lo12(v)));
        return;
    }
    if (std::has_single_bit(u64(v))) return s.add(bseti(rd, ZR, u32(std::countr_zero(u64(v)))));
    i32 lo = lo12(v);
    i64 rest = i64(u64(v) - u64(i64(lo)));
    u32 shift = u32(std::countr_zero(u64(rest)));
    rest >>= shift;
    if (shift > 12 && !fits12(rest) && fits32(i64(u64(rest) << 12))) shift -= 12, rest = i64(u64(rest) << 12);
    imm_steps(s, rd, rest);
    s.add(slli(rd, rd, shift));
    if (lo) s.add(addi(rd, rd, lo));
}
inline ImmSeq imm_seq(u32 rd, i64 v) {
    ImmSeq best;
    imm_steps(best, rd, v);
    auto offer = [&](i64 start, u32 last) {
        ImmSeq s;
        imm_steps(s, rd, start);
        s.add(last);
        if (s.n < best.n) best = s;
    };
    if (best.n > 2 && v > 0) {
        u32 z = u32(std::countl_zero(u64(v)));
        offer(i64(u64(v) << z), srli(rd, rd, z));
        offer(i64(u64(v) << z | ((u64{1} << z) - 1)), srli(rd, rd, z));
        if (z == 32) offer(i64(i32(u32(v))), zext_w(rd, rd));
    }
    if (best.n > 2)
        for (u32 r = 1; r < 64; ++r)
            if (i64 x = i64(std::rotl(u64(v), int(r))); fits12(x)) {
                offer(x, rori(rd, rd, r));
                break;
            }
    if (best.n > 2) {
        if (i64 x = i64(u64(v) ^ u64{1} << 63); fits32(x)) offer(x, binvi(rd, rd, 63));
    }
    return best;
}

// Instructions are added in their shortest form. A jump or branch to a block is a Jump: it takes 4 bytes here, and
// finish() gives each one the size its distance needs (2, 4, or 8 bytes) and moves the code after it.
struct Rv64Asm {
    struct Jump {
        u32 at;
        i32 block;
        u32 word;
        u8 size = 0;
    };
    Vec<u8> code;
    Vec<Jump> jumps;
    [[nodiscard]] usize pos() const { return code.size(); }
    void ins16(u16 w) { code.push_back(u8(w)), code.push_back(u8(w >> 8)); }
    void ins32(u32 w) {
        for (int k = 0; k < 4; ++k) code.push_back(u8(w >> (8 * k)));
    }
    void ins(u32 w) {
        if (u16 c = compressed(w)) ins16(c);
        else ins32(w);
    }
    static_assert(std::endian::native == std::endian::little, "set() stores the word's host bytes");
    void set(usize p, u32 w) { std::memcpy(&code[p], &w, 4); }
    [[nodiscard]] u32 get(usize p) const {
        u32 w;
        std::memcpy(&w, &code[p], 4);
        return w;
    }
    usize hold() { return ins32(0), pos() - 4; }
    void bind(usize at, u32 cond, u32 rs1, u32 rs2) { set(at, branch(cond, rs1, rs2, i64(pos()) - i64(at))); }
    void back(usize to, u32 cond, u32 rs1, u32 rs2) { ins32(branch(cond, rs1, rs2, i64(to) - i64(pos()))); }
    void mov_imm(u32 rd, i64 v) {
        ImmSeq s = imm_seq(rd, v);
        for (int k = 0; k < s.n; ++k) ins(s.w[k]);
    }
    void jump(i32 block, u32 word) {
        jumps.push_back({u32(pos()), block, word});
        ins32(word);
    }

    // block_at: each block's position, moved with the code; moved(old position) is where the caller's own positions go.
    template <class Moved>
    void finish(Vec<usize>& block_at, Moved&& moved) {
        if (jumps.empty()) return;
        for (Jump& j : jumps) j.size = compressed_branch(j.word) ? 2 : 4;
        Vec<i64> shift(jumps.size() + 1, 0);
        auto place = [&](usize p) {
            usize k = usize(std::ranges::lower_bound(jumps, p, {}, &Jump::at) - jumps.begin());
            return usize(i64(p) + shift[k]);
        };
        for (bool grown = true; grown;) {
            grown = false;
            for (usize k = 0; k < jumps.size(); ++k) shift[k + 1] = shift[k] + jumps[k].size - 4;
            for (Jump& j : jumps) {
                i64 off = i64(place(block_at[usize(j.block)])) - i64(place(j.at));
                bool jmp = (j.word & 0x7F) == 0x6F;
                auto reach = [&](int bits) { return off >= -(i64{1} << (bits - 1)) && off < (i64{1} << (bits - 1)); };
                u8 need = j.size;
                if (need == 2 && !reach(jmp ? 12 : 9)) need = 4;
                if (need == 4 && !reach(jmp ? 21 : 13)) need = 8;
                if (need == 8 && !jmp && !reach(20)) need = 12;
                if (need != j.size) j.size = need, grown = true;
            }
        }
        Vec<u8> old = std::move(code);
        code = {};
        code.reserve(usize(i64(old.size()) + shift.back()));
        usize from = 0;
        auto far_jump = [&](i64 off) {
            ins32(auipc(31, hi20(off)));
            ins32(jalr(ZR, 31, lo12(off)));
        };
        for (const Jump& j : jumps) {
            code.insert(code.end(), old.begin() + i64(from), old.begin() + j.at);
            from = j.at + 4;
            i64 off = i64(place(block_at[usize(j.block)])) - i64(pos());
            bool jmp = (j.word & 0x7F) == 0x6F;
            if (j.size == 2) ins16(u16(compressed_branch(j.word) | (jmp ? imm_cj(off) : imm_cb(off))));
            else if (j.size == 4) ins32(j.word | (jmp ? imm_j(off) : imm_b(off)));
            else if (jmp) far_jump(off);
            else {
                ins32((j.word ^ 1u << 12) | imm_b(j.size));
                if (j.size == 8) ins32(jal(ZR, off - 4));
                else far_jump(off - 4);
            }
        }
        code.insert(code.end(), old.begin() + i64(from), old.end());
        for (usize& p : block_at) p = place(p);
        moved(place);
        jumps.clear();
    }
};

}
