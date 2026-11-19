# FOSS Studio OS — estado do projeto e guia para continuar

Atualizado em 19/11/2026 (versão anterior: 08/11/2026), no fim de uma conversa longa entre o Root (dono do projeto) e o Claude.
Serve para outra IA ou pessoa assumir o trabalho sem precisar da conversa original.

Marcas: **[D]** decidido pelo Root · **[P]** proposta minha, sem confirmação clara · **[?]** não conferido (veio de memória do Claude ou de pesquisa sem teste) · **[F]** feito e visto funcionando.

Documentos que acompanham este: `docs/manifesto.md` (manifesto, rascunho 0.2), `docs/formato-app.md` (bytes do `.app`, rascunho 0.3) e `docs/constituição.md` (preâmbulo, só o começo).

---

## 1. Quem é o Root e como trabalhar com ele

- Desenvolvedor solo, no Brasil, com filosofia FOSS rigorosa. Escreve em português.
- Trabalha **pelo celular (Termux)**: respostas curtas, em partes, blocos que caibam numa colagem. Quando fica técnico demais ele diz "entendi nada" ou "?": explique em palavras simples, com um exemplo.
- Pediu **passo a passo e perguntando tudo** antes de escrever código. Quer decidir cada ponto, uma pergunta por vez.
- Costuma perguntar **"como Android e iOS fazem?"** e "qual fica melhor?" antes de decidir. Responde "ok" para aceitar. Às vezes responde só uma de várias perguntas: repita a que faltou, não presuma.
- Quer **menos complexidade**: cortou revogação, sucessor, receita de build, limites de recurso, dependências entre pacotes, a opção "essencial" nas permissões.
- Quer **segurança em primeiro lugar** (pediu senha na chave, PIN no downgrade, recusar em vez de normalizar).
- Não quer arriscar o celular (medo de brick). Builds pesados e kernel ficam no notebook.
- Combinados de honestidade: não dizer que algo funciona sem teste, marcar o que veio de memória, e **não presumir a saída de um comando que ele não colou**. A saída colada costuma vir cortada no começo: confira o que faltou.
- Erros meus já corrigidos (não repetir): achar que o Java ainda era parte viva; esperar bytes `ff 00 00` num pixel que o `dds` grava como `00 00 ff`; copiar um `Image` antigo depois de um `make` que falhou; contar errado limites em bytes (`id` de 64 bytes, `version` de 23 bytes, caminho de 64 bytes); usar `/tmp` do Termux; rodar blocos de patch duas vezes (os scripts têm `assert` para parar).

## 2. Ambiente

**Celular (Android com root, Termux)**
- Projeto em `~/os-audit/os`, git, branch `master`. O `run.sh` e o `buildconfig.py` esperam `~/os` (link `ln -s ~/os-audit/os ~/os` **[?]** confirmar).
- **Dois jeitos de compilar a ferramenta `sdk/app`:**
  - Testes (`make test`), no Debian via proot, com `g++`:
    `proot-distro login debian --bind $HOME/os-audit/os:/home/devzin/os -- bash -c 'cd /home/devzin/os/sdk/app && make test > out.txt 2>&1; echo "rc=$?"'` e depois `grep -v '^ok' out.txt | tail -n 30`.
  - Binário nativo do Termux (o que roda no celular), com `clang` do Termux, fora do proot, na pasta `sdk/app`:
    `make CXX=clang++ CC=clang BUILD=build-termux CXXFLAGS_EXTRA=--target=aarch64-linux-android28 build-termux/app`
    e testar com `sh tests/e2e_manage.sh build-termux/app` (e `e2e_pack.sh`, `e2e_verify.sh`, `e2e_keygen.sh`).
- Builds do sistema (init, dds, framework) no Debian via proot. O Arch não instala no proot. `tools/build.sh` original pede `sudo` e `/os`; para o Termux, `tools/build.config` com `BUILD_INIT`, `BUILD_DDS`, `BUILD_CPP_FRAMEWORK`, `BUILD_RAMDISK` em `true` e os demais `false` (as linhas do fim sobrescrevem as de cima).
- O rootfs sai de `tools/rootfs-noroot.sh` (`mke2fs -d`, sem montar). Dentro do Debian: `export MOSB_OS=/home/devzin/os`.
- QEMU no Termux: `tools/run-cli.sh` (`-nographic`; sair com `Ctrl+A` e `X`). Argumentos: `-M virt -cpu cortex-a57 -m 2048 -kernel output/Image -initrd output/ramdisk.img -drive file=output/rootfs.img,format=raw,if=none,id=hd0 -device virtio-blk-device,drive=hd0 -device virtio-gpu-pci`, `-append "root=/dev/vda rw console=ttyAMA0 init=/init"`.
- **Armadilhas do Termux (todas vistas [F])**:
  - `/sdcard` não aceita symlinks; o `/tmp` do Termux não é gravável (dentro do Debian o `/tmp` funciona; guarde saídas no home).
  - Colar várias linhas num `login` interativo do proot embaralha: use `-- bash -c '...'`.
  - **proot cai com `signal 11`** ao fazer `lstat`/`stat` num arquivo com hardlink. O Termux puro nem deixa criar hardlink (`Permission denied`). Por isso o caso de hardlink do `test_scan` só roda com `RUN_HARDLINK=1`, fora do proot (notebook).
  - Binário **glibc estático** compilado no Debian carrega no Termux mas morre com `Bad system call` (seccomp do Android). Binário dinâmico do Debian nem carrega (loader ausente). Solução: compilar o `app` com o `clang` do Termux (bionic).
  - `getrandom` no bionic exige API 28: usar `--target=aarch64-linux-android28`. Redefinir `__ANDROID_MIN_SDK_VERSION__` à mão falha com `-Werror`.
  - `renameat2(RENAME_NOREPLACE)` funciona via `syscall(__NR_renameat2, ...)` (a função da libc só existe na API 30).
  - `proot` não é isolamento de segurança.

**Notebook (Arch Linux x86_64, Lenovo IdeaPad 3 15IML05; tela com defeito físico de fantasma)**
- Kernel em `/home/devzin/os/tools/linux-6.6.21`, compilado com `~/kernel-build.sh`; saída em `~/kernel-saida`.
- Pacote necessário `bc`. **Não instalar `libelf`** (conflita com `elfutils`). Compilar como usuário comum, com `set -o pipefail`.
- Arquivos levados ao celular com `python -m http.server 8000` e `curl`, conferindo `sha256sum`.

**Esta IA não tem acesso ao aparelho nem à rede dele.** Tudo que depende da máquina do Root precisa ser colado por ele.

## 3. Estado atual

**Sistema (sem mudanças desde 08/11) [F]**
- Boot no QEMU: kernel novo → `/init` estático → ext4 em `/dev/vda` → `/system/server/dds` → shell.
- Build no Termux (Debian) de `init`, `dds`, framework C++ (46 componentes) e ramdisk. O ramdisk precisa de `/init` na raiz.
- Kernel novo (`Image` de 38 MB): `PSI`, `NET_NS`, `QUOTA`, `LANDLOCK`, eBPF, SELinux (sem política), `FS_VERITY`, `FS_ENCRYPTION`, `DM_VERITY`, `ZRAM`, `9P`, `VIRTIO_INPUT`, `IKCONFIG_PROC`; `FHANDLE` desligado. Config em `tools/kernel-6.6.21.config`; o antigo em `output/Image.antigo`.
- Uns 18 mil linhas próprias antes do `sdk/app`. Java removido. O compilador do RootC foi perdido: RootC **congelado**.
- Problemas conhecidos do `dds.c`: app lento trava os outros; imagem de app fechado continua na tela; redesenha a tela inteira a cada quadro; só 16 conexões sem limite por uid; aceita o `z_order` do cliente; socket em `/tmp/dds.sock` sem permissões; não confere o formato da tela.

**Ferramenta `app` (`sdk/app/`), passos 1 a 7 feitos [F]**
- `third_party/`: zstd 1.5.7 (só `lib/common`, `compress`, `decompress`; hash do tarball conferido) e Monocypher 4.0.2 (tarball do site, hash conferido; o do GitHub difere só na linha 1, conferido com `diff`), cada um com `ORIGEM.txt`. A pasta `baixados/` está no `.gitignore`.
- `lib/`: `sha256`, `manifest_text` e `manifest` (leitor do manifesto), `package` (rodapé, cabeçalho, índice), `verify` (`verify_package` + assinatura), `chunk` (`read_chunk`/`read_file`), `keyfile`, `sysio` (`getrandom`, senha), `scan`, `build`, `output`, `registry`, `install`, `remove`.
- `tool/app.cpp`: `keygen`, `pack`, `verify`, `install`, `list`, `remove`.
- Testes: 17 binários (`test_*`) + 4 scripts (`e2e_keygen.sh`, `e2e_pack.sh`, `e2e_verify.sh`, `e2e_manage.sh`), todos passando no Debian; os scripts também passam no binário nativo do Termux.
- Medido: Argon2id com 64 MiB e 3 passadas leva cerca de 1 s no aparelho (medição por `date +%s`, ±1 s).
- Testes manuais feitos: pergunta de `saida2.app` com `s` e `n`; Ctrl+C durante a montagem apaga o temporário; senhas diferentes no `keygen` são recusadas. Não confirmado visualmente: Ctrl+C durante a digitação da senha devolve o eco.
- Pendências de verificação: rodar `RUN_HARDLINK=1 make test` no notebook; conferir `git status` limpo; o `docs/formato-app.md` foi alterado por scripts cuja saída não vi (rótulo `FSA` no lugar de `FSAP1`, seção "Quadro zstd de cada chunk") **[?]**.

**Não existe ainda:** `dds_test`, `appsd`, `inputd`, `installd`, `othinstalld`, `notifd`, `systemui`, `configuracoes`, `teclado`, launcher, `userdata.img`, verificador de PIN.

## 4. Arquitetura decidida

**Processos** (cada daemon com uid fixo, lista em `/etc` **[D]**)

| Peça | Papel |
|---|---|
| `init` | sobe os daemons e os reinicia se morrerem |
| `dds` | compositor e gerente de janelas; não vê a entrada |
| `inputd` | lê `/dev/input`, entrega eventos ao app por um canal por janela; consulta o `dds` na hora do toque |
| `appsd` | inicia e encerra apps (uid, grupos, cgroup), decide o primeiro plano, resolve ações, fecha apps por pressão de memória |
| `installd` | privilegiado; grava o app; um filho sem privilégio lê, descomprime e verifica |
| `othinstalld` | pequeno, sem privilégio; recebe pedidos de instalação e mostra o popup |
| `notifd` | notificações e agendamentos |
| `systemui` | barras, cortina, bloqueio e PIN, recentes |
| launcher | app comum com a ação `home` |
| `configuracoes`, `teclado` | apps do sistema |

**Janelas e `dds`** **[D]** salvo nota
- Modelo do Android (buffers em memória compartilhada, dois por janela, selos do `memfd`), com ideias do iOS: transações atômicas, animação no `dds`, um envio por volta do laço.
- Uma janela por app. Faixas 100 a 900 conforme o uid do cliente (100 fundo, 200 início, 300 apps, 400 teclado, 500 barras, 600 sobreposições, 700 bloqueio, 800 erros críticos, 900 cursor) **[P]**. Opções `modal`, `escurecer-fundo`, `sem-toque`, `sem-foco`, janela de partida e área útil **[P]**.
- Protocolo com mensagens inteiras (`SOCK_SEQPACKET`), BGRA pré-multiplicado, socket em `/dev/socket/dds`, `fbdev` atrás de uma camada. Se o `dds` morrer, o `init` o reinicia e o `appsd` fecha os apps e relança o launcher.
- Correções pendentes: limite de conexões por uid com vagas do sistema, e moldura de popup só do sistema.

**Ciclo de vida** **[D]**: tudo continua rodando fora da tela. O app recebe `frente`, `fundo` e `fechar` (com motivo) por um canal do `appsd`, com `SIGTERM` de reserva e **5 s** entre pedido e kill. Reservados: `foco`, `memoria-baixa`, `tela-mudou`, `tema-mudou`. **[P]**: fechar por memória (menos usado; nunca o da frente, os do sistema nem `background`), depois congelar; medição com `MemAvailable`, depois PSI.

**Comunicação entre apps** **[D]**: o app pede ao sistema uma ação com dados; quem atende vem das seções `[action.*]` do manifesto; o `appsd` resolve; com mais de um, lista com "sempre usar este"; só o app na frente pede. Fora do v1: broadcast, serviços entre apps, App Groups.

**Launcher** **[D]**: app comum em `/system/apps`; grade alfabética e dock de 4 favoritos no v1.

**Serviços básicos** **[D]**: ordem `systemui`, `configuracoes`, `notifd`, `teclado`, bloqueio/PIN. PIN com Argon2 do Monocypher, tentativas limitadas. O PIN só protege a interface (sem criptografia de `/data` por enquanto).

**Fora do v1** **[D]**: temas e fontes como pacote **[P]**, dependências entre pacotes, variantes, endpoints de rede, rotação de chave, revogação, sucessor, receita de build, permissão "essencial", `[component]` no manifesto, curinga `*/*`.

## 5. Manifesto, pacote `.app` e instalação

**Manifesto** (`docs/manifesto.md`, 0.2) **[D]**: texto UTF-8, só `\n`, sem comentários, sem espaços sobrando, uma linha em branco antes de cada `[seção]` e em nenhum outro lugar, máximo 16 KiB. Forma canônica única: o leitor recusa qualquer outra. Chaves em inglês, ordem fixa:
`format = 1`, `id`, `name`, `version`, `architecture = "aarch64"`, `type = "app"`, `api_min`, `api_target` (>= `api_min`, de 1 a 999999 **[P]**), `category`, `executable`, `icon` (opcional), `license`.
- `id`: 2+ partes `a-z0-9_` separadas por `.`, cada uma começando por letra, sem `-`, 3 a 64 bytes.
- `name`: 1 a 32 caracteres, sem controle, sem espaço nas pontas ou duplo, sem `"` nem `\`.
- `version`: `N.N.N`, sem zero à esquerda, cada número de 0 a 2026810 (32 bits), até 23 bytes.
- `category`: `games`, `tools`, `media`, `communication`, `productivity`, `other`.
- `executable` e `icon`: caminho com `a-z0-9.-_/`, sem `/` no começo ou fim, sem `//`, sem `.` ou `..` como parte, até 128 bytes.
- `license`: lista fechada de 20 valores SPDX (`0BSD`, `AGPL-3.0-only`/`-or-later`, `Apache-2.0`, `BSD-2-Clause`, `BSD-3-Clause`, `CC0-1.0`, `GPL-2.0-only`/`-or-later`, `GPL-3.0-only`/`-or-later`, `ISC`, `LGPL-2.1-only`/`-or-later`, `LGPL-3.0-only`/`-or-later`, `MIT`, `MPL-2.0`, `Unlicense`, `proprietary`); obrigatória; um identificador só. Os SPDX foram conferidos de memória **[?]**.
- Seções (ordem fixa, todas opcionais, nunca vazias, exceto `[action.home]`): `[name]` (`ll-RR = "texto"`, ordem alfabética, até 16 idiomas), `[permission]` (só o nome, ordem canônica: `network`, `files.images`, `files.videos`, `files.audio`, `files.documents`, `files.downloads`, `notifications`, `background`, `files.all`, `install`), `[action.home]` (sem conteúdo), `[action.open]` e `[action.send]` (`types = [...]` em MIME minúsculo, curinga só `grupo/*`, ordem alfabética, sem repetidos nem redundância, até 32 itens de 64 bytes).

**Pacote** (`docs/formato-app.md`, 0.3) **[D]**: `[Cabeçalho 64][Manifesto][Índice][Dados][Assinatura 96][Rodapé 64]`, *little-endian*, sem buracos.
- Magia `FSOAPPKG` no começo e no fim. Cabeçalho: versão 1, flags 0, tamanho total, offsets e tamanhos, reservado zerado.
- Índice: cabeçalho de 16 bytes (arquivos, chunks, bloco de nomes), tabela de arquivos (48 bytes cada), tabela de chunks (48 bytes cada, com SHA-256), bloco de nomes. Sem hash do arquivo inteiro.
- Canônico: entradas ordenadas por bytes, sem repetidos; cada chunk de um arquivo tem 65536 bytes, menos o último; cada chunk é **um quadro zstd** com o tamanho declarado; diretório vazio não pode ser prefixo de outra entrada **[P]**; até 4096 entradas, 65536 chunks, nomes de 256 KiB, pacote de 2 GiB, arquivo de 1 GiB.
- Assinatura: chave pública Ed25519 (32) + assinatura (64) sobre `"FSA" || SHA-256(cabeçalho || manifesto || índice)` (35 bytes); Ed25519 com SHA-512 (`monocypher-ed25519`). Os dados são cobertos pelos SHA-256 do índice. O formato **sempre** tem assinatura.
- Ordem de verificação **[D]**: rodapé, cabeçalho e limites → manifesto → índice e canonicidade → conferência cruzada (`executable` é arquivo 0755; `icon`, se existir, é arquivo e diferente do `executable`) → assinatura → só então os chunks (o zstd nunca roda sem assinatura válida). `VerifiedPackage` tem construtor privado.
- Teto de 16 MiB para o leitor sem privilégio via `setrlimit` (ainda a implementar no `installd`).

**Chave secreta** **[D]**: arquivo de 140 bytes: magia `FSOAKEY\0`, versão 1, memória (KiB), passadas, sal (16), nonce (24), MAC (16), chave cifrada (64). Argon2id (padrão 64 MiB, 3 passadas) + XChaCha20-Poly1305; o MAC cobre os 60 primeiros bytes. Senha de 8 a 1024 bytes, digitada sem eco ou por `--senha-fd`. Formato inválido tem código próprio e é recusado antes do Argon2; senha errada e arquivo corrompido ficam juntos. Modo 0600, nunca sobrescreve. O `keygen` grava também `<arquivo>.pub` (hex de 64 caracteres). Senha esquecida = chave perdida.

**`app pack <pasta> <chave> <saida.app> [--senha-fd N] [--nivel 1-19]`** **[D]**: a pasta tem um arquivo `manifest` na raiz (fora da tabela). Recusa tudo que não for arquivo regular 0644/0755 ou diretório vazio (symlink, hardlink, especiais, setuid, modos estranhos, nomes fora do conjunto), listando todos os problemas e não gravando nada. Nível zstd padrão 9. Saída existente: pergunta "Salvar como saida2.app?" (até 99; só `s` conta); sem terminal ou com `--senha-fd`, recusa e informa o nome livre. Grava num temporário `.saida.tmp-<pid>`, verifica (`verify_package` + leitura de todos os chunks), reserva o nome com `renameat2(RENAME_NOREPLACE)`. Ctrl+C apaga o temporário. O resultado é reprodutível.

**`app verify <arquivo.app> [--full] [--chave-publica <hex64>]`**: sem `--full` só confere a assinatura e avisa que os chunks não foram lidos; códigos de saída 0, 1 e 2. Falha mostra "Pacote inválido" com região, índice, código e detalhe (e a linha do manifesto); a tela final terá o botão "Mais informações" **[D]**.

**Instalação** (`install`, `list`, `remove`, com `--root <pasta>`; padrão `/`) **[D]**:
- Modelo transacional do iOS, sem `journal` no v1: limpeza de sobras → `verify_package` → decisão (chave, versão) → extração em `data/system/staging/<pid>-<n>/` → releitura (tipo, tamanho, modo, SHA-256 dos chunks) → reserva do uid → mover para `apps/<id>/<versão>/` → gravar o registro (**ponto em que o app passa a existir**) → trocar o link relativo `current` → apagar a versão antiga. A limpeza (no início de `install` e `list`) apaga o staging e tudo em `apps/<id>/` que o registro não aponta, e conserta o `current`. Uma instalação por vez, com `flock` em `data/system/lock`.
- Registro: `data/system/packages/<id>` (um arquivo por app: `format = 1`, `uid`, `version`, `key`, `state = "installed"|"removed"`), `data/system/next-uid` (só sobe). uids de 10000 a 19999, nunca reutilizados. Isso substitui o arquivo `keys` separado do desenho antigo.
- Chave fixada na primeira instalação; outra chave é sempre recusada. Mesma versão: recusa. Versão menor: só com `--downgrade`, e se existir `data/system/pin` o downgrade é **recusado** até haver verificador de PIN (vale também para o root).
- `remove <id>`: apaga app e dados, libera o id (chave esquecida, uid não reutilizado); pede confirmação com terminal, ou `--sim`. `--manter-dados`: marca `removed`, mantém `data/<id>`; reinstalar exige a mesma chave e devolve o mesmo uid.
- Ainda fora desta versão: popup do `othinstalld`, permissões concedidas, `chown` para o uid do app, encerrar o app aberto, `grants`, `orfaos`.
- Pastas: `/apps/<id>/<versão>/` e `current`, dados em `/data/<id>`; `/apps` com modo 711; partição `userdata` separada, precisa de `mke2fs -O quota` **[D]**. Grupos fixos: imagens 20001, vídeos 20002, áudio 20003, documentos 20004, downloads 20005, todos 20006.
- Permissões (concedidas na instalação, tela estilo Jelly Bean com interruptor por permissão) **[D]**: normais `network`, `files.images`, `.videos`, `.audio`, `.documents`, `.downloads`, `notifications`, `background` (obriga notificação fixa); especiais `files.all` e `install` (desligadas por padrão; espera, digitar o nome do app, PIN se houver, lembrete semanal). `network` só vale de verdade com o app sem a permissão num *namespace* de rede vazio **[P]**.
- Apps de sistema ficam em `/system/apps`, sem passar pelo instalador.

## 6. Convenções de código (`sdk/app/`)

- **C++17 enxuto**: sem exceções, sem RTTI, sem `iostream` **[D]**. Erros: o `Resultado<T>` decidido **não foi criado**; no lugar usei `bool` + struct de erro (`ParseError`, `PackageError`, `InstallResult`...) **[P]**.
- Identificadores em inglês; comentários e mensagens ao usuário em português **[D]**. Primeira linha dos arquivos: `// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD` **[D]**.
- Pastas: `lib/`, `tool/`, `tests/`, `third_party/`; saída em `build/` (Debian) e `build-termux/` (ambos no `.gitignore`).
- Makefile: `-Wall -Wextra -Werror` só no código próprio; terceiros sem `-Werror` e com `ZSTD_DISABLE_ASM`; zstd de descompressão no leitor e de compressão só no `pack` e nos testes. `CXX ?=`, `CC ?=`, `BUILD`, `CXXFLAGS_EXTRA` e `APP_LDFLAGS` podem ser sobrescritos; usa `.RECIPEPREFIX = >` (sem TAB). O `-static`/`-static-pie` previsto **não** é usado (o `app` nativo vem do `clang` do Termux).
- Regra que aprendi: **checar o retorno de todo `snprintf`** (o `-Werror=format-truncation` do gcc barra o contrário) e usar `(void)` nos retornos ignorados.
- Testes de resposta conhecida e de ponta a ponta via `make test` **[D]**. Convenção dos testes: sinais de funções do Monocypher confirmados na prática (`crypto_ed25519_check` e `crypto_aead_unlock` devolvem 0 em sucesso).
- Licença do projeto: ainda não escolhida. O Root citou GPL v2 com licença dupla para fabricantes **[?]**; o perfil dele registra FOSS-Studio sob GPL v2.

## 7. Roteiro

**Feito:** passo 1 (Makefile), 2 (terceiros), 3 (SHA-256), 4 (manifesto), 5 (pacote: estrutura, índice, verificação, chunks), 6 (`keygen`, `pack`, `verify`, com chave cifrada por senha), 7 (`install`, `list`, `remove`).

**Próximo, sem ordem decidida:**
1. Atualizar `docs/manifesto.md` e `docs/formato-app.md` com o que mudou, e documentar chave, registro e `remove`.
2. `installd` privilegiado com filho sem privilégio (`setrlimit` de 16 MiB), `othinstalld` (popup), `chown` e permissões concedidas.
3. `userdata.img` com quota.
4. Verificador de PIN (para o `--downgrade`).
5. `appsd`; mudanças do `dds` (protocolo de janelas); `inputd`; launcher e `systemui`; serviços restantes. O `dds_test` e o teste de fumaça seguem adiados.

**Cedric (Moto G5)** e o hardware próprio: outro kernel, só depois de haver launcher decente.

## 8. Em aberto

- Licença do projeto.
- Textos das permissões na tela; códigos de erro finais da ferramenta `app` (hoje: 0 ok, 1 falha, 2 uso errado).
- Ações padrão do sistema além de `home`, `open` e `send`, e o formato da mensagem de ação.
- Se `background` terá tipos declarados.
- Detalhes do protocolo de janelas e do evento de entrada.
- Folga de 1024 bytes no tamanho comprimido de um chunk (palpite meu **[?]**); conferir quando houver dados reais.
- Hardware (Moto G5 → Radxa CM3 → SoM próprio, tela Waveshare 5-DSI-TOUCH-B): registrado em outro lugar.
- Tudo sobre como Android e iOS fazem veio de memória do Claude **[?]**; URLs e versões de bibliotecas também.

## Como retomar

1. `cd ~/os-audit/os && git status --short && git log --oneline | head -5`.
2. Rodar a suíte no Debian (comando na seção 2) e conferir `rc=0`, sem `FALHOU`.
3. Rodar o binário nativo: `cd sdk/app`, compilar com `clang` e testar os quatro scripts em `tests/e2e_*.sh`.
4. No notebook, rodar `RUN_HARDLINK=1 make test` para cobrir o caso de hardlink.
5. Seguir o roteiro da seção 7, uma decisão por vez, perguntando antes de escrever código.
