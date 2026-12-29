# FSOS-006 — Handoff

**Estado:** IN_PROGRESS (patch 0153, base `b533e02`). Etapas 1 e 2 feitas; 3 e 4 não começaram.

**Feito:** `Window.hpp` sobre o `DdsClient`; `render.c` em BGRA pré-multiplicado; `DDSClient.hpp` removido;
`system/framework/cpp/Makefile` e `tests/`.

**Testes (x86_64, SELF):** `make -C system/framework/cpp test` (canvas e janela contra o DDS em processo; os 46
`*CAPI.cpp` compilam), também com ASan e UBSan. Aviso antigo de `-Wformat-truncation` em `TextClock.hpp`.
**NOT RUN:** aarch64, QEMU, aparelho, `tools/build.sh`. Troca de tamanho da janela sem teste.

**Próxima ação:** etapa 3: gerar `libfoss.so` ARM64 (framework, render e cliente DDS, com libpng) em
`/system/framework/`, e tirar `cpp/build/` do Git. Depois a etapa 4 (o campo de texto ainda não existe).

**Recomendação do projeto:** R-009.
