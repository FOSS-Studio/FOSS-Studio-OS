#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t tooltip_create();
void tooltip_set_text(uint64_t handle, const char* text);
void tooltip_set_arrow_dir(uint64_t handle, int32_t dir);
#ifdef __cplusplus
}
#endif
