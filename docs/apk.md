# O app do emulador (APK)

Marcas: [F] verificado, [P] proposta, [D] decidido, [?] não conferido.

## Situação (24/12)

| Parte | Estado |
|---|---|
| Núcleo (`android/core`): `.osb`, aparelhos, linha do QEMU, RFB, QMP | [F] testado no computador, comparado com o `tools/osb.py` |
| Telas e serviço (`android/app`) | [F] rodou no celular até o erro "ainda não traz o QEMU"; o resto das telas [?] |
| `tools/apk.sh` | [F] gerou no celular o APK com o QEMU |
| `tools/qemu-libs.sh` | [F] testado no computador e com os pacotes do Termux (71 arquivos, 74 MB) |
| QEMU dentro do APK rodando | [F] relato do proprietário, 24/12, `f0395d5`: boot até o launcher em uns 16 s, toque funcionando |

## Como é montado [P]

Java puro, sem Kotlin, sem androidx e sem Gradle: `tools/apk.sh` chama `aapt2`, `javac`, `d8`, `zipalign` e
`apksigner`, os mesmos passos no Termux e num CI. O Gradle com o plugin do Android não roda no Termux (o
`aapt2` que ele baixa é x86) [?]. A chave de assinatura fica em `~/.fossstudio-apk.keystore`, fora do
repositório; trocar de chave obriga a desinstalar o app, o que apaga os aparelhos.

    pkg install openjdk-17 aapt aapt2 d8 apksigner zip     # nomes dos pacotes [?]
    make -C android test                                   # testes do núcleo
    bash tools/apk.sh                                      # gera android/build/apk/fossstudio.apk

`android/stubs` tem só a declaração que o `javac` precisa para compilar lambdas contra o `android.jar`.

## Como funciona

- O app não pede a permissão de internet. Conversa com o QEMU por dois sockets locais na pasta de cache:
  VNC (tela, toque e teclado) e QMP (pausar, continuar, desligar).
- A linha do QEMU é a mesma do `osb.py run --shot --vnc`, e o teste cruzado compara as duas.
- Pasta do aparelho igual à do `osb.py` (`device.json`, `base`, `disk.qcow2`), com um campo a mais, `title`.
- Um aparelho ligado por vez, num processo filho do app, mantido por um serviço em primeiro plano.
- "Continuar em segundo plano" desligado (padrão): sair da tela pausa o aparelho.
- "Este celular" usa a proporção da tela com 480 de largura. "Automático" usa 1 GB quando a memória do
  pacote passa de um terço da memória do celular.

## Do desenho aprovado, o que ficou de fora

Cada item depende de algo que o sistema ainda não tem; nenhum botão finge funcionar.

- Início, Voltar e Energia: aparecem, e avisam que o sistema ainda não trata o botão (falta o `systemui`).
- Volume (sem som), Girar (a tela do QEMU é fixa no boot), Instalar `.app` (sem canal para dentro do
  sistema), Internet (chave desligada e travada; o sistema não tem rede).
- Desligar é como faltar energia: não há desligamento pedido de fora.
- Baixar o sistema: só importar um arquivo `.osb`.

## O QEMU no APK

    pkg install qemu-system-aarch64-headless qemu-utils patchelf
    bash tools/qemu-libs.sh                                  # gera android/build/qemu
    QEMU_DIR=android/build/qemu bash tools/apk.sh

O `qemu-libs.sh` copia o `qemu-system-aarch64`, o `qemu-img` e as bibliotecas que eles pedem, renomeia tudo para
`lib*.so` (o Android só instala esses nomes), corrige as referências com o `patchelf`, tira o `RPATH` e leva o
teclado `keymaps/en-us`, que o app copia para os arquivos dele e passa em `-L`. `ORIGEM.txt` anota pacote, versão
e hash de cada arquivo.

Não provado [?]: bibliotecas abertas em tempo de execução (`dlopen`), caminhos do Termux fixos dentro do QEMU,
aparelhos com páginas de 16 KB.

**Não distribuir este APK ainda:** o QEMU é GPL v2 (oferecer o código-fonte junto) e o projeto não tem licença.

## GPU do celular (ADR-0002)

Com `tools/qemu-gl.sh build` feito: `QEMU_GL=1 bash tools/qemu-libs.sh` e o `apk.sh` de sempre. O app vê o
`libvirglrenderer.so` no APK e usa `virtio-gpu-gl-pci` e `-display egl-headless,gl=es`; o sistema não muda. Sem
`QEMU_GL=1`, o APK é o de antes (é o caminho de volta se não ligar).

## Console com o sistema rodando

Com **Mostrar desempenho** ligado, tocar no contador de quadros abre o console (diagnóstico, R-009).

## Tempos do quadro (R-009)

A cada 5 s com quadros novos, o app escreve no console `app: tela:` (e no logcat, tag `fsos`), com média/máximo em ms:
`receber` (ler os pixels do VNC, inclui esperar o resto chegar), `converter` (para ARGB), `copiar` (para o bitmap),
`esperar` (do quadro pronto ao `onDraw`), `desenhar` (a chamada no `onDraw`) e `tela` (o que o Android gasta depois:
sincronizar, emitir os comandos e trocar o buffer, de qualquer quadro da janela). Não mede o tempo dentro do QEMU.
Ainda não rodou num celular.

## Memória interna (disco de dados, FSOS-008)

Um aparelho novo, com pacote `data: 1`, ganha o `data.qcow2` (2 GB virtuais) no primeiro boot. Com ele desligado:
"Atualizar sistema" troca o `.osb` e mantém os dados (pacote sem `data: 1` é recusado; `build` menor pede
confirmação); "Apagar dados" remove o disco, refeito em branco ao ligar. Aparelhos antigos não mudam.
