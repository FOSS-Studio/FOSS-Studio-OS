#pragma once
#include <cstdint>
extern "C" {
uint64_t statusbar_create();
void statusbar_set_time(uint64_t handle, const char* time);
void statusbar_set_battery(uint64_t handle, int32_t battery);
void statusbar_set_wifi(uint64_t handle, int32_t wifi);
void statusbar_set_signal(uint64_t handle, int32_t signal);
}
