// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "msg.h"

#include <initializer_list>
#include <stdio.h>
#include <string.h>

static int failures = 0;

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct Sample {
    Msg m;
    Dir d;
};
static Sample S[32];
static size_t NS = 0;

static void add(uint32_t t, std::initializer_list<int64_t> vals) {
    Sample& s = S[NS++];
    memset(&s, 0, sizeof s);
    s.m.type = t;
    size_t i = 0;
    for (int64_t x : vals) s.m.v[i++] = x;
    s.d = t < 100 ? Dir::ToServer : Dir::ToClient;
}

static Msg mk(uint32_t t, std::initializer_list<int64_t> vals) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = t;
    size_t i = 0;
    for (int64_t x : vals) m.v[i++] = x;
    return m;
}

static bool same(const Msg& a, const Msg& b) {
    if (a.type != b.type) return false;
    for (uint32_t i = 0; i < kMsgMaxFields; i++)
        if (a.v[i] != b.v[i]) return false;
    return true;
}

static size_t field_off(const MsgSpec* s, uint32_t idx) {
    size_t off = kMsgHeader;
    for (uint32_t i = 0; i < idx; i++) off += s->f[i].kind == FieldKind::U64 ? 8 : 4;
    return off;
}

static void patch32(uint8_t* b, size_t off, uint32_t v) {
    for (int i = 0; i < 4; i++) b[off + i] = uint8_t(v >> (8 * i));
}

static void patch64(uint8_t* b, size_t off, uint64_t v) {
    for (int i = 0; i < 8; i++) b[off + i] = uint8_t(v >> (8 * i));
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return rs;
}

static DecodeError dec(const uint8_t* b, size_t n, uint32_t nfds, Dir d) {
    Msg m;
    return msg_decode(b, n, nfds, d, &m);
}

// Invariante: se decodificou, a mensagem e canonica (reencoda igual).
static bool canonical_ok(const uint8_t* b, size_t n, uint32_t nfds, Dir d) {
    Msg m;
    if (msg_decode(b, n, nfds, d, &m) != DecodeError::Ok) return true;
    uint8_t again[kMsgMaxSize];
    size_t k = 0;
    return msg_check(m, d) && nfds == msg_required_fds(m) && msg_encode(m, d, again, sizeof again, &k) &&
           k == n && memcmp(again, b, n) == 0;
}

int main() {
    add(kMsgHello, {2, 0});
    add(kMsgCreateWindow, {1080, 2400, 3});
    add(kMsgResize, {1, 720, 1280});
    add(kMsgTxnBegin, {});
    add(kMsgTxnEnd, {});
    add(kMsgCommit, {1, 1, 2, 10, 20, 100, 200, 1});
    add(kMsgMove, {1, -5, 10});
    add(kMsgSetOpacity, {1, 128});
    add(kMsgAnimate, {1, 1, 100, 200, 300, 1});
    add(kMsgRequestFrame, {1});
    add(kMsgDestroyWindow, {1});
    add(kMsgWelcome, {2, 0, 1080, 2400, 60000, 300, 3});
    add(kMsgWindowBuffers, {1, 1, 1080, 2400, 4352, 3});
    add(kMsgBufferReleased, {1, 1, 2});
    add(kMsgFrame, {1, 7, 16666666});
    add(kMsgError, {1});
    add(kMsgScreenChanged, {1080, 2400, 1, 60000});
    add(kMsgTrim, {});
    add(kMsgBuffersReclaimed, {1});
    add(kMsgTouch, {1, 3, 1, -100, 2000, 5000000000ll});
    add(kMsgKey, {1, 30, 1, 2, 123456789});
    add(kMsgTextFocus, {1, 1});
    add(kMsgTextInput, {0xE7});
    add(kMsgText, {1, 0x1F600});
    add(kMsgKeyboard, {1, 320});
    add(kMsgTextShow, {1});
    add(kMsgNavBack, {});

    // ---- a tabela ----
    {
        bool ok = true;
        for (size_t i = 0; i < msg_spec_count(); i++) {
            const MsgSpec* s = msg_spec_at(i);
            ok = ok && s->nfields <= kMsgMaxFields &&
                 kMsgHeader + msg_body_size(*s) <= kMsgMaxSize &&
                 (s->type < 100) == (s->dir == Dir::ToServer);
            for (size_t j = i + 1; j < msg_spec_count(); j++) ok = ok && msg_spec_at(j)->type != s->type;
            for (uint32_t k = 0; k < s->nfields; k++) ok = ok && s->f[k].min <= s->f[k].max;
        }
        check("tabela-consistente", ok);
        check("27-tipos", msg_spec_count() == 27 && NS == 27);
        check("texto-recusa-controle-e-substituto", !msg_check(mk(kMsgTextInput, {9}), Dir::ToServer) && !msg_check(mk(kMsgTextInput, {127}), Dir::ToServer) &&
                                                      !msg_check(mk(kMsgTextInput, {0xD800}), Dir::ToServer) && !msg_check(mk(kMsgText, {1, 31}), Dir::ToClient) &&
                                                      msg_check(mk(kMsgTextInput, {kTextEnter}), Dir::ToServer));
        bool all = true;
        for (size_t i = 0; i < NS; i++) all = all && msg_spec(S[i].m.type, S[i].d) != nullptr;
        check("todo-tipo-tem-exemplo", all);
    }

    // ---- ida e volta de cada tipo ----
    {
        bool ok = true;
        for (size_t i = 0; i < NS; i++) {
            const Sample& s = S[i];
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            Msg back;
            const bool good = msg_check(s.m, s.d) && msg_encode(s.m, s.d, b, sizeof b, &n) &&
                              n == kMsgHeader + msg_body_size(*msg_spec(s.m.type, s.d)) &&
                              msg_decode(b, n, msg_required_fds(s.m), s.d, &back) == DecodeError::Ok &&
                              same(back, s.m) && canonical_ok(b, n, msg_required_fds(s.m), s.d);
            if (!good) printf("   ida e volta falhou: tipo %u\n", s.m.type);
            ok = ok && good;
        }
        check("ida-e-volta-de-todos", ok);
    }
    {
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        check("cap-pequeno", !msg_encode(S[0].m, S[0].d, b, 15, &n) && n == 0);
        check("cap-exato", msg_encode(S[0].m, S[0].d, b, 16, &n) && n == 16);
        bool opp = true;
        for (size_t i = 0; i < NS; i++) {
            const Dir other = S[i].d == Dir::ToServer ? Dir::ToClient : Dir::ToServer;
            size_t k = 0;
            opp = opp && !msg_encode(S[i].m, other, b, sizeof b, &k) && !msg_check(S[i].m, other);
            msg_encode(S[i].m, S[i].d, b, sizeof b, &k);
            opp = opp && dec(b, k, msg_required_fds(S[i].m), other) == DecodeError::UnknownType;
        }
        check("direcao-errada", opp);
        Msg dirty = S[0].m;
        dirty.v[5] = 1;  // campo alem do ultimo usado
        check("campo-sobrando-recusado", !msg_check(dirty, Dir::ToServer));
    }

    // ---- cabecalho ----
    {
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        msg_encode(S[0].m, S[0].d, b, sizeof b, &n);  // HELLO, 16 bytes
        check("vazio", dec(b, 0, 0, Dir::ToServer) == DecodeError::TooShort);
        check("sete-bytes", dec(b, 7, 0, Dir::ToServer) == DecodeError::TooShort);
        check("truncada", dec(b, n - 1, 0, Dir::ToServer) == DecodeError::BadLength);
        b[n] = 0;
        check("byte-a-mais", dec(b, n + 1, 0, Dir::ToServer) == DecodeError::BadLength);
        uint8_t c[kMsgMaxSize];
        memcpy(c, b, n);
        patch32(c, 4, 15);
        check("tamanho-15", dec(c, n, 0, Dir::ToServer) == DecodeError::BadLength);
        patch32(c, 4, 17);
        check("tamanho-17", dec(c, n, 0, Dir::ToServer) == DecodeError::BadLength);
        patch32(c, 4, 0);
        check("tamanho-0", dec(c, n, 0, Dir::ToServer) == DecodeError::BadLength);
        uint8_t big[kMsgMaxSize + 8];
        memset(big, 0, sizeof big);
        patch32(big, 0, kMsgHello);
        patch32(big, 4, kMsgMaxSize + 8);
        check("tamanho-acima-do-maximo", dec(big, kMsgMaxSize + 8, 0, Dir::ToServer) == DecodeError::BadLength);

        uint8_t h[8];
        const uint32_t unknown[] = {0, 11, 16, 17, 100, 105, 115, 200, 0xFFFFFFFFu};
        bool ok = true;
        for (uint32_t t : unknown) {
            patch32(h, 0, t);
            patch32(h, 4, 8);
            ok = ok && dec(h, 8, 0, Dir::ToServer) == DecodeError::UnknownType &&
                 dec(h, 8, 0, Dir::ToClient) == DecodeError::UnknownType;
        }
        check("tipos-desconhecidos", ok);
        patch32(h, 0, kMsgHello);
        patch32(h, 4, 8);
        check("corpo-faltando", dec(h, 8, 0, Dir::ToServer) == DecodeError::BadLength);
    }

    // ---- fds ----
    {
        bool ok = true;
        for (size_t i = 0; i < NS; i++) {
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            msg_encode(S[i].m, S[i].d, b, sizeof b, &n);
            const uint32_t need = msg_required_fds(S[i].m);
            for (uint32_t f = 0; f <= 4; f++) {
                const DecodeError e = dec(b, n, f, S[i].d);
                ok = ok && (f == need ? e == DecodeError::Ok : e == DecodeError::BadFds);
            }
        }
        check("fds-exatos-para-todos", ok);
        Msg c0 = S[5].m;
        c0.v[kCommitFlags] = 0;
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        msg_encode(c0, Dir::ToServer, b, sizeof b, &n);
        check("commit-sem-fence-nao-aceita-fd",
              dec(b, n, 0, Dir::ToServer) == DecodeError::Ok && dec(b, n, 1, Dir::ToServer) == DecodeError::BadFds);
        check("fds-necessarios", msg_required_fds(S[5].m) == 1 && msg_required_fds(c0) == 0 &&
                                     msg_required_fds(mk(kMsgWindowBuffers, {})) == 3);
    }

    // ---- limites de cada campo (guiado pela tabela) ----
    {
        bool ok = true;
        int cases = 0;
        for (size_t si = 0; si < NS; si++) {
            const Sample& s = S[si];
            const MsgSpec* sp = msg_spec(s.m.type, s.d);
            uint8_t base[kMsgMaxSize];
            size_t n = 0;
            msg_encode(s.m, s.d, base, sizeof base, &n);
            const uint32_t need = msg_required_fds(s.m);
            for (uint32_t i = 0; i < sp->nfields; i++) {
                const FieldSpec& f = sp->f[i];
                const size_t off = field_off(sp, i);
                uint8_t b[kMsgMaxSize];
                auto tryv = [&](bool is64, uint64_t raw, const char* what) {
                    memcpy(b, base, n);
                    if (is64) patch64(b, off, raw);
                    else patch32(b, off, uint32_t(raw));
                    cases++;
                    const DecodeError e = dec(b, n, need, s.d);
                    if (e != DecodeError::BadField) {
                        printf("   %s campo %u de %s aceito (erro %d)\n", what, i, sp->name, int(e));
                        ok = false;
                    }
                };
                if (f.kind == FieldKind::U32) {
                    if (f.min > 0) tryv(false, uint64_t(f.min - 1), "abaixo");
                    if (f.max < 0xFFFFFFFF) tryv(false, uint64_t(f.max + 1), "acima");
                } else if (f.kind == FieldKind::I32) {
                    if (f.min > INT32_MIN) tryv(false, uint32_t(int32_t(f.min - 1)), "abaixo");
                    if (f.max < INT32_MAX) tryv(false, uint32_t(int32_t(f.max + 1)), "acima");
                } else {
                    tryv(true, 0x8000000000000000ull, "acima");
                    tryv(true, 0xFFFFFFFFFFFFFFFFull, "acima");
                }
            }
        }
        printf("   %d casos de limite\n", cases);
        check("limites-de-todos-os-campos", ok && cases > 60);
    }

    // ---- regras entre campos ----
    {
        auto bad = [](const Msg& m, Dir d) {
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            return !msg_check(m, d) && !msg_encode(m, d, b, sizeof b, &n);
        };
        auto good = [](const Msg& m, Dir d) {
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            return msg_encode(m, d, b, sizeof b, &n) &&
                   dec(b, n, msg_required_fds(m), d) == DecodeError::Ok;
        };
        const Dir S2 = Dir::ToServer, C2 = Dir::ToClient;
        check("commit-x+l-estoura", bad(mk(kMsgCommit, {1, 0, 0, 16000, 0, 500, 1, 0}), S2));
        check("commit-y+a-estoura", bad(mk(kMsgCommit, {1, 0, 0, 0, 16000, 1, 500, 0}), S2));
        check("commit-no-limite", good(mk(kMsgCommit, {1, 0, 0, 16383, 0, 1, 1, 0}), S2) &&
                                      good(mk(kMsgCommit, {1, 0, 0, 0, 0, 16384, 16384, 0}), S2));
        check("commit-x-negativo", bad(mk(kMsgCommit, {1, 0, 0, -1, 0, 1, 1, 0}), S2));
        check("anim-opacidade-256", bad(mk(kMsgAnimate, {1, 2, 256, 0, 100, 0}), S2));
        check("anim-opacidade-y", bad(mk(kMsgAnimate, {1, 2, 10, 1, 100, 0}), S2));
        check("anim-opacidade-255", good(mk(kMsgAnimate, {1, 2, 255, 0, 100, 0}), S2));
        check("anim-escala-0", bad(mk(kMsgAnimate, {1, 3, 0, 0, 100, 0}), S2));
        check("anim-escala-10001", bad(mk(kMsgAnimate, {1, 3, 10001, 0, 100, 0}), S2));
        check("anim-escala-ok", good(mk(kMsgAnimate, {1, 3, 1000, 0, 100, 1}), S2));
        check("anim-posicao-livre", good(mk(kMsgAnimate, {1, 1, -100, 300, 100, 0}), S2));
        check("stride-nao-multiplo-de-64", bad(mk(kMsgWindowBuffers, {1, 1, 1080, 2400, 4350, 3}), C2));
        check("stride-menor-que-4l", bad(mk(kMsgWindowBuffers, {1, 1, 1080, 2400, 4288, 3}), C2));
        check("stride-ok", good(mk(kMsgWindowBuffers, {1, 1, 1080, 2400, 4352, 3}), C2));
    }

    // ---- canal de entrada (inputd -> DDS) ----
    {
        check("input-tabela-2", msg_spec_count(Chan::Input) == 2 && kInTouch == 1 && kInKey == 2 && kMaxTouchIds == 10 && kNormMax == 65535);
        const Msg t = mk(kInTouch, {3, kTouchMove, 65535, 0, 123456789012ll}), k = mk(kInKey, {767, kKeyRepeat, 5});
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        Msg out;
        bool rt = msg_encode(Chan::Input, t, Dir::ToServer, b, sizeof b, &n) && n == 8 + 4 * 4 + 8 &&
                  msg_decode(Chan::Input, b, n, 0, Dir::ToServer, &out) == DecodeError::Ok && same(out, t);
        rt = rt && msg_encode(Chan::Input, k, Dir::ToServer, b, sizeof b, &n) && n == 8 + 4 * 2 + 8 &&
             msg_decode(Chan::Input, b, n, 0, Dir::ToServer, &out) == DecodeError::Ok && same(out, k);
        check("input-ida-e-volta", rt);
        auto bad = [](const Msg& m) {
            uint8_t bb[kMsgMaxSize];
            size_t nn = 0;
            return !msg_encode(Chan::Input, m, Dir::ToServer, bb, sizeof bb, &nn);
        };
        check("input-limites", bad(mk(kInTouch, {10, 0, 0, 0, 0})) && bad(mk(kInTouch, {0, 4, 0, 0, 0})) && bad(mk(kInTouch, {0, 0, 65536, 0, 0})) &&
                                   bad(mk(kInTouch, {0, 0, 0, 65536, 0})) && bad(mk(kInTouch, {0, 0, 0, 0, -1})) && bad(mk(kInKey, {0, 0, 0})) &&
                                   bad(mk(kInKey, {768, 0, 0})) && bad(mk(kInKey, {1, 3, 0})) && !bad(mk(kInTouch, {9, 3, 65535, 65535, 0})) &&
                                   !bad(mk(kInKey, {1, 2, 0})));
        msg_encode(Chan::Input, t, Dir::ToServer, b, sizeof b, &n);
        check("input-nao-aceita-fd", msg_decode(Chan::Input, b, n, 1, Dir::ToServer, &out) == DecodeError::BadFds);
        check("input-so-vai-para-o-servidor", !msg_encode(Chan::Input, t, Dir::ToClient, b, sizeof b, &n) && msg_spec(Chan::Input, kInTouch, Dir::ToClient) == nullptr);
        // o mesmo numero em outra tabela e outra mensagem: o canal errado nao decodifica
        msg_encode(Chan::Input, t, Dir::ToServer, b, sizeof b, &n);
        check("input-no-canal-dos-apps-cai-fora", msg_decode(Chan::App, b, n, 0, Dir::ToServer, &out) != DecodeError::Ok);
        msg_encode(mk(kMsgHello, {2, 0}), Dir::ToServer, b, sizeof b, &n);
        check("hello-no-canal-de-entrada-cai-fora", msg_decode(Chan::Input, b, n, 0, Dir::ToServer, &out) != DecodeError::Ok);
        // TOUCH e KEY (para o app): coordenadas negativas e fora da janela valem
        check("touch-aceita-coordenada-negativa", [&] {
            uint8_t bb[kMsgMaxSize];
            size_t nn = 0;
            return msg_encode(mk(kMsgTouch, {7, 9, 3, -65536, 65536, 0}), Dir::ToClient, bb, sizeof bb, &nn) &&
                   !msg_encode(mk(kMsgTouch, {7, 10, 0, 0, 0, 0}), Dir::ToClient, bb, sizeof bb, &nn) &&
                   !msg_encode(mk(kMsgTouch, {0, 0, 0, 0, 0, 0}), Dir::ToClient, bb, sizeof bb, &nn) &&
                   !msg_encode(mk(kMsgKey, {7, 1, 3, 0, 0}), Dir::ToClient, bb, sizeof bb, &nn) &&
                   !msg_encode(mk(kMsgKey, {7, 1, 1, 16, 0}), Dir::ToClient, bb, sizeof bb, &nn) &&
                   msg_encode(mk(kMsgKey, {7, 767, 2, 15, 0}), Dir::ToClient, bb, sizeof bb, &nn);
        }());
    }

    // ---- fuzzer: bytes aleatorios e mensagens validas mutadas ----
    {
        bool inv = true;
        long okA = 0, okB = 0;
        for (int it = 0; it < 200000; it++) {
            uint8_t b[320];
            const size_t n = rnd() % 301;
            for (size_t i = 0; i < n; i++) b[i] = uint8_t(rnd());
            if (n >= 8 && rnd() % 2) {  // cabecalho plausivel
                const Sample& s = S[rnd() % NS];
                patch32(b, 0, s.m.type);
                patch32(b, 4, uint32_t(n));
            }
            const Dir d = rnd() % 2 ? Dir::ToServer : Dir::ToClient;
            const uint32_t nf = uint32_t(rnd() % 5);
            if (dec(b, n, nf, d) == DecodeError::Ok) okA++;
            inv = inv && canonical_ok(b, n, nf, d);
        }
        static const uint32_t special[] = {0, 1, 2, 3, 63, 64, 255, 256, 16383, 16384, 16385,
                                           65535, 65536, 65537, 0x7FFFFFFFu, 0x80000000u, 0xFFFFFFFFu};
        for (int it = 0; it < 100000; it++) {
            const Sample& s = S[rnd() % NS];
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            msg_encode(s.m, s.d, b, sizeof b, &n);
            const int muts = 1 + int(rnd() % 3);
            for (int k = 0; k < muts; k++) {
                if (n > 8 && rnd() % 2) {
                    const size_t slot = (n - 8) / 4;
                    patch32(b, 8 + 4 * (rnd() % slot), special[rnd() % (sizeof special / sizeof special[0])]);
                } else {
                    b[rnd() % n] ^= uint8_t(1u << (rnd() % 8));
                }
            }
            for (uint32_t nf = 0; nf <= 3; nf++) {
                if (dec(b, n, nf, s.d) == DecodeError::Ok) okB++;
                inv = inv && canonical_ok(b, n, nf, s.d);
            }
        }
        printf("   fuzzer: %ld aceitas (aleatorio), %ld aceitas (mutadas)\n", okA, okB);
        check("fuzzer-invariantes", inv);
        check("fuzzer-alcanca-mensagens-validas", okB > 1000);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
