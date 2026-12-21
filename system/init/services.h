// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Tabela de servicos do init (etc/services). Uma linha por servico:
//
//   nome [opcao ...] -- /caminho/do/executavel [argumento ...]
//
// O uid vem de etc/uids pelo nome (um so lugar para os numeros); o gid e igual ao uid.
// Opcoes (antes do "--"):
//   root              roda como uid 0, sem consultar etc/uids (ex.: o console de depuracao)
//   caps=a,b          so estas permissoes (capabilities) ficam: setuid, setgid, kill, chown,
//                     dac_override, fowner. Chegam
//                     ao programa como ambient; todas as outras somem, ate do limite maximo
//   nofile=N          limite de arquivos abertos (1 a 1048576)
//   delegate=pasta    o init prepara o cgroup <pasta>, entrega ao uid do servico e o inicia
//                     em <pasta>/<nome> (ver cgtree.h)
//   dev=/dev/a,/dev/b o init passa o dono destes dispositivos ao uid do servico
//   own=/p1,/p2/*     o init cria (modo 0755, se faltar) estas pastas e passa o dono ao uid do servico.
//                     So dentro de /data e /apps (ou eles mesmos). Com "/*" no fim a arvore toda muda de
//                     dono, mas so se a pasta de cima ainda nao for do uid (primeiro boot ou imagem nova);
//                     sem "/*" so a pasta. Assim o instalador pode gravar o que a imagem trouxe de pronto.
//   tty=/dev/x        o servico ganha este terminal como entrada, saida e erro
// Comentario com '#'; linhas vazias e CRLF sao aceitos.
#pragma once
#include "../dds/uidtab.h"

#include <stddef.h>
#include <stdint.h>

constexpr size_t kSvcMax = 16;
constexpr size_t kSvcNameMax = 31;
constexpr size_t kSvcArgMax = 8;      // com o executavel
constexpr size_t kSvcStrMax = 255;    // um caminho ou argumento
constexpr size_t kSvcDevMax = 4;
constexpr size_t kSvcOwnMax = 4;
constexpr size_t kSvcFileMax = 8192;  // bytes lidos de um arquivo
constexpr uint32_t kSvcNofileMax = 1048576;

struct ServiceSpec {
    char name[kSvcNameMax + 1];
    uint32_t uid, gid;
    bool root;
    uint64_t caps;      // um bit por numero de capability (CAP_SETUID = 7)
    uint32_t nofile;    // 0 = nao muda
    char delegate[kSvcNameMax + 1];  // "" = nenhum
    char tty[64];       // "" = nenhum
    char dev[kSvcDevMax][64];
    uint32_t ndev;
    char own[kSvcOwnMax][64];  // sem o "/*" final
    bool own_tree[kSvcOwnMax];
    uint32_t nown;
    char argv[kSvcArgMax][kSvcStrMax + 1];  // argv[0] = executavel
    uint32_t argc;
};

struct ServiceTable {
    ServiceSpec s[kSvcMax];
    size_t n;
};

enum class SvcError : uint8_t {
    Ok, Io, TooBig, TooMany, BadLine, BadName, DupName,
    NoUid,       // o nome nao esta em etc/uids (e nao e root)
    BadUid,      // o nome resolve para o uid 0: use a opcao root
    BadOption, BadCap, BadNofile, BadDev, BadOwn, BadTty, BadDelegate, BadExe, TooManyArgs,
};

// Em erro, *bad_line (se nao nulo) diz a linha (a partir de 1) e *out fica vazio.
SvcError services_parse(const char* text, size_t n, const UidTable& uids, ServiceTable* out, size_t* bad_line);
SvcError services_load(const char* path, const UidTable& uids, ServiceTable* out, size_t* bad_line);
const ServiceSpec* services_find(const ServiceTable& t, const char* name);
const char* services_error_str(SvcError e);

// Tabela de emergencia, usada quando etc/uids ou etc/services nao carregam: so o console
// como root, para o aparelho continuar acessivel (o PID 1 nao pode sair).
const char* services_fallback_text();
