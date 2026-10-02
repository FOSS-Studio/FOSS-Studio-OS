#pragma once
#include <cstdint>
extern "C" {
uint64_t searchview_create();
void searchview_set_query(uint64_t handle, const char* query);
const char* searchview_get_query(uint64_t handle);
void searchview_set_hint(uint64_t handle, const char* hint);
typedef void (*SearchViewCallback)(void* context);
void searchview_set_on_search_callback(uint64_t handle, SearchViewCallback callback, void* context);
}
