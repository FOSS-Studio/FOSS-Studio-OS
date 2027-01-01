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

## Ligação com o núcleo (`compositor.{h,cpp}`, `mapped_alloc.{h,cpp}`)

O `Compositor` entra no `Server` como `ActionSink` e vê toda ação do núcleo:

- `WindowCreated`/`WindowDestroyed`: cria e destrói a camada (faixa = `core_band_for(uid)`, a mesma
  que o `WELCOME` informou; flags opaca/segura do `CREATE_WINDOW`).
- `MOVE`, `SET_OPACITY`, `ANIMATE`: vão direto para a cena.
- `COMMIT`: só marca a janela e soma a área suja. O buffer só passa a ser o exibido em `frame()`,
  que chama `Core::on_present` e compõe **tudo o que chegou de uma vez**. Isso dá a atomicidade
  dos grupos `TXN_BEGIN`/`TXN_END`: a composição só roda fora de qualquer callback do `Server`.
  Dois commits da mesma janela no mesmo quadro somam as áreas sujas (a tela ainda mostra o quadro
  de antes dos dois).
- `SnapshotCopy`: copia o buffer exibido para o snapshot, passa a camada a mostrar a cópia e só
  então avisa o núcleo (`on_snapshot_done`), que solta os buffers. Janela fora do primeiro plano
  fica invisível; ao voltar mostra o snapshot até o primeiro quadro novo, que troca a camada
  inteira (o conteúdo veio de outro buffer) e solta o snapshot.
- O núcleo solta buffers por conta própria (dois `RESIZE` seguidos, janela recolhida sem
  snapshot). Depois de cada ação o compositor confere se o buffer que a camada mostra ainda é o
  exibido, o antigo ou o snapshot da janela; se não for, a camada fica **sem buffer** em vez de
  apontar para memória devolvida. Esse caso (um buffer lido depois de liberado) foi achado por um
  teste de sequência aleatória sob ASan. Efeito visível [?]: depois de dois `RESIZE` sem commit
  no meio a janela some até o app mandar o primeiro quadro novo.

Ritmo: `wait_ms(agora)` diz em quantos ms chamar `frame()` (o período da tela; -1 = nada a
fazer, o laço pode dormir no `epoll`). O laço do DDS é: `poll`; se `due`, `frame` + `copy_rects`;
`run_actions` (o núcleo gera `BUFFER_RELEASED` dentro de `frame`).

`MmapAllocator` é o `MemfdAllocator` com o buffer mapeado `MAP_SHARED` leitura/escrita no DDS. O
handle continua `fd + 1`, então o `Server` segue entregando o fd ao app. Os selos do memfd
(encolher/crescer) impedem o app de causar `SIGBUS` no DDS ao reduzir o arquivo.

## O processo (`ddsd.{h,cpp}`, `main.cpp`, `fbout.{h,cpp}`)

```
dds <fb> <socket> <ctl_socket> [<arquivo_de_uids>]      # ex.: dds /dev/fb0 /dev/socket/dds /dev/socket/dds-ctl
```

- **Saída DRM (R-009):** `<fb>` aceita uma lista em ordem de preferência; o `etc/services` passa
  `/dev/dri/card0,/dev/fb0`. No DRM (`drmout.*`) há um buffer "dumb" mapeado como memória comum e `DIRTYFB`
  com as áreas sujas. Sem o deferred IO do fbdev, não há uma falha de página por página a cada quadro. Se
  qualquer passo falhar, usa o fbdev. Um buffer só: no virtio-gpu a tela só muda no `DIRTYFB`; em hardware
  que lê o buffer direto pode haver rasgo, como no fbdev. A linha do quadro diz `enviar C ms`.
  Testado no QEMU x86_64 com virtio-gpu (kernel 6.8), uid 1000.
- **Subida:** abre a tela, confere o formato, cria `MmapAllocator`, `Core` (tela e taxa do fb),
  `Scene`, `Compositor` e `Server`, escuta nos dois sockets e marca a tela inteira suja: o primeiro
  quadro pinta tudo de preto.
- **Tela de boot (`bootanim.*`, patch 0180):** "FOSS-Studio" surge borrado e 40% maior, encolhe e fica
  nítido em 1,2 s. É uma camada opaca da cena na faixa 1000 (toque não atravessa). Sai quando um app (faixa 300, na prática o
  launcher) mostra um quadro e a animação terminou há 0,4 s, ou depois de 30 s. O texto é uma máscara pronta,
  `boot_text.h`, gerada por `tools/boot_text.py`. Os tempos são [P]. O uid do appsd vem de `etc/uids` (linha `appsd`); sem a linha o log
  avisa e vale 1002. Log em stderr: `dds: tela 1024x768 32bpp (r16:8 g8:8 b0:8) 60000 mHz`.
- **Log da vida da janela (`watch_windows`):** uma linha por fato, a cada turno: `dds: janela N criada (uid U)`,
  `janela N viva|recolhendo|recolhida` (muda de estado), `janela N mostrou um quadro (quadros do dds: K)` (quando o
  quadro exibido passa de nenhum para algum, inclusive depois de buffers novos) e `janela N fechada`. É o jeito de
  saber, pelo console, se o DDS recebeu e mostrou o quadro de um app. Até 32 janelas acompanhadas. Com `log_fd < 0` não há trabalho.
- **Tempos (R-009):** as linhas de janela criada, quadro mostrado e fechada terminam em `, N ms apos o toque`
  (desde o último dedo que levantou, até 30 s). Todo quadro de meia tela ou mais gera
  `dds: quadro K: compor A ms, copiar B ms (P px, F falhas de pagina)`. Cada dedo que levanta gera
  `dds: toque solto`, e o `appsd` registra o pedido de abrir e a criação do processo. A cópia ao fb não inclui o envio pelo kernel ao virtio-gpu
  nem o VNC, que acontecem depois.
- **Turno (`Ddsd::step`):** espera no `epoll` até o menor entre o pedido do compositor
  (`wait_ms`) e 2 s (teto para o sinal de parada, [P]); atende os sockets; se há quadro na hora,
  `frame` + cópia convertida das áreas sujas + `run_actions`. Sem commit, animação ou área suja o
  processo dorme.
- **Formato do fb (`fb_format_from`):** só truecolor, 16/24/32 bpp, canais de 1 a 8 bits que cabem na
  palavra e não se sobrepõem, sem `nonstd`, sem pan (`xoffset`/`yoffset` 0). Qualquer outra coisa
  recusa a subida com `dds: nao abri ...`. A conversão descarta o alfa (as camadas já são
  pré-multiplicadas e o fundo é preto opaco): 32 bpp em BGRA copia direto, 32 bpp em RGBA troca R e
  B, o resto (565, 1555, 888...) vai pelo caminho genérico, que trunca cada canal (sem dithering
  [P]). Os bits sem canal (o byte do alfa) ficam indefinidos. Supõe little-endian.
- **Taxa:** vem do `pixclock` e das margens do `fb_var_screeninfo`; sem `pixclock` ou fora de 20 a
  240 Hz vale 60 Hz [P]. O fbdev não avisa o vsync [?]: o quadro é cronometrado pelo relógio, então
  pode haver tearing que só aparece em tela real.
- **Teste:** `tests/test_ddsd.cpp` sobe o DDS inteiro com um fb em memória (BGRA e RGB565) e um
  cliente de verdade pelo socket: cria janela, desenha no memfd, `COMMIT`, `MOVE` e desconecta; confere
  o pixel convertido, o preto em volta, o padding da linha intacto e que a janela some com o cliente.
  `tests/test_fbout.cpp` cobre a leitura do formato, a conversão (pixel conhecido, retângulo, fuzz
  rápido contra genérico) e as recusas.

## Biblioteca cliente e app de prova (`client.{h,cpp}`, `demo.{h,cpp}`, `demo_main.cpp`)

`DdsClient` é o que um app usa para ter janelas: `connect_to` (HELLO e WELCOME), `create_window`
(devolve o id e mapeia os 3 buffers), `acquire`/`commit` (a posse dos buffers segue o protocolo:
`commit` tira o buffer do app na hora e `BUFFER_RELEASED` devolve), `request_frame`, `move`,
`set_opacity`, `animate`, `resize`, `begin_txn`/`end_txn`, `destroy_window`, e `pump(timeout)` para
tratar o que chegou (`take_frame`, `reclaimed`, `take_trim`, `error`). Pontos de projeto:

- **Várias janelas por conexão (até 8).** Um uid de app só pode ter **uma** conexão no DDS
  (`kConnsPerAppUid`), então o app que quer duas janelas as cria na mesma conexão. Os ids das janelas
  vêm do DDS e valem no DDS inteiro.
- Uma thread só; nada bloqueia além do `timeout_ms` pedido. O `fd()` serve para o `epoll` do app.
- A biblioteca recusa antes de enviar o que o DDS recusaria (buffer sem posse, área fora do buffer,
  tamanho fora de 1..16384, `MOVE`/`ANIMATE` fora da faixa), em vez de tomar `ERROR` e ser desconectada.
- Mensagem inválida, EOF ou buffers que não servem (`stride` curto, memfd menor que o dito) fecham a
  conexão; fd recebido sem uso é sempre fechado.
- O app não precisa cooperar para a memória cair: em segundo plano o DDS manda `BUFFERS_RECLAIMED`,
  a biblioteca desmapeia e `acquire`/`commit` passam a falhar até o `WINDOW_BUFFERS` novo (volta ao
  primeiro plano).

`ddsdemo [<segundos> [<socket>]]` (padrão 20 s) é o app de prova: uma janela opaca de tela cheia com
um degradê e uma caixa translúcida listrada que o DDS anima sozinho (posição com ease, opacidade e
escala, em transação) e que o app redesenha a cada `FRAME`. Mostra de uma vez camadas, mistura,
oclusão, animação no DDS, buffers triplos e o ritmo de FRAME. Ao sair destrói as janelas e a tela
volta ao preto.

`tests/test_client.cpp` roda o DDS de verdade numa thread (fb em memória) e usa a biblioteca e o
`ddsdemo` por socket: conexão que não responde ou responde lixo, desenho e commit, posse dos
buffers, `BUFFER_RELEASED`, `FRAME`, `MOVE`, opacidade, `RESIZE`, recolher e voltar pelo canal do
appsd, até 8 janelas na conexão (a nona é recusada), destruir, vazamento de fd e o demo inteiro.

**No QEMU (prova, feita em 15/12 [F]):** `etc/services` já sobe o DDS novo (`/system/dds/dds`) e o `appsd` com o
`dds-ctl`. Como o celular não abre a janela gtk do `tools/run.sh`, a prova usa `tools/run-shot.sh`:
QEMU sem janela, o console do sistema e o monitor do QEMU no mesmo terminal (`Ctrl+A` e `C`
alternam; `Ctrl+A` e `X` saem). Passos: `tools/build.sh`, `tools/rootfs-noroot.sh`,
`tools/run-shot.sh`; no console esperar `dds: tela WxH ...`; no shell (root, uid 0 é de sistema e
cai na faixa 500, visível sem o `appsd`) `ddsdemo 60 &`; `Ctrl+A` `C` e no monitor
`screendump /caminho/foto1.ppm` (de novo uns segundos depois para ver a caixa em outro lugar);
`Ctrl+A` `C` volta ao console. Esperado: fundo azul em degradê e uma caixa laranja translúcida
com listras que vai e volta na tela, ficando mais transparente e maior na ida; ao fim do demo a
tela volta ao preto.

O DDS antigo (`system/server/dds.c`, outro protocolo) foi removido depois da prova.

A entrada (toque e teclado, `inputd`) está em `docs/inputd.md`. O `ddsdemo` reage a ela: o dedo no
fundo leva a caixa, um toque na caixa alterna a opacidade, `ESC` sai. Falta: o resto do que está em
docs/estado-do-projeto.md.
