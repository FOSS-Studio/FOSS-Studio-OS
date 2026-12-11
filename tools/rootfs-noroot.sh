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
# spawnd (tools/build.sh, passo Spawnd) vai para /system/spawnd/spawnd, o caminho do etc/services
if [ -f $OS/output/spawnd-build/spawnd ]; then
  mkdir -p $S/system/spawnd
  install -m 0755 $OS/output/spawnd-build/spawnd $S/system/spawnd/spawnd
else
  echo "aviso: $OS/output/spawnd-build/spawnd nao existe (rode tools/build.sh); o init vai pular o spawnd" >&2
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
ln -sf /lib64/ld-linux-aarch64.so.1 $S/lib/ld-linux-aarch64.so.1
# Os servicos que nao sao root (dds 1000, spawnd 1010...) precisam atravessar e ler o
# sistema. A raiz e as pastas do sistema ficam r-x para todos, sem escrita para grupo e
# outros (a copia herda o modo 700 do repositorio no celular e o init recebia EACCES no exec).
chmod 755 $S
for d in system etc bin sbin lib lib64 usr; do
  [ -d $S/$d ] && chmod -R u+rwX,go+rX,go-w $S/$d
done
# O appsd (1002) e o spawnd (1010) leem o registro de apps do instalador (data/system/packages
# e manifests: lista de apps, nao e segredo). So atravessar e ler; data/system/pin e o resto
# continuam como o instalador criou.
if [ -d $S/data ]; then
  chmod 755 $S/data
  [ -d $S/data/system ] && chmod 755 $S/data/system
  for d in packages manifests; do
    [ -d $S/data/system/$d ] && chmod -R u+rwX,go+rX,go-w $S/data/system/$d
  done
fi
rm -f $OS/output/rootfs.img
mke2fs -t ext4 -q -d $S $OS/output/rootfs.img 512M
rm -rf $S
