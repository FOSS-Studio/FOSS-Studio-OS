#include "CardViewCAPI.hpp"
#include "CardView.hpp"
using rootos::CardView;
namespace { inline CardView* c(uint64_t h){return reinterpret_cast<CardView*>(h);} }
extern "C" {
uint64_t cardview_create() { return reinterpret_cast<uint64_t>(new CardView()); }
void cardview_set_border_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setBorderColor(r,g,b); }
void cardview_set_radius(uint64_t h, int32_t r) { if(auto* p=c(h)) p->setRadius(r); }
void cardview_set_elevation(uint64_t h, int32_t e) { if(auto* p=c(h)) p->setElevation(e); }
}
