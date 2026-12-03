// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Tabela de uids de sistema (uidtab.h) e o arquivo etc/uids do repositorio.
#include "core.h"
#include "server.h"
#include "uidtab.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x6A09E667F3BCC909ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static UidTable T;
static UidTabError parse(const char* s, size_t* bad = nullptr) {
    return uid_table_parse(s, strlen(s), &T, bad);
}

static bool consistent(const UidTable& t) {
    if (t.n > kUidTabMaxEntries) return false;
    for (size_t i = 0; i < t.n; i++) {
        const uint32_t u = t.e[i].uid;
        if (!(u == 0 || (u >= kUidSystemFirst && u <= kUidSystemLast))) return false;
        if (strlen(t.e[i].name) == 0 || strlen(t.e[i].name) > kUidTabNameMax) return false;
        for (size_t j = i + 1; j < t.n; j++)
            if (u == t.e[j].uid || strcmp(t.e[i].name, t.e[j].name) == 0) return false;
    }
    return true;
}

int main() {
    uint32_t u = 99;

    check("vazio-e-valido", parse("") == UidTabError::Ok && T.n == 0);
    check("so-comentarios", parse("# nada\n\n   \n\t# outro\n") == UidTabError::Ok && T.n == 0);
    check("uma-entrada", parse("dds 1000\n") == UidTabError::Ok && T.n == 1 && uid_table_get(T, "dds", &u) && u == 1000);
    check("sem-newline-final", parse("dds 1000") == UidTabError::Ok && T.n == 1);
    check("crlf", parse("dds 1000\r\nappsd 1002\r\n") == UidTabError::Ok && T.n == 2 && uid_table_get(T, "appsd", &u) && u == 1002);
    check("tab-e-espacos", parse("  dds\t \t1000   \n") == UidTabError::Ok && T.n == 1);
    check("comentario-na-linha", parse("dds 1000 # compositor\n") == UidTabError::Ok && T.n == 1);
    check("uid-0", parse("init 0\n") == UidTabError::Ok && uid_table_get(T, "init", &u) && u == 0);
    check("limites-1000-e-1999", parse("a 1000\nb 1999\n") == UidTabError::Ok && T.n == 2);
    check("nome-com-hifen-e-digitos", parse("installd-child 1004\nx_9 1005\n") == UidTabError::Ok && T.n == 2);
    check("nome-31-letras", parse("abcdefghijklmnopqrstuvwxyzabcde 1000\n") == UidTabError::Ok && T.n == 1);
    check("nao-achado", uid_table_get(T, "nao-existe", &u) == false);

    size_t bad = 0;
    check("uid-999-recusado", parse("a 999\n") == UidTabError::BadUid);
    check("uid-2000-recusado", parse("a 2000\n") == UidTabError::BadUid);
    check("uid-9999-recusado-reservado", parse("a 9999\n") == UidTabError::BadUid);
    check("uid-10000-recusado-e-de-app", parse("a 10000\n") == UidTabError::BadUid);
    check("uid-zero-a-esquerda", parse("a 01000\n") == UidTabError::BadUid && parse("a 00\n") == UidTabError::BadUid);
    check("uid-negativo", parse("a -1\n") == UidTabError::BadUid);
    check("uid-nao-numerico", parse("a 10x0\n") == UidTabError::BadUid && parse("a 0x3e8\n") == UidTabError::BadUid);
    check("uid-enorme", parse("a 4294967296\n") == UidTabError::BadUid && parse("a 99999999999999999999\n") == UidTabError::BadUid);
    check("nome-maiuscula", parse("Dds 1000\n") == UidTabError::BadName);
    check("nome-comeca-com-digito", parse("9dds 1000\n") == UidTabError::BadName);
    check("nome-com-ponto", parse("dds.x 1000\n") == UidTabError::BadName);
    check("nome-32-letras", parse("abcdefghijklmnopqrstuvwxyzabcdef 1000\n") == UidTabError::BadName);
    check("nome-sem-uid", parse("dds\n") == UidTabError::BadLine);
    check("campo-a-mais", parse("dds 1000 extra\n") == UidTabError::BadLine);
    check("dois-pontos-no-lugar", parse("dds:1000\n") == UidTabError::BadLine);  // um campo so
    check("nul-no-texto", uid_table_parse("dds 1000\n\0x", 11, &T, &bad) == UidTabError::BadLine && T.n == 0);
    check("nome-repetido", parse("dds 1000\ndds 1001\n", &bad) == UidTabError::DupName && bad == 2 && T.n == 0);
    check("uid-repetido", parse("a 1000\nb 1000\n", &bad) == UidTabError::DupUid && bad == 2);
    check("linha-do-erro", parse("# c\n\ndds 1000\nruim\n", &bad) == UidTabError::BadLine && bad == 4);
    check("falha-nao-deixa-lixo", T.n == 0);

    {
        char big[kUidTabMaxEntries * 16 + 64];
        size_t o = 0;
        for (size_t i = 0; i <= kUidTabMaxEntries; i++)
            o += size_t(snprintf(big + o, sizeof big - o, "n%zu %zu\n", i, 1000 + i));
        check("entradas-demais", uid_table_parse(big, o, &T, &bad) == UidTabError::TooMany && bad == kUidTabMaxEntries + 1);
        o = 0;
        for (size_t i = 0; i < kUidTabMaxEntries; i++)
            o += size_t(snprintf(big + o, sizeof big - o, "n%zu %zu\n", i, 1000 + i));
        check("64-entradas-cabem", uid_table_parse(big, o, &T, &bad) == UidTabError::Ok && T.n == kUidTabMaxEntries);
        static char huge[kUidTabFileMax + 2];
        memset(huge, '#', sizeof huge);
        check("arquivo-grande", uid_table_parse(huge, kUidTabFileMax + 1, &T, &bad) == UidTabError::TooBig);
        check("arquivo-no-limite", uid_table_parse(huge, kUidTabFileMax, &T, &bad) == UidTabError::Ok);
    }

    check("arquivo-inexistente", uid_table_load("/nao/existe/uids", &T, &bad) == UidTabError::Io && T.n == 0);
    check("mensagens-de-erro", strlen(uid_table_error_str(UidTabError::DupUid)) > 3);

    // fuzzer: nunca quebra; o que for aceito e coerente
    {
        const char alphabet[] = "abcdefghijklmnopqrstuvwxyz0123456789 \t\r\n#-_:xX";
        bool ok = true;
        size_t accepted = 0, nonempty = 0;
        for (int i = 0; i < 200000; i++) {
            char b[200];
            size_t n = rnd() % sizeof b;
            const bool seeded = rnd() % 2;
            for (size_t k = 0; k < n; k++) b[k] = alphabet[rnd() % (sizeof alphabet - 1)];
            if (seeded) {  // linhas quase validas
                n = 0;
                const int lines = int(rnd() % 6);
                for (int l = 0; l < lines && n + 40 < sizeof b; l++)
                    n += size_t(snprintf(b + n, sizeof b - n, "%c%c%c %u%s\n", char('a' + rnd() % 26),
                                         char('a' + rnd() % 26), char('0' + rnd() % 10),
                                         unsigned(rnd() % 3 ? 1000 + rnd() % 1000 : rnd() % 3000),
                                         rnd() % 4 == 0 ? " #c" : ""));
            }
            const UidTabError e = uid_table_parse(b, n, &T, nullptr);
            if (e == UidTabError::Ok) {
                accepted++;
                nonempty += T.n > 0;
                ok = ok && consistent(T);
            } else {
                ok = ok && T.n == 0;
            }
        }
        printf("   fuzzer: %zu aceitas (%zu com entradas)\n", accepted, nonempty);
        check("fuzzer-uidtab", ok && nonempty > 1000);
    }

    // o arquivo do repositorio
    {
        const char* path = getenv("UIDS_FILE");
        if (!path) path = "../../etc/uids";
        const UidTabError e = uid_table_load(path, &T, &bad);
        if (e == UidTabError::Io) {
            printf("   etc/uids pulado: %s nao abre (defina UIDS_FILE; o make roda em system/dds)\n", path);
        } else {
            check("etc-uids-valido", e == UidTabError::Ok && consistent(T));
            struct { const char* name; uint32_t uid; } want[] = {
                {"init", 0},        {"dds", 1000},       {"inputd", 1001},     {"appsd", 1002},
                {"installd", 1003}, {"installd-child", 1004}, {"othinstalld", 1005}, {"notifd", 1006},
                {"systemui", 1007}, {"teclado", 1008},   {"configuracoes", 1009}, {"spawnd", 1010},
            };
            bool all = T.n == sizeof want / sizeof want[0];
            for (const auto& w : want) all = all && uid_table_get(T, w.name, &u) && u == w.uid;
            check("etc-uids-tabela-decidida", all);
            check("padrao-do-appsd-bate-com-a-tabela", uid_table_get(T, "appsd", &u) && u == kDefaultAppsdUid);
            check("appsd-e-de-sistema", u < kSystemUidLimit);
        }
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
