// ============================================================================
// EL MEZQUITE, EL HACHA QUE REBAJA LA MADERA, LA LUZ DE LAS PIEZAS, DORMIR
// SOBRE NIVELES Y EL BARRO QUE SE SECA EN LUGAR SECO
// ============================================================================
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "BarroAlSol.h"
#include "BlockType.h"
#include "Dormir.h"
#include "Formas.h"
#include "terrain/DecorationSystem.h"
#include "ui/NombreItem.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace {
std::string raizMz() {
    for (const char* p : { "", "../", "../../", "../../../" }) {
        FuenteMotor::Flujo f{std::string(p)};
        if (f.good()) return p;
    }
    return "";
}
std::string fuenteMz() {
    FuenteMotor::Flujo f{raizMz()};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
}  // namespace

// PEDIDO: "anade este arbol: Mezquite".
TEST_CASE("Mezquite: tronco, corte y hojas, con nombre, imagen y sitio en el mundo") {
    CHECK(esTroncoDeArbol(BLOCK_WOOD_MEZQUITE));
    CHECK(esTroncoDeArbol(BLOCK_WOOD_MEZQUITE_DENTRO));
    CHECK(esHojaDeArbol(BLOCK_LEAVES_MEZQUITE));
    CHECK_FALSE(esHojaDeArbol(BLOCK_WOOD_MEZQUITE));
    CHECK(esOrganicoParaHacha(BLOCK_WOOD_MEZQUITE));
    CHECK(troncoDeSuDentro(BLOCK_WOOD_MEZQUITE_DENTRO) == BLOCK_WOOD_MEZQUITE);
    CHECK(fueraDelCreativo(BLOCK_WOOD_MEZQUITE_DENTRO));
    CHECK_FALSE(fueraDelCreativo(BLOCK_WOOD_MEZQUITE));
    for (BlockType b : { BLOCK_WOOD_MEZQUITE, BLOCK_WOOD_MEZQUITE_DENTRO, BLOCK_LEAVES_MEZQUITE })
        CHECK((int)b <= (int)BLOCK_TYPE_MAX);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_WOOD_MEZQUITE), "TRONCO DE MEZQUITE") == 0);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_LEAVES_MEZQUITE), "HOJAS DE MEZQUITE") == 0);
    // No da pinas: no es un pino.
    CHECK_FALSE(daPinas(BLOCK_LEAVES_MEZQUITE));
    // Se puede trabajar en la mesa y con el martillo, como las demas maderas.
    CHECK(Formas::materialDe(BLOCK_WOOD_MEZQUITE) >= 0);
    CHECK(Formas::materialDe(BLOCK_LEAVES_MEZQUITE) >= 0);
    CHECK(Formas::materialDe(BLOCK_WOOD_MEZQUITE) >= 43);      // al final: no mueve a los de antes
    for (const char* img : { "Tronco de Mezquite.png", "Tronco de Mezquite por dentro.png", "Hojas de Mezquite.png" }) {
        std::ifstream t(raizMz() + "resourcepacks/Textures/Blocks/" + img, std::ios::binary);
        CAPTURE(img);
        CHECK(t.good());
    }
    const std::string src = fuenteMz();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("return getTexture(\"Tronco de Mezquite.png\");") != std::string::npos);
    CHECK(src.find("return getTexture(\"Hojas de Mezquite.png\");") != std::string::npos);
    CHECK(src.find("void generarMezquite(int worldX, int baseY, int worldZ) {") != std::string::npos);
    CHECK(src.find("case TerrainGen::TREE_MEZQUITE:      tipoArbol = 15; break;") != std::string::npos);
    CHECK(src.find("ponerEnCreativo(BLOCK_WOOD_MEZQUITE);") != std::string::npos);
    // En el desierto, ralos y sobre arena.
    CHECK(src.find("col.biome == TerrainGen::BIOME_DESERT && ground == BLOCK_SAND && !col.isBeach") != std::string::npos);
}

TEST_CASE("Mezquite: sale en la planicie, en minoria, y no en el bosque frio") {
    TerrainGen::DecorationSystem deco(12345);
    int mezquites = 0, total = 0, enBosque = 0;
    for (int x = 0; x < 200; ++x)
        for (int z = 0; z < 200; ++z) {
            ++total;
            if (deco.GetTreeType(x * 3, z * 3, TerrainGen::BIOME_PLAINS, 0.6f) == TerrainGen::TREE_MEZQUITE) ++mezquites;
            if (deco.GetTreeType(x * 3, z * 3, TerrainGen::BIOME_FOREST, 0.2f) == TerrainGen::TREE_MEZQUITE) ++enBosque;
        }
    CHECK(mezquites > total / 25);      // mas del 4 %
    CHECK(mezquites < total / 5);       // y menos del 20 %
    CHECK(enBosque == 0);
}

// PEDIDO: "si con el hacha le haces clic derecho solo a los bloques de troncos
// y tablones y todo lo de madera, le quita una fila de pixeles a un bloque y
// lo convierte en diferentes niveles y te suelta capas de madera que puedes
// volver a anadir al bloque".
TEST_CASE("Hacha: rebaja los tablones nivel a nivel y cada golpe suelta una capa") {
    BlockType b = BLOCK_PLANKS, queda = BLOCK_AIR, suelta = BLOCK_AIR;
    int capas = 0;
    for (int nivel = 7; nivel >= 0; --nivel) {
        REQUIRE(Formas::rebajadoPorHacha(b, queda, suelta));
        ++capas;
        CHECK(suelta == conNivel(BLOCK_PLANKS, 1));        // una capa de ESA madera
        if (nivel > 0) {
            CHECK(queda == conNivel(BLOCK_PLANKS, nivel));
            CHECK(nivelDe(queda) == nivel);
        } else {
            CHECK(queda == BLOCK_AIR);                     // la ultima capa: no queda nada
        }
        b = queda;
    }
    CHECK(capas == 8);          // un bloque son ocho capas: ni se pierde ni se gana madera
    CHECK_FALSE(Formas::rebajadoPorHacha(BLOCK_AIR, queda, suelta));
}

TEST_CASE("Hacha: los troncos tambien, de todas las maderas, sin regalar madera") {
    for (BlockType tronco : { BLOCK_WOOD, BLOCK_WOOD_ENCINO, BLOCK_WOOD_OYAMEL, BLOCK_WOOD_OCOTE, BLOCK_WOOD_PATULA,
                              BLOCK_WOOD_PSEUDOSTROBUS, BLOCK_WOOD_MEZQUITE }) {
        CAPTURE((int)tronco);
        BlockType b = tronco, queda = BLOCK_AIR, suelta = BLOCK_AIR;
        int capas = 0;
        while (b != BLOCK_AIR && capas < 20) {
            REQUIRE(Formas::rebajadoPorHacha(b, queda, suelta));
            ++capas;
            // La capa es una pieza de nivel 1 de ese mismo tronco.
            REQUIRE(Formas::esPieza(suelta));
            CHECK(Formas::materialBloque(suelta) == tronco);
            CHECK(Formas::formaDePieza(suelta) == Formas::FORMA_NIVEL_1);
            if (queda != BLOCK_AIR) {
                REQUIRE(Formas::esPieza(queda));
                CHECK(Formas::materialBloque(queda) == tronco);
                CHECK(Formas::formaDePieza(queda) == Formas::FORMA_NIVEL_1 + (7 - capas));
                // Mas bajo que antes.
                CHECK(Formas::altoDePieza(queda) < (Formas::esPieza(b) ? Formas::altoDePieza(b) : 1.01f));
                // Y al picar lo que queda NO sale un tronco entero: sale ese nivel.
                CHECK(Formas::alRecoger(queda) != tronco);
            }
            b = queda;
        }
        CHECK(capas == 8);
    }
}

TEST_CASE("Hacha: conserva hacia donde miraba la pieza, y solo toca madera") {
    BlockType queda = BLOCK_AIR, suelta = BLOCK_AIR;
    // Un tronco girado con el martillo: al rebajarlo sigue girado.
    const BlockType girado = Formas::pieza(Formas::materialDe(BLOCK_WOOD), Formas::FORMA_ENTERO, 3, false, true);
    REQUIRE(Formas::rebajadoPorHacha(girado, queda, suelta));
    CHECK(Formas::giroDePieza(queda) == 3);
    CHECK(Formas::diagonalDe(queda));
    CHECK(Formas::formaDePieza(queda) == Formas::FORMA_NIVEL_1 + 6);
    // Lo que no es madera, no.
    for (BlockType no : { BLOCK_STONE, BLOCK_DIRT, BLOCK_GRASS, BLOCK_LEAVES, BLOCK_SAND, BLOCK_COBBLESTONE,
                          conNivel(BLOCK_STONE, 3), BLOCK_HORNO })
        CHECK_FALSE(Formas::rebajadoPorHacha(no, queda, suelta));
    // Una escalera de tablones tampoco: es una pieza con forma propia.
    CHECK_FALSE(Formas::rebajadoPorHacha(Formas::pieza(0, 0), queda, suelta));
    // Una pieza de piedra con forma de nivel, tampoco.
    CHECK_FALSE(Formas::rebajadoPorHacha(Formas::pieza(Formas::materialDe(BLOCK_STONE), Formas::FORMA_NIVEL_1 + 3),
                                         queda, suelta));
    CHECK(Formas::esMaderaParaHacha(BLOCK_PLANKS_ENCINO));
    CHECK(Formas::esMaderaParaHacha(conNivel(BLOCK_PLANKS, 2)));
    CHECK_FALSE(Formas::esMaderaParaHacha(BLOCK_STONE));
    // El juego lo engancha al clic derecho con el hacha y gasta un uso.
    const std::string src = fuenteMz();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("if (Formas::rebajadoPorHacha(tocada, queda, suelta)) {") != std::string::npos);
    CHECK(src.find("if (esHacha(state->inventory.getSelectedBlock())) {") != std::string::npos);
    CHECK(src.find("hacha.vidaMedios -= 2;") != std::string::npos);
}

// PEDIDO: "haz que los bloques modificados por el martillo la luz no los vuelva
// oscuros nunca" y, despues, "haz que los bloques modificados copien la luz
// alrededor de los bloques completos".
TEST_CASE("Piezas: cada cara copia la luz de la casilla que tiene delante, como un bloque entero") {
    const std::string src = fuenteMz();
    REQUIRE_FALSE(src.empty());
    const size_t i = src.find("LAS PIEZAS COPIAN LA LUZ DE LOS BLOQUES ENTEROS DE ALREDEDOR");
    REQUIRE(i != std::string::npos);
    const std::string f = src.substr(i, 6500);
    // Una luz por cara, tomada de su lado (lo mismo que hace un bloque entero).
    CHECK(f.find("float luzCara[6];") != std::string::npos);
    CHECK(f.find("luzCara[k] = faceLightFactor(x, y, z, DL[k][0], DL[k][1], DL[k][2]);") != std::string::npos);
    CHECK(f.find("const float R = tope1(luzCara[cara] * lightColorR);") != std::string::npos);
    // La cara que da a un bloque macizo no se queda negra: toma la del lado mas iluminado.
    CHECK(f.find("if (!tapada[k] && luzCara[k] > mejor) mejor = luzCara[k];") != std::string::npos);
    CHECK(f.find("if (tapada[k]) luzCara[k] = mejor;") != std::string::npos);
    // Y ya no hay un brillo fijo que las haga relucir a oscuras.
    CHECK(src.find("LUZ_MINIMA_DE_PIEZA") == std::string::npos);
}

// PEDIDO: "haz que el jugador pueda dormir en niveles y bloques modificados".
// La regla que el juego le pasa a Dormir::PuedeDormir, aqui con un mundo de
// juguete: `alto` de lo que no llena su casilla (-1 si es otra cosa).
TEST_CASE("Dormir: se puede sobre un nivel o una pieza, aunque debajo haya aire") {
    const int px = 0, py = 10, pz = 0;
    struct Celda { int x, y, z; float alto; bool macizo; };
    auto regla = [&](const std::vector<Celda>& mundo) {
        auto busca = [&](int x, int y, int z) -> const Celda* {
            for (const Celda& c : mundo) if (c.x == x && c.y == y && c.z == z) return &c;
            return nullptr;
        };
        auto altoParcial = [&](int x, int y, int z) { const Celda* c = busca(x, y, z); return c && !c->macizo ? c->alto : -1.0f; };
        auto esSolido = [&](int x, int y, int z) -> bool {
            if (x == px && z == pz && y == py - 1 && altoParcial(px, py, pz) > 0.0f) return true;
            const float alto = altoParcial(x, y, z);
            if (alto >= 0.0f) return y < py ? alto > 0.0f : alto > 0.5f;
            const Celda* c = busca(x, y, z);
            return c && c->macizo;
        };
        return Dormir::PuedeDormir(px, py, pz, esSolido, [](int, int, int) { return false; });
    };
    // Sobre una losa (nivel 2) que hace de puente: aire debajo. Antes, "necesitas suelo firme".
    CHECK(regla({ { 0, 10, 0, 0.25f, false } }) == Dormir::Motivo::PUEDE);
    // Un piso entero de losas: las de al lado no quitan el sitio para tumbarse.
    CHECK(regla({ { 0, 10, 0, 0.25f, false }, { 1, 10, 0, 0.25f, false }, { -1, 10, 0, 0.25f, false },
                  { 0, 10, 1, 0.25f, false }, { 0, 10, -1, 0.25f, false } }) == Dormir::Motivo::PUEDE);
    // Sobre un nivel que esta en la casilla de abajo (se pisa su cara de arriba).
    CHECK(regla({ { 0, 9, 0, 0.875f, false } }) == Dormir::Motivo::PUEDE);
    // Sin nada debajo sigue sin poderse.
    CHECK(regla({}) == Dormir::Motivo::EN_EL_AIRE);
    // Y encajonado entre cuatro piezas ALTAS no hay sitio, como entre cuatro bloques.
    CHECK(regla({ { 0, 9, 0, 1.0f, true }, { 1, 10, 0, 0.9f, false }, { -1, 10, 0, 0.9f, false },
                  { 0, 10, 1, 0.9f, false }, { 0, 10, -1, 0.9f, false } }) == Dormir::Motivo::SIN_ESPACIO);
    const std::string src = fuenteMz();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("if (x == px && z == pz && y == py - 1 && altoParcial(px, py, pz) > 0.0f) return true;") != std::string::npos);
    CHECK(src.find("if (alto >= 0.0f) return y < py ? alto > 0.0f : alto > 0.5f;") != std::string::npos);
}

// PEDIDO: "haz que sea colocable el barro y arcilla y tenga fisicas el item
// colocado y el barro colocado al sol o en un lugar seco sin agua por 2
// minutos, se convierte en ladrillos de barro".
TEST_CASE("Barro y arcilla: los dos se dejan en el suelo, y el barro se seca donde no haya agua") {
    CHECK(seTiraAlColocar(BLOCK_PEDAZO_ARCILLA));
    CHECK(seTiraAlColocar(BLOCK_PEDAZO_BARRO));
    CHECK(tamanoDeItemDejado(BLOCK_PEDAZO_ARCILLA, 10.0f) == doctest::Approx(BarroAlSol::TAMANO));
    CHECK((int)BLOCK_PEDAZO_ARCILLA <= (int)BLOCK_TYPE_MAX);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PEDAZO_ARCILLA), "PEDAZO DE ARCILLA") == 0);
    // Seco: sin agua pegada y sin lluvia encima. Ya no hace falta el sol.
    CHECK(BarroAlSol::seSeca(false, false));
    CHECK_FALSE(BarroAlSol::seSeca(true, false));       // junto al agua
    CHECK_FALSE(BarroAlSol::seSeca(false, true));       // lloviendole
    float s = 0.0f;
    for (int i = 0; i < 240; ++i) s = BarroAlSol::secadoTras(s, BarroAlSol::seSeca(false, false), 0.5f);
    CHECK(BarroAlSol::yaEsLadrillo(s));                 // dos minutos
    float m = 0.0f;
    for (int i = 0; i < 2000; ++i) m = BarroAlSol::secadoTras(m, BarroAlSol::seSeca(true, false), 0.5f);
    CHECK_FALSE(BarroAlSol::yaEsLadrillo(m));           // mojado, nunca
    const std::string src = fuenteMz();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("BarroAlSol::seSeca(agua, cielo && g_mojadoLluvia > 0.02f)") != std::string::npos);
    CHECK(src.find("CraftingRecipe recipe(BLOCK_PEDAZO_ARCILLA, 4, true);") != std::string::npos);
    CHECK(src.find("{ BLOCK_PEDAZO_ARCILLA,  \"Arcilla.png\"") != std::string::npos);
    std::ifstream img(raizMz() + "resourcepacks/Textures/Items/Arcilla.png", std::ios::binary);
    CHECK(img.good());
}
