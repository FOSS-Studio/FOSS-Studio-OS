#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t spinner_create();
void spinner_add_item(uint64_t handle, const char* item);
void spinner_set_selected(uint64_t handle, int32_t index);
int32_t spinner_get_selected(uint64_t handle);
typedef void (*SpinnerChangeCallback)(void* context);
void spinner_set_on_selected_callback(uint64_t handle, SpinnerChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
