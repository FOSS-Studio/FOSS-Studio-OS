// ViewCAPI.cpp
//
// Implementation of ViewCAPI.hpp. Every function here just casts the
// handle back to a rootos::View* and calls the corresponding C++
// method - see View.hpp for actual behavior/semantics of each
// operation. Kept intentionally thin: this file should never contain
// logic, only translation across the FFI boundary.

#include "ViewCAPI.hpp"
#include "View.hpp"

using rootos::View;

namespace {
    inline View* toView(uint64_t handle) {
        return reinterpret_cast<View*>(handle);
    }
    inline uint64_t toHandle(View* view) {
        return reinterpret_cast<uint64_t>(view);
    }
}

extern "C" {

uint64_t view_create() {
    // refcount starts at 1 - see View.hpp's retain()/release() docs.
    return toHandle(new View());
}

void view_retain(uint64_t handle) {
    if (View* v = toView(handle)) v->retain();
}

void view_release(uint64_t handle) {
    if (View* v = toView(handle)) v->release();
}

int32_t view_refcount(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->refcount() : 0;
}

void view_set_position(uint64_t handle, int32_t x, int32_t y) {
    if (View* v = toView(handle)) v->setPosition(x, y);
}

void view_set_size(uint64_t handle, int32_t w, int32_t h) {
    if (View* v = toView(handle)) v->setSize(w, h);
}

int32_t view_x(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->x() : 0;
}

int32_t view_y(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->y() : 0;
}

int32_t view_width(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->width() : 0;
}

int32_t view_height(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->height() : 0;
}

void view_set_visible(uint64_t handle, int32_t visible) {
    if (View* v = toView(handle)) v->setVisible(visible != 0);
}

int32_t view_is_visible(uint64_t handle) {
    View* v = toView(handle);
    return (v && v->isVisible()) ? 1 : 0;
}

void view_set_id(uint64_t handle, const char* id) {
    if (View* v = toView(handle)) v->setId(id ? id : "");
}

const char* view_get_id(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->getId().c_str() : "";
}

void view_set_enabled(uint64_t handle, int32_t enabled) {
    if (View* v = toView(handle)) v->setEnabled(enabled != 0);
}

int32_t view_is_enabled(uint64_t handle) {
    View* v = toView(handle);
    return (v && v->isEnabled()) ? 1 : 0;
}

void view_set_focused(uint64_t handle, int32_t focused) {
    if (View* v = toView(handle)) v->setFocused(focused != 0);
}

int32_t view_is_focused(uint64_t handle) {
    View* v = toView(handle);
    return (v && v->isFocused()) ? 1 : 0;
}

void view_set_alpha(uint64_t handle, float alpha) {
    if (View* v = toView(handle)) v->setAlpha(alpha);
}

float view_get_alpha(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->getAlpha() : 0.0f;
}

void view_set_background_color(uint64_t handle, uint32_t argb) {
    if (View* v = toView(handle)) v->setBackgroundColor(argb);
}

uint32_t view_get_background_color(uint64_t handle) {
    View* v = toView(handle);
    return v ? v->getBackgroundColor() : 0;
}

void view_add_child(uint64_t parentHandle, uint64_t childHandle) {
    View* parent = toView(parentHandle);
    View* child  = toView(childHandle);
    if (parent && child) parent->addChild(child);
}

void view_remove_child(uint64_t parentHandle, uint64_t childHandle) {
    View* parent = toView(parentHandle);
    View* child  = toView(childHandle);
    if (parent && child) parent->removeChild(child);
}

uint64_t view_parent(uint64_t handle) {
    View* v = toView(handle);
    return v ? toHandle(v->parent()) : 0;
}

int32_t view_child_count(uint64_t handle) {
    View* v = toView(handle);
    return v ? static_cast<int32_t>(v->children().size()) : 0;
}

uint64_t view_child_at(uint64_t handle, int32_t index) {
    View* v = toView(handle);
    if (!v) return 0;
    const auto& kids = v->children();
    if (index < 0 || static_cast<size_t>(index) >= kids.size()) return 0;
    return toHandle(kids[static_cast<size_t>(index)]);
}

void view_set_on_click_callback(uint64_t handle, ViewClickCallback callback, void* context) {
    if (View* v = toView(handle)) v->setOnClickCallback(callback, context);
}

void view_dispatch_click(uint64_t handle) {
    if (View* v = toView(handle)) v->onClick();
}

void view_dispatch_click_at(uint64_t handle, int32_t localX, int32_t localY) {
    if (View* v = toView(handle)) v->onClickAt(localX, localY);
}

uint64_t view_hit_test_local(uint64_t rootHandle, int32_t x, int32_t y,
                              int32_t* outLocalX, int32_t* outLocalY) {
    View* root = toView(rootHandle);
    if (!root) return 0;
    View* hit = root->hitTestLocal(x, y, outLocalX, outLocalY);
    return hit ? toHandle(hit) : 0;
}

} // extern "C"
