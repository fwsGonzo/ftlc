// The explicit instance of a class template has instances of its member classes, whose static members register something.
int count = 0;
int enter(int n) { return count += n; }
template <class T> struct Module {
    struct Part {
        inline static int done = enter(1);
        struct Inner { inline static int done = enter(10); };
    };
    inline static int done = enter(100);
};
template struct Module<int>;
int main() { return count == 111 ? 0 : 1; }
