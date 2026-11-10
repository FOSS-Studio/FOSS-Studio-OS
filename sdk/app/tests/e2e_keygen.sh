#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# uso: sh tests/e2e_keygen.sh <caminho-do-app>
APP=$1
d=$(mktemp -d) || exit 1
trap 'rm -rf "$d"' EXIT
fails=0
ok() { echo "ok $1"; }
bad() { echo "FALHOU $1"; fails=$((fails + 1)); }

start=$(date +%s)
printf 'senha-de-teste\n' | "$APP" keygen "$d/k" --senha-fd 0 >"$d/out" 2>"$d/err"
rc=$?
end=$(date +%s)
echo "keygen (64 MiB, 3 passadas) levou $((end - start)) s"
[ $rc -eq 0 ] && ok sai-0 || bad sai-0
[ "$(wc -c <"$d/k")" -eq 140 ] && ok chave-140-bytes || bad chave-140-bytes
[ "$(stat -c %a "$d/k")" = 600 ] && ok chave-modo-600 || bad chave-modo-600
[ "$(head -c 7 "$d/k")" = FSOAKEY ] && ok magia || bad magia
[ "$(wc -c <"$d/k.pub")" -eq 65 ] && ok pub-65-bytes || bad pub-65-bytes
grep -Eq '^[0-9a-f]{64}$' "$d/k.pub" && ok pub-hex || bad pub-hex
cmp -s "$d/out" "$d/k.pub" && ok stdout-igual-ao-pub || bad stdout-igual-ao-pub

# nao sobrescreve
cp "$d/k" "$d/k.bak"
printf 'senha-de-teste\n' | "$APP" keygen "$d/k" --senha-fd 0 >/dev/null 2>&1
[ $? -ne 0 ] && cmp -s "$d/k" "$d/k.bak" && ok nao-sobrescreve || bad nao-sobrescreve

# senha curta e vazia: nada criado
printf 'abc\n' | "$APP" keygen "$d/k2" --senha-fd 0 >/dev/null 2>&1
[ $? -ne 0 ] && [ ! -e "$d/k2" ] && [ ! -e "$d/k2.pub" ] && ok senha-curta || bad senha-curta
printf '\n' | "$APP" keygen "$d/k2" --senha-fd 0 >/dev/null 2>&1
[ $? -ne 0 ] && [ ! -e "$d/k2" ] && [ ! -e "$d/k2.pub" ] && ok senha-vazia || bad senha-vazia

# .pub ja existe: recusa antes de criar a chave
echo x >"$d/k3.pub"
printf 'senha-de-teste\n' | "$APP" keygen "$d/k3" --senha-fd 0 >/dev/null 2>&1
[ $? -ne 0 ] && [ ! -e "$d/k3" ] && [ "$(cat "$d/k3.pub")" = x ] && ok pub-existente || bad pub-existente

# uso errado: sai com 2
"$APP" >/dev/null 2>&1; [ $? -eq 2 ] && ok sem-argumentos || bad sem-argumentos
"$APP" keygen >/dev/null 2>&1; [ $? -eq 2 ] && ok sem-arquivo || bad sem-arquivo
"$APP" keygen "$d/k5" --senha-fd abc >/dev/null 2>&1; [ $? -eq 2 ] && ok fd-invalido || bad fd-invalido
[ ! -e "$d/k5" ] && ok uso-errado-nao-cria || bad uso-errado-nao-cria

# duas chaves, duas publicas diferentes (aleatoriedade)
printf 'senha-de-teste\n' | "$APP" keygen "$d/k4" --senha-fd 0 >/dev/null 2>&1
[ $? -eq 0 ] && ! cmp -s "$d/k.pub" "$d/k4.pub" && ok chaves-diferentes || bad chaves-diferentes

if [ $fails -ne 0 ]; then
    echo "$fails teste(s) falharam"
    exit 1
fi
echo "todos os testes passaram"
