#include "SearchViewCAPI.hpp"
#include "SearchView.hpp"
using rootos::SearchView;
namespace { inline SearchView* c(uint64_t h){return reinterpret_cast<SearchView*>(h);} }
extern "C" {
uint64_t searchview_create() { return reinterpret_cast<uint64_t>(new SearchView()); }
void searchview_set_query(uint64_t h, const char* q) { if(auto* p=c(h)) p->setQuery(q?q:""); }
const char* searchview_get_query(uint64_t h) { auto* p=c(h); return p?p->getQuery().c_str():""; }
void searchview_set_hint(uint64_t h, const char* t) { if(auto* p=c(h)) p->setHint(t?t:""); }
void searchview_set_on_change_callback(uint64_t h, SearchViewCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangeCallback(cb, ctx); }
void searchview_set_on_search_callback(uint64_t h, SearchViewCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnSearchCallback(cb, ctx); }
}
