#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# uso: sh tests/e2e_verify.sh <caminho-do-app>
APP=$1
d=$(mktemp -d) || exit 1
trap 'rm -rf "$d"' EXIT
fails=0
ok() { echo "ok $1"; }
bad() { echo "FALHOU $1"; fails=$((fails + 1)); }
PW='senha-de-teste'

mkdir -p "$d/app/bin"
printf 'format = 1\nid = "br.exemplo.app"\nname = "Calculator"\nversion = "1.2.3"\narchitecture = "aarch64"\ntype = "app"\napi_min = 1\napi_target = 1\ncategory = "tools"\nexecutable = "bin/calc"\nlicense = "MIT"\n' >"$d/app/manifest"
printf 'ELF-falso' >"$d/app/bin/calc"
head -c 150000 /dev/urandom >"$d/app/data.bin"
chmod 755 "$d/app/bin/calc"; chmod 644 "$d/app/manifest" "$d/app/data.bin"
printf '%s\n' "$PW" | "$APP" keygen "$d/k" --senha-fd 0 >"$d/pub" 2>/dev/null
printf '%s\n' "$PW" | "$APP" pack "$d/app" "$d/k" "$d/a.app" --senha-fd 0 >/dev/null 2>&1
PUB=$(cat "$d/pub")

"$APP" verify "$d/a.app" >"$d/o" 2>"$d/e"; rc=$?
[ $rc -eq 0 ] && ok valido || bad valido
grep -q 'Pacote válido' "$d/e" && grep -q 'br.exemplo.app' "$d/e" && grep -q '1.2.3' "$d/e" && grep -q "$PUB" "$d/e" && ok resumo || bad resumo
grep -q 'chunks não lidos' "$d/e" && ok avisa-sem-full || bad avisa-sem-full

"$APP" verify "$d/a.app" --full >/dev/null 2>"$d/e"
[ $? -eq 0 ] && grep -q 'todos os chunks' "$d/e" && ok full || bad full

"$APP" verify "$d/a.app" --chave-publica "$PUB" >/dev/null 2>&1
[ $? -eq 0 ] && ok chave-certa || bad chave-certa
OUTRA=$(printf '%064d' 0)
"$APP" verify "$d/a.app" --chave-publica "$OUTRA" >/dev/null 2>"$d/e"
[ $? -eq 1 ] && grep -q 'outra chave' "$d/e" && ok chave-errada || bad chave-errada
"$APP" verify "$d/a.app" --chave-publica ABC >/dev/null 2>&1
[ $? -eq 2 ] && ok hex-invalido || bad hex-invalido
"$APP" verify "$d/a.app" --chave-publica "$(echo "$PUB" | tr a-f A-F)" >/dev/null 2>&1
[ $? -eq 2 ] && ok hex-maiusculo-recusado || bad hex-maiusculo-recusado

# adulteracao dos dados (so --full pega)
cp "$d/a.app" "$d/dados.app"
sz=$(wc -c <"$d/dados.app")
printf '\377' | dd of="$d/dados.app" bs=1 seek=$((sz - 300)) conv=notrunc 2>/dev/null
"$APP" verify "$d/dados.app" --full >/dev/null 2>"$d/e"
[ $? -eq 1 ] && grep -q 'Pacote inválido' "$d/e" && ok dados-adulterados-full || bad dados-adulterados-full

# adulteracao do cabecalho/manifesto: a assinatura pega
cp "$d/a.app" "$d/cab.app"
printf '\377' | dd of="$d/cab.app" bs=1 seek=70 conv=notrunc 2>/dev/null
"$APP" verify "$d/cab.app" >/dev/null 2>"$d/e"
[ $? -eq 1 ] && grep -q 'Pacote inválido' "$d/e" && ok manifesto-adulterado || bad manifesto-adulterado

head -c 100 "$d/a.app" >"$d/curto.app"
"$APP" verify "$d/curto.app" >/dev/null 2>&1
[ $? -eq 1 ] && ok truncado || bad truncado
head -c $(( $(wc -c <"$d/a.app") - 10 )) "$d/a.app" >"$d/corte.app"
"$APP" verify "$d/corte.app" >/dev/null 2>&1
[ $? -eq 1 ] && ok sem-rodape || bad sem-rodape

"$APP" verify "$d/nao-existe.app" >/dev/null 2>&1
[ $? -eq 1 ] && ok inexistente || bad inexistente
"$APP" verify "$d" >/dev/null 2>&1
[ $? -eq 1 ] && ok diretorio || bad diretorio
"$APP" verify "$d/k" >/dev/null 2>&1
[ $? -eq 1 ] && ok chave-nao-e-pacote || bad chave-nao-e-pacote

"$APP" verify >/dev/null 2>&1; [ $? -eq 2 ] && ok sem-argumentos || bad sem-argumentos
"$APP" verify "$d/a.app" --foo >/dev/null 2>&1; [ $? -eq 2 ] && ok opcao-desconhecida || bad opcao-desconhecida
"$APP" verify "$d/a.app" --full --full >/dev/null 2>&1; [ $? -eq 2 ] && ok full-repetido || bad full-repetido

if [ $fails -ne 0 ]; then
    echo "$fails teste(s) falharam"
    exit 1
fi
echo "todos os testes passaram"
