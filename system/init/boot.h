// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A sequencia de boot do PID 1: montagens, splash, troca para o rootfs, pastas de
// execucao. Chama o sistema de verdade (mount, chroot), por isso so o QEMU prova; a
// logica que da para testar fica em supervisor.*, prepare.*, cgtree.*, start.* e
// splash_draw.*. Cada passo que falha so registra no log e segue: PID 1 nao pode sair.
#pragma once
#include "splash_draw.h"
#include "supervisor.h"

// Log do init: /dev/kmsg quando abre, senao a saida de erro. Linhas "<6>texto".
class KmsgLog : public SvLog {
public:
    ~KmsgLog() override;
    void open();  // depois de montar o /dev
    int fd() const { return fd_; }
    void line(const char* msg) override;

private:
    int fd_ = -1;
};

// proc, sysfs e devtmpfs (o kernel ja pode ter montado o /dev: EBUSY nao e erro)
void boot_mount_virtual(SvLog& log);
// Desenha a imagem em /dev/fb0; sem fb0, nao faz nada.
void boot_splash(SvLog& log, const SplashImage& img);
// Monta o disco do sistema em /mnt, move proc, sys e dev para la e troca a raiz.
void boot_switch_root(SvLog& log, const char* dev);
// /dev/socket (1777), /tmp (tmpfs 1777) e o cgroup v2 em /sys/fs/cgroup.
void boot_runtime_dirs(SvLog& log);

// O serviceRunner de verdade.
class RealRunner : public ServiceRunner {
public:
    explicit RealRunner(int log_fd) { env_.log_fd = log_fd; }
    bool exists(const char* exe) override;
    StartResult start(const ServiceSpec& spec) override;

private:
    StartEnv env_;
};
