// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Limites de memoria do cgroup de cada app (applimits.h).
#include "applimits.h"

#include <initializer_list>
#include <stdio.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static const uint64_t MiB = uint64_t(1) << 20;

int main() {
    MemLimits l;

    // os valores da tabela de docs/appsd.md (8 GB bate com o exemplo da pagina do Android)
    check("8-GiB-primeiro-plano", mem_limits(8192 * MiB, kSpForeground, &l) && l.max == 5120 * MiB && l.high == 4608 * MiB);
    check("8-GiB-segundo-plano", mem_limits(8192 * MiB, kSpBackground, &l) && l.max == 5120 * MiB && l.high == (3072 * MiB) * 9 / 10);
    check("8-GiB-segundo-plano-arredonda-para-2765-MiB", l.high / MiB == 2764);
    check("4-GiB-primeiro-plano", mem_limits(4096 * MiB, kSpForeground, &l) && l.max == 2560 * MiB && l.high == 2304 * MiB);
    check("4-GiB-segundo-plano", mem_limits(4096 * MiB, kSpBackground, &l) && l.max == 2560 * MiB && l.high == (1536 * MiB) * 9 / 10 && l.high / MiB == 1382);
    check("16-GiB-primeiro-plano", mem_limits(16384 * MiB, kSpForeground, &l) && l.max == 10240 * MiB && l.high == 9216 * MiB);
    check("16-GiB-segundo-plano", mem_limits(16384 * MiB, kSpBackground, &l) && l.max == 10240 * MiB && l.high / MiB == 5529);

    // todos os limites juntos
    {
        AppLimits a;
        check("app-limits-primeiro-plano", app_limits(8192 * MiB, kSpForeground, &a) && a.mem_max == 5120 * MiB && a.mem_high == 4608 * MiB &&
                                               a.cpu_weight == 100 && a.pids_max == 4096 && a.nofile == 32768);
        check("app-limits-segundo-plano", app_limits(8192 * MiB, kSpBackground, &a) && a.mem_max == 5120 * MiB && a.cpu_weight == 20 &&
                                              a.pids_max == 4096 && a.nofile == 32768);
        MemLimits m;
        bool same = true;
        for (uint32_t st : {uint32_t(kSpForeground), uint32_t(kSpBackground)}) {
            same = same && app_limits(4096 * MiB, st, &a) && mem_limits(4096 * MiB, st, &m) && a.mem_max == m.max && a.mem_high == m.high;
        }
        check("app-limits-concorda-com-mem-limits", same);
        check("peso-de-fundo-menor-que-o-de-frente", kCpuWeightBackground < kCpuWeightForeground);
        check("pesos-na-faixa-do-cgroup", kCpuWeightBackground >= kCpuWeightMin && kCpuWeightForeground <= kCpuWeightMax);
        check("nofile-do-android", kNofile == 32768);
        check("app-limits-memoria-invalida-zera", !app_limits(kMemTotalMin - 1, kSpForeground, &a) && a.mem_max == 0 && a.mem_high == 0 &&
                                                      a.cpu_weight == 0 && a.pids_max == 0 && a.nofile == 0);
        check("app-limits-estado-invalido-zera", !app_limits(8192 * MiB, 2, &a) && a.mem_max == 0 && a.cpu_weight == 0 && a.pids_max == 0 && a.nofile == 0);
        check("app-limits-acima-do-maximo-zera", !app_limits(kMemTotalMax + 1, kSpBackground, &a) && a.nofile == 0 && a.pids_max == 0);
        bool ok = true;
        for (uint64_t t : {uint64_t(64 * MiB), uint64_t(8192 * MiB), uint64_t(1) << 40}) {
            AppLimits f, b;
            ok = ok && app_limits(t, kSpForeground, &f) && app_limits(t, kSpBackground, &b) && f.pids_max == b.pids_max && f.nofile == b.nofile &&
                 f.mem_max == b.mem_max && f.cpu_weight > b.cpu_weight && b.mem_high < f.mem_high;
        }
        check("so-memoria-alta-e-cpu-mudam-com-o-estado", ok);
    }

    // o teto duro e o mesmo nos dois estados
    {
        bool ok = true;
        for (uint64_t t : {uint64_t(64 * MiB), uint64_t(100 * MiB), uint64_t(1000 * MiB), uint64_t(3500 * MiB), uint64_t(8192 * MiB), uint64_t(1) << 40}) {
            MemLimits f, b;
            ok = ok && mem_limits(t, kSpForeground, &f) && mem_limits(t, kSpBackground, &b) && f.max == b.max && b.high < f.high;
        }
        check("teto-duro-igual-nos-dois-estados", ok);
    }

    // bordas e erros
    check("minimo-vale", mem_limits(kMemTotalMin, kSpForeground, &l) && l.max > 0 && l.high > 0);
    check("abaixo-do-minimo-recusa-e-zera", !mem_limits(kMemTotalMin - 1, kSpForeground, &l) && l.max == 0 && l.high == 0);
    check("zero-recusa", !mem_limits(0, kSpForeground, &l) && l.max == 0 && l.high == 0);
    check("maximo-vale", mem_limits(kMemTotalMax, kSpBackground, &l) && l.max > 0);
    check("acima-do-maximo-recusa", !mem_limits(kMemTotalMax + 1, kSpForeground, &l) && l.max == 0 && l.high == 0);
    check("uint64-maximo-recusa", !mem_limits(~0ull, kSpBackground, &l) && l.max == 0);
    check("estado-2-recusa", !mem_limits(8192 * MiB, 2, &l) && l.max == 0 && l.high == 0);
    check("estado-enorme-recusa", !mem_limits(8192 * MiB, 0xFFFFFFFFu, &l) && l.max == 0);

    // modelo de referencia com contas de 128 bits e propriedades
    {
        bool ok = true;
        for (int i = 0; i < 300000 && ok; i++) {
            const uint64_t span = kMemTotalMax - kMemTotalMin;
            uint64_t t;
            switch (rnd() % 3) {
            case 0: t = kMemTotalMin + rnd() % (8192 * MiB); break;
            case 1: t = kMemTotalMin + rnd() % (span + 1); break;
            default: t = (kMemTotalMin + rnd() % (64 * 1024)) * MiB; if (t > kMemTotalMax) t = kMemTotalMax; break;
            }
            for (uint32_t st : {uint32_t(kSpForeground), uint32_t(kSpBackground)}) {
                MemLimits m;
                ok = ok && mem_limits(t, st, &m);
                const unsigned __int128 T = t;
                const unsigned __int128 mx = T * 5 / 8;
                const unsigned __int128 base = st == kSpForeground ? mx : T * 3 / 8;
                const unsigned __int128 hi = base * 9 / 10;
                ok = ok && m.max == uint64_t(mx) && m.high == uint64_t(hi);
                ok = ok && m.high <= m.max && m.max < t && m.high > 0;
            }
            // mais memoria nunca da menos limite
            MemLimits a, b;
            const uint64_t t2 = t + (rnd() % (1 * MiB));
            if (t2 <= kMemTotalMax) {
                ok = ok && mem_limits(t, kSpBackground, &a) && mem_limits(t2, kSpBackground, &b) && b.high >= a.high && b.max >= a.max;
            }
        }
        check("modelo-de-referencia", ok);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
