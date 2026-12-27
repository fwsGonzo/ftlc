#include "forward.h"
#include "camera.h"
int first();
int second();
int main() {
    app::Sky s;
    app::cam.init(9);
    s.render(app::cam);
    return !(s.r == 9 && first() == 1 && second() == 9);
}
