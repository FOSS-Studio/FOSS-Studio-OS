#pragma once
#include <cstdint>
extern "C" {
uint64_t accordion_create();
void accordion_add_item(uint64_t handle, const char* title, const char* content);
void accordion_toggle_item(uint64_t handle, int32_t index);
}
