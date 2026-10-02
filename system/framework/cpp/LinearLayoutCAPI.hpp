#pragma once
#include <cstdint>
extern "C" {
uint64_t linearlayout_create();
void linearlayout_set_horizontal(uint64_t handle, int32_t horizontal);
void linearlayout_set_gap(uint64_t handle, int32_t gap);
void linearlayout_set_padding(uint64_t handle, int32_t padding);
void linearlayout_relayout(uint64_t handle);
}
