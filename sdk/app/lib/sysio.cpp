// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "sysio.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <string.h>
#include <sys/syscall.h>
#include <termios.h>
#include <unistd.h>

extern "C" {
#include "monocypher.h"
}

namespace {

// A syscall direta: o bionic so declara getrandom() a partir da API 28 e o Termux compila com API menor.
ssize_t getrandom(void* buf, size_t n, unsigned flags) { return syscall(SYS_getrandom, buf, n, flags); }

volatile sig_atomic_t g_signalled = 0;

void on_signal(int) { g_signalled = 1; }

PassError fail(PassError e, uint8_t* buf, size_t cap, size_t* n) {
    crypto_wipe(buf, cap);
    *n = 0;
    return e;
}

PassError read_line(int fd, uint8_t* buf, size_t cap, size_t* n) {
    size_t len = 0;
    for (;;) {
        uint8_t c;
        const ssize_t r = read(fd, &c, 1);
        if (r < 0) {
            if (errno == EINTR) {
                if (g_signalled) return fail(PassError::Interrupted, buf, cap, n);
                continue;
            }
            return fail(PassError::ReadFailed, buf, cap, n);
        }
        if (r == 0 || c == '\n') break;
        if (len == cap) return fail(PassError::TooLong, buf, cap, n);
        buf[len++] = c;
    }
    if (len == 0) return fail(PassError::Empty, buf, cap, n);
    *n = len;
    return PassError::Ok;
}

}  // namespace

bool random_bytes(uint8_t* buf, size_t n) {
    size_t done = 0;
    while (done < n) {
        const ssize_t r = getrandom(buf + done, n - done, 0);
        if (r < 0) {
            if (errno == EINTR) continue;
            crypto_wipe(buf, n);
            return false;
        }
        if (r == 0) {
            crypto_wipe(buf, n);
            return false;
        }
        done += size_t(r);
    }
    return true;
}

PassError read_password_fd(int fd, uint8_t* buf, size_t cap, size_t* n) {
    g_signalled = 0;
    return read_line(fd, buf, cap, n);
}

PassError read_password_tty(const char* prompt, uint8_t* buf, size_t cap, size_t* n) {
    *n = 0;
    const int fd = open("/dev/tty", O_RDWR | O_NOCTTY);
    if (fd < 0) return PassError::NoTerminal;
    termios old;
    if (tcgetattr(fd, &old) != 0) {
        close(fd);
        return PassError::NoTerminal;
    }
    termios quiet = old;
    quiet.c_lflag &= ~tcflag_t(ECHO);

    // Sem SA_RESTART: o read() volta com EINTR e a gente restaura o terminal.
    struct sigaction sa, o_int, o_term, o_hup;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigemptyset(&sa.sa_mask);
    g_signalled = 0;
    sigaction(SIGINT, &sa, &o_int);
    sigaction(SIGTERM, &sa, &o_term);
    sigaction(SIGHUP, &sa, &o_hup);

    if (prompt) {
        const ssize_t w = write(fd, prompt, strlen(prompt));
        (void)w;
    }
    PassError r = PassError::NoTerminal;
    if (tcsetattr(fd, TCSAFLUSH, &quiet) == 0) {
        r = read_line(fd, buf, cap, n);
        tcsetattr(fd, TCSAFLUSH, &old);
        const ssize_t w = write(fd, "\n", 1);
        (void)w;
    }
    sigaction(SIGINT, &o_int, nullptr);
    sigaction(SIGTERM, &o_term, nullptr);
    sigaction(SIGHUP, &o_hup, nullptr);
    close(fd);
    if (g_signalled && r == PassError::Ok) r = fail(PassError::Interrupted, buf, cap, n);
    return r;
}
