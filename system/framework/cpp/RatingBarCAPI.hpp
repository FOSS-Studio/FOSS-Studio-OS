#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint64_t ratingbar_create();
void ratingbar_set_rating(uint64_t handle, float rating);
float ratingbar_get_rating(uint64_t handle);
void ratingbar_set_stars(uint64_t handle, int32_t stars);
void ratingbar_set_star_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
void ratingbar_set_empty_color(uint64_t handle, int32_t r, int32_t g, int32_t b);
typedef void (*RatingBarChangeCallback)(void* context);
void ratingbar_set_on_changed_callback(uint64_t handle, RatingBarChangeCallback callback, void* context);
#ifdef __cplusplus
}
#endif
