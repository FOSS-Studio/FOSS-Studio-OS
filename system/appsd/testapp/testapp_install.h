// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Instala um app de TESTE numa raiz (a pasta do rootfs montada no build ou uma pasta de
// teste), como o instalador deixaria: registro e manifesto gravados pelas funcoes do proprio
// instalador (sdk/app/lib), executavel em apps/<id>/current/bin/app e a pasta de dados em
// data/<id>. So para provar o appsd e o spawnd no QEMU; nao e o instalador de verdade.
#pragma once
#include <stdint.h>

// perms: linhas da secao [permission] do manifesto ("" ou nullptr = nenhuma), por exemplo
// "background.audio\n". Devolve nullptr se deu certo, ou o texto do erro.
//
// Limite conhecido [?]: sem root o dono da pasta de dados nao pode virar o uid do app; ela
// fica com modo 0777 so para o teste. O instalador de verdade faz chown para o uid.
// name: o nome que o launcher mostra (nullptr = "Teste"). A linha "[action.home]" em perms faz do app o
// launcher (o manifesto ganha a acao; quem decide qual app e o home e o arquivo data/system/home).
const char* testapp_install(const char* root, const char* id, uint32_t uid, const char* exe_path, const char* perms, const char* name = nullptr);
