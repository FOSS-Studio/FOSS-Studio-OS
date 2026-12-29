#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t tabview_create();
void tabview_add_tab(uint64_t handle, const char* label);
int32_t tabview_get_selected(uint64_t handle);
void tabview_set_selected(uint64_t handle, int32_t index);
typedef void (*TabViewChangeCallback)(void* context);
void tabview_set_on_tab_changed_callback(uint64_t handle, TabViewChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
