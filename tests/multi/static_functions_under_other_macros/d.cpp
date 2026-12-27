namespace app { int w1(); int w2(); int w3(); }
int main() { return app::w1() + app::w2() + app::w3() != 9; }
