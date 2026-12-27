# GL no sistema (ADR-0002, etapa 2)

`tools/gl-bundle.sh` junta o Mesa dos pacotes do Debian e o `system/gltest` em `output/gl`; o `rootfs-noroot.sh`
copia para `/system/gl` quando a pasta existe. Tem carregador e glibc próprios, separados do resto (cerca de
220 MB descompactados, na maior parte o LLVM). Sem `output/gl`, a imagem sai como antes.

No terminal do sistema: `/system/gl/run`. Mostra quem desenhou (`virgl` = GPU pelo QEMU; `llvmpipe` = CPU), o
tempo por quadro e se o pixel saiu certo. `tools/qemu-gl.sh test` roda isso sozinho.

É um teste, não a forma final: falta decidir como o Mesa entra na imagem (versão fixada, licenças, tamanho)
antes de o DDS depender dele.
