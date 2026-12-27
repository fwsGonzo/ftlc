// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.
#pragma once
#include "jit/jit_image.h"

namespace Ftl::Backend {

// --emit=jit-image: the program as code, data and tables for the host's loader; the format is in jit/jit_image.h.
static void write_jit_image(const char* path, const LinkImage& img, const IR::Module& m, const Vec<u8>& live,
                            const Vec<u8>& strings, const Vec<u8>& ro_glob) {
    constexpr u64 page_size = 4096;
    for (const Reloc& r : img.relocs)
        if (r.kind == RelocKind::TpOff32) fatal("--emit=jit-image: the program starts threads, which a module loaded into another program cannot do");
    if (any_of(m.funcs, [](const IR::Function* f) { return f->name == "__ftl_clone"; }))
        fatal("--emit=jit-image: the program starts threads, which a module loaded into another program cannot do");
    auto up = [](u64 v, u64 al) { return (v + al - 1) / al * al; };
    Vec<u8> ro, data;
    Vec<u64> str_at(m.strings.size(), 0), glob_at(m.globals.size(), 0);
    const u64 ro_at = up(img.code_size, page_size);
    UnorderedMap<StringView, u64> pooled;
    for (usize i = 0; i < m.strings.size(); ++i) {
        if (!strings[i]) continue;
        auto [it, fresh] = pooled.emplace(StringView(m.strings[i]), ro_at + ro.size());
        str_at[i] = it->second;
        if (!fresh) continue;
        ro.insert(ro.end(), m.strings[i].begin(), m.strings[i].end());
        ro.push_back(0);
    }
    u64 data_at = 0, end = 0;
    auto place = [&](usize i, Vec<u8>& buf, u64 base) {
        const IR::Global& g = m.globals[i];
        if (g.align > page_size) fatal("--emit=jit-image: '{}' is aligned to more than {} bytes", g.name, page_size);
        buf.resize(up(buf.size(), g.align), 0);
        glob_at[i] = base + buf.size();
        buf.insert(buf.end(), g.data.begin(), g.data.end());
        buf.resize(glob_at[i] - base + max<usize>(g.size, g.data.size()), 0);
    };
    auto placed = [&](usize i) { return live[i] || i32(i) == img.tcb; };
    for (usize i = 0; i < m.globals.size(); ++i)
        if (placed(i) && !m.globals[i].zero && ro_glob[i]) place(i, ro, ro_at);
    data_at = up(ro_at + ro.size(), page_size);
    for (usize i = 0; i < m.globals.size(); ++i)
        if (placed(i) && !m.globals[i].zero && !ro_glob[i]) place(i, data, data_at);
    data.resize(up(data.size(), 8), 0);
    const u64 fns_at = data_at + data.size();
    data.resize(data.size() + 8 * m.fn_entries.size(), 0);
    end = data_at + data.size();
    for (bool big : {false, true})   // (large arrays last)
        for (usize i = 0; i < m.globals.size(); ++i) {
            const IR::Global& g = m.globals[i];
            if (!placed(i) || !g.zero || (g.size >= (1u << 20)) != big) continue;
            if (g.align > page_size) fatal("--emit=jit-image: '{}' is aligned to more than {} bytes", g.name, page_size);
            glob_at[i] = up(end, g.align);
            end = glob_at[i] + g.size;
        }
    end = up(max(end, data_at + 1), page_size);
    if (jit_base + end > 0x7FFFFFFF)
        fatal("--emit=jit-image: the image does not fit below 2 GiB: it has {} bytes, and --jit-base is {}", end, jit_base);

    Vec<u32> fix32, fix64;
    auto put64 = [&](u64 at, u64 v) {
        v += jit_base;
        std::memcpy(at >= data_at ? data.data() + (at - data_at) : ro.data() + (at - ro_at), &v, 8);
        fix64.push_back(u32(at));
    };
    auto code_at = [](const IR::Function* f) {
        if (f->text_pos < 0) fatal("internal: '{}' has no code in the image", f->name);
        return u64(f->text_pos);
    };
    for (usize i = 0; i < m.globals.size(); ++i)
        if (placed(i) && !m.globals[i].zero)
            for (const auto& r : m.globals[i].relocs)
                put64(glob_at[i] + r.offset,
                      (r.global_index >= 0 ? glob_at[r.global_index] : str_at[r.string_index]) + u64(r.addend));
    put64(glob_at[img.tcb], glob_at[img.tcb]);
    for (usize k = 0; k < m.fn_entries.size(); ++k)
        if (m.fn_entries[k]) put64(fns_at + 8 * k, code_at(m.fn_entries[k]));

    for (const Reloc& r : img.relocs) {
        u64 to = 0;
        bool relative = false;
        switch (r.kind) {
        case RelocKind::CallRel32: case RelocKind::CallRel32Off: relative = true, to = code_at(r.func); break;
        case RelocKind::FuncAbs32: to = code_at(r.func); break;
        case RelocKind::TableAbs32:
            if (r.func->table_pos < 0) fatal("internal: '{}' has no table in the image", r.func->name);
            to = u64(r.func->table_pos);
            break;
        case RelocKind::Abs32Code: break;
        case RelocKind::Abs32: case RelocKind::Rel32:
            relative = r.kind == RelocKind::Rel32;
            to = r.is_string ? str_at[r.index] : glob_at[r.index];
            break;
        default: fatal("internal: a relocation of kind {} in a JIT image", int(r.kind));
        }
        i64 v = i64(to) + r.addend;
        if (relative) v -= i64(r.at) + 4;
        else v += i64(jit_base), fix32.push_back(r.at);
        if (i32(v) != v) fatal("--emit=jit-image: the image is too large");
        i32 word = i32(v);
        std::memcpy(img.code + r.at, &word, 4);
    }

    String names;
    auto name = [&](StringView s) {
        u32 at = u32(names.size());
        names += s, names += '\0';
        return at;
    };
    Vec<FtlcJit::Export> exports;
    for (const auto& x : m.jit.exports) {
        StringView why = x.f || !x.why.empty() ? StringView(x.why) : "it has no code";
        exports.push_back({x.f ? u32(code_at(x.f)) : FtlcJit::none, name(x.name), name(why)});
    }
    Vec<FtlcJit::Import> imports;
    for (const auto& [n, at] : img.jit_imports) imports.push_back({at, name(n)});
    FtlcJit::Header h{};
    std::memcpy(h.magic, FtlcJit::image_magic, sizeof h.magic);
    h.version = FtlcJit::image_version, h.header_size = sizeof h;
    h.base = jit_base, h.mem_size = u32(end);
    h.cpu = (m.avx2 ? FtlcJit::NeedsAvx2 : 0) | (m.avx512 ? FtlcJit::NeedsAvx512 : 0);
    h.init = u32(code_at(m.jit.init)), h.fini = u32(code_at(m.jit.fini));
    h.state = h.environ_at = h.envp_at = FtlcJit::none;
    // (compared here, not passed to a helper: mkimage keeps any other name in the sources in every program)
    for (usize i = 0; i < m.globals.size(); ++i) {
        const String& n = m.globals[i].name;
        if (!live[i]) continue;
        if (n == "__ftl_jit_state") h.state = u32(glob_at[i]);
        if (n == "environ") h.environ_at = u32(glob_at[i]);
        if (n == "__ftl_envp") h.envp_at = u32(glob_at[i]);
    }
    if (h.state == FtlcJit::none) fatal("internal: the runtime's __ftl_jit_state is not in the image");
    h.fns = u32(fns_at), h.n_fns = u32(m.fn_entries.size()), h.first_fn = first_fn;
    h.n_exports = u32(exports.size()), h.n_imports = u32(imports.size());
    h.n_fix32 = u32(fix32.size()), h.n_fix64 = u32(fix64.size()), h.names_size = u32(names.size());
    auto bytes = [](const auto& v) {
        return StringView(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(v[0]));
    };
    String head(sizeof h, '\0');
    head += bytes(exports), head += bytes(imports), head += bytes(fix32), head += bytes(fix64), head += names;
    head.resize(up(head.size(), 16), '\0');
    h.text = {0, u32(img.code_size)}, h.ro = {u32(ro_at), u32(ro.size())}, h.data = {u32(data_at), u32(data.size())};
    std::memcpy(head.data(), &h, sizeof h);
    write_output_file(path, {head, StringView(reinterpret_cast<const char*>(img.code), img.code_size), bytes(ro), bytes(data)},
                      false);
}

}
