# Protocolo do DDS, rascunho 0.8

Compositor e gerente de janelas. Recebe buffers de apps, empilha por papel
(uid) e compõe na tela. Recebe a entrada pronta do inputd (toque e teclado, seção "Entrada") e só
escolhe a janela de cada evento; não interpreta gestos.

Tudo little-endian. Marcas: [D] decidido, [P] proposta, [?] não conferido.

## Transporte [D]

- Socket `SOCK_SEQPACKET` em `/dev/socket/dds`; cada send é uma mensagem.
- Modo 0666 (todo app precisa conectar); a defesa é a identidade e as cotas [D].
- Identidade: `SO_PEERCRED` (uid vem do kernel). O cliente nunca informa uid,
  faixa de empilhamento nem z-order.
- Sockets não bloqueantes, `epoll`, fila de saída limitada por cliente. Cliente
  que não lê é desconectado.
- Descritores só por `SCM_RIGHTS`, só nas mensagens que dizem ter fds.

## Cabeçalho de toda mensagem (8 bytes)

| Off | Tam | Campo |
|---|---|---|
| 0 | 4 | tipo |
| 4 | 4 | tamanho total, cabeçalho incluso (8 a 256) |

Tipo desconhecido, tamanho errado para o tipo, fds a mais ou a menos, ou
mensagem fora de estado: o DDS manda `ERROR` e desconecta [D]. Sem tentar
adivinhar.

## Formato de pixel [D]

BGRA de 32 bits, pré-multiplicado, único formato. O render.c passa a gerar
isso direto (hoje gera RGBA): mistura de retângulos, mistura de glifos e
carregador de PNG (converte e pré-multiplica uma vez, ao carregar) [P].
`stride` é múltiplo de 64 bytes.

## Mensagens do app para o DDS

| Tipo | Nome | Corpo | Efeito |
|---|---|---|---|
| 1 | HELLO | u32 versão (2), u32 caps (0) | abre a sessão; obrigatório primeiro |
| 2 | CREATE_WINDOW | u32 largura, u32 altura, u32 flags | cria a janela (flag 1 = opaca, flag 2 = segura: fora de qualquer captura) |
| 3 | RESIZE | u32 largura, u32 altura | novos buffers (nova geração) |
| 4 | TXN_BEGIN | nada | começa uma transação |
| 5 | TXN_END | nada | aplica tudo junto no próximo quadro |
| 6 | COMMIT | u32 geração, u32 buffer, i32 x, i32 y, u32 l, u32 a, u32 flags (1 = traz fence) | "terminei de desenhar" |
| 7 | MOVE | i32 x, i32 y | posição |
| 8 | SET_OPACITY | u32 0 a 255 | opacidade da janela inteira |
| 9 | ANIMATE | u32 propriedade, i32 alvo_x, i32 alvo_y, u32 duração_ms, u32 curva | animação executada no DDS |
| 10 | REQUEST_FRAME | nada | pede um FRAME no próximo vsync |
| 11 | PONG | u32 nonce | resposta ao PING |
| 12 | DESTROY_WINDOW | nada | fecha a janela |
| 13 | RELEASE_UNUSED | nada | devolve os buffers que o app não está usando, ficando com 1 (janela de fundo) |

- `COMMIT`: (x, y, l, a) é a área suja, dentro do buffer. Com flag 1 vem um fd
  de `eventfd`; o DDS só lê o buffer depois de ele ficar legível (via epoll,
  sem bloquear). Sem flag, vale a ordem das mensagens. O fence fica no protocolo [D].
- `ANIMATE`: propriedade 1 = posição, 2 = opacidade (alvo_x), 3 = escala em
  1/1000 (alvo_x). Curvas 0 linear, 1 ease-in-out [P]. Nova animação da mesma
  propriedade substitui a anterior.
- Transação: máximo de 16 mensagens entre BEGIN e END (só 6 a 9); mais que isso
  é erro. Fora de transação, cada mensagem é uma transação implícita [D].
- Até 8 janelas por uid (somadas entre conexões) [D]. A nona dá ERROR 7.

## Mensagens do DDS para o app

| Tipo | Nome | Corpo | Efeito |
|---|---|---|---|
| 101 | WELCOME | u32 versão, u32 id_da_tela (0), u32 tela_l, u32 tela_a, u32 refresh_mHz, u32 faixa, u32 buffers (3) | resposta ao HELLO |
| 102 | WINDOW_BUFFERS | u32 geração, u32 l, u32 a, u32 stride, u32 n + 3 fds memfd | entrega os buffers |
| 103 | BUFFER_RELEASED | u32 geração, u32 buffer | o app pode desenhar de novo |
| 104 | FRAME | u32 seq, u64 instante_alvo_ns | "desenhe agora" (resposta a REQUEST_FRAME) |
| 105 | PING | u32 nonce | cliente travado? |
| 106 | ERROR | u32 código | recusa; o DDS desconecta em seguida |
| 107 | SCREEN_CHANGED | u32 tela_l, u32 tela_a, u32 rotação, u32 refresh_mHz | a tela mudou; cada app responde com RESIZE [P] |
| 108 | TRIM | nada | pede ao app que devolva buffers (pressão de memória) [P] |
| 110 | TOUCH | u32 janela, u32 dedo (0 a 9), u32 fase, i32 x, i32 y, u64 tempo_ns | toque na janela; x e y em pixels da janela, podem sair dela [P] |
| 111 | KEY | u32 janela, u32 código (1 a 767), u32 estado, u32 modificadores, u64 tempo_ns | tecla na janela em foco [P] |

## Texto e teclado na tela (ADR-0003)

| Tipo | Nome | Sentido | Corpo |
|---|---|---|---|
| 13 | TEXT_FOCUS | app → DDS | u32 janela, u32 ligado (0 ou 1) |
| 14 | TEXT_INPUT | teclado → DDS | u32 codepoint (só o uid 1008) |
| 112 | TEXT | DDS → app | u32 janela, u32 codepoint |
| 113 | KEYBOARD | DDS → app | u32 janela, u32 altura coberta (0 = sem teclado) |
| 114 | TEXT_SHOW | DDS → teclado | u32 mostrar (0 ou 1) |
| 15 | NAV_BACK | barra → DDS | vazio (só o uid 1007; ver `docs/systemui.md`) |

`WELCOME` informa a altura da tela sem a faixa da barra, menos para o uid 1007.

Codepoint: 8 (apagar), 10 (enter) ou um caractere; outros controles e substitutos são recusados. Ver
`docs/teclado.md`. A versão do protocolo continua 2 (só há mensagens novas).

## Buffers [D]

- 3 por janela (triple buffering). O DDS cria os `memfd`, define o tamanho
  (`stride * altura`), aplica `F_SEAL_SHRINK | F_SEAL_GROW | F_SEAL_SEAL` e só
  então envia. O DDS mapeia só leitura. Não existe buffer vindo do cliente.
- Posse: no início o app tem os três (0, 1, 2). `COMMIT` entrega o buffer ao
  DDS; `BUFFER_RELEASED` devolve. Commit de buffer que o app não tem: ERROR.
- Mailbox: se há commit pendente e chega outro, o mais novo vale e o pendente
  antigo é devolvido na hora.
- `RESIZE`: nova geração, buffers novos. Os antigos só são liberados depois do
  último quadro que os usa. Commit com geração antiga é ignorado e o buffer
  devolvido.
- Contas de tamanho em 64 bits com checagem de estouro [P].

## Empilhamento [D]/[P]

- Faixas (de /etc/dds-bands, `uid faixa`; apps de 10000 a 19999 = 300) [P]:
  100 fundo, 200 início, 300 apps, 400 teclado, 500 barras, 600 sobreposições do
  sistema, 700 bloqueio, 800 erros críticos, 900 cursor. O launcher é app comum
  (faixa 300, [D] 30/11); a faixa 200 fica sem dono por enquanto.
- Só o sistema desenha acima de apps. A moldura de popup é sempre do sistema.
- Dentro da faixa 300, só a janela do app em primeiro plano é visível. Quem diz
  qual é o primeiro plano é sempre o appsd (o DDS nunca decide sozinho) [D], por um canal de controle (socket
  `/dev/socket/dds-ctl`, só o uid do appsd; formato em "Canal de controle (revisão 0.7)") [D].
- Janelas de bloqueio e PIN não podem ser cobertas por apps nem capturadas [P].

## Composição e desempenho [P]

- Back buffer em RAM da tela inteira; compõe só a área suja e copia só as linhas
  sujas para o `fb`. O DDS **nunca lê o framebuffer** (costuma ser lento).
- Oclusão: o que está sob janela opaca não é desenhado. Janela opaca sem
  opacidade, em escala 1:1, vai por `memcpy`; o resto mistura por pixel (NEON
  depois).
- Sem quadro pedido e sem mudança, o DDS dorme no `epoll`.
- Ritmo: temporizador na taxa da tela (o vsync real do fbdev depende do driver
  [?]; com DRM melhora). O FRAME segue esse ritmo.
- Animações avançam no DDS, por quadro, sem o app.
- GPU e composição por hardware: fora do escopo, lugar reservado no desenho.

## Decisões da revisão 0.3 [D]

- Cursor: sempre do sistema, faixa 900 reservada; fora deste protocolo por enquanto.
- Captura de tela: só o uid do systemui, pelo canal de controle. Janelas seguras
  (flag 2) ficam fora da captura; bloqueio e PIN são seguras sempre. Captura por
  apps de terceiros fica fora do v1.
- Uma tela só no v1; o id_da_tela do WELCOME vale 0 e as mensagens de janela não
  têm campo de saída (estender exige versão nova).
- Memória de buffers: cota por uid = o maior entre 48 MB e 4 telas cheias
  (largura × altura × 4 × 4) mais 10% (3 buffers + 1 de snapshot ou troca de
  tamanho; 1080×2400 fica em 48 MB, 1440×3200 em ~77 MB) [D]; sem teto
  global por padrão [D] (Android e iOS não têm cota global fixa; reagem à pressão
  de memória, e essa reação ainda não existe aqui: ver estado do projeto);
  CREATE_WINDOW acima da cota por uid dá erro 7. Janela de fundo pode devolver 2 dos 3 buffers (RELEASE_UNUSED); o
  appsd com memoria-baixa pode pedir TRIM.

## Segurança do processo [P]

- uid próprio, sem root: abre `/dev/fb0` e larga os privilégios. Depois,
  Landlock e filtro seccomp (o kernel já tem Landlock).
- Cotas por uid: conexões, memória de buffers, mensagens por segundo (balde de
  fichas). Vagas reservadas ao sistema. Limites iniciais [D]: 48 conexões (16 reservadas
  ao sistema, uid < 10000, e 32 de apps), 1 conexão por uid de app e 4 por uid
  do sistema [P], 8 janelas por uid, 1000 mensagens/s com rajada de 200 para apps
  (4000/s para o sistema [P]), 3 buffers de até a tela por janela.
- Cliente travado: PING a cada 5 s; sem PONG em 5 s, o DDS avisa o appsd e,
  após 15 s, desconecta. App ocioso não é travado: ele responde PONG [D].
- Janela removida quando o cliente fecha ou cai; a tela é recomposta na hora
  (corrige o bug atual da imagem que fica).

## Códigos de ERROR [P]

1 mensagem inválida, 2 fora de estado, 3 fds errados, 4 tamanho fora do limite,
5 janela já existe, 6 buffer não é seu, 7 cota excedida, 8 versão não suportada,
9 transação grande demais.

## Testes [P]

- O núcleo do DDS é uma biblioteca (`dds_core`), separada do executável. Ela
  fala com uma saída abstrata (`fbdev` ou memória) e obtém o uid do par por uma
  função substituível: em produção `SO_PEERCRED`; nos testes, uid de mentira
  (um socketpair sempre devolve o uid de quem o criou).
- `dds_test`: pares de sockets, clientes simulados, saída em memória; confere
  pixels compostos, empilhamento por uid, cotas, remoção ao desconectar, mailbox,
  transações, animação, RESIZE e ERROR para cada violação.
- Fuzzer com semente fixa: mensagens malformadas, tamanhos extremos, fds soltos.
  Roda no Debian com ASan e UBSan. Invariantes: não cai, não vaza, continua
  atendendo os outros clientes.

## Framework sobre o DDS

`system/framework/cpp/Window.hpp` usa o `DdsClient` (`system/dds/client.h`): janela opaca do tamanho da tela,
toque vira clique, Voltar chama `setOnBack` (sem ele, fecha). O canvas (`system/render/render.c`) é BGRA
pré-multiplicado e é copiado inteiro para o buffer livre a cada quadro. Testes: `make -C system/framework/cpp test`
(precisa de `libpng-dev`). Falta: campo de texto, rolagem por arrasto, área suja e desenho direto no buffer.

## Identificador de janela [D]

O DDS atribui o `id_da_janela` (u32, a partir de 1) no WINDOW_BUFFERS. Ele é o
primeiro campo do corpo de RESIZE, COMMIT, MOVE, SET_OPACITY, ANIMATE,
REQUEST_FRAME, DESTROY_WINDOW, RELEASE_UNUSED, WINDOW_BUFFERS, BUFFER_RELEASED e
FRAME. CREATE_WINDOW, TXN_BEGIN, TXN_END e TRIM não têm id. A transação vale
para a conexão inteira. Id de janela que não é do cliente: ERROR 6, que passa a
significar "buffer ou janela não é seu"; o ERROR 5 não é mais usado. As tabelas
de mensagens acima ainda não mostram o id; vale esta seção e `system/dds/msg.cpp`.

## Limites dos campos [P]

Implementados em `system/dds/msg.cpp` (tabela única; decode, encode e fuzzer
saem dela). Mensagem de 8 a 256 bytes.

- Largura e altura: 1 a 16384. `caps` do HELLO: 0. `flags` do CREATE_WINDOW: 0 a 3.
- COMMIT: buffer 0 a 2; x, y de 0 a 16383; l, a de 1 a 16384; x+l e y+a até
  16384; flags 0 ou 1 (1 exige exatamente 1 fd).
- MOVE: x, y de -65536 a 65536. SET_OPACITY: 0 a 255.
- ANIMATE: propriedade 1 a 3; duração 1 a 60000 ms; curva 0 ou 1. Posição: alvos
  de -65536 a 65536. Opacidade: alvo_x de 0 a 255, alvo_y 0. Escala: alvo_x de 1
  a 10000, alvo_y 0.
- WELCOME: refresh de 1 a 1.000.000 mHz, faixa de 0 a 900, buffers de 1 a 3.
- WINDOW_BUFFERS: 3 buffers (3 fds); stride múltiplo de 64 e >= 4*largura.
- ERROR: código de 1 a 9. SCREEN_CHANGED: rotação 0 a 3.
- Campo sem uso deve ser 0; decode seguido de encode devolve os mesmos bytes.

## Arquitetura do núcleo [D]

`dds_core` é orientado a eventos, sem sockets. Entradas: `on_connect(cliente,
uid)`, `on_message(cliente, Msg, fds)`, `on_disconnect(cliente)`,
`on_tick(agora_ns)`. Saídas: fila de ações `send`, `close`, `present(região)`.
Memfd, relógio e uid são interfaces substituíveis (nos testes: memória e valores
simulados). A camada de socket/epoll é fina e separada.

## Ciclo de memória das janelas (revisão 0.6) [D]

Quem decide é o sistema, não o app.
- Saem RELEASE_UNUSED (13), PONG (11) e PING (105). Entra BUFFERS_RECLAIMED
  (109, DDS para app; corpo: id_da_janela).
- O appsd manda ao DDS, pelo canal `/dev/socket/dds-ctl`, BACKGROUND(janela) ou
  FOREGROUND(janela). O formato do canal está em "Canal de controle (revisão 0.7)".
- BACKGROUND: o DDS guarda o último quadro exibido num snapshot de 1 buffer,
  libera os 3 buffers do app e envia BUFFERS_RECLAIMED. O app não precisa
  cooperar para a memória cair. Commit de janela recolhida é ignorado.
- FOREGROUND: o DDS realoca os 3 buffers, sobe a geração, envia WINDOW_BUFFERS e
  mostra o snapshot até o primeiro quadro novo.
- Travamento: depois de FOREGROUND, o app tem 5 s para responder (COMMIT da
  geração nova). Sem resposta, o DDS avisa o appsd; após 15 s, desconecta. App
  ocioso não é incomodado. (Revisão 0.7: FRAME e REQUEST_FRAME não ligam prazo;
  ver "Canal de controle".)
- Cota de memória: por uid, o maior entre 48 MB e 4 telas cheias + 10% (calculada
  da tela, ver `core_default_uid_quota`) [D]; sem teto global por padrão [D], em
  bytes de buffers vivos mais snapshots. Estouro: ERROR 7. TRIM (108) continua
  como aviso de pressão.

## Notas da fatia 2b2 [P]

- Tabela: saem RELEASE_UNUSED (13), PONG (11) e PING (105); entra
  BUFFERS_RECLAIMED (109, corpo: id_da_janela).
- RESIZE em janela recolhida é ignorado, sem erro. Commit de janela recolhida
  também é ignorado.
- FOREGROUND durante a cópia do snapshot espera a cópia terminar. FOREGROUND sem
  cota: ERROR 7 e desconexão. BACKGROUND sem quadro exibido, ou sem memória para
  o snapshot, libera os 3 buffers na hora, sem snapshot.
- Cota do RESIZE: conta o estado depois da troca (buffers novos mais o exibido
  aposentado), não o pico físico.
- Prazo de resposta (substituído na 0.7: o FRAME deixou de ligar o prazo):
  começa no FOREGROUND, e só um COMMIT da geração atual o zera. Aos 5 s o appsd
  é avisado; aos 15 s o DDS fecha a conexão sem ERROR.

## Canal de controle (revisão 0.7)

Socket `SOCK_SEQPACKET` `/dev/socket/dds-ctl`, mesmo cabeçalho de 8 bytes, tabela
própria (os números repetem os do canal dos apps; um tipo no canal errado cai em
BadLength ou BadField). Nenhuma mensagem leva fd. Constantes em `msg.h` (CtlType),
tabela em `msg.cpp`, lógica em `ctl.cpp`, socket em `server.cpp`.

Mensagens [D, lista aceita pelo Root]:
- appsd para DDS: BACKGROUND (1), FOREGROUND (2), CTL_BEGIN (3), CTL_END (4).
  BACKGROUND e FOREGROUND levam id_da_janela; BEGIN e END não têm corpo.
- DDS para appsd: UNRESPONSIVE (101), WINDOW_GONE (102), SNAPSHOT_READY (103),
  todas com id_da_janela, e WINDOW_NEW (104) com id_da_janela e uid (0 a 19999).
- O id_da_janela é único no DDS inteiro, então basta nos comandos.

Conexão [P]:
- Só o uid configurado do appsd (padrão 1002, de `etc/uids` [D]; ver `docs/uids.md`;
  o uid configurado deve ser de sistema, abaixo de 10000). Conferido
  por SO_PEERCRED. Outro uid é recusado sem resposta. Uma conexão por vez; a
  segunda é recusada e a primeira segue. O socket tem modo 0666, como o dos apps;
  a defesa é a identidade.
- Ao conectar, o appsd recebe um WINDOW_NEW por janela existente, sem perguntar
  (serve para o appsd que reinicia).
- Violação (mensagem inválida, fd anexado, datagrama vazio, tipo que não é
  comando) derruba só o canal de controle, sem resposta; os apps não são
  afetados e o appsd reconecta. Canal que não lê (fila cheia) também cai.

Transação [P]:
- Fora de transação o comando roda na hora. Entre CTL_BEGIN e CTL_END os comandos
  ficam retidos, até 16, e no CTL_END rodam todos, na ordem, antes de o servidor
  voltar ao laço (nenhuma apresentação no meio), para a troca de apps cair num
  quadro só. BEGIN aninhado, END sem BEGIN e o 17o comando são violação; nada da
  transação em curso é executado. Janela que não existe mais é ignorada.
- Aberto: não há prazo para o CTL_END; transação esquecida só retém comandos.

FRAME [P]:
- O núcleo guarda a pendência de REQUEST_FRAME (só em janela viva; em janela
  recolhida o pedido é ignorado, e BACKGROUND e FOREGROUND a limpam). A cada
  tique do temporizador (timerfd na taxa da tela, Core::on_vsync) sai um FRAME
  para cada janela viva com pedido pendente, e o pedido vale por um quadro: para
  animar, o app pede de novo. Seq cresce a cada FRAME enviado.
- O temporizador só fica armado enquanto há pedido pendente ou prazo correndo
  (Core::needs_tick); sem isso nenhum tique acorda o aparelho.
- FRAME não liga prazo de resposta: app sem nada novo para desenhar não responde
  e não pode ser punido. O prazo (5 s aviso, 15 s desconexão) vale só depois de
  FOREGROUND. Consequência: o DDS já entrega TOUCH e KEY, mas ainda não há
  prazo para o app consumi-los; um app em primeiro plano que trava depois do
  primeiro quadro não é detectado.
- SNAPSHOT_READY sai quando Core::on_snapshot_done termina a cópia (a cópia em
  si é da fatia 4).

## Entrada (revisão 0.8) [P]

Canal `dds-input` (SOCK_SEQPACKET, só o uid do inputd, uma conexão, sem fds, sem resposta; mensagem
fora da tabela derruba o canal). Cabeçalho como o das outras mensagens. Tempo: `CLOCK_MONOTONIC` em ns.

| Tipo | Nome | Corpo |
|---|---|---|
| 1 | IN_TOUCH | u32 dedo (0 a 9), u32 fase, u32 x (0 a 65535), u32 y (0 a 65535), u64 tempo_ns |
| 2 | IN_KEY | u32 código (1 a 767), u32 estado, u64 tempo_ns |

Fase: 0 `DOWN`, 1 `MOVE`, 2 `UP`, 3 `CANCEL`. Estado da tecla: 0 solta, 1 desce, 2 repete. Código:
o do evdev (`linux/input-event-codes.h`). Modificadores (`KEY`): 1 shift, 2 ctrl, 4 alt, 8 meta.
Coordenada normalizada: 0 é a borda de cima/esquerda e 65535 a de baixo/direita; o pixel é
`n * tamanho >> 16`. O DDS entrega ao app `TOUCH` e `KEY` na conexão do dono da janela; as regras
(hit-test, captura, MOVE juntados, foco, CANCEL) estão em `docs/inputd.md`.

## Em aberto

- Detecção de app em primeiro plano travado, pela entrada (inputd): prazo para consumir TOUCH/KEY.
- Prazo para o CTL_END.
- Curvas de animação além das duas, e animação da janela de partida.
- Mapeamento exato uid → faixa e onde mora /etc/dds-bands.
- Cursor: quem desenha, e se entra neste protocolo.
- Taxa real de atualização do fbdev no aparelho e no QEMU.
