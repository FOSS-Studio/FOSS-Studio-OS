#!/bin/bash
set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
BLUE='\033[0;34m'
CYAN='\033[0;36m'
NC='\033[0m'

BUILD_START=$(date +%s)

ok()   { echo -e "${GREEN}[OK]${NC} $1"; }
err()  { echo -e "${RED}[ERROR]${NC} $1"; exit 1; }
info() { echo -e "${BLUE}[INFO]${NC} $1"; }
warn() { echo -e "${YELLOW}[WARN]${NC} $1"; }
step() { echo -e "\n${CYAN}══════════════════════════════════${NC}"; echo -e "${CYAN}  $1${NC}"; echo -e "${CYAN}══════════════════════════════════${NC}"; }

# ── Sudo upfront ───────────────────────────────────────────────────
if [ "$EUID" -ne 0 ]; then
    echo -e "${CYAN}  OS Mobile ARM64 — Build System${NC}"
    echo -e "${YELLOW}  Requesting sudo for rootfs mount operations...${NC}"
    sudo -v || err "sudo authentication failed"
    # Keep sudo alive for the duration of the build
    ( while true; do sudo -n true; sleep 50; done ) &
    SUDO_KEEPALIVE_PID=$!
    trap "kill $SUDO_KEEPALIVE_PID 2>/dev/null" EXIT
fi

# ── Base directories ───────────────────────────────────────────────
OS_DIR=${MOSB_OS:-/os}
OUTPUT=$OS_DIR/output
TOOLS=$OS_DIR/tools
RAMDISK=$OS_DIR/ramdisk

EXCLUDE="sdk output tools ramdisk lost+found"

# ── Load config ────────────────────────────────────────────────────
[ -f "$TOOLS/build.config" ] || err "build.config not found at $TOOLS/ — run buildconfig.py first"
source $TOOLS/build.config

mkdir -p $OUTPUT

# ══════════════════════════════════════════════════════════════════
# SPLASH
# ══════════════════════════════════════════════════════════════════
# Gated behind BUILD_SPLASH (default: on, same as always) so it can be
# skipped without editing this file - e.g. png2header segfaulting on
# your machine, unrelated to anything else in this script. Add
# `BUILD_SPLASH=false` to build.config to skip it.
if [ "$BUILD_SPLASH" != "false" ]; then
    step "Splash"
    info "Generating splash.h..."
    $TOOLS/png2header $OS_DIR/system/splash.png
    mv -f splash.h $TOOLS/splash.h 2>/dev/null || true
    ok "splash.h generated"
else
    warn "Splash pulado (BUILD_SPLASH=false)"
fi

# ══════════════════════════════════════════════════════════════════
# INIT
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_INIT" = "true" ]; then
    step "Init"
    info "Compiling init (system/init)..."
    # static: roda no ramdisk, antes de existir /lib. -I../../tools acha o splash.h
    # gerado no passo Splash. Os objetos ficam em output/, fora do rootfs.
    make -C $OS_DIR/system/init $OUTPUT/init-build/init BUILD=$OUTPUT/init-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "init: compilacao falhou"
    cp $OUTPUT/init-build/init $RAMDISK/init
    ok "init compiled"
    cd $OS_DIR
fi

# ══════════════════════════════════════════════════════════════════
# MKE2FS (e2fsprogs, ADR-0007): formata o disco de dados
# ══════════════════════════════════════════════════════════════════
# A fonte e baixada e compilada uma vez; o passo ROOTFS instala em /system/e2fs/mke2fs.
if [ "${BUILD_E2FSPROGS:-true}" = "true" ]; then
    step "mke2fs"
    sh $TOOLS/e2fsprogs.sh $OUTPUT/e2fs || err "e2fsprogs: compilacao falhou (precisa de git e de rede na primeira vez)"
    ok "mke2fs ready"
    cd $OS_DIR
fi

# ══════════════════════════════════════════════════════════════════
# SPAWND
# ══════════════════════════════════════════════════════════════════
# Gated behind BUILD_SPAWND (default: on). O binario vai para output/ e o passo ROOTFS
# o instala em /system/spawnd/spawnd, o caminho que o etc/services usa.
if [ "${BUILD_SPAWND:-true}" = "true" ]; then
    step "Spawnd"
    info "Compiling spawnd (system/spawnd)..."
    make -C $OS_DIR/system/spawnd $OUTPUT/spawnd-build/spawnd BUILD=$OUTPUT/spawnd-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "spawnd: compilacao falhou"
    ok "spawnd compiled"
fi

# ══════════════════════════════════════════════════════════════════
# APPSD E APPCTL
# ══════════════════════════════════════════════════════════════════
# Gated behind BUILD_APPSD (default: on). O passo ROOTFS instala o appsd em
# /system/appsd/appsd (etc/services) e o appctl em /bin/appctl.
if [ "${BUILD_APPSD:-true}" = "true" ]; then
    step "Appsd"
    info "Compiling appsd and appctl (system/appsd)..."
    make -C $OS_DIR/system/appsd $OUTPUT/appsd-build/appsd $OUTPUT/appsd-build/appctl BUILD=$OUTPUT/appsd-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "appsd: compilacao falhou"
    ok "appsd and appctl compiled"
fi

# ══════════════════════════════════════════════════════════════════
# INSTALLD E INSTCTL
# ══════════════════════════════════════════════════════════════════
# Gated behind BUILD_INSTALLD (default: on). O passo ROOTFS instala o installd em
# /system/installd/installd (etc/services) e o instctl em /bin/instctl. Ver docs/installd.md.
if [ "${BUILD_INSTALLD:-true}" = "true" ]; then
    step "Installd"
    info "Compiling installd and instctl (system/installd)..."
    make -C $OS_DIR/system/installd $OUTPUT/installd-build/installd $OUTPUT/installd-build/instctl BUILD=$OUTPUT/installd-build \
        CXX="aarch64-linux-gnu-g++ -static -s" CC="aarch64-linux-gnu-gcc -static -s" || err "installd: compilacao falhou"
    ok "installd and instctl compiled"
fi

# ══════════════════════════════════════════════════════════════════
# DDS NOVO (compositor em system/dds)
# ══════════════════════════════════════════════════════════════════
# Gated behind BUILD_DDSD (default: on). O passo ROOTFS instala o dds em /system/dds/dds, o app de
# prova em /bin/ddsdemo, o inputd (system/inputd, a entrada) em /system/inputd/inputd e o launcher
# (system/launcher) como app em apps/br.foss.launcher. O etc/services
# sobe o dds e o inputd. Ver docs/compositor.md e docs/inputd.md.
if [ "${BUILD_DDSD:-true}" = "true" ]; then
    step "DDS novo"
    info "Compiling dds compositor (system/dds)..."
    make -C $OS_DIR/system/dds $OUTPUT/ddsd-build/dds $OUTPUT/ddsd-build/ddsdemo BUILD=$OUTPUT/ddsd-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "dds novo: compilacao falhou"
    ok "dds compositor compiled"
    info "Compiling inputd (system/inputd)..."
    make -C $OS_DIR/system/inputd $OUTPUT/inputd-build/inputd BUILD=$OUTPUT/inputd-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "inputd: compilacao falhou"
    ok "inputd compiled"
    info "Compiling teclado (system/teclado)..."
    make -C $OS_DIR/system/teclado $OUTPUT/teclado-build/teclado BUILD=$OUTPUT/teclado-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "teclado: compilacao falhou"
    ok "teclado compiled"
    info "Compiling systemui (system/systemui)..."
    make -C $OS_DIR/system/systemui $OUTPUT/systemui-build/systemui BUILD=$OUTPUT/systemui-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "systemui: compilacao falhou"
    ok "systemui compiled"
    info "Compiling launcher (system/launcher)..."
    make -C $OS_DIR/system/launcher $OUTPUT/launcher-build/launcher BUILD=$OUTPUT/launcher-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "launcher: compilacao falhou"
    ok "launcher compiled"
    info "Compiling demoapp (system/demoapp)..."
    make -C $OS_DIR/system/demoapp $OUTPUT/demoapp-build/demoapp BUILD=$OUTPUT/demoapp-build \
        CXX="aarch64-linux-gnu-g++ -static -s" || err "demoapp: compilacao falhou"
    ok "demoapp compiled"
fi

# ══════════════════════════════════════════════════════════════════
# LIBCOMPONENTS (interface dos apps, ADR-0006)
# ══════════════════════════════════════════════════════════════════
# libcomponents.so.1 e o app de prova. O rootfs instala a biblioteca e a fonte em /system/framework.
if [ "${BUILD_CPP_FRAMEWORK:-true}" = "true" ]; then
    step "libcomponents"
    make -C $OS_DIR/system/framework/cpp all BUILD=$OUTPUT/components-build \
        CXX="aarch64-linux-gnu-g++" CC="aarch64-linux-gnu-gcc" || err "libcomponents: compilacao falhou"
    aarch64-linux-gnu-strip $OUTPUT/components-build/libcomponents.so.1
    ok "libcomponents compiled"
fi

# ══════════════════════════════════════════════════════════════════
# RAMDISK
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_RAMDISK" = "true" ]; then
    step "Ramdisk"
    info "Generating ramdisk.img..."
    cd $RAMDISK
    mkdir -p proc sys dev mnt   # pontos de montagem: o git nao guarda pasta vazia
    find . | cpio -H newc -o | gzip > $OUTPUT/ramdisk.img
    SIZE=$(du -sh $OUTPUT/ramdisk.img | cut -f1)
    ok "ramdisk.img ($SIZE)"
    cd $OS_DIR
fi

# ══════════════════════════════════════════════════════════════════
# ROOTFS
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_ROOTFS" = "true" ]; then
    step "Rootfs"
    info "Generating rootfs.img (512MB)..."

    dd if=/dev/zero of=$OUTPUT/rootfs.img bs=1M count=512 status=none
    mkfs.ext4 -q $OUTPUT/rootfs.img
    mkdir -p /tmp/rootfs_mount
    sudo mount -o loop $OUTPUT/rootfs.img /tmp/rootfs_mount

    # Copy base system
    for dir in $OS_DIR/*/; do
        dirname=$(basename $dir)
        skip=0
        for ex in $EXCLUDE; do [ "$dirname" = "$ex" ] && skip=1 && break; done
        if [ $skip -eq 0 ]; then
            info "  copying $dirname..."
            sudo cp -a $dir /tmp/rootfs_mount/
        fi
    done

    # Servicos que nao sao root (dds 1000, spawnd 1010...) precisam atravessar e ler o
    # sistema: raiz e pastas do sistema r-x para todos, sem escrita para grupo e outros.
    sudo chmod 755 /tmp/rootfs_mount
    for d in system etc bin sbin lib lib64 usr; do
        [ -d /tmp/rootfs_mount/$d ] && sudo chmod -R u+rwX,go+rX,go-w /tmp/rootfs_mount/$d
    done

    sudo mkdir -p /tmp/rootfs_mount/system/framework

    if [ -f "$OUTPUT/e2fs/mke2fs" ]; then
        info "  installing mke2fs..."
        sudo install -D -m 0755 $OUTPUT/e2fs/mke2fs /tmp/rootfs_mount/system/e2fs/mke2fs
    fi

    # spawnd -> /system/spawnd/spawnd (o init o inicia como uid 1010, ver etc/services)
    if [ -f "$OUTPUT/spawnd-build/spawnd" ]; then
        info "  installing spawnd..."
        sudo install -D -m 0755 $OUTPUT/spawnd-build/spawnd /tmp/rootfs_mount/system/spawnd/spawnd
    fi

    # dds novo -> /system/dds/dds (uid 1000, etc/services; docs/compositor.md)
    if [ -f "$OUTPUT/ddsd-build/dds" ]; then
        info "  installing dds (compositor)..."
        sudo install -D -m 0755 $OUTPUT/ddsd-build/dds /tmp/rootfs_mount/system/dds/dds
    fi
    if [ -f "$OUTPUT/ddsd-build/ddsdemo" ]; then
        info "  installing ddsdemo..."
        sudo install -D -m 0755 $OUTPUT/ddsd-build/ddsdemo /tmp/rootfs_mount/bin/ddsdemo
    fi

    # teclado -> /system/teclado/teclado (uid 1008, etc/services; docs/teclado.md)
    if [ -f "$OUTPUT/teclado-build/teclado" ]; then
        info "  installing teclado..."
        sudo install -D -m 0755 $OUTPUT/teclado-build/teclado /tmp/rootfs_mount/system/teclado/teclado
    fi

    # systemui -> /system/systemui/systemui (uid 1007, etc/services; docs/systemui.md)
    if [ -f "$OUTPUT/systemui-build/systemui" ]; then
        info "  installing systemui..."
        sudo install -D -m 0755 $OUTPUT/systemui-build/systemui /tmp/rootfs_mount/system/systemui/systemui
    fi

    # inputd -> /system/inputd/inputd (uid 1001, etc/services; docs/inputd.md)
    if [ -f "$OUTPUT/inputd-build/inputd" ]; then
        info "  installing inputd..."
        sudo install -D -m 0755 $OUTPUT/inputd-build/inputd /tmp/rootfs_mount/system/inputd/inputd
    fi

    # appsd -> /system/appsd/appsd (uid 1002, etc/services) e appctl -> /bin/appctl
    if [ -f "$OUTPUT/appsd-build/appsd" ]; then
        info "  installing appsd..."
        sudo install -D -m 0755 $OUTPUT/appsd-build/appsd /tmp/rootfs_mount/system/appsd/appsd
    fi
    if [ -f "$OUTPUT/appsd-build/appctl" ]; then
        info "  installing appctl..."
        sudo install -D -m 0755 $OUTPUT/appsd-build/appctl /tmp/rootfs_mount/bin/appctl
    fi

    # installd -> /system/installd/installd (uid 1003, etc/services) e instctl -> /bin/instctl
    if [ -f "$OUTPUT/installd-build/installd" ]; then
        info "  installing installd..."
        sudo install -D -m 0755 $OUTPUT/installd-build/installd /tmp/rootfs_mount/system/installd/installd
    fi
    if [ -f "$OUTPUT/installd-build/instctl" ]; then
        info "  installing instctl..."
        sudo install -D -m 0755 $OUTPUT/installd-build/instctl /tmp/rootfs_mount/bin/instctl
    fi

    # interface dos apps (ADR-0006)
    if [ -f "$OUTPUT/components-build/libcomponents.so.1" ]; then
        info "  installing libcomponents..."
        sudo install -D -m 0755 $OUTPUT/components-build/libcomponents.so.1 /tmp/rootfs_mount/system/framework/libcomponents.so.1
        sudo install -m 0644 $OS_DIR/system/fonts/DejaVuSans.ttf /tmp/rootfs_mount/system/framework/DejaVuSans.ttf
        for f in Inter-Regular.ttf Inter-SemiBold.ttf Inter-LICENSE.txt; do
            sudo install -m 0644 $OS_DIR/system/fonts/$f /tmp/rootfs_mount/system/framework/$f
        done
    fi

    # /dt/apps/ — empty, reserved for user apps
    sudo mkdir -p /tmp/rootfs_mount/dt/apps

    # dynamic linker symlink
    sudo ln -sf /lib64/ld-linux-aarch64.so.1 \
        /tmp/rootfs_mount/lib/ld-linux-aarch64.so.1 2>/dev/null || true

    sudo sync
    sudo umount /tmp/rootfs_mount

    SIZE=$(du -sh $OUTPUT/rootfs.img | cut -f1)
    ok "rootfs.img ($SIZE)"
fi

# ══════════════════════════════════════════════════════════════════
# BOOT IMAGE
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_BOOTIMG" = "true" ]; then
    step "Boot Image"
    info "Generating boot.img..."
    mkbootimg \
        --kernel $OUTPUT/Image \
        --ramdisk $OUTPUT/ramdisk.img \
        --cmdline "root=/dev/vda rw console=ttyAMA0 printk.devkmsg=on init=/init" \
        --os_version 1.0 \
        --os_patch_level 2026-03 \
        --output $OUTPUT/boot.img
    SIZE=$(du -sh $OUTPUT/boot.img | cut -f1)
    ok "boot.img ($SIZE)"
fi

# ══════════════════════════════════════════════════════════════════
# SUMMARY
# ══════════════════════════════════════════════════════════════════
echo ""
echo -e "${CYAN}══════════════════════════════════${NC}"
BUILD_END=$(date +%s)
BUILD_TIME=$((BUILD_END - BUILD_START))
ok "Build completed in ${BUILD_TIME}s"
echo ""
info "Output files:"
ls -lh $OUTPUT/ 2>/dev/null | grep -v "^total" | sed 's/^/  /'
echo -e "${CYAN}══════════════════════════════════${NC}"
