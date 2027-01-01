# FSOS-008 — Handoff

**Estado:** IN_PROGRESS. Especificação e desenho aprovados em 30/12; formatador decidido (ADR-0007).

## Feito
1. Apps de sistema separados (patches 0169 e 0170). Provado no aparelho em 31/12 (relato): selftest 8 de 8, app
   instalado com uid 11000; launcher, Ajustes e demo abrindo num aparelho novo.
2. Disco de dados no `init` (patch 0171): identificação pelo serial, formatação só de disco em branco, montagem,
   caso de erro, `mke2fs` do e2fsprogs na imagem, pastas dos apps de sistema, `installd` recusa com disco ruim,
   `osb.py --data` e selftest com disco (`docs/init.md`, `docs/emulador.md`).

## Testes do 0171
- x86_64, sem falha: `init`, `installd`, `test_osb.py`, `test_selftest.py`, `test_dev.sh`.
- QEMU no computador (ARM64, kernel 6.6.21 mínimo compilado para o teste, não o do proprietário): selftest com
  disco 10 de 10; sem disco 8 de 8; disco estragado: aviso no console, launcher abre, instalar recusado, imagem do
  disco idêntica depois.
- NOT RUN: aparelho; disco cheio; queda no meio da formatação.

## No aparelho (relato, 31/12)
- 0171: o `init` compilou; o `mke2fs` falhou por cabeçalhos do Termux (F-025, patch 0172). Selftest não rodou.

- 0172 (relato, 31/12): o `mke2fs` compilou; 1ª rodada 5 de 10 (F-026), 2ª rodada **10 de 10**. Etapas 1 e 2
  provadas no QEMU do celular.

## Falta
1. Aviso na tela para disco com erro (UD-07): desenho do proprietário.
2. Etapa 3: app Android (ligar `data.qcow2`, `data` e `build` no `os.json`, "Atualizar sistema", "Apagar dados").
   Até lá o app não liga o disco e nada muda nele.

**Próxima ação:** a etapa 3 espera; o proprietário pediu desempenho primeiro (31/12, R-009).

## Etapa 3 (patch 0183, base `ded818c`), aprovada pelo proprietário (01/01)

Feito: `osb.py` grava `data` e `build`; o app cria o `data.qcow2` no primeiro boot (marca `data.on`), liga com
`serial=fsdata`, atualiza o sistema e apaga os dados; pacote sem `data` é recusado na atualização; Ajustes mede
`/data`. Os botões ficam no cartão do aparelho desligado (a tela de ajustes do aparelho só abre a partir da tela dele
ligado) e também nela. Testes: REV-048.

Falta: prova no aparelho; aviso na tela para disco com erro (UD-07, desenho do proprietário).

01/01: relato "funcionando"; teste de dados após atualizar pulado a pedido. Continua em VALIDATION.
