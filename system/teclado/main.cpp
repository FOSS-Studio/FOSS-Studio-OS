// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O teclado na tela como servico (uid 1008, etc/services). Dorme ate o DDS pedir (TEXT_SHOW), abre uma
// janela embaixo, digita com TEXT_INPUT e fecha a janela quando nao ha mais campo de texto na frente.
// uso: teclado [socket-dds] [fonte.ttf]
#include "../dds/client.h"
#include "keyboard.h"

#include <signal.h>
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
    font.load(argc > 2 ? argv[2] : "/system/fonts/DejaVuSans.ttf");  // sem fonte: teclas sem letra

    static DdsClient dds;
    for (int i = 0; i < 100 && !g_stop && !dds.connect_to(dds_sock, 1000); i++) usleep(100000);
    if (!dds.connected()) return 1;

    static Keyboard kb;
    uint32_t win = 0;
    bool want = false, dirty = false;
    while (!g_stop) {
        bool show = false;
        if (dds.take_text_show(&show)) want = show;
        if (want && !win) {
            const DdsScreen sc = dds.screen();
            const uint32_t h = keyboard_height_for(sc.w, sc.h);
            win = dds.create_window(sc.w, h, kWinOpaque, 3000);
            if (!win) return 2;
            dds.move(win, 0, int32_t(sc.h - h));
            kb.resize(sc.w, h);
            dirty = true;
        } else if (!want && win) {
            dds.destroy_window(win);  // sem campo: a janela e os buffers vao embora
            win = 0;
            dirty = false;
        }
        bool drew = false;
        if (dirty && win) {
            DdsClient::Buffer b;
            if (dds.acquire(win, &b)) {
                kb.draw(Surface{b.px, b.stride, b.w, b.h}, font);
                if (!dds.commit(win, b.index, 0, 0, b.w, b.h)) return 3;
                dirty = false;
                drew = true;
            }
        }
        // create_window pode ja ter lido um TEXT_SHOW novo: nao dormir antes de olhar de novo
        if (dds.pump(drew ? 0 : dirty ? 5 : 1000) < 0) return 3;
        DdsClient::InputEvent ev;
        while (dds.take_input(&ev)) {
            if (ev.key || ev.text || ev.win != win) continue;
            bool redraw = false;
            const uint32_t cp = kb.touch(ev.a, ev.b, ev.x, ev.y, &redraw);
            if (cp && !dds.type_text(cp)) return 3;
            dirty = dirty || redraw;
        }
    }
    return 0;
}
