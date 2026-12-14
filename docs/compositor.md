# Compositor do DDS: a cena

`system/dds/scene.{h,cpp}` e `blend.h`. Só a composição, sem socket, sem memfd e sem relógio: quem
chama entrega o ponteiro de cada buffer e o horário. O resto (ligar o núcleo do DDS, o `/dev/fb0`
e o `main`) vem em outro patch.

## De onde veio o desenho

Páginas oficiais consultadas em 12/2026:
- [SurfaceFlinger e WindowManager](https://source.android.com/docs/core/graphics/surfaceflinger-windowmanager) [F]:
  o SurfaceFlinger "só acorda para aceitar buffers entre as atualizações da tela"; no VSYNC olha
  as camadas, usa o buffer novo se houver e **reaproveita o anterior se não houver**; isso
  "minimiza memória e evita rasgo". Pergunta ao HWC como compor e compõe sozinho só as camadas
  marcadas para "client composition".
- O protocolo (`docs/protocolo-dds.md`) já tinha as regras de enquadramento (a janela só troca de
  buffer no quadro, transações em grupo); o compositor segue elas.

O que isso virou aqui [D]:
- Só se compõe o que mudou (**dano**), nunca a tela inteira. Sem dano, `compose` não toca em nada
  e o DDS pode dormir até o próximo evento.
- **Oclusão**: uma camada opaca, com opacidade 255 e cobrindo o retângulo sujo inteiro, esconde
  tudo abaixo dela; as de baixo nem são desenhadas.
- O fb **nunca é lido** (leitura de memória de vídeo é lenta): compõe-se num buffer em RAM e
  `copy_rects` copia ao fb só as colunas e linhas sujas.
- A hierarquia de hardware (overlay planes do HWC) fica de fora: não há contrato com o kernel
  [?]. Se existir depois, a cena já diz o que está opaco e o que mudou.

## Cena

- Uma camada por janela: `create`, `set_buffer` (o buffer exibido), `damage_layer` (área do
  buffer que o app mexeu, como o COMMIT), `set_visible`, `set_band`, `raise`, `move`,
  `set_opacity` (0 a 255), `set_scale` (milésimos, em torno do centro), `destroy`.
- Ordem de desenho: faixa e, dentro dela, ordem de chegada ou de `raise`.
- Animação: `animate(id, prop, alvo, duração, curva, agora)` para posição, opacidade e escala;
  parte do valor de agora, a nova da mesma propriedade substitui a anterior, `advance(agora)` anda
  e suja o que mudou. Curvas: linear e ease-in-out (3t²−2t³ em Q16).
- Pixel: BGRA de 32 bits pré-multiplicado. Camada com a flag opaca ignora o alfa do buffer (XRGB).
  Contas em inteiros, dois canais por palavra, exatas (`x·m/255` arredondado), com soma saturada:
  um buffer que viola o pré-multiplicado não vaza cor para o canal vizinho.
- Escala: bilinear, passo fixo em Q16, mistura vertical uma vez por linha de destino.
- Dano: até 8 retângulos por quadro; passando disso, o par que menos área nova cobre se funde.

## Prova

`tests/test_blend.cpp` confere cada operação contra a conta simples em todos os valores.
`tests/test_scene.cpp` tem casos pequenos com pixels conferidos e um **fuzz**: 40 rodadas de 150
operações aleatórias (criar, mover, opacidade, visibilidade, faixa, raise, dano de buffer, troca
de buffer, animação, destruir) comparando o quadro composto de forma incremental com um
renderizador de referência que redesenha a tela inteira, de trás para a frente, sem dano nem
oclusão.

Medida [F, só x86 numa VM compartilhada, gcc 13, `-O2 -ftree-vectorize`]: tela 1080x2400, duas
camadas de tela cheia (uma opaca, uma translúcida): ~5 ms por quadro; com opacidade 128: ~8 ms;
camada de cima a 90% de escala: ~27 ms. A escala em tela cheia **não cabe em 16 ms** nesta
medida [?]: é o primeiro candidato a NEON à mão, e a animação de abrir/fechar app pode usar um
tamanho menor de camada. Nada disso foi medido em aarch64 ainda.
