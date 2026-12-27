#!/bin/bash
# QEMU com GL do Android (ADR-0002, etapa 1). Roda no Termux. Nao mexe no QEMU instalado: tudo fica em ~/qemu-gl.
#
#   tools/qemu-gl.sh build   baixa o QEMU, aplica os patches, compila (demora; deixe na tomada)
#   tools/qemu-gl.sh test    liga o ~/foss.osb por 2 min com virtio-gpu-gl e mostra o que importa
#
# Patches usados (fixados por commit, baixados na hora): os do termux-packages para o QEMU compilar no
# Android, e os de github.com/oumeng086-prog/omom-qemu-android-virgl (GPL-2.0), com dois ajustes feitos aqui.
set -euo pipefail

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
D=${QEMU_GL_DIR:-$HOME/qemu-gl}
VER=11.1.4
SHA=2ec793f6eb71425797906837e05f7539df2ba580810d5bcfcbb06f2dc9b07458
TP_REV=6f33d420d7071d3ae03abe24ceaba20b5535b69d
OMOM_REV=37ff1e3
KHR_REV=aa39a34729e6d20b0b982e279c351976a5c91075  # github.com/KhronosGroup/EGL-Registry
SRC=$D/qemu-$VER
TP=$D/termux-packages/packages/qemu-system-x86-64-headless
JOBS=${JOBS:-4}

say()  { printf '== %s\n' "$*"; }
fail() { printf 'FALHOU: %s\n' "$*" >&2; exit 1; }

fetch() {
    mkdir -p "$D"; cd "$D"
    if [ ! -d termux-packages ]; then
        git clone -q --filter=blob:none --sparse https://github.com/termux/termux-packages.git
        git -C termux-packages sparse-checkout set packages/qemu-system-x86-64-headless
    fi
    git -C termux-packages checkout -q "$TP_REV"
    [ -d omom ] || git clone -q https://github.com/oumeng086-prog/omom-qemu-android-virgl.git omom
    git -C omom checkout -q "$OMOM_REV"
    if [ ! -d "$SRC" ]; then
        [ -f "qemu-$VER.tar.xz" ] || curl -fL -o "qemu-$VER.tar.xz" "https://download.qemu.org/qemu-$VER.tar.xz"
        echo "$SHA  qemu-$VER.tar.xz" | sha256sum -c - >/dev/null || fail "o arquivo do QEMU nao confere; apague $D/qemu-$VER.tar.xz"
        tar xf "qemu-$VER.tar.xz"
    fi
}

patch_src() {
    [ -f "$SRC/.fsos-patched" ] && return 0
    cd "$SRC"
    local p
    for p in "$TP"/*.patch; do
        sed "s#@TERMUX_PREFIX@#$PREFIX#g" "$p" | patch -p1 -s || fail "patch do Termux nao aplicou: ${p##*/}"
    done
    for p in "$D"/omom/patches/upstream/*.patch; do
        patch -p1 -s < "$p" || fail "patch de GL nao aplicou: ${p##*/}"
    done
    python3 - <<'PY'
def sub(f, old, new):
    s = open(f).read()
    assert s.count(old) == 1, (f, old)
    open(f, 'w').write(s.replace(old, new))
f = 'ui/egl-helpers.c'
# 1) o Android nao tem a plataforma "surfaceless" do Mesa: usa eglGetDisplay
sub(f, "    return qemu_egl_init_dpy(EGL_DEFAULT_DISPLAY,\n                             EGL_PLATFORM_SURFACELESS_MESA,\n",
       "    return qemu_egl_init_dpy(EGL_DEFAULT_DISPLAY,\n#ifdef __ANDROID__\n                             0,\n#else\n                             EGL_PLATFORM_SURFACELESS_MESA,\n#endif\n")
# 2) o patch voltava antes de marcar display_opengl, e o QEMU dizia que nao havia OpenGL
sub(f, "            return false;\n        }\n        return true;\n    }\n#endif\n",
       "            return false;\n        }\n    }\n#endif\n")
PY
    sed -i '/^static void virtio_gpu_gl_reset(VirtIODevice \*vdev)$/,/^}$/{/^    VirtIOGPU \*g = VIRTIO_GPU(vdev);$/d}' hw/display/virtio-gpu-gl.c
    touch .fsos-patched
}

# O que falta no ambiente do Termux (nao instala nem troca pacote).
fix_termux() {
    # cabecalhos do EGL que o libepoxy inclui; -idirafter: os do sistema, se existirem, valem antes
    local f sum
    for f in EGL/eglplatform.h:25b5391655effcf363a38fa00c3154f356a3eab3d35dc067847875513cf1e441 \
             KHR/khrplatform.h:7b1e01aaa7ad8f6fc34b5c7bdf79ebf5189bb09e2c4d2e79fc5d350623d11e83; do
        sum=${f#*:}; f=${f%:*}
        mkdir -p "$D/include/${f%/*}"
        [ -f "$D/include/$f" ] || curl -fsSL -o "$D/include/$f" "https://raw.githubusercontent.com/KhronosGroup/EGL-Registry/$KHR_REV/api/$f"
        echo "$sum  $D/include/$f" | sha256sum -c - >/dev/null || fail "cabecalho $f nao confere; apague $D/include"
    done
    # gbm.h: a biblioteca pode estar instalada sem o cabecalho (mesa-zink). Tira so o arquivo do pacote de
    # desenvolvimento, sem instalar: instalar poderia trocar o Mesa do Termux.
    if [ ! -f "$PREFIX/include/gbm.h" ] && [ ! -f "$D/include/gbm.h" ]; then
        local p h
        for p in mesa-zink-dev mesa-dev; do
            rm -rf "$D/deb"; mkdir -p "$D/deb/x" "$D/include"
            (cd "$D/deb" && apt-get download "$p" && dpkg-deb -x ./*.deb x) >/dev/null 2>&1 || continue
            h=$(find "$D/deb/x" -name gbm.h | head -1)
            [ -n "$h" ] && { cp "$h" "$D/include/gbm.h"; say "gbm.h tirado de $p"; break; }
        done
        rm -rf "$D/deb"
        [ -f "$D/include/gbm.h" ] || fail "nao consegui o gbm.h (mesa-zink-dev, mesa-dev)"
    fi
    # existem na libc do celular (o configure linka), mas os cabecalhos so declaram em API mais nova
    python3 - "$SRC" <<'PY'
import sys
def add(f, decl):
    p = sys.argv[1] + '/' + f
    s = open(p).read()
    if decl in s:
        return
    mark = '#include "qemu/osdep.h"\n'
    assert s.count(mark) == 1, f
    open(p, 'w').write(s.replace(mark, mark + '#ifdef __ANDROID__\n' + decl + '\n#endif\n'))
add('crypto/random-platform.c', 'ssize_t getrandom(void *, size_t, unsigned int);')
add('block/file-posix.c', 'ssize_t copy_file_range(int, off_t *, int, off_t *, size_t, unsigned int);')
PY
}

build() {
    say "pacotes"
    pkg install -y x11-repo
    pkg install -y build-essential git curl xz-utils patch python ninja pkg-config glib libpixman libepoxy virglrenderer dtc libandroid-shmem
    say "fontes e patches"
    fetch
    patch_src
    fix_termux
    say "setjmp do Termux (termux-packages#12261)"
    mkdir -p "$D/setjmp/private"; cd "$D/setjmp"
    local s f
    for s in "$TP"/setjmp-aarch64/{setjmp.S,private-*.h}; do f=${s##*/}; cp "$s" "./${f/-//}"; done
    clang -I. -c setjmp.S -o setjmp.o
    ar crs libandroid-setjmp.a setjmp.o
    say "configurando"
    # --cross-prefix= (vazio): compilando "nativo" no Termux o meson ve o sistema como "android" e desliga o
    # codigo de Linux (CONFIG_LINUX); como cruzado, o configure escreve system=linux, igual ao pacote do Termux.
    local args=(--cross-prefix= --host-cc=clang --target-list=aarch64-softmmu --without-default-features
        --disable-werror --disable-stack-protector --cc=clang --cxx=clang++ --enable-opengl --enable-virglrenderer
        --enable-pixman --enable-vnc --enable-fdt=system --enable-coroutine-pool
        "--extra-cflags=-idirafter $D/include"
        "--extra-ldflags=-L$D/setjmp -l:libandroid-setjmp.a -landroid-shmem -llog")
    # so recomeca do zero se a configuracao mudou; senao o ninja continua de onde parou
    if [ "$(cat "$SRC/build/.fsos-args" 2>/dev/null)" != "${args[*]}" ] || [ ! -f "$SRC/build/build.ninja" ]; then
        rm -rf "${SRC:?}/build"; mkdir -p "$SRC/build"
        (cd "$SRC/build" && ../configure "${args[@]}") > "$D/configure.log" 2>&1 \
            || { tail -20 "$D/configure.log"; fail "configure (log em $D/configure.log)"; }
        printf '%s\n' "${args[*]}" > "$SRC/build/.fsos-args"
    fi
    cd "$SRC/build"
    grep -q '#define CONFIG_LINUX' config-host.h || fail "o configure nao reconheceu o sistema como Linux (log em $D/configure.log)"
    grep -q '#define CONFIG_GBM' config-host.h || fail "sem o gbm (arquivos de desenvolvimento do Mesa); mande a saida de: pkg list-all | grep -i -E 'mesa|gbm'"
    say "compilando com $JOBS tarefas"
    ninja -k 0 -j "$JOBS" qemu-system-aarch64 > "$D/build.log" 2>&1 || {
        grep -E '^FAILED|: (fatal )?error:|undefined symbol' "$D/build.log" | cut -c1-200 | head -30
        fail "compilacao (log em $D/build.log)"; }
    say "pronto: $SRC/build/qemu-system-aarch64"
}

run_test() {
    local q=$SRC/build/qemu-system-aarch64 osb=${OSB:-$HOME/foss.osb}
    [ -x "$q" ] || fail "rode primeiro: tools/qemu-gl.sh build"
    [ -f "$osb" ] || fail "nao achei $osb (rode tools/dev.sh build)"
    mkdir -p "$D/gl" "$D/cache"
    ln -sf /system/lib64/libEGL.so "$D/gl/libEGL.so"; ln -sf /system/lib64/libEGL.so "$D/gl/libEGL.so.1"
    ln -sf /system/lib64/libGLESv2.so "$D/gl/libGLESv2.so"; ln -sf /system/lib64/libGLESv2.so "$D/gl/libGLESv2.so.2"
    say "ligando o sistema por 2 min (log em $D/test.log)"
    Q="$q" GLDIR="$D/gl" OSB_FILE="$osb" CACHE="$D/cache" TOOLS="$ROOT/tools" python3 - > "$D/test.log" 2>&1 <<'PY' || true
import os, subprocess, sys
sys.path.insert(0, os.environ["TOOLS"])
import osb
folder, m = osb.unpack(os.environ["OSB_FILE"], os.environ["CACHE"])
_, c = osb.qemu_cmd(m, folder, None, 1, True, None, None)
c = [os.environ["Q"]] + c[1:]
c = [x.replace("virtio-gpu-pci", "virtio-gpu-gl-pci") for x in c]
i = c.index("-append")
c[i + 1] += " ignore_loglevel"
c.remove("-nographic")
c[1:1] = ["-display", "egl-headless,gl=es", "-serial", "stdio", "-monitor", "none"]
env = dict(os.environ, LD_LIBRARY_PATH=os.environ["GLDIR"])
p = subprocess.Popen(c, env=env, stdin=subprocess.PIPE)
try:
    print("rc=%d" % p.wait(timeout=60), flush=True)
except subprocess.TimeoutExpired:
    # o terminal do sistema esta na serial: roda o teste de GL do sistema (ADR-0002, etapa 2), se existir
    p.stdin.write(b"\n/system/gl/run\n")
    p.stdin.flush()
    try:
        print("rc=%d" % p.wait(timeout=60), flush=True)
    except subprocess.TimeoutExpired:
        p.kill()
        print("encerrado pelo limite de 2 min", flush=True)
PY
    grep -a -i -E 'qemu-system|egl|virgl|features:|drm|gltest|system/gl|dds: (saida|tela|quadro|nao)|Traceback|Error|^rc=|encerrado' "$D/test.log" | head -40
}

case "${1:-}" in
    build) build ;;
    test) run_test ;;
    patch) fetch; patch_src ;;  # so baixa e aplica os patches
    *) sed -n 2,9p "${BASH_SOURCE[0]}"; exit 1 ;;
esac
