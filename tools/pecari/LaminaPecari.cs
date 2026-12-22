// ============================================================================
// ⭐ EL ATLAS DEL PECARI A PARTIR DE LA LAMINA DEL USUARIO (2026-12-17)
// ============================================================================
// PEDIDO: "has que el pecari tenga este texture map" (lamina "Pecari tajacu
// texture map.webp") y, despues, "ahora anade otro, el Pecari de labios
// blancos" (lamina "Pecari de labios blancos texture map.webp"). Las dos son la
// MISMA hoja de referencia de 2048x2048 con las mismas islas rotuladas:
//   HEAD (cara de frente desdoblada en abanico alrededor del hocico),
//   SNOUT (disco), LIPS, 2 orejas, cola, pezuna, BODY DORSAL, BODY VENTRAL,
//   FORELEGS x2, HIND LEGS x2 y 3 muestras de cerdas.
// MEDIDO sobre las dos: fondo gris liso (48-52, 48-53, 48-49), malla de alambre
// blanca de 2-3 px dibujada ENCIMA del pelo, contorno de cada isla y rotulos.
// No son UV reales: el modelo del juego es una malla generada (AnimalMalla.h),
// asi que aqui se RECORTA cada isla, se le quita la malla de alambre (repintado
// por difusion, sin tocar ojos ni fosas), se reempaqueta en un atlas pequeno y
// se escribe una tabla C++ (src/fauna/PecariAtlasDatos.h) con donde quedo cada
// isla y la forma de su borde. src/fauna/PecariTextura.h usa esa tabla para dar
// a cada esquina de triangulo de la malla su coordenada dentro de la isla que
// le toca.
//
// Es C# 5 (.NET Framework) para que PowerShell lo compile sin instalar nada, y
// el .webp lo lee WIC (el decodificador de Windows), igual que la herramienta
// de los colibries (tools/colibri_pico_ancho/Limpieza.cs, de la que sale el
// detector de lineas de malla).
// ============================================================================

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public static class LaminaPecari
{
    // ------------------------------------------------------------------------
    // LAS ISLAS DE LA LAMINA (coordenadas de la hoja de 2048, MEDIDAS con una
    // rejilla sobre las dos laminas: la composicion es identica)
    // ------------------------------------------------------------------------
    // tipo: 0 = FILAS (se guarda el borde izquierdo/derecho de cada fila),
    //       1 = COLUMNAS (borde de arriba/abajo de cada columna),
    //       2 = RADIAL (borde en 64 direcciones desde un centro),
    //       3 = PLANA (solo el rectangulo).
    // El rectangulo de busqueda es holgado pero no toca otra isla ni un rotulo
    // grande; dentro se queda la mancha mayor.
    public class Def
    {
        public string Nombre; public int X0, Y0, X1, Y1; public int Tipo;
        public double Cx, Cy;           // centro (RADIAL), en px de la lamina
        public double[] Marcas;         // marcas en px de la lamina (pares x,y)
        public int[][] Proteger;        // circulos (x,y,r) que no se repintan
        public Def(string n, int x0, int y0, int x1, int y1, int tipo) { Nombre = n; X0 = x0; Y0 = y0; X1 = x1; Y1 = y1; Tipo = tipo; Marcas = new double[0]; Proteger = new int[0][]; }
    }

    public static List<Def> Islas()
    {
        var L = new List<Def>();
        // 0 CABEZA: centro = el hocico (590,535); marcas = ojo izq. de la imagen,
        // ojo der. de la imagen. MEDIDO en la rejilla: ojos en (385,335) y
        // (790,335), radio ~30 px; el morro rosado mide ~68 px de radio.
        var cab = new Def("CABEZA", 20, 140, 1135, 628, 2); cab.Cx = 590; cab.Cy = 535;
        cab.Marcas = new double[] { 385, 335, 790, 335, 30, 68 };
        cab.Proteger = new[] { new[] { 385, 335, 34 }, new[] { 790, 335, 34 } };
        L.Add(cab);
        // 1 DISCO del hocico (vista de frente): centro (1345,265); fosas en
        // (1305,255) y (1385,255).
        var dis = new Def("DISCO", 1195, 140, 1495, 390, 2); dis.Cx = 1345; dis.Cy = 262;
        dis.Marcas = new double[] { 1303, 255, 1387, 255 };
        dis.Proteger = new[] { new[] { 1303, 255, 26 }, new[] { 1387, 255, 26 } };
        L.Add(dis);
        // 2 LABIOS (boca vista de lado).
        L.Add(new Def("LABIOS", 1575, 140, 1975, 345, 3));
        // 3-4 OREJAS (la de la izquierda de la imagen y la de la derecha).
        L.Add(new Def("OREJA_I", 1150, 455, 1338, 680, 0));
        L.Add(new Def("OREJA_D", 1342, 455, 1530, 680, 0));
        // 5 COLA, 6 PEZUNA (la pezuna de frente, con los dos dedos que apoyan).
        L.Add(new Def("COLA", 1590, 460, 1690, 680, 0));
        L.Add(new Def("PEZUNA", 1740, 435, 1985, 680, 0));
        // 7 DORSAL: el animal visto desde arriba, hocico a la IZQUIERDA. Marcas:
        // x del hocico, de la nuca (base de las orejas), del collar en la linea
        // media, de la glandula, de la grupa; y de la linea media.
        var dor = new Def("DORSAL", 25, 700, 1006, 1340, 1);
        dor.Marcas = new double[] { 45, 1020, 390, 1020, 552, 1020, 865, 1020, 1000, 1020 };
        L.Add(dor);
        // 8 VENTRAL: desde abajo, hocico a la DERECHA. Marcas: x del hocico, de los
        // munones de las patas delanteras y traseras y de la grupa (MEDIDO).
        var ven = new Def("VENTRAL", 1020, 695, 2015, 1345, 1);
        ven.Marcas = new double[] { 2000, 1022, 1600, 1022, 1220, 1022, 1032, 1022 };
        L.Add(ven);
        // 9-12 PATAS: delantera izq./der. de la imagen, trasera izq./der.
        L.Add(new Def("PATA_DI", 60, 1360, 385, 1975, 0));
        L.Add(new Def("PATA_DD", 395, 1360, 725, 1975, 0));
        L.Add(new Def("PATA_TI", 800, 1355, 1165, 1985, 0));
        L.Add(new Def("PATA_TD", 1175, 1355, 1545, 1985, 0));
        // 13 CERDAS: la primera muestra (sal y pimienta) para la crin dorsal.
        L.Add(new Def("CERDAS", 1615, 1330, 1745, 1455, 3));
        return L;
    }

    // Rotulos de la lamina (x0,y0,x1,y1 en px de 2048): titulo, HEAD..., SNOUT...,
    // BODY (DORSAL), BODY (VENTRAL), BRISTLE..., FORELEGS, HIND LEGS.
    static readonly int[][] Rotulos = {
        new[] { 20, 20, 1140, 125 }, new[] { 70, 605, 300, 650 }, new[] { 1420, 378, 1745, 420 },
        new[] { 70, 1155, 290, 1212 }, new[] { 1755, 1155, 1985, 1212 }, new[] { 1650, 1458, 1960, 1505 },
        new[] { 320, 1965, 475, 2010 }, new[] { 1090, 1965, 1250, 2010 } };

    // ------------------------------------------------------------------------
    public static int W, H;
    public static byte[] Px;          // BGRA de la lamina
    public static int BgR, BgG, BgB;
    public static string Informe = "";

    public static byte[] LeerImagen(string ruta, out int w, out int h)
    {
        using (var fs = File.OpenRead(ruta))
        {
            var dec = BitmapDecoder.Create(fs, BitmapCreateOptions.PreservePixelFormat, BitmapCacheOption.OnLoad);
            BitmapSource f = dec.Frames[0];
            if (f.Format != PixelFormats.Bgra32) f = new FormatConvertedBitmap(f, PixelFormats.Bgra32, null, 0);
            w = f.PixelWidth; h = f.PixelHeight;
            var buf = new byte[w * h * 4];
            f.CopyPixels(buf, w * 4, 0);
            return buf;
        }
    }
    public static void GuardarPNG(string ruta, byte[] bgra, int w, int h)
    {
        var bs = BitmapSource.Create(w, h, 96, 96, PixelFormats.Bgra32, null, bgra, w * 4);
        var enc = new PngBitmapEncoder(); enc.Frames.Add(BitmapFrame.Create(bs));
        using (var o = File.Create(ruta)) enc.Save(o);
    }

    static int L(int i) { return (Px[i] * 114 + Px[i + 1] * 587 + Px[i + 2] * 299) / 1000; }
    static int Mn(int i) { return Math.Min(Px[i], Math.Min(Px[i + 1], Px[i + 2])); }

    // ------------------------------------------------------------------------
    // MASCARA DE UNA ISLA dentro de su rectangulo
    // ------------------------------------------------------------------------
    // Pintura = lo que se aparta del gris del fondo. PERO el pelo "sal y
    // pimienta" es GRIS NEUTRO como el fondo: la primera version (umbral de
    // color solo) se quedaba con el collar y perdia el lomo entero. MEDIDO: el
    // fondo es plano (+-3 por canal) y el pelo, aunque sea gris, tiene en
    // cualquier ventana de 5x5 algun pixel que se aparta mas de 18 (una cerda
    // oscura o clara). Se marca "pintura" a los pixeles que se apartan y se
    // dilata 2 px; las lineas de malla (gris claro NEUTRO, con su borde
    // suavizado) no cuentan como pintura. Despues una apertura de radio 4
    // borra lo que quede de malla y rotulos fuera del pelo, se queda la mancha
    // conexa mayor y se rellenan sus agujeros.
    static bool[] Mascara(Def d, out int bx0, out int by0, out int bx1, out int by1)
    {
        int w = d.X1 - d.X0, h = d.Y1 - d.Y0;
        var m = new bool[w * h];
        int bgL = (BgB * 114 + BgG * 587 + BgR * 299) / 1000;
        // Candidato a linea: gris neutro mas claro que el fondo. Pero el disco
        // del hocico y el pelo gris de las patas del de labios blancos TAMBIEN
        // son gris neutro claro (MEDIDO: la mascara les abria agujeros). La
        // diferencia es el GROSOR: la linea mide 2-3 px; una zona de pintura,
        // decenas. Se queda como linea solo lo que una apertura de radio 2 borra.
        var cand = new bool[w * h];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        {
            int i = ((d.Y0 + y) * W + d.X0 + x) * 4;
            int mx = Math.Max(Px[i], Math.Max(Px[i + 1], Px[i + 2])), mn = Math.Min(Px[i], Math.Min(Px[i + 1], Px[i + 2]));
            cand[y * w + x] = mx - mn < 14 && L(i) > bgL + 8;
        }
        var ancho = Abrir(cand, w, h, 2);
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        {
            int i = ((d.Y0 + y) * W + d.X0 + x) * 4;
            bool linea = cand[y * w + x] && !ancho[y * w + x];
            int dif = Math.Abs(Px[i] - BgB) + Math.Abs(Px[i + 1] - BgG) + Math.Abs(Px[i + 2] - BgR);
            m[y * w + x] = !linea && dif > 18;
        }
        m = Dil(m, w, h, 2);
        m = Abrir(m, w, h, 4);
        // mancha mayor (4-vecindad)
        var lab = new int[w * h]; int mejor = 0, mejorN = 0, n = 0;
        var pila = new Stack<int>();
        for (int p = 0; p < w * h; p++)
        {
            if (!m[p] || lab[p] != 0) continue;
            n++; int cuenta = 0; pila.Push(p); lab[p] = n;
            while (pila.Count > 0)
            {
                int q = pila.Pop(); cuenta++; int x = q % w, y = q / w;
                if (x > 0 && m[q - 1] && lab[q - 1] == 0) { lab[q - 1] = n; pila.Push(q - 1); }
                if (x < w - 1 && m[q + 1] && lab[q + 1] == 0) { lab[q + 1] = n; pila.Push(q + 1); }
                if (y > 0 && m[q - w] && lab[q - w] == 0) { lab[q - w] = n; pila.Push(q - w); }
                if (y < h - 1 && m[q + w] && lab[q + w] == 0) { lab[q + w] = n; pila.Push(q + w); }
            }
            if (cuenta > mejorN) { mejorN = cuenta; mejor = n; }
        }
        for (int p = 0; p < w * h; p++) m[p] = lab[p] == mejor;
        // agujeros: lo que no es isla y no se alcanza desde el borde
        var fuera = new bool[w * h];
        for (int x = 0; x < w; x++) { pila.Push(x); pila.Push((h - 1) * w + x); }
        for (int y = 0; y < h; y++) { pila.Push(y * w); pila.Push(y * w + w - 1); }
        while (pila.Count > 0)
        {
            int q = pila.Pop(); if (fuera[q] || m[q]) continue; fuera[q] = true; int x = q % w, y = q / w;
            if (x > 0) pila.Push(q - 1); if (x < w - 1) pila.Push(q + 1); if (y > 0) pila.Push(q - w); if (y < h - 1) pila.Push(q + w);
        }
        bx0 = w; by0 = h; bx1 = 0; by1 = 0;
        for (int p = 0; p < w * h; p++)
        {
            m[p] = !fuera[p];
            if (!m[p]) continue;
            int x = p % w, y = p / w;
            if (x < bx0) bx0 = x; if (y < by0) by0 = y; if (x > bx1) bx1 = x; if (y > by1) by1 = y;
        }
        // a coordenadas de la lamina
        var g = new bool[W * H];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) if (m[y * w + x]) g[(d.Y0 + y) * W + d.X0 + x] = true;
        bx0 += d.X0; bx1 += d.X0; by0 += d.Y0; by1 += d.Y0;
        return g;
    }

    static bool[] Abrir(bool[] m, int w, int h, int r) { return Dil(Ero(m, w, h, r), w, h, r); }
    static bool[] Ero(bool[] m, int w, int h, int r)
    {
        var a = new bool[m.Length]; var b = new bool[m.Length];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        { bool ok = true; for (int d = -r; d <= r && ok; d++) { int xx = x + d; if (xx < 0 || xx >= w || !m[y * w + xx]) ok = false; } a[y * w + x] = ok; }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        { bool ok = true; for (int d = -r; d <= r && ok; d++) { int yy = y + d; if (yy < 0 || yy >= h || !a[yy * w + x]) ok = false; } b[y * w + x] = ok; }
        return b;
    }
    static bool[] Dil(bool[] m, int w, int h, int r)
    {
        var a = new bool[m.Length]; var b = new bool[m.Length];
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        { bool ok = false; for (int d = -r; d <= r && !ok; d++) { int xx = x + d; if (xx >= 0 && xx < w && m[y * w + xx]) ok = true; } a[y * w + x] = ok; }
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
        { bool ok = false; for (int d = -r; d <= r && !ok; d++) { int yy = y + d; if (yy >= 0 && yy < h && a[yy * w + x]) ok = true; } b[y * w + x] = ok; }
        return b;
    }

    // ------------------------------------------------------------------------
    // BORRAR LA MALLA DE ALAMBRE dentro de una isla
    // ------------------------------------------------------------------------
    // Mismo detector que la lamina de los colibries: una linea es una cresta
    // clara de pocos px (mas clara que lo que hay a 3-4 px a ambos lados en
    // alguna de 4 direcciones), y sube los TRES canales (canal minimo). Se
    // ensancha 1 px y se repinta de fuera hacia dentro con la media de los
    // vecinos buenos de la misma isla. Las cerdas blancas sueltas tambien son
    // crestas finas: alguna se repinta, pero el pelo de alrededor la rellena
    // con pelo, no con fondo.
    static int BorrarLineas(bool[] isla, Def d, int bx0, int by0, int bx1, int by1)
    {
        var linea = new bool[W * H];
        int[][] dirs = { new[] { 1, 0 }, new[] { 0, 1 }, new[] { 1, 1 }, new[] { 1, -1 } };
        for (int y = Math.Max(4, by0); y <= Math.Min(H - 5, by1); y++)
            for (int x = Math.Max(4, bx0); x <= Math.Min(W - 5, bx1); x++)
            {
                int p = y * W + x; if (!isla[p]) continue;
                int lp = L(p * 4), mp = Mn(p * 4);
                foreach (var dd in dirs)
                {
                    int a = L(((y - 3 * dd[1]) * W + x - 3 * dd[0]) * 4), b = L(((y + 3 * dd[1]) * W + x + 3 * dd[0]) * 4);
                    int a2 = L(((y - 4 * dd[1]) * W + x - 4 * dd[0]) * 4), b2 = L(((y + 4 * dd[1]) * W + x + 4 * dd[0]) * 4);
                    int ma = Math.Max(Math.Max(Mn(((y - 3 * dd[1]) * W + x - 3 * dd[0]) * 4), Mn(((y + 3 * dd[1]) * W + x + 3 * dd[0]) * 4)),
                                      Math.Max(Mn(((y - 4 * dd[1]) * W + x - 4 * dd[0]) * 4), Mn(((y + 4 * dd[1]) * W + x + 4 * dd[0]) * 4)));
                    if (lp - Math.Max(Math.Max(a, b), Math.Max(a2, b2)) > 10 && mp - ma > 18) { linea[p] = true; break; }
                }
            }
        // ⭐ SOLO LA RED, NO LAS CERDAS. Una cerda blanca tambien es una cresta
        // fina, y la primera version repintaba 358.848 px en la lamina del
        // collar: el pelo de la cara quedaba "lanudo". La malla de alambre es
        // UNA red conexa que cruza toda la isla; una cerda es un trazo corto
        // suelto. Se quedan las manchas de cresta de mas de 70 px de extension.
        {
            var lab = new int[W * H]; var pila = new Stack<int>(); var comp = new List<int>();
            for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++)
            {
                int p = y * W + x; if (!linea[p] || lab[p] != 0) continue;
                comp.Clear(); pila.Push(p); lab[p] = 1;
                int cx0 = x, cx1 = x, cy0 = y, cy1 = y;
                while (pila.Count > 0)
                {
                    int q = pila.Pop(); comp.Add(q); int qx = q % W, qy = q / W;
                    if (qx < cx0) cx0 = qx; if (qx > cx1) cx1 = qx; if (qy < cy0) cy0 = qy; if (qy > cy1) cy1 = qy;
                    for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
                    {
                        int xx = qx + dx, yy = qy + dy; if (xx < bx0 || yy < by0 || xx > bx1 || yy > by1) continue;
                        int r = yy * W + xx; if (linea[r] && lab[r] == 0) { lab[r] = 1; pila.Push(r); }
                    }
                }
                if (Math.Max(cx1 - cx0, cy1 - cy0) < 70) foreach (int q in comp) linea[q] = false;
            }
        }
        // ensanchar 1 px (el trazo tiene el borde suavizado)
        var anch = new bool[W * H];
        for (int y = Math.Max(1, by0); y <= Math.Min(H - 2, by1); y++)
            for (int x = Math.Max(1, bx0); x <= Math.Min(W - 2, bx1); x++)
            {
                int p = y * W + x; if (!isla[p]) continue;
                bool s = false;
                for (int dy = -1; dy <= 1 && !s; dy++) for (int dx = -1; dx <= 1 && !s; dx++) if (linea[p + dy * W + dx]) s = true;
                anch[p] = s;
            }
        foreach (var c in d.Proteger)
            for (int y = Math.Max(0, c[1] - c[2]); y <= Math.Min(H - 1, c[1] + c[2]); y++)
                for (int x = Math.Max(0, c[0] - c[2]); x <= Math.Min(W - 1, c[0] + c[2]); x++)
                    if ((x - c[0]) * (x - c[0]) + (y - c[1]) * (y - c[1]) <= c[2] * c[2]) anch[y * W + x] = false;
        int borradas = 0;
        var malo = new List<int>();
        for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) { int p = y * W + x; if (anch[p]) { malo.Add(p); borradas++; } }
        // repintado por difusion
        for (int it = 0; it < 60 && malo.Count > 0; it++)
        {
            var quedan = new List<int>(); var arreglar = new List<int>(); var col = new List<int[]>();
            foreach (int p in malo)
            {
                int x = p % W, y = p / W, sb = 0, sg = 0, sr = 0, k = 0;
                for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    int r = yy * W + xx; if (anch[r] || !isla[r]) continue;
                    sb += Px[r * 4]; sg += Px[r * 4 + 1]; sr += Px[r * 4 + 2]; k++;
                }
                if (k >= 3) { arreglar.Add(p); col.Add(new[] { sb / k, sg / k, sr / k }); } else quedan.Add(p);
            }
            if (arreglar.Count == 0) break;
            for (int j = 0; j < arreglar.Count; j++)
            {
                int p = arreglar[j]; Px[p * 4] = (byte)col[j][0]; Px[p * 4 + 1] = (byte)col[j][1]; Px[p * 4 + 2] = (byte)col[j][2]; anch[p] = false;
            }
            malo = quedan;
        }
        return borradas;
    }

    // ------------------------------------------------------------------------
    // PERFILES DEL BORDE (en coordenadas normalizadas de la caja de la isla)
    // ------------------------------------------------------------------------
    public const int NPERFIL = 64;
    static double[] Perfil(bool[] isla, Def d, int bx0, int by0, int bx1, int by1)
    {
        var r = new double[NPERFIL * 2];
        double bw = bx1 - bx0 + 1, bh = by1 - by0 + 1;
        if (d.Tipo == 0 || d.Tipo == 1)
        {
            for (int k = 0; k < NPERFIL; k++)
            {
                int a = -1, b = -1;
                if (d.Tipo == 0)
                {   // fila k: de izquierda a derecha
                    int y = by0 + (int)Math.Round((k + 0.5) / NPERFIL * (bh - 1));
                    for (int x = bx0; x <= bx1; x++) if (isla[y * W + x]) { if (a < 0) a = x; b = x; }
                    if (a >= 0) { r[2 * k] = (a - bx0) / bw; r[2 * k + 1] = (b + 1 - bx0) / bw; } else { r[2 * k] = -1; }
                }
                else
                {   // columna k: de arriba abajo
                    int x = bx0 + (int)Math.Round((k + 0.5) / NPERFIL * (bw - 1));
                    for (int y = by0; y <= by1; y++) if (isla[y * W + x]) { if (a < 0) a = y; b = y; }
                    if (a >= 0) { r[2 * k] = (a - by0) / bh; r[2 * k + 1] = (b + 1 - by0) / bh; } else { r[2 * k] = -1; }
                }
            }
            // filas vacias: copia de la vecina mas cercana
            for (int k = 0; k < NPERFIL; k++) if (r[2 * k] < 0)
                {
                    for (int s = 1; s < NPERFIL; s++)
                    {
                        int k2 = k - s >= 0 && r[2 * (k - s)] >= 0 ? k - s : (k + s < NPERFIL && r[2 * (k + s)] >= 0 ? k + s : -1);
                        if (k2 >= 0) { r[2 * k] = r[2 * k2]; r[2 * k + 1] = r[2 * k2 + 1]; break; }
                    }
                    if (r[2 * k] < 0) { r[2 * k] = 0; r[2 * k + 1] = 1; }
                }
        }
        else if (d.Tipo == 2)
        {   // direccion k: angulo 2*pi*k/N, 0 = derecha, pi/2 = ARRIBA en la imagen
            for (int k = 0; k < NPERFIL; k++)
            {
                double ang = 2 * Math.PI * k / NPERFIL, ux = Math.Cos(ang), uy = -Math.Sin(ang);
                double ultimo = 0; int fuera = 0;
                for (double t = 0; t < 2000; t += 1.0)
                {
                    int x = (int)Math.Round(d.Cx + ux * t), y = (int)Math.Round(d.Cy + uy * t);
                    if (x < bx0 || y < by0 || x > bx1 || y > by1) break;
                    if (isla[y * W + x]) { ultimo = t; fuera = 0; } else if (++fuera > 6) break;
                }
                r[2 * k] = (d.Cx + ux * ultimo - bx0) / bw;
                r[2 * k + 1] = (d.Cy + uy * ultimo - by0) / bh;
            }
        }
        else { for (int k = 0; k < NPERFIL; k++) { r[2 * k] = 0; r[2 * k + 1] = 1; } }
        return r;
    }

    // ------------------------------------------------------------------------
    // CONSTRUIR: lamina -> atlas PNG + tabla C++
    // ------------------------------------------------------------------------
    public class Resultado
    {
        public string Simbolo; public List<Def> Defs; public List<double[]> Rects = new List<double[]>();
        public List<double[]> Perfiles = new List<double[]>(); public List<double[]> Centros = new List<double[]>();
        public List<double[]> Marcas = new List<double[]>();
        public int Lado; public double Escala; public int Lineas;
    }

    public static Resultado Construir(string lamina, string pngSalida, string depuracion, string simbolo, int lado)
    {
        Px = LeerImagen(lamina, out W, out H);
        if (W != 2048 || H != 2048) throw new Exception("La lamina debe medir 2048x2048 (mide " + W + "x" + H + ")");
        // fondo: mediana de las esquinas
        var rs = new List<int>(); var gs = new List<int>(); var bs = new List<int>();
        foreach (var c in new[] { new[] { 8, 8 }, new[] { W - 9, 8 }, new[] { 8, H - 9 }, new[] { W - 9, H - 9 } })
            for (int dy = -4; dy < 4; dy++) for (int dx = -4; dx < 4; dx++)
            { int i = ((c[1] + dy) * W + c[0] + dx) * 4; bs.Add(Px[i]); gs.Add(Px[i + 1]); rs.Add(Px[i + 2]); }
        rs.Sort(); gs.Sort(); bs.Sort();
        BgR = rs[rs.Count / 2]; BgG = gs[gs.Count / 2]; BgB = bs[bs.Count / 2];
        // Los ROTULOS se tapan con el gris del fondo antes de buscar islas: el
        // de "BODY (DORSAL)" queda a 30 px del pelo y la dilatacion lo pegaba a
        // la isla (se veia "RSAL)" en el atlas). MEDIDO en la rejilla.
        foreach (var rr in Rotulos)
            for (int y = rr[1]; y < rr[3]; y++) for (int x = rr[0]; x < rr[2]; x++)
            { int i = (y * W + x) * 4; Px[i] = (byte)BgB; Px[i + 1] = (byte)BgG; Px[i + 2] = (byte)BgR; }

        var res = new Resultado(); res.Simbolo = simbolo; res.Defs = Islas(); res.Lado = lado;
        var mascaras = new List<bool[]>(); var cajas = new List<int[]>();
        foreach (var d in res.Defs)
        {
            int bx0, by0, bx1, by1;
            var m = Mascara(d, out bx0, out by0, out bx1, out by1);
            mascaras.Add(m); cajas.Add(new[] { bx0, by0, bx1, by1 });
        }
        // la malla de alambre se borra con las mascaras ya hechas (el detector
        // mira 4 px alrededor: tiene que ver el pelo original de los lados)
        for (int k = 0; k < res.Defs.Count; k++)
        {
            var c = cajas[k];
            if (res.Defs[k].Nombre != "CERDAS") res.Lineas += BorrarLineas(mascaras[k], res.Defs[k], c[0], c[1], c[2], c[3]);
        }

        // --- EMPAQUETADO EN ESTANTES con la mayor escala que quepa ---
        int G = 6;   // canal entre islas, en px del atlas
        int n = res.Defs.Count;
        var orden = new List<int>(); for (int k = 0; k < n; k++) orden.Add(k);
        orden.Sort((a, b) => (cajas[b][3] - cajas[b][1]).CompareTo(cajas[a][3] - cajas[a][1]));
        double lo = 0.1, hi = 1.0; int[][] mejor = null;
        for (int it = 0; it < 30; it++)
        {
            double s = (lo + hi) / 2; var pos = Empaquetar(cajas, orden, s, lado, G);
            if (pos != null) { lo = s; mejor = pos; } else hi = s;
        }
        res.Escala = lo;
        if (mejor == null) throw new Exception("No caben las islas");

        // --- REMUESTREO por area (cada pixel del atlas promedia su huella) ---
        var atlas = new byte[lado * lado * 4];
        var lleno = new bool[lado * lado];
        double s0 = res.Escala;
        for (int k = 0; k < n; k++)
        {
            var c = cajas[k]; var m = mascaras[k];
            int cw = c[2] - c[0] + 1, ch = c[3] - c[1] + 1;
            int dw = (int)Math.Ceiling(cw * s0), dh = (int)Math.Ceiling(ch * s0);
            int ox = mejor[k][0], oy = mejor[k][1];
            for (int y = 0; y < dh; y++) for (int x = 0; x < dw; x++)
            {
                double sx0 = c[0] + x / s0, sx1 = c[0] + (x + 1) / s0, sy0 = c[1] + y / s0, sy1 = c[1] + (y + 1) / s0;
                long sb = 0, sg = 0, sr = 0; int cnt = 0, tot = 0;
                for (int yy = (int)sy0; yy < Math.Min((int)Math.Ceiling(sy1), c[3] + 1); yy++)
                    for (int xx = (int)sx0; xx < Math.Min((int)Math.Ceiling(sx1), c[2] + 1); xx++)
                    {
                        tot++; int p = yy * W + xx; if (!m[p]) continue;
                        sb += Px[p * 4]; sg += Px[p * 4 + 1]; sr += Px[p * 4 + 2]; cnt++;
                    }
                if (cnt == 0 || cnt * 3 < tot) continue;
                int q = ((oy + y) * lado + ox + x) * 4;
                atlas[q] = (byte)(sb / cnt); atlas[q + 1] = (byte)(sg / cnt); atlas[q + 2] = (byte)(sr / cnt); atlas[q + 3] = 255;
                lleno[(oy + y) * lado + ox + x] = true;
            }
            res.Rects.Add(new[] { ox / (double)lado, oy / (double)lado, (ox + cw * s0) / lado, (oy + ch * s0) / lado });
            res.Perfiles.Add(Perfil(m, res.Defs[k], c[0], c[1], c[2], c[3]));
            var d = res.Defs[k];
            res.Centros.Add(new[] { (d.Cx - c[0]) / (cw), (d.Cy - c[1]) / (ch) });
            var mk = new double[d.Marcas.Length];
            for (int j = 0; j < mk.Length; j++)
            {
                // las marcas son pares (x,y) en px de la lamina; en la CABEZA el
                // quinto valor es el radio del ojo (se normaliza por el ancho).
                if (d.Nombre == "CABEZA" && j >= 4) mk[j] = d.Marcas[j] / cw;
                else mk[j] = (j % 2 == 0) ? (d.Marcas[j] - c[0]) / cw : (d.Marcas[j] - c[1]) / ch;
            }
            res.Marcas.Add(mk);
        }
        // --- SANGRADO: el hueco entre islas toma el color de la isla mas
        // cercana (BFS), para que el filtrado y los mipmaps no traigan gris. ---
        var cola = new Queue<int>();
        for (int p = 0; p < lado * lado; p++) if (lleno[p]) cola.Enqueue(p);
        while (cola.Count > 0)
        {
            int p = cola.Dequeue(); int x = p % lado, y = p / lado;
            int[] vec = { x > 0 ? p - 1 : -1, x < lado - 1 ? p + 1 : -1, y > 0 ? p - lado : -1, y < lado - 1 ? p + lado : -1 };
            foreach (int q in vec)
            {
                if (q < 0 || lleno[q]) continue; lleno[q] = true;
                atlas[q * 4] = atlas[p * 4]; atlas[q * 4 + 1] = atlas[p * 4 + 1]; atlas[q * 4 + 2] = atlas[p * 4 + 2]; atlas[q * 4 + 3] = 255;
                cola.Enqueue(q);
            }
        }
        GuardarPNG(pngSalida, atlas, lado, lado);

        if (!string.IsNullOrEmpty(depuracion))
        {
            // la lamina limpia (sin malla) con las mascaras oscurecidas fuera
            var dep = new byte[W * H * 4];
            var todas = new bool[W * H];
            foreach (var m in mascaras) for (int p = 0; p < W * H; p++) if (m[p]) todas[p] = true;
            for (int p = 0; p < W * H; p++)
            {
                for (int c = 0; c < 3; c++) dep[p * 4 + c] = todas[p] ? Px[p * 4 + c] : (byte)(Px[p * 4 + c] / 4);
                dep[p * 4 + 3] = 255;
            }
            GuardarPNG(depuracion, dep, W, H);
        }
        return res;
    }

    static int[][] Empaquetar(List<int[]> cajas, List<int> orden, double s, int lado, int G)
    {
        var pos = new int[cajas.Count][];
        int x = G, y = G, altoFila = 0;
        foreach (int k in orden)
        {
            int w = (int)Math.Ceiling((cajas[k][2] - cajas[k][0] + 1) * s), h = (int)Math.Ceiling((cajas[k][3] - cajas[k][1] + 1) * s);
            if (x + w + G > lado) { x = G; y += altoFila + G; altoFila = 0; }
            if (x + w + G > lado || y + h + G > lado) return null;
            pos[k] = new[] { x, y };
            x += w + G; if (h > altoFila) altoFila = h;
        }
        return pos;
    }

    // ------------------------------------------------------------------------
    // LA TABLA C++
    // ------------------------------------------------------------------------
    static string F(double v) { return v.ToString("0.0####", CultureInfo.InvariantCulture) + "f"; }

    public static string TablaCpp(Resultado r, string comentario)
    {
        var sb = new StringBuilder();
        sb.Append("// ").Append(comentario).Append("\n");
        sb.Append("// Atlas de ").Append(r.Lado).Append("x").Append(r.Lado).Append(", escala ")
          .Append(r.Escala.ToString("0.###", CultureInfo.InvariantCulture)).Append(" de la lamina, ")
          .Append(r.Lineas).Append(" px de malla de alambre repintados.\n");
        sb.Append("inline constexpr IslaAtlasPecari ").Append(r.Simbolo).Append("[NUM_ISLAS_PECARI] = {\n");
        for (int k = 0; k < r.Defs.Count; k++)
        {
            var d = r.Defs[k]; var R = r.Rects[k]; var P = r.Perfiles[k]; var C = r.Centros[k]; var M = r.Marcas[k];
            sb.Append("    { // ").Append(k).Append(" ").Append(d.Nombre).Append("\n");
            sb.Append("      ").Append(F(R[0])).Append(", ").Append(F(R[1])).Append(", ").Append(F(R[2])).Append(", ").Append(F(R[3]))
              .Append(", ").Append(d.Tipo).Append(", ").Append(F(C[0])).Append(", ").Append(F(C[1])).Append(",\n      {");
            for (int j = 0; j < 12; j++) { if (j > 0) sb.Append(", "); sb.Append(F(j < M.Length ? M[j] : 0)); }
            sb.Append("},\n      {");
            for (int j = 0; j < NPERFIL; j++)
            {
                if (j > 0) sb.Append(j % 4 == 0 ? ",\n       " : ", ");
                sb.Append("{").Append(F(P[2 * j])).Append(", ").Append(F(P[2 * j + 1])).Append("}");
            }
            sb.Append("} },\n");
        }
        sb.Append("};\n");
        return sb.ToString();
    }
}
