// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Formato das mensagens do canal do appsd com o spawnd (msg.h).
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

static SpMsg mk(uint32_t type, uint32_t uid, uint32_t code = 0, uint32_t how = 0, uint32_t value = 0, uint32_t state = 0) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    m.code = code;
    m.how = how;
    m.value = value;
    m.state = state;
    return m;
}
static bool same(const SpMsg& a, const SpMsg& b) {
    return a.type == b.type && a.uid == b.uid && a.code == b.code && a.how == b.how && a.value == b.value && a.state == b.state;
}
static bool zero(const SpMsg& m) { return m.type == 0 && m.uid == 0 && m.code == 0 && m.how == 0 && m.value == 0 && m.state == 0; }
static SpDir dir_of(uint32_t type) { return (type == kSpResult || type == kSpExited || type == kSpLive) ? SpDir::ToClient : SpDir::ToServer; }
static void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

int main() {
    uint8_t buf[kSpMaxSize + 8];
    size_t n = 99;
    SpMsg out;

    // bytes exatos no fio (little endian)
    {
        const uint8_t sp[] = {1, 0, 0, 0, 12, 0, 0, 0, 0x10, 0x27, 0, 0};  // uid 10000
        check("fio-spawn-uid-10000", sp_encode(mk(kSpSpawn, 10000), SpDir::ToServer, buf, sizeof buf, &n) && n == sizeof sp && memcmp(buf, sp, n) == 0);
        const uint8_t kl[] = {2, 0, 0, 0, 12, 0, 0, 0, 0x11, 0x27, 0, 0};  // uid 10001
        check("fio-kill-uid-10001", sp_encode(mk(kSpKill, 10001), SpDir::ToServer, buf, sizeof buf, &n) && n == sizeof kl && memcmp(buf, kl, n) == 0);
        const uint8_t st[] = {3, 0, 0, 0, 16, 0, 0, 0, 0x10, 0x27, 0, 0, 1, 0, 0, 0};  // uid 10000, segundo plano
        check("fio-set-state-uid-10000-segundo-plano", sp_encode(mk(kSpSetState, 10000, 0, 0, 0, kSpBackground), SpDir::ToServer, buf, sizeof buf, &n) &&
                                                          n == sizeof st && memcmp(buf, st, n) == 0);
        const uint8_t rs_[] = {101, 0, 0, 0, 16, 0, 0, 0, 0x12, 0x27, 0, 0, 4, 0, 0, 0};  // uid 10002, codigo 4
        check("fio-result-uid-10002-codigo-4", sp_encode(mk(kSpResult, 10002, kSpRunning), SpDir::ToClient, buf, sizeof buf, &n) &&
                                                   n == sizeof rs_ && memcmp(buf, rs_, n) == 0);
        const uint8_t ex[] = {102, 0, 0, 0, 20, 0, 0, 0, 0x13, 0x27, 0, 0, 1, 0, 0, 0, 9, 0, 0, 0};  // uid 10003, sinal 9
        check("fio-exited-uid-10003-sinal-9", sp_encode(mk(kSpExited, 10003, 0, kSpSignal, 9), SpDir::ToClient, buf, sizeof buf, &n) &&
                                                  n == sizeof ex && memcmp(buf, ex, n) == 0);
    }

    // ida e volta de todas as mensagens validas
    {
        const uint32_t uids[] = {0, 1, 9999, 10000, 19999, 20000, 0x7FFFFFFFu, 0xFFFFFFFFu};
        const uint32_t vals[] = {0, 1, 9, 255, 0xFFFFFFFFu};
        bool ok = true;
        for (uint32_t type : {uint32_t(kSpSpawn), uint32_t(kSpKill), uint32_t(kSpSetState), uint32_t(kSpResult), uint32_t(kSpExited)}) {
            for (uint32_t u : uids) {
                const uint32_t cmax = type == kSpResult ? kSpCodeMax : 0u;
                const uint32_t hmax = type == kSpExited ? kSpHowMax : 0u;
                const uint32_t smax = type == kSpSetState ? kSpStateMax : 0u;
                for (uint32_t code = 0; code <= cmax; code++)
                    for (uint32_t how = 0; how <= hmax; how++)
                        for (uint32_t st = 0; st <= smax; st++)
                        for (uint32_t v : vals) {
                            if (type != kSpExited && v != 0) continue;
                            const SpMsg m = mk(type, u, code, how, v, st);
                            size_t len = 0;
                            ok = ok && sp_encode(m, dir_of(type), buf, sizeof buf, &len) && len == sp_msg_size(type, dir_of(type));
                            SpMsg d;
                            ok = ok && sp_decode(buf, len, 0, dir_of(type), &d) == SpDecodeError::Ok && same(d, m);
                        }
            }
        }
        check("ida-e-volta", ok);
        check("vazio-e-curto-demais", sp_decode(buf, 0, 0, SpDir::ToServer, &out) == SpDecodeError::TooShort && zero(out));
    }

    // tamanhos, para cada tipo
    for (uint32_t type : {uint32_t(kSpSpawn), uint32_t(kSpKill), uint32_t(kSpSetState), uint32_t(kSpResult), uint32_t(kSpExited)}) {
        const SpDir d = dir_of(type);
        sp_encode(mk(type, 10000), d, buf, sizeof buf, &n);
        bool all = true;
        for (size_t k = 0; k < n; k++) {
            const SpDecodeError e = sp_decode(buf, k, 0, d, &out);
            all = all && (e == SpDecodeError::TooShort || e == SpDecodeError::BadLength) && zero(out);
        }
        char name[64];
        snprintf(name, sizeof name, "truncada-nunca-passa-tipo-%u", type);
        check(name, all);
        buf[n] = 0;
        snprintf(name, sizeof name, "byte-a-mais-tipo-%u", type);
        check(name, sp_decode(buf, n + 1, 0, d, &out) == SpDecodeError::BadLength);
        uint8_t b2[kSpMaxSize];
        memcpy(b2, buf, n);
        put32(b2 + 4, uint32_t(n) + 4);
        snprintf(name, sizeof name, "cabecalho-mente-tipo-%u", type);
        check(name, sp_decode(b2, n, 0, d, &out) == SpDecodeError::BadLength);
    }
    {
        uint8_t b[16];
        memset(b, 0, sizeof b);
        put32(b, kSpSpawn);
        put32(b + 4, 8);
        check("tamanho-8-e-so-cabecalho", sp_decode(b, 8, 0, SpDir::ToServer, &out) == SpDecodeError::BadLength);
        put32(b + 4, 0xFFFFFFFFu);
        check("tamanho-enorme", sp_decode(b, 12, 0, SpDir::ToServer, &out) == SpDecodeError::BadLength);
        uint8_t big[kSpMaxSize + 8];
        memset(big, 0, sizeof big);
        put32(big, kSpSpawn);
        put32(big + 4, kSpMaxSize + 8);
        check("acima-do-maximo", sp_decode(big, kSpMaxSize + 8, 0, SpDir::ToServer, &out) == SpDecodeError::BadLength);
    }

    // tipos e direcao
    {
        bool all = true;
        for (uint32_t t : {0u, 4u, 5u, 100u, 104u, 1000u, 0xFFFFFFFFu}) {
            uint8_t b[12];
            memset(b, 0, sizeof b);
            put32(b, t);
            put32(b + 4, 12);
            all = all && sp_decode(b, 12, 0, SpDir::ToServer, &out) == SpDecodeError::UnknownType;
            all = all && sp_decode(b, 12, 0, SpDir::ToClient, &out) == SpDecodeError::UnknownType;
        }
        check("tipos-desconhecidos", all);
        for (uint32_t t : {uint32_t(kSpSpawn), uint32_t(kSpKill), uint32_t(kSpSetState), uint32_t(kSpResult), uint32_t(kSpExited)}) {
            const SpDir right = dir_of(t), wrong = right == SpDir::ToServer ? SpDir::ToClient : SpDir::ToServer;
            sp_encode(mk(t, 10000), right, buf, sizeof buf, &n);
            char name[64];
            snprintf(name, sizeof name, "tipo-%u-nao-vale-na-direcao-contraria", t);
            check(name, sp_decode(buf, n, 0, wrong, &out) == SpDecodeError::UnknownType && zero(out));
        }
    }

    // fds, campos e saida zerada em erro
    {
        sp_encode(mk(kSpSpawn, 10000), SpDir::ToServer, buf, sizeof buf, &n);
        check("fd-anexado-recusado", sp_decode(buf, n, 1, SpDir::ToServer, &out) == SpDecodeError::BadFds && zero(out));
        sp_encode(mk(kSpExited, 10000, 0, 0, 7), SpDir::ToClient, buf, sizeof buf, &n);
        check("exited-fd-anexado-recusado", sp_decode(buf, n, 2, SpDir::ToClient, &out) == SpDecodeError::BadFds && zero(out));
        sp_encode(mk(kSpSetState, 10000, 0, 0, 0, kSpBackground), SpDir::ToServer, buf, sizeof buf, &n);
        check("set-state-fd-anexado-recusado", sp_decode(buf, n, 1, SpDir::ToServer, &out) == SpDecodeError::BadFds && zero(out));
        check("set-state-segundo-plano-vale", sp_decode(buf, n, 0, SpDir::ToServer, &out) == SpDecodeError::Ok && out.state == 1 && out.uid == 10000);
        put32(buf + 12, 2);
        check("set-state-estado-2-recusado", sp_decode(buf, n, 0, SpDir::ToServer, &out) == SpDecodeError::BadField && zero(out));
        put32(buf + 12, 0xFFFFFFFFu);
        check("set-state-estado-enorme-recusado", sp_decode(buf, n, 0, SpDir::ToServer, &out) == SpDecodeError::BadField);
        sp_encode(mk(kSpResult, 10000, 4), SpDir::ToClient, buf, sizeof buf, &n);
        check("codigo-4-vale", sp_decode(buf, n, 0, SpDir::ToClient, &out) == SpDecodeError::Ok && out.code == 4);
        put32(buf + 12, 5);
        check("codigo-5-recusado", sp_decode(buf, n, 0, SpDir::ToClient, &out) == SpDecodeError::BadField && zero(out));
        put32(buf + 12, 0xFFFFFFFFu);
        check("codigo-enorme-recusado", sp_decode(buf, n, 0, SpDir::ToClient, &out) == SpDecodeError::BadField);
        sp_encode(mk(kSpExited, 10000, 0, 1, 0xFFFFFFFFu), SpDir::ToClient, buf, sizeof buf, &n);
        check("exited-valor-qualquer-vale", sp_decode(buf, n, 0, SpDir::ToClient, &out) == SpDecodeError::Ok && out.value == 0xFFFFFFFFu && out.how == 1);
        put32(buf + 12, 2);
        check("exited-como-2-recusado", sp_decode(buf, n, 0, SpDir::ToClient, &out) == SpDecodeError::BadField && zero(out));
    }

    // encode recusa o que nao vale
    {
        size_t len = 5;
        check("encode-tipo-desconhecido", !sp_encode(mk(9, 0), SpDir::ToServer, buf, sizeof buf, &len) && len == 0);
        check("encode-spawn-direcao-errada", !sp_encode(mk(kSpSpawn, 10000), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-kill-direcao-errada", !sp_encode(mk(kSpKill, 10000), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-result-direcao-errada", !sp_encode(mk(kSpResult, 10000), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-exited-direcao-errada", !sp_encode(mk(kSpExited, 10000), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-set-state-direcao-errada", !sp_encode(mk(kSpSetState, 10000), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-set-state-estado-2", !sp_encode(mk(kSpSetState, 10000, 0, 0, 0, 2), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-set-state-com-codigo", !sp_encode(mk(kSpSetState, 10000, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-set-state-com-valor", !sp_encode(mk(kSpSetState, 10000, 0, 0, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-spawn-com-estado", !sp_encode(mk(kSpSpawn, 10000, 0, 0, 0, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-kill-com-estado", !sp_encode(mk(kSpKill, 10000, 0, 0, 0, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-result-com-estado", !sp_encode(mk(kSpResult, 10000, 0, 0, 0, 1), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-exited-com-estado", !sp_encode(mk(kSpExited, 10000, 0, 0, 0, 1), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-spawn-com-codigo", !sp_encode(mk(kSpSpawn, 10000, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-spawn-com-como", !sp_encode(mk(kSpSpawn, 10000, 0, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-kill-com-valor", !sp_encode(mk(kSpKill, 10000, 0, 0, 1), SpDir::ToServer, buf, sizeof buf, &len));
        check("encode-result-com-como", !sp_encode(mk(kSpResult, 10000, 0, 1), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-result-com-valor", !sp_encode(mk(kSpResult, 10000, 0, 0, 1), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-result-codigo-5", !sp_encode(mk(kSpResult, 10000, 5), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-exited-com-codigo", !sp_encode(mk(kSpExited, 10000, 1), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-exited-como-2", !sp_encode(mk(kSpExited, 10000, 0, 2), SpDir::ToClient, buf, sizeof buf, &len));
        check("encode-buffer-pequeno", !sp_encode(mk(kSpSpawn, 10000), SpDir::ToServer, buf, 11, &len) && len == 0);
        check("encode-buffer-exato", sp_encode(mk(kSpSpawn, 10000), SpDir::ToServer, buf, 12, &len) && len == 12);
        check("encode-exited-buffer-19-recusa", !sp_encode(mk(kSpExited, 10000), SpDir::ToClient, buf, 19, &len));
        check("encode-exited-buffer-20-aceita", sp_encode(mk(kSpExited, 10000), SpDir::ToClient, buf, 20, &len) && len == 20);
        {  // LIVE: um app que ja rodava, com o estado
            const uint8_t lv[] = {103, 0, 0, 0, 16, 0, 0, 0, 0x14, 0x27, 0, 0, 1, 0, 0, 0};  // uid 10004, segundo plano
            check("fio-live-uid-10004-segundo-plano", sp_encode(mk(kSpLive, 10004, 0, 0, 0, kSpBackground), SpDir::ToClient, buf, sizeof buf, &n) &&
                                                          n == sizeof lv && memcmp(buf, lv, n) == 0);
            check("decod-live", sp_decode(lv, sizeof lv, 0, SpDir::ToClient, &out) == SpDecodeError::Ok &&
                                    same(out, mk(kSpLive, 10004, 0, 0, 0, kSpBackground)));
            uint8_t fg[sizeof lv];
            memcpy(fg, lv, sizeof lv);
            fg[12] = 0;
            check("decod-live-primeiro-plano", sp_decode(fg, sizeof fg, 0, SpDir::ToClient, &out) == SpDecodeError::Ok && out.state == kSpForeground);
            uint8_t bad[sizeof lv];
            memcpy(bad, lv, sizeof lv);
            bad[12] = 2;
            check("decod-live-estado-2", sp_decode(bad, sizeof bad, 0, SpDir::ToClient, &out) == SpDecodeError::BadField && zero(out));
            check("decod-live-com-fd", sp_decode(lv, sizeof lv, 1, SpDir::ToClient, &out) == SpDecodeError::BadFds);
            check("live-nao-vale-do-appsd-para-o-spawnd", sp_decode(lv, sizeof lv, 0, SpDir::ToServer, &out) == SpDecodeError::UnknownType);
            check("decod-live-curta", sp_decode(lv, 12, 0, SpDir::ToClient, &out) == SpDecodeError::BadLength);
            check("encode-live-com-codigo", !sp_encode(mk(kSpLive, 10004, 1), SpDir::ToClient, buf, sizeof buf, &n));
            check("encode-live-com-como", !sp_encode(mk(kSpLive, 10004, 0, 1), SpDir::ToClient, buf, sizeof buf, &n));
            check("encode-live-com-valor", !sp_encode(mk(kSpLive, 10004, 0, 0, 1), SpDir::ToClient, buf, sizeof buf, &n));
            check("encode-live-estado-2", !sp_encode(mk(kSpLive, 10004, 0, 0, 0, 2), SpDir::ToClient, buf, sizeof buf, &n));
            check("encode-live-direcao-errada", !sp_encode(mk(kSpLive, 10004), SpDir::ToServer, buf, sizeof buf, &n));
            check("encode-live-buffer-15-recusa", !sp_encode(mk(kSpLive, 10004), SpDir::ToClient, buf, 15, &n));
            check("encode-live-buffer-16-aceita", sp_encode(mk(kSpLive, 10004), SpDir::ToClient, buf, 16, &n) && n == 16);
            check("tamanho-live", sp_msg_size(kSpLive, SpDir::ToClient) == 16 && sp_msg_size(kSpLive, SpDir::ToServer) == 0);
        }
        check("tamanhos-por-tipo", sp_msg_size(kSpSpawn, SpDir::ToServer) == 12 && sp_msg_size(kSpKill, SpDir::ToServer) == 12 &&
                                       sp_msg_size(kSpResult, SpDir::ToClient) == 16 && sp_msg_size(kSpExited, SpDir::ToClient) == 20 &&
                                       sp_msg_size(kSpSetState, SpDir::ToServer) == 16 && sp_msg_size(kSpSetState, SpDir::ToClient) == 0 &&
                                       sp_msg_size(kSpSpawn, SpDir::ToClient) == 0 && sp_msg_size(kSpKill, SpDir::ToClient) == 0 &&
                                       sp_msg_size(kSpResult, SpDir::ToServer) == 0 && sp_msg_size(kSpExited, SpDir::ToServer) == 0);
    }

    // fuzzer: nunca quebra; o que for aceito e canonico (reescreve os mesmos bytes)
    {
        bool ok = true;
        size_t accepted = 0;
        static const uint32_t types[] = {kSpSpawn, kSpKill, kSpSetState, kSpResult, kSpExited};
        for (int i = 0; i < 300000; i++) {
            uint8_t b[40];
            size_t len;
            if (rnd() % 2) {  // quase valida: mensagem boa com bytes trocados
                const uint32_t type = types[rnd() % 5];
                len = sp_msg_size(type, dir_of(type));
                put32(b, type);
                put32(b + 4, uint32_t(len));
                for (size_t k = 8; k < len; k++) b[k] = uint8_t(rnd() % 3 == 0 ? rnd() : 0);
                if (rnd() % 3 == 0) b[rnd() % len] = uint8_t(rnd());
                if (rnd() % 8 == 0) len = rnd() % (sizeof b);
            } else {
                len = rnd() % sizeof b;
                for (size_t k = 0; k < len; k++) b[k] = uint8_t(rnd());
            }
            for (SpDir d : {SpDir::ToServer, SpDir::ToClient}) {
                SpMsg m;
                const SpDecodeError e = sp_decode(b, len, uint32_t(rnd() % 4 == 0), d, &m);
                if (e != SpDecodeError::Ok) {
                    ok = ok && zero(m);
                    continue;
                }
                accepted++;
                uint8_t again[kSpMaxSize];
                size_t k2 = 0;
                ok = ok && sp_encode(m, d, again, sizeof again, &k2) && k2 == len && memcmp(again, b, len) == 0;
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
