// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "bootanim.h"

#include "boot_text.h"

#include <stdlib.h>
#include <string.h>

namespace {
constexpr uint32_t kSteps = uint32_t(BootAnim::kSharpenNs / BootAnim::kStepNs);

// Reduz (ou amplia) o texto para tw x th pela media dos pixels de origem de cada destino.
void scale_text(uint8_t* dst, uint32_t stride, uint32_t tw, uint32_t th) {
    for (uint32_t y = 0; y < th; y++) {
        const uint32_t y0 = y * kBootTextH / th;
        uint32_t y1 = (y + 1) * kBootTextH / th;
        if (y1 <= y0) y1 = y0 + 1;
        for (uint32_t x = 0; x < tw; x++) {
            const uint32_t x0 = x * kBootTextW / tw;
            uint32_t x1 = (x + 1) * kBootTextW / tw;
            if (x1 <= x0) x1 = x0 + 1;
            uint32_t sum = 0;
            for (uint32_t j = y0; j < y1; j++)
                for (uint32_t i = x0; i < x1; i++) sum += kBootText[j * kBootTextW + i];
            dst[size_t(y) * stride + x] = uint8_t(sum / ((x1 - x0) * (y1 - y0)));
        }
    }
}

// Media movel de raio r numa linha de n valores separados por step; fora da linha conta zero.
void box_line(const uint8_t* in, uint8_t* out, uint32_t n, size_t step, uint32_t r) {
    const uint32_t d = 2 * r + 1;
    uint32_t sum = 0;
    for (uint32_t i = 0; i < r && i < n; i++) sum += in[i * step];
    for (uint32_t i = 0; i < n; i++) {
        if (i + r < n) sum += in[(i + r) * step];
        out[i * step] = uint8_t(sum / d);
        if (i >= r) sum -= in[(i - r) * step];
    }
}
}  // namespace

BootAnim::~BootAnim() {
    free(px_);
    free(mask_);
}

bool BootAnim::start(Scene& scene, uint64_t now_ns) {
    w_ = scene.width();
    h_ = scene.height();
    uint32_t tw = w_ * 7 / 10;
    if (tw > kBootTextW) tw = kBootTextW;
    uint32_t th = tw * kBootTextH / kBootTextW;
    if (tw == 0) tw = 1;
    if (th == 0) th = 1;
    radius_ = th / 2;
    const uint32_t margin = radius_ * 3;  // tres passadas: o borrao anda ate 3 raios
    tw_ = tw;
    th_ = th;
    cw_ = tw * kZoom / 100 + 2 * margin;  // cabe o maior; o que passa da tela e cortado
    ch_ = th * kZoom / 100 + 2 * margin;
    cx_ = (int32_t(w_) - int32_t(cw_)) / 2;
    cy_ = (int32_t(h_) - int32_t(ch_)) / 2;

    px_ = static_cast<uint8_t*>(calloc(size_t(w_) * h_, 4));
    mask_ = static_cast<uint8_t*>(calloc(size_t(cw_) * ch_, 2));
    if (!px_ || !mask_ || !scene.create(kLayerId, 0, kBand, kLayerOpaque)) {
        free(px_);
        free(mask_);
        px_ = mask_ = nullptr;
        return false;
    }
    for (size_t i = 0; i < size_t(w_) * h_; i++) px_[i * 4 + 3] = 0xFF;
    scene.set_buffer(kLayerId, px_, w_ * 4, w_, h_);
    scene.set_visible(kLayerId, true);
    t0_ = now_ns;
    step_ = 0;
    return true;
}

// step 0 = so preto; kSteps = nitido. No meio, o texto encolhe, o raio do borrao cai e o branco aparece.
void BootAnim::draw(Scene& scene, uint32_t step) {
    const uint32_t left = kSteps - step;
    const uint32_t r = (radius_ * left * left + kSteps * kSteps / 2) / (kSteps * kSteps);
    const size_t n = size_t(cw_) * ch_;
    uint8_t* out = mask_;
    uint8_t* tmp = mask_ + n;
    const uint32_t zoom = (kZoom - 100) * left * left;  // em % x kSteps^2
    const uint32_t tw = tw_ + tw_ * zoom / (100 * kSteps * kSteps);
    const uint32_t th = th_ + th_ * zoom / (100 * kSteps * kSteps);
    memset(out, 0, n);
    scale_text(out + size_t((ch_ - th) / 2) * cw_ + (cw_ - tw) / 2, cw_, tw, th);
    if (r > 0) {
        for (int pass = 0; pass < 3; pass++) {
            for (uint32_t y = 0; y < ch_; y++) box_line(out + size_t(y) * cw_, tmp + size_t(y) * cw_, cw_, 1, r);
            for (uint32_t x = 0; x < cw_; x++) box_line(tmp + x, out + x, ch_, cw_, r);
        }
    }
    // Espalhado, o branco fica fraco: o ganho mantem o borrao visivel. A entrada e suave no primeiro terco.
    const uint32_t gain = radius_ ? 256 + 384 * r / radius_ : 256;  // 1x a 2,5x
    uint32_t fade = step * 3 * 256 / kSteps;
    if (fade > 256) fade = 256;
    for (uint32_t y = 0; y < ch_; y++) {
        const int32_t sy = cy_ + int32_t(y);
        if (sy < 0 || sy >= int32_t(h_)) continue;
        for (uint32_t x = 0; x < cw_; x++) {
            const int32_t sx = cx_ + int32_t(x);
            if (sx < 0 || sx >= int32_t(w_)) continue;
            uint32_t v = out[size_t(y) * cw_ + x] * gain >> 8;
            if (v > 255) v = 255;
            v = v * fade >> 8;
            uint8_t* p = px_ + (size_t(sy) * w_ + uint32_t(sx)) * 4;
            p[0] = p[1] = p[2] = uint8_t(v);
        }
    }
    scene.damage_layer(kLayerId, cx_, cy_, cw_, ch_);
}

void BootAnim::stop(Scene& scene) {
    scene.destroy(kLayerId);
    free(px_);
    free(mask_);
    px_ = mask_ = nullptr;
}

void BootAnim::advance(Scene& scene, uint64_t now_ns, bool app_shown) {
    if (!px_) return;
    const uint64_t t = now_ns > t0_ ? now_ns - t0_ : 0;
    if ((app_shown && t >= kSharpenNs + kHoldNs) || t >= kGiveUpNs) {
        stop(scene);
        return;
    }
    uint64_t s = t * kSteps / kSharpenNs + 1;
    if (s > kSteps) s = kSteps;
    if (uint32_t(s) != step_) {
        step_ = uint32_t(s);
        draw(scene, step_);
    }
}

int BootAnim::wait_ms(uint64_t now_ns, bool app_shown) const {
    if (!px_) return -1;
    const uint64_t t = now_ns > t0_ ? now_ns - t0_ : 0;
    uint64_t next;
    if (step_ < kSteps) next = t + kStepNs;
    else next = app_shown ? kSharpenNs + kHoldNs : kGiveUpNs;
    return next > t ? int((next - t + 999999) / 1000000) : 0;
}
