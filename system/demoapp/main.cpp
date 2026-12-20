// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// uso: app [socket-dds]. Abre uma janela de tela cheia, desenha (demoapp.h) e sai ao tocar (soltar o dedo).
#include "../dds/client.h"
#include "demoapp.h"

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
        while (dds.take_input(&ev))
            if (!ev.key && ev.win == win && ev.b == kTouchUp) g_stop = 1;  // tocou: fecha
    }
    dds.destroy_window(win);
    return 0;
}
