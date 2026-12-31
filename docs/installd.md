# installd: instalação e remoção de apps

Estado: código e testes prontos; **entra na imagem** (`tools/build.sh` passo Installd,
`etc/services`, `tools/rootfs-noroot.sh`). O selftest do QEMU (`tools/dev.sh test`) instala,
abre, fecha e remove um app de verdade pelo installd. Marcas:
**[F]** feito e testado, **[D]** decisão, **[?]** ainda não verificado ou em aberto.

## O que é

O `installd` (uid 1003) é o único processo que escreve em `/data/apps` (`/apps` é um link para lá) e no registro
(`data/system/...`). Ele instala e remove apps a pedido de processos do sistema. Quem
descomprime o conteúdo do pacote não é ele, e sim um filho sem privilégio (uid 1004).
O cliente de linha de comando é o `instctl`. **[F]**

## Quem pode pedir

Só uid de serviço do sistema (`uid <= 9999`), lido do socket com `SO_PEERCRED` (o kernel diz, o cliente
não escolhe). Apps (10000 a 19999) recebem `Denied`. Se o uid do par não puder ser lido,
também `Denied`. **[D]** **[F]**

## Socket e protocolo

Socket `/dev/socket/installd`, `SOCK_SEQPACKET`, modo 0666 (a checagem é feita pelo uid, não pelo
modo do arquivo). Mensagens: cabeçalho de 8 bytes (tipo, tamanho), campos fixos, little endian
(`msg.h`). **[F]**

| Tipo | Direção | Conteúdo |
|---|---|---|
| 1 `INSTALL` | cliente → installd | `flags` (bit 0 = permitir versão menor) e **exatamente 1 descritor**: o `.app` aberto só para leitura (`SCM_RIGHTS`) |
| 2 `REMOVE` | cliente → installd | `flags` (bit 0 = manter dados) e `id` (até 128 bytes, validado por `reg_valid_id`); nenhum descritor |
| 101 `RESULT` | installd → cliente | `code`, `lib`, `uid`, `updated`, `text[160]` |

Códigos: `Ok`, `Denied` (não é uid de sistema), `Busy` (já há um pedido em andamento),
`BadRequest` (mensagem inválida, descritor que não é arquivo comum não vazio só de leitura,
id inválido), `Failed` (o instalador recusou; `lib` diz o motivo, `text` explica em português),
`Internal` (não consegui nem tentar: fork, pipe). A mensagem malformada nunca derruba o laço.

O descritor é a prova de acesso: o cliente abre o arquivo com as permissões dele e entrega.
O installd não recebe caminho, então não abre arquivo que o cliente não poderia abrir. **[D]**

## Processos

    cliente ──socket──▶ installd (laço, uid 1003)
                          │ fork por pedido
                          ▼
                       worker (uid 1003, mesmas permissões) ── resultado ──▶ pipe ──▶ laço ──▶ cliente
                          │ fork + socketpair
                          ▼
                       decodificador (uid 1004, sem permissões, seccomp)

- **Laço**: aceita um pedido por vez, confere o uid, decodifica a mensagem e cria o worker.
  Enquanto o worker trabalha, qualquer outro pedido recebe `Busy` na hora (o laço não
  trava esperando). O resultado volta do worker por um pipe; o laço **recolhe o worker antes
  de responder ao cliente**, então o próximo pedido do mesmo cliente nunca pega `Busy` por
  corrida. **[F]**
- **Worker**: roda `install_package` (ou `remove_app`) do sdk. Confere a assinatura e o índice
  do pacote e confere o SHA-256 de **cada chunk que o filho devolve**; cria
  `data/<id>` com modo 0700, `open(O_DIRECTORY|O_NOFOLLOW)` + `fchmod` + `fchown(uid, uid)`
  (link no lugar da pasta é recusado). **[F]**
- **Decodificador**: só descomprime. Recebe pedidos de 16 bytes (offset, tamanho comprimido,
  tamanho) por um `socketpair`, lê o frame do arquivo com `pread` e devolve os bytes. Não
  confiamos no que ele devolve (o worker confere o hash); se ele mentir, travar, morrer ou
  responder lixo, a instalação falha com erro claro e nada fica pela metade. **[F]**

### Prisão do decodificador (`harden.cpp`)

Antes de ler qualquer byte do pacote, o filho: fecha todos os descritores menos o canal e o
arquivo; troca para uid/gid 1004 sem grupos; zera as permissões; liga `no_new_privs`;
`RLIMIT_CORE=0`, `RLIMIT_FSIZE=0`, `RLIMIT_AS=64 MiB`; e instala um filtro **seccomp** que
só permite `read, write, pread64, close, exit, exit_group, rt_sigreturn, brk, mmap, munmap,
mremap, mprotect, madvise`. Qualquer outra chamada mata o processo (`SECCOMP_RET_KILL_PROCESS`).
Se o filho não conseguir se prender, ele sai com 111 e a instalação falha: **nunca** roda
sem a prisão. Testado em x86_64 (filtro também montado para aarch64). **[F]**
**[F]** A lista basta no binário aarch64 estático no QEMU (`dev.sh test`, 8 de 8, no celular do Root).
Se faltar uma chamada depois de uma mudança, o sintoma é "o decodificador foi morto" no texto do erro.

## Instalar e atualizar

Mesmas regras do sdk (`docs/formato-app.md`): transacional, staging, chave do autor fixada na
primeira instalação, mesma versão recusada (`AlreadyInstalled`), versão menor só com
`--downgrade` (`DowngradeNeedsFlag`), `--downgrade` recusado se existir PIN. Atualizar mantém
o uid do app e a pasta de dados. Pacote adulterado (byte trocado, lixo, vazio) falha sem deixar
app, pasta de dados nem staging. Na partida o installd limpa sobras de queda. **[F]**

## Remover

`REMOVE id`: apaga o app, o registro e `data/<id>`; com `--keep-data` mantém a pasta de dados.
Como `data/<id>` é do uid do app (0700), o installd precisa de `dac_override` para apagar. **[F]**

## Apps do sistema

Há dois registros (FSOS-008, `CTX/SPECS/userdata.md`):

| | programa | registro | uid | dados |
|---|---|---|---|---|
| do sistema | `/system/apps/<id>` | `/system/data/system` | 10000 a 10999 | `/data/<id>` |
| da pessoa | `/data/apps/<id>` | `/data/system` | 11000 a 19999 | `/data/<id>` |

Os do sistema (launcher, Ajustes) vêm prontos na imagem (`tools/rootfs-noroot.sh`, `install_system`) e
só mudam quando o sistema muda. O `installd` não escreve neles: instalar um id que já é app do sistema
é recusado (`InstallError::SystemApp`), e `remove` não os acha. `spawnd` e `appsd` leem os dois
registros; o launcher é o indicado em `/system/data/system/home`. `/apps` é um link, não um bind mount,
porque o instalador faz `rename` de `data/system/staging` para `apps`. **[F]** no computador; **[?]** no QEMU
e no aparelho.

Se o `/data` é o temporário de um disco de dados com erro (`/data/.disk-error`, `docs/init.md`), instalar é
recusado.

## instctl

    instctl [-s SOCKET] install ARQUIVO.app [--downgrade]
    instctl [-s SOCKET] remove ID [--keep-data]

Saídas: 0 feito; 1 recusado (texto no stderr); 2 uso errado; 3 sem resposta (installd fora do ar,
conexão caiu, resposta inválida ou mais de 10 min). Instalar pacote grande no QEMU demora, por
isso o tempo é longo. **[F]**

## Como o init sobe

    installd caps=setuid,setgid,chown,dac_override,fowner own=/data,/data/system/*,/data/apps/* -- /system/installd/installd / /dev/socket/installd 1004

`setuid`/`setgid` para o filho, `chown` para a pasta de dados, `dac_override` e `fowner` para
remover pastas de outro uid. `own=` faz o init entregar ao uid 1003 as pastas que o installd
escreve (a imagem é gerada com donos arbitrários). **[D]**

## Testes

`make -C system/installd test BUILD=b_t` (gcc; também clang e ASan/UBSan). Cobrem: mensagens
(decodificação estrita), decodificador (igual ao local em todos os chunks; filho que mente, some,
calado, responde pela metade), prisão (caps, limites, fds, seccomp mata `open`, `socket`, `fork`,
`execve`, `setuid`, `ptrace`...), worker (instalar, atualizar, downgrade, pacote adulterado,
fd inválido, remover, filho fora do ar), laço (uid negado, `Busy`, mensagens ruins, cliente
mudo, SIGTERM remove o socket) e `instctl`. Como root os testes também provam a troca para o
uid 1004 e o `chown`; como usuário comum eles rodam sem essas partes. Sob ASan e no Android (bionic) o filho dos
testes roda sem seccomp e sem limite de memória: o runtime do sanitizer e o alocador do bionic
usam chamadas fora da lista (que é para a glibc estática da imagem) e o processo já passa de
64 MiB. O filtro e o limite são provados em `test_harden` com chamadas diretas, sem libc.
**[F]** no Termux: sem seccomp o worker instala; com seccomp o bionic é morto (confirmado).

## Em aberto

1. **[F]** App do sistema não é removido nem substituído (seção "Apps do sistema").
2. **[?]** Worker e laço rodam com as permissões acima (`dac_override` é forte); reduzir
   exige separar a remoção num worker próprio.
3. **[?]** Um cliente que conecta e não manda nada segura o laço até 2 s (`SO_RCVTIMEO`).
4. **[?]** Landlock no decodificador (além do seccomp): não feito.
5. **[?]** O installd não avisa o `appsd`; o `appsd` lê o registro na hora, então o app novo
   aparece sem aviso, mas um app aberto que é removido não é encerrado.
6. SIGTERM com pedido em andamento: o laço para e o worker órfão termina sozinho; a próxima
   partida limpa o que sobrar.
