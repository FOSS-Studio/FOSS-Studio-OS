# Trabalho atual

Atualizado em 28/12, base `c14113c`. Último patch entregue: **0149** (o próximo é 0150).

## Onde parou

Publicado até a base (0127 a 0143), conferido no aparelho por relato: saída DRM; QEMU com a GPU do celular no APK;
`gltest` na Mali; DDS na GPU sem ganho claro (desligado, `fsos.gl=1`); troca de app sem tela preta, confirmada em
27/12, com dez apps abertos de uma vez (o último em cerca de 11 s).

| Tarefa | Estado | Próxima ação da tarefa |
|---|---|---|
| FSOS-004 teclado | validação | provar no aparelho (campo nos apps de demonstração) |
| Lentidão (F-020, R-009) | em andamento | tempo de criar o processo do app |

FSOS-004 (teclado, etapas 1 e 2) aprovada em 28/12. O proprietário quer o necessário antes da IDE (P-001). Nenhum outro trabalho novo está aprovado. Um "continue" sem outra
instrução não autoriza começar uma recomendação: pergunte.

**Em discussão (27/12):** ferramenta para criar apps, `PROPOSALS/P-001-ferramenta-de-apps.md`. Registrar lá o que for
falado; nada aprovado para implementar.

**Próxima recomendação do projeto:** R-008 (início e voltar): falta o proprietário escolher barra ou gestos. Depois,
processo de app pronto antes do toque e ignorar toques enquanto um app abre (sugeridos, não aprovados). A licença
(R-002) ele mandou pular por enquanto.

## Pistas sobre a lentidão (`INFERRED`, não medidas)

- O fbdev do DRM descarrega a tela com atraso de HZ/20 no 6.6: o teto seria 20 quadros/s.
- O launcher faz `commit` da tela inteira a cada mudança (`system/launcher/launcher.cpp`), mesmo quando só um
  ícone muda; copiar só o que mudou reduz o DDS, o virtio-gpu e o VNC.
- Sem KVM, todo pixel escrito passa pelo TCG; o cliente VNC do app converte pixel a pixel (`core/Rfb.java`).

Histórico das tarefas encerradas: `WORK/ARCHIVE/`.
