// ButtonCAPI.cpp
//
// Thin translation layer, same pattern as ViewCAPI.cpp: cast handle
// to Button*, call the C++ method. No logic lives here.

#include "ButtonCAPI.hpp"
#include "Button.hpp"

using rootos::Button;

namespace {
    inline Button* toButton(uint64_t handle) {
        return reinterpret_cast<Button*>(handle);
    }
    inline uint64_t toHandle(Button* b) {
        return reinterpret_cast<uint64_t>(b);
    }
}

extern "C" {

uint64_t button_create() {
    // refcount starts at 1, same convention as view_create().
    return toHandle(new Button());
}

void button_set_text(uint64_t handle, const char* text) {
    if (Button* b = toButton(handle)) b->setText(text ? text : "");
}

void button_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b) {
    if (Button* btn = toButton(handle)) {
        btn->setTextColor(static_cast<uint8_t>(r), static_cast<uint8_t>(g),
                           static_cast<uint8_t>(b));
    }
}

} // extern "C"
