// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Going on from the parser of an earlier link: driver/relink.cpp keeps it, standing before the first unit that can
// change. The whole program is lexed again. When all before that unit is as it was, only the rest is parsed.
struct Parser::Checkpoint {
    usize at = 0;   // the first token of the unit
    Hash128 before;
    UnorderedMap<u64, String> asm_regs;
    UnorderedMap<u64, u32> asm_labels;
    UnorderedSet<u64> weak_vars;
};
static Parser::Checkpoint kept_program;
static UnorderedMap<u32, u32> kept_strings;   // the numbers in the program of the strings of changed units

void Parser::mark_checkpoint(Checkpoint& c) const {
    c.at = user_start_;
    for (usize left = parse_checkpoint.unit; left && c.at < prog_end_; ++c.at)
        left -= toks_[c.at].kind == Tok::Ident && toks_[c.at].sym == sym_tu_end_;
    c.asm_regs = lx_.asm_regs, c.asm_labels = lx_.asm_labels, c.weak_vars = lx_.weak_vars;
    const Vec<String>& strs = lx_.strings;
    constexpr usize run = usize{1} << 16;
    Vec<Hash128> part((c.at + run - 1) / run);
    parallel_for(iota_order(part.size()), c.at * 8 * work_ns, [&](u32 p) {
        Hasher h;
        for (usize k = usize{p} * run, end = min(c.at, k + run); k < end; ++k) {
            const Token& t = toks_[k];
            h.add_u64(u64{u8(t.kind)} | u64{t.suffix} << 8 | u64{t.line_start} << 16 | u64{t.space} << 24 | u64{t.col} << 32);
            h.add_u64(t.line);
            // The number of a string says nothing: those of later units move it.
            switch (t.kind) {
                case Tok::StrLit:
                case Tok::PPNumber:
                case Tok::EmbedLit: h.field(strs[t.str]); break;
                case Tok::Ident: h.add_u64(t.sym); break;
                case Tok::IntLit:
                case Tok::FloatLit:
                case Tok::CharLit:
                case Tok::LazyBody: h.add_u64(u64(t.ival)); break;
                default: break;
            }
            if (t.spelling) h.field(strs[t.spelling - 1]);
        }
        part[p] = h.finish();
    });
    Hasher h;
    for (const Hash128& p : part) h.add_u64(p.lo).add_u64(p.hi);
    for (u64 v : {u64(c.at), u64(user_start_), u64(lazy_decl_end_), u64(lx_.runtime_end), u64(c_lib_begin_), u64(c_lib_end_),
                  u64(has_exc_) | u64(has_coro_) << 1 | u64(has_op_co_await_) << 2 | u64(contract_words_) << 3
                      | u64(wall_) << 4 | u64(prog_.cxx) << 5 | u64(lx_.sections) << 6})
        h.add_u64(v);
    for (const LexResult::AttrRec& r : lx_.attrs) {
        if (r.at >= c.at) break;
        for (u64 v : {u64{r.at}, u64{r.fn}, u64{r.cls}, u64{r.align}, u64{r.init_prio}, u64{r.alias}, u64{r.section},
                      u64{r.format}, u64{r.init_fn[0]}, u64{r.init_fn[1]}, r.nonnull, r.isa})
            h.add_u64(v);
        h.field(r.msg ? StringView(lx_.attr_texts[r.msg - 1]) : StringView());
    }
    for (const LexResult::HostAttr& r : lx_.host_attrs) {
        if (r.at >= c.at) break;
        for (u32 v : {r.at, r.names[0], r.names[1], r.names[2], r.names[3], r.names[4]}) h.add_u64(v);
    }
    // These have no order.
    u64 sum = 0;
    for (const auto& [key, text] : lx_.asm_regs)
        if (u32(key) < parse_checkpoint.line) sum += Hasher().add_u64(1).add_u64(key).field(text).finish().lo;
    for (const auto& [key, sym] : lx_.asm_labels)
        if (u32(key) < parse_checkpoint.line) sum += Hasher().add_u64(2).add_u64(key).add_u64(sym).finish().lo;
    for (u64 key : lx_.weak_vars)
        if (key >> 32 < parse_checkpoint.unit) sum += Hasher().add_u64(3).add_u64(key).finish().lo;
    for (const String& s : StringSet(lx_.includes.begin(), lx_.includes.end()))   // (the parser asks for the library's)
        if (builtin_header(s, true) || builtin_header(s, false)) sum += Hasher().add_u64(4).field(s).finish().lo;
    c.before = h.add_u64(sum).finish();
}

static bool uses_plugins(const LexResult& lx) {
    return !lx.plugins_used.empty() || !lx.plugin_attrs.empty() || !lx.collect_uses.empty();
}

void Parser::leave_checkpoint() {
    const usize unit = exchange(parse_checkpoint.unit, 0);
    parse_checkpoint.parser = this;
    const bool changed = parse_checkpoint.leave(uses_plugins(lx_) || view_on_);
    parse_checkpoint.parser = nullptr;
    if (changed) take_changed(*parse_checkpoint.changed, unit);
}

// The tokens from here on are those of the changed units: they stand where a link of the whole program has them.
void Parser::take_changed(ChangedUnits& c, usize unit) {
    LexResult& lx = c.lx;
    const usize at = kept_program.at;
    const ParseSetup setup = parse_setup;
    Vec<u8> langs;
    if (unit_langs_) langs.assign(unit_langs_->begin() + isize(unit), unit_langs_->end()), parse_setup.unit_langs = &langs;
    parse_setup.c_lib_begin = parse_setup.c_lib_end = 0;
    const bool cxx = lib_cxx_ || prog_.cxx;
    lx.marks.words = LexResult::WordsAll;
    strip_attributes(lx, 0, cxx);
    Parser& now = *new Parser(lx, 0, cxx);   // for what its constructor finds in the tokens
    parse_setup = setup;
    const usize n = now.prog_end_;
    auto decline = parse_checkpoint.decline;
    if (at != pos_) decline("internal: the parser does not stand where the changed files begin");
    if (n >= prog_end_ - at) decline("the changed files got much longer");
    if (uses_plugins(lx) || any_of(std::span(lx.tokens).first(n), [](const Token& t) { return t.kind == Tok::PluginLit; }))
        decline("a changed file uses a plugin");
    if (now.has_exc_ != has_exc_ && (now.has_exc_ || exc_at_ >= at)) decline("the changed files begin or stop using exceptions");
    if (now.has_coro_ != has_coro_ && (now.has_coro_ || coro_at_ >= at)) decline("the changed files begin or stop using coroutines");
    if (now.has_op_co_await_ != has_op_co_await_ || (now.contract_words_ && !contract_words_) || (lx.sections && !lx_.sections))
        decline("a changed file uses what no file did");
    parse_checkpoint.accept();

    // The strings keep their numbers, and the new ones come last.
    Vec<u64>& rank = prog_.string_ranks;
    UnorderedMap<u32, u32>& moved = kept_strings;
    if (c.near) {
        // (what the parser made since comes after all others, as it does without a rank)
        for (usize s = rank.size(); s < lx_.strings.size(); ++s) rank.push_back(u64{5} << 40 | s);
        std::erase_if(moved, [&](const auto& m) { return m.first >= c.before; });
        for (auto [s, to] : moved) rank[to] = c.new_ranks[s - c.old_strings];
    } else {
        rank = std::move(c.ranks);
        rank.resize(lx_.strings.size());
    }
    auto string_here = [&](u32 s) {
        if (s < c.old_strings) return c.string_of(s);
        auto [it, fresh] = moved.try_emplace(s, u32(lx_.strings.size()));
        const usize k = s - c.old_strings;
        if (fresh) lx_.strings.push_back(lx.strings[s]), rank.push_back(k < c.new_ranks.size() ? c.new_ranks[k] : u64{9} << 39 | (c.joined + s));
        return it->second;
    };
    if (usize left = parse_checkpoint.unit ? parse_checkpoint.unit - unit : 0) {
        usize k = 0;
        for (; left && k < n; ++k) left -= lx.tokens[k].kind == Tok::Ident && lx.tokens[k].sym == sym_tu_end_;
        kept_program.at = at + k;
    }
    for (usize k = 0; k < n; ++k) {
        Token t = lx.tokens[k];
        if (t.kind == Tok::StrLit || t.kind == Tok::PPNumber || t.kind == Tok::EmbedLit) t.str = string_here(t.str);
        if (t.spelling) t.spelling = string_here(t.spelling - 1) + 1;
        toks_[at + k] = t;
    }
    std::fill(toks_.begin() + at + n, toks_.begin() + prog_end_, Token(lx.tokens.back()));
    // A near copy stands after some of these, and the next link asks which words come after that.
    auto first_word = [&](usize& was, usize is) {
        if (was >= at) was = is == ~usize{0} ? is : at + is;
    };
    first_word(exc_at_, now.exc_at_), first_word(coro_at_, now.coro_at_);

    take_attributes(lx, 0, at);
    for (const auto& [key, v] : lx.asm_regs) lx_.asm_regs[key] = v;   // (the lines of the changed units are new)
    for (const auto& [key, v] : lx.asm_labels) lx_.asm_labels[key] = v;
    std::erase_if(lx_.weak_vars, [&](u64 key) { return key >> 32 >= unit; });
    lx_.weak_vars.insert(lx.weak_vars.begin(), lx.weak_vars.end());
    lx_.line_marks.insert(lx_.line_marks.end(), lx.line_marks.begin(), lx.line_marks.end());
    lx_.may_alias |= lx.may_alias;
    if (!unit_starts_.empty()) {
        unit_starts_.resize(unit);
        for (usize s : now.unit_starts_) unit_starts_.push_back(at + s);
    }
    if (table_.size() < now.table_.size()) table_.resize(now.table_.size());
    weak_attrs_seen_ = SIZE_MAX, unit_end_of_ = 0, peek_lim_ = 0, straight_tok_ = nullptr;
    marks_filed_ = 0, marks_by_file_.clear();
}

// The attributes of the tokens from `from` in lx on, which are at `at` here.
void Parser::take_attributes(const LexResult& lx, usize from, usize at) {
    // (attr_msg_ and class_msg_ point into the texts)
    auto* texts = new Vec<String>(std::move(lx_.attr_texts));
    lx_.attr_texts = Vec<String>(texts->begin(), texts->end());
    Vec<LexResult::AttrRec> attrs;
    for (const LexResult::AttrRec& r : lx_.attrs)
        if (r.at < at) attrs.push_back(r);
    for (LexResult::AttrRec r : lx.attrs) {
        if (r.at < from) continue;
        r.at = u32(r.at - from + at);
        if (r.msg) lx_.attr_texts.push_back(lx.attr_texts[r.msg - 1]), r.msg = u32(lx_.attr_texts.size());
        attrs.push_back(r);
    }
    for (const LexResult::AttrRec& r : lx_.attrs)
        if (r.at >= prog_end_) attrs.push_back(r);
    lx_.attrs.swap(attrs);
    Vec<LexResult::HostAttr> hosts;
    for (const LexResult::HostAttr& r : lx_.host_attrs)
        if (r.at < at) hosts.push_back(r);
    for (LexResult::HostAttr r : lx.host_attrs)
        if (r.at >= from) r.at = u32(r.at - from + at), hosts.push_back(r);
    for (const LexResult::HostAttr& r : lx_.host_attrs)
        if (r.at >= prog_end_) hosts.push_back(r);
    lx_.host_attrs.swap(hosts);
}

// Entries that this link has and the kept one did not, and the other way around. The parser may have dropped some.
template <class Map> static void change_entries(Map& to, const Map& was, const Map& is) {
    for (const auto& [key, v] : was)
        if (auto it = is.find(key); it == is.end() || !(it->second == v)) to.erase(key);
    for (const auto& [key, v] : is)
        if (auto it = was.find(key); it == was.end() || !(it->second == v)) to[key] = v;
}

Program Parser::resume(Parser& now, const Checkpoint& was, const Checkpoint& is) {
    LexResult& lx = now.lx_;
    usize at = was.at, n = lx.tokens.size() - at;
    if (n >= prog_end_ - at) parse_checkpoint.decline("the changed files got much longer");
    if (uses_plugins(lx) || any_of(std::span(lx.tokens).subspan(at), [](const Token& t) { return t.kind == Tok::PluginLit; }))
        parse_checkpoint.decline("a changed file uses a plugin");
    parse_checkpoint.accept();

    // The strings keep their numbers, and the new ones come last. The ranks are what a link from the start numbers them:
    // strings go into the program in that order.
    Vec<u64>& rank = prog_.string_ranks;
    rank.resize(lx_.strings.size());
    usize library = 0;
    if (auto* load = static_cast<const LibraryLoad*>(lx_.lib_load))
        for (const LibraryLoad::Seg& g : load->segs) library = max<usize>(library, g.str_base + g.nstr);
    for (usize s = 0; s < rank.size(); ++s) rank[s] = s < library ? s : u64{1} << 40 | s;
    for (usize k = 0; k < at; ++k)
        if (toks_[k].kind == Tok::StrLit && lx.tokens[k].kind == Tok::StrLit) rank[toks_[k].str] = lx.tokens[k].str;
    UnorderedMap<u32, u32> moved;
    auto string_here = [&](u32 s) {
        auto [it, fresh] = moved.try_emplace(s, u32(lx_.strings.size()));
        if (fresh) lx_.strings.push_back(lx.strings[s]), rank.push_back(s);
        return it->second;
    };
    for (usize k = 0; k < n; ++k) {
        Token t = lx.tokens[at + k];
        if (t.kind == Tok::StrLit || t.kind == Tok::PPNumber || t.kind == Tok::EmbedLit) t.str = string_here(t.str);
        if (t.spelling) t.spelling = string_here(t.spelling - 1) + 1;
        toks_[at + k] = t;
    }
    std::fill(toks_.begin() + at + n, toks_.begin() + prog_end_, Token(lx.tokens.back()));
    Vec<Token>().swap(lx.tokens);

    take_attributes(lx, at, at);
    change_entries(lx_.asm_regs, was.asm_regs, is.asm_regs);
    change_entries(lx_.asm_labels, was.asm_labels, is.asm_labels);
    lx_.weak_vars = lx.weak_vars;
    lx_.line_marks = lx.line_marks;
    lx_.user_raw = lx.user_raw, lx_.user_raw_n = lx.user_raw_n;

    tu_main_lines_ = now.tu_main_lines_, tu_foreign_lines_ = now.tu_foreign_lines_, unit_langs_ = now.unit_langs_;
    unit_starts_.swap(now.unit_starts_);
    if (table_.size() < now.table_.size()) table_.resize(now.table_.size());
    weak_attrs_seen_ = SIZE_MAX, unit_end_of_ = 0, peek_lim_ = 0, straight_tok_ = nullptr;
    marks_filed_ = 0, marks_by_file_.clear();
    install_diag_context();
    if (unit_langs_) set_lang(lang_at(pos_));
    return parse_units();
}

static Program resume_parse(LexResult& lx, usize user_start, bool cxx) {
    strip_attributes(lx, user_start, cxx);
    Parser& now = *new Parser(lx, user_start, cxx);   // for what its constructor finds in the tokens
    Parser::Checkpoint is;
    now.mark_checkpoint(is);
    if (!(is.before == kept_program.before)) parse_checkpoint.decline("the files before the changed ones read differently");
    Parser& kept = *static_cast<Parser*>(exchange(parse_checkpoint.parser, nullptr));
    parse_checkpoint.unit = 0;
    return kept.resume(now, kept_program, is);
}
