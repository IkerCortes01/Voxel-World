#pragma once
// ============================================================================
// EL ITEM CON FORMA DE VERDAD: LA SILUETA "INFLADA"
// ============================================================================
// PEDIDO: "crea un modelo 3D bien hecho de las herramientas, que no sean la
// misma imagen pero con volumen, quiero que sea realista y con la forma 3D
// pero adaptes la textura para que se vea bien, y lo mismo con todos los
// items".
//
// La silueta con canto (SiluetaItem.h) es la imagen con grosor: dos laminas
// planas y un borde recto, al estilo Minecraft. Aqui la silueta se INFLA: el
// grosor de cada punto depende de lo lejos que esta del borde del dibujo, con
// un perfil circular,
//
//     alto(d) = sqrt(d * (2R - d))   si d < R,   R si no
//
// asi que una parte estrecha sale REDONDA (un mango de 2 pixeles es una vara
// cilindrica, no un liston), una parte ancha sale abombada con el centro
// plano (la cabeza de un pico, una piedra) y una figura redonda sale como un
// cuerpo redondo (una tuna). R limita lo gordo que se pone lo ancho.
//
// LA TEXTURA se proyecta de frente: cada punto del modelo toma el color del
// pixel que tiene delante, asi que el mango sigue siendo de madera y la
// cabeza de piedra, por las dos caras. Los costados, que son la ladera del
// abombado, estiran el color del borde del dibujo, que es lo que pasa con un
// objeto real visto de lado.
//
// Para que una linea de 1 pixel no salga plana (sus cuatro esquinas tocan el
// vacio), la rejilla va a medio pixel: el centro de la linea queda a medio
// pixel del borde y ya tiene altura.
//
// Puro: recibe la mascara de opacidad y devuelve la malla. Se cachea por
// textura en main.cpp.
// ============================================================================

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ModeloItem3D {

struct Vert { float x, y, z, nx, ny, nz, u, v; };

struct Malla {
    std::vector<Vert> v;
    std::vector<uint32_t> i;
    bool valido = false;
    int ancho = 0, alto = 0;
    float altoMax = 0.0f;      // el grosor maximo (semi), en unidades del cuadro [-1,1]
    // Por donde se agarra: el extremo FINO del eje largo de la figura (en una
    // herramienta, el final del mango) y la direccion hacia el otro extremo
    // (la cabeza). En el cuadro [-1,1], sin corregir la proporcion.
    float agarreX = 0.0f, agarreY = 0.0f, ejeX = 1.0f, ejeY = 0.0f;
    // De que lado del eje cae la cabeza (el filo de un hacha, la boca de un
    // martillo): +1 a la izquierda del eje (girandolo 90 grados), -1 a la
    // derecha. Es el lado que tiene que ir por delante al golpear.
    float ladoCabeza = 0.0f;
};

// Reduce una mascara grande a otra de como mucho `maximo` de lado: la forma
// del modelo no necesita 256x256 (seria medio millon de triangulos) y las UV
// siguen cubriendo la textura entera, asi que no se pierde dibujo.
//
// ⭐ 2026-12-13: SIN ROMPER LA FORMA. PEDIDO: "arregla y mejora el modelo 3D
// de todas las herramientas, por que sus modelos se rompieron [...] para que
// no tengan agujeros". MEDIDO (test_modelos_todos): con el voto por mayoria de
// antes, 35 combinaciones de item y detalle salian PARTIDAS -- el pico de cobre
// lejano en 6 trozos, la flor Cosmos en la mano en 26 --: un mango en diagonal
// de 8 pixeles de ancho cubre menos de la mitad de casi todas las celdas que
// cruza, y se quedaba en una escalera de celdas que solo se tocan por la
// esquina (en el modelo, eso es un pellizco de grosor cero: un hueco).
//
// Ahora cada PIEZA del dibujo se reduce por separado: se empieza por el voto
// por mayoria y, si la pieza queda partida (con vecindad de 4: unida por un
// lado, no por una esquina), se baja el umbral de cobertura (50 % -> 35 -> 22
// -> 12 -> lo que sea) hasta que queda de una pieza. Las piezas pequenas que
// el voto borraria (un fruto pequeno, una punta) se conservan con su mejor celda.
namespace detalle {
// Etiqueta las piezas (vecindad de 8) de la mascara; devuelve cuantas hay.
inline int etiquetar(const std::vector<unsigned char>& m, int w, int h, std::vector<int>& etiqueta) {
    etiqueta.assign((size_t)w * h, -1);
    std::vector<int> pila;
    int n = 0;
    for (int i = 0; i < w * h; ++i) {
        if (!m[(size_t)i] || etiqueta[(size_t)i] >= 0) continue;
        pila.assign(1, i);
        etiqueta[(size_t)i] = n;
        while (!pila.empty()) {
            const int p = pila.back(); pila.pop_back();
            const int x = p % w, y = p / w;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    const size_t q = (size_t)ny * w + nx;
                    if (m[q] && etiqueta[q] < 0) { etiqueta[q] = n; pila.push_back((int)q); }
                }
        }
        ++n;
    }
    return n;
}
// ¿Las celdas marcadas forman UNA pieza con vecindad de 4?
inline bool unaPieza4(const std::vector<unsigned char>& sel, int w, int h) {
    int primera = -1, total = 0;
    for (int i = 0; i < w * h; ++i) if (sel[(size_t)i]) { ++total; if (primera < 0) primera = i; }
    if (total <= 1) return true;
    std::vector<unsigned char> visto((size_t)w * h, 0);
    std::vector<int> pila(1, primera);
    visto[(size_t)primera] = 1;
    int vistos = 0;
    while (!pila.empty()) {
        const int p = pila.back(); pila.pop_back(); ++vistos;
        const int x = p % w, y = p / w;
        const int vx[4] = { x - 1, x + 1, x, x }, vy[4] = { y, y, y - 1, y + 1 };
        for (int k = 0; k < 4; ++k) {
            if (vx[k] < 0 || vy[k] < 0 || vx[k] >= w || vy[k] >= h) continue;
            const size_t q = (size_t)vy[k] * w + vx[k];
            if (sel[q] && !visto[q]) { visto[q] = 1; pila.push_back((int)q); }
        }
    }
    return vistos == total;
}
} // namespace detalle

inline std::vector<unsigned char> reducir(const std::vector<unsigned char>& m, int w, int h,
                                          int maximo, int& rw, int& rh) {
    const int lado = w > h ? w : h;
    const int f = (lado + maximo - 1) / maximo;
    if (f <= 1) { rw = w; rh = h; return m; }
    rw = (w + f - 1) / f; rh = (h + f - 1) / f;
    std::vector<unsigned char> r((size_t)rw * rh, 0);

    // Las piezas del dibujo. Las motas (menos del 0,5 % de lo opaco, o menos
    // de un cuarto de celda) no cuentan: son polvo del dibujo, no forma.
    std::vector<int> etiqueta;
    const int nPiezas = detalle::etiquetar(m, w, h, etiqueta);
    std::vector<long> area((size_t)nPiezas, 0);
    long totalOpaco = 0;
    for (int i = 0; i < w * h; ++i) if (etiqueta[(size_t)i] >= 0) { ++area[(size_t)etiqueta[(size_t)i]]; ++totalOpaco; }
    const long minArea = (std::max)((long)(totalOpaco / 200) + 1, (long)(f * f / 4) + 1);

    // Cobertura de cada celda por cada pieza (las piezas importantes son pocas).
    std::vector<int> grandes;
    for (int p = 0; p < nPiezas; ++p) if (area[(size_t)p] >= minArea) grandes.push_back(p);
    std::vector<int> indice((size_t)nPiezas, -1);
    for (size_t k = 0; k < grandes.size(); ++k) indice[(size_t)grandes[k]] = (int)k;
    const size_t celdas = (size_t)rw * rh;
    std::vector<float> cob(grandes.size() * celdas, 0.0f);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const int e = etiqueta[(size_t)y * w + x];
            if (e < 0 || indice[(size_t)e] < 0) continue;
            cob[(size_t)indice[(size_t)e] * celdas + (size_t)(y / f) * rw + (x / f)] += 1.0f;
        }
    for (int cy = 0; cy < rh; ++cy)
        for (int cx = 0; cx < rw; ++cx) {
            const int tw = (std::min)(f, w - cx * f), th = (std::min)(f, h - cy * f);
            const float inv = 1.0f / (float)(tw * th);
            for (size_t k = 0; k < grandes.size(); ++k) cob[k * celdas + (size_t)cy * rw + cx] *= inv;
        }

    static const float UMBRALES[] = { 0.5f, 0.35f, 0.22f, 0.12f, 0.05f, 1e-6f };
    std::vector<unsigned char> sel(celdas, 0);
    for (size_t k = 0; k < grandes.size(); ++k) {
        const float* c = &cob[k * celdas];
        bool hecho = false;
        for (float u : UMBRALES) {
            int n = 0;
            for (size_t i = 0; i < celdas; ++i) { sel[i] = c[i] >= u ? 1 : 0; n += sel[i]; }
            if (n > 0 && detalle::unaPieza4(sel, rw, rh)) { hecho = true; break; }
        }
        if (!hecho) {
            // Ni con cualquier cobertura sale de una pieza con vecindad de 4
            // (dos celdas tocadas solo en diagonal): se une cada esquina con
            // la celda de al lado que mas cubre.
            for (size_t i = 0; i < celdas; ++i) sel[i] = c[i] > 0.0f ? 1 : 0;
            for (int y = 0; y + 1 < rh; ++y)
                for (int x = 0; x + 1 < rw; ++x) {
                    const size_t a = (size_t)y * rw + x, b = a + 1, cc = a + rw, d = cc + 1;
                    if (sel[a] && sel[d] && !sel[b] && !sel[cc]) sel[c[b] >= c[cc] ? b : cc] = 1;
                    if (sel[b] && sel[cc] && !sel[a] && !sel[d]) sel[c[a] >= c[d] ? a : d] = 1;
                }
        }
        // Una pieza que el voto dejaria sin ninguna celda conserva la mejor.
        bool alguna = false;
        for (size_t i = 0; i < celdas; ++i) if (sel[i]) { alguna = true; break; }
        if (!alguna) {
            size_t mejor = 0;
            for (size_t i = 1; i < celdas; ++i) if (c[i] > c[mejor]) mejor = i;
            sel[mejor] = 1;
        }
        for (size_t i = 0; i < celdas; ++i) if (sel[i]) r[i] = 1;
    }
    return r;
}

// `opaco` w*h, fila 0 arriba. `radio` en pixeles. Las posiciones salen en el
// cuadro [-1,1] (x a la derecha, y arriba) y la z en las mismas unidades que
// un pixel de ancho; las UV, en el convenio de OpenGL (v=0 abajo).
// `S` es la subdivision de cada pixel: 2 (medio pixel) para el item que se
// lleva en la mano, 1 para los que estan sueltos (cuatro veces menos triangulos).
inline Malla construir(const std::vector<unsigned char>& opaco, int w, int h, float radio, int S = 2) {
    Malla m;
    if (w <= 0 || h <= 0 || (int)opaco.size() < w * h || radio <= 0.0f) return m;
    m.ancho = w; m.alto = h;
    if (S < 1) S = 1;
    const int GW = w * S, GH = h * S;
    auto op = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h && opaco[y * w + x] != 0; };

    // La altura (en pixeles) en cada punto de la rejilla.
    std::vector<float> alt((size_t)(GW + 1) * (GH + 1), 0.0f);
    const int ventana = (int)std::ceil(radio) + 2;
    for (int gy = 0; gy <= GH; ++gy) {
        for (int gx = 0; gx <= GW; ++gx) {
            const float px = (float)gx / S, py = (float)gy / S;
            const int cx = (int)std::floor(px), cy = (int)std::floor(py);
            // Distancia al pixel vacio mas cercano (fuera de la imagen es
            // vacio). Un punto que toca un pixel vacio da 0: el borde.
            float d2 = 1e9f;
            for (int ty = cy - ventana; ty <= cy + ventana; ++ty)
                for (int tx = cx - ventana; tx <= cx + ventana; ++tx) {
                    if (op(tx, ty)) continue;
                    const float dx = px < tx ? tx - px : (px > tx + 1 ? px - (tx + 1) : 0.0f);
                    const float dy = py < ty ? ty - py : (py > ty + 1 ? py - (ty + 1) : 0.0f);
                    const float dd = dx * dx + dy * dy;
                    if (dd < d2) d2 = dd;
                }
            const float d = d2 >= 1e8f ? radio : std::sqrt(d2);
            alt[(size_t)gy * (GW + 1) + gx] = d >= radio ? radio : std::sqrt(d * (2.0f * radio - d));
        }
    }

    const float paso = 2.0f / (float)(w > h ? w : h);    // un pixel, en el cuadro
    auto A = [&](int gx, int gy) {
        gx = gx < 0 ? 0 : (gx > GW ? GW : gx);
        gy = gy < 0 ? 0 : (gy > GH ? GH : gy);
        return alt[(size_t)gy * (GW + 1) + gx];
    };

    // ⭐ EL CONTORNO SUAVE (2026-12-13). La mascara es una rejilla, asi que
    // el borde de la figura salia en ESCALERA: un mango en diagonal era una
    // sierra. Los puntos del borde (los que estan en un lado entre una celda
    // opaca y una vacia) se alisan a lo largo del propio borde: cada uno se
    // acerca a la media de sus dos vecinos del contorno, dos pasadas. La
    // escalera se vuelve la diagonal que era en el dibujo. Se limita a un
    // tercio de pixel, para que ningun triangulo se dé la vuelta, y los
    // puntos donde el borde se cruza consigo mismo (cuatro vecinos) no se mueven.
    // Las dos caras comparten el mismo punto del borde: el modelo sigue cerrado.
    const size_t NP = (size_t)(GW + 1) * (GH + 1);
    std::vector<float> offX(NP, 0.0f), offY(NP, 0.0f);
    {
        std::vector<int> vec(NP * 4, -1);
        std::vector<unsigned char> grado(NP, 0);
        auto unir = [&](int a1, int b1) {
            for (int k = 0; k < grado[(size_t)a1]; ++k) if (vec[(size_t)a1 * 4 + k] == b1) return;
            if (grado[(size_t)a1] < 4) vec[(size_t)a1 * 4 + grado[(size_t)a1]++] = b1;
            if (grado[(size_t)b1] < 4) vec[(size_t)b1 * 4 + grado[(size_t)b1]++] = a1;
        };
        auto P = [&](int gx, int gy) { return gy * (GW + 1) + gx; };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                if (!op(x, y)) continue;
                for (int k = 0; k < S; ++k) {
                    if (!op(x, y - 1)) unir(P(x * S + k, y * S), P(x * S + k + 1, y * S));
                    if (!op(x, y + 1)) unir(P(x * S + k, (y + 1) * S), P(x * S + k + 1, (y + 1) * S));
                    if (!op(x - 1, y)) unir(P(x * S, y * S + k), P(x * S, y * S + k + 1));
                    if (!op(x + 1, y)) unir(P((x + 1) * S, y * S + k), P((x + 1) * S, y * S + k + 1));
                }
            }
        const float tope = 0.34f * (float)S;          // un tercio de pixel, en pasos de la rejilla
        for (int pasada = 0; pasada < 2; ++pasada) {
            std::vector<float> nx(offX), ny(offY);
            for (size_t p = 0; p < NP; ++p) {
                if (grado[p] != 2) continue;
                const int q0 = vec[p * 4], q1 = vec[p * 4 + 1];
                const float px = (float)(p % (GW + 1)) + offX[p], py = (float)(p / (GW + 1)) + offY[p];
                const float mx = 0.5f * ((float)(q0 % (GW + 1)) + offX[(size_t)q0] + (float)(q1 % (GW + 1)) + offX[(size_t)q1]);
                const float my = 0.5f * ((float)(q0 / (GW + 1)) + offY[(size_t)q0] + (float)(q1 / (GW + 1)) + offY[(size_t)q1]);
                float dx = offX[p] + 0.5f * (mx - px), dy = offY[p] + 0.5f * (my - py);
                const float l = std::sqrt(dx * dx + dy * dy);
                if (l > tope) { dx *= tope / l; dy *= tope / l; }
                nx[p] = dx; ny[p] = dy;
            }
            offX.swap(nx); offY.swap(ny);
        }
    }

    // Un vertice por punto usado y por cara (arriba / abajo).
    std::vector<int32_t> idx((size_t)(GW + 1) * (GH + 1) * 2, -1);
    auto vert = [&](int gx, int gy, int cara) -> uint32_t {
        int32_t& r = idx[((size_t)gy * (GW + 1) + gx) * 2 + cara];
        if (r >= 0) return (uint32_t)r;
        const float a = A(gx, gy) * paso;
        // Pendiente de la altura, para la normal (en unidades del cuadro).
        const float hx = (A(gx + 1, gy) - A(gx - 1, gy)) * paso / (2.0f * paso / S);
        const float hy = -(A(gx, gy + 1) - A(gx, gy - 1)) * paso / (2.0f * paso / S);
        const float sz = cara == 0 ? 1.0f : -1.0f;
        float nx = -hx * sz, ny = -hy * sz, nz = sz;
        const float l = std::sqrt(nx * nx + ny * ny + nz * nz);
        nx /= l; ny /= l; nz /= l;
        Vert v;
        const size_t pp = (size_t)gy * (GW + 1) + gx;
        const float fx = (float)gx + offX[pp], fy = (float)gy + offY[pp];
        v.x = -1.0f + 2.0f * fx / GW;
        v.y = 1.0f - 2.0f * fy / GH;
        v.z = sz * a;
        v.nx = nx; v.ny = ny; v.nz = nz;
        v.u = fx / GW;
        v.v = 1.0f - fy / GH;
        if (a > m.altoMax) m.altoMax = a;
        r = (int32_t)m.v.size();
        m.v.push_back(v);
        return (uint32_t)r;
    };

    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!op(x, y)) continue;
            for (int b = 0; b < S; ++b)
                for (int a = 0; a < S; ++a) {
                    const int gx = x * S + a, gy = y * S + b;
                    for (int cara = 0; cara < 2; ++cara) {
                        const uint32_t p0 = vert(gx, gy, cara), p1 = vert(gx + 1, gy, cara),
                                       p2 = vert(gx + 1, gy + 1, cara), p3 = vert(gx, gy + 1, cara);
                        if (cara == 0) m.i.insert(m.i.end(), { p0, p3, p2, p0, p2, p1 });
                        else           m.i.insert(m.i.end(), { p0, p1, p2, p0, p2, p3 });
                    }
                }
        }
    m.valido = !m.i.empty();

    // El eje largo (componente principal de los pixeles opacos) y cual de sus
    // dos extremos es el fino.
    double sx = 0, sy = 0, n = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (op(x, y)) { sx += -1.0 + 2.0 * (x + 0.5) / w; sy += 1.0 - 2.0 * (y + 0.5) / h; ++n; }
    if (n > 2) {
        const double cx = sx / n, cy = sy / n;
        double xx = 0, xy = 0, yy = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (op(x, y)) {
                    const double dx = -1.0 + 2.0 * (x + 0.5) / w - cx, dy = 1.0 - 2.0 * (y + 0.5) / h - cy;
                    xx += dx * dx; xy += dx * dy; yy += dy * dy;
                }
        const double ang = 0.5 * std::atan2(2.0 * xy, xx - yy);
        const double ex = std::cos(ang), ey = std::sin(ang);
        double lo = 1e9, hi = -1e9;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (op(x, y)) {
                    const double t = (-1.0 + 2.0 * (x + 0.5) / w - cx) * ex + (1.0 - 2.0 * (y + 0.5) / h - cy) * ey;
                    if (t < lo) lo = t;
                    if (t > hi) hi = t;
                }
        // Los pixeles del 15 % de cada punta: la punta con menos es la fina.
        const double corte = (hi - lo) * 0.15;
        double nLo = 0, nHi = 0, xLo = 0, yLo = 0, xHi = 0, yHi = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (op(x, y)) {
                    const double px = -1.0 + 2.0 * (x + 0.5) / w, py = 1.0 - 2.0 * (y + 0.5) / h;
                    const double t = (px - cx) * ex + (py - cy) * ey;
                    if (t <= lo + corte) { ++nLo; xLo += px; yLo += py; }
                    if (t >= hi - corte) { ++nHi; xHi += px; yHi += py; }
                }
        const bool finoAbajo = nLo <= nHi;
        const double gx = finoAbajo ? xLo / (nLo > 0 ? nLo : 1) : xHi / (nHi > 0 ? nHi : 1);
        const double gy = finoAbajo ? yLo / (nLo > 0 ? nLo : 1) : yHi / (nHi > 0 ? nHi : 1);
        m.agarreX = (float)gx;
        m.agarreY = (float)gy;
        m.ejeX = (float)(finoAbajo ? ex : -ex);
        m.ejeY = (float)(finoAbajo ? ey : -ey);
        // En el tercio de la cabeza, hacia que lado del eje hay mas figura.
        const double px_ = -m.ejeY, py_ = m.ejeX;          // la perpendicular
        double lado = 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (op(x, y)) {
                    const double qx = -1.0 + 2.0 * (x + 0.5) / w - cx, qy = 1.0 - 2.0 * (y + 0.5) / h - cy;
                    const double a = qx * m.ejeX + qy * m.ejeY;          // a lo largo, hacia la cabeza
                    const double tLo = finoAbajo ? lo : -hi, tHi = finoAbajo ? hi : -lo;
                    if (a >= tLo + (tHi - tLo) * 0.65) lado += qx * px_ + qy * py_;
                }
        m.ladoCabeza = lado > 0 ? 1.0f : (lado < 0 ? -1.0f : 0.0f);
    }
    return m;
}

// El radio de inflado de cada clase de objeto, en fraccion del ancho de la
// textura: las herramientas y los palos, finos (el mango sale redondo y la
// cabeza no engorda de mas); las pencas, como placas; el resto (frutos,
// piedras, pedacitos), bien redondos.
enum class Forma : uint8_t { HERRAMIENTA, PLACA, REDONDO };
inline float radioPara(Forma f, int ancho) {
    const float k = f == Forma::HERRAMIENTA ? 0.08f : (f == Forma::PLACA ? 0.07f : 0.22f);
    float r = k * (float)ancho;
    return r < 0.8f ? 0.8f : r;
}

// ============================================================================
// ⭐ LA TEXTURA DEL MODELO, SIN AGUJEROS (2026-12-13)
// ============================================================================
// El modelo es la silueta REDUCIDA (celdas de hasta 8x8 pixeles) y abombada:
// cubre algo mas que el dibujo, y sus costados toman el color del borde. Con
// la textura original y la prueba de alfa, todo eso que cae fuera del dibujo
// se recortaba: dientes en el contorno y, de canto, una fila de agujeros
// (MEDIDO con el render de test_modelos_todos: el canto del hacha de cobre,
// la mitad transparente).
//
// La silueta ya la pone la GEOMETRIA, asi que el modelo se pinta con una
// copia de la textura donde cada pixel transparente toma el color del pixel
// opaco mas cercano (una busqueda en anchura desde todo lo opaco: cada pixel
// se toca una vez) y todo queda opaco. Se dibuja sin prueba de alfa: macizo.
inline void rellenarTransparente(std::vector<unsigned char>& rgba, int w, int h, unsigned char umbral = 26) {
    if (w <= 0 || h <= 0 || (int)rgba.size() < w * h * 4) return;
    const size_t n = (size_t)w * h;
    std::vector<int> cola;
    cola.reserve(n);
    std::vector<unsigned char> hecho(n, 0);
    double sr = 0, sg = 0, sb = 0, cuenta = 0;
    for (size_t i = 0; i < n; ++i)
        if (rgba[i * 4 + 3] >= umbral) {
            hecho[i] = 1;
            cola.push_back((int)i);
            sr += rgba[i * 4]; sg += rgba[i * 4 + 1]; sb += rgba[i * 4 + 2]; cuenta += 1;
        }
    for (size_t k = 0; k < cola.size(); ++k) {
        const int p = cola[k];
        const int x = p % w, y = p / w;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                const size_t q = (size_t)ny * w + nx;
                if (hecho[q]) continue;
                hecho[q] = 1;
                for (int c = 0; c < 3; ++c) rgba[q * 4 + c] = rgba[(size_t)p * 4 + c];
                cola.push_back((int)q);
            }
    }
    // Una textura sin nada opaco: gris medio.
    const unsigned char mr = cuenta > 0 ? (unsigned char)(sr / cuenta) : 128, mg = cuenta > 0 ? (unsigned char)(sg / cuenta) : 128,
                        mb = cuenta > 0 ? (unsigned char)(sb / cuenta) : 128;
    for (size_t i = 0; i < n; ++i) {
        if (!hecho[i]) { rgba[i * 4] = mr; rgba[i * 4 + 1] = mg; rgba[i * 4 + 2] = mb; }
        rgba[i * 4 + 3] = 255;
    }
}

} // namespace ModeloItem3D
