// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Le etc/uids e etc/services. Se qualquer um falhar o init NAO para: registra o erro, com
// a linha, e usa a tabela de emergencia (so o console como root).
#pragma once
#include "services.h"
#include "supervisor.h"

// true = a tabela veio do arquivo; false = tabela de emergencia (ja no log).
bool tables_load(const char* uids_path, const char* services_path, ServiceTable* table, SvLog& log);
