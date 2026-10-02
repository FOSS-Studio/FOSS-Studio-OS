#include "ToggleButtonCAPI.hpp"
#include "ToggleButton.hpp"
using rootos::ToggleButton;
namespace { inline ToggleButton* c(uint64_t h){return reinterpret_cast<ToggleButton*>(h);} }
extern "C" {
uint64_t togglebutton_create() { return reinterpret_cast<uint64_t>(new ToggleButton()); }
void togglebutton_set_on(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setOn(v!=0); }
int32_t togglebutton_is_on(uint64_t h) { auto* p=c(h); return (p&&p->isOn())?1:0; }
void togglebutton_toggle(uint64_t h) { if(auto* p=c(h)) p->toggle(); }
void togglebutton_set_text_on(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTextOn(t?t:""); }
void togglebutton_set_text_off(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTextOff(t?t:""); }
void togglebutton_set_on_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setOnColor(r,g,b); }
void togglebutton_set_off_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setOffColor(r,g,b); }
void togglebutton_set_on_changed_callback(uint64_t h, ToggleButtonChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
