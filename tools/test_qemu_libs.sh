#!/usr/bin/env bash
# Testa o qemu-libs.sh com programas e bibliotecas de mentira (precisa de gcc e patchelf).
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
for t in gcc patchelf; do command -v $t >/dev/null || { echo "PULADO: falta $t"; exit 0; }; done
T="$(mktemp -d "${TMPDIR:-/tmp}/qlibs.XXXXXX")"
trap 'rm -rf "$T"' EXIT
FAIL=0
check() { if eval "$2"; then echo "ok $1"; else echo "FALHOU $1"; FAIL=1; fi; }

P="$T/usr"
mkdir -p "$P/bin" "$P/lib" "$P/share/qemu/keymaps"
echo teclado > "$P/share/qemu/keymaps/en-us"
echo 'int bar(void){return 7;}' | gcc -shared -fPIC -x c - -o "$P/lib/libbar.so.2.3" -Wl,-soname,libbar.so.2.3
echo 'int bar(void); int foo(void){return bar();}' | gcc -shared -fPIC -x c - -x none -o "$P/lib/libfoo.so.1" -Wl,-soname,libfoo.so.1 "$P/lib/libbar.so.2.3"
for b in qemu-system-aarch64 qemu-img; do
    echo 'int foo(void); int main(void){return foo()==7?0:1;}' |
        gcc -x c - -x none -o "$P/bin/$b" "$P/lib/libfoo.so.1" -Wl,-rpath-link,"$P/lib" -Wl,-rpath,"$P/lib"
done

O="$T/out"
run() { PREFIX="$P" OUT="$O" bash "$ROOT/tools/qemu-libs.sh" >"$T/log" 2>&1; }
check "gera a pasta" run
for f in libqemu_system_aarch64.so libqemu_img.so libfoo_1.so libbar_2_3.so; do check "tem $f" "[ -f '$O/lib/$f' ]"; done
check "leva o teclado" "cmp -s '$O/assets/qemu/keymaps/en-us' '$P/share/qemu/keymaps/en-us'"
check "anota a origem" "[ \$(wc -l < '$O/ORIGEM.txt') -eq 4 ]"
mv "$P/lib" "$P/lib.fora"
check "roda so com a pasta gerada" "LD_LIBRARY_PATH='$O/lib' '$O/lib/libqemu_system_aarch64.so'"
mv "$P/lib.fora" "$P/lib"
rm "$P/lib/libbar.so.2.3"
check "falta de biblioteca e erro" "! run"
[ $FAIL -eq 0 ] && echo "todos passaram" || cat "$T/log"
exit $FAIL
