unsigned long ticks() {
    unsigned long t;
    __asm__ volatile("mrs %0, cntvct_el0" : "=r"(t));
    return t;
}
int main() {
    auto first = ticks();
    return !first || ticks() < first;
}
