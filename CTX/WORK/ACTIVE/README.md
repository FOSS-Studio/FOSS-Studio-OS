# Tarefas ativas

Cada pasta aqui representa uma tarefa em andamento. Use os modelos em `CTX/TEMPLATES/`.

Estrutura recomendada:

```text
FSOS-001/
├── REQUEST.md
├── SPEC-DELTA.md
├── DESIGN.md
├── TASKS.md
├── HANDOFF.md
└── VALIDATION.md
```

Nem toda tarefa pequena exige todos os documentos. `REQUEST.md` e `HANDOFF.md` são obrigatórios para qualquer tarefa que possa ser interrompida e retomada. `SPEC-DELTA.md` e `DESIGN.md` são obrigatórios quando a tarefa altera comportamento, interfaces, dependências ou arquitetura. `VALIDATION.md` registra os testes e a evidência de conclusão.

Não criar pastas de tarefas especulativas ou vazias.
