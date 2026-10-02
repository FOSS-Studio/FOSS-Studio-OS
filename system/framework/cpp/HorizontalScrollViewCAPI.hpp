#pragma once
#include <cstdint>
extern "C" {
uint64_t horizontalscrollview_create();
void horizontalscrollview_scroll_to(uint64_t handle, int32_t x);
int32_t horizontalscrollview_get_scroll_x(uint64_t handle);
void horizontalscrollview_note_child_bounds(uint64_t handle, int32_t childX, int32_t childWidth);
}
