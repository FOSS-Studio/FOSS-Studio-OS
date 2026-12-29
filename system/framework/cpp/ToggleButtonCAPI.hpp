#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t togglebutton_create();
void togglebutton_set_on(uint64_t handle, int32_t on);
int32_t togglebutton_is_on(uint64_t handle);
void togglebutton_toggle(uint64_t handle);
void togglebutton_set_text_on(uint64_t handle, const char* text);
void togglebutton_set_text_off(uint64_t handle, const char* text);
void togglebutton_set_on_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void togglebutton_set_off_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
typedef void (*ToggleButtonChangeCallback)(void* context);
void togglebutton_set_on_changed_callback(uint64_t handle, ToggleButtonChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
