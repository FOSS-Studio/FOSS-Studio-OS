// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "daemon.h"

#include "install.h"
#include "msg.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_stop = 0;
void on_signal(int) {}  // so acorda o ppoll
void on_term(int) { g_stop = 1; }

__attribute__((format(printf, 2, 3))) void logf(int fd, const char* fmt, ...) {
    char l[260];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(l, sizeof l - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > int(sizeof l) - 2) n = int(sizeof l) - 2;
    l[n++] = '\n';
    const ssize_t w = write(fd, l, size_t(n));
    (void)w;
}

bool peercred_uid(int fd, void*, uint32_t* uid) {
    struct ucred c;
    socklen_t len = sizeof c;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &c, &len) != 0 || len != sizeof c) return false;
    *uid = c.uid;
    return true;
}

bool send_result(int fd, const InstMsg& m) {
    uint8_t b[kInstMaxSize];
    size_t n = 0;
    if (!inst_encode(m, InstDir::ToClient, b, sizeof b, &n)) return false;
    return send(fd, b, n, MSG_NOSIGNAL) == ssize_t(n);
}

void reply_code(int fd, uint32_t code, const char* text) {
    InstMsg m;
    memset(&m, 0, sizeof m);
    m.type = kInstResult;
    m.code = code;
    snprintf(m.text, sizeof m.text, "%s", text);
    (void)send_result(fd, m);
}

// Recebe uma mensagem com ate 1 descritor anexado. *nfds = quantos vieram (os extras sao fechados e
// contados, para o decodificador recusar). Devolve bytes lidos ou -1.
ssize_t recv_with_fd(int sock, uint8_t* buf, size_t cap, int* fd, uint32_t* nfds) {
    *fd = -1;
    *nfds = 0;
    struct iovec iov = {buf, cap};
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(sizeof(int) * 8)];
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = ctl;
    mh.msg_controllen = sizeof ctl;
    const ssize_t r = recvmsg(sock, &mh, MSG_CMSG_CLOEXEC);
    if (r < 0) return -1;
    for (struct cmsghdr* c = CMSG_FIRSTHDR(&mh); c; c = CMSG_NXTHDR(&mh, c)) {
        if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
        const size_t n = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (size_t i = 0; i < n; i++) {
            int f;
            memcpy(&f, CMSG_DATA(c) + i * sizeof(int), sizeof f);
            if (*nfds == 0) *fd = f;
            else close(f);
            (*nfds)++;
        }
    }
    if (mh.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) {  // mensagem ou descritores cortados: invalida
        if (*fd >= 0) close(*fd);
        *fd = -1;
        *nfds = 99;
    }
    return r;
}

class Daemon {
public:
    explicit Daemon(const DaemonConfig& c) : cfg_(c), listen_(-1), active_(0), client_(-1), rp_(-1) {}
    ~Daemon() {
        if (listen_ >= 0) {
            close(listen_);
            unlink(cfg_.socket_path);
        }
    }

    bool start() {
        if (strlen(cfg_.socket_path) >= sizeof(sockaddr_un::sun_path)) return false;
        listen_ = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (listen_ < 0) return false;
        unlink(cfg_.socket_path);
        struct sockaddr_un a;
        memset(&a, 0, sizeof a);
        a.sun_family = AF_UNIX;
        memcpy(a.sun_path, cfg_.socket_path, strlen(cfg_.socket_path));
        if (bind(listen_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || chmod(cfg_.socket_path, 0666) != 0 || listen(listen_, 8) != 0) {
            close(listen_);
            listen_ = -1;
            return false;
        }
        // Sobras de uma queda no meio de uma instalacao (staging, versoes sem registro).
        if (!install_cleanup(cfg_.worker.root)) logf(cfg_.log_fd, "installd: limpeza inicial adiada (ocupado ou sem acesso)");
        return true;
    }

    void run() {
        sigset_t block, old;
        sigemptyset(&block);
        sigaddset(&block, SIGCHLD);
        sigaddset(&block, SIGTERM);
        sigaddset(&block, SIGINT);
        sigprocmask(SIG_BLOCK, &block, &old);
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sigemptyset(&sa.sa_mask);
        sa.sa_handler = on_signal;
        sigaction(SIGCHLD, &sa, nullptr);
        sa.sa_handler = on_term;
        sigaction(SIGTERM, &sa, nullptr);
        sigaction(SIGINT, &sa, nullptr);
        signal(SIGPIPE, SIG_IGN);
        g_stop = 0;
        while (!g_stop) {
            reap();
            struct pollfd p[2] = {{listen_, POLLIN, 0}, {rp_, POLLIN, 0}};
            // ppoll troca a mascara de forma atomica: sinal que chegar entre reap() e aqui acorda o laco
            const int r = ppoll(p, 2, nullptr, &old);
            if (r > 0 && rp_ >= 0 && (p[1].revents & (POLLIN | POLLHUP | POLLERR))) finish_active();
            else if (r > 0 && (p[0].revents & POLLIN)) accept_one();
        }
        reap();
        if (rp_ >= 0) close(rp_);
        if (client_ >= 0) close(client_);
        sigprocmask(SIG_SETMASK, &old, nullptr);
    }

    void reap() {
        int st;
        pid_t pid;
        while ((pid = waitpid(-1, &st, WNOHANG)) > 0) {
            if (pid == active_) active_ = 0;
            if (WIFSIGNALED(st)) logf(cfg_.log_fd, "installd: worker %d morreu pelo sinal %d", int(pid), WTERMSIG(st));
            else if (WEXITSTATUS(st) != 0) logf(cfg_.log_fd, "installd: worker %d saiu com %d", int(pid), WEXITSTATUS(st));
        }
    }

private:
    // O worker entrega o resultado por um pipe. Quem responde ao cliente e o laco, DEPOIS de recolher o
    // worker: assim, quando o cliente recebe a resposta, o proximo pedido dele ja encontra o installd livre.
    void finish_active() {
        InstMsg res;
        memset(&res, 0, sizeof res);
        const ssize_t n = read(rp_, &res, sizeof res);
        if (n != ssize_t(sizeof res) || res.type != kInstResult || res.code > kInstCodeMax) {
            memset(&res, 0, sizeof res);
            res.type = kInstResult;
            res.code = kInstInternal;
            snprintf(res.text, sizeof res.text, "o processo do pedido morreu sem responder");
        }
        close(rp_);
        rp_ = -1;
        int st = 0;
        if (active_ != 0) {
            while (waitpid(active_, &st, 0) < 0 && errno == EINTR) {}  // ja saiu ou esta saindo
            active_ = 0;
        }
        res.text[sizeof res.text - 1] = 0;
        (void)send_result(client_, res);
        close(client_);
        client_ = -1;
    }

    void accept_one() {
        const int c = accept4(listen_, nullptr, nullptr, SOCK_CLOEXEC);
        if (c < 0) return;
        if (!handle(c)) close(c);  // true = o pedido virou worker e o laco guarda c ate o resultado
    }

    bool handle(int c) {
        struct timeval tv = {cfg_.recv_timeout_ms / 1000, (cfg_.recv_timeout_ms % 1000) * 1000};
        setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        uint32_t uid = 0;
        const bool have = cfg_.uid_fn ? cfg_.uid_fn(c, cfg_.uid_ctx, &uid) : peercred_uid(c, nullptr, &uid);
        uint8_t buf[kInstMaxSize + 1];
        int fd;
        uint32_t nfds;
        const ssize_t n = recv_with_fd(c, buf, sizeof buf, &fd, &nfds);
        if (n < 0) {
            if (fd >= 0) close(fd);
            return false;  // cliente sumiu ou nao mandou nada a tempo
        }
        if (!have || uid > cfg_.max_system_uid) {
            if (fd >= 0) close(fd);
            reply_code(c, kInstDenied, "so uid de sistema pode instalar ou remover apps");
            logf(cfg_.log_fd, "installd: pedido negado (uid %u)", unsigned(uid));
            return false;
        }
        InstMsg m;
        if (inst_decode(buf, size_t(n), nfds, InstDir::ToServer, &m) != InstDecodeError::Ok) {
            if (fd >= 0) close(fd);
            reply_code(c, kInstBadRequest, "pedido malformado");
            return false;
        }
        if (client_ >= 0) {
            if (fd >= 0) close(fd);
            reply_code(c, kInstBusy, "ja ha uma instalacao ou remocao em andamento");
            return false;
        }
        int rp[2];
        if (pipe2(rp, O_CLOEXEC) != 0) {
            if (fd >= 0) close(fd);
            reply_code(c, kInstInternal, "nao consegui criar o canal do pedido");
            return false;
        }
        const pid_t pid = fork();
        if (pid < 0) {
            if (fd >= 0) close(fd);
            close(rp[0]);
            close(rp[1]);
            reply_code(c, kInstInternal, "nao consegui criar o processo do pedido");
            return false;
        }
        if (pid == 0) {
            if (listen_ >= 0) close(listen_);
            listen_ = -1;
            close(rp[0]);  // o destrutor do filho nao pode apagar o socket
            sigset_t none;
            sigemptyset(&none);
            sigprocmask(SIG_SETMASK, &none, nullptr);
            signal(SIGCHLD, SIG_DFL);
            signal(SIGTERM, SIG_DFL);
            signal(SIGINT, SIG_DFL);
            umask(022);
            if (cfg_.test_worker_sleep_ms > 0) usleep(useconds_t(cfg_.test_worker_sleep_ms) * 1000);
            InstMsg res;
            if (m.type == kInstInstall) {
                worker_install(cfg_.worker, fd, m.flags, &res);
                logf(cfg_.log_fd, "installd: instalar: %s (uid do app %u)", res.code == kInstOk ? res.text : "recusado", unsigned(res.uid));
                if (res.code != kInstOk) logf(cfg_.log_fd, "installd: motivo: %s", res.text);
            } else {
                worker_remove(cfg_.worker, m.id, m.flags, &res);
                logf(cfg_.log_fd, "installd: remover %s: %s", m.id, res.text);
            }
            const ssize_t w = write(rp[1], &res, sizeof res);
            _exit(w == ssize_t(sizeof res) ? 0 : 1);
        }
        active_ = pid;
        close(rp[1]);
        rp_ = rp[0];
        client_ = c;
        if (fd >= 0) close(fd);
        return true;
    }

    DaemonConfig cfg_;
    int listen_;
    pid_t active_;
    int client_;  // conexao do pedido em andamento
    int rp_;      // pipe por onde o worker devolve o resultado
};

bool parse_uint(const char* s, uint32_t* out) {
    if (!s || !*s) return false;
    uint64_t v = 0;
    for (const char* p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + uint64_t(*p - '0');
        if (v > 0xFFFFFFFFull) return false;
    }
    *out = uint32_t(v);
    return true;
}

}  // namespace

bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg) {
    if (argc != 3 && argc != 4) return false;
    for (int i = 1; i < argc; i++)
        if (!argv[i] || !argv[i][0]) return false;
    cfg->worker.root = argv[1];
    cfg->socket_path = argv[2];
    cfg->worker.decoder_uid = 0;
    cfg->worker.decoder_gid = 0;
    if (argc == 4) {
        uint32_t u = 0;
        if (!parse_uint(argv[3], &u) || u == 0) return false;
        cfg->worker.decoder_uid = cfg->worker.decoder_gid = u;
    }
    return true;
}

int daemon_run(const DaemonConfig& cfg) {
    if (!cfg.socket_path || !cfg.worker.root) return 1;
    Daemon d(cfg);
    if (!d.start()) {
        logf(cfg.log_fd, "installd: nao subiu (socket recusado)");
        return 1;
    }
    logf(cfg.log_fd, "installd: no ar");
    d.run();
    logf(cfg.log_fd, "installd: parou");
    return 0;
}
