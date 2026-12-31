// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "boot.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

KmsgLog::~KmsgLog() {
    if (fd_ >= 0) close(fd_);
}

void KmsgLog::open() {
    if (fd_ >= 0) return;
    int fd = ::open("/dev/kmsg", O_WRONLY | O_CLOEXEC);
    if (fd >= 0 && fd < 3) {  // nunca nos descritores 0 a 2: os servicos usam esses
        const int n = fcntl(fd, F_DUPFD_CLOEXEC, 3);
        close(fd);
        fd = n;
    }
    fd_ = fd;
}

void KmsgLog::line(const char* msg) {
    char b[512];
    const int n = snprintf(b, sizeof b, "<6>%s\n", msg);
    if (n <= 0) return;
    const size_t len = size_t(n) < sizeof b ? size_t(n) : sizeof b - 1;
    const ssize_t w = write(fd_ >= 0 ? fd_ : 2, b, len);
    (void)w;
}

namespace {

void report(SvLog& log, const char* what, int err) {
    char m[256];
    snprintf(m, sizeof m, "init: %s: %s", what, strerror(err));
    log.line(m);
}

void mount_or_log(SvLog& log, const char* src, const char* dst, const char* type, unsigned long flags, const char* data) {
    if (mount(src, dst, type, flags, data) != 0 && errno != EBUSY) {
        char w[160];
        snprintf(w, sizeof w, "montar %s em %s", type, dst);
        report(log, w, errno);
    }
}

}  // namespace

void boot_mount_virtual(SvLog& log) {
    mount_or_log(log, "proc", "/proc", "proc", 0, nullptr);
    mount_or_log(log, "sysfs", "/sys", "sysfs", 0, nullptr);
    mount_or_log(log, "devtmpfs", "/dev", "devtmpfs", 0, nullptr);
}

void boot_splash(SvLog& log, const SplashImage& img) {
    const int fb = open("/dev/fb0", O_RDWR | O_CLOEXEC);
    if (fb < 0) return;  // sem tela: nada a desenhar
    struct fb_var_screeninfo v;
    struct fb_fix_screeninfo f;
    if (ioctl(fb, FBIOGET_VSCREENINFO, &v) != 0 || ioctl(fb, FBIOGET_FSCREENINFO, &f) != 0) {
        report(log, "splash: ler a tela", errno);
        close(fb);
        return;
    }
    const size_t size = size_t(f.line_length) * v.yres;
    void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    if (p == MAP_FAILED) {
        report(log, "splash: mmap da tela", errno);
        close(fb);
        return;
    }
    const FbGeometry g = {int(v.xres), int(v.yres), int(f.line_length), int(v.bits_per_pixel / 8)};
    if (!splash_blit(static_cast<uint8_t*>(p), size, g, img)) log.line("init: splash: formato de tela nao suportado");
    munmap(p, size);
    close(fb);
}

void boot_switch_root(SvLog& log, const char* dev) {
    if (mount(dev, "/mnt", "ext4", 0, nullptr) != 0) {
        report(log, "montar o disco do sistema em /mnt", errno);
        return;  // sem rootfs: segue com o que tem (o console de emergencia no ramdisk)
    }
    const char* const moves[] = {"proc", "sys", "dev"};
    for (const char* m : moves) {
        char from[16], to[16];
        snprintf(from, sizeof from, "/%s", m);
        snprintf(to, sizeof to, "/mnt/%s", m);
        if (mount(from, to, nullptr, MS_MOVE, nullptr) != 0) report(log, to, errno);
    }
    if (chdir("/mnt") != 0 || mount("/mnt", "/", nullptr, MS_MOVE, nullptr) != 0 || chroot(".") != 0 || chdir("/") != 0)
        report(log, "trocar a raiz", errno);
}

void boot_runtime_dirs(SvLog& log) {
    // /dev/socket: sticky, todo servico cria o seu socket e ninguem apaga o dos outros.
    // Modo e dono ainda nao decididos de vez [?]: o Landlock pode vir a limitar os apps.
    if (mkdir("/dev/socket", 0755) != 0 && errno != EEXIST) report(log, "criar /dev/socket", errno);
    else if (chmod("/dev/socket", 01777) != 0) report(log, "modo de /dev/socket", errno);

    if (mkdir("/tmp", 01777) != 0 && errno != EEXIST) report(log, "criar /tmp", errno);
    mount_or_log(log, "tmpfs", "/tmp", "tmpfs", MS_NOSUID | MS_NODEV, "mode=1777");

    mount_or_log(log, "cgroup2", "/sys/fs/cgroup", "cgroup2", MS_NOSUID | MS_NODEV | MS_NOEXEC, nullptr);
}

bool RealRunner::exists(const char* exe) {
    struct stat st;
    return stat(exe, &st) == 0 && S_ISREG(st.st_mode) && access(exe, X_OK) == 0;
}

StartResult RealRunner::start(const ServiceSpec& spec) { return start_service(spec, env_); }
