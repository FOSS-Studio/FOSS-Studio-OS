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
rm -f $OS/output/rootfs.img
mke2fs -t ext4 -q -d $S $OS/output/rootfs.img 512M
rm -rf $S
