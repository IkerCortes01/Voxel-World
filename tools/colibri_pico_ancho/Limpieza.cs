// ============================================================================
// LIMPIEZA DE LA LAMINA FUENTE DEL COLIBRI PICO ANCHO
// ============================================================================
// La lamina entregada ("Colibri pico ancho norteno Texture map.webp") es una
// hoja de referencia de 2048x2048, SIN alfa: fondo gris liso, una malla de
// alambre blanca dibujada ENCIMA de las plumas, un contorno gris alrededor de
// cada isla y rotulos. No son UV reales. Aqui se separan las islas del fondo y
// se borran las lineas de malla de dentro de cada isla (repintado por difusion).
//
// Es C# 5 (.NET Framework) para que PowerShell lo compile sin instalar nada.
// ============================================================================

using System;
using System.Collections.Generic;
using System.IO;
using System.Windows.Media;
using System.Windows.Media.Imaging;

public static class LaminaPicoAncho
{
    public static int W, H;
    public static byte[] Px;      // BGRA, alfa = isla (255) o fondo (0)
    public static int[] Isla;     // etiqueta de isla por pixel (0 = fondo)
    public static int NIslas;
    public static List<int[]> Cajas = new List<int[]>();   // [x0,y0,x1,y1,area] por isla (indice = etiqueta-1)
    public static int LineasBorradas;
    public static int BgR, BgG, BgB;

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
    public static void GuardarGris(string ruta, byte[] gris, int w, int h)
    {
        var bs = BitmapSource.Create(w, h, 96, 96, PixelFormats.Gray8, null, gris, w);
        var enc = new PngBitmapEncoder(); enc.Frames.Add(BitmapFrame.Create(bs));
        using (var o = File.Create(ruta)) enc.Save(o);
    }

    static int L(int i) { return (Px[i] * 114 + Px[i + 1] * 587 + Px[i + 2] * 299) / 1000; }
    static int Mn(int i) { return Math.Min(Px[i], Math.Min(Px[i + 1], Px[i + 2])); }
    static int S(int i) { int a = Math.Max(Px[i], Math.Max(Px[i + 1], Px[i + 2])), b = Math.Min(Px[i], Math.Min(Px[i + 1], Px[i + 2])); return a - b; }

    // protegidos: circulos (x,y,r) donde no se repinta (los ojos con su brillo)
    public static void Limpiar(string ruta, List<int[]> protegidos)
    {
        Px = LeerImagen(ruta, out W, out H);
        int n = W * H;
        // --- color del fondo: mediana de las cuatro esquinas (gris liso) ---
        var rs = new List<int>(); var gs = new List<int>(); var bs = new List<int>();
        foreach (var c in new[] { new[] { 4, 4 }, new[] { W - 5, 4 }, new[] { 4, H - 5 }, new[] { W - 5, H - 5 } })
            for (int dy = 0; dy < 8; dy++) for (int dx = 0; dx < 8; dx++)
            {
                int x = Math.Min(W - 1, c[0] + dx - 4), y = Math.Min(H - 1, c[1] + dy - 4); int i = (y * W + x) * 4;
                bs.Add(Px[i]); gs.Add(Px[i + 1]); rs.Add(Px[i + 2]);
            }
        rs.Sort(); gs.Sort(); bs.Sort();
        BgR = rs[rs.Count / 2]; BgG = gs[gs.Count / 2]; BgB = bs[bs.Count / 2];

        // --- EXTERIOR: relleno desde el borde por pixeles de fondo, de linea o
        // de rotulo (grises neutros mas claros que el fondo). Lo que no alcanza
        // es isla. El negro de la punta del pico es neutro pero OSCURO: no pasa.
        var ext = new bool[n];
        Func<int, bool> pasa = p =>
        {
            int i = p * 4;
            int d = Math.Abs(Px[i] - BgB) + Math.Abs(Px[i + 1] - BgG) + Math.Abs(Px[i + 2] - BgR);
            if (d < 22) return true;
            return S(i) <= 8 && L(i) >= 70;
        };
        var pila = new Stack<int>();
        for (int x = 0; x < W; x++) { pila.Push(x); pila.Push((H - 1) * W + x); }
        for (int y = 0; y < H; y++) { pila.Push(y * W); pila.Push(y * W + W - 1); }
        while (pila.Count > 0)
        {
            int p = pila.Pop();
            if (ext[p] || !pasa(p)) continue;
            ext[p] = true;
            int x = p % W, y = p / W;
            if (x > 0) pila.Push(p - 1); if (x < W - 1) pila.Push(p + 1);
            if (y > 0) pila.Push(p - W); if (y < H - 1) pila.Push(p + W);
        }
        var isla = new bool[n];
        for (int p = 0; p < n; p++) isla[p] = !ext[p];
        // Apertura de radio 2: borra rotulos y contornos (trazos de < 5 px) y
        // despega las islas de su contorno. Despues una erosion de 1 px mas
        // quita el borde mezclado con el gris del fondo.
        isla = Erosionar(isla, 2); isla = Dilatar(isla, 2); isla = Erosionar(isla, 1);

        // --- Islas por componentes conexas (8-vecindad); se descartan las
        // de menos de 1500 px (restos de rotulo) ---
        Isla = new int[n]; NIslas = 0; Cajas.Clear();
        var tmp = new int[n];
        int lab = 0;
        for (int p = 0; p < n; p++)
        {
            if (!isla[p] || tmp[p] != 0) continue;
            lab++; var lista = new List<int>(); pila.Push(p); tmp[p] = lab;
            while (pila.Count > 0)
            {
                int q = pila.Pop(); lista.Add(q); int x = q % W, y = q / W;
                for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    int r = yy * W + xx; if (isla[r] && tmp[r] == 0) { tmp[r] = lab; pila.Push(r); }
                }
            }
            if (lista.Count < 1500) continue;
            NIslas++;
            int x0 = W, y0 = H, x1 = 0, y1 = 0;
            foreach (int q in lista) { Isla[q] = NIslas; int x = q % W, y = q / W; x0 = Math.Min(x0, x); y0 = Math.Min(y0, y); x1 = Math.Max(x1, x); y1 = Math.Max(y1, y); }
            Cajas.Add(new[] { x0, y0, x1, y1, lista.Count });
        }

        // --- LINEAS DE MALLA dentro de las islas: crestas de luminancia de
        // pocos pixeles de ancho (mas claras que lo que hay a 3 px a ambos
        // lados en alguna direccion), mas los grises neutros pegados a ellas.
        var linea = new bool[n];
        int[][] dirs = { new[] { 1, 0 }, new[] { 0, 1 }, new[] { 1, 1 }, new[] { 1, -1 } };
        for (int y = 4; y < H - 4; y++) for (int x = 4; x < W - 4; x++)
        {
            int p = y * W + x; if (Isla[p] == 0) continue;
            int lp = L(p * 4);
            foreach (var d in dirs)
            {
                int a = L(((y - 3 * d[1]) * W + x - 3 * d[0]) * 4), b = L(((y + 3 * d[1]) * W + x + 3 * d[0]) * 4);
                int a2 = L(((y - 4 * d[1]) * W + x - 4 * d[0]) * 4), b2 = L(((y + 4 * d[1]) * W + x + 4 * d[0]) * 4);
                // La linea es gris claro mezclado con la pluma: sube LOS TRES
                // canales a la vez, asi que se busca la cresta en el canal
                // minimo (un brillo de pluma azul sube el azul, no el rojo).
                int mp = Mn(p * 4);
                int ma = Math.Max(Math.Max(Mn(((y - 3 * d[1]) * W + x - 3 * d[0]) * 4), Mn(((y + 3 * d[1]) * W + x + 3 * d[0]) * 4)),
                                  Math.Max(Mn(((y - 4 * d[1]) * W + x - 4 * d[0]) * 4), Mn(((y + 4 * d[1]) * W + x + 4 * d[0]) * 4)));
                if (lp - Math.Max(Math.Max(a, b), Math.Max(a2, b2)) > 10 && mp - ma > 20) { linea[p] = true; break; }
            }
        }
        // se ensancha 1 px (el trazo tiene bordes suavizados)
        linea = Dilatar(linea, 1);
        foreach (var c in protegidos)
            for (int y = Math.Max(0, c[1] - c[2]); y <= Math.Min(H - 1, c[1] + c[2]); y++)
                for (int x = Math.Max(0, c[0] - c[2]); x <= Math.Min(W - 1, c[0] + c[2]); x++)
                    if ((x - c[0]) * (x - c[0]) + (y - c[1]) * (y - c[1]) <= c[2] * c[2]) linea[y * W + x] = false;
        LineasBorradas = 0;
        for (int p = 0; p < n; p++) if (linea[p] && Isla[p] != 0) LineasBorradas++;

        // --- Repintado por difusion: cada pixel de linea toma la media de sus
        // vecinos ya buenos de la MISMA isla, de fuera hacia dentro. ---
        var malo = new bool[n];
        for (int p = 0; p < n; p++) malo[p] = linea[p] && Isla[p] != 0;
        for (int it = 0; it < 40; it++)
        {
            var arreglar = new List<int>(); var col = new List<int[]>();
            for (int p = 0; p < n; p++)
            {
                if (!malo[p]) continue;
                int x = p % W, y = p / W, sb = 0, sg = 0, sr = 0, k = 0;
                for (int dy = -2; dy <= 2; dy++) for (int dx = -2; dx <= 2; dx++)
                {
                    int xx = x + dx, yy = y + dy; if (xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
                    int r = yy * W + xx; if (malo[r] || Isla[r] != Isla[p]) continue;
                    sb += Px[r * 4]; sg += Px[r * 4 + 1]; sr += Px[r * 4 + 2]; k++;
                }
                if (k >= 3) { arreglar.Add(p); col.Add(new[] { sb / k, sg / k, sr / k }); }
            }
            if (arreglar.Count == 0) break;
            for (int j = 0; j < arreglar.Count; j++)
            {
                int p = arreglar[j]; Px[p * 4] = (byte)col[j][0]; Px[p * 4 + 1] = (byte)col[j][1]; Px[p * 4 + 2] = (byte)col[j][2]; malo[p] = false;
            }
        }
        for (int p = 0; p < n; p++) Px[p * 4 + 3] = (byte)(Isla[p] != 0 ? 255 : 0);
    }

    public static bool[] Erosionar(bool[] m, int r)
    {
        // separable (cuadrado), suficiente para limpiar trazos
        var a = new bool[m.Length]; var b = new bool[m.Length];
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        {
            bool ok = true; for (int d = -r; d <= r && ok; d++) { int xx = x + d; if (xx < 0 || xx >= W || !m[y * W + xx]) ok = false; }
            a[y * W + x] = ok;
        }
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        {
            bool ok = true; for (int d = -r; d <= r && ok; d++) { int yy = y + d; if (yy < 0 || yy >= H || !a[yy * W + x]) ok = false; }
            b[y * W + x] = ok;
        }
        return b;
    }
    public static bool[] Dilatar(bool[] m, int r)
    {
        var a = new bool[m.Length]; var b = new bool[m.Length];
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        {
            bool ok = false; for (int d = -r; d <= r && !ok; d++) { int xx = x + d; if (xx >= 0 && xx < W && m[y * W + xx]) ok = true; }
            a[y * W + x] = ok;
        }
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
        {
            bool ok = false; for (int d = -r; d <= r && !ok; d++) { int yy = y + d; if (yy >= 0 && yy < H && a[yy * W + x]) ok = true; }
            b[y * W + x] = ok;
        }
        return b;
    }
}
