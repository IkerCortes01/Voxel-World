// ============================================================================
// LA ESPUMA Y LOS LAGOS
// ============================================================================
// PEDIDO: "arregla los rios, lagos y oceanos para que tengan corrientes, solo
// particulas blancas de espuma [...] que salpican gotas de agua o fluyen
// uniforme, y haz mas grandes y anchos los rios y lagos y mas profundos la
// mayoria".

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "Espuma.h"
#include "Oleaje.h"
#include "terrain/RiverGenerator.h"
#include "terrain/TerrainGenerator.h"

namespace {

// Un mundo de mentira: suelo en y < 10; agua en y = 10 donde lo diga `agua`.
struct Estanque {
    // un rio a lo largo de X (z de 0 a 5) que corre hacia +X y acaba en una
    // pared en x = 20; un lago quieto (z de 20 a 60); el resto, tierra seca.
    bool cascada = false;
    bool esRio(int x, int z) const { return z >= 0 && z <= 5 && x >= -40 && x < 20; }
    bool esLago(int x, int z) const { return z >= 20 && z <= 60 && x >= -30 && x <= 30; }
    bool esAgua(int x, int y, int z) const {
        if (y == 10) return esRio(x, z) || esLago(x, z);
        if (cascada && y == 11) return x == -41 && z >= 0 && z <= 5;        // agua mas alta, al lado
        return false;
    }
    bool esSolido(int x, int y, int z) const {
        if (y < 10) return true;
        if (y == 10) return !esAgua(x, y, z);       // la orilla, a ras del agua
        return false;
    }
    float altura(int, int, int) const { return 0.9f; }
    bool corriente(int x, int y, int z, float& vx, float& vz) const {
        vx = vz = 0.0f;
        if (y == 10 && esRio(x, z)) { vx = 1.3f; return true; }
        return false;
    }
};

// Un mar abierto: agua de y = 0 a y = 10 en todas partes menos en una isla
// (x de 40 a 44), y con oleaje pleno.
struct Mar {
    bool isla(int x) const { return x >= 40 && x <= 44; }
    bool esAgua(int x, int y, int) const { return y >= 0 && y <= 10 && !isla(x); }
    bool esSolido(int x, int y, int) const { return y < 0 || (y <= 10 && isla(x)); }
    float altura(int, int, int) const { return 0.9375f; }
    bool corriente(int, int, int, float& vx, float& vz) const { vx = vz = 0.0f; return false; }
    float oleaje(int, int, int) const { return 1.0f; }
};

std::string raizOlas() {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    return r;
#else
    return {};
#endif
}
std::string leerOlas(const std::string& ruta) {
    std::ifstream f(ruta, std::ios::binary);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

}  // namespace

// PEDIDO: "que el oceano, sus olas sean niveles de agua moviendose en la
// superficie del agua, arriba y luego bajan".
TEST_CASE("Oleaje: la superficie sube y baja a escalones de un pixel, y solo el mar hondo se mueve entero") {
    // Cuanto le toca a cada columna.
    CHECK(Oleaje::amplitudDeColumna(0, false, true) == 0.0f);                    // la orilla: nada
    CHECK(Oleaje::amplitudDeColumna(3, false, true) == doctest::Approx(0.5f));
    CHECK(Oleaje::amplitudDeColumna(6, false, true) == doctest::Approx(1.0f));
    CHECK(Oleaje::amplitudDeColumna(40, false, true) == doctest::Approx(1.0f));  // mas fondo no es mas ola
    CHECK(Oleaje::amplitudDeColumna(9, false, false) < 0.4f);                    // un lago, un tercio
    CHECK(Oleaje::amplitudDeColumna(9, true, false) < 0.1f);                     // un rio, casi nada
    CHECK(Oleaje::esCotaDeMar(62));
    CHECK_FALSE(Oleaje::esCotaDeMar(70));
    // El codigo que viaja al shader: de 0 a 15, ida y vuelta.
    CHECK(Oleaje::codigo(0.0f) == 0);
    CHECK(Oleaje::codigo(1.0f) == Oleaje::CODIGOS);
    CHECK(Oleaje::codigo(7.0f) == Oleaje::CODIGOS);
    CHECK(Oleaje::amplitudDeCodigo(Oleaje::codigo(0.6f)) == doctest::Approx(0.6f));

    // En un punto fijo del mar, la superficie sube Y baja, y siempre queda en
    // un escalon de 1/16.
    float mas = 0.0f, menos = 0.0f;
    int cambios = 0;
    float antes = Oleaje::altura(100.0f, 200.0f, 0.0f, 1.0f);
    for (float tt = 0.0f; tt < 60.0f; tt += 0.05f) {
        const float h = Oleaje::altura(100.0f, 200.0f, tt, 1.0f);
        CHECK(std::fabs(h * 16.0f - std::round(h * 16.0f)) < 1e-4f);
        CHECK(std::fabs(h - antes) <= Oleaje::ESCALON * 2.0f + 1e-4f);             // sin saltos: de nivel en nivel
        if (h != antes) ++cambios;
        antes = h;
        mas = std::max(mas, h);
        menos = std::min(menos, h);
    }
    CHECK(mas >= 0.25f);
    CHECK(menos <= -0.25f);
    CHECK(mas <= Oleaje::ALTO + Oleaje::ESCALON);
    CHECK(cambios > 40);
    // Sin amplitud no se mueve; con poca, poco.
    for (float tt = 0.0f; tt < 20.0f; tt += 0.3f) {
        CHECK(Oleaje::altura(5.0f, 9.0f, tt, 0.0f) == 0.0f);
        CHECK(std::fabs(Oleaje::altura(5.0f, 9.0f, tt, 0.2f)) <= 0.0626f + 1e-4f);
    }
    // La ola cabe un numero entero de veces en un chunk: 16 bloques mas alla, igual.
    for (float tt : { 0.0f, 3.3f, 17.9f })
        CHECK(Oleaje::forma(3.0f, 7.0f, tt) == doctest::Approx(Oleaje::forma(3.0f + 16.0f, 7.0f - 32.0f, tt)).epsilon(0.001));
    // La espuma, solo en lo alto de la ola.
    int conEspuma = 0, total = 0;
    for (float x = 0.0f; x < 64.0f; x += 0.5f)
        for (float z = 0.0f; z < 64.0f; z += 0.5f) {
            ++total;
            const float e = Oleaje::espumaDeCresta(x, z, 4.0f, 1.0f);
            if (e > 0.0f) { ++conEspuma; CHECK(Oleaje::forma(x, z, 4.0f) > 0.45f); }
        }
    CHECK(conEspuma > 0);
    CHECK(conEspuma * 3 < total);          // la cresta es la menor parte del mar
}

// PEDIDO: "que el cambio [...] del agua sea mas suave, realista y cambie de
// color mas lento".
TEST_CASE("Agua: el color cambia con el fondo la mitad de deprisa que antes") {
    CHECK(Oleaje::sombraDeFondo(0.0f) == 0.0f);
    CHECK(Oleaje::sombraDeFondo(6.0f) == doctest::Approx(0.21f));       // antes, 0.42 ya a los 6
    CHECK(Oleaje::sombraDeFondo(12.0f) == doctest::Approx(0.42f));
    CHECK(Oleaje::sombraDeFondo(50.0f) == doctest::Approx(0.42f));
    for (float d = 0.0f; d < 12.0f; d += 1.0f)
        CHECK(Oleaje::sombraDeFondo(d + 1.0f) - Oleaje::sombraDeFondo(d) == doctest::Approx(0.035f));
}

// PEDIDO: "que las caras norte, sur, este y oeste no se rendericen y no se
// vean" y lo del oleaje. El mallador y el shader viven en main.cpp y en
// TerrenoGL.h: se comprueba sobre el codigo.
TEST_CASE("Agua: sin paredes, un solo mallador, y el shader dice lo mismo que Oleaje.h") {
    const std::string raiz = raizOlas();
    REQUIRE_FALSE(raiz.empty());
    const std::string m = leerOlas(raiz + "src/main.cpp");
    const std::string g = leerOlas(raiz + "src/render/TerrenoGL.h");
    REQUIRE_FALSE(m.empty());
    REQUIRE_FALSE(g.empty());
    // PEDIDO posterior: "arregla que las caras de los lados no se renderizan,
    // haz que ya se dibujen sin dar lag". Las paredes vuelven, pero solo donde
    // se ven: nunca entre agua y agua, y contra un bloque macizo tampoco.
    CHECK(m.find("if (isWater && dy == 0 && !cae) return false;") == std::string::npos);
    CHECK(m.find("if (isWater && esAguaCualquiera(vecino)) return false;") != std::string::npos);
    // Y el borde de arriba de la pared ondea con la superficie.
    CHECK(m.find("uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[2]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);") != std::string::npos);
    // El tipo de agua (render/AguaTipo.h) viaja en la parte entera de la V.
    CHECK(m.find("vTipoAgua = AguaTipo::codigoV(tipoA);") != std::string::npos);
    // Ni cara de abajo: el agua es una lamina, que se ve por las dos caras.
    CHECK(m.find("(!isWater || (cae && bottomNeighbor == BLOCK_AIR)) && caraLiquida(block, bottomNeighbor, -1)") != std::string::npos);
    {
        const size_t ola = m.find("g_tiempoDeOla = (float)std::fmod(glfwGetTime(), 3600.0);\n        // ");
        const size_t ola2 = ola != std::string::npos ? ola : m.find("g_tiempoDeOla = (float)std::fmod(glfwGetTime(), 3600.0);\r\n        // ");
        REQUIRE(ola2 != std::string::npos);
        const size_t apaga = m.find("glDisable(GL_CULL_FACE);", ola2);
        const size_t pinta = m.find("dibujarBatchesAgua(/*soloProfundidad=*/true);", ola2);
        const size_t enciende = m.find("glEnable(GL_CULL_FACE);      // (se apago para la lamina del agua)", ola2);
        REQUIRE(apaga != std::string::npos);
        REQUIRE(pinta != std::string::npos);
        REQUIRE(enciende != std::string::npos);
        CHECK(apaga < pinta);
        CHECK(pinta < enciende);
    }
    // El agua con nivel ya no tiene su rama aparte, con paredes y de un solo tono.
    CHECK(m.find("auto ladoAgua = [&]") == std::string::npos);
    CHECK(m.find("esCeldaDeCapas(block) || Compuesto::Agua::esAgua(block)) {") == std::string::npos);
    // El fondo se cuenta hasta 12 y el oscuro sale de Oleaje.
    CHECK(m.find("1.0f - 0.07f * (float)hondura") == std::string::npos);
    CHECK(m.find("Oleaje::sombraDeFondo((float)hondura)") != std::string::npos);
    // La tapa lleva el codigo del oleaje en la U de sus cuatro esquinas.
    for (const char* e : { "olaEsq[0]); uvCoords", "olaEsq[1]); uvCoords", "olaEsq[2]); uvCoords", "olaEsq[3]); uvCoords" })
        CHECK(m.find(e) != std::string::npos);
    // El shader: las mismas cifras que Oleaje::forma / altura / codigo.
    CHECK(Oleaje::K == doctest::Approx(0.39269908f));
    CHECK(Oleaje::ALTO == doctest::Approx(0.34f));
    CHECK(Oleaje::PASO_UV == 8.0f);
    CHECK(Oleaje::CODIGOS == 15);
    // 2026-12-06: el codigo lleva encima el bit de orilla (+16): se separa antes.
    CHECK(g.find("float codT = floor((aUV.x + 0.5) / 8.0);") != std::string::npos);
    CHECK(g.find("float cod = codT - 16.0 * orilla;") != std::string::npos);
    CHECK(g.find("float amp = cod / 15.0;") != std::string::npos);
    CHECK(g.find("0.52 * sin(0.39269908 * aPos.x - 0.9 * uOla.y)") != std::string::npos);
    CHECK(g.find("0.28 * sin(0.39269908 * (aPos.x + 2.0 * aPos.z) - 1.3 * uOla.y)") != std::string::npos);
    CHECK(g.find("0.20 * sin(0.39269908 * (aPos.z - 2.0 * aPos.x) + 1.1 * uOla.y)") != std::string::npos);
    CHECK(g.find("p.y += floor(amp * 0.34 * f * 16.0 + 0.5) / 16.0;") != std::string::npos);
    CHECK(g.find("vEspuma = amp * smoothstep(0.45, 0.90, f);") != std::string::npos);
}

// PEDIDO: "que la espuma sea 3D y realista [...] y [las olas] saquen espuma".
TEST_CASE("Espuma: tiene volumen, y en el mar nace en la cresta de la ola y rompe en la orilla") {
    // Un copo es un monton de burbujas con alto, no una mancha plana.
    Espuma::Sistema s;
    s.copo(5.0f, 10.9f, 5.0f, 0.0f, 0.0f);
    REQUIRE(s.motas.size() == 1);
    Espuma::Mota m = s.motas[0];
    Espuma::Cubo q[Espuma::MAX_CUBOS];
    m.vida = m.vidaMax * 0.5f;
    const int enMedio = Espuma::Sistema::cubos(m, q);
    CHECK(enMedio >= 2);
    CHECK(enMedio <= Espuma::MAX_CUBOS);
    for (int i = 0; i < enMedio; ++i) {
        CHECK(q[i].lado > 0.02f);
        CHECK(q[i].alto > 0.01f);
        CHECK(q[i].alto < q[i].lado);                       // burbujas bajas, no torres
        CHECK(q[i].y < m.y);                                // medio hundida...
        CHECK(q[i].y + q[i].alto > m.y);                    // ...pero asoma
        CHECK(std::fabs(q[i].x - m.x) <= m.tam + 1e-4f);
        CHECK(std::fabs(q[i].z - m.z) <= m.tam + 1e-4f);
    }
    // Siempre el mismo monton para la misma mota.
    Espuma::Cubo q2[Espuma::MAX_CUBOS];
    CHECK(Espuma::Sistema::cubos(m, q2) == enMedio);
    CHECK(q2[0].lado == q[0].lado);
    // Nace pequeno y se esponja; al final revientan las de fuera y queda el centro.
    m.vida = m.vidaMax * 0.98f;
    Espuma::Sistema::cubos(m, q2);
    CHECK(q2[0].lado < q[0].lado);
    m.vida = m.vidaMax * 0.02f;
    CHECK(Espuma::Sistema::cubos(m, q2) == 1);
    m.vida = 0.0f;
    CHECK(Espuma::Sistema::cubos(m, q2) == 0);
    // Una gota es un cubito.
    Espuma::Sistema g;
    g.salpicar(1.0f, 12.0f, 1.0f, 1, 1.0f);
    REQUIRE(g.motas.size() == 1);
    CHECK(Espuma::Sistema::cubos(g.motas[0], q2) == 1);
    CHECK(q2[0].alto == q2[0].lado);

    // En el mar: la espuma del oleaje nace en lo alto de la ola y va con ella.
    Mar mar;
    Espuma::Sistema o;
    o.reloj = 7.0f;
    for (int k = 0; k < 40; ++k) o.sembrar(mar, 0.0f, 10.0f, 0.0f, 0.25f);
    int deOla = 0, gotas = 0;
    for (const Espuma::Mota& x : o.motas) {
        if (x.gota) { ++gotas; continue; }
        if (x.ola <= 0.0f) continue;
        ++deOla;
        CHECK(Oleaje::espumaDeCresta(x.x, x.z, 7.0f, 1.0f) > 0.0f);
        CHECK(x.y == doctest::Approx(10.0f + 0.9375f + 0.03f));
    }
    CHECK(deOla > 20);
    // Y junto a la isla (x de 40 a 44) la ola rompe: sin isla a la vista no hay
    // casi gotas; pegado a ella, si.
    Espuma::Sistema orilla;
    orilla.reloj = 7.0f;
    for (int k = 0; k < 200; ++k) { orilla.reloj = 7.0f + 0.37f * (float)k; orilla.sembrar(mar, 42.0f, 10.0f, 0.0f, 0.25f); orilla.motas.erase(
        std::remove_if(orilla.motas.begin(), orilla.motas.end(), [](const Espuma::Mota& x) { return !x.gota && x.ola <= 0.0f; }),
        orilla.motas.end()); if ((int)orilla.motas.size() > 400) break; }
    int rompe = 0;
    for (const Espuma::Mota& x : orilla.motas)
        if (!x.gota && (std::floor(x.x) == 39.0f || std::floor(x.x) == 45.0f)) ++rompe;
    CHECK(rompe > 0);
}

TEST_CASE("Espuma: sale donde el agua corre, va con la corriente y no pisa tierra") {
    Estanque w;
    Espuma::Sistema s;
    for (int k = 0; k < 120; ++k) { s.sembrar(w, 0.0f, 11.0f, 3.0f, 0.05f); s.paso(w, 0.05f); }
    REQUIRE(s.copos() > 20);
    CHECK((int)s.motas.size() <= Espuma::MAX_MOTAS);
    int enRio = 0, enLago = 0;
    for (const Espuma::Mota& m : s.motas) {
        if (m.gota) continue;
        const int x = (int)std::floor(m.x), z = (int)std::floor(m.z);
        CHECK(w.esAgua(x, 10, z));                    // siempre sobre agua
        CHECK(m.y == doctest::Approx(10.93f));        // posada en la superficie
        if (w.esRio(x, z)) { ++enRio; CHECK(m.vx == doctest::Approx(1.3f)); CHECK(m.vz == 0.0f); }
        else ++enLago;
    }
    // Mucha mas en el rio que en el lago, que es mayor pero esta quieto.
    CHECK(enRio > enLago);
}

TEST_CASE("Espuma: en el agua quieta y abierta fluye uniforme, despacio") {
    Estanque w;
    Espuma::Sistema s;
    for (int k = 0; k < 400; ++k) { s.sembrar(w, 0.0f, 11.0f, 40.0f, 0.05f); s.paso(w, 0.05f); }
    int n = 0;
    for (const Espuma::Mota& m : s.motas) {
        if (m.gota || !w.esLago((int)std::floor(m.x), (int)std::floor(m.z))) continue;
        ++n;
        CHECK(std::sqrt(m.vx * m.vx + m.vz * m.vz) == doctest::Approx(Espuma::DERIVA).epsilon(0.01));
    }
    CHECK(n > 3);
    // La deriva es un campo suave: dos puntos pegados van casi a lo mismo.
    float ax, az, bx, bz;
    Espuma::deriva(100.0f, 200.0f, ax, az);
    Espuma::deriva(101.0f, 200.5f, bx, bz);
    CHECK(std::fabs(ax - bx) < 0.03f);
    CHECK(std::fabs(az - bz) < 0.03f);
    // Y un charco (sin agua a los cuatro lados) no hace espuma.
    struct Charco : Estanque {
        bool esAgua(int x, int y, int z) const { return y == 10 && x == 0 && z == 0; }
        bool esSolido(int x, int y, int z) const { return y < 10 || (y == 10 && !esAgua(x, y, z)); }
        bool corriente(int, int, int, float& vx, float& vz) const { vx = vz = 0.0f; return false; }
    } charco;
    Espuma::Sistema c;
    for (int k = 0; k < 400; ++k) c.sembrar(charco, 0.0f, 11.0f, 0.0f, 0.05f);
    CHECK(c.motas.empty());
}

TEST_CASE("Espuma: al chocar con la orilla rompe en gotas, y las gotas caen y se acaban") {
    Estanque w;
    Espuma::Sistema s;
    // Un copo a punto de dar contra la pared del final del rio (x = 20).
    s.copo(19.9f, 10.93f, 2.5f, 1.3f, 0.0f);
    REQUIRE(s.copos() == 1);
    s.paso(w, 0.1f);
    CHECK(s.copos() == 0);
    CHECK(s.gotas() >= 1);
    for (const Espuma::Mota& m : s.motas) { CHECK(m.gota); CHECK(m.vy > 0.0f); }      // saltan hacia arriba
    for (int k = 0; k < 60; ++k) s.paso(w, 0.05f);
    CHECK(s.motas.empty());
    // Un copo no dura para siempre aunque nada lo pare, y entra y sale poco a poco.
    Espuma::Mota m;
    m.vidaMax = 4.0f;
    m.vida = 4.0f;
    CHECK(Espuma::Sistema::opacidad(m) < 0.05f);
    m.vida = 2.0f;
    CHECK(Espuma::Sistema::opacidad(m) > 0.8f);
    m.vida = 0.05f;
    CHECK(Espuma::Sistema::opacidad(m) < 0.05f);
}

TEST_CASE("Espuma: al pie de una cascada salpica") {
    Estanque w;
    w.cascada = true;
    Espuma::Sistema s;
    for (int k = 0; k < 200; ++k) s.sembrar(w, -40.0f, 11.0f, 3.0f, 0.05f);
    CHECK(s.gotas() > 0);
}

// PEDIDO: "haz que los rios tengan en promedio de profundidad 9 bloques, y que
// midan 100 bloques de ancho y sea indefinido el largo de los rios".
TEST_CASE("Rios: unos 100 bloques de ancho, 9 de hondo de media y sin final") {
    using TerrainGen::RiverGenerator;
    const RiverGenerator r(12345);
    TerrainGen::ClimateData c{};
    c.continentalness = 0.80f;          // tierra adentro
    c.baseHeight = 72.0f;               // en cota baja
    c.humidity = 0.60f;                 // y en clima humedo: ahi el rio va entero
    // Se cruza el mundo por lineas rectas. Cada vez que una entra y sale del
    // cauce principal se mide la cuerda y se corrige con el angulo del cruce
    // (la corriente va a lo largo del rio): eso da el ancho de verdad.
    std::vector<float> anchos;
    double sumaHondo = 0.0;
    long columnas = 0;
    for (int linea = 0; linea < 60; ++linea) {
        const float z = -30000.0f + 1000.0f * (float)linea;
        int entrada = -1;
        for (int x = -30000; x <= 30000; ++x) {
            const bool dentro = r.MainDistance((float)x, z) < 1.0f;
            if (dentro) {
                sumaHondo += r.GetRiverStrength((float)x, z, c) * RiverGenerator::RIVER_DEPTH * 0.75f;
                ++columnas;
            }
            if (dentro && entrada < 0) entrada = x;
            if (!dentro && entrada >= 0) {
                float fx = 0.0f, fz = 0.0f;
                r.GetFlow(0.5f * (float)(entrada + x), z, fx, fz);
                const float f = std::sqrt(fx * fx + fz * fz);
                const float seno = f > 0.0f ? std::fabs(fz) / f : 0.0f;      // la linea va por X
                if (seno > 0.6f) anchos.push_back((float)(x - entrada) * seno);
                entrada = -1;
            }
        }
    }
    REQUIRE(anchos.size() > 30);
    std::sort(anchos.begin(), anchos.end());
    const float mediana = anchos[anchos.size() / 2];
    const double hondo = sumaHondo / (double)columnas;
    MESSAGE("cruces: ", anchos.size(), "; ancho mediano ", mediana, "; del 25% al 75%: ", anchos[anchos.size() / 4],
            " a ", anchos[anchos.size() * 3 / 4], "; hondo medio ", hondo);
    CHECK(mediana > 85.0f);
    CHECK(mediana < 115.0f);
    CHECK(hondo > 8.0);
    CHECK(hondo < 10.0);
    // El fondo es una artesa: en el centro, todo el hondo; y la orilla, un talud.
    CHECK(RiverGenerator::perfil(1.0f) == 1.0f);
    CHECK(RiverGenerator::perfil(0.5f) == 1.0f);
    CHECK(RiverGenerator::perfil(0.0f) == 0.0f);
    CHECK(RiverGenerator::perfil(0.1f) < 0.5f);
    CHECK(columnas > 1000);
}

// PEDIDO: el agua "solo se podra generar en niveles [de] menos altitud y por bioma".
TEST_CASE("Agua: solo en cotas bajas y donde el clima es humedo") {
    using TerrainGen::RiverGenerator;
    const RiverGenerator r(12345);
    // Un punto en mitad de un cauce.
    float px = 0.0f, pz = 0.0f;
    bool hallado = false;
    for (int x = -20000; x <= 20000 && !hallado; x += 3)
        if (r.MainDistance((float)x, 500.0f) < 0.2f) { px = (float)x; pz = 500.0f; hallado = true; }
    REQUIRE(hallado);
    auto fuerza = [&](float cota, float humedad) {
        TerrainGen::ClimateData c{};
        c.continentalness = 0.80f;
        c.baseHeight = cota;
        c.humidity = humedad;
        return r.GetRiverStrength(px, pz, c);
    };
    // En cota baja y clima humedo, el rio entero.
    CHECK(fuerza(70.0f, 0.60f) == doctest::Approx(1.0f));
    // Con la altura se va cerrando, y arriba no hay.
    CHECK(fuerza(96.0f, 0.60f) < fuerza(70.0f, 0.60f));
    CHECK(fuerza(96.0f, 0.60f) > 0.0f);
    CHECK(fuerza(104.0f, 0.60f) == 0.0f);
    CHECK(fuerza(140.0f, 0.60f) == 0.0f);
    // Y con la aridez igual: en el desierto no corre agua.
    CHECK(fuerza(70.0f, RiverGenerator::HUMEDAD_SECA) == 0.0f);
    CHECK(fuerza(70.0f, 0.05f) == 0.0f);
    CHECK(fuerza(70.0f, 0.23f) > 0.0f);
    CHECK(fuerza(70.0f, 0.23f) < 1.0f);
    CHECK(fuerza(70.0f, RiverGenerator::HUMEDAD_PLENA) == doctest::Approx(1.0f));

    // Los lagos, lo mismo: ninguno en lo alto ni en lo arido.
    const TerrainGen::TerrainGenerator g(12345);
    int lagos = 0;
    for (int gx = -20; gx <= 20; ++gx)
        for (int gz = -20; gz <= 20; ++gz) {
            const TerrainGen::TerrainGenerator::Lake l = g.LakeOfCell(gx, gz);
            if (!l.hay) continue;
            ++lagos;
            const TerrainGen::ColumnData c = g.GetColumnData(l.cx, l.cz);
            CHECK(c.climate.humidity > RiverGenerator::HUMEDAD_PLENA);
            CHECK(l.nivel < 96);
        }
    MESSAGE("lagos en 1681 casillas: ", lagos);
    CHECK(lagos > 20);
}

// PEDIDO: "mejora la generacion de costas [...] para que sea mas realista y el
// agua no necesariamente necesite un bloque de arena o arcilla o grava".
TEST_CASE("Costas: las hay tendidas y rocosas, y cambian sin saltos") {
    using TerrainGen::TerrainGenerator;
    const TerrainGenerator g(12345);
    // La costa tendida aplana la franja del mar; la rocosa la escalona.
    float tendidaX = 0, tendidaZ = 0, rocosaX = 0, rocosaZ = 0;
    bool hayT = false, hayR = false;
    for (int x = -30000; x <= 30000 && !(hayT && hayR); x += 50)
        for (int z = -3000; z <= 3000; z += 500) {
            const float t = g.CoastType((float)x, (float)z);
            if (t > 0.40f && !hayT) { tendidaX = (float)x; tendidaZ = (float)z; hayT = true; }
            if (t < -0.40f && !hayR) { rocosaX = (float)x; rocosaZ = (float)z; hayR = true; }
        }
    REQUIRE(hayT);
    REQUIRE(hayR);
    const float MAR = (float)TerrainGenerator::SEA_LEVEL;
    // Tendida: lo que estaba 2 bloques sobre el mar queda a 1; lo de 2 por debajo, a 1.
    float h = MAR + 2.0f;
    g.ApplyCoast(tendidaX, tendidaZ, h);
    CHECK(h == doctest::Approx(MAR + 1.0f));
    h = MAR - 2.0f;
    g.ApplyCoast(tendidaX, tendidaZ, h);
    CHECK(h == doctest::Approx(MAR - 1.0f));
    // Rocosa: lo que asomaba 3 bloques sube a 7 (un cantil) y lo sumergido cae.
    h = MAR + 3.0f;
    g.ApplyCoast(rocosaX, rocosaZ, h);
    CHECK(h == doctest::Approx(MAR + 7.0f));
    h = MAR - 3.0f;
    g.ApplyCoast(rocosaX, rocosaZ, h);
    CHECK(h == doctest::Approx(MAR - 6.0f));
    // Fuera de la franja de la costa no se toca nada.
    for (float d : { -30.0f, -10.5f, 13.5f, 40.0f }) {
        h = MAR + d;
        g.ApplyCoast(rocosaX, rocosaZ, h);
        CHECK(h == MAR + d);
        h = MAR + d;
        g.ApplyCoast(tendidaX, tendidaZ, h);
        CHECK(h == MAR + d);
    }
    // Y nunca le da la vuelta al terreno: lo mas alto sigue siendo lo mas alto.
    for (float px : { tendidaX, rocosaX }) {
        const float pz = px == tendidaX ? tendidaZ : rocosaZ;
        float antes = -1e9f;
        for (float d = -11.0f; d <= 14.0f; d += 0.1f) {
            h = MAR + d;
            g.ApplyCoast(px, pz, h);
            CHECK(h >= antes - 0.001f);
            antes = h;
        }
    }
    // En el mundo: hay playas, hay franjas de roca, y nunca las dos en la misma columna.
    int playas = 0, rocas = 0;
    for (int x = -8000; x <= 8000; x += 23)
        for (int z = -8000; z <= 8000; z += 29) {
            const TerrainGen::ColumnData c = g.GetColumnData((float)x, (float)z);
            if (c.isBeach) { ++playas; CHECK(c.coast >= TerrainGenerator::ROCKY_COAST); }
            if (c.rockyShore) { ++rocas; CHECK(c.coast < TerrainGenerator::ROCKY_COAST); CHECK_FALSE(c.isBeach); }
        }
    MESSAGE("columnas de playa: ", playas, "; de costa rocosa: ", rocas);
    CHECK(playas > 50);
    CHECK(rocas > 50);
}

TEST_CASE("Lagos: los hay, son grandes, hondos, de lamina plana y no se salen") {
    using TerrainGen::TerrainGenerator;
    const TerrainGenerator g(12345);
    int lagos = 0, hondos = 0;
    for (int gx = -12; gx <= 12; ++gx)
        for (int gz = -12; gz <= 12; ++gz) {
            const TerrainGenerator::Lake l = g.LakeOfCell(gx, gz);
            if (!l.hay) continue;
            ++lagos;
            if (l.hondo >= 9.0f) ++hondos;
            CHECK(l.radio >= 26.0f);
            CHECK(l.radio <= 62.0f);
            CHECK(l.hondo >= 6.0f);
            CHECK(l.nivel > TerrainGenerator::SEA_LEVEL);
            // Cabe en su casilla: el generador solo mira la de la columna.
            const float tope = l.radio * 1.3f + TerrainGenerator::LAKE_RIM;
            CHECK(l.cx - tope >= (float)(gx * TerrainGenerator::LAKE_CELL));
            CHECK(l.cx + tope <= (float)((gx + 1) * TerrainGenerator::LAKE_CELL));
            CHECK(l.cz - tope >= (float)(gz * TerrainGenerator::LAKE_CELL));
            CHECK(l.cz + tope <= (float)((gz + 1) * TerrainGenerator::LAKE_CELL));

            // En el centro: agua, y honda.
            const TerrainGen::ColumnData c = g.GetColumnData(l.cx, l.cz);
            CHECK(c.lakeLevel == l.nivel);
            CHECK(c.isRiverBed);
            CHECK(c.surfaceHeight < l.nivel);
            CHECK(c.surfaceHeight >= TerrainGenerator::SEA_LEVEL);          // no se vuelve oceano
            CHECK_FALSE(c.isOcean);
            // Todo el lago, a la MISMA cota; y fuera, ninguna columna por debajo de la lamina.
            for (int a = 0; a < 16; ++a) {
                const float ang = (float)a * 0.3926991f;
                bool orillaVista = false;
                for (float r = 2.0f; r < tope + 6.0f; r += 3.0f) {
                    const TerrainGen::ColumnData q = g.GetColumnData(l.cx + std::cos(ang) * r, l.cz + std::sin(ang) * r);
                    if (q.lakeLevel >= 0) {
                        CHECK(q.lakeLevel == l.nivel);
                        CHECK(q.surfaceHeight < l.nivel);                   // al menos un bloque de agua
                    } else if (!orillaVista) {
                        // La primera columna de fuera: la orilla llega a la lamina
                        // (el agua no tiene por donde derramarse).
                        orillaVista = true;
                        CHECK(q.surfaceHeight >= l.nivel);
                    }
                }
                CHECK(orillaVista);
            }
        }
    MESSAGE("lagos en 625 casillas: ", lagos, "; de 9 o mas de hondo: ", hondos);
    CHECK(lagos > 40);
    CHECK(hondos * 2 > lagos);          // "mas profundos la mayoria"
}

// PEDIDO (2026-12-15): "que la animacion apunte hacia abajo y la espuma tambien"
// y "corregir que cuando cae de gran altura, toma esta figura". MEDIDO (las dos
// capturas): la espuma del chorro salia en ESCALERA (seis columnas por casilla
// con la fase corrida 0,37 y corte seco) y las tapas en DAMERO. El shader lo
// dice en el codigo: el chorro va en coordenadas del mundo y los hilos de
// espuma no tienen orden entre columnas vecinas.
TEST_CASE("Agua: el chorro se texturiza con el mundo y su espuma baja en hilos, sin escalera") {
    const std::string raiz = raizOlas();
    REQUIRE_FALSE(raiz.empty());
    const std::string g = leerOlas(raiz + "src/render/TerrenoGL.h");
    REQUIRE_FALSE(g.empty());
    // La escalera de antes ya no esta.
    CHECK(g.find("floor(fract(vUV.x) * 6.0) * 0.37") == std::string::npos);
    // El vertice pasa su altura y el fragmento arma la posicion en el mundo.
    CHECK(g.find("vAlto = aPos.y;") != std::string::npos);
    CHECK(g.find("vec3 pm = vec3(vMundo.x, vAlto, vMundo.y);") != std::string::npos);
    // Paredes: U = x + z, V = y; tapas: x y z. Y la V corre hacia abajo.
    CHECK(g.find("uvCae = mix(vec2(pm.x + pm.z, pm.y), pm.xz, tapaCae);") != std::string::npos);
    CHECK(g.find("uvT = mix(uvT, uvCae + vec2(0.0, uOla.y * 1.8 * (1.0 - tapaCae)), caeAgua);") != std::string::npos);
    // Un hilo por columna de pixel, con fase y velocidad de un hash.
    CHECK(g.find("float colE = mod(floor(uvCae.x * 16.0), 512.0);") != std::string::npos);
    CHECK(g.find("float s = fract(filaE * (0.30 + 0.25 * h1) + uOla.y * (1.1 + 0.8 * h2) + h1 * 7.0);") != std::string::npos);
}

// El hilo de espuma, copiado del shader: con el tiempo baja (la misma fase, mas
// abajo), y dos columnas vecinas no van en escalera (la diferencia de fase entre
// vecinas no es siempre la misma).
TEST_CASE("Agua: los hilos de espuma del chorro bajan y no forman escalera") {
    auto fractf = [](double v) { return v - std::floor(v); };
    auto h1De = [&](double col) { return fractf(std::sin(col * 12.9898 + 4.1) * 43758.5453); };
    auto h2De = [&](double col) { return fractf(std::sin(col * 78.233 + 1.7) * 24634.6345); };
    auto fase = [&](double col, double y, double t) {
        const double h1 = h1De(col), h2 = h2De(col);
        return fractf(std::floor(y * 16.0) / 16.0 * (0.30 + 0.25 * h1) + t * (1.1 + 0.8 * h2) + h1 * 7.0);
    };
    // Baja: lo que a t esta a la altura y, a t + dt esta mas abajo (misma fase).
    for (int col = 0; col < 32; ++col) {
        const double h1 = h1De(col), h2 = h2De(col);
        const double k = 0.30 + 0.25 * h1, v = 1.1 + 0.8 * h2;
        CHECK(v / k > 1.9);                                     // de 2 a 6,5 bloques por segundo
        CHECK(v / k < 7.0);
        const double y = 3.0, t = 0.5, dt = 0.05;
        const double yLuego = y - v * dt / k;
        CHECK(yLuego < y);
        CHECK(std::fabs(fractf(y * k + t * v) - fractf(yLuego * k + (t + dt) * v)) < 1e-6);
    }
    // Sin escalera: entre columnas vecinas la fase salta distinto cada vez.
    double minSalto = 1.0, maxSalto = 0.0;
    for (int col = 0; col < 64; ++col) {
        const double salto = fractf(fase(col + 1, 2.0, 0.0) - fase(col, 2.0, 0.0));
        minSalto = (std::min)(minSalto, salto);
        maxSalto = (std::max)(maxSalto, salto);
    }
    CHECK(maxSalto - minSalto > 0.5);
}
