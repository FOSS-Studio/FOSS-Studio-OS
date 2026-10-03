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

FRAMEWORK_SRC=$OS_DIR/system/framework/src
FRAMEWORK_OUT=$OS_DIR/output/framework_classes
FRAMEWORK_JAR=$OS_DIR/output/framework.jar

# C++ framework (View/ViewCAPI/45 components) - separate from the Java
# framework above. Source lives in framework/cpp, render.c lives in
# system/render (moved out of framework/render - see BUILD_CPP_FRAMEWORK
# section below for why).
CPP_FRAMEWORK_SRC=$OS_DIR/system/framework/cpp
RENDER_SRC=$OS_DIR/system/render/render.c
CPP_FRAMEWORK_OUT=$OS_DIR/output/cpp_framework
CPP_FRAMEWORK_LIB=$OS_DIR/output/libcppframework.a

LAUNCHER_SRC=$OS_DIR/system/launcher/src
LAUNCHER_OUT=$OS_DIR/output/launcher_classes
LAUNCHER_JAR=$OS_DIR/output/launcher.jar

APPS_DIR=$OS_DIR/system/apps
APPS_OUT=$OS_DIR/output/apps

EXCLUDE="sdk output tools ramdisk lost+found"

# ── Load config ────────────────────────────────────────────────────
[ -f "$TOOLS/build.config" ] || err "build.config not found at $TOOLS/ — run buildconfig.py first"
source $TOOLS/build.config

# ── Java toolchain ─────────────────────────────────────────────────
JAVAC=$(which javac 2>/dev/null || echo "")
JAR=$(which jar 2>/dev/null || echo "")
[ -z "$JAVAC" ] && err "javac not found — install JDK"
[ -z "$JAR"   ] && err "jar not found — install JDK"
JAVA_VER=$($JAVAC -version 2>&1 | awk '{print $2}')
info "javac $JAVA_VER"

JAVA_FLAGS="-encoding UTF-8 --release 11"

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
    info "Compiling init..."
    cd $TOOLS
    aarch64-linux-gnu-gcc -static -o $RAMDISK/init init.c -I. -lpng -lz -lm
    ok "init compiled"
    cd $OS_DIR
fi

# ══════════════════════════════════════════════════════════════════
# DDS SERVER
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_DDS" = "true" ]; then
    step "DDS Server"
    info "Compiling dds server..."
    aarch64-linux-gnu-gcc -o $OS_DIR/system/server/dds \
        $OS_DIR/system/server/dds.c
    ok "dds server compiled"
fi

# ══════════════════════════════════════════════════════════════════
# JNI LIBS
# ══════════════════════════════════════════════════════════════════
#
# NOTE (found while wiring up BUILD_CPP_FRAMEWORK below): the
# librender.so step here compiles render.c as a JNI shared library
# from $OS_DIR/system/framework/render/render.c. That path and that
# JNI wrapping are BOTH stale now:
#   - render.c no longer has any JNIEXPORT functions - the JNI
#     wrapper was replaced with plain C (canvas_create/canvas_draw_*)
#     so RootC's ViewCAPI could call it directly.
#   - render.c's real location is now $OS_DIR/system/render/render.c
#     (moved out of framework/render/).
# Left this step exactly as it was rather than silently deleting it -
# if any Java app still loads librender.so via JNI, removing this
# would break it without warning. Decide whether Java apps still need
# JNI-wrapped rendering; if not, this whole step can be retired in
# favor of BUILD_CPP_FRAMEWORK below producing libcppframework.a.
if [ "$BUILD_JNI" = "true" ]; then
    step "JNI Libraries"

    JNI_INC=/usr/lib/jvm/java-21-openjdk-amd64/include
    JNI_INC_LINUX=$JNI_INC/linux
    LIB_OUT=$OS_DIR/system/framework/lib

    mkdir -p $LIB_OUT

    info "Compiling libddsjni.so..."
    aarch64-linux-gnu-gcc -shared -fPIC \
        -I$JNI_INC -I$JNI_INC_LINUX \
        -o $LIB_OUT/libddsjni.so \
        $OS_DIR/system/framework/jni/dds_jni.c
    ok "libddsjni.so"

    if [ -f "$OS_DIR/system/framework/render/render.c" ]; then
        info "Compiling librender.so..."
        aarch64-linux-gnu-gcc -shared -fPIC \
            -I$JNI_INC -I$JNI_INC_LINUX \
            -I$OS_DIR/system/framework/render \
            -o $LIB_OUT/librender.so \
            $OS_DIR/system/framework/render/render.c
        ok "librender.so"
    else
        warn "render.c não encontrado em framework/render/ (esperado - foi movido"
        warn "para system/render/ e não tem mais JNI) - pulando librender.so."
        warn "Veja BUILD_CPP_FRAMEWORK abaixo para o substituto real."
    fi
fi

# ══════════════════════════════════════════════════════════════════
# CPP FRAMEWORK (View/ViewCAPI/Button/45 componentes)
# ══════════════════════════════════════════════════════════════════
# Compiles render.c (plain C, no JNI) + every *CAPI.cpp facade into a
# single static library, libcppframework.a, cross-compiled for the
# device's real architecture (aarch64) - same toolchain the DDS
# Server step above already uses. This is what RootC links against.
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
# FRAMEWORK JAVA
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_FRAMEWORK" = "true" ]; then
    step "Framework Java"

    [ -d "$FRAMEWORK_SRC" ] || err "Framework source not found: $FRAMEWORK_SRC"

    JAVA_COUNT=$(find $FRAMEWORK_SRC -name "*.java" | wc -l)
    info "Compiling $JAVA_COUNT Java files..."

    rm -rf $FRAMEWORK_OUT
    mkdir -p $FRAMEWORK_OUT

    find $FRAMEWORK_SRC -name "*.java" > /tmp/fw_sources.txt
    $JAVAC $JAVA_FLAGS \
        -d $FRAMEWORK_OUT \
        @/tmp/fw_sources.txt \
        2>&1 | sed 's/^/  /' || err "Framework compilation failed"

    info "Packaging framework.jar..."
    $JAR cf $FRAMEWORK_JAR -C $FRAMEWORK_OUT .

    SIZE=$(du -sh $FRAMEWORK_JAR | cut -f1)
    ok "framework.jar ($SIZE) — $JAVA_COUNT classes"
fi

# ══════════════════════════════════════════════════════════════════
# LAUNCHER
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_LAUNCHER" = "true" ]; then
    step "Launcher"

    [ -d "$LAUNCHER_SRC" ]  || err "Launcher source not found: $LAUNCHER_SRC"
    [ -f "$FRAMEWORK_JAR" ] || err "framework.jar not found — set BUILD_FRAMEWORK=true"

    CONF=$OS_DIR/system/launcher/app.conf
    [ -f "$CONF" ] || err "app.conf not found at $OS_DIR/system/launcher/"
    MAIN_CLASS=$(grep "^main=" $CONF | cut -d= -f2 | tr -d ' ')
    APP_NAME_L=$(grep "^name=" $CONF | cut -d= -f2 | tr -d ' ')
    [ -z "$MAIN_CLASS" ] && err "app.conf is missing 'main='"

    JAVA_COUNT=$(find $LAUNCHER_SRC -name "*.java" | wc -l)
    info "Compiling $APP_NAME_L ($JAVA_COUNT files)..."

    rm -rf $LAUNCHER_OUT
    mkdir -p $LAUNCHER_OUT

    find $LAUNCHER_SRC -name "*.java" > /tmp/launcher_sources.txt
    $JAVAC $JAVA_FLAGS \
        -cp $FRAMEWORK_JAR \
        -d $LAUNCHER_OUT \
        @/tmp/launcher_sources.txt \
        2>&1 | sed 's/^/  /' || err "Launcher compilation failed"

    info "Packaging ${APP_NAME_L}.jar..."
    $JAR cfe $LAUNCHER_JAR $MAIN_CLASS -C $LAUNCHER_OUT .

    SIZE=$(du -sh $LAUNCHER_JAR | cut -f1)
    ok "${APP_NAME_L}.jar ($SIZE) — main: $MAIN_CLASS"
fi

# ══════════════════════════════════════════════════════════════════
# SYSTEM APPS  (/system/apps/*)
# ══════════════════════════════════════════════════════════════════
if [ "$BUILD_APPS" = "true" ]; then
    step "System Apps"

    [ -f "$FRAMEWORK_JAR" ] || err "framework.jar not found — set BUILD_FRAMEWORK=true"

    if [ ! -d "$APPS_DIR" ] || [ -z "$(ls -A $APPS_DIR 2>/dev/null)" ]; then
        warn "No apps found in $APPS_DIR — skipping"
    else
        mkdir -p $APPS_OUT
        APP_COUNT=0

        for APP_PATH in $APPS_DIR/*/; do
            APP=$(basename $APP_PATH)
            APP_SRC=$APP_PATH/src
            APP_CONF=$APP_PATH/app.conf
            APP_OUT_DIR=$APPS_OUT/$APP
            APP_JAR=$APPS_OUT/$APP/$APP.jar

            [ -d "$APP_SRC" ]  || { warn "  $APP: no src/ — skipping"; continue; }
            [ -f "$APP_CONF" ] || { warn "  $APP: no app.conf — skipping"; continue; }

            MAIN_CLASS=$(grep "^main=" $APP_CONF | cut -d= -f2 | tr -d ' ')
            [ -z "$MAIN_CLASS" ] && { warn "  $APP: app.conf missing 'main=' — skipping"; continue; }

            JAVA_COUNT=$(find $APP_SRC -name "*.java" | wc -l)
            info "Compiling $APP ($JAVA_COUNT files)..."

            rm -rf $APP_OUT_DIR/classes
            mkdir -p $APP_OUT_DIR/classes

            find $APP_SRC -name "*.java" > /tmp/${APP}_sources.txt
            $JAVAC $JAVA_FLAGS \
                -cp $FRAMEWORK_JAR \
                -d $APP_OUT_DIR/classes \
                @/tmp/${APP}_sources.txt \
                2>&1 | sed 's/^/    /' || err "Failed to compile $APP"

            $JAR cfe $APP_JAR $MAIN_CLASS -C $APP_OUT_DIR/classes .
            [ -d "$APP_PATH/res" ] && cp -r $APP_PATH/res $APP_OUT_DIR/

            SIZE=$(du -sh $APP_JAR | cut -f1)
            ok "  $APP.jar ($SIZE)"
            APP_COUNT=$((APP_COUNT + 1))
        done

        ok "$APP_COUNT app(s) compiled"
    fi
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

    # framework.jar + .so → /system/framework/
    info "  installing framework..."
    sudo mkdir -p /tmp/rootfs_mount/system/framework
    sudo cp $FRAMEWORK_JAR /tmp/rootfs_mount/system/framework/ || true
    sudo cp $OS_DIR/system/framework/lib/*.so \
        /tmp/rootfs_mount/system/framework/ 2>/dev/null || true

    # libcppframework.a → /system/framework/ too, alongside framework.jar -
    # RootC binaries link against this at their own build time (not
    # something the rootfs itself needs to "run", but installing it here
    # keeps every framework artifact in one place for RootC app builds
    # that happen on-device or reference this path).
    if [ -f "$CPP_FRAMEWORK_LIB" ]; then
        info "  installing libcppframework.a..."
        sudo cp $CPP_FRAMEWORK_LIB /tmp/rootfs_mount/system/framework/
    fi

    # launcher.jar + res/ → /system/launcher/
    if [ -f "$LAUNCHER_JAR" ]; then
        info "  installing launcher..."
        sudo mkdir -p /tmp/rootfs_mount/system/launcher
        sudo cp $LAUNCHER_JAR /tmp/rootfs_mount/system/launcher/
        [ -d "$OS_DIR/system/launcher/res" ] && \
            sudo cp -r $OS_DIR/system/launcher/res /tmp/rootfs_mount/system/launcher/
    fi

    # system apps → /system/apps/
    if [ -d "$APPS_OUT" ] && [ "$(ls -A $APPS_OUT 2>/dev/null)" ]; then
        info "  installing system apps..."
        sudo mkdir -p /tmp/rootfs_mount/system/apps
        sudo cp -r $APPS_OUT/* /tmp/rootfs_mount/system/apps/
    fi

    # /dt/apps/ — empty, reserved for user apps
    sudo mkdir -p /tmp/rootfs_mount/dt/apps

    # java wrapper script
    sudo mkdir -p /tmp/rootfs_mount/bin
    sudo tee /tmp/rootfs_mount/bin/java > /dev/null << 'JAVA_WRAPPER'
#!/bin/sh
export LD_LIBRARY_PATH=/system/framework:/vendor/jre/lib:/vendor/jre/lib/server
exec /vendor/jre/bin/java "$@"
JAVA_WRAPPER
    sudo chmod +x /tmp/rootfs_mount/bin/java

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
        --cmdline "root=/dev/vda rw console=ttyAMA0 init=/init" \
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
