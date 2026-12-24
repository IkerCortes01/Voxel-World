// PEDIDO: "Voxel Hydraulic Fluid Engine (VHFE) [...] elimina que el agua sea un
// bloque [...] Crea escenarios de prueba automatizados".
//
// Aqui se ejecuta el MISMO codigo que usa el juego (src/VHFE.h) sobre una
// rejilla pequena, sin mundo ni OpenGL.
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "BloqueCompuesto.h"
#include "VHFE.h"

namespace {

struct Rejilla {
    int X, Y, Z;
    std::vector<int> vol;
    std::vector<uint8_t> solido, fuente;
    int cargadoHastaX = 1 << 30;        // las columnas con x >= esto no estan cargadas
    long long escrituras = 0;

    Rejilla(int x, int y, int z) : X(x), Y(y), Z(z), vol((size_t)(x * y * z), 0), solido((size_t)(x * y * z), 0),
                                   fuente((size_t)(x * y * z), 0) {}
    bool dentro(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < X && y < Y && z < Z; }
    size_t i(int x, int y, int z) const { return (size_t)((x * Y + y) * Z + z); }
    int volumen(int x, int y, int z) const { return dentro(x, y, z) ? vol[i(x, y, z)] : 0; }
    bool pasa(int x, int y, int z) const { return dentro(x, y, z) && !solido[i(x, y, z)]; }
    bool manantial(int x, int y, int z) const { return dentro(x, y, z) && fuente[i(x, y, z)]; }
    void poner(int x, int y, int z, int v) { vol[i(x, y, z)] = v; ++escrituras; }
    bool cargado(int x, int z) const { return x >= 0 && z >= 0 && x < X && z < Z && x < cargadoHastaX; }

    void muro(int x, int y, int z) { solido[i(x, y, z)] = 1; vol[i(x, y, z)] = 0; }
    // Una caja hueca: suelo y cuatro paredes.
    void caja(int x0, int z0, int x1, int z1, int suelo, int alto) {
        for (int x = x0; x <= x1; ++x) for (int z = z0; z <= z1; ++z) {
            muro(x, suelo, z);
            if (x == x0 || x == x1 || z == z0 || z == z1) for (int y = suelo; y <= suelo + alto; ++y) muro(x, y, z);
        }
    }
    long long total() const { long long t = 0; for (int v : vol) t += v; return t; }
    // La altura del agua en una columna (la celda mas alta con agua, mas su fraccion).
    double superficie(int x, int z) const {
        for (int y = Y - 1; y >= 0; --y) if (volumen(x, y, z) > 0) return y + volumen(x, y, z) / 256.0;
        return -1.0;
    }
};

// Corre hasta que todo se duerme (o se acaban los pasos). Devuelve los pasos dados.
int asentar(VHFE::Motor& m, Rejilla& r, int maxPasos = 6000) {
    int p = 0;
    while (m.celdasActivas() > 0 && p < maxPasos) { m.paso(r, 1 << 20); ++p; }
    return p;
}

} // namespace

TEST_CASE("VHFE: el volumen del bloque es continuo y los mundos viejos se leen igual") {
    namespace A = Compuesto::Agua;
    for (int v = 1; v <= 256; ++v) {
        const BlockType b = A::conVolumen(BLOCK_AIR, v);
        CAPTURE(v);
        CHECK(A::esAgua(b));
        CHECK(A::volumenDe(b) == v);
        CHECK((int)A::nivelDe(b) == (v + 31) / 32);          // el nivel de 1 a 8 sigue acertando
    }
    CHECK(A::conVolumen(BLOCK_AIR, 0) == BLOCK_AIR);
    CHECK(A::volumenDe(BLOCK_WATER) == 256);
    CHECK(A::volumenDe(BLOCK_STONE) == 0);
    // El agua guardada antes (niveles de 1 a 8, sin parte fina) son octavos justos.
    for (int n = 1; n <= 8; ++n) CHECK(A::volumenDe(A::nuevo((uint16_t)n)) == n * 32);
    // Cambiar el volumen conserva la corriente y la orilla.
    const BlockType rio = A::conCorriente(A::nuevo(8), 2);
    CHECK(A::tieneCorriente(A::conVolumen(rio, 100)));
    CHECK(A::alturaVisual(A::conVolumen(BLOCK_AIR, 128)) == doctest::Approx(0.46875f));      // 128/256 * 15/16
    // Los liquidos que admite la arquitectura; solo el agua se simula de momento.
    CHECK(VHFE::liquido(VHFE::AGUA_DULCE).simulado);
    CHECK(!VHFE::liquido(VHFE::LAVA).simulado);
    CHECK(VHFE::liquido(VHFE::LAVA).viscosidad > VHFE::liquido(VHFE::AGUA_DULCE).viscosidad);
}

TEST_CASE("VHFE 1: un recipiente se llena poco a poco y queda nivelado") {
    Rejilla r(9, 12, 9);
    r.caja(1, 1, 7, 7, 0, 8);                   // hueco de 5 x 5
    VHFE::Motor m;
    long long vertido = 0;
    double antes = -1.0;
    for (int paso = 0; paso < 400; ++paso) {
        if (paso < 200) {                        // un chorro en el centro, desde arriba
            r.poner(4, 10, 4, r.volumen(4, 10, 4) + 64);
            vertido += 64;
            m.despertar(4, 10, 4);
        }
        m.paso(r, 1 << 20);
        CHECK(r.total() == vertido);             // ni se crea ni se pierde, paso a paso
        if (paso == 100) antes = r.superficie(2, 2);
    }
    asentar(m, r);
    CHECK(r.total() == vertido);
    CHECK(m.celdasActivas() == 0);               // se duerme sola
    CHECK(antes > 0.0);
    CHECK(r.superficie(2, 2) > antes);           // subio progresivamente
    // 200 * 64 = 12800 = 50 celdas llenas en 25 columnas: 2 celdas de alto.
    double lo = 1e9, hi = -1e9;
    for (int x = 2; x <= 6; ++x) for (int z = 2; z <= 6; ++z) {
        const double s = r.superficie(x, z);
        if (s < lo) lo = s;
        if (s > hi) hi = s;
    }
    CHECK(lo == doctest::Approx(3.0).epsilon(0.02));
    CHECK(hi - lo < 0.035);                      // plana: menos de 3,5 centesimas de bloque de desnivel
}

TEST_CASE("VHFE 2: vasos comunicantes — dos depositos unidos por un tunel se igualan") {
    Rejilla r(9, 12, 3);
    for (int x = 0; x < 9; ++x) for (int y = 0; y < 12; ++y) for (int z = 0; z < 3; ++z) r.muro(x, y, z);
    auto hueco = [&](int x, int y) { r.solido[r.i(x, y, 1)] = 0; };
    for (int y = 1; y <= 9; ++y) { hueco(1, y); hueco(7, y); }       // los dos brazos
    for (int x = 1; x <= 7; ++x) hueco(x, 1);                        // el tunel de abajo
    for (int y = 1; y <= 8; ++y) r.poner(1, y, 1, 256);              // el izquierdo, lleno hasta 8
    const long long total = r.total();
    VHFE::Motor m;
    for (int y = 1; y <= 8; ++y) m.despertar(1, y, 1);
    const int pasos = asentar(m, r, 20000);
    MESSAGE("vasos comunicantes: " << pasos << " pasos, izquierda " << r.superficie(1, 1) << ", derecha " << r.superficie(7, 1));
    CHECK(r.total() == total);
    CHECK(m.celdasActivas() == 0);
    // 8 celdas de agua: 7 llenan el tunel y el pie de los dos brazos; la que
    // queda se reparte: media celda en cada brazo, a 2,5 de altura.
    CHECK(r.superficie(7, 1) == doctest::Approx(2.5).epsilon(0.03));  // el agua SUBIO por el otro brazo
    CHECK(std::abs(r.superficie(1, 1) - r.superficie(7, 1)) < 0.05);
    CHECK(m.est.busquedas > 0);
}

TEST_CASE("VHFE 3: al romper una presa el embalse baja y el valle se llena") {
    Rejilla r(22, 10, 7);
    r.caja(0, 0, 21, 6, 0, 8);
    for (int z = 1; z <= 5; ++z) for (int y = 1; y <= 7; ++y) r.muro(8, y, z);     // la presa
    for (int x = 1; x <= 7; ++x) for (int z = 1; z <= 5; ++z) for (int y = 1; y <= 5; ++y) r.poner(x, y, z, 256);
    const long long total = r.total();
    VHFE::Motor m;
    // Dormida: sin eventos no hay nada que simular.
    CHECK(m.celdasActivas() == 0);
    CHECK(m.paso(r, 1000) == 0);
    const double embalse0 = r.superficie(4, 3);
    // Se rompe un bloque de la presa, abajo: el evento despierta SOLO esa zona.
    r.solido[r.i(8, 1, 3)] = 0;
    m.despertarZona(8, 1, 3);
    CHECK(m.celdasActivas() <= 7);
    for (int k = 0; k < 60; ++k) m.paso(r, 1 << 20);
    CHECK(r.total() == total);
    MESSAGE("presa a los 60 pasos: embalse " << r.superficie(4, 3) << " (junto a la presa " << r.superficie(7, 3) << "), valle " << r.superficie(12, 3));
    CHECK(r.superficie(7, 3) < embalse0);                             // el embalse ya va bajando
    CHECK(r.superficie(12, 3) > 0.0);                                 // y el agua ya corre por el valle
    const int pasos = asentar(m, r, 40000);
    MESSAGE("presa: " << pasos << " pasos; embalse " << r.superficie(4, 3) << ", valle " << r.superficie(18, 3));
    CHECK(r.total() == total);
    CHECK(m.celdasActivas() == 0);
    CHECK(std::abs(r.superficie(4, 3) - r.superficie(18, 3)) < 0.06);  // al mismo nivel a los dos lados
    CHECK(m.regionesActivas() == 0);                                  // y las regiones vuelven al pool
}

TEST_CASE("VHFE 4 y 8: una cascada alta y el agua bajando por una escalera") {
    // La cascada: un deposito arriba que se vierte a 30 bloques.
    Rejilla r(12, 40, 5);
    r.caja(0, 0, 11, 4, 0, 3);
    for (int x = 0; x <= 3; ++x) for (int z = 0; z < 5; ++z) r.muro(x, 30, z);     // la repisa
    for (int x = 1; x <= 2; ++x) for (int z = 1; z <= 3; ++z) r.poner(x, 31, z, 256);
    const long long total = r.total();
    VHFE::Motor m;
    for (int x = 1; x <= 2; ++x) for (int z = 1; z <= 3; ++z) m.despertar(x, 31, z);
    bool cayendo = false;
    for (int k = 0; k < 4000 && m.celdasActivas() > 0; ++k) {
        m.paso(r, 1 << 20);
        for (int y = 5; y < 28; ++y) if (r.volumen(4, y, 2) > 0) cayendo = true;     // el chorro, a media altura
    }
    CHECK(cayendo);
    CHECK(r.total() == total);
    long long arriba = 0;
    for (int x = 0; x < 12; ++x) for (int z = 0; z < 5; ++z) for (int y = 4; y < 40; ++y) arriba += r.volumen(x, y, z);
    // Casi toda acaba abajo; en la repisa solo queda la lamina que no escurre.
    CHECK(arriba < total / 6);                    // (la lamina que no escurre son hasta 40 de 256 por celda)

    // La escalera: peldanos de un bloque, el agua baja hasta el ultimo.
    Rejilla e(14, 12, 3);
    for (int x = 0; x < 14; ++x) for (int z = 0; z < 3; ++z) {
        const int alto = x < 10 ? 9 - x : 0;
        for (int y = 0; y <= alto; ++y) e.muro(x, y, z);
        if (z != 1) for (int y = 0; y < 12; ++y) e.muro(x, y, z);
    }
    for (int y = 0; y < 12; ++y) e.muro(13, y, 1);
    VHFE::Motor me;
    long long vertido = 0;
    for (int k = 0; k < 3000; ++k) {
        if (k < 40) { e.poner(0, 10, 1, e.volumen(0, 10, 1) + 64); vertido += 64; me.despertar(0, 10, 1); }
        me.paso(e, 1 << 20);
        if (k >= 40 && me.celdasActivas() == 0) break;
    }
    CHECK(e.total() == vertido);
    long long abajo = 0;
    for (int x = 10; x <= 12; ++x) abajo += e.volumen(x, 1, 1) + e.volumen(x, 2, 1);
    CHECK(abajo > vertido / 2);                   // la mayor parte llego al fondo (el resto moja los peldanos)
}

TEST_CASE("VHFE 9: poner un bloque dentro del agua la desplaza, no la borra") {
    Rejilla r(7, 8, 7);
    r.caja(0, 0, 6, 6, 0, 6);
    for (int x = 1; x <= 5; ++x) for (int z = 1; z <= 5; ++z) for (int y = 1; y <= 2; ++y) r.poner(x, y, z, 256);
    const long long total = r.total();
    VHFE::Motor m;
    const double antes = r.superficie(1, 1);
    // Un bloque en el fondo del estanque.
    const int habia = r.volumen(3, 1, 3);
    r.muro(3, 1, 3);
    const int perdido = m.desplazar(r, 3, 1, 3, habia);
    CHECK(perdido == 0);
    asentar(m, r);
    CHECK(r.total() == total);
    CHECK(r.superficie(1, 1) > antes);            // el nivel sube: el bloque ocupa sitio
    // Encerrada del todo no cabe en ningun lado: se avisa de lo que se pierde.
    Rejilla c(3, 3, 3);
    for (int x = 0; x < 3; ++x) for (int y = 0; y < 3; ++y) for (int z = 0; z < 3; ++z) c.muro(x, y, z);
    VHFE::Motor mc;
    CHECK(mc.desplazar(c, 1, 1, 1, 256) == 256);
}

TEST_CASE("VHFE 10 y 11: el agua no cruza a un chunk sin cargar y sigue al cargarse") {
    Rejilla r(32, 6, 5);
    r.caja(0, 0, 31, 4, 0, 4);
    r.cargadoHastaX = 16;                         // la mitad derecha, descargada
    // (Agua de sobra: repartida por todo el suelo tiene que quedar mas que una lamina,
    // que es lo que ya no se extiende.)
    for (int x = 1; x <= 3; ++x) for (int z = 1; z <= 3; ++z) for (int y = 1; y <= 3; ++y) r.poner(x, y, z, 256);
    const long long total = r.total();
    VHFE::Motor m;
    for (int x = 1; x <= 3; ++x) for (int z = 1; z <= 3; ++z) for (int y = 1; y <= 3; ++y) m.despertar(x, y, z);
    asentar(m, r);
    CHECK(r.total() == total);
    long long fuera = 0;
    for (int x = 16; x < 32; ++x) for (int z = 0; z < 5; ++z) for (int y = 0; y < 6; ++y) fuera += r.volumen(x, y, z);
    CHECK(fuera == 0);                            // ni una gota al otro lado
    const double borde = r.superficie(15, 2);
    CHECK(borde > 0.0);                           // llego hasta el borde y espero
    // Se carga el vecino: se despierta la frontera y el agua sigue, sin perder nada.
    r.cargadoHastaX = 1 << 30;
    for (int z = 1; z <= 3; ++z) m.despertarZona(15, 1, z);
    asentar(m, r);
    CHECK(r.total() == total);
    CHECK(r.superficie(25, 2) > 0.0);
    CHECK(std::abs(r.superficie(3, 2) - r.superficie(28, 2)) < 0.05);
}

TEST_CASE("VHFE 6, 7 y 12: un terreno al azar con obstaculos conserva el volumen siempre") {
    std::srand(12345);
    Rejilla r(40, 24, 40);
    r.caja(0, 0, 39, 39, 0, 22);
    // Colinas, cuevas y columnas.
    for (int x = 1; x < 39; ++x) for (int z = 1; z < 39; ++z) {
        const int alto = 1 + (std::rand() % 4) + ((x / 6 + z / 5) % 3);
        for (int y = 1; y <= alto; ++y) r.muro(x, y, z);
        if (std::rand() % 11 == 0) for (int y = alto; y < alto + 6; ++y) r.muro(x, y, z);
    }
    VHFE::Motor m;
    long long vertido = 0;
    for (int k = 0; k < 600; ++k) {
        if (k < 300)
            for (int q = 0; q < 6; ++q) {              // seis chorros a la vez
                const int x = 5 + q * 6, z = 7 + (q * 11) % 27;
                if (r.pasa(x, 20, z)) { r.poner(x, 20, z, r.volumen(x, 20, z) + 96 > 256 ? 256 : r.volumen(x, 20, z) + 96); }
            }
        // (lo vertido se cuenta por lo que hay: el chorro puede topar con la celda llena)
        if (k < 300) { vertido = r.total(); for (int q = 0; q < 6; ++q) m.despertar(5 + q * 6, 20, 7 + (q * 11) % 27); }
        m.paso(r, 1 << 20);
        if (k >= 300) CHECK(r.total() == vertido);
        else vertido = r.total();
    }
    asentar(m, r, 30000);
    CHECK(r.total() == vertido);
    CHECK(m.celdasActivas() == 0);
    CHECK(m.regionesActivas() == 0);
    // Nada dentro de un solido ni por encima de 256.
    for (int x = 0; x < 40; ++x) for (int y = 0; y < 24; ++y) for (int z = 0; z < 40; ++z) {
        if (r.solido[r.i(x, y, z)]) CHECK(r.vol[r.i(x, y, z)] == 0);
        CHECK(r.vol[r.i(x, y, z)] <= 256);
        CHECK(r.vol[r.i(x, y, z)] >= 0);
    }
}

TEST_CASE("VHFE 5 y 13: un oceano dormido no cuesta nada, y solo se despierta donde se toca") {
    Rejilla r(96, 20, 96);
    r.caja(0, 0, 95, 95, 0, 18);
    for (int x = 1; x < 95; ++x) for (int z = 1; z < 95; ++z) for (int y = 1; y <= 12; ++y) r.poner(x, y, z, 256);
    const long long total = r.total();            // mas de cien mil celdas de agua
    VHFE::Motor m;
    CHECK(m.celdasActivas() == 0);
    CHECK(m.regionesActivas() == 0);
    CHECK(m.memoria() < 4096);                    // el motor no guarda NADA del agua dormida
    r.escrituras = 0;
    for (int k = 0; k < 1000; ++k) CHECK(m.paso(r, 256) == 0);
    CHECK(r.escrituras == 0);
    // Se quita un bloque de agua en mitad del mar (alguien saca un cubo): solo se mueve ahi.
    r.poner(48, 12, 48, 0);
    m.despertarZona(48, 12, 48);
    long long procesadas = 0;
    for (int k = 0; k < 4000 && m.celdasActivas() > 0; ++k) procesadas += m.paso(r, 1 << 20);
    CHECK(r.total() == total - 256);
    CHECK(m.celdasActivas() == 0);
    MESSAGE("oceano de " << total / 256 << " celdas: tapar un hueco proceso " << procesadas << " celdas en total; "
            << m.regionesReservadas() << " regiones reservadas (" << m.memoria() / 1024 << " KB)");
    CHECK(procesadas < total / 256);              // muchisimo menos que recorrer el mar
    CHECK(m.regionesActivas() == 0);
    // PEDIDO: "[que] no gaste memoria ni RAM". Con todo dormido otra vez, el
    // motor ha devuelto hasta la ultima region.
    CHECK(m.regionesReservadas() == 0);
    CHECK(m.memoria() < 4096);
}

TEST_CASE("VHFE 14: muchas corrientes a la vez, medidas") {
    Rejilla r(96, 16, 96);
    r.caja(0, 0, 95, 95, 0, 14);
    VHFE::Motor m;
    // 64 columnas de agua repartidas que se derrumban a la vez.
    for (int a = 0; a < 8; ++a) for (int b = 0; b < 8; ++b)
        for (int y = 1; y <= 8; ++y) { r.poner(6 + a * 11, y, 6 + b * 11, 256); m.despertar(6 + a * 11, y, 6 + b * 11); }
    const long long total = r.total();
    const auto t0 = std::chrono::high_resolution_clock::now();
    long long celdas = 0;
    int pasos = 0, pico = 0;
    for (; pasos < 300; ++pasos) {
        if (m.celdasActivas() > pico) pico = m.celdasActivas();
        celdas += m.paso(r, 1 << 20);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - t0).count();
    MESSAGE("64 corrientes: " << celdas << " celdas en " << pasos << " pasos, " << ms << " ms ("
            << (celdas > 0 ? ms * 1e6 / (double)celdas : 0.0) << " ns por celda); pico de " << pico
            << " celdas activas, " << m.regionesReservadas() << " regiones, " << m.memoria() / 1024 << " KB");
    CHECK(r.total() == total);
    CHECK(celdas > 10000);
    // Con presupuesto (lo que hace el juego: N celdas por paso) tambien conserva.
    for (int k = 0; k < 2000; ++k) m.paso(r, 64);
    CHECK(r.total() == total);
}

TEST_CASE("VHFE: un manantial ni da ni recibe, y un charco no se extiende") {
    // El cauce de un rio en una repisa: no vierte por el borde ni riega lo de al lado.
    Rejilla r(12, 6, 5);
    r.caja(0, 0, 11, 4, 0, 4);
    r.muro(1, 1, 2); r.muro(1, 2, 2);
    r.poner(1, 3, 2, 256);
    r.fuente[r.i(1, 3, 2)] = 1;
    VHFE::Motor m;
    m.despertarZona(1, 3, 2);
    for (int k = 0; k < 400; ++k) m.paso(r, 1 << 20);
    CHECK(r.volumen(1, 3, 2) == 256);              // no se gasta
    CHECK(r.total() == 256);                       // ni crea agua
    CHECK(m.est.emitido == 0);
    CHECK(m.celdasActivas() == 0);
    // Y el agua normal de al lado no se mete en el.
    r.poner(2, 3, 2, 200);
    m.despertarZona(2, 3, 2);
    for (int k = 0; k < 400; ++k) m.paso(r, 1 << 20);
    CHECK(r.volumen(1, 3, 2) == 256);
    CHECK(r.total() == 456);
    // Un charco: una lamina fina en suelo llano se queda donde esta.
    Rejilla c(9, 4, 9);
    c.caja(0, 0, 8, 8, 0, 2);
    c.poner(4, 1, 4, 32);                          // lo que deja la lluvia o un tazon
    VHFE::Motor mc;
    mc.despertar(4, 1, 4);
    asentar(mc, c);
    CHECK(c.volumen(4, 1, 4) == 32);
    CHECK(c.total() == 32);
    // Y en el bloque: la lamina queda marcada como charco de lluvia (se seca al escampar).
    namespace A = Compuesto::Agua;
    CHECK(A::esCharcoDeLluvia(A::conVolumen(BLOCK_AIR, 32)));
    CHECK(!A::esCharcoDeLluvia(A::conVolumen(BLOCK_AIR, 41)));
    CHECK(!A::esCharcoDeLluvia(A::conVolumen(A::conVolumen(BLOCK_AIR, 20), 200)));
}

// PEDIDO: "anade sonidos del agua en movimiento, corriente, olas etc".
#include "audio/Agua.h"
TEST_CASE("Agua: el sonido de la corriente y de las olas se sintetiza, y calla sin agua") {
    const int F = 22050, N = F * 3;
    auto energia = [&](float corriente, float olas) {
        Audio::GeneradorAgua g;
        std::vector<float> s((size_t)N, 0.0f);
        g.llenar(s.data(), N, F, corriente, olas);
        double e = 0.0;
        float pico = 0.0f;
        for (int i = F; i < N; ++i) { e += (double)s[i] * s[i]; if (std::abs(s[i]) > pico) pico = std::abs(s[i]); }
        CHECK(pico < 32000.0f);                        // no satura
        return std::sqrt(e / (double)(N - F));
    };
    CHECK(energia(0.0f, 0.0f) == 0.0);                // sin agua, silencio
    const double poca = energia(0.2f, 0.0f), mucha = energia(1.0f, 0.0f), olas = energia(0.0f, 1.0f);
    CHECK(poca > 5.0);
    CHECK(mucha > poca * 2.0);                         // mas caudal, mas fuerte
    CHECK(olas > 20.0);
    CHECK(energia(1.0f, 1.0f) > mucha);
}

// PEDIDO: "que haya una barrera invisible solo de codigo [...] que solo permite
// una sola capa de agua del minimo nivel a la altura y nivel de la arena, grava
// de la superficie".
namespace {
struct RejillaConArena : Rejilla {
    std::vector<uint8_t> arena;         // las celdas de arena o grava (son solidas)
    RejillaConArena(int x, int y, int z) : Rejilla(x, y, z), arena((size_t)(x * y * z), 0) {}
    int capacidad(int x, int y, int z) const {
        // La misma regla que el juego (MundoVHFE::capacidad en main.cpp). 2026-12-17: la
        // barrera mira 2 celdas, no 6 (encima de la lamina, una celda DE PASO, 0, por la que
        // el agua cae y la arena bebe; mas arriba, aire normal: la cascada ya no cuelga).
        if (volumen(x, y + 1, z) >= VHFE::LLENO / 2) return VHFE::LLENO;     // con agua honda encima es fondo
        for (int k = 1; k <= 2; ++k) {
            if (!dentro(x, y - k, z)) return VHFE::LLENO;
            if (arena[i(x, y - k, z)]) return k == 1 ? 40 : 0;               // la lamina, y encima nada
            if (!pasa(x, y - k, z) || volumen(x, y - k, z) > 40) return VHFE::LLENO;
        }
        return VHFE::LLENO;
    }
};
}  // namespace

TEST_CASE("VHFE: sobre arena o grava de la superficie solo cabe una lamina") {
    // Una pila honda (x de 1 a 5) y, al lado, una playa de arena (x de 6 a 12)
    // un bloque mas alta. Se echa agua de sobra en la pila.
    RejillaConArena r(16, 8, 5);
    for (int x = 0; x < 16; ++x) for (int z = 0; z < 5; ++z) {
        r.muro(x, 0, z);
        if (x == 0 || x == 15 || z == 0 || z == 4) for (int y = 0; y < 8; ++y) r.muro(x, y, z);
    }
    for (int x = 6; x <= 14; ++x) for (int z = 1; z <= 3; ++z) { r.muro(x, 1, z); r.arena[r.i(x, 1, z)] = 1; }
    VHFE::Motor m;
    long long echado = 0;
    for (int k = 0; k < 400; ++k) {
        // Un grifo en la pila: se llena y rebosa hacia la playa.
        if (r.volumen(2, 3, 2) < 200) { r.poner(2, 3, 2, r.volumen(2, 3, 2) + 56); echado += 56; m.despertar(2, 3, 2); }
        m.paso(r, 1 << 20);
    }
    // (asentar() toma una Rejilla a secas y no veria la barrera: se asienta aqui.)
    for (int p = 0; p < 6000 && m.celdasActivas() > 0; ++p) m.paso(r, 1 << 20);
    // No se crea ni se pierde agua: lo que no esta, lo bebio la arena (VHFE::Motor, A2).
    CHECK(r.total() + m.est.infiltrado == echado);
    // En la playa, como mucho la lamina; y no se amontona nada encima.
    int mojadas = 0;
    for (int x = 6; x <= 14; ++x) for (int z = 1; z <= 3; ++z) {
        CHECK(r.volumen(x, 2, z) <= 40);
        CHECK(r.volumen(x, 3, z) == 0);
        if (r.volumen(x, 2, z) > 0) ++mojadas;
    }
    CHECK(mojadas > 0);                             // el agua SI llega: una capa
    // La pila, en cambio, se llena por encima del nivel de la playa.
    CHECK(r.superficie(3, 2) > 3.0);
    // Sin la barrera (el mismo mundo, sin decir capacidad) la playa se inunda.
    Rejilla& llano = r;
    VHFE::Motor m2;
    for (int x = 1; x <= 14; ++x) for (int z = 1; z <= 3; ++z) for (int y = 1; y < 8; ++y) if (llano.pasa(x, y, z)) { m2.despertar(x, y, z); }
    asentar(m2, llano);
    int hondas = 0;
    for (int x = 6; x <= 14; ++x) for (int z = 1; z <= 3; ++z) if (llano.volumen(x, 2, z) > 40) ++hondas;
    CHECK(hondas > 0);
}

// PEDIDO: "haz que en microsegundos se mueva y expanda o fluya el agua, super
// rapido y no gaste memoria ni RAM".
TEST_CASE("VHFE: el juego da pasos seguidos mientras haya tiempo, no uno cada 50 ms") {
#ifdef RAIZ_PROYECTO
    std::string raiz = RAIZ_PROYECTO;
    if (!raiz.empty() && raiz.back() != '/' && raiz.back() != '\\') raiz += '/';
    FuenteMotor::Flujo fm{raiz};
    REQUIRE(fm.good());
    const std::string m((std::istreambuf_iterator<char>(fm)), std::istreambuf_iterator<char>());
    // 2026-12-13: ya no son "pasos seguidos": una ola cada 0,25 s, como Minecraft
    // (ver test_chapuzon.cpp), troceada en tandas con el mismo tope de tiempo.
    CHECK(m.find("while (vhfe.celdasActivas() > 0 && (vhfe.olaEnCurso() || vhfeReloj >= VHFE_TICK_S)) {") != std::string::npos);
    CHECK(m.find("if (ms >= tope) break;") != std::string::npos);
    // PEDIDO: "arregla que el agua consume muchos fps": pasada la rafaga, el
    // tope baja; y el agua en reposo vuelve a tener rafaga la proxima vez.
    CHECK(m.find("if (t0 - vhfeDespiertaDesde > VHFE_RAFAGA_S) tope = VHFE_MS_SOSTENIDO;") != std::string::npos);
    CHECK(m.find("vhfeDespiertaDesde = -1.0;") != std::string::npos);
    CHECK(m.find("if (waterUpdateTimer >= 0.05) {") == std::string::npos);
    // ⭐ 2026-12-22, PEDIDO: los derrames grandes tambien x3,5. Los topes de tiempo
    // crecen igual que el reloj (420/120 = 3,5): 2 -> 7 ms y 0,90 -> 3,15 ms; y con el
    // fotograma apurado se siguen partiendo a la mitad (los FPS no quedan sin red).
    CHECK(m.find("static constexpr double VHFE_MS_TOPE = 7.0;") != std::string::npos);
    CHECK(m.find("static constexpr double VHFE_MS_SOSTENIDO = 3.15;") != std::string::npos);
    CHECK(m.find("if (msCpuSuavizado > VHFE_CPU_APURADA_MS) tope *= 0.5;") != std::string::npos);
#endif
}

// ---------------------------------------------------------------------------
// ⭐ LA CAIDA ALTA (2026-12-15). PEDIDO: "correguir que cuando cae de gran
// altura, toma esta figura, y no debe ser asi" (la captura: el agua de un pozo
// hondo se abria en ESCALERA).
// MEDIDO con este mismo escenario (un acantilado de 40 con un embalse arriba que
// se repone y vierte a un pozo de 18 x 3): al pie del chorro el agua se
// amontonaba 4,6 capas de media (5,5 en el peor momento) por encima del resto
// del estanque, en escalones que subian por la pared. Con el apoyo de 7/8
// (VHFE::apoyada): 2,8 de media y 3,8 en el peor.
namespace {
struct Pozo {
    static constexpr int H = 40, X = 24;
    Rejilla r{ X, H + 4, 5 };
    VHFE::Motor m;
    Pozo() {
        for (int x = 0; x < X; ++x) for (int y = 0; y < H + 4; ++y) { r.muro(x, y, 0); r.muro(x, y, 4); }
        for (int x = 0; x < X; ++x) for (int z = 0; z < 5; ++z) r.muro(x, 0, z);
        for (int x = 0; x <= 4; ++x) for (int y = 0; y < H; ++y) for (int z = 0; z < 5; ++z) r.muro(x, y, z);   // el acantilado
        for (int y = 0; y < H + 4; ++y) for (int z = 0; z < 5; ++z) r.muro(X - 1, y, z);
    }
    // El embalse de arriba (x de 0 a 4, dos de hondo) se repone hasta `nivel`.
    long long reponer(int nivel) {
        long long echado = 0;
        for (int x = 0; x <= 4; ++x) for (int z = 1; z <= 3; ++z) for (int y = H; y <= H + 1; ++y)
            if (r.volumen(x, y, z) < nivel) { echado += nivel - r.volumen(x, y, z); r.poner(x, y, z, nivel); m.despertar(x, y, z); }
        return echado;
    }
    void ola() { bool acabada = false; do { m.tanda(r, 1 << 20, acabada); } while (!acabada); }
    // La cota del agua que sube del fondo sin cortes (la del estanque, no la del chorro).
    double cota(int x, int z) const {
        double h = -1.0;
        for (int y = 1; y < r.Y; ++y) { const int v = r.volumen(x, y, z); if (v <= 0) break; h = y + v / 256.0; }
        return h;
    }
};
}

static void caidaAlta(int nivel, double mediaMax, double peorMax) {
    Pozo p;
    long long echado = 0;
    long long fueraDelChorro = 0;
    double sumaMonton = 0.0, peorMonton = 0.0;
    int n = 0;
    for (int paso = 1; paso <= 600; ++paso) {
        echado += p.reponer(nivel);
        p.ola();
        CHECK(p.r.total() == echado);                   // ni se crea ni se pierde
        if (paso < 150) continue;
        double alto = -1.0, lejos = 0.0;
        for (int x = 6; x <= 9; ++x) for (int z = 1; z <= 3; ++z) alto = (std::max)(alto, p.cota(x, z));
        for (int x = 15; x <= 22; ++x) for (int z = 1; z <= 3; ++z) lejos += p.cota(x, z);
        lejos /= 24.0;
        if (lejos > Pozo::H - 6) break;                 // casi lleno: ya no es una caida alta
        // El chorro baja PEGADO a la pared (x = 5): 5 capas por encima del estanque
        // no hay agua fuera de el (x >= 7). La escalera de la captura si la tenia
        // (MEDIDO antes: 1580 celdas-paso con el embalse lleno, 231 a medias).
        const int techo = (int)lejos + 5;
        for (int y = techo; y < Pozo::H; ++y)
            for (int x = 7; x < Pozo::X - 1; ++x)
                for (int z = 1; z <= 3; ++z)
                    if (p.r.volumen(x, y, z) != 0) ++fueraDelChorro;
        const double monton = alto - lejos;
        sumaMonton += monton;
        if (monton > peorMonton) peorMonton = monton;
        ++n;
    }
    REQUIRE(n > 100);
    CHECK(fueraDelChorro == 0);
    MESSAGE("embalse a " << nivel << ": monton al pie del chorro, media " << sumaMonton / n << ", peor " << peorMonton);
    CHECK(sumaMonton / n < mediaMax);
    CHECK(peorMonton < peorMax);
}

TEST_CASE("VHFE: la caida alta es una columna vertical y el estanque de abajo no se amontona en escalera") {
    caidaAlta(128, 3.5, 4.6);       // antes: media 4,6 y peor 5,5; ahora 2,8 y 3,8
    caidaAlta(256, 4.0, 5.5);       // antes: media 6,1 y peor 7,4; ahora 3,3 y 4,6
}

// PEDIDO: "se expande super lento el agua, cada 3 segundos, debe ser cada
// milisegundo". El juego da una ola cada VHFE_TICK_S (1/500 s desde 2026-12-22; 1/420 desde el 20): aqui, en olas.
TEST_CASE("VHFE: un cubo de agua se extiende por el suelo en una decima de segundo") {
    Rejilla r(41, 8, 41);
    for (int x = 0; x < 41; ++x) for (int z = 0; z < 41; ++z) r.muro(x, 0, z);
    VHFE::Motor m;
    for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) for (int y = 1; y <= 3; ++y) { r.poner(20 + x, y, 20 + z, 256); m.despertar(20 + x, y, 20 + z); }
    auto alcance = [&]() {
        int R = 0;
        for (int x = 0; x < 41; ++x) for (int z = 0; z < 41; ++z)
            if (r.volumen(x, 1, z) > 0) R = (std::max)(R, (std::max)(std::abs(x - 20), std::abs(z - 20)));
        return R;
    };
    for (int ola = 0; ola < 12; ++ola) { bool acabada = false; do { m.tanda(r, 1 << 20, acabada); } while (!acabada); }
    // 12 olas = 0,1 s de juego: el frente ya va por 6 bloques o mas (60 bloques/s).
    CHECK(alcance() >= 6);
    CHECK(r.total() == 27LL * 256);
}
