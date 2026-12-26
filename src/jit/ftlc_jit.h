// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Compiles C and C++ with FTLC while the program runs, and calls the result. For x86-64 Linux programs built with any
// C++17 compiler; include this header, there is nothing to link. docs/jit.md has the rules.
//
//   std::string error;
//   auto ftlc = FtlcJit::Compiler::in_process("ftlc-jit.img", error);      // or ::helper("/usr/bin/ftlc")
//   ftlc->symbols["log_line"] = reinterpret_cast<void*>(&log_line);        // what modules may call
//   FtlcJit::Result r = ftlc->compile("extern \"C\" int twice(int x) { return 2 * x; }");
//   if (!r) puts(r.log.c_str());
//   else r.module->get<int(int)>("twice")(21);
#pragma once
#if !defined(__x86_64__) || !defined(__linux__)
#error "ftlc_jit.h: x86-64 Linux only"
#endif
#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <unistd.h>

#include "jit_image.h"

extern "C" char** environ;

namespace FtlcJit {

namespace detail {

// The system call itself: -errno on failure, and the host's errno stays as it was.
inline std::int64_t system_call(const std::int64_t* r) {
    register std::int64_t a4 __asm__("r10") = r[4];
    register std::int64_t a5 __asm__("r8") = r[5];
    register std::int64_t a6 __asm__("r9") = r[6];
    std::int64_t out;
    __asm__ volatile("syscall" : "=a"(out) : "a"(r[0]), "D"(r[1]), "S"(r[2]), "d"(r[3]), "r"(a4), "r"(a5), "r"(a6)
                     : "rcx", "r11", "memory");
    return out;
}

// The memory that code from FTLC maps, to give back when the code goes.
class Mappings {
   public:
    void add(std::uint64_t at, std::uint64_t size) {
        remove(at, size);
        ranges_[at] = pages(size);
    }
    void remove(std::uint64_t at, std::uint64_t size) {
        std::uint64_t end = at + pages(size);
        auto it = ranges_.upper_bound(at);
        if (it != ranges_.begin()) --it;
        while (it != ranges_.end() && it->first < end) {
            std::uint64_t from = it->first, to = from + it->second;
            if (to <= at) {
                ++it;
                continue;
            }
            it = ranges_.erase(it);
            if (from < at) ranges_[from] = at - from;
            if (to > end) ranges_[end] = to - end;
        }
    }
    void unmap_all() {
        for (auto [at, size] : ranges_) munmap(reinterpret_cast<void*>(at), size);
        ranges_.clear();
    }
    // Makes a memory-management call and notes what it does; false: r is another call.
    bool call(std::int64_t* r, std::int64_t& result) {
        if (r[0] != SYS_mmap && r[0] != SYS_munmap && r[0] != SYS_mremap) return false;
        result = system_call(r);
        if (result < 0 && result > -4096) return true;
        if (r[0] == SYS_mremap && !(r[4] & 4 /* MREMAP_DONTUNMAP */)) remove(std::uint64_t(r[1]), std::uint64_t(r[2]));
        if (r[0] == SYS_munmap) remove(std::uint64_t(r[1]), std::uint64_t(r[2]));
        else add(std::uint64_t(result), std::uint64_t(r[0] == SYS_mmap ? r[2] : r[3]));
        return true;
    }
    std::size_t count() const { return ranges_.size(); }

   private:
    static std::uint64_t pages(std::uint64_t n) { return (n + 4095) & ~std::uint64_t(4095); }
    std::map<std::uint64_t, std::uint64_t> ranges_;
};

// Reserves size bytes below 2 GiB, where FTLC's code has to be: its addresses are signed 32-bit numbers.
inline char* map_low(std::size_t size) {
    constexpr int flags = MAP_PRIVATE | MAP_ANONYMOUS;
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, flags | MAP_32BIT, -1, 0);
    if (p != MAP_FAILED) {
        if (reinterpret_cast<std::uint64_t>(p) + size <= 0x7FFFFFFF) return static_cast<char*>(p);
        munmap(p, size);
    }
    // (MAP_32BIT looks in the second GiB only)
    constexpr std::uint64_t step = 1 << 20;
    for (std::uint64_t at = 0x10000000; at + size <= 0x7FFFFFFF; at += step) {
        p = mmap(reinterpret_cast<void*>(at), size, PROT_READ | PROT_WRITE, flags | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == reinterpret_cast<void*>(at)) return static_cast<char*>(p);
        if (p != MAP_FAILED) munmap(p, size);
    }
    return nullptr;
}

inline std::size_t page_up(std::size_t n) { return (n + 4095) & ~std::size_t(4095); }

// An image in memory at an address of its own.
class Image {
   public:
    Image() = default;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    ~Image() {
        if (base_) munmap(base_, h_.mem_size);
    }

    bool load(const std::string& file, const std::map<std::string, void*>& symbols,
              const std::function<void*(const char*)>& resolve, std::string& error) {
        if (file.size() < sizeof h_ || std::memcmp(file.data(), image_magic, sizeof image_magic) != 0)
            return error += "not a JIT image of FTLC's\n", false;
        std::memcpy(&h_, file.data(), sizeof h_);
        if (h_.version != image_version || h_.header_size != sizeof h_)
            return error += "the JIT image is of another version of FTLC than ftlc_jit.h\n", false;
        std::size_t tables = sizeof h_ + h_.n_exports * sizeof(Export) + h_.n_imports * sizeof(Import)
            + 4 * (std::size_t(h_.n_fix32) + h_.n_fix64);
        std::size_t code = (tables + h_.names_size + 15) & ~std::size_t(15);
        if (file.size() != code + h_.text.size + h_.ro.size + h_.data.size)
            return error += "the JIT image is not complete\n", false;
        __builtin_cpu_init();
        if ((h_.cpu & NeedsAvx2) && !__builtin_cpu_supports("avx2"))
            return error += "the module needs a CPU with AVX2: compile it with -march=x86-64-v2 or less\n", false;
        if ((h_.cpu & NeedsAvx512) && !__builtin_cpu_supports("avx512vl"))
            return error += "the module needs a CPU with AVX-512\n", false;
        base_ = map_low(h_.mem_size);
        if (!base_) return error += "no room below 2 GiB for the module's " + std::to_string(h_.mem_size) + " bytes\n", false;
        const char* p = file.data() + code;
        for (const Section& s : {h_.text, h_.ro, h_.data}) std::memcpy(base_ + s.at, p, s.size), p += s.size;
        p = file.data() + sizeof h_;
        auto take = [&p](auto& v) { std::memcpy(&v, p, sizeof v), p += sizeof v; };
        const char* names = file.data() + tables;
        for (std::uint32_t k = 0; k < h_.n_exports; ++k) {
            Export x;
            take(x);
            if (x.at == none) refused_[names + x.name] = names + x.why;
            else exports_[names + x.name] = base_ + x.at;
        }
        bool found = true;
        for (std::uint32_t k = 0; k < h_.n_imports; ++k) {
            Import x;
            take(x);
            auto it = symbols.find(names + x.name);
            void* at = it != symbols.end() ? it->second : resolve ? resolve(names + x.name) : nullptr;
            if (!at) error += std::string("undefined reference to '") + (names + x.name) + "'\n", found = false;
            std::memcpy(base_ + x.at, &at, 8);
        }
        if (!found) return false;
        const std::uint64_t moved = reinterpret_cast<std::uint64_t>(base_) - h_.base;
        for (std::uint32_t k = 0; k < h_.n_fix32 + h_.n_fix64; ++k) {
            std::uint32_t at;
            take(at);
            if (k < h_.n_fix32) {
                std::uint32_t v;
                std::memcpy(&v, base_ + at, 4), v += std::uint32_t(moved), std::memcpy(base_ + at, &v, 4);
            } else {
                std::uint64_t v;
                std::memcpy(&v, base_ + at, 8), v += moved, std::memcpy(base_ + at, &v, 8);
            }
        }
        if (mprotect(base_, h_.ro.at, PROT_READ | PROT_EXEC) != 0
            || (h_.data.at > h_.ro.at && mprotect(base_ + h_.ro.at, h_.data.at - h_.ro.at, PROT_READ) != 0))
            return error += std::string("cannot make the module's code executable: ") + std::strerror(errno) + "\n", false;
        return true;
    }

    State& state() const { return *reinterpret_cast<State*>(base_ + h_.state); }
    void start(std::int64_t (*hook)(void*, std::int64_t*), void* context, char** env) const {
        State& s = state();
        s.hook = hook, s.context = context;
        s.fns = reinterpret_cast<std::int64_t>(base_ + h_.fns), s.n_fns = h_.n_fns;
        for (std::uint32_t at : {h_.environ_at, h_.envp_at})
            if (at != none) std::memcpy(base_ + at, &env, 8);
    }
    void init() const { reinterpret_cast<void (*)()>(base_ + h_.init)(); }
    void fini() const { reinterpret_cast<void (*)()>(base_ + h_.fini)(); }
    char* writable() const { return base_ + h_.data.at; }
    std::size_t writable_size() const { return h_.mem_size - h_.data.at; }
    const Header& header() const { return h_; }
    const char* base() const { return base_; }
    const std::map<std::string, void*>& exports() const { return exports_; }
    const std::map<std::string, std::string>& refused() const { return refused_; }

   private:
    char* base_ = nullptr;
    Header h_{};
    std::map<std::string, void*> exports_;
    std::map<std::string, std::string> refused_;
};

}

// A compiled program inside this one. Its functions, variables and heap last until it is destroyed.
class Module {
   public:
    ~Module() {
        if (started_) image_.fini();
        memory_.unmap_all();
    }

    // The function of that name, or null; why() then says why.
    void* find(const std::string& name) const {
        auto it = image_.exports().find(name);
        return it == image_.exports().end() ? nullptr : it->second;
    }
    template <class F>
    F* get(const std::string& name) const {
        static_assert(std::is_function_v<F>, "get<int(int)>(\"name\"): a function type");
        return reinterpret_cast<F*>(find(name));
    }
    std::string why(const std::string& name) const {
        if (find(name)) return {};
        auto it = image_.refused().find(name);
        return it == image_.refused().end() ? "the module has no function '" + name + "' with external linkage"
                                            : "the host cannot call '" + name + "': " + it->second;
    }
    const std::map<std::string, void*>& functions() const { return image_.exports(); }

    // The exception that left a function the host called since the last take_error(), as "type: what()"; or "".
    // That call returned zero, or an object with no meaning.
    std::string take_error() {
        State& s = image_.state();
        if (!s.error) return {};
        std::string text = s.text;
        s.error = 0;
        return text;
    }

    // Function pointers of the module's are small numbers. Those passed as arguments or returned are converted; use
    // this on one that the host finds in a structure or behind a pointer.
    template <class F>
    F* pointer(F* p) const {
        std::uint64_t k = reinterpret_cast<std::uint64_t>(p) - image_.header().first_fn, at;
        if (k >= image_.header().n_fns) return p;
        std::memcpy(&at, image_.base() + image_.header().fns + 8 * k, 8);
        return reinterpret_cast<F*>(at);
    }

    const char* base() const { return image_.base(); }
    std::size_t size() const { return image_.header().mem_size; }

    // Loads the bytes of a file that --emit=jit-image wrote; null: error says why.
    static std::unique_ptr<Module> load(const std::string& file, const std::map<std::string, void*>& symbols,
                                        std::string& error, const std::function<void*(const char*)>& resolve = {}) {
        std::unique_ptr<Module> m(new Module);
        if (!m->image_.load(file, symbols, resolve, error)) return nullptr;
        m->image_.start(&hook, m.get(), environ);
        m->started_ = true;
        m->image_.init();
        if (std::string e = m->take_error(); !e.empty()) {
            error += "a constructor of the module threw " + e + "\n";
            return nullptr;
        }
        return m;
    }

   private:
    Module() = default;
    static std::int64_t hook(void* self, std::int64_t* r) {
        std::int64_t result;
        return static_cast<Module*>(self)->memory_.call(r, result) ? result : detail::system_call(r);
    }
    detail::Image image_;
    detail::Mappings memory_;
    bool started_ = false;
};

struct Options {
    std::string language = "c++";                // or "c"
    std::vector<std::string> flags = {"-O3"};    // as on ftlc's command line
};

struct Result {
    std::unique_ptr<Module> module;   // null: the program has errors, or cannot be loaded
    std::string log;                  // errors and warnings
    explicit operator bool() const { return module != nullptr; }
};

namespace detail {

struct Output {
    int status = -1;
    std::string image, log;
};

inline std::vector<std::string> command(const Options& o) {
    std::vector<std::string> a{"ftlc", "--emit=jit-image", "--cache=off"};
    a.insert(a.end(), o.flags.begin(), o.flags.end());
    for (const char* s : {"-x", o.language.c_str(), "-", "-o", "/dev/stdout"}) a.emplace_back(s);
    return a;
}
inline std::vector<char*> pointers(std::vector<std::string>& a) {
    std::vector<char*> p;
    for (std::string& s : a) p.push_back(s.data());
    p.push_back(nullptr);
    return p;
}

inline std::string whole_file(int fd) {
    std::string s;
    off_t n = lseek(fd, 0, SEEK_END);
    if (n <= 0) return s;
    s.resize(std::size_t(n));
    for (std::size_t got = 0; got < s.size();) {
        ssize_t k = pread(fd, &s[got], s.size() - got, off_t(got));
        if (k < 0 && errno == EINTR) continue;
        if (k <= 0) return {};
        got += std::size_t(k);
    }
    return s;
}

// Runs the compiler as a program of its own.
inline Output run_helper(const std::string& ftlc, const std::string& source, const Options& o) {
    Output out;
    int fd[3];
    for (int& f : fd) {
        int low = memfd_create("ftlc-jit", MFD_CLOEXEC);
        // (above 2, for a host that closed its standard files: the child's go there)
        f = low < 0 ? -1 : fcntl(low, F_DUPFD_CLOEXEC, 3);
        if (low >= 0) close(low);
    }
    bool ok = fd[0] >= 0 && fd[1] >= 0 && fd[2] >= 0;
    for (std::size_t put = 0; ok && put < source.size();) {
        ssize_t k = pwrite(fd[0], source.data() + put, source.size() - put, off_t(put));
        if (k < 0 && errno == EINTR) continue;
        ok = k > 0, put += ok ? std::size_t(k) : 0;
    }
    if (!ok) {
        out.log = std::string("cannot write the source to a memory file: ") + std::strerror(errno) + "\n";
    } else {
        std::vector<std::string> args = command(o);
        posix_spawn_file_actions_t fa;
        posix_spawn_file_actions_init(&fa);
        for (int k = 0; k < 3; ++k) posix_spawn_file_actions_adddup2(&fa, fd[k], k);
        pid_t pid = -1;
        // (no environment, as in this process: the result depends on the source and the options)
        char* env[] = {nullptr};
        int e = posix_spawn(&pid, ftlc.c_str(), &fa, nullptr, pointers(args).data(), env);
        posix_spawn_file_actions_destroy(&fa);
        if (e) {
            out.log = "cannot run " + ftlc + ": " + std::strerror(e) + "\n";
        } else {
            int st = 0;
            pid_t w;
            while ((w = waitpid(pid, &st, 0)) < 0 && errno == EINTR) {}
            out.image = whole_file(fd[1]), out.log = whole_file(fd[2]);
            // (the status is lost in a host that ignores SIGCHLD; a complete image is a success then)
            out.status = w < 0 ? out.image.empty() : WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
        }
    }
    for (int f : fd)
        if (f >= 0) close(f);
    return out;
}

// Calls f(arg) on the stack that ends at top. The host's stack pointer goes to *saved, for leave_stack.
[[gnu::naked, gnu::noinline]] inline std::int64_t on_stack(void* /*top*/, std::int64_t (*)(void*), void* /*arg*/, void** /*saved*/) {
    __asm__("push %rbp\n push %rbx\n push %r12\n push %r13\n push %r14\n push %r15\n"
            "sub $8, %rsp\n stmxcsr (%rsp)\n fnstcw 4(%rsp)\n"
            "mov %rsp, (%rcx)\n mov %rcx, %rbx\n mov %rdi, %rsp\n mov %rdx, %rdi\n"
            "push $0x1f80\n ldmxcsr (%rsp)\n fninit\n pop %rax\n"
            "xor %ebp, %ebp\n call *%rsi\n"
            "mov (%rbx), %rsp\n"
            "ldmxcsr (%rsp)\n fninit\n fldcw 4(%rsp)\n add $8, %rsp\n"
            "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}
// Ends the on_stack call that saved this stack pointer: it returns status.
[[gnu::naked, gnu::noinline, noreturn]] inline void leave_stack(void* /*saved*/, std::int64_t /*status*/) {
    __asm__("mov %rdi, %rsp\n mov %rsi, %rax\n cld\n"
            "ldmxcsr (%rsp)\n fninit\n fldcw 4(%rsp)\n add $8, %rsp\n"
            "pop %r15\n pop %r14\n pop %r13\n pop %r12\n pop %rbx\n pop %rbp\n ret\n");
}

// The compiler as a JIT image inside this process: one compile at a time. Everything it asks of the system goes
// through hook(), which gives it the source as standard input, keeps what it prints, turns its exit into a return,
// and notes the memory and files it opens so that none is left after a compile.
class Resident {
   public:
    static constexpr std::size_t stack_size = std::size_t(256) << 20;

    static std::unique_ptr<Resident> load(const std::string& file, std::string& error) {
        std::unique_ptr<Resident> r(new Resident);
        if (!r->image_.load(file, {}, {}, error)) return nullptr;
        auto it = r->image_.exports().find("main");
        if (it == r->image_.exports().end()) return error += "the image is not FTLC's compiler\n", nullptr;
        r->main_ = reinterpret_cast<int (*)(int, char**)>(it->second);
        r->pristine_.assign(r->image_.writable(), r->image_.header().data.size);
        void* s = mmap(nullptr, stack_size + 4096, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_STACK, -1, 0);
        if (s == MAP_FAILED) return error += "no memory for the compiler's stack\n", nullptr;
        r->stack_ = static_cast<char*>(s);
        mprotect(r->stack_, 4096, PROT_NONE);
        return r;
    }
    ~Resident() {
        release();
        if (stack_) munmap(stack_, stack_size + 4096);
    }

    Output compile(const std::string& source, const Options& o) {
        std::vector<std::string> args = command(o);
        std::vector<char*> argv = pointers(args);
        argc_ = int(args.size()), argv_ = argv.data();
        source_ = &source, read_ = 0;
        out_ = Output();
        // The state of a program that has not run yet.
        std::memcpy(image_.writable(), pristine_.data(), pristine_.size());
        std::size_t zero = page_up(pristine_.size());
        std::memset(image_.writable() + pristine_.size(), 0, std::min(zero, image_.writable_size()) - pristine_.size());
        if (zero < image_.writable_size())
            madvise(image_.writable() + zero, image_.writable_size() - zero, MADV_DONTNEED);
        image_.start(&hook, this, nullptr);
        std::int64_t status = on_stack(stack_ + 4096 + stack_size, &run, this, &saved_);
        release();
        madvise(stack_ + 4096, stack_size - (std::size_t(1) << 20), MADV_DONTNEED);
        out_.status = int(status);
        return std::move(out_);
    }

   private:
    Resident() = default;
    static std::int64_t run(void* self) {
        auto& r = *static_cast<Resident*>(self);
        r.image_.init();
        int status = r.main_(r.argc_, r.argv_);
        r.image_.fini();
        return status;
    }
    void release() {
        memory_.unmap_all();
        for (int f : files_) close(f);
        files_.clear();
    }
    static std::int64_t hook(void* self, std::int64_t* r) { return static_cast<Resident*>(self)->call(r); }

    std::int64_t call(std::int64_t* r) {
        std::int64_t result;
        if (memory_.call(r, result)) return result;
        const std::int64_t fd = r[1];
        const bool standard = fd >= 0 && fd <= 2, own = files_.count(int(fd)) != 0;
        switch (r[0]) {
        case SYS_read:
            if (fd == 0) {
                std::size_t n = std::min(source_->size() - read_, std::size_t(r[3]));
                std::memcpy(reinterpret_cast<void*>(r[2]), source_->data() + read_, n);
                read_ += n;
                return std::int64_t(n);
            }
            return own ? detail::system_call(r) : -EBADF;
        case SYS_write:
            if (fd != 1 && fd != 2) return -EBADF;
            (fd == 1 ? out_.image : out_.log).append(reinterpret_cast<const char*>(r[2]), std::size_t(r[3]));
            return r[3];
        case SYS_writev: {
            if (fd != 1 && fd != 2) return -EBADF;
            std::int64_t n = 0;
            auto* v = reinterpret_cast<const iovec*>(r[2]);
            for (std::int64_t k = 0; k < r[3]; ++k) {
                (fd == 1 ? out_.image : out_.log).append(static_cast<const char*>(v[k].iov_base), v[k].iov_len);
                n += std::int64_t(v[k].iov_len);
            }
            return n;
        }
        case SYS_open: case SYS_openat: {
            std::int64_t& flags = r[r[0] == SYS_open ? 2 : 3];
            if ((flags & O_ACCMODE) != O_RDONLY || (flags & (O_CREAT | O_TRUNC))) return -EROFS;
            flags |= O_CLOEXEC;
            result = system_call(r);
            if (result >= 0) files_.insert(int(result));
            return result;
        }
        case SYS_close:
            if (standard) return 0;
            if (!own) return -EBADF;
            files_.erase(int(fd));
            return system_call(r);
        case SYS_fstat: case SYS_lseek: case SYS_pread64: case SYS_readv: case SYS_getdents64: case SYS_fadvise64:
            return own ? system_call(r) : standard ? -ESPIPE : -EBADF;
        case SYS_ioctl: return -ENOTTY;
        case SYS_exit: case SYS_exit_group: leave_stack(saved_, r[1] & 0xFF);
        case SYS_kill: case SYS_tkill: leave_stack(saved_, 128 + r[2]);
        case SYS_tgkill: leave_stack(saved_, 128 + r[3]);
        // The host's signals, limits and scheduling are its own.
        case SYS_rt_sigaction: case SYS_rt_sigprocmask: case SYS_sigaltstack: case SYS_setrlimit: case SYS_sched_yield:
            return 0;
        case SYS_mprotect: case SYS_madvise: case SYS_mincore:
        case SYS_stat: case SYS_lstat: case SYS_newfstatat: case SYS_statx: case SYS_access: case SYS_faccessat:
        case SYS_readlink: case SYS_readlinkat: case SYS_getcwd: case SYS_uname: case SYS_sysinfo:
        case SYS_getpid: case SYS_gettid: case SYS_getppid: case SYS_getuid: case SYS_geteuid: case SYS_getgid:
        case SYS_getegid: case SYS_clock_gettime: case SYS_clock_getres: case SYS_gettimeofday: case SYS_time:
        case SYS_getrandom: case SYS_getrlimit: case SYS_getrusage: case SYS_times: case SYS_sched_getaffinity:
        case SYS_getcpu: case SYS_futex: case SYS_nanosleep:
            return system_call(r);
        default: return -ENOSYS;
        }
    }

    Image image_;
    std::string pristine_;
    int (*main_)(int, char**) = nullptr;
    char* stack_ = nullptr;
    void* saved_ = nullptr;
    Mappings memory_;
    std::set<int> files_;
    const std::string* source_ = nullptr;
    std::size_t read_ = 0;
    int argc_ = 0;
    char** argv_ = nullptr;
    Output out_;
};

}

// Any number of threads may use one Compiler.
class Compiler {
   public:
    std::map<std::string, void*> symbols;              // functions of the host's that modules may call
    std::function<void*(const char*)> resolve;         // asked for names not in symbols, such as with dlsym

    // Runs the ftlc at path for each compile.
    static std::unique_ptr<Compiler> helper(std::string path) {
        std::unique_ptr<Compiler> c(new Compiler);
        c->path_ = std::move(path);
        return c;
    }
    // Loads the compiler from the image that src/jit/build.sh writes, and compiles in this process. Up to
    // `at_once` compiles run at the same time, each in a copy of the compiler; more wait. Null: error says why.
    static std::unique_ptr<Compiler> in_process(const std::string& image, std::string& error, unsigned at_once = 1) {
        std::unique_ptr<Compiler> c(new Compiler);
        int fd = open(image.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return error += "cannot open " + image + ": " + std::strerror(errno) + "\n", nullptr;
        c->file_ = detail::whole_file(fd);
        close(fd);
        c->unborn_ = at_once ? at_once : 1;
        auto first = detail::Resident::load(c->file_, error);
        if (!first) return nullptr;
        if (--c->unborn_ == 0) c->file_ = std::string();
        c->idle_.push_back(std::move(first));
        return c;
    }

    // The image and messages of one compile, not loaded.
    detail::Output compile_only(const std::string& source, const Options& options = {}) {
        if (!path_.empty()) return detail::run_helper(path_, source, options);
        std::string error;
        std::unique_ptr<detail::Resident> r = take(error);
        if (!r) return {-1, {}, error};
        detail::Output out = r->compile(source, options);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            idle_.push_back(std::move(r));
        }
        freed_.notify_one();
        return out;
    }

    Result compile(const std::string& source, const Options& options = {}) {
        detail::Output out = compile_only(source, options);
        Result r;
        r.log = std::move(out.log);
        if (out.status == 0) r.module = Module::load(out.image, symbols, r.log, resolve);
        else if (r.log.empty()) r.log = "the compiler failed with status " + std::to_string(out.status) + "\n";
        return r;
    }

   private:
    Compiler() = default;
    std::unique_ptr<detail::Resident> take(std::string& error) {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            if (!idle_.empty()) {
                auto r = std::move(idle_.back());
                idle_.pop_back();
                return r;
            }
            if (unborn_ > 0) {
                --unborn_, ++loading_;
                lock.unlock();
                std::string why;
                auto r = detail::Resident::load(file_, why);
                lock.lock();
                if (--loading_ == 0 && unborn_ == 0) file_ = std::string();
                if (r) return r;
                // (no room for another copy: the ones there are have to do)
                unborn_ = 0, error = why;
                continue;
            }
            freed_.wait(lock);
        }
    }

    std::string path_, file_;
    std::mutex mutex_;
    std::condition_variable freed_;
    std::vector<std::unique_ptr<detail::Resident>> idle_;
    unsigned unborn_ = 0, loading_ = 0;
};

}
