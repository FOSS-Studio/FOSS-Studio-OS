// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ponta a ponta: DDS de verdade, o executavel do teclado como processo, um app pela libdds e toques
// pelo canal do inputd. TECLADO_BIN = caminho do executavel.
#include "../../dds/client.h"
#include "../../dds/ddsd.h"
#include "../../launcher/tests/check.h"
#include "../keyboard.h"

#include <atomic>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <vector>
#include <unistd.h>

static std::atomic<uint32_t> g_uid{kKeyboardUid};
static bool fake_uid(int, void*, uint32_t* u) { *u = g_uid.load(); return true; }
constexpr uint32_t W = 480, H = 800;

static void touch(int fd, uint32_t phase, int x, int y) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kInTouch;
    m.v[kInTouchPhase] = phase;
    m.v[kInTouchX] = (int64_t(x) * 65536 + W - 1) / W;
    m.v[kInTouchY] = (int64_t(y) * 65536 + H - 1) / H;
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (msg_encode(Chan::Input, m, Dir::ToServer, b, sizeof b, &n)) check("toque-enviado", send(fd, b, n, MSG_NOSIGNAL) == ssize_t(n));
}

int main() {
    const char* bin = getenv("TECLADO_BIN");
    if (!bin) return 1;
    char dir[160];
    snprintf(dir, sizeof dir, "%s/tec-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(dir, 0700);
    static char sock[200];
    snprintf(sock, sizeof sock, "%s/dds.sock", dir);
    static std::vector<uint8_t> screen(size_t(W) * 4 * H);
    DdsConfig cfg;
    cfg.socket_path = sock;
    cfg.ctl_path = nullptr;
    cfg.fb = FbInfo{W, H, W * 4, {32, 16, 8, 8, 8, 0, 8}, 60000, screen.data(), screen.size()};
    cfg.uid_fn = fake_uid;
    cfg.log_fd = -1;
    cfg.nav_h = nav_height_for(H);  // como no aparelho: a barra ocupa a faixa de baixo
    const uint32_t usable = H - cfg.nav_h;
    static Ddsd d(cfg);
    check("dds-sobe", d.start());
    int in[2];
    check("par", socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, in) == 0);
    g_uid = kDefaultInputdUid;
    check("inputd", d.server().add_input(in[0]));
    g_uid = kKeyboardUid;

    std::atomic<bool> stop{false};
    std::thread server([&] { while (!stop) d.step(5); });
    const pid_t kid = fork();
    if (kid == 0) {
        execl(bin, "teclado", sock, "../fonts/DejaVuSans.ttf", static_cast<char*>(nullptr));
        _exit(127);
    }
    usleep(300000);
    g_uid = 10000;
    DdsClient app;
    check("app-conecta", app.connect_to(sock, 3000));
    const uint32_t win = app.create_window(W, usable, kWinOpaque, 3000);
    check("app-ve-a-tela-sem-a-barra", app.screen().h == usable);
    DdsClient::Buffer b;
    check("app-quadro", win && app.acquire(win, &b));
    memset(b.px, 0xFF, size_t(b.stride) * b.h);
    check("app-commit", app.commit(win, b.index, 0, 0, W, usable));
    check("campo-em-foco", app.text_focus(win, true));
    const uint32_t kh = keyboard_height_for(W, usable);
    for (int i = 0; i < 100 && app.keyboard_height(win) != kh; i++) app.pump(20);
    check("teclado-aparece-e-diz-a-altura", app.keyboard_height(win) == kh);

    Keyboard layout;
    layout.resize(W, kh);
    const Key q = layout.key(0);
    const int x = q.x + q.w / 2, y = int(usable - kh) + q.y + q.h / 2;
    touch(in[1], kTouchDown, x, y);
    touch(in[1], kTouchUp, x, y);
    uint32_t got = 0;
    DdsClient::InputEvent ev;
    for (int i = 0; i < 100 && !got; i++) {
        app.pump(20);
        while (app.take_input(&ev))
            if (ev.text) got = ev.a;
    }
    check("tecla-q-chega-como-texto", got == 'q');
    check("campo-sai", app.text_focus(win, false));
    for (int i = 0; i < 100 && app.keyboard_height(win) != 0; i++) app.pump(20);
    check("teclado-some", app.keyboard_height(win) == 0);

    kill(kid, SIGTERM);
    int st = 0;
    waitpid(kid, &st, 0);
    check("teclado-sai-limpo", WIFEXITED(st) && WEXITSTATUS(st) == 0);
    stop = true;
    server.join();
    app.close_conn();
    close(in[1]);
    d.shutdown();
    unlink(sock);
    rmdir(dir);
    return done();
}
