// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "fixture.h"

#include "registry.h"  // sdk/app/lib

#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
void fx_rm_rf(const char* p) { (void)nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

bool fx_new_root(char* out, size_t cap) {
    const char* base = getenv("TMPDIR");
    snprintf(out, cap, "%s/appsd-fx-XXXXXX", base && *base ? base : "/tmp");
    if (!mkdtemp(out)) return false;
    return reg_init(out) == RegError::Ok;
}

static const char* kKey = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

static bool write_app(const char* root, const char* id, uint32_t uid, AppState st) {
    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    rec.version[0] = 1;
    memcpy(rec.key_hex, kKey, 65);
    rec.state = st;
    return reg_write_app(root, id, rec) == RegError::Ok;
}

bool fx_add_app(const char* root, const char* id, uint32_t uid, const char* perms) {
    if (!write_app(root, id, uid, AppState::Installed)) return false;
    char text[700];
    snprintf(text, sizeof text,
             "format = 1\nid = \"%s\"\nname = \"Teste\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
             "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/app\"\nlicense = \"MIT\"\n%s%s",
             id, perms && *perms ? "\n[permission]\n" : "", perms ? perms : "");
    return reg_write_manifest(root, id, (const uint8_t*)text, strlen(text)) == RegError::Ok;
}

bool fx_add_home_app(const char* root, const char* id, uint32_t uid) {
    if (!write_app(root, id, uid, AppState::Installed)) return false;
    char text[700];
    snprintf(text, sizeof text,
             "format = 1\nid = \"%s\"\nname = \"Launcher\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
             "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/app\"\nlicense = \"MIT\"\n\n[action.home]\n",
             id);
    return reg_write_manifest(root, id, (const uint8_t*)text, strlen(text)) == RegError::Ok;
}

bool fx_write_home(const char* root, const char* text, unsigned mode) {
    char p[600];
    snprintf(p, sizeof p, "%s/data/system/home", root);
    (void)unlink(p);
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, mode);
    if (fd < 0) return false;
    const bool ok = write(fd, text, strlen(text)) == ssize_t(strlen(text)) && fchmod(fd, mode) == 0;
    close(fd);
    return ok;
}

bool fx_add_removed(const char* root, const char* id, uint32_t uid) { return write_app(root, id, uid, AppState::Removed); }

bool fx_break_manifest(const char* root, const char* id) {
    char p[600];
    snprintf(p, sizeof p, "%s/data/system/manifests/%s", root, id);
    const int fd = open(p, O_WRONLY | O_TRUNC);
    if (fd < 0) return false;
    const char* junk = "isto nao e um manifesto\n";
    const bool ok = write(fd, junk, strlen(junk)) > 0;
    close(fd);
    return ok;
}
