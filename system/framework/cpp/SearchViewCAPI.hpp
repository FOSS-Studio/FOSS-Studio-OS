#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t searchview_create();
void searchview_set_query(uint64_t handle, const char* query);
const char* searchview_get_query(uint64_t handle);
void searchview_set_hint(uint64_t handle, const char* hint);
typedef void (*SearchViewCallback)(void* context);
// A cada letra digitada ou apagada.
void searchview_set_on_change_callback(uint64_t handle, SearchViewCallback callback, void* context);
void searchview_set_on_search_callback(uint64_t handle, SearchViewCallback callback, void* context);
#ifdef __cplusplus
}
#endif
