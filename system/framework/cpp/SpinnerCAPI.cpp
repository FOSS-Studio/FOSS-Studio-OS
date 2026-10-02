#include "SpinnerCAPI.hpp"
#include "Spinner.hpp"
using rootos::Spinner;
namespace { inline Spinner* c(uint64_t h){return reinterpret_cast<Spinner*>(h);} }
extern "C" {
uint64_t spinner_create() { return reinterpret_cast<uint64_t>(new Spinner()); }
void spinner_add_item(uint64_t h, const char* i) { if(auto* p=c(h)) p->addItem(i?i:""); }
void spinner_set_selected(uint64_t h, int32_t i) { if(auto* p=c(h)) p->setSelected(i); }
int32_t spinner_get_selected(uint64_t h) { auto* p=c(h); return p?p->getSelected():0; }
void spinner_set_on_selected_callback(uint64_t h, SpinnerChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnSelectedCallback(cb, ctx); }
}
