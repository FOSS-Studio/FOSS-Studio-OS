// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "tables.h"

#include "../dds/uidtab.h"

#include <stdio.h>
#include <string.h>

bool tables_load(const char* uids_path, const char* services_path, ServiceTable* table, SvLog& log) {
    static UidTable uids;
    char m[320];
    size_t line = 0;
    const UidTabError ue = uid_table_load(uids_path, &uids, &line);
    if (ue == UidTabError::Ok) {
        const SvcError se = services_load(services_path, uids, table, &line);
        if (se == SvcError::Ok) return true;
        snprintf(m, sizeof m, "init: %.100s: %s (linha %zu): usando a tabela de emergencia", services_path, services_error_str(se), line);
    } else {
        snprintf(m, sizeof m, "init: %.100s: %s (linha %zu): usando a tabela de emergencia", uids_path, uid_table_error_str(ue), line);
        memset(&uids, 0, sizeof uids);
    }
    log.line(m);
    const char* t = services_fallback_text();
    if (services_parse(t, strlen(t), uids, table, nullptr) != SvcError::Ok) table->n = 0;  // nao acontece: testado
    return false;
}
