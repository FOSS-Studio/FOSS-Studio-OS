# FSOS-004 — Handoff

**Estado:** VALIDATION (patch 0149, base `c14113c`). Provado pelo proprietário em 29/12 ("teclado tá ok").

**Feito:** mensagens 13, 14 e 112 a 114; `InputRouter::sync_text`; foco que o teclado não rouba; `system/teclado`;
campo de prova no `demoapp` (só nos apps de demonstração); serviço, build e rootfs.

**Testes aqui (x86_64):** suítes de `dds`, `appsd`, `spawnd`, `init`, `inputd`, `installd`, `launcher`, `demoapp`,
`teclado`; `test_osb.py`, `test_selftest.py`, `test_dev.sh`. `dds`, `inputd`, `launcher`, `demoapp` e `teclado`
compilam para aarch64. **NOT RUN:** QEMU, aparelho, `make -C android test`.

**Falta:** acentos, apagar repetido, campo do kit; visual do teclado (proprietário).
