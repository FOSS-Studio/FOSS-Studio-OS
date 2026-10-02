#include "NumberPickerCAPI.hpp"
#include "NumberPicker.hpp"
using rootos::NumberPicker;
namespace { inline NumberPicker* c(uint64_t h){return reinterpret_cast<NumberPicker*>(h);} }
extern "C" {
uint64_t numberpicker_create() { return reinterpret_cast<uint64_t>(new NumberPicker()); }
void numberpicker_set_value(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setValue(v); }
int32_t numberpicker_get_value(uint64_t h) { auto* p=c(h); return p?p->getValue():0; }
void numberpicker_set_min(uint64_t h, int32_t m) { if(auto* p=c(h)) p->setMin(m); }
void numberpicker_set_max(uint64_t h, int32_t m) { if(auto* p=c(h)) p->setMax(m); }
void numberpicker_set_step(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setStep(s); }
void numberpicker_increment(uint64_t h) { if(auto* p=c(h)) p->increment(); }
void numberpicker_decrement(uint64_t h) { if(auto* p=c(h)) p->decrement(); }
void numberpicker_set_on_changed_callback(uint64_t h, NumberPickerChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
