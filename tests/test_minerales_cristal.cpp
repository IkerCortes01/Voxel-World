// ============================================================================
// LOS MINERALES: CRISTALES EN 3D AGARRADOS A LA ROCA
// ============================================================================
// PEDIDO: "anade el mineral de carbon, todos los minerales oxidados de hierro,
// pirita y solo esos [...] cristales en 3D incrustados a la piedra
// aleatoriamente, pero estudia como en la vida real aparecen los minerales, en
// que terrenos aparecen mas o menos y a que profundidad son comunes o raros".
// Y: "puedes romper cada cristal por separado y dependiendo de que tan pequeno
// o grande te dara diferente cantidad del mineral".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "BlockType.h"
#include "BloqueCompuesto.h"
#include "CristalesModelos.h"
#include "Horno.h"
#include "Minerales.h"
#include "ui/NombreItem.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>
#include <string>

using namespace Mineral;

namespace {
std::string raizMi() {
    for (const char* p : { "", "../", "../../", "../../../" }) {
        FuenteMotor::Flujo f{std::string(p)};
        if (f.good()) return p;
    }
    return "";
}
Terreno llano() { Terreno t; t.cuenca = true; return t; }
Terreno sierra() { Terreno t; t.sierra = true; return t; }
Terreno desierto() { Terreno t; t.arido = true; return t; }
Terreno ribera() { Terreno t; t.humedo = true; return t; }
// Cuantos salen de cada especie en muchas tiradas.
void censo(int hondura, const Terreno& t, int cuenta[N_ESPECIES], int& total) {
    for (int e = 0; e < (int)N_ESPECIES; ++e) cuenta[e] = 0;
    total = 0;
    for (int i = 0; i < 200000; ++i) {
        const uint16_t e = especieAqui(hondura, t, dado(i, hondura, i * 7, 1234u, 5u), POR_CARA);
        if (e < N_ESPECIES) { ++cuenta[e]; ++total; }
    }
}
}  // namespace

TEST_CASE("Minerales: son seis y solo esos; carbon, los cuatro oxidos de hierro y la pirita") {
    // Los seis primeros, en su sitio de siempre (el numero viaja en cada cristal guardado).
    CHECK((int)CARBON == 0);
    CHECK((int)PIRITA == 5);
    std::set<std::string> nombres;
    for (int e = 0; e <= (int)PIRITA; ++e) nombres.insert(nombreDe((uint16_t)e));
    CHECK(nombres == std::set<std::string>{ "CARBON", "HEMATITA", "MAGNETITA", "GOETHITA", "LIMONITA", "PIRITA" });
    // Cada uno da lo suyo.
    CHECK(itemDe(CARBON) == BLOCK_COAL_ITEM);
    CHECK(itemDe(HEMATITA) == BLOCK_PEDAZO_HEMATITE);
    CHECK(itemDe(MAGNETITA) == BLOCK_PEDAZO_MAGNETITA);
    CHECK(itemDe(GOETHITA) == BLOCK_PEDAZO_GOETHITA);
    CHECK(itemDe(LIMONITA) == BLOCK_PEDAZO_LIMONITA);
    CHECK(itemDe(PIRITA) == BLOCK_PIRITA);
    // Los dos items nuevos existen, con nombre y dentro del tope.
    CHECK((int)BLOCK_PIRITA <= BLOCK_TYPE_MAX);
    CHECK((int)BLOCK_PEDAZO_MAGNETITA <= BLOCK_TYPE_MAX);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PIRITA), "PIRITA") == 0);
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PEDAZO_MAGNETITA), "MAGNETITA") == 0);
    // Y la magnetita se funde en hierro, como los otros oxidos.
    CHECK(Horno::receta(Horno::recetaDe(BLOCK_PEDAZO_MAGNETITA, BLOCK_PEDAZO_MAGNETITA)).sale == BLOCK_LINGOTE_HIERRO);
    CHECK(Horno::receta(Horno::recetaDe(BLOCK_COAL_ITEM, BLOCK_PEDAZO_MAGNETITA)).sale == BLOCK_LINGOTE_HIERRO);
}

TEST_CASE("Minerales: un cristal guarda su especie, tamano, cara y variante, y es un bloque compuesto") {
    CHECK((int)Compuesto::FAM_CRISTAL_MINERAL == (int)Compuesto::FAM_COUNT - 1);   // al final: no mueve a nadie
    for (int e = 0; e < (int)N_ESPECIES; ++e)
        for (int t = 0; t < (int)N_TAMANOS; ++t)
            for (int a = 0; a < (int)N_AGARRES; ++a)
                for (int v = 0; v < 4; ++v) {
                    const BlockType b = crear((uint16_t)e, (uint16_t)t, (uint16_t)a, (uint16_t)v);
                    REQUIRE(esCristal(b));
                    CHECK(Compuesto::esCompuesto(b));
                    CHECK((int)b > BLOCK_TYPE_MAX);
                    CHECK(especieDe(b) == e);
                    CHECK(tamanoDe(b) == t);
                    CHECK(agarreDe(b) == a);
                    CHECK(varianteDe(b) == v);
                    CHECK(Compuesto::puedeDibujarse(b));
                    CHECK(std::strcmp(NombreItem::nombreDeItem(b), nombreDeCristal((uint16_t)e)) == 0);
                }
    CHECK_FALSE(esCristal(BLOCK_STONE));
    CHECK_FALSE(esCristal(BLOCK_AIR));
    CHECK_FALSE(esCristal(Compuesto::Flor::crear(0, 0, 0)));
}

TEST_CASE("Minerales: cada cristal por separado da segun su tamano, y cuesta mas el grande") {
    // PEDIDO: "haz que los minerales suelten dependiendo del tamano de sus
    // cristales la cantidad de items, desde 1-10".
    for (int q = 1; q <= 10; ++q) {
        const BlockType c = crearCon(PIRITA, q, PARED_XN, 2);
        CAPTURE(q);
        CHECK(cuantoDa(c) == q);                 // da justo lo que lleva escrito
        CHECK(especieDe(c) == PIRITA);
        CHECK(agarreDe(c) == PARED_XN);
        CHECK(varianteDe(c) == 2);
        if (q > 1) {
            const BlockType menor = crearCon(PIRITA, q - 1, PARED_XN, 2);
            // Y se ve: el que da mas es mas largo, mas ancho y cuesta mas picarlo.
            CHECK(largoDeCristal(c) > largoDeCristal(menor));
            CHECK(medioAnchoDeCristal(c) > medioAnchoDeCristal(menor));
            CHECK(dureza(c) > dureza(menor));
        }
        CHECK(largoDeCristal(c) >= 0.5f);
        CHECK(largoDeCristal(c) <= 1.0f);       // cabe en su casilla
        CHECK(medioAnchoDeCristal(c) >= 0.27f);
        CHECK(medioAnchoDeCristal(c) <= 0.5f);
    }
    // Fuera de rango se queda en el borde: nunca menos de 1 ni mas de 10.
    CHECK(cuantoDa(crearCon(CARBON, 0, SUELO, 0)) == 1);
    CHECK(cuantoDa(crearCon(CARBON, 99, SUELO, 0)) == 10);
    // Al generarse salen de los diez, la mayoria pequenos y pocos de diez.
    int veces[11] = { 0 };
    for (uint32_t i = 0; i < 40000; ++i) {
        const int q = cantidadAlAzar(revolver(i));
        REQUIRE(q >= 1);
        REQUIRE(q <= 10);
        ++veces[q];
    }
    for (int q = 1; q <= 10; ++q) CHECK(veces[q] > 0);
    CHECK(veces[1] > veces[5]);
    CHECK(veces[5] > veces[10]);
    // Los de antes (sin cantidad escrita) y los creados por tamano: 2, 5 y 8.
    CHECK(cuantoDa(PEQUENO) == 2);
    CHECK(cuantoDa(MEDIANO) == 5);
    CHECK(cuantoDa(GRANDE) == 8);
    CHECK(cuantoDa(crear(HEMATITA, GRANDE, SUELO, 0)) == 8);
    CHECK(tamanoDe(crearCon(HEMATITA, 2, SUELO, 0)) == PEQUENO);
    CHECK(tamanoDe(crearCon(HEMATITA, 5, SUELO, 0)) == MEDIANO);
    CHECK(tamanoDe(crearCon(HEMATITA, 9, SUELO, 0)) == GRANDE);
    for (int e = 0; e < (int)N_ESPECIES; ++e) {
        const BlockType ch = crear((uint16_t)e, PEQUENO, SUELO, 0), gr = crear((uint16_t)e, GRANDE, SUELO, 0);
        CHECK(cuantoDa(gr) > cuantoDa(ch));
        CHECK(dureza(gr) > dureza(ch));
        CHECK(dureza(ch) > 0.0f);
        // Y se ve antes de picar: el grande sobresale y abulta mas.
        CHECK(largoDe(GRANDE) > largoDe(MEDIANO));
        CHECK(largoDe(MEDIANO) > largoDe(PEQUENO));
        CHECK(medioAnchoDe(GRANDE) > medioAnchoDe(PEQUENO));
    }
}

TEST_CASE("Minerales: la caja queda pegada a su cara de roca y dentro de su casilla") {
    static const int D[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const auto& d : D) {
        // Un cristal en la casilla (d) vista desde la roca: su roca queda en -d.
        const uint16_t ag = agarreHacia(d[0], d[1], d[2]);
        int rx, ry, rz;
        rocaDe(ag, rx, ry, rz);
        CHECK(rx == -d[0]);
        CHECK(ry == -d[1]);
        CHECK(rz == -d[2]);
        for (int t = 0; t < (int)N_TAMANOS; ++t) {
            const BlockType b = crear(PIRITA, (uint16_t)t, ag, 1);
            const Caja c = cajaDe(b);
            CHECK(c.x0 >= 0.0f); CHECK(c.y0 >= 0.0f); CHECK(c.z0 >= 0.0f);
            CHECK(c.x1 <= 1.0f); CHECK(c.y1 <= 1.0f); CHECK(c.z1 <= 1.0f);
            CHECK(c.x1 > c.x0); CHECK(c.y1 > c.y0); CHECK(c.z1 > c.z0);
            // Toca la cara de la casilla que da a su roca.
            if (rx < 0) CHECK(c.x0 == 0.0f);
            if (rx > 0) CHECK(c.x1 == 1.0f);
            if (ry < 0) CHECK(c.y0 == 0.0f);
            if (ry > 0) CHECK(c.y1 == 1.0f);
            if (rz < 0) CHECK(c.z0 == 0.0f);
            if (rz > 0) CHECK(c.z1 == 1.0f);
            // Y el modelo entero cae dentro de esa caja, este como este girado.
            for (int v = 0; v < 4; ++v) {
                const BlockType g = crear(PIRITA, (uint16_t)t, ag, (uint16_t)v);
                for (float mx : { -0.5f, 0.5f })
                    for (float my : { 0.0f, 1.0f })
                        for (float mz : { -0.5f, 0.5f }) {
                            float x, y, z;
                            aLaCasilla(g, mx, my, mz, x, y, z);
                            CHECK(x >= c.x0 - 1e-4f); CHECK(x <= c.x1 + 1e-4f);
                            CHECK(y >= c.y0 - 1e-4f); CHECK(y <= c.y1 + 1e-4f);
                            CHECK(z >= c.z0 - 1e-4f); CHECK(z <= c.z1 + 1e-4f);
                        }
            }
        }
    }
}

TEST_CASE("Minerales: la profundidad manda, como en los yacimientos de verdad") {
    const Terreno t = llano();
    // A flor de tierra: solo lo que hace la intemperie. Ni carbon, ni pirita
    // (se oxida), ni magnetita (es de roca honda).
    CHECK(abundancia(LIMONITA, 0, t) > 0.0f);
    CHECK(abundancia(CARBON, 0, t) == 0.0f);
    CHECK(abundancia(PIRITA, 0, t) == 0.0f);
    CHECK(abundancia(PIRITA, 5, t) == 0.0f);
    CHECK(abundancia(MAGNETITA, 10, t) == 0.0f);
    // La limonita es la mas superficial; la goethita llega algo mas hondo; a
    // 40 bloques ya no queda ninguna de las dos.
    CHECK(abundancia(LIMONITA, 3, t) > abundancia(LIMONITA, 12, t));
    CHECK(abundancia(LIMONITA, 20, t) == 0.0f);
    CHECK(abundancia(GOETHITA, 20, t) > 0.0f);
    CHECK(abundancia(GOETHITA, 40, t) == 0.0f);
    // El carbon, somero a medio: comun a 20, raro a 60, nada a 90.
    CHECK(abundancia(CARBON, 20, t) > abundancia(CARBON, 60, t));
    CHECK(abundancia(CARBON, 60, t) > 0.0f);
    CHECK(abundancia(CARBON, 90, t) == 0.0f);
    // La hematita, de somera a media.
    CHECK(abundancia(HEMATITA, 25, t) > abundancia(HEMATITA, 70, t));
    // La magnetita y la pirita, cuanto mas hondo: rara a 30, comun a 60.
    CHECK(abundancia(MAGNETITA, 60, t) > abundancia(MAGNETITA, 30, t));
    CHECK(abundancia(PIRITA, 40, t) > abundancia(PIRITA, 15, t));
    CHECK(abundancia(MAGNETITA, 150, t) > 0.0f);
    // Nunca negativa.
    for (int e = 0; e < (int)N_ESPECIES; ++e)
        for (int h = -5; h < 200; ++h) CHECK(abundancia((uint16_t)e, h, t) >= 0.0f);
}

TEST_CASE("Minerales: el terreno manda; cada uno, donde se da") {
    // El carbon es de cuenca sedimentaria y de rio; en la sierra ignea casi no hay.
    CHECK(abundancia(CARBON, 20, llano()) > 3.0f * abundancia(CARBON, 20, sierra()));
    CHECK(abundancia(CARBON, 20, ribera()) > abundancia(CARBON, 20, desierto()));
    // La magnetita, al reves: de sierra y volcan.
    CHECK(abundancia(MAGNETITA, 60, sierra()) > 3.0f * abundancia(MAGNETITA, 60, llano()));
    // La hematita, de los climas aridos (las capas rojas).
    CHECK(abundancia(HEMATITA, 25, desierto()) > abundancia(HEMATITA, 25, ribera()));
    // La limonita y la goethita, de lo humedo; poca en el desierto.
    CHECK(abundancia(LIMONITA, 3, ribera()) > 3.0f * abundancia(LIMONITA, 3, desierto()));
    CHECK(abundancia(GOETHITA, 10, ribera()) > abundancia(GOETHITA, 10, desierto()));
    // La pirita, mas en los filones de la sierra.
    CHECK(abundancia(PIRITA, 40, sierra()) > abundancia(PIRITA, 40, desierto()));
}

TEST_CASE("Minerales: el reparto sale como dice la abundancia, y no se forra la roca") {
    int n[N_ESPECIES], total = 0;
    // Llanura, a 20 bloques: manda el carbon; ni magnetita ni limonita.
    censo(20, llano(), n, total);
    CHECK(total > 0);
    CHECK(total < 200000 / 8);                    // menos de una cara de cada ocho
    CHECK(n[CARBON] > n[HEMATITA]);
    CHECK(n[CARBON] > n[PIRITA]);
    CHECK(n[MAGNETITA] == 0);
    CHECK(n[LIMONITA] == 0);
    // Sierra, a 60: manda la magnetita con la pirita; el carbon, casi nada.
    censo(60, sierra(), n, total);
    CHECK(n[MAGNETITA] > n[CARBON]);
    CHECK(n[PIRITA] > n[CARBON]);
    CHECK(n[LIMONITA] == 0);
    CHECK(n[GOETHITA] == 0);
    // Ribera, a flor de tierra: limonita y goethita, y nada mas.
    censo(1, ribera(), n, total);
    CHECK(n[LIMONITA] > 0);
    CHECK(n[LIMONITA] > n[GOETHITA]);
    CHECK(n[CARBON] + n[PIRITA] + n[MAGNETITA] + n[HEMATITA] == 0);
    // Las bolsadas dentro de la roca viva son mucho mas raras que los cristales a la vista.
    CHECK(POR_BOLSADA < POR_CARA / 10.0f);
    // Y los tamanos: la mayoria pequenos, pocos grandes, de los tres.
    int tam[3] = { 0, 0, 0 };
    for (uint32_t i = 0; i < 30000; ++i) ++tam[tamanoAlAzar(revolver(i))];
    CHECK(tam[PEQUENO] > tam[MEDIANO]);
    CHECK(tam[MEDIANO] > tam[GRANDE]);
    CHECK(tam[GRANDE] > 0);
    // El mismo sitio da siempre lo mismo (se genera igual cada vez).
    CHECK(dado(10, 20, 30, 7u, 1u) == dado(10, 20, 30, 7u, 1u));
    CHECK(dado(10, 20, 30, 7u, 1u) != dado(11, 20, 30, 7u, 1u));
}

TEST_CASE("Minerales: cada especie tiene sus modelos 3D, ligeros y bien encajados") {
    // Cada especie tiene modelo (las nuevas comparten los seis, por su habito).
    for (int e = 0; e < (int)N_ESPECIES; ++e) {
        CHECK(modeloDe((uint16_t)e) >= 0);
        CHECK(modeloDe((uint16_t)e) < CristalModelo::ESPECIES);
    }
    for (int e = 0; e < CristalModelo::ESPECIES; ++e) {
        CAPTURE(e);
        CHECK(CristalModelo::variantesDe(e) >= 1);
        for (int v = 0; v < CristalModelo::variantesDe(e); ++v) {
            const CristalModelo::Modelo m = CristalModelo::modelo(e, v);
            REQUIRE(m.tris != nullptr);
            CHECK(m.n >= 8);
            CHECK(m.n <= 28);                     // se dibujan a miles: MUY pocas caras
            float y0 = 9.0f, y1 = -9.0f;
            for (int k = 0; k < m.n; ++k) {
                const CristalModelo::Tri& t = m.tris[k];
                for (int i = 0; i < 3; ++i) {
                    CHECK(t.p[i * 3] >= -0.501f);     CHECK(t.p[i * 3] <= 0.501f);
                    CHECK(t.p[i * 3 + 1] >= -0.001f); CHECK(t.p[i * 3 + 1] <= 1.001f);
                    CHECK(t.p[i * 3 + 2] >= -0.501f); CHECK(t.p[i * 3 + 2] <= 0.501f);
                    if (t.p[i * 3 + 1] < y0) y0 = t.p[i * 3 + 1];
                    if (t.p[i * 3 + 1] > y1) y1 = t.p[i * 3 + 1];
                }
                CHECK(t.r >= 0.0f); CHECK(t.r <= 1.0f);
                CHECK(t.g >= 0.0f); CHECK(t.g <= 1.0f);
                CHECK(t.b >= 0.0f); CHECK(t.b <= 1.0f);
            }
            CHECK(y0 < 0.05f);        // nace de la roca
            CHECK(y1 > 0.9f);         // y llena su alto
        }
        // Pedir de mas no se sale de la tabla.
        CHECK(CristalModelo::modelo(e, 99).tris != nullptr);
    }
}

TEST_CASE("Minerales: el juego los genera, los dibuja, los pica de uno en uno y los suelta con su roca") {
    FuenteMotor::Flujo f{raizMi()};
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    // Se generan con el terreno, segun la hondura y el sitio.
    CHECK(src.find("Mineral::especieAqui(hondura, terr, az, dens)") != std::string::npos);
    CHECK(src.find("Mineral::POR_BOLSADA * (float)Mineral::PUERTA_BOLSADA);") != std::string::npos);
    // La generacion no mira las seis caras de cada piedra: pasa por la puerta.
    CHECK(src.find("if (!miraCaras && !miraBolsada) continue;") != std::string::npos);
    CHECK(src.find("if (chunk->getBlock(x, y, z) != BLOCK_STONE) continue;") != std::string::npos);
    // Se dibujan con su modelo.
    CHECK(src.find("CristalModelo::modelo(mod, (int)Mineral::varianteDe(block))") != std::string::npos);
    // Se pican solos, sin tocar la piedra, y dan segun el tamano.
    CHECK(src.find("for (int i = 0; i < Mineral::cuantoDa(blockType); ++i)") != std::string::npos);
    // Y al quitar la roca caen los suyos.
    CHECK(src.find("g_rocaQuitada.push_back(Vec3i(x, y, z));") != std::string::npos);
    CHECK(src.find("actualizarCristales(g_gameState);") != std::string::npos);
    CHECK(src.find("if (cx + rx != p.x || cy + ry != p.y || cz + rz != p.z) continue;") != std::string::npos);
    // No frenan ni tapan la luz, y tienen su caja para apuntarles.
    CHECK(src.find("if (Mineral::esCristal(type)) return false;") != std::string::npos);
    CHECK(src.find("const Mineral::Caja cm = Mineral::cajaDe(type);") != std::string::npos);
    for (const char* img : { "Cristal de carbon.png", "Hematita.png", "Magnetita.png", "Siderita.png", "Limonita.png",
                             "Mineral de Pirita 3D.png", "Cristal.png" }) {
        std::ifstream t(raizMi() + "resourcepacks/Textures/Blocks/" + img, std::ios::binary);
        CAPTURE(img);
        CHECK(t.good());
    }
}

// PEDIDO: "haz que se puedan obtener los minerales con un pico de piedra,
// pedernal y hierro".
TEST_CASE("Minerales: se sacan con cualquier pico, y el de hierro es el mejor") {
    for (BlockType pico : { BLOCK_PICO_PIEDRA, BLOCK_PICO_PEDERNAL, BLOCK_PICO_COBRE, BLOCK_PICO_HIERRO }) {
        CAPTURE((int)pico);
        CHECK(esPico(pico));
        CHECK(esHerramientaGastable(pico));
        CHECK(vidaMaximaHerramienta(pico) > 0);
    }
    // De peor a mejor: piedra, pedernal, cobre, hierro.
    CHECK(vidaMaximaHerramienta(BLOCK_PICO_PEDERNAL) > vidaMaximaHerramienta(BLOCK_PICO_PIEDRA));
    CHECK(vidaMaximaHerramienta(BLOCK_PICO_COBRE) > vidaMaximaHerramienta(BLOCK_PICO_PEDERNAL));
    CHECK(vidaMaximaHerramienta(BLOCK_PICO_HIERRO) > vidaMaximaHerramienta(BLOCK_PICO_COBRE));
    CHECK(ritmoDeHerramienta(BLOCK_PICO_HIERRO) < ritmoDeHerramienta(BLOCK_PICO_COBRE));
    CHECK(ritmoDeHerramienta(BLOCK_PICO_COBRE) < ritmoDeHerramienta(BLOCK_PICO_PIEDRA));
    CHECK(desgasteHerramienta(BLOCK_PICO_HIERRO, BLOCK_STONE) == desgasteHerramienta(BLOCK_PICO_PIEDRA, BLOCK_STONE));
    CHECK(std::strcmp(NombreItem::nombreDeItem(BLOCK_PICO_HIERRO), "PICO DE HIERRO") == 0);
    // Sin pico cuesta bastante mas, pero se puede.
    CHECK(SIN_PICO > 2.0f);
    FuenteMotor::Flujo f{raizMi()};
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("return esPico(herramienta) ? Mineral::dureza(type) : Mineral::dureza(type) * Mineral::SIN_PICO;") != std::string::npos);
    CHECK(src.find("CraftingRecipe recipe(BLOCK_PICO_HIERRO, 1, false);") != std::string::npos);
    CHECK(src.find("recipe.pattern[0] = BLOCK_LINGOTE_HIERRO;") != std::string::npos);
    std::ifstream img(raizMi() + "resourcepacks/Textures/Items/Pico de Hierro.png", std::ios::binary);
    CHECK(img.good());
}
