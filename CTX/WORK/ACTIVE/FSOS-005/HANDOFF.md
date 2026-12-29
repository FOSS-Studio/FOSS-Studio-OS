# FSOS-005 — Handoff

**Estado:** VALIDATION (patch 0150, base `dcb9c30`). Provado pelo proprietário em 29/12 ("ta funcionando"; itens não conferidos um a um).

**Feito:** `system/systemui`, `NAV_BACK`, faixa reservada, `OPEN` 0, Voltar no `demoapp`, serviço, build e rootfs.

**Testes (x86_64):** suítes C++ de `dds`, `appsd`, `spawnd`, `init`, `inputd`, `installd`, `launcher`, `demoapp`,
`teclado`, `systemui`; `dds` e `systemui` compilam para aarch64. **NOT RUN:** QEMU, aparelho.
