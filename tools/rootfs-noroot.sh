#!/bin/bash
set -e
OS=${MOSB_OS:-/home/devzin/os}
S=$(mktemp -d)
for d in $OS/*/; do
  n=$(basename $d)
  case " sdk output tools ramdisk lost+found " in *" $n "*) continue;; esac
  cp -a "$d" $S/
done
mkdir -p $S/dt/apps
# pontos de montagem: o git nao guarda pasta vazia, e sem eles o init nao termina o boot
mkdir -p $S/proc $S/sys $S/dev $S/mnt $S/tmp
# libcomponents (ADR-0006) e a fonte dela: os apps leem so /lib, /lib64 e /system/framework
if [ -f $OS/output/components-build/libcomponents.so.1 ]; then
  mkdir -p $S/system/framework
  install -m 0755 $OS/output/components-build/libcomponents.so.1 $S/system/framework/libcomponents.so.1
  install -m 0644 $OS/system/fonts/DejaVuSans.ttf $S/system/framework/DejaVuSans.ttf
  for f in Inter-Regular.ttf Inter-SemiBold.ttf Inter-LICENSE.txt; do
    install -m 0644 $OS/system/fonts/$f $S/system/framework/$f
  done
else
  echo "aviso: $OS/output/components-build/libcomponents.so.1 nao existe (rode tools/build.sh)" >&2
fi
# mke2fs do e2fsprogs (tools/build.sh, passo mke2fs): o init formata o disco de dados com ele
if [ -f $OS/output/e2fs/mke2fs ]; then
  mkdir -p $S/system/e2fs
  install -m 0755 $OS/output/e2fs/mke2fs $S/system/e2fs/mke2fs
else
  echo "aviso: $OS/output/e2fs/mke2fs nao existe (rode tools/build.sh); disco de dados novo nao sera formatado" >&2
fi
# spawnd (tools/build.sh, passo Spawnd) vai para /system/spawnd/spawnd, o caminho do etc/services
if [ -f $OS/output/spawnd-build/spawnd ]; then
  mkdir -p $S/system/spawnd
  install -m 0755 $OS/output/spawnd-build/spawnd $S/system/spawnd/spawnd
else
  echo "aviso: $OS/output/spawnd-build/spawnd nao existe (rode tools/build.sh); o init vai pular o spawnd" >&2
fi
# dds novo (tools/build.sh, passo "DDS novo") vai para /system/dds/dds (etc/services)
if [ -f $OS/output/ddsd-build/dds ]; then
  mkdir -p $S/system/dds
  install -m 0755 $OS/output/ddsd-build/dds $S/system/dds/dds
fi
# inputd (mesmo passo) vai para /system/inputd/inputd (etc/services; docs/inputd.md)
if [ -f $OS/output/inputd-build/inputd ]; then
  mkdir -p $S/system/inputd
  install -m 0755 $OS/output/inputd-build/inputd $S/system/inputd/inputd
fi
# barra de navegacao -> /system/systemui/systemui (docs/systemui.md)
if [ -f $OS/output/systemui-build/systemui ]; then
  mkdir -p $S/system/systemui
  install -m 0755 $OS/output/systemui-build/systemui $S/system/systemui/systemui
else
  echo "aviso: $OS/output/systemui-build/systemui nao existe (rode tools/build.sh); sem barra de navegacao" >&2
fi
# teclado na tela -> /system/teclado/teclado (etc/services; docs/teclado.md)
if [ -f $OS/output/teclado-build/teclado ]; then
  mkdir -p $S/system/teclado
  install -m 0755 $OS/output/teclado-build/teclado $S/system/teclado/teclado
else
  echo "aviso: $OS/output/teclado-build/teclado nao existe (rode tools/build.sh); o init vai pular o teclado" >&2
fi
if [ -f $OS/output/ddsd-build/ddsdemo ]; then
  mkdir -p $S/bin
  install -m 0755 $OS/output/ddsd-build/ddsdemo $S/bin/ddsdemo
fi
# appsd (tools/build.sh, passo Appsd) vai para /system/appsd/appsd e o appctl para /bin/appctl
if [ -f $OS/output/appsd-build/appsd ]; then
  mkdir -p $S/system/appsd
  install -m 0755 $OS/output/appsd-build/appsd $S/system/appsd/appsd
else
  echo "aviso: $OS/output/appsd-build/appsd nao existe (rode tools/build.sh); o init vai pular o appsd" >&2
fi
if [ -f $OS/output/appsd-build/appctl ]; then
  mkdir -p $S/bin
  install -m 0755 $OS/output/appsd-build/appctl $S/bin/appctl
else
  echo "aviso: $OS/output/appsd-build/appctl nao existe (rode tools/build.sh)" >&2
fi
# installd (tools/build.sh, passo Installd) vai para /system/installd/installd e o instctl para /bin/instctl
if [ -f $OS/output/installd-build/installd ]; then
  mkdir -p $S/system/installd
  install -m 0755 $OS/output/installd-build/installd $S/system/installd/installd
else
  echo "aviso: $OS/output/installd-build/installd nao existe (rode tools/build.sh); o init vai pular o installd" >&2
fi
if [ -f $OS/output/installd-build/instctl ]; then
  mkdir -p $S/bin
  install -m 0755 $OS/output/installd-build/instctl $S/bin/instctl
else
  echo "aviso: $OS/output/installd-build/instctl nao existe (rode tools/build.sh)" >&2
fi
# O installd escreve em /apps e em /data/system (o init entrega as pastas ao uid dele, own= em etc/services)
# Os apps da pessoa moram em /data/apps (vao para o disco de dados); /apps e um link, nao um bind mount,
# porque o instalador faz rename de data/system/staging para apps. Os do sistema moram em /system/apps,
# com registro em /system/data/system (docs/installd.md, "Apps do sistema").
mkdir -p $S/data/apps $S/data/system $S/system
[ -e $S/apps ] && [ ! -L $S/apps ] && rmdir $S/apps
ln -sfn data/apps $S/apps
# install_system NOME ID UID EXECUTAVEL [permissao...]: a pasta de dados fica em data/<id>, como a dos outros.
install_system() {
  local nome=$1 id=$2
  shift
  $T/testapp-install -n "$nome" $S/system "$@"
  mkdir -p $S/data/$id
  chmod 0777 $S/data/$id
  rm -rf $S/system/data/$id
}
# O instalador de mentira (system/appsd/testapp): grava registro, manifesto e executavel como o
# instalador de verdade deixaria. Serve ao launcher e ao app de teste, ate o installd existir.
A=$OS/system/appsd/testapp
T=$OS/output/testapp-build
build_installer() {
  # refaz se algum fonte for mais novo (um binario velho nao entende o -n e falha com "uid invalido")
  if [ -x $T/testapp-install ] && [ -z "$(find $A $OS/sdk/app/lib -name '*.cpp' -newer $T/testapp-install -o -name '*.h' -newer $T/testapp-install)" ]; then
    return 0
  fi
  mkdir -p $T
  g++ -std=c++17 -O2 -fno-exceptions -fno-rtti -I$A -I$OS/sdk/app/lib $A/install_main.cpp $A/install.cpp \
    $OS/sdk/app/lib/registry.cpp $OS/sdk/app/lib/manifest.cpp $OS/sdk/app/lib/manifest_text.cpp -o $T/testapp-install
}
# O launcher (system/launcher, docs/launcher.md): br.foss.launcher como uid 10001, com a fonte ao lado do
# executavel (apps/<id>/current/share) e data/system/home apontando para ele. Para abrir: appctl open 10001.
if [ -f $OS/output/launcher-build/launcher ]; then
  build_installer
  install_system Launcher br.foss.launcher 10001 $OS/output/launcher-build/launcher "[action.home]"
  mkdir -p $S/system/apps/br.foss.launcher/current/share
  install -m 0644 $OS/system/fonts/DejaVuSans.ttf $S/system/apps/br.foss.launcher/current/share/DejaVuSans.ttf
  printf '10001\n' > $S/system/data/system/home
  chmod 0644 $S/system/data/system/home
else
  echo "aviso: $OS/output/launcher-build/launcher nao existe (rode tools/build.sh); sem launcher na imagem" >&2
fi
# App de TESTE, so com WITH_TESTAPP=1 (nao entra no rootfs normal): instala br.foss.testapp como
# uid 10000, como o instalador deixaria (registro, manifesto, apps/<id>/current/bin/app e
# data/<id>). Ele grava $HOME/proof.txt com o que o spawnd lhe deu. Ver system/appsd/testapp.
if [ "${WITH_TESTAPP:-0}" = "1" ]; then
  build_installer
  g++ -std=c++17 -O2 -static -s $A/testapp.cpp -o $T/testapp
  install_system Teste br.foss.testapp 10000 $T/testapp background.audio
fi
# Apps de DEMONSTRACAO, so com WITH_DEMO_APPS=1: enche a grade do launcher (toque e rolagem) com o mesmo
# executavel (system/demoapp: desenha o uid e fecha ao toque) sob nomes diferentes. Sem o demoapp compilado cai
# no app de teste, que nao desenha nada. Nao entra no rootfs normal.
if [ "${WITH_DEMO_APPS:-0}" = "1" ]; then
  build_installer
  if [ -f $OS/output/demoapp-build/demoapp ]; then
    DEMO=$OS/output/demoapp-build/demoapp
  else
    echo "aviso: $OS/output/demoapp-build/demoapp nao existe (rode tools/build.sh); os demos usam o app de teste, que nao desenha" >&2
    [ -x $T/testapp ] || g++ -std=c++17 -O2 -static -s $A/testapp.cpp -o $T/testapp
    DEMO=$T/testapp
  fi
  n=10010
  for nome in Relogio Calculadora Notas Camera Galeria Musica Mapas Contatos Agenda Arquivos Clima; do
    id=br.foss.demo.$(echo $nome | tr 'A-Z' 'a-z')
    install_system $nome $id $n $DEMO
    # a fonte liga o campo de texto do demoapp (prova do teclado)
    mkdir -p $S/system/apps/$id/current/share
    install -m 0644 $OS/system/fonts/DejaVuSans.ttf $S/system/apps/$id/current/share/DejaVuSans.ttf
    n=$((n+1))
  done
  # app de prova da libcomponents (system/framework/demo)
  if [ -f $OS/output/components-build/components-demo ]; then
    install_system Componentes br.foss.demo.componentes $n $OS/output/components-build/components-demo
  fi
fi
# Ajustes e app do sistema: entra sempre que estiver compilado.
if [ -f $OS/output/components-build/ajustes ]; then
  build_installer
  install_system Ajustes br.foss.ajustes 10002 $OS/output/components-build/ajustes
fi
# Pacote de TESTE do installd, so com WITH_INSTALL_TEST=1: empacota o demoapp como br.foss.instalado com uma
# chave descartavel (output/installtest/key, nunca vai para o repositorio) e deixa em /test/demo.app.
# O selftest (--install /test/demo.app) instala, abre, fecha e remove por ele. Precisa do demoapp compilado.
if [ "${WITH_INSTALL_TEST:-0}" = "1" ]; then
  if [ -f $OS/output/demoapp-build/demoapp ]; then
    IT=$OS/output/installtest
    mkdir -p $IT/src/bin
    make -C $OS/sdk/app BUILD=$OS/output/app-host $OS/output/app-host/app >/dev/null
    APPTOOL=$OS/output/app-host/app
    printf 'format = 1\nid = "br.foss.instalado"\nname = "Instalado"\nversion = "1.0.0"\narchitecture = "aarch64"\ntype = "app"\napi_min = 1\napi_target = 1\ncategory = "tools"\nexecutable = "bin/app"\nlicense = "MIT"\n' > $IT/src/manifest
    install -m 0755 $OS/output/demoapp-build/demoapp $IT/src/bin/app
    chmod 0644 $IT/src/manifest
    rm -f $IT/key $IT/key.pub $IT/demo.app
    printf 'senha-so-do-teste\n' | $APPTOOL keygen $IT/key --senha-fd 0 >/dev/null
    printf 'senha-so-do-teste\n' | $APPTOOL pack $IT/src $IT/key $IT/demo.app --senha-fd 0 --nivel 3 >/dev/null
    mkdir -p $S/test
    install -m 0644 $IT/demo.app $S/test/demo.app
  else
    echo "aviso: WITH_INSTALL_TEST=1 mas $OS/output/demoapp-build/demoapp nao existe; sem /test/demo.app" >&2
  fi
fi
ln -sf /lib64/ld-linux-aarch64.so.1 $S/lib/ld-linux-aarch64.so.1
# Os servicos que nao sao root (dds 1000, spawnd 1010...) precisam atravessar e ler o
# sistema. A raiz e as pastas do sistema ficam r-x para todos, sem escrita para grupo e
# outros (a copia herda o modo 700 do repositorio no celular e o init recebia EACCES no exec).
chmod 755 $S
for d in system etc bin sbin lib lib64 usr apps; do
  [ -d $S/$d ] && chmod -R u+rwX,go+rX,go-w $S/$d
done
# O appsd (1002) e o spawnd (1010) leem o registro de apps do instalador (data/system/packages
# e manifests: lista de apps, nao e segredo). So atravessar e ler; data/system/pin e o resto
# continuam como o instalador criou.
for r in $S $S/system; do
  [ -d $r/data ] || continue
  chmod 755 $r/data
  [ -d $r/data/system ] && chmod 755 $r/data/system
  for d in packages manifests; do
    [ -d $r/data/system/$d ] && chmod -R u+rwX,go+rX,go-w $r/data/system/$d
  done
done
[ -d $S/data/apps ] && chmod 755 $S/data/apps
rm -f $OS/output/rootfs.img
# Mesa + gltest (tools/gl-bundle.sh), se foram gerados: teste do GL do sistema (ADR-0002)
if [ -d $OS/output/gl ]; then
    mkdir -p $S/system/gl
    cp -a $OS/output/gl/. $S/system/gl/
fi

# tamanho pelo conteudo, com folga para os dados; no minimo 512 MB (com o Mesa em /system/gl passa disso)
SIZE=$(($(du -sm $S | cut -f1) * 5 / 4 + 256))
[ $SIZE -ge 512 ] || SIZE=512
mke2fs -t ext4 -q -d $S $OS/output/rootfs.img ${SIZE}M
rm -rf $S
