// std::quoted is a template: a program's own quoted(const std::string&) is the better match for a temporary.
#include <iomanip>
#include <sstream>
#include <string>
namespace app { namespace {
std::string quoted(const std::string& v) { return "<" + v + ">"; }
} std::string f(const std::string& a) { return "x" + quoted(a) + quoted(a.substr(0, 1)); } }
int main() { std::ostringstream o; o << std::quoted(std::string("a")); return !(app::f("bc") == "x<bc><b>" && o.str() == "\"a\""); }
