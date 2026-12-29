#include <cstring>
int main() { char b[4]; std::memset(b, 1, sizeof b); return b[2] - 1; }
