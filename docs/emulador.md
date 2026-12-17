# Emulador do FOSS Studio OS

Rodar o sistema no celular Android, sem root e sem KVM, vendo a tela e tocando nela. Este documento é o
projeto; nada daqui está implementado ainda.

Marcas: [F] verificado, [P] proposta, [D] decidido, [?] não conferido.

## Requisitos [D, 17/12]

1. Sem root e sem KVM (o celular não dá nenhum dos dois).
2. Simular tudo, kernel incluso: o init, o isolamento por uid e o DDS têm de rodar como no aparelho.
3. Desempenho bom: não pagar emulação de CPU onde der para evitar.
4. Forma final: um app Android (APK). No caminho, o Termux com o Termux:X11 como tela.

## Três níveis, um código [P]

| Nível | O que roda | Kernel | Para quê |
|---|---|---|---|
| N1 hospedado | DDS, libdds e apps como processos comuns | o do Android | desenvolver interface e apps, o mais rápido |
| N2 UML | o kernel como processo comum (`ARCH=um SUBARCH=arm64`) e o userland inteiro dentro | o nosso, sem emular CPU | o sistema de verdade no celular |
| N3 QEMU | máquina completa em TCG (já existe, `tools/run-*.sh`) | o nosso | prova final, boot, hardware virtio |

O código do sistema é o mesmo nos três. O N1 e o N2 só trocam as pontas (onde a tela sai e de onde a
entrada vem). O N3 continua sendo o árbitro: o que falha no N1 ou no N2 se reproduz nele.

## O que se sabe

- [F] O projeto `zalexdev/linux-um-arm64` (kernel `ARCH=um SUBARCH=arm64`, base 7.2-rc4) roda "como
  processo aarch64 comum", sem root, KVM nem hipervisor. Tem build bionic pelo NDK que executa "a partir da
  pasta de bibliotecas nativas do app". Testado em dois aparelhos (Android 15 e 16). Alpine e Debian sobem,
  com módulos, rede e Docker. Modo seccomp (padrão) cerca de 5 vezes mais rápido por chamada que o ptrace.
  Em cálculo, cerca de 18% mais lento dentro do app que no nativo.
- [F] Limites dele: sem SMP (uniprocessador), só aarch64 de 64 bits, um celular medido, o autor diz que não
  mantém e não vai ao upstream. Tela e entrada não são citadas.
- [F] O Android só deixa um app executar binários que estejam na pasta de bibliotecas nativas dele (README
  do UML acima). Daí: cada programa nosso empacotado como `lib<nome>.so` dentro da APK. [?] confirmar na
  documentação oficial do Android antes do patch da APK.
- [F] O LKL/kbox não serve: é "Linux only", sem Android nem gráficos na página. O AVF do Android exige
  pKVM e só cita o Microdroid como guest: fora.
- [F] O Chestnut (iPhone antigo em Android) usa QEMU TCG e separa um processo que escreve os quadros em
  memória compartilhada do app que os mostra. É o mesmo desenho que o N1 e o N2 pedem.
- [?] Se o UML tem `virtio_uml` (vhost-user) funcionando em arm64 para tela e entrada. A página de uso do UML
  que li não fala disso.
- [?] Se o nosso `.config` de kernel (fbdev, evdev, memfd com selos) cabe no UML. O UML não tem fbdev nem
  evdev próprios que eu saiba.

## Arquitetura [P]

```
app Android (SurfaceView, MotionEvent)  <-->  ponte  <-->  guest (UML) ou processos (N1)
        mostra quadros, manda toque         tela, entrada        DDS, inputd, appsd, apps
```

Tela: o compositor já escreve BGRA e só nas áreas sujas (`fbout`). A ponte leva só essas áreas, sem cópia
a mais. Entrada: toque normalizado 0 a 65535, o mesmo formato do canal `dds-input`; o roteador de
`system/dds/input.*` não muda. Ritmo: um quadro por vsync do Android, não por relógio próprio [?].

Candidatos para a ponte do N2, a escolher por teste (marco M3):

1. um dispositivo virtio por vhost-user (gpu e input) [?];
2. um canal nosso sobre a rede ou a serial do UML (copia as áreas sujas por um socket);
3. memória compartilhada com o guest, se o UML expuser [?].

No N1 não há guest: o DDS escreve numa memória compartilhada (memfd) e recebe a entrada por socket.

Sem root, todos os processos do N1 têm o mesmo uid, então o DDS não distingue o inputd de um app pelo
uid do par. Solução [P]: no N1, o papel vem do socket que aceitou a conexão (um socket por papel). Isso
vale só nesse modo; o sistema real e o N2 (uids de verdade dentro do guest) seguem como estão. O N1 não
prova isolamento entre apps.

## Marcos [P]

| # | Entrega | Como se prova |
|---|---|---|
| M0 | Toque no QEMU (`tools/qemu-input.py`) | `ddsdemo: toque desce` no console |
| M1 | N1: DDS com saída em memória compartilhada, entrada por socket, uid por socket | testes no Linux comum; quadros por segundo medidos no Termux |
| M2 | Teste de viabilidade do UML: compilar, subir nosso init e o DDS dentro dele | log de boot; sem tela ainda |
| M3 | Ponte de tela no N2 (escolher entre os candidatos) | captura de tela do guest |
| M4 | Ponte de entrada no N2 | toque chega ao `ddsdemo` |
| M5 | A APK: SurfaceView, binários como `lib*.so`, toque | rodando no aparelho |
| M6 | Medição: chamadas de sistema, falhas de página, quadros por segundo, contra o QEMU | tabela em `docs/numeros.md` |

## O app [P, 17/12]

Referência: o LightTouch/Chestnut (app de Android e de Mac que roda iPhones antigos). O que as páginas
dizem [F]: assistente na primeira abertura; toque direto na tela; botões de Home, Energia, Volume e Parar;
rede desligada por padrão; painel de desempenho do motor (não da CPU do guest); armazenamento por aparelho
com a base nunca alterada; um processo "worker" por aparelho que escreve os quadros em memória
compartilhada; no Mac, barra de ferramentas (Home, girar, zoom, captura, gravação), selos "Sleeping" e
"Powered Off", logs e diagnóstico exportável. Não vi capturas de tela, então o layout exato é [?].

Decisões para o nosso app:

1. A tela do aparelho ocupa a janela; toque direto, sem moldura. Controles pequenos: Home, Energia,
   Volume, Girar, Parar.
2. Assistente na primeira abertura: perfil do aparelho (tamanho, densidade, taxa) e preparar a imagem.
3. Vários aparelhos criados, cada um com perfil e pasta próprios. A imagem base é só de leitura e
   compartilhada; o que o aparelho muda fica numa camada dele ("restaurar" apaga só ela). No UML a
   cópia-na-escrita dos discos `ubd` existe [F]; no QEMU [?].
4. Um aparelho em primeiro plano rodando; os outros pausados ou desligados. Dois rodando juntos fica como
   opção avançada, com aviso de consumo. O UML é uniprocessador [F] e o TCG gasta CPU a cada desenho.
5. Sockets e buffers com o nome do aparelho no caminho desde o M1 (um processo por aparelho).
6. Estados visíveis (ligado, dormindo, desligado), painel de quadros por segundo e carga, log do console
   com exportar, captura e gravação de tela. Rede desligada por padrão.
7. Fora do app: loja de apps (o `appsd` instala) e bateria simulada.

## Melhorias de desempenho a medir [P]

- QEMU com `-smp` maior: o TCG multi-thread liga sozinho quando o modelo de memória do host acomoda o do
  guest [F]; se aarch64 sobre aarch64 qualifica não está na página [?]. Hoje os scripts não passam `-smp`.
- Resolução menor, ampliada pelo Android (um quarto dos pixels em metade da largura e da altura).
- Pausar o aparelho quando o app vai para segundo plano.
- NEON no compositor (nativo no N1 e no N2).
- Snapshot do QEMU para abrir já no shell [?].
- Quadros em `AHardwareBuffer` (escrita da CPU com `AHardwareBuffer_lock` e passagem por socket Unix, API 26
  [F]); falta confirmar que o outro processo escreve nele e que o SurfaceView o mostra sem cópia [?]. Plano
  B: `memfd` e uma cópia por quadro.
- O protocolo vhost-user-gpu tem `UPDATE` com retângulo (x, y, w, h) [F], mesma ideia das nossas áreas
  sujas, mas leva quadros do backend ao QEMU, o sentido inverso: serve de modelo, não de peça pronta [?].
- Testes de interface por script: toques injetados e capturas comparadas com imagens de referência (o
  `tools/qemu-input.py` é o começo).

## Segurança

O repositório é público: o emulador não leva chave de assinatura, PIN nem imagem de build. A APK só
empacota o que `tools/build.sh` produz.

## Em aberto

- UML é uniprocessador: o que isso custa ao DDS e aos apps (medir no M6).
- O projeto do UML está sem manutenção e o kernel base não é o nosso: manter um fork nosso, ou só portar o
  que faltar.
- Como o app Android recebe os quadros sem cópia (buffer compartilhado do Android) [?].
