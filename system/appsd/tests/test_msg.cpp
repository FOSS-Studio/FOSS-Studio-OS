// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Formato das mensagens do canal dos apps com o appsd (msg.h).
#include "msg.h"

#include <initializer_list>
#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static BgMsg mk(uint32_t type, uint32_t kind, uint32_t code) {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.kind = kind;
    m.code = code;
    return m;
}
static bool same(const BgMsg& a, const BgMsg& b) { return a.type == b.type && a.kind == b.kind && a.uid == b.uid && a.code == b.code; }
static BgDir dir_of(uint32_t type) { return (type == kBgResult || type == kBgOpenResult) ? BgDir::ToClient : BgDir::ToServer; }
static bool is_open(uint32_t t) { return t == kBgOpen || t == kBgOpenResult; }
// v vai para uid nas mensagens de OPEN e para kind nas demais
static BgMsg mkv(uint32_t type, uint32_t v, uint32_t code) {
    BgMsg m = mk(type, 0, code);
    if (is_open(type)) m.uid = v; else m.kind = v;
    return m;
}

static void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

int main() {
    uint8_t buf[kBgMaxSize + 8];
    size_t n = 99;
    BgMsg out;

    // bytes exatos no fio (little endian)
    {
        const uint8_t want[] = {1, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0};
        check("fio-begin-audio", bg_encode(mk(kBgBegin, kBgAudio, 0), BgDir::ToServer, buf, sizeof buf, &n) &&
                                     n == sizeof want && memcmp(buf, want, n) == 0);
        const uint8_t end_t[] = {2, 0, 0, 0, 12, 0, 0, 0, 1, 0, 0, 0};
        check("fio-end-transfer", bg_encode(mk(kBgEnd, kBgTransfer, 0), BgDir::ToServer, buf, sizeof buf, &n) &&
                                      n == sizeof end_t && memcmp(buf, end_t, n) == 0);
        const uint8_t res[] = {101, 0, 0, 0, 16, 0, 0, 0, 1, 0, 0, 0, 2, 0, 0, 0};
        check("fio-result-transfer-codigo-2", bg_encode(mk(kBgResult, kBgTransfer, kBgNotAllowed), BgDir::ToClient, buf, sizeof buf, &n) &&
                                                  n == sizeof res && memcmp(buf, res, n) == 0);
        const uint8_t op[] = {3, 0, 0, 0, 12, 0, 0, 0, 0x10, 0x27, 0, 0};  // uid 10000
        check("fio-open-uid-10000", bg_encode(mkv(kBgOpen, 10000, 0), BgDir::ToServer, buf, sizeof buf, &n) &&
                                        n == sizeof op && memcmp(buf, op, n) == 0);
        const uint8_t opr[] = {102, 0, 0, 0, 16, 0, 0, 0, 0x11, 0x27, 0, 0, 3, 0, 0, 0};  // uid 10001, codigo 3
        check("fio-open-result-uid-10001-codigo-3", bg_encode(mkv(kBgOpenResult, 10001, kOpenNotInstalled), BgDir::ToClient, buf, sizeof buf, &n) &&
                                                        n == sizeof opr && memcmp(buf, opr, n) == 0);
    }

    // ida e volta de todas as mensagens validas
    {
        const uint32_t kinds[] = {0, 1, 2, 7, 0x7FFFFFFFu, 0xFFFFFFFFu};
        bool ok = true;
        for (uint32_t type : {uint32_t(kBgBegin), uint32_t(kBgEnd), uint32_t(kBgResult), uint32_t(kBgOpen), uint32_t(kBgOpenResult)}) {
            const uint32_t cmax = type == kBgResult ? kBgCodeMax : type == kBgOpenResult ? kOpenCodeMax : 0u;
            for (uint32_t k : kinds) {
                for (uint32_t code = 0; code <= cmax; code++) {
                    const BgMsg m = mkv(type, k, code);
                    size_t len = 0;
                    ok = ok && bg_encode(m, dir_of(type), buf, sizeof buf, &len) && len == bg_msg_size(type, dir_of(type));
                    BgMsg d;
                    ok = ok && bg_decode(buf, len, 0, dir_of(type), &d) == BgDecodeError::Ok && same(d, m);
                }
            }
        }
        check("ida-e-volta", ok);
        check("tipo-desconhecido-e-aceito-no-fio", bg_decode(buf, 0, 0, BgDir::ToServer, &out) == BgDecodeError::TooShort);
    }
    {
        bg_encode(mk(kBgBegin, 7, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("begin-com-tipo-7-decodifica", bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::Ok && out.kind == 7);
    }

    // tamanhos
    {
        bg_encode(mk(kBgBegin, 0, 0), BgDir::ToServer, buf, sizeof buf, &n);
        bool all = true;
        for (size_t k = 0; k < n; k++) {
            const BgDecodeError e = bg_decode(buf, k, 0, BgDir::ToServer, &out);
            all = all && (e == BgDecodeError::TooShort || e == BgDecodeError::BadLength);
        }
        check("truncada-nunca-passa", all);
        buf[n] = 0;
        check("byte-a-mais", bg_decode(buf, n + 1, 0, BgDir::ToServer, &out) == BgDecodeError::BadLength);
        uint8_t b2[16];
        memcpy(b2, buf, n);
        put32(b2 + 4, 16);
        check("tamanho-do-cabecalho-mente", bg_decode(b2, n, 0, BgDir::ToServer, &out) == BgDecodeError::BadLength);
        put32(b2 + 4, 8);
        check("tamanho-8-e-so-cabecalho", bg_decode(b2, 8, 0, BgDir::ToServer, &out) == BgDecodeError::BadLength);
        put32(b2 + 4, 0xFFFFFFFFu);
        check("tamanho-enorme", bg_decode(b2, n, 0, BgDir::ToServer, &out) == BgDecodeError::BadLength);
        uint8_t big[kBgMaxSize + 8];
        memset(big, 0, sizeof big);
        put32(big, kBgBegin);
        put32(big + 4, kBgMaxSize + 8);
        check("acima-do-maximo", bg_decode(big, kBgMaxSize + 8, 0, BgDir::ToServer, &out) == BgDecodeError::BadLength);
    }

    // LIST e LIST_RESULT
    {
        BgMsg l;
        memset(&l, 0, sizeof l);
        l.type = kBgList;
        l.uid = 10000;
        const uint8_t want[] = {4, 0, 0, 0, 12, 0, 0, 0, 0x10, 0x27, 0, 0};
        check("fio-list-depois-de-10000", bg_encode(l, BgDir::ToServer, buf, sizeof buf, &n) && n == sizeof want && memcmp(buf, want, n) == 0);
        check("list-ida-e-volta", bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::Ok && same(out, l));
        l.uid = 0;
        check("list-do-comeco", bg_encode(l, BgDir::ToServer, buf, sizeof buf, &n) && bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::Ok && out.uid == 0);
        l.uid = 0xFFFFFFFFu;
        check("list-aceita-qualquer-uid", bg_encode(l, BgDir::ToServer, buf, sizeof buf, &n) && bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::Ok && out.uid == 0xFFFFFFFFu);
        check("list-com-fd-recusado", bg_decode(buf, n, 1, BgDir::ToServer, &out) == BgDecodeError::BadFds);
        l.uid = 5;
        l.name[0] = 'x';
        check("list-com-nome-nao-codifica", !bg_encode(l, BgDir::ToServer, buf, sizeof buf, &n));

        BgMsg r;
        memset(&r, 0, sizeof r);
        r.type = kBgListResult;
        r.uid = 10001;
        strcpy(r.name, "Calc");
        check("list-result-ida-e-volta", bg_encode(r, BgDir::ToClient, buf, sizeof buf, &n) && n == kBgHeader + 4 + kBgNameField &&
                                             bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::Ok && same(out, r) && memcmp(out.name, r.name, sizeof r.name) == 0);
        check("fio-list-result", buf[0] == 103 && buf[4] == n && buf[8] == 0x11 && buf[9] == 0x27 && memcmp(buf + 12, "Calc\0", 5) == 0 && buf[12 + 5] == 0);
        // fim da lista
        BgMsg e2;
        memset(&e2, 0, sizeof e2);
        e2.type = kBgListResult;
        check("list-result-fim", bg_encode(e2, BgDir::ToClient, buf, sizeof buf, &n) && bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::Ok && out.uid == 0 && out.name[0] == 0);
        // nome com 128 bytes cabe; 129 nao
        BgMsg g = r;
        memset(g.name, 'a', 128);
        check("list-result-nome-de-128", bg_encode(g, BgDir::ToClient, buf, sizeof buf, &n));
        g.name[128] = 'a';
        check("list-result-nome-de-129-recusado", !bg_encode(g, BgDir::ToClient, buf, sizeof buf, &n));
        // o que o codificador recusa
        BgMsg b = r;
        b.uid = 9999;
        check("list-result-uid-baixo-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b.uid = 20000;
        check("list-result-uid-alto-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = r; b.name[0] = 0;
        check("list-result-com-uid-sem-nome-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = e2; strcpy(b.name, "x");
        check("list-result-fim-com-nome-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = r; b.name[2] = 0x07;
        check("list-result-controle-no-nome-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = r; b.name[2] = 0x7f;
        check("list-result-del-no-nome-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = r; b.kind = 1;
        check("list-result-com-kind-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        b = r; b.code = 1;
        check("list-result-com-codigo-recusado", !bg_encode(b, BgDir::ToClient, buf, sizeof buf, &n));
        // o que o decodificador recusa (bytes de fora, direto no fio)
        bg_encode(r, BgDir::ToClient, buf, sizeof buf, &n);
        uint8_t w[kBgMaxSize];
        memcpy(w, buf, n);
        w[12 + 10] = 'z';  // sujeira depois do zero final do nome
        check("list-result-sujeira-depois-do-zero", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        memset(w + 12, 'a', kBgNameField);  // sem zero final
        check("list-result-sem-zero-final", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        memset(w + 12, 'a', 129); memset(w + 12 + 129, 0, kBgNameField - 129);
        check("list-result-129-bytes-recusado", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        put32(w + 8, 9999);
        check("list-result-uid-baixo-no-fio", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        put32(w + 8, 0);
        check("list-result-uid-0-com-nome-no-fio", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        w[13] = 0x01;
        check("list-result-controle-no-fio", bg_decode(w, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        memcpy(w, buf, n);
        check("list-result-fd-recusado", bg_decode(w, n, 1, BgDir::ToClient, &out) == BgDecodeError::BadFds);
        check("list-result-curto", bg_decode(w, n - 4, 0, BgDir::ToClient, &out) == BgDecodeError::BadLength);
        // direcao
        check("list-result-nao-vale-do-app-para-o-appsd", bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::UnknownType);
        uint8_t lb[12] = {4, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0};
        check("list-nao-vale-do-appsd-para-o-app", bg_decode(lb, 12, 0, BgDir::ToClient, &out) == BgDecodeError::UnknownType);
        // o resultado de campos nao mexe nos outros tipos: name nao vai a begin/open
        BgMsg o2 = mkv(kBgOpen, 10000, 0);
        o2.name[0] = 'x';
        check("open-com-nome-nao-codifica", !bg_encode(o2, BgDir::ToServer, buf, sizeof buf, &n));
        BgMsg r2 = mk(kBgResult, 0, 0);
        r2.name[0] = 'x';
        check("bg-result-com-nome-nao-codifica", !bg_encode(r2, BgDir::ToClient, buf, sizeof buf, &n));
    }

    // tipos e direcao
    {
        bool all = true;
        for (uint32_t t : {0u, 5u, 100u, 104u, 1000u, 0xFFFFFFFFu}) {
            uint8_t b[12];
            memset(b, 0, sizeof b);
            put32(b, t);
            put32(b + 4, 12);
            all = all && bg_decode(b, 12, 0, BgDir::ToServer, &out) == BgDecodeError::UnknownType;
            all = all && bg_decode(b, 12, 0, BgDir::ToClient, &out) == BgDecodeError::UnknownType;
        }
        check("tipos-desconhecidos", all);
        bg_encode(mk(kBgResult, 0, 0), BgDir::ToClient, buf, sizeof buf, &n);
        check("result-nao-vale-do-app-para-o-appsd", bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::UnknownType);
        bg_encode(mkv(kBgOpenResult, 10000, 0), BgDir::ToClient, buf, sizeof buf, &n);
        check("open-result-nao-vale-do-app-para-o-appsd", bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::UnknownType);
        bg_encode(mkv(kBgOpen, 10000, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("open-nao-vale-do-appsd-para-o-app", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::UnknownType);
        bg_encode(mk(kBgBegin, 0, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("begin-nao-vale-do-appsd-para-o-app", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::UnknownType);
        bg_encode(mk(kBgEnd, 0, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("end-nao-vale-do-appsd-para-o-app", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::UnknownType);
    }

    // fds, codigos e saida zerada em erro
    {
        bg_encode(mk(kBgBegin, 0, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("fd-anexado-recusado", bg_decode(buf, n, 1, BgDir::ToServer, &out) == BgDecodeError::BadFds);
        check("saida-zerada-em-erro", out.type == 0 && out.kind == 0 && out.uid == 0 && out.code == 0);
        bg_encode(mk(kBgResult, 1, 3), BgDir::ToClient, buf, sizeof buf, &n);
        check("codigo-3-vale", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::Ok && out.code == 3);
        put32(buf + 12, 4);
        check("codigo-4-recusado", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        put32(buf + 12, 0xFFFFFFFFu);
        check("codigo-enorme-recusado", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        // OPEN: qualquer uid e aceito no fio (a regra de faixa e do open.h)
        {
            bool ok = true;
            for (uint32_t u : {0u, 1u, 9999u, 10000u, 19999u, 20000u, 0xFFFFFFFFu}) {
                bg_encode(mkv(kBgOpen, u, 0), BgDir::ToServer, buf, sizeof buf, &n);
                ok = ok && bg_decode(buf, n, 0, BgDir::ToServer, &out) == BgDecodeError::Ok && out.uid == u && out.kind == 0 && out.code == 0;
            }
            check("open-aceita-qualquer-uid", ok);
        }
        bg_encode(mkv(kBgOpenResult, 10000, 3), BgDir::ToClient, buf, sizeof buf, &n);
        check("open-result-codigo-3-vale", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::Ok && out.code == 3 && out.uid == 10000);
        put32(buf + 12, 4);
        check("open-result-codigo-4-vale", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::Ok && out.code == 4);
        put32(buf + 12, 5);
        check("open-result-codigo-5-recusado", bg_decode(buf, n, 0, BgDir::ToClient, &out) == BgDecodeError::BadField);
        bg_encode(mkv(kBgOpen, 10000, 0), BgDir::ToServer, buf, sizeof buf, &n);
        check("open-fd-anexado-recusado", bg_decode(buf, n, 1, BgDir::ToServer, &out) == BgDecodeError::BadFds);
        {
            bool all = true;
            for (size_t k = 0; k < n; k++) {
                const BgDecodeError e = bg_decode(buf, k, 0, BgDir::ToServer, &out);
                all = all && (e == BgDecodeError::TooShort || e == BgDecodeError::BadLength);
            }
            check("open-truncada-nunca-passa", all);
        }
    }

    // encode recusa o que nao vale
    {
        size_t len = 5;
        check("encode-tipo-desconhecido", !bg_encode(mk(9, 0, 0), BgDir::ToServer, buf, sizeof buf, &len) && len == 0);
        check("encode-direcao-errada", !bg_encode(mk(kBgResult, 0, 0), BgDir::ToServer, buf, sizeof buf, &len));
        check("encode-begin-com-codigo", !bg_encode(mk(kBgBegin, 0, 1), BgDir::ToServer, buf, sizeof buf, &len));
        check("encode-end-com-codigo", !bg_encode(mk(kBgEnd, 0, 1), BgDir::ToServer, buf, sizeof buf, &len));
        check("encode-codigo-4", !bg_encode(mk(kBgResult, 0, 4), BgDir::ToClient, buf, sizeof buf, &len));
        check("encode-open-com-kind", !bg_encode(mk(kBgOpen, 1, 0), BgDir::ToServer, buf, sizeof buf, &len));
        check("encode-open-com-codigo", !bg_encode(mk(kBgOpen, 0, 1), BgDir::ToServer, buf, sizeof buf, &len));
        check("encode-open-direcao-errada", !bg_encode(mkv(kBgOpen, 10000, 0), BgDir::ToClient, buf, sizeof buf, &len));
        check("encode-open-result-com-kind", !bg_encode(mk(kBgOpenResult, 1, 0), BgDir::ToClient, buf, sizeof buf, &len));
        check("encode-open-result-codigo-4-vale", bg_encode(mkv(kBgOpenResult, 10000, 4), BgDir::ToClient, buf, sizeof buf, &len));
        check("encode-open-result-codigo-5", !bg_encode(mkv(kBgOpenResult, 10000, 5), BgDir::ToClient, buf, sizeof buf, &len));
        check("encode-open-result-direcao-errada", !bg_encode(mkv(kBgOpenResult, 10000, 0), BgDir::ToServer, buf, sizeof buf, &len));
        {
            BgMsg b = mk(kBgBegin, 0, 0);
            b.uid = 1;
            check("encode-begin-com-uid", !bg_encode(b, BgDir::ToServer, buf, sizeof buf, &len));
            BgMsg r = mk(kBgResult, 0, 0);
            r.uid = 1;
            check("encode-result-com-uid", !bg_encode(r, BgDir::ToClient, buf, sizeof buf, &len));
        }
        check("encode-buffer-pequeno", !bg_encode(mk(kBgBegin, 0, 0), BgDir::ToServer, buf, 11, &len) && len == 0);
        check("encode-buffer-exato", bg_encode(mk(kBgBegin, 0, 0), BgDir::ToServer, buf, 12, &len) && len == 12);
        check("tamanhos-por-tipo", bg_msg_size(kBgBegin, BgDir::ToServer) == 12 && bg_msg_size(kBgEnd, BgDir::ToServer) == 12 &&
                                       bg_msg_size(kBgResult, BgDir::ToClient) == 16 && bg_msg_size(kBgResult, BgDir::ToServer) == 0 &&
                                       bg_msg_size(kBgBegin, BgDir::ToClient) == 0 &&
                                       bg_msg_size(kBgOpen, BgDir::ToServer) == 12 && bg_msg_size(kBgOpen, BgDir::ToClient) == 0 &&
                                       bg_msg_size(kBgOpenResult, BgDir::ToClient) == 16 && bg_msg_size(kBgOpenResult, BgDir::ToServer) == 0);
    }

    // fuzzer: nunca quebra; o que for aceito e canonico (reescreve os mesmos bytes)
    {
        bool ok = true;
        size_t accepted = 0;
        for (int i = 0; i < 300000; i++) {
            uint8_t b[40];
            size_t len;
            if (rnd() % 2) {  // quase valida: mensagem boa com bytes trocados
                static const uint32_t types[] = {kBgBegin, kBgEnd, kBgOpen, kBgResult, kBgOpenResult};
                const uint32_t type = types[rnd() % 5];
                len = bg_msg_size(type, dir_of(type));
                put32(b, type);
                put32(b + 4, uint32_t(len));
                for (size_t k = 8; k < len; k++) b[k] = uint8_t(rnd());
                if (rnd() % 3 == 0) b[rnd() % len] = uint8_t(rnd());
                if (rnd() % 8 == 0) len = rnd() % (sizeof b);
            } else {
                len = rnd() % sizeof b;
                for (size_t k = 0; k < len; k++) b[k] = uint8_t(rnd());
            }
            for (BgDir d : {BgDir::ToServer, BgDir::ToClient}) {
                BgMsg m;
                const BgDecodeError e = bg_decode(b, len, uint32_t(rnd() % 4 == 0), d, &m);
                if (e != BgDecodeError::Ok) {
                    ok = ok && m.type == 0 && m.kind == 0 && m.uid == 0 && m.code == 0;
                    continue;
                }
                accepted++;
                uint8_t again[kBgMaxSize];
                size_t k2 = 0;
                ok = ok && bg_encode(m, d, again, sizeof again, &k2) && k2 == len && memcmp(again, b, len) == 0;
            }
        }
        printf("   fuzzer: %zu aceitas\n", accepted);
        check("fuzzer-msg", ok && accepted > 10000);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
