#include "header.h"

template <class T> class Only { public: T i; char c; };
struct FromOnly : Only<int> { char d; };
template <class T, class U> struct Default { T i; U u; };
template <class T> struct Special { char none; };
template <class T> struct Special<T*> { T i; };
template <> struct Special<int> { int whole; };
namespace n { template <class T, int N> struct Array { T v[N]; int size() const { return N; } }; }

Only<int>* only() { static FromOnly x; x.i = 1; return &x; }
int get(Only<int>* x) { return x->i; }
Default<int, int>* with_default() { static Default<int, int> x{2, 0}; return &x; }
int get(Default<int, int>* x) { return x->i; }
Special<int*>* partial() { static Special<int*> x{3}; return &x; }
int get(Special<int*>* x) { return x->i; }
Special<int>* whole() { static Special<int> x{4}; return &x; }
int get(Special<int>* x) { return x->whole; }
n::Array<int, 3>* array() { static n::Array<int, 3> x{{1, 1, 2}}; return &x; }
int get(n::Array<int, 3>* x) { return x->size() + x->v[2]; }
InHeader* in_header() { static FromHeader x; x.i = 6; return &x; }
TemplateInHeader<int>* template_in_header() { static FromTemplate x; x.i = 7; return &x; }
