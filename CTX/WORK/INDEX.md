# Índice de trabalho

Cada tarefa relevante recebe um ID estável (`FSOS-001`, `FSOS-002`, ...), uma pasta própria e um conjunto de documentos. O proprietário escolhe manualmente a IA que trabalha na tarefa. Não existe fila automática. **Esta tabela é o plano
aprovado**: só entra o que o proprietário autorizou, na ordem que ele decidir.

Uma tarefa ativa não deve ser substituída por uma abordagem nova sem registrar a mudança e obter aprovação quando ela afetar o design, os requisitos ou a arquitetura.

| ID | Título | Estado | Branch | Último checkpoint | Próxima ação |
|---|---|---|---|---|---|
| FSOS-001 | Continuidade estratégica na CTX | ARCHIVED | `main` | 2 | — |
| FSOS-002 | App Android do emulador | ARCHIVED | `main` | `e329c76` | — |
| FSOS-003 | QEMU dentro do APK | ARCHIVED | `main` | `f0395d5` | — |
| FSOS-004 | Teclado na tela, etapas 1 e 2 | DONE | `main` | `dcb9c30` | provado pelo proprietário em 29/12 |
| FSOS-005 | Botões Voltar e Início | DONE | `main` | `66a16c4` | provado pelo proprietário em 29/12 |
| FSOS-006 | Framework no DDS atual (P-003, 1 a 4) | VALIDATION | `main` | patch 0154 | ver a vitrine no aparelho |
| FSOS-007 | Componentes no estilo do iOS | IN_PROGRESS | `main` | patch 0179 | DatePicker provado; escolher o próximo item |
| FSOS-008 | Disco de dados (userdata) | IN_PROGRESS | `main` | patch 0172 | etapa 3, quando o proprietário mandar |

## Estados de tarefa

`PROPOSED` → `SPECIFICATION` → `DESIGN_APPROVAL` → `IN_PROGRESS` → `VALIDATION` → `DONE` → `ARCHIVED`.

Uma tarefa também pode ficar `BLOCKED` ou `CANCELLED`, com motivo registrado.
