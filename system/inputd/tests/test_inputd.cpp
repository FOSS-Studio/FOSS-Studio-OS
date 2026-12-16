// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O inputd com dispositivos falsos (pipes com struct input_event) e um DDS falso (socketpair e
// socket de verdade): leitura, traducao, envio, perda de evento, reconexao e rescan.
#include "inputd.h"
#include "msg.h"

#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static char g_dir[160];
static std::string path_of(const char* n) { return std::string(g_dir) + "/" + n; }

static void put(int fd, uint16_t type, uint16_t code, int32_t value, uint64_t sec = 0, uint64_t usec = 0) {
    struct input_event e;
    memset(&e, 0, sizeof e);
    e.type = type;
    e.code = code;
    e.value = value;
    e.time.tv_sec = time_t(sec);
    e.time.tv_usec = suseconds_t(usec);
    if (write(fd, &e, sizeof e) != ssize_t(sizeof e)) { printf("   write falhou\n"); failures++; }
}
static void syn(int fd, uint64_t sec = 0, uint64_t usec = 0) { put(fd, EV_SYN, SYN_REPORT, 0, sec, usec); }

static DevCaps mt() {
    DevCaps c;
    c.mt = true;
    c.x = AbsRange{0, 1000};
    c.y = AbsRange{0, 2000};
    return c;
}
static DevCaps kb() {
    DevCaps c;
    c.keyboard = true;
    return c;
}

struct Got {
    uint32_t type;
    int64_t v[kMsgMaxFields];
};
static std::vector<Got> drain(int fd) {
    std::vector<Got> out;
    for (int i = 0; i < 20000; i++) {
        uint8_t b[kMsgMaxSize + 8];
        const ssize_t r = recv(fd, b, sizeof b, MSG_DONTWAIT);
        if (r <= 0) break;
        Msg m;
        if (msg_decode(Chan::Input, b, size_t(r), 0, Dir::ToServer, &m) != DecodeError::Ok) { out.push_back(Got{0xFFFF, {0}}); continue; }
        Got g;
        g.type = m.type;
        memcpy(g.v, m.v, sizeof g.v);
        out.push_back(g);
    }
    return out;
}
static void pump(Inputd& d, int n = 3) {
    for (int i = 0; i < n; i++) d.step(0);
}

struct Pipe {
    int r = -1, w = -1;
    bool open_pipe() {
        int p[2];
        if (pipe2(p, O_NONBLOCK | O_CLOEXEC) != 0) return false;
        r = p[0];
        w = p[1];
        return true;
    }
};

static InputdConfig quiet_c(const char* dir, const char* sock);
static InputdConfig quiet(const std::string& dir, const std::string& sock) {
    // as strings vivem ate o fim do programa: a config guarda so o ponteiro
    static std::deque<std::string> keep;  // deque: os enderecos nao mudam ao crescer
    keep.push_back(dir);
    keep.push_back(sock);
    return quiet_c(keep[keep.size() - 2].c_str(), keep.back().c_str());
}
static InputdConfig quiet_c(const char* dir, const char* sock) {
    InputdConfig c;
    c.dev_dir = dir;
    c.socket = sock;
    c.log_fd = -1;
    c.rescan_ms = 0;
    c.reconnect_ms = 20;
    return c;
}

int main() {
    snprintf(g_dir, sizeof g_dir, "%s/inputd-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(g_dir, 0700);

    // ---- argumentos ----
    {
        InputdConfig c;
        const char* a1[] = {"inputd"};
        const char* a2[] = {"inputd", "/x"};
        const char* a3[] = {"inputd", "/x", "/y"};
        const char* a4[] = {"inputd", "/x", "/y", "/z"};
        const char* e1[] = {"inputd", ""};
        const char* e2[] = {"inputd", "/x", ""};
        check("args-padrao", inputd_parse_args(1, const_cast<char**>(a1), &c) && !strcmp(c.dev_dir, "/dev/input") && !strcmp(c.socket, "/dev/socket/dds-input"));
        check("args-dir", inputd_parse_args(2, const_cast<char**>(a2), &c) && !strcmp(c.dev_dir, "/x") && !strcmp(c.socket, "/dev/socket/dds-input"));
        check("args-dir-e-socket", inputd_parse_args(3, const_cast<char**>(a3), &c) && !strcmp(c.socket, "/y"));
        check("args-demais-falha", !inputd_parse_args(4, const_cast<char**>(a4), &c));
        check("args-vazio-falha", !inputd_parse_args(2, const_cast<char**>(e1), &c) && !inputd_parse_args(3, const_cast<char**>(e2), &c));
    }

    // ---- toque e tecla chegam ao DDS ----
    {
        int sv[2];
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
        InputdConfig cfg = quiet(path_of("nada"), path_of("sem.sock"));
        Inputd d(cfg);
        check("start", d.start() && !d.dds_connected() && d.device_count() == 0);
        Pipe t, k;
        t.open_pipe();
        k.open_pipe();
        check("add-dispositivos", d.add_device(t.r, mt(), "toque", true) && d.add_device(k.r, kb(), "teclado", false) && d.device_count() == 2);
        check("adopt-dds", d.adopt_dds(sv[0]) && d.dds_connected());
        check("so-um-dds", !d.adopt_dds(-1));

        put(t.w, EV_ABS, ABS_MT_SLOT, 0);
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, 5);
        put(t.w, EV_ABS, ABS_MT_POSITION_X, 500);
        put(t.w, EV_ABS, ABS_MT_POSITION_Y, 1000);
        syn(t.w, 12, 345678);
        pump(d);
        std::vector<Got> g = drain(sv[1]);
        check("down-chega-normalizado-com-o-carimbo-do-kernel", g.size() == 1 && g[0].type == kInTouch && g[0].v[kInTouchId] == 0 && g[0].v[kInTouchPhase] == kTouchDown &&
                                                                 g[0].v[kInTouchX] == 32767 && g[0].v[kInTouchY] == 32767 && g[0].v[kInTouchTime] == 12345678000ll);
        check("conta-enviados", d.sent() == 1 && d.active_touches() == 1);
        put(t.w, EV_ABS, ABS_MT_POSITION_X, 1000);
        syn(t.w, 12, 400000);
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, -1);
        syn(t.w, 12, 500000);
        pump(d);
        g = drain(sv[1]);
        check("move-e-up", g.size() == 2 && g[0].v[kInTouchPhase] == kTouchMove && g[0].v[kInTouchX] == 65535 && g[1].v[kInTouchPhase] == kTouchUp && d.active_touches() == 0);

        put(k.w, EV_KEY, KEY_A, 1);
        put(k.w, EV_KEY, KEY_A, 0);
        syn(k.w);
        pump(d);
        g = drain(sv[1]);
        check("tecla-chega", g.size() == 2 && g[0].type == kInKey && g[0].v[kInKeyCode] == KEY_A && g[0].v[kInKeyState] == kKeyDown && g[1].v[kInKeyState] == kKeyUp);
        check("carimbo-proprio-quando-o-kernel-nao-e-monotonico", g[0].v[kInKeyTime] > 1000000000ll);

        // rajada maior que o lote de leitura
        for (int i = 0; i < 100; i++) {
            put(t.w, EV_ABS, ABS_MT_POSITION_X, i * 5);
        }
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, 9);
        put(t.w, EV_ABS, ABS_MT_POSITION_Y, 0);
        syn(t.w, 20, 0);
        pump(d, 4);
        g = drain(sv[1]);
        check("rajada-maior-que-o-lote-e-lida-inteira", g.size() == 1 && g[0].v[kInTouchPhase] == kTouchDown && g[0].v[kInTouchX] == normalize_axis(495, AbsRange{0, 1000}));

        // o dispositivo sai com o dedo na tela: CANCEL
        close(t.w);
        pump(d, 3);
        g = drain(sv[1]);
        check("dispositivo-saiu-cancela-o-dedo", g.size() == 1 && g[0].v[kInTouchPhase] == kTouchCancel && d.device_count() == 1 && d.active_touches() == 0);
        close(k.w);
        pump(d, 3);
        check("teclado-saiu", d.device_count() == 0);
        close(sv[1]);
    }

    // ---- dois dispositivos de toque nao repetem o id ----
    {
        int sv[2];
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
        Inputd d(quiet(path_of("nada"), path_of("sem.sock")));
        d.start();
        Pipe a, b;
        a.open_pipe();
        b.open_pipe();
        d.add_device(a.r, mt(), "a", true);
        d.add_device(b.r, mt(), "b", true);
        d.adopt_dds(sv[0]);
        for (Pipe* p : {&a, &b}) {
            put(p->w, EV_ABS, ABS_MT_SLOT, 0);
            put(p->w, EV_ABS, ABS_MT_TRACKING_ID, 1);
            put(p->w, EV_ABS, ABS_MT_POSITION_X, 1);
            put(p->w, EV_ABS, ABS_MT_POSITION_Y, 1);
            syn(p->w);
        }
        pump(d, 4);
        const std::vector<Got> g = drain(sv[1]);
        check("ids-diferentes-entre-dispositivos", g.size() == 2 && g[0].v[kInTouchId] != g[1].v[kInTouchId] && d.active_touches() == 2);
        close(a.w);
        close(b.w);
        pump(d, 3);
        check("ao-sair-cada-um-cancela-o-seu", drain(sv[1]).size() == 2 && d.device_count() == 0);
        close(sv[1]);
    }

    // ---- sem DDS os eventos se perdem; ao conectar o inputd recomeca limpo ----
    {
        Inputd d(quiet(path_of("nada"), path_of("sem.sock")));
        d.start();
        Pipe t;
        t.open_pipe();
        d.add_device(t.r, mt(), "toque", true);
        put(t.w, EV_ABS, ABS_MT_SLOT, 0);
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, 5);
        put(t.w, EV_ABS, ABS_MT_POSITION_X, 5);
        put(t.w, EV_ABS, ABS_MT_POSITION_Y, 5);
        syn(t.w);
        pump(d);
        check("sem-dds-nada-e-enviado", d.sent() == 0 && !d.dds_connected() && d.resets() == 0);
        int sv[2];
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
        d.adopt_dds(sv[0]);
        check("ao-conectar-esquece-o-dedo-em-curso", d.active_touches() == 0);
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, -1);
        syn(t.w);
        pump(d);
        check("up-sem-down-nao-vira-evento", drain(sv[1]).empty());
        close(t.w);
        close(sv[1]);
        pump(d, 2);
    }

    // ---- DDS lento: MOVE se perde, o resto derruba a conexao ----
    {
        int sv[2];
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
        int small = 4096;
        setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
        Inputd d(quiet(path_of("nada"), path_of("sem.sock")));
        d.start();
        Pipe t;
        t.open_pipe();
        d.add_device(t.r, mt(), "toque", true);
        d.adopt_dds(sv[0]);
        put(t.w, EV_ABS, ABS_MT_SLOT, 0);
        put(t.w, EV_ABS, ABS_MT_TRACKING_ID, 5);
        put(t.w, EV_ABS, ABS_MT_POSITION_X, 5);
        put(t.w, EV_ABS, ABS_MT_POSITION_Y, 5);
        syn(t.w);
        pump(d);
        for (int i = 0; i < 6000 && d.lost() == 0; i++) {  // o DDS nao le
            put(t.w, EV_ABS, ABS_MT_POSITION_X, 6 + i % 900);
            syn(t.w);
            pump(d, 1);
        }
        check("move-que-nao-cabe-se-perde-sem-derrubar", d.lost() > 0 && d.dds_connected() && d.resets() == 0);
        for (int i = 0; i < 6000 && d.dds_connected(); i++) {  // agora um UP: nao pode se perder
            put(t.w, EV_ABS, ABS_MT_TRACKING_ID, -1);
            syn(t.w);
            pump(d, 1);
            if (!d.dds_connected()) break;
            put(t.w, EV_ABS, ABS_MT_TRACKING_ID, 6);
            put(t.w, EV_ABS, ABS_MT_POSITION_X, 5);
            put(t.w, EV_ABS, ABS_MT_POSITION_Y, 5);
            syn(t.w);
            pump(d, 1);
        }
        check("evento-que-nao-pode-se-perder-derruba-a-conexao", !d.dds_connected() && d.resets() == 1 && d.active_touches() == 0);
        close(t.w);
        close(sv[1]);
    }

    // ---- DDS lento e teclado: a repeticao se perde, tecla que desce derruba a conexao ----
    {
        int sv[2];
        socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
        int small = 4096;
        setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &small, sizeof small);
        Inputd d(quiet(path_of("nada"), path_of("sem.sock")));
        d.start();
        Pipe k;
        k.open_pipe();
        d.add_device(k.r, kb(), "teclado", true);
        d.adopt_dds(sv[0]);
        for (int i = 0; i < 6000 && d.lost() == 0; i++) {
            put(k.w, EV_KEY, KEY_A, 2);
            syn(k.w);
            pump(d, 1);
        }
        check("repeticao-que-nao-cabe-se-perde-sem-derrubar", d.lost() > 0 && d.dds_connected() && d.resets() == 0);
        for (int i = 0; i < 6000 && d.dds_connected(); i++) {
            put(k.w, EV_KEY, KEY_A, 1);
            syn(k.w);
            pump(d, 1);
        }
        check("tecla-que-nao-cabe-derruba-a-conexao", !d.dds_connected() && d.resets() == 1);
        close(k.w);
        close(sv[1]);
    }

    // ---- socket de verdade: conecta, cai, reconecta ----
    {
        const std::string sp = path_of("dds-input.sock");
        const int ls = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        struct sockaddr_un a;
        memset(&a, 0, sizeof a);
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof a.sun_path, "%s", sp.c_str());
        unlink(sp.c_str());
        bind(ls, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
        listen(ls, 4);
        InputdConfig cfg = quiet(path_of("nada"), sp);
        Inputd d(cfg);
        d.start();
        check("conecta-no-socket", d.dds_connected());
        int c1 = accept4(ls, nullptr, nullptr, SOCK_CLOEXEC);
        check("o-dds-aceitou", c1 >= 0);
        close(c1);
        for (int i = 0; i < 20 && d.dds_connected(); i++) d.step(10);
        check("percebe-que-o-dds-fechou", !d.dds_connected());
        bool back = false;
        for (int i = 0; i < 40 && !back; i++) {
            d.step(10);
            back = d.dds_connected();
        }
        check("reconecta-sozinho", back);
        const int c2 = accept4(ls, nullptr, nullptr, SOCK_CLOEXEC);
        check("o-dds-aceitou-de-novo", c2 >= 0);
        close(c2);
        close(ls);
        unlink(sp.c_str());
    }

    // ---- varredura de /dev/input ----
    {
        const std::string dd = path_of("devs");
        mkdir(dd.c_str(), 0700);
        Inputd d0(quiet(path_of("naoexiste"), path_of("sem.sock")));
        check("dir-que-nao-existe", d0.start() && d0.device_count() == 0);
        int f = open((dd + "/event0").c_str(), O_WRONLY | O_CREAT, 0600);  // arquivo comum: nao e evdev
        close(f);
        f = open((dd + "/mouse0").c_str(), O_WRONLY | O_CREAT, 0600);
        close(f);
        Inputd d1(quiet(dd, path_of("sem.sock")));
        d1.start();
        d1.scan();
        d1.scan();
        check("arquivo-que-nao-e-evdev-e-ignorado", d1.device_count() == 0);
        unlink((dd + "/event0").c_str());
        unlink((dd + "/mouse0").c_str());
        rmdir(dd.c_str());
    }
    unlink(path_of("sem.sock").c_str());
    rmdir(g_dir);
    if (failures) { printf("%d teste(s) falharam\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
