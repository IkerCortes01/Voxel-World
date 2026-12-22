// ============================================================================
// LA VIDA DE LOS COLIBRIES (fauna/Colibri.h, 2026-12-17)
// ============================================================================
// PEDIDO: "dales inteligencia artificial a los colibris, que sea identicos a
// como reaccionan los de la vida real, y que siempre esten vivos y puedan
// dormir morir y tener cadaveres y reproducirse".
//
// Se prueba: el balance de energia (reparto de la noche, < 25 % del dia
// volando), guardar/cargar identico, la muerte por cada causa, el cadaver, el
// ciclo reproductivo completo, la estabilidad de la poblacion a anos, que los
// migratorios se van y vuelven, y se MIDEN la CPU por tick, la memoria por
// individuo y el tamano del archivo.
#include "doctest/doctest.h"

#include "fauna/Colibri.h"
#include "fauna/ColibriGargantaRubi.h"
#include "fauna/ColibriPicoAncho.h"
#include "fauna/ColibriBerilo.h"

#include <chrono>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace C = Colibries;

namespace {
std::string raizV() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
// Un campo: suelo en y=10, postes de 3 bloques cada 6 (posaderos y sitios de
// nido) y flores repartidas (1 de cada 9 columnas). Cargado en +-lim.
struct Campo : C::IMundo {
    int lim = 400;
    float T = 15.0f, oscila = 8.0f;   // de dia T + oscila, de noche T - oscila/2
    bool conFlores = true;
    int b = TerrainGen::BIOME_FOREST;
    BlockType flor = Compuesto::Flor::crear(Compuesto::Flor::DALIA, Compuesto::Flor::ABIERTA, 0);
    static bool poste(int x, int z) { return (((x % 6) + 6) % 6 == 0) && (((z % 6) + 6) % 6 == 0); }
    BlockType bloque(int x, int y, int z) const override {
        if (y <= 10) return BLOCK_GRASS;
        if (poste(x, z)) return y <= 13 ? BLOCK_GRASS : BLOCK_AIR;
        if (conFlores && y == 11 && (((x * 7 + z * 13) % 9) + 9) % 9 == 0) return flor;
        return BLOCK_AIR;
    }
    int sueloEn(int x, int z) const override { return poste(x, z) ? 13 : 10; }
    bool cargado(int x, int z) const override { return x > -lim && x < lim && z > -lim && z < lim; }
    int bioma(int x, int) const override { return b >= 0 ? b : (x < 0 ? TerrainGen::BIOME_FOREST : TerrainGen::BIOME_DESERT); }
    float temperaturaC(float, float, float, float h) const override { return (h > 7 && h < 18) ? T + oscila : T - oscila * 0.5f; }
};
// Avanza el mundo `seg` segundos con el reloj del dia corriendo.
void correr(C::Mundo& w, const C::IMundo& m, double& t, double seg, float jx, float jz, float hora0 = 8.0f, bool calendario = false) {
    const float dt = 0.1f;
    for (double s = 0; s < seg; s += dt) {
        const float hora = (float)std::fmod(hora0 + t / 60.0, 24.0);
        if (calendario) w.diaDelAno = C::diaDelAnoDeJuego(w.dias);
        w.actualizar(dt, m, hora, jx, 11.0f, jz);
        t += dt;
    }
}
} // namespace

TEST_CASE("Vida: el calendario va en el eje demografico (x8, como el pecari)") {
    CHECK(C::FACTOR_DEMOGRAFICO == doctest::Approx(8.0));
    CHECK(C::DIAS_ANO_JUEGO == doctest::Approx(45.625));
    // Incubacion 17 dias reales -> ~2,1 de juego; madurez al ano -> ~46.
    CHECK(C::diasDeJuego(17.0) == doctest::Approx(2.125));
    CHECK(C::diasDeJuego(365.0) == doctest::Approx(45.625));
    // Comen de ~20 min antes del alba a ~13 min despues del ocaso (MEDIDO).
    CHECK(C::HORA_PRIMERA_COMIDA < C::HORA_ALBA);
    CHECK(C::HORA_ULTIMA_COMIDA > C::HORA_OCASO);
    CHECK(C::horaActiva(12.0f));
    CHECK_FALSE(C::horaActiva(23.0f));
    CHECK_FALSE(C::horaActiva(3.0f));
}

TEST_CASE("Vida: balance de energia real -- el dia, la noche y el torpor") {
    // Varias temperaturas: con frio, mas torpor profundo y menos normotermia
    // (MEDIDO: la temperatura modula profundidad y duracion).
    float profundo[3] = {}, normo[3] = {};
    const float temps[3] = { 20.0f, 10.0f, 0.0f };
    for (int it = 0; it < 3; ++it) {
        Campo m; m.T = temps[it]; m.oscila = 0.0f;
        C::Mundo w;
        double t = 0, vuelo = 0, dia = 0, n[4] = {};
        const float dt = 0.1f;
        for (int k = 0; k < 3 * 14400; ++k) {
            const float hora = (float)std::fmod(8.0 + t / 60.0, 24.0);
            w.actualizar(dt, m, hora, 0.0f, 11.0f, 0.0f);
            t += dt;
            for (const C::Ave& a : w.aves) {
                if (C::horaActiva(hora)) { dia += dt; if (C::estadoDeVuelo(a.estado)) vuelo += dt; }
                else n[a.estado == C::TORPOR ? (a.torpor == 2 && a.entrandoTorpor > 55.0f ? 0 : (a.torpor == 1 ? 1 : 2)) : 3] += dt;
            }
        }
        const double tn = n[0] + n[1] + n[2] + n[3];
        REQUIRE(dia > 0);
        REQUIRE(tn > 0);
        profundo[it] = (float)(n[0] / tn); normo[it] = (float)(n[3] / tn);
        MESSAGE("T=" << temps[it] << " C: vuelo " << 100 * vuelo / dia << " % del dia; noche: profundo " << 100 * n[0] / tn
                << " %, superficial " << 100 * n[1] / tn << " %, transicion " << 100 * n[2] / tn << " %, normotermia " << 100 * n[3] / tn << " %");
        // ~75 % del dia posados (MEDIDO, Diamond et al. 1986): menos de 25 % volando.
        CHECK(vuelo / dia < 0.25);
        // Con flores normales, casi nadie se muere de hambre.
        CHECK(w.muertes[C::C_INANICION] + w.muertes[C::C_FRIO] <= 3);
    }
    // A 10 C, cerca del reparto MEDIDO (A. alexandri: 49 % profundo, 34 %
    // normotermia, 12 % transicion, 5 % superficial).
    CHECK(profundo[1] > 0.35f); CHECK(profundo[1] < 0.65f);
    CHECK(normo[1] > 0.20f);    CHECK(normo[1] < 0.55f);
    // Mas frio, mas torpor.
    CHECK(profundo[2] > profundo[0]);
    CHECK(normo[2] < normo[0]);
}

TEST_CASE("Vida: la noche -- percha, torpor por reservas, despertar antes del alba, sin huir en torpor") {
    Campo m; m.T = 10.0f; m.oscila = 0.0f;
    C::Mundo w;
    const int i = w.forzar(C::ID_PICO_ANCHO, true, 12.5f, 14.0f + C::especieDe(C::ID_PICO_ANCHO).alturaPercha, 12.5f, C::PERCHADO, 0.0f);
    C::Ave& a0 = w.aves[(size_t)i];
    a0.duracion = 3.0f;
    a0.azucar = 0.6f; a0.grasa = 0.75f;      // como al ocaso, bien comido
    // Del ocaso al alba, mirando cuando entra y sale.
    double t = 0;
    float horaTorpor = -1, horaDespierta = -1;
    const float h0 = C::HORA_ULTIMA_COMIDA + 0.05f;
    for (int k = 0; k < 11 * 600 + 600; ++k) {
        const float hora = (float)std::fmod(h0 + t / 60.0, 24.0);
        w.actualizar(0.1f, m, hora, 0.0f, 11.0f, 0.0f);
        t += 0.1;
        REQUIRE(!w.aves.empty());
        const C::Ave& a = w.aves[0];
        if (horaTorpor < 0 && a.estado == C::TORPOR) horaTorpor = hora;
        if (horaTorpor >= 0 && horaDespierta < 0 && a.recalentar > 0) horaDespierta = hora;
        if (C::horaActiva(hora) && hora < 12) break;
    }
    // Normotermico un rato y luego torpor (el punto del adipostato), antes del
    // 75 % de la noche; despierta ~1 h antes de comer (MEDIDO).
    REQUIRE(horaTorpor >= 0);
    CHECK(C::fraccionDeNoche(horaTorpor) > 0.05f);
    CHECK(C::fraccionDeNoche(horaTorpor) < 0.75f);
    REQUIRE(horaDespierta >= 0);
    CHECK(C::horasHastaAlba(horaDespierta) > 0.4f);
    CHECK(C::horasHastaAlba(horaDespierta) < 1.2f);
    CHECK(w.aves[0].vivo);
    // En torpor no responde aunque el jugador lo toque.
    C::Mundo w2;
    w2.forzar(C::ID_PICO_ANCHO, true, 0.5f, 12.0f, 0.5f, C::TORPOR, 0.0f);
    w2.aves[0].torpor = 2; w2.aves[0].entrandoTorpor = 100.0f;
    for (int k = 0; k < 50; ++k) w2.actualizar(0.1f, m, 1.0f, 0.5f, 10.5f, 0.5f);
    CHECK(w2.aves[0].estado == C::TORPOR);
}

TEST_CASE("Vida: muere de hambre, de frio, de viejo y a manos del jugador -- y deja cadaver") {
    SUBCASE("inanicion: sin flores y sin reservas") {
        Campo m; m.conFlores = false;
        C::Mundo w;
        w.forzar(C::ID_BERILO, true, 12.5f, 14.4f, 12.5f, C::PERCHADO, 0.0f);
        w.aves[0].azucar = 0.05f; w.aves[0].grasa = 0.0f;
        double t = 0;
        correr(w, m, t, 300.0, 0.0f, 0.0f, 10.0f);
        CHECK(w.aves.empty());
        CHECK(w.muertes[C::C_INANICION] == 1);
        CHECK(w.cadaveres.size() == 1);
    }
    SUBCASE("frio: noche helada con pocas reservas") {
        Campo m; m.T = -15.0f; m.oscila = 0.0f;
        C::Mundo w;
        w.forzar(C::ID_PICO_ANCHO, false, 12.5f, 14.4f, 12.5f, C::PERCHADO, 0.0f);
        w.aves[0].azucar = 0.3f; w.aves[0].grasa = 0.1f;
        double t = 0;
        correr(w, m, t, 11 * 60.0, 0.0f, 0.0f, C::HORA_ULTIMA_COMIDA + 0.1f);
        CHECK(w.muertes[C::C_FRIO] == 1);
        CHECK(w.cadaveres.size() == 1);
    }
    SUBCASE("vejez: pasada su longevidad maxima, muere dormido") {
        Campo m;
        C::Mundo w;
        w.forzar(C::ID_GARGANTA_RUBI, true, 12.5f, 14.4f, 12.5f, C::PERCHADO, 0.0f);
        w.aves[0].nacido = w.dias - C::diasDeJuego(9.2 * 365.0);   // record: 9,1 anos (MEDIDO)
        double t = 0;
        correr(w, m, t, 60.0, 0.0f, 0.0f, 12.0f);
        CHECK(w.aves.size() == 1);                 // de dia no
        correr(w, m, t, 8 * 60.0, 0.0f, 0.0f, 12.0f);
        CHECK(w.muertes[C::C_VEJEZ] == 1);
    }
    SUBCASE("el jugador: un golpe y el cadaver cae al suelo, se recoge y se vuelve a tirar") {
        Campo m;
        C::Mundo w;
        w.forzar(C::ID_BERILO, false, 3.5f, 13.0f, 0.5f, C::TORPOR, 0.0f);
        const int i = w.aveApuntada(0.0f, 13.0f, 0.5f, 1.0f, 0.0f, 0.0f, 5.0f);
        REQUIRE(i == 0);
        CHECK(w.aveApuntada(0.0f, 13.0f, 0.5f, -1.0f, 0.0f, 0.0f, 5.0f) == -1);
        CHECK(w.aveApuntada(0.0f, 13.0f, 0.5f, 1.0f, 0.0f, 0.0f, 2.0f) == -1);   // fuera de alcance
        CHECK(w.matarAve(i));
        CHECK(w.aves.empty());
        CHECK(w.muertes[C::C_JUGADOR] == 1);
        REQUIRE(w.cadaveres.size() == 1);
        CHECK(w.cadaveres[0].especie == (uint8_t)C::ID_BERILO);
        CHECK_FALSE(w.cadaveres[0].macho);
        // Cae hasta el suelo (y = 11, encima de la hierba).
        double t = 0;
        correr(w, m, t, 3.0, 0.0f, 0.0f, 12.0f);
        CHECK(w.cadaveres[0].enSuelo);
        CHECK(w.cadaveres[0].y == doctest::Approx(11.0f));
        const int k = w.cadaverApuntado(0.0f, 11.6f, 0.5f, 0.9899f, -0.1414f, 0.0f, 5.0f);
        REQUIRE(k == 0);
        const C::Cadaver c = w.retirarCadaver(k);
        CHECK(w.cadaveres.empty());
        CHECK(c.especie == (uint8_t)C::ID_BERILO);
        w.soltarCadaver(5.5f, 12.5f, 5.5f, 0.0f, c.especie, c.macho);
        CHECK(w.cadaveres.size() == 1);
    }
}

TEST_CASE("Vida: el cadaver dura lo que en el campo (media ~1 dia, 0,5-3) y desaparece") {
    Campo m;
    C::Mundo w;
    w.siembra = false;            // solo estos cuerpos (sin poblacion que muera alrededor)
    for (int k = 0; k < 40; ++k) w.soltarCadaver(2.5f + (float)k, 11.5f, 2.5f, 0.0f, C::ID_PICO_ANCHO, true);
    double suma = 0;
    for (const C::Cadaver& c : w.cadaveres) {
        CHECK(c.vida >= 0.5f); CHECK(c.vida <= 3.0f);
        suma += c.vida;
    }
    CHECK(suma / 40.0 > 0.7); CHECK(suma / 40.0 < 1.4);
    double t = 0;
    correr(w, m, t, 0.4 * C::SEG_DIA, 0.0f, 0.0f, 12.0f);
    CHECK(w.cadaveres.size() == 40);                  // menos de medio dia: todos
    correr(w, m, t, 2.7 * C::SEG_DIA, 0.0f, 0.0f, 12.0f);
    CHECK(w.cadaveres.empty());                       // pasados 3 dias: ninguno
}

TEST_CASE("Vida: guardar y cargar da la misma poblacion (bytes identicos)") {
    Campo m;
    C::Mundo w;
    w.diaDelAno = 14.0f;
    double t = 0;
    correr(w, m, t, 30.0, 0.0f, 0.0f, 10.0f);          // siembra alrededor del jugador
    correr(w, m, t, 200.0, 0.0f, 0.0f, 10.5f);
    REQUIRE(w.poblacion() > 0);
    w.soltarCadaver(3.5f, 12.0f, 3.5f, 0.3f, C::ID_BERILO, false);
    w.forzarNido(C::ID_PICO_ANCHO, 6.5f, 14.0f, 6.5f, C::N_INCUBACION);
    std::vector<uint8_t> a, b;
    w.guardar(a);
    C::Mundo w2;
    REQUIRE(w2.cargar(a.data(), a.size()));
    w2.guardar(b);
    CHECK(a == b);
    CHECK(w2.poblacion() == w.poblacion());
    CHECK(w2.nidos.size() == w.nidos.size());
    CHECK(w2.cadaveres.size() == w.cadaveres.size());
    CHECK(w2.celdas.size() == w.celdas.size());
    CHECK(w2.dias == doctest::Approx(w.dias));
    std::set<uint32_t> ia, ib;
    for (const auto* v : { &w.aves, &w.lejos }) for (const C::Ave& x : *v) ia.insert(x.ident);
    for (const C::Ave& x : w2.lejos) ib.insert(x.ident);
    CHECK(ia == ib);
    // Sigue viviendo despues de cargar (los de cerca vuelven al detalle).
    correr(w2, m, t, 5.0, 0.0f, 0.0f, 10.5f);
    CHECK_FALSE(w2.aves.empty());
    // Un archivo corrupto o de otra version no se carga (y no rompe nada).
    std::vector<uint8_t> malo = a;
    malo[4] = 99;
    C::Mundo w3;
    CHECK_FALSE(w3.cargar(malo.data(), malo.size()));
    CHECK_FALSE(w3.cargar(a.data(), a.size() / 2));
    CHECK(w3.poblacion() == 0);
}

TEST_CASE("Vida: ciclo reproductivo completo de cerca (cortejo -> nido -> 2 huevos -> pollos -> volantones -> independencia)") {
    // Pico ancho: anida en Mexico de enero a agosto. Cada intento sale bien
    // ~26 % de las veces (MEDIDO): se prueban varios mundos hasta ver uno.
    const int PA = C::ID_PICO_ANCHO;
    const float alto = 14.0f + C::especieDe(PA).alturaPercha;
    bool exito = false;
    bool vioEtapa[5] = {};
    int mundos = 0, fracasos = 0;
    for (int k = 0; k < 30 && !exito; ++k) {
        ++mundos;
        Campo m; m.lim = 200;
        C::Mundo w;
        w.rng = (0x9E3779B9u * (uint32_t)(k + 7)) | 1u;
        w.diaDelAno = 60.0f;                                        // marzo
        const int h = w.forzar(PA, false, 12.5f, alto, 12.5f, C::PERCHADO, 0.0f);
        w.forzar(PA, true, 18.5f, alto, 12.5f, C::PERCHADO, 0.0f);
        w.aves[(size_t)h].proteina = 0.9f;
        const uint32_t madre = w.aves[(size_t)h].ident;
        for (C::Ave& a : w.aves) a.duracion = 3.0f;
        double t = 0;
        for (int paso = 0; paso < 14 * 24 * 6 && !exito; ++paso) {     // hasta 14 dias de juego, a trozos de 10 s
            correr(w, m, t, 10.0, 0.0f, 0.0f, 8.0f);
            for (const C::Nido& n : w.nidos) if (n.madre == madre && n.etapa <= C::N_POLLOS) vioEtapa[n.etapa] = true;
            for (const C::Nido& n : w.nidos) {
                if (n.madre != madre || n.etapa != C::N_INCUBACION) continue;
                CHECK(n.huevos == 2);
            }
            for (const auto* v : { &w.aves, &w.lejos })
                for (const C::Ave& a : *v)
                    if (a.madre == madre) {
                        exito = true;
                        CHECK(a.especie == (uint8_t)PA);                 // hereda la especie
                        CHECK(C::edadReal(a, w.dias) < 40.0);            // recien salido del nido
                    }
        }
        fracasos += (int)w.nidosFracasados;
        if (exito) {
            CHECK(w.volantones == 2);
            // Dependen 10-14 dias reales (~1,5 de juego) y luego se independizan.
            double t2 = 0;
            correr(w, m, t2, 2.0 * C::SEG_DIA, 0.0f, 0.0f, 8.0f);
            int dependen = 0;
            for (const auto* v : { &w.aves, &w.lejos }) for (const C::Ave& a : *v) dependen += a.madre == madre ? 1 : 0;
            CHECK(dependen == 0);
        }
    }
    MESSAGE("ciclo completo en el mundo " << mundos << " (nidos fracasados antes: " << fracasos << ")");
    CHECK(exito);
    CHECK(vioEtapa[C::N_CONSTRUYENDO]);
    CHECK(vioEtapa[C::N_PUESTA]);
    CHECK(vioEtapa[C::N_INCUBACION]);
    CHECK(vioEtapa[C::N_POLLOS]);
}

TEST_CASE("Vida: el garganta rubi no anida en Mexico; el pico ancho y el berilo si, en su temporada") {
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    const C::Especie& P = C::especieDe(C::ID_PICO_ANCHO);
    const C::Especie& B = C::especieDe(C::ID_BERILO);
    for (int d = 0; d < 365; d += 5) CHECK_FALSE(C::temporadaDeNido(R, (float)d));
    CHECK(C::temporadaDeNido(P, 60.0f));        // marzo
    CHECK_FALSE(C::temporadaDeNido(P, 300.0f)); // octubre
    CHECK(C::temporadaDeNido(B, 250.0f));       // septiembre (pico)
    CHECK_FALSE(C::temporadaDeNido(B, 60.0f));
    // El berilo domina a los demas (MEDIDO) y la hembra del rubi es mayor (MEDIDO).
    CHECK(B.vida.dominancia > P.vida.dominancia);
    CHECK(R.vida.masaHembraG > R.vida.masaMachoG);
    CHECK(R.vida.supervivenciaMacho == doctest::Approx(0.30f));
    CHECK(R.vida.supervivenciaHembra == doctest::Approx(0.43f));
}

TEST_CASE("Vida: poblacion estable a anos, nidos con el exito medido y los migratorios se van y vuelven") {
    Campo m; m.b = -1;   // mitad bosque, mitad desierto
    C::Mundo w;
    // El jugador recorre la zona: se siembran las celdas.
    for (int px = -192; px <= 192; px += 64)
        for (int pz = -192; pz <= 192; pz += 64) {
            for (int k = 0; k < 30; ++k) { w.diaDelAno = C::diaDelAnoDeJuego(w.dias); w.actualizar(0.1f, m, 10.0f, (float)px, 11.0f, (float)pz); }
        }
    int cap = 0;
    for (const auto& kv : w.celdas) cap += kv.second.capacidad;
    REQUIRE(cap > 50);
    // Dos anos biologicos con el jugador lejos (todo es el resumen barato).
    const double fin = w.dias + 2.0 * C::DIAS_ANO_JUEGO;
    size_t minimo = 1u << 30, maximo = 0;
    int rubiVerano = -1, rubiInvierno = 0;
    const auto t0 = std::chrono::steady_clock::now();
    double prox = w.dias + C::DIAS_ANO_JUEGO / 8;
    while (w.dias < fin) {
        const float hora = (float)std::fmod(10.0 + w.dias * 24.0, 24.0);
        w.diaDelAno = C::diaDelAnoDeJuego(w.dias);
        w.actualizar(0.1f, m, hora, 5000.0f, 11.0f, 5000.0f);
        if (w.dias >= prox) {
            prox += C::DIAS_ANO_JUEGO / 8;
            minimo = (std::min)(minimo, w.poblacion()); maximo = (std::max)(maximo, w.poblacion());
            int rubi = 0;
            for (const C::Ave& a : w.lejos) rubi += a.especie == (uint8_t)C::ID_GARGANTA_RUBI ? 1 : 0;
            const int d = (int)w.diaDelAno;
            if (d >= 150 && d <= 220) rubiVerano = (std::max)(rubiVerano, rubi);
            if (d >= 330 || d <= 30) rubiInvierno = (std::max)(rubiInvierno, rubi);
        }
    }
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double exito = (double)w.nidosExitosos / (std::max)(1u, w.nidosExitosos + w.nidosFracasados);
    MESSAGE("capacidad " << cap << ", poblacion entre " << minimo << " y " << maximo << "; nidos " << w.nidosExitosos << " bien / "
            << w.nidosFracasados << " mal (" << 100 * exito << " %), volantones " << w.volantones << ", inmigrantes " << w.inmigrantes
            << ", migraciones " << w.idas << " idas / " << w.regresos << " regresos; muertes: inanicion " << w.muertes[C::C_INANICION]
            << ", frio " << w.muertes[C::C_FRIO] << ", vejez " << w.muertes[C::C_VEJEZ] << ", fondo " << w.muertes[C::C_FONDO]
            << ", sin territorio " << w.muertes[C::C_SIN_TERRITORIO] << " (" << s << " s de CPU para 2 anos)");
    // Estable: ni se extingue ni explota.
    CHECK(minimo >= (size_t)(cap * 7 / 10));
    CHECK(maximo <= (size_t)(cap * 14 / 10));
    // Nada de muertes en masa por hambre o frio: casi todas son la mortalidad de fondo medida.
    CHECK(w.muertes[C::C_INANICION] + w.muertes[C::C_FRIO] < w.muertes[C::C_FONDO] / 10 + 5);
    // Exito por intento cerca del 26 % medido.
    CHECK(exito > 0.15); CHECK(exito < 0.40);
    CHECK(w.volantones > 0);
    // El rubi: en verano en Norteamerica, en invierno aqui; vuelven individuos.
    CHECK(rubiVerano == 0);
    CHECK(rubiInvierno > 0);
    CHECK(w.idas > 0);
    CHECK(w.regresos > 0);
}

TEST_CASE("Vida: rendimiento -- CPU por tick (8 cerca + N lejos), memoria por individuo y archivo") {
    Campo m; m.lim = 2000; m.b = TerrainGen::BIOME_FOREST;
    C::Mundo w;
    w.diaDelAno = 14.0f;
    double t = 0;
    for (int px = -640; px <= 640; px += 64)
        for (int pz = -640; pz <= 640; pz += 64)
            for (int k = 0; k < 12; ++k) w.actualizar(0.1f, m, 10.0f, (float)px, 11.0f, (float)pz);
    correr(w, m, t, 20.0, 0.0f, 0.0f, 10.0f);
    const size_t N = w.poblacion();
    CHECK(N > 500);
    CHECK(w.aves.size() == (size_t)C::MAX_VIVOS);
    // 10 s de juego a 60 Hz con el jugador quieto en el centro.
    const int cuadros = 600;
    auto t0 = std::chrono::steady_clock::now();
    for (int k = 0; k < cuadros; ++k) w.actualizar(1.0f / 60.0f, m, 10.0f, 0.0f, 11.0f, 0.0f);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / cuadros;
    std::vector<uint8_t> b;
    w.guardar(b);
    MESSAGE("CPU media por cuadro con " << w.aves.size() << " cerca y " << w.lejos.size() << " lejos: " << us
            << " us; memoria por individuo: " << sizeof(C::Ave) << " B (" << N * sizeof(C::Ave) / 1024 << " KiB en total); archivo: "
            << b.size() << " B (" << b.size() / (std::max<size_t>)(1, N) << " B por ave)");
    CHECK(us < 2000.0);                 // muy por debajo de un cuadro
    CHECK(sizeof(C::Ave) < 2048);
    CHECK(b.size() < N * 1024 + 65536);
}

TEST_CASE("Vida: los huevos de la malla del nido (2 por especie que anida)") {
    for (int id : { C::ID_PICO_ANCHO, C::ID_BERILO }) {
        const C::Especie& E = C::especieDe(id);
        CAPTURE(E.id);
        C::Malla M;
        REQUIRE(C::cargarObj(raizV() + "resourcepacks/Modelos/Animales/" + E.carpeta + "/" + E.mallaNido, M));
        std::vector<uint8_t> tag;
        float cen[2][3];
        REQUIRE(C::separarHuevos(M, tag, cen) == 2);
        int n1 = 0, n2 = 0;
        for (uint8_t g : tag) { n1 += g == 1; n2 += g == 2; }
        CHECK(n1 > 0); CHECK(n2 > 0);
        CHECK(n1 + n2 < (int)tag.size());           // y la taza queda
        // Los dos huevos, en sitios distintos y dentro de la taza.
        const float dx = cen[0][0] - cen[1][0], dz = cen[0][2] - cen[1][2];
        CHECK(std::sqrt(dx * dx + dz * dz) > 0.005f);
    }
}

TEST_CASE("Vida: el jugador -- huyen antes si viene deprisa; curiosidad por lo vistoso") {
    CHECK(C::distanciaHuida(0.0f) == doctest::Approx(3.0f));
    CHECK(C::distanciaHuida(8.0f) == doctest::Approx(5.0f));
    // Con una flor en la mano y quieto, alguno se acerca a mirarla.
    Campo m; m.lim = 200;
    C::Mundo w;
    const float alto = 14.0f + C::especieDe(C::ID_BERILO).alturaPercha;
    w.forzar(C::ID_BERILO, true, 6.5f, alto, 0.5f, C::PERCHADO, 0.0f);
    w.aves[0].azucar = 0.9f;
    C::Jugador j; j.x = 0.5f; j.y = 11.0f; j.z = 0.5f; j.vistoso = true;
    bool curioso = false;
    for (int k = 0; k < 6000 && !curioso; ++k) {
        w.actualizar(0.1f, m, 11.0f, j);
        if (!w.aves.empty() && w.aves[0].destino == C::D_JUGADOR && w.aves[0].estado == C::ESTACIONARIO) curioso = true;
    }
    CHECK(curioso);
}

TEST_CASE("Vida: los puestos a mano no tienen tope (2026-12-20) y la poblacion natural si") {
    Campo m; m.lim = 400; m.b = TerrainGen::BIOME_FOREST;
    C::Mundo w;
    w.diaDelAno = 14.0f;
    double t = 0;
    correr(w, m, t, 20.0, 0.0f, 0.0f, 10.0f);              // siembra natural alrededor
    for (int k = 0; k < 30; ++k) REQUIRE(w.soltar(m, C::ID_PICO_ANCHO, 2.5f + (float)(k % 6), 13.0f, 2.5f + (float)(k / 6), 0.0f, 0.0f, 0.0f) >= 0);
    correr(w, m, t, 10.0, 0.0f, 0.0f, 10.5f);
    int aMano = 0, naturales = 0;
    for (const C::Ave& a : w.aves) (a.aMano ? aMano : naturales)++;
    CHECK(aMano == 30);                                     // todos cerca y en detalle
    CHECK(naturales <= C::MAX_VIVOS);                       // los naturales no pasan del tope (los a mano, si)
    // Se aleja: bajan al resumen; vuelve: suben todos otra vez.
    correr(w, m, t, 2.0, 300.0f, 300.0f, 10.5f);
    for (const C::Ave& a : w.aves) CHECK_FALSE(a.aMano);
    correr(w, m, t, 2.0, 0.0f, 0.0f, 10.5f);
    aMano = 0;
    for (const C::Ave& a : w.aves) aMano += a.aMano ? 1 : 0;
    CHECK(aMano == 30);
    // Se guardan como puestos a mano.
    std::vector<uint8_t> b;
    w.guardar(b);
    C::Mundo w2;
    REQUIRE(w2.cargar(b.data(), b.size()));
    int guardados = 0;
    for (const C::Ave& a : w2.lejos) guardados += a.aMano ? 1 : 0;
    CHECK(guardados == 30);
}
