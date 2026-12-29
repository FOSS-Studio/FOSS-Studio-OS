#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t accordion_create();
void accordion_add_item(uint64_t handle, const char* title, const char* content);
void accordion_toggle_item(uint64_t handle, int32_t index);
#ifdef __cplusplus
}
#endif
