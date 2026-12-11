/*
 * Resultados CE - Resultados de futbol y NBA en la radio del coche
 * Windows CE 6 / 7 (Win32 nativo, ARM). Tambien compila para Windows de PC.
 *
 * Lee los datos del Worker de Cloudflare (worker/deportes.js), que responde
 * texto plano: una linea por dato, campos separados por tabuladores.
 *
 * Configuracion opcional: "Resultados.ini" junto al .exe:
 *     servidor=http://resultadosce.cocute.workers.dev
 *     refresco=45
 *
 * Compilando con -DPREVIEW (Linux + cairo) genera capturas PNG con el mismo
 * codigo de dibujo:  ./preview 800 480 salida.png lista datos.txt [liga] [desp]
 *                    ./preview 800 480 salida.png detalle datos.txt [liga] [desp]
 *
 * Igual que EstacionCE: solo primitivas GDI que existen en Windows CE
 * (nada de Arc/Pie/GradientFill/MoveToEx) y nada de swprintf.
 */

#include <string.h>
#include <stdlib.h>
#include <math.h>

#ifdef PREVIEW
#include <wchar.h>
#include <stdio.h>
#include <cairo/cairo.h>
typedef wchar_t WCHAR;
typedef unsigned long COLORREF;
#define RGB(r,g,b) ((COLORREF)(((r)&255)|(((g)&255)<<8)|(((b)&255)<<16)))
#define GetRValue(c) ((int)((c)&255))
#define GetGValue(c) ((int)(((c)>>8)&255))
#define GetBValue(c) ((int)(((c)>>16)&255))
#else
#include <windows.h>
#include <wininet.h>
#endif

#define PI 3.14159265358979

/* ======================= colores ======================= */

#define C_FONDO     RGB(13, 17, 23)
#define C_FILA1     RGB(24, 30, 39)
#define C_FILA2     RGB(19, 24, 31)
#define C_PULSADO   RGB(48, 62, 80)
#define C_LINEA     RGB(36, 44, 56)
#define C_BARRA     RGB(8, 11, 15)
#define C_BOTON     RGB(31, 38, 49)
#define C_BLANCO    RGB(245, 248, 255)
#define C_GRIS      RGB(150, 162, 178)
#define C_GRIS2     RGB(95, 106, 122)
#define C_VERDE     RGB(46, 204, 113)
#define C_AMARILLA  RGB(250, 210, 60)
#define C_ROJA      RGB(235, 70, 60)
#define C_LOCAL     RGB(52, 152, 219)
#define C_VISIT     RGB(235, 130, 40)
#define C_CABECERA  RGB(28, 35, 46)

static const WCHAR *LIGA_CLAVE[6] = { L"esp.1", L"esp.2", L"eng.1", L"fra.1", L"ita.1", L"nba" };
static const WCHAR *LIGA_PEST[6]  = { L"LALIGA", L"2\x00AA DIV.", L"PREMIER", L"LIGUE 1", L"SERIE A", L"NBA" };
static const WCHAR *LIGA_NOMBRE[6] = { L"LaLiga", L"Segunda Divisi\x00F3n", L"Premier League", L"Ligue 1", L"Serie A", L"NBA" };
static const COLORREF LIGA_COLOR[6] = { RGB(240, 75, 65), RGB(40, 190, 120), RGB(160, 95, 245),
                                        RGB(215, 225, 45), RGB(45, 135, 250), RGB(255, 140, 30) };

/* ======================= texto UTF-8 y documentos ======================= */

/* UTF-8 -> UTF-16 propio (no depende del sistema) */
static int utf8a16(const char *s, int n, WCHAR *d, int max)
{
    int i = 0, k = 0;
    while (i < n && k < max - 1) {
        unsigned c = (unsigned char)s[i];
        if (c < 0x80) { d[k++] = (WCHAR)c; i++; }
        else if ((c & 0xE0) == 0xC0 && i + 1 < n) { d[k++] = (WCHAR)(((c & 31) << 6) | (s[i+1] & 63)); i += 2; }
        else if ((c & 0xF0) == 0xE0 && i + 2 < n) { d[k++] = (WCHAR)(((c & 15) << 12) | ((s[i+1] & 63) << 6) | (s[i+2] & 63)); i += 3; }
        else if ((c & 0xF8) == 0xF0 && i + 3 < n) { d[k++] = (WCHAR)'?'; i += 4; }
        else i++;
    }
    d[k] = 0;
    return k;
}

#define MAXCAMPOS 16
typedef struct { int n; WCHAR *c[MAXCAMPOS]; } LIN;
typedef struct { WCHAR *buf; int nl; LIN *l; } DOC;

static void doc_free(DOC *d)
{
    if (!d) return;
    free(d->buf); free(d->l); free(d);
}

static DOC *doc_parse(const char *s, int n)
{
    DOC *d = (DOC *)malloc(sizeof(DOC));
    int len, i, lineas = 1;
    WCHAR *p;
    if (!d) return NULL;
    d->buf = (WCHAR *)malloc((n + 2) * sizeof(WCHAR));
    if (!d->buf) { free(d); return NULL; }
    len = utf8a16(s, n, d->buf, n + 1);
    for (i = 0; i < len; i++) if (d->buf[i] == L'\n') lineas++;
    d->l = (LIN *)malloc(lineas * sizeof(LIN));
    if (!d->l) { free(d->buf); free(d); return NULL; }
    d->nl = 0;
    p = d->buf;
    while (*p) {
        WCHAR *fin = p;
        LIN *l;
        while (*fin && *fin != L'\n') fin++;
        if (*fin) *fin++ = 0;
        if (fin > p + 1 && fin[-2] == L'\r') fin[-2] = 0;
        if (*p) {
            l = &d->l[d->nl++];
            l->n = 0;
            l->c[l->n++] = p;
            while (*p) {
                if (*p == L'\t') { *p = 0; if (l->n < MAXCAMPOS) l->c[l->n++] = p + 1; }
                p++;
            }
        }
        p = fin;
    }
    return d;
}

static const WCHAR *F(const LIN *l, int i) { return (l && i < l->n) ? l->c[i] : L""; }
static int es(const LIN *l, const WCHAR *t) { return wcscmp(F(l, 0), t) == 0; }

/* numero al principio de un texto ("45.3%" -> 45.3) */
static double wnum(const WCHAR *s)
{
    double v = 0, div = 0;
    while (*s && !(*s >= L'0' && *s <= L'9')) s++;
    for (; *s; s++) {
        if (*s >= L'0' && *s <= L'9') { v = v * 10 + (*s - L'0'); if (div) div *= 10; }
        else if ((*s == L'.' || *s == L',') && !div) div = 1;
        else break;
    }
    return div > 1 ? v / div : v;
}

static void catInt(WCHAR *d, int v)
{
    WCHAR t[16]; int i = 0, neg = v < 0;
    if (neg) v = -v;
    do { t[i++] = (WCHAR)(L'0' + v % 10); v /= 10; } while (v);
    if (neg) t[i++] = L'-';
    d += wcslen(d);
    while (i) *d++ = t[--i];
    *d = 0;
}

/* mayusculas (ASCII y letras latinas acentuadas) */
static void mayus(WCHAR *s)
{
    for (; *s; s++) {
        if (*s >= L'a' && *s <= L'z') *s -= 32;
        else if (*s >= 0xE0 && *s <= 0xFE && *s != 0xF7) *s -= 32;
    }
}

static int hexv(WCHAR c)
{
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}
/* "e30613" -> color; si no es valido, el color por defecto */
static COLORREF colorHex(const WCHAR *s, COLORREF def)
{
    int i, v[6];
    if (wcslen(s) != 6) return def;
    for (i = 0; i < 6; i++) if ((v[i] = hexv(s[i])) < 0) return def;
    return RGB(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5]);
}

/* ======================= capa de dibujo ======================= */

#ifdef PREVIEW
static cairo_t *cr;
static void col(COLORREF c)
{ cairo_set_source_rgb(cr, GetRValue(c)/255.0, GetGValue(c)/255.0, GetBValue(c)/255.0); }
static void d_rect(int x, int y, int w, int h, COLORREF c)
{ if (w <= 0 || h <= 0) return; cairo_new_path(cr); col(c); cairo_rectangle(cr, x, y, w, h); cairo_fill(cr); }
static void d_rrect(int x, int y, int w, int h, int r, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1) { d_rect(x, y, w, h, c); return; }
    cairo_new_path(cr); col(c); cairo_new_sub_path(cr);
    cairo_arc(cr, x+w-r, y+r, r, -PI/2, 0);   cairo_arc(cr, x+w-r, y+h-r, r, 0, PI/2);
    cairo_arc(cr, x+r, y+h-r, r, PI/2, PI);   cairo_arc(cr, x+r, y+r, r, PI, 3*PI/2);
    cairo_close_path(cr); cairo_fill(cr);
}
static void d_ellipse(int x, int y, int w, int h, COLORREF c)
{
    if (w <= 0 || h <= 0) return;
    cairo_new_path(cr); col(c); cairo_save(cr); cairo_translate(cr, x + w/2.0, y + h/2.0);
    cairo_scale(cr, w/2.0, h/2.0); cairo_arc(cr, 0, 0, 1, 0, 2*PI); cairo_restore(cr); cairo_fill(cr);
}
static void d_ring(int cx, int cy, int r, int t, COLORREF c)
{ cairo_new_path(cr); col(c); cairo_set_line_width(cr, t); cairo_arc(cr, cx, cy, r, 0, 2*PI); cairo_stroke(cr); }
static void d_poly(const int *px, const int *py, int n, COLORREF c)
{
    int i; cairo_new_path(cr); col(c); cairo_move_to(cr, px[0], py[0]);
    for (i = 1; i < n; i++) cairo_line_to(cr, px[i], py[i]);
    cairo_close_path(cr); cairo_fill(cr);
}
static void d_line(int x1, int y1, int x2, int y2, int t, COLORREF c)
{
    col(c); cairo_set_line_width(cr, t); cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, x1, y1); cairo_line_to(cr, x2, y2); cairo_stroke(cr);
}
static void w2u(const WCHAR *w, char *o, int max)
{
    char *fin = o + max - 4;
    while (*w && o < fin) { unsigned c = (unsigned)*w++;
        if (c < 0x80) *o++ = (char)c;
        else if (c < 0x800) { *o++ = (char)(0xC0|(c>>6)); *o++ = (char)(0x80|(c&63)); }
        else { *o++ = (char)(0xE0|(c>>12)); *o++ = (char)(0x80|((c>>6)&63)); *o++ = (char)(0x80|(c&63)); } }
    *o = 0;
}
static void fuente(int alto, int negrita)
{
    cairo_select_font_face(cr, "DejaVu Sans", CAIRO_FONT_SLANT_NORMAL,
                           negrita ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, alto);
}
static int d_medir(const WCHAR *s, int alto, int negrita)
{
    char u[1024]; cairo_text_extents_t e;
    w2u(s, u, sizeof(u)); fuente(alto, negrita);
    cairo_text_extents(cr, u, &e);
    return (int)(e.x_advance + 0.5);
}
static void d_text1(int x, int y, int w, int h, const WCHAR *s, int alto, int negrita, COLORREF c, int al)
{
    char u[1024]; cairo_text_extents_t e; cairo_font_extents_t fe; double tx;
    w2u(s, u, sizeof(u)); fuente(alto, negrita);
    cairo_text_extents(cr, u, &e); cairo_font_extents(cr, &fe);
    tx = al == 0 ? x : al == 1 ? x + (w - e.x_advance)/2 : x + w - e.x_advance;
    col(c); cairo_move_to(cr, tx, y + h/2.0 + (fe.ascent - fe.descent)/2);
    cairo_show_text(cr, u);
}
#else
static HDC g_dc;
static void d_rect(int x, int y, int w, int h, COLORREF c)
{
    RECT r; HBRUSH b;
    if (w <= 0 || h <= 0) return;
    b = CreateSolidBrush(c);
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    FillRect(g_dc, &r, b); DeleteObject(b);
}
static void selFill(COLORREF c, HBRUSH *b, HGDIOBJ *ob, HGDIOBJ *op)
{
    *b = CreateSolidBrush(c);
    *ob = SelectObject(g_dc, *b);
    *op = SelectObject(g_dc, GetStockObject(NULL_PEN));
}
static void unselFill(HBRUSH b, HGDIOBJ ob, HGDIOBJ op)
{ SelectObject(g_dc, ob); SelectObject(g_dc, op); DeleteObject(b); }
static void d_rrect(int x, int y, int w, int h, int r, COLORREF c)
{
    HBRUSH b; HGDIOBJ ob, op;
    if (w <= 0 || h <= 0) return;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    if (r < 1) { d_rect(x, y, w, h, c); return; }
    selFill(c, &b, &ob, &op); RoundRect(g_dc, x, y, x+w+1, y+h+1, 2*r, 2*r); unselFill(b, ob, op);
}
static void d_ellipse(int x, int y, int w, int h, COLORREF c)
{
    HBRUSH b; HGDIOBJ ob, op;
    if (w <= 0 || h <= 0) return;
    selFill(c, &b, &ob, &op); Ellipse(g_dc, x, y, x+w+1, y+h+1); unselFill(b, ob, op);
}
static void d_poly(const int *px, const int *py, int n, COLORREF c)
{
    POINT p[64]; int i; HBRUSH b; HGDIOBJ ob, op;
    for (i = 0; i < n && i < 64; i++) { p[i].x = px[i]; p[i].y = py[i]; }
    selFill(c, &b, &ob, &op); Polygon(g_dc, p, i); unselFill(b, ob, op);
}
static void d_ring(int cx, int cy, int r, int t, COLORREF c)
{
    HPEN p = CreatePen(PS_SOLID, t, c);
    HGDIOBJ op = SelectObject(g_dc, p), ob = SelectObject(g_dc, GetStockObject(NULL_BRUSH));
    Ellipse(g_dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(g_dc, op); SelectObject(g_dc, ob); DeleteObject(p);
}
static void d_line(int x1, int y1, int x2, int y2, int t, COLORREF c)
{
    POINT p[2]; HPEN pen = CreatePen(PS_SOLID, t, c); HGDIOBJ op = SelectObject(g_dc, pen);
    p[0].x = x1; p[0].y = y1; p[1].x = x2; p[1].y = y2;
    Polyline(g_dc, p, 2);
    SelectObject(g_dc, op); DeleteObject(pen);
}
/* cache de fuentes: crear una fuente en cada texto es lento en la radio */
static struct { int alto, negrita; HFONT f; } g_fuentes[24];
static int g_nfuentes = 0;
static HFONT fuente(int alto, int negrita)
{
    int i;
    LOGFONTW lf;
    for (i = 0; i < g_nfuentes; i++)
        if (g_fuentes[i].alto == alto && g_fuentes[i].negrita == negrita) return g_fuentes[i].f;
    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -alto; lf.lfWeight = negrita ? FW_BOLD : FW_NORMAL;
    lf.lfQuality = ANTIALIASED_QUALITY; wcscpy(lf.lfFaceName, L"Tahoma");
    if (g_nfuentes == 24) { DeleteObject(g_fuentes[0].f); memmove(g_fuentes, g_fuentes + 1, sizeof(g_fuentes[0]) * 23); g_nfuentes--; }
    g_fuentes[g_nfuentes].alto = alto; g_fuentes[g_nfuentes].negrita = negrita;
    g_fuentes[g_nfuentes].f = CreateFontIndirectW(&lf);
    return g_fuentes[g_nfuentes++].f;
}
static int d_medir(const WCHAR *s, int alto, int negrita)
{
    SIZE sz; HGDIOBJ of = SelectObject(g_dc, fuente(alto, negrita));
    sz.cx = 0;
    GetTextExtentPoint32W(g_dc, s, (int)wcslen(s), &sz);
    SelectObject(g_dc, of);
    return sz.cx;
}
static void d_text1(int x, int y, int w, int h, const WCHAR *s, int alto, int negrita, COLORREF c, int al)
{
    RECT r; HGDIOBJ of = SelectObject(g_dc, fuente(alto, negrita));
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    SetTextColor(g_dc, c); SetBkMode(g_dc, TRANSPARENT);
    DrawTextW(g_dc, s, -1, &r, (al == 0 ? DT_LEFT : al == 1 ? DT_CENTER : DT_RIGHT) |
              DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    SelectObject(g_dc, of);
}
#endif

/* texto en una linea; si no cabe se recorta con "..."  (al: 0 izq, 1 centro, 2 dcha) */
static void d_text(int x, int y, int w, int h, const WCHAR *s, int alto, int negrita, COLORREF c, int al)
{
    WCHAR t[200];
    int n = (int)wcslen(s), lo, hi;
    if (w <= 0 || !*s) return;
    if (n > 190) n = 190;
    wcsncpy(t, s, n); t[n] = 0;
    if (d_medir(t, alto, negrita) > w) {
        lo = 0; hi = n;
        while (lo < hi) {
            int m = (lo + hi + 1) / 2;
            wcsncpy(t, s, m); t[m] = 0; wcscat(t, L"...");
            if (d_medir(t, alto, negrita) <= w) lo = m; else hi = m - 1;
        }
        while (lo > 0 && s[lo - 1] == L' ') lo--;
        wcsncpy(t, s, lo); t[lo] = 0; wcscat(t, L"...");
        if (lo == 0) return;
    }
    d_text1(x, y, w, h, t, alto, negrita, c, al);
}

static COLORREF mezcla(COLORREF a, COLORREF b, int t /*0..255*/)
{
    return RGB(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t / 255,
               GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t / 255,
               GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t / 255);
}
static int luz(COLORREF c) { return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000; }
/* color que se vea sobre fondo oscuro */
static COLORREF visible(COLORREF c) { return luz(c) < 50 ? mezcla(c, C_BLANCO, 110) : c; }
static int parecidos(COLORREF a, COLORREF b)
{
    return abs(GetRValue(a) - GetRValue(b)) + abs(GetGValue(a) - GetGValue(b)) + abs(GetBValue(a) - GetBValue(b)) < 120;
}

static void d_grad(int x, int y, int w, int h, COLORREF c1, COLORREF c2)
{
    int i, paso = 3;
    for (i = 0; i < h; i += paso)
        d_rect(x, y + i, w, (i + paso > h) ? h - i : paso, mezcla(c1, c2, i * 255 / (h ? h : 1)));
}

/* ======================= iconos (dibujados por codigo) ======================= */

static void ico_balon(int cx, int cy, int r)
{
    int px[5], py[5], qx[3], qy[3], i;
    COLORREF n = RGB(28, 28, 28);
    d_ellipse(cx - r, cy - r, 2 * r, 2 * r, RGB(250, 250, 250));
    for (i = 0; i < 5; i++) {
        double a = -PI / 2 + i * 2 * PI / 5, b = a + PI / 5;
        px[i] = cx + (int)(cos(a) * r * 0.40); py[i] = cy + (int)(sin(a) * r * 0.40);
        d_line(px[i], py[i], cx + (int)(cos(a) * r * 0.95), cy + (int)(sin(a) * r * 0.95), r / 12 + 1, RGB(90, 90, 90));
        /* parches del borde */
        qx[0] = cx + (int)(cos(b - 0.36) * r * 0.97); qy[0] = cy + (int)(sin(b - 0.36) * r * 0.97);
        qx[1] = cx + (int)(cos(b) * r * 0.70);        qy[1] = cy + (int)(sin(b) * r * 0.70);
        qx[2] = cx + (int)(cos(b + 0.36) * r * 0.97); qy[2] = cy + (int)(sin(b + 0.36) * r * 0.97);
        d_poly(qx, qy, 3, n);
    }
    d_poly(px, py, 5, n);
    d_ring(cx, cy, r, r / 8 + 1, RGB(80, 86, 96));
}

static void ico_basket(int cx, int cy, int r)
{
    int i, t = r / 7 + 1;
    COLORREF n = RGB(70, 30, 10);
    d_ellipse(cx - r, cy - r, 2 * r, 2 * r, RGB(238, 122, 42));
    d_line(cx, cy - r + 1, cx, cy + r - 1, t, n);
    d_line(cx - r + 1, cy, cx + r - 1, cy, t, n);
    for (i = -4; i < 4; i++) {   /* dos curvas */
        double a1 = i * PI / 10, a2 = (i + 1) * PI / 10;
        d_line(cx - r * 13 / 10 + (int)(cos(a1) * r * 0.85), cy + (int)(sin(a1) * r * 0.95),
               cx - r * 13 / 10 + (int)(cos(a2) * r * 0.85), cy + (int)(sin(a2) * r * 0.95), t, n);
        d_line(cx + r * 13 / 10 - (int)(cos(a1) * r * 0.85), cy + (int)(sin(a1) * r * 0.95),
               cx + r * 13 / 10 - (int)(cos(a2) * r * 0.85), cy + (int)(sin(a2) * r * 0.95), t, n);
    }
    d_ring(cx, cy, r, t, n);
}

/* camiseta con el color del equipo; dorsal opcional */
static void ico_camiseta(int cx, int y, int w, COLORREF c, const WCHAR *dorsal)
{
    static const int X[12] = { 30, 8, -2, 14, 24, 24, 76, 76, 86, 102, 92, 70 };
    static const int Y[12] = { 0, 10, 34, 46, 36, 100, 100, 36, 46, 34, 10, 0 };
    int px[12], py[12], qx[12], qy[12], i, h = w * 90 / 100, x = cx - w / 2;
    COLORREF borde = luz(c) < 90 ? RGB(150, 160, 175) : mezcla(c, RGB(0, 0, 0), 110);
    for (i = 0; i < 12; i++) {
        px[i] = x + X[i] * w / 100; py[i] = y + Y[i] * h / 100;
        qx[i] = px[i] + (X[i] < 50 ? -1 : 1) * (w / 22 + 1);
        qy[i] = py[i] + (Y[i] < 50 ? -1 : 1) * (w / 22 + 1);
    }
    d_poly(qx, qy, 12, borde);
    d_poly(px, py, 12, c);
    d_ellipse(cx - w * 13 / 100, y - h * 9 / 100, w * 26 / 100, h * 20 / 100, borde);
    d_ellipse(cx - w * 10 / 100, y - h * 8 / 100, w * 20 / 100, h * 15 / 100, mezcla(c, RGB(0, 0, 0), 150));
    if (dorsal && *dorsal)
        d_text1(x, y + h * 25 / 100, w, h * 70 / 100, dorsal, h * 42 / 100, 1,
                luz(c) > 150 ? RGB(20, 20, 20) : C_BLANCO, 1);
}

static void ico_tarjeta(int x, int y, int h, COLORREF c)
{
    int w = h * 68 / 100;
    d_rrect(x, y, w, h, h / 8, c);
    d_rect(x + w / 5, y + h / 8, w / 6, h * 6 / 10, mezcla(c, C_BLANCO, 90));
}

static void ico_flecha(int cx, int cy, int s, int arriba, COLORREF c)
{
    int px[3], py[3], d = arriba ? -1 : 1;
    px[0] = cx; py[0] = cy + d * s / 2;
    px[1] = cx - s / 2; py[1] = cy;
    px[2] = cx + s / 2; py[2] = cy;
    d_poly(px, py, 3, c);
    d_rect(cx - s / 6, arriba ? cy : cy - s / 2, s / 3 + 1, s / 2, c);
}

static void ico_cambio(int x, int y, int s)
{
    ico_flecha(x + s / 4, y + s / 2, s / 2, 1, C_VERDE);
    ico_flecha(x + s * 3 / 4, y + s / 2, s / 2, 0, C_ROJA);
}

static void ico_reloj(int cx, int cy, int r, COLORREF c)
{
    d_ring(cx, cy, r, r / 5 + 1, c);
    d_line(cx, cy, cx, cy - r * 6 / 10, r / 5 + 1, c);
    d_line(cx, cy, cx + r * 45 / 100, cy + r / 6, r / 5 + 1, c);
}

static void ico_stats(int x, int y, int s, COLORREF c1, COLORREF c2)
{
    int w = s / 4;
    d_rect(x, y + s * 55 / 100, w, s * 45 / 100, c1);
    d_rect(x + s * 37 / 100, y, w, s, c2);
    d_rect(x + s * 74 / 100, y + s * 30 / 100, w, s * 70 / 100, c1);
}

static void ico_calendario(int x, int y, int s)
{
    d_rrect(x, y + s / 8, s, s * 7 / 8, s / 8, RGB(225, 230, 240));
    d_rrect(x, y + s / 8, s, s * 3 / 10, s / 8, C_ROJA);
    d_rect(x, y + s * 3 / 10, s, s / 8, C_ROJA);
    d_rect(x + s / 4, y, s / 8 + 1, s / 4, C_GRIS);
    d_rect(x + s * 5 / 8, y, s / 8 + 1, s / 4, C_GRIS);
    d_rect(x + s / 5, y + s * 55 / 100, s / 5, s / 6, C_GRIS2);
    d_rect(x + s * 3 / 5, y + s * 55 / 100, s / 5, s / 6, C_GRIS2);
}

static void ico_estadio(int x, int y, int s)
{
    d_ellipse(x, y + s / 6, s, s * 2 / 3, RGB(150, 160, 175));
    d_ellipse(x + s / 6, y + s * 3 / 10, s * 2 / 3, s * 2 / 5, RGB(60, 165, 80));
    d_line(x + s / 2, y + s * 3 / 10 + 1, x + s / 2, y + s * 7 / 10 - 1, 1, C_BLANCO);
}

static void ico_gente(int x, int y, int s, COLORREF c)
{
    d_ellipse(x + s * 5 / 100, y + s * 15 / 100, s * 30 / 100, s * 30 / 100, mezcla(c, C_FONDO, 90));
    d_rrect(x - s * 5 / 100, y + s * 50 / 100, s * 50 / 100, s * 45 / 100, s / 5, mezcla(c, C_FONDO, 90));
    d_ellipse(x + s * 40 / 100, y + s * 5 / 100, s * 34 / 100, s * 34 / 100, c);
    d_rrect(x + s * 28 / 100, y + s * 45 / 100, s * 58 / 100, s * 55 / 100, s / 5, c);
}

static void ico_silbato(int x, int y, int s, COLORREF c)
{
    d_ellipse(x, y + s * 30 / 100, s * 60 / 100, s * 60 / 100, c);
    d_rrect(x + s * 30 / 100, y + s * 30 / 100, s * 70 / 100, s * 25 / 100, s / 10, c);
    d_ellipse(x + s * 18 / 100, y + s * 48 / 100, s * 24 / 100, s * 24 / 100, C_FONDO);
}

static void ico_refrescar(int cx, int cy, int r, int t, COLORREF c)
{
    int i, px[3], py[3];
    double a = 0;
    for (i = 0; i < 9; i++) {
        double a1 = (40 + i * 32) * PI / 180, a2 = (40 + (i + 1) * 32) * PI / 180;
        if (i == 8) a2 = 320 * PI / 180;
        d_line(cx + (int)(cos(a1) * r), cy + (int)(sin(a1) * r), cx + (int)(cos(a2) * r), cy + (int)(sin(a2) * r), t, c);
        a = a2;
    }
    px[0] = cx + (int)(cos(a) * (r - t * 1.6)); py[0] = cy + (int)(sin(a) * (r - t * 1.6));
    px[1] = cx + (int)(cos(a) * (r + t * 1.6)); py[1] = cy + (int)(sin(a) * (r + t * 1.6));
    px[2] = cx + (int)(cos(a + 0.55) * r);      py[2] = cy + (int)(sin(a + 0.55) * r);
    d_poly(px, py, 3, c);
}

static void ico_triangulo(int cx, int cy, int s, int dir, COLORREF c) /* dir: 0 izq 1 der 2 arriba 3 abajo */
{
    int px[3], py[3];
    switch (dir) {
    case 0: px[0] = cx - s / 2; py[0] = cy; px[1] = cx + s / 3; py[1] = cy - s / 2; px[2] = cx + s / 3; py[2] = cy + s / 2; break;
    case 1: px[0] = cx + s / 2; py[0] = cy; px[1] = cx - s / 3; py[1] = cy - s / 2; px[2] = cx - s / 3; py[2] = cy + s / 2; break;
    case 2: px[0] = cx; py[0] = cy - s / 3; px[1] = cx - s / 2; py[1] = cy + s / 3; px[2] = cx + s / 2; py[2] = cy + s / 3; break;
    default: px[0] = cx; py[0] = cy + s / 3; px[1] = cx - s / 2; py[1] = cy - s / 3; px[2] = cx + s / 2; py[2] = cy - s / 3; break;
    }
    d_poly(px, py, 3, c);
}

static void ico_vivo(int cx, int cy, int r)
{
    d_ellipse(cx - r * 2, cy - r * 2, r * 4, r * 4, mezcla(C_VERDE, C_FONDO, 170));
    d_ellipse(cx - r, cy - r, r * 2, r * 2, C_VERDE);
}

static void ico_sinred(int x, int y, int s, COLORREF c)
{
    int i;
    for (i = 0; i < 4; i++) d_rect(x + i * s / 4, y + s - (i + 1) * s / 4, s / 6 + 1, (i + 1) * s / 4, mezcla(c, C_FONDO, 120));
    d_line(x, y, x + s, y + s, s / 8 + 1, c);
}

/* penalti fallado */
static void ico_fallo(int cx, int cy, int r)
{
    ico_balon(cx, cy, r);
    d_line(cx - r, cy - r, cx + r, cy + r, r / 3 + 1, C_ROJA);
    d_line(cx + r, cy - r, cx - r, cy + r, r / 3 + 1, C_ROJA);
}

/* icono de cada evento del partido */
static void ico_evento(const WCHAR *t, int x, int y, int s)
{
    switch (t[0]) {
    case L'A': ico_tarjeta(x + s / 5, y, s, C_AMARILLA); break;
    case L'R': ico_tarjeta(x + s / 5, y, s, C_ROJA); break;
    case L'C': ico_cambio(x, y, s); break;
    case L'M': ico_fallo(x + s / 2, y + s / 2, s / 2 - 1); break;
    case L'O': ico_balon(x + s / 2, y + s / 2, s / 2); d_ring(x + s / 2, y + s / 2, s / 2, 3, C_ROJA); break;
    default:   ico_balon(x + s / 2, y + s / 2, s / 2); break;
    }
}

static void ico_liga(int i, int cx, int cy, int r)
{
    if (i == 5) ico_basket(cx, cy, r); else ico_balon(cx, cy, r);
}

/* ======================= estado de la aplicacion ======================= */

static int g_W = 800, g_H = 480;
static int g_esc = 100;                 /* escala en % respecto a 800x480 */
#define S(v) ((v) * g_esc / 100)

static DOC  *g_jornada = NULL;          /* /deportes */
static DOC  *g_detalle = NULL;          /* /deportes/partido */
static int   g_liga = 0, g_dia = 0;
static int   g_enDetalle = 0, g_detLiga = 0;
static WCHAR g_detId[24];
static int   g_cargando = 0;
static WCHAR g_error[160];
static int   g_desp = 0, g_despLista = 0, g_total = 0;
static int   g_pulsada = -1;

/* ---- filas de la lista (se construyen a partir del documento) ---- */
enum { F_PARTIDO, F_MARCADOR, F_SECCION, F_EVENTO, F_STAT, F_TCAB, F_TFILA, F_TTOTAL, F_JUGADOR, F_TEXTO };
typedef struct { int tipo, alto, tabla, lado; LIN *l; } FILA;
#define MAXFILAS 500
static FILA g_filas[MAXFILAS];
static int  g_nfilas = 0;
static WCHAR g_texto1[200], g_texto2[200];   /* mensajes sin datos */

/* anchos de columna de las tablas */
#define MAXTABLAS 12
static int g_anchos[MAXTABLAS][MAXCAMPOS];
static int g_ntablas = 0, g_medirTablas = 0;

static COLORREF g_colL = C_LOCAL, g_colV = C_VISIT;

static void ponMensaje(const WCHAR *a, const WCHAR *b)
{
    wcsncpy(g_texto1, a, 199); g_texto1[199] = 0;
    wcsncpy(g_texto2, b ? b : L"", 199); g_texto2[199] = 0;
}

static int altoLista(void) { return g_H - S(64) - S(30); }

static void construyeLista(void)
{
    int i, actual = 0, lado = 0;
    const WCHAR *clave = LIGA_CLAVE[g_liga];
    g_nfilas = 0; g_ntablas = 0;
    g_texto1[0] = g_texto2[0] = 0;
    if (g_enDetalle) {
        if (!g_detalle) return;
        g_colL = C_LOCAL; g_colV = C_VISIT;
        for (i = 0; i < g_detalle->nl && g_nfilas < MAXFILAS; i++) {
            LIN *l = &g_detalle->l[i];
            FILA *f = &g_filas[g_nfilas];
            int t = -1, alto = 0;
            const WCHAR *k = F(l, 0);
            if (!wcscmp(k, L"H")) {
                t = F_MARCADOR; alto = S(178);
                g_colL = colorHex(F(l, 11), C_LOCAL);
                g_colV = colorHex(F(l, 12), C_VISIT);
            }
            else if (!wcscmp(k, L"S")) { t = F_SECCION; alto = S(44); lado = !wcscmp(F(l, 3), L"V") ? 2 : !wcscmp(F(l, 3), L"L") ? 1 : 0; }
            else if (!wcscmp(k, L"E")) { t = F_EVENTO; alto = S(44); }
            else if (!wcscmp(k, L"K")) { t = F_STAT; alto = S(56); }
            else if (!wcscmp(k, L"T")) { t = F_TCAB; alto = S(32); if (g_ntablas < MAXTABLAS) g_ntablas++; }
            else if (!wcscmp(k, L"F")) { t = F_TFILA; alto = S(34); }
            else if (!wcscmp(k, L"B")) { t = F_TTOTAL; alto = S(34); }
            else if (!wcscmp(k, L"J")) { t = F_JUGADOR; alto = S(40); }
            else if (!wcscmp(k, L"X")) { t = F_TEXTO; alto = S(60); }
            if (t < 0) continue;
            f->tipo = t; f->alto = alto; f->l = l; f->lado = lado;
            f->tabla = g_ntablas > 0 ? g_ntablas - 1 : 0;
            g_nfilas++;
        }
        g_medirTablas = 1;
        return;
    }
    if (!g_jornada) return;
    for (i = 0; i < g_jornada->nl; i++) {
        LIN *l = &g_jornada->l[i];
        if (es(l, L"L")) {
            actual = !wcscmp(F(l, 1), clave);
            if (actual && !wcscmp(F(l, 3), L"error"))
                ponMensaje(L"No se pudieron cargar los partidos", L"Pulsa el bot\x00F3n de actualizar para reintentar");
        }
        else if (es(l, L"P") && actual && g_nfilas < MAXFILAS) {
            FILA *f = &g_filas[g_nfilas++];
            f->tipo = F_PARTIDO; f->l = l; f->lado = 0; f->tabla = 0;
            f->alto = altoLista() / 6 > S(62) ? altoLista() / 6 : S(62);
        }
    }
    if (!g_nfilas && !g_texto1[0]) {
        WCHAR s[120];
        wcscpy(s, L"No hay partidos de "); wcscat(s, LIGA_NOMBRE[g_liga]); wcscat(s, L" este d\x00ED" L"a");
        ponMensaje(s, L"Usa las flechas de arriba para cambiar de d\x00ED" L"a");
    }
}

static void calculaTotal(void)
{
    int i, max;
    g_total = 0;
    for (i = 0; i < g_nfilas; i++) g_total += g_filas[i].alto;
    max = g_total - altoLista();
    if (g_desp > max) g_desp = max;
    if (g_desp < 0) g_desp = 0;
}

/* datos de la jornada */
static int enJuego(int liga)
{
    int i, actual = 0, n = 0;
    if (!g_jornada) return 0;
    for (i = 0; i < g_jornada->nl; i++) {
        LIN *l = &g_jornada->l[i];
        if (es(l, L"L")) actual = !wcscmp(F(l, 1), LIGA_CLAVE[liga]);
        else if (actual && es(l, L"P") && !wcscmp(F(l, 2), L"in")) n++;
    }
    return n;
}
static const WCHAR *jornadaCampo(int i)
{
    if (g_jornada && g_jornada->nl > 0 && es(&g_jornada->l[0], L"D")) return F(&g_jornada->l[0], i);
    return L"";
}

/* ======================= pintado ======================= */

/* botones pulsables registrados al pintar */
enum { B_TAB = 1, B_IZQ = 10, B_DER, B_HOY, B_ACT, B_SALIR, B_VOLVER, B_SUBIR, B_BAJAR };
typedef struct { int x, y, w, h, id; } BOTON;
static BOTON g_bot[24];
static int g_nbot = 0, g_botPulsado = 0;

static void boton(int x, int y, int w, int h, int id)
{
    if (g_nbot < 24) { g_bot[g_nbot].x = x; g_bot[g_nbot].y = y; g_bot[g_nbot].w = w; g_bot[g_nbot].h = h; g_bot[g_nbot].id = id; g_nbot++; }
}
static COLORREF fondoBoton(int id, COLORREF c) { return g_botPulsado == id ? C_PULSADO : c; }

static void pintaEstado(int x, int y, int w, int h, const WCHAR *est, const WCHAR *det, int grande)
{
    int t = grande ? S(15) : S(14);
    if (!wcscmp(est, L"in")) {
        d_rrect(x, y, w, h, h / 2, C_VERDE);
        d_ellipse(x + h / 3, y + h / 2 - S(4), S(8), S(8), RGB(255, 255, 255));
        d_text(x + h / 3 + S(10), y, w - h / 3 - S(14), h, det, t, 1, RGB(10, 30, 15), 1);
    } else if (!wcscmp(est, L"pre")) {
        ico_reloj(x + S(16), y + h / 2, S(9), C_GRIS);
        d_text(x + S(30), y, w - S(32), h, det, S(18), 1, C_BLANCO, 1);
    } else if (!wcscmp(est, L"x")) {
        d_rrect(x, y, w, h, S(6), RGB(70, 25, 25));
        d_text(x, y, w, h, det, S(12), 1, RGB(255, 140, 130), 1);
    } else {
        WCHAR s[60];
        wcsncpy(s, det, 59); s[59] = 0; mayus(s);
        d_rrect(x, y, w, h, S(6), RGB(34, 41, 52));
        d_text(x, y, w, h, s, S(12), 1, C_GRIS, 1);
    }
}

/* P id estado detalle local visitante golesL golesV colorL colorV */
static void pintaPartido(FILA *f, int y, int w, int pulsada)
{
    LIN *l = f->l;
    int h = f->alto, mitad, anchoT = S(124), cam = S(30), xs, hs = S(34);
    const WCHAR *est = F(l, 2);
    int fin = !wcscmp(est, L"post"), pre = !wcscmp(est, L"pre") || !wcscmp(est, L"x");
    double gl = wnum(F(l, 6)), gv = wnum(F(l, 7));
    WCHAR s[40];
    (void)pulsada;
    pintaEstado(S(10), y + (h - hs) / 2, S(104), hs, est, F(l, 3), 0);
    xs = S(124);
    mitad = xs + (w - xs) / 2;
    /* tanteo */
    if (pre) d_text(mitad - anchoT / 2, y, anchoT, h, L"vs", S(18), 1, C_GRIS2, 1);
    else {
        d_rrect(mitad - anchoT / 2 + S(6), y + S(12), anchoT - S(12), h - S(24), S(8), C_BARRA);
        s[0] = 0; wcscat(s, F(l, 6)); wcscat(s, L" - "); wcscat(s, F(l, 7));
        {
            int t = S(22);
            while (t > S(14) && d_medir(s, t, 1) > anchoT - S(24)) t -= S(1);
            d_text(mitad - anchoT / 2, y, anchoT, h, s, t, 1, !wcscmp(est, L"in") ? C_VERDE : C_BLANCO, 1);
        }
    }
    /* camisetas */
    ico_camiseta(mitad - anchoT / 2 - cam / 2 - S(6), y + (h - cam) / 2 + S(2), cam, colorHex(F(l, 8), C_LOCAL), NULL);
    ico_camiseta(mitad + anchoT / 2 + cam / 2 + S(6), y + (h - cam) / 2 + S(2), cam, colorHex(F(l, 9), C_VISIT), NULL);
    /* nombres */
    d_text(xs + S(4), y, mitad - anchoT / 2 - cam - S(18) - xs - S(4), h, F(l, 4), S(17),
           !(fin && gl < gv), fin && gl < gv ? C_GRIS : C_BLANCO, 2);
    d_text(mitad + anchoT / 2 + cam + S(18), y, w - (mitad + anchoT / 2 + cam + S(18)) - S(8), h, F(l, 5), S(17),
           !(fin && gv < gl), fin && gv < gl ? C_GRIS : C_BLANCO, 0);
    d_rect(0, y + h - 1, w, 1, C_LINEA);
}

/* H local visitante gL gV estado detalle fecha estadio publico arbitro colorL colorV */
static void pintaMarcador(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int h = f->alto, mitad = w / 2, cam = S(58), anchoT = S(200);
    const WCHAR *est = F(l, 5);
    WCHAR s[60];
    int i, total = 0, n = 0, x, isz = S(18), sep = S(22);
    const WCHAR *txt[4];
    int iw[4];
    d_grad(0, y, w, h, mezcla(C_CABECERA, g_colL, 40), mezcla(C_CABECERA, g_colV, 40));
    d_rect(0, y, w, S(4), g_colL);
    d_rect(w / 2, y, w - w / 2, S(4), g_colV);
    /* equipos */
    ico_camiseta(w / 4 - S(30), y + S(16), cam, colorHex(F(l, 11), C_LOCAL), NULL);
    ico_camiseta(w * 3 / 4 + S(30), y + S(16), cam, colorHex(F(l, 12), C_VISIT), NULL);
    d_text(S(8), y + S(78), mitad - anchoT / 2 + S(30), S(32), F(l, 1), S(19), 1, C_BLANCO, 1);
    d_text(mitad + anchoT / 2 - S(22), y + S(78), w - (mitad + anchoT / 2 - S(22)) - S(8), S(32), F(l, 2), S(19), 1, C_BLANCO, 1);
    /* tanteo */
    if (!wcscmp(est, L"pre") || (!F(l, 3)[0] && !F(l, 4)[0])) wcscpy(s, L"vs");
    else { s[0] = 0; wcscat(s, F(l, 3)); wcscat(s, L" - "); wcscat(s, F(l, 4)); }
    {
        int t = S(48);
        while (t > S(24) && d_medir(s, t, 1) > anchoT + S(20)) t -= S(2);
        d_text(mitad - anchoT / 2 - S(10), y + S(14), anchoT + S(20), S(70), s, t, 1, !wcscmp(est, L"in") ? C_VERDE : C_BLANCO, 1);
    }
    pintaEstado(mitad - S(80), y + S(90), S(160), S(32), est, F(l, 6), 1);
    /* linea de datos con iconos */
    txt[0] = F(l, 7); txt[1] = F(l, 8); txt[2] = F(l, 9); txt[3] = F(l, 10);
    for (i = 0; i < 4; i++) {
        iw[i] = txt[i][0] ? isz + S(6) + d_medir(txt[i], S(13), 0) : 0;
        if (iw[i] > w / 2) iw[i] = w / 2;
    }
    for (i = 0; i < 4; i++) if (iw[i]) { if (total + iw[i] + (n ? sep : 0) > w - S(20)) iw[i] = 0; else { total += iw[i] + (n ? sep : 0); n++; } }
    x = (w - total) / 2;
    for (i = 0; i < 4; i++) {
        int yy = y + S(136), hh = S(30);
        if (!iw[i]) continue;
        switch (i) {
        case 0: ico_calendario(x, yy + (hh - isz) / 2, isz); break;
        case 1: ico_estadio(x, yy + (hh - isz) / 2, isz); break;
        case 2: ico_gente(x, yy + (hh - isz) / 2, isz, C_GRIS); break;
        default: ico_silbato(x, yy + (hh - isz) / 2, isz, C_GRIS); break;
        }
        d_text(x + isz + S(6), yy, iw[i] - isz - S(6), hh, txt[i], S(13), 0, RGB(195, 205, 220), 0);
        x += iw[i] + sep;
    }
}

static void pintaSeccion(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int h = f->alto, s = S(24), ix = S(16), iy = y + (h - s) / 2;
    COLORREF ac = LIGA_COLOR[g_detLiga];
    const WCHAR *ic = F(l, 2);
    WCHAR t[120];
    COLORREF ce = f->lado == 2 ? g_colV : g_colL;
    d_rect(0, y, w, h, mezcla(C_FONDO, ac, 30));
    d_rect(0, y, S(5), h, ac);
    if (!wcscmp(ic, L"gol")) ico_balon(ix + s / 2, iy + s / 2, s / 2);
    else if (!wcscmp(ic, L"tarjeta")) { ico_tarjeta(ix, iy + S(2), s - S(4), C_AMARILLA); ico_tarjeta(ix + s / 2, iy, s - S(4), C_ROJA); }
    else if (!wcscmp(ic, L"cambio")) ico_cambio(ix, iy, s);
    else if (!wcscmp(ic, L"stats")) ico_stats(ix + S(2), iy + S(2), s - S(4), g_colL == g_colV ? C_LOCAL : visible(g_colL), visible(g_colV));
    else if (!wcscmp(ic, L"camiseta")) ico_camiseta(ix + s / 2, iy + S(2), s, f->lado == 2 ? g_colV : g_colL, NULL);
    else if (!wcscmp(ic, L"reloj")) ico_reloj(ix + s / 2, iy + s / 2, s / 2 - S(1), ac);
    else if (!wcscmp(ic, L"balon")) { ico_basket(ix + s / 2, iy + s / 2, s / 2); d_rect(ix + s + S(4), iy + S(3), S(4), s - S(6), visible(ce)); }
    else d_ellipse(ix + s / 3, iy + s / 3, s / 3, s / 3, ac);
    wcsncpy(t, F(l, 1), 119); t[119] = 0; mayus(t);
    d_text(ix + s + S(14), y, w - ix - s - S(24), h, t, S(15), 1, mezcla(ac, C_BLANCO, 60), 0);
}

/* E lado icono minuto texto */
static void pintaEvento(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int h = f->alto, s = S(24), iy = y + (h - s) / 2;
    int vis = !wcscmp(F(l, 1), L"V");
    COLORREF ce = vis ? visible(g_colV) : visible(g_colL);
    if (parecidos(g_colL, g_colV)) ce = vis ? C_VISIT : C_LOCAL;
    if (!vis) {
        d_rect(0, y + S(8), S(4), h - S(16), ce);
        ico_evento(F(l, 2), S(16), iy, s);
        d_text(S(50), y, S(66), h, F(l, 3), S(15), 1, LIGA_COLOR[g_detLiga], 0);
        d_text(S(118), y, w - S(128), h, F(l, 4), S(15), 0, C_BLANCO, 0);
    } else {
        d_rect(w - S(4), y + S(8), S(4), h - S(16), ce);
        ico_evento(F(l, 2), w - S(16) - s, iy, s);
        d_text(w - S(116), y, S(66), h, F(l, 3), S(15), 1, LIGA_COLOR[g_detLiga], 2);
        d_text(S(10), y, w - S(128), h, F(l, 4), S(15), 0, C_BLANCO, 2);
    }
}

/* K valorLocal etiqueta valorVisitante */
static void pintaStat(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int m = S(18), bw = w - 2 * m, by = y + S(36), bh = S(9), wa;
    double a = wnum(F(l, 1)), b = wnum(F(l, 3));
    COLORREF cl = visible(g_colL), cv = visible(g_colV);
    if (parecidos(g_colL, g_colV) || parecidos(cl, cv)) { cl = C_LOCAL; cv = C_VISIT; }
    d_text(m, y + S(4), S(120), S(30), F(l, 1), S(16), 1, a > b ? C_BLANCO : C_GRIS, 0);
    d_text(m + S(110), y + S(4), bw - S(220), S(30), F(l, 2), S(14), 0, C_GRIS, 1);
    d_text(w - m - S(120), y + S(4), S(120), S(30), F(l, 3), S(16), 1, b > a ? C_BLANCO : C_GRIS, 2);
    if (a + b <= 0) { d_rrect(m, by, bw, bh, bh / 2, C_LINEA); return; }
    wa = (int)(bw * a / (a + b));
    d_rrect(m, by, bw, bh, bh / 2, C_LINEA);
    if (wa > 0) d_rrect(m, by, wa, bh, bh / 2, cl);
    if (bw - wa - S(3) > 0) d_rrect(m + wa + S(3), by, bw - wa - S(3), bh, bh / 2, cv);
}

static void mideTablas(void)
{
    int i, c, t;
    for (t = 0; t < MAXTABLAS; t++) for (c = 0; c < MAXCAMPOS; c++) g_anchos[t][c] = 0;
    for (i = 0; i < g_nfilas; i++) {
        FILA *f = &g_filas[i];
        if (f->tipo != F_TCAB && f->tipo != F_TFILA && f->tipo != F_TTOTAL) continue;
        for (c = 2; c < f->l->n; c++) {
            int wv = d_medir(F(f->l, c), S(15), 1) + S(14);
            if (wv < S(38)) wv = S(38);
            if (wv > g_anchos[f->tabla][c]) g_anchos[f->tabla][c] = wv;
        }
    }
    g_medirTablas = 0;
}

/* T/F/B nombre col1 col2 ... */
static void pintaTabla(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int h = f->alto, x = w - S(8), c, cab = f->tipo == F_TCAB, tot = f->tipo == F_TTOTAL;
    int alto = cab ? S(12) : S(15);
    COLORREF ct = cab ? C_GRIS : C_BLANCO;
    if (cab) d_rect(0, y, w, h, C_BARRA);
    if (tot) d_rect(0, y, w, h, C_CABECERA);
    for (c = l->n - 1; c >= 2; c--) {
        int aw = g_anchos[f->tabla][c];
        d_text(x - aw, y, aw - S(4), h, F(l, c), alto, cab || tot, ct, 2);
        x -= aw;
    }
    d_text(S(16), y, x - S(20), h, F(l, 1), alto, cab || tot, tot ? LIGA_COLOR[g_detLiga] : ct, 0);
}

/* J dorsal nombre posicion sustituido */
static void pintaJugador(FILA *f, int y, int w)
{
    LIN *l = f->l;
    int h = f->alto, cam = S(30);
    ico_camiseta(S(16) + cam / 2, y + (h - cam * 9 / 10) / 2, cam, f->lado == 2 ? g_colV : g_colL, F(l, 1));
    d_text(S(58), y, w - S(160), h, F(l, 2), S(15), 0, C_BLANCO, 0);
    d_text(w - S(90), y, S(78), h, F(l, 3), S(13), 1, C_GRIS, 2);
    if (!wcscmp(F(l, 4), L"1")) ico_flecha(w - S(112), y + h / 2, S(16), 0, C_ROJA);
}

static void pintaTexto(const WCHAR *s, int y, int w, int h)
{
    WCHAR t[200];
    const WCHAR *p = s;
    int ny = 0, n = 1, lh = S(26);
    for (; *p; p++) if (*p == L'\n') n++;
    ny = y + (h - n * lh) / 2;
    p = s;
    while (*p) {
        int k = 0;
        while (p[k] && p[k] != L'\n' && k < 198) k++;
        wcsncpy(t, p, k); t[k] = 0;
        d_text(S(16), ny, w - S(32), lh, t, S(15), 0, C_GRIS, 1);
        ny += lh;
        p += k;
        if (*p == L'\n') p++;
    }
}

static void pintaFila(FILA *f, int i, int y, int w)
{
    d_rect(0, y, w, f->alto, i == g_pulsada ? C_PULSADO : (i % 2 == 0 ? C_FILA1 : C_FILA2));
    switch (f->tipo) {
    case F_PARTIDO:  pintaPartido(f, y, w, i == g_pulsada); break;
    case F_MARCADOR: pintaMarcador(f, y, w); break;
    case F_SECCION:  pintaSeccion(f, y, w); break;
    case F_EVENTO:   pintaEvento(f, y, w); break;
    case F_STAT:     pintaStat(f, y, w); break;
    case F_TCAB: case F_TFILA: case F_TTOTAL: pintaTabla(f, y, w); break;
    case F_JUGADOR:  pintaJugador(f, y, w); break;
    default:         pintaTexto(F(f->l, 1), y, w, f->alto); break;
    }
}

static int anchoBarraDesp(void) { return S(56); }

static void pintaBarraDesp(int x, int y, int w, int h)
{
    int max = g_total - h, cx = x + w / 2;
    d_rect(x, y, w, h, C_BARRA);
    d_rrect(x + S(5), y + S(6), w - S(10), h / 2 - S(9), S(8), fondoBoton(B_SUBIR, C_BOTON));
    d_rrect(x + S(5), y + h / 2 + S(3), w - S(10), h / 2 - S(9), S(8), fondoBoton(B_BAJAR, C_BOTON));
    ico_triangulo(cx, y + h / 4, S(24), 2, g_desp > 0 ? C_BLANCO : C_GRIS2);
    ico_triangulo(cx, y + h * 3 / 4, S(24), 3, g_desp < max ? C_BLANCO : C_GRIS2);
    boton(x, y, w, h / 2, B_SUBIR);
    boton(x, y + h / 2, w, h - h / 2, B_BAJAR);
    if (max > 0) {
        int alto = h * h / g_total, pos;
        if (alto < S(30)) alto = S(30);
        pos = (int)((long)(h - alto) * g_desp / max);
        d_rrect(x + 1, y + pos, S(4), alto, S(2), LIGA_COLOR[g_enDetalle ? g_detLiga : g_liga]);
    }
}

static void pintaCabecera(int W, int hb)
{
    int m = S(4), alto = hb - 2 * m, x, i;
    int cerrar = hb - m, act = S(64);
    d_grad(0, 0, W, hb, RGB(22, 28, 38), C_BARRA);
    /* salir */
    x = W - cerrar - m;
    d_rrect(x, m, cerrar, alto, S(8), fondoBoton(B_SALIR, RGB(170, 45, 45)));
    d_line(x + cerrar * 32 / 100, m + alto * 32 / 100, x + cerrar * 68 / 100, m + alto * 68 / 100, S(5), C_BLANCO);
    d_line(x + cerrar * 68 / 100, m + alto * 32 / 100, x + cerrar * 32 / 100, m + alto * 68 / 100, S(5), C_BLANCO);
    boton(x, 0, cerrar + m, hb, B_SALIR);
    /* actualizar */
    x -= act + m;
    d_rrect(x, m, act, alto, S(8), fondoBoton(B_ACT, C_BOTON));
    ico_refrescar(x + act / 2, m + alto / 2, S(13), S(4), g_cargando ? LIGA_COLOR[g_enDetalle ? g_detLiga : g_liga] : C_BLANCO);
    boton(x, 0, act, hb, B_ACT);

    if (g_enDetalle) {
        int vw = S(150), r = S(15);
        WCHAR s[60];
        d_rrect(m, m, vw, alto, S(8), fondoBoton(B_VOLVER, C_BOTON));
        ico_triangulo(m + S(24), m + alto / 2, S(22), 0, C_BLANCO);
        d_text(m + S(42), m, vw - S(46), alto, L"VOLVER", S(16), 1, C_BLANCO, 0);
        boton(0, 0, vw + m, hb, B_VOLVER);
        wcscpy(s, LIGA_NOMBRE[g_detLiga]);
        {
            int tw = d_medir(s, S(20), 1), cx0 = vw + m + (x - vw - m) / 2 - (tw + 2 * r + S(10)) / 2;
            ico_liga(g_detLiga, cx0 + r, hb / 2, r);
            d_text(cx0 + 2 * r + S(10), 0, tw + S(4), hb, s, S(20), 1, C_BLANCO, 0);
        }
        d_rect(0, hb - S(3), W, S(3), LIGA_COLOR[g_detLiga]);
        return;
    }
    {
        int fl = S(46), fw = S(104), tabs;
        WCHAR s[40];
        /* dia siguiente / hoy / dia anterior */
        x -= fl + 3 * m;
        d_rrect(x, m, fl, alto, S(8), fondoBoton(B_DER, C_BOTON));
        ico_triangulo(x + fl / 2, m + alto / 2, S(20), 1, C_BLANCO);
        boton(x, 0, fl, hb, B_DER);
        x -= fw + m;
        d_rrect(x, m, fw, alto, S(8), fondoBoton(B_HOY, g_dia == 0 ? C_BOTON : RGB(50, 44, 30)));
        ico_calendario(x + S(10), m + alto / 2 - S(10), S(20));
        wcscpy(s, jornadaCampo(2)[0] ? jornadaCampo(2) : (g_dia == 0 ? L"Hoy" : L"..."));
        d_text(x + S(34), m, fw - S(38), alto, s, S(16), 1, g_dia == 0 ? C_BLANCO : C_AMARILLA, 1);
        boton(x, 0, fw, hb, B_HOY);
        x -= fl + m;
        d_rrect(x, m, fl, alto, S(8), fondoBoton(B_IZQ, C_BOTON));
        ico_triangulo(x + fl / 2, m + alto / 2, S(20), 0, C_BLANCO);
        boton(x, 0, fl, hb, B_IZQ);
        /* pestañas de ligas */
        tabs = (x - 2 * m) / 6;
        for (i = 0; i < 6; i++) {
            int tx = m + i * tabs, tw = tabs - m, sel = i == g_liga;
            COLORREF lc = LIGA_COLOR[i];
            d_rrect(tx, m, tw, alto, S(8), fondoBoton(B_TAB + i, sel ? mezcla(C_BOTON, lc, 110) : C_BOTON));
            d_rect(tx + S(6), m + alto - S(4), tw - S(12), S(4), sel ? lc : mezcla(C_BOTON, lc, 90));
            ico_liga(i, tx + tw / 2, m + alto * 30 / 100, alto * 17 / 100);
            d_text(tx + S(2), m + alto * 50 / 100, tw - S(4), alto * 42 / 100, LIGA_PEST[i], S(12), 1,
                   sel ? C_BLANCO : C_GRIS, 1);
            if (enJuego(i)) ico_vivo(tx + tw - S(10), m + S(10), S(4));
            boton(tx, 0, tabs, hb, B_TAB + i);
        }
    }
}

static void pintaPie(int W, int y, int h)
{
    WCHAR s[200];
    int x = S(10), n = 0, i, isz = S(14);
    d_rect(0, y, W, h, C_BARRA);
    d_rect(0, y, W, 1, C_LINEA);
    if (g_cargando) {
        ico_refrescar(x + isz / 2, y + h / 2, isz / 2, S(2), C_GRIS);
        d_text(x + isz + S(8), y, W / 2, h, L"Cargando...", S(13), 0, C_GRIS, 0);
    } else if (g_error[0]) {
        ico_sinred(x, y + (h - isz) / 2, isz, C_ROJA);
        wcscpy(s, L"Sin conexi\x00F3n: "); wcscat(s, g_error);
        d_text(x + isz + S(8), y, W - x - isz - S(20), h, s, S(13), 0, RGB(255, 130, 120), 0);
        return;
    } else if (!g_enDetalle && jornadaCampo(1)[0]) {
        d_text(x, y, W / 2, h, jornadaCampo(1), S(13), 1, C_GRIS, 0);
    }
    for (i = 0; i < 6; i++) n += enJuego(i);
    x = W - S(10);
    if (jornadaCampo(4)[0]) {
        wcscpy(s, L"Actualizado "); wcscat(s, jornadaCampo(4));
        i = d_medir(s, S(13), 0);
        d_text(x - i, y, i, h, s, S(13), 0, C_GRIS2, 0);
        x -= i + S(8);
        ico_reloj(x - isz / 2, y + h / 2, isz / 2, C_GRIS2);
        x -= isz + S(20);
    }
    if (n > 0) {
        s[0] = 0; catInt(s, n); wcscat(s, n == 1 ? L" partido en juego" : L" partidos en juego");
        i = d_medir(s, S(13), 1);
        d_text(x - i, y, i, h, s, S(13), 1, C_VERDE, 0);
        ico_vivo(x - i - S(12), y + h / 2, S(3));
    }
}

static void pinta(int W, int H)
{
    int hb = S(64), hp = S(30), y0 = hb, hl = H - hb - hp, ab = anchoBarraDesp(), wl = W - ab, y, i;
    g_nbot = 0;
    d_rect(0, 0, W, H, C_FONDO);
    if (g_medirTablas) mideTablas();
    /* lista */
    y = y0 - g_desp;
    for (i = 0; i < g_nfilas; i++) {
        FILA *f = &g_filas[i];
        if (y + f->alto > y0 && y < y0 + hl) pintaFila(f, i, y, wl);
        y += f->alto;
    }
    if (!g_nfilas) {
        const WCHAR *t1 = g_texto1, *t2 = g_texto2;
        int liga = g_enDetalle ? g_detLiga : g_liga, r = S(34), cy = y0 + hl * 36 / 100;
        if (g_cargando) { t1 = g_enDetalle ? L"Cargando partido..." : L"Cargando resultados..."; t2 = L""; }
        else if (g_error[0] && !t1[0]) { t1 = L"No se pudieron descargar los datos"; t2 = L"Comprueba la conexi\x00F3n a internet de la radio"; }
        ico_liga(liga, wl / 2, cy, r);
        d_text(S(10), cy + r + S(14), wl - S(20), S(32), t1, S(18), 1, C_BLANCO, 1);
        d_text(S(10), cy + r + S(46), wl - S(20), S(28), t2, S(14), 0, C_GRIS, 1);
    }
    pintaBarraDesp(wl, y0, ab, hl);
    pintaCabecera(W, hb);
    pintaPie(W, H - hp, hp);
}

/* ======================= PREVIEW (Linux) ======================= */
#ifdef PREVIEW
static DOC *leeFichero(const char *ruta)
{
    FILE *f = fopen(ruta, "rb");
    static char buf[200000];
    int n;
    if (!f) { fprintf(stderr, "No puedo abrir %s\n", ruta); exit(1); }
    n = (int)fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return doc_parse(buf, n);
}

int main(int argc, char **argv)
{
    int W = argc > 1 ? atoi(argv[1]) : 800, H = argc > 2 ? atoi(argv[2]) : 480;
    const char *modo = argc > 4 ? argv[4] : "vacio";
    cairo_surface_t *sf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    cr = cairo_create(sf);
    g_W = W; g_H = H;
    g_esc = W * 100 / 800 < H * 100 / 480 ? W * 100 / 800 : H * 100 / 480;
    g_liga = argc > 6 ? atoi(argv[6]) : 0;
    if (!strcmp(modo, "lista")) { g_jornada = leeFichero(argv[5]); }
    else if (!strcmp(modo, "detalle")) {
        g_enDetalle = 1; g_detLiga = g_liga; g_detalle = leeFichero(argv[5]);
        if (argc > 8) g_jornada = leeFichero(argv[8]);
    }
    else if (!strcmp(modo, "cargando")) g_cargando = 1;
    else if (!strcmp(modo, "error")) wcscpy(g_error, L"No se encontr\x00F3 el servidor");
    construyeLista();
    g_desp = argc > 7 ? atoi(argv[7]) : 0;
    calculaTotal();
    pinta(W, H);
    cairo_surface_write_to_png(sf, argc > 3 ? argv[3] : "captura.png");
    return 0;
}
#else

/* ======================= red ======================= */

#define SERVIDOR_DEFECTO L"http://resultadosce.cocute.workers.dev"
#define ID_TIMER   1
#define TAM_BUF    (256 * 1024)
#define WM_DATOS   (WM_APP + 1)

static HWND  g_hwnd;
static WCHAR g_servidor[300];
static int   g_refresco = 45, g_segundos = 0;
static LONG  g_peticion = 0;

typedef struct { LONG id; int detalle; WCHAR url[600]; char err[8]; } PETICION;

static int descarga(const WCHAR *url, char *buf, int max)
{
    HINTERNET hNet, hUrl;
    DWORD leidos, total = 0;
    hNet = InternetOpenW(L"ResultadosCE/2.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hNet) return -1;
    hUrl = InternetOpenUrlW(hNet, url, NULL, 0,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_PRAGMA_NOCACHE, 0);
    if (!hUrl) { InternetCloseHandle(hNet); return -1; }
    while (total < (DWORD)max - 1 &&
           InternetReadFile(hUrl, buf + total, max - 1 - total, &leidos) && leidos > 0)
        total += leidos;
    buf[total] = 0;
    InternetCloseHandle(hUrl);
    InternetCloseHandle(hNet);
    return (int)total;
}

static DWORD WINAPI hiloDescarga(LPVOID p)
{
    PETICION *pe = (PETICION *)p;
    char *buf = (char *)malloc(TAM_BUF);
    DOC *d = NULL;
    int n = -1;
    if (buf) {
        n = descarga(pe->url, buf, TAM_BUF);
        if (n <= 0) {   /* si falla con http prueba https y al reves */
            WCHAR otra[600];
            if (!wcsncmp(pe->url, L"http://", 7)) { wcscpy(otra, L"https://"); wcscat(otra, pe->url + 7); }
            else if (!wcsncmp(pe->url, L"https://", 8)) { wcscpy(otra, L"http://"); wcscat(otra, pe->url + 8); }
            else otra[0] = 0;
            if (otra[0]) {
                n = descarga(otra, buf, TAM_BUF);
                if (n > 0) {   /* recordar la que funciona */
                    int k = (int)wcslen(g_servidor);
                    if (!wcsncmp(g_servidor, L"http://", 7)) { WCHAR t[300]; wcscpy(t, L"https://"); wcscat(t, g_servidor + 7); if (k < 290) wcscpy(g_servidor, t); }
                    else if (!wcsncmp(g_servidor, L"https://", 8)) { WCHAR t[300]; wcscpy(t, L"http://"); wcscat(t, g_servidor + 8); wcscpy(g_servidor, t); }
                }
            }
        }
        if (n > 0) d = doc_parse(buf, n);
        free(buf);
    }
    PostMessageW(g_hwnd, WM_DATOS, (WPARAM)pe, (LPARAM)d);
    return 0;
}

static void pide(int detalle)
{
    PETICION *pe = (PETICION *)malloc(sizeof(PETICION));
    HANDLE h;
    if (!pe) return;
    memset(pe, 0, sizeof(*pe));
    pe->id = InterlockedIncrement(&g_peticion);
    pe->detalle = detalle;
    wcscpy(pe->url, g_servidor);
    if (detalle) {
        wcscat(pe->url, L"/deportes/partido?liga="); wcscat(pe->url, LIGA_CLAVE[g_detLiga]);
        wcscat(pe->url, L"&id="); wcscat(pe->url, g_detId);
    } else {
        wcscat(pe->url, L"/deportes?dia="); catInt(pe->url, g_dia);
    }
    g_cargando = 1;
    g_segundos = 0;
    h = CreateThread(NULL, 0, hiloDescarga, pe, 0, NULL);
    if (h) CloseHandle(h); else { free(pe); g_cargando = 0; }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void recibe(PETICION *pe, DOC *d)
{
    int valido;
    if (pe->id != g_peticion || pe->detalle != g_enDetalle) { doc_free(d); free(pe); return; }   /* respuesta vieja */
    g_cargando = 0;
    g_segundos = 0;
    valido = d && d->nl > 0 && (es(&d->l[0], pe->detalle ? L"H" : L"D"));
    if (!valido) {
        if (d && d->nl > 0 && es(&d->l[0], L"X")) { wcsncpy(g_error, F(&d->l[0], 1), 150); g_error[150] = 0; }
        else wcscpy(g_error, d ? L"respuesta no v\x00E1lida del servidor" : L"no se pudo conectar con el servidor");
        doc_free(d);
    } else {
        g_error[0] = 0;
        if (pe->detalle) { doc_free(g_detalle); g_detalle = d; }
        else { doc_free(g_jornada); g_jornada = d; }
        construyeLista();
        calculaTotal();
    }
    free(pe);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void leeConfig(void)
{
    WCHAR ruta[MAX_PATH], *barra;
    HANDLE f;
    static char txt[2048];
    DWORD n = 0;
    char *p;
    wcscpy(g_servidor, SERVIDOR_DEFECTO);
    GetModuleFileNameW(NULL, ruta, MAX_PATH);
    barra = wcsrchr(ruta, L'\\');
    if (!barra) return;
    wcscpy(barra + 1, L"Resultados.ini");
    f = CreateFileW(ruta, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    if (ReadFile(f, txt, sizeof(txt) - 1, &n, NULL)) {
        txt[n] = 0;
        p = txt;
        while (*p) {
            char *fin = p, *v;
            while (*fin && *fin != '\n') fin++;
            if (*fin) *fin++ = 0;
            while (*p == ' ' || *p == '\t') p++;
            v = strchr(p, '=');
            if (*p != '#' && *p != ';') {
                char *e;
                if (!strncmp(p, "http", 4)) v = p - 1;
                if (v) {
                    v++;
                    for (e = v + strlen(v); e > v && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '/'); ) *--e = 0;
                    if (!strncmp(p, "servidor", 8) || !strncmp(p, "http", 4)) {
                        if (!strncmp(v, "http", 4)) utf8a16(v, (int)strlen(v), g_servidor, 290);
                    } else if (!strncmp(p, "refresco", 8)) {
                        g_refresco = atoi(v);
                        if (g_refresco < 15) g_refresco = 15;
                    }
                }
            }
            p = fin;
        }
    }
    CloseHandle(f);
}

/* ======================= acciones ======================= */

static void cargaJornada(void)
{
    g_enDetalle = 0;
    doc_free(g_jornada); g_jornada = NULL;
    g_desp = 0;
    construyeLista();
    calculaTotal();
    pide(0);
}

static void abrePartido(LIN *l)
{
    g_despLista = g_desp;
    g_enDetalle = 1;
    g_detLiga = g_liga;
    wcsncpy(g_detId, F(l, 1), 23); g_detId[23] = 0;
    doc_free(g_detalle); g_detalle = NULL;
    g_desp = 0;
    construyeLista();
    calculaTotal();
    pide(1);
}

static void volver(void)
{
    g_enDetalle = 0;
    InterlockedIncrement(&g_peticion);   /* descarta la descarga del detalle */
    g_cargando = 0;
    doc_free(g_detalle); g_detalle = NULL;
    construyeLista();
    g_desp = g_despLista;
    calculaTotal();
    if (!g_jornada) pide(0);
}

static void mover(int dy) { g_desp += dy; calculaTotal(); InvalidateRect(g_hwnd, NULL, FALSE); }

static void accion(int id)
{
    if (id >= B_TAB && id < B_TAB + 6) { g_liga = id - B_TAB; g_desp = 0; construyeLista(); calculaTotal(); }
    else switch (id) {
    case B_IZQ: g_dia--; cargaJornada(); break;
    case B_DER: g_dia++; cargaJornada(); break;
    case B_HOY: if (g_dia != 0) { g_dia = 0; cargaJornada(); } else pide(0); break;
    case B_ACT: pide(g_enDetalle); break;
    case B_SALIR: DestroyWindow(g_hwnd); return;
    case B_VOLVER: volver(); break;
    case B_SUBIR: mover(-altoLista() * 3 / 4); break;
    case B_BAJAR: mover(altoLista() * 3 / 4); break;
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static int filaEn(int y)
{
    int i, acc = S(64) - g_desp;
    if (y < S(64) || y > g_H - S(30)) return -1;
    for (i = 0; i < g_nfilas; i++) {
        if (y >= acc && y < acc + g_filas[i].alto) return i;
        acc += g_filas[i].alto;
    }
    return -1;
}

static int botonEn(int x, int y)
{
    int i;
    for (i = g_nbot - 1; i >= 0; i--)
        if (x >= g_bot[i].x && x < g_bot[i].x + g_bot[i].w && y >= g_bot[i].y && y < g_bot[i].y + g_bot[i].h) return g_bot[i].id;
    return 0;
}

/* ======================= ventana ======================= */

static int g_x0, g_y0, g_desp0, g_arrastre, g_apretado;
static HBITMAP g_bmp = NULL;
static int g_bmpW = 0, g_bmpH = 0;

static void tamano(int w, int h)
{
    if (w <= 0 || h <= 0) return;
    g_W = w; g_H = h;
    g_esc = w * 100 / 800 < h * 100 / 480 ? w * 100 / 800 : h * 100 / 480;
    if (g_esc < 50) g_esc = 50;
    construyeLista();
    calculaTotal();
}

static LRESULT CALLBACK WndProc(HWND hw, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        SetTimer(hw, ID_TIMER, 1000, NULL);
        return 0;
    case WM_SIZE:
        tamano(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hw, NULL, FALSE);
        return 0;
    case WM_TIMER: {
        int i, vivo = 0;
        if (g_cargando) return 0;
        g_segundos++;
        if (g_enDetalle) {
            int enJ = g_detalle && g_detalle->nl > 0 && !wcscmp(F(&g_detalle->l[0], 5), L"in");
            if ((enJ && g_segundos >= g_refresco) || (g_error[0] && g_segundos >= 30)) pide(1);
            return 0;
        }
        for (i = 0; i < 6; i++) vivo += enJuego(i);
        if ((vivo && g_segundos >= g_refresco) || g_segundos >= 300 || (g_error[0] && g_segundos >= 30)) pide(0);
        return 0;
    }
    case WM_DATOS:
        recibe((PETICION *)wp, (DOC *)lp);
        return 0;
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        SetCapture(hw);
        g_apretado = 1; g_arrastre = 0;
        g_x0 = x; g_y0 = y; g_desp0 = g_desp;
        g_botPulsado = botonEn(x, y);
        g_pulsada = -1;
        if (!g_botPulsado) {
            int f = filaEn(y);
            if (f >= 0 && g_filas[f].tipo == F_PARTIDO) g_pulsada = f;
        }
        InvalidateRect(hw, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        int y = (short)HIWORD(lp), dy = y - g_y0;
        if (!g_apretado || g_botPulsado) return 0;
        if (!g_arrastre && abs(dy) > S(12)) { g_arrastre = 1; g_pulsada = -1; }
        if (g_arrastre) { g_desp = g_desp0 - dy; calculaTotal(); InvalidateRect(hw, NULL, FALSE); }
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp), b = g_botPulsado, f = g_pulsada;
        ReleaseCapture();
        if (!g_apretado) return 0;
        g_apretado = 0; g_botPulsado = 0; g_pulsada = -1;
        if (!g_arrastre) {
            if (b && botonEn(x, y) == b) accion(b);
            else if (f >= 0 && filaEn(y) == f && !g_enDetalle) abrePartido(g_filas[f].l);
        }
        InvalidateRect(hw, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        switch (wp) {
        case VK_ESCAPE: case VK_BACK: if (g_enDetalle) volver(); else DestroyWindow(hw); break;
        case VK_UP: mover(-S(80)); break;
        case VK_DOWN: mover(S(80)); break;
        case VK_PRIOR: mover(-altoLista() * 3 / 4); break;
        case VK_NEXT: mover(altoLista() * 3 / 4); break;
        case VK_LEFT: if (!g_enDetalle) accion(B_TAB + (g_liga + 5) % 6); break;
        case VK_RIGHT: if (!g_enDetalle) accion(B_TAB + (g_liga + 1) % 6); break;
        case VK_F5: accion(B_ACT); break;
        }
        InvalidateRect(hw, NULL, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        RECT rc;
        HDC dc = BeginPaint(hw, &ps), mem;
        HGDIOBJ old;
        GetClientRect(hw, &rc);
        if (rc.right != g_W || rc.bottom != g_H) tamano(rc.right, rc.bottom);
        mem = CreateCompatibleDC(dc);          /* doble buffer: sin parpadeo */
        if (!g_bmp || g_bmpW != rc.right || g_bmpH != rc.bottom) {
            if (g_bmp) DeleteObject(g_bmp);
            g_bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            g_bmpW = rc.right; g_bmpH = rc.bottom;
        }
        old = SelectObject(mem, g_bmp);
        g_dc = mem;
        pinta(rc.right, rc.bottom);
        BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteDC(mem);
        EndPaint(hw, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hw, ID_TIMER);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hw, msg, wp, lp);
}

#ifdef UNDER_CE
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmd, int show)
#else
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmd, int show)
#endif
{
    WNDCLASSW wc;
    MSG msg;
    HWND prev;
    int W = GetSystemMetrics(SM_CXSCREEN), H = GetSystemMetrics(SM_CYSCREEN);
    (void)hPrev; (void)cmd;
    prev = FindWindowW(L"ResultadosCE", NULL);
    if (prev) { SetForegroundWindow(prev); return 0; }
    leeConfig();
    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));   /* icono de app/resultados.rc */
    wc.lpszClassName = L"ResultadosCE";
    RegisterClassW(&wc);
#ifndef UNDER_CE
    /* en el PC: ventana del tamaño de una radio de 7" para probar */
    {
        RECT r; r.left = 0; r.top = 0; r.right = 800; r.bottom = 480;
        (void)W; (void)H;
        AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
        g_hwnd = CreateWindowExW(0, L"ResultadosCE", L"Resultados",
                                 WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_VISIBLE,
                                 CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                                 NULL, NULL, hInst, NULL);
    }
#else
    g_hwnd = CreateWindowExW(WS_EX_TOPMOST, L"ResultadosCE", L"Resultados", WS_POPUP | WS_VISIBLE,
                             0, 0, W, H, NULL, NULL, hInst, NULL);
#endif
    if (!g_hwnd) return 1;
    ShowWindow(g_hwnd, show);
    UpdateWindow(g_hwnd);
    pide(0);
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
#endif
