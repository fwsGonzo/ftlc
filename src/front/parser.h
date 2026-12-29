// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "front/ast.h"
#include "front/lexer.h"
#include "ir/passes.h"

namespace Ftl {

Program parse(LexResult& lx, usize user_start, bool cxx);

struct ParseSetup {
    const Vec<u8>* main_lines = nullptr;
    const Vec<u8>* foreign_lines = nullptr;
    const Vec<Pair<u32, u32>>* line_reads = nullptr;
    const Vec<Pair<u32, u32>>* foreign_reads = nullptr;
    const Vec<Vec<u32>>* unit_reads = nullptr;
    const Vec<Vec<u32>>* exact_reads = nullptr;
    const Vec<u8>* unit_quoted = nullptr;   // whether each has std::quoted
    const Vec<u8>* unit_langs = nullptr;
    usize c_lib_begin = 0, c_lib_end = 0;
    bool main_optional = false;
    const Vec<String>* keep = nullptr;   // (--host-callable) what the host finds by name, if the program has it
    bool for_object = false;   // other files can use what this one defines
};
extern ParseSetup parse_setup;

struct ChangedUnits;
// A link that keeps, or goes on from, what an earlier one had parsed before the units that change. See driver/relink.cpp.
struct ParseCheckpoint {
    usize unit = 0;           // the first unit that can differ in the next link (0: none)
    u32 line = 0;             // where its text begins
    void* parser = nullptr;   // the parser that stands before that unit
    // Forks. True in a process that links again, when `changed` has the units from `unit` on.
    bool (*leave)(bool plugins) = nullptr;
    ChangedUnits* changed = nullptr;
    void (*accept)() = nullptr;
    void (*decline)(const char* why) = nullptr;   // (does not return)
};
extern ParseCheckpoint parse_checkpoint;

void report_unused_functions(const Program& prog, const UnorderedSet<const Func*>& reached);
void report_inline_notes(const Program& prog, Vec<IR::InlineNote> notes);

void set_target_vector_bytes(int bytes);
extern int target_vector_bytes;
extern u64 target_isa_bits;
inline constexpr u64 isa_lowered = u64{1} << 63;
extern u64 (*target_attr_isa)(StringView spec);

}
