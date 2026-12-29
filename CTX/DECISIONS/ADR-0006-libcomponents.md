# ADR-0006 — libcomponents.so.1 e compatibilidade dos apps

**Estado:** ACCEPTED (proprietário, 29/12: escolheu o nome `libcomponents`, exigiu "mexer no framework nao deve
quebrar apps antigos" e mandou fazer: "bora fazer")

**Decisão:** biblioteca compartilhada em `/system/framework/`; apps usam só a interface em C; na `.so.1` só se
acrescenta; o teste `tests/abi.py` cobra nomes e tipos.

**Consequências, feitas para a decisão funcionar (o proprietário pode reverter):**
- o Landlock do spawnd passa a permitir ler e executar `/system/framework` (antes só `/lib` e `/lib64`);
- `libpng` e `zlib` saem: PNG é lido por `stb_image` vendorizado (`system/render/ORIGEM.txt`), o que deixa a
  biblioteca só com dependências que a imagem já tem.
