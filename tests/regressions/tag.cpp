namespace detail {
struct Item {
    int n;
};
const Item* convert(const void* p) { return static_cast<const Item*>(p); }
} // namespace detail
using namespace detail;
int read(const void* Item) {
    const struct Item* const p = convert(Item);
    return p->n;
}
int main() {
    Item x{7};
    return read(&x) != 7;
}
