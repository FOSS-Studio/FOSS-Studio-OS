// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "evtrack.h"

#include "msg.h"

#include <string.h>

bool bit_set(const uint8_t* bits, size_t nbytes, unsigned i) { return bits && i / 8 < nbytes && (bits[i / 8] >> (i % 8)) & 1; }

DevCaps classify(const EvBits& b) {
    DevCaps c;
    const bool has_key = bit_set(b.ev, b.nev, evc::EV_KEY), has_abs = bit_set(b.ev, b.nev, evc::EV_ABS);
    c.keyboard = has_key && (bit_set(b.key, b.nkey, evc::KEY_ESC) || bit_set(b.key, b.nkey, evc::KEY_ENTER) || bit_set(b.key, b.nkey, evc::KEY_A));
    c.mt = has_abs && bit_set(b.abs, b.nabs, evc::ABS_MT_SLOT) && bit_set(b.abs, b.nabs, evc::ABS_MT_POSITION_X) &&
           bit_set(b.abs, b.nabs, evc::ABS_MT_POSITION_Y);
    c.st = !c.mt && has_abs && has_key && bit_set(b.abs, b.nabs, evc::ABS_X) && bit_set(b.abs, b.nabs, evc::ABS_Y) &&
           (bit_set(b.key, b.nkey, evc::BTN_TOUCH) || bit_set(b.key, b.nkey, evc::BTN_LEFT));
    return c;
}

uint32_t normalize_axis(int32_t v, const AbsRange& r) {
    if (r.max <= r.min) return 0;
    if (v <= r.min) return 0;
    if (v >= r.max) return uint32_t(kNormMax);
    return uint32_t((int64_t(v) - r.min) * kNormMax / (int64_t(r.max) - r.min));
}

IdPool::IdPool() { memset(e_, 0, sizeof e_); }

int IdPool::alloc(int owner, int slot) {
    for (int i = 0; i < 10; i++)
        if (!e_[i].used) {
            e_[i] = E{true, owner, slot};
            return i;
        }
    return -1;
}
void IdPool::release(int id) {
    if (id >= 0 && id < 10) e_[id].used = false;
}
void IdPool::release_owner(int owner) {
    for (E& e : e_)
        if (e.used && e.owner == owner) e.used = false;
}
uint32_t IdPool::in_use() const {
    uint32_t n = 0;
    for (const E& e : e_) n += e.used;
    return n;
}

Tracker::Tracker(const DevCaps& caps, int owner, IdPool* pool, TouchSink* sink)
    : caps_(caps), owner_(owner), pool_(pool), sink_(sink), cur_(0), dropped_(false) {
    memset(slot_, 0, sizeof slot_);
}

uint32_t Tracker::active() const {
    uint32_t n = 0;
    for (const Slot& s : slot_) n += s.active;
    return n;
}

void Tracker::pos(Slot& s, uint32_t* nx, uint32_t* ny) const {
    *nx = normalize_axis(s.x, caps_.x);
    *ny = normalize_axis(s.y, caps_.y);
}

void Tracker::reset() {
    pool_->release_owner(owner_);
    memset(slot_, 0, sizeof slot_);
    cur_ = 0;
    dropped_ = false;
}

void Tracker::cancel_all(uint64_t t) {
    for (Slot& s : slot_) {
        if (s.active) {
            uint32_t nx, ny;
            pos(s, &nx, &ny);
            sink_->touch(uint32_t(s.gid), kTouchCancel, nx, ny, t);
            pool_->release(s.gid);
        }
    }
    memset(slot_, 0, sizeof slot_);
}

void Tracker::flush(uint64_t t) {
    for (uint32_t i = 0; i < kTrackSlots; i++) {
        Slot& s = slot_[i];
        if (s.start && !s.active) {
            if (s.stop && !(s.have_x && s.have_y)) {  // acabou antes de saber onde: nunca existiu
                s.start = s.stop = s.dirty = false;
                continue;
            }
            if (!(s.have_x && s.have_y)) continue;  // espera a posicao chegar
            const int gid = pool_->alloc(owner_, int(i));
            s.start = false;
            s.dirty = false;
            if (gid < 0) {  // os dez dedos em uso: este nao conta
                s.stop = false;
                continue;
            }
            s.gid = gid;
            s.active = true;
            uint32_t nx, ny;
            pos(s, &nx, &ny);
            sink_->touch(uint32_t(gid), kTouchDown, nx, ny, t);
        }
        if (s.active) {
            uint32_t nx, ny;
            pos(s, &nx, &ny);
            if (s.stop) {
                sink_->touch(uint32_t(s.gid), kTouchUp, nx, ny, t);
                pool_->release(s.gid);
                s.active = false;  // a posicao continua valendo: o ponteiro absoluto pode tocar no mesmo ponto de novo
            } else if (s.dirty) {
                sink_->touch(uint32_t(s.gid), kTouchMove, nx, ny, t);
            }
        }
        s.start = s.start && !s.active;
        s.stop = false;
        s.dirty = false;
    }
}

void Tracker::feed(uint16_t type, uint16_t code, int32_t value, uint64_t t) {
    if (type == evc::EV_SYN) {
        if (code == evc::SYN_DROPPED) {  // o kernel perdeu eventos: o que se sabe nao vale mais
            cancel_all(t);
            dropped_ = true;
        } else if (code == evc::SYN_REPORT) {
            if (dropped_) dropped_ = false;  // o quadro depois do DROPPED e descartado
            else flush(t);
        }
        return;
    }
    if (dropped_) return;
    if (type == evc::EV_ABS && caps_.mt) {
        if (code == evc::ABS_MT_SLOT) {
            cur_ = value >= 0 && value < int32_t(kTrackSlots) ? value : -1;
            return;
        }
        if (cur_ < 0) return;
        Slot& s = slot_[cur_];
        if (code == evc::ABS_MT_TRACKING_ID) {
            if (value >= 0 && !s.active) { s.start = true; s.stop = false; }
            else if (value < 0) s.stop = true;
        } else if (code == evc::ABS_MT_POSITION_X) {
            s.x = value; s.have_x = true; s.dirty = true;
        } else if (code == evc::ABS_MT_POSITION_Y) {
            s.y = value; s.have_y = true; s.dirty = true;
        }
        return;
    }
    if (type == evc::EV_ABS && caps_.st) {
        Slot& s = slot_[0];
        if (code == evc::ABS_X) { s.x = value; s.have_x = true; s.dirty = true; }
        else if (code == evc::ABS_Y) { s.y = value; s.have_y = true; s.dirty = true; }
        return;
    }
    if (type != evc::EV_KEY) return;
    if (caps_.st && (code == evc::BTN_TOUCH || code == evc::BTN_LEFT)) {
        Slot& s = slot_[0];
        if (value == 1 && !s.active) { s.start = true; s.stop = false; }
        else if (value == 0) s.stop = true;
        return;
    }
    if (caps_.keyboard && code >= 1 && code <= evc::KEY_MAXCODE && (code < evc::BTN_FIRST || code >= evc::BTN_AFTER) && value >= 0 && value <= 2)
        sink_->key(code, uint32_t(value), t);  // value 0 solta, 1 desce, 2 repete: os mesmos numeros de KeyState
}
