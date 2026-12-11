// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appreg.h"

#include "../spawnd/lookup.h"

#include <string.h>

bool registry_app_lookup(const char* root, uint32_t uid, AppMeta* out) {
    memset(out, 0, sizeof *out);
    AppInfo info;
    if (lookup_app(root, uid, &info) != LookupError::Ok) return false;
    out->bg_declared = bg_declared_from_permissions(info.permissions);
    return true;
}
