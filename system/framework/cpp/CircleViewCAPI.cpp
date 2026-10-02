#include "CircleViewCAPI.hpp"
#include "CircleView.hpp"
using rootos::CircleView;
namespace { inline CircleView* c(uint64_t h){return reinterpret_cast<CircleView*>(h);} }
extern "C" {
uint64_t circleview_create() { return reinterpret_cast<uint64_t>(new CircleView()); }
void circleview_set_text(uint64_t h, const char* t) { if(auto* v=c(h)) v->setText(t?t:""); }
void circleview_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* v=c(h)) v->setTextColor(r,g,b); }
void circleview_set_text_size(uint64_t h, float s) { if(auto* v=c(h)) v->setTextSize(s); }
void circleview_set_border_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* v=c(h)) v->setBorderColor(r,g,b); }
void circleview_set_border_width(uint64_t h, int32_t w) { if(auto* v=c(h)) v->setBorderWidth(w); }
}
