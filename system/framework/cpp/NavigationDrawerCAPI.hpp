#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t navigationdrawer_create();
void navigationdrawer_set_header(uint64_t handle, const char* header);
void navigationdrawer_set_subtitle(uint64_t handle, const char* subtitle);
void navigationdrawer_add_menu_item(uint64_t handle, const char* item);
int32_t navigationdrawer_get_selected(uint64_t handle);
void navigationdrawer_set_selected(uint64_t handle, int32_t index);
typedef void (*NavDrawerClickCallback)(void* context);
void navigationdrawer_set_on_item_click_callback(uint64_t handle, NavDrawerClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
