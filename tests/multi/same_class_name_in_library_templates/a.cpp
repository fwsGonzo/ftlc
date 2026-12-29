#include <optional>
#include <memory>
#include <functional>
#include <unordered_map>
struct R { int a, b, c; };
template <class T> struct Box { T t; static int size() { return sizeof(Box); } };
int a() { std::optional<R> v = R{1, 2, 3}; std::unordered_map<int, R> m; m[1] = {4, 5, 6}; return Box<R>::size() + v->c + m[1].c; }
