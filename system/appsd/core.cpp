// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "core.h"

#include <signal.h>

#include <stdio.h>
#include <string.h>

namespace {
bool app_uid(uint32_t uid) { return uid >= kOpenAppUidFirst && uid <= kOpenAppUidLast; }
}  // namespace

AppsCore::AppsCore(CoreEnv& env) : env_(env), n_(0), want_fg_(0) { memset(rec_, 0, sizeof rec_); }

int AppsCore::find(uint32_t uid) const {
    for (uint32_t i = 0; i < n_; i++)
        if (rec_[i].uid == uid) return int(i);
    return -1;
}

AppsCore::Rec* AppsCore::add(uint32_t uid, AppState st, uint8_t declared) {
    if (n_ == kCoreMaxApps) return nullptr;
    Rec& r = rec_[n_++];
    memset(&r, 0, sizeof r);
    r.uid = uid;
    r.state = st;
    r.bg.declared = declared;
    return &r;
}

void AppsCore::remove_at(int i) {
    rec_[i] = rec_[n_ - 1];
    n_--;
    memset(&rec_[n_], 0, sizeof rec_[n_]);
}

AppState AppsCore::state_of(uint32_t uid) const {
    const int i = find(uid);
    return i < 0 ? AppState::None : rec_[i].state;
}

void AppsCore::reply_open(ConnId c, uint32_t uid, uint32_t code) {
    BgMsg r;
    memset(&r, 0, sizeof r);
    r.type = kBgOpenResult;
    r.uid = uid;
    r.code = code;
    env_.send_client(c, r);
}

bool AppsCore::send_state(uint32_t uid, uint32_t state) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = kSpSetState;
    m.uid = uid;
    m.state = state;
    return env_.send_spawnd(m);
}

void AppsCore::client_message(ConnId c, uint32_t peer_uid, const BgMsg& m) {
    const bool is_system = peer_uid < kOpenSystemUidLimit;
    if (m.type == kBgOpen) {
        if (!is_system && !app_uid(peer_uid)) {  // uid de fora de qualquer faixa
            env_.drop_client(c);
            return;
        }
        handle_open(c, peer_uid, m);
        return;
    }
    if (m.type == kBgList) {
        if (!is_system && !app_uid(peer_uid)) {
            env_.drop_client(c);
            return;
        }
        handle_list(c, peer_uid, m);
        return;
    }
    if (m.type == kBgBegin || m.type == kBgEnd) {
        if (!app_uid(peer_uid)) {  // so app tem trabalho em segundo plano
            env_.drop_client(c);
            return;
        }
        handle_bg(c, peer_uid, m);
        return;
    }
    env_.drop_client(c);
}

// LIST: so o launcher e uid de sistema sabem quais apps existem (como no OPEN). Quem nao pode
// perde a conexao: nao ha o que responder sem revelar nada, e um app comum nunca manda LIST.
void AppsCore::handle_list(ConnId c, uint32_t peer_uid, const BgMsg& m) {
    if (peer_uid >= kOpenSystemUidLimit && !env_.is_home(peer_uid)) {
        env_.drop_client(c);
        return;
    }
    BgMsg r;
    memset(&r, 0, sizeof r);
    r.type = kBgListResult;
    uint32_t uid = 0;
    char name[kBgNameField];
    memset(name, 0, sizeof name);
    if (env_.app_next(m.uid, &uid, name, sizeof name) && app_uid(uid) && uid > m.uid) {
        r.uid = uid;
        memcpy(r.name, name, sizeof r.name);
    }
    env_.send_client(c, r);
}

void AppsCore::handle_open(ConnId c, uint32_t peer_uid, const BgMsg& m) {
    AppMeta meta;
    memset(&meta, 0, sizeof meta);
    const bool target_ok = app_uid(m.uid);
    const bool installed = target_ok && env_.app_lookup(m.uid, &meta);
    const OpenCaller caller = open_caller(peer_uid, peer_uid >= kOpenSystemUidLimit && env_.is_home(peer_uid));
    BgMsg reply;
    bool sw = false;
    if (!open_handle(caller, m, installed, plan_.fg_uid(), &reply, &sw)) {
        env_.drop_client(c);
        return;
    }
    if (reply.code != kOpenOk) {
        env_.send_client(c, reply);
        return;
    }
    const int i = find(m.uid);
    if (i >= 0 && rec_[i].state == AppState::Running) {
        want_fg_ = 0;
        if (sw) switch_to(m.uid, false);
        env_.send_client(c, reply);
        return;
    }
    Rec* r = i >= 0 ? &rec_[i] : nullptr;
    if (r == nullptr) {
        r = add(m.uid, AppState::Starting, meta.bg_declared);
        if (r == nullptr) {
            env_.log("appsd: tabela de apps cheia");
            reply_open(c, m.uid, kOpenFailed);
            return;
        }
        SpMsg sp;
        memset(&sp, 0, sizeof sp);
        sp.type = kSpSpawn;
        sp.uid = m.uid;
        if (!env_.send_spawnd(sp)) {
            env_.log("appsd: sem spawnd, app nao criado");
            remove_at(find(m.uid));
            reply_open(c, m.uid, kOpenFailed);
            return;
        }
    }
    if (r->nwait == kCoreWaiters) {
        reply_open(c, m.uid, kOpenFailed);
        return;
    }
    r->waiters[r->nwait++] = c;
    want_fg_ = m.uid;
}

void AppsCore::handle_bg(ConnId c, uint32_t peer_uid, const BgMsg& m) {
    int i = find(peer_uid);
    if (i < 0) {  // processo do app que o appsd nao criou (appsd reiniciado) [?]: adota
        AppMeta meta;
        memset(&meta, 0, sizeof meta);
        env_.app_lookup(peer_uid, &meta);  // nao instalado: declared = 0, o BEGIN volta 1
        if (add(peer_uid, AppState::Running, meta.bg_declared) == nullptr) {
            env_.log("appsd: tabela de apps cheia");
            env_.drop_client(c);
            return;
        }
        i = find(peer_uid);
    }
    BgMsg reply;
    bool has_reply = false;
    if (!bg_handle(&rec_[i].bg, plan_.fg_uid() == peer_uid, m, &reply, &has_reply)) {
        env_.drop_client(c);
        return;
    }
    if (has_reply) env_.send_client(c, reply);
}

void AppsCore::switch_to(uint32_t uid, bool fresh) {
    const uint32_t old = plan_.fg_uid();
    PlanOut out;
    if (!plan_.switch_to(uid, &out)) {
        env_.log("appsd: troca de primeiro plano recusada pelo plano");
        return;
    }
    if (out.n > 0) env_.fg_commands(out);
    if (old != uid) {
        const int oi = old != 0 ? find(old) : -1;
        if (oi >= 0 && rec_[oi].state == AppState::Running) send_state(old, kSpBackground);
    }
    // processo novo (fresh) nasce sem estado definido: sempre diz o estado, mesmo se o uid
    // ja era o do primeiro plano (o app anterior desse uid morreu)
    if (old != uid || fresh) send_state(uid, kSpForeground);
}

void AppsCore::reply_waiters(Rec* r, uint32_t code) {
    for (uint32_t k = 0; k < r->nwait; k++) reply_open(r->waiters[k], r->uid, code);
    r->nwait = 0;
}

void AppsCore::spawn_result(const SpMsg& m) {
    const int i = find(m.uid);
    if (i < 0 || rec_[i].state != AppState::Starting) {
        env_.log("appsd: SPAWN_RESULT de app que nao esta sendo criado");
        return;
    }
    Rec& r = rec_[i];
    if (m.code == kSpOk || m.code == kSpRunning) {  // 4: o processo ja existia
        r.state = AppState::Running;
        const bool go = want_fg_ == m.uid;
        if (go) {
            want_fg_ = 0;
            switch_to(m.uid, true);
        }
        reply_waiters(&r, kOpenOk);
        return;
    }
    char b[96];
    snprintf(b, sizeof b, "appsd: spawnd nao criou o app %u (codigo %u)", unsigned(m.uid), unsigned(m.code));
    env_.log(b);
    if (want_fg_ == m.uid) want_fg_ = 0;
    reply_waiters(&r, kOpenFailed);
    remove_at(i);
}

void describe_exit(uint32_t how, uint32_t value, char* out, size_t cap) {
    if (cap == 0) return;
    if (how == kSpExit) {
        snprintf(out, cap, "saiu com codigo %u", unsigned(value));
        return;
    }
    const char* why = nullptr;
    const char* name = nullptr;
    switch (value) {
        case SIGSYS: name = "SIGSYS"; why = "chamada do sistema fora do filtro de seccomp"; break;
        case SIGKILL: name = "SIGKILL"; why = "kill ou falta de memoria no cgroup"; break;
        case SIGSEGV: name = "SIGSEGV"; why = "acesso invalido a memoria"; break;
        case SIGABRT: name = "SIGABRT"; why = "abortou"; break;
        case SIGBUS: name = "SIGBUS"; why = "acesso invalido a memoria"; break;
        case SIGFPE: name = "SIGFPE"; why = "erro aritmetico"; break;
        case SIGILL: name = "SIGILL"; why = "instrucao ilegal"; break;
        case SIGTERM: name = "SIGTERM"; why = "pediram para terminar"; break;
        default: break;
    }
    if (name) snprintf(out, cap, "morto por %s (%s)", name, why);
    else snprintf(out, cap, "morto pelo sinal %u", unsigned(value));
}

void AppsCore::exited(const SpMsg& m) {
    const int i = find(m.uid);
    if (i < 0) return;
    {
        char why[96], line[160];
        describe_exit(m.how, m.value, why, sizeof why);
        snprintf(line, sizeof line, "appsd: app %u terminou: %s", unsigned(m.uid), why);
        env_.log(line);
    }
    Rec& r = rec_[i];
    if (r.state == AppState::Starting) reply_waiters(&r, kOpenFailed);
    if (want_fg_ == m.uid) want_fg_ = 0;
    remove_at(i);  // trabalho em segundo plano ativo some junto
}

// O spawnd conta, ao conectar, o que ja roda (o appsd reiniciou e nao guardou nada). Cada app
// vivo e conferido no registro: instalado entra como rodando, com o estado que tinha; o que
// nao e reconhecido leva KILL. Um app que o appsd ja conhece (um OPEN em andamento, ou so o
// spawnd que voltou) fica como esta.
void AppsCore::live(const SpMsg& m) {
    if (!app_uid(m.uid)) {
        env_.log("appsd: LIVE de uid fora da faixa de apps, ignorado");
        return;
    }
    if (find(m.uid) >= 0) return;
    AppMeta meta;
    memset(&meta, 0, sizeof meta);
    char line[96];
    if (!env_.app_lookup(m.uid, &meta)) {
        snprintf(line, sizeof line, "appsd: app %u vivo mas nao instalado: morto", unsigned(m.uid));
        env_.log(line);
        SpMsg k;
        memset(&k, 0, sizeof k);
        k.type = kSpKill;
        k.uid = m.uid;
        (void)env_.send_spawnd(k);
        return;
    }
    if (add(m.uid, AppState::Running, meta.bg_declared) == nullptr) {
        env_.log("appsd: tabela de apps cheia, app vivo nao adotado");
        return;
    }
    snprintf(line, sizeof line, "appsd: app %u adotado (%s)", unsigned(m.uid),
             m.state == kSpForeground ? "primeiro plano" : "segundo plano");
    env_.log(line);
    if (m.state == kSpForeground) switch_to(m.uid, false);
}

void AppsCore::spawnd_message(const SpMsg& m) {
    if (m.type == kSpResult) spawn_result(m);
    else if (m.type == kSpExited) exited(m);
    else if (m.type == kSpLive) live(m);
}

void AppsCore::spawnd_connected() { env_.log("appsd: spawnd conectado"); }

void AppsCore::spawnd_lost() {
    env_.log("appsd: spawnd desconectado");
    for (uint32_t i = 0; i < n_;) {
        if (rec_[i].state == AppState::Starting) {
            reply_waiters(&rec_[i], kOpenFailed);
            if (want_fg_ == rec_[i].uid) want_fg_ = 0;
            remove_at(int(i));
        } else {
            i++;
        }
    }
}

void AppsCore::client_gone(ConnId c) {
    for (uint32_t i = 0; i < n_; i++) {
        Rec& r = rec_[i];
        for (uint32_t k = 0; k < r.nwait;) {
            if (r.waiters[k] == c) r.waiters[k] = r.waiters[--r.nwait];
            else k++;
        }
    }
}

void AppsCore::window_new(uint32_t win, uint32_t uid) {
    PlanOut out;
    if (!plan_.window_new(win, uid, &out)) {
        env_.log("appsd: WINDOW_NEW recusado pelo plano");
        return;
    }
    if (out.n > 0) env_.fg_commands(out);
}

void AppsCore::window_gone(uint32_t win) { plan_.window_gone(win); }

void AppsCore::dds_lost() { plan_.clear_windows(); }
