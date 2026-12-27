#include <string>
namespace app { namespace { std::string quoted(const std::string& v) { return "<" + v + ">"; } }
std::string f(std::string& a) { return "x" + quoted(a) + quoted(a.substr(0, 1)); } }
int a();
int main() { std::string s = "bc"; return !(app::f(s) == "x<bc><b>" && a() == 3); }
