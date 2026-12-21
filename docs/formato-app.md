# Formato do pacote .app, rascunho 0.3

Contêiner de um app: manifesto (docs/manifesto.md), índice, dados e
uma assinatura. Só existe uma forma válida de empacotar um mesmo
conteúdo: o leitor recusa qualquer outra. [D]

Tudo *little-endian*. Hash: SHA-256. Assinatura: Ed25519 padrão (SHA-512).

## Ordem das regiões [D]

Sem buracos entre elas; o leitor confere cada offset contra o fim da
região anterior.

    [Cabeçalho 64]  [Manifesto]  [Índice]  [Dados]  [Assinatura 96]  [Rodapé 64]

## Cabeçalho (64 bytes, offset 0) [D]

| Off | Tam | Campo |
|---|---|---|
| 0  | 8 | magia `FSOAPPKG` |
| 8  | 4 | versão do contêiner (1) |
| 12 | 4 | flags (0; qualquer bit ligado é recusado) |
| 16 | 8 | tamanho total do arquivo |
| 24 | 8 | offset do manifesto (sempre 64) |
| 32 | 4 | tamanho do manifesto (<= 16 KiB) |
| 36 | 4 | tamanho do índice |
| 40 | 8 | offset do índice (= 64 + tamanho do manifesto) |
| 48 | 8 | offset dos dados (= offset do índice + tamanho do índice) |
| 56 | 8 | reservado (zeros; recusado se diferente) |

## Índice [D]

Quatro partes, nesta ordem, sem buracos. Tamanho do índice =
16 + 48 * arquivos + 48 * chunks + tamanho do bloco de nomes.

### Cabeçalho do índice (16 bytes)

| Off | Tam | Campo |
|---|---|---|
| 0 | 4 | número de entradas de arquivo |
| 4 | 4 | número de chunks |
| 8 | 8 | tamanho do bloco de nomes |

### Tabela de arquivos (48 bytes por entrada)

| Off | Tam | Campo |
|---|---|---|
| 0  | 4  | offset do nome dentro do bloco de nomes |
| 4  | 2  | tamanho do nome |
| 6  | 1  | tipo: 0 arquivo, 1 diretório vazio [P] |
| 7  | 1  | modo: 0 = 0644, 1 = 0755 (diretório: sempre 1) [P] |
| 8  | 8  | tamanho do arquivo descomprimido |
| 16 | 4  | índice do primeiro chunk |
| 20 | 4  | número de chunks |
| 24 | 24 | reservado (zeros; sem hash do arquivo inteiro) [D] |

### Tabela de chunks (48 bytes por entrada)

| Off | Tam | Campo |
|---|---|---|
| 0  | 8  | offset do chunk dentro da região de dados |
| 8  | 4  | tamanho comprimido |
| 12 | 4  | tamanho descomprimido (1 a 65536) |
| 16 | 32 | SHA-256 do chunk descomprimido |

### Bloco de nomes

Caminhos em UTF-8, sem terminador, na ordem da tabela de arquivos e
sem buracos (cada offset de nome = fim do nome anterior). Mesmas
regras de caminho do manifesto (a-z, 0-9, `.`, `-`, `_`, `/`; sem
`.` nem `..` como parte; sem `/` no começo ou no fim; sem `//`).
Tamanho do nome: 1 a 128 bytes [P, igual ao executable].

## Regras de canonicidade [D]

- entradas ordenadas pelo caminho, comparando bytes, sem repetidos
  (por bytes, `a-b` vem antes de `a/b`)
- só arquivos regulares (0644 ou 0755) e diretórios vazios; diretórios
  com arquivos dentro existem implicitamente e não são listados
- um diretório vazio não pode ser prefixo do caminho de outra entrada
- cada chunk pertence a exatamente um arquivo, em sequência: o primeiro
  chunk do arquivo N é o seguinte ao último do arquivo N-1
- todo chunk de um arquivo tem 65536 bytes descomprimidos, menos o
  último, que tem de 1 a 65536 [P]
- soma dos tamanhos dos chunks de um arquivo = tamanho do arquivo
- arquivo de tamanho 0 tem 0 chunks; diretório tem 0 chunks e tamanho 0
- chunks na região de dados na mesma ordem da tabela, sem buracos:
  offset do chunk N = soma dos tamanhos comprimidos anteriores
- cada chunk é um quadro zstd completo [P]; o leitor recusa se
  descomprimir para tamanho diferente do declarado ou se o SHA-256
  não bater

## Quadro zstd de cada chunk [P]

O chunk comprimido e exatamente um quadro zstd: sem quadros extras, sem
skippable, sem lixo depois. O quadro declara o tamanho do conteudo, e ele
precisa ser igual ao tamanho do indice.

## Assinatura (96 bytes, depois dos dados) [D]

| Off | Tam | Campo |
|---|---|---|
| 0  | 32 | chave pública Ed25519 |
| 32 | 64 | assinatura Ed25519 |

Uma assinatura só; o formato sempre tem assinatura (apps de sistema
simplesmente não passam pelo instalador). A assinatura cobre:

    "FSA" || SHA-256(cabeçalho || manifesto || índice)

Como o índice contém o SHA-256 de cada chunk, a assinatura cobre os
dados sem raiz Merkle.

## Rodapé (64 bytes, fim do arquivo) [D]

| Off | Tam | Campo |
|---|---|---|
| 0  | 8  | offset do bloco de assinatura |
| 8  | 8  | tamanho do bloco de assinatura (96) |
| 16 | 32 | reservado (zeros) |
| 48 | 8  | reservado (zeros) |
| 56 | 8  | magia final `FSOAPPKG` |

Offset da assinatura = offset dos dados + soma dos tamanhos
comprimidos. Tamanho total = offset da assinatura + 96 + 64.

## Limites [D, números P]

| Limite | Valor |
|---|---|
| arquivos e diretórios | 4096 |
| chunks | 65536 |
| bloco de nomes | 256 KiB |
| tamanho total do pacote | 2 GiB |
| arquivo descomprimido | 1 GiB |
| manifesto | 16 KiB |

O leitor confere todos os limites antes de alocar memória ou ler dados.

## Conferências cruzadas com o manifesto [P]

- `executable` existe na tabela como arquivo regular com modo 0755
- `icon`, se existir, é arquivo regular
- o instalador confere o manifesto com `parse_manifest` antes de
  qualquer outra coisa

## Arquivo da chave secreta (140 bytes) [D]

| Off | Tam | Campo |
|---|---|---|
| 0 | 8 | magia `FSOAKEY\0` |
| 8 | 4 | versão (1) |
| 12 | 4 | memória do Argon2 em KiB (8 a 1 GiB) |
| 16 | 4 | passadas (1 a 100) |
| 20 | 16 | sal |
| 36 | 24 | nonce |
| 60 | 16 | MAC (autentica os bytes 0 a 59 e a chave cifrada) |
| 76 | 64 | chave secreta Ed25519 cifrada |

Argon2id (padrão 64 MiB, 3 passadas) deriva a chave; XChaCha20-Poly1305
cifra. Senha de 8 a 1024 bytes. Modo 0600, nunca sobrescreve. O `keygen`
grava tambem `<arquivo>.pub` (hex de 64 caracteres e `\n`).

## Registro de apps instalados [D]

`<root>/data/system/packages/<id>`, um arquivo por app, forma canônica:

    format = 1
    uid = 10000
    version = "1.0.0"
    key = "<hex de 64 caracteres>"
    state = "installed"

`state` vale `installed` ou `removed` (remove com `--manter-dados`).
`<root>/data/system/next-uid`: decimal e `\n`, só sobe; uids de 10000 a
19999, nunca reutilizados. Gravação atômica (temporário, fsync, rename,
fsync da pasta). `<root>/data/system/lock`: `flock` exclusivo.

## Manifesto instalado [D, 04/12]

O instalador extrai só os arquivos do índice e descarta o pacote; o manifesto não
virava arquivo (teste `manifest-nao-vira-arquivo`: não pode ser
`apps/<id>/<versão>/manifest`, que é espaço do app). Sem ele, o `spawnd` não sabe
o `executable` e o `appsd` não sabe as permissões declaradas. Decisão: o instalador
guarda uma cópia dos bytes do manifesto já verificado em
`<root>/data/system/manifests/<id>`, e quem precisa lê com `parse_manifest`.

- Dono e modo: o do instalador, modo 0644 na pasta do sistema; o app não alcança
  `data/system` (Landlock, `docs/appsd.md`) e não pode ser dono.
- Ordem: grava o manifesto (temporário, fsync, rename, fsync da pasta) **antes** do
  registro. O registro continua sendo o ponto em que o app existe. Queda entre os
  dois deixa um manifesto sem registro, que a limpeza de sobras apaga. Numa
  atualização, o manifesto novo aparece um instante antes do registro novo [?].
- `remove` apaga o manifesto junto com o registro, também com `--manter-dados` (app
  `removed` não executa).
- Limpeza de sobras: manifesto sem registro é apagado; registro `installed` sem
  manifesto é corrupção (o `spawnd` responde 3).
- Android: o APK, com o `AndroidManifest.xml` dentro, continua guardado e o sistema
  lê dele [?, não conferido em página oficial].
- Feito em 05/12 [F]: `VerifiedPackage::manifest_bytes()` (cópia só preenchida depois
  da assinatura), `reg_write_manifest`/`reg_read_manifest`/`reg_delete_manifest`
  (`kRegManifestMax` = 16 KiB, modo 0644, `reg_init` cria a pasta), `install`,
  `remove` e a limpeza de sobras. A limpeza deixa de lado manifesto de registro
  corrompido e arquivo com nome que não é id. App instalado antes disso não tem
  manifesto: precisa ser reinstalado.

## Instalação e remoção [D]

Ordem: limpeza de sobras, verify_package, decisão (chave, versão),
extração em `data/system/staging/<pid>-<n>/`, releitura, uid, mover para
`apps/<id>/<versão>/`, registro (ponto em que o app existe), link
relativo `current`, apagar a versão antiga. Chave diferente da fixada é
sempre recusada; downgrade só com `--downgrade` e, havendo
`data/system/pin`, é recusado até existir verificador de PIN.
`remove` apaga app, dados e registro (uid não reutilizado);
`--manter-dados` marca `removed` e mantém `data/<id>`.

## Quem descomprime os chunks [D, 21/12]

A leitura de chunks (`read_chunk_with`) confere tudo o que o índice assinado diz: limites do
chunk, tamanho e SHA-256 do resultado. Quem só transforma bytes é um `FrameDecoder` (`package.h`);
o padrão é o zstd do próprio processo (`frame.cpp`, o único arquivo que fala com o zstd). O
`installd` usa outro, que pede a um filho sem privilégio: o que o filho devolver é conferido
contra o índice de qualquer jeito, então um filho comprometido não consegue gravar byte que a
assinatura não cobre. `InstallOptions` ganhou `decoder` e `prepare_data` (gancho chamado depois de
extrair e conferir, antes do registro, para criar `data/<id>` com o dono certo; idempotente).
Tudo zerado = comportamento de antes (ferramenta `app`).

## Em aberto

- códigos de erro do leitor de pacote
- ordem de verificação (rodapé primeiro, assinatura antes de
  descomprimir qualquer chunk?)
- limite de memória do leitor sem privilégio
