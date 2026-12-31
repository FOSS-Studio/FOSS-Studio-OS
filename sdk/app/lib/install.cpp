// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "install.h"

#include "registry.h"
#include "sha256.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr size_t kPath = 4096;

int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }

bool rm_rf(const char* path) {
    struct stat st;
    if (lstat(path, &st) != 0) return errno == ENOENT;
    return nftw(path, rm_cb, 16, FTW_DEPTH | FTW_PHYS) == 0;
}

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

bool write_all(int fd, const uint8_t* p, size_t n) {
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

bool read_full(int fd, uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t r = read(fd, p, n);
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        p += r;
        n -= size_t(r);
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

__attribute__((format(printf, 3, 4)))
bool fail(InstallResult* r, InstallError c, const char* fmt, ...) {
    r->code = c;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->msg, sizeof r->msg, fmt, ap);
    va_end(ap);
    return false;
}

__attribute__((format(printf, 3, 4)))
bool pf(char* out, size_t cap, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int w = vsnprintf(out, cap, fmt, ap);
    va_end(ap);
    return w >= 0 && size_t(w) < cap;
}

void to_hex(const uint8_t* p, size_t n, char* out) {
    static const char d[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = d[p[i] >> 4];
        out[2 * i + 1] = d[p[i] & 15];
    }
    out[2 * n] = 0;
}

int cmp_ver(const uint32_t* a, const uint32_t* b) {
    for (int i = 0; i < 3; i++)
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

void ver_str(const uint32_t v[3], char* out, size_t cap) {
    snprintf(out, cap, "%u.%u.%u", v[0], v[1], v[2]);
}

void clear_dir(const char* dir) {
    DIR* d = opendir(dir);
    if (!d) return;
    while (struct dirent* de = readdir(d)) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        char p[kPath];
        if (snprintf(p, sizeof p, "%s/%s", dir, de->d_name) >= int(sizeof p)) continue;
        (void)rm_rf(p);
    }
    closedir(d);
}

// current -> <ver> (link relativo), trocado de uma vez com rename.
bool set_current(const char* appdir, const char* ver) {
    char tmp[kPath], cur[kPath];
    if (snprintf(tmp, sizeof tmp, "%s/.current-novo", appdir) >= int(sizeof tmp)) return false;
    if (snprintf(cur, sizeof cur, "%s/current", appdir) >= int(sizeof cur)) return false;
    (void)unlink(tmp);
    if (symlink(ver, tmp) != 0) return false;
    if (rename(tmp, cur) != 0) {
        (void)unlink(tmp);
        return false;
    }
    return fsync_dir(appdir);
}

void fix_app(const char* root, const char* id) {
    char appdir[kPath];
    if (snprintf(appdir, sizeof appdir, "%s/apps/%s", root, id) >= int(sizeof appdir)) return;
    AppRecord rec;
    const RegError e = reg_read_app(root, id, &rec);
    if (e == RegError::Corrupt) return;  // na duvida, nao apaga
    if (e != RegError::Ok || rec.state == AppState::Removed) {
        (void)rm_rf(appdir);
        return;
    }
    char ver[40];
    ver_str(rec.version, ver, sizeof ver);
    DIR* d = opendir(appdir);
    if (!d) return;
    while (struct dirent* de = readdir(d)) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        if (strcmp(de->d_name, ver) == 0 || strcmp(de->d_name, "current") == 0) continue;
        char p[kPath];
        if (snprintf(p, sizeof p, "%s/%s", appdir, de->d_name) >= int(sizeof p)) continue;
        (void)rm_rf(p);
    }
    closedir(d);
    char vdir[kPath];
    if (!pf(vdir, sizeof vdir, "%s/%s", appdir, ver)) return;
    struct stat st;
    if (lstat(vdir, &st) != 0 || !S_ISDIR(st.st_mode)) return;
    char cur[kPath], tgt[kPath];
    if (!pf(cur, sizeof cur, "%s/current", appdir)) return;
    const ssize_t n = readlink(cur, tgt, sizeof tgt - 1);
    if (n >= 0) tgt[n] = 0;
    if (n < 0 || strcmp(tgt, ver) != 0) {
        (void)rm_rf(cur);
        (void)set_current(appdir, ver);
    }
}

static_assert(kRegManifestMax == kMaxManifestBytes, "registry e manifesto concordam no tamanho");

// Manifesto sem app instalado (sem registro, ou registro `removed`) e sobra de uma
// queda entre as duas gravacoes: apaga. Registro corrompido: na duvida, nao apaga.
void fix_manifests(const char* root) {
    char dir[kPath];
    if (!pf(dir, sizeof dir, "%s/data/system/manifests", root)) return;
    DIR* d = opendir(dir);
    if (!d) return;
    while (struct dirent* de = readdir(d)) {
        const char* name = de->d_name;
        if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
        char p[kPath];
        if (!pf(p, sizeof p, "%s/%s", dir, name)) continue;
        if (strncmp(name, ".tmp-", 5) == 0) {
            (void)unlink(p);
            continue;
        }
        if (!reg_valid_id(name)) continue;  // nao e nosso: nao mexe
        AppRecord rec;
        const RegError e = reg_read_app(root, name, &rec);
        if (e == RegError::NotFound || (e == RegError::Ok && rec.state == AppState::Removed))
            (void)unlink(p);
    }
    closedir(d);
}

void cleanup_locked(const char* root) {
    char p[kPath];
    snprintf(p, sizeof p, "%s/data/system/staging", root);
    clear_dir(p);
    fix_manifests(root);
    snprintf(p, sizeof p, "%s/apps", root);
    DIR* d = opendir(p);
    if (!d) return;
    while (struct dirent* de = readdir(d)) {
        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0) continue;
        fix_app(root, de->d_name);
    }
    closedir(d);
}

struct Out {
    int fd;
};
bool out_sink(void* c, const uint8_t* d, size_t n) { return write_all(((Out*)c)->fd, d, n); }

bool extract(const VerifiedPackage& vp, const FrameDecoder& dec, const char* stage, InstallResult* r) {
    const Index& ix = vp.index();
    PackageError pe;
    memset(&pe, 0, sizeof pe);
    for (uint32_t i = 0; i < ix.file_count; i++) {
        const FileEntry f = file_entry(ix, i);
        char path[kPath];
        if (snprintf(path, sizeof path, "%s/%.*s", stage, int(f.name_len), (const char*)f.name) >=
            int(sizeof path))
            return fail(r, InstallError::ExtractFailed, "caminho longo demais");
        if (f.type == kTypeDir) {
            if (!mkdir_p(path))
                return fail(r, InstallError::ExtractFailed, "não consegui criar %.*s",
                            int(f.name_len), (const char*)f.name);
            continue;
        }
        char parent[kPath];
        memcpy(parent, path, strlen(path) + 1);
        *strrchr(parent, '/') = 0;
        if (!mkdir_p(parent))
            return fail(r, InstallError::ExtractFailed, "não consegui criar a pasta de %.*s",
                        int(f.name_len), (const char*)f.name);
        const int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd < 0)
            return fail(r, InstallError::ExtractFailed, "não consegui criar %.*s: %s",
                        int(f.name_len), (const char*)f.name, strerror(errno));
        Out o{fd};
        bool ok = read_file_with(vp, dec, i, out_sink, &o, &pe);
        if (ok) ok = fchmod(fd, f.mode ? 0755 : 0644) == 0 && fsync(fd) == 0;
        if (close(fd) != 0) ok = false;
        if (!ok) {
            r->pkg = pe;
            return fail(r, InstallError::ExtractFailed, "falha ao extrair %.*s",
                        int(f.name_len), (const char*)f.name);
        }
    }
    return true;
}

// Rele o que foi gravado: tipo, tamanho, modo e SHA-256 de cada chunk.
bool verify_staged(const VerifiedPackage& vp, const char* stage, InstallResult* r) {
    const Index& ix = vp.index();
    uint8_t buf[kChunkSize];
    for (uint32_t i = 0; i < ix.file_count; i++) {
        const FileEntry f = file_entry(ix, i);
        char path[kPath];
        if (!pf(path, sizeof path, "%s/%.*s", stage, int(f.name_len), (const char*)f.name))
            return fail(r, InstallError::ExtractFailed, "caminho longo demais");
        struct stat st;
        if (lstat(path, &st) != 0)
            return fail(r, InstallError::ExtractFailed, "%.*s sumiu", int(f.name_len),
                        (const char*)f.name);
        if (f.type == kTypeDir) {
            if (!S_ISDIR(st.st_mode))
                return fail(r, InstallError::ExtractFailed, "%.*s não é diretório",
                            int(f.name_len), (const char*)f.name);
            continue;
        }
        if (!S_ISREG(st.st_mode) || uint64_t(st.st_size) != f.size ||
            (st.st_mode & 07777) != (f.mode ? 0755u : 0644u))
            return fail(r, InstallError::ExtractFailed, "%.*s com tipo, tamanho ou modo errado",
                        int(f.name_len), (const char*)f.name);
        if (f.chunk_count == 0) continue;
        const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0)
            return fail(r, InstallError::ExtractFailed, "não consegui reler %.*s",
                        int(f.name_len), (const char*)f.name);
        for (uint32_t j = 0; j < f.chunk_count; j++) {
            const ChunkEntry c = chunk_entry(ix, f.first_chunk + j);
            uint8_t h[32];
            if (!read_full(fd, buf, c.size) || (sha256(buf, c.size, h), memcmp(h, c.sha256, 32) != 0)) {
                close(fd);
                return fail(r, InstallError::ExtractFailed, "%.*s não confere com o índice",
                            int(f.name_len), (const char*)f.name);
            }
        }
        close(fd);
    }
    return true;
}

bool install_locked(const char* root, const Source& src, const InstallOptions& opt,
                    InstallResult* r) {
    cleanup_locked(root);

    PackageError pe;
    memset(&pe, 0, sizeof pe);
    VerifiedPackage* vp = verify_package(src, &pe);
    if (!vp) {
        r->pkg = pe;
        return fail(r, InstallError::BadPackage, "pacote inválido (região %d, índice %u, código %d): %s",
                    int(pe.region), pe.index, int(pe.code), pe.detail);
    }
    struct Guard {
        VerifiedPackage* v;
        ~Guard() { free_verified(v); }
    } guard{vp};

    const Manifest& m = vp->manifest();
    char key[65];
    to_hex(vp->public_key(), 32, key);

    char sysroot[kPath];
    if (!reg_system_root(root, sysroot, sizeof sysroot))
        return fail(r, InstallError::Io, "caminho de instalação longo demais");
    AppRecord sys;
    const RegError se = reg_read_app(sysroot, m.id, &sys);
    if (se == RegError::Ok && sys.state == AppState::Installed)
        return fail(r, InstallError::SystemApp, "%s é um app do sistema; ele só muda junto com o OS", m.id);
    if (se != RegError::Ok && se != RegError::NotFound)
        return fail(r, InstallError::RegistryFailed, "não consegui conferir o registro do sistema de %s", m.id);

    AppRecord old;
    memset(&old, 0, sizeof old);
    const RegError re = reg_read_app(root, m.id, &old);
    if (re == RegError::Corrupt)
        return fail(r, InstallError::RegistryFailed, "registro de %s corrompido", m.id);
    if (re != RegError::Ok && re != RegError::NotFound)
        return fail(r, InstallError::Io, "não consegui ler o registro de %s", m.id);
    const bool have = re == RegError::Ok;
    bool replacing = false;
    if (have) {
        if (strcmp(old.key_hex, key) != 0)
            return fail(r, InstallError::KeyMismatch,
                        "%s já foi instalado com outra chave\n  fixada: %s\n  do pacote: %s", m.id,
                        old.key_hex, key);
        if (old.state == AppState::Installed) {
            const int c = cmp_ver(m.version, old.version);
            if (c == 0) return fail(r, InstallError::AlreadyInstalled, "%s já está instalado nesta versão", m.id);
            if (c < 0) {
                if (!opt.downgrade)
                    return fail(r, InstallError::DowngradeNeedsFlag,
                                "versão menor que a instalada; use --downgrade (os dados do app não "
                                "são alterados e o app antigo pode não entendê-los)");
                if (pin_is_set(root))
                    return fail(r, InstallError::PinBlocked,
                                "downgrade exige o PIN, e a verificação de PIN ainda não está implementada");
            }
            replacing = true;
        }
    }

    // Staging
    static int counter = 0;
    char stage[kPath];
    snprintf(stage, sizeof stage, "%s/data/system/staging/%d-%d", root, int(getpid()), ++counter);
    if (mkdir(stage, 0755) != 0)
        return fail(r, InstallError::Io, "não consegui criar o staging: %s", strerror(errno));
    LocalDecoderState local_state;
    const FrameDecoder local = local_decoder(&local_state, &src);
    if (!extract(*vp, opt.decoder ? *opt.decoder : local, stage, r) || !verify_staged(*vp, stage, r)) {
        (void)rm_rf(stage);
        return false;
    }

    uint32_t uid = old.uid;
    if (!have) {
        const RegError ue = reg_reserve_uid(root, &uid);
        if (ue != RegError::Ok) {
            (void)rm_rf(stage);
            return fail(r, ue == RegError::NoUids ? InstallError::NoUids : InstallError::RegistryFailed,
                        ue == RegError::NoUids ? "acabaram os uids (10000 a 19999)"
                                               : "não consegui reservar o uid");
        }
    }

    if (opt.prepare_data && !opt.prepare_data(opt.prepare_ctx, root, m.id, uid)) {
        (void)rm_rf(stage);
        return fail(r, InstallError::Io, "não consegui preparar a pasta de dados de %s", m.id);
    }

    char appdir[kPath], ver[40], dest[kPath];
    ver_str(m.version, ver, sizeof ver);
    if (!pf(appdir, sizeof appdir, "%s/apps/%s", root, m.id) ||
        !pf(dest, sizeof dest, "%s/%s", appdir, ver)) {
        (void)rm_rf(stage);
        return fail(r, InstallError::Io, "caminho de instalação longo demais");
    }
    struct stat st;
    if (!mkdir_p(appdir) || lstat(dest, &st) == 0 || rename(stage, dest) != 0) {
        (void)rm_rf(stage);
        return fail(r, InstallError::Io, "não consegui mover para %s", dest);
    }
    (void)fsync_dir(appdir);

    // O manifesto verificado vai antes do registro: o registro e o ponto em que o app
    // existe, e quem executa o app precisa do manifesto nesse momento. Numa atualizacao
    // guarda o antigo para voltar atras se o registro falhar.
    uint8_t oldman[kRegManifestMax + 1];
    size_t oldman_n = 0;
    const bool had_man =
        have && reg_read_manifest(root, m.id, oldman, sizeof oldman, &oldman_n) == RegError::Ok;
    if (reg_write_manifest(root, m.id, vp->manifest_bytes(), vp->layout().manifest_size) != RegError::Ok) {
        (void)rm_rf(dest);
        if (!have) (void)rmdir(appdir);
        return fail(r, InstallError::RegistryFailed, "não consegui gravar o manifesto");
    }

    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    memcpy(rec.version, m.version, sizeof rec.version);
    memcpy(rec.key_hex, key, sizeof key);
    rec.state = AppState::Installed;
    if (reg_write_app(root, m.id, rec) != RegError::Ok) {
        if (had_man) (void)reg_write_manifest(root, m.id, oldman, oldman_n);
        else (void)reg_delete_manifest(root, m.id);
        (void)rm_rf(dest);
        if (!have) (void)rmdir(appdir);
        return fail(r, InstallError::RegistryFailed, "não consegui gravar o registro");
    }
    // A partir daqui o app existe nesta versao.
    r->uid = uid;
    r->updated = replacing;
    if (!set_current(appdir, ver))
        return fail(r, InstallError::Io,
                    "registro gravado, mas não consegui trocar o current (a limpeza conserta)");
    if (replacing) {
        char oldver[40], olddir[kPath];
        ver_str(old.version, oldver, sizeof oldver);
        if (pf(olddir, sizeof olddir, "%s/%s", appdir, oldver)) (void)rm_rf(olddir);
    }
    r->code = InstallError::Ok;
    snprintf(r->msg, sizeof r->msg, "%s %s instalado (uid %u)", m.id, ver, uid);
    return true;
}

bool fd_pread(void* c, uint64_t off, void* buf, size_t n) {
    const int fd = *(int*)c;
    uint8_t* p = (uint8_t*)buf;
    while (n > 0) {
        const ssize_t r = pread(fd, p, n, off_t(off));
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return false;
        p += r;
        n -= size_t(r);
        off += uint64_t(r);
    }
    return true;
}

}  // namespace

bool pin_is_set(const char* root) {
    char p[kPath];
    snprintf(p, sizeof p, "%s/data/system/pin", root);
    struct stat st;
    return lstat(p, &st) == 0;
}

bool install_package(const char* root, const Source& src, const InstallOptions& opt,
                     InstallResult* r) {
    memset(r, 0, sizeof *r);
    if (reg_init(root) != RegError::Ok)
        return fail(r, InstallError::Io, "não consegui preparar data/system");
    int lk = -1;
    const RegError le = reg_lock(root, &lk);
    if (le == RegError::Busy) return fail(r, InstallError::Busy, "outra instalação está em andamento");
    if (le != RegError::Ok) return fail(r, InstallError::Io, "não consegui pegar a trava");
    const mode_t oldmask = umask(022);
    const bool ok = install_locked(root, src, opt, r);
    umask(oldmask);
    reg_unlock(lk);
    return ok;
}

bool install_file(const char* root, const char* pkg_path, const InstallOptions& opt,
                  InstallResult* r) {
    memset(r, 0, sizeof *r);
    const int fd = open(pkg_path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return fail(r, InstallError::Io, "não consegui abrir %s: %s", pkg_path, strerror(errno));
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        close(fd);
        return fail(r, InstallError::Io, "%s não é um arquivo regular", pkg_path);
    }
    int fdv = fd;
    Source src{fd_pread, &fdv, uint64_t(st.st_size)};
    const bool ok = install_package(root, src, opt, r);
    close(fd);
    return ok;
}

bool install_cleanup(const char* root) {
    if (reg_init(root) != RegError::Ok) return false;
    int lk = -1;
    if (reg_lock(root, &lk) != RegError::Ok) return false;
    cleanup_locked(root);
    reg_unlock(lk);
    return true;
}
