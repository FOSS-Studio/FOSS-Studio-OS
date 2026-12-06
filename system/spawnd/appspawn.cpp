// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appspawn.h"

#include <string.h>

namespace {
bool in_range(uint32_t uid) { return uid >= kSpAppUidFirst && uid <= kSpAppUidLast; }
}  // namespace

RunTable::RunTable() : n_(0) { memset(bits_, 0, sizeof bits_); }

bool RunTable::running(uint32_t uid) const {
    if (!in_range(uid)) return false;
    const uint32_t i = uid - kSpAppUidFirst;
    return (bits_[i / 8] >> (i % 8)) & 1;
}

bool RunTable::mark_started(uint32_t uid) {
    if (!in_range(uid) || running(uid)) return false;
    const uint32_t i = uid - kSpAppUidFirst;
    bits_[i / 8] = uint8_t(bits_[i / 8] | (1u << (i % 8)));
    n_++;
    return true;
}

bool RunTable::mark_exited(uint32_t uid) {
    if (!in_range(uid) || !running(uid)) return false;
    const uint32_t i = uid - kSpAppUidFirst;
    bits_[i / 8] = uint8_t(bits_[i / 8] & ~(1u << (i % 8)));
    n_--;
    return true;
}

uint32_t spawn_decide(uint32_t uid, bool installed, bool running) {
    if (!in_range(uid)) return kSpBadUid;
    if (!installed) return kSpNotInstalled;
    if (running) return kSpRunning;
    return kSpOk;
}

bool spawn_handle(const SpMsg& in, bool installed, bool running, SpMsg* reply, bool* do_spawn) {
    memset(reply, 0, sizeof *reply);
    *do_spawn = false;
    if (in.type != kSpSpawn) return false;
    const uint32_t code = spawn_decide(in.uid, installed, running);
    reply->type = kSpResult;
    reply->uid = in.uid;
    reply->code = code;
    *do_spawn = code == kSpOk;
    return true;
}

bool kill_handle(const SpMsg& in, bool running, bool* do_kill) {
    *do_kill = false;
    if (in.type != kSpKill) return false;
    *do_kill = in_range(in.uid) && running;
    return true;
}

bool state_handle(const SpMsg& in, bool running, bool* do_apply) {
    *do_apply = false;
    if (in.type != kSpSetState) return false;
    *do_apply = in_range(in.uid) && running;
    return true;
}

bool exited_msg(uint32_t uid, uint32_t how, uint32_t value, SpMsg* out) {
    memset(out, 0, sizeof *out);
    if (how > kSpHowMax) return false;
    out->type = kSpExited;
    out->uid = uid;
    out->how = how;
    out->value = value;
    return true;
}
