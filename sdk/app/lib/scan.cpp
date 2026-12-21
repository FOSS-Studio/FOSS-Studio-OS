// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "scan.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr size_t kPathBuf = 4096;

void copy(char* d, size_t cap, const char* s) {
    size_t n = strlen(s);
    if (n > cap - 1) n = cap - 1;
    memcpy(d, s, n);
    d[n] = 0;
}

void problem(ScanResult* r, const char* path, const char* msg) {
    r->problem_total++;
    if (r->problems_kept >= kMaxProblemsKept) return;
    ScanProblem& p = r->problems[r->problems_kept++];
    copy(p.path, sizeof p.path, path);
    copy(p.msg, sizeof p.msg, msg);
}

bool name_ok(const char* rel) {
    for (const char* p = rel; *p; p++) {
        const unsigned char c = (unsigned char)*p;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' ||
              c == '_' || c == '/'))
            return false;
    }
    return true;
}

void add_entry(ScanResult* r, const char* rel, uint8_t type, uint8_t mode, uint64_t size) {
    if (r->entry_count >= kMaxFiles) {
        if (!r->too_many) {
            r->too_many = true;
            problem(r, "", "mais de 4096 entradas");
        }
        return;
    }
    ScanEntry& e = r->entries[r->entry_count++];
    copy(e.path, sizeof e.path, rel);
    e.type = type;
    e.mode = mode;
    e.size = size;
}

void walk(ScanResult* r, char* full, size_t flen, char* rel, size_t rlen, bool root);

// full/rel ja apontam para o filho (cfl/crl = tamanhos).
void child(ScanResult* r, char* full, size_t cfl, char* rel, size_t crl) {
    struct stat st;
    if (lstat(full, &st) != 0) {
        problem(r, rel, "lstat falhou");
        return;
    }
    if (crl > 128) {
        problem(r, rel, "caminho com mais de 128 bytes");
        return;
    }
    const bool good_name = name_ok(rel);
    if (!good_name) problem(r, rel, "nome fora do conjunto a-z 0-9 . - _");

    if (S_ISLNK(st.st_mode)) {
        problem(r, rel, "symlink");
    } else if (S_ISDIR(st.st_mode)) {
        walk(r, full, cfl, rel, crl, false);
    } else if (S_ISREG(st.st_mode)) {
        bool bad = !good_name;
        if (st.st_nlink > 1) {
            problem(r, rel, "hardlink");
            bad = true;
        }
        if (st.st_mode & (S_ISUID | S_ISGID | S_ISVTX)) {
            problem(r, rel, "setuid, setgid ou sticky");
            bad = true;
        }
        const unsigned perm = unsigned(st.st_mode & 0777);
        uint8_t mode = 0;
        if (perm == 0644) mode = 0;
        else if (perm == 0755) mode = 1;
        else {
            problem(r, rel, "modo diferente de 0644 e 0755");
            bad = true;
        }
        if (uint64_t(st.st_size) > kMaxFileBytes) {
            problem(r, rel, "arquivo maior que 1 GiB");
            bad = true;
        }
        if (!bad) add_entry(r, rel, kTypeFile, mode, uint64_t(st.st_size));
    } else {
        problem(r, rel, "tipo especial (dispositivo, socket ou fifo)");
    }
}

void walk(ScanResult* r, char* full, size_t flen, char* rel, size_t rlen, bool root) {
    DIR* d = opendir(full);
    if (!d) {
        problem(r, root ? "" : rel, "nao consegui abrir o diretorio");
        return;
    }
    uint32_t children = 0;
    while (struct dirent* de = readdir(d)) {
        const char* nm = de->d_name;
        if (strcmp(nm, ".") == 0 || strcmp(nm, "..") == 0) continue;
        children++;
        if (root && strcmp(nm, "manifest") == 0) continue;  // tratado a parte
        const size_t nl = strlen(nm);
        if (flen + 1 + nl >= kPathBuf) {
            problem(r, nm, "caminho longo demais");
            continue;
        }
        const size_t cfl = flen + 1 + nl;
        const size_t crl = rlen + (rlen ? 1 : 0) + nl;
        full[flen] = '/';
        memcpy(full + flen + 1, nm, nl);
        full[cfl] = 0;
        if (rlen) rel[rlen] = '/';
        memcpy(rel + rlen + (rlen ? 1 : 0), nm, nl);
        rel[crl] = 0;
        child(r, full, cfl, rel, crl);
        full[flen] = 0;
        rel[rlen] = 0;
    }
    closedir(d);
    if (!root && children == 0 && name_ok(rel)) add_entry(r, rel, kTypeDir, 1, 0);
}

bool read_manifest(ScanResult* r, const char* root) {
    char path[kPathBuf];
    snprintf(path, sizeof path, "%s/manifest", root);
    struct stat st;
    if (lstat(path, &st) != 0) {
        problem(r, "manifest", "manifest ausente");
        return false;
    }
    if (!S_ISREG(st.st_mode)) {
        problem(r, "manifest", "manifest nao e um arquivo regular");
        return false;
    }
    if (st.st_size < 1 || uint64_t(st.st_size) > kMaxManifestBytes) {
        problem(r, "manifest", "manifest vazio ou maior que 16 KiB");
        return false;
    }
    const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
        problem(r, "manifest", "nao consegui abrir o manifest");
        return false;
    }
    size_t got = 0;
    const size_t want = size_t(st.st_size);
    bool ok = true;
    while (got < want) {
        const ssize_t n = read(fd, r->manifest + got, want - got);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            ok = false;
            break;
        }
        got += size_t(n);
    }
    close(fd);
    if (!ok) {
        problem(r, "manifest", "falha ao ler o manifest");
        return false;
    }
    r->manifest_size = got;
    ParseError pe;
    if (!parse_manifest(r->manifest, got, &r->parsed, &pe)) {
        char msg[128];
        snprintf(msg, sizeof msg, "manifest linha %u (codigo %d): %s", pe.line, int(pe.code),
                 pe.detail);
        problem(r, "manifest", msg);
        return false;
    }
    return true;
}

const ScanEntry* find_entry(const ScanResult* r, const char* path) {
    for (uint32_t i = 0; i < r->entry_count; i++)
        if (strcmp(r->entries[i].path, path) == 0) return &r->entries[i];
    return nullptr;
}

void cross_check(ScanResult* r) {
    const Manifest& m = r->parsed;
    const ScanEntry* e = find_entry(r, m.executable);
    if (!e || e->type != kTypeFile || e->mode != 1)
        problem(r, m.executable, "executable ausente, nao e arquivo ou nao tem modo 0755");
    if (m.has_icon) {
        if (strcmp(m.icon, m.executable) == 0) {
            problem(r, m.icon, "icon igual ao executable");
        } else {
            const ScanEntry* i = find_entry(r, m.icon);
            if (!i || i->type != kTypeFile) problem(r, m.icon, "icon ausente ou nao e arquivo");
        }
    }
}

int cmp_entry(const void* a, const void* b) {
    const char* x = ((const ScanEntry*)a)->path;
    const char* y = ((const ScanEntry*)b)->path;
    const size_t lx = strlen(x), ly = strlen(y);
    const int c = memcmp(x, y, lx < ly ? lx : ly);
    if (c != 0) return c;
    return lx < ly ? -1 : (lx > ly ? 1 : 0);
}

}  // namespace

bool scan_dir(const char* root_in, ScanResult* r) {
    memset(r, 0, sizeof *r);
    r->entries = (ScanEntry*)malloc(sizeof(ScanEntry) * (kMaxFiles + 1));
    r->problems = (ScanProblem*)malloc(sizeof(ScanProblem) * kMaxProblemsKept);
    if (!r->entries || !r->problems) {
        r->problem_total = 1;
        return false;
    }
    char root[kPathBuf];
    size_t rl = strlen(root_in);
    if (rl == 0 || rl >= 3900) {
        problem(r, "", "caminho da pasta vazio ou longo demais");
        return false;
    }
    memcpy(root, root_in, rl + 1);
    while (rl > 1 && root[rl - 1] == '/') root[--rl] = 0;
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) {
        problem(r, root, "nao e uma pasta");
        return false;
    }

    const bool manifest_ok = read_manifest(r, root);
    char full[kPathBuf], rel[kPathBuf];
    memcpy(full, root, rl + 1);
    rel[0] = 0;
    walk(r, full, rl, rel, 0, true);
    if (manifest_ok && !r->too_many) cross_check(r);  // lista cortada na ordem do disco: diria "ausente" do que existe
    qsort(r->entries, r->entry_count, sizeof(ScanEntry), cmp_entry);
    return r->problem_total == 0;
}

void scan_free(ScanResult* r) {
    free(r->entries);
    free(r->problems);
    r->entries = nullptr;
    r->problems = nullptr;
    r->entry_count = r->problems_kept = 0;
}
