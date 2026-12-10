# init (`system/init/`)

O `init` é o PID 1. Este documento cobre a parte já escrita (patch 0041: a biblioteca
de serviços). O supervisor, a sequência de boot e o `main` vêm no patch seguinte.

## Estado

| Parte | Arquivos | Estado |
|---|---|---|
| Tabela de serviços (`etc/services`) | `services.*` | feito, testado |
| Arquivos do init (interface para testes) | `initfs.*` | feito |
| Árvore de cgroup entregue ao `spawnd` | `cgtree.*` | feito, testado com `InitFs` falso; a prova com kernel real fica para o QEMU [?] |
| Iniciar um serviço | `start.*` | feito, testado como root (uid, permissões) |
| Supervisor, boot, splash, `main`, `build.sh` | — | próximo patch |

## `etc/services`

Uma linha por serviço: `nome [opção ...] -- /executável [argumentos ...]`. `#` começa
comentário. Máximo de 16 serviços, 8 argumentos (com o executável), arquivo de até 8192
bytes. Qualquer erro recusa o arquivo inteiro e diz o número da linha.

| Opção | Efeito |
|---|---|
| `root` | roda como root (uid 0). Não vale junto com `caps` nem `delegate` |
| `caps=setuid,setgid,kill` | permissões que o serviço mantém (as outras somem do limite máximo). Hoje só essas três |
| `nofile=N` | limite de arquivos abertos, 1 a 1048576 |
| `delegate=nome` | o serviço vive em `<cgroot>/<nome>/<serviço>` (ver abaixo) |
| `dev=/dev/a,/dev/b` | até 4 dispositivos que o init entrega ao uid do serviço |
| `tty=/dev/x` | terminal do serviço (entrada, saída e terminal de controle) |

Sem `root`, o uid e o gid vêm de `etc/uids` pelo nome do serviço; nome ausente é erro, e
nome que resolve para 0 também.

## Iniciar um serviço (`start_service`)

No filho, nesta ordem; o pai espera o aviso do filho até o exec e, se algo falhar, diz
**qual passo** e o errno, mata o filho e o recolhe:

1. `setsid`; 2. terminal; 3. entrar no cgroup (ainda como root); 4. `nofile`;
5. limite máximo de permissões (`bounding`) reduzido às pedidas; 6. `KEEPCAPS`;
7. `setgroups(0)`; 8. gid; 9. uid; 10. permitted, effective e inheritable = pedidas;
11. ambient = pedidas (é isso que atravessa o exec de um programa sem permissões no
arquivo); 12. `no_new_privs`; 13. entrada/saída; 14. fecha todo descritor de 3 em
diante; 15. `execve` com `PATH=/bin:/sbin`.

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

Continua [?] até o QEMU: nenhum teste aqui roda com kernel do OS.

## Testes

`make test` em `system/init`: `test_services` (71), `test_cgtree` (29), `test_start`
(35 como root; sem root os testes de uid e permissões e o de cgroup real aparecem como
`pulado`). O teste de uid e permissões confere permitted = effective = inheritable =
ambient = bounding = só as pedidas, grupos extras do pai não herdados e nenhum
descritor vazando.
