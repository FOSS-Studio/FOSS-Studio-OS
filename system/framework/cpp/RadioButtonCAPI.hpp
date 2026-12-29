#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t radiobutton_create();
void radiobutton_set_checked(uint64_t handle, int32_t checked);
int32_t radiobutton_is_checked(uint64_t handle);
void radiobutton_select(uint64_t handle);
void radiobutton_set_text(uint64_t handle, const char* text);
void radiobutton_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void radiobutton_set_check_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void radiobutton_set_group_id(uint64_t handle, const char* groupId);
const char* radiobutton_get_group_id(uint64_t handle);
void radiobutton_set_exclusive(uint64_t handle, int32_t exclusive); // 0/1 - off by default, see RadioButton.hpp
int32_t radiobutton_is_exclusive(uint64_t handle);
void radiobutton_select_exclusive(uint64_t handle); // real group-exclusive select, regardless of the exclusive flag
typedef void (*RadioButtonChangeCallback)(void* context);
void radiobutton_set_on_changed_callback(uint64_t handle, RadioButtonChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
