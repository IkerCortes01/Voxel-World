// ============================================================================
// ⭐ ATLAS DEL COLIBRI GARGANTA RUBI (Archilochus colubris)
// ============================================================================
// PEDIDO (2026-12-15): "quiero que implementes un nuevo mob: [ficha del
// colibri garganta rubi] y con este texture map".
//
// La textura del usuario (AI simulator/Mamiferos/Colibris/Colibrí garganta rubí
// Texture map.webp) es una LAMINA DE REFERENCIA, no un UV real: islas pintadas
// (cabeza y gorguera, pico, patas, cuerpo dorsal+ventral, alas, cola) sobre
// fondo gris liso, con la malla dibujada encima en lineas blancas finas y
// rotulos. Este programa:
//   1. decodifica el webp con WIC (Windows ya lo trae; stb_image no lee webp),
//   2. borra las lineas de la malla dentro de las islas (top-hat de luminancia
//      + croma baja) y las rellena con el entorno,
//   3. separa las islas del fondo (distancia al gris + apertura morfologica,
//      que se lleva tambien los rotulos y las lineas sobre el fondo),
//   4. arma un atlas de 1024x1024 por sexo (MACHO: gorguera roja, cola oscura
//      ahorquillada sin puntas blancas; HEMBRA/JOVEN: garganta blanco
//      grisacea con motitas, cola redondeada con puntas blancas),
//   5. calcula el BORRON del ala (el ala girada por todo el golpe, con mas
//      peso en los extremos, donde el ala se frena) para el vuelo,
//   6. escribe el JSON del atlas y la cabecera C++ generada que usa
//      ColibriGargantaRubiModelo3D.h para poner las UV.
//
// Uso (desde la raiz del proyecto):
//   powershell -File tools\colibri\ConstruirGargantaRubi.ps1
// ============================================================================
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public static class AtlasGargantaRubi
{
    const int LADO = 1024;            // atlas de salida (MEDIDO: 4 MB RGBA + mips por sexo)
    const float ESCALA = 0.5f;        // la fuente es de 2048 (dice 4096 en el rotulo: no lo es)

    static int W, H;
    static float[] R, G, B;           // fuente, 0..255
    static bool[] fg;                 // isla (no fondo)
    static bool[] fgFino;             // sin el cierre: el borde fino de alas y cola
    static int[] etiqueta;

    class Isla {
        public string nombre; public int x0, y0, x1, y1;   // bbox en la fuente (incl.)
        public bool opaca;            // cuerpo, cabeza, pico: se rellena el rect entero con alfa 1
        public float escala = ESCALA;
        public int ax, ay, aw, ah;    // rect en el atlas
        public float[] r, g, b, a;    // recorte procesado (tamano de la fuente)
        public int w { get { return x1 - x0 + 1; } }
        public int h { get { return y1 - y0 + 1; } }
        public Isla Copia() { return (Isla)MemberwiseClone(); }
    }

    static string INV(float v) { return v.ToString("0.0#####", CultureInfo.InvariantCulture); }

    public static void Ejecutar(string raiz, string depuracion)
    {
        string fuente = Path.Combine(raiz, "AI simulator", "Mamiferos", "Colibris", "Colibrí garganta rubí Texture map.webp");
        string salida = Path.Combine(raiz, "resourcepacks", "Modelos", "Animales", "ColibriGargantaRubi");
        Directory.CreateDirectory(salida);
        if (!string.IsNullOrEmpty(depuracion)) Directory.CreateDirectory(depuracion);
        Leer(fuente);
        Console.WriteLine("fuente " + W + "x" + H);

        // --- fondo: el gris liso de la lamina (MEDIDO en las esquinas) ---
        float br = 0, bg = 0, bb = 0; int nb = 0;
        for (int y = 0; y < 60; ++y) for (int x = 0; x < 60; ++x) { int i = (H - 1 - y) * W + x; br += R[i]; bg += G[i]; bb += B[i]; ++nb; }
        br /= nb; bg /= nb; bb /= nb;
        Console.WriteLine("fondo " + br + " " + bg + " " + bb);

        // --- mascara de islas ---
        // El fondo es gris LISO; las islas tienen color o textura. Las partes
        // oscuras (antifaz, pico, pupila) se parecen al fondo en color pero no
        // en textura: se usa la desviacion local de la luminancia ademas del
        // color. Despues: apertura (se van las lineas finas sobre el fondo y
        // los rotulos), cierre (se juntan los trozos de una misma isla) y
        // relleno de huecos.
        fg = new bool[W * H];
        float[] Lm = new float[W * H];
        for (int i = 0; i < W * H; ++i) Lm[i] = 0.299f * R[i] + 0.587f * G[i] + 0.114f * B[i];
        float[] desv = DesviacionLocal(Lm, 3);
        for (int i = 0; i < W * H; ++i) {
            float dr = R[i] - br, dg = G[i] - bg, db = B[i] - bb;
            fg[i] = dr * dr + dg * dg + db * db > 13f * 13f || desv[i] > 5.0f;
        }
        fg = Dilatar(Erosionar(fg, 3), 3);       // apertura: lineas de 1-3 px y letras fuera
        fgFino = (bool[])fg.Clone();
        fg = Erosionar(Dilatar(fg, 9), 9);       // cierre: une los trozos de cada isla
        RellenarHuecos(fg);
        Etiquetar();

        // --- quitar la malla dibujada sobre las islas ---
        BorrarLineas();
        // La mascara fina se rehace sobre la imagen ya limpia: donde solo habia
        // lineas de la malla sobre el fondo (cerca del cuello convergen y
        // sobreviven a la apertura) ahora queda fondo liso, y sale.
        {
            float[] Lc = new float[W * H];
            for (int i = 0; i < W * H; ++i) Lc[i] = 0.299f * R[i] + 0.587f * G[i] + 0.114f * B[i];
            float[] dc = DesviacionLocal(Lc, 3);
            for (int i = 0; i < W * H; ++i) {
                float dr = R[i] - br, dg = G[i] - bg, db = B[i] - bb;
                fgFino[i] = fgFino[i] && (dr * dr + dg * dg + db * db > 13f * 13f || dc[i] > 5.0f);
            }
            fgFino = Dilatar(Erosionar(fgFino, 1), 1);
        }

        // --- elegir las islas: la componente mas grande dentro de cada zona ---
        // Zonas MEDIDAS a ojo sobre la lamina (px de la fuente 2048).
        var comps = Componentes();
        Func<int, int, int, int, int[]> mayorEn = (zx0, zy0, zx1, zy1) => {
            int[] mejor = null;
            foreach (var c in comps) {
                int mx = (c[1] + c[3]) / 2, my = (c[2] + c[4]) / 2;
                if (mx < zx0 || mx > zx1 || my < zy0 || my > zy1) continue;
                if (mejor == null || c[5] > mejor[5]) mejor = c;
            }
            if (mejor == null) throw new Exception("falta isla en " + zx0 + "," + zy0);
            Console.WriteLine(string.Format("isla {0},{1}-{2},{3} area {4}", mejor[1], mejor[2], mejor[3], mejor[4], mejor[5]));
            return mejor;
        };
        int[] cab = mayorEn(60, 150, 1110, 680);
        int[] pico = mayorEn(1150, 170, 2000, 345);
        int[] pata = mayorEn(1340, 380, 1490, 680);      // la pata clara (la oscura se confunde con el fondo)
        int[] cuerpo = mayorEn(30, 690, 2020, 1350);
        int[] alaIzq = mayorEn(30, 1380, 800, 2000);
        int[] cola = mayorEn(1480, 1500, 2040, 2000);
        Isla iCuerpo = Recortar("cuerpo", cuerpo, true);
        Isla iCabeza = Recortar("cabeza", cab, true);
        Isla iPico   = Recortar("pico", pico, true, 0, 0, 99999, 318);
        Isla iAla    = Recortar("ala", alaIzq, false, 0, 0, 796, 99999);   // la izquierda; la derecha es su espejo
        Isla iCola   = Recortar("cola", cola, false);
        Isla iPata   = Recortar("pata", pata, false);

        // --- landmarks del ala: hombro (pivote) y punta ---
        float hombroX, hombroY, puntaX, puntaY;
        LandmarksAla(iAla, out hombroX, out hombroY, out puntaX, out puntaY);
        Console.WriteLine("ala hombro " + hombroX + "," + hombroY + " punta " + puntaX + "," + puntaY);
        Isla iBorron = Borron(iAla, hombroX, hombroY, puntaX, puntaY, 60f, 0.22f);
        float raizX, raizY;
        Isla iPlegada = AlaPlegada(iAla, puntaX, puntaY, out raizX, out raizY);
        Console.WriteLine("ala plegada: raiz " + raizX + "," + raizY + " lienzo " + iPlegada.w + "x" + iPlegada.h);

        // --- perfil del cuerpo (semiancho de la isla a lo largo de x) ---
        float cy; float[] perfil = PerfilCuerpo(iCuerpo, out cy);

        // --- nido y huevo (texturas procedurales: liquen/musgo y cascaron) ---
        Isla iNido = Procedural("nido", 96, 96, true, (x, y) => {
            double n = Ruido(x * 0.21, y * 0.21) * 0.6 + Ruido(x * 0.7, y * 0.7) * 0.4;
            double l = Ruido(x * 0.09 + 30, y * 0.09) ;
            float rr = (float)(120 + 60 * n), gg = (float)(122 + 58 * n), bbv = (float)(104 + 40 * n);
            if (l > 0.62) { rr = 168; gg = 178; bbv = 150; }      // costras de liquen gris verdoso
            return new float[] { rr, gg, bbv };
        });
        Isla iHuevo = Procedural("huevo", 32, 32, true, (x, y) => new float[] { 244, 241, 232 });

        // --- dos atlas: macho y hembra ---
        var piezas = new List<Isla> { iCuerpo, iCabeza, iAla, iPlegada, iBorron, iCola, iPico, iPata, iNido, iHuevo };
        Empaquetar(piezas);
        foreach (string sexo in new[] { "macho", "hembra" }) {
            // copias del recorte para no ensuciar al otro sexo
            var copias = new Dictionary<string, Isla>();
            foreach (var p in piezas) copias[p.nombre] = Clonar(p);
            if (sexo == "hembra") {
                GargantaHembra(copias["cabeza"], copias["cuerpo"]);
            } else {
                ColaMacho(copias["cola"]);
            }
            byte[] atlas = Componer(copias.Values);
            string png = Path.Combine(salida, "garganta_rubi_atlas_" + sexo + ".png");
            GuardarPng(atlas, LADO, LADO, png);
            Console.WriteLine("escrito " + png);
        }

        // --- JSON y cabecera C++ generada ---
        EscribirSalidas(raiz, salida, piezas, hombroX, hombroY, puntaX, puntaY, cy, perfil, iCuerpo);
        if (!string.IsNullOrEmpty(depuracion)) {
            // fuente limpia, para mirar que las lineas se fueron
            byte[] limpia = new byte[W * H * 4];
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                int i = y * W + x, o = (y * W + x) * 4;
                limpia[o] = B8(R[i]); limpia[o + 1] = B8(G[i]); limpia[o + 2] = B8(B[i]); limpia[o + 3] = (byte)(fg[i] ? 255 : 60);
            }
            GuardarPng(limpia, W, H, Path.Combine(depuracion, "fuente_limpia.png"));
        }
    }

    // ------------------------------------------------------------------------
    static void Leer(string ruta)
    {
        using (var f = File.OpenRead(ruta)) {
            var dec = BitmapDecoder.Create(f, BitmapCreateOptions.None, BitmapCacheOption.OnLoad);
            BitmapSource fr = dec.Frames[0];
            var conv = new FormatConvertedBitmap(fr, PixelFormats.Bgra32, null, 0);
            W = conv.PixelWidth; H = conv.PixelHeight;
            byte[] px = new byte[W * H * 4];
            conv.CopyPixels(px, W * 4, 0);
            R = new float[W * H]; G = new float[W * H]; B = new float[W * H];
            for (int i = 0; i < W * H; ++i) { B[i] = px[i * 4]; G[i] = px[i * 4 + 1]; R[i] = px[i * 4 + 2]; }
        }
    }

    static byte B8(float v) { return (byte)(v < 0 ? 0 : (v > 255 ? 255 : (int)(v + 0.5f))); }

    static void GuardarPng(byte[] rgba, int w, int h, string ruta)
    {
        byte[] bgra = new byte[w * h * 4];
        for (int i = 0; i < w * h; ++i) { bgra[i * 4] = rgba[i * 4 + 2]; bgra[i * 4 + 1] = rgba[i * 4 + 1]; bgra[i * 4 + 2] = rgba[i * 4]; bgra[i * 4 + 3] = rgba[i * 4 + 3]; }
        var bmp = BitmapSource.Create(w, h, 96, 96, PixelFormats.Bgra32, null, bgra, w * 4);
        var enc = new PngBitmapEncoder();
        enc.Frames.Add(BitmapFrame.Create(bmp));
        using (var f = File.Create(ruta)) enc.Save(f);
    }

    // ---- morfologia (cuadrado separable) ----
    static bool[] Erosionar(bool[] m, int r) { return MinMax(m, r, true); }
    static bool[] Dilatar(bool[] m, int r) { return MinMax(m, r, false); }
    static bool[] MinMax(bool[] m, int r, bool erosion)
    {
        bool[] t = new bool[W * H], o = new bool[W * H];
        for (int y = 0; y < H; ++y) {
            int cnt = 0; // ventanas por prefijo
            int[] pre = new int[W + 1];
            for (int x = 0; x < W; ++x) pre[x + 1] = pre[x] + (m[y * W + x] ? 1 : 0);
            for (int x = 0; x < W; ++x) {
                int a = Math.Max(0, x - r), b = Math.Min(W - 1, x + r);
                cnt = pre[b + 1] - pre[a];
                t[y * W + x] = erosion ? cnt == (b - a + 1) : cnt > 0;
            }
        }
        for (int x = 0; x < W; ++x) {
            int[] pre = new int[H + 1];
            for (int y = 0; y < H; ++y) pre[y + 1] = pre[y] + (t[y * W + x] ? 1 : 0);
            for (int y = 0; y < H; ++y) {
                int a = Math.Max(0, y - r), b = Math.Min(H - 1, y + r);
                int cnt = pre[b + 1] - pre[a];
                o[y * W + x] = erosion ? cnt == (b - a + 1) : cnt > 0;
            }
        }
        return o;
    }

    static void RellenarHuecos(bool[] m)
    {
        // Lo que no es isla y no se alcanza desde el borde es un hueco (pupila
        // negra, plumas oscuras): pasa a isla.
        bool[] fuera = new bool[W * H];
        var q = new Queue<int>();
        for (int x = 0; x < W; ++x) { Sem(m, fuera, q, x); Sem(m, fuera, q, (H - 1) * W + x); }
        for (int y = 0; y < H; ++y) { Sem(m, fuera, q, y * W); Sem(m, fuera, q, y * W + W - 1); }
        while (q.Count > 0) {
            int i = q.Dequeue(); int x = i % W, y = i / W;
            if (x > 0) Sem(m, fuera, q, i - 1);
            if (x < W - 1) Sem(m, fuera, q, i + 1);
            if (y > 0) Sem(m, fuera, q, i - W);
            if (y < H - 1) Sem(m, fuera, q, i + W);
        }
        for (int i = 0; i < W * H; ++i) if (!m[i] && !fuera[i]) m[i] = true;
    }
    static void Sem(bool[] m, bool[] fuera, Queue<int> q, int i) { if (!m[i] && !fuera[i]) { fuera[i] = true; q.Enqueue(i); } }

    static void Etiquetar()
    {
        etiqueta = new int[W * H];
        int n = 0; var q = new Queue<int>();
        for (int s = 0; s < W * H; ++s) {
            if (!fg[s] || etiqueta[s] != 0) continue;
            ++n; etiqueta[s] = n; q.Enqueue(s);
            while (q.Count > 0) {
                int i = q.Dequeue(); int x = i % W, y = i / W;
                int[] v = { x > 0 ? i - 1 : -1, x < W - 1 ? i + 1 : -1, y > 0 ? i - W : -1, y < H - 1 ? i + W : -1 };
                foreach (int j in v) if (j >= 0 && fg[j] && etiqueta[j] == 0) { etiqueta[j] = n; q.Enqueue(j); }
            }
        }
    }

    static List<int[]> Componentes()
    {
        var d = new Dictionary<int, int[]>();
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            int e = etiqueta[y * W + x]; if (e == 0) continue;
            int[] c;
            if (!d.TryGetValue(e, out c)) { c = new[] { e, x, y, x, y, 0 }; d[e] = c; }
            if (x < c[1]) c[1] = x; if (y < c[2]) c[2] = y; if (x > c[3]) c[3] = x; if (y > c[4]) c[4] = y; c[5]++;
        }
        return new List<int[]>(d.Values);
    }

    // ---- las lineas de la malla dibujadas encima ----
    // Son finas (1-3 px), mas claras que su entorno y casi sin color. Las
    // barbas de las plumas tambien son finas y claras, pero tienen color
    // (verde, rojo) o son mas cortas: el umbral de croma deja casi todas.
    static void BorrarLineas()
    {
        float[] L = new float[W * H];
        for (int i = 0; i < W * H; ++i) L[i] = 0.299f * R[i] + 0.587f * G[i] + 0.114f * B[i];
        float[] ab = Apertura(L, 3);
        // La linea es blanco semitransparente sobre la pluma: SUBE la
        // luminancia y BAJA el croma respecto al entorno (media 9x9). Un
        // brillo de la propia pluma sube la luminancia pero conserva el croma.
        float[] mr = Caja(R, 4), mg = Caja(G, 4), mb = Caja(B, 4);
        bool[] linea = new bool[W * H];
        int n = 0;
        for (int i = 0; i < W * H; ++i) {
            if (!fg[i]) continue;
            float mx = Math.Max(R[i], Math.Max(G[i], B[i])), mn = Math.Min(R[i], Math.Min(G[i], B[i]));
            float croma = mx - mn;
            float cmx = Math.Max(mr[i], Math.Max(mg[i], mb[i])), cmn = Math.Min(mr[i], Math.Min(mg[i], mb[i]));
            float cromaEntorno = cmx - cmn;
            float th = L[i] - ab[i];
            bool gris = croma < 0.30f * mx + 6f;
            bool desatura = croma < 0.80f * cromaEntorno && cromaEntorno > 25f;
            if ((th > 10f && gris && L[i] > 70f) || (th > 14f && desatura)) { linea[i] = true; ++n; }
        }
        linea = Dilatar(linea, 2);    // el borde antialiasado de la linea tambien
        Console.WriteLine("pixeles de linea: " + n);
        // relleno: media de los no-linea en una ventana que crece
        float[] nr = (float[])R.Clone(), ng = (float[])G.Clone(), nbv = (float[])B.Clone();
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            int i = y * W + x; if (!linea[i] || !fg[i]) continue;
            for (int r = 3; r <= 9; r += 2) {
                float sr = 0, sg = 0, sb = 0; int c = 0;
                for (int dy = -r; dy <= r; ++dy) { int yy = y + dy; if (yy < 0 || yy >= H) continue;
                    for (int dx = -r; dx <= r; ++dx) { int xx = x + dx; if (xx < 0 || xx >= W) continue;
                        int j = yy * W + xx; if (linea[j] || !fg[j]) continue; sr += R[j]; sg += G[j]; sb += B[j]; ++c; } }
                if (c >= 6) { nr[i] = sr / c; ng[i] = sg / c; nbv[i] = sb / c; break; }
            }
        }
        R = nr; G = ng; B = nbv;
    }

    static float[] DesviacionLocal(float[] v, int r)
    {
        float[] m = Caja(v, r); float[] v2 = new float[W * H];
        for (int i = 0; i < W * H; ++i) v2[i] = v[i] * v[i];
        float[] m2 = Caja(v2, r); float[] o = new float[W * H];
        for (int i = 0; i < W * H; ++i) o[i] = (float)Math.Sqrt(Math.Max(0f, m2[i] - m[i] * m[i]));
        return o;
    }
    static float[] Caja(float[] v, int r)
    {
        float[] t = new float[W * H], o = new float[W * H];
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            double s = 0; int n = 0;
            for (int k = -r; k <= r; ++k) { int xx = x + k; if (xx < 0 || xx >= W) continue; s += v[y * W + xx]; ++n; }
            t[y * W + x] = (float)(s / n);
        }
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            double s = 0; int n = 0;
            for (int k = -r; k <= r; ++k) { int yy = y + k; if (yy < 0 || yy >= H) continue; s += t[yy * W + x]; ++n; }
            o[y * W + x] = (float)(s / n);
        }
        return o;
    }

    static float[] Apertura(float[] v, int r)
    {
        return MinMaxF(MinMaxF(v, r, true), r, false);
    }
    static float[] MinMaxF(float[] v, int r, bool mn)
    {
        float[] t = new float[W * H], o = new float[W * H];
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float m = v[y * W + x];
            for (int k = -r; k <= r; ++k) { int xx = x + k; if (xx < 0 || xx >= W) continue; float q = v[y * W + xx]; m = mn ? Math.Min(m, q) : Math.Max(m, q); }
            t[y * W + x] = m;
        }
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float m = t[y * W + x];
            for (int k = -r; k <= r; ++k) { int yy = y + k; if (yy < 0 || yy >= H) continue; float q = t[yy * W + x]; m = mn ? Math.Min(m, q) : Math.Max(m, q); }
            o[y * W + x] = m;
        }
        return o;
    }

    static Isla Recortar(string nombre, int[] c, bool opaca, int cx0 = 0, int cy0 = 0, int cx1 = 99999, int cy1 = 99999)
    {
        // c: la componente; cx0..cy1: recorte extra (dos islas que el cierre junto).
        int bx0 = 99999, by0 = 99999, bx1 = -1, by1 = -1;
        for (int y = Math.Max(c[2], cy0); y <= Math.Min(c[4], cy1); ++y) for (int x = Math.Max(c[1], cx0); x <= Math.Min(c[3], cx1); ++x) {
            int i = y * W + x; if (etiqueta[i] != c[0] || !fgFino[i]) continue;
            if (x < bx0) bx0 = x; if (y < by0) by0 = y; if (x > bx1) bx1 = x; if (y > by1) by1 = y;
        }
        var s = new Isla { nombre = nombre, x0 = bx0, y0 = by0, x1 = bx1, y1 = by1, opaca = opaca };
        int w = s.w, h = s.h;
        s.r = new float[w * h]; s.g = new float[w * h]; s.b = new float[w * h]; s.a = new float[w * h];
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int i = (y + s.y0) * W + x + s.x0, o = y * w + x;
            bool dentro = etiqueta[i] == c[0] && fgFino[i];
            s.r[o] = R[i]; s.g[o] = G[i]; s.b[o] = B[i]; s.a[o] = dentro ? 1f : 0f;
        }
        return s;
    }

    static Isla Clonar(Isla p)
    {
        var c = p.Copia();
        c.r = (float[])p.r.Clone(); c.g = (float[])p.g.Clone(); c.b = (float[])p.b.Clone(); c.a = (float[])p.a.Clone();
        return c;
    }

    static Isla Procedural(string nombre, int w, int h, bool opaca, Func<int, int, float[]> f)
    {
        var s = new Isla { nombre = nombre, x0 = 0, y0 = 0, x1 = w - 1, y1 = h - 1, opaca = opaca, escala = 1f };
        s.r = new float[w * h]; s.g = new float[w * h]; s.b = new float[w * h]; s.a = new float[w * h];
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { var c = f(x, y); int o = y * w + x; s.r[o] = c[0]; s.g[o] = c[1]; s.b[o] = c[2]; s.a[o] = 1; }
        return s;
    }

    static double Ruido(double x, double y)
    {
        int xi = (int)Math.Floor(x), yi = (int)Math.Floor(y); double fx = x - xi, fy = y - yi;
        Func<int, int, double> h = (a, b) => { uint n = (uint)(a * 374761393 + b * 668265263); n = (n ^ (n >> 13)) * 1274126177u; return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0; };
        double sx = fx * fx * (3 - 2 * fx), sy = fy * fy * (3 - 2 * fy);
        double a0 = h(xi, yi) + (h(xi + 1, yi) - h(xi, yi)) * sx, a1 = h(xi, yi + 1) + (h(xi + 1, yi + 1) - h(xi, yi + 1)) * sx;
        return a0 + (a1 - a0) * sy;
    }

    static void LandmarksAla(Isla a, out float hx, out float hy, out float px, out float py)
    {
        // Hombro: el borde derecho de la isla (ala izquierda vista por arriba,
        // el cuerpo queda a la derecha). Punta: el pixel mas lejano del hombro.
        int w = a.w, h = a.h;
        float sy = 0; int n = 0; int maxX = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (a.a[y * w + x] > 0 && x > maxX) maxX = x;
        for (int y = 0; y < h; ++y) for (int x = maxX - 40; x <= maxX; ++x) if (x >= 0 && a.a[y * w + x] > 0) { sy += y; ++n; }
        hx = a.x0 + maxX - 30; hy = a.y0 + sy / Math.Max(1, n);
        float best = 0; px = hx; py = hy;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            if (a.a[y * w + x] <= 0) continue;
            float dx = a.x0 + x - hx, dy = a.y0 + y - hy, d = dx * dx + dy * dy;
            if (d > best) { best = d; px = a.x0 + x; py = a.y0 + y; }
        }
    }

    // El ala girada por todo el golpe alrededor del hombro. Un aleteo es casi
    // senoidal: el ala pasa mas tiempo cerca de los extremos (donde se frena y
    // da la vuelta) que en el centro, asi que cada angulo pesa 1/sqrt(1-s^2).
    // Resultado: un abanico translucido con los bordes mas marcados, que es lo
    // que se ve de un colibri real a 1/60 s de exposicion.
    static Isla Borron(Isla ala, float hx, float hy, float px, float py, float amplitudGrados, float escala)
    {
        float dx = px - hx, dy = py - hy; float L = (float)Math.Sqrt(dx * dx + dy * dy);
        float eje = (float)Math.Atan2(dy, dx);
        float A = amplitudGrados * (float)Math.PI / 180f;
        int cw = (int)Math.Ceiling(L * 1.02f), ch = (int)Math.Ceiling(2 * L * Math.Sin(A) + 8);
        // Lienzo en la resolucion de la fuente; luego se escala con 'escala'.
        var s = new Isla { nombre = "borron", x0 = 0, y0 = 0, x1 = cw - 1, y1 = ch - 1, opaca = false, escala = escala };
        s.r = new float[cw * ch]; s.g = new float[cw * ch]; s.b = new float[cw * ch]; s.a = new float[cw * ch];
        const int N = 48;
        float[] ang = new float[N], peso = new float[N]; float sp = 0;
        for (int k = 0; k < N; ++k) {
            float t = (k + 0.5f) / N * 2f - 1f;          // -1..1
            ang[k] = t * A;
            peso[k] = 1f / (float)Math.Sqrt(Math.Max(0.06f, 1f - t * t)); sp += peso[k];
        }
        for (int k = 0; k < N; ++k) peso[k] /= sp;
        float pivY = ch * 0.5f;
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
            float rx = x, ry = y - pivY;
            float r = (float)Math.Sqrt(rx * rx + ry * ry); float th = (float)Math.Atan2(ry, rx);
            float ar = 0, ag = 0, abv = 0, aa = 0;
            for (int k = 0; k < N; ++k) {
                float a = th - ang[k] + eje;
                float sxp = hx + r * (float)Math.Cos(a), syp = hy + r * (float)Math.Sin(a);
                int ix = (int)sxp - ala.x0, iy = (int)syp - ala.y0;
                if (ix < 0 || iy < 0 || ix >= ala.w || iy >= ala.h) continue;
                int o = iy * ala.w + ix; float al = ala.a[o];
                if (al <= 0) continue;
                ar += ala.r[o] * al * peso[k]; ag += ala.g[o] * al * peso[k]; abv += ala.b[o] * al * peso[k]; aa += al * peso[k];
            }
            int q = y * cw + x;
            if (aa > 0) { s.r[q] = ar / aa; s.g[q] = ag / aa; s.b[q] = abv / aa; }
            s.a[q] = Math.Min(1f, aa * 1.15f);
        }
        return s;
    }

    // El ala PLEGADA. La lamina solo trae el ala abierta; plegada, un colibri
    // muestra una hoja estrecha: las primarias apiladas a lo largo del borde
    // de ataque, con las cobertoras verdes en la raiz. Se toma una franja de
    // la lamina a lo largo del borde de ataque (raiz -> punta) y se recorta con
    // una silueta de hoja (ancha en la raiz, afilada en la punta), opaca dentro:
    // sin los dientes de las plumas abiertas.
    const float PLEGADA_ARRIBA = 14f, PLEGADA_ANCHO = 118f;   // px de la fuente (ESTIMADO a ojo)
    static Isla AlaPlegada(Isla ala, float px, float py, out float rx, out float ry)
    {
        int w = ala.w, h = ala.h;
        // raiz del borde de ataque: el pixel mas alto de la columna a 70 px del borde derecho
        int maxX = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (ala.a[y * w + x] > 0 && x > maxX) maxX = x;
        int cx = maxX - 70, top = 0;
        for (int y = 0; y < h; ++y) if (ala.a[y * w + cx] > 0) { top = y; break; }
        rx = ala.x0 + cx; ry = ala.y0 + top;
        float ax = px - rx, ay = py - ry; float L = (float)Math.Sqrt(ax * ax + ay * ay); ax /= L; ay /= L;
        float nx = -ay, ny = ax; if (ny < 0) { nx = -nx; ny = -ny; }       // hacia el borde de fuga (abajo)
        int cw = (int)Math.Ceiling(L), ch = (int)Math.Ceiling(PLEGADA_ARRIBA + PLEGADA_ANCHO);
        var s = new Isla { nombre = "ala_plegada", x0 = 0, y0 = 0, x1 = cw - 1, y1 = ch - 1, opaca = false, escala = ESCALA };
        s.r = new float[cw * ch]; s.g = new float[cw * ch]; s.b = new float[cw * ch]; s.a = new float[cw * ch];
        for (int y = 0; y < ch; ++y) for (int x = 0; x < cw; ++x) {
            float sd = x / (float)cw;                                       // 0 raiz .. 1 punta
            float t = y - PLEGADA_ARRIBA;                                    // 0 = borde de ataque
            float abajo = PLEGADA_ANCHO * (float)Math.Pow(1.0 - sd, 1.35) * Math.Min(1f, 0.55f + sd * 4f);
            float arriba = -PLEGADA_ARRIBA * (1f - sd);
            bool dentro = t <= abajo && t >= arriba;
            int q = y * cw + x;
            s.a[q] = dentro ? 1f : 0f;
            // muestreo: si cae fuera del ala abierta, se acerca al borde de ataque hasta dar con pluma
            for (float tt = Math.Max(t, 0f); tt >= -PLEGADA_ARRIBA; tt -= 3f) {
                int ix = (int)(rx + ax * x + nx * tt) - ala.x0, iy = (int)(ry + ay * x + ny * tt) - ala.y0;
                if (ix < 0 || iy < 0 || ix >= w || iy >= h) continue;
                int o = iy * w + ix; if (ala.a[o] <= 0) continue;
                s.r[q] = ala.r[o]; s.g[q] = ala.g[o]; s.b[q] = ala.b[o]; break;
            }
            if (s.r[q] == 0 && s.g[q] == 0 && s.b[q] == 0) { s.r[q] = 92; s.g[q] = 82; s.b[q] = 72; }
        }
        return s;
    }

    static float[] PerfilCuerpo(Isla c, out float cy)
    {
        // Semiancho de la isla (en px de la fuente) cada 16 px de x, y la
        // linea media (la isla es simetrica: dorsal y ventral desdoblados).
        int w = c.w, h = c.h;
        int n = (w + 15) / 16; float[] p = new float[n];
        double sMed = 0; int nMed = 0;
        for (int k = 0; k < n; ++k) {
            int x = Math.Min(w - 1, k * 16 + 8);
            int top = -1, bot = -1;
            for (int y = 0; y < h; ++y) if (c.a[y * w + x] > 0) { if (top < 0) top = y; bot = y; }
            if (top >= 0) { p[k] = (bot - top) * 0.5f; sMed += c.y0 + (top + bot) * 0.5; ++nMed; }
        }
        cy = (float)(sMed / Math.Max(1, nMed));
        return p;
    }

    // ---- dimorfismo ----
    static float Lum(float r, float g, float b) { return 0.299f * r + 0.587f * g + 0.114f * b; }

    // HEMBRA Y JOVEN: "partes inferiores blanco grisaceas (sin tonos
    // anaranjados marcados)". La gorguera roja de la cabeza y la mancha oscura
    // de la garganta en el cuerpo pasan a blanco grisaceo; se conserva la
    // luminancia relativa de cada escama, que da las motitas.
    static void GargantaHembra(Isla cab, Isla cuerpo)
    {
        int w = cab.w, h = cab.h;
        float[] m = new float[w * h];
        for (int i = 0; i < w * h; ++i) {
            if (cab.a[i] <= 0) continue;
            float r = cab.r[i], g = cab.g[i], b = cab.b[i];
            bool rojo = r > 40 && r > 1.25f * g && r > 0.95f * b;
            m[i] = rojo ? 1f : 0f;
        }
        m = Suavizar(m, w, h, 4);
        Blanquear(cab, m, 222f, 219f, 211f);
        // La garganta del cuerpo (vista ventral, junto al cuello): oscura y
        // sin color. Se busca solo cerca del cuello.
        int wc = cuerpo.w, hc = cuerpo.h;
        float[] mc = new float[wc * hc];
        for (int y = 0; y < hc; ++y) for (int x = 0; x < wc; ++x) {
            int sx = cuerpo.x0 + x; if (sx < 985 || sx > 1125) continue;
            int i = y * wc + x; if (cuerpo.a[i] <= 0) continue;
            if (Lum(cuerpo.r[i], cuerpo.g[i], cuerpo.b[i]) < 120f) mc[i] = 1f;
        }
        mc = Suavizar(mc, wc, hc, 5);
        Blanquear(cuerpo, mc, 214f, 210f, 202f);
    }

    static void Blanquear(Isla s, float[] m, float tr, float tg, float tb)
    {
        int n = s.w * s.h;
        double sl = 0; int c = 0;
        for (int i = 0; i < n; ++i) if (m[i] > 0.5f) { sl += Lum(s.r[i], s.g[i], s.b[i]); ++c; }
        float media = (float)(sl / Math.Max(1, c));
        for (int i = 0; i < n; ++i) {
            if (m[i] <= 0) continue;
            float l = Lum(s.r[i], s.g[i], s.b[i]);
            float k = 0.84f + 0.30f * (l - media) / Math.Max(30f, media);   // motitas: la sombra de cada escama
            k = Math.Max(0.45f, Math.Min(1.08f, k));
            float nr = tr * k, ng = tg * k, nb = tb * k;
            s.r[i] += (nr - s.r[i]) * m[i]; s.g[i] += (ng - s.g[i]) * m[i]; s.b[i] += (nb - s.b[i]) * m[i];
        }
    }

    // MACHO: cola oscura, ahorquillada, SIN puntas blancas (las puntas blancas
    // de la lamina son de hembra). Se oscurecen las puntas claras y se recorta
    // una horquilla poco profunda en el centro.
    static void ColaMacho(Isla c)
    {
        int w = c.w, h = c.h;
        int fondo = 0;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) if (c.a[y * w + x] > 0) fondo = Math.Max(fondo, y);
        float[] m = new float[w * h];
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            int i = y * w + x; if (c.a[i] <= 0 || y < fondo - 190) continue;
            float r = c.r[i], g = c.g[i], b = c.b[i];
            float mx = Math.Max(r, Math.Max(g, b)), mn = Math.Min(r, Math.Min(g, b));
            if (Lum(r, g, b) > 92f && mx - mn < 40f) m[i] = 1f;
        }
        m = Suavizar(m, w, h, 3);
        for (int i = 0; i < w * h; ++i) {
            if (m[i] <= 0) continue;
            float l = Lum(c.r[i], c.g[i], c.b[i]) / 255f;
            float nr = 34 + 30 * l, ng = 30 + 26 * l, nb = 40 + 34 * l;    // negro violaceo de las rectrices
            c.r[i] += (nr - c.r[i]) * m[i]; c.g[i] += (ng - c.g[i]) * m[i]; c.b[i] += (nb - c.b[i]) * m[i];
        }
        // horquilla: V centrada, 10 % del alto
        float cx = w * 0.5f; float prof = h * 0.10f;
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            float d = Math.Abs(x - cx) / (w * 0.22f);
            if (d < 1f && y > fondo - prof * (1f - d)) c.a[y * w + x] = 0f;
        }
    }

    static float[] Suavizar(float[] m, int w, int h, int r)
    {
        float[] t = new float[w * h], o = new float[w * h];
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float s = 0; int n = 0; for (int k = -r; k <= r; ++k) { int xx = x + k; if (xx < 0 || xx >= w) continue; s += m[y * w + xx]; ++n; } t[y * w + x] = s / n; }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float s = 0; int n = 0; for (int k = -r; k <= r; ++k) { int yy = y + k; if (yy < 0 || yy >= h) continue; s += t[yy * w + x]; ++n; } o[y * w + x] = s / n; }
        return o;
    }

    // ---- empaquetado en estantes ----
    static void Empaquetar(List<Isla> p)
    {
        const int MARGEN = 6;
        var orden = new List<Isla>(p);
        orden.Sort((a, b) => ((int)(b.h * b.escala)).CompareTo((int)(a.h * a.escala)));
        int x = MARGEN, y = MARGEN, alto = 0;
        foreach (var s in orden) {
            s.aw = (int)Math.Ceiling(s.w * s.escala); s.ah = (int)Math.Ceiling(s.h * s.escala);
            if (x + s.aw + MARGEN > LADO) { x = MARGEN; y += alto + 2 * MARGEN; alto = 0; }
            s.ax = x; s.ay = y; x += s.aw + 2 * MARGEN; alto = Math.Max(alto, s.ah);
            if (y + s.ah > LADO) throw new Exception("el atlas no cabe en " + LADO);
        }
    }

    static byte[] Componer(IEnumerable<Isla> piezas)
    {
        byte[] o = new byte[LADO * LADO * 4];
        foreach (var s in piezas) {
            // reduccion por caja ponderada por alfa
            int aw = s.aw, ah = s.ah;
            float[] r = new float[aw * ah], g = new float[aw * ah], b = new float[aw * ah], a = new float[aw * ah];
            float inv = 1f / s.escala;
            for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
                int sx0 = (int)(x * inv), sy0 = (int)(y * inv), sx1 = Math.Min(s.w, (int)((x + 1) * inv)), sy1 = Math.Min(s.h, (int)((y + 1) * inv));
                if (sx1 <= sx0) sx1 = Math.Min(s.w, sx0 + 1); if (sy1 <= sy0) sy1 = Math.Min(s.h, sy0 + 1);
                float sr = 0, sg = 0, sb = 0, sa = 0; int n = 0;
                for (int yy = sy0; yy < sy1; ++yy) for (int xx = sx0; xx < sx1; ++xx) { int i = yy * s.w + xx; float al = s.a[i]; sr += s.r[i] * al; sg += s.g[i] * al; sb += s.b[i] * al; sa += al; ++n; }
                int q = y * aw + x;
                if (sa > 0) { r[q] = sr / sa; g[q] = sg / sa; b[q] = sb / sa; }
                a[q] = n > 0 ? sa / n : 0;
            }
            // relleno de color hacia afuera (para el mipmap y, en las piezas
            // opacas, para cubrir lo que la malla muestree fuera de la isla)
            bool[] lleno = new bool[aw * ah];
            for (int i = 0; i < aw * ah; ++i) lleno[i] = a[i] > 0.02f;
            for (int it = 0; it < 400; ++it) {
                bool cambio = false; var nuevos = new List<int>();
                for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
                    int i = y * aw + x; if (lleno[i]) continue;
                    float sr = 0, sg = 0, sb = 0; int n = 0;
                    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
                        int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= aw || yy >= ah) continue;
                        int j = yy * aw + xx; if (!lleno[j]) continue; sr += r[j]; sg += g[j]; sb += b[j]; ++n;
                    }
                    if (n > 0) { r[i] = sr / n; g[i] = sg / n; b[i] = sb / n; nuevos.Add(i); cambio = true; }
                }
                foreach (int i in nuevos) lleno[i] = true;
                if (!cambio) break;
            }
            for (int y = 0; y < ah; ++y) for (int x = 0; x < aw; ++x) {
                int q = y * aw + x, d = ((s.ay + y) * LADO + s.ax + x) * 4;
                o[d] = B8(r[q]); o[d + 1] = B8(g[q]); o[d + 2] = B8(b[q]);
                float al = s.opaca ? 1f : a[q];
                o[d + 3] = B8(al * 255f);
            }
            // borde de 4 px con el color del borde (alfa 0 en las tarjetas)
            for (int y = -4; y < ah + 4; ++y) for (int x = -4; x < aw + 4; ++x) {
                if (x >= 0 && y >= 0 && x < aw && y < ah) continue;
                int X = s.ax + x, Y = s.ay + y; if (X < 0 || Y < 0 || X >= LADO || Y >= LADO) continue;
                int cx = Math.Max(0, Math.Min(aw - 1, x)), cy = Math.Max(0, Math.Min(ah - 1, y));
                int q = cy * aw + cx, d = (Y * LADO + X) * 4;
                o[d] = B8(r[q]); o[d + 1] = B8(g[q]); o[d + 2] = B8(b[q]); o[d + 3] = s.opaca ? (byte)255 : (byte)0;
            }
        }
        return o;
    }

    static void EscribirSalidas(string raiz, string salida, List<Isla> piezas, float hx, float hy, float px, float py, float cy, float[] perfil, Isla cuerpo)
    {
        var js = new StringBuilder();
        js.Append("{\n  \"_meta\": \"GENERADO por tools/colibri/ConstruirGargantaRubi.ps1 desde la lamina del usuario (AI simulator/Mamiferos/Colibris/Colibrí garganta rubí Texture map.webp). No editar a mano.\",\n");
        js.Append("  \"texturas\": [\"garganta_rubi_atlas_macho.png\", \"garganta_rubi_atlas_hembra.png\"],\n");
        js.Append("  \"px\": [" + LADO + ", " + LADO + "],\n  \"origen_uv\": \"arriba-izquierda en este JSON; los OBJ usan 1 - v\",\n  \"piezas\": {\n");
        var h = new StringBuilder();
        h.Append("#pragma once\n// ============================================================================\n");
        h.Append("// ⭐ GENERADO por tools/colibri/ConstruirGargantaRubi.ps1 (AtlasGargantaRubi.cs).\n");
        h.Append("// No editar a mano: se reescribe al reconstruir el atlas. Lo usa\n// ColibriGargantaRubiModelo3D.h para llevar cada punto de la lamina del\n// usuario (px de la fuente, 2048x2048) a la UV del atlas del motor.\n");
        h.Append("// ============================================================================\n\nnamespace Fauna { namespace ColibriGargantaRubi { namespace AtlasGenerado {\n\n");
        h.Append("constexpr int LADO_PX = " + LADO + ";\n\n");
        h.Append("// Una isla: su caja en la fuente, la escala y donde quedo en el atlas.\nstruct Isla { float srcX0, srcY0, srcX1, srcY1, escala, ax, ay, aw, ah; };\n\n");
        for (int k = 0; k < piezas.Count; ++k) {
            var s = piezas[k];
            js.Append(string.Format(CultureInfo.InvariantCulture, "    \"{0}\": {{ \"uv\": [{1:0.######}, {2:0.######}, {3:0.######}, {4:0.######}], \"px\": [{5}, {6}, {7}, {8}], \"fuente_px\": [{9}, {10}, {11}, {12}], \"escala\": {13}, \"opaca\": {14} }}{15}\n",
                s.nombre, s.ax / (float)LADO, s.ay / (float)LADO, (s.ax + s.aw) / (float)LADO, (s.ay + s.ah) / (float)LADO, s.ax, s.ay, s.aw, s.ah,
                s.x0, s.y0, s.x1, s.y1, INV(s.escala), s.opaca ? "true" : "false", k + 1 < piezas.Count ? "," : ""));
            h.Append(string.Format(CultureInfo.InvariantCulture, "constexpr Isla {0} = {{ {1}.0f, {2}.0f, {3}.0f, {4}.0f, {5}f, {6}.0f, {7}.0f, {8}.0f, {9}.0f }};\n",
                s.nombre.ToUpperInvariant(), s.x0, s.y0, s.x1 + 1, s.y1 + 1, INV(s.escala), s.ax, s.ay, s.aw, s.ah));
        }
        js.Append("  },\n");
        js.Append(string.Format(CultureInfo.InvariantCulture, "  \"ala_hombro_px\": [{0}, {1}], \"ala_punta_px\": [{2}, {3}],\n  \"cuerpo_linea_media_y_px\": {4},\n", INV(hx), INV(hy), INV(px), INV(py), INV(cy)));
        js.Append("  \"cuerpo_semiancho_px_cada_16\": [");
        for (int k = 0; k < perfil.Length; ++k) js.Append((k > 0 ? ", " : "") + INV(perfil[k]));
        js.Append("]\n}\n");
        File.WriteAllText(Path.Combine(salida, "garganta_rubi_atlas.json"), js.ToString(), new UTF8Encoding(false));

        h.Append(string.Format(CultureInfo.InvariantCulture, "\n// Ala izquierda: el hombro (pivote) y la punta, en px de la fuente.\nconstexpr float ALA_HOMBRO_X = {0}f, ALA_HOMBRO_Y = {1}f, ALA_PUNTA_X = {2}f, ALA_PUNTA_Y = {3}f;\n", INV(hx), INV(hy), INV(px), INV(py)));
        h.Append("// El borron: lienzo con el hombro en (0, alto/2) y el ala apuntando a +x;\n// amplitud de +-60 grados (ESTIMADO: golpe de ~120 grados en vuelo estacionario).\nconstexpr float BORRON_AMPLITUD_GRADOS = 60.0f;\n");
        h.Append("// El ala plegada: lienzo con la raiz del borde de ataque en (0, ARRIBA) y la punta en (ancho, ARRIBA).\n");
        h.Append(string.Format(CultureInfo.InvariantCulture, "constexpr float PLEGADA_ARRIBA_PX = {0}f;\n", INV(PLEGADA_ARRIBA)));
        h.Append(string.Format(CultureInfo.InvariantCulture, "\n// Cuerpo desdoblado: linea media y semiancho de la isla cada 16 px de x.\nconstexpr float CUERPO_LINEA_MEDIA_Y = {0}f;\nconstexpr int CUERPO_PERFIL_N = {1};\nconstexpr float CUERPO_PERFIL_PASO = 16.0f;\nconstexpr float CUERPO_PERFIL[CUERPO_PERFIL_N] = {{\n", INV(cy), perfil.Length));
        for (int k = 0; k < perfil.Length; ++k) h.Append((k % 12 == 0 ? "    " : "") + INV(perfil[k]) + "f," + (k % 12 == 11 ? "\n" : " "));
        h.Append("\n};\n\n}}} // namespace Fauna::ColibriGargantaRubi::AtlasGenerado\n");
        File.WriteAllText(Path.Combine(raiz, "AI simulator", "Mamiferos", "Colibris", "ColibriGargantaRubiAtlas.h"), h.ToString().Replace("\r\n", "\n"), new UTF8Encoding(false));
    }
}
