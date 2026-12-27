// A base that is another instance of the class's own template is dependent only if its arguments are: names from
// `Meta<int>` are found without `this->` or `typename`.
template <class T> struct Meta;
struct Base { struct Desc { int v; Desc(int s) : v(s) {} }; int kind = 4; };
template <> struct Meta<int> : Base { int k = 1; };
template <class T> struct Meta<T*> : Meta<int> {
    int s;
    Meta(Desc d = 3) : s(d.v) {}
    int sum() const { return kind + k + s; }
};
int kind = 100;
template <class T> struct Meta<T&> : Meta<T*> { int outer() const { return kind; } };
template <> struct Meta<char> : Meta<char*> {};
int main() { return !(Meta<char*>{}.sum() == 8 && Meta<char>{}.sum() == 8 && Meta<char&>{}.outer() == 100); }
