#include "handler.h"
int main() {
    Shape* s = Handler<Shape>::from(nullptr);
    int n = s->sides();
    delete s;
    return !(n == 4 && Handler<Shape>::kind(nullptr) == 2 && Handler<Shape>{}.plain() == 3 && Handler<int>{}.plain() == 1
             && Handler<int>::kind(nullptr) == 1);
}
