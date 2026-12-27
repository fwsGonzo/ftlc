// A member's default initializer may call an explicit constructor: that is no copy-initialization of the class around it.
struct Vec {
    float x = 0, y = 0;
    Vec() = default;
    explicit Vec(float s) : x(s), y(s) {}
};
struct Look { Vec shell{1.0f}, skin{2.0f}; float scale = 1.0f; };
struct Slot { Vec index{3.0f}; Look look; int n = 0; };

template <class T> T made() { T t; t = T{}; return t; }

int main() {
    Slot s[2];
    s[1].n = 5;
    s[1] = Slot{};
    return !(s[1].n == 0 && s[1].index.x == 3 && s[1].look.skin.y == 2 && made<Look>().shell.x == 1);
}
