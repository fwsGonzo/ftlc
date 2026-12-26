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
