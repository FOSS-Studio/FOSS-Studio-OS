# CTX — FOSS-Studio OS

**Status:** desenho aprovado em 27/12; auditoria do código parcial (ver `REVIEWS.md`)
**Versão do protocolo:** 1.1
**Escopo:** contexto compartilhado, especificações, decisões e continuidade de trabalho entre IAs conversacionais.

## Propósito

`CTX/` é a memória técnica versionada do FOSS-Studio OS. Ela permite que IAs diferentes, em conversas diferentes e sem acesso ao histórico umas das outras, entendam o estado verificável do repositório e continuem o trabalho sem reinventar decisões ou arquitetura.

O fluxo deste projeto é **manual e sequencial**: o proprietário escolhe uma IA por vez, fornece a tarefa e decide quando chamar outra. As IAs consultam o repositório e entregam alterações em patches; não há agentes, fila automática, delegação automática nem pressuposto de execução simultânea.

## Regra de entrada

Comece por `CTX/SESSION.md`: é o único procedimento de entrada e de saída. Abra os arquivos; um link não carrega
o conteúdo.

## Onde cada coisa mora

Cada informação tem um só lugar.

| Coisa | O que é | Onde | Quem muda o estado |
|---|---|---|---|
| Estado | o que existe e foi verificado | `STATE.md` | IA, com evidência |
| Descoberta | algo observado | `STATE.md`; se for defeito, `REVIEWS.md` | IA |
| Hipótese | precisa de prova | `RECOMMENDATIONS.md` | IA |
| Recomendação | ação sugerida | `RECOMMENDATIONS.md` | IA sugere; proprietário aprova ou rejeita |
| Proposta | mudança descrita formalmente | `PROPOSALS/` | proprietário |
| Tarefa aprovada | trabalho autorizado, com prioridade | `WORK/INDEX.md` e `WORK/ACTIVE/` | só o proprietário aprova |
| Decisão | escolha de arquitetura | `DECISIONS/` | só o proprietário |
| Onde o trabalho parou | próxima ação | `WORK/CURRENT.md` | IA ao sair |
| Revisões e defeitos | o que foi conferido | `REVIEWS.md` | IA e proprietário |

Não existe arquivo de roadmap: o plano é `WORK/INDEX.md`, e as ideias são `RECOMMENDATIONS.md`.

## Como interpretar a CTX

A CTX separa deliberadamente quatro tipos de informação:

- **Fatos observados:** o que foi encontrado no código, em testes executados ou na documentação existente. Devem ter evidência verificável.
- **Requisitos e especificações aprovados:** o que o sistema deve fazer e quais contratos precisam ser respeitados.
- **Decisões aprovadas:** escolhas arquiteturais formalmente aceitas e suas consequências.
- **Propostas e hipóteses:** ideias ainda não aprovadas, que não autorizam implementação por si mesmas.

Código existente e especificação respondem perguntas diferentes. O código descreve o estado implementado (*as-is*); a especificação aprovada descreve o comportamento esperado (*to-be*). Se houver divergência, registre-a. Não apague a divergência, não escolha silenciosamente um lado e não transforme uma hipótese em fato.

## Autoridade e aprovação

O proprietário do projeto é a autoridade final para aprovar mudanças de escopo, requisitos, especificações e arquitetura. Uma IA pode investigar, implementar dentro do escopo aprovado, apontar problemas e propor alternativas. Não pode aprovar a própria proposta nem substituir uma decisão aprovada por preferência própria.

Uma decisão aceita é preservada. Para alterá-la, crie uma nova proposta/ADR que identifique explicitamente a decisão substituída, explique a necessidade e aguarde aprovação.

## Outros arquivos

`RULES.md` (obrigações), `PROJECT.md` (identidade e limites), `REPO-MAP.md` (onde está o quê),
`PATCH_PROTOCOL.md` (formato do patch), `ENVIRONMENT.md` (testes e entrega), `SPECS/` (especificações), `TEMPLATES/`, `PROMPTS/`, `CHANGELOG.md`.

## Regra de ouro

> A próxima IA deve conseguir continuar usando apenas o repositório, a tarefa aprovada e este protocolo — sem depender da conversa, da memória ou da identidade da IA anterior.
