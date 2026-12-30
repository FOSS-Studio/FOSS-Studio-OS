#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t listview_create();
void listview_add_item(uint64_t handle, const char* item);
void listview_add_item_value(uint64_t handle, const char* item, const char* value);
void listview_add_item_icon(uint64_t handle, const char* item, const char* glyph, uint32_t rgb);
void listview_clear_items(uint64_t handle);
int32_t listview_get_selected(uint64_t handle);
void listview_set_item_height(uint64_t handle, int32_t height);
// Titulo acima da lista ("" tira) e seta nas linhas.
void listview_set_header(uint64_t handle, const char* header);
void listview_set_show_chevron(uint64_t handle, int32_t show);
typedef void (*ListViewClickCallback)(void* context);
void listview_set_on_item_click_callback(uint64_t handle, ListViewClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
