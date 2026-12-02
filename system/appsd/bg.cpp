// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "bg.h"

#include <string.h>

uint8_t bg_declared_from_permissions(uint16_t permissions) {
    uint8_t d = 0;
    if (permissions & kBgPermAudio) d |= uint8_t(1u << kBgAudio);
    if (permissions & kBgPermTransfer) d |= uint8_t(1u << kBgTransfer);
    return d;
}

uint32_t bg_begin(BgApp* app, bool foreground, uint32_t kind) {
    if (kind >= kBgKinds) return kBgUnknownKind;
    const uint8_t bit = uint8_t(1u << kind);
    if (!(app->declared & bit)) return kBgNotDeclared;
    if (app->active & bit) return kBgOk;
    if (!foreground && app->active == 0) return kBgNotAllowed;
    app->active = uint8_t(app->active | bit);
    return kBgOk;
}

void bg_end(BgApp* app, uint32_t kind) {
    if (kind >= kBgKinds) return;
    app->active = uint8_t(app->active & ~(1u << kind));
}

AppClass bg_class(const BgApp& app, bool foreground) {
    if (foreground) return AppClass::Foreground;
    return app.active != 0 ? AppClass::Working : AppClass::Cached;
}

bool bg_handle(BgApp* app, bool foreground, const BgMsg& in, BgMsg* reply, bool* has_reply) {
    memset(reply, 0, sizeof *reply);
    *has_reply = false;
    switch (in.type) {
    case kBgBegin:
        reply->type = kBgResult;
        reply->kind = in.kind;
        reply->code = bg_begin(app, foreground, in.kind);
        *has_reply = true;
        return true;
    case kBgEnd:
        bg_end(app, in.kind);
        return true;
    default:
        return false;
    }
}
