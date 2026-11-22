// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "core.h"

#include <string.h>

namespace {

constexpr uint32_t kBitConnected = 1, kBitActive = 2;

struct StateRule {
    uint32_t type;
    uint32_t states;  // estados em que o tipo e aceito
    bool in_txn;      // aceito com uma transacao aberta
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
    {kMsgPong, kBitActive, false},
    {kMsgDestroyWindow, kBitActive, false},
    {kMsgReleaseUnused, kBitActive, false},
};

const StateRule* find_rule(uint32_t type) {
    for (const StateRule& r : kRules)
        if (r.type == type) return &r;
    return nullptr;
}

bool is_system(uint32_t uid) { return uid < kSystemUidLimit; }

uint32_t band_for(uint32_t uid) { return is_system(uid) ? 500 : 300; }  // provisorio [P]

Action blank(ActionKind k, int c, uint32_t uid) {
    Action a;
    memset(&a, 0, sizeof a);
    a.kind = k;
    a.client = c;
    a.uid = uid;
    return a;
}

}  // namespace

size_t core_rule_count() { return sizeof kRules / sizeof kRules[0]; }
uint32_t core_rule_type(size_t i) { return kRules[i].type; }
bool core_has_rule(uint32_t type) { return find_rule(type) != nullptr; }

Core::Core(const CoreConfig& cfg) : cfg_(cfg), nconns_(0), next_win_(1), next_group_(1), nq_(0), overflow_(false) {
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

int Core::find_win(int client, uint32_t id) const {
    for (uint32_t i = 0; i < kMaxWindows; i++)
        if (wins_[i].used && wins_[i].client == client && wins_[i].id == id) return int(i);
    return -1;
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

// Balde de fichas em milifichas; last_ns avanca so pelo tempo que virou ficha.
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
            memset(&w, 0, sizeof w);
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
        Action a = blank(ActionKind::Send, c, s.uid);
        a.msg.type = kMsgWelcome;
        a.msg.v[0] = kProtocolVersion;
        a.msg.v[1] = 0;
        a.msg.v[2] = cfg_.screen_w;
        a.msg.v[3] = cfg_.screen_h;
        a.msg.v[4] = cfg_.refresh_mhz;
        a.msg.v[5] = band_for(s.uid);
        a.msg.v[6] = 3;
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
        Win& w = wins_[slot];
        w.used = true;
        w.id = next_win_++;
        if (next_win_ == 0) next_win_ = 1;  // ids nao se repetem na pratica (4 bilhoes)
        w.client = c;
        w.uid = s.uid;
        w.w = uint32_t(m.v[0]);
        w.h = uint32_t(m.v[1]);
        Action a = blank(ActionKind::WindowCreated, c, s.uid);
        a.win = w.id;
        a.msg = m;
        push(a);
        return;
    }
    case kMsgResize: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        if (m.v[1] > cfg_.screen_w || m.v[2] > cfg_.screen_h) return fail(c, kErrSize);
        wins_[wi].w = uint32_t(m.v[1]);
        wins_[wi].h = uint32_t(m.v[2]);
        return apply(c, m, 0);
    }
    case kMsgDestroyWindow: {
        const int wi = find_win(c, uint32_t(m.v[0]));
        if (wi < 0) return fail(c, kErrNotYours);
        Action a = blank(ActionKind::WindowDestroyed, c, s.uid);
        a.win = wins_[wi].id;
        push(a);
        memset(&wins_[wi], 0, sizeof wins_[wi]);
        return;
    }
    case kMsgRequestFrame:
    case kMsgReleaseUnused: {
        if (find_win(c, uint32_t(m.v[0])) < 0) return fail(c, kErrNotYours);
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
        for (uint32_t i = 0; i < s.txn_n; i++) apply(c, s.txn[i], g);
        s.in_txn = false;
        s.txn_n = 0;
        return;
    }
    default:  // PONG: ainda sem PING (fatia 2b)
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
    }
    return true;
}
