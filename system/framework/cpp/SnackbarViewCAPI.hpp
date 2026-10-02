#pragma once
#include <cstdint>
extern "C" {
uint64_t snackbarview_create();
void snackbarview_set_text(uint64_t handle, const char* text);
void snackbarview_set_action_text(uint64_t handle, const char* action);
typedef void (*SnackbarActionCallback)(void* context);
void snackbarview_set_on_action_callback(uint64_t handle, SnackbarActionCallback callback, void* context);
}
