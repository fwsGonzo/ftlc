// This file does not read beam.h, whose app::Beam is another class.
namespace app {
struct Beam { int len = 5; int b = 1; double k = 2; };
static int length(const Beam& b) { return b.len + int(b.k) + int(sizeof(struct Beam)); }
int second() { return length(Beam{}); }
}
