#include "ImageViewCAPI.hpp"
#include "ImageView.hpp"
using rootos::ImageView;
namespace { inline ImageView* c(uint64_t h){return reinterpret_cast<ImageView*>(h);} }
extern "C" {
uint64_t imageview_create() { return reinterpret_cast<uint64_t>(new ImageView()); }
void imageview_set_src(uint64_t h, const char* s) { if(auto* p=c(h)) p->setSrc(s?s:""); }
}
