#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t alertdialog_create();
void alertdialog_set_title(uint64_t handle, const char* title);
void alertdialog_set_message(uint64_t handle, const char* message);
void alertdialog_set_positive_text(uint64_t handle, const char* text);
void alertdialog_set_negative_text(uint64_t handle, const char* text);
void alertdialog_show(uint64_t handle);
void alertdialog_dismiss(uint64_t handle);
int32_t alertdialog_is_visible(uint64_t handle);
typedef void (*AlertDialogCallback)(void* context);
void alertdialog_set_on_positive_callback(uint64_t handle, AlertDialogCallback callback, void* context);
void alertdialog_set_on_negative_callback(uint64_t handle, AlertDialogCallback callback, void* context);
#ifdef __cplusplus
}
#endif
