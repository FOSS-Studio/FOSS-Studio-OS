#pragma once
#include <cstdint>
extern "C" {
uint64_t toolbar_create();
void toolbar_set_title(uint64_t handle, const char* title);
void toolbar_set_subtitle(uint64_t handle, const char* subtitle);
void toolbar_set_show_back(uint64_t handle, int32_t showBack);
void toolbar_add_action(uint64_t handle, const char* icon);
typedef void (*ToolbarBackCallback)(void* context);
void toolbar_set_on_back_click_callback(uint64_t handle, ToolbarBackCallback callback, void* context);
}
