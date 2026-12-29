#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t textclock_create();
void textclock_set_format(uint64_t handle, const char* format);
void textclock_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void textclock_set_text_size(uint64_t handle, float size);
void textclock_set_show_date(uint64_t handle, int32_t showDate);
#ifdef __cplusplus
}
#endif
