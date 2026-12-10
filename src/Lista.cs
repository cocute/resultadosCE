// Lista desplazable dibujada a mano (arrastrar con el dedo o usar la barra de la derecha).
// Sirve tanto para la lista de partidos como para el detalle de un partido.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;

namespace Deportes
{
    public enum Tipo { Partido, Marcador, Seccion, Evento, Stat, TablaCab, TablaFila, TablaTotal, Texto }

    public class Fila
    {
        public Tipo Tipo;
        public string[] C;      // campos tal como llegan del servidor (C[0] es la letra del tipo)
        public int Alto;
        public int[] Anchos;    // anchos de columna en las tablas
        public object Dato;     // si no es null, la fila se puede pulsar

        public Fila(Tipo t, string[] c, int alto) { Tipo = t; C = c; Alto = alto; }
        public Fila(Tipo t, string texto, int alto) : this(t, new string[] { "", texto }, alto) { }
        public string this[int i] { get { return Api.Campo(C, i); } }
    }

    public delegate void FilaPulsada(Fila f);

    public class Lista : Control
    {
        List<Fila> filas = new List<Fila>();
        int desp, total, pulsada = -1, y0, d0;
        bool arrastrando, movido;
        Bitmap buf;
        public int AnchoBarra = 52;
        public event FilaPulsada Pulsada;

        public Lista() { BackColor = Tema.Fondo; }

        public int Desplazamiento { get { return desp; } }

        public void Poner(List<Fila> nuevas, int desplazamiento)
        {
            filas = nuevas;
            Medir();
            desp = desplazamiento;
            Limitar();
            Invalidate();
        }

        void Medir()
        {
            total = 0;
            foreach (Fila f in filas) total += f.Alto;
            using (Graphics g = CreateGraphics())
            {
                int i = 0;
                while (i < filas.Count)
                {
                    if (!EsTabla(filas[i])) { i++; continue; }
                    int j = i, cols = 0;
                    while (j < filas.Count && EsTabla(filas[j])) { cols = Math.Max(cols, filas[j].C.Length - 1); j++; }
                    int[] an = new int[cols];
                    for (int k = i; k < j; k++)
                        for (int c = 1; c < cols; c++)
                        {
                            int w = (int)g.MeasureString(filas[k][c + 1], Tema.NormalN).Width + 14;
                            if (w > an[c]) an[c] = w;
                        }
                    for (int c = 1; c < cols; c++) an[c] = Math.Max(an[c], 38);
                    for (int k = i; k < j; k++) filas[k].Anchos = an;
                    i = j;
                }
            }
        }

        static bool EsTabla(Fila f) { return f.Tipo == Tipo.TablaCab || f.Tipo == Tipo.TablaFila || f.Tipo == Tipo.TablaTotal; }

        void Limitar()
        {
            int max = Math.Max(0, total - Height);
            if (desp > max) desp = max;
            if (desp < 0) desp = 0;
        }

        public void Mover(int dy) { desp += dy; Limitar(); Invalidate(); }

        protected override void OnResize(EventArgs e) { base.OnResize(e); if (filas.Count > 0) Medir(); Limitar(); Invalidate(); }

        int FilaEn(int y)
        {
            int acc = -desp;
            for (int i = 0; i < filas.Count; i++)
            {
                if (y >= acc && y < acc + filas[i].Alto) return i;
                acc += filas[i].Alto;
            }
            return -1;
        }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            Focus();
            if (e.X >= Width - AnchoBarra)
            {
                Mover(e.Y < Height / 2 ? -Height * 3 / 4 : Height * 3 / 4);
                return;
            }
            arrastrando = true; movido = false; y0 = e.Y; d0 = desp;
            pulsada = FilaEn(e.Y);
            if (pulsada >= 0 && filas[pulsada].Dato == null) pulsada = -1;
            Invalidate();
        }

        protected override void OnMouseMove(MouseEventArgs e)
        {
            if (!arrastrando) return;
            int dy = e.Y - y0;
            if (!movido && Math.Abs(dy) > 12) { movido = true; pulsada = -1; }
            if (movido) { desp = d0 - dy; Limitar(); Invalidate(); }
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            if (!arrastrando) return;
            arrastrando = false;
            int p = pulsada;
            pulsada = -1;
            Invalidate();
            if (!movido && p >= 0 && p == FilaEn(e.Y) && Pulsada != null) Pulsada(filas[p]);
        }

        protected override void OnKeyDown(KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Up) Mover(-80);
            else if (e.KeyCode == Keys.Down) Mover(80);
            else if (e.KeyCode == Keys.PageUp) Mover(-Height * 3 / 4);
            else if (e.KeyCode == Keys.PageDown) Mover(Height * 3 / 4);
            base.OnKeyDown(e);
        }

        protected override void OnPaintBackground(PaintEventArgs e) { }

        protected override void OnPaint(PaintEventArgs e)
        {
            if (Width <= 0 || Height <= 0) return;
            if (buf == null || buf.Width != Width || buf.Height != Height)
            {
                if (buf != null) buf.Dispose();
                buf = new Bitmap(Width, Height);
            }
            using (Graphics g = Graphics.FromImage(buf))
            {
                g.Clear(Tema.Fondo);
                int ancho = Width - AnchoBarra, y = -desp;
                for (int i = 0; i < filas.Count; i++)
                {
                    Fila f = filas[i];
                    if (y + f.Alto > 0 && y < Height)
                    {
                        Rectangle r = new Rectangle(0, y, ancho, f.Alto);
                        Tema.Rect(g, i == pulsada ? Tema.Pulsado : (i % 2 == 0 ? Tema.Fila1 : Tema.Fila2), r.X, r.Y, r.Width, r.Height);
                        Dibujar(g, f, r);
                    }
                    y += f.Alto;
                }
                DibujarBarra(g);
            }
            e.Graphics.DrawImage(buf, 0, 0);
        }

        void DibujarBarra(Graphics g)
        {
            int x = Width - AnchoBarra, w = AnchoBarra, h = Height;
            Tema.Rect(g, Tema.Barra, x, 0, w, h);
            Tema.Rect(g, Tema.Linea, x, h / 2, w, 1);
            int cx = x + w / 2, t = 12;
            Color cArriba = desp > 0 ? Tema.Texto : Tema.GrisOscuro;
            Color cAbajo = desp < total - Height ? Tema.Texto : Tema.GrisOscuro;
            g.FillPolygon(Tema.Pincel(cArriba), new Point[] { new Point(cx - t, h / 4 + t / 2), new Point(cx + t, h / 4 + t / 2), new Point(cx, h / 4 - t / 2) });
            g.FillPolygon(Tema.Pincel(cAbajo), new Point[] { new Point(cx - t, 3 * h / 4 - t / 2), new Point(cx + t, 3 * h / 4 - t / 2), new Point(cx, 3 * h / 4 + t / 2) });
            if (total > Height)
            {
                int alto = Math.Max(30, h * h / total);
                int pos = (int)((long)(h - alto) * desp / Math.Max(1, total - Height));
                Tema.Rect(g, Tema.Acento, x + 2, pos, 4, alto);
            }
        }

        // ---------------------------------------------------------------- filas

        void Dibujar(Graphics g, Fila f, Rectangle r)
        {
            switch (f.Tipo)
            {
                case Tipo.Partido: DibujarPartido(g, f, r); break;
                case Tipo.Marcador: DibujarMarcador(g, f, r); break;
                case Tipo.Seccion:
                    Tema.Rect(g, Tema.Seccion, r.X, r.Y, r.Width, r.Height);
                    Tema.Rect(g, Tema.Acento, r.X, r.Y, 6, r.Height);
                    Tema.Escribir(g, f[1].ToUpper(), Tema.NormalN, Tema.Acento, new Rectangle(r.X + 16, r.Y, r.Width - 24, r.Height), Alin.Izquierda);
                    break;
                case Tipo.Evento: DibujarEvento(g, f, r); break;
                case Tipo.Stat: DibujarStat(g, f, r); break;
                case Tipo.TablaCab:
                case Tipo.TablaFila:
                case Tipo.TablaTotal: DibujarTabla(g, f, r); break;
                default:
                    RectangleF rf = new RectangleF(r.X + 16, r.Y + 8, r.Width - 32, r.Height - 12);
                    g.DrawString(f[1], Tema.Normal, Tema.Pincel(Tema.Gris), rf);
                    break;
            }
        }

        // P id estado detalle local visitante golesL golesV
        void DibujarPartido(Graphics g, Fila f, Rectangle r)
        {
            string est = f[2];
            Tema.Rect(g, Tema.Linea, r.X, r.Bottom - 1, r.Width, 1);
            Rectangle re = new Rectangle(r.X + 8, r.Y + 11, 104, r.Height - 22);
            if (est == "in")
            {
                Tema.Rect(g, Tema.EnJuego, re.X, re.Y, re.Width, re.Height);
                Tema.Escribir(g, f[3], Tema.NormalN, Color.Black, re, Alin.Centro);
            }
            else if (est == "x") Tema.Escribir(g, f[3], Tema.PequenaN, Tema.Roja, re, Alin.Centro);
            else if (est == "pre") Tema.Escribir(g, f[3], Tema.Grande, Tema.Gris, re, Alin.Centro);
            else Tema.Escribir(g, f[3], Tema.Normal, Tema.Gris, re, Alin.Centro);

            int izq = re.Right + 10, anchoT = 128;
            int mitad = izq + (r.Right - izq) / 2;
            Rectangle rt = new Rectangle(mitad - anchoT / 2, r.Y, anchoT, r.Height);
            float gl = Tema.Numero(f[6]), gv = Tema.Numero(f[7]);
            bool fin = est == "post";
            Font fl = fin && gl < gv ? Tema.EquipoFino : Tema.Equipo;
            Font fv = fin && gv < gl ? Tema.EquipoFino : Tema.Equipo;
            Color cl = fin && gl < gv ? Tema.Gris : Tema.Texto;
            Color cv = fin && gv < gl ? Tema.Gris : Tema.Texto;
            Tema.Escribir(g, f[4], fl, cl, new Rectangle(izq, r.Y, rt.X - izq - 10, r.Height), Alin.Derecha);
            Tema.Escribir(g, f[5], fv, cv, new Rectangle(rt.Right + 10, r.Y, r.Right - rt.Right - 20, r.Height), Alin.Izquierda);

            if (est == "pre" || (f[6] == "" && f[7] == ""))
                Tema.Escribir(g, "-", Tema.Tanteo, Tema.GrisOscuro, rt, Alin.Centro);
            else
            {
                Tema.Rect(g, Tema.Barra, rt.X + 6, r.Y + 12, rt.Width - 12, r.Height - 24);
                Tema.Escribir(g, f[6] + " - " + f[7], Tema.Tanteo, est == "in" ? Tema.EnJuego : Tema.Texto, rt, Alin.Centro);
            }
        }

        // H local visitante golesL golesV estado detalle info
        void DibujarMarcador(Graphics g, Fila f, Rectangle r)
        {
            Tema.Rect(g, Tema.Cabecera, r.X, r.Y, r.Width, r.Height);
            int anchoT = 190, mitad = r.X + r.Width / 2;
            Rectangle rt = new Rectangle(mitad - anchoT / 2, r.Y + 8, anchoT, 64);
            Tema.Escribir(g, f[1], Tema.Grande, Tema.Texto, new Rectangle(r.X + 12, rt.Y, rt.X - r.X - 20, rt.Height), Alin.Derecha);
            Tema.Escribir(g, f[2], Tema.Grande, Tema.Texto, new Rectangle(rt.Right + 8, rt.Y, r.Right - rt.Right - 20, rt.Height), Alin.Izquierda);
            string est = f[5];
            bool hay = est != "pre" && !(f[3] == "" && f[4] == "");
            Tema.Escribir(g, hay ? f[3] + " - " + f[4] : "vs", Tema.Enorme, est == "in" ? Tema.EnJuego : Tema.Texto, rt, Alin.Centro);
            Rectangle re = new Rectangle(mitad - 90, rt.Bottom + 4, 180, 30);
            if (est == "in")
            {
                Tema.Rect(g, Tema.EnJuego, re.X, re.Y, re.Width, re.Height);
                Tema.Escribir(g, f[6], Tema.NormalN, Color.Black, re, Alin.Centro);
            }
            else Tema.Escribir(g, f[6], Tema.NormalN, est == "x" ? Tema.Roja : Tema.Gris, re, Alin.Centro);
            Tema.Escribir(g, f[7], Tema.Pequena, Tema.Gris, new Rectangle(r.X + 12, re.Bottom + 6, r.Width - 24, 26), Alin.Centro);
        }

        // E lado icono minuto texto   (lado L = local a la izquierda, V = visitante a la derecha)
        void DibujarEvento(Graphics g, Fila f, Rectangle r)
        {
            bool vis = f[1] == "V";
            int t = 24, yi = r.Y + (r.Height - t) / 2;
            if (!vis)
            {
                Icono(g, f[2], r.X + 14, yi, t);
                Tema.Escribir(g, f[3], Tema.NormalN, Tema.Acento, new Rectangle(r.X + 46, r.Y, 62, r.Height), Alin.Izquierda);
                Tema.Escribir(g, f[4], Tema.Normal, Tema.Texto, new Rectangle(r.X + 110, r.Y, r.Width - 120, r.Height), Alin.Izquierda);
            }
            else
            {
                Icono(g, f[2], r.Right - 14 - t, yi, t);
                Tema.Escribir(g, f[3], Tema.NormalN, Tema.Acento, new Rectangle(r.Right - 108, r.Y, 62, r.Height), Alin.Derecha);
                Tema.Escribir(g, f[4], Tema.Normal, Tema.Texto, new Rectangle(r.X + 10, r.Y, r.Width - 120, r.Height), Alin.Derecha);
            }
        }

        static void Icono(Graphics g, string tipo, int x, int y, int t)
        {
            switch (tipo)
            {
                case "A":
                case "R":
                    g.FillRectangle(Tema.Pincel(tipo == "A" ? Tema.Amarilla : Tema.Roja), x + t / 4, y, t / 2 + 1, t);
                    break;
                case "C":
                    g.FillPolygon(Tema.Pincel(Tema.EnJuego), new Point[] { new Point(x, y + t / 2 - 2), new Point(x + t / 2 - 1, y + t / 2 - 2), new Point(x + t / 4, y) });
                    g.FillPolygon(Tema.Pincel(Tema.Roja), new Point[] { new Point(x + t / 2 + 1, y + t / 2 + 2), new Point(x + t, y + t / 2 + 2), new Point(x + 3 * t / 4, y + t) });
                    break;
                case "M":
                    g.FillEllipse(Tema.Pincel(Tema.GrisOscuro), x, y, t, t);
                    using (Pen p = new Pen(Tema.Roja, 3))
                    {
                        g.DrawLine(p, x + 5, y + 5, x + t - 5, y + t - 5);
                        g.DrawLine(p, x + t - 5, y + 5, x + 5, y + t - 5);
                    }
                    break;
                default: // goles: G normal, P penalti, O en propia
                    g.FillEllipse(Tema.Pincel(Color.White), x, y, t, t);
                    using (Pen p = new Pen(tipo == "O" ? Tema.Roja : Color.Black, tipo == "O" ? 3 : 1))
                        g.DrawEllipse(p, x, y, t - 1, t - 1);
                    int c = t / 3;
                    g.FillEllipse(Tema.Pincel(Color.Black), x + c, y + c, t - 2 * c, t - 2 * c);
                    break;
            }
        }

        // K valorLocal etiqueta valorVisitante
        void DibujarStat(Graphics g, Fila f, Rectangle r)
        {
            int m = 16;
            Rectangle arriba = new Rectangle(r.X + m, r.Y + 4, r.Width - 2 * m, 28);
            Tema.Escribir(g, f[1], Tema.NormalN, Tema.Texto, arriba, Alin.Izquierda);
            Tema.Escribir(g, f[2], Tema.Normal, Tema.Gris, new Rectangle(arriba.X + 80, arriba.Y, arriba.Width - 160, arriba.Height), Alin.Centro);
            Tema.Escribir(g, f[3], Tema.NormalN, Tema.Texto, arriba, Alin.Derecha);
            float a = Tema.Numero(f[1]), b = Tema.Numero(f[3]);
            int yb = r.Y + 36, hb = 8, w = r.Width - 2 * m;
            if (a + b <= 0) { Tema.Rect(g, Tema.Linea, r.X + m, yb, w, hb); return; }
            int wa = (int)(w * a / (a + b));
            Tema.Rect(g, Tema.Local, r.X + m, yb, wa, hb);
            Tema.Rect(g, Tema.Visitante, r.X + m + wa + 2, yb, w - wa - 2, hb);
        }

        // T/F/B nombre col1 col2 ...
        void DibujarTabla(Graphics g, Fila f, Rectangle r)
        {
            bool cab = f.Tipo == Tipo.TablaCab, tot = f.Tipo == Tipo.TablaTotal;
            if (cab) Tema.Rect(g, Tema.Barra, r.X, r.Y, r.Width, r.Height);
            if (tot) Tema.Rect(g, Tema.Cabecera, r.X, r.Y, r.Width, r.Height);
            Font fu = cab ? Tema.PequenaN : tot ? Tema.NormalN : Tema.Normal;
            Color col = cab ? Tema.Gris : Tema.Texto;
            int x = r.Right - 6;
            int[] an = f.Anchos ?? new int[0];
            for (int c = an.Length - 1; c >= 1; c--)
            {
                Tema.Escribir(g, f[c + 1], fu, col, new Rectangle(x - an[c], r.Y, an[c] - 4, r.Height), Alin.Derecha);
                x -= an[c];
            }
            Tema.Escribir(g, f[1], tot ? Tema.NormalN : fu, tot ? Tema.Acento : col, new Rectangle(r.X + 14, r.Y, x - r.X - 18, r.Height), Alin.Izquierda);
        }
    }
}
