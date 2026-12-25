# HANDOFF — FSOS-003

- **Status:** IN_PROGRESS
- **Updated:** 2026-12-24

## Estado confirmado

`tools/qemu-libs.sh` monta a pasta do QEMU; `apk.sh` a recebe em `QEMU_DIR`; o app passa `-L` e `-nic none`.

## Testes

REV-006. NOT RUN: tudo no Termux e no aparelho.

## Problemas

F-013 sem prova no aparelho; F-015 a F-017 abertos. `UNKNOWN`: `dlopen`, caminhos fixos do Termux, páginas de 16 KB.

## Próxima ação exata

Pedir ao proprietário a saída do `qemu-libs.sh` e o que o app mostra em "Ligar" (se falhar, "Compartilhar registro").

## Recomendação do projeto

R-002.
