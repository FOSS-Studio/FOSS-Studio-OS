# P-003 — Aproveitar o framework existente como biblioteca do sistema

**Estado:** etapas 1 a 4 APPROVED em 29/12 (ADR-0005, FSOS-006); 5 pendente. Aberta em 29/12. O proprietário disse que o framework é `system/framework/cpp` ("é ele") e
quer que os apps fiquem bonitos. Uma IA tinha proposto um kit novo; ele corrigiu.

**Como está:**

- `system/framework/cpp`: componentes C++ com fachada C; desenho em `system/render/render.c`.
- `DDSClient.hpp` fala o protocolo antigo do DDS; nenhum app atual usa o framework (H-003).
- `cpp/build/` está no Git com objetos e `libcppframework.a` **x86-64** (não rodam no sistema ARM64).
- `tools/build.sh` gera outro `.a`, estático, em `output/`; `rootfs-noroot.sh` não o instala.

**Etapas propostas (IA, não aprovadas):**

1. Trocar `DDSClient.hpp` pelo cliente atual (`system/dds/client.h`).
2. `render.c` em BGRA pré-multiplicado.
3. Gerar `libfoss.so` ARM64 em `/system/framework/`; os apps carregam dela. A imagem tem carregador dinâmico e
   `libstdc++`, mas **carregar uma biblioteca nossa nunca foi testado**.
4. App de prova com título, campo de texto e botão.
5. Visual bonito nos componentes existentes (referência: iOS; claro, sólido). Desenho é do proprietário.

Tirar `cpp/build/` do Git junto (R-010).
