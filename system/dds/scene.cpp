// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "scene.h"

#include "blend.h"

#include <string.h>

namespace {
constexpr uint32_t kBlack = 0xFF000000u;

int64_t clamp64(int64_t v, int64_t lo, int64_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Curva em Q16: t de 0 a 65536 -> 0 a 65536.
int64_t ease(Curve c, int64_t t) {
    if (c == Curve::Linear) return t;
    const int64_t sq = (t * t) >> 16;
    return (sq * (3 * 65536 - 2 * t)) >> 16;  // 3t^2 - 2t^3
}
}  // namespace

// ---- Damage

void Damage::add(const Rect& in) {
    if (rect_empty(in)) return;
    for (uint32_t i = 0; i < n_; i++)
        if (rect_has(r_[i], in)) return;
    uint32_t k = 0;
    for (uint32_t i = 0; i < n_; i++)
        if (!rect_has(in, r_[i])) r_[k++] = r_[i];
    n_ = k;
    r_[n_++] = in;
    // Passou do limite? Funde o par que menos area nova cobre.
    while (n_ > kDamageMax) {
        uint32_t ba = 0, bb = 1;
        int64_t best = 0;
        bool have = false;
        for (uint32_t a = 0; a < n_; a++)
            for (uint32_t b = a + 1; b < n_; b++) {
                const int64_t cost = rect_area(rect_or(r_[a], r_[b])) - rect_area(r_[a]) - rect_area(r_[b]);
                if (!have || cost < best) {
                    have = true;
                    best = cost;
                    ba = a;
                    bb = b;
                }
            }
        const Rect m = rect_or(r_[ba], r_[bb]);
        uint32_t j = 0;  // o fundido entra; o que ele cobre sai
        for (uint32_t i = 0; i < n_; i++)
            if (i != ba && i != bb && !rect_has(m, r_[i])) r_[j++] = r_[i];
        r_[j++] = m;
        n_ = j;
    }
}

// ---- Scene

Scene::Scene(uint32_t w, uint32_t h) : w_(w), h_(h), n_(0), nanim_(0), seq_(0), drawn_(0), order_ok_(true) {
    memset(layers_, 0, sizeof layers_);
    memset(order_, 0, sizeof order_);
    damage_all();
}

int Scene::find(uint32_t id) const {
    for (uint32_t i = 0; i < kSceneLayers; i++)
        if (layers_[i].used && layers_[i].id == id) return int(i);
    return -1;
}

Rect Scene::bounds(const Layer& l) const {
    int64_t dw = l.w, dh = l.h;
    int64_t x = l.x, y = l.y;
    if (l.scale != kScaleOne) {
        const int64_t sw = (int64_t(l.w) * l.scale) / kScaleOne, sh = (int64_t(l.h) * l.scale) / kScaleOne;
        x += (dw - sw) >> 1;
        y += (dh - sh) >> 1;
        dw = sw < 1 ? 1 : sw;
        dh = sh < 1 ? 1 : sh;
    }
    return Rect{int32_t(x), int32_t(y), int32_t(x + dw), int32_t(y + dh)};
}

bool Scene::to_local(uint32_t id, int32_t x, int32_t y, int32_t* lx, int32_t* ly) const {
    const int i = find(id);
    if (i < 0) return false;
    const Layer& l = layers_[i];
    const Rect b = bounds(l);
    const int64_t bw = b.x1 - b.x0, bh = b.y1 - b.y0;
    *lx = int32_t(int64_t(x - b.x0) * l.w / bw);
    *ly = int32_t(int64_t(y - b.y0) * l.h / bh);
    return true;
}

bool Scene::hit(int32_t x, int32_t y, uint32_t* id, int32_t* lx, int32_t* ly) {
    if (!order_ok_) resort();
    for (uint32_t k = n_; k-- > 0;) {
        const Layer& l = layers_[order_[k]];
        if (!l.visible || !l.px || l.opacity == 0) continue;
        const Rect b = bounds(l);
        if (x < b.x0 || x >= b.x1 || y < b.y0 || y >= b.y1) continue;
        *id = l.id;
        return to_local(l.id, x, y, lx, ly);
    }
    return false;
}

bool Scene::top_visible(uint32_t band, uint32_t* id) {
    if (!order_ok_) resort();
    for (uint32_t k = n_; k-- > 0;) {
        const Layer& l = layers_[order_[k]];
        if (l.band != band || !l.visible || !l.px || l.opacity == 0) continue;
        *id = l.id;
        return true;
    }
    return false;
}

bool Scene::top_visible_any(uint32_t* id) {
    if (!order_ok_) resort();
    for (uint32_t k = n_; k-- > 0;) {
        const Layer& l = layers_[order_[k]];
        if (!l.visible || !l.px || l.opacity == 0) continue;
        *id = l.id;
        return true;
    }
    return false;
}

bool Scene::touchable(uint32_t id) const {
    const int i = find(id);
    if (i < 0) return false;
    const Layer& l = layers_[i];
    return l.visible && l.px && l.opacity > 0;
}

void Scene::damage_rect(const Rect& r) {
    dmg_.add(rect_and(r, Rect{0, 0, int32_t(w_), int32_t(h_)}));
}
void Scene::damage_all() { damage_rect(Rect{0, 0, int32_t(w_), int32_t(h_)}); }

void Scene::resort() {
    uint32_t k = 0;
    for (uint32_t i = 0; i < kSceneLayers; i++)
        if (layers_[i].used) order_[k++] = uint16_t(i);
    for (uint32_t i = 1; i < k; i++) {  // insercao: no maximo 384 e quase sempre ja em ordem
        const uint16_t v = order_[i];
        uint32_t j = i;
        while (j > 0) {
            const Layer& p = layers_[order_[j - 1]];
            const Layer& c = layers_[v];
            if (p.band < c.band || (p.band == c.band && p.seq < c.seq)) break;
            order_[j] = order_[j - 1];
            j--;
        }
        order_[j] = v;
    }
    order_ok_ = true;
}

bool Scene::create(uint32_t id, uint32_t uid, uint32_t band, uint32_t flags) {
    if (find(id) >= 0 || n_ == kSceneLayers) return false;
    for (uint32_t i = 0; i < kSceneLayers; i++) {
        if (layers_[i].used) continue;
        Layer& l = layers_[i];
        memset(&l, 0, sizeof l);
        l.used = true;
        l.visible = true;
        l.opaque = (flags & kLayerOpaque) != 0;
        l.secure = (flags & kLayerSecure) != 0;
        l.id = id;
        l.uid = uid;
        l.band = band;
        l.seq = ++seq_;
        l.opacity = 255;
        l.scale = kScaleOne;
        n_++;
        order_ok_ = false;
        return true;
    }
    return false;
}

void Scene::destroy(uint32_t id) {
    const int i = find(id);
    if (i < 0) return;
    Layer& l = layers_[i];
    dirty_layer(l);
    for (uint32_t p = 0; p < kAnimProps; p++)
        if (l.anim[p].on) nanim_--;
    memset(&l, 0, sizeof l);
    n_--;
    order_ok_ = false;
}

bool Scene::set_buffer(uint32_t id, const uint8_t* px, uint32_t stride, uint32_t w, uint32_t h) {
    const int i = find(id);
    if (i < 0) return false;
    if (px && (w == 0 || h == 0 || stride < w * 4u)) return false;
    Layer& l = layers_[i];
    dirty_layer(l);  // o que havia
    l.px = px;
    l.stride = px ? stride : 0;
    l.w = px ? w : 0;
    l.h = px ? h : 0;
    dirty_layer(l);  // o que passa a haver (a camada inteira: o buffer pode ter mudado de lugar)
    l.changed = Rect{0, 0, int32_t(l.w), int32_t(l.h)};
    return true;
}

bool Scene::swap_buffer(uint32_t id, const uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, const Rect& dmg, bool full) {
    const int i = find(id);
    if (i < 0) return false;
    Layer& l = layers_[i];
    if (full || !px || !l.px || l.w != w || l.h != h) return set_buffer(id, px, stride, w, h);
    if (stride < w * 4u) return false;
    l.px = px;
    l.stride = stride;
    return damage_layer(id, dmg.x0, dmg.y0, uint32_t(dmg.x1 - dmg.x0 > 0 ? dmg.x1 - dmg.x0 : 0), uint32_t(dmg.y1 - dmg.y0 > 0 ? dmg.y1 - dmg.y0 : 0));
}

bool Scene::damage_layer(uint32_t id, int32_t x, int32_t y, uint32_t w, uint32_t h) {
    const int i = find(id);
    if (i < 0) return false;
    Layer& l = layers_[i];
    const Rect part = rect_and(Rect{x, y, int32_t(int64_t(x) + w), int32_t(int64_t(y) + h)}, Rect{0, 0, int32_t(l.w), int32_t(l.h)});
    if (!rect_empty(part)) l.changed = rect_empty(l.changed) ? part : rect_or(l.changed, part);  // mesmo escondida
    if (!l.visible || !l.px || l.opacity == 0) return true;
    const Rect b = bounds(l);
    if (l.scale != kScaleOne) {  // com escala a area do buffer nao mapeia 1 para 1: a camada toda
        damage_rect(b);
        return true;
    }
    const Rect area = rect_and(Rect{x, y, int32_t(int64_t(x) + w), int32_t(int64_t(y) + h)}, Rect{0, 0, int32_t(l.w), int32_t(l.h)});
    if (!rect_empty(area)) damage_rect(Rect{b.x0 + area.x0, b.y0 + area.y0, b.x0 + area.x1, b.y0 + area.y1});
    return true;
}

bool Scene::set_visible(uint32_t id, bool v) {
    const int i = find(id);
    if (i < 0) return false;
    Layer& l = layers_[i];
    if (l.visible == v) return true;
    dirty_layer(l);
    l.visible = v;
    dirty_layer(l);
    return true;
}

bool Scene::set_band(uint32_t id, uint32_t band) {
    const int i = find(id);
    if (i < 0) return false;
    Layer& l = layers_[i];
    if (l.band == band) return true;
    l.band = band;
    l.seq = ++seq_;
    order_ok_ = false;
    dirty_layer(l);
    return true;
}

bool Scene::raise(uint32_t id) {
    const int i = find(id);
    if (i < 0) return false;
    layers_[i].seq = ++seq_;
    order_ok_ = false;
    dirty_layer(layers_[i]);
    return true;
}

bool Scene::move(uint32_t id, int32_t x, int32_t y) {
    const int i = find(id);
    if (i < 0) return false;
    Layer& l = layers_[i];
    if (l.x == x && l.y == y) return true;
    dirty_layer(l);
    l.x = x;
    l.y = y;
    dirty_layer(l);
    return true;
}

bool Scene::set_opacity(uint32_t id, uint32_t o) {
    const int i = find(id);
    if (i < 0 || o > 255) return false;
    Layer& l = layers_[i];
    if (l.opacity == o) return true;
    // opacidade 0 some: sujar com o valor antigo cobre a saida; com o novo, a entrada
    dirty_layer(l);
    l.opacity = o;
    dirty_layer(l);
    return true;
}

bool Scene::set_scale(uint32_t id, uint32_t milli) {
    const int i = find(id);
    if (i < 0 || milli < 1 || milli > 10000) return false;
    Layer& l = layers_[i];
    if (l.scale == milli) return true;
    dirty_layer(l);
    l.scale = milli;
    dirty_layer(l);
    return true;
}

void Scene::set_anim_value(Layer& l, uint32_t prop, int64_t x, int64_t y) {
    if (prop == kPropPosition) {
        if (l.x != int32_t(x) || l.y != int32_t(y)) move(l.id, int32_t(x), int32_t(y));
    } else if (prop == kPropOpacity) {
        set_opacity(l.id, uint32_t(clamp64(x, 0, 255)));
    } else {
        set_scale(l.id, uint32_t(clamp64(x, 1, 10000)));
    }
}

bool Scene::animate(uint32_t id, uint32_t prop, int32_t tx, int32_t ty, uint32_t dur_ms, Curve c, uint64_t now_ns) {
    const int i = find(id);
    if (i < 0 || prop < 1 || prop > kAnimProps) return false;
    if (prop == kPropOpacity && (tx < 0 || tx > 255)) return false;
    if (prop == kPropScale && (tx < 1 || tx > 10000)) return false;
    Layer& l = layers_[i];
    Anim& a = l.anim[prop - 1];
    if (a.on) {
        a.on = false;
        nanim_--;
    }
    if (dur_ms == 0) {
        set_anim_value(l, prop, tx, ty);
        return true;
    }
    a.fx = prop == kPropPosition ? l.x : (prop == kPropOpacity ? int64_t(l.opacity) : int64_t(l.scale));
    a.fy = prop == kPropPosition ? l.y : 0;
    a.tx = tx;
    a.ty = prop == kPropPosition ? ty : 0;
    if (a.fx == a.tx && a.fy == a.ty) return true;  // ja la
    a.start = now_ns;
    a.dur = uint64_t(dur_ms) * 1000000ull;
    a.curve = c;
    a.on = true;
    nanim_++;
    return true;
}

void Scene::advance(uint64_t now_ns) {
    if (nanim_ == 0) return;
    for (uint32_t i = 0; i < kSceneLayers; i++) {
        Layer& l = layers_[i];
        if (!l.used) continue;
        for (uint32_t p = 0; p < kAnimProps; p++) {
            Anim& a = l.anim[p];
            if (!a.on) continue;
            const uint64_t el = now_ns > a.start ? now_ns - a.start : 0;
            if (el >= a.dur) {
                a.on = false;
                nanim_--;
                set_anim_value(l, p + 1, a.tx, a.ty);
                continue;
            }
            const int64_t t = int64_t((el << 16) / a.dur);
            const int64_t e = ease(a.curve, t);
            set_anim_value(l, p + 1, a.fx + (((a.tx - a.fx) * e) >> 16), a.fy + (((a.ty - a.fy) * e) >> 16));
        }
    }
}

bool Scene::bounds_of(uint32_t id, Rect* out) const {
    const int i = find(id);
    if (i < 0) return false;
    *out = bounds(layers_[i]);
    return true;
}
bool Scene::opacity_of(uint32_t id, uint32_t* o) const {
    const int i = find(id);
    if (i < 0) return false;
    *o = layers_[i].opacity;
    return true;
}
bool Scene::scale_of(uint32_t id, uint32_t* s) const {
    const int i = find(id);
    if (i < 0) return false;
    *s = layers_[i].scale;
    return true;
}
bool Scene::pos_of(uint32_t id, int32_t* x, int32_t* y) const {
    const int i = find(id);
    if (i < 0) return false;
    *x = layers_[i].x;
    *y = layers_[i].y;
    return true;
}

// ---- composicao

bool Scene::alone(uint32_t id) const {
    const int me = find(id);
    if (me < 0) return false;
    for (uint32_t i = 0; i < kSceneLayers; i++) {
        const Layer& l = layers_[i];
        if (int(i) != me && l.used && l.visible && l.px && l.opacity != 0 && l.band <= layers_[me].band) return false;
    }
    return true;
}

uint32_t Scene::draw_list(DrawItem* out) {
    if (!order_ok_) resort();
    uint32_t n = 0;
    for (uint32_t k = 0; k < n_; k++) {
        Layer& l = layers_[order_[k]];
        if (!l.visible || !l.px || l.opacity == 0) continue;
        out[n++] = DrawItem{l.id, l.px, l.stride, l.w, l.h, bounds(l), l.opacity, l.opaque, l.changed};
        l.changed = Rect{0, 0, 0, 0};
    }
    return n;
}

uint32_t Scene::take_damage(Rect out[kDamageMax]) {
    const uint32_t n = dmg_.count();
    for (uint32_t i = 0; i < n; i++) out[i] = dmg_.at(i);
    dmg_.clear();
    return n;
}

uint32_t Scene::compose(uint8_t* dst, uint32_t stride, Rect out[kDamageMax]) {
    drawn_ = 0;
    const uint32_t n = dmg_.count();
    if (n == 0) return 0;
    if (!order_ok_) resort();
    for (uint32_t i = 0; i < n; i++) {
        out[i] = dmg_.at(i);
        draw_rect(out[i], dst, stride);
    }
    dmg_.clear();
    return n;
}

void Scene::draw_rect(const Rect& d, uint8_t* dst, uint32_t stride) {
    // Camadas que tocam d, de tras para a frente. A mais alta que cobre d inteiro com pixels
    // opacos esconde tudo o que esta abaixo dela: comeca nela.
    uint16_t list[kSceneLayers];
    uint32_t cnt = 0;
    int start = -1;
    for (uint32_t k = 0; k < n_; k++) {
        const Layer& l = layers_[order_[k]];
        if (!l.visible || !l.px || l.opacity == 0) continue;
        const Rect b = bounds(l);
        if (rect_empty(rect_and(b, d))) continue;
        if (l.opaque && l.opacity == 255 && rect_has(b, d)) start = int(cnt);
        list[cnt++] = order_[k];
    }
    if (start < 0) {  // nada cobre: o fundo e preto
        for (int32_t y = d.y0; y < d.y1; y++) {
            uint32_t* row = reinterpret_cast<uint32_t*>(dst + size_t(y) * stride) + d.x0;
            for (int32_t x = 0; x < d.x1 - d.x0; x++) row[x] = kBlack;
        }
        start = 0;
    }
    for (uint32_t k = uint32_t(start); k < cnt; k++) {
        draw_layer(layers_[list[k]], d, dst, stride);
        drawn_++;
    }
}

void Scene::draw_layer(const Layer& l, const Rect& d, uint8_t* dst, uint32_t stride) {
    if (l.scale != kScaleOne) return draw_scaled(l, d, dst, stride);
    const Rect b = bounds(l);
    const Rect c = rect_and(b, d);
    const bool solid = l.opaque && l.opacity == 255;
    const uint32_t amask = l.opaque ? 0xFF000000u : 0u;
    for (int32_t y = c.y0; y < c.y1; y++) {
        const uint32_t* s = reinterpret_cast<const uint32_t*>(l.px + size_t(y - b.y0) * l.stride) + (c.x0 - b.x0);
        uint32_t* o = reinterpret_cast<uint32_t*>(dst + size_t(y) * stride) + c.x0;
        const int32_t n = c.x1 - c.x0;
        if (solid) {
            for (int32_t x = 0; x < n; x++) o[x] = s[x] | 0xFF000000u;
        } else if (l.opacity == 255) {
            for (int32_t x = 0; x < n; x++) o[x] = px::over(s[x] | amask, o[x]);
        } else {
            const uint32_t op = l.opacity;
            for (int32_t x = 0; x < n; x++) o[x] = px::over(px::scale(s[x] | amask, op), o[x]);
        }
    }
}

void Scene::draw_scaled(const Layer& l, const Rect& d, uint8_t* dst, uint32_t stride) {
    const Rect b = bounds(l);
    const Rect c = rect_and(b, d);
    const int64_t dw = b.x1 - b.x0, dh = b.y1 - b.y0;
    const uint32_t amask = l.opaque ? 0xFF000000u : 0u;
    const uint32_t op = l.opacity;
    // Passo da origem por pixel de destino em Q16 (sem divisao por pixel); amostra no centro do
    // pixel de destino. Bilinear: primeiro a mistura vertical da linha (uma vez por linha de
    // destino, so nas colunas de origem que a linha usa), depois a horizontal por pixel.
    const int64_t xstep = (int64_t(l.w) << 16) / dw, ystep = (int64_t(l.h) << 16) / dh;
    const int64_t xmax = int64_t(l.w - 1) << 16;
    auto sx_of = [&](int32_t x) { return clamp64(xstep / 2 - 32768 + int64_t(x - b.x0) * xstep, 0, xmax); };
    const uint32_t xa = uint32_t(sx_of(c.x0) >> 16);
    uint32_t xb = uint32_t(sx_of(c.x1 - 1) >> 16) + 1;
    if (xb >= l.w) xb = l.w - 1;
    uint32_t tmp[16384];  // l.w <= 16384 (limite do protocolo)
    for (int32_t y = c.y0; y < c.y1; y++) {
        const int64_t sy = clamp64(ystep / 2 - 32768 + int64_t(y - b.y0) * ystep, 0, int64_t(l.h - 1) << 16);
        const uint32_t y0 = uint32_t(sy >> 16), y1 = y0 + 1 < l.h ? y0 + 1 : y0, fy = uint32_t((sy >> 8) & 255);
        const uint32_t* r0 = reinterpret_cast<const uint32_t*>(l.px + size_t(y0) * l.stride);
        const uint32_t* r1 = reinterpret_cast<const uint32_t*>(l.px + size_t(y1) * l.stride);
        const uint32_t* row = r0;
        if (fy != 0 && y1 != y0) {
            for (uint32_t i = xa; i <= xb; i++) tmp[i] = px::lerp(r0[i], r1[i], fy);
            row = tmp;
        }
        uint32_t* o = reinterpret_cast<uint32_t*>(dst + size_t(y) * stride);
        int64_t acc = xstep / 2 - 32768 + int64_t(c.x0 - b.x0) * xstep;
        for (int32_t x = c.x0; x < c.x1; x++, acc += xstep) {
            const int64_t sx = acc < 0 ? 0 : (acc > xmax ? xmax : acc);
            const uint32_t i0 = uint32_t(sx >> 16), i1 = i0 + 1 < l.w ? i0 + 1 : i0;
            uint32_t s = px::lerp(row[i0], row[i1], uint32_t((sx >> 8) & 255)) | amask;
            if (op != 255) s = px::scale(s, op);
            o[x] = px::over(s, o[x]);
        }
    }
}

void copy_rects(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        if (rect_empty(r[i])) continue;
        const size_t bytes = size_t(r[i].x1 - r[i].x0) * 4;
        for (int32_t y = r[i].y0; y < r[i].y1; y++)
            memcpy(fb + size_t(y) * fb_stride + size_t(r[i].x0) * 4, back + size_t(y) * back_stride + size_t(r[i].x0) * 4, bytes);
    }
}
