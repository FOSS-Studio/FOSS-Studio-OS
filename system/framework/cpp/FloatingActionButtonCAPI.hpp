#pragma once
#include <cstdint>
extern "C" {
uint64_t fab_create();
void fab_set_icon(uint64_t handle, const char* icon);
void fab_set_icon_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void fab_set_elevation(uint64_t handle, int32_t elevation);
typedef void (*FabClickCallback)(void* context);
void fab_set_on_click_callback(uint64_t handle, FabClickCallback callback, void* context);
}
