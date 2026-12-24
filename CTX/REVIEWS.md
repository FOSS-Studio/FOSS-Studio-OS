# Revisões

Registro central. Herdar o conhecimento não é herdar a confiança: antes de construir sobre código que
ninguém revisou, revise o que a tarefa toca.

## Como revisar

1. Ver os commits desde o último coberto e ler o **código**, não só o relato.
2. Comparar com o pedido, o escopo, decisões, especificações e interfaces.
3. Procurar erro lógico, regressão, falha mal tratada, duplicação, mudança fora do escopo, risco de segurança,
   boot, memória, armazenamento e atualização. Proporcional ao impacto.
4. Separar: revisão estática, testes executados por você, resultados relatados por outros, não executados.
5. Registrar aqui. Sem achado, escrever "nenhum problema identificado no escopo revisado" e o que ficou de fora.

Defeito é falha verificável, risco, violação ou incompatibilidade. Preferência não é defeito: vira recomendação.

**Tipos:** `SELF-REVIEW`, `CROSS-REVIEW`, `AUTOMATED`, `HUMAN-REVIEW`.
**Severidade:** `CRITICAL` (corrupção, comprometimento, perda de controle) e `HIGH` (quebra importante ou violação
de arquitetura) param o trabalho afetado até correção ou aceite do proprietário; `MEDIUM`, `LOW`, `INFO` seguem a
prioridade.
**Resultado:** `APROVADO`, `APROVADO COM PENDÊNCIAS`, `BLOQUEADO`, `NÃO VERIFICÁVEL`.

## Cobertura

| Parte | Coberta até | Como |
|---|---|---|
| Suítes de teste | `04ffa1f497102f8aa4c1d43767a837019288f62a` | AUTOMATED (REV-001) |
| `CTX/` | `04ffa1f497102f8aa4c1d43767a837019288f62a` | CROSS-REVIEW (REV-002) |
| Código C++ e Python, linha a linha | **nunca** | sem revisão registrada |
| `android/` (fora de `main`) | patches 0116 e 0117 | SELF-REVIEW (REV-003) |

## Registro

### REV-001 — Suítes no commit publicado · AUTOMATED · 24/12 · APROVADO COM PENDÊNCIAS
Ambiente: Linux x86_64, compilador padrão do `make`. Sem clang, sem sanitizers, sem QEMU, sem aparelho.

| Suíte | Resultado |
|---|---|
| `sdk/app` | 630 ok, 0 falhas |
| `system/dds` | 856 ok |
| `system/appsd` | 723 ok |
| `system/spawnd` | 1005 ok |
| `system/init` | 268 ok |
| `system/inputd` | 104 ok |
| `system/installd` | 157 ok |
| `system/launcher` | 163 ok |
| `system/demoapp` | 17 ok |
| `tools/osbview` | 60 + 24, "todos passaram" |
| `tools/test_osb.py` | 30 testes OK |
| `tools/test_selftest.py` | 15 testes OK |
| `tools/test_dev.sh` | 0 falhas |

Relatado pelo proprietário, não repetido aqui: `tools/dev.sh test` 8 de 8 no QEMU, no celular (antes de
`04ffa1f497102f8aa4c1d43767a837019288f62a`). Pendências: F-004.

### REV-002 — A CTX inicial (`04ffa1f`) · CROSS-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Escopo: os 21 arquivos. Estrutura coerente; sem roadmap duplicado. Pendências: F-005, F-009.

### REV-003 — App do emulador (patches 0116 e 0117) · SELF-REVIEW · 24/12 · APROVADO COM PENDÊNCIAS
Revisão estática por quem escreveu; **não é independente**. Testes: 49 do núcleo e 36 cruzados com `osb.py`,
executados aqui e no Termux do proprietário (relatado). O APK foi montado no celular dele (relatado). Nenhuma
execução do app em aparelho. Corrigidos antes da entrega: aparelho preso em pausa, duas leituras da tela ao
reconectar, ícone de notificação. Pendências: F-006, F-007. Falta uma CROSS-REVIEW.

## Achados

| ID | Sev. | Achado | Evidência | Pode seguir? | Estado |
|---|---|---|---|---|---|
| F-001 | MEDIUM | A imagem leva pastas que são só do repositório | `tools/rootfs-noroot.sh` | sim | ABERTO → R-004 |
| F-002 | MEDIUM | Reação à pressão de memória decidida e ausente | busca em `system/` | sim | ABERTO → R-003 |
| F-003 | MEDIUM | Documento de retomada antigo contradiz o código | `docs/estado-do-projeto.md`, seção 3 | sim | ABERTO → R-011 |
| F-004 | LOW | `.o` e `.pyc` versionados | `git ls-files` | sim | ABERTO → R-010 |
| F-005 | MEDIUM | CONFLICT: `PATCH_PROTOCOL.md` manda aplicar em branch; o proprietário aplica em `master` e envia para `main` | relato e logs dele | sim | ABERTO, decisão do proprietário |
| F-006 | LOW | App: a capa "ligando" só some se o console disser `as init process`; cancelar durante o `qemu-img` deixa o estado "ligando" até ele acabar | `BootLog.java`, `Session.java` | sim | ABERTO, ver FSOS-002 |
| F-007 | LOW | O `android.jar` usado no celular veio de repositório de terceiros, fixado por hash | log do proprietário | sim | ABERTO |
| F-008 | INFO | Projeto público sem licença | cabeçalhos SPDX | não distribuir o APK com QEMU antes | ABERTO → R-002 |
| F-009 | LOW | `PROJECT.md`, `REPO-MAP.md` e índices estavam vazios | os arquivos | sim | RESOLVIDO em parte na FSOS-001 |
