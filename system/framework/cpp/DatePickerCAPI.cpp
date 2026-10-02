#include "DatePickerCAPI.hpp"
#include "DatePicker.hpp"
using rootos::DatePicker;
namespace { inline DatePicker* c(uint64_t h){return reinterpret_cast<DatePicker*>(h);} }
extern "C" {
uint64_t datepicker_create() { return reinterpret_cast<uint64_t>(new DatePicker()); }
void datepicker_set_day(uint64_t h, int32_t d) { if(auto* p=c(h)) p->setDay(d); }
void datepicker_set_month(uint64_t h, int32_t m) { if(auto* p=c(h)) p->setMonth(m); }
void datepicker_set_year(uint64_t h, int32_t y) { if(auto* p=c(h)) p->setYear(y); }
int32_t datepicker_get_day(uint64_t h) { auto* p=c(h); return p?p->getDay():0; }
int32_t datepicker_get_month(uint64_t h) { auto* p=c(h); return p?p->getMonth():0; }
int32_t datepicker_get_year(uint64_t h) { auto* p=c(h); return p?p->getYear():0; }
void datepicker_set_on_changed_callback(uint64_t h, DatePickerChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
