#pragma once
#define NAMES_TEXT
#include "names.h"
#undef NAMES_TEXT
struct Builder {
    names::Scope scope = names::queue;
    const char* name() const;
};
