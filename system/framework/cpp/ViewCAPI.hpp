// ViewCAPI.hpp
//
// Base extern "C" facade over rootos::View, shared by EVERY component
// (Button, Label, Slider, ...). RootC can only call C-ABI functions,
// never C++ virtual methods directly, so every property/behavior that
// View itself provides is exposed exactly once here. Per-component
// facades (e.g. ButtonCAPI.hpp) only need to add what's unique to that
// component (Button::setText, Slider::setValue, ...) - they reuse
// these functions for everything inherited from View.
//
// HANDLE CONVENTION: matches Canvas.hpp/render.c - a handle is a
// rootos::View* reinterpret_cast to uint64_t. Any component's create()
// function (e.g. button_create()) returns a handle from the SAME
// numeric space as these functions expect, because Button inherits
// from View and the pointer value is identical either way (single
// inheritance, no multiple/virtual base - safe to reinterpret_cast
// back and forth between View* and Button*).
//
// LIFETIME: view_create()/*_create() return an object with refcount 1
// (the caller's implicit reference). RootC's ARC calls view_retain()/
// view_release() as ownership is copied/dropped; the object is
// deleted the moment release brings the count to 0. NOT YET WIRED to
// a live ARC (CodeGenVisitor's retain/release emission doesn't exist
// yet) - these functions are ready for it, but nothing calls them yet
// outside of manual/test code.
//
// CLICK CALLBACKS: view_set_on_click_callback takes a plain C
// function pointer + an opaque context pointer (same convention as
// GTK/SDL/libcurl). RootC supplies both - typically the context is a
// pointer to whatever struct RootC uses to represent the closure's
// captured environment. No lookup table is needed on either side.

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ----------------------------------------------------------------
// Base construction (a plain, undecorated View - rarely used
// directly; components normally start from their own *_create()).
// ----------------------------------------------------------------
uint64_t view_create();

// ----------------------------------------------------------------
// Reference counting
// ----------------------------------------------------------------
void    view_retain(uint64_t handle);
void    view_release(uint64_t handle);
int32_t view_refcount(uint64_t handle);

// ----------------------------------------------------------------
// Geometry (position is relative to parent - see View.hpp)
// ----------------------------------------------------------------
void    view_set_position(uint64_t handle, int32_t x, int32_t y);
void    view_set_size(uint64_t handle, int32_t w, int32_t h);
int32_t view_x(uint64_t handle);
int32_t view_y(uint64_t handle);
int32_t view_width(uint64_t handle);
int32_t view_height(uint64_t handle);

// ----------------------------------------------------------------
// Visibility
// ----------------------------------------------------------------
void    view_set_visible(uint64_t handle, int32_t visible); // 0/1
int32_t view_is_visible(uint64_t handle);                   // 0/1

// ----------------------------------------------------------------
// Identity / state - common to every component (mirrors View.java's
// id/enabled/focused/alpha fields).
// ----------------------------------------------------------------
void        view_set_id(uint64_t handle, const char* id);
const char* view_get_id(uint64_t handle); // "" if handle invalid - never NULL

void    view_set_enabled(uint64_t handle, int32_t enabled); // 0/1
int32_t view_is_enabled(uint64_t handle);                   // 0/1

void    view_set_focused(uint64_t handle, int32_t focused); // 0/1
int32_t view_is_focused(uint64_t handle);                   // 0/1

void  view_set_alpha(uint64_t handle, float alpha); // clamped to [0,1]
float view_get_alpha(uint64_t handle);

// Packed ARGB (0xAARRGGBB) - alpha byte 0 means "no background",
// matching View.java's draw()/Paint.argb() convention.
void     view_set_background_color(uint64_t handle, uint32_t argb);
uint32_t view_get_background_color(uint64_t handle);

// ----------------------------------------------------------------
// Hierarchy
// ----------------------------------------------------------------
void     view_add_child(uint64_t parentHandle, uint64_t childHandle);
void     view_remove_child(uint64_t parentHandle, uint64_t childHandle);
uint64_t view_parent(uint64_t handle); // 0 if none
int32_t  view_child_count(uint64_t handle);
uint64_t view_child_at(uint64_t handle, int32_t index); // 0 if out of range

// ----------------------------------------------------------------
// Click handling - RootC supplies a plain C function pointer plus an
// opaque context pointer (typically a pointer to the closure's
// captured-environment struct on the RootC side). View invokes
// callback(context) on click - it never inspects context itself.
// ----------------------------------------------------------------
typedef void (*ViewClickCallback)(void* context);
void view_set_on_click_callback(uint64_t handle, ViewClickCallback callback, void* context);

// Dispatches a click as if the user tapped this exact view (invokes
// its onClick() directly - used by Window's hit-testing, and
// available here for tests that want to trigger a click without a
// live compositor/window).
void view_dispatch_click(uint64_t handle);

// Calls onClickAt(localX, localY) directly on the given view (no hit
// test - caller already knows which view and coordinate). See
// view_hit_test_local() below to get both from a raw point.
void view_dispatch_click_at(uint64_t handle, int32_t localX, int32_t localY);

// Finds the deepest visible view under (x,y) - same traversal as
// hitTest(), but also writes out the click's position local to
// whichever view is hit. Returns 0 if nothing was hit.
uint64_t view_hit_test_local(uint64_t rootHandle, int32_t x, int32_t y,
                              int32_t* outLocalX, int32_t* outLocalY);

#ifdef __cplusplus
}
#endif
