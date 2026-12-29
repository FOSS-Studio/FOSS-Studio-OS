#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t switch_create();
void switch_set_on(uint64_t handle, int32_t on);
int32_t switch_is_on(uint64_t handle);
void switch_toggle(uint64_t handle);
void switch_set_text(uint64_t handle, const char* text);
void switch_set_on_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void switch_set_off_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
typedef void (*SwitchChangeCallback)(void* context);
void switch_set_on_changed_callback(uint64_t handle, SwitchChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
