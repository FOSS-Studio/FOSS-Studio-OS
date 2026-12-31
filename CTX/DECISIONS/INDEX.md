# Índice de decisões arquiteturais

**Estado inicial:** inventário pendente.

Este índice lista ADRs formalmente aceitos. A existência de um arquivo em `PROPOSALS/` ou de uma sugestão em conversa não o transforma em decisão.

| ID | Título | Estado | Data | Substitui | Caminhos afetados |
|---|---|---|---|---|---|
| ADR-0001 | Saída de tela do DDS pelo DRM/KMS, fbdev de reserva | ACCEPTED | 25/12 | — | `system/dds`, `etc/services` |
| ADR-0002 | Desenho por GL com um SO só; ajustes apenas no emulador | ACCEPTED | 26/12 | — | `tools/qemu-gl.sh`, futuro `system/dds` |
| ADR-0003 | Teclado na tela como serviço, texto pelo DDS | ACCEPTED | 28/12 | — | `system/dds`, `system/teclado` |
| ADR-0004 | Navegação por botões (systemui mínimo) | ACCEPTED | 29/12 | — | `system/systemui`, `system/dds`, `system/appsd` |
| ADR-0005 | Framework existente como biblioteca dos apps | ACCEPTED | 29/12 | — | `system/framework`, `system/render` |
| ADR-0006 | libcomponents.so.1, interface em C que só cresce | ACCEPTED | 29/12 | — | `system/framework`, `system/spawnd` |
| ADR-0007 | Disco de dados em ext4 com o `mke2fs` do e2fsprogs; BusyBox continua | ACCEPTED | 30/12 | — | `system/init`, `tools/build.sh` |
| ADR-0008 | `kpti=off` no pacote do emulador | ACCEPTED | 31/12 | — | `tools/osb.py` |

Onde o ADR-0005 diz `libfoss.so`, o nome que vale é `libcomponents.so.1` (ADR-0006).

## Decisões registradas fora da CTX

Ainda não são ADRs; valem como estão marcadas `[D]` na fonte. Uma IA não as muda sem proposta aprovada.
Transformá-las em ADR é escolha do proprietário.

| Assunto | Fonte |
|---|---|
| Um sistema só: o emulador não tem variante do OS | `docs/emulador.md`, "Regra" |
| Processos, uids fixos e DDS | `docs/estado-do-projeto.md`, seções 4 e 9; `docs/uids.md` |
| Protocolo do DDS | `docs/protocolo-dds.md` |
| Manifesto e formato `.app` | `docs/manifesto.md`, `docs/formato-app.md` |
| Sem teto global de memória; pressão tratada pelo `appsd` | `docs/estado-do-projeto.md`, seção 9 |
| Convenções de código (C++17 sem exceções, identificadores em inglês) | `docs/estado-do-projeto.md`, seção 6 |

## Regras

- Usar IDs sequenciais `ADR-0001`, `ADR-0002`, etc.
- Estados permitidos: `PROPOSED`, `ACCEPTED`, `REJECTED`, `SUPERSEDED`.
- Somente o proprietário pode aceitar ou rejeitar uma proposta.
- ADR `ACCEPTED` não deve ser editado para alterar sua decisão. Criar um novo ADR e referenciar `Supersedes: ADR-....`.
- A IA deve consultar o conteúdo dos ADRs aplicáveis, não apenas este índice.
- A primeira auditoria deve localizar decisões existentes fora da CTX antes de concluir que não há decisões prévias.
