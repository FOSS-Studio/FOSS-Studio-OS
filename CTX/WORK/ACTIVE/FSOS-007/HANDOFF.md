# FSOS-007 — Handoff (plano)

**Estado:** APPROVED (estilo pedido pelo proprietário em 29/12). Nenhum código desta tarefa foi escrito.

## Plano, na ordem; um patch por etapa

- [ ] **E1. Base.** Escala em pontos nas medidas internas; `canvas_measure_text`; texto centralizado; bordas
  suaves em retângulo arredondado e círculo (`render.c`); um `Theme.hpp` claro (cores, cantos, espaços);
  `window_scale()`; corrigir o fundo do AlertDialog.
- [ ] **E2. Quatro modelos no estilo novo:** Button, Switch, ListView, BottomNavigationBar. O proprietário julga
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

**Próxima ação (antes da E1):** o proprietário quer ver como é cada componente do iOS ("bora ver antes naqueles
sites, como sao cada coisa, cada componente", 29/12). Mostrar **um grupo por vez**, em resposta curta, com imagens,
comparando com o nosso, e esperar. **Não programar a E1 antes de ele mandar.**

- [x] Botões e controles (Button, Switch, segmentado, slider, stepper).
- [ ] Listas, barras e navegação.
- [ ] Texto e entrada; avisos e painéis; seletores; visuais e layout.

Ele também ainda não relatou o que funciona na vitrine no aparelho.

**Recomendação do projeto:** R-009.
