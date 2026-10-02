#include "TimePickerCAPI.hpp"
#include "TimePicker.hpp"
using rootos::TimePicker;
namespace { inline TimePicker* c(uint64_t h){return reinterpret_cast<TimePicker*>(h);} }
extern "C" {
uint64_t timepicker_create() { return reinterpret_cast<uint64_t>(new TimePicker()); }
void timepicker_set_hour(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setHour(v); }
void timepicker_set_minute(uint64_t h, int32_t v) { if(auto* p=c(h)) p->setMinute(v); }
int32_t timepicker_get_hour(uint64_t h) { auto* p=c(h); return p?p->getHour():0; }
int32_t timepicker_get_minute(uint64_t h) { auto* p=c(h); return p?p->getMinute():0; }
void timepicker_set_24h(uint64_t h, int32_t v) { if(auto* p=c(h)) p->set24h(v!=0); }
}
