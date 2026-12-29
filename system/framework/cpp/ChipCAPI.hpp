#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t chip_create();
void chip_set_text(uint64_t handle, const char* text);
void chip_set_selected(uint64_t handle, int32_t selected);
int32_t chip_is_selected(uint64_t handle);
void chip_set_closeable(uint64_t handle, int32_t closeable);
void chip_set_selected_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void chip_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
#ifdef __cplusplus
}
#endif
