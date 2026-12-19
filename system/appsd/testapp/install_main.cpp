// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// testapp-install [-n nome] <raiz> <id> <uid> <executavel> [permissao ...]
#include "testapp_install.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    const char* name = nullptr;
    if (argc >= 3 && strcmp(argv[1], "-n") == 0) {  // -n NOME: o nome que o launcher mostra
        name = argv[2];
        argc -= 2;
        argv += 2;
    }
    if (argc < 5) {
        fprintf(stderr, "uso: testapp-install [-n nome] <raiz> <id> <uid> <executavel> [permissao ...]\n");
        return 2;
    }
    char* end = nullptr;
    const unsigned long uid = strtoul(argv[3], &end, 10);
    if (!*argv[3] || *end || uid > 0xFFFFFFFFul) {
        fprintf(stderr, "testapp-install: uid invalido\n");
        return 2;
    }
    char perms[400] = "";
    for (int i = 5; i < argc; i++) {
        if (strlen(perms) + strlen(argv[i]) + 2 >= sizeof perms) {
            fprintf(stderr, "testapp-install: permissoes demais\n");
            return 2;
        }
        strcat(perms, argv[i]);
        strcat(perms, "\n");
    }
    const char* err = testapp_install(argv[1], argv[2], uint32_t(uid), argv[4], perms, name);
    if (err) {
        fprintf(stderr, "testapp-install: %s\n", err);
        return 1;
    }
    printf("testapp-install: %s instalado como uid %lu em %s\n", argv[2], uid, argv[1]);
    return 0;
}
