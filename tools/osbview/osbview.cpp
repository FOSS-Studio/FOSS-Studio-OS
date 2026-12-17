// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// osbview: mostra a tela de um QEMU (-vnc unix:CAMINHO) numa janela X11 (Termux:X11) e manda o toque e as
// teclas de volta. O sistema dentro do QEMU e o mesmo do aparelho; aqui so se ve e se toca nele.
//   osbview CAMINHO_DO_SOCKET
#include "fit.h"
#include "rfb.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#include <set>
#include <string>

namespace {

constexpr size_t kMaxOut = size_t(1) << 20;

struct App {
    int sock = -1;
    rfb::Client rfb;
    std::string outq;
    Display* dpy = nullptr;
    Window win = 0;
    GC gc = nullptr;
    XImage* img = nullptr;
    Fit fit;
    uint8_t buttons = 0;
    std::set<uint32_t> keys_down;
    Atom wm_delete = 0;
    bool quit = false;
};

[[noreturn]] void die(const char* msg) {
    fprintf(stderr, "osbview: %s\n", msg);
    exit(1);
}

int connect_unix(const char* path) {
    sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof a.sun_path) die("caminho do socket comprido demais");
    strcpy(a.sun_path, path);
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) die("socket falhou");
    if (connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        fprintf(stderr, "osbview: nao conectei em %s: %s (o QEMU esta rodando com --vnc?)\n", path, strerror(errno));
        exit(1);
    }
    return fd;
}

// Manda o que o cliente RFB quer enviar; guarda o resto para quando o socket aceitar.
void flush_out(App& a) {
    if (a.rfb.has_out()) a.outq += a.rfb.take_out();
    while (!a.outq.empty()) {
        const ssize_t n = send(a.sock, a.outq.data(), a.outq.size(), MSG_NOSIGNAL);
        if (n > 0) {
            a.outq.erase(0, size_t(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else {
            die("o QEMU fechou a conexao");
        }
    }
    if (a.outq.size() > kMaxOut) die("o QEMU parou de ler os eventos");
}

void make_image(App& a, uint32_t w, uint32_t h) {
    if (a.img) {
        XDestroyImage(a.img);  // libera tambem o buffer de dados
        a.img = nullptr;
    }
    uint8_t* data = static_cast<uint8_t*>(calloc(size_t(w) * h, 4));
    if (!data) die("sem memoria para a janela");
    Visual* v = DefaultVisual(a.dpy, DefaultScreen(a.dpy));
    a.img = XCreateImage(a.dpy, v, uint32_t(DefaultDepth(a.dpy, DefaultScreen(a.dpy))), ZPixmap, 0, reinterpret_cast<char*>(data), w, h, 32, int(w * 4));
    if (!a.img) die("XCreateImage falhou");
}

void draw(App& a, DRect r) {
    if (!a.img || !a.rfb.running()) return;
    if (r.x0 < 0) r.x0 = 0;
    if (r.y0 < 0) r.y0 = 0;
    if (r.x1 > int32_t(a.fit.ww)) r.x1 = int32_t(a.fit.ww);
    if (r.y1 > int32_t(a.fit.wh)) r.y1 = int32_t(a.fit.wh);
    if (r.x0 >= r.x1 || r.y0 >= r.y1) return;
    fit_render(a.fit, a.rfb.pixels(), a.rfb.stride(), reinterpret_cast<uint8_t*>(a.img->data), a.fit.ww * 4, r);
    XPutImage(a.dpy, a.win, a.gc, a.img, r.x0, r.y0, r.x0, r.y0, uint32_t(r.x1 - r.x0), uint32_t(r.y1 - r.y0));
}

void relayout(App& a, uint32_t ww, uint32_t wh) {
    a.fit = fit_make(a.rfb.width(), a.rfb.height(), ww, wh);
    make_image(a, ww, wh);
    draw(a, DRect{0, 0, int32_t(ww), int32_t(wh)});
}

void on_update(App& a) {
    bool resized = false;
    const std::vector<rfb::Rect> dmg = a.rfb.take_damage(&resized);
    if (resized) {
        relayout(a, a.fit.ww, a.fit.wh);
    } else {
        for (const rfb::Rect& r : dmg) draw(a, fit_dest_rect(a.fit, r.x, r.y, r.w, r.h));
    }
    XFlush(a.dpy);
    a.rfb.request_update(true);
}

void send_pointer(App& a, int wx, int wy) {
    int32_t gx, gy;
    fit_to_guest(a.fit, wx, wy, &gx, &gy);
    a.rfb.pointer(a.buttons, gx, gy);
}

uint8_t button_bit(unsigned b) {
    switch (b) {
    case Button1: return 1;
    case Button2: return 2;
    case Button3: return 4;
    case Button4: return 8;
    case Button5: return 16;
    default: return 0;
    }
}

void release_all(App& a) {
    for (uint32_t k : a.keys_down) a.rfb.key(k, false);
    a.keys_down.clear();
    if (a.buttons) {
        a.buttons = 0;
        a.rfb.pointer(0, 0, 0);
    }
}

void handle_x(App& a, XEvent& ev) {
    switch (ev.type) {
    case Expose:
        draw(a, DRect{ev.xexpose.x, ev.xexpose.y, ev.xexpose.x + ev.xexpose.width, ev.xexpose.y + ev.xexpose.height});
        XFlush(a.dpy);
        break;
    case ConfigureNotify:
        if (uint32_t(ev.xconfigure.width) != a.fit.ww || uint32_t(ev.xconfigure.height) != a.fit.wh) {
            relayout(a, uint32_t(ev.xconfigure.width), uint32_t(ev.xconfigure.height));
            XFlush(a.dpy);
        }
        break;
    case MotionNotify:
        send_pointer(a, ev.xmotion.x, ev.xmotion.y);
        break;
    case ButtonPress:
        a.buttons = uint8_t(a.buttons | button_bit(ev.xbutton.button));
        send_pointer(a, ev.xbutton.x, ev.xbutton.y);
        break;
    case ButtonRelease:
        a.buttons = uint8_t(a.buttons & ~button_bit(ev.xbutton.button));
        send_pointer(a, ev.xbutton.x, ev.xbutton.y);
        break;
    case KeyPress:
    case KeyRelease: {
        if (ev.type == KeyRelease && XPending(a.dpy)) {
            // repeticao automatica do X: um KeyRelease seguido na hora de um KeyPress da mesma tecla.
            // O teclado do guest repete sozinho, entao as duas somem.
            XEvent nx;
            XPeekEvent(a.dpy, &nx);
            if (nx.type == KeyPress && nx.xkey.keycode == ev.xkey.keycode && nx.xkey.time == ev.xkey.time) {
                XNextEvent(a.dpy, &nx);
                break;
            }
        }
        const KeySym ks = XLookupKeysym(&ev.xkey, 0);
        if (ks == NoSymbol) break;
        const bool down = ev.type == KeyPress;
        if (down) a.keys_down.insert(uint32_t(ks));
        else a.keys_down.erase(uint32_t(ks));
        a.rfb.key(uint32_t(ks), down);
        break;
    }
    case FocusOut:
        release_all(a);
        break;
    case ClientMessage:
        if (Atom(ev.xclient.data.l[0]) == a.wm_delete) a.quit = true;
        break;
    default:
        break;
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2 || argv[1][0] == '-') {
        fprintf(stderr, "uso: osbview CAMINHO_DO_SOCKET_VNC\n");
        return 2;
    }
    App a;
    a.sock = connect_unix(argv[1]);
    fcntl(a.sock, F_SETFL, fcntl(a.sock, F_GETFL) | O_NONBLOCK);

    // aperto de mao ate a primeira tela (ate 10 s)
    uint8_t buf[65536];
    const time_t t0 = time(nullptr);
    while (!a.rfb.running()) {
        flush_out(a);
        pollfd p = {a.sock, POLLIN, 0};
        if (poll(&p, 1, 1000) > 0) {
            const ssize_t n = recv(a.sock, buf, sizeof buf, 0);
            if (n == 0) die("o QEMU fechou a conexao");
            if (n < 0 && errno != EAGAIN && errno != EINTR) die("erro lendo do QEMU");
            if (n > 0 && !a.rfb.feed(buf, size_t(n))) {
                fprintf(stderr, "osbview: %s\n", a.rfb.error());
                return 1;
            }
        }
        if (time(nullptr) - t0 > 10) die("o QEMU nao respondeu ao aperto de mao (10 s)");
    }
    flush_out(a);

    a.dpy = XOpenDisplay(nullptr);
    if (!a.dpy) die("nao abri o X (abra o Termux:X11 e rode com DISPLAY=:0)");
    const int scr = DefaultScreen(a.dpy);
    Visual* vis = DefaultVisual(a.dpy, scr);
    if (vis->c_class != TrueColor || vis->red_mask != 0xff0000 || vis->green_mask != 0xff00 || vis->blue_mask != 0xff)
        die("o X nao tem cor verdadeira de 24 bits (R=ff0000 G=ff00 B=ff)");
    uint32_t ww = a.rfb.width(), wh = a.rfb.height();
    const uint32_t sw = uint32_t(DisplayWidth(a.dpy, scr)), sh = uint32_t(DisplayHeight(a.dpy, scr));
    if (ww > sw || wh > sh) {
        const Fit f = fit_make(ww, wh, sw, sh);
        ww = f.dw;
        wh = f.dh;
    }
    a.win = XCreateSimpleWindow(a.dpy, RootWindow(a.dpy, scr), 0, 0, ww, wh, 0, 0, BlackPixel(a.dpy, scr));
    const std::string title = "FOSS Studio OS - " + a.rfb.name();
    XStoreName(a.dpy, a.win, title.c_str());
    a.wm_delete = XInternAtom(a.dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(a.dpy, a.win, &a.wm_delete, 1);
    XSelectInput(a.dpy, a.win, ExposureMask | StructureNotifyMask | PointerMotionMask | ButtonPressMask | ButtonReleaseMask | KeyPressMask | KeyReleaseMask | FocusChangeMask);
    a.gc = XCreateGC(a.dpy, a.win, 0, nullptr);
    XMapWindow(a.dpy, a.win);
    a.fit = fit_make(a.rfb.width(), a.rfb.height(), ww, wh);
    make_image(a, ww, wh);
    on_update(a);
    flush_out(a);

    const int xfd = ConnectionNumber(a.dpy);
    while (!a.quit) {
        while (XPending(a.dpy) && !a.quit) {
            XEvent ev;
            XNextEvent(a.dpy, &ev);
            handle_x(a, ev);
        }
        flush_out(a);
        pollfd p[2] = {{xfd, POLLIN, 0}, {a.sock, short(POLLIN | (a.outq.empty() ? 0 : POLLOUT)), 0}};
        if (poll(p, 2, -1) < 0 && errno != EINTR) die("poll falhou");
        if (p[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            for (;;) {
                const ssize_t n = recv(a.sock, buf, sizeof buf, 0);
                if (n > 0) {
                    if (!a.rfb.feed(buf, size_t(n))) {
                        fprintf(stderr, "osbview: %s\n", a.rfb.error());
                        return 1;
                    }
                    continue;
                }
                if (n == 0) die("o QEMU encerrou");
                if (errno == EINTR) continue;
                if (errno != EAGAIN && errno != EWOULDBLOCK) die("erro lendo do QEMU");
                break;
            }
            if (a.rfb.take_updates()) on_update(a);
        }
    }
    release_all(a);
    flush_out(a);
    return 0;
}
