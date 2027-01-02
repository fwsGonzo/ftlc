// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

// Relinking a large program. Most of a link's time goes to parsing files that did not change since the last one. So a
// link puts the files that change last, and forks when it has parsed all others: the copy stays, asleep. The next link
// asks it to go on from there. A fork of the copy looks at which files changed. Nearly always it can read only the
// units at the end again, with the preprocessor as it stood before them, and parse those (take_changes). Else it does
// the whole link again, except that it parses only the files at the end, once it has seen that all before them reads
// as it did (front/checkpoint.cpp). If anything does not fit, the link runs as if there were no copy.
//
// The file that changed last is the likeliest to change next. So a link that goes on from a copy puts the files that
// changed after all others, and at its end has the copy make a second one that stands right before them: the near one.
// The next link asks that one first, and the far one if any other file changed.
//
// $XDG_RUNTIME_DIR/ftlc/<key> has the files of the last link of one command in one directory, in their order. The copies
// listen at <key>.sock and <key>.near.sock. The first link of a program only writes the file, and keeps the order of its files.

namespace {

namespace Relink {

#if defined(__linux__) && !defined(FTLC_SELF)

constexpr int idle_minutes = 60;
constexpr usize seeded = 16, remembered = 32;   // files taken as likely to change: by date at first, then as they do

struct UnitId {
    u64 id, text;   // what it is and how it is compiled; what it says
};
struct Files {
    Vec<UnitId> units;
    Vec<u64> changing;   // the last changed last
};
struct Request {
    Ftl::Hash128 compiler;
    u32 mask;
    char op;   // 'L': link, 'T': link and say why not, 'N': make a near copy, 'Q': quit
    u32 stand;   // before which unit
};

int given_argc;
char** given_argv;
String base, cwd;   // the files' path without an extension; the directory of the link
Ftl::Hash128 compiler;
bool on = false, quick = false, trace = false, known = false;
Files last, now;
usize split = 0, stand = 0;   // the first unit that can change; where a near copy can stay
bool near = false;            // this is one, or a link that goes on from it
u32 prepare = 0;              // this process becomes one, before that unit
volatile char* prepared;      // whether it is one now, for the copy that made it
u32 lines = 0;
Ftl::Hash128 tables, arguments;
Clock::time_point parse_start;
int conn = -1, real_stderr = -1;   // of a link that a copy runs
int usual_oom_score = 0;
// The link that the copy stands in.
struct Standing {
    const Options* opt;
    IncludePlan* plan;
    Vec<Unit>* units;
    const Ftl::LexResult* lx;
    Clock::time_point *t0, *t1;
};
Standing here{};
timespec started{};   // files that changed since are looked into
Unique<Ftl::ChangedUnits> read_again;
Vec<u32> sources;    // the numbers that changed units got (IncludePlan::paths): they come after those of headers

void say(const char* what) {
    if (!trace) return;
    String s = "ftlc: relink: " + String(what) + "\n";
    (void)!write(real_stderr >= 0 ? real_stderr : 2, s.data(), s.size());
}
[[noreturn]] void decline(const char* why) {
    say(why);
    _exit(0);
}

String directory() {
    const char* run = std::getenv("XDG_RUNTIME_DIR");
    String d = run && *run == '/' ? String(run) + "/ftlc" : "/tmp/ftlc-" + std::to_string(getuid());
    struct stat st;
    if (mkdir(d.c_str(), 0700) != 0 && errno != EEXIST) return {};
    bool own = lstat(d.c_str(), &st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid() && !(st.st_mode & 077);
    return own && d.size() < 64 ? d : String();
}

bool exe_stat(struct stat& st) { return stat("/proc/self/exe", &st) == 0; }

i64 proc_number(const char* file, const char* key) {
    std::FILE* f = std::fopen(file, "r");
    char line[256];
    i64 v = -1;
    while (f && v < 0 && std::fgets(line, sizeof line, f))
        if (StringView(line).starts_with(key)) v = std::strtoll(line + std::strlen(key), nullptr, 10);
    if (f) std::fclose(f);
    return v;
}
i64 memory_available() { return proc_number("/proc/meminfo", "MemAvailable:") * 1024; }
i64 memory_total() { return proc_number("/proc/meminfo", "MemTotal:") * 1024; }
i64 memory_left_free() { return memory_total() / 8; }   // the copies go when less is available
i64 memory_used() { return proc_number("/proc/self/status", "VmRSS:") * 1024; }
void set_oom_score(int n) {
    if (std::FILE* f = std::fopen("/proc/self/oom_score_adj", "w")) std::fprintf(f, "%d", n), std::fclose(f);
}

int connect_to(const String& path) {
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, path.c_str(), path.size() + 1);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd >= 0 && connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) close(fd), fd = -1;
    return fd;
}
bool send_request(int fd, char op, const int* fds, usize before = 0) {
    Request q{};
    q.op = op, q.compiler = compiler, q.stand = u32(before);
    q.mask = umask(0), umask(q.mask);
    alignas(cmsghdr) char ctl[CMSG_SPACE(3 * sizeof(int))] = {};
    iovec v{&q, sizeof q};
    msghdr m{};
    m.msg_iov = &v, m.msg_iovlen = 1;
    if (fds) {
        m.msg_control = ctl, m.msg_controllen = sizeof ctl;
        cmsghdr* c = CMSG_FIRSTHDR(&m);
        c->cmsg_level = SOL_SOCKET, c->cmsg_type = SCM_RIGHTS, c->cmsg_len = CMSG_LEN(3 * sizeof(int));
        std::memcpy(CMSG_DATA(c), fds, 3 * sizeof(int));
    }
    return sendmsg(fd, &m, MSG_NOSIGNAL) == ssize_t(sizeof q);
}
bool receive_request(int fd, Request& q, int* fds) {
    alignas(cmsghdr) char ctl[CMSG_SPACE(3 * sizeof(int))] = {};
    iovec v{&q, sizeof q};
    msghdr m{};
    m.msg_iov = &v, m.msg_iovlen = 1, m.msg_control = ctl, m.msg_controllen = sizeof ctl;
    pollfd p{fd, POLLIN, 0};
    if (poll(&p, 1, 1000) != 1 || recvmsg(fd, &m, 0) != ssize_t(sizeof q)) return false;
    cmsghdr* c = CMSG_FIRSTHDR(&m);
    bool got = c && c->cmsg_type == SCM_RIGHTS && c->cmsg_len == CMSG_LEN(3 * sizeof(int));
    if (got) std::memcpy(fds, CMSG_DATA(c), 3 * sizeof(int));
    return got || q.op == 'Q' || q.op == 'N';
}
// Asks a copy to go, and waits until its memory is free.
void retire(const String& path) {
    int fd = connect_to(path);
    if (fd < 0) return void(unlink(path.c_str()));
    char b;
    pollfd p{fd, POLLIN, 0};
    if (send_request(fd, 'Q', nullptr) && poll(&p, 1, 3000) == 1) (void)!read(fd, &b, 1);
    close(fd);
}

bool read_files(Files& f) {
    String s;
    if (!Ftl::read_regular_file(base, s) || s.size() < 32 || s.size() % 8) return false;
    Vec<u64> w(s.size() / 8);
    std::memcpy(w.data(), s.data(), s.size());
    usize nu = w[2], nc = w[3];
    if (w[0] != compiler.lo || w[1] != compiler.hi || nu > w.size() || nc > w.size() || w.size() != 4 + 2 * nu + nc) return false;
    for (usize k = 0; k < nu; ++k) f.units.push_back({w[4 + 2 * k], w[5 + 2 * k]});
    f.changing.assign(w.begin() + 4 + 2 * nu, w.end());
    return true;
}
void write_files(const Files& f) {
    Vec<u64> w{compiler.lo, compiler.hi, f.units.size(), f.changing.size()};
    for (UnitId u : f.units) w.push_back(u.id), w.push_back(u.text);
    w.insert(w.end(), f.changing.begin(), f.changing.end());
    Ftl::write_file_atomically(base, StringView(reinterpret_cast<const char*>(w.data()), w.size() * 8), false);
}

// The copy: waits for links, and forks a process for each. Returns in that process, ready to start.
void serve() {
    setsid();
    prctl(PR_SET_NAME, "ftlc-relink");
    int null = open("/dev/null", O_RDWR);
    for (int fd : {0, 1, 2}) dup2(null, fd);
    if (syscall(SYS_close_range, 3u, ~0u, 0u) != 0)
        for (int fd = 3; fd < 1024; ++fd) close(fd);
    for (int s : {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGINT, SIGTERM, SIGHUP}) signal(s, SIG_DFL);
    signal(SIGPIPE, SIG_IGN), signal(SIGCHLD, SIG_IGN);
    if (!prepare) usual_oom_score = int(proc_number("/proc/self/oom_score_adj", ""));
    set_oom_score(1000);
    prctl(PR_SET_DUMPABLE, 0);   // (a crash would hold the client up until gigabytes are written)
    if (chdir("/") != 0) _exit(0);
    String path = base + (near ? ".near.sock" : ".sock"), fresh = base + "." + std::to_string(getpid());
    sockaddr_un a{};
    a.sun_family = AF_UNIX;
    std::memcpy(a.sun_path, fresh.c_str(), fresh.size() + 1);
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct stat own, st, exe, exe_now;
    if (fd < 0 || bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(fd, 8) != 0
        || rename(fresh.c_str(), path.c_str()) != 0 || stat(path.c_str(), &own) != 0 || !exe_stat(exe)) {
        unlink(fresh.c_str());
        _exit(0);
    }
    char exe_path[4096];
    ssize_t n = readlink("/proc/self/exe", exe_path, sizeof exe_path - 1);
    exe_path[max<ssize_t>(n, 0)] = 0;
    auto current = [&] { return stat(path.c_str(), &st) == 0 && st.st_ino == own.st_ino; };
    auto quit = [&] {
        if (current()) unlink(path.c_str());
        _exit(0);
    };
    // It looks around often: others may need the memory soon.
    i64 enough = memory_left_free();
    if (prepare) *prepared = 1;
    // The process that becomes the near copy. A link that comes before it stands takes its memory and time.
    int preparing = -1;
    prepared = static_cast<volatile char*>(mmap(nullptr, 1, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    if (prepared == MAP_FAILED) _exit(0);
    auto stop_preparing = [&] {
        if (preparing < 0) return;
        if (!*prepared) syscall(SYS_pidfd_send_signal, preparing, SIGKILL, nullptr, 0);
        close(preparing), preparing = -1;
    };
    for (auto used = Clock::now();;) {
        pollfd p{fd, POLLIN, 0};
        int got = poll(&p, 1, 2000);
        if (got <= 0) {
            if (Clock::now() - used > std::chrono::minutes(quick ? 1 : idle_minutes) || !current()
                || memory_available() < enough || stat(exe_path, &exe_now) != 0 || exe_now.st_ino != exe.st_ino)
                quit();
            continue;
        }
        used = Clock::now();
        int c = accept(fd, nullptr, nullptr), fds[3] = {-1, -1, -1};
        if (c < 0) continue;
        Request q{};
        bool ok = receive_request(c, q, fds);
        if (ok && (q.op == 'Q' || !(q.compiler == compiler))) quit();
        if (ok && q.op == 'N') {
            stop_preparing();
            *prepared = 0;
            pid_t pid = q.stand > split ? fork() : -1;
            if (pid > 0) preparing = int(syscall(SYS_pidfd_open, pid, 0));
            if (pid == 0) {
                Ftl::forget_threads();
                close(fd), close(c);
                signal(SIGCHLD, SIG_DFL);
                if (chdir(cwd.c_str()) != 0) _exit(0);
                prepare = q.stand, trace = Ftl::laps_on = false;
                return;
            }
            close(c);
            continue;
        }
        if (ok) stop_preparing();
        if (ok && fork() == 0) {
            // This process waits for the one that links, and tells the client how that ended.
            close(fd);
            signal(SIGCHLD, SIG_DFL);
            pid_t pid = fork();
            if (pid == 0) {
                Ftl::forget_threads();
                signal(SIGPIPE, SIG_DFL);
                prctl(PR_SET_DUMPABLE, 1);   // (or the score is not ours to write)
                set_oom_score(usual_oom_score);
                prctl(PR_SET_DUMPABLE, 0);
                prctl(PR_SET_NAME, "ftlc");
                trace = Ftl::laps_on = q.op == 'T';
                Ftl::lap("");
                conn = c, real_stderr = fcntl(fds[2], F_DUPFD_CLOEXEC, 10);
                // It dies with the client: a hangup is a SIGIO.
                fcntl(c, F_SETFD, FD_CLOEXEC);
                fcntl(c, F_SETOWN, getpid()), fcntl(c, F_SETFL, O_ASYNC);
                pollfd up{c, 0, 0};
                String held = base + "." + std::to_string(getpid());
                int h = open(held.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
                unlink(held.c_str());
                if (poll(&up, 1, 0) != 0 || h < 0 || chdir(cwd.c_str()) != 0) _exit(0);
                dup2(fds[0], 0), dup2(fds[1], 1), dup2(h, 2);
                for (int f : {h, fds[0], fds[1], fds[2]})
                    if (f > 2) close(f);
                umask(q.mask);
                return;
            }
            for (int f : fds) close(f);
            int ws = 0;
            char end[2] = {'C', 0};
            if (pid > 0 && waitpid(pid, &ws, 0) == pid && WIFEXITED(ws)) end[0] = 'X', end[1] = char(WEXITSTATUS(ws));
            else end[1] = char(WTERMSIG(ws));
            (void)!write(c, end, 2);
            _exit(0);
        }
        for (int f : fds)
            if (f >= 0) close(f);
        close(c);
    }
}

// Finds out whether the client shows colors. What this link says waits in a file.
void dup_colors() {
    int held = fcntl(2, F_DUPFD_CLOEXEC, 10);
    dup2(real_stderr, 2);
    Ftl::diag_find_color();
    dup2(held, 2), close(held);
}

// The arguments with those in @-files, which can change while the command does not.
void expanded(int argc, char** argv) {
    Ftl::Hasher h;
    for (int k = 0; k < argc; ++k) h.field(argv[k]);
    Ftl::Hash128 is = h.finish();
    if (Ftl::relinking && !(is == arguments)) decline("an @-file has other arguments");
    arguments = is;
}

// In the process that links for a client: the driver's state, as at the start.
void start_over() {
    Ftl::front_end_cache_group(false);
    Ftl::reset_cell_diagnostics();
    Ftl::diag_ctx = {};
    Ftl::diag_capture(nullptr), Ftl::Track::recorder = nullptr, Ftl::Backend::func_code_cache = nullptr, cache_session = nullptr;
    Ftl::Types::struct_display = nullptr, Ftl::Types::enum_display = nullptr;
    Ftl::lex_options = {};
    Ftl::parse_setup = {};
    for (Vec<String>* v : {&asm_reads, &embed_deps, &embed_dirs, &link_want}) v->clear();
    dropped_members.clear(), dropped_serials.clear(), header_hashes.clear(), object_reads.clear(), units_read = 0;
    last = std::move(now), now = {}, stand = 0;
    on = true;
    Ftl::relinking = true;
    std::exit(main_on_large_stack(given_argc, given_argv));
}

bool same_file(const struct stat& a, const struct stat& b) {
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && a.st_size == b.st_size && a.st_mtim.tv_sec == b.st_mtim.tv_sec
        && a.st_mtim.tv_nsec == b.st_mtim.tv_nsec && a.st_ctim.tv_sec == b.st_ctim.tv_sec && a.st_ctim.tv_nsec == b.st_ctim.tv_nsec;
}
// 1: it may have changed since the link began, -1: it is gone.
int touched(const String& path) {
    struct stat st;
    if (stat(path.c_str(), &st) != 0) return -1;
    return max(st.st_mtim.tv_sec, st.st_ctim.tv_sec) >= started.tv_sec - 1;
}
String compiled_as(Unit& u) {
    String src = std::move(u.src), defs = std::move(u.defs), undefs = std::move(u.undefs);
    Vec<String> headers = std::move(u.headers);
    u.src.clear(), u.defs.clear(), u.undefs.clear(), u.headers.clear();
    String s = serialize_unit(u);
    u.src = std::move(src), u.defs = std::move(defs), u.undefs = std::move(undefs), u.headers = std::move(headers);
    return s;
}

u64 text_of(const Unit& u) {
    Ftl::Hasher text;
    text.field(u.src);
    for (const String& h : u.headers) text.field(h);
    return text.finish().lo;
}

// The place of each unit: C++ before C, in each those of `changing` last, in its order.
Vec<u32> places(const Vec<Unit>& units, const Files& f) {
    UnorderedMap<u64, u32> rank;
    for (u64 id : f.changing) rank[id] = u32(rank.size()) + 1;
    Vec<u32> to(units.size());
    for (usize k = 0; k < to.size(); ++k) to[k] = u32(k);
    std::ranges::stable_sort(to, {}, [&](u32 k) {
        auto it = rank.find(f.units[k].id);
        return Pair<bool, u32>{!units[k].cxx, it == rank.end() ? 0 : it->second};
    });
    return to;
}
template <class T> void permute(Vec<T>& v, const Vec<u32>& to) {
    if (v.size() != to.size()) return;
    Vec<T> r;
    r.reserve(v.size());
    for (u32 k : to) r.push_back(std::move(v[k]));
    v.swap(r);
}

// Orders the units as the next link from the start will, with those that changed since the last link at the end.
const char* changed_last(IncludePlan& plan, Vec<Unit>& units) {
    stand = 0;
    for (usize k = split; k < units.size(); ++k) now.units[k].text = text_of(units[k]);
    Files f;
    if (!read_files(f) || f.units.size() != units.size()) return "the order of the last link's files is not known";
    UnorderedMap<u64, u64> was;
    for (UnitId u : f.units) was[u.id] = u.text;
    Vec<u64> changed;
    for (UnitId u : now.units)
        if (auto it = was.find(u.id); it == was.end()) return "the last link had other files";
        else if (it->second != u.text) changed.push_back(u.id);
    if (prepare && !changed.empty()) return "a file changed since the last link";
    now.changing = std::move(f.changing);
    erase_if(now.changing, [&](u64 id) { return contains(changed, id); });
    now.changing.insert(now.changing.end(), changed.begin(), changed.end());
    const Vec<u32> to = places(units, now);
    for (usize k = 0; k < split; ++k)
        if (to[k] != k) return "the files have another order now";
    permute(units, to), permute(now.units, to), permute(plan.units, to), permute(Ftl::load_unit_dirs, to);
    for (const Vec<u8>* v : {Ftl::unit_common, Ftl::unit_contracts, Ftl::unit_no_char8, Ftl::unit_threadsafe_statics})
        if (v) permute(const_cast<Vec<u8>&>(*v), to);
    for (usize k = split + 1; k < units.size() && !stand && !contains(changed, now.units[split].id); ++k)
        if (contains(changed, now.units[k].id)) stand = k;
    if (prepare) stand = prepare;
    return nullptr;
}

// In the process that links for a client: gives the units after the split what changed files say now.
// nullptr, or why everything has to be read again.
const char* take_changes() {
    IncludePlan& plan = *here.plan;
    Vec<Unit>& units = *here.units;
    if (cache_session) cache_session->go_on(!prepare);
    auto [argc, argv] = expand_response_files(given_argc, given_argv);
    expanded(argc, argv);

    Vec<String> headers;
    for (auto& [file, hash] : header_hashes) {
        if (!touched(file)) continue;
        if (!file_exists(file)) return "a header is gone";
        if (u64 is = Ftl::fnv1a(read_file(file.c_str())); is != hash) hash = is, headers.push_back(file), Ftl::Track::probe(file);
    }
    std::ranges::sort(headers);
    for (usize f = plan.head_lines.size(); f < plan.paths.size(); ++f)
        if (const String& path = plan.paths[f]; path != "<command line>" && !contains(sources, u32(f)) && touched(path) && !header_hashes.contains(canonical_path(path)))
            return "a header changed that no object names";
    for (const String& f : Ftl::embedded_files)
        if (touched(f)) return "an embedded file changed";
    if (!plan.files->same_absent()) return "there is a file where an #include looked for one";

    UnorderedMap<u32, u32> at;
    for (usize k = 0; k < units.size(); ++k) at[units[k].serial] = u32(k);
    Vec<u32> changed;
    bool other_names = false;
    Vec<ObjectRead> objects = object_reads;
    for (ObjectRead& r : objects) {
        struct stat st;
        if (stat(r.path.c_str(), &st) != 0) return "an object is gone";
        if (!r.thin && same_file(st, r.was)) continue;
        Ftl::Track::probe(r.path);
        Vec<Unit> now;
        read_objects(r.path.c_str(), now, r.runtime);
        if (now.size() != r.count) return "an archive has other members";
        r.was = object_reads.back().was;
        for (usize k = 0; k < now.size(); ++k) {
            const u32 serial = now[k].serial = r.first + u32(k);
            auto it = at.find(serial);
            if (it == at.end()) {
                usize d = usize(find(dropped_serials, serial) - dropped_serials.begin());
                if (d == dropped_serials.size()) return "the program has other files";
                Pair<String, String> names{std::move(now[k].defs), std::move(now[k].undefs)};
                other_names |= names != dropped_members[d];
                dropped_members[d] = std::move(names);
                continue;
            }
            Unit& u = units[it->second];
            now[k].opt_level = u.opt_level;
            if (compiled_as(now[k]) != compiled_as(u)) return "a file was compiled in another way";
            other_names |= now[k].defs != u.defs || now[k].undefs != u.undefs;
            const bool other_text = now[k].src != u.src;
            if ((other_text || now[k].headers != u.headers) && it->second < split)
                decline("a file changed that is not among those at the end");
            now[k].scan = scan_text(now[k].src, false);
            if (other_text) {
                auto isa = [](const Unit& v) {
                    return Pair{pragma_program_isa(v.src, v.isa, v.scan.pragmas), pragma_target_isa(v.src, v.isa, v.scan.pragmas)};
                };
                auto intrinsics = [](const Unit& v) {
                    return may_include_intrinsics(v.src, v.scan.includes, !v.include_dirs.empty(), v.predefs);
                };
                if (isa(now[k]) != isa(u) || intrinsics(now[k]) != intrinsics(u)) return "a changed file asks for other instructions";
                changed.push_back(it->second);
            }
            u = std::move(now[k]);
        }
    }
    object_reads = std::move(objects);
    for (const Unit& u : units)
        for (const String& h : u.headers)
            if (std::ranges::binary_search(headers, h.substr(h.find(' ') + 1))
                && std::strtoull(h.c_str(), nullptr, 16) != header_hashes[h.substr(h.find(' ') + 1)])
                return "a header changed after a file with it was compiled";
    if (other_names && !dropped_members.empty()) {
        Vec<UnitSummary> all(member_order.size());
        UnorderedMap<u32, u32> place;
        for (usize k = 0; k < member_order.size(); ++k) place[member_order[k]] = u32(k);
        Vec<u8> was(all.size());
        for (const Unit& u : units) all[place[u.serial]] = {u.defs, u.undefs, u.member}, was[place[u.serial]] = 1;
        for (usize d = 0; d < dropped_members.size(); ++d)
            all[place[dropped_serials[d]]] = {dropped_members[d].first, dropped_members[d].second, true};
        if (wanted_units(all) != was) return "the program takes other members of archives";
    }

    if (!here.lx->spliced.empty()) plan.text_moved = here.lx->spliced;
    const usize late = plan.late_files.size();
    for (const String& h : headers) {
        String owned;
        StringView text = read_included(h.c_str(), owned);
        if (const char* why = plan.change_header(h, text)) return why;
    }
    for (u32 k : changed)
        if (const char* why = plan.change_unit(k, units[k].src)) return why;
        else sources.push_back(plan.units[k].root);
    Vec<StringView> c_texts;
    for (usize k = late; k < plan.late_files.size(); ++k)
        if (!plan.search_cxx[plan.search_of[plan.begin.size() + k]]) c_texts.push_back(plan.late_files[k].first);
    if (const char* why = changed_last(plan, units)) return why;
    Ftl::lap("find and read the changes");
    auto lexed = Ftl::lex_changed_units(c_texts, prepare, decline);
    (void)read_again.release();   // (a parser has it)
    read_again = std::move(lexed);
    Ftl::lap("lex them");
    Ftl::parse_checkpoint.changed = read_again.get();
    if (prepare && !Ftl::lexer_stands(prepare)) return "the preprocessor's state was not kept";
    Ftl::parse_checkpoint.unit = prepare;
    return nullptr;
}

// In a process that becomes a near copy: it stands before the files that changed last.
bool stay_near(bool plugins) {
    if (plugins || Ftl::diag_errors() || Ftl::diag_warnings() || memory_available() < memory_used() + memory_left_free()) _exit(0);
    near = true, split = prepare;
    serve();
    prepare = 0;
    const Clock::time_point begun = Clock::now();
    dup_colors();
    if (const char* why = take_changes()) decline(why);
    if (here.opt->time_phases || here.opt->time_json) *here.t0 = begun, *here.t1 = Clock::now();
    return true;
}

// Called by the parser, before the first file that can change.
bool leave(bool plugins) {
    if (Ftl::relinking) return stay_near(plugins);
    f64 took = std::chrono::duration<f64>(Clock::now() - parse_start).count();
    if (plugins) return say("the program uses plugins: its files are not kept"), false;
    if (Ftl::diag_errors() || (took < 0.4 && !quick)) return false;
    write_files(now);
    i64 used = memory_used(), free = 0;   // beyond what the copies and a link need
    auto room = [&] { return (free = memory_available() - 2 * used - memory_left_free()) > 0; };
    if (!room()) {
        glob_t others = {};
        if (glob((directory() + "/*.sock").c_str(), 0, nullptr, &others) == 0)
            for (usize k = 0; k < others.gl_pathc; ++k) retire(others.gl_pathv[k]);
        globfree(&others);
        if (!room()) return say("not enough free memory to keep the parsed files"), false;
    }
    // All links that go on from the copy keep results of the passes here, and so does this one. (Linux makes the pages when
    // they are written.) They get no memory whose use would make the copies go.
    if (void* shared = mmap(nullptr, Ftl::IR::KeptStore::bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        shared != MAP_FAILED)
        Ftl::IR::kept_store = new Ftl::IR::KeptStore(shared, usize(min(free, memory_total() / 8)));
    std::fflush(nullptr);
    if (fork() != 0) return false;
    serve();
    const Clock::time_point begun = Clock::now();
    Ftl::relinking = true;
    dup_colors();
    const char* why = !Ftl::lexer_kept() ? "the preprocessor's state was not kept" : Ftl::diag_warnings() ? "there were warnings" : take_changes();
    if (why) {
        say(why);
        if (prepare) _exit(0);
        start_over();
    }
    if (here.opt->time_phases || here.opt->time_json) *here.t0 = begun, *here.t1 = Clock::now();
    return true;
}
// Tells the client how the link ended, which need not wait for what this process still does.
void tell(int status) {
    if (!Ftl::relinking || conn < 0) return;
    std::fflush(nullptr);
    fcntl(conn, F_SETFL, 0);
    char end[2] = {'X', char(status)};
    (void)!write(conn, end, 2);
    close(conn), conn = -1;
    if (int fd = status == 0 && stand ? connect_to(base + ".sock") : -1; fd >= 0) send_request(fd, 'N', nullptr, stand), close(fd);
}

int ended(int status) {
    if (Ftl::relinking) tell(status), std::exit(status);   // (the process has no other thread)
    return status;
}

void accept() {
    std::fflush(nullptr);
    char b[4096];
    lseek(2, 0, SEEK_SET);
    for (ssize_t n; (n = read(2, b, sizeof b)) > 0;) (void)!write(real_stderr, b, usize(n));
    dup2(real_stderr, 2);
    say(!read_again ? "went on from the kept files" : near ? "went on from the near copy, and read only the changed files"
                    : "went on from the kept files, and read only the changed ones");
    if (!prepare) write_files(now);
    if (!prepare && stand) say("a near copy is made after this link");
    (void)!write(conn, "A", 1);
}

// Has a copy do the link. -1: it does not.
int ask(const String& path, bool& accepted) {
    int fd = connect_to(path);
    if (fd < 0) return -1;
    int fds[3] = {0, 1, 2}, status = -1;
    std::fflush(nullptr);
    char b[2] = {};
    if (send_request(fd, trace ? 'T' : 'L', fds))
        while (read(fd, b, 1) == 1) {
            if (b[0] == 'A') {
                accepted = true;
                continue;
            }
            if (read(fd, b + 1, 1) != 1 || !accepted) break;
            if (b[0] == 'X') status = u8(b[1]);
            else Ftl::diag_driver_message(false, "relinking with the parsed files of the last link failed (signal "
                                                     + std::to_string(int(b[1])) + "): linking from the start");
            break;
        }
    close(fd);
    return status;
}

void given(int argc, char** argv) { given_argc = argc, given_argv = argv; }

int start(const Options& opt) {
    if (Ftl::relinking) {
        // The client has shown what there is to say about the options, and knows if there are colors.
        std::fflush(nullptr);
        dup2(real_stderr, 2);
        int h = open((base + "." + std::to_string(getpid())).c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        unlink((base + "." + std::to_string(getpid())).c_str());
        Ftl::diag_find_color();
        if (h < 0) _exit(0);
        dup2(h, 2), close(h);
        for (int s : {SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE}) signal(s, SIG_DFL);
        return -1;
    }
    const char* no = std::getenv("FTLC_NOCACHE");
    const char* mode = std::getenv("FTLC_RELINK");
    quick = mode && std::strcmp(mode, "test") == 0;
    trace = quick || (mode && std::strcmp(mode, "trace") == 0);
    Ftl::laps_on = trace && !quick;
    const char* verify = std::getenv("FTLC_CACHE_VERIFY");
    Ftl::IR::kept_trace = trace, Ftl::IR::kept_verify = verify && *verify && std::strcmp(verify, "0") != 0;
    if ((no && *no && std::strcmp(no, "0") != 0 && !quick) || !uncached_variable().empty()) return -1;
    if (opt.jit_image || opt.emit_ir || !opt.emit_function.empty() || opt.syntax_only
        || opt.preprocess || opt.assembly || opt.compile_only || opt.deps || opt.plugin_trace || !opt.facts.empty()
        || opt.pgo != Options::Pgo::None || !opt.pgo_train.empty() || opt.fix != Ftl::FixMode::Off || opt.test_crash
        || opt.inputs.empty() || opt.output == "-")
        return -1;
    for (const char* in : opt.inputs)
        if (!is_object_path(in)) return -1;
    struct stat st;
    cwd = Ftl::current_dir(), base = directory();
    if (cwd.empty() || base.empty() || !exe_stat(st)) return base.clear(), -1;
    Ftl::Hasher c, h;
    for (u64 v : {u64(st.st_dev), u64(st.st_ino), u64(st.st_size), u64(st.st_mtim.tv_sec), u64(st.st_mtim.tv_nsec)}) c.add_u64(v);
    compiler = c.finish();
    h.field(cwd);
    for (int k = 0; k < given_argc; ++k) h.field(given_argv[k]);
    Vec<StringView> vars;   // in any order
    for (char** e = environ; *e; ++e)
        for (StringView v : {"FTLC_", "SOURCE_DATE_EPOCH=", "TMPDIR=", "TZ=", "NO_COLOR=", "FORCE_COLOR="})
            if (StringView(*e).starts_with(v) && !StringView(*e).starts_with("FTLC_RELINK=")) vars.push_back(*e);
    std::ranges::sort(vars);
    for (StringView v : vars) h.field(v);
    base += "/" + h.finish().hex();
    clock_gettime(CLOCK_REALTIME, &started);
    on = true;
    bool accepted = false;
    int status = ask(base + ".near.sock", accepted);
    if (status < 0 && !accepted) status = ask(base + ".sock", accepted);
    if (status >= 0) return status;
    retire(base + ".near.sock"), retire(base + ".sock");
    known = read_files(last);
    return -1;
}

// Orders the files of the link, and decides after which of them a copy can stay.
void order(Vec<Unit>& units) {
    if (!on) return;
    UnorderedMap<u64, u32> times;
    for (Unit& u : units) {
        u64 id = Ftl::hash128(compiled_as(u)).lo;
        id += times[id]++;
        now.units.push_back({id, text_of(u)});
    }
    auto arrange = [&](const Vec<u32>& to) { permute(units, to), permute(now.units, to); };
    if (Ftl::relinking) {
        UnorderedMap<u64, u32> at;
        for (usize k = 0; k < now.units.size(); ++k) at[now.units[k].id] = u32(k);
        Vec<u32> to;
        for (UnitId u : last.units)
            if (auto it = at.find(u.id); it != at.end()) to.push_back(it->second);
        if (to.size() != units.size() || last.units.size() != units.size()) decline("the program has other files");
        arrange(to), now.changing = last.changing;
        for (usize k = 0; k < split; ++k)
            if (now.units[k].text != last.units[k].text) decline("a file changed that is not among those at the end");
        return;
    }
    if (!known || units.size() < 2) return;
    UnorderedMap<u64, u64> was;
    for (UnitId u : last.units) was[u.id] = u.text;
    Vec<u64> changed;
    for (UnitId u : now.units)
        if (auto it = was.find(u.id); it == was.end() || it->second != u.text) changed.push_back(u.id);
    Vec<u64>& c = now.changing = last.changing;
    if (changed.empty() && c.empty()) return;
    erase_if(changed, [&](u64 id) { return contains(c, id); });
    if (changed.size() > max<usize>(8, units.size() / 4)) changed.clear();   // (a header that most files read, or other options)
    if (c.empty()) {
        Vec<Pair<i64, u64>> dates;
        struct stat st;
        for (usize k = 0; k < units.size(); ++k)
            if (stat(units[k].path.c_str(), &st) == 0) dates.push_back({i64(st.st_mtim.tv_sec), now.units[k].id});
        std::ranges::stable_sort(dates, {}, &Pair<i64, u64>::first);
        usize n = min(seeded, units.size() / 8);
        for (usize k = dates.size() - min(n, dates.size()); k < dates.size(); ++k)
            if (!contains(changed, dates[k].second)) c.push_back(dates[k].second);
    }
    c.insert(c.end(), changed.begin(), changed.end());
    if (usize most = min(remembered + changed.size(), units.size() / 2); !changed.empty() && c.size() > most)
        c.erase(c.begin(), c.end() - isize(most));
    const Vec<u32> to = places(units, now);
    while (split < to.size() && !contains(c, now.units[to[split]].id)) ++split;
    if (split == to.size()) split = 0;
    arrange(to);
}

bool keeps() { return on && split && !Ftl::relinking; }

// The text of the program gets the same number of lines in each link: what follows it has the lines after those.
void place(Ftl::ProgramFiles& plan) {
    if (!on || !split) return;
    if (!Ftl::relinking) lines = plan.next_line + plan.next_line / 8 + 100000;
    if (plan.next_line > lines) decline("the changed files got much longer");
    plan.next_line = lines;
    static i64 read_at;
    if (!Ftl::relinking) read_at = i64(std::time(nullptr));
    Ftl::lex_options.kept_units = split, Ftl::lex_options.kept_time = read_at;
}

void before_parse(const Options& opt, IncludePlan& plan, const Vec<u8>& main_lines, Vec<Unit>& units, const Ftl::LexResult& lx,
                  Clock::time_point& t0, Clock::time_point& t1) {
    parse_start = Clock::now();
    here = {&opt, &plan, &units, &lx, &t0, &t1};
    if (!on || !split) return;
    if (plan.unit_lines.size() <= split) {
        if (Ftl::relinking) decline("the program is laid out differently");
        split = 0;
        return;
    }
    u32 end = plan.unit_lines[split];
    Ftl::Hasher h;
    h.add_u64(opt.isa).add_u64(u64(opt.opt_level)).add_u64(end);
    h.field(StringView(reinterpret_cast<const char*>(main_lines.data()), min<usize>(end, main_lines.size())));
    for (const auto* sets : {&plan.unit_read_sets, &plan.unit_exact_reads})
        for (usize k = 0; k < min(split, sets->size()); ++k) {
            h.add_u64((*sets)[k].size());
            for (u32 r : (*sets)[k]) h.add_u64(r);
        }
    for (usize k = 0; k < min(split, plan.unit_quoted.size()); ++k) h.add_u64(plan.unit_quoted[k]);
    for (auto [line, read] : plan.line_reads)
        if (line < end) h.add_u64(line).add_u64(read);
    for (const Ftl::LineMapEntry& e : plan.map)
        if (e.first >= lines && e.first < end) h.field(e.file).add_u64(e.first).add_u64(e.orig_line);
    Ftl::Hash128 t = h.finish();
    if (Ftl::relinking && !(t == tables)) decline("the files before the changed ones are read differently");
    tables = t;
    Ftl::parse_checkpoint.unit = split, Ftl::parse_checkpoint.line = end;
    Ftl::parse_checkpoint.leave = leave, Ftl::parse_checkpoint.accept = accept, Ftl::parse_checkpoint.decline = decline;
}

void parsed() {
    if (!on || Ftl::relinking) return;
    if (quick || std::chrono::duration<f64>(Clock::now() - parse_start).count() >= 0.4) write_files(now);
    else if (known) unlink(base.c_str());
}

#else

void given(int, char**) {}
void expanded(int, char**) {}
int start(const Options&) { return -1; }
void order(Vec<Unit>&) {}
void place(Ftl::ProgramFiles&) {}
void before_parse(const Options&, IncludePlan&, const Vec<u8>&, Vec<Unit>&, const Ftl::LexResult&, Clock::time_point&, Clock::time_point&) {}
int ended(int status) { return status; }
bool keeps() { return false; }
void tell(int) {}
void parsed() {}

#endif

}
}
