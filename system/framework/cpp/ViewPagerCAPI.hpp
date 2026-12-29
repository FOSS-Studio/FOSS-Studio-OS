#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t viewpager_create();
void viewpager_add_page(uint64_t handle, const char* title);
int32_t viewpager_get_current_page(uint64_t handle);
void viewpager_set_page(uint64_t handle, int32_t page);
void viewpager_next_page(uint64_t handle);
void viewpager_prev_page(uint64_t handle);
typedef void (*ViewPagerChangeCallback)(void* context);
void viewpager_set_on_page_changed_callback(uint64_t handle, ViewPagerChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
