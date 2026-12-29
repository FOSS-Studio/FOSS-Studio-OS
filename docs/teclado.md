# Teclado na tela

Serviço `system/teclado`, uid 1008, janela na faixa 400. Decisão: `CTX/DECISIONS/ADR-0003-teclado-na-tela.md`.

## Como funciona

1. O app manda `TEXT_FOCUS(janela, 1)` quando um campo de texto ganha foco (`DdsClient::text_focus`).
2. O DDS escolhe o campo na frente (a janela do último toque, ou a de cima dos apps) e manda `TEXT_SHOW(1)` ao teclado.
3. O teclado abre a janela embaixo. O DDS manda `KEYBOARD(janela, altura)` ao app (`keyboard_height`).
4. Cada tecla vale ao soltar e vira `TEXT_INPUT(codepoint)`; o DDS entrega `TEXT(janela, codepoint)` só ao campo da
   frente. No app chega por `take_input` com `text = true`. Apagar é 8, enter é 10.
5. Sem campo na frente (saiu do foco, app foi para o fundo ou fechou), o teclado destrói a janela.

Tocar no teclado não muda o foco. Só o uid 1008 pode mandar `TEXT_INPUT`.

## Teclas

Letras (com `ç`), shift de uma letra, apagar, enter, espaço, vírgula, ponto e uma página de números e símbolos.
Cores provisórias; o desenho final é do proprietário.

## Falta

- Acentos ao segurar a letra (etapa 4). Apagar repetido ao segurar.
- Campo de texto reutilizável no kit (etapa 3). O campo do `demoapp` é só para prova.
- Teclado físico continua mandando `KEY`, não `TEXT`.

## Prova

`make -C system/teclado test` (teclas e ponta a ponta com o DDS). No sistema: abrir um app de demonstração e
tocar no campo perto do topo.
