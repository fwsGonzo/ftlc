#include <optional>
#include <string>
#include <vector>
struct Row {
    std::optional<std::string> label;
};
struct Data {
    std::vector<Row> rows{{"x"}};
    const std::vector<Row>& items() const { return rows; }
};
template <class A, class B> bool eq(const A& a, const B& b) { return a == b; }
int main() {
    Data d;
    return !eq(*d.items().front().label, "x");
}
