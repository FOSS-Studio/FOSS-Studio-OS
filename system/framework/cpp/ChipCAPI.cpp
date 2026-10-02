#include "ChipCAPI.hpp"
#include "Chip.hpp"
using rootos::Chip;
namespace { inline Chip* c(uint64_t h){return reinterpret_cast<Chip*>(h);} }
extern "C" {
uint64_t chip_create() { return reinterpret_cast<uint64_t>(new Chip()); }
void chip_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
void chip_set_selected(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setSelected(s!=0); }
int32_t chip_is_selected(uint64_t h) { auto* p=c(h); return (p&&p->isSelected())?1:0; }
void chip_set_closeable(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setCloseable(v!=0); }
void chip_set_selected_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setSelectedColor(r,g,b); }
void chip_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setTextColor(r,g,b); }
}
