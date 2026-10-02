#include "BottomSheetCAPI.hpp"
#include "BottomSheet.hpp"
using rootos::BottomSheet;
namespace { inline BottomSheet* c(uint64_t h){return reinterpret_cast<BottomSheet*>(h);} }
extern "C" {
uint64_t bottomsheet_create() { return reinterpret_cast<uint64_t>(new BottomSheet()); }
void bottomsheet_set_title(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTitle(t?t:""); }
void bottomsheet_add_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addItem(i?i:""); }
void bottomsheet_show(uint64_t h) { if(auto* p=c(h)) p->show(); }
void bottomsheet_dismiss(uint64_t h) { if(auto* p=c(h)) p->dismiss(); }
int32_t bottomsheet_is_visible(uint64_t h) { auto* p=c(h); return (p&&p->isSheetVisible())?1:0; }
int32_t bottomsheet_get_clicked_index(uint64_t h) { auto* p=c(h); return p?p->getClickedIndex():-1; }
void bottomsheet_set_on_item_click_callback(uint64_t h, BottomSheetClickCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnItemClickCallback(cb, ctx); }
}
