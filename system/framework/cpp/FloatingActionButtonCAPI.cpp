#include "FloatingActionButtonCAPI.hpp"
#include "FloatingActionButton.hpp"
using rootos::FloatingActionButton;
namespace { inline FloatingActionButton* c(uint64_t h){return reinterpret_cast<FloatingActionButton*>(h);} }
extern "C" {
uint64_t fab_create() { return reinterpret_cast<uint64_t>(new FloatingActionButton()); }
void fab_set_icon(uint64_t h, const char* i) { if(auto* p=c(h)) p->setIcon(i?i:""); }
void fab_set_icon_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setIconColor(r,g,b); }
void fab_set_elevation(uint64_t h, int32_t e) { if(auto* p=c(h)) p->setElevation(e); }
void fab_set_on_click_callback(uint64_t h, FabClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnClickCb(cb, ctx); }
}
