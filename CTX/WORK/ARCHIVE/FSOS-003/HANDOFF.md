# HANDOFF — FSOS-003

- **Status:** DONE
- **Updated:** 2026-12-24

## Estado confirmado

O app liga o sistema no celular (relato do proprietário, 24/12, `f0395d5`: boot até o launcher em uns 16 s, toque funcionando). `tools/qemu-libs.sh` monta a pasta do QEMU; `apk.sh` a recebe em
`QEMU_DIR`.

## Testes

REV-006 no computador; no aparelho, o relato acima. NOT RUN: celular sem Termux (`INFERRED` que funciona: o app não
alcança os arquivos do Termux), aparelho com páginas de 16 KB, CROSS-REVIEW.

## Problemas

F-015 a F-017 ficaram abertos nesta tarefa e foram resolvidos depois (`12da217`, `REVIEWS.md`). Não distribuir o APK sem resolver R-002.

## Próxima ação exata

Nenhuma nesta tarefa.

## Recomendação do projeto

R-002.
