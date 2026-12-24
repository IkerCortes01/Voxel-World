// LOS SONIDOS DE CADA BLOQUE (src/audio/SonidoBloque.h).
// PEDIDO: "mejora los sonidos y agrega 100 sonidos entrelazados de cada bloque
// al ser colocado, mientras es golpeado, y mejora los sonidos de pisadas del
// jugador a cada bloque, que sea unico y diferente cada bloque".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "BlockType.h"
#include "audio/SonidoBloque.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <tuple>

using namespace Audio;

namespace {
std::string leerS(const char* relativo) {
    std::string r;
#ifdef RAIZ_PROYECTO
    r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
#endif
    std::ifstream f(r + relativo, std::ios::binary);
    if (!f.good()) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
double energia(const SoundBuffer& b) {
    double e = 0.0;
    for (int16_t v : b.samples) e += (double)v * (double)v;
    return e;
}
} // namespace

TEST_CASE("Sonido: cada bloque tiene su voz, siempre la misma y distinta de las demas") {
    std::set<std::tuple<int, int, int>> vistas;
    for (uint32_t id = 1; id <= (uint32_t)BLOCK_TYPE_MAX; ++id) {
        const VozDeBloque a = vozDeBloque(id), b = vozDeBloque(id);
        // La misma cada vez.
        CHECK(a.tono == b.tono);
        CHECK(a.brillo == b.brillo);
        CHECK(a.cuerpo == b.cuerpo);
        // Dentro de lo que suena natural: ni pitidos ni truenos.
        CHECK(a.tono >= 0.84f);   CHECK(a.tono <= 1.20f);
        CHECK(a.brillo >= 0.78f); CHECK(a.brillo <= 1.22f);
        CHECK(a.cuerpo >= 0.70f); CHECK(a.cuerpo <= 1.30f);
        CHECK(a.peso >= 0.85f);   CHECK(a.peso <= 1.15f);
        CHECK(a.cola >= 0.85f);   CHECK(a.cola <= 1.20f);
        vistas.insert(std::make_tuple((int)(a.tono * 1000), (int)(a.brillo * 1000), (int)(a.cuerpo * 1000)));
    }
    // Unica: ningun otro bloque tiene el mismo tono, brillo y cuerpo.
    CHECK(vistas.size() == (size_t)BLOCK_TYPE_MAX);
    // Y las voces estan repartidas, no amontonadas en un rincon.
    float tMin = 9.0f, tMax = 0.0f;
    for (uint32_t id = 1; id <= (uint32_t)BLOCK_TYPE_MAX; ++id) {
        const float t = vozDeBloque(id).tono;
        if (t < tMin) tMin = t;
        if (t > tMax) tMax = t;
    }
    CHECK(tMax - tMin > 0.30f);
}

TEST_CASE("Sonido: cada material tiene 100 capas para colocar y 100 para golpear") {
    CHECK(SonidosDeBloque::CAPAS == 100);
    SonidosDeBloque s;
    for (int m = 0; m < (int)StepMaterial::COUNT; ++m)
        for (bool golpear : { false, true }) {
            INFO("material " << m << (golpear ? " golpear" : " colocar"));
            const auto& banco = s.banco((StepMaterial)m, golpear);
            REQUIRE(banco.size() == 100u);
            int partes[3] = { 0, 0, 0 };
            for (const auto& c : banco) {
                REQUIRE(c.parte >= 0);
                REQUIRE(c.parte <= 2);
                ++partes[c.parte];
                CHECK(c.s.size() > 100u);               // algo que oir
                CHECK(c.s.size() < 22050u / 4);         // y corto: menos de un cuarto de segundo
                for (float v : c.s) { REQUIRE(std::isfinite(v)); }
            }
            // Hay de las tres: golpe, cuerpo y cola.
            CHECK(partes[0] >= 15);
            CHECK(partes[1] >= 15);
            CHECK(partes[2] >= 15);
            // Pedirlo otra vez no lo vuelve a generar: es el mismo banco.
            CHECK(&s.banco((StepMaterial)m, golpear) == &banco);
        }
    // Las cien de un material no son la misma repetida.
    const auto& piedra = s.banco(StepMaterial::Stone, true);
    std::set<size_t> largos;
    for (const auto& c : piedra) largos.insert(c.s.size());
    CHECK(largos.size() > 40u);
    // Y golpear no es colocar.
    CHECK(SonidosDeBloque::capa(StepMaterial::Wood, true, 5).s != SonidosDeBloque::capa(StepMaterial::Wood, false, 5).s);
}

TEST_CASE("Sonido: componer da un sonido corto, sin saturar, y cada vez distinto") {
    SonidosDeBloque s;
    for (int m = 0; m < (int)StepMaterial::COUNT; ++m)
        for (GestoBloque g : { GestoBloque::COLOCAR, GestoBloque::GOLPEAR, GestoBloque::ROMPER }) {
            INFO("material " << m << " gesto " << (int)g);
            const SoundBuffer* b = s.componer(g, (StepMaterial)m, vozDeBloque(7), 0.7f);
            REQUIRE(b != nullptr);
            CHECK(b->sampleRate == AudioMixer::SAMPLE_RATE);
            CHECK(b->samples.size() > 300u);
            CHECK(b->samples.size() <= (size_t)(AudioMixer::SAMPLE_RATE * 0.43f));
            int pico = 0;
            for (int16_t v : b->samples) { const int a = v < 0 ? -v : v; if (a > pico) pico = a; }
            CHECK(pico > 6000);             // se oye
            CHECK(pico <= 32000);           // y no satura
            CHECK(b->samples.front() == 0); // empieza sin clic
            CHECK(std::abs((int)b->samples.back()) < 2500);
        }
    // Dos golpes seguidos al mismo bloque no son el mismo sonido.
    const SoundBuffer uno = *s.componer(GestoBloque::GOLPEAR, StepMaterial::Stone, vozDeBloque(1), 0.7f);
    const SoundBuffer dos = *s.componer(GestoBloque::GOLPEAR, StepMaterial::Stone, vozDeBloque(1), 0.7f);
    CHECK(uno.samples != dos.samples);
    // Romper dura mas que golpear: lleva el escombro detras.
    double largoGolpe = 0.0, largoRotura = 0.0;
    for (int k = 0; k < 12; ++k) {
        largoGolpe += (double)s.componer(GestoBloque::GOLPEAR, StepMaterial::Stone, vozDeBloque(1), 0.7f)->samples.size();
        largoRotura += (double)s.componer(GestoBloque::ROMPER, StepMaterial::Stone, vozDeBloque(1), 1.0f)->samples.size();
    }
    CHECK(largoRotura > largoGolpe * 1.15);
}

TEST_CASE("Sonido: el mismo golpe suena distinto en dos bloques del mismo material") {
    // Dos voces: una grave y apagada, otra aguda y brillante. Con las MISMAS
    // capas (mismo dado), el sonido cambia.
    VozDeBloque grave, aguda;
    grave.tono = 0.84f; grave.brillo = 0.78f;
    aguda.tono = 1.20f; aguda.brillo = 1.22f;
    SonidosDeBloque a, b;       // dos iguales: sacan las mismas capas en el mismo orden
    const SoundBuffer sg = *a.componer(GestoBloque::GOLPEAR, StepMaterial::Wood, grave, 0.7f);
    const SoundBuffer sa = *b.componer(GestoBloque::GOLPEAR, StepMaterial::Wood, aguda, 0.7f);
    CHECK(sg.samples != sa.samples);
    // La aguda va mas deprisa por las mismas capas: acaba antes.
    CHECK(sa.samples.size() < sg.samples.size());
    // Y un material blando no suena como uno duro.
    SonidosDeBloque c, d;
    const double piedra = energia(*c.componer(GestoBloque::GOLPEAR, StepMaterial::Stone, VozDeBloque(), 0.7f));
    const double arena = energia(*d.componer(GestoBloque::GOLPEAR, StepMaterial::Sand, VozDeBloque(), 0.7f));
    CHECK(piedra != arena);
}

TEST_CASE("Sonido: el motor los usa al colocar, al golpear, al romper y al pisar") {
    const std::string src = FuenteMotor::con(leerS);
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("sonarBloque(Audio::GestoBloque::COLOCAR, blockToPlace, 0.60f);") != std::string::npos);
    CHECK(src.find("sonarBloque(Audio::GestoBloque::GOLPEAR, blockType, 0.50f);") != std::string::npos);
    CHECK(src.find("sonarBloque(Audio::GestoBloque::ROMPER, blockType, 0.80f);") != std::string::npos);
    // Ya no se pide el .wav que no existia.
    CHECK(src.find("g_soundManager->playPlaceBlock(glfwGetTime());") == std::string::npos);
    // La voz sale de la identidad del bloque: el nivel, la de su bloque; la pieza, la de su material.
    const size_t id = src.find("inline uint32_t idDeVoz(BlockType b) {");
    REQUIRE(id != std::string::npos);
    const std::string cuerpo = src.substr(id, 700);
    CHECK(cuerpo.find("if (Formas::esPieza(b)) b = Formas::materialBloque(b);") != std::string::npos);
    CHECK(cuerpo.find("if (esNivelParcial(b)) b = bloqueBaseDe(b);") != std::string::npos);
    // Las pisadas llevan el tono y el brillo del bloque que se pisa.
    // 2026-12-12: la voz FISICA (lo que el bloque es, y su dado a media fuerza).
    CHECK(src.find("const Audio::VozDeBloque vozSuelo = vozDeBloqueReal(ground);") != std::string::npos);
    CHECK(src.find("g_sonidosBloque.sonar(g_audioMixer, gesto, blockToStepMaterial(b), vozDeBloqueReal(b), volumen);") != std::string::npos);
    CHECK(src.find("mat, sprinting, crouching, vozSuelo.tono, vozSuelo.brillo);") != std::string::npos);
    const std::string pasos = leerS("src/audio/FootstepSystem.h");
    CHECK(pasos.find("corte *= brilloBloque;") != std::string::npos);
    CHECK(pasos.find("mixer->play(b, vol, pitch * tonoBloque);") != std::string::npos);
}

// ============================================================================
// 2026-12-12, PEDIDO: "cambia los sonidos de pisar, romper de piedra, que sean
// mas de piedra real y no tanto de la herramienta, [...] cada bloque con sus
// sonidos unicos".
// ============================================================================
namespace {
// Cuanto de la energia de un sonido cae en su banda mas fuerte de 1/3 de octava
// (por DFT directa, de 100 Hz a 8 kHz). Un tono puro lo concentra casi todo en
// una; un ruido de roca lo reparte.
double concentracionTonal(const std::vector<float>& s) {
    const int sr = AudioMixer::SAMPLE_RATE;
    double total = 0.0, mejor = 0.0;
    for (float f0 = 100.0f; f0 < 8000.0f; f0 *= 1.26f) {
        double banda = 0.0;
        for (float f = f0; f < f0 * 1.26f; f += 25.0f) {
            double re = 0.0, im = 0.0;
            const double w = 6.283185307 * f / sr;
            for (size_t i = 0; i < s.size(); ++i) { re += s[i] * cos(w * (double)i); im += s[i] * sin(w * (double)i); }
            banda += re * re + im * im;
        }
        total += banda;
        if (banda > mejor) mejor = banda;
    }
    return total > 0.0 ? mejor / total : 0.0;
}
}

TEST_CASE("Sonido: hay materiales propios para barro, vidrio, metal y ceramica") {
    CHECK((int)StepMaterial::COUNT == 12);
    const std::string src = FuenteMotor::con(leerS);
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("if (b == BLOCK_GLASS) return Audio::StepMaterial::Glass;") != std::string::npos);
    CHECK(src.find("return Audio::StepMaterial::Metal;") != std::string::npos);
    CHECK(src.find("return Audio::StepMaterial::Ceramic;") != std::string::npos);
    CHECK(src.find("return Audio::StepMaterial::Clay;") != std::string::npos);
    // Cada bloque suena a lo que ES: el basalto es mas grave que la caliza.
    CHECK(src.find("case BLOCK_BASALTO:     return { 0.82f") != std::string::npos);
    CHECK(src.find("case BLOCK_LIMESTONE:   return { 1.10f") != std::string::npos);
}

TEST_CASE("Sonido: la piedra suena a roca (ruido en banda), no a herramienta (tono puro)") {
    // El cuerpo de la piedra: su energia se reparte. El del metal: se concentra.
    double piedra = 0.0, metal = 0.0;
    int nP = 0, nM = 0;
    for (uint32_t k = 0; k < 60 && (nP < 6 || nM < 6); ++k) {
        const auto p = SonidosDeBloque::capa(StepMaterial::Stone, true, k);
        if (p.parte == 1 && nP < 6) { piedra += concentracionTonal(p.s); ++nP; }
        const auto m = SonidosDeBloque::capa(StepMaterial::Metal, true, k);
        if (m.parte == 1 && nM < 6) { metal += concentracionTonal(m.s); ++nM; }
    }
    REQUIRE(nP == 6);
    REQUIRE(nM == 6);
    piedra /= nP; metal /= nM;
    INFO("piedra " << piedra << " metal " << metal);
    CHECK(piedra < metal);
    CHECK(piedra < 0.45);
    // Y al romperse la piedra suena el escombro que cae: dura bastante mas.
    SonidosDeBloque s;
    double golpe = 0.0, rotura = 0.0;
    for (int k = 0; k < 10; ++k) {
        golpe += (double)s.componer(GestoBloque::GOLPEAR, StepMaterial::Stone, VozDeBloque(), 0.7f)->samples.size();
        rotura += (double)s.componer(GestoBloque::ROMPER, StepMaterial::Stone, VozDeBloque(), 1.0f)->samples.size();
    }
    CHECK(rotura > golpe * 1.5);
}

// Herramienta para ESCUCHAR los sonidos sin abrir el juego: con la variable
// VW_EXPORTAR_WAV=carpeta, escribe un .wav por material y gesto.
#include <cstdlib>
TEST_CASE("Sonido: exportar ejemplos a .wav (solo con VW_EXPORTAR_WAV)") {
    const char* dir = std::getenv("VW_EXPORTAR_WAV");
    if (!dir || !*dir) return;
    static const char* NOM[] = { "pasto", "piedra", "arena", "madera", "grava", "nieve", "tierra", "hojas", "barro", "vidrio", "metal", "ceramica" };
    static const char* GES[] = { "colocar", "golpear", "romper" };
    SonidosDeBloque s;
    for (int m = 0; m < (int)StepMaterial::COUNT; ++m)
        for (int g = 0; g < 3; ++g) {
            std::vector<int16_t> todo;
            for (int k = 0; k < 4; ++k) {          // cuatro seguidos, con silencio entre medias
                const SoundBuffer* b = s.componer((GestoBloque)g, (StepMaterial)m, VozDeBloque(), 0.8f);
                todo.insert(todo.end(), b->samples.begin(), b->samples.end());
                todo.insert(todo.end(), (size_t)(AudioMixer::SAMPLE_RATE / 3), (int16_t)0);
            }
            const std::string ruta = std::string(dir) + "/" + NOM[m] + "_" + GES[g] + ".wav";
            std::ofstream f(ruta, std::ios::binary);
            auto u32 = [&](uint32_t v) { f.write((const char*)&v, 4); };
            auto u16 = [&](uint16_t v) { f.write((const char*)&v, 2); };
            const uint32_t datos = (uint32_t)(todo.size() * 2);
            f.write("RIFF", 4); u32(36 + datos); f.write("WAVEfmt ", 8); u32(16); u16(1); u16(1);
            u32(AudioMixer::SAMPLE_RATE); u32(AudioMixer::SAMPLE_RATE * 2); u16(2); u16(16);
            f.write("data", 4); u32(datos); f.write((const char*)todo.data(), datos);
        }
}
