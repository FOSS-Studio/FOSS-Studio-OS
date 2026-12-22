#!/bin/bash
# Como run-cli.sh, mas com a tela virtual ligada sem janela (-display none) e o monitor do QEMU no mesmo
# terminal (teclado e tablet virtuais ligados; toque e tecla de fora: tools/qemu-input.py, que fala com
# o socket QMP abaixo). Ctrl+A e depois C alterna entre o console do sistema e o monitor. No monitor,
#   screendump /caminho/foto.ppm
# grava a tela do guest (o que o fb mostra). Sair: Ctrl+A e depois X.

OS_DIR=~/os
OUTPUT=$OS_DIR/output
QMP=${TMPDIR:-/tmp}/qemu-qmp.sock
rm -f "$QMP"

qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a57 \
  -m 2048 \
  -kernel $OUTPUT/Image \
  -initrd $OUTPUT/ramdisk.img \
  -drive file=$OUTPUT/rootfs.img,format=raw,if=none,id=hd0 \
  -device virtio-blk-device,drive=hd0 \
  -device virtio-gpu-pci \
  -device virtio-keyboard-pci \
  -device virtio-tablet-pci \
  -display none \
  -serial mon:stdio \
  -qmp unix:$QMP,server,nowait \
  -append "root=/dev/vda rw console=ttyAMA0 printk.devkmsg=on init=/init"
