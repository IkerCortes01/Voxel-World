// PEDIDO: "crea una tecnologia que haga que los items en la mano y sueltos
// [...] lo que sea sal, polvo, solidos etc tengan sus propias formas y
// fisicas".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "ItemsTirados.h"
#include "MateriaItem.h"

using namespace Materia;

namespace {
std::string raizMat() {
    for (const char* r : { "", "../", "../../", "../../../", "../../../../" })
        if (std::ifstream(std::string(r) + "src/main.cpp").good()) return r;
    return "";
}
// Deja caer un cuerpo de esa clase desde `alto` con un empujon de lado y lo
// simula `seg` segundos sobre un suelo llano en y = 0.
ItemsTirados::Cuerpo soltar(Clase c, float alto, float vx, float seg, float* maxBote = nullptr) {
    std::vector<ItemsTirados::Cuerpo> v(1);
    v[0].y = alto; v[0].vx = vx;
    const Fisica f = fisicaDe(c);
    v[0].rebote = f.rebote; v[0].roce = f.roce; v[0].empuje = f.empuje;
    bool toco = false;
    float bote = 0.0f;
    for (float t = 0.0f; t < seg; t += 1.0f / 120.0f) {
        ItemsTirados::paso(v, 1.0f / 120.0f, [](int, int y, int) { return y < 0 ? 1.0f : 0.0f; });
        if (v[0].y <= 0.001f) toco = true;
        if (toco && v[0].y > bote) bote = v[0].y;
    }
    if (maxBote) *maxBote = bote;
    return v[0];
}
}

TEST_CASE("Materia: cada cosa es de su clase") {
    CHECK(claseDe(BLOCK_CENIZA) == POLVO);
    CHECK(claseDe(BLOCK_CAL) == POLVO);
    CHECK(claseDe(BLOCK_DIRT_POWDER) == POLVO);
    CHECK(claseDe(BLOCK_LINGOTE_COBRE) == LINGOTE);
    CHECK(claseDe(BLOCK_LINGOTE_ACERO) == LINGOTE);
    CHECK(claseDe(BLOCK_PEDAZO_COBRE) == PEPITA);
    CHECK(claseDe(BLOCK_COAL_ITEM) == ROCA);
    CHECK(claseDe(BLOCK_MINERAL_COBALTO) == ROCA);
    CHECK(claseDe(BLOCK_SMITHSONITA) == SAL);
    // Lo que no es materia suelta sigue como estaba.
    CHECK(claseDe(BLOCK_STONE) == NINGUNA);
    CHECK(claseDe(BLOCK_STICK) == NINGUNA);
    CHECK(claseDe(BLOCK_HACHA_PIEDRA) == NINGUNA);
    CHECK(claseDe(BLOCK_AIR) == NINGUNA);
    // La quimica.
    const int na = Quimica::cationDeElemento(8), fe = Quimica::cationDeElemento(22);
    CHECK(claseDe(Quimica::deCompuesto(na, Quimica::A_CLORURO, Quimica::MINERAL)) == SAL);           // la sal, sal
    CHECK(claseDe(Quimica::deCompuesto(fe, Quimica::A_OXIDO, Quimica::MINERAL)) == ROCA);
    CHECK(claseDe(Quimica::deCompuesto(fe, Quimica::A_OXIDO, Quimica::POLVO)) == Materia::POLVO);
    CHECK(claseDe(Quimica::deCompuesto(fe, Quimica::A_OXIDO, Quimica::BLOQUE)) == NINGUNA);          // un bloque es un cubo
    CHECK(claseDe(Quimica::deElemento(71, Quimica::PURO)) == LINGOTE);                      // oro
    CHECK(claseDe(Quimica::deElemento(71, Quimica::PEPITA)) == Materia::PEPITA);
    CHECK(claseDe(Quimica::deElemento(71, Quimica::POLVO)) == Materia::POLVO);
    CHECK(claseDe(Quimica::deElemento(71, Quimica::MINERAL)) == ROCA);
    CHECK(claseDe(Quimica::deElemento(Quimica::E_O, Quimica::PURO)) == FRASCO);                      // un gas va en frasco
    CHECK(claseDe(Quimica::deElemento(Quimica::E_S, Quimica::PURO)) == SAL);                         // el azufre, en cristales
    CHECK(claseDe(Quimica::deAleacion(0, Quimica::PURO)) == LINGOTE);
    // Todos los de la quimica que no son bloques tienen forma.
    int conForma = 0;
    for (int id = Quimica::BASE; id < Quimica::FIN; ++id)
        if (Quimica::esItem((BlockType)id)) {
            CHECK(tieneForma((BlockType)id));
            ++conForma;
        }
    CHECK(conForma > 3000);
}

TEST_CASE("Materia: cada clase tiene su modelo, bien hecho") {
    CHECK(MateriaModelo::CLASES == (int)NINGUNA);
    for (int c = 0; c < MateriaModelo::CLASES; ++c)
        for (int v = 0; v < 3; ++v) {
            const MateriaModelo::Modelo m = MateriaModelo::modelo(c, v);
            CAPTURE(c); CAPTURE(v);
            REQUIRE(m.tris != nullptr);
            CHECK(m.n >= 12);
            CHECK(m.n <= 400);                   // ligeros: hay muchos en pantalla
            CHECK(m.alto > 0.1f);
            float lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < m.n; ++k) {
                const MateriaModelo::Tri& t = m.tris[k];
                CHECK(t.luz > 0.3f);
                CHECK(t.luz <= 1.0f);
                CHECK(t.parte >= 0);
                CHECK(t.parte <= 2);
                for (int i = 0; i < 3; ++i) {
                    CHECK(std::fabs(t.p[i * 3]) <= 0.501f);          // cabe a lo ancho
                    CHECK(std::fabs(t.p[i * 3 + 2]) <= 0.501f);
                    lo = std::fmin(lo, t.p[i * 3 + 1]);
                    hi = std::fmax(hi, t.p[i * 3 + 1]);
                }
            }
            CHECK(lo == doctest::Approx(0.0f).epsilon(0.001));        // apoyado en su base
            CHECK(hi == doctest::Approx(m.alto).epsilon(0.01));
        }
    // Las formas se distinguen: el monton y el lingote son bajos; el frasco, alto.
    CHECK(MateriaModelo::modelo(POLVO, 0).alto < 0.35f);
    CHECK(MateriaModelo::modelo(LINGOTE, 0).alto < 0.35f);
    CHECK(MateriaModelo::modelo(FRASCO, 0).alto > 1.2f);
    CHECK(MateriaModelo::modelo(ROCA, 0).alto > MateriaModelo::modelo(POLVO, 0).alto);
    // Solo el frasco tiene vidrio y corcho.
    bool vidrio = false;
    const MateriaModelo::Modelo fr = MateriaModelo::modelo(FRASCO, 0);
    for (int k = 0; k < fr.n; ++k) vidrio = vidrio || fr.tris[k].parte != 0;
    CHECK(vidrio);
    const MateriaModelo::Modelo ro = MateriaModelo::modelo(ROCA, 0);
    for (int k = 0; k < ro.n; ++k) CHECK(ro.tris[k].parte == 0);
    // Un item usa siempre la misma variante.
    CHECK(varianteDe(BLOCK_CENIZA) == varianteDe(BLOCK_CENIZA));
    CHECK(modeloDe(BLOCK_STONE).tris == nullptr);
    CHECK(modeloDe(BLOCK_CENIZA).tris != nullptr);
}

TEST_CASE("Materia: cada clase cae, bota y rueda a su manera") {
    float botePolvo, boteLingote, boteRoca, botePepita, boteFrasco;
    const ItemsTirados::Cuerpo polvo = soltar(POLVO, 4.0f, 3.0f, 4.0f, &botePolvo);
    const ItemsTirados::Cuerpo lingote = soltar(LINGOTE, 4.0f, 3.0f, 4.0f, &boteLingote);
    const ItemsTirados::Cuerpo roca = soltar(ROCA, 4.0f, 3.0f, 4.0f, &boteRoca);
    const ItemsTirados::Cuerpo pepita = soltar(PEPITA, 4.0f, 3.0f, 4.0f, &botePepita);
    soltar(FRASCO, 4.0f, 3.0f, 4.0f, &boteFrasco);
    // Todos acaban quietos en el suelo.
    for (const ItemsTirados::Cuerpo* q : { &polvo, &lingote, &roca, &pepita }) {
        CHECK(q->enSuelo);
        CHECK(q->y == doctest::Approx(0.0f).epsilon(0.001));
    }
    // El polvo no bota nada; el lingote, casi nada; la pepita y el frasco, mas que la roca.
    CHECK(botePolvo < 0.002f);
    CHECK(boteLingote < boteRoca);
    CHECK(boteRoca < botePepita);
    CHECK(boteRoca < boteFrasco);
    CHECK(botePepita > 0.15f);
    // La pepita rueda mas lejos que la roca, y esta mas que el lingote y que el polvo.
    CHECK(pepita.x > roca.x);
    CHECK(roca.x > lingote.x);
    CHECK(pepita.x > polvo.x + 0.3f);
    // Lo que pesa casi no se mueve cuando lo pisan.
    CHECK(fisicaDe(LINGOTE).empuje < 0.5f);
    CHECK(fisicaDe(PEPITA).empuje > fisicaDe(ROCA).empuje);
    // Uno sin clase se comporta como siempre.
    const Fisica f = fisicaDe(NINGUNA);
    CHECK(f.rebote == 1.0f);
    CHECK(f.roce == 1.0f);
    CHECK(f.empuje == 1.0f);
    CHECK_FALSE(f.seDesparrama);
}

TEST_CASE("Materia: el polvo se desparrama al caer y al pisarlo, sin perder volumen") {
    CHECK(fisicaDe(POLVO).seDesparrama);
    CHECK_FALSE(fisicaDe(ROCA).seDesparrama);
    // Mas fuerte cae, mas se extiende; y nunca pasa de 1.
    CHECK(desparramadoAlCaer(0.0f, 2.0f) > 0.0f);
    CHECK(desparramadoAlCaer(0.0f, 12.0f) > desparramadoAlCaer(0.0f, 4.0f));
    CHECK(desparramadoAlCaer(0.9f, 30.0f) == 1.0f);
    CHECK(desparramadoAlCaer(0.3f, -5.0f) == doctest::Approx(0.3f));
    // Pisarlo medio segundo lo deja aplanado del todo, y ahi se queda.
    float a = 0.0f;
    for (int i = 0; i < 30; ++i) a = desparramadoAlPisar(a, 1.0f / 60.0f);
    CHECK(a == 1.0f);
    // Mas aplanado: mas bajo y mas ancho, con el mismo volumen.
    for (float x = 0.0f; x <= 1.0f; x += 0.1f) {
        const float alto = altoDelMonton(x), lado = ladoDelMonton(x);
        CHECK(lado * lado * alto == doctest::Approx(1.0f).epsilon(0.01));
        if (x > 0.0f) {
            CHECK(alto < altoDelMonton(x - 0.1f));
            CHECK(lado > ladoDelMonton(x - 0.1f));
        }
    }
    CHECK(altoDelMonton(1.0f) > 0.2f);          // no desaparece
}

TEST_CASE("Materia: el juego la usa para dibujar y para la fisica") {
    FuenteMotor::Flujo f{raizMat()};
    REQUIRE(f.good());
    const std::string src((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    // En la mano y sueltos: los dos pasan por dibujarItem3DDirecto.
    CHECK(src.find("if (mc != Materia::NINGUNA) { dibujarMateria(tipoItem, mc, luzIt, enMano); return; }") != std::string::npos);
    // Con la textura de su icono.
    CHECK(src.find("const MuestraDeIcono& mu = muestraDeIcono(t);") != std::string::npos);
    // La fisica de cada uno.
    CHECK(src.find("c.rebote = f.rebote; c.roce = f.roce; c.empuje = f.empuje;") != std::string::npos);
    CHECK(src.find("it.aplastado = Materia::desparramadoAlCaer(it.aplastado, -it.velocity.y);") != std::string::npos);
    CHECK(src.find("it.aplastado = Materia::desparramadoAlPisar(it.aplastado, deltaTime);") != std::string::npos);
    CHECK(src.find("glScalef(lado, lado, Materia::altoDelMonton(item.aplastado));") != std::string::npos);
}
