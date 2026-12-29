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

# C++ framework (View/ViewCAPI/45 components) - separate from the Java
# framework above. Source lives in framework/cpp, render.c lives in
# system/render (moved out of framework/render - see BUILD_CPP_FRAMEWORK
# section below for why).
CPP_FRAMEWORK_SRC=$OS_DIR/system/framework/cpp
RENDER_SRC=$OS_DIR/system/render/render.c
CPP_FRAMEWORK_OUT=$OS_DIR/output/cpp_framework
CPP_FRAMEWORK_LIB=$OS_DIR/output/libcppframework.a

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
# CPP FRAMEWORK (View/ViewCAPI/Button/45 componentes)
# ══════════════════════════════════════════════════════════════════
# Compiles render.c (plain C, no JNI) + every *CAPI.cpp facade into a
# single static library, libcppframework.a, cross-compiled for the
# device's real architecture (aarch64) - same toolchain the DDS
# step above already uses. This is what RootC links against.
if [ "$BUILD_CPP_FRAMEWORK" = "true" ]; then
    step "C++ Framework"

    [ -f "$RENDER_SRC" ] || err "render.c not found at $RENDER_SRC"
    [ -d "$CPP_FRAMEWORK_SRC" ] || err "C++ framework source not found: $CPP_FRAMEWORK_SRC"

    mkdir -p $CPP_FRAMEWORK_OUT
    cd $CPP_FRAMEWORK_OUT

    # render.c now uses libpng (canvas_load_image/canvas_draw_image) - it
    # needs an aarch64-targeted <png.h> to compile, and whoever links
    # libcppframework.a into a final executable will need aarch64 -lpng/-lz
    # at THAT point (this step only archives .o files with `ar`, which
    # doesn't resolve symbols, so it can't fail here even if libpng isn't
    # set up - the failure would show up downstream, at the real link).
    #
    # KNOWN GAP (resolvido - ver build_aarch64_libpng_sysroot.sh): não
    # existe pacote aarch64-linux-gnu-libpng oficial no Arch (confirmado -
    # nem repo oficial nem AUR, diferente de gcc/binutils/glibc que TÊM
    # pacote cross oficial). Rode build_aarch64_libpng_sysroot.sh uma vez
    # (builda zlib+libpng do zero, cross-compilados, testado de ponta a
    # ponta). Mesma classe de problema que já tinha pego o init.c
    # (BUILD_INIT) antes desta mudança - não é novo.
    #
    # Auto-detect: se CROSS_SYSROOT_INCLUDE/LIB não foram exportados à
    # mão, procura no local padrão que build_aarch64_libpng_sysroot.sh
    # usa (~/aarch64-sysroot) antes de desistir. Export manual sempre
    # tem prioridade, pra quem tiver o sysroot em outro lugar.
    DEFAULT_SYSROOT="$HOME/aarch64-sysroot"
    if [ -z "${CROSS_SYSROOT_INCLUDE:-}" ] && [ -f "$DEFAULT_SYSROOT/include/png.h" ]; then
        CROSS_SYSROOT_INCLUDE="$DEFAULT_SYSROOT/include"
    fi
    if [ -z "${CROSS_SYSROOT_LIB:-}" ] && [ -f "$DEFAULT_SYSROOT/lib/libpng.a" ]; then
        CROSS_SYSROOT_LIB="$DEFAULT_SYSROOT/lib"
    fi
    CROSS_SYSROOT_INCLUDE=${CROSS_SYSROOT_INCLUDE:-}
    CROSS_SYSROOT_LIB=${CROSS_SYSROOT_LIB:-}
    PNG_CROSS_CFLAGS=""
    [ -n "$CROSS_SYSROOT_INCLUDE" ] && PNG_CROSS_CFLAGS="-I$CROSS_SYSROOT_INCLUDE"

    if [ -n "$CROSS_SYSROOT_INCLUDE" ]; then
        info "Sysroot aarch64 encontrado: $CROSS_SYSROOT_INCLUDE"
    else
        warn "Sysroot aarch64 não encontrado (nem em \$CROSS_SYSROOT_INCLUDE, nem em $DEFAULT_SYSROOT) - render.c pode falhar por falta de <png.h>. Rode build_aarch64_libpng_sysroot.sh primeiro."
    fi

    info "Compiling render.c (aarch64)..."
    aarch64-linux-gnu-gcc -c -O2 -Wall \
        -I$(dirname $RENDER_SRC) \
        $PNG_CROSS_CFLAGS \
        $RENDER_SRC -o render.o \
        || err "render.c failed to compile for aarch64 - if this is a missing <png.h>, see the KNOWN GAP note above this step in build.sh"
    ok "render.o"

    CPP_OBJS="render.o"
    CAPI_COUNT=0
    for src in $CPP_FRAMEWORK_SRC/*CAPI.cpp; do
        name=$(basename "$src" .cpp)
        info "Compiling $name.cpp (aarch64)..."
        aarch64-linux-gnu-g++ -std=c++17 -c -O2 -Wall \
            -I$CPP_FRAMEWORK_SRC \
            "$src" -o "$name.o"
        CPP_OBJS="$CPP_OBJS $name.o"
        CAPI_COUNT=$((CAPI_COUNT + 1))
    done
    ok "$CAPI_COUNT *CAPI.cpp compiled"

    info "Packaging libcppframework.a..."
    aarch64-linux-gnu-ar rcs $CPP_FRAMEWORK_LIB $CPP_OBJS

    SIZE=$(du -sh $CPP_FRAMEWORK_LIB | cut -f1)
    ok "libcppframework.a ($SIZE) — $((CAPI_COUNT + 1)) objects"
    info "Nota: quem linkar libcppframework.a num executável final vai precisar de -lpng -lz (aarch64) nesse link - não é feito aqui, esta etapa só arquiva."
    cd $OS_DIR
fi

# ══════════════════════════════════════════════════════════════════
# RAMDISK
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_RAMDISK" = "true" ]; then
    step "Ramdisk"
    info "Generating ramdisk.img..."
    cd $RAMDISK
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

    # libcppframework.a → /system/framework/ too, alongside framework.jar -
    # RootC binaries link against this at their own build time (not
    # something the rootfs itself needs to "run", but installing it here
    # keeps every framework artifact in one place for RootC app builds
    # that happen on-device or reference this path).
    if [ -f "$CPP_FRAMEWORK_LIB" ]; then
        info "  installing libcppframework.a..."
        sudo cp $CPP_FRAMEWORK_LIB /tmp/rootfs_mount/system/framework/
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
