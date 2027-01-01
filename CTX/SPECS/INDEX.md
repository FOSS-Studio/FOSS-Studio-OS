# Índice de especificações

**Estado inicial:** componentes ainda não inventariados.

As especificações são incrementais e vinculadas a componentes identificados no código. Não criar uma especificação por suposição baseada apenas no nome de uma pasta.

| ID | Componente | Documento | Estado | Evidência principal | ADRs |
|---|---|---|---|---|---|
| FSOS-COMP-001 | Telas do app do emulador | `app-emulador-telas.md` | PARTIALLY_IMPLEMENTED | `android/app/` | — |
| FSOS-COMP-002 | Componentes no estilo do iOS | `componentes-ios.md` | PARTIALLY_IMPLEMENTED | `system/framework/cpp` | ADR-0006 |
| FSOS-COMP-003 | Disco de dados | `userdata.md` | APPROVED | `system/init`, `tools/osb.py`, `android/` | — |
| FSOS-COMP-004 | PIN e dados cifrados | `pin.md` | DRAFT | `system/installd` | — |

Enquanto não houver especificação aprovada, os documentos de `docs/` citados em `STATE.md` são a melhor descrição
de cada componente (não aprovada como especificação).

## Estados de uma especificação

- `DRAFT`: em elaboração, ainda não aprovada.
- `APPROVED`: comportamento e contratos aprovados pelo proprietário.
- `PARTIALLY_IMPLEMENTED`: parte dos requisitos aprovados está implementada.
- `IMPLEMENTED`: critérios de aceitação foram verificados; registrar evidências.
- `SUPERSEDED`: substituída por outra especificação identificada.

## Regras

1. Uma especificação deve separar estado observado (`AS-IS`) de comportamento esperado (`TO-BE`).
2. Cada requisito normativo recebe um ID estável.
3. Requisitos devem ser testáveis e evitar termos vagos como “rápido”, “seguro” ou “robusto” sem critério mensurável.
4. Registrar interfaces, dependências, invariantes e compatibilidade.
5. Atualizar especificações por deltas `ADDED`, `MODIFIED` e `REMOVED`.
6. Não marcar `IMPLEMENTED` apenas porque uma IA escreveu o código; exigir evidência de validação.
