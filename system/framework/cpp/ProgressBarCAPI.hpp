#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t progressbar_create();
void progressbar_set_progress(uint64_t handle, int32_t progress);
int32_t progressbar_get_progress(uint64_t handle);
void progressbar_set_max(uint64_t handle, int32_t max);
void progressbar_set_show_percent(uint64_t handle, int32_t show);
void progressbar_set_indeterminate(uint64_t handle, int32_t indeterminate);
void progressbar_set_fill_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void progressbar_set_track_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
#ifdef __cplusplus
}
#endif
