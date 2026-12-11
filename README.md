# <img src="docs/icono.png" width="48" align="top"> Resultados CE

Resultados del día de **LaLiga, Segunda División, Premier League, Ligue 1, Serie A y NBA** para pantallas de coche con **Windows Embedded Compact 7 (Windows CE)**. Al pulsar un partido muestra goleadores, tarjetas, cambios, estadísticas y alineaciones; en la NBA, parciales por cuarto, estadísticas de equipo y la ficha de cada jugador (minutos, puntos, rebotes, asistencias, tiros...).

**⬇️ [Descargar la última versión](https://github.com/cocute/resultadosCE/releases/latest)**
- `Resultados-WinCE.zip`: para la radio. Copiar `Resultados.exe` y `Resultados.ini` a `\SDMemory\APPS\RESULTADOS\` y ejecutar. Es nativa (C/Win32 para ARM): no necesita .NET.
- `Resultados-PC.zip`: la misma app para probarla en un PC con Windows.

![Lista de partidos](docs/lista.png) ![Detalle de un partido](docs/partido.png)
![Tarjetas y cambios](docs/partido-tarjetas.png) ![NBA](docs/nba.png)
![NBA jugadores](docs/nba-jugadores.png)

## Versión Android (móvil, vertical)

En `android/` está la misma app para el móvil, en vertical: `Main.java` dibuja todo a mano (mismos iconos, camisetas y colores que la de la radio) y lee los mismos datos del Worker. Se compila sin Gradle (`android/build.sh`) en GitHub Actions y la APK sale en cada release como **Resultados-Android.apk**, junto con capturas hechas en un emulador.

<img src="docs/android.png" width="100%">

## Cómo funciona
```
Radio del coche (Resultados.exe, C / Win32 nativo para Windows CE ARM)
        │  HTTP, texto plano
        ▼
Worker de Cloudflare (worker/deportes.js)
        │  HTTPS, JSON
        ▼
API pública de ESPN
```
El Windows CE no puede conectar con la mayoría de webs actuales (HTTPS moderno) y leer JSON grande le cuesta. El Worker descarga los datos de ESPN y se los pasa a la pantalla en un texto muy simple por HTTP.

## Puesta en marcha
1. **Worker**: en Cloudflare, *Workers & Pages → Create → Worker*, conéctalo a este repositorio (*Import a repository* → `cocute/resultadosCE`) con el nombre `resultadosce`: se despliega solo en cada push gracias a `wrangler.jsonc`. También vale crearlo a mano y pegar `worker/deportes.js`. Comprueba en el navegador `https://resultadosce.cocute.workers.dev/deportes`. Si le pones otro nombre, cambia `servidor=` en `Resultados.ini`.
2. **App**: descarga `Resultados-WinCE.zip` de Releases y copia su contenido a la tarjeta de la radio (instrucciones en `LEEME.txt`).

## Compilar
Todo el código de la app está en `app/resultados.c` (un solo fichero, mismo sistema que EstacionCE). El icono es `app/resultados.ico` (se genera con `python3 herramientas/icono.py`, en formato BMP porque Windows CE no lee iconos PNG) y se mete en los `.exe` con `app/resultados.rc`.
- `.github/workflows/compilador.yml` compila una vez el compilador **cegcc** (arm-mingw32ce, 1-2 horas) y lo guarda en cache y en la release `compilador`.
- `.github/workflows/compilar.yml` compila `Resultados.exe` (radio) y `ResultadosPC.exe` (PC), descarga datos reales con el Worker y genera capturas con el mismo código de dibujo (cairo, `-DPREVIEW`). Publica una Release.

Captura en local: `gcc -DPREVIEW app/resultados.c -o preview $(pkg-config --cflags --libs cairo) -lm && ./preview 800 480 captura.png lista pruebas/datos/jornada.txt 1`

Datos: API pública no oficial de ESPN; puede cambiar sin aviso.
