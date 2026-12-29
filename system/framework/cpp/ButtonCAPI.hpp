// ButtonCAPI.hpp
//
// extern "C" facade for rootos::Button - only adds what's unique to
// Button (text, text color). Everything else - position, size,
// visibility, hierarchy, onClick, retain/release, AND background
// color - comes from ViewCAPI.hpp, unchanged, because Button IS-A
// View (single inheritance - a Button* and its View* base subobject
// share the same address, so a handle from button_create() works
// interchangeably with any view_* function).
//
// Background color used to have a Button-specific
// button_set_background_color() here, but that duplicated something
// every component needs - use view_set_background_color() instead
// (see ViewCAPI.hpp). Removing it here rather than keeping both to
// avoid two ways to do the same thing.

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint64_t button_create();

void button_set_text(uint64_t handle, const char* text);
void button_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);

#ifdef __cplusplus
}
#endif
