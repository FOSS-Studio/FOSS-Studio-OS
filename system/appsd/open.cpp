// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "open.h"

#include <string.h>

OpenCaller open_caller(uint32_t uid, bool serves_home) {
    OpenCaller c;
    c.system = uid < kOpenSystemUidLimit;
    c.serves_home = serves_home;
    return c;
}

OpenDecision open_decide(const OpenCaller& caller, uint32_t target_uid, bool target_installed,
                         uint32_t current_fg_uid) {
    OpenDecision d;
    d.switch_fg = false;
    if (!caller.system && !caller.serves_home) {
        d.code = kOpenDenied;
    } else if (target_uid < kOpenAppUidFirst || target_uid > kOpenAppUidLast) {
        d.code = kOpenBadUid;
    } else if (!target_installed) {
        d.code = kOpenNotInstalled;
    } else {
        d.code = kOpenOk;
        d.switch_fg = target_uid != current_fg_uid;
    }
    return d;
}

bool open_handle(const OpenCaller& caller, const BgMsg& in, bool target_installed,
                 uint32_t current_fg_uid, BgMsg* reply, bool* switch_fg) {
    memset(reply, 0, sizeof *reply);
    *switch_fg = false;
    if (in.type != kBgOpen) return false;
    const OpenDecision d = open_decide(caller, in.uid, target_installed, current_fg_uid);
    reply->type = kBgOpenResult;
    reply->uid = in.uid;
    reply->code = d.code;
    *switch_fg = d.switch_fg;
    return true;
}
