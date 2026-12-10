// Descarga de datos del servidor (Worker de Cloudflare, ruta /deportes).
// El servidor responde texto plano: una línea por dato y campos separados por tabuladores.
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Reflection;
using System.Text;

namespace Deportes
{
    public static class Api
    {
        public static string Servidor = "http://resultadosce.cocute.workers.dev";
        public static int Refresco = 45; // segundos entre actualizaciones si hay partidos en juego

        public static string Carpeta
        {
            get { return Path.GetDirectoryName(Assembly.GetExecutingAssembly().GetName().CodeBase).Replace("file:///", "").Replace("file:", ""); }
        }

        // Lee Resultados.ini (junto al .exe): servidor=..., refresco=...
        public static void LeerConfig()
        {
            try
            {
                string ini = Path.Combine(Carpeta, "Resultados.ini");
                if (!File.Exists(ini)) return;
                using (StreamReader r = new StreamReader(ini, Encoding.UTF8))
                {
                    string l;
                    while ((l = r.ReadLine()) != null)
                    {
                        l = l.Trim();
                        if (l.Length == 0 || l[0] == '#' || l[0] == ';') continue;
                        int i = l.IndexOf('=');
                        if (i < 0) continue;
                        string k = l.Substring(0, i).Trim().ToLower(), v = l.Substring(i + 1).Trim();
                        if (k == "servidor" && v.Length > 0) Servidor = v.TrimEnd('/');
                        else if (k == "refresco") { try { Refresco = Math.Max(15, int.Parse(v)); } catch { } }
                    }
                }
            }
            catch { }
        }

        // Devuelve las líneas ya partidas en campos. Si falla con http prueba https (y al revés) y recuerda el que funciona.
        public static List<string[]> Pedir(string ruta)
        {
            try { return Partir(Descargar(Servidor + ruta)); }
            catch (Exception primero)
            {
                string otro = null;
                if (Servidor.StartsWith("http://")) otro = "https://" + Servidor.Substring(7);
                else if (Servidor.StartsWith("https://")) otro = "http://" + Servidor.Substring(8);
                if (otro == null) throw;
                try
                {
                    List<string[]> r = Partir(Descargar(otro + ruta));
                    Servidor = otro;
                    return r;
                }
                catch { throw primero; }
            }
        }

        static string Descargar(string url)
        {
            HttpWebRequest req = (HttpWebRequest)WebRequest.Create(url);
            req.Timeout = 25000;
            req.ReadWriteTimeout = 25000;
            req.KeepAlive = false;
            req.UserAgent = "ResultadosCE/1.0";
            HttpWebResponse resp;
            try { resp = (HttpWebResponse)req.GetResponse(); }
            catch (WebException e)
            {
                // El servidor manda el mensaje de error en el cuerpo
                if (e.Response != null)
                {
                    string cuerpo = Leer((HttpWebResponse)e.Response);
                    List<string[]> l = Partir(cuerpo);
                    if (l.Count > 0 && l[0][0] == "X" && l[0].Length > 1) throw new Exception(l[0][1]);
                }
                throw;
            }
            return Leer(resp);
        }

        static string Leer(HttpWebResponse resp)
        {
            try
            {
                using (Stream s = resp.GetResponseStream())
                using (StreamReader r = new StreamReader(s, Encoding.UTF8))
                    return r.ReadToEnd();
            }
            finally { resp.Close(); }
        }

        static List<string[]> Partir(string texto)
        {
            List<string[]> l = new List<string[]>();
            foreach (string linea in texto.Split('\n'))
            {
                string x = linea.TrimEnd('\r');
                if (x.Length > 0) l.Add(x.Split('\t'));
            }
            return l;
        }

        public static string Campo(string[] c, int i)
        {
            return i < c.Length ? c[i] : "";
        }
    }
}
