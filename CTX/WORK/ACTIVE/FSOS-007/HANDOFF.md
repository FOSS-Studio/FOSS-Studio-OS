# FSOS-007 — Handoff (plano)

**Estado:** IN_PROGRESS. E1 feita (patch 0159, base `afcaef9`), mandada pelo proprietário em 29/12 (\"E1\").

## Plano, na ordem; um patch por etapa

- [x] **E1. Base.** Escala em pontos nas medidas internas; `canvas_measure_text`; texto centralizado; bordas
  suaves em retângulo arredondado e círculo (`render.c`); um `Theme.hpp` claro (cores, cantos, espaços);
  `window_scale()`; corrigir o fundo do AlertDialog.
- [x] **E2. Quatro modelos no estilo novo:** Button, Switch, ListView, BottomNavigationBar. O proprietário julga
  no aparelho antes de seguir.
- [ ] **E3. Arrasto** (parcial, 0162): `Window` entrega descer, mover e soltar; ScrollView, HorizontalScrollView e
  ListView rolam. **Falta:** o SeekBar arrastar.
- [x] **E4. Texto** (0163): EditText, SearchView e AutoCompleteTextView com o teclado na tela (ver `system/demoapp` e
  `docs/teclado.md`).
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

**Julgamento da E2:** "melhoraram, mas não tá bonito".

**Fonte (patch 0161, base `627c1dc` + 0160):** o proprietário escolheu a Inter ("ok, inter") e, vendo as fotos de
antes e depois, respondeu "melhorou muito!". Inter normal e semibold, avanço fracionário e kerning no renderer,
reserva DejaVu, tamanhos do tema pelo corpo da letra, topo da vitrine com a Toolbar. Testes (SELF): suíte x86_64,
compilação ARM64, fotos. NOT RUN: QEMU, aparelho. Teclado, launcher e systemui seguem com DejaVu.

**0161 no aparelho:** provado por relato do proprietário ("tá ok, testei").

**Rolagem (patch 0162, base `889bb58`), pedida por ele ("arrastar, rolar"):** ScrollView, HorizontalScrollView e
ListView rolam e deslizam ao soltar; ScrollView e HorizontalScrollView recortam o conteúdo. `View::canScroll` e
`scrollBy`; a Window decide entre toque e arrasto (limite de 8 pontos) sem guardar ponteiro da View. Testes (SELF):
suíte x86_64 com os casos de rolagem, gesto simulado na vitrine em 720x1280, compilação ARM64. NOT RUN: QEMU,
aparelho (inclusive a fluidez; ver F-020). Fora: GridView, ViewPager por arrasto, rolagem aninhada.

**0162 no aparelho:** o proprietário respondeu "ótimo, e agora?"; fluidez não foi descrita.

**Teclado nos campos (patch 0163, base `82ddd32`), pedido por ele:** `TextInput` base de EditText, SearchView e
AutoCompleteTextView; a Window pede o teclado, entrega as letras e sobe a tela se o campo ficar coberto. Mudança: a
busca do SearchView dispara no Enter, não mais no toque. Testes (SELF): suíte x86_64 (UTF-8), vitrine com o binário
real do teclado (digitar, apagar, Enter, tela subindo), ARM64. NOT RUN: QEMU, aparelho. Fora: cursor no meio,
seleção, colar, sugestões.

**0163 no aparelho:** provado por relato do proprietário ("funcionou, perfeito").

**App Ajustes (patch 0164, base `6638c44`), aprovado por ele ("bora"):** lista com busca, Sobre o aparelho (uname,
sysinfo, statvfs, tela) e teste de chaves, que diz não mudar nada. Substitui o demo falso "Ajustes". Testes (SELF):
suíte x86_64, navegação no computador em 720x1280, ARM64. NOT RUN: QEMU, aparelho (inclusive sob o seccomp).

**0164 no aparelho:** provado por relato do proprietário ("funcionou").

**Ajustes, segunda rodada (patch 0165, base `22c9dca`), pedida por ele ("1, 2 e 3"):** título grande, ícones e seções;
telas de Armazenamento e Memória com barra; transição deslizante de 260 ms. Testes (SELF): suíte x86_64, telas e
transição no computador, ARM64. NOT RUN: QEMU, aparelho (inclusive a fluidez da transição).

**0165 no aparelho:** provado por relato do proprietário ("tá funcionando"); fluidez não foi descrita.

**Próxima ação:** nenhuma aprovada. Falta o resto do visual (avisos, painéis, seletores, ImageButton, SeekBar) e a
barra de status (R-008, sem aprovação).

Grupos ainda não mostrados a ele: texto e entrada; avisos e painéis; seletores; visuais e layout.

**Recomendação do projeto:** R-009.

**DatePicker (patch 0179, base `7abaa26`), parte da E5, aprovado por ele ("ok, pode"):** dias por mês e ano, dia da
semana, setas e toque nos dias certos. `getDay` passa a devolver no máximo o último dia do mês; as setas também chamam
o aviso de mudança; ano limitado a 1 a 9999. Grade de 6 semanas: cada linha é 1/8 da altura (antes 1/6), então a
vitrine deu mais altura ao componente. Nenhuma função nova. Testes (SELF): REV-044. Provado no aparelho (31/12, "datepicker ok").

**Modelo no Ajustes (patch 0182, base `6029dad`), aprovado por ele ("ok"):** primeira linha de "Sobre o aparelho".
Também corrige F-028. Testes (SELF): REV-047. NOT RUN: QEMU, aparelho.
