# Protocolo de patches e continuidade Git

**Status:** DRAFT — aguardando revisão inicial do proprietário
**Formato de entrega:** Git mailbox / `git am`

## 1. Fluxo operacional

1. O proprietário escolhe uma IA e fornece a tarefa e a instrução de sessão.
2. A IA consulta o repositório e confirma o commit-base atual.
3. A IA lê a CTX e produz o Context Check.
4. A IA implementa somente o escopo autorizado e gera um patch.
5. O proprietário inspeciona e aplica o patch em uma branch de trabalho.
6. O proprietário executa as verificações pertinentes e publica o commit no GitHub.
7. Só depois de o commit estar visível no repositório uma nova IA deve continuar a partir desse checkpoint.

Uma conversa encerrada não significa que o patch foi aplicado. O estado compartilhado só avança quando o Git avançar.

## 2. Metadados obrigatórios de cada entrega

Toda entrega deve informar:

```text
TASK_ID:
CHECKPOINT_ID:
BASE_BRANCH:
BASE_COMMIT:
CTX_COMMIT:
DESIGN_STATUS:
SPEC_REFERENCES:
FILES_CHANGED:
TESTS_EXECUTED:
TESTS_NOT_EXECUTED:
KNOWN_ISSUES:
NEXT_ACTION:
```

- `BASE_COMMIT` é o SHA completo do commit exato sobre o qual o patch foi produzido.
- `CTX_COMMIT` identifica a versão da CTX consultada, quando disponível. Se a CTX ainda não estiver separada em commit, informar o commit-base que contém a CTX.
- `DESIGN_STATUS` deve apontar para o design aplicável e seu estado (`APPROVED`, `DRAFT` ou `NOT_REQUIRED`).
- Não inventar nenhum SHA. Se a IA não conseguir identificar o commit, deve declarar bloqueio.

## 3. Formato do arquivo

O arquivo deve ser um patch de e-mail Git compatível com `git am`, preferencialmente gerado por `git format-patch`. O cabeçalho `From <hash>` identifica o commit representado pelo patch; ele **não** substitui o campo `BASE_COMMIT`, que identifica a base do projeto.

Deve conter:

- cabeçalho de e-mail Git;
- autor e assunto descritivo;
- resumo da tarefa e do checkpoint;
- diff unificado com caminhos corretos `a/` e `b/`;
- marcadores corretos de arquivos novos, modificados ou removidos.

Não inventar linhas `index` com hashes de blobs. Não declarar que um patch foi gerado por `git format-patch` se foi escrito manualmente. Se o ambiente permitir gerar o patch a partir de Git real, preferir `git format-patch`.

A IA deve entregar um arquivo `.patch` por checkpoint lógico. Um checkpoint não deve misturar tarefas independentes.

## 4. Base desatualizada

Se o commit atual do repositório for diferente de `BASE_COMMIT`:

1. Não assumir que o patch ainda se aplica.
2. Comparar as mudanças ocorridas desde a base, caso consiga inspecioná-las.
3. Se houver qualquer sobreposição ou incerteza, reconstruir o patch contra a nova base.
4. Se não conseguir verificar a nova base, parar e solicitar atualização do contexto.

Não usar aplicação forçada para ocultar divergências.

## 5. Aplicação pelo proprietário

Aplicar em uma branch própria da tarefa, nunca diretamente em `main`. Para o primeiro bootstrap, atualizar `main`, confirmar que `CTX/` ainda não existe e então criar a branch de documentação. Exemplo:

```bash
git status --short
git rev-parse HEAD
git switch -c docs/ctx-bootstrap
git am <arquivo>.patch
```

Para uma tarefa em andamento cuja branch já existe, fazer checkout da branch existente e confirmar o último commit antes de aplicar o novo patch. Nunca aplicar dois patches sobre a mesma base se o primeiro ainda não foi aplicado e publicado.

Após a aplicação:

```bash
git show --check --stat HEAD
git status --short
```

Executar os testes declarados e os testes relevantes do projeto. Inspecionar o diff completo antes de publicar:

```bash
git diff <BASE_COMMIT>..HEAD --check
git diff <BASE_COMMIT>..HEAD --stat
git diff <BASE_COMMIT>..HEAD
```

Depois da revisão e dos testes, publicar o checkpoint na branch remota. Não integrar em `main` até a aprovação final.

## 6. Falha de aplicação

Se `git am` falhar:

```bash
git am --abort
```

Não editar o patch às escondidas, não descartar mudanças locais e não forçar a aplicação. Registrar a mensagem de erro e pedir uma versão reconstruída contra o commit atual.

## 7. Checkpoints

Um checkpoint pode conter código incompleto, mas deve:

- preservar o estado atual do trabalho;
- declarar explicitamente se compila ou se ainda não compila;
- atualizar `HANDOFF.md` no mesmo patch;
- enumerar o que foi concluído e o que falta;
- registrar testes realmente executados;
- indicar uma próxima ação técnica concreta.

Não usar percentuais subjetivos como substituto de estado verificável.
