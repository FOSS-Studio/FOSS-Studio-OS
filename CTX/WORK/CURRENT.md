# Trabalho atual

Atualizado em 25/12, base `70d0a3824235ced8abdb88cc22f7588a2efbb1a4`. Último patch entregue: **0136** (o próximo é 0137). Em 25/12 o proprietário
pediu a passagem do trabalho.

## Onde parou

Publicado até a base acima (0121 a 0126): o QEMU vai dentro do APK e liga o sistema no celular (FSOS-003); achados
do app corrigidos e testados pelo proprietário; cursor do fbcon desligado (tela parada: 5 → 0 quadros/s no
aparelho); `draw_home` mais rápido. O proprietário rodou `tools/dev.sh build` com o 0126 e gerou `~/foss.osb`
novo; **ainda não disse** se importou e quantos quadros deu.

| Tarefa | Estado | Próxima ação da tarefa |
|---|---|---|
| Lentidão da tela (F-020, R-009), pedida pelo proprietário em 25/12 | em andamento | ADR-0002, etapa 2: `tools/gl-bundle.sh`, `tools/dev.sh build`, `tools/qemu-gl.sh test` e conferir a linha `gltest: desenhando com: virgl`. Pendente: acelerar a abertura de apps |
| FSOS-002 (app Android) | VALIDATION | o proprietário diz se a aparência das telas bate com o desenho |
| FSOS-001 (CTX) | VALIDATION | o proprietário revisa e aprova o desenho |

Nenhum outro trabalho novo está aprovado. Um "continue" sem outra instrução não autoriza começar uma
recomendação: pergunte.

**Próxima recomendação do projeto:** R-009 (medir antes de otimizar mais). Depois, R-008 (início e voltar): falta o
proprietário escolher barra ou gestos. A licença (R-002) ele mandou pular por enquanto.

## Pistas sobre a lentidão (`INFERRED`, não medidas)

- O fbdev do DRM descarrega a tela com atraso de HZ/20 no 6.6: o teto seria 20 quadros/s.
- O launcher faz `commit` da tela inteira a cada mudança (`system/launcher/launcher.cpp`), mesmo quando só um
  ícone muda; copiar só o que mudou reduz o DDS, o virtio-gpu e o VNC.
- Sem KVM, todo pixel escrito passa pelo TCG; o cliente VNC do app converte pixel a pixel (`core/Rfb.java`).

Detalhes das tarefas: `WORK/ACTIVE/FSOS-001/HANDOFF.md` e `WORK/ACTIVE/FSOS-002/HANDOFF.md`.
