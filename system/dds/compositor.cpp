// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "compositor.h"

#include <string.h>

Compositor::Compositor(Core& core, MappedAllocator& mem, Scene& scene, ClockFn clock)
    : core_(core), mem_(mem), scene_(scene), clock_(clock), ncommits_(0), last_frame_ns_(0), frames_(0), ever_(false) {
    memset(infos_, 0, sizeof infos_);
}

Compositor::Info* Compositor::info(uint32_t win, bool create) {
    Info* free_slot = nullptr;
    for (Info& i : infos_) {
        if (i.used && i.id == win) return &i;
        if (!i.used && !free_slot) free_slot = &i;
    }
    if (!create || !free_slot) return nullptr;
    memset(free_slot, 0, sizeof *free_slot);
    free_slot->used = true;
    free_slot->id = win;
    return free_slot;
}

void Compositor::drop_info(uint32_t win) {
    Info* i = info(win, false);
    if (!i) return;
    if (i->commit) ncommits_--;
    memset(i, 0, sizeof *i);
}

// A camada acompanha o estado da janela no nucleo: so a viva se ve, e uma janela recolhida sem
// snapshot nao pode ficar apontando para buffer que o nucleo ja liberou.
void Compositor::sync(uint32_t win) {
    const int st = core_.wstate_of(win);
    if (st < 0 || !scene_.exists(win)) return;
    // O nucleo solta buffers por conta propria (RESIZE seguido de outro RESIZE, janela recolhida
    // sem snapshot): se o que a camada mostra nao e mais nenhum dos buffers vivos da janela, ela
    // fica sem buffer em vez de apontar para memoria que ja foi devolvida.
    Info* i = info(win, false);
    if (i && i->cur != 0 && i->cur != core_.shown_handle(win) && i->cur != core_.retired_handle(win) && i->cur != core_.snapshot_handle(win)) {
        scene_.set_buffer(win, nullptr, 0, 0, 0);
        i->cur = 0;
        i->full_next = false;
    }
    if (st == kWinLive) {
        if (linger_ == win) linger_ = 0;
        if (i) i->lingered = false;
        scene_.set_visible(win, true);
    } else if (i && i->cur != 0 && !scene_.secure(win) && !i->lingered && scene_.alone(win)) {  // senao nao ha tela preta
        end_linger();  // so uma por vez
        i->lingered = true;
        linger_ = win;
        linger_until_ = clock_() + kLingerNs;
    } else if (linger_ != win || !i || i->cur == 0) {
        if (linger_ == win) linger_ = 0;
        scene_.set_visible(win, false);
    }
}

void Compositor::end_linger() {
    if (!linger_) return;
    scene_.set_visible(linger_, false);
    linger_ = 0;
}

// Copia o buffer exibido para o snapshot e passa a camada a mostrar a copia; so entao o nucleo
// solta os buffers da janela. Confere no nucleo que os handles ainda sao desta janela: ate a
// acao chegar aqui a janela pode ter morrido e o numero do fd ter sido reaproveitado.
void Compositor::snapshot(const Action& a) {
    const uint64_t src = a.handles[0], dst = a.handles[1];
    uint32_t w = 0, h = 0, stride = 0;
    if (core_.wstate_of(a.win) != kWinReclaiming || core_.shown_handle(a.win) != src || core_.snapshot_handle(a.win) != dst ||
        !core_.geometry_of(a.win, &w, &h, &stride))
        return;
    uint8_t* s = mem_.ptr_of(src);
    uint8_t* d = mem_.ptr_of(dst);
    const uint64_t n = mem_.size_of(src);
    if (s && d && n && n == mem_.size_of(dst)) {
        memcpy(d, s, size_t(n));
        scene_.set_buffer(a.win, d, stride, w, h);
        if (Info* i = info(a.win, false)) {
            i->full_next = true;
            i->cur = dst;
        }
    }
    (void)core_.on_snapshot_done(a.win, clock_());
}

void Compositor::on_action(const Action& a) {
    switch (a.kind) {
    case ActionKind::WindowCreated:
        if (info(a.win, true)) {
            scene_.create(a.win, a.uid, core_band_for(a.uid), uint32_t(a.msg.v[2]) & 3u);
            scene_.move(a.win, 0, 0);
        }
        break;
    case ActionKind::WindowDestroyed:
        if (linger_ == a.win) linger_ = 0;
        scene_.destroy(a.win);
        drop_info(a.win);
        break;
    case ActionKind::Apply:
        switch (a.msg.type) {
        case kMsgCommit: {
            Info* i = info(a.win, false);
            if (!i) break;
            const Rect d{int32_t(a.msg.v[kCommitX]), int32_t(a.msg.v[kCommitY]), int32_t(a.msg.v[kCommitX] + a.msg.v[kCommitW]),
                         int32_t(a.msg.v[kCommitY] + a.msg.v[kCommitH])};
            if (i->commit) {
                i->dmg = rect_or(i->dmg, d);
            } else {
                i->commit = true;
                i->dmg = d;
                ncommits_++;
            }
            break;
        }
        case kMsgMove: scene_.move(a.win, int32_t(a.msg.v[1]), int32_t(a.msg.v[2])); break;
        case kMsgSetOpacity: scene_.set_opacity(a.win, uint32_t(a.msg.v[1])); break;
        case kMsgAnimate:
            scene_.animate(a.win, uint32_t(a.msg.v[kAnimProp]), int32_t(a.msg.v[kAnimX]), int32_t(a.msg.v[kAnimY]), uint32_t(a.msg.v[kAnimMs]),
                           a.msg.v[kAnimCurve] ? Curve::EaseInOut : Curve::Linear, clock_());
            break;
        default: break;
        }
        break;
    case ActionKind::SnapshotCopy: snapshot(a); break;
    default: break;
    }
    if (a.win != 0 && a.kind != ActionKind::WindowDestroyed) sync(a.win);
}

int Compositor::wait_ms(uint64_t now_ns) const {
    if (!pending()) return linger_ ? int((linger_until_ - clock_() + 999999) / 1000000) : -1;
    const uint64_t mhz = core_.refresh_mhz() ? core_.refresh_mhz() : 60000;
    const uint64_t period = 1000000000000ull / mhz;
    if (!ever_ || now_ns >= last_frame_ns_ + period) return 0;
    return int((last_frame_ns_ + period - now_ns + 999999) / 1000000);
}

uint32_t Compositor::frame(uint64_t now_ns, uint8_t* back, uint32_t stride, Rect out[kDamageMax]) {
    ever_ = true;
    last_frame_ns_ = now_ns;
    frames_++;
    if (ncommits_ > 0) {
        for (Info& i : infos_) {
            if (!i.used || !i.commit) continue;
            i.commit = false;
            ncommits_--;
            if (!core_.on_present(i.id)) continue;  // janela recolhida ou sem pendente: nada a mostrar
            const uint64_t h = core_.shown_handle(i.id);
            uint32_t w = 0, hh = 0, st = 0;
            uint8_t* p = mem_.ptr_of(h);
            if (!p || !core_.geometry_of(i.id, &w, &hh, &st) || !scene_.exists(i.id)) continue;
            scene_.swap_buffer(i.id, p, st, w, hh, i.dmg, i.full_next);
            i.full_next = false;
            i.cur = h;
            if (linger_ && i.id != linger_) end_linger();  // a nova apareceu: a anterior sai no mesmo quadro
        }
    }
    if (linger_ && clock_() >= linger_until_) end_linger();
    scene_.advance(now_ns);
    if (gpu_) {
        const uint32_t n = gpu_->render(scene_, out);
        if (!gpu_->failed()) return n;
        gpu_ = nullptr;  // a GPU falhou: a CPU assume, com a tela inteira
        scene_.damage_all();
    }
    return scene_.compose(back, stride, out);
}
