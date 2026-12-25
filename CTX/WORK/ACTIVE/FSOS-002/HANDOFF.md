# HANDOFF — FSOS-002

- **Status:** READY_FOR_VALIDATION
- **Updated:** 2026-12-24

## Estado confirmado

Em `main`: `859f589` (núcleo e testes) e `e329c76` (telas, serviço, `tools/apk.sh`, `docs/apk.md`). O proprietário
rodou `make -C android test` (49 e 36) e gerou o APK no celular. Desenho: `SPECS/app-emulador-telas.md`.

## Parcial / não iniciado

Sem QEMU no APK. App nunca executado em aparelho. O que ficou fora do desenho está em `docs/apk.md`.

## Testes

REV-003. NOT RUN: app em aparelho, CI, CROSS-REVIEW.

## Problemas

F-006, F-007.

## Próxima ação exata

Proprietário instala `fossstudio.apk` e relata cada tela. Como montar: `ENVIRONMENT.md`.

## Recomendação do projeto

R-001.

## Restrições

Sem Gradle nem androidx (`docs/apk.md`, proposta); nenhum botão finge função; mesma linha de QEMU do `osb.py`.
