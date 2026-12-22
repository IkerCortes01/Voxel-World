// ============================================================================
// ⭐ LAS CASCADAS, VIVAS (2026-12-17)
// ============================================================================
// PEDIDO: "arregla que las cascadas no se actualizan de verdad, si un bloque
// detecta minimo un espacio de aire, lo rellenara de todas las maneras fisicas
// posibles, cayendo y creando cascadas, y esto debe ser realista y veloz".
//
// Aqui se ejecuta el MISMO motor que usa el juego (src/VHFE.h) sobre una
// rejilla, en OLAS como el juego (`tanda`: una ola cada 1/420 s). Lo que se
// comprueba es la regla del pedido: el agua dormida que tiene un hueco de
// aire al lado o debajo se pone a fluir en cuanto algo cambia (romper una
// pared, quitar el suelo, destapar, cargarse el chunk de al lado), cae en un
// chorro hasta el fondo y llena el estanque de abajo, sin crear ni
// perder agua y sin dejar nada colgado.
#include "doctest/doctest.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "VHFE.h"
#include "render/ChorroAgua.h"

namespace {

struct Rejilla {
    int X, Y, Z;
    std::vector<int> vol;
    std::vector<uint8_t> solido, arena;
    int cargadoHastaX = 1 << 30;            // las columnas con x >= esto no estan cargadas
    bool conPlaya = false;                  // aplicar la barrera de la playa (MundoVHFE::capacidad)

    Rejilla(int x, int y, int z) : X(x), Y(y), Z(z), vol((size_t)(x * y * z), 0), solido((size_t)(x * y * z), 0),
                                   arena((size_t)(x * y * z), 0) {}
    bool dentro(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < X && y < Y && z < Z; }
    size_t i(int x, int y, int z) const { return (size_t)((x * Y + y) * Z + z); }
    int volumen(int x, int y, int z) const { return dentro(x, y, z) ? vol[i(x, y, z)] : 0; }
    bool pasa(int x, int y, int z) const { return dentro(x, y, z) && !solido[i(x, y, z)]; }
    bool manantial(int, int, int) const { return false; }
    void poner(int x, int y, int z, int v) { vol[i(x, y, z)] = v; }
    bool cargado(int x, int z) const { return x >= 0 && z >= 0 && x < X && z < Z && x < cargadoHastaX; }
    // La misma regla que el juego (MundoVHFE::capacidad en main.cpp, 2026-12-17):
    // pegada a la arena, la lamina (40); encima de la lamina, una celda DE PASO
    // (0); mas arriba, aire normal. Con agua honda encima es fondo.
    int capacidad(int x, int y, int z) const {
        if (!conPlaya) return VHFE::LLENO;
        if (volumen(x, y + 1, z) >= VHFE::LLENO / 2) return VHFE::LLENO;
        for (int k = 1; k <= 2; ++k) {
            if (!dentro(x, y - k, z)) return VHFE::LLENO;
            if (arena[i(x, y - k, z)]) return k == 1 ? 40 : 0;
            if (!pasa(x, y - k, z) || volumen(x, y - k, z) > 40) return VHFE::LLENO;
        }
        return VHFE::LLENO;
    }

    void muro(int x, int y, int z) { solido[i(x, y, z)] = 1; vol[i(x, y, z)] = 0; }
    void quitar(int x, int y, int z) { solido[i(x, y, z)] = 0; }
    long long total() const { long long t = 0; for (int v : vol) t += v; return t; }
};

// Una ola entera, como la da el juego (troceada en tandas da lo mismo).
void ola(VHFE::Motor& m, Rejilla& r) { bool acabada = false; do { m.tanda(r, 1 << 20, acabada); } while (!acabada); }
int asentar(VHFE::Motor& m, Rejilla& r, int maxOlas = 20000) {
    int n = 0;
    while (m.celdasActivas() > 0 && n < maxOlas) { ola(m, r); ++n; }
    return n;
}

// La escena 'C' del banco en pequeno: una torre de piedra de 9 de alto (x de 0
// a 6) con un estanque de 5 x 2 x 2 arriba (x de 1 a 5, y 8 y 9) y, abajo, una
// pila de x 7 a 22. Paredes en z = 0 y z = 3.
struct Torre {
    Rejilla r{ 24, 14, 4 };
    long long agua = 0;
    explicit Torre(bool arena = false) {
        for (int x = 0; x < 24; ++x)
            for (int z = 0; z < 4; ++z) {
                r.muro(x, 0, z);
                if (arena && x >= 7) r.arena[r.i(x, 0, z)] = 1;
                if (z == 0 || z == 3 || x == 23) for (int y = 0; y < 14; ++y) r.muro(x, y, z);
                if (x <= 6) for (int y = 1; y <= 9; ++y) r.muro(x, y, z);
            }
        r.conPlaya = arena;
        for (int x = 1; x <= 5; ++x)
            for (int z = 1; z <= 2; ++z)
                for (int y = 8; y <= 9; ++y) { r.quitar(x, y, z); r.poner(x, y, z, 256); agua += 256; }
    }
    long long arriba() const { long long t = 0; for (int x = 1; x <= 6; ++x) for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 13; ++y) t += r.volumen(x, y, z); return t; }
    long long abajo() const { long long t = 0; for (int x = 7; x < 23; ++x) for (int z = 1; z <= 2; ++z) for (int y = 1; y <= 3; ++y) t += r.volumen(x, y, z); return t; }
};

// Celdas de aire en el chorro (x = 7, z = 1) entre lo alto del estanque de abajo
// y el labio (y = 9): un chorro continuo no tiene ninguna.
int huecosDelChorro(const Rejilla& r) {
    int fondo = 1;
    while (fondo < 10 && r.volumen(7, fondo, 1) >= VHFE::LLENO - 32) ++fondo;    // lo que ya es estanque
    int huecos = 0;
    bool hay = false;
    for (int y = 9; y >= fondo; --y) {
        if (r.volumen(7, y, 1) > 0) hay = true;
        else if (hay) ++huecos;            // aire por debajo de agua que cae
    }
    return huecos;
}

// La regla del pedido, comprobada en todo el mundo: con todo dormido, ninguna
// celda con agua tiene aire debajo ni una cornisa (aire al lado sin suelo).
int colgadas(const Rejilla& r) {
    int n = 0;
    for (int x = 0; x < r.X; ++x)
        for (int y = 1; y < r.Y; ++y)
            for (int z = 0; z < r.Z; ++z) {
                if (r.volumen(x, y, z) <= 0) continue;
                if (r.pasa(x, y - 1, z) && r.volumen(x, y - 1, z) == 0 && r.capacidad(x, y - 1, z) > 0) { ++n; continue; }
                static const int L[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
                for (const auto& d : L) {
                    const int ax = x + d[0], az = z + d[1];
                    if (!r.cargado(ax, az) || !r.pasa(ax, y, az) || r.volumen(ax, y, az) != 0) continue;
                    if (r.pasa(ax, y - 1, az) && r.volumen(ax, y - 1, az) == 0) { ++n; break; }   // cornisa
                }
            }
    return n;
}

} // namespace

TEST_CASE("Cascada viva: romper la pared de un estanque dormido lo vacia en una cascada continua hasta el fondo") {
    Torre t;
    VHFE::Motor m;
    for (int x = 1; x <= 5; ++x) for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) m.despertar(x, y, z);
    asentar(m, t.r);
    REQUIRE(m.celdasActivas() == 0);              // dormido, como el agua del mundo
    REQUIRE(t.arriba() == t.agua);
    // Se rompe la pared del borde (lo que hace World::setBlock: despertar lo de al lado).
    for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) { t.r.quitar(6, y, z); m.despertarZona(6, y, z); }
    int primeraAbajo = -1, peorHueco = 0, olas = 0;
    for (; olas < 1200 && (olas < 10 || m.celdasActivas() > 0); ++olas) {
        ola(m, t.r);
        REQUIRE(t.r.total() == t.agua);           // ni se crea ni se pierde, ola a ola
        if (primeraAbajo < 0 && t.abajo() > 0) primeraAbajo = olas;
        // Mientras queda agua arriba que verter, el chorro va entero.
        if (t.arriba() > t.agua / 3 && olas > 12) peorHueco = (std::max)(peorHueco, huecosDelChorro(t.r));
    }
    MESSAGE("estanque roto: llega abajo en la ola " << primeraAbajo << ", se asienta en " << olas
            << " olas (" << olas / 420.0 << " s); huecos en el chorro: " << peorHueco);
    CHECK(primeraAbajo >= 0);
    CHECK(primeraAbajo <= 16);                    // 8 bloques de caida: en 0,13 s ya esta abajo
    CHECK(peorHueco == 0);                        // en una caida de 8 el chorro va entero
    CHECK(m.celdasActivas() == 0);
    CHECK(t.r.total() == t.agua);
    CHECK(t.abajo() > t.agua * 9 / 10);           // la pila de abajo se lleva casi todo
    CHECK(olas < 600);                            // y todo en menos de 5 s de juego
    CHECK(colgadas(t.r) == 0);
}

TEST_CASE("Cascada viva: quitar el suelo bajo agua dormida la hace caer por el hueco") {
    Torre t;
    // Un pozo por dentro de la torre (x = 3, z = 1, de y 1 a 6) y un tunel al pie
    // (y = 1, x de 3 a 6) hasta la pila; entre el estanque y el pozo, una losa (y = 7).
    for (int y = 1; y <= 6; ++y) t.r.quitar(3, y, 1);
    for (int x = 3; x <= 6; ++x) t.r.quitar(x, 1, 1);
    VHFE::Motor m;
    for (int x = 1; x <= 5; ++x) for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) m.despertar(x, y, z);
    asentar(m, t.r);
    REQUIRE(m.celdasActivas() == 0);
    t.r.quitar(3, 7, 1);
    m.despertarZona(3, 7, 1);
    const int olas = asentar(m, t.r);
    MESSAGE("suelo quitado: se asienta en " << olas << " olas (" << olas / 420.0 << " s)");
    CHECK(t.r.total() == t.agua);
    CHECK(m.celdasActivas() == 0);
    CHECK(t.abajo() > t.agua * 8 / 10);
    CHECK(colgadas(t.r) == 0);
}

TEST_CASE("Cascada viva: una cascada tapada se para y, al destaparla, vuelve a caer") {
    Torre t;
    VHFE::Motor m;
    long long echado = t.agua;
    auto grifo = [&]() {                          // repone el fondo del estanque (x = 1)
        for (int z = 1; z <= 2; ++z) if (t.r.volumen(1, 9, z) < 256) { echado += 256 - t.r.volumen(1, 9, z); t.r.poner(1, 9, z, 256); m.despertar(1, 9, z); }
    };
    for (int z = 1; z <= 2; ++z) { t.r.quitar(6, 9, z); m.despertarZona(6, 9, z); }
    for (int k = 0; k < 40; ++k) { grifo(); ola(m, t.r); }
    // El chorro: lo que hay en x = 7 por encima del estanque de abajo (y >= 5).
    auto enChorro = [&]() { long long s = 0; for (int y = 5; y <= 9; ++y) for (int z = 1; z <= 2; ++z) s += t.r.volumen(7, y, z); return s; };
    CHECK(enChorro() > 0);                        // corre
    // Se tapa: un bloque donde estaba el labio (lo que habia se desplaza, World::setBlock).
    for (int z = 1; z <= 2; ++z) { const int v = t.r.volumen(6, 9, z); t.r.muro(6, 9, z); m.desplazar(t.r, 6, 9, z, v); }
    int k = 0;
    for (; k < 240 && enChorro() > 0; ++k) { grifo(); ola(m, t.r); }
    MESSAGE("tapada: el chorro se vacia en " << k << " olas");
    CHECK(enChorro() == 0);
    // Se destapa: vuelve a caer, y enseguida.
    for (int z = 1; z <= 2; ++z) { t.r.quitar(6, 9, z); m.despertarZona(6, 9, z); }
    int vuelve = -1;
    for (k = 0; k < 120; ++k) { grifo(); ola(m, t.r); if (vuelve < 0 && t.r.volumen(7, 5, 1) + t.r.volumen(7, 5, 2) > 0) vuelve = k; }
    MESSAGE("destapada: el chorro llega a y = 5 en la ola " << vuelve);
    CHECK(vuelve >= 0);
    CHECK(vuelve <= 60);                          // MEDIDO: 50 olas (0,42 s): el estanque vuelve a arrancar por presion
    CHECK(t.r.total() == echado);
}

TEST_CASE("Cascada viva: el agua que espero en la frontera de un chunk sin cargar cae al cargarse") {
    Torre t;
    t.r.cargadoHastaX = 7;                        // la pila de abajo (x >= 7) aun no esta cargada
    for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) t.r.quitar(6, y, z);   // el borde, abierto
    VHFE::Motor m;
    for (int x = 1; x <= 6; ++x) for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) m.despertar(x, y, z);
    asentar(m, t.r);
    CHECK(m.celdasActivas() == 0);
    const long long esperando = t.arriba();
    CHECK(esperando == t.agua);                   // nada cruzo a lo descargado
    // Llega el chunk. Antes del arreglo nadie la despertaba: se quedaba ahi para siempre.
    t.r.cargadoHastaX = 1 << 30;
    CHECK(m.celdasActivas() == 0);
    // Lo que hace ahora el juego al integrar un chunk (World::despertarAguaSinSuelo):
    // despertar el agua que el motor apunto parada frente a el (de x = 7 a 22).
    CHECK(m.esperanEnFrontera() > 0);
    m.despertarFrontera(7, 0, 16);
    const int despiertas = m.celdasActivas();
    MESSAGE("al cargarse el vecino se despiertan " << despiertas << " celdas");
    CHECK(despiertas > 0);
    CHECK(despiertas <= 8);                       // solo las del borde, no todo el estanque
    CHECK(m.esperanEnFrontera() == 0);
    asentar(m, t.r);
    CHECK(t.r.total() == t.agua);
    CHECK(t.abajo() > t.agua * 9 / 10);
    CHECK(colgadas(t.r) == 0);
}

TEST_CASE("Cascada viva: una cascada que cae sobre arena no se queda colgada en el aire") {
    // Antes la barrera de la playa daba capacidad 0 a todo el aire hasta 6 por
    // encima de la arena, y la gravedad la respetaba: el agua no podia ni
    // asomarse por el borde. Ahora cae, la arena se queda su lamina y se bebe el
    // resto (MundoVHFE::capacidad, VHFE::sitioCaida).
    Torre t(/*arena=*/true);
    VHFE::Motor m;
    for (int z = 1; z <= 2; ++z) for (int y = 8; y <= 9; ++y) { t.r.quitar(6, y, z); m.despertarZona(6, y, z); }
    const int olas = asentar(m, t.r);
    MESSAGE("sobre arena: " << olas << " olas; infiltrado " << m.est.infiltrado << " de " << t.agua);
    CHECK(m.celdasActivas() == 0);
    CHECK(t.r.total() + m.est.infiltrado == t.agua);     // lo que falta se lo bebio la arena, nada mas
    CHECK(t.arriba() < t.agua / 4);                       // salio del estanque (antes: ni una gota)
    CHECK(m.est.infiltrado > 0);                          // y la arena se bebio parte
    CHECK(colgadas(t.r) == 0);                            // nada flotando sobre la playa
    // (Lo que cae mas deprisa de lo que la arena bebe hace charca: con agua honda
    // encima, la celda de la lamina ya es FONDO, como en el juego.)
}

TEST_CASE("Cascada viva: en un terreno al azar no queda agua dormida junto a un hueco") {
    std::srand(4242);
    Rejilla r(32, 20, 32);
    for (int x = 0; x < 32; ++x)
        for (int z = 0; z < 32; ++z) {
            const int alto = 1 + std::rand() % 9;          // columnas de 1 a 9: acantilados por todas partes
            for (int y = 0; y <= alto; ++y) r.muro(x, y, z);
        }
    VHFE::Motor m;
    long long agua = 0;
    for (int k = 0; k < 220; ++k) {
        const int x = std::rand() % 32, z = std::rand() % 32;
        for (int y = 12; y <= 13; ++y) { r.poner(x, y, z, r.volumen(x, y, z) + 200); agua += 200; m.despertar(x, y, z); }
    }
    const int olas = asentar(m, r, 40000);
    MESSAGE("terreno al azar: " << olas << " olas");
    CHECK(m.celdasActivas() == 0);
    CHECK(r.total() == agua);
    CHECK(colgadas(r) == 0);
}

// ⭐ LA CAIDA ALTA, COMO SE VE (2026-12-17). PEDIDO: "cayendo y creando cascadas, y
// esto debe ser realista y veloz". El motor deja caer el agua a PAQUETES: una
// celda con agua y otra de aire ("-+.o.o.o.+.o.o.o.++##"): el orden de la ola es
// el de los despertares, y una celda suelta su agua antes o despues de recibir la
// de encima segun le toque. Se probo a ordenar la ola (MEDIDO con esta prueba y
// con "la caida alta" de test_vhfe.cpp, el mismo motor):
//   - toda la ola de abajo arriba: 0 huecos, pero el chorro continuo se apoya en
//     si mismo, se vierte de lado y el estanque se amontona (23 capas, antes 2,8);
//   - solo las celdas que caen, de abajo arriba: 8 huecos (igual que sin ordenar);
//     contando tambien las de aire que caen: 1 hueco, y montones de 7,8 a 30 capas;
//   - mas una marca de "acaba de caer" que caduca en una ola: montones de hasta 31;
//     encadenada hacia abajo: hasta 11,8.
// Ninguna sale gratis, y la marca persistente ya dejo en el juego agua de orilla
// sin dormirse nunca. El chorro se cose donde se VE: cada paquete se estira hacia
// abajo tapando el aire que tiene debajo (render/ChorroAgua.h, puenteAbajo, lo
// mismo que hace el mallador) y, si debajo esta la superficie del estanque, baja
// hasta ella. Esta prueba corre el motor y mira la columna como la dibuja el juego.
TEST_CASE("Cascada viva: el chorro de una caida alta se ve continuo, sin paquetes, y su pie toca el estanque") {
    // Una repisa de 20 con un grifo arriba; el chorro baja por x = 6.
    Rejilla r(22, 26, 5);
    for (int x = 0; x < 22; ++x)
        for (int z = 0; z < 5; ++z) {
            r.muro(x, 0, z);
            if (z == 0 || z == 4 || x == 21) for (int y = 0; y < 26; ++y) r.muro(x, y, z);
            if (x <= 5) for (int y = 1; y <= 20; ++y) r.muro(x, y, z);
            if (x == 0) for (int y = 21; y < 26; ++y) r.muro(x, y, z);
        }
    VHFE::Motor m;
    auto aire = [&](int z, int y) { return r.pasa(6, y, z) && r.volumen(6, y, z) == 0; };
    auto cae = [&](int z, int y) { return r.volumen(6, y, z) > 0 && aire(z, y - 1); };
    // Cuanto baja el dibujo de una celda que cae (lo mismo que el mallador).
    auto puente = [&](int z, int y, bool& pie) {
        return ChorroAgua::puenteAbajo(
            [&](int dy) { return aire(z, y + dy); },
            [&](int dy) -> float {
                const int v = r.volumen(6, y + dy, z);
                if (v <= 0 || cae(z, y + dy)) return -1.0f;
                return (std::max)(v / 256.0f, 0.125f);
            },
            &pie);
    };
    int huecosFisicos = 0, huecosVistos = 0, conPie = 0, flotaba = 0, muestras = 0;
    for (int t = 0; t < 400; ++t) {
        for (int x = 1; x <= 2; ++x)
            for (int z = 1; z <= 3; ++z)
                if (r.volumen(x, 21, z) < 256) { r.poner(x, 21, z, 256); m.despertar(x, 21, z); }
        ola(m, r);
        if (t < 40) continue;                      // el chorro ya llego abajo
        for (int z = 1; z <= 3; ++z) {
            int estanque = 1;                      // la primera celda de aire sobre el agua del fondo
            while (estanque < 21 && r.volumen(6, estanque, z) > 0) ++estanque;
            // De arriba abajo: el aire que tapa el paquete de encima no se ve.
            float fondoDibujado = 99.0f;           // hasta donde llega el dibujo del paquete de encima
            bool pie = false, hayPaquete = false;
            float bajaPie = 0.0f;
            for (int y = 21; y >= estanque; --y) {
                if (r.volumen(6, y, z) > 0) {
                    hayPaquete = true;
                    bool p = false;
                    const float baja = cae(z, y) ? puente(z, y, p) : 0.0f;
                    fondoDibujado = (float)y - baja;
                    pie = p;
                    bajaPie = baja;
                } else if (hayPaquete) {
                    ++huecosFisicos;
                    if ((float)y < fondoDibujado - 0.001f) ++huecosVistos;
                }
            }
            if (!hayPaquete) continue;            // (el chorro de esta fila ya paso)
            ++muestras;
            // El pie: el dibujo del ultimo paquete baja hasta la superficie del agua de abajo.
            if (pie) ++conPie;
            if (pie && bajaPie - (float)(int)bajaPie > 0.001f) ++flotaba;   // antes el pie se quedaba en lo alto de la casilla
        }
        int alto = 1;
        while (alto < 21 && r.volumen(6, alto, 2) >= VHFE::LLENO - 32) ++alto;
        if (alto > 15) break;                      // casi lleno: ya no es una caida alta
    }
    MESSAGE("caida de 20: celdas de aire en el chorro " << huecosFisicos << ", a la vista " << huecosVistos
            << "; pie tocando el estanque " << conPie << " de " << muestras
            << " (" << flotaba << " sobre una superficie a medias: antes flotaban)");
    CHECK(muestras > 150);
    CHECK(huecosFisicos > 0);                      // el motor sigue a paquetes...
    CHECK(huecosVistos == 0);                      // ...pero no se ve ninguno
    CHECK(conPie == muestras);
}
