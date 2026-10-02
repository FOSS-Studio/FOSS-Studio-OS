#include "ToastViewCAPI.hpp"
#include "ToastView.hpp"
using rootos::ToastView;
namespace { inline ToastView* c(uint64_t h){return reinterpret_cast<ToastView*>(h);} }
extern "C" {
uint64_t toastview_create() { return reinterpret_cast<uint64_t>(new ToastView()); }
void toastview_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
}
