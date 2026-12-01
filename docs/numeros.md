# Números do sistema e comparação com Android e iOS (rascunho 0.1, 01/12/2026)

Marcas: [D] decidido pelo Root · [P] proposta, sem confirmação · [?] não conferido
(memória ou pesquisa sem teste) · [F] conferido em página oficial ou testado.

Quase nenhum dos dois sistemas publica os números de memória, janelas ou
mensagens. Este documento lista os nossos números, de onde vieram e o que foi
conferido de verdade. Onde a coluna "Android/iOS" diz "sem número", a página
lida não traz valor; isso não prova que o valor não exista.

## Prazos de resposta

| Nosso número | Android | iOS |
|---|---|---|
| Aviso `UNRESPONSIVE` ao `appsd`: 5 s depois do `FOREGROUND` [D] | ANR: entrada 5 s, broadcast em primeiro plano 5 s, `startForeground()` 5 s [F]. Broadcast em segundo plano, serviço em execução e `JobScheduler`: "alguns segundos", sem número [F] | O watchdog vigia abertura e atualização da tela (`scene-create`, `scene-update`); a Apple não fixa limite, só mostra exemplos de relatório: 19,97 s (abertura) e 15,00 s (watchOS, segundo plano) [F] |
| Desconexão pelo DDS: 15 s [D, mantido em 01/12] | A página de ANR não traz número de encerramento [F] | Idem: só os exemplos acima |

O 5 s bate com o Android. O 15 s é decisão nossa, na mesma ordem de grandeza dos
exemplos da Apple.

## Memória

| Nosso número | Android | iOS |
|---|---|---|
| Cota por uid: o maior entre 48 MB e 4 telas cheias (largura × altura × 4 × 4) + 10% [D, 01/12]. 1080×2400: 48 MB. 1440×3200: 81 100 800 bytes (≈ 77 MiB) | Sem número nas páginas lidas. A tabela do CDD 3.7 (memória mínima por tela e densidade) existe, mas a extração da página não a trouxe [?] | O limite por app depende do aparelho e a Apple não dá o número; passar dele encerra o app [F] |
| Teto global: nenhum por padrão [D, 01/12]. `CoreConfig::global_quota` continua valendo quando alguém define | Sem cota global fixa; o `lmkd` reage à pressão (PSI) [F] | Sem cota global fixa nas páginas lidas; o sistema encerra apps por prioridade (jetsam) [?] |
| 3 buffers por janela [P] | A página do BufferQueue não fixa número; o máximo é definido por produtor e consumidor, e os buffers nascem sob demanda [F]. "Triple buffering" é memória [?] | Sem referência |
| Página de memória: 4 KiB (Android, "tipicamente") e 16 KiB (iOS, "tipicamente") [F] | — | — |
| 128 MiB por buffer, 8 janelas por uid, 16 comandos por transação do `dds-ctl`, 1000 msg/s (rajada 200; sistema 4000/800), 48 conexões (16 de sistema, 32 de app) [P] | Sem referência | Sem referência |

Pior caso sem teto global: 32 conexões de app × a cota por uid, de ≈ 1,5 GiB (cota
de 48 MB) a ≈ 2,4 GiB (1440×3200). Isso só é aceitável porque a reação à pressão
de memória vai existir no `appsd` (ver `docs/appsd.md`); até lá é risco assumido
pelo Root [D].

## Pressão de memória: os números do `lmkd` [F]

Página "The Android low memory killer daemon (lmkd)":

- Desde o Android 10 o `lmkd` usa monitores PSI por padrão (`ro.lmk.use_psi`).
- `ro.lmk.psi_partial_stall_ms`: 70 ms (alto desempenho) e 200 ms (pouca RAM).
  `ro.lmk.psi_complete_stall_ms`: 700 ms (alto desempenho).
- Nível mínimo de `oom_adj` que pode ser morto: `ro.lmk.medium` 800 (cache e
  serviços não essenciais), `ro.lmk.critical` 0 (qualquer processo).
- A página não fixa limite de memória por app nem total.

Os limiares do nosso `appsd` ainda não foram escolhidos.

## Ordem de encerramento do Android [F]

Página "Memory allocation among processes", do primeiro a morrer ao último:
apps em segundo plano, app anterior, launcher, serviços, apps perceptíveis, app em
primeiro plano, serviços persistentes, processos do sistema, processos nativos.
Página "Processes and app lifecycle": importância do processo em quatro níveis
(foreground, visible, service, cached); o sistema decide, não o app; a ordem
dentro dos cached é "detalhe de implementação".

## O que não foi conferido

- Limite de transação do Binder (1 MB): a página foi bloqueada pela rede [?].
- Tabela de memória do CDD 3.7 [?].
- Limites do jetsam por aparelho e por prioridade no iOS [?].
- Como o iOS lança apps (FrontBoard, SpringBoard): nenhuma página lida os cobre.
  O que existe é a descrição do macOS (LaunchServices, RunningBoard, `launchd`),
  que não vale automaticamente para o iOS [?].
- Se o `/proc/pressure/memory` funciona no nosso kernel em execução: a
  configuração (`tools/kernel-6.6.21.config`) tem `CONFIG_PSI=y` e não desliga o
  PSI por padrão [F]; a leitura real só se valida no QEMU [?].

## Fontes (lidas em 01/12/2026)

- https://developer.android.com/topic/performance/vitals/anr
- https://source.android.com/docs/core/perf/lmkd
- https://developer.android.com/topic/performance/memory-management
- https://developer.android.com/guide/components/activities/process-lifecycle
- https://source.android.com/docs/core/runtime/zygote
- https://source.android.com/docs/core/graphics/arch-bq-gralloc
- https://developer.android.com/develop/background-work/services/fgs/service-types
- https://developer.android.com/develop/background-work/services/fgs/launch
- https://developer.android.com/develop/background-work/services/fgs/changes
- https://developer.apple.com/documentation/xcode/addressing-watchdog-terminations
- https://developer.apple.com/documentation/xcode/reducing-your-app-s-memory-use
- https://developer.apple.com/documentation/xcode/configuring-background-execution-modes
- https://developer.apple.com/documentation/uikit/extending-your-app-s-background-execution-time
- https://developer.apple.com/documentation/foundation/downloading-files-in-the-background
- https://eclecticlight.co/2025/07/10/what-does-runningboard-do-1-app-launching/ (macOS)
- https://eclecticlight.co/2025/07/31/what-does-runningboard-do-4-assertions/ (macOS)
