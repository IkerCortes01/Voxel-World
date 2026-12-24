// ============================================================================
// EL BARRO DEJADO EN EL SUELO, EL SELECTOR Y LA RECETA DEL HORNO
// ============================================================================
// PEDIDO: "agrega que puedas colocar el barro creado en el suelo como el
// maguey y nopal [...] cuando lo pisas tiene fisicas que se deforma como el
// barro real, y si lo dejas 2 minutos al sol en el suelo, se convierte en
// ladrillos con las mismas fisicas pero no se deforman, solo los puedas
// empujar, ademas haz que ambos items en 3D colocados sean de tamano un poco
// grande".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "BarroAlSol.h"
#include "BlockType.h"

#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

using namespace BarroAlSol;

namespace {
std::string fuenteB() {
    for (const char* p : { "", "../", "../../", "../../../" }) {
        FuenteMotor::Flujo f{std::string(p)};
        if (f.good()) return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    return "";
}
}  // namespace

TEST_CASE("Barro: se deja en el suelo, como el maguey y el nopal, y el ladrillo tambien") {
    CHECK(seTiraAlColocar(BLOCK_PEDAZO_BARRO));
    CHECK(seTiraAlColocar(BLOCK_LADRILLO_BARRO));
    CHECK(seTiraAlColocar(BLOCK_NOPAL_FRUTO));          // los de antes siguen
    CHECK_FALSE(seTiraAlColocar(BLOCK_STONE));
    // "Un poco grande", los dos igual.
    CHECK(tamanoDeItemDejado(BLOCK_PEDAZO_BARRO, 0.0f) == doctest::Approx(TAMANO));
    CHECK(tamanoDeItemDejado(BLOCK_LADRILLO_BARRO, 123.0f) == doctest::Approx(TAMANO));
    CHECK(TAMANO > 1.2f);
    CHECK(TAMANO < 1.6f);
    CHECK(tamanoDeItemDejado(BLOCK_PINA_PINO, 0.0f) == doctest::Approx(1.0f));
}

TEST_CASE("Barro: al pisarlo se aplasta, no recupera la forma y conserva el volumen") {
    float a = 0.0f;
    // Sin pisarlo no cambia.
    for (int i = 0; i < 100; ++i) a = aplastadoTras(a, false, 0.016f);
    CHECK(a == 0.0f);
    // Pisandolo se aplasta en menos de un segundo, y hasta un tope.
    for (int i = 0; i < 10; ++i) a = aplastadoTras(a, true, 0.016f);
    CHECK(a > 0.2f);
    CHECK(a < 1.0f);
    const float aMedias = a;
    for (int i = 0; i < 100; ++i) a = aplastadoTras(a, true, 0.016f);
    CHECK(a == doctest::Approx(1.0f));
    // Al quitarse de encima se queda como quedo.
    float b = aMedias;
    for (int i = 0; i < 500; ++i) b = aplastadoTras(b, false, 0.016f);
    CHECK(b == doctest::Approx(aMedias));
    // Mas bajo y mas ancho, con el mismo volumen.
    CHECK(escalaAlto(0.0f) == doctest::Approx(1.0f));
    CHECK(escalaLado(0.0f) == doctest::Approx(1.0f));
    CHECK(escalaAlto(1.0f) == doctest::Approx(ALTO_MINIMO));
    CHECK(escalaLado(1.0f) > 1.3f);
    for (float k : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) {
        CAPTURE(k);
        CHECK(escalaAlto(k) * escalaLado(k) * escalaLado(k) == doctest::Approx(1.0f).epsilon(0.01));
    }
    CHECK(escalaAlto(0.5f) < escalaAlto(0.2f));
}

TEST_CASE("Barro: cuenta como pisado estar encima o meter el pie, no pasar lejos ni por arriba") {
    const float alto = 0.38f, medio = 0.40f, pie = 0.30f;
    CHECK(pisado(0.0f, 0.0f, alto, alto, medio, pie));            // de pie encima
    CHECK(pisado(0.5f, 0.0f, 0.0f, alto, medio, pie));            // el pie de lado, al mismo nivel
    CHECK_FALSE(pisado(1.2f, 0.0f, 0.0f, alto, medio, pie));      // lejos
    CHECK_FALSE(pisado(0.0f, 0.0f, 1.5f, alto, medio, pie));      // saltando por encima
    CHECK_FALSE(pisado(0.0f, 0.0f, -1.0f, alto, medio, pie));     // un piso mas abajo
}

TEST_CASE("Barro: a los dos minutos de sol es un ladrillo; a la sombra, de noche o mojado no se seca") {
    CHECK(SEGUNDOS_AL_SOL == doctest::Approx(120.0f));
    CHECK(alSol(12.0f, true, false));
    CHECK_FALSE(alSol(12.0f, false, false));     // bajo techo
    CHECK_FALSE(alSol(12.0f, true, true));       // lloviendo
    CHECK_FALSE(alSol(2.0f, true, false));       // de noche
    CHECK_FALSE(alSol(21.0f, true, false));
    float s = 0.0f;
    for (int i = 0; i < 238; ++i) s = secadoTras(s, true, 0.5f);      // 119 s
    CHECK_FALSE(yaEsLadrillo(s));
    for (int i = 0; i < 2; ++i) s = secadoTras(s, true, 0.5f);        // 120 s
    CHECK(yaEsLadrillo(s));
    // A la sombra no avanza, pero tampoco pierde lo que llevaba.
    float m = 60.0f;
    for (int i = 0; i < 1000; ++i) m = secadoTras(m, false, 0.5f);
    CHECK(m == doctest::Approx(60.0f));
}

TEST_CASE("Barro: el juego lo aplasta, lo seca, lo dibuja deformado y lo guarda") {
    const std::string src = fuenteB();
    REQUIRE_FALSE(src.empty());
    CHECK(src.find("it.aplastado = BarroAlSol::aplastadoTras(it.aplastado, pisan, deltaTime);") != std::string::npos);
    CHECK(src.find("if (BarroAlSol::yaEsLadrillo(it.secado)) {") != std::string::npos);
    CHECK(src.find("it.blockType = BLOCK_LADRILLO_BARRO;") != std::string::npos);
    CHECK(src.find("glScalef(lado, lado, BarroAlSol::escalaAlto(item.aplastado));") != std::string::npos);
    CHECK(src.find("const float b[2] = { it.aplastado, it.secado };") != std::string::npos);
    CHECK(src.find("siluetaPNG = \"Textures/Items/Pedazo de barro.png\"; break;") != std::string::npos);
}

// PEDIDO: "que este sea el crafteo del horno [siete ladrillos, una piedra en
// el centro y un tablon abajo en medio] y que se pueda con todos los tipos de
// tablones de madera".
TEST_CASE("Horno: se fabrica con siete ladrillos, una piedra y un tablon de la madera que sea") {
    const std::string src = fuenteB();
    REQUIRE_FALSE(src.empty());
    const size_t i = src.find("const BlockType TABLONES_HORNO[] = {");
    REQUIRE(i != std::string::npos);
    const std::string trozo = src.substr(i, 900);
    for (const char* t : { "BLOCK_PLANKS,", "BLOCK_PLANKS_ENCINO", "BLOCK_PLANKS_OYAMEL", "BLOCK_PLANKS_OCOTE",
                           "BLOCK_PLANKS_PATULA", "BLOCK_PLANKS_PINONERO", "BLOCK_PLANKS_ALTURAS",
                           "BLOCK_PLANKS_PSEUDOSTROBUS" }) {
        CAPTURE(t);
        CHECK(trozo.find(t) != std::string::npos);
    }
    CHECK(trozo.find("CraftingRecipe recipe(BLOCK_HORNO, 1, false);") != std::string::npos);
    CHECK(trozo.find("for (int i = 0; i < 9; ++i) recipe.pattern[i] = BLOCK_LADRILLO_BARRO;") != std::string::npos);
    CHECK(trozo.find("recipe.pattern[4] = BLOCK_PEDAZO_PIEDRA;") != std::string::npos);
    CHECK(trozo.find("recipe.pattern[7] = t;") != std::string::npos);
}

// PEDIDO: "haz que el selector de bloques con la mirada cubra todo el bloque o
// nivel o bloque modificado, pero sea de color gris oscuro muy delgado y no
// tan visible y muy difuminado".
TEST_CASE("Selector: la caja entera, en gris oscuro, fino y difuminado") {
    const std::string src = fuenteB();
    REQUIRE_FALSE(src.empty());
    const size_t i = src.find("void renderBlockOutline(Vec3i blockPos, Vec3 cameraPos, Vec3i normal) {");
    REQUIRE(i != std::string::npos);
    const std::string f = src.substr(i, src.find("// ANIMACION DE ROTURA", i) - i);
    // Sigue pidiendo la forma real (bloque, nivel o pieza).
    CHECK(f.find("formaDeSeleccion(bsel,") != std::string::npos);
    // Ya no salta las caras de espaldas: traza la caja entera.
    CHECK(f.find("continue;  // de espaldas") == std::string::npos);
    // Gris oscuro, con la linea del centro de 1 px y poca opacidad, y un halo.
    // (La opacidad se multiplica por OPCIONES > CONTORNO; al 100 % es la de siempre.)
    CHECK(f.find("glColor4f(0.13f, 0.13f, 0.14f, (std::min)(1.0f, pasada[1] * opacidad));") != std::string::npos);
    CHECK(f.find("{ 5.0f, 0.045f }, { 2.8f, 0.09f }, { 1.0f, 0.30f }") != std::string::npos);
    CHECK(f.find("glEnable(GL_LINE_SMOOTH);") != std::string::npos);
    // Y ya no esta el blanco de antes.
    CHECK(f.find("0.98f, 0.98f, 0.92f") == std::string::npos);
}

// PEDIDO (otra vez): "haz que sea colocable Pedazo de Barro y arcilla". No se
// podian poner: placeBlock salia por "este item no es colocable" ANTES de
// llegar a la rama que los deja en el suelo. La pina y el ladrillo, igual.
TEST_CASE("Barro y arcilla: la salida de 'no colocable' no se come lo que se deja en el suelo") {
    const std::string src = fuenteB();
    REQUIRE_FALSE(src.empty());
    const size_t salida = src.find("const bool seDejaSuelto = seTiraAlColocar(selectedBlock) || !isPlaceableItem(selectedBlock);");
    const size_t rama = src.find("if (result.hit && seDejaSuelto) {");
    REQUIRE(salida != std::string::npos);
    REQUIRE(rama != std::string::npos);
    CHECK(salida < rama);
    // La salida de antes, a secas, ya no esta.
    CHECK(src.find("    if (!isPlaceableItem(selectedBlock)) {") == std::string::npos);
    for (BlockType b : { BLOCK_PEDAZO_BARRO, BLOCK_PEDAZO_ARCILLA, BLOCK_LADRILLO_BARRO, BLOCK_PINA_PINO })
        CHECK(seTiraAlColocar(b));
}
