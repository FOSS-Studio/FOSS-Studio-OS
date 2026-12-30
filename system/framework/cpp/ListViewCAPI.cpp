#include "ListViewCAPI.hpp"
#include "ListView.hpp"
using rootos::ListView;
namespace { inline ListView* c(uint64_t h){return reinterpret_cast<ListView*>(h);} }
extern "C" {
uint64_t listview_create() { return reinterpret_cast<uint64_t>(new ListView()); }
void listview_add_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addItem(i?i:""); }
void listview_clear_items(uint64_t h) { if(auto* p=c(h)) p->clearItems(); }
int32_t listview_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():-1; }
void listview_set_item_height(uint64_t h, int32_t ht) { if(auto* p=c(h)) p->setItemHeight(ht); }
void listview_add_item_value(uint64_t h, const char* i, const char* v) { if(auto* p=c(h)) p->addItemValue(i?i:"", v?v:""); }
void listview_add_item_icon(uint64_t h, const char* i, const char* g, uint32_t rgb) { if(auto* p=c(h)) p->addItemIcon(i?i:"", g?g:"", rgb); }
void listview_set_header(uint64_t h, const char* t) { if(auto* p=c(h)) p->setHeader(t?t:""); }
void listview_set_show_chevron(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setShowChevron(s!=0); }
void listview_set_on_item_click_callback(uint64_t h, ListViewClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnItemClickCallback(cb, ctx); }
}
