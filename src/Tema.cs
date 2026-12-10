// Colores, fuentes y utilidades de dibujo (pensado para .NET Compact Framework 3.5)
using System;
using System.Collections.Generic;
using System.Drawing;

namespace Deportes
{
    public enum Alin { Izquierda, Centro, Derecha }

    public static class Tema
    {
        public static readonly Color Fondo = Color.FromArgb(16, 20, 24);
        public static readonly Color Fila1 = Color.FromArgb(26, 32, 39);
        public static readonly Color Fila2 = Color.FromArgb(21, 26, 32);
        public static readonly Color Pulsado = Color.FromArgb(52, 66, 82);
        public static readonly Color Linea = Color.FromArgb(40, 48, 58);
        public static readonly Color Texto = Color.White;
        public static readonly Color Gris = Color.FromArgb(150, 162, 175);
        public static readonly Color GrisOscuro = Color.FromArgb(95, 105, 118);
        public static readonly Color Acento = Color.FromArgb(255, 140, 30);
        public static readonly Color EnJuego = Color.FromArgb(46, 204, 113);
        public static readonly Color Amarilla = Color.FromArgb(244, 208, 63);
        public static readonly Color Roja = Color.FromArgb(231, 76, 60);
        public static readonly Color Local = Color.FromArgb(52, 152, 219);
        public static readonly Color Visitante = Color.FromArgb(230, 126, 34);
        public static readonly Color Barra = Color.FromArgb(9, 12, 15);
        public static readonly Color Boton = Color.FromArgb(35, 42, 51);
        public static readonly Color Seccion = Color.FromArgb(34, 28, 20);
        public static readonly Color Cabecera = Color.FromArgb(30, 37, 46);

        public const string Letra = "Tahoma";
        public static Font Pequena = new Font(Letra, 9, FontStyle.Regular);
        public static Font PequenaN = new Font(Letra, 9, FontStyle.Bold);
        public static Font Normal = new Font(Letra, 11, FontStyle.Regular);
        public static Font NormalN = new Font(Letra, 11, FontStyle.Bold);
        public static Font Equipo = new Font(Letra, 13, FontStyle.Bold);
        public static Font EquipoFino = new Font(Letra, 13, FontStyle.Regular);
        public static Font Tanteo = new Font(Letra, 17, FontStyle.Bold);
        public static Font Grande = new Font(Letra, 15, FontStyle.Bold);
        public static Font Enorme = new Font(Letra, 28, FontStyle.Bold);

        static Dictionary<int, SolidBrush> pinceles = new Dictionary<int, SolidBrush>();
        public static SolidBrush Pincel(Color c)
        {
            SolidBrush b;
            if (!pinceles.TryGetValue(c.ToArgb(), out b)) { b = new SolidBrush(c); pinceles[c.ToArgb()] = b; }
            return b;
        }

        public static void Rect(Graphics g, Color c, int x, int y, int w, int h)
        {
            if (w > 0 && h > 0) g.FillRectangle(Pincel(c), x, y, w, h);
        }

        // Recorta el texto con "..." si no cabe en el ancho
        public static string Recortar(Graphics g, string s, Font f, int ancho)
        {
            if (s == null) return "";
            if (ancho <= 0) return "";
            if (g.MeasureString(s, f).Width <= ancho) return s;
            int lo = 0, hi = s.Length;
            while (lo < hi)
            {
                int m = (lo + hi + 1) / 2;
                if (g.MeasureString(s.Substring(0, m).TrimEnd() + "...", f).Width <= ancho) lo = m; else hi = m - 1;
            }
            return lo == 0 ? "" : s.Substring(0, lo).TrimEnd() + "...";
        }

        // Texto en una línea, centrado en vertical
        public static void Escribir(Graphics g, string s, Font f, Color c, Rectangle r, Alin a)
        {
            string t = Recortar(g, s, f, r.Width);
            if (t.Length == 0) return;
            SizeF sz = g.MeasureString(t, f);
            float x = a == Alin.Izquierda ? r.X : a == Alin.Centro ? r.X + (r.Width - sz.Width) / 2 : r.Right - sz.Width;
            float y = r.Y + (r.Height - sz.Height) / 2;
            g.DrawString(t, f, Pincel(c), x, y);
        }

        public static float Numero(string s)
        {
            string n = "";
            foreach (char ch in s ?? "")
            {
                if (char.IsDigit(ch)) n += ch;
                else if ((ch == '.' || ch == ',') && n.IndexOf('.') < 0) n += '.';
                else if (n.Length > 0) break;
            }
            if (n.Length == 0 || n == ".") return 0;
            try { return float.Parse(n, System.Globalization.CultureInfo.InvariantCulture); } catch { return 0; }
        }
    }
}
