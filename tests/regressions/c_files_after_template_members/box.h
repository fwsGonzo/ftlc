#pragma once
#include <concepts>
#include <memory>
namespace box {
struct Parts { int n = 0; };
template <int W> struct Box {
    const Parts& parts() const;
    Parts& parts();
    std::unique_ptr<Parts> p;
};
#ifndef DECLARATIONS_ONLY
template <int W> inline const Parts& Box<W>::parts() const { return *p; }
template <int W> inline Parts& Box<W>::parts() {
    if (!p) p.reset(new Parts());
    return *p;
}
#endif
}
