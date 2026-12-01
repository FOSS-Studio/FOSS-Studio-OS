// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Tabela de uids dos processos de sistema (etc/uids): "nome uid", um por linha.
// Quem precisa de um uid (por exemplo o dds, para o appsd) o pede por nome, em
// vez de ter o numero dentro do codigo. So uid 0 e 1000 a 1999 sao aceitos; o
// resto e reservado ou de apps.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr size_t kUidTabMaxEntries = 64;
constexpr size_t kUidTabNameMax = 31;
constexpr size_t kUidTabFileMax = 8192;  // bytes lidos de um arquivo
constexpr uint32_t kUidSystemFirst = 1000, kUidSystemLast = 1999;

struct UidEntry {
    char name[kUidTabNameMax + 1];
    uint32_t uid;
};
struct UidTable {
    UidEntry e[kUidTabMaxEntries];
    size_t n;
};

enum class UidTabError : uint8_t { Ok, Io, TooBig, TooMany, BadLine, BadName, BadUid, DupName, DupUid };

// Nome: [a-z][a-z0-9_-]{0,30}. Uid: decimal sem zeros a esquerda, 0 ou 1000..1999.
// Comentario com '#'; linhas vazias e CRLF sao aceitos. Nome e uid repetidos sao
// recusados. Em erro, *bad_line (se nao nulo) diz a linha (a partir de 1) e *out
// fica vazio.
UidTabError uid_table_parse(const char* text, size_t n, UidTable* out, size_t* bad_line);
UidTabError uid_table_load(const char* path, UidTable* out, size_t* bad_line);
bool uid_table_get(const UidTable& t, const char* name, uint32_t* uid);
const char* uid_table_error_str(UidTabError e);
