// The brace after "-> struct S" opens the body of the function, not of S.
struct S { int a, b; };
enum E { one = 1 };
union U { int k; };
namespace ns {
struct Q { int z; };
}
auto lambda = [](int x) -> struct S { return {x, x + 1}; };
auto function(int x) -> struct S { return {x, x + 2}; }
auto enumeration() -> enum E { return one; }
auto constant() -> const union U { return {7}; }
auto qualified() -> struct ns::Q { return {9}; }
struct M {
    auto member(int x) -> struct S { return {x, 3}; }
};
int main() {
    return lambda(1).b + function(1).b + enumeration() + constant().k + qualified().z + M().member(1).b == 25 ? 0 : 1;
}
