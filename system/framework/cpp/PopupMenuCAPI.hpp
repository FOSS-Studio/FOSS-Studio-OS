#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t popupmenu_create();
void popupmenu_add_item(uint64_t handle, const char* item);
void popupmenu_clear_items(uint64_t handle);
int32_t popupmenu_get_selected_index(uint64_t handle);
typedef void (*PopupMenuClickCallback)(void* context);
void popupmenu_set_on_item_click_callback(uint64_t handle, PopupMenuClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
