#!/usr/bin/env bash
# Monta a pasta do QEMU para o APK a partir dos pacotes ja instalados no Termux (FSOS-003).
#
# Termux:  pkg install qemu-system-aarch64-headless qemu-utils patchelf
#          bash tools/qemu-libs.sh            # gera android/build/qemu
#          QEMU_DIR=android/build/qemu bash tools/apk.sh
#
# O Android so instala do APK arquivos chamados lib*.so, entao os programas e as bibliotecas com versao no
# nome (libz.so.1) sao renomeados e as referencias entre eles corrigidas com o patchelf.
# QEMU com GL (ADR-0002): depois do tools/qemu-gl.sh build, rode com QEMU_GL=1.
# Variaveis: QEMU_BIN (o emulador a empacotar), PREFIX (padrao o do Termux), LIBDIR (padrao $PREFIX/lib), OUT (apagada e refeita).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${PREFIX:-/data/data/com.termux/files/usr}"
LIBDIR="${LIBDIR:-$PREFIX/lib}"
OUT="${OUT:-$ROOT/android/build/qemu}"
QEMU_BIN="${QEMU_BIN:-$PREFIX/bin/qemu-system-aarch64}"
[ "${QEMU_GL:-0}" != 1 ] || QEMU_BIN="${QEMU_GL_DIR:-$HOME/qemu-gl}/qemu-11.1.4/build/qemu-system-aarch64"

die() { echo "qemu-libs: $*" >&2; exit 1; }
command -v patchelf >/dev/null || die "falta o patchelf (pkg install patchelf)"
KEYMAP="$PREFIX/share/qemu/keymaps/en-us"
[ -f "$KEYMAP" ] || die "falta $KEYMAP"
for p in "$QEMU_BIN" "$PREFIX/bin/qemu-img"; do
    [ -f "$p" ] || die "falta $p"
done

# bibliotecas que o proprio sistema fornece (Android; as da glibc servem ao teste no computador)
is_system() {
    case "$1" in
        libc.so|libm.so|libdl.so|liblog.so|libandroid.so) return 0 ;;
        libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|libresolv.so.2|ld-linux*) return 0 ;;
    esac
    return 1
}

# libz.so.1 -> libz_1.so; quem ja termina em .so fica igual
apk_name() {
    local n="$1" base ver
    case "$n" in
        lib*.so) echo "$n" ;;
        lib*.so.*) base="${n%%.so.*}"; ver="${n#*.so.}"; echo "${base}_${ver//./_}.so" ;;
        *) die "nome de biblioteca inesperado: $n" ;;
    esac
}

rm -rf "${OUT:?}"
mkdir -p "$OUT/lib" "$OUT/assets/qemu/keymaps"
cp "$KEYMAP" "$OUT/assets/qemu/keymaps/en-us"

declare -A from   # nome no APK -> arquivo de origem
queue=()
add() {           # add arquivo_de_origem nome_no_apk
    local src="$1" name="$2"
    if [ -n "${from[$name]:-}" ]; then
        [ "$(readlink -f "${from[$name]}")" = "$(readlink -f "$src")" ] || die "dois arquivos viram $name"
        return 0
    fi
    from[$name]="$src"
    cp -L "$src" "$OUT/lib/$name"
    chmod u+w "$OUT/lib/$name"
    queue+=("$name")
}
add "$QEMU_BIN" libqemu_system_aarch64.so
add "$PREFIX/bin/qemu-img" libqemu_img.so

i=0
while [ "$i" -lt "${#queue[@]}" ]; do
    name="${queue[$i]}"; i=$((i + 1))
    file="$OUT/lib/$name"
    needed="$(patchelf --print-needed "$file")" || die "patchelf nao leu $name"
    for dep in $needed; do
        if is_system "$dep"; then continue; fi
        src="$LIBDIR/$dep"
        [ -f "$src" ] || src="$PREFIX/libexec/virglrenderer/$dep"
        [ -f "$src" ] || die "$name precisa de $dep, que nao esta em $LIBDIR"
        new="$(apk_name "$dep")"
        add "$src" "$new"
        if [ "$new" != "$dep" ]; then patchelf --replace-needed "$dep" "$new" "$file"; fi
    done
    patchelf --remove-rpath "$file"
    case "$name" in libqemu_system_aarch64.so|libqemu_img.so) ;; *) patchelf --set-soname "$name" "$file" ;; esac
done

# de onde veio cada arquivo: preciso para oferecer o codigo-fonte (GPL) se o APK for distribuido
for name in $(printf '%s\n' "${!from[@]}" | sort); do
    src="${from[$name]}"
    pkg=""
    if command -v dpkg >/dev/null; then pkg="$(dpkg -S "$(readlink -f "$src")" 2>/dev/null | cut -d: -f1 | head -1 || true)"; fi
    ver=""
    if [ -n "$pkg" ]; then ver="$(dpkg-query -W -f='${Version}' "$pkg" 2>/dev/null || true)"; fi
    echo "$name ${src##*/} ${pkg:-?} ${ver:-?} $(sha256sum "$src" | cut -d' ' -f1)"
done > "$OUT/ORIGEM.txt"

echo "qemu-libs: ${#from[@]} arquivos em $OUT ($(du -sh "$OUT" | cut -f1))"
