// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "grid.h"

namespace {
constexpr int32_t kTarget = 150, kMaxCols = 8, kMaxDim = 16384;
}

GridLayout grid_layout(int32_t w, int32_t h, uint32_t count) {
    GridLayout g{};
    g.w = w;
    g.h = h;
    g.count = count;
    if (w <= 0 || h <= 0 || w > kMaxDim || h > kMaxDim || count == 0) return g;
    int32_t cols = w / kTarget;
    if (cols < 1) cols = 1;
    if (cols > kMaxCols) cols = kMaxCols;
    g.cols = cols;
    g.cell_w = w / cols;
    g.cell_h = g.cell_w * 115 / 100;
    if (g.cell_h < 1) g.cell_h = 1;
    g.rows = int32_t((uint64_t(count) + uint64_t(cols) - 1) / uint64_t(cols));
    g.top = h / 12;
    if (g.top < 24) g.top = 24;
    if (g.top > 96) g.top = 96;
    const int64_t content = int64_t(g.top) + int64_t(g.rows) * g.cell_h;
    g.content_h = content > INT32_MAX ? INT32_MAX : int32_t(content);
    g.max_scroll = g.content_h > h ? g.content_h - h : 0;
    return g;
}

int32_t grid_clamp_scroll(const GridLayout& g, int32_t scroll) {
    if (scroll < 0) return 0;
    return scroll > g.max_scroll ? g.max_scroll : scroll;
}

bool grid_cell_rect(const GridLayout& g, uint32_t i, int32_t scroll, int32_t* x, int32_t* y, int32_t* cw, int32_t* ch) {
    if (g.cols == 0 || i >= g.count) return false;
    const int32_t col = int32_t(i % uint32_t(g.cols)), row = int32_t(i / uint32_t(g.cols));
    *x = col * g.cell_w;
    *y = int32_t(int64_t(g.top) + int64_t(row) * g.cell_h - scroll);
    *cw = g.cell_w;
    *ch = g.cell_h;
    return true;
}

int32_t grid_hit(const GridLayout& g, int32_t x, int32_t y, int32_t scroll) {
    if (g.cols == 0 || x < 0 || x >= g.cols * g.cell_w || y < 0 || y >= g.h) return -1;
    const int64_t ry = int64_t(y) + scroll - g.top;
    if (ry < 0) return -1;
    const int64_t row = ry / g.cell_h;
    if (row >= g.rows) return -1;
    const int64_t i = row * g.cols + x / g.cell_w;
    return i < int64_t(g.count) ? int32_t(i) : -1;
}
