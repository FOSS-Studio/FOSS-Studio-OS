#include "LinearLayoutCAPI.hpp"
#include "LinearLayout.hpp"
using rootos::LinearLayout;
namespace { inline LinearLayout* c(uint64_t h){return reinterpret_cast<LinearLayout*>(h);} }
extern "C" {
uint64_t linearlayout_create() { return reinterpret_cast<uint64_t>(new LinearLayout()); }
void linearlayout_set_horizontal(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setHorizontal(v!=0); }
void linearlayout_set_gap(uint64_t h, int32_t g) { if(auto* p=c(h)) p->setGap(g); }
void linearlayout_set_padding(uint64_t h, int32_t pd) { if(auto* p=c(h)) p->setPadding(pd); }
void linearlayout_relayout(uint64_t h) { if(auto* p=c(h)) p->relayout(); }
}
