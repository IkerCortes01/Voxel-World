// LA TABLA DE ESPECIES DE COLIBRI Y EL GARGANTA RUBI (Archilochus colubris).
// PEDIDO (2026-12-15): "quiero que implementes un nuevo mob: [colibri garganta
// rubi] y con este texture map".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "fauna/Colibri.h"
#include "fauna/ColibriGargantaRubi.h"
#include "../AI simulator/Mamiferos/Colibris/ColibriGargantaRubiModelo3D.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

namespace C = Colibries;
namespace CGR = Fauna::ColibriGargantaRubi;

namespace {
std::string raizC() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
std::string leerC(const std::string& relativo) {
    std::ifstream f(raizC() + relativo, std::ios::binary);
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
const std::string DIR_GR = "resourcepacks/Modelos/Animales/ColibriGargantaRubi/";

// Un mundo de prueba: pasto plano en y=10, con flores donde se pidan.
struct MundoPrueba : C::IMundo {
    std::map<long long, BlockType> extra;
    int biomaFijo = -1;
    static long long clave(int x, int y, int z) { return ((long long)(x + 50000) << 40) ^ ((long long)(y + 512) << 20) ^ (long long)(z + 50000); }
    BlockType bloque(int x, int y, int z) const override {
        auto it = extra.find(clave(x, y, z));
        if (it != extra.end()) return it->second;
        return y <= 10 ? BLOCK_GRASS : BLOCK_AIR;
    }
    int sueloEn(int x, int z) const override {
        for (int y = 20; y > 0; --y) if (C::solido(bloque(x, y, z))) return y;
        return -1;
    }
    bool cargado(int, int) const override { return true; }
    int bioma(int, int) const override { return biomaFijo; }
    void flor(int x, int z, uint16_t especie) { extra[clave(x, 11, z)] = Compuesto::Flor::crear(especie, Compuesto::Flor::ABIERTA, 0); }
};
// Un prado de flores alrededor del origen, a 16-40 bloques (donde mira el generador).
void prado(MundoPrueba& m, uint16_t especie) {
    for (int x = -40; x <= 40; x += 2)
        for (int z = -40; z <= 40; z += 2) {
            const int d2 = x * x + z * z;
            if (d2 >= 18 * 18 && d2 <= 38 * 38) m.flor(x, z, especie);
        }
}
// LA POBLACION (2026-12-17): los colibries ya no aparecen y desaparecen
// alrededor del jugador: cada celda de 64x64 se SIEMBRA una vez segun sus flores
// y su bioma, y desde ahi viven. Se cuenta la poblacion de varios mundos nuevos
// (semillas distintas) recien sembrados alrededor del jugador.
template <class Mun, class F> void censar(const Mun& m, float dia, int semillas, F&& cada) {
    for (int k = 0; k < semillas; ++k) {
        C::Mundo w; w.diaDelAno = dia; w.rng = (0x9E3779B9u * (uint32_t)(k + 1)) | 1u;
        for (int i = 0; i < 150; ++i) w.actualizar(0.1f, m, 10.0f, 0.0f, 11.0f, 0.0f);
        for (const C::Ave& a : w.aves) cada(a);
        for (const C::Ave& a : w.lejos) cada(a);
    }
}
} // namespace

TEST_CASE("Colibries: la tabla de especies tiene el generico en la 0 y el garganta rubi registrado") {
    CHECK(std::strcmp(C::especieDe(0).id, "generico") == 0);
    REQUIRE(C::ID_GARGANTA_RUBI > 0);
    CHECK(C::buscarEspecie("garganta_rubi") == C::ID_GARGANTA_RUBI);
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    CHECK(std::strcmp(e.cientifico, "Archilochus colubris") == 0);
    // Registrar otra vez el mismo id lo reemplaza, no duplica.
    const int n = C::numEspecies();
    CHECK(C::registrarEspecie(C::especieGargantaRubi()) == C::ID_GARGANTA_RUBI);
    CHECK(C::numEspecies() == n);
    // Indice fuera de rango: el generico (nunca un acceso invalido).
    CHECK(std::strcmp(C::especieDe(250).id, "generico") == 0);
}

TEST_CASE("Colibries: el generico conserva sus numeros de siempre") {
    const C::Especie& g = C::especieDe(0);
    CHECK(g.aleteo == C::Aleteo::ALTERNA_MALLAS);
    CHECK(g.aleteoVisualHz == doctest::Approx(12.0f));
    CHECK(g.velCrucero == doctest::Approx(C::VEL_CRUCERO));
    CHECK(g.radioTerritorio == doctest::Approx(8.0f));
    CHECK_FALSE(g.migratoria);
    CHECK(g.cazaPorMinuto == 0.0f);
    CHECK_FALSE(g.retrocedeDeLaFlor);
    CHECK(std::strcmp(g.mallas[C::P_PERCHADO], "colibri_perchado.obj") == 0);
    CHECK(std::strcmp(g.macho.atlas, "colibri_atlas.png") == 0);
}

TEST_CASE("Garganta rubi: parametros de la especie (ficha del usuario)") {
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    // 55-75 aletazos por segundo: documentados, y dibujados como borron.
    CHECK(e.aleteoRealMinHz == doctest::Approx(55.0f));
    CHECK(e.aleteoRealMaxHz == doctest::Approx(75.0f));
    CHECK(e.aleteo == C::Aleteo::BORRON);
    // Frena en seco y vuela hacia atras/de lado: mas agil que el generico.
    CHECK(e.frenado > C::especieDe(0).frenado);
    CHECK(e.agilidad > C::especieDe(0).agilidad);
    CHECK(e.retrocedeDeLaFlor);
    CHECK(e.cazaPorMinuto > 0.0f);
    // Prefiere las flores rojas/naranjas.
    CHECK(e.preferenciaFlor[Compuesto::Flor::NOCHEBUENA] > e.preferenciaFlor[Compuesto::Flor::COSMOS]);
    CHECK(e.preferenciaFlor[Compuesto::Flor::DALIA] > e.preferenciaFlor[Compuesto::Flor::COSMOS]);
    CHECK(C::calidadPara(e, Compuesto::Flor::crear(Compuesto::Flor::NOCHEBUENA, Compuesto::Flor::ABIERTA, 0)) >
          C::calidadPara(e, Compuesto::Flor::crear(Compuesto::Flor::COSMOS, Compuesto::Flor::ABIERTA, 0)));
    // En Mexico inverna: no anida.
    CHECK(e.migratoria);
    CHECK_FALSE(e.anidaEnMexico);
    CHECK(std::strlen(e.mallaNido) > 0);
    // Habitat: no en los pinares altos ni en los picos.
    CHECK(C::habitatAdmite(e, TerrainGen::BIOME_FOREST));
    CHECK_FALSE(C::habitatAdmite(e, TerrainGen::BIOME_MOUNTAIN_PEAKS));
    CHECK_FALSE(C::habitatAdmite(e, TerrainGen::BIOME_OCOTAL_BLANCO));
}

TEST_CASE("Garganta rubi: dimorfismo (atlas, iridiscencia y tamano por sexo)") {
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    CHECK(std::strcmp(e.macho.atlas, e.hembra.atlas) != 0);
    // La gorguera del macho: roja con sol, casi NEGRA a contraluz.
    CHECK(e.macho.gorguera.activa);
    CHECK(e.macho.gorguera.sol[0] > 1.0f);
    CHECK(e.macho.gorguera.sombra[0] < 0.25f);
    CHECK(e.macho.gorguera.sol[0] > e.macho.gorguera.sol[2]);   // rojo, no azul
    // La hembra no tiene gorguera; las dos tienen el dorso verde metalico.
    CHECK_FALSE(e.hembra.gorguera.activa);
    CHECK(e.hembra.dorso.activa);
    CHECK(e.macho.dorso.sol[1] > e.macho.dorso.sol[0]);         // verde
    // La hembra es algo mayor (MEDIDO: 3,8 g contra 3,4 g).
    CHECK(e.hembra.escala > e.macho.escala);
}

TEST_CASE("Garganta rubi: la migracion sigue el calendario (invernante en Mexico)") {
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    CHECK(C::presencia(e, 14.0f) == doctest::Approx(1.0f));     // 15 de enero
    CHECK(C::presencia(e, 335.0f) == doctest::Approx(1.0f));    // 1 de diciembre
    CHECK(C::presencia(e, 181.0f) == 0.0f);                     // 1 de julio: anida en Norteamerica
    CHECK(C::presencia(e, 140.0f) == 0.0f);                     // 20 de mayo
    const float abril = C::presencia(e, 90.0f);                 // se estan yendo
    CHECK(abril > 0.0f); CHECK(abril < 1.0f);
    const float octubre = C::presencia(e, 270.0f);              // estan llegando
    CHECK(octubre > 0.0f); CHECK(octubre < 1.0f);
    // Sin calendario (-1), o residente: siempre.
    CHECK(C::presencia(e, -1.0f) == 1.0f);
    CHECK(C::presencia(C::especieDe(0), 181.0f) == 1.0f);
    // El mundo nuevo empieza en invierno.
    CHECK(C::presencia(e, C::diaDelAnoDeJuego(0.0)) == doctest::Approx(1.0f));
    // El calendario va x8 (FACTOR_DEMOGRAFICO): un ano = 365/8 dias de juego.
    CHECK(C::diaDelAnoDeJuego(C::DIAS_ANO_JUEGO + 10.0) == doctest::Approx(C::diaDelAnoDeJuego(10.0)).epsilon(1e-4));
    CHECK(C::diaDelAnoDeJuego(1.0) == doctest::Approx(std::fmod(C::DIA_INICIAL + 8.0, 365.0)));
}

TEST_CASE("Colibries: reglas de poblacion por estacion, habitat y flores") {
    auto contar = [](float dia, int bioma, bool flores) {
        MundoPrueba m; m.biomaFijo = bioma;
        if (flores) prado(m, Compuesto::Flor::NOCHEBUENA);
        int rubi = 0, otros = 0;
        censar(m, dia, 12, [&](const C::Ave& a) { (a.especie == (uint8_t)C::ID_GARGANTA_RUBI ? rubi : otros)++; });
        return std::pair<int, int>(rubi, otros);
    };
    // Invierno, bosque, con flores: hay de los dos.
    auto inv = contar(14.0f, TerrainGen::BIOME_FOREST, true);
    CHECK(inv.first > 0);
    CHECK(inv.second > 0);
    // Verano: ningun garganta rubi en Mexico (esta anidando en Norteamerica).
    auto ver = contar(181.0f, TerrainGen::BIOME_FOREST, true);
    CHECK(ver.first == 0);
    CHECK(ver.second > 0);
    // Pinar alto: fuera de su habitat.
    auto pin = contar(14.0f, TerrainGen::BIOME_OCOTAL_BLANCO, true);
    CHECK(pin.first == 0);
    // Sin flores no hay NINGUN colibri (regla dura).
    auto sin = contar(14.0f, TerrainGen::BIOME_FOREST, false);
    CHECK(sin.first == 0);
    CHECK(sin.second == 0);
}

TEST_CASE("Colibries: de noche duermen (no desaparecen) y los hay de los dos sexos") {
    MundoPrueba m; prado(m, Compuesto::Flor::DALIA); m.biomaFijo = TerrainGen::BIOME_PLAINS;
    C::Mundo w; w.diaDelAno = 14.0f;
    for (int i = 0; i < 300; ++i) w.actualizar(0.1f, m, 23.0f, 0.0f, 11.0f, 0.0f);
    REQUIRE_FALSE(w.aves.empty());
    for (const C::Ave& a : w.aves) {
        CHECK_FALSE(C::estadoDeVuelo(a.estado));
        CHECK((a.dormido || a.estado == C::TORPOR));
    }
    // Al amanecer siguen siendo los mismos individuos: no se borran ni se crean.
    std::map<uint32_t, int> antes;
    for (const C::Ave& a : w.aves) antes[a.ident] = 1;
    for (const C::Ave& a : w.lejos) antes[a.ident] = 1;
    for (int i = 0; i < 600; ++i) w.actualizar(0.1f, m, 9.0f, 0.0f, 11.0f, 0.0f);
    int siguen = 0;
    for (const C::Ave& a : w.aves) siguen += antes.count(a.ident) ? 1 : 0;
    for (const C::Ave& a : w.lejos) siguen += antes.count(a.ident) ? 1 : 0;
    CHECK(siguen >= (int)antes.size() * 9 / 10);
    int machos = 0, hembras = 0;
    censar(m, 14.0f, 12, [&](const C::Ave& a) { (a.macho ? machos : hembras)++; });
    CHECK(machos > 0);
    CHECK(hembras > 0);
}

TEST_CASE("Garganta rubi: caza al vuelo desde la percha y retroceso al dejar la flor") {
    MundoPrueba m; m.biomaFijo = TerrainGen::BIOME_FOREST;
    for (int x = -3; x <= 3; ++x) m.flor(x, 30, Compuesto::Flor::NOCHEBUENA);
    C::Mundo w; w.diaDelAno = 14.0f;
    const int gr = C::ID_GARGANTA_RUBI;
    // Posado y saciado: sin flores que le urjan, sale a cazar.
    w.forzar(gr, true, 0.5f, 12.05f, 30.5f, C::PERCHADO, 0.0f);
    w.aves[0].azucar = 0.95f; w.aves[0].duracion = 1e9f;
    bool cazo = false;
    for (int i = 0; i < 3000 && !cazo; ++i) {
        w.actualizar(0.05f, m, 10.0f, 0.0f, 11.0f, 0.0f);
        if (!w.aves.empty() && w.aves[0].estado == C::CAZA) cazo = true;
    }
    CHECK(cazo);
    // Cerniendo en una flor: al terminar se aparta HACIA ATRAS sin girar.
    w.aves.clear();
    w.forzar(gr, false, 0.5f, 12.0f, 29.6f, C::ESTACIONARIO, 0.0f);
    C::Ave& a = w.aves[0];
    a.memoria[0] = { 0, 11, 30, 1.5f, -1e9 }; a.nMemoria = 1; a.florObjetivo = 0;
    a.tx = a.x; a.ty = a.y; a.tz = a.z; a.duracion = 0.5f; a.azucar = 0.95f;
    bool retrocedio = false; float zIni = 0, yawIni = 0;
    for (int i = 0; i < 200; ++i) {
        w.actualizar(0.05f, m, 10.0f, 0.0f, 11.0f, 0.0f);
        if (w.aves.empty()) break;
        const C::Ave& b = w.aves[0];
        if (b.estado == C::RETROCESO) {
            if (!retrocedio) { retrocedio = true; zIni = b.z; yawIni = b.yaw; }
            else {
                // la flor esta en +Z: se aleja hacia -Z y sigue mirandola
                CHECK(b.z <= zIni + 1e-4f);
                CHECK(b.yaw == doctest::Approx(yawIni));
            }
        }
    }
    CHECK(retrocedio);
}

TEST_CASE("Garganta rubi: el modelo 3D (medidas, ligereza y piezas)") {
    // Largo dentro de lo medido (7-9,5 cm), alas que no pasan la cola.
    CHECK(CGR::LARGO_MODELO_M >= 0.070f);
    CHECK(CGR::LARGO_MODELO_M <= 0.095f);
    for (int p = 0; p < (int)CGR::Postura::CUENTA; ++p) {
        const auto tris = CGR::generar((CGR::Postura)p);
        INFO("postura " << p);
        CHECK(tris.size() >= 400);
        CHECK(tris.size() <= 1200);      // ligero: cientos de triangulos
        int borron = 0; float minZ = 1, maxZ = -1;
        for (const auto& t : tris) {
            if (t.pase == CGR::BORRON) ++borron;
            for (const auto& v : t.v) {
                CHECK(v.uv[0] >= 0.0f); CHECK(v.uv[0] <= 1.0f);
                CHECK(v.uv[1] >= 0.0f); CHECK(v.uv[1] <= 1.0f);
                if (v.p[2] < minZ) minZ = v.p[2];
                if (v.p[2] > maxZ) maxZ = v.p[2];
            }
        }
        const bool vuela = p == (int)CGR::Postura::VUELO_ESTACIONARIO || p == (int)CGR::Postura::VUELO_DIRECCIONAL;
        CHECK((borron > 0) == vuela);    // el borron de las alas, solo en vuelo
        CHECK((maxZ - minZ) / CGR::LADO_BLOQUE_M < 0.25f);
    }
    // La gorguera tiene pesos en la cabeza (para la iridiscencia).
    const auto per = CGR::generar(CGR::Postura::PERCHADO);
    int conGorguera = 0;
    for (const auto& t : per) for (const auto& v : t.v) if (v.wGorguera > 0.5f) ++conGorguera;
    CHECK(conGorguera > 30);
    // El nido: copa con dos huevos.
    CHECK(CGR::generarNido().size() > 100);
}

TEST_CASE("Garganta rubi: las mallas del disco son las que genera el modelo y cargan") {
    for (int p = 0; p < (int)CGR::Postura::CUENTA; ++p) {
        const auto postura = (CGR::Postura)p;
        const std::string ruta = raizC() + DIR_GR + CGR::nombreArchivo(postura);
        INFO(ruta);
        C::Malla m;
        REQUIRE(C::cargarObj(ruta, m));
        const auto tris = CGR::generar(postura);
        CHECK(m.triangulos() == tris.size());   // si cambia el modelo hay que re-exportar
        CHECK(m.n.size() == m.triangulos() * 9);
        CHECK(m.w.size() == m.triangulos() * 6);
        CHECK(m.borron.size() == m.triangulos());
        // primer vertice: el mismo (en bloques)
        CHECK(m.v[0] == doctest::Approx(tris[0].v[0].p[0] / C::LADO_BLOQUE_M).epsilon(0.001));
        CHECK(m.v[2] == doctest::Approx(tris[0].v[0].p[2] / C::LADO_BLOQUE_M).epsilon(0.001));
    }
    // Las mallas declaradas en la tabla existen.
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    for (int p = 0; p < C::N_POSES; ++p) CHECK_FALSE(leerC(DIR_GR + e.mallas[p]).empty());
    CHECK_FALSE(leerC(DIR_GR + e.mallaNido).empty());
    // El cargador sigue leyendo los OBJ del generico (sin pesos ni grupos).
    C::Malla g;
    REQUIRE(C::cargarObj(raizC() + "resourcepacks/Modelos/Animales/Colibri/colibri_perchado.obj", g));
    CHECK(g.triangulos() > 100);
    for (uint8_t b : g.borron) CHECK(b == 0);
}

TEST_CASE("Garganta rubi: los atlas (macho y hembra) son PNG de 1024 con las islas esperadas") {
    const C::Especie& e = C::especieDe(C::ID_GARGANTA_RUBI);
    for (const char* atlas : { e.macho.atlas, e.hembra.atlas }) {
        const std::string png = leerC(DIR_GR + atlas);
        INFO(atlas);
        REQUIRE(png.size() > 100000);
        CHECK(png.compare(1, 3, "PNG") == 0);
        // ancho y alto (IHDR, big endian)
        auto be32 = [&](size_t o) { return ((unsigned)(unsigned char)png[o] << 24) | ((unsigned)(unsigned char)png[o + 1] << 16) |
                                           ((unsigned)(unsigned char)png[o + 2] << 8) | (unsigned)(unsigned char)png[o + 3]; };
        CHECK(be32(16) == 1024u);
        CHECK(be32(20) == 1024u);
    }
    const std::string js = leerC(DIR_GR + "garganta_rubi_atlas.json");
    REQUIRE_FALSE(js.empty());
    for (const char* isla : { "\"cuerpo\"", "\"cabeza\"", "\"ala\"", "\"ala_plegada\"", "\"borron\"", "\"cola\"", "\"pico\"", "\"pata\"", "\"nido\"", "\"huevo\"" }) {
        INFO(isla);
        CHECK(js.find(isla) != std::string::npos);
    }
    // Las islas del atlas no se solapan (la prueba de alfa mostraria la vecina).
    using namespace CGR::AtlasGenerado;
    const Isla I[] = { CUERPO, CABEZA, ALA, ALA_PLEGADA, BORRON, COLA, PICO, PATA, NIDO, HUEVO };
    const int n = (int)(sizeof(I) / sizeof(I[0]));
    for (int i = 0; i < n; ++i) {
        CHECK(I[i].ax >= 0); CHECK(I[i].ay >= 0);
        CHECK(I[i].ax + I[i].aw <= LADO_PX); CHECK(I[i].ay + I[i].ah <= LADO_PX);
        for (int j = i + 1; j < n; ++j) {
            const bool solapan = I[i].ax < I[j].ax + I[j].aw && I[j].ax < I[i].ax + I[i].aw &&
                                 I[i].ay < I[j].ay + I[j].ah && I[j].ay < I[i].ay + I[i].ah;
            CHECK_FALSE(solapan);
        }
    }
}

TEST_CASE("Colibries: main.cpp dibuja por especie y sexo, con borron e iridiscencia") {
    const std::string src = FuenteMotor::con(leerC);
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("#include \"fauna/ColibriGargantaRubi.h\"") != std::string::npos);
    CHECK(src.find("struct RecursosColibri") != std::string::npos);
    CHECK(src.find("Colibries::aspectoDe(E, a.macho)") != std::string::npos);
    CHECK(src.find("Colibries::Aleteo::BORRON") != std::string::npos);
    CHECK(src.find("Colibries::direccionDelSol(") != std::string::npos);
    CHECK(src.find("colibries.diaDelAno") != std::string::npos);
    CHECK(src.find("GetBiomeAt(x, z)") != std::string::npos);
}

TEST_CASE("Colibries: potencia del brillo (productos con exponente entero)") {
    CHECK(C::potencia(0.5f, 3.0f) == doctest::Approx(0.125f));
    CHECK(C::potencia(0.7f, 0.0f) == doctest::Approx(1.0f));
    CHECK(C::potencia(0.81f, 0.5f) == doctest::Approx(0.9f));   // no entero: std::pow
    CHECK(C::potencia(0.0f, 2.0f) == 0.0f);
}
