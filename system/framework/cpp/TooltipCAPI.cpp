#include "TooltipCAPI.hpp"
#include "Tooltip.hpp"
using rootos::Tooltip;
namespace { inline Tooltip* c(uint64_t h){return reinterpret_cast<Tooltip*>(h);} }
extern "C" {
uint64_t tooltip_create() { return reinterpret_cast<uint64_t>(new Tooltip()); }
void tooltip_set_text(uint64_t h, const char* t) { if(auto* p=c(h)) p->setText(t?t:""); }
void tooltip_set_arrow_dir(uint64_t h, int32_t d) { if(auto* p=c(h)) p->setArrowDir(d); }
}
