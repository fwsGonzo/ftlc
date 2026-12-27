// MIT License, see LICENSE
#pragma once
namespace Ftl::Backend {

// Whole-program ELF object. Keep FTLC's runtime private to avoid interposing on libc.
static void write_native_object(const char* path, const LinkImage& img, const IR::Module& m,
                                const Vec<u8>& live, const Vec<u8>& strings, const Vec<u8>& ro_glob) {
    enum : u16 { Null, Text, Rodata, Data, Tdata, Bss, TextRel, RoRel, DataRel, TlsRel, Symbols, Names, Stack, Count };
    Elf64_Shdr sh[Count] = {};
    String names(1, 0);
    auto name = [&](StringView s) {
        u32 i = u32(names.size());
        names += s;
        names += '\0';
        return i;
    };
    Vec<Elf64_Sym> symbols(1);
    for (u16 k = Text; k <= Bss; ++k) symbols.push_back({0, STT_SECTION, 0, k, 0, 0});
    // LLD calculates TPOFF32 from a TLS symbol.
    symbols[Tdata] = {name(".Lftlc_tls"), STT_TLS, 0, Tdata, 0, 0};
    symbols.push_back({name("main"), ELF64_ST_INFO(STB_GLOBAL, STT_FUNC), 0, Text, 0, 0});

    for (const auto& [fn, label] : m.host_exports) {
        if (fn->text_pos < 0) fatal("missing native export '{}'", label);
        symbols.push_back({name(label), ELF64_ST_INFO(STB_GLOBAL, STT_FUNC), 0, Text, u64(fn->text_pos), 0});
    }

    struct Address { u32 symbol; i64 offset; };
    Vec<Address> globals(live.size()), literals(strings.size());
    Vec<u8> bytes[Bss];
    Vec<Elf64_Rela> rel[Bss];
    for (u16 k = Rodata; k <= Bss; ++k) sh[k].sh_addralign = 1;
    for (usize i = 0; i < strings.size(); ++i) {
        if (!strings[i]) continue;
        const auto& s = m.strings[i];
        auto& ro = bytes[Rodata];
        literals[i] = {Rodata, i64(ro.size())};
        ro.insert(ro.end(), s.begin(), s.end());
        ro.push_back(0);
    }
    for (usize i = 0; i < live.size(); ++i) {
        if (!live[i]) continue;
        const auto& g = m.globals[i];
        if (i32(i) == img.tcb) fatal("unexpected private thread control block in native object");
        u32 k = g.tls ? Tdata : g.zero ? Bss : ro_glob[i] ? Rodata : Data;
        u64 size = k == Bss ? sh[Bss].sh_size : bytes[k].size();
        u64 off = (size + g.align - 1) & ~u64(g.align - 1);
        globals[i] = {k, i64(off)};
        sh[k].sh_addralign = max<u64>(sh[k].sh_addralign, g.align);
        if (k == Bss) sh[Bss].sh_size = off + g.size;
        else if (g.zero) bytes[k].resize(off + g.size);
        else {
            bytes[k].resize(off);
            bytes[k].insert(bytes[k].end(), g.data.begin(), g.data.end());
        }
    }
    symbols[Tdata].st_size = bytes[Tdata].size();
    const u64 slots = bytes[Rodata].size(), slots_size = u64(fn_pointer(first_fn + i64(m.fn_entries.size())) - native_fns);
    bytes[Rodata].resize(slots + slots_size, 0xCC);
    auto fix = [&](u32 k, u64 at, u32 type, Address a, i64 addend) {
        rel[k].push_back({at, (u64(a.symbol) << 32) | type, a.offset + addend});
    };
    constexpr u32 abs64 = 1, pc32 = 2, plt32 = 4, abs32 = 11, tpoff32 = 23;
    // An imported object's own global holds its address, for the code. Another global's initializer names the object.
    Vec<Address> named = globals;
    for (usize i = 0; i < live.size(); ++i) {
        if (!live[i] || !m.globals[i].imported) continue;
        named[i] = {u32(symbols.size()), 0};
        symbols.push_back({name(m.globals[i].name), ELF64_ST_INFO(STB_GLOBAL, STT_NOTYPE), 0, SHN_UNDEF, 0, 0});
        fix(globals[i].symbol, u64(globals[i].offset), abs64, named[i], 0);
    }
    for (usize i = 0; i < live.size(); ++i) {
        if (!live[i]) continue;
        for (const auto& r : m.globals[i].relocs)
            fix(globals[i].symbol, globals[i].offset + r.offset, abs64,
                r.global_index >= 0 ? named[r.global_index] : literals[r.string_index], r.addend);
    }
    // jmp rel32 in each slot; its address is known here, and so the linker sees a 32-bit absolute one.
    for (usize k = 0; k < m.fn_entries.size(); ++k) {
        const IR::Function* f = m.fn_entries[k];
        if (!f || f->text_pos < 0) fatal("internal: no entry for a function pointer in a native object");
        const i64 slot = fn_pointer(first_fn + i64(k));
        const u64 at = slots + u64(slot - native_fns);
        bytes[Rodata][at] = 0xE9;
        fix(Rodata, at + 1, abs32, {Text, f->text_pos}, -(slot + 5));
    }
    for (usize i = 0; i < live.size(); ++i)
        if (live[i] && m.globals[i].name == "__ftl_native_fns") {
            fix(Data, u64(globals[i].offset), abs64, {Rodata, i64(slots)}, 0);
            std::memcpy(bytes[Data].data() + globals[i].offset + 8, &slots_size, 8);
        }
    UnorderedMap<String, u32> imports;
    for (const Reloc& r : img.relocs) {
        switch (r.kind) {
        case RelocKind::CallRel32: case RelocKind::CallRel32Off:
            if (r.func->undefined) {
                auto it = m.host_imports.find(r.func);
                if (it == m.host_imports.end()) fatal("missing native import for '{}'", r.func->name);
                auto [pos, fresh] = imports.emplace(it->second.second, u32(symbols.size()));
                if (fresh) symbols.push_back({name(pos->first), ELF64_ST_INFO(STB_GLOBAL, STT_FUNC), 0, SHN_UNDEF, 0, 0});
                fix(Text, r.at, plt32, {pos->second, 0}, r.addend - 4);
            } else {
                i64 displacement = r.func->text_pos + r.addend - (r.at + 4);
                if (r.func->text_pos < 0 || i32(displacement) != displacement) fatal("invalid native call target");
                i32 d = i32(displacement);
                std::memcpy(img.code + r.at, &d, 4);
            }
            break;
        case RelocKind::FuncAbs32: case RelocKind::TableAbs32: {
            i64 off = r.kind == RelocKind::FuncAbs32 ? r.func->text_pos : r.func->table_pos;
            if (off < 0) fatal("unsupported function address in native object");
            fix(Text, r.at, abs32, {Text, off}, 0);
            break;
        }
        case RelocKind::TpOff32: fix(Text, r.at, tpoff32, globals[r.index], r.addend); break;
        case RelocKind::Abs32Code: fix(Text, r.at, abs32, {Text, 0}, r.addend); break;
        case RelocKind::Abs32: case RelocKind::Rel32: {
            bool pc = r.kind == RelocKind::Rel32;
            fix(Text, r.at, pc ? pc32 : abs32, r.is_string ? literals[r.index] : globals[r.index], r.addend - (pc ? 4 : 0));
            break;
        }
        default: fatal("unsupported relocation in native object");
        }
    }
    Elf64_Ehdr h = {};
    std::memcpy(h.e_ident, "\177ELF\2\1\1", 7);
    h.e_type = ET_REL; h.e_machine = EM_X86_64; h.e_version = EV_CURRENT;
    h.e_ehsize = sizeof h; h.e_shentsize = sizeof *sh; h.e_shnum = Count; h.e_shstrndx = Names;
    String out(sizeof h, 0);
    auto section = [&](u16 k, const char* label, u32 type, u64 flags, u64 align, const void* p, usize n) {
        auto& s = sh[k];
        s.sh_name = name(label); s.sh_type = type; s.sh_flags = flags; s.sh_addralign = align;
        while (out.size() % align) out.push_back(0);
        s.sh_offset = out.size(); s.sh_size = n;
        if (p && n) out.append(static_cast<const char*>(p), n);
    };
    section(Text, ".text", SHT_PROGBITS, SHF_ALLOC|SHF_EXECINSTR, img.code_align, img.code, img.code_size);
    section(Rodata, ".rodata", SHT_PROGBITS, SHF_ALLOC, sh[Rodata].sh_addralign, bytes[Rodata].data(), bytes[Rodata].size());
    section(Data, ".data", SHT_PROGBITS, SHF_ALLOC|SHF_WRITE, sh[Data].sh_addralign, bytes[Data].data(), bytes[Data].size());
    constexpr u64 tls = 0x400; // SHF_TLS
    section(Tdata, ".tdata", SHT_PROGBITS, SHF_ALLOC|SHF_WRITE|tls, sh[Tdata].sh_addralign, bytes[Tdata].data(), bytes[Tdata].size());
    section(Bss, ".bss", SHT_NOBITS, SHF_ALLOC|SHF_WRITE, sh[Bss].sh_addralign, nullptr, sh[Bss].sh_size);
    const char* labels[] = {"", ".rela.text", ".rela.rodata", ".rela.data", ".rela.tdata"};
    for (u16 k = Text; k <= Tdata; ++k) {
        u16 j = TextRel + k - Text;
        section(j, labels[k], SHT_RELA, 0, 8, rel[k].data(), rel[k].size()*sizeof(Elf64_Rela));
        sh[j].sh_link = Symbols; sh[j].sh_info = k; sh[j].sh_entsize = sizeof(Elf64_Rela);
    }
    section(Symbols, ".symtab", SHT_SYMTAB, 0, 8, symbols.data(), symbols.size()*sizeof(Elf64_Sym));
    sh[Symbols].sh_link = Names; sh[Symbols].sh_info = Bss + 1; sh[Symbols].sh_entsize = sizeof(Elf64_Sym);
    section(Stack, ".note.GNU-stack", SHT_PROGBITS, 0, 1, nullptr, 0);
    section(Names, ".strtab", SHT_STRTAB, 0, 1, nullptr, 0);
    sh[Names].sh_size = names.size();
    out += names;
    while (out.size() % 8) out.push_back(0);
    h.e_shoff = out.size();
    out.append(reinterpret_cast<const char*>(sh), sizeof sh);
    std::memcpy(out.data(), &h, sizeof h);
    write_output_file(path, {out}, false);
}
}
