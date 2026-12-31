# FSOS-008 — Handoff

**Estado:** IN_PROGRESS. Especificação e desenho aprovados em 30/12; formatador decidido (ADR-0007).

## Feito: etapa 1, apps de sistema separados (patch 0169)
- `/system/apps` + `/system/data/system` (uids 10000 a 10999); `/data/apps` + `/data/system` (uids a partir de 11000);
  `/apps` é link para `/data/apps`.
- `install` recusa id de app do sistema; `spawnd` e `appsd` leem os dois registros; `rootfs-noroot.sh` instala
  launcher, Ajustes e demos como apps do sistema. Ajustes entra sempre (uid 10002), não só com os demos.

## Testes
- x86_64, sem falha: `sdk/app`, `spawnd`, `appsd`, `installd`, `init`, `launcher`, `demoapp`, `systemui`, `teclado`,
  `dds`, `framework/cpp`, `test_osb.py`, `test_selftest.py`, `test_dev.sh`.
- `rootfs-noroot.sh` rodado com executáveis de mentira; árvore da imagem conferida com `debugfs`.
- NOT RUN: compilação da imagem, QEMU, aparelho.

## No aparelho (relato, 31/12)
- 0169: `tools/dev.sh test` 8 de 8, mas o app instalado veio com uid 10000: `installd` velho (F-023, patch 0170).
- A provar com o 0170: selftest com uid 11000 ou maior; launcher, Ajustes e um demo abrindo num aparelho novo.

## Falta
1. Provar no aparelho: launcher abre, demos e Ajustes abrem.
2. Etapa 2: `init` acha, formata e monta o disco (`DESIGN.md`); compilar o `mke2fs` do e2fsprogs; `installd` cria
   `/data/<id>` dos apps de sistema (hoje vêm da imagem, e um disco novo não os teria).
3. Etapa 3: `osb.py` e app Android.

**Próxima ação:** o proprietário provar a etapa 1 no aparelho; depois, a etapa 2.
