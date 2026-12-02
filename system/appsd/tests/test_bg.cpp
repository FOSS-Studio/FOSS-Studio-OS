// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regras do trabalho em segundo plano (bg.h).
#include "bg.h"
#include "../../../sdk/app/lib/manifest.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0xD1B54A32D192ED03ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static BgApp app(uint8_t declared, uint8_t active = 0) {
    BgApp a;
    a.declared = declared;
    a.active = active;
    return a;
}
static BgMsg msg(uint32_t type, uint32_t kind, uint32_t code = 0) {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.kind = kind;
    m.code = code;
    return m;
}

constexpr uint8_t AUDIO = 1u << kBgAudio, TRANSFER = 1u << kBgTransfer, BOTH = AUDIO | TRANSFER;

int main() {
    // os bits de permissao sao os do manifesto
    check("bit-audio-igual-ao-manifesto", kBgPermAudio == uint16_t(PermBackgroundAudio));
    check("bit-transfer-igual-ao-manifesto", kBgPermTransfer == uint16_t(PermBackgroundTransfer));
    check("declarado-sem-permissao", bg_declared_from_permissions(0) == 0);
    check("declarado-audio", bg_declared_from_permissions(kBgPermAudio) == AUDIO);
    check("declarado-transfer", bg_declared_from_permissions(kBgPermTransfer) == TRANSFER);
    check("declarado-os-dois", bg_declared_from_permissions(kBgPermAudio | kBgPermTransfer) == BOTH);
    check("declarado-ignora-outras-permissoes",
          bg_declared_from_permissions(uint16_t(0xFFFF & ~(kBgPermAudio | kBgPermTransfer))) == 0);
    check("declarado-todas-as-permissoes", bg_declared_from_permissions(0x7FF) == BOTH);

    // BEGIN: a matriz de casos
    {
        BgApp a = app(BOTH);
        check("begin-em-primeiro-plano", bg_begin(&a, true, kBgAudio) == kBgOk && a.active == AUDIO);
        check("begin-segundo-tipo", bg_begin(&a, true, kBgTransfer) == kBgOk && a.active == BOTH);
    }
    {
        BgApp a = app(BOTH);
        check("begin-em-cache-sem-trabalho-recusa", bg_begin(&a, false, kBgAudio) == kBgNotAllowed && a.active == 0);
    }
    {
        BgApp a = app(BOTH, AUDIO);
        check("begin-em-segundo-plano-com-trabalho-vale", bg_begin(&a, false, kBgTransfer) == kBgOk && a.active == BOTH);
    }
    {
        BgApp a = app(AUDIO);
        check("tipo-nao-declarado", bg_begin(&a, true, kBgTransfer) == kBgNotDeclared && a.active == 0);
        check("nao-declarado-vence-nao-permitido", bg_begin(&a, false, kBgTransfer) == kBgNotDeclared);
        BgApp b = app(0);
        check("sem-declaracao-nenhum-tipo", bg_begin(&b, true, kBgAudio) == kBgNotDeclared);
    }
    {
        BgApp a = app(BOTH);
        check("tipo-desconhecido-2", bg_begin(&a, true, 2) == kBgUnknownKind);
        check("tipo-desconhecido-enorme", bg_begin(&a, true, 0xFFFFFFFFu) == kBgUnknownKind);
        check("desconhecido-vence-tudo", bg_begin(&a, false, 7) == kBgUnknownKind && a.active == 0);
    }
    {
        BgApp a = app(BOTH, AUDIO);
        check("begin-repetido-responde-0", bg_begin(&a, true, kBgAudio) == kBgOk && a.active == AUDIO);
        check("begin-repetido-em-segundo-plano", bg_begin(&a, false, kBgAudio) == kBgOk && a.active == AUDIO);
    }

    // END
    {
        BgApp a = app(BOTH, BOTH);
        bg_end(&a, kBgAudio);
        check("end-desliga-um-tipo", a.active == TRANSFER);
        bg_end(&a, kBgAudio);
        check("end-repetido-e-ignorado", a.active == TRANSFER);
        bg_end(&a, 2);
        bg_end(&a, 0xFFFFFFFFu);
        check("end-de-tipo-desconhecido-e-ignorado", a.active == TRANSFER && a.declared == BOTH);
        bg_end(&a, kBgTransfer);
        check("end-do-ultimo-tipo", a.active == 0);
        BgApp b = app(0);
        bg_end(&b, kBgAudio);
        check("end-sem-nada-ativo", b.active == 0);
    }

    // classes
    {
        check("classe-primeiro-plano", bg_class(app(BOTH, AUDIO), true) == AppClass::Foreground);
        check("classe-primeiro-plano-sem-trabalho", bg_class(app(BOTH), true) == AppClass::Foreground);
        check("classe-trabalho", bg_class(app(BOTH, TRANSFER), false) == AppClass::Working);
        check("classe-cache", bg_class(app(BOTH), false) == AppClass::Cached);
        check("classe-cache-sem-declaracao", bg_class(app(0), false) == AppClass::Cached);
    }

    // um roteiro de ponta a ponta
    {
        BgApp a = app(BOTH);
        bool fg = true;
        bool ok = bg_begin(&a, fg, kBgAudio) == kBgOk;
        fg = false;  // o usuario sai do app
        ok = ok && bg_class(a, fg) == AppClass::Working;
        ok = ok && bg_begin(&a, fg, kBgTransfer) == kBgOk;  // ja tem trabalho ativo
        bg_end(&a, kBgAudio);
        ok = ok && bg_class(a, fg) == AppClass::Working;
        bg_end(&a, kBgTransfer);
        ok = ok && bg_class(a, fg) == AppClass::Cached;
        ok = ok && bg_begin(&a, fg, kBgAudio) == kBgNotAllowed;  // cache nao acorda sozinho
        fg = true;
        ok = ok && bg_begin(&a, fg, kBgAudio) == kBgOk;
        check("roteiro-completo", ok);
    }

    // bg_handle
    {
        BgApp a = app(BOTH);
        BgMsg reply;
        bool has = false;
        bool keep = bg_handle(&a, true, msg(kBgBegin, kBgAudio), &reply, &has);
        check("handle-begin-responde-result", keep && has && reply.type == kBgResult && reply.kind == kBgAudio && reply.code == kBgOk && a.active == AUDIO);
        keep = bg_handle(&a, false, msg(kBgBegin, 9), &reply, &has);
        check("handle-begin-tipo-desconhecido", keep && has && reply.kind == 9 && reply.code == kBgUnknownKind);
        keep = bg_handle(&a, true, msg(kBgEnd, kBgAudio), &reply, &has);
        check("handle-end-nao-responde", keep && !has && a.active == 0 && reply.type == 0);
        keep = bg_handle(&a, true, msg(kBgEnd, kBgAudio), &reply, &has);
        check("handle-end-repetido-nao-derruba", keep && !has);
        keep = bg_handle(&a, false, msg(kBgBegin, kBgTransfer), &reply, &has);
        check("handle-begin-recusado-responde-2", keep && has && reply.code == kBgNotAllowed);
        keep = bg_handle(&a, true, msg(kBgResult, 0, 0), &reply, &has);
        check("handle-result-do-app-derruba", !keep && !has);
        keep = bg_handle(&a, true, msg(77, 0), &reply, &has);
        check("handle-tipo-estranho-derruba", !keep && !has && a.active == 0);
    }

    // modelo de referencia: operacoes aleatorias comparadas com uma conta feita a parte
    {
        bool ok = true;
        size_t begins_ok = 0, refused = 0;
        for (int round = 0; round < 2000 && ok; round++) {
            const uint8_t decl = uint8_t(rnd() % 4);
            BgApp a = app(decl);
            bool ref[2] = {false, false};
            bool fg = rnd() & 1;
            for (int step = 0; step < 60 && ok; step++) {
                const uint32_t op = uint32_t(rnd() % 4);
                const uint32_t kind = (rnd() % 5 == 0) ? uint32_t(rnd()) : uint32_t(rnd() % 2);
                if (op == 0) {
                    fg = !fg;  // o usuario troca de app
                } else if (op == 1 || op == 2) {
                    const bool any = ref[0] || ref[1];
                    uint32_t want;
                    if (kind >= 2) want = kBgUnknownKind;
                    else if (!((decl >> kind) & 1)) want = kBgNotDeclared;
                    else if (ref[kind]) want = kBgOk;
                    else if (!fg && !any) want = kBgNotAllowed;
                    else { want = kBgOk; ref[kind] = true; }
                    const uint32_t got = bg_begin(&a, fg, kind);
                    ok = ok && got == want;
                    got == kBgOk ? begins_ok++ : refused++;
                } else {
                    if (kind < 2) ref[kind] = false;
                    bg_end(&a, kind);
                }
                ok = ok && ((a.active >> 0) & 1) == uint8_t(ref[0]) && ((a.active >> 1) & 1) == uint8_t(ref[1]);
                ok = ok && (a.active & ~a.declared) == 0 && a.active <= BOTH;
                const AppClass c = bg_class(a, fg);
                const AppClass wantc = fg ? AppClass::Foreground : ((ref[0] || ref[1]) ? AppClass::Working : AppClass::Cached);
                ok = ok && c == wantc;
            }
        }
        printf("   modelo: %zu begins aceitos, %zu recusados\n", begins_ok, refused);
        check("modelo-de-referencia", ok && begins_ok > 5000 && refused > 5000);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
