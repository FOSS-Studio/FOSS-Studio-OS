#include "PopupMenuCAPI.hpp"
#include "PopupMenu.hpp"
using rootos::PopupMenu;
namespace { inline PopupMenu* c(uint64_t h){return reinterpret_cast<PopupMenu*>(h);} }
extern "C" {
uint64_t popupmenu_create() { return reinterpret_cast<uint64_t>(new PopupMenu()); }
void popupmenu_add_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addItem(i?i:""); }
void popupmenu_clear_items(uint64_t h) { if(auto* p=c(h)) p->clearItems(); }
int32_t popupmenu_get_selected_index(uint64_t h) { auto* p=c(h); return p?p->getSelectedIndex():-1; }
void popupmenu_set_on_item_click_callback(uint64_t h, PopupMenuClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnItemClickCallback(cb, ctx); }
}
