# Launcher (tela inicial) [P, 18/12]

O launcher é um **app comum** (uid de app, Landlock e seccomp como qualquer outro), reconhecido pelo
`appsd` por `data/system/home` (o uid escolhido) mais `[action.home]` no manifesto [D]. Fica em
`system/launcher/`, escrito em C++ direto no `DdsClient`, sem o framework antigo (que ainda está no
protocolo velho).

## O que a versão 0 faz

- Conecta no DDS, cria **uma janela opaca de tela cheia** e desenha: fundo em degradê, uma grade de apps
  (quadrado arredondado de cor estável por uid, com a inicial do nome, e o nome embaixo, cortado com
  "..." se não cabe) e, sem nenhum app, o aviso "Nenhum app instalado".
- **Lista de apps:** pede ao `appsd` (`LIST`, ver `docs/appsd.md`), a cada 5 s e na partida. Só redesenha se a
  lista mudou. O launcher não aparece na própria lista. Sem conexão com o `appsd`, reconecta no ciclo
  seguinte.
- **Toque:** soltar sem ter andado mais de 16 px é um toque no app sob o dedo e manda `OPEN`. Andar mais que
  isso vira arraste e rola a grade (o toque não acontece). O primeiro dedo vale; os outros são ignorados. Enquanto o
  dedo está embaixo, a célula fica mais clara.
- **O resultado do `OPEN`** (negado, não instalado, processo não criado) chega e é guardado, mas ainda não
  aparece na tela: precisa do `systemui` (avisos) [?].
- Texto com `stb_truetype` (`system/render/stb_truetype.h`, o mesmo do `render.c`) e a fonte DejaVu Sans em
  `apps/br.foss.launcher/current/share/` (o Landlock deixa o app ler a própria pasta). Sem a fonte o
  launcher sobe mesmo assim, só com os quadrados.

## Arquivos

| Arquivo | Papel |
|---|---|
| `grid.*` | contas da grade (colunas, células, rolagem, acerto do toque); sem estado |
| `gesture.*` | toque -> gesto (toque ou rolagem), um dedo |
| `text.*` | fonte, UTF-8 seguro (byte torto vira `?`), medida, reticências, cache de glifos |
| `view.*` | desenho da tela inicial em memória BGRA pré-multiplicada |
| `applink.*` | o cliente do `appsd` (`LIST` bloqueante por pergunta, `OPEN` que só envia) |
| `launcher.cpp` | o laço: lista, desenho, entrada |

## Como entra na imagem

`tools/build.sh` compila (estático, aarch64) e `tools/rootfs-noroot.sh` instala como `br.foss.launcher`, uid
**10001**, nome "Launcher", como app do sistema (`/system/apps`), grava `/system/data/system/home` com `10001` e põe a fonte. Com `WITH_DEMO_APPS=1` instala também 12 apps de demonstração (o `system/demoapp`, nomes diferentes, uids 10010 a 10021) para encher a grade; fora isso o rootfs não os tem. O `demoapp` abre em tela cheia, numa cor que depende do uid, com o uid em dígitos grandes, e **fecha ao soltar o dedo**: é o jeito de voltar ao launcher por enquanto (o `appsd` devolve a frente ao launcher quando o app da frente morre). Sem permissão nenhuma e sem fonte; `make test` em `system/demoapp` (desenho + executável contra um DDS de verdade). Quem abre é o `appsd`, sozinho (seção "O launcher abre sozinho" em `docs/appsd.md`); o `appctl open 10001` continua valendo.

## devhost: o sistema sem QEMU [F]

`system/launcher/devhost.cpp` roda o **DDS de verdade e o launcher de verdade** como processos comuns, sem emular
CPU: a tela do DDS fica na memória e aparece numa janela X11 (Termux:X11 no celular); o clique vira toque no DDS.
O `appsd` é de mentira (`fakeappsd.h`: lista N apps e anota o `OPEN`). Serve para ver e tocar na grade e para
medir o peso do sistema sem a emulação. Não testa `spawnd`, `appsd`, uids, Landlock nem seccomp.

    cd system/launcher && make build/devhost build/launcher
    DISPLAY=:0 build/devhost                       # janela; fechar encerra
    build/devhost --headless --seconds 5 --ppm tela.ppm
    opções: --size LxA (480x800) --apps N (12) --scale K --seconds S --tap-cell N --check

No fim imprime o tempo do primeiro quadro do launcher e o tempo médio de um quadro do DDS. Medido no PC (x86,
nativo): primeiro quadro em ~20 ms, contra ~5 s dentro do QEMU (TCG) no celular. `make test-devhost` confere sem X
e, se existir `xvfb-run`, com X de mentira e um toque entrando pelo `XSendEvent` (tem de virar `OPEN`).

## Testes [F]

`make test` em `system/launcher`: grade, gesto, texto, desenho, cliente do `appsd` (contra um servidor de
mentira, com timeout, queda, lixo e servidor que não avança) e **ponta a ponta**: o executável de verdade
contra um DDS de verdade (tela na memória) e um `appsd` de mentira. Esse teste prova a grade na tela,
toque -> `OPEN` com o uid certo, arraste que rola (e o toque seguinte cai no app que passou a estar
ali), lista vazia e fonte ausente. Com `DUMP_PPM=arq.ppm` o teste grava a tela para olhar.

## Limites conhecidos [?]

- Sem ícone próprio de app (a inicial e a cor são calculadas); onde o ícone mora no pacote ainda não foi decidido.
- A janela não acompanha mudança de tamanho da tela (`take_screen_changed` é ignorado).
- Sem inércia na rolagem, sem páginas, sem busca, sem tecla (o teclado do QEMU não faz nada aqui).
- Nome só no idioma padrão do manifesto; sem tradução.
- 256 apps no máximo na lista (`kMaxApps`).
- Medidas em pixels fixos (16 px de folga do toque, 150 px por célula): sem densidade de tela ainda.
- Provado em 20/12 [F]: no QEMU o `appsd` abre o launcher sozinho (uid 10001, pelo `spawnd`) e a grade aparece sem toque; o primeiro quadro leva cerca de 5 s (log do dds: janela criada aos 13,2 s, primeiro quadro aos 18,1 s), porque o TCG é lento. No celular, nativo (`devhost`), 23 ms. **Ainda não provado:** toque no QEMU (só no `devhost`) e abrir um app de verdade pela grade.
- Quando o DDS entrega buffers novos (FOREGROUND depois de BACKGROUND), o quadro da geração antiga não conta; o launcher percebe pela `generation` e redesenha sozinho (`test_e2e` cobre).
