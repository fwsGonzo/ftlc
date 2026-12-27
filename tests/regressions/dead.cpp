using Callback = void (*)(int);
void missing(int);
void save(Callback f) { f(0); }
inline void forward() { save(missing); }
static int result;
void set(int n) { result = n; }
Callback volatile active = &set;
int main() {
#ifdef USE_FORWARDER
    forward();
#endif
    active(7);
    return result != 7;
}
