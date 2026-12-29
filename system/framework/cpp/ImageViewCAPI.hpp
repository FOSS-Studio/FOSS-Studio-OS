#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t imageview_create();
void imageview_set_src(uint64_t handle, const char* src);
#ifdef __cplusplus
}
#endif
