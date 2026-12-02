# `appsd`: desenho (rascunho 0.1, 01/12/2026)

Marcas: [D] decidido pelo Root · [P] proposta, sem confirmação · [?] não conferido ·
[F] conferido em página oficial ou testado.

O `appsd` ainda não existe. Este documento junta o que já foi decidido sobre ele
e deixa claro o que está aberto. Os números e as fontes de Android e iOS estão em
`docs/numeros.md`.

## Papel

- Inicia e encerra os apps; cada app roda com o seu uid, de 10000 a 19999, dado
  pelo registro de apps [D].
- O próprio `appsd` roda com o uid 1002 (`etc/uids`, `docs/uids.md`) [D].
- Decide sozinho qual app está em primeiro plano. Avisa o DDS pelo canal
  `dds-ctl` com `BACKGROUND`, `FOREGROUND`, `CTL_BEGIN` e `CTL_END`; recebe
  `UNRESPONSIVE`, `WINDOW_GONE`, `SNAPSHOT_READY` e `WINDOW_NEW` (protocolo 0.7) [D].
- O launcher é um app comum (ação `home`), na faixa de empilhamento 300 [D].

## Pressão de memória [D, 01/12]

- Quem lê a pressão é o `appsd`, sozinho, em `/proc/pressure/memory`, como o
  `lmkd` do Android (um daemon próprio) [D]. O DDS e o canal `dds-ctl` não mudam.
- O DDS não tem teto global de memória por padrão [D]; só a cota por uid.
- O kernel do OS (`tools/kernel-6.6.21.config`) tem `CONFIG_PSI=y` e não desliga
  o PSI por padrão [F]. Se a leitura funciona no kernel em execução só se sabe no
  QEMU [?].
- Não decidido: os limiares de pressão e a ordem de encerramento. Referência do
  Android: apps em segundo plano primeiro, depois o app anterior, o launcher,
  serviços etc. (números e fonte em `docs/numeros.md`).

## Três classes de app na v1 [D, 01/12]

1. **Primeiro plano:** o app que o usuário está usando.
2. **Segundo plano com trabalho:** o app declarou um tipo de trabalho em segundo
   plano e o está executando. Morre depois dos de cache.
3. **Segundo plano em cache:** sem trabalho; é o primeiro a ser encerrado sob
   pressão.

O app que não declarou tipo nunca entra na classe 2.

## Trabalho em segundo plano: tipos [D, 01/12]

- Dois tipos na v1: `audio` (tocar áudio com a tela apagada ou em outro app) e
  `transfer` (baixar ou enviar arquivos grandes pela rede).
- Declaração no manifesto, na seção `[permission]`: `background.audio` e
  `background.transfer`, na ordem canônica. O nome `background` sozinho não existe
  mais (`docs/manifesto.md`, 11 permissões). Feito e testado em 01/12 [F].
- Ficam fora da v1, por dependerem de hardware ou serviços que o OS não tem:
  localização, chamada de voz, Bluetooth, câmera e microfone em segundo plano.
- Tipo novo entra depois sem quebrar os atuais, desde que o manifesto aceite só
  nomes conhecidos na versão do sistema.

## Aviso de início e de fim [D, 01/12]

- O app manda ao `appsd` um aviso de início e outro de fim por tipo (`audio` ou
  `transfer`). O `appsd` confere o manifesto, mantém o app na classe 2 enquanto
  houver pelo menos um tipo ativo e recusa o tipo que não foi declarado. É o
  modelo do Android, onde `startForeground(id, notificação, tipo)` falha se o tipo
  não está no manifesto ou falta a permissão [F].
- Descartada: um serviço do sistema executar a transferência e o app poder ser
  suspenso, como nas sessões de transferência em segundo plano do iOS [F]. Exige
  um serviço que não existe e não cobre `audio`. Pode entrar depois por cima do
  aviso, sem quebrá-lo.

## Visibilidade para o usuário [D, 01/12]

- **Sem notificação obrigatória do app.** A do Android foi descartada.
- **Dois níveis de concessão por app e por tipo:** "só em uso" (padrão) e "sempre".
  Regra do iOS [F]: com "sempre", o app escolhe se mostra o indicador na barra (no
  iOS o padrão é desligado e a Apple pede para ligar "por transparência"); com
  "só em uso", o sistema mostra o indicador e o app não decide.
- **Lista de apps ativos com botão Parar**, como o Gerenciador de Tarefas do
  Android 13 [F]. Mostra **sempre todos** os apps com trabalho em segundo plano,
  inclusive os que esconderam o indicador da barra. Parar encerra o app inteiro e o
  app não recebe aviso (como no Android [F]); quem encerra é o `appsd`.
- **Quem concede:** só o app `configuracoes` (uid 1009). Todo tipo começa em "só
  em uso"; o usuário sobe para "sempre", por app e por tipo, nas configurações.
  Sem popup na instalação e sem pergunta na hora (o popup do `othinstalld` segue
  fora da versão atual).
- O indicador da barra e a lista são desenhados pelo `systemui` (uid 1007) a
  partir do estado que o `appsd` publica [P].
- O iOS só tem indicador para recursos sensíveis (localização, microfone,
  câmera); para `audio` e `transfer` não achei nenhum descrito [?]. Aqui o
  indicador vai além do que o iOS faz.

## Em aberto

1. O valor padrão do indicador da barra para apps com "sempre" (o iOS usa
   desligado).
2. Prazos: tempo máximo por tipo e prazo para o app avisar depois de iniciar (o
   Android usa 5 s para `startForeground()` [F]).
3. Se o app pode iniciar trabalho em segundo plano estando em segundo plano (o
   Android recusa desde a versão 12, com exceções [F]).
4. Limiares de pressão de memória e ordem de encerramento (ver acima).
5. O canal entre os apps e o `appsd`: nome do socket, mensagens (início e fim com
   o tipo) e identidade (`SO_PEERCRED`, como no DDS).
6. O canal entre o `appsd` e o `systemui` e o `configuracoes`: como o estado
   (apps ativos, indicador) é publicado e como chegam o pedido de Parar e a
   mudança de nível de concessão.
7. Como o `appsd` cria o processo do app: o Android usa o Zygote por socket e
   ajusta PID e cgroup [F]; o que o `appsd` faz com uid, `setuid` e limites ainda
   não foi desenhado.
8. Detecção de app em primeiro plano travado pela entrada, que depende do
   `inputd` (ver `docs/estado-do-projeto.md`).
9. Textos das permissões e o popup de instalação do `othinstalld`, fora da versão
   atual; até lá a concessão é só pelo `configuracoes`.
