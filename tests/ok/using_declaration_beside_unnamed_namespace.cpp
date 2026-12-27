// A using-declaration's functions and those of an unnamed (or inline) namespace beside it are one overload set.
struct File { int v = 1; };
struct Field { int v = 2; };
struct Other { int v = 3; };
namespace pb {
namespace internal { bool make(const Field*); }
namespace { bool make(const File* f) { return f->v == 1; } }
inline namespace v1 { bool make(const Other* f) { return f->v == 3; } }
namespace internal { bool make(const Field* f) { return f->v == 2; } }
using internal::make;
bool file(const File* f) { return make(f); }
bool field(const Field* f) { return make(f); }
bool other(const Other* f) { return make(f); }
}
int main() {
    File a;
    Field b;
    Other c;
    return !(pb::file(&a) && pb::field(&b) && pb::other(&c));
}
