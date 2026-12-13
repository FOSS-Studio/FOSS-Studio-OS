// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "plan.h"

#include <string.h>

namespace {
bool is_app(uint32_t uid) { return uid >= 10000 && uid <= 19999; }
}  // namespace

FgPlan::FgPlan() : n_(0), fg_(0) { memset(w_, 0, sizeof w_); }

int FgPlan::find(uint32_t win) const {
    for (uint32_t i = 0; i < n_; i++)
        if (w_[i].win == win) return int(i);
    return -1;
}

uint32_t FgPlan::windows_of(uint32_t uid) const {
    uint32_t c = 0;
    for (uint32_t i = 0; i < n_; i++)
        if (w_[i].uid == uid) c++;
    return c;
}

bool FgPlan::window_new(uint32_t win, uint32_t uid, PlanOut* out) {
    out->n = 0;
    if (!is_app(uid)) return true;
    const int at = find(win);
    if (at >= 0 && w_[at].uid == uid) return true;
    if (at < 0 && n_ == kPlanMaxWindows) return false;
    // janela com o mesmo id e outro uid: o id e unico no DDS, entao a anterior
    // acabou sem aviso; troca de dono sem contar duas vezes.
    if (windows_of(uid) >= kPlanWinsPerUid) return false;
    if (at >= 0) {
        w_[at].uid = uid;
    } else {
        w_[n_].win = win;
        w_[n_].uid = uid;
        n_++;
    }
    if (uid == fg_) {
        out->cmd[0].op = kPlanForeground;
        out->cmd[0].win = win;
        out->n = 1;
    }
    return true;
}

void FgPlan::window_gone(uint32_t win) {
    const int at = find(win);
    if (at < 0) return;
    for (uint32_t i = uint32_t(at); i + 1 < n_; i++) w_[i] = w_[i + 1];
    n_--;
    memset(&w_[n_], 0, sizeof w_[n_]);
}

void FgPlan::clear_windows() {
    memset(w_, 0, sizeof w_);
    n_ = 0;
}

bool FgPlan::switch_to(uint32_t uid, PlanOut* out) {
    out->n = 0;
    if (!is_app(uid)) return false;
    if (uid == fg_) return true;
    if (windows_of(fg_) + windows_of(uid) > kPlanTxnMax) return false;
    for (uint32_t i = 0; i < n_; i++)
        if (w_[i].uid == fg_) {
            out->cmd[out->n].op = kPlanBackground;
            out->cmd[out->n].win = w_[i].win;
            out->n++;
        }
    for (uint32_t i = 0; i < n_; i++)
        if (w_[i].uid == uid) {
            out->cmd[out->n].op = kPlanForeground;
            out->cmd[out->n].win = w_[i].win;
            out->n++;
        }
    fg_ = uid;
    return true;
}
