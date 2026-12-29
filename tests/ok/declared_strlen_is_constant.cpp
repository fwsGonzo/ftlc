// A program that declares strlen itself still has the builtin in constant expressions.
extern "C" unsigned long strlen(const char*) noexcept;
extern "C" int memcmp(const void*, const void*, unsigned long) noexcept;
constexpr unsigned long direct(const char* s) { return strlen(s); }
constexpr unsigned long builtin(const char* s) { return __builtin_strlen(s); }
constexpr int compared(const char* a, const char* b) { return __builtin_memcmp(a, b, 2); }
static_assert(direct("abc") == 3 && builtin("four") == 4);
static_assert(compared("abc", "abd") == 0);
int main(int argc, char** argv) { return direct(argv[0]) == 0 || argc != 1; }
