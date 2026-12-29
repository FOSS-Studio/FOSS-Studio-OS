// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A entrada (inputd -> DDS -> app): o roteador escolhe a janela do toque, junta MOVE, cancela quando a
// janela sai da frente, entrega teclas e nao afoga um app lento. DDS de verdade, relogio falso, sockets reais.
#include "ddsd.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <initializer_list>
#include <string>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t g_now = 1000000000ull;
static uint64_t fake_clock() { return g_now; }
static uint32_t g_uid = 10000;
static bool fake_uid(int, void*, uint32_t* u) { *u = g_uid; return true; }

static const FbFormat F_BGRA = {32, 16, 8, 8, 8, 0, 8};
constexpr uint32_t W = 64, H = 48;

struct Screen {
    std::vector<uint8_t> mem;
    FbInfo info;
    Screen(const FbFormat& f) {
        const uint32_t bytes = f.bpp / 8, stride = W * bytes + 16;
        mem.assign(size_t(stride) * H, 0xAA);
        info = FbInfo{W, H, stride, f, 60000, mem.data(), mem.size()};
    }
    const uint8_t* px(uint32_t x, uint32_t y) const { return mem.data() + size_t(y) * info.stride + x * (info.fmt.bpp / 8); }
};

static char g_dir[160];
static std::string path_of(const char* n) { return std::string(g_dir) + "/" + n; }

static Msg mk(uint32_t t, std::initializer_list<int64_t> v) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = t;
    size_t i = 0;
    for (int64_t x : v) m.v[i++] = x;
    return m;
}
static bool send_msg(int fd, const Msg& m) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    return msg_encode(m, Dir::ToServer, b, sizeof b, &n) && send(fd, b, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n);
}
static int recv_msg(int fd, Msg* m, int* fds, int* nfds) {
    uint8_t buf[512];
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(4 * sizeof(int))];
    struct iovec iov = {buf, sizeof buf};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = ctl;
    mh.msg_controllen = sizeof ctl;
    *nfds = 0;
    const ssize_t r = recvmsg(fd, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    if (r <= 0) return r == 0 ? -1 : 0;
    for (struct cmsghdr* cm = CMSG_FIRSTHDR(&mh); cm; cm = CMSG_NXTHDR(&mh, cm))
        if (cm->cmsg_level == SOL_SOCKET && cm->cmsg_type == SCM_RIGHTS) {
            const size_t cnt = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (size_t i = 0; i < cnt && *nfds < 3; i++) memcpy(&fds[(*nfds)++], CMSG_DATA(cm) + i * sizeof(int), sizeof(int));
        }
    return msg_decode(buf, size_t(r), uint32_t(*nfds), Dir::ToClient, m) == DecodeError::Ok ? 1 : -2;
}

// Anda o relogio e roda turnos ate o DDS ficar quieto.
static void run(Ddsd& d, int turns = 6) {
    for (int i = 0; i < turns; i++) {
        g_now += 20000000ull;  // 20 ms: mais que o periodo de 60 Hz
        d.step(0);
    }
}

static int connect_path(const std::string& p) {
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    snprintf(a.sun_path, sizeof a.sun_path, "%s", p.c_str());
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a) != 0) { close(fd); return -1; }
    return fd;
}

struct Client {
    int fd = -1;
    uint32_t win = 0, gen = 0, stride = 0;
    uint8_t* map[3] = {nullptr, nullptr, nullptr};
    size_t len = 0;
};

// HELLO, CREATE_WINDOW w x h; mapeia os 3 buffers.
static bool open_window(Ddsd& d, Client* c, int w, int h, bool hello = true) {
    if (hello && !send_msg(c->fd, mk(kMsgHello, {2, 0}))) return false;
    if (!send_msg(c->fd, mk(kMsgCreateWindow, {w, h, 0}))) return false;
    run(d, 2);
    Msg m;
    int fds[3], nf = 0;
    bool welcome = false, got = false;
    for (int i = 0; i < 4; i++) {
        const int r = recv_msg(c->fd, &m, fds, &nf);
        if (r != 1) break;
        if (m.type == kMsgWelcome) welcome = true;
        if (m.type == kMsgWindowBuffers && nf == 3) {
            got = true;
            c->win = uint32_t(m.v[kBufWin]);
            c->gen = uint32_t(m.v[kBufGen]);
            c->stride = uint32_t(m.v[kBufStride]);
            c->len = size_t(c->stride) * uint32_t(h);
            for (int k = 0; k < 3; k++) {
                c->map[k] = static_cast<uint8_t*>(mmap(nullptr, c->len, PROT_READ | PROT_WRITE, MAP_SHARED, fds[k], 0));
                close(fds[k]);
                if (c->map[k] == MAP_FAILED) got = false;
            }
        }
    }
    return (welcome || !hello) && got;
}
static void close_client(Client* c) {
    for (auto& p : c->map)
        if (p && p != MAP_FAILED) munmap(p, c->len);
    if (c->fd >= 0) close(c->fd);
    *c = Client();
}
static void fill(Client& c, int buf, int w, int h, uint32_t argb) {
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) memcpy(c.map[buf] + size_t(y) * c.stride + size_t(x) * 4, &argb, 4);
}

static DdsConfig cfg_for(Screen& s, const std::string& sock, const std::string& ctl) {
    DdsConfig c;
    static std::string a, b;
    a = sock;
    b = ctl;
    c.socket_path = a.c_str();
    c.ctl_path = b.c_str();
    c.fb = s.info;
    c.uid_fn = fake_uid;
    c.clock = fake_clock;
    c.log_fd = -1;
    return c;
}


static void send_in(int fd, const Msg& m) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(Chan::Input, m, Dir::ToServer, b, sizeof b, &n)) { printf("   encode IN falhou\n"); failures++; return; }
    if (send(fd, b, n, MSG_DONTWAIT | MSG_NOSIGNAL) != ssize_t(n)) { printf("   send IN falhou\n"); failures++; }
}
static int send_ctl(int fd, const Msg& m) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    return msg_encode(Chan::Ctl, m, Dir::ToServer, b, sizeof b, &n) && send(fd, b, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n);
}

// x pixel -> coordenada normalizada que cai nesse pixel
static int64_t norm(int px, int size) { return (int64_t(px) * 65536 + size - 1) / size; }
static void touch(int fd, int id, int phase, int x, int y) {
    send_in(fd, mk(kInTouch, {id, phase, norm(x, int(W)), norm(y, int(H)), int64_t(g_now)}));
}
static void key(int fd, int code, int state) { send_in(fd, mk(kInKey, {code, state, int64_t(g_now)})); }

struct Ev {
    uint32_t type, win, a, b;
    int32_t x, y;
    uint32_t mods;
};
// Tudo o que chegou ao cliente de entrada (TOUCH e KEY); o resto (FRAME, BUFFER_RELEASED) e ignorado.
static std::vector<Ev> drain(int fd) {
    std::vector<Ev> out;
    for (int i = 0; i < (1 << 20); i++) {
        Msg m;
        int fds[3], nf = 0;
        const int r = recv_msg(fd, &m, fds, &nf);
        if (r <= 0) break;
        for (int k = 0; k < nf; k++) close(fds[k]);
        if (m.type == kMsgTouch) out.push_back(Ev{m.type, uint32_t(m.v[kTouchWin]), uint32_t(m.v[kTouchId]), uint32_t(m.v[kTouchPhaseF]), int32_t(m.v[kTouchX]), int32_t(m.v[kTouchY]), 0});
        if (m.type == kMsgKey) out.push_back(Ev{m.type, uint32_t(m.v[kKeyWin]), uint32_t(m.v[kKeyCode]), uint32_t(m.v[kKeyStateF]), 0, 0, uint32_t(m.v[kKeyMods])});
    }
    return out;
}
static bool is_touch(const Ev& e, uint32_t win, uint32_t id, uint32_t phase, int32_t x, int32_t y) {
    return e.type == kMsgTouch && e.win == win && e.a == id && e.b == phase && e.x == x && e.y == y;
}
static bool is_key(const Ev& e, uint32_t win, uint32_t code, uint32_t state, uint32_t mods) {
    return e.type == kMsgKey && e.win == win && e.a == code && e.b == state && e.mods == mods;
}

// uid da conexao: fake_uid devolve g_uid no momento do accept
static int connect_as(Ddsd& d, uint32_t uid) {
    g_uid = uid;
    const int fd = connect_path(path_of("dds.sock"));
    run(d, 1);
    return fd;
}
static bool commit_full(Ddsd& d, Client& c, int w, int h, uint32_t argb) {
    fill(c, 0, w, h, argb);
    return send_msg(c.fd, mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 0, 0, 0, w, h, 0})) && (run(d, 3), true);
}
static int input_pair(Ddsd& d, uint32_t uid, bool* accepted) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) return -1;
    g_uid = uid;
    *accepted = d.server().add_input(sv[0]);
    if (!*accepted) { close(sv[1]); return -1; }
    return sv[1];
}

// So as mensagens do teclado na tela, mais TOUCH (o resto e ignorado).
static std::vector<Msg> drain_text(int fd) {
    std::vector<Msg> out;
    for (int i = 0; i < 4096; i++) {
        Msg m;
        int fds[3], nf = 0;
        if (recv_msg(fd, &m, fds, &nf) <= 0) break;
        for (int k = 0; k < nf; k++) close(fds[k]);
        if (m.type == kMsgText || m.type == kMsgKeyboard || m.type == kMsgTextShow || m.type == kMsgError) out.push_back(m);
    }
    return out;
}
static bool is_msg(const std::vector<Msg>& v, uint32_t type, int64_t a, int64_t b = 0) {
    return v.size() == 1 && v[0].type == type && v[0].v[0] == a && v[0].v[1] == b;
}

int main() {
    snprintf(g_dir, sizeof g_dir, "%s/ddsin-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(g_dir, 0700);
    {
        Screen s(F_BGRA);
        DdsConfig cfg = cfg_for(s, path_of("dds.sock"), path_of("dds-ctl.sock"));
        Ddsd d(cfg);
        check("sobe", d.start());
        run(d, 1);

        // ---- o canal de entrada: so o uid do inputd, uma conexao ----
        bool ok1 = true, ok2 = true, ok3 = true;
        const int bad = input_pair(d, 1002, &ok1);
        check("input-recusa-outro-uid", !ok1 && bad < 0 && !d.server().input_connected());
        const int in = input_pair(d, kDefaultInputdUid, &ok2);
        check("input-aceita-o-inputd", ok2 && in >= 0 && d.server().input_connected());
        const int in2 = input_pair(d, kDefaultInputdUid, &ok3);
        check("input-so-uma-conexao", !ok3 && in2 < 0 && d.server().input_connected());

        check("input-uid-de-app-recusado", !d.server().listen_input(path_of("x.sock").c_str(), 10000));

        // sem janela nenhuma o toque nao vai a lugar nenhum
        touch(in, 0, kTouchDown, 10, 10);
        run(d, 2);
        check("sem-janela-nao-captura", d.router().captured(0) == 0 && d.router().focus() == 0);
        touch(in, 0, kTouchUp, 10, 10);
        key(in, 30, kKeyDown);  // sem janela: a tecla se perde sem barulho
        run(d, 2);
        check("sem-janela-a-tecla-se-perde", d.server().input_connected());

        // ---- duas janelas: A cobre a tela, B (20x16) em (30,10) por cima ----
        Client a, b;
        a.fd = connect_as(d, 10000);
        check("a-abre", open_window(d, &a, int(W), int(H)) && commit_full(d, a, int(W), int(H), 0xFF102030u));
        b.fd = connect_as(d, 10001);
        check("b-abre", open_window(d, &b, 20, 16) && commit_full(d, b, 20, 16, 0xFFA0B0C0u));
        send_msg(b.fd, mk(kMsgMove, {int64_t(b.win), 30, 10}));
        run(d, 3);
        drain(a.fd);
        drain(b.fd);

        // ---- teste de acerto ----
        touch(in, 0, kTouchDown, 35, 15);
        run(d, 2);
        std::vector<Ev> eb = drain(b.fd), ea = drain(a.fd);
        check("down-na-janela-de-cima", eb.size() == 1 && is_touch(eb[0], b.win, 0, kTouchDown, 5, 5) && ea.empty());
        check("captura-e-foco-na-janela-de-cima", d.router().captured(0) == b.win && d.router().focus() == b.win);

        // o dedo sai de B: o toque segue preso a B, com coordenadas fora dela
        touch(in, 0, kTouchMove, 2, 40);
        run(d, 2);
        eb = drain(b.fd);
        ea = drain(a.fd);
        check("move-fora-da-janela-segue-preso", eb.size() == 1 && is_touch(eb[0], b.win, 0, kTouchMove, -28, 30) && ea.empty());

        // varios MOVE no mesmo turno viram um so (o ultimo)
        for (int i = 0; i < 5; i++) touch(in, 0, kTouchMove, 31 + i, 11 + i);
        run(d, 1);
        eb = drain(b.fd);
        check("move-juntados-num-so", eb.size() == 1 && is_touch(eb[0], b.win, 0, kTouchMove, 5, 5));

        // um MOVE antes de o periodo acabar espera
        g_now += 100000000ull;
        touch(in, 0, kTouchMove, 40, 12);
        d.step(0);  // sem andar o relogio alem de 100 ms: o primeiro envio sai
        eb = drain(b.fd);
        check("primeiro-move-sai-na-hora", eb.size() == 1 && is_touch(eb[0], b.win, 0, kTouchMove, 10, 2));
        touch(in, 0, kTouchMove, 45, 13);
        g_now += 5000000ull;  // 5 ms: menos que o periodo (16,6 ms)
        d.step(0);
        const int w1 = d.router().wait_ms(g_now);
        eb = drain(b.fd);
        check("move-dentro-do-periodo-espera", eb.empty() && d.router().pending() && w1 > 0 && w1 <= 17);
        {   // o prazo do MOVE guardado encurta a espera do epoll (relogio de verdade; o do DDS e falso)
            struct timespec t0, t1;
            clock_gettime(CLOCK_MONOTONIC, &t0);
            d.step(1000);
            clock_gettime(CLOCK_MONOTONIC, &t1);
            const long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
            check("move-guardado-acorda-o-laco-no-prazo", ms < 300);
        }
        g_now += 20000000ull;
        d.step(0);
        eb = drain(b.fd);
        check("move-guardado-sai-no-periodo-seguinte", eb.size() == 1 && is_touch(eb[0], b.win, 0, kTouchMove, 15, 3) && !d.router().pending());

        check("sem-move-guardado-nao-ha-prazo", d.router().wait_ms(g_now) == -1);

        // UP: o MOVE guardado sai antes, depois o UP
        g_now += 20000000ull;
        touch(in, 0, kTouchMove, 50, 14);
        touch(in, 0, kTouchUp, 51, 15);
        run(d, 1);
        eb = drain(b.fd);
        check("up-leva-o-move-guardado-na-frente", eb.size() == 2 && is_touch(eb[0], b.win, 0, kTouchMove, 20, 4) && is_touch(eb[1], b.win, 0, kTouchUp, 21, 5));
        check("up-solta-a-captura", d.router().captured(0) == 0);
        touch(in, 0, kTouchMove, 40, 12);
        touch(in, 0, kTouchUp, 40, 12);
        run(d, 2);
        check("move-e-up-sem-down-sao-ignorados", drain(b.fd).empty() && drain(a.fd).empty());

        // ---- A recebe o que nao e de B; dois dedos ao mesmo tempo ----
        touch(in, 0, kTouchDown, 5, 5);
        touch(in, 1, kTouchDown, 35, 15);
        run(d, 2);
        ea = drain(a.fd);
        eb = drain(b.fd);
        check("dois-dedos-em-janelas-diferentes", ea.size() == 1 && is_touch(ea[0], a.win, 0, kTouchDown, 5, 5) && eb.size() == 1 &&
                                                       is_touch(eb[0], b.win, 1, kTouchDown, 5, 5));
        touch(in, 0, kTouchUp, 5, 5);
        run(d, 2);
        ea = drain(a.fd);
        eb = drain(b.fd);
        check("soltar-um-dedo-nao-mexe-no-outro", ea.size() == 1 && ea[0].b == kTouchUp && eb.empty() && d.router().captured(1) == b.win);
        // DOWN do mesmo dedo sem UP: o anterior e cancelado
        touch(in, 1, kTouchDown, 5, 5);
        run(d, 2);
        ea = drain(a.fd);
        eb = drain(b.fd);
        check("down-sem-up-cancela-o-anterior", eb.size() == 1 && eb[0].b == kTouchCancel && eb[0].win == b.win && ea.size() == 1 && ea[0].b == kTouchDown);
        touch(in, 1, kTouchUp, 5, 5);
        run(d, 2);
        drain(a.fd);

        // cantos da tela
        touch(in, 2, kTouchDown, int(W) - 1, int(H) - 1);
        touch(in, 3, kTouchDown, 0, 0);
        run(d, 2);
        ea = drain(a.fd);
        check("cantos-da-tela", ea.size() == 2 && is_touch(ea[0], a.win, 2, kTouchDown, int(W) - 1, int(H) - 1) && is_touch(ea[1], a.win, 3, kTouchDown, 0, 0));
        touch(in, 2, kTouchUp, 1, 1);
        touch(in, 3, kTouchUp, 1, 1);
        run(d, 2);
        drain(a.fd);

        // janela invisivel (opacidade 0) nao recebe toque
        send_msg(b.fd, mk(kMsgSetOpacity, {int64_t(b.win), 0}));
        run(d, 3);
        touch(in, 0, kTouchDown, 35, 15);
        run(d, 2);
        ea = drain(a.fd);
        eb = drain(b.fd);
        check("opacidade-zero-nao-recebe-toque", eb.empty() && ea.size() == 1 && is_touch(ea[0], a.win, 0, kTouchDown, 35, 15));
        touch(in, 0, kTouchUp, 35, 15);
        send_msg(b.fd, mk(kMsgSetOpacity, {int64_t(b.win), 255}));
        run(d, 3);
        drain(a.fd);
        drain(b.fd);

        // ---- teclado ----
        touch(in, 0, kTouchDown, 35, 15);  // foco em B
        touch(in, 0, kTouchUp, 35, 15);
        run(d, 2);
        drain(b.fd);
        key(in, 30, kKeyDown);
        key(in, 30, kKeyUp);
        run(d, 2);
        eb = drain(b.fd);
        check("tecla-vai-para-a-janela-em-foco", eb.size() == 2 && is_key(eb[0], b.win, 30, kKeyDown, 0) && is_key(eb[1], b.win, 30, kKeyUp, 0) && drain(a.fd).empty());
        key(in, 42, kKeyDown);   // shift
        key(in, 29, kKeyDown);   // ctrl
        key(in, 30, kKeyDown);
        key(in, 29, kKeyUp);
        key(in, 30, kKeyRepeat);
        key(in, 42, kKeyUp);
        key(in, 30, kKeyUp);
        run(d, 2);
        eb = drain(b.fd);
        check("modificadores-acompanham-as-teclas", eb.size() == 7 && eb[2].mods == (kModShift | kModCtrl) && eb[4].mods == kModShift && eb[6].mods == 0 &&
                                                      eb[0].mods == kModShift && eb[1].mods == (kModShift | kModCtrl) && eb[5].mods == 0);
        check("roteador-sabe-os-modificadores", d.router().mods() == 0);
        key(in, 56, kKeyDown);  // alt fica apertado ate o inputd cair
        run(d, 1);
        drain(b.fd);
        check("alt-apertado", d.router().mods() == kModAlt);

        // ---- foco que some: a tecla vai para a janela de cima da faixa dos apps ----
        // B vai para o fundo pelo canal de controle (uid do appsd)
        const int ctl = connect_path(path_of("dds-ctl.sock"));
        g_uid = 1002;
        run(d, 1);
        check("ctl-conectou", ctl >= 0 && d.server().ctl_connected());
        // toque preso a B quando B vai para o fundo: vira CANCEL
        touch(in, 0, kTouchDown, 35, 15);
        run(d, 2);
        drain(b.fd);
        check("ctl-manda-b-para-o-fundo", send_ctl(ctl, mk(kCtlBackground, {int64_t(b.win)})));
        run(d, 4);
        drain(b.fd);
        touch(in, 0, kTouchMove, 36, 16);
        run(d, 2);
        eb = drain(b.fd);
        check("janela-no-fundo-no-meio-do-toque-recebe-cancel", eb.size() == 1 && eb[0].b == kTouchCancel && eb[0].win == b.win && d.router().captured(0) == 0);
        touch(in, 0, kTouchUp, 36, 16);
        run(d, 2);
        check("depois-do-cancel-o-up-e-ignorado", drain(b.fd).empty());
        // B no fundo nao se ve: o toque vai para A
        touch(in, 0, kTouchDown, 35, 15);
        run(d, 2);
        ea = drain(a.fd);
        check("janela-no-fundo-nao-recebe-toque", ea.size() == 1 && is_touch(ea[0], a.win, 0, kTouchDown, 35, 15) && d.router().focus() == a.win);
        touch(in, 0, kTouchUp, 35, 15);
        run(d, 2);
        drain(a.fd);
        // foco em A; A some: a tecla procura a janela de cima da faixa 300 (nenhuma se ve) e se perde
        send_msg(a.fd, mk(kMsgDestroyWindow, {int64_t(a.win)}));
        run(d, 3);
        key(in, 30, kKeyDown);
        run(d, 2);
        check("sem-janela-visivel-a-tecla-se-perde", drain(b.fd).empty() && d.server().input_connected());
        // B volta e passa a receber a tecla mesmo sem foco proprio (e a janela de cima da faixa dos apps)
        check("ctl-traz-b", send_ctl(ctl, mk(kCtlForeground, {int64_t(b.win)})));
        run(d, 4);
        drain(b.fd);
        key(in, 31, kKeyDown);
        run(d, 2);
        eb = drain(b.fd);
        check("sem-foco-a-tecla-vai-para-a-de-cima-da-faixa-dos-apps", eb.size() == 1 && is_key(eb[0], b.win, 31, kKeyDown, kModAlt));
        close(ctl);

        // ---- janela que some no meio do toque: nada a enviar, nada quebra ----
        touch(in, 4, kTouchDown, 35, 15);
        run(d, 2);
        drain(b.fd);
        check("toque-preso-a-b", d.router().captured(4) == b.win);
        send_msg(b.fd, mk(kMsgDestroyWindow, {int64_t(b.win)}));
        run(d, 3);
        touch(in, 4, kTouchMove, 36, 16);
        run(d, 2);
        check("janela-sumiu-no-meio-do-toque", drain(b.fd).empty() && d.router().captured(4) == 0 && d.server().input_connected());

        // ---- o inputd cai no meio de um toque ----
        Client c;
        c.fd = connect_as(d, 10002);
        check("c-abre", open_window(d, &c, 30, 20) && commit_full(d, c, 30, 20, 0xFF405060u));
        drain(c.fd);
        touch(in, 5, kTouchDown, 3, 3);
        key(in, 42, kKeyDown);
        run(d, 2);
        drain(c.fd);
        check("antes-de-cair-ha-captura-e-modificador", d.router().captured(5) == c.win && d.router().mods() == (kModShift | kModAlt));
        close(in);
        run(d, 2);
        ea = drain(c.fd);
        check("inputd-caiu-o-toque-vira-cancel", ea.size() == 1 && ea[0].b == kTouchCancel && ea[0].win == c.win && ea[0].a == 5);
        check("inputd-caiu-zera-modificadores-e-capturas", d.router().mods() == 0 && d.router().captured(5) == 0 && !d.server().input_connected());
        // um inputd novo pode voltar
        bool ok4 = false;
        const int in3 = input_pair(d, kDefaultInputdUid, &ok4);
        check("inputd-volta", ok4 && in3 >= 0);

        // ---- protocolo errado derruba so o canal de entrada ----
        {
            const uint8_t junk[12] = {1, 0, 0, 0, 12, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF};  // IN_TOUCH curto demais para a tabela
            send(in3, junk, sizeof junk, MSG_DONTWAIT | MSG_NOSIGNAL);
            run(d, 2);
            check("lixo-no-canal-de-entrada-derruba-o-canal", !d.server().input_connected() && d.server().client_count() >= 1);
            close(in3);
        }
        {
            bool ok5 = false;
            const int in4 = input_pair(d, kDefaultInputdUid, &ok5);
            Msg w = mk(kMsgHello, {2, 0});  // mensagem do canal dos apps no canal de entrada
            uint8_t bb[kMsgMaxSize];
            size_t n = 0;
            msg_encode(w, Dir::ToServer, bb, sizeof bb, &n);
            send(in4, bb, n, MSG_DONTWAIT | MSG_NOSIGNAL);
            run(d, 2);
            check("mensagem-de-app-no-canal-de-entrada-derruba-o-canal", ok5 && !d.server().input_connected());
            close(in4);
        }

        // ---- app lento: nao e derrubado por MOVE; DOWN e UP chegam ----
        {
            bool ok6 = false;
            const int in5 = input_pair(d, kDefaultInputdUid, &ok6);
            check("inputd-volta-de-novo", ok6);
            touch(in5, 1, kTouchDown, 4, 4);
            touch(in5, 1, kTouchCancel, 4, 4);  // o inputd pode cancelar por conta propria
            run(d, 2);
            std::vector<Ev> cv = drain(c.fd);
            check("cancel-do-inputd-chega-ao-app", cv.size() == 2 && cv[0].b == kTouchDown && cv[1].b == kTouchCancel && cv[1].a == 1 && d.router().captured(1) == 0);
            touch(in5, 0, kTouchDown, 5, 5);
            run(d, 2);
            drain(c.fd);
            const uint64_t drops0 = d.server().slow_drops();
            // o app c NAO le; manda ate a fila de saida dele encher (o tamanho do buffer do socket
            // muda de kernel para kernel), com teto para nao rodar para sempre
            int sent_moves = 0;
            for (; sent_moves < 200000; sent_moves++) {
                touch(in5, 0, kTouchMove, 2 + sent_moves % 20, 2 + sent_moves % 10);
                run(d, 1);
                bool full = false;
                for (int k = 0; k < int(kMaxConns); k++) full = full || d.server().queued(k) >= kInputDropAt;
                if (full && sent_moves >= 300) break;
            }
            check("app-lento-fila-de-saida-encheu", sent_moves < 200000);
            for (int i = 0; i < 100; i++) {  // com a fila cheia, estes MOVEs se perdem
                touch(in5, 0, kTouchMove, 3 + i % 20, 3);
                run(d, 1);
            }
            sent_moves += 100;
            check("app-lento-nao-e-derrubado-por-move", d.server().slow_drops() == drops0 && d.server().client_count() >= 1);
            touch(in5, 0, kTouchUp, 6, 6);
            run(d, 2);
            std::vector<Ev> ev;
            for (int i = 0; i < 6; i++) {  // o app volta a ler; o DDS esvazia a fila de saida a cada turno
                const std::vector<Ev> part = drain(c.fd);
                ev.insert(ev.end(), part.begin(), part.end());
                run(d, 1);
            }
            // o app volta a ler: tudo o que chegou esta em ordem e o UP e o ultimo
            check("app-lento-recebe-o-up-no-fim", !ev.empty() && ev.back().b == kTouchUp && ev.back().a == 0);
            check("app-lento-perdeu-moves-mas-nao-o-down-nem-o-up", ev.size() < size_t(sent_moves) + 2 && d.server().slow_drops() == drops0);
            // teclas: a repeticao se perde, tecla que desce e solta nao
            const int nrep = sent_moves + 100;
            for (int i = 0; i < nrep; i++) {
                key(in5, 30, kKeyRepeat);
                run(d, 1);
            }
            key(in5, 31, kKeyDown);
            key(in5, 31, kKeyUp);
            run(d, 2);
            std::vector<Ev> kv;
            for (int i = 0; i < 8; i++) {
                const std::vector<Ev> part = drain(c.fd);
                kv.insert(kv.end(), part.begin(), part.end());
                run(d, 1);
            }
            size_t reps = 0;
            for (const Ev& k : kv) reps += k.type == kMsgKey && k.a == 30;
            check("app-lento-perde-repeticao-mas-nao-tecla", reps < size_t(nrep) && kv.size() >= 2 && is_key(kv[kv.size() - 2], c.win, 31, kKeyDown, 0) && is_key(kv.back(), c.win, 31, kKeyUp, 0) &&
                                                               d.server().slow_drops() == drops0);
            close(in5);
        }
        close_client(&a);
        close_client(&b);
        close_client(&c);
        run(d, 2);
        {   // so ha janela de sistema (faixa 500): a tecla vai para ela; com um app na tela, vai para o app
            bool ok7 = false;
            const int in6 = input_pair(d, kDefaultInputdUid, &ok7);
            Client sy;
            sy.fd = connect_as(d, 1000);
            check("sistema-abre", ok7 && open_window(d, &sy, 30, 20) && commit_full(d, sy, 30, 20, 0xFF102030u));
            drain(sy.fd);
            key(in6, 30, kKeyDown);
            run(d, 2);
            std::vector<Ev> es = drain(sy.fd);
            check("so-janela-de-sistema-recebe-a-tecla", es.size() == 1 && is_key(es[0], sy.win, 30, kKeyDown, 0));
            Client ap;
            ap.fd = connect_as(d, 10003);
            check("app-abre-com-sistema-na-tela", open_window(d, &ap, 30, 20) && commit_full(d, ap, 30, 20, 0xFF302010u));
            drain(ap.fd);
            drain(sy.fd);
            key(in6, 31, kKeyDown);
            run(d, 2);
            std::vector<Ev> ea2 = drain(ap.fd);
            check("com-app-na-tela-a-tecla-vai-ao-app", ea2.size() == 1 && is_key(ea2[0], ap.win, 31, kKeyDown, 0) && drain(sy.fd).empty());
            close(in6);
            close_client(&sy);
            close_client(&ap);
        }
        {   // ---- teclado na tela (ADR-0003) ----
            run(d, 3);  // o DDS ve o inputd anterior cair
            bool ok8 = false;
            const int in7 = input_pair(d, kDefaultInputdUid, &ok8);
            int cs[2] = {-1, -1};
            const bool pair = socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, cs) == 0;
            g_uid = kDefaultAppsdUid;
            check("teclado-prepara", ok8 && pair && d.server().add_ctl(cs[0]));
            Client kb, ap;
            kb.fd = connect_as(d, kKeyboardUid);
            ap.fd = connect_as(d, 10004);
            check("teclado-app-abre", open_window(d, &ap, int(W), int(H)) && commit_full(d, ap, int(W), int(H), 0xFF202020u));
            send_msg(kb.fd, mk(kMsgHello, {2, 0}));  // o teclado real conecta antes de ter janela
            run(d, 3);
            drain_text(kb.fd);
            send_msg(ap.fd, mk(kMsgTextFocus, {int64_t(ap.win), 1}));
            run(d, 3);
            check("campo-em-foco-chama-o-teclado", is_msg(drain_text(kb.fd), kMsgTextShow, 1) && drain_text(ap.fd).empty());
            check("teclado-abre-janela", open_window(d, &kb, int(W), 16, false));
            send_msg(kb.fd, mk(kMsgMove, {int64_t(kb.win), 0, int64_t(H) - 16}));
            check("teclado-mostra", commit_full(d, kb, int(W), 16, 0xFF808080u));
            run(d, 3);
            check("app-sabe-a-altura-coberta", is_msg(drain_text(ap.fd), kMsgKeyboard, ap.win, 16));
            touch(in7, 0, kTouchDown, 5, 5);
            touch(in7, 0, kTouchUp, 5, 5);
            run(d, 3);
            touch(in7, 0, kTouchDown, 5, int(H) - 4);
            run(d, 3);
            check("tocar-no-teclado-nao-rouba-o-foco", d.router().captured(0) == kb.win && d.router().focus() == ap.win);
            touch(in7, 0, kTouchUp, 5, int(H) - 4);
            drain_text(kb.fd);
            send_msg(kb.fd, mk(kMsgTextInput, {0xE7}));
            run(d, 3);
            check("texto-chega-ao-app", is_msg(drain_text(ap.fd), kMsgText, ap.win, 0xE7));
            check("foreground-ctl", send_ctl(cs[1], mk(kCtlBackground, {int64_t(ap.win)})));
            run(d, 4);
            std::vector<Msg> mk2 = drain_text(kb.fd);
            check("app-no-fundo-dispensa-o-teclado", is_msg(mk2, kMsgTextShow, 0));
            drain_text(ap.fd);
            send_msg(kb.fd, mk(kMsgTextInput, {'x'}));
            run(d, 3);
            check("sem-campo-na-frente-o-texto-se-perde", drain_text(ap.fd).empty() && drain_text(kb.fd).empty());
            Client intruso;
            intruso.fd = connect_as(d, 10005);
            send_msg(intruso.fd, mk(kMsgHello, {2, 0}));
            run(d, 3);
            drain_text(intruso.fd);
            send_msg(intruso.fd, mk(kMsgTextInput, {'x'}));
            run(d, 3);
            const std::vector<Msg> er = drain_text(intruso.fd);
            check("app-nao-pode-digitar-nos-outros", er.size() == 1 && er[0].type == kMsgError && er[0].v[0] == kErrNotYours);
            // ---- Voltar (ADR-0004) ----
            Client bar, app2;
            bar.fd = connect_as(d, kSystemUiUid);
            check("barra-abre", open_window(d, &bar, int(W), 8));
            send_msg(bar.fd, mk(kMsgMove, {int64_t(bar.win), 0, int64_t(H) - 8}));
            check("barra-mostra", commit_full(d, bar, int(W), 8, 0xFFE5E7ECu));
            app2.fd = connect_as(d, 10006);
            check("app-para-voltar", open_window(d, &app2, int(W), int(H) - 8) && commit_full(d, app2, int(W), int(H) - 8, 0xFF101010u));
            drain(app2.fd);
            touch(in7, 0, kTouchDown, 5, 5);
            touch(in7, 0, kTouchUp, 5, 5);
            run(d, 3);
            drain(app2.fd);
            touch(in7, 0, kTouchDown, 5, int(H) - 4);
            run(d, 3);
            check("barra-nao-rouba-o-foco", d.router().captured(0) == bar.win && d.router().focus() == app2.win);
            touch(in7, 0, kTouchUp, 5, int(H) - 4);
            send_msg(bar.fd, mk(kMsgNavBack, {}));
            run(d, 3);
            const std::vector<Ev> bk = drain(app2.fd);
            check("voltar-chega-como-tecla", bk.size() == 2 && is_key(bk[0], app2.win, kKeyBack, kKeyDown, 0) && is_key(bk[1], app2.win, kKeyBack, kKeyUp, 0));
            drain_text(app2.fd);
            send_msg(app2.fd, mk(kMsgNavBack, {}));
            run(d, 3);
            const std::vector<Msg> no = drain_text(app2.fd);
            check("app-nao-manda-voltar", no.size() == 1 && no[0].type == kMsgError && no[0].v[0] == kErrNotYours);
            close_client(&bar);
            close_client(&app2);
            close(in7);
            close(cs[1]);
            close_client(&intruso);
            close_client(&ap);
            close_client(&kb);
            run(d, 2);
        }
    }
    rmdir(g_dir);
    if (failures) { printf("%d teste(s) falharam\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
