// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O DDS de ponta a ponta: um cliente de verdade, por socket, cria janela, desenha no memfd e faz
// COMMIT; o pixel tem de aparecer no "fb" (memoria comum) ja convertido para o formato da tela.
#include "ddsd.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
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
static const FbFormat F_565 = {16, 11, 5, 5, 6, 0, 5};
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
static bool open_window(Ddsd& d, Client* c, int w, int h) {
    if (!send_msg(c->fd, mk(kMsgHello, {2, 0}))) return false;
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
    return welcome && got;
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

static void scenario(const char* tag, const FbFormat& f, const uint8_t want0[4], size_t wantn) {
    char n[96];
    Screen s(f);
    DdsConfig cfg = cfg_for(s, path_of("dds.sock"), path_of("dds-ctl.sock"));
    Ddsd d(cfg);
    snprintf(n, sizeof n, "%s: sobe", tag);
    check(n, d.start());

    run(d, 1);
    bool black = true, pad = true;
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W * (f.bpp / 8); x++)
            if (!(f.bpp == 32 && x % 4 == 3) && s.mem[size_t(y) * s.info.stride + x] != 0) black = false;  // o alfa (opaco) nao conta
        for (uint32_t x = W * (f.bpp / 8); x < s.info.stride; x++)
            if (s.mem[size_t(y) * s.info.stride + x] != 0xAA) pad = false;
    }
    snprintf(n, sizeof n, "%s: primeiro quadro pinta a tela de preto", tag);
    check(n, black && d.frames() == 1);
    snprintf(n, sizeof n, "%s: o padding da linha nao e tocado", tag);
    check(n, pad);
    run(d, 3);
    snprintf(n, sizeof n, "%s: sem trabalho nao ha quadro novo", tag);
    check(n, d.frames() == 1);

    Client c;
    c.fd = connect_path(path_of("dds.sock"));
    snprintf(n, sizeof n, "%s: conecta pelo socket de verdade", tag);
    check(n, c.fd >= 0);
    run(d, 1);
    snprintf(n, sizeof n, "%s: cria janela e recebe os buffers", tag);
    check(n, open_window(d, &c, 8, 6) && c.win != 0);

    fill(c, 0, 8, 6, 0xFF204080u);  // A=FF R=20 G=40 B=80
    Msg cm = mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 0, 0, 0, 8, 6, 0});
    send_msg(c.fd, cm);
    const uint64_t before = d.frames();
    run(d, 3);
    snprintf(n, sizeof n, "%s: o commit vira um quadro", tag);
    check(n, d.frames() == before + 1);
    snprintf(n, sizeof n, "%s: pixel do app aparece convertido no fb", tag);
    check(n, memcmp(s.px(0, 0), want0, wantn) == 0 && memcmp(s.px(7, 5), want0, wantn) == 0);
    bool outside = true;
    for (uint32_t x = 8; x < W; x++)
        for (size_t k = 0; k < wantn; k++)
            if (s.px(x, 0)[k] != 0) outside = false;
    for (uint32_t y = 6; y < H; y++)
        for (size_t k = 0; k < wantn; k++)
            if (s.px(0, y)[k] != 0) outside = false;
    snprintf(n, sizeof n, "%s: fora da janela segue preto", tag);
    check(n, outside);

    // mover: a area antiga volta a ser preta e a nova mostra a cor
    send_msg(c.fd, mk(kMsgMove, {int64_t(c.win), 20, 10}));
    run(d, 3);
    snprintf(n, sizeof n, "%s: MOVE apaga o lugar antigo e pinta o novo", tag);
    check(n, s.px(0, 0)[0] == 0 && s.px(0, 0)[1] == 0 && memcmp(s.px(20, 10), want0, wantn) == 0 && memcmp(s.px(27, 15), want0, wantn) == 0);

    // ritmo: dois commits em menos de um periodo (16,7 ms) so viram quadro no periodo seguinte
    fill(c, 1, 8, 6, 0xFF204080u);
    fill(c, 2, 8, 6, 0xFF204080u);
    send_msg(c.fd, mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 1, 0, 0, 8, 6, 0}));
    g_now += 20000000ull;
    uint64_t fr = d.frames();
    d.step(0);
    snprintf(n, sizeof n, "%s: o quadro com commit sai na hora", tag);
    check(n, d.frames() == fr + 1);
    // o nucleo soltou o buffer antigo dentro do quadro: o cliente o recebe sem esperar outro evento
    bool released = false;
    for (int i = 0; i < 4; i++) {
        Msg m;
        int fds[3], nf = 0;
        if (recv_msg(c.fd, &m, fds, &nf) != 1) break;
        if (m.type == kMsgBufferReleased) released = true;
    }
    snprintf(n, sizeof n, "%s: BUFFER_RELEASED sai no mesmo turno do quadro", tag);
    check(n, released);
    send_msg(c.fd, mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 2, 0, 0, 8, 6, 0}));
    g_now += 5000000ull;
    fr = d.frames();
    d.step(0);
    snprintf(n, sizeof n, "%s: 5 ms depois do quadro nao ha outro", tag);
    check(n, d.frames() == fr);
    g_now += 12000000ull;
    d.step(0);
    snprintf(n, sizeof n, "%s: no fim do periodo o commit vira quadro", tag);
    check(n, d.frames() == fr + 1);

    // o cliente vai embora: a janela some da tela
    close_client(&c);
    run(d, 3);
    snprintf(n, sizeof n, "%s: cliente some, janela some", tag);
    check(n, d.server().client_count() == 0 && s.px(20, 10)[0] == 0 && s.px(20, 10)[1] == 0);
}

// Com a tela de boot ligada: o app desenha por baixo e so aparece quando a animacao termina.
static __attribute__((noinline)) void boot_screen_test() {
    Screen s(F_BGRA);
    DdsConfig cfg = cfg_for(s, path_of("dds.sock"), path_of("dds-ctl.sock"));
    cfg.boot_anim = true;
    Ddsd d(cfg);
    check("boot: sobe", d.start());
    run(d, 1);
    Client c;
    c.fd = connect_path(path_of("dds.sock"));
    check("boot: cria janela por baixo da tela de boot", c.fd >= 0 && open_window(d, &c, 8, 6));
    fill(c, 0, 8, 6, 0xFF204080u);
    send_msg(c.fd, mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 0, 0, 0, 8, 6, 0}));
    run(d, 3);
    check("boot: o app nao aparece antes da hora", s.px(0, 0)[0] == 0 && s.px(0, 0)[1] == 0 && s.px(0, 0)[2] == 0);
    run(d, 150);  // 3 s
    check("boot: terminada a animacao, o app aparece", s.px(0, 0)[0] == 0x80 && s.px(0, 0)[1] == 0x40 && s.px(0, 0)[2] == 0x20);
    close_client(&c);
    run(d, 3);
}

static void write_file(const std::string& p, const char* text) {
    const int fd = open(p.c_str(), O_CREAT | O_TRUNC | O_WRONLY, 0600);
    if (fd >= 0) { (void)!write(fd, text, strlen(text)); close(fd); }
}

// o log conta a vida da janela: criada, viva, primeiro quadro, fechada.
// Funcao a parte: o Ddsd e a tela pesam, e no main (ASan) eles ficariam na pilha o programa inteiro.
static __attribute__((noinline)) void window_log_test() {
    {
        const std::string lp = path_of("wlog");
        const int lfd = open(lp.c_str(), O_CREAT | O_TRUNC | O_RDWR, 0600);
        Screen s(F_BGRA);
        DdsConfig cfg = cfg_for(s, path_of("dds.sock"), path_of("dds-ctl.sock"));
        cfg.log_fd = lfd;
        Ddsd d(cfg);
        check("log-janela: sobe", d.start());
        run(d, 1);
        Client c;
        c.fd = connect_path(path_of("dds.sock"));
        run(d, 1);
        check("log-janela: cria", open_window(d, &c, 8, 6) && c.win != 0);
        run(d, 2);
        fill(c, 0, 8, 6, 0xFF204080u);
        send_msg(c.fd, mk(kMsgCommit, {int64_t(c.win), int64_t(c.gen), 0, 0, 0, 8, 6, 0}));
        run(d, 3);
        d.on_input(mk(kInTouch, {0, kTouchUp, 1, 1, 0}));
        close_client(&c);
        run(d, 3);
        char buf[800] = {0};
        lseek(lfd, 0, SEEK_SET);
        const ssize_t n = read(lfd, buf, sizeof buf - 1);
        const char* a = n > 0 ? strstr(buf, "janela 1 criada (uid ") : nullptr;
        const char* b = a ? strstr(a, "janela 1 viva") : nullptr;
        const char* q = b ? strstr(b, "janela 1 mostrou um quadro") : nullptr;
        const char* f = q ? strstr(q, "janela 1 fechada") : nullptr;
        check("log-janela: criada, viva, quadro e fechada, nessa ordem", f != nullptr);
        check("log-janela: o quadro grande diz o tempo de compor e copiar", n > 0 && strstr(buf, ": compor ") && strstr(buf, " ms, copiar ") && strstr(buf, " ms, enviar ") && strstr(buf, " falhas de pagina)"));
        check("log-janela: o fechamento diz o tempo desde o toque", f && strstr(f, "ms apos o toque"));
        close(lfd);
        unlink(lp.c_str());
    }
}

int main() {
    snprintf(g_dir, sizeof g_dir, "%s/ddsd-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(g_dir, 0700);

    {
        const uint8_t bgra[4] = {0x80, 0x40, 0x20, 0xFF};
        scenario("bgra", F_BGRA, bgra, 3);
        const uint8_t rgb565[2] = {0x10, 0x22};  // 0x2210 em little-endian
        scenario("rgb565", F_565, rgb565, 2);
    }
    // ---- canal de controle: so o uid do appsd (o da tabela) entra ----
    {
        Screen s(F_BGRA);
        DdsConfig c = cfg_for(s, path_of("b.sock"), path_of("b-ctl.sock"));
        c.appsd_uid = 1042;
        Ddsd d(c);
        check("ctl-sobe", d.start());
        g_uid = 1002;
        int bad_fd = connect_path(path_of("b-ctl.sock"));
        run(d, 2);
        check("ctl-recusa-uid-errado", bad_fd >= 0 && !d.server().ctl_connected());
        close(bad_fd);
        g_uid = 1042;
        int ok_fd = connect_path(path_of("b-ctl.sock"));
        run(d, 2);
        check("ctl-aceita-uid-do-appsd", ok_fd >= 0 && d.server().ctl_connected());
        close(ok_fd);
        g_uid = 10000;
    }
    // ---- start recusa tela e sockets ruins ----
    {
        Screen s(F_BGRA);
        DdsConfig c = cfg_for(s, path_of("a.sock"), path_of("a-ctl.sock"));
        c.fb.mem = nullptr;
        { Ddsd d(c); check("start-sem-memoria-de-tela", !d.start()); }
        c = cfg_for(s, path_of("a.sock"), path_of("a-ctl.sock"));
        c.fb.stride = W * 4 - 1;
        { Ddsd d(c); check("start-stride-curto", !d.start()); }
        c = cfg_for(s, path_of("a.sock"), path_of("a-ctl.sock"));
        c.fb.size -= 1;
        { Ddsd d(c); check("start-memoria-curta", !d.start()); }
        c = cfg_for(s, "/nao/existe/dir/dds.sock", path_of("a-ctl.sock"));
        { Ddsd d(c); check("start-socket-impossivel", !d.start()); }
        c = cfg_for(s, path_of("a.sock"), "/nao/existe/dir/ctl.sock");
        { Ddsd d(c); check("start-ctl-impossivel", !d.start()); }
        c = cfg_for(s, path_of("a.sock"), path_of("a-ctl.sock"));
        c.ctl_path = nullptr;
        { Ddsd d(c); check("start-sem-ctl-vale", d.start() && !d.server().ctl_connected()); }
        struct stat st;
        check("sockets-removidos-ao-sair", stat(path_of("a.sock").c_str(), &st) != 0);
    }
    // ---- argumentos e tabela de uids ----
    {
        const char* a4[] = {"dds", "/dev/fb0", "/dev/socket/dds", "/dev/socket/dds-ctl"};
        const char* a5[] = {"dds", "/dev/fb0", "/dev/socket/dds", "/dev/socket/dds-ctl", "/dev/socket/dds-input"};
        const char* a6[] = {"dds", "/dev/fb0", "/dev/socket/dds", "/dev/socket/dds-ctl", "/dev/socket/dds-input", "/x/uids"};
        const char* a7[] = {"dds", "a", "b", "c", "d", "e", "f"};
        const char* ei[] = {"dds", "/dev/fb0", "/dev/socket/dds", "/dev/socket/dds-ctl", ""};
        const char* a3[] = {"dds", "/dev/fb0", "/dev/socket/dds"};
        const char* ev[] = {"dds", "/dev/fb0", "", "/dev/socket/dds-ctl"};
        DdsConfig c;
        const char *fb = nullptr, *u = nullptr;
        check("args-4", dds_parse_args(4, const_cast<char**>(a4), &fb, &c, &u) && !strcmp(fb, "/dev/fb0") && !strcmp(c.socket_path, "/dev/socket/dds") &&
                            !strcmp(c.ctl_path, "/dev/socket/dds-ctl") && !strcmp(u, "/etc/uids") && c.input_path == nullptr);
        check("args-5-com-entrada", dds_parse_args(5, const_cast<char**>(a5), &fb, &c, &u) && !strcmp(c.input_path, "/dev/socket/dds-input") &&
                                        !strcmp(u, "/etc/uids"));
        check("args-6-com-uids", dds_parse_args(6, const_cast<char**>(a6), &fb, &c, &u) && !strcmp(c.input_path, "/dev/socket/dds-input") &&
                                     !strcmp(u, "/x/uids"));
        check("args-entrada-vazia-falha", !dds_parse_args(5, const_cast<char**>(ei), &fb, &c, &u));
        check("args-3-falha", !dds_parse_args(3, const_cast<char**>(a3), &fb, &c, &u));
        check("args-7-falha", !dds_parse_args(7, const_cast<char**>(a7), &fb, &c, &u));
        check("args-vazio-falha", !dds_parse_args(4, const_cast<char**>(ev), &fb, &c, &u));

        uint32_t uid = 0;
        write_file(path_of("uids"), "# teste\ndds 1000\ninputd 1077\nappsd 1042\n");
        check("uid-do-appsd-da-tabela", dds_resolve_appsd_uid(path_of("uids").c_str(), &uid) && uid == 1042);
        check("uid-do-inputd-da-tabela", dds_resolve_uid(path_of("uids").c_str(), "inputd", &uid) && uid == 1077);
        check("uid-sem-linha-falha", !dds_resolve_uid(path_of("uids").c_str(), "notifd", &uid));
        write_file(path_of("uids2"), "dds 1000\n");
        check("sem-linha-appsd", !dds_resolve_appsd_uid(path_of("uids2").c_str(), &uid));
        write_file(path_of("uids3"), "appsd abc\n");
        check("tabela-com-erro", !dds_resolve_appsd_uid(path_of("uids3").c_str(), &uid));
        check("tabela-inexistente", !dds_resolve_appsd_uid(path_of("nao-existe").c_str(), &uid));
        for (const char* f : {"uids", "uids2", "uids3"}) unlink(path_of(f).c_str());
    }
    // ---- dds_run: sem fb nao sobe e avisa no log ----
    {
        const std::string lp = path_of("log");
        const int lfd = open(lp.c_str(), O_CREAT | O_TRUNC | O_RDWR, 0600);
        DdsConfig c;
        c.log_fd = lfd;
        volatile sig_atomic_t stop = 0;
        const int rc = dds_run("/dev/nao-existe-fb", c, "/nao/existe", &stop);
        char buf[200] = {0};
        lseek(lfd, 0, SEEK_SET);
        const ssize_t n = read(lfd, buf, sizeof buf - 1);
        check("run-sem-fb-devolve-1", rc == 1);
        check("run-sem-fb-avisa-no-log", n > 0 && strstr(buf, "dds: nao abri /dev/nao-existe-fb") != nullptr);
        close(lfd);
        unlink(lp.c_str());
    }
    window_log_test();
    boot_screen_test();
    rmdir(g_dir);
    if (failures) { printf("%d FALHOU\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
