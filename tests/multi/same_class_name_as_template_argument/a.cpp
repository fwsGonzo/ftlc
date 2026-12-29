#include "h.hpp"
struct Reply { int kind, level, outcome; };
static int got;
int a() { const Reply r{1, 2, 3}; Game::rpc<Reply>(4, &r, sizeof r, [](int, Reply* p, size_t) { got = p->outcome; }); return got; }
