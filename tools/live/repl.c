#include "live.h"
#include <ctype.h>
#include <editline/readline.h>
#include <math.h>
#include <regex.h>
#include <stdarg.h>

static char *types, *source;
static int builtins;
static void *previous[LIMIT];
static int bank[LIMIT];
static double (*watch)(void);

static char *format(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char *s;
    if (vasprintf(&s, fmt, args) < 0) exit(1);
    va_end(args);
    return s;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) ++s;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n-1])) s[--n] = 0;
    return s;
}

static void *build(const char *body, int slot) {
    free(source);
    size_t len;
    FILE *out = open_memstream(&source, &len);
    fprintf(out, "%s\n", types);
    for (int i = 0; i < count; ++i) fprintf(out, "%s\n", symbols[i].decl);
    fprintf(out, "%s\n", body);
    fclose(out);
    return compile_cell(source, slot);
}

static int match(const char *s, const char *pattern, regmatch_t *m) {
    regex_t reg;
    if (regcomp(&reg, pattern, REG_EXTENDED)) abort();
    int ok = !regexec(&reg, s, 6, m, 0);
    regfree(&reg);
    return ok;
}

static char *part(const char *s, regmatch_t m) {
    return m.rm_so < 0 ? strdup("") : strndup(s + m.rm_so, m.rm_eo - m.rm_so);
}

#define NAME "[_a-zA-Z][_a-zA-Z0-9]*"
#define TYPE "(" NAME "([[:space:]]+" NAME ")*[[:space:]]+[*]*)"
#define STORAGE 65536

static int same_decl(const char *a, const char *b) {
    while (*a || *b) {
        while (isspace((unsigned char)*a)) ++a;
        while (isspace((unsigned char)*b)) ++b;
        if (*a != *b) return 0;
        if (!*a) break;
        ++a;
        ++b;
    }
    return 1;
}

static int eval(char *s) {
    if (!strncmp(s, ".watch ", 7)) {
        if (!strcmp(s+7, "off")) { watch = NULL; return 1; }
        char *body = format("double ftl_cell(void){return (double)(%s);}", s+7);
        void *entry = build(body, WATCH);
        free(body);
        if (!entry) return 0;
        watch = entry;
        return 1;
    }
    if (!strncmp(s, ".undo ", 6)) {
        Symbol *sym = lookup(s+6);
        if (!sym || !previous[sym-symbols]) return 0;
        int i = (int)(sym-symbols);
        void *current = sym->target;
        sym->target = previous[i];
        previous[i] = current;
        bank[i] ^= 1;
        return 1;
    }
    regmatch_t m[6];
    if (!strncmp(s, "typedef ", 8) || (!strncmp(s, "struct ", 7) && strchr(s, '{') && !strchr(s, '='))) {
        char *new_types = format("%s\n%s;", types, s);
        char *test = format("%s; double ftl_cell(void){return 0;}", s);
        void *ok = build(test, SCRATCH);
        free(test);
        if (!ok) { free(new_types); return 0; }
        free(types);
        types = new_types;
        return 1;
    }
    int fn = match(s, "^" TYPE "(" NAME ")[[:space:]]*(\\([^)]*\\))[[:space:]]*\\{", m);
    int var = !fn && match(s, "^" TYPE "(" NAME ")[[:space:]]*(\\[[0-9]+\\])?[[:space:]]*(=.*)?$", m);
    if (!fn && !var) {
        int block = *s == '{' || !strncmp(s,"for(",4) || !strncmp(s,"for ",4);
        if (match(s, "^(" NAME ")[[:space:]]*\\(", m)) {
            char *name = part(s,m[1]);
            Symbol *fn_sym = lookup(!strcmp(name, "free") ? "live_free" : name);
            if (fn_sym && !strncmp(fn_sym->decl, IMPORT "void ", strlen(IMPORT "void "))
                && fn_sym->decl[strlen(IMPORT "void ")] != '*') block = 1;
            free(name);
        }
        char *body = block ? format("double ftl_cell(void){%s;return 0;}", s)
                           : format("double ftl_cell(void){return (double)(%s);}", s);
        double (*run)(void) = build(body, SCRATCH);
        free(body);
        if (!run) return 0;
        double value = run();
        if (!block) printf("%.15g\n", value);
        return 1;
    }
    char *type = part(s,m[1]), *name = part(s,m[3]), *suffix = part(s,m[4]);
    char *decl = format("%s%s%s%s;", fn ? IMPORT : "", type, name, suffix);
    Symbol *sym = lookup(name);
    int fresh = !sym, ok = 0;
    if (sym && (sym-symbols < builtins || !same_decl(sym->decl, decl))) {
        fprintf(stderr, "keep the original declaration: %s\n", sym->decl);
        goto done;
    }
    if (!sym) {
        sym = bind_symbol(name, NULL, decl);
        if (!sym) goto done;
        if (!fn) sym->target = calloc(1, STORAGE);
    }
    char *body;
    if (fn) {
        body = format("%sftl_cell%s%s", type, suffix, s+m[4].rm_eo);
        int i = (int)(sym-symbols);
        void *entry = build(body, 2*i + (bank[i]^1));
        if (entry) {
            previous[i] = sym->target;
            bank[i] ^= 1;
            sym->target = entry;
            ok = 1;
        }
    } else {
        const char *init = m[5].rm_so < 0 ? "{0}" : s+m[5].rm_so+1;
        body = format("_Static_assert(sizeof(%s)<=65536,\"variable too large\");\n"
                      "void ftl_cell(void){%s_live_init%s = %s; "
                      "for(unsigned long i=0;i<sizeof(%s);++i)"
                      "((unsigned char*)&%s)[i]=((unsigned char*)&_live_init)[i];}",
                      name,type,suffix,init,name,name);
        void (*run)(void) = build(body,SCRATCH);
        if (run) { run(); ok = 1; }
    }
    free(body);
    if (!ok && fresh) { free(sym->decl); free(sym->target); --count; }
done:
    free(type); free(name); free(suffix); free(decl);
    return ok;
}

int main(void) {
    start_live();
    types = strdup("");
    bind_symbol("live_sqrt", sqrt, IMPORT "double live_sqrt(double);\n#define sqrt live_sqrt");
    bind_symbol("live_sin", sin, IMPORT "double live_sin(double);\n#define sin live_sin");
    bind_symbol("live_cos", cos, IMPORT "double live_cos(double);\n#define cos live_cos");
    bind_symbol("live_puts", puts, IMPORT "int live_puts(const char*);\n#define puts live_puts");
    bind_symbol("live_malloc", malloc, IMPORT "void *live_malloc(unsigned long);\n#define malloc live_malloc");
    bind_symbol("live_free", free, IMPORT "void live_free(void*);\n#define free live_free");
    builtins = count;
    int tty = isatty(0), errors = 0, depth = 0;
    char *line = NULL, *cell = strdup("");
    size_t cap = 0;
    for (;;) {
        if (tty) {
            free(line);
            line = readline(depth ? "... " : "c> ");
            if (!line) break;
            if (*line) add_history(line);
        } else if (getline(&line, &cap, stdin) < 0) break;
        char *s = trim(line);
        if (!*s || !strncmp(s,"//",2)) continue;
        if (!strcmp(s,".quit")) break;
        if (!strcmp(s,".help")) {
            puts(".defs  .source  .status  .watch EXPR  .watch off  .undo NAME  .quit");
            continue;
        }
        if (!strcmp(s,".defs")) {
            puts(types);
            for (int i=builtins;i<count;++i) printf("%p %s\n",symbols[i].target,symbols[i].decl);
            continue;
        }
        if (!strcmp(s,".source")) { if (source) puts(source); continue; }
        if (!strcmp(s,".status")) { printf("host=%d worker=%d builds=%d\n",getpid(),worker,builds); continue; }
        char *next = format("%s%s\n", cell, s);
        free(cell); cell = next;
        for (; *s; ++s) depth += (*s=='{') - (*s=='}');
        if (depth > 0) continue;
        depth = 0;
        s = trim(cell);
        if (*s && s[strlen(s)-1]==';') s[strlen(s)-1]=0;
        if (!eval(s)) { fprintf(stderr,"cell rejected\n"); ++errors; }
        else if (watch) printf("watch = %.15g\n", watch());
        *cell = 0;
    }
    return !tty && (errors || depth);
}
