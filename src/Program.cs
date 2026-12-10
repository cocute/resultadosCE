using System;
using System.Windows.Forms;

namespace Deportes
{
    static class Program
    {
        // Opciones (para pruebas): -liga N  -dia N  -abrir N  -bajar PIXELES  -ventana 800x480
        [MTAThread]
        static void Main(string[] args)
        {
            Api.LeerConfig();
            Principal f = new Principal();
            for (int i = 0; i + 1 < args.Length; i++)
            {
                string a = args[i].ToLower(), v = args[i + 1];
                try
                {
                    if (a == "-liga") f.Liga = int.Parse(v);
                    else if (a == "-dia") f.Dia = int.Parse(v);
                    else if (a == "-abrir") f.AbrirAlCargar = int.Parse(v);
                    else if (a == "-bajar") f.Bajar = int.Parse(v);
                    else if (a == "-ventana")
                    {
                        string[] p = v.ToLower().Split('x');
                        f.Ventana = new System.Drawing.Size(int.Parse(p[0]), int.Parse(p[1]));
                    }
                    else if (a == "-servidor") Api.Servidor = v.TrimEnd('/');
                }
                catch { }
            }
            Application.Run(f);
        }
    }
}
