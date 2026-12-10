// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A arvore de cgroup que o init entrega ao spawnd (docs/appsd.md, "Quem prepara o cgroup"):
//
//   <cgroot>/              liga memory, cpu e pids em cgroup.subtree_control
//   <cgroot>/<base>/       entregue ao uid do servico; liga os mesmos controladores
//   <cgroot>/<base>/<leaf> onde o proprio servico vive (o init o poe la ao inicia-lo)
//   <cgroot>/<base>/app-N  criados pelo servico, um por app
//
// Por que o servico mora dentro de <base>: quem nao e root so move um processo para outro
// cgroup se puder escrever no cgroup.procs do ANCESTRAL COMUM dos dois [F, kernel.org,
// "Delegation Containment"]. Com o servico no cgroup raiz o ancestral comum seria o raiz,
// de root, e todo spawn de app falharia com EACCES. E o servico vive numa pasta-folha
// porque um cgroup com processo nao pode ligar controladores nos filhos [F, "No Internal
// Process Constraint"]. Os arquivos de controle de <base> (memory.max etc.) continuam de
// root: o servico nao pode afrouxar o limite do pai; os dos filhos que ele cria ficam com o
// dono do pai [F, "Controlling Controllers"], por isso ele consegue escrever os limites dos
// apps. O que o kernel do OS faz de verdade com isso so se prova no QEMU [?].
#pragma once
#include "initfs.h"

#include <stdint.h>

enum class CgTreeError : uint8_t {
    Ok,
    BadPath,      // cgroot, base ou leaf fora das regras
    Controllers,  // nao leu cgroup.controllers
    Missing,      // falta um controlador (ver what)
    EnableRoot,   // nao ligou os controladores na raiz
    MakeBase,
    EnableBase,
    MakeLeaf,
    Chown,        // ver what: o arquivo
};

struct CgTreeResult {
    CgTreeError code;
    int err;       // errno, quando houver
    char what[320];  // controlador que falta ou caminho que falhou
};

// cgroot: absoluto, sem "//", "." nem ".." e nunca "/". base e leaf: [a-z][a-z0-9_-]{0,30}.
// Pode ser repetido: o que ja existe e deixado como esta.
CgTreeResult cgtree_prepare(InitFs& fs, const char* cgroot, const char* base, const char* leaf, uint32_t uid,
                            uint32_t gid);
const char* cgtree_error_str(CgTreeError e);
