#include "doctest/doctest.h"
#include "ui/LibroRecetas.h"
#include "ui/NombreItem.h"
#include <string>
#include <vector>

// ============================================================================
// ⭐ EL LIBRO DE RECETAS (ui/LibroRecetas.h)
// ============================================================================
// PEDIDO: "quiero que tomes foto de los items y bloques de cada item en la
// seccion de crafteo en sus ordenes posibles, ejemplo: [. hilo obsidiana /
// . palo obsidiana / . palo .], [obsidiana hilo . / obsidiana palo . /
// . palo .] esto es el hacha y su nuevo crafteo".
//
// El emparejador que se prueba aqui es EL DEL JUEGO: CraftingSystem::
// matchesRecipe (main.cpp) llama a LibroRecetas::coincide. La tabla de
// recetas, en cambio, vive en main.cpp (no se puede incluir aqui); abajo va
// una COPIA de las recetas representativas (con forma, simetricas, sin forma,
// de una casilla) y el juego comprueba la tabla ENTERA al armar el libro:
// imprime "[LIBRO] N recetas, 0 sin variante, 0 choques" en el log.

using namespace LibroRecetas;

namespace {
Rejilla R(std::initializer_list<BlockType> v) {
    Rejilla r = rejillaVacia();
    size_t i = 0;
    for (BlockType t : v) { if (i < 9) r[i] = t; ++i; }
    return r;
}
constexpr BlockType _ = BLOCK_AIR;
constexpr BlockType H = BLOCK_HILO_IXTLE;
constexpr BlockType F = BLOCK_PEDERNAL_AFILADO;
constexpr BlockType M = BLOCK_STICK;
constexpr BlockType P = BLOCK_PEDAZO_PIEDRA;

struct Receta { Rejilla p; bool sinForma; BlockType res; };

// Copia de recetas de CraftingSystem::initializeRecipes (main.cpp).
std::vector<Receta> tablaDePrueba() {
    std::vector<Receta> t;
    t.push_back({ R({ P, H, _,  _, M, _,  _, _, _ }), false, BLOCK_HACHA_PIEDRA });
    t.push_back({ R({ _, P, _,  _, H, _,  _, M, _ }), false, BLOCK_MARTILLO_PIEDRA });
    t.push_back({ R({ _, H, F,  _, M, F,  _, M, _ }), false, BLOCK_HACHA_PEDERNAL });   // 2026-12-15: la nueva
    t.push_back({ R({ P, _, _,  H, _, _,  M, _, _ }), false, BLOCK_PALA_PIEDRA });   // despues del martillo, como en el juego
    t.push_back({ R({ P, _, _,  _, H, _,  _, _, M }), false, BLOCK_LANZA_PIEDRA });
    {
        const BlockType T = juegoDeTazon(0).tablon;
        t.push_back({ R({ _, _, _,  T, P, T,  _, T, _ }), false, juegoDeTazon(0).vacio });
    }
    t.push_back({ R({ _, BLOCK_PLANKS, _,  _, BLOCK_PLANKS, _,  _, _, _ }), false, BLOCK_STICK });
    t.push_back({ R({ P, P, P,  BLOCK_IXTLE_HOJA, _, _,  _, _, _ }), true, BLOCK_HILO_IXTLE });
    t.push_back({ R({ BLOCK_LEAVES, M, M,  BLOCK_LEAVES, _, _,  _, _, _ }), true, BLOCK_TECHO_HOJAS });
    t.push_back({ R({ BLOCK_WOOD, _, _,  _, _, _,  _, _, _ }), true, BLOCK_PLANKS });
    t.push_back({ R({ BLOCK_MARTILLO_PIEDRA, BLOCK_PEDAZO_OBSIDIANA, _,  _, _, _,  _, _, _ }), true, BLOCK_OBSIDIANA_AFILADA });
    return t;
}
// El matchRecipe del juego en pequeno: la primera receta que casa.
const Receta* primeraQueCasa(const std::vector<Receta>& t, const Rejilla& g) {
    for (const Receta& r : t) if (coincide(g, r.p, r.sinForma)) return &r;
    return nullptr;
}
}

TEST_CASE("Libro: el hacha y su espejo (el ejemplo del pedido)") {
    // [. H F / . M . / . . .] y [F H . / . M . / . . .]: la forma del pedido
    // (la del hacha de pedernal), normal y volteada.
    const Rejilla hacha = R({ _, H, F,  _, M, _,  _, _, _ });
    const Rejilla espejada = R({ F, H, _,  _, M, _,  _, _, _ });
    const std::vector<Rejilla> v = variantes(hacha, false);
    REQUIRE(v.size() == 2);
    CHECK(v[0] == hacha);          // primero, tal cual se escribio
    CHECK(v[1] == espejada);       // luego, su espejo
    // Las dos las acepta el emparejador real.
    CHECK(coincide(hacha, hacha, false));
    CHECK(coincide(espejada, hacha, false));
    // Movida de sitio, NO: ver el test de la pala y el martillo.
    CHECK_FALSE(coincide(R({ _, _, _,  _, H, F,  _, M, _ }), hacha, false));
}

TEST_CASE("Libro: la columna distingue la pala del martillo (sin desplazar)") {
    // piedra / hilo / palo: en la columna izquierda es la PALA, en la del
    // centro el MARTILLO. Si el emparejador moviera las formas de sitio, la
    // pala daria martillo (el banco lo cazo: "choque: PALA DE PIEDRA TAL CUAL
    // da MARTILLO DE PIEDRA").
    const Rejilla martillo = R({ _, P, _,  _, H, _,  _, M, _ });
    const Rejilla pala     = R({ P, _, _,  H, _, _,  M, _, _ });
    CHECK_FALSE(coincide(pala, martillo, false));
    CHECK_FALSE(coincide(martillo, pala, false));
    // El espejo de la pala (columna derecha) sigue siendo pala.
    CHECK(coincide(R({ _, _, P,  _, _, H,  _, _, M }), pala, false));
}

TEST_CASE("Libro: lo que NO es la receta no casa") {
    const Rejilla hacha = R({ _, H, F,  _, M, _,  _, _, _ });
    // Boca abajo: el mango tiene que ir debajo.
    CHECK_FALSE(coincide(R({ _, M, _,  _, H, F,  _, _, _ }), hacha, false));
    // Un ingrediente de mas.
    CHECK_FALSE(coincide(R({ _, H, F,  _, M, _,  _, P, _ }), hacha, false));
    // Separado (otra forma).
    CHECK_FALSE(coincide(R({ H, _, F,  _, M, _,  _, _, _ }), hacha, false));
    // Vacia.
    CHECK_FALSE(coincide(rejillaVacia(), hacha, false));
}

TEST_CASE("Libro: una receta simetrica no repite imagen") {
    // El martillo es la columna del centro: su espejo es el mismo.
    const Rejilla martillo = R({ _, P, _,  _, H, _,  _, M, _ });
    const std::vector<Rejilla> v = variantes(martillo, false);
    CHECK(v.size() == 1);
    for (size_t i = 0; i < v.size(); ++i)
        for (size_t j = i + 1; j < v.size(); ++j) CHECK(v[i] != v[j]);
    // El tazon (U de tablones) es simetrico: una sola foto.
    const Rejilla tazon = R({ _, _, _,  BLOCK_PLANKS, P, BLOCK_PLANKS,  _, BLOCK_PLANKS, _ });
    CHECK(variantes(tazon, false).size() == 1);
}

TEST_CASE("Libro: sin forma, los ingredientes cambian de sitio") {
    const Rejilla hilo = R({ P, P, P,  BLOCK_IXTLE_HOJA, _, _,  _, _, _ });
    const std::vector<Rejilla> v = variantes(hilo, true);
    REQUIRE(v.size() >= 3);
    CHECK(v.size() <= TOPE_VARIANTES);
    CHECK(v[0] == hilo);
    // La hoja no se queda siempre en la misma casilla.
    bool hojaSeMueve = false;
    for (const Rejilla& r : v) hojaSeMueve = hojaSeMueve || r[3] != BLOCK_IXTLE_HOJA;
    CHECK(hojaSeMueve);
    for (const Rejilla& r : v) CHECK(coincide(r, hilo, true));
    // Cuenta CASILLAS: dos hojas no son una.
    CHECK_FALSE(coincide(R({ P, P, P,  BLOCK_IXTLE_HOJA, BLOCK_IXTLE_HOJA, _,  _, _, _ }), hilo, true));
}

TEST_CASE("Libro: cada receta tiene variante y cada variante da SU receta") {
    const std::vector<Receta> t = tablaDePrueba();
    for (const Receta& r : t) {
        const std::vector<Rejilla> v = variantesAceptadas(r.p, r.sinForma, [&](const Rejilla& g) {
            const Receta* q = primeraQueCasa(t, g);
            return q != nullptr && q->res == r.res;
        });
        CAPTURE((int)r.res);
        REQUIRE(v.size() >= 1);
        CHECK(v[0] == r.p);
        for (const Rejilla& g : v) {
            const Receta* q = primeraQueCasa(t, g);
            REQUIRE(q != nullptr);
            CHECK(q->res == r.res);
        }
    }
}

TEST_CASE("Libro: el indice por ingredientes responde lo mismo que recorrer la tabla") {
    // MEDIDO: el recorrido entero costaba 119 ms al armar el libro (580
    // recetas). El indice solo prueba las recetas con los mismos ingredientes;
    // tiene que dar SIEMPRE la misma receta que el recorrido de siempre.
    const std::vector<Receta> t = tablaDePrueba();
    std::vector<Rejilla> pat;
    std::vector<uint8_t> sf;
    for (const Receta& r : t) { pat.push_back(r.p); sf.push_back(r.sinForma ? 1 : 0); }
    Indice idx;
    idx.armar(pat, sf);
    // Todas las candidatas de todas las recetas, y rejillas al azar.
    int comparadas = 0;
    for (const Receta& r : t)
        for (const Rejilla& g : candidatas(r.p, r.sinForma)) {
            CHECK(idx.primeraQueCasa(g) == idx.primeraQueCasaLenta(g));
            ++comparadas;
        }
    const BlockType COSAS[] = { _, _, _, H, F, M, P, BLOCK_PLANKS, BLOCK_WOOD, BLOCK_LEAVES };
    unsigned s = 12345u;
    for (int n = 0; n < 20000; ++n) {
        Rejilla g;
        for (size_t i = 0; i < 9; ++i) { s = s * 1103515245u + 12345u; g[i] = COSAS[(s >> 16) % 10]; }
        CHECK(idx.primeraQueCasa(g) == idx.primeraQueCasaLenta(g));
        ++comparadas;
    }
    CHECK(comparadas > 20000);
}

TEST_CASE("Libro: las recetas del mismo resultado se juntan en una entrada") {
    // El hilo de ixtle: una receta por hoja. En el libro, UNA fila cuyas
    // fotos alternan las hojas.
    const BlockType HOJAS[] = { BLOCK_IXTLE_HOJA, BLOCK_IXTLE_PEQUENA, BLOCK_IXTLE_GRANDE, BLOCK_IXTLE_ENORME };
    std::vector<Entrada> e;
    for (BlockType h : HOJAS) {
        Entrada x;
        x.resultado = BLOCK_HILO_IXTLE;
        x.cantidad = 4;
        x.sinForma = true;
        x.variantes = variantes(R({ P, P, P,  h, _, _,  _, _, _ }), true);
        e.push_back(x);
    }
    Entrada otra;
    otra.resultado = BLOCK_HACHA_PEDERNAL;
    otra.variantes = variantes(R({ _, H, F,  _, M, _,  _, _, _ }), false);
    e.insert(e.begin() + 2, otra);
    agrupar(e);
    REQUIRE(e.size() == 2);
    CHECK(e[0].resultado == BLOCK_HILO_IXTLE);
    CHECK(e[1].resultado == BLOCK_HACHA_PEDERNAL);
    CHECK(e[1].variantes.size() == 2);          // la que no se junta, intacta
    REQUIRE(e[0].variantes.size() == TOPE_GRUPO);
    // Las cuatro primeras fotos: el orden de siempre, con cada hoja.
    for (int k = 0; k < 4; ++k) CHECK(e[0].variantes[(size_t)k][3] == HOJAS[k]);
    completarEntrada(e[0], NombreItem::nombreDeItem, 20);
    // Se busca por cualquiera de las hojas.
    CHECK(e[0].clave.find(normalizar(NombreItem::nombreDeItem(BLOCK_IXTLE_ENORME))) != std::string::npos);
}

TEST_CASE("Libro: el ciclo de variantes") {
    CHECK(varianteEn(0.0, 2) == 0);
    CHECK(varianteEn(SEGUNDOS_POR_VARIANTE * 1.01, 2) == 1);
    CHECK(varianteEn(SEGUNDOS_POR_VARIANTE * 2.01, 2) == 0);
    CHECK(varianteEn(100.0, 1) == 0);
    CHECK(varianteEn(100.0, 0) == 0);
}

TEST_CASE("Libro: el buscador ignora mayusculas y acentos") {
    CHECK(normalizar("hácha") == "HACHA");
    CHECK(normalizar("  Obsidiána ") == "OBSIDIANA");
    CHECK(normalizar("piñón") == "PINON");
    CHECK(normalizar("ÁÉÍÓÚÑ") == "AEIOUN");
    CHECK(normalizar("h\xE1" "cha") == "HACHA");        // Latin-1 (getenv en Windows)
    CHECK(normalizar("pi\xF1\xF3n") == "PINON");

    std::vector<Entrada> e(3);
    e[0].resultado = BLOCK_HACHA_PEDERNAL;
    e[0].variantes.push_back(R({ _, H, F,  _, M, _,  _, _, _ }));
    e[1].resultado = BLOCK_DAGA_OBSIDIANA;
    e[1].variantes.push_back(R({ BLOCK_OBSIDIANA_AFILADA, _, _,  M, _, _,  _, _, _ }));
    e[2].resultado = BLOCK_HILO_IXTLE;
    e[2].variantes.push_back(R({ P, P, P,  BLOCK_IXTLE_HOJA, _, _,  _, _, _ }));
    for (Entrada& x : e) completarEntrada(x, NombreItem::nombreDeItem, 20);

    Historial h;
    std::vector<int> vis;
    filtrar(e, h, normalizar("hácha"), vis);
    REQUIRE(vis.size() == 1);
    CHECK(vis[0] == 0);
    filtrar(e, h, normalizar("OBSIDIÁNA"), vis);
    REQUIRE(vis.size() == 1);
    CHECK(vis[0] == 1);
    // Por ingrediente: el palo esta en el hacha y en la daga, pero el nombre
    // de ninguna lo lleva.
    filtrar(e, h, normalizar("palo"), vis);
    CHECK(vis.size() == 2);
    filtrar(e, h, "", vis);
    CHECK(vis.size() == 3);
    filtrar(e, h, "ZZZZ", vis);
    CHECK(vis.empty());
}

TEST_CASE("Libro: lo ya crafteado va primero, y se guarda y se lee") {
    std::vector<Entrada> e(3);
    e[0].resultado = BLOCK_HACHA_PEDERNAL;
    e[1].resultado = BLOCK_DAGA_OBSIDIANA;
    e[2].resultado = BLOCK_HILO_IXTLE;
    Historial h;
    const uint32_t v0 = h.version;
    CHECK(h.marcar(BLOCK_HILO_IXTLE));
    CHECK_FALSE(h.marcar(BLOCK_HILO_IXTLE));   // la segunda vez no es nueva
    CHECK(h.version != v0);
    std::vector<int> vis;
    filtrar(e, h, "", vis);
    REQUIRE(vis.size() == 3);
    CHECK(vis[0] == 2);
    CHECK(vis[1] == 0);
    CHECK(vis[2] == 1);

    h.marcar(BLOCK_DAGA_OBSIDIANA);
    Historial otro;
    otro.leer(h.texto());
    CHECK(otro.esta(BLOCK_HILO_IXTLE));
    CHECK(otro.esta(BLOCK_DAGA_OBSIDIANA));
    CHECK_FALSE(otro.esta(BLOCK_HACHA_PEDERNAL));
    CHECK(otro.cuantas() == 2);
    CHECK_FALSE(otro.sucio);
    otro.leer("basura");
    CHECK(otro.cuantas() == 0);
}

TEST_CASE("Libro: el nombre se parte en renglones") {
    std::string r[RENGLONES];
    CHECK(partirEnRenglones("HACHA DE PEDERNAL AFILADO", 12, r, RENGLONES) == 3);
    CHECK(r[0] == "HACHA DE");
    CHECK(r[1] == "PEDERNAL");
    CHECK(r[2] == "AFILADO");
    CHECK(partirEnRenglones("PALO", 12, r, RENGLONES) == 1);
    CHECK(partirEnRenglones("UNO DOS TRES CUATRO CINCO SEIS", 7, r, 2) == 2);
    CHECK(r[1].size() <= 7);
    CHECK(r[1].substr(r[1].size() - 2) == "..");
}

TEST_CASE("Libro: rellenar la rejilla desde el inventario") {
    std::vector<InventorySlot> inv(9);
    inv[0].blockType = H; inv[0].count = 3;
    inv[4].blockType = F; inv[4].count = 1;
    inv[7].blockType = M; inv[7].count = 10;
    InventorySlot rej[9];
    const Rejilla espejada = R({ F, H, _,  _, M, _,  _, _, _ });
    REQUIRE(rellenarRejilla(inv, 9, rej, espejada));
    CHECK(rej[0].blockType == F);
    CHECK(rej[1].blockType == H);
    CHECK(rej[4].blockType == M);
    CHECK(rej[0].count == 1);
    CHECK(inv[0].count == 2);
    CHECK(inv[4].isEmpty());
    CHECK(inv[7].count == 9);
    // Con la rejilla ocupada no se toca nada.
    CHECK_FALSE(rellenarRejilla(inv, 9, rej, espejada));
    // Sin material, tampoco (y el inventario queda igual).
    InventorySlot vacia[9];
    CHECK_FALSE(rellenarRejilla(inv, 9, vacia, espejada));   // ya no hay pedernal
    CHECK(inv[0].count == 2);
    CHECK(vacia[1].isEmpty());
    // Lo infinito del creativo no se gasta.
    inv[4].blockType = F; inv[4].count = INFINITE_COUNT;
    REQUIRE(rellenarRejilla(inv, 9, vacia, espejada));
    CHECK(inv[4].count == INFINITE_COUNT);
}

TEST_CASE("Recetas: el hacha de pedernal nueva, tal cual las dos capturas del usuario") {
    // PEDIDO (2026-12-15): "has que el hacha sea ahora asi". Captura 1: la cabeza a la
    // derecha; captura 2: el espejo, la cabeza a la izquierda. Las dos dan el hacha.
    const std::vector<Receta> t = tablaDePrueba();
    const Rejilla derecha   = R({ _, H, F,  _, M, F,  _, M, _ });
    const Rejilla izquierda = R({ F, H, _,  F, M, _,  _, M, _ });
    const Receta* a = primeraQueCasa(t, derecha);
    const Receta* b = primeraQueCasa(t, izquierda);
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->res == BLOCK_HACHA_PEDERNAL);
    CHECK(b->res == BLOCK_HACHA_PEDERNAL);
    // La de antes (un solo pedernal y un solo palo) ya no hace el hacha.
    const Receta* vieja = primeraQueCasa(t, R({ _, H, F,  _, M, _,  _, _, _ }));
    CHECK((vieja == nullptr || vieja->res != BLOCK_HACHA_PEDERNAL));
}
