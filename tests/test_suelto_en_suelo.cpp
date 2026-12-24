#include <doctest/doctest.h>
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)
#include "SueltoEnSuelo.h"
#include <fstream>
#include <iterator>
#include <string>

// ============================================================================
// ⭐ CUANTOS SE VEN, CUANTOS SE RECOGEN (src/SueltoEnSuelo.h)
// ============================================================================
// PEDIDO: "dependiendo de cuantos palos se ven en el modelo, el jugador
// obtendra esa cantidad de items, si se ven 3, le dara 3, y lo mismo con las
// piedritas y pedernal etc, y has que las piedritas sean muy comunes".

namespace {
std::string leerSuelto(const char* rel) {
    for (const char* pre : { "", "../", "../../", "../../../", "../../../../" }) {
        std::ifstream f(std::string(pre) + rel, std::ios::binary);
        if (f.good()) return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    }
    return std::string();
}
}

TEST_CASE("Suelto: cantos de 1 a 5 y palos de 1 a 4, con todos los valores posibles") {
    int vistosC[6] = {}, vistosP[5] = {};
    for (int x = -200; x < 200; ++x)
        for (int z = -50; z < 50; z += 7) {
            const int c = Suelto::cuantos(false, x, 64, z);
            const int p = Suelto::cuantos(true, x, 64, z);
            REQUIRE(c >= 1); REQUIRE(c <= Suelto::MAX_CANTOS);
            REQUIRE(p >= 1); REQUIRE(p <= Suelto::MAX_PALOS);
            ++vistosC[c]; ++vistosP[p];
        }
    for (int i = 1; i <= 5; ++i) CHECK(vistosC[i] > 0);
    for (int i = 1; i <= 4; ++i) CHECK(vistosP[i] > 0);
    // Lo comun es poco: 1 o 2 piezas en mas de la mitad.
    CHECK(vistosC[1] + vistosC[2] > vistosC[3] + vistosC[4] + vistosC[5]);
}

TEST_CASE("Suelto: el mismo bloque siempre tiene las mismas piezas") {
    for (int i = 0; i < 100; ++i)
        CHECK(Suelto::cuantos(false, i * 13, 70, -i * 7) == Suelto::cuantos(false, i * 13, 70, -i * 7));
}

TEST_CASE("Suelto: el mallador dibuja y la rotura da la MISMA cantidad") {
    const std::string src = FuenteMotor::con(leerSuelto);
    REQUIRE_FALSE(src.empty());
    // El mallador cuenta con Suelto::cuantos...
    CHECK(src.find("const int nPiedras = Suelto::cuantos(sonPalos, (int)wx, (int)wy, (int)wz);") != std::string::npos);
    // ...y los drops multiplican por lo mismo, con la misma posicion.
    CHECK(src.find("const int n = Suelto::cuantos(blockType == BLOCK_PALOS_SUELO, bx, by, bz);") != std::string::npos);
    // La rotura normal pasa la posicion del bloque.
    CHECK(src.find("blockType, result.blockPos.x, result.blockPos.y, result.blockPos.z);") != std::string::npos);
    // Los palos caidos dan palos, y nacen al pie de los arboles.
    CHECK(src.find("case BLOCK_PALOS_SUELO:\n            drops.push_back({BLOCK_STICK, 1, 1.0f});") != std::string::npos);
    CHECK(src.find("chunk->setBlock(x, ySuelo + 1, z, BLOCK_PALOS_SUELO);") != std::string::npos);
    // Piedritas muy comunes: 1 de cada 14 columnas (antes 60).
    CHECK(src.find("? 7u : 14u;") != std::string::npos);
}
