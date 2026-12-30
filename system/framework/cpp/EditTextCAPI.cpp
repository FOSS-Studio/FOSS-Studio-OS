#include "EditTextCAPI.hpp"
#include "EditText.hpp"
using rootos::EditText;
namespace { inline EditText* c(uint64_t h){return reinterpret_cast<EditText*>(h);} }
extern "C" {
uint64_t edittext_create() { return reinterpret_cast<uint64_t>(new EditText()); }
void edittext_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
const char* edittext_get_text(uint64_t h) { auto* p=c(h); return p?p->getText().c_str():""; }
void edittext_set_hint(uint64_t h, const char* t) { if(auto* p=c(h)) p->setHint(t?t:""); }
void edittext_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setTextColor(r,g,b); }
void edittext_set_hint_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setHintColor(r,g,b); }
void edittext_set_text_size(uint64_t h, float s) { if(auto* p=c(h)) p->setTextSize(s); }
void edittext_set_on_change_callback(uint64_t h, EditTextCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangeCallback(cb, ctx); }
void edittext_set_on_submit_callback(uint64_t h, EditTextCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnSubmitCallback(cb, ctx); }
void edittext_set_password(uint64_t h, int32_t p2) { if(auto* p=c(h)) p->setPassword(p2!=0); }
}
