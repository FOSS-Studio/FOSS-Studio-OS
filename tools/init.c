#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mount.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <linux/fb.h>
#include <string.h>
#include "splash.h"

void draw_splash(void) {
    int fb = open("/dev/fb0", O_RDWR);
    if (fb < 0) return;
    struct fb_var_screeninfo vinfo;
    struct fb_fix_screeninfo finfo;
    ioctl(fb, FBIOGET_VSCREENINFO, &vinfo);
    ioctl(fb, FBIOGET_FSCREENINFO, &finfo);
    int screen_w = vinfo.xres;
    int screen_h = vinfo.yres;
    int bpp = vinfo.bits_per_pixel / 8;
    long screensize = finfo.line_length * screen_h;
    unsigned char *fbp = mmap(0, screensize, PROT_READ | PROT_WRITE, MAP_SHARED, fb, 0);
    int offset_x = (screen_w - SPLASH_WIDTH) / 2;
    int offset_y = (screen_h - SPLASH_HEIGHT) / 2;
    if (offset_x < 0) offset_x = 0;
    if (offset_y < 0) offset_y = 0;
    int draw_w = SPLASH_WIDTH < screen_w ? SPLASH_WIDTH : screen_w;
    int draw_h = SPLASH_HEIGHT < screen_h ? SPLASH_HEIGHT : screen_h;
    for (int y = 0; y < draw_h; y++) {
        for (int x = 0; x < draw_w; x++) {
            int fb_offset = ((y + offset_y) * finfo.line_length) + ((x + offset_x) * bpp);
            int img_offset = (y * SPLASH_WIDTH + x) * 3;
            fbp[fb_offset + 0] = splash_data[img_offset + 0];
            fbp[fb_offset + 1] = splash_data[img_offset + 1];
            fbp[fb_offset + 2] = splash_data[img_offset + 2];
        }
    }
    munmap(fbp, screensize);
    close(fb);
}

int main() {
    mount("proc", "/proc", "proc", 0, NULL);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    mount("devtmpfs", "/dev", "devtmpfs", 0, NULL);
    draw_splash();
    mount("/dev/vda", "/mnt", "ext4", 0, NULL);
    mount("/proc", "/mnt/proc", NULL, MS_MOVE, NULL);
    mount("/sys", "/mnt/sys", NULL, MS_MOVE, NULL);
    mount("/dev", "/mnt/dev", NULL, MS_MOVE, NULL);
    chdir("/mnt");
    mount("/mnt", "/", NULL, MS_MOVE, NULL);
    chroot(".");

    pid_t dds_pid = fork();
    if (dds_pid == 0) {
        sleep(1);
        int devnull = open("/dev/null", O_WRONLY);
        dup2(devnull, 1);
        dup2(devnull, 2);
        close(devnull);
        char *dds_argv[] = { "/system/server/dds", NULL };
        char *dds_envp[] = { "PATH=/bin:/sbin", NULL };
        execve("/system/server/dds", dds_argv, dds_envp);
        _exit(1);
    }

    setsid();
    int fd = open("/dev/ttyAMA0", O_RDWR);
    ioctl(fd, TIOCSCTTY, 0);
    dup2(fd, 0); dup2(fd, 1); dup2(fd, 2);

    char *argv[] = { "/bin/sh", NULL };
    char *envp[] = {
        "PATH=/bin:/sbin:/usr/bin:/usr/sbin",
        "HOME=/root",
        "TERM=linux",
        NULL
    };
    while(1) {
        execve("/bin/sh", argv, envp);
        sleep(1);
    }
}
