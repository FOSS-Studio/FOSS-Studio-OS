#include "SwitchCAPI.hpp"
#include "Switch.hpp"
using rootos::Switch;
namespace { inline Switch* c(uint64_t h){return reinterpret_cast<Switch*>(h);} }
extern "C" {
uint64_t switch_create() { return reinterpret_cast<uint64_t>(new Switch()); }
void switch_set_on(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setOn(v!=0); }
int32_t switch_is_on(uint64_t h) { auto* p=c(h); return (p&&p->isOn())?1:0; }
void switch_toggle(uint64_t h) { if(auto* p=c(h)) p->toggle(); }
void switch_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
void switch_set_on_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setOnColor(r,g,b); }
void switch_set_off_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setOffColor(r,g,b); }
void switch_set_on_changed_callback(uint64_t h, SwitchChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
