#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# Compila o mke2fs do e2fsprogs (ADR-0007), estatico para aarch64. uso: tools/e2fsprogs.sh PASTA
# Deixa PASTA/mke2fs; se ele ja e desta versao, nao faz nada. A fonte vem do repositorio oficial, num commit
# fixo. Licenca: GPLv2 (NOTICE na fonte). Nada daqui entra no nosso repositorio.
set -e
TAG=v1.47.4
COMMIT=7ee1d505ef3b37831215f490411f346fe57e9053
URL=https://github.com/tytso/e2fsprogs
OUT=${1:?uso: tools/e2fsprogs.sh PASTA}
CROSS=${CROSS:-aarch64-linux-gnu-}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
if [ -x "$OUT/mke2fs" ] && [ "$(cat "$OUT/version" 2>/dev/null)" = "$COMMIT" ]; then
    echo "mke2fs $TAG: ja compilado"
    exit 0
fi
rm -rf "$OUT/src" "$OUT/build" "$OUT/mke2fs" "$OUT/version"
git -c advice.detachedHead=false clone -q --depth 1 --branch "$TAG" "$URL" "$OUT/src"
got=$(git -C "$OUT/src" rev-parse HEAD)
[ "$got" = "$COMMIT" ] || { echo "e2fsprogs: $TAG aponta para $got, esperado $COMMIT" >&2; exit 1; }
mkdir "$OUT/build"
cd "$OUT/build"
# Ambiente limpo: no proot do celular o PATH e as variaveis do Termux chegam ate aqui, e o configure acaba
# lendo os cabecalhos do Termux (/data/data/com.termux/files/usr/include).
clean() { env -i PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin HOME="${HOME:-/root}" LANG=C PKG_CONFIG=false "$@"; }
# O dev.sh so mostra o fim do log do build: o erro tem de sair na tela, nao so no arquivo.
failed() {
    echo "e2fsprogs: $1 falhou; fim de $OUT/build/$2:" >&2
    tail -n 20 "$2" >&2
    exit 1
}
clean ../src/configure --host=aarch64-linux-gnu CC="${CROSS}gcc" LDFLAGS=-static \
    --disable-nls --disable-fuse2fs --disable-uuidd >configure.log 2>&1 || failed configure configure.log
clean make -j"$(nproc)" libs >make.log 2>&1 || failed "make libs" make.log
clean make -C misc mke2fs >>make.log 2>&1 || failed "make mke2fs" make.log
"${CROSS}strip" -o "$OUT/mke2fs" misc/mke2fs
echo "$COMMIT" >"$OUT/version"
echo "mke2fs $TAG: compilado"
