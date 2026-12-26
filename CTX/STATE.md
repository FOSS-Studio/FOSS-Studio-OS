# Estado atual (AS-IS)

O que existe de fato. Conferido em `7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b` (24/12). Detalhes de cada componente estão no documento citado; aqui
não se repete. "Testado aqui" = suíte no computador (REV-001). "No QEMU" = relato do proprietário.

| Componente | O que faz | Testado aqui | No QEMU | Falta / não provado | Documento |
|---|---|---|---|---|---|
| `tools/build.sh`, `rootfs-noroot.sh` | kernel 6.6.21 aarch64, ramdisk, rootfs | parcial (`test_dev.sh`) | sim | R-004 | `docs/emulador.md` |
| `system/init` | sobe e supervisiona os serviços de `etc/services` | sim | sim | desligamento (R-006) | `docs/init.md` |
| `system/dds` | compositor e janelas, DRM/KMS com fbdev de reserva | sim | sim | ver o doc | `docs/protocolo-dds.md`, `compositor.md` |
| `system/inputd` | toque e teclado para o DDS | sim | parcial | toque pelo VNC (R-009) | `docs/inputd.md` |
| `system/appsd` | abre apps, primeiro plano | sim | sim | pressão de memória (R-003) | `docs/appsd.md` |
| `system/spawnd` | cria processos com uid, cgroup, Landlock, seccomp | sim | sim | ver o doc | `docs/appsd.md` |
| `system/installd` | instala e remove `.app` | sim | sim (8/8) | R-012 | `docs/installd.md` |
| `system/launcher`, `demoapp` | tela inicial e app de exemplo | sim | sim | visual (do proprietário) | `docs/launcher.md` |
| `sdk/app` | formato `.app`, assinatura, `keygen`, `pack`, `install` | sim | — | — | `docs/formato-app.md` |
| `tools/osb.py`, `dev.sh`, `selftest.py` | pacote `.osb` e QEMU | sim | sim | — | `docs/emulador.md` |
| `tools/osbview` | tela do QEMU por VNC | sim | tela sim, toque não provado | R-009 | `docs/emulador.md` |
| `android/`, `tools/apk.sh`, `qemu-libs.sh` | app emulador com o QEMU dentro do APK | sim (núcleo e script) | liga até o launcher no celular, com toque (relato, `f0395d5`) | FSOS-002, F-011, R-002 | `docs/apk.md`, `SPECS/app-emulador-telas.md` |

**Não existe no código:** `systemui`, `notifd`, `othinstalld`, `configuracoes`, teclado na tela, rede, áudio,
`userdata.img`, verificador de PIN, licença.
