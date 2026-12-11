#!/usr/bin/env bash
# Instala la APK en el emulador y saca capturas con datos reales.  Uso: pruebas/capturas-android.sh APK CARPETA
set -u
APK=$1; OUT=$2
mkdir -p "$OUT"
adb install -r "$APK"
adb shell settings put global window_animation_scale 0
adb shell am start -W -n es.cocute.resultados/.Main >/dev/null; sleep 12
adb exec-out screencap -p > "$OUT/android-0-hoy.png"
node pruebas/partidos-android.mjs > /tmp/partidos.txt || echo "lista-esp.1 0 0 -1 0" > /tmp/partidos.txt
cat /tmp/partidos.txt
while read -r -u 3 nombre liga dia abrir bajar; do
  adb shell am force-stop es.cocute.resultados
  adb shell am start -W -n es.cocute.resultados/.Main --ei liga "$liga" --ei dia "$dia" --ei abrir "$abrir" --ei bajar "$bajar" >/dev/null
  sleep 14
  adb exec-out screencap -p > "$OUT/android-$nombre.png"
  echo "captura $nombre"
done 3< /tmp/partidos.txt
adb logcat -d -s AndroidRuntime:E | tail -40
ls -l "$OUT"
