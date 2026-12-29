#include <optional>
#include <memory>
#include <functional>
#include <unordered_map>
struct R { char a; long b[5]; };
template <class T> struct Box { T t; static int size() { return sizeof(Box); } };
int a();
int main() {
  std::optional<R> v = R{1, {1, 2, 3, 4, 5}}; std::unordered_map<int, R> m; m[1] = {4, {5, 6, 7, 8, 9}};
  if (a() != 12 + 3 + 6) return 1;
  if (Box<R>::size() != 48) return 2;
  if (sizeof(v) != 56) return 3;
  return v->b[4] == 5 && m[1].b[4] == 9 ? 0 : 4;
}
