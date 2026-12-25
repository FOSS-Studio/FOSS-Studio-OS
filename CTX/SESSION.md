# Sessão de uma IA: entrada e saída

**Status:** DRAFT — aguardando aprovação do proprietário (FSOS-001)

Este é o único procedimento de entrada e saída. As obrigações estão em `RULES.md`; aqui está a ordem.

## Entrada (antes de implementar qualquer coisa)

1. Ler `README.md`, `RULES.md`, `ENVIRONMENT.md` e este arquivo.
2. `git fetch && git log --oneline -15` e anotar o SHA completo de `main`. Sem acesso ao Git atual: parar.
3. Ler `STATE.md` (o que existe) e `WORK/CURRENT.md` (onde o trabalho parou).
4. Ler `REVIEWS.md`: até qual commit há revisão e quais achados seguem abertos.
   `git log --oneline <último commit coberto>..HEAD` mostra o que ainda ninguém revisou. Revisar o que for
   relevante para a tarefa **antes** de construir sobre ele.
5. Ler `WORK/INDEX.md` (o que o proprietário aprovou) e a pasta da tarefa.
6. Em `RECOMMENDATIONS.md`, ler o índice e as entradas da mesma área ou dos mesmos caminhos. Revalidar antes
   de usar (regra lá).
7. Ler `DECISIONS/INDEX.md`, as especificações aplicáveis e abrir o código e os testes citados.
8. Entregar o Context Check (`TEMPLATES/CONTEXT-CHECK.md`). `READY: NO` se faltar acesso, base ou aprovação.

## Saída (ao concluir **ou** interromper)

| Registrar | Onde |
|---|---|
| O que fez, como, o que ficou implementado e o que falta | `HANDOFF.md` da tarefa |
| Testes: executados, relatados por outros, não executados | `HANDOFF.md`; resumo em `REVIEWS.md` |
| Problemas encontrados, com severidade | `REVIEWS.md` |
| **Próxima ação da tarefa** | `WORK/CURRENT.md` |
| Descobertas que mudam o que se sabe do sistema | `STATE.md` |
| Hipóteses, recomendações novas ou atualizadas | `RECOMMENDATIONS.md` |
| **Próxima recomendação do projeto** (obrigatória) | `WORK/CURRENT.md`, apontando um `R-nnn` |

As duas "próximas" são coisas diferentes: a primeira continua o trabalho aberto; a segunda sugere o que fazer
depois e **não** interrompe nem substitui a primeira.

Antes de gerar o patch, `git fetch` de novo. Escreva o estado como ele ficará **depois** de o patch ser aplicado,
e não registre como pendente o que já foi publicado.

Tudo isso vai no mesmo patch da mudança. O que só existe na conversa está perdido.

## Perguntas que a próxima IA precisa conseguir responder

| Pergunta | Fonte |
|---|---|
| Qual é o estado atual? | `STATE.md`, conferido contra o código |
| O que está sendo desenvolvido? | `WORK/CURRENT.md` e a pasta da tarefa |
| O que já foi decidido? | `DECISIONS/INDEX.md` e ADRs |
| O que foi concluído e o que está pendente? | `WORK/INDEX.md`, `WORK/ARCHIVE/` |
| O que as IAs recomendaram, por quê, e o que ainda vale? | `RECOMMENDATIONS.md` |
| Qual é o próximo trabalho aprovado? | `WORK/INDEX.md` (só o que está lá está aprovado) |
| O que foi revisado e o que está quebrado? | `REVIEWS.md` |
