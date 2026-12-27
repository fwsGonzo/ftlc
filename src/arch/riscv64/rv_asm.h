// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "arch/x64/att_asm.h"

namespace Ftl {

// A register by any of its names. cls: 'x' integer, 'f' floating-point, 'v' vector.
bool rv_register(StringView name, int& num, char& cls);
StringView rv_register_name(int num, char cls);

// GNU assembler text to code, as assemble_att does for x86-64. The kinds of AsmSymRef made here: 'j' a jal, or an auipc
// and jalr pair; 'h', 'l' and 's' the high 20 and low 12 bits (of an I- or S-type instruction) of an address; 'H', 'L'
// and 'S' the same of an offset from tp.
String assemble_rv(StringView text, String& out, Vec<AsmSymRef>* ext = nullptr, Vec<Pair<String, usize>>* labels = nullptr,
                   usize* align = nullptr, usize* failed_line = nullptr);

}
