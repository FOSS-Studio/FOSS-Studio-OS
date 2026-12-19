// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O launcher de verdade (o executavel) contra um DDS de verdade (em processo, tela na memoria) e um
// appsd de mentira que fala LIST/OPEN. Prova o laco inteiro: lista -> desenho na tela -> toque ->
// OPEN com o uid certo; arrastar rola e o toque seguinte cai no app que passou a estar ali.
#include "../applink.h"
#include "../grid.h"
#include "../view.h"
#include "../../dds/ddsd.h"
#include "check.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

constexpr uint32_t W = 480, H = 800;
static bool fake_uid(int, void*, uint32_t* u) { *u = 10001; return true; }
static int64_t now_ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000; }

// appsd de mentira: ate 2 conexoes em sequencia; N apps (10000 + i); OPEN anotado no pipe.
static void fake_appsd(const char* path, int n_apps, int pipe_w) {
    const int ls = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", path);
    unlink(path);
    if (bind(ls, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0 || listen(ls, 4) != 0) _exit(1);
    for (;;) {
        const int fd = accept(ls, nullptr, nullptr);
        if (fd < 0) _exit(0);
        for (;;) {
            uint8_t b[kBgMaxSize + 16];
            const ssize_t r = recv(fd, b, sizeof b, 0);
            BgMsg q;
            if (r <= 0 || bg_decode(b, size_t(r), 0, BgDir::ToServer, &q) != BgDecodeError::Ok) break;
            BgMsg a;
            memset(&a, 0, sizeof a);
            if (q.type == kBgList) {
                a.type = kBgListResult;
                const uint32_t next = q.uid < 10000 ? 10000 : q.uid + 1;
                if (next < 10000 + uint32_t(n_apps)) {
                    a.uid = next;
                    snprintf(a.name, sizeof a.name, "App %u", unsigned(next - 10000));
                }
            } else if (q.type == kBgOpen) {
                uint32_t u = q.uid;
                if (write(pipe_w, &u, 4) != 4) _exit(2);
                a.type = kBgOpenResult;
                a.uid = q.uid;
                a.code = kOpenOk;
            } else break;
            size_t n = 0;
            uint8_t o[kBgMaxSize];
            if (bg_encode(a, BgDir::ToClient, o, sizeof o, &n)) send(fd, o, n, MSG_NOSIGNAL);
        }
        close(fd);
    }
}

struct Rig {
    std::string dir, dds_sock, apps_sock;
    std::vector<uint8_t> mem;
    Ddsd* d = nullptr;
    pid_t appsd = -1, launcher = -1;
    int pipe_r = -1;
    uint64_t t0 = 0;

    bool up(int n_apps, const char* font) {
        char tmp[200];
        snprintf(tmp, sizeof tmp, "%s/launcher-e2e-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
        mkdir(tmp, 0700);
        dir = tmp;
        dds_sock = dir + "/dds.sock";
        apps_sock = dir + "/appsd.sock";
        const uint32_t stride = W * 4;
        mem.assign(size_t(stride) * H, 0);
        DdsConfig c;
        c.socket_path = dds_sock.c_str();
        c.ctl_path = nullptr;
        c.fb = FbInfo{W, H, stride, FbFormat{32, 16, 8, 8, 8, 0, 8}, 60000, mem.data(), mem.size()};
        c.uid_fn = fake_uid;
        c.log_fd = -1;
        d = new Ddsd(c);
        if (!d->start()) return false;
        int pp[2];
        if (pipe(pp) != 0) return false;
        pipe_r = pp[0];
        fcntl(pipe_r, F_SETFL, O_NONBLOCK);
        appsd = fork();
        if (appsd == 0) { close(pipe_r); fake_appsd(apps_sock.c_str(), n_apps, pp[1]); _exit(0); }
        close(pp[1]);
        launcher = fork();
        if (launcher == 0) {
            const char* bin = getenv("LAUNCHER_BIN");
            execl(bin ? bin : "build/launcher", "launcher", dds_sock.c_str(), apps_sock.c_str(), font, (char*)nullptr);
            _exit(127);
        }
        t0 = uint64_t(now_ms());
        return true;
    }
    // roda o DDS ate `pred` ou ate ms esgotar
    template <class F> bool until(F pred, int ms) {
        const int64_t end = now_ms() + ms;
        while (now_ms() < end) {
            d->step(10);
            if (pred()) return true;
        }
        return pred();
    }
    uint32_t px(int x, int y) const {
        uint32_t v;
        memcpy(&v, mem.data() + size_t(y) * W * 4 + size_t(x) * 4, 4);
        return v & 0xFFFFFF;
    }
    static int32_t norm(int p, int size) { return int32_t((int64_t(p) * 65536 + size - 1) / size); }
    void touch(uint32_t phase, int x, int y) { d->router().on_touch(0, phase, uint32_t(norm(x, int(W))), uint32_t(norm(y, int(H))), uint64_t(now_ms()) * 1000000ull); }
    void tap(int x, int y) {
        touch(kTouchDown, x, y);
        until([] { return false; }, 60);
        touch(kTouchUp, x, y);
    }
    // o que o appsd de mentira anotou como OPEN (0 = nada)
    uint32_t opened(int ms) {
        uint32_t u = 0;
        until([&] { return read(pipe_r, &u, 4) == 4; }, ms);
        return u;
    }
    ~Rig() {
        if (launcher > 0) { kill(launcher, SIGTERM); waitpid(launcher, nullptr, 0); }
        if (appsd > 0) { kill(appsd, SIGKILL); waitpid(appsd, nullptr, 0); }
        delete d;
        if (pipe_r >= 0) close(pipe_r);
        unlink(dds_sock.c_str());
        unlink(apps_sock.c_str());
        rmdir(dir.c_str());
    }
};

int main() {
    signal(SIGPIPE, SIG_IGN);
    const char* font = "../fonts/DejaVuSans.ttf";
    {
        Rig r;
        check("sobe-o-dds-e-os-processos", r.up(30, font));
        const GridLayout g = grid_layout(int32_t(W), int32_t(H), 30);
        int32_t cx, cy, cw, ch;
        grid_cell_rect(g, 0, 0, &cx, &cy, &cw, &ch);
        const int icon = (cw * 62 / 100 < ch * 55 / 100) ? cw * 62 / 100 : ch * 55 / 100;
        const int ix = cx + cw / 2, iy = cy + ch / 10 + 4;  // dentro do quadrado do icone da celula 0
        check("a-grade-aparece-na-tela", r.until([&] { return r.px(ix, iy) == icon_color(10000); }, 5000));
        (void)icon;
        if (const char* dump = getenv("DUMP_PPM")) {  // para olhar a tela: DUMP_PPM=/caminho.ppm
            r.until([] { return false; }, 300);
            if (FILE* f = fopen(dump, "wb")) {
                fprintf(f, "P6\n%u %u\n255\n", W, H);
                for (uint32_t y = 0; y < H; y++)
                    for (uint32_t x = 0; x < W; x++) {
                        const uint32_t v = r.px(int(x), int(y));
                        const uint8_t rgb[3] = {uint8_t(v >> 16), uint8_t(v >> 8), uint8_t(v)};
                        fwrite(rgb, 1, 3, f);
                    }
                fclose(f);
            }
        }
        {   // FOREGROUND depois de BACKGROUND traz buffers novos: o launcher tem de redesenhar sozinho
            const uint64_t t = uint64_t(now_ms()) * 1000000ull;
            check("background-aceito", r.d->core().on_background(1));
            r.until([] { return false; }, 400);
            check("foreground-aceito", r.d->core().on_foreground(1, t + 400000000ull));
            r.d->server().run_actions();
            check("geracao-nova-nasce-sem-quadro-exibido", r.d->core().shown_handle(1) == 0);
            check("a-grade-volta-sozinha-com-buffers-novos", r.until([&] { return r.d->core().shown_handle(1) != 0; }, 5000) && r.px(ix, iy) == icon_color(10000));
        }
        // toque na celula 1 abre o app 10001
        int32_t x1, y1, w1, h1;
        grid_cell_rect(g, 1, 0, &x1, &y1, &w1, &h1);
        r.tap(x1 + w1 / 2, y1 + h1 / 3);
        check("toque-na-celula-1-manda-OPEN-10001", r.opened(3000) == 10001);
        // toque na folga de cima: nada abre
        r.tap(100, 5);
        check("toque-na-folga-nao-abre-nada", r.opened(400) == 0);
        // arrasta 300 px para cima, no meio da tela, e toca no mesmo ponto
        r.touch(kTouchDown, 240, 600);
        r.until([] { return false; }, 50);
        r.touch(kTouchMove, 240, 300);
        r.until([] { return false; }, 100);
        r.touch(kTouchUp, 240, 300);
        check("arrastar-nao-abre-app", r.opened(400) == 0);
        r.until([] { return false; }, 300);
        const int32_t want = grid_hit(g, 40, 400, 300);
        r.tap(40, 400);
        const uint32_t got = r.opened(3000);
        check("depois-de-rolar-300-o-toque-cai-em-outro-app", want >= 0 && got == 10000 + uint32_t(want) && want != 0);
        // o quadrado do icone da celula 0 saiu do lugar: o pixel antigo nao e mais da cor dela
        check("a-tela-foi-redesenhada-com-a-rolagem", r.px(ix, iy) != icon_color(10000));
    }
    {
        Rig r;
        check("sobe-sem-apps", r.up(0, font));
        bool empty = r.until([&] {
            int lit = 0;
            for (int x = 0; x < int(W); x++) lit += (r.px(x, int(H) / 2 - 12) & 0xFF) > 0x60;
            return lit > 20;
        }, 5000);
        check("lista-vazia-mostra-o-aviso", empty);
    }
    {
        Rig r;
        check("sobe-com-fonte-ausente", r.up(3, "/nao/existe.ttf"));
        const GridLayout g = grid_layout(int32_t(W), int32_t(H), 3);
        int32_t cx, cy, cw, ch;
        grid_cell_rect(g, 0, 0, &cx, &cy, &cw, &ch);
        check("sem-fonte-ainda-desenha-os-quadrados", r.until([&] { return r.px(cx + cw / 2, cy + ch / 10 + 4) == icon_color(10000); }, 5000));
        r.tap(cx + cw / 2, cy + ch / 3);
        check("sem-fonte-ainda-abre", r.opened(3000) == 10000);
    }
    return done();
}
