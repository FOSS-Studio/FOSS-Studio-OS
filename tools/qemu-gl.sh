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
# o GL ES nao le nem cria textura em BGRA como o GL de computador: o egl-headless mostrava tela preta
def es(f, old, new):
    p = sys.argv[1] + '/' + f
    s = open(p).read()
    if 'fsos_read_bgra' in new and new in s:
        return
    assert s.count(old) == 1, (f, old)
    open(p, 'w').write(s.replace(old, new))
h = sys.argv[1] + '/ui/egl-helpers.c'
if 'fsos_read_bgra' not in open(h).read():
    es('ui/egl-helpers.c', 'void egl_fb_read(DisplaySurface *dst, egl_fb *src)\n{',
       '''/* glReadPixels em BGRA; no GL ES le RGBA e troca vermelho e azul. stride e linha em pixels. */
static void fsos_read_bgra(int x, int y, int w, int h, int stride, uint8_t *to)
{
    static bool warned;
    GLenum err;
    int i, j;
    bool es = !epoxy_is_desktop_gl();

    while (glGetError() != GL_NO_ERROR) {
    }
    glPixelStorei(GL_PACK_ROW_LENGTH, stride);
    glReadPixels(x, y, w, h, es ? GL_RGBA : GL_BGRA, GL_UNSIGNED_BYTE, to);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);
    err = glGetError();
    if (err != GL_NO_ERROR && !warned) {
        warned = true;
        error_report("egl: glReadPixels falhou (0x%x)", err);
    }
    for (j = 0; es && j < h; j++) {
        uint32_t *px = (uint32_t *)(to + (size_t)j * stride * 4);
        for (i = 0; i < w; i++) {
            uint32_t v = px[i];
            px[i] = (v & 0xff00ff00u) | ((v & 0xffu) << 16) | ((v >> 16) & 0xffu);
        }
    }
}

void egl_fb_read(DisplaySurface *dst, egl_fb *src)
{''')
    es('ui/egl-helpers.c', '''    glReadPixels(0, 0, surface_width(dst), surface_height(dst),
                 GL_BGRA, GL_UNSIGNED_BYTE, surface_data(dst));''',
       '''    fsos_read_bgra(0, 0, surface_width(dst), surface_height(dst), surface_stride(dst) / 4, surface_data(dst));''')
    es('ui/egl-helpers.c', '''    glPixelStorei(GL_PACK_ROW_LENGTH, surface_stride(dst) / 4);
    glReadPixels(x, y, w, h,
                 GL_BGRA, GL_UNSIGNED_BYTE, surface_data(dst) + x * 4);
    glPixelStorei(GL_PACK_ROW_LENGTH, 0);''',
       '''    fsos_read_bgra(x, y, w, h, surface_stride(dst) / 4, surface_data(dst) + x * 4);''')
    s = open(h).read()
    i = s.index('void egl_fb_setup_new_tex(')
    j = s.index('egl_fb_setup_for_tex(fb, width, height, texture, true);', i)
    body = s[i:j]
    k = body.index('    glTexImage2D(')
    e = body.index(';\n', k) + 2
    old = body[k:e]
    body = body[:k] + '''    if (!epoxy_is_desktop_gl()) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    } else {
    ''' + old + '    }\n' + body[e:]
    open(h, 'w').write(s[:i] + body + s[j:])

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
import os, socket, struct, subprocess, sys, time, zlib
sys.path.insert(0, os.environ["TOOLS"])
import osb
folder, m = osb.unpack(os.environ["OSB_FILE"], os.environ["CACHE"])
_, c = osb.qemu_cmd(m, folder, None, 1, True, None, None)
c = [os.environ["Q"]] + c[1:]
c = [x.replace("virtio-gpu-pci", "virtio-gpu-gl-pci") for x in c]
i = c.index("-append")
c[i + 1] += " ignore_loglevel"
if os.environ.get("GL", "1") == "1":
    c[i + 1] += " fsos.gl=1"  # dds compondo na GPU; GL=0 compara com a CPU
c.remove("-nographic")
# a imagem e lida por VNC, como o app faz (com GL ligado o "screendump" do QEMU responde "no surface")
vnc = os.path.join(os.environ["CACHE"], "vnc")
if os.path.exists(vnc):
    os.remove(vnc)
c[1:1] = ["-display", "egl-headless,gl=es", "-serial", "stdio", "-monitor", "none", "-vnc", "unix:" + vnc]

def screen():
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(15)
    s.connect(vnc)
    def rd(n):
        b = bytearray()
        while len(b) < n:
            d = s.recv(n - len(b))
            if not d:
                raise IOError("o VNC fechou")
            b += d
        return bytes(b)
    rd(12)
    s.sendall(b"RFB 003.008\n")
    rd(rd(1)[0])
    s.sendall(b"\x01")
    rd(4)
    s.sendall(b"\x01")
    w, h = struct.unpack(">HH", rd(4))
    rd(16)
    rd(struct.unpack(">I", rd(4))[0])
    s.sendall(struct.pack(">BBBBBBBBHHHBBB3x", 0, 0, 0, 0, 32, 24, 0, 1, 255, 255, 255, 16, 8, 0))
    s.sendall(struct.pack(">BBHi", 2, 0, 1, 0))
    s.sendall(struct.pack(">BBHHHH", 3, 0, 0, 0, w, h))
    fb = bytearray(w * h * 4)
    got = 0
    while got < w * h:
        if rd(1)[0] != 0:
            continue
        rd(1)
        for _ in range(struct.unpack(">H", rd(2))[0]):
            x, y, rw, rh, _enc = struct.unpack(">HHHHi", rd(12))
            d = rd(rw * rh * 4)
            got += rw * rh
            for j in range(rh):
                o = ((y + j) * w + x) * 4
                fb[o:o + rw * 4] = d[j * rw * 4:(j + 1) * rw * 4]
    colors = len({bytes(fb[i:i + 3]) for i in range(0, len(fb), 4 * 97)})
    print("tela: %dx%d, %d cores diferentes (%s)" % (w, h, colors, "PRETA ou lisa" if colors < 3 else "tem imagem"), flush=True)
    rows = bytearray()
    for y in range(h):
        line = fb[y * w * 4:(y + 1) * w * 4]
        rgb = bytearray(w * 3)
        rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
        rows += b"\0" + rgb
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b"")
    for out in (os.path.expanduser("~/storage/downloads"), os.environ["CACHE"]):
        if os.path.isdir(out):
            with open(os.path.join(out, "tela-gl.png"), "wb") as f:
                f.write(png)
            print("tela: imagem salva em %s/tela-gl.png" % out, flush=True)
            break

env = dict(os.environ, LD_LIBRARY_PATH=os.environ["GLDIR"])
p = subprocess.Popen(c, env=env, stdin=subprocess.PIPE)
try:
    print("rc=%d" % p.wait(timeout=45), flush=True)
except subprocess.TimeoutExpired:
    try:
        screen()
    except Exception as e:
        print("tela: Error %s" % e, flush=True)
    # o terminal do sistema esta na serial: roda o teste de GL do sistema (ADR-0002, etapa 2), se existir
    p.stdin.write(b"\n/system/gl/run\n")
    p.stdin.flush()
    time.sleep(12)
    p.stdin.write(b"dmesg -n 7; appctl open 10010\n")  # abre um app: quadros para comparar GPU e CPU
    p.stdin.flush()
    try:
        print("rc=%d" % p.wait(timeout=60), flush=True)
    except subprocess.TimeoutExpired:
        p.kill()
        print("encerrado pelo limite de 2 min", flush=True)
PY
    grep -a -i -E 'qemu-system|egl|virgl|features:|drm|gltest|system/gl|dds: (saida|tela|quadro|nao|compondo|sem GL|o GL)|Traceback|Error|^rc=|^tela: |encerrado' "$D/test.log" | head -40
}

case "${1:-}" in
    build) build ;;
    test) run_test ;;
    patch) fetch; patch_src ;;  # so baixa e aplica os patches
    *) sed -n 2,9p "${BASH_SOURCE[0]}"; exit 1 ;;
esac
