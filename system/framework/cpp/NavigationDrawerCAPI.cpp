#include "NavigationDrawerCAPI.hpp"
#include "NavigationDrawer.hpp"
using rootos::NavigationDrawer;
namespace { inline NavigationDrawer* c(uint64_t h){return reinterpret_cast<NavigationDrawer*>(h);} }
extern "C" {
uint64_t navigationdrawer_create() { return reinterpret_cast<uint64_t>(new NavigationDrawer()); }
void navigationdrawer_set_header(uint64_t h, const char* t) { if(auto* p=c(h)) p->setHeader(t?t:""); }
void navigationdrawer_set_subtitle(uint64_t h, const char* t) { if(auto* p=c(h)) p->setSubtitle(t?t:""); }
void navigationdrawer_add_menu_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addMenuItem(i?i:""); }
int32_t navigationdrawer_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():-1; }
void navigationdrawer_set_selected(uint64_t h, int32_t i) { if(auto* p=c(h)) p->setSelected(i); }
void navigationdrawer_set_on_item_click_callback(uint64_t h, NavDrawerClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnItemClickCallback(cb, ctx); }
}
