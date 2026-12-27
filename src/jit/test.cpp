// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Tests of src/jit/ftlc_jit.h: tests/jit/check.sh builds and runs it.
//   test calls <ftlc> <image>                      calls, errors and refusals, through both kinds of Compiler
//   test soak <ftlc> <image> <compiles> <files>    in-process compiles against fresh processes, with busy host threads
//   test many <ftlc> <image> <compiles> <files>    the same from four threads at once
#include "jit/ftlc_jit.h"

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <sys/time.h>
#include <thread>

using FtlcJit::Compiler;
using FtlcJit::Module;
using FtlcJit::Options;
using FtlcJit::Result;

namespace {

int failed, passed;
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)
bool check(bool ok, const char* what, int line) {
    ++(ok ? passed : failed);
    if (!ok) std::printf("test.cpp:%d: %s\n", line, what), std::fflush(stdout);
    return ok;
}
bool has(const std::string& s, const char* part) {
    if (s.find(part) != std::string::npos) return true;
    std::printf("expected '%s' in: %s\n", part, s.c_str());
    return false;
}

struct Big {
    long a[5];
    double d;
};
struct Mixed {
    double x;
    int n;
};
extern "C" {
int host_add(int a, int b) { return a + b; }
Big host_big(Big b, int k) { return b.a[4] *= k, b.d += k, b; }
long double host_ld(long double x) { return x / 3; }
Mixed host_mixed(Mixed m) { return {m.x * 2, m.n + 1}; }
int host_apply(int (*f)(int), int x) { return f(x) + 1; }
int host_deeper(int (*f)(int), int x) { return f(x) + 100; }
int host_square(int x) { return x * x; }
}

const std::map<std::string, void*> host_symbols = {
    {"host_add", reinterpret_cast<void*>(&host_add)},       {"host_big", reinterpret_cast<void*>(&host_big)},
    {"host_ld", reinterpret_cast<void*>(&host_ld)},         {"host_mixed", reinterpret_cast<void*>(&host_mixed)},
    {"host_apply", reinterpret_cast<void*>(&host_apply)},   {"host_deeper", reinterpret_cast<void*>(&host_deeper)},
    {"host_square", reinterpret_cast<void*>(&host_square)},
};

std::unique_ptr<Module> build(Compiler& c, const char* source, const Options& o, int line) {
    Result r = c.compile(source, o);
    if (!check(bool(r), "compiles", line)) std::printf("%s", r.log.c_str());
    return std::move(r.module);
}
#define BUILD(...) build(c, __VA_ARGS__, __LINE__)
std::string refusal(Compiler& c, const char* source, const Options& o) {
    Result r = c.compile(source, o);
    return r ? "(it compiled)" : r.log;
}

void test_c(Compiler& c, const Options& o) {
    auto m = BUILD(R"(
        #include <stdio.h>
        #include <stdlib.h>
        #include <string.h>
        #include <errno.h>
        #include <math.h>
        struct Big { long a[5]; double d; };
        struct Mixed { double x; int n; };
        int host_add(int, int);
        struct Big host_big(struct Big, int);
        long double host_ld(long double);
        struct Mixed host_mixed(struct Mixed);
        int host_apply(int (*)(int), int);
        int counter = 5;
        static int hidden(void) { return 1; }
        int bump(void) { return counter += hidden(); }
        int add3(int a, int b, int c) { return host_add(host_add(a, b), c); }
        struct Big big(struct Big b, int k) { b.a[0]++; return host_big(b, k); }
        long double third(long double x) { return host_ld(x); }
        struct Mixed mixed(struct Mixed m) { return host_mixed(m); }
        int thrice(int x) { return 3 * x; }
        int apply(int x) { return host_apply(thrice, x); }
        int call(int (*f)(int), int x) { return f(x); }
        int (*give(void))(int) { return thrice; }
        struct Table { int (*f)(int); } table = {thrice};
        struct Table* get_table(void) { return &table; }
        double many(int a, float b, long c, double d, int e, int f, int g, int h, float i, char j) {
            return a + b + c + d + e + f + g + h + i + j;
        }
        char* text(int n) { char* s = malloc(64); snprintf(s, 64, "n=%d %.3f", n, sqrt(n)); return s; }
        int missing_file(void) { FILE* f = fopen("/nonexistent/file", "r"); return f ? 0 : errno; }
        unsigned char low(unsigned char x) { return x + 1; }
        _Bool truth(int x) { return x; }
        int sum(int n, ...) { return n; }
        int main(void) { return 42; }
    )", o);
    if (!m) return;
    CHECK(m->get<int()>("bump")() == 6 && m->get<int()>("bump")() == 7);
    CHECK(m->get<int(int, int, int)>("add3")(1, 2, 3) == 6);
    Big b = m->get<Big(Big, int)>("big")({{1, 2, 3, 4, 5}, 0.5}, 7);
    CHECK(b.a[0] == 2 && b.a[4] == 35 && b.d == 7.5);
    CHECK(m->get<long double(long double)>("third")(1.0L) == 1.0L / 3);
    Mixed x = m->get<Mixed(Mixed)>("mixed")({1.5, 4});
    CHECK(x.x == 3 && x.n == 5);
    CHECK(m->get<int(int)>("apply")(5) == 16);
    CHECK(m->get<int(int (*)(int), int)>("call")(host_square, 9) == 81);
    CHECK(m->get<int (*())(int)>("give")()(4) == 12);
    CHECK(m->get<int(int (*)(int), int)>("call")(m->get<int(int)>("thrice"), 4) == 12);
    struct Table {
        int (*f)(int);
    };
    CHECK(m->pointer(m->get<Table*()>("get_table")()->f)(6) == 18);
    CHECK(m->pointer(&host_square) == &host_square);
    CHECK(m->get<double(int, float, long, double, int, int, int, int, float, char)>("many")(1, 2, 3, 4, 5, 6, 7, 8, 9, 10) == 55);
    CHECK(std::string(m->get<char*(int)>("text")(16)) == "n=16 4.000");
    errno = 77;
    CHECK(m->get<int()>("missing_file")() == ENOENT && errno == 77);
    CHECK(m->get<unsigned(unsigned)>("low")(0xABCDEF05u) % 256 == 6);
    CHECK(m->get<bool(int)>("truth")(256));
    CHECK(m->get<int()>("main")() == 42);
    CHECK(!m->find("hidden") && has(m->why("hidden"), "no function 'hidden'"));
    CHECK(!m->find("sum") && has(m->why("sum"), "cannot call 'sum'"));
    CHECK(!m->find("malloc") && !m->find("__ftl_jit_syscall"));
    CHECK(m->take_error().empty());
}

void test_cxx(Compiler& c, const Options& o) {
    char path[] = "/tmp/ftlc-jit-test-XXXXXX";
    int fd = mkstemp(path);
    if (!CHECK(fd >= 0)) return;
    close(fd);
    auto m = BUILD(R"(
        #include <algorithm>
        #include <cstdio>
        #include <cstdlib>
        #include <functional>
        #include <map>
        #include <memory>
        #include <stdexcept>
        #include <string>
        #include <vector>
        extern "C" int host_apply(int (*)(int), int);
        extern "C" int host_deeper(int (*)(int), int);
        namespace {
        std::string log_path;
        void note(const char* s) { if (std::FILE* f = std::fopen(log_path.c_str(), "a")) std::fputs(s, f), std::fclose(f); }
        struct Noted { std::string s; ~Noted() { note(s.c_str()); } } noted{"static;"};
        std::map<std::string, std::vector<int>> index = [] {
            std::map<std::string, std::vector<int>> m;
            for (int i = 0; i < 1000; ++i) m[std::to_string(i % 10)].push_back(i);
            return m;
        }();
        thread_local int own = 3;
        }
        extern "C" {
        void set_log(const char* p) { log_path = p; std::atexit([] { note("atexit;"); }); }
        int entry(int k, int i) { return index.at(std::to_string(k)).at(i); }
        int guarded(int k, int i) { try { return entry(k, i); } catch (const std::exception&) { return -1; } }
        int throws(int x) { Noted n{"unwound;"}; if (x > 0) throw std::runtime_error("x is " + std::to_string(x)); return x; }
        int throws_int(int x) { throw x; }
        double throws_late(double x) { std::vector<int> v(3); return v.at(int(x)) + 0.5; }
        int nested(int x) { return host_deeper([](int y) { return throws(y); }, x); }
        int in_handler(int x) {
            try { throw std::logic_error("outer"); }
            catch (const std::exception& e) {
                int got = host_deeper([](int y) { try { throw y; } catch (int z) { return z + 1; } }, x);
                return std::string(e.what()) == "outer" ? got : -1;
            }
        }
        int tls() { return ++own; }
        }
        namespace shapes { long area(long w, long h) { return w * h; } }
        int plain(int x) { std::function<int(int)> f = [x](int y) { return x * y; }; return f(10); }
        int twice(int x) { return 2 * x; }
        double twice(double x) { return 2 * x; }
        std::string returns_string() { return "s"; }
        void takes_string(std::string) {}
        template <class T> T made(T x) { return x; }
        template int made(int);
        std::vector<int>* make(int n) { return new std::vector<int>(n, 2); }
        int total(const std::vector<int>& v) { int s = 0; for (int x : v) s += x; return s; }
    )", o);
    if (!m) return;
    m->get<void(const char*)>("set_log")(path);
    CHECK(m->get<int(int, int)>("entry")(3, 2) == 23 && m->take_error().empty());
    CHECK(m->get<int(int, int)>("guarded")(3, 1000) == -1 && m->take_error().empty());
    CHECK(m->get<int(int, int)>("entry")(3, 1000) == 0);
    CHECK(has(m->take_error(), "std::out_of_range") && m->take_error().empty());
    CHECK(m->get<int(int)>("throws")(5) == 0 && m->take_error() == "std::runtime_error: x is 5");
    CHECK(m->get<int(int)>("throws")(-5) == -5 && m->take_error().empty());
    CHECK(m->get<int(int)>("throws_int")(5) == 0 && has(m->take_error(), "int"));
    CHECK(m->get<double(double)>("throws_late")(2) == 0.5 && m->get<double(double)>("throws_late")(3) == 0);
    CHECK(!m->take_error().empty());
    // The exception ends in the innermost call from the host.
    CHECK(m->get<int(int)>("nested")(7) == 100 && m->take_error() == "std::runtime_error: x is 7");
    CHECK(m->get<int(int)>("in_handler")(7) == 108 && m->take_error().empty());
    for (int i = 0; i < 10000; ++i) m->get<int(int)>("throws_int")(i);
    m->take_error();
    CHECK(m->get<int()>("tls")() == 4 && m->get<int()>("tls")() == 5);
    CHECK(m->get<long(long, long)>("shapes::area")(6, 7) == 42);
    CHECK(m->get<int(int)>("plain")(4) == 40);
    CHECK(!m->find("twice") && has(m->why("twice"), "overloaded"));
    CHECK(!m->find("returns_string") && has(m->why("returns_string"), "not trivially copyable"));
    CHECK(!m->find("takes_string") && has(m->why("takes_string"), "not trivially copyable"));
    CHECK(!m->find("made"));
    CHECK(m->get<int(void*)>("total")(m->get<void*(int)>("make")(21)) == 42);
    std::ofstream(path, std::ios::trunc).close();
    m.reset();
    std::ifstream f(path);
    std::string text((std::istreambuf_iterator<char>(f)), {});
    CHECK(text == "atexit;static;");
    unlink(path);
}

void test_errors(Compiler& c, const Options& cxx) {
    Options o = cxx;
    CHECK(has(refusal(c, "int f() { return nope; }", o), "undeclared"));
    CHECK(has(refusal(c, "int f() { return nope; }", o), "error"));
    CHECK(has(refusal(c, "extern \"C\" int nope(); int f() { return nope(); }", o), "undefined reference to 'nope'"));
    CHECK(has(refusal(c, "#include <thread>\nvoid f() { std::thread([] {}).join(); }", o), "starts threads"));
    CHECK(has(refusal(c, "#include <stdexcept>\nint x = [] { throw std::runtime_error(\"early\"); return 1; }(); int f() { return x; }", o),
              "a constructor of the module threw std::runtime_error: early"));
    CHECK(has(refusal(c, "#include <no_such_header.h>\n", o), "no_such_header.h"));
    CHECK(has(refusal(c, "extern \"C\" int host_print(const char*, ...); int f() { return host_print(\"%d\", 1); }", o), "host_print"));
    CHECK(has(refusal(c, "struct S { ~S(); int x; }; extern \"C\" void host_take(S); S::~S() {} void f() { host_take(S{1}); }", o), "host_take"));
    std::string deep = "int f(int x) { return ";
    for (int i = 0; i < 200000; ++i) deep += "(x+";
    CHECK(has(refusal(c, deep.c_str(), o), "error"));
    // Options that make something else than a module.
    for (const char* flag : {"-c", "-S", "-E", "-g", "-fsyntax-only", "--native-object", "-fdlopen"}) {
        Options q = o;
        q.flags.push_back(flag);
        CHECK(has(refusal(c, "int f() { return 1; }", q), "jit-image"));
    }
    Options q = o;
    q.flags.push_back("-DVALUE=17");
    q.flags.push_back("-march=native");
    if (auto m = BUILD("extern \"C\" float f(const float* v) { float s = VALUE; for (int i = 0; i < 64; ++i) s += v[i]; return s; }", q)) {
        float v[64];
        for (float& x : v) x = 1;
        CHECK(m->get<float(const float*)>("f")(v) == 81);
    }
    q.flags.push_back("-fstack-protector-all");
    if (auto m = BUILD("#include <cstring>\nextern \"C\" int f(const char* s) { char b[32]; std::strcpy(b, s); return std::strlen(b); }", q))
        CHECK(m->get<int(const char*)>("f")("four") == 4);
    CHECK(BUILD("", o) != nullptr);
    c.resolve = [](const char* name) { return std::strcmp(name, "looked_up") ? nullptr : reinterpret_cast<void*>(&host_square); };
    if (auto m = BUILD("extern \"C\" int looked_up(int); int f(int x) { return looked_up(x); }", o))
        CHECK(m->get<int(int)>("f")(5) == 25);
    c.resolve = nullptr;
    std::string error;
    CHECK(!Module::load("not an image", {}, error) && has(error, "not a JIT image"));
    {
        FtlcJit::detail::Output out = c.compile_only("int f() { return 1; }", o);
        error.clear();
        CHECK(out.status == 0 && !Module::load(out.image.substr(0, out.image.size() - 1), {}, error) && has(error, "not complete"));
    }
}

int maps() {
    std::ifstream f("/proc/self/maps");
    int n = 0;
    for (std::string l; std::getline(f, l);) ++n;
    return n;
}
int descriptors() {
    int n = 0;
    if (DIR* d = opendir("/proc/self/fd")) {
        while (readdir(d)) ++n;
        closedir(d);
    }
    return n;
}
long resident_kb() {
    std::ifstream f("/proc/self/statm");
    long size = 0, rss = 0;
    f >> size >> rss;
    return rss * 4;
}

int calls(const char* ftlc, const char* image) {
    std::string error;
    auto helper = Compiler::helper(ftlc), inside = Compiler::in_process(image, error);
    if (!inside) return std::printf("%s", error.c_str()), 1;
    for (Compiler* c : {helper.get(), inside.get()}) {
        c->symbols = host_symbols;
        for (const char* level : {"-O0", "-O1", "-O3"}) test_c(*c, {"c", {level}}), test_cxx(*c, {"c++", {level}});
        test_errors(*c, {"c++", {"-O3"}});
    }
    CHECK(!Compiler::in_process("/nonexistent", error) && has(error, "cannot open"));
    CHECK(has(Compiler::helper("/nonexistent")->compile("").log, "cannot run"));
    // Modules leave nothing behind, and many can be loaded at a time.
    int before = maps();
    {
        std::vector<Result> kept;
        for (int i = 0; i < 50; ++i) {
            kept.push_back(inside->compile("#include <vector>\nint f(int n) { static std::vector<int> v; v.resize(n * 100000 + " + std::to_string(i) + "); return v.size(); }"));
            CHECK(kept.back() && kept.back().module->get<int(int)>("f")(1) == 100000 + i);
        }
    }
    CHECK(maps() <= before + 8);
    // Different modules run in different threads at the same time, and one may move between threads.
    std::vector<std::thread> team;
    std::vector<std::unique_ptr<Module>> own(4);
    std::atomic<int> right{0};
    auto step = [&](int t) {
        for (int i = 0; i < 2000; ++i) right += own[std::size_t(t)]->get<int(int)>("f")(i) == i + 1 + t;
        right += own[std::size_t(t)]->take_error().empty();
    };
    for (int t = 0; t < 4; ++t)
        team.emplace_back([&, t] {
            own[std::size_t(t)] = inside->compile("#include <map>\n#include <string>\n#include <stdexcept>\nstd::map<int, std::string> m;\n"
                "int f(int i) { try { m[i % 50] = std::to_string(i); throw std::runtime_error(m[i % 50]); }"
                " catch (const std::exception& e) { return std::stoi(e.what()) + 1 + " + std::to_string(t) + "; } }").module;
            if (own[std::size_t(t)]) step(t);
        });
    for (std::thread& t : team) t.join();
    if (CHECK(right == 4 * 2001)) {
        for (int t = 0; t < 4; ++t) step(t);
        CHECK(right == 8 * 2001);
    }
    return 0;
}

struct Case {
    std::string name, source;
    Options options;
};
std::vector<Case> cases(char** files) {
    std::vector<Case> all;
    for (; *files; ++files) {
        std::ifstream f(*files);
        std::stringstream s;
        s << f.rdbuf();
        std::string name = *files;
        bool c = name.size() > 2 && name.substr(name.size() - 2) == ".c";
        for (const char* level : {"-O0", "-O2", "-O3"}) all.push_back({name + " " + level, s.str(), {c ? "c" : "c++", {level}}});
        all.push_back({name + " cut", s.str().substr(0, s.str().size() * 2 / 3), {c ? "c" : "c++", {"-O1"}}});   // errors
    }
    return all;
}

std::atomic<long> alarms;

// Compiles the cases over and over inside this process, and compares each result with a fresh process's.
int soak(const char* ftlc, const char* image, int compiles, char** files, unsigned threads) {
    std::string error;
    auto helper = Compiler::helper(ftlc), inside = Compiler::in_process(image, error, threads);
    if (!inside) return std::printf("%s", error.c_str()), 1;
    std::vector<Case> all = cases(files);
    std::vector<FtlcJit::detail::Output> want(all.size());
    std::atomic<std::size_t> next{0};
    std::vector<std::thread> team;
    for (int t = 0; t < 8; ++t)
        team.emplace_back([&] {
            for (std::size_t i; (i = next++) < all.size();) want[i] = helper->compile_only(all[i].source, all[i].options);
        });
    for (std::thread& t : team) t.join();
    team.clear();
    int good = 0;
    for (const auto& w : want) good += w.status == 0;
    CHECK(good > int(all.size()) / 2 && good < int(all.size()));

    // Host threads that allocate, throw and take signals meanwhile.
    struct sigaction sa = {};
    sa.sa_handler = [](int) { ++alarms; };
    sa.sa_flags = SA_RESTART;
    sigaction(SIGALRM, &sa, nullptr);
    itimerval tick = {{0, 5000}, {0, 5000}};
    setitimer(ITIMER_REAL, &tick, nullptr);
    std::atomic<bool> stop{false};
    std::atomic<long> work{0}, wrong{0};
    std::vector<std::thread> busy;
    for (int t = 0; t < 3; ++t)
        busy.emplace_back([&, t] {
            thread_local long own = 0;
            while (!stop) {
                std::map<int, std::string> m;
                for (int i = 0; i < 200; ++i) m[i * 7919 % 211] = std::to_string(i + t);
                try {
                    if (m.at(0) != std::to_string(t)) ++wrong;
                    m.at(-1);
                } catch (const std::out_of_range&) {
                    ++own;
                }
                ++work;
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            }
            if (own == 0) ++wrong;
        });

    int warm = std::min(compiles / 2, 1000), done = 0;
    std::atomic<int> differ{0};
    auto run = [&](int count) {
        std::atomic<int> left{count};
        std::vector<std::thread> pool;
        for (unsigned t = 0; t < threads; ++t)
            pool.emplace_back([&, t] {
                std::uint64_t r = 88172645463325252u + t + std::uint64_t(done);
                while (left-- > 0) {
                    r ^= r << 13, r ^= r >> 7, r ^= r << 17;
                    std::size_t i = r % all.size();
                    auto out = inside->compile_only(all[i].source, all[i].options);
                    if ((out.status != want[i].status || out.image != want[i].image || out.log != want[i].log) && ++differ <= 5)
                        std::printf("%s: status %d, not %d; image %s, log %s\n", all[i].name.c_str(), out.status, want[i].status,
                                    out.image == want[i].image ? "same" : "DIFFERS", out.log == want[i].log ? "same" : "DIFFERS");
                }
            });
        for (std::thread& t : pool) t.join();
        done += count;
    };
    run(warm);
    int maps0 = maps(), fds0 = descriptors();
    long rss0 = resident_kb();
    auto t0 = std::chrono::steady_clock::now();
    run(compiles - warm);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    int maps1 = maps(), fds1 = descriptors();
    long rss1 = resident_kb();
    stop = true;
    for (std::thread& t : busy) t.join();
    tick = {};
    setitimer(ITIMER_REAL, &tick, nullptr);
    std::printf("%d compiles on %u threads, %d differ; %.1f ms each; mappings %d -> %d, descriptors %d -> %d, resident %ld -> %ld KB; "
                "host threads did %ld rounds, %ld wrong; %ld signals\n",
                done, threads, differ.load(), ms / (compiles - warm), maps0, maps1, fds0, fds1, rss0, rss1, work.load(), wrong.load(), alarms.load());
    CHECK(differ == 0);
    CHECK(maps1 <= maps0 + 4);
    CHECK(fds1 == fds0);
    CHECK(rss1 <= rss0 + 16384);
    CHECK(work > 0 && wrong == 0 && alarms > 0);
    return 0;
}

}

int main(int argc, char** argv) {
    std::string mode = argc > 3 ? argv[1] : "";
    int status = mode == "calls" ? calls(argv[2], argv[3])
        : mode == "soak" && argc > 5 ? soak(argv[2], argv[3], std::atoi(argv[4]), argv + 5, 1)
        : mode == "many" && argc > 5 ? soak(argv[2], argv[3], std::atoi(argv[4]), argv + 5, 4)
                                     : (std::printf("usage: test calls|soak|many <ftlc> <image> [<compiles> <files>]\n"), 2);
    if (status) return status;
    std::printf("%s: %d checks passed, %d failed\n", mode.c_str(), passed, failed);
    return failed != 0;
}
