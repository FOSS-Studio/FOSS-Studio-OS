#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t timepicker_create();
void timepicker_set_hour(uint64_t handle, int32_t hour);
void timepicker_set_minute(uint64_t handle, int32_t minute);
int32_t timepicker_get_hour(uint64_t handle);
int32_t timepicker_get_minute(uint64_t handle);
void timepicker_set_24h(uint64_t handle, int32_t is24h);
#ifdef __cplusplus
}
#endif
