# Índice de trabalho

Cada tarefa relevante recebe um ID estável (`FSOS-001`, `FSOS-002`, ...), uma pasta própria e um conjunto de documentos. O proprietário escolhe manualmente a IA que trabalha na tarefa. Não existe fila automática. **Esta tabela é o plano
aprovado**: só entra o que o proprietário autorizou, na ordem que ele decidir.

Uma tarefa ativa não deve ser substituída por uma abordagem nova sem registrar a mudança e obter aprovação quando ela afetar o design, os requisitos ou a arquitetura.

| ID | Título | Estado | Branch | Último checkpoint | Próxima ação |
|---|---|---|---|---|---|
| FSOS-001 | Continuidade estratégica na CTX | VALIDATION | `main` | 2 | proprietário revisar e aprovar |
| FSOS-002 | App Android do emulador | VALIDATION | `main` | `e329c76` | proprietário testar o APK no celular |
| FSOS-003 | QEMU dentro do APK | IN_PROGRESS | `main` | — | preparar o QEMU a partir dos pacotes do Termux |

## Estados de tarefa

`PROPOSED` → `SPECIFICATION` → `DESIGN_APPROVAL` → `IN_PROGRESS` → `VALIDATION` → `DONE` → `ARCHIVED`.

Uma tarefa também pode ficar `BLOCKED` ou `CANCELLED`, com motivo registrado.
