#!/bin/bash
# Teste ponta a ponta do osbview: Xvfb + servidor VNC falso. Uso: tests/test_x11.sh BUILD_DIR
set -u
B=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d "${TMPDIR:-/tmp}/osbview-test.XXXXXX")
trap 'kill $XPID $VPID $SPID 2>/dev/null; rm -rf "$T"' EXIT
fail=0
ck() { if ! eval "$2"; then echo "FALHOU $1"; fail=1; fi; }
g++ -std=c++17 -O1 -Wall -Wextra -Werror "$HERE/xsend.cpp" -o "$T/xsend" -lX11 || { echo "FALHOU compilar-xsend"; exit 1; }
D=:$((90 + RANDOM % 100))
Xvfb $D -screen 0 800x600x24 >/dev/null 2>&1 & XPID=$!
sleep 1
export DISPLAY=$D
W=320; H=200
python3 "$HERE/fake_vnc.py" "$T/vnc.sock" "$T/log" $W $H & SPID=$!
for i in $(seq 50); do [ -S "$T/vnc.sock" ] && break; sleep 0.1; done
"$B/osbview" "$T/vnc.sock" 2>"$T/err" & VPID=$!
for i in $(seq 50); do grep -q "pedido inc=1" "$T/log" 2>/dev/null && break; sleep 0.1; done
ck "aperto-de-mao" 'grep -q "^pixelformat" "$T/log"'
ck "pede-so-raw-e-desktopsize" 'grep -q "^encodings \[0, -223\]" "$T/log"'
sleep 0.3
shot() { import -window root "$T/s.png" 2>/dev/null && convert "$T/s.png" -crop 1x1+$1+$2 -depth 8 txt:- 2>/dev/null | tail -1 | grep -o "#[0-9A-F]\{6\}"; }
# janela criada no canto (0,0) sem gerenciador de janelas: tela 320x200 na janela 320x200
ck "pixel-vermelho-a-esquerda" '[ "$(shot 40 100)" = "#FF0000" ]'
ck "pixel-azul-a-direita" '[ "$(shot 280 100)" = "#0000FF" ]'
ck "faixa-verde-no-meio" '[ "$(shot 160 100)" = "#00FF00" ]'
"$T/xsend" x click 100 50; sleep 0.3
ck "clique-vira-ponteiro-com-botao" 'grep -q "^ponteiro 1 100 50$" "$T/log" && grep -q "^ponteiro 0 100 50$" "$T/log"'
"$T/xsend" x motion 10 20; sleep 0.2
ck "movimento-vira-ponteiro" 'grep -q "^ponteiro 0 10 20$" "$T/log"'
"$T/xsend" x key a down; "$T/xsend" x key a up; sleep 0.2
ck "tecla-vira-keysym" 'grep -q "^tecla 1 0x61$" "$T/log" && grep -q "^tecla 0 0x61$" "$T/log"'
# janela maior: a tela passa a ser ampliada com bordas pretas (proporcao 1,6; janela 640x200 -> tela 320x200 centralizada)
"$T/xsend" x size 640 200; sleep 0.6
ck "janela-larga-borda-preta" '[ "$(shot 10 100)" = "#000000" ]'
ck "janela-larga-tela-centralizada" '[ "$(shot 320 100)" = "#00FF00" ]'
"$T/xsend" x click 320 100; sleep 0.3
ck "clique-no-centro-da-janela-larga-cai-no-centro-da-tela" 'grep -q "^ponteiro 1 160 100$" "$T/log"'
"$T/xsend" x click 5 100; sleep 0.3
ck "clique-na-borda-e-preso-a-tela" 'grep -q "^ponteiro 1 0 100$" "$T/log"'
ck "osbview-vivo" 'kill -0 $VPID 2>/dev/null'
ck "sem-erro-no-stderr" '[ ! -s "$T/err" ]'
kill $SPID 2>/dev/null; sleep 0.5
ck "sai-quando-o-qemu-encerra" '! kill -0 $VPID 2>/dev/null'
ck "mensagem-de-saida" 'grep -q "encerrou\|fechou" "$T/err"'
[ $fail = 0 ] && echo "todos os testes passaram (x11)"
exit $fail
