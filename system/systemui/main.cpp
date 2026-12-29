// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// systemui minimo (uid 1007, etc/services): a barra de navegacao. Voltar pede ao DDS a tecla Voltar para
// o app da frente; Inicio pede ao appsd o launcher (OPEN de uid 0).
// uso: systemui [socket-dds] [socket-appsd] [fonte.ttf]
#include "../dds/client.h"
#include "../launcher/applink.h"
#include "bar.h"

#include <signal.h>
#include <string.h>
#include <unistd.h>

namespace {
volatile sig_atomic_t g_stop = 0;
void on_term(int) { g_stop = 1; }
}  // namespace

int main(int argc, char** argv) {
    const char* dds_sock = argc > 1 ? argv[1] : "/dev/socket/dds";
    const char* apps_sock = argc > 2 ? argv[2] : "/dev/socket/appsd";
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);

    static Font font;
    font.load(argc > 3 ? argv[3] : "/system/fonts/DejaVuSans.ttf");

    static DdsClient dds;
    for (int i = 0; i < 100 && !g_stop && !dds.connect_to(dds_sock, 1000); i++) usleep(100000);
    if (!dds.connected()) return 1;
    const DdsScreen sc = dds.screen();
    const uint32_t h = nav_height_for(sc.h);
    const uint32_t win = h ? dds.create_window(sc.w, h, kWinOpaque, 3000) : 0;
    if (!win) return 2;
    dds.move(win, 0, int32_t(sc.h - h));

    static Bar bar;
    bar.resize(sc.w, h);
    static AppsdLink apps;
    uint32_t gen = dds.generation(win);
    bool dirty = true;
    while (!g_stop) {
        bool drew = false;
        if (dirty) {
            DdsClient::Buffer b;
            if (dds.acquire(win, &b)) {
                bar.draw(Surface{b.px, b.stride, b.w, b.h}, font);
                if (!dds.commit(win, b.index, 0, 0, b.w, b.h)) return 3;
                dirty = false;
                drew = true;
            }
        }
        if (dds.pump(drew ? 0 : dirty ? 5 : 1000) < 0) return 3;
        if (dds.generation(win) != gen) {
            gen = dds.generation(win);
            dirty = true;
        }
        DdsClient::InputEvent ev;
        while (dds.take_input(&ev)) {
            if (ev.key || ev.text || ev.win != win) continue;
            bool redraw = false;
            const NavButton b = bar.touch(ev.a, ev.b, ev.x, ev.y, &redraw);
            dirty = dirty || redraw;
            if (b == NavButton::Back && !dds.nav_back()) return 3;
            if (b == NavButton::Home) {
                if (apps.connected()) apps.pump();  // le respostas antigas e nota se a conexao caiu
                if (!apps.connected()) apps.connect_to(apps_sock);
                if (apps.connected()) apps.send_open(0);
            }
        }
    }
    return 0;
}
