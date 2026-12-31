// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "datadisk.h"

#include "registry.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

constexpr char kMke2fs[] = "/system/e2fs/mke2fs";

// "vd" e letras: disco inteiro (particao tem numero).
bool disk_name(const char* n) {
    if (n[0] != 'v' || n[1] != 'd' || !n[2] || strlen(n) > 8) return false;
    for (const char* p = n + 2; *p; p++)
        if (*p < 'a' || *p > 'z') return false;
    return true;
}

// vda < vdz < vdaa
bool before(const char* a, const char* b) {
    const size_t la = strlen(a), lb = strlen(b);
    return la != lb ? la < lb : strcmp(a, b) < 0;
}

bool has_data_serial(const char* sysblock, const char* name) {
    char p[512];
    if (snprintf(p, sizeof p, "%s/%s/serial", sysblock, name) >= int(sizeof p)) return false;
    const int fd = open(p, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char b[32];
    ssize_t n = read(fd, b, sizeof b - 1);
    close(fd);
    if (n < 0) return false;
    while (n > 0 && b[n - 1] == '\n') n--;
    b[n] = 0;
    return strcmp(b, kDataSerial) == 0;
}

// Le n bytes em off; devolve quantos vieram (menos so no fim do disco) ou -1.
ssize_t read_at(int fd, void* buf, size_t n, off_t off) {
    size_t got = 0;
    while (got < n) {
        const ssize_t r = pread(fd, static_cast<char*>(buf) + got, n - got, off + off_t(got));
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) break;
        got += size_t(r);
    }
    return ssize_t(got);
}

}  // namespace

void disks_find(const char* sysblock, Disks* out) {
    out->system[0] = out->data[0] = 0;
    DIR* d = opendir(sysblock);
    if (!d) return;
    char sys[16] = "", data[16] = "";
    while (struct dirent* de = readdir(d)) {
        const char* n = de->d_name;
        if (!disk_name(n)) continue;
        char* best = has_data_serial(sysblock, n) ? data : sys;
        if (!best[0] || before(n, best)) memcpy(best, n, strlen(n) + 1);
    }
    closedir(d);
    if (sys[0]) snprintf(out->system, sizeof out->system, "/dev/%s", sys);
    if (data[0]) snprintf(out->data, sizeof out->data, "/dev/%s", data);
}

bool disk_blank(int fd, bool* blank) {
    *blank = false;
    static char buf[64 * 1024];
    for (off_t off = 0; off < 1024 * 1024; off += off_t(sizeof buf)) {
        if (read_at(fd, buf, sizeof buf, off) != ssize_t(sizeof buf)) return false;  // menor que 1 MiB: nao e disco nosso
        for (size_t i = 0; i < sizeof buf; i++)
            if (buf[i]) return true;
    }
    const off_t backups[] = {32768, 98304, 163840, 229376, 294912};
    for (const off_t block : backups) {
        uint8_t magic[2];
        const ssize_t n = read_at(fd, magic, sizeof magic, block * 4096 + 56);
        if (n < 0) return false;
        if (n == 2 && magic[0] == 0x53 && magic[1] == 0xEF) return true;
    }
    *blank = true;
    return true;
}

DataState data_setup(DataOps& ops, const Disks& disks, SvLog& log) {
    if (!disks.data[0]) {
        log.line("init: sem disco de dados: /data fica no disco do sistema");
        return DataState::None;
    }
    char m[256];
    bool blank = false;
    const char* why = nullptr;
    if (!ops.blank(disks.data, &blank)) {
        why = "nao consegui ler";
    } else if (blank) {
        snprintf(m, sizeof m, "init: disco de dados em branco: formatando %s", disks.data);
        log.line(m);
        if (!ops.format(disks.data)) why = "a formatacao falhou";
    }
    if (!why) {
        const int e = ops.mount_disk(disks.data);
        if (e == 0) {
            snprintf(m, sizeof m, "init: disco de dados montado (%s)", disks.data);
            log.line(m);
            return DataState::Mounted;
        }
        why = strerror(e);
    }
    snprintf(m, sizeof m, "init: DISCO DE DADOS COM ERRO (%s): %s; nada foi apagado", disks.data, why);
    log.line(m);
    if (!ops.mount_broken()) log.line("init: nao consegui montar o /data temporario");
    return DataState::Broken;
}

bool RealDataOps::blank(const char* dev, bool* out) {
    const int fd = open(dev, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    const bool ok = disk_blank(fd, out);
    close(fd);
    return ok;
}

bool RealDataOps::format(const char* dev) {
    const pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        execl(kMke2fs, "mke2fs", "-q", "-F", "-t", "ext4", "-b", "4096", "-L", "fsdata", dev, static_cast<char*>(nullptr));
        _exit(127);
    }
    int st = 0;
    while (waitpid(pid, &st, 0) != pid)
        if (errno != EINTR) return false;
    return WIFEXITED(st) && WEXITSTATUS(st) == 0;
}

int RealDataOps::mount_disk(const char* dev) { return mount(dev, "/data", "ext4", MS_NOSUID | MS_NODEV, nullptr) == 0 ? 0 : errno; }

bool RealDataOps::mount_broken() {
    if (mount("tmpfs", "/data", "tmpfs", MS_NOSUID | MS_NODEV, "mode=0755,size=16m") != 0) return false;
    const int fd = open(kDataErrorMark, O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
    if (fd < 0) return false;
    close(fd);
    return true;
}

int data_seed_system_apps(const char* root, bool do_chown, SvLog& log) {
    const char* r = strcmp(root, "/") == 0 ? "" : root;
    char sysroot[512], dir[640], data[640];
    if (snprintf(sysroot, sizeof sysroot, "%s/system", r) >= int(sizeof sysroot)) return 1;
    snprintf(dir, sizeof dir, "%s/data/system/packages", sysroot);
    snprintf(data, sizeof data, "%s/data", r);
    DIR* d = opendir(dir);
    if (!d) return 0;  // imagem sem apps do sistema
    mkdir(data, 0755);
    int failed = 0;
    while (struct dirent* de = readdir(d)) {
        const char* id = de->d_name;
        if (!reg_valid_id(id)) continue;
        AppRecord rec;
        if (reg_read_app(sysroot, id, &rec) != RegError::Ok || rec.state != AppState::Installed) continue;
        char p[800];
        if (snprintf(p, sizeof p, "%s/%.200s", data, id) >= int(sizeof p)) continue;
        bool ok = mkdir(p, 0700) == 0 || errno == EEXIST;
        // Pelo descritor e sem seguir link: /data e gravavel pelo installd.
        const int fd = ok ? open(p, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC) : -1;
        ok = fd >= 0 && fchmod(fd, 0700) == 0 && (!do_chown || fchown(fd, rec.uid, rec.uid) == 0);
        if (fd >= 0) close(fd);
        if (!ok) {
            char m[256];
            snprintf(m, sizeof m, "init: nao preparei a pasta de dados de %.128s", id);
            log.line(m);
            failed++;
        }
    }
    closedir(d);
    return failed;
}
