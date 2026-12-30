# libcomponents: a interface dos apps

`/system/framework/libcomponents.so.1`, com os componentes, o desenho e o cliente do DDS. Decisão: ADR-0006.

## Para escrever um app (C ou C++)

Inclua `components.h` e ligue com a biblioteca, com `-Wl,-rpath,/system/framework`. Exemplo completo:
`system/framework/demo/main.c`. A janela está em `WindowCAPI.hpp`; cada componente, no seu `*CAPI.hpp`.
Não chame `window_destroy` de dentro de um callback.

## Não quebrar apps antigos

- O app só usa a interface em C. As classes C++ não são exportadas e podem mudar.
- Na `.so.1` só se acrescenta. Função nova: `python3 -B tests/abi.py --add` e commit de `abi-1.txt` e
  `components.map`. Remover ou mudar tipos é `.so.2`, e a `.so.1` continua na imagem.
- `make test` falha se um protótipo sumir ou mudar. Ele **não** vê mudança de comportamento, e ainda não roda
  um app antigo guardado contra a biblioteca nova.

## Testes

`make -C system/framework/cpp test`

## Visual e escala

Fonte Inter normal e semibold (`system/fonts`, licença SIL OFL em `Inter-LICENSE.txt`), com a DejaVu de reserva
para símbolos. Tema claro em `Theme.hpp`; bordas suaves em `system/render`. As medidas internas são em pontos (largura da tela / 390);
posição, tamanho e `*_set_text_size` do app seguem em pixels. `window_scale()` converte. `listview_set_header` e `listview_set_show_chevron` dão o título de seção e a seta. Crie as Views depois de
`window_connect`: antes dele a escala é 1.

## Rolagem

`ScrollView`, `HorizontalScrollView` e `ListView` rolam com o dedo e deslizam ao soltar; arrastar não clica.

## Texto

`EditText`, `SearchView` e `AutoCompleteTextView` abrem o teclado ao tocar; tocar fora, Voltar ou Enter fecham. A tela
sobe se o teclado cobrir o campo. `edittext_set_on_change_callback` e `edittext_set_on_submit_callback` avisam o app; a
busca do `SearchView` dispara no Enter.

## Ajustes

`system/ajustes/main.c` é o primeiro app sobre a interface pública (entra no rootfs com os apps de demonstração).
`listview_add_item_value`, `listview_add_item_icon`, `progressbar_set_show_percent` e
`searchview_set_on_change_callback` foram acrescentadas para ele.

## Falta

Sugestões no AutoCompleteTextView e cursor no meio do texto; rolagem no GridView e troca de página por arrasto no ViewPager.
