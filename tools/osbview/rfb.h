// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Cliente RFB (VNC) minimo, sem E/S: quem usa entrega os bytes recebidos em feed() e envia o que sai de
// take_out(). Serve para ver e tocar a tela de um QEMU (-vnc unix:...) sem root (docs/emulador.md, M2).
//
// So fala o que precisa: versao 3.7 ou 3.8, sem senha (o socket e do usuario), formato de pixel 32 bits
// (B, G, R, X), codificacao Raw e o aviso de mudanca de tamanho (DesktopSize). Qualquer outra coisa do
// servidor derruba a sessao: o servidor so manda o que o cliente anunciou, entao o resto e erro.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

namespace rfb {

constexpr uint32_t kMaxDim = 8192;
constexpr uint64_t kMaxPixels = 1u << 25;  // 128 MB de tela
constexpr uint32_t kMaxNameLen = 256;
constexpr uint32_t kMaxCutText = 1u << 20;
constexpr size_t kMaxPending = (size_t(1) << 20);  // bytes de entrada nunca processados (so de uma mensagem incompleta)

struct Rect {
    uint32_t x = 0, y = 0, w = 0, h = 0;
};

enum class State { Version, SecTypes, SecResult, ServerInit, Run, Failed };

class Client {
public:
    Client();

    // Entrega bytes recebidos. false = erro de protocolo (error() diz qual); a sessao acabou.
    bool feed(const uint8_t* d, size_t n);

    // Bytes a enviar ao servidor; esvazia a fila.
    std::string take_out();
    bool has_out() const { return !out_.empty(); }

    State state() const { return state_; }
    bool running() const { return state_ == State::Run; }
    const char* error() const { return err_; }

    // So valem em Run.
    uint32_t width() const { return w_; }
    uint32_t height() const { return h_; }
    uint32_t stride() const { return w_ * 4; }
    const uint8_t* pixels() const { return fb_.data(); }  // linhas de stride bytes, B, G, R, X
    const std::string& name() const { return name_; }

    // Areas que mudaram desde a ultima chamada (em coordenadas da tela atual). Se a tela mudou de tamanho,
    // devolve a tela inteira e *resized fica true.
    std::vector<Rect> take_damage(bool* resized);

    // Quantas atualizacoes completas chegaram desde a ultima chamada (so mensagens inteiras contam).
    uint32_t take_updates();

    // Pede a proxima atualizacao (a tela toda, so o que mudou).
    void request_update(bool incremental);
    void key(uint32_t keysym, bool down);
    // mask: bit 0 botao 1, bit 1 botao 2, bit 2 botao 3, bit 3 e 4 roda. x e y sao presos a tela.
    void pointer(uint8_t mask, int32_t x, int32_t y);

private:
    bool fail(const char* why);
    bool step();  // consome o que der de in_; true se andou
    bool run_step();
    void put_u8(uint8_t v) { out_.push_back(char(v)); }
    void put_u16(uint16_t v);
    void put_u32(uint32_t v);
    bool set_size(uint32_t w, uint32_t h);

    State state_;
    const char* err_;
    std::string out_;
    std::vector<uint8_t> in_;
    size_t in_pos_;
    int version_minor_;
    uint32_t w_, h_;
    std::vector<uint8_t> fb_;
    std::string name_;
    std::vector<Rect> damage_;
    bool resized_;
    uint32_t rects_left_;
    uint64_t skip_;
    bool in_update_;
    uint32_t updates_done_;
};

}  // namespace rfb
