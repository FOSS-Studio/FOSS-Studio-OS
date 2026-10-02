#include "RadioButtonCAPI.hpp"
#include "RadioButton.hpp"
using rootos::RadioButton;
namespace { inline RadioButton* c(uint64_t h){return reinterpret_cast<RadioButton*>(h);} }
extern "C" {
uint64_t radiobutton_create() { return reinterpret_cast<uint64_t>(new RadioButton()); }
void radiobutton_set_checked(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setChecked(v!=0); }
int32_t radiobutton_is_checked(uint64_t h) { auto* p=c(h); return (p&&p->isChecked())?1:0; }
void radiobutton_select(uint64_t h) { if(auto* p=c(h)) p->select(); }
void radiobutton_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
void radiobutton_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setTextColor(r,g,b); }
void radiobutton_set_check_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setCheckColor(r,g,b); }
void radiobutton_set_group_id(uint64_t h, const char* g) { if(auto* p=c(h)) p->setGroupId(g?g:""); }
const char* radiobutton_get_group_id(uint64_t h) { auto* p=c(h); return p?p->getGroupId().c_str():""; }
void radiobutton_set_exclusive(uint64_t h, int32_t e) { if(auto* p=c(h)) p->setExclusive(e!=0); }
int32_t radiobutton_is_exclusive(uint64_t h) { auto* p=c(h); return (p&&p->isExclusive())?1:0; }
void radiobutton_select_exclusive(uint64_t h) { if(auto* p=c(h)) p->selectExclusive(); }
void radiobutton_set_on_changed_callback(uint64_t h, RadioButtonChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
