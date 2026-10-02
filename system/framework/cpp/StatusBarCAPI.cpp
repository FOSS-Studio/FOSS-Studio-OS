#include "StatusBarCAPI.hpp"
#include "StatusBar.hpp"
using rootos::StatusBar;
namespace { inline StatusBar* c(uint64_t h){return reinterpret_cast<StatusBar*>(h);} }
extern "C" {
uint64_t statusbar_create() { return reinterpret_cast<uint64_t>(new StatusBar()); }
void statusbar_set_time(uint64_t h, const char* t) { if(auto* p=c(h)) p->setTime(t?t:""); }
void statusbar_set_battery(uint64_t h, int32_t b) { if(auto* p=c(h)) p->setBattery(b); }
void statusbar_set_wifi(uint64_t h, int32_t w) { if(auto* p=c(h)) p->setWifi(w!=0); }
void statusbar_set_signal(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setSignal(s!=0); }
}
