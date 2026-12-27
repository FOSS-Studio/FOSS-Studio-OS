#!/bin/bash
# Junta o Mesa e o gltest em output/gl, que o rootfs-noroot.sh copia para /system/gl (ADR-0002, etapa 2).
# Roda no Termux (entra sozinho no Debian do proot-distro) ou em um Debian/Ubuntu arm64 ou x86_64.
# Usa os pacotes prontos do Mesa da distribuicao, com o proprio carregador e a propria glibc, separados do
# resto da imagem.
set -euo pipefail
ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)

# Dentro do proot o PATH ainda tem o do Termux (com o proot-distro): quem diz onde estamos e o /etc/debian_version.
if [ ! -f /etc/debian_version ] && command -v proot-distro >/dev/null 2>&1; then
    exec proot-distro login debian --bind "$ROOT:/home/devzin/os" -- bash /home/devzin/os/tools/gl-bundle.sh
fi
[ -f /etc/debian_version ] || { echo "FALHOU: precisa do Debian (proot-distro) ou de um Debian/Ubuntu" >&2; exit 1; }
# so as ferramentas do Debian; o TMPDIR do Termux nao existe aqui dentro
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
unset TMPDIR LD_PRELOAD PREFIX

apt-get update -qq
apt-get install -y gcc g++ make libc6-dev linux-libc-dev libgbm-dev libegl-dev libgles-dev libegl-mesa0 libgles2 libgl1-mesa-dri
T=$(gcc -print-multiarch)
L=/usr/lib/$T
LD=$(readlink -f "$(ls /lib/ld-linux-*.so.* /lib64/ld-linux-*.so.* 2>/dev/null | head -1)")
O=$ROOT/output/gl
rm -rf "${O:?}"
mkdir -p "$O/lib/dri" "$O/lib/gbm"
gcc -O2 -Wall -Wextra -o "$O/gltest" "$ROOT/system/gltest/gltest.c" -lgbm -lEGL -lGLESv2

# o dds com o compositor na GPU (so entra com fsos.gl=1 na linha do kernel)
B=$(mktemp -d)
make -C "$ROOT/system/dds" "$B/dds-gl" BUILD="$B" >/dev/null
cp "$B/dds-gl" "$O/dds"
rm -rf "$B"

# o que e carregado por nome em tempo de execucao (nao aparece no ldd do gltest)
cp -L "$L/libEGL_mesa.so.0" "$O/lib/"
cp -L "$L/dri/virtio_gpu_dri.so" "$O/lib/dri/"
cp -L "$L/dri/kms_swrast_dri.so" "$O/lib/dri/"  # sem 3D no aparelho: desenho na CPU
[ -e "$L/gbm/dri_gbm.so" ] && cp -L "$L/gbm/dri_gbm.so" "$O/lib/gbm/"
# dependencias de tudo acima
for f in "$O/gltest" "$O/dds" "$O"/lib/*.so* "$O"/lib/dri/*.so "$O"/lib/gbm/*.so; do
    [ -e "$f" ] && ldd "$f" | awk '$2 == "=>" && $3 ~ /^\// { print $3 }'
done | sort -u | while read -r so; do cp -L "$so" "$O/lib/$(basename "$so")"; done
cp -L "$LD" "$O/ld.so"
printf '{"file_format_version":"1.0.0","ICD":{"library_path":"libEGL_mesa.so.0"}}\n' > "$O/mesa.json"
cat > "$O/run" <<'RUN'
#!/bin/sh
D=/system/gl
export __EGL_VENDOR_LIBRARY_FILENAMES=$D/mesa.json LIBGL_DRIVERS_PATH=$D/lib/dri GBM_BACKENDS_PATH=$D/lib/gbm
exec $D/ld.so --library-path $D/lib $D/gltest "$@"
RUN
chmod 0755 "$O/run" "$O/ld.so" "$O/gltest" "$O/dds"
chmod -R a+rX "$O"   # o dds nao e root
du -sh "$O"
