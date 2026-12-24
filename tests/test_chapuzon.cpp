// ⭐ EL AGUA QUE ANALIZA SU ENTORNO Y EL CHAPUZON (2026-12-13)
// PEDIDO: "crea una tecnologia para el agua que, analizara dos cosas importantes
// de su entorno antes de expandirse, primero, la profundidad [...] y luego la
// densidad [...] y ademas, debe ser a la velocidad que va por ejemplo el codigo
// de agua de minecraft, ademas que al tirar items, bloques sueltos y entidades y
// el jugador, en el agua, dependiendo de cuantos bloques de agua en el radio
// [...] dara un nivel de salpicar particulas de agua y dar espuma [...] su
// densidad y peso [...] y tambien para bloques en modo Falling por gravedad".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "Chapuzon.h"
#include "ItemsTirados.h"
#include "VHFE.h"

#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {
// La misma rejilla que test_vhfe.cpp (alli vive en un espacio anonimo).
struct Rej {
    int X, Y, Z;
    std::vector<int> vol;
    std::vector<unsigned char> solido;
    Rej(int x, int y, int z) : X(x), Y(y), Z(z), vol((size_t)(x * y * z), 0), solido((size_t)(x * y * z), 0) {}
    bool dentro(int x, int y, int z) const { return x >= 0 && y >= 0 && z >= 0 && x < X && y < Y && z < Z; }
    size_t i(int x, int y, int z) const { return (size_t)((x * Y + y) * Z + z); }
    int volumen(int x, int y, int z) const { return dentro(x, y, z) ? vol[i(x, y, z)] : 0; }
    bool pasa(int x, int y, int z) const { return dentro(x, y, z) && !solido[i(x, y, z)]; }
    bool manantial(int, int, int) const { return false; }
    void poner(int x, int y, int z, int v) { vol[i(x, y, z)] = v; }
    bool cargado(int x, int z) const { return x >= 0 && z >= 0 && x < X && z < Z; }
    void muro(int x, int y, int z) { solido[i(x, y, z)] = 1; vol[i(x, y, z)] = 0; }
    long long total() const { long long t = 0; for (int v : vol) t += v; return t; }
    long long totalEnY(int y) const { long long t = 0; for (int x = 0; x < X; ++x) for (int z = 0; z < Z; ++z) t += volumen(x, y, z); return t; }
};
std::string fuente(const char* ruta) {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    std::ifstream f(r + ruta, std::ios::binary);
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
} // namespace

TEST_CASE("Chapuzon: salpica segun la energia (masa y rapidez) y el agua de alrededor") {
    using namespace Chapuzon;
    const Cuerpo piedra{ 2650.0f, 572.0f }, hoja{ 400.0f, 0.05f };
    // Sin agua alrededor, o sin rapidez: nada.
    CHECK(calcular(piedra, 10.0f, 0).gotas == 0);
    CHECK(calcular(piedra, 0.1f, 33).gotas == 0);
    // Mas energia, mas salpicadura.
    const Salpicadura sP = calcular(piedra, 10.0f, 33), sH = calcular(hoja, 10.0f, 33);
    CHECK(sP.gotas > sH.gotas);
    CHECK(sP.intensidad > sH.intensidad);
    CHECK(calcular(jugador(), 12.0f, 33).gotas > calcular(jugador(), 3.0f, 33).gotas);
    // El mismo golpe en un charco salpica mucho menos que en un lago.
    const Salpicadura charco = calcular(piedra, 10.0f, 2);
    CHECK(charco.gotas < sP.gotas);
    CHECK(charco.espuma < sP.espuma);
    // Nada pasa de 1.
    CHECK(sP.intensidad <= 1.0f);
    CHECK(sP.fuerza <= 1.0f);
}

TEST_CASE("Chapuzon: la densidad da la forma — lo denso levanta columna, lo ligero abanico y espuma") {
    using namespace Chapuzon;
    // Misma masa y rapidez (misma energia), distinta densidad.
    const Salpicadura densa = calcular({ 7850.0f, 30.0f }, 8.0f, 33);
    const Salpicadura ligera = calcular({ 450.0f, 30.0f }, 8.0f, 33);
    CHECK(densa.abertura < 0.2f);
    CHECK(ligera.abertura > 0.6f);
    CHECK(ligera.espuma > densa.espuma);
    CHECK(densa.fuerza > ligera.fuerza);
    // Arquimedes.
    CHECK(flota(449.0f));
    CHECK(!flota(2650.0f));
    CHECK(fraccionHundida(500.0f) == doctest::Approx(0.5f));
    CHECK(fraccionHundida(917.0f) == doctest::Approx(0.917f));
    // Un item no pesa como un bloque entero.
    CHECK(item(2650.0f).masa == doctest::Approx(13.25f));
}

TEST_CASE("Items en el agua: lo ligero flota en la superficie, lo denso se hunde, y avisan al entrar") {
    using namespace ItemsTirados;
    // Suelo macizo en y < 2, agua de y = 2 a y = 5 (llena), aire encima.
    auto celda = [](int, int y, int) { return y < 2 ? 1.0f : 0.0f; };
    auto agua = [](int, int y, int) { return (y >= 2 && y <= 5) ? 1.0f : 0.0f; };
    std::vector<Cuerpo> c(2);
    c[0].x = 0.5f; c[0].z = 0.5f; c[0].y = 9.0f; c[0].densidad = 450.0f;     // madera
    c[1].x = 3.5f; c[1].z = 0.5f; c[1].y = 9.0f; c[1].densidad = 2650.0f;    // piedra
    bool avisoMadera = false, avisoPiedra = false;
    for (int k = 0; k < 60 * 8; ++k) {
        paso(c, 1.0f / 60.0f, celda, nullptr, 0, agua);
        if (c[0].chapuzon) { avisoMadera = true; CHECK(c[0].vChapuzon > 3.0f); c[0].chapuzon = false; }
        if (c[1].chapuzon) { avisoPiedra = true; c[1].chapuzon = false; }
    }
    CHECK(avisoMadera);
    CHECK(avisoPiedra);
    // La madera, flotando con ~45% de su alto bajo la linea del agua (y = 6).
    CHECK(c[0].y == doctest::Approx(6.0f - GROSOR * 0.45f).epsilon(0.02));
    CHECK(c[0].enAgua);
    // La piedra, en el fondo.
    CHECK(c[1].y == doctest::Approx(2.0f).epsilon(0.01));
    // Sin agua (el paso de siempre), la madera cae hasta el suelo.
    std::vector<Cuerpo> s(1);
    s[0].x = 0.5f; s[0].z = 0.5f; s[0].y = 9.0f; s[0].densidad = 450.0f;
    for (int k = 0; k < 60 * 4; ++k) paso(s, 1.0f / 60.0f, celda);
    CHECK(s[0].y == doctest::Approx(2.0f).epsilon(0.01));
}

TEST_CASE("VHFE profundidad: una lamina corre hacia la caida mas cercana y hace la cascada") {
    // Una repisa de 8 de largo a y = 3 (suelo en y = 2) con un precipicio en x = 6..7.
    Rej r(10, 8, 3);
    for (int x = 0; x < 10; ++x) for (int z = 0; z < 3; ++z) r.muro(x, 0, z);          // el fondo del valle
    for (int x = 0; x <= 5; ++x) for (int z = 0; z < 3; ++z) r.muro(x, 2, z);          // la repisa
    for (int x = 0; x < 10; ++x) { r.muro(x, 3, 0); r.muro(x, 3, 2); r.muro(x, 1, 0); r.muro(x, 1, 2); }  // un canal
    for (int y = 1; y < 8; ++y) for (int z = 0; z < 3; ++z) { r.muro(0, y, z); r.muro(9, y, z); }
    // Una lamina fina (menos que la pelicula: sola NO se extenderia) a 3 del borde.
    r.poner(3, 3, 1, 30);
    const long long total = r.total();
    VHFE::Motor m;
    m.despertarZona(3, 3, 1);
    for (int k = 0; k < 200 && m.celdasActivas() > 0; ++k) m.paso(r, 1 << 20);
    CHECK(r.total() == total);                         // se conserva
    CHECK(r.totalEnY(3) == 0);                         // nada se quedo en la repisa
    CHECK(r.totalEnY(1) == total);                     // todo cayo al valle
    // Sin caida cerca (a mas de 4), la lamina se queda (tension superficial).
    Rej q(14, 6, 3);
    for (int x = 0; x < 14; ++x) for (int z = 0; z < 3; ++z) q.muro(x, 0, z);
    for (int x = 0; x <= 11; ++x) for (int z = 0; z < 3; ++z) q.muro(x, 1, z);
    q.poner(3, 2, 1, 30);
    VHFE::Motor mq;
    mq.despertarZona(3, 2, 1);
    for (int k = 0; k < 200 && mq.celdasActivas() > 0; ++k) mq.paso(q, 1 << 20);
    CHECK(q.volumen(3, 2, 1) == 30);
}

TEST_CASE("VHFE en tandas: una ola troceada avanza el frente una celda, como un paso entero") {
    // Un canal largo y lleno de un lado: el frente avanza a una celda por ola.
    Rej r(40, 3, 3);
    for (int x = 0; x < 40; ++x) for (int z = 0; z < 3; ++z) { r.muro(x, 0, z); r.muro(x, 1, 0); r.muro(x, 1, 2); }
    for (int x = 0; x < 4; ++x) r.poner(x, 1, 1, 256);
    VHFE::Motor m;
    for (int x = 0; x < 4; ++x) m.despertarZona(x, 1, 1);
    const long long total = r.total();
    int olas = 0;
    while (olas < 6) {
        bool acabada = false;
        m.tanda(r, 1, acabada);              // de una en una: la ola mas troceada posible
        if (acabada) ++olas;
    }
    int frente = 0;
    for (int x = 0; x < 40; ++x) if (r.volumen(x, 1, 1) > 0) frente = x;
    CHECK(frente <= 3 + 6);                  // como mucho una celda por ola
    CHECK(frente > 3);                       // y si avanza
    CHECK(r.total() == total);
}

TEST_CASE("Chapuzon y agua: el juego lo usa (jugador, pecaries, items, bloques que caen; ritmo de Minecraft)") {
    const std::string m = FuenteMotor::con(fuente);
    if (m.empty()) return;
    CHECK(m.find("#include \"Chapuzon.h\"") != std::string::npos);
    CHECK(m.find("chapuzonEn(pj.x, (float)ay, pj.z, Chapuzon::jugador()") != std::string::npos);
    CHECK(m.find("Chapuzon::pecari()") != std::string::npos);
    CHECK(m.find("Chapuzon::item(cuerpos[k].densidad)") != std::string::npos);
    CHECK(m.find("Chapuzon::Cuerpo{ Fisica::densidadDe(b.tipo), Fisica::masaDe(b.tipo) }") != std::string::npos);
    CHECK(m.find("c.densidad = densidadDeItem(items[i].blockType);") != std::string::npos);
    // 2026-12-15: el ritmo de Minecraft (0,25 s) lo sustituye el pedido "debe ser cada
    // milisegundo": un paso por fotograma.
    // 2026-12-20, PEDIDO: "la velocidad de expancion del agua, aumentala un 250%": 3,5
    // veces mas olas por segundo (120 -> 420); 2026-12-22: 500 (PEDIDO "los Hz a 500").
    CHECK(m.find("static constexpr double VHFE_TICK_S = 1.0 / 500.0;") != std::string::npos);
    CHECK(m.find("hechas += vhfe.tanda(m, VHFE_TANDA, acabada);") != std::string::npos);
    // La densidad en el mallador: la pared baja hasta lo alto de la capa.
    CHECK(m.find("return (std::max)(yFondoAgua, (float)wy + alturaDe(vecino));") != std::string::npos);
}
