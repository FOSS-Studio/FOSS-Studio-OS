#!/bin/sh
# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# uso: sh tests/e2e_manage.sh <caminho-do-app>
APP=$1
d=$(mktemp -d) || exit 1
trap 'rm -rf "$d"' EXIT
fails=0
ok() { echo "ok $1"; }
bad() { echo "FALHOU $1"; fails=$((fails + 1)); }
PW='senha-de-teste'
R="$d/root"
ID=br.exemplo.app

mkapp() {
    mkdir -p "$d/src$1/bin"
    printf 'format = 1\nid = "br.exemplo.app"\nname = "Calculator"\nversion = "%s"\narchitecture = "aarch64"\ntype = "app"\napi_min = 1\napi_target = 1\ncategory = "tools"\nexecutable = "bin/calc"\nlicense = "MIT"\n' "$1" >"$d/src$1/manifest"
    printf 'ELF-%s' "$1" >"$d/src$1/bin/calc"
    chmod 755 "$d/src$1/bin/calc"; chmod 644 "$d/src$1/manifest"
    printf '%s\n' "$PW" | "$APP" pack "$d/src$1" "$d/k" "$d/p$1.app" --senha-fd 0 >/dev/null 2>&1
}

printf '%s\n' "$PW" | "$APP" keygen "$d/k" --senha-fd 0 >/dev/null 2>&1
mkapp 1.0.0; mkapp 1.1.0

"$APP" install "$d/p1.0.0.app" --root "$R" >/dev/null 2>"$d/e"
[ $? -eq 0 ] && [ -x "$R/apps/$ID/1.0.0/bin/calc" ] && [ "$(readlink "$R/apps/$ID/current")" = 1.0.0 ] && ok instala || { bad instala; cat "$d/e"; }
[ -f "$R/data/system/manifests/$ID" ] && grep -q 'executable = "bin/calc"' "$R/data/system/manifests/$ID" && grep -q 'version = "1.0.0"' "$R/data/system/manifests/$ID" && ok instala-guarda-manifesto || bad instala-guarda-manifesto
"$APP" list --root "$R" >"$d/o" 2>/dev/null
grep -q "^$ID 1.0.0 uid=10000 installed " "$d/o" && ok lista || { bad lista; cat "$d/o"; }
PUB=$(cat "$d/k.pub")
"$APP" list --root "$R" --full 2>/dev/null | grep -q "$PUB" && ok lista-chave-inteira || bad lista-chave-inteira

"$APP" install "$d/p1.0.0.app" --root "$R" >/dev/null 2>&1
[ $? -eq 1 ] && ok mesma-versao || bad mesma-versao
"$APP" install "$d/p1.1.0.app" --root "$R" >/dev/null 2>&1
[ $? -eq 0 ] && [ "$(readlink "$R/apps/$ID/current")" = 1.1.0 ] && [ ! -e "$R/apps/$ID/1.0.0" ] && ok atualiza || bad atualiza
grep -q 'version = "1.1.0"' "$R/data/system/manifests/$ID" && ok atualiza-troca-manifesto || bad atualiza-troca-manifesto
"$APP" install "$d/p1.0.0.app" --root "$R" >/dev/null 2>&1
[ $? -eq 1 ] && ok downgrade-recusado || bad downgrade-recusado
"$APP" install "$d/p1.0.0.app" --root "$R" --downgrade >/dev/null 2>&1
[ $? -eq 0 ] && [ "$(readlink "$R/apps/$ID/current")" = 1.0.0 ] && ok downgrade || bad downgrade
"$APP" install "$d/k" --root "$R" >/dev/null 2>"$d/e"
[ $? -eq 1 ] && grep -q 'inválido' "$d/e" && ok nao-e-pacote || bad nao-e-pacote

# remove: sem terminal e sem --sim, recusa e nao apaga
mkdir -p "$R/data/$ID"; echo dado >"$R/data/$ID/arq"
"$APP" remove $ID --root "$R" </dev/null >/dev/null 2>"$d/e"
[ $? -eq 1 ] && grep -q -e '--sim' "$d/e" && [ -e "$R/apps/$ID" ] && [ -e "$R/data/$ID/arq" ] && ok remove-sem-terminal || bad remove-sem-terminal

# remove mantendo dados
"$APP" remove $ID --manter-dados --root "$R" </dev/null >/dev/null 2>&1
[ $? -eq 0 ] && [ ! -e "$R/apps/$ID" ] && [ -e "$R/data/$ID/arq" ] && [ ! -e "$R/data/system/manifests/$ID" ] && ok remove-mantem-dados || bad remove-mantem-dados
"$APP" list --root "$R" 2>/dev/null | grep -q "uid=10000 removed" && ok lista-removido || bad lista-removido
"$APP" remove $ID --manter-dados --root "$R" </dev/null >/dev/null 2>&1
[ $? -eq 1 ] && ok ja-removido || bad ja-removido
"$APP" install "$d/p1.1.0.app" --root "$R" >/dev/null 2>&1
[ $? -eq 0 ] && "$APP" list --root "$R" 2>/dev/null | grep -q "1.1.0 uid=10000 installed" && ok reinstala-mesmo-uid || bad reinstala-mesmo-uid

# remove tudo, uid nunca reutilizado
"$APP" remove $ID --sim --root "$R" </dev/null >/dev/null 2>&1
[ $? -eq 0 ] && [ ! -e "$R/apps/$ID" ] && [ ! -e "$R/data/$ID" ] && [ ! -e "$R/data/system/packages/$ID" ] && [ ! -e "$R/data/system/manifests/$ID" ] && ok remove-tudo || bad remove-tudo
"$APP" install "$d/p1.1.0.app" --root "$R" >/dev/null 2>&1
"$APP" list --root "$R" 2>/dev/null | grep -q "uid=10001 installed" && ok uid-nao-reutilizado || bad uid-nao-reutilizado

# erros
"$APP" remove br.nao.existe --sim --root "$R" >/dev/null 2>&1; [ $? -eq 1 ] && ok remove-inexistente || bad remove-inexistente
"$APP" remove ../x --sim --root "$R" >/dev/null 2>&1; [ $? -eq 1 ] && ok remove-id-invalido || bad remove-id-invalido
"$APP" install >/dev/null 2>&1; [ $? -eq 2 ] && ok install-sem-argumentos || bad install-sem-argumentos
"$APP" install "$d/p1.1.0.app" --foo >/dev/null 2>&1; [ $? -eq 2 ] && ok install-opcao-errada || bad install-opcao-errada
"$APP" remove >/dev/null 2>&1; [ $? -eq 2 ] && ok remove-sem-argumentos || bad remove-sem-argumentos
"$APP" list --root >/dev/null 2>&1; [ $? -eq 2 ] && ok list-root-sem-valor || bad list-root-sem-valor
"$APP" list --root "$d/vazio" >"$d/o" 2>&1; [ $? -eq 0 ] && [ ! -s "$d/o" ] && ok lista-vazia || bad lista-vazia

if [ $fails -ne 0 ]; then
    echo "$fails teste(s) falharam"
    exit 1
fi
echo "todos os testes passaram"
