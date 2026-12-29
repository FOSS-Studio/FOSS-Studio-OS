// TextViewCAPI.hpp
//
// extern "C" facade for rootos::TextView. Position/size/visibility/
// background color/etc come from ViewCAPI.hpp.

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint64_t textview_create();

void textview_set_text(uint64_t handle, const char* text);
void textview_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void textview_set_text_size(uint64_t handle, float size);
void textview_set_bold(uint64_t handle, int32_t bold); // 0/1 - not yet wired to rendering, see TextView.hpp
void textview_set_gravity(uint64_t handle, const char* gravity); // not yet wired to layout, see TextView.hpp

#ifdef __cplusplus
}
#endif
