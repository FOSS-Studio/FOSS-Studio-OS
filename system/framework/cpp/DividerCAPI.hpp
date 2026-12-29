// DividerCAPI.hpp
//
// extern "C" facade for rootos::Divider. Position/size/visibility/
// etc come from ViewCAPI.hpp - Divider only adds color and the
// horizontal/vertical flag.

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint64_t divider_create();

void divider_set_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void divider_set_vertical(uint64_t handle, int32_t vertical); // 0/1
int32_t divider_is_vertical(uint64_t handle); // 0/1

#ifdef __cplusplus
}
#endif
