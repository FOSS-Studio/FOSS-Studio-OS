#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# Compila um "ola" em C com o TCC ARM64 e roda. Precisa de rede, gcc-aarch64-linux-gnu e, em x86, qemu-user-static.
set -e
here=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
S=${SYSROOT:-/usr/aarch64-linux-gnu}
[ -f "$S/lib/crt1.o" ] || { echo "sem libc ARM64 em $S (defina SYSROOT)" >&2; exit 1; }
sh "$here/tcc.sh" "$T" >/dev/null
mkdir "$T/lib"
cp "$S"/lib/crt1.o "$S"/lib/crti.o "$S"/lib/crtn.o "$T/lib/"
ln -s "$S/include" "$T/sysinclude"
RUN=
[ "$(uname -m)" = aarch64 ] || RUN="qemu-aarch64-static -L $S"
cat >"$T/ola.c" <<'FIM'
#include <stdio.h>
int main(void) {
    long long s = 0;
    for (int i = 1; i <= 100; i++) s += i;
    printf("soma=%lld\n", s);
    return 0;
}
FIM
$RUN "$T/tcc" -B"$T" -L"$S/lib" "$T/ola.c" -o "$T/ola"
got=$($RUN "$T/ola")
[ "$got" = "soma=5050" ] && echo "ok tcc compila e roda em ARM64" || { echo "FALHOU: $got"; exit 1; }
