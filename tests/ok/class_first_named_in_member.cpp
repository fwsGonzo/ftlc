// `class Camera` first named in a member's declaration belongs to the namespace, whatever other Camera there is.
namespace library { class Camera { public: int v = 3; }; }
namespace before {
class Sun { public: int get(const class Camera&) const; };
class Camera : public library::Camera { public: int w = 4; };
int Sun::get(const Camera& c) const { return c.w; }
}
namespace after {
class Moon { public: int get(const class Lens&) const; struct Part { int of(struct Glass*); }; };
}
namespace library { class Lens { public: int v = 5; }; struct Glass {}; }
namespace after {
class Lens : public library::Lens { public: int w = 6; };
struct Glass { int g = 7; };
}
using namespace library;
namespace after {
int Moon::get(const Lens& c) const { return c.w; }
int Moon::Part::of(Glass* p) { return p->g; }
}
int main() {
    after::Glass g;
    return !(before::Sun{}.get(before::Camera{}) == 4 && after::Moon{}.get(after::Lens{}) == 6 && after::Moon::Part{}.of(&g) == 7);
}
