// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "sha256.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void hex(const uint8_t h[32], char out[65]) {
    static const char d[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[2 * i] = d[h[i] >> 4];
        out[2 * i + 1] = d[h[i] & 15];
    }
    out[64] = 0;
}

static void check(const char* name, const uint8_t* data, size_t size, const char* expected) {
    uint8_t h[32];
    char got[65];
    sha256(data, size, h);
    hex(h, got);
    if (strcmp(got, expected) != 0) {
        printf("FALHOU %s\n  esperado %s\n  obtido   %s\n", name, expected, got);
        failures++;
    } else {
        printf("ok %s\n", name);
    }
}

static void check_text(const char* name, const char* text, const char* expected) {
    check(name, (const uint8_t*)text, strlen(text), expected);
}

static void check_pieces() {
    uint8_t data[1000];
    for (int i = 0; i < 1000; i++) data[i] = uint8_t(i * 7 + 3);
    static const size_t sizes[] = {0, 1, 2, 55, 56, 57, 63, 64, 65, 119, 120, 121, 128, 1000};
    static const size_t steps[] = {1, 3, 63, 64, 65};
    int bad = 0;
    for (size_t n : sizes) {
        uint8_t whole[32];
        sha256(data, n, whole);
        for (size_t p : steps) {
            Sha256 c;
            c.init();
            for (size_t i = 0; i < n; i += p) {
                size_t t = (n - i < p) ? (n - i) : p;
                c.update(data + i, t);
            }
            uint8_t parts[32];
            c.finish(parts);
            if (memcmp(whole, parts, 32) != 0) {
                printf("FALHOU pedacos: tamanho %zu, passo %zu\n", n, p);
                bad++;
            }
        }
    }
    if (bad) failures++;
    else printf("ok pedacos == tudo de uma vez\n");
}

int main() {
    check_text("vazio", "",
               "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    check_text("abc", "abc",
               "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    check_text("nist-56", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
               "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");

    static uint8_t million[1000000];
    memset(million, 'a', sizeof million);
    check("milhao-de-a", million, sizeof million,
          "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    check_pieces();

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
