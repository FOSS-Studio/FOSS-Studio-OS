#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t autocompletetextview_create();
void autocompletetextview_set_text(uint64_t handle, const char* text);
const char* autocompletetextview_get_text(uint64_t handle);
void autocompletetextview_set_hint(uint64_t handle, const char* hint);
#ifdef __cplusplus
}
#endif
