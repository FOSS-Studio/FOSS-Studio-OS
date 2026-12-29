# Mapa do repositório

**Status:** mapa de diretórios conferido em `7f0523ed7e2f7a05d5fc6928b2a2917ef0b4439b`; interfaces internas não auditadas.

| Caminho | Responsabilidade |
|---|---|
| `system/` | serviços do OS (um diretório por serviço) |
| `sdk/app/` | formato `.app`, assinatura, instalação |
| `tools/` | build, QEMU, pacote `.osb`, `osbview`, testes de ponta a ponta |
| `docs/` | documentos por componente |
| `etc/` | `services` (o que o init sobe), `uids`, fontes |
| `android/` | app do emulador (núcleo, telas, testes) |
| `bin/, lib/, lib64/` | binários prontos que vão para a imagem (R-010) |
| `ramdisk/` | conteúdo do ramdisk |
| `dt/` | `UNKNOWN` |
| `sdk/tools/, sdk/Root-IDE` | criação de apps em Java, anterior ao sistema atual (`PROPOSALS/P-001-ferramenta-de-apps.md`) |
| `system/framework/cpp, demo, system/render` | `libcomponents.so.1`, a interface dos apps, e o app de prova (ADR-0006) |
| resto de `system/framework/`, `rootc/` | código anterior; uso atual `UNKNOWN` (H-003) |

O estado de cada componente está em `STATE.md`.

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
