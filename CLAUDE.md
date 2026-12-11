# Resultados CE — contexto del proyecto

**Responde siempre en español** (explicaciones, resúmenes, todo). El usuario no es programador profesional: explica claro y sin jerga.

## Qué es
App nativa Win32 en C (`app/resultados.c`, un solo fichero) con los resultados del día de LaLiga, Segunda, Premier, Ligue 1, Serie A y NBA para la radio del coche del usuario: **Windows Embedded Compact 7**, procesador Freescale i.MX (ARM), pantalla de unos 800x480.
- La radio **no tiene .NET Compact Framework**: nada de C#/.NET, solo C nativo compilado con cegcc (arm-mingw32ce), igual que su otro proyecto `cocute/estacion-ce`.
- Se copia en `\SDMemory\APPS\RESULTADOS\` (`Resultados.exe` + `Resultados.ini`).

## Datos
- `worker/deportes.js`: Cloudflare Worker `resultadosce.cocute.workers.dev`, se despliega solo desde GitHub (`wrangler.jsonc`). Lee la API pública de ESPN y devuelve texto plano (líneas con campos separados por tabuladores). ESPN no admite rangos de fechas: un día por petición.
- La app prueba `http://` y, si falla, `https://` (WinCE tiene TLS antiguo).

## Código
- Capa de dibujo propia con GDI (solo primitivas que existen en CE) y cairo (`-DPREVIEW`, capturas PNG en Linux con el mismo código).
- Icono de la app: `app/resultados.ico` (BMP 32 bits, CE no lee PNG) generado con `herramientas/icono.py`, enlazado con windres y `app/resultados.rc`.
- Iconos dibujados por código. Nada de `swprintf`. Ojo con `\x00ED` seguido de letra hexadecimal: partir la cadena (`L"d\x00ED" L"a"`).
- Datos de prueba para capturas en `pruebas/datos/`.

## Android
- `android/src/es/cocute/resultados/Main.java`: una Activity + una View (`Pantalla`) que dibuja en Canvas, vertical, tamaños en dp. Mismos formatos de datos que la radio.
- `android/build.sh` compila sin Gradle (aapt2, javac, d8, zipalign, apksigner). Firma con los secretos ANDROID_KEYSTORE_B64/ANDROID_KEYSTORE_PASS o con una clave temporal.
- Extras para pruebas: `--ei liga N --ei dia N --ei abrir N --ei bajar DP` (los usa `pruebas/capturas-android.sh` en el emulador).

## Compilación (GitHub Actions)
- `compilador.yml`: compila cegcc una vez (1-2 h) y lo guarda en cache y en la release `compilador`.
- `compilar.yml`: compila `Resultados.exe` (radio) y `ResultadosPC.exe` (PC), hace capturas con datos reales y publica una release `v2.0.N`.
- Desde la sesión de Claude no se pueden crear releases a mano: se publican desde el workflow.
