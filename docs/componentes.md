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

## Falta

Campo de texto com teclado, rolagem por arrasto, suavização de bordas e tema (visual).
