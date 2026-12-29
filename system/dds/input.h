// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Roteamento da entrada no DDS (docs/protocolo-dds.md, "Entrada"). O inputd manda toques em
// coordenadas normalizadas e teclas; aqui se decide para qual janela cada um vai e o evento sai
// pela conexao que o dono da janela ja tem. Sem sockets: usa o Core (entrega) e a Scene (onde as
// janelas estao). O DDS nao interpreta gestos: so escolhe a janela.
//
// Regras [P]:
//  - Toque: o DOWN vai para a camada de cima que se ve no ponto; o dedo fica preso a essa janela
//    ate o UP (MOVE e UP seguem para ela, com coordenadas que podem sair da janela).
//  - Se a janela deixa de estar viva no meio do toque (foi para o fundo), o app recebe CANCEL.
//    Se ela sumiu, nada e enviado.
//  - MOVE e repeticao de tecla se juntam: no maximo um MOVE por dedo a cada periodo da tela, e sao
//    descartados se o app ja tem muita coisa na fila. DOWN, UP, CANCEL e teclas nunca sao
//    descartados por isso.
//  - Teclado: vai para a janela em foco (a do ultimo DOWN); sem foco valido, para a de cima da
//    faixa dos apps (300).
//  - Tocar no teclado na tela (ADR-0003) nao muda o foco.
//  - Se o inputd cai, os toques em andamento viram CANCEL e os modificadores zeram.
#pragma once
#include "core.h"
#include "scene.h"

class InputPort {
public:
    virtual ~InputPort() {}
    // Quantas mensagens estao na fila de saida do cliente (para nao afogar um app lento).
    virtual uint32_t queued(int client) const = 0;
};

constexpr uint32_t kInputDropAt = 16;  // com tanto na fila, MOVE e repeticao sao descartados
constexpr uint32_t kAppBand = 300;     // faixa onde mora o app em primeiro plano (core_band_for)
constexpr uint32_t kKeyboardBand = 400;

class InputRouter {
public:
    InputRouter(Core& core, Scene& scene, InputPort* port);

    void on_touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t_ns);
    void on_key(uint32_t code, uint32_t state, uint64_t t_ns);
    void on_closed();  // o inputd desconectou
    // Teclado na tela: escolhe o campo de texto na frente, pede ou dispensa o teclado e diz ao app a
    // altura que ficou coberta. Chamar a cada turno; so manda algo quando muda. Depois, run_actions().
    void sync_text();

    // Envia os MOVE guardados se ja passou um periodo da tela desde o ultimo envio.
    void flush(uint64_t now_ns);
    bool pending() const { return npend_ > 0; }
    // Em quantos ms chamar flush (0 = ja, -1 = nada guardado).
    int wait_ms(uint64_t now_ns) const;

    // Para teste e depuracao.
    uint32_t captured(uint32_t id) const { return id < kMaxTouchIds && cap_[id].on ? cap_[id].win : 0; }
    uint32_t focus() const { return focus_; }
    uint32_t mods() const { return mods_; }

private:
    struct Cap {
        bool on;
        uint32_t win;
        int32_t x, y;  // ultima posicao na tela, em pixels
    };
    struct Pend {
        bool on;
        int32_t lx, ly;
        uint64_t t;
    };
    bool send_touch(uint32_t win, uint32_t id, uint32_t phase, int32_t lx, int32_t ly, uint64_t t, bool droppable);
    void send_pending(uint32_t id);
    void release(uint32_t id, uint32_t phase, uint64_t t);
    uint64_t period_ns() const;

    Core& core_;
    Scene& scene_;
    InputPort* port_;
    Cap cap_[kMaxTouchIds];
    Pend pend_[kMaxTouchIds];
    uint32_t npend_;
    uint32_t focus_, mods_;
    uint32_t text_win_ = 0, text_h_ = 0;    // o ultimo que recebeu KEYBOARD com altura > 0
    uint32_t kbd_epoch_ = 0;                // teclado que ja foi avisado
    bool kbd_shown_ = false;
    uint64_t last_flush_ns_;
    bool flushed_;
};
