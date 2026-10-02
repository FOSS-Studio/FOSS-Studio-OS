// DividerCAPI.cpp
#include "DividerCAPI.hpp"
#include "Divider.hpp"

using rootos::Divider;

namespace {
    inline Divider* toDivider(uint64_t handle) { return reinterpret_cast<Divider*>(handle); }
    inline uint64_t toHandle(Divider* d) { return reinterpret_cast<uint64_t>(d); }
}

extern "C" {

uint64_t divider_create() {
    return toHandle(new Divider());
}

void divider_set_color(uint64_t handle, int32_t r, int32_t g, int32_t b) {
    if (Divider* d = toDivider(handle)) {
        d->setColor(static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b));
    }
}

void divider_set_vertical(uint64_t handle, int32_t vertical) {
    if (Divider* d = toDivider(handle)) d->setVertical(vertical != 0);
}

int32_t divider_is_vertical(uint64_t handle) {
    Divider* d = toDivider(handle);
    return (d && d->isVertical()) ? 1 : 0;
}

} // extern "C"
