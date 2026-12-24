// ============================================================================
// EL HORNO DE BARRO
// ============================================================================
// PEDIDO: "que al darle clic derecho te abra una seccion donde tenga 6
// casillas, 3 del lado derecho y las otras 3 del lado izquierdo [...] cobre
// crudo con cobre crudo, y carbon de combustible, te dara lingote de cobre, y
// tu crearas 50 tipos de combinaciones [...] cada [combustible] da mas calor y
// dura mas que otros, los minerales duran mas que los vegetales".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include "Horno.h"
#include "ui/NombreItem.h"

using namespace Horno;

namespace {
std::string raizH() {
    for (const char* p : { "", "../", "../../", "../../../" }) {
        FuenteMotor::Flujo f{std::string(p)};
        if (f.good()) return p;
    }
    return "";
}
std::string leerH(const std::string& ruta) {
    std::ifstream f(raizH() + ruta, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
Estado cargado(BlockType a, BlockType b, BlockType comb, int n = 4) {
    Estado e;
    e.entrada[0] = { a, n };
    e.entrada[1] = { b, n };
    e.combustible = { comb, n };
    return e;
}
// Avanza a pasos de cuadro, como el juego.
int correr(Estado& e, float segundos) {
    int hechas = 0;
    for (float t = 0.0f; t < segundos; t += 0.05f) hechas += paso(e, 0.05f);
    return hechas;
}
}  // namespace

TEST_CASE("Horno: el ejemplo del pedido, cobre crudo con cobre crudo y carbon da lingote de cobre") {
    Estado e = cargado(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER, BLOCK_COAL_ITEM);
    CHECK(avisoDe(e) == COCIENDO);
    CHECK(correr(e, 12.5f) == 1);
    CHECK(e.salida[0].tipo == BLOCK_LINGOTE_COBRE);
    CHECK(e.salida[0].n == 1);
    // Se gasto uno de cada ingrediente y una pieza de carbon, que sigue ardiendo.
    CHECK(e.entrada[0].n == 3);
    CHECK(e.entrada[1].n == 3);
    CHECK(e.combustible.n == 3);
    CHECK(e.ardiendo());
    CHECK(e.calor == CALOR_ALTO);
}

TEST_CASE("Horno: hay exactamente 50 combinaciones, todas distintas y con sentido") {
    CHECK(NUM_RECETAS >= 50);      // las 50 del pedido, mas las dos de la magnetita
    std::set<std::pair<int, int>> vistas;
    std::set<int> productos;
    for (int i = 0; i < NUM_RECETAS; ++i) {
        const Receta& r = receta(i);
        CAPTURE(i);
        const std::pair<int, int> par = r.a < r.b ? std::make_pair(r.a, r.b) : std::make_pair(r.b, r.a);
        CHECK(vistas.insert(par).second);          // ningun par repetido
        CHECK(r.a != 0);
        CHECK(r.b != 0);
        CHECK((int)r.sale > 0);
        CHECK((int)r.sale <= BLOCK_TYPE_MAX);
        CHECK(r.cuantas >= 1);
        CHECK(r.cuantas <= 4);
        CHECK(r.calor >= CALOR_BAJO);
        CHECK(r.calor <= CALOR_ALTO);
        CHECK(r.segundos >= 3.0f);
        CHECK(r.segundos <= 20.0f);
        // El producto tiene nombre propio, sin enie ni acentos.
        const char* nombre = NombreItem::nombreDeItem(r.sale);
        REQUIRE(nombre != nullptr);
        CHECK(std::strlen(nombre) > 0);
        productos.insert((int)r.sale);
    }
    // Metales, piedra, polvos y bloques: no todo da lo mismo.
    CHECK(productos.size() >= 14);
    for (BlockType t : { BLOCK_LINGOTE_COBRE, BLOCK_LINGOTE_ZINC, BLOCK_LINGOTE_LATON, BLOCK_LINGOTE_HIERRO,
                         BLOCK_LINGOTE_ACERO, BLOCK_CAL, BLOCK_CENIZA, BLOCK_MORTERO, BLOCK_LADRILLO_BARRO,
                         BLOCK_STONE, BLOCK_COBBLESTONE, BLOCK_COAL_ITEM, BLOCK_DIRT_POWDER })
        CHECK(productos.count((int)t) == 1);
}

TEST_CASE("Horno: cada combinacion sale por lo que dice, en cualquier orden, y ninguna tapa a otra") {
    // Un bloque concreto de cada clase, para probar las que piden "cualquiera".
    auto ejemplo = [](int ing) -> BlockType {
        switch (ing) {
            case CUALQUIER_TRONCO: return BLOCK_WOOD_ENCINO;
            case CUALQUIER_TABLON: return BLOCK_PLANKS_OYAMEL;
            case CUALQUIER_HOJA:   return BLOCK_LEAVES_PATULA;
            case CUALQUIER_RAMA:   return BLOCK_RAMA_OCOTE;
            default:               return (BlockType)ing;
        }
    };
    for (int i = 0; i < NUM_RECETAS; ++i) {
        const Receta& r = receta(i);
        CAPTURE(i);
        const BlockType a = ejemplo(r.a), b = ejemplo(r.b);
        CHECK(recetaDe(a, b) == i);
        CHECK(recetaDe(b, a) == i);
        CHECK(esIngrediente(a));
        CHECK(esIngrediente(b));
    }
    // Lo que no combina, no combina.
    CHECK(recetaDe(BLOCK_RAW_COPPER, BLOCK_DIRT) == -1);
    CHECK(recetaDe(BLOCK_RAW_COPPER, BLOCK_AIR) == -1);
    CHECK(recetaDe(BLOCK_AIR, BLOCK_AIR) == -1);
    CHECK_FALSE(esIngrediente(BLOCK_TUNA));
    // El carbon sale de la madera que sea.
    CHECK(receta(recetaDe(BLOCK_WOOD, BLOCK_WOOD_PSEUDOSTROBUS)).sale == BLOCK_COAL_ITEM);
    CHECK(receta(recetaDe(BLOCK_PLANKS_ALTURAS, BLOCK_PLANKS)).sale == BLOCK_COAL_ITEM);
    // Y el laton, del cobre con el zinc.
    CHECK(receta(recetaDe(BLOCK_RAW_ZINC, BLOCK_RAW_COPPER)).sale == BLOCK_LINGOTE_LATON);
    CHECK(receta(recetaDe(BLOCK_LINGOTE_HIERRO, BLOCK_COAL_ITEM)).sale == BLOCK_LINGOTE_ACERO);
}

TEST_CASE("Horno: cada combustible da su calor y dura lo suyo; el mineral dura mas que el vegetal") {
    const Combustible carbon = combustibleDe(BLOCK_COAL_ITEM);
    const Combustible tronco = combustibleDe(BLOCK_WOOD);
    const Combustible tablon = combustibleDe(BLOCK_PLANKS_ENCINO);
    const Combustible rama = combustibleDe(BLOCK_RAMA_PINO);
    const Combustible palo = combustibleDe(BLOCK_STICK);
    const Combustible hojas = combustibleDe(BLOCK_LEAVES);
    for (const Combustible& c : { carbon, tronco, tablon, rama, palo, hojas }) CHECK(c.sirve());
    CHECK(carbon.mineral);
    CHECK_FALSE(tronco.mineral);
    CHECK_FALSE(hojas.mineral);
    // PEDIDO: "haz que el horno con tablones de madera puedas usarlo como
    // combustible igual de efectivo que el carbon": mismo calor, mismo aguante.
    CHECK(tablon.calor == carbon.calor);
    CHECK(tablon.segundos == doctest::Approx(carbon.segundos));
    CHECK(tablon.calor == CALOR_ALTO);
    CHECK_FALSE(tablon.mineral);
    // El resto, de mas a menos: carbon, tronco, rama, palo, hojas.
    CHECK(carbon.segundos > tronco.segundos);
    CHECK(tronco.segundos > rama.segundos);
    CHECK(rama.segundos > palo.segundos);
    CHECK(palo.segundos > hojas.segundos);
    CHECK(carbon.calor > tronco.calor);
    CHECK(tronco.calor > hojas.calor);
    // El mineral dura mas que cualquier vegetal, MENOS los tablones, que lo igualan.
    for (int id = 1; id <= BLOCK_TYPE_MAX; ++id) {
        const Combustible c = combustibleDe((BlockType)id);
        if (!c.sirve() || c.mineral || esTabla((BlockType)id)) continue;
        CAPTURE(id);
        CHECK(c.segundos < carbon.segundos);
        CHECK(c.calor < carbon.calor);
    }
    // Lo que no arde, no arde.
    CHECK_FALSE(combustibleDe(BLOCK_STONE).sirve());
    CHECK_FALSE(combustibleDe(BLOCK_RAW_COPPER).sirve());
    CHECK_FALSE(combustibleDe(BLOCK_AIR).sirve());
    CHECK_FALSE(combustibleDe(BLOCK_TAZON_PINO_AGUA).sirve());
    // Medio tablon no arde como uno entero: solo cuentan los enteros.
    CHECK_FALSE(combustibleDe(BLOCK_PLANKS_L1).sirve());
}

TEST_CASE("Horno: sin calor suficiente no cuece ni gasta el combustible") {
    // El metal pide calor ALTO: con leña no se funde, y la leña no se quema.
    Estado e = cargado(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER, BLOCK_WOOD);
    CHECK(avisoDe(e) == FALTA_CALOR);
    CHECK(correr(e, 40.0f) == 0);
    CHECK(e.combustible.n == 4);
    CHECK_FALSE(e.ardiendo());
    CHECK(e.salida[0].vacia());
    // El barro pide calor MEDIO: con hojas no, con leña si.
    Estado b = cargado(BLOCK_PEDAZO_BARRO, BLOCK_PEDAZO_BARRO, BLOCK_LEAVES);
    CHECK(avisoDe(b) == FALTA_CALOR);
    CHECK(correr(b, 20.0f) == 0);
    b.combustible = { BLOCK_PLANKS, 2 };
    CHECK(avisoDe(b) == COCIENDO);
    CHECK(correr(b, 8.5f) == 2);
    CHECK(b.salida[0].tipo == BLOCK_LADRILLO_BARRO);
    // Secar tierra sale con hojas.
    Estado t = cargado(BLOCK_DIRT, BLOCK_DIRT, BLOCK_LEAVES_ENCINO, 8);
    CHECK(avisoDe(t) == COCIENDO);
    CHECK(correr(t, 5.5f) == 4);
    CHECK(t.salida[0].tipo == BLOCK_DIRT_POWDER);
}

TEST_CASE("Horno: no prende si no hay nada que cocer, y se apaga cuando el fuego se acaba") {
    // Solo combustible: no se gasta.
    Estado e;
    e.combustible = { BLOCK_COAL_ITEM, 3 };
    CHECK(avisoDe(e) == FALTA_INGREDIENTE);
    CHECK(correr(e, 30.0f) == 0);
    CHECK(e.combustible.n == 3);
    CHECK_FALSE(e.ardiendo());
    // Dos cosas que no combinan: tampoco.
    e.entrada[0] = { BLOCK_RAW_COPPER, 1 };
    e.entrada[1] = { BLOCK_DIRT, 1 };
    CHECK(avisoDe(e) == NO_COMBINAN);
    correr(e, 10.0f);
    CHECK(e.combustible.n == 3);
    // Sin combustible: lo dice.
    Estado s = cargado(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER, BLOCK_AIR);
    s.combustible = Pila();
    CHECK(avisoDe(s) == FALTA_COMBUSTIBLE);
    CHECK(correr(s, 30.0f) == 0);
    // Un palo (5 s) no alcanza para una coccion de 3 s dos veces: hace una y
    // el fuego se acaba; lo que llevaba de la segunda se enfria.
    Estado p;
    p.entrada[0] = { BLOCK_STICK, 2 };
    p.entrada[1] = { BLOCK_STICK, 2 };
    p.combustible = { BLOCK_STICK, 1 };
    CHECK(correr(p, 20.0f) == 1);
    CHECK_FALSE(p.ardiendo());
    CHECK(p.calor == SIN_CALOR);
    CHECK(p.avance == doctest::Approx(0.0f));
    CHECK(p.entrada[0].n == 1);
    CHECK(p.combustible.vacia());
}

TEST_CASE("Horno: una pieza de carbon cuece varias veces, y el fuego sigue hasta gastarse") {
    Estado e = cargado(BLOCK_RAW_ZINC, BLOCK_RAW_ZINC, BLOCK_COAL_ITEM, 20);
    // 80 s de carbon, 10 s por lingote: 8 lingotes con UNA pieza.
    CHECK(correr(e, 80.5f) >= 8);
    CHECK(e.combustible.n >= 18);
    CHECK(e.salida[0].tipo == BLOCK_LINGOTE_ZINC);
    // Un paso largo de golpe da lo mismo que muchos cortos.
    Estado a = cargado(BLOCK_RAW_ZINC, BLOCK_RAW_ZINC, BLOCK_COAL_ITEM, 20);
    Estado b = a;
    int ha = 0, hb = 0;
    for (int i = 0; i < 60; ++i) ha += paso(a, 1.0f);
    for (int i = 0; i < 6000; ++i) hb += paso(b, 0.01f);
    CHECK(ha == 6);
    CHECK(std::abs(ha - hb) <= 1);
}

TEST_CASE("Horno: los resultados se reparten en las tres casillas y, llenas, para sin perder nada") {
    Estado e = cargado(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER, BLOCK_COAL_ITEM, 5);
    // Las tres ocupadas por otras cosas: no cabe.
    e.salida[0] = { BLOCK_CAL, 1 };
    e.salida[1] = { BLOCK_CENIZA, 1 };
    e.salida[2] = { BLOCK_MORTERO, 1 };
    CHECK(avisoDe(e) == SALIDA_LLENA);
    CHECK(correr(e, 30.0f) == 0);
    CHECK(e.entrada[0].n == 5);
    CHECK(e.combustible.n == 5);
    // Se libera una: va ahi.
    e.salida[1] = Pila();
    CHECK(correr(e, 12.5f) == 1);
    CHECK(e.salida[1].tipo == BLOCK_LINGOTE_COBRE);
    // Lo mismo se junta en la misma casilla, no en otra.
    CHECK(dondeCabe(e, BLOCK_LINGOTE_COBRE, 1) == 1);
    // Una pila llena no admite mas: busca otra casilla.
    e.salida[1].n = TOPE_PILA;
    e.salida[0] = Pila();
    CHECK(dondeCabe(e, BLOCK_LINGOTE_COBRE, 1) == 0);
}

TEST_CASE("Horno: se guarda y se carga igual, y un archivo roto no mete basura") {
    Estado e = cargado(BLOCK_PEDAZO_HEMATITE, BLOCK_COAL_ITEM, BLOCK_COAL_ITEM, 7);
    correr(e, 5.0f);
    e.salida[2] = { BLOCK_LINGOTE_ACERO, 9 };
    std::stringstream ss(std::ios::in | std::ios::out | std::ios::binary);
    escribir(ss, e);
    Estado l;
    REQUIRE(leer(ss, l));
    for (int i = 0; i < ENTRADAS; ++i) {
        CHECK(l.entrada[i].tipo == e.entrada[i].tipo);
        CHECK(l.entrada[i].n == e.entrada[i].n);
    }
    CHECK(l.combustible.n == e.combustible.n);
    CHECK(l.salida[2].tipo == BLOCK_LINGOTE_ACERO);
    CHECK(l.salida[2].n == 9);
    CHECK(l.fuego == doctest::Approx(e.fuego));
    CHECK(l.avance == doctest::Approx(e.avance));
    CHECK(l.calor == e.calor);
    // Truncado: avisa.
    std::stringstream corto(std::string("abc"), std::ios::in | std::ios::binary);
    Estado x;
    CHECK_FALSE(leer(corto, x));
    // Con numeros imposibles: las casillas quedan vacias.
    std::stringstream malo(std::ios::in | std::ios::out | std::ios::binary);
    for (int i = 0; i < 6; ++i) {
        const int32_t v[2] = { 999999, -5 };
        malo.write(reinterpret_cast<const char*>(v), sizeof(v));
    }
    const float f[3] = { -1.0f, 1e9f, 5.0f };
    const int32_t c = 77;
    malo.write(reinterpret_cast<const char*>(f), sizeof(f));
    malo.write(reinterpret_cast<const char*>(&c), sizeof(c));
    Estado m;
    REQUIRE(leer(malo, m));
    CHECK(m.vacio());
    CHECK(m.fuego == 0.0f);
    CHECK(m.calor == SIN_CALOR);
}

TEST_CASE("Horno: lo nuevo son items con nombre, imagen y sitio en el juego") {
    const BlockType NUEVOS[] = { BLOCK_LINGOTE_COBRE, BLOCK_LINGOTE_ZINC, BLOCK_LINGOTE_LATON, BLOCK_LINGOTE_HIERRO,
                                 BLOCK_LINGOTE_ACERO, BLOCK_CAL, BLOCK_CENIZA, BLOCK_MORTERO, BLOCK_LADRILLO_BARRO };
    const char* const IMAGEN[] = { "Lingote de cobre.png", "Lingote de zinc.png", "Lingote de laton.png",
                                   "Lingote de hierro.png", "Lingote de acero.png", "Cal.png", "Ceniza.png",
                                   "Mortero.png", "Ladrillo cocido.png" };
    const std::string src = FuenteMotor::con(leerH);
    REQUIRE(!src.empty());
    for (int i = 0; i < 9; ++i) {
        CAPTURE(i);
        CHECK((int)NUEVOS[i] <= (int)BLOCK_TYPE_MAX);
        CHECK((int)NUEVOS[i] > (int)BLOCK_LAST_PLACEABLE);
        std::ifstream img(raizH() + "resourcepacks/Textures/Items/" + IMAGEN[i], std::ios::binary);
        CHECK(img.good());
        CHECK(src.find(std::string("\"") + IMAGEN[i] + "\"") != std::string::npos);
    }
    CHECK((int)BLOCK_LADRILLO_BARRO <= (int)BLOCK_TYPE_MAX);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_LINGOTE_COBRE), "LINGOTE DE COBRE") == 0);
    // Las cuatro caras del horno estan, y ya no se piden las tres retiradas.
    for (const char* n : { "Horno de Barro.png", "Horno de Barro por arriba.png", "Horno de Barro por lados.png",
                           "Horno de Barro por abajo.png" }) {
        std::ifstream img(raizH() + "resourcepacks/Textures/Blocks/" + n, std::ios::binary);
        CHECK(img.good());
    }
    CHECK(src.find("Horno de barro en pasto.png") == std::string::npos);
    // El juego abre el horno con clic derecho, lo dibuja, lo actualiza y lo guarda.
    CHECK(src.find("abrirHorno(state, mira.blockPos);") != std::string::npos);
    CHECK(src.find("dibujarHorno(window, width, height);") != std::string::npos);
    CHECK(src.find("actualizarHornos(g_gameState, deltaTime);") != std::string::npos);
    CHECK(src.find("worldPath / \"hornos.dat\"") != std::string::npos);
}

// PEDIDO: "arregla que se vea la textura de [la boca del horno] en la cara que
// siempre mira al jugador al colocar, como en minecraft".
// Y despues: "que la cara del horno mire al lado que el jugador lo puso
// enfrente, y por defecto al este".
TEST_CASE("Horno: la boca mira a quien lo coloca, y se enciende sin cambiar de lado") {
    // Mirando al sur (+Z) la boca queda al norte, hacia el jugador; y asi los cuatro.
    CHECK(giroDeHornoAlColocar(0.0f, 1.0f) == 0);     // boca al norte
    CHECK(giroDeHornoAlColocar(0.0f, -1.0f) == 2);    // boca al sur
    CHECK(giroDeHornoAlColocar(1.0f, 0.0f) == 3);     // boca al oeste
    CHECK(giroDeHornoAlColocar(-1.0f, 0.0f) == 1);    // boca al este
    CHECK(giroDeHornoAlColocar(0.9f, 0.3f) == 3);     // en diagonal, el lado dominante
    // Sin direccion (mirando recto arriba o abajo): por defecto, boca al este.
    CHECK(giroDeHornoAlColocar(0.0f, 0.0f) == 1);
    CHECK(caraDeLaBoca(hornoCon(giroDeHornoAlColocar(0.0f, 0.0f), false)) == 4);
    // La cara de textura de la boca, con la numeracion REAL del mallador
    // (DIR_VEC: 2 = +Z, 3 = -Z, 4 = +X, 5 = -X). 2026-12-05: aqui ponia
    // 2 = -Z, igual que el codigo, y por eso el test pasaba con la boca detras.
    static const int CARA[4] = { 3, 4, 2, 5 };
    // Y la cara queda del lado del jugador: la normal de esa cara es contraria a su mirada.
    static const int NORMAL[6][2] = { { 0, 0 }, { 0, 0 }, { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };   // (x, z) por cara
    static const float MIRA[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
    for (const auto& m : MIRA) {
        const BlockType h = hornoCon(giroDeHornoAlColocar(m[0], m[1]), false);
        const int cara = caraDeLaBoca(h);
        CHECK((float)NORMAL[cara][0] * m[0] + (float)NORMAL[cara][1] * m[1] == doctest::Approx(-1.0f));
    }
    for (int g = 0; g < 4; ++g)
        for (bool enc : { false, true }) {
            const BlockType h = hornoCon(g, enc);
            CAPTURE(g);
            CHECK(esHorno(h));
            CHECK(esHornoEncendido(h) == enc);
            CHECK(giroDeHorno(h) == g);
            CHECK(caraDeLaBoca(h) == CARA[g]);
            CHECK((int)h <= (int)BLOCK_TYPE_MAX);
            // Encender o apagar no lo gira.
            CHECK(giroDeHorno(hornoCon(giroDeHorno(h), !enc)) == g);
            REQUIRE(NombreItem::nombreDeItem(h) != nullptr);
        }
    // Los de siempre siguen siendo los que miran al norte (los mundos guardados no cambian).
    CHECK(hornoCon(0, false) == BLOCK_HORNO);
    CHECK(hornoCon(0, true) == BLOCK_HORNO_ENCENDIDO);
    CHECK(hornoCon(4, false) == BLOCK_HORNO);          // el giro da la vuelta
    CHECK_FALSE(esHorno(BLOCK_STONE));
    CHECK_FALSE(esHorno(BLOCK_MESA_REFINERIA));
    // En el inventario solo hay un horno: los girados y encendidos no salen en el creativo.
    for (int g = 1; g < 4; ++g) CHECK(fueraDelCreativo(hornoCon(g, false)));
    const std::string src = FuenteMotor::con(leerH);
    REQUIRE(!src.empty());
    CHECK(src.find("blockToPlace = hornoCon(giroDeHornoAlColocar(direction.x, direction.z), false);") != std::string::npos);
    CHECK(src.find("if (face == caraDeLaBoca(type)) return getTexture(\"Horno de Barro.png\");") != std::string::npos);
    CHECK(src.find("if (face == caraDeLaBoca(type)) return getCurrentHornoFrame();") != std::string::npos);
    CHECK(src.find("hornoCon(giroDeHorno(b), e.ardiendo())") != std::string::npos);
    CHECK(src.find("if (esHorno(blockType)) blockType = BLOCK_HORNO;") != std::string::npos);
    // La tabla NORMAL de arriba tiene que ser la del mallador: si alguien
    // cambia el orden de las caras alli, este test tiene que caerse.
    CHECK(src.find("{ 0, 0, 1}, { 0, 0,-1},   // north, south") != std::string::npos);
    CHECK(src.find("{ 1, 0, 0}, {-1, 0, 0}    // east, west") != std::string::npos);
}
