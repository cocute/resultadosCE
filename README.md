# Resultados CE

Resultados del día de **LaLiga, Segunda División, Premier League, Ligue 1, Serie A y NBA** para pantallas de coche con **Windows Embedded Compact 7 (Windows CE)**. Al pulsar un partido muestra goleadores, tarjetas, cambios, estadísticas y alineaciones; en la NBA, parciales por cuarto, estadísticas de equipo y la ficha de cada jugador (minutos, puntos, rebotes, asistencias, tiros...).

**⬇️ [Descargar la última versión](https://github.com/cocute/resultadosCE/releases/latest)**
- `Resultados-WinCE.zip`: para el coche.
- `Resultados-PC.zip`: la misma app para probarla en un PC con Windows.

![Lista de partidos](docs/lista.png) ![Detalle de un partido](docs/partido.png)
![Tarjetas y cambios](docs/partido-tarjetas.png) ![NBA](docs/nba.png)
![NBA jugadores](docs/nba-jugadores.png)

## Cómo funciona
```
Pantalla del coche (Resultados.exe, .NET Compact Framework 3.5)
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
2. **App**: descarga `Resultados-WinCE.zip` de Releases, descomprímelo en una tarjeta SD y ejecuta `Resultados.exe` en el coche (instrucciones en `LEEME.txt`). Si dice que falta .NET, instala antes el `.cab` incluido.

## Compilar
Cada `push` compila en GitHub Actions (`.github/workflows/compilar.yml`): descarga el redistribuible oficial de .NET Compact Framework 3.5, compila con `csc.exe` (`compilar.ps1`), prueba el Worker con datos reales, ejecuta la app en Windows y guarda capturas de pantalla. En `main` publica una Release.

Probar el Worker en local: `node pruebas/servidor.mjs` y ejecutar la app con `Resultados.exe -servidor http://localhost:8787`.

Opciones de la app (para pruebas): `-liga 0..5`, `-dia -1`, `-abrir N` (abre el partido N), `-ventana 800x480`, `-servidor URL`.

Datos: API pública no oficial de ESPN; puede cambiar sin aviso.
