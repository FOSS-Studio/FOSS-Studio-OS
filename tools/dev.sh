#!/bin/bash
# Fluxo de desenvolvimento em um comando so. Roda no Termux, na pasta do repositorio (ou de qualquer lugar).
#
#   tools/dev.sh build    compila (build.sh), monta o rootfs com os apps de demonstracao e empacota o .osb.
#                         Se nada mudou desde a ultima vez, pula tudo ("em dia"). --force refaz.
#   tools/dev.sh test     build + selftest (sobe o QEMU sem tela e confere: launcher, abrir app, voltar)
#   tools/dev.sh view     build + QEMU com VNC em segundo plano + Termux:X11 + janela (abra o app Termux:X11)
#   tools/dev.sh native   DDS e launcher nativos numa janela X11, sem QEMU (instantaneo; so a parte visual)
#
# Variaveis: OSB (pacote; padrao ~/foss.osb), DOWNLOADS (pasta da copia para o app), DEV_DRYRUN=1.
# O build roda dentro do Debian do proot-distro (como sempre); se voce ja esta nele (MOSB_OS definido e
# sem proot-distro), roda direto.
set -u

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
OSB=${OSB:-$HOME/foss.osb}
DOWNLOADS=${DOWNLOADS:-$HOME/storage/downloads}
TMP=${TMPDIR:-/tmp}
DRY=${DEV_DRYRUN:-0}
FORCE=0

say()  { printf '\033[1;36m== %s\033[0m\n' "$*"; }
fail() { printf '\033[1;31mFALHOU: %s\033[0m\n' "$*" >&2; exit 1; }
run()  { if [ "$DRY" = 1 ]; then echo "+ $*"; return 0; fi; "$@"; }

# Roda um comando no ambiente do build (Debian do proot, ou direto), com os demos ligados.
in_build() {
    local inner="export MOSB_OS=/home/devzin/os WITH_DEMO_APPS=1 WITH_INSTALL_TEST=1; cd /home/devzin/os && $1"
    if command -v proot-distro >/dev/null 2>&1; then
        run proot-distro login debian --bind "$ROOT:/home/devzin/os" -- bash -c "$inner"
    else
        run bash -c "export MOSB_OS=$ROOT WITH_DEMO_APPS=1 WITH_INSTALL_TEST=1; cd $ROOT && $1"
    fi
}

# O que identifica o estado do codigo: o commit, o que esta modificado e o que e novo (o conteudo dos arquivos novos tambem conta; o que o .gitignore tira nao).
stamp() {
    { git -C "$ROOT" rev-parse HEAD; git -C "$ROOT" diff HEAD | sha1sum; git -C "$ROOT" status --porcelain | sha1sum; git -C "$ROOT" ls-files -o --exclude-standard -z | (cd "$ROOT" && xargs -0 -r sha1sum) | sha1sum; echo "demo=1 inst=1"; } | sha1sum | cut -c1-40
}

step_time() { local t0=$1; echo $(( $(date +%s) - t0 )); }

# O app do emulador fica com o pacote antigo se o nome se repete: cada pacote novo vai para Downloads com nome unico.
publish() {
    [ "$DRY" = 1 ] && return 0
    [ -d "$DOWNLOADS" ] || return 0
    local name
    name="foss-$(date +%m%d-%H%M%S)-$(git -C "$ROOT" rev-parse --short HEAD).osb"
    cp "$OSB" "$DOWNLOADS/$name" || fail "nao copiei o pacote para $DOWNLOADS"
    echo "$DOWNLOADS/$name" > "$ROOT/output/.dev-copy"
    say "importe no app: $name (Downloads), e crie um aparelho novo"
}

# Nada mudou: aponta a ultima copia, ou refaz a copia se ela sumiu.
publish_again() {
    local last
    last=$(cat "$ROOT/output/.dev-copy" 2>/dev/null)
    if [ -n "$last" ] && [ -f "$last" ]; then say "pacote para o app: $last"; else publish; fi
}

do_build() {
    local st; st=$(stamp)
    if [ "$FORCE" = 0 ] && [ "$DRY" = 0 ] && [ -f "$ROOT/output/.dev-stamp" ] && [ "$(cat "$ROOT/output/.dev-stamp")" = "$st" ] && [ -f "$OSB" ]; then
        say "em dia: nada mudou desde o ultimo build ($OSB). Use --force para refazer."
        publish_again
        return 0
    fi
    local t0 t
    mkdir -p "$ROOT/output"
    say "1/3 compilando (tools/build.sh)"
    t0=$(date +%s)
    in_build "tools/build.sh > output/build.log 2>&1"
    local rc=$?
    ( cd "$ROOT" && git checkout -q ramdisk/init 2>/dev/null )
    if [ $rc -ne 0 ]; then
        [ "$DRY" = 0 ] && { echo "--- fim de output/build.log ---"; tail -25 "$ROOT/output/build.log"; }
        fail "o build falhou (log completo em output/build.log)"
    fi
    echo "   ok em $(step_time $t0) s"

    say "2/3 montando o rootfs (com os apps de demonstracao)"
    t0=$(date +%s)
    in_build "bash tools/rootfs-noroot.sh > output/rootfs.log 2>&1"
    rc=$?
    if [ $rc -ne 0 ]; then
        [ "$DRY" = 0 ] && { echo "--- fim de output/rootfs.log ---"; tail -25 "$ROOT/output/rootfs.log"; }
        fail "o rootfs falhou (log completo em output/rootfs.log)"
    fi
    echo "   ok em $(step_time $t0) s"

    say "3/3 empacotando ($OSB)"
    t0=$(date +%s)
    run python3 -B "$ROOT/tools/osb.py" pack --out "$OSB" || fail "o pacote falhou"
    echo "   ok em $(step_time $t0) s"
    [ "$DRY" = 0 ] && echo "$st" > "$ROOT/output/.dev-stamp"
    publish
    return 0
}

do_test() {
    do_build
    say "selftest (sobe o QEMU sem tela; leva alguns minutos no TCG)"
    run python3 -B "$ROOT/tools/selftest.py" "$OSB" --install /test/demo.app --data
}

do_view() {
    do_build
    local sock="$TMP/osb-$(id -u)/vnc.sock"
    say "subindo o QEMU com VNC em segundo plano (log: $TMP/qemu.log)"
    run pkill -f qemu-system 2>/dev/null
    run pkill -f osbview 2>/dev/null
    if [ "$DRY" = 1 ]; then
        echo "+ (termux-x11 :0 &); python3 -B tools/osb.py run $OSB --vnc &; esperar $sock; DISPLAY=:0 osbview $sock"
        return 0
    fi
    pgrep -f "termux-x11" >/dev/null 2>&1 || { (termux-x11 :0 >/dev/null 2>&1 &); sleep 2; }
    [ -x "$ROOT/tools/osbview/build/osbview" ] || make -C "$ROOT/tools/osbview" >/dev/null || fail "nao compilei o osbview"
    rm -f "$sock"
    python3 -B "$ROOT/tools/osb.py" run "$OSB" --vnc </dev/null >"$TMP/qemu.log" 2>&1 &
    local i
    for i in $(seq 1 60); do [ -S "$sock" ] && break; sleep 1; done
    [ -S "$sock" ] || fail "o QEMU nao abriu o socket do VNC em 60 s (veja $TMP/qemu.log)"
    say "abra o app Termux:X11. Fechar a janela encerra o QEMU."
    DISPLAY=:0 "$ROOT/tools/osbview/build/osbview" "$sock"
    pkill -f qemu-system 2>/dev/null
    return 0
}

do_native() {
    say "compilando o devhost (nativo, sem QEMU)"
    run make -C "$ROOT/system/launcher" build/devhost build/launcher CXX="${CXX:-clang++}" >/dev/null || fail "o devhost nao compilou"
    say "abrindo a janela (app Termux:X11 aberto). Fechar a janela encerra."
    if [ "$DRY" = 1 ]; then echo "+ (termux-x11 :0 &); cd system/launcher && DISPLAY=:0 build/devhost"; return 0; fi
    pgrep -f "termux-x11" >/dev/null 2>&1 || { (termux-x11 :0 >/dev/null 2>&1 &); sleep 2; }
    ( cd "$ROOT/system/launcher" && DISPLAY=:0 build/devhost )
}

cmd=${1:-}
[ $# -gt 0 ] && shift
for a in "$@"; do
    case "$a" in
        --force) FORCE=1 ;;
        *) fail "opcao desconhecida: $a" ;;
    esac
done
case "$cmd" in
    build) do_build ;;
    test) do_test ;;
    view) do_view ;;
    native) do_native ;;
    *) sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'; [ -n "$cmd" ] && exit 2; exit 0 ;;
esac
