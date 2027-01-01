#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# Compila o TCC para aarch64 (prova da IDE, docs/tcc.md). uso: tools/tcc.sh PASTA
# A fonte vem do repositorio oficial, num commit fixo. Nada do TCC entra no nosso repositorio.
# Deixa em PASTA: tcc, libtcc1.a, include/ e licencas/ (textos, avisos e o codigo-fonte usado).
set -e
COMMIT=6b8bc7fc03fc49d4bbf85bf675b17a3eba4ff634
URL=https://github.com/TinyCC/tinycc
OUT=${1:?uso: tools/tcc.sh PASTA}
CROSS=${CROSS:-aarch64-linux-gnu-}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
rm -rf "$OUT/src" "$OUT/include" "$OUT/licencas" "$OUT/tcc" "$OUT/libtcc1.a"
git init -q "$OUT/src"
cd "$OUT/src"
git fetch -q --depth 1 "$URL" "$COMMIT"
git -c advice.detachedHead=false checkout -q FETCH_HEAD
[ "$(git rev-parse HEAD)" = "$COMMIT" ] || { echo "tcc: commit inesperado" >&2; exit 1; }
mkdir -p "$OUT/licencas"
git archive --prefix=tinycc/ -o "$OUT/licencas/tinycc-$COMMIT.tar.gz" HEAD  # fonte correspondente (LGPL)
cp COPYING RELICENSING "$OUT/licencas/"
# {B} = pasta do tcc no aparelho (-B ou o caminho instalado)
./configure --cpu=aarch64 --cross-prefix="$CROSS" --config-bcheck=no --config-backtrace=no \
    --prefix=/system/tcc --crtprefix='{B}/lib' --libpaths='{B}:{B}/lib' \
    --sysincludepaths='{B}/include:{B}/sysinclude' --elfinterp=/lib/ld-linux-aarch64.so.1 >configure.log
gcc -DC2STR conftest.c -o c2str.exe  # roda na maquina que compila, nao no aparelho
./c2str.exe include/tccdefs.h tccdefs_.h
make -s tcc >make.log 2>&1 || { tail -n 20 make.log >&2; exit 1; }
"${CROSS}strip" -o "$OUT/tcc" tcc
# O libtcc1.a entra nos apps das pessoas: so o lib-arm64.c, de licenca permissiva (docs/tcc.md).
"${CROSS}gcc" -O2 -c lib/lib-arm64.c -o lib-arm64.o
"${CROSS}ar" rcs "$OUT/libtcc1.a" lib-arm64.o
cp -r include "$OUT/include"
sed -n '1,12p' lib/lib-arm64.c >"$OUT/licencas/AVISO-libtcc1.txt"
cat >"$OUT/licencas/LEIA.txt" <<FIM
tcc: Tiny C Compiler, de Fabrice Bellard e outros. LGPL 2.1 ou posterior (COPYING). Sem mudancas nossas.
Fonte usada: tinycc-$COMMIT.tar.gz, de $URL
libtcc1.a: so lib-arm64.c (AVISO-libtcc1.txt).
FIM
echo "tcc $COMMIT: compilado em $OUT"
