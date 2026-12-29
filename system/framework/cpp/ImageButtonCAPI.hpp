#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t imagebutton_create();
void imagebutton_set_src(uint64_t handle, const char* src);
void imagebutton_set_border_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
typedef void (*ImageButtonClickCallback)(void* context);
void imagebutton_set_on_click_callback(uint64_t handle, ImageButtonClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
