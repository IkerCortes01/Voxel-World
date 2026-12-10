// ============================================================================
// CONSTRUCTOR DEL COLIBRI -- atlas, malla, OBJ, vistas previas y verificacion
// ============================================================================
// Lee "AI simulator/23_COLIBRI_ANATOMIA.json" (seccion modelo_3d) y produce:
//
//   resourcepacks/Modelos/Animales/Colibri/partes/<pieza>.png   cada pieza suelta
//   resourcepacks/Modelos/Animales/Colibri/colibri_atlas.png    atlas del motor
//   resourcepacks/Modelos/Animales/Colibri/colibri_atlas.json   UV de cada pieza
//   resourcepacks/Modelos/Animales/Colibri/colibri_<postura>.obj/.mtl
//   resourcepacks/Modelos/Animales/Colibri/vistas/<postura>.png
//
// Es C# de .NET Framework para poder correr en una maquina sin compilador de
// C++: PowerShell lo compila al vuelo (ver ConstruirColibri.ps1).
//
// LA TEXTURA FUENTE YA TRAE ALFA. Cada pieza es una isla opaca sobre un fondo
// transparente; las piezas se sacan por componentes conexas del alfa, nunca
// recortando rectangulos a ojo (varias cajas se solapan).
// ============================================================================

using System;
using System.Collections;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

public static class ColibriConstructor
{
    static readonly CultureInfo CI = CultureInfo.InvariantCulture;
    static StringBuilder Log = new StringBuilder();
    static void L(string f, params object[] a) { Log.AppendLine(string.Format(CI, f, a)); }

    // ------------------------------------------------------------------ JSON
    static Dictionary<string, object> O(object o, string k) { return (Dictionary<string, object>)((Dictionary<string, object>)o)[k]; }
    static object G(object o, string k) { return ((Dictionary<string, object>)o)[k]; }
    static bool Has(object o, string k) { return ((Dictionary<string, object>)o).ContainsKey(k); }
    static double D(object o) { return Convert.ToDouble(o, CI); }
    static double D(object o, string k) { return D(G(o, k)); }
    static IList Lista(object o) { return (IList)o; }
    static double[] A(object o) { var l = Lista(o); var r = new double[l.Count]; for (int i = 0; i < l.Count; i++) r[i] = D(l[i]); return r; }
    static double[] A(object o, string k) { return A(G(o, k)); }

    // --------------------------------------------------------------- Vectores
    struct V3
    {
        public double X, Y, Z;
        public V3(double x, double y, double z) { X = x; Y = y; Z = z; }
        public static V3 operator +(V3 a, V3 b) { return new V3(a.X + b.X, a.Y + b.Y, a.Z + b.Z); }
        public static V3 operator -(V3 a, V3 b) { return new V3(a.X - b.X, a.Y - b.Y, a.Z - b.Z); }
        public static V3 operator *(V3 a, double s) { return new V3(a.X * s, a.Y * s, a.Z * s); }
        public static V3 operator -(V3 a) { return new V3(-a.X, -a.Y, -a.Z); }
        public double Dot(V3 b) { return X * b.X + Y * b.Y + Z * b.Z; }
        public V3 Cross(V3 b) { return new V3(Y * b.Z - Z * b.Y, Z * b.X - X * b.Z, X * b.Y - Y * b.X); }
        public double Len() { return Math.Sqrt(Dot(this)); }
        public V3 N() { double l = Len(); return l > 1e-12 ? this * (1.0 / l) : new V3(0, 1, 0); }
    }
    static V3 V(double[] a) { return new V3(a[0], a[1], a[2]); }
    static V3 RotX(V3 p, V3 piv, double deg)
    {
        double t = deg * Math.PI / 180, c = Math.Cos(t), s = Math.Sin(t);
        var q = p - piv;
        return piv + new V3(q.X, q.Y * c - q.Z * s, q.Y * s + q.Z * c);
    }
    static V3 RotXv(V3 n, double deg) { return RotX(n, new V3(0, 0, 0), deg); }
    static V3 RotY(V3 p, double deg)
    {
        double t = deg * Math.PI / 180, c = Math.Cos(t), s = Math.Sin(t);
        return new V3(p.X * c + p.Z * s, p.Y, -p.X * s + p.Z * c);
    }

    // ------------------------------------------------------------------ Malla
    class Vert { public V3 P, N; public double U, Vv; public string Pieza; }
    class Tri { public Vert A, B, C; public bool DobleCara; public double Alfa = 1.0; public string Grupo; }
    class Malla
    {
        public List<Tri> Tris = new List<Tri>();
        public void Add(Vert a, Vert b, Vert c, bool doble, string grupo, double alfa = 1.0)
        { Tris.Add(new Tri { A = a, B = b, C = c, DobleCara = doble, Grupo = grupo, Alfa = alfa }); }
    }
    static Vert Vx(V3 p, V3 n, double u, double v, string pieza) { return new Vert { P = p, N = n, U = u, Vv = v, Pieza = pieza }; }

    // ------------------------------------------------------------ Atlas fuente
    static int SW, SH, SStride; static byte[] SPx; static int[] SLab;

    static void CargarFuente(string path)
    {
        var bmp = new Bitmap(path);
        SW = bmp.Width; SH = bmp.Height;
        var d = bmp.LockBits(new Rectangle(0, 0, SW, SH), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        SStride = d.Stride; SPx = new byte[SStride * SH];
        Marshal.Copy(d.Scan0, SPx, 0, SPx.Length);
        bmp.UnlockBits(d); bmp.Dispose();
        // islas por componentes conexas del alfa (umbral 128, 4-vecindad)
        SLab = new int[SW * SH]; int next = 0; var st = new Stack<int>();
        for (int p = 0; p < SW * SH; p++)
        {
            if (SLab[p] != 0 || Alfa(p % SW, p / SW) < 128) continue;
            next++; SLab[p] = next; st.Push(p);
            while (st.Count > 0)
            {
                int q = st.Pop(), x = q % SW, y = q / SW;
                if (x > 0) Visitar(x - 1, y, next, st);
                if (x < SW - 1) Visitar(x + 1, y, next, st);
                if (y > 0) Visitar(x, y - 1, next, st);
                if (y < SH - 1) Visitar(x, y + 1, next, st);
            }
        }
        L("Atlas fuente {0}x{1}: {2} islas opacas (incluidas las de menos de 150 px)", SW, SH, next);
    }
    static void Visitar(int x, int y, int lab, Stack<int> st)
    {
        int r = y * SW + x;
        if (SLab[r] == 0 && Alfa(x, y) >= 128) { SLab[r] = lab; st.Push(r); }
    }
    static byte Alfa(int x, int y) { return SPx[y * SStride + x * 4 + 3]; }

    // Pixel de una pieza: RGBA; fuera de su isla, transparente. Los pixeles de
    // borde semitransparentes (isla 0) se conservan solo si tocan la isla.
    static void PixelPieza(int x, int y, int isla, out byte b, out byte g, out byte r, out byte a)
    {
        int i = y * SStride + x * 4;
        b = SPx[i]; g = SPx[i + 1]; r = SPx[i + 2]; a = SPx[i + 3];
        int l = SLab[y * SW + x];
        if (l == isla) return;
        if (l != 0) { a = 0; return; }
        bool toca = false;
        for (int dy = -1; dy <= 1 && !toca; dy++) for (int dx = -1; dx <= 1; dx++)
        {
            int xx = x + dx, yy = y + dy;
            if (xx >= 0 && yy >= 0 && xx < SW && yy < SH && SLab[yy * SW + xx] == isla) { toca = true; break; }
        }
        if (!toca) a = 0;
    }

    class Pieza { public string Id; public int Isla, X0, Y0, X1, Y1; public bool Usada; public int CX, CY, CW, CH; public long Opacos; }

    static void GuardarPNG(int w, int h, byte[] buf, string path)
    {
        var b = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        for (int y = 0; y < h; y++) Marshal.Copy(buf, y * w * 4, d.Scan0 + y * d.Stride, w * 4);
        b.UnlockBits(d); b.Save(path, ImageFormat.Png); b.Dispose();
    }

    static void CortarPartes(List<Pieza> piezas, string dir)
    {
        Directory.CreateDirectory(dir);
        foreach (var p in piezas)
        {
            int w = p.X1 - p.X0 + 1, h = p.Y1 - p.Y0 + 1;
            var buf = new byte[w * h * 4]; long n = 0;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
            {
                byte b, g, r, a; PixelPieza(p.X0 + x, p.Y0 + y, p.Isla, out b, out g, out r, out a);
                int o = (y * w + x) * 4; buf[o] = b; buf[o + 1] = g; buf[o + 2] = r; buf[o + 3] = a;
                if (SLab[(p.Y0 + y) * SW + p.X0 + x] == p.Isla) n++;
            }
            p.Opacos = n;
            if (n == 0) throw new Exception("La pieza '" + p.Id + "' no contiene su isla " + p.Isla + ": el JSON y la textura no coinciden.");
            GuardarPNG(w, h, buf, Path.Combine(dir, p.Id + ".png"));
        }
        L("Partes sueltas: {0} PNG en {1}", piezas.Count, dir);
    }

    // ------------------------------------------------------------ Atlas motor
    static int AW, AH; static byte[] APx; static double AEsc; static int APad;

    static void Empaquetar(List<Pieza> piezas, int w, int h, double esc, int pad, string png, string mapa)
    {
        AW = w; AH = h; AEsc = esc; APad = pad; APx = new byte[w * h * 4];
        var usadas = piezas.FindAll(p => p.Usada);
        foreach (var p in usadas) { p.CW = (int)Math.Ceiling((p.X1 - p.X0 + 1) * esc) + 2 * pad; p.CH = (int)Math.Ceiling((p.Y1 - p.Y0 + 1) * esc) + 2 * pad; }
        usadas.Sort((a, b) => b.CH.CompareTo(a.CH));
        int cx = 0, cy = 0, fila = 0;
        foreach (var p in usadas)
        {
            if (cx + p.CW > w) { cx = 0; cy += fila; fila = 0; }
            if (cy + p.CH > h) throw new Exception("Las piezas usadas no caben en el atlas del motor de " + w + "x" + h + ".");
            p.CX = cx; p.CY = cy; cx += p.CW; fila = Math.Max(fila, p.CH);
            // reduccion con alfa premultiplicado (caja de 1/esc x 1/esc)
            int iw = p.CW - 2 * pad, ih = p.CH - 2 * pad; double inv = 1.0 / esc;
            for (int y = 0; y < ih; y++) for (int x = 0; x < iw; x++)
            {
                double sb = 0, sg = 0, sr = 0, sa = 0; int n = 0;
                int sx0 = p.X0 + (int)(x * inv), sy0 = p.Y0 + (int)(y * inv);
                int sx1 = Math.Min(p.X1, p.X0 + (int)((x + 1) * inv) - 1), sy1 = Math.Min(p.Y1, p.Y0 + (int)((y + 1) * inv) - 1);
                for (int yy = sy0; yy <= Math.Max(sy0, sy1); yy++) for (int xx = sx0; xx <= Math.Max(sx0, sx1); xx++)
                {
                    if (xx > p.X1 || yy > p.Y1) continue;
                    byte b, g, r, a; PixelPieza(xx, yy, p.Isla, out b, out g, out r, out a);
                    sb += b * a; sg += g * a; sr += r * a; sa += a; n++;
                }
                int o = ((p.CY + pad + y) * w + p.CX + pad + x) * 4;
                if (sa > 0) { APx[o] = (byte)(sb / sa); APx[o + 1] = (byte)(sg / sa); APx[o + 2] = (byte)(sr / sa); }
                APx[o + 3] = (byte)(n > 0 ? sa / n : 0);
            }
        }
        // sangrado de color hacia los pixeles transparentes: evita halos oscuros
        // al filtrar y al generar mipmaps (el alfa NO se toca)
        // 40 pasadas: las mallas opacas (cabeza, tronco) pueden muestrear unos
        // pixeles fuera de la isla en los bordes de la proyeccion
        for (int it = 0; it < 40; it++)
        {
            var copia = (byte[])APx.Clone(); bool cambio = false;
            for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
            {
                int o = (y * w + x) * 4;
                if (copia[o + 3] > 0 || (copia[o] | copia[o + 1] | copia[o + 2]) != 0) continue;
                int sb = 0, sg = 0, sr = 0, n = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                    int q = (yy * w + xx) * 4;
                    if (copia[q + 3] > 0 || (copia[q] | copia[q + 1] | copia[q + 2]) != 0) { sb += copia[q]; sg += copia[q + 1]; sr += copia[q + 2]; n++; }
                }
                if (n > 0) { APx[o] = (byte)(sb / n); APx[o + 1] = (byte)(sg / n); APx[o + 2] = (byte)(sr / n); if (APx[o] + APx[o + 1] + APx[o + 2] == 0) APx[o] = 1; cambio = true; }
            }
            if (!cambio) break;
        }
        GuardarPNG(w, h, APx, png);

        var sb2 = new StringBuilder();
        sb2.AppendLine("{");
        sb2.AppendLine("  \"_meta\": \"GENERADO por tools/colibri/ConstruirColibri.ps1 a partir de AI simulator/23_COLIBRI_ANATOMIA.json. No editar a mano.\",");
        sb2.AppendFormat(CI, "  \"textura\": \"colibri_atlas.png\",\n  \"px\": [{0}, {1}],\n  \"escala_desde_fuente\": {2},\n  \"origen_uv\": \"arriba-izquierda; v crece hacia abajo (convencion de imagen). Para OpenGL usar 1 - v.\",\n  \"piezas\": {{\n", w, h, esc);
        for (int i = 0; i < usadas.Count; i++)
        {
            var p = usadas[i];
            double u0 = (p.CX + pad) / (double)w, v0 = (p.CY + pad) / (double)h;
            double u1 = (p.CX + p.CW - pad) / (double)w, v1 = (p.CY + p.CH - pad) / (double)h;
            sb2.AppendFormat(CI, "    \"{0}\": {{ \"uv\": [{1:0.000000}, {2:0.000000}, {3:0.000000}, {4:0.000000}], \"px\": [{5}, {6}, {7}, {8}], \"fuente_px\": [{9}, {10}, {11}, {12}] }}{13}\n",
                p.Id, u0, v0, u1, v1, p.CX + pad, p.CY + pad, p.CW - 2 * pad, p.CH - 2 * pad, p.X0, p.Y0, p.X1, p.Y1, i + 1 < usadas.Count ? "," : "");
        }
        sb2.AppendLine("  }");
        sb2.AppendLine("}");
        File.WriteAllText(mapa, sb2.ToString(), new UTF8Encoding(false));
        int ocupado = 0; foreach (var p in usadas) ocupado += p.CW * p.CH;
        L("Atlas del motor {0}x{1} a escala {2}: {3} piezas, ocupacion {4:0}%", w, h, esc, usadas.Count, 100.0 * ocupado / (w * h));
    }

    static Dictionary<string, Pieza> PorId = new Dictionary<string, Pieza>();

    // De pixel del atlas FUENTE a pixel del atlas del MOTOR.
    static void AMotor(string pieza, double u, double v, out double mu, out double mv)
    {
        var p = PorId[pieza];
        if (!p.Usada) throw new Exception("La pieza '" + pieza + "' se usa en la malla pero esta marcada usada=false.");
        mu = p.CX + APad + (u - p.X0) * AEsc;
        mv = p.CY + APad + (v - p.Y0) * AEsc;
    }

    // Semiancho del tronco desenrollado en la fila v (medido del alfa).
    static double[] SemiFila; static double CostFila(int v) { return SemiFila[Math.Max(0, Math.Min(SH - 1, v))]; }
    static void MedirTronco(Pieza cuerpo, double costura)
    {
        SemiFila = new double[SH];
        for (int y = 0; y < SH; y++)
        {
            int a = -1, z = -1;
            for (int x = cuerpo.X0; x <= cuerpo.X1; x++) if (SLab[y * SW + x] == cuerpo.Isla) { if (a < 0) a = x; z = x; }
            // simetrico respecto de la costura: el menor de los dos lados evita
            // muestrear fuera de la isla en el lado mas estrecho
            SemiFila[y] = a < 0 ? 0 : Math.Max(0, Math.Min(costura - a, z - costura));
        }
    }

    // ------------------------------------------------------------- Geometria
    static Dictionary<string, object> M, F;

    static Malla Construir(string postura, Dictionary<string, object> lod, out Dictionary<string, double> medidas)
    {
        var malla = new Malla();
        medidas = new Dictionary<string, double>();
        var pz = O(O(M, "posturas"), postura);
        double incl = D(pz, "inclinacion_cuerpo"), cab = D(pz, "cabeza"), colaInc = D(pz, "cola_inclinacion"), ahue = D(pz, "plumaje_ahuecado");
        string alas = (string)G(pz, "alas"), cola = (string)G(pz, "cola"); bool patas = (bool)G(pz, "patas");
        var partes = O(F, "partes");
        var proy = O(M, "proyecciones");

        // ---- TRONCO
        var tr = O(partes, "tronco"); var se = O(tr, "semiejes_m");
        double rx = D(se, "x") * ahue, ry = D(se, "y") * ahue, hz = D(se, "z");
        double bulto = D(O(tr, "abultamiento_pectoral"), "valor"), pPopa = D(O(tr, "exponente_popa"), "valor");
        var td = O(proy, "tronco_desenrollado");
        double costura = D(td, "costura_dorsal_u"), vCuello = D(td, "v_cuello"), vPopa = D(td, "v_popa");
        int R = (int)D(lod, "tronco_anillos"), S = (int)D(lod, "tronco_segmentos") / 2;
        Func<double, double, V3> posTronco = (s, phi) =>
        {
            double p = s >= 0 ? 2.0 : pPopa;
            double f = Math.Pow(Math.Max(0, 1 - Math.Pow(Math.Abs(s), p)), 1.0 / p);
            double g = Math.Exp(-Math.Pow((s - 0.35) / 0.45, 2));
            double y = Math.Cos(phi), x = -Math.Sin(phi);
            double ryl = ry * (y < 0 ? 1 + bulto * g : 1), rxl = rx * (1 + 0.5 * bulto * g);
            return new V3(x * rxl * f, y * ryl * f, s * hz);
        };
        for (int lado = 0; lado < 2; lado++)
        {
            var grid = new Vert[R + 1, S + 1];
            for (int i = 0; i <= R; i++)
            {
                double t = i / (double)R, s = 1 - 2 * t;
                double v = vCuello + (vPopa - vCuello) * t, semi = CostFila((int)Math.Round(v));
                for (int j = 0; j <= S; j++)
                {
                    double fr = j / (double)S, phi = lado == 0 ? fr * Math.PI : 2 * Math.PI - fr * Math.PI;
                    var p = posTronco(s, phi);
                    double e = 1e-4;
                    var n = (posTronco(s, phi + e) - posTronco(s, phi - e)).Cross(posTronco(Math.Max(-1, s - e), phi) - posTronco(Math.Min(1, s + e), phi));
                    if (lado == 1) n = -n;
                    if (n.Len() < 1e-14) n = new V3(0, 0, s > 0 ? 1 : -1);
                    double u = lado == 0 ? costura - semi * fr : costura + semi * fr;
                    double mu, mv; AMotor("cuerpo", u, v, out mu, out mv);
                    grid[i, j] = Vx(p, n.N(), mu, mv, "cuerpo");
                }
            }
            for (int i = 0; i < R; i++) for (int j = 0; j < S; j++)
            {
                var a = grid[i, j]; var b = grid[i + 1, j]; var c = grid[i + 1, j + 1]; var d = grid[i, j + 1];
                if (lado == 0) { malla.Add(a, b, c, false, "cuerpo"); malla.Add(a, c, d, false, "cuerpo"); }
                else { malla.Add(a, c, b, false, "cuerpo"); malla.Add(a, d, c, false, "cuerpo"); }
            }
        }

        // ---- CABEZA (proyeccion lateral + corona por normal)
        var cb = O(partes, "cabeza"); var cc = V(A(cb, "centro_m")); var cs = O(cb, "semiejes_m");
        double hx = D(cs, "x"), hy = D(cs, "y"), hzz = D(cs, "z");
        double zf = cc.Z + hzz, zb = cc.Z - hzz, yt = cc.Y + hy, yb = cc.Y - hy;
        var li = O(proy, "cabeza_lateral_izquierda"); var ld = O(proy, "cabeza_lateral_derecha"); var co = O(proy, "corona");
        double[] cI = A(li, "caja_px"), cD = A(ld, "caja_px");
        Func<V3, V3, string, Vert> vCab = (p, n, cual) =>
        {
            double fz = (zf - p.Z) / (zf - zb), fy = (yt - p.Y) / (yt - yb), u, v, mu, mv; string pieza;
            if (cual == "corona")
            {
                pieza = "corona";
                v = D(co, "frente_v") + (D(co, "nuca_v") - D(co, "frente_v")) * fz;
                double kx = 60.0 / hx; u = D(co, "centro_u") - p.X * kx;
            }
            else if (cual == "izq") { pieza = "cuerpo"; u = cI[0] + fz * (cI[2] - cI[0]); v = cI[1] + fy * (cI[3] - cI[1]); }
            else { pieza = "cuerpo"; u = cD[2] - fz * (cD[2] - cD[0]); v = cD[1] + fy * (cD[3] - cD[1]); }
            AMotor(pieza, u, v, out mu, out mv);
            return Vx(p, n, mu, mv, pieza);
        };
        int CR = (int)D(lod, "cabeza_anillos"), CS = (int)D(lod, "cabeza_segmentos");
        Func<int, int, V3> posCab = (i, j) =>
        {
            double th = Math.PI * i / CR, ph = 2 * Math.PI * j / CS;
            return new V3(-Math.Sin(th) * Math.Sin(ph) * hx, cc.Y + Math.Sin(th) * Math.Cos(ph) * hy, cc.Z + Math.Cos(th) * hzz);
        };
        Func<V3, V3> nCab = p => new V3(p.X / (hx * hx), (p.Y - cc.Y) / (hy * hy), (p.Z - cc.Z) / (hzz * hzz)).N();
        for (int i = 0; i < CR; i++) for (int j = 0; j < CS; j++)
        {
            var p00 = posCab(i, j); var p10 = posCab(i + 1, j); var p11 = posCab(i + 1, j + 1); var p01 = posCab(i, j + 1);
            var cen = (p00 + p10 + p11 + p01) * 0.25; var nc = nCab(cen);
            string cual = nc.Y > D(co, "umbral_ny") ? "corona" : (cen.X <= 0 ? "izq" : "der");
            var a = vCab(p00, nCab(p00), cual); var b = vCab(p10, nCab(p10), cual); var c = vCab(p11, nCab(p11), cual); var d = vCab(p01, nCab(p01), cual);
            malla.Add(a, b, c, false, "cabeza"); malla.Add(a, c, d, false, "cabeza");
        }

        // ---- OJOS: donde la textura tiene pintado el ojo
        int OL = (int)D(lod, "ojo_lados");
        if (OL > 0)
        {
            var po = O(proy, "ojo"); double[] oc = A(po, "centro_px"); double orp = D(po, "radio_px") * 0.92;
            double radio = D(O(partes, "ojos"), "radio_m");
            double[] pint = A(li, "ojo_pintado_px");
            double fz = (pint[0] - cI[0]) / (cI[2] - cI[0]), fy = (pint[1] - cI[1]) / (cI[3] - cI[1]);
            double ez = zf - fz * (zf - zb), ey = yt - fy * (yt - yb);
            double q = 1 - Math.Pow((ez - cc.Z) / hzz, 2) - Math.Pow((ey - cc.Y) / hy, 2);
            double ex = hx * Math.Sqrt(Math.Max(0, q));
            medidas["ojo_z"] = ez; medidas["ojo_y"] = ey; medidas["ojo_x"] = ex;
            for (int lado = -1; lado <= 1; lado += 2)
            {
                var c0 = new V3(lado * ex, ey, ez); var n = nCab(c0);
                var arriba = (new V3(0, 1, 0) - n * n.Y).N(); var lat = n.Cross(arriba);
                var centro = c0 + n * (radio * 0.45);
                double mu, mv; AMotor("ojo_izquierdo", oc[0], oc[1], out mu, out mv);
                var vc = Vx(centro, n, mu, mv, "ojo_izquierdo");
                var anillo = new Vert[OL + 1];
                for (int k = 0; k <= OL; k++)
                {
                    double a = 2 * Math.PI * k / OL, ca = Math.Cos(a), sa = Math.Sin(a);
                    var p = c0 + lat * (ca * radio) + arriba * (sa * radio) + n * (radio * 0.1);
                    AMotor("ojo_izquierdo", oc[0] + ca * orp * lado, oc[1] - sa * orp, out mu, out mv);
                    anillo[k] = Vx(p, (n * 0.6 + (lat * ca + arriba * sa) * 0.4).N(), mu, mv, "ojo_izquierdo");
                }
                for (int k = 0; k < OL; k++)
                    if (lado > 0) malla.Add(vc, anillo[k], anillo[k + 1], false, "cabeza");
                    else malla.Add(vc, anillo[k + 1], anillo[k], false, "cabeza");
            }
        }

        // ---- PICO: cono eliptico recto, mapeado a la vista lateral
        var pi = O(partes, "pico"); var pb = V(A(pi, "base_m"));
        double pl = D(pi, "largo_m"), pax = D(pi, "semiancho_base_m"), pay = D(pi, "semialto_base_m"), prp = D(pi, "radio_punta_m");
        var pp = O(proy, "pico"); int PL = (int)D(lod, "pico_lados"), PSg = 6;
        var gp = new Vert[PSg + 1, PL + 1];
        for (int i = 0; i <= PSg; i++)
        {
            double t = i / (double)PSg, ax = pax + (prp - pax) * t, ay = pay + (prp - pay) * t;
            double u = D(pp, "u_base") + (D(pp, "u_punta") - D(pp, "u_base")) * t;
            double vc = D(pp, "linea_central_base_v") + (D(pp, "linea_central_punta_v") - D(pp, "linea_central_base_v")) * t;
            double semi = D(pp, "semialto_base_px") + (D(pp, "semialto_punta_px") - D(pp, "semialto_base_px")) * t;
            for (int j = 0; j <= PL; j++)
            {
                double th = 2 * Math.PI * j / PL, thp = th <= Math.PI ? th : 2 * Math.PI - th;
                var p = pb + new V3(-Math.Sin(th) * ax, Math.Cos(th) * ay, pl * t);
                var n = new V3(-Math.Sin(th) / ax, Math.Cos(th) / ay, (pax - prp) / pl / Math.Max(ax, 1e-5)).N();
                double mu, mv; AMotor("pico", u, vc - semi * Math.Cos(thp), out mu, out mv);
                gp[i, j] = Vx(p, n, mu, mv, "pico");
            }
        }
        for (int i = 0; i < PSg; i++) for (int j = 0; j < PL; j++)
        {
            malla.Add(gp[i, j], gp[i, j + 1], gp[i + 1, j + 1], false, "cabeza");
            malla.Add(gp[i, j], gp[i + 1, j + 1], gp[i + 1, j], false, "cabeza");
        }
        medidas["punta_pico_z"] = pb.Z + pl;

        // ---- POSE de la cabeza (pivote en el cuello) antes de las tarjetas
        var cuello = new V3(0, cc.Y - 0.001, zb + 0.002);
        foreach (var t in malla.Tris) if (t.Grupo == "cabeza") { }
        var cabeza = new HashSet<Vert>();
        foreach (var t in malla.Tris) if (t.Grupo == "cabeza") { cabeza.Add(t.A); cabeza.Add(t.B); cabeza.Add(t.C); }
        foreach (var v in cabeza) { v.P = RotX(v.P, cuello, -cab); v.N = RotXv(v.N, -cab); }

        // ---- TARJETAS
        var tj = O(proy, "tarjetas");
        var ala = O(partes, "alas"); var hombro = V(A(ala, "hombro_m"));
        double largoExt = D(O(ala, "largo_extendida_m"), "valor"), largoPleg = D(O(ala, "largo_plegada_m"), "valor");
        var colaP = O(partes, "cola"); var baseCola = V(A(colaP, "base_m"));
        double largoCola = D(O(colaP, "cerrada"), "largo_m");

        if (alas == "plegadas")
        {
            for (int lado = -1; lado <= 1; lado += 2)
            {
                // pegada al flanco y algo montada sobre el dorso, como la lleva
                // un colibri posado; la punta llega cerca de la punta de la cola
                var raiz = new V3(hombro.X * lado * 1.02, hombro.Y - 0.0005, hombro.Z);
                var dir = new V3(-lado * 0.05, -0.10, -1).N();
                var nrm = new V3(lado * 0.96, 0.28, 0).N();
                var arr = nrm.Cross(dir) * (lado > 0 ? -1 : 1);
                Tarjeta(malla, O(tj, lado > 0 ? "ala_plegada_d" : "ala_plegada_i"), raiz, dir, arr, largoPleg, true, "cuerpo", lado > 0, 1.0);
            }
        }
        else
        {
            // alas desplegadas: plano horizontal en el MUNDO en estacionario
            string fase = alas == "fase_a" ? "ala_fase_a" : "ala_fase_b", otra = alas == "fase_a" ? "ala_fase_b" : "ala_fase_a";
            bool mundo = postura == "VUELO_ESTACIONARIO";
            for (int lado = -1; lado <= 1; lado += 2)
            {
                var raiz = new V3(hombro.X * lado, hombro.Y, hombro.Z);
                // diedro de ~12 grados: el plano de batida no queda de canto en la vista lateral
                var dir = new V3(lado, 0.21, -0.10).N();
                var fwd = new V3(0, 0, 1);
                if (mundo) { dir = RotXv(dir, incl); fwd = RotXv(fwd, incl); }   // se deshace luego con la pose del cuerpo
                Tarjeta(malla, O(tj, fase), raiz, dir, fwd, largoExt, true, "ala", lado < 0, 1.0);
                if (mundo) Tarjeta(malla, O(tj, otra), raiz, RotXv(new V3(lado, 0, 0.55).N(), incl), RotXv(new V3(-lado * 0.55, 0, 1).N(), incl), largoExt, true, "ala", lado < 0, 0.35);
            }
        }

        // cola
        {
            var dir = RotXv(new V3(0, 0, -1), -colaInc);
            var der = new V3(1, 0, 0);
            if (cola == "abierta") Tarjeta(malla, O(tj, "cola_abierta"), baseCola, dir, der, largoCola, true, "cuerpo", false, 1.0);
            else Tarjeta(malla, O(tj, "cola_plegada"), baseCola, dir, der, largoCola, true, "cuerpo", false, 1.0);
            medidas["punta_cola_z"] = (baseCola + dir * largoCola).Z;
            // cubre-costuras
            Tarjeta(malla, O(tj, "supracaudales"), new V3(0, ry * 0.55, -hz * 0.50), new V3(0, -0.30, -1).N(), der, 0.012, true, "cuerpo", false, 1.0);
            Tarjeta(malla, O(tj, "infracaudales"), new V3(0, -ry * 0.45, -hz * 0.55), new V3(0, 0.05, -1).N(), -der, 0.010, true, "cuerpo", false, 1.0);
        }

        if (patas)
        {
            var pt = O(partes, "patas"); var pp2 = V(A(pt, "posicion_m"));
            double lp = D(O(pt, "largo_visible_m"), "valor");
            for (int lado = -1; lado <= 1; lado += 2)
                Tarjeta(malla, O(tj, "pata"), new V3(pp2.X * lado, pp2.Y, pp2.Z), new V3(0, -1, -0.15).N(), new V3(-1, 0, 0), lp, true, "cuerpo", lado > 0, 1.0);
        }

        // ---- POSE del cuerpo entero
        var todos = new HashSet<Vert>();
        foreach (var t in malla.Tris) { todos.Add(t.A); todos.Add(t.B); todos.Add(t.C); }
        foreach (var v in todos) { v.P = RotX(v.P, new V3(0, 0, 0), -incl); v.N = RotXv(v.N, -incl); }

        medidas["triangulos"] = malla.Tris.Count;
        medidas["largo_total_neutro"] = medidas["punta_pico_z"] - (baseCola.Z - largoCola);
        medidas["envergadura"] = 2 * (Math.Abs(hombro.X) + largoExt);
        return malla;
    }

    // Una tarjeta: la pieza entera como quad; su eje raiz->punta de la imagen
    // se alinea con 'dir' y el lado "arriba" de la imagen con 'arriba'.
    static void Tarjeta(Malla m, Dictionary<string, object> def, V3 raiz, V3 dir, V3 arriba, double largo, bool doble, string grupo, bool espejo, double alfa)
    {
        var p = PorId[(string)G(def, "pieza")];
        double[] r = A(def, "raiz_px"), t = A(def, "punta_px");
        double ax = t[0] - r[0], ay = t[1] - r[1], lpx = Math.Sqrt(ax * ax + ay * ay); ax /= lpx; ay /= lpx;
        double k = lpx / largo; // px por metro
        double qx = ay, qy = -ax;   // "arriba" en la imagen respecto del eje
        dir = dir.N();
        arriba = (arriba - dir * arriba.Dot(dir)).N();
        if (espejo) arriba = -arriba;
        double[,] esq = { { p.X0, p.Y0 }, { p.X1 + 1, p.Y0 }, { p.X1 + 1, p.Y1 + 1 }, { p.X0, p.Y1 + 1 } };
        var vs = new Vert[4];
        var n = dir.Cross(arriba).N();
        for (int i = 0; i < 4; i++)
        {
            double dx = esq[i, 0] - r[0], dy = esq[i, 1] - r[1];
            double a = (dx * ax + dy * ay) / k, b = (dx * qx + dy * qy) / k;
            double mu, mv; AMotor(p.Id, esq[i, 0], esq[i, 1], out mu, out mv);
            vs[i] = Vx(raiz + dir * a + arriba * b, n, mu, mv, p.Id);
        }
        m.Add(vs[0], vs[1], vs[2], doble, grupo, alfa); m.Add(vs[0], vs[2], vs[3], doble, grupo, alfa);
    }

    // ------------------------------------------------------------ Rasterizado
    static void Muestrear(double u, double v, out double r, out double g, out double b, out double a)
    {
        u -= 0.5; v -= 0.5;
        int x0 = (int)Math.Floor(u), y0 = (int)Math.Floor(v); double fx = u - x0, fy = v - y0;
        r = g = b = a = 0;
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++)
        {
            int x = Math.Max(0, Math.Min(AW - 1, x0 + i)), y = Math.Max(0, Math.Min(AH - 1, y0 + j));
            double w = (i == 0 ? 1 - fx : fx) * (j == 0 ? 1 - fy : fy);
            int o = (y * AW + x) * 4; double al = APx[o + 3] / 255.0;
            b += APx[o] * w * al; g += APx[o + 1] * w * al; r += APx[o + 2] * w * al; a += al * w;
        }
        if (a > 1e-6) { r /= a; g /= a; b /= a; }
    }

    static byte[] Render(Malla m, double yaw, double pitch, int W, int H, double margen, out double escala)
    {
        var luz = new V3(0.35, 0.85, 0.45).N();
        Func<V3, V3> cam = p => RotX(RotY(p, yaw), new V3(0, 0, 0), pitch);
        double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
        foreach (var t in m.Tris) foreach (var v in new[] { t.A, t.B, t.C })
        {
            var q = cam(v.P); minx = Math.Min(minx, q.X); maxx = Math.Max(maxx, q.X); miny = Math.Min(miny, q.Y); maxy = Math.Max(maxy, q.Y);
        }
        escala = Math.Min((W - 2 * margen) / (maxx - minx), (H - 2 * margen) / (maxy - miny));
        double ox = W / 2.0 - (minx + maxx) / 2 * escala, oy = H / 2.0 + (miny + maxy) / 2 * escala;
        var col = new byte[W * H * 4]; var zb = new double[W * H];
        for (int i = 0; i < W * H; i++)
        {
            zb[i] = -1e9; double f = (double)(i / W) / H;
            col[i * 4] = (byte)(236 - 20 * f); col[i * 4 + 1] = (byte)(232 - 18 * f); col[i * 4 + 2] = (byte)(226 - 16 * f); col[i * 4 + 3] = 255;
        }
        // las translucidas (borron de ala) al final
        var orden = new List<Tri>(m.Tris); orden.Sort((a, b) => a.Alfa.CompareTo(b.Alfa) * -1);
        foreach (var t in orden)
        {
            var A_ = cam(t.A.P); var B_ = cam(t.B.P); var C_ = cam(t.C.P);
            double ax = ox + A_.X * escala, ay = oy - A_.Y * escala, bx = ox + B_.X * escala, by = oy - B_.Y * escala, cx = ox + C_.X * escala, cy = oy - C_.Y * escala;
            double area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
            if (Math.Abs(area) < 1e-9) continue;
            bool frente = area < 0;
            if (!frente && !t.DobleCara) continue;
            int x0 = Math.Max(0, (int)Math.Floor(Math.Min(ax, Math.Min(bx, cx)))), x1 = Math.Min(W - 1, (int)Math.Ceiling(Math.Max(ax, Math.Max(bx, cx))));
            int y0 = Math.Max(0, (int)Math.Floor(Math.Min(ay, Math.Min(by, cy)))), y1 = Math.Min(H - 1, (int)Math.Ceiling(Math.Max(ay, Math.Max(by, cy))));
            var nA = cam(t.A.N); var nB = cam(t.B.N); var nC = cam(t.C.N);
            for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++)
            {
                double px = x + 0.5, py = y + 0.5;
                double w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
                double w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
                double w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                double z = w0 * A_.Z + w1 * B_.Z + w2 * C_.Z;
                int i = y * W + x;
                if (z <= zb[i]) continue;
                double u = w0 * t.A.U + w1 * t.B.U + w2 * t.C.U, v = w0 * t.A.Vv + w1 * t.B.Vv + w2 * t.C.Vv;
                double r, g, b, a; Muestrear(u, v, out r, out g, out b, out a);
                // Las mallas (tronco, cabeza, pico, ojos) son OPACAS: sin prueba
                // de alfa. Solo las tarjetas recortan por alfa.
                if (t.DobleCara && a < 0.5) continue;
                var n = (nA * w0 + nB * w1 + nC * w2).N();
                if (!frente) n = -n;
                var nl = n.Dot(cam(luz) * 1.0); // luz fija respecto del modelo
                double ilum = 0.50 + 0.62 * Math.Max(0, n.Dot(cam(luz)));
                if (t.DobleCara) ilum = 0.55 + 0.5 * Math.Abs(n.Dot(cam(luz)));
                double rr = Math.Min(255, r * ilum), gg = Math.Min(255, g * ilum), bb = Math.Min(255, b * ilum);
                if (t.Alfa < 1)
                {
                    rr = rr * t.Alfa + col[i * 4 + 2] * (1 - t.Alfa); gg = gg * t.Alfa + col[i * 4 + 1] * (1 - t.Alfa); bb = bb * t.Alfa + col[i * 4] * (1 - t.Alfa);
                }
                else zb[i] = z;
                col[i * 4] = (byte)bb; col[i * 4 + 1] = (byte)gg; col[i * 4 + 2] = (byte)rr;
            }
        }
        return col;
    }

    static void Lamina(Malla m, string titulo, string path)
    {
        int W = 560, H = 400;
        var vistas = new[] {
            new { N = "lateral derecha", Yaw = -90.0, Pitch = 0.0 },
            new { N = "tres cuartos (desde arriba-delante)", Yaw = -40.0, Pitch = 22.0 },
            new { N = "dorsal (desde arriba, pico hacia abajo)", Yaw = 0.0, Pitch = 90.0 },
            new { N = "frontal", Yaw = 0.0, Pitch = 0.0 } };
        var hoja = new Bitmap(W * 2, H * 2 + 36, PixelFormat.Format32bppArgb);
        using (var g = Graphics.FromImage(hoja))
        {
            g.Clear(Color.FromArgb(250, 248, 244));
            g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAlias;
            using (var f = new Font("Segoe UI", 13, FontStyle.Bold)) g.DrawString(titulo, f, Brushes.Black, 10, 7);
            for (int k = 0; k < 4; k++)
            {
                double esc;
                var buf = Render(m, vistas[k].Yaw, vistas[k].Pitch, W, H, 24, out esc);
                var b = new Bitmap(W, H, PixelFormat.Format32bppArgb);
                var d = b.LockBits(new Rectangle(0, 0, W, H), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
                Marshal.Copy(buf, 0, d.Scan0, buf.Length); b.UnlockBits(d);
                int ox = (k % 2) * W, oy = 36 + (k / 2) * H;
                g.DrawImage(b, ox, oy); b.Dispose();
                g.DrawRectangle(Pens.Silver, ox, oy, W - 1, H - 1);
                using (var f = new Font("Segoe UI", 10)) g.DrawString(vistas[k].N, f, Brushes.DimGray, ox + 8, oy + 6);
                // barra de 1 cm
                int cm = (int)Math.Round(0.01 * esc);
                g.FillRectangle(Brushes.Black, ox + 12, oy + H - 18, cm, 4);
                using (var f = new Font("Segoe UI", 9)) g.DrawString("1 cm", f, Brushes.Black, ox + 16 + cm, oy + H - 25);
            }
        }
        hoja.Save(path, ImageFormat.Png); hoja.Dispose();
    }

    // -------------------------------------------------------------------- OBJ
    static void ExportarOBJ(Malla m, string obj, string nombre)
    {
        var sb = new StringBuilder();
        sb.AppendLine("# Colibri -- " + nombre + ". GENERADO por tools/colibri/ConstruirColibri.ps1. Unidades: metros. +Y arriba, +Z hacia el pico.");
        sb.AppendLine("# Las tarjetas (alas, cola, patas, cobertoras) son de doble cara con prueba de alfa: en el visor, desactivar el descarte de caras traseras.");
        sb.AppendLine("mtllib " + Path.GetFileNameWithoutExtension(obj) + ".mtl");
        sb.AppendLine("usemtl colibri");
        int i = 1;
        foreach (var t in m.Tris)
        {
            if (t.Alfa < 1) continue;
            foreach (var v in new[] { t.A, t.B, t.C })
            {
                sb.AppendFormat(CI, "v {0:0.000000} {1:0.000000} {2:0.000000}\nvt {3:0.000000} {4:0.000000}\nvn {5:0.0000} {6:0.0000} {7:0.0000}\n",
                    v.P.X, v.P.Y, v.P.Z, v.U / AW, 1 - v.Vv / AH, v.N.X, v.N.Y, v.N.Z);
            }
            sb.AppendFormat("f {0}/{0}/{0} {1}/{1}/{1} {2}/{2}/{2}\n", i, i + 1, i + 2);
            i += 3;
        }
        File.WriteAllText(obj, sb.ToString(), new UTF8Encoding(false));
        File.WriteAllText(Path.ChangeExtension(obj, ".mtl"),
            "newmtl colibri\nKa 1 1 1\nKd 1 1 1\nKs 0.15 0.15 0.15\nNs 40\nmap_Kd colibri_atlas.png\nmap_d colibri_atlas.png\n", new UTF8Encoding(false));
    }

    // ------------------------------------------------- Verificacion cruzada .h
    static int VerificarCabecera(string hPath, Dictionary<string, double> esperados)
    {
        var txt = File.ReadAllText(hPath);
        int fallos = 0;
        foreach (var kv in esperados)
        {
            var mm = Regex.Match(txt, @"constexpr\s+float\s+" + kv.Key + @"\s*=\s*([-0-9.eE+]+)f\s*;");
            if (!mm.Success) { L("  FALTA en la cabecera: {0}", kv.Key); fallos++; continue; }
            double h = double.Parse(mm.Groups[1].Value, CI);
            if (Math.Abs(h - kv.Value) > 1e-6) { L("  DIFIERE {0}: cabecera={1} json={2}", kv.Key, h, kv.Value); fallos++; }
        }
        L("Verificacion cruzada ColibriModelo3D.h <-> JSON: {0} constantes, {1} fallos", esperados.Count, fallos);
        return fallos;
    }

    // ------------------------------------------------------------- Principal
    public static string Ejecutar(string raiz)
    {
        Log.Clear();
        string jsonPath = Path.Combine(raiz, "AI simulator", "23_COLIBRI_ANATOMIA.json");
        var js = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };
        var doc = (Dictionary<string, object>)js.DeserializeObject(File.ReadAllText(jsonPath, Encoding.UTF8));
        M = O(doc, "modelo_3d"); F = O(doc, "capa_1_forma_externa");

        string fuente = Path.Combine(raiz, ((string)G(M, "atlas_fuente")).Replace('/', '\\'));
        CargarFuente(fuente);

        var piezas = new List<Pieza>();
        foreach (var o in Lista(G(M, "piezas")))
        {
            var r = A(o, "rect_px");
            var p = new Pieza { Id = (string)G(o, "id"), Isla = (int)D(o, "isla"), X0 = (int)r[0], Y0 = (int)r[1], X1 = (int)r[2], Y1 = (int)r[3], Usada = (bool)G(o, "usada") };
            int cuenta = 0;
            for (int y = p.Y0; y <= p.Y1; y++) for (int x = p.X0; x <= p.X1; x++) if (SLab[y * SW + x] == p.Isla) cuenta++;
            if (cuenta == 0) throw new Exception("Pieza " + p.Id + ": la isla " + p.Isla + " no esta en su rectangulo. Revisar el JSON.");
            piezas.Add(p); PorId[p.Id] = p;
        }

        string dirSal = Path.Combine(raiz, "resourcepacks", "Modelos", "Animales", "Colibri");
        Directory.CreateDirectory(dirSal);
        CortarPartes(piezas, Path.Combine(dirSal, "partes"));
        double[] apx = A(M, "atlas_motor_px");
        Empaquetar(piezas, (int)apx[0], (int)apx[1], D(M, "atlas_motor_escala"), (int)D(M, "atlas_motor_margen_px"),
                   Path.Combine(dirSal, "colibri_atlas.png"), Path.Combine(dirSal, "colibri_atlas.json"));

        MedirTronco(PorId["cuerpo"], D(O(O(M, "proyecciones"), "tronco_desenrollado"), "costura_dorsal_u"));

        // area del ala a escala del modelo -> relacion de aspecto
        {
            var def = O(O(O(M, "proyecciones"), "tarjetas"), "ala_fase_a");
            double[] r0 = A(def, "raiz_px"), t0 = A(def, "punta_px");
            double k = Math.Sqrt(Math.Pow(t0[0] - r0[0], 2) + Math.Pow(t0[1] - r0[1], 2)) / D(O(O(O(F, "partes"), "alas"), "largo_extendida_m"), "valor");
            var pa = PorId["ala_izquierda"];
            double areaUna = pa.Opacos / (k * k);
            double env = D(O(O(doc, "escala_del_ejemplar_modelado"), "envergadura_m"), "valor");
            L("Ala (fase A): {0:0.0} px/m, area {1:0.00} cm2 por ala, relacion de aspecto {2:0.0}", k, areaUna * 1e4, env * env / (2 * areaUna));
        }

        string dirVis = Path.Combine(dirSal, "vistas");
        Directory.CreateDirectory(dirVis);
        var lod0 = O(O(M, "teselado"), "LOD0"); var lod1 = O(O(M, "teselado"), "LOD1");
        foreach (var postura in new[] { "PERCHADO", "VUELO_ESTACIONARIO", "VUELO_DIRECCIONAL", "TORPOR" })
        {
            Dictionary<string, double> med, med1;
            var m0 = Construir(postura, lod0, out med);
            var m1 = Construir(postura, lod1, out med1);
            L("{0}: LOD0 {1} triangulos, LOD1 {2}; largo total {3:0.0} mm; envergadura {4:0.0} mm",
              postura, med["triangulos"], med1["triangulos"], med["largo_total_neutro"] * 1000, med["envergadura"] * 1000);
            Lamina(m0, "Colibri -- " + postura.Replace('_', ' ').ToLower() + "   (LOD0, " + med["triangulos"] + " triangulos)", Path.Combine(dirVis, postura.ToLower() + ".png"));
            ExportarOBJ(m0, Path.Combine(dirSal, "colibri_" + postura.ToLower() + ".obj"), postura);
            if (postura == "PERCHADO")
                L("Ojo 3D colocado en el ojo pintado: x={0:0.0000} y={1:0.0000} z={2:0.0000} m", med["ojo_x"], med["ojo_y"], med["ojo_z"]);
        }

        // verificacion cruzada con la cabecera C++
        var pt = O(F, "partes");
        var esperados = new Dictionary<string, double> {
            { "TRONCO_SEMI_X", D(O(O(pt, "tronco"), "semiejes_m"), "x") },
            { "TRONCO_SEMI_Y", D(O(O(pt, "tronco"), "semiejes_m"), "y") },
            { "TRONCO_SEMI_Z", D(O(O(pt, "tronco"), "semiejes_m"), "z") },
            { "CABEZA_SEMI_X", D(O(O(pt, "cabeza"), "semiejes_m"), "x") },
            { "CABEZA_SEMI_Y", D(O(O(pt, "cabeza"), "semiejes_m"), "y") },
            { "CABEZA_SEMI_Z", D(O(O(pt, "cabeza"), "semiejes_m"), "z") },
            { "CABEZA_CENTRO_Y", A(O(pt, "cabeza"), "centro_m")[1] },
            { "CABEZA_CENTRO_Z", A(O(pt, "cabeza"), "centro_m")[2] },
            { "PICO_BASE_Y", A(O(pt, "pico"), "base_m")[1] },
            { "PICO_BASE_Z", A(O(pt, "pico"), "base_m")[2] },
            { "PICO_LARGO_M", D(O(pt, "pico"), "largo_m") },
            { "PICO_SEMIANCHO_BASE_M", D(O(pt, "pico"), "semiancho_base_m") },
            { "PICO_SEMIALTO_BASE_M", D(O(pt, "pico"), "semialto_base_m") },
            { "OJO_RADIO_M", D(O(pt, "ojos"), "radio_m") },
            { "HOMBRO_X", A(O(pt, "alas"), "hombro_m")[0] },
            { "ALA_LARGO_EXTENDIDA_M", D(O(O(pt, "alas"), "largo_extendida_m"), "valor") },
            { "ALA_LARGO_PLEGADA_M", D(O(O(pt, "alas"), "largo_plegada_m"), "valor") },
            { "COLA_BASE_Z", A(O(pt, "cola"), "base_m")[2] },
            { "COLA_LARGO_M", D(O(O(pt, "cola"), "cerrada"), "largo_m") },
            { "PATA_LARGO_M", D(O(O(pt, "patas"), "largo_visible_m"), "valor") },
        };
        string h = Path.Combine(raiz, "AI simulator", "ColibriModelo3D.h");
        if (File.Exists(h)) { if (VerificarCabecera(h, esperados) > 0) L("ERROR: la cabecera y el JSON no coinciden."); }
        else L("Aviso: no existe {0}; no se verifico la cabecera.", h);
        return Log.ToString();
    }
}
