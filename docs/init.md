# init (`system/init/`)

O `init` é o PID 1. Ele monta o sistema, mostra a imagem de abertura, prepara as pastas
de execução e mantém de pé os serviços de `etc/services`. Substitui o `tools/init.c`
(um programa C de 85 linhas que só montava, desenhava o splash, iniciava o `dds` uma vez
e virava o shell).

## Estado

| Parte | Arquivos | Estado |
|---|---|---|
| Tabela de serviços (`etc/services`) | `services.*`, `tables.*` | feito, testado |
| Arquivos do init (interface para testes) | `initfs.*` | feito |
| Árvore de cgroup entregue ao `spawnd` | `cgtree.*` | feito, testado com `InitFs` falso |
| Preparo antes de iniciar (dono de `dev=`, cgroup) | `prepare.*` | feito, testado |
| Iniciar um serviço | `start.*` | feito, testado como root (uid, permissões) |
| Supervisor (reinício, log) | `supervisor.*` | feito, testado com relógio falso e com processos de verdade |
| Splash | `splash_draw.*`, `splash_data.*` | a conta é testada; o desenho no `/dev/fb0` só no QEMU [?] |
| Boot (montagens, troca de raiz, pastas) e `main` | `boot.*`, `main.cpp` | feito; provado no QEMU (ver "Prova no QEMU") |

Os testes automáticos provam a lógica; o boot de verdade foi provado no QEMU em 10/12
(seção "Prova no QEMU").

## Prova no QEMU [F, 10/12]

Kernel 6.6.21 do projeto, `tools/run-cli.sh`, rootfs de `tools/rootfs-noroot.sh`:

- Boot completo: montagens, troca de raiz para `/dev/vda`, `/dev/socket`, `/tmp` e cgroup
  v2. Log em `/dev/kmsg`: `init: iniciando`, `cgroup fso/spawnd pronto`, `dds: iniciado`,
  `appsd: pulado`, `spawnd: iniciado`, `shell: iniciado`.
- `dds` vivo como uid 1000, `/dev/fb0` com dono 1000; `spawnd` vivo como uid 1010;
  `/dev/socket/spawnd` criado pelo uid 1010 (modo 0666).
- Em `fso/`, só `cgroup.procs`, `cgroup.subtree_control` e `cgroup.threads` são do uid
  1010; `memory.max` e os outros limites seguem de root; `fso/spawnd/cgroup.procs` tem o pid
  do `spawnd`.
- **A correção do ancestral comum está provada** (simulada no shell, sem o `appsd`): um
  processo em `fso/spawnd`, como uid 1010, criou `fso/app-t`, viu os controladores
  `cpu memory pids`, entrou nele e escreveu `memory.max`. O mesmo uid 1010 saindo do
  cgroup **raiz** recebeu `Permission denied`: é o defeito que o desenho antigo teria.
- Primeiro boot: `dds` e `spawnd` falharam no passo 15 (exec) com `EACCES`. Causa: a raiz e
  as pastas do sistema do rootfs saíam com modo 700 (herdado do repositório no celular).
  Corrigido em `rootfs-noroot.sh` e `build.sh` (`go+rX,go-w`; `data` continua 700).

Ainda **não** provado: o `spawn` de um app de verdade (precisa do `appsd` ou de um cliente
do socket), a tela com o `dds` como uid 1000 (o QEMU rodou com `-nographic`) e o Landlock.
Medição no QEMU com o `appsd` real (12/12) [F]: em 20,9 s de relógio do guest o `dds` não
gastou nada, o `appsd` 0,34 s e o `spawnd` 0,56 s (os dois parados em `do_epoll_wait`, sem
laço ocupado). O acúmulo grande no `ps` era só um QEMU ligado por 9,5 h. Mesmo assim os dois
acordavam à toa (o `spawnd` 10 vezes por segundo para olhar se algum app morreu; o `appsd`
5 por segundo para olhar o sinal de parada). O patch 0049 tira os dois: ver `docs/appsd.md`.

## Sequência de boot (`main.cpp`)

1. Recusa rodar se não for PID 1 (em outro lugar montaria coisas no sistema de quem rodou).
2. Monta `/proc`, `/sys` e `/dev` (devtmpfs; `EBUSY` não é erro, o kernel já pode ter montado).
3. Abre `/dev/kmsg` para o log (cai em stderr se não abrir).
4. Splash em `/dev/fb0` (sem tela, não faz nada).
5. Monta `/dev/vda` em `/mnt`, move `proc`, `sys` e `dev` para lá e troca a raiz.
6. `/dev/socket` (modo 1777), `/tmp` (tmpfs 1777) e o cgroup v2 em `/sys/fs/cgroup`.
7. Lê `etc/uids` e `etc/services`; se falhar, usa a tabela de emergência (só o console).
8. Prepara: dono dos `dev=`, dono das pastas de `own=` e a árvore de cgroup de quem pede `delegate=`.
9. Laço: recolhe todo filho (`waitpid(-1)`), inicia o que está na hora, dorme até o
   próximo prazo ou até `SIGCHLD` (teto de 1 s).

Ao iniciar um serviço, o filho zera a máscara de sinais e volta a `SIG_DFL` todo sinal que o
`init` deixou ignorado, antes do exec: o `init` bloqueia `SIGCHLD`, e máscara e "ignorar"
sobrevivem ao exec, então sem isso o serviço herdaria `SIGCHLD` bloqueado (defeito visto no
QEMU, ver `docs/appsd.md`).

Cada passo que falha só registra e segue: o PID 1 não pode sair (o kernel entra em pânico).
`/dev/socket` com 1777 e a dona dos sockets ainda não estão decididos de vez [?]: o
Landlock deve impedir que apps criem arquivos ali.

## Supervisor

- Os serviços sobem na ordem da tabela. Executável que não existe: **pulado até o
  próximo boot**, com uma linha no log (hoje o `appsd`).
- Serviço que sai (código ou sinal) é reiniciado quando passam **5 s do início
  anterior**: o que caiu na hora tenta de 5 em 5 s, o que viveu mais de 5 s volta logo.
  Android: `restart_period`, padrão 5 s [F, android.googlesource.com/platform/system/core/
  +/android16-release/init/README.md]. O 5 s é [P].
- Falha ao iniciar (passo e errno no log): nova tentativa em 5 s.
- **Só registra no log, nunca reinicia o aparelho.** O Android tem `critical` (mais de
  4 saídas na janela reinicia o aparelho) [F]; aqui isso não existe. Como o iOS faz o
  equivalente não foi conferido [?].
- O log vai para `/dev/kmsg` (`dmesg`/console). A saída e o erro dos serviços também.

## `etc/services`

Uma linha por serviço: `nome [opção ...] -- /executável [argumentos ...]`. `#` começa
comentário. Máximo de 16 serviços, 8 argumentos (com o executável), arquivo de até 8192
bytes. Qualquer erro recusa o arquivo inteiro e diz o número da linha.

| Opção | Efeito |
|---|---|
| `root` | roda como root (uid 0). Não vale junto com `caps`, `delegate` nem `own` |
| `caps=setuid,setgid,kill` | permissões que o serviço mantém (as outras somem do limite máximo): `setuid`, `setgid`, `kill`, `chown`, `dac_override`, `fowner` (as três últimas, desde 21/12, para o `installd`) |
| `nofile=N` | limite de arquivos abertos, 1 a 1048576 |
| `delegate=nome` | o serviço vive em `<cgroot>/<nome>/<serviço>` (ver abaixo) |
| `dev=/dev/a,/dev/b` | até 4 dispositivos que o init entrega ao uid do serviço |
| `own=/p1,/p2/*` | até 4 pastas dentro de `/data` ou `/apps` (ou elas mesmas): o init cria (0755) se faltar e passa o dono ao uid do serviço. Com `/*` no fim a árvore toda muda de dono, mas só se a pasta de cima ainda não for do uid (primeiro boot ou imagem nova; nos boots seguintes não percorre de novo). Serve para o instalador poder gravar o que a imagem trouxe pronto. Asterisco só no fim, sem `..`, sem repetir |
| `tty=/dev/x` | terminal do serviço (entrada, saída e terminal de controle) |

Sem `root`, o uid e o gid vêm de `etc/uids` pelo nome do serviço; nome ausente é erro, e
nome que resolve para 0 também.

Os serviços de hoje:

| Serviço | uid | Programa | Observação |
|---|---|---|---|
| `dds` | 1000 | `/system/dds/dds /dev/dri/card0,/dev/fb0 /dev/socket/dds /dev/socket/dds-ctl /dev/socket/dds-input` | `dev=/dev/fb0,/dev/dri/card0` (a saída é o DRM, com o fbdev de reserva). O compositor (docs/compositor.md). Provado no QEMU em 15/12: abriu o fb 1280x800 BGRA e mostrou o `ddsdemo`. Se a tela não subir, rode `dds root -- /system/dds/dds ...` para separar problema de permissão |
| `inputd` | 1001 | `/system/inputd/inputd /dev/input /dev/socket/dds-input` | `dev=/dev/input/event0,...,event3`. A entrada (docs/inputd.md). Pasta dos dispositivos e canal de entrada do DDS |
| `appsd` | 1002 | `/system/appsd/appsd / /dev/socket/appsd /dev/socket/spawnd` | raiz do registro, socket dos apps, socket do `spawnd` e o `dds-ctl` do DDS (opcional no programa, presente no `etc/services`). Sobe sem o `spawnd` ou sem o DDS e reconecta sozinho |
| `installd` | 1003 | `/system/installd/installd / /dev/socket/installd 1004` | raiz, socket e uid do filho decodificador. `caps=setuid,setgid,chown,dac_override,fowner` e `own=/data,/data/system/*,/data/apps/*` (docs/installd.md) |
| `spawnd` | 1010 | `/system/spawnd/spawnd / /sys/fs/cgroup/fso /dev/socket/spawnd` | `caps=setuid,setgid`, `nofile=32768`, `delegate=fso`. O caminho do socket é [P] |
| `shell` | root | `/bin/sh` em `/dev/ttyAMA0` | console; antes o PID 1 virava o shell, o que impede supervisionar |

O ambiente dos serviços é fixo: `PATH=/bin:/sbin:/usr/bin:/usr/sbin`, `HOME=/root` (root)
ou `HOME=/`, e `TERM=linux` se tem terminal.

## Iniciar um serviço (`start_service`)

No filho, nesta ordem; o pai espera o aviso do filho até o exec e, se algo falhar, diz
**qual passo** e o errno, mata o filho e o recolhe:

1. `setsid`; 2. terminal; 3. entrar no cgroup (ainda como root); 4. `nofile`;
5. limite máximo de permissões (`bounding`) reduzido às pedidas; 6. `KEEPCAPS`;
7. `setgroups(0)`; 8. gid; 9. uid; 10. permitted, effective e inheritable = pedidas;
11. ambient = pedidas (é isso que atravessa o exec de um programa sem permissões no
arquivo); 12. `no_new_privs`; 13. entrada/saída; 14. fecha todo descritor de 3 em
diante; 15. `execve`.

Serviço root pula os passos 5 a 12.

Protocolo do cano de aviso: o filho escreve "vou dar o exec" logo antes do `execve`; se
o exec falhar escreve o erro. Fim do cano depois do aviso = exec feito. Fim do cano
**sem** aviso = o filho morreu antes (sinal, seccomp) e conta como falha (`EPROTO`).
Sem essa regra, morrer antes do exec parecia sucesso (defeito achado nos testes).

## Árvore de cgroup (`cgtree_prepare`)

```
<cgroot>/                 liga memory, cpu e pids
<cgroot>/fso/             entregue ao uid do spawnd; liga os mesmos controladores
<cgroot>/fso/spawnd       onde o próprio spawnd vive
<cgroot>/fso/app-<uid>    criados pelo spawnd, um por app
```

**Defeito achado no desenho anterior [F, kernel.org, cgroup-v2, "Delegation
Containment"]:** quem não é root só move um processo de um cgroup para outro se puder
escrever no `cgroup.procs` do **ancestral comum** dos dois. Com o `spawnd` no cgroup
raiz o ancestral comum seria o raiz, que é de root, e **todo spawn de app falharia com
EACCES** (código 3). Por isso o `spawnd` mora em `fso/spawnd`, e o argumento
`cgroup_base` dele é `<cgroot>/fso`. Ele vive numa pasta-folha porque um cgroup com
processo não pode ligar controladores nos filhos ("No Internal Process Constraint").
Os arquivos `memory.max` etc. de `fso/` continuam de root: o `spawnd` não afrouxa o
limite do pai, mas os dos filhos que ele cria ficam com o dono do pai e ele os escreve.

Dois serviços com o mesmo `delegate` só são aceitos se tiverem o mesmo uid; o segundo
ganha a sua folha. Outro uid é recusado (não se toma a pasta de volta).

Provado no QEMU (ver "Prova no QEMU").

## Build

`tools/build.sh`, passo Init: compila `system/init` com `aarch64-linux-gnu-g++ -static -s`
(objetos em `output/init-build`) e copia para `ramdisk/init`. O passo Spawnd
(`BUILD_SPAWND`, padrão ligado) compila o `spawnd` do mesmo jeito e o passo Rootfs o
instala em `/system/spawnd/spawnd`. O `splash.h` vem de `tools/` (passo Splash). Os
comandos foram provados aqui com `g++ -static` nativo; o cross-compilador aarch64 só o
Debian do Root prova [?]. `ramdisk/init` continua sendo o binário antigo até o Root
recompilar.

`tools/rootfs-noroot.sh` (o rootfs sem root, usado no Termux/proot) também instala
`output/spawnd-build/spawnd` em `/system/spawnd/spawnd`; sem o binário avisa e o init
pula o `spawnd`.

Provar no QEMU: `tools/build.sh` (Init, Spawnd, ramdisk), `tools/rootfs-noroot.sh`,
`tools/run-cli.sh`. No console aparecem as linhas `init: ...` (também em `dmesg`).

## Testes

`make test` em `system/init` (também compila o `init`): `test_services`, `test_cgtree`,
`test_start`, `test_supervisor`, `test_splash_draw`, `test_prepare`, `test_tables` (inclui
os `etc/uids` e `etc/services` reais do repositório) e `test_loop` (supervisor com
processos de verdade e relógio falso). Como root: 242 `ok` (227 sem root); sem root, os testes de uid e
permissões e o de cgroup real aparecem como `pulado`. O teste de uid confere
permitted = effective = inheritable = ambient = bounding = só as pedidas, grupos extras do
pai não herdados e nenhum descritor vazando. Arquivos temporários vão em `$TMPDIR` (o
Termux não tem `/tmp`).

## Ainda em aberto

- No QEMU: spawn de app de verdade, tela com o `dds` como uid 1000 (com janela gráfica),
  `no_new_privs` depois de largar o bounding num app [?].
- Desligar/reiniciar o aparelho (o `init` ainda não trata `reboot`).
- Reler `etc/services` com o sistema rodando; executável que aparece depois do boot.
- O que acontece quando só o `appsd` cai e volta com o `spawnd` e os apps vivos.

## Disco de dados (FSOS-008)

Antes de trocar a raiz, o `init` olha `/sys/block/vd*/serial`: o disco com serial `fsdata` é o de dados e o
primeiro dos outros é o do sistema (o nome `vda`/`vdb` não vale: com dois discos a ordem se inverte). Depois da
troca e antes dos serviços (`system/init/datadisk.h`):

- **sem disco de dados:** `/data` continua no disco do sistema;
- **em branco** (primeiro 1 MiB zerado e sem superbloco reserva ext): formata com `/system/e2fs/mke2fs` (ext4,
  blocos de 4 KiB) e monta em `/data` (`nosuid,nodev`);
- **usado:** só monta;
- **não leu, não formatou ou não montou:** não formata nem repara. `/data` vira um tmpfs de 16 MB com a marca
  `/data/.disk-error`, o `installd` recusa instalar e o console diz "DISCO DE DADOS COM ERRO". Aviso na tela:
  ainda não existe.

Em todos os casos o `init` cria `/data/<id>` (0700, do uid do app) para cada app do sistema.
