#include "ProgressBarCAPI.hpp"
#include "ProgressBar.hpp"
using rootos::ProgressBar;
namespace { inline ProgressBar* c(uint64_t h){return reinterpret_cast<ProgressBar*>(h);} }
extern "C" {
uint64_t progressbar_create() { return reinterpret_cast<uint64_t>(new ProgressBar()); }
void progressbar_set_progress(uint64_t h, int32_t p) { if(auto* v=c(h)) v->setProgress(p); }
int32_t progressbar_get_progress(uint64_t h) { auto* v=c(h); return v?v->getProgress():0; }
void progressbar_set_max(uint64_t h, int32_t m) { if(auto* v=c(h)) v->setMax(m); }
void progressbar_set_show_percent(uint64_t h, int32_t i) { if(auto* v=c(h)) v->setShowPercent(i!=0); }
void progressbar_set_indeterminate(uint64_t h, int32_t i) { if(auto* v=c(h)) v->setIndeterminate(i!=0); }
void progressbar_set_fill_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* v=c(h)) v->setFillColor(r,g,b); }
void progressbar_set_track_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* v=c(h)) v->setTrackColor(r,g,b); }
}
