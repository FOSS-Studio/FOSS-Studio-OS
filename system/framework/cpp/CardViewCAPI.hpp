#pragma once
#include <cstdint>
extern "C" {
uint64_t cardview_create();
void cardview_set_border_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void cardview_set_radius(uint64_t handle, int32_t radius);
void cardview_set_elevation(uint64_t handle, int32_t elevation);
}
