# Uids do sistema (rascunho 0.1, 30/11/2026)

Marcas: [D] decidido pelo Root · [P] proposta · [?] não conferido · [F] feito e testado.

O `dds` identifica o dono de cada janela pelo uid do socket (`SO_PEERCRED`): cota
de memória, limite de janelas, limite de conexões e faixa de empilhamento são
por uid. Por isso cada app tem um uid próprio e cada serviço de sistema tem um
uid fixo.

## Faixas [D]

| uid | uso |
|---|---|
| 0 | root (`init`; o console de emergência também) |
| 1000 a 1999 | serviços de sistema, um uid fixo por programa |
| 2000 a 9999 | reservado, sem uso |
| 10000 a 10999 | apps do sistema (registro em `/system/data/system`; `docs/installd.md`) |
| 11000 a 19999 | apps da pessoa (dados pelo registro de apps; não entram na tabela) |

Quem tem uid abaixo de 10000 conta como sistema no `dds`.

## Tabela dos serviços [D]

Fica em `etc/uids` (`nome uid`, um por linha, `#` comenta). Os números são fixos:
nunca renumerar.

| uid | processo |
|---|---|
| 0 | `init` |
| 1000 | `dds` |
| 1001 | `inputd` |
| 1002 | `appsd` |
| 1003 | `installd` |
| 1004 | `installd-child` (filho sem privilégio do `installd`) |
| 1005 | `othinstalld` |
| 1006 | `notifd` |
| 1007 | `systemui` |
| 1008 | `teclado` (de sistema: desenha acima dos apps) |
| 1009 | `configuracoes` (de sistema, decisão do Root) |
| 1010 | `spawnd` (cria os processos dos apps; sem root, só `CAP_SETUID` e `CAP_SETGID`, decisão do Root em 03/12) |

O launcher é um app comum [D]: uid de 10000 a 19999, faixa 300, aparece quando é
o primeiro plano. Fica em aberto a faixa 200 ("início") do `protocolo-dds.md`,
que o launcher não usa.

## Leitor da tabela [F]

`system/dds/uidtab.h` e `uidtab.cpp`: `uid_table_load`, `uid_table_parse` e
`uid_table_get`. Só aceita uid 0 e 1000 a 1999, nomes `[a-z][a-z0-9_-]{0,30}`,
sem repetir nome nem uid, até 64 entradas e 8192 bytes. Quem monta o daemon do
`dds` deve ler a tabela e passar o uid de `appsd` para `Server::listen_ctl`. O
padrão do código (`kDefaultAppsdUid`) é 1002, igual à tabela, e um teste confere
que os dois batem.

## De onde veio o modelo (conferido em 30/11)

- Android [conferido, `android_filesystem_config.h`]: uid fixo por serviço
  (`system` 1000, telefonia 1001, gráficos 1003, entrada 1004), com o aviso "DO
  NOT EVER RENUMBER"; apps de 10000 a 19999. A documentação diz que cada app
  recebe um uid próprio. O uid 1001 do Android é a telefonia, e por isso o
  palpite antigo de 1001 para o `appsd` foi trocado.
- iOS [conferido, OWASP MSTG]: todos os apps de terceiros rodam sob o mesmo
  usuário (`mobile`); o isolamento vem do sandbox e do container de cada app. O
  uid não identifica o app. O projeto segue o modelo do Android.
- Não conferido [?]: se o app Configurações do Android roda com uid de sistema;
  outras faixas do Android (apps isolados, vários usuários).

## Quem usa a tabela no boot

O `init` lê `etc/uids` e `etc/services` (`docs/init.md`): o uid de cada serviço vem do
**nome** em `etc/uids`; um nome que não está na tabela, ou que resolve para 0, é erro
(só a opção `root` dá uid 0). Se a tabela ou o `etc/services` estiver quebrado, o `init`
registra a linha em `/dev/kmsg` e sobe só o console como root.
