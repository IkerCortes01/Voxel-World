// PEDIDO: "crea 5000 items y bloques [...] para cada metal y combinaciones de
// ellos [...] de todos los elementos excepto los nobles, los sinteticos" y
// "elementos de oxidos, yoduros, cloruros etc, todos los compuestos quimicos
// reales".
#include "doctest/doctest.h"

#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "Horno.h"
#include "Quimica.h"
#include "ui/NombreItem.h"

using namespace Quimica;

TEST_CASE("Quimica: son 5000 justos, con nombre propio y dibujable") {
    int n = 0, bloques = 0, elementos = 0, compuestos = 0, aleaciones = 0;
    std::set<std::string> nombres;
    for (int id = BASE; id < BASE + RANGO; ++id) {
        const BlockType t = (BlockType)id;
        if (!es(t)) {
            CHECK(nombre(t) == nullptr);
            continue;
        }
        ++n;
        const Que q = queEs(t);
        if (q.clase == ELEMENTO) ++elementos;
        if (q.clase == COMPUESTO) ++compuestos;
        if (q.clase == ALEACION) ++aleaciones;
        if (esBloque(t)) ++bloques;
        const char* nom = nombre(t);
        REQUIRE(nom != nullptr);
        CHECK(NombreItem::nombreDeItem(t) == nom);
        const std::string s = nom;
        CHECK(!s.empty());
        CHECK(s.size() <= 44);
        for (char ch : s) {
            CAPTURE(s);
            CHECK(NombreItem::caracterDibujable(ch));       // la fuente del juego lo sabe pintar
        }
        nombres.insert(s);
    }
    CHECK(n == 5000);
    CHECK((int)nombres.size() == 5000);          // ninguno repetido
    CHECK(elementos == 84 * 5);
    CHECK(compuestos == COMPUESTOS_VALIDOS * 3);
    CHECK(aleaciones == N_ALEACIONES * 2);
    CHECK(bloques == 84 + COMPUESTOS_VALIDOS + N_ALEACIONES);
}

TEST_CASE("Quimica: ni gases nobles ni sinteticos, y los 84 naturales") {
    std::set<std::string> sim;
    for (int e = 0; e < N_ELEMENTOS; ++e) sim.insert(elemento(e).simbolo);
    CHECK((int)sim.size() == 84);
    for (const char* fuera : { "He", "Ne", "Ar", "Kr", "Xe", "Rn", "Tc", "Pm", "Np", "Pu", "Am" })
        CHECK(sim.count(fuera) == 0);
    for (const char* dentro : { "H", "Fe", "Cu", "Au", "U", "Th", "I", "Cl", "O" }) CHECK(sim.count(dentro) == 1);
    // Los indices con nombre apuntan a quien dicen.
    CHECK(std::string(elemento(E_O).simbolo) == "O");
    CHECK(std::string(elemento(E_S).simbolo) == "S");
    CHECK(std::string(elemento(E_CL).simbolo) == "Cl");
    CHECK(std::string(elemento(E_I).simbolo) == "I");
    CHECK(std::string(elemento(E_HG).simbolo) == "Hg");
    CHECK(std::string(elemento(E_TE).simbolo) == "Te");
    // Los cationes y los metales de aleacion son metales o metaloides, sin repetir.
    std::set<int> cat, met;
    for (int i = 0; i < N_CATIONES; ++i) { cat.insert(cation(i)); CHECK(elemento(cation(i)).tipo <= METALOIDE); }
    for (int i = 0; i < N_METALES_ALEACION; ++i) { met.insert(metalDeAleacion(i)); CHECK(elemento(metalDeAleacion(i)).tipo <= METALOIDE); }
    CHECK((int)cat.size() == N_CATIONES);
    CHECK((int)met.size() == N_METALES_ALEACION);
}

TEST_CASE("Quimica: ida y vuelta, y los nombres que se esperan") {
    const int fe = cationDeElemento(22), au = cationDeElemento(71), na = cationDeElemento(8);
    REQUIRE(fe >= 0);
    CHECK(std::string(nombre(deCompuesto(fe, A_OXIDO, MINERAL))) == "OXIDO DE HIERRO");
    CHECK(std::string(nombre(deCompuesto(na, A_CLORURO, POLVO))) == "POLVO DE CLORURO DE SODIO");
    CHECK(std::string(nombre(deCompuesto(fe, A_YODURO, BLOQUE))) == "BLOQUE DE YODURO DE HIERRO");
    CHECK(std::string(nombre(deElemento(71, PURO))) == "LINGOTE DE ORO");
    CHECK(std::string(nombre(deElemento(E_O, PURO))) == "FRASCO DE OXIGENO");
    CHECK(std::string(nombre(deElemento(E_S, POLVO))) == "POLVO DE AZUFRE");
    // El carbonato de oro no existe: es un hueco, no un item.
    CHECK(deCompuesto(au, A_CARBONATO, MINERAL) == BLOCK_AIR);
    CHECK(deCompuesto(au, A_CLORURO, MINERAL) != BLOCK_AIR);
    // Cobre + zinc = laton.
    const int k = aleacionDePareja(metalDeAleacionDeElemento(25), metalDeAleacionDeElemento(26));
    REQUIRE(k >= 0);
    CHECK(std::string(nombre(deAleacion(k, PURO))) == "LINGOTE DE LATON");
    CHECK(std::string(nombre(deAleacion(k, BLOQUE))) == "BLOQUE DE LATON");
    for (int a = 0; a < N_ALEACIONES; ++a) {
        int i, j;
        parejaDe(a, i, j);
        CHECK(i < j);
        CHECK(aleacionDePareja(i, j) == a);
        CHECK(aleacionDePareja(j, i) == a);
    }
    // No pisa a nadie.
    CHECK(BASE > BLOCK_MIXTO_FIN);
    CHECK(FIN < 100000);
    CHECK(!es(BLOCK_STONE));
    CHECK(!es((BlockType)100000));
    CHECK(esBloque(deElemento(22, BLOQUE)));
    CHECK(esItem(deElemento(22, MINERAL)));
}

TEST_CASE("Quimica: el horno funde, alea y combina") {
    const int fe = cationDeElemento(22);
    const BlockType oxido = deCompuesto(fe, A_OXIDO, MINERAL);
    // Dos minerales iguales, o uno con carbon: el metal.
    CHECK(coccion(oxido, oxido).sale == deElemento(22, PURO));
    CHECK(coccion(oxido, BLOCK_COAL_ITEM).sale == deElemento(22, PURO));
    CHECK(coccion(BLOCK_COAL_ITEM, oxido).sale == deElemento(22, PURO));
    // Dos bloques dan cuatro.
    const BlockType bloque = deCompuesto(fe, A_OXIDO, BLOQUE);
    CHECK(coccion(bloque, bloque).cuantas == 4);
    // Dos metales: su aleacion.
    const Coccion laton = coccion(deElemento(25, PURO), deElemento(26, PURO));
    CHECK(std::string(nombre(laton.sale)) == "LINGOTE DE LATON");
    // Metal con no metal: su compuesto.
    CHECK(coccion(deElemento(22, PURO), deElemento(E_S, PURO)).sale == deCompuesto(fe, A_SULFURO, MINERAL));
    CHECK(coccion(deElemento(E_CL, PURO), deElemento(22, PURO)).sale == deCompuesto(fe, A_CLORURO, MINERAL));
    // Lo que no combina, no sale.
    CHECK(coccion(deElemento(E_O, PURO), deElemento(E_S, PURO)).sale == BLOCK_AIR);
    CHECK(coccion(BLOCK_STONE, BLOCK_DIRT).sale == BLOCK_AIR);
    CHECK(coccion(oxido, BLOCK_DIRT).sale == BLOCK_AIR);
    // Y el horno de verdad lo encuentra y sabe que sale.
    const int r = Horno::recetaDe(oxido, oxido);
    REQUIRE(r >= Horno::NUM_RECETAS);
    CHECK(Horno::receta(r).sale == deElemento(22, PURO));
    CHECK(Horno::receta(r).cuantas == 1);
    CHECK(Horno::receta(r).calor == Horno::CALOR_ALTO);
    CHECK(Horno::esIngrediente(oxido));
    // Las recetas de siempre siguen igual.
    CHECK(Horno::recetaDe(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER) >= 0);
    CHECK(Horno::recetaDe(BLOCK_RAW_COPPER, BLOCK_RAW_COPPER) < Horno::NUM_RECETAS);
}

TEST_CASE("Quimica: las menas de la roca son bloques de minerales de verdad") {
    int puestas = 0, raras = 0, naturales = 0;
    for (uint32_t i = 0; i < 400000u; ++i) {
        const uint32_t az = i * 2654435761u ^ (i >> 7);
        const BlockType m = menaAqui(60, az);
        if (m == BLOCK_AIR) continue;
        ++puestas;
        REQUIRE(esBloque(m));
        const Que q = queEs(m);
        CHECK((q.clase == COMPUESTO || q.clase == NATURAL));
        if (q.clase == NATURAL) ++naturales;
        else CHECK(anion(q.b).mena);
        const int metal = q.clase == NATURAL ? q.a : cation(q.a);
        if (elemento(metal).abundancia <= 1) ++raras;
        // Cerca de la superficie no salen los raros.
        const BlockType arriba = menaAqui(5, az);
        if (arriba != BLOCK_AIR) {
            const Que qa = queEs(arriba);
            CHECK(elemento(qa.clase == NATURAL ? qa.a : cation(qa.a)).abundancia >= 3);
        }
    }
    CHECK(puestas > 1000);
    CHECK(puestas < 60000);
    CHECK(raras > 0);
    CHECK(naturales > 500);
}

// PEDIDO: "haz que se creen 100,000 combinaciones con metales, piedras,
// pedernal, hojas etc y metales entre metales".
TEST_CASE("Quimica: el horno tiene mas de 100.000 combinaciones, y cada una da algo de verdad") {
    const int fe = cationDeElemento(22), cu = cationDeElemento(25), k = cationDeElemento(15);
    // Dos cosas del mismo metal: el metal.
    CHECK(coccion(deCompuesto(fe, A_CLORURO, MINERAL), deCompuesto(fe, A_YODURO, POLVO)).sale == deElemento(22, PURO));
    CHECK(coccion(deElemento(22, POLVO), deElemento(22, PEPITA)).sale == deElemento(22, PURO));
    // Metales entre metales, en la forma que sea.
    CHECK(std::string(nombre(coccion(deElemento(25, MINERAL), deElemento(26, POLVO)).sale)) == "LINGOTE DE LATON");
    CHECK(std::string(nombre(coccion(deElemento(26, PEPITA), deElemento(25, BLOQUE)).sale)) == "LINGOTE DE LATON");
    // Con piedra y pedernal (silice): el silicato.
    CHECK(coccion(deElemento(22, PURO), BLOCK_STONE).sale == deCompuesto(fe, A_SILICATO, MINERAL));
    CHECK(coccion(BLOCK_PEDAZO_PEDERNAL, deCompuesto(fe, A_OXIDO, MINERAL)).sale == deCompuesto(fe, A_SILICATO, MINERAL));
    CHECK(coccion(BLOCK_GRAVEL, deElemento(25, POLVO)).sale == deCompuesto(cu, A_SILICATO, MINERAL));
    // Con hojas, troncos y tablones (carbono vegetal): carburo del metal, carbonato del oxido.
    CHECK(coccion(deElemento(22, PURO), BLOCK_LEAVES).sale == deCompuesto(fe, A_CARBURO, MINERAL));
    CHECK(coccion(BLOCK_PLANKS, deCompuesto(fe, A_OXIDO, POLVO)).sale == deCompuesto(fe, A_CARBONATO, MINERAL));
    CHECK(coccion(BLOCK_WOOD, deCompuesto(cu, A_OXIDO, MINERAL)).sale == deCompuesto(cu, A_CARBONATO, MINERAL));
    // Las sales del oxido.
    CHECK(coccion(deCompuesto(cu, A_OXIDO, MINERAL), deElemento(E_S, PURO)).sale == deCompuesto(cu, A_SULFATO, MINERAL));
    CHECK(coccion(deElemento(E_N, PURO), deCompuesto(k, A_OXIDO, MINERAL)).sale == deCompuesto(k, A_NITRATO, MINERAL));
    // El mas reactivo desplaza al menos (y no al reves).
    CHECK(reactividad(15) < reactividad(22));
    CHECK(reactividad(22) < reactividad(25));
    CHECK(reactividad(25) < reactividad(71));
    CHECK(coccion(deElemento(15, PURO), deCompuesto(cu, A_CLORURO, MINERAL)).sale == deCompuesto(k, A_CLORURO, MINERAL));
    CHECK(coccion(deElemento(22, POLVO), deCompuesto(cu, A_SULFATO, MINERAL)).sale == deCompuesto(fe, A_SULFATO, MINERAL));
    CHECK(coccion(deElemento(25, PURO), deCompuesto(k, A_CLORURO, MINERAL)).sale == BLOCK_AIR);
    // La caliza hace de fundente.
    CHECK(coccion(BLOCK_LIMESTONE, deCompuesto(fe, A_SULFURO, MINERAL)).sale == deElemento(22, PURO));
    // Una aleacion con otro metal cualquiera no da nada, ni un puro consigo mismo.
    CHECK(coccion(deAleacion(0, PURO), deElemento(71, MINERAL)).sale == BLOCK_AIR);
    CHECK(coccion(deElemento(22, PURO), deElemento(22, PURO)).sale == BLOCK_AIR);

    // El recuento: todas las parejas de todo lo que hay.
    std::vector<BlockType> cosas;
    for (int id = 1; id <= (int)BLOCK_TYPE_MAX; ++id)
        if (esFuente((BlockType)id)) cosas.push_back((BlockType)id);
    const size_t delMundo = cosas.size();
    CHECK(delMundo >= 20);                       // piedras, pedernal, hojas, troncos, tablones...
    for (int id = BASE; id < FIN; ++id)
        if (es((BlockType)id)) cosas.push_back((BlockType)id);
    long long total = 0, conElMundo = 0, aleaciones = 0;
    std::set<int> salidas;
    for (size_t i = 0; i < cosas.size(); ++i)
        for (size_t j = i; j < cosas.size(); ++j) {
            const Coccion c = coccion(cosas[i], cosas[j]);
            if (c.sale == BLOCK_AIR) continue;
            ++total;
            if (i < delMundo) ++conElMundo;
            if (queEs(c.sale).clase == ALEACION) ++aleaciones;
            salidas.insert((int)c.sale);
            // Lo que sale existe, es de la quimica y da de 1 a 4.
            if (!es(c.sale) || c.cuantas < 1 || c.cuantas > 4) {
                CAPTURE((int)cosas[i]); CAPTURE((int)cosas[j]);
                REQUIRE(es(c.sale));
                REQUIRE(c.cuantas >= 1);
                REQUIRE(c.cuantas <= 4);
            }
            // Da igual el orden en que se pongan.
            if (coccion(cosas[j], cosas[i]).sale != c.sale) {
                CAPTURE((int)cosas[i]); CAPTURE((int)cosas[j]);
                REQUIRE(coccion(cosas[j], cosas[i]).sale == c.sale);
            }
        }
    MESSAGE("combinaciones: " << total << " (con cosas del mundo " << conElMundo << ", que dan aleacion "
            << aleaciones << ", salidas distintas " << salidas.size() << ")");
    CHECK(total >= 100000);
    CHECK(conElMundo >= 5000);
    CHECK(aleaciones >= 10000);
    CHECK(salidas.size() >= 1500);
}

// La lista para tools/preparar_quimica.py (que hace los iconos): se escribe
// solo si se pide, con VOXEL_QUIMICA_TSV=<archivo>.
TEST_CASE("Quimica: la lista para el generador de iconos") {
    const char* ruta = std::getenv("VOXEL_QUIMICA_TSV");
    if (!ruta || !*ruta) return;
    std::ofstream f(ruta);
    REQUIRE(f.good());
    for (int id = BASE; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        if (!es(t)) continue;
        const Que q = queEs(t);
        const Color c = colorDe(t);
        int ea = 0, eb = -1, tipo = 0;
        if (q.clase == NATURAL) { ea = q.a; eb = q.n; tipo = elemento(q.a).tipo; }
        if (q.clase == PROPIA) { ea = formulaDePropia(q.n).e[0]; eb = formulaDePropia(q.n).e[1]; }
        if (q.clase == ELEMENTO) { ea = q.a; tipo = elemento(q.a).tipo; }
        if (q.clase == COMPUESTO) { ea = cation(q.a); eb = q.b; tipo = elemento(ea).tipo; }
        if (q.clase == ALEACION) { ea = metalDeAleacion(q.a); eb = metalDeAleacion(q.b); }
        const Elemento& e = elemento(ea);
        f << (id - BASE) << '\t' << (int)q.clase << '\t' << (int)q.forma << '\t' << (int)c.r << '\t' << (int)c.g << '\t'
          << (int)c.b << '\t' << e.simbolo << '\t' << (int)e.r << '\t' << (int)e.g << '\t' << (int)e.b << '\t' << tipo
          << '\t' << eb << '\t' << texturaDeBloque(t) << '\t' << nombre(t) << '\t' << (q.hidrato ? 1 : 0) << '\n';
    }
}

// PEDIDO: la lista de 150 cosas del cobre (aleaciones, compuestos y minerales
// naturales) "con chatgpt crea todos estos items y sus combinaciones y
// funciones de todos".
TEST_CASE("Quimica 2: el segundo reparto tiene nombre propio, sin repetir, y cabe") {
    std::set<std::string> nombres;
    int n = 0, propias = 0, naturales = 0, hidratos = 0, estados = 0, aleaciones = 0, compuestos = 0;
    for (int id = BASE; id < FIN; ++id) {
        const BlockType t = (BlockType)id;
        if (!es(t)) { CHECK(nombre(t) == nullptr); continue; }
        const char* nom = nombre(t);
        REQUIRE(nom != nullptr);
        const std::string s = nom;
        CAPTURE(s);
        CHECK(!s.empty());
        CHECK(s.size() <= 44);
        for (char ch : s) CHECK(NombreItem::caracterDibujable(ch));
        CHECK(nombres.insert(s).second);            // ninguno repetido, tampoco con los 5000
        if (id < BASE + RANGO) continue;
        ++n;
        const Que q = queEs(t);
        if (q.clase == PROPIA) ++propias;
        if (q.clase == NATURAL) ++naturales;
        if (q.clase == ALEACION) ++aleaciones;
        if (q.clase == COMPUESTO) { if (q.hidrato) ++hidratos; else if (q.estado) ++estados; else ++compuestos; }
    }
    MESSAGE("segundo reparto: " << n << " (aleaciones de dos " << aleaciones << ", de varios " << propias
            << ", compuestos " << compuestos << ", otro estado " << estados << ", hidratos " << hidratos
            << ", naturales " << naturales << ")");
    CHECK(n >= 15000);
    CHECK(propias == numPropias() * 2);
    CHECK(naturales == numNaturales() * 3);
    CHECK(numNaturales() >= 370);
    CHECK(numPropias() >= 80);
    CHECK(aleaciones == (N_PAREJAS2 - N_ALEACIONES) * 2);
    CHECK(FIN < 100000);
    // Todas las formulas se leen enteras (ningun simbolo mal escrito).
    for (int k = 0; k < numNaturales(); ++k) {
        CAPTURE(natural(k).nombre);
        int espacios = 0;
        for (const char* p = natural(k).formula; *p; ++p) if (*p == ' ') ++espacios;
        CHECK(formulaDeNatural(k).n == espacios + 1);
        CHECK(deNatural(k, MINERAL) != BLOCK_AIR);
        CHECK(queEs(deNatural(k, BLOQUE)).n == k);
    }
    for (int k = 0; k < numPropias(); ++k) {
        CAPTURE(propia(k).nombre);
        int espacios = 0;
        for (const char* p = propia(k).formula; *p; ++p) if (*p == ' ') ++espacios;
        CHECK(formulaDePropia(k).n == espacios + 1);
        CHECK(formulaDePropia(k).n >= 3);
        for (int j = 0; j < formulaDePropia(k).n; ++j) CHECK(aleanteDeElemento(formulaDePropia(k).e[j]) >= 0);
    }
}

TEST_CASE("Quimica 2: la lista del cobre esta, con sus nombres") {
    const int cu = cationDeElemento(25);
    auto nom = [](BlockType t) { const char* s = nombre(t); return std::string(s ? s : ""); };
    auto hay = [](const char* buscado) {
        for (int id = BASE; id < FIN; ++id) { const char* s = nombre((BlockType)id); if (s && std::string(s) == buscado) return true; }
        return false;
    };
    // 1-38: las parejas.
    CHECK(nom(deAleacionDe(aleanteDeElemento(25), aleanteDeElemento(44), PURO)) == "LINGOTE DE BRONCE");
    CHECK(nom(deAleacionDe(aleanteDeElemento(25), aleanteDeElemento(12), PURO)) == "LINGOTE DE COBRE FOSFORADO");
    CHECK(nom(deAleacionDe(aleanteDeElemento(25), aleanteDeElemento(38), PURO)) == "ALEACION COBRE-RUTENIO");
    CHECK(nom(deAleacionDe(aleanteDeElemento(68), aleanteDeElemento(25), BLOQUE)) == "BLOQUE DE ALEACION COBRE-OSMIO");
    for (int e : { 44, 26, 24, 10, 11, 2, 20, 35, 41, 71, 22, 21, 23, 74, 12, 18, 9, 42, 45, 75, 40, 70, 27, 43, 28, 29,
                   1, 17, 19, 37, 66, 36, 65, 64, 38, 39, 69, 68 }) {
        CAPTURE(e);
        CHECK(es(deAleacionDe(aleanteDeElemento(25), aleanteDeElemento(e), PURO)));
    }
    // 39-50: las de varios.
    for (const char* s : { "LINGOTE DE BRONCE FOSFOROSO", "LINGOTE DE ALPACA", "LINGOTE DE BRONCE DE ALUMINIO AL NIQUEL",
                           "LINGOTE DE LATON AL ESTANO", "LINGOTE DE CUPRONIQUEL AL HIERRO", "LINGOTE DE COBRE-NIQUEL-SILICIO",
                           "BLOQUE DE ALEACION DE MEMORIA CU-ZN-AL-NI" }) { CAPTURE(s); CHECK(hay(s)); }
    // 51-100: los compuestos.
    CHECK(nom(deCompuesto(cu, A_OXIDO, MINERAL)) == "OXIDO DE COBRE");
    CHECK(nom(deEstado2(cu, A_OXIDO, MINERAL)) == "OXIDO DE COBRE I");
    CHECK(nom(deEstado2(cu, A_CLORURO, POLVO)) == "POLVO DE CLORURO DE COBRE I");
    CHECK(nom(deHidrato(cu, A_SULFATO)) == "SULFATO DE COBRE HIDRATADO");
    CHECK(nom(deHidrato(cu, A_NITRATO)) == "NITRATO DE COBRE HIDRATADO");
    for (int an : { A_FOSFURO, A_ARSENIURO, A_ANTIMONIURO, A_ACETATO, A_OXALATO, A_CIANURO, A_TIOCIANATO, A_PERCLORATO,
                    A_CLORATO, A_BROMATO, A_YODATO, A_MOLIBDATO, A_TUNGSTATO, A_SELENIATO, A_SELENITO, A_PIROFOSFATO,
                    A_METABORATO }) {
        CAPTURE(an);
        CHECK(es(deCompuesto(cu, an, MINERAL)));
        CHECK(esBloque(deCompuesto(cu, an, BLOQUE)));
        CHECK(queEs(deCompuesto(cu, an, POLVO)).b == an);
    }
    CHECK(nom(deCompuesto(cu, A_TIOCIANATO, MINERAL)) == "TIOCIANATO DE COBRE");
    // El oro no da acetato, pero si cianuro.
    const int au = cationDeElemento(71);
    CHECK(deCompuesto(au, A_ACETATO, MINERAL) == BLOCK_AIR);
    CHECK(deCompuesto(au, A_CIANURO, MINERAL) != BLOCK_AIR);
    // 101-150: los minerales.
    for (const char* s : { "COBRE NATIVO", "CUPRITA", "TENORITA", "CALCOPIRITA", "BORNITA", "CALCOCITA", "COVELINA",
                           "DIGENITA", "DJURLEITA", "ANILITA", "ENARGITA", "LUZONITA", "TENNANTITA", "TETRAEDRITA",
                           "BOURNONITA", "ESTANNITA", "KESTERITA", "CUBANITA", "VALLERIITA", "MALAQUITA", "AZURITA",
                           "CRISOCOLA", "DIOPTASA", "SHATTUCKITA", "PLANCHEITA", "ATACAMITA", "PARATACAMITA",
                           "CLINOATACAMITA", "BOTALLACKITA", "BROCHANTITA", "ANTLERITA", "CALCANTITA", "POSNJAKITA",
                           "LANGITA", "LINARITA", "LIBETHENITA", "PSEUDOMALAQUITA", "CORNETITA", "TURQUESA",
                           "VESZELYITA", "OLIVENITA", "CONICALCITA", "CORNUBITA", "CLINOCLASA", "TIROLITA", "DUFTITA",
                           "MOTTRAMITA", "VOLBORTHITA", "VESIGNIEITA", "CUPROSKLODOWSKITA" }) { CAPTURE(s); CHECK(hay(s)); }
    CHECK(hay("MENA DE CALCOPIRITA"));
    CHECK(hay("POLVO DE MALAQUITA"));
}

TEST_CASE("Quimica 2: el horno hace lo nuevo y no rompe lo de antes") {
    const int cu = cationDeElemento(25), fe = cationDeElemento(22);
    auto nom = [](BlockType t) { const char* s = nombre(t); return std::string(s ? s : ""); };
    auto puestoDe = [](const char* n) {
        for (int k = 0; k < numNaturales(); ++k) if (std::string(natural(k).nombre) == n) return k;
        return -1;
    };
    // 8: cuproniquel + zinc = alpaca; y por el otro camino.
    const BlockType cuproniquel = coccion(deElemento(25, PURO), deElemento(24, PURO)).sale;
    CHECK(nom(cuproniquel) == "LINGOTE DE CUPRONIQUEL");
    CHECK(nom(coccion(cuproniquel, deElemento(26, PURO)).sale) == "LINGOTE DE ALPACA");
    const BlockType laton = coccion(deElemento(25, PURO), deElemento(26, PURO)).sale;
    CHECK(nom(coccion(deElemento(24, POLVO), laton).sale) == "LINGOTE DE ALPACA");
    // de tres a cuatro: bronce + zinc = laton al estano; + plomo = bronce de fundicion con plomo.
    const BlockType bronce = coccion(deElemento(25, PURO), deElemento(44, PURO)).sale;
    const BlockType latonEstano = coccion(bronce, deElemento(26, PURO)).sale;
    CHECK(nom(latonEstano) == "LINGOTE DE LATON AL ESTANO");
    CHECK(nom(coccion(latonEstano, deElemento(74, PURO)).sale) == "LINGOTE DE BRONCE DE FUNDICION CON PLOMO");
    // 9: parejas nuevas.
    CHECK(nom(coccion(deElemento(25, PURO), deElemento(38, PURO)).sale) == "ALEACION COBRE-RUTENIO");
    CHECK(nom(coccion(deElemento(22, PURO), deElemento(E_C, PURO)).sale) == "LINGOTE DE ACERO AL CARBONO");
    CHECK(coccion(deElemento(22, POLVO), deElemento(E_C, PURO)).sale == deCompuesto(fe, A_CARBURO, MINERAL));
    // 10: binarios nuevos.
    CHECK(coccion(deElemento(25, POLVO), deElemento(12, PURO)).sale == deCompuesto(cu, A_FOSFURO, MINERAL));
    CHECK(nom(coccion(deElemento(25, PURO), deElemento(12, PURO)).sale) == "LINGOTE DE COBRE FOSFORADO");
    CHECK(coccion(deElemento(45, POLVO), deElemento(25, PURO)).sale == deCompuesto(cu, A_ANTIMONIURO, MINERAL));
    // 11: el otro estado.
    CHECK(coccion(deCompuesto(cu, A_CLORURO, MINERAL), deElemento(25, PEPITA)).sale == deEstado2(cu, A_CLORURO, MINERAL));
    CHECK(coccion(deEstado2(cu, A_CLORURO, MINERAL), BLOCK_COAL_ITEM).sale == deElemento(25, PURO));
    // 12: sales nuevas.
    CHECK(coccion(deCompuesto(cu, A_OXIDO, MINERAL), deElemento(37, MINERAL)).sale == deCompuesto(cu, A_MOLIBDATO, MINERAL));
    CHECK(coccion(deElemento(E_N, PURO), deCompuesto(cu, A_CARBURO, MINERAL)).sale == deCompuesto(cu, A_CIANURO, MINERAL));
    CHECK(coccion(deCompuesto(cu, A_CIANURO, POLVO), deElemento(E_S, POLVO)).sale == deCompuesto(cu, A_TIOCIANATO, MINERAL));
    // 13: con lo del mundo.
    CHECK(coccion(deCompuesto(cu, A_HIDROXIDO, MINERAL), BLOCK_LEAVES).sale == deCompuesto(cu, A_ACETATO, MINERAL));
    CHECK(coccion(BLOCK_SNOW, deCompuesto(cu, A_SULFATO, MINERAL)).sale == deHidrato(cu, A_SULFATO));
    CHECK(coccion(BLOCK_SNOW, deCompuesto(cu, A_OXIDO, MINERAL)).sale == BLOCK_AIR);
    CHECK(coccion(deHidrato(cu, A_SULFATO), BLOCK_COAL_ITEM).sale == deElemento(25, PURO));
    // 14: minerales naturales.
    const BlockType calco = coccion(deCompuesto(cu, A_SULFURO, MINERAL), deCompuesto(fe, A_SULFURO, MINERAL)).sale;
    REQUIRE(queEs(calco).clase == NATURAL);
    std::set<std::string> deCobreHierroAzufre;
    for (Forma f1 : { MINERAL, POLVO, BLOQUE }) for (Forma f2 : { MINERAL, POLVO, BLOQUE })
        deCobreHierroAzufre.insert(nom(coccion(deCompuesto(cu, A_SULFURO, f1), deCompuesto(fe, A_SULFURO, f2)).sale));
    CHECK(deCobreHierroAzufre.count("CALCOPIRITA") == 1);
    CHECK(deCobreHierroAzufre.count("BORNITA") == 1);
    CHECK(deCobreHierroAzufre.count("CUBANITA") == 1);
    std::set<std::string> verdes;
    for (Forma f1 : { MINERAL, POLVO }) for (Forma f2 : { MINERAL, POLVO })
        verdes.insert(nom(coccion(deCompuesto(cu, A_CARBONATO, f1), deCompuesto(cu, A_HIDROXIDO, f2)).sale));
    CHECK(verdes.count("MALAQUITA") == 1);
    CHECK(verdes.count("AZURITA") == 1);
    // 15: fundir un natural.
    const int k = puestoDe("CALCOPIRITA");
    REQUIRE(k >= 0);
    CHECK(coccion(deNatural(k, MINERAL), BLOCK_COAL_ITEM).sale == deElemento(25, PURO));
    CHECK(coccion(deNatural(k, BLOQUE), BLOCK_COAL_ITEM).cuantas == 4);
    CHECK(coccion(deNatural(k, MINERAL), deNatural(k, POLVO)).sale == deElemento(25, PURO));
    CHECK(coccion(BLOCK_STONE, deNatural(k, MINERAL)).sale == deElemento(22, PURO));
    CHECK(coccion(deNatural(k, MINERAL), BLOCK_LEAVES).sale == deElemento(E_S, PURO));
    CHECK(Horno::esIngrediente(deNatural(k, MINERAL)));
    const int r = Horno::recetaDe(deNatural(k, MINERAL), BLOCK_COAL_ITEM);
    REQUIRE(r >= Horno::NUM_RECETAS);
    CHECK(Horno::receta(r).sale == deElemento(25, PURO));
    // Todo natural da su metal con carbon.
    for (int i = 0; i < numNaturales(); ++i) {
        CAPTURE(natural(i).nombre);
        CHECK(es(coccion(deNatural(i, MINERAL), BLOCK_COAL_ITEM).sale));
    }
}

// PEDIDO: las listas del hierro, del zinc y de los aceros.
TEST_CASE("Quimica 3: el hierro, el zinc y los aceros") {
    auto nom = [](BlockType t) { const char* s = nombre(t); return std::string(s ? s : ""); };
    std::set<std::string> todos;
    for (int id = BASE; id < FIN; ++id) { const char* s = nombre((BlockType)id); if (s) todos.insert(s); }
    const int fe = cationDeElemento(22), zn = cationDeElemento(26), k = cationDeElemento(15);
    // Compuestos del hierro y del zinc de las listas.
    CHECK(nom(deCompuesto(k, A_FERRATO, MINERAL)) == "FERRATO DE POTASIO");
    CHECK(nom(deCompuesto(fe, A_OXICLORURO, MINERAL)) == "OXICLORURO DE HIERRO");
    CHECK(nom(deEstado2(fe, A_SULFATO, MINERAL)) == "SULFATO DE HIERRO III");
    CHECK(nom(deCompuesto(fe, A_CARBONILO, MINERAL)) == "CARBONILO DE HIERRO");
    CHECK(nom(deCompuesto(k, A_FERRICIANURO, MINERAL)) == "FERRICIANURO DE POTASIO");
    CHECK(nom(deCompuesto(zn, A_PEROXIDO, MINERAL)) == "PEROXIDO DE ZINC");
    CHECK(nom(deCompuesto(zn, A_ESTEARATO, POLVO)) == "POLVO DE ESTEARATO DE ZINC");
    CHECK(nom(deHidrato(zn, A_SULFATO)) == "SULFATO DE ZINC HIDRATADO");
    for (const char* s : { "SULFITO DE HIERRO", "PIROFOSFATO DE HIERRO III", "OXALATO DE HIERRO HIDRATADO", "SILICIURO DE HIERRO",
                           "BORURO DE HIERRO", "FOSFURO DE HIERRO", "ARSENIURO DE HIERRO", "TELURURO DE HIERRO",
                           "TIOSULFATO DE ZINC", "HIPOCLORITO DE ZINC", "NITRITO DE ZINC", "HIDROGENOFOSFATO DE ZINC",
                           "PIROVANADATO DE ZINC", "CROMITO DE ZINC", "ESTANNATO DE ZINC", "TITANATO DE ZINC",
                           "GLUCONATO DE ZINC", "OLEATO DE ZINC", "SALICILATO DE ZINC", "ACETILACETONATO DE ZINC",
                           "CIANURO DE ZINC", "CARBURO DE TUNGSTENO", "NITRURO DE TITANIO", "CARBURO DE CROMO",
                           // minerales
                           "HIERRO NATIVO", "MAGHEMITA", "AKAGANEITA", "TROILITA", "GREIGITA", "LOLLINGITA", "STRENGITA",
                           "COPIAPITA", "AEGIRINA", "SIMONKOLLEITA", "AURICALCITA", "KOTTIGITA", "ZINCROSASITA",
                           "MENA DE TROILITA", "FERROCENO", "AZUL DE PRUSIA", "BLOQUE DE FERROCENO", "DIETILZINC",
                           // aleaciones
                           "LINGOTE DE ACERO AL CARBONO", "LINGOTE DE FERROTITANIO", "LINGOTE DE AMALGAMA DE ZINC",
                           "ALEACION HIERRO-GADOLINIO", "ALEACION ZINC-CALCIO", "LINGOTE DE ACERO AISI 1006",
                           "LINGOTE DE ACERO AISI 1095", "LINGOTE DE ACERO AISI 4140", "LINGOTE DE ACERO AISI 52100",
                           "LINGOTE DE ACERO INOXIDABLE 316L", "LINGOTE DE ACERO INOXIDABLE 440C",
                           "LINGOTE DE ACERO INOXIDABLE 17-4 PH", "LINGOTE DE ACERO AISI D2", "LINGOTE DE ACERO AISI M42",
                           "LINGOTE DE ACERO MARAGING 300", "LINGOTE DE ACERO TRIP", "LINGOTE DE ACERO HADFIELD",
                           "LINGOTE DE ACERO CORTEN", "BLOQUE DE ACERO PARA RECIPIENTES A PRESION", "LINGOTE DE ZAMAK 5",
                           "LINGOTE DE ALEACION ZA-27", "LINGOTE DE LATON AL SILICIO" }) {
        CAPTURE(s);
        CHECK(todos.count(s) == 1);
    }
    // Los de laboratorio no salen en la roca.
    for (uint32_t i = 0; i < 200000u; ++i) {
        const BlockType m = menaAqui(60, i * 2654435761u ^ (i >> 7));
        if (m != BLOCK_AIR && queEs(m).clase == NATURAL) CHECK(natural(queEs(m).n).tex < 'a');
    }
    // 16: los grados. Hierro + carbono = acero al carbono; + manganeso = el primer grado; con mas carbono se sube.
    const BlockType acero = coccion(deElemento(22, PURO), deElemento(E_C, PURO)).sale;
    CHECK(nom(acero) == "LINGOTE DE ACERO AL CARBONO");
    BlockType g = coccion(acero, deElemento(21, PURO)).sale;
    std::set<std::string> grados;
    for (int i = 0; i < 60 && g != BLOCK_AIR; ++i) {
        if (!grados.insert(nom(g)).second) break;       // ya dio la vuelta
        g = coccion(g, deElemento(E_C, POLVO)).sale;
    }
    CHECK(grados.count("LINGOTE DE ACERO DE BAJO CARBONO") == 1);
    CHECK(grados.count("LINGOTE DE ACERO AISI 1045") == 1);
    CHECK(grados.count("LINGOTE DE ACERO AISI 1095") == 1);
    CHECK(grados.count("LINGOTE DE ACERO HADFIELD") == 1);
    CHECK(grados.size() >= 28);
    // TODA aleacion con nombre se puede hacer: desde alguna pareja, anadiendo metales y subiendo de grado.
    std::set<int> hechas;
    std::vector<BlockType> cola;
    for (int i = 0; i < N_ALEANTES; ++i) for (int j = i + 1; j < N_ALEANTES; ++j) cola.push_back(deAleacionDe(i, j, PURO));
    const size_t parejas = cola.size();
    for (size_t c = 0; c < cola.size(); ++c) {
        for (size_t o = 0; o < parejas; ++o) {
            const BlockType s = coccion(cola[c], cola[o]).sale;
            if (s != BLOCK_AIR && queEs(s).clase == PROPIA && hechas.insert(queEs(s).n).second) cola.push_back(s);
        }
        for (int e = 0; e < N_ELEMENTOS; ++e) {
            if (aleanteDeElemento(e) < 0) continue;
            for (Forma f : { PURO, POLVO, MINERAL }) {
                const BlockType s = coccion(cola[c], deElemento(e, f)).sale;
                if (s != BLOCK_AIR && queEs(s).clase == PROPIA && hechas.insert(queEs(s).n).second) cola.push_back(s);
            }
        }
    }
    for (int n = 0; n < numPropias(); ++n) { CAPTURE(propia(n).nombre); CHECK(hechas.count(n) == 1); }
    // Sales nuevas.
    CHECK(coccion(deCompuesto(fe, A_HIDROXIDO, MINERAL), deElemento(E_CL, PURO)).sale == deCompuesto(fe, A_OXICLORURO, MINERAL));
    CHECK(coccion(deCompuesto(fe, A_SULFURO, MINERAL), deElemento(E_S, POLVO)).sale == deCompuesto(fe, A_DISULFURO, MINERAL));
    CHECK(coccion(deCompuesto(zn, A_ESTEARATO, MINERAL), BLOCK_LEAVES).sale == deCompuesto(zn, A_PALMITATO, MINERAL));
}

// PEDIDO: la lista del estano.
TEST_CASE("Quimica 4: el estano") {
    std::set<std::string> todos;
    for (int id = BASE; id < FIN; ++id) { const char* s = nombre((BlockType)id); if (s) todos.insert(s); }
    for (const char* s : { "OXIDO DE ESTANO", "OXIDO DE ESTANO IV", "CLORURO DE ESTANO HIDRATADO", "ESTANNATO DE SODIO",
                           "ESTANNITO DE POTASIO", "HIDROXIESTANNATO DE SODIO", "TIOESTANNATO DE SODIO",
                           "CLOROESTANNATO DE POTASIO", "YODOESTANNATO DE CESIO", "BROMOESTANNATO DE RUBIDIO",
                           "ESTANNURO DE MAGNESIO", "ESTANNURO DE LITIO", "OXICLORURO DE ESTANO", "PIROFOSFATO DE ESTANO IV",
                           "ESTANNATO DE ZINC", "ESTEARATO DE ESTANO", "ACETILACETONATO DE ESTANO", "HIDRURO DE ESTANO",
                           "ESTANO NATIVO", "MOHITA", "KURAMITA", "BERNDTITA", "CANFIELDITA", "MALAYAITA", "ROMARCHITA",
                           "NIGGLIITA", "STISTAITA", "WICKMANITA", "MENA DE CANFIELDITA", "TETRAMETILESTANO",
                           "CLORURO DE TRIBUTILESTANO", "ESTANNOCENO", "YODURO DE CESIO Y ESTANO",
                           "OXIDO DE INDIO Y ESTANO ITO", "BLOQUE DE ESTANNOCENO",
                           "LINGOTE DE BRONCE", "LINGOTE DE SOLDADURA", "LINGOTE DE AMALGAMA DE ESTANO",
                           "LINGOTE DE NIOBIO-ESTANO SUPERCONDUCTOR", "LINGOTE DE METAL BABBITT", "LINGOTE DE METAL DE WOOD",
                           "LINGOTE DE CERROLOW 136", "LINGOTE DE ZIRCALOY-2", "LINGOTE DE ALEACION HEUSLER NI-MN-SN",
                           "LINGOTE DE SOLDADURA SAC CON BISMUTO", "LINGOTE DE TITANIO DE ALTA TEMPERATURA" }) {
        CAPTURE(s);
        CHECK(todos.count(s) == 1);
    }
    const int mg = cationDeElemento(9), cu = cationDeElemento(25), na = cationDeElemento(8);
    // Magnesio en polvo + estano: el estannuro; los dos en lingote, la aleacion.
    CHECK(coccion(deElemento(9, POLVO), deElemento(44, PURO)).sale == deCompuesto(mg, A_ESTANNURO, MINERAL));
    CHECK(queEs(coccion(deElemento(9, PURO), deElemento(44, PURO)).sale).clase == ALEACION);
    // Sulfuro de cobre + estano en mineral: un sulfuro natural de cobre y estano.
    const Que m = queEs(coccion(deCompuesto(cu, A_SULFURO, MINERAL), deElemento(44, MINERAL)).sale);
    CHECK(m.clase == NATURAL);
    CHECK(coccion(deCompuesto(na, A_CLORURO, MINERAL), deElemento(44, MINERAL)).sale == deCompuesto(na, A_CLOROESTANNATO, MINERAL));
    CHECK(deCompuesto(cationDeElemento(44), A_ESTANNURO, MINERAL) == BLOCK_AIR);
}

// PEDIDO: "crea millones o mil millones o billones de items, estados, bloques
// y toda una tecnologia por esto".
TEST_CASE("Moleculas: son mas de cien millones, con nombre, color e icono calculados") {
    long long sustancias = 0;
    for (int fam = 0; fam < Mol::N_FAMILIAS; ++fam) {
        const long long n = Mol::contar(fam);
        MESSAGE("familia " << fam << ": " << n);
        CHECK(n > 50000);
        sustancias += n;
    }
    MESSAGE("sustancias: " << sustancias << "; items y bloques (x4 estados): " << sustancias * 4);
    CHECK(sustancias * 4 >= 100000000LL);
    // Una muestra grande: nombre dibujable, sin repetir, y que es de la quimica para el motor.
    std::set<std::string> nombres;
    int vistas = 0;
    for (int fam = 0; fam < Mol::N_FAMILIAS; ++fam)
        for (uint32_t p = 0; p < (1u << 24); p += 211u) {
            if (!Mol::valido(fam, p)) continue;
            for (int est = 0; est < 4; ++est) {
                const BlockType t = Mol::de(fam, est, p);
                REQUIRE(es(t));
                REQUIRE(enRango(t));
                CHECK(esBloque(t) == (est == Mol::EN_BLOQUE));
                const char* nom = nombre(t);
                REQUIRE(nom != nullptr);
                const std::string s = nom;
                CAPTURE(s);
                CHECK(s.size() >= 3);
                CHECK(s.size() <= 76);
                bool dibujable = true;
                for (char ch : s) if (!NombreItem::caracterDibujable(ch)) dibujable = false;
                CHECK(dibujable);
                CHECK(nombres.insert(s).second);
                CHECK(NombreItem::nombreDeItem(t) == s);
                CHECK(rutaDeIcono(t).find("Textures/Moleculas/") == 0);
                ++vistas;
            }
        }
    CHECK(vistas > 300000);
    // Ida y vuelta, y lo que no existe no es nada.
    const BlockType hexanol = Mol::de(Mol::ORGANICO, Mol::LIQUIDO, 6u | (Mol::G_ALCOHOL << 6));
    CHECK(std::string(nombre(hexanol)) == "HEXANOL LIQUIDO");
    CHECK(Mol::familiaDe(hexanol) == Mol::ORGANICO);
    CHECK(Mol::estadoDe(hexanol) == Mol::LIQUIDO);
    CHECK(!es(Mol::de(Mol::ORGANICO, 0, 0u)));               // cero carbonos
    CHECK(!es(Mol::de(Mol::ORGANICO, 0, 63u)));              // 63 carbonos
    CHECK(nombre(Mol::de(Mol::ORGANICO, 0, 0u)) == nullptr);
    CHECK(!es((BlockType)100000));
    CHECK(!Mol::enRango((BlockType)(FIN - 1)));
    CHECK(std::string(nombre(Mol::de(Mol::ORGANICO, Mol::GAS, 1u))) == "METANO GAS");
    CHECK(std::string(nombre(Mol::de(Mol::ORGANICO, Mol::SOLIDO, 18u | (Mol::G_ACIDO << 6)))) == "ACIDO OCTADECANOICO");
    CHECK(std::string(nombre(Mol::de(Mol::ORGANICO, Mol::LIQUIDO, 6u | (3u << 19)))) == "CICLOHEXANO LIQUIDO");
    CHECK(std::string(nombre(Mol::de(Mol::ORGANICO, Mol::EN_BLOQUE, 2u | (1u << 19)))) == "BLOQUE ETENO");
}

TEST_CASE("Moleculas: el horno las hace y las transforma") {
    auto nom = [](BlockType t) { const char* s = nombre(t); return std::string(s ? s : ""); };
    const BlockType C = deElemento(E_C, PURO), H = deElemento(E_H, PURO), O = deElemento(E_O, PURO);
    // Carbono + hidrogeno = metano; con mas carbono crece la cadena.
    BlockType m = coccion(C, H).sale;
    CHECK(nom(m) == "METANO GAS");
    CHECK(coccion(H, C).sale == m);
    m = coccion(m, C).sale;
    CHECK(nom(m) == "ETANO GAS");
    for (int i = 0; i < 4; ++i) m = coccion(deElemento(E_C, POLVO), m).sale;
    CHECK(nom(m) == "HEXANO GAS");
    // Con nieve se enfria; con carbon se calienta.
    const BlockType liquido = coccion(m, BLOCK_SNOW).sale;
    CHECK(nom(liquido) == "HEXANO LIQUIDO");
    CHECK(nom(coccion(liquido, BLOCK_SNOW).sale) == "HEXANO");
    CHECK(coccion(BLOCK_COAL_ITEM, liquido).sale == m);
    // Con oxigeno: alcohol, aldehido, cetona, acido.
    BlockType x = coccion(liquido, O).sale;
    CHECK(nom(x) == "HEXANOL LIQUIDO");
    x = coccion(x, O).sale;
    CHECK(nom(x) == "HEXANAL LIQUIDO");
    x = coccion(x, O).sale;
    CHECK(nom(x) == "HEXANONA LIQUIDO");
    x = coccion(x, O).sale;
    CHECK(nom(x) == "ACIDO HEXANOICO LIQUIDO");
    // El acido con un metal: su sal; con nieve se hidrata.
    const BlockType sal = coccion(x, deElemento(1, PURO)).sale;
    CHECK(nom(sal) == "HEXANOATO DE LITIO");
    CHECK(nom(coccion(sal, BLOCK_SNOW).sale) == "HEXANOATO DE LITIO MONOHIDRATADO");
    // Con cloro, el cloruro; con hidrogeno en frasco, el doble enlace; con hojas, el isomero.
    CHECK(nom(coccion(liquido, deElemento(E_CL, PURO)).sale) == "CLOROHEXANO LIQUIDO");
    CHECK(nom(coccion(liquido, H).sale) == "HEXENO LIQUIDO");
    CHECK(nom(coccion(liquido, BLOCK_LEAVES).sale) == "ISO-HEXANO LIQUIDO");
    CHECK(nom(coccion(coccion(liquido, O).sale, deElemento(E_N, PURO)).sale) == "AMINO-HEXANOL LIQUIDO");
    // Dos solidos iguales: el bloque; y el bloque con carbon devuelve dos.
    const BlockType solido = coccion(liquido, BLOCK_SNOW).sale;
    const Coccion bloque = coccion(solido, solido);
    CHECK(nom(bloque.sale) == "BLOQUE HEXANO");
    CHECK(esBloque(bloque.sale));
    CHECK(coccion(bloque.sale, BLOCK_COAL_ITEM).sale == solido);
    CHECK(coccion(bloque.sale, BLOCK_COAL_ITEM).cuantas == 2);
    // Dos organicos distintos: un polimero.
    CHECK(queEs(coccion(liquido, x).sale).clase == MOLECULA);
    CHECK(Mol::familiaDe(coccion(liquido, x).sale) == Mol::POLIMERO);
    // Las aleaciones con ley: laton + cobre sube el cobre; + zinc lo baja; + estano, de tres; + plomo, de cuatro.
    const BlockType laton = coccion(deElemento(25, PURO), deElemento(26, PURO)).sale;
    BlockType ley = coccion(laton, deElemento(25, PURO)).sale;
    CHECK(nom(ley) == "ALEACION COBRE-ZINC 55-45");
    ley = coccion(deElemento(25, PEPITA), ley).sale;
    CHECK(nom(ley) == "ALEACION COBRE-ZINC 60-40");
    CHECK(nom(coccion(ley, deElemento(26, PURO)).sale) == "ALEACION COBRE-ZINC 55-45");
    CHECK(nom(coccion(ley, BLOCK_STONE).sale) == "ALEACION COBRE-ZINC 61-39");
    CHECK(nom(coccion(ley, BLOCK_PLANKS).sale) == "ALEACION COBRE-ZINC 60-40 FORJADA");
    const BlockType tres = coccion(ley, deElemento(44, PURO)).sale;
    CHECK(nom(tres) == "ALEACION CU-ZN-SN 34-33-33");
    CHECK(nom(coccion(tres, deElemento(74, PURO)).sale) == "ALEACION CU-ZN-SN-PB");
    // Sal doble, vidrio, dopado, composite y solucion.
    const int k = cationDeElemento(15), al = cationDeElemento(10), na = cationDeElemento(8), li = cationDeElemento(1),
              ti = cationDeElemento(18);
    CHECK(nom(coccion(deCompuesto(k, A_SULFATO, MINERAL), deCompuesto(al, A_SULFATO, MINERAL)).sale) == "SULFATO DE ALUMINIO Y POTASIO");
    CHECK(nom(coccion(deCompuesto(li, A_OXIDO, MINERAL), deCompuesto(al, A_OXIDO, POLVO)).sale) == "VIDRIO DE OXIDOS LI-AL");
    CHECK(nom(coccion(deCompuesto(na, A_CLORURO, BLOQUE), deElemento(55, PEPITA)).sale) == "CLORURO DE SODIO CON EUROPIO EN TRAZAS");
    CHECK(nom(coccion(deElemento(25, PURO), deCompuesto(ti, A_CARBURO, POLVO)).sale) == "COMPOSITE COBRE-CARBURO DE TITANIO 10");
    CHECK(nom(coccion(BLOCK_SNOW, deCompuesto(na, A_HIDROXIDO, POLVO)).sale) == "SOLUCION DE HIDROXIDO DE SODIO AL 10 EN AGUA LIQUIDO");
    // El horno de verdad las acepta y sabe que sale, aunque el numero sea enorme.
    CHECK(Horno::esIngrediente(liquido));
    const int r = Horno::recetaDe(liquido, O);
    REQUIRE(r >= Horno::NUM_RECETAS);
    CHECK(nom(Horno::receta(r).sale) == "HEXANOL LIQUIDO");
    CHECK(Horno::receta(r).cuantas == 1);
    const int r2 = Horno::recetaDe(C, H);
    CHECK(nom(Horno::receta(r2).sale) == "METANO GAS");
    CHECK(nom(Horno::receta(r).sale) == "HEXANOL LIQUIDO");      // la primera sigue valiendo
    // Da igual el orden, en una muestra de parejas.
    std::vector<BlockType> v = { C, H, O, liquido, x, sal, ley, tres, laton, solido, BLOCK_SNOW, BLOCK_COAL_ITEM, BLOCK_LEAVES,
                                 BLOCK_STONE, deElemento(25, PURO), deElemento(1, PURO), deCompuesto(k, A_SULFATO, MINERAL) };
    for (BlockType p1 : v) for (BlockType p2 : v) CHECK(coccion(p1, p2).sale == coccion(p2, p1).sale);
}
