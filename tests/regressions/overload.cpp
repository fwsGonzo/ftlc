struct Text {
    template <class... Options> int set(int n);
    int set(double) { return 1; }
};
template <> int Text::set(int);
template <> int Text::set(int n) { return n; }
int main() { return Text{}.set(7) != 7 || Text{}.set(1.5) != 1; }
