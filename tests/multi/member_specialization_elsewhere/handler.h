// A member specialization that is only declared here: a call must not take the template's own body, which does not even
// compile for an abstract class.
#pragma once
struct Shape {
    virtual ~Shape() = default;
    virtual int sides() const = 0;
};
template <class T> struct Handler {
    static T* make() { return new T; }
    static T* from(const T*) { return make(); }
    static int kind(const T*) { return 1; }
    int plain() const { return 1; }
};
template <> Shape* Handler<Shape>::from(const Shape*);
template <> int Handler<Shape>::kind(const Shape*);
template <> int Handler<Shape>::plain() const;
