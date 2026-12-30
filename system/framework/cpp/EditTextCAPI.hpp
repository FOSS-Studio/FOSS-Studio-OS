#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t edittext_create();
void edittext_set_text(uint64_t handle, const char* text);
const char* edittext_get_text(uint64_t handle);
void edittext_set_hint(uint64_t handle, const char* hint);
void edittext_set_text_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void edittext_set_hint_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void edittext_set_text_size(uint64_t handle, float size);
// Chamado a cada letra digitada ou apagada, e quando o teclado confirma.
typedef void (*EditTextCallback)(void* context);
void edittext_set_on_change_callback(uint64_t handle, EditTextCallback callback, void* context);
void edittext_set_on_submit_callback(uint64_t handle, EditTextCallback callback, void* context);
void edittext_set_password(uint64_t handle, int32_t password);
#ifdef __cplusplus
}
#endif
