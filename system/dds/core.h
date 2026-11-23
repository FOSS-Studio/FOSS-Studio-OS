// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Nucleo do DDS, orientado a eventos (docs/protocolo-dds.md). Sem sockets.
// Fatia 2b1: sessoes, cotas, janelas, buffers (via BufferAllocator), geracao,
// posse, mailbox e transacoes. O chamador entrega eventos e le/limpa a fila
// de acoes depois de cada chamada.
#pragma once
#include "msg.h"

constexpr uint32_t kMaxConns = 48, kSystemSlots = 16, kAppSlots = 32;
constexpr uint32_t kSystemUidLimit = 10000, kAppUidMax = 19999;
constexpr uint32_t kConnsPerAppUid = 1, kConnsPerSystemUid = 4;
constexpr uint32_t kMaxWindows = kMaxConns * kMaxWindowsPerUid;
constexpr uint32_t kTxnMax = 16;
constexpr uint32_t kAppRate = 1000, kAppBurst = 200;
constexpr uint32_t kSystemRate = 4000, kSystemBurst = 800;
constexpr uint32_t kMaxActions = 256;
constexpr uint32_t kProtocolVersion = 2;
constexpr uint32_t kBuffers = 3;

enum ErrCode : uint32_t {
    kErrInvalid = 1, kErrState, kErrFds, kErrSize, kErrWindowExists, kErrNotYours,
    kErrQuota, kErrVersion, kErrTxnTooBig,
};

enum class CState : uint8_t { Free = 0, Connected, Active, Closing };
enum class ConnectResult : uint8_t { Ok, NoSlot, UidLimit, BadUid };
enum class ActionKind : uint8_t { Send, Close, WindowCreated, WindowDestroyed, Apply };
enum BufOwner : uint8_t { kOwnApp = 0, kOwnPending = 1, kOwnShown = 2 };

// Memoria dos buffers. Producao: memfd com selos. Testes: contador em memoria.
class BufferAllocator {
public:
    virtual ~BufferAllocator() {}
    virtual uint64_t alloc(uint64_t bytes) = 0;  // handle != 0, ou 0 se falhar
    virtual void release(uint64_t handle) = 0;
};

struct Action {
    ActionKind kind;
    int32_t client;
    uint32_t uid;
    uint32_t win;
    uint32_t group;           // Apply: 0 = fora de transacao; igual = mesmo quadro
    Msg msg;
    uint64_t handles[kBuffers];  // Send de WINDOW_BUFFERS: os 3 handles (viram fds)
};

struct CoreConfig {
    uint32_t screen_w, screen_h, refresh_mhz;
};

size_t core_rule_count();
uint32_t core_rule_type(size_t i);
bool core_has_rule(uint32_t type);

class Core {
public:
    Core(const CoreConfig& cfg, BufferAllocator* alloc);

    ConnectResult on_connect(uint32_t uid, uint64_t now_ns, int* client);
    void on_message(int client, const Msg& m, uint64_t now_ns);
    void on_disconnect(int client);
    // O compositor exibiu a janela: o pendente vira o exibido. false se nao havia pendente.
    bool on_present(uint32_t win);

    size_t action_count() const { return nq_; }
    const Action& action(size_t i) const { return q_[i]; }
    void clear_actions() { nq_ = 0; }
    bool overflowed() const { return overflow_; }

    CState state(int client) const;
    uint32_t conn_count() const { return nconns_; }
    uint32_t window_count(uint32_t uid) const;
    uint32_t total_windows() const;
    uint32_t retired_count() const;
    bool win_state(uint32_t win, uint32_t* gen, int* pending, int* shown, uint8_t owner[kBuffers]) const;
    bool check_invariants() const;

private:
    struct Slot {
        CState st;
        uint32_t uid;
        uint64_t tokens_milli;
        uint64_t last_ns;
        bool in_txn;
        uint32_t txn_n;
        Msg txn[kTxnMax];
    };
    struct Win {
        bool used;
        uint32_t id;
        int32_t client;
        uint32_t uid;
        uint32_t w, h;
        uint32_t gen;
        uint32_t stride;
        uint64_t hnd[kBuffers];
        uint8_t owner[kBuffers];
        int8_t pending, shown;
        uint64_t retired;  // buffer exibido da geracao anterior, ate o primeiro quadro novo
    };

    void push(const Action& a);
    void fail(int c, uint32_t code);
    void apply(int c, const Msg& m, uint32_t group);
    bool take_token(Slot& s, uint64_t now);
    int find_win(int client, uint32_t id) const;
    int find_by_id(uint32_t id) const;
    bool alloc_set(uint32_t width, uint32_t height, uint64_t out[kBuffers], uint32_t* stride);
    void free_win(Win& w);
    void retire_old(Win& w);
    void send_buffers(const Win& w);
    void send_released(const Win& w, uint32_t gen, uint32_t buf);
    void do_commit(int c, int wi, const Msg& m, uint32_t group);

    CoreConfig cfg_;
    BufferAllocator* alloc_;
    Slot slots_[kMaxConns];
    Win wins_[kMaxWindows];
    uint32_t nconns_;
    uint32_t next_win_, next_group_;
    Action q_[kMaxActions];
    size_t nq_;
    bool overflow_;
};
