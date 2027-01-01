// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "backend/backend.h"

#include "arch/riscv64/riscv64_asm.h"
#include "backend/loadstore_gen.h"
#include "ir/cfg.h"
#include "ir/passes.h"
#include "ir/util.h"
#include "support/parallel.h"

namespace Ftl::Backend {

using namespace IR;
using namespace Rv64;

namespace {
thread_local const char* codegen_fn = "?";

// An I32 value is kept sign-extended in its register, an F32 value NaN-boxed. Location V + r is f<r> for a scalar and
// v<r> for a vector: the two files are apart, but sharing the numbers keeps every register in one 64-bit mask.
constexpr u32 A0 = 10, A7 = 17, T0 = 5, T1 = 6, T2 = 7;
constexpr u32 S3 = 28, S0 = 29, S1 = 30, S2 = 31;
constexpr u32 FS0 = 28, FS1 = 29, FS2 = 30;

struct DataFix {
    u32 at;
    i32 index;
    i64 addend;
    bool is_string;
    RelocKind kind;
};
struct CallFix {
    u32 at;
    Function* target;
    bool far;
    i64 addend = 0;
};
struct FuncCode {
    Rv64Asm a;
    Vec<DataFix> data;
    Vec<CallFix> calls;
    Unique<FuncDebug> dbg;
};

void data_hi(FuncCode& out, u32 r, i32 index, i64 addend, bool is_string, bool tls) {
    out.data.push_back({u32(out.a.pos()), index, addend, is_string, tls ? RelocKind::RvTpHi20 : RelocKind::RvHi20});
    out.a.ins32(lui(r, 0));
    if (tls) out.a.ins(rr(Rr::Add, r, r, TP));
}
void data_lo(FuncCode& out, u32 word, i32 index, i64 addend, bool is_string, bool tls) {
    bool st = (word & 0x7F) == 0x23 || (word & 0x7F) == 0x27;
    RelocKind k = st ? (tls ? RelocKind::RvTpLo12S : RelocKind::RvLo12S) : tls ? RelocKind::RvTpLo12I : RelocKind::RvLo12I;
    out.data.push_back({u32(out.a.pos()), index, addend, is_string, k});
    out.a.ins32(word);
}
void mov_addr(FuncCode& out, u32 r, i32 index, bool is_string, bool tls) {
    data_hi(out, r, index, 0, is_string, tls);
    data_lo(out, addi(r, r, 0), index, 0, is_string, tls);
}
void emit_jump_to(FuncCode& out, Function* g, bool link, bool far) {
    out.calls.push_back({u32(out.a.pos()), g, far});
    if (!far) return out.a.ins32(jal(link ? RA : ZR, 0));
    u32 t = link ? RA : S3;
    out.a.ins32(auipc(t, 0));
    out.a.ins32(jalr(link ? RA : ZR, t));
}

u32 dbl_of(Ty t) { return t == Ty::F64 ? 1 : 0; }
bool narrow(Ty t) { return t == Ty::I32 || t == Ty::I16 || t == Ty::I8; }
i64 const_of(const Inst* c) { return narrow(c->ty) ? i64(i32(c->imm)) : c->imm; }

const RegisterFile& riscv64_register_file(bool frame_pointer) {
    static const Array<RegisterFile, 2> files = [] {
        Array<RegisterFile, 2> two;
        for (int fp = 0; fp < 2; ++fp) {
            RegisterFile& f = two[usize(fp)];
            f.order[RegisterFile::Int] = {15, 14, 13, 12, 16, 17, 5, 6, 7, 11, 10, 9};
            if (!fp) f.order[RegisterFile::Int].push_back(8);
            for (i8 r = 18; r <= 27; ++r) f.order[RegisterFile::Int].push_back(r);
            for (i8 r = 0; r <= 7; ++r) f.order[RegisterFile::Float].push_back(i8(V + r));
            for (i8 r = 17; r >= 10; --r) f.order[RegisterFile::Float].push_back(i8(V + r));
            for (i8 r : {8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}) f.order[RegisterFile::Float].push_back(i8(V + r));
            f.vector = ~RegMask{0} << V;
            RegMask saved = 0;
            for (i32 r : {8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27}) saved |= RegMask{1} << r;
            f.caller_saved = ~(saved | saved << V);
            for (u8 c = 0; c < RegisterFile::NumClasses; ++c) {
                for (i8 r : f.order[c]) f.all.push_back(r), f.masks[c] |= RegMask{1} << r;
                f.all_mask |= f.masks[c];
            }
        }
        return two;
    }();
    return files[frame_pointer];
}

struct Mem {
    u32 size;
    bool fp, store, uns = false;
    [[nodiscard]] u32 word(u32 r, u32 base, i32 off) const {
        if (fp) return store ? fstore(size, r, base, off) : fload(size, r, base, off);
        return store ? Rv64::store(size, r, base, off) : Rv64::load(size, uns, r, base, off);
    }
};

class FuncGen : public LoadStoreGen<FuncGen> {
    friend class FuncAlloc<FuncGen>;
    friend class LoadStoreGen<FuncGen>;

   public:
    FuncGen(Function& f, const Module& m, FuncCode& out, const CodegenOptions& opts, bool far_calls)
        : LoadStoreGen(f, m, opts.optimize), out_(out), a_(out.a), use_fp_(opts.frame_pointer), fp_chain_(opts.frame_pointer), far_(far_calls), dbg_(opts.debug), no_rvv_(opts.no_rvv) {}

    void run() {
        compact_ids(f_);
        prepare();
        opt_ = optimized_ && f_.blocks.size() > 1 && !lone_switch();
        frame_facts();
        if (has_musttail(f_)) [[unlikely]] this->note_musttail(*musttail_of(f_));
        rf_ = &riscv64_register_file(use_fp_);
        analyze();
        allocate();
        if (opt_) promote_spilled_uses();
        layout_frame();
        if (dbg_) [[unlikely]] debug_frame();
        shrink_wrap();
        emit();
        finish();
    }

   private:
    static constexpr i32 first_arg_reg = A0;
    FuncCode& out_;
    Rv64Asm& a_;
    bool use_fp_, fp_chain_, far_, dbg_, no_rvv_;
    bool keeps_fp_ = false;   // the caller's fp is in the frame
    u64 upper_ = 0, lower_ = 0;
    u32 vstate_ = 0;
    struct Table {
        usize at;
        Vec<i32> blocks;
    };
    Vec<Table> tables_;

    RegMask allowed_regs(Ty t, const RegMask* cls) const {
        // v0 is the mask register.
        if (is_vec_ty(t)) return cls[RegisterFile::Float] & rf_->caller_saved & ~(RegMask{1} << V);
        return is_fp(t) ? cls[RegisterFile::Float] : cls[RegisterFile::Int];
    }
    static bool cheap_remat(const Inst* o) { return o->op == Op::Const && imm_seq(1, const_of(o)).n <= 2; }
    bool takes_imm(const Inst* u, const Inst* c) const { return !opt_ || imm_use(u, c); }
    void def_hints(Inst* i, LiveInterval& iv, Block*, usize) {
        if ((i->op == Op::Copy || i->op == Op::Trunc || i->op == Op::SExt || i->op == Op::ZExt) && !folded(i->ops[0]->id))
            iv.add_hint(i->ops[0]->id);
        if (calls(i) && i->op != Op::MemCopy) iv.fixed_hint = i8(arg_reg(is_fp(i->ty), 0));
        if (i->op == Op::CallHi) iv.fixed_hint = i8(result_reg(i->ops[0], i));
    }
    void frame_facts() {
        if (facts_) return;
        facts_ = true;
        bool alloca = false;
        for (Inst* i : insts_of(f_)) {
            if (i->dead) continue;
            bool frame_addr = is_asm(i, AsmOp::FrameAddr);
            if (is_asm(i, AsmOp::ReturnAddr) || frame_addr) needs_fp_ = has_call_ = true;
            if (frame_addr) use_fp_ = true;
            if (i->op == Op::Alloca) align_ = max(align_, i->align()), alloca = true;
        }
        if (align_ > 16) use_fp_ = true;
        may_tail_ = !alloca && !f_.calls_setjmp && !f_.root_of;   // (a root ends with stop(), not at its ra)
        u32 n[3] = {};
        for (Ty t : f_.params) next_arg(is_fp(t), n);
        stack_params_ = n[2] > 0;
        for (Inst* i : insts_of(f_))
            if (!i->dead && i->op == Op::Call && !is_dyncall(i) && !tail_call(i)) has_call_ = true;
    }
    static i32 park_reg(bool fp) { return fp ? V + i32(FS1) : i32(S0); }
    void load_stack_arg(i32 l, i32 k) {
        u32 base = align_ > 16 ? FP : SP;
        i64 off = 8 * k + (align_ > 16 ? 0 : i64(lower_ + upper_));
        u32 r = l >= V ? u32(l - V) : l >= 0 ? u32(l) : S0;
        mem_access({3, l >= V, false}, r, base, off);
        if (l < 0) mem_access({3, false, true}, S0, SP, slot_off(l));
    }
    usize block_start() {
        vstate_ = 0;
        if (dbg_ && !wrap_) [[unlikely]] cfi_body();
        return a_.pos();
    }

    bool only_condition(const Inst* c) const {
        if (!is_compare(c->op)) return false;
        auto users = uses_[c->id];
        return users.size() == 1 && users[0]->block == c->block && cond_reader(users[0], c);
    }
    static bool low_mask(i64 v, u32 w) {
        u64 u = w == 32 ? u32(v) : u64(v);
        return u && !(u & (u + 1)) && u32(std::countr_one(u)) < w;
    }
    static bool one_clear_bit(i64 v) { return std::has_single_bit(~u64(v)); }
    bool imm_use(const Inst* u, const Inst* c) const {
        i64 v = const_of(c);
        u32 w = narrow(u->ty) ? 32 : 64;
        switch (u->op) {
            case Op::Phi:
            case Op::Call:
            case Op::Ret: return true;
            case Op::Add: return fits12(v);
            case Op::Sub: return u->ops[1] == c ? fits12(-v) : v == 0;
            case Op::And: return fits12(v) || low_mask(v, w) || one_clear_bit(v);
            case Op::Or:
            case Op::Xor: return fits12(v) || std::has_single_bit(u64(v));
            case Op::Shl:
            case Op::Shr:
            case Op::Sar:
            case Op::Rotl: return u->ops[1] == c && u->ops[0] != c;
            case Op::Store: return u->ops[1] == c && u->ops[0] != c && v == 0;
            case Op::Select: return u->ops[0] != c && v == 0;
            default:
                if (!is_int_compare(u->op) || u->ops[0] == u->ops[1]) return false;
                if (v == 0) return true;
                if (u->op == Op::Eq || u->op == Op::Ne)
                    return fits12(-v) && !(only_condition(u) && uses_[u->id][0]->op == Op::CondBr);
                return !only_condition(u) && compare_imm(u->ops[1] == c ? u->op : mirrored_compare(u->op), v);
        }
    }
    // x op v as slti/sltiu (perhaps of v + 1, perhaps inverted).
    static bool compare_imm(Op op, i64 v) {
        switch (op) {
            case Op::Slt:
            case Op::Sge:
            case Op::Ult:
            case Op::Uge: return fits12(v);
            case Op::Sle:
            case Op::Sgt: return v != INT64_MAX && fits12(v + 1);
            case Op::Ule:
            case Op::Ugt: return v != -1 && v != INT64_MAX && fits12(v + 1);
            default: return false;
        }
    }
    bool in_place(const Inst* u, const Inst* c) const { return c->op == Op::Const && imm_use(u, c); }

    void analyze() {
        usize n = usize(f_.next_id);
        skip_.assign(n, Fold::None);
        uses_.build(f_);
        alloca_off_.assign(n, 0);
        auto indexed = [&](const Inst* a) {
            return optimized_ && any_of(uses_[a->id], [&](const Inst* u) {
                return u->op == Op::Add && u->ty == Ty::I64 && u->ops[0] == a && u->ops[1] != a && u->ops[1]->op != Op::Const;
            });
        };
        auto made_in_place = [&](const Inst* i) {
            return (i->op == Op::Alloca && !indexed(i)) || !i->block
                || (!optimized_ && (i->op == Op::Const || i->op == Op::FConst || i->op == Op::GlobalAddr || i->op == Op::StrAddr));
        };
        auto fold_reader = [&](Inst* i, Fold k) {
            skip_[i->id] = k;
            for (const Inst* o : i->ops)
                if (o->block && o->block != i->block) f_.cross_valid = false;
        };
        for (Block* b : f_.blocks)
            for (Inst* i : b->insts) {
                if (i->dead) continue;
                if (is_vec_ty(i->ty)) slot_ = 16;
                if ((i->op == Op::Call || i->op == Op::Ret) && any_of(i->ops, [](const Inst* o) { return is_vec_ty(o->ty); }))
                    fatal("{}: vector arguments and results are not supported on RISC-V", codegen_fn);
                for (Inst* o : i->ops)
                    if (made_in_place(o)) skip_[o->id] = Fold::Remat;
                if (made_in_place(i)
                    || (i->op == Op::Const && std::ranges::all_of(uses_[i->id], [&](Inst* u) { return imm_use(u, i); })))
                    skip_[i->id] = Fold::Remat;
                else if (only_condition(i)) fold_reader(i, Fold::Fused);
            }
        for (Block* b : f_.blocks)
            for (Inst* i : b->insts) {
                if (i->dead || i->op != Op::Add || i->ty != Ty::I64) continue;
                auto users = uses_[i->id];
                Inst* base = i->ops[0];
                Inst* x = i->ops[1];
                if (x->op != Op::Const || skip_[x->id] != Fold::Remat || base == x || users.empty()
                    || (skip_[base->id] != Fold::None && base->op != Op::Alloca) || !fits12(x->imm)
                    || !std::ranges::all_of(users, [&](Inst* u) { return (u->block == b || optimized_) && mem_user(u, i); }))
                    continue;
                if (optimized_) f_.cross_valid = false;
                fold_reader(i, Fold::Address);
            }
        for (Block* b : f_.blocks)
            for (Inst* g : b->insts) {
                if (g->dead || g->op != Op::GlobalAddr || g->imm < 0 || skip_[g->id] != Fold::None || uses_[g->id].size() != 1)
                    continue;
                Inst* u = uses_[g->id][0];
                if (u->block == b && (mem_user(u, g) || (skip_[u->id] == Fold::Address && u->ops[0] == g)))
                    skip_[g->id] = Fold::Page;
            }
        auto low_reader = [](const Inst* u, const Inst* t) {
            if (u->op == Op::Store)
                return u->ops[1] == t && u->ops[0] != t && u->mem != Ty::None && !is_fp(u->mem) && ty_size(u->mem) <= 4;
            if (u->op == Op::SExt8 || u->op == Op::SExt16 || u->op == Op::ZExt8 || u->op == Op::ZExt16) return true;
            return u->ty == Ty::I32
                && (u->op == Op::Add || u->op == Op::Sub || u->op == Op::Mul || u->op == Op::Shl || u->op == Op::Shr || u->op == Op::Sar);
        };
        for (Block* b : f_.blocks)
            for (Inst* i : b->insts) {
                auto users = uses_[i->id];
                if (i->dead || i->op != Op::Trunc || i->ty != Ty::I32 || skip_[i->id] != Fold::None || users.empty()
                    || skip_[i->ops[0]->id] != Fold::None)
                    continue;
                if (std::ranges::all_of(users, [&](const Inst* u) { return u->block == b && low_reader(u, i); }))
                    fold_reader(i, Fold::Low);
            }
        auto plain = [&](const Inst* o) { return skip_[o->id] == Fold::None || skip_[o->id] == Fold::Remat; };
        for (Block* b : f_.blocks)
            for (Inst* i : b->insts) {
                if (i->dead || skip_[i->id] != Fold::None || (i->ty != Ty::I32 && i->ty != Ty::I64)) continue;
                bool wide = i->ty == Ty::I64;
                bool scale = i->op == Op::Shl && wide && i->ops[1]->op == Op::Const && i->ops[1]->imm >= 1 && i->ops[1]->imm <= 3;
                bool ext = i->op == Op::ZExt && wide;
                if ((!scale && !ext && i->op != Op::Not) || uses_[i->id].size() != 1 || !plain(i->ops[0])) continue;
                Inst* u = uses_[i->id][0];
                if (u->block != b || u->ty != i->ty || skip_[u->id] != Fold::None || u->ops.size() != 2 || u->ops[0] == u->ops[1])
                    continue;
                Inst* other = u->ops[u->ops[0] == i ? 1 : 0];
                if (ext && u->op == Op::Shl && u->ops[0] == i && other->op == Op::Const) {
                    fold_reader(i, Fold::Operand);
                    continue;
                }
                if (!plain(other) || (other->op == Op::Const && imm_use(u, other))) continue;
                bool logic = u->op == Op::And || u->op == Op::Or || u->op == Op::Xor;
                if (i->op == Op::Not ? logic : u->op == Op::Add) fold_reader(i, Fold::Operand);
            }
        // A zero extension folds into a scaled index only through the shift that holds it.
        for (Block* b : f_.blocks)
            for (Inst* i : b->insts) {
                if (i->dead || i->op != Op::ZExt || skip_[i->id] != Fold::None || uses_[i->id].size() != 1 || !plain(i->ops[0]))
                    continue;
                Inst* s = uses_[i->id][0];
                if (s->block == b && s->op == Op::Shl && s->ops[0] == i && skip_[s->id] == Fold::Operand)
                    fold_reader(i, Fold::Operand);
            }
        compute_positions();
        dyncall_points();
        build_intervals(compute_live_out());
    }

    // A dyncall changes a0, a1 and the registers of its arguments and results, and no other: the host keeps to that, also
    // when its function calls back in. So it is no call to the allocator, but an instruction with registers of its own.
    void dyncall_points() {
        scratch_points_.clear(), alloc_scratch_.clear();
        for (Inst* i : fixed_insts_) {
            if (!is_dyncall(i) || i->dead) continue;
            RegMask m = RegMask{3} << A0 | ((RegMask{1} << i->callee->dyncall_floats) - 1) << (V + i32(A0));
            u32 n[3] = {};
            for (Inst* o : i->ops)
                if (i32 r = next_arg(is_fp(o->ty), n); r >= 0) m |= RegMask{1} << arg_reg(is_fp(o->ty), r);
            if (n[2]) fatal("{}: a dyncall has more arguments than registers", codegen_fn);
            // Just behind it: a value that it is the last to use can be in any of them, one that lives on in none.
            const i32 at = pos_[i->id] + 1;
            FixedPoint p{at, -1, m, 0};
            if (i->ty != Ty::None && !uses_[i->id].empty()) p.exempt = i->id, p.exempt_regs = RegMask{1} << arg_reg(is_fp(i->ty), 0);
            alloc_scratch_.push_back(p);
            scratch_points_.push_back({at, m});
        }
    }

    void layout_frame() {
        u64 out_area = 0;
        for (Inst* i : insts_of(f_)) {
            if (i->dead || i->op != Op::Call) continue;
            u32 n[3] = {};
            for (Inst* o : i->ops) next_arg(is_fp(o->ty), n);
            out_area = max<u64>(out_area, 8 * n[2]);
        }
        // The host sets sp and ra for each call, and restores the registers of what the call interrupted.
        for (u32 r = 8; r <= 27 && !f_.root_of; ++r) {
            if (r > 9 && r < 18) continue;
            if (used_mask_ >> r & 1) saved_int_.push_back(r);
            if (used_mask_ >> (V + r) & 1) saved_fp_.push_back(r);
        }
        const bool bare = f_.root_of && !needs_fp_ && !fp_chain_;
        record_ = has_call_ && !bare, keeps_fp_ = use_fp_ && !bare;
        u64 saved = 8 * (saved_int_.size() + saved_fp_.size() + record_ + keeps_fp_);
        u64 off = (out_area + 15) & ~u64{15};
        for (Inst* i : insts_of(f_)) {
            if (i->dead || i->op != Op::Alloca) continue;
            u64 al = max<u64>(i->align(), 8);
            off = (off + al - 1) & ~(al - 1);
            alloca_off_[i->id] = i64(off);
            off += max<u64>(u64(i->imm), 1);
        }
        off = (off + u64(slot_) - 1) & ~u64(slot_ - 1);
        spill_off_ = i64(off);
        off = (off + u64(slot_ * n_spills_) + 7) & ~u64{7};
        if (off >= u64{1} << 31) fatal("stack frame of '{}' exceeds 2 GiB", codegen_fn);
        upper_ = (off + saved + 15) & ~u64{15};
        if (upper_ > 2032 || align_ > 16) {
            upper_ = (saved + 15) & ~u64{15};
            lower_ = ((off + 15) & ~u64{15}) + (align_ > 16 ? align_ : 0);
        }
        frame_ = upper_ + lower_ > 0;
    }
    void sp_down(u64 n) {
        if (n > 4096) {
            i64 pages = i64(n & ~u64{0xFFF});
            a_.mov_imm(S1, -pages);
            a_.ins(rr(Rr::Add, S1, S1, SP));
            if (dbg_ && !use_fp_) [[unlikely]] cfi(S1, i64(upper_) + pages, true);
            a_.ins(lui(S2, 1));
            usize loop = a_.pos();
            a_.ins(rr(Rr::Sub, SP, SP, S2));
            a_.ins(Rv64::store(3, ZR, SP, 0));
            a_.back(loop, BNE, SP, S1);
            n &= 0xFFF;
        }
        if (n) add_off(SP, SP, -i64(n));
    }
    void add_off(u32 rd, u32 base, i64 off) {
        if (off == 0 && rd == base) return;
        if (fits12(off)) return a_.ins(addi(rd, base, i32(off)));
        u32 t = rd == base ? S3 : rd;
        a_.mov_imm(t, off);
        a_.ins(rr(Rr::Add, rd, base, t));
    }
    void save_regs(bool load) {
        i32 at = i32(upper_);
        if (record_) a_.ins(Mem{3, false, !load}.word(RA, SP, at -= 8));
        if (keeps_fp_) a_.ins(Mem{3, false, !load}.word(FP, SP, at -= 8));
        for (u32 r : saved_int_) a_.ins(Mem{3, false, !load}.word(r, SP, at -= 8));
        for (u32 r : saved_fp_) a_.ins(Mem{3, true, !load}.word(r, SP, at -= 8));
    }
    void prologue() {
        if (!frame_) return;
        if (upper_) a_.ins(addi(SP, SP, -i32(upper_)));
        if (dbg_) [[unlikely]] cfi(SP, i64(upper_), false);
        save_regs(false);
        if (dbg_) [[unlikely]] cfi(SP, i64(upper_), true);
        if (use_fp_) a_.ins(addi(FP, SP, i32(upper_)));
        if (dbg_ && use_fp_) [[unlikely]] cfi(FP, 0, true);
        sp_down(lower_);
        if (dbg_) [[unlikely]] cfi_body();
        if (align_ <= 16) return;
        if (align_ <= 2048) return a_.ins(andi(SP, SP, -i32(align_)));
        u32 k = u32(std::countr_zero(align_));
        a_.ins(srli(SP, SP, k));
        a_.ins(slli(SP, SP, k));
    }
    void epilogue(bool ret_too = true) {
        if (ret_too && f_.root_of) return a_.ins(stop());
        if (framed_) {
            if (align_ > 16) a_.ins(addi(SP, FP, -i32(upper_)));
            else add_off(SP, SP, i64(lower_));
            if (dbg_) [[unlikely]] cfi(SP, i64(upper_), true);
            save_regs(true);
            if (dbg_) [[unlikely]] cfi(SP, i64(upper_), false);
            if (upper_) a_.ins(addi(SP, SP, i32(upper_)));
            if (dbg_) [[unlikely]] cfi(SP, 0, false);
        }
        if (ret_too) a_.ins(ret());
    }

    // The DWARF numbers: x0-x31 are 0-31, f0-f31 are 32-63. The CFA is sp at the call, which is fp too.
    u32 last_line_ = 0;
    void debug_frame() {
        out_.dbg = std::make_unique<FuncDebug>();
        FuncDebug& d = *out_.dbg;
        d.has_cfi = true, d.outermost = f_.root_of != nullptr;
        i16 at = 0;
        if (record_) d.saves.push_back({u8(RA), at = i16(at - 8)});
        if (keeps_fp_) d.saves.push_back({u8(FP), at = i16(at - 8)});
        for (u32 r : saved_int_) d.saves.push_back({u8(r), at = i16(at - 8)});
        for (u32 r : saved_fp_) d.saves.push_back({u8(32 + r), at = i16(at - 8)});
        if (f_.decl_line) d.lines.push_back({0, f_.decl_line}), last_line_ = f_.decl_line;
        if (f_.debug_vars.empty()) return;
        UnorderedMap<const Inst*, i64> at_sp;
        for (const Inst* i : insts_of(f_))
            if (!i->dead && i->op == Op::Alloca) at_sp[i] = alloca_off_[i->id];
        i64 size = i64(upper_ + lower_);
        if (align_ > 16) d.frame = i32(size), d.align = i32(align_), size = 0;
        for (const IR::DebugVar& v : f_.debug_vars) {
            auto it = at_sp.find(v.slot);
            d.var_off.push_back(it == at_sp.end() ? no_var_off : i32(it->second - size));
        }
    }
    void note_line(const Inst* i) {
        u32 l = usize(i->id) < f_.lines.size() ? f_.lines[i->id] : 0;
        if (!l || l == last_line_) return;
        last_line_ = l;
        Vec<Pair<u32, u32>>& v = out_.dbg->lines;
        u32 at = u32(a_.pos());
        if (!v.empty() && v.back().first == at) v.back().second = l;
        else v.push_back({at, l});
    }
    void cfi(u32 reg, i64 off, bool saved) {
        CfiRow r{u32(a_.pos()), i32(off), u8(reg), saved ? u8(out_.dbg->saves.size()) : u8{0}};
        Vec<CfiRow>& v = out_.dbg->cfi;
        if (!v.empty() && v.back().at == r.at) v.pop_back();
        CfiRow prev = v.empty() ? CfiRow{0, 0, u8(SP), 0} : v.back();
        if (prev.cfa_reg != r.cfa_reg || prev.cfa_off != r.cfa_off || prev.saved != r.saved) v.push_back(r);
    }
    void cfi_body() {
        if (!framed_) cfi(SP, 0, false);
        else if (use_fp_) cfi(FP, 0, true);
        else cfi(SP, i64(upper_ + lower_), true);
    }

    void mem_access(Mem m, u32 r, u32 base, i64 off) {
        if (!fits12(off)) {
            a_.mov_imm(S3, i64(u64(off) - u64(i64(lo12(off)))));
            a_.ins(rr(Rr::Add, S3, S3, base));
            base = S3, off = lo12(off);
        }
        a_.ins(m.word(r, base, i32(off)));
    }
    // Vector code runs with a fixed length: RVA23 has at least 128-bit registers, so these fit one.
    void set_v(u32 n, u32 vt) {
        if (no_rvv_) fatal("internal: riscv64: vector code with -mno-rvv in {}", codegen_fn);
        u32 s = vt << 8 | n;
        if (vstate_ == s) return;
        a_.ins(vsetivli(ZR, n, vt));
        vstate_ = s;
    }
    void vec_access(bool store, u32 v, u32 base, i64 off) {
        if (off) add_off(S3, base, off), base = S3;
        set_v(16, vtype(E8, M1));
        a_.ins(store ? vse8(v, base) : vle8(v, base));
    }
    void vec_move(u32 d, u32 s) {
        if (d == s) return;
        if (!vstate_) set_v(16, vtype(E8, M1));
        a_.ins(vmv1r(d, s));
    }

    i32 pooled(i64 bits) {
        u8 bytes[8];
        std::memcpy(bytes, &bits, 8);
        return pool_constant(mod_, f_, bytes, 8);
    }
    void iconst(u32 r, i64 v) {
        ImmSeq s = imm_seq(r, v);
        if (s.n > 3) {
            i32 g = pooled(v);
            data_hi(out_, r, g, 0, false, false);
            return data_lo(out_, Rv64::load(3, false, r, r, 0), g, 0, false, false);
        }
        for (int k = 0; k < s.n; ++k) a_.ins(s.w[k]);
    }
    void fconst(u32 d, const Inst* c) {
        bool dbl = c->ty != Ty::F32;
        u64 bits = fp_bits(c->fimm, !dbl);
        f64 x = dbl ? c->fimm : f64(f32_value(c->fimm));
        if (bits == 0) return a_.ins(fmv_from_gpr(dbl, d, ZR));
        if (i32 k = fli_index(x); k >= 0) return a_.ins(fli(dbl, d, u32(k)));
        if (i32 k = fli_index(-x); k >= 0) {
            a_.ins(fli(dbl, d, u32(k)));
            return a_.ins(fsgn(Sgn::Jn, dbl, d, d, d));
        }
        i64 v = dbl ? i64(bits) : i64(i32(u32(bits)));
        if (dbl && imm_seq(S3, v).n > 2) {
            i32 g = pooled(v);
            data_hi(out_, S3, g, 0, false, false);
            return data_lo(out_, fload(3, d, S3, 0), g, 0, false, false);
        }
        a_.mov_imm(S3, v);
        a_.ins(fmv_from_gpr(dbl, d, S3));
    }
    void remat(const Inst* v, u32 r) {
        switch (v->op) {
            case Op::Alloca: return add_off(r, SP, alloca_off_[v->id]);
            case Op::Const: return iconst(r, const_of(v));
            case Op::FConst:
                return iconst(r, v->ty == Ty::F32 ? i64(fp_bits(v->fimm, true) | ~u64{0} << 32) : i64(fp_bits(v->fimm, false)));
            case Op::StrAddr: return mov_addr(out_, r, i32(v->imm), true, false);
            case Op::GlobalAddr: return mov_addr(out_, r, i32(v->imm), false, tls_global(v));
            default: fatal("internal: riscv64: {} is not made in place (in {})", op_name(v->op), codegen_fn);
        }
    }
    u32 R(const Inst* v, u32 scratch) {
        if (skip_[v->id] == Fold::Low) v = v->ops[0];
        if (v->op == Op::Const && const_of(v) == 0) return ZR;
        if (skip_[v->id] == Fold::Remat) {
            remat(v, scratch);
            return scratch;
        }
        i32 l = loc_[v->id];
        if (l >= V) {
            a_.ins(fmv_to_gpr(v->ty != Ty::F32, scratch, u32(l - V)));
            return scratch;
        }
        if (l >= 0) return u32(l);
        if (!is_slot(l)) fatal("internal: riscv64: %%%d (%s) has no location in %s", v->id, op_name(v->op), codegen_fn);
        mem_access({3, false, false}, scratch, SP, slot_off(l));
        return scratch;
    }
    u32 F(const Inst* v, u32 scratch) {
        i32 l = loc_of(v);
        if (l >= V) return u32(l - V);
        if (is_slot(l)) {
            if (is_vec_ty(v->ty)) vec_access(false, scratch, SP, slot_off(l));
            else mem_access({3, true, false}, scratch, SP, slot_off(l));
        } else if (v->op == Op::FConst) fconst(scratch, v);
        else a_.ins(fmv_from_gpr(v->ty != Ty::F32, scratch, R(v, S3)));
        return scratch;
    }
    u32 D(const Inst* i, u32 scratch) const {
        i32 l = loc_[i->id];
        if (l >= V) return u32(l - V);
        return l >= 0 ? u32(l) : scratch;
    }
    void done(const Inst* i, u32 r) {
        i32 l = loc_[i->id];
        if (!is_slot(l)) return;
        if (is_vec_ty(i->ty)) vec_access(true, r, SP, slot_off(l));
        else mem_access({3, is_fp(i->ty), true}, r, SP, slot_off(l));
    }

    void move(i32 dst, i32 src, const Inst* val) {
        if (dst == src || dst == no_loc) return;
        if (is_vec_ty(val->ty)) {
            if (dst >= V && src >= V) return vec_move(u32(dst - V), u32(src - V));
            u32 r = u32(dst >= V ? dst - V : src >= V ? src - V : FS2);
            if (src < V) vec_access(false, r, SP, slot_off(src));
            if (dst < V) vec_access(true, r, SP, slot_off(dst));
            return;
        }
        bool dbl = val->ty != Ty::F32;
        if (dst >= V) {
            u32 d = u32(dst - V);
            if (src == no_loc) {
                if (val->op == Op::FConst) return fconst(d, val);
                remat(val, S1);
                a_.ins(fmv_from_gpr(dbl, d, S1));
            } else if (is_slot(src)) mem_access({3, true, false}, d, SP, slot_off(src));
            else if (src >= V) a_.ins(fmv(d, u32(src - V)));
            else a_.ins(fmv_from_gpr(dbl, d, u32(src)));
            return;
        }
        if (dst >= 0) {
            if (src == no_loc) remat(val, u32(dst));
            else if (is_slot(src)) mem_access({3, false, false}, u32(dst), SP, slot_off(src));
            else if (src >= V) a_.ins(fmv_to_gpr(dbl, u32(dst), u32(src - V)));
            else a_.ins(mv(u32(dst), u32(src)));
            return;
        }
        u32 r = S1;
        if (src == no_loc) {
            if (val->op == Op::Const && const_of(val) == 0) r = ZR;
            else remat(val, S1);
        } else if (is_slot(src)) mem_access({3, false, false}, S1, SP, slot_off(src));
        else if (src >= V) return mem_access({3, true, true}, u32(src - V), SP, slot_off(dst));
        else r = u32(src);
        mem_access({3, false, true}, r, SP, slot_off(dst));
    }

    // A condition as a branch: taken when `c a, b` holds.
    struct Test {
        u32 c, a, b;
        [[nodiscard]] Test inverted() const { return {c ^ 1, a, b}; }
    };
    bool fp_compare(const Inst* c, u32 d) {
        u32 a = F(c->ops[0], FS0), b = F(c->ops[1], FS1), dbl = dbl_of(c->ops[0]->ty);
        switch (c->op) {
            case Op::FEq:
            case Op::FNe: a_.ins(fcmp(Fcmp::Eq, dbl, d, a, b)); return c->op == Op::FNe;
            case Op::FLt: a_.ins(fcmp(Fcmp::Ltq, dbl, d, a, b)); return false;
            case Op::FLe: a_.ins(fcmp(Fcmp::Leq, dbl, d, a, b)); return false;
            case Op::FGt: a_.ins(fcmp(Fcmp::Ltq, dbl, d, b, a)); return false;
            default: a_.ins(fcmp(Fcmp::Leq, dbl, d, b, a)); return false;
        }
    }
    Test test(Inst* c) {
        if (skip_[c->id] != Fold::Fused) return {BNE, R(c, S0), ZR};
        if (is_fcompare(c->op)) return fp_compare(c, S0) ? Test{BEQ, S0, ZR} : Test{BNE, S0, ZR};
        u32 x = R(c->ops[0], S0), y = R(c->ops[1], S1);
        switch (c->op) {
            case Op::Eq: return {BEQ, x, y};
            case Op::Ne: return {BNE, x, y};
            case Op::Slt: return {BLT, x, y};
            case Op::Sge: return {BGE, x, y};
            case Op::Sgt: return {BLT, y, x};
            case Op::Sle: return {BGE, y, x};
            case Op::Ult: return {BLTU, x, y};
            case Op::Uge: return {BGEU, x, y};
            case Op::Ugt: return {BLTU, y, x};
            default: return {BGEU, y, x};
        }
    }
    struct Truth {
        u32 r;
        bool inverted;
    };
    // The compare as a register that is nonzero when it holds (or, inverted, when it does not); 0 or 1 but for Eq, Ne.
    Truth truth(Inst* c, u32 d) {
        if (is_fcompare(c->op)) {
            bool inv = fp_compare(c, d);
            return {d, inv};
        }
        Inst* x = c->ops[0];
        Inst* y = c->ops[1];
        Op op = c->op;
        if (x->op == Op::Const && y->op != Op::Const) std::swap(x, y), op = mirrored_compare(op);
        bool konst = y->op == Op::Const;
        i64 v = konst ? const_of(y) : 0;
        u32 rx = R(x, S0);
        if (op == Op::Eq || op == Op::Ne) {
            if (konst && v == 0) return {rx, op == Op::Eq};
            if (konst && v != INT64_MIN && fits12(-v)) a_.ins(addi(d, rx, i32(-v)));
            else a_.ins(rr(Rr::Xor, d, rx, R(y, S1)));
            return {d, op == Op::Eq};
        }
        bool uns = op >= Op::Ult, up = op == Op::Sle || op == Op::Sgt || op == Op::Ule || op == Op::Ugt;
        if (konst && compare_imm(op, v)) {
            i32 k = i32(v) + up;
            a_.ins(uns ? sltiu(d, rx, k) : slti(d, rx, k));
            return {d, op == Op::Sge || op == Op::Uge || op == Op::Sgt || op == Op::Ugt};
        }
        u32 ry = R(y, S1);
        if (up) std::swap(rx, ry);
        a_.ins(rr(uns ? Rr::Sltu : Rr::Slt, d, rx, ry));
        return {d, op == Op::Sge || op == Op::Uge || op == Op::Sle || op == Op::Ule};
    }
    void set_bool(Inst* c, u32 d, bool invert) {
        if (!is_compare(c->op)) return a_.ins(invert ? seqz(d, R(c, S0)) : snez(d, R(c, S0)));
        if (skip_[c->id] != Fold::Fused && loc_[c->id] != no_loc && c->block && !in_making_) {
            u32 r = R(c, S0);
            return a_.ins(invert ? xori(d, r, 1) : mv(d, r));
        }
        Truth t = truth(c, d);
        bool inv = t.inverted != invert;
        if (c->op == Op::Eq || c->op == Op::Ne) a_.ins(inv ? seqz(d, t.r) : snez(d, t.r));
        else if (inv) a_.ins(xori(d, t.r, 1));
        else if (d != t.r) a_.ins(mv(d, t.r));
    }
    bool in_making_ = false;

    void jump(Block* from, Block* to) {
        if (next_block(from) != fwd_[to->id]) a_.jump(fwd_[to->id]->id, jal(ZR, 0));
    }
    void branch_to(Block* to, Test t) { a_.jump(fwd_[to->id]->id, branch(t.c, t.a, t.b, 0)); }
    void cond_branch(Inst* i) {
        Block* b = i->block;
        Test t = test(i->ops[0]);
        if (next_block(b) == fwd_[b->succs[0]->id]) return branch_to(b->succs[1], t.inverted());
        branch_to(b->succs[0], t);
        jump(b, b->succs[1]);
    }
    void jump_table(Inst* t) {
        Block* b = t->block;
        Inst* v = t->ops[0];
        bool w = narrow(v->ty);
        JumpTargets jt = jump_targets(f_, t);
        i64 m = w ? i64(i32(jt.min)) : i64(jt.min);
        u32 idx = R(v, S0);
        if (m) {
            if (m != INT64_MIN && fits12(-m)) a_.ins(w ? addiw(S0, idx, i32(-m)) : addi(S0, idx, i32(-m)));
            else a_.mov_imm(S1, m), a_.ins(rr(Rr::Sub, S0, idx, S1, w));
            idx = S0;
        }
        if (!f_.switches[t->imm].in_range) {
            a_.mov_imm(S1, i64(jt.targets.size()));
            branch_to(b->succs[0], {BGEU, idx, S1});
        }
        Table table{a_.pos(), {}};
        for (Block* x : jt.targets) table.blocks.push_back(fwd_[x->id]->id);
        tables_.push_back(std::move(table));
        a_.ins32(auipc(S1, 0));
        a_.ins32(addi(S1, S1, 0));
        a_.ins(rr(Rr::Sh2add, S2, idx, S1));
        a_.ins(Rv64::load(2, false, S2, S2, 0));
        a_.ins(rr(Rr::Add, S1, S1, S2));
        a_.ins(jalr(ZR, S1));
    }
    void finish() {
        a_.finish(block_pos_, [&](auto&& place) {
            for (DataFix& d : out_.data) d.at = u32(place(d.at));
            for (CallFix& c : out_.calls) c.at = u32(place(c.at));
            for (Table& t : tables_) t.at = place(t.at);
            if (!dbg_) [[likely]] return;
            for (auto& l : out_.dbg->lines) l.first = u32(place(l.first));
            for (CfiRow& r : out_.dbg->cfi) r.at = u32(place(r.at));
        });
        if (tables_.empty()) return;
        if (a_.pos() & 2) a_.ins16(0);
        for (const Table& t : tables_) {
            i64 off = i64(a_.pos()) - i64(t.at);
            a_.set(t.at, auipc(S1, hi20(off)));
            a_.set(t.at + 4, addi(S1, S1, lo12(off)));
            usize start = a_.pos();
            for (i32 b : t.blocks) a_.ins32(u32(block_pos_[usize(b)] - start));
        }
    }

    struct Addr {
        u32 base;
        i64 off = 0;
        i32 global = -1;
        bool tls = false;
    };
    bool paged(const Inst* g) const {
        return g->op == Op::GlobalAddr && g->imm >= 0 && (skip_[g->id] == Fold::Remat || skip_[g->id] == Fold::Page);
    }
    Addr page(const Inst* g, i64 k) {
        bool tls = tls_global(g);
        data_hi(out_, S1, i32(g->imm), k, false, tls);
        return {S1, k, i32(g->imm), tls};
    }
    Addr address(Inst* a) {
        if (skip_[a->id] == Fold::Remat && a->op == Op::Alloca) return {SP, alloca_off_[a->id]};
        if (paged(a)) return page(a, 0);
        if (skip_[a->id] != Fold::Address) return {R(a, S1)};
        Inst* base = a->ops[0];
        i64 k = a->ops[1]->imm;
        if (paged(base)) return page(base, k);
        if (base->op == Op::Alloca && skip_[base->id] == Fold::Remat) return {SP, alloca_off_[base->id] + k};
        return {R(base, S1), k};
    }
    void access(Mem m, u32 r, const Addr& at) {
        if (at.global >= 0) data_lo(out_, m.word(r, at.base, 0), at.global, at.off, false, at.tls);
        else mem_access(m, r, at.base, at.off);
    }
    void access_vec(bool store, u32 v, const Addr& at) {
        if (at.global < 0) return vec_access(store, v, at.base, at.off);
        data_lo(out_, addi(S1, S1, 0), at.global, at.off, false, at.tls);
        vec_access(store, v, S1, 0);
    }
    void load(Inst* i) {
        Ty mem = i->mem == Ty::None ? i->ty : i->mem;
        Addr m = address(i->ops[0]);
        if (is_vec_ty(i->ty)) {
            u32 d = D(i, FS0);
            access_vec(false, d, m);
            return done(i, d);
        }
        u32 size = log2_size(mem);
        if (is_fp(i->ty)) {
            u32 d = D(i, FS0);
            access({size, true, false}, d, m);
            if (is_fp(mem) && i->ty != mem) a_.ins(mem == Ty::F32 ? fcvt_d_s(d, d) : fcvt_s_d(d, d));
            return done(i, d);
        }
        bool uns = size < 2 ? !i->mem_signed : size == 2 && !is_fp(mem) && i->ty == Ty::I64 && !i->mem_signed;
        u32 d = D(i, S0);
        access({size, false, false, uns}, d, m);
        done(i, d);
    }
    void store(Inst* i) {
        Inst* v = i->ops[1];
        Ty mem = i->mem == Ty::None ? v->ty : i->mem;
        if (is_vec_ty(v->ty)) {
            u32 r = F(v, FS0);
            return access_vec(true, r, address(i->ops[0]));
        }
        u32 size = log2_size(mem);
        if (is_fp(mem) && v->op == Op::FConst && (skip_[v->id] == Fold::Remat || v->ty != mem)) {
            u64 bits = fp_bits(v->fimm, mem == Ty::F32);
            u32 r = bits ? S0 : ZR;
            if (bits) iconst(S0, mem == Ty::F32 ? i64(i32(u32(bits))) : i64(bits));
            return access({size, false, true}, r, address(i->ops[0]));
        }
        if (is_fp(v->ty) && (is_fp(mem) || loc_of(v) >= V)) {
            u32 r = F(v, FS0);
            if (is_fp(mem) && v->ty != mem) a_.ins(mem == Ty::F32 ? fcvt_s_d(FS0, r) : fcvt_d_s(FS0, r)), r = FS0;
            return access({size, true, true}, r, address(i->ops[0]));
        }
        u32 r = R(v, S0);
        access({size, false, true}, r, address(i->ops[0]));
    }
    void mem_copy(Inst* i) {
        i64 n = i->imm;
        if (n >= 128) {
            Vec<PMove> moves = {{i32(T0), loc_of(i->ops[0]), i->ops[0]}, {i32(T1), loc_of(i->ops[1]), i->ops[1]}};
            parallel(moves);
            if (no_rvv_) {
                a_.mov_imm(T2, n & -16);
                a_.ins(rr(Rr::Add, T2, T2, T0));
                usize loop = a_.pos();
                a_.ins(Rv64::load(3, false, S0, T1, 0));
                a_.ins(Rv64::load(3, false, S1, T1, 8));
                a_.ins(addi(T1, T1, 16));
                a_.ins(Rv64::store(3, S0, T0, 0));
                a_.ins(Rv64::store(3, S1, T0, 8));
                a_.ins(addi(T0, T0, 16));
                a_.back(loop, BNE, T0, T2);
                return copy_words(T0, T1, n & 15);
            }
            a_.mov_imm(T2, n);
            usize loop = a_.pos();
            a_.ins(vsetvli(S0, T2, vtype(E8, M8)));
            a_.ins(vle8(0, T1));
            a_.ins(rr(Rr::Add, T1, T1, S0));
            a_.ins(rr(Rr::Sub, T2, T2, S0));
            a_.ins(vse8(0, T0));
            a_.ins(rr(Rr::Add, T0, T0, S0));
            a_.back(loop, BNE, T2, ZR);
            vstate_ = 0;
            return;
        }
        u32 dst = R(i->ops[0], S1), src = R(i->ops[1], S2);
        if (n >= 32 && !no_rvv_) {
            for (i64 o = 0, k; o < n; o += k) {
                k = min<i64>(n - o, 64);
                if (k < 32) a_.ins(vsetivli(ZR, u32(k), vtype(E8, M4)));
                else a_.mov_imm(S0, k), a_.ins(vsetvli(ZR, S0, vtype(E8, M4)));
                if (o) a_.ins(addi(S3, src, i32(o)));
                a_.ins(vle8(28, o ? S3 : src));
                if (o) a_.ins(addi(S3, dst, i32(o)));
                a_.ins(vse8(28, o ? S3 : dst));
            }
            vstate_ = 0;
            return;
        }
        copy_words(dst, src, n);
    }
    void copy_words(u32 dst, u32 src, i64 n) {
        i64 o = 0;
        for (u32 size = 3;; --size) {
            i64 w = i64{1} << size;
            for (; o + w <= n; o += w) {
                a_.ins(Rv64::load(size, false, S0, src, i32(o)));
                a_.ins(Rv64::store(size, S0, dst, i32(o)));
            }
            if (size == 0) break;
        }
    }

    void call(Inst* i) {
        if (!i->callee) fatal("internal: riscv64: call without a callee in {}", codegen_fn);
        if (calls(i)) save_before_call(i);
        Vec<PMove> moves;
        u32 n[3] = {};
        for (Inst* o : i->ops) {
            bool fp = is_fp(o->ty);
            i32 r = next_arg(fp, n), l = loc_of(o);
            if (r >= 0) moves.push_back({arg_reg(fp, r), l, o});
            else if (l >= V) mem_access({3, true, true}, u32(l - V), SP, 8 * (-1 - r));
            else mem_access({3, false, true}, R(o, S0), SP, 8 * (-1 - r));
        }
        parallel(moves);
        if (tail_call(i)) {
            tail_ret_ = next_inst(i);
            epilogue(false);
            return emit_jump_to(out_, i->callee, false, far_);
        }
        Inst* hi = next_inst(i);
        if (!hi || hi->op != Op::CallHi || hi->ops[0] != i || !live(hi)) hi = nullptr;
        if (is_dyncall(i)) {
            const bool fp = i->ty != Ty::None && is_fp(i->ty), fp_hi = hi && is_fp(hi->ty);
            // The host writes the floating-point results that it has, read or not.
            a_.ins32(dyncall(u32(i->callee->dyncall), n[0], u32(i->ty != Ty::None && !fp) + u32(hi && !fp_hi),
                             n[1] || i->callee->dyncall_floats));
        } else {
            emit_jump_to(out_, i->callee, true, far_);
        }
        vstate_ = 0;
        Vec<PMove> results;
        if (i->ty != Ty::None && live(i)) results.push_back({loc_[i->id], result_reg(i, nullptr), i});
        if (hi) results.push_back({loc_[hi->id], result_reg(i, hi), hi});
        parallel(results);
        if (calls(i)) restore_after_call(i);
    }

    // old = [a1]; [a1] = make(old): a byte or halfword goes through its aligned word (Zabha is not in RVA23).
    // `a0` gets the old value, zero-extended.
    template <class Make>
    void retry_loop(u32 size, bool compare, Make&& make) {
        constexpr u32 old = T0, next = T1, word = T2, mask = 13, shift = 14, at = 15;
        if (size >= 2) {
            if (compare && size == 2) a_.ins(sext_w(A0, A0));
            usize loop = a_.pos();
            a_.ins(amo(Amo::Lr, size, old, ZR, 11));
            usize differs = compare ? a_.hold() : 0;
            make(old, next);
            a_.ins(amo(Amo::Sc, size, next, next, 11, false));
            a_.back(loop, BNE, next, ZR);
            if (compare) a_.bind(differs, BNE, old, A0);
            return a_.ins(size == 2 ? zext_w(A0, old) : mv(A0, old));
        }
        auto cut = [&](u32 d, u32 s) { a_.ins(size ? zext_h(d, s) : andi(d, s, 255)); };
        a_.ins(andi(at, 11, -4));
        a_.ins(slli(shift, 11, 3));
        a_.mov_imm(mask, size ? 0xFFFF : 0xFF);
        a_.ins(rr(Rr::Sll, mask, mask, shift, true));
        if (compare) cut(A0, A0);
        usize loop = a_.pos();
        a_.ins(amo(Amo::Lr, 2, word, ZR, at));
        a_.ins(rr(Rr::Srl, old, word, shift, true));
        cut(old, old);
        usize differs = compare ? a_.hold() : 0;
        make(old, next);
        a_.ins(rr(Rr::Sll, next, next, shift, true));
        a_.ins(rr(Rr::Xor, next, next, word));
        a_.ins(rr(Rr::And, next, next, mask));
        a_.ins(rr(Rr::Xor, next, next, word));
        a_.ins(amo(Amo::Sc, 2, next, next, at, false));
        a_.back(loop, BNE, next, ZR);
        if (compare) a_.bind(differs, BNE, old, A0);
        a_.ins(mv(A0, old));
    }
    void atomic_op(AsmOp k, u32 size) {
        Amo op = k == AsmOp::AtomicXchg ? Amo::Swap : k == AsmOp::AtomicXadd ? Amo::Add : k == AsmOp::AtomicAnd ? Amo::And
               : k == AsmOp::AtomicOr ? Amo::Or : Amo::Xor;
        if (size >= 2 && k != AsmOp::AtomicNand) {
            a_.ins(amo(op, size, A0, 12, 11));
            if (size == 2) a_.ins(zext_w(A0, A0));
            return;
        }
        retry_loop(size, false, [&](u32 old, u32 d) {
            switch (k) {
                case AsmOp::AtomicXchg: a_.ins(mv(d, 12)); break;
                case AsmOp::AtomicXadd: a_.ins(rr(Rr::Add, d, old, 12)); break;
                case AsmOp::AtomicOr: a_.ins(rr(Rr::Or, d, old, 12)); break;
                case AsmOp::AtomicXor: a_.ins(rr(Rr::Xor, d, old, 12)); break;
                default:
                    a_.ins(rr(Rr::And, d, old, 12));
                    if (k == AsmOp::AtomicNand) a_.ins(xori(d, d, -1));
            }
        });
    }
    void asm_op(Inst* i) {
        AsmOp k = asm_kind(i);
        i64 arg = asm_arg(i);
        Vec<PMove> moves;
        Vec<Pair<u32, bool>> fp_regs;
        for (usize j = 0; j < i->ops.size() && j < 8; ++j) {
            i32 r = k == AsmOp::Syscall ? (j == 0 ? i32(A7) : i32(A0 + j - 1)) : i32(A0 + j);
            if (is_fp(i->ops[j]->ty)) fp_regs.push_back({u32(r), i->ops[j]->ty != Ty::F32}), r += V;
            moves.push_back({r, loc_of(i->ops[j]), i->ops[j]});
        }
        parallel(moves);
        for (auto [r, dbl] : fp_regs) a_.ins(fmv_to_gpr(dbl, r, r));
        vstate_ = 0;
        bool plain = (k == AsmOp::AtomicLoad || k == AsmOp::AtomicStore) && (arg & asm_plain_access);
        if (plain) arg &= ~i64{asm_plain_access};
        u32 size = arg == 1 ? 0 : arg == 2 ? 1 : arg == 4 ? 2 : 3;
        switch (k) {
            case AsmOp::Syscall: a_.ins(ecall()); break;
            case AsmOp::Pause: a_.ins(pause_hint()); break;
            case AsmOp::Trap: a_.ins(ebreak()); break;
            case AsmOp::Isb: a_.ins(fence_i()); break;
            case AsmOp::Nop: a_.ins(nop()); break;
            case AsmOp::Blob:
                for (char c : mod_.strings[usize(arg)]) a_.code.push_back(u8(c));
                break;
            case AsmOp::Mfence:
            case AsmOp::Barrier: a_.ins(fence(FenceRw, FenceRw)); break;
            case AsmOp::FenceIo: a_.ins(fence(FenceIorw, FenceIorw)); break;
            case AsmOp::FrameAddr: a_.ins(mv(A0, FP)); break;
            case AsmOp::ThreadPtr: a_.ins(mv(A0, TP)); break;
            case AsmOp::ReturnAddr:
                mem_access({3, false, false}, A0, align_ > 16 ? FP : SP, (align_ > 16 ? 0 : i64(lower_ + upper_)) - 8);
                break;
            case AsmOp::AtomicLoad:
                if (!plain) a_.ins(fence(FenceRw, FenceRw));
                a_.ins(Rv64::load(size, size < 3, A0, 11, 0));
                if (!plain) a_.ins(fence(FenceR, FenceRw));
                break;
            case AsmOp::AtomicStore:
                if (!plain) a_.ins(fence(FenceRw, FenceW));
                a_.ins(Rv64::store(size, 12, 11, 0));
                break;
            case AsmOp::AtomicCas: retry_loop(size, true, [&](u32, u32 d) { a_.ins(mv(d, 12)); }); break;
            case AsmOp::AtomicXchg:
            case AsmOp::AtomicXadd:
            case AsmOp::AtomicAnd:
            case AsmOp::AtomicOr:
            case AsmOp::AtomicXor:
            case AsmOp::AtomicNand: atomic_op(k, size); break;
            case AsmOp::Fenv: {
                if ((arg & 7) > 3) fatal("riscv64: unsupported fenv operation %d in %s", int(arg & 7), codegen_fn);
                u32 csr = arg & 2 ? csr_frm : csr_fflags;
                if (arg & 1) a_.ins(Rv64::load(2, false, T0, 11, 0)), a_.ins(csrw(csr, T0));
                else a_.ins(csrr(T0, csr)), a_.ins(Rv64::store(2, T0, 11, 0));
                a_.ins(mv(A0, ZR));
                break;
            }
            default: fatal("riscv64: unsupported asm operation %d in %s", int(k), codegen_fn);
        }
        if (i->ty == Ty::None || !live(i)) return;
        if (is_fp(i->ty)) a_.ins(fmv_from_gpr(i->ty != Ty::F32, A0, A0));
        else if (i->ty == Ty::I32) a_.ins(sext_w(A0, A0));
        move(loc_[i->id], arg_reg(is_fp(i->ty), 0), i);
    }

    void fp_choose(u32 d, Test t, u32 x, u32 y) {
        if (d == y) std::swap(x, y), t = t.inverted();
        if (d != x) a_.ins(fmv(d, x));
        if (x == y) return;
        usize at = a_.hold();
        a_.ins(fmv(d, y));
        a_.bind(at, t.c, t.a, t.b);
    }
    void select(Inst* i) {
        Inst* c = i->ops[0];
        Inst* x = i->ops[1];
        Inst* y = i->ops[2];
        if (is_fp(i->ty)) {
            Test t = test(c);
            u32 d = D(i, FS0), fx = F(x, FS1), fy = F(y, FS2);
            fp_choose(d, t, fx, fy);
            return done(i, d);
        }
        u32 d = D(i, S0);
        auto next = [](const Inst* a, const Inst* b) { return const_of(a) != INT64_MIN && const_of(a) - 1 == const_of(b); };
        if (x->op == Op::Const && y->op == Op::Const && (next(x, y) || next(y, x))) {
            bool up = next(x, y);
            i64 low = const_of(up ? y : x);
            if (fits12(low)) {
                set_bool(c, d, !up);
                if (low) a_.ins(narrow(i->ty) ? addiw(d, d, i32(low)) : addi(d, d, i32(low)));
                return done(i, d);
            }
        }
        Truth t = skip_[c->id] == Fold::Fused ? truth(c, S0) : Truth{R(c, S0), false};
        if (t.inverted) std::swap(x, y);
        u32 rx = R(x, S1), ry = R(y, S2);
        if (ry == ZR) a_.ins(rr(Rr::CzeroEqz, d, rx, t.r));
        else if (rx == ZR) a_.ins(rr(Rr::CzeroNez, d, ry, t.r));
        else {
            a_.ins(rr(Rr::CzeroEqz, S3, rx, t.r));
            a_.ins(rr(Rr::CzeroNez, d, ry, t.r));
            a_.ins(rr(Rr::Or, d, d, S3));
        }
        done(i, d);
    }

    bool binary_imm(Inst* i, Inst* x, i64 v, u32 d) {
        bool w = narrow(i->ty);
        u32 bits = w ? 32 : 64, s = u32(v) & (bits - 1);
        switch (i->op) {
            case Op::Sub:
                if (v == INT64_MIN) return false;
                v = -v;
                [[fallthrough]];
            case Op::Add:
                if (!fits12(v)) return false;
                a_.ins(w ? addiw(d, R(x, S0), i32(v)) : addi(d, R(x, S0), i32(v)));
                return true;
            case Op::And: {
                if (fits12(v)) return a_.ins(andi(d, R(x, S0), i32(v))), true;
                if (one_clear_bit(v)) return a_.ins(bclri(d, R(x, S0), u32(std::countr_one(u64(v))))), true;
                if (!low_mask(v, bits)) return false;
                u32 n = u32(std::countr_one(u64(v))), r = R(x, S0);
                if (n == 16) return a_.ins(zext_h(d, r)), true;
                if (n == 32) return a_.ins(zext_w(d, r)), true;
                a_.ins(slli(d, r, bits - n, w));
                a_.ins(srli(d, d, bits - n, w));
                return true;
            }
            case Op::Or:
            case Op::Xor: {
                bool one = !fits12(v);
                if (one && !std::has_single_bit(u64(v))) return false;
                u32 r = R(x, S0), k = u32(std::countr_zero(u64(v)));
                if (i->op == Op::Or) a_.ins(one ? bseti(d, r, k) : ori(d, r, i32(v)));
                else a_.ins(one ? binvi(d, r, k) : xori(d, r, i32(v)));
                return true;
            }
            case Op::Shl:
                if (skip_[x->id] == Fold::Operand) return a_.ins(slli_uw(d, R(x->ops[0], S0), s)), true;
                a_.ins(slli(d, R(x, S0), s, w));
                return true;
            case Op::Shr: a_.ins(srli(d, R(x, S0), s, w)); return true;
            case Op::Sar: a_.ins(srai(d, R(x, S0), s, w)); return true;
            case Op::Rotl: a_.ins(rori(d, R(x, S0), (bits - s) & (bits - 1), w)); return true;
            default: return false;
        }
    }
    void int_binary(Inst* i) {
        bool w = narrow(i->ty);
        Inst* x = i->ops[0];
        Inst* y = i->ops[1];
        if (is_commutative(i->op)
            && (skip_[x->id] == Fold::Operand
                || (x->op == Op::Const && y->op != Op::Const && skip_[y->id] != Fold::Operand)))
            std::swap(x, y);
        u32 d = D(i, S0);
        if (y->op == Op::Const && binary_imm(i, x, const_of(y), d)) return done(i, d);
        if (skip_[y->id] == Fold::Operand) {
            u32 rx = R(x, S0);
            if (y->op == Op::Not) {
                Rr op = i->op == Op::And ? Rr::Andn : i->op == Op::Or ? Rr::Orn : Rr::Xnor;
                a_.ins(rr(op, d, rx, R(y->ops[0], S1)));
            } else if (y->op == Op::ZExt) {
                a_.ins(add_uw(d, R(y->ops[0], S1), rx));
            } else {
                static constexpr Rr ops[] = {Rr::Sh1add, Rr::Sh2add, Rr::Sh3add};
                Inst* z = y->ops[0];
                bool uw = skip_[z->id] == Fold::Operand;
                a_.ins(rr(ops[y->ops[1]->imm - 1], d, R(uw ? z->ops[0] : z, S1), rx, uw));
            }
            return done(i, d);
        }
        u32 rx = R(x, S0), ry = R(y, S1);
        Rr op = Rr::Add;
        switch (i->op) {
            case Op::Add: break;
            case Op::Sub: op = Rr::Sub; break;
            case Op::Mul: op = Rr::Mul; break;
            case Op::SDiv: op = Rr::Div; break;
            case Op::UDiv: op = Rr::Divu; break;
            case Op::SRem: op = Rr::Rem; break;
            case Op::URem: op = Rr::Remu; break;
            case Op::And: op = Rr::And, w = false; break;
            case Op::Or: op = Rr::Or, w = false; break;
            case Op::Xor: op = Rr::Xor, w = false; break;
            case Op::Shl: op = Rr::Sll; break;
            case Op::Shr: op = Rr::Srl; break;
            case Op::Sar: op = Rr::Sra; break;
            case Op::Rotl: op = Rr::Rol; break;
            case Op::MulHS: op = Rr::Mulh, w = false; break;
            case Op::MulHU: op = Rr::Mulhu, w = false; break;
            default: fatal("internal: riscv64: int_binary");
        }
        a_.ins(rr(op, d, rx, ry, w));
        done(i, d);
    }

    void inst(Inst* i) {
        if (dbg_) [[unlikely]] note_line(i), cfi_body();
        if (is_vec_ty(i->ty) && i->op != Op::Load && i->op != Op::Phi) {
            if (live(i)) vector(i);
            return;
        }
        if (i->op == Op::VToInt) {
            if (live(i)) vec_to_int(i);
            return;
        }
        if (is_compare(i->op)) {
            if (!live(i)) return;
            u32 d = D(i, S0);
            in_making_ = true;
            set_bool(i, d, false);
            in_making_ = false;
            return done(i, d);
        }
        switch (i->op) {
            case Op::Arg:
            case Op::Phi:
            case Op::CallHi: return;
            case Op::Alloca:
            case Op::Const:
            case Op::FConst:
            case Op::GlobalAddr:
            case Op::StrAddr: return value(i);
            case Op::Add:  case Op::Sub:  case Op::Mul:   case Op::SDiv:
            case Op::UDiv: case Op::SRem: case Op::URem:  case Op::And:
            case Op::Or:   case Op::Xor:  case Op::Shl:   case Op::Shr:
            case Op::Sar:  case Op::Rotl: case Op::MulHS: case Op::MulHU:
                if (live(i)) int_binary(i);
                return;
            case Op::Load:
                if (live(i)) load(i);
                return;
            case Op::Store: return store(i);
            case Op::Call: return call(i);
            case Op::Syscall:
                save_before_call(i);
                asm_op(i);
                return restore_after_call(i);
            case Op::MemCopy:
                if (calls(i)) save_before_call(i);
                mem_copy(i);
                if (calls(i)) restore_after_call(i);
                return;
            case Op::Select:
                if (live(i)) select(i);
                return;
            case Op::Br:
                if (!pre_loads_.empty()) load_promoted(pre_loads_[i->block->id]);
                edge_moves(i->block, i->block->succs[0], true);
                if (wrap_ && framed_ && restore_at_[i->block->id]) epilogue(false);
                return jump(i->block, i->block->succs[0]);
            case Op::CondBr: return cond_branch(i);
            case Op::Switch: return jump_table(i);
            case Op::Ret: {
                if (i == tail_ret_) return;
                Vec<PMove> moves;
                for (usize k = 0; k < i->ops.size(); ++k)
                    moves.push_back({result_reg(i->ops[0], k ? i->ops[1] : nullptr), loc_of(i->ops[k]), i->ops[k]});
                parallel(moves);
                return epilogue();
            }
            case Op::Unreachable: return a_.ins(ebreak());
            case Op::VMem:
                if (is_prefetch(i)) return a_.ins(prefetch(i->imm & 4, R(i->ops[0], S0)));
                break;
            default:
                if (live(i)) unary(i);
                return;
        }
        fatal("internal: riscv64: cannot generate code for '{}' (in {})", op_name(i->op), codegen_fn);
    }
    // Never allocated to a vector value, which lives in registers a call clobbers. See allowed_regs for v0.
    static constexpr u32 VT0 = 8, VT1 = 9, VT2 = 18;
    void set_lane(Ty t) {
        u32 sew = t == Ty::I64 || t == Ty::F64 ? E64 : t == Ty::I32 || t == Ty::F32 ? E32 : t == Ty::I16 ? E16 : E8;
        set_v(16u >> sew, vtype(sew, M1));
    }
    void lanes_of_mask(u32 d) {
        a_.ins(vmv_v_i0(d));
        a_.ins(vmerge_vim(d, d, -1));
    }
    bool int_lanes(Inst* i, u32 d) {
        Inst *x = i->ops[0], *y = i->ops[1];
        int bits = i->mem == Ty::None ? 8 : int(ty_size(i->mem)) * 8;
        Vi op;
        switch (i->op) {
            case Op::Add: op = Vi::Add; break;
            case Op::Sub: op = Vi::Sub; break;
            case Op::And: op = Vi::And; break;
            case Op::Or: op = Vi::Or; break;
            case Op::Xor: op = Vi::Xor; break;
            case Op::Eq: op = Vi::Seq; break;
            case Op::Sgt: op = Vi::Slt; break;
            case Op::Shl: op = Vi::Sll; break;
            case Op::Shr: op = Vi::Srl; break;
            case Op::Sar: op = Vi::Sra; break;
            default: return false;
        }
        u32 a = F(x, FS0);
        if (op == Vi::Sll || op == Vi::Srl || op == Vi::Sra) {
            // The count is a scalar, and one past the lane's width leaves no bit: RVV would take it modulo the width.
            if (y->op == Op::Const) {
                i64 n = y->imm & (y->ty == Ty::I64 ? 63 : 31);
                set_lane(i->mem);
                if (n >= bits && op != Vi::Sra) return a_.ins(vmv_v_i0(d)), true;
                n = min<i64>(n, bits - 1);
                if (n < 32) return a_.ins(vi_vi(op, d, a, i32(n))), true;
                a_.mov_imm(S0, n);
                return a_.ins(vi_vx(op, d, a, S0)), true;
            }
            u32 n = R(y, S0);
            if (bits < 32) {
                a_.ins(sltiu(S1, n, bits));
                a_.ins(rr(Rr::Sub, S1, ZR, S1));
                if (op == Vi::Sra) a_.ins(xori(S1, S1, -1)), a_.ins(rr(Rr::Or, S0, n, S1)), n = S0;
            }
            set_lane(i->mem);
            a_.ins(vi_vx(op, d, a, n));
            if (bits < 32 && op != Vi::Sra) a_.ins(vi_vx(Vi::And, d, d, S1));
            return true;
        }
        u32 b = F(y, FS1);
        set_lane(i->mem);
        if (op == Vi::Seq) a_.ins(vi_vv(op, 0, a, b)), lanes_of_mask(d);
        else if (op == Vi::Slt) a_.ins(vi_vv(op, 0, b, a)), lanes_of_mask(d);
        else a_.ins(vi_vv(op, d, a, b));
        return true;
    }
    // A VOp is named by its x86 encoding (ir/x86_vops.h). These are the ones the vectorizers make for 128 bits.
    void vop(Inst* i, u32 d) {
        i64 enc = i->imm;
        int map = int(enc >> vop_map_shift & 3), pre = int(enc >> vop_prefix_shift & 3), imm = int(enc >> vop_imm_shift & 255);
        int code = int(enc & 0xFF) | map << 8;
        bool w = enc & vop_w;
        u32 a = F(i->ops[0], FS0), b = i->ops.size() > 1 ? F(i->ops[1], FS1) : 0;
        auto vv = [&](Ty t, Vi op, u32 x, u32 y) { set_lane(t), a_.ins(vi_vv(op, d, x, y)); };
        auto mm = [&](Ty t, Vm op) { set_lane(t), a_.ins(vm_vv(op, d, a, b)); };
        auto mask = [&](Ty t, Vi op, u32 x, u32 y) { set_lane(t), a_.ins(vi_vv(op, 0, x, y)), lanes_of_mask(d); };
        const Ty dq = w ? Ty::I64 : Ty::I32;
        if (code >= 0x120 && code <= 0x135 && pre == 0 && (code & 0xF) <= 5) {
            // Sign and zero extension: b->w, b->d, b->q, w->d, w->q, d->q.
            static constexpr u8 to[] = {E16, E32, E64, E32, E64, E64}, by[] = {1, 2, 3, 1, 2, 1};
            int form = code & 0xF;
            set_lane(to[form] == E16 ? Ty::I16 : to[form] == E32 ? Ty::I32 : Ty::I64);
            a_.ins(vm_vv(Vm::Ext, VT0, a, u32(8 - 2 * by[form]) + (code < 0x130)));
            return vec_move(d, VT0);
        }
        switch (pre << 12 | code) {
            case 0xD4: return vv(Ty::I64, Vi::Add, a, b);
            case 0xFB: return vv(Ty::I64, Vi::Sub, a, b);
            case 0x74: return mask(Ty::I8, Vi::Seq, a, b);
            case 0x75: return mask(Ty::I16, Vi::Seq, a, b);
            case 0x76: return mask(Ty::I32, Vi::Seq, a, b);
            case 0x129: return mask(Ty::I64, Vi::Seq, a, b);
            case 0x64: return mask(Ty::I8, Vi::Slt, b, a);
            case 0x65: return mask(Ty::I16, Vi::Slt, b, a);
            case 0x66: return mask(Ty::I32, Vi::Slt, b, a);
            case 0x137: return mask(Ty::I64, Vi::Slt, b, a);
            case 0xD8: return vv(Ty::I8, Vi::Ssubu, a, b);
            case 0xD9: return vv(Ty::I16, Vi::Ssubu, a, b);
            case 0xDC: return vv(Ty::I8, Vi::Saddu, a, b);
            case 0xDD: return vv(Ty::I16, Vi::Saddu, a, b);
            case 0xE8: return vv(Ty::I8, Vi::Ssub, a, b);
            case 0xE9: return vv(Ty::I16, Vi::Ssub, a, b);
            case 0xEC: return vv(Ty::I8, Vi::Sadd, a, b);
            case 0xED: return vv(Ty::I16, Vi::Sadd, a, b);
            case 0xDA: return vv(Ty::I8, Vi::Minu, a, b);
            case 0xDE: return vv(Ty::I8, Vi::Maxu, a, b);
            case 0xEA: return vv(Ty::I16, Vi::Min, a, b);
            case 0xEE: return vv(Ty::I16, Vi::Max, a, b);
            case 0x138: return vv(Ty::I8, Vi::Min, a, b);
            case 0x13C: return vv(Ty::I8, Vi::Max, a, b);
            case 0x13A: return vv(Ty::I16, Vi::Minu, a, b);
            case 0x13E: return vv(Ty::I16, Vi::Maxu, a, b);
            case 0x139: return vv(dq, Vi::Min, a, b);
            case 0x13D: return vv(dq, Vi::Max, a, b);
            case 0x13B: return vv(dq, Vi::Minu, a, b);
            case 0x13F: return vv(dq, Vi::Maxu, a, b);
            case 0xEF: return vv(Ty::I8, Vi::Xor, a, b);
            case 0x54: case 0x3054: return vv(Ty::I8, Vi::And, a, b);
            case 0x56: case 0x3056: return vv(Ty::I8, Vi::Or, a, b);
            case 0x57: case 0x3057: return vv(Ty::I8, Vi::Xor, a, b);
            case 0x55: case 0x3055: case 0xDF:
                set_lane(Ty::I8);
                a_.ins(vi_vi(Vi::Xor, VT0, a, -1));
                return a_.ins(vi_vv(Vi::And, d, VT0, b));
            case 0xD5: return mm(Ty::I16, Vm::Mul);
            case 0xE4: return mm(Ty::I16, Vm::Mulhu);
            case 0xE5: return mm(Ty::I16, Vm::Mulh);
            case 0x140: return mm(dq, Vm::Mul);
            case 0xF4: case 0x128:
                // The low halves of 64-bit lanes, extended and multiplied.
                set_lane(Ty::I64);
                a_.mov_imm(S0, 32);
                for (auto [t, s] : {Pair<u32, u32>{VT0, a}, {VT1, b}}) {
                    a_.ins(vi_vx(Vi::Sll, t, s, S0));
                    a_.ins(vi_vx(code == 0xF4 ? Vi::Srl : Vi::Sra, t, t, S0));
                }
                return a_.ins(vm_vv(Vm::Mul, d, VT0, VT1));
            case 0xE0: case 0xE3:
                // (a + b + 1) >> 1 without the carry: (a | b) - ((a ^ b) >> 1).
                set_lane(code == 0xE0 ? Ty::I8 : Ty::I16);
                a_.ins(vi_vv(Vi::Or, VT0, a, b));
                a_.ins(vi_vv(Vi::Xor, VT1, a, b));
                a_.ins(vi_vi(Vi::Srl, VT1, VT1, 1));
                return a_.ins(vi_vv(Vi::Sub, d, VT0, VT1));
            case 0x11C: case 0x11D: case 0x11E:
                set_lane(code == 0x11C ? Ty::I8 : code == 0x11D ? Ty::I16 : Ty::I32);
                a_.ins(vi_vi(Vi::Rsub, VT0, a, 0));
                return a_.ins(vi_vv(Vi::Max, d, a, VT0));
            case 0x147: return vv(dq, Vi::Sll, a, b);
            case 0x145: return vv(dq, Vi::Srl, a, b);
            case 0x146: return vv(dq, Vi::Sra, a, b);
            case 0x62: case 0x6A: {
                // Lanes of a and b in turn: b << 32 + a in 64 bits, as a + b + b * (2^32 - 1).
                if (code == 0x6A) {
                    set_lane(Ty::I32);
                    a_.ins(vi_vi(Vi::SlideDown, VT0, a, 2)), a = VT0;
                    a_.ins(vi_vi(Vi::SlideDown, VT1, b, 2)), b = VT1;
                }
                set_v(2, vtype(E32, MF2));
                a_.mov_imm(S0, -1);
                a_.ins(vm_vv(Vm::Waddu, VT2, a, b));
                a_.ins(vm_vx(Vm::Wmaccu, VT2, b, S0));
                return vec_move(d, VT2);
            }
            case 0x73:
                if (!(enc & vop_ext_form) || (enc >> vop_ext_shift & 7) != 3) break;
                set_lane(Ty::I8);
                if (imm > 15) return a_.ins(vmv_v_i0(d));
                return a_.ins(vi_vi(Vi::SlideDown, d, a, imm));
            case 0x70:
                if (imm == 0x4E) {
                    set_lane(Ty::I64);
                    a_.ins(vi_vi(Vi::SlideDown, VT0, a, 1));
                    a_.ins(vi_vi(Vi::SlideUp, VT0, a, 1));
                    return vec_move(d, VT0);
                } else {
                    i64 lanes = 0;
                    for (int k = 0; k < 4; ++k) lanes |= i64(imm >> 2 * k & 3) << 16 * k;
                    a_.mov_imm(S0, lanes);
                    set_lane(Ty::I64);
                    a_.ins(vmv_s_x(VT1, S0));
                    set_lane(Ty::I32);
                    a_.ins(vi_vv(Vi::Gatherei16, VT0, a, VT1));
                    return vec_move(d, VT0);
                }
            case 0x2130: case 0x2131: case 0x2132: case 0x2133: case 0x2134: case 0x2135: {
                // The low part of each lane, packed: w->b, d->b, q->b, d->w, q->w, q->d. Each step halves the lanes.
                static constexpr u8 from[] = {1, 2, 3, 2, 3, 3}, to[] = {0, 0, 0, 1, 1, 2};
                static constexpr u32 parts[] = {MF2, MF4, MF8};
                u32 r = a;
                int wide = from[code & 0xF];
                for (int k = wide - 1; k >= to[code & 0xF]; --k) {
                    set_v(u32(16 >> wide), vtype(k == 0 ? E8 : k == 1 ? E16 : E32, parts[wide - k - 1]));
                    u32 t = r == VT0 ? VT1 : VT0;
                    a_.ins(vi_vi(Vi::Nsrl, t, r, 0));
                    r = t;
                }
                return vec_move(d, r);
            }
            case 0x305B: return set_lane(Ty::I32), a_.ins(vfcvt_f_x(d, a));
            case 0x205B:
                // Out of range gives the smallest integer, as in the scalar form. No float is INT_MAX.
                set_lane(Ty::I32);
                a_.ins(vfcvt_rtz_x_f(d, a));
                a_.mov_imm(S0, INT32_MAX);
                a_.ins(vi_vx(Vi::Seq, 0, d, S0));
                return a_.ins(vi_vi(Vi::Add, d, d, 1) & ~(1u << 25));
            case 0x24C: {
                u32 m = F(i->ops[2], FS2);
                set_lane(Ty::I8);
                a_.ins(vi_vx(Vi::Slt, 0, m, ZR));
                return a_.ins(vmerge_vvm(d, a, b));
            }
        }
        fatal("internal: riscv64: vector encoding {} in {}: no RVV form", enc, codegen_fn);
    }
    void vec_to_int(Inst* i) {
        u32 v = F(i->ops[0], FS0);
        auto kind = VToIntKind(i->imm & 255);
        if (kind == VToIntKind::LowF32 || kind == VToIntKind::LowF64) {
            u32 d = D(i, FS0);
            set_lane(kind == VToIntKind::LowF32 ? Ty::F32 : Ty::F64);
            a_.ins(vfmv_f_s(d, v));
            return done(i, d);
        }
        u32 d = D(i, S0);
        if (kind == VToIntKind::Low64 || kind == VToIntKind::Low32) {
            set_lane(kind == VToIntKind::Low64 ? Ty::I64 : Ty::I32);
            a_.ins(vmv_x_s(d, v));
        } else if (kind == VToIntKind::MoveMaskB) {
            set_lane(Ty::I8);
            a_.ins(vi_vx(Vi::Slt, 0, v, ZR));
            set_lane(Ty::I16);
            a_.ins(vmv_x_s(d, 0));
            a_.ins(zext_h(d, d));
        } else {
            fatal("internal: riscv64: vector to scalar form {} in {}", i->imm, codegen_fn);
        }
        done(i, d);
    }
    void vector(Inst* i) {
        static constexpr Vf ops[] = {Vf::Add, Vf::Sub, Vf::Mul, Vf::Div};
        bool f32 = i->ty == Ty::V128 && i->mem == Ty::F32, lanes = f32 || i->ty == Ty::V2F64;
        u32 d = D(i, FS0);
        Inst* x = i->ops.empty() ? nullptr : i->ops[0];
        auto set_lanes = [&] { set_v(f32 ? 4 : 2, vtype(f32 ? E32 : E64, M1)); };
        if (i->op == Op::Splat && x->is_const(0)) {
            set_v(16, vtype(E8, M1));
            a_.ins(vmv_v_i0(d));
        } else if (i->op == Op::VConst && ty_size(i->ty) == 16) {
            mov_addr(out_, S1, i32(i->imm), false, false);
            vec_access(false, d, S1, 0);
        } else if (i->op == Op::Splat && lanes && i->imm == 0 && x->ty == (f32 ? Ty::F32 : Ty::F64)) {
            u32 s = F(x, FS1);
            set_lanes();
            a_.ins(vfmv_v_f(d, s));
        } else if (i->op == Op::Copy || i->op == Op::Bitcast) {
            vec_move(d, F(x, FS0));
        } else if (i->op == Op::Splat && x->ty != Ty::F32 && x->ty != Ty::F64) {
            u32 r = R(x, S0);
            set_lane(i->mem);
            if (i->imm == splat_low_zero) {
                a_.ins(vmv_v_i0(VT1));
                a_.ins(vm_vx(Vm::Slide1Up, VT0, VT1, r));
                vec_move(d, VT0);
            } else {
                a_.ins(vmv_v_x(d, r));
            }
        } else if (i->op == Op::VOp) {
            vop(i, d);
        } else if (i->op == Op::VSad) {
            u32 a = F(x, FS0), b = F(i->ops[1], FS1);
            set_lane(Ty::I8);
            a_.ins(vi_vv(Vi::Maxu, VT0, a, b));
            a_.ins(vi_vv(Vi::Minu, VT1, a, b));
            a_.ins(vi_vv(Vi::Sub, d, VT0, VT1));
            // Pairs of lanes added into lanes of twice the width, up to 64 bits.
            for (Ty t : {Ty::I16, Ty::I32, Ty::I64}) {
                int half = int(ty_size(t)) * 4;
                set_lane(t);
                a_.mov_imm(S0, half);
                a_.ins(vi_vx(Vi::Srl, VT0, d, S0));
                a_.ins(vi_vx(Vi::Sll, d, d, S0));
                a_.ins(vi_vx(Vi::Srl, d, d, S0));
                a_.ins(vi_vv(Vi::Add, d, d, VT0));
            }
        } else if (lanes && (i->op == Op::FMin || i->op == Op::FMax)) {
            // The second operand unless the first is less (greater), as the scalar form.
            u32 a = F(x, FS0), b = F(i->ops[1], FS1);
            set_lanes();
            a_.ins(i->op == Op::FMin ? vmflt(0, a, b) : vmflt(0, b, a));
            a_.ins(vmerge_vvm(d, b, a));
        } else if (i->ty == Ty::V128 && i->ops.size() == 2 && int_lanes(i, d)) {
        } else if (lanes && i->op >= Op::FAdd && i->op <= Op::FDiv) {
            u32 a = F(x, FS0), b = F(i->ops[1], FS1);
            set_lanes();
            a_.ins(vf_vv(ops[int(i->op) - int(Op::FAdd)], d, a, b));
        } else if (lanes && i->op == Op::FSqrt) {
            u32 a = F(x, FS0);
            set_lanes();
            a_.ins(vfsqrt(d, a));
        } else {
            fatal("internal: riscv64: vector operation '{}' in {}: no RVV form (ir/passes.h target_vector_op)",
                  op_name(i->op), codegen_fn);
        }
        done(i, d);
    }
    void value(Inst* i) {
        if (skip_[i->id] != Fold::None || !live(i)) return;
        if (i->op == Op::FConst) {
            u32 d = D(i, FS0);
            fconst(d, i);
            return done(i, d);
        }
        u32 d = D(i, S0);
        remat(i, d);
        done(i, d);
    }
    static bool known_positive(const Inst* x) {
        if (is_compare(x->op)) return true;
        switch (x->op) {
            case Op::ZExt8:
            case Op::ZExt16:
            case Op::Popcnt: return true;
            case Op::Load: return !x->mem_signed && (x->mem == Ty::I8 || x->mem == Ty::I16);
            case Op::And: return x->ops[1]->op == Op::Const && i32(x->ops[1]->imm) >= 0;
            case Op::Shr: return x->ops[1]->op == Op::Const && (x->ops[1]->imm & 31) != 0;
            default: return false;
        }
    }
    void unary(Inst* i) {
        Inst* x = i->ops.empty() ? nullptr : i->ops[0];
        bool w = narrow(i->ty);
        auto one = [&](u32 word) { a_.ins(word); };
        switch (i->op) {
            case Op::Bswap:
            case Op::Clz:
            case Op::Ctz:
            case Op::Popcnt:
            case Op::Neg:
            case Op::Not:
            case Op::SExt:
            case Op::ZExt:
            case Op::Trunc:
            case Op::SExt8:
            case Op::SExt16:
            case Op::ZExt8:
            case Op::ZExt16: {
                u32 d = D(i, S0), r = R(x, S0);
                switch (i->op) {
                    case Op::Bswap:
                        one(rev8(d, r));
                        if (w) one(srai(d, d, 32));
                        break;
                    case Op::Clz: one(bits(Bits::Clz, d, r, w)); break;
                    case Op::Ctz: one(bits(Bits::Ctz, d, r, w)); break;
                    case Op::Popcnt: one(bits(Bits::Cpop, d, r, narrow(x->ty))); break;
                    case Op::Neg: one(rr(Rr::Sub, d, ZR, r, w)); break;
                    case Op::Not: one(xori(d, r, -1)); break;
                    case Op::ZExt:
                        if (!known_positive(x)) one(zext_w(d, r));
                        else if (d != r) one(mv(d, r));
                        break;
                    case Op::SExt:
                        if (d != r) one(mv(d, r));
                        break;
                    case Op::Trunc: one(sext_w(d, r)); break;
                    case Op::SExt8: one(bits(Bits::SextB, d, r)); break;
                    case Op::SExt16: one(bits(Bits::SextH, d, r)); break;
                    case Op::ZExt8: one(andi(d, r, 255)); break;
                    default: one(zext_h(d, r)); break;
                }
                return done(i, d);
            }
            case Op::FAdd:
            case Op::FSub:
            case Op::FMul:
            case Op::FDiv: {
                u32 d = D(i, FS0), a = F(x, FS0), b = F(i->ops[1], FS1);
                Fp op = i->op == Op::FAdd ? Fp::Add : i->op == Op::FSub ? Fp::Sub : i->op == Op::FMul ? Fp::Mul : Fp::Div;
                one(fp_rr(op, dbl_of(i->ty), d, a, b));
                return done(i, d);
            }
            case Op::FMin:
            case Op::FMax: {
                u32 d = D(i, FS0), a = F(x, FS1), b = F(i->ops[1], FS2);
                bool lo = i->op == Op::FMin;
                one(fcmp(Fcmp::Ltq, dbl_of(i->ty), S0, lo ? a : b, lo ? b : a));
                fp_choose(d, {BNE, S0, ZR}, a, b);
                return done(i, d);
            }
            case Op::FFma: {
                u32 a = F(x, FS0), b = F(i->ops[1], FS1), c = F(i->ops[2], FS2), d = D(i, FS0);
                one(fmadd(dbl_of(i->ty), d, a, b, c));
                return done(i, d);
            }
            case Op::FNeg:
            case Op::FAbs:
            case Op::FSqrt:
            case Op::FRound: {
                u32 d = D(i, FS0), r = F(x, FS0), dbl = dbl_of(i->ty);
                static constexpr u32 modes[] = {RNE, RDN, RUP, RTZ};
                if (i->op == Op::FNeg) one(fsgn(Sgn::Jn, dbl, d, r, r));
                else if (i->op == Op::FAbs) one(fsgn(Sgn::Jx, dbl, d, r, r));
                else if (i->op == Op::FSqrt) one(fsqrt(dbl, d, r));
                else one(fround((i->imm & 12) == 4, i->imm & 4 ? u32{DYN} : modes[i->imm & 3], dbl, d, r));
                return done(i, d);
            }
            case Op::FCopySign: {
                u32 d = D(i, FS0), a = F(x, FS0), b = F(i->ops[1], FS1);
                one(fsgn(Sgn::J, dbl_of(i->ty), d, a, b));
                return done(i, d);
            }
            case Op::SIToF:
            case Op::UIToF: {
                u32 d = D(i, FS0), r = R(x, S0);
                one(fcvt_from_int(!narrow(x->ty), i->op == Op::UIToF, dbl_of(i->ty), d, r));
                return done(i, d);
            }
            // Out of range gives the smallest integer, as in fp_to_int_insn; fcvt gives the nearest one.
            case Op::FToSI: {
                u32 r = F(x, FS0), d = D(i, S0), dbl = dbl_of(x->ty);
                one(fcvt_to_int(!w, dbl, S0, r));
                if (w) {
                    // Only fcvt.w raises FE_INVALID for a value that fits in 64 bits but not in 32.
                    one(addiw(S1, S0, 1));
                    usize at = a_.hold();
                    if (dbl) {
                        // INT_MAX is a double: keep it if r < 2^31.
                        one(fcvt_from_int(false, true, 1, FS1, S1));
                        one(fcmp(Fcmp::Ltq, 1, S0, r, FS1));
                        one(rr(Rr::Sub, S0, S1, S0, true));
                    } else {
                        one(mv(S0, S1));
                    }
                    a_.bind(at, BLT, S0, S1);
                    if (d != S0) one(mv(d, S0));
                } else {
                    one(addi(S1, S0, 1));
                    one(rr(Rr::Slt, S1, S1, S0));
                    one(rr(Rr::Add, d, S0, S1));
                }
                return done(i, d);
            }
            case Op::FExt:
            case Op::FTrunc:
            case Op::FRound32: {
                u32 d = D(i, FS0), r = F(x, FS0);
                if (i->op == Op::FRound32) one(fcvt_s_d(d, r)), one(fcvt_d_s(d, d));
                else if (i->op == Op::FExt && x->ty == Ty::F32) one(fcvt_d_s(d, r));
                else if (i->op == Op::FTrunc && x->ty == Ty::F64) one(fcvt_s_d(d, r));
                else if (d != r) one(fmv(d, r));
                return done(i, d);
            }
            case Op::Bitcast:
            case Op::Copy:
                if (is_fp(i->ty)) {
                    u32 d = D(i, FS0);
                    if (!is_fp(x->ty)) one(fmv_from_gpr(i->ty != Ty::F32, d, R(x, S0)));
                    else if (u32 r = F(x, FS0); d != r) one(fmv(d, r));
                    return done(i, d);
                } else {
                    u32 d = D(i, S0);
                    if (is_fp(x->ty)) one(fmv_to_gpr(x->ty != Ty::F32, d, F(x, FS0)));
                    else if (u32 r = R(x, S0); d != r) one(mv(d, r));
                    return done(i, d);
                }
            default: fatal("internal: riscv64: cannot generate code for '{}' (in {})", op_name(i->op), codegen_fn);
        }
    }
};

void emit_call(FuncCode& out, Function* g, bool far = false) {
    if (g) emit_jump_to(out, g, true, far);
    else out.a.ins(ebreak());
}

constexpr u32 kept_regs[] = {8, 9, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27};
// jmp_buf: s0-s11, ra, sp, fs0-fs11, then sigsetjmp's flag (208) and mask (216).
void emit_jmp_buf(Rv64Asm& a, bool store) {
    i32 at = 0;
    for (u32 r : kept_regs) a.ins(Mem{3, false, store}.word(r, A0, at)), at += 8;
    a.ins(Mem{3, false, store}.word(RA, A0, at)), at += 8;
    a.ins(Mem{3, false, store}.word(SP, A0, at)), at += 8;
    for (u32 r : kept_regs) a.ins(Mem{3, true, store}.word(r, A0, at)), at += 8;
}
void emit_setjmp_body(Rv64Asm& a) {
    emit_jmp_buf(a, true);
    a.ins(mv(A0, ZR));
    a.ins(ret());
}

void emit_block_copy(Rv64Asm& a, bool overlap) {
    usize back = 0;
    if (overlap) a.ins(rr(Rr::Sub, 13, A0, 11)), back = a.hold();
    a.ins(mv(13, A0));
    usize loop = a.pos();
    a.ins(vsetvli(14, 12, vtype(E8, M8)));
    a.ins(vle8(0, 11));
    a.ins(rr(Rr::Add, 11, 11, 14));
    a.ins(rr(Rr::Sub, 12, 12, 14));
    a.ins(vse8(0, 13));
    a.ins(rr(Rr::Add, 13, 13, 14));
    a.back(loop, BNE, 12, ZR);
    a.ins(ret());
    if (!overlap) return;
    a.bind(back, BLTU, 13, 12);
    a.ins(rr(Rr::Add, 11, 11, 12));
    a.ins(rr(Rr::Add, 13, A0, 12));
    loop = a.pos();
    a.ins(vsetvli(14, 12, vtype(E8, M8)));
    a.ins(rr(Rr::Sub, 11, 11, 14));
    a.ins(rr(Rr::Sub, 13, 13, 14));
    a.ins(vle8(0, 11));
    a.ins(rr(Rr::Sub, 12, 12, 14));
    a.ins(vse8(0, 13));
    a.back(loop, BNE, 12, ZR);
    a.ins(ret());
}
void emit_memset(Rv64Asm& a) {
    a.ins(mv(13, A0));
    a.ins(vsetvli(14, 12, vtype(E8, M8)));
    a.ins(vmv_v_x(0, 11));
    usize loop = a.pos();
    a.ins(vsetvli(14, 12, vtype(E8, M8)));
    a.ins(vse8(0, 13));
    a.ins(rr(Rr::Sub, 12, 12, 14));
    a.ins(rr(Rr::Add, 13, 13, 14));
    a.back(loop, BNE, 12, ZR);
    a.ins(ret());
}

// Without vectors: words, then the bytes that are left.
void emit_block_copy_scalar(Rv64Asm& a, bool overlap) {
    constexpr u32 dst = 13, src = 11, left = 12, tmp = 14, end = 15;
    auto copy = [&](bool down) {
        auto each = [&](u32 size) {
            i32 step = 1 << size;
            if (down) a.ins(addi(src, src, -step)), a.ins(addi(dst, dst, -step));
            a.ins(Rv64::load(size, size == 0, tmp, src, 0));
            a.ins(Rv64::store(size, tmp, dst, 0));
            if (!down) a.ins(addi(src, src, step)), a.ins(addi(dst, dst, step));
        };
        a.ins(andi(tmp, left, -8));
        a.ins(andi(left, left, 7));
        a.ins(rr(down ? Rr::Sub : Rr::Add, end, dst, tmp));
        usize no_words = a.hold(), loop = a.pos();
        each(3);
        a.back(loop, BNE, dst, end);
        a.bind(no_words, BEQ, tmp, ZR);
        usize no_bytes = a.hold();
        loop = a.pos();
        each(0);
        a.ins(addi(left, left, -1));
        a.back(loop, BNE, left, ZR);
        a.bind(no_bytes, BEQ, left, ZR);
        a.ins(ret());
    };
    usize back = 0;
    if (overlap) a.ins(rr(Rr::Sub, dst, A0, src)), back = a.hold();
    a.ins(mv(dst, A0));
    copy(false);
    if (!overlap) return;
    a.bind(back, BLTU, dst, left);
    a.ins(rr(Rr::Add, src, src, left));
    a.ins(rr(Rr::Add, dst, A0, left));
    copy(true);
}
void emit_memset_scalar(Rv64Asm& a) {
    constexpr u32 dst = 13, value = 11, left = 12, tmp = 14, end = 15;
    a.ins(andi(value, value, 255));
    for (u32 s : {8, 16, 32}) a.ins(slli(tmp, value, s)), a.ins(rr(Rr::Or, value, value, tmp));
    a.ins(mv(dst, A0));
    a.ins(andi(tmp, left, -8));
    a.ins(andi(left, left, 7));
    a.ins(rr(Rr::Add, end, dst, tmp));
    usize no_words = a.hold(), loop = a.pos();
    a.ins(Rv64::store(3, value, dst, 0));
    a.ins(addi(dst, dst, 8));
    a.back(loop, BNE, dst, end);
    a.bind(no_words, BEQ, tmp, ZR);
    usize no_bytes = a.hold();
    loop = a.pos();
    a.ins(Rv64::store(0, value, dst, 0));
    a.ins(addi(dst, dst, 1));
    a.ins(addi(left, left, -1));
    a.back(loop, BNE, left, ZR);
    a.bind(no_bytes, BEQ, left, ZR);
    a.ins(ret());
}

bool emit_handwritten(Function* f, const Module& m, FuncCode& out, bool no_rvv) {
    if (!f->is_runtime || f->user_body) return false;
    Rv64Asm& a = out.a;
    const String& n = f->name;
    if (n == "setjmp") {
        a.ins(Rv64::store(3, ZR, A0, 208));
        emit_setjmp_body(a);
        return true;
    }
    if (n == "sigsetjmp") {
        a.ins(sext_w(11, 11));
        a.ins(Rv64::store(3, 11, A0, 208));
        usize at = a.hold();
        a.ins(mv(T0, A0));
        a.ins(mv(A0, ZR));
        a.ins(mv(11, ZR));
        a.ins(addi(12, T0, 216));
        a.mov_imm(13, 8);
        a.mov_imm(A7, 135);
        a.ins(ecall());
        a.ins(mv(A0, T0));
        a.bind(at, BEQ, 11, ZR);
        emit_setjmp_body(a);
        return true;
    }
    if (n == "longjmp") {
        emit_jmp_buf(a, false);
        a.ins(sext_w(11, 11));
        a.ins(seqz(A0, 11));
        a.ins(rr(Rr::Add, A0, A0, 11));
        a.ins(ret());
        return true;
    }
    if (n == "__ftl_sig_tramp") {
        // The handler's address; the kernel sets ra to the vDSO's sigreturn, so there is no restorer.
        a.ins32(auipc(T0, 0));
        a.ins32(addi(A0, T0, 12));
        a.ins32(ret());
        a.ins(addi(SP, SP, -16));
        a.ins(Rv64::store(3, RA, SP, 8));
        emit_call(out, find_function(m, "__ftl_sig_dispatch"));
        a.ins(Rv64::load(3, false, RA, SP, 8));
        a.ins(addi(SP, SP, 16));
        a.ins(ret());
        return true;
    }
    if (f->params.size() == 3 && (n == "memcpy" || n == "memset" || n == "memmove")) {
        if (n == "memset") no_rvv ? emit_memset_scalar(a) : emit_memset(a);
        else no_rvv ? emit_block_copy_scalar(a, n == "memmove") : emit_block_copy(a, n == "memmove");
        return true;
    }
    if (n == "__ftl_vdso_call") {
        a.ins(jalr(ZR, 12));
        return true;
    }
    if (n == "__ftl_fnptr_raw") {
        a.ins(srli(T1, A0, 16));
        usize at = a.hold();
        a.ins(mv(T0, A0));
        for (u32 r = A0; r < A7; ++r) a.ins(mv(r, r + 1));
        a.ins(jalr(ZR, T0));
        a.bind(at, BEQ, T1, ZR);
        a.ins(mv(A0, ZR));
        a.ins(fmv_from_gpr(1, A0, ZR));
        a.ins(ret());
        return true;
    }
    if (n == "__ftl_clone" || n == "__ftl_spawn_clone") {
        a.ins(mv(T0, 15));
        a.ins(mv(T1, 13));
        a.ins(mv(13, 14));
        a.ins(mv(14, T1));
        a.mov_imm(A7, 220);
        a.ins(ecall());
        usize at = a.hold();
        a.ins(ret());
        a.bind(at, BEQ, A0, ZR);
        a.ins(mv(FP, ZR));
        a.ins(mv(A0, T0));
        emit_call(out, find_function(m, n == "__ftl_clone" ? "__ftl_thread_main" : "__ftl_spawn_child"));
        a.ins(ebreak());
        return true;
    }
    return false;
}

constexpr usize jal_reach = usize{1} << 20;

void emit_naked(const Function* f, const Module& m, i64 text, FuncCode& out) {
    for (char c : m.strings[usize(text)]) out.a.code.push_back(u8(c));
    if (!m.asm_fixes) return;
    auto it = m.asm_fixes->find(f);
    if (it == m.asm_fixes->end()) return;
    for (const AsmFix& x : it->second) {
        if (x.fn) {
            bool pair = (out.a.get(x.at) & 0x7F) == 0x17;
            out.calls.push_back({x.at, x.fn, pair, x.addend});
            continue;
        }
        RelocKind k = x.kind == 'h' ? RelocKind::RvHi20 : x.kind == 'l' ? RelocKind::RvLo12I : x.kind == 's' ? RelocKind::RvLo12S
                    : x.kind == 'H' ? RelocKind::RvTpHi20 : x.kind == 'L' ? RelocKind::RvTpLo12I : RelocKind::RvTpLo12S;
        out.data.push_back({x.at, x.global, x.addend, false, k});
    }
}

void generate(Function* f, const Module& m, FuncCode& out, const CodegenOptions& opts) {
    codegen_fn = f->name.c_str();
    if (emit_handwritten(f, m, out, opts.no_rvv)) return;
    if (f->naked_asm)
        for (const Inst* i : insts_of(*f))
            if (is_asm(i, AsmOp::NakedBlob)) return emit_naked(f, m, asm_arg(i), out);
    FuncGen(*f, m, out, opts, false).run();
    if (out.a.code.size() <= jal_reach / 2) return;
    // Its calls could not all reach a thunk after it: each one gets auipc and jalr.
    out = FuncCode{};
    FuncGen(*f, m, out, opts, true).run();
}

}

#if defined(__GNUC__) && !defined(__clang__) && !defined(__FTLC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsubobject-linkage"
#endif
struct ExecutableState {
    FuncCode entry;
    i32 tcb = -1;
};
#if defined(__GNUC__) && !defined(__clang__) && !defined(__FTLC__)
#pragma GCC diagnostic pop
#endif

Executable::Executable(const CodegenOptions& opts) : opts_(opts), s_(new ExecutableState) {}
Executable::~Executable() { delete s_; }

void Executable::begin(IR::Module& m) {
    m_ = &m;
    FuncCode& out = s_->entry;
    Rv64Asm& a = out.a;
    s_->tcb = add_tcb_global(m);
    mov_addr(out, TP, s_->tcb, false, false);
    a.ins(mv(FP, ZR));
    a.ins(mv(RA, ZR));
    a.ins(Rv64::load(3, false, A0, SP, 0));
    a.ins(addi(11, SP, 8));
    a.ins(rr(Rr::Sh3add, 12, A0, 11));
    a.ins(addi(12, 12, 8));
    for (usize g = 0; g < m.globals.size(); ++g)
        if (m.globals[g].name == "environ" || m.globals[g].name == "__ftl_envp") {
            mov_addr(out, T0, i32(g), false, false);
            a.ins(Rv64::store(3, 12, T0, 0));
        }
    emit_call(out, m.main, true);
    if (Function* exit_fn = find_function(m, "__ftl_exit")) emit_call(out, exit_fn, true);
    a.ins(ebreak());
}

FuncMemo* func_memo = nullptr;
void FuncMemo::init() {}
bool Executable::memo(IR::Function&, int) { return false; }

void Executable::take(IR::Function& f) {
    auto* code = new FuncCode;
    f.code = code;
    generate(&f, *m_, *code, opts_);
}

Executable::CodeFacts Executable::code_facts(const IR::Function& f) {
    return {u32(static_cast<const FuncCode*>(f.code)->a.code.size()), 0, 0};
}

void Executable::write(const char* path) {
    IR::Module& m = *m_;
    LinkImage link;
    link.tcb = s_->tcb;
    link.debug = opts_.debug, link.input = opts_.input, link.cxx = opts_.cxx;
    link.symbols = opts_.symbols;
    link.no_rvv = opts_.no_rvv;
    Vec<u8> text;
    Vec<CallFix> near;
    auto add = [&](const FuncCode& fc, IR::Function* f) {
        u32 base = u32(text.size());
        text.insert(text.end(), fc.a.code.begin(), fc.a.code.end());
        if (link.debug) [[unlikely]] {
            FuncDebug d = fc.dbg ? *fc.dbg : FuncDebug();
            d.func = f, d.start = d.entry = base, d.end = u32(text.size());
            if (!f) d.has_cfi = d.outermost = true;
            for (auto& l : d.lines) l.first += base;
            for (CfiRow& r : d.cfi) r.at += base;
            link.funcs.push_back(std::move(d));
        }
        for (const DataFix& d : fc.data) {
            i32 index = d.index < 0 && !d.is_string ? f->local_const_globals[usize(-1 - d.index)] : d.index;
            link.relocs.push_back({base + d.at, d.kind, d.is_string, index, d.addend});
        }
        for (const CallFix& c : fc.calls)
            if (c.far) link.relocs.push_back({base + c.at, RelocKind::RvCall, false, -1, c.addend, c.target});
            else near.push_back({base + c.at, c.target, false, c.addend});
    };
    auto pad = [&](usize al) {
        while (text.size() % al) text.push_back(text.size() % 2 ? 0 : 1);
    };
    // jal reaches 1 MiB. The functions are laid out in groups below that; a call that leaves its group too far goes
    // through a thunk behind the group.
    usize group = 0;
    auto end_group = [&] {
        pad(4);
        UnorderedMap<const IR::Function*, Vec<Pair<i64, u32>>> thunks;
        for (const CallFix& c : near) {
            i64 pos = c.target->text_pos, off = pos + c.addend - i64(c.at);
            if (pos < 0 && c.target->undefined) continue;
            if (pos < 0 || off < -i64(jal_reach)) {
                Vec<Pair<i64, u32>>& made = thunks[c.target];
                auto it = std::ranges::find(made, c.addend, &Pair<i64, u32>::first);
                if (it == made.end()) {
                    made.push_back({c.addend, u32(text.size())}), it = made.end() - 1;
                    link.relocs.push_back({u32(text.size()), RelocKind::RvCall, false, -1, c.addend, c.target});
                    for (u32 w : {auipc(S3, 0), jalr(ZR, S3)})
                        for (int k = 0; k < 4; ++k) text.push_back(u8(w >> 8 * k));
                }
                off = i64(it->second) - i64(c.at);
            }
            if (off >= i64(jal_reach)) fatal("internal: riscv64: a call thunk is out of reach");
            u32 w;
            std::memcpy(&w, &text[c.at], 4);
            w |= imm_j(off);
            std::memcpy(&text[c.at], &w, 4);
        }
        near.clear();
        group = text.size();
    };
    if (host_callable) {
        while (text.size() < usize(8 * first_fn)) for (u32 w = ebreak(), k = 0; k < 4; ++k) text.push_back(u8(w >> 8 * k));
        for (IR::Function* f : m.fn_entries) {
            link.relocs.push_back({u32(text.size()), RelocKind::RvCall, false, -1, 0, f});
            for (u32 w : {auipc(S3, 0), jalr(ZR, S3)})
                for (int k = 0; k < 4; ++k) text.push_back(u8(w >> 8 * k));
        }
        group = link.entry = u32(text.size());
    }
    add(s_->entry, nullptr);
    for (IR::Function* f : m.funcs) {
        Unique<FuncCode> fc(static_cast<FuncCode*>(f->code));
        f->code = nullptr;
        if (fc->a.code.empty()) continue;
        usize al = max<usize>(16, f->align);
        link.code_align = max(link.code_align, u32(al));
        if (text.size() - group + al + fc->a.code.size() + 8 * (near.size() + fc->calls.size()) > jal_reach - 4096) end_group();
        pad(al);
        f->text_pos = i64(text.size());
        add(*fc, f);
    }
    end_group();
    link.code = text.data(), link.code_size = text.size();
    write_executable(path, link, m);
}

}
