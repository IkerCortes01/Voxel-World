// ============================================================================
// LA LLUVIA EN EL SUELO: LO MOJADO, LOS CHARCOS Y EL TAZON
// ============================================================================
// PEDIDO: "quiero que cuando llueva deje charcos que se encharcan o que fluyen,
// y pon mas oscuro el pasto, madera, hojas de arboles y todo lo que quede
// tiempo en la lluvia. Ademas que al hacer clic derecho con cualquier tazon a
// cualquier nivel de agua y agua completa, el tazon lo obtiene y puede colocar
// el jugador un nivel minimo de agua en el suelo, pero tambien que en el
// crafteo, cuando lo combinas con polvo de tierra, te da 2 de barro y se queda
// en el crafteo el tazon vacio".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "AguaFlujo.h"
#include "BlockType.h"
#include "BloqueCompuesto.h"
#include "Charcos.h"

#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <tuple>

namespace A = Compuesto::Agua;

namespace {
// Un mundo de juguete: lo que no se ha puesto es aire.
struct Rejilla {
    std::map<std::tuple<int, int, int>, BlockType> c;
    BlockType en(int x, int y, int z) const {
        const auto it = c.find({ x, y, z });
        return it == c.end() ? BLOCK_AIR : it->second;
    }
    void pon(int x, int y, int z, BlockType b) { c[{ x, y, z }] = b; }
    // Un paso de la casilla (x, y, z), como lo da World::updateWaterFlow.
    void paso(int x, int y, int z) {
        const AguaFlujo::Plan plan = AguaFlujo::planear([&](int dx, int dy, int dz) { return en(x + dx, y + dy, z + dz); });
        pon(x, y, z, plan.propia);
        for (int i = 0; i < plan.n; ++i) pon(x + plan.esc[i].dx, y + plan.esc[i].dy, z + plan.esc[i].dz, plan.esc[i].tipo);
    }
    int charcos() const {
        int n = 0;
        for (const auto& kv : c) if (A::esCharco(kv.second)) ++n;
        return n;
    }
};
std::string leerCh(const char* rel) {
    for (const char* pre : { "", "../", "../../", "../../../", "../../../../" }) {
        std::ifstream f(std::string(pre) + rel, std::ios::binary);
        if (f.good()) return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    return {};
}
}  // namespace

TEST_CASE("Charcos: es agua de nivel minimo que se sostiene sola") {
    const BlockType ch = A::charco(false), lluvia = A::charco(true);
    CHECK(A::esAgua(ch));
    CHECK(esAguaCualquiera(ch));
    CHECK(A::esCharco(ch));
    CHECK(A::nivelDe(ch) == 1);
    CHECK_FALSE(A::estaCayendo(ch));
    CHECK_FALSE(A::esOrilla(ch));
    CHECK_FALSE(AguaFlujo::esFuente(ch));          // no alimenta a nadie
    CHECK(AguaFlujo::fuerza(ch) == 1);             // ni se extiende: es muy poca
    // El de lluvia se distingue del que vierte el jugador.
    CHECK(A::esCharcoDeLluvia(lluvia));
    CHECK_FALSE(A::esCharcoDeLluvia(ch));
    CHECK(ch != lluvia);
    // El agua de siempre no es un charco.
    CHECK_FALSE(A::esCharco(A::nuevo(1)));
    CHECK_FALSE(A::esCharco(A::nuevo(A::LLENA)));
    CHECK_FALSE(A::esCharco(BLOCK_WATER));
    CHECK_FALSE(A::esCharco(BLOCK_AIR));

    // En un hoyo se queda: no se seca (como le pasaria a un nivel 1 corriente) ni se extiende.
    Rejilla r;
    for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) r.pon(x, 0, z, BLOCK_STONE);
    for (int x = -1; x <= 1; ++x) for (int z = -1; z <= 1; ++z) if (x || z) r.pon(x, 1, z, BLOCK_STONE);
    r.pon(0, 1, 0, lluvia);
    for (int i = 0; i < 6; ++i) r.paso(0, 1, 0);
    CHECK(r.en(0, 1, 0) == lluvia);
    CHECK(r.charcos() == 1);
    // El nivel 1 corriente, sin fuente, se seca: por eso hace falta el charco.
    r.pon(0, 1, 0, A::nuevo(1));
    r.paso(0, 1, 0);
    CHECK(r.en(0, 1, 0) == BLOCK_AIR);
}

TEST_CASE("Charcos: en llano se quedan, sin extenderse") {
    Rejilla r;
    for (int x = -9; x <= 9; ++x) for (int z = -9; z <= 9; ++z) r.pon(x, 0, z, BLOCK_DIRT);
    r.pon(0, 1, 0, A::charco(true));
    for (int i = 0; i < 5; ++i) r.paso(0, 1, 0);
    CHECK(r.en(0, 1, 0) == A::charco(true));
    for (int x = -3; x <= 3; ++x) for (int z = -3; z <= 3; ++z)
        if (x || z) CHECK(r.en(x, 1, z) == BLOCK_AIR);
}

TEST_CASE("Charcos: fluyen cuesta abajo y se encharcan en lo mas bajo") {
    // Una escalera de piedra que baja hacia +X, y al pie un llano.
    //   y=3  ##
    //   y=2  ####
    //   y=1  ######
    //   y=0  ############
    Rejilla r;
    for (int x = 0; x <= 12; ++x) for (int z = -1; z <= 1; ++z) {
        r.pon(13, 1, z, BLOCK_STONE);              // y un tope al fondo
        r.pon(x, 0, z, BLOCK_STONE);
        if (x < 6) r.pon(x, 1, z, BLOCK_STONE);
        if (x < 4) r.pon(x, 2, z, BLOCK_STONE);
        if (x < 2) r.pon(x, 3, z, BLOCK_STONE);
    }
    // Paredes a los lados para que solo pueda bajar por la escalera.
    for (int x = -1; x <= 13; ++x) for (int y = 0; y <= 5; ++y) { r.pon(x, y, -2, BLOCK_STONE); r.pon(x, y, 2, BLOCK_STONE); }
    for (int z = -2; z <= 2; ++z) for (int y = 0; y <= 5; ++y) r.pon(-1, y, z, BLOCK_STONE);

    const BlockType ch = A::charco(true);
    int x = 1, y = 4, z = 0;                       // arriba del todo, en el borde
    r.pon(x, y, z, ch);
    int pasos = 0;
    for (; pasos < 60; ++pasos) {
        r.paso(x, y, z);
        if (r.en(x, y, z) == ch) break;            // se quedo: ya no baja mas
        // Buscar a donde fue.
        bool visto = false;
        for (const auto& kv : r.c)
            if (kv.second == ch) { std::tie(x, y, z) = kv.first; visto = true; }
        REQUIRE(visto);                            // no se pierde por el camino
        CHECK(r.charcos() == 1);                   // ni se multiplica
    }
    CHECK(pasos < 60);
    CHECK(y == 1);                                 // llego al llano de abajo
    CHECK(x >= 6);
    // Y ahi ya no se mueve.
    r.paso(x, y, z);
    CHECK(r.en(x, y, z) == ch);
}

TEST_CASE("Charcos: caen al hueco, se unen al agua y los arrastra una corriente") {
    const BlockType ch = A::charco(true);
    // Con aire debajo, cae (la misma poca agua: no se vuelve una cascada).
    Rejilla r;
    for (int x = -9; x <= 9; ++x) for (int z = -9; z <= 9; ++z) r.pon(x, 0, z, BLOCK_STONE);
    r.pon(0, 3, 0, ch);
    r.paso(0, 3, 0);
    CHECK(r.en(0, 3, 0) == BLOCK_AIR);
    CHECK(r.en(0, 2, 0) == ch);
    r.paso(0, 2, 0);
    CHECK(r.en(0, 1, 0) == ch);
    r.paso(0, 1, 0);
    CHECK(r.en(0, 1, 0) == ch);                    // en el suelo
    CHECK(r.charcos() == 1);

    // Sobre agua, se une a ella.
    Rejilla lago;
    lago.pon(0, 0, 0, BLOCK_WATER);
    lago.pon(0, 1, 0, ch);
    lago.paso(0, 1, 0);
    CHECK(lago.en(0, 1, 0) == BLOCK_AIR);
    CHECK(lago.en(0, 0, 0) == BLOCK_WATER);

    // Junto a una fuente, pasa a ser parte de su corriente.
    Rejilla rio;
    for (int x = -1; x <= 2; ++x) rio.pon(x, 0, 0, BLOCK_STONE);
    rio.pon(0, 1, 0, A::nuevo(A::LLENA));
    rio.pon(1, 1, 0, ch);
    rio.paso(1, 1, 0);
    CHECK_FALSE(A::esCharco(rio.en(1, 1, 0)));
    CHECK(A::nivelDe(rio.en(1, 1, 0)) == A::LLENA - 1);
}

TEST_CASE("Lluvia: lo que queda a la intemperie se va oscureciendo, y se seca despacio") {
    using namespace Charcos;
    // Sube mientras llueve, hasta empaparse; con llovizna, mas despacio.
    float fuerte = 0.0f, floja = 0.0f;
    for (int i = 0; i < 40; ++i) { fuerte = mojadoTras(fuerte, 1.0f, 0.5f); floja = mojadoTras(floja, 0.2f, 0.5f); }
    CHECK(fuerte > 0.3f);
    CHECK(fuerte < 0.5f);                          // 20 s: aun no esta empapado ("que quede tiempo")
    CHECK(floja < fuerte);
    CHECK(floja > 0.0f);
    for (int i = 0; i < 400; ++i) fuerte = mojadoTras(fuerte, 1.0f, 0.5f);
    CHECK(fuerte == 1.0f);
    // Al escampar baja, mas despacio de lo que subio.
    float seca = 1.0f;
    for (int i = 0; i < 100; ++i) seca = mojadoTras(seca, 0.0f, 0.5f);     // 50 s
    CHECK(seca < 1.0f);
    CHECK(seca > 0.5f);
    for (int i = 0; i < 1000; ++i) seca = mojadoTras(seca, 0.0f, 0.5f);
    CHECK(seca == 0.0f);
    // Entre "escampa" y "llueve" se queda como esta.
    CHECK(mojadoTras(0.4f, 0.10f, 1.0f) == 0.4f);
    // Los pasos con los que se dibuja.
    CHECK(pasoDe(0.0f) == 0);
    CHECK(pasoDe(0.01f) == 1);
    CHECK(pasoDe(0.5f) == 2);
    CHECK(pasoDe(1.0f) == PASOS);
    // Cada paso, mas oscuro; y el azul baja menos (mas frio).
    float antes = 1.0f;
    for (int p = 1; p <= PASOS; ++p) {
        float r = 1, g = 1, b = 1;
        oscurecer(p, r, g, b);
        CHECK(r < antes);
        CHECK(b > r);
        antes = r;
    }
    float r = 1, g = 1, b = 1;
    oscurecer(0, r, g, b);
    CHECK(r == 1.0f);
    oscurecer(PASOS, r, g, b);
    CHECK(r > 0.55f);                              // oscuro, no negro
    CHECK(r < 0.75f);
}

TEST_CASE("Lluvia: los charcos nacen en los rincones y, en llano, solo aqui y alla") {
    using namespace Charcos;
    // Sin lluvia, ninguno.
    for (uint32_t a = 0; a < 50; ++a) CHECK_FALSE(naceCharco(3, 4, 4, 0.0f, a * 37u));
    // Con lluvia fuerte, en un rincon siempre.
    for (uint32_t a = 0; a < 50; ++a) CHECK(naceCharco(3, 4, 1, 1.0f, a * 37u));
    // En llano abierto, mas o menos una casilla de cada cuatro.
    int si = 0;
    for (int x = 0; x < 40; ++x) for (int z = 0; z < 40; ++z) if (naceCharco(x, z, 0, 1.0f, 0u)) ++si;
    CHECK(si > 1600 / 8);
    CHECK(si < 1600 / 2);
    // Con llovizna nacen menos que con aguacero.
    int floja = 0, fuerte = 0;
    for (uint32_t a = 0; a < 1000; ++a) {
        if (naceCharco(0, 0, 2, 0.2f, a)) ++floja;
        if (naceCharco(0, 0, 2, 1.0f, a)) ++fuerte;
    }
    CHECK(floja > 0);
    CHECK(floja < fuerte);
}

TEST_CASE("Tazon: se llena en cualquier agua, vierte un charco y da dos de barro") {
    const std::string src = FuenteMotor::con(leerCh);
    REQUIRE_FALSE(src.empty());
    // Llenar: cualquier agua (entera, de cualquier nivel o un charco), no solo BLOCK_WATER.
    const size_t ll = src.find("LLENAR EL TAZON EN EL AGUA");
    REQUIRE(ll != std::string::npos);
    const std::string llenar = src.substr(ll, 3200);
    CHECK(llenar.find("if (esAguaCualquiera(b)) {") != std::string::npos);
    CHECK(llenar.find("if (b == BLOCK_WATER) {") == std::string::npos);
    CHECK(llenar.find("if (!esTazonVacio(selectedBlock)) break;") != std::string::npos);
    CHECK(llenar.find("if (Compuesto::Agua::esCharco(b)) state->world.setBlock(bx, by, bz, BLOCK_AIR);") != std::string::npos);
    for (uint16_t n = 1; n <= A::LLENA; ++n) CHECK(esAguaCualquiera(A::nuevo(n)));
    CHECK(esAguaCualquiera(BLOCK_WATER));
    CHECK(esAguaCualquiera(A::charco(true)));
    // Verter: un charco (el nivel minimo) que no es de lluvia, y el tazon queda vacio.
    const size_t v = src.find("VERTER EL TAZON: UN CHARCO EN EL SUELO");
    REQUIRE(v != std::string::npos);
    const std::string verter = src.substr(v, 3600);
    CHECK(verter.find("if (esTazonConAgua(selectedBlock) && r.hit) {") != std::string::npos);
    CHECK(verter.find("Compuesto::Agua::charco(false)") != std::string::npos);
    CHECK(verter.find("const BlockType vacio = tazonVaciado(selectedBlock);") != std::string::npos);
    CHECK(verter.find("state->world.scheduleWaterUpdate(donde.x, donde.y, donde.z);") != std::string::npos);
    // Con el de cualquier madera.
    for (int k = 0; k < NUM_JUEGOS_DE_TAZON; ++k) {
        CHECK(tazonLleno(juegoDeTazon(k).vacio) == juegoDeTazon(k).agua);
        CHECK(tazonVaciado(juegoDeTazon(k).agua) == juegoDeTazon(k).vacio);
    }
    // El barro: dos por tazon, y el tazon se queda (vacio) en la mesa.
    CHECK(src.find("CraftingRecipe recipe(BLOCK_PEDAZO_BARRO, 2, true);") != std::string::npos);
    CHECK(src.find("CraftingRecipe recipe(BLOCK_PEDAZO_BARRO, 1, true);") == std::string::npos);
    CHECK(src.find("const BlockType vacio = tazonVaciado(s.blockType);") != std::string::npos);
    // La lluvia en el mundo: moja, encharca y seca.
    const size_t t = src.find("LA LLUVIA MOJA Y DEJA CHARCOS");
    REQUIRE(t != std::string::npos);
    const std::string tanda = src.substr(t, 4600);
    CHECK(tanda.find("g_mojadoLluvia = Charcos::mojadoTras(g_mojadoLluvia, llueve, (float)dtL);") != std::string::npos);
    CHECK(tanda.find("par.second->needsRebuild = true;") != std::string::npos);
    CHECK(tanda.find("mundoL.setBlock(x, y + 1, z, Compuesto::Agua::charco(true));") != std::string::npos);
    CHECK(tanda.find("if (Compuesto::Agua::esCharcoDeLluvia(arriba)) mundoL.setBlock(x, y, z, BLOCK_AIR);") != std::string::npos);
    CHECK(src.find("Charcos::oscurecer(mojadoPasoMalla, lightColorR, lightColorG, lightColorB);") != std::string::npos);
    CHECK(src.find("} else if (mojadoPasoMalla > 0 && y >= techoLluvia[x][z]) {") != std::string::npos);
}
