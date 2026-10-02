// CheckBoxCAPI.cpp
#include "CheckBoxCAPI.hpp"
#include "CheckBox.hpp"

using rootos::CheckBox;

namespace {
    inline CheckBox* toCheckBox(uint64_t handle) { return reinterpret_cast<CheckBox*>(handle); }
    inline uint64_t toHandle(CheckBox* c) { return reinterpret_cast<uint64_t>(c); }
}

extern "C" {

uint64_t checkbox_create() {
    return toHandle(new CheckBox());
}

void checkbox_set_checked(uint64_t handle, int32_t checked) {
    if (CheckBox* c = toCheckBox(handle)) c->setChecked(checked != 0);
}

int32_t checkbox_is_checked(uint64_t handle) {
    CheckBox* c = toCheckBox(handle);
    return (c && c->isChecked()) ? 1 : 0;
}

void checkbox_toggle(uint64_t handle) {
    if (CheckBox* c = toCheckBox(handle)) c->toggle();
}

void checkbox_set_text(uint64_t handle, const char* text) {
    if (CheckBox* c = toCheckBox(handle)) c->setText(text ? text : "");
}

void checkbox_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b) {
    if (CheckBox* c = toCheckBox(handle)) {
        c->setTextColor(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
    }
}

void checkbox_set_check_color(uint64_t handle, int32_t r, int32_t g, int32_t b) {
    if (CheckBox* c = toCheckBox(handle)) {
        c->setCheckColor(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
    }
}

void checkbox_set_on_changed_callback(uint64_t handle, CheckBoxChangeCallback callback, void* context) {
    if (CheckBox* c = toCheckBox(handle)) c->setOnChangedCallback(callback, context);
}

} // extern "C"
