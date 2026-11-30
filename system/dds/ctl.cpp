// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "ctl.h"

void CtlLogic::run(const Msg& m, uint64_t now_ns) {
    const uint32_t win = uint32_t(m.v[0]);
    if (m.type == kCtlBackground) (void)core_.on_background(win);
    else (void)core_.on_foreground(win, now_ns);
}

bool CtlLogic::on_message(const Msg& m, uint64_t now_ns) {
    switch (m.type) {
    case kCtlBegin:
        if (in_txn_) return false;
        in_txn_ = true;
        n_ = 0;
        return true;
    case kCtlEnd: {
        if (!in_txn_) return false;
        const uint32_t n = n_;
        in_txn_ = false;
        n_ = 0;
        for (uint32_t i = 0; i < n; i++) run(q_[i], now_ns);
        return true;
    }
    case kCtlBackground:
    case kCtlForeground:
        if (!in_txn_) {
            run(m, now_ns);
            return true;
        }
        if (n_ >= kCtlTxnMax) {
            reset();
            return false;
        }
        q_[n_++] = m;
        return true;
    default:
        return false;
    }
}
