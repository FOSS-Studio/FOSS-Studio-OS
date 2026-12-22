// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// installd <root> <socket> [<uid do decodificador>]. O resto esta em daemon.cpp.
#include "daemon.h"

#include <stdio.h>

int main(int argc, char** argv) {
    DaemonConfig cfg;
    if (!daemon_parse_args(argc, argv, &cfg)) {
        fprintf(stderr, "uso: installd <root> <socket> [<uid do decodificador>]\n");
        return 2;
    }
    return daemon_run(cfg);
}
