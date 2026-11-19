// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#pragma once

struct RemoveResult {
    char msg[240];
};

// keep_data: marca o registro como "removed" e mantem data/<id>.
// Senao: apaga o registro, apps/<id> e data/<id>. Pega a trava.
bool remove_app(const char* root, const char* id, bool keep_data, RemoveResult* r);
