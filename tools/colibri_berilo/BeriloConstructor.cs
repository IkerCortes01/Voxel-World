// ============================================================================
// CONSTRUCTOR DEL COLIBRI BERILO -- limpieza, atlas, mallas, borron y nido
// ============================================================================
// Lee "AI simulator/Mamiferos/Colibris/53_COLIBRI_BERILO_ANATOMIA.json" (seccion modelo_3d) y el
// mapa de texturas de referencia (ya convertido a PNG por ConstruirBerilo.ps1)
// y produce, en resourcepacks/Modelos/Animales/ColibriBerilo/:
//
//   berilo_macho_atlas.png    atlas del motor, macho
//   berilo_hembra_atlas.png   el mismo atlas con garganta y vientre apagados
//   berilo_iridiscencia.png   mascara para el shader comun (R verde, G purpura, B bronce)
//   berilo_atlas.json         UV de cada pieza
//   berilo_<postura>.obj/.mtl las cuatro posturas del colibri generico
//   berilo_borron_<vuelo>.obj abanico translucido de las alas (2 posturas de vuelo)
//   berilo_nido.obj           el nido con sus dos huevos
//   vistas/<postura>.png      laminas de comprobacion
//
// EL MAPA NO TRAE ALFA NI UV REALES. Es una lamina de referencia 2048x2048
// (rotulada "UV MAP 4096x4096") con islas pintadas sobre gris oscuro, una
// malla de lineas blancas encima y rotulos. Aqui:
//   1. se detectan y borran las lineas y los rotulos (sombrero de copa sobre
//      la luminancia + rellenado desde los vecinos),
//   2. el fondo se inunda desde el borde (gris neutro), y lo que queda son
//      las islas; una apertura morfologica quita los restos finos,
//   3. cada pieza es la isla mayor dentro de su rectangulo del JSON,
//   4. la malla propia se mapea a cada isla con proyecciones medidas del
//      alfa (no a ojo): tira dorsal/ventral del tronco, dos lobulos de la
//      cabeza, desenrollado del pico y tarjetas de alas, cola y patas.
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

public static class BeriloConstructor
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
    static double Val(object o, string k) { var x = G(o, k); return x is Dictionary<string, object> ? D(x, "valor") : D(x); }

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
    class Vert { public V3 P, N; public double U, Vv; public double WG, WD; }   // WG/WD: pesos de iridiscencia (gorguera, dorso)
    // Alfa: 1 opaco; <0 = mezcla con el alfa del texel (borron)
    class Tri { public Vert A, B, C; public bool DobleCara; public double Alfa = 1.0; public string Grupo; }
    class Malla
    {
        public List<Tri> Tris = new List<Tri>();
        public void Add(Vert a, Vert b, Vert c, bool doble, string grupo, double alfa = 1.0)
        { Tris.Add(new Tri { A = a, B = b, C = c, DobleCara = doble, Grupo = grupo, Alfa = alfa }); }
    }
    static Vert Vx(V3 p, V3 n, double u, double v) { return new Vert { P = p, N = n, U = u, Vv = v }; }

    // ============================================================ LIMPIEZA
    static int SW, SH;
    static byte[] SR, SG, SB;     // fuente (despues de borrar lineas)
    static bool[] Fondo;
    static int[] Lab;
    static bool[] FondoA;

    // Fase 1 (sobre la lamina SIN limpiar): el fondo gris se inunda desde el
    // borde. El contorno blanco de cada isla la frena, asi que el pico negro y
    // las patas grises no se confunden con el fondo aunque sean del mismo gris.
    static void FondoInicial(Dictionary<string, object> lim)
    {
        int n = SW * SH; double satF = D(lim, "fondo_sat_max"); double[] lf = A(lim, "fondo_luma");
        FondoA = new bool[n]; var st = new Stack<int>();
        Func<int, bool> esF = p => { double y = Luma(p); return Sat(p) <= satF && y >= lf[0] && y <= lf[1]; };
        for (int x = 0; x < SW; x++) { st.Push(x); st.Push((SH - 1) * SW + x); }
        for (int y = 0; y < SH; y++) { st.Push(y * SW); st.Push(y * SW + SW - 1); }
        while (st.Count > 0)
        {
            int p = st.Pop(); if (FondoA[p] || !esF(p)) continue; FondoA[p] = true;
            int x = p % SW, y = p / SW;
            if (x > 0) st.Push(p - 1); if (x < SW - 1) st.Push(p + 1); if (y > 0) st.Push(p - SW); if (y < SH - 1) st.Push(p + SW);
        }
        // los rotulos (texto blanco sobre el fondo) tambien son fondo: se
        // borran con la limpieza y aqui se marcan para que la fase 2 los cruce
    }

    static void CargarFuente(string path)
    {
        var bmp = new Bitmap(path);
        SW = bmp.Width; SH = bmp.Height;
        var d = bmp.LockBits(new Rectangle(0, 0, SW, SH), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        var px = new byte[d.Stride * SH];
        Marshal.Copy(d.Scan0, px, 0, px.Length);
        int st = d.Stride; bmp.UnlockBits(d); bmp.Dispose();
        SR = new byte[SW * SH]; SG = new byte[SW * SH]; SB = new byte[SW * SH];
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
        { int i = y * st + x * 4, p = y * SW + x; SB[p] = px[i]; SG[p] = px[i + 1]; SR[p] = px[i + 2]; }
    }

    static double Luma(int p) { return 0.299 * SR[p] + 0.587 * SG[p] + 0.114 * SB[p]; }
    static int Sat(int p) { int mx = Math.Max(SR[p], Math.Max(SG[p], SB[p])), mn = Math.Min(SR[p], Math.Min(SG[p], SB[p])); return mx - mn; }

    // Minimo de una ventana cuadrada (separable).
    static double[] MinVentana(double[] a, int r)
    {
        var t = new double[a.Length]; var o = new double[a.Length];
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
        {
            double m = 1e9; for (int k = Math.Max(0, x - r); k <= Math.Min(SW - 1, x + r); k++) m = Math.Min(m, a[y * SW + k]);
            t[y * SW + x] = m;
        }
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
        {
            double m = 1e9; for (int k = Math.Max(0, y - r); k <= Math.Min(SH - 1, y + r); k++) m = Math.Min(m, t[k * SW + x]);
            o[y * SW + x] = m;
        }
        return o;
    }
    static double[] MediaVentana(double[] a, int r)
    {
        var ii = new double[(SW + 1) * (SH + 1)];
        for (int y = 0; y < SH; y++) { double fila = 0; for (int x = 0; x < SW; x++) { fila += a[y * SW + x]; ii[(y + 1) * (SW + 1) + x + 1] = ii[y * (SW + 1) + x + 1] + fila; } }
        var o = new double[a.Length];
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
        {
            int x0 = Math.Max(0, x - r), y0 = Math.Max(0, y - r), x1 = Math.Min(SW, x + r + 1), y1 = Math.Min(SH, y + r + 1);
            o[y * SW + x] = (ii[y1 * (SW + 1) + x1] - ii[y0 * (SW + 1) + x1] - ii[y1 * (SW + 1) + x0] + ii[y0 * (SW + 1) + x0]) / ((x1 - x0) * (y1 - y0));
        }
        return o;
    }

    static int Limpiar(Dictionary<string, object> lim)
    {
        int n = SW * SH;
        var Y = new double[n]; double kSat = D(lim, "linea_peso_sat");
        for (int p = 0; p < n; p++) Y[p] = Luma(p) - kSat * Sat(p);   // "blancura": una linea blanca sobre plumaje de color destaca aunque el plumaje sea claro
        int rMin = (int)D(lim, "linea_ventana_min_px"), rMed = (int)D(lim, "linea_ventana_media_px");
        var mn = MinVentana(Y, rMin); var md = MediaVentana(Y, rMed);
        double satMax = D(lim, "linea_sat_max"), lumMin = D(lim, "linea_luma_min"), c1 = D(lim, "linea_contraste_min"), c2 = D(lim, "linea_contraste_media");
        var linea = new bool[n];
        var prot = new List<double[]>(); foreach (var o in Lista(G(lim, "protegidas_px"))) prot.Add(A(o));
        int cuenta = 0;
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
        {
            int p = y * SW + x;
            if (Sat(p) > satMax || Luma(p) < lumMin || Y[p] - mn[p] < c1 || Y[p] - md[p] < c2) continue;
            bool protegido = false;
            foreach (var c in prot) if ((x - c[0]) * (x - c[0]) + (y - c[1]) * (y - c[1]) < c[2] * c[2]) { protegido = true; break; }
            if (protegido) continue;
            linea[p] = true; cuenta++;
        }
        // un pixel mas de margen: el antialias de la linea
        int dil = (int)D(lim, "linea_dilatar_px");
        for (int it = 0; it < dil; it++)
        {
            var c = (bool[])linea.Clone();
            for (int y = 1; y < SH - 1; y++) for (int x = 1; x < SW - 1; x++)
            {
                int p = y * SW + x; if (c[p]) continue;
                if ((c[p - 1] || c[p + 1] || c[p - SW] || c[p + SW]) && Y[p] - mn[p] > c1 * 0.4) linea[p] = true;
            }
        }
        // rellenado por capas de cebolla desde los vecinos sanos
        var falta = (bool[])linea.Clone(); bool queda = true; int pas = 0;
        while (queda && pas < 200)
        {
            queda = false; pas++;
            var nuevo = new List<int>();
            for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
            {
                int p = y * SW + x; if (!falta[p]) continue;
                int r = 0, g = 0, b = 0, k = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= SW || yy >= SH) continue;
                    int q = yy * SW + xx; if (falta[q]) continue;
                    r += SR[q]; g += SG[q]; b += SB[q]; k++;
                }
                if (k >= 2) { SR[p] = (byte)(r / k); SG[p] = (byte)(g / k); SB[p] = (byte)(b / k); nuevo.Add(p); }
                else queda = true;
            }
            foreach (int p in nuevo) falta[p] = false;
            if (nuevo.Count == 0) break;
        }
        L("Limpieza: {0} pixeles de linea/rotulo detectados (+{1} de margen), rellenados en {2} pasadas", cuenta, dil, pas);
        return cuenta;
    }

    static void Segmentar(Dictionary<string, object> lim)
    {
        int n = SW * SH; double satF = D(lim, "fondo_sat_max"); double[] lf = A(lim, "fondo_luma");
        Fondo = new bool[n]; var st = new Stack<int>();
        // Fase 2: desde el fondo de la fase 1 (que paro en el contorno blanco
        // de cada isla) entra en la franja gris lisa que queda entre ese
        // contorno y el plumaje. Criterio ESTRICTO (gris neutro casi igual al
        // fondo y liso): el pico negro y el antifaz son grises pero no lisos.
        double[] lb = A(lim, "franja_luma"); double satB = D(lim, "franja_sat_max"), desvB = D(lim, "franja_desviacion_max");
        var Yl = new double[n]; var Y2 = new double[n];
        for (int p = 0; p < n; p++) { Yl[p] = Luma(p); Y2[p] = Yl[p] * Yl[p]; }
        var m1 = MediaVentana(Yl, 2); var m2 = MediaVentana(Y2, 2);
        Func<int, bool> esF = p => FondoA[p] || (Sat(p) <= satB && Yl[p] >= lb[0] && Yl[p] <= lb[1] && Math.Sqrt(Math.Max(0, m2[p] - m1[p] * m1[p])) <= desvB);
        for (int p = 0; p < n; p++) if (FondoA[p]) st.Push(p);
        while (st.Count > 0)
        {
            int p = st.Pop(); if (Fondo[p] || !esF(p)) continue; Fondo[p] = true;
            int x = p % SW, y = p / SW;
            if (x > 0) st.Push(p - 1); if (x < SW - 1) st.Push(p + 1); if (y > 0) st.Push(p - SW); if (y < SH - 1) st.Push(p + SW);
        }
        // apertura morfologica (erosion + dilatacion): quita flecos finos
        int r = (int)D(lim, "apertura_px");
        var isla = new double[n]; for (int p = 0; p < n; p++) isla[p] = Fondo[p] ? 0 : 1;
        var er = MinVentana(isla, r);
        var inv = new double[n]; for (int p = 0; p < n; p++) inv[p] = 1 - er[p];
        var di = MinVentana(inv, r);
        for (int p = 0; p < n; p++) Fondo[p] = di[p] > 0.5;
        // erosion final: el contorno borrado deja un filo oscuro de 1-2 px
        int ef = (int)D(lim, "erosion_final_px");
        if (ef > 0)
        {
            for (int p = 0; p < n; p++) isla[p] = Fondo[p] ? 0 : 1;
            var e2 = MinVentana(isla, ef);
            for (int p = 0; p < n; p++) Fondo[p] = e2[p] < 0.5;
        }
        // agujeros dentro de una isla: son isla (pupila, sombras)
        var fuera = new bool[n];
        for (int x = 0; x < SW; x++) { st.Push(x); st.Push((SH - 1) * SW + x); }
        for (int y = 0; y < SH; y++) { st.Push(y * SW); st.Push(y * SW + SW - 1); }
        while (st.Count > 0)
        {
            int p = st.Pop(); if (fuera[p] || !Fondo[p]) continue; fuera[p] = true;
            int x = p % SW, y = p / SW;
            if (x > 0) st.Push(p - 1); if (x < SW - 1) st.Push(p + 1); if (y > 0) st.Push(p - SW); if (y < SH - 1) st.Push(p + SW);
        }
        for (int p = 0; p < n; p++) Fondo[p] = fuera[p];
        // componentes conexas de lo que no es fondo
        Lab = new int[n]; int lab = 0;
        for (int p = 0; p < n; p++)
        {
            if (Fondo[p] || Lab[p] != 0) continue;
            lab++; Lab[p] = lab; st.Push(p);
            while (st.Count > 0)
            {
                int q = st.Pop(), x = q % SW, y = q / SW;
                if (x > 0 && !Fondo[q - 1] && Lab[q - 1] == 0) { Lab[q - 1] = lab; st.Push(q - 1); }
                if (x < SW - 1 && !Fondo[q + 1] && Lab[q + 1] == 0) { Lab[q + 1] = lab; st.Push(q + 1); }
                if (y > 0 && !Fondo[q - SW] && Lab[q - SW] == 0) { Lab[q - SW] = lab; st.Push(q - SW); }
                if (y < SH - 1 && !Fondo[q + SW] && Lab[q + SW] == 0) { Lab[q + SW] = lab; st.Push(q + SW); }
            }
        }
        L("Segmentacion: {0} islas tras quitar fondo, rejilla y rotulos", lab);
    }

    class Pieza { public string Id; public int Isla, X0, Y0, X1, Y1, CX, CY, CW, CH; public long Opacos; public bool Sintetica; public byte[] Px; public int PW, PH; }
    static Dictionary<string, Pieza> PorId = new Dictionary<string, Pieza>();
    static bool EnIsla(Pieza p, int x, int y)
    {
        if (x < p.X0 || x > p.X1 || y < p.Y0 || y > p.Y1) return false;
        return Lab[y * SW + x] == p.Isla;
    }

    static Pieza PiezaDeRect(string id, double[] r)
    {
        var cuenta = new Dictionary<int, int>();
        for (int y = (int)r[1]; y <= (int)r[3]; y++) for (int x = (int)r[0]; x <= (int)r[2]; x++)
        { int l = Lab[y * SW + x]; if (l == 0) continue; int c; cuenta.TryGetValue(l, out c); cuenta[l] = c + 1; }
        int mejor = 0, mc = 0; foreach (var kv in cuenta) if (kv.Value > mc) { mc = kv.Value; mejor = kv.Key; }
        if (mejor == 0) throw new Exception("Pieza " + id + ": no hay isla en su rectangulo.");
        var p = new Pieza { Id = id, Isla = mejor, X0 = SW, Y0 = SH, X1 = 0, Y1 = 0 };
        for (int y = 0; y < SH; y++) for (int x = 0; x < SW; x++)
            if (Lab[y * SW + x] == mejor) { p.X0 = Math.Min(p.X0, x); p.Y0 = Math.Min(p.Y0, y); p.X1 = Math.Max(p.X1, x); p.Y1 = Math.Max(p.Y1, y); p.Opacos++; }
        L("  pieza {0,-14} isla {1,3}: caja [{2},{3},{4},{5}], {6} px opacos", id, mejor, p.X0, p.Y0, p.X1, p.Y1, p.Opacos);
        return p;
    }

    // ============================================================ ATLAS
    static int AW, AH; static double AEsc; static int APad;
    static byte[] AtlasM, AtlasH, Mascara;

    static void Empaquetar(List<Pieza> piezas, int w, int h, double esc, int pad)
    {
        AW = w; AH = h; APad = pad;
        for (double e = esc; ; e *= 0.97)
        {
            foreach (var p in piezas)
            {
                p.CW = (p.Sintetica ? (int)Math.Ceiling(p.PW * e / esc) : (int)Math.Ceiling((p.X1 - p.X0 + 1) * e)) + 2 * pad;
                p.CH = (p.Sintetica ? (int)Math.Ceiling(p.PH * e / esc) : (int)Math.Ceiling((p.Y1 - p.Y0 + 1) * e)) + 2 * pad;
            }
            var orden = new List<Pieza>(piezas); orden.Sort((a, b) => b.CH.CompareTo(a.CH));
            // estanterias, cada pieza en la primera fila donde quepa
            var filas = new List<int[]>(); // y, alto, xLibre
            bool ok = true; int yLibre = 0;
            foreach (var p in orden)
            {
                bool puesto = false;
                foreach (var f in filas) if (f[2] + p.CW <= w && p.CH <= f[1]) { p.CX = f[2]; p.CY = f[0]; f[2] += p.CW; puesto = true; break; }
                if (puesto) continue;
                if (yLibre + p.CH > h || p.CW > w) { ok = false; break; }
                filas.Add(new[] { yLibre, p.CH, p.CW }); p.CX = 0; p.CY = yLibre; yLibre += p.CH;
            }
            if (ok) { AEsc = e; break; }
            if (e < 0.2) throw new Exception("Las piezas no caben en el atlas.");
        }
        long ocup = 0; foreach (var p in piezas) ocup += (long)p.CW * p.CH;
        L("Atlas del motor {0}x{1} a escala {2:0.000}: {3} piezas, ocupacion {4:0}%", w, h, AEsc, piezas.Count, 100.0 * ocup / ((long)w * h));
    }

    // Copia (reducida con alfa premultiplicado) cada pieza a un atlas.
    // 'color' decide el color final de cada pixel de la fuente (macho/hembra/mascara).
    delegate void Color4(Pieza p, int x, int y, out double r, out double g, out double b);
    static byte[] Rasterizar(List<Pieza> piezas, Color4 color, bool sangrar)
    {
        var px = new byte[AW * AH * 4];
        foreach (var p in piezas)
        {
            int iw = p.CW - 2 * APad, ih = p.CH - 2 * APad;
            if (p.Sintetica)
            {
                for (int y = 0; y < ih; y++) for (int x = 0; x < iw; x++)
                {
                    int sx = Math.Min(p.PW - 1, (int)(x * p.PW / (double)iw)), sy = Math.Min(p.PH - 1, (int)(y * p.PH / (double)ih));
                    int s = (sy * p.PW + sx) * 4, o = ((p.CY + APad + y) * AW + p.CX + APad + x) * 4;
                    double r, g, b; color(p, sx, sy, out r, out g, out b);
                    if (r < 0) { px[o] = p.Px[s]; px[o + 1] = p.Px[s + 1]; px[o + 2] = p.Px[s + 2]; }
                    else { px[o] = (byte)b; px[o + 1] = (byte)g; px[o + 2] = (byte)r; }
                    px[o + 3] = p.Px[s + 3];
                }
                continue;
            }
            double inv = 1.0 / AEsc;
            for (int y = 0; y < ih; y++) for (int x = 0; x < iw; x++)
            {
                double sb = 0, sg = 0, sr = 0, sa = 0; int n = 0;
                int sx0 = p.X0 + (int)(x * inv), sy0 = p.Y0 + (int)(y * inv);
                int sx1 = Math.Max(sx0, Math.Min(p.X1, p.X0 + (int)((x + 1) * inv) - 1)), sy1 = Math.Max(sy0, Math.Min(p.Y1, p.Y0 + (int)((y + 1) * inv) - 1));
                for (int yy = sy0; yy <= sy1; yy++) for (int xx = sx0; xx <= sx1; xx++)
                {
                    n++; if (xx > p.X1 || yy > p.Y1 || !EnIsla(p, xx, yy)) continue;
                    double r, g, b; color(p, xx, yy, out r, out g, out b);
                    sb += b; sg += g; sr += r; sa += 1;
                }
                int o = ((p.CY + APad + y) * AW + p.CX + APad + x) * 4;
                if (sa > 0) { px[o] = (byte)(sb / sa); px[o + 1] = (byte)(sg / sa); px[o + 2] = (byte)(sr / sa); }
                px[o + 3] = (byte)(n > 0 ? 255.0 * sa / n : 0);
            }
        }
        if (sangrar) Sangrar(px);
        return px;
    }

    // sangrado de color hacia los pixeles transparentes: evita halos al
    // filtrar y al generar mipmaps (el alfa NO se toca)
    static void Sangrar(byte[] px)
    {
        var lleno = new bool[AW * AH];
        for (int i = 0; i < AW * AH; i++) lleno[i] = px[i * 4 + 3] > 0;
        for (int it = 0; it < 48; it++)
        {
            var nuevo = new List<int>();
            for (int y = 0; y < AH; y++) for (int x = 0; x < AW; x++)
            {
                int i = y * AW + x; if (lleno[i]) continue;
                int sb = 0, sg = 0, sr = 0, n = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= AW || yy >= AH) continue;
                    int q = yy * AW + xx; if (!lleno[q]) continue;
                    sb += px[q * 4]; sg += px[q * 4 + 1]; sr += px[q * 4 + 2]; n++;
                }
                if (n > 0) { px[i * 4] = (byte)(sb / n); px[i * 4 + 1] = (byte)(sg / n); px[i * 4 + 2] = (byte)(sr / n); nuevo.Add(i); }
            }
            if (nuevo.Count == 0) break;
            foreach (int i in nuevo) lleno[i] = true;
        }
    }

    static void GuardarPNG(int w, int h, byte[] buf, string path)
    {
        var b = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        var d = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
        for (int y = 0; y < h; y++) Marshal.Copy(buf, y * w * 4, d.Scan0 + y * d.Stride, w * 4);
        b.UnlockBits(d); b.Save(path, ImageFormat.Png); b.Dispose();
    }

    // De pixel de la FUENTE a pixel del atlas del MOTOR.
    static void AMotor(string pieza, double u, double v, out double mu, out double mv)
    {
        var p = PorId[pieza];
        if (p.Sintetica) { mu = p.CX + APad + u / p.PW * (p.CW - 2 * APad); mv = p.CY + APad + v / p.PH * (p.CH - 2 * APad); return; }
        // nunca fuera de la caja de su pieza (si no, muestrearia la vecina)
        u = Math.Max(p.X0, Math.Min(p.X1 + 1, u)); v = Math.Max(p.Y0, Math.Min(p.Y1 + 1, v));
        mu = p.CX + APad + (u - p.X0) * AEsc;
        mv = p.CY + APad + (v - p.Y0) * AEsc;
    }

    // --------------------------------------------------- color de la hembra
    static Dictionary<string, object> HEM;
    static double Liso(double a, double b, double x) { double t = Math.Max(0, Math.Min(1, (x - a) / (b - a))); return t * t * (3 - 2 * t); }
    static void ColorMacho(Pieza p, int x, int y, out double r, out double g, out double b)
    {
        if (p.Sintetica) { r = g = b = -1; return; }
        int q = y * SW + x; r = SR[q]; g = SG[q]; b = SB[q];
    }
    // PEDIDO: "las hembras suelen verse mas apagadas o palidas en garganta y
    // vientre". MEDIDO (Birds of the World): "paler, grayer throat and belly";
    // las hembras de la forma nominal tienen el pico todo negro.
    static void ColorHembra(Pieza p, int x, int y, out double r, out double g, out double b)
    {
        ColorMacho(p, x, y, out r, out g, out b);
        if (p.Sintetica) return;
        double w = 0; double[] destino = A(HEM, "gris_palido_rgb");
        if (p.Id == "cabeza")
        {
            var gz = O(HEM, "gorguera");
            w = D(gz, "fuerza") * Liso(D(gz, "v_desde"), D(gz, "v_hasta"), y);
        }
        else if (p.Id == "cuerpo")
        {
            var vz = O(HEM, "vientre");
            double cuello = Tronco.UCuello;
            if (x > cuello) w = D(vz, "fuerza") * Liso(cuello, cuello + D(vz, "rampa_px"), x) * (1 - Liso(D(vz, "u_cloaca") - 40, D(vz, "u_cloaca") + 40, x) * 0.6);
        }
        else if (p.Id == "pico")
        {
            // el rosa de la mandibula pasa a negruzco
            double rojo = Math.Max(0, r - Math.Max(g, b)) / 120.0;
            double k = D(HEM, "pico_oscurecer") * Math.Min(1, rojo * 1.5);
            r = r + (45 - r) * k; g = g + (40 - g) * k; b = b + (44 - b) * k;
            return;
        }
        if (w <= 0) return;
        double l = 0.299 * r + 0.587 * g + 0.114 * b;
        double gr = destino[0] * (0.55 + l / 255.0 * 0.6), gg = destino[1] * (0.55 + l / 255.0 * 0.6), gb = destino[2] * (0.55 + l / 255.0 * 0.6);
        r = Math.Min(255, r + (gr - r) * w); g = Math.Min(255, g + (gg - g) * w); b = Math.Min(255, b + (gb - b) * w);
    }
    // Mascara de iridiscencia: R = verde/turquesa metalico, G = destello
    // purpura de la cola, B = bronce/cobre (rabadilla, cola, coberteras).
    static void ColorMascara(Pieza p, int x, int y, out double r, out double g, out double b)
    {
        r = g = b = 0;
        if (p.Sintetica) return;
        int q = y * SW + x; double R = SR[q], Gc = SG[q], B = SB[q];
        double mx = Math.Max(R, Math.Max(Gc, B)), mn = Math.Min(R, Math.Min(Gc, B)), sat = mx - mn;
        double verde = Math.Max(0, (Gc - Math.Max(R, B * 0.85)) / 50.0) * Math.Min(1, sat / 70.0);
        double purp = (p.Id == "cola") ? Math.Max(0, (Math.Min(R, B) - Gc) / 35.0) * Math.Min(1, sat / 50.0) : 0;
        double bronce = (R > Gc && Gc > B) ? Math.Max(0, (R - B - 50) / 80.0) * Math.Min(1, mx / 170.0) : 0;
        if (p.Id == "cabeza" || p.Id == "pico" || p.Id.StartsWith("pata")) bronce = 0;
        if (p.Id == "pico" || p.Id.StartsWith("pata")) verde = 0;
        r = 255 * Math.Min(1, verde); g = 255 * Math.Min(1, purp); b = 255 * Math.Min(1, bronce);
    }

    // ============================================================ PROYECCIONES
    // Semiancho de una tira simetrica (tronco, pico) en la columna x.
    static class Tronco { public static double UCuello, UColaD, UColaV, VMedia; }
    static double[] SemiCol(Pieza p, double vmedia)
    {
        var s = new double[SW];
        for (int x = p.X0; x <= p.X1; x++)
        {
            int a = -1, z = -1;
            for (int y = p.Y0; y <= p.Y1; y++) if (EnIsla(p, x, y)) { if (a < 0) a = y; z = y; }
            s[x] = a < 0 ? 0 : Math.Max(0, Math.Min(vmedia - a, z - vmedia));
        }
        return s;
    }
    static double VMediaDe(Pieza p)
    {
        double s = 0; int n = 0;
        for (int x = p.X0; x <= p.X1; x++)
        {
            int a = -1, z = -1;
            for (int y = p.Y0; y <= p.Y1; y++) if (EnIsla(p, x, y)) { if (a < 0) a = y; z = y; }
            if (a >= 0 && z - a > 20) { s += (a + z) * 0.5; n++; }
        }
        return s / n;
    }
    static double[] SemiTronco, SemiPico; static double VPico;

    // Radio del lobulo de la cabeza en la direccion th (0 = hacia el pico).
    static double[][] RadioLobulo = new double[2][];
    static double[][] CentroLobulo = new double[2][];
    static double LineaMedia;
    static void MedirLobulos(Pieza cab, double[] cDer, double[] cIzq, double lineaMedia)
    {
        LineaMedia = lineaMedia; CentroLobulo[0] = cDer; CentroLobulo[1] = cIzq;
        for (int l = 0; l < 2; l++)
        {
            double fs = l == 0 ? 1 : -1; var c = CentroLobulo[l]; RadioLobulo[l] = new double[720];
            for (int k = 0; k < 720; k++)
            {
                double th = k * Math.PI / 360 - Math.PI, dx = fs * Math.Cos(th), dy = -Math.Sin(th), r = 0;
                for (double t = 0; t < 900; t += 0.5)
                {
                    double x = c[0] + dx * t, y = c[1] + dy * t;
                    if ((fs > 0 && x > lineaMedia) || (fs < 0 && x < lineaMedia)) break;
                    int xi = (int)Math.Round(x), yi = (int)Math.Round(y);
                    if (!EnIsla(cab, xi, yi)) break;
                    r = t;
                }
                RadioLobulo[l][k] = r;
            }
        }
    }
    static double Radio(int l, double th)
    {
        double f = (th + Math.PI) / Math.PI * 360; int a = (int)Math.Floor(f); double t = f - a;
        a = ((a % 720) + 720) % 720; int b = (a + 1) % 720;
        return RadioLobulo[l][a] * (1 - t) + RadioLobulo[l][b] * t;
    }

    // ============================================================ GEOMETRIA
    static Dictionary<string, object> M, F;
    static double Margen = 0.96;

    static Malla Construir(string postura, Dictionary<string, object> lod, out Dictionary<string, double> medidas)
    {
        var malla = new Malla();
        medidas = new Dictionary<string, double>();
        var pz = O(O(M, "posturas"), postura);
        double incl = D(pz, "inclinacion_cuerpo"), cab = D(pz, "cabeza"), colaInc = D(pz, "cola_inclinacion"), ahue = D(pz, "plumaje_ahuecado");
        string alas = (string)G(pz, "alas"), cola = (string)G(pz, "cola"); bool patas = (bool)G(pz, "patas");
        var partes = O(F, "partes");
        var proy = O(M, "proyecciones");

        // ---- TRONCO: tira dorsal (cola->cuello) y ventral (cuello->cola)
        var tr = O(partes, "tronco"); var se = O(tr, "semiejes_m");
        double rx = D(se, "x") * ahue, ry = D(se, "y") * ahue, hz = D(se, "z");
        double bulto = Val(tr, "abultamiento_pectoral"), pPopa = Val(tr, "exponente_popa");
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
        for (int mitad = 0; mitad < 2; mitad++)    // 0 dorsal, 1 ventral
        {
            var grid = new Vert[R + 1, S + 1];
            for (int i = 0; i <= R; i++)
            {
                double t = i / (double)R, s = 1 - 2 * t;   // s: +1 cuello, -1 cola
                double u = mitad == 0 ? Tronco.UCuello + (Tronco.UColaD - Tronco.UCuello) * t : Tronco.UCuello + (Tronco.UColaV - Tronco.UCuello) * t;
                double semi = SemiTronco[(int)Math.Round(u)] * Margen;
                for (int j = 0; j <= S; j++)
                {
                    double l = -1 + 2.0 * j / S;            // -1..1: -1 lado derecho del ave, +1 izquierdo
                    double phi = mitad == 0 ? l * Math.PI / 2 : Math.PI - l * Math.PI / 2;
                    var p = posTronco(s, phi);
                    double e = 1e-4;
                    var n = (posTronco(s, phi + e) - posTronco(s, phi - e)).Cross(posTronco(Math.Max(-1, s - e), phi) - posTronco(Math.Min(1, s + e), phi));
                    if (n.Len() < 1e-14) n = new V3(0, 0, s > 0 ? 1 : -1);
                    double mu, mv; AMotor("cuerpo", u, Tronco.VMedia - l * semi, out mu, out mv);
                    grid[i, j] = Vx(p, n.N(), mu, mv);
                }
            }
            for (int i = 0; i < R; i++) for (int j = 0; j < S; j++)
            {
                var a = grid[i, j]; var b = grid[i + 1, j]; var c = grid[i + 1, j + 1]; var d = grid[i, j + 1];
                // orientacion: normal hacia fuera
                var nf = (b.P - a.P).Cross(c.P - a.P); var cen = (a.P + c.P) * 0.5;
                if (nf.Dot(cen) >= 0) { malla.Add(a, b, c, false, "cuerpo"); malla.Add(a, c, d, false, "cuerpo"); }
                else { malla.Add(a, c, b, false, "cuerpo"); malla.Add(a, d, c, false, "cuerpo"); }
            }
        }

        // ---- CABEZA: dos lobulos (cada mitad de la cara, desdoblada de frente)
        var cb = O(partes, "cabeza"); var cc = V(A(cb, "centro_m")); var cs = O(cb, "semiejes_m");
        double hx = D(cs, "x"), hy = D(cs, "y"), hzz = D(cs, "z");
        Func<V3, int, double[]> uvCab = (p, lado) =>   // lado 0: derecho del ave (x>0)
        {
            var n = new V3(p.X / hx, (p.Y - cc.Y) / hy, (p.Z - cc.Z) / hzz).N();
            double fs = lado == 0 ? 1 : -1;
            double gam = Math.Acos(Math.Min(1, Math.Abs(n.X))), f = gam / (Math.PI / 2);
            double th = Math.Atan2(n.Y, n.Z);
            double r = Radio(lado, th) * f * Margen;
            var c = CentroLobulo[lado];
            return new[] { c[0] + fs * Math.Cos(th) * r, c[1] - Math.Sin(th) * r };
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
            var ps = new[] { posCab(i, j), posCab(i + 1, j), posCab(i + 1, j + 1), posCab(i, j + 1) };
            var cen = (ps[0] + ps[1] + ps[2] + ps[3]) * 0.25;
            int lado = cen.X >= 0 ? 0 : 1;
            var vs = new Vert[4];
            for (int k = 0; k < 4; k++) { var uv = uvCab(ps[k], lado); double mu, mv; AMotor("cabeza", uv[0], uv[1], out mu, out mv); vs[k] = Vx(ps[k], nCab(ps[k]), mu, mv); }
            malla.Add(vs[0], vs[1], vs[2], false, "cabeza"); malla.Add(vs[0], vs[2], vs[3], false, "cabeza");
        }

        // ---- OJOS: donde la textura tiene pintado el ojo (mapeo inverso)
        int OL = (int)D(lod, "ojo_lados");
        var pc = O(proy, "cabeza_lobulos");
        if (OL > 0)
        {
            double radio = D(O(partes, "ojos"), "radio_m"), rpx = D(pc, "ojo_radio_px");
            for (int lado = 0; lado < 2; lado++)
            {
                double fs = lado == 0 ? 1 : -1;
                double[] E = A(pc, lado == 0 ? "ojo_pintado_derecho_px" : "ojo_pintado_izquierdo_px");
                var c = CentroLobulo[lado];
                double dx = E[0] - c[0], dy = E[1] - c[1];
                double th = Math.Atan2(-dy, fs * dx), f = Math.Sqrt(dx * dx + dy * dy) / (Radio(lado, th) * Margen), gam = f * Math.PI / 2;
                var nn = new V3(fs * Math.Cos(gam), Math.Sin(gam) * Math.Sin(th), Math.Sin(gam) * Math.Cos(th));
                var c0 = new V3(cc.X + nn.X * hx, cc.Y + nn.Y * hy, cc.Z + nn.Z * hzz);
                if (lado == 0) { medidas["ojo_x"] = c0.X; medidas["ojo_y"] = c0.Y; medidas["ojo_z"] = c0.Z; }
                var n = nCab(c0);
                var arriba = (new V3(0, 1, 0) - n * n.Y).N(); var lat = n.Cross(arriba);
                double kz = fs * lat.Z;   // +1 si 'lat' apunta al pico
                var centro = c0 + n * (radio * 0.40);
                double mu, mv; AMotor("cabeza", E[0], E[1], out mu, out mv);
                var vc = Vx(centro, n, mu, mv);
                var anillo = new Vert[OL + 1];
                for (int k = 0; k <= OL; k++)
                {
                    double a = 2 * Math.PI * k / OL, ca = Math.Cos(a), sa = Math.Sin(a);
                    var p = c0 + lat * (ca * radio) + arriba * (sa * radio) + n * (radio * 0.08);
                    AMotor("cabeza", E[0] + ca * rpx * kz, E[1] - sa * rpx, out mu, out mv);
                    anillo[k] = Vx(p, (n * 0.6 + (lat * ca + arriba * sa) * 0.4).N(), mu, mv);
                }
                for (int k = 0; k < OL; k++)
                {
                    var nf = (anillo[k].P - vc.P).Cross(anillo[k + 1].P - vc.P);
                    if (nf.Dot(n) > 0) malla.Add(vc, anillo[k], anillo[k + 1], false, "cabeza");
                    else malla.Add(vc, anillo[k + 1], anillo[k], false, "cabeza");
                }
            }
        }

        // ---- PICO: cono recto; arriba = linea central de la isla, abajo =
        // los bordes (mandibula rosada en la base, punta negra)
        var pi = O(partes, "pico"); var pb = V(A(pi, "base_m"));
        double pl = D(pi, "largo_m"), pax = D(pi, "semiancho_base_m"), pay = D(pi, "semialto_base_m"), prp = D(pi, "radio_punta_m");
        var pp = O(proy, "pico"); int PL = (int)D(lod, "pico_lados"), PSg = (int)D(lod, "pico_anillos");
        double uB = D(pp, "u_base"), uP = D(pp, "u_punta");
        var gp = new Vert[PSg + 1, PL + 1];
        for (int i = 0; i <= PSg; i++)
        {
            double t = i / (double)PSg, ax = pax + (prp - pax) * t, ay = pay + (prp - pay) * t;
            double u = uB + (uP - uB) * t, semi = SemiPico[(int)Math.Round(u)] * Margen;
            for (int j = 0; j <= PL; j++)
            {
                double th = 2 * Math.PI * j / PL;   // 0 arriba; x = -sin
                var p = pb + new V3(-Math.Sin(th) * ax, Math.Cos(th) * ay, pl * t);
                var n = new V3(-Math.Sin(th) / ax, Math.Cos(th) / ay, (pax - prp) / pl / Math.Max(ax, 1e-5)).N();
                double frac = (th <= Math.PI ? th : 2 * Math.PI - th) / Math.PI;   // 0 arriba, 1 abajo
                double ladoS = th <= Math.PI ? 1 : -1;   // x<0 (izquierdo) para th en (0,pi)
                double mu, mv; AMotor("pico", u, VPico + ladoS * frac * semi, out mu, out mv);
                gp[i, j] = Vx(p, n, mu, mv);
            }
        }
        for (int i = 0; i < PSg; i++) for (int j = 0; j < PL; j++)
        {
            var a = gp[i, j]; var b = gp[i, j + 1]; var c = gp[i + 1, j + 1]; var d = gp[i + 1, j];
            var nf = (b.P - a.P).Cross(c.P - a.P);
            if (nf.Dot(a.N) > 0) { malla.Add(a, b, c, false, "cabeza"); malla.Add(a, c, d, false, "cabeza"); }
            else { malla.Add(a, c, b, false, "cabeza"); malla.Add(a, d, c, false, "cabeza"); }
        }
        medidas["punta_pico_z"] = pb.Z + pl;

        // ---- POSE de la cabeza (pivote en el cuello)
        var cuello = new V3(0, cc.Y - 0.001, cc.Z - hzz + 0.002);
        var cabeza = new HashSet<Vert>();
        foreach (var t in malla.Tris) if (t.Grupo == "cabeza") { cabeza.Add(t.A); cabeza.Add(t.B); cabeza.Add(t.C); }
        foreach (var v in cabeza) { v.P = RotX(v.P, cuello, -cab); v.N = RotXv(v.N, -cab); }

        // ---- TARJETAS
        var tj = O(proy, "tarjetas");
        var ala = O(partes, "alas"); var hombro = V(A(ala, "hombro_m"));
        double largoExt = Val(ala, "largo_extendida_m"), largoPleg = Val(ala, "largo_plegada_m");
        double anchoPleg = D(tj, "ala_plegada_ancho_relativo"), anchoColaPleg = D(tj, "cola_plegada_ancho_relativo");
        var colaP = O(partes, "cola"); var baseCola = V(A(colaP, "base_m"));
        double largoCola = D(colaP, "largo_m");

        if (alas == "plegadas")
        {
            for (int lado = -1; lado <= 1; lado += 2)
            {
                // ala plegada: la misma pieza con la cuerda comprimida (las
                // primarias se apilan); el borde de ataque arriba
                var raiz = new V3(hombro.X * lado * 1.0, hombro.Y - 0.0006, hombro.Z);
                var dir = new V3(-lado * 0.07, 0.07, -1).N();
                var ataque = new V3(lado * 0.30, 1, 0).N();
                Tarjeta(malla, O(tj, lado > 0 ? "ala_derecha" : "ala_izquierda"), raiz, dir, ataque, largoPleg, anchoPleg, "cuerpo", 1.0);
            }
        }
        else
        {
            bool mundo = postura == "VUELO_ESTACIONARIO";
            for (int lado = -1; lado <= 1; lado += 2)
            {
                var raiz = new V3(hombro.X * lado, hombro.Y, hombro.Z);
                V3 dir, ataque;
                if (alas == "arriba") { dir = new V3(lado * 0.72, 0.68, -0.12).N(); ataque = new V3(0, 0.15, 1).N(); }
                else { dir = new V3(lado, -0.18, -0.08).N(); ataque = new V3(0, 0, 1); }
                if (mundo) { dir = RotXv(dir, incl); ataque = RotXv(ataque, incl); }   // se deshace con la pose del cuerpo
                Tarjeta(malla, O(tj, lado > 0 ? "ala_derecha" : "ala_izquierda"), raiz, dir, ataque, largoExt, 1.0, "ala", 1.0);
            }
        }

        // cola: abierta en abanico o plegada (la misma pieza estrechada)
        {
            var dir = RotXv(new V3(0, 0, -1), -colaInc);
            var der = new V3(1, 0, 0);
            Tarjeta(malla, O(tj, "cola"), baseCola, dir, der, largoCola, cola == "abierta" ? 1.0 : anchoColaPleg, "cuerpo", 1.0);
            medidas["punta_cola_z"] = (baseCola + dir * largoCola).Z;
        }

        if (patas)
        {
            var pt = O(partes, "patas"); var pp2 = V(A(pt, "posicion_m"));
            double lp = Val(pt, "largo_visible_m");
            for (int lado = -1; lado <= 1; lado += 2)
                {
                    // la pata agarra la percha: la tarjeta queda HORIZONTAL en el mundo
                    var dirP = RotXv(new V3(0, 0, 1), incl);
                    Tarjeta(malla, O(tj, lado > 0 ? "pata_derecha" : "pata_izquierda"), new V3(pp2.X * lado, pp2.Y, pp2.Z) - dirP * (lp * 0.45), dirP, new V3(lado, 0, 0), lp, 1.0, "cuerpo", 1.0);
                }
        }

        // ---- PESOS DE IRIDISCENCIA (en la pose neutra: eje del cuerpo por Z)
        PesosIridiscencia(malla);

        // ---- POSE del cuerpo entero
        Posar(malla, incl);
        medidas["triangulos"] = malla.Tris.Count;
        medidas["largo_total_neutro"] = medidas["punta_pico_z"] - (baseCola.Z - largoCola);
        medidas["envergadura"] = 2 * (Math.Abs(hombro.X) + largoExt);
        return malla;
    }

    // ⭐ PESOS DE IRIDISCENCIA por vertice (extension "v x y z gorguera dorso"
    // que lee Colibries::cargarObj). Salen de la MASCARA (en el espacio del
    // atlas) muestreada en la UV de cada vertice:
    //   gorguera = verde metalico de la GARGANTA (lado ventral, de la barbilla
    //              al pecho alto): el esmeralda que "destella" con el sol;
    //   dorso    = el resto del verde (corona, nuca, dorso) + los reflejos
    //              cobrizos/bronce de alas y cola + el destello purpura de la cola.
    // PEDIDO: "verde brillante con reflejos cobrizos en alas y cola; destellos
    // purpura/bronce". Se calcula en la pose NEUTRA (antes de Posar).
    static void PesosIridiscencia(Malla malla)
    {
        var cab = O(O(F, "partes"), "cabeza");
        double cy = A(cab, "centro_m")[1];
        foreach (var t in malla.Tris)
            foreach (var v in new[] { t.A, t.B, t.C })
            {
                if (t.Grupo == "borron" || t.Grupo == "nido" || t.Grupo == "huevo") { v.WG = v.WD = 0; continue; }
                double r = 0, g = 0, b = 0; int n = 0;
                int ux = (int)Math.Round(v.U), uy = (int)Math.Round(v.Vv);
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        int x = Math.Max(0, Math.Min(AW - 1, ux + dx)), y = Math.Max(0, Math.Min(AH - 1, uy + dy));
                        int q = (y * AW + x) * 4;
                        // Rasterizar deja BGRA (GDI+): 2 = R, 1 = G, 0 = B
                        r += Mascara[q + 2]; g += Mascara[q + 1]; b += Mascara[q]; n++;
                    }
                // x1,6: la mascara es conservadora (solo las escamas mas saturadas pasan de 0,6)
                r = Math.Min(1, 1.6 * r / (255.0 * n)); g = Math.Min(1, 1.6 * g / (255.0 * n)); b = Math.Min(1, 1.6 * b / (255.0 * n));
                // El verde OSCURO de la corona y la nuca (la lamina lo pinta apagado) no
                // pasa el umbral de la mascara: tambien cuenta el tono verde del atlas.
                {
                    int q0 = (Math.Max(0, Math.Min(AH - 1, uy)) * AW + Math.Max(0, Math.Min(AW - 1, ux))) * 4;
                    double aR = AtlasM[q0 + 2], aG = AtlasM[q0 + 1], aB = AtlasM[q0];
                    double tono = Math.Max(0, Math.Min(1, (aG - Math.Max(aR, aB) - 6) / 20.0));
                    if (t.Grupo == "cabeza" || t.Grupo == "cuerpo") r = Math.Max(r, 0.85 * tono);
                }
                double garganta = Liso(0.006, 0.012, v.P.Z) * Liso(cy - 0.0005, cy - 0.0030, v.P.Y) * Liso(0.25, -0.15, v.N.Y);
                if (t.Grupo == "ala") garganta = 0;
                v.WG = Math.Round(Math.Min(1, r * garganta), 3);
                v.WD = Math.Round(Math.Min(1, r * (1 - garganta) + 0.55 * b + g), 3);
            }
    }

    static void Posar(Malla malla, double incl)
    {
        var todos = new HashSet<Vert>();
        foreach (var t in malla.Tris) { todos.Add(t.A); todos.Add(t.B); todos.Add(t.C); }
        foreach (var v in todos) { v.P = RotX(v.P, new V3(0, 0, 0), -incl); v.N = RotXv(v.N, -incl); }
    }

    // Una tarjeta: la pieza entera como quad. Su eje raiz->punta de la imagen
    // va por 'dir'; el punto 'ataque_px' de la imagen queda del lado 'ataque'.
    // 'ancho' (0..1) comprime la tarjeta en perpendicular al eje.
    static void Tarjeta(Malla m, Dictionary<string, object> def, V3 raiz, V3 dir, V3 ataque, double largo, double ancho, string grupo, double alfa)
    {
        var p = PorId[(string)G(def, "pieza")];
        double[] r = A(def, "raiz_px"), t = A(def, "punta_px"), at = A(def, "ataque_px");
        double ax = t[0] - r[0], ay = t[1] - r[1], lpx = Math.Sqrt(ax * ax + ay * ay); ax /= lpx; ay /= lpx;
        double k = lpx / largo;
        double qx = -ay, qy = ax;
        double signo = ((at[0] - r[0]) * qx + (at[1] - r[1]) * qy) >= 0 ? 1 : -1;
        dir = dir.N();
        var lado = (ataque - dir * ataque.Dot(dir)).N() * signo;
        double X0, Y0, X1, Y1;
        if (p.Sintetica) { X0 = 0; Y0 = 0; X1 = p.PW; Y1 = p.PH; } else { X0 = p.X0; Y0 = p.Y0; X1 = p.X1 + 1; Y1 = p.Y1 + 1; }
        double[,] esq = { { X0, Y0 }, { X1, Y0 }, { X1, Y1 }, { X0, Y1 } };
        var vs = new Vert[4];
        var n = dir.Cross(lado).N();
        for (int i = 0; i < 4; i++)
        {
            double dx = esq[i, 0] - r[0], dy = esq[i, 1] - r[1];
            double a = (dx * ax + dy * ay) / k, b = (dx * qx + dy * qy) / k * ancho;
            double mu, mv; AMotor(p.Id, esq[i, 0], esq[i, 1], out mu, out mv);
            vs[i] = Vx(raiz + dir * a + lado * b, n, mu, mv);
        }
        m.Add(vs[0], vs[1], vs[2], true, grupo, alfa); m.Add(vs[0], vs[2], vs[3], true, grupo, alfa);
    }

    // ============================================================ BORRON
    // El ala bate 50-70 veces por segundo: no se puede dibujar. Lo que el ojo
    // ve es un abanico translucido, mas denso en los extremos de la batida
    // (ahi el ala se frena y pasa mas tiempo). Cobertura promedio en el
    // angulo a: c(r)/(r*A) * 1/(pi*sqrt(1-x^2)), con x = 2a/A.
    static Pieza CrearBorron(Pieza ala, double[] raiz, double[] punta, double amplitudGrados, double alfaMax)
    {
        double ax = punta[0] - raiz[0], ay = punta[1] - raiz[1], lpx = Math.Sqrt(ax * ax + ay * ay); ax /= lpx; ay /= lpx;
        double qx = -ay, qy = ax;
        int nr = (int)lpx;
        var col = new double[nr, 4];
        for (int i = 0; i < nr; i++)
        {
            double sr = 0, sg = 0, sb = 0; int n = 0;
            for (double b = -600; b <= 600; b += 1)
            {
                int x = (int)Math.Round(raiz[0] + ax * i + qx * b), y = (int)Math.Round(raiz[1] + ay * i + qy * b);
                if (!EnIsla(ala, x, y)) continue;
                int q = y * SW + x; sr += SR[q]; sg += SG[q]; sb += SB[q]; n++;
            }
            if (n > 0) { col[i, 0] = sr / n; col[i, 1] = sg / n; col[i, 2] = sb / n; }
            col[i, 3] = n;   // cuerda en px
        }
        double A = amplitudGrados * Math.PI / 180;
        int W = 128, H = (int)Math.Ceiling(128 * 2 * Math.Sin(A / 2)) + 2;
        double esc = lpx / W;
        var px = new byte[W * H * 4];
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        {
            double dx = x + 0.5, dy = (H / 2.0) - (y + 0.5);
            double rr = Math.Sqrt(dx * dx + dy * dy) * esc, ang = Math.Atan2(dy, dx);
            int o = (y * W + x) * 4;
            int ri = (int)rr; if (ri >= nr || ri < 1 || Math.Abs(ang) > A / 2) continue;
            double xn = Math.Min(0.96, Math.Abs(2 * ang / A));
            double cob = col[ri, 3] / (rr * A) / (Math.PI * Math.Sqrt(1 - xn * xn)) * 1.2;
            double a = Math.Min(alfaMax, cob);
            px[o] = (byte)col[ri, 2]; px[o + 1] = (byte)col[ri, 1]; px[o + 2] = (byte)col[ri, 0]; px[o + 3] = (byte)(255 * a);
        }
        return new Pieza { Id = "borron", Sintetica = true, Px = px, PW = W, PH = H };
    }

    static Malla ConstruirBorron(string postura)
    {
        var m = new Malla();
        var pz = O(O(M, "posturas"), postura); double incl = D(pz, "inclinacion_cuerpo");
        var b = O(M, "borron"); var bp = O(b, postura);
        var ala = O(O(F, "partes"), "alas"); var hombro = V(A(ala, "hombro_m"));
        double largo = Val(ala, "largo_extendida_m");
        var pb = PorId["borron"];
        double amp = D(b, "amplitud_grados") * Math.PI / 180;
        var def = new Dictionary<string, object> {
            { "pieza", "borron" }, { "raiz_px", new ArrayList { 0.0, pb.PH / 2.0 } }, { "punta_px", new ArrayList { (double)pb.PW, pb.PH / 2.0 } },
            { "ataque_px", new ArrayList { 0.0, 0.0 } } };
        double plano = D(bp, "plano_grados");   // 0 = plano horizontal del mundo
        bool mundo = (bool)G(bp, "plano_en_el_mundo");
        for (int lado = -1; lado <= 1; lado += 2)
        {
            var raiz = new V3(hombro.X * lado, hombro.Y, hombro.Z);
            var dir = new V3(lado, 0, 0);
            var ataque = RotXv(new V3(0, 0, 1), -plano);
            if (mundo) ataque = RotXv(ataque, incl);
            Tarjeta(m, def, raiz, dir, ataque, largo, 1.0, "borron", -1);
        }
        Posar(m, incl);
        return m;
    }

    // ============================================================ NIDO
    // PEDIDO (de la tarea): "si es barato, prepara el modelo del nido". MEDIDO
    // (Birds of the World): copa solida de fibras y pasto, atada con telarana y
    // con liquen por fuera, sobre una rama horizontal; dos huevos blancos.
    static Pieza CrearTexturaNido(int lado)
    {
        var px = new byte[lado * lado * 4]; var rnd = new Random(1830);
        var ruido = new double[lado / 3 + 2, lado / 3 + 2];
        for (int i = 0; i < ruido.GetLength(0); i++) for (int j = 0; j < ruido.GetLength(1); j++) ruido[i, j] = rnd.NextDouble();
        for (int y = 0; y < lado; y++) for (int x = 0; x < lado; x++)
        {
            int o = (y * lado + x) * 4;
            if (x >= lado * 3 / 4 && y < lado / 4) { px[o] = 238; px[o + 1] = 244; px[o + 2] = 246; px[o + 3] = 255; continue; }   // huevo
            double fx = x / 3.0, fy = y / 3.0; int ix = (int)fx, iy = (int)fy; double tx = fx - ix, ty = fy - iy;
            double nv = ruido[iy, ix] * (1 - tx) * (1 - ty) + ruido[iy, ix + 1] * tx * (1 - ty) + ruido[iy + 1, ix] * (1 - tx) * ty + ruido[iy + 1, ix + 1] * tx * ty;
            double fibra = 0.5 + 0.5 * Math.Sin(x * 0.9 + Math.Sin(y * 0.21) * 3);
            double liquen = nv > 0.62 ? 1 : 0;
            double r = 118 + 40 * fibra * 0.5 - 20 * nv, g = 108 + 30 * fibra * 0.5 - 15 * nv, b = 86 + 10 * fibra * 0.5;
            if (liquen > 0) { r = 150 + 30 * nv; g = 162 + 25 * nv; b = 138 + 20 * nv; }
            if (rnd.NextDouble() < 0.04) { r += 40; g += 40; b += 40; }   // hebras de telarana
            px[o] = (byte)Math.Min(255, b); px[o + 1] = (byte)Math.Min(255, g); px[o + 2] = (byte)Math.Min(255, r); px[o + 3] = 255;
        }
        return new Pieza { Id = "nido", Sintetica = true, Px = px, PW = lado, PH = lado };
    }

    static Malla ConstruirNido(out Dictionary<string, double> med)
    {
        var m = new Malla(); med = new Dictionary<string, double>();
        var nd = O(M, "nido");
        double rExt = D(nd, "diametro_exterior_m") / 2, rInt = D(nd, "diametro_interior_m") / 2, alto = D(nd, "alto_m"), prof = D(nd, "profundidad_copa_m");
        int lados = (int)D(nd, "lados"), anillos = 5;
        var pn = PorId["nido"];
        // perfil: base -> pared exterior -> borde -> pared interior -> fondo de la copa
        var perfil = new List<double[]>();   // radio, altura, v (0..1)
        for (int i = 0; i <= anillos; i++) { double t = i / (double)anillos; perfil.Add(new[] { rExt * (0.55 + 0.45 * Math.Sin(t * Math.PI / 2)), alto * t }); }
        perfil.Add(new[] { (rExt + rInt) / 2, alto * 1.03 });
        for (int i = 0; i <= anillos; i++) { double t = i / (double)anillos; perfil.Add(new[] { rInt * Math.Cos(t * Math.PI / 2 * 0.9), alto - prof * Math.Sin(t * Math.PI / 2) }); }
        double vTot = 0; var vAc = new double[perfil.Count];
        for (int i = 1; i < perfil.Count; i++) { vTot += Math.Sqrt(Math.Pow(perfil[i][0] - perfil[i - 1][0], 2) + Math.Pow(perfil[i][1] - perfil[i - 1][1], 2)); vAc[i] = vTot; }
        var g = new Vert[perfil.Count, lados + 1];
        for (int i = 0; i < perfil.Count; i++) for (int j = 0; j <= lados; j++)
        {
            double a = 2 * Math.PI * j / lados;
            var p = new V3(Math.Cos(a) * perfil[i][0], perfil[i][1], Math.Sin(a) * perfil[i][0]);
            double mu, mv; AMotor("nido", (j / (double)lados) * pn.PW * 0.74, (0.26 + 0.74 * vAc[i] / vTot) * pn.PH * 0.999, out mu, out mv);
            g[i, j] = Vx(p, new V3(Math.Cos(a), 0.3, Math.Sin(a)).N(), mu, mv);
        }
        for (int i = 0; i + 1 < perfil.Count; i++) for (int j = 0; j < lados; j++)
        { m.Add(g[i, j], g[i, j + 1], g[i + 1, j + 1], true, "nido"); m.Add(g[i, j], g[i + 1, j + 1], g[i + 1, j], true, "nido"); }
        // los dos huevos blancos: elipsoides pequenos en el fondo de la copa
        double hl = D(nd, "huevo_largo_m") / 2, ha = D(nd, "huevo_ancho_m") / 2;
        for (int h = 0; h < 2; h++)
        {
            var c = new V3((h == 0 ? -1 : 1) * ha * 1.05, alto - prof + ha * 0.9, 0);
            int er = 4, es = 6; var ge = new Vert[er + 1, es + 1];
            for (int i = 0; i <= er; i++) for (int j = 0; j <= es; j++)
            {
                double th = Math.PI * i / er, ph = 2 * Math.PI * j / es;
                var n = new V3(Math.Sin(th) * Math.Cos(ph), Math.Sin(th) * Math.Sin(ph), Math.Cos(th));
                double mu, mv; AMotor("nido", pn.PW * 0.87, pn.PH * 0.12, out mu, out mv);
                ge[i, j] = Vx(c + new V3(n.X * ha, n.Y * ha, n.Z * hl), n, mu, mv);
            }
            for (int i = 0; i < er; i++) for (int j = 0; j < es; j++)
            { m.Add(ge[i, j], ge[i + 1, j], ge[i + 1, j + 1], true, "huevo"); m.Add(ge[i, j], ge[i + 1, j + 1], ge[i, j + 1], true, "huevo"); }
        }
        med["triangulos"] = m.Tris.Count;
        return m;
    }

    // ============================================================ RENDER
    static byte[] ARender;
    static void Muestrear(double u, double v, out double r, out double g, out double b, out double a)
    {
        u -= 0.5; v -= 0.5;
        int x0 = (int)Math.Floor(u), y0 = (int)Math.Floor(v); double fx = u - x0, fy = v - y0;
        r = g = b = a = 0;
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++)
        {
            int x = Math.Max(0, Math.Min(AW - 1, x0 + i)), y = Math.Max(0, Math.Min(AH - 1, y0 + j));
            double w = (i == 0 ? 1 - fx : fx) * (j == 0 ? 1 - fy : fy);
            int o = (y * AW + x) * 4; double al = ARender[o + 3] / 255.0;
            b += ARender[o] * w * al; g += ARender[o + 1] * w * al; r += ARender[o + 2] * w * al; a += al * w;
        }
        if (a > 1e-6) { r /= a; g /= a; b /= a; }
    }

    static byte[] Render(List<Malla> ms, double yaw, double pitch, int W, int H, double margen, out double escala)
    {
        var luz = new V3(0.35, 0.85, 0.45).N();
        Func<V3, V3> cam = p => RotX(RotY(p, yaw), new V3(0, 0, 0), pitch);
        double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
        var todos = new List<Tri>(); foreach (var m in ms) todos.AddRange(m.Tris);
        foreach (var t in todos) foreach (var v in new[] { t.A, t.B, t.C })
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
        todos.Sort((a, b) => (a.Alfa < 0 ? 1 : 0).CompareTo(b.Alfa < 0 ? 1 : 0));
        foreach (var t in todos)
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
                if (t.Alfa >= 0 && t.DobleCara && a < 0.5) continue;
                var n = (nA * w0 + nB * w1 + nC * w2).N();
                if (!frente) n = -n;
                double ilum = 0.50 + 0.62 * Math.Max(0, n.Dot(cam(luz)));
                if (t.DobleCara) ilum = 0.55 + 0.5 * Math.Abs(n.Dot(cam(luz)));
                double rr = Math.Min(255, r * ilum), gg = Math.Min(255, g * ilum), bb = Math.Min(255, b * ilum);
                if (t.Alfa < 0)
                {
                    rr = rr * a + col[i * 4 + 2] * (1 - a); gg = gg * a + col[i * 4 + 1] * (1 - a); bb = bb * a + col[i * 4] * (1 - a);
                }
                else zb[i] = z;
                col[i * 4] = (byte)bb; col[i * 4 + 1] = (byte)gg; col[i * 4 + 2] = (byte)rr;
            }
        }
        return col;
    }

    static void Lamina(List<Malla> m, string titulo, string path)
    {
        int W = 560, H = 400;
        var vistas = new[] {
            new { N = "lateral derecha", Yaw = -90.0, Pitch = 0.0 },
            new { N = "tres cuartos (desde arriba-delante)", Yaw = -40.0, Pitch = 22.0 },
            new { N = "dorsal (desde arriba)", Yaw = 0.0, Pitch = 90.0 },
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
                int cm = (int)Math.Round(0.01 * esc);
                g.FillRectangle(Brushes.Black, ox + 12, oy + H - 18, cm, 4);
                using (var f = new Font("Segoe UI", 9)) g.DrawString("1 cm", f, Brushes.Black, ox + 16 + cm, oy + H - 25);
            }
        }
        hoja.Save(path, ImageFormat.Png); hoja.Dispose();
    }

    // -------------------------------------------------------------------- OBJ
    static void ExportarOBJ(Malla m, string obj, string nombre, string atlas)
    {
        var sb = new StringBuilder();
        sb.AppendLine("# Colibri berilo (Saucerottia beryllina) -- " + nombre + ". GENERADO por tools/colibri_berilo/ConstruirBerilo.ps1. Unidades: metros. +Y arriba, +Z hacia el pico.");
        sb.AppendLine("# Tarjetas de doble cara con prueba de alfa: desactivar el descarte de caras traseras.");
        sb.AppendLine("mtllib " + Path.GetFileNameWithoutExtension(obj) + ".mtl");
        sb.AppendLine("# v x y z gorguera dorso (los dos ultimos: pesos de iridiscencia, ver Colibries::cargarObj)");
        sb.AppendLine("# g opaco: prueba de alfa; g borron: el abanico translucido de las alas (pase con mezcla)");
        sb.AppendLine("usemtl berilo");
        int i = 1;
        var orden = new List<Tri>();
        orden.AddRange(m.Tris.FindAll(x => x.Grupo != "borron"));
        orden.AddRange(m.Tris.FindAll(x => x.Grupo == "borron"));
        string grupoAct = "";
        foreach (var t in orden)
        {
            string gr = t.Grupo == "borron" ? "borron" : "opaco";
            if (gr != grupoAct) { sb.AppendLine("g " + gr); grupoAct = gr; }
            foreach (var v in new[] { t.A, t.B, t.C })
                sb.AppendFormat(CI, "v {0:0.000000} {1:0.000000} {2:0.000000} {8:0.000} {9:0.000}\nvt {3:0.000000} {4:0.000000}\nvn {5:0.0000} {6:0.0000} {7:0.0000}\n",
                    v.P.X, v.P.Y, v.P.Z, v.U / AW, 1 - v.Vv / AH, v.N.X, v.N.Y, v.N.Z, v.WG, v.WD);
            sb.AppendFormat("f {0}/{0}/{0} {1}/{1}/{1} {2}/{2}/{2}\n", i, i + 1, i + 2);
            i += 3;
        }
        File.WriteAllText(obj, sb.ToString(), new UTF8Encoding(false));
        File.WriteAllText(Path.ChangeExtension(obj, ".mtl"),
            "newmtl berilo\nKa 1 1 1\nKd 1 1 1\nKs 0.15 0.15 0.15\nNs 40\nmap_Kd " + atlas + "\nmap_d " + atlas + "\n", new UTF8Encoding(false));
    }

    // ------------------------------------------------- Verificacion cruzada .h
    static int VerificarCabecera(string hPath, Dictionary<string, double> esperados)
    {
        var txt = File.ReadAllText(hPath);
        int fallos = 0;
        foreach (var kv in esperados)
        {
            var mm = Regex.Match(txt, @"constexpr\s+(?:float|int)\s+" + kv.Key + @"\s*=\s*([-0-9.eE+]+)f?\s*;");
            if (!mm.Success) { L("  FALTA en la cabecera: {0}", kv.Key); fallos++; continue; }
            double h = double.Parse(mm.Groups[1].Value, CI);
            if (Math.Abs(h - kv.Value) > 1e-6) { L("  DIFIERE {0}: cabecera={1} herramienta={2}", kv.Key, h, kv.Value); fallos++; }
        }
        L("Verificacion cruzada BeriloModelo3D.h <-> JSON/herramienta: {0} constantes, {1} fallos", esperados.Count, fallos);
        return fallos;
    }

    // ------------------------------------------------------------- Principal
    public static string Ejecutar(string raiz, string fuentePng)
    {
        Log.Clear(); PorId.Clear();
        string jsonPath = Path.Combine(raiz, "AI simulator", "Mamiferos", "Colibris", "53_COLIBRI_BERILO_ANATOMIA.json");
        var js = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };
        var doc = (Dictionary<string, object>)js.DeserializeObject(File.ReadAllText(jsonPath, Encoding.UTF8));
        M = O(doc, "modelo_3d"); F = O(doc, "capa_1_forma_externa"); HEM = O(M, "hembra");

        CargarFuente(fuentePng);
        L("Fuente {0}x{1} (sin alfa; rejilla y rotulos encima)", SW, SH);
        var lim = O(M, "limpieza");
        FondoInicial(lim);
        Limpiar(lim);
        Segmentar(lim);

        var piezas = new List<Pieza>();
        foreach (var o in Lista(G(M, "piezas")))
        {
            var p = PiezaDeRect((string)G(o, "id"), A(o, "rect_px"));
            piezas.Add(p); PorId[p.Id] = p;
        }

        // proyecciones medidas del alfa
        var proy = O(M, "proyecciones");
        var tt = O(proy, "tronco_tira"); var cu = PorId["cuerpo"];
        Tronco.VMedia = VMediaDe(cu);
        SemiTronco = SemiCol(cu, Tronco.VMedia);
        double[] busca = A(tt, "busqueda_cuello_px"); double mejor = 1e9;
        for (int x = (int)busca[0]; x <= (int)busca[1]; x++) if (SemiTronco[x] < mejor) { mejor = SemiTronco[x]; Tronco.UCuello = x; }
        Tronco.UColaD = cu.X0 + D(tt, "recorte_extremos_px"); Tronco.UColaV = cu.X1 - D(tt, "recorte_extremos_px");
        L("Tronco: linea media v={0:0.0}, cuello en u={1} (semiancho {2:0} px), cola dorsal u={3}, cola ventral u={4}", Tronco.VMedia, Tronco.UCuello, mejor, Tronco.UColaD, Tronco.UColaV);
        var pk = PorId["pico"]; VPico = VMediaDe(pk); SemiPico = SemiCol(pk, VPico);
        L("Pico: linea media v={0:0.0}; semiancho en la base {1:0} px, a media longitud {2:0} px", VPico,
          SemiPico[(int)D(O(proy, "pico"), "u_base")], SemiPico[(int)((D(O(proy, "pico"), "u_base") + D(O(proy, "pico"), "u_punta")) / 2)]);
        var pc = O(proy, "cabeza_lobulos");
        MedirLobulos(PorId["cabeza"], A(pc, "centro_lobulo_derecho_del_ave_px"), A(pc, "centro_lobulo_izquierdo_del_ave_px"), D(pc, "linea_media_u"));

        // piezas sinteticas: borron de ala y nido
        var tj = O(proy, "tarjetas"); var ai = O(tj, "ala_izquierda");
        var borr = CrearBorron(PorId["ala_izquierda"], A(ai, "raiz_px"), A(ai, "punta_px"), D(O(M, "borron"), "amplitud_grados"), D(O(M, "borron"), "alfa_max"));
        piezas.Add(borr); PorId["borron"] = borr;
        var nido = CrearTexturaNido(96); piezas.Add(nido); PorId["nido"] = nido;

        double[] apx = A(M, "atlas_motor_px");
        Empaquetar(piezas, (int)apx[0], (int)apx[1], D(M, "atlas_motor_escala"), (int)D(M, "atlas_motor_margen_px"));
        AtlasM = Rasterizar(piezas, ColorMacho, true);
        AtlasH = Rasterizar(piezas, ColorHembra, true);
        Mascara = Rasterizar(piezas, ColorMascara, false);

        string dirSal = Path.Combine(raiz, "resourcepacks", "Modelos", "Animales", "ColibriBerilo");
        Directory.CreateDirectory(dirSal);
        GuardarPNG(AW, AH, AtlasM, Path.Combine(dirSal, "berilo_macho_atlas.png"));
        GuardarPNG(AW, AH, AtlasH, Path.Combine(dirSal, "berilo_hembra_atlas.png"));
        {
            // la mascara a la mitad: es baja frecuencia
            int mw = AW / 2, mh = AH / 2; var mm = new byte[mw * mh * 4];
            for (int y = 0; y < mh; y++) for (int x = 0; x < mw; x++)
                for (int c = 0; c < 3; c++)
                {
                    int s = 0; for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++) s += Mascara[((2 * y + dy) * AW + 2 * x + dx) * 4 + c];
                    mm[(y * mw + x) * 4 + c] = (byte)(s / 4); mm[(y * mw + x) * 4 + 3] = 255;
                }
            GuardarPNG(mw, mh, mm, Path.Combine(dirSal, "berilo_iridiscencia.png"));
        }
        // mapa de piezas
        var sb2 = new StringBuilder();
        sb2.AppendLine("{");
        sb2.AppendLine("  \"_meta\": \"GENERADO por tools/colibri_berilo/ConstruirBerilo.ps1 a partir de AI simulator/Mamiferos/Colibris/53_COLIBRI_BERILO_ANATOMIA.json. No editar a mano.\",");
        sb2.AppendFormat(CI, "  \"texturas\": [\"berilo_macho_atlas.png\", \"berilo_hembra_atlas.png\"],\n  \"mascara_iridiscencia\": \"berilo_iridiscencia.png\",\n  \"px\": [{0}, {1}],\n  \"escala_desde_fuente\": {2:0.0000},\n  \"origen_uv\": \"arriba-izquierda; v crece hacia abajo. Para OpenGL usar 1 - v.\",\n  \"piezas\": {{\n", AW, AH, AEsc);
        for (int i = 0; i < piezas.Count; i++)
        {
            var p = piezas[i];
            double u0 = (p.CX + APad) / (double)AW, v0 = (p.CY + APad) / (double)AH, u1 = (p.CX + p.CW - APad) / (double)AW, v1 = (p.CY + p.CH - APad) / (double)AH;
            sb2.AppendFormat(CI, "    \"{0}\": {{ \"uv\": [{1:0.000000}, {2:0.000000}, {3:0.000000}, {4:0.000000}], \"px\": [{5}, {6}, {7}, {8}], \"fuente_px\": [{9}, {10}, {11}, {12}] }}{13}\n",
                p.Id, u0, v0, u1, v1, p.CX + APad, p.CY + APad, p.CW - 2 * APad, p.CH - 2 * APad,
                p.Sintetica ? -1 : p.X0, p.Sintetica ? -1 : p.Y0, p.Sintetica ? -1 : p.X1, p.Sintetica ? -1 : p.Y1, i + 1 < piezas.Count ? "," : "");
        }
        sb2.AppendLine("  }"); sb2.AppendLine("}");
        File.WriteAllText(Path.Combine(dirSal, "berilo_atlas.json"), sb2.ToString(), new UTF8Encoding(false));

        // relacion de aspecto del ala con la silueta de la textura
        double relAsp;
        {
            double[] r0 = A(ai, "raiz_px"), t0 = A(ai, "punta_px");
            double k = Math.Sqrt(Math.Pow(t0[0] - r0[0], 2) + Math.Pow(t0[1] - r0[1], 2)) / Val(O(O(F, "partes"), "alas"), "largo_extendida_m");
            double areaUna = PorId["ala_izquierda"].Opacos / (k * k);
            double env = Val(O(doc, "escala_del_ejemplar_modelado"), "envergadura_m");
            relAsp = env * env / (2 * areaUna);
            L("Ala: {0:0.0} px/m, area {1:0.00} cm2 por ala, relacion de aspecto {2:0.0}", k, areaUna * 1e4, relAsp);
        }

        string dirVis = Path.Combine(dirSal, "vistas");
        Directory.CreateDirectory(dirVis);
        var lod0 = O(O(M, "teselado"), "LOD0"); var lod1 = O(O(M, "teselado"), "LOD1");
        var tri = new Dictionary<string, double>(); double largoTotal = 0, enverg = 0; Dictionary<string, double> medP = null;
        foreach (var postura in new[] { "PERCHADO", "VUELO_ESTACIONARIO", "VUELO_DIRECCIONAL", "TORPOR" })
        {
            Dictionary<string, double> med, med1;
            var m0 = Construir(postura, lod0, out med);
            var m1 = Construir(postura, lod1, out med1);
            tri[postura] = med["triangulos"]; tri[postura + "_LOD1"] = med1["triangulos"];
            largoTotal = med["largo_total_neutro"]; enverg = med["envergadura"];
            if (postura == "PERCHADO") medP = med;
            Malla borronDe = null;
            var lista = new List<Malla> { m0 };
            string extra = "";
            if (Has(O(M, "borron"), postura))
            {
                var mb = ConstruirBorron(postura); lista.Add(mb); extra = " + borron " + mb.Tris.Count;
                // el abanico va DENTRO de la malla de la postura, como grupo "borron"
                // (Colibries::Aleteo::BORRON); se anade tras dibujar la lamina.
                borronDe = mb;
            }
            L("{0}: LOD0 {1} triangulos, LOD1 {2}{5}; largo total {3:0.0} mm; envergadura {4:0.0} mm",
              postura, med["triangulos"], med1["triangulos"], med["largo_total_neutro"] * 1000, med["envergadura"] * 1000, extra);
            ARender = AtlasM;
            Lamina(lista, "Colibri berilo (macho) -- " + postura.Replace('_', ' ').ToLower() + "   (LOD0, " + med["triangulos"] + " triangulos" + extra + ")", Path.Combine(dirVis, postura.ToLower() + ".png"));
            if (postura == "PERCHADO" || postura == "VUELO_ESTACIONARIO")
            {
                ARender = AtlasH;
                Lamina(new List<Malla> { m0 }, "Colibri berilo (HEMBRA) -- " + postura.Replace('_', ' ').ToLower(), Path.Combine(dirVis, "hembra_" + postura.ToLower() + ".png"));
            }
            var mExp = new Malla(); mExp.Tris.AddRange(m0.Tris); if (borronDe != null) mExp.Tris.AddRange(borronDe.Tris);
            ExportarOBJ(mExp, Path.Combine(dirSal, "berilo_" + postura.ToLower() + ".obj"), postura, "berilo_macho_atlas.png");
            { int ng = 0, nd = 0, nv = 0; foreach (var t in m0.Tris) foreach (var v in new[] { t.A, t.B, t.C }) { nv++; if (v.WG > 0.3) ng++; if (v.WD > 0.3) nd++; }
              L("  iridiscencia {0}: {1} de {2} vertices con gorguera > 0.3, {3} con dorso > 0.3", postura, ng, nv, nd); }
        }
        Dictionary<string, double> mn;
        var mnido = ConstruirNido(out mn);
        ARender = AtlasM;
        Lamina(new List<Malla> { mnido }, "Nido del colibri berilo con dos huevos (" + mn["triangulos"] + " triangulos)", Path.Combine(dirVis, "nido.png"));
        ExportarOBJ(mnido, Path.Combine(dirSal, "berilo_nido.obj"), "NIDO", "berilo_macho_atlas.png");
        L("Nido: {0} triangulos", mn["triangulos"]);
        L("Ojo 3D colocado en el ojo pintado: x={0:0.0000} y={1:0.0000} z={2:0.0000} m", medP["ojo_x"], medP["ojo_y"], medP["ojo_z"]);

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
            { "OJO_RADIO_M", D(O(pt, "ojos"), "radio_m") },
            { "HOMBRO_X", A(O(pt, "alas"), "hombro_m")[0] },
            { "ALA_LARGO_EXTENDIDA_M", Val(O(pt, "alas"), "largo_extendida_m") },
            { "ALA_LARGO_PLEGADA_M", Val(O(pt, "alas"), "largo_plegada_m") },
            { "COLA_BASE_Z", A(O(pt, "cola"), "base_m")[2] },
            { "COLA_LARGO_M", D(O(pt, "cola"), "largo_m") },
            { "TRIANGULOS_PERCHADO", tri["PERCHADO"] },
            { "TRIANGULOS_ESTACIONARIO", tri["VUELO_ESTACIONARIO"] },
            { "TRIANGULOS_DIRECCIONAL", tri["VUELO_DIRECCIONAL"] },
            { "TRIANGULOS_TORPOR", tri["TORPOR"] },
            { "TRIANGULOS_NIDO", mn["triangulos"] },
            { "ATLAS_LADO_PX", AW },
        };
        string h = Path.Combine(raiz, "AI simulator", "Mamiferos", "Colibris", "BeriloModelo3D.h");
        if (File.Exists(h)) { if (VerificarCabecera(h, esperados) > 0) L("ERROR: la cabecera y el JSON no coinciden."); }
        else L("Aviso: no existe {0}; no se verifico la cabecera.", h);
        L("Largo total modelado {0:0.0} mm; envergadura {1:0.0} mm; relacion de aspecto {2:0.0}", largoTotal * 1000, enverg * 1000, relAsp);

        // fuente limpia, para revisar a ojo (no va al juego)
        {
            var buf = new byte[SW * SH * 4];
            for (int p = 0; p < SW * SH; p++) { buf[p * 4] = SB[p]; buf[p * 4 + 1] = SG[p]; buf[p * 4 + 2] = SR[p]; buf[p * 4 + 3] = (byte)(Fondo[p] ? 0 : 255); }
            GuardarPNG(SW, SH, buf, Path.Combine(Path.GetTempPath(), "berilo_fuente_limpia.png"));
        }
        return Log.ToString();
    }
}
