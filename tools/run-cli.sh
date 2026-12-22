#!/bin/bash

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
  -device virtio-keyboard-pci \
  -device virtio-tablet-pci \
  -nographic \
  -append "root=/dev/vda rw console=ttyAMA0 printk.devkmsg=on init=/init"
