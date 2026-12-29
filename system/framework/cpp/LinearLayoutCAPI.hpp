#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t linearlayout_create();
void linearlayout_set_horizontal(uint64_t handle, int32_t horizontal);
void linearlayout_set_gap(uint64_t handle, int32_t gap);
void linearlayout_set_padding(uint64_t handle, int32_t padding);
void linearlayout_relayout(uint64_t handle);
#ifdef __cplusplus
}
#endif
