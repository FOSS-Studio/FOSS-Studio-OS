#include "SnackbarViewCAPI.hpp"
#include "SnackbarView.hpp"
using rootos::SnackbarView;
namespace { inline SnackbarView* c(uint64_t h){return reinterpret_cast<SnackbarView*>(h);} }
extern "C" {
uint64_t snackbarview_create() { return reinterpret_cast<uint64_t>(new SnackbarView()); }
void snackbarview_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
void snackbarview_set_action_text(uint64_t h, const char* a) { if(auto* p=c(h)) p->setActionText(a?a:""); }
void snackbarview_set_on_action_callback(uint64_t h, SnackbarActionCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnActionCallback(cb, ctx); }
}
