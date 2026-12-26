template <class T> struct Default {
    static int id() { return sizeof(T); }
};
struct Table {
    template <class T> static Default<T> entry;
};
template <class T> using Selected = decltype(Table::entry<T>);
int main() { return Selected<int>::id() != sizeof(int); }
