# Componentes no estilo do iOS

**Pedido do proprietário (29/12):** "vamos melhor, design tipo do iOS" e "coloca no ctx o plano, caso eu
interrompa, outra consiga continuar". Tarefa: `WORK/ACTIVE/FSOS-007`.

## Regras que não mudam

- Compatibilidade (ADR-0006): o sentido das funções publicadas não muda. Posição, tamanho e `*_set_text_size`
  definidos pelo app continuam em **pixels**. A escala vale para as medidas **internas** dos componentes; para o
  app converter, acrescentar `window_scale()`.
- Seguir o estilo, sem copiar recursos da Apple: SF Pro e SF Symbols só são licenciados para as plataformas dela.
  A Inter (OFL) foi aprovada pelo proprietário ("ok, inter") e entrou na
  `libcomponents` no patch 0161, com DejaVu de reserva. Lucide segue **proposta**, não aprovada.

## Medidas (pontos; escala = largura da tela / 390)

Texto 17, secundário 15, rótulo de aba 11; toque mínimo 44x44; barra de navegação 44, barra de abas 49.
Fontes: HIG da Apple (developer.apple.com/design/human-interface-guidelines/components),
learnui.design/blog/ios-design-guidelines-templates.html e floow.design/blog/ios-human-interface-guidelines-summary.
Visual clássico (sem vidro translúcido): recomendação, **não confirmada** pelo proprietário.

## Como cada componente funciona hoje (lido no código em `7a175b4`)

Retrato de `7a175b4`, antes das mudanças: a `Window` só entregava **toque** (soltar no mesmo lugar), sem arrasto
nem texto digitado. Desde então há rolagem por arrasto em ScrollView, HorizontalScrollView e ListView (0162) e
texto em EditText, SearchView e AutoCompleteTextView (0163). O SeekBar segue só com toque. A tabela abaixo não foi
refeita.
Todo componente chama o callback de clique da `View`; a coluna diz o que ele faz por conta própria.

| Situação | Componentes |
|---|---|
| Reage ao toque mudando de estado | Accordion, AlertDialog, BottomNavigationBar, BottomSheet, CheckBox, DatePicker, GridView, ListView, NavigationDrawer, NumberPicker, PopupMenu, RadioButton, RatingBar, SeekBar (só toque), Spinner, Switch, TabView, ToggleButton, Toolbar, ViewPager |
| Trata o toque, efeito a conferir | FloatingActionButton, ImageButton, SearchView, SnackbarView, ToastView |
| Precisa de toque ou arrasto e não tem | Chip, TimePicker, ScrollView, HorizontalScrollView, EditText, AutoCompleteTextView |
| Só mostra | Badge, Button (só o callback), CardView, CircleView, Divider, FrameLayout, ImageView, LinearLayout, ProgressBar, Space, StatusBar, TextClock, TextView, Tooltip |

Não testado item a item no aparelho: a tabela vem do código.

## Defeitos conhecidos, com a causa quando lida

- Texto pequeno: tamanhos fixos em pixels dentro dos componentes (ex.: `Button.hpp` 16, `ListView.hpp` 15).
- Texto fora do centro: não há função de medir texto; `render.c` usa o `y` como **topo**, e vários componentes
  passam um valor de linha de base.
- AlertDialog escurece só parte da tela: `fillRect(0, 0, 480, 800)` fixo.
- Ícones emoji viram quadrado: a fonte não tem esses símbolos.
- Cantos e círculos serrilhados: `render.c` não suaviza bordas.

## Faltam no nosso conjunto

Controle segmentado, stepper, indicador de páginas, folha de ações, menu de contexto, medidor. Depois: gráficos,
seletor de cor, visualizador web.
