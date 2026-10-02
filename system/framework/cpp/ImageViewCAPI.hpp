#pragma once
#include <cstdint>
extern "C" {
uint64_t imageview_create();
void imageview_set_src(uint64_t handle, const char* src);
}
