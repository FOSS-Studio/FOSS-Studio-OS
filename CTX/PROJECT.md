# FOSS-Studio OS — Contexto do projeto

**Status:** auditoria parcial (24/12)
**Fonte primária:** https://github.com/FOSS-Studio/FOSS-Studio-OS

## Identidade confirmada

- Nome do repositório: `FOSS-Studio-OS`.
- Organização/proprietário visível no GitHub: `FOSS-Studio`.
- Este repositório é o local de trabalho do projeto FOSS-Studio OS.

## Objetivo e escopo

A descrição técnica oficial do propósito, público-alvo, plataformas suportadas, arquitetura, requisitos de hardware, estratégia de distribuição e critérios de release deve ser consolidada após a auditoria inicial e aprovação do proprietário.

Até essa aprovação, as IAs não devem inferir esses detalhes apenas pelo nome do repositório, nomes de diretórios, conversas isoladas ou convenções de outros sistemas operacionais.

## Observado no repositório (`VERIFIED`, 24/12)

- Sistema operacional próprio sobre Linux 6.6.21 para aarch64, com serviços em C++17 e interface própria (DDS), sem
  Java.
- Roda no QEMU; há app Android para rodá-lo num celular sem root (em andamento).
- `docs/constituição.md` é o começo de uma declaração de propósito (soberania do usuário); está incompleta.
- Hardware próprio (Moto G5, Radxa) aparece só como plano (`docs/estado-do-projeto.md`, `PLANNED`).

## Princípios operacionais deste contexto

- O repositório e seus commits são a fonte de verdade do estado do código.
- A CTX é a fonte de verdade para decisões e especificações formalmente aprovadas.
- Documentação preexistente fora da CTX continua sendo evidência relevante, mas sua autoridade e atualidade precisam ser verificadas.
- A CTX deve ser construída progressivamente e com evidências.
- Toda mudança de arquitetura requer aprovação do proprietário.

## Lacunas a resolver na auditoria inicial

1. Objetivo funcional e limites exatos do OS.
2. Plataformas e arquiteturas de hardware efetivamente visadas.
3. Base tecnológica e componentes de terceiros.
4. Processo de build, boot e testes.
5. Estado real de cada subsistema.
6. Critérios de qualidade e release.
7. Documentação existente que já contenha decisões válidas.

Não preencher esta lista por inferência. Atualizar cada item com evidência ou mantê-lo como `UNKNOWN`.
