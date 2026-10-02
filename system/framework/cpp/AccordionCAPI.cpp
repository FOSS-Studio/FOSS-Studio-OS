#include "AccordionCAPI.hpp"
#include "Accordion.hpp"
using rootos::Accordion;
namespace { inline Accordion* c(uint64_t h){return reinterpret_cast<Accordion*>(h);} }
extern "C" {
uint64_t accordion_create() { return reinterpret_cast<uint64_t>(new Accordion()); }
void accordion_add_item(uint64_t h, const char* t, const char* ct) { if(auto* p=c(h)) p->addItem(t?t:"", ct?ct:""); }
void accordion_toggle_item(uint64_t h, int32_t i) { if(auto* p=c(h)) p->toggleItem(i); }
}
