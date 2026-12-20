// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// devhost: o DDS de verdade e o launcher de verdade rodando como processos comuns do aparelho (ou do PC),
// sem QEMU e sem emular CPU. A tela do DDS fica na memoria e aparece numa janela X11 (Termux:X11); o
// mouse/toque vira toque no DDS. O appsd e de mentira (lista N apps e anota o OPEN): serve para ver e
// tocar na grade, e para medir quanto o sistema pesa sem a emulacao.
//
//   devhost [--size LxA] [--apps N] [--scale K] [--seconds S] [--ppm ARQ] [--headless] [--check]
//           [--launcher BIN] [--font TTF] [--tap-cell N]
//
// --seconds 0 (padrao) roda ate fechar a janela. --headless nao abre X (so mede e confere). --check sai
// com 1 se, no fim, a tela continuar toda preta (ou, com --tap-cell, se o toque nao virou OPEN).
// --tap-cell N manda, pelo X (XSendEvent), um toque no meio da celula N da grade, 1,5 s depois do primeiro quadro.
// No fim imprime os tempos (primeiro quadro, quadros).
#include "fakeappsd.h"
#include "grid.h"
#include "../dds/ddsd.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <string>
#include <vector>

namespace {

int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

bool fake_uid(int, void*, uint32_t* u) {
    *u = 10001;  // um uid so: o devhost nao tem como separar apps (o aparelho tambem so tem o uid dele)
    return true;
}

struct Opt {
    uint32_t w = 480, h = 800;
    int apps = 12;
    int scale = 1;
    int seconds = 0;
    const char* ppm = nullptr;
    bool headless = false, check = false;
    int tap_cell = -1;
    const char* launcher = "build/launcher";
    const char* font = "../fonts/DejaVuSans.ttf";
};

bool parse(int argc, char** argv, Opt* o) {
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto val = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--headless") o->headless = true;
        else if (a == "--check") o->check = true;
        else if (a == "--size") {
            const char* v = val();
            unsigned w = 0, h = 0;
            if (!v || sscanf(v, "%ux%u", &w, &h) != 2 || w < 64 || h < 64 || w > 4096 || h > 4096) return false;
            o->w = w;
            o->h = h;
        } else if (a == "--apps" || a == "--scale" || a == "--seconds" || a == "--tap-cell") {
            const char* v = val();
            if (!v) return false;
            const int n = atoi(v);
            if (n < 0 || n > 1000 || (a == "--scale" && (n < 1 || n > 8))) return false;
            (a == "--apps" ? o->apps : a == "--scale" ? o->scale : a == "--tap-cell" ? o->tap_cell : o->seconds) = n;
        } else if (a == "--ppm") o->ppm = val();
        else if (a == "--launcher") o->launcher = val();
        else if (a == "--font") o->font = val();
        else return false;
    }
    return o->launcher && o->font;
}

struct X {
    Display* dpy = nullptr;
    Window win = 0;
    GC gc = nullptr;
    XImage* img = nullptr;
    std::vector<uint8_t> buf;
    Atom wm_delete = 0;
    bool down = false;
};

bool x_open(X* x, const Opt& o) {
    x->dpy = XOpenDisplay(nullptr);
    if (!x->dpy) return false;
    const int scr = DefaultScreen(x->dpy);
    const int depth = DefaultDepth(x->dpy, scr);
    if (depth != 24 && depth != 32) return false;
    const uint32_t W = o.w * uint32_t(o.scale), H = o.h * uint32_t(o.scale);
    x->win = XCreateSimpleWindow(x->dpy, RootWindow(x->dpy, scr), 0, 0, W, H, 0, 0, BlackPixel(x->dpy, scr));
    XStoreName(x->dpy, x->win, "FOSS Studio OS (devhost)");
    x->wm_delete = XInternAtom(x->dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(x->dpy, x->win, &x->wm_delete, 1);
    XSelectInput(x->dpy, x->win, ExposureMask | ButtonPressMask | ButtonReleaseMask | Button1MotionMask);
    x->gc = XCreateGC(x->dpy, x->win, 0, nullptr);
    x->buf.assign(size_t(W) * H * 4, 0);
    x->img = XCreateImage(x->dpy, DefaultVisual(x->dpy, scr), uint32_t(depth), ZPixmap, 0, reinterpret_cast<char*>(x->buf.data()), W, H, 32, int(W * 4));
    if (!x->img) return false;
    XMapWindow(x->dpy, x->win);
    XFlush(x->dpy);
    return true;
}

// Copia a tela (xRGB little-endian, a mesma ordem do visual de 24 bits) para a imagem, com o fator de escala.
void x_show(X* x, const Opt& o, const uint8_t* fb, uint32_t stride) {
    const uint32_t W = o.w * uint32_t(o.scale);
    for (uint32_t y = 0; y < o.h * uint32_t(o.scale); y++) {
        const uint32_t* src = reinterpret_cast<const uint32_t*>(fb + size_t(y / uint32_t(o.scale)) * stride);
        uint32_t* dst = reinterpret_cast<uint32_t*>(x->buf.data() + size_t(y) * W * 4);
        for (uint32_t px = 0; px < W; px++) dst[px] = src[px / uint32_t(o.scale)] & 0xFFFFFFu;
    }
    XPutImage(x->dpy, x->win, x->gc, x->img, 0, 0, 0, 0, W, o.h * uint32_t(o.scale));
    XFlush(x->dpy);
}

int32_t norm(int p, int size) { return int32_t((int64_t(p) * 65536 + size - 1) / size); }

}  // namespace

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    Opt o;
    if (!parse(argc, argv, &o)) {
        fprintf(stderr, "uso: devhost [--size LxA] [--apps N] [--scale K] [--seconds S] [--ppm ARQ] [--headless] [--check] [--launcher BIN] [--font TTF]\n");
        return 2;
    }
    char dir[256];
    snprintf(dir, sizeof dir, "%s/devhost-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(dir, 0700);
    const std::string dds_sock = std::string(dir) + "/dds.sock", apps_sock = std::string(dir) + "/appsd.sock";

    const uint32_t stride = o.w * 4;
    std::vector<uint8_t> mem(size_t(stride) * o.h, 0);
    DdsConfig c;
    c.socket_path = dds_sock.c_str();
    c.ctl_path = nullptr;
    c.fb = FbInfo{o.w, o.h, stride, FbFormat{32, 16, 8, 8, 8, 0, 8}, 60000, mem.data(), mem.size()};
    c.uid_fn = fake_uid;
    c.log_fd = 2;
    Ddsd d(c);
    if (!d.start()) return 1;

    X x;
    if (!o.headless && !x_open(&x, o)) {
        fprintf(stderr, "devhost: nao abri o X (abra o Termux:X11 e rode com DISPLAY=:0, ou use --headless)\n");
        return 1;
    }

    int pp[2];
    if (pipe(pp) != 0) return 1;
    const pid_t appsd = fork();
    if (appsd == 0) {
        close(pp[0]);
        fake_appsd(apps_sock.c_str(), o.apps, pp[1]);
        _exit(0);
    }
    close(pp[1]);
    fcntl(pp[0], F_SETFL, O_NONBLOCK);
    const pid_t launcher = fork();
    if (launcher == 0) {
        execl(o.launcher, "launcher", dds_sock.c_str(), apps_sock.c_str(), o.font, static_cast<char*>(nullptr));
        fprintf(stderr, "devhost: nao executei %s\n", o.launcher);
        _exit(127);
    }

    const int64_t t0 = now_ms();
    int64_t first_ms = -1;
    uint64_t shown = 0, last_frames = 0;
    int64_t busy_ms = 0;  // tempo gasto dentro do step quando houve quadro novo
    bool quit = false;
    int opens = 0;
    int64_t tap_at = -1, tap_up_at = -1;
    int tap_x = 0, tap_y = 0;
    while (!quit) {
        const int64_t a = now_ms();
        d.step(16);
        const uint64_t fr = d.frames();
        if (fr != last_frames) {
            busy_ms += now_ms() - a;
            if (!x.dpy) {
                // sem X nada a mostrar; so conta
            } else {
                x_show(&x, o, mem.data(), stride);
            }
            if (first_ms < 0 && d.core().shown_handle(1) != 0) first_ms = now_ms() - t0;
            shown += fr - last_frames;
            last_frames = fr;
        }
        uint32_t u;
        while (read(pp[0], &u, 4) == 4) {
            opens++;
            fprintf(stderr, "devhost: OPEN %u\n", unsigned(u));
        }
        if (x.dpy) {
            while (XPending(x.dpy)) {
                XEvent e;
                XNextEvent(x.dpy, &e);
                const uint64_t ns = uint64_t(now_ms()) * 1000000ull;
                if (e.type == Expose) x_show(&x, o, mem.data(), stride);
                else if (e.type == ClientMessage && Atom(e.xclient.data.l[0]) == x.wm_delete) quit = true;
                else if (e.type == ButtonPress && e.xbutton.button == Button1) {
                    x.down = true;
                    d.router().on_touch(0, kTouchDown, uint32_t(norm(e.xbutton.x, int(o.w) * o.scale)), uint32_t(norm(e.xbutton.y, int(o.h) * o.scale)), ns);
                } else if (e.type == MotionNotify && x.down) {
                    d.router().on_touch(0, kTouchMove, uint32_t(norm(e.xmotion.x, int(o.w) * o.scale)), uint32_t(norm(e.xmotion.y, int(o.h) * o.scale)), ns);
                } else if (e.type == ButtonRelease && e.xbutton.button == Button1 && x.down) {
                    x.down = false;
                    d.router().on_touch(0, kTouchUp, uint32_t(norm(e.xbutton.x, int(o.w) * o.scale)), uint32_t(norm(e.xbutton.y, int(o.h) * o.scale)), ns);
                }
            }
        }
        if (x.dpy && o.tap_cell >= 0) {  // o toque de teste entra pelo X, como o de um dedo
            const int64_t now = now_ms();
            if (tap_at < 0 && first_ms >= 0) {
                const GridLayout g = grid_layout(int32_t(o.w), int32_t(o.h), int32_t(o.apps));
                int32_t cx, cy, cw, ch;
                grid_cell_rect(g, int32_t(o.tap_cell), 0, &cx, &cy, &cw, &ch);
                tap_x = (cx + cw / 2) * o.scale;
                tap_y = (cy + ch / 3) * o.scale;
                tap_at = now + 1500;
            }
            auto send = [&](int type, unsigned mask) {
                XEvent ev;
                memset(&ev, 0, sizeof ev);
                ev.xbutton.type = type;
                ev.xbutton.display = x.dpy;
                ev.xbutton.window = x.win;
                ev.xbutton.x = tap_x;
                ev.xbutton.y = tap_y;
                ev.xbutton.button = Button1;
                ev.xbutton.state = mask;
                XSendEvent(x.dpy, x.win, False, type == ButtonPress ? ButtonPressMask : ButtonReleaseMask, &ev);
                XFlush(x.dpy);
            };
            if (tap_at >= 0 && now >= tap_at && tap_up_at < 0) {
                send(ButtonPress, 0);
                tap_up_at = now + 60;
            } else if (tap_up_at >= 0 && now >= tap_up_at && tap_up_at != INT64_MAX) {
                send(ButtonRelease, Button1Mask);
                tap_up_at = INT64_MAX;
            }
        }
        if (o.seconds > 0 && now_ms() - t0 >= int64_t(o.seconds) * 1000) quit = true;
    }

    uint64_t nonblack = 0;
    for (size_t i = 0; i + 3 < mem.size(); i += 4)
        if (mem[i] | mem[i + 1] | mem[i + 2]) nonblack++;
    if (o.ppm) {
        if (FILE* f = fopen(o.ppm, "wb")) {
            fprintf(f, "P6\n%u %u\n255\n", o.w, o.h);
            for (size_t i = 0; i + 3 < mem.size(); i += 4) {
                const uint8_t rgb[3] = {mem[i + 2], mem[i + 1], mem[i]};
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
    }
    fprintf(stderr, "devhost: primeiro quadro do launcher: %lld ms; quadros do dds: %llu; tempo medio de um quadro: %.2f ms; pixels nao pretos: %llu de %u\n",
            static_cast<long long>(first_ms), static_cast<unsigned long long>(shown), shown ? double(busy_ms) / double(shown) : 0.0, static_cast<unsigned long long>(nonblack), o.w * o.h);

    if (launcher > 0) {
        kill(launcher, SIGTERM);
        waitpid(launcher, nullptr, 0);
    }
    if (appsd > 0) {
        kill(appsd, SIGKILL);
        waitpid(appsd, nullptr, 0);
    }
    unlink(dds_sock.c_str());
    unlink(apps_sock.c_str());
    rmdir(dir);
    if (x.dpy) {
        if (x.img) {
            x.img->data = nullptr;  // a memoria e do vector
            XDestroyImage(x.img);
        }
        if (x.gc) XFreeGC(x.dpy, x.gc);
        XCloseDisplay(x.dpy);
    }
    if (o.check && o.tap_cell >= 0 && opens == 0) {
        fprintf(stderr, "devhost: o toque na celula %d nao virou OPEN\n", o.tap_cell);
        return 1;
    }
    return o.check && nonblack == 0 ? 1 : 0;
}
