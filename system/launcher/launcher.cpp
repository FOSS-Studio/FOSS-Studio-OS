// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O launcher (tela inicial): um app comum, uid de app, que o appsd reconhece por data/system/home +
// [action.home] no manifesto. Pede a lista de apps ao appsd (LIST), desenha a grade numa janela
// de tela cheia no DDS e, ao tocar num app, manda OPEN. Arrastar rola. Veja docs/launcher.md.
//
// uso: app [socket-dds] [socket-appsd] [fonte.ttf]
// A fonte padrao fica em ../share/DejaVuSans.ttf em relacao ao executavel (a pasta do app).
#include "../dds/client.h"
#include "applink.h"
#include "gesture.h"
#include "grid.h"
#include "text.h"
#include "view.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }

int64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

constexpr int kRefreshMs = 5000;

}  // namespace

int main(int argc, char** argv) {
    const char* dds_sock = argc > 1 ? argv[1] : "/dev/socket/dds";
    const char* apps_sock = argc > 2 ? argv[2] : "/dev/socket/appsd";
    char font_path[512] = "";
    if (argc > 3) {
        snprintf(font_path, sizeof font_path, "%s", argv[3]);
    } else if (argc > 0) {
        const char* slash = strrchr(argv[0], '/');
        const int dir = slash ? int(slash - argv[0]) : 0;
        snprintf(font_path, sizeof font_path, "%.*s%s../share/DejaVuSans.ttf", dir, argv[0], slash ? "/" : "");
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);

    Font font;
    font.load(font_path);  // sem fonte: so os quadrados (nao e motivo para nao subir)

    DdsClient dds;
    for (int i = 0; i < 100 && !g_stop && !dds.connect_to(dds_sock, 1000); i++) usleep(100000);  // o DDS pode demorar
    if (!dds.connected()) return 1;
    const DdsScreen sc = dds.screen();
    const uint32_t win = dds.create_window(sc.w, sc.h, kWinOpaque, 3000);
    if (!win) return 2;

    AppsdLink link;
    static AppEntry apps[kMaxApps], shown[kMaxApps];
    size_t n_shown = 0;
    GridLayout grid = grid_layout(int32_t(sc.w), int32_t(sc.h), 0);
    int32_t scroll = 0, pressed = -1;
    TouchTracker touch;
    bool dirty = true;
    uint32_t gen_seen = dds.generation(win);  // buffers novos (FOREGROUND depois de recolhidos) pedem quadro novo
    bool no_buffer = false;  // sem buffer livre: espera o DDS devolver um, sem girar a 200 Hz
    int64_t next_refresh = 0;
    const uint32_t self_uid = uint32_t(getuid());

    while (!g_stop) {
        const int64_t t = now_ms();
        if (t >= next_refresh) {
            next_refresh = t + kRefreshMs;
            if (!link.connected()) link.connect_to(apps_sock);
            size_t n = 0;
            if (link.connected() && link.list(apps, kMaxApps, &n, 1000) == kLinkOk) {
                size_t m = 0;
                for (size_t i = 0; i < n; i++)
                    if (apps[i].uid != self_uid) apps[m++] = apps[i];  // o launcher nao se lista
                if (m != n_shown || memcmp(apps, shown, m * sizeof apps[0]) != 0) {
                    memcpy(shown, apps, m * sizeof apps[0]);
                    n_shown = m;
                    grid = grid_layout(int32_t(sc.w), int32_t(sc.h), uint32_t(m));
                    scroll = grid_clamp_scroll(grid, scroll);
                    pressed = -1;
                    dirty = true;
                }
            }
        }
        if (dirty) {
            DdsClient::Buffer b;
            no_buffer = !dds.acquire(win, &b);
            if (!no_buffer) {
                const Surface s = {b.px, b.stride, b.w, b.h};
                draw_home(s, font, shown, n_shown, grid, scroll, pressed);
                if (!dds.commit(win, b.index, 0, 0, b.w, b.h)) return 2;
                dirty = false;
            }
        }
        if (link.connected()) link.pump();
        uint32_t ouid, ocode;
        while (link.take_open_result(&ouid, &ocode)) {
            // v0: sem aviso na tela; o codigo (kOpenDenied etc.) vira mensagem quando houver systemui
        }
        if (dds.pump(dirty && !no_buffer ? 5 : 50) < 0) return 2;
        if (dds.generation(win) != gen_seen) {  // o quadro da geracao antiga nao conta: desenha de novo
            gen_seen = dds.generation(win);
            dirty = true;
        }
        DdsClient::InputEvent ev;
        while (dds.take_input(&ev)) {
            if (ev.key || ev.win != win) continue;
            const bool was_pressed = touch.pressed();
            const Gesture gs = touch.feed(ev.a, ev.b, ev.x, ev.y);
            const int32_t hit = (ev.b == kTouchDown && !was_pressed) ? grid_hit(grid, ev.x, ev.y, scroll) : (touch.pressed() ? pressed : -1);
            if (hit != pressed && !touch.dragging()) { pressed = hit; dirty = true; }
            if (gs.kind == Gesture::Scroll) {
                const int32_t ns = grid_clamp_scroll(grid, scroll + gs.dy);
                if (pressed != -1 || ns != scroll) dirty = true;
                scroll = ns;
                pressed = -1;
            } else if (gs.kind == Gesture::Tap) {
                const int32_t i = grid_hit(grid, gs.x, gs.y, scroll);
                if (i >= 0 && size_t(i) < n_shown && link.connected()) link.send_open(shown[i].uid);
                pressed = -1;
                dirty = true;
            } else if (!touch.pressed() && pressed != -1) {
                pressed = -1;
                dirty = true;
            }
        }
        if (dds.take_screen_changed()) { /* v0: a janela continua do tamanho de antes [?] */ }
    }
    dds.destroy_window(win);
    return 0;
}
