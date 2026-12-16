// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Camada de sistema do DDS: epoll, sockets SEQPACKET, SO_PEERCRED, SCM_RIGHTS.
// Liga o Core (orientado a eventos) ao mundo real. Fatias 3a e 3b (canal dds-ctl
// com o appsd e temporizador de FRAME).
#pragma once
#include "core.h"
#include "ctl.h"
#include "input.h"
#include "msg.h"

typedef bool (*UidFn)(int fd, void* ctx, uint32_t* uid);
typedef uint64_t (*ClockFn)();

bool peercred_uid(int fd, void* ctx, uint32_t* uid);  // producao: SO_PEERCRED
uint64_t monotonic_ns();

// Ve TODA acao do nucleo antes de ela ser executada (Send e Close inclusive).
class ActionSink {
public:
    virtual ~ActionSink() {}
    virtual void on_action(const Action&) {}
};

constexpr uint32_t kOutQueue = 32;
constexpr uint32_t kRecvPerEvent = 64;
constexpr uint32_t kDefaultAppsdUid = 1002;  // [D] igual a etc/uids; quem monta o daemon deve ler a tabela (uidtab.h)
constexpr uint32_t kDefaultInputdUid = 1001;  // [D] igual a etc/uids
constexpr int kCtlIdx = int(kMaxConns);       // posicao do canal de controle em cl_
constexpr int kInputIdx = int(kMaxConns) + 1;  // posicao do canal de entrada em cl_

// Quem recebe a entrada que o inputd manda (o roteador). Chamado de dentro de poll().
class InputHandler {
public:
    virtual ~InputHandler() {}
    virtual void on_input(const Msg& m) = 0;  // IN_TOUCH ou IN_KEY, ja validado
    virtual void on_input_closed() = 0;       // o inputd desconectou (ou violou o protocolo)
};

class Server : public InputPort {
public:
    Server(Core& core, ActionSink* sink);
    ~Server();

    void set_uid_fn(UidFn f, void* ctx) { uidfn_ = f; uidctx_ = ctx; }
    void set_clock(ClockFn f) { clock_ = f; }

    bool listen_on(const char* path);  // modo 0666; identidade vem do SO_PEERCRED
    void close_listener();
    // Canal de controle: so o uid do appsd (SO_PEERCRED) entra; outro uid e
    // recusado sem resposta, e so uma conexao por vez. appsd_uid deve ser de sistema.
    bool listen_ctl(const char* path, uint32_t appsd_uid = kDefaultAppsdUid);
    void close_ctl_listener();
    // Como add_client, para o canal de controle (e para os testes). Ao entrar, o
    // appsd recebe um WINDOW_NEW por janela existente. Devolve false se recusou.
    bool add_ctl(int fd);
    bool ctl_connected() const { return cl_[kCtlIdx].used; }
    // Canal de entrada: so o uid do inputd (SO_PEERCRED), uma conexao por vez, sem resposta ao
    // inputd. Cada mensagem vai ao handler. inputd_uid deve ser de sistema.
    void set_input_handler(InputHandler* h) { input_ = h; }
    bool listen_input(const char* path, uint32_t inputd_uid = kDefaultInputdUid);
    void close_input_listener();
    bool add_input(int fd);  // como add_ctl; para o accept e para os testes
    bool input_connected() const { return cl_[kInputIdx].used; }
    uint32_t queued(int client) const override;
    bool timer_armed() const { return timer_on_; }
    // Assume a posse de fd (fecha se recusar). Devolve o id no nucleo, ou -1.
    int add_client(int fd);
    // Atende eventos por ate timeout_ms. Devolve quantos eventos tratou.
    int poll(int timeout_ms);
    // Executa as acoes que o nucleo gerou fora de on_message (on_frame, on_tick...).
    void run_actions();
    void shutdown();

    Core& core() { return core_; }
    uint32_t client_count() const { return nclients_; }
    uint64_t slow_drops() const { return slow_drops_; }

private:
    struct Out {
        uint8_t data[kMsgMaxSize];
        uint32_t n;
        int fds[kBuffers];
        uint32_t nfds;
    };
    struct Cl {
        bool used;
        bool want_out;
        int fd;
        uint32_t head, count;
        Out q[kOutQueue];
    };

    bool make_out(const Msg& m, Out* o);
    void queue(int c, const Out& o);
    bool flush(int c);
    void set_want_out(int c, bool on);
    void reject(int c, uint32_t code);
    int open_listener(const char* path, uint32_t tag);
    void accept_ctl();
    void accept_input();
    void send_ctl(const Msg& m);
    void sync_timer();
    void on_timer();
    void drop_client(int c);
    void read_client(int c);
    void accept_all();
    void execute(const Action& a);

    Core& core_;
    ActionSink* sink_;
    UidFn uidfn_;
    void* uidctx_;
    ClockFn clock_;
    int ep_, listen_, ctl_listen_, input_listen_, timer_;
    bool timer_on_;
    char path_[108], ctl_path_[108], input_path_[108];
    uint32_t appsd_uid_, inputd_uid_;
    InputHandler* input_;
    uint32_t nclients_;
    uint64_t slow_drops_;
    CtlLogic ctl_;
    Cl cl_[kMaxConns + 2];  // os dois ultimos: canal de controle e canal de entrada
    Action tmp_[kMaxActions];
};
