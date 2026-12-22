# FOSS Studio OS — estado do projeto e guia para continuar

Atualizado em 01/12/2026 (versões anteriores: 08/11, 19/11, 27/11 e 30/11), no fim de uma conversa longa entre o Root (dono do projeto) e o Claude. A fatia 3b do DDS foi feita em 30/11 por uma segunda sessão (ver o roteiro e `docs/protocolo-dds.md` 0.7); o resto do texto ainda descreve 27/11. Em 01/12 foram decididos a cota de memória, o desenho do `appsd` e os tipos de `background` (seção 9, `docs/appsd.md` e `docs/numeros.md`).
Este é o documento de devolução do handoff de 08/11: diz de onde parou e mostra o trabalho feito.
Serve para outra IA ou pessoa assumir sem a conversa original.

Marcas: **[D]** decidido pelo Root · **[P]** proposta minha, sem confirmação clara · **[?]** não conferido (memória do Claude ou pesquisa sem teste) · **[F]** feito e visto funcionando.

Documentos que acompanham: `docs/uids.md` (0.1), `docs/manifesto.md` (0.2), `docs/formato-app.md` (0.3), `docs/protocolo-dds.md` (0.7), `docs/appsd.md` (0.1), `docs/numeros.md` (0.1), `docs/constituição.md` (só o começo).

---

## 1. Quem é o Root e como trabalhar com ele

- Desenvolvedor solo, no Brasil, FOSS rigoroso. Escreve em português.
- Trabalha **pelo celular (Termux)**: respostas curtas, em partes, blocos que caibam numa colagem. Se diz "entendi nada" ou "?", explique com palavras simples e um exemplo.
- Quer **passo a passo, perguntando tudo**, uma decisão por vez. Pergunta "como Android e iOS fazem?" e "qual fica melhor?". Responde "ok" para aceitar. Às vezes responde só parte das perguntas: repita a que faltou, não presuma.
- Quer **menos complexidade** em geral, mas no DDS pediu para **não simplificar** (segurança e desempenho a mais).
- Segurança em primeiro lugar (senha na chave, PIN no downgrade, recusar em vez de normalizar).
- Não arrisca o celular (medo de brick). Kernel e builds pesados ficam no notebook.
- Honestidade: não dizer que funciona sem teste, marcar o que veio de memória, **não presumir a saída de um comando que ele não colou**. A saída colada costuma vir cortada no começo.
- Não quer rótulos como "modelo iOS" em mensagens de commit ou docs.
- Erros meus já corrigidos (não repetir): contar errado limites em bytes; usar `/tmp` do Termux; rodar patches duas vezes (os scripts têm `assert`); encadear `make test` e `git commit` sem condição (o commit `3c7dda6` ficou com testes falhando); colar blocos da pasta errada.

## 2. Ambiente

**Celular (Android com root, Termux)**
- Projeto em `~/os-audit/os`, git, branch `master`. A raiz é ao mesmo tempo repositório e árvore do rootfs: `rootfs-noroot.sh` copia tudo menos `sdk output tools ramdisk lost+found`.
- Testes no Debian via proot (`g++`):
  `proot-distro login debian --bind $HOME/os-audit/os:/home/devzin/os -- bash -c 'cd /home/devzin/os/<pasta> && make test > out.txt 2>&1; echo "rc=$?"'`, depois `grep -v '^ok' out.txt | tail`. Pastas: `sdk/app` e `system/dds`.
- Binário nativo do `app` no Termux (`clang`), em `sdk/app`:
  `make CXX=clang++ CC=clang BUILD=build-termux CXXFLAGS_EXTRA=--target=aarch64-linux-android28 build-termux/app`, e testar com `sh tests/e2e_*.sh build-termux/app`.
- Build do sistema (init, spawnd, appsd, dds novo, framework C++, ramdisk): `tools/build.sh` no Debian (rodado com `sudo` simulado e `EUID=0`; `rc=0`, 183 s). `tools/build.config` atual: `BUILD_SPLASH=false`, `BUILD_INIT`, `BUILD_CPP_FRAMEWORK`, `BUILD_RAMDISK` true; `BUILD_ROOTFS` e `BUILD_BOOTIMG` false.
- QEMU: `tools/run-cli.sh` (`-nographic`, sair com `Ctrl+A` e `X`).
- **Armadilhas do Termux [F]:** `/tmp` do Termux não é gravável (dentro do Debian funciona); `/sdcard` sem symlinks; proot cai com `signal 11` em `lstat` de arquivo com hardlink; Termux não cria hardlink; glibc estática do Debian dá `Bad system call` (use `clang` do Termux); `getrandom` exige API 28 (`--target=aarch64-linux-android28`); `renameat2` só via `syscall`; ASan não roda no proot (UBSan roda); `memfd_create` com selos funciona no Termux. `sdk/app` só testa no Debian via proot: o `make` direto no Termux mistura objetos de duas toolchains (`__errno_location` x `__errno`) e falha na ligação; a cura é `rm -rf sdk/app/build` (a pasta não é versionada) e rodar de novo no proot; o `make test` inteiro leva alguns minutos por causa dos scripts `e2e_*`, então não interromper com Ctrl+C.
- Notebook: Arch x86_64, kernel 6.6.21 em `tools/linux-6.6.21` (`~/kernel-build.sh`). Não instalar `libelf`. Pendente nele: `RUN_HARDLINK=1 make test` em `sdk/app` e ASan em `system/dds`.
- Esta IA não acessa o aparelho: tudo depende do que o Root cola.

## 3. Estado atual

**Sistema base (de 08/11, não retestado) [F]:** boot no QEMU até o `dds` antigo e shell; kernel 6.6.21 com PSI, namespaces, quota, Landlock, eBPF, dm-verity, fscrypt etc.; RootC congelado.

**Limpeza de Java [F]** (commit `dbbb466`): removidos `framework.jar`, `sdk/tools/buildapp`, app `Teste`, blocos Java do `build.sh`, flags Java do `buildconfig.py`/`build.config`. O `buildconfig.py` agora conhece `BUILD_CPP_FRAMEWORK` e `BUILD_SPLASH`. Build vivo validado depois da limpeza.

**`sdk/app` (passos 1 a 7) [F]:** terceiros (zstd 1.5.7, Monocypher 4.0.2, hashes conferidos), SHA-256, leitor de manifesto 0.2, formato `.app` 0.3 com assinatura Ed25519 (rótulo `FSA`), verificação com zstd só depois da assinatura, chave secreta cifrada com senha (Argon2id 64 MiB/3 passadas, ~1 s no aparelho), `keygen`, `pack`, `verify`, registro de apps (uid 10000 a 19999, `state`), `install` transacional, `list`, `remove`. 17 binários de teste mais 4 scripts passam no Debian; os scripts passam no binário nativo do Termux. Detalhes nos docs.

**DDS novo (`system/dds/`) — protocolo 0.6 [D]; código testado no Debian [F]**
- `msg`: tabela única de 19 tipos (decode/encode/fuzzer saem dela). 75 casos de limite; fuzzer sem violar a invariante canônica; UBSan passou.
- `core`: núcleo por eventos, sem sockets. 48 conexões (16 reservadas ao sistema, 32 de apps), 1 conexão por uid de app e 4 por uid de sistema, 8 janelas por uid, 1000 msg/s com rajada 200 (4000/800 para o sistema), `id_da_janela`, transações de até 16 mensagens, buffers triplos com posse/geração/mailbox, resize com buffer aposentado, snapshot de fundo por cópia, cota de memória em bytes, prazo de resposta (aviso em 5 s, desconexão em 15 s), TRIM. Fuzzers com invariantes e conferência de vazamento do alocador.
- `memfd_alloc` e `server`: alocador `memfd` com selos SHRINK|GROW|SEAL, `epoll`, `SOCK_SEQPACKET`, `SO_PEERCRED`, `SCM_RIGHTS` com contagem exata, fila de saída limitada (cliente lento é desconectado). Teste com 16536 mensagens válidas sem derrubar ninguém e sem vazar fds.
- Commits: `0b7f6a1` (3a), `07e35a5` (2b2).

**Não existe ainda:** composição e saída `fbdev` (4), adaptação do framework ao protocolo novo, `appsd`, `inputd`, `installd` (código e testes prontos em `system/installd`, `docs/installd.md`; falta entrar na imagem), `othinstalld`, `notifd`, `systemui`, launcher (v0 pronto: o `appsd` o abre sozinho e a grade aparece no QEMU e, nativo, no celular via `devhost`; falta abrir um app de verdade pela grade; `docs/launcher.md`), `userdata.img`, verificador de PIN, `dds_test` contra o `dds.c` antigo (nunca criado; o `dds.c` antigo será substituído).

**Dívidas e problemas conhecidos**
- Commit `3c7dda6` com testes falhando no histórico (corrigido depois).
- Limites numéricos que inventei (dimensões 16384, posição ±65536, duração até 60000 ms etc.) estão no código e no doc 0.4 como **[P]**.
- Cota por uid decidida: o maior entre 48 MB e 4 telas cheias + 10% (calculada da tela; 1440×3200 ≈ 77 MB). **Sem teto global de memória [D]** (decisão do Root, 01/12): Android e iOS não têm cota global fixa e reagem à pressão de memória; **a reação ainda não existe** (**o `appsd` lê o `/proc/pressure/memory` sozinho, como o `lmkd` do Android, e encerra apps em segundo plano [D]; o DDS e o `dds-ctl` não mudam**; a validar no QEMU; o kernel `tools/kernel-6.6.21.config` tem `CONFIG_PSI=y`; ordem de encerramento e limiares ainda a decidir), então o pior caso hoje é 32 conexões de app × a cota por uid (1,5 a 2,5 GB). `CoreConfig::global_quota` continua valendo se alguém quiser um teto. A faixa provisória (300 apps, 500 sistema) é **palpite**; o uid do `appsd` deixou de ser palpite: 1002, ver `docs/uids.md`; medir `MemAvailable` no aparelho.
- ASan só no notebook; hardlink só com `RUN_HARDLINK=1` fora do proot.
- `tools/.gitignore` não rastreado, origem desconhecida.
- `bin/` (402 links busybox) e `system/framework/cpp/build/*.o` versionados; `bin/` precisa continuar (o rootfs o copia), os `.o` podem sair.
- `docs` e `logs` entram no rootfs sem querer.
- Fence (`eventfd`) do `COMMIT` é aceito e fechado; uso real fica para a composição.
- `dds.c` antigo: leitura bloqueante, imagem de app fechado fica na tela, `z_order` do cliente, socket em `/tmp`, formato RGBA no fio vs BGRA no fb, `DDSClient.hpp` nunca testado.

## 4. Arquitetura decidida

Processos (cada daemon com uid fixo) **[D]**: `init`, `dds`, `inputd`, `appsd`, `installd` (+ filho sem privilégio), `othinstalld`, `notifd`, `systemui`, launcher (app comum, ação `home`), `configuracoes`, `teclado`.

**DDS [D]:** `SOCK_SEQPACKET` em `/dev/socket/dds` (modo 0666; defesa é identidade e cotas), uid por `SO_PEERCRED`, cliente nunca escolhe z-order; formato único BGRA pré-multiplicado (o `render.c` e o `DDSClient` precisam migrar de RGBA); buffers criados pelo DDS como `memfd` com selos; 3 buffers por janela; área suja e oclusão; nunca ler o framebuffer; primeiro plano decidido só pelo `appsd`, via canal `dds-ctl`; `BACKGROUND` gera snapshot por cópia e libera os buffers; `FOREGROUND` realoca e mostra o snapshot até o primeiro quadro novo; travamento detectado só depois de evento enviado (sem PING periódico); cursor sempre do sistema (faixa 900); captura de tela só pelo `systemui`, com janelas seguras; uma tela no v1; `SCREEN_CHANGED` reservado.

**Canal `dds-ctl` (3b, feito em 30/11; ver protocolo 0.7) [F]:** lista de mensagens aceita pelo Root [D]; o resto, aceito de forma geral ("faça toda essa parte") [P]. mesmo cabeçalho de 8 bytes, tabela própria. `appsd`→DDS: `BACKGROUND`, `FOREGROUND`, `CTL_BEGIN`, `CTL_END` (a troca de apps entra num quadro só). DDS→`appsd`: `UNRESPONSIVE`, `WINDOW_GONE`, `SNAPSHOT_READY`, `WINDOW_NEW`. Só o uid do `appsd`. `FRAME` só para janelas que pediram `REQUEST_FRAME`, a cada tique de `timerfd` na taxa da tela (o núcleo precisa guardar a pendência).

**Resto da arquitetura** (ciclo de vida de apps, ações entre apps, launcher, serviços básicos, fora do v1): como no documento de 08/11 e nos docs de manifesto e pacote; nada mudou. Fora do v1: temas/fontes como pacote, dependências, rotação/revogação de chave, permissão "essencial", `[component]`, `*/*`.

## 5. Pacote, manifesto e instalação

Ver `docs/manifesto.md`, `docs/formato-app.md`. Pontos-chave **[D]**: manifesto estrito de forma canônica única, chaves em inglês; `.app` com magia `FSOAPPKG`, assinatura obrigatória sobre `"FSA" || SHA-256(cabeçalho||manifesto||índice)`; chave fixada na primeira instalação; `install` transacional com staging, limpeza de sobras e `flock`; `remove` apaga ou `--manter-dados`; `--downgrade` recusado se existir `data/system/pin` (sem verificador de PIN ainda); fora desta versão: popup do `othinstalld`, permissões concedidas, `chown`, encerrar app aberto.

## 6. Convenções de código

- C++17 enxuto, sem exceções nem RTTI **[D]**; erros por `bool` mais struct, não `Resultado<T>` **[P]**.
- Identificadores em inglês; comentários e mensagens ao usuário em português **[D]**. Primeira linha: `// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD` **[D]**.
- `-Wall -Wextra -Werror` só no código próprio; checar o retorno de todo `snprintf`; `(void)` em retornos ignorados.
- Scripts de patch com `assert` em cada troca. Commit só depois de `make test` passar.
- Licença do projeto: não escolhida (GPL v2 com licença dupla foi citada **[?]**).

## 7. Roteiro

1. **Fatia 3b do DDS: feita** (`ctl.*`, `Core::on_vsync`, `timerfd` no `Server`; 6 suítes, também com UBSan e ASan). Mudança de comportamento: FRAME não liga mais o prazo de resposta, só o FOREGROUND. Uids decididos em 30/11 (`etc/uids`, `docs/uids.md`, `uidtab.*`; `appsd` = 1002). Pendente de confirmação do Root, por serem [P]: limite de 16 comandos por transação e prazo só depois do FOREGROUND.
2. **Fatia 4:** composição (back buffer em RAM, área suja, oclusão, NEON), saída `fbdev`, snapshots reais, fence.
3. **Adaptar o framework:** `render.c` para BGRA pré-multiplicado (3 pontos: mistura de retângulos, de glifos, carregador de PNG), `DDSClient`/`Window.hpp:54`/`Canvas.hpp`; trocar o `dds.c` antigo e testar no QEMU.
4. `appsd` e `spawnd` (desenho em `docs/appsd.md`; bibliotecas de mensagens e regras feitas em 02/12; em 11/12 o `spawnd` e o programa `appsd` com socket, o `appctl` e o `init` que os inicia, ainda sem app instalado de verdade no QEMU), `inputd`, `installd` (com `setrlimit` de 16 MiB), `othinstalld`, `userdata.img` com quota, verificador de PIN, launcher e `systemui`.
5. Limpezas: tirar `build/*.o` do git, excluir `docs` e `logs` do rootfs, rodar ASan e `RUN_HARDLINK=1` no notebook.
6. Hardware próprio (Moto G5, Radxa) só depois de launcher decente.

## 8. Em aberto

- Licença do projeto; textos das permissões; ações padrão além de `home`, `open`, `send`. (`background` com tipos, aviso, visibilidade e concessão: decididos em 01/12, ver seção 9.)
- Mapa uid→faixa de empilhamento e `/etc/dds-bands`. A lista de uids de sistema está decidida em `etc/uids` e `docs/uids.md` (30/11).
- Taxa real de atualização do fbdev (aparelho e QEMU); vsync real depende do driver **[?]**.
- Cursor: quem desenha.
- Tudo sobre como Android e iOS fazem veio de memória do Claude **[?]**; exceção conferida em 30/11: o watchdog e o snapshot do iOS (documentação da Apple, páginas "Addressing watchdog terminations" e "Preparing your UI to run in the background"). Conferidos em 01/12 nas páginas oficiais: prazos de ANR, `lmkd`, ordem de encerramento e ciclo de vida de processos do Android, tipos de foreground service, modos de segundo plano do iOS, `beginBackgroundTask` e transferências em segundo plano (lista e fontes em `docs/numeros.md`).
- Detecção de app em primeiro plano travado, pela entrada (`inputd`); prazo para o `CTL_END`.

## 9. Decisões de 01/12/2026

Todas do Root, uma por vez, com as fontes em `docs/numeros.md`.

- **Prazos mantidos [D]:** 5 s de aviso e 15 s de desconexão, depois do `FOREGROUND`. O 5 s bate com o ANR do Android.
- **Cota por uid [D, feito]:** o maior entre 48 MB e 4 telas cheias + 10% (1080×2400 fica em 48 MB, 1440×3200 em ≈ 77 MiB). `core_default_uid_quota` em `system/dds/core.h`; commit `417eca2`.
- **Sem teto global de memória [D, feito]:** Android e iOS não têm cota global fixa nas páginas lidas. Pior caso até a reação existir: 32 apps × a cota por uid, de ≈ 1,5 a ≈ 2,4 GiB. `CoreConfig::global_quota` continua valendo se definido; commit `b0382e2`.
- **Pressão de memória no `appsd` [D]:** ele lê o `/proc/pressure/memory` como o `lmkd`; o DDS e o `dds-ctl` não mudam; commit `8878582` (só documentação). A validar no QEMU **[?]**.
- **Três classes de app na v1 [D]:** primeiro plano, segundo plano com trabalho, segundo plano em cache.
- **`background` com tipos [D, feito]:** `background.audio` e `background.transfer` na seção `[permission]` do manifesto (11 permissões, bits 0x7FF); o nome `background` sozinho não existe mais; commit `431f030`.
- **Testes:** DDS, 7 suítes, 429 `ok`, `rc=0`, também com UBSan; no Termux 420 `ok` (o teste do socket real do `dds-ctl` pula quando o uid não é de sistema, 9 checks). `sdk/app`, no Debian via proot: 570 `ok`, `rc=0`.
- **Aviso de início e fim [D]:** o app avisa o `appsd` por tipo; o `appsd` confere o manifesto e recusa o que não foi declarado (modelo do Android). Descartado: serviço do sistema executando a transferência (iOS).
- **Visibilidade [D]:** sem notificação obrigatória do app. Dois níveis de concessão por app e por tipo ("só em uso", padrão, e "sempre"); com "sempre" o app escolhe se mostra o indicador da barra (regra do iOS); a lista de apps ativos com botão Parar (Android 13) mostra sempre todos. Quem concede: só o `configuracoes`.
- **Indicador [D]:** para apps com "sempre", o padrão é ligado; o app só o desliga se pedir.
- **Início e duração [D]:** o aviso de início só é aceito de app em primeiro plano ou que já tem trabalho ativo; sem tempo máximo na v1.
- **Ordem de encerramento sob pressão [D]:** cache (menos recente primeiro, app anterior e launcher por último), depois trabalho em segundo plano, e o primeiro plano só em pressão crítica.
- **Canal dos apps com o `appsd` [D]:** socket `SOCK_SEQPACKET` em `/dev/socket/appsd`, `SO_PEERCRED` e o formato do DDS; mensagens `BG_BEGIN`, `BG_END` e `BG_RESULT` (códigos 0 a 3), com padrões idempotentes. Detalhes em `docs/appsd.md`.
- **Fatia 1 do `appsd` [F]:** `system/appsd/` (`msg.*`, `bg.*`, testes e `Makefile`); 69 `ok`, também com UBSan e ASan; os testes pegaram 7 de 7 mutações feitas no código em uma cópia.
- **Primeiro plano e `OPEN` [D, 02/12]:** só um `OPEN` explícito muda o primeiro plano; só o launcher e uids de sistema podem pedir (um app em primeiro plano abrir outro poderia gerar laço); alvo identificado por uid; `OPEN`(3) e `OPEN_RESULT`(102) com códigos 0 a 3. **Consequência em aberto:** `open`/`send` entre apps precisam passar pelo sistema. Fatia 2 parte 1 feita [F] (`open.*`, 117 `ok`, também com UBSan e ASan, 7 de 7 mutações pegas); a parte 2 também está feita [F] (`plan.*`, 154 `ok`, também com UBSan e ASan): o limite de 16 comandos fica como está [D], e a janela que nasce no app da vez ganha `FOREGROUND` sozinha [D].
- **Criação do processo do app [D, 03/12]:** um processo próprio, o `spawnd`, com uid próprio 1010 e sem root (só `CAP_SETUID` e `CAP_SETGID`; a decisão de rodar como root foi trocada em 03/12), e o `init` o reinicia; o `appsd` fica sem privilégio e pede só pelo uid; o `spawnd` acha o app no registro e executa o `executable` do manifesto; o app nasce com uid próprio, `no_new_privs` e Landlock (`seccomp` depois). Canal `appsd`↔`spawnd` [D]: `SPAWN`, `KILL`, `SET_STATE`, `SPAWN_RESULT` (códigos 0 a 4) e `EXITED`; o `KILL` e o `EXITED` existem porque o `appsd` sem privilégio não consegue matar apps de outro uid. **Memória do app [D, 03/12]:** cgroup v2 por app, com limite mole e duro; dois estados (primeiro e segundo plano) em fração do `MemTotal` (teto duro 62,5% nos dois, mole 56,25% e 33,75%), `SET_STATE` avisa o `spawnd` a cada troca. **Outros limites [D]:** `RLIMIT_NOFILE` 32768 (como o Android), `pids.max` 4096 e `cpu.weight` 100 em primeiro plano e 20 em segundo plano, sem corte de CPU (números fora o primeiro são palpites [P]). Fatia 1 do `spawnd` feita [F] (`system/spawnd/`, 145 `ok`, também com UBSan e ASan, as mutações feitas foram todas pegas, e testada também com clang); a parte com `fork`, socket e cgroup ainda não existe. Plano de lançamento (`launch.*`) feito [F]: caminhos, `HOME`, cgroup `app-<uid>`, uid=gid, 246 `ok`. App que não morre ao `KILL` [D]: o `spawnd` espera o `EXITED`, sem mensagem nova. Processo do app [D, 03/12]: descritores fechados a partir do 3 com entrada, saída e erro em `/dev/null`; ambiente só com `HOME` = pasta de dados do app. **Landlock [D, 04/12]:** lista curta fixa no código: leitura/execução de `/lib`, `/lib64` e `apps/<id>`; leitura/escrita de `data/<id>` e `/dev/null`; sockets do DDS e do `appsd`; o resto negado (a conferir no QEMU [?]). **Cgroup [D, 04/12]:** o `init` monta o cgroup v2, cria a pasta base, liga os controladores e a entrega ao uid 1010; o `spawnd` só cria `app-<uid>` e escreve os limites (a conferir no QEMU [?]); **correção [F, 10/12]:** o `spawnd` mora em `fso/spawnd` e a base do cgroup é `/sys/fs/cgroup/fso`, porque o ancestral comum precisa ser do uid 1010 (`docs/appsd.md`, `docs/init.md`). **`init` [F, 10/12, provado no QEMU]:** `system/init/` (substitui `tools/init.c`): `etc/services` (`dds`, `appsd`, `spawnd`, `shell`), supervisor com reinício 5 s depois do início anterior, só log, nunca reinicia o aparelho; o `dds` antigo passa a rodar como uid 1000 (se a tela não subir, `root` na linha dele). **Pastas [D, 04/12]:** `<root>` = `/` (`/apps/<id>`, `/data/<id>`, `/data/system/packages`), passado ao `spawnd` como argumento. **Socket do `spawnd` [F, 04/12]:** `SpawnServer` (`server.*`), só uid 1002, `SpawnBackend` falso nos testes, 80 `ok` no teste do servidor, gcc, clang, UBSan e ASan. **Manifesto instalado [D, 04/12]:** o instalador passa a guardar o manifesto verificado em `data/system/manifests/<id>` (o `spawnd` precisa do `executable`, o `appsd` das permissões); feito [F, 05/12]: `install` grava (bytes assinados, antes do registro, desfaz se o registro falhar), `remove` apaga, a limpeza apaga órfãos; app instalado antes dessa mudança não tem manifesto e precisa ser reinstalado. **Leitura do registro no `spawnd` [F, 05/12]:** `lookup_app`/`launch_for_uid` (uid → id → `executable` → plano de lançamento), com o leitor do instalador; 54 `ok`, suíte do `spawnd` 380 (369 no Termux). `limits.*` e `spawn.*` do `spawnd` viraram `applimits.*` e `appspawn.*` (06/12), por colidirem com cabeçalhos do sistema. Detalhes e o que falta em `docs/appsd.md`.
- **Aberto (ver `docs/appsd.md`):** limiares de pressão, o canal do `appsd` com o `systemui` e o `configuracoes`, como ele cria o processo, detecção de primeiro plano travado, o popup de instalação e quem reinicia o `appsd`.

## Como retomar

1. `cd ~/os-audit/os && git status --short && git log --oneline | head -8`.
2. Rodar `make test` em `sdk/app` e em `system/dds` (comando na seção 2); esperar `rc=0` e nenhum `FALHOU`.
3. Binário nativo: compilar `sdk/app` com `clang` e rodar os quatro `e2e_*.sh`.
4. No notebook: `RUN_HARDLINK=1 make test` em `sdk/app` e `make test SAN=-fsanitize=address,undefined BUILD=build-san` em `system/dds`.
5. Confirmar com o Root as decisões [P] da 3b (seção 7, item 1) e seguir com a fatia 4, uma decisão por vez.
