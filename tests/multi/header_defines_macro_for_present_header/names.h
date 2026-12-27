#ifndef NAMES_H
#define NAMES_H
namespace names {
enum Scope { device, queue };
#ifdef NAMES_TEXT
inline const char* text(Scope s) { return s == device ? "device" : "queue"; }
#endif
}
#endif
