# `appsd`: desenho (rascunho 0.1, 01/12/2026)

Marcas: [D] decidido pelo Root · [P] proposta, sem confirmação · [?] não conferido ·
[F] conferido em página oficial ou testado.

O `appsd` ainda não existe. Este documento junta o que já foi decidido sobre ele
e deixa claro o que está aberto. Os números e as fontes de Android e iOS estão em
`docs/numeros.md`.

## Código

Fatia 1, feita em 02/12 [F]: biblioteca sem socket em `system/appsd/`.
`msg.h`/`msg.cpp` (formato das três mensagens, decodificador e codificador) e
`bg.h`/`bg.cpp` (regras de `BG_BEGIN` e `BG_END`, tipos declarados e ativos,
classes de app, `bg_handle` que diz se responde ou derruba a conexão). Testes em
`system/appsd/tests/` (`make test` em `system/appsd`): formato no fio, todas as
truncagens, fuzzer que confere que o aceito é canônico, e um modelo de referência
com operações aleatórias; também com UBSan e ASan.

Fatia 2, parte 1, feita em 02/12 [F]: mensagens `OPEN` e `OPEN_RESULT` em
`msg.*` e a regra de quem pode abrir em `open.h`/`open.cpp` (decisão pura:
`open_decide` e `open_handle`), com `tests/test_open.cpp`.

Fatia 4, parte 1, feita em 10/12 [F]: `core.h`/`core.cpp` (`AppsCore`), o miolo do
programa `appsd`, sem socket, sem relógio e sem alocação. Tudo que toca o mundo (registro,
mensagens, `spawnd`, aviso ao DDS, log) fica atrás de `CoreEnv`; os testes usam um
ambiente falso. Faz: `OPEN` (regras de `open.*`, `SPAWN` ao `spawnd`, troca de primeiro
plano com `BACKGROUND`/`FOREGROUND` e `SET_STATE`), `BG_BEGIN`/`BG_END` (regras de
`bg.*`), `SPAWN_RESULT`, `EXITED`, queda e volta do `spawnd`, cliente que some,
`WINDOW_NEW`/`WINDOW_GONE`. Decisões [P]: o app que fala com o `appsd` sem ter sido criado
por ele (por exemplo depois de o `appsd` reiniciar) é **adotado** como rodando, com os tipos
de segundo plano vindos do manifesto; app de uid de sistema que manda `BG_BEGIN` e qualquer
mensagem do tipo errado derrubam só a conexão; processo novo sempre recebe `SET_STATE`
(mesmo se o uid já era o do primeiro plano). Quem é o launcher: ver "O launcher" abaixo. Quando o `spawnd` cai, quem esperava
a criação recebe 4 e os apps que rodam continuam na tabela. 220 `ok` na suíte do
`appsd` (inclui um teste que embaralha operações e confere que cada `OPEN` recebe
exatamente uma resposta), gcc, clang, UBSan e ASan; 19 mutações no miolo, 17 mortas, as
duas que sobram são equivalentes.

Fatia 4, parte 2, feita em 11/12 [F]: o programa `appsd <root> <socket> <spawnd_socket>`.
`appreg.*` (uid → instalado? e tipos de segundo plano do manifesto, com o mesmo leitor do
`spawnd`), `spawnclient.*` (conexão SEQPACKET não bloqueante com o `spawnd`; sem fila de
saída: se o envio falha ou chega lixo, a conexão fecha), `appserver.*` (socket dos apps em
modo 0666, uid de quem fala pelo `SO_PEERCRED`, até 48 clientes, cada conexão com um
`ConnId` que nunca se repete, para uma resposta nunca ir para outro cliente que herdou a
vaga; mensagem inválida ou com descritor anexado derruba só aquela conexão) e `daemon.*`
(laço com epoll; sem `spawnd` ele sobe do mesmo jeito, `OPEN` de app parado responde 4 e
ele reconecta a cada 1 s; `SIGTERM` sai limpo e apaga o socket). O aviso ao DDS era só
log (`appsd: dds FOREGROUND janela N`); agora vai ao `dds-ctl` (seção "Canal com o DDS"). Testes: 352 `ok` (gcc, clang, UBSan e
ASan, sem root, repetidos 20 vezes e sob carga), incluindo um teste de ponta a ponta com
`spawnd` de mentira e o binário inteiro. 30 mutações, 25 mortas; as 5 que sobram são
equivalentes (EOF detectado por dois caminhos, truncamento já coberto pelo tamanho,
`check_spawnd` imediato ou no fim do laço).

Fatia 4, parte 3, feita em 11/12 [F]: `appctl` (`appctl.*`, `appctl_main.cpp`), a ferramenta de
linha de comando: `appctl [-s socket] open <uid>` manda `OPEN` ao `appsd` e espera o
`OPEN_RESULT` (até 10 s). Saída 0 = aberto; 1 = o `appsd` recusou (a mensagem diz o motivo:
negado, uid fora da faixa, não instalado, processo não criado); 2 = uso errado; 3 = não
conectou, conexão caiu, resposta inválida ou demorou; a mensagem diz qual (20/12: ela passou a dizer a causa exata:
conexão fechada sem resposta, erro de leitura, resposta que não decodifica com tamanho/tipo/erro, ou resposta de outro pedido). Não tem regra própria: o uid vai como
está e quem decide é o `appsd` (hoje só uid de sistema abre apps [?]). Entrou no
`tools/build.sh` (passo Appsd, `BUILD_APPSD`), em `tools/rootfs-noroot.sh`
(`/system/appsd/appsd` e `/bin/appctl`) e no `etc/services` (argumentos do `appsd`).
O rootfs também deixa `data`, `data/system` e `packages`/`manifests` legíveis para todos
**se existirem** (o `appsd` 1002 e o `spawnd` 1010 leem o registro; é só a lista de apps; o
`pin` não é mexido). 376 `ok` na suíte (gcc, clang, UBSan e ASan, sem root); 15 mutações no
`appctl`, 14 mortas e 1 equivalente. Falta: a prova no QEMU com um app instalado de verdade
(precisa de um programa que grave o registro e o manifesto no rootfs), o cliente do
`dds-ctl` e o Landlock.

Ociosidade, feita em 12/12 [F]: sem acordar à toa. O `spawnd` bloqueia `SIGCHLD`, `SIGTERM` e
`SIGINT` e espera com `epoll_pwait`, que libera os sinais só durante a espera (sem corrida
entre olhar a bandeira de parada e dormir); fim de app vira `SIGCHLD`, e `poll_ms` passa a
-1 (sem timer). O `appsd` faz o mesmo com `SIGTERM`/`SIGINT` e só tem timer enquanto o
`spawnd` não está conectado (reconexão a cada 1 s). Testes: o laço ocioso fica em 3 trocas de
contexto ou menos em 1,5 s (antes: 10 por segundo), 150 fins de app seguidos sem perder aviso.
Defeito achado no caminho: o `spawnd` ignora `SIGPIPE`, e a disposição "ignorar" e a máscara
de sinais **sobrevivem ao exec**, então todo app nascia com `SIGPIPE` ignorado e, agora,
teria os sinais bloqueados. O filho passa a zerar a máscara e a restaurar todo sinal
ignorado antes do exec (`reset_signals` em `spawnapp.cpp`), com teste. Mutantes: 12, 10
mortos; sobram dois equivalentes (restaurar a máscara ao sair do `appsd`; e `SIGCHLD` sem
bloqueio no `spawnd`, uma corrida de microssegundos que o teste de 150 fins não acerta).

Correção da ociosidade, 12/12 [F] (achada no QEMU): depois de `kill` no app, o cgroup `app-10000`
ficava e `appctl open` respondia "aberto" sem processo novo. O `spawnd` (pid 51) estava em
`epoll_wait` com `ShdPnd: 0x10000` (`SIGCHLD` pendente) e `SigBlk: 0x10000`. Causa: o `init`
bloqueia `SIGCHLD` (`system/init/main.cpp`) e os serviços herdam a máscara; o `spawnd` e o
`appsd` usavam a máscara herdada como máscara de espera, então `SIGCHLD` nunca era liberado.
Os testes não pegaram porque os processos de teste nasciam com máscara vazia. Correção: a
máscara de espera libera de forma explícita `SIGCHLD`, `SIGTERM` e `SIGINT` (`spawnd`) e
`SIGTERM`/`SIGINT` (`appsd`), e o filho do `init` zera a máscara e restaura os sinais
ignorados antes do exec (`reset_signals` em `system/init/start.cpp`). Os testes agora nascem
com os sinais bloqueados, como sob o `init`. Mutantes: 8 de 8 mortos (um deles, `SIGINT` do
`appsd`, exigiu um teste novo de parada por `SIGINT`).

Landlock, feito em 12/12 [F no código e nos testes; a prova no QEMU vem depois]: o filho do
`spawnd` ganhou o passo `Landlock` (número 11 no aviso ao pai; roda por último, logo antes do
`exec`, depois de `no_new_privs`, do `/dev/null` e do `chdir`). Lista fixa no código
(`RealChildOps::landlock`, `child_real.cpp`):

| Caminho | Direitos |
|---|---|
| `apps/<id>` | ler e executar |
| `data/<id>` | tudo (é a pasta do app) |
| `/lib`, `/lib64` | ler e executar (ignora se não existe) |
| `/dev/null` | ler e escrever (ignora se não existe) |

Todo o resto dos arquivos fica negado (`/etc`, `/proc`, `/sys`, outros apps, `data/system`).
O kernel do QEMU (6.6.21) diz `landlock: Up and running` e lista `landlock` nos LSMs [F, QEMU,
12/12]. O conjunto de direitos é cortado pela versão do Landlock do kernel (2: `REFER`, 3:
`TRUNCATE`, 5: `IOCTL_DEV`), porque pedir um direito que o kernel não conhece dá `EINVAL`.
Sem Landlock (`ENOSYS`, `EOPNOTSUPP`) o passo falha e o app **não nasce** sem a restrição
(`ENOSYS` provado com um filtro `seccomp` que esconde a chamada). Descritores já abertos
continuam valendo (o `/dev/null` do stdio, o cano de aviso).
Achado nos testes [F, kernel 6.18 aqui]: com direitos de arquivo, conectar num socket Unix
por caminho **não** é barrado; o Landlock só trata isso a partir da versão 6 e com outro
campo (escopo). Hoje a proteção dos sockets é o `SO_PEERCRED` de quem escuta. No kernel do
QEMU, versão 3, o mesmo vale [?], a conferir. Por isso o `/dev/socket/dds` e o
`/dev/socket/appsd` não entram na lista acima.
Consequência para o app: ele não lê o `/proc`. O app de teste passou a repetir uid, grupos,
capabilities e `no_new_privs` pelas chamadas do sistema e a gravar no `proof.txt` as linhas
`landlock-*` (ler `/etc/services` e `/proc`, escrever nos próprios dados e fora, listar
`data/system`). Esperado no QEMU: `le-etc-services`, `le-proc`, `escreve-fora` e
`lista-dados-do-sistema` dão `EACCES`; `le-dev-null` e `escreve-nos-proprios-dados` dão `ok`.
Os testes do `spawnd` que rodam o Landlock de verdade são os `landlock-*` e `cadeia-*` de
`test_child_real.cpp` (num filho, cada caso). Mutantes: 9, todos mortos depois de dois
testes novos (arquivo no lugar de pasta; kernel sem a chamada). O app de mentira dos testes
é dinâmico, então os testes de cadeia liberam `/usr`, `/etc` e `/proc` para leitura
(`add_read_dir`, só de teste). O `seccomp` veio em seguida (abaixo).

Seccomp, feito em 13/12 [F no código e nos testes; a prova no QEMU vem depois]: passo novo
`Seccomp` (número 12 no aviso ao pai), o ÚLTIMO de todos: depois do Landlock, logo antes do
`exec`. Política [D]: lista de chamadas do sistema PERMITIDAS (`seccomp_allow.inc`, 255
nomes, só os que a arquitetura tem); qualquer outra mata o processo inteiro com `SIGSYS`
(`SECCOMP_RET_KILL_PROCESS`). O filtro continua valendo depois do `exec` e nos filhos e
threads do app, então `execve` está na lista. Fica de fora (entre outras): `ptrace`,
`mount`/`umount2`/`pivot_root`/`chroot`, `bpf`, `unshare`/`setns`, `perf_event_open`,
`io_uring_*`, `userfaultfd`, `keyctl`, `process_vm_*`, `seccomp`, `kexec_*`, `reboot`,
`*_module`, `setuid` e parentes, `capset`, relógio e hostname, `mknod`, SysV IPC, `fanotify`.
Regras com argumento:
- `clone`: mata se pedir espaço de nomes novo (mount, cgroup, uts, ipc, user, pid, net).
  Thread e `fork` passam. `clone3` responde `ENOSYS` (o filtro não enxerga os argumentos,
  que vão por ponteiro) e a libc cai para `clone`.
- `socket` e `socketpair`: só `AF_UNIX`, `AF_INET` e `AF_INET6`. `AF_NETLINK`, `AF_PACKET`,
  `AF_VSOCK` e o resto matam. Pode quebrar app que use `getifaddrs` por netlink [?].
- `ioctl`: mata `TIOCSTI` e `TIOCLINUX`; o resto passa.
- Arquitetura diferente da nativa (32 bits) e, no x86_64, a ABI x32 matam.
O programa é montado por `seccomp_build` (`seccomp_filter.cpp`) sem tocar no processo; os
testes de `test_seccomp.cpp` o executam num interpretador de BPF contra todos os números de
chamada (nada fora da lista passa) e os testes `seccomp-*` de `test_child_real.cpp` instalam
o filtro num filho de verdade e conferem `SIGSYS`, thread, `fork`, `socket`, `mmap`,
`futex` e `exec`. Mutantes: 17, 16 mortos e 1 equivalente (`n == 0` só ocorre sem suporte).
Limites conhecidos [?]: testado em x86_64 e glibc; a lista para aarch64 e para musl/bionic
só se prova no QEMU (a ação é matar, então uma chamada que faltar derruba o app na hora, e o
nome dela aparece no `dmesg` como `audit: ... syscall=N`). Um app com LeakSanitizer ou
depurador dentro do sandbox morre por `ptrace`. O app de teste mostra `seccomp-sys: 2` e
`seccomp-ptrace: SIGSYS` no `proof.txt`. O `appsd` ainda não distingue "morreu por SIGSYS"
no log; o `EXITED` só leva o fim do processo.

Motivo da morte no log, 13/12 [F nos testes; a prova no QEMU vem depois]: o `EXITED` do
`spawnd` já levava como o app terminou (`how`: código de saída ou sinal, e o `value`); o
`appsd` só o descartava. Agora, para um app que ele conhece, o `appsd` escreve
`appsd: app <uid> terminou: <texto>` (`describe_exit`, `core.cpp`): `saiu com codigo N`,
ou `morto por SIGSYS (chamada do sistema fora do filtro de seccomp)`, `SIGKILL` (kill ou
falta de memória no cgroup), `SIGSEGV`, `SIGABRT`, `SIGBUS`, `SIGFPE`, `SIGILL`, `SIGTERM`, ou
`morto pelo sinal N`. Sem mudança de protocolo. O número da chamada que faltou na lista do
seccomp continua só no `dmesg` (`audit: ... syscall=N`): o kernel não o entrega ao `wait`.

Adoção dos apps vivos, 13/12 [F nos testes; a prova no QEMU vem depois] [D: o dono escolheu
adotar, com estado completo e conferência cruzada]: o `appsd` não guarda nada em disco; quem
sabe o que roda é o `spawnd`, que é o pai dos apps. Mensagem nova do `spawnd` para o `appsd`:
`LIVE` (103: uid e estado, 16 bytes). Logo depois de aceitar a conexão do `appsd`, o `spawnd`
manda um `LIVE` por app que roda, em ordem de uid, com o último estado que o `appsd` pediu
(`SET_STATE`; processo novo nasce em primeiro plano). O `RunTable` do `spawnd` ganhou o estado
por app e a lista dos que rodam. Se a conexão não aguentar a lista (fila cheia), ela cai e o
`appsd` reconecta e recebe tudo de novo. No `appsd` (`AppsCore::live`):
- uid fora de 10000 a 19999: ignorado, com log;
- app que o `appsd` já conhece (um `OPEN` em andamento, ou só o `spawnd` que voltou): fica
  como está;
- instalado no registro: entra como rodando, com os tipos de segundo plano do manifesto, e o
  log diz `appsd: app N adotado (primeiro plano|segundo plano)`; em primeiro plano ele toma
  a frente do plano (se vierem dois, fica o último e o outro recebe `SET_STATE` de segundo
  plano); em segundo plano não toma a frente;
- não instalado: `appsd: app N vivo mas nao instalado: morto` e um `KILL` ao `spawnd`;
- tabela de apps cheia: log, sem adotar e sem matar.
Depois disso um `OPEN` do app adotado responde `OK` na hora, sem pedir processo novo.
Limites [?]: o registro ilegível (erro de leitura) é visto como "não instalado" e mataria o
app vivo; a conexão do app com o `appsd` (trabalho em segundo plano ativo) cai junto com o
`appsd`, e o app precisa se reconectar e mandar `BG_BEGIN` de novo (o `appsd` novo o adota na
primeira mensagem); as janelas do DDS (`WINDOW_NEW`) não são reenviadas, então o plano de
primeiro plano recomeça sem janelas. Quando o canal com o DDS está de pé, as janelas voltam sozinhas: o DDS manda um
`WINDOW_NEW` por janela ao conectar.

## Canal com o DDS (dds-ctl) [F: testes; QEMU ainda não]

`appsd <root> <socket> <spawnd_socket> [<dds_ctl_socket>]`. O quarto argumento é opcional; sem
ele o `appsd` se comporta como antes (comandos de primeiro plano só no log). Com ele:

- `ddsclient.*`: conexão `SOCK_SEQPACKET` não bloqueante, no mesmo molde do `spawnclient`. O
  formato é o do DDS (`../dds/msg.cpp`, `Chan::Ctl`), compilado nos dois lados. Sem fila de
  saída: envio que falha, EOF, lixo, mensagem de direção errada ou descritor anexado fecham a
  conexão e o laço reconecta a cada `reconnect_ms` (1 s). (Corrigido no patch 0115: depois da primeira tentativa perdida o laço dormia sem timer e só reconectava quando chegava outro evento, o que no QEMU atrasou o launcher em ~30 s quando o `spawnd` subiu depois do `appsd`.)
- Envio: um comando vai solto; dois ou mais vão entre `CTL_BEGIN` e `CTL_END` (a troca de apps
  cai num quadro só; o plano tem no máximo 16 comandos, como o DDS).
- Recepção: `WINDOW_NEW`/`WINDOW_GONE` alimentam o plano; `UNRESPONSIVE` vai para o log
  (`appsd: dds janela N nao responde`); `SNAPSHOT_READY` é ignorado por enquanto.
- Canal caiu: o plano esquece as janelas (`AppsCore::dds_lost`) e mantém o app em primeiro
  plano. Ao reconectar o DDS reenvia o que existe, e a janela do app em primeiro plano ganha
  `FOREGROUND` de novo (idempotente no DDS). Logs: `appsd: dds-ctl conectado` e
  `appsd: dds-ctl desconectado`.
- Limite [?]: um `BACKGROUND` perdido enquanto o canal estava fora não é reenviado; só o
  `FOREGROUND` do app da vez é refeito. Sem DDS o `appsd` acorda a cada `reconnect_ms` para
  tentar de novo (como com o `spawnd` ausente).
- `etc/services` passa o `dds-ctl` como quinto argumento; o DDS (`/system/dds/dds`) o cria.

App de teste, feito em 12/12 [F] (`system/appsd/testapp/`): `testapp-install <raiz> <id> <uid>
<executável> [permissão ...]` instala um app como o instalador deixaria (registro e manifesto
gravados pelas funções do próprio instalador, `apps/<id>/current/bin/app` com modo 0755 e
`data/<id>` com modo 0777), e o `testapp` escreve em `$HOME/proof.txt` o que o `spawnd` lhe
deu (uid, gid, grupos, capabilities, `NoNewPrivs`, máscara e sinais ignorados, cgroup,
descritores abertos) e dorme. O teste confere que o `spawnd` (`launch_for_uid`) acha o
executável e o `HOME` e que o `appsd` enxerga o app. `WITH_TESTAPP=1 tools/rootfs-noroot.sh`
põe `br.foss.testapp` (uid 10000, `background.audio`) no rootfs; sem a variável nada muda.
Limite [?]: sem root a pasta de dados não vira do uid do app, então fica 0777 só no teste.
411 `ok` (gcc, clang, UBSan e ASan, sem root); 19 mutações, todas mortas (as que sobravam
eram buracos nos testes, agora cobertos).
Prova no QEMU (a rodar): `appctl open 10000`, depois `cat /data/br.foss.testapp/proof.txt`,
`cat /sys/fs/cgroup/fso/app-10000/cgroup.procs` e `memory.max`.

Fatia 1 do `spawnd`, feita em 03/12 [F]: biblioteca sem socket em
`system/spawnd/`. `msg.*` (as cinco mensagens, decodificador e codificador),
`appspawn.*` (`spawn_decide`, `spawn_handle`, `kill_handle`, `state_handle`,
`exited_msg` e a tabela do que está rodando) e `applimits.*` (`mem_limits` e
`app_limits`, os limites de memória, CPU, processos e arquivos) e `launch.*`
(`launch_plan`, o plano de lançamento sem tocar no sistema: caminho do
executável `<root>/apps/<id>/current/<executable>`, pasta do app, `HOME`
`<root>/data/<id>`, cgroup `<base>/app-<uid>`, uid e gid iguais e os limites;
revalida `id` e `executable` com regras estritas e devolve tudo zerado se
algo for recusado; sem grupos suplementares, diretório de trabalho = `HOME`,
`argv` só com o caminho [P]), com testes de formato, de regra, de recusa de
caminhos perigosos e de modelo, também com UBSan e ASan e com gcc e clang
(246 `ok`). Duas checagens (barra no fim do `root` e barra no começo/fim do
`executable`) são redundantes com a recusa de componentes vazios e ficam como
defesa dupla.

Fatia 3 do `spawnd`, feita em 04/12 [F]: `server.h`/`server.cpp` (`SpawnServer`), o
socket `SOCK_SEQPACKET` entre o `appsd` e o `spawnd`. Só entra o uid do `appsd`
(`SO_PEERCRED`, padrão 1002, precisa ser de sistema), uma conexão por vez, socket
modo 0666 (a identidade vem do `SO_PEERCRED`). Cada mensagem passa por `sp_decode`
e pelas regras de `appspawn.*`; mensagem inválida, com descritor anexado, de tipo
errado ou de tamanho errado derruba a conexão, e os descritores anexados são
fechados. Tudo que toca o sistema fica atrás de `SpawnBackend` (`installed`,
`spawn`, `kill_app`, `set_state`); os testes usam um backend falso. `spawn` só
vale `kSpOk` se o backend devolveu `kSpOk`; qualquer outro valor vira 3. O `KILL`
não libera o uid; só `notify_exited` (manda o `EXITED`) libera. Sem fila de saída:
`appsd` que não lê perde a conexão e reconecta. 80 `ok` em `tests/test_server.cpp`
(11 com socket de verdade, que só rodam com uid de sistema e são pulados no
Termux, onde o uid é de app; no Termux a suíte toda dá 315 `ok`), com testes de
modelo e fuzzer, gcc, clang, UBSan e ASan; 25 mutações, as que não foram pegas
são redundantes com o `sp_decode` (`n == 0`, truncamento e tamanho) ou
inalcançáveis (`default` do `handle`, `send` parcial em `SEQPACKET`); o ramo de
erro do `recvmsg` que não é `EAGAIN` não tem teste (precisa de falha injetada).
Falta: `main`, a versão real do `SpawnBackend` (`fork`, troca de uid, cgroup,
Landlock e `exec`) e o que o `spawnd` faz quando o `appsd` reconecta (os `EXITED`
de apps que morreram sem `appsd` conectado se perdem) [?].

Fatia 4 do `spawnd`, feita em 05/12 [F]: `lookup.h`/`lookup.cpp`. `lookup_app(root, uid)`
acha o `<id>` olhando os registros de `data/system/packages` (estado `installed`, uid
igual), lê a cópia do manifesto em `data/system/manifests/<id>` e devolve `id` e
`executable`; `launch_for_uid` junta isso ao `launch_plan` e devolve o plano pronto
(`Ok`, `BadUid`, `NotInstalled` = código 2, `Corrupt`/`IoError`/`PlanRefused` = código 3).
Regras: registro `removed` não conta; dois `installed` com o mesmo uid, registro
`installed` sem manifesto, manifesto que não passa no `parse_manifest` ou com `id`
diferente do registro, e mais de 40000 entradas na pasta são `Corrupt`; nomes que
não são id (`.tmp-*`, lixo) são ignorados; registro corrompido de outro app é
ignorado se o app procurado for achado, e se nada casar o resultado é `Corrupt`, não
`NotFound`; erro de leitura da pasta é `IoError`. Só lê, não muda nada no disco. O
leitor é o do instalador: o `spawnd` compila `sdk/app/lib/registry.cpp`,
`manifest.cpp` e `manifest_text.cpp` (sem a criptografia), então quem escreve e quem
lê não divergem; esses três arquivos compilam sem `-I.` por causa do item abaixo.
Cada `SPAWN` lê todos os registros: simples e sempre atual; se virar custo com
milhares de apps, um índice por uid entra depois [?]. 54 `ok` em
`tests/test_lookup.cpp` (monta a raiz com as funções de gravação do instalador,
teste cruzado; modelo de 1200 consultas; 300 apps; sem vazamento de descritor),
gcc, clang, UBSan e ASan; a suíte do `spawnd` dá 380 `ok` (369 no Termux, onde o
socket real é pulado). 37 mutações: as que sobraram não mudam o comportamento
(uid fora da faixa em `lookup_app`, tamanho já limitado pelo parser, `launch_plan` já
zera) ou dependem de corrida ou de erro de disco, que não dá para provocar como root
(`NotFound` entre a listagem e a leitura, `IoError` do registro e do manifesto).
**Resolvido em 06/12 [F]:** `limits.*` e `spawn.*` viraram `applimits.*` e `appspawn.*`
(e `test_limits` e `test_spawn` viraram `test_applimits` e `test_appspawn`): os nomes
antigos eram os de `<limits.h>` e `<spawn.h>` do sistema, e o `-I.` fazia os
cabeçalhos do libc++ pegarem o nosso (causa do `CHAR_BIT` faltando no Termux); o
contorno no `test_launch.cpp` saiu e os arquivos do `sdk/app` voltaram a compilar com
as mesmas flags. Conferido: nenhum cabeçalho de `system/spawnd` nem de `sdk/app/lib`
tem o nome de um cabeçalho do sistema nem repete nome do outro lado.

Fatia 5 do `spawnd`, parte 1, feita em 06/12 [F]: `child.h`/`child.cpp`, o passo a passo
do filho entre o `fork` e o `exec`, atrás de `ChildOps` (cada operação devolve 0 ou
errno). Ordem: entrar no cgroup (ainda como uid 1010), `setgroups(0)`, gid, uid,
`no_new_privs`, fechar de 3 em diante menos o cano de aviso, 0/1/2 para `/dev/null`,
`chdir` para o HOME, `execve` com argv só o caminho e ambiente só `HOME=...`. Para no
primeiro erro e escreve 8 bytes no cano (passo e errno, u32 little-endian); no `exec`
o cano (CLOEXEC) fecha e o pai lê o fim: fim = exec feito (SPAWN_RESULT 0), aviso =
falha (código 3), aviso torto ou curto = falha. Se nem o aviso couber no cano, o pai vê
o fim como exec e o EXITED chega logo depois [?]. As operações reais (setuid, cgroup,
close_range) são a parte 2; o que elas fazem de verdade só se prova no QEMU [?].
`tests/test_child.cpp`: 67 `ok`, gcc, clang, UBSan e ASan (gcc); 5 mutações mortas.

Fatia 5, parte 2, feita em 06/12 [F]: `child_real.h`/`child_real.cpp`, `RealChildOps`: as
chamadas de verdade, cada uma conferida depois de feita. `setresgid`/`setresuid` com
real, efetivo e salvo iguais e conferência com `getresgid`/`getresuid` [D, 06/12];
`setgroups(0)` e conferência de que não sobrou grupo; `no_new_privs` e conferência com
`PR_GET_NO_NEW_PRIVS`; `close_range` antes e depois do descritor do cano, com
caminho lento (um a um, recusa se o limite de descritores passa de 1 Mi) se o kernel ou o
filtro de syscalls responder ENOSYS ou EPERM; 0/1/2 para `/dev/null` (aberto
`O_RDWR`); `chdir`; `execve`. `tests/test_child_real.cpp` roda cada operação num filho de
verdade; como root (meu ambiente) também a cadeia inteira: `child_run` com as
operações reais, uid 10042, cgroup num arquivo comum, e o app de mentira (o próprio
teste reexecutado) confere uid/gid nos três ids, sem grupos, `no_new_privs`, ambiente só
`HOME=`, cwd, descritores de 3 em diante fechados, 0/1/2 em `/dev/null` e argv só o
caminho; o pai vê o fim do cano, o pid cai no `cgroup.procs`, e um exec que falha chega
como passo 9 com ENOENT (depois da parte 5 é o passo 10). Fora de root (Termux) a troca de uid e a cadeia são puladas e o
teste confere que o sistema recusa: EPERM, ou o filho morto por SIGSYS, que é o que o
Termux faz com `setgroups` e `setresgid` (observado em 07/12 [F]: códigos -131, -131 e 1;
que o filtro seja o seccomp de apps do Android é [?]; o `setresuid` devolve EPERM). 38 `ok`
como root, 31 sem root. 15 mutações: as que
sobram são as conferências depois do `setresuid`/`prctl`, que o kernel não deixa falhar
(só no QEMU [?]), e o `O_CLOEXEC` do arquivo do cgroup, fechado na hora. O cgroup de
verdade (arquivo `cgroup.procs`, delegação) e o Landlock ainda não foram provados [?].

Fatia 5, parte 3, feita em 07/12 [F]: `cgroup.h`/`cgroup.cpp`, a pasta do app dentro da
base que o `init` entrega ao `spawnd`: `cg_mkdir` (modo 0755; EEXIST sem mexer na
pasta), `cg_write_limits` (`memory.max`, `memory.high`, `cpu.weight`, `pids.max`, nessa
ordem, para no primeiro erro), `cg_create` (as duas coisas; se a escrita falhar, a pasta
que ele criou é removida, para nunca existir app sem limite; pasta que já existia não é
apagada), `cg_set_state` (só `memory.high` e `cpu.weight`; `memory.max` não muda; estado
ou MemTotal ruim: EINVAL e nada escrito), `cg_kill` (escreve 1 em `cgroup.kill`) e
`cg_remove` (`rmdir`; EBUSY com processo dentro). Só escreve em arquivo que o kernel já
criou, sem `O_CREAT`: controlador desligado = ENOENT. Caminho fora das regras de
`launch_valid_base`, ou `/`, é EINVAL em tudo. `tests/test_cgroup.cpp`: 56 `ok` como root
(47 sem root). Os arquivos de limite são arquivos comuns numa pasta de teste; como root
roda também num cgroup v2 de verdade (aqui, `/sys/fs/cgroup/unified`): `mkdir` cria
`cgroup.procs` e `cgroup.kill`, `rmdir` com processo dentro dá EBUSY, e `cg_kill` mata
com SIGKILL um filho que entrou no cgroup. Nesse cgroup os controladores de memória e de
processos não estão ligados, então `cg_create` volta ENOENT e desfaz a pasta (o caminho
de erro foi provado de verdade; o de sucesso com limites só em arquivos comuns). 15
mutações mortas. Em aberto [?]: quem chama `cg_remove` depois do `EXITED` (decidido na parte 6: o `spawnd`, antes do EXITED); o
efeito de cada valor no kernel do OS, só no QEMU.

Fatia 5, parte 4, feita em 08/12 [F]: `spawnapp.h`/`spawnapp.cpp`, `spawn_app`, que junta
o cgroup, o cano de aviso, o `fork` e o passo a passo do filho. Responde 0 só depois do
`exec`; em qualquer falha mata o que criou, recolhe o filho, remove o cgroup e fecha os
descritores. Pasta `app-<uid>` que sobrou [D]: escreve `cgroup.kill`, espera esvaziar por
até 2 s, remove e cria de novo, uma vez; se não der, responde 3. O filho tem 5 s para
chegar ao `exec` [P]. Como o `spawnd` não tem `CAP_KILL`, a morte do filho que já trocou
de uid depende do `cgroup.kill`; se ele falhar, o `spawn_app` desiste de esperar depois de
1 s [P] em vez de travar, e quem recolher os filhos no `main` pega o processo depois.
`tests/test_spawnapp.cpp`: 39 `ok` como root (31 sem root). 18 mutações, 17 mortas (a que
sobra, o filho fechar o lado de leitura, o `O_CLOEXEC` já cobre).

Fatia 5, parte 5, feita em 09/12 [F]: o passo `DropCaps` do filho (`child.*`,
`child_real.*`), que faltava. Roda logo depois do `setresuid`, porque até ali o filho
ainda precisa de `CAP_SETUID` e `CAP_SETGID`, e antes de `no_new_privs`. Zera permitted,
effective, inheritable e ambient (a ambient atravessa o `exec`, capabilities(7) [F]) e
confere lendo de volta com `capget` e `PR_CAP_AMBIENT_IS_SET`; sobrou algo, EPERM e o
`SPAWN_RESULT` é 3. Os passos foram renumerados: `DropCaps` é o 5 e `Exec` passou a 10;
`kChildStepLast` = 10. Limite do desenho: esvaziar o bounding set (`PR_CAPBSET_DROP`) pede
`CAP_SETPCAP`, que o `spawnd` não tem; então o passo só o esvazia se o processo ainda a tem,
e no `spawnd` real o bounding fica como está. Com permitted, inheritable e ambient zerados,
a porta que sobra é o arquivo do app ter capabilities de arquivo, e `no_new_privs` (passo
seguinte) impede o `exec` de ganhá-las [?, do código do kernel, não provado aqui]. Android
[F, código do Zygote]: o app comum nasce com capabilities zero, ajustadas depois do
`setresuid`. iOS [F, Apple Platform Security]: apps de terceiros rodam como o usuário sem
privilégio `mobile` e nenhuma API deixa o app subir o próprio privilégio; como o sistema
zera as permissões por dentro não foi conferido [?]. Testes: 593 `ok` como root (553 sem
root; lá a troca de capabilities pode ser morta por SIGSYS, como `setgroups` [?]). Como
root: ambient herdada e zerada, bounding esvaziado com `CAP_SETPCAP` e mantido sem ela,
ordem depois do uid e antes do `no_new_privs`, e o app de mentira confere `CapInh`, `CapPrm`,
`CapEff` e `CapAmb` zerados. 11 mutações: as que sobram são as conferências de leitura de
volta, que o kernel não deixa falhar (mesma situação da parte 2). Falta provar no QEMU [?]
que o app nasce com `CapEff=0` com o `init` real entregando as permissões.

Fatia 5, parte 6, feita em 09/12 [F]: `backend.h`/`backend.cpp`, `AppBackend`, o
`SpawnBackend` de verdade, que liga o servidor a `lookup`, `spawn_app` e cgroup. `installed`
usa `lookup_app`; `spawn` monta o plano (`launch_for_uid`) e chama `spawn_app`, guardando o pid
de cada uid (BadUid 1, NotInstalled 2, o resto que falha 3); `kill_app` escreve `cgroup.kill`;
`set_state` reescreve `memory.high` e `cpu.weight`; os dois ignoram uid que não roda. O MemTotal
vem de `read_mem_total` (lê `/proc/meminfo`). `CgroupDriver` ganhou `set_state`.
**Quem remove o cgroup [D, 09/12, escolha do Root: o `spawnd`, ao recolher o filho]:**
`next_exit` faz `waitpid`, escreve `cgroup.kill` (pega neto que sobrou), remove a pasta
insistindo por até 1 s [P] enquanto der EBUSY e só então devolve o fim (`uid`, saiu ou sinal,
valor), para o laco chamar `notify_exited`. Se a pasta não esvazia, o fim sai do mesmo jeito e a
pasta fica para a regra de pasta velha do próximo `SPAWN`. A espera bloqueia o laco do
`spawnd` por até 1 s [P]. Sem fio próprio: o laço é o da parte 7. Em
aberto [?]: o `installed` e o `spawn` leem o registro duas vezes por pedido (varredura inteira);
o que o `spawnd` faz quando só o `appsd` cai e reconecta, com o `spawnd` e os apps vivos (a parte 7
cobre só a queda do `spawnd`). `tests/test_backend.cpp`:
63 `ok` (656 no total como root, 616 sem root): MemTotal, instalado, os quatro códigos, limites
de 8 GiB, falha de passo desfeita, fim por saída e por sinal com a pasta removida antes do fim,
três apps juntos, EBUSY com nova tentativa e teimoso, e o backend ligado a um `SpawnServer`
de verdade por `socketpair` (SPAWN, SPAWN_RESULT, EXITED). 21 mutações, 20 mortas (a que
sobra é um atalho de desempenho).

Fatia 5, parte 7, feita em 09/12 [F]: `daemon.h`/`daemon.cpp` (o laço) e `main.cpp` (o programa
`spawnd <root> <cgroup_base> <socket>`; o `make` gera `build/spawnd`). `daemon_run`: confere
root e base do cgroup (a base não pode ser `/`) e o MemTotal (mínimo `kMemTotalMin`), varre as
pastas velhas, abre o socket com `listen_on` (só o uid do `appsd` entra) e repete `poll`
(100 ms [P]) e `next_exit`, mandando cada fim com `notify_exited`. Sai com 1 se não conseguiu
subir e 2 (em `main`) se os argumentos estão errados. Decisões do Root, 09/12:
**ao subir, o `spawnd` mata tudo que achar em `<cgroup_base>/app-<uid>`** (uid de 10000 a
19999, nome exato; `cgroup.kill` em todas e depois `rmdir` de cada uma, até 2 s [P] por pasta),
porque os apps de antes ficaram sem pai e o `EXITED` deles se perdeu; o usuário perde os apps
abertos se o `spawnd` cair. **Pasta que não sai: o `spawnd` sobe assim mesmo**, registra o
erro e deixa a regra de pasta velha do `SPAWN` daquele uid resolver. **No SIGTERM, mata os
apps e remove as pastas antes de sair** (até 3 s [P] no total; o que não morrer fica e é
registrado; sai com 0), avisando o `appsd` do fim de cada um se ele ainda estiver conectado.
Android e iOS: como tratam o encerramento do processo que cria apps não foi conferido [?].
`tests/test_daemon.cpp`: 62 `ok` (718 no total como root, 678 sem root). O cgroup é uma pasta
comum onde o falso imita o kernel (o filho se anota em `cgroup.procs`, o kill mata quem está
lá); o laço roda de verdade num processo filho com socket, fork e exec: SPAWN (1, 2, 0, 4),
app que sai com 7, KILL, SIGTERM, apps mortos e pastas e socket removidos, e o binário `spawnd`
inteiro é subido e parado. 20 mutações no laço e na varredura: 19 mortas; a que sobra é o
`shutdown` explícito, que o destrutor do servidor já faz. Ainda falta: Landlock,
o código do `init` (cgroup base, limite de 32768 arquivos, entrega das permissões ao uid 1010) e
provar tudo no QEMU [?].

Fatia 2, parte 2, feita em 02/12 [F]: `plan.h`/`plan.cpp` (`FgPlan`), o plano da
troca de primeiro plano, com `tests/test_plan.cpp`. Falta: socket, `main`, leitura
do manifesto e de `etc/uids`, criação do processo e o estado de primeiro plano
vindo do DDS.

## Papel

- Inicia e encerra os apps; cada app roda com o seu uid, de 10000 a 19999, dado
  pelo registro de apps [D].
- O próprio `appsd` roda com o uid 1002 (`etc/uids`, `docs/uids.md`) [D].
- Decide sozinho qual app está em primeiro plano. Avisa o DDS pelo canal
  `dds-ctl` com `BACKGROUND`, `FOREGROUND`, `CTL_BEGIN` e `CTL_END`; recebe
  `UNRESPONSIVE`, `WINDOW_GONE`, `SNAPSHOT_READY` e `WINDOW_NEW` (protocolo 0.7) [D].
- O launcher é um app comum (ação `home`), na faixa de empilhamento 300 [D].

## Pressão de memória [D, 01/12]

- Quem lê a pressão é o `appsd`, sozinho, em `/proc/pressure/memory`, como o
  `lmkd` do Android (um daemon próprio) [D]. O DDS e o canal `dds-ctl` não mudam.
- O DDS não tem teto global de memória por padrão [D]; só a cota por uid.
- O kernel do OS (`tools/kernel-6.6.21.config`) tem `CONFIG_PSI=y` e não desliga
  o PSI por padrão [F]. Se a leitura funciona no kernel em execução só se sabe no
  QEMU [?].
- **Ordem de encerramento [D, 01/12]:**
  1. apps em cache (classe 3), o menos recentemente usado primeiro, **deixando
     por último o app anterior e o launcher** (como o Android: segundo plano, app
     anterior, launcher [F]);
  2. apps com trabalho em segundo plano (classe 2);
  3. o app em primeiro plano, só em pressão crítica (o Android o mata quase por
     último [F]).
- Não decidido: os limiares de pressão (referência: os números do `lmkd` em
  `docs/numeros.md`).

## Três classes de app na v1 [D, 01/12]

1. **Primeiro plano:** o app que o usuário está usando.
2. **Segundo plano com trabalho:** o app declarou um tipo de trabalho em segundo
   plano e o está executando. Morre depois dos de cache.
3. **Segundo plano em cache:** sem trabalho; é o primeiro a ser encerrado sob
   pressão.

O app que não declarou tipo nunca entra na classe 2.

## Trabalho em segundo plano: tipos [D, 01/12]

- Dois tipos na v1: `audio` (tocar áudio com a tela apagada ou em outro app) e
  `transfer` (baixar ou enviar arquivos grandes pela rede).
- Declaração no manifesto, na seção `[permission]`: `background.audio` e
  `background.transfer`, na ordem canônica. O nome `background` sozinho não existe
  mais (`docs/manifesto.md`, 11 permissões). Feito e testado em 01/12 [F].
- Ficam fora da v1, por dependerem de hardware ou serviços que o OS não tem:
  localização, chamada de voz, Bluetooth, câmera e microfone em segundo plano.
- Tipo novo entra depois sem quebrar os atuais, desde que o manifesto aceite só
  nomes conhecidos na versão do sistema.

## Aviso de início e de fim [D, 01/12]

- O app manda ao `appsd` um aviso de início e outro de fim por tipo (`audio` ou
  `transfer`). O `appsd` confere o manifesto, mantém o app na classe 2 enquanto
  houver pelo menos um tipo ativo e recusa o tipo que não foi declarado. É o
  modelo do Android, onde `startForeground(id, notificação, tipo)` falha se o tipo
  não está no manifesto ou falta a permissão [F].
- Descartada: um serviço do sistema executar a transferência e o app poder ser
  suspenso, como nas sessões de transferência em segundo plano do iOS [F]. Exige
  um serviço que não existe e não cobre `audio`. Pode entrar depois por cima do
  aviso, sem quebrá-lo.

## Visibilidade para o usuário [D, 01/12]

- **Sem notificação obrigatória do app.** A do Android foi descartada.
- **Dois níveis de concessão por app e por tipo:** "só em uso" (padrão) e "sempre".
  Regra do iOS [F]: com "sempre", o app escolhe se mostra o indicador na barra (no
  iOS o padrão é desligado e a Apple pede para ligar "por transparência"); com
  "só em uso", o sistema mostra o indicador e o app não decide.
- **Padrão do indicador para apps com "sempre" [D]: ligado.** O app só o
  desliga se pedir de propósito. O iOS usa desligado por padrão [F], mas lá o
  indicador existe para recursos sensíveis; para `audio` e `transfer` o padrão
  visível protege melhor o usuário.
- **Lista de apps ativos com botão Parar**, como o Gerenciador de Tarefas do
  Android 13 [F]. Mostra **sempre todos** os apps com trabalho em segundo plano,
  inclusive os que esconderam o indicador da barra. Parar encerra o app inteiro e o
  app não recebe aviso (como no Android [F]); quem encerra é o `appsd`.
- **Quem concede:** só o app `configuracoes` (uid 1009). Todo tipo começa em "só
  em uso"; o usuário sobe para "sempre", por app e por tipo, nas configurações.
  Sem popup na instalação e sem pergunta na hora (o popup do `othinstalld` segue
  fora da versão atual).
- O indicador da barra e a lista são desenhados pelo `systemui` (uid 1007) a
  partir do estado que o `appsd` publica [P].
- O iOS só tem indicador para recursos sensíveis (localização, microfone,
  câmera); para `audio` e `transfer` não achei nenhum descrito [?]. Aqui o
  indicador vai além do que o iOS faz.

## Início e duração do trabalho em segundo plano [D, 01/12]

- **Início:** o `appsd` só aceita o aviso de início de um app que está em
  primeiro plano ou que já tem trabalho ativo (um segundo tipo, ou o próximo item
  da fila). O aviso de um app em cache e sem trabalho é recusado. Modelo do
  Android, que recusa iniciar serviço em primeiro plano a partir do segundo plano
  nos apps com alvo da versão 12 ou mais, com exceções [F]; o conjunto de
  exceções fica para depois. O que o iOS faz aqui não foi conferido [?].
- **Duração:** sem tempo máximo na v1. O trabalho dura enquanto o app o declarar
  ativo e só termina por aviso de fim do app, por Parar do usuário ou por pressão
  de memória. O Android tem limites a partir da versão 15 para `dataSync` e
  `mediaProcessing` (valores não achados na página) [F]; um limite pode entrar
  depois, se algum app abusar, e exigiria um aviso novo do `appsd` para o app.
- O prazo de 5 s do Android para `startForeground()` não se aplica: o nosso aviso
  de início é uma mensagem só, sem os dois passos do Android.

## Canal entre os apps e o `appsd` [D, 01/12]

- Mesmo desenho do DDS: socket `SOCK_SEQPACKET` em `/dev/socket/appsd` (modo 0666),
  identidade por `SO_PEERCRED` (o app nunca informa o uid), cabeçalho de 8 bytes
  (tipo e tamanho) e tabelas de campos fixos, com o mesmo estilo de decodificador
  e de teste de fuzzer. No Android o canal é o Binder e no iOS é o XPC; o que as
  páginas oficiais confirmam sobre os dois está em `docs/numeros.md`.
- Mensagens da v1:

| Mensagem | Sentido | Campos |
|---|---|---|
| `BG_BEGIN` (1) | app → `appsd` | tipo: 0 `audio`, 1 `transfer` |
| `BG_END` (2) | app → `appsd` | tipo |
| `BG_RESULT` (101) | `appsd` → app | tipo, código |
| `OPEN` (3) | launcher ou sistema → `appsd` | uid do app de destino |
| `OPEN_RESULT` (102) | `appsd` → quem pediu | uid, código |
| `LIST` (4) | launcher ou sistema → `appsd` | uid "depois de" (0 = do começo) |
| `LIST_RESULT` (103) | `appsd` → quem pediu | uid do app (0 = fim) e nome (132 bytes) |

- Códigos de `BG_RESULT`: 0 aceito; 1 tipo não declarado no manifesto; 2 sem
  direito de iniciar (app em cache e sem trabalho ativo); 3 tipo desconhecido.
- Padrões: `BG_BEGIN` de tipo já ativo responde 0 e não muda nada (cada tipo é
  ligado ou desligado, sem contador); `BG_END` de tipo que não está ativo é
  ignorado, sem erro; mensagem malformada ou de tipo que o app não deveria mandar
  derruba só a conexão daquele app, como no DDS; Parar e pressão de memória não
  geram mensagem para o app, que é encerrado sem aviso.

## Primeiro plano e `OPEN` [D, 02/12]

- **Só um pedido explícito muda o primeiro plano.** Uma janela nova
  (`WINDOW_NEW`) não muda [D].
- **Quem pode pedir `OPEN`:** só o launcher (o app que atende a ação `home`) e os
  uids de sistema (uid < 10000). Um app comum em primeiro plano não pode: dois apps
  poderiam ficar abrindo um ao outro sem fim [D].
- **O launcher [P, 15/12]:** é o app que o sistema escolheu em `<raiz>/data/system/home` **e** que
  declara `[action.home]` no manifesto. O arquivo tem exatamente `"<uid>\n"` (5 dígitos, 10000 a
  19999), é arquivo comum (link simbólico e pasta são recusados), sem escrita para grupo e outros.
  Quem escreve é o sistema (instalador ou configurações, ainda não existem; por enquanto à mão:
  `printf '10060\n' > data/system/home`, modo 0644); um app não tem acesso a `data/system`. O `appsd` **confere a cada `OPEN` de
  app** (lê o arquivo e o registro na hora, sem guardar): trocar o launcher, removê-lo ou quebrar o
  manifesto vale no pedido seguinte, e o antigo perde o direito sem reiniciar nada. Sem arquivo,
  arquivo torto, app removido ou sem a ação: ninguém é launcher e só uid de sistema abre apps. Uid
  de sistema nem consulta (não lê disco). Vários apps podem declarar `home`; só o escolhido no
  arquivo vale (como o app de início padrão do Android [?]). A confiança está no arquivo, não no
  manifesto: um app qualquer que declare `home` não ganha direito nenhum.
- **Consequência em aberto:** `open` e `send` entre apps precisam passar por um
  caminho do sistema, que ainda não foi desenhado.
- **O app de destino é identificado pelo uid** (10000 a 19999) [D].
- Códigos de `OPEN_RESULT`: 0 aceito; 1 negado (quem pede não pode); 2 uid fora de
  10000 a 19999; 3 uid sem app instalado; **4 aceito mas o processo não foi criado
  [P, 10/12]** (o `spawnd` recusou, caiu, o app morreu enquanto era criado, ou a tabela
  de apps ou a fila de pedidos encheu). Ordem das checagens: direito, faixa,
  instalado (quem não pode não descobre quais apps existem) [P].
- **Quando o `OPEN_RESULT` sai [P, 10/12]:** só quando o resultado é conhecido. App já
  rodando: na hora (e o primeiro plano muda na hora). App parado: o `appsd` pede o
  `SPAWN` e responde quando chega o `SPAWN_RESULT` (0 ou 4 do `spawnd`, que quer dizer
  que o processo existe, viram 0; os outros viram 4 para o cliente). O primeiro plano só
  muda com o app rodando e só se ele ainda for o **último app pedido**: um `OPEN` de
  outro app, ou de um que já roda, cancela a vez do que ainda estava sendo criado. Vários
  `OPEN` do mesmo app em criação geram um só `SPAWN` (até 8 esperando); cliente que
  some antes do resultado não recebe nada. Android: o pedido de "abrir" vai ao
  `ActivityManager`, que pede o processo ao Zygote [F,
  https://source.android.com/docs/core/runtime/zygote]; como ele responde quando o
  processo falha não foi conferido [?].
- Padrões [P]: `OPEN` do app que já está em primeiro plano responde 0 e não muda
  nada; pedido negado responde 1 e não derruba a conexão; mensagem que não é
  `OPEN` derruba só aquela conexão. O decodificador aceita qualquer uid e deixa a
  faixa para o `open.cpp`.
- Quando aceito, o `appsd` manda `BACKGROUND` para as janelas do app antigo e
  `FOREGROUND` para as do novo, numa transação `CTL_BEGIN`/`CTL_END`; se o app
  não está rodando, o `appsd` o inicia (a criação do processo ainda não foi
  desenhada). Isso é a parte 2.
- **Janela que nasce depois do `OPEN` [D, 02/12]:** quando o `appsd` recebe um
  `WINDOW_NEW` de um app que já é o da vez, manda `FOREGROUND` para ela sozinho,
  fora de transação. Isso não muda o primeiro plano; só mostra a janela de quem já
  está nele. Janela de outro app não gera comando.
- **O plano (`FgPlan`) [F]:** guarda as janelas (id e uid) vindas de `WINDOW_NEW` e
  `WINDOW_GONE`; só entram janelas de apps (10000 a 19999). A troca devolve
  `BACKGROUND` para cada janela do app antigo e depois `FOREGROUND` para cada uma
  do novo, na ordem em que foram conhecidas, para ir entre `CTL_BEGIN` e `CTL_END`.
  `WINDOW_NEW` repetido não muda nada (o `appsd` que reconecta recebe um por
  janela); a nona janela de um uid é recusada.
- **Limite de 16 comandos por transação [D, 02/12]:** fica como está no DDS. O
  pior caso, 8 janelas do app antigo mais 8 do novo, dá exatamente 16 e o teste
  confere; como o plano recusa a nona janela de um uid, nunca passa disso. Os
  números do plano (16, 8 e 384 janelas) são conferidos contra os do DDS no teste.

## Lista de apps para o launcher [P, 18/12] (`LIST`)

- **Por que existe:** o launcher é um app e a lista curta do Landlock não deixa ele ler `data/system`
  (onde ficam os registros e os manifestos). Quem lê é o `appsd`, que já lê o registro a cada `OPEN`.
- **Uma pergunta, uma resposta.** `LIST(depois_de)` devolve o próximo app instalado com uid maior que
  `depois_de`, em ordem de uid; `LIST_RESULT` traz uid e nome, ou uid 0 e nome vazio quando acabou. O
  `appsd` não tem fila de saída, então não manda a lista inteira de uma vez; o launcher repete até
  receber o fim (começa com 0, e passa o uid que acabou de receber).
- **Quem pode:** o launcher (a mesma conferência do `OPEN`, feita a cada pedido) e uids de sistema.
  Um app comum que mande `LIST` perde a conexão, sem resposta (não há o que responder sem mostrar quais
  apps existem); um app comum nunca manda essa mensagem.
- **O nome** é o `name` do manifesto (sem tradução por idioma ainda). Vai num campo de 132 bytes,
  terminado em zero, sem caractere de controle e com o resto zerado: o limite do manifesto é 32 caracteres
  de até 4 bytes (128). O decodificador recusa campo fora disso; o `kBgMaxSize` passou de 64 para 144.
- **O que não aparece:** app removido, registro ou manifesto corrompido, manifesto com outro id, e uid
  instalado em dois registros (abri-lo também falharia). `lookup_next_app` (`spawnd/lookup.*`) lê a
  pasta dos registros a cada pedido; nada fica guardado.
- O launcher se vê na lista e se esconde sozinho (ele sabe o próprio uid).
- Testes [F]: `test_msg` (formato, fio, campo torto), `test_core`, `test_appreg`, `test_daemon` (pelo
  socket de verdade) e `test_lookup`; gcc, clang, ASan/UBSan.

## O launcher abre sozinho [F, provado no QEMU em 20/12]

O `appsd` mantém o app escolhido como home (`data/system/home` + `[action.home]`, lido por `registry_home_uid`) aberto:

- **Quando:** ao conectar o `spawnd` e sempre que o `spawnd` avisa que o app da frente acabou ou que um pedido terminou. Um tick de 1 s (só enquanto `wants_tick`: `spawnd` no ar, ninguém na frente, nenhum pedido explícito pendente, nenhuma abertura automática em andamento) cobre o caso do home só ser instalado depois.
- **Não rouba a frente:** os `LIVE` do `spawnd` chegam antes do `SPAWN_RESULT` no mesmo fluxo; se já há alguém na frente (ou um `OPEN` explícito pendente), o launcher nasce e é posto em segundo plano.
- **Morte do app da frente:** a frente é limpa e o launcher volta. Morte de app em segundo plano não muda nada.
- **Limite:** `kHomeMaxTries` = 5 tentativas por janela de `kHomeBurstMs` = 10 s. Estourou, o `appsd` loga uma única vez "o launcher nao para de cair, desisto por enquanto" e tenta de novo quando a janela passa. `spawnd` reconectado zera a conta.
- **Falha de envio ao `spawnd`:** o registro provisório é removido, nada fica pendurado.

## Criação do processo do app [D, 03/12]

- **Quem cria:** o `spawnd`, um processo próprio iniciado e reiniciado pelo `init`
  [D]. O `appsd` (uid 1002) continua sem privilégio e pede
  ao `spawnd` por socket [D]. Motivo: o `appsd` lê mensagens de apps (`OPEN`,
  `BG_BEGIN`); quem lê entrada de apps não deve poder virar qualquer uid. É o
  mesmo padrão do `installd` com o filho sem privilégio. Descartados: o `appsd`
  guardar `CAP_SETUID` e `CAP_SETGID`, e o `init` fazer o trabalho (se o processo
  1 cair, o kernel para).
- **O `spawnd` não roda como root [D, 03/12]:** uid próprio, 1010 (`etc/uids`,
  `docs/uids.md`), com só `CAP_SETUID` e `CAP_SETGID`. Decisão do Root, que
  substituiu a de rodar como root: se o `spawnd` tiver um defeito, o estrago é
  menor. Desenho a confirmar no QEMU [?]:
  - não precisa de `CAP_KILL`: o `KILL` escreve `1` em `cgroup.kill` do app, que
    manda `SIGKILL` a todos os processos do cgroup e trata forks simultâneos [F,
    https://www.kernel.org/doc/html/v5.14/admin-guide/cgroup-v2.html]; o arquivo
    existe desde o kernel 5.14 e o do OS é o 6.6.21 [?];
  - o `init` prepara uma subárvore de cgroup delegada, com dono o uid do
    `spawnd` e os controladores de memória, CPU e processos ligados; o `spawnd` só
    mexe dentro dela. O processo filho entra no cgroup do app ainda com o uid do
    `spawnd` (quem escreve em `cgroup.procs` precisa ser root ou ter o mesmo uid do
    processo movido) e só depois vira o uid do app [?];
  - o `init` dá ao `spawnd` o limite de 32768 arquivos abertos, porque um processo
    sem privilégio não sobe o próprio limite [?];
  - `setuid` para um uid diferente de zero não limpa as capabilities sozinho quando
    o uid de origem não é zero; o filho as zera de propósito antes do `exec` (passo
    `DropCaps`, feito em 09/12), e o
    teste no QEMU confere que o app nasce com `CapEff=0` [?];
  - Landlock e `no_new_privs` não pedem privilégio [?].
- **O pedido leva só o uid do app [D].** O `spawnd` acha o app no registro de
  instalados e executa o `executable` que o manifesto declara; o `appsd` nunca diz
  o caminho. Se o `appsd` for comprometido, o pior que consegue é abrir um app que
  já está instalado, com o uid certo dele.
- **Como o app nasce [D]:** uid próprio, `no_new_privs` e Landlock: leitura do app
  instalado, leitura e escrita nos próprios dados e o que o app precisa do sistema
  (sockets do DDS e do `appsd`, bibliotecas). O filtro `seccomp` fica para depois.
  O kernel do OS tem Landlock (provado no QEMU em 12/12, ver acima) [F].
- **O que o app pode tocar [D, 04/12]:** lista curta e fixa no código do `spawnd`
  (não em arquivo de dados; mudar exige recompilar). Leitura e execução: `/lib`,
  `/lib64` e `apps/<id>` do próprio app. Leitura e escrita: `data/<id>` do próprio
  app e `/dev/null`. Sockets: `/dev/socket/dds` e `/dev/socket/appsd`. Todo o
  resto é negado (`/etc`, `/proc`, `/sys`, pastas de outros apps). Nenhuma fonte
  oficial achada para a lista equivalente no Android ou no iOS: a página de
  sandbox do Android diz só "limited access to the OS" e o iOS dá ao app o próprio
  container; que ambos deixam ler as bibliotecas do sistema é [?]. A lista e o
  acesso aos sockets precisam ser conferidos no QEMU com um app de teste [?].
- **Android e iOS:** no Android o `init` inicia o Zygote, o `system_server` manda o
  comando por um socket Unix e o Zygote faz `fork` e muda "PID, cgroup e outras
  informações" [F, https://source.android.com/docs/core/runtime/zygote]. A página
  não diz como o uid é dado [?]. Do iOS só achei texto sobre macOS (o `launchd`
  cria o processo depois do pedido do `RunningBoard`), nada sobre iOS, sandbox ou
  uid por app [?]. Um molde no estilo do Zygote não ajuda aqui: os apps são
  executáveis nativos, não há classes para pré-carregar [P].
- **Canal do `appsd` com o `spawnd` [D, 03/12]:** socket `SOCK_SEQPACKET`,
  identidade por `SO_PEERCRED`, só o uid 1002 conecta, o mesmo formato dos outros
  canais (cabeçalho de 8 bytes e campos de 4 bytes).

| Mensagem | Sentido | Campos |
|---|---|---|
| `SPAWN` (1) | `appsd` → `spawnd` | uid |
| `KILL` (2) | `appsd` → `spawnd` | uid |
| `SET_STATE` (3) | `appsd` → `spawnd` | uid, estado (0 primeiro plano, 1 segundo plano) |
| `SPAWN_RESULT` (101) | `spawnd` → `appsd` | uid, código |
| `EXITED` (102) | `spawnd` → `appsd` | uid, como terminou, valor |

  Códigos do `SPAWN_RESULT`: 0 criado (só depois de o programa do app ter sido
  executado de fato); 1 uid fora de 10000 a 19999; 2 sem app instalado; 3 falha ao
  criar (`fork`, `setuid`, Landlock ou `exec`); 4 o app já está rodando. Ordem das
  checagens: faixa, instalado, já rodando [P]. `EXITED`: como = 0 saiu sozinho,
  1 morto por sinal; valor = código de saída ou número do sinal.
- **Por que `KILL` e `EXITED` existem [D]:** o `appsd` não tem privilégio e no
  Linux um processo sem privilégio só mata processos do mesmo uid. O Parar e a
  pressão de memória passam pelo `spawnd`, que mata o app inteiro sem aviso a ele.
  O `spawnd` é o pai dos apps, então avisa o `appsd` com `EXITED` sempre que um app
  termina, por qualquer motivo; isso resolve o aviso de fim do processo.
- Padrões [P]: `KILL` de app que não roda é ignorado, sem erro e sem resposta;
  o `spawnd` recusa um segundo processo para o mesmo uid (código 4); mensagem
  malformada derruba só a conexão. Código: `system/spawnd/` (fatia 1, abaixo).
- **Limites de memória do app [D, 03/12]:**
  - **Mecanismo:** cgroup v2 por app, como o Android; não `setrlimit`. O Android
    aplica o limite ao cgroup do uid do app (todos os processos juntos), com
    `memory.high` (mole: o kernel segura as alocações e devolve páginas) e
    `memory.max` (duro: o kernel mata) [F,
    https://source.android.com/docs/core/perf/memory-limiter]; a página não diz
    desde que versão. O `RLIMIT_AS` mede memória virtual, não a usada, e não soma
    os processos filhos. No iOS o limite depende do aparelho e quem passa dele é
    encerrado; a Apple vigia também CPU, escrita em disco e despertares, mas as
    páginas não dão números [F, https://developer.apple.com/documentation/xcode/exc_resource.md].
    O kernel do OS tem `MEMCG`, `CGROUP_PIDS`, `CFS_BANDWIDTH` e `CGROUP_FREEZER`
    ligados (`tools/kernel-6.6.21.config`) [F]; funcionamento só no QEMU [?].
  - **Dois limites, como o Android [D]:** o do app em primeiro plano e o do app em
    segundo plano. Diferença minha: o teto duro é o mesmo nos dois estados, só o
    mole muda, para o kernel nunca matar um app só porque ele saiu de cena.
  - **Valores [D]**, em fração do `MemTotal` (lido de `/proc/meminfo` pelo
    `spawnd`), copiando as proporções do Android no aparelho de 8 GB: `memory.max`
    = 62,5% (5/8); `memory.high` em primeiro plano = 90% do duro (56,25%);
    `memory.high` em segundo plano = 90% de 3/8 (33,75%). Em MiB: 4096 dá 2560,
    2304 e 1382; 8192 dá 5120, 4608 e 2764; 16384 dá 10240, 9216 e 5529. Os de
    8 GB batem com o exemplo da página do Android (5120, 4608 e 2765; o Android
    arredonda). Com `MemTotal` abaixo de 64 MiB [P] nenhum app inicia.
  - **`SET_STATE` [D]:** o `appsd` manda uma mensagem para o app antigo (segundo
    plano) e outra para o novo (primeiro plano) a cada `OPEN` aceito que muda o
    primeiro plano. Sem resposta; app que não roda é ignorado; estado que não é 0
    nem 1 derruba só a conexão. O app recém-criado nasce em primeiro plano, porque
    só um `OPEN` cria app.
- **Outros limites do app [D, 03/12]:** os números, exceto o primeiro, são
  palpites meus, sem fonte [P]; ficam só na regra (`applimits.*`) e são fáceis de mudar.
  - **Arquivos abertos:** `RLIMIT_NOFILE` = 32768 (soft = hard), como o Android,
    cujo `init.rc` tem `setrlimit nofile 32768 32768` ("Allow up to 32K FDs per
    process") [F, https://android.googlesource.com/platform/system/core/+/refs/heads/android14-prebuilt-test/rootdir/init.rc];
    o arquivo não diz como o valor chega aos apps [?]. Sem o ajuste o app herdaria
    o padrão do Linux, que de memória é bem menor [?]. A memória dos arquivos abertos
    já entra no cgroup de memória.
  - **Processos e threads:** `pids.max` = 4096 por app. O limite de memória não
    protege os PIDs, que são um recurso só do aparelho (padrão do Linux em torno de
    32 mil [?]); sem teto, um app com defeito poderia esgotá-los antes de bater
    na memória. O `init.rc` do Android não define `nproc` [F]; um texto de terceiros
    fala de 32 processos filhos "fantasmas" no aparelho todo desde o Android 12 [?,
    https://github.com/agnostic-apollo/Android-Docs/blob/master/en/docs/apps/processes/phantom-cached-and-empty-processes.md].
    Um engenheiro da Apple diz num fórum que apps de iOS não podem criar processos
    filhos [?, https://developer.apple.com/forums/thread/747499]; proibir isso aqui
    exigiria `seccomp` e não foi decidido.
  - **CPU:** peso, sem corte. `cpu.weight` = 100 em primeiro plano e 20 em segundo
    plano; o `SET_STATE` já existente troca o peso. Sem `cpu.max`, porque áudio e
    transferência em segundo plano precisam de CPU constante. O iOS vigia CPU por
    app (`EXC_RESOURCE`), sem números [F]; como o Android reparte CPU entre apps
    não foi conferido [?].
- **App que não morre ao `KILL` [D, 03/12]:** o `SIGKILL` não pode ser ignorado;
  o único caso de demora é o processo preso dentro do kernel (disco ou driver)
  [?], e nada mais forte existe. O `spawnd` espera: o `EXITED` chega quando o app
  morrer de verdade, e um novo `SPAWN` desse uid responde 4 (já rodando) até lá.
  Nenhuma mensagem nova. Se o `appsd` precisa de memória, ele já sabe que mandou o
  `KILL` e que o `EXITED` não veio, e escolhe outro app por um prazo dele.
- **Descritores do app [D, 03/12]:** o filho do `spawnd` fecha tudo a partir do 3
  (`close_range`, que existe desde o kernel 5.9; o do OS é o 6.6.21 [?]) e aponta a
  entrada, a saída e o erro para `/dev/null`. O `spawnd` abre os próprios arquivos
  com `O_CLOEXEC`, como segunda barreira. O app não precisa de descritor herdado: ele
  mesmo conecta nos sockets do DDS e do `appsd`. O que o app imprimir some; log fica
  para um item futuro (ainda não há serviço de log). O Android, segundo a página do
  Zygote, usa `dup` para `/dev/null` nos descritores fora de uma lista permitida
  [F, https://source.android.com/docs/core/runtime/zygote]; isso serve a um processo
  molde com descritores guardados, que aqui não existe, então ficou fechar.
- **Ambiente do app [D, 03/12]:** uma variável só, `HOME`, igual à pasta de dados
  do app (`data/<id>`, a única onde o Landlock deixa escrever); nada do ambiente do
  `spawnd` passa. Nada no código do OS lê variáveis de ambiente hoje (`getenv`).
  Android e iOS entregam a pasta por API (`context.filesDir` no Android [F,
  https://developer.android.com/training/data-storage/app-specific]; no iOS, o
  diretório home é o do sandbox do app, `NSHomeDirectory()` [F,
  https://developer.apple.com/documentation/foundation/nshomedirectory().md]);
  nenhuma das páginas cita uma variável de ambiente, e se algum dos dois define
  `HOME` não foi conferido [?]. Aqui o framework lê o `HOME` e o app usa a API. O
  caminho exato da pasta de dados em tempo de execução ainda precisa ser definido
  junto com o registro [?].
- **Quem prepara o cgroup [D, 04/12]:** o `init`, não o `spawnd`. No boot ele monta o
  cgroup v2, cria a pasta base (`fso/` dentro do cgroup raiz, o caminho que vai
  para `launch_plan` como `cgroup_base` [P]), liga os controladores de memória, CPU e
  processos no `cgroup.subtree_control` do raiz e da base, e entrega a base ao uid
  1010 (dono da pasta e de `cgroup.procs`, `cgroup.subtree_control`). O `spawnd` só
  cria `app-<uid>` dentro dela e escreve os limites. Android [F,
  https://source.android.com/docs/core/perf/cgroups]: o `init` monta os cgroups no
  `early-init` com dono e modo definidos em `cgroups.json`; quem põe os processos
  é o framework, por perfis de tarefa. Se o `init` errar o dono, o `spawnd` não
  cria cgroups e o `SPAWN_RESULT` volta com código 3.
  **Correção [F, kernel.org, cgroup-v2, "Delegation Containment", 10/12]:** quem não é
  root só move um processo de um cgroup para outro se puder escrever no `cgroup.procs`
  do **ancestral comum** dos dois. Com o `spawnd` no cgroup raiz o ancestral comum seria
  o raiz (de root) e todo spawn falharia com código 3. Por isso o `spawnd` mora em
  `fso/spawnd` (pasta-folha, porque um cgroup com processo não liga controladores nos
  filhos), os apps em `fso/app-<uid>`, e o argumento `cgroup_base` do `spawnd` é
  `/sys/fs/cgroup/fso`. Feito no `init` (`system/init/cgtree.*`, `docs/init.md`) e
  testado com um sistema de arquivos falso e **provado no QEMU em 10/12** [F]: o uid 1010,
  saindo de `fso/spawnd`, criou `fso/app-t`, entrou nele e escreveu `memory.max`; saindo do
  cgroup raiz, recebeu `Permission denied` (`docs/init.md`).
- **Atualização (patch 0169):** há dois registros, o do sistema e o da pessoa (`docs/installd.md`, "Apps do
  sistema"). O texto abaixo descreve o da pessoa.
- **Onde ficam as pastas [D, 04/12]:** `<root>` = `/` no sistema real: `/apps/<id>`,
  `/data/<id>`, registro em `/data/system/packages` (o mesmo que a ferramenta `app`
  já usa, com `--root` e padrão `/`). O `spawnd` recebe o `<root>` como argumento,
  `/` no sistema e uma pasta de teste nos testes. O app não enxerga
  `/data/system`, porque o Landlock só libera `data/<id>` do próprio app, e nenhum
  id pode ser `system`, pois o id exige um ponto (`launch_valid_id`) [F]. Android:
  dados em pasta privada com modo 700 [F, source.android.com/docs/security/app-sandbox];
  os caminhos exatos `/data/app` e `/data/data/<pacote>` não foram conferidos em
  página oficial [?]. iOS: `NSHomeDirectory` é a pasta de dados do app [F].
- **Onde o `spawnd` lê o `executable` [D, 04/12]:** da cópia do manifesto que o
  instalador guarda em `data/system/manifests/<id>` (`docs/formato-app.md`), lida
  com `parse_manifest`; o registro só diz se o app existe, o uid e o estado. O `appsd`
  lê as permissões do mesmo arquivo. Como o pedido traz só o uid, o `spawnd` acha o
  `<id>` olhando os registros de `data/system/packages` [?].
- **O código do `init` [F, 10/12]:** feito em `system/init/` (`docs/init.md`): tabela
  `etc/services`, árvore de cgroup, início de serviço com uid, permissões ambient e
  limite de arquivos, supervisor e boot. Falta a prova no QEMU [?].

## Em aberto

1. Limiares de pressão de memória (ordem de encerramento já decidida, acima).
2. O canal entre o `appsd` e o `systemui` e o `configuracoes`: como o estado
   (apps ativos, indicador) é publicado e como chegam o pedido de Parar e a
   mudança de nível de concessão.
3. Criação do processo do app: o desenho, o canal e o programa `spawnd` estão feitos (seção
   acima) e o código do `init` (`docs/init.md`); falta o Landlock e a prova no QEMU.
4. Detecção de app em primeiro plano travado pela entrada, que depende do
   `inputd` (ver `docs/estado-do-projeto.md`).
5. Textos das permissões e o popup de instalação do `othinstalld`, fora da versão
   atual; até lá a concessão é só pelo `configuracoes`.
6. Quem reinicia o `appsd` se ele cair: o `init` (supervisor de `system/init`, 5 s depois
   do início anterior, só registra no log; `docs/init.md`). O `launchd` do Apple também
   reinicia serviços que travam [F, macOS]. O que acontece quando só o `appsd` cai e volta
   com o `spawnd` e os apps vivos: os apps ficam e são **adotados** (abaixo, "Adoção").

Nota (ADR-0004): `OPEN` de uid 0, vindo de uid de sistema, abre o launcher (botão Início, `docs/systemui.md`).
