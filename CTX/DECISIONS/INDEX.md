# Índice de decisões arquiteturais

**Estado inicial:** inventário pendente.

Este índice lista ADRs formalmente aceitos. A existência de um arquivo em `PROPOSALS/` ou de uma sugestão em conversa não o transforma em decisão.

| ID | Título | Estado | Data | Substitui | Caminhos afetados |
|---|---|---|---|---|---|
| — | Nenhum ADR foi criado por este bootstrap. | — | — | — | — |

## Regras

- Usar IDs sequenciais `ADR-0001`, `ADR-0002`, etc.
- Estados permitidos: `PROPOSED`, `ACCEPTED`, `REJECTED`, `SUPERSEDED`.
- Somente o proprietário pode aceitar ou rejeitar uma proposta.
- ADR `ACCEPTED` não deve ser editado para alterar sua decisão. Criar um novo ADR e referenciar `Supersedes: ADR-....`.
- A IA deve consultar o conteúdo dos ADRs aplicáveis, não apenas este índice.
- A primeira auditoria deve localizar decisões existentes fora da CTX antes de concluir que não há decisões prévias.
