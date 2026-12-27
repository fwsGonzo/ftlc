#include "handler.h"
struct Square : Shape { int sides() const override { return 4; } };
template <> Shape* Handler<Shape>::from(const Shape*) { return new Square; }
template <> int Handler<Shape>::kind(const Shape*) { return 2; }
template <> int Handler<Shape>::plain() const { return 3; }
