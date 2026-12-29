#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t numberpicker_create();
void numberpicker_set_value(uint64_t handle, int32_t value);
int32_t numberpicker_get_value(uint64_t handle);
void numberpicker_set_min(uint64_t handle, int32_t min);
void numberpicker_set_max(uint64_t handle, int32_t max);
void numberpicker_set_step(uint64_t handle, int32_t step);
void numberpicker_increment(uint64_t handle);
void numberpicker_decrement(uint64_t handle);
typedef void (*NumberPickerChangeCallback)(void* context);
void numberpicker_set_on_changed_callback(uint64_t handle, NumberPickerChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
