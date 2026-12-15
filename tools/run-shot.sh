#!/bin/bash
# Como run-cli.sh, mas com a tela virtual ligada sem janela (-display none) e o monitor do QEMU no mesmo
# terminal: Ctrl+A e depois C alterna entre o console do sistema e o monitor. No monitor,
#   screendump /caminho/foto.ppm
# grava a tela do guest (o que o fb mostra). Sair: Ctrl+A e depois X.

OS_DIR=~/os
OUTPUT=$OS_DIR/output

qemu-system-aarch64 \
  -M virt \
  -cpu cortex-a57 \
  -m 2048 \
  -kernel $OUTPUT/Image \
  -initrd $OUTPUT/ramdisk.img \
  -drive file=$OUTPUT/rootfs.img,format=raw,if=none,id=hd0 \
  -device virtio-blk-device,drive=hd0 \
  -device virtio-gpu-pci \
  -display none \
  -serial mon:stdio \
  -append "root=/dev/vda rw console=ttyAMA0 init=/init"
