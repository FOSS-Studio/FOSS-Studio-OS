// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "daemon.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <time.h>
#include <unistd.h>

namespace {

int64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

class Daemon : public CoreEnv, public AppHandler {
public:
    explicit Daemon(const DaemonConfig& cfg) : cfg_(cfg), core_(*this), server_(this), ep_(-1), watched_(-1), last_try_(0), dds_watched_(-1), dds_last_try_(0) {}
    ~Daemon() {
        if (ep_ >= 0) close(ep_);
    }

    bool start() {
        ep_ = epoll_create1(EPOLL_CLOEXEC);
        if (ep_ < 0) return false;
        if (cfg_.uid_fn) server_.set_uid_fn(cfg_.uid_fn, cfg_.uid_ctx);
        if (!server_.listen_on(cfg_.socket_path)) return false;
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN;
        ev.data.u64 = 1;
        if (epoll_ctl(ep_, EPOLL_CTL_ADD, server_.epoll_fd(), &ev) != 0) return false;
        try_spawnd();
        try_dds();
        return true;
    }

    void run(const volatile sig_atomic_t* stop) {
        // Dorme de verdade: os sinais de parada ficam bloqueados e so chegam dentro do
        // epoll_pwait, que os libera de forma atomica (sinal que chega fora da espera fica
        // pendente e a proxima espera volta na hora). Sem timer, exceto o de reconexao e o de reabrir o launcher.
        sigset_t blocked, orig, wait_mask;
        sigemptyset(&blocked);
        sigaddset(&blocked, SIGTERM);
        sigaddset(&blocked, SIGINT);
        sigprocmask(SIG_BLOCK, &blocked, &orig);  // orig: a mascara de quem nos iniciou
        // O que o init deixou bloqueado nao pode valer na espera (ver spawnd/daemon.cpp).
        wait_mask = orig;
        sigdelset(&wait_mask, SIGTERM);
        sigdelset(&wait_mask, SIGINT);
        while (!*stop) {
            int wait = cfg_.poll_ms;
            if (!spawn_.connected()) {
                int64_t due = last_try_ + cfg_.reconnect_ms - now_ms();
                if (due <= 0) {
                    try_spawnd();
                    due = last_try_ + cfg_.reconnect_ms - now_ms();  // tentou de novo: a proxima e daqui a reconnect_ms
                }
                if (!spawn_.connected() && (wait < 0 || due < wait)) wait = int(due > 0 ? due : 0);
            }
            if (cfg_.dds_path && !dds_.connected()) {
                int64_t due = dds_last_try_ + cfg_.reconnect_ms - now_ms();
                if (due <= 0) {
                    try_dds();
                    due = dds_last_try_ + cfg_.reconnect_ms - now_ms();
                }
                if (!dds_.connected() && (wait < 0 || due < wait)) wait = int(due > 0 ? due : 0);
            }
            if (core_.wants_tick() && (wait < 0 || wait > 1000)) wait = 1000;  // launcher a abrir de novo
            struct epoll_event evs[4];
            const int n = epoll_pwait(ep_, evs, 4, wait, &wait_mask);
            for (int i = 0; i < n; i++) {
                if (evs[i].data.u64 == 1) server_.poll(0);
                else if (evs[i].data.u64 == 2) read_spawnd();
                else read_dds();
            }
            check_spawnd();
            check_dds();
            core_.tick();
        }
        sigprocmask(SIG_SETMASK, &orig, nullptr);
        server_.shutdown();
        spawn_.close_fd();
        dds_.close_fd();
        log("appsd: parou");
    }

    // CoreEnv
    bool app_lookup(uint32_t uid, AppMeta* out) override { return registry_app_lookup(cfg_.root, uid, out); }
    bool is_home(uint32_t uid) override { return registry_is_home(cfg_.root, uid); }
    bool home_app(uint32_t* uid) override { return registry_home_uid(cfg_.root, uid); }
    int64_t now_ms() override { return ::now_ms(); }
    bool app_next(uint32_t after, uint32_t* uid, char* name, size_t cap) override { return registry_next_app(cfg_.root, after, uid, name, cap); }
    void send_client(ConnId c, const BgMsg& m) override { (void)server_.send(c, m); }
    void drop_client(ConnId c) override { server_.drop(c); }
    bool send_spawnd(const SpMsg& m) override {
        const bool ok = spawn_.send(m);
        if (!ok) check_spawnd();
        return ok;
    }
    void fg_commands(const PlanOut& p) override {
        for (uint32_t i = 0; i < p.n; i++) {
            char l[96];
            snprintf(l, sizeof l, "appsd: dds %s janela %u", p.cmd[i].op == kPlanForeground ? "FOREGROUND" : "BACKGROUND",
                     unsigned(p.cmd[i].win));
            log(l);
        }
        if (cfg_.dds_path && !dds_.send_plan(p)) log("appsd: dds-ctl fora do ar: comandos perdidos");
        // Se o envio fechou o canal, quem avisa o miolo e check_dds (no fim da rodada do laco):
        // este metodo roda por dentro do miolo e ele nao pode ser mexido aqui.
    }
    void log(const char* line) override {
        char b[200];
        const int n = snprintf(b, sizeof b, "%s\n", line);
        if (n > 0) {
            const ssize_t w = write(cfg_.log_fd, b, size_t(n < int(sizeof b) ? n : int(sizeof b) - 1));
            (void)w;
        }
    }

    // AppHandler
    void message(ConnId c, uint32_t peer_uid, const BgMsg& m) override { core_.client_message(c, peer_uid, m); }
    void gone(ConnId c) override { core_.client_gone(c); }

private:
    static void on_spawnd_msg(void* ctx, const SpMsg& m) { static_cast<Daemon*>(ctx)->core_.spawnd_message(m); }
    static void on_dds_msg(void* ctx, const Msg& m) { static_cast<Daemon*>(ctx)->dds_message(m); }

    void dds_message(const Msg& m) {
        switch (m.type) {
        case kCtlWindowNew: core_.window_new(uint32_t(m.v[0]), uint32_t(m.v[1])); break;
        case kCtlWindowGone: core_.window_gone(uint32_t(m.v[0])); break;
        case kCtlUnresponsive: {
            char l[96];
            snprintf(l, sizeof l, "appsd: dds janela %u nao responde", unsigned(m.v[0]));
            log(l);
            break;
        }
        default: break;  // SNAPSHOT_READY: ainda nao ha o que fazer com ele
        }
    }

    void try_dds() {
        if (!cfg_.dds_path) return;
        dds_last_try_ = now_ms();
        if (!dds_.connect_to(cfg_.dds_path)) return;
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN | EPOLLRDHUP;
        ev.data.u64 = 3;
        if (epoll_ctl(ep_, EPOLL_CTL_ADD, dds_.fd(), &ev) != 0) {
            dds_.close_fd();
            return;
        }
        dds_watched_ = dds_.fd();
        log("appsd: dds-ctl conectado");
    }
    void read_dds() {
        (void)dds_.read_all(on_dds_msg, this);
        check_dds();
    }
    // O canal com o DDS fechou (EOF, lixo ou envio que falhou): o plano esquece as janelas, o
    // DDS reenvia as que existem quando o canal voltar.
    void check_dds() {
        if (dds_watched_ >= 0 && !dds_.connected()) {
            dds_watched_ = -1;
            dds_last_try_ = now_ms();
            core_.dds_lost();
            log("appsd: dds-ctl desconectado");
        }
    }

    void try_spawnd() {
        last_try_ = now_ms();
        if (!spawn_.connect_to(cfg_.spawnd_path)) return;
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN | EPOLLRDHUP;
        ev.data.u64 = 2;
        if (epoll_ctl(ep_, EPOLL_CTL_ADD, spawn_.fd(), &ev) != 0) {
            spawn_.close_fd();
            return;
        }
        watched_ = spawn_.fd();
        core_.spawnd_connected();
    }
    void read_spawnd() {
        (void)spawn_.read_all(on_spawnd_msg, this);
        check_spawnd();
    }
    // A conexao com o spawnd fechou (EOF, lixo ou envio que falhou): avisa o miolo uma vez.
    void check_spawnd() {
        if (watched_ >= 0 && !spawn_.connected()) {
            watched_ = -1;  // o fd ja foi fechado, o kernel o tirou do epoll
            last_try_ = now_ms();
            core_.spawnd_lost();
        }
    }

    DaemonConfig cfg_;
    AppsCore core_;
    AppServer server_;
    SpawnClient spawn_;
    DdsClient dds_;
    int ep_;
    int watched_;
    int64_t last_try_;
    int dds_watched_;
    int64_t dds_last_try_;
};

}  // namespace

bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg) {
    if (argc != 4 && argc != 5) return false;
    for (int i = 1; i < argc; i++)
        if (!argv[i] || !argv[i][0]) return false;
    cfg->root = argv[1];
    cfg->socket_path = argv[2];
    cfg->spawnd_path = argv[3];
    cfg->dds_path = argc == 5 ? argv[4] : nullptr;
    return true;
}

int daemon_run(const DaemonConfig& cfg, const volatile sig_atomic_t* stop) {
    if (!cfg.root || !cfg.socket_path || !cfg.spawnd_path) return 1;
    Daemon d(cfg);
    if (!d.start()) {
        d.log("appsd: nao subiu (socket recusado)");
        return 1;
    }
    d.log("appsd: no ar");
    d.run(stop);
    return 0;
}
