// ============================================================================
// EL CATALOGO DEL CREATIVO (CatalogoCreativo.h)
// ============================================================================
// PEDIDO: cinco secciones de 100, los metales en mini secciones del hidrogeno
// al elemento mas pesado y del natural al mas sintetico, y un buscador.

#include "doctest/doctest.h"

#include <cstdio>
#include <set>
#include <string>

#include "CatalogoCreativo.h"
#include "ui/NombreItem.h"

namespace {

// El catalogo como lo arma el juego: los de siempre mas la quimica.
Catalogo::Datos armar() {
    Catalogo::Datos d;
    for (int id = 1; id <= BLOCK_TYPE_MAX; ++id) {
        const BlockType bt = (BlockType)id;
        if (esNivelParcial(bt) || esNivelDeMaderaHuerfano(bt) || esHuecoDeMineralRetirado(bt)) continue;
        if (esBloqueRetirado(bt) || fueraDelCreativo(bt)) continue;
        d.poner(bt);
    }
    d.ponerQuimica();
    return d;
}

}  // namespace

TEST_CASE("Catalogo: cada cosa va a su seccion") {
    using namespace Catalogo;
    // 1, lo natural.
    CHECK(seccionDe(BLOCK_GRASS) == NATURAL);
    CHECK(seccionDe(BLOCK_STONE) == NATURAL);
    CHECK(seccionDe(BLOCK_SAND) == NATURAL);
    CHECK(seccionDe(BLOCK_PEDAZO_PEDERNAL) == NATURAL);
    CHECK(seccionDe(BLOCK_BASALTO) == NATURAL);
    // 2, construccion y lo que ayuda a construir.
    CHECK(seccionDe(BLOCK_PLANKS) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_BRICKS) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_HORNO) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_MESA_REFINERIA) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_HACHA_PIEDRA) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_PICO_HIERRO) == CONSTRUCCION);
    CHECK(seccionDe(BLOCK_MARTILLO_COBRE) == CONSTRUCCION);
    // 3, arboles y plantas.
    CHECK(seccionDe(BLOCK_WOOD_ENCINO) == VEGETACION);
    CHECK(seccionDe(BLOCK_LEAVES_OCOTE) == VEGETACION);
    CHECK(seccionDe(BLOCK_RAIZ_GRANDE) == VEGETACION);
    CHECK(seccionDe(BLOCK_FLOR_DALIA) == VEGETACION);
    CHECK(seccionDe(BLOCK_PENCA_AGAVE_AZUL) == VEGETACION);
    // 4, metales: los de siempre y toda la quimica.
    CHECK(seccionDe(BLOCK_RAW_COPPER) == METALES);
    CHECK(seccionDe(BLOCK_LINGOTE_ACERO) == METALES);
    CHECK(seccionDe(BLOCK_MINERAL_TITANIO) == METALES);
    CHECK(seccionDe(Quimica::deElemento(Quimica::E_H, Quimica::PURO)) == METALES);
    // 5, lo demas.
    CHECK(seccionDe(BLOCK_TAZON_PINO_AGUA) == VARIOS);
    CHECK(seccionDe(BLOCK_HUEVO_PECARI) == VARIOS);
    CHECK(seccionDe(BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI) == VARIOS);   // los del colibri, con el del pecari
    CHECK(seccionDe(BLOCK_HUEVO_COLIBRI_PICO_ANCHO) == VARIOS);
    CHECK(seccionDe(BLOCK_HUEVO_COLIBRI_BERILO) == VARIOS);
}

TEST_CASE("Catalogo: nada se pierde ni se repite entre secciones") {
    const Catalogo::Datos d = armar();
    std::set<int> vistos;
    size_t deSiempre = 0;
    for (int s = 0; s < Catalogo::N_SECCIONES; ++s) {
        if (s == Catalogo::METALES) { CHECK(d.seccion[s].empty()); continue; }
        CHECK_FALSE(d.seccion[s].empty());
        for (BlockType t : d.seccion[s]) {
            INFO("repetido: ", (int)t);
            CHECK(vistos.insert((int)t).second);
            ++deSiempre;
        }
    }
    MESSAGE("natural ", d.seccion[0].size(), ", construccion ", d.seccion[1].size(), ", vegetacion ",
            d.seccion[2].size(), ", varios ", d.seccion[4].size(), ", mini secciones ", d.minis.size(),
            ", en total ", d.total());
    CHECK(deSiempre > 100);

    // Toda la quimica numerada esta en alguna mini seccion.
    std::set<int> enMinis;
    for (const auto& m : d.minis) for (BlockType t : m.items) enMinis.insert((int)t);
    int faltan = 0, hay = 0;
    for (int q = Quimica::BASE; q < Quimica::FIN; ++q) {
        if (!Quimica::es((BlockType)q)) continue;
        ++hay;
        if (!enMinis.count(q)) {
            if (faltan < 5) MESSAGE("fuera del catalogo: ", q, " ", Quimica::nombre((BlockType)q));
            ++faltan;
        }
    }
    CHECK(hay > 30000);
    CHECK(faltan == 0);
    // Y los metales de siempre, en la de su elemento.
    CHECK(enMinis.count((int)BLOCK_RAW_COPPER) == 1);
    CHECK(enMinis.count((int)BLOCK_LINGOTE_HIERRO) == 1);
}

TEST_CASE("Catalogo: las mini secciones van del hidrogeno al mas pesado") {
    const Catalogo::Datos d = armar();
    REQUIRE(d.minis.size() > 10);
    CHECK(d.minis.front().elemento == Quimica::E_H);
    CHECK(Catalogo::tituloDeMini(d.minis.front()) == "H  HIDROGENO");
    // Por orden de la tabla (numero atomico), sin repetir; la ultima, las calculadas.
    for (size_t k = 1; k + 1 < d.minis.size(); ++k) CHECK(d.minis[k].elemento > d.minis[k - 1].elemento);
    CHECK(d.minis.back().elemento == -1);
    CHECK(d.minis[d.minis.size() - 2].elemento == Quimica::N_ELEMENTOS - 1);      // el uranio
    for (BlockType t : d.minis.back().items) CHECK(Quimica::Mol::enRango(t));
}

TEST_CASE("Catalogo: dentro de un elemento, del natural al mas sintetico") {
    using namespace Quimica;
    const Catalogo::Datos d = armar();
    const int cu = elementoDeSimbolo("Cu", 2);
    const Catalogo::Mini* cobre = nullptr;
    for (const auto& m : d.minis) if (m.elemento == cu) cobre = &m;
    REQUIRE(cobre != nullptr);
    auto puesto = [&](BlockType t) {
        for (size_t k = 0; k < cobre->items.size(); ++k) if (cobre->items[k] == t) return (int)k;
        return -1;
    };
    // Lo primero es una mena natural; despues los bloques de siempre, el
    // elemento, sus compuestos y, al final, las aleaciones.
    CHECK(queEs(cobre->items.front()).clase == NATURAL);
    const int pMena = puesto(BLOCK_RAW_COPPER), pPuro = puesto(deElemento(cu, PURO));
    const int cat = cationDeElemento(cu);
    const int pOxido = puesto(deCompuesto(cat, A_OXIDO, POLVO));
    const int zn = elementoDeSimbolo("Zn", 2);
    const int ia = aleanteDeElemento(cu), ib = aleanteDeElemento(zn);
    const BlockType laton = deAleacionDe(ia < ib ? ia : ib, ia < ib ? ib : ia, PURO);
    const int pLaton = puesto(laton);
    REQUIRE(pMena >= 0);
    REQUIRE(pPuro >= 0);
    REQUIRE(pOxido >= 0);
    REQUIRE(pLaton >= 0);
    CHECK(pMena < pPuro);
    CHECK(pPuro < pOxido);
    CHECK(pOxido < pLaton);
    // La aleacion de dos metales sale tambien en la del otro.
    bool enZinc = false;
    for (const auto& m : d.minis)
        if (m.elemento == zn) for (BlockType t : m.items) if (t == laton) enZinc = true;
    CHECK(enZinc);
}

TEST_CASE("Catalogo: el buscador encuentra por nombre y por lo asociado") {
    const Catalogo::Datos d = armar();
    Catalogo::Indice ix;
    Catalogo::indexar(d, ix, NombreItem::nombreDeItem);
    CHECK(ix.id.size() > 30000);

    CHECK(Catalogo::normal("  \xC3\xB3xido de Cobre ") == "OXIDO DE COBRE");
    CHECK(Catalogo::normal("pi\xC3\xB1" "a") == "PINA");
    CHECK(Catalogo::buscar(d, ix, "").empty());
    CHECK(Catalogo::buscar(d, ix, "zzzzqqq").empty());

    // Da igual mayusculas o minusculas.
    const auto a = Catalogo::buscar(d, ix, "cobre"), b = Catalogo::buscar(d, ix, "COBRE");
    REQUIRE_FALSE(a.empty());
    CHECK(a == b);
    // Lo que se llama asi va delante de lo que solo lo contiene.
    const char* primero = NombreItem::nombreDeItem(a.front());
    REQUIRE(primero != nullptr);
    CHECK(Catalogo::normal(primero).find("COBRE") == 0);
    // Lo asociado: el laton no lleva "cobre" en el nombre, pero es del cobre.
    bool laton = false;
    for (BlockType t : Catalogo::buscar(d, ix, "cobre", 100000)) if (t == BLOCK_LINGOTE_LATON) laton = true;
    CHECK(laton);
    // Por simbolo.
    CHECK_FALSE(Catalogo::buscar(d, ix, "Fe").empty());
    // Varias palabras, en cualquier orden.
    CHECK_FALSE(Catalogo::buscar(d, ix, "cobre oxido").empty());
    // Y los de siempre.
    bool horno = false;
    for (BlockType t : Catalogo::buscar(d, ix, "horno")) if (t == BLOCK_HORNO) horno = true;
    CHECK(horno);
    // Nunca devuelve mas del tope, ni repetidos.
    const auto muchos = Catalogo::buscar(d, ix, "de", 600);
    CHECK(muchos.size() <= 600);
    std::set<int> unicos;
    for (BlockType t : muchos) unicos.insert((int)t);
    CHECK(unicos.size() == muchos.size());
}

TEST_CASE("Catalogo: la de los elementos se llama ELEMENTOS, y VEGETAL tiene tres mini secciones") {
    using namespace Catalogo;
    CHECK(std::string(nombreCorto(METALES)) == "ELEMENTOS");
    const Datos d = armar();
    REQUIRE(d.minisDe(VEGETACION) != nullptr);
    CHECK(d.minisDe(NATURAL) == nullptr);
    CHECK(d.minisDe(METALES) == &d.minis);
    const std::vector<Mini>& v = *d.minisDe(VEGETACION);
    REQUIRE(v.size() == 3);
    // La original, tal cual.
    CHECK(tituloDeMini(v[0]) == "ARBOLES Y VEGETACION");
    CHECK(v[0].items == d.seccion[VEGETACION]);
    // Comida, de todo: de la vegetacion (tunas) y de fuera (tazones, el pecari).
    CHECK(tituloDeMini(v[1]) == "COMIDA");
    auto esta = [](const Mini& m, BlockType t) { for (BlockType x : m.items) if (x == t) return true; return false; };
    CHECK(esta(v[1], BLOCK_TUNA));
    CHECK(esta(v[1], BLOCK_TAZON_PINO_AGUA));
    CHECK(esta(v[1], BLOCK_TAZON_ENCINO_AGUAMIEL));
    CHECK(esta(v[1], BLOCK_CADAVER_PECARI));
    CHECK_FALSE(esta(v[1], BLOCK_TAZON_PINO));          // vacio no alimenta
    CHECK_FALSE(esta(v[1], BLOCK_STONE));
    // Organicos: el carbon, las moleculas organicas y las sales organicas.
    CHECK(tituloDeMini(v[2]) == "COMPUESTOS Y SUSTANCIAS ORGANICAS");
    CHECK(v[2].items.front() == BLOCK_COAL_ITEM);
    CHECK(v[2].items.size() > 1000);
    int moleculas = 0, sales = 0;
    for (BlockType t : v[2].items) {
        if (Quimica::Mol::enRango(t)) {
            ++moleculas;
            const int f = Quimica::Mol::familiaDe(t);
            CHECK((f == Quimica::Mol::ORGANICO || f == Quimica::Mol::ORGANICO2 || f == Quimica::Mol::SAL_ORGANICA ||
                   f == Quimica::Mol::POLIMERO));
        } else if (Quimica::enRango(t)) {
            ++sales;
            CHECK(esAnionOrganico(Quimica::queEs(t).b));
        }
    }
    CHECK(moleculas > 300);
    CHECK(sales > 300);
    const int cu = Quimica::cationDeElemento(Quimica::elementoDeSimbolo("Cu", 2));
    CHECK(esta(v[2], Quimica::deCompuesto(cu, Quimica::A_ACETATO, Quimica::POLVO)));
    CHECK_FALSE(esta(v[2], Quimica::deCompuesto(cu, Quimica::A_OXIDO, Quimica::POLVO)));

    // Se recorren con la rueda y con las flechas, cada pestana con la suya.
    Estado e;
    e.irA(VEGETACION);
    CHECK(&e.lista(d) == &v[0].items);
    CHECK(e.otraMini(d, +1));
    CHECK(&e.lista(d) == &v[1].items);
    CHECK(e.otraMini(d, +1));
    CHECK(&e.lista(d) == &v[2].items);
    CHECK_FALSE(e.otraMini(d, +1));
    e.irA(METALES);
    CHECK(e.miniAqui(d) == 0);                          // la de los elementos no se ha movido
    e.irA(VEGETACION);
    CHECK(e.miniAqui(d) == 2);
    // Y el buscador las encuentra.
    Indice ix;
    indexar(d, ix, NombreItem::nombreDeItem);
    bool hallada = false;
    const BlockType mol = v[2].items[1];
    const char* nm = NombreItem::nombreDeItem(mol);
    REQUIRE(nm != nullptr);
    for (BlockType t : buscar(d, ix, nm, 100000)) if (t == mol) hallada = true;
    CHECK(hallada);
}

TEST_CASE("Catalogo: el panel cabe a la izquierda del inventario y sus casillas se aciertan") {
    using namespace Catalogo;
    const Panel p = panel((1280.0f - 490.0f) / 2.0f);         // la ventana de 1280
    CHECK(p.x >= 0.0f);
    CHECK(p.x + p.ancho < (1280.0f - 490.0f) / 2.0f);         // no pisa el inventario
    CHECK(p.pieY + 20.0f < 720.0f);
    // La primera y la ultima casilla.
    CHECK(celdaEn(p, p.x + 2.0f, p.gridY + 2.0f) == 0);
    CHECK(celdaEn(p, p.x + 9 * p.paso + 2.0f, p.gridY + 9 * p.paso + 2.0f) == POR_PAGINA - 1);
    CHECK(celdaEn(p, p.x + p.lado + 1.5f, p.gridY + 2.0f) == -1);        // el hueco entre dos
    CHECK(celdaEn(p, p.x - 5.0f, p.gridY + 2.0f) == -1);
    CHECK(pestanaEn(p, p.x + 2.0f, p.tabY + 2.0f) == 0);
    CHECK(pestanaEn(p, p.x + p.ancho - 2.0f, p.tabY + 2.0f) == N_SECCIONES - 1);
    CHECK(enBuscador(p, p.x + 20.0f, p.buscaY + 5.0f));
    CHECK(flechaEn(p, p.x + 5.0f, p.cabY + 5.0f) == -1);
    CHECK(flechaEn(p, p.x + p.ancho - 5.0f, p.cabY + 5.0f) == 1);
    // En una ventana estrecha se encoge en vez de salirse.
    const Panel q = panel(200.0f);
    CHECK(q.x >= 0.0f);
    CHECK(q.lado < p.lado);
}

TEST_CASE("Catalogo: la rueda baja por la seccion y, en los metales, de mini en mini") {
    using namespace Catalogo;
    const Datos d = armar();
    Estado e;
    CHECK(topeDeScroll(100) == 0);
    CHECK(topeDeScroll(101) == 1);
    CHECK(topeDeScroll(250) == 15);

    // Una seccion normal no se sale de sus limites.
    e.irA(CONSTRUCCION);
    e.rueda(d, -2);
    CHECK(e.scroll == 0);
    for (int k = 0; k < 500; ++k) e.rueda(d, 2);
    CHECK(e.scroll == topeDeScroll(d.seccion[CONSTRUCCION].size()));

    // En los metales: al llegar al final de una mini, el siguiente toque pasa a la otra.
    e.irA(METALES);
    CHECK(e.mini == 0);
    int toques = 0;
    while (e.mini == 0 && toques < 10000) { e.rueda(d, 2); ++toques; }
    CHECK(e.mini == 1);
    CHECK(e.scroll == 0);
    // Y hacia arriba se vuelve, al final de la anterior.
    e.rueda(d, -2);
    CHECK(e.mini == 0);
    CHECK(e.scroll == topeDeScroll(d.minis[0].items.size()));
    // Antes de la primera no hay nada.
    e.scroll = 0;
    e.rueda(d, -2);
    CHECK(e.mini == 0);
    CHECK(e.scroll == 0);
    // Ni despues de la ultima.
    e.mini = (int)d.minis.size() - 1;
    e.scroll = 0;
    for (int k = 0; k < 5000; ++k) e.rueda(d, 2);
    CHECK(e.mini == (int)d.minis.size() - 1);
    CHECK(e.scroll == topeDeScroll(d.minis.back().items.size()));

    // Buscando, la rueda no cambia de mini seccion. (Cambiar de pestana no
    // mueve la mini: al volver a METALES se sigue donde se estaba.)
    e.irA(METALES);
    CHECK(e.mini == (int)d.minis.size() - 1);
    e.mini = 0;
    e.busca = "x";
    e.hallados.assign(250, BLOCK_STONE);
    for (int k = 0; k < 100; ++k) e.rueda(d, 2);
    CHECK(e.mini == 0);
    CHECK(e.scroll == 15);
    // Y cambiar de pestana deja de buscar.
    e.irA(VEGETACION);
    CHECK(e.busca.empty());
    CHECK(e.scroll == 0);
}
