#include "TextClockCAPI.hpp"
#include "TextClock.hpp"
using rootos::TextClock;
namespace { inline TextClock* c(uint64_t h){return reinterpret_cast<TextClock*>(h);} }
extern "C" {
uint64_t textclock_create() { return reinterpret_cast<uint64_t>(new TextClock()); }
void textclock_set_format(uint64_t h, const char* f) { if(auto* p=c(h)) p->setFormat(f?f:""); }
void textclock_set_text_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setTextColor(r,g,b); }
void textclock_set_text_size(uint64_t h, float s) { if(auto* p=c(h)) p->setTextSize(s); }
void textclock_set_show_date(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setShowDate(s!=0); }
}
