// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// ddsclient.h contra um "DDS" de mentira: socket SEQPACKET de verdade numa pasta temporaria.
#include "ddsclient.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static int open_fds() {
    int n = 0;
    for (int fd = 0; fd < 256; fd++)
        if (fcntl(fd, F_GETFD) != -1) n++;
    return n;
}

struct Got {
    std::vector<Msg> v;
    DdsClient* closer = nullptr;  // se definido, fecha a conexao na primeira mensagem
};
static void on_msg(void* ctx, const Msg& m) {
    Got* g = static_cast<Got*>(ctx);
    g->v.push_back(m);
    if (g->closer) g->closer->close_fd();
}
static int listen_at(const std::string& path) {
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path.c_str(), path.size());
    unlink(path.c_str());
    if (bind(fd, (struct sockaddr*)&sa, sizeof sa) != 0 || listen(fd, 4) != 0) { close(fd); return -1; }
    return fd;
}
static Msg mk(uint32_t type, int64_t a = 0, int64_t b = 0) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.v[0] = a;
    m.v[1] = b;
    return m;
}
static void srv_send(int fd, const Msg& m) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (msg_encode(Chan::Ctl, m, Dir::ToClient, b, sizeof b, &n)) (void)send(fd, b, n, MSG_NOSIGNAL);
}
// recebe tudo o que ha na fila do "DDS" decodificado como appsd->DDS
static std::vector<Msg> srv_recv_all(int fd, bool* all_ok) {
    std::vector<Msg> v;
    *all_ok = true;
    for (;;) {
        uint8_t b[kMsgMaxSize + 8];
        const ssize_t n = recv(fd, b, sizeof b, MSG_DONTWAIT);
        if (n <= 0) break;
        Msg m;
        if (msg_decode(Chan::Ctl, b, size_t(n), 0, Dir::ToServer, &m) != DecodeError::Ok) *all_ok = false;
        v.push_back(m);
    }
    return v;
}
static PlanOut plan(std::initializer_list<PlanCmd> l) {
    PlanOut o;
    memset(&o, 0, sizeof o);
    for (const PlanCmd& c : l) o.cmd[o.n++] = c;
    return o;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    const char* t = getenv("TMPDIR");
    char dir[256];
    snprintf(dir, sizeof dir, "%s/appsd-dc-XXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(dir)) { check("pasta-temporaria", false); return 1; }
    const std::string path = std::string(dir) + "/sock";
    const int fds0 = open_fds();

    {
        DdsClient c;
        check("sem-dds-nao-conecta", !c.connect_to(path.c_str()) && !c.connected() && c.fd() == -1);
        check("sem-conexao-nao-envia", !c.send_plan(plan({{kPlanForeground, 1}})));
        check("plano-vazio-sem-conexao-e-ok", c.send_plan(plan({})));
        Got g;
        check("sem-conexao-nao-le", !c.read_all(on_msg, &g) || g.v.empty());
        check("caminho-nulo-e-longo-demais", !c.connect_to(nullptr) && !c.connect_to(std::string(200, 'a').c_str()));
    }
    const int ls = listen_at(path);
    check("escuta", ls >= 0);
    {
        DdsClient c;
        check("conecta", c.connect_to(path.c_str()) && c.connected());
        const int s = accept(ls, nullptr, nullptr);
        check("aceito", s >= 0);
        check("conectar-de-novo-e-ok", c.connect_to(path.c_str()) && c.connected());
        bool ok;

        check("plano-vazio-nao-envia-nada", c.send_plan(plan({})) && srv_recv_all(s, &ok).empty());

        check("um-comando-vai-solto", c.send_plan(plan({{kPlanForeground, 7}})));
        std::vector<Msg> v = srv_recv_all(s, &ok);
        check("um-comando-foreground", ok && v.size() == 1 && v[0].type == kCtlForeground && v[0].v[0] == 7);
        check("um-comando-background", c.send_plan(plan({{kPlanBackground, 9}})));
        v = srv_recv_all(s, &ok);
        check("um-comando-background-chegou", ok && v.size() == 1 && v[0].type == kCtlBackground && v[0].v[0] == 9);

        check("varios-vao-em-transacao", c.send_plan(plan({{kPlanBackground, 3}, {kPlanBackground, 4}, {kPlanForeground, 5}})));
        v = srv_recv_all(s, &ok);
        check("transacao-na-ordem", ok && v.size() == 5 && v[0].type == kCtlBegin && v[1].type == kCtlBackground && v[1].v[0] == 3 &&
                                        v[2].type == kCtlBackground && v[2].v[0] == 4 && v[3].type == kCtlForeground && v[3].v[0] == 5 &&
                                        v[4].type == kCtlEnd);
        PlanOut full;
        memset(&full, 0, sizeof full);
        for (uint32_t i = 0; i < kPlanTxnMax; i++) full.cmd[full.n++] = {kPlanForeground, 100 + i};
        check("plano-de-16-cabe", c.send_plan(full));
        v = srv_recv_all(s, &ok);
        check("plano-de-16-tem-18-mensagens", ok && v.size() == kPlanTxnMax + 2 && v.front().type == kCtlBegin && v.back().type == kCtlEnd);
        PlanOut big = full;
        big.n = kPlanTxnMax + 1;
        check("plano-de-17-recusado-sem-enviar", !c.send_plan(big) && c.connected() && srv_recv_all(s, &ok).empty());

        Got g;
        check("nada-a-ler", c.read_all(on_msg, &g) && g.v.empty() && c.connected());
        srv_send(s, mk(kCtlWindowNew, 11, 10000));
        srv_send(s, mk(kCtlWindowGone, 12));
        srv_send(s, mk(kCtlUnresponsive, 13));
        srv_send(s, mk(kCtlSnapshotReady, 14));
        check("le-quatro-em-ordem", c.read_all(on_msg, &g) && g.v.size() == 4 && g.v[0].type == kCtlWindowNew && g.v[0].v[0] == 11 &&
                                        g.v[0].v[1] == 10000 && g.v[1].type == kCtlWindowGone && g.v[2].type == kCtlUnresponsive &&
                                        g.v[3].type == kCtlSnapshotReady && g.v[3].v[0] == 14);
        const uint8_t junk[3] = {1, 2, 3};
        (void)send(s, junk, sizeof junk, MSG_NOSIGNAL);
        Got g2;
        check("lixo-derruba", !c.read_all(on_msg, &g2) && !c.connected() && g2.v.empty());
        close(s);
    }
    {  // direcao errada (comando appsd->DDS vindo do DDS)
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        (void)msg_encode(Chan::Ctl, mk(kCtlForeground, 1), Dir::ToServer, b, sizeof b, &n);
        (void)send(s, b, n, MSG_NOSIGNAL);
        Got g;
        check("direcao-errada-derruba", !c.read_all(on_msg, &g) && !c.connected() && g.v.empty());
        close(s);
    }
    {  // boa seguida de lixo
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        srv_send(s, mk(kCtlWindowNew, 1, 10001));
        const uint8_t junk[2] = {9, 9};
        (void)send(s, junk, sizeof junk, MSG_NOSIGNAL);
        Got g;
        check("boa-depois-lixo", !c.read_all(on_msg, &g) && g.v.size() == 1 && !c.connected());
        close(s);
    }
    {  // grande demais
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        uint8_t big[kMsgMaxSize + 40];
        memset(big, 0, sizeof big);
        (void)send(s, big, sizeof big, MSG_NOSIGNAL);
        Got g;
        check("grande-demais-derruba", !c.read_all(on_msg, &g) && !c.connected());
        close(s);
    }
    {  // uid fora da faixa no WINDOW_NEW
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        (void)msg_encode(Chan::Ctl, mk(kCtlWindowNew, 1, 10000), Dir::ToClient, b, sizeof b, &n);
        b[kMsgHeader + 4] = 0x21;  // uid = 0x4E21 = 20001
        b[kMsgHeader + 5] = 0x4E;
        (void)send(s, b, n, MSG_NOSIGNAL);
        Got g;
        check("campo-fora-da-faixa-derruba", !c.read_all(on_msg, &g) && !c.connected() && g.v.empty());
        close(s);
    }
    {  // descritor anexado
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        int p[2];
        (void)!pipe(p);
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        (void)msg_encode(Chan::Ctl, mk(kCtlWindowGone, 5), Dir::ToClient, b, sizeof b, &n);
        union { char buf[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } u;
        struct iovec iov = {b, n};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = u.buf;
        mh.msg_controllen = sizeof u.buf;
        struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type = SCM_RIGHTS;
        cm->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(cm), &p[0], sizeof(int));
        (void)sendmsg(s, &mh, MSG_NOSIGNAL);
        close(p[0]);
        Got g;
        check("fd-anexado-derruba", !c.read_all(on_msg, &g) && !c.connected() && g.v.empty());
        check("fd-anexado-foi-fechado", write(p[1], "x", 1) < 0 && errno == EPIPE);
        close(p[1]);
        close(s);
    }
    {  // o DDS fecha
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        close(s);
        Got g;
        check("eof-derruba", !c.read_all(on_msg, &g) && !c.connected());
        check("depois-de-cair-nao-envia", !c.send_plan(plan({{kPlanForeground, 1}})));
        check("reconecta", c.connect_to(path.c_str()) && c.connected());
        close(accept(ls, nullptr, nullptr));
    }
    {  // envio com o outro lado fechado
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        close(s);
        check("envio-sem-ninguem-falha-e-fecha", !c.send_plan(plan({{kPlanForeground, 1}})) && !c.connected());
    }
    {  // fila cheia: o canal cai
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        bool fell = false;
        for (int i = 0; i < 100000 && !fell; i++) fell = !c.send_plan(plan({{kPlanForeground, 1}}));
        check("fila-cheia-derruba", fell && !c.connected());
        close(s);
    }
    {  // transacao interrompida no meio: fila cheia durante BEGIN..END fecha o canal
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        bool fell = false;
        for (int i = 0; i < 100000 && !fell; i++) fell = !c.send_plan(plan({{kPlanBackground, 1}, {kPlanForeground, 2}}));
        check("fila-cheia-em-transacao-derruba", fell && !c.connected());
        close(s);
    }
    {  // mais de 64 mensagens: em fatias
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        for (int i = 0; i < 100; i++) srv_send(s, mk(kCtlWindowGone, 1 + i));
        Got g;
        check("primeira-fatia-64", c.read_all(on_msg, &g) && g.v.size() == 64 && c.connected());
        check("segunda-fatia-resto", c.read_all(on_msg, &g) && g.v.size() == 100 && g.v[99].v[0] == 100);
        close(s);
    }
    {  // quem recebe fecha a conexao no meio da leitura: a leitura para
        DdsClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        srv_send(s, mk(kCtlWindowGone, 1));
        srv_send(s, mk(kCtlWindowGone, 2));
        Got g;
        g.closer = &c;
        check("fechar-na-mensagem-para-a-leitura", !c.read_all(on_msg, &g) && g.v.size() == 1 && !c.connected());
        close(s);
    }
    close(ls);
    check("sem-vazamento-de-fd", open_fds() == fds0);
    unlink(path.c_str());
    rmdir(dir);
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
