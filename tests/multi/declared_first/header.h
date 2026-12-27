struct InHeader { int i; char c; };
struct FromHeader : InHeader { char d; };
template <class T> struct TemplateInHeader { T i; char c; T get() const { return i; } };
struct FromTemplate : TemplateInHeader<int> { char d; };
