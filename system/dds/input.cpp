// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "input.h"

#include <string.h>

namespace {
constexpr int32_t kLocalMax = int32_t(65536);

int32_t clamp_local(int32_t v) { return v < -kLocalMax ? -kLocalMax : v > kLocalMax ? kLocalMax : v; }

uint32_t mod_bit(uint32_t code) {
    switch (code) {
    case 42: case 54: return kModShift;  // KEY_LEFTSHIFT, KEY_RIGHTSHIFT
    case 29: case 97: return kModCtrl;   // KEY_LEFTCTRL, KEY_RIGHTCTRL
    case 56: case 100: return kModAlt;   // KEY_LEFTALT, KEY_RIGHTALT
    case 125: case 126: return kModMeta; // KEY_LEFTMETA, KEY_RIGHTMETA
    default: return 0;
    }
}
}  // namespace

InputRouter::InputRouter(Core& core, Scene& scene, InputPort* port)
    : core_(core), scene_(scene), port_(port), npend_(0), focus_(0), mods_(0), last_flush_ns_(0), flushed_(false) {
    memset(cap_, 0, sizeof cap_);
    memset(pend_, 0, sizeof pend_);
}

uint64_t InputRouter::period_ns() const {
    const uint64_t mhz = core_.refresh_mhz() ? core_.refresh_mhz() : 60000;
    return 1000000000000ull / mhz;
}

bool InputRouter::send_touch(uint32_t win, uint32_t id, uint32_t phase, int32_t lx, int32_t ly, uint64_t t, bool droppable) {
    const int client = core_.client_of(win);
    if (client < 0) return false;
    if (droppable && port_ && port_->queued(client) >= kInputDropAt) return false;
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgTouch;
    m.v[kTouchWin] = win;
    m.v[kTouchId] = id;
    m.v[kTouchPhaseF] = phase;
    m.v[kTouchX] = clamp_local(lx);
    m.v[kTouchY] = clamp_local(ly);
    m.v[kTouchTime] = int64_t(t > uint64_t(INT64_MAX) ? uint64_t(INT64_MAX) : t);
    return core_.deliver(win, m) >= 0;
}

void InputRouter::send_pending(uint32_t id) {
    Pend& p = pend_[id];
    if (!p.on) return;
    p.on = false;
    npend_--;
    if (cap_[id].on) (void)send_touch(cap_[id].win, id, kTouchMove, p.lx, p.ly, p.t, true);
}

// Fim do toque: o que estava guardado sai antes (a ordem importa), depois o UP ou o CANCEL.
void InputRouter::release(uint32_t id, uint32_t phase, uint64_t t) {
    Cap& c = cap_[id];
    if (!c.on) return;
    if (phase == kTouchCancel) {
        if (pend_[id].on) {
            pend_[id].on = false;
            npend_--;
        }
    } else {
        send_pending(id);
    }
    int32_t lx = 0, ly = 0;
    if (scene_.to_local(c.win, c.x, c.y, &lx, &ly)) (void)send_touch(c.win, id, phase, lx, ly, t, false);
    c.on = false;
}

void InputRouter::on_touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t) {
    if (id >= kMaxTouchIds) return;
    const int32_t x = int32_t((uint64_t(nx) * scene_.width()) >> 16), y = int32_t((uint64_t(ny) * scene_.height()) >> 16);
    Cap& c = cap_[id];
    if (phase == kTouchDown) {
        if (c.on) release(id, kTouchCancel, t);  // DOWN sem UP: o anterior acabou
        uint32_t win = 0;
        int32_t lx = 0, ly = 0;
        if (!scene_.hit(x, y, &win, &lx, &ly) || core_.wstate_of(win) != kWinLive) return;
        c.on = true;
        c.win = win;
        c.x = x;
        c.y = y;
        const uint32_t uid = core_.uid_of(win);
        if (uid != kKeyboardUid && uid != kSystemUiUid) focus_ = win;  // teclado e barra nao roubam o foco
        (void)send_touch(win, id, kTouchDown, lx, ly, t, false);
        return;
    }
    if (!c.on) return;
    const int st = core_.wstate_of(c.win);
    if (st < 0) {  // a janela sumiu: nao ha a quem avisar
        c.on = false;
        if (pend_[id].on) {
            pend_[id].on = false;
            npend_--;
        }
        return;
    }
    c.x = x;
    c.y = y;
    if (st != kWinLive) {  // foi para o fundo no meio do toque
        release(id, kTouchCancel, t);
        return;
    }
    if (phase == kTouchMove) {
        int32_t lx = 0, ly = 0;
        if (!scene_.to_local(c.win, x, y, &lx, &ly)) return;
        Pend& p = pend_[id];
        if (!p.on) npend_++;
        p.on = true;
        p.lx = lx;
        p.ly = ly;
        p.t = t;
        return;
    }
    release(id, phase == kTouchUp ? kTouchUp : kTouchCancel, t);
}

void InputRouter::on_key(uint32_t code, uint32_t state, uint64_t t) {
    const uint32_t bit = mod_bit(code);
    if (bit) {
        if (state == kKeyDown) mods_ |= bit;
        else if (state == kKeyUp) mods_ &= ~bit;
    }
    uint32_t win = 0;
    if (focus_ && core_.wstate_of(focus_) == kWinLive && scene_.touchable(focus_)) win = focus_;
    // sem foco: a janela de cima da faixa dos apps; se nao ha app na tela, a de cima de todas
    // (um programa de sistema sozinho, como o ddsdemo, tambem recebe teclas)
    else if (!scene_.top_visible(kAppBand, &win) && !scene_.top_visible_any(&win)) return;
    if (core_.wstate_of(win) != kWinLive) return;  // a que ficou desenhada no fundo nao recebe tecla
    const int client = core_.client_of(win);
    if (client < 0) return;
    if (state == kKeyRepeat && port_ && port_->queued(client) >= kInputDropAt) return;
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgKey;
    m.v[kKeyWin] = win;
    m.v[kKeyCode] = code;
    m.v[kKeyStateF] = state;
    m.v[kKeyMods] = mods_;
    m.v[kKeyTime] = int64_t(t > uint64_t(INT64_MAX) ? uint64_t(INT64_MAX) : t);
    (void)core_.deliver(win, m);
}

void InputRouter::sync_text() {
    uint32_t target = 0, top = 0;
    if (focus_ && scene_.touchable(focus_) && core_.text_wanted(focus_)) target = focus_;
    else if (scene_.top_visible(kAppBand, &top) && core_.text_wanted(top)) target = top;
    core_.set_text_target(target);
    uint32_t back = target;
    if (!back && scene_.top_visible(kAppBand, &top)) back = top;
    core_.set_back_target(back);

    uint32_t h = 0, kwin = 0;
    Rect r{};
    const uint32_t bottom = scene_.height() - core_.nav_h();  // onde as janelas dos apps acabam
    if (target && scene_.top_visible(kKeyboardBand, &kwin) && scene_.bounds_of(kwin, &r) && r.y0 >= 0 && uint32_t(r.y0) < bottom)
        h = bottom - uint32_t(r.y0);

    const auto tell = [this](uint32_t win, uint32_t height) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = kMsgKeyboard;
        m.v[0] = win;
        m.v[1] = height;
        (void)core_.deliver(win, m);
    };
    if (text_h_ && text_win_ != target) {  // o campo anterior deixa de estar coberto
        tell(text_win_, 0);
        text_h_ = 0;
    }
    if (target && h != text_h_) {
        tell(target, h);
        text_win_ = target;
        text_h_ = h;
    }

    const int kbd = core_.keyboard_client();
    if (kbd < 0) {
        kbd_shown_ = false;
        return;
    }
    if (kbd_epoch_ != core_.keyboard_epoch()) {  // teclado novo: nao sabe de nada
        kbd_epoch_ = core_.keyboard_epoch();
        kbd_shown_ = false;
    }
    if (kbd_shown_ == (target != 0)) return;
    kbd_shown_ = target != 0;
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgTextShow;
    m.v[0] = kbd_shown_ ? 1 : 0;
    core_.send(kbd, m);
}

void InputRouter::on_closed() {
    for (uint32_t i = 0; i < kMaxTouchIds; i++) {
        if (cap_[i].on) release(i, kTouchCancel, 0);
        if (pend_[i].on) {
            pend_[i].on = false;
            npend_--;
        }
    }
    mods_ = 0;
}

void InputRouter::flush(uint64_t now) {
    if (npend_ == 0) return;
    if (flushed_ && now < last_flush_ns_ + period_ns()) return;
    flushed_ = true;
    last_flush_ns_ = now;
    for (uint32_t i = 0; i < kMaxTouchIds; i++) send_pending(i);
}

int InputRouter::wait_ms(uint64_t now) const {
    if (npend_ == 0) return -1;
    if (!flushed_ || now >= last_flush_ns_ + period_ns()) return 0;
    return int((last_flush_ns_ + period_ns() - now + 999999) / 1000000);
}
