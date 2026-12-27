// Templates that this file only declares and two.cpp defines, and a class and a template that it declares before it reads
// the header (without a guard) that defines them: they are the same in both files, whichever comes first.
template <class T> class Only;
template <class T, class U = int> struct Default;
template <class T> struct Special;
namespace n { template <class T, int N> struct Array; }
class InHeader;
template <class T> class TemplateInHeader;
#include "header.h"

Only<int>* only();
int get(Only<int>*);
Default<int>* with_default();
int get(Default<int>*);
Special<int*>* partial();
int get(Special<int*>*);
Special<int>* whole();
int get(Special<int>*);
n::Array<int, 3>* array();
int get(n::Array<int, 3>*);
InHeader* in_header();
TemplateInHeader<int>* template_in_header();
int get(InHeader* x) { return x->i; }
int get(TemplateInHeader<int>* x) { return x->get(); }

int main() {
    if (get(only()) != 1) return 1;
    if (get(with_default()) != 2) return 2;
    if (get(partial()) != 3) return 3;
    if (get(whole()) != 4) return 4;
    if (get(array()) != 5) return 5;
    if (get(in_header()) != 6) return 6;
    if (get(template_in_header()) != 7) return 7;
}
