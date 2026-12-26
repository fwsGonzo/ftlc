#include <functional>
#include <sys/socket.h>
namespace lib {
using std::bind;
}
int add(int a, int b, int c) { return a + b + c; }
template <class T> int run(T n) { return lib::bind(add, n, 2, 3)(); }
int main() { return run(1) != 6 || run(2L) != 7; }
