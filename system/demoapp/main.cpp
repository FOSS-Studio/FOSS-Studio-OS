// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// uso: app [socket-dds]. Abre uma janela de tela cheia, desenha (demoapp.h) e sai ao tocar (soltar o dedo).
// Com a fonte em ../share (os demos do rootfs) ha tambem um campo de texto (field.h) para o teclado.
#include "../dds/client.h"
#include "demoapp.h"
#include "field.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

namespace {
volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }
}  // namespace

int main(int argc, char** argv) {
    const char* dds_sock = argc > 1 ? argv[1] : "/dev/socket/dds";
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);

    static Font font;
    char font_path[512];
    const char* slash = argc > 0 ? strrchr(argv[0], '/') : nullptr;
    snprintf(font_path, sizeof font_path, "%.*s../share/DejaVuSans.ttf", slash ? int(slash - argv[0]) + 1 : 0, argc > 0 ? argv[0] : "");
    const bool has_field = font.load(font_path);
    Field field{};

    DdsClient dds;
    for (int i = 0; i < 100 && !g_stop && !dds.connect_to(dds_sock, 1000); i++) usleep(100000);
    if (!dds.connected()) return 1;
    const DdsScreen sc = dds.screen();
    const uint32_t win = dds.create_window(sc.w, sc.h, kWinOpaque, 3000);
    if (!win) return 2;

    const uint32_t uid = uint32_t(getuid());
    uint32_t gen_seen = dds.generation(win);
    bool dirty = true, no_buffer = false;
    while (!g_stop) {
        if (dirty) {
            DdsClient::Buffer b;
            no_buffer = !dds.acquire(win, &b);
            if (!no_buffer) {
                demo_draw(b.px, b.stride, b.w, b.h, uid);
                if (has_field) field_draw(Surface{b.px, b.stride, b.w, b.h}, font, field);
                if (!dds.commit(win, b.index, 0, 0, b.w, b.h)) return 3;
                dirty = false;
            }
        }
        if (dds.pump(dirty && !no_buffer ? 5 : 100) < 0) return 3;
        if (dds.generation(win) != gen_seen) {  // buffers novos: o quadro antigo nao conta
            gen_seen = dds.generation(win);
            dirty = true;
        }
        DdsClient::InputEvent ev;
        while (dds.take_input(&ev)) {
            if (ev.win != win) continue;
            if (ev.key) {
                if (ev.a != kKeyBack || ev.b != kKeyDown) continue;
                if (field.focused) {  // Voltar fecha o teclado primeiro
                    field.focused = false;
                    dds.text_focus(win, false);
                    dirty = true;
                } else {
                    g_stop = 1;
                }
                continue;
            }
            if (ev.text) {
                field_type(&field, ev.a);
                if (!field.focused) dds.text_focus(win, false);
                dirty = true;
            } else if (ev.b == kTouchUp) {
                const bool on_field = has_field && field_hit(sc.w, sc.h, ev.x, ev.y);
                if (!on_field && !field.focused) {
                    g_stop = 1;  // tocou fora, sem campo em uso: fecha
                } else {
                    field.focused = on_field;
                    dds.text_focus(win, on_field);
                    dirty = true;
                }
            }
        }
    }
    dds.destroy_window(win);
    return 0;
}
