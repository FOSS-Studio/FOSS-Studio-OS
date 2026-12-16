// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O inputd (docs/inputd.md): le os dispositivos de entrada do kernel (/dev/input/event*), traduz com
// o Tracker e manda toques e teclas ao DDS pelo canal dds-input (uid 1001). Um processo, um epoll.
//
// Regras [P]:
//  - Acha os dispositivos ao subir e a cada rescan_ms (hotplug sem uevent); so abre o que e toque
//    ou teclado, e so le (nunca EVIOCGRAB).
//  - Sem DDS, os eventos se perdem; ao conectar, os rastreadores esquecem o que estava em curso.
//  - MOVE e repeticao de tecla que nao cabem no socket se perdem; qualquer outro evento perdido
//    derruba a conexao e o inputd reconecta (o DDS cancela os toques e ele recomeca limpo).
//  - Dispositivo que some (ENODEV) cancela os dedos dele.
#pragma once
#include "evtrack.h"

#include <signal.h>
#include <stdint.h>

struct InputdConfig {
    const char* dev_dir = "/dev/input";
    const char* socket = "/dev/socket/dds-input";
    int rescan_ms = 2000;
    int reconnect_ms = 1000;
    int log_fd = 2;
};

constexpr uint32_t kMaxDevices = 16;

class Inputd : public TouchSink {
public:
    explicit Inputd(const InputdConfig& cfg);
    ~Inputd();
    Inputd(const Inputd&) = delete;
    Inputd& operator=(const Inputd&) = delete;

    bool start();  // cria o epoll, abre os dispositivos e tenta conectar
    // Um turno: espera no maximo max_wait_ms (-1 = o que os prazos pedirem), le o que chegou, reconecta e
    // reabre quando e hora. Devolve quantos eventos de fd tratou.
    int step(int max_wait_ms);

    // Fonte de eventos ja aberta (o scan usa isto; os testes passam um pipe). Assume a posse de fd.
    // mono_time: o kernel carimba com CLOCK_MONOTONIC (senao o inputd carimba na leitura).
    bool add_device(int fd, const DevCaps& caps, const char* name, bool mono_time);
    // DDS ja conectado por outro caminho (teste): assume a posse de fd.
    bool adopt_dds(int fd);
    void scan();  // abre o que falta em dev_dir

    bool dds_connected() const { return dds_ >= 0; }
    uint32_t device_count() const;
    uint64_t sent() const { return sent_; }
    uint64_t lost() const { return lost_; }       // MOVE e repeticoes que nao couberam
    uint64_t resets() const { return resets_; }   // conexoes derrubadas por perda de evento
    uint32_t active_touches() const;

    // TouchSink
    void touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t_ns) override;
    void key(uint32_t code, uint32_t state, uint64_t t_ns) override;

private:
    struct Dev {
        bool used;
        bool mono;
        int fd;
        char name[128];
        Tracker* tr;
    };
    void log(const char* msg);
    bool try_connect();
    void drop_dds(const char* why);
    bool send_in(const struct Msg& m, bool droppable);
    void read_dev(uint32_t i);
    void remove_dev(uint32_t i, const char* why);
    bool open_node(const char* path, const char* name);
    void ignore(const char* name);
    bool is_ignored(const char* name) const;
    uint64_t now_ns() const;

    InputdConfig cfg_;
    int ep_, dds_;
    Dev dev_[kMaxDevices];
    IdPool pool_;
    uint64_t sent_, lost_, resets_;
    int64_t next_scan_ms_, next_connect_ms_;
    char refused_[kMaxDevices * 4][32];  // nos que nao abriram (so o primeiro erro vai para o log)
    uint32_t nrefused_;
    char ignored_[kMaxDevices * 8][32];  // nos que abriram e nao sao toque nem teclado: nao se tenta de novo
    uint32_t nignored_;
};

// inputd [<dir_de_dispositivos> [<socket_do_dds>]]. false se vier argumento vazio ou demais.
bool inputd_parse_args(int argc, char** argv, InputdConfig* cfg);
// Sobe e atende ate *stop ficar diferente de zero. 0 = parada normal; 1 = nao subiu.
int inputd_run(const InputdConfig& cfg, const volatile sig_atomic_t* stop);
