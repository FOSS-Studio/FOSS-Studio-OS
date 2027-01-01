# Estado atual (AS-IS)

O que existe de fato. Tabela conferida em `7f0523e` (24/12); a seção "Desde 24/12" vale até o patch 0146 (27/12) e não refez a tabela. Detalhes de cada componente estão no documento citado; aqui
não se repete. "Testado aqui" = suíte no computador (REV-001). "No QEMU" = relato do proprietário.

| Componente | O que faz | Testado aqui | No QEMU | Falta / não provado | Documento |
|---|---|---|---|---|---|
| `tools/build.sh`, `rootfs-noroot.sh` | kernel 6.6.21 aarch64, ramdisk, rootfs | parcial (`test_dev.sh`) | sim | R-004 | `docs/emulador.md` |
| `system/init` | sobe e supervisiona os serviços de `etc/services` | sim | sim | desligamento (R-006) | `docs/init.md` |
| `system/dds` | compositor e janelas, DRM/KMS com fbdev de reserva | sim | sim | ver o doc | `docs/protocolo-dds.md`, `compositor.md` |
| `system/inputd` | toque e teclado para o DDS | sim | parcial | toque pelo VNC (R-009) | `docs/inputd.md` |
| `system/appsd` | abre apps, primeiro plano | sim | sim | pressão de memória (R-003) | `docs/appsd.md` |
| `system/spawnd` | cria processos com uid, cgroup, Landlock, seccomp | sim | sim | ver o doc | `docs/appsd.md` |
| `system/installd` | instala e remove `.app` | sim | sim (8/8) | R-012 | `docs/installd.md` |
| `system/launcher`, `demoapp` | tela inicial e app de exemplo | sim | sim | visual (do proprietário) | `docs/launcher.md` |
| `sdk/app` | formato `.app`, assinatura, `keygen`, `pack`, `install` | sim | — | — | `docs/formato-app.md` |
| `tools/osb.py`, `dev.sh`, `selftest.py` | pacote `.osb` e QEMU | sim | sim | — | `docs/emulador.md` |
| `tools/osbview` | tela do QEMU por VNC | sim | tela sim, toque não provado | R-009 | `docs/emulador.md` |
| `android/`, `tools/apk.sh`, `qemu-libs.sh` | app emulador com o QEMU dentro do APK | sim (núcleo e script) | liga até o launcher no celular, com toque (relato, `f0395d5`) | FSOS-002, F-011, R-002 | `docs/apk.md`, `SPECS/app-emulador-telas.md` |

**Não existe no código:** `systemui`, `notifd`, `othinstalld`, `configuracoes`, rede, áudio,
`userdata.img`, verificador de PIN, licença.

## Desde 24/12 (vale sobre a tabela)

"Aparelho" = relato do proprietário no celular (Helio G99, Mali-G57, sem root).

| O quê | Estado | Onde |
|---|---|---|
| APK com QEMU | liga o sistema, abre e fecha apps (aparelho) | `docs/apk.md` |
| Tela pelo DRM/KMS | 0 falhas de página (aparelho) | ADR-0001, `docs/compositor.md` |
| Troca de app sem tela preta | confirmada (aparelho, 0143) | `docs/compositor.md`, `system/dds/compositor.h` |
| QEMU com GL, compilado no Termux | guest vê `virgl` na Mali; APK mostra a tela (aparelho) | `tools/qemu-gl.sh`, ADR-0002 |
| Mesa no sistema (`/system/gl`) | OpenGL ES 3.1 na Mali (aparelho). Só entra se `tools/gl-bundle.sh` rodar antes do build | `docs/gl.md` |
| DDS compondo na GPU | funciona, sem ganho claro: desligado (`fsos.gl=1` liga) | `docs/gl.md`, `REVIEWS.md` F-020 |
| Abrir app | de cerca de 1 s a poucos segundos; dez de uma vez, cerca de 11 s (aparelho) | `REVIEWS.md` |

Todo o código dos patches 0129 a 0143 tem só SELF-REVIEW.

## Patch 0149 (28/12)

Teclado na tela (`system/teclado`, `docs/teclado.md`, ADR-0003): testado no computador; **não provado** no QEMU nem no
aparelho.

## Patch 0150 (29/12)

Teclado (0149) provado pelo proprietário. Barra com Voltar e Início (`system/systemui`, `docs/systemui.md`,
ADR-0004): testada no computador; **não provada** no QEMU nem no aparelho.

## Patch 0151 (29/12, só CTX)

Barra (0150) e teclado (0149) provados pelo proprietário no aparelho; isso substitui o "não provado" acima.
Framework: não adaptado ao DDS atual, sem uso por apps (P-003).

## Patch 0153 (29/12)

Framework adaptado ao DDS atual e canvas em BGRA (FSOS-006, etapas 1 e 2): testado no computador; **não provado**
no QEMU nem no aparelho; ainda sem uso por apps e fora da imagem.

## Prova no aparelho (29/12)

`libcomponents.so.1` carrega, desenha, responde ao toque e o Voltar fecha o app (relato do proprietário). Os 45
componentes ainda **não** foram provados; a vitrine (patch 0156) serve para isso.

## Patch 0185 (01/01)

`tools/tcc.sh` compila o TCC para aarch64; um "olá" rodou em ARM64 com `qemu-user` (`docs/tcc.md`). Não está na
imagem. O proprietário pulou o PIN.

## Patch 0184 (01/01), só CTX

O 0183 está publicado e o proprietário relatou "funcionando"; manter os dados após atualizar **não foi provado**
(teste pulado a pedido dele). PIN: `SPECS/pin.md`, DRAFT.

## Patch 0183 (01/01)

Etapa 3 da FSOS-008: o app cria e liga o `data.qcow2`, com "Atualizar sistema" e "Apagar dados"; o pacote leva
`data` e `build`; o Ajustes mostra `/data` como "Memória interna". Testado no computador; **não provado** no aparelho.
Isso substitui o "userdata ainda não existe" abaixo.

## Patch 0182 (01/01)

Ajustes, "Sobre o aparelho": primeira linha "Modelo: FOSS-Studio Prototype" (nome fixo, pedido do proprietário).
Suíte do framework no computador; **não provado** no QEMU nem no aparelho. A tela de boot (0180 e 0181) foi provada
no aparelho por relato do proprietário (01/01, "o boot ta bom").

## Patch 0181 (01/01)

Ajuste pedido pelo proprietário: sem o 1 s de preto; o nome começa borrado e 40% maior, encolhe e fica nítido.
Testado no computador; **não provado** no QEMU nem no aparelho.

## Patch 0180 (01/01)

Tela de boot pedida pelo proprietário: o init pinta preto; o dds espera 1 s e faz "FOSS-Studio" surgir borrado e ficar
nítido, até o launcher mostrar um quadro. Saiu a imagem `#` do init. Testado no computador; **não provado** no QEMU
nem no aparelho.

## Patch 0179 (31/12)

DatePicker com os dias certos do mês, dia da semana e setas que trocam de mês (F-027). Provado no aparelho por relato do proprietário (31/12,
"datepicker ok").

## Patch 0173 (31/12)

Etapa 2 da FSOS-008 provada no QEMU do celular (10 de 10, relato). Desempenho ruim no relato do proprietário;
ainda sem medida no app (F-026, R-009).

## Patch 0171 (31/12)

Etapa 1 da FSOS-008 provada no aparelho (relato). O `init` acha, formata e monta o disco de dados, quando há um
(`docs/init.md`). Testado em QEMU no computador; **não provado** no aparelho. O app Android ainda não liga o disco.

## Patch 0169 (31/12)

Apps do sistema em `/system/apps` e os da pessoa em `/data/apps` (FSOS-008, etapa 1; `docs/installd.md`). Testado no
computador; **não provado** no QEMU nem no aparelho. `userdata` (disco separado) ainda não existe.

## Patch 0166 (30/12)

Só CTX: especificação do disco de dados. O 0165 foi provado no aparelho por relato do proprietário.

## Patch 0165 (30/12)

Ajustes com ícones, armazenamento, memória e transição. **Não provado** no QEMU nem no aparelho. O 0164 foi provado no
aparelho por relato do proprietário.

## Patch 0164 (30/12)

App Ajustes. Testado no computador; **não provado** no QEMU nem no aparelho. O 0163 foi provado no aparelho por
relato do proprietário.

## Patch 0163 (30/12)

Campos de texto ligados ao teclado. Testado no computador; **não provado** no QEMU nem no aparelho.

## Patch 0162 (30/12)

Rolagem por arrasto. Testada no computador; **não provada** no QEMU nem no aparelho. O 0161 foi provado no aparelho
por relato do proprietário.

## Patch 0161 (29/12)

Fonte Inter (normal e semibold, OFL) na `libcomponents`, com DejaVu de reserva. **Não provado** no QEMU nem no
aparelho.

## Patch 0160 (29/12)

E2 do estilo iOS: Button, Switch, ListView e BottomNavigationBar. **Não provado** no QEMU nem no aparelho.

## Patch 0159 (29/12)

Componentes, E1 do estilo iOS: tema claro, escala em pontos, texto centralizado e bordas suaves. Testado no
computador; **não provado** no QEMU nem no aparelho.

## Patch 0154 (29/12)

`libcomponents.so.1` entra na imagem com o app "Componentes" (só com os apps de demonstração); os apps passam a
ler `/system/framework`. Testado no computador; **não provado** no QEMU do sistema nem no aparelho.
