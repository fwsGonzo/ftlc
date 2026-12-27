// An instance named while its template is only declared is made when it must be complete, not where the template is
// defined: a specialization that follows the definition counts.
template <class T> struct Box;
Box<int*>* pointer();
Box<int>* number();
int get(Box<int*>*);
int sum() { return get(pointer()); }
template <class T> struct Box { char none; };
template <class T> struct Box<T*> { T i; };
template <> struct Box<int> { int j; };
Box<int*>* pointer() { static Box<int*> x{4}; return &x; }
Box<int>* number() { static Box<int> x{5}; return &x; }
int get(Box<int*>* x) { return x->i; }

template <class... A> struct Pack;
Pack<int, char, long>* pack;
int count(Pack<int, char, long>*);
int count() { return count(pack); }
template <class... A> struct Pack { static constexpr int n = sizeof...(A); };
int count(Pack<int, char, long>* p) { return p->n; }

int main() { return sum() == 4 && number()->j == 5 && count() == 3 ? 0 : 1; }
