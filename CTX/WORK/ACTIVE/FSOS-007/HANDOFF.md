# FSOS-007 — Handoff (plano)

**Estado:** IN_PROGRESS. E1 feita (patch 0159, base `afcaef9`), mandada pelo proprietário em 29/12 (\"E1\").

## Plano, na ordem; um patch por etapa

- [x] **E1. Base.** Escala em pontos nas medidas internas; `canvas_measure_text`; texto centralizado; bordas
  suaves em retângulo arredondado e círculo (`render.c`); um `Theme.hpp` claro (cores, cantos, espaços);
  `window_scale()`; corrigir o fundo do AlertDialog.
- [x] **E2. Quatro modelos no estilo novo:** Button, Switch, ListView, BottomNavigationBar. O proprietário julga
  no aparelho antes de seguir.
- [ ] **E3. Arrasto:** `Window` entrega descer, mover e soltar; ScrollView, ListView e SeekBar arrastam.
- [ ] **E4. Texto:** EditText e SearchView com o teclado na tela (ver `system/demoapp` e `docs/teclado.md`).
- [ ] **E5.** Os outros componentes, por página da vitrine.
- [ ] **E6.** Os que faltam (lista na spec).

## Como continuar

1. Ler a spec, `docs/componentes.md` e ADR-0006.
2. Testar: `make -C system/framework/cpp test`. Função nova: `python3 -B tests/abi.py --add` nessa pasta.
3. Ver o resultado: `system/framework/demo/main.c` é a vitrine (11 páginas); `tests/test_demo.cpp` roda o app
   contra um DDS em processo, de cuja tela na memória dá para salvar fotos.
4. Entregar patch para `git am` e atualizar este arquivo, marcando a etapa.

**E1 (patch 0159):** pontos, medida e centralização de texto, bordas suaves, `Theme.hpp`, `window_scale()`, tema claro
nas cores padrão e fundo de AlertDialog e BottomSheet na tela toda. Também: lupa desenhada (a fonte não tem o
símbolo) e DatePicker encolhe para caber na altura dada. Mudam para apps existentes: cores e medidas padrão, TextView
centralizado na altura e os botões do AlertDialog (metades da largura).

**Testes (SELF):** `make -C system/framework/cpp test` (x86_64), compilação ARM64, fotos da vitrine em 720x1280.
NOT RUN: QEMU, aparelho, `.osb`.

**Visto nas fotos, não corrigido:** número do SeekBar fica fora da tela na vitrine (já ficava); ImageButton sem imagem
mostra quadrado.

**E1 no aparelho:** o proprietário respondeu "tá ok" e "bora" à pergunta se tinha visto a vitrine no celular.

**E2 (patch 0160, base `627c1dc`):** Button azul cheio com realce no toque (texto preto/branco conforme o fundo se o
app não definir); Switch com a chave à direita quando há rótulo; ListView em cartão, com `listview_set_header` e
`listview_set_show_chevron` (novas, só acrescentam na `.so.1`) e realce só enquanto o dedo está em cima;
BottomNavigationBar com ícone e rótulo ajustados. `View::showsPress` e a Window guardam o toque.
Testes (SELF): suíte x86_64, compilação ARM64, fotos em 720x1280. NOT RUN: QEMU, aparelho.

**Próxima ação:** o proprietário julgar a E2 no aparelho; só então o resto (CTX/SPECS/componentes-ios.md).

Grupos ainda não mostrados a ele: texto e entrada; avisos e painéis; seletores; visuais e layout.

**Recomendação do projeto:** R-009.
