#include "BadgeCAPI.hpp"
#include "Badge.hpp"
using rootos::Badge;
namespace { inline Badge* c(uint64_t h){return reinterpret_cast<Badge*>(h);} }
extern "C" {
uint64_t badge_create() { return reinterpret_cast<uint64_t>(new Badge()); }
void badge_set_text(uint64_t h, const char* t) { if(auto* v=c(h)) v->setText(t?t:""); }
void badge_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* v=c(h)) v->setTextColor(r,g,b); }
void badge_set_text_size(uint64_t h, float s) { if(auto* v=c(h)) v->setTextSize(s); }
}
