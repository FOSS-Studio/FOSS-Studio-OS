// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O registro de apps instalados visto pelo appsd: uid -> o app esta instalado? quais
// tipos de trabalho em segundo plano o manifesto declara? Usa o mesmo leitor do
// spawnd (spawnd/lookup.*), que usa o do instalador (sdk/app/lib). So le.
#pragma once
#include "core.h"

// true = instalado (registro e manifesto validos); *out preenchido. false = nao instalado,
// uid fora da faixa de apps, ou registro ilegivel/corrompido (o appsd trata igual: nao abre).
bool registry_app_lookup(const char* root, uint32_t uid, AppMeta* out);

// true se `uid` e o launcher: <root>/data/system/home guarda exatamente "<uid>\n" (5 digitos, de
// 10000 a 19999; arquivo comum, nao e link, sem escrita para grupo e outros) E esse uid e de um app
// instalado cujo manifesto tem [action.home]. Qualquer outra coisa (sem arquivo, formato torto, app
// removido, sem a acao) = ninguem e launcher e so uid de sistema abre apps. Quem escreve o arquivo e
// o sistema (instalador/configuracoes); um app nao tem acesso a data/system.
bool registry_is_home(const char* root, uint32_t uid);

// O proximo app instalado depois de `after` (0 = do comeco), em ordem de uid, com o nome do
// manifesto (name com cap >= 132). false = acabou. Ver lookup_next_app.
bool registry_next_app(const char* root, uint32_t after, uint32_t* uid, char* name, size_t cap);

// O launcher escolhido: o uid em data/system/home, se esse app esta instalado e declara [action.home].
bool registry_home_uid(const char* root, uint32_t* uid);
