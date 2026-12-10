// ============================================================================
// LO QUE EL JUGADOR ANADIO AL PAQUETE: tablones de mezquite, la dalbergia y el
// campeche, las herramientas de cobre y los cinco aceros de dos minerales.
// PEDIDO: "actualice y anadi mas cosas, agregalas".
// ============================================================================
#include "doctest/doctest.h"

#include "BlockType.h"
#include "Formas.h"
#include "Horno.h"
#include "terrain/DecorationSystem.h"
#include "ui/NombreItem.h"

#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

namespace {
std::string raizAn() {
    for (const char* p : { "", "../", "../../", "../../../" }) {
        std::ifstream f(std::string(p) + "src/main.cpp");
        if (f.good()) return p;
    }
    return "";
}
bool hay(const std::string& ruta) {
    std::ifstream f(raizAn() + ruta, std::ios::binary);
    return f.good();
}
}  // namespace

TEST_CASE("Anadidos: la dalbergia, el campeche y los tablones de mezquite son madera de verdad") {
    struct Arbol { BlockType tronco, dentro, hoja, tablon; const char* nombre; };
    const Arbol A[] = {
        { BLOCK_WOOD_DALBERGIA, BLOCK_WOOD_DALBERGIA_DENTRO, BLOCK_LEAVES_DALBERGIA, BLOCK_PLANKS_DALBERGIA, "Dalbergia" },
        { BLOCK_WOOD_CAMPECHE, BLOCK_WOOD_CAMPECHE_DENTRO, BLOCK_LEAVES_CAMPECHE, BLOCK_PLANKS_CAMPECHE, "Campeche" },
        { BLOCK_WOOD_MEZQUITE, BLOCK_WOOD_MEZQUITE_DENTRO, BLOCK_LEAVES_MEZQUITE, BLOCK_PLANKS_MEZQUITE, "Mezquite" },
        // PEDIDO: "anadi nuevos arboles y sus bloques".
        { BLOCK_WOOD_PARKINSONIA, BLOCK_WOOD_PARKINSONIA_DENTRO, BLOCK_LEAVES_PARKINSONIA, BLOCK_PLANKS_PARKINSONIA, "Parkinsonia" },
        { BLOCK_WOOD_GUAYACAN, BLOCK_WOOD_GUAYACAN_DENTRO, BLOCK_LEAVES_GUAYACAN, BLOCK_PLANKS_GUAYACAN, "Guayacan" },
    };
    const std::string src = [] {
        std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }();
    REQUIRE_FALSE(src.empty());
    for (const Arbol& a : A) {
        CAPTURE(a.nombre);
        CHECK(esTroncoDeArbol(a.tronco));
        CHECK(esTroncoDeArbol(a.dentro));
        CHECK(esHojaDeArbol(a.hoja));
        CHECK(esTablon(a.tablon));
        CHECK_FALSE(esTablon(a.tronco));
        CHECK(troncoDeSuDentro(a.dentro) == a.tronco);
        CHECK(fueraDelCreativo(a.dentro));
        CHECK_FALSE(daPinas(a.hoja));
        for (BlockType b : { a.tronco, a.dentro, a.hoja, a.tablon }) {
            CHECK((int)b <= (int)BLOCK_TYPE_MAX);
            REQUIRE(NombreItem::nombreDeItem(b) != nullptr);
            CHECK(std::strlen(NombreItem::nombreDeItem(b)) > 4);
        }
        // Se trabajan en la mesa, se rebajan con el hacha y arden en el horno.
        for (BlockType b : { a.tronco, a.hoja, a.tablon }) CHECK(Formas::materialDe(b) >= 0);
        BlockType queda, suelta;
        CHECK(Formas::rebajadoPorHacha(a.tablon, queda, suelta));
        CHECK(Formas::rebajadoPorHacha(a.tronco, queda, suelta));
        CHECK(Horno::combustibleDe(a.tronco).sirve());
        CHECK(Horno::combustibleDe(a.tablon).sirve());
        CHECK(Horno::receta(Horno::recetaDe(a.tronco, a.tronco)).sale == BLOCK_COAL_ITEM);
        // Sus imagenes estan.
        const std::string n = a.nombre;
        CHECK(hay("resourcepacks/Textures/Blocks/Tronco de " + n + ".png"));
        CHECK(hay("resourcepacks/Textures/Blocks/Tronco de " + n + " por dentro.png"));
        CHECK(hay("resourcepacks/Textures/Blocks/Hojas de " + n + ".png"));
        CHECK(hay("resourcepacks/Textures/Blocks/Tablones de Madera de " + n + ".png"));
        CHECK(src.find("\"Tablones de Madera de " + n + ".png\"") != std::string::npos);
    }
    // Del tronco salen SUS tablones, y el horno se puede hacer con ellos.
    CHECK(src.find("{ BLOCK_WOOD_DALBERGIA, BLOCK_WOOD_DALBERGIA_DENTRO, BLOCK_PLANKS_DALBERGIA },") != std::string::npos);
    CHECK(src.find("{ BLOCK_WOOD_CAMPECHE,  BLOCK_WOOD_CAMPECHE_DENTRO,  BLOCK_PLANKS_CAMPECHE },") != std::string::npos);
    CHECK(src.find("{ BLOCK_WOOD_MEZQUITE,  BLOCK_WOOD_MEZQUITE_DENTRO,  BLOCK_PLANKS_MEZQUITE },") != std::string::npos);
    CHECK(src.find("BLOCK_PLANKS_MEZQUITE, BLOCK_PLANKS_DALBERGIA,") != std::string::npos);
    CHECK(src.find("void generarFrondosa(int worldX, int baseY, int worldZ, BlockType TRONCO, BlockType HOJA,") != std::string::npos);
}

TEST_CASE("Anadidos: la dalbergia sale en el bosque calido y el campeche en la planicie, en minoria") {
    TerrainGen::DecorationSystem deco(4242);
    int dalCalido = 0, dalFrio = 0, camp = 0, total = 0;
    for (int x = 0; x < 200; ++x)
        for (int z = 0; z < 200; ++z) {
            ++total;
            if (deco.GetTreeType(x * 3, z * 3, TerrainGen::BIOME_FOREST, 0.75f) == TerrainGen::TREE_DALBERGIA) ++dalCalido;
            if (deco.GetTreeType(x * 3, z * 3, TerrainGen::BIOME_FOREST, 0.45f) == TerrainGen::TREE_DALBERGIA) ++dalFrio;
            if (deco.GetTreeType(x * 3, z * 3, TerrainGen::BIOME_PLAINS, 0.6f) == TerrainGen::TREE_CAMPECHE) ++camp;
        }
    CHECK(dalCalido > total / 50);
    CHECK(dalCalido < total / 8);
    CHECK(dalFrio == 0);                // madera de tierra caliente
    CHECK(camp > 0);
    CHECK(camp < total / 15);
}

TEST_CASE("Anadidos: las herramientas de cobre hacen lo de las de pedernal, mas deprisa y mas tiempo") {
    CHECK(esHacha(BLOCK_HACHA_COBRE));
    CHECK(esPico(BLOCK_PICO_COBRE));
    CHECK(esMartillo(BLOCK_MARTILLO_COBRE));
    CHECK_FALSE(esPico(BLOCK_HACHA_COBRE));
    for (BlockType t : { BLOCK_HACHA_COBRE, BLOCK_PICO_COBRE, BLOCK_MARTILLO_COBRE }) {
        CHECK(esDeCobre(t));
        CHECK(esHerramientaGastable(t));
        CHECK(vidaMaximaHerramienta(t) > 0);
        CHECK((int)t <= (int)BLOCK_TYPE_MAX);
    }
    CHECK_FALSE(esDeCobre(BLOCK_HACHA_PEDERNAL));
    // Aguantan mas que las de pedernal, que aguantan mas que las de piedra.
    CHECK(vidaMaximaHerramienta(BLOCK_HACHA_COBRE) > vidaMaximaHerramienta(BLOCK_HACHA_PEDERNAL));
    CHECK(vidaMaximaHerramienta(BLOCK_PICO_COBRE) > vidaMaximaHerramienta(BLOCK_PICO_PEDERNAL));
    CHECK(vidaMaximaHerramienta(BLOCK_MARTILLO_COBRE) > vidaMaximaHerramienta(BLOCK_MARTILLO_PEDERNAL));
    CHECK(vidaMaximaHerramienta(BLOCK_HACHA_PEDERNAL) > vidaMaximaHerramienta(BLOCK_HACHA_PIEDRA));
    // Y van mas deprisa.
    CHECK(RITMO_DE_COBRE < 1.0f);
    CHECK(RITMO_DE_COBRE > 0.4f);
    // Gastan como las suyas: el hacha en la madera (y en la punta del maguey), el pico en la roca.
    CHECK(desgasteHerramienta(BLOCK_HACHA_COBRE, BLOCK_WOOD) == desgasteHerramienta(BLOCK_HACHA_PEDERNAL, BLOCK_WOOD));
    CHECK(desgasteHerramienta(BLOCK_HACHA_COBRE, BLOCK_MAGUEY_PUNTA) == 2);
    CHECK(desgasteHerramienta(BLOCK_HACHA_COBRE, BLOCK_STONE) == 0);
    CHECK(desgasteHerramienta(BLOCK_PICO_COBRE, BLOCK_STONE) == desgasteHerramienta(BLOCK_PICO_PEDERNAL, BLOCK_STONE));
    CHECK(esHachaFina(BLOCK_HACHA_COBRE));
    CHECK(esHachaFina(BLOCK_HACHA_PEDERNAL));
    CHECK_FALSE(esHachaFina(BLOCK_HACHA_PIEDRA));
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_HACHA_COBRE), "HACHA DE COBRE") == 0);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PICO_COBRE), "PICO DE COBRE") == 0);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_MARTILLO_COBRE), "MARTILLO DE COBRE") == 0);
    for (const char* img : { "Hacha de Cobre.png", "Pico de Cobre.png", "Martillo de Cobre.png", "Pepita de cobre.png" })
        CHECK(hay(std::string("resourcepacks/Textures/Items/") + img));
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    // Se fabrican con lingote de cobre, y el martillo de cobre vale para lo del taller.
    CHECK(src.find("CraftingRecipe recipe(BLOCK_HACHA_COBRE, 1, false);") != std::string::npos);
    CHECK(src.find("CraftingRecipe recipe(BLOCK_PICO_COBRE, 1, false);") != std::string::npos);
    CHECK(src.find("CraftingRecipe recipe(BLOCK_MARTILLO_COBRE, 1, false);") != std::string::npos);
    CHECK(src.find("recipe.pattern[2] = BLOCK_LINGOTE_COBRE;") != std::string::npos);
    CHECK(src.find("BLOCK_MARTILLO_PEDERNAL, BLOCK_MARTILLO_COBRE }) {") != std::string::npos);
    // (Desde OPCIONES > MINADO la ventaja del metal se escala; al 100 % es la de siempre.)
    CHECK(src.find("const float ventaja = 1.0f - ritmoDeHerramienta(herramienta);") != std::string::npos);
    CHECK(src.find("breakTime *= (std::max)(0.05f, 1.0f - ventaja * opF(Opciones::COBRE_RAPIDEZ));") != std::string::npos);
    CHECK(ritmoDeHerramienta(BLOCK_PICO_COBRE) == doctest::Approx(RITMO_DE_COBRE));
    CHECK(ritmoDeHerramienta(BLOCK_PICO_PEDERNAL) == doctest::Approx(1.0f));
    // La pepita ya tiene su dibujo.
    CHECK(src.find("{ BLOCK_PEDAZO_COBRE,  \"Pepita de cobre.png\"") != std::string::npos);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PEDAZO_COBRE), "PEPITA DE COBRE") == 0);
}

TEST_CASE("Anadidos: cinco aceros, cada uno de sus dos minerales, con su lingote") {
    struct Acero { BlockType a, b, sale; const char* img; };
    const Acero A[] = {
        { BLOCK_PEDAZO_HEMATITE, BLOCK_PEDAZO_MAGNETITA, BLOCK_ACERO_HEMATITA_MAGNETITA, "Acero hematita magnetita.png" },
        { BLOCK_PEDAZO_LIMONITA, BLOCK_PEDAZO_HEMATITE, BLOCK_ACERO_LIMONITA_HEMATITA, "Acero limonita hematita.png" },
        { BLOCK_PEDAZO_LIMONITA, BLOCK_PEDAZO_MAGNETITA, BLOCK_ACERO_LIMONITA_MAGNETITA, "Acero limonita magnetita.png" },
        { BLOCK_PEDAZO_MAGNETITA, BLOCK_PIRITA, BLOCK_ACERO_MAGNETITA_PIRITA, "Acero magnetita pirita.png" },
        { BLOCK_PIRITA, BLOCK_PEDAZO_LIMONITA, BLOCK_ACERO_PIRITA_LIMONITA, "Acero pirita limonita.png" },
    };
    std::set<std::string> nombres;
    for (const Acero& x : A) {
        CAPTURE(x.img);
        const int r = Horno::recetaDe(x.a, x.b);
        REQUIRE(r >= 0);
        CHECK(Horno::receta(r).sale == x.sale);
        CHECK(Horno::recetaDe(x.b, x.a) == r);                  // en cualquier orden
        CHECK(Horno::receta(r).calor == Horno::CALOR_ALTO);     // se funden con carbon
        CHECK((int)x.sale <= (int)BLOCK_TYPE_MAX);
        REQUIRE(NombreItem::nombreDeItem(x.sale) != nullptr);
        nombres.insert(NombreItem::nombreDeItem(x.sale));
        CHECK(hay(std::string("resourcepacks/Textures/Items/") + x.img));
        // Con carbon de combustible, sale.
        Horno::Estado e;
        e.entrada[0] = { x.a, 1 };
        e.entrada[1] = { x.b, 1 };
        e.combustible = { BLOCK_COAL_ITEM, 1 };
        int hechas = 0;
        for (int i = 0; i < 400; ++i) hechas += Horno::paso(e, 0.05f);
        CHECK(hechas == 1);
        CHECK(e.salida[0].tipo == x.sale);
    }
    CHECK(nombres.size() == 5);         // cinco nombres distintos
    // El acero de siempre (hierro + carbon) sigue.
    CHECK(Horno::receta(Horno::recetaDe(BLOCK_LINGOTE_HIERRO, BLOCK_COAL_ITEM)).sale == BLOCK_LINGOTE_ACERO);
    CHECK(Horno::NUM_RECETAS >= 56);
}

// PEDIDO: "elimina el Hoz, y que las maderas y arboles nuevos den lo mismo que
// [los] demas arboles, o sea, palos, [y] sea posible ponerlo en la mesa de
// refineria".
TEST_CASE("Sin hoz, y las maderas nuevas valen para lo mismo que las demas") {
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    // La hoz no se fabrica con nada, y las guardadas se retiran al entrar.
    CHECK(src.find("CraftingRecipe recipe(BLOCK_HOE") == std::string::npos);
    CHECK(src.find("if (hueco.blockType == BLOCK_HOE) hueco.vaciar();") != std::string::npos);
    std::ifstream fc(raizAn() + "src/CatalogoCreativo.h", std::ios::binary);
    const std::string cat((std::istreambuf_iterator<char>(fc)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(cat.empty());
    CHECK(cat.find("BLOCK_HOE") == std::string::npos);

    // La mesa de refineria se fabrica con el tablon de cualquier madera.
    const size_t mesa = src.find("const BlockType TABLONES[] = {");
    REQUIRE(mesa != std::string::npos);
    const std::string lista = src.substr(mesa, 700);
    for (const char* tablon : { "BLOCK_PLANKS_ALTURAS", "BLOCK_PLANKS_MEZQUITE", "BLOCK_PLANKS_DALBERGIA",
                                "BLOCK_PLANKS_CAMPECHE", "BLOCK_PLANKS_PARKINSONIA", "BLOCK_PLANKS_GUAYACAN",
                                "BLOCK_PLANKS_PSEUDOSTROBUS", "BLOCK_PLANKS_OCOTE" }) {
        INFO(tablon);
        CHECK(lista.find(tablon) != std::string::npos);
    }
    // Y la mesa las sabe trabajar: tronco, hoja y tablon de las cinco nuevas.
    for (BlockType b : { BLOCK_WOOD_MEZQUITE, BLOCK_PLANKS_MEZQUITE, BLOCK_WOOD_DALBERGIA, BLOCK_PLANKS_DALBERGIA,
                         BLOCK_WOOD_CAMPECHE, BLOCK_PLANKS_CAMPECHE, BLOCK_WOOD_PARKINSONIA, BLOCK_PLANKS_PARKINSONIA,
                         BLOCK_WOOD_GUAYACAN, BLOCK_PLANKS_GUAYACAN })
        CHECK(Formas::materialDe(b) >= 0);
    // Sus tablones cuentan como tablon (palos, horno, sonido de madera).
    for (BlockType b : { BLOCK_PLANKS_MEZQUITE, BLOCK_PLANKS_DALBERGIA, BLOCK_PLANKS_CAMPECHE,
                         BLOCK_PLANKS_PARKINSONIA, BLOCK_PLANKS_GUAYACAN })
        CHECK(esTablon(b));
    // Sus copas dan palos: no tienen bloque de rama, asi que sale de la hoja.
    const size_t palos = src.find("LOS ARBOLES NUEVOS DAN PALOS");
    REQUIRE(palos != std::string::npos);
    const std::string regla = src.substr(palos, 1500);
    for (const char* hoja : { "case BLOCK_LEAVES_MEZQUITE:", "case BLOCK_LEAVES_DALBERGIA:", "case BLOCK_LEAVES_CAMPECHE:",
                              "case BLOCK_LEAVES_PARKINSONIA:", "case BLOCK_LEAVES_GUAYACAN:" })
        CHECK(regla.find(hoja) != std::string::npos);
    CHECK(regla.find("if (dado < 35) return BLOCK_STICK;") != std::string::npos);
}

// PEDIDO: "cambia que los nopales de Castilla sean cubos totales con espinas
// realistas y las tunas crezcan mejor y que no puedan generarse si hay un
// bloque tapando su generacion".
TEST_CASE("Nopal de Castilla: cubo total con espinas en areolas, y tunas que crecen con sitio") {
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    // La pieza de la planta llena su casilla: la misma caja para ver y para tocar.
    CHECK(src.find("inline bool nopalEsCuboTotal(BlockType t) {") != std::string::npos);
    CHECK(src.find("if (nopalEsCuboTotal(tipo) && !pencaCaida) {") != std::string::npos);
    CHECK(src.find("f.maxX = f.maxY = f.maxZ = 1.0f;") != std::string::npos);
    // Y el mallador la dibuja como cubo, sin las rodajas; entre dos cubos no hay cara.
    CHECK(src.find("if (nf.cuboTotal) {") != std::string::npos);
    CHECK(src.find("} else if (!esTuna(block)) {") != std::string::npos);
    CHECK(src.find("caraC[d] = !nopalEsCuboTotal(vecC[d]);") != std::string::npos);
    // Espinas: de areolas, solo en caras al aire, con su piel de color paja.
    CHECK(src.find("if (!caraC[d] || vecC[d] != BLOCK_AIR) continue;") != std::string::npos);
    std::ifstream piel(raizAn() + "resourcepacks/Textures/Blocks/Espina de nopal.png", std::ios::binary);
    CHECK(piel.good());
    // La tuna crece (su caja depende de cuanto lleva) y apunta a SU penca.
    CHECK(src.find("float tunaCrecimiento(int fx, int fy, int fz) {") != std::string::npos);
    CHECK(src.find("/*empotrar=*/false, tunaCrecimiento(wx, wy, wz));") != std::string::npos);
    CHECK(src.find("if (hayNopal) return esDeNopal(dx, dy, dz);") != std::string::npos);
    // Sin sitio no hay tuna: ni con un bloque delante, ni sin su penca.
    CHECK(src.find("if (leerN(fx + SITIOS[s][0], fy + SITIOS[s][1], fz + SITIOS[s][2]) != BLOCK_AIR)") != std::string::npos);
    CHECK(src.find("if (!conPenca) continue;") != std::string::npos);
}

// PEDIDO: "analiza el nuevo mundo que cree para que te orientes de como quiero
// que se vean los nopales, revisa lo que hizo el jugador". Los dos nopales que
// levanto a mano: tallo fino, brazos tendidos en horizontal, copa ancha y plana
// en los grandes, y tunas de los tres colores mezcladas.
TEST_CASE("Nopal de Castilla: brazos tendidos, copa en los grandes y tunas mezcladas") {
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("if (!poner(x + dx, y0, z + dz)) break;") != std::string::npos);
    CHECK(src.find("const bool conCopa = altoReal >= 5 && (talla >= 2 || rnd(57, 100) < 40);") != std::string::npos);
    CHECK(src.find("const int y = topeTallo - 2 + piso;") != std::string::npos);
    CHECK(src.find("if (!tierna && !esCladodio(anfitrion)) continue;") != std::string::npos);
    CHECK(src.find("ponerN(fx, fy, fz, estaTuna);") != std::string::npos);
}

// FALLO REAL: un mundo recien creado guardaba sus chunks en la carpeta del
// mundo que se habia jugado antes, porque el gestor de guardado seguia vivo.
TEST_CASE("Guardado: un mundo nuevo no hereda el gestor de guardado del anterior") {
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    const size_t a = src.find("if (saveManager && saveManagerRuta != path) {");
    const size_t b = src.find("if (useAAASystem && !saveManager) {");
    REQUIRE(a != std::string::npos);
    REQUIRE(b != std::string::npos);
    CHECK(a < b);
    CHECK(src.find("saveManagerRuta = path;") != std::string::npos);
}

// PEDIDO: "a todos anadeles la habilidad de colocarlos sueltos, como el nopal y
// maguey [...] y con los bloques sea el mismo codigo pero que sea cuando lo
// sueltas con Q, aun se mantenga el boton de click derecho".
TEST_CASE("Dejar suelto: todo item con clic derecho, y los bloques con Q") {
    std::ifstream f(raizAn() + "src/main.cpp", std::ios::binary);
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    // Clic derecho: lo que no es un bloque se deja, con su desgaste.
    CHECK(src.find("const bool seDejaSuelto = seTiraAlColocar(selectedBlock) || !isPlaceableItem(selectedBlock);") != std::string::npos);
    CHECK(src.find("if (result.hit && seDejaSuelto) {") != std::string::npos);
    CHECK(src.find("Vec3(direction.x * 1.6f, 0.6f, direction.z * 1.6f), vidaDejada);") != std::string::npos);
    // Q: el bloque se deja como cubo posado; el clic derecho lo sigue colocando.
    const size_t q = src.find("void dropSelectedItem(GameState* state) {");
    REQUIRE(q != std::string::npos);
    const size_t deja = src.find("if (seDejaComoCubo(itemType)) {", q);
    const size_t suelta = src.find("state->spawnItem(spawnPos, itemType, vidaSoltada);", q);
    REQUIRE(deja != std::string::npos);
    REQUIRE(suelta != std::string::npos);
    CHECK(deja < suelta);
    CHECK(src.find("if (item.tirado && seDejaComoCubo(item.blockType)) {") != std::string::npos);
    // Y al recogerla con F, la herramienta vuelve con la vida que tenia.
    CHECK(src.find("state->inventory.addHerramienta(state->items[(size_t)i].blockType,") != std::string::npos);
}
