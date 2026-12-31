# ADR-0007 — Disco de dados em ext4, formatado pelo `mke2fs` do e2fsprogs

**Estado:** ACEITO pelo proprietário (30/12: "ok, fechamos, busybox e mke2fs"). Ainda não implementado.

## Contexto
O `mke2fs` da imagem é o do BusyBox e, mesmo com `-j`, cria um sistema de arquivos sem journal (F-022).

## Decisão
Manter o BusyBox para o resto e levar na imagem o `mke2fs` do e2fsprogs, só para formatar o disco de dados em ext4.

## Alternativas
toybox no lugar do BusyBox; f2fs; modelo ext4 vazio gerado no build.

## Consequências
Dependência nova (e2fsprogs, GPLv2, como o BusyBox): versão fixada e origem registrada na etapa 2 da FSOS-008.
