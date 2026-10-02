#include "SeekBarCAPI.hpp"
#include "SeekBar.hpp"
using rootos::SeekBar;
namespace { inline SeekBar* c(uint64_t h){return reinterpret_cast<SeekBar*>(h);} }
extern "C" {
uint64_t seekbar_create() { return reinterpret_cast<uint64_t>(new SeekBar()); }
void seekbar_set_value(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setValue(v); }
int32_t seekbar_get_value(uint64_t h) { auto* p=c(h); return p?p->getValue():0; }
void seekbar_set_min(uint64_t h, int32_t m) { if(auto* p=c(h)) p->setMin(m); }
void seekbar_set_max(uint64_t h, int32_t m) { if(auto* p=c(h)) p->setMax(m); }
void seekbar_set_fill_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setFillColor(r,g,b); }
void seekbar_set_thumb_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setThumbColor(r,g,b); }
void seekbar_set_show_value(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setShowValue(s!=0); }
void seekbar_set_on_changed_callback(uint64_t h, SeekBarChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
