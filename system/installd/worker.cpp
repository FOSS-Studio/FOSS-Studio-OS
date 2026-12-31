// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "worker.h"

#include "decoder.h"
#include "harden.h"
#include "install.h"
#include "registry.h"
#include "remove.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// Copia para o campo de texto do resultado: sem controle, corta num limite de caractere UTF-8.
void put_text(InstMsg* r, const char* s) {
    size_t n = 0;
    while (s[n] && n < kInstTextField - 1) {
        r->text[n] = uint8_t(s[n]) < 0x20 || uint8_t(s[n]) == 0x7f ? ' ' : s[n];
        n++;
    }
    if (s[n]) {  // cortou: volta ate o inicio de um caractere
        while (n > 0 && (uint8_t(r->text[n]) & 0xC0) == 0x80) n--;
    }
    memset(r->text + n, 0, kInstTextField - n);
}

void result(InstMsg* r, uint32_t code, const char* text) {
    memset(r, 0, sizeof *r);
    r->type = kInstResult;
    r->code = code;
    put_text(r, text);
}

struct FdSrc {
    int fd;
};
bool fd_read(void* ctx, uint64_t off, void* buf, size_t n) {
    const int fd = static_cast<FdSrc*>(ctx)->fd;
    uint8_t* b = static_cast<uint8_t*>(buf);
    size_t got = 0;
    while (got < n) {
        const ssize_t r = pread(fd, b + got, n - got, off_t(off + got));
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        got += size_t(r);
    }
    return true;
}

}  // namespace

namespace {
// O init marca o /data temporario que poe no lugar de um disco de dados com erro (system/init/datadisk.h):
// o que fosse instalado nele sumiria ao reiniciar.
bool disk_broken(const char* root) {
    char p[512];
    struct stat st;
    const int w = snprintf(p, sizeof p, "%s/data/.disk-error", strcmp(root, "/") == 0 ? "" : root);
    return w > 0 && size_t(w) < sizeof p && lstat(p, &st) == 0;
}
}  // namespace

bool worker_prepare_data(void* ctx, const char* root, const char* id, uint32_t uid) {
    const WorkerConfig& cfg = *static_cast<const WorkerConfig*>(ctx);
    char p[512];
    if (snprintf(p, sizeof p, "%s/data/%s", root, id) >= int(sizeof p)) return false;
    if (mkdir(p, 0700) != 0 && errno != EEXIST) return false;
    // Abre sem seguir link e age no descritor: nada entre o teste e o chown.
    const int fd = open(p, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) return false;
    bool ok = fchmod(fd, 0700) == 0;
    if (ok && cfg.do_chown) ok = fchown(fd, uid, uid) == 0;
    close(fd);
    return ok;
}

void worker_install(const WorkerConfig& cfg, int pkg_fd, uint32_t flags, InstMsg* res) {
    if (disk_broken(cfg.root)) {
        result(res, kInstInternal, "o disco de dados esta com erro: nada e instalado");
        return;
    }
    struct stat st;
    const int acc = fcntl(pkg_fd, F_GETFL);
    if (fstat(pkg_fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size <= 0 || acc < 0 || (acc & O_ACCMODE) != O_RDONLY) {
        result(res, kInstBadRequest, "o pacote tem de ser um arquivo comum, nao vazio, aberto so para leitura");
        return;
    }
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0) {
        result(res, kInstInternal, "nao consegui criar o canal do decodificador");
        return;
    }
    const pid_t child = fork();
    if (child < 0) {
        close(sv[0]);
        close(sv[1]);
        result(res, kInstInternal, "nao consegui criar o processo do decodificador");
        return;
    }
    if (child == 0) {
        close(sv[0]);
        HardenOptions h;
        memset(&h, 0, sizeof h);
        h.uid = cfg.decoder_uid;
        h.gid = cfg.decoder_gid;
        h.seccomp = cfg.seccomp;
        h.as_limit = cfg.decoder_as_limit;
        h.keep[0] = sv[1];
        h.keep[1] = pkg_fd;
        h.nkeep = 2;
        if (cfg.test_child_abort) _exit(77);
        char err[120];
        if (!harden_process(h, err, sizeof err)) {
            const ssize_t w = write(2, "installd: decodificador nao foi preso\n", 38);
            (void)w;
            _exit(111);
        }
        _exit(decoder_serve(sv[1], pkg_fd));
    }
    close(sv[1]);

    RemoteDecoder rd(sv[0]);
    const FrameDecoder dec = rd.decoder();
    InstallOptions opt = {};
    opt.downgrade = (flags & kInstFlagDowngrade) != 0;
    opt.decoder = &dec;
    opt.prepare_data = worker_prepare_data;
    opt.prepare_ctx = const_cast<WorkerConfig*>(&cfg);
    FdSrc fs{pkg_fd};
    Source src{fd_read, &fs, uint64_t(st.st_size)};
    InstallResult r;
    memset(&r, 0, sizeof r);
    const bool ok = install_package(cfg.root, src, opt, &r);

    close(sv[0]);  // o filho le EOF e sai
    int wst = 0;
    while (waitpid(child, &wst, 0) < 0 && errno == EINTR) {}

    if (ok) {
        result(res, kInstOk, r.msg);
        res->uid = r.uid;
        res->updated = r.updated ? 1 : 0;
        return;
    }
    if (WIFSIGNALED(wst) || (WIFEXITED(wst) && WEXITSTATUS(wst) == 111)) {
        // O filho morreu: seccomp ou nao conseguiu se prender. A instalacao ja falhou; o texto diz por que.
        char m[320];
        snprintf(m, sizeof m, "o decodificador %s; %s", WIFSIGNALED(wst) ? "foi morto" : "nao subiu", r.msg);
        result(res, kInstFailed, m);
    } else {
        result(res, kInstFailed, r.msg);
    }
    res->lib = uint32_t(r.code);
}

void worker_remove(const WorkerConfig& cfg, const char* id, uint32_t flags, InstMsg* res) {
    if (!reg_valid_id(id)) {
        result(res, kInstBadRequest, "id de app invalido");
        return;
    }
    RemoveResult rr;
    memset(&rr, 0, sizeof rr);
    if (remove_app(cfg.root, id, (flags & kInstFlagKeepData) != 0, &rr)) {
        char m[320];
        snprintf(m, sizeof m, "%s removido%s", id, (flags & kInstFlagKeepData) ? " (dados mantidos)" : "");
        result(res, kInstOk, m);
        return;
    }
    result(res, kInstFailed, rr.msg);
}
