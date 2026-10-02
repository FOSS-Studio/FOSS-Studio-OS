#include "ViewPagerCAPI.hpp"
#include "ViewPager.hpp"
using rootos::ViewPager;
namespace { inline ViewPager* c(uint64_t h){return reinterpret_cast<ViewPager*>(h);} }
extern "C" {
uint64_t viewpager_create() { return reinterpret_cast<uint64_t>(new ViewPager()); }
void viewpager_add_page(uint64_t h, const char* t) { if(auto* p=c(h)) p->addPage(t?t:""); }
int32_t viewpager_get_current_page(uint64_t h) { auto* p=c(h); return p?p->getCurrentPage():0; }
void viewpager_set_page(uint64_t h, int32_t pg) { if(auto* p=c(h)) p->setPage(pg); }
void viewpager_next_page(uint64_t h) { if(auto* p=c(h)) p->nextPage(); }
void viewpager_prev_page(uint64_t h) { if(auto* p=c(h)) p->prevPage(); }
void viewpager_set_on_page_changed_callback(uint64_t h, ViewPagerChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnPageChangedCallback(cb, ctx); }
}
