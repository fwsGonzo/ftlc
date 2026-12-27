// This file has names.h without text() before builder.h asks for it; text.cpp gets both from builder.h.
#include "names.h"
#include "builder.h"
int main() { return Builder().name()[0] != 'q'; }
