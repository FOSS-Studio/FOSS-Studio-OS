// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Biblioteca cliente do DDS (docs/protocolo-dds.md): o que um app usa para ter janelas. Uma
// conexao (um app de uid de app so pode ter uma), ate 8 janelas. Uma thread so: o app chama pump() (ou poll no fd()) e reage ao que chegou.
// Nada aqui bloqueia alem do que o chamador pede em timeout_ms.
//
// Uso tipico:
//     DdsClient c;
//     c.connect_to("/dev/socket/dds", 1000);
//     const uint32_t win = c.create_window(w, h, kWinOpaque, 1000);
//     for (;;) {
//         DdsClient::Buffer b;
//         if (c.acquire(win, &b)) { desenha em b.px (BGRA pre-multiplicado, b.stride bytes por linha);
//                                   c.commit(win, b.index, 0, 0, b.w, b.h); }
//         c.pump(timeout);   // BUFFER_RELEASED devolve o buffer; FRAME diz "desenhe agora"
//     }
// A posse dos 3 buffers e do app no inicio; commit entrega o buffer ao DDS e BUFFER_RELEASED o
// devolve. acquire() so entrega buffer que o app tem.
#pragma once
#include "msg.h"

#include <stddef.h>
#include <stdint.h>

struct DdsScreen {
    uint32_t w, h, refresh_mhz, band;
};

class DdsClient {
public:
    struct Buffer {
        uint8_t* px;
        uint32_t index, stride, w, h;
    };

    DdsClient();
    ~DdsClient();
    DdsClient(const DdsClient&) = delete;
    DdsClient& operator=(const DdsClient&) = delete;

    // Conecta, manda HELLO e espera o WELCOME (ate timeout_ms). false: nada fica aberto.
    bool connect_to(const char* path, int timeout_ms);
    // Ja conectado por outro caminho (socketpair, teste): assume a posse de fd.
    bool adopt(int fd, int timeout_ms);
    bool connected() const { return fd_ >= 0; }
    int fd() const { return fd_; }  // para epoll/poll do app
    const DdsScreen& screen() const { return screen_; }

    // Cria a janela e espera os buffers. Devolve o id da janela (no DDS inteiro, a partir de 1) ou
    // 0 se ja ha 8 janelas, o tamanho esta fora de 1..16384, o DDS recusou ou o tempo esgotou.
    // flags: kWinOpaque, kWinSecure (msg.h). Os ids vem do DDS; so valem nesta conexao.
    uint32_t create_window(uint32_t w, uint32_t h, uint32_t flags, int timeout_ms);
    uint32_t window_count() const;
    bool has_window(uint32_t win) const { return find(win) != nullptr; }
    uint32_t width(uint32_t win) const;
    uint32_t height(uint32_t win) const;
    uint32_t generation(uint32_t win) const;

    // Um buffer que o app tem na janela (o de menor indice). false se nenhum, ou se o DDS recolheu
    // os buffers da janela.
    bool acquire(uint32_t win, Buffer* out);
    // Entrega o buffer ao DDS. (x, y, w, h) e a area suja, dentro do buffer. false se o buffer nao
    // e do app, a area e invalida ou o envio falhou.
    bool commit(uint32_t win, uint32_t index, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    uint32_t owned_mask(uint32_t win) const;  // bit i = o app tem o buffer i

    bool request_frame(uint32_t win);
    // Teclado na tela (ADR-0003). text_focus: a janela ganhou (ou perdeu) um campo de texto; o texto
    // chega por take_input (text = true, a = codepoint; kTextBackspace e kTextEnter inclusive).
    bool text_focus(uint32_t win, bool on);
    uint32_t keyboard_height(uint32_t win) const;  // pixels cobertos embaixo (0 = sem teclado)
    bool take_keyboard_changed(uint32_t win);
    bool nav_back();  // so para a barra (uid 1007)
    // So para o teclado (uid 1008).
    bool type_text(uint32_t codepoint);
    bool take_text_show(bool* show);
    bool move(uint32_t win, int32_t x, int32_t y);
    bool set_opacity(uint32_t win, uint32_t o);  // 0 a 255
    bool animate(uint32_t win, uint32_t prop, int32_t x, int32_t y, uint32_t ms, uint32_t curve);
    // Novo tamanho: o DDS manda buffers novos (geracao nova); acompanhe por generation() ou pump().
    bool resize(uint32_t win, uint32_t w, uint32_t h);
    // Transacao: o que vier entre begin e end aparece junto, no mesmo quadro (vale para a conexao).
    bool begin_txn();
    bool end_txn();
    bool destroy_window(uint32_t win);

    // Espera ate timeout_ms (-1 = sem limite, 0 = so o que ja chegou) pelo primeiro evento e trata
    // tudo o que estiver pronto. Devolve quantas mensagens tratou, ou -1 se a conexao acabou ou
    // chegou algo invalido (a conexao e fechada).
    int pump(int timeout_ms);

    // Entrada (TOUCH e KEY do DDS), na ordem em que chegaram. Toque: x e y em pixels da janela
    // (podem sair dela: o dedo fica preso a janela onde comecou); a, b = id do dedo e fase
    // (TouchPhase). Tecla: a, b = codigo (evdev) e estado (KeyState), mods = KeyMod. A fila guarda
    // ate kInputQueue; cheia, sai o MOVE ou a repeticao mais antigo (o mais novo vale mais); sem nenhum
    // deles, um MOVE novo se perde e DOWN, UP, CANCEL e tecla tiram o evento mais antigo.
    struct InputEvent {
        bool key;
        uint32_t win, a, b, mods;
        int32_t x, y;
        uint64_t t_ns;
        bool text;  // texto do teclado na tela (entao key = false e a = codepoint)
    };
    bool take_input(InputEvent* out);
    uint32_t input_pending() const { return in_n_; }
    uint32_t input_dropped() const { return in_drop_; }

    // Eventos. take_* devolvem true uma vez por ocorrencia.
    bool take_frame(uint32_t win, uint32_t* seq, uint64_t* target_ns);
    bool take_trim();
    bool take_screen_changed();
    bool reclaimed(uint32_t win) const;  // buffers recolhidos (janela em segundo plano)
    uint32_t error() const { return err_; }        // ultimo ERROR do DDS (0 = nenhum)

    void close_conn();

private:
    static constexpr uint32_t kMaxWins = 8;  // o limite do DDS por uid
    struct Win {
        bool used, reclaimed, frame;
        uint32_t id, gen, w, h, stride, own, seq;
        uint64_t target;
        uint32_t kbd_h;
        bool kbd_changed;
        uint8_t* map[3];
        size_t len;
    };
    Win* find(uint32_t win);
    const Win* find(uint32_t win) const;
    bool send_msg(const Msg& m);
    void handle(const Msg& m, const int* fds, int nfds);
    bool map_buffers(Win* w, const Msg& m, const int* fds);
    static void unmap(Win* w);
    bool wait_until(bool (*done)(const DdsClient&), int timeout_ms);

    int fd_;
    DdsScreen screen_;
    Win wins_[kMaxWins];
    uint32_t created_, want_created_;  // janelas que ja chegaram; create_window espera created_ chegar a want_created_
    uint32_t last_id_;
    bool trim_, screen_changed_, welcomed_;
    bool show_ = false, show_changed_ = false;
    uint32_t err_;
    static constexpr uint32_t kInputQueue = 128;
    InputEvent in_q_[kInputQueue];
    uint32_t in_head_, in_n_, in_drop_;
    void push_input(const InputEvent& e);
};
