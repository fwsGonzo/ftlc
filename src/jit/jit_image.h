// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// The file --emit=jit-image writes, shared by the compiler and the host's loader (ftlc_jit.h).
//
//   Header, Export[n_exports], Import[n_imports], u32 fix32[n_fix32], u32 fix64[n_fix64], names (NUL-terminated),
//   padding to 16 bytes, then the text, read-only and data sections.
//
// Every address in the file is an offset from the start of the loaded image, except the words the fixups name:
// those hold absolute addresses that are right when the image is loaded at `base`. A loader that puts the image
// elsewhere (below 2 GiB) adds the difference to each of them.
#pragma once
#include <cstdint>

namespace FtlcJit {

constexpr char image_magic[8] = {'F', 'T', 'L', 'C', 'J', 'I', 'T', '\0'};
constexpr std::uint32_t image_version = 1;
constexpr std::uint32_t none = 0xFFFFFFFF;

enum : std::uint32_t { NeedsAvx2 = 1, NeedsAvx512 = 2 };

struct Section {
    std::uint32_t at, size;
};

struct Header {
    char magic[8];
    std::uint32_t version;
    std::uint32_t header_size;
    std::uint64_t base;
    std::uint32_t mem_size;   // whole image, zeroed tail of the data included
    std::uint32_t cpu;        // Needs... bits
    Section text, ro, data;   // page-aligned; the memory after data, up to mem_size, starts as zero
    std::uint32_t init, fini; // void(): constructors; destructors, atexit functions and flushing
    std::uint32_t state;      // a State
    std::uint32_t environ_at, envp_at;   // char** variables to set, or none
    std::uint32_t fns, n_fns; // u64 addresses the host can call, by function id - first_fn; 0: not callable
    std::uint32_t first_fn;
    std::uint32_t n_exports, n_imports, n_fix32, n_fix64, names_size;
};

struct Export {
    std::uint32_t at;         // none: cannot be called from the host, `why` says why
    std::uint32_t name, why;  // offsets into names
};
struct Import {
    std::uint32_t at;         // the 8 bytes that take the function's address
    std::uint32_t name;
};

// __ftl_jit_state in src/rt/os/linux.c
struct State {
    std::int64_t (*hook)(void*, std::int64_t*);   // every system call: number and six arguments
    void* context;
    std::int64_t fns, n_fns;
    std::int64_t error;       // an exception left an exported function; `text` describes it
    char text[1000];
};

}
