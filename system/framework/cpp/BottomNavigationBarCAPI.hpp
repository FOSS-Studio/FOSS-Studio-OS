#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t bottomnavigationbar_create();
void bottomnavigationbar_add_item(uint64_t handle, const char* icon, const char* label);
int32_t bottomnavigationbar_get_selected(uint64_t handle);
void bottomnavigationbar_set_selected(uint64_t handle, int32_t index);
typedef void (*BottomNavChangeCallback)(void* context);
void bottomnavigationbar_set_on_changed_callback(uint64_t handle, BottomNavChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
