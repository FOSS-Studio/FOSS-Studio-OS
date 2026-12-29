# inputd e a entrada

O `inputd` (uid 1001) lê os dispositivos de entrada do kernel e manda toque e teclado ao DDS. O DDS
escolhe a janela e entrega ao app pela conexão que ele já tem. Código: `system/inputd/` (o programa)
e `system/dds/input.*` (o roteador). Mensagens: `docs/protocolo-dds.md`, "Entrada".

Marcas: [F] verificado, [P] proposta, [D] decidido, [?] não conferido.

## Quem faz o quê [P, 15/12]

```
/dev/input/event*  ->  inputd  --dds-input-->  DDS  --TOUCH/KEY-->  app
   (evdev)          traduz e         escolhe a janela
                    normaliza        (posição, ordem, opacidade)
```

- **inputd** não sabe nada de janelas. Traduz o evdev em toques (dedos 0 a 9, posição de 0 a 65535 na
  tela inteira, fase `DOWN`/`MOVE`/`UP`/`CANCEL`) e teclas (código evdev, `UP`/`DOWN`/`REPEAT`), com o
  carimbo do kernel (`CLOCK_MONOTONIC`).
- **DDS** sabe onde cada janela está. Converte para pixels, acha a janela de cima que se vê no ponto
  e manda o evento em coordenadas da janela. Não interpreta gestos.
- **app** recebe `TOUCH` e `KEY` na libdds (`DdsClient::take_input`), faz o teste de acerto dos
  próprios botões e trata os gestos.

Nos dois sistemas móveis o sistema, e não o app, decide qual app ou janela recebe o toque; dentro do
app a janela passa ao view tocado e o evento sobe a cadeia de responders se ninguém trata [F, páginas
da Apple e do AOSP; em que processo o Android roda o despachante e como escolhe a janela não está
nelas, [?]]. O desenho aqui segue a primeira metade; o resto é nosso.

## Regras do roteador [P]

- **Toque.** O `DOWN` vai para a camada de cima que se vê no ponto (visível, com buffer, opacidade
  maior que 0). O dedo fica preso àquela janela até o `UP`; `MOVE` e `UP` seguem para ela com
  coordenadas que podem sair da janela (negativas ou maiores que o tamanho).
- **Janela que sai da frente.** Foi para o segundo plano no meio do toque: o app recebe `CANCEL` e o
  dedo é solto. A janela sumiu: nada é enviado.
- **`DOWN` sem `UP`** no mesmo dedo: o anterior recebe `CANCEL` e o novo começa.
- **MOVE juntados.** No máximo um `MOVE` por dedo a cada período da tela; o que chega antes espera e
  só o último sai. Um `UP` leva o `MOVE` guardado na frente. `MOVE` e repetição de tecla são
  descartados se o app já tem 16 mensagens na fila de saída. `DOWN`, `UP`, `CANCEL` e teclas nunca
  são descartados por isso, e um app lento não é derrubado por causa de `MOVE`.
- **Teclado.** Vai para a janela em foco: a do último `DOWN`. Sem foco válido (a janela sumiu, foi
  para o fundo), para a janela de cima da faixa 300. Sem nenhuma, vai para a janela de cima de qualquer faixa (assim um programa de sistema sozinho, como o ddsdemo, recebe teclas); sem janela visível, a tecla se perde. Os modificadores
  (shift, ctrl, alt, meta) acompanham cada `KEY`.
- **Teclado na tela.** O toque nele não muda o foco (`docs/teclado.md`).
- **inputd cai.** Os toques em andamento viram `CANCEL` e os modificadores zeram. O canal aceita
  uma conexão só, e só do uid 1001 (`SO_PEERCRED`); mensagem fora do formato derruba o canal.

## O programa [P]

`inputd [<pasta> [<socket>]]`, padrão `/dev/input` e `/dev/socket/dds-input`.

- Procura `event*` ao subir e a cada 2 s (não há `ueventd`); abre só o que é toque ou teclado e só
  lê (nunca `EVIOCGRAB`). O que não é nada disso, ou não é evdev, fica na lista de ignorados.
- Entende: tela de toque multitoque protocolo B (`ABS_MT_SLOT`, `ABS_MT_TRACKING_ID`,
  `ABS_MT_POSITION_X/Y`); ponteiro absoluto de um dedo (`ABS_X`, `ABS_Y` com `BTN_TOUCH` ou
  `BTN_LEFT`; o tablet virtual do QEMU); teclado (`ESC`, `ENTER` ou `A`).
- O toque só existe quando a posição é conhecida; um toque de um quadro só vira `DOWN` e `UP`.
  `SYN_DROPPED` cancela os dedos e descarta o quadro seguinte.
- Os dez ids de dedo são do sistema inteiro: dois dispositivos de toque nunca repetem id; o
  décimo primeiro dedo é ignorado.
- Sem DDS os eventos se perdem; ao conectar, o que estava em curso é esquecido. Se um `MOVE` não cabe no
  socket, se perde; se qualquer outro evento não cabe, a conexão é derrubada e refeita (o DDS cancela
  os toques e o `inputd` recomeça limpo).
- Dispositivo que sai (`ENODEV`) cancela os dedos dele.

## Permissões [P]

`etc/services` entrega ao uid 1001 os nós `/dev/input/event0` a `event3` (`dev=`, no máximo 4). Falta
um `ueventd`: nó que nasce depois do boot, ou com número maior, não tem dono e o `inputd` registra
"nao abri" uma vez e tenta de novo a cada varredura.

## Prova no QEMU

`tools/run-cli.sh` e `tools/run-shot.sh` ligam `virtio-keyboard-pci` e `virtio-tablet-pci`. O
`run-shot.sh` abre também um socket QMP (`$TMPDIR/qemu-qmp.sock`); `tools/qemu-input.py` manda toque e
tecla por ele (precisa de `python3`).

1. Build e rootfs como em `docs/compositor.md`; `tools/run-shot.sh`.
2. No console deve aparecer `inputd: eventN (...): ponteiro-absoluto`, `... teclado` e
   `inputd: dds conectado`.
3. No shell do guest: `ddsdemo 120 &`.
4. Em outro terminal do Termux: `python3 tools/qemu-input.py tap 400 300` (toque no fundo: a caixa
   vai para lá), `swipe 100 100 900 600` (a caixa segue o dedo), `tap` em cima da caixa (ela alterna
   a opacidade) e `key a`.
5. O console do guest mostra as linhas `ddsdemo: toque desce dedo 0 na janela fundo (400,300)` e
   `ddsdemo: tecla 30 desce mods 0`. `ESC` (`key esc`) encerra o demo. Sem Python, no monitor do
   QEMU (`Ctrl+A` `C`) `sendkey a` prova só o teclado.

O formato dos comandos QMP (`input-send-event`, eixos `abs` de 0 a 32767, botão `left`, tecla
`qcode`) foi escrito de memória e testado só contra um servidor falso [?].

## Em aberto

- Mouse e touchpad (movimento relativo), ponteiro na tela.
- Multitoque protocolo A; propriedade `INPUT_PROP_DIRECT` para separar tela de toque de touchpad.
- Teclas de energia e volume (vão para o systemui, não para o app em foco); texto composto de teclado físico
  (o teclado na tela já manda texto, `docs/teclado.md`); layout de teclado.
- Hotplug com permissão (`ueventd` ou equivalente) e mais de 4 nós no `dev=`.
- Foco de teclado pelo `FOREGROUND` do appsd, em vez do último toque.
- Detecção de app travado pela entrada (`UNRESPONSIVE`): agora há evento que o app deve consumir; o
  prazo e o aviso ao appsd ainda não existem.
- Aceleração de ponteiro, rotação da tela (as coordenadas normalizadas já seguem a tela).
