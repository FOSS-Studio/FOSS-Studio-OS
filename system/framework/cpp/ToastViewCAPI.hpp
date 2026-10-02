#pragma once
#include <cstdint>
extern "C" {
uint64_t toastview_create();
void toastview_set_text(uint64_t handle, const char* text);
}
