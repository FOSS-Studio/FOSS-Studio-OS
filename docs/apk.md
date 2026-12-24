# O app do emulador (APK)

Marcas: [F] verificado, [P] proposta, [D] decidido, [?] não conferido.

## Situação (24/12)

| Parte | Estado |
|---|---|
| Núcleo (`android/core`): `.osb`, aparelhos, linha do QEMU, RFB, QMP | [F] testado no computador, comparado com o `tools/osb.py` |
| Telas e serviço (`android/app`) | [F] compila contra o `android.jar` 34; **[?] nunca rodou num celular** |
| `tools/apk.sh` | [?] rodado só com `aapt2`, `d8`, `zipalign` e `apksigner` de mentira |
| QEMU dentro do APK | não feito: sem ele o app abre, importa e cria o aparelho, mas não liga |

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

## Falta: o QEMU

`tools/apk.sh` aceita `QEMU_LIBS=pasta`, com `libqemu_system_aarch64.so`, `libqemu_img.so` e as bibliotecas
deles, compilados para a libc do Android. Ainda não há o passo que prepara essa pasta [?]. Pontos a
resolver nele: nomes `lib*.so` (inclusive das dependências, com o `DT_NEEDED` corrigido), `RPATH` fixo, o
arquivo de teclado `keymaps/en-us` que o VNC do QEMU carrega (opção `-L`), e a GPL v2 do QEMU (oferecer o
código-fonte junto com o APK).
