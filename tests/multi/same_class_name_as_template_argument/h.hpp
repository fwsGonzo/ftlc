#pragma once
#include <cstddef>
#include <functional>
template <class D> using DF = void (*)(int, D*, size_t);
struct Game {
  template <class D> static void rpc(int uid, const D* d, size_t n, DF<D> f);
  template <class D> static void rpc(int uid, const D& d, DF<D> f);
  static void rpc(int uid, void (*f)(int));
};
template <class D> inline void Game::rpc(int uid, const D* d, size_t n, DF<D> f) { f(uid, const_cast<D*>(d), n); }
template <class D> inline void Game::rpc(int uid, const D& d, DF<D> f) { rpc<D>(uid, &d, sizeof(D), f); }
