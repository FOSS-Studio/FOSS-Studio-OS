#include "TabViewCAPI.hpp"
#include "TabView.hpp"
using rootos::TabView;
namespace { inline TabView* c(uint64_t h){return reinterpret_cast<TabView*>(h);} }
extern "C" {
uint64_t tabview_create() { return reinterpret_cast<uint64_t>(new TabView()); }
void tabview_add_tab(uint64_t h, const char* l) { if(auto* p=c(h)) p->addTab(l?l:""); }
int32_t tabview_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():0; }
void tabview_set_selected(uint64_t h, int32_t i) { if(auto* p=c(h)) p->setSelected(i); }
void tabview_set_on_tab_changed_callback(uint64_t h, TabViewChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnTabChangedCallback(cb, ctx); }
}
