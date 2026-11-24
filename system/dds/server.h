// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Camada de sistema do DDS: epoll, sockets SEQPACKET, SO_PEERCRED, SCM_RIGHTS.
// Liga o Core (orientado a eventos) ao mundo real. Fatia 3a.
#pragma once
#include "core.h"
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

class Server {
public:
    Server(Core& core, ActionSink* sink);
    ~Server();

    void set_uid_fn(UidFn f, void* ctx) { uidfn_ = f; uidctx_ = ctx; }
    void set_clock(ClockFn f) { clock_ = f; }

    bool listen_on(const char* path);  // modo 0666; identidade vem do SO_PEERCRED
    void close_listener();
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
    void drop_client(int c);
    void read_client(int c);
    void accept_all();
    void execute(const Action& a);

    Core& core_;
    ActionSink* sink_;
    UidFn uidfn_;
    void* uidctx_;
    ClockFn clock_;
    int ep_, listen_;
    char path_[108];
    uint32_t nclients_;
    uint64_t slow_drops_;
    Cl cl_[kMaxConns];
    Action tmp_[kMaxActions];
};
