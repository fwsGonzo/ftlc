int main() {
    int value = 0;
#if __has_builtin(__builtin_nontemporal_store)
    __builtin_nontemporal_store(7, &value);
#else
    value = 7;
#endif
#if __has_builtin(__builtin_nontemporal_load)
    return __builtin_nontemporal_load(&value) != 7;
#else
    return value != 7;
#endif
}
