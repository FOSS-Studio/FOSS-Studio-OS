#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t circleview_create();
void circleview_set_text(uint64_t handle, const char* text);
void circleview_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void circleview_set_text_size(uint64_t handle, float size);
void circleview_set_border_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void circleview_set_border_width(uint64_t handle, int32_t width);
#ifdef __cplusplus
}
#endif
