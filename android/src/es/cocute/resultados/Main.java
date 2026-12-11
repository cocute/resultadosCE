/*
 * Resultados (Android, vertical) - misma app que la de la radio (app/resultados.c)
 * pero pensada para el móvil. Lee los datos del Worker de Cloudflare
 * (worker/deportes.js): texto plano, una línea por dato y campos separados por tabuladores.
 *
 * Todo se dibuja a mano en una sola vista (Pantalla), con los mismos iconos que la radio.
 * Opciones para pruebas (adb shell am start ... --ei liga N --ei dia N --ei abrir N --ei bajar DP).
 */
package es.cocute.resultados;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.os.Build;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.view.ViewConfiguration;
import android.view.WindowInsets;
import android.widget.OverScroller;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.UnknownHostException;
import java.util.ArrayList;
import java.util.List;

public class Main extends Activity {
    Pantalla p;

    @Override
    protected void onCreate(Bundle b) {
        super.onCreate(b);
        p = new Pantalla(this);
        Intent i = getIntent();
        p.liga = Math.max(0, Math.min(5, i.getIntExtra("liga", 0)));
        p.dia = i.getIntExtra("dia", 0);
        p.abrirAlCargar = i.getIntExtra("abrir", -1);
        p.bajarDp = i.getIntExtra("bajar", 0);
        // dibujamos también detrás de las barras del sistema (y dejamos el hueco con los "insets")
        p.setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        setContentView(p);
        if (Build.VERSION.SDK_INT >= 33)
            getOnBackInvokedDispatcher().registerOnBackInvokedCallback(0, new android.window.OnBackInvokedCallback() {
                public void onBackInvoked() { atras(); }
            });
    }

    void atras() { if (!p.atras()) finish(); }

    @Override
    @SuppressWarnings("deprecation")
    public void onBackPressed() { atras(); }

    @Override protected void onResume() { super.onResume(); p.reanudar(); }
    @Override protected void onPause() { super.onPause(); p.pausar(); }
}

class Pantalla extends View {
    static final String SERVIDOR = "https://resultadosce.cocute.workers.dev";
    static final String[] CLAVE = { "esp.1", "esp.2", "eng.1", "fra.1", "ita.1", "nba" };
    static final String[] PEST = { "LALIGA", "2ª DIV.", "PREMIER", "LIGUE 1", "SERIE A", "NBA" };
    static final String[] NOMBRE = { "LaLiga", "Segunda División", "Premier League", "Ligue 1", "Serie A", "NBA" };
    static final int[] LIGA_COLOR = { rgb(240, 75, 65), rgb(40, 190, 120), rgb(160, 95, 245), rgb(215, 225, 45), rgb(45, 135, 250), rgb(255, 140, 30) };

    static final int FONDO = rgb(13, 17, 23), FILA1 = rgb(24, 30, 39), FILA2 = rgb(19, 24, 31), PULSADO = rgb(48, 62, 80),
            LINEA = rgb(36, 44, 56), BARRA = rgb(8, 11, 15), BOTON = rgb(31, 38, 49), BLANCO = rgb(245, 248, 255),
            GRIS = rgb(150, 162, 178), GRIS2 = rgb(95, 106, 122), VERDE = rgb(46, 204, 113), AMARILLA = rgb(250, 210, 60),
            ROJA = rgb(235, 70, 60), LOCAL = rgb(52, 152, 219), VISIT = rgb(235, 130, 40), CABECERA = rgb(28, 35, 46);

    static int rgb(int r, int g, int b) { return 0xFF000000 | (r << 16) | (g << 8) | b; }
    static int R(int c) { return (c >> 16) & 255; }
    static int G(int c) { return (c >> 8) & 255; }
    static int B(int c) { return c & 255; }
    static int mezcla(int a, int b, int t) {
        return rgb(R(a) + (R(b) - R(a)) * t / 255, G(a) + (G(b) - G(a)) * t / 255, B(a) + (B(b) - B(a)) * t / 255);
    }
    static int luz(int c) { return (R(c) * 299 + G(c) * 587 + B(c) * 114) / 1000; }
    static int visible(int c) { return luz(c) < 50 ? mezcla(c, BLANCO, 110) : c; }
    static boolean parecidos(int a, int b) { return Math.abs(R(a) - R(b)) + Math.abs(G(a) - G(b)) + Math.abs(B(a) - B(b)) < 120; }
    static int colorHex(String s, int def) {
        if (s == null || s.length() != 6) return def;
        try { return 0xFF000000 | Integer.parseInt(s, 16); } catch (NumberFormatException e) { return def; }
    }
    static double num(String s) {
        StringBuilder b = new StringBuilder();
        boolean punto = false, empezado = false;
        for (char c : s.toCharArray()) {
            if (Character.isDigit(c)) { b.append(c); empezado = true; }
            else if ((c == '.' || c == ',') && empezado && !punto) { b.append('.'); punto = true; }
            else if (empezado) break;
        }
        try { return b.length() > 0 ? Double.parseDouble(b.toString()) : 0; } catch (NumberFormatException e) { return 0; }
    }
    static String F(String[] l, int i) { return l != null && i < l.length ? l[i] : ""; }

    // ------------------------------------------------------------------ estado
    int liga, dia, abrirAlCargar = -1, bajarDp;
    List<String[]> jornada, detalle;
    boolean enDetalle, cargando;
    int detLiga;
    String detId = "", error = null;
    int peticion = 0, segundos = 0;
    float desp, despLista, total;
    int colL = LOCAL, colV = VISIT;

    static final int F_PARTIDO = 0, F_MARCADOR = 1, F_SECCION = 2, F_EVENTO = 3, F_STAT = 4, F_TCAB = 5, F_TFILA = 6,
            F_TTOTAL = 7, F_JUGADOR = 8, F_TEXTO = 9;
    static class Fila { int tipo, lado, tabla; float alto; String[] l; }
    List<Fila> filas = new ArrayList<>();
    String texto1 = "", texto2 = "";
    float[][] anchos = new float[16][16];
    int[] columnas = new int[16];     // columnas que caben en cada tabla
    boolean medirTablas;

    final float dp;
    final Paint pt = new Paint(Paint.ANTI_ALIAS_FLAG);
    final Path path = new Path();
    final RectF rf = new RectF();
    int insetArriba, insetAbajo;
    final OverScroller scroller;
    VelocityTracker vt;
    final int toque;
    final Handler h = new Handler(Looper.getMainLooper());
    boolean activa;

    Pantalla(Context c) {
        super(c);
        dp = getResources().getDisplayMetrics().density;
        scroller = new OverScroller(c);
        toque = ViewConfiguration.get(c).getScaledTouchSlop();
        setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() { public WindowInsets onApplyWindowInsets(View v, WindowInsets ins) {
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets i = ins.getInsets(WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                insetArriba = i.top; insetAbajo = i.bottom;
            } else {
                insetArriba = ins.getSystemWindowInsetTop(); insetAbajo = ins.getSystemWindowInsetBottom();
            }
            calculaTotal();
            invalidate();
            return ins;
        }});
    }

    float d(float v) { return v * dp; }

    // alturas de las zonas fijas
    float altoCab() { return insetArriba + d(enDetalle ? 56 : 152); }
    float altoPie() { return insetAbajo + d(30); }
    float altoLista() { return getHeight() - altoCab() - altoPie(); }

    // ------------------------------------------------------------------ ciclo de vida
    final Runnable tic = new Runnable() {
        public void run() {
            if (!activa) return;
            h.postDelayed(this, 1000);
            if (cargando) return;
            segundos++;
            if (enDetalle) {
                boolean vivo = detalle != null && !detalle.isEmpty() && F(detalle.get(0), 5).equals("in");
                if ((vivo && segundos >= 45) || (error != null && segundos >= 30)) pide(true);
                return;
            }
            int n = 0;
            for (int i = 0; i < 6; i++) n += enJuego(i);
            if ((n > 0 && segundos >= 45) || segundos >= 300 || (error != null && segundos >= 30)) pide(false);
        }
    };

    void reanudar() {
        activa = true;
        h.removeCallbacks(tic);
        h.postDelayed(tic, 1000);
        if (jornada == null && !enDetalle) pide(false);
        else if (segundos > 60) pide(enDetalle);
    }

    void pausar() { activa = false; h.removeCallbacks(tic); }

    boolean atras() {
        if (!enDetalle) return false;
        enDetalle = false;
        peticion++;
        cargando = false;
        detalle = null;
        construye();
        desp = despLista;
        calculaTotal();
        if (jornada == null) pide(false);
        invalidate();
        return true;
    }

    // ------------------------------------------------------------------ red
    void pide(final boolean det) {
        final int id = ++peticion;
        cargando = true;
        segundos = 0;
        final String url = SERVIDOR + (det ? "/deportes/partido?liga=" + CLAVE[detLiga] + "&id=" + detId : "/deportes?dia=" + dia);
        new Thread(new Runnable() { public void run() {
            List<String[]> r = null;
            String err = null;
            try { r = descarga(url); }
            catch (UnknownHostException e) { err = "no hay conexión a internet"; }
            catch (Exception e) { err = e.getMessage() != null ? e.getMessage() : e.toString(); }
            final List<String[]> rr = r;
            final String ee = err;
            post(new Runnable() { public void run() { recibe(id, det, rr, ee); } });
        }}).start();
        invalidate();
    }

    static List<String[]> descarga(String url) throws Exception {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(20000);
        c.setReadTimeout(20000);
        c.setRequestProperty("User-Agent", "ResultadosAndroid/2.0");
        int code = c.getResponseCode();
        InputStream in = code >= 400 ? c.getErrorStream() : c.getInputStream();
        ByteArrayOutputStream b = new ByteArrayOutputStream();
        byte[] buf = new byte[16384];
        int n;
        if (in != null) { while ((n = in.read(buf)) > 0) b.write(buf, 0, n); in.close(); }
        c.disconnect();
        List<String[]> l = new ArrayList<>();
        for (String linea : b.toString("UTF-8").split("\n")) {
            linea = linea.replace("\r", "");
            if (!linea.isEmpty()) l.add(linea.split("\t", -1));
        }
        if (code >= 400 && (l.isEmpty() || !F(l.get(0), 0).equals("X"))) throw new Exception("el servidor respondió " + code);
        return l;
    }

    void recibe(int id, boolean det, List<String[]> r, String err) {
        if (id != peticion || det != enDetalle) return;
        cargando = false;
        segundos = 0;
        if (err == null && (r == null || r.isEmpty() || !F(r.get(0), 0).equals(det ? "H" : "D")))
            err = r != null && !r.isEmpty() && F(r.get(0), 0).equals("X") ? F(r.get(0), 1) : "respuesta no válida del servidor";
        if (err != null) { error = err; construye(); calculaTotal(); invalidate(); return; }
        error = null;
        if (det) detalle = r; else jornada = r;
        construye();
        if (det && bajarDp > 0) { desp = d(bajarDp); bajarDp = 0; }
        calculaTotal();
        invalidate();
        if (!det && abrirAlCargar >= 0) {
            int k = abrirAlCargar;
            abrirAlCargar = -1;
            for (Fila f : filas) if (f.tipo == F_PARTIDO && k-- == 0) { abre(f.l); break; }
        }
    }

    // ------------------------------------------------------------------ filas
    int enJuego(int lg) {
        if (jornada == null) return 0;
        boolean actual = false;
        int n = 0;
        for (String[] l : jornada) {
            if (F(l, 0).equals("L")) actual = F(l, 1).equals(CLAVE[lg]);
            else if (actual && F(l, 0).equals("P") && F(l, 2).equals("in")) n++;
        }
        return n;
    }

    String jornadaCampo(int i) {
        return jornada != null && !jornada.isEmpty() && F(jornada.get(0), 0).equals("D") ? F(jornada.get(0), i) : "";
    }

    void construye() {
        filas.clear();
        texto1 = ""; texto2 = "";
        if (enDetalle) {
            if (detalle == null) return;
            colL = LOCAL; colV = VISIT;
            int lado = 0, tabla = -1;
            for (String[] l : detalle) {
                Fila f = new Fila();
                f.l = l;
                switch (F(l, 0)) {
                    case "H":
                        f.tipo = F_MARCADOR; f.alto = d(232);
                        colL = colorHex(F(l, 11), LOCAL); colV = colorHex(F(l, 12), VISIT);
                        break;
                    case "S":
                        f.tipo = F_SECCION; f.alto = d(46);
                        lado = F(l, 3).equals("V") ? 2 : F(l, 3).equals("L") ? 1 : 0;
                        break;
                    case "E":
                        f.tipo = F_EVENTO; f.alto = d(F(l, 4).contains(" (asist. ") ? 60 : 46); break;
                    case "K": f.tipo = F_STAT; f.alto = d(58); break;
                    case "T": f.tipo = F_TCAB; f.alto = d(32); if (tabla < 15) tabla++; break;
                    case "F": f.tipo = F_TFILA; f.alto = d(36); break;
                    case "B": f.tipo = F_TTOTAL; f.alto = d(36); break;
                    case "J": f.tipo = F_JUGADOR; f.alto = d(44); break;
                    case "X": f.tipo = F_TEXTO; f.alto = d(70); break;
                    default: continue;
                }
                f.lado = lado;
                f.tabla = Math.max(0, tabla);
                filas.add(f);
            }
            medirTablas = true;
            return;
        }
        if (jornada == null) return;
        boolean actual = false;
        for (String[] l : jornada) {
            if (F(l, 0).equals("L")) {
                actual = F(l, 1).equals(CLAVE[liga]);
                if (actual && F(l, 3).equals("error")) { texto1 = "No se pudieron cargar los partidos"; texto2 = "Pulsa actualizar para reintentar"; }
            } else if (actual && F(l, 0).equals("P")) {
                Fila f = new Fila();
                f.tipo = F_PARTIDO; f.l = l; f.alto = d(78);
                filas.add(f);
            }
        }
        if (filas.isEmpty() && texto1.isEmpty()) {
            texto1 = "No hay partidos de " + NOMBRE[liga] + " este día";
            texto2 = "Usa las flechas para cambiar de día";
        }
    }

    void calculaTotal() {
        total = 0;
        for (Fila f : filas) total += f.alto;
        float max = Math.max(0, total - altoLista());
        if (desp > max) desp = max;
        if (desp < 0) desp = 0;
    }

    void abre(String[] l) {
        despLista = desp;
        enDetalle = true;
        detLiga = liga;
        detId = F(l, 1);
        detalle = null;
        desp = 0;
        scroller.forceFinished(true);
        construye();
        calculaTotal();
        pide(true);
    }

    void cargaJornada() {
        enDetalle = false;
        jornada = null;
        desp = 0;
        construye();
        calculaTotal();
        pide(false);
    }

    // ------------------------------------------------------------------ dibujo básico
    void rect(Canvas c, float x, float y, float w, float h, int col) {
        if (w <= 0 || h <= 0) return;
        pt.setStyle(Paint.Style.FILL); pt.setColor(col);
        c.drawRect(x, y, x + w, y + h, pt);
    }
    void rrect(Canvas c, float x, float y, float w, float h, float r, int col) {
        if (w <= 0 || h <= 0) return;
        pt.setStyle(Paint.Style.FILL); pt.setColor(col);
        rf.set(x, y, x + w, y + h);
        c.drawRoundRect(rf, r, r, pt);
    }
    void circulo(Canvas c, float cx, float cy, float r, int col) {
        pt.setStyle(Paint.Style.FILL); pt.setColor(col);
        c.drawCircle(cx, cy, r, pt);
    }
    void anillo(Canvas c, float cx, float cy, float r, float t, int col) {
        pt.setStyle(Paint.Style.STROKE); pt.setStrokeWidth(t); pt.setColor(col);
        c.drawCircle(cx, cy, r, pt);
        pt.setStyle(Paint.Style.FILL);
    }
    void linea(Canvas c, float x1, float y1, float x2, float y2, float t, int col) {
        pt.setStyle(Paint.Style.STROKE); pt.setStrokeWidth(t); pt.setStrokeCap(Paint.Cap.ROUND); pt.setColor(col);
        c.drawLine(x1, y1, x2, y2, pt);
        pt.setStyle(Paint.Style.FILL);
    }
    void poli(Canvas c, int col, float... xy) {
        path.reset();
        path.moveTo(xy[0], xy[1]);
        for (int i = 2; i < xy.length; i += 2) path.lineTo(xy[i], xy[i + 1]);
        path.close();
        pt.setStyle(Paint.Style.FILL); pt.setColor(col);
        c.drawPath(path, pt);
    }
    void fuente(float tam, boolean negrita) {
        pt.setTypeface(negrita ? Typeface.DEFAULT_BOLD : Typeface.DEFAULT);
        pt.setTextSize(tam);
    }
    float medir(String s, float tam, boolean negrita) { fuente(tam, negrita); return pt.measureText(s); }
    String recorta(String s, float w) {
        if (pt.measureText(s) <= w) return s;
        int lo = 0, hi = s.length();
        while (lo < hi) {
            int m = (lo + hi + 1) / 2;
            if (pt.measureText(s.substring(0, m).trim() + "…") <= w) lo = m; else hi = m - 1;
        }
        return lo == 0 ? "" : s.substring(0, lo).trim() + "…";
    }
    /** texto en una línea centrado en vertical; al: 0 izquierda, 1 centro, 2 derecha */
    void texto(Canvas c, String s, float x, float y, float w, float h, float tam, boolean negrita, int col, int al) {
        if (s == null || s.isEmpty() || w <= 0) return;
        fuente(tam, negrita);
        String t = recorta(s, w);
        float tw = pt.measureText(t);
        float tx = al == 0 ? x : al == 1 ? x + (w - tw) / 2 : x + w - tw;
        Paint.FontMetrics fm = pt.getFontMetrics();
        pt.setColor(col);
        pt.setStyle(Paint.Style.FILL);
        c.drawText(t, tx, y + h / 2 - (fm.ascent + fm.descent) / 2, pt);
    }

    // ------------------------------------------------------------------ iconos
    void balon(Canvas c, float cx, float cy, float r) {
        int n = rgb(28, 28, 28);
        circulo(c, cx, cy, r, rgb(250, 250, 250));
        float[] p = new float[10];
        for (int i = 0; i < 5; i++) {
            double a = -Math.PI / 2 + i * 2 * Math.PI / 5, b = a + Math.PI / 5;
            p[2 * i] = cx + (float) Math.cos(a) * r * 0.38f;
            p[2 * i + 1] = cy + (float) Math.sin(a) * r * 0.38f;
            linea(c, p[2 * i], p[2 * i + 1], cx + (float) Math.cos(a) * r * 0.95f, cy + (float) Math.sin(a) * r * 0.95f, Math.max(1, r * 0.07f), rgb(90, 90, 90));
            poli(c, n, cx + (float) Math.cos(b - 0.36) * r * 0.98f, cy + (float) Math.sin(b - 0.36) * r * 0.98f,
                    cx + (float) Math.cos(b) * r * 0.72f, cy + (float) Math.sin(b) * r * 0.72f,
                    cx + (float) Math.cos(b + 0.36) * r * 0.98f, cy + (float) Math.sin(b + 0.36) * r * 0.98f);
        }
        poli(c, n, p);
        anillo(c, cx, cy, r, Math.max(1, r * 0.12f), rgb(80, 86, 96));
    }

    void basket(Canvas c, float cx, float cy, float r) {
        int n = rgb(70, 30, 10);
        float t = Math.max(1, r * 0.13f);
        circulo(c, cx, cy, r, rgb(238, 122, 42));
        linea(c, cx, cy - r, cx, cy + r, t, n);
        linea(c, cx - r, cy, cx + r, cy, t, n);
        pt.setStyle(Paint.Style.STROKE); pt.setStrokeWidth(t); pt.setColor(n);
        rf.set(cx - r * 2.15f, cy - r * 0.95f, cx - r * 0.45f, cy + r * 0.95f);
        c.drawArc(rf, -60, 120, false, pt);
        rf.set(cx + r * 0.45f, cy - r * 0.95f, cx + r * 2.15f, cy + r * 0.95f);
        c.drawArc(rf, 120, 120, false, pt);
        pt.setStyle(Paint.Style.FILL);
        anillo(c, cx, cy, r, t, n);
    }

    static final float[] CAM_X = { 30, 8, -2, 14, 24, 24, 76, 76, 86, 102, 92, 70 };
    static final float[] CAM_Y = { 0, 10, 34, 46, 36, 100, 100, 36, 46, 34, 10, 0 };
    void camiseta(Canvas c, float cx, float y, float w, int col, String dorsal) {
        float h = w * 0.9f, x = cx - w / 2;
        int borde = luz(col) < 90 ? rgb(150, 160, 175) : mezcla(col, 0xFF000000, 110);
        path.reset();
        for (int i = 0; i < 12; i++) {
            float px = x + CAM_X[i] * w / 100, py = y + CAM_Y[i] * h / 100;
            if (i == 0) path.moveTo(px, py); else path.lineTo(px, py);
        }
        path.close();
        pt.setStyle(Paint.Style.FILL); pt.setColor(col);
        c.drawPath(path, pt);
        pt.setStyle(Paint.Style.STROKE); pt.setStrokeWidth(Math.max(1.5f, w * 0.05f)); pt.setStrokeJoin(Paint.Join.ROUND); pt.setColor(borde);
        c.drawPath(path, pt);
        pt.setStyle(Paint.Style.FILL);
        rf.set(cx - w * 0.12f, y - h * 0.08f, cx + w * 0.12f, y + h * 0.09f);
        pt.setColor(mezcla(col, 0xFF000000, 150));
        c.drawOval(rf, pt);
        if (dorsal != null && !dorsal.isEmpty())
            texto(c, dorsal, x, y + h * 0.22f, w, h * 0.72f, h * 0.42f, true, luz(col) > 150 ? rgb(20, 20, 20) : BLANCO, 1);
    }

    void tarjeta(Canvas c, float x, float y, float h, int col) {
        float w = h * 0.68f;
        rrect(c, x, y, w, h, h / 8, col);
        rect(c, x + w / 5, y + h / 8, w / 6, h * 0.6f, mezcla(col, BLANCO, 90));
    }

    void flecha(Canvas c, float cx, float cy, float s, boolean arriba, int col) {
        float dd = arriba ? -1 : 1;
        poli(c, col, cx, cy + dd * s / 2, cx - s / 2, cy, cx + s / 2, cy);
        rect(c, cx - s / 6, arriba ? cy : cy - s / 2, s / 3, s / 2, col);
    }

    void cambio(Canvas c, float x, float y, float s) {
        flecha(c, x + s / 4, y + s / 2, s / 2, true, VERDE);
        flecha(c, x + s * 3 / 4, y + s / 2, s / 2, false, ROJA);
    }

    void reloj(Canvas c, float cx, float cy, float r, int col) {
        anillo(c, cx, cy, r, Math.max(1.5f, r / 5), col);
        linea(c, cx, cy, cx, cy - r * 0.6f, Math.max(1.5f, r / 5), col);
        linea(c, cx, cy, cx + r * 0.45f, cy + r / 6, Math.max(1.5f, r / 5), col);
    }

    void stats(Canvas c, float x, float y, float s, int c1, int c2) {
        float w = s / 4;
        rect(c, x, y + s * 0.55f, w, s * 0.45f, c1);
        rect(c, x + s * 0.37f, y, w, s, c2);
        rect(c, x + s * 0.74f, y + s * 0.3f, w, s * 0.7f, c1);
    }

    void calendario(Canvas c, float x, float y, float s) {
        rrect(c, x, y + s / 8, s, s * 7 / 8, s / 8, rgb(225, 230, 240));
        rrect(c, x, y + s / 8, s, s * 0.32f, s / 8, ROJA);
        rect(c, x, y + s * 0.3f, s, s / 8, ROJA);
        rrect(c, x + s / 4, y, s / 8, s / 4, s / 16, GRIS);
        rrect(c, x + s * 5 / 8, y, s / 8, s / 4, s / 16, GRIS);
        rect(c, x + s / 5, y + s * 0.55f, s / 5, s / 6, GRIS2);
        rect(c, x + s * 3 / 5, y + s * 0.55f, s / 5, s / 6, GRIS2);
    }

    void estadio(Canvas c, float x, float y, float s) {
        pt.setColor(rgb(150, 160, 175)); rf.set(x, y + s / 6, x + s, y + s * 5 / 6); c.drawOval(rf, pt);
        pt.setColor(rgb(60, 165, 80)); rf.set(x + s / 6, y + s * 0.3f, x + s * 5 / 6, y + s * 0.7f); c.drawOval(rf, pt);
        linea(c, x + s / 2, y + s * 0.32f, x + s / 2, y + s * 0.68f, 1, BLANCO);
    }

    void gente(Canvas c, float x, float y, float s, int col) {
        int t = mezcla(col, FONDO, 90);
        circulo(c, x + s * 0.2f, y + s * 0.3f, s * 0.15f, t);
        rrect(c, x - s * 0.05f, y + s * 0.5f, s * 0.5f, s * 0.45f, s / 5, t);
        circulo(c, x + s * 0.57f, y + s * 0.22f, s * 0.17f, col);
        rrect(c, x + s * 0.28f, y + s * 0.45f, s * 0.58f, s * 0.55f, s / 5, col);
    }

    void silbato(Canvas c, float x, float y, float s, int col) {
        circulo(c, x + s * 0.3f, y + s * 0.6f, s * 0.3f, col);
        rrect(c, x + s * 0.3f, y + s * 0.3f, s * 0.7f, s * 0.25f, s / 10, col);
        circulo(c, x + s * 0.3f, y + s * 0.6f, s * 0.12f, FONDO);
    }

    void refrescar(Canvas c, float cx, float cy, float r, float t, int col) {
        pt.setStyle(Paint.Style.STROKE); pt.setStrokeWidth(t); pt.setStrokeCap(Paint.Cap.ROUND); pt.setColor(col);
        rf.set(cx - r, cy - r, cx + r, cy + r);
        c.drawArc(rf, 40, 280, false, pt);
        pt.setStyle(Paint.Style.FILL);
        double a = Math.toRadians(320);
        poli(c, col, cx + (float) Math.cos(a) * (r - t * 1.6f), cy + (float) Math.sin(a) * (r - t * 1.6f),
                cx + (float) Math.cos(a) * (r + t * 1.6f), cy + (float) Math.sin(a) * (r + t * 1.6f),
                cx + (float) Math.cos(a + 0.55) * r, cy + (float) Math.sin(a + 0.55) * r);
    }

    void triangulo(Canvas c, float cx, float cy, float s, int dir, int col) {
        switch (dir) {
            case 0: poli(c, col, cx - s / 2, cy, cx + s / 3, cy - s / 2, cx + s / 3, cy + s / 2); break;
            case 1: poli(c, col, cx + s / 2, cy, cx - s / 3, cy - s / 2, cx - s / 3, cy + s / 2); break;
            case 2: poli(c, col, cx, cy - s / 3, cx - s / 2, cy + s / 3, cx + s / 2, cy + s / 3); break;
            default: poli(c, col, cx, cy + s / 3, cx - s / 2, cy - s / 3, cx + s / 2, cy - s / 3); break;
        }
    }

    void vivo(Canvas c, float cx, float cy, float r) {
        circulo(c, cx, cy, r * 2, mezcla(VERDE, FONDO, 170));
        circulo(c, cx, cy, r, VERDE);
    }

    void sinRed(Canvas c, float x, float y, float s, int col) {
        for (int i = 0; i < 4; i++) rect(c, x + i * s / 4, y + s - (i + 1) * s / 4, s / 6, (i + 1) * s / 4, mezcla(col, FONDO, 120));
        linea(c, x, y, x + s, y + s, s / 8, col);
    }

    void evento(Canvas c, String t, float x, float y, float s) {
        switch (t) {
            case "A": tarjeta(c, x + s / 5, y, s, AMARILLA); break;
            case "R": tarjeta(c, x + s / 5, y, s, ROJA); break;
            case "C": cambio(c, x, y, s); break;
            case "M":
                balon(c, x + s / 2, y + s / 2, s / 2);
                linea(c, x, y, x + s, y + s, s / 6, ROJA);
                linea(c, x + s, y, x, y + s, s / 6, ROJA);
                break;
            case "O": balon(c, x + s / 2, y + s / 2, s / 2); anillo(c, x + s / 2, y + s / 2, s / 2, d(2.5f), ROJA); break;
            default: balon(c, x + s / 2, y + s / 2, s / 2); break;
        }
    }

    void iconoLiga(Canvas c, int i, float cx, float cy, float r) { if (i == 5) basket(c, cx, cy, r); else balon(c, cx, cy, r); }

    // ------------------------------------------------------------------ botones
    static final int B_TAB = 1, B_IZQ = 10, B_DER = 11, B_HOY = 12, B_ACT = 13, B_VOLVER = 14;
    final List<float[]> botones = new ArrayList<>();   // x, y, w, h, id
    int botonPulsado = 0, filaPulsada = -1;

    void boton(float x, float y, float w, float h, int id) { botones.add(new float[] { x, y, w, h, id }); }
    int botonEn(float x, float y) {
        for (int i = botones.size() - 1; i >= 0; i--) {
            float[] b = botones.get(i);
            if (x >= b[0] && x < b[0] + b[2] && y >= b[1] && y < b[1] + b[3]) return (int) b[4];
        }
        return 0;
    }
    int fondoBoton(int id, int col) { return botonPulsado == id ? PULSADO : col; }

    // ------------------------------------------------------------------ pintado de filas
    void estado(Canvas c, float x, float y, float w, float h, String est, String det) {
        if (est.equals("in")) {
            rrect(c, x, y, w, h, h / 2, VERDE);
            circulo(c, x + h / 2, y + h / 2, d(3.5f), BLANCO);
            float t = d(13);
            while (t > d(9) && medir(det, t, true) > w - h * 0.8f - d(4)) t -= d(0.5f);
            texto(c, det, x + h * 0.8f, y, w - h * 0.8f - d(4), h, t, true, rgb(10, 30, 15), 1);
        } else if (est.equals("pre")) {
            reloj(c, x + w / 2, y - d(6), d(7), GRIS);
            texto(c, det, x, y + d(4), w, h, d(17), true, BLANCO, 1);
        } else if (est.equals("x")) {
            rrect(c, x, y, w, h, d(6), rgb(70, 25, 25));
            texto(c, det, x + d(2), y, w - d(4), h, d(11), true, rgb(255, 140, 130), 1);
        } else {
            rrect(c, x, y, w, h, d(6), rgb(34, 41, 52));
            texto(c, det.toUpperCase(), x + d(2), y, w - d(4), h, d(11), true, GRIS, 1);
        }
    }

    // P id estado detalle local visitante golesL golesV colorL colorV
    void partido(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        String est = F(l, 2);
        boolean fin = est.equals("post"), vivo = est.equals("in"), pre = est.equals("pre") || est.equals("x");
        double gl = num(F(l, 6)), gv = num(F(l, 7));
        float h = f.alto, ex = d(10), ew = d(76), eh = d(28);
        estado(c, ex, y + (h - eh) / 2, ew, eh, est, F(l, 3));
        rect(c, ex + ew + d(10), y + d(12), d(1), h - d(24), LINEA);
        float x0 = ex + ew + d(22), cam = d(22), sw = d(56);
        for (int k = 0; k < 2; k++) {
            float ly = y + d(10) + k * (h - d(20)) / 2, lh = (h - d(20)) / 2;
            boolean pierde = fin && (k == 0 ? gl < gv : gv < gl);
            camiseta(c, x0 + cam / 2, ly + (lh - cam * 0.9f) / 2, cam, colorHex(F(l, 8 + k), k == 0 ? LOCAL : VISIT), null);
            texto(c, F(l, 4 + k), x0 + cam + d(12), ly, w - x0 - cam - d(12) - sw - d(28), lh, d(16), !pierde, pierde ? GRIS : BLANCO, 0);
            if (!pre) texto(c, F(l, 6 + k), w - sw - d(28), ly, sw, lh, d(19), !pierde, vivo ? VERDE : pierde ? GRIS : BLANCO, 2);
        }
        triangulo(c, w - d(13), y + h / 2, d(9), 1, GRIS2);
        rect(c, 0, y + h - 1, w, 1, LINEA);
    }

    // H local visitante gL gV estado detalle fecha estadio publico arbitro colorL colorV
    void marcador(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        float h = f.alto;
        String est = F(l, 5);
        rect(c, 0, y, w / 2, h, mezcla(CABECERA, colL, 40));
        rect(c, w / 2, y, w - w / 2, h, mezcla(CABECERA, colV, 40));
        rect(c, 0, y, w / 2, d(4), colL);
        rect(c, w / 2, y, w - w / 2, d(4), colV);
        float cam = d(56), lado = w * 0.36f;
        camiseta(c, w * 0.18f, y + d(22), cam, colorHex(F(l, 11), LOCAL), null);
        camiseta(c, w * 0.82f, y + d(22), cam, colorHex(F(l, 12), VISIT), null);
        texto(c, F(l, 1), d(6), y + d(80), lado - d(6), d(26), d(15), true, BLANCO, 1);
        texto(c, F(l, 2), w - lado, y + d(80), lado - d(6), d(26), d(15), true, BLANCO, 1);
        String s = est.equals("pre") || (F(l, 3).isEmpty() && F(l, 4).isEmpty()) ? "vs" : F(l, 3) + " - " + F(l, 4);
        float t = d(40), mw = w - 2 * lado + d(8);
        while (t > d(20) && medir(s, t, true) > mw) t -= d(1);
        texto(c, s, lado - d(4), y + d(18), mw, d(64), t, true, est.equals("in") ? VERDE : BLANCO, 1);
        estado(c, w / 2 - d(64), y + d(110), d(128), d(30), est, F(l, 6));
        // datos con iconos (en varias líneas si no caben)
        float isz = d(16), sep = d(18), lh = d(26), yy = y + d(150);
        List<Integer> fila = new ArrayList<>();
        float ancho = 0;
        for (int i = 0; i <= 4; i++) {
            float iw = i < 4 && !F(l, 7 + i).isEmpty() ? Math.min(w - d(24), isz + d(6) + medir(F(l, 7 + i), d(13), false)) : 0;
            if (i == 4 || (iw > 0 && !fila.isEmpty() && ancho + sep + iw > w - d(24))) {
                float x = (w - ancho) / 2;
                for (int k : fila) {
                    float kw = Math.min(w - d(24), isz + d(6) + medir(F(l, 7 + k), d(13), false));
                    float iy = yy + (lh - isz) / 2;
                    if (k == 0) calendario(c, x, iy, isz);
                    else if (k == 1) estadio(c, x, iy, isz);
                    else if (k == 2) gente(c, x, iy, isz, GRIS);
                    else silbato(c, x, iy, isz, GRIS);
                    texto(c, F(l, 7 + k), x + isz + d(6), yy, kw - isz - d(6), lh, d(13), false, rgb(195, 205, 220), 0);
                    x += kw + sep;
                }
                if (!fila.isEmpty()) yy += lh;
                fila.clear();
                ancho = 0;
            }
            if (iw > 0) { ancho += (fila.isEmpty() ? 0 : sep) + iw; fila.add(i); }
        }
    }

    void seccion(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        float h = f.alto, s = d(24), ix = d(16), iy = y + (h - s) / 2;
        int ac = LIGA_COLOR[detLiga];
        String ic = F(l, 2);
        int ce = f.lado == 2 ? colV : colL;
        rect(c, 0, y, w, h, mezcla(FONDO, ac, 30));
        rect(c, 0, y, d(5), h, ac);
        switch (ic) {
            case "gol": balon(c, ix + s / 2, iy + s / 2, s / 2); break;
            case "tarjeta": tarjeta(c, ix, iy + d(2), s - d(4), AMARILLA); tarjeta(c, ix + s / 2, iy, s - d(4), ROJA); break;
            case "cambio": cambio(c, ix, iy, s); break;
            case "stats": stats(c, ix + d(2), iy + d(2), s - d(4), parecidos(colL, colV) ? LOCAL : visible(colL), visible(colV)); break;
            case "camiseta": camiseta(c, ix + s / 2, iy + d(2), s, ce, null); break;
            case "reloj": reloj(c, ix + s / 2, iy + s / 2, s / 2 - d(1), ac); break;
            case "balon": basket(c, ix + s / 2, iy + s / 2, s / 2); rect(c, ix + s + d(4), iy + d(3), d(4), s - d(6), visible(ce)); break;
            default: circulo(c, ix + s / 2, iy + s / 2, s / 6, ac);
        }
        texto(c, F(l, 1).toUpperCase(), ix + s + d(14), y, w - ix - s - d(24), h, d(14), true, mezcla(ac, BLANCO, 60), 0);
    }

    // E lado icono minuto texto  (la asistencia va en una segunda línea)
    void eventoFila(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        float h = f.alto, s = d(22);
        boolean vis = F(l, 1).equals("V");
        int ce = parecidos(colL, colV) ? (vis ? VISIT : LOCAL) : visible(vis ? colV : colL);
        String t = F(l, 4), sub = "";
        int k = t.indexOf(" (asist. ");
        if (k > 0) { sub = "asist. " + t.substring(k + 9).replace(")", ""); t = t.substring(0, k); }
        float ty = sub.isEmpty() ? y : y + d(6), th = sub.isEmpty() ? h : d(26);
        int ac = LIGA_COLOR[detLiga];
        if (!vis) {
            rect(c, 0, y + d(8), d(4), h - d(16), ce);
            evento(c, F(l, 2), d(14), y + (h - s) / 2, s);
            texto(c, F(l, 3), d(44), y, d(56), h, d(14), true, ac, 0);
            texto(c, t, d(100), ty, w - d(110), th, d(15), false, BLANCO, 0);
            if (!sub.isEmpty()) texto(c, sub, d(100), ty + d(24), w - d(110), d(22), d(12), false, GRIS, 0);
        } else {
            rect(c, w - d(4), y + d(8), d(4), h - d(16), ce);
            evento(c, F(l, 2), w - d(14) - s, y + (h - s) / 2, s);
            texto(c, F(l, 3), w - d(100), y, d(56), h, d(14), true, ac, 2);
            texto(c, t, d(10), ty, w - d(110), th, d(15), false, BLANCO, 2);
            if (!sub.isEmpty()) texto(c, sub, d(10), ty + d(24), w - d(110), d(22), d(12), false, GRIS, 2);
        }
    }

    // K valorLocal etiqueta valorVisitante
    void stat(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        float m = d(16), bw = w - 2 * m, by = y + d(36), bh = d(9);
        double a = num(F(l, 1)), b = num(F(l, 3));
        int cl = visible(colL), cv = visible(colV);
        if (parecidos(colL, colV) || parecidos(cl, cv)) { cl = LOCAL; cv = VISIT; }
        texto(c, F(l, 1), m, y + d(4), d(90), d(30), d(16), true, a > b ? BLANCO : GRIS, 0);
        texto(c, F(l, 2), m + d(80), y + d(4), bw - d(160), d(30), d(13), false, GRIS, 1);
        texto(c, F(l, 3), w - m - d(90), y + d(4), d(90), d(30), d(16), true, b > a ? BLANCO : GRIS, 2);
        rrect(c, m, by, bw, bh, bh / 2, LINEA);
        if (a + b <= 0) return;
        float wa = (float) (bw * a / (a + b));
        if (wa > 0) rrect(c, m, by, wa, bh, bh / 2, cl);
        if (bw - wa - d(3) > 0) rrect(c, m + wa + d(3), by, bw - wa - d(3), bh, bh / 2, cv);
    }

    /** anchos de las columnas de cada tabla; si no caben en vertical se quitan columnas por la derecha */
    void mideTablas(float w) {
        for (float[] fila : anchos) java.util.Arrays.fill(fila, 0);
        java.util.Arrays.fill(columnas, 0);
        for (Fila f : filas) {
            if (f.tipo != F_TCAB && f.tipo != F_TFILA && f.tipo != F_TTOTAL) continue;
            for (int k = 2; k < f.l.length && k < 16; k++) {
                float cw = Math.max(d(34), medir(F(f.l, k), d(14), true) + d(12));
                if (cw > anchos[f.tabla][k]) anchos[f.tabla][k] = cw;
            }
            columnas[f.tabla] = Math.max(columnas[f.tabla], Math.min(16, f.l.length));
        }
        for (int t = 0; t < 16; t++) {
            float sum = 0;
            for (int k = 2; k < columnas[t]; k++) sum += anchos[t][k];
            while (columnas[t] > 3 && sum > w - d(130)) { columnas[t]--; sum -= anchos[t][columnas[t]]; }
        }
        medirTablas = false;
    }

    // T/F/B nombre col1 col2 ...
    void tabla(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        boolean cab = f.tipo == F_TCAB, tot = f.tipo == F_TTOTAL;
        float h = f.alto, x = w - d(8), tam = cab ? d(11) : d(14);
        int col = cab ? GRIS : BLANCO;
        if (cab) rect(c, 0, y, w, h, BARRA);
        if (tot) rect(c, 0, y, w, h, CABECERA);
        for (int k = Math.min(l.length, columnas[f.tabla]) - 1; k >= 2; k--) {
            float aw = anchos[f.tabla][k];
            texto(c, F(l, k), x - aw, y, aw - d(4), h, tam, cab || tot, col, 2);
            x -= aw;
        }
        texto(c, F(l, 1), d(14), y, x - d(18), h, tam, cab || tot, tot ? LIGA_COLOR[detLiga] : col, 0);
    }

    // J dorsal nombre posicion sustituido
    void jugador(Canvas c, Fila f, float y, float w) {
        String[] l = f.l;
        float h = f.alto, cam = d(28);
        camiseta(c, d(14) + cam / 2, y + (h - cam * 0.9f) / 2, cam, f.lado == 2 ? colV : colL, F(l, 1));
        texto(c, F(l, 2), d(54), y, w - d(150), h, d(15), false, BLANCO, 0);
        texto(c, F(l, 3), w - d(70), y, d(58), h, d(12), true, GRIS, 2);
        if (F(l, 4).equals("1")) flecha(c, w - d(90), y + h / 2, d(14), false, ROJA);
    }

    void textoVarias(Canvas c, String s, float y, float w, float h) {
        String[] ls = s.split("\n");
        float lh = d(24), ny = y + (h - ls.length * lh) / 2;
        for (String t : ls) { texto(c, t, d(16), ny, w - d(32), lh, d(14), false, GRIS, 1); ny += lh; }
    }

    void fila(Canvas c, Fila f, int i, float y, float w) {
        rect(c, 0, y, w, f.alto, i == filaPulsada ? PULSADO : (i % 2 == 0 ? FILA1 : FILA2));
        switch (f.tipo) {
            case F_PARTIDO: partido(c, f, y, w); break;
            case F_MARCADOR: marcador(c, f, y, w); break;
            case F_SECCION: seccion(c, f, y, w); break;
            case F_EVENTO: eventoFila(c, f, y, w); break;
            case F_STAT: stat(c, f, y, w); break;
            case F_TCAB: case F_TFILA: case F_TTOTAL: tabla(c, f, y, w); break;
            case F_JUGADOR: jugador(c, f, y, w); break;
            default: textoVarias(c, F(f.l, 1), y, w, f.alto);
        }
    }

    // ------------------------------------------------------------------ pantalla
    @Override
    protected void onSizeChanged(int w, int h, int ow, int oh) { medirTablas = true; calculaTotal(); }

    @Override
    protected void onDraw(Canvas c) {
        float W = getWidth(), H = getHeight();
        float y0 = altoCab(), hl = altoLista();
        botones.clear();
        c.drawColor(FONDO);
        if (medirTablas) mideTablas(W);
        // lista
        c.save();
        c.clipRect(0, y0, W, y0 + hl);
        float y = y0 - desp;
        for (int i = 0; i < filas.size(); i++) {
            Fila f = filas.get(i);
            if (y + f.alto > y0 && y < y0 + hl) fila(c, f, i, y, W);
            y += f.alto;
        }
        if (filas.isEmpty()) {
            String t1 = texto1, t2 = texto2;
            if (cargando) { t1 = enDetalle ? "Cargando partido…" : "Cargando resultados…"; t2 = ""; }
            else if (error != null && t1.isEmpty()) { t1 = "No se pudieron descargar los datos"; t2 = "Comprueba la conexión a internet"; }
            float r = d(34), cy = y0 + hl * 0.35f;
            iconoLiga(c, enDetalle ? detLiga : liga, W / 2, cy, r);
            texto(c, t1, d(12), cy + r + d(16), W - d(24), d(30), d(17), true, BLANCO, 1);
            texto(c, t2, d(12), cy + r + d(46), W - d(24), d(26), d(14), false, GRIS, 1);
        }
        // indicador de desplazamiento
        if (total > hl) {
            float alto = Math.max(d(30), hl * hl / total);
            float pos = (hl - alto) * desp / (total - hl);
            rrect(c, W - d(5), y0 + pos, d(3), alto, d(2), mezcla(LIGA_COLOR[enDetalle ? detLiga : liga], FONDO, 60));
        }
        c.restore();
        cabecera(c, W);
        pie(c, W, H);
    }

    void cabecera(Canvas c, float W) {
        float top = insetArriba, m = d(6), bh = d(44);
        rect(c, 0, 0, W, altoCab(), BARRA);
        // actualizar
        float ax = W - m - bh;
        rrect(c, ax, top + m, bh, bh, d(10), fondoBoton(B_ACT, BOTON));
        refrescar(c, ax + bh / 2, top + m + bh / 2, d(10), d(3), cargando ? LIGA_COLOR[enDetalle ? detLiga : liga] : BLANCO);
        boton(ax - m, 0, bh + 2 * m, top + d(56), B_ACT);
        if (enDetalle) {
            float vw = d(112);
            rrect(c, m, top + m, vw, bh, d(10), fondoBoton(B_VOLVER, BOTON));
            triangulo(c, m + d(20), top + m + bh / 2, d(18), 0, BLANCO);
            texto(c, "Volver", m + d(34), top + m, vw - d(38), bh, d(15), true, BLANCO, 0);
            boton(0, 0, vw + 2 * m, top + d(56), B_VOLVER);
            String s = NOMBRE[detLiga];
            float r = d(12), x0 = vw + 2 * m, x1 = ax - m;
            float tw = Math.min(medir(s, d(18), true), x1 - x0 - 2 * r - d(10));
            float cx = x0 + (x1 - x0 - (tw + 2 * r + d(8))) / 2;
            iconoLiga(c, detLiga, cx + r, top + d(28), r);
            texto(c, s, cx + 2 * r + d(8), top, tw + d(2), d(56), d(18), true, BLANCO, 0);
            rect(c, 0, altoCab() - d(3), W, d(3), LIGA_COLOR[detLiga]);
            return;
        }
        // título
        balon(c, m + d(18), top + d(28), d(14));
        texto(c, "Resultados", m + d(42), top, ax - m - d(46), d(56), d(21), true, BLANCO, 0);
        // fila de la fecha
        float fy = top + d(56), fh = d(44), fl = d(52);
        rrect(c, m, fy, fl, fh, d(10), fondoBoton(B_IZQ, BOTON));
        triangulo(c, m + fl / 2, fy + fh / 2, d(18), 0, BLANCO);
        boton(0, fy - d(2), fl + 2 * m, fh + d(4), B_IZQ);
        rrect(c, W - m - fl, fy, fl, fh, d(10), fondoBoton(B_DER, BOTON));
        triangulo(c, W - m - fl / 2, fy + fh / 2, d(18), 1, BLANCO);
        boton(W - fl - 2 * m, fy - d(2), fl + 2 * m, fh + d(4), B_DER);
        float cx0 = m * 2 + fl, cw = W - 2 * (m * 2 + fl);
        rrect(c, cx0, fy, cw, fh, d(10), fondoBoton(B_HOY, dia == 0 ? BOTON : rgb(50, 44, 30)));
        boton(cx0, fy - d(2), cw, fh + d(4), B_HOY);
        String corto = !jornadaCampo(2).isEmpty() ? jornadaCampo(2) : dia == 0 ? "Hoy" : "…";
        String largo = jornadaCampo(1);
        float wc = medir(corto, d(16), true), wl = largo.isEmpty() ? 0 : medir(largo, d(13), false);
        float isz = d(18), libre = cw - d(24) - isz - d(8) - wc;
        if (wl > libre - d(10)) wl = Math.max(0, libre - d(10));
        float tx = cx0 + (cw - (isz + d(8) + wc + (wl > 0 ? d(10) + wl : 0))) / 2;
        calendario(c, tx, fy + (fh - isz) / 2, isz);
        texto(c, corto, tx + isz + d(8), fy, wc + d(2), fh, d(16), true, dia == 0 ? BLANCO : AMARILLA, 0);
        if (wl > 0) texto(c, largo, tx + isz + d(8) + wc + d(10), fy, wl, fh, d(13), false, GRIS, 0);
        // pestañas de ligas
        float ty = fy + fh + d(6), th = d(44), tw = (W - m) / 6;
        for (int i = 0; i < 6; i++) {
            float x = m + i * tw, w = tw - m;
            boolean sel = i == liga;
            int lc = LIGA_COLOR[i];
            rrect(c, x, ty, w, th, d(10), fondoBoton(B_TAB + i, sel ? mezcla(BOTON, lc, 110) : BOTON));
            rect(c, x + d(8), ty + th - d(4), w - d(16), d(3), sel ? lc : mezcla(BOTON, lc, 90));
            iconoLiga(c, i, x + w / 2, ty + d(14), d(8));
            texto(c, PEST[i], x + d(1), ty + d(22), w - d(2), d(18), d(10), true, sel ? BLANCO : GRIS, 1);
            if (enJuego(i) > 0) vivo(c, x + w - d(9), ty + d(9), d(3.5f));
            boton(x, ty - d(2), tw, th + d(4), B_TAB + i);
        }
    }

    void pie(Canvas c, float W, float H) {
        float y = H - altoPie(), h = d(30), x = d(12), isz = d(14);
        rect(c, 0, y, W, altoPie(), BARRA);
        rect(c, 0, y, W, 1, LINEA);
        if (cargando) {
            refrescar(c, x + isz / 2, y + h / 2, isz / 2, d(2), GRIS);
            texto(c, "Cargando…", x + isz + d(8), y, W / 2, h, d(12), false, GRIS, 0);
        } else if (error != null) {
            sinRed(c, x, y + (h - isz) / 2, isz, ROJA);
            texto(c, "Sin conexión: " + error, x + isz + d(8), y, W - x - isz - d(20), h, d(12), false, rgb(255, 130, 120), 0);
            return;
        }
        int n = 0;
        for (int i = 0; i < 6; i++) n += enJuego(i);
        float xr = W - d(12);
        if (!jornadaCampo(4).isEmpty()) {
            String s = "Actualizado " + jornadaCampo(4);
            float sw = medir(s, d(12), false);
            texto(c, s, xr - sw, y, sw + d(2), h, d(12), false, GRIS2, 0);
            xr -= sw + d(8);
            reloj(c, xr - isz / 2, y + h / 2, isz / 2, GRIS2);
            xr -= isz + d(16);
        }
        if (n > 0 && !cargando) {
            String s = n + (n == 1 ? " en juego" : " en juego");
            float sw = medir(s, d(12), true);
            texto(c, s, xr - sw, y, sw + d(2), h, d(12), true, VERDE, 0);
            vivo(c, xr - sw - d(10), y + h / 2, d(3));
        }
    }

    // ------------------------------------------------------------------ toques
    float x0, y0, desp0;
    boolean arrastre;

    int filaEn(float y) {
        float acc = altoCab() - desp;
        if (y < altoCab() || y > getHeight() - altoPie()) return -1;
        for (int i = 0; i < filas.size(); i++) {
            if (y >= acc && y < acc + filas.get(i).alto) return i;
            acc += filas.get(i).alto;
        }
        return -1;
    }

    void accion(int id) {
        if (id >= B_TAB && id < B_TAB + 6) {
            liga = id - B_TAB; desp = 0; scroller.forceFinished(true); construye(); calculaTotal();
        } else switch (id) {
            case B_IZQ: dia--; cargaJornada(); break;
            case B_DER: dia++; cargaJornada(); break;
            case B_HOY: if (dia != 0) { dia = 0; cargaJornada(); } else pide(false); break;
            case B_ACT: pide(enDetalle); break;
            case B_VOLVER: atras(); break;
        }
        invalidate();
    }

    @Override
    public boolean onTouchEvent(MotionEvent e) {
        float x = e.getX(), y = e.getY();
        if (vt == null) vt = VelocityTracker.obtain();
        vt.addMovement(e);
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                scroller.forceFinished(true);
                x0 = x; y0 = y; desp0 = desp; arrastre = false;
                botonPulsado = botonEn(x, y);
                filaPulsada = -1;
                if (botonPulsado == 0) {
                    int f = filaEn(y);
                    if (f >= 0 && filas.get(f).tipo == F_PARTIDO) filaPulsada = f;
                }
                invalidate();
                return true;
            case MotionEvent.ACTION_MOVE:
                if (botonPulsado != 0) {
                    if (botonEn(x, y) != botonPulsado) { botonPulsado = 0; invalidate(); }
                    return true;
                }
                if (!arrastre && Math.abs(y - y0) > toque) { arrastre = true; filaPulsada = -1; }
                if (arrastre) { desp = desp0 - (y - y0); calculaTotal(); invalidate(); }
                return true;
            case MotionEvent.ACTION_UP: {
                int b = botonPulsado, f = filaPulsada;
                botonPulsado = 0; filaPulsada = -1;
                if (arrastre) {
                    vt.computeCurrentVelocity(1000);
                    float max = Math.max(0, total - altoLista());
                    scroller.fling(0, (int) desp, 0, (int) -vt.getYVelocity(), 0, 0, 0, (int) max);
                } else if (b != 0 && botonEn(x, y) == b) accion(b);
                else if (f >= 0 && filaEn(y) == f && !enDetalle) abre(filas.get(f).l);
                vt.recycle(); vt = null;
                invalidate();
                return true;
            }
            case MotionEvent.ACTION_CANCEL:
                botonPulsado = 0; filaPulsada = -1;
                if (vt != null) { vt.recycle(); vt = null; }
                invalidate();
                return true;
        }
        return true;
    }

    @Override
    public void computeScroll() {
        if (scroller.computeScrollOffset()) {
            desp = scroller.getCurrY();
            calculaTotal();
            postInvalidateOnAnimation();
        }
    }
}
