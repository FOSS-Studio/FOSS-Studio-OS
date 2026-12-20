// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O app de verdade (o executavel) contra um DDS de verdade (em processo, tela na memoria): ele aparece
// desenhado e fecha sozinho quando o dedo e solto na tela.
#include "../demoapp.h"
#include "../../dds/ddsd.h"
#include "../../launcher/tests/check.h"

#include <fcntl.h>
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
constexpr uint32_t kUid = 10077;

static bool fake_uid(int, void*, uint32_t* u) { *u = kUid; return true; }
static int64_t now_ms() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000; }

struct Rig {
    std::string dir, sock;
    std::vector<uint8_t> mem;
    Ddsd* d = nullptr;
    pid_t app = -1;
    bool up() {
        char tmp[200];
        snprintf(tmp, sizeof tmp, "%s/demoapp-e2e-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
        mkdir(tmp, 0700);
        dir = tmp;
        sock = dir + "/dds.sock";
        mem.assign(size_t(W) * 4 * H, 0);
        DdsConfig c;
        c.socket_path = sock.c_str();
        c.ctl_path = nullptr;
        c.fb = FbInfo{W, H, W * 4, FbFormat{32, 16, 8, 8, 8, 0, 8}, 60000, mem.data(), mem.size()};
        c.uid_fn = fake_uid;
        c.log_fd = -1;
        d = new Ddsd(c);
        if (!d->start()) return false;
        app = fork();
        if (app == 0) {
            const char* bin = getenv("DEMOAPP_BIN");
            execl(bin ? bin : "build/demoapp", "demoapp", sock.c_str(), (char*)nullptr);
            _exit(127);
        }
        return true;
    }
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
    bool exited(int* status) {
        int st = 0;
        if (waitpid(app, &st, WNOHANG) == app) { app = -1; *status = st; return true; }
        return false;
    }
    ~Rig() {
        if (app > 0) { kill(app, SIGKILL); waitpid(app, nullptr, 0); }
        delete d;
        unlink(sock.c_str());
        rmdir(dir.c_str());
    }
};

static void touch(Rig& r, uint32_t phase, int x, int y) {
    r.d->router().on_touch(0, phase, uint32_t(int64_t(x) * 65536 / int(W)), uint32_t(int64_t(y) * 65536 / int(H)), uint64_t(now_ms()) * 1000000ull);
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    {
        Rig r;
        check("sobe-o-dds-e-o-app", r.up());
        // o uid que o app desenha e o do processo (getuid), nao o do DDS: aqui o fundo so confere a cor de algum uid
        // e a presenca de branco; o caso exato do uid esta em test_draw
        check("o-app-aparece-desenhado", r.until([&] { return r.px(2, 2) != 0 && r.px(2, 2) != 0xFFFFFF; }, 5000));
        r.until([] { return false; }, 200);
        int whites = 0;
        for (uint32_t y = 0; y < H; y++)
            for (uint32_t x = 0; x < W; x++) whites += r.px(int(x), int(y)) == 0xFFFFFF;
        check("tem-digitos-brancos-na-tela", whites > 100);
        int st = 0;
        check("o-app-segue-rodando-sem-toque", !r.exited(&st));
        touch(r, kTouchDown, 100, 200);
        r.until([] { return false; }, 100);
        check("so-descer-o-dedo-nao-fecha", !r.exited(&st));
        touch(r, kTouchUp, 100, 200);
        check("soltar-o-dedo-fecha-o-app", r.until([&] { return r.exited(&st); }, 3000) && WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }
    {
        Rig r;
        check("sobe-de-novo", r.up());
        r.until([&] { return r.px(2, 2) != 0; }, 5000);
        kill(r.app, SIGTERM);
        int st = 0;
        check("sigterm-encerra-limpo", r.until([&] { return r.exited(&st); }, 3000) && WIFEXITED(st) && WEXITSTATUS(st) == 0);
    }
    return done();
}
