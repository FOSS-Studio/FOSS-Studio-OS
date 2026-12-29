#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t bottomsheet_create();
void bottomsheet_set_title(uint64_t handle, const char* title);
void bottomsheet_add_item(uint64_t handle, const char* item);
void bottomsheet_show(uint64_t handle);
void bottomsheet_dismiss(uint64_t handle);
int32_t bottomsheet_is_visible(uint64_t handle);
int32_t bottomsheet_get_clicked_index(uint64_t handle);
typedef void (*BottomSheetClickCallback)(void* context);
void bottomsheet_set_on_item_click_callback(uint64_t handle, BottomSheetClickCallback callback, void* context);
#ifdef __cplusplus
}
#endif
