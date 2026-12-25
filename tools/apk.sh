#!/usr/bin/env bash
# Monta o APK do emulador sem Gradle: aapt2, javac, d8, zipalign e apksigner. Serve no Termux e no CI.
#
# Termux:  pkg install openjdk-17 aapt2 aapt apksigner d8 zip
#          tools/apk.sh
# Variaveis: ANDROID_JAR (obrigatoria se nao for achada), BUILD_TOOLS (pasta do SDK), QEMU_DIR (a pasta que
# o tools/qemu-libs.sh gera), KEYSTORE e KEYSTORE_PASS.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP="$ROOT/android/app"
OUT="$ROOT/android/build/apk"

find_tool() {
    if [ -n "${BUILD_TOOLS:-}" ] && [ -x "$BUILD_TOOLS/$1" ]; then echo "$BUILD_TOOLS/$1"
    elif command -v "$1" >/dev/null; then command -v "$1"
    else echo "apk: falta o programa $1" >&2; return 1; fi
}
AAPT2="$(find_tool aapt2)"; D8="$(find_tool d8)"; ZIPALIGN="$(find_tool zipalign)"; SIGNER="$(find_tool apksigner)"
for t in javac keytool zip; do find_tool "$t" >/dev/null; done

if [ -z "${ANDROID_JAR:-}" ]; then
    for j in "${ANDROID_HOME:-/nao}/platforms/android-34/android.jar" "${PREFIX:-/usr}/share/aapt/android.jar"; do
        if [ -f "$j" ]; then ANDROID_JAR="$j"; break; fi
    done
fi
[ -f "${ANDROID_JAR:-}" ] || { echo "apk: diga onde esta o android.jar (ANDROID_JAR=...)" >&2; exit 1; }

rm -rf "${OUT:?}"
mkdir -p "$OUT/gen" "$OUT/classes" "$OUT/stubs" "$OUT/dex" "$OUT/lib/arm64-v8a"

ASSETS=()
if [ -n "${QEMU_DIR:-}" ]; then
    [ -f "$QEMU_DIR/lib/libqemu_system_aarch64.so" ] && [ -d "$QEMU_DIR/assets" ] ||
        { echo "apk: $QEMU_DIR nao e a pasta do tools/qemu-libs.sh" >&2; exit 1; }
    ASSETS=(-A "$QEMU_DIR/assets")
fi

VERSION="$(git -C "$ROOT" rev-list --count HEAD 2>/dev/null || echo 1)"
"$AAPT2" compile --dir "$APP/res" -o "$OUT/res.zip"
"$AAPT2" link -o "$OUT/base.apk" -I "$ANDROID_JAR" --manifest "$APP/AndroidManifest.xml" \
    --min-sdk-version 29 --target-sdk-version 34 --version-code "$VERSION" --version-name "0.$VERSION" \
    --java "$OUT/gen" ${ASSETS[@]+"${ASSETS[@]}"} "$OUT/res.zip"

javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -bootclasspath "$ANDROID_JAR" -d "$OUT/stubs" \
    "$ROOT/android/stubs/java/lang/invoke/LambdaMetafactory.java"
javac -encoding UTF-8 -source 8 -target 8 -Xlint:-options -bootclasspath "$ANDROID_JAR:$OUT/stubs" -d "$OUT/classes" \
    "$ROOT"/android/core/src/org/fossstudio/emulator/core/*.java "$APP"/src/org/fossstudio/emulator/*.java \
    "$OUT"/gen/org/fossstudio/emulator/R.java

find "$OUT/classes" -name '*.class' > "$OUT/classes.txt"
"$D8" --release --min-api 29 --lib "$ANDROID_JAR" --output "$OUT/dex" @"$OUT/classes.txt"

cp "$OUT/base.apk" "$OUT/unsigned.apk"
(cd "$OUT/dex" && zip -q "$OUT/unsigned.apk" classes.dex)
if [ -n "${QEMU_DIR:-}" ]; then
    cp "$QEMU_DIR"/lib/*.so "$OUT/lib/arm64-v8a/"
    (cd "$OUT" && zip -qr unsigned.apk lib)
else
    echo "apk: aviso: sem QEMU_DIR o APK abre mas nao liga o sistema" >&2
fi
"$ZIPALIGN" -f 4 "$OUT/unsigned.apk" "$OUT/aligned.apk"

# A chave fica fora do repositorio. Trocar de chave obriga a desinstalar o app (e perder os aparelhos).
KEYSTORE="${KEYSTORE:-$HOME/.fossstudio-apk.keystore}"
export KEYSTORE_PASS="${KEYSTORE_PASS:-android}"
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -keystore "$KEYSTORE" -storepass "$KEYSTORE_PASS" -keypass "$KEYSTORE_PASS" \
        -alias app -keyalg RSA -keysize 3072 -validity 10000 -dname "CN=FOSS Studio" >/dev/null
fi
"$SIGNER" sign --ks "$KEYSTORE" --ks-pass env:KEYSTORE_PASS --out "$OUT/fossstudio.apk" "$OUT/aligned.apk"
"$SIGNER" verify "$OUT/fossstudio.apk"
echo "apk: $OUT/fossstudio.apk"
