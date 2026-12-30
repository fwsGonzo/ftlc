// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#pragma once
#include "ir/ir.h"
#include "support/hash.h"

// What the first cleanup and the inliner made of each function, for the next link of the program (driver/relink.cpp).
// A result is found by a hash of all that made it: the function's code before, and what was read of other functions,
// globals and strings. So a result that is found is the one that the passes would make now.
//
// Kept code names functions, globals and strings by hashes, as their numbers and addresses differ between links.
//   uid    a function's name, and which of those with that name it is
//   facts  what passes read of a function that is not its code
//   state  after the inliner is done with it: its code, facts, and what the inliner found out about it
//   body   the hash of the code in memory, if it is known: its result need not be read again
namespace Ftl::IR {

// Memory that all processes of a program's links share. Results are only added.
class KeptStore {
   public:
    static constexpr usize bytes = usize{12} << 30, slots = usize{1} << 21;
    KeptStore(void* zeros, usize most) : most_(min(most, bytes / 2)), base_(static_cast<char*>(zeros)) {}
    // The newest result of this key, or the one before `than`. Nothing: empty.
    [[nodiscard]] StringView find(Hash128 key, StringView than = {}) const;
    void add(Hash128 key, StringView what);
    [[nodiscard]] usize used() const;

   private:
    struct Slot {
        u64 lo, hi, at, unused;
    };
    struct Entry {
        u64 before, size;
    };
    [[nodiscard]] Slot* slot(Hash128 key, bool claim) const;
    [[nodiscard]] u64* used_at() const { return reinterpret_cast<u64*>(base_); }
    [[nodiscard]] Slot* table() const { return reinterpret_cast<Slot*>(base_ + 4096); }
    static constexpr usize first = 4096 + slots * sizeof(Slot);
    usize most_;
    char* base_;
};
extern KeptStore* kept_store;
extern bool kept_verify;   // make each result again, and compare
extern bool kept_trace;    // say how many were used

struct KeptCounts {
    Atomic<u64> cleaned{0}, not_cleaned{0}, sized{0}, not_sized{0}, inlined{0}, not_inlined{0};
};
extern KeptCounts kept_counts;

// A table from hashes to where they are in a list.
class KeptNames {
   public:
    void name(Vec<u64>& hashes);                // makes them different; the list has to stay
    [[nodiscard]] u32 find(u64 hash) const;     // ~0: not there
   private:
    static constexpr usize parts = 64;
    u32* slot(u64 hash);
    Vec<u32> table_[parts];
    const Vec<u64>* hashes_ = nullptr;
};

class Kept {
   public:
    Kept(Module& m, u64 options);
    // After passes that change facts. What they are of globals must not change after the first.
    void take_facts(bool first);

    // Of the code that encode() last saw or take_body() made, with the facts of what it names; f.calls has to be right. 0: it cannot be kept.
    [[nodiscard]] u64 code_hash(const Function& f) const;
    [[nodiscard]] Hash128 key(const char* step, u64 h) const { return Hasher().add(step).add_u64(salt_).add_u64(h).finish(); }
    // The code as words, its hash in f.body. Empty: it cannot be kept.
    [[nodiscard]] StringView encode(Function& f, u64* named = nullptr);   // named: gets the hash of the code with the facts of what it names
    void put_body(u64 body, StringView code) const;
    // The code before it is freed for reuse, or left where it is: that is faster when it is not in the CPU's caches.
    [[nodiscard]] bool take_body(Function& f, u64 body, bool reuse = true);
    void take_flags(Function& f, u64 body) const;                     // what is not of its blocks: to take the body later
    [[nodiscard]] bool has_body(const Function& f, u64 body) const;   // take_body(f, body) works
    [[nodiscard]] Function* function(u64 uid) const;
    // Not if other lists name its instructions: then only its hash is of use.
    [[nodiscard]] bool can_take(const Function& f) const { return listed_.empty() || !listed_.contains(&f); }
    KeptStore& store;

   private:
    void decode(StringView code, Function& f, bool reuse);
    static void decode_flags(StringView code, Function& f);
    [[nodiscard]] bool fits(StringView code) const;
    void name_strings();
    void name_functions();
    void name_globals();
    [[nodiscard]] u64 facts_of(const Function& f, u64 uid) const;
    Module& m_;
    u64 salt_;
    u64 uid_of(Function* f);
    KeptNames by_uid_, string_at_, global_at_;
    UnorderedMap<u64, Function*> others_;   // that are only called
    mutable Mutex others_mu_;
    Vec<Function*> named_;
    Vec<u64> uids_;
    UnorderedSet<const Function*> listed_;
    Vec<u64> string_, global_, global_facts_;
};

// Reads words of a result.
struct KeptWords {
    StringView s;
    bool ok = true;
    u64 next() {
        if (s.size() < 8) return ok = false, 0;
        u64 v;
        std::memcpy(&v, s.data(), 8);
        s.remove_prefix(8);
        return v;
    }
};

}
