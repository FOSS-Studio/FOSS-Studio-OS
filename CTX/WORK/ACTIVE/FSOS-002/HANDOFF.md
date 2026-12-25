# HANDOFF — FSOS-002

- **Status:** READY_FOR_VALIDATION
- **Updated:** 2026-12-24

## Estado confirmado

Em `main`: `859f589` (núcleo e testes) e `e329c76` (telas, serviço, `tools/apk.sh`, `docs/apk.md`). O proprietário
rodou `make -C android test` (49 e 36) e gerou o APK no celular. Desenho: `SPECS/app-emulador-telas.md`.

## Primeira execução no celular (24/12, relato)

O proprietário instalou o APK e recebeu "Este APK ainda não traz o QEMU". `INFERRED`: a importação do `.osb` e a
criação do aparelho funcionaram, porque o erro só aparece depois delas. Não houve relato sobre a aparência das
telas, outros botões, ajustes ou a tela de aparelhos.

## Parcial / não iniciado

Sem QEMU no APK. O que ficou fora do desenho está em `docs/apk.md`.

## Testes

REV-003. NOT RUN: conferência tela a tela no aparelho, CI, CROSS-REVIEW.

## Problemas

F-006, F-007.

## Próxima ação exata

Pedir ao proprietário o relato (ou prints) de cada tela (o R-001 virou a FSOS-003). Achados da REV-005: F-011, F-014, F-018, F-019. Como montar: `ENVIRONMENT.md`.

## Recomendação do projeto

R-001.

## Restrições

Sem Gradle nem androidx (`docs/apk.md`, proposta); nenhum botão finge função; mesma linha de QEMU do `osb.py`.
