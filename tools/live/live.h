// Single-threaded Apple Silicon live code host. Only compile trusted input.
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LIMIT 256
#define SCRATCH (2*LIMIT)
#define WATCH (SCRATCH+1)
#define IMPORT "__attribute__((import_module(\"live\"))) "
typedef struct {
    char name[96];
    void *target;
    char *decl;
} Symbol;

extern Symbol symbols[LIMIT];
extern int count;
extern int builds;
extern int worker;
Symbol *lookup(const char *name);
Symbol *bind_symbol(const char *name, void *target, const char *decl);
void start_live(void);
void *compile_cell(const char *source, int slot);
char *read_file(const char *path);

// One entry per named numeric leaf, also describing strided arrays of records.
typedef struct {
    char name[96];
    unsigned kind, offset, size, lanes, stride;
} LiveField;
typedef struct {
    unsigned size, align, n;
    LiveField fields[256];
} Layout;
// Optional single-site trace for an imported function.
typedef struct {
    const char *target;
    char caller[96];
    unsigned at, start, size;
} CallSite;
void *compile_record(const char *source, int slot, Layout *layout, CallSite *site);
