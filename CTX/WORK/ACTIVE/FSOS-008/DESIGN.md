# FSOS-008 — Desenho

**Estado:** APROVADO pelo proprietário (30/12). Base lida: `a5d6458`.

## Discos
- O app e o `osb.py` ligam um segundo virtio-blk com `serial=fsdata` (`data.qcow2`, 2 GB virtuais).
- O `init` reconhece o disco de dados pelo serial; o do sistema é o `vd*` sem ele. Não depender de `vda`/`vdb`.
  Hoje `system/init/boot.cpp` usa `/dev/vda` fixo.
- Sem disco `fsdata`: `/data` fica no disco do sistema, como hoje (aparelhos e apps emuladores antigos).

## Primeiro boot e disco com erro
- Em branco: primeiro 1 MiB zerado **e** sem superbloco reserva ext nos blocos 32768, 98304, 163840, 229376 e
  294912. Só então formata. Formatação interrompida conta como erro, não como branco.
- Não montou: não formata nem repara sozinho. `/data` vira tmpfs, o `installd` recusa instalar e a tela avisa.
  A pessoa usa "Apagar dados" no app. Desenho do aviso: do proprietário.

## Apps
- Sistema: `/system/apps/<id>`, com registro próprio em `/system/data/system`. Uids 10000 a 10999.
- Pessoa: `/data/apps/<id>`, registro em `/data/system`. Uids a partir de 11000 (`kFirstUid` em
  `sdk/app/lib/registry.h`; os testes que esperam 10000 mudam junto).
- `/apps` vira um link para `/data/apps`. Um bind mount não serve: o instalador faz `rename` de
  `/data/system/staging` para `/apps`, que falharia com `EXDEV`.
- `spawnd` e `appsd` passam a ler os dois registros; o `init` cria `/data/<id>` dos apps de sistema (mudado na etapa
  2: tem de existir antes de o launcher abrir).

## Pacote e app emulador
- `os.json` ganha `data: 1` (liga o disco) e `build` (número de commits, para o aviso de versão antiga). Leitores
  atuais ignoram chaves desconhecidas (`check_manifest`, `Manifest.parse`).
- "Atualizar sistema": aparelho desligado; recria `disk.qcow2` sobre o sistema novo e troca `base`; não toca em
  `data.qcow2`. "Apagar dados": remove `data.qcow2`, com confirmação.
- Aparelho sem `data.qcow2` não mostra as duas ações (UD-09): os dados dele estão no disco do sistema.

## Formatador (decidido, 30/12)
O BusyBox continua. A imagem ganha o `mke2fs` do e2fsprogs e o disco de dados é ext4 (ADR-0007, F-022).

## Etapas (um patch cada)
1. Apps de sistema separados (patch 0169). Veio antes do disco: um `/data` vazio montado por cima esconderia o
   registro do launcher, que estava em `/data/system`.
2. `init`: achar, formatar e montar o disco; `mke2fs` na imagem; `init` cria `/data/<id>` dos apps de sistema (patch 0171).
3. `osb.py` e app Android.

## Testes
Branco, corrompido, sem disco, pacote antigo; instalar app, gravar dado, trocar o sistema e conferir os dois.
