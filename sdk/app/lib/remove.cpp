// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "remove.h"

#include "registry.h"

#include <errno.h>
#include <ftw.h>
#include <stdarg.h>
#include <stdio.h>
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

__attribute__((format(printf, 2, 3)))
bool rfail(RemoveResult* r, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(r->msg, sizeof r->msg, fmt, ap);
    va_end(ap);
    return false;
}

struct Unlock {
    int fd;
    ~Unlock() { reg_unlock(fd); }
};

}  // namespace

bool remove_app(const char* root, const char* id, bool keep_data, RemoveResult* r) {
    memset(r, 0, sizeof *r);
    if (!reg_valid_id(id)) return rfail(r, "id inválido: %s", id);
    if (reg_init(root) != RegError::Ok) return rfail(r, "não consegui preparar data/system");
    int lk = -1;
    const RegError le = reg_lock(root, &lk);
    if (le == RegError::Busy) return rfail(r, "outra operação está em andamento");
    if (le != RegError::Ok) return rfail(r, "não consegui pegar a trava");
    Unlock guard{lk};

    AppRecord rec;
    const RegError e = reg_read_app(root, id, &rec);
    if (e == RegError::NotFound) return rfail(r, "%s não está instalado", id);
    if (e != RegError::Ok) return rfail(r, "registro de %s ilegível ou corrompido", id);
    if (keep_data && rec.state == AppState::Removed)
        return rfail(r, "%s já está removido (dados mantidos)", id);

    char appdir[kPath], datadir[kPath];
    if (snprintf(appdir, sizeof appdir, "%s/apps/%s", root, id) >= int(sizeof appdir) ||
        snprintf(datadir, sizeof datadir, "%s/data/%s", root, id) >= int(sizeof datadir))
        return rfail(r, "caminho longo demais");

    // 1. O registro muda primeiro: aqui o app deixa de existir.
    if (keep_data) {
        rec.state = AppState::Removed;
        if (reg_write_app(root, id, rec) != RegError::Ok)
            return rfail(r, "não consegui gravar o registro");
    } else if (reg_delete_app(root, id) != RegError::Ok) {
        return rfail(r, "não consegui apagar o registro");
    }
    // 2. Depois o manifesto e os arquivos.
    if (reg_delete_manifest(root, id) != RegError::Ok)
        return rfail(r, "registro atualizado, mas não consegui apagar o manifesto (a limpeza apaga depois)");
    if (!rm_rf(appdir))
        return rfail(r, "registro atualizado, mas não consegui apagar %s (a limpeza apaga depois)", appdir);
    if (!keep_data && !rm_rf(datadir))
        return rfail(r, "registro e app apagados, mas não consegui apagar %s", datadir);

    snprintf(r->msg, sizeof r->msg, keep_data ? "%s removido; dados mantidos (uid %u)"
                                              : "%s removido com os dados",
             id, rec.uid);
    return true;
}
