// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Inline assembly with operands for RISC-V. The assembled bytes run as one instruction that clobbers what a call does.
// With up to eight integer operands they come in a0-a7 and a result leaves in a0; otherwise a0 points at an array with
// a slot per operand, which code around the template loads and stores.
#include "front/parser_impl.h"

namespace Ftl {

Stmt* Parser::asm_blob_riscv(
    const String& tmpl, Vec<AsmOperand>& outs, Vec<AsmOperand>& ins, const Vec<String>& clobbers, const Vec<u32>& labels,
    SrcLoc loc
) {
    constexpr int a0 = 10;
    constexpr u32 ra = 1u << 1, never = 1u << 0 | 1u << 2 | 1u << 3 | 1u << 4;  // zero, sp, gp, tp
    constexpr u32 kept = 1u << 8 | 1u << 9 | 0x0FFC0000;  // s0-s11, fs0-fs11
    struct Op {
        AsmOperand* o;
        bool out, in;
        char kind = 0;  // r, f, m (an address), i
        int reg = -1;
        int match = -1;
        i64 imm = 0;
        usize slot = 0;
        bool bits = false;  // a floating-point value in an integer register
    };
    auto unsupported = [&](const String& why) { fatal(loc, "cannot assemble this inline assembly: {}", why); };
    Vec<Op> ops;
    bool impossible = false;
    u32 used_x = never, used_f = 0;
    auto use = [&](StringView name) {
        int n;
        char cls;
        if (rv_register(name, n, cls) && cls != 'v') (cls == 'x' ? used_x : used_f) |= 1u << n;
    };
    for (const String& c : clobbers) use(c);
    for (usize p = 0; p < tmpl.size();) {
        usize e = p;
        while (e < tmpl.size() && (std::isalnum(u8(tmpl[e])) || tmpl[e] == '_' || tmpl[e] == '.')) ++e;
        if (e > p && (p == 0 || (tmpl[p - 1] != '%' && tmpl[p - 1] != '['))) use(StringView(tmpl).substr(p, e - p));
        p = max(e, p + 1);
    }
    auto classify = [&](AsmOperand& o, bool out) {
        Op x{&o, out, !out || o.con.contains('+')};
        if (out && o.con.find_first_of("=+") == String::npos) fatal(loc, "output operand constraint lacks '='");
        String c;
        for (char ch : o.con) {
            if (ch == ',') break;
            if (ch != '=' && ch != '+' && ch != '&' && ch != '%' && ch != ' ') c += ch;
        }
        Type* ty = o.e->ty;
        bool fp = ty->is_float(), word = ty->is_integer() || ty->is_ptr() || ty->kind == TypeKind::Array;
        if (!c.empty() && c.size() <= 2 && c.find_first_not_of("0123456789") == String::npos) {
            usize n = 0;
            for (char d : c) n = n * 10 + usize(d - '0');
            if (n >= ops.size() || (ops[n].kind != 'r' && ops[n].kind != 'f')) unsupported("matching constraint \"" + o.con + "\"");
            x.kind = ops[n].kind, x.match = int(n), x.bits = x.kind == 'r' && fp;
            if (x.kind == 'f' ? !fp : !fp && !word) unsupported("matching constraint \"" + o.con + "\"");
            return x;
        }
        bool gpr = false, fpr = false, mem = false, imm = false;
        for (usize k = 0; k < c.size(); ++k) switch (c[k]) {
                case 'r': gpr = true; break;
                case 'f': fpr = true; break;
                case 'm': case 'o': case 'V': case 'A': mem = true; break;
                case 'g': gpr = mem = imm = true; break;
                case 'p': gpr = true; break;
                case 'X': gpr = !fp, fpr = fp, imm = true; break;
                case 'c':  // cr and cf: a register that 16-bit instructions reach; the assembler picks a form that fits
                    if (++k < c.size() && c[k] == 'f') fpr = true;
                    else gpr = true;
                    break;
                case 'v': unsupported("constraint \"" + o.con + "\" (vector operands)"); break;
                default: imm = true; break;
            }
        auto in_range = [&](i64 v) {
            return any_of(c, [&](char l) {
                return l == 'I' ? v >= -2048 && v < 2048 : l == 'J' ? v == 0 : l == 'K' ? v >= 0 && v < 32
                     : l == 'L' ? v == i32(v) && !(v & 0xFFF) : StringView("inseXg").contains(l);
            });
        };
        auto rit = o.e->kind == ExprKind::Var && o.e->var ? lx_.asm_regs.find(u64{o.e->var->name} << 32 | o.e->var->loc.line)
                                                          : lx_.asm_regs.end();
        if (rit != lx_.asm_regs.end() && (gpr || fpr)) {
            char cls;
            if (!rv_register(rit->second, x.reg, cls) || cls == 'v') unsupported("register variable '" + rit->second + "'");
            x.kind = cls == 'x' ? 'r' : 'f';
            if (cls == 'x' && (never >> x.reg & 1)) unsupported("an operand in '" + rit->second + "'");
        } else if (imm && !out && constant_int(o.e, &x.imm) && in_range(x.imm)) {
            x.kind = 'i';
        } else if (gpr && word) {
            x.kind = 'r';
        } else if (fpr && fp) {
            x.kind = 'f';
        } else if (mem) {
            x.kind = 'm';
        } else if (gpr && fp) {
            x.kind = 'r';
        } else if (imm && !out && !gpr && !fpr) {
            x.kind = 'i';
            if (asm_impossible_now(o.e) && !impossible) error(loc, "impossible constraint in 'asm'");
            impossible = true;
        }
        x.bits = x.kind == 'r' && fp;
        if (!x.kind || ((x.kind == 'f' || x.bits) && ty->size != 4 && ty->size != 8 && ty->size != 16)
            || (x.kind == 'r' && !x.bits && ty->kind != TypeKind::Array && ty->size > 8) || (x.kind == 'f') > fp)
            unsupported("constraint \"" + o.con + "\" for an operand of type '" + Types::display(ty) + "'");
        if (x.reg >= 0) (x.kind == 'f' ? used_f : used_x) |= 1u << x.reg;
        return x;
    };
    for (AsmOperand& o : outs) ops.push_back(classify(o, true));
    for (AsmOperand& o : ins) ops.push_back(classify(o, false));
    if (impossible) return asm_impossible_stmt(loc);
    auto take = [&](InitList<int> order, u32& used) {
        for (int r : order)
            if (!(used >> r & 1)) return used |= 1u << r, r;
        unsupported("too many register operands");
        return 0;
    };
    // Inputs first: they are in place in a0-a7.
    for (bool inputs : {true, false})
        for (Op& x : ops) {
            if (x.kind == 'i' || x.match >= 0 || x.reg >= 0 || inputs != (x.in || x.kind == 'm')) continue;
            x.reg = x.kind == 'f' ? take({10, 11, 12, 13, 14, 15, 16, 17, 0,  1,  2,  3,  4,  5,  6,  7,
                                          28, 29, 30, 31, 8,  9,  18, 19, 20, 21, 22, 23, 24, 25, 26, 27}, used_f)
                                  : take({10, 11, 12, 13, 14, 15, 16, 17, 5, 6, 7, 28, 29, 30, 31, 9, 18, 19, 20, 21, 22, 23, 24,
                                          25, 26, 27, 8}, used_x);
        }
    usize nslots = 0;
    const Op* direct_out = nullptr;
    bool direct = labels.empty() && !(used_x & (kept | ra)) && !(used_f & kept);
    for (Op& x : ops) {
        if (x.kind == 'i') continue;
        if (x.match >= 0) x.reg = ops[usize(x.match)].reg;
        x.slot = nslots++;
        bool in = x.in || x.kind == 'm';
        direct &= x.kind != 'f' && !x.bits && !(in && (x.reg < a0 || x.reg > a0 + 7));
        if (x.kind == 'r' && x.out) direct &= !direct_out, direct_out = &x;
    }
    if (direct) nslots = 0;
    usize goto_slot = nslots;
    if (!labels.empty()) ++nslots;
    int base = -1, tmp = -1;
    if (nslots || (used_x & (kept | ra)) || (used_f & kept)) {
        InitList<int> order = {10, 31, 30, 29, 28, 7, 6, 5, 17, 16, 15, 14, 13, 12, 11, 27, 26, 25, 24, 23, 22, 21, 20, 19, 18, 9, 8};
        base = take(order, used_x);
        if (!labels.empty()) tmp = take({31, 30, 29, 28, 7, 6, 5, 17, 16, 15, 14, 13, 12, 11, 10, 27, 26, 25, 24, 23, 22, 21, 20, 19,
                                         18, 9, 8}, used_x);
    }
    auto xreg = [](int r) { return String(rv_register_name(r, 'x')); };
    String text;
    auto mem = [&](const char* op, char cls, int r, usize slot, int b) {
        text += op, text += ' ', text += rv_register_name(r, cls);
        text += ", " + std::to_string(slot * 8) + "(" + xreg(b) + ")\n";
    };
    struct Saved {
        char cls;
        int reg;
        usize slot;
    };
    Vec<Saved> saved;
    for (int r = 0; r < 32; ++r) {
        if (used_x & (kept | ra) & 1u << r) saved.push_back({'x', r, nslots++});
        if (used_f & kept & 1u << r) saved.push_back({'f', r, nslots++});
    }
    for (const Saved& s : saved)
        if (s.cls == 'x' && s.reg == base) mem("sd", 'x', s.reg, s.slot, a0);
    if (base >= 0 && base != a0) text += "mv " + xreg(base) + ", a0\n";
    for (const Saved& s : saved)
        if (s.cls == 'f' || s.reg != base) mem(s.cls == 'f' ? "fsd" : "sd", s.cls, s.reg, s.slot, base);
    auto single = [](const Op& x) { return x.o->e->ty->size == 4; };
    if (!direct)
        for (const Op& x : ops)
            if (x.kind == 'm' || (x.kind != 'i' && x.in)) {
                if (x.kind == 'f') mem(single(x) ? "flw" : "fld", 'f', x.reg, x.slot, base);
                else mem(x.bits && single(x) ? "lw" : "ld", 'x', x.reg, x.slot, base);
            }
    auto print = [&](const Op& x, char mod) -> String {
        if (mod == 'i') return x.kind == 'i' ? "i" : "";
        if (mod == 'z' && x.kind == 'i' && x.imm == 0) return "zero";
        if (mod == 'N') return std::to_string(x.reg);
        if (mod && mod != 'z') unsupported(String("operand modifier '%") + mod + "'");
        if (x.kind == 'i') return std::to_string(x.imm);
        if (x.kind == 'm') return "0(" + xreg(x.reg) + ")";
        return String(rv_register_name(x.reg, x.kind == 'f' ? 'f' : 'x'));
    };
    String unique = std::to_string(lx_.strings.size());
    Vec<usize> plus;
    for (usize k = 0; k < outs.size(); ++k)
        if (outs[k].con.contains('+')) plus.push_back(k);
    bool options = tmpl.contains(".option");
    if (options) text += ".option push\n";
    for (usize p = 0; p < tmpl.size(); ++p) {
        char c = tmpl[p];
        if (c != '%' || p + 1 >= tmpl.size()) {
            text += c;
            continue;
        }
        c = tmpl[++p];
        if (c == '%') {
            text += c;
            continue;
        }
        if (c == '=') {
            text += unique;
            continue;
        }
        char mod = 0;
        if (std::isalpha(u8(c)) && p + 1 < tmpl.size() && (std::isdigit(u8(tmpl[p + 1])) || tmpl[p + 1] == '['))
            mod = c, c = tmpl[++p];
        usize n = SIZE_MAX;
        if (c == '[') {
            usize e = tmpl.find(']', p);
            if (e == String::npos) unsupported("unterminated operand name");
            String name = tmpl.substr(p + 1, e - p - 1);
            for (usize k = 0; k < ops.size(); ++k)
                if (ops[k].o->name == name) n = k;
            for (usize k = 0; k < labels.size(); ++k)
                if (interner().name(labels[k]) == name) n = ops.size() + k;
            p = e;
        } else if (std::isdigit(u8(c))) {
            n = usize(c - '0');
            if (p + 1 < tmpl.size() && std::isdigit(u8(tmpl[p + 1]))) n = n * 10 + usize(tmpl[++p] - '0');
            // Operand numbers count each '+' operand twice before the labels.
            if (n >= ops.size()) n = n < ops.size() + plus.size() ? plus[n - ops.size()] : n - plus.size();
        } else if (mod == 0) {
            // %lo(x), %pcrel_hi(x) and the like are the assembler's.
            text += '%', text += c;
            continue;
        }
        if (n >= ops.size() + labels.size()) unsupported("operand reference in \"" + tmpl + "\"");
        text += n < ops.size() ? print(ops[n], mod) : ".Lftl_goto" + std::to_string(n - ops.size());
    }
    text += '\n';
    if (options) text += ".option pop\n";
    if (!labels.empty()) {
        mem("sd", 'x', 0, goto_slot, base);
        text += "j .Lftl_out\n";
        for (usize k = 0; k < labels.size(); ++k) {
            text += ".Lftl_goto" + std::to_string(k) + ":\nli " + xreg(tmp) + ", " + std::to_string(k + 1) + "\n";
            mem("sd", 'x', tmp, goto_slot, base);
            text += "j .Lftl_out\n";
        }
        text += ".Lftl_out:\n";
    }
    if (direct && direct_out && direct_out->reg != a0) text += "mv a0, " + xreg(direct_out->reg) + "\n";
    if (!direct)
        for (const Op& x : ops)
            if (x.out && x.kind == 'f') mem(single(x) ? "fsw" : "fsd", 'f', x.reg, x.slot, base);
            else if (x.out && x.kind == 'r') mem("sd", 'x', x.reg, x.slot, base);
    for (const Saved& s : saved)
        if (s.cls == 'f' || s.reg != base) mem(s.cls == 'f' ? "fld" : "ld", s.cls, s.reg, s.slot, base);
    for (const Saved& s : saved)
        if (s.cls == 'x' && s.reg == base) mem("ld", 'x', s.reg, s.slot, base);
    String code;
    asm_directives(text, loc);
    if (String err = assemble_rv(text, code); !err.empty()) unsupported(err + " in \"" + tmpl + "\"");
    lx_.strings.push_back(std::move(code));
    i64 blob = asm_imm(AsmOp::Blob, i64(lx_.strings.size() - 1));

    // As in registers: a 32-bit value is sign-extended, an unsigned one too.
    auto to_long = [&](Expr* e) {
        e = decay(e);
        if (e->ty->is_integer() && e->ty->size == 4) e = cast(e, int_type);
        return cast(e, long_type);
    };
    auto out_value = [&](Expr* v, Type* t) { return cast(t->kind == TypeKind::Bool ? cast(v, uchar_type) : v, t); };
    auto place = [&](Expr*& seq, Expr* e) {
        if (e->is_lvalue()) return e;
        Var* v = new_temp(e->ty, loc);
        seq = comma(seq, assign(var_ref(v, loc), e));
        return var_ref(v, loc);
    };
    Expr* seq = nullptr;
    for (Op& x : ops) {
        if (!x.out || x.kind == 'm') continue;
        Expr* e = x.o->e;
        if (!e->is_lvalue()) fatal(loc, "an asm output operand must be an lvalue");
        if (e->kind != ExprKind::Var && !e->bit_width) seq = comma(seq, pin_address(e, loc));
    }
    Expr* call = mk(ExprKind::Syscall, long_type, loc);
    call->ival = blob;
    if (direct) {
        Expr* args[8] = {};
        int n = 0;
        for (Op& x : ops) {
            if (x.kind == 'i' || (x.kind == 'r' && !x.in)) continue;
            Var* t = new_temp(long_type, loc);
            Expr* v = x.kind == 'm' ? cast(addr_of(place(seq, x.o->e)), long_type) : to_long(x.o->e);
            seq = comma(seq, assign(var_ref(t, loc), v));
            args[x.reg - a0] = var_ref(t, loc);
            n = max(n, x.reg - a0 + 1);
        }
        for (int k = 0; k < n; ++k) call->args().push_back(args[k] ? args[k] : int_lit(0, long_type, loc));
        if (direct_out) call = assign(direct_out->o->e, out_value(call, direct_out->o->e->ty));
        return expr_stmt(cast(comma(seq, call), void_type), loc);
    }
    Var* buf = nslots ? new_temp(array(long_type, i64(nslots)), loc) : nullptr;
    auto slot = [&](usize k) { return index(var_ref(buf, loc), int_lit(i64(k), long_type, loc), loc); };
    auto fp_slot = [&](const Op& x) {
        return deref(cast(addr_of(slot(x.slot)), ptr(single(x) ? float_type : double_type)), loc);
    };
    for (Op& x : ops) {
        if (x.kind == 'm') seq = comma(seq, assign(slot(x.slot), cast(addr_of(place(seq, x.o->e)), long_type)));
        else if (x.kind == 'i' || !x.in) continue;
        else if (x.kind == 'f' || x.bits) seq = comma(seq, assign(fp_slot(x), cast(x.o->e, single(x) ? float_type : double_type)));
        else seq = comma(seq, assign(slot(x.slot), to_long(x.o->e)));
    }
    if (buf) call->args().push_back(cast(decay(var_ref(buf, loc)), long_type));
    seq = comma(seq, call);
    for (Op& x : ops) {
        if (!x.out || x.kind == 'm') continue;
        Expr* e = x.o->e;
        seq = comma(seq, assign(e, x.kind == 'f' || x.bits ? cast(fp_slot(x), e->ty) : out_value(slot(x.slot), e->ty)));
    }
    Stmt* s = expr_stmt(cast(seq, void_type), loc);
    if (labels.empty()) return s;
    Stmt* b = block_of({s}, loc);
    for (usize k = 0; k < labels.size(); ++k) {
        Stmt* test = mk_stmt(StmtKind::If, loc);
        test->expr = bin(ExprKind::Eq, cmp_type(), slot(goto_slot), int_lit(i64(k + 1), long_type, loc));
        test->body = mk_stmt(StmtKind::Goto, loc);
        test->body->label = labels[k];
        b->list().push_back(test);
    }
    return b;
}

}
