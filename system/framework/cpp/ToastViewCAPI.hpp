#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t toastview_create();
void toastview_set_text(uint64_t handle, const char* text);
#ifdef __cplusplus
}
#endif
