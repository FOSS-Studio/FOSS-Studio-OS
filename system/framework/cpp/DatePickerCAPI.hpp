#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t datepicker_create();
void datepicker_set_day(uint64_t handle, int32_t day);
void datepicker_set_month(uint64_t handle, int32_t month);
void datepicker_set_year(uint64_t handle, int32_t year);
int32_t datepicker_get_day(uint64_t handle);
int32_t datepicker_get_month(uint64_t handle);
int32_t datepicker_get_year(uint64_t handle);
typedef void (*DatePickerChangeCallback)(void* context);
void datepicker_set_on_changed_callback(uint64_t handle, DatePickerChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
