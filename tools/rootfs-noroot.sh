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
ln -sf /lib64/ld-linux-aarch64.so.1 $S/lib/ld-linux-aarch64.so.1
rm -f $OS/output/rootfs.img
mke2fs -t ext4 -q -d $S $OS/output/rootfs.img 512M
rm -rf $S
