// TextViewCAPI.cpp
#include "TextViewCAPI.hpp"
#include "TextView.hpp"

using rootos::TextView;

namespace {
    inline TextView* toTextView(uint64_t handle) { return reinterpret_cast<TextView*>(handle); }
    inline uint64_t toHandle(TextView* t) { return reinterpret_cast<uint64_t>(t); }
}

extern "C" {

uint64_t textview_create() {
    return toHandle(new TextView());
}

void textview_set_text(uint64_t handle, const char* text) {
    if (TextView* t = toTextView(handle)) t->setText(text ? text : "");
}

void textview_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b) {
    if (TextView* t = toTextView(handle)) {
        t->setTextColor(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
    }
}

void textview_set_text_size(uint64_t handle, float size) {
    if (TextView* t = toTextView(handle)) t->setTextSize(size);
}

void textview_set_bold(uint64_t handle, int32_t bold) {
    if (TextView* t = toTextView(handle)) t->setBold(bold != 0);
}

void textview_set_gravity(uint64_t handle, const char* gravity) {
    if (TextView* t = toTextView(handle)) t->setGravity(gravity ? gravity : "left");
}

} // extern "C"
