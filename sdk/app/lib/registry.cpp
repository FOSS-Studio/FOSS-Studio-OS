// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "registry.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr size_t kPath = 4096;

bool mkdir_p(const char* path) {
    char p[kPath];
    const size_t n = strlen(path);
    if (n == 0 || n >= sizeof p) return false;
    memcpy(p, path, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (p[i] == '/') {
            p[i] = 0;
            if (mkdir(p, 0755) != 0 && errno != EEXIST) return false;
            p[i] = '/';
        }
    }
    if (mkdir(p, 0755) != 0 && errno != EEXIST) return false;
    struct stat st;
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode);
}

bool join(char* out, const char* root, const char* rel) {
    const int w = snprintf(out, kPath, "%s/%s", root, rel);
    return w > 0 && size_t(w) < kPath;
}

bool write_all(int fd, const char* p, size_t n) {
    while (n > 0) {
        const ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        p += w;
        n -= size_t(w);
    }
    return true;
}

bool fsync_dir(const char* dir) {
    const int fd = open(dir, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = fsync(fd) == 0;
    close(fd);
    return ok;
}

// Temporario na mesma pasta, fsync, rename, fsync da pasta.
bool atomic_write(const char* dir, const char* name, const char* data, size_t n) {
    char tmp[kPath], fin[kPath];
    if (snprintf(tmp, sizeof tmp, "%s/.tmp-%d", dir, int(getpid())) >= int(sizeof tmp)) return false;
    if (snprintf(fin, sizeof fin, "%s/%s", dir, name) >= int(sizeof fin)) return false;
    const int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    // fchmod: o modo nao pode depender do umask de quem grava (appsd e spawnd, outros uids, precisam ler)
    bool ok = fchmod(fd, 0644) == 0 && write_all(fd, data, n) && fsync(fd) == 0;
    if (close(fd) != 0) ok = false;
    if (ok) ok = rename(tmp, fin) == 0;
    if (!ok) {
        (void)unlink(tmp);
        return false;
    }
    return fsync_dir(dir);
}

// Le o arquivo inteiro (ate cap-1 bytes). -1 = nao existe, -2 = erro/grande demais.
int read_small(const char* path, char* buf, size_t cap, size_t* n) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return errno == ENOENT ? -1 : -2;
    size_t got = 0;
    for (;;) {
        if (got == cap - 1) {
            char extra;
            const ssize_t r = read(fd, &extra, 1);
            close(fd);
            if (r != 0) return -2;
            *n = got;
            buf[got] = 0;
            return 0;
        }
        const ssize_t r = read(fd, buf + got, cap - 1 - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            close(fd);
            return -2;
        }
        if (r == 0) break;
        got += size_t(r);
    }
    close(fd);
    *n = got;
    buf[got] = 0;
    return 0;
}

// Numero decimal sem zero a esquerda, ate 7 digitos.
bool parse_dec(const char* s, size_t n, uint32_t* out) {
    if (n == 0 || n > 7 || (s[0] == '0' && n > 1)) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + uint32_t(s[i] - '0');
    }
    *out = v;
    return true;
}

bool hex64(const char* s) {
    for (int i = 0; i < 64; i++)
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return s[64] == 0;
}

bool version_ok(const uint32_t v[3]) {
    for (int i = 0; i < 3; i++)
        if (v[i] > 2026810) return false;
    return true;
}

bool rec_ok(const AppRecord& r) {
    return r.uid >= kFirstUid && r.uid <= kLastUid && version_ok(r.version) &&
           hex64(r.key_hex) && (r.state == AppState::Installed || r.state == AppState::Removed);
}

// Le um valor "chave = " no comeco de *p; devolve ponteiro para o valor e
// avanca *p para depois do '\n'. nullptr se a linha nao for exatamente assim.
const char* take_line(const char** p, const char* key, size_t* vlen) {
    const size_t kl = strlen(key);
    const char* s = *p;
    if (strncmp(s, key, kl) != 0 || s[kl] != ' ' || s[kl + 1] != '=' || s[kl + 2] != ' ')
        return nullptr;
    const char* v = s + kl + 3;
    const char* nl = strchr(v, '\n');
    if (!nl) return nullptr;
    *vlen = size_t(nl - v);
    *p = nl + 1;
    return v;
}

bool parse_version(const char* v, size_t n, uint32_t out[3]) {
    size_t st = 0;
    int part = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == n || v[i] == '.') {
            if (part > 2 || !parse_dec(v + st, i - st, &out[part])) return false;
            part++;
            st = i + 1;
        }
    }
    return part == 3;
}

}  // namespace

bool reg_valid_id(const char* id) {
    const size_t n = strlen(id);
    if (n < 3 || n > 64) return false;
    bool start = true;
    size_t parts = 1;
    for (size_t i = 0; i < n; i++) {
        const char c = id[i];
        if (start) {
            if (c < 'a' || c > 'z') return false;
            start = false;
        } else if (c == '.') {
            start = true;
            parts++;
        } else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return !start && parts >= 2;
}

RegError reg_init(const char* root) {
    char p[kPath];
    if (!join(p, root, "data/system/packages") || !mkdir_p(p)) return RegError::IoError;
    if (!join(p, root, "data/system/staging") || !mkdir_p(p)) return RegError::IoError;
    if (!join(p, root, "data/system/manifests") || !mkdir_p(p)) return RegError::IoError;
    return RegError::Ok;
}

RegError reg_read_app(const char* root, const char* id, AppRecord* out) {
    if (!reg_valid_id(id)) return RegError::BadArg;
    char rel[kPath], path[kPath];
    snprintf(rel, sizeof rel, "data/system/packages/%s", id);
    if (!join(path, root, rel)) return RegError::BadArg;
    char buf[512];
    size_t n = 0;
    const int r = read_small(path, buf, sizeof buf, &n);
    if (r == -1) return RegError::NotFound;
    if (r == -2) return RegError::Corrupt;

    const char* p = buf;
    size_t vl = 0;
    const char* v = take_line(&p, "format", &vl);
    if (!v || vl != 1 || v[0] != '1') return RegError::Corrupt;

    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    v = take_line(&p, "uid", &vl);
    if (!v || !parse_dec(v, vl, &rec.uid)) return RegError::Corrupt;

    v = take_line(&p, "version", &vl);
    if (!v || vl < 7 || v[0] != '"' || v[vl - 1] != '"' ||
        !parse_version(v + 1, vl - 2, rec.version))
        return RegError::Corrupt;

    v = take_line(&p, "key", &vl);
    if (!v || vl != 66 || v[0] != '"' || v[65] != '"') return RegError::Corrupt;
    memcpy(rec.key_hex, v + 1, 64);
    rec.key_hex[64] = 0;

    v = take_line(&p, "state", &vl);
    if (!v) return RegError::Corrupt;
    if (vl == 11 && memcmp(v, "\"installed\"", 11) == 0) rec.state = AppState::Installed;
    else if (vl == 9 && memcmp(v, "\"removed\"", 9) == 0) rec.state = AppState::Removed;
    else return RegError::Corrupt;

    if (*p != 0 || !rec_ok(rec)) return RegError::Corrupt;
    *out = rec;
    return RegError::Ok;
}

RegError reg_write_app(const char* root, const char* id, const AppRecord& rec) {
    if (!reg_valid_id(id) || !rec_ok(rec)) return RegError::BadArg;
    char dir[kPath];
    if (!join(dir, root, "data/system/packages")) return RegError::BadArg;
    char buf[512];
    const int n = snprintf(buf, sizeof buf,
                           "format = 1\nuid = %u\nversion = \"%u.%u.%u\"\nkey = \"%s\"\nstate = \"%s\"\n",
                           rec.uid, rec.version[0], rec.version[1], rec.version[2], rec.key_hex,
                           rec.state == AppState::Installed ? "installed" : "removed");
    if (n <= 0 || size_t(n) >= sizeof buf) return RegError::BadArg;
    return atomic_write(dir, id, buf, size_t(n)) ? RegError::Ok : RegError::IoError;
}

RegError reg_delete_app(const char* root, const char* id) {
    if (!reg_valid_id(id)) return RegError::BadArg;
    char rel[kPath], path[kPath], dir[kPath];
    snprintf(rel, sizeof rel, "data/system/packages/%s", id);
    if (!join(path, root, rel) || !join(dir, root, "data/system/packages")) return RegError::BadArg;
    if (unlink(path) != 0 && errno != ENOENT) return RegError::IoError;
    return fsync_dir(dir) ? RegError::Ok : RegError::IoError;
}

RegError reg_write_manifest(const char* root, const char* id, const uint8_t* data, size_t n) {
    if (!reg_valid_id(id) || !data || n == 0 || n > kRegManifestMax) return RegError::BadArg;
    char dir[kPath];
    if (!join(dir, root, "data/system/manifests")) return RegError::BadArg;
    return atomic_write(dir, id, (const char*)data, n) ? RegError::Ok : RegError::IoError;
}

RegError reg_read_manifest(const char* root, const char* id, uint8_t* buf, size_t cap, size_t* n) {
    *n = 0;
    if (!reg_valid_id(id) || !buf || cap < kRegManifestMax + 1) return RegError::BadArg;
    char rel[kPath], path[kPath];
    snprintf(rel, sizeof rel, "data/system/manifests/%s", id);
    if (!join(path, root, rel)) return RegError::BadArg;
    size_t got = 0;
    const int r = read_small(path, (char*)buf, kRegManifestMax + 1, &got);
    if (r == -1) return RegError::NotFound;
    if (r == -2 || got == 0) return RegError::Corrupt;
    *n = got;
    return RegError::Ok;
}

RegError reg_delete_manifest(const char* root, const char* id) {
    if (!reg_valid_id(id)) return RegError::BadArg;
    char rel[kPath], path[kPath], dir[kPath];
    snprintf(rel, sizeof rel, "data/system/manifests/%s", id);
    if (!join(path, root, rel) || !join(dir, root, "data/system/manifests")) return RegError::BadArg;
    if (unlink(path) != 0 && errno != ENOENT) return RegError::IoError;
    return fsync_dir(dir) ? RegError::Ok : RegError::IoError;
}

bool reg_system_root(const char* root, char* out, size_t cap) {
    const int w = snprintf(out, cap, "%s/system", strcmp(root, "/") == 0 ? "" : root);
    return w > 0 && size_t(w) < cap;
}

RegError reg_reserve_uid(const char* root, uint32_t* uid) {
    char dir[kPath], path[kPath];
    if (!join(dir, root, "data/system") || !join(path, root, "data/system/next-uid"))
        return RegError::BadArg;
    uint32_t next = kFirstUserUid;
    char buf[32];
    size_t n = 0;
    const int r = read_small(path, buf, sizeof buf, &n);
    if (r == -2) return RegError::Corrupt;
    if (r == 0) {
        if (n < 2 || buf[n - 1] != '\n' || !parse_dec(buf, n - 1, &next)) return RegError::Corrupt;
        if (next < kFirstUid || next > kLastUid + 1) return RegError::Corrupt;
    }
    if (next < kFirstUserUid) next = kFirstUserUid;  // registro de antes da faixa dos apps do sistema
    if (next > kLastUid) return RegError::NoUids;
    char out[32];
    const int w = snprintf(out, sizeof out, "%u\n", next + 1);
    if (!atomic_write(dir, "next-uid", out, size_t(w))) return RegError::IoError;
    *uid = next;
    return RegError::Ok;
}

RegError reg_lock(const char* root, int* fd) {
    char path[kPath];
    if (!join(path, root, "data/system/lock")) return RegError::BadArg;
    const int f = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (f < 0) return RegError::IoError;
    if (flock(f, LOCK_EX | LOCK_NB) != 0) {
        const bool busy = errno == EWOULDBLOCK;
        close(f);
        return busy ? RegError::Busy : RegError::IoError;
    }
    *fd = f;
    return RegError::Ok;
}

void reg_unlock(int fd) {
    if (fd >= 0) close(fd);  // fechar solta o flock
}
