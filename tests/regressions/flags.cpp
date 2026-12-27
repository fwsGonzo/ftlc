// Compile with -fno-exceptions -fno-rtti.
#if defined(__EXCEPTIONS) || defined(__cpp_exceptions) || defined(__GXX_RTTI) || defined(__cpp_rtti)
#error disabled features advertised by predefined macros
#endif
#ifdef __has_feature
#if __has_feature(cxx_exceptions) || __has_feature(cxx_rtti)
#error disabled features advertised by __has_feature
#endif
#endif
int main() {}
