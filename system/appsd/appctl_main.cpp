// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appctl.h"

#include <signal.h>

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    return appctl_run(argc, argv, 1, 2);
}
