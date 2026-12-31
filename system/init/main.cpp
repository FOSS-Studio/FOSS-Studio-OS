// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// init: PID 1. Boot (boot.h), leitura de etc/uids e etc/services, preparo (prepare.h) e
// o laco do supervisor (supervisor.h). Nunca sai: se sair o kernel entra em panico.
#include "boot.h"
#include "datadisk.h"
#include "initfs.h"
#include "prepare.h"
#include "splash_data.h"
#include "tables.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

namespace {

int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

}  // namespace

int main() {
    if (getpid() != 1) {  // em outro lugar isto montaria coisas no sistema de quem rodou
        fprintf(stderr, "init: so roda como PID 1\n");
        return 2;
    }
    umask(0);
    KmsgLog log;
    boot_mount_virtual(log);
    log.open();
    log.line("init: iniciando");
    boot_splash(log, splash_image());
    Disks disks;
    disks_find("/sys/block", &disks);
    boot_switch_root(log, disks.system[0] ? disks.system : "/dev/vda");
    boot_runtime_dirs(log);
    umask(022);
    RealDataOps data;
    data_setup(data, disks, log);  // antes dos servicos: o own= deles entrega pastas de /data
    data_seed_system_apps("/", true, log);

    static ServiceTable table;
    tables_load("/etc/uids", "/etc/services", &table, log);

    RealRunner runner(log.fd());
    RealInitFs fs;
    prepare_services(fs, table, runner, "/sys/fs/cgroup", log);

    sigset_t chld;
    sigemptyset(&chld);
    sigaddset(&chld, SIGCHLD);
    sigprocmask(SIG_BLOCK, &chld, nullptr);

    Supervisor sv(table, runner, log);
    for (;;) {
        int status;
        pid_t pid;
        while ((pid = waitpid(-1, &status, WNOHANG)) > 0) sv.on_exit(pid, status, now_ms());  // orfaos: so recolhe
        sv.tick(now_ms());
        int64_t wait = sv.next_due_ms(now_ms());
        if (wait < 0 || wait > 1000) wait = 1000;  // o sinal acorda antes; o teto cobre perda
        struct timespec ts = {time_t(wait / 1000), long(wait % 1000) * 1000000};
        sigtimedwait(&chld, nullptr, &ts);
    }
}
