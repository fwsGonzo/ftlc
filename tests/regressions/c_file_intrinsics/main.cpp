// Only the C file includes the intrinsics' header.
extern "C" int low_byte_sum(int a, int b);
int main() { return low_byte_sum(40, 2) != 42; }
