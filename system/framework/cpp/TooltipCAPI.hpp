#pragma once
#include <cstdint>
extern "C" {
uint64_t tooltip_create();
void tooltip_set_text(uint64_t handle, const char* text);
void tooltip_set_arrow_dir(uint64_t handle, int32_t dir);
}
