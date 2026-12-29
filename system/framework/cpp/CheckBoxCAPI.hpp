// CheckBoxCAPI.hpp
//
// extern "C" facade for rootos::CheckBox. Position/size/visibility/
// background color/onClick/etc come from ViewCAPI.hpp.

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint64_t checkbox_create();

void    checkbox_set_checked(uint64_t handle, int32_t checked); // 0/1
int32_t checkbox_is_checked(uint64_t handle);                   // 0/1
void    checkbox_toggle(uint64_t handle);

void checkbox_set_text(uint64_t handle, const char* text);
void checkbox_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void checkbox_set_check_color(uint64_t handle, int32_t r, int32_t g, int32_t b);

// Same convention as view_set_on_click_callback (ViewCAPI.hpp): plain
// C function pointer + opaque context, no lookup table needed.
typedef void (*CheckBoxChangeCallback)(void* context);
void checkbox_set_on_changed_callback(uint64_t handle, CheckBoxChangeCallback callback, void* context);

#ifdef __cplusplus
}
#endif
