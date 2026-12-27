#include "live.h"
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/wait.h>

extern char **environ;
enum { PAGE_BYTES = 65536 };
Symbol symbols[LIMIT];
int count, builds, worker;
static int requests;
static unsigned char *arena;
static FILE *request, *reply;
static char dir[] = "/tmp/ftlc-live.XXXXXX", input[128], output[128];

Symbol *lookup(const char *name) {
    for (int i = 0; i < count; ++i)
        if (!strcmp(symbols[i].name, name)) return &symbols[i];
    return NULL;
}

Symbol *bind_symbol(const char *name, void *target, const char *decl) {
    if (count == LIMIT || strlen(name) >= sizeof symbols[0].name) return NULL;
    Symbol *s = &symbols[count++];
    strcpy(s->name, name);
    s->target = target;
    s->decl = strdup(decl);
    return s;
}

char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *data = n >= 0 ? malloc(n + 1) : NULL;
    if (data && fread(data, 1, n, f) == (size_t)n) data[n] = 0;
    else { free(data); data = NULL; }
    fclose(f);
    return data;
}

static void stop_worker(void) {
    if (!worker) return;
    fclose(request);
    fclose(reply);
    waitpid(worker, NULL, 0);
    worker = 0;
}

static void cleanup(void) {
    stop_worker();
    unlink(input);
    unlink(output);
    rmdir(dir);
}

void start_live(void) {
    arena = mmap(NULL, (WATCH+1)*PAGE_BYTES, PROT_READ|PROT_WRITE|PROT_EXEC,
                 MAP_PRIVATE|MAP_ANON|MAP_JIT, -1, 0);
    if (arena == MAP_FAILED || !mkdtemp(dir)) { perror("live"); exit(1); }
    snprintf(input, sizeof input, "%s/cell.c", dir);
    snprintf(output, sizeof output, "%s/code", dir);
    signal(SIGPIPE, SIG_IGN);
    atexit(cleanup);
}

static void start_worker(void) {
    int in[2], out[2];
    if (pipe(in) || pipe(out)) { perror("pipe"); exit(1); }
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, out[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, in[1]);
    posix_spawn_file_actions_addclose(&actions, out[0]);
    char *ftlc = getenv("FTLC");
    char *argv[] = {ftlc ? ftlc : "ftlc", "--repl-worker", input, output, NULL};
    int rc = posix_spawnp(&worker, argv[0], &actions, NULL, argv, environ);
    if (rc) { fprintf(stderr, "%s: %s\n", argv[0], strerror(rc)); exit(1); }
    posix_spawn_file_actions_destroy(&actions);
    close(in[0]);
    close(out[1]);
    request = fdopen(in[1], "w");
    reply = fdopen(out[0], "r");
    requests = 0;
}

// Keep literals alive even if a global retains a pointer across edits.
static char *literal(const char *hex) {
    _Alignas(64) static char pool[1024*1024];
    static size_t used;
    static size_t lengths[sizeof pool / 64];
    size_t n = strcspn(hex, "\n") / 2;
    if (!n || n > sizeof pool - used) return NULL;
    char *s = pool + used;
    for (size_t i = 0; i < n; ++i)
        if (sscanf(hex + 2*i, "%2hhx", (unsigned char *)&s[i]) != 1) return NULL;
    for (size_t i = 0; i < used; i += (lengths[i/64]+63) & ~(size_t)63)
        if (lengths[i/64] == n && !memcmp(pool+i, s, n)) return pool+i;
    lengths[used/64] = n;
    used += (n+63) & ~(size_t)63;
    return s;
}

// Rewrite a local copy first. A failed link never touches the running code.
static int relocate(uint32_t *code, size_t *size, const char *line) {
    unsigned at;
    int pos;
    if (sscanf(line, "%*s %u %n", &at, &pos) != 1 || at % 4 || at >= *size) return 0;
    uint32_t *ins = code + at/4;
    size_t offset = (*size + 7) & ~(size_t)7;
    if (offset + 24 > PAGE_BYTES) return 0;
    uint32_t *stub = code + offset/4;
    void *ptr;
    if (!strncmp(line, "literal ", 8)) {
        char *hex;
        long long add = strtoll(line + pos, &hex, 10);
        ptr = literal(hex + 1);
        if (!ptr) return 0;
        ptr = (char *)ptr + add;
    } else {
        int call = !strncmp(line, "call ", 5);
        char name[96];
        long long add = 0;
        if (call) {
            if (sscanf(line+pos, "%95s", name) != 1) return 0;
        } else if (sscanf(line+pos, "%lld %95s", &add, name) != 2) return 0;
        Symbol *s = lookup(name);
        if (!s) { fprintf(stderr, "unresolved live symbol: %s\n", name); return 0; }
        if (call) {
            // BL/B to a local trampoline. Load the current function from its slot.
            *ins = (*ins & 0xfc000000) | (uint32_t)((offset-at)/4);
            stub[0] = 0x58000090; // ldr x16, .+16
            stub[1] = 0xf9400210; // ldr x16, [x16]
            stub[2] = 0xd61f0200; // br x16
            stub[3] = 0xd503201f;
            ptr = &s->target;
            memcpy(stub+4, &ptr, sizeof ptr);
            *size = offset + 24;
            return 1;
        }
        ptr = (char *)s->target + add;
    }
    // Replace ADRP with LDR literal. The following low-12 offset stays zero.
    *ins = 0x58000000 | (uint32_t)((offset-at)/4 << 5) | (*ins & 31);
    memcpy(stub, &ptr, sizeof ptr);
    *size = offset + 8;
    return 1;
}

static int metadata(Layout *layout, const char *r) {
    if (!strncmp(r,"layout ",7))
        return sscanf(r+7,"%u %u",&layout->size,&layout->align)==2 &&
               layout->size && layout->size<=16*1024*1024 && layout->align<=_Alignof(max_align_t);
    if (layout->n==sizeof layout->fields/sizeof layout->fields[0]) return 0;
    LiveField *f=&layout->fields[layout->n++];
    if (sscanf(r,"field %95s %u %u %u %u %u",f->name,&f->kind,&f->offset,&f->size,&f->lanes,&f->stride)!=6)
        return 0;
    return f->lanes && f->size && (size_t)f->offset+(size_t)(f->lanes-1)*f->stride+f->size<=layout->size;
}

void *compile_cell(const char *source, int slot) {
    return compile_record(source,slot,NULL,NULL);
}

void *compile_record(const char *source, int slot, Layout *layout, CallSite *site) {
    if (layout) memset(layout,0,sizeof *layout);
    FILE *f = fopen(input, "w");
    if (!f) return NULL;
    int failed = fputs(source, f) < 0;
    if (fclose(f) || failed) return NULL;
    if (requests >= 64) stop_worker();
    if (!worker) start_worker();
    ++requests;
    ++builds;
    fputc('\n', request);
    fflush(request);
    char *line = NULL, *records = NULL;
    size_t cap = 0, length = 0;
    FILE *log = open_memstream(&records, &length);
    int ok = 0;
    while (getline(&line, &cap, reply) >= 0) {
        if (!strcmp(line, "ok\n")) { ok = 1; break; }
        if (!strcmp(line, "error\n")) break;
        fputs(line, log);
    }
    fclose(log);
    free(line);
    if (feof(reply)) { stop_worker(); fprintf(stderr, "FTLC worker stopped\n"); }
    uint32_t code[PAGE_BYTES/4] = {0};
    size_t n = 0;
    if (ok && (f = fopen(output, "rb"))) {
        n = fread(code, 1, sizeof code, f);
        ok = n && n % 4 == 0 && feof(f);
        fclose(f);
        for (char *r = strtok(records, "\n"); ok && r; r = strtok(NULL, "\n")) {
            if (site && !strncmp(r,"call ",5)) {
                CallSite c={.target=site->target};
                char callee[96];
                if (sscanf(r,"call %u %95s %u %u %95s",&c.at,callee,&c.start,&c.size,c.caller)==5 &&
                    !strcmp(callee,c.target) && c.start<=c.at && c.at+4<=c.start+c.size && c.start+c.size<=n)
                    *site=c;
            }
            if (layout && (!strncmp(r,"layout ",7) || !strncmp(r,"field ",6))) {
                ok = metadata(layout,r);
                if (!ok) fprintf(stderr,"Unsupported live layout: %s\n",r);
            } else ok = relocate(code,&n,r);
        }
    }
    free(records);
    if (!ok || !n) return NULL;
    void *dst = arena + slot * PAGE_BYTES;
    pthread_jit_write_protect_np(0);
    memcpy(dst, code, n);
    pthread_jit_write_protect_np(1);
    sys_icache_invalidate(dst, n);
    return dst;
}
