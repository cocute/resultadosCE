#!/usr/bin/env bash
# Compila la APK sin Gradle, solo con las herramientas del SDK de Android (como en Estacion-Almudevar).
# Uso: android/build.sh [versionCode]   (necesita ANDROID_HOME y KS, KS_PASS para firmar)
set -euo pipefail
cd "$(dirname "$0")"
VC=${1:-1}
BT=$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -1)
PLAT=$(ls -d "$ANDROID_HOME"/platforms/android-* | grep -E '/android-[0-9]+$' | sort -V | tail -1)
JAR=$PLAT/android.jar
TGT=${PLAT##*-}
echo "build-tools: $BT · plataforma: $PLAT"
rm -rf out && mkdir -p out/classes out/dex
"$BT/aapt2" compile --dir res -o out/res.zip
"$BT/aapt2" link -o out/base.apk -I "$JAR" --manifest AndroidManifest.xml out/res.zip \
  --min-sdk-version 24 --target-sdk-version "$TGT" --version-code "$VC" --version-name "2.0.$VC"
javac -Xlint:-options -source 8 -target 8 -encoding UTF-8 -bootclasspath "$JAR" -d out/classes $(find src -name '*.java')
"$BT/d8" --release --min-api 24 --lib "$JAR" --output out/dex $(find out/classes -name '*.class')
(cd out/dex && zip -q -9 ../base.apk classes.dex)
"$BT/zipalign" -p -f 4 out/base.apk out/aligned.apk
"$BT/apksigner" sign --ks "$KS" --ks-pass env:KS_PASS --min-sdk-version 24 --out out/resultados.apk out/aligned.apk
"$BT/apksigner" verify out/resultados.apk
"$BT/aapt2" dump badging out/resultados.apk | grep -E "^(package|sdkVersion|targetSdkVersion|application-label:)"
ls -l out/resultados.apk
