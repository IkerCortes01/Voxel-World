// ============================================================================
// CONSTRUCTOR DEL COLIBRI PICO ANCHO NORTENO (Cynanthus latirostris)
// ============================================================================
// PEDIDO: "ahora el [colibri pico ancho norteno] ... con este texture map".
//
// Lee "AI simulator/63_COLIBRI_PICO_ANCHO_ANATOMIA.json" (seccion modelo_3d) y
// la lamina de referencia del MACHO, y produce en
// resourcepacks/Modelos/Animales/ColibriPicoAncho/:
//
//   pico_ancho_macho.png        atlas del motor del macho (1024x1024)
//   pico_ancho_hembra.png       atlas de la hembra: MISMAS UV, plumaje derivado
//   pico_ancho_iridiscencia.png mascara de iridiscencia (512x512, gris)
//   pico_ancho_atlas.json       UV de cada pieza + medidas tomadas de la lamina
//   pico_ancho_<postura>.obj    las cuatro posturas (mallas COMPARTIDAS por sexo)
//   pico_ancho_nido.obj         el nido con sus dos huevos (sin uso en el juego aun)
//   vistas/<sexo>_<postura>.png laminas de comprobacion
//
// La FORMA es la del colibri generico (23_COLIBRI_ANATOMIA.json ya modelaba
// C. latirostris): mismas medidas, mismos angulos de postura. Lo nuevo es el
// mapeo a ESTA lamina (cabeza de frente desdoblada, cuerpo dorsal+ventral en
// una tira, pico visto desde arriba) y el dimorfismo.
//
// Parte de la geometria (Tarjeta, Render, Lamina, OBJ) es copia adaptada de
// tools/colibri/ColibriConstructor.cs para no tocar la herramienta comun.
// ============================================================================

using System;
using System.Collections;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;

public static class PicoAnchoConstructor
{
    static readonly CultureInfo CI = CultureInfo.InvariantCulture;
    static StringBuilder Log = new StringBuilder();
    static void Lg(string f, params object[] a) { Log.AppendLine(string.Format(CI, f, a)); }

    // ------------------------------------------------------------------ JSON
    static Dictionary<string, object> O(object o, string k) { return (Dictionary<string, object>)((Dictionary<string, object>)o)[k]; }
    static object G(object o, string k) { return ((Dictionary<string, object>)o)[k]; }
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

    class Vert { public V3 P, N; public double U, Vv; }
    class Tri { public Vert A, B, C; public bool DobleCara; public double Alfa = 1.0; public string Grupo; }
    class Malla
    {
        public List<Tri> Tris = new List<Tri>();
        public void Add(Vert a, Vert b, Vert c, bool doble, string grupo, double alfa = 1.0)
        { Tris.Add(new Tri { A = a, B = b, C = c, DobleCara = doble, Grupo = grupo, Alfa = alfa }); }
    }
    static Vert Vx(V3 p, V3 n, double u, double v) { return new Vert { P = p, N = n, U = u, Vv = v }; }

    // ------------------------------------------------------- Lienzo de trabajo
    // La lamina limpia (2048x2048) mas una franja de 640 px debajo para las
    // piezas DERIVADAS (ala plegada, cola cerrada, nido, huevo).
    static int CW, CH; static byte[] CM, CF;   // lienzo macho / hembra (BGRA)
    static int[] CIsla;                         // isla por pixel del lienzo

    class Pieza { public string Id; public int Isla, X0, Y0, X1, Y1; public int CX, CY, PW, PH; }
    static List<Pieza> Piezas = new List<Pieza>();
    static Dictionary<string, Pieza> PorId = new Dictionary<string, Pieza>();

    static Pieza Registrar(string id, int isla)
    {
        int x0 = CW, y0 = CH, x1 = -1, y1 = -1;
        for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++)
            if (CIsla[y * CW + x] == isla) { x0 = Math.Min(x0, x); y0 = Math.Min(y0, y); x1 = Math.Max(x1, x); y1 = Math.Max(y1, y); }
        if (x1 < 0) throw new Exception("La pieza " + id + " no tiene pixeles (isla " + isla + ")");
        var p = new Pieza { Id = id, Isla = isla, X0 = x0, Y0 = y0, X1 = x1, Y1 = y1 };
        Piezas.Add(p); PorId[id] = p; return p;
    }

    // Isla mayor cuyo centro cae en la caja dada (la lamina se mide, no se adivina).
    static int IslaEn(double[] caja)
    {
        int mejor = -1, area = 0;
        for (int i = 0; i < LaminaPicoAncho.Cajas.Count; i++)
        {
            var c = LaminaPicoAncho.Cajas[i];
            double cx = (c[0] + c[2]) * 0.5, cy = (c[1] + c[3]) * 0.5;
            if (cx >= caja[0] && cx <= caja[2] && cy >= caja[1] && cy <= caja[3] && c[4] > area) { area = c[4]; mejor = i + 1; }
        }
        if (mejor < 0) throw new Exception("No hay isla en la caja " + string.Join(",", caja));
        return mejor;
    }

    // Pega una version deformada de una isla en la franja de derivadas:
    // escala sx (horizontal) y sy (vertical) respecto de su caja.
    static int PegarDeformada(Pieza src, int nuevaIsla, int dx, int dy, double sx, double sy)
    {
        int w = src.X1 - src.X0 + 1, h = src.Y1 - src.Y0 + 1;
        int nw = (int)Math.Ceiling(w * sx), nh = (int)Math.Ceiling(h * sy);
        for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++)
        {
            // muestreo de caja (promedio) para que la reduccion no tenga aliasing
            double fx0 = x / sx, fx1 = (x + 1) / sx, fy0 = y / sy, fy1 = (y + 1) / sy;
            double sb = 0, sg = 0, sr = 0, n = 0, dentro = 0, tot = 0;
            for (int yy = (int)fy0; yy < Math.Max((int)fy0 + 1, (int)Math.Ceiling(fy1)); yy++)
                for (int xx = (int)fx0; xx < Math.Max((int)fx0 + 1, (int)Math.Ceiling(fx1)); xx++)
                {
                    if (xx >= w || yy >= h) continue;
                    int i = (src.Y0 + yy) * CW + src.X0 + xx; tot++;
                    if (CIsla[i] != src.Isla) continue;
                    dentro++; sb += CM[i * 4]; sg += CM[i * 4 + 1]; sr += CM[i * 4 + 2]; n++;
                }
            int o = (dy + y) * CW + dx + x;
            if (tot > 0 && dentro / tot >= 0.5 && n > 0)
            {
                CM[o * 4] = (byte)(sb / n); CM[o * 4 + 1] = (byte)(sg / n); CM[o * 4 + 2] = (byte)(sr / n); CM[o * 4 + 3] = 255;
                CIsla[o] = nuevaIsla;
            }
        }
        return nuevaIsla;
    }

    // Ruido de valor barato para las piezas pintadas (nido, huevo)
    static double Ruido(int x, int y, int s)
    {
        uint h = (uint)(x * 374761393 + y * 668265263 + s * 982451653);
        h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16;
        return (h & 0xFFFF) / 65535.0;
    }
    static int PintarParche(int isla, int x0, int y0, int lado, bool huevo)
    {
        for (int y = 0; y < lado; y++) for (int x = 0; x < lado; x++)
        {
            int o = (y0 + y) * CW + x0 + x; double r, g, b;
            if (huevo)
            {   // blanco mate, apenas crema (MEDIDO: huevos blancos)
                double k = 0.94 + 0.05 * Ruido(x / 3, y / 3, 7);
                r = 246 * k; g = 243 * k; b = 236 * k;
            }
            else
            {   // fibras vegetales, plumon claro y telarana: pardo-gris con hebras
                double hebra = Math.Abs(Math.Sin((x * 0.9 + y * 0.35 + 8 * Ruido(x / 6, y / 6, 3)) * 0.8));
                double plumon = Ruido(x / 2, y / 2, 11) > 0.86 ? 1 : 0;
                double k = 0.55 + 0.35 * hebra + 0.1 * Ruido(x, y, 5);
                r = 150 * k + plumon * 70; g = 132 * k + plumon * 70; b = 104 * k + plumon * 75;
            }
            CM[o * 4] = (byte)Math.Min(255, b); CM[o * 4 + 1] = (byte)Math.Min(255, g); CM[o * 4 + 2] = (byte)Math.Min(255, r); CM[o * 4 + 3] = 255;
            CIsla[o] = isla;
        }
        return isla;
    }

    // ------------------------------------------------------ Color: HSL rapido
    static void ARgbHsv(double r, double g, double b, out double h, out double s, out double v)
    {
        double mx = Math.Max(r, Math.Max(g, b)), mn = Math.Min(r, Math.Min(g, b)), d = mx - mn;
        v = mx / 255.0; s = mx > 0 ? d / mx : 0; h = 0;
        if (d > 1e-6)
        {
            if (mx == r) h = 60 * (((g - b) / d) % 6); else if (mx == g) h = 60 * ((b - r) / d + 2); else h = 60 * ((r - g) / d + 4);
            if (h < 0) h += 360;
        }
    }
    static void AHsvRgb(double h, double s, double v, out double r, out double g, out double b)
    {
        double c = v * s, x = c * (1 - Math.Abs((h / 60) % 2 - 1)), m = v - c; double r1 = 0, g1 = 0, b1 = 0;
        if (h < 60) { r1 = c; g1 = x; } else if (h < 120) { r1 = x; g1 = c; } else if (h < 180) { g1 = c; b1 = x; }
        else if (h < 240) { g1 = x; b1 = c; } else if (h < 300) { r1 = x; b1 = c; } else { r1 = c; b1 = x; }
        r = (r1 + m) * 255; g = (g1 + m) * 255; b = (b1 + m) * 255;
    }
    static double Lum(byte[] p, int i) { return p[i] * 0.114 + p[i + 1] * 0.587 + p[i + 2] * 0.299; }

    // Mascara de iridiscencia de un pixel: plumas verdes, turquesa y azules con
    // color (las iridiscentes de la especie). Pardo, gris, blanco y rojo: 0.
    static double Iridiscencia(byte b, byte g, byte r)
    {
        double h, s, v; ARgbHsv(r, g, b, out h, out s, out v);
        if (h < 65 || h > 265) return 0;
        double ks = Math.Max(0, Math.Min(1, (s - 0.22) / 0.30));
        double kh = h < 80 ? (h - 65) / 15 : (h > 250 ? (265 - h) / 15 : 1);
        double kv = Math.Max(0, Math.Min(1, (v - 0.10) / 0.15));
        return ks * kh * kv;
    }

    // ------------------------------------------------------- HEMBRA (derivada)
    // Lo que dicen las fuentes (60_..._BIOLOGIA.json, dimorfismo): partes
    // inferiores GRIS UNIFORME, dorso verdoso (dorado-verde), LISTA BLANCA
    // detras del ojo, menos rojo en el pico (solo la base, sobre todo la
    // mandibula inferior), plumas externas de la cola con punta blanca.
    static void DerivarHembra(Dictionary<string, object> mh, Dictionary<string, double> med)
    {
        CF = (byte[])CM.Clone();
        double grisR = D(O(mh, "gris_inferior_rgb"), "r"), grisG = D(O(mh, "gris_inferior_rgb"), "g"), grisB = D(O(mh, "gris_inferior_rgb"), "b");
        double satDorso = D(mh, "saturacion_dorso"), giroDorso = D(mh, "giro_tono_dorso_grados");

        // --- cuerpo: dorsal (u < cuello) verde apagado; ventral (u > cuello) gris ---
        var cu = PorId["cuerpo"]; double uCu = med["cuerpo_u_cuello"];
        for (int y = cu.Y0; y <= cu.Y1; y++) for (int x = cu.X0; x <= cu.X1; x++)
        {
            int i = y * CW + x; if (CIsla[i] != cu.Isla) continue; int o = i * 4;
            double r = CM[o + 2], g = CM[o + 1], b = CM[o], h, s, v; ARgbHsv(r, g, b, out h, out s, out v);
            // transicion suave de 40 px en el cuello
            double kv = Math.Max(0, Math.Min(1, (x - uCu + 20) / 40.0));
            // dorso: tono hacia el dorado y menos saturado
            double hd = (h >= 60 && h <= 260) ? Math.Max(60, h - giroDorso) : h, rd, gd, bd;
            AHsvRgb(hd, s * satDorso, v, out rd, out gd, out bd);
            // vientre: gris uniforme modulado por la luminancia (conserva la pluma)
            // (acotado: la luz de la pluma no debe llevar el gris hacia el blanco)
            double l = Lum(CM, o) / 128.0; l = 0.70 + 0.30 * Math.Min(1.3, l);
            double rv = grisR * l, gv = grisG * l, bv = grisB * l;
            Poner(CF, o, rd * (1 - kv) + rv * kv, gd * (1 - kv) + gv * kv, bd * (1 - kv) + bv * kv);
        }

        // --- cabeza: corona y mejillas verdes apagadas; gorguera -> gris; lista blanca ---
        var ca = PorId["cabeza"];
        double ojoY = med["ojo_der_v"], ojoXd = med["ojo_der_u"], ojoXi = med["ojo_izq_u"], uc = med["cabeza_u_centro"];
        double listaLargo = D(mh, "lista_postocular_largo_px"), listaAncho = D(mh, "lista_postocular_ancho_px"), listaSube = D(mh, "lista_postocular_sube_px");
        var gar = O(mh, "garganta_rgb"); double garR = D(gar, "r"), garG = D(gar, "g"), garB = D(gar, "b");
        var afz = O(mh, "antifaz_rgb"); double afR = D(afz, "r"), afG = D(afz, "g"), afB = D(afz, "b");
        double afAtras = D(mh, "antifaz_atras_px"), afBaja = D(mh, "antifaz_baja_px");
        double afSemiU = D(mh, "antifaz_semi_u_px"), afSemiV = D(mh, "antifaz_semi_v_px");
        for (int y = ca.Y0; y <= ca.Y1; y++) for (int x = ca.X0; x <= ca.X1; x++)
        {
            int i = y * CW + x; if (CIsla[i] != ca.Isla) continue; int o = i * 4;
            double r = CM[o + 2], g = CM[o + 1], b = CM[o], h, s, v; ARgbHsv(r, g, b, out h, out s, out v);
            double rr = r, gg = g, bb = b;
            if (h >= 160 && h <= 265 && s > 0.25)
            {   // la gorguera azul: gris PALIDO (garganta de la hembra), no blanco;
                // lisa, casi sin el dibujo de escamas de la gorguera
                double l = Lum(CM, o) / 128.0; l = 0.88 + 0.12 * Math.Min(1.5, l);
                rr = garR * l; gg = garG * l; bb = garB * l;
            }
            else if (h >= 60 && h < 160 && s > 0.2)
            {   AHsvRgb(Math.Max(60, h - giroDorso), s * satDorso, v, out rr, out gg, out bb); }
            // ANTIFAZ / MEJILLA OSCURA: bajo y detras de cada ojo (la "dark ear
            // patch" de la hembra), por debajo de la lista blanca. Elipse suave.
            foreach (var ojo in new[] { new[] { ojoXd, -1.0 }, new[] { ojoXi, 1.0 } })
            {
                double du = (x - (ojo[0] + afAtras * ojo[1])) / afSemiU, dv = (y - (ojoY + afBaja)) / afSemiV;
                double d2 = du * du + dv * dv; if (d2 >= 1) continue;
                double k = Math.Min(1, (1 - d2) * 2.2);
                double l = 0.80 + 0.40 * (Lum(CM, o) / 255.0);
                rr = rr * (1 - k) + afR * l * k; gg = gg * (1 - k) + afG * l * k; bb = bb * (1 - k) + afB * l * k;
            }
            // LISTA POSTOCULAR BLANCA: nace detras del ojo (hacia el borde
            // exterior de cada lobulo = la nuca) y sube un poco.
            foreach (var ojo in new[] { new[] { ojoXd, -1.0 }, new[] { ojoXi, 1.0 } })
            {
                double t = (x - ojo[0]) * ojo[1];               // >0 hacia la nuca
                if (t < 18 || t > 18 + listaLargo) continue;
                double f = (t - 18) / listaLargo;
                double centroY = ojoY - 10 - listaSube * f;
                double ancho = listaAncho * (1 - 0.6 * f);
                double d = Math.Abs(y - centroY) / ancho;
                if (d >= 1) continue;
                double k = Math.Min(1, (1 - d * d) * 1.6) * (f < 0.1 ? f / 0.1 : 1) * (f > 0.75 ? (1 - f) / 0.25 : 1) * 0.95;
                double l = 0.92 + 0.08 * (Lum(CM, o) / 255.0);
                rr = rr * (1 - k) + 232 * l * k; gg = gg * (1 - k) + 230 * l * k; bb = bb * (1 - k) + 224 * l * k;
            }
            Poner(CF, o, rr, gg, bb);
        }

        // --- pico: mandibula superior (mitad de arriba de la pieza) oscura;
        // la inferior, roja-anaranjada solo en la base ---
        var pi = PorId["pico"]; double vcP = med["pico_v_centro"], uB = med["pico_u_base"], uP = med["pico_u_punta"];
        double fracBase = D(mh, "pico_fraccion_base_rojiza");
        for (int y = pi.Y0; y <= pi.Y1; y++) for (int x = pi.X0; x <= pi.X1; x++)
        {
            int i = y * CW + x; if (CIsla[i] != pi.Isla) continue; int o = i * 4;
            double t = (uB - x) / (uB - uP);   // 0 base, 1 punta
            if (t < 0) continue;               // plumas de la base: igual
            double l = Lum(CM, o) / 255.0;
            double oscR = 38 + 50 * l, oscG = 30 + 40 * l, oscB = 28 + 36 * l;
            double rojo = (y > vcP) ? Math.Max(0, Math.Min(1, (fracBase - t) / 0.12)) : Math.Max(0, Math.Min(1, (fracBase * 0.35 - t) / 0.08)) * 0.6;
            double rr = 205 * (0.7 + 0.5 * l), gg = 92 * (0.7 + 0.5 * l), bb = 52 * (0.7 + 0.5 * l);
            Poner(CF, o, oscR * (1 - rojo) + rr * rojo, oscG * (1 - rojo) + gg * rojo, oscB * (1 - rojo) + bb * rojo);
        }

        // --- cola abierta y cerrada: algo mas gris-azulada, puntas blancas en
        // las rectrices EXTERNAS (no en las centrales) ---
        foreach (var id in new[] { "cola", "cola_cerrada" })
        {
            var co = PorId[id]; double cx = (co.X0 + co.X1) * 0.5, hw = (co.X1 - co.X0) * 0.5;
            // borde inferior por columna
            var fondo = new int[co.X1 - co.X0 + 1];
            for (int x = co.X0; x <= co.X1; x++) { fondo[x - co.X0] = -1; for (int y = co.Y1; y >= co.Y0; y--) if (CIsla[y * CW + x] == co.Isla) { fondo[x - co.X0] = y; break; } }
            for (int y = co.Y0; y <= co.Y1; y++) for (int x = co.X0; x <= co.X1; x++)
            {
                int i = y * CW + x; if (CIsla[i] != co.Isla) continue; int o = i * 4;
                double r = CM[o + 2], g = CM[o + 1], b = CM[o], h, s, v; ARgbHsv(r, g, b, out h, out s, out v);
                double rr, gg, bb; AHsvRgb(h, s * 0.7, Math.Min(1, v * 1.08), out rr, out gg, out bb);
                double ext = Math.Abs(x - cx) / hw;                 // 0 centro, 1 borde
                double dPunta = fondo[x - co.X0] - y;               // px desde la punta
                double largoPunta = (co.Y1 - co.Y0) * 0.10;
                if (ext > 0.45 && dPunta >= 0 && dPunta < largoPunta)
                {
                    double k = Math.Min(1, (ext - 0.45) / 0.2) * (1 - dPunta / largoPunta) * 0.95;
                    rr = rr * (1 - k) + 238 * k; gg = gg * (1 - k) + 236 * k; bb = bb * (1 - k) + 230 * k;
                }
                Poner(CF, o, rr, gg, bb);
            }
        }
        // ala y ala plegada: las coberteras verdes, algo menos saturadas
        foreach (var id in new[] { "ala", "ala_plegada" })
        {
            var al = PorId[id];
            for (int y = al.Y0; y <= al.Y1; y++) for (int x = al.X0; x <= al.X1; x++)
            {
                int i = y * CW + x; if (CIsla[i] != al.Isla) continue; int o = i * 4;
                double r = CM[o + 2], g = CM[o + 1], b = CM[o], h, s, v; ARgbHsv(r, g, b, out h, out s, out v);
                if (h < 60 || h > 260) continue;
                double rr, gg, bb; AHsvRgb(Math.Max(60, h - giroDorso), s * satDorso, v, out rr, out gg, out bb);
                Poner(CF, o, rr, gg, bb);
            }
        }
    }
    static void Poner(byte[] p, int o, double r, double g, double b)
    {
        p[o] = (byte)Math.Max(0, Math.Min(255, b)); p[o + 1] = (byte)Math.Max(0, Math.Min(255, g)); p[o + 2] = (byte)Math.Max(0, Math.Min(255, r));
    }

    // ------------------------------------------------------------ Atlas motor
    static int AW, AH; static double AEsc; static int APad;

    static void Distribuir(int w, int h, double esc, int pad)
    {
        AW = w; AH = h; AEsc = esc; APad = pad;
        var orden = new List<Pieza>(Piezas);
        foreach (var p in orden) { p.PW = (int)Math.Ceiling((p.X1 - p.X0 + 1) * esc) + 2 * pad; p.PH = (int)Math.Ceiling((p.Y1 - p.Y0 + 1) * esc) + 2 * pad; }
        orden.Sort((a, b) => b.PH != a.PH ? b.PH.CompareTo(a.PH) : string.CompareOrdinal(a.Id, b.Id));
        int cx = 0, cy = 0, fila = 0;
        foreach (var p in orden)
        {
            if (cx + p.PW > w) { cx = 0; cy += fila; fila = 0; }
            if (cy + p.PH > h) throw new Exception("Las piezas no caben en el atlas de " + w + "x" + h);
            p.CX = cx; p.CY = cy; cx += p.PW; fila = Math.Max(fila, p.PH);
        }
    }

    static byte[] Empaquetar(byte[] lienzo)
    {
        var a = new byte[AW * AH * 4];
        double inv = 1.0 / AEsc;
        foreach (var p in Piezas)
        {
            int iw = p.PW - 2 * APad, ih = p.PH - 2 * APad;
            for (int y = 0; y < ih; y++) for (int x = 0; x < iw; x++)
            {
                double sb = 0, sg = 0, sr = 0, sa = 0; int n = 0;
                int sx0 = p.X0 + (int)(x * inv), sy0 = p.Y0 + (int)(y * inv);
                int sx1 = Math.Min(p.X1, p.X0 + (int)((x + 1) * inv) - 1), sy1 = Math.Min(p.Y1, p.Y0 + (int)((y + 1) * inv) - 1);
                for (int yy = sy0; yy <= Math.Max(sy0, sy1); yy++) for (int xx = sx0; xx <= Math.Max(sx0, sx1); xx++)
                {
                    if (xx > p.X1 || yy > p.Y1) continue;
                    int i = yy * CW + xx; double al = CIsla[i] == p.Isla ? 255 : 0;
                    sb += lienzo[i * 4] * al; sg += lienzo[i * 4 + 1] * al; sr += lienzo[i * 4 + 2] * al; sa += al; n++;
                }
                int o = ((p.CY + APad + y) * AW + p.CX + APad + x) * 4;
                if (sa > 0) { a[o] = (byte)(sb / sa); a[o + 1] = (byte)(sg / sa); a[o + 2] = (byte)(sr / sa); }
                // alfa binario: lo que la prueba de alfa (0.5) va a ver
                a[o + 3] = (byte)(n > 0 && sa / n >= 127.5 ? 255 : 0);
            }
        }
        // sangrado del color hacia lo transparente (40 pasadas): ni halos al
        // filtrar ni costuras en las mallas opacas que muestrean junto al borde
        var hecho = new bool[AW * AH];
        for (int i = 0; i < AW * AH; i++) hecho[i] = a[i * 4 + 3] > 0;
        for (int it = 0; it < 40; it++)
        {
            var nuevos = new List<int>(); var col = new List<int[]>();
            for (int y = 0; y < AH; y++) for (int x = 0; x < AW; x++)
            {
                int i = y * AW + x; if (hecho[i]) continue;
                int sb = 0, sg = 0, sr = 0, n = 0;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= AW || yy >= AH) continue;
                    int q = yy * AW + xx; if (!hecho[q]) continue;
                    sb += a[q * 4]; sg += a[q * 4 + 1]; sr += a[q * 4 + 2]; n++;
                }
                if (n > 0) { nuevos.Add(i); col.Add(new[] { sb / n, sg / n, sr / n }); }
            }
            if (nuevos.Count == 0) break;
            for (int k = 0; k < nuevos.Count; k++) { int i = nuevos[k]; a[i * 4] = (byte)col[k][0]; a[i * 4 + 1] = (byte)col[k][1]; a[i * 4 + 2] = (byte)col[k][2]; hecho[i] = true; }
        }
        return a;
    }

    static void AMotor(string pieza, double u, double v, out double mu, out double mv)
    {
        var p = PorId[pieza];
        u = Math.Max(p.X0, Math.Min(p.X1 + 1, u)); v = Math.Max(p.Y0, Math.Min(p.Y1 + 1, v));
        mu = p.CX + APad + (u - p.X0) * AEsc;
        mv = p.CY + APad + (v - p.Y0) * AEsc;
    }

    // -------------------------------------------------- Medidas de la lamina
    static Dictionary<string, double> Med = new Dictionary<string, double>();
    static double[] CuSemi, CaTop, CaBot, PiSemi;

    // Extension vertical de una isla en la columna x: primera y ultima fila.
    static bool Columna(Pieza p, int x, out int top, out int bot)
    {
        top = -1; bot = -1;
        if (x < p.X0 || x > p.X1) return false;
        for (int y = p.Y0; y <= p.Y1; y++) if (CIsla[y * CW + x] == p.Isla) { if (top < 0) top = y; bot = y; }
        return top >= 0;
    }

    static void Medir(Dictionary<string, object> m3)
    {
        // CUERPO: linea media (mediana de los centros de columna), cuello
        // (columna mas estrecha en la zona central), semialto por columna.
        var cu = PorId["cuerpo"];
        var centros = new List<double>();
        for (int x = cu.X0 + 40; x <= cu.X1 - 40; x += 4) { int t, b; if (Columna(cu, x, out t, out b)) centros.Add((t + b) * 0.5); }
        centros.Sort(); double vc = centros[centros.Count / 2];
        var cc = O(m3, "cuerpo");
        double[] zona = A(cc, "busca_cuello_u");
        int mejor = -1; double mn = 1e9;
        for (int x = (int)zona[0]; x <= (int)zona[1]; x++) { int t, b; if (!Columna(cu, x, out t, out b)) continue; if (b - t < mn) { mn = b - t; mejor = x; } }
        CuSemi = new double[CW];
        for (int x = cu.X0; x <= cu.X1; x++) { int t, b; CuSemi[x] = Columna(cu, x, out t, out b) ? Math.Max(0, Math.Min(vc - t, b - vc)) : 0; }
        Med["cuerpo_v_centro"] = vc; Med["cuerpo_u_cuello"] = mejor;
        Med["cuerpo_u_popa_dorsal"] = cu.X0 + D(cc, "recorte_popa_px");
        Med["cuerpo_u_popa_ventral"] = cu.X1 - D(cc, "recorte_popa_px");

        // CABEZA: centro (la muesca de la frente = la columna con la cima mas
        // baja cerca del centro de la pieza), ojos (lo mas oscuro y redondo cerca
        // de donde los da el JSON), cima y fondo por columna.
        var ca = PorId["cabeza"]; var ch = O(m3, "cabeza");
        CaTop = new double[CW]; CaBot = new double[CW];
        for (int x = ca.X0; x <= ca.X1; x++) { int t, b; if (Columna(ca, x, out t, out b)) { CaTop[x] = t; CaBot[x] = b; } }
        int mid = (ca.X0 + ca.X1) / 2, uc = mid; double peor = -1;
        for (int x = mid - 60; x <= mid + 60; x++) if (CaTop[x] > peor) { peor = CaTop[x]; uc = x; }
        // muesca de varias columnas con la misma cima: su centro
        int a0 = uc, a1 = uc; while (a0 > mid - 80 && CaTop[a0 - 1] >= peor - 2) a0--; while (a1 < mid + 80 && CaTop[a1 + 1] >= peor - 2) a1++;
        Med["cabeza_u_centro"] = (a0 + a1) * 0.5;
        foreach (var lado in new[] { "der", "izq" })
        {
            double[] g = A(ch, "ojo_" + lado + "_aprox_px"); double bx = 0, by = 0, bw = 0;
            for (int y = (int)g[1] - 40; y <= (int)g[1] + 40; y++) for (int x = (int)g[0] - 40; x <= (int)g[0] + 40; x++)
            {
                int o = (y * CW + x) * 4; double l = Lum(CM, o); if (l > 28) continue;
                double w = 28 - l; bx += x * w; by += y * w; bw += w;
            }
            Med["ojo_" + lado + "_u"] = bw > 0 ? bx / bw : g[0]; Med["ojo_" + lado + "_v"] = bw > 0 ? by / bw : g[1];
        }
        // la cima de las columnas centrales (bajo el pico) se rellena con la de
        // sus vecinas: alli no hay pluma pintada, la tapa el pico
        double tope = Math.Min(CaTop[a0 - 6], CaTop[a1 + 6]);
        for (int x = a0 - 5; x <= a1 + 5; x++) CaTop[x] = Math.Min(CaTop[x], tope);

        // PICO: base (donde acaba el rojo y empiezan las plumas), punta,
        // linea central y semiancho por columna
        var pi = PorId["pico"]; var cp = O(m3, "pico");
        Med["pico_u_base"] = D(cp, "u_base_px"); Med["pico_u_punta"] = pi.X0 + 2;
        var cs = new List<double>(); PiSemi = new double[CW];
        for (int x = pi.X0; x <= pi.X1; x++) { int t, b; if (Columna(pi, x, out t, out b)) cs.Add((t + b) * 0.5); }
        cs.Sort(); double vcp = cs[cs.Count / 2]; Med["pico_v_centro"] = vcp;
        for (int x = pi.X0; x <= pi.X1; x++) { int t, b; PiSemi[x] = Columna(pi, x, out t, out b) ? Math.Max(0.5, Math.Min(vcp - t, b - vcp) * 0.92) : 0.5; }

        // ALA (la del lado DERECHO del ave en la lamina: raiz a la izquierda,
        // punta a la derecha, borde de ataque arriba, como en el generico).
        var al = PorId["ala"];
        double ry = 0, rn = 0; for (int y = al.Y0; y <= al.Y1; y++) for (int x = al.X0; x < al.X0 + 12; x++) if (CIsla[y * CW + x] == al.Isla) { ry += y; rn++; }
        double ty = 0, tn = 0; for (int y = al.Y0; y <= al.Y1; y++) for (int x = al.X1 - 12; x <= al.X1; x++) if (CIsla[y * CW + x] == al.Isla) { ty += y; tn++; }
        Med["ala_raiz_x"] = al.X0 + 6; Med["ala_raiz_y"] = ry / Math.Max(1, rn);
        Med["ala_punta_x"] = al.X1; Med["ala_punta_y"] = ty / Math.Max(1, tn);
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

        // ---- TRONCO: elipsoide deformado (igual que el generico). Mapeo a la
        // tira de la lamina: mitad DORSAL (phi < 90) en la parte izquierda de la
        // tira (popa a la izquierda, cuello en el estrechamiento) y mitad
        // VENTRAL (phi > 90) a la derecha (cuello -> popa). En las dos, arriba
        // de la imagen = lado derecho del ave (+X).
        var tr = O(partes, "tronco"); var se = O(tr, "semiejes_m");
        double rx = D(se, "x") * ahue, ry = D(se, "y") * ahue, hz = D(se, "z");
        double bulto = D(O(tr, "abultamiento_pectoral"), "valor"), pPopa = D(O(tr, "exponente_popa"), "valor");
        double uCu = Med["cuerpo_u_cuello"], uPd = Med["cuerpo_u_popa_dorsal"], uPv = Med["cuerpo_u_popa_ventral"], vc = Med["cuerpo_v_centro"];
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
        Func<double, double, double, Vert> vTronco = (s, phi, lado) =>
        {
            // lado: +1 = lado derecho del ave (+X)
            double ph = phi, e = 1e-4;
            var p = posTronco(s, lado > 0 ? 2 * Math.PI - ph : ph);
            Func<double, double, V3> pt = (ss, pp) => posTronco(ss, lado > 0 ? 2 * Math.PI - pp : pp);
            var n = (pt(s, ph + e) - pt(s, ph - e)).Cross(pt(Math.Max(-1, s - e), ph) - pt(Math.Min(1, s + e), ph));
            if (lado > 0) n = -n;
            if (n.Len() < 1e-14) n = new V3(0, 0, s > 0 ? 1 : -1);
            double t = (1 - s) * 0.5;   // 0 cuello, 1 popa
            double u, frac;
            if (ph <= Math.PI * 0.5) { u = uCu - t * (uCu - uPd); frac = ph / (Math.PI * 0.5); }
            else { u = uCu + t * (uPv - uCu); frac = (Math.PI - ph) / (Math.PI * 0.5); }
            int iu = (int)Math.Round(u); double semi = CuSemi[Math.Max(0, Math.Min(CW - 1, iu))];
            // junto al cuello la tira se estrecha mucho: no muestrear fuera
            double v = vc - lado * frac * semi;
            double mu, mv; AMotor("cuerpo", u, v, out mu, out mv);
            return Vx(p, n.N(), mu, mv);
        };
        for (int lado = -1; lado <= 1; lado += 2)
        {
            // dos medias tiras por lado (dorsal y ventral) para que la costura del
            // flanco tenga vertices propios a cada lado
            for (int mitad = 0; mitad < 2; mitad++)
            {
                int SS = S / 2;
                var grid = new Vert[R + 1, SS + 1];
                for (int i = 0; i <= R; i++)
                {
                    double s = 1 - 2.0 * i / R;
                    for (int j = 0; j <= SS; j++)
                    {
                        double phi = (mitad == 0 ? 0 : Math.PI * 0.5) + (Math.PI * 0.5) * j / SS;
                        if (mitad == 0 && j == SS) phi = Math.PI * 0.5 - 1e-6;
                        grid[i, j] = vTronco(s, phi, lado);
                    }
                }
                for (int i = 0; i < R; i++) for (int j = 0; j < SS; j++)
                {
                    var a = grid[i, j]; var b = grid[i + 1, j]; var c = grid[i + 1, j + 1]; var d = grid[i, j + 1];
                    if (lado < 0) { malla.Add(a, b, c, false, "cuerpo"); malla.Add(a, c, d, false, "cuerpo"); }
                    else { malla.Add(a, c, b, false, "cuerpo"); malla.Add(a, d, c, false, "cuerpo"); }
                }
            }
        }

        // ---- CABEZA: elipsoide con azimut (alrededor de Y, 0 = pico) y
        // elevacion. La lamina es la cara DE FRENTE desdoblada: columna central
        // = frente, hacia fuera = hacia la nuca; arriba = coronilla, abajo =
        // garganta. Izquierda de la imagen = lado derecho del ave (+X).
        var cb = O(partes, "cabeza"); var cc = V(A(cb, "centro_m")); var cs = O(cb, "semiejes_m");
        double hx = D(cs, "x"), hy = D(cs, "y"), hzz = D(cs, "z");
        var mc = O(M, "cabeza");
        double uc = Med["cabeza_u_centro"];
        double azOjo = D(mc, "ojo_azimut_grados") * Math.PI / 180;
        double kAz = (uc - Med["ojo_der_u"]) / azOjo;   // px por radian de azimut
        var ca = PorId["cabeza"];
        Func<double, double, Vert> vCab = (az, el) =>
        {
            var p = new V3(Math.Cos(el) * Math.Sin(az) * hx, cc.Y + Math.Sin(el) * hy, cc.Z + Math.Cos(el) * Math.Cos(az) * hzz);
            var n = new V3(p.X / (hx * hx), (p.Y - cc.Y) / (hy * hy), (p.Z - cc.Z) / (hzz * hzz)).N();
            double u = uc - az * kAz;
            u = Math.Max(ca.X0 + 2, Math.Min(ca.X1 - 2, u));
            int iu = (int)Math.Round(u);
            double t = CaTop[iu], b = CaBot[iu];
            double v = t + (Math.PI * 0.5 - el) / Math.PI * (b - t);
            double mu, mv; AMotor("cabeza", u, v, out mu, out mv);
            return Vx(p, n, mu, mv);
        };
        int CR = (int)D(lod, "cabeza_anillos"), CS = (int)D(lod, "cabeza_segmentos");
        for (int i = 0; i < CR; i++) for (int j = 0; j < CS; j++)
        {
            double e0 = Math.PI * 0.5 - Math.PI * i / CR, e1 = Math.PI * 0.5 - Math.PI * (i + 1) / CR;
            double z0 = -Math.PI + 2 * Math.PI * j / CS, z1 = -Math.PI + 2 * Math.PI * (j + 1) / CS;
            var a = vCab(z0, e0); var b = vCab(z0, e1); var c = vCab(z1, e1); var d = vCab(z1, e0);
            malla.Add(a, c, b, false, "cabeza"); malla.Add(a, d, c, false, "cabeza");
        }

        // ---- OJOS: discos sobre el ojo pintado, en el punto del elipsoide que
        // corresponde a su pixel (asi el 3D y la pintura coinciden).
        int OL = (int)D(lod, "ojo_lados");
        if (OL > 0)
        {
            double radio = D(O(partes, "ojos"), "radio_m"), rpx = D(mc, "ojo_radio_px");
            foreach (var lado in new[] { "der", "izq" })
            {
                double ou = Med["ojo_" + lado + "_u"], ov = Med["ojo_" + lado + "_v"];
                double az = (uc - ou) / kAz;
                int iu = (int)Math.Round(ou); double t = CaTop[iu], b = CaBot[iu];
                double el = Math.PI * 0.5 - (ov - t) / (b - t) * Math.PI;
                var c0 = new V3(Math.Cos(el) * Math.Sin(az) * hx, cc.Y + Math.Sin(el) * hy, cc.Z + Math.Cos(el) * Math.Cos(az) * hzz);
                var n = new V3(c0.X / (hx * hx), (c0.Y - cc.Y) / (hy * hy), (c0.Z - cc.Z) / (hzz * hzz)).N();
                if (lado == "der") { medidas["ojo_x"] = c0.X; medidas["ojo_y"] = c0.Y; medidas["ojo_z"] = c0.Z; medidas["ojo_azimut"] = az * 180 / Math.PI; medidas["ojo_elevacion"] = el * 180 / Math.PI; }
                var arriba = (new V3(0, 1, 0) - n * n.Y).N(); var lat = n.Cross(arriba);
                double mu, mv; AMotor("cabeza", ou, ov, out mu, out mv);
                var vc0 = Vx(c0 + n * (radio * 0.45), n, mu, mv);
                var anillo = new Vert[OL + 1];
                for (int k = 0; k <= OL; k++)
                {
                    double ang = 2 * Math.PI * k / OL, cA = Math.Cos(ang), sA = Math.Sin(ang);
                    var p = c0 + lat * (cA * radio) + arriba * (sA * radio) + n * (radio * 0.1);
                    // "lat" = n x arriba: en el ojo derecho apunta al pico (en la
                    // lamina, hacia el centro = +u); en el izquierdo, a la nuca
                    // (hacia fuera del lobulo derecho = +u). En los dos, +u.
                    AMotor("cabeza", ou + cA * rpx, ov - sA * rpx, out mu, out mv);
                    anillo[k] = Vx(p, (n * 0.6 + (lat * cA + arriba * sA) * 0.4).N(), mu, mv);
                }
                for (int k = 0; k < OL; k++) malla.Add(vc0, anillo[k], anillo[k + 1], true, "cabeza");
            }
        }

        // ---- PICO: cono recto de seccion eliptica, ancho y aplanado. La lamina
        // lo trae visto DESDE ARRIBA: la mandibula superior se mapea a la mitad
        // de arriba de la pieza y la inferior a la de abajo (asi la hembra
        // puede tener roja solo la base de la inferior).
        var pi = O(partes, "pico"); var pb = V(A(pi, "base_m"));
        double pl = D(pi, "largo_m"), pax = D(pi, "semiancho_base_m"), pay = D(pi, "semialto_base_m"), prp = D(pi, "radio_punta_m");
        int PL = (int)D(lod, "pico_lados"), PSg = 6;
        double uB = Med["pico_u_base"], uP = Med["pico_u_punta"], vcp = Med["pico_v_centro"];
        var gp = new Vert[PSg + 1, PL + 1];
        for (int i = 0; i <= PSg; i++)
        {
            double t = i / (double)PSg, ax = pax + (prp - pax) * t, ay = pay + (prp - pay) * t;
            double u = uB + (uP - uB) * t; double semi = PiSemi[(int)Math.Round(Math.Max(PorId["pico"].X0, Math.Min(PorId["pico"].X1, u)))];
            for (int j = 0; j <= PL; j++)
            {
                double th = 2 * Math.PI * j / PL;
                var p = pb + new V3(-Math.Sin(th) * ax, Math.Cos(th) * ay, pl * t);
                var n = new V3(-Math.Sin(th) / ax, Math.Cos(th) / ay, (pax - prp) / pl / Math.Max(ax, 1e-5)).N();
                double lat = Math.Abs(Math.Sin(th)), arribaMand = Math.Cos(th) >= 0 ? -1 : 1;
                // de canto (th = 90) la linea central; arriba/abajo hacia el borde
                double v = vcp + arribaMand * (0.15 + 0.85 * (1 - lat)) * semi;
                double mu, mv; AMotor("pico", u, v, out mu, out mv);
                gp[i, j] = Vx(p, n, mu, mv);
            }
        }
        for (int i = 0; i < PSg; i++) for (int j = 0; j < PL; j++)
        {
            malla.Add(gp[i, j], gp[i, j + 1], gp[i + 1, j + 1], false, "cabeza");
            malla.Add(gp[i, j], gp[i + 1, j + 1], gp[i + 1, j], false, "cabeza");
        }
        medidas["punta_pico_z"] = pb.Z + pl;

        // ---- POSE de la cabeza (pivote en el cuello)
        var cuello = new V3(0, cc.Y - 0.001, cc.Z - hzz + 0.002);
        var cabeza = new HashSet<Vert>();
        foreach (var t in malla.Tris) if (t.Grupo == "cabeza") { cabeza.Add(t.A); cabeza.Add(t.B); cabeza.Add(t.C); }
        foreach (var v in cabeza) { v.P = RotX(v.P, cuello, -cab); v.N = RotXv(v.N, -cab); }

        // ---- TARJETAS
        var tj = O(M, "tarjetas");
        var ala = O(partes, "alas"); var hombro = V(A(ala, "hombro_m"));
        double largoExt = D(O(ala, "largo_extendida_m"), "valor"), largoPleg = D(O(ala, "largo_plegada_m"), "valor");
        var colaP = O(partes, "cola"); var baseCola = V(A(colaP, "base_m"));
        double largoCola = D(O(colaP, "cerrada"), "largo_m");
        var ejeAla = new[] { Med["ala_raiz_x"], Med["ala_raiz_y"], Med["ala_punta_x"], Med["ala_punta_y"] };

        if (alas == "plegadas")
        {
            var ap = PorId["ala_plegada"];
            var eje = new[] { (double)ap.X0 + 3, ap.Y0 + (Med["ala_raiz_y"] - PorId["ala"].Y0) * D(O(M, "derivadas"), "ala_plegada_escala_vertical"), (double)ap.X1, ap.Y0 + (Med["ala_punta_y"] - PorId["ala"].Y0) * D(O(M, "derivadas"), "ala_plegada_escala_vertical") };
            for (int lado = -1; lado <= 1; lado += 2)
            {
                var raiz = new V3(hombro.X * lado * 1.02, hombro.Y - 0.0005, hombro.Z);
                var dir = new V3(-lado * 0.05, -0.10, -1).N();
                // plano casi vertical y algo cerrado hacia abajo: la cuchilla abraza el flanco
                var nrm = new V3(lado * 0.98, -0.20, 0).N();
                var arr = nrm.Cross(dir) * (lado > 0 ? -1 : 1);
                // la pieza tiene la raiz a la IZQUIERDA (la del generico, a la
                // derecha): el espejo va al reves que alli
                Tarjeta(malla, "ala_plegada", eje, raiz, dir, arr, largoPleg, "cuerpo", lado < 0, 1.0);
            }
        }
        else
        {
            bool mundo = postura == "VUELO_ESTACIONARIO";
            for (int lado = -1; lado <= 1; lado += 2)
            {
                var raiz = new V3(hombro.X * lado, hombro.Y, hombro.Z);
                // fase A arqueada (estacionario) y fase B extendida (direccional):
                // la misma pluma con distinto diedro y barrido
                var dir = alas == "fase_a" ? new V3(lado, 0.21, -0.10).N() : new V3(lado, 0.06, -0.32).N();
                var fwd = new V3(0, 0, 1);
                if (mundo) { dir = RotXv(dir, incl); fwd = RotXv(fwd, incl); }
                Tarjeta(malla, "ala", ejeAla, raiz, dir, fwd, largoExt, "ala", lado < 0, 1.0);
                if (mundo) Tarjeta(malla, "ala", ejeAla, raiz, RotXv(new V3(lado, 0, 0.55).N(), incl), RotXv(new V3(-lado * 0.55, 0, 1).N(), incl), largoExt, "ala", lado < 0, 0.35);
                // en vuelo directo, el BORRON es el ala en la bajada (abajo y
                // atras): con Aleteo::BORRON el motor no alterna mallas y la
                // fase B sola se veria congelada
                else Tarjeta(malla, "ala", ejeAla, raiz, new V3(lado, -0.38, -0.20).N(), new V3(0, 0, 1), largoExt, "ala", lado < 0, 0.35);
            }
        }

        // cola: ligeramente ahorquillada (la horquilla la da el recorte)
        {
            var dir = RotXv(new V3(0, 0, -1), -colaInc);
            var der = new V3(1, 0, 0);
            string id = cola == "abierta" ? "cola" : "cola_cerrada";
            var c = PorId[id]; double cx = (c.X0 + c.X1) * 0.5;
            // raiz: centro del borde de arriba; punta: centro del de abajo
            var eje = new[] { cx, (double)c.Y0 + 4, cx, (double)c.Y1 };
            double largo = cola == "abierta" ? D(O(colaP, "abierta"), "largo_m") : largoCola;
            // abierta: la tarjeta va tumbada (abanico horizontal); el "arriba" de
            // la imagen se pone a la derecha del ave
            Tarjeta(malla, id, eje, baseCola, dir, der, largo, "cuerpo", false, 1.0);
            medidas["punta_cola_z"] = (baseCola + dir * largo).Z;
        }

        if (patas)
        {
            var pt = O(partes, "patas"); var pp2 = V(A(pt, "posicion_m"));
            double lp = D(O(pt, "largo_visible_m"), "valor");
            var pa = PorId["pata"]; double cx = (pa.X0 + pa.X1) * 0.5;
            var eje = new[] { cx, (double)pa.Y0, cx, (double)pa.Y1 };
            for (int lado = -1; lado <= 1; lado += 2)
                Tarjeta(malla, "pata", eje, new V3(pp2.X * lado, pp2.Y, pp2.Z), new V3(0, -1, 0.25).N(), new V3(-1, 0, 0), lp, "cuerpo", lado > 0, 1.0);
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

    // Una tarjeta: la pieza entera como quad. eje = [raizX, raizY, puntaX,
    // puntaY] en px del lienzo; se alinea con 'dir' y el "arriba" de la imagen
    // (a la izquierda del eje raiz->punta) con 'arriba'.
    static void Tarjeta(Malla m, string pieza, double[] eje, V3 raiz, V3 dir, V3 arriba, double largo, string grupo, bool espejo, double alfa)
    {
        var p = PorId[pieza];
        double ax = eje[2] - eje[0], ay = eje[3] - eje[1], lpx = Math.Sqrt(ax * ax + ay * ay); ax /= lpx; ay /= lpx;
        double k = lpx / largo;
        double qx = ay, qy = -ax;
        dir = dir.N();
        arriba = (arriba - dir * arriba.Dot(dir)).N();
        if (espejo) arriba = -arriba;
        double[,] esq = { { p.X0, p.Y0 }, { p.X1 + 1, p.Y0 }, { p.X1 + 1, p.Y1 + 1 }, { p.X0, p.Y1 + 1 } };
        var vs = new Vert[4];
        var n = dir.Cross(arriba).N();
        for (int i = 0; i < 4; i++)
        {
            double dx = esq[i, 0] - eje[0], dy = esq[i, 1] - eje[1];
            double a = (dx * ax + dy * ay) / k, b = (dx * qx + dy * qy) / k;
            double mu, mv; AMotor(p.Id, esq[i, 0], esq[i, 1], out mu, out mv);
            vs[i] = Vx(raiz + dir * a + arriba * b, n, mu, mv);
        }
        m.Add(vs[0], vs[1], vs[2], true, grupo, alfa); m.Add(vs[0], vs[2], vs[3], true, grupo, alfa);
    }

    // ------------------------------------------------------------ Rasterizado
    static byte[] APx;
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
            b += APx[o] * w; g += APx[o + 1] * w; r += APx[o + 2] * w; a += al * w;
        }
    }

    static byte[] Render(Malla m, double yaw, double pitch, int W, int H, double margen)
    {
        var luz = new V3(0.35, 0.85, 0.45).N();
        Func<V3, V3> cam = p => RotX(RotY(p, yaw), new V3(0, 0, 0), pitch);
        double minx = 1e9, maxx = -1e9, miny = 1e9, maxy = -1e9;
        foreach (var t in m.Tris) foreach (var v in new[] { t.A, t.B, t.C })
        {
            var q = cam(v.P); minx = Math.Min(minx, q.X); maxx = Math.Max(maxx, q.X); miny = Math.Min(miny, q.Y); maxy = Math.Max(maxy, q.Y);
        }
        double escala = Math.Min((W - 2 * margen) / (maxx - minx), (H - 2 * margen) / (maxy - miny));
        double ox = W / 2.0 - (minx + maxx) / 2 * escala, oy = H / 2.0 + (miny + maxy) / 2 * escala;
        var col = new byte[W * H * 4]; var zb = new double[W * H];
        for (int i = 0; i < W * H; i++)
        {
            zb[i] = -1e9; double f = (double)(i / W) / H;
            col[i * 4] = (byte)(236 - 20 * f); col[i * 4 + 1] = (byte)(232 - 18 * f); col[i * 4 + 2] = (byte)(226 - 16 * f); col[i * 4 + 3] = 255;
        }
        var orden = new List<Tri>(m.Tris); orden.Sort((a, b) => b.Alfa.CompareTo(a.Alfa));
        var cl = cam(luz);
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
                if (t.DobleCara && a < 0.5) continue;
                var n = (nA * w0 + nB * w1 + nC * w2).N();
                if (!frente) n = -n;
                double ilum = t.DobleCara ? 0.55 + 0.5 * Math.Abs(n.Dot(cl)) : 0.50 + 0.62 * Math.Max(0, n.Dot(cl));
                double rr = Math.Min(255, r * ilum), gg = Math.Min(255, g * ilum), bb = Math.Min(255, b * ilum);
                if (t.Alfa < 1) { rr = rr * t.Alfa + col[i * 4 + 2] * (1 - t.Alfa); gg = gg * t.Alfa + col[i * 4 + 1] * (1 - t.Alfa); bb = bb * t.Alfa + col[i * 4] * (1 - t.Alfa); }
                else zb[i] = z;
                col[i * 4] = (byte)bb; col[i * 4 + 1] = (byte)gg; col[i * 4 + 2] = (byte)rr;
            }
        }
        return col;
    }

    static void Lamina(Malla m, string ruta)
    {
        int W = 520, H = 380;
        var vistas = new[] { new[] { -90.0, 0.0 }, new[] { -40.0, 22.0 }, new[] { 0.0, 90.0 }, new[] { 25.0, 5.0 } };
        var hoja = new byte[(W * 2) * (H * 2) * 4];
        for (int k = 0; k < 4; k++)
        {
            var buf = Render(m, vistas[k][0], vistas[k][1], W, H, 20);
            int ox = (k % 2) * W, oy = (k / 2) * H;
            for (int y = 0; y < H; y++) Array.Copy(buf, y * W * 4, hoja, ((oy + y) * W * 2 + ox) * 4, W * 4);
        }
        LaminaPicoAncho.GuardarPNG(ruta, hoja, W * 2, H * 2);
    }

    // -------------------------------------------------------------------- OBJ
    // Pesos de iridiscencia de un vertice: la mascara del macho (Iridiscencia())
    // media en 5x5 px del atlas alrededor de su UV. Va a GORGUERA si en la
    // hembra ese punto es gris (garganta, pecho y vientre: en el macho azul
    // zafiro y verde azulado, que de lejos o a contraluz se ven casi negros) y a
    // DORSO si en la hembra sigue verde (corona, espalda, coberteras).
    static byte[] AtlasMacho, AtlasHembra;
    static void PesosIridiscencia(double u, double v, out double wg, out double wd)
    {
        wg = wd = 0;
        if (AtlasMacho == null) return;
        int cx = (int)Math.Floor(u), cy = (int)Math.Floor(v);
        double k = 0, gris = 0; int n = 0;
        for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
        {
            int x = Math.Max(0, Math.Min(AW - 1, cx + dx)), y = Math.Max(0, Math.Min(AH - 1, cy + dy));
            int o = (y * AW + x) * 4;
            if (AtlasMacho[o + 3] == 0) continue;
            k += Iridiscencia(AtlasMacho[o], AtlasMacho[o + 1], AtlasMacho[o + 2]);
            double hf, sf, vf; ARgbHsv(AtlasHembra[o + 2], AtlasHembra[o + 1], AtlasHembra[o], out hf, out sf, out vf);
            if (sf < 0.12) gris++;
            n++;
        }
        if (n == 0) return;
        k /= n;
        if (gris * 2 >= n) wg = k; else wd = k;
    }

    static void ExportarOBJ(Malla m, string obj, string nombre, string textura)
    {
        var sb = new StringBuilder();
        sb.AppendLine("# Colibri pico ancho (Cynanthus latirostris) -- " + nombre + ". GENERADO por tools/colibri_pico_ancho/ConstruirPicoAncho.ps1. Unidades: metros. +Y arriba, +Z hacia el pico.");
        sb.AppendLine("# Malla COMPARTIDA por macho y hembra: los dos atlas tienen las mismas UV. Tarjetas de doble cara con prueba de alfa.");
        sb.AppendLine("mtllib " + Path.GetFileNameWithoutExtension(obj) + ".mtl");
        sb.AppendLine("usemtl pico_ancho");
        // Formato de la tabla de especies (fauna/Colibri.h, cargarObj):
        //   "v x y z wGorguera wDorso" -- pesos de iridiscencia por vertice
        //   "g opaco" (prueba de alfa) y "g borron" (abanico translucido de las alas)
        sb.AppendLine("# v x y z wGorguera wDorso: pesos de iridiscencia (gorguera = zona VENTRAL iridiscente del macho, gris en la hembra; dorso = el verde que tambien brilla en la hembra).");
        int i = 1;
        foreach (string grupo in new[] { "opaco", "borron" })
        {
            bool alguno = false;
            foreach (var t in m.Tris)
            {
                if ((t.Alfa < 1) != (grupo == "borron")) continue;
                if (!alguno) { sb.AppendLine("g " + grupo); alguno = true; }
                foreach (var v in new[] { t.A, t.B, t.C })
                {
                    double wg, wd; PesosIridiscencia(v.U, v.Vv, out wg, out wd);
                    sb.AppendFormat(CI, "v {0:0.000000} {1:0.000000} {2:0.000000} {8:0.000} {9:0.000}\nvt {3:0.000000} {4:0.000000}\nvn {5:0.0000} {6:0.0000} {7:0.0000}\n",
                        v.P.X, v.P.Y, v.P.Z, v.U / AW, 1 - v.Vv / AH, v.N.X, v.N.Y, v.N.Z, wg, wd);
                }
                sb.AppendFormat("f {0}/{0}/{0} {1}/{1}/{1} {2}/{2}/{2}\n", i, i + 1, i + 2);
                i += 3;
            }
        }
        File.WriteAllText(obj, sb.ToString(), new UTF8Encoding(false));
        File.WriteAllText(Path.ChangeExtension(obj, ".mtl"),
            "newmtl pico_ancho\nKa 1 1 1\nKd 1 1 1\nKs 0.15 0.15 0.15\nNs 40\nmap_Kd " + textura + "\nmap_d " + textura + "\n", new UTF8Encoding(false));
    }

    // ------------------------------------------------------------------ NIDO
    // Taza baja y sencilla (MEDIDO: alto 2.5 cm, diametro interior 1.9 cm,
    // poca o ninguna decoracion de liquenes) con 2 huevos blancos de 12x8 mm.
    static Malla Nido(Dictionary<string, object> nd)
    {
        var m = new Malla();
        double alto = D(nd, "alto_m"), rin = D(nd, "diametro_interior_m") * 0.5, pared = D(nd, "pared_m");
        double rex = rin + pared, prof = D(nd, "profundidad_copa_m");
        int L = 12;
        var np = PorId["nido"]; double cu = (np.X0 + np.X1) * 0.5, cv = (np.Y0 + np.Y1) * 0.5, ru = (np.X1 - np.X0) * 0.45;
        Func<double, double, Vert> vn = (ang, rr) =>
        {
            double mu, mv; AMotor("nido", cu + Math.Cos(ang) * ru * rr, cv + Math.Sin(ang) * ru * rr, out mu, out mv);
            return Vx(new V3(0, 0, 0), new V3(0, 1, 0), mu, mv);
        };
        // perfil: (radio, y) del exterior abajo -> borde -> interior -> fondo de la copa
        var perfil = new[] { new[] { rex * 0.55, 0.0 }, new[] { rex, alto * 0.45 }, new[] { rex * 0.98, alto }, new[] { rin, alto * 0.97 }, new[] { rin * 0.85, alto - prof * 0.6 }, new[] { 0.0, alto - prof } };
        var nrmY = new[] { -0.6, 0.0, 0.7, 0.6, 0.8, 1.0 };
        for (int k = 0; k + 1 < perfil.Length; k++)
            for (int j = 0; j < L; j++)
            {
                double a0 = 2 * Math.PI * j / L, a1 = 2 * Math.PI * (j + 1) / L;
                Func<int, double, Vert> P = (kk, ang) =>
                {
                    var v = vn(ang, 0.3 + 0.7 * kk / (perfil.Length - 1.0));
                    v.P = new V3(Math.Cos(ang) * perfil[kk][0], perfil[kk][1], Math.Sin(ang) * perfil[kk][0]);
                    v.N = new V3(Math.Cos(ang) * (1 - Math.Abs(nrmY[kk])), nrmY[kk], Math.Sin(ang) * (1 - Math.Abs(nrmY[kk]))).N();
                    return v;
                };
                var a = P(k, a0); var b = P(k + 1, a0); var c = P(k + 1, a1); var d = P(k, a1);
                m.Add(a, b, c, true, "nido"); m.Add(a, c, d, true, "nido");
            }
        // dos huevos: elipsoides de 12 x 8 mm, tumbados en el fondo
        double hl = D(nd, "huevo_largo_m") * 0.5, ha = D(nd, "huevo_ancho_m") * 0.5;
        var hp = PorId["huevo"]; double hu = (hp.X0 + hp.X1) * 0.5, hv = (hp.Y0 + hp.Y1) * 0.5;
        for (int e = -1; e <= 1; e += 2)
        {
            var c0 = new V3(e * ha * 1.05, alto - prof + ha * 0.95, 0);
            int ER = 5, ES = 8;
            Func<int, int, Vert> PE = (i, j) =>
            {
                double th = Math.PI * i / ER, ph = 2 * Math.PI * j / ES;
                var n = new V3(Math.Sin(th) * Math.Cos(ph), Math.Sin(th) * Math.Sin(ph), Math.Cos(th));
                double mu, mv; AMotor("huevo", hu + n.X * 8, hv + n.Y * 8, out mu, out mv);
                return Vx(c0 + new V3(n.X * ha, n.Y * ha, n.Z * hl * (n.Z > 0 ? 1.1 : 0.9)), n, mu, mv);
            };
            for (int i = 0; i < ER; i++) for (int j = 0; j < ES; j++)
            {
                var a = PE(i, j); var b = PE(i + 1, j); var c = PE(i + 1, j + 1); var d = PE(i, j + 1);
                m.Add(a, b, c, false, "huevo"); m.Add(a, c, d, false, "huevo");
            }
        }
        return m;
    }

    // ------------------------------------------------- Verificacion cruzada .h
    static int VerificarCabecera(string hPath, Dictionary<string, double> esperados)
    {
        var txt = File.ReadAllText(hPath);
        int fallos = 0;
        foreach (var kv in esperados)
        {
            var mm = Regex.Match(txt, @"constexpr\s+(?:float|int)\s+" + kv.Key + @"\s*=\s*([-0-9.eE+]+)f?\s*;");
            if (!mm.Success) { Lg("  FALTA en la cabecera: {0}", kv.Key); fallos++; continue; }
            double h = double.Parse(mm.Groups[1].Value, CI);
            if (Math.Abs(h - kv.Value) > 1e-6) { Lg("  DIFIERE {0}: cabecera={1} json/medido={2}", kv.Key, h, kv.Value); fallos++; }
        }
        Lg("Verificacion cruzada ColibriPicoAnchoModelo3D.h <-> JSON/atlas: {0} constantes, {1} fallos", esperados.Count, fallos);
        return fallos;
    }

    // ------------------------------------------------------------- Principal
    public static string Ejecutar(string raiz)
    {
        Log.Clear(); Piezas.Clear(); PorId.Clear(); Med.Clear();
        var js = new JavaScriptSerializer { MaxJsonLength = int.MaxValue };
        var doc = (Dictionary<string, object>)js.DeserializeObject(File.ReadAllText(Path.Combine(raiz, "AI simulator", "63_COLIBRI_PICO_ANCHO_ANATOMIA.json"), Encoding.UTF8));
        M = O(doc, "modelo_3d"); F = O(doc, "capa_1_forma_externa");

        // 1. limpiar la lamina
        var prot = new List<int[]>();
        foreach (var o in Lista(G(M, "ojos_protegidos_px"))) { var a = A(o); prot.Add(new[] { (int)a[0], (int)a[1], (int)a[2] }); }
        var sw = System.Diagnostics.Stopwatch.StartNew();
        LaminaPicoAncho.Limpiar(Path.Combine(raiz, ((string)G(M, "lamina_fuente")).Replace('/', '\\')), prot);
        Lg("Lamina {0}x{1}: fondo ({2},{3},{4}), {5} islas, {6} px de linea de malla repintados ({7} ms)",
           LaminaPicoAncho.W, LaminaPicoAncho.H, LaminaPicoAncho.BgR, LaminaPicoAncho.BgG, LaminaPicoAncho.BgB, LaminaPicoAncho.NIslas, LaminaPicoAncho.LineasBorradas, sw.ElapsedMilliseconds);

        // 2. lienzo con franja para las derivadas
        int extra = (int)D(M, "franja_derivadas_px");
        CW = LaminaPicoAncho.W; CH = LaminaPicoAncho.H + extra;
        CM = new byte[CW * CH * 4]; CIsla = new int[CW * CH];
        Array.Copy(LaminaPicoAncho.Px, CM, LaminaPicoAncho.Px.Length);
        Array.Copy(LaminaPicoAncho.Isla, CIsla, LaminaPicoAncho.Isla.Length);
        foreach (var o in Lista(G(M, "piezas")))
        {
            string id = (string)G(o, "id");
            Registrar(id, IslaEn(A(o, "caja_px")));
        }
        var dv = O(M, "derivadas"); int y0 = LaminaPicoAncho.H + 8, sig = LaminaPicoAncho.NIslas + 1;
        var al = PorId["ala"]; double sy = D(dv, "ala_plegada_escala_vertical");
        PegarDeformada(al, sig, 8, y0, 1.0, sy); Registrar("ala_plegada", sig++);
        var co = PorId["cola"]; double sx = D(dv, "cola_cerrada_escala_horizontal");
        int xc = 8 + (al.X1 - al.X0 + 1) + 24;
        PegarDeformada(co, sig, xc, y0, sx, 1.0); Registrar("cola_cerrada", sig++);
        int xn = xc + (int)Math.Ceiling((co.X1 - co.X0 + 1) * sx) + 24;
        PintarParche(sig, xn, y0, 200, false); Registrar("nido", sig++);
        PintarParche(sig, xn + 224, y0, 80, true); Registrar("huevo", sig++);

        Medir(M);
        foreach (var kv in Med) Lg("  medido {0} = {1:0.0}", kv.Key, kv.Value);

        // 3. hembra
        DerivarHembra(O(M, "hembra"), Med);

        // 4. atlas (misma distribucion para los dos sexos -> mismas UV)
        double[] apx = A(M, "atlas_motor_px");
        Distribuir((int)apx[0], (int)apx[1], D(M, "atlas_motor_escala"), (int)D(M, "atlas_motor_margen_px"));
        string dirSal = Path.Combine(raiz, "resourcepacks", "Modelos", "Animales", "ColibriPicoAncho");
        Directory.CreateDirectory(dirSal);
        var atlasM = Empaquetar(CM); var atlasF = Empaquetar(CF);
        AtlasMacho = atlasM; AtlasHembra = atlasF;
        LaminaPicoAncho.GuardarPNG(Path.Combine(dirSal, "pico_ancho_macho.png"), atlasM, AW, AH);
        LaminaPicoAncho.GuardarPNG(Path.Combine(dirSal, "pico_ancho_hembra.png"), atlasF, AW, AH);
        int ocupado = 0; foreach (var p in Piezas) ocupado += p.PW * p.PH;
        Lg("Atlas del motor {0}x{1} a escala {2}: {3} piezas, ocupacion {4:0}%", AW, AH, AEsc, Piezas.Count, 100.0 * ocupado / (AW * AH));

        // 5. mascara de iridiscencia (a la mitad de lado: es un dato suave)
        int IW = AW / 2, IH = AH / 2; var irM = new byte[IW * IH]; var irF = new byte[IW * IH];
        double sumaM = 0, sumaF = 0; int nOpacos = 0;
        for (int y = 0; y < IH; y++) for (int x = 0; x < IW; x++)
        {
            double km = 0, kf = 0; int n = 0;
            for (int dy = 0; dy < 2; dy++) for (int dx = 0; dx < 2; dx++)
            {
                int o = ((y * 2 + dy) * AW + x * 2 + dx) * 4;
                if (atlasM[o + 3] == 0) continue;
                double kmi = Iridiscencia(atlasM[o], atlasM[o + 1], atlasM[o + 2]);
                // hembra: el dorso verde-dorado SIGUE siendo iridiscente (como
                // el del macho en ese punto); lo gris (vientre, garganta) no
                double hf, sf, vf; ARgbHsv(atlasF[o + 2], atlasF[o + 1], atlasF[o], out hf, out sf, out vf);
                double kfi = (hf >= 55 && hf <= 170 && sf > 0.12) ? kmi : 0;
                km += kmi; kf += kfi; n++;
            }
            if (n > 0) { km /= n; kf /= n; nOpacos++; sumaM += km; sumaF += kf; }
            irM[y * IW + x] = (byte)(255 * km); irF[y * IW + x] = (byte)(255 * kf);
        }
        // un solo PNG de 2 canales no lo guarda WIC en gris: R = macho, G = hembra
        var ir = new byte[IW * IH * 4];
        for (int i = 0; i < IW * IH; i++) { ir[i * 4 + 2] = irM[i]; ir[i * 4 + 1] = irF[i]; ir[i * 4] = 0; ir[i * 4 + 3] = 255; }
        LaminaPicoAncho.GuardarPNG(Path.Combine(dirSal, "pico_ancho_iridiscencia.png"), ir, IW, IH);
        Lg("Iridiscencia media sobre lo opaco: macho {0:0.00}, hembra {1:0.00}", sumaM / Math.Max(1, nOpacos), sumaF / Math.Max(1, nOpacos));
        Med["iridiscencia_media_macho"] = sumaM / Math.Max(1, nOpacos); Med["iridiscencia_media_hembra"] = sumaF / Math.Max(1, nOpacos);

        // 6. mapa del atlas
        var sb2 = new StringBuilder();
        sb2.AppendLine("{");
        sb2.AppendLine("  \"_meta\": \"GENERADO por tools/colibri_pico_ancho/ConstruirPicoAncho.ps1 a partir de AI simulator/63_COLIBRI_PICO_ANCHO_ANATOMIA.json. No editar a mano.\",");
        sb2.AppendLine("  \"texturas\": { \"macho\": \"pico_ancho_macho.png\", \"hembra\": \"pico_ancho_hembra.png\", \"iridiscencia\": \"pico_ancho_iridiscencia.png (R = macho, G = hembra, a la mitad de lado)\" },");
        sb2.AppendFormat(CI, "  \"px\": [{0}, {1}],\n  \"escala_desde_lamina\": {2},\n  \"origen_uv\": \"arriba-izquierda; v crece hacia abajo. Para OpenGL usar 1 - v.\",\n  \"piezas\": {{\n", AW, AH, AEsc);
        for (int i = 0; i < Piezas.Count; i++)
        {
            var p = Piezas[i];
            double u0 = (p.CX + APad) / (double)AW, v0 = (p.CY + APad) / (double)AH, u1 = (p.CX + p.PW - APad) / (double)AW, v1 = (p.CY + p.PH - APad) / (double)AH;
            sb2.AppendFormat(CI, "    \"{0}\": {{ \"uv\": [{1:0.000000}, {2:0.000000}, {3:0.000000}, {4:0.000000}], \"lamina_px\": [{5}, {6}, {7}, {8}] }}{9}\n",
                p.Id, u0, v0, u1, v1, p.X0, p.Y0, p.X1, p.Y1, i + 1 < Piezas.Count ? "," : "");
        }
        sb2.AppendLine("  },");
        sb2.AppendLine("  \"medidas_de_la_lamina\": {");
        int km2 = 0; foreach (var kv in Med) { sb2.AppendFormat(CI, "    \"{0}\": {1:0.000}{2}\n", kv.Key, kv.Value, ++km2 < Med.Count ? "," : ""); }
        sb2.AppendLine("  }");
        sb2.AppendLine("}");
        File.WriteAllText(Path.Combine(dirSal, "pico_ancho_atlas.json"), sb2.ToString(), new UTF8Encoding(false));

        // 7. mallas + vistas
        string dirVis = Path.Combine(dirSal, "vistas"); Directory.CreateDirectory(dirVis);
        var lod0 = O(O(M, "teselado"), "LOD0"); var lod1 = O(O(M, "teselado"), "LOD1");
        int tris0 = 0, tris1 = 0;
        foreach (var postura in new[] { "PERCHADO", "VUELO_ESTACIONARIO", "VUELO_DIRECCIONAL", "TORPOR" })
        {
            Dictionary<string, double> md, md1;
            var m0 = Construir(postura, lod0, out md);
            var m1 = Construir(postura, lod1, out md1);
            Lg("{0}: LOD0 {1} triangulos (OBJ sin borron: {5}), LOD1 {2}; largo total {3:0.0} mm; envergadura {4:0.0} mm",
               postura, md["triangulos"], md1["triangulos"], md["largo_total_neutro"] * 1000, md["envergadura"] * 1000, m0.Tris.FindAll(t => t.Alfa >= 1).Count);
            if (postura == "PERCHADO") { tris0 = (int)md["triangulos"]; tris1 = (int)md1["triangulos"]; Med["ojo_azimut_grados"] = md["ojo_azimut"]; Med["ojo_elevacion_grados"] = md["ojo_elevacion"]; Lg("Ojo 3D (lado derecho): x={0:0.0000} y={1:0.0000} z={2:0.0000} m, azimut {3:0} grados, elevacion {4:0} grados", md["ojo_x"], md["ojo_y"], md["ojo_z"], md["ojo_azimut"], md["ojo_elevacion"]); }
            ExportarOBJ(m0, Path.Combine(dirSal, "pico_ancho_" + postura.ToLower() + ".obj"), postura, "pico_ancho_macho.png");
            APx = atlasM; Lamina(m0, Path.Combine(dirVis, "macho_" + postura.ToLower() + ".png"));
            APx = atlasF; Lamina(m0, Path.Combine(dirVis, "hembra_" + postura.ToLower() + ".png"));
        }
        var nido = Nido(O(M, "nido"));
        ExportarOBJ(nido, Path.Combine(dirSal, "pico_ancho_nido.obj"), "NIDO", "pico_ancho_hembra.png");
        APx = atlasF; Lamina(nido, Path.Combine(dirVis, "nido.png"));
        Lg("Nido: {0} triangulos (taza + 2 huevos)", nido.Tris.Count);

        // 8. verificacion cruzada con la cabecera C++
        var pt = O(F, "partes");
        var esperados = new Dictionary<string, double> {
            { "TRONCO_SEMI_X", D(O(O(pt, "tronco"), "semiejes_m"), "x") },
            { "TRONCO_SEMI_Y", D(O(O(pt, "tronco"), "semiejes_m"), "y") },
            { "TRONCO_SEMI_Z", D(O(O(pt, "tronco"), "semiejes_m"), "z") },
            { "CABEZA_SEMI_X", D(O(O(pt, "cabeza"), "semiejes_m"), "x") },
            { "CABEZA_SEMI_Y", D(O(O(pt, "cabeza"), "semiejes_m"), "y") },
            { "CABEZA_SEMI_Z", D(O(O(pt, "cabeza"), "semiejes_m"), "z") },
            { "PICO_LARGO_M", D(O(pt, "pico"), "largo_m") },
            { "PICO_SEMIANCHO_BASE_M", D(O(pt, "pico"), "semiancho_base_m") },
            { "PICO_SEMIALTO_BASE_M", D(O(pt, "pico"), "semialto_base_m") },
            { "ALA_LARGO_EXTENDIDA_M", D(O(O(pt, "alas"), "largo_extendida_m"), "valor") },
            { "ALA_LARGO_PLEGADA_M", D(O(O(pt, "alas"), "largo_plegada_m"), "valor") },
            { "COLA_LARGO_M", D(O(O(pt, "cola"), "cerrada"), "largo_m") },
            { "TRIANGULOS_LOD0", tris0 },
            { "TRIANGULOS_LOD1", tris1 },
            { "ATLAS_LADO_PX", AW },
        };
        string h = Path.Combine(raiz, "AI simulator", "ColibriPicoAnchoModelo3D.h");
        if (File.Exists(h)) { if (VerificarCabecera(h, esperados) > 0) Lg("ERROR: la cabecera y el JSON no coinciden."); }
        else Lg("Aviso: no existe {0}; no se verifico la cabecera.", h);
        // UV de la cabecera, para copiarlas si cambian
        foreach (var p in Piezas)
            Lg("  UV {0,-14} {{ {1:0.000000}f, {2:0.000000}f, {3:0.000000}f, {4:0.000000}f }}", p.Id,
               (p.CX + APad) / (double)AW, (p.CY + APad) / (double)AH, (p.CX + p.PW - APad) / (double)AW, (p.CY + p.PH - APad) / (double)AH);
        return Log.ToString();
    }
}
