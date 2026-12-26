struct Table {
    struct Unknown;
    template <class T> static Unknown entry;
};
template <class T> struct Info {
    static constexpr int id = 7;
};
template <> Info<int> Table::entry<int>;
template <class T> using Lookup = decltype(Table::entry<T>);
int main() { return Lookup<int>::id != 7; }
