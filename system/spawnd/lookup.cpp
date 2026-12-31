// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "lookup.h"

#include "manifest.h"  // sdk/app/lib
#include "registry.h"  // sdk/app/lib

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "appspawn.h"

static_assert(kLaunchIdMax == kMaxId, "id: spawnd e manifesto concordam");
static_assert(kLaunchExecMax == kMaxPath, "executable: spawnd e manifesto concordam");

namespace {

bool in_app_range(uint32_t uid) { return uid >= kSpAppUidFirst && uid <= kSpAppUidLast; }

// Le o manifesto guardado de `id` e preenche *out. Corrupt se faltar (registro
// `installed` sem manifesto e corrupcao), se nao passar no parse_manifest ou se o
// id de dentro nao for o do registro.
LookupError read_info(const char* root, const char* id, AppInfo* out) {
    static_assert(kRegManifestMax == kMaxManifestBytes, "registry e manifesto concordam no tamanho");
    uint8_t buf[kRegManifestMax + 1];
    size_t n = 0;
    const RegError e = reg_read_manifest(root, id, buf, sizeof buf, &n);
    if (e == RegError::IoError) return LookupError::IoError;
    if (e != RegError::Ok) return LookupError::Corrupt;
    Manifest m;
    ParseError pe;
    if (!parse_manifest(buf, n, &m, &pe)) return LookupError::Corrupt;
    if (strcmp(m.id, id) != 0) return LookupError::Corrupt;
    if (strlen(m.id) > kLaunchIdMax || strlen(m.executable) > kLaunchExecMax) return LookupError::Corrupt;
    memset(out, 0, sizeof *out);
    memcpy(out->id, m.id, strlen(m.id));
    memcpy(out->executable, m.executable, strlen(m.executable));
    out->permissions = m.permissions;
    out->home = m.actions[size_t(ActionKind::Home)].present;
    return LookupError::Ok;
}

}  // namespace

namespace {
LookupError lookup_in(const char* root, uint32_t uid, AppInfo* out, size_t max_entries) {
    memset(out, 0, sizeof *out);
    if (!root || !launch_valid_base(root)) return LookupError::BadRoot;
    if (!in_app_range(uid)) return LookupError::NotFound;
    char dir[kLaunchPathMax];
    const int w = snprintf(dir, sizeof dir, "%s/data/system/packages", strcmp(root, "/") == 0 ? "" : root);
    if (w < 0 || size_t(w) >= sizeof dir) return LookupError::BadRoot;
    DIR* d = opendir(dir);
    if (!d) return errno == ENOENT ? LookupError::NotFound : LookupError::IoError;

    char found[kLaunchIdMax + 1];
    bool have = false, saw_corrupt = false, too_many = false;
    LookupError err = LookupError::Ok;
    size_t entries = 0;
    while (struct dirent* de = readdir(d)) {
        const char* name = de->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (++entries > max_entries) {
            too_many = true;
            break;
        }
        if (!reg_valid_id(name)) continue;  // .tmp-*, lixo: nao e registro
        AppRecord rec;
        const RegError e = reg_read_app(root, name, &rec);
        if (e == RegError::NotFound) continue;  // sumiu entre a listagem e a leitura
        if (e == RegError::IoError) {
            err = LookupError::IoError;
            break;
        }
        if (e != RegError::Ok) {  // corrompido: de quem? nao se sabe
            saw_corrupt = true;
            continue;
        }
        if (rec.state != AppState::Installed || rec.uid != uid) continue;
        if (have) {  // dois apps instalados com o mesmo uid
            err = LookupError::Corrupt;
            break;
        }
        have = true;
        memcpy(found, name, strlen(name) + 1);
    }
    closedir(d);
    if (err != LookupError::Ok) return err;
    if (too_many) return LookupError::Corrupt;
    if (!have) return saw_corrupt ? LookupError::Corrupt : LookupError::NotFound;
    return read_info(root, found, out);
}
}  // namespace

LookupError lookup_app(const char* root, uint32_t uid, AppInfo* out, size_t max_entries) {
    memset(out, 0, sizeof *out);
    if (!root || !launch_valid_base(root)) return LookupError::BadRoot;
    char sysroot[kLaunchPathMax];
    if (uid < kFirstUserUid && reg_system_root(root, sysroot, sizeof sysroot)) {
        const LookupError e = lookup_in(sysroot, uid, out, max_entries);
        if (e == LookupError::Ok) out->system = true;
        if (e != LookupError::NotFound) return e;
    }
    return lookup_in(root, uid, out, max_entries);
}

LaunchForUid launch_for_uid(const char* root, const char* cgroup_base, uint32_t uid,
                            uint64_t mem_total, LaunchPlan* out) {
    memset(out, 0, sizeof *out);
    if (!in_app_range(uid)) return LaunchForUid::BadUid;
    AppInfo info;
    switch (lookup_app(root, uid, &info)) {
    case LookupError::Ok: break;
    case LookupError::NotFound: return LaunchForUid::NotInstalled;
    case LookupError::Corrupt: return LaunchForUid::Corrupt;
    case LookupError::IoError: return LaunchForUid::IoError;
    case LookupError::BadRoot: return LaunchForUid::PlanRefused;
    }
    LaunchIn in;
    in.root = root;
    in.cgroup_base = cgroup_base;
    in.id = info.id;
    in.uid = uid;
    in.executable = info.executable;
    in.system = info.system;
    in.mem_total = mem_total;
    if (launch_plan(in, out) != LaunchError::Ok) {
        memset(out, 0, sizeof *out);
        return LaunchForUid::PlanRefused;
    }
    return LaunchForUid::Ok;
}

namespace {
// Um passo: o menor uid > after entre os instalados, e o id dele. *dup: o uid achado esta em dois
// registros. false = nenhum, ou erro de leitura.
bool min_after(const char* root, uint32_t after, uint32_t* uid, char* id, bool* dup, size_t max_entries) {
    char dir[kLaunchPathMax];
    const int w = snprintf(dir, sizeof dir, "%s/data/system/packages", strcmp(root, "/") == 0 ? "" : root);
    if (w < 0 || size_t(w) >= sizeof dir) return false;
    DIR* d = opendir(dir);
    if (!d) return false;
    bool have = false;
    size_t entries = 0;
    bool ok = true;
    *dup = false;
    while (struct dirent* de = readdir(d)) {
        const char* name = de->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        if (++entries > max_entries) {
            ok = false;
            break;
        }
        if (!reg_valid_id(name)) continue;
        AppRecord rec;
        if (reg_read_app(root, name, &rec) != RegError::Ok) continue;
        if (rec.state != AppState::Installed || !in_app_range(rec.uid) || rec.uid <= after) continue;
        if (have && rec.uid == *uid) {
            *dup = true;
        } else if (!have || rec.uid < *uid) {
            have = true;
            *uid = rec.uid;
            *dup = false;
            memcpy(id, name, strlen(name) + 1);
        }
    }
    closedir(d);
    return ok && have;
}
}  // namespace

bool lookup_next_app(const char* root, uint32_t after, uint32_t* uid, char* name, size_t cap, size_t max_entries) {
    if (cap > 0) name[0] = 0;
    *uid = 0;
    if (!root || !launch_valid_base(root) || cap < kMaxName + 1) return false;
    char sysroot[kLaunchPathMax];
    if (!reg_system_root(root, sysroot, sizeof sysroot)) return false;
    for (;;) {  // cada volta avanca `after`, entao termina
        char id[kLaunchIdMax + 1], sid[kLaunchIdMax + 1];
        uint32_t u = 0, su = 0;
        bool dup = false, sdup = false;
        const bool have = min_after(root, after, &u, id, &dup, max_entries);
        const bool shave = min_after(sysroot, after, &su, sid, &sdup, max_entries);
        if (!have && !shave) return false;
        const bool sys = shave && (!have || su <= u);  // uid repetido: vale o do sistema
        const char* from = sys ? sysroot : root;
        if (sys) {
            u = su;
            dup = sdup;
            memcpy(id, sid, strlen(sid) + 1);
        }
        after = u;
        if (dup) continue;
        uint8_t buf[kRegManifestMax + 1];
        size_t n = 0;
        if (reg_read_manifest(from, id, buf, sizeof buf, &n) != RegError::Ok) continue;
        Manifest m;
        ParseError pe;
        if (!parse_manifest(buf, n, &m, &pe) || strcmp(m.id, id) != 0) continue;
        memcpy(name, m.name, strlen(m.name) + 1);
        *uid = u;
        return true;
    }
}
