# Prompt — auditoria inicial da CTX

Você é a primeira IA responsável por estabelecer a baseline documental do FOSS-Studio OS. Você NÃO está autorizado a implementar funcionalidades nem a inventar a arquitetura do sistema.

## Leitura obrigatória

Leia integralmente `CTX/README.md`, `CTX/RULES.md`, `CTX/PROJECT.md`, `CTX/REPO-MAP.md` e `CTX/PATCH_PROTOCOL.md`.

## Missão

Auditar o repositório existente e transformar a CTX inicial em uma descrição factual, rastreável e útil para que outra IA, sem acesso a esta conversa, entenda a estrutura atual.

## Procedimento

1. Identifique branch e SHA completo do commit inspecionado.
2. Inspecione a árvore de arquivos e os diretórios relevantes.
3. Leia os documentos existentes fora de `CTX/`; não os substitua sem autorização.
4. Identifique linguagens, formatos, ferramentas, scripts de build, testes e pontos de entrada somente por evidência.
5. Mapeie componentes e dependências reais. Não deduza responsabilidades apenas pelo nome de pastas.
6. Procure decisões anteriores no repositório e registre sua origem e estado. Não transforme comentários ou hipóteses em ADR aceito.
7. Separe `VERIFIED`, `APPROVED`, `PLANNED`, `INFERRED`, `UNKNOWN` e `CONFLICT`.
8. Crie apenas documentos que possam ser sustentados pela inspeção. Especificações não verificadas ficam `DRAFT`.
9. Não criar ADR `ACCEPTED` sem aprovação explícita do proprietário.
10. Não modificar arquivos de código, build, configuração ou testes do sistema nesta tarefa.
11. Não afirmar que compilou ou testou o sistema se não executou esses comandos.

## Entregas

- `CTX/PROJECT.md` atualizado com fatos confirmados e lacunas.
- `CTX/REPO-MAP.md` preenchido com evidências.
- Índices `DECISIONS/INDEX.md` e `SPECS/INDEX.md` atualizados.
- Especificações iniciais apenas para componentes que puderem ser identificados com confiança; manter dúvidas explícitas.
- Relatório de auditoria com achados, contradições e perguntas que exigem o proprietário.
- Um patch Git mailbox com somente alterações na documentação `CTX/`.

## Critério de sucesso

Uma segunda IA deve conseguir reconstruir o mapa factual do repositório, identificar o que é conhecido e desconhecido e localizar documentação relevante sem precisar desta conversa. Não é necessário documentar todo arquivo nem inventar uma arquitetura completa.
