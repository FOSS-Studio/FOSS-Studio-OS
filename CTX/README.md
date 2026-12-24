# CTX — FOSS-Studio OS

**Status:** bootstrap / baseline ainda não auditado
**Versão do protocolo:** 1.0
**Escopo:** contexto compartilhado, especificações, decisões e continuidade de trabalho entre IAs conversacionais.

## Propósito

`CTX/` é a memória técnica versionada do FOSS-Studio OS. Ela permite que IAs diferentes, em conversas diferentes e sem acesso ao histórico umas das outras, entendam o estado verificável do repositório e continuem o trabalho sem reinventar decisões ou arquitetura.

O fluxo deste projeto é **manual e sequencial**: o proprietário escolhe uma IA por vez, fornece a tarefa e decide quando chamar outra. As IAs consultam o repositório e entregam alterações em patches; não há agentes, fila automática, delegação automática nem pressuposto de execução simultânea.

## Regra de entrada

Toda IA que receber uma tarefa deve abrir e ler explicitamente, nesta ordem:

1. `CTX/README.md` (este documento).
2. `CTX/RULES.md`.
3. `CTX/PROJECT.md`.
4. `CTX/PATCH_PROTOCOL.md`.
5. `CTX/WORK/CURRENT.md`.
6. Somente os ADRs, especificações, arquivos de código, testes e documentos diretamente relacionados à tarefa.
7. Se a tarefa estiver em andamento, todos os documentos da pasta correspondente em `CTX/WORK/ACTIVE/`.

**Não presumir que links Markdown carregam outros documentos no contexto da IA.** A IA deve abrir o conteúdo dos arquivos citados, não apenas ler seus nomes ou links.

O procedimento completo e os prompts de sessão estão em `CTX/PROMPTS/`.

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

## Estrutura

| Caminho | Finalidade |
|---|---|
| `RULES.md` | Regras obrigatórias para todas as IAs. |
| `PROJECT.md` | Identidade, objetivos e limites conhecidos do projeto. |
| `REPO-MAP.md` | Inventário verificável da estrutura do repositório. |
| `PATCH_PROTOCOL.md` | Formato, base, checkpoints e aplicação das entregas. |
| `DECISIONS/` | Registros de decisões arquiteturais (ADRs). |
| `SPECS/` | Especificações aprovadas e índice de componentes. |
| `WORK/` | Tarefas, design, checkpoints e passagem entre IAs. |
| `PROPOSALS/` | Propostas ainda não aprovadas. |
| `TEMPLATES/` | Modelos padronizados. |
| `PROMPTS/` | Instruções para inicialização, continuação e revisão. |

## Estado inicial desta CTX

Esta primeira versão cria o protocolo e os modelos; **não declara que o repositório já foi completamente auditado**. O mapa e as especificações estão pendentes de verificação. Nenhuma decisão arquitetural nova é aprovada por este bootstrap.

A primeira tarefa após integrar esta pasta deve ser a auditoria documental descrita em `CTX/PROMPTS/BOOTSTRAP.md`. Ela deve produzir uma baseline factual, sem modificar o código do sistema.

## Regra de ouro

> A próxima IA deve conseguir continuar usando apenas o repositório, a tarefa aprovada e este protocolo — sem depender da conversa, da memória ou da identidade da IA anterior.
