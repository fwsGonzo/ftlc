#include <string>
#include <utility>
namespace text {
std::string to_string(const std::string& s) { return s; }
template <class... T> std::string join(T&&... args) {
    using std::to_string;
    using text::to_string;
    return ("" + ... + to_string(std::forward<T>(args)));
}
} // namespace text
int main() { return text::join("abc", 2) != "abc2"; }
