// Only a.cpp includes <iomanip>: std::quoted is not a candidate for b.cpp's own quoted, though the argument is a std::string.
#include <iomanip>
#include <sstream>
#include <string>
int a() { std::ostringstream o; o << std::quoted(std::string("a")); return int(o.str().size()); }
