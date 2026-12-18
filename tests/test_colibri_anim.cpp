// ============================================================================
// ⭐ ANIMACIONES Y SONIDOS DE LOS COLIBRIES
// ============================================================================
// PEDIDO (2026-12-17): "DALE ANIMACIONES Y SONIDOS A LOS COLIBRIS". Del
// encargo, los tests de lo nuevo: estados -> animacion, continuidad sin
// saltos, limites de voces, distancia de audicion y determinismo de la
// sintesis. fauna/ColibriAnim.h y audio/ColibriSonido.h son puros (sin GL ni
// Windows): se prueban sin abrir el audio.
// ============================================================================
#include <doctest/doctest.h>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "fauna/Colibri.h"
#include "fauna/ColibriAnim.h"
#include "fauna/ColibriGargantaRubi.h"
#include "fauna/ColibriPicoAncho.h"
#include "fauna/ColibriBerilo.h"
#include "audio/ColibriSonido.h"

namespace C = Colibries;

namespace {
std::string raizA() {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    return r;
}
struct MundoVacio : C::IMundo {
    BlockType bloque(int, int y, int) const override { return y <= 0 ? BLOCK_GRASS : BLOCK_AIR; }
    int sueloEn(int, int) const override { return 0; }
    bool cargado(int, int) const override { return true; }
};
const char* jsonDe(int id) {
    if (id == C::ID_GARGANTA_RUBI) return "garganta_rubi_atlas.json";
    if (id == C::ID_PICO_ANCHO) return "pico_ancho_atlas.json";
    return "berilo_atlas.json";
}
struct Especimen {
    C::Malla mallas[C::N_POSES];
    C::Rig rigs[C::N_POSES];
    C::Islas islas;
    C::CartaAla carta[2];
};
bool cargar(int id, Especimen& s) {
    const C::Especie& E = C::especieDe(id);
    const std::string base = raizA() + "resourcepacks/Modelos/Animales/" + E.carpeta + "/";
    if (!C::cargarIslas(base + jsonDe(id), s.islas)) return false;
    for (int p = 0; p < C::N_POSES; ++p) {
        if (!C::cargarObj(base + E.mallas[p], s.mallas[p])) return false;
        C::construirRig(s.mallas[p], &s.islas, s.rigs[p]);
    }
    C::ajustarHombros(s.rigs, E.anim);
    for (int l = 0; l < 2; ++l) s.carta[l] = C::construirCarta(s.islas, l, E.anim.largoAlaM / C::LADO_BLOQUE_M);
    return true;
}
// Un ave suelta (sin Mundo) en un estado.
C::Ave ave(int especie, bool macho, C::Estado e, uint32_t ident = 7) {
    C::Ave a;
    a.x = a.y = a.z = 10.0f; a.percheX = a.percheY = a.percheZ = 10.0f;
    a.azar = 99u; a.fase = 0.5f; a.especie = (uint8_t)especie; a.macho = macho; a.ident = ident;
    a.estado = e; a.florObjetivo = -1;
    return a;
}
void correr(C::Ave& a, float seg, float dt = 1.0f / 60.0f) {
    const C::Especie& E = C::especieDe(a.especie);
    for (float t = 0; t < seg; t += dt) { a.tEstado += dt; C::animar(a, E, dt); }
}
// Posicion dibujada (marco del yaw) de un vertice con su pieza y peso.
void posar(const C::Malla& M, const C::Rig& R, const C::PoseDibujo& D, size_t iv, float* o) {
    const float* p = &M.v[iv * 5];
    float q[3] = { p[0], p[1], p[2] };
    const uint8_t pz = R.piezaV[iv];
    const float w = R.pesoV[iv];
    if (w > 0.0f && !D.identidad[pz]) {
        float r[3]; D.rel[pz].aplicar(p, r);
        for (int e = 0; e < 3; ++e) q[e] = p[e] + (r[e] - p[e]) * w;
    }
    D.G.aplicar(q, o);
}
// Centroide dibujado de la cabeza (sin importar la malla).
void centroCabeza(const Especimen& s, const C::Ave& a, float* c) {
    const C::Especie& E = C::especieDe(a.especie);
    C::PoseDibujo D;
    C::prepararDibujo(a, E, a.anim.pose, s.rigs, true, D);
    const C::Malla& M = s.mallas[D.malla];
    const C::Rig& R = s.rigs[D.malla];
    double acc[3] = { 0, 0, 0 }; int n = 0;
    for (size_t t = 0; t < M.triangulos(); ++t) {
        if (R.pieza[t] != C::PZ_CABEZA) continue;
        for (int k = 0; k < 3; ++k) { float o[3]; posar(M, R, D, t * 3 + k, o); acc[0] += o[0]; acc[1] += o[1]; acc[2] += o[2]; ++n; }
    }
    for (int e = 0; e < 3; ++e) c[e] = n ? (float)(acc[e] / n) : 0.0f;
}
} // namespace

TEST_CASE("Colibri anim: valores por defecto neutros y los de cada especie") {
    C::Especie neutra;
    CHECK(neutra.anim.cortejo == C::Cortejo::NINGUNO);
    CHECK(neutra.anim.amplitudGrados == doctest::Approx(111.0f));   // MEDIDO (S. rufus)
    CHECK(neutra.anim.planoCernido == doctest::Approx(15.0f));
    CHECK(neutra.sonido.silbidoMacho == 0.0f);
    CHECK(C::aleteoBaseHz(neutra, true) == doctest::Approx(45.0f));  // sin dato: 45
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    CHECK(C::aleteoBaseHz(R, false) == doctest::Approx(53.0f));
    CHECK(C::aleteoBaseHz(R, true) == doctest::Approx(53.0f * 1.15f));
    CHECK(C::aleteoBaseHz(R, true) >= R.aleteoRealMinHz);
    CHECK(C::aleteoBaseHz(R, true) <= R.aleteoRealMaxHz);
    const C::Especie& B = C::especieDe(C::ID_BERILO);
    CHECK(C::aleteoBaseHz(B, true) == doctest::Approx(40.0f));       // medio de 35-45
    CHECK(B.sonido.chipZumbido > 0.5f);                              // "dzzzzir": aspero
    CHECK(C::especieDe(C::ID_PICO_ANCHO).anim.cortejo == C::Cortejo::PENDULO);
    CHECK(R.anim.cortejo == C::Cortejo::U);
}

TEST_CASE("Colibri anim: temporada de cortejo solo si anida en Mexico") {
    C::Mundo m;
    const C::Especie& PA = C::especieDe(C::ID_PICO_ANCHO);
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    m.diaDelAno = 100.0f;
    CHECK(m.temporadaDeCortejo(PA));
    CHECK_FALSE(m.temporadaDeCortejo(R));      // invernante: no anida aqui
    m.diaDelAno = 300.0f;
    CHECK_FALSE(m.temporadaDeCortejo(PA));
    CHECK_FALSE(m.temporadaDeCortejo(C::especieDe(C::ID_BERILO)));   // sin despliegue documentado
}

TEST_CASE("Colibri anim: rig por islas en las mallas de las tres especies") {
    for (int id : { (int)C::ID_GARGANTA_RUBI, (int)C::ID_PICO_ANCHO, (int)C::ID_BERILO }) {
        Especimen s;
        INFO(C::especieDe(id).id);
        REQUIRE(cargar(id, s));
        CHECK(s.carta[0].ok);
        CHECK(s.carta[1].ok);
        for (int p = 0; p < C::N_POSES; ++p) {
            const C::Rig& r = s.rigs[p];
            CHECK(r.n[C::PZ_CABEZA] > 50);
            CHECK(r.n[C::PZ_CUERPO] > 100);
            // la cola se puede mover: con isla propia o fundida en el tronco
            CHECK((r.n[C::PZ_COLA] > 0 || r.colaDelTronco));
            const bool vuelo = p == C::P_ESTACIONARIO || p == C::P_DIRECCIONAL;
            CHECK((r.n[C::PZ_BORRON] > 0) == vuelo);
            if (!vuelo) CHECK(r.n[C::PZ_PATAS] > 0);
            // hombros en espejo y por delante de la cola
            CHECK(r.hombro[0][0] > 0.0f);
            CHECK(r.hombro[1][0] < 0.0f);
            CHECK(std::fabs(r.hombro[0][0] + r.hombro[1][0]) < 0.01f);
            CHECK(r.hombro[0][2] > r.colaRaiz[2]);
            // el cuello entre la cabeza y la cola
            CHECK(r.cuello[2] > r.colaRaiz[2]);
        }
    }
}

TEST_CASE("Colibri anim: cada estado lleva a su postura") {
    const int R = C::ID_GARGANTA_RUBI;
    const C::Especie& E = C::especieDe(R);
    {   // posado: alas quietas, patas abajo
        C::Ave a = ave(R, true, C::PERCHADO); correr(a, 2.0f);
        CHECK(a.anim.alas.x < 0.05f);
        CHECK(a.anim.patas.x > 0.95f);
        CHECK(a.anim.pose == C::P_PERCHADO);
        CHECK(a.anim.cabeceo.x == doctest::Approx(E.anim.cabeceoMalla[C::P_PERCHADO]).epsilon(0.1));
    }
    {   // cerniendo: alas batiendo a su frecuencia, cola abierta, patas recogidas
        C::Ave a = ave(R, false, C::ESTACIONARIO); correr(a, 2.0f);
        CHECK(a.anim.alas.x > 0.95f);
        CHECK(a.anim.patas.x < 0.05f);
        CHECK(a.anim.colaAbre.x > 0.55f);
        CHECK(a.anim.pose == C::P_ESTACIONARIO);
        CHECK(a.anim.hz == doctest::Approx(53.0f).epsilon(0.01));
        CHECK(a.anim.amplitud == doctest::Approx(111.0f).epsilon(0.02));
        CHECK(a.anim.plano < 20.0f);
    }
    {   // torpor: plumaje esponjado
        C::Ave a = ave(R, false, C::TORPOR); a.anim.iniciada = false;
        a.estado = C::PERCHADO; correr(a, 1.0f);
        a.estado = C::TORPOR; correr(a, 6.0f);
        CHECK(a.anim.ahuecado.x > 1.08f);
        CHECK(a.anim.pose == C::P_TORPOR);
    }
    {   // persecucion: cola abierta, aleteo mas rapido, parloteo; el macho abre la gorguera
        C::Ave a = ave(R, true, C::PERCHADO); correr(a, 0.5f);
        a.estado = C::PERSECUCION; a.vx = 8.0f; correr(a, 1.0f);
        CHECK(a.anim.colaAbre.x > 0.8f);
        CHECK(a.anim.hz > C::aleteoBaseHz(E, true) * 1.05f);
        CHECK(a.anim.evento == (uint8_t)Audio::Llamada::PARLOTEO);
        CHECK(a.anim.gorguera.x > 0.4f);
        CHECK(a.anim.pose == C::P_DIRECCIONAL);
    }
    {   // huida: alarma
        C::Ave a = ave(R, false, C::PERCHADO); correr(a, 0.5f); a.anim.evento = 0;
        a.estado = C::HUIDA; correr(a, 0.1f);
        CHECK(a.anim.evento == (uint8_t)Audio::Llamada::ALARMA);
    }
    {   // viraje: alabea hacia dentro de la curva (giro a +X: baja el lado +X)
        C::Ave a = ave(R, false, C::DIRECCIONAL); a.vz = 8.0f; correr(a, 0.5f);
        for (int i = 0; i < 40; ++i) { a.yaw += 0.04f; correr(a, 1.0f / 60.0f); }
        CHECK(a.anim.alabeo.x > 15.0f);
    }
    {   // libando: el pico entra y sale (desplazamiento visual adelante)
        C::Ave a = ave(R, false, C::ESTACIONARIO); a.florObjetivo = 0;
        float mn = 1, mx = -1;
        for (int i = 0; i < 240; ++i) { correr(a, 1.0f / 60.0f); if (i > 90) { mn = (std::min)(mn, a.anim.pico.x); mx = (std::max)(mx, a.anim.pico.x); } }
        CHECK(mn > 0.0f);
        CHECK(mx - mn > 0.008f);
    }
}

TEST_CASE("Colibri anim: gestos de posado (acicalarse, estirar, sacudir) y vigilancia") {
    C::Ave a = ave(C::ID_PICO_ANCHO, true, C::PERCHADO);
    bool vistos[4] = {};
    float yawMin = 0, yawMax = 0;
    for (int i = 0; i < 60 * 600; ++i) {
        correr(a, 1.0f / 60.0f);
        vistos[(int)a.anim.gesto] = true;
        yawMin = (std::min)(yawMin, a.anim.cabezaYaw.x); yawMax = (std::max)(yawMax, a.anim.cabezaYaw.x);
    }
    CHECK(vistos[(int)C::Gesto::ACICALAR]);
    CHECK(vistos[(int)C::Gesto::ESTIRAR_ALA]);
    CHECK(vistos[(int)C::Gesto::SACUDIR]);
    CHECK(yawMax - yawMin > 120.0f);   // mira a un lado y a otro
}

TEST_CASE("Colibri anim: continuidad, sin saltos al cambiar de estado ni de malla") {
    Especimen s;
    REQUIRE(cargar(C::ID_GARGANTA_RUBI, s));
    const C::Especie& E = C::especieDe(C::ID_GARGANTA_RUBI);
    C::Ave a = ave(C::ID_GARGANTA_RUBI, true, C::PERCHADO);
    const C::Estado ciclo[] = { C::PERCHADO, C::DIRECCIONAL, C::ESTACIONARIO, C::PERSECUCION, C::DIRECCIONAL,
                                C::PERCHADO, C::TORPOR, C::PERCHADO, C::CAZA, C::ESTACIONARIO, C::PERCHADO };
    const float dt = 1.0f / 60.0f;
    C::animar(a, E, dt);   // el primer cuadro arranca los muelles en la postura horneada
    float prev[3]; centroCabeza(s, a, prev);
    C::Animacion ant = a.anim;
    float maxCab = 0, maxAla = 0, maxCabeza = 0, maxSalto = 0, maxSaltoMalla = 0;
    int cambiosMalla = 0;
    uint8_t mallaAnt = a.anim.pose;
    for (C::Estado e : ciclo) {
        a.estado = e; a.tEstado = 0;
        const bool rapido = e == C::DIRECCIONAL || e == C::PERSECUCION || e == C::CAZA;
        for (int i = 0; i < 90; ++i) {
            // la velocidad cambia como la de la IA: con agilidad, no de golpe
            const float vObj = rapido ? 9.0f : 0.0f;
            a.vz += (vObj - a.vz) * (1.0f - std::exp(-E.agilidad * dt));
            a.tEstado += dt;
            C::animar(a, E, dt);
            maxCab = (std::max)(maxCab, std::fabs(a.anim.cabeceo.x - ant.cabeceo.x));
            maxAla = (std::max)(maxAla, std::fabs(a.anim.alabeo.x - ant.alabeo.x));
            maxCabeza = (std::max)(maxCabeza, std::fabs(a.anim.cabezaPitch.x - ant.cabezaPitch.x));
            float c[3]; centroCabeza(s, a, c);
            const float salto = std::sqrt((c[0] - prev[0]) * (c[0] - prev[0]) + (c[1] - prev[1]) * (c[1] - prev[1]) + (c[2] - prev[2]) * (c[2] - prev[2]));
            maxSalto = (std::max)(maxSalto, salto);
            if (a.anim.mezclaPose < 1.0f) maxSaltoMalla = (std::max)(maxSaltoMalla, salto);
            if (a.anim.pose != mallaAnt) { ++cambiosMalla; mallaAnt = a.anim.pose; }
            for (int k = 0; k < 3; ++k) prev[k] = c[k];
            ant = a.anim;
        }
    }
    MESSAGE("max por cuadro: cabeceo " << maxCab << " grados, alabeo " << maxAla << ", cabeza " << maxCabeza
            << "; centro de la cabeza " << maxSalto * C::LADO_BLOQUE_M * 1000.0f << " mm (al cambiar de malla " << maxSaltoMalla * C::LADO_BLOQUE_M * 1000.0f << " mm); cambios de malla " << cambiosMalla);
    CHECK(cambiosMalla >= 6);
    CHECK(maxCab < 3.0f);          // a 60 FPS: ni un tiron
    CHECK(maxAla < 6.0f);
    CHECK(maxCabeza < 6.0f);       // los giros de cabeza son rapidos a proposito (~0,1 s)
    // Al cambiar de malla el centro de la cabeza no salta mas de 4 mm por cuadro
    // (la cabeza mide ~13 mm; sin la mezcla de mallas saltaba hasta 10 mm en el
    // torpor). Los giros de vigilancia SI son rapidos (~0,1 s, como los reales):
    // hasta 6 mm por cuadro a 60 FPS.
    CHECK(maxSaltoMalla * C::LADO_BLOQUE_M < 0.004f);
    CHECK(maxSalto * C::LADO_BLOQUE_M < 0.006f);
}

TEST_CASE("Colibri anim: el ala traza un ocho y el aleteo se submuestrea sin aliasing") {
    Especimen s;
    REQUIRE(cargar(C::ID_GARGANTA_RUBI, s));
    const C::Especie& E = C::especieDe(C::ID_GARGANTA_RUBI);
    C::Ave a = ave(C::ID_GARGANTA_RUBI, false, C::ESTACIONARIO);
    correr(a, 1.0f);
    C::PoseDibujo D;
    C::prepararDibujo(a, E, a.anim.pose, s.rigs, true, D);
    REQUIRE(D.alasQueSeMueven);
    CHECK(D.ocultar[C::PZ_ALA_IZQ]);
    // La punta (la esquina mas lejana del hombro) a lo largo de un ciclo.
    int qPunta = 0;
    for (int q = 1; q < 4; ++q) if (s.carta[0].a[q] > s.carta[0].a[qPunta]) qPunta = q;
    float yMin = 1e9f, yMax = -1e9f, zMin = 1e9f, zMax = -1e9f;
    int crucesY = 0;
    const int N = 64;
    std::vector<float> ys;
    for (int i = 0; i <= N; ++i) {
        float v[20];
        C::alaQueBate(a, E, s.rigs[D.malla], s.carta[0], D, 0, (float)i / N, v);
        float w[3]; D.G.aplicar(v + qPunta * 5, w);
        yMin = (std::min)(yMin, w[1]); yMax = (std::max)(yMax, w[1]);
        zMin = (std::min)(zMin, w[2]); zMax = (std::max)(zMax, w[2]);
        ys.push_back(w[1]);
    }
    // la punta barre adelante y atras (amplitud ~111 grados)...
    CHECK((zMax - zMin) * C::LADO_BLOQUE_M > 0.04f);
    // ...y sube y baja DOS veces por ciclo (el ocho)
    float media = 0; for (float y : ys) media += y; media /= (float)ys.size();
    for (size_t i = 1; i < ys.size(); ++i) { if ((ys[i] - media) * (ys[i - 1] - media) < 0) ++crucesY; }
    CHECK(crucesY >= 3);
    // A 60 FPS (53 Hz) el paso visual por cuadro es medio ciclo +-0,11: nunca lento.
    for (float fps : { 30.0f, 60.0f, 75.0f, 120.0f, 144.0f }) {
        C::Ave b = ave(C::ID_GARGANTA_RUBI, false, C::ESTACIONARIO);
        correr(b, 1.0f, 1.0f / fps);
        INFO(fps);
        CHECK(b.anim.pasoVisual >= 0.38f);
        CHECK(b.anim.pasoVisual <= 0.62f);
    }
    // En camara lenta (paso < 1/4 de ciclo) la fase es la real.
    C::Ave c = ave(C::ID_GARGANTA_RUBI, false, C::ESTACIONARIO);
    correr(c, 1.0f, 0.002f);
    CHECK(c.anim.pasoVisual == doctest::Approx(c.anim.hz * 0.002f).epsilon(0.01));
}

TEST_CASE("Colibri anim: el cortejo del macho traza el arco delante de la hembra") {
    MundoVacio mv;
    C::Mundo m;
    const int PA = C::ID_PICO_ANCHO;
    const C::Especie& E = C::especieDe(PA);
    const int h = m.forzar(PA, false, 20.5f, 3.0f, 20.5f, C::PERCHADO, 0.0f);
    const int ma = m.forzar(PA, true, 22.0f, 3.5f, 20.5f, C::ESTACIONARIO, 0.0f);
    m.forzarCortejo(ma, h, 30.0f);
    float latMin = 1e9f, latMax = -1e9f, yMin = 1e9f, yMax = -1e9f;
    int eventos = 0;
    for (int i = 0; i < 60 * 8; ++i) {
        m.actualizar(1.0f / 60.0f, mv, 12.0f, 30.0f, 3.0f, 30.0f);   // jugador cerca (RADIO_VIDA)
        C::Ave& a = m.aves[(size_t)ma];
        C::animar(a, E, 1.0f / 60.0f);
        if (a.anim.evento == (uint8_t)Audio::Llamada::CORTEJO) { ++eventos; a.anim.evento = 0; }
        else a.anim.evento = 0;
        if (i > 60) {
            latMin = (std::min)(latMin, a.z); latMax = (std::max)(latMax, a.z);
            yMin = (std::min)(yMin, a.y); yMax = (std::max)(yMax, a.y);
            // mira a la hembra (la gorguera hacia ella)
            const C::Ave& f = m.aves[(size_t)h];
            const float haciaElla = std::atan2(f.x - a.x, f.z - a.z);
            CHECK(std::fabs(C::envolverAngulo(a.yaw - haciaElla)) < 0.05f);
        }
    }
    const C::Ave& a = m.aves[(size_t)ma];
    CHECK(a.estado == C::CORTEJO);
    CHECK(m.aves[(size_t)h].estado == C::PERCHADO);    // ella no lo echa
    CHECK(latMax - latMin > E.anim.cortejoAncho * 0.7f);
    CHECK(yMax - yMin > E.anim.cortejoAlto * 0.5f);
    CHECK(eventos >= 6);                                // un zing por pasada
    CHECK(a.anim.gorguera.x > 0.9f);
}

TEST_CASE("Colibri sonido: sintesis determinista y sin clics") {
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    const C::Especie& B = C::especieDe(C::ID_BERILO);
    for (int k = 1; k < (int)Audio::Llamada::N; ++k) {
        const auto t = (Audio::Llamada)k;
        const std::vector<float> x = Audio::sintetizarLlamada(R.sonido, t, 22050, 5);
        const std::vector<float> y = Audio::sintetizarLlamada(R.sonido, t, 22050, 5);
        INFO(k);
        REQUIRE(!x.empty());
        CHECK(x == y);                                  // determinista
        CHECK(std::fabs(x.front()) < 0.02f);            // empieza en cero
        CHECK(std::fabs(x.back()) < 0.05f);             // y acaba en cero
        float pico = 0; for (float s : x) pico = (std::max)(pico, std::fabs(s));
        CHECK(pico <= 0.9001f);
    }
    // timbres distintos por especie
    const std::vector<float> a = Audio::sintetizarLlamada(R.sonido, Audio::Llamada::CHIP, 22050, 5);
    const std::vector<float> b = Audio::sintetizarLlamada(B.sonido, Audio::Llamada::CHIP, 22050, 5);
    CHECK(a.size() != b.size());
    // largo del parloteo ~ el pedido
    const std::vector<float> p = Audio::sintetizarLlamada(R.sonido, Audio::Llamada::PARLOTEO, 22050, 5);
    CHECK((float)p.size() / 22050.0f == doctest::Approx(R.sonido.parloteoMs / 1000.0f).epsilon(0.15));
    // el zumbido de la capa: sin saltos al entrar y salir una voz
    Audio::CapaColibries capa(22050);
    const int ti = capa.registrarTimbre(1, R.sonido, true);
    Audio::ObjetivoZumbido z; z.ave = 3; z.timbre = ti; z.hz = 61.0f; z.gananciaL = z.gananciaR = 0.7f;
    std::vector<float> L(22050, 0.0f), Rr(22050, 0.0f);
    capa.fijarZumbidos(&z, 1);
    capa.llenar(L.data(), Rr.data(), 11025);
    capa.fijarZumbidos(nullptr, 0);
    capa.llenar(L.data() + 11025, Rr.data() + 11025, 11025);
    float maxD = 0, pico = 0;
    for (size_t i = 1; i < L.size(); ++i) { maxD = (std::max)(maxD, std::fabs(L[i] - L[i - 1])); pico = (std::max)(pico, std::fabs(L[i])); }
    CHECK(pico > 0.2f);
    CHECK(std::fabs(L[0]) < 0.05f);
    CHECK(std::fabs(L.back()) < 1e-3f);
    CHECK(maxD < 0.25f);
    CHECK(capa.zumbidosSonando() == 0);
}

TEST_CASE("Colibri sonido: limites de voces") {
    Audio::CapaColibries capa(22050);
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    const int ti = capa.registrarTimbre(1, R.sonido, true);
    Audio::ObjetivoZumbido zs[8];
    for (int i = 0; i < 8; ++i) { zs[i].ave = (uint32_t)(i + 1); zs[i].timbre = ti; zs[i].hz = 55.0f; zs[i].gananciaL = zs[i].gananciaR = 0.5f; }
    capa.fijarZumbidos(zs, 8);
    CHECK(capa.zumbidosSonando() == Audio::CapaColibries::MAX_ZUMBIDOS);
    int aceptadas = 0;
    for (int i = 0; i < 10; ++i) aceptadas += capa.llamar(ti, Audio::Llamada::CHIP, 0.3f, 0.3f) ? 1 : 0;
    CHECK(aceptadas == Audio::CapaColibries::MAX_LLAMADAS);      // las iguales no roban
    CHECK(capa.llamadasSonando() == Audio::CapaColibries::MAX_LLAMADAS);
    CHECK(capa.llamar(ti, Audio::Llamada::ALARMA, 0.9f, 0.9f));  // una mas fuerte si
    CHECK(capa.llamadasSonando() == Audio::CapaColibries::MAX_LLAMADAS);
    // un ave que conserva su voz no salta de fase: misma voz tras volver a fijarla
    capa.fijarZumbidos(zs + 2, 4);
    CHECK(capa.zumbidosSonando() <= Audio::CapaColibries::MAX_ZUMBIDOS);
    // planificar: de 8 aves cerca, solo MAX las mas cercanas
    std::vector<C::Ave> aves;
    for (int i = 0; i < 8; ++i) { C::Ave a = ave(C::ID_GARGANTA_RUBI, true, C::ESTACIONARIO, (uint32_t)(i + 1)); a.x = 10.0f + 0.4f * i; aves.push_back(a); }
    for (C::Ave& a : aves) correr(a, 0.5f);
    C::Oyente o; o.x = 10.0f; o.y = 10.0f; o.z = 10.0f;
    Audio::ObjetivoZumbido out[Audio::CapaColibries::MAX_ZUMBIDOS];
    const int n = C::planificarZumbidos(aves, o, out, Audio::CapaColibries::MAX_ZUMBIDOS);
    CHECK(n == Audio::CapaColibries::MAX_ZUMBIDOS);
    for (int i = 0; i < n; ++i) CHECK(out[i].ave <= 4u);    // las 4 mas cercanas
}

TEST_CASE("Colibri sonido: distancia de audicion, paneo y Doppler") {
    C::Oyente o; o.x = 0; o.y = 0; o.z = 0; o.derX = 1; o.derY = 0; o.derZ = 0;
    std::vector<C::Ave> aves(1, ave(C::ID_PICO_ANCHO, true, C::ESTACIONARIO));
    correr(aves[0], 0.5f);
    Audio::ObjetivoZumbido z[4];
    auto en = [&](float x, float zz) { aves[0].x = x; aves[0].y = 0; aves[0].z = zz; return C::planificarZumbidos(aves, o, z, 4); };
    CHECK(en(2.0f, 0.0f) == 1);
    CHECK(z[0].gananciaR > z[0].gananciaL);          // a la derecha
    CHECK(en(-2.0f, 0.0f) == 1);
    CHECK(z[0].gananciaL > z[0].gananciaR);
    CHECK(en(C::OIDO_ZUMBIDO_MAX + 0.1f, 0.0f) == 0); // lejos: nada
    CHECK(en(0.0f, 5.5f) == 1);
    const float lejos = z[0].gananciaL + z[0].gananciaR;
    en(0.0f, 1.0f);
    CHECK(z[0].gananciaL + z[0].gananciaR > lejos * 4.0f);
    // posado: no zumba
    std::vector<C::Ave> pos(1, ave(C::ID_PICO_ANCHO, true, C::PERCHADO));
    correr(pos[0], 1.0f);
    pos[0].x = 1.0f;
    CHECK(C::planificarZumbidos(pos, o, z, 4) == 0);
    // llamadas: hasta 12 bloques
    float gL, gR;
    aves[0].x = 11.0f; aves[0].z = 0;
    CHECK(C::gananciaLlamada(aves[0], o, gL, gR));
    aves[0].x = 12.5f;
    CHECK_FALSE(C::gananciaLlamada(aves[0], o, gL, gR));
    // Doppler: se acerca -> mas agudo (pocos %)
    CHECK(Audio::doppler(10.0f) > 1.02f);
    CHECK(Audio::doppler(10.0f) < 1.04f);
    CHECK(Audio::doppler(-10.0f) < 1.0f);
    // ganancia continua en el borde (sin corte)
    CHECK(Audio::atenuacion(5.99f, 1.0f, 6.0f) < 0.01f);
}

TEST_CASE("Colibri sonido y anim: coste") {
    // MEDIDO aqui (se imprime): sintesis de un bloque de audio con 4 zumbidos
    // y 4 llamadas, y un paso de animacion + preparacion del dibujo por ave.
    Audio::CapaColibries capa(22050);
    const C::Especie& R = C::especieDe(C::ID_GARGANTA_RUBI);
    const int ti = capa.registrarTimbre(1, R.sonido, true);
    Audio::ObjetivoZumbido zs[4];
    for (int i = 0; i < 4; ++i) { zs[i].ave = (uint32_t)(i + 1); zs[i].timbre = ti; zs[i].hz = 55.0f; zs[i].gananciaL = zs[i].gananciaR = 0.5f; }
    capa.fijarZumbidos(zs, 4);
    for (int i = 0; i < 4; ++i) capa.llamar(ti, Audio::Llamada::PARLOTEO, 0.3f, 0.3f);
    std::vector<float> L(512), Rr(512);
    const auto t0 = std::chrono::steady_clock::now();
    const int BLOQUES = 400;
    for (int b = 0; b < BLOQUES; ++b) capa.llenar(L.data(), Rr.data(), 512);
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    const double porSegundo = us / (BLOQUES * 512.0 / 22050.0);
    MESSAGE("audio: " << us / BLOQUES << " us por bloque de 512 (" << porSegundo / 1000.0 << " ms de CPU por segundo de audio)");
    CHECK(porSegundo < 20000.0);    // < 2 % de un nucleo (holgado: maquina cargada)

    Especimen s;
    REQUIRE(cargar(C::ID_GARGANTA_RUBI, s));
    C::Ave a = ave(C::ID_GARGANTA_RUBI, true, C::ESTACIONARIO);
    const auto t1 = std::chrono::steady_clock::now();
    C::PoseDibujo D;
    for (int i = 0; i < 2000; ++i) { C::animar(a, R, 1.0f / 60.0f); C::prepararDibujo(a, R, a.anim.pose, s.rigs, true, D); }
    const double usA = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t1).count() / 2000.0;
    MESSAGE("animar + prepararDibujo: " << usA << " us por ave y cuadro");
    CHECK(usA < 50.0);
}

TEST_CASE("Colibri anim: posarMalla (la del dibujo) es igual al posado por vertice") {
    // posarMalla transforma una vez cada vertice UNICO que mueve una pieza y lo
    // copia a la sopa: debe dar exactamente lo mismo que posar vertice a vertice.
    for (int id : { C::ID_GARGANTA_RUBI, C::ID_PICO_ANCHO, C::ID_BERILO }) {
        Especimen s;
        REQUIRE(cargar(id, s));
        const C::Especie& E = C::especieDe(id);
        for (C::Estado e : { C::PERCHADO, C::ESTACIONARIO, C::PERSECUCION, C::TORPOR }) {
            C::Ave a = ave(id, true, e);
            correr(a, 2.0f);
            C::PoseDibujo D;
            C::prepararDibujo(a, E, a.anim.pose, s.rigs, true, D);
            D.gorguera = 0.0f;                        // la gorguera, aparte (abajo)
            const C::Malla& M = s.mallas[D.malla];
            const C::Rig& R = s.rigs[D.malla];
            std::vector<float> pos, nor, tmp;
            C::posarMalla(M, R, D, pos, &nor, tmp);
            REQUIRE(pos.size() == M.triangulos() * 9);
            // Los unicos son menos que las copias de la sopa (por eso es barato).
            CHECK(R.uniPeso.size() * 2 < R.movSopa.size() + 2);
            float dif = 0, difN = 0;
            for (size_t iv = 0; iv < M.triangulos() * 3; ++iv) {
                const float* v = &M.v[iv * 5];
                float q[3] = { v[0], v[1], v[2] };
                const uint8_t pz = R.piezaV[iv];
                const float w = R.pesoV[iv];
                if (w > 0.0f && !D.identidad[pz]) {
                    float r[3]; D.rel[pz].aplicar(v, r);
                    for (int k = 0; k < 3; ++k) q[k] += (r[k] - q[k]) * w;
                    if (!M.n.empty()) {
                        float n0[3] = { M.n[iv * 3], M.n[iv * 3 + 1], M.n[iv * 3 + 2] }, n1[3];
                        D.rel[pz].girar(n0, n1);
                        for (int k = 0; k < 3; ++k) difN = (std::max)(difN, std::fabs(n0[k] + (n1[k] - n0[k]) * w - nor[iv * 3 + k]));
                    }
                }
                for (int k = 0; k < 3; ++k) dif = (std::max)(dif, std::fabs(q[k] - pos[iv * 3 + k]));
            }
            INFO(id << " estado " << (int)e);
            CHECK(dif < 1e-6f);
            CHECK(difN < 1e-6f);
            // gorguera: ensancha y baja SOLO sus vertices
            if (!R.gorgSopa.empty()) {
                D.gorguera = 1.0f;
                std::vector<float> pos2;
                C::posarMalla(M, R, D, pos2, nullptr, tmp);
                const size_t iv = R.gorgSopa[0];
                CHECK(pos2[iv * 3 + 1] < pos[iv * 3 + 1]);
            }
        }
    }
}
