#include "ScrollViewCAPI.hpp"
#include "ScrollView.hpp"
using rootos::ScrollView;
namespace { inline ScrollView* c(uint64_t h){return reinterpret_cast<ScrollView*>(h);} }
extern "C" {
uint64_t scrollview_create() { return reinterpret_cast<uint64_t>(new ScrollView()); }
void scrollview_scroll_to(uint64_t h, int32_t y) { if(auto* p=c(h)) p->scrollTo(y); }
int32_t scrollview_get_scroll_y(uint64_t h) { auto* p=c(h); return p?p->getScrollY():0; }
void scrollview_note_child_bounds(uint64_t h, int32_t cy, int32_t ch) { if(auto* p=c(h)) p->noteChildBounds(cy,ch); }
}
