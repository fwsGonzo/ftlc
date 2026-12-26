struct Box {
    template <class T> static T& ref(T& x) { return x; }
};
int main() {
    int x = 3;
    int* p = &Box::ref<int>(x);
    return p != &x;
}
