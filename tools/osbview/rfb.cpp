// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "rfb.h"

#include <string.h>

namespace rfb {

namespace {
uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] << 8 | p[1]); }
uint32_t rd32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }

constexpr int32_t kEncRaw = 0;
constexpr int32_t kEncDesktopSize = -223;
}  // namespace

Client::Client()
    : state_(State::Version), err_(nullptr), in_pos_(0), version_minor_(0), w_(0), h_(0), resized_(false),
      rects_left_(0), skip_(0), in_update_(false), updates_done_(0) {}

void Client::put_u16(uint16_t v) {
    put_u8(uint8_t(v >> 8));
    put_u8(uint8_t(v));
}
void Client::put_u32(uint32_t v) {
    put_u16(uint16_t(v >> 16));
    put_u16(uint16_t(v));
}

bool Client::fail(const char* why) {
    state_ = State::Failed;
    err_ = why;
    in_.clear();
    in_pos_ = 0;
    return false;
}

std::string Client::take_out() {
    std::string s;
    s.swap(out_);
    return s;
}

bool Client::set_size(uint32_t w, uint32_t h) {
    if (w == 0 || h == 0 || w > kMaxDim || h > kMaxDim || uint64_t(w) * h > kMaxPixels) return fail("tamanho de tela invalido");
    w_ = w;
    h_ = h;
    fb_.assign(size_t(w) * h * 4, 0);
    return true;
}

bool Client::feed(const uint8_t* d, size_t n) {
    if (state_ == State::Failed) return false;
    size_t i = 0;
    // bytes de uma mensagem que o servidor manda "para pular" nao precisam ser guardados
    while (i < n && skip_) {
        const uint64_t k = skip_ < n - i ? skip_ : n - i;
        skip_ -= k;
        i += k;
    }
    if (i < n) in_.insert(in_.end(), d + i, d + n);
    while (state_ != State::Failed && step()) {
    }
    if (state_ == State::Failed) return false;
    // descarta o que ja foi usado
    if (in_pos_) {
        in_.erase(in_.begin(), in_.begin() + long(in_pos_));
        in_pos_ = 0;
    }
    // uma mensagem incompleta pode ser um retangulo Raw do tamanho da tela inteira
    if (in_.size() > kMaxPending + fb_.size()) return fail("mensagem grande demais");
    return true;
}

bool Client::step() {
    const size_t avail = in_.size() - in_pos_;
    const uint8_t* p = in_.data() + in_pos_;
    switch (state_) {
    case State::Version: {
        if (avail < 12) return false;
        if (memcmp(p, "RFB 003.", 8) != 0 || p[11] != '\n' || p[8] < '0' || p[8] > '9' || p[9] < '0' || p[9] > '9' || p[10] < '0' || p[10] > '9')
            return fail("o servidor nao fala RFB");
        const int minor = (p[8] - '0') * 100 + (p[9] - '0') * 10 + (p[10] - '0');
        if (minor < 7) return fail("versao do RFB antiga demais (precisa de 3.7 ou 3.8)");
        version_minor_ = minor >= 8 ? 8 : 7;
        out_ += version_minor_ == 8 ? "RFB 003.008\n" : "RFB 003.007\n";
        in_pos_ += 12;
        state_ = State::SecTypes;
        return true;
    }
    case State::SecTypes: {
        if (avail < 1) return false;
        const uint32_t n = p[0];
        if (n == 0) return fail("o servidor recusou a conexao");
        if (avail < 1 + n) return false;
        bool none = false;
        for (uint32_t k = 0; k < n; k++) none = none || p[1 + k] == 1;
        if (!none) return fail("o servidor exige senha; so ha acesso sem senha (socket do usuario)");
        put_u8(1);
        in_pos_ += 1 + n;
        if (version_minor_ == 8) {
            state_ = State::SecResult;
        } else {
            put_u8(1);  // ClientInit: compartilhado
            state_ = State::ServerInit;
        }
        return true;
    }
    case State::SecResult: {
        if (avail < 4) return false;
        if (rd32(p) != 0) return fail("autenticacao recusada");
        in_pos_ += 4;
        put_u8(1);  // ClientInit: compartilhado
        state_ = State::ServerInit;
        return true;
    }
    case State::ServerInit: {
        if (avail < 24) return false;
        const uint32_t w = rd16(p), h = rd16(p + 2), nl = rd32(p + 20);
        if (nl > kMaxNameLen) return fail("nome da tela comprido demais");
        if (avail < 24 + nl) return false;
        if (!set_size(w, h)) return false;
        name_.assign(reinterpret_cast<const char*>(p + 24), nl);
        in_pos_ += 24 + nl;
        // SetPixelFormat: 32 bits, profundidade 24, little-endian, cor verdadeira, R<<16 G<<8 B
        put_u8(0);
        put_u8(0);
        put_u16(0);
        put_u8(32);
        put_u8(24);
        put_u8(0);
        put_u8(1);
        put_u16(255);
        put_u16(255);
        put_u16(255);
        put_u8(16);
        put_u8(8);
        put_u8(0);
        put_u8(0);
        put_u8(0);
        put_u8(0);
        // SetEncodings: Raw e DesktopSize
        put_u8(2);
        put_u8(0);
        put_u16(2);
        put_u32(uint32_t(kEncRaw));
        put_u32(uint32_t(kEncDesktopSize));
        state_ = State::Run;
        damage_.push_back(Rect{0, 0, w_, h_});
        resized_ = true;
        request_update(false);
        return true;
    }
    case State::Run:
        return run_step();
    case State::Failed:
        return false;
    }
    return false;
}

bool Client::run_step() {
    const size_t avail = in_.size() - in_pos_;
    const uint8_t* p = in_.data() + in_pos_;
    if (in_update_) {
        if (rects_left_ == 0) {
            in_update_ = false;
            updates_done_++;
            return true;
        }
        if (avail < 12) return false;
        const uint32_t x = rd16(p), y = rd16(p + 2), w = rd16(p + 4), h = rd16(p + 6);
        const int32_t enc = int32_t(rd32(p + 8));
        if (enc == kEncDesktopSize) {
            in_pos_ += 12;
            rects_left_--;
            if (!set_size(w, h)) return false;
            damage_.clear();
            damage_.push_back(Rect{0, 0, w_, h_});
            resized_ = true;
            return true;
        }
        if (enc != kEncRaw) return fail("codificacao que nao foi pedida");
        if (w == 0 || h == 0 || uint64_t(x) + w > w_ || uint64_t(y) + h > h_) return fail("retangulo fora da tela");
        const size_t bytes = size_t(w) * h * 4;
        if (avail < 12 + bytes) return false;
        const uint8_t* src = p + 12;
        for (uint32_t r = 0; r < h; r++) memcpy(&fb_[(size_t(y) + r) * w_ * 4 + size_t(x) * 4], src + size_t(r) * w * 4, size_t(w) * 4);
        in_pos_ += 12 + bytes;
        rects_left_--;
        if (!resized_) damage_.push_back(Rect{x, y, w, h});
        return true;
    }
    if (avail < 1) return false;
    switch (p[0]) {
    case 0:  // FramebufferUpdate
        if (avail < 4) return false;
        rects_left_ = rd16(p + 2);
        in_update_ = true;
        in_pos_ += 4;
        return true;
    case 1: {  // SetColourMapEntries: nao deveria vir em cor verdadeira; pula
        if (avail < 6) return false;
        const uint64_t total = 6 + uint64_t(rd16(p + 4)) * 6;
        const uint64_t have = avail < total ? avail : total;
        in_pos_ += size_t(have);
        skip_ = total - have;
        return true;
    }
    case 2:  // Bell
        in_pos_ += 1;
        return true;
    case 3: {  // ServerCutText
        if (avail < 8) return false;
        const uint32_t len = rd32(p + 4);
        if (len > kMaxCutText) return fail("texto da area de transferencia grande demais");
        const uint64_t total = 8 + uint64_t(len);
        const uint64_t have = avail < total ? avail : total;
        in_pos_ += size_t(have);
        skip_ = total - have;
        return true;
    }
    default:
        return fail("mensagem do servidor desconhecida");
    }
}

std::vector<Rect> Client::take_damage(bool* resized) {
    std::vector<Rect> r;
    r.swap(damage_);
    if (resized) *resized = resized_;
    if (resized_) {
        r.clear();
        r.push_back(Rect{0, 0, w_, h_});
        resized_ = false;
    }
    return r;
}

uint32_t Client::take_updates() {
    const uint32_t n = updates_done_;
    updates_done_ = 0;
    return n;
}

void Client::request_update(bool incremental) {
    if (state_ != State::Run) return;
    put_u8(3);
    put_u8(incremental ? 1 : 0);
    put_u16(0);
    put_u16(0);
    put_u16(uint16_t(w_));
    put_u16(uint16_t(h_));
}

void Client::key(uint32_t keysym, bool down) {
    if (state_ != State::Run) return;
    put_u8(4);
    put_u8(down ? 1 : 0);
    put_u16(0);
    put_u32(keysym);
}

void Client::pointer(uint8_t mask, int32_t x, int32_t y) {
    if (state_ != State::Run) return;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= int32_t(w_)) x = int32_t(w_) - 1;
    if (y >= int32_t(h_)) y = int32_t(h_) - 1;
    put_u8(5);
    put_u8(mask & 0x1f);
    put_u16(uint16_t(x));
    put_u16(uint16_t(y));
}

}  // namespace rfb
