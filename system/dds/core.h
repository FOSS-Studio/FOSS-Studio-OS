// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Nucleo do DDS, orientado a eventos (docs/protocolo-dds.md). Sem sockets.
// Fatia 3b: alem de sessoes, cotas, janelas, buffers, snapshot de fundo e cota
// de memoria, guarda a pendencia de REQUEST_FRAME (FRAME so para quem pediu) e
// avisa o appsd. O prazo de resposta (5 s aviso, 15 s desconexao) so vale depois
// de FOREGROUND, onde o app e obrigado a responder; FRAME nao liga prazo.
// O chamador entrega eventos e le/limpa a fila de acoes depois de cada chamada.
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
constexpr uint64_t kDefaultUidQuota = 48ull << 20;
// Sem teto global por padrao [D]: Android e iOS nao tem cota global fixa; reagem
// a pressao de memoria (lmkd/jetsam). Essa reacao (PSI -> appsd) ainda nao existe;
// ate la o pior caso e kAppSlots x cota por uid. CoreConfig::global_quota ainda vale.
constexpr uint64_t kNoGlobalQuota = ~0ull;
constexpr uint64_t kWarnNs = 5000000000ull, kKillNs = 15000000000ull;

enum ErrCode : uint32_t {
    kErrInvalid = 1, kErrState, kErrFds, kErrSize, kErrWindowExists, kErrNotYours,
    kErrQuota, kErrVersion, kErrTxnTooBig,
};

enum class CState : uint8_t { Free = 0, Connected, Active, Closing };
enum class ConnectResult : uint8_t { Ok, NoSlot, UidLimit, BadUid };
// SnapshotCopy: handles[0] = origem (buffer exibido), handles[1] = destino.
// Unresponsive: aviso ao appsd (client, win).
// SnapshotReady: a copia pedida por SnapshotCopy terminou (client = dono, win).
enum class ActionKind : uint8_t {
    Send, Close, WindowCreated, WindowDestroyed, Apply, SnapshotCopy, Unresponsive, SnapshotReady,
};
enum BufOwner : uint8_t { kOwnApp = 0, kOwnPending = 1, kOwnShown = 2 };
enum WState : uint8_t { kWinLive = 0, kWinReclaiming = 1, kWinReclaimed = 2 };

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
    uint32_t group;
    Msg msg;
    uint64_t handles[kBuffers];
};

// Cota padrao por uid: 4 telas cheias (3 buffers + 1 de snapshot ou troca de
// tamanho) mais 10% de folga, com piso de kDefaultUidQuota. [D] decisao do Root;
// os numeros nao vem de Android nem de iOS (nao achei fonte), vem da tela.
inline uint64_t core_default_uid_quota(uint32_t w, uint32_t h) {
    const uint64_t cw = w > 16384 ? 16384 : w, ch = h > 16384 ? 16384 : h;  // evita estouro
    const uint64_t q = cw * ch * 4 * 44 / 10;  // 4 telas x 1,10
    return q > kDefaultUidQuota ? q : kDefaultUidQuota;
}

struct CoreConfig {
    uint32_t screen_w, screen_h, refresh_mhz;
    uint64_t uid_quota = 0;     // 0 = padrao (core_default_uid_quota da tela, piso 48 MB)
    uint64_t global_quota = 0;  // 0 = sem teto global (kNoGlobalQuota)
    uint32_t nav_h = 0;         // faixa da barra de navegacao, fora da tela dos demais (0 = sem barra)
};

// Faixa de empilhamento que o DDS informa (WELCOME) e a cena usa para uma janela do uid.
uint32_t core_band_for(uint32_t uid);

size_t core_rule_count();
uint32_t core_rule_type(size_t i);
bool core_has_rule(uint32_t type);

class Core {
public:
    Core(const CoreConfig& cfg, BufferAllocator* alloc);

    ConnectResult on_connect(uint32_t uid, uint64_t now_ns, int* client);
    void on_message(int client, const Msg& m, uint64_t now_ns);
    void on_disconnect(int client);

    // Compositor: o pendente virou o exibido. false se nao havia (ou janela nao esta viva).
    bool on_present(uint32_t win);
    // appsd (canal de controle): janela foi para o fundo / voltou.
    bool on_background(uint32_t win);
    bool on_foreground(uint32_t win, uint64_t now_ns);
    // Compositor: terminou a copia pedida por SnapshotCopy.
    bool on_snapshot_done(uint32_t win, uint64_t now_ns);
    // Envia FRAME ao dono da janela (viva). Nao liga prazo de resposta.
    bool on_frame(uint32_t win, uint32_t seq, uint64_t target_ns, uint64_t now_ns);
    // Tique de vsync: FRAME para toda janela viva que pediu REQUEST_FRAME desde o
    // ultimo tique (o pedido vale por um quadro). Devolve quantos FRAME saiu.
    uint32_t on_vsync(uint64_t target_ns, uint64_t now_ns);
    // Confere os prazos (aviso em 5 s, desconexao em 15 s).
    void on_tick(uint64_t now_ns);
    // true se ha pedido de FRAME ou prazo correndo: o servidor so mantem o
    // temporizador armado enquanto isso for verdade (bateria).
    bool needs_tick() const;
    uint32_t refresh_mhz() const { return cfg_.refresh_mhz; }
    // Janelas existentes (para o WINDOW_NEW que o appsd recebe ao conectar).
    uint32_t list_windows(uint32_t ids[], uint32_t uids[], uint32_t cap) const;
    // Entrega m (TOUCH ou KEY) ao dono da janela, qualquer que seja o estado dela, desde que o
    // dono esteja ativo. Devolve o cliente, ou -1 (janela sumiu, dono caiu). Nao liga prazo.
    int deliver(uint32_t win, const Msg& m);
    // Cliente dono da janela (-1 se nao existe) e o estado dela (wstate_of).
    int client_of(uint32_t win) const;
    // Pressao de memoria: avisa o cliente (TRIM).
    void on_trim(int client);
    // Teclado na tela (ADR-0003). text_wanted: a janela viva tem um campo de texto em foco.
    bool text_wanted(uint32_t win) const;
    uint32_t uid_of(uint32_t win) const;           // 0 se nao existe
    void set_text_target(uint32_t win) { text_target_ = win; }  // quem recebe o TEXT_INPUT
    int keyboard_client() const;                   // conexao ativa do uid do teclado, ou -1
    uint32_t keyboard_epoch() const { return kbd_epoch_; }  // muda a cada HELLO do teclado
    void send(int client, const Msg& m);           // para um cliente ativo
    void set_back_target(uint32_t win) { back_target_ = win; }  // quem recebe o Voltar
    uint32_t nav_h() const { return cfg_.nav_h; }

    size_t action_count() const { return nq_; }
    const Action& action(size_t i) const { return q_[i]; }
    void clear_actions() { nq_ = 0; }
    bool overflowed() const { return overflow_; }

    CState state(int client) const;
    uint32_t conn_count() const { return nconns_; }
    uint32_t window_count(uint32_t uid) const;
    uint32_t total_windows() const;
    uint32_t retired_count() const;
    uint32_t live_handles() const;  // buffers + aposentados + snapshots vivos
    uint64_t uid_mem(uint32_t uid) const;
    uint64_t total_mem() const;
    int wstate_of(uint32_t win) const;  // -1 se nao existe
    // Para o compositor: o buffer exibido (0 se nao ha), o snapshot (0 se nao ha) e o tamanho
    // dos buffers da janela. false se a janela nao existe.
    uint64_t shown_handle(uint32_t win) const;
    uint64_t snapshot_handle(uint32_t win) const;
    uint64_t retired_handle(uint32_t win) const;  // o buffer do tamanho antigo, ate o primeiro quadro novo
    bool geometry_of(uint32_t win, uint32_t* w, uint32_t* h, uint32_t* stride) const;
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
        uint64_t buf_bytes;
        uint64_t hnd[kBuffers];
        uint8_t owner[kBuffers];
        int8_t pending, shown;
        uint64_t retired, retired_bytes;
        uint8_t wstate;
        bool fg_pending;
        bool frame_req;  // REQUEST_FRAME pendente (so em janela viva)
        bool text;       // TEXT_FOCUS ligado
        uint64_t snap, snap_bytes;
        bool dl_on, dl_warned;
        uint64_t dl_start;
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
    void drop_buffers(Win& w);
    uint64_t win_mem(const Win& w) const;
    bool fits(uint32_t uid, uint64_t extra, uint64_t freed) const;
    bool foreground_locked(int wi, uint64_t now);
    void send_buffers(const Win& w);
    void send_released(const Win& w, uint32_t gen, uint32_t buf);
    void send_reclaimed(const Win& w);
    void do_commit(int c, int wi, const Msg& m, uint32_t group);

    CoreConfig cfg_;
    BufferAllocator* alloc_;
    Slot slots_[kMaxConns];
    Win wins_[kMaxWindows];
    uint32_t nconns_;
    uint32_t next_win_, next_group_, frame_seq_;
    uint32_t text_target_ = 0, kbd_epoch_ = 0, back_target_ = 0;
    Action q_[kMaxActions];
    size_t nq_;
    bool overflow_;
    uint64_t uidq_, globq_;
};
