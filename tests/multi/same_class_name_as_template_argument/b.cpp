#include "h.hpp"
struct Reply { int kind; bool granted, success; };
static int got;
int a();
int main() { const Reply r{1, true, true}; Game::rpc<Reply>(4, &r, sizeof(r), [](int, Reply* p, size_t) { got = p->success; }); return got + a() - 4; }
