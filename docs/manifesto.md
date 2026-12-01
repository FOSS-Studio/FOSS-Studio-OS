# Manifesto do .app, rascunho 0.2

Texto dentro do pacote que diz quem é o app. A assinatura cobre este
texto. Só existe uma forma válida de escrever cada manifesto: o
instalador recusa qualquer outra. [D]

## Bytes [D]

- UTF-8, quebra de linha só `\n`, com `\n` no fim do arquivo
- sem comentários, sem espaços sobrando, sem linhas em branco extras
- tamanho máximo: 16 KiB
- [P] exatamente uma linha em branco antes de cada `[seção]`, nenhuma
  em outro lugar

## Chaves (ordem fixa) [D]

    format = 1
    id = "br.exemplo.app"
    name = "Calculator"
    version = "1.0.0"
    architecture = "aarch64"
    type = "app"
    api_min = 1
    api_target = 1
    category = "tools"
    executable = "bin/calc"
    icon = "icon.png"
    license = "GPL-2.0-only"

- `icon` é opcional; se existir, fica no lugar acima
- `api_target` >= `api_min`
- `api_min`: o app roda em qualquer sistema com esta versão ou maior
- texto entre aspas duplas, números sem aspas, `chave = valor`
- chave fora de ordem, desconhecida ou repetida: recusado
- `category`: `games`, `tools`, `media`, `communication`,
  `productivity`, `other`

## Seções (ordem fixa, todas opcionais) [D]

1. `[name]`: nome por idioma, ex. `pt-BR = "Calculadora"`. O `name` de
   cima é o padrão e obrigatório.
2. `[permission]`: só o nome, uma por linha, sem repetidas, na ordem:
   network, files.images, files.videos, files.audio, files.documents,
   files.downloads, notifications, background.audio, background.transfer,
   files.all, install. `background.audio` e `background.transfer` são os
   tipos de trabalho em segundo plano da v1 [D]; o nome `background`
   sozinho não existe mais.
   O `app pack` ordena sozinho.
3. `[action.*]`: cada ação que o app atende. [P] ordem: home, open, send.
   `home` não leva `types`.

        [action.open]
        types = ["audio/*", "image/png"]

## Tipos MIME [D]

- `grupo/tipo` em minúsculas; sem parâmetros (`; charset=...`)
- curinga só como `grupo/*`; `*/*` fica de fora
- sempre em lista (`["image/png"]`), ordem alfabética, sem repetidos
- `image/*` e `image/png` juntos na mesma lista: recusado (redundante)

## Licença [D]

`license` é obrigatório, um identificador só (sem expressões), de uma
lista fechada: 0BSD, AGPL-3.0-only, AGPL-3.0-or-later, Apache-2.0,
BSD-2-Clause, BSD-3-Clause, CC0-1.0, GPL-2.0-only, GPL-2.0-or-later,
GPL-3.0-only, GPL-3.0-or-later, ISC, LGPL-2.1-only, LGPL-2.1-or-later,
LGPL-3.0-only, LGPL-3.0-or-later, MIT, MPL-2.0, Unlicense, proprietary.
Identificadores SPDX conferidos de memória [?]. O instalador mostra a
licença ao usuário; `proprietary` é aceito.

## Caminho de executable e icon [D]

Subpastas permitidas; nunca começa com `/`, nunca tem `.` ou `..` como
parte, nunca tem `//` nem termina em `/`; só a-z, 0-9, `.`, `-`, `_`,
`/`; até 128 bytes.

## id [D]

2 ou mais partes separadas por `.`; cada parte começa com letra
minúscula, depois a-z, 0-9, `_` (sem `-`); 3 a 64 bytes.

## version [D]

`N.N.N`, só dígitos, sem zero à esquerda, cada número de 0 a 2026810
(32 bits), sem sufixos, até 23 bytes.

## Fora do v1 [D]

`[component]`, `*/*`, permissão "essencial".

## name e idiomas [D]

`name` e cada valor de `[name]`: 1 a 32 caracteres UTF-8, sem controle,
sem espaço nas pontas, sem espaço duplo, sem `"` nem `\`.
Tags de `[name]`: só `ll-RR` (ex. `pt-BR`), ordem alfabética, sem
repetidas, até 16 idiomas.

## Limites [D]

- ações: até 3 (`home`, `open`, `send`), sem repetidas
- `types` por ação: até 32 itens, cada um até 64 bytes
- permissões: as 11 da lista, sem repetidas
- manifesto inteiro: 16 KiB
