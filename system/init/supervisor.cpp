// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "supervisor.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>

Supervisor::Supervisor(const ServiceTable& table, ServiceRunner& runner, SvLog& log)
    : table_(table), runner_(runner), log_(log) {
    memset(e_, 0, sizeof e_);
    for (size_t i = 0; i < table_.n; i++) {
        e_[i].state = SvState::Waiting;
        e_[i].last_start = -1;
        e_[i].due = 0;
    }
}

void Supervisor::tick(int64_t now) {
    char m[384];
    for (size_t i = 0; i < table_.n; i++) {
        SvEntry& e = e_[i];
        const ServiceSpec& s = table_.s[i];
        if (e.state != SvState::Waiting || now < e.due) continue;
        if (first_ && !runner_.exists(s.argv[0])) {
            e.state = SvState::Skipped;
            snprintf(m, sizeof m, "init: %s: pulado, %s nao existe", s.name, s.argv[0]);
            log_.line(m);
            continue;
        }
        const StartResult r = runner_.start(s);
        if (r.ok) {
            e.state = SvState::Running;
            e.pid = r.pid;
            e.last_start = now;
            e.starts++;
            snprintf(m, sizeof m, "init: %s: iniciado (pid %d)", s.name, int(r.pid));
        } else {
            e.due = now + kRestartDelayMs;
            snprintf(m, sizeof m, "init: %s: erro ao iniciar (passo %d, %s), nova tentativa em %d s", s.name, int(r.step),
                     strerror(r.err), int(kRestartDelayMs / 1000));
        }
        log_.line(m);
    }
    first_ = false;
}

bool Supervisor::on_exit(pid_t pid, int status, int64_t now) {
    if (pid <= 1) return false;
    for (size_t i = 0; i < table_.n; i++) {
        SvEntry& e = e_[i];
        if (e.state != SvState::Running || e.pid != pid) continue;
        char m[256];
        if (WIFEXITED(status)) snprintf(m, sizeof m, "init: %s: saiu com codigo %d", table_.s[i].name, WEXITSTATUS(status));
        else if (WIFSIGNALED(status)) snprintf(m, sizeof m, "init: %s: morto pelo sinal %d", table_.s[i].name, WTERMSIG(status));
        else snprintf(m, sizeof m, "init: %s: terminou (status %d)", table_.s[i].name, status);
        log_.line(m);
        e.state = SvState::Waiting;
        e.pid = 0;
        const int64_t at = e.last_start + kRestartDelayMs;
        e.due = at > now ? at : now;
        return true;
    }
    return false;
}

int64_t Supervisor::next_due_ms(int64_t now) const {
    int64_t best = -1;
    for (size_t i = 0; i < table_.n; i++) {
        if (e_[i].state != SvState::Waiting) continue;
        const int64_t d = e_[i].due > now ? e_[i].due - now : 0;
        if (best < 0 || d < best) best = d;
    }
    return best;
}

size_t Supervisor::running() const {
    size_t n = 0;
    for (size_t i = 0; i < table_.n; i++)
        if (e_[i].state == SvState::Running) n++;
    return n;
}
