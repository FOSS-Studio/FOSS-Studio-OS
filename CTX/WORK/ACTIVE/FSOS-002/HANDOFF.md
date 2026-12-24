# HANDOFF — FSOS-002

- **Status:** READY_FOR_VALIDATION
- **Updated:** 2026-12-24

## Estado confirmado

Patches 0116 (núcleo e testes) e 0117 (telas, serviço, `tools/apk.sh`, `docs/apk.md`) aplicados no repositório
local do proprietário, **não publicados** em `04ffa1f497102f8aa4c1d43767a837019288f62a`. Ele rodou `make -C android test` (49 e 36) e gerou o APK.
Depois de publicados, conferir os SHAs no Git.

## Parcial / não iniciado

Sem QEMU no APK. App nunca executado em aparelho. O que ficou fora do desenho está em `docs/apk.md`.

## Testes

REV-003. NOT RUN: app em aparelho, CI, CROSS-REVIEW.

## Problemas

F-006, F-007.

## Próxima ação exata

Proprietário instala `fossstudio.apk` e relata cada tela. Para montar: `ANDROID_JAR=$HOME/android-34.jar bash
tools/apk.sh`.

## Recomendação do projeto

R-001.

## Restrições

Sem Gradle nem androidx (`docs/apk.md`, proposta); nenhum botão finge função; mesma linha de QEMU do `osb.py`.
