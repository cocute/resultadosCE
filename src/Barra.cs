// Barra de botones grandes (pensada para el dedo en la pantalla del coche)
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;

namespace Deportes
{
    public delegate void Accion();

    public enum Dibujo { Texto, Izquierda, Derecha, Cerrar, Volver }

    public class Boton
    {
        public string Texto;
        public Rectangle R;
        public bool Activo, Punto;
        public Accion Al;          // null = solo es una etiqueta
        public Dibujo Dibujo = Dibujo.Texto;
        public Font Fuente;
        public Alin Alin = Alin.Centro;
        public Color ColorTexto = Tema.Texto;

        public Boton(string texto, Accion al) { Texto = texto; Al = al; }
    }

    public class Barra : Control
    {
        public List<Boton> Botones = new List<Boton>();
        Boton pulsado;
        Bitmap buf;

        public Barra() { BackColor = Tema.Barra; }

        protected override void OnMouseDown(MouseEventArgs e)
        {
            pulsado = null;
            foreach (Boton b in Botones)
                if (b.Al != null && b.R.Contains(e.X, e.Y)) pulsado = b;
            Invalidate();
        }

        protected override void OnMouseUp(MouseEventArgs e)
        {
            Boton b = pulsado;
            pulsado = null;
            Invalidate();
            if (b != null && b.R.Contains(e.X, e.Y)) b.Al();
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
                g.Clear(Tema.Barra);
                foreach (Boton b in Botones) Pintar(g, b);
            }
            e.Graphics.DrawImage(buf, 0, 0);
        }

        void Pintar(Graphics g, Boton b)
        {
            Rectangle r = b.R;
            Color texto = b.ColorTexto;
            if (b.Al != null)
            {
                Color fondo = b == pulsado ? Tema.Pulsado : b.Activo ? Tema.Acento : Tema.Boton;
                Tema.Rect(g, fondo, r.X, r.Y, r.Width, r.Height);
                if (b.Activo) texto = Color.Black;
            }
            int cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, t = Math.Min(12, r.Height / 4);
            switch (b.Dibujo)
            {
                case Dibujo.Izquierda:
                    g.FillPolygon(Tema.Pincel(texto), new Point[] { new Point(cx + t / 2, cy - t), new Point(cx + t / 2, cy + t), new Point(cx - t, cy) });
                    break;
                case Dibujo.Derecha:
                    g.FillPolygon(Tema.Pincel(texto), new Point[] { new Point(cx - t / 2, cy - t), new Point(cx - t / 2, cy + t), new Point(cx + t, cy) });
                    break;
                case Dibujo.Cerrar:
                    using (Pen p = new Pen(texto, 4))
                    {
                        g.DrawLine(p, cx - t, cy - t, cx + t, cy + t);
                        g.DrawLine(p, cx + t, cy - t, cx - t, cy + t);
                    }
                    break;
                case Dibujo.Volver:
                    g.FillPolygon(Tema.Pincel(texto), new Point[] { new Point(r.X + 14 + 3 * t / 2, cy - t), new Point(r.X + 14 + 3 * t / 2, cy + t), new Point(r.X + 14, cy) });
                    Tema.Escribir(g, b.Texto, b.Fuente ?? Tema.NormalN, texto, new Rectangle(r.X + 20 + 2 * t, r.Y, r.Width - 24 - 2 * t, r.Height), Alin.Izquierda);
                    break;
                default:
                    Rectangle rt = new Rectangle(r.X + 6, r.Y, r.Width - 12, r.Height);
                    Tema.Escribir(g, b.Texto, b.Fuente ?? Tema.NormalN, texto, rt, b.Alin);
                    break;
            }
            if (b.Punto) g.FillEllipse(Tema.Pincel(Tema.EnJuego), r.Right - 13, r.Y + 5, 9, 9);
        }
    }
}
