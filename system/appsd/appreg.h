// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O registro de apps instalados visto pelo appsd: uid -> o app esta instalado? quais
// tipos de trabalho em segundo plano o manifesto declara? Usa o mesmo leitor do
// spawnd (spawnd/lookup.*), que usa o do instalador (sdk/app/lib). So le.
#pragma once
#include "core.h"

// true = instalado (registro e manifesto validos); *out preenchido. false = nao instalado,
// uid fora da faixa de apps, ou registro ilegivel/corrompido (o appsd trata igual: nao abre).
bool registry_app_lookup(const char* root, uint32_t uid, AppMeta* out);
