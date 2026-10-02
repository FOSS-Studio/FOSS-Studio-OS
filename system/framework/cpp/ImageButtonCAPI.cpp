#include "ImageButtonCAPI.hpp"
#include "ImageButton.hpp"
using rootos::ImageButton;
namespace { inline ImageButton* c(uint64_t h){return reinterpret_cast<ImageButton*>(h);} }
extern "C" {
uint64_t imagebutton_create() { return reinterpret_cast<uint64_t>(new ImageButton()); }
void imagebutton_set_src(uint64_t h, const char* s) { if(auto* p=c(h)) p->setSrc(s?s:""); }
void imagebutton_set_border_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setBorderColor(r,g,b); }
void imagebutton_set_on_click_callback(uint64_t h, ImageButtonClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnClickCb(cb, ctx); }
}
