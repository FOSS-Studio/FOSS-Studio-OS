# FSOS-002 — App Android do emulador

- **Status:** VALIDATION
- **Created:** 2026-12-24
- **Requested by:** proprietário ("ótimo, pode fazer o app android"), depois de aprovar o desenho das telas
- **Base commit:** `e8588b3` (antes da CTX)

## Escopo

App em `android/` seguindo as telas aprovadas; começar importando um `.osb` local. Fora: baixar o sistema, visual
do launcher. O QEMU no APK é o passo seguinte, **ainda não aprovado** (R-001).

## Critérios de aceitação

Instala no celular; percorre começar, checagem, importar, criar aparelho; as telas batem com o desenho aprovado.
