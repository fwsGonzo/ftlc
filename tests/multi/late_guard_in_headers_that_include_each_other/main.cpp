// Headers that include each other: a file that defines what one of them would define looks for the first value there.
int a();
int b();
int main() { return a() == 31 && b() == 35 ? 0 : 1; }
