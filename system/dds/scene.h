// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A cena do compositor (docs/protocolo-dds.md, "Composicao e desempenho"): as camadas (uma por
// janela), onde estao, quanto se veem e como se animam, e a composicao de so o que mudou num
// buffer em RAM. Sem sockets, sem memfd e sem relogio: quem chama entrega os ponteiros dos
// buffers e o horario. O fbdev nunca e lido; copy_rects copia so as areas sujas para ele.
//
// Formato: BGRA pre-multiplicado de 32 bits. A tela de destino tem o tamanho da cena.
// Ordem de desenho: faixa (menor atras) e, dentro da faixa, a ordem de chegada ou de raise().
#pragma once
#include "msg.h"

#include <stddef.h>
#include <stdint.h>

struct Rect {
    int32_t x0, y0, x1, y1;  // [x0, x1) x [y0, y1)
};
inline bool rect_empty(const Rect& r) { return r.x1 <= r.x0 || r.y1 <= r.y0; }
inline Rect rect_and(const Rect& a, const Rect& b) {
    return Rect{a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1};
}
inline Rect rect_or(const Rect& a, const Rect& b) {
    return Rect{a.x0 < b.x0 ? a.x0 : b.x0, a.y0 < b.y0 ? a.y0 : b.y0, a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1};
}
inline bool rect_has(const Rect& outer, const Rect& in) {
    return outer.x0 <= in.x0 && outer.y0 <= in.y0 && outer.x1 >= in.x1 && outer.y1 >= in.y1;
}
inline int64_t rect_area(const Rect& r) { return rect_empty(r) ? 0 : int64_t(r.x1 - r.x0) * int64_t(r.y1 - r.y0); }

constexpr uint32_t kDamageMax = 8;       // retangulos sujos por quadro; passando disso, os mais vizinhos se fundem
constexpr uint32_t kSceneLayers = 384;   // igual a kMaxWindows do nucleo (48 conexoes x 8 janelas)
constexpr uint32_t kScaleOne = 1000;     // escala em milesimos
constexpr uint32_t kAnimProps = 3;       // posicao, opacidade, escala (ANIMATE 1 a 3)

// Retangulos sujos. Cabem kDamageMax; um novo que cabe num existente some, os que cabem no novo
// somem, e se ainda passar do limite o par de menor custo (area que sobra ao unir) se funde.
class Damage {
public:
    Damage() : n_(0) {}
    void add(const Rect& r);
    void clear() { n_ = 0; }
    uint32_t count() const { return n_; }
    const Rect& at(uint32_t i) const { return r_[i]; }

private:
    Rect r_[kDamageMax + 1];  // uma folga: o novo entra antes de a fusao rodar
    uint32_t n_;
};

enum class Curve : uint8_t { Linear = 0, EaseInOut = 1 };
enum SceneProp : uint32_t { kPropPosition = 1, kPropOpacity = 2, kPropScale = 3 };
enum SceneFlag : uint32_t { kLayerOpaque = 1, kLayerSecure = 2 };  // os mesmos bits do CREATE_WINDOW

class Scene;

// Quem compoe a cena no lugar da CPU (a GPU, glcomp.cpp). Devolve os retangulos que mudaram; 0 com
// failed() verdadeiro quer dizer que a CPU tem de assumir.
struct SceneRenderer {
    virtual uint32_t render(Scene& scene, Rect out[kDamageMax]) = 0;
    virtual bool failed() const = 0;
};

// Uma camada visivel, para quem compoe fora da Scene.
struct DrawItem {
    uint32_t id;
    const uint8_t* px;
    uint32_t stride, w, h;
    Rect on_screen;  // ja com a escala
    uint32_t opacity;
    bool opaque;
    Rect changed;    // area do buffer que mudou desde a ultima draw_list (coordenadas do buffer)
};

class Scene {
public:
    // Camadas visiveis de tras para a frente em out (ate kSceneLayers); zera o "changed" delas.
    uint32_t draw_list(DrawItem* out);
    // Entrega e zera as areas sujas da tela.
    uint32_t take_damage(Rect out[kDamageMax]);
    Scene(uint32_t w, uint32_t h);

    uint32_t width() const { return w_; }
    uint32_t height() const { return h_; }

    // Camadas. id unico no DDS (o mesmo id da janela). false se ja existe ou a cena esta cheia.
    bool create(uint32_t id, uint32_t uid, uint32_t band, uint32_t flags);
    void destroy(uint32_t id);  // suja a area que a camada cobria
    bool exists(uint32_t id) const { return find(id) >= 0; }
    uint32_t count() const { return n_; }

    // O buffer exibido: ponteiro de leitura, stride em bytes, tamanho. px = nullptr tira o buffer
    // (a camada nao desenha). O ponteiro tem de valer ate o proximo set_buffer.
    bool set_buffer(uint32_t id, const uint8_t* px, uint32_t stride, uint32_t w, uint32_t h);
    // Troca o buffer exibido por outro do mesmo tamanho e suja so a area dmg (coordenadas do
    // buffer). Tamanho diferente, camada sem buffer ou full = true: troca inteira (set_buffer).
    bool swap_buffer(uint32_t id, const uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, const Rect& dmg, bool full);
    // Area suja do buffer (coordenadas do buffer, como o COMMIT).
    bool damage_layer(uint32_t id, int32_t x, int32_t y, uint32_t w, uint32_t h);

    bool set_visible(uint32_t id, bool v);
    bool alone(uint32_t id) const;  // nenhuma outra camada visivel na faixa dela ou abaixo
    bool secure(uint32_t id) const { const int i = find(id); return i >= 0 && layers_[i].secure; }
    bool set_band(uint32_t id, uint32_t band);
    bool raise(uint32_t id);  // vai para a frente da sua faixa
    bool move(uint32_t id, int32_t x, int32_t y);
    bool set_opacity(uint32_t id, uint32_t o);       // 0 a 255
    bool set_scale(uint32_t id, uint32_t milli);     // 1 a 10000, em torno do centro da janela

    // Animacao (ANIMATE). Parte do valor de agora; a nova da mesma propriedade substitui a
    // anterior. dur_ms 0 aplica na hora.
    bool animate(uint32_t id, uint32_t prop, int32_t tx, int32_t ty, uint32_t dur_ms, Curve c, uint64_t now_ns);
    void advance(uint64_t now_ns);          // anda as animacoes e suja o que mudou
    bool animating() const { return nanim_ > 0; }

    // O que se ve de uma camada (para teste e para o glue).
    bool bounds_of(uint32_t id, Rect* out) const;
    bool opacity_of(uint32_t id, uint32_t* o) const;
    bool scale_of(uint32_t id, uint32_t* s) const;
    bool pos_of(uint32_t id, int32_t* x, int32_t* y) const;

    // Entrada: a camada de cima que se ve (visivel, com buffer, opacidade > 0) e cobre o pixel (x, y)
    // da tela. lx e ly saem em pixels da janela (com escala diferente de 1 a posicao e reescalada).
    bool hit(int32_t x, int32_t y, uint32_t* id, int32_t* lx, int32_t* ly);
    // Posicao (x, y) da tela em pixels da camada, mesmo fora dela (o dedo que saiu da janela).
    bool to_local(uint32_t id, int32_t x, int32_t y, int32_t* lx, int32_t* ly) const;
    // A camada de cima que se ve numa faixa (para dar o teclado a quem esta na frente).
    bool top_visible(uint32_t band, uint32_t* id);
    // A de cima de todas, de qualquer faixa (visivel, com pixels e opacidade > 0).
    bool top_visible_any(uint32_t* id);
    // A camada se ve e aceita entrada (visivel, com buffer, opacidade > 0).
    bool touchable(uint32_t id) const;

    void damage_all();
    void damage_rect(const Rect& r);
    bool has_damage() const { return dmg_.count() > 0; }
    // Compoe so as areas sujas em dst (BGRA, w x h da cena, stride em bytes) e devolve quantos
    // retangulos foram refeitos (em out, ate kDamageMax). Sem sujeira nao mexe em dst.
    uint32_t compose(uint8_t* dst, uint32_t stride, Rect out[kDamageMax]);
    // Quantas camadas a ultima compose desenhou (conta a oclusao).
    uint32_t last_drawn() const { return drawn_; }

private:
    struct Anim {
        bool on;
        int64_t fx, fy, tx, ty;
        uint64_t start, dur;
        Curve curve;
    };
    struct Layer {
        bool used, visible, opaque, secure;
        uint32_t id, uid, band, seq;
        const uint8_t* px;
        uint32_t stride, w, h;
        int32_t x, y;
        uint32_t opacity, scale;
        Anim anim[kAnimProps];
        Rect changed;  // do buffer, ainda nao lido por draw_list
    };
    int find(uint32_t id) const;
    Rect bounds(const Layer& l) const;
    void dirty_layer(const Layer& l) { if (l.visible && l.px && l.opacity > 0) damage_rect(bounds(l)); }
    void resort();
    void set_anim_value(Layer& l, uint32_t prop, int64_t x, int64_t y);
    void draw_rect(const Rect& d, uint8_t* dst, uint32_t stride);
    void draw_layer(const Layer& l, const Rect& d, uint8_t* dst, uint32_t stride);
    void draw_scaled(const Layer& l, const Rect& d, uint8_t* dst, uint32_t stride);

    uint32_t w_, h_;
    Layer layers_[kSceneLayers];
    uint16_t order_[kSceneLayers];  // indices em layers_, de tras para a frente
    uint32_t n_, nanim_, seq_, drawn_;
    bool order_ok_;
    Damage dmg_;
};

// Copia so as areas sujas do back buffer para o fb (4 bytes por pixel nos dois). Cada linha copia
// apenas as colunas do retangulo.
void copy_rects(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n);
