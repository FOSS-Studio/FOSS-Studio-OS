#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t snackbarview_create();
void snackbarview_set_text(uint64_t handle, const char* text);
void snackbarview_set_action_text(uint64_t handle, const char* action);
typedef void (*SnackbarActionCallback)(void* context);
void snackbarview_set_on_action_callback(uint64_t handle, SnackbarActionCallback callback, void* context);
#ifdef __cplusplus
}
#endif
