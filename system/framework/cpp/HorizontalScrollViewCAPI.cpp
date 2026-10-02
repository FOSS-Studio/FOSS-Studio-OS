#include "HorizontalScrollViewCAPI.hpp"
#include "HorizontalScrollView.hpp"
using rootos::HorizontalScrollView;
namespace { inline HorizontalScrollView* c(uint64_t h){return reinterpret_cast<HorizontalScrollView*>(h);} }
extern "C" {
uint64_t horizontalscrollview_create() { return reinterpret_cast<uint64_t>(new HorizontalScrollView()); }
void horizontalscrollview_scroll_to(uint64_t h, int32_t x) { if(auto* p=c(h)) p->scrollTo(x); }
int32_t horizontalscrollview_get_scroll_x(uint64_t h) { auto* p=c(h); return p?p->getScrollX():0; }
void horizontalscrollview_note_child_bounds(uint64_t h, int32_t cx, int32_t cw) { if(auto* p=c(h)) p->noteChildBounds(cx,cw); }
}
