// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ferramenta app. Por enquanto so: app keygen <arquivo> [--senha-fd N]
#include "keyfile.h"
#include "sysio.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include "monocypher.h"
}

namespace {

int usage() {
    fputs("uso:\n  app keygen <arquivo-da-chave> [--senha-fd N]\n", stderr);
    return 2;
}

bool write_all(int fd, const uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        p += w;
        n -= size_t(w);
    }
    return true;
}

void to_hex(const uint8_t* p, size_t n, char* out) {
    static const char d[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = d[p[i] >> 4];
        out[2 * i + 1] = d[p[i] & 15];
    }
    out[2 * n] = 0;
}

bool parse_fd(const char* s, int* fd) {
    const size_t n = strlen(s);
    if (n == 0 || n > 4) return false;
    int v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + (s[i] - '0');
    }
    *fd = v;
    return true;
}

const char* pass_msg(PassError e) {
    switch (e) {
    case PassError::Empty: return "senha vazia";
    case PassError::TooLong: return "senha longa demais (máximo 1024 bytes)";
    case PassError::NoTerminal: return "sem terminal para pedir a senha (use --senha-fd)";
    case PassError::Interrupted: return "interrompido";
    default: return "falha ao ler a senha";
    }
}

bool get_password(bool use_fd, int fd, uint8_t* pass, size_t cap, size_t* n) {
    PassError e;
    if (use_fd) {
        e = read_password_fd(fd, pass, cap, n);
    } else {
        fputs("Atenção: se você esquecer a senha, a chave está perdida. "
              "Não há recuperação.\n", stderr);
        e = read_password_tty("Senha da chave: ", pass, cap, n);
        if (e == PassError::Ok) {
            uint8_t again[kKeyMaxPassword];
            size_t m = 0;
            e = read_password_tty("Repita a senha: ", again, sizeof again, &m);
            const bool same = (e == PassError::Ok) && m == *n && memcmp(again, pass, m) == 0;
            crypto_wipe(again, sizeof again);
            if (e == PassError::Ok && !same) {
                crypto_wipe(pass, cap);
                *n = 0;
                fputs("as senhas não são iguais\n", stderr);
                return false;
            }
        }
    }
    if (e != PassError::Ok) {
        fprintf(stderr, "%s\n", pass_msg(e));
        return false;
    }
    return true;
}

// Reabre o arquivo e confere que tem exatamente o que gravamos.
bool file_matches(const char* path, const uint8_t* want, size_t n) {
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st;
    bool ok = fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && size_t(st.st_size) == n;
    uint8_t buf[kKeyFileSize];
    size_t got = 0;
    while (ok && got < n) {
        const ssize_t r = read(fd, buf + got, n - got);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) ok = false;
        else got += size_t(r);
    }
    close(fd);
    return ok && memcmp(buf, want, n) == 0;
}

int keygen(int argc, char** argv) {
    if (argc != 3 && argc != 5) return usage();
    const char* path = argv[2];
    bool use_fd = false;
    int pfd = -1;
    if (argc == 5) {
        if (strcmp(argv[3], "--senha-fd") != 0 || !parse_fd(argv[4], &pfd)) return usage();
        use_fd = true;
    }

    char pubpath[4096];
    const size_t pl = strlen(path);
    if (pl == 0 || pl + 5 > sizeof pubpath) {
        fputs("caminho inválido ou longo demais\n", stderr);
        return 1;
    }
    memcpy(pubpath, path, pl);
    memcpy(pubpath + pl, ".pub", 5);

    struct stat st;
    if (lstat(path, &st) == 0 || lstat(pubpath, &st) == 0) {
        fprintf(stderr, "%s ou %s já existe; não vou sobrescrever\n", path, pubpath);
        return 1;
    }

    uint8_t pass[kKeyMaxPassword];
    size_t pn = 0;
    if (!get_password(use_fd, pfd, pass, sizeof pass, &pn)) return 1;
    if (pn < kKeyMinPassword) {
        crypto_wipe(pass, sizeof pass);
        fprintf(stderr, "senha curta demais (mínimo %u bytes)\n", unsigned(kKeyMinPassword));
        return 1;
    }

    uint8_t rnd[72];  // semente 32 + sal 16 + nonce 24
    if (!random_bytes(rnd, sizeof rnd)) {
        crypto_wipe(pass, sizeof pass);
        fputs("o sistema não forneceu bytes aleatórios; nada foi criado\n", stderr);
        return 1;
    }

    fputs("Derivando a chave (Argon2id, 64 MiB)...\n", stderr);
    uint8_t file[kKeyFileSize], pub[32];
    const KeyError ke = keyfile_create(file, pub, rnd, rnd + 32, rnd + 48, pass, pn,
                                       kKeyDefaultMemKiB, kKeyDefaultPasses);
    crypto_wipe(rnd, sizeof rnd);
    crypto_wipe(pass, sizeof pass);
    if (ke != KeyError::Ok) {
        fputs(ke == KeyError::OutOfMemory ? "sem memória para o Argon2 (64 MiB)\n"
                                          : "falha ao criar a chave\n", stderr);
        return 1;
    }

    // Chave: O_EXCL, modo 0600. Se algo falhar antes de conferir, apagamos
    // (ninguem pode ter usado ainda).
    const int kf = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    if (kf < 0) {
        fprintf(stderr, "não consegui criar %s: %s\n", path, strerror(errno));
        return 1;
    }
    bool ok = fchmod(kf, 0600) == 0 && write_all(kf, file, sizeof file) && fsync(kf) == 0;
    if (close(kf) != 0) ok = false;
    if (ok) ok = file_matches(path, file, sizeof file);
    crypto_wipe(file, sizeof file);
    if (!ok) {
        (void)unlink(path);
        fputs("falha ao gravar a chave; o arquivo parcial foi apagado\n", stderr);
        return 1;
    }

    // .pub: hexadecimal de 64 caracteres e '\n'.
    char hex[66];
    to_hex(pub, 32, hex);
    hex[64] = '\n';
    hex[65] = 0;
    const int pf = open(pubpath, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
    bool pub_ok = pf >= 0;
    if (pub_ok) {
        pub_ok = write_all(pf, (const uint8_t*)hex, 65) && fsync(pf) == 0;
        if (close(pf) != 0) pub_ok = false;
        if (!pub_ok) (void)unlink(pubpath);
    }
    if (!pub_ok) {
        fprintf(stderr, "A chave %s foi criada, mas não consegui gravar %s.\n"
                        "A chave NÃO foi apagada. Chave pública: %.64s\n",
                path, pubpath, hex);
        return 1;
    }

    fputs(hex, stdout);
    fflush(stdout);
    fprintf(stderr, "Chave criada: %s (modo 0600)\nChave pública: %s\n"
                    "Senha esquecida = chave perdida, sem recuperação.\n", path, pubpath);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 2 && strcmp(argv[1], "keygen") == 0) return keygen(argc, argv);
    return usage();
}
