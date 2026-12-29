// The namespace of this file does not hide the other file's enumerator.
namespace Starfall { int g() { return 1; } }
int sf() { return Starfall::g(); }
