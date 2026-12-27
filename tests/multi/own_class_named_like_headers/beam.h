#pragma once
namespace app { struct Beam { int a = 1; float w = 2; }; inline int width(const Beam& b) { return int(b.w); } }
