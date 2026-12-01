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

## Em aberto

1. **Como o app avisa o `appsd`, em tempo de execução, que começou ou parou o
   trabalho de um tipo.** Duas opções, nenhuma decidida:
   - **A [P, recomendada]:** o app manda ao `appsd` um aviso de início e outro de
     fim por tipo. O `appsd` confere o manifesto, mantém o app na classe 2
     enquanto houver tipo ativo e recusa o que não foi declarado. É o modelo do
     Android: `startForeground(id, notificação, tipo)`, que falha se o tipo não
     está no manifesto ou falta a permissão [F].
   - **B:** um serviço do sistema executa a transferência e o app pode ser
     suspenso, como as sessões de transferência em segundo plano do iOS [F].
     Exigiria um serviço de transferência que não existe e não serve para `audio`.
2. Se iniciar trabalho em segundo plano exige notificação visível (o Android
   exige; já existem `notifd` na tabela de uids e a permissão `notifications`).
3. Prazos: tempo máximo por tipo e prazo para o app avisar depois de iniciar (o
   Android usa 5 s para `startForeground()` [F]).
4. Se o app pode iniciar trabalho em segundo plano estando em segundo plano (o
   Android recusa desde a versão 12, com exceções [F]).
5. Limiares de pressão e ordem de encerramento (ver acima).
6. O canal entre os apps e o `appsd`: nome do socket, mensagens e identidade
   (`SO_PEERCRED`, como no DDS).
7. Como o `appsd` cria o processo do app: o Android usa o Zygote por socket e
   ajusta PID e cgroup [F]; o que o `appsd` faz com uid, `setuid` e limites ainda
   não foi desenhado.
8. Detecção de app em primeiro plano travado pela entrada, que depende do
   `inputd` (ver `docs/estado-do-projeto.md`).
