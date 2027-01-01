# Emulador do FOSS Studio OS

Rodar o sistema no celular Android, sem root e sem KVM, vendo a tela e tocando nela.

Marcas: [F] verificado, [P] proposta, [D] decidido, [?] não conferido.

## Regra [D, 17/12]

**O OS é um só.** O emulador é um plugin: o build gera o sistema, o usuário joga o resultado no emulador e
ele roda, exatamente como no aparelho (mesmo kernel 6.6.21, mesmo init, mesmo DDS, mesmos dispositivos
virtio). O emulador não tem variante do sistema, nem modo "hospedado", nem outro kernel. O que o emulador
sabe do sistema está todo num manifesto dentro do pacote.

Descartados por essa regra [D]: DDS "hospedado" (um DDS com saída e entrada diferentes) e UML (outro
kernel, outros drivers de tela e entrada, base diferente da nossa). O motivo é o mesmo: provar uma coisa
que não é o sistema.

## Requisitos

1. Sem root e sem KVM.
2. Sistema inteiro, kernel incluso.
3. Desempenho bom dentro do que o motor permite.
4. Forma final: app Android (APK). No caminho, a tela pelo Termux:X11.

## O pacote (.osb)

`tools/osb.py pack` junta `output/Image`, `output/ramdisk.img` e `output/rootfs.img` num `.osb` (tar.gz) com
um `os.json`. `tools/osb.py run` (e, depois, o app) lê o manifesto e monta o QEMU. O manifesto diz: arquitetura,
máquina, CPU, memória, linha de comando do kernel, dispositivos virtio, e o hash dos três arquivos.

Um `.osb` pode vir de fora, então é tratado como não confiável: só os quatro arquivos esperados, só
arquivos comuns, hash conferido, manifesto pequeno, e o manifesto só escolhe entre opções conhecidas
(dispositivos `virtio-*` por nome, sem argumentos livres do QEMU). Testes: `python3 tools/test_osb.py`.

O pacote não é o aparelho: a assinatura, o PIN e as chaves não entram (o repositório é público e o pacote
só leva o que `tools/build.sh` produz).

## Motor

- **QEMU em TCG [F]:** funciona em qualquer Android ARM64 a partir do 8, sem root e sem KVM; custa a CPU
  emulada (código simples de 2 a 5 vezes mais lento que nativo, pior em JIT). É o motor padrão.
- Ajustes que `osb.py run` aplica (`--no-tune` desliga): `-accel tcg,thread=multi,tb-size=512` (256 com
  menos de 2 GB de RAM), vindos do guia de desempenho do Podroid [F]. **Medido no celular do Root, 17/12,
  QEMU 11.1.2, até `init: dds: iniciado`, 2 rodadas cada [F]:**

  | variante | boot |
  |---|---|
  | ajustes, 1 CPU (padrão) | 8,8 e 8,9 s |
  | sem ajustes, 1 CPU | 11,6 e 10,7 s |
  | sem ajustes, 4 CPUs | 24,8 e 22,7 s |
  | ajustes, 4 CPUs | 27,5 e 26,6 s |

  Os ajustes ganham cerca de 20%; `-smp 4` custa de 2,5 a 3 vezes (o boot é de uma thread só). Por isso o
  padrão é `-smp 1`; `--smp N` fica para testar carga paralela. Só o boot foi medido: quadros por segundo
  e o efeito de `iothread` no disco ainda não [?].
- O `rootfs.img` que já foi inicializado em escrita volta com o diário sujo, e o kernel gasta cerca de 3,5 s
  em `EXT4-fs: recovery complete` a cada boot do pacote. Gerar o `rootfs.img` de novo
  (`tools/rootfs-noroot.sh`) antes de empacotar evita isso [?, ainda não medido].
- **AVF (pKVM) [F]:** quase nativo, mas só em aparelhos com pKVM e permissões dadas uma vez por ADB, e só em
  VM não protegida. Fica como motor opcional onde existir, se rodar o mesmo `Image` sem mudança [?].

## Vários aparelhos

Cada aparelho é uma pasta em `~/.osb/devices/NOME` (`OSB_HOME` muda o lugar) com um `device.json` (perfil) e,
depois do primeiro boot, um disco `qcow2` com o `rootfs.img` do pacote como base, via `qemu-img create -b`
[?, o QEMU 11.1 do Termux ainda não rodou isso]. O pacote é só de leitura e compartilhado; o que o aparelho
muda fica na camada dele.

```
osb.py device new tab --size 1920x1200 --ram 4096    # perfil: tela e memória (opcionais)
osb.py device list
osb.py run foss-studio-os.osb --device tab           # o estado do aparelho persiste
osb.py device rm tab --yes                           # apaga a camada, nunca o pacote
```

- O perfil só muda o que o QEMU entrega ao mesmo sistema: `-m` e `virtio-gpu-pci,xres=,yres=` [?, o OS com
  outra resolução ainda não foi visto rodando]. O sistema é o mesmo.
- Um aparelho só roda uma vez: o `osb.py` trava a pasta (`flock`) e a trava passa para o QEMU no `exec`, durando
  enquanto ele viver. Aparelhos diferentes rodam em paralelo (a CPU do TCG é o limite).
- Um estado só serve à versão do pacote que o criou; outra versão é recusada. Sem `--device` nem `--state` o
  disco é descartável (`snapshot=on`).
- `device rm` só apaga uma pasta com `device.json` válido do mesmo nome, e pede `--yes`.
- Em segundo plano o app pausa o aparelho em vez de manter o QEMU rodando [P].

## O app [P]

Implementação e o que falta: `docs/apk.md`.

Referência: LightTouch/Chestnut. As páginas dizem [F] que o app tem um assistente na primeira abertura,
toque direto na tela, botões de Home, Energia, Volume e Parar, rede desligada por padrão, painel de
desempenho do motor, armazenamento por aparelho com a base intocada e um processo por aparelho que escreve
os quadros em memória compartilhada; no Mac, barra com Home, girar, zoom, captura e gravação, selos
"Sleeping" e "Powered Off", logs e diagnóstico exportável. Não vi capturas de tela [?].

Para o nosso: tela do aparelho ocupando a janela, controles pequenos (Home, Energia, Volume, Girar,
Parar), assistente para escolher o pacote e o perfil, estados visíveis, painel de quadros por segundo,
log do console com exportar, captura e gravação, rede desligada por padrão. Fora: loja de apps e bateria
simulada.

## Fluxo de desenvolvimento em um comando (20/12) [F, testado com repositório e proot de mentira; `dev.sh test` passou 8 de 8 no celular do Root [F]]

    tools/dev.sh build     # compila + rootfs com 12 apps de demonstração + empacota ~/foss.osb e copia para Downloads com nome único; "em dia" se nada mudou
    tools/dev.sh test      # build + selftest (QEMU sem tela)
    tools/dev.sh view      # build + QEMU com VNC em segundo plano + Termux:X11 + osbview
    tools/dev.sh native    # devhost: DDS e launcher nativos numa janela X11, sem QEMU (instantâneo)

- `build` guarda em `output/.dev-stamp` um hash do commit, do que está modificado e do conteúdo dos arquivos novos;
  se for o mesmo e o `.osb` existir, pula tudo. `--force` refaz. Mostra o tempo de cada etapa e, se falhar, o fim do log.
- `DEV_DRYRUN=1` só imprime os comandos. `OSB=caminho` muda o pacote.
- `tools/selftest.py [PACOTE] [--timeout S] [--log ARQ] [--app UID] [--launcher UID] [--cmd CMD]` sobe o QEMU sem tela e
  confere, no console: (1) `appsd` iniciado (`init: appsd: iniciado`; a linha "abrindo o launcher" nem sempre aparece); (2) launcher criou a janela e mostrou um quadro; (3) `appctl open 10010` abre o
  app e ele mostra um quadro; (4) matar o app fecha a janela e o launcher volta. Imprime `PASSA`/`FALHOU` com o tempo
  de cada etapa; sai 0 se tudo passou, 1 se falhou (mostra o fim do console), 2 se o uso estiver errado.
  Log completo em `$TMPDIR/selftest.log`.
- `--install /test/demo.app [--id ID]` (o `dev.sh test` passa): mais 3 etapas, pelo installd de verdade: `instctl install` (devolve o uid), o app instalado abre, aparece e fecha, `instctl remove` e o `appsd` passa a recusar o uid. O `/test/demo.app` é o demoapp empacotado e assinado no build com uma chave descartável (`WITH_INSTALL_TEST=1`, `tools/rootfs-noroot.sh`). **[F]** passou no celular do Root: o seccomp do decodificador basta na imagem.
- `tools/guestrun.py [PACOTE] [--espera S] "cmd 1" "cmd 2"...`: sobe o pacote sem tela, espera o boot (30 s) e roda os comandos no shell do guest, mostrando a saída de cada um (`ps`, `ls -ln`, `dmesg`). Serve para olhar dentro do sistema quando o selftest falha.
- A linha de comando leva `vt.global_cursor_default=0`: o fbcon fica em `/dev/fb0` e o cursor de texto piscando
  (a cada 200 ms) redesenharia a tela do DDS. [?] efeito ainda não medido no aparelho.
- O pacote do emulador leva `kpti=off` (ADR-0008). Com KPTI, cada entrada e saída do kernel troca a tabela de
  páginas e o TCG descarta o TLB emulado. **Medido no celular do Root, 31/12, `tools/bench.sh` [F]:** 1000
  chamadas ao kernel caem de 146 ms para 12 ms; 16 MB de páginas novas, de 504 ms para 233 ms. O efeito no
  sistema inteiro ainda não foi medido. A linha é do pacote: outro aparelho define a sua.
- A linha de comando do kernel leva `printk.devkmsg=on`. Sem isso o kernel limita o que o init e os servicos escrevem em `/dev/kmsg` (padrao `ratelimit`: cerca de 10 linhas por 5 s, contadas no mesmo descritor que os servicos herdam) e **descarta linhas** do log: com o installd na imagem sumiram `init: spawnd: iniciado`, `init: shell: iniciado` e as linhas do launcher, e o selftest/guestrun achavam que o sistema tinha travado. **[F]** com a opcao o selftest voltou a passar. Mesma opcao na imagem de boot do celular (`tools/build.sh`).
- Testes: `python3 -B tools/test_selftest.py` (convidado de mentira) e `bash tools/test_dev.sh`.

## Como rodar no Termux, passo a passo (20/12) [F]

    python3 -B tools/osb.py pack --out ~/foss.osb         # depois de build.sh e rootfs-noroot.sh
    (termux-x11 :0 &) ; python3 -B tools/osb.py run ~/foss.osb --vnc        # console no terminal; Ctrl-A X sai
    DISPLAY=:0 tools/osbview/build/osbview $TMPDIR/osb-$(id -u)/vnc.sock     # outra sessão; o app Termux:X11 aberto
    python3 -B tools/vnc-probe.py $TMPDIR/osb-$(id -u)/vnc.sock              # diagnóstico: quantos pixels não pretos

- `WITH_DEMO_APPS=1` no `rootfs-noroot.sh` enche a grade do launcher com 12 apps de demonstração.
- Um QEMU de uma rodada anterior continua vivo e disputa o `vnc.sock`: `pkill -f qemu-system` antes de subir outro.
- A tela do QEMU é 1280x800 (padrão do `virtio-gpu`) e o TCG leva cerca de 5 s para o primeiro quadro do launcher.
  Para ver e tocar no sistema na velocidade do aparelho, sem QEMU, existe o `devhost` (`docs/launcher.md`): DDS e
  launcher nativos, 23 ms no celular; ele não tem `spawnd`/`appsd` de verdade nem uids.
- No Termux:X11 o toque só clica onde você toca no modo "Simulated touchscreen".

## Medida de desempenho (`tools/bench.sh`, R-009)

Roda os mesmos laços de pixel (480×1040) nativo e dentro do QEMU, com as opções do `osb.py run`; a segunda
rodada no emulador prende o QEMU nos 2 últimos núcleos. No Termux, depois de um build: `tools/bench.sh`.

Referência num servidor x86 (QEMU 8.2.2, TCG), que **não** vale para o celular: tela inteira em 0,4 ms
(`memcpy`), 1,1 ms (cópia opaca) e 2,5 ms (mistura com transparência) dentro do emulador; a primeira vez custa
até 2 vezes mais (tradução).

No celular do Root (31/12, Galaxy A16, QEMU do Termux) [F]: dentro do emulador os laços de pixel ficam de 7 a 16
vezes mais lentos que nativo, mas 1000 chamadas ao kernel passam de 0,22 ms para 109 ms e 16 MB de páginas novas
de 7 ms para 500 ms. Sem KPTI as chamadas caem para 12 ms e as páginas para 233 ms (ADR-0008).

## O que falta resolver

- **Tela e entrada pelo VNC do QEMU [P].** `osb.py run --vnc` liga `-vnc unix:CAMINHO` (a pasta do socket é
  só do dono) e `tools/osbview` é um cliente RFB minimo que mostra a tela numa janela X11 (Termux:X11) e manda
  o ponteiro e as teclas de volta: um canal só, sem root e sem QMP. Só fala RFB 3.7 ou 3.8 sem senha, pixel
  de 32 bits e codificação Raw (mais o aviso de mudança de tamanho). **Provado em 20/12 [F]:** `osb.py run --vnc` +
  `osbview` no Termux mostram a tela do QEMU 11.1 (a sintaxe `-vnc unix:` funciona). O toque pela janela ainda não
  foi provado no QEMU [?], e a lentidão do Raw (4 MB por tela cheia) não foi medida separada da do TCG. A APK precisará do mesmo
  cliente em outra linguagem; o protocolo é o contrato.
- **Entrada.** Pelo VNC (acima). O QMP (`tools/qemu-input.py`) fica como plano B; a tecla foi provada no
  QEMU (`sendkey`), o toque ainda não [?].
- **QEMU dentro da APK [F, Linxr]:** o binário vai em `jniLibs/arm64-v8a/` com nome `lib*.so`, porque o
  Android 10+ só executa o que está na pasta de bibliotecas nativas do app; é preciso `useLegacyPackaging`,
  um QEMU feito para a libc do Android (bionic) e consertar o caminho de busca das cerca de 50 bibliotecas dele.
- **Quadros sem cópia:** `AHardwareBuffer` com escrita da CPU e passagem por socket (API 26) [F]; falta
  confirmar o uso entre processos e a exibição sem cópia [?].
- Resolução menor ampliada pelo Android, pausa em segundo plano, snapshot do QEMU, testes de interface por
  script (toques injetados e capturas comparadas) [P, não medidos].

## Marcos [P]

| # | Entrega | Como se prova |
|---|---|---|
| M0 | Toque no QEMU (`tools/qemu-input.py`) | `ddsdemo: toque desce` no console |
| M1 | Pacote `.osb` e `osb.py run` com os ajustes (feito) | `python3 tools/test_osb.py`; boot no Termux, tempo antes e depois |
| M2 | `osbview`: tela do QEMU numa janela X11 por VNC (feito, provado em 20/12) | tela ao vivo no Termux:X11 |
| M3 | Toque e tecla pela janela | `ddsdemo: toque desce` no console |
| M4 | A APK: QEMU como `libqemu.so`, tela, toque, vários aparelhos | rodando no aparelho |
| M5 | Medições (boot, quadros por segundo) e testes de interface | tabela em `docs/numeros.md` |

## Disco de dados (FSOS-008)

`osb.py run PACOTE --data ARQ.qcow2` liga o disco de dados (2 GB virtuais, criado em branco se não existir).
`tools/dev.sh test` usa um disco novo e passa a ter 10 etapas: as 8 de antes, o disco formatado e montado, e um
segundo boot em que o arquivo gravado continua lá. O app Android ainda não liga esse disco (etapa 3).

O build passa a compilar o `mke2fs` do e2fsprogs v1.47.4 (`tools/e2fsprogs.sh`, GPLv2, ADR-0007): baixa a fonte
na primeira vez (precisa de `git` e rede no ambiente do build).

O `os.json` de um pacote novo traz `data: 1` (o sistema usa o disco de dados) e `build` (número de commits).
