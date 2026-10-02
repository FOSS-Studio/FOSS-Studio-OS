#include "GridViewCAPI.hpp"
#include "GridView.hpp"
using rootos::GridView;
namespace { inline GridView* c(uint64_t h){return reinterpret_cast<GridView*>(h);} }
extern "C" {
uint64_t gridview_create() { return reinterpret_cast<uint64_t>(new GridView()); }
void gridview_add_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addItem(i?i:""); }
void gridview_set_columns(uint64_t h, int32_t cols) { if(auto* p=c(h)) p->setColumns(cols); }
int32_t gridview_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():-1; }
void gridview_set_on_item_click_callback(uint64_t h, GridViewClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnItemClickCallback(cb, ctx); }
}
