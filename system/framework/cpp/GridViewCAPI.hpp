#pragma once
#include <cstdint>
extern "C" {
uint64_t gridview_create();
void gridview_add_item(uint64_t handle, const char* item);
void gridview_set_columns(uint64_t handle, int32_t columns);
int32_t gridview_get_selected(uint64_t handle);
typedef void (*GridViewClickCallback)(void* context);
void gridview_set_on_item_click_callback(uint64_t handle, GridViewClickCallback callback, void* context);
}
