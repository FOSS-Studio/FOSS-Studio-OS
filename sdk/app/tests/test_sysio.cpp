// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "sysio.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int failures = 0;

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static bool all_zero(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i]) return false;
    return true;
}

// Entrega text por um pipe, ja fechado, e le com cap bytes de buffer.
static PassError via_pipe(const char* text, size_t len, uint8_t* buf, size_t cap, size_t* n) {
    int p[2];
    if (pipe(p) != 0) return PassError::ReadFailed;
    if (len) {
        const ssize_t w = write(p[1], text, len);
        (void)w;
    }
    close(p[1]);
    PassError e = read_password_fd(p[0], buf, cap, n);
    close(p[0]);
    return e;
}

int main() {
    // aleatoriedade
    {
        uint8_t a[32] = {0}, b[32] = {0};
        check("random-ok", random_bytes(a, 32) && random_bytes(b, 32));
        check("random-nao-zero", !all_zero(a, 32));
        check("random-diferentes", memcmp(a, b, 32) != 0);
        check("random-zero-bytes", random_bytes(a, 0));
        static uint8_t big[1000];
        check("random-1000", random_bytes(big, sizeof big));
        int zeros = 0;
        for (size_t i = 0; i < sizeof big; i++) zeros += big[i] == 0;
        check("random-1000-nao-degenerado", zeros < 40);  // esperado ~4; 40 e folga enorme
    }

    uint8_t buf[16];
    size_t n = 99;

    // leitura por descritor
    memset(buf, 0xAA, sizeof buf);
    check("lê-linha", via_pipe("senha-teste\n", 12, buf, sizeof buf, &n) == PassError::Ok &&
                          n == 11 && memcmp(buf, "senha-teste", 11) == 0);
    check("sem-newline-no-fim", via_pipe("abc", 3, buf, sizeof buf, &n) == PassError::Ok &&
                                    n == 3 && memcmp(buf, "abc", 3) == 0);
    check("so-a-primeira-linha", via_pipe("um\ndois\n", 8, buf, sizeof buf, &n) == PassError::Ok &&
                                     n == 2 && memcmp(buf, "um", 2) == 0);
    check("espaco-e-preservado", via_pipe(" a b \n", 6, buf, sizeof buf, &n) == PassError::Ok &&
                                     n == 5 && memcmp(buf, " a b ", 5) == 0);
    check("exatamente-cap", via_pipe("0123456789abcdef\n", 17, buf, sizeof buf, &n) ==
                                PassError::Ok && n == 16);

    // falhas: buffer e n zerados
    memset(buf, 0xAA, sizeof buf);
    n = 99;
    check("linha-vazia", via_pipe("\n", 1, buf, sizeof buf, &n) == PassError::Empty);
    check("vazia-zera", n == 0 && all_zero(buf, sizeof buf));
    n = 99;
    check("fim-sem-bytes", via_pipe("", 0, buf, sizeof buf, &n) == PassError::Empty && n == 0);
    memset(buf, 0xAA, sizeof buf);
    n = 99;
    check("longa-demais", via_pipe("0123456789abcdefg\n", 18, buf, sizeof buf, &n) ==
                              PassError::TooLong);
    check("longa-zera", n == 0 && all_zero(buf, sizeof buf));
    n = 99;
    check("descritor-invalido", read_password_fd(-1, buf, sizeof buf, &n) == PassError::ReadFailed &&
                                    n == 0);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
