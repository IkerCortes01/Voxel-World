#ifndef CUEVAS_CLASICAS_H
#define CUEVAS_CLASICAS_H

#include "NoiseSystem.h"
#include <cstdint>
#include <cmath>
#include <vector>

// ============================================================================
// ⭐ CUEVAS CLASICAS (gusanos tipo Minecraft Alpha/Beta) + BARRANCOS EROSIONADOS
// ============================================================================
// PEDIDO: "has que se generen cuevas como las de minecraft en versiones viejas,
// con entradas abiertas y que las grietas gigantes sean mas realistas y con
// erocion etc"
//
// QUE AÑADE ESTE FICHERO (CaveGenerator sigue haciendo la red de ruido):
//
//   1. TUNELES GUSANO ("carver" de MC Beta 1.7). Un gusano nace en un chunk,
//      avanza paso a paso girando con inercia (yaw/pitch con derivada
//      amortiguada) y en cada paso talla un elipsoide de radio variable:
//          radio = 1.5 + sin(pi * paso/largo) * ancho
//      -> fino en los extremos, gordo en medio. A mitad de camino se bifurca
//      en dos ramas perpendiculares. Uno de cada cuatro sistemas arranca con
//      una SALA redonda (elipsoide achatado de hasta ~8 bloques de radio).
//      El suelo sale plano (se descarta lo que queda por debajo de -0.7 del
//      radio vertical), que es lo que hace que se puedan recorrer andando.
//
//   2. BOCAS ABIERTAS. Como en las versiones viejas, el gusano NO respeta la
//      superficie: si sube, la atraviesa y deja una boca en la ladera o en el
//      llano. Solo donde es TIERRA SECA (ver Columna::sueloSeco) y solo por
//      encima del nivel del mar. Bajo el mar, bajo un rio, en la playa o en el
//      anillo de un lago se mantiene la losa de siempre (SURFACE_MARGIN /
//      LOSA_LECHO): una boca ahi vaciaria el agua.
//
//   3. BARRANCOS EROSIONADOS (la "grieta gigante" bien hecha). El ravine de MC
//      era un elipsoide estirado con paredes casi verticales. Aqui:
//        - Perfil en V/U: ancho arriba, estrecho abajo, fondo redondeado.
//        - Estratos: el ancho cambia a saltos cada 3 bloques de altura ->
//          REPISAS en las paredes, como los bancos de roca de un cañon real.
//        - Erosion: ruido 3D muerde las paredes (entrantes, salientes).
//        - Ancho y hondura cambian a lo largo del recorrido, y el trazado
//          serpentea (deriva de yaw con inercia).
//        - Labio redondeado: los ultimos 6 bloques bajo la superficie se
//          abren en abanico, asi que el borde no es una arista a 90 grados.
//        - Canchal: grava amontonada al pie de las paredes y en las repisas.
//
// ----------------------------------------------------------------------------
// DETERMINISMO Y COSTURAS (el metodo clasico de MC)
// ----------------------------------------------------------------------------
// Para tallar el chunk (cx,cz) se recorren TODOS los chunks a RADIO_CHUNKS de
// distancia, se siembra un RNG con (semilla, sx, sz) y se generan sus gusanos
// completos. Solo se guardan los nodos que tocan (cx,cz). Como cada gusano es
// funcion pura de (semilla, sx, sz), el mismo gusano visto desde dos chunks
// vecinos es EXACTAMENTE el mismo: el tunel cruza la frontera sin costura.
//
// ⚠️ DOS BUGS DE MC QUE AQUI NO SE COPIAN (los dos rompian costuras):
//   - MC corta el gusano con `dx²+dz² - resto² > r²`, que NO es una cota de
//     alcance: corta gusanos que aun podian llegar. Aqui se usa
//     `dist - resto > r`, que si lo es (desigualdad triangular).
//   - En MC una sala solo se detiene si cae dentro del chunk que se talla; en
//     otro chunk seguia avanzando y tallaba otra sala en otro sitio. Aqui la
//     sala es SIEMPRE un unico paso.
//   Ninguna decision dependiente del chunk destino consume numeros del RNG:
//   el gusano avanza igual se talle donde se talle.
//
// ----------------------------------------------------------------------------
// HILOS
// ----------------------------------------------------------------------------
// GenerateColumn se llama columna a columna, pero los gusanos son por chunk.
// Se guarda la lista de nodos del chunk en una cache thread_local de 4
// entradas: NO es estado compartido (cada hilo tiene la suya) y su contenido es
// funcion pura de (semilla, cx, cz), asi que no rompe ni el determinismo ni el
// paralelismo. Las 256 columnas de un chunk reutilizan la misma entrada.
// ============================================================================

namespace TerrainGen {

class CuevasClasicas {
public:
    // Cotas que puede tallar este sistema (las del mundo son 512, pero los
    // gusanos nacen por debajo de y=128 y no suben mucho mas).
    static constexpr int ALTO          = 256;
    // Radio de busqueda de gusanos, en chunks. Un gusano mide como mucho
    // 112 pasos (7 chunks), asi que 8 garantiza que nada se queda fuera.
    static constexpr int RADIO_CHUNKS  = 8;
    static constexpr int CHUNK         = 16;

    // Lo que dice el perfil de una columna en cada cota.
    enum : uint8_t { NADA = 0, TUNEL = 1, BARRANCO = 2, GRAVA = 3 };

    // Lo que el generador de terreno sabe de la columna (esta clase no sabe
    // de biomas ni de rios: se le pasa el dato, igual que a CaveGenerator).
    struct Columna {
        int  surfaceY   = 64;
        int  nivelMar   = 62;
        int  caveMinY   = 6;
        int  margen     = 5;      // SURFACE_MARGIN
        int  losaLecho  = 8;      // LOSA_LECHO
        bool esLecho    = false;  // cauce o lago: losa bajo el lecho
        bool cercaAgua  = false;  // riverStrength > 0: orilla de un rio
        bool sueloSeco  = false;  // tierra firme: se permite abrir boca
    };

    // Perfil vertical de una columna: que hay que tallar en cada cota.
    struct Perfil {
        uint8_t v[ALTO];
        int     yMin = ALTO;      // rango tocado (para saltarse el resto)
        int     yMax = -1;
        uint8_t en(int y) const {
            return (y >= yMin && y <= yMax) ? v[y] : (uint8_t)NADA;
        }
    };

    explicit CuevasClasicas(int s) : seed(s) {}

    // ========================================================================
    // TALLAR UNA COLUMNA
    // ========================================================================
    // Rellena `p` con lo que los gusanos y barrancos vacian en (wx, wz),
    // aplicando ya las protecciones (techo, lecho, nivel del mar, bedrock).
    void TallarColumna(int wx, int wz, const Columna& c, Perfil& p) const {
        p.yMin = ALTO; p.yMax = -1;

        const int cx = divSuelo(wx), cz = divSuelo(wz);
        const Talla& t = TallaDe(cx, cz);
        if (t.tun.empty() && t.bar.empty()) return;

        // Techo permitido en general y el de la "zona de boca" (tierra seca,
        // por encima del mar). Ver la cabecera, punto 2.
        int techo = c.surfaceY - c.margen;
        if (c.esLecho) {
            const int losa = c.surfaceY - c.losaLecho;
            if (losa < techo) techo = losa;
        }
        // ⚠️ LA ORILLA, CON LOSA DOBLE. La orilla esta MAS ALTA que el agua
        // del cauce de al lado: un tunel a la cota del agua pero bajo la
        // orilla abre una ventana lateral al rio. MEDIDO (seed 12345, 256
        // chunks): con la losa simple salian 3 celdas de gusano pegadas al
        // agua de un rio, a 9 bloques bajo la orilla. Con 2x losa, 0.
        if (c.cercaAgua) {
            const int losa = c.surfaceY - 2 * c.losaLecho;
            if (losa < techo) techo = losa;
        }
        const int techoBoca = c.sueloSeco ? c.surfaceY : techo;
        // Por debajo (o igual) del mar, la boca nunca: el agua del mar vecino
        // se colaria por ella.
        const int minBoca = c.nivelMar + 1;
        const int yLo = c.caveMinY;
        auto permitido = [&](int y) -> bool {
            if (y < yLo || y >= ALTO) return false;
            if (y <= techo) return true;
            return y <= techoBoca && y >= minBoca;
        };
        const int yTope = (techoBoca > techo ? techoBoca : techo);

        const float px = (float)wx + 0.5f, pz = (float)wz + 0.5f;

        // --------------------------------------------------------------------
        // 1. TUNELES GUSANO (elipsoides con suelo plano, como MC)
        // --------------------------------------------------------------------
        for (const Nodo& n : t.tun) {
            const float dx = (px - n.x) / n.rh;
            if (dx >= 1.0f || dx <= -1.0f) continue;
            const float dz = (pz - n.z) / n.rh;
            const float d2 = dx * dx + dz * dz;
            if (d2 >= 1.0f) continue;
            int y0 = (int)floorf(n.y - n.rv), y1 = (int)ceilf(n.y + n.rv);
            if (y0 < yLo) y0 = yLo;
            if (y1 > yTope) y1 = yTope;
            for (int y = y0; y <= y1; ++y) {
                const float dy = ((float)y + 0.5f - n.y) / n.rv;
                if (dy <= -0.7f) continue;          // suelo plano
                if (d2 + dy * dy >= 1.0f) continue;
                if (!permitido(y)) continue;
                marcar(p, y, TUNEL);
            }
        }

        // --------------------------------------------------------------------
        // 2. BARRANCOS EROSIONADOS
        // --------------------------------------------------------------------
        if (!t.bar.empty()) TallarBarrancos(t, wx, wz, c, p, permitido, yTope);
    }

    // Consulta suelta (tests, depuracion). En el generador se usa
    // TallarColumna, que hace la columna entera de una vez.
    uint8_t En(int wx, int y, int wz, const Columna& c) const {
        Perfil p;
        TallarColumna(wx, wz, c, p);
        return p.en(y);
    }

    // Cuantos nodos de gusano y de barranco tocan un chunk (tests / medicion).
    void Contar(int cx, int cz, int& tuneles, int& barrancos) const {
        const Talla& t = TallaDe(cx, cz);
        tuneles = (int)t.tun.size();
        barrancos = (int)t.bar.size();
    }

    // Nodos que tocan un chunk. Uno por paso tallado del gusano/barranco.
    struct Nodo { float x, y, z, rh, rv; };
    struct NodoBarranco {
        float x, z;     // centro del cauce
        float suelo;    // cota del fondo en este paso
        float alto;     // hondura del barranco en este paso
        float rh;       // semiancho en la parte alta
        int   barranco; // indice en Talla::estratos
    };

    // Copias (la cache es por hilo y se recicla): para los tests de costura.
    std::vector<Nodo> NodosTunel(int cx, int cz) const { return TallaDe(cx, cz).tun; }
    std::vector<NodoBarranco> NodosBarranco(int cx, int cz) const { return TallaDe(cx, cz).bar; }

private:
    int seed;

    // ------------------------------------------------------------------------
    // RNG determinista (splitmix64). Pequeño y sin estado global.
    // ------------------------------------------------------------------------
    struct Rng {
        uint64_t s;
        explicit Rng(uint64_t semilla) : s(semilla) {}
        uint64_t next() {
            uint64_t z = (s += 0x9E3779B97F4A7C15ull);
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            return z ^ (z >> 31);
        }
        int nextInt(int n) {
            if (n <= 0) return 0;
            return (int)((next() >> 33) % (uint64_t)n);
        }
        float nextFloat() { return (float)(next() >> 40) * (1.0f / 16777216.0f); }
    };

    static uint64_t mezcla(int s, int a, int b, uint64_t sal) {
        uint64_t h = (uint64_t)(uint32_t)s * 0x9E3779B97F4A7C15ull;
        h ^= (uint64_t)(uint32_t)a * 0xC2B2AE3D27D4EB4Full + sal;
        h ^= (uint64_t)(uint32_t)b * 0x165667B19E3779F9ull;
        Rng r(h);
        return r.next();
    }

    static int divSuelo(int v) { return v >= 0 ? v / CHUNK : -((-v + CHUNK - 1) / CHUNK); }

    static void marcar(Perfil& p, int y, uint8_t que) {
        if (y < p.yMin) {
            // Lo que haya entre el nuevo minimo y el antiguo queda limpio.
            const int hasta = (p.yMax < 0) ? y : p.yMin - 1;
            for (int k = y; k <= hasta; ++k) p.v[k] = NADA;
            p.yMin = y;
        }
        if (y > p.yMax) {
            const int desde = (p.yMax < 0) ? y : p.yMax + 1;
            for (int k = desde; k <= y; ++k) p.v[k] = NADA;
            p.yMax = y;
        }
        // El barranco manda sobre el tunel (lleva grava, etc.); la grava se
        // decide al final.
        if (que > p.v[y]) p.v[y] = que;
    }

    // ------------------------------------------------------------------------
    // Nodos que tocan un chunk (cache por hilo)
    // ------------------------------------------------------------------------
    static constexpr int ESTRATOS = 32;

    struct Talla {
        bool valido = false;
        int  seed = 0, cx = 0, cz = 0;
        uint32_t uso = 0;
        std::vector<Nodo> tun;
        std::vector<NodoBarranco> bar;
        std::vector<float> estratos;   // ESTRATOS floats por barranco
    };

    const Talla& TallaDe(int cx, int cz) const {
        constexpr int N = 4;
        thread_local Talla cache[N];
        thread_local uint32_t reloj = 0;
        ++reloj;
        int victima = 0;
        for (int i = 0; i < N; ++i) {
            Talla& t = cache[i];
            if (t.valido && t.seed == seed && t.cx == cx && t.cz == cz) {
                t.uso = reloj;
                return t;
            }
            if (!cache[i].valido || cache[i].uso < cache[victima].uso) victima = i;
        }
        Talla& t = cache[victima];
        Construir(t, cx, cz);
        t.uso = reloj;
        return t;
    }

    void Construir(Talla& t, int cx, int cz) const {
        t.valido = true; t.seed = seed; t.cx = cx; t.cz = cz;
        t.tun.clear(); t.bar.clear(); t.estratos.clear();

        for (int sx = cx - RADIO_CHUNKS; sx <= cx + RADIO_CHUNKS; ++sx) {
            for (int sz = cz - RADIO_CHUNKS; sz <= cz + RADIO_CHUNKS; ++sz) {
                SistemaDeTuneles(t, sx, sz);
                Barranco(t, sx, sz);
            }
        }
    }

    // ========================================================================
    // TUNELES: el algoritmo de MC Beta 1.7 (MapGenCaves), con sus numeros.
    // ========================================================================
    static constexpr int PROB_SISTEMA = 10;

    void SistemaDeTuneles(Talla& t, int sx, int sz) const {
        Rng r(mezcla(seed, sx, sz, 0x5EEDCAFEull));
        int n = r.nextInt(r.nextInt(r.nextInt(40) + 1) + 1);
        // Solo 1 de cada PROB_SISTEMA chunks arranca sistemas: por eso las
        // cuevas de MC salen en racimos (un chunk con 5-20 gusanos) y no
        // repartidas. MC usaba 15; aqui 10 (ver la medicion de bocas abajo).
        if (r.nextInt(PROB_SISTEMA) != 0) n = 0;

        for (int i = 0; i < n; ++i) {
            const double x = sx * CHUNK + r.nextInt(16);
            // Sesgado hacia abajo, como en MC: rand(rand(120)+8).
            double y = r.nextInt(r.nextInt(120) + 8);
            // ⭐ SISTEMAS SOMEROS (PEDIDO: "con entradas abiertas"). En MC el
            // terreno rondaba la cota 64-70; aqui las colinas suben mas y el
            // reparto de MC (media ~30) casi nunca alcanzaba la superficie.
            // MEDIDO (seed 12345, 256 chunks): con el reparto puro de MC y
            // 1/15, 7 bocas de gusano; con 1 de cada 3 sistemas arrancando
            // entre 52 y 92 y 1/10, ver tests/test_cuevas_clasicas.cpp.
            if (r.nextInt(3) == 0) y = 52 + r.nextInt(40);
            if (y < 10.0) y = 10.0;   // por encima de la bedrock y de CAVE_MIN_Y
            const double z = sz * CHUNK + r.nextInt(16);

            int ramas = 1;
            if (r.nextInt(4) == 0) {
                // SALA: un unico elipsoide achatado (vScale 0.5).
                Gusano(t, r.next(), x, y, z, 1.0f + r.nextFloat() * 6.0f,
                       0.0f, 0.0f, -1, -1, 0.5);
                ramas += r.nextInt(4);
            }
            for (int j = 0; j < ramas; ++j) {
                const float yaw   = r.nextFloat() * 6.2831853f;
                const float pitch = (r.nextFloat() - 0.5f) * 2.0f / 8.0f;
                float ancho = r.nextFloat() * 2.0f + r.nextFloat();
                // 1 de cada 10: galeria ancha.
                if (r.nextInt(10) == 0) ancho *= r.nextFloat() * r.nextFloat() * 3.0f + 1.0f;
                Gusano(t, r.next(), x, y, z, ancho, yaw, pitch, 0, 0, 1.0);
            }
        }
    }

    void Gusano(Talla& t, uint64_t semilla, double x, double y, double z,
                float ancho, float yaw, float pitch, int paso, int largo,
                double vEscala) const {
        const double ccx = t.cx * CHUNK + 8.0, ccz = t.cz * CHUNK + 8.0;
        float dYaw = 0.0f, dPitch = 0.0f;
        Rng r(semilla);

        if (largo <= 0) {
            const int k = RADIO_CHUNKS * CHUNK - CHUNK;   // 112
            largo = k - r.nextInt(k / 4);
        }
        bool sala = false;
        if (paso == -1) { paso = largo / 2; sala = true; }
        const int bifurca = r.nextInt(largo / 2) + largo / 4;
        const bool empinado = r.nextInt(6) == 0;

        for (; paso < largo; ++paso) {
            const double rh = 1.5 + std::sin(paso * 3.14159265 / largo) * ancho;
            const double rv = rh * vEscala;
            const float cp = std::cos(pitch), sp = std::sin(pitch);
            x += std::cos(yaw) * cp;
            y += sp;
            z += std::sin(yaw) * cp;

            pitch *= empinado ? 0.92f : 0.7f;
            pitch += dPitch * 0.1f;
            yaw   += dYaw * 0.1f;
            dPitch *= 0.9f;
            dYaw   *= 0.75f;
            dPitch += (r.nextFloat() - r.nextFloat()) * r.nextFloat() * 2.0f;
            dYaw   += (r.nextFloat() - r.nextFloat()) * r.nextFloat() * 4.0f;

            if (!sala && paso == bifurca && ancho > 1.0f) {
                const uint64_t s1 = r.next();
                const float a1 = r.nextFloat() * 0.5f + 0.5f;
                const uint64_t s2 = r.next();
                const float a2 = r.nextFloat() * 0.5f + 0.5f;
                Gusano(t, s1, x, y, z, a1, yaw - 1.5707963f, pitch / 3.0f, paso, largo, 1.0);
                Gusano(t, s2, x, y, z, a2, yaw + 1.5707963f, pitch / 3.0f, paso, largo, 1.0);
                return;
            }
            // 1 de cada 4 pasos no talla (MC): estrangulamientos sueltos.
            if (!sala && r.nextInt(4) == 0) continue;

            // ¿Puede este gusano llegar todavia al chunk destino? Cota real
            // (ver cabecera): si no, se abandona -- y no consume mas RNG.
            const double ddx = x - ccx, ddz = z - ccz;
            const double resto = (double)(largo - paso);
            // rh max (1.5 + ancho) + media diagonal del chunk (11.3) + holgura.
            const double alcance = ancho + 2.0 + 16.0;
            if (std::sqrt(ddx * ddx + ddz * ddz) - resto > alcance) return;

            if (x >= ccx - 8.0 - rh && x <= ccx + 8.0 + rh &&
                z >= ccz - 8.0 - rh && z <= ccz + 8.0 + rh &&
                y + rv >= 1.0 && y - rv < (double)ALTO) {
                t.tun.push_back({ (float)x, (float)y, (float)z, (float)rh, (float)rv });
            }
            if (sala) break;
        }
    }

    // ========================================================================
    // BARRANCOS: trazado
    // ========================================================================
    // 1 de cada 45 chunks (MC usaba 50). Con el radio de 8 chunks, cualquier
    // punto del mundo tiene uno a ~5 chunks de media.
    static constexpr int PROB_BARRANCO = 45;

    void Barranco(Talla& t, int sx, int sz) const {
        Rng r(mezcla(seed, sx, sz, 0xBA77A4C0ull));
        if (r.nextInt(PROB_BARRANCO) != 0) return;

        double x = sx * CHUNK + r.nextInt(16);
        double z = sz * CHUNK + r.nextInt(16);
        float yaw   = r.nextFloat() * 6.2831853f;
        float pitch = (r.nextFloat() - 0.5f) * 0.25f;
        // Semiancho de la parte alta en el centro del recorrido: 3.5 - 8.
        const float ancho = 2.0f + r.nextFloat() * 3.0f + r.nextFloat() * 1.5f;
        // Fondo: 16-42, sesgado hacia abajo. Con honduras de 35-75 la mayoria
        // llega a la superficie (abierto) y algunos quedan enterrados bajo
        // colinas, como los de MC.
        double suelo = 16.0 + r.nextInt(r.nextInt(26) + 1);
        const float alto0 = 30.0f + r.nextFloat() * 24.0f + ancho * 2.5f;
        const int k = RADIO_CHUNKS * CHUNK - CHUNK;
        const int largo = k - r.nextInt(k / 4);

        // ESTRATOS: un multiplicador de ancho por cada 3 bloques de altura.
        // Se repite el anterior 2 de cada 3 veces -> bancos de varios estratos
        // del mismo ancho y saltos bruscos entre ellos: REPISAS.
        const int idx = (int)(t.estratos.size() / ESTRATOS);
        float e = 1.0f;
        for (int i = 0; i < ESTRATOS; ++i) {
            if (i == 0 || r.nextInt(3) == 0) e = 0.80f + r.nextFloat() * 0.38f;
            t.estratos.push_back(e);
        }
        // Fase de la onda que cambia el ancho a lo largo del recorrido.
        const float fase = r.nextFloat() * 6.2831853f;
        const float fase2 = r.nextFloat() * 6.2831853f;

        const double ccx = t.cx * CHUNK + 8.0, ccz = t.cz * CHUNK + 8.0;
        float dYaw = 0.0f, dPitch = 0.0f;

        for (int paso = 0; paso < largo; ++paso) {
            const float s = std::sin(paso * 3.14159265f / (float)largo);
            // Ancho que respira a lo largo del cauce (dos ondas no armonicas):
            // tramos angostos y ensanchamientos, no un tubo uniforme.
            const float onda = 0.5f + 0.25f * std::sin(paso * 0.11f + fase)
                                    + 0.25f * std::sin(paso * 0.047f + fase2);
            const float rh = (1.2f + s * ancho) * (0.70f + 0.55f * onda);
            const float alto = alto0 * (0.35f + 0.65f * s);

            const float cp = std::cos(pitch);
            x += std::cos(yaw) * cp;
            z += std::sin(yaw) * cp;
            suelo += std::sin(pitch) * 0.6f;   // el fondo baja/sube suave

            // Meandro: inercia de giro como MC, algo mas viva.
            pitch *= 0.7f;
            pitch += dPitch * 0.05f;
            yaw   += dYaw * 0.1f;
            dYaw   *= 0.6f;
            dPitch *= 0.8f;
            dPitch += (r.nextFloat() - r.nextFloat()) * r.nextFloat() * 2.0f;
            dYaw   += (r.nextFloat() - r.nextFloat()) * r.nextFloat() * 4.0f;

            const double ddx = x - ccx, ddz = z - ccz;
            // Lo mas lejos que un nodo puede tallar (rh max ~9.7 * 2 + 4)
            // mas la media diagonal del chunk (11.3), con holgura.
            const double alcance = 40.0;
            if (std::sqrt(ddx * ddx + ddz * ddz) - (double)(largo - paso) > alcance) return;

            // Margen horizontal: perfil (1.6 rh) x erosion (1.24) + labio (3.5).
            const double m = rh * 2.0 + 4.0;
            if (x < ccx - 8.0 - m || x > ccx + 8.0 + m ||
                z < ccz - 8.0 - m || z > ccz + 8.0 + m) continue;

            // Los extremos son menos hondos: el fondo sube hacia las puntas.
            float sueloNodo = (float)suelo + (1.0f - s) * alto0 * 0.45f;
            if (sueloNodo < 9.0f) sueloNodo = 9.0f;
            t.bar.push_back({ (float)x, (float)z, sueloNodo, alto, rh, idx });
        }
    }

    // ========================================================================
    // BARRANCOS: seccion transversal erosionada
    // ========================================================================
    template <typename Permitido>
    void TallarBarrancos(const Talla& t, int wx, int wz, const Columna& c,
                         Perfil& p, const Permitido& permitido, int yTope) const {
        constexpr int MAXN = 96;
        struct Cerca { float d; const NodoBarranco* n; };
        Cerca cerca[MAXN];
        int nc = 0;
        const float px = (float)wx + 0.5f, pz = (float)wz + 0.5f;
        float yBajo = 1e9f, yAlto = -1e9f;
        for (const NodoBarranco& n : t.bar) {
            const float dx = px - n.x, dz = pz - n.z;
            const float lim = n.rh * 2.0f + 4.0f;
            if (dx > lim || dx < -lim || dz > lim || dz < -lim) continue;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d > lim) continue;
            if (nc < MAXN) cerca[nc++] = { d, &n };
            if (n.suelo < yBajo) yBajo = n.suelo;
            if (n.suelo + n.alto > yAlto) yAlto = n.suelo + n.alto;
        }
        if (nc == 0) return;

        int y0 = (int)floorf(yBajo);
        // Si el barranco llega a la superficie, se talla hasta ella (abierto);
        // si no, hasta su propio techo.
        int y1 = (int)ceilf(yAlto);
        const bool llegaArriba = yAlto >= (float)(c.surfaceY - 3);
        if (llegaArriba) y1 = c.surfaceY;
        if (y1 > yTope) y1 = yTope;
        if (y0 < c.caveMinY) y0 = c.caveMinY;
        if (y1 >= ALTO) y1 = ALTO - 1;
        if (y0 > y1) return;

        const float* estr = t.estratos.data();
        int fondo = -1;           // cota mas baja tallada por el barranco
        float distFondo = 1.0f;   // distancia normalizada en el fondo

        for (int y = y0; y <= y1; ++y) {
            const float fy = (float)y + 0.5f;
            float mejor = 1e9f;
            float rMejor = 1.0f;   // radio del nodo que da `mejor` (para el labio)
            for (int i = 0; i < nc; ++i) {
                const NodoBarranco& n = *cerca[i].n;
                float h = (fy - n.suelo) / n.alto;      // 0 fondo .. 1 techo
                if (h < 0.0f) continue;
                float f;
                if (h <= 1.0f) {
                    // PERFIL EN V/U: fondo estrecho (0.25 rh) y paredes que
                    // se abren hacia arriba hasta 1.35 rh (5.4 veces el fondo).
                    // pow 0.75: la curva sube rapido abajo (cuenco en U) y
                    // luego casi recta (laderas en V).
                    //
                    // MEDIDO (seed 4242, barranco de 73 de hondo, rh 6.5): con
                    // 0.28 + 0.72 h^0.55 salia 6 de ancho abajo, 9 a media
                    // altura y 14 arriba: una raja casi vertical. Con esta
                    // curva, ver la seccion en tests/test_cuevas_clasicas.cpp.
                    f = 0.25f + 1.10f * powf(h, 0.75f);
                    // Fondo redondeado: el ultimo 6% cierra en cuenco.
                    if (h < 0.06f) f *= 0.55f + 0.45f * (h / 0.06f);
                    // Techo: si este barranco NO llega a la superficie, cierra
                    // en boveda en el ultimo 20% (grieta enterrada).
                    if (!llegaArriba && h > 0.80f) {
                        const float q = (h - 0.80f) / 0.20f;
                        f *= std::sqrt(1.0f - q * q);
                    }
                } else {
                    // Por encima de su hondura nominal y hasta la superficie:
                    // pared vertical (solo si el barranco es abierto).
                    if (!llegaArriba) continue;
                    f = 1.35f;
                }
                // Repisas: ancho por estratos de 3 bloques.
                int ie = (int)((fy - n.suelo) / 3.0f);
                if (ie < 0) ie = 0;
                if (ie >= ESTRATOS) ie = ESTRATOS - 1;
                f *= estr[n.barranco * ESTRATOS + ie];
                const float r = n.rh * f;
                if (r <= 0.05f) continue;
                const float dn = cerca[i].d / r;
                if (dn < mejor) { mejor = dn; rMejor = r; }
            }
            // 1.24 de erosion + hasta 3.5 bloques de labio sobre un radio >= 1.
            if (mejor > 1.24f + 3.5f / rMejor) continue;

            float limite = 1.0f;
            // EROSION: el ruido muerde la pared (solo se evalua cerca de ella).
            if (mejor > 0.55f) {
                const float rug = Noise::simplex3D(seed + 2645197,
                                                   (float)wx * 0.11f, fy * 0.15f,
                                                   (float)wz * 0.11f);
                limite += 0.24f * rug;
            }
            // LABIO REDONDEADO: los 6 ultimos bloques bajo la superficie se
            // abren en abanico, hasta 3.5 bloques mas en la cota de superficie
            // (curva cuadratica -> borde romo, no arista a 90 grados). En
            // BLOQUES y no en proporcion del radio: un barranco ancho no
            // necesita un labio mas ancho, la intemperie come lo mismo. Solo
            // en tierra seca: es la unica donde el barranco puede abrirse.
            if (c.sueloSeco && llegaArriba && y > c.surfaceY - 6) {
                const float k = (float)(y - (c.surfaceY - 6)) / 6.0f;
                limite += 3.5f * k * k / rMejor;
            }
            if (mejor >= limite) continue;
            if (!permitido(y)) continue;

            marcar(p, y, BARRANCO);
            if (fondo < 0) { fondo = y; distFondo = mejor / limite; }
        }

        if (fondo < 0) return;

        // --------------------------------------------------------------------
        // CANCHAL: grava al pie de las paredes y en las repisas.
        // --------------------------------------------------------------------
        // En el fondo, mas grava cuanto mas cerca de la pared (los conos de
        // derrubios se apoyan en ella); en el centro del cauce, casi nada.
        // En cada repisa (celda de barranco con roca debajo), una capa suelta
        // 1 de cada 4 veces (con 1 de cada 2 las paredes salian moteadas).
        const uint32_t h = Noise::rawHash2D(seed + 2758953, wx, wz);
        const float azar = (float)(h & 0xFFFFu) / 65535.0f;
        const float pared = Noise::clamp((distFondo - 0.35f) / 0.6f, 0.0f, 1.0f);
        int canchal = (int)(pared * 2.6f + azar * 1.2f);
        for (int y = fondo; y < fondo + canchal && y <= p.yMax; ++y) {
            if (p.v[y] != BARRANCO) break;
            // No tapar la boca de un barranco poco hondo: deja al menos 2 de aire.
            if (y >= c.surfaceY - 1) break;
            p.v[y] = GRAVA;
        }
        for (int y = fondo + 1; y <= p.yMax; ++y) {
            if (p.v[y] == BARRANCO && p.v[y - 1] == NADA && y < c.surfaceY - 1) {
                if (((h >> (16 + (y & 7) * 2)) & 3u) == 0u) p.v[y] = GRAVA;
            }
        }
    }
};

} // namespace TerrainGen

#endif // CUEVAS_CLASICAS_H
