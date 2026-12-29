# Trabalho atual

Atualizado em 29/12, base `1c8cd95`. Último patch entregue: **0158** (o próximo é 0159).

## Onde parou

Provado no aparelho por relato do proprietário (29/12): teclado na tela (0149) e, depois, a barra Voltar e Início
(0150, "ta funcionando"). Antes: DRM, QEMU com GPU no APK e troca de app sem tela preta (27/12).

**Agora:** FSOS-007, componentes no estilo do iOS: vendo os componentes com o proprietário, antes de programar.

| Tarefa | Estado | Próxima ação da tarefa |
|---|---|---|
| FSOS-007 estilo iOS (**foco**) | plano pronto | mostrar o grupo "listas, barras e navegação"; ver o HANDOFF dela |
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
