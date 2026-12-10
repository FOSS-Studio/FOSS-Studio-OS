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
ln -sf /lib64/ld-linux-aarch64.so.1 $S/lib/ld-linux-aarch64.so.1
# Os servicos que nao sao root (dds 1000, spawnd 1010...) precisam atravessar e ler o
# sistema. A raiz e as pastas do sistema ficam r-x para todos, sem escrita para grupo e
# outros (a copia herda o modo 700 do repositorio no celular e o init recebia EACCES no exec).
chmod 755 $S
for d in system etc bin sbin lib lib64 usr; do
  [ -d $S/$d ] && chmod -R u+rwX,go+rX,go-w $S/$d
done
rm -f $OS/output/rootfs.img
mke2fs -t ext4 -q -d $S $OS/output/rootfs.img 512M
rm -rf $S
