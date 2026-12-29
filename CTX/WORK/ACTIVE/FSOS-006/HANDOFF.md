# FSOS-006 — Handoff

**Estado:** VALIDATION (patch 0154, base `34b1e1a`). Etapas 1 a 3 feitas; da etapa 4 há um app de prova com botão,
sem título nem campo de texto.

**Feito:** `libcomponents.so.1` (ADR-0006), `WindowCAPI`, cabeçalhos legíveis por C, `system/framework/demo`,
instalação na imagem, Landlock, `cpp/build/` fora do Git. `docs/componentes.md`.

**Testes (SELF):** `make -C system/framework/cpp test` (x86_64); app de prova ARM64 no `qemu-aarch64` com o
carregador e as bibliotecas de `lib/` e `lib64/`, contra o DDS em processo: passou; chamadas de sistema dentro do
filtro (por comparação dos nomes). `tools/rootfs-noroot.sh` montou a imagem com a biblioteca e o app.
`system/spawnd` passou. **NOT RUN:** QEMU do sistema, aparelho, `tools/build.sh` inteiro, Landlock real com o app.

**Próxima ação:** o proprietário gera o `.osb`, abre o app "Componentes", toca no botão e usa Voltar. Se passar:
título e campo de texto (teclado) na interface.

**Recomendação do projeto:** R-009.
