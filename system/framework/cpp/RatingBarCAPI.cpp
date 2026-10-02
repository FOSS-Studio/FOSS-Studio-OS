#include "RatingBarCAPI.hpp"
#include "RatingBar.hpp"
using rootos::RatingBar;
namespace { inline RatingBar* c(uint64_t h){return reinterpret_cast<RatingBar*>(h);} }
extern "C" {
uint64_t ratingbar_create() { return reinterpret_cast<uint64_t>(new RatingBar()); }
void ratingbar_set_rating(uint64_t h, float r) { if(auto* p=c(h)) p->setRating(r); }
float ratingbar_get_rating(uint64_t h) { auto* p=c(h); return p?p->getRating():0; }
void ratingbar_set_stars(uint64_t h, int32_t s) { if(auto* p=c(h)) p->setStars(s); }
void ratingbar_set_star_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setStarColor(r,g,b); }
void ratingbar_set_empty_color(uint64_t h, int32_t r,int32_t g,int32_t b) { if(auto* p=c(h)) p->setEmptyColor(r,g,b); }
void ratingbar_set_on_changed_callback(uint64_t h, RatingBarChangeCallback cb, void* ctx) { if(auto* p=c(h)) p->setOnChangedCallback(cb, ctx); }
}
