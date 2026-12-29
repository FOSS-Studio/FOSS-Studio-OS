#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t seekbar_create();
void seekbar_set_value(uint64_t handle, int32_t value);
int32_t seekbar_get_value(uint64_t handle);
void seekbar_set_min(uint64_t handle, int32_t min);
void seekbar_set_max(uint64_t handle, int32_t max);
void seekbar_set_fill_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void seekbar_set_thumb_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void seekbar_set_show_value(uint64_t handle, int32_t show);
typedef void (*SeekBarChangeCallback)(void* context);
void seekbar_set_on_changed_callback(uint64_t handle, SeekBarChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
