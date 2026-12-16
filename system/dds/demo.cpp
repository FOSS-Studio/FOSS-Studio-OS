// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "demo.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace {
uint64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000 + uint64_t(ts.tv_nsec) / 1000000;
}
void say(int fd, const char* s) {
    if (fd >= 0 && write(fd, s, strlen(s)) < 0) return;
}
constexpr uint32_t kBoxAlpha = 200;
constexpr uint32_t kLegMs = 1600;  // cada ida ou volta da caixa
}  // namespace

uint32_t demo_bg_px(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    // degrade vertical azul-escuro -> azul-petroleo, com uma leve variacao na horizontal
    const uint32_t t = h > 1 ? y * 255 / (h - 1) : 0, s = w > 1 ? x * 40 / (w - 1) : 0;
    const uint32_t r = 10 + t / 10, g = 30 + t / 3 + s / 4, b = 90 + t / 2 + s / 2;
    return 0xFF000000u | (r << 16) | (g << 8) | b;
}

void demo_box_geometry(uint32_t sw, uint32_t sh, uint32_t* w, uint32_t* h, int32_t* x, int32_t* y) {
    *w = sw / 4 < 16 ? 16 : sw / 4;
    *h = sh / 6 < 16 ? 16 : sh / 6;
    *x = int32_t(sw / 8);
    *y = int32_t(sh / 8);
}

static void paint_bg(const DdsClient::Buffer& b) {
    for (uint32_t y = 0; y < b.h; y++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(b.px + size_t(y) * b.stride);
        for (uint32_t x = 0; x < b.w; x++) row[x] = demo_bg_px(x, y, b.w, b.h);
    }
}

// Listras laranja/amarelas na diagonal, que andam com phase; pre-multiplicado com alfa kBoxAlpha.
static void paint_box(const DdsClient::Buffer& b, uint32_t phase) {
    for (uint32_t y = 0; y < b.h; y++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(b.px + size_t(y) * b.stride);
        for (uint32_t x = 0; x < b.w; x++) {
            const bool edge = x < 3 || y < 3 || x + 3 >= b.w || y + 3 >= b.h;
            const bool stripe = ((x + y + phase) / 16) % 2 == 0;
            const uint32_t r = 255, g = edge ? 255 : stripe ? 140 : 210, bl = edge ? 255 : 20;
            row[x] = (kBoxAlpha << 24) | ((r * kBoxAlpha / 255) << 16) | ((g * kBoxAlpha / 255) << 8) | (bl * kBoxAlpha / 255);
        }
    }
}

int run_demo(const char* socket_path, int seconds, const volatile sig_atomic_t* stop, int log_fd) {
    DdsClient c;  // uma conexao so: um uid de app tem direito a uma
    if (!c.connect_to(socket_path, 2000)) {
        say(log_fd, "ddsdemo: nao conectei no dds\n");
        return 1;
    }
    const DdsScreen sc = c.screen();
    char line[120];
    snprintf(line, sizeof line, "ddsdemo: tela %ux%u, %u mHz, faixa %u\n", sc.w, sc.h, sc.refresh_mhz, sc.band);
    say(log_fd, line);

    uint32_t bw, bh;
    int32_t bx, by;
    demo_box_geometry(sc.w, sc.h, &bw, &bh, &bx, &by);
    const uint32_t bgw = c.create_window(sc.w, sc.h, kWinOpaque, 2000);
    const uint32_t boxw = bgw ? c.create_window(bw, bh, 0, 2000) : 0;
    if (!bgw || !boxw) {
        say(log_fd, "ddsdemo: nao criei as janelas\n");
        return 2;
    }
    DdsClient::Buffer b;
    if (!c.acquire(bgw, &b)) return 2;
    paint_bg(b);
    if (!c.commit(bgw, b.index, 0, 0, b.w, b.h)) return 2;
    c.move(boxw, bx, by);
    uint32_t taps = 0;
    bool quit = false;

    const int32_t far_x = int32_t(sc.w) - int32_t(bw) - bx;
    uint32_t phase = 0, leg = 0;
    const uint64_t start = now_ms();
    uint64_t next_leg = start;
    bool want_draw = true;
    int rc = 0;
    while (!(stop && *stop) && !quit) {
        const uint64_t t = now_ms();
        if (seconds > 0 && t - start >= uint64_t(seconds) * 1000) break;
        if (t >= next_leg) {  // ida e volta: posicao com ease, opacidade e escala por transacao
            const bool out = leg % 2 == 0;
            c.begin_txn();
            c.animate(boxw, 1, out ? far_x : bx, by + (out ? int32_t(sc.h) / 3 : 0), kLegMs, 1);
            c.animate(boxw, 2, out ? 110 : 255, 0, kLegMs, 1);
            c.animate(boxw, 3, out ? 1300 : 1000, 0, kLegMs, 1);
            c.end_txn();
            leg++;
            next_leg = t + kLegMs + 200;
        }
        if (want_draw && c.acquire(boxw, &b)) {
            paint_box(b, phase);
            phase += 4;
            if (!c.commit(boxw, b.index, 0, 0, b.w, b.h)) { rc = 2; break; }
            want_draw = false;
            c.request_frame(boxw);
        }
        if (c.pump(20) < 0) { rc = 2; break; }
        uint32_t seq;
        uint64_t target;
        if (c.take_frame(boxw, &seq, &target)) want_draw = true;  // o FRAME diz "desenhe agora"
        DdsClient::InputEvent ev;
        while (c.take_input(&ev)) {
            if (ev.key) {  // ESC sai; o resto so aparece no log
                snprintf(line, sizeof line, "ddsdemo: tecla %u %s mods %u\n", ev.a, ev.b == kKeyUp ? "solta" : ev.b == kKeyDown ? "desce" : "repete", ev.mods);
                say(log_fd, line);
                if (ev.a == 1 && ev.b == kKeyDown) quit = true;
                continue;
            }
            if (ev.b != kTouchMove) {
                snprintf(line, sizeof line, "ddsdemo: toque %s dedo %u na janela %s (%d,%d)\n", ev.b == kTouchDown ? "desce" : ev.b == kTouchUp ? "sobe" : "cancelado",
                         ev.a, ev.win == bgw ? "fundo" : "caixa", int(ev.x), int(ev.y));
                say(log_fd, line);
            }
            if (ev.win == bgw && (ev.b == kTouchDown || ev.b == kTouchMove)) {
                // o dedo no fundo leva a caixa; o piloto automatico espera um pouco
                c.animate(boxw, 1, ev.x - int32_t(bw) / 2, ev.y - int32_t(bh) / 2, 1, 0);
                next_leg = now_ms() + 4000;
            } else if (ev.win == boxw && ev.b == kTouchDown) {
                taps++;  // o teste de acerto deu a caixa (ela esta na frente do fundo)
                c.set_opacity(boxw, taps % 2 ? 255 : 140);
            }
        }
    }
    c.destroy_window(boxw);
    c.destroy_window(bgw);
    say(log_fd, rc ? "ddsdemo: terminou com erro\n" : "ddsdemo: fim\n");
    return rc;
}
