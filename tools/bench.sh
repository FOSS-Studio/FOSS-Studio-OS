#!/bin/bash
# Compara o celular com o emulador (R-009). Roda no Termux, na pasta do repositorio, depois de um build.
#   tools/bench.sh
# Mede: nativo; dentro do QEMU; dentro do QEMU com o kernel sem KPTI (a protecao troca a tabela de paginas a cada
# chamada, e o TCG descarta o TLB emulado); e dentro do QEMU preso nos 2 ultimos nucleos (os fortes em muitos celulares).
# Nao mexe no sistema nem no pacote. Saida: linhas BENCH.
set -u
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
OUT=$ROOT/output/bench
IMAGE=${IMAGE:-$ROOT/output/Image}
CXX=${CXX:-aarch64-linux-gnu-g++}
FLAGS="-O2 -ftree-vectorize -static"

fail() { echo "bench: $*" >&2; exit 1; }
[ -f "$IMAGE" ] || fail "falta $IMAGE (rode tools/dev.sh build)"
command -v qemu-system-aarch64 >/dev/null || fail "falta o qemu-system-aarch64"
mkdir -p "$OUT" || fail "nao criei $OUT"
rm -f "$OUT/init"

# compila e mede o nativo no mesmo ambiente do build (Debian do proot, se houver)
if command -v proot-distro >/dev/null 2>&1; then
    proot-distro login debian --bind "$ROOT:/home/devzin/os" -- env -i PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin bash -c \
        "cd /home/devzin/os && $CXX $FLAGS -o output/bench/init tools/bench/bench.cpp && echo '== nativo (celular)' && output/bench/init"
else
    $CXX $FLAGS -o "$OUT/init" "$ROOT/tools/bench/bench.cpp" && { echo "== nativo"; "$OUT/init" || echo "bench: nativo nao roda nesta maquina"; }
fi
[ -x "$OUT/init" ] || fail "nao compilou"

# initramfs com um arquivo so (formato newc), sem depender do programa cpio
python3 - "$OUT/init" "$OUT/rd.img" <<'PY' || fail "nao montei o initramfs"
import sys
def entry(name, mode, data):
    n = name.encode() + b"\0"
    f = [1, mode, 0, 0, 1, 0, len(data), 0, 0, 0, 0, len(n), 0]
    h = b"070701" + b"".join(b"%08X" % v for v in f) + n
    h += b"\0" * (-len(h) % 4)
    return h + data + b"\0" * (-len(data) % 4)
with open(sys.argv[1], "rb") as s, open(sys.argv[2], "wb") as d:
    d.write(entry("init", 0o100755, s.read()) + entry("TRAILER!!!", 0, b""))
PY

guest() {  # titulo, prefixo (vazio ou taskset), opcao extra do kernel
    echo "== $1"
    $2 timeout 300 qemu-system-aarch64 -M virt -accel tcg,thread=multi,tb-size=512 -cpu cortex-a57 -smp 1 -m 2048 \
        -kernel "$IMAGE" -initrd "$OUT/rd.img" -append "console=ttyAMA0 quiet ${3:-}" -nographic -no-reboot -nic none \
        2>&1 < /dev/null | grep BENCH || echo "bench: o emulador nao respondeu"
}
guest "dentro do emulador" ""
guest "dentro do emulador, sem KPTI" "" "kpti=off"
if command -v taskset >/dev/null 2>&1 && [ "$(nproc)" -ge 4 ]; then
    n=$(nproc)
    guest "emulador nos nucleos $((n - 2)) e $((n - 1))" "taskset -c $((n - 2)),$((n - 1))"
fi
