#include <execinfo.h>
int main() {
    void* frame;
    return backtrace(&frame, 1) != 1;
}
