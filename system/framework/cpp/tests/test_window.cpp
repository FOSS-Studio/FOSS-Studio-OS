// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Window contra um DDS de verdade (em processo, tela na memoria): desenha, clica e volta.
#include "../Window.hpp"
#include "../../../dds/ddsd.h"
#include "../../../launcher/tests/check.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

constexpr uint32_t W = 240, H = 400;

static bool fake_uid(int, void*, uint32_t* u) { *u = 10077; return true; }
static int64_t now_ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000; }

// O app: um quadrado azul que fica verde ao ser tocado; Voltar encerra.
static int run_app(const char* sock) {
    rootos::Window w;
    rootos::View box;
    box.setPosition(20, 20);
    box.setSize(100, 100);
    box.setBackgroundColor(0xFF0000FFu);
    box.setOnClick([&] { box.setBackgroundColor(0xFF00FF00u); });
    w.setBackground(0x102030);
    if (!w.connectToCompositor(sock)) return 1;
    w.addView(&box);
    while (w.step(20)) {}
    return 0;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    const std::string dir = std::string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/framework-" + std::to_string(getpid());
    mkdir(dir.c_str(), 0700);
    const std::string sock = dir + "/dds.sock";
    std::vector<uint8_t> mem(size_t(W) * 4 * H, 0);
    DdsConfig c;
    c.socket_path = sock.c_str();
    c.ctl_path = nullptr;
    c.fb = FbInfo{W, H, W * 4, FbFormat{32, 16, 8, 8, 8, 0, 8}, 60000, mem.data(), mem.size()};
    c.uid_fn = fake_uid;
    c.log_fd = -1;
    Ddsd* d = new Ddsd(c);
    check("sobe-o-dds", d->start());
    const pid_t app = fork();
    if (app == 0) _exit(run_app(sock.c_str()));

    auto px = [&](int x, int y) {
        uint32_t v;
        memcpy(&v, mem.data() + (size_t(y) * W + size_t(x)) * 4, 4);
        return v & 0xFFFFFF;
    };
    auto until = [&](auto pred, int ms) {
        const int64_t end = now_ms() + ms;
        while (now_ms() < end) {
            d->step(10);
            if (pred()) return true;
        }
        return pred();
    };
    auto touch = [&](uint32_t phase, int x, int y) {
        d->router().on_touch(0, phase, uint32_t(int64_t(x) * 65536 / int(W)), uint32_t(int64_t(y) * 65536 / int(H)), uint64_t(now_ms()) * 1000000ull);
        until([] { return false; }, 80);
    };

    check("view-desenhada-na-cor-certa", until([&] { return px(70, 70) == 0x0000FF; }, 5000));
    check("fundo-na-cor-certa", px(200, 300) == 0x102030);
    touch(kTouchDown, 70, 70);
    touch(kTouchUp, 200, 300);
    check("soltar-fora-nao-clica", px(70, 70) == 0x0000FF);
    touch(kTouchDown, 70, 70);
    touch(kTouchUp, 70, 70);
    check("toque-clica-e-redesenha", until([&] { return px(70, 70) == 0x00FF00; }, 3000));

    int st = 0;
    bool gone = false;
    d->router().on_key(kKeyBack, kKeyDown, uint64_t(now_ms()) * 1000000ull);
    gone = until([&] { return waitpid(app, &st, WNOHANG) == app; }, 3000);
    check("voltar-encerra", gone && WIFEXITED(st) && WEXITSTATUS(st) == 0);
    if (!gone) {
        kill(app, SIGKILL);
        waitpid(app, nullptr, 0);
    }
    delete d;
    unlink(sock.c_str());
    rmdir(dir.c_str());
    return done();
}
