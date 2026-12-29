#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t listview_create();
void listview_add_item(uint64_t handle, const char* item);
void listview_clear_items(uint64_t handle);
int32_t listview_get_selected(uint64_t handle);
void listview_set_item_height(uint64_t handle, int32_t height);
typedef void (*ListViewClickCallback)(void* context);
void listview_set_on_item_click_callback(uint64_t handle, ListViewClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
