// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "core.h"

#include <string.h>
#include <initializer_list>

namespace {

constexpr uint32_t kBitConnected = 1, kBitActive = 2;

struct StateRule {
    uint32_t type;
    uint32_t states;
    bool in_txn;
};

const StateRule kRules[] = {
    {kMsgHello, kBitConnected, false},
    {kMsgCreateWindow, kBitActive, false},
    {kMsgResize, kBitActive, false},
    {kMsgTxnBegin, kBitActive, false},
    {kMsgTxnEnd, kBitActive, true},
    {kMsgCommit, kBitActive, true},
    {kMsgMove, kBitActive, true},
    {kMsgSetOpacity, kBitActive, true},
    {kMsgAnimate, kBitActive, true},
    {kMsgRequestFrame, kBitActive, false},
    {kMsgDestroyWindow, kBitActive, false},
    {kMsgTextFocus, kBitActive, false},
    {kMsgTextInput, kBitActive, false},
    {kMsgNavBack, kBitActive, false},
};

const StateRule* find_rule(uint32_t type) {
    for (const StateRule& r : kRules)
        if (r.type == type) return &r;
    return nullptr;
}

bool is_system(uint32_t uid) { return uid < kSystemUidLimit; }

uint32_t band_for(uint32_t uid) {  // provisorio [P]
    if (uid == kKeyboardUid) return 400;
    if (uid == kSystemUiUid) return 450;
    return is_system(uid) ? 500 : 300;
}

}  // namespace

uint32_t core_band_for(uint32_t uid) { return band_for(uid); }

namespace {

Action blank(ActionKind k, int c, uint32_t uid) {
    Action a;
    memset(&a, 0, sizeof a);
    a.kind = k;
    a.client = c;
    a.uid = uid;
    return a;
}

uint64_t calc_bytes(uint32_t width, uint32_t height, uint32_t* stride) {
    *stride = (4 * width + 63) / 64 * 64;
    return uint64_t(*stride) * height;
}

}  // namespace

size_t core_rule_count() { return sizeof kRules / sizeof kRules[0]; }
uint32_t core_rule_type(size_t i) { return kRules[i].type; }
bool core_has_rule(uint32_t type) { return find_rule(type) != nullptr; }

Core::Core(const CoreConfig& cfg, BufferAllocator* alloc)
    : cfg_(cfg), alloc_(alloc), nconns_(0), next_win_(1), next_group_(1), frame_seq_(0), nq_(0), overflow_(false) {
    uidq_ = cfg.uid_quota ? cfg.uid_quota : core_default_uid_quota(cfg.screen_w, cfg.screen_h);
    globq_ = cfg.global_quota ? cfg.global_quota : kNoGlobalQuota;
    memset(slots_, 0, sizeof slots_);
    memset(wins_, 0, sizeof wins_);
}

CState Core::state(int c) const {
    if (c < 0 || c >= int(kMaxConns)) return CState::Free;
    return slots_[c].st;
}

uint32_t Core::window_count(uint32_t uid) const {
    uint32_t n = 0;
    for (const Win& w : wins_)
        if (w.used && w.uid == uid) n++;
    return n;
}

uint32_t Core::total_windows() const {
    uint32_t n = 0;
    for (const Win& w : wins_) n += w.used;
    return n;
}

uint32_t Core::retired_count() const {
    uint32_t n = 0;
    for (const Win& w : wins_) n += w.used && w.retired != 0;
    return n;
}

uint32_t Core::live_handles() const {
    uint32_t n = 0;
    for (const Win& w : wins_) {
        if (!w.used) continue;
        for (uint32_t k = 0; k < kBuffers; k++) n += w.hnd[k] != 0;
        n += w.retired != 0;
        n += w.snap != 0;
    }
    return n;
}

uint64_t Core::win_mem(const Win& w) const {
    uint64_t n = 0;
    for (uint32_t k = 0; k < kBuffers; k++) n += w.hnd[k] != 0;
    return n * w.buf_bytes + (w.retired ? w.retired_bytes : 0) + (w.snap ? w.snap_bytes : 0);
}

uint64_t Core::uid_mem(uint32_t uid) const {
    uint64_t n = 0;
    for (const Win& w : wins_)
        if (w.used && w.uid == uid) n += win_mem(w);
    return n;
}

uint64_t Core::total_mem() const {
    uint64_t n = 0;
    for (const Win& w : wins_)
        if (w.used) n += win_mem(w);
    return n;
}

bool Core::fits(uint32_t uid, uint64_t extra, uint64_t freed) const {
    const uint64_t u = uid_mem(uid), t = total_mem();
    if (freed > u || freed > t) return false;
    return u - freed + extra <= uidq_ && t - freed + extra <= globq_;
}

int Core::find_win(int client, uint32_t id) const {
    for (uint32_t i = 0; i < kMaxWindows; i++)
        if (wins_[i].used && wins_[i].client == client && wins_[i].id == id) return int(i);
    return -1;
}

int Core::find_by_id(uint32_t id) const {
    for (uint32_t i = 0; i < kMaxWindows; i++)
        if (wins_[i].used && wins_[i].id == id) return int(i);
    return -1;
}

uint64_t Core::shown_handle(uint32_t win) const {
    const int wi = find_by_id(win);
    if (wi < 0 || wins_[wi].shown < 0) return 0;
    return wins_[wi].hnd[wins_[wi].shown];
}
uint64_t Core::snapshot_handle(uint32_t win) const {
    const int wi = find_by_id(win);
    return wi < 0 ? 0 : wins_[wi].snap;
}
uint64_t Core::retired_handle(uint32_t win) const {
    const int wi = find_by_id(win);
    return wi < 0 ? 0 : wins_[wi].retired;
}
bool Core::geometry_of(uint32_t win, uint32_t* w, uint32_t* h, uint32_t* stride) const {
    const int wi = find_by_id(win);
    if (wi < 0) return false;
    *w = wins_[wi].w;
    *h = wins_[wi].h;
    *stride = wins_[wi].stride;
    return true;
}

int Core::wstate_of(uint32_t id) const {
    const int i = find_by_id(id);
    return i < 0 ? -1 : int(wins_[i].wstate);
}

bool Core::win_state(uint32_t id, uint32_t* gen, int* pending, int* shown, uint8_t owner[kBuffers]) const {
    const int i = find_by_id(id);
    if (i < 0) return false;
    const Win& w = wins_[i];
    *gen = w.gen;
    *pending = w.pending;
    *shown = w.shown;
    for (uint32_t k = 0; k < kBuffers; k++) owner[k] = w.owner[k];
    return true;
}

bool Core::text_wanted(uint32_t win) const {
    const int wi = find_by_id(win);
    return wi >= 0 && wins_[wi].text && wins_[wi].wstate == kWinLive;
}

uint32_t Core::uid_of(uint32_t win) const {
    const int wi = find_by_id(win);
    return wi < 0 ? 0 : wins_[wi].uid;
}

int Core::keyboard_client() const {
    for (uint32_t i = 0; i < kMaxConns; i++)
        if (slots_[i].st == CState::Active && slots_[i].uid == kKeyboardUid) return int(i);
    return -1;
}

void Core::send(int c, const Msg& m) {
    if (state(c) != CState::Active) return;
    Action a = blank(ActionKind::Send, c, slots_[c].uid);
    a.msg = m;
    push(a);
}

void Core::push(const Action& a) {
    if (nq_ >= kMaxActions) {
        overflow_ = true;
        return;
    }
    q_[nq_++] = a;
}

void Core::fail(int c, uint32_t code) {
    Slot& s = slots_[c];
    Action e = blank(ActionKind::Send, c, s.uid);
    e.msg.type = kMsgError;
    e.msg.v[0] = code;
    push(e);
    push(blank(ActionKind::Close, c, s.uid));
    s.st = CState::Closing;
    s.in_txn = false;
    s.txn_n = 0;
}

void Core::apply(int c, const Msg& m, uint32_t group) {
    Action a = blank(ActionKind::Apply, c, slots_[c].uid);
    a.win = uint32_t(m.v[0]);
    a.group = group;
    a.msg = m;
    push(a);
}

bool Core::take_token(Slot& s, uint64_t now) {
    const bool sys = is_system(s.uid);
    const uint64_t rate = sys ? kSystemRate : kAppRate;
    const uint64_t cap = uint64_t(sys ? kSystemBurst : kAppBurst) * 1000;
    if (now > s.last_ns) {
        const uint64_t el = now - s.last_ns;
        if (el >= 1000000000ULL) {
            s.tokens_milli = cap;
            s.last_ns = now;
        } else {
            const uint64_t add = el * rate / 1000000;
            if (add > 0) {
                s.tokens_milli += add;
                s.last_ns += add * 1000000 / rate;
            }
            if (s.tokens_milli >= cap) {
                s.tokens_milli = cap;
                s.last_ns = now;
            }
        }
    }
    if (s.tokens_milli < 1000) return false;
    s.tokens_milli -= 1000;
    return true;
}

// ---- buffers ----

bool Core::alloc_set(uint32_t width, uint32_t height, uint64_t out[kBuffers], uint32_t* stride) {
    uint32_t st = 0;
    const uint64_t bytes = calc_bytes(width, height, &st);
    for (uint32_t i = 0; i < kBuffers; i++) out[i] = 0;
    for (uint32_t i = 0; i < kBuffers; i++) {
        out[i] = alloc_->alloc(bytes);
        if (out[i] == 0) {
            for (uint32_t j = 0; j < i; j++) alloc_->release(out[j]);
            for (uint32_t j = 0; j < kBuffers; j++) out[j] = 0;
            return false;
        }
    }
    *stride = st;
    return true;
}

void Core::free_win(Win& w) {
    for (uint32_t i = 0; i < kBuffers; i++)
        if (w.hnd[i]) alloc_->release(w.hnd[i]);
    if (w.retired) alloc_->release(w.retired);
    if (w.snap) alloc_->release(w.snap);
    memset(&w, 0, sizeof w);
}

// Libera o que a geracao velha nao precisa; o exibido espera o primeiro quadro novo.
void Core::retire_old(Win& w) {
    if (w.retired) {
        alloc_->release(w.retired);
        w.retired = 0;
        w.retired_bytes = 0;
    }
    for (uint32_t i = 0; i < kBuffers; i++) {
        if (!w.hnd[i]) continue;
        if (int(i) == w.shown) {
            w.retired = w.hnd[i];
            w.retired_bytes = w.buf_bytes;
        } else {
            alloc_->release(w.hnd[i]);
        }
        w.hnd[i] = 0;
    }
}

// Janela recolhida: sem buffers do app.
void Core::drop_buffers(Win& w) {
    for (uint32_t i = 0; i < kBuffers; i++) {
        if (w.hnd[i]) alloc_->release(w.hnd[i]);
        w.hnd[i] = 0;
        w.owner[i] = kOwnApp;
    }
    if (w.retired) {
        alloc_->release(w.retired);
        w.retired = 0;
        w.retired_bytes = 0;
    }
    w.pending = -1;
    w.shown = -1;
}

void Core::send_buffers(const Win& w) {
    Action a = blank(ActionKind::Send, w.client, w.uid);
    a.win = w.id;
    a.msg.type = kMsgWindowBuffers;
    a.msg.v[0] = w.id;
    a.msg.v[1] = w.gen;
    a.msg.v[2] = w.w;
    a.msg.v[3] = w.h;
    a.msg.v[4] = w.stride;
    a.msg.v[5] = kBuffers;
    for (uint32_t i = 0; i < kBuffers; i++) a.handles[i] = w.hnd[i];
    push(a);
}

void Core::send_released(const Win& w, uint32_t gen, uint32_t buf) {
    Action a = blank(ActionKind::Send, w.client, w.uid);
    a.win = w.id;
    a.msg.type = kMsgBufferReleased;
    a.msg.v[0] = w.id;
    a.msg.v[1] = gen;
    a.msg.v[2] = buf;
    push(a);
}

void Core::send_reclaimed(const Win& w) {
    Action a = blank(ActionKind::Send, w.client, w.uid);
    a.win = w.id;
    a.msg.type = kMsgBuffersReclaimed;
    a.msg.v[0] = w.id;
    push(a);
}

void Core::do_commit(int c, int wi, const Msg& m, uint32_t group) {
    Win& w = wins_[wi];
    if (w.wstate != kWinLive) return;  // recolhida: o app vai saber por BUFFERS_RECLAIMED
    const int64_t g = m.v[kCommitGen];
    if (g > int64_t(w.gen)) return fail(c, kErrInvalid);
    if (g < int64_t(w.gen)) {  // geracao antiga: ignora e devolve o buffer
        send_released(w, uint32_t(g), uint32_t(m.v[kCommitBuffer]));
        return;
    }
    const int b = int(m.v[kCommitBuffer]);
    if (w.owner[b] != kOwnApp) return fail(c, kErrNotYours);
    w.owner[b] = kOwnPending;
    if (w.pending >= 0) {  // mailbox: o mais novo vale
        w.owner[w.pending] = kOwnApp;
        send_released(w, w.gen, uint32_t(w.pending));
    }
    w.pending = int8_t(b);
    w.dl_on = false;  // o app respondeu
    apply(c, m, group);
}

bool Core::on_present(uint32_t id) {
    const int wi = find_by_id(id);
    if (wi < 0) return false;
    Win& w = wins_[wi];
    if (w.wstate != kWinLive || w.pending < 0) return false;
    if (w.shown >= 0) {
        w.owner[w.shown] = kOwnApp;
        send_released(w, w.gen, uint32_t(w.shown));
    }
    w.shown = w.pending;
    w.owner[w.shown] = kOwnShown;
    w.pending = -1;
    if (w.retired) {
        alloc_->release(w.retired);
        w.retired = 0;
        w.retired_bytes = 0;
    }
    if (w.snap) {  // primeiro quadro novo: o snapshot cumpriu o papel
        alloc_->release(w.snap);
        w.snap = 0;
        w.snap_bytes = 0;
    }
    return true;
}

// ---- ciclo de memoria ----

bool Core::on_background(uint32_t id) {
    const int wi = find_by_id(id);
    if (wi < 0) return false;
    Win& w = wins_[wi];
    if (w.wstate != kWinLive) return false;
    w.dl_on = false;
    w.frame_req = false;  // janela no fundo nao recebe FRAME
    if (w.shown >= 0 && w.snap == 0 && fits(w.uid, w.buf_bytes, 0)) {
        const uint64_t h = alloc_->alloc(w.buf_bytes);
        if (h != 0) {
            w.snap = h;
            w.snap_bytes = w.buf_bytes;
            w.wstate = kWinReclaiming;
            w.fg_pending = false;
            Action a = blank(ActionKind::SnapshotCopy, w.client, w.uid);
            a.win = w.id;
            a.handles[0] = w.hnd[w.shown];
            a.handles[1] = h;
            push(a);
            return true;
        }
    }
    // Sem quadro exibido, ou sem memoria para o snapshot: recolhe na hora.
    drop_buffers(w);
    w.wstate = kWinReclaimed;
    send_reclaimed(w);
    return true;
}

bool Core::on_snapshot_done(uint32_t id, uint64_t now) {
    const int wi = find_by_id(id);
    if (wi < 0) return false;
    Win& w = wins_[wi];
    if (w.wstate != kWinReclaiming) return false;
    drop_buffers(w);
    w.wstate = kWinReclaimed;
    send_reclaimed(w);
    Action ready = blank(ActionKind::SnapshotReady, w.client, w.uid);
    ready.win = w.id;
    push(ready);
    if (w.fg_pending) {
        w.fg_pending = false;
        foreground_locked(wi, now);
    }
    return true;
}

bool Core::on_foreground(uint32_t id, uint64_t now) {
    const int wi = find_by_id(id);
    if (wi < 0) return false;
    Win& w = wins_[wi];
    if (slots_[w.client].st != CState::Active) return false;
    if (w.wstate == kWinLive) return false;
    if (w.wstate == kWinReclaiming) {
        w.fg_pending = true;
        return true;
    }
    return foreground_locked(wi, now);
}

bool Core::foreground_locked(int wi, uint64_t now) {
    Win& w = wins_[wi];
    if (slots_[w.client].st != CState::Active) return false;
    uint32_t stride = 0;
    const uint64_t bytes = calc_bytes(w.w, w.h, &stride);
    uint64_t hs[kBuffers];
    if (!fits(w.uid, kBuffers * bytes, 0) || !alloc_set(w.w, w.h, hs, &stride)) {
        fail(w.client, kErrQuota);
        return false;
    }
    w.gen++;
    w.stride = stride;
    w.buf_bytes = bytes;
    for (uint32_t i = 0; i < kBuffers; i++) {
        w.hnd[i] = hs[i];
        w.owner[i] = kOwnApp;
    }
    w.pending = -1;
    w.shown = -1;
    w.wstate = kWinLive;
    w.frame_req = false;
    w.dl_on = true;  // o app tem 5 s para dar COMMIT da geracao nova
    w.dl_start = now;
    w.dl_warned = false;
    send_buffers(w);
    return true;
}

bool Core::on_frame(uint32_t id, uint32_t seq, uint64_t target_ns, uint64_t /*now*/) {
    const int wi = find_by_id(id);
    if (wi < 0) return false;
    Win& w = wins_[wi];
    if (w.wstate != kWinLive || slots_[w.client].st != CState::Active) return false;
    Action a = blank(ActionKind::Send, w.client, w.uid);
    a.win = w.id;
    a.msg.type = kMsgFrame;
    a.msg.v[0] = w.id;
    a.msg.v[1] = seq;
    a.msg.v[2] = int64_t(target_ns & uint64_t(INT64_MAX));
    push(a);
    return true;  // sem prazo: app sem nada novo para desenhar nao responde ao FRAME
}

uint32_t Core::on_vsync(uint64_t target_ns, uint64_t now) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kMaxWindows; i++) {
        Win& w = wins_[i];
        if (!w.used || !w.frame_req) continue;
        w.frame_req = false;  // o pedido vale por um quadro; para animar o app pede de novo
        if (on_frame(w.id, ++frame_seq_, target_ns, now)) n++;
    }
    return n;
}

bool Core::needs_tick() const {
    for (const Win& w : wins_)
        if (w.used && (w.dl_on || w.frame_req)) return true;
    return false;
}

int Core::client_of(uint32_t id) const {
    const int wi = find_by_id(id);
    return wi < 0 ? -1 : int(wins_[wi].client);
}

int Core::deliver(uint32_t id, const Msg& m) {
    const int wi = find_by_id(id);
    if (wi < 0) return -1;
    const Win& w = wins_[wi];
    if (slots_[w.client].st != CState::Active) return -1;
    Action a = blank(ActionKind::Send, w.client, w.uid);
    a.win = id;
    a.msg = m;
    push(a);
    return int(w.client);
}

uint32_t Core::list_windows(uint32_t ids[], uint32_t uids[], uint32_t cap) const {
    uint32_t n = 0;
    for (const Win& w : wins_) {
        if (!w.used || n >= cap) continue;
        ids[n] = w.id;
        uids[n] = w.uid;
        n++;
    }
    return n;
}

void Core::on_tick(uint64_t now) {
    for (uint32_t i = 0; i < kMaxWindows; i++) {
        Win& w = wins_[i];
        if (!w.used || !w.dl_on) continue;
        Slot& s = slots_[w.client];
        if (s.st != CState::Active) continue;
        const uint64_t el = now > w.dl_start ? now - w.dl_start : 0;
        if (el >= kKillNs) {
            push(blank(ActionKind::Close, w.client, s.uid));  // sem ERROR: o app esta parado
            s.st = CState::Closing;
            s.in_txn = false;
            s.txn_n = 0;
        } else if (el >= kWarnNs && !w.dl_warned) {
            w.dl_warned = true;
            Action a = blank(ActionKind::Unresponsive, w.client, s.uid);
            a.win = w.id;
            push(a);
        }
    }
}

void Core::on_trim(int c) {
    if (c < 0 || c >= int(kMaxConns) || slots_[c].st != CState::Active) return;
    Action a = blank(ActionKind::Send, c, slots_[c].uid);
    a.msg.type = kMsgTrim;
    push(a);
}

// ---- conexoes ----

ConnectResult Core::on_connect(uint32_t uid, uint64_t now_ns, int* client) {
    *client = -1;
    const bool sys = is_system(uid);
    if (!sys && uid > kAppUidMax) return ConnectResult::BadUid;
    uint32_t same = 0;
    for (const Slot& s : slots_)
        if (s.st != CState::Free && s.uid == uid) same++;
    if (same >= (sys ? kConnsPerSystemUid : kConnsPerAppUid)) return ConnectResult::UidLimit;

    int slot = -1;
    for (uint32_t i = sys ? 0 : kSystemSlots; i < kMaxConns; i++) {
        if (slots_[i].st == CState::Free) {
            slot = int(i);
            break;
        }
    }
    if (slot < 0) return ConnectResult::NoSlot;
    Slot& s = slots_[slot];
    memset(&s, 0, sizeof s);
    s.st = CState::Connected;
    s.uid = uid;
    s.tokens_milli = uint64_t(sys ? kSystemBurst : kAppBurst) * 1000;
    s.last_ns = now_ns;
    nconns_++;
    *client = slot;
    return ConnectResult::Ok;
}

void Core::on_disconnect(int c) {
    if (c < 0 || c >= int(kMaxConns) || slots_[c].st == CState::Free) return;
    const uint32_t uid = slots_[c].uid;
    for (Win& w : wins_) {
        if (w.used && w.client == c) {
            Action a = blank(ActionKind::WindowDestroyed, c, uid);
            a.win = w.id;
            push(a);
            free_win(w);
        }
    }
    memset(&slots_[c], 0, sizeof slots_[c]);
    nconns_--;
}

void Core::on_message(int c, const Msg& m, uint64_t now) {
    if (c < 0 || c >= int(kMaxConns)) return;
    Slot& s = slots_[c];
    if (s.st == CState::Free || s.st == CState::Closing) return;

    if (!take_token(s, now)) return fail(c, kErrQuota);
    if (!msg_check(m, Dir::ToServer)) return fail(c, kErrInvalid);
    const StateRule* r = find_rule(m.type);
    if (!r) return fail(c, kErrInvalid);
    const uint32_t bit = s.st == CState::Connected ? kBitConnected : kBitActive;
    if (!(r->states & bit) || (s.in_txn && !r->in_txn)) return fail(c, kErrState);

    switch (m.type) {
    case kMsgHello: {
        if (m.v[0] != kProtocolVersion) return fail(c, kErrVersion);
        s.st = CState::Active;
        if (s.uid == kKeyboardUid) kbd_epoch_++;
        Action a = blank(ActionKind::Send, c, s.uid);
        a.msg.type = kMsgWelcome;
        a.msg.v[0] = kProtocolVersion;
        a.msg.v[1] = 0;
        a.msg.v[2] = cfg_.screen_w;
        a.msg.v[3] = s.uid == kSystemUiUid ? cfg_.screen_h : cfg_.screen_h - cfg_.nav_h;  // a barra ve a tela toda
        a.msg.v[4] = cfg_.refresh_mhz;
        a.msg.v[5] = band_for(s.uid);
        a.msg.v[6] = kBuffers;
        push(a);
        return;
    }
    case kMsgCreateWindow: {
        if (m.v[0] > cfg_.screen_w || m.v[1] > cfg_.screen_h) return fail(c, kErrSize);
        if (window_count(s.uid) >= kMaxWindowsPerUid) return fail(c, kErrQuota);
        int slot = -1;
        for (uint32_t i = 0; i < kMaxWindows; i++)
            if (!wins_[i].used) { slot = int(i); break; }
        if (slot < 0) return fail(c, kErrQuota);
        uint32_t stride = 0;
        const uint64_t bytes = calc_bytes(uint32_t(m.v[0]), uint32_t(m.v[1]), &stride);
        if (!fits(s.uid, kBuffers * bytes, 0)) return fail(c, kErrQuota);
        uint64_t hs[kBuffers];
        if (!alloc_set(uint32_t(m.v[0]), uint32_t(m.v[1]), hs, &stride)) return fail(c, kErrQuota);
        Win& w = wins_[slot];
        memset(&w, 0, sizeof w);
        w.used = true;
        w.id = next_win_++;
        if (next_win_ == 0) next_win_ = 1;
        w.client = c;
        w.uid = s.uid;
        w.w = uint32_t(m.v[0]);
        w.h = uint32_t(m.v[1]);
        w.gen = 0;
        w.stride = stride;
        w.buf_bytes = bytes;
        for (uint32_t i = 0; i < kBuffers; i++) w.hnd[i] = hs[i];
        w.pending = -1;
        w.shown = -1;
        Action a = blank(ActionKind::WindowCreated, c, s.uid);
        a.win = w.id;
        a.msg = m;
        push(a);
        send_buffers(w);
        return;
    }
    case kMsgResize: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        if (m.v[1] > cfg_.screen_w || m.v[2] > cfg_.screen_h) return fail(c, kErrSize);
        Win& w = wins_[wi];
        if (w.wstate != kWinLive) return;  // recolhida: ignorado
        uint32_t stride = 0;
        const uint64_t nb = calc_bytes(uint32_t(m.v[1]), uint32_t(m.v[2]), &stride);
        const uint64_t freed = uint64_t(kBuffers - (w.shown >= 0 ? 1u : 0u)) * w.buf_bytes +
                               (w.retired ? w.retired_bytes : 0);
        if (!fits(w.uid, kBuffers * nb, freed)) return fail(c, kErrQuota);
        uint64_t hs[kBuffers];
        if (!alloc_set(uint32_t(m.v[1]), uint32_t(m.v[2]), hs, &stride)) return fail(c, kErrQuota);
        apply(c, m, 0);
        retire_old(w);
        w.w = uint32_t(m.v[1]);
        w.h = uint32_t(m.v[2]);
        w.stride = stride;
        w.buf_bytes = nb;
        w.gen++;
        for (uint32_t i = 0; i < kBuffers; i++) {
            w.hnd[i] = hs[i];
            w.owner[i] = kOwnApp;
        }
        w.pending = -1;
        w.shown = -1;
        send_buffers(w);
        return;
    }
    case kMsgDestroyWindow: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        Action a = blank(ActionKind::WindowDestroyed, c, s.uid);
        a.win = wins_[wi].id;
        push(a);
        free_win(wins_[wi]);
        return;
    }
    case kMsgTextFocus: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        wins_[wi].text = m.v[1] != 0;
        return;
    }
    case kMsgTextInput: {
        if (s.uid != kKeyboardUid) return fail(c, kErrNotYours);
        if (!text_wanted(text_target_)) return;  // o campo ja saiu da frente: o texto se perde
        Msg t;
        memset(&t, 0, sizeof t);
        t.type = kMsgText;
        t.v[0] = text_target_;
        t.v[1] = m.v[0];
        (void)deliver(text_target_, t);
        return;
    }
    case kMsgNavBack: {
        if (s.uid != kSystemUiUid) return fail(c, kErrNotYours);
        if (wstate_of(back_target_) != kWinLive) return;
        for (uint32_t state : {kKeyDown, kKeyUp}) {
            Msg k;
            memset(&k, 0, sizeof k);
            k.type = kMsgKey;
            k.v[kKeyWin] = back_target_;
            k.v[kKeyCode] = kKeyBack;
            k.v[kKeyStateF] = state;
            k.v[kKeyTime] = int64_t(now > uint64_t(INT64_MAX) ? uint64_t(INT64_MAX) : now);
            (void)deliver(back_target_, k);
        }
        return;
    }
    case kMsgRequestFrame: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        if (wins_[wi].wstate == kWinLive) wins_[wi].frame_req = true;  // recolhida: sem buffers, ignora
        return apply(c, m, 0);
    }
    case kMsgCommit:
    case kMsgMove:
    case kMsgSetOpacity:
    case kMsgAnimate: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        if (m.type == kMsgCommit &&
            (m.v[kCommitX] + m.v[kCommitW] > wins_[wi].w || m.v[kCommitY] + m.v[kCommitH] > wins_[wi].h))
            return fail(c, kErrSize);
        if (s.in_txn) {
            if (s.txn_n >= kTxnMax) return fail(c, kErrTxnTooBig);
            s.txn[s.txn_n++] = m;
            return;
        }
        if (m.type == kMsgCommit) return do_commit(c, wi, m, 0);
        return apply(c, m, 0);
    }
    case kMsgTxnBegin:
        s.in_txn = true;
        s.txn_n = 0;
        return;
    case kMsgTxnEnd: {
        if (!s.in_txn) return fail(c, kErrState);
        const uint32_t g = next_group_++;
        if (next_group_ == 0) next_group_ = 1;
        for (uint32_t i = 0; i < s.txn_n; i++) {
            const Msg& tm = s.txn[i];
            if (tm.type == kMsgCommit) {
                const int wi = find_win(c, uint32_t(tm.v[0]));
                if (wi < 0) return fail(c, kErrNotYours);
                do_commit(c, wi, tm, g);
                if (s.st == CState::Closing) return;
            } else {
                apply(c, tm, g);
            }
        }
        s.in_txn = false;
        s.txn_n = 0;
        return;
    }
    default:
        return fail(c, kErrState);
    }
}

bool Core::check_invariants() const {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kMaxConns; i++) {
        const Slot& s = slots_[i];
        if (s.st == CState::Free) continue;
        n++;
        if (s.uid > kAppUidMax) return false;
        if (i < kSystemSlots && !is_system(s.uid)) return false;
        if (s.txn_n > kTxnMax) return false;
        if (s.in_txn && s.st != CState::Active) return false;
        uint32_t same = 0;
        for (const Slot& o : slots_)
            if (o.st != CState::Free && o.uid == s.uid) same++;
        if (same > (is_system(s.uid) ? kConnsPerSystemUid : kConnsPerAppUid)) return false;
    }
    if (n != nconns_) return false;
    for (uint32_t i = 0; i < kMaxWindows; i++) {
        const Win& w = wins_[i];
        if (!w.used) continue;
        if (w.id == 0 || w.client < 0 || w.client >= int(kMaxConns)) return false;
        const Slot& s = slots_[w.client];
        if (s.st == CState::Free || s.uid != w.uid) return false;
        if (w.w < 1 || w.w > cfg_.screen_w || w.h < 1 || w.h > cfg_.screen_h) return false;
        if (window_count(w.uid) > kMaxWindowsPerUid) return false;
        for (uint32_t j = i + 1; j < kMaxWindows; j++)
            if (wins_[j].used && wins_[j].id == w.id) return false;
        if (w.stride < 4 * w.w || w.stride % 64 != 0) return false;
        if (w.wstate > kWinReclaimed) return false;
        if (w.fg_pending && w.wstate != kWinReclaiming) return false;
        if (w.frame_req && w.wstate != kWinLive) return false;
        if (w.snap != 0 && w.snap_bytes == 0) return false;
        if (w.wstate == kWinReclaiming && (w.snap == 0 || w.shown < 0)) return false;
        if (w.pending < -1 || w.pending >= int(kBuffers) || w.shown < -1 || w.shown >= int(kBuffers))
            return false;
        if (w.pending >= 0 && w.pending == w.shown) return false;
        if (w.wstate == kWinReclaimed) {
            for (uint32_t k = 0; k < kBuffers; k++)
                if (w.hnd[k] != 0) return false;
            if (w.pending != -1 || w.shown != -1 || w.retired != 0 || w.dl_on) return false;
        } else {
            uint32_t np = 0, ns = 0;
            for (uint32_t k = 0; k < kBuffers; k++) {
                if (w.hnd[k] == 0 || w.owner[k] > kOwnShown) return false;
                np += w.owner[k] == kOwnPending;
                ns += w.owner[k] == kOwnShown;
                for (uint32_t l = k + 1; l < kBuffers; l++)
                    if (w.hnd[l] == w.hnd[k]) return false;
            }
            if (np != (w.pending >= 0 ? 1u : 0u) || ns != (w.shown >= 0 ? 1u : 0u)) return false;
            if (w.pending >= 0 && w.owner[w.pending] != kOwnPending) return false;
            if (w.shown >= 0 && w.owner[w.shown] != kOwnShown) return false;
        }
        if (uid_mem(w.uid) > uidq_ || total_mem() > globq_) return false;
    }
    return true;
}
