#include "SpaceCAPI.hpp"
#include "Space.hpp"
extern "C" { uint64_t space_create() { return reinterpret_cast<uint64_t>(new rootos::Space()); } }
