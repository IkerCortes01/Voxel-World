#pragma once
// ============================================================================
// ⭐ EL OCEANO VISTO DESDE EL MUNDO: LA MASCARA DE MAR Y LA FISICA
// ============================================================================
// PEDIDO (2026-12-15): olas grandes que "muevan entidades, items o bloques
// tirados y el jugador, y tiren con fuerza, sigan la inercia".
//
// LA MASCARA. Una rejilla de 256 x 256 columnas alrededor de la camara que
// dice, para cada columna de mundo:
//     0      nada (tierra, rio, lo no cargado o aun sin medir)
//     1      PLAYA: suelo con la cara de arriba justo a la cota del mar (63);
//            la marea alta la cubre
//     2..25  MAR ABIERTO a la cota, con (codigo - 1) bloques de agua de fondo
// Es TOROIDAL: la columna (x, z) vive en la casilla (x mod 256, z mod 256).
// Al moverse la camara solo hay que medir las tiras que entran; lo demas
// sigue valiendo. El shader la lee igual (GL_REPEAT, texelFetch con mod).
//
// MEDIDO (ver el informe del parche): medir una columna de mar cuesta ~26
// lecturas de bloque; se reparte con un presupuesto por cuadro.
//
// LA FISICA. superficie() da la cota de la lamina (con marea y ola) y la
// velocidad del agua en un punto, con la MISMA cuenta que el shader: el fondo
// suavizado (bilineal sobre los centros de columna, como GL_LINEAR), el
// desvanecido del borde de la region y Oceano::evaluar.
// ============================================================================

#include <cstdint>
#include <cmath>
#include <vector>
#include "OceanoOlas.h"

namespace Oceano {

constexpr int MASCARA_N = 256;
constexpr int MASCARA_M = MASCARA_N - 1;
constexpr uint8_t COD_NADA = 0, COD_PLAYA = 1;
inline uint8_t codigoDeMar(int fondo) {
    if (fondo < 1) fondo = 1;
    if (fondo > FONDO_MAX) fondo = FONDO_MAX;
    return (uint8_t)(1 + fondo);
}

// Mide una columna. W da: cargado(x, z), agua(x, y, z) (cualquier agua),
// aguaDeMar(x, y, z) (agua llena y quieta, sin corriente), solido(x, y, z).
template <typename W>
inline uint8_t medirColumna(W& w, int x, int z) {
    if (!w.cargado(x, z)) return COD_NADA;
    const int y = COTA_AGUA;
    if (w.aguaDeMar(x, y, z)) {
        if (w.agua(x, y + 1, z) || w.solido(x, y + 1, z)) return COD_NADA;   // tapada o mas alta
        int fondo = 1;
        while (fondo < FONDO_MAX && w.agua(x, y - fondo, z)) ++fondo;
        return codigoDeMar(fondo);
    }
    if (w.solido(x, y, z) && !w.solido(x, y + 1, z) && !w.agua(x, y + 1, z)) return COD_PLAYA;
    return COD_NADA;
}

// Una region cuadrada centrada en (cx, cz) de radio R: [c - R, c + R).
inline float bordeRegion(float lx, float lz, float radio) {
    const float m = std::fmax(std::fabs(lx), std::fabs(lz));
    const float a = 0.75f * radio, b = radio;
    float t = (m - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

struct Mascara {
    std::vector<uint8_t> cod;          // N*N, lo que se sube a la textura
    std::vector<uint8_t> medida;       // 1 = la casilla tiene su columna medida
    int ox = 0, oz = 0;                // la esquina de la ventana: [ox, ox+N)
    bool iniciada = false;
    bool sucia = false;                // hay que subirla a la GPU
    unsigned version = 0;              // cambia cuando una columna cambia de clase
    std::vector<int> pendientes;       // casillas por medir (lo que acaba de entrar)
    size_t cursorPend = 0;
    int cursorRefresco = 0;            // el repaso lento (bloques puestos y quitados)

    Mascara() : cod(MASCARA_N * MASCARA_N, 0), medida(MASCARA_N * MASCARA_N, 0) {}

    static int indice(int x, int z) { return ((z & MASCARA_M) << 8) | (x & MASCARA_M); }
    bool dentroVentana(int x, int z) const {
        return iniciada && x >= ox && x < ox + MASCARA_N && z >= oz && z < oz + MASCARA_N;
    }
    // El codigo de la columna (x, z), o NADA si no esta medida o no esta en la ventana.
    uint8_t en(int x, int z) const {
        if (!dentroVentana(x, z)) return COD_NADA;
        const int i = indice(x, z);
        return medida[i] ? cod[i] : COD_NADA;
    }

    void olvidar(int i) {
        if (cod[i] != COD_NADA) { cod[i] = COD_NADA; sucia = true; ++version; }
        if (medida[i]) { medida[i] = 0; }
        pendientes.push_back(i);
    }

    // Recoloca la ventana alrededor de (camX, camZ). Las casillas cuya columna
    // cambia se vacian (el shader las ve como NADA: el mallador sigue
    // dibujando ahi su agua, no hay agujeros) y se apuntan para medir.
    void centrar(int camX, int camZ) {
        const int nx = camX - MASCARA_N / 2, nz = camZ - MASCARA_N / 2;
        if (!iniciada) {
            ox = nx; oz = nz; iniciada = true;
            pendientes.clear(); cursorPend = 0;
            // De dentro hacia fuera: lo de cerca se mide primero.
            for (int r = 0; r <= MASCARA_N / 2; ++r)
                for (int dz = -r; dz <= r; ++dz)
                    for (int dx = -r; dx <= r; ++dx) {
                        if (std::abs(dx) != r && std::abs(dz) != r) continue;
                        const int x = camX + dx, z = camZ + dz;
                        if (!dentroVentana(x, z)) continue;
                        pendientes.push_back(indice(x, z));
                    }
            return;
        }
        if (nx == ox && nz == oz) return;
        const int dx = nx - ox, dz = nz - oz;
        const int viejoX = ox, viejoZ = oz;
        ox = nx; oz = nz;
        // Columnas de X que entran.
        if (std::abs(dx) >= MASCARA_N || std::abs(dz) >= MASCARA_N) {
            iniciada = false;
            std::fill(cod.begin(), cod.end(), COD_NADA);
            std::fill(medida.begin(), medida.end(), 0);
            sucia = true; ++version;
            centrar(camX, camZ);
            return;
        }
        if (dx != 0) {
            const int a = dx > 0 ? viejoX + MASCARA_N : nx, b = dx > 0 ? nx + MASCARA_N : viejoX;
            for (int x = a; x < b; ++x)
                for (int z = oz; z < oz + MASCARA_N; ++z) olvidar(indice(x, z));
        }
        if (dz != 0) {
            const int a = dz > 0 ? viejoZ + MASCARA_N : nz, b = dz > 0 ? nz + MASCARA_N : viejoZ;
            for (int z = a; z < b; ++z)
                for (int x = ox; x < ox + MASCARA_N; ++x) olvidar(indice(x, z));
        }
    }

    // La columna de mundo que corresponde a la casilla i en la ventana actual.
    void columnaDe(int i, int& x, int& z) const {
        const int ix = i & MASCARA_M, iz = i >> 8;
        x = ox + ((ix - ox) & MASCARA_M);
        z = oz + ((iz - oz) & MASCARA_M);
    }

    // Mide hasta `presupuesto` columnas: primero las pendientes, luego el
    // repaso lento de toda la ventana. Devuelve cuantas midio.
    template <typename W>
    int medir(W& w, int presupuesto, int presupuestoRepaso) {
        int n = 0;
        while (cursorPend < pendientes.size() && n < presupuesto) {
            const int i = pendientes[cursorPend++];
            int x, z; columnaDe(i, x, z);
            poner(i, medirColumna(w, x, z));
            ++n;
        }
        if (cursorPend >= pendientes.size()) { pendientes.clear(); cursorPend = 0; }
        for (int k = 0; k < presupuestoRepaso; ++k) {
            const int i = cursorRefresco;
            cursorRefresco = (cursorRefresco + 1) % (MASCARA_N * MASCARA_N);
            if (!medida[i]) continue;          // la mide la cola
            int x, z; columnaDe(i, x, z);
            poner(i, medirColumna(w, x, z));
            ++n;
        }
        return n;
    }
    void poner(int i, uint8_t c) {
        const uint8_t antes = medida[i] ? cod[i] : COD_NADA;
        medida[i] = 1;
        if (c != cod[i]) { cod[i] = c; sucia = true; }
        auto clase = [](uint8_t v) { return v == COD_NADA ? 0 : (v == COD_PLAYA ? 1 : 2); };
        if (clase(antes) != clase(c)) ++version;
    }

    // El fondo suavizado en (x, z) de mundo: bilineal sobre los centros de
    // columna, como GL_LINEAR en el shader (codigo - 1, y nunca negativo).
    float fondoSuave(double x, double z) const {
        const double fx = x - 0.5, fz = z - 0.5;
        const int x0 = (int)std::floor(fx), z0 = (int)std::floor(fz);
        const float tx = (float)(fx - x0), tz = (float)(fz - z0);
        const float a = (float)en(x0, z0), b = (float)en(x0 + 1, z0);
        const float c = (float)en(x0, z0 + 1), d = (float)en(x0 + 1, z0 + 1);
        const float v = (a * (1 - tx) + b * tx) * (1 - tz) + (c * (1 - tx) + d * tx) * tz;
        return v - 1.0f > 0.0f ? v - 1.0f : 0.0f;
    }
};

// ----------------------------------------------------------------------------
// LA REGION CON OLAS Y LO QUE SIENTE UN CUERPO
// ----------------------------------------------------------------------------
struct Region {
    bool activa = false;
    int cx = 0, cz = 0;        // el centro (multiplo de PASO_CENTRO)
    float radio = 96.0f;
    static constexpr int PASO_CENTRO = 8;
};

struct Agua {
    float superficie = 0.0f;   // cota de la lamina en este punto (y de mundo)
    float hLocal = 0.0f;       // la H que le toca a esta columna
    float rompe = 0.0f;        // 0..1
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;   // lo que el mar quiere imponerle (bloques/s)
};

// ¿Es (x, z) mar con olas? Si lo es, rellena `a`. Misma cuenta que el shader.
inline bool aguaEn(const Mascara& m, const Region& r, const Estado& e, double x, double z, Agua& a) {
    if (!r.activa) return false;
    const int ix = (int)std::floor(x), iz = (int)std::floor(z);
    if (ix < r.cx - (int)r.radio || ix >= r.cx + (int)r.radio ||
        iz < r.cz - (int)r.radio || iz >= r.cz + (int)r.radio) return false;
    if (m.en(ix, iz) < 2) return false;
    const float lx = (float)(x - r.cx), lz = (float)(z - r.cz);
    const float fondo = m.fondoSuave(x, z);
    const float h = alturaLocal(e.hAbierto, fondo) * bordeRegion(lx, lz, r.radio);
    const Punto p = evaluar(e, x, z, h);
    a.superficie = SUPERFICIE + e.marea + p.y;
    a.hLocal = h;
    a.rompe = rotura(e.hAbierto, fondo) * bordeRegion(lx, lz, r.radio);
    arrastre(p, h, a.rompe, a.vx, a.vz);
    a.vy = p.vy;
    return true;
}

// Lo que llena el agua la celda (x, y, z) de una columna de mar (0..1), con
// la lamina a la cota `superficie`. Bajo el agua, 1; encima de la cresta, 0.
inline float nivelCelda(float superficie, int y) {
    const float f = superficie - (float)y;
    return f <= 0.0f ? 0.0f : (f >= 1.0f ? 1.0f : f);
}

}  // namespace Oceano
