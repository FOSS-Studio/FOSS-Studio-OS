# Mapa do repositório

**Status:** inventário preliminar; conteúdo interno ainda não auditado.
**Repositório:** https://github.com/FOSS-Studio/FOSS-Studio-OS
**Branch observada na página pública durante o bootstrap:** `main`
**Commit exato da observação:** não capturado; deve ser identificado na primeira auditoria.

## Entradas observadas na raiz

A página pública do repositório exibiu os seguintes diretórios e arquivo na raiz:

| Caminho | Estado do inventário | Responsabilidade |
|---|---|---|
| `bin/` | `UNKNOWN` | Não atribuir função sem inspecionar os arquivos. |
| `docs/` | `UNKNOWN` | Inspecionar a documentação existente. |
| `dt/` | `UNKNOWN` | Não inferir se contém device trees ou outros dados apenas pelo nome. |
| `etc/` | `UNKNOWN` | Inspecionar conteúdo e uso. |
| `lib/` | `UNKNOWN` | Inspecionar conteúdo e dependências. |
| `lib64/` | `UNKNOWN` | Inspecionar conteúdo e dependências. |
| `ramdisk/` | `UNKNOWN` | Inspecionar conteúdo e processo de boot. |
| `sdk/` | `UNKNOWN` | Inspecionar APIs, ferramentas e documentação. |
| `system/` | `UNKNOWN` | Inspecionar estrutura e responsabilidades. |
| `tools/` | `UNKNOWN` | Inspecionar ferramentas e scripts. |
| `.gitignore` | `UNKNOWN` | Inspecionar regras de exclusão. |

Esta tabela registra apenas nomes exibidos na raiz; **não é um mapa arquitetural**.

## Procedimento para completar o mapa

A IA responsável pela auditoria inicial deve:

1. Registrar o SHA exato de `main` e a data da inspeção.
2. Listar a árvore do repositório de forma recursiva, sem incluir diretórios gerados irrelevantes em excesso.
3. Identificar linguagens, formatos, ferramentas de build e arquivos de configuração por evidência.
4. Ler documentação existente e verificar se corresponde ao código.
5. Encontrar pontos de entrada, interfaces, dependências e testes.
6. Descrever responsabilidades de diretórios somente após examinar seu conteúdo.
7. Identificar arquivos gerados, vendorizados, binários e áreas que exigem cuidado.
8. Apontar lacunas e relações não confirmadas como `UNKNOWN`.

## Formato recomendado para novas entradas

| Caminho | Responsabilidade verificada | Entradas/saídas | Dependências | Evidências | Especificação |
|---|---|---|---|---|---|
| `path/` | ... | ... | ... | `path/file: symbol` | `CTX/SPECS/...` |

Não duplicar aqui a especificação inteira. O mapa serve para navegação; detalhes pertencem às especificações dos componentes.
