#include "ToolbarCAPI.hpp"
#include "Toolbar.hpp"
using rootos::Toolbar;
namespace { inline Toolbar* c(uint64_t h){return reinterpret_cast<Toolbar*>(h);} }
extern "C" {
uint64_t toolbar_create() { return reinterpret_cast<uint64_t>(new Toolbar()); }
void toolbar_set_title(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTitle(t?t:""); }
void toolbar_set_subtitle(uint64_t h, const char* t) { if(auto* p=c(h)) p->setSubtitle(t?t:""); }
void toolbar_set_show_back(uint64_t h, int32_t b) { if(auto* p=c(h)) p->setShowBack(b!=0); }
void toolbar_add_action(uint64_t h, const char* i) { if(auto* p=c(h)) p->addAction(i?i:""); }
void toolbar_set_on_back_click_callback(uint64_t h, ToolbarBackCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnBackClickCallback(cb, ctx); }
}
