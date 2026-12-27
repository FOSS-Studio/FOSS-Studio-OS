# GL no sistema (ADR-0002, etapa 2)

`tools/gl-bundle.sh` junta o Mesa dos pacotes do Debian e o `system/gltest` em `output/gl`; o `rootfs-noroot.sh`
copia para `/system/gl` quando a pasta existe. Tem carregador e glibc próprios, separados do resto (cerca de
220 MB descompactados, na maior parte o LLVM). Sem `output/gl`, a imagem sai como antes.

No terminal do sistema: `/system/gl/run`. Mostra quem desenhou (`virgl` = GPU pelo QEMU; `llvmpipe` = CPU), o
tempo por quadro e se o pixel saiu certo. `tools/qemu-gl.sh test` roda isso sozinho.

## DDS compondo na GPU

Com `fsos.gl=1` na linha do kernel e `/system/gl/dds` presente, o `dds` troca para a build com `glcomp.cpp`
(GBM + EGL + OpenGL ES 3, dois buffers de tela, uma textura por janela atualizada só onde mudou). Se o GL não
abrir ou falhar, compõe na CPU. A linha do log diz `dds: compondo na GPU: <nome>`; no quadro, `copiar` e `enviar`
ficam 0 e o tempo está todo em `compor`. Sem `fsos.gl=1`, nada muda. No Termux: `tools/qemu-gl.sh test` (GPU) e
`GL=0 tools/qemu-gl.sh test` (CPU).

É um teste, não a forma final: falta decidir como o Mesa entra na imagem (versão fixada, licenças, tamanho)
antes de o DDS depender dele.
