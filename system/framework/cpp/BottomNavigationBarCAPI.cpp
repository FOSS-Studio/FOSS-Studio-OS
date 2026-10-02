#include "BottomNavigationBarCAPI.hpp"
#include "BottomNavigationBar.hpp"
using rootos::BottomNavigationBar;
namespace { inline BottomNavigationBar* c(uint64_t h){return reinterpret_cast<BottomNavigationBar*>(h);} }
extern "C" {
uint64_t bottomnavigationbar_create() { return reinterpret_cast<uint64_t>(new BottomNavigationBar()); }
void bottomnavigationbar_add_item(uint64_t h, const char* i, const char* l) { if(auto* p=c(h)) p->addItem(i?i:"", l?l:""); }
int32_t bottomnavigationbar_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():0; }
void bottomnavigationbar_set_selected(uint64_t h, int32_t i) { if(auto* p=c(h)) p->setSelected(i); }
void bottomnavigationbar_set_on_changed_callback(uint64_t h, BottomNavChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
