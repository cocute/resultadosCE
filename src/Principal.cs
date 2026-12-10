// Ventana principal: pestañas de ligas, cambio de día, lista de partidos y detalle.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Threading;
using System.Windows.Forms;

namespace Deportes
{
    public class Principal : Form
    {
        static readonly string[] Claves = { "esp.1", "esp.2", "eng.1", "fra.1", "ita.1", "nba" };
        static readonly string[] Pestanas = { "LALIGA", "2ª DIV.", "PREMIER", "LIGUE 1", "SERIE A", "NBA" };
        static readonly string[] Nombres = { "LaLiga", "Segunda División", "Premier League", "Ligue 1", "Serie A", "NBA" };

        public int Liga, Dia, AbrirAlCargar = -1, Bajar;
        public Size Ventana = Size.Empty;

        Barra barra = new Barra(), pie = new Barra();
        Lista lista = new Lista();
        System.Windows.Forms.Timer reloj = new System.Windows.Forms.Timer();

        // Datos de la jornada
        Dictionary<string, List<string[]>> partidos = new Dictionary<string, List<string[]>>();
        Dictionary<string, bool> errores = new Dictionary<string, bool>();
        string fechaLarga = "", fechaCorta = "Hoy", actualizado = "", error = null;
        bool cargando, hayDatos;
        int peticion, segundos;

        // Detalle abierto
        bool enDetalle, detalleEnJuego;
        string detLiga, detId;
        int despLista;

        delegate void Tarea();

        public Principal()
        {
            Text = "Resultados";
            FormBorderStyle = FormBorderStyle.None;
            BackColor = Tema.Fondo;
            Controls.Add(lista);
            Controls.Add(barra);
            Controls.Add(pie);
            lista.Pulsada += new FilaPulsada(FilaPulsada);
            lista.KeyDown += new KeyEventHandler(Tecla);
            reloj.Interval = 1000;
            reloj.Tick += new EventHandler(Tic);
        }

        protected override void OnLoad(EventArgs e)
        {
            base.OnLoad(e);
            if (Liga < 0 || Liga >= Claves.Length) Liga = 0;
            if (Ventana != Size.Empty) Bounds = new Rectangle(0, 0, Ventana.Width, Ventana.Height);
            else
            {
                Bounds = Screen.PrimaryScreen.Bounds;
                if (Environment.OSVersion.Platform == PlatformID.WinCE) WindowState = FormWindowState.Maximized;
            }
            Colocar();
            reloj.Enabled = true;
            CargarJornada(false);
            lista.Focus();
        }

        protected override void OnResize(EventArgs e) { base.OnResize(e); Colocar(); }

        // ------------------------------------------------------------ disposición

        void Colocar()
        {
            int W = ClientSize.Width, H = ClientSize.Height;
            if (W <= 0 || H <= 0) return;
            int hb = Math.Max(56, H / 9), hp = 28;
            barra.Bounds = new Rectangle(0, 0, W, hb);
            pie.Bounds = new Rectangle(0, H - hp, W, hp);
            lista.Bounds = new Rectangle(0, hb, W, H - hb - hp);
            lista.AnchoBarra = Math.Max(48, W / 16);
            MontarBarra();
            MontarPie();
        }

        void MontarBarra()
        {
            List<Boton> b = new List<Boton>();
            int W = barra.Width, H = barra.Height, m = 4, alto = H - 2 * m;
            int cerrar = Math.Max(52, H);
            Boton x = new Boton("", new Accion(Salir));
            x.Dibujo = Dibujo.Cerrar;
            x.R = new Rectangle(W - cerrar - m, m, cerrar, alto);
            int act = 62;
            Boton r = new Boton("ACT.", new Accion(Recargar));
            r.R = new Rectangle(x.R.X - act - m, m, act, alto);
            if (cargando) r.Texto = "...";

            if (enDetalle)
            {
                Boton v = new Boton("VOLVER", new Accion(Volver));
                v.Dibujo = Dibujo.Volver;
                v.R = new Rectangle(m, m, 150, alto);
                Boton t = new Boton(Nombres[Liga], null);
                t.Fuente = Tema.Grande;
                t.R = new Rectangle(v.R.Right + m, m, r.R.X - v.R.Right - 2 * m, alto);
                b.Add(v); b.Add(t);
            }
            else
            {
                int flecha = 46, fecha = Math.Max(84, W / 10);
                Boton der = new Boton("", new Accion(DiaSiguiente));
                der.Dibujo = Dibujo.Derecha;
                der.R = new Rectangle(r.R.X - flecha - m * 3, m, flecha, alto);
                Boton f = new Boton(fechaCorta, new Accion(Hoy));
                f.R = new Rectangle(der.R.X - fecha - m, m, fecha, alto);
                f.Fuente = Tema.NormalN;
                Boton izq = new Boton("", new Accion(DiaAnterior));
                izq.Dibujo = Dibujo.Izquierda;
                izq.R = new Rectangle(f.R.X - flecha - m, m, flecha, alto);
                int disp = izq.R.X - 3 * m, ancho = disp / Claves.Length;
                for (int i = 0; i < Claves.Length; i++)
                {
                    int n = i;
                    Boton p = new Boton(Pestanas[i], new Accion(delegate { CambiarLiga(n); }));
                    p.R = new Rectangle(m + i * ancho, m, ancho - m, alto);
                    p.Activo = i == Liga;
                    p.Punto = EnJuego(Claves[i]) > 0;
                    p.Fuente = ancho < 90 ? Tema.PequenaN : Tema.NormalN;
                    b.Add(p);
                }
                b.Add(izq); b.Add(f); b.Add(der);
            }
            b.Add(r); b.Add(x);
            barra.Botones = b;
            barra.Invalidate();
        }

        void MontarPie()
        {
            string t;
            if (cargando) t = "Cargando...";
            else if (error != null) t = "Sin conexión: " + error;
            else if (!hayDatos) t = "";
            else
            {
                t = fechaLarga + "   ·   Actualizado " + actualizado;
                int n = 0;
                foreach (string k in Claves) n += EnJuego(k);
                if (n > 0) t += "   ·   " + n + (n == 1 ? " partido en juego" : " partidos en juego");
            }
            Boton e = new Boton(t, null);
            e.R = new Rectangle(4, 0, pie.Width - 8, pie.Height);
            e.Fuente = Tema.Pequena;
            e.Alin = Alin.Izquierda;
            e.ColorTexto = error != null ? Tema.Roja : Tema.Gris;
            pie.Botones = new List<Boton>(new Boton[] { e });
            pie.Invalidate();
        }

        int EnJuego(string clave)
        {
            List<string[]> l;
            if (!partidos.TryGetValue(clave, out l)) return 0;
            int n = 0;
            foreach (string[] p in l) if (Api.Campo(p, 2) == "in") n++;
            return n;
        }

        // ------------------------------------------------------------ acciones

        void Salir() { reloj.Enabled = false; Close(); }
        void CambiarLiga(int i) { Liga = i; MostrarLista(0); MontarBarra(); }
        void DiaAnterior() { Dia--; CargarJornada(false); }
        void DiaSiguiente() { Dia++; CargarJornada(false); }
        void Hoy() { Dia = 0; CargarJornada(false); }
        void Recargar() { if (enDetalle) CargarDetalle(false); else CargarJornada(false); }

        void Volver()
        {
            enDetalle = false;
            peticion++;
            cargando = false;
            MontarBarra();
            MostrarLista(despLista);
            MontarPie();
        }

        void Tecla(object s, KeyEventArgs e)
        {
            if (e.KeyCode == Keys.Escape || e.KeyCode == Keys.Back) { if (enDetalle) Volver(); }
            else if (!enDetalle && e.KeyCode == Keys.Left) CambiarLiga((Liga + Claves.Length - 1) % Claves.Length);
            else if (!enDetalle && e.KeyCode == Keys.Right) CambiarLiga((Liga + 1) % Claves.Length);
        }

        void FilaPulsada(Fila f)
        {
            if (f.Tipo != Tipo.Partido || enDetalle) return;
            despLista = lista.Desplazamiento;
            detLiga = (string)f.Dato;
            detId = f[1];
            detalleEnJuego = false;
            enDetalle = true;
            MontarBarra();
            lista.Poner(Mensaje("Cargando partido..."), 0);
            CargarDetalle(false);
        }

        // Actualización automática: cada "refresco" segundos si hay partidos en juego, si no cada 5 minutos
        void Tic(object s, EventArgs e)
        {
            if (cargando) return;
            segundos++;
            if (enDetalle)
            {
                if (detalleEnJuego && segundos >= Api.Refresco) CargarDetalle(true);
                return;
            }
            bool vivo = false;
            foreach (string k in Claves) if (EnJuego(k) > 0) vivo = true;
            if ((vivo && segundos >= Api.Refresco) || segundos >= 300 || (error != null && segundos >= 30)) CargarJornada(true);
        }

        // ------------------------------------------------------------ carga en segundo plano

        void Ejecutar(Tarea t)
        {
            try { Invoke(new EventHandler(delegate(object s, EventArgs e) { t(); })); }
            catch { }
        }

        void EnHilo(string ruta, int n, ResultadoCarga fin)
        {
            Thread h = new Thread(new ThreadStart(delegate
            {
                List<string[]> r = null;
                string err = null;
                try { r = Api.Pedir(ruta); }
                catch (Exception ex) { err = ex.Message; }
                Ejecutar(delegate
                {
                    if (n != peticion) return;
                    cargando = false;
                    segundos = 0;
                    fin(r, err);
                    MontarBarra();
                    MontarPie();
                });
            }));
            h.IsBackground = true;
            h.Start();
        }

        delegate void ResultadoCarga(List<string[]> datos, string error);

        void CargarJornada(bool silencioso)
        {
            int n = ++peticion;
            cargando = true;
            segundos = 0;
            if (!silencioso)
            {
                hayDatos = false;
                partidos.Clear();
                lista.Poner(Mensaje("Cargando resultados..."), 0);
            }
            MontarBarra();
            MontarPie();
            int dia = Dia;
            EnHilo("/deportes?dia=" + dia, n, delegate(List<string[]> r, string err)
            {
                if (err != null)
                {
                    error = err;
                    if (!hayDatos) lista.Poner(Mensaje("No se pudieron descargar los resultados.\n" + err + "\n\nComprueba la conexión a Internet y la dirección del servidor en Resultados.ini."), 0);
                    return;
                }
                error = null;
                Procesar(r);
                MostrarLista(silencioso ? lista.Desplazamiento : 0);
                if (AbrirAlCargar >= 0)
                {
                    List<string[]> l;
                    if (partidos.TryGetValue(Claves[Liga], out l) && AbrirAlCargar < l.Count)
                    {
                        Fila f = new Fila(Tipo.Partido, l[AbrirAlCargar], 0);
                        f.Dato = Claves[Liga];
                        AbrirAlCargar = -1;
                        FilaPulsada(f);
                    }
                    AbrirAlCargar = -1;
                }
            });
        }

        void Procesar(List<string[]> r)
        {
            partidos.Clear();
            errores.Clear();
            string actual = null;
            foreach (string[] c in r)
            {
                switch (c[0])
                {
                    case "D":
                        fechaLarga = Api.Campo(c, 1);
                        fechaCorta = Api.Campo(c, 2);
                        actualizado = Api.Campo(c, 4);
                        break;
                    case "L":
                        actual = Api.Campo(c, 1);
                        partidos[actual] = new List<string[]>();
                        if (Api.Campo(c, 3) == "error") errores[actual] = true;
                        break;
                    case "P":
                        if (actual != null) partidos[actual].Add(c);
                        break;
                }
            }
            hayDatos = true;
        }

        void MostrarLista(int desp)
        {
            if (enDetalle) return;
            if (!hayDatos) { if (!cargando) lista.Poner(Mensaje(error == null ? "" : "Sin datos."), 0); return; }
            string k = Claves[Liga];
            List<Fila> filas = new List<Fila>();
            List<string[]> l;
            if (errores.ContainsKey(k)) filas.Add(new Fila(Tipo.Texto, "No se pudieron cargar los partidos de " + Nombres[Liga] + ". Pulsa ACT. para reintentar.", 70));
            else if (!partidos.TryGetValue(k, out l) || l.Count == 0)
                filas.Add(new Fila(Tipo.Texto, "No hay partidos de " + Nombres[Liga] + " este día.\nUsa las flechas para cambiar de día.", 70));
            else
                foreach (string[] p in l)
                {
                    Fila f = new Fila(Tipo.Partido, p, Math.Max(62, lista.Height / 6));
                    f.Dato = k;
                    filas.Add(f);
                }
            lista.Poner(filas, desp);
        }

        void CargarDetalle(bool silencioso)
        {
            int n = ++peticion;
            cargando = true;
            segundos = 0;
            MontarBarra();
            MontarPie();
            for (int i = 0; i < Claves.Length; i++) if (Claves[i] == detLiga) Liga = i;
            EnHilo("/deportes/partido?liga=" + detLiga + "&id=" + detId, n, delegate(List<string[]> r, string err)
            {
                if (!enDetalle) return;
                if (err != null)
                {
                    error = err;
                    if (!silencioso) lista.Poner(Mensaje("No se pudo cargar el partido.\n" + err), 0);
                    return;
                }
                error = null;
                List<Fila> filas = new List<Fila>();
                foreach (string[] c in r)
                {
                    switch (c[0])
                    {
                        case "H":
                            filas.Add(new Fila(Tipo.Marcador, c, 146));
                            detalleEnJuego = Api.Campo(c, 5) == "in";
                            break;
                        case "S": filas.Add(new Fila(Tipo.Seccion, c, 40)); break;
                        case "E": filas.Add(new Fila(Tipo.Evento, c, 42)); break;
                        case "K": filas.Add(new Fila(Tipo.Stat, c, 52)); break;
                        case "T": filas.Add(new Fila(Tipo.TablaCab, c, 32)); break;
                        case "F": filas.Add(new Fila(Tipo.TablaFila, c, 34)); break;
                        case "B": filas.Add(new Fila(Tipo.TablaTotal, c, 34)); break;
                        case "X": filas.Add(new Fila(Tipo.Texto, c, 56)); break;
                    }
                }
                lista.Poner(filas, silencioso ? lista.Desplazamiento : Bajar);
                Bajar = 0;
            });
        }

        static List<Fila> Mensaje(string texto)
        {
            List<Fila> l = new List<Fila>();
            if (texto.Length > 0) l.Add(new Fila(Tipo.Texto, texto, 160));
            return l;
        }
    }
}
