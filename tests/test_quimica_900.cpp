// ============================================================================
// QUIMICA: EL TERCER REPARTO, LOS 900 DE LOS ELEMENTOS POBRES
// ============================================================================
// PEDIDO: "anade 900 objetos y bloques a todos los elementos que tienen muy
// pocos items y bloques" (generados en codigo, con quimica de verdad).
//
// MEDIDO antes (cada item y bloque en el que entra el elemento):
//   At, Po, Pa, Ac, Ra, Fr 5 | Ru 195 Rh 196 Os 199 Ir 233 Pd 242 Pt 248
//   Au 258 Te 286 | los demas, 464 o mas. 30.903 en total.
// Y despues (lo imprime "van a los que tenian menos"):
//   Po 80 Ra 63 Pa 54 Ac 51 Fr 46 At 31 | Ru 266 Rh 265 Os 253 Ir 302
//   Pd 330 Pt 340 Au 340 Te 382 | Rb 472 Pr 469 Er 469 Lu 469 Ho 468...
#include "doctest/doctest.h"

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "CatalogoCreativo.h"
#include "MateriaItem.h"
#include "Quimica.h"
#include "ui/NombreItem.h"

using namespace Quimica;

namespace {

constexpr int PRIMERO = BASE + INI_EXTRAS;      // 81534: el FIN de antes

// Los elementos en los que entra un ID (como se conto el MEDIDO).
Conj elementosDe(BlockType t) {
    Conj s;
    const Que q = queEs(t);
    switch (q.clase) {
        case ELEMENTO:  s.mete(q.a); break;
        case COMPUESTO: s = conjDeCompuesto(q); break;
        case ALEACION:  s.mete(metalDeAleacion(q.a)); s.mete(metalDeAleacion(q.b)); break;
        case PROPIA:    s = formulaDePropia(q.n).conj; break;
        case NATURAL:   s = formulaDeNatural(q.n).conj; break;
        case EXTRA:     s = formulaDeExtra(q.n).conj; break;
        default: break;
    }
    return s;
}
bool tiene(const Conj& s, int e) { return e < 64 ? ((s.lo >> e) & 1u) != 0 : ((s.hi >> (e - 64)) & 1u) != 0; }
int elementoDe(const char* simbolo) { return elementoDeSimbolo(simbolo, (int)std::string(simbolo).size()); }

std::string raiz() {
#ifdef RAIZ_PROYECTO
    return RAIZ_PROYECTO;
#else
    return ".";
#endif
}

}  // namespace

TEST_CASE("Quimica 900: son 900 justos, detras de todo y sin pisar a nadie") {
    CHECK(idsDeExtras() == 900);
    CHECK(N_IDS_EXTRAS == 900);
    CHECK(INI_EXTRAS == 41534);                 // el RANGO_TODO de antes: nada de antes se movio
    CHECK(PRIMERO == 81534);
    CHECK(FIN == PRIMERO + 900);
    CHECK(FIN == 82434);
    // Ni las celdas mixtas por abajo, ni los bloques compuestos (100000) ni las
    // moleculas calculadas por arriba.
    CHECK(BASE > BLOCK_MIXTO_FIN);
    CHECK(FIN < 100000);
    CHECK(!Mol::enRango((BlockType)(FIN - 1)));
    CHECK(!es((BlockType)FIN));
    CHECK(!enRango((BlockType)FIN));

    int n = 0, piezas = 0, polvos = 0, bloques = 0;
    for (int id = PRIMERO; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        CAPTURE(id);
        REQUIRE(es(t));
        const Que q = queEs(t);
        REQUIRE(q.clase == EXTRA);
        CHECK(q.n >= 0);
        CHECK(q.n < N_EXTRAS);
        CHECK(deExtra(q.n, q.forma) == t);      // ida y vuelta
        CHECK(q.a == formulaDeExtra(q.n).e[0]);
        if (q.forma == BLOQUE) { ++bloques; CHECK(esBloque(t)); }
        else { CHECK(esItem(t)); if (q.forma == POLVO) ++polvos; else ++piezas; }
        ++n;
    }
    CHECK(n == 900);
    MESSAGE("los 900: piezas " << piezas << ", polvos " << polvos << ", bloques " << bloques);
    CHECK(piezas == N_EXTRAS);                   // cada entrada tiene su pieza
    CHECK(piezas + polvos + bloques == 900);
    // Y ninguno de antes es de los nuevos.
    int viejos = 0;
    for (int id = BASE; id < PRIMERO; ++id) {
        const BlockType t = (BlockType)id;
        if (!es(t)) continue;
        ++viejos;
        if (queEs(t).clase == EXTRA) { CAPTURE(id); FAIL("un ID de antes es de los 900"); }
    }
    CHECK(viejos == 30903);                      // los que habia (MEDIDO)
    // Lo que no existe no es nada.
    CHECK(deExtra(-1, MINERAL) == BLOCK_AIR);
    CHECK(deExtra(N_EXTRAS, MINERAL) == BLOCK_AIR);
}

TEST_CASE("Quimica 900: lo de antes sigue en su sitio, con su nombre") {
    struct Fijo { int id; const char* nombre; };
    const Fijo F[] = {
        { 40000, "MINERAL DE HIDROGENO" },
        { 40111, "LINGOTE DE HIERRO" },
        { 40419, "BLOQUE DE URANIO" },
        { 41140, "OXIDO DE HIERRO" },
        { 49790, "LINGOTE DE BRONCE FOSFOROSO" },
        { 77934, "COBRE NATIVO" },
        { 79575, "OXIDO DE GADOLINIO Y ESTANO" },
    };
    for (const Fijo& f : F) {
        CAPTURE(f.id);
        REQUIRE(nombre((BlockType)f.id) != nullptr);
        CHECK(std::string(nombre((BlockType)f.id)) == f.nombre);
    }
    CHECK(deElemento(22, PURO) == (BlockType)40111);
    CHECK(deCompuesto(cationDeElemento(22), A_OXIDO, MINERAL) == (BlockType)41140);
    CHECK(dePropia(0, PURO) == (BlockType)49790);
    CHECK(deNatural(0, MINERAL) == (BlockType)77934);
    // El hueco de detras de los naturales sigue siendo hueco.
    CHECK(nombre((BlockType)(PRIMERO - 1)) == nullptr);
    CHECK(!es((BlockType)(PRIMERO - 1)));
    // Y los primeros de los nuevos son los que dice la tabla.
    CHECK(std::string(nombre((BlockType)PRIMERO)) == "CLORURO DE RADIO");
    CHECK(std::string(nombre((BlockType)(PRIMERO + 1))) == "POLVO DE CLORURO DE RADIO");
    CHECK(std::string(nombre((BlockType)(PRIMERO + 2))) == "BLOQUE DE CLORURO DE RADIO");
}

TEST_CASE("Quimica 900: nombre propio, dibujable y sin repetir con nada") {
    std::set<std::string> todos;
    for (int id = BASE; id < PRIMERO; ++id) { const char* s = nombre((BlockType)id); if (s) todos.insert(s); }
    std::set<std::string> nuevos;
    for (int id = PRIMERO; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        const char* nom = nombre(t);
        REQUIRE(nom != nullptr);
        const std::string s = nom;
        CAPTURE(s);
        CHECK(!s.empty());
        CHECK(s.size() <= 44);
        bool dibujable = true;
        for (char ch : s) if (!NombreItem::caracterDibujable(ch)) dibujable = false;
        CHECK(dibujable);
        CHECK(NombreItem::nombreDeItem(t) == s);
        CHECK(nuevos.insert(s).second);          // ninguno repetido entre los 900
        CHECK(todos.count(s) == 0);              // ni con los de antes
    }
    CHECK(nuevos.size() == 900);
    // Las formulas se leen enteras (ningun simbolo mal escrito).
    for (int k = 0; k < N_EXTRAS; ++k) {
        CAPTURE(extra(k).nombre);
        int espacios = 0;
        for (const char* p = extra(k).formula; *p; ++p) if (*p == ' ') ++espacios;
        CHECK(formulaDeExtra(k).n == espacios + 1);
        CHECK(extra(k).formas >= 1);
        CHECK(extra(k).formas <= 7);
        CHECK((extra(k).formas & X_PIEZA) != 0);
        // Una pieza que ya es polvo no lleva ademas "POLVO DE".
        if (extra(k).pieza == 'P') CHECK((extra(k).formas & X_POLVO) == 0);
    }
    CHECK(std::string(nombre(deExtra(0, BLOQUE))) == "BLOQUE DE CLORURO DE RADIO");
}

TEST_CASE("Quimica 900: cada uno tiene icono que existe, textura y forma de materia") {
    const std::string packs = raiz() + "/resourcepacks/";
    int faltan = 0;
    std::set<std::string> rutas;
    for (int id = PRIMERO; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        const Que q = queEs(t);
        const std::string ruta = rutaDeIcono(t);
        CAPTURE(nombre(t));
        CAPTURE(ruta);
        CHECK(ruta.find("Textures/") == 0);
        if (!std::filesystem::exists(packs + ruta)) ++faltan;
        CHECK(std::filesystem::exists(packs + ruta));
        CHECK(std::filesystem::exists(packs + "Textures/Blocks/" + texturaDeBloque(t)));
        rutas.insert(ruta);
        // El color es el de su tabla.
        const Color c = colorDe(t);
        CHECK(c.r == extra(q.n).r);
        CHECK(c.g == extra(q.n).g);
        CHECK(c.b == extra(q.n).b);
        // Los items tienen forma y fisica; los bloques, como los demas, no.
        if (q.forma == BLOQUE) CHECK(Materia::claseDe(t) == Materia::NINGUNA);
        else CHECK(Materia::tieneForma(t));
    }
    CHECK(faltan == 0);
    MESSAGE("iconos distintos entre los 900: " << rutas.size());
    CHECK(rutas.size() > 150);
    // La materia que pide la tabla.
    for (int k = 0; k < N_EXTRAS; ++k) {
        const BlockType t = deExtra(k, MINERAL);
        switch (extra(k).pieza) {
            case 'L': case 'A': CHECK(Materia::claseDe(t) == Materia::LINGOTE); break;
            case 'G': CHECK(Materia::claseDe(t) == Materia::PEPITA); break;
            case 'F': CHECK(Materia::claseDe(t) == Materia::FRASCO); break;
            case 'P': CHECK(Materia::claseDe(t) == Materia::POLVO); break;
            case 'R': CHECK(Materia::claseDe(t) == Materia::ROCA); break;
            default:  CHECK(Materia::claseDe(t) == Materia::SAL); break;
        }
        if (deExtra(k, POLVO) != BLOCK_AIR) CHECK(Materia::claseDe(deExtra(k, POLVO)) == Materia::POLVO);
    }
    // Los nombres de las formas.
    for (int k = 0; k < N_EXTRAS; ++k) {
        if (extra(k).pieza == 'A') CHECK(std::string(nombre(deExtra(k, MINERAL))).rfind("LINGOTE DE ", 0) == 0);
        const BlockType b = deExtra(k, BLOQUE);
        if (b == BLOCK_AIR) continue;
        const std::string s = nombre(b);
        CHECK(s.rfind(extraEsNatural(k) ? "MENA DE " : "BLOQUE DE ", 0) == 0);
    }
}

TEST_CASE("Quimica 900: van a los que tenian menos") {
    std::vector<int> antes((size_t)N_ELEMENTOS, 0), despues((size_t)N_ELEMENTOS, 0);
    for (int id = BASE; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        if (!es(t)) continue;
        const Conj s = elementosDe(t);
        for (int e = 0; e < N_ELEMENTOS; ++e)
            if (tiene(s, e)) { ++despues[(size_t)e]; if (id < PRIMERO) ++antes[(size_t)e]; }
    }
    // Los 14 mas pobres de antes (MEDIDO), con lo que tenian.
    struct Pobre { const char* sim; int tenia; int minimo; };
    const Pobre P[] = {
        { "At", 5, 25 }, { "Po", 5, 60 }, { "Pa", 5, 40 }, { "Ac", 5, 40 }, { "Ra", 5, 50 }, { "Fr", 5, 35 },
        { "Ru", 195, 50 }, { "Rh", 196, 50 }, { "Os", 199, 50 }, { "Ir", 233, 50 }, { "Pd", 242, 50 },
        { "Pt", 248, 50 }, { "Au", 258, 50 }, { "Te", 286, 50 },
    };
    for (const Pobre& p : P) {
        const int e = elementoDe(p.sim);
        REQUIRE(e >= 0);
        const std::string sim = p.sim;
        CAPTURE(sim);
        CHECK(antes[(size_t)e] == p.tenia);
        CHECK(despues[(size_t)e] - antes[(size_t)e] >= p.minimo);
        MESSAGE(sim << ": " << antes[(size_t)e] << " -> " << despues[(size_t)e]);
    }
    // Ninguno de los 14 se queda por debajo de lo que tenia el 15.o (464)... salvo
    // los radiactivos, que no tienen mas quimica de verdad que esa. Pero cada
    // uno de los seis pasa de 5 a mas de 30.
    for (const char* s : { "At", "Po", "Pa", "Ac", "Ra", "Fr" }) CHECK(despues[(size_t)elementoDe(s)] > 30);
    // Los 900 son de los pobres: el elemento principal de cada entrada esta
    // entre los 14 o entre los que tenian menos de 470.
    for (int k = 0; k < N_EXTRAS; ++k) {
        CAPTURE(extra(k).nombre);
        CHECK(antes[(size_t)formulaDeExtra(k).e[0]] < 470);
    }
    // Y a los demas no se les quito nada.
    for (int e = 0; e < N_ELEMENTOS; ++e) CHECK(despues[(size_t)e] >= antes[(size_t)e]);
}

TEST_CASE("Quimica 900: en el catalogo creativo, en la mini seccion de su elemento") {
    Catalogo::Datos d;
    d.ponerQuimica();
    std::vector<std::set<int>> deE((size_t)N_ELEMENTOS);
    for (const auto& m : d.minis)
        if (m.elemento >= 0) for (BlockType t : m.items) deE[(size_t)m.elemento].insert((int)t);
    int fuera = 0;
    for (int id = PRIMERO; id < FIN; ++id) {
        const Que q = queEs((BlockType)id);
        if (!deE[(size_t)q.a].count(id)) { if (fuera < 5) MESSAGE("fuera: " << nombre((BlockType)id)); ++fuera; }
    }
    CHECK(fuera == 0);
    CHECK(Catalogo::seccionDe((BlockType)PRIMERO) == Catalogo::METALES);
}

TEST_CASE("Quimica 900: el horno los reduce a su elemento, y no toca lo de antes") {
    const int ra = elementoDe("Ra"), pt = elementoDe("Pt");
    for (int id = PRIMERO; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        const Que q = queEs(t);
        CAPTURE(nombre(t));
        // Con carbon: su elemento principal, puro (cuatro si es un bloque).
        const Coccion c = coccion(t, BLOCK_COAL_ITEM);
        CHECK(c.sale == deElemento(q.a, PURO));
        CHECK(c.cuantas == (q.forma == BLOQUE ? 4 : 1));
        CHECK(coccion(BLOCK_COAL_ITEM, t).sale == c.sale);
        // Con piedra o con hojas, nada.
        CHECK(coccion(t, BLOCK_STONE).sale == BLOCK_AIR);
        CHECK(coccion(BLOCK_LEAVES, t).sale == BLOCK_AIR);
        // Consigo mismo: el elemento puro.
        CHECK(coccion(t, t).sale == deElemento(q.a, PURO));
    }
    // Dos del mismo elemento: el puro; de elementos distintos: nada, en cualquier orden.
    const BlockType cloruro = deExtra(0, MINERAL);           // cloruro de radio
    REQUIRE(queEs(cloruro).a == ra);
    CHECK(coccion(cloruro, deElemento(ra, POLVO)).sale == deElemento(ra, PURO));
    CHECK(coccion(deElemento(ra, POLVO), cloruro).sale == deElemento(ra, PURO));
    BlockType alambre = BLOCK_AIR;
    for (int k = 0; k < N_EXTRAS; ++k) if (std::string(extra(k).nombre) == "ALAMBRE DE PLATINO") alambre = deExtra(k, MINERAL);
    REQUIRE(alambre != BLOCK_AIR);
    CHECK(queEs(alambre).a == pt);
    CHECK(coccion(cloruro, alambre).sale == BLOCK_AIR);
    CHECK(coccion(alambre, cloruro).sale == BLOCK_AIR);
    CHECK(coccion(alambre, deElemento(pt, PURO)).sale == deElemento(pt, PURO));
    // Lo de antes sale igual que siempre.
    const int fe = cationDeElemento(22);
    CHECK(coccion(deCompuesto(fe, A_OXIDO, MINERAL), BLOCK_COAL_ITEM).sale == deElemento(22, PURO));
    CHECK(std::string(nombre(coccion(deElemento(25, PURO), deElemento(26, PURO)).sale)) == "LINGOTE DE LATON");
}
