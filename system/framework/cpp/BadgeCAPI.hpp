#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t badge_create();
void badge_set_text(uint64_t handle, const char* text);
void badge_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void badge_set_text_size(uint64_t handle, float size);
#ifdef __cplusplus
}
#endif
