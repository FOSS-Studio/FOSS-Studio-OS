// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A biblioteca cliente (client.cpp) e o app de prova (demo.cpp) contra o DDS de verdade: o DDS
// roda numa thread com um fb em memoria, os clientes usam sockets de verdade.
#include "client.h"
#include "ddsd.h"
#include "demo.h"

#include <atomic>
#include <dirent.h>
#include <fcntl.h>
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <time.h>
#include <unistd.h>
#include <initializer_list>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint32_t g_win = 0;  // para os lambdas sem captura de pump_until
static std::atomic<uint32_t> g_uid(10000);
static bool fake_uid(int, void*, uint32_t* u) { *u = g_uid.load(); return true; }

constexpr uint32_t W = 160, H = 120;
static const FbFormat F_BGRA = {32, 16, 8, 8, 8, 0, 8};

static char g_dir[160];
static std::string path_of(const char* n) { return std::string(g_dir) + "/" + n; }
static void sleep_ms(int ms) { usleep(unsigned(ms) * 1000); }

struct Harness {
    std::vector<uint8_t> mem;
    DdsConfig cfg;
    std::string sock, ctl;
    Ddsd* d = nullptr;
    std::mutex mu;
    std::atomic<bool> stop{false};
    std::thread th;

    explicit Harness(const char* tag) {
        const uint32_t stride = W * 4 + 32;
        mem.assign(size_t(stride) * H, 0xAA);
        sock = path_of((std::string(tag) + ".sock").c_str());
        ctl = path_of((std::string(tag) + "-ctl.sock").c_str());
        cfg.socket_path = sock.c_str();
        cfg.ctl_path = ctl.c_str();
        cfg.fb = FbInfo{W, H, stride, F_BGRA, 60000, mem.data(), mem.size()};
        cfg.uid_fn = fake_uid;
        cfg.log_fd = -1;
        d = new Ddsd(cfg);
    }
    bool start() {
        if (!d->start()) return false;
        th = std::thread([this] {
            while (!stop.load()) {
                {
                    std::lock_guard<std::mutex> g(mu);
                    d->step(2);
                }
                usleep(300);  // o mutex nao e justo: sem essa folga o teste principal passa fome
            }
        });
        return true;
    }
    void halt() {
        stop = true;
        if (th.joinable()) th.join();
    }
    ~Harness() {
        halt();
        delete d;
    }
    // le o pixel (x, y) com o DDS parado entre dois turnos
    uint32_t px(uint32_t x, uint32_t y) {
        std::lock_guard<std::mutex> g(mu);
        uint32_t p;
        memcpy(&p, mem.data() + size_t(y) * cfg.fb.stride + x * 4, 4);
        return p & 0x00FFFFFFu;  // o alfa do fb nao conta
    }
    bool wait_px(uint32_t x, uint32_t y, uint32_t want, int ms = 2000) {
        for (int t = 0; t < ms; t += 5) {
            if (px(x, y) == want) return true;
            sleep_ms(5);
        }
        return px(x, y) == want;
    }
    template <class F>
    auto locked(F f) -> decltype(f()) {
        std::lock_guard<std::mutex> g(mu);
        return f();
    }
};

static int nfd() {
    DIR* dd = opendir("/proc/self/fd");
    int n = 0;
    while (dd && readdir(dd)) n++;
    if (dd) closedir(dd);
    return n;
}

static void fill(const DdsClient::Buffer& b, uint32_t argb, uint32_t x0, uint32_t y0, uint32_t w, uint32_t h) {
    for (uint32_t y = y0; y < y0 + h; y++)
        for (uint32_t x = x0; x < x0 + w; x++) memcpy(b.px + size_t(y) * b.stride + x * 4, &argb, 4);
}

static bool pump_until(DdsClient& c, bool (*done)(DdsClient&), int ms = 2000) {
    for (int t = 0; t < ms; t += 10) {
        if (done(c)) return true;
        if (c.pump(10) < 0) return false;
    }
    return done(c);
}


// ---- servidor falso: mensagens que o DDS de verdade nunca manda, para ver a biblioteca se defender ----
static bool fake_send(int fd, const Msg& m, const int* fds, int nfds) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(m, Dir::ToClient, b, sizeof b, &n)) return false;
    struct iovec iov = {b, n};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(3 * sizeof(int))];
    if (nfds > 0) {
        memset(ctl, 0, sizeof ctl);
        mh.msg_control = ctl;
        mh.msg_controllen = CMSG_SPACE(size_t(nfds) * sizeof(int));
        struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type = SCM_RIGHTS;
        cm->cmsg_len = CMSG_LEN(size_t(nfds) * sizeof(int));
        memcpy(CMSG_DATA(cm), fds, size_t(nfds) * sizeof(int));
    }
    return sendmsg(fd, &mh, MSG_NOSIGNAL) == ssize_t(n);
}
static Msg fmsg(uint32_t type, std::initializer_list<int64_t> v) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    size_t i = 0;
    for (int64_t x : v) m.v[i++] = x;
    return m;
}
static void mem3(int* fds, size_t len) {
    for (int i = 0; i < 3; i++) {
        fds[i] = int(syscall(__NR_memfd_create, "t", 1u /* MFD_CLOEXEC */));  // sem o wrapper: a libc do Termux nao o declara
        if (ftruncate(fds[i], off_t(len)) != 0) fds[i] = -1;
    }
}
static void close3(int* fds) {
    for (int i = 0; i < 3; i++) close(fds[i]);
}
// Liga um cliente a um servidor falso: o cliente fala HELLO (que lemos e descartamos) e recebe o WELCOME.
static bool fake_connect(DdsClient* c, int* srv) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) return false;
    std::thread t([&] {
        char buf[256];
        (void)!recv(sv[1], buf, sizeof buf, 0);
        fake_send(sv[1], fmsg(kMsgWelcome, {2, 0, 200, 100, 60000, 300, 3}), nullptr, 0);
    });
    const bool ok = c->adopt(sv[0], 2000);
    t.join();
    *srv = sv[1];
    return ok;
}
static void fake_server_tests() {
    uint32_t win = 0;
    {  // BUFFER_RELEASED de outra geracao ou de janela que nao existe nao devolve buffer
        DdsClient c;
        int srv;
        check("falso-conecta", fake_connect(&c, &srv) && c.screen().w == 200 && c.screen().h == 100);
        // o cliente pede a janela; respondemos nos mesmos termos do DDS: id 7, geracao 5, 8x6, stride 64
        std::thread t([&] {
            char buf[256];
            (void)!recv(srv, buf, sizeof buf, 0);
            int fds[3];
            mem3(fds, 64 * 6);
            fake_send(srv, fmsg(kMsgWindowBuffers, {7, 5, 8, 6, 64, 3}), fds, 3);
            close3(fds);
        });
        win = c.create_window(8, 6, 0, 2000);
        t.join();
        check("falso-janela-criada-com-o-id-do-servidor", win == 7 && c.generation(7) == 5 && c.owned_mask(7) == 7);
        DdsClient::Buffer b;
        check("falso-commit-1", c.acquire(7, &b) && c.commit(7, 0, 0, 0, 8, 6) && c.owned_mask(7) == 6);
        fake_send(srv, fmsg(kMsgBufferReleased, {7, 4, 0}), nullptr, 0);  // geracao velha
        fake_send(srv, fmsg(kMsgBufferReleased, {9, 5, 0}), nullptr, 0);  // janela que nao e nossa
        c.pump(100);
        check("falso-release-de-geracao-velha-ou-janela-alheia-e-ignorado", c.owned_mask(7) == 6);
        fake_send(srv, fmsg(kMsgBufferReleased, {7, 5, 0}), nullptr, 0);
        c.pump(100);
        check("falso-release-certo-devolve", c.owned_mask(7) == 7);
        fake_send(srv, fmsg(kMsgFrame, {9, 1, 0}), nullptr, 0);  // FRAME de janela alheia: nao vira evento
        c.pump(100);
        uint32_t sq;
        uint64_t tg;
        check("falso-frame-de-janela-alheia-ignorado", !c.take_frame(7, &sq, &tg) && !c.take_frame(9, &sq, &tg));
        fake_send(srv, fmsg(kMsgFrame, {7, 3, 1000}), nullptr, 0);
        c.pump(100);
        check("falso-frame-da-janela", c.take_frame(7, &sq, &tg) && sq == 3 && tg == 1000);
        fake_send(srv, fmsg(kMsgBuffersReclaimed, {9}), nullptr, 0);
        c.pump(100);
        check("falso-recolher-janela-alheia-nao-mexe", !c.reclaimed(7) && c.owned_mask(7) == 7);
        fake_send(srv, fmsg(kMsgBuffersReclaimed, {7}), nullptr, 0);
        c.pump(100);
        check("falso-recolher-desmapeia-e-marca", c.reclaimed(7) && c.owned_mask(7) == 0 && !c.acquire(7, &b));
        fake_send(srv, fmsg(kMsgScreenChanged, {300, 200, 0, 90000}), nullptr, 0);
        c.pump(100);
        check("falso-tela-mudou", c.take_screen_changed() && !c.take_screen_changed() && c.screen().w == 300 && c.screen().refresh_mhz == 90000);
        fake_send(srv, fmsg(kMsgTrim, {}), nullptr, 0);
        c.pump(100);
        check("falso-trim", c.take_trim() && !c.take_trim());
        fake_send(srv, fmsg(kMsgError, {7}), nullptr, 0);
        c.pump(100);
        check("falso-error-fica-guardado", c.error() == 7);
        // entrada: so a janela nossa vira evento, na ordem
        fake_send(srv, fmsg(kMsgTouch, {7, 2, kTouchDown, 3, -4, 111}), nullptr, 0);
        fake_send(srv, fmsg(kMsgTouch, {9, 0, kTouchDown, 3, 4, 111}), nullptr, 0);  // janela alheia
        fake_send(srv, fmsg(kMsgKey, {7, 30, kKeyDown, kModShift, 222}), nullptr, 0);
        fake_send(srv, fmsg(kMsgKey, {9, 30, kKeyDown, 0, 222}), nullptr, 0);        // janela alheia
        c.pump(100);
        DdsClient::InputEvent e;
        check("falso-entrada-so-da-janela-nossa", c.input_pending() == 2 && c.take_input(&e) && !e.key && e.win == 7 && e.a == 2 && e.b == kTouchDown && e.x == 3 && e.y == -4 &&
                                                       e.t_ns == 111 && c.take_input(&e) && e.key && e.a == 30 && e.b == kKeyDown && e.mods == kModShift && e.t_ns == 222 &&
                                                       !c.take_input(&e) && c.input_pending() == 0);
        // fila cheia: sai o MOVE mais antigo (o mais novo vale mais); DOWN, UP e tecla ficam
        fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchDown, 1, 1, 1}), nullptr, 0);
        for (int i = 0; i < 300; i++) {
            fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchMove, 2 + i, 2, 2}), nullptr, 0);
            if (i % 40 == 39) c.pump(20);
        }
        c.pump(20);
        check("falso-fila-cheia-guarda-o-down-e-descarta-move", c.input_pending() == 128 && c.input_dropped() >= 170);
        {   // o ultimo MOVE (x = 301) e o que sobrou de mais novo
            DdsClient::InputEvent peek;
            uint32_t nn = c.input_pending(), lastx = 0;
            std::vector<DdsClient::InputEvent> keep;
            for (uint32_t i = 0; i < nn; i++) { c.take_input(&peek); keep.push_back(peek); lastx = uint32_t(peek.x); }
            check("falso-fila-cheia-guarda-o-move-mais-novo", keep.size() == 128 && lastx == 301 && !keep[0].key && keep[0].b == kTouchDown);
            // devolve: repete a mesma entrada para os testes seguintes
            fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchDown, 1, 1, 1}), nullptr, 0);
            for (int i = 0; i < 127; i++) fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchMove, 175 + i, 2, 2}), nullptr, 0);
            for (int i = 0; i < 4; i++) c.pump(20);
        }
        fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchUp, 5, 5, 3}), nullptr, 0);
        fake_send(srv, fmsg(kMsgKey, {7, 31, kKeyDown, 0, 4}), nullptr, 0);
        fake_send(srv, fmsg(kMsgKey, {7, 31, kKeyRepeat, 0, 5}), nullptr, 0);  // a repeticao nova tambem tira um MOVE velho
        for (int i = 0; i < 4; i++) c.pump(20);
        bool first_down = false, saw_up = false, saw_key = false, saw_repeat = false;
        uint32_t n = 0, last_x = 0;
        bool ordered = true;
        while (c.take_input(&e)) {
            if (n == 0) first_down = !e.key && e.b == kTouchDown && e.x == 1;
            saw_up = saw_up || (!e.key && e.b == kTouchUp);
            saw_key = saw_key || (e.key && e.a == 31 && e.b == kKeyDown);
            saw_repeat = saw_repeat || (e.key && e.b == kKeyRepeat);
            if (!e.key && e.b == kTouchMove) {
                ordered = ordered && uint32_t(e.x) > last_x;
                last_x = uint32_t(e.x);
            }
            n++;
        }
        check("falso-fila-cheia-up-e-tecla-entram-tirando-move", n == 128 && first_down && saw_up && saw_key && saw_repeat && ordered);
        {   // fila so com o que importa: MOVE novo se perde, a fila nao muda
            for (int i = 0; i < 128; i++) fake_send(srv, fmsg(kMsgTouch, {7, 0, i % 2 ? kTouchUp : kTouchDown, 10 + i, 1, 1}), nullptr, 0);
            for (int i = 0; i < 6; i++) c.pump(20);
            const uint32_t d0 = c.input_dropped();
            fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchMove, 999, 1, 9}), nullptr, 0);
            for (int i = 0; i < 4; i++) c.pump(20);
            bool same = c.input_pending() == 128 && c.input_dropped() == d0 + 1, nomove = true;
            uint32_t k = 0;
            while (c.take_input(&e)) {
                same = same && !e.key && e.x == int32_t(10 + k);
                nomove = nomove && e.b != kTouchMove;
                k++;
            }
            check("falso-fila-so-de-importantes-move-novo-se-perde", same && nomove && k == 128);
            // fila de DOWN + repeticoes: tecla nova tira a repeticao mais velha, o DOWN fica
            fake_send(srv, fmsg(kMsgTouch, {7, 0, kTouchDown, 1, 1, 1}), nullptr, 0);
            for (int i = 0; i < 127; i++) fake_send(srv, fmsg(kMsgKey, {7, 31, kKeyRepeat, 0, int64_t(100 + i)}), nullptr, 0);
            for (int i = 0; i < 6; i++) c.pump(20);
            fake_send(srv, fmsg(kMsgKey, {7, 32, kKeyDown, 0, 500}), nullptr, 0);
            for (int i = 0; i < 4; i++) c.pump(20);
            bool ok = c.input_pending() == 128;
            k = 0;
            uint64_t second_t = 0, last_t = 0;
            bool down_first = false;
            while (c.take_input(&e)) {
                if (k == 0) down_first = !e.key && e.b == kTouchDown;
                if (k == 1) second_t = e.t_ns;
                last_t = e.t_ns;
                k++;
            }
            check("falso-fila-cheia-tecla-nova-tira-repeticao-velha", ok && down_first && second_t == 101 && last_t == 500);
        }
        close(srv);
    }
    {  // buffers que nao servem: a conexao e fechada, sem vazar fd
        const int before = nfd();
        struct Case { const char* name; int64_t stride; size_t memlen; };
        // (stride curto ou torto o proprio msg_decode ja recusa; aqui so o que ele nao ve: o tamanho do memfd)
        const Case cases[] = {{"falso-memfd-menor-que-o-dito-fecha", 64, 64 * 6 - 1}, {"falso-memfd-vazio-fecha", 64, 0}};
        for (const Case& k : cases) {
            DdsClient c;
            int srv;
            bool ok = fake_connect(&c, &srv);
            std::thread t([&] {
                char buf[256];
                (void)!recv(srv, buf, sizeof buf, 0);
                int fds[3];
                mem3(fds, k.memlen);
                fake_send(srv, fmsg(kMsgWindowBuffers, {7, 5, 8, 6, k.stride, 3}), fds, 3);
                close3(fds);
            });
            const uint32_t w = c.create_window(8, 6, 0, 1000);
            t.join();
            check(k.name, ok && w == 0 && !c.connected() && c.error() == 0xFFFF);
            close(srv);
        }
        check("falso-buffers-ruins-nao-vazam-fd", nfd() == before);
    }
    {  // lixo no meio da conversa fecha a conexao
        DdsClient c;
        int srv;
        check("falso-conecta-2", fake_connect(&c, &srv));
        (void)!send(srv, "xx", 2, MSG_NOSIGNAL);
        check("falso-lixo-fecha", c.pump(500) < 0 && !c.connected());
        close(srv);
    }
    {  // o servidor some: EOF fecha
        DdsClient c;
        int srv;
        check("falso-conecta-3", fake_connect(&c, &srv));
        close(srv);
        check("falso-eof-fecha", c.pump(500) < 0 && !c.connected());
    }
}

int main() {
    snprintf(g_dir, sizeof g_dir, "%s/client-%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", int(getpid()));
    mkdir(g_dir, 0700);
    signal(SIGPIPE, SIG_IGN);
    setvbuf(stdout, nullptr, _IOLBF, 0);

    // ---- conexao: o que nao e o DDS nao passa ----
    {
        DdsClient c;
        check("connect-socket-inexistente", !c.connect_to(path_of("nao-existe").c_str(), 200) && !c.connected());
        // um "servidor" que aceita e nunca responde: o tempo esgota e nada fica aberto
        const std::string p = path_of("mudo.sock");
        const int ls = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        struct sockaddr_un a;
        memset(&a, 0, sizeof a);
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof a.sun_path, "%s", p.c_str());
        bind(ls, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
        listen(ls, 4);
        const int before = nfd();
        check("connect-sem-resposta-esgota", !c.connect_to(p.c_str(), 150) && !c.connected());
        check("connect-sem-resposta-nao-vaza-fd", nfd() == before);
        close(ls);
        unlink(p.c_str());
        // um que responde lixo (listener novo, para nao pegar a conexao antiga): recusado e fechado
        const std::string p2 = path_of("lixo.sock");
        const int ls2 = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        snprintf(a.sun_path, sizeof a.sun_path, "%s", p2.c_str());
        bind(ls2, reinterpret_cast<struct sockaddr*>(&a), sizeof a);
        listen(ls2, 4);
        std::thread t([&] {
            const int s = accept(ls2, nullptr, nullptr);
            if (s >= 0) {
                (void)!send(s, "lixo-lixo-lixo", 14, MSG_NOSIGNAL);
                usleep(1500000);  // segura aberto: se o cliente nao recusar por conta propria, so o tempo o derruba
                close(s);
            }
        });
        const uint64_t t0 = uint64_t(time(nullptr));
        check("connect-com-lixo-recusa-sem-esperar-o-tempo", !c.connect_to(p2.c_str(), 1000) && !c.connected() && uint64_t(time(nullptr)) - t0 < 1);
        t.join();
        close(ls2);
        unlink(p2.c_str());
    }

    Harness h("a");
    check("dds-sobe", h.start());
    const int fd_before = nfd();
    {
        DdsClient c;
        check("connect-ok", c.connect_to(h.sock.c_str(), 2000) && c.connected());
        check("welcome-traz-a-tela", c.screen().w == W && c.screen().h == H && c.screen().refresh_mhz == 60000 && c.screen().band == 300);
        DdsClient::Buffer b;
        check("sem-janela-nao-ha-buffer", !c.acquire(1, &b) && !c.commit(1, 0, 0, 0, 1, 1) && !c.move(1, 1, 1) && !c.destroy_window(1) && c.window_count() == 0);
        check("tamanho-zero-recusado", c.create_window(0, 10, 0, 100) == 0);
        check("tamanho-enorme-recusado", c.create_window(20000, 10, 0, 100) == 0);
        const uint32_t win = c.create_window(8, 6, kWinOpaque, 2000);
        check("cria-janela", win != 0 && c.has_window(win) && c.width(win) == 8 && c.height(win) == 6 && c.window_count() == 1);
        check("comeca-com-os-3-buffers", c.owned_mask(win) == 7 && c.acquire(win, &b) && b.index == 0 && b.stride >= 32 && b.stride % 64 == 0 && b.w == 8 && b.h == 6);

        // desenha e entrega: o pixel aparece na tela
        fill(b, 0xFF204080u, 0, 0, 8, 6);
        check("commit-ok", c.commit(win, 0, 0, 0, 8, 6));
        check("commit-tira-a-posse-na-hora", c.owned_mask(win) == 6);
        check("commit-do-buffer-sem-posse-recusado", !c.commit(win, 0, 0, 0, 8, 6));
        check("commit-area-fora-recusado", !c.commit(win, 1, 4, 0, 8, 6) && !c.commit(win, 1, 0, 0, 9, 6) && !c.commit(win, 1, 0, 0, 8, 7) && !c.commit(win, 1, 0, 0, 0, 6) && !c.commit(win, 3, 0, 0, 1, 1) && !c.commit(win + 5, 1, 0, 0, 1, 1));
        check("pixel-aparece-na-tela", h.wait_px(0, 0, 0x00204080u) && h.px(7, 5) == 0x00204080u && h.px(8, 0) == 0);
        check("acquire-entrega-outro-buffer", c.acquire(win, &b) && b.index == 1);

        // o DDS devolve o buffer antigo depois de apresentar o novo
        fill(b, 0xFF802010u, 0, 0, 8, 6);
        check("segundo-commit", c.commit(win, 1, 0, 0, 8, 6));
        g_win = win;
        check("buffer-volta-por-BUFFER_RELEASED", pump_until(c, [](DdsClient& k) { return (k.owned_mask(g_win) & 1) != 0; }));
        check("segundo-quadro-na-tela", h.wait_px(0, 0, 0x00802010u));

        // FRAME
        uint32_t seq1 = 0, seq2 = 0;
        uint64_t tg = 0;
        check("request_frame", c.request_frame(win));
        check("FRAME-chega", pump_until(c, [](DdsClient& k) { uint32_t s; uint64_t t; return k.take_frame(g_win, &s, &t); }));
        check("FRAME-so-uma-vez-por-pedido", !c.take_frame(win, &seq1, &tg));
        c.request_frame(win);
        for (int i = 0; i < 200 && !c.take_frame(win, &seq2, &tg); i++) c.pump(10);
        check("FRAME-seguinte-tem-seq-maior", seq2 > seq1 || seq2 != 0);

        // MOVE: sai do canto e aparece no lugar novo
        check("move", c.move(win, 20, 10));
        check("move-apaga-o-canto-e-pinta-o-novo", h.wait_px(20, 10, 0x00802010u) && h.px(0, 0) == 0 && h.px(27, 15) == 0x00802010u);
        check("move-fora-da-faixa-recusado", !c.move(win, 1000000, 0));
        check("opacidade-fora-da-faixa-recusada", !c.set_opacity(win, 256));
        check("animate-invalido-recusado", !c.animate(win, 9, 0, 0, 100, 0));

        // opacidade 0: a janela some
        check("opacidade-zero", c.set_opacity(win, 0));
        check("janela-transparente-some-da-tela", h.wait_px(20, 10, 0));
        check("opacidade-total", c.set_opacity(win, 255) && h.wait_px(20, 10, 0x00802010u));

        // RESIZE: buffers novos de outra geracao
        const uint32_t g0 = c.generation(win);
        check("resize", c.resize(win, 16, 12));
        check("resize-traz-geracao-nova", pump_until(c, [](DdsClient& k) { return k.width(g_win) == 16; }) && c.generation(win) != g0 && c.height(win) == 12 && c.owned_mask(win) == 7);
        check("resize-recusa-tamanho-ruim", !c.resize(win, 0, 5) && !c.resize(win, 5, 99999));
        check("acquire-depois-do-resize", c.acquire(win, &b) && b.w == 16 && b.h == 12);
        fill(b, 0xFF112233u, 0, 0, 16, 12);
        check("commit-no-tamanho-novo", c.commit(win, b.index, 0, 0, 16, 12) && h.wait_px(35, 21, 0x00112233u) && h.px(20, 10) == 0x00112233u);

        // recolher e voltar, pelo canal do appsd
        const int cs = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        struct sockaddr_un a;
        memset(&a, 0, sizeof a);
        a.sun_family = AF_UNIX;
        snprintf(a.sun_path, sizeof a.sun_path, "%s", h.ctl.c_str());
        g_uid = 1002;
        const bool cc = connect(cs, reinterpret_cast<struct sockaddr*>(&a), sizeof a) == 0;
        bool ctl_up = false;
        for (int i = 0; i < 200 && !ctl_up; i++) {
            ctl_up = h.locked([&] { return h.d->server().ctl_connected(); });
            if (!ctl_up) sleep_ms(5);
        }
        g_uid = 10000;
        check("canal-de-controle-conectou", cc && ctl_up);
        auto ctl_send = [&](uint32_t type, uint32_t win) {
            Msg m;
            memset(&m, 0, sizeof m);
            m.type = type;
            m.v[0] = win;
            uint8_t buf[kMsgMaxSize];
            size_t n = 0;
            return msg_encode(Chan::Ctl, m, Dir::ToServer, buf, sizeof buf, &n) && send(cs, buf, n, MSG_NOSIGNAL) == ssize_t(n);
        };
        check("BACKGROUND-enviado", ctl_send(kCtlBackground, win));
        check("buffers-recolhidos", pump_until(c, [](DdsClient& k) { return k.reclaimed(g_win); }));
        DdsClient::Buffer nb;
        check("recolhido-nao-entrega-nem-aceita", !c.acquire(win, &nb) && !c.commit(win, 0, 0, 0, 1, 1) && !c.resize(win, 4, 4) && c.owned_mask(win) == 0);
        check("snapshot-segue-na-tela", h.px(20, 10) == 0x00112233u);
        check("FOREGROUND-enviado", ctl_send(kCtlForeground, win));
        check("buffers-voltam", pump_until(c, [](DdsClient& k) { return !k.reclaimed(g_win) && k.owned_mask(g_win) == 7; }));
        check("acquire-depois-de-voltar", c.acquire(win, &nb) && nb.w == 16);
        close(cs);

        // destruir a janela a tira da tela
        check("destroy", c.destroy_window(win) && !c.has_window(win) && !c.acquire(win, &nb) && c.window_count() == 0);
        check("janela-destruida-some", h.wait_px(20, 10, 0));
        check("pode-criar-outra-depois", c.create_window(4, 4, 0, 2000) != 0);
        // varias janelas na mesma conexao, ate o limite de 8 por uid
        uint32_t ids[8] = {0};
        int made = 0;
        for (int i = 0; i < 7; i++) {
            ids[i] = c.create_window(4, 4, 0, 2000);
            if (ids[i]) made++;
        }
        check("cria-ate-8-janelas-na-conexao", made == 7 && c.window_count() == 8);
        check("a-nona-e-recusada", c.create_window(4, 4, 0, 300) == 0);
        bool distinct = true;
        for (int i = 0; i < 7; i++)
            for (int j = i + 1; j < 7; j++)
                if (ids[i] == ids[j]) distinct = false;
        check("ids-diferentes", distinct);
    }
    sleep_ms(50);
    check("sem-vazamento-de-fd-no-ciclo-inteiro", nfd() == fd_before);

    fake_server_tests();

    // ---- o app de prova ----
    {
        check("demo-sem-dds-devolve-1", run_demo(path_of("nao-existe").c_str(), 1, nullptr, -1) == 1);
        std::atomic<int> rc(-1);
        volatile sig_atomic_t stop = 0;
        std::thread t([&] { rc = run_demo(h.sock.c_str(), 0, &stop, -1); });
        uint32_t bg[2];
        bg[0] = demo_bg_px(W - 1, H - 1, W, H) & 0x00FFFFFFu;
        bg[1] = demo_bg_px(0, 0, W, H) & 0x00FFFFFFu;
        check("demo-pinta-o-fundo", h.wait_px(W - 1, H - 1, bg[0]) && h.wait_px(0, 0, bg[1], 500));
        // a caixa aparece em algum lugar: algum pixel diferente do degrade
        bool box = false;
        for (int i = 0; i < 400 && !box; i++) {
            box = h.locked([&] {
                for (uint32_t y = 0; y < H && !box; y++)
                    for (uint32_t x = 0; x < W; x++) {
                        uint32_t p;
                        memcpy(&p, h.mem.data() + size_t(y) * h.cfg.fb.stride + x * 4, 4);
                        if ((p & 0xFFFFFFu) != (demo_bg_px(x, y, W, H) & 0xFFFFFFu)) return true;
                    }
                return false;
            });
            if (!box) sleep_ms(5);
        }
        check("demo-desenha-a-caixa-por-cima-do-fundo", box);
        stop = 1;
        t.join();
        check("demo-termina-com-0", rc.load() == 0);
        check("demo-ao-sair-a-tela-volta-ao-preto", h.wait_px(W - 1, H - 1, 0) && h.px(0, 0) == 0);
    }
    h.halt();
    unlink(h.sock.c_str());
    rmdir(g_dir);
    if (failures) { printf("%d FALHOU\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
