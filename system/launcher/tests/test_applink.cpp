// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../applink.h"
#include "check.h"

#include <signal.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

enum Mode { kGood, kSilent, kCloseAfterFirst, kStuck, kGarbage, kOpenInside, kBadName, kBigName, kDeny, kEndless };

static bool rd(int fd, BgMsg* m) {
    uint8_t b[kBgMaxSize + 16];
    const ssize_t n = recv(fd, b, sizeof b, 0);
    return n > 0 && bg_decode(b, size_t(n), 0, BgDir::ToServer, m) == BgDecodeError::Ok;
}
static void wr(int fd, const BgMsg& m) {
    uint8_t b[kBgMaxSize];
    size_t n = 0;
    if (bg_encode(m, BgDir::ToClient, b, sizeof b, &n)) send(fd, b, n, MSG_NOSIGNAL);
}
static BgMsg entry(uint32_t uid, const char* name) {
    BgMsg r;
    memset(&r, 0, sizeof r);
    r.type = kBgListResult;
    r.uid = uid;
    snprintf(r.name, sizeof r.name, "%s", name);
    return r;
}

// O appsd de mentira: tres apps (10000, 10005, 10007), no jeito de cada Mode.
static void server(int fd, Mode mode) {
    const uint32_t ids[] = {10000, 10005, 10007};
    const char* names[] = {"Um", "Dois", "Tres"};
    for (int round = 0;; round++) {
        BgMsg q;
        if (!rd(fd, &q)) _exit(0);
        if (q.type == kBgOpen) {
            BgMsg r;
            memset(&r, 0, sizeof r);
            r.type = kBgOpenResult;
            r.uid = q.uid;
            r.code = mode == kDeny ? kOpenDenied : kOpenOk;
            wr(fd, r);
            continue;
        }
        if (mode == kSilent) { pause(); }
        if (mode == kCloseAfterFirst && round >= 1) _exit(0);
        if (mode == kGarbage) { send(fd, "xxxxxxxxxxxxxxxxxxxxxxxx", 24, MSG_NOSIGNAL); continue; }
        if (mode == kEndless) { wr(fd, entry(q.uid < 10000 ? 10000 : q.uid + 1, "E")); continue; }
        if (mode == kOpenInside && round == 0) {
            BgMsg o;
            memset(&o, 0, sizeof o);
            o.type = kBgOpenResult;
            o.uid = 10005;
            o.code = kOpenFailed;
            wr(fd, o);
        }
        uint32_t next = 0;
        const char* nm = "";
        for (int i = 0; i < 3; i++)
            if (ids[i] > q.uid) { next = ids[i]; nm = names[i]; break; }
        if (mode == kStuck) { next = 10000; nm = "Parado"; }  // devolve sempre o primeiro
        BgMsg r = next ? entry(next, nm) : entry(0, "");
        if (mode == kBigName && next) { memset(r.name, 'a', 128); r.name[128] = 0; }
        wr(fd, r);
    }
}

struct Peer {
    AppsdLink link;
    pid_t pid = -1;
    bool start(Mode m) {
        int sv[2];
        if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv) != 0) return false;
        pid = fork();
        if (pid == 0) {
            close(sv[0]);
            server(sv[1], m);
            _exit(0);
        }
        close(sv[1]);
        return link.adopt(sv[0]);
    }
    ~Peer() {
        link.close_link();
        if (pid > 0) { kill(pid, SIGKILL); waitpid(pid, nullptr, 0); }
    }
};

int main() {
    signal(SIGPIPE, SIG_IGN);
    {
        Peer p;
        p.start(kGood);
        AppEntry e[8];
        size_t n = 99;
        check("lista-ok", p.link.list(e, 8, &n, 1000) == kLinkOk && n == 3);
        check("lista-em-ordem-com-nomes", e[0].uid == 10000 && strcmp(e[0].name, "Um") == 0 && e[1].uid == 10005 && strcmp(e[1].name, "Dois") == 0 && e[2].uid == 10007 && strcmp(e[2].name, "Tres") == 0);
        check("lista-de-novo-na-mesma-conexao", p.link.connected() && p.link.list(e, 8, &n, 1000) == kLinkOk && n == 3);
        check("lista-limitada-pelo-cap", p.link.list(e, 2, &n, 1000) == kLinkOk && n == 2 && e[1].uid == 10005);
        check("cap-0-nao-pergunta-nada", p.link.list(e, 0, &n, 1000) == kLinkOk && n == 0);
    }
    {
        Peer p;
        p.start(kBigName);
        AppEntry e[8];
        size_t n = 0;
        check("nome-de-128-bytes-passa", p.link.list(e, 8, &n, 1000) == kLinkOk && n == 3 && strlen(e[0].name) == 128);
    }
    {
        Peer p;
        p.start(kSilent);
        AppEntry e[8];
        size_t n = 5;
        check("servidor-mudo-da-timeout-e-fecha", p.link.list(e, 8, &n, 100) == kLinkTimeout && n == 0 && !p.link.connected());
        check("lista-sem-conexao", p.link.list(e, 8, &n, 100) == kLinkClosed);
    }
    {
        Peer p;
        p.start(kCloseAfterFirst);
        AppEntry e[8];
        size_t n = 5;
        check("conexao-cai-no-meio", p.link.list(e, 8, &n, 1000) == kLinkClosed && n == 0 && !p.link.connected());
    }
    {
        Peer p;
        p.start(kStuck);
        AppEntry e[8];
        size_t n = 0;
        check("servidor-que-nao-avanca-vira-erro-de-protocolo", p.link.list(e, 8, &n, 1000) == kLinkProtocol && n == 0 && !p.link.connected());
    }
    {
        Peer p;
        p.start(kGarbage);
        AppEntry e[8];
        size_t n = 0;
        check("lixo-vira-erro-de-protocolo", p.link.list(e, 8, &n, 1000) == kLinkProtocol && !p.link.connected());
    }
    {
        Peer p;
        p.start(kEndless);
        AppEntry e[4];
        size_t n = 0;
        check("lista-sem-fim-para-no-cap", p.link.list(e, 4, &n, 1000) == kLinkOk && n == 4);
    }
    {
        Peer p;
        p.start(kOpenInside);
        AppEntry e[8];
        size_t n = 0;
        check("open-result-no-meio-da-lista-nao-atrapalha", p.link.list(e, 8, &n, 1000) == kLinkOk && n == 3);
        uint32_t u = 0, c = 0;
        check("e-fica-guardado", p.link.take_open_result(&u, &c) && u == 10005 && c == kOpenFailed);
        check("so-uma-vez", !p.link.take_open_result(&u, &c));
    }
    {
        Peer p;
        p.start(kGood);
        uint32_t u = 0, c = 77;
        check("sem-resultado-ainda", !p.link.take_open_result(&u, &c));
        check("send-open", p.link.send_open(10005));
        bool got = false;
        for (int i = 0; i < 200 && !got; i++) {
            usleep(5000);
            p.link.pump();
            got = p.link.take_open_result(&u, &c);
        }
        check("resultado-do-open-chega-pelo-pump", got && u == 10005 && c == kOpenOk);
        check("dois-opens-vale-o-mais-novo", p.link.send_open(10000) && p.link.send_open(10007));
        usleep(100000);
        p.link.pump();
        check("mais-novo", p.link.take_open_result(&u, &c) && u == 10007 && !p.link.take_open_result(&u, &c));
    }
    {
        Peer p;
        p.start(kDeny);
        uint32_t u = 0, c = 0;
        p.link.send_open(10000);
        for (int i = 0; i < 200 && !p.link.take_open_result(&u, &c); i++) { usleep(5000); p.link.pump(); }
        check("codigo-negado-chega", c == kOpenDenied);
    }
    {
        AppsdLink l;
        uint32_t u, c;
        check("sem-conexao-send-open-falha", !l.send_open(10000) && !l.take_open_result(&u, &c) && !l.pump());
        check("socket-que-nao-existe", !l.connect_to("/nao/existe/appsd.sock") && !l.connected());
        check("caminho-longo-demais", !l.connect_to("/aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") && !l.connect_to(nullptr));
        Peer p;
        p.start(kGood);
        kill(p.pid, SIGKILL);
        waitpid(p.pid, nullptr, 0);
        p.pid = -1;
        usleep(20000);
        check("pump-ve-a-conexao-cair", !p.link.pump() && !p.link.connected());
    }
    return done();
}
