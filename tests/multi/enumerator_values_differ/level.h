// NDEBUG gives Level other enumerators and values in the files: it is one type, which name() takes from either, and
// each file has the values that it read.
#pragma once
namespace g {
enum Level { Info, Error, Fatal,
#ifdef NDEBUG
    DFatal = Error,
#else
    DFatal = Fatal, Extra,
#endif
    Last = DFatal + 4
};
inline int id(Level l) { return l; }
const char* name(Level l);
}
