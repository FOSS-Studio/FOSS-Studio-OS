# Ambiente, testes e entrega

Comandos para repetir o que a CTX afirma e para entregar ao proprietário. As obrigações estão em `RULES.md`.

## Onde cada lado roda

| Quem | Ambiente |
|---|---|
| Proprietário | celular Android, Termux; repositório em `~/os-audit/os`, branch `master`; envia para `main` |
| Debian no celular | `proot-distro login debian --bind $HOME/os-audit/os:/home/devzin/os` |
| IA | o que tiver; se não puder executar, diz `NOT RUN` e passa os comandos abaixo |

## Testes

| Parte | Comando (na raiz do repositório) |
|---|---|
| `system/{dds,appsd,spawnd,init,inputd,installd,launcher,demoapp}` | `make -C system/<nome> test BUILD=b_g` |
| `system/framework/cpp` | `make -C system/framework/cpp test` (inclui a conferência da interface) |
| `sdk/app` | `make -C sdk/app test`; no celular, **só dentro do Debian** (no Termux a ligação falha; se misturar, `rm -rf sdk/app/build`) |
| `tools/osbview` | `make -C tools/osbview test` |
| Ferramentas | `python3 -B tools/test_osb.py`; `python3 -B tools/test_selftest.py`; `bash tools/test_dev.sh` |
| Núcleo do app Android | `make -C android test` |
| Pasta do QEMU para o APK | `bash tools/test_qemu_libs.sh` (precisa de `patchelf`) |
| Sistema no QEMU | `tools/dev.sh test` |

Leia o resultado: `rc=0` e nenhuma linha `FALHOU`. `BUILD=` é relativo; apague as pastas `b_*` depois. No Termux
não há `/tmp` (use `$TMPDIR`). Sem `-B`, o teste do selftest modifica um `.pyc` versionado.

APK no celular (pacotes `openjdk-17 aapt aapt2 d8 apksigner zip`):

    ANDROID_JAR=$HOME/android-34.jar bash tools/apk.sh

O `android-34.jar` é o do repositório `Sable/android-platforms`, commit `1e98db1a`, sha256
`6cea1df3efb77103ac3e2beb9bf4718964b0e0869ab16d39d29d5cbae1c147ad` (terceiros; F-007).

## O pacote `.osb` no celular

`tools/dev.sh build` gera `~/foss.osb` e, se existir `~/storage/downloads`, copia para lá **com nome novo**
(`foss-MMDD-HHMMSS-commit.osb`): com o mesmo nome o app fica com o antigo (relato do proprietário, 29/12).

Depois, importar esse arquivo no app e **criar um aparelho novo**.

## GPU no emulador (ADR-0002)

| Para | Comando no Termux (na raiz) |
|---|---|
| Compilar o QEMU com GL em `~/qemu-gl` | `tools/qemu-gl.sh build` |
| Testar (liga o `~/foss.osb` 2 min; `GL=0` compara com a CPU) | `tools/qemu-gl.sh test` |
| APK com GPU | `QEMU_GL=1 bash tools/qemu-libs.sh` e o `apk.sh` abaixo, com `QEMU_DIR=android/build/qemu` |
| Mesa dentro da imagem | `tools/gl-bundle.sh`, depois `tools/dev.sh build`; `rm -rf output/gl` tira |

O `qemu-system-aarch64` com tela do Termux (usado para o GL) substitui o `-headless`. Antes de um APK sem GPU:
`apt install -y qemu-system-aarch64-headless`.

## Entrega de um patch

1. Gerar com `git format-patch`, autor `Root <sem@email>`, numerado em sequência (`0119-...patch`, depois `0120`).
   O número seguinte é o do último arquivo entregue mais um; o último registrado está em `WORK/CURRENT.md`.
2. Conferir antes: `git fetch`, aplicar em cópia limpa de `main` com `git am` e rodar os testes.
3. Entregar o arquivo e **um comando, numa linha só**. O proprietário baixa para `~/storage/downloads`:

       cd ~/os-audit/os && git pull --rebase origin main && git am "$(ls -t ~/storage/downloads/NNNN-*.patch | head -1)" && git push origin master:main

   Com testes, eles entram antes do `git push`. Cada patch com o seu `ls -t ... | head -1`: o navegador pode deixar
   cópias repetidas e o `*` sozinho aplica a mesma duas vezes.
4. Pedir a saída completa. Só o `To https://...` com `master -> main` mostra que foi publicado.

## O que dá para conferir sem o celular

- App: compilar contra o `android.jar` acima (baixa do GitHub) pega erro de Java; o APK monta com `aapt2`,
  `zipalign` e `apksigner` do `apt`, e um `d8` de mentira em `BUILD_TOOLS`. Não prova que roda.
- QEMU: `apt-get install qemu-system-arm qemu-utils` serve para testar a linha de comando e o `qemu-libs.sh`
  (`PREFIX=/usr LIBDIR=/usr/lib/x86_64-linux-gnu`). Os pacotes do Termux e o kernel.org podem estar bloqueados.
- Só o `.osb` mudou: o APK não precisa ser gerado de novo; importar o pacote e **criar um aparelho novo**.

O build baixa o e2fsprogs na primeira vez (`tools/e2fsprogs.sh`): o ambiente do build precisa de `git` e rede.
