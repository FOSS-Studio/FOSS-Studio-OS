# Revisões

Registro central. Herdar o conhecimento não é herdar a confiança: antes de construir sobre código que
ninguém revisou, revise o que a tarefa toca.

## Como revisar

1. Ver os commits desde o último coberto e ler o **código**, não só o relato.
2. Comparar com o pedido, o escopo, decisões, especificações e interfaces.
3. Procurar erro lógico, regressão, falha mal tratada, duplicação, mudança fora do escopo, risco de segurança,
   boot, memória, armazenamento e atualização. Proporcional ao impacto.
4. Conferir se `STATE.md`, `WORK/` e `docs/` descrevem o código como ele está; divergência vira achado.
5. Separar: revisão estática, testes executados por você, resultados relatados por outros, não executados.
6. Registrar aqui, mesmo sem achado: tipo, commits, arquivos, especificações e decisões consultadas, testes (com
   comandos), limites, resultado. Sem achado: "nenhum problema identificado no escopo revisado".
7. Para cada achado: evidência, impacto, regra ou especificação violada (ou nenhuma), recomendação e se dá para
   seguir. Severidade justificada pelo impacto.
8. Correção que mude arquitetura, decisão ou escopo não é feita por conta própria: vira proposta.

Defeito é falha verificável, risco, violação ou incompatibilidade. Preferência não é defeito: vira recomendação.

**Tipos:** `SELF-REVIEW`, `CROSS-REVIEW`, `AUTOMATED`, `HUMAN-REVIEW`.
**Severidade:** `CRITICAL` (corrupção, comprometimento, perda de controle) e `HIGH` (quebra importante ou violação
de arquitetura) param o trabalho afetado até correção ou aceite do proprietário; `MEDIUM`, `LOW`, `INFO` seguem a
prioridade.
**Resultado:** `APROVADO`, `APROVADO COM PENDÊNCIAS`, `BLOQUEADO`, `NÃO VERIFICÁVEL`.

## Cobertura

| Parte | Coberta até | Como |
|---|---|---|
| Suítes de teste | `04ffa1f497102f8aa4c1d43767a837019288f62a` | AUTOMATED (REV-001) |
| `CTX/` | `a75e21fd37992cf9ef14ab1a16a847e822cf2b8d` | REV-002, REV-004, REV-038 |
| Código C++ e Python, linha a linha | **nunca** | sem revisão registrada |
| `android/`, `tools/apk.sh` | `e329c76` | SELF-REVIEW (REV-003); CROSS-REVIEW (REV-005) |

## Registro

### REV-001 — Suítes no commit publicado · AUTOMATED · 24/12 · APROVADO COM PENDÊNCIAS
Commit inteiro, sem especificação de referência. Comandos em `ENVIRONMENT.md`. Ambiente: Linux x86_64, compilador padrão do `make`. Sem clang, sem sanitizers, sem QEMU, sem aparelho.

| Suíte | Resultado |
|---|---|
| `sdk/app` | 630 ok, 0 falhas |
| `system/dds` | 856 ok |
| `system/appsd` | 723 ok |
| `system/spawnd` | 1005 ok |
| `system/init` | 268 ok |
| `system/inputd` | 104 ok |
| `system/installd` | 157 ok |
| `system/launcher` | 163 ok |
| `system/demoapp` | 17 ok |
| `tools/osbview` | 60 + 24, "todos passaram" |
| `tools/test_osb.py` | 30 testes OK |
| `tools/test_selftest.py` | 15 testes OK |
| `tools/test_dev.sh` | 0 falhas |

Relatado pelo proprietário, não repetido aqui: `tools/dev.sh test` 8 de 8 no QEMU, no celular (antes de
`04ffa1f497102f8aa4c1d43767a837019288f62a`). Pendências: F-004.

### REV-002 — A CTX inicial (`04ffa1f`) · CROSS-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Escopo: os 21 arquivos. Estrutura coerente; sem roadmap duplicado. Pendências: F-005, F-009.

### REV-003 — App do emulador (`859f589`, `e329c76`) · SELF-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Referência: telas aprovadas, `tools/osb.py`, `docs/emulador.md`. Revisão estática por quem escreveu; **não é independente**. Testes: 49 do núcleo e 36 cruzados com `osb.py`,
executados aqui e no Termux do proprietário (relatado). O APK foi montado no celular dele (relatado). Nenhuma
execução do app em aparelho. Corrigidos antes da entrega: aparelho preso em pausa, duas leituras da tela ao
reconectar, ícone de notificação. Pendências: F-006, F-007. Falta uma CROSS-REVIEW.

### REV-004 — CTX 1.1 (`7f0523e`) lida por instância sem a conversa · CROSS-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Instância do mesmo modelo, só com o repositório: independência limitada. Fez a entrada de sessão, conferiu
afirmações no Git e rodou as suítes (contagens iguais às do REV-001; Android 49 e 36). Achou o estado do app
desatualizado, falta de instruções de teste e entrega, e F-005, F-010. Não revisou código. Correções: FSOS-001,
checkpoint 2, ainda sem releitura.

### REV-005 — Código do app e `tools/apk.sh` (`e329c76`, base `8341df6`) · CROSS-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Pedido do proprietário antes de começar o R-001. Instância sem a conversa que escreveu o código (independência limitada
se for o mesmo modelo). Lidos: `android/core/src`, `android/app/src`, o manifesto, `android/Makefile`, `tools/apk.sh`,
`tools/osb.py`, `docs/apk.md`. Testes executados: `make -C android test` (49 e 36); linha de rede e arquivos de dados
conferidos com QEMU 8.2.2 no computador (`query` por QMP e `strace`). NOT RUN: aparelho, compilação contra o
`android.jar`, APK; `android/core/test` e `res/` não foram revisados linha a linha. Sem problema identificado no escopo
revisado: extração do `.osb`, validação do manifesto, argumentos do QEMU vindos do pacote, limites do cliente RFB.
Pendências: F-011 a F-019. Nenhuma impede começar o R-001.

### REV-006 — `tools/qemu-libs.sh`, `-nic none`, `-L` · SELF-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Testes: Android 49+1 e 39, `test_osb.py` 30, `test_qemu_libs.sh`; o script com o QEMU 8.2.2 do computador
(o resultado respondeu por QMP); app compilado contra o `android.jar` 34; APK montado com `d8` de mentira.
NOT RUN: Termux, aparelho. Falta CROSS-REVIEW.

### REV-007 — Correções do app (F-011, F-014 a F-019) · SELF-REVIEW · 25/12 · APROVADO COM PENDÊNCIAS
Testes: `make -C android test`; app compilado contra o `android.jar` 34 e APK montado com `d8` de mentira.
NOT RUN: aparelho. Sem teste automático para telas e `Session`. Falta CROSS-REVIEW.

### REV-008 — Cursor do fbcon e desenho do launcher (`09dd66c`, `70d0a38`) · SELF-REVIEW · 25/12 · APROVADO COM PENDÊNCIAS
Testes: `test_osb.py`; `make -C system/launcher test`; 200 mil retângulos comparando o `fill_round_rect` novo com o
antigo (0 diferenças) e o mesmo hash de 21 quadros do `draw_home`. No aparelho: tela parada a 0 quadros/s e build
completo (relato). NOT RUN: quadros/s em transição. Falta CROSS-REVIEW de `12da217` a `70d0a38`.

### REV-009 — Tempos no registro do DDS e console pelo contador (patch 0129) · SELF-REVIEW · 25/12 · APROVADO COM PENDÊNCIAS
Testes: `make -C system/dds test`; `make -C android test`; app compilado contra o `android.jar` 34.
NOT RUN: APK, aparelho, QEMU. Falta CROSS-REVIEW.

### REV-010 — Falhas de página e tempos de abertura no registro (patch 0130) · SELF-REVIEW · 25/12 · APROVADO COM PENDÊNCIAS
Testes: `make -C system/dds test`; `make -C system/appsd test`. NOT RUN: aparelho, QEMU. Falta CROSS-REVIEW.

### REV-011 — Saída DRM/KMS (patch 0131) · SELF-REVIEW · 26/12 · APROVADO COM PENDÊNCIAS
Testes: `make -C system/dds test`; `make -C system/init test`; `dds` compilado para aarch64. QEMU x86_64, kernel
6.8, virtio-gpu, uid 1000: DRM com 0 falhas e cópia de 1 a 2 ms; fbdev com 488 falhas e 7 a 13 ms; imagem
conferida na tela. NOT RUN: kernel 6.6.21 aarch64, imagem completa, aparelho. Falta CROSS-REVIEW.

### REV-012 — QEMU com GL do Android, etapa 1 (patch 0132) · SELF-REVIEW · 26/12 · APROVADO COM PENDÊNCIAS
No celular (relato): GL ES 3.2 na Mali-G57 sem root (programa de teste); o QEMU do Termux com GL desenha na CPU
(`kms_swrast`). Aqui (x86_64): QEMU 11.1.4 com os patches compila e abre `egl-headless` sem `/dev/dri`, nos dois
caminhos de EGL; etapa de patches do script executada sobre o código do git. `make -C system/dds test`.
NOT RUN: compilação no Termux, virgl com convidado, Mali. Falta CROSS-REVIEW.

### REV-013 — Compilar o QEMU no Termux como Linux (patch 0133) · SELF-REVIEW · 26/12 · APROVADO COM PENDÊNCIAS
No Termux (relato), o 0132 parou em `util/oslib-posix.c` (`SYS_gettid`): o meson viu o sistema como `android`
(`INFERRED` pela falta do include sob `CONFIG_LINUX`). Aqui: `configure --cross-prefix=` gera `CONFIG_LINUX`.
NOT RUN: compilação no Termux. Falta CROSS-REVIEW.

### REV-014 — Cabeçalhos que faltam no Termux (patch 0134) · SELF-REVIEW · 26/12 · APROVADO COM PENDÊNCIAS
No Termux (relato), o 0133 compilou como Linux e parou em `getrandom`/`copy_file_range` não declaradas e
`EGL/eglplatform.h` ausente. Aqui: a etapa dos ajustes roda duas vezes sem repetir; cabeçalhos conferidos por hash; os dois arquivos compilam em
x86_64 com `-D__ANDROID__`. NOT RUN: o script `build` completo, Termux.

### REV-015 — `gbm.h` sem instalar pacote (patch 0135) · SELF-REVIEW · 26/12 · APROVADO COM PENDÊNCIAS
No Termux (relato), o 0134 parou em `gbm.h` ausente: `libgbm` vem do `mesa-zink`, sem o cabeçalho. Aqui: a
extração testada com um `.deb` de mentira. NOT RUN: Termux; não verificado qual dos pacotes traz o arquivo.

### REV-016 — Mesa e teste de GL no sistema, etapa 2 (patch 0136) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
Etapa 1 no celular (relato, 0135): QEMU compilado no Termux; kernel com `+virgl`; `dds` em DRM; o processo do QEMU
carrega `libGLES_mali.so` e nenhum `swrast`. Aqui (x86_64, sem GPU): `tools/gl-bundle.sh` e o sistema inteiro no
QEMU; `/system/gl/run` com `llvmpipe`, OpenGL ES 3.2, 462 ms por quadro, pixel certo. NOT RUN: `gl-bundle.sh` no
Debian arm64 do proot, virgl com convidado, Mali.

### REV-017 — `gl-bundle.sh` entrava de novo no proot (patch 0137) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
No Termux (relato), o 0136 falhou com `proot-distro` dentro do proot. Aqui: com um `proot-distro` de mentira no
PATH, o script não o chama em Debian/Ubuntu e gera `output/gl`. NOT RUN: no proot do aparelho.

### REV-018 — GPU no APK (patch 0138) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
No celular (relato, 0137): `gltest` dentro do sistema com `virgl (Mali-G57 MC2)`, OpenGL ES 3.1, 480x1040, 6 camadas
em 15,0 ms, pixel certo (no QEMU do Termux, não no APK). Aqui: `make -C android test`; app compilado pelo `apk.sh`
com `d8` de mentira. NOT RUN: empacotar o QEMU com GL, APK, VNC com `egl-headless`. Falta CROSS-REVIEW.

### REV-019 — Tela preta com o QEMU com GL (patch 0139) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
No aparelho (relato, 0138): o sistema liga e compõe, e a tela do app fica preta. Causa `INFERRED`: textura e
`glReadPixels` em BGRA no GL ES. Correção em `tools/qemu-gl.sh`; o `test` passa a conferir a imagem. Aqui: compila e,
em GL ES do Mesa, a troca de cores dá o BGRA certo. NOT RUN: Mali, APK.

### REV-020 — Conferir a imagem pelo VNC (patch 0140) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
O `screendump` do 0139 não funciona com GL (`no surface`, limite do QEMU). Aqui, convidado x86_64 com `virtio-gpu-gl`,
`egl-headless` (Mesa, GL ES) e o `dds`: com o ajuste do 0139 a imagem lida por VNC sai certa, cores certas. Sem o
ajuste não foi testado; a causa da tela preta segue `INFERRED`. NOT RUN: Mali, APK.

### REV-021 — DDS compondo na GPU, etapa 3 (patch 0141) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
Item 1 confirmado pelo proprietário em 27/12 (APK com GPU; do pedido do app ao quadro, 0,7 a 0,9 s no registro).
Aqui: `make -C system/dds test`; sistema inteiro em x86_64 com `virtio-gpu-gl`: launcher e app compostos pela GPU
(Mesa em software) iguais pixel a pixel aos da CPU. NOT RUN: Mali, animação, transparência entre janelas, app com
escala, falha do GL no meio. Falta CROSS-REVIEW.

### REV-022 — Imagem cheia com o Mesa (patch 0142) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
No Termux (relato, 0141): `mke2fs` sem espaço para `libLLVM` nos 512 MB fixos. Aqui: imagem gerada com `output/gl`
e tamanho calculado. NOT RUN: no aparelho.

### REV-023 — Troca de app sem tela preta (patch 0143) · SELF-REVIEW · 27/12 · APROVADO COM PENDÊNCIAS
Aprovado pelo proprietário em 27/12. A janela que vai para o fundo segue desenhada, sem toque nem tecla, até outra
mostrar um quadro ou por 5 s; só quando não há outra por baixo; janela segura some na hora. Não encurta a abertura.
`make -C system/dds test`. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-024 — Validação do proprietário (patch 0144) · HUMAN-REVIEW · 27/12 · APROVADO
0143 no aparelho: sem tela preta, inclusive com dez apps abertos de uma vez (relato e console). FSOS-001 (desenho da
CTX) e FSOS-002 (aparência do app e diferenças do desenho) aprovados. Não cobre revisão de código.

### REV-025 — Teclado na tela (patch 0149) · SELF-REVIEW · 28/12 · APROVADO COM PENDÊNCIAS
Testes: ver `WORK/ACTIVE/FSOS-004/HANDOFF.md`. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-026 — Botões Voltar e Início (patch 0150) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Testes: `WORK/ACTIVE/FSOS-005/HANDOFF.md`. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-030 — Vitrine dos componentes (patch 0156) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Teste e fotos no computador; defeitos no HANDOFF da FSOS-006. NOT RUN: ARM64 e aparelho.

### REV-029 — `.osb` com nome único (patch 0155) · SELF-REVIEW · 29/12 · APROVADO
`bash tools/test_dev.sh` passou. NOT RUN: no celular.

### REV-028 — libcomponents (patch 0154) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Toca o isolamento dos apps (`spawnd`). Testes e limites no HANDOFF da FSOS-006. Falta CROSS-REVIEW.

### REV-027 — Framework no DDS atual (patch 0153) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Testes e limites: `WORK/ACTIVE/FSOS-006/HANDOFF.md`. NOT RUN: aarch64, QEMU, aparelho. Falta CROSS-REVIEW.

### REV-031 — Componentes, E1 (patch 0159) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
`make -C system/framework/cpp test`; compilação ARM64; fotos da vitrine. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-032 — Componentes, E2 (patch 0160) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64 com `titulo-nao-escolhe` e `segunda-linha`; ARM64; fotos, inclusive com o dedo parado. NOT RUN: QEMU,
aparelho. Falta CROSS-REVIEW.

### REV-033 — Fonte Inter (patch 0161) · SELF-REVIEW · 29/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64; ARM64; fotos de antes e depois, aprovadas pelo proprietário. NOT RUN: QEMU, aparelho. Falta
CROSS-REVIEW.

### REV-034 — Rolagem por arrasto (patch 0162) · SELF-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64; gesto simulado na vitrine; ARM64. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-035 — Teclado nos campos (patch 0163) · SELF-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64; vitrine com o teclado real; ARM64. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-036 — App Ajustes (patch 0164) · SELF-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64; navegação nas três telas; ARM64. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-037 — Ajustes, segunda rodada (patch 0165) · SELF-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Suíte x86_64; telas e transição; ARM64. NOT RUN: QEMU, aparelho. Falta CROSS-REVIEW.

### REV-038 — CTX inteira (`a75e21f`) · CROSS-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Lidos todos os arquivos de `CTX/`; no código, só o necessário para conferir arrasto e texto em
`system/framework/cpp`. Corrigidos no patch 0167 os trechos desatualizados (ver `CHANGELOG.md`). Pendente: o SeekBar
não arrasta (E3); `RULES.md` e `PATCH_PROTOCOL.md` seguem DRAFT, à espera do proprietário; a tabela de `STATE.md`
é de `7f0523e`. NOT RUN: suítes, QEMU, aparelho.

### REV-039 — Código que a FSOS-008 toca (`a5d6458`) · CROSS-REVIEW · 30/12 · APROVADO COM PENDÊNCIAS
Leitura **parcial**: `system/init/boot.cpp` (montagens), `etc/services`, regras de `own=`, `sdk/app/lib/install.cpp`
(instalação e limpeza), leitores de registro em `spawnd` e `appsd`, `tools/osb.py`, `Devices`, `QemuCommand`, `Osb`,
`Manifest`, `rootfs-noroot.sh`. Executado: `mke2fs -j` do `bin/busybox` sob `qemu-aarch64-static` em arquivo de 2 GB.
NOT RUN: suítes, QEMU do sistema, aparelho. Achado: F-022.

### REV-040 — Apps de sistema separados (patch 0169) · SELF-REVIEW · 31/12 · APROVADO COM PENDÊNCIAS
Suítes x86_64 sem falha; `rootfs-noroot.sh` com executáveis de mentira. Testes que esperavam uid 10000 para app
instalado passaram a esperar 11000, e o de `etc/services`, `/data/apps` (mudanças do desenho aprovado).
NOT RUN: imagem completa, QEMU, aparelho. Falta CROSS-REVIEW.

### REV-041 — Disco de dados no `init` (patch 0171) · SELF-REVIEW · 31/12 · APROVADO COM PENDÊNCIAS
Suítes e QEMU no computador (`WORK/ACTIVE/FSOS-008/HANDOFF.md`). NOT RUN: aparelho. Falta CROSS-REVIEW.

### REV-042 — Tempos do quadro no app (patch 0177) · SELF-REVIEW · 31/12 · APROVADO COM PENDÊNCIAS
`make -C android test` (53 e 39, sem falha); app compilado contra o `android.jar` 34. NOT RUN: APK, aparelho.
Só o app; o sistema não muda. Falta CROSS-REVIEW.

### REV-043 — Núcleos virtuais no app (patch 0178) · SELF-REVIEW · 31/12 · APROVADO COM PENDÊNCIAS
`make -C android test`; app compilado contra o `android.jar` 34. NOT RUN: APK, aparelho. Falta CROSS-REVIEW.

### REV-044 — DatePicker (patch 0179) · SELF-REVIEW · 31/12 · APROVADO COM PENDÊNCIAS
`make -C system/framework/cpp test BUILD=b_g` (x86_64, 0 falhas, com os casos novos do calendário); fotos da vitrine em
450x1040, com toque na seta de próximo mês. NOT RUN: ARM64 (sem compilador cruzado), QEMU, aparelho. Falta
CROSS-REVIEW.

### REV-045 — Tela de boot (patch 0180) · SELF-REVIEW · 01/01 · APROVADO COM PENDÊNCIAS
`make test` em `system/dds` e `system/init` (x86_64, 0 falhas; `test_bootanim` novo e um caso em `test_ddsd`);
quadros gerados pelo código em 450x1040. NOT RUN: ARM64 (sem compilador cruzado), QEMU, aparelho, dds com GL.
Não se sabe de onde vinha o "FOSS-Studio" parado que o proprietário via no começo. Falta CROSS-REVIEW.

### REV-046 — Tela de boot, ajuste (patch 0181) · SELF-REVIEW · 01/01 · APROVADO COM PENDÊNCIAS
`make test` em `system/dds` (x86_64, 0 falhas); quadros gerados pelo código em 450x1040. NOT RUN: ARM64, QEMU,
aparelho, dds com GL. Falta CROSS-REVIEW.

## Achados

### F-027 · MEDIUM · RESOLVIDO (patch 0179)
DatePicker com calendário errado
- Evidência: `DatePicker.hpp` em `7abaa26` (grade fixa de 28 dias, dia 1 sempre no domingo, setas sem ação) e foto da
  vitrine
- Impacto: não dava para escolher os dias 29 a 31 nem trocar de mês; o dia da semana aparecia errado
- Regra violada: nenhuma
- Recomendação: dias por mês e ano, dia da semana e setas · Feito; falta provar no aparelho

### F-026 · MEDIUM · ABERTO → R-009
Launcher ficou 15 s sem desenhar ao voltar para a frente
- Evidência: relato de 31/12 (selftest do 0172, logo após um build de 6 min): `dds` FOREGROUND, "janela 2 nao
  responde", janela fechada no prazo de 15 s. Na repetição passou, mas o passo levou 13 s (antes, cerca de 6 s).
  Não reproduzido no computador com o processador disputado (4 rodadas)
- Impacto: no aparelho lento o sistema encerra o launcher
- Regra violada: nenhuma
- Recomendação: medir (R-009) antes de mexer no prazo; causa desconhecida · Pode seguir: sim

### F-025 · MEDIUM · RESOLVIDO (patch 0172)
O `mke2fs` não compilava no celular
- Evidência: relato de 31/12; `config.log` no proot mostra cabeçalhos de `/data/data/com.termux/files/usr/include`
- Impacto: o build parava; o script não mostrava o erro na tela
- Regra violada: nenhuma
- Recomendação: compilar com ambiente limpo e imprimir o fim do log na falha · Feito; falta provar no aparelho

### F-024 · LOW · RESOLVIDO (patch 0171)
Imagem feita de um clone novo não terminava o boot
- Evidência: sem `proc`, `sys`, `dev` e `mnt` (o git não guarda pasta vazia), o `init` não move as montagens
  (visto no QEMU, no computador)
- Impacto: só quem clona do zero
- Regra violada: nenhuma
- Recomendação: o build cria as pastas · Feito

### F-023 · HIGH · RESOLVIDO (patch 0170)
O `installd` não recompilava quando `sdk/app` mudava
- Evidência: selftest do 0169 no aparelho (relato, 31/12) instalou o app com uid 10000; no computador, mudar
  `sdk/app/lib/registry.cpp` e rodar `make` dava "Nothing to be done"
- Impacto: imagem com instalador velho (sem as regras do 0169 e de mudanças anteriores no `sdk/app`)
- Regra violada: nenhuma
- Recomendação: o make do sdk roda sempre; o selftest recusa app instalado com uid de sistema · Feito

### F-022 · MEDIUM · RESOLVIDO (patch 0171, ADR-0007)
O `mke2fs` da imagem não cria journal
- Evidência: depois de `busybox mke2fs -F -j`, `dumpe2fs -h` mostra só `dir_index filetype sparse_super`
- Impacto: dados do usuário podem corromper se o aparelho desligar sem desmontar (R-006)
- Regra violada: nenhuma
- Recomendação: `mke2fs` do e2fsprogs ou modelo ext4 do build · Pode seguir: não para a formatação, até a escolha

### F-021 · MEDIUM · RESOLVIDO (patch 0149)
As suítes de `launcher` e `demoapp` não ligavam no `main`
- Evidência: `make -C system/launcher test` em `c14113c`: `undefined reference to Drmdev` (falta `drmout.o` no Makefile)
- Impacto: duas suítes sem rodar desde a saída DRM
- Regra violada: `RULES.md` 11.5 (commit só depois dos testes)
- Recomendação: incluir `drmout.o` · Pode seguir: sim

### F-001 · MEDIUM · ABERTO → R-004
A imagem leva pastas que são só do repositório
- Evidência: laço de `tools/rootfs-noroot.sh`
- Impacto: imagem maior; pasta nova entra sozinha
- Regra violada: nenhuma
- Recomendação: lista explícita · Pode seguir: sim

### F-002 · MEDIUM · ABERTO → R-003
Reação à pressão de memória decidida e ausente
- Evidência: busca por `proc/pressure` em `system/`
- Impacto: aparelho pode travar sem memória
- Regra violada: decisão de 01/12
- Recomendação: implementar · Pode seguir: sim

### F-003 · MEDIUM · ABERTO → R-011
Documento de retomada antigo contradiz o código
- Evidência: `docs/estado-do-projeto.md`, seção 3
- Impacto: IA nova pode refazer o que existe
- Regra violada: nenhuma
- Recomendação: apontar para a CTX · Pode seguir: sim

### F-004 · LOW · ABERTO → R-010
`.o` e `.pyc` versionados
- Evidência: `git ls-files`
- Impacto: ruído nos diffs
- Regra violada: nenhuma
- Recomendação: tirar do Git · Pode seguir: sim

### F-005 · MEDIUM · RESOLVIDO na FSOS-001, checkpoint 2
O protocolo mandava usar branch; a prática é `master` para `main`
- Evidência: logs do proprietário
- Impacto: IA daria o comando errado
- Regra violada: `PATCH_PROTOCOL.md` x prática
- Recomendação: seguir a prática · Pode seguir: sim

### F-006 · LOW · ABERTO → FSOS-002
App: a capa "ligando" só some se o console disser `as init process`; cancelar durante o `qemu-img` deixa "ligando" até ele acabar
- Evidência: `BootLog.java`, `Session.java`
- Impacto: tela coberta ou toque ignorado por instantes
- Regra violada: nenhuma
- Recomendação: conferir no aparelho · Pode seguir: sim

### F-007 · LOW · ABERTO → R-005
`android.jar` de repositório de terceiros, fixado por hash
- Evidência: `ENVIRONMENT.md`
- Impacto: confiança na origem; não entra no APK
- Regra violada: nenhuma
- Recomendação: usar o do SDK oficial no CI · Pode seguir: sim

### F-008 · INFO · ABERTO → R-002
Projeto público sem licença
- Evidência: cabeçalhos SPDX
- Impacto: não pode ser usado legalmente; bloqueia distribuir com o QEMU
- Regra violada: GPL v2 do QEMU, ao distribuir
- Recomendação: escolher licença · Pode seguir: sim, sem distribuir

### F-009 · LOW · RESOLVIDO em parte na FSOS-001
`PROJECT.md`, `REPO-MAP.md` e índices estavam vazios
- Evidência: os arquivos em `04ffa1f`
- Impacto: IA começava do zero
- Regra violada: `PROMPTS/BOOTSTRAP.md`
- Recomendação: completar a auditoria · Pode seguir: sim

### F-010 · LOW · RESOLVIDO na FSOS-003 (`docs/apk.md` atualizado)
`docs/apk.md` diz que `apk.sh` só rodou com ferramentas de mentira; ele já gerou o APK no celular
- Evidência: o arquivo e REV-003; desde 24/12 também diz "nunca rodou num celular", e já rodou (FSOS-002)
- Impacto: leitor é levado a erro
- Regra violada: `RULES.md`: documentação acompanha o código
- Recomendação: corrigir no próximo patch que mexer em `docs/` · Pode seguir: sim

### F-011 · MEDIUM · RESOLVIDO (`12da217`; proprietário testou em 25/12)
App: não há como apagar um aparelho pela lista
- Evidência: `MainActivity.devices()` abre os ajustes sem aparelho; o botão de apagar só existe quando se vem da `RunActivity`, e a tela de erro não tem esse caminho (leitura)
- Impacto: sem QEMU no APK, ou com um aparelho que não liga, só limpando os dados do app
- Regra violada: tela 9 da spec
- Recomendação: ação de apagar no cartão da lista · Pode seguir: sim

### F-012 · MEDIUM · RESOLVIDO na FSOS-003 (`-nic none`; conferido no computador)
A linha do QEMU não desliga a rede
- Evidência: `QemuCommand.run` e `qemu_cmd` sem `-nic none`; QEMU 8.2.2 cria `virtio-net-pci` com rede `user` por padrão e abre `efi-virtio.rom`
- Impacto: contraria o texto 'o sistema roda sem rede'; exige um arquivo a mais no APK
- Regra violada: nenhuma
- Recomendação: `-nic none` nos dois, com o teste cruzado · Pode seguir: sim

### F-013 · MEDIUM · RESOLVIDO na FSOS-003 (tela e toque no aparelho, relato de 24/12)
Falta `-L` para os dados do QEMU
- Evidência: com `-vnc` o QEMU abre `keymaps/en-us` (`strace`); `QemuCommand` não passa `-L`
- Impacto: o QEMU embutido pode não subir a tela
- Regra violada: nenhuma
- Recomendação: levar o arquivo no APK e passar `-L` · Pode seguir: sim

### F-014 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
Depois de 'Desligar' a lista ainda mostra 'Rodando'
- Evidência: `Session.stop` é assíncrono e a lista não se atualiza sozinha (leitura)
- Impacto: tocar de novo não faz o esperado
- Regra violada: nenhuma
- Recomendação: estado 'Desligando' e atualizar a lista · Pode seguir: sim

### F-015 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
Pausar e continuar rápidos podem chegar fora de ordem
- Evidência: `Session.command` cria uma thread por comando (leitura; não reproduzido)
- Impacto: a tela pode dizer 'Rodando' com o QEMU parado
- Regra violada: nenhuma
- Recomendação: uma fila única para o QMP · Pode seguir: sim

### F-016 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
Sair durante o boot não pausa
- Evidência: `leaveForeground` só age em RUNNING; `connectQmp` depois põe RUNNING (leitura)
- Impacto: roda em segundo plano com a opção desligada
- Regra violada: nenhuma
- Recomendação: lembrar que saiu e pausar ao conectar · Pode seguir: sim

### F-017 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
Erro em `launch` não encerra o QEMU já criado
- Evidência: o `catch` chama só `fail`, sem `destroy` nem `closeQmp` (leitura)
- Impacto: processo e socket sobrando até o próximo boot
- Regra violada: nenhuma
- Recomendação: encerrar no `catch` · Pode seguir: sim

### F-018 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
`MainActivity` exportada aceita o extra `settings` de outro app
- Evidência: manifesto e `onCreate` (leitura)
- Impacto: outro app abre a tela de apagar; ainda exige o toque e a confirmação
- Regra violada: nenhuma
- Recomendação: ignorar o extra vindo de fora · Pode seguir: sim

### F-019 · LOW · RESOLVIDO (`12da217`; proprietário testou em 25/12)
Corrida ao fechar a tela pode derrubar o app
- Evidência: `ScreenView.send` testa `isShutdown` e depois chama `execute`; `destroy` roda em outra thread (leitura; não reproduzido)
- Impacto: `RejectedExecutionException` na thread do VNC
- Regra violada: nenhuma
- Recomendação: tratar a exceção · Pode seguir: sim

### F-020 · MEDIUM · ABERTO
Tela lenta no emulador: cerca de 5 quadros/s parado e 12 em transição
- Evidência: relato do proprietário, 25/12; `CONFIG_FRAMEBUFFER_CONSOLE=y` e nada tira o fb0 do modo texto
- Impacto: uso ruim
- Regra violada: nenhuma
- Recomendação: parado, `vt.global_cursor_default=0` (causa `INFERRED`); em transição, medir (R-009) · Pode seguir: sim
- 25/12: parado caiu a 0 no aparelho (relato; causa confirmada). Transição: `draw_home` mais rápido (no computador,
  0,99 → 0,46 ms por quadro em 480×1066, mesmos pixels); ganho no aparelho não medido.
- 25/12: abrir um app leva cerca de 2 s e a tela aparece de cima para baixo, aos poucos (relato). Causa não
  medida; o patch 0129 registra os tempos.
- 25/12, console do aparelho (relato, 0129, 480×1040): compor 25 a 31 ms; copiar ao fb 535 a 850 ms; 1º quadro
  1930 e 1940 ms. Entre `BACKGROUND` do launcher e `FOREGROUND` do app, 1,9 s; quadro do app 3,2 s depois do
  `BACKGROUND`. Causa da cópia lenta `INFERRED` (falhas de página do fbdev); o 0130 conta as falhas.
- 27/12, 0142 no aparelho (relato, 1280×800, 4 quadros por lado): GPU 50, 982, 82, 104 ms; CPU 656, 80, 226,
  108 ms. Sem ganho claro; o GL fica desligado por padrão. Imagem da rodada com GPU não conferida na Mali.
- 26/12, 0131 no aparelho (relato): 0 falhas de página; abrir app 1,7 a 2,9 s em 480×800. No sistema inteiro
  em QEMU x86_64, do pedido do appsd ao quadro: 89 ms (não comparável direto).
- 25/12, 0130 no aparelho (relato): 494 a 513 falhas de página por quadro cheio; copiar 291 a 1194 ms. O 0131
  troca a saída para DRM (ADR-0001); ganho no aparelho não medido.

### F-028 · LOW · RESOLVIDO (patch 0182)
Suíte do framework não ligava desde o patch 0180
- Evidência: `make -C system/framework/cpp test` em `6029dad`: referências a `BootAnim` indefinidas
- Impacto: suíte sem rodar
- Regra violada: nenhuma
- Recomendação: `bootanim.o` em `DDSD_OBJ` (feito) · Pode seguir: sim

### F-029 · LOW · ABERTO
Apps provavelmente não leem `/proc/meminfo`, e a tela Memória do Ajustes usa só a memória livre
- Evidência (`INFERRED`, leitura): `RealChildOps::landlock` não libera `/proc`; `fill_memory` cai em `freeram`
- Impacto: uso de memória mostrado acima do real
- Regra violada: nenhuma
- Recomendação: conferir no QEMU; liberar leitura é decisão do proprietário · Pode seguir: sim

### REV-047 — Linha Modelo no Ajustes (patch 0182) · SELF-REVIEW · 01/01 · APROVADO COM PENDÊNCIAS
Testes: `make -C system/framework/cpp test` (rc=0, 0 FALHOU). NOT RUN: ARM64, QEMU, aparelho. Falta CROSS-REVIEW.

### REV-048 — Disco de dados no app (patch 0183) · SELF-REVIEW · 01/01 · APROVADO COM PENDÊNCIAS
Testes: `make -C android test` (62 e 42); `test_osb.py`, `test_selftest.py`, `test_dev.sh`,
`make -C system/framework/cpp test`; app compilado contra o `android.jar` 34 com `R` de mentira. NOT RUN: APK,
aparelho, QEMU, ARM64. Sem teste automático para as telas e o `Session`. Falta CROSS-REVIEW.

### REV-049 — Prova do TCC (patch 0185) · SELF-REVIEW · 01/01 · APROVADO COM PENDÊNCIAS
Testes: `tools/test_tcc.sh` (ok, `qemu-user`). NOT RUN: Termux/proot, nosso sistema no QEMU, aparelho. Licenças:
leitura dos avisos nos fontes, sem parecer jurídico. Falta CROSS-REVIEW.
