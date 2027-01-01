// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#include "ir/kept.h"

#include "ir/cfg.h"
#include "ir/passes.h"

namespace Ftl::IR {

KeptStore* kept_store = nullptr;
bool kept_verify = false, kept_trace = false;
KeptCounts kept_counts;

KeptStore::Slot* KeptStore::slot(Hash128 key, bool claim) const {
    u64 lo = key.lo ? key.lo : 1;
    for (usize k = usize(key.hi ^ key.lo) & (slots - 1), tries = 0; tries < 64; k = (k + 1) & (slots - 1), ++tries) {
        Slot& s = table()[k];
        u64 is = std::atomic_ref<u64>(s.lo).load(std::memory_order_acquire);
        if (!is && !claim) return nullptr;
        if (!is && std::atomic_ref<u64>(s.lo).compare_exchange_strong(is, lo, std::memory_order_acq_rel)) {
            std::atomic_ref<u64>(s.hi).store(key.hi, std::memory_order_release);
            return &s;
        }
        // (one that is being claimed can look like another key: then a result is made again)
        if (is == lo && std::atomic_ref<u64>(s.hi).load(std::memory_order_acquire) == key.hi) return &s;
    }
    return nullptr;
}
StringView KeptStore::find(Hash128 key, StringView than) const {
    u64 at = 0;
    if (!than.empty()) {
        at = reinterpret_cast<const Entry*>(than.data() - sizeof(Entry))->before;
    } else if (Slot* s = slot(key, false)) {
        at = std::atomic_ref<u64>(s->at).load(std::memory_order_acquire);
    }
    if (!at) return {};
    const auto* e = reinterpret_cast<const Entry*>(base_ + at);
    return {reinterpret_cast<const char*>(e + 1), e->size};
}
void KeptStore::add(Hash128 key, StringView what) {
    usize n = (sizeof(Entry) + what.size() + 15) & ~usize{15};
    if (used() + n > most_) return;
    Slot* s = slot(key, true);
    if (!s) return;
    u64 at = first + std::atomic_ref<u64>(*used_at()).fetch_add(n, std::memory_order_relaxed);
    if (at + n > bytes) return;   // (others took the rest)
    auto* e = reinterpret_cast<Entry*>(base_ + at);
    e->size = what.size();
    std::memcpy(e + 1, what.data(), what.size());
    std::atomic_ref<u64> newest(s->at);
    for (e->before = newest.load(std::memory_order_relaxed);
         !newest.compare_exchange_weak(e->before, at, std::memory_order_release, std::memory_order_relaxed);) {}
}
usize KeptStore::used() const { return std::atomic_ref<u64>(*used_at()).load(std::memory_order_relaxed); }

namespace {

using Words = Vec<u64>;
StringView bytes_of(const Words& w) { return {reinterpret_cast<const char*>(w.data()), w.size() * 8}; }

constexpr u64 mix(u64 a, u64 b) {
    u128 r = u128(a ^ 0xa0761d6478bd642full) * (b ^ 0xe7037ed1a0b428dbull);
    return u64(r) ^ u64(r >> 64);
}

// The fields of a function that passes on its code change.
template <class F, class Put> void changing_flags(F& f, Put put) {
    put(f.may_rem), put(f.may_div), put(f.calls_vec_alloc), put(f.stack_vectors), put(f.constant_p), put(f.byte_loop);
    put(f.has_call_hi), put(f.float_selects), put(f.o0_vector), put(f.calls_setjmp), put(f.never_entered);
    put(f.exc_entry_clear), put(f.keeps_exc_flag), put(f.exc_always), put(f.naked_asm), put(f.grows), put(f.vec_alloc);
    put(f.avx512_target), put(f.raises_isa), put(f.loops);
}
constexpr int changing_flag_count = 20;
u64 flags_of(const Function& f) {
    u64 w = 0;
    changing_flags(f, [&](bool b) { w = w << 1 | b; });
    return w;
}

// With the number of operands of assembly: its number is a string's.
constexpr u64 blob_flag = u64{1} << 31, naked_flag = u64{1} << 30, dual_flag = u64{1} << 29, ops_mask = dual_flag - 1;

enum class Names : u8 { None, Function, Global, String };
Names names(const Inst* i) {
    switch (i->op) {
        case Op::Call: return Names::Function;
        case Op::GlobalAddr: return i->func_addr ? Names::Function : Names::Global;
        case Op::StrAddr: return Names::String;
        case Op::VConst: return i->imm >= 0 ? Names::Global : Names::None;
        default: return Names::None;
    }
}

}

// Gives each its place in a table by its hash. Those with the same hash get others by their number among them.
void KeptNames::name(Vec<u64>& hashes) {
    usize n = hashes.size();
    hashes_ = &hashes;
    Vec<Vec<u32>> of(parts * parts);
    parallel_runs(parts, 1, n * 4 * work_ns, [&](usize, usize begin, usize end) {
        for (usize c = begin; c < end; ++c)
            for (usize k = n * c / parts; k < n * (c + 1) / parts; ++k) of[c * parts + (hashes[k] >> 56 & (parts - 1))].push_back(u32(k));
    });
    parallel_runs(parts, 1, n * 16 * work_ns, [&](usize, usize begin, usize end) {
        for (usize p = begin; p < end; ++p) {
            usize count = 0, size = 16;
            for (usize c = 0; c < parts; ++c) count += of[c * parts + p].size();
            while (size < count * 2) size *= 2;
            table_[p].assign(size, ~u32{0});
            UnorderedMap<u64, u32> times;
            for (usize c = 0; c < parts; ++c)
                for (u32 k : of[c * parts + p]) {
                    u64& h = hashes[k];
                    const u64 same = h;
                    u32* at = slot(h);
                    while (*at != ~u32{0}) {
                        h = (same & ~(~u64{0} >> 8)) | (mix(same, ++times[same]) >> 8 | 1);
                        at = slot(h);
                    }
                    *at = k;
                }
        }
    });
}
u32* KeptNames::slot(u64 hash) {
    Vec<u32>& part = table_[hash >> 56 & (parts - 1)];
    u32* at = part.data();
    const usize mask = part.size() - 1;
    for (usize k = (hash >> 1) & mask;; k = (k + 1) & mask)
        if (at[k] == ~u32{0} || (*hashes_)[at[k]] == hash) return at + k;
}
u32 KeptNames::find(u64 hash) const { return *const_cast<KeptNames*>(this)->slot(hash); }

Function* Kept::function(u64 uid) const {
    if (u32 k = by_uid_.find(uid); k != ~u32{0}) return named_[k];
    Guard lock(others_mu_);
    auto it = others_.find(uid);
    return it == others_.end() ? nullptr : it->second;
}
// Names a function that only calls name, unless another has its name.
u64 Kept::uid_of(Function* f) {
    if (u64 is = std::atomic_ref<u64>(f->uid).load(std::memory_order_acquire)) return is;
    Guard lock(others_mu_);
    if (f->uid) return f->uid;
    const u64 uid = hash128(f->name).lo >> 1 | 1;
    if (by_uid_.find(uid) != ~u32{0}) return 0;
    if (auto [it, fresh] = others_.try_emplace(uid, f); !fresh) return 0;
    f->facts = facts_of(*f, uid);   // (before others see that it has a name)
    std::atomic_ref<u64>(f->uid).store(uid, std::memory_order_release);
    return uid;
}

Kept::Kept(Module& m, u64 options) : store(*kept_store), m_(m), salt_(options) {
    name_functions();
    name_strings();
    if (musttail_marked)
        for (const Function* f : m.funcs)
            if (musttail_of(*f)) listed_.insert(f);
    if (m.asm_fixes)
        for (const auto& [f, fixes] : *m.asm_fixes) listed_.insert(f);
}

// Functions, those that only calls name too.
void Kept::name_functions() {
    named_ = m_.funcs;
    uids_.resize(named_.size());
    parallel_runs(named_.size(), 256, named_.size() * 4 * work_ns, [&](usize, usize begin, usize end) {
        for (usize k = begin; k < end; ++k) uids_[k] = hash128(named_[k]->name).lo >> 1 | 1;
    });
    by_uid_.name(uids_);
    for (usize k = 0; k < named_.size(); ++k) named_[k]->uid = uids_[k];
}

void Kept::name_strings() {
    usize n = m_.strings.size();
    string_.resize(n);
    parallel_runs(n, 256, n * 4 * work_ns, [&](usize, usize begin, usize end) {
        for (usize k = begin; k < end; ++k) string_[k] = hash128(m_.strings[k]).lo >> 1;
    });
    string_at_.name(string_);
}

void Kept::name_globals() {
    usize n = m_.globals.size();
    Vec<u64> own(n);
    global_.resize(n), global_facts_.assign(n, 0);
    auto at = [](const Vec<u8>& v, usize k) { return k < v.size() ? u64(v[k]) : 2; };
    auto kept_data = [&](usize g) { return m_.globals[g].readonly || at(m_.written_globals, g) != 1; };
    parallel_runs(n, 64, n * 16 * work_ns, [&](usize, usize begin, usize end) {
        for (usize k = begin; k < end; ++k) {
            const Global& g = m_.globals[k];
            StringView data(reinterpret_cast<const char*>(g.data.data()), g.data.size());
            Hasher h;
            h.field(g.name).field(g.section).add_u64(u64(g.size) << 32 | g.align);
            h.add_u64(u64(g.zero) | u64(g.tls) << 1 | u64(g.lazy_guard) << 2 | u64(g.readonly) << 3 | u64(g.imported) << 4
                      | at(m_.written_globals, k) << 8 | at(m_.address_taken_globals, k) << 16);
            if (kept_data(k)) h.field(data);
            own[k] = h.finish().lo;
            Hasher name;
            name.add(g.name);
            if (g.name == ".LCV") name.add(data);
            global_[k] = name.finish().lo >> 1;   // (a VConst's is not negative)
        }
    });
    global_at_.name(global_);
    // Passes load the addresses that constant globals hold, then from what is there.
    parallel_runs(n, 64, n * 16 * work_ns, [&](usize, usize begin, usize end) {
        Vec<i32> reached;
        UnorderedSet<i32> seen;
        for (usize k = begin; k < end; ++k) {
            if (m_.globals[k].relocs.empty() || !kept_data(k)) {
                global_facts_[k] = own[k];
                continue;
            }
            reached.assign(1, i32(k)), seen.clear(), seen.insert(i32(k));
            u64 h = 0;
            for (usize j = 0; j < reached.size(); ++j) {
                auto g = usize(reached[j]);
                h = mix(h, own[g]);
                if (!kept_data(g)) continue;
                for (const Global::Reloc& r : m_.globals[g].relocs) {
                    h = mix(h, u64(r.offset) << 1 | r.half), h = mix(h, u64(r.addend));
                    h = mix(h, r.global_index >= 0 ? global_[r.global_index] : r.string_index >= 0 ? string_[r.string_index] : 0);
                    if (r.global_index >= 0 && seen.insert(r.global_index).second) reached.push_back(r.global_index);
                }
            }
            global_facts_[k] = h;
        }
    });
}

u64 Kept::facts_of(const Function& f, u64 uid) const {
    Hasher h;
    auto list = [&h](const auto& v) { h.field({reinterpret_cast<const char*>(v.data()), v.size() * sizeof(v[0])}); };
    h.add_u64(uid).add_u64(f.written_params).add_u64(f.target_isa).add_u64(f.low_isa);
    h.add_u64(flags_of(f)).add_u64(u64(f.attrs) | u64(f.dispatch_targets) << 16 | u64(f.sret_size) << 32);
    h.add_u64(u64(f.writes_other) | u64(f.variadic) << 1 | u64(f.is_runtime) << 2 | u64(f.c_runtime) << 3 | u64(f.fnptr_thunk) << 4
              | u64(f.fnptr_unchecked) << 5 | u64(f.undefined) << 6 | u64(f.user_body) << 7 | u64(f.declared_inline) << 8
              | u64(f.in_class) << 9 | u64(f.tmpl_inst) << 10 | u64(f.always_inline) << 11 | u64(f.weak_inline) << 12
              | u64(f.no_popcnt) << 13 | u64(f.root_of != nullptr) << 14 | u64(f.reg_ret) << 15 | u64(f.ret_bool) << 16
              | u64(f.blocks.empty()) << 17 | u64(!f.section.empty()) << 18 | u64(&f == m_.main) << 19
              | u64(u8(f.allocator)) << 24 | u64(u8(f.dispatch_arg)) << 32 | u64(f.ret_align) << 40 | u64(u8(f.ret_ty)) << 48);
    h.add_u64(u64(f.fixed_params) << 32 | f.align).add_u64(u64(u32(f.address_arg)) | u64(u16(f.dyncall)) << 32 | u64(f.dyncall_floats) << 48);
    list(f.params), list(f.restrict_params), list(f.deref_params), list(f.no_capture);
    h.add_u64(f.ret_pieces.size() << 32 | f.arg_pieces.size());
    for (const auto& r : f.ret_pieces) h.add_u64(u64(r.offset) | u64(u8(r.mem)) << 8 | u64(r.sign) << 16);
    for (const auto& a : f.arg_pieces)
        h.add_u64(u64(a.param) | u64(a.align) << 8 | u64(a.p.offset) << 16 | u64(u8(a.p.mem)) << 24 | u64(a.p.sign) << 32);
    for (const Function* t : f.fnptr_table) h.field(t ? StringView(t->name) : StringView());
    return h.finish().lo | 1;
}

void Kept::take_facts(bool first) {
    if (first) name_globals();
    for (auto& [uid, f] : others_) f->facts = facts_of(*f, uid);
    parallel_runs(named_.size(), 64, named_.size() * 8 * work_ns, [&](usize, usize begin, usize end) {
        for (usize k = begin; k < end; ++k) named_[k]->facts = facts_of(*named_[k], named_[k]->uid);
    });
}

StringView Kept::encode(Function& f, u64* named) {
    u64 refs = 0, all = 0;
    bool functions = false;
    thread_local Words w;
    thread_local Vec<const Inst*> by_id;
    f.body = 0;
    auto no = [] { return StringView(); };
    if (f.blocks.empty() || !f.lines.empty() || !f.debug_vars.empty() || !f.local_const_globals.empty() || f.memo || f.code
        || f.profiled || !f.uid)
        return no();
    w.clear();
    usize total = 0;
    number_blocks(f);
    for (const Block* b : f.blocks) total += b->insts.size();
    w.push_back(f.blocks.size() << 32 | total);
    w.push_back(u64(u32(f.next_id)) | u64(f.attrs) << 32 | u64(f.wide_insts) << 48 | u64(f.lowered_scan) << 56);
    w.push_back(flags_of(f));
    w.push_back(f.asm_impossible_at);
    w.push_back(f.late_size);
    w.push_back(f.switches.size() << 32 | f.switch_cases.size());
    w.push_back(f.switch_weights.size() << 32 | f.local_consts.size());
    for (const SwitchTable& t : f.switches) w.push_back(u64(t.begin) << 32 | t.end), w.push_back(u64(t.weights) << 1 | t.in_range);
    for (const SwitchCase& c : f.switch_cases) w.push_back(c.lo), w.push_back(c.hi), w.push_back(c.succ);
    for (f32 x : f.switch_weights) w.push_back(std::bit_cast<u32>(x));
    auto put_bytes = [&](const Vec<u8>& v) {
        usize at = w.size() + 1;
        w.push_back(v.size());
        w.resize(at + (v.size() + 7) / 8, 0);
        if (!v.empty()) std::memcpy(w.data() + at, v.data(), v.size());
    };
    for (const Vec<u8>& c : f.local_consts) put_bytes(c);
    if (by_id.size() < usize(f.next_id)) by_id.resize(usize(f.next_id) * 3 / 2 + 64);
    for (const Block* b : f.blocks) {
        for (const Inst* i : b->insts) {
            if (u32(i->id) >= u32(f.next_id) || i->block != b) return no();
            by_id[i->id] = i;
        }
    }
    for (const Block* b : f.blocks) {
        const Block* d = b->idom;   // (often out of date, but the key of the function's machine code has its number)
        w.push_back(b->insts.size() << 32 | u32(b->rpo));
        w.push_back(b->preds.size() << 32 | b->succs.size());
        w.push_back(u64(u16(b->loop_depth)) | u64(b->cold) << 16 | u64(b->dispatch) << 17 | u64(b->hint_cold) << 18
                    | u64(b->vector_loop) << 19 | u64(b->in_handler) << 20 | u64(b->lane_rest) << 21 | u64(b->likely_case) << 22
                    | (d ? u64(d->id + 1) << 32 | u64(u32(d->id) >= f.blocks.size() || f.blocks[d->id] != d) << 23 : 0));
        w.push_back(b->count);
        auto put_edges = [&](const auto& list) {
            for (usize k = 0; k < list.size(); k += 2)
                w.push_back(u64(u32(list[k]->id)) | (k + 1 < list.size() ? u64(u32(list[k + 1]->id)) << 32 : 0));
        };
        for (const Block* s : b->succs)
            if (u32(s->id) >= f.blocks.size() || f.blocks[s->id] != s) return no();
        for (const Block* p : b->preds)
            if (u32(p->id) >= f.blocks.size() || f.blocks[p->id] != p) return no();
        put_edges(b->succs), put_edges(b->preds);
        for (const Inst* i : b->insts) {
            usize n = i->ops.size(), at = w.size();
            w.resize(at + 3 + (n + 2) / 2);
            u64* o = w.data() + at;
            std::memcpy(o, static_cast<const void*>(i), 16);
            u64 blob = 0;
            switch (names(i)) {
                case Names::Function:
                    if (!i->callee || !(o[2] = uid_of(i->callee))) return no();
                    all = mix(all, i->callee->facts);
                    if (i->op != Op::Call) functions = true;
                    break;
                case Names::Global:
                    if (usize(i->imm) >= global_.size()) return no();
                    o[2] = global_[i->imm];
                    refs = mix(refs, global_facts_[i->imm]);
                    break;
                case Names::String:
                    if (usize(i->imm) >= string_.size()) return no();
                    o[2] = string_[i->imm];
                    break;
                case Names::None:
                    if (is_asm(i, AsmOp::AsmImpossible)) return no();
                    o[2] = u64(i->imm);
                    if (is_asm(i, AsmOp::Blob) || is_asm(i, AsmOp::NakedBlob)) {
                        const i64 string = asm_arg(i) & ~asm_blob_dual;
                        if (usize(string) >= string_.size()) return no();
                        blob = blob_flag | (is_asm(i, AsmOp::NakedBlob) ? naked_flag : 0) | (asm_arg(i) & asm_blob_dual ? dual_flag : 0);
                        o[2] = string_[string];
                    }
            }
            o += 3, *o = n | blob;
            for (usize k = 0; k < n; ++k) {
                const Inst* x = i->ops[k];
                if (!x || u32(x->id) >= u32(f.next_id) || by_id[x->id] != x) return no();
                if (k & 1) *++o = u64(u32(x->id));
                else *o |= u64(u32(x->id)) << 32;
            }
        }
    }
    // At the end, constants that the program may not have in another link.
    usize pooled = 0;
    for (const Block* b : f.blocks)
        for (const Inst* i : b->insts)
            if (i->op == Op::VConst && i->imm >= 0) w.push_back(global_[i->imm]), ++pooled;
    w.push_back(pooled);
    StringView code = bytes_of(w);
    f.body = hash128(code).lo | 1;
    if (!listed_.empty() && listed_.contains(&f)) [[unlikely]] {
        if (m_.asm_fixes)
            if (auto it = m_.asm_fixes->find(&f); it != m_.asm_fixes->end())
                for (const AsmFix& x : it->second) {
                    f.body = mix(f.body, (x.fn ? uid_of(x.fn) : 0) + (x.global >= 0 ? global_[x.global] : 0));
                    f.body = mix(f.body, mix(u64(x.addend), u64(x.at) << 8 | u8(x.kind))) | 1;
                }
    }
    f.body_facts = refs << 1 | functions;
    if (named) *named = mix(mix(f.body, f.facts), mix(all, refs)) | 1;
    return code;
}

u64 Kept::code_hash(const Function& f) const {
    if (!f.body) return 0;
    u64 h = mix(mix(f.body, f.facts), f.body_facts);
    for (const Inst* i : f.calls) h = mix(h, i->callee->facts);
    if (f.body_facts & 1)
        for (const Inst* i : insts_of(f))
            if (i->op != Op::Call && names(i) == Names::Function) h = mix(h, i->callee->facts);
    return h | 1;
}

// Whether the program has the constants that the code names, and not those that it brings: a pass would have taken them.
bool Kept::fits(StringView code) const {
    const u64* p = reinterpret_cast<const u64*>(code.data());
    const u64* end = p + code.size() / 8;
    if (code.size() % 8 || code.size() < 64) return false;
    for (usize n = usize(end[-1]), k = 0; k < n; ++k)
        if (global_at_.find(end[-2 - isize(k)]) == ~u32{0}) return false;
    const u64* c = p + 7 + 2 * (p[5] >> 32) + 3 * u64(u32(p[5])) + (p[6] >> 32);
    for (u64 k = u32(p[6]); k; c += 1 + (*c + 7) / 8, --k)
        if (pooled_constant(m_, reinterpret_cast<const u8*>(c + 1), u32(*c)) >= 0) return false;
    return true;
}

void Kept::decode_flags(StringView code, Function& f) {
    const u64* p = reinterpret_cast<const u64*>(code.data());
    f.attrs = u16(p[1] >> 32), f.wide_insts = u8(p[1] >> 48), f.lowered_scan = u8(p[1] >> 56);
    u64 flags = p[2];
    int bit = changing_flag_count;
    changing_flags(f, [&](auto& b) { b = flags >> --bit & 1; });
    f.asm_impossible_at = p[3], f.late_size = u32(p[4]);
}
void Kept::take_flags(Function& f, u64 body) const {
    if (f.body == body) return;
    StringView code = store.find({body, salt_});
    if (code.empty()) fatal("internal: kept code of {} is gone", f.name);
    decode_flags(code, f);
}

void Kept::decode(StringView code, Function& f, bool reuse) {
    f.calls.clear();   // (as after any pass, list_calls comes next)
    const u64* p = reinterpret_cast<const u64*>(code.data());
    const usize tables = p[5] >> 32, cases = u32(p[5]), weights = p[6] >> 32, consts = u32(p[6]);
    thread_local Vec<Inst*> made;
    BodyFreeLists others;   // (new memory is in order)
    if (reuse) release_body(f);
    else leave_body(f), std::swap(others, body_free_lists);
    const usize blocks = p[0] >> 32;
    u64 refs = 0;
    bool functions = false;
    decode_flags(code, f);
    f.next_id = i32(u32(p[1]));
    p += 7;
    f.switches.clear(), f.switch_cases.clear(), f.switch_weights.clear();
    for (usize k = 0; k < tables; ++k, p += 2)
        f.switches.push_back({u32(p[0] >> 32), u32(p[0]), (p[1] & 1) != 0, u32(p[1] >> 1)});
    for (usize k = 0; k < cases; ++k, p += 3) f.switch_cases.push_back({p[0], p[1], u32(p[2])});
    for (usize k = 0; k < weights; ++k) f.switch_weights.push_back(std::bit_cast<f32>(u32(*p++)));
    f.local_consts.assign(consts, {});
    for (Vec<u8>& c : f.local_consts) {
        usize n = *p++;
        c.assign(reinterpret_cast<const u8*>(p), reinterpret_cast<const u8*>(p) + n);
        p += (n + 7) / 8;
    }
    for (usize k = 0; k < blocks; ++k) f.new_block();
    if (made.size() < usize(f.next_id)) made.resize(usize(f.next_id) * 3 / 2 + 64);
    const u64* body = p;
    for (Block* b : f.blocks) {
        const usize n = p[0] >> 32, preds = p[1] >> 32, succs = u32(p[1]);
        b->rpo = i32(u32(p[0])), b->loop_depth = i16(u16(p[2])), b->count = p[3];
        b->cold = p[2] >> 16 & 1, b->dispatch = p[2] >> 17 & 1, b->hint_cold = p[2] >> 18 & 1, b->vector_loop = p[2] >> 19 & 1;
        b->in_handler = p[2] >> 20 & 1, b->lane_rest = p[2] >> 21 & 1, b->likely_case = p[2] >> 22 & 1;
        if (const i32 d = i32(p[2] >> 32) - 1; d < 0) {
            b->idom = nullptr;
        } else if (!(p[2] >> 23 & 1)) {
            b->idom = f.blocks[d];
        } else {   // a block that is not in the function any more
            b->idom = new (arena().alloc(sizeof(Block), alignof(Block))) Block();
            b->idom->id = d;
        }
        p += 4;
        auto edge = [&](usize k) { return f.blocks[u32(p[k / 2] >> (k & 1 ? 32 : 0))]; };
        for (usize k = 0; k < succs; ++k) b->succs.push_back(edge(k));
        p += (succs + 1) / 2;
        for (usize k = 0; k < preds; ++k) b->preds.push_back(edge(k));
        p += (preds + 1) / 2;
        Vec<Inst*> insts(n);
        for (usize k = 0; k < n; ++k) {
            const i32 next = f.next_id;
            Inst* i = f.new_inst(Op::Const, Ty::None);
            f.next_id = next;
            std::memcpy(static_cast<void*>(i), p, 16);
            i->block = b, i->imm = i64(p[2]);
            made[i->id] = insts[k] = i;
            if (Names what = names(i); what == Names::Function) {
                i->callee = function(p[2]);
                if (!i->callee) fatal("internal: kept code of {} names a function that is not there", f.name);
                functions |= i->op != Op::Call;
            } else if (what != Names::None) {
                const auto& at = what == Names::Global ? global_at_ : string_at_;
                const u32 is = at.find(p[2]);
                if (is == ~u32{0}) fatal("internal: kept code of {} names data that is not there", f.name);
                i->imm = i32(is);
                if (what == Names::Global) refs = mix(refs, global_facts_[is]);
            } else if (p[3] & blob_flag) {
                const u32 is = string_at_.find(p[2]);
                if (is == ~u32{0}) fatal("internal: kept code of {} names a string that is not there", f.name);
                i->imm = asm_imm(p[3] & naked_flag ? AsmOp::NakedBlob : AsmOp::Blob, i64(is) | (p[3] & dual_flag ? asm_blob_dual : 0));
            }
            p += 3 + ((u32(p[3]) & ops_mask) + 2) / 2;
        }
        b->set_insts(std::move(insts));
    }
    p = body;
    for (Block* b : f.blocks) {
        p += 4 + (u32(p[1]) + 1) / 2 + ((p[1] >> 32) + 1) / 2;
        for (Inst* i : b->insts) {
            const u64* o = p + 3;
            const usize n = u32(*o) & ops_mask;
            i->ops.resize(n);
            for (usize k = 0; k < n; ++k) i->ops[k] = made[k & 1 ? u32(*++o) : u32(*o >> 32)];
            p += 3 + (n + 2) / 2;
        }
    }
    f.rpo_epoch = f.dom_epoch = f.loop_epoch = f.reach_epoch = ~0u;
    if (!reuse) std::swap(others, body_free_lists);
    f.cross_valid = false, f.cross_users.clear();
    f.body_facts = refs << 1 | functions;
}

void Kept::put_body(u64 body, StringView code) const {
    Hash128 key{body, salt_};
    if (store.find(key).empty()) store.add(key, code);
}
bool Kept::take_body(Function& f, u64 body, bool reuse) {
    if (f.body == body) return true;
    StringView code = store.find({body, salt_});
    if (code.empty() || !fits(code)) return false;
    decode(code, f, reuse);
    f.body = body;
    return true;
}
bool Kept::has_body(const Function& f, u64 body) const {
    if (f.body == body) return true;
    StringView code = store.find({body, salt_});
    return !code.empty() && fits(code);
}

}
