#!/bin/bash
# Teste do dev.sh com um repositorio de mentira e um proot-distro de mentira: confere o pulo "em dia", o rebuild
# quando algo muda, --force, falha do build, falha do rootfs e o modo DEV_DRYRUN. Uso: bash tools/test_dev.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d)
FAIL=0
ok()   { echo "ok $1"; }
bad()  { echo "FALHOU $1"; FAIL=$((FAIL+1)); }
chk()  { if eval "$2"; then ok "$1"; else bad "$1"; fi; }

R=$W/repo
mkdir -p $R/tools $R/ramdisk $W/bin
cp $HERE/dev.sh $R/tools/dev.sh
echo init > $R/ramdisk/init
printf "output/\n" > $R/.gitignore
cat > $R/tools/build.sh <<'X'
#!/bin/bash
echo "build $WITH_DEMO_APPS" >> "$CALLS"
if [ "${FAKE_FAIL:-}" = build ]; then echo "erro de compilacao: boom"; exit 3; fi
echo mexeu > ramdisk/init
X
cat > $R/tools/rootfs-noroot.sh <<'X'
#!/bin/bash
echo "rootfs $WITH_DEMO_APPS" >> "$CALLS"
if [ "${FAKE_FAIL:-}" = rootfs ]; then echo "erro de rootfs: pum"; exit 2; fi
X
cat > $R/tools/osb.py <<'X'
import sys, os
a = sys.argv
open(os.environ["CALLS"], "a").write("pack\n")
open(a[a.index("--out") + 1], "w").write("osb")
X
chmod +x $R/tools/*.sh
# proot-distro de mentira: troca /home/devzin/os pela pasta ligada e roda o comando
cat > $W/bin/proot-distro <<'X'
#!/bin/bash
bind=${4%%:*}
inner=${@: -1}
exec bash -c "${inner//\/home\/devzin\/os/$bind}"
X
chmod +x $W/bin/proot-distro
( cd $R && git init -q && git add -A && git -c user.name=t -c user.email=t@t commit -q -m base )

export PATH=$W/bin:$PATH CALLS=$W/calls OSB=$W/out.osb HOME=$W TMPDIR=$W
cd $R

: > $CALLS
out=$(bash tools/dev.sh build 2>&1); rc=$?
chk "primeiro build passa" "[ $rc -eq 0 ]"
chk "roda build, rootfs e pack, nessa ordem" "[ \"\$(tr '\n' ' ' < $CALLS)\" = 'build 1 rootfs 1 pack ' ]"
chk "liga os apps de demonstracao" "grep -q 'build 1' $CALLS"
chk "gera o pacote" "[ -f $OSB ]"
chk "restaura ramdisk/init" "[ \"\$(cat ramdisk/init)\" = init ]"

: > $CALLS
out=$(bash tools/dev.sh build 2>&1); rc=$?
chk "sem mudanca: em dia, nada roda" "[ $rc -eq 0 ] && [ ! -s $CALLS ] && echo \"$out\" | grep -q 'em dia'"

echo novo > $R/arquivo-novo
: > $CALLS
bash tools/dev.sh build >/dev/null 2>&1
chk "arquivo novo refaz tudo" "[ \"\$(tr '\n' ' ' < $CALLS)\" = 'build 1 rootfs 1 pack ' ]"

echo mais >> $R/arquivo-novo
: > $CALLS
bash tools/dev.sh build >/dev/null 2>&1
chk "arquivo editado refaz tudo" "[ -s $CALLS ]"

: > $CALLS
bash tools/dev.sh build >/dev/null 2>&1
chk "de novo em dia" "[ ! -s $CALLS ]"

: > $CALLS
bash tools/dev.sh build --force >/dev/null 2>&1
chk "--force refaz mesmo em dia" "[ \"\$(tr '\n' ' ' < $CALLS)\" = 'build 1 rootfs 1 pack ' ]"

rm -f $OSB
: > $CALLS
bash tools/dev.sh build >/dev/null 2>&1
chk "sem o pacote refaz mesmo sem mudanca" "[ -s $CALLS ] && [ -f $OSB ]"

echo outra >> $R/arquivo-novo
: > $CALLS
out=$(FAKE_FAIL=build bash tools/dev.sh build 2>&1); rc=$?
chk "build que falha: sai com erro e mostra o fim do log" "[ $rc -ne 0 ] && echo \"$out\" | grep -q 'erro de compilacao: boom' && echo \"$out\" | grep -q 'o build falhou'"
chk "build que falha nao roda rootfs nem pack" "[ \"\$(tr '\n' ' ' < $CALLS)\" = 'build 1 ' ]"
chk "build que falha restaura ramdisk/init" "[ \"\$(cat ramdisk/init)\" = init ]"
chk "build que falha nao marca em dia" "[ \"\$(cat output/.dev-stamp)\" != \"\$(bash -c 'source <(sed -n \"/^stamp()/,/^}/p\" tools/dev.sh); ROOT=$R; stamp')\" ]"
: > $CALLS
out=$(FAKE_FAIL=rootfs bash tools/dev.sh build 2>&1); rc=$?
chk "rootfs que falha: sai com erro e mostra o log" "[ $rc -ne 0 ] && echo \"$out\" | grep -q 'erro de rootfs: pum'"
chk "rootfs que falha nao empacota" "! grep -q pack $CALLS"

: > $CALLS
bash tools/dev.sh build >/dev/null 2>&1
echo outra2 >> $R/arquivo-novo
: > $CALLS
out=$(DEV_DRYRUN=1 bash tools/dev.sh build 2>&1)
chk "dry-run nao executa nada" "[ ! -s $CALLS ]"
chk "dry-run mostra os comandos" "echo \"$out\" | grep -q 'osb.py pack'"

out=$(bash tools/dev.sh 2>&1); rc=$?
chk "sem comando: mostra o uso e sai 0" "[ $rc -eq 0 ] && echo \"$out\" | grep -q 'tools/dev.sh build'"
out=$(bash tools/dev.sh xyz 2>&1); rc=$?
chk "comando desconhecido: sai 2" "[ $rc -eq 2 ]"
out=$(bash tools/dev.sh build --xyz 2>&1); rc=$?
chk "opcao desconhecida: erro" "[ $rc -ne 0 ] && echo \"$out\" | grep -q 'opcao desconhecida'"

mkdir -p $W/storage/downloads
: > $CALLS
bash tools/dev.sh build --force >/dev/null 2>&1
n=$(ls $W/storage/downloads | wc -l)
chk "copia o pacote para Downloads com nome unico" "[ $n -eq 1 ] && ls $W/storage/downloads | grep -qE '^foss-[0-9]{4}-[0-9]{6}-[0-9a-f]+\.osb$'"
out=$(bash tools/dev.sh build 2>&1)
chk "em dia: mostra a copia e nao duplica" "echo \"$out\" | grep -q 'pacote para o app' && [ \"\$(ls $W/storage/downloads | wc -l)\" -eq 1 ]"
rm $W/storage/downloads/*
bash tools/dev.sh build >/dev/null 2>&1
chk "em dia sem a copia: copia de novo" "[ \"\$(ls $W/storage/downloads | wc -l)\" -eq 1 ]"

rm -rf $W
echo
if [ $FAIL -eq 0 ]; then echo "0 FALHOU"; echo "todos os testes passaram"; else echo "$FAIL FALHOU"; exit 1; fi
