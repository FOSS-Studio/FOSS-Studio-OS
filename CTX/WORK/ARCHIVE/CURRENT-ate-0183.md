# Trabalho atual até o patch 0183 (arquivado em 01/01; não vale como estado)


Atualizado em 01/01, base `ded818c`. Último patch entregue: **0183** (o próximo é 0184).

## Onde parou

**Agora (vale sobre tudo abaixo):** FSOS-008, etapa 3 (patch 0183), escolhida e aprovada pelo proprietário (01/01).
**Próxima ação:** ele gerar APK e `.osb`, criar um aparelho novo, instalar um app, atualizar o sistema e conferir que o
app continua. A linha Modelo (0182) está publicada; falta o relato. PIN: sem especificação.

**Antes:** componentes (FSOS-007). O proprietário pulou a comparação de núcleos e a
fixação do QEMU nos núcleos fortes e pausou o desempenho ("bora mexer em outra coisa"). Patch 0179: DatePicker (F-027).
**Próxima ação:** o proprietário gerar o `.osb`, ver o DatePicker na vitrine (página Seletores) e escolher o próximo
item. Vistos nas fotos, sem correção: PopupMenu corta o último item; pontos do ViewPager fora da caixa; texto do
CircleView fora do centro; "60%" do ProgressBar ilegível; ImageButton sem imagem. SeekBar não arrasta.

Provado no aparelho por relato do proprietário (29/12): teclado na tela (0149) e, depois, a barra Voltar e Início
(0150, "ta funcionando"). Antes: DRM, QEMU com GPU no APK e troca de app sem tela preta (27/12).

**Antes (pausado):** desempenho (R-009), a pedido do proprietário (31/12: "assim tá ruim"). Primeiro os números do app: o
que está lento, a tela escolhida e os registros do console. Para separar celular, emulador e sistema: `tools/bench.sh`
(0174), com números do celular: o KPTI custava caro e o
pacote agora leva `kpti=off` (ADR-0008, 0176); falta medir o sistema inteiro. No Termux, prender o QEMU nos 2 núcleos fortes deu quadros cerca de 27%
mais rápidos e inicialização sem ganho (1 rodada de cada). FSOS-008: etapas 1 e 2 provadas no QEMU do celular
(10 de 10); a etapa 3 (app Android) espera. FSOS-007 parada.

**Patch 0177:** o app soma os tempos de cada quadro e escreve no console, a cada 5 s, uma linha `app: tela:`.
Falta o proprietário gerar o APK e mandar as linhas. Decisão dele (31/12): o desempenho é tratado só no emulador
(app e QEMU), sem mexer no sistema. Isso vale sobre a recomendação abaixo de medir a criação do processo do app.

**Patch 0178:** Ajustes do app ganha "Núcleos do emulador" (1, 2 ou 4; padrão 1). Falta o proprietário comparar no
aparelho: boot, abertura de apps e linhas `dds: quadro`.

| Tarefa | Estado | Próxima ação da tarefa |
|---|---|---|
| FSOS-008 userdata | etapa 2 provada | etapa 3, quando o proprietário mandar |
| FSOS-007 estilo iOS (**foco**) | provado até o 0165 | DatePicker provado; escolher o próximo item |
| FSOS-006 framework | VALIDATION | ver a vitrine no aparelho e escolher o que corrigir |
| Lentidão (F-020, R-009) | pausada pelo proprietário (31/12) | nenhuma |

FSOS-004 (teclado) e FSOS-005 (botões) estão concluídas. O proprietário quer o necessário antes da IDE (P-001). Nenhum outro trabalho novo está aprovado. Um "continue" sem outra
instrução não autoriza começar uma recomendação: pergunte.

**Em discussão (27/12):** ferramenta para criar apps, `PROPOSALS/P-001-ferramenta-de-apps.md`. Registrar lá o que for
falado; nada aprovado para implementar.

**Próxima recomendação do projeto:** FSOS-008, etapa 3 (R-007), que esperava o desempenho. R-008 segue só no que
falta (barra de estado, avisos). A licença (R-002) ele mandou pular por enquanto.

## Pistas sobre a lentidão (`INFERRED`, não medidas)

- O fbdev do DRM descarrega a tela com atraso de HZ/20 no 6.6: o teto seria 20 quadros/s.
- O launcher faz `commit` da tela inteira a cada mudança (`system/launcher/launcher.cpp`), mesmo quando só um
  ícone muda; copiar só o que mudou reduz o DDS, o virtio-gpu e o VNC.
- Sem KVM, todo pixel escrito passa pelo TCG; o cliente VNC do app converte pixel a pixel (`core/Rfb.java`).

Histórico das tarefas encerradas: `WORK/ARCHIVE/`.
