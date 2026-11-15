#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# uso: sh tests/e2e_pack.sh <caminho-do-app>
APP=$1
d=$(mktemp -d) || exit 1
trap 'rm -rf "$d"' EXIT
fails=0
ok() { echo "ok $1"; }
bad() { echo "FALHOU $1"; fails=$((fails + 1)); }
PW='senha-de-teste'

mkapp() {
    mkdir -p "$1/bin"
    printf 'format = 1\nid = "br.exemplo.app"\nname = "Calculator"\nversion = "1.0.0"\narchitecture = "aarch64"\ntype = "app"\napi_min = 1\napi_target = 1\ncategory = "tools"\nexecutable = "bin/calc"\nicon = "icon.png"\nlicense = "MIT"\n' >"$1/manifest"
    printf 'ELF-falso' >"$1/bin/calc"
    printf 'PNG-falso' >"$1/icon.png"
    head -c 150000 /dev/urandom >"$1/data.bin"
    chmod 755 "$1/bin/calc"
    chmod 644 "$1/icon.png" "$1/data.bin" "$1/manifest"
}
packfd() { printf '%s\n' "$PW" | "$APP" pack "$@" --senha-fd 0 >"$d/o" 2>"$d/e"; }
notmp() { [ "$(ls -A "$d" | grep -c 'tmp-')" -eq 0 ]; }

mkapp "$d/app"
printf '%s\n' "$PW" | "$APP" keygen "$d/k" --senha-fd 0 >/dev/null 2>&1

start=$(date +%s)
packfd "$d/app" "$d/k" "$d/a.app"; rc=$?
end=$(date +%s)
echo "pack (nivel 9) levou $((end - start)) s"
[ $rc -eq 0 ] && ok sai-0 || { bad sai-0; cat "$d/e"; }
[ -s "$d/a.app" ] && ok saida-existe || bad saida-existe
[ "$(head -c 8 "$d/a.app")" = FSOAPPKG ] && ok magia || bad magia
notmp && ok sem-temporario || bad sem-temporario
grep -q 'Pacote criado' "$d/e" && ok mensagem || bad mensagem

packfd "$d/app" "$d/k" "$d/b.app"
cmp -s "$d/a.app" "$d/b.app" && ok reprodutivel || bad reprodutivel

packfd "$d/app" "$d/k" "$d/a.app"; rc=$?
[ $rc -ne 0 ] && cmp -s "$d/a.app" "$d/b.app" && [ ! -e "$d/a2.app" ] && ok nao-sobrescreve || bad nao-sobrescreve
grep -q 'a2.app' "$d/e" && ok informa-nome-livre || bad informa-nome-livre
notmp && ok sem-temporario-apos-recusa || bad sem-temporario-apos-recusa

printf 'senha-errada1\n' | "$APP" pack "$d/app" "$d/k" "$d/c.app" --senha-fd 0 >/dev/null 2>&1
[ $? -ne 0 ] && [ ! -e "$d/c.app" ] && notmp && ok senha-errada || bad senha-errada

chmod 600 "$d/app/data.bin"
packfd "$d/app" "$d/k" "$d/c.app"; rc=$?
[ $rc -ne 0 ] && [ ! -e "$d/c.app" ] && grep -q 'data.bin' "$d/e" && notmp && ok pasta-com-problema || bad pasta-com-problema
chmod 644 "$d/app/data.bin"

mkapp "$d/app2"; rm "$d/app2/manifest"
packfd "$d/app2" "$d/k" "$d/c.app"
[ $? -ne 0 ] && [ ! -e "$d/c.app" ] && ok sem-manifest || bad sem-manifest

packfd "$d/app" "$d/nao-existe" "$d/c.app"
[ $? -ne 0 ] && [ ! -e "$d/c.app" ] && ok chave-ausente || bad chave-ausente

head -c 140 /dev/zero >"$d/fake"
packfd "$d/app" "$d/fake" "$d/c.app"
[ $? -ne 0 ] && [ ! -e "$d/c.app" ] && grep -q 'chave' "$d/e" && ok chave-falsa || bad chave-falsa

packfd "$d/app" "$d/k" "$d/l1.app" --nivel 1
[ $? -eq 0 ] && [ "$(head -c 8 "$d/l1.app")" = FSOAPPKG ] && ok nivel-1 || bad nivel-1

"$APP" pack "$d/app" "$d/k" "$d/c.app" --nivel 20 </dev/null >/dev/null 2>&1
[ $? -eq 2 ] && [ ! -e "$d/c.app" ] && ok nivel-20-e-uso-errado || bad nivel-20-e-uso-errado
"$APP" pack >/dev/null 2>&1
[ $? -eq 2 ] && ok pack-sem-argumentos || bad pack-sem-argumentos

if [ $fails -ne 0 ]; then
    echo "$fails teste(s) falharam"
    exit 1
fi
echo "todos os testes passaram"
