# Trabalho atual

Atualizado em 31/12, base `7034677`. Último patch entregue: **0170** (o próximo é 0171).

## Onde parou

Provado no aparelho por relato do proprietário (29/12): teclado na tela (0149) e, depois, a barra Voltar e Início
(0150, "ta funcionando"). Antes: DRM, QEMU com GPU no APK e troca de app sem tela preta (27/12).

**Agora:** FSOS-008 (userdata): etapa 1 (apps de sistema separados) entregue no 0169 e no 0170 (F-023); provar no aparelho e fazer a
etapa 2 (disco de dados), `WORK/ACTIVE/FSOS-008/HANDOFF.md`. FSOS-007 parada; até o 0165 provado no aparelho.

| Tarefa | Estado | Próxima ação da tarefa |
|---|---|---|
| FSOS-008 userdata (**foco**) | etapa 1 entregue | provar no aparelho; etapa 2 |
| FSOS-007 estilo iOS | provado até o 0165 | nada aprovado |
| FSOS-006 framework | VALIDATION | ver a vitrine no aparelho e escolher o que corrigir |
| Lentidão (F-020, R-009) | em andamento | tempo de criar o processo do app |

FSOS-004 (teclado) e FSOS-005 (botões) estão concluídas. O proprietário quer o necessário antes da IDE (P-001). Nenhum outro trabalho novo está aprovado. Um "continue" sem outra
instrução não autoriza começar uma recomendação: pergunte.

**Em discussão (27/12):** ferramenta para criar apps, `PROPOSALS/P-001-ferramenta-de-apps.md`. Registrar lá o que for
falado; nada aprovado para implementar.

**Próxima recomendação do projeto:** R-009 (lentidão): medir o tempo de criar o processo do app. R-008 segue só no que
falta (barra de estado, avisos). A licença (R-002) ele mandou pular por enquanto.

## Pistas sobre a lentidão (`INFERRED`, não medidas)

- O fbdev do DRM descarrega a tela com atraso de HZ/20 no 6.6: o teto seria 20 quadros/s.
- O launcher faz `commit` da tela inteira a cada mudança (`system/launcher/launcher.cpp`), mesmo quando só um
  ícone muda; copiar só o que mudou reduz o DDS, o virtio-gpu e o VNC.
- Sem KVM, todo pixel escrito passa pelo TCG; o cliente VNC do app converte pixel a pixel (`core/Rfb.java`).

Histórico das tarefas encerradas: `WORK/ARCHIVE/`.
