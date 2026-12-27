// app::Cam is declared first by forward.h: a file that reads only this header has it all the same, before library::Cam.
#pragma once
#include "library.h"
namespace app { class Cam : public library::Cam { public: void init(int); int w = 4; }; extern Cam cam; }
