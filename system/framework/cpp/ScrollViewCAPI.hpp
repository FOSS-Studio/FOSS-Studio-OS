#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t scrollview_create();
void scrollview_scroll_to(uint64_t handle, int32_t y);
int32_t scrollview_get_scroll_y(uint64_t handle);
void scrollview_note_child_bounds(uint64_t handle, int32_t childY, int32_t childHeight);
#ifdef __cplusplus
}
#endif
