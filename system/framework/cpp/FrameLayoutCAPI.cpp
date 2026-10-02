#include "FrameLayoutCAPI.hpp"
#include "FrameLayout.hpp"
extern "C" { uint64_t framelayout_create() { return reinterpret_cast<uint64_t>(new rootos::FrameLayout()); } }
