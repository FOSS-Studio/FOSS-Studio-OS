#include "AlertDialogCAPI.hpp"
#include "AlertDialog.hpp"
using rootos::AlertDialog;
namespace { inline AlertDialog* c(uint64_t h){return reinterpret_cast<AlertDialog*>(h);} }
extern "C" {
uint64_t alertdialog_create() { return reinterpret_cast<uint64_t>(new AlertDialog()); }
void alertdialog_set_title(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTitle(t?t:""); }
void alertdialog_set_message(uint64_t h, const char* m) { if(auto* p=c(h)) p->setMessage(m?m:""); }
void alertdialog_set_positive_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setPositiveText(t?t:""); }
void alertdialog_set_negative_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setNegativeText(t?t:""); }
void alertdialog_show(uint64_t h) { if(auto* p=c(h)) p->show(); }
void alertdialog_dismiss(uint64_t h) { if(auto* p=c(h)) p->dismiss(); }
int32_t alertdialog_is_visible(uint64_t h) { auto* p=c(h); return (p&&p->isDialogVisible())?1:0; }
void alertdialog_set_on_positive_callback(uint64_t h, AlertDialogCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnPositiveCallback(cb, ctx); }
void alertdialog_set_on_negative_callback(uint64_t h, AlertDialogCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnNegativeCallback(cb, ctx); }
}
