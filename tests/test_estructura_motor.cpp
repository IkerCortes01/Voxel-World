// ============================================================================
// ⭐ LA ESTRUCTURA DEL MOTOR (2026-12-23)
// ============================================================================
// PEDIDO: "quiero que refines la estructura del motor para que sea mas
// compacto y eficiente". El main.cpp de ~68 700 lineas se partio en
// src/Motor.h (cabecera comun, precompilada) + src/motor/*.cpp + main.cpp.
// Estos casos vigilan que la particion no se deshaga sin querer:
//   - la lista de modulos de CMakeLists.txt y la de tests/FuenteMotor.h
//     (la que usan los tests que leen el codigo) son la misma;
//   - cada modulo existe y entra por Motor.h;
//   - stb_image se implementa en UN solo sitio;
//   - main.cpp se queda en el arranque y el bucle, no vuelve a crecer a lo
//     que era.
// ============================================================================
#include "doctest/doctest.h"
#include "FuenteMotor.h"

#include <set>
#include <string>

namespace {
std::string raizEM() { return std::string(RAIZ_PROYECTO) + "/"; }
size_t lineas(const std::string& s) { size_t n = 0; for (char c : s) n += (c == '\n'); return n; }
}

TEST_CASE("Estructura del motor: CMakeLists.txt y FuenteMotor.h listan los mismos modulos") {
    const std::string cm = FuenteMotor::leerArchivo(raizEM() + "CMakeLists.txt");
    REQUIRE_FALSE(cm.empty());
    const size_t ini = cm.find("set(MODULOS_MOTOR");
    REQUIRE(ini != std::string::npos);
    const size_t fin = cm.find(')', ini);
    REQUIRE(fin != std::string::npos);
    std::set<std::string> enCMake;
    size_t p = ini;
    while ((p = cm.find("src/motor/", p)) != std::string::npos && p < fin) {
        size_t e = p;
        while (e < fin && cm[e] != '\r' && cm[e] != '\n' && cm[e] != ' ') ++e;
        enCMake.insert(cm.substr(p, e - p));
        p = e;
    }
    std::set<std::string> enTests;
    for (const char* a : FuenteMotor::ARCHIVOS) {
        const std::string s = a;
        if (s.rfind("src/motor/", 0) == 0) enTests.insert(s);
    }
    CHECK(enCMake.size() >= 10);
    CHECK(enCMake == enTests);
}

TEST_CASE("Estructura del motor: cada modulo existe y entra por Motor.h") {
    const std::string h = FuenteMotor::leerArchivo(raizEM() + "src/Motor.h");
    REQUIRE_FALSE(h.empty());
    CHECK(h.find("#pragma once") != std::string::npos);
    for (const char* a : FuenteMotor::ARCHIVOS) {
        const std::string s = a;
        if (s.rfind("src/motor/", 0) != 0) continue;
        CAPTURE(s);
        const std::string t = FuenteMotor::leerArchivo(raizEM() + s);
        REQUIRE_FALSE(t.empty());
        CHECK(t.find("#include \"../Motor.h\"") != std::string::npos);
    }
    const std::string m = FuenteMotor::leerArchivo(raizEM() + "src/main.cpp");
    CHECK(m.find("#include \"Motor.h\"") != std::string::npos);
    CHECK(m.find("int main() {") != std::string::npos);
    // El arranque y el bucle (~8 100 lineas hoy); el monolito eran ~68 700.
    CHECK(lineas(m) < 12000);
}

TEST_CASE("Estructura del motor: stb_image se implementa una sola vez") {
    const std::string todo = FuenteMotor::leer(raizEM());
    CHECK(todo.find("#define STB_IMAGE_IMPLEMENTATION") == std::string::npos);
    const std::string stb = FuenteMotor::leerArchivo(raizEM() + "src/motor/Stb.cpp");
    size_t n = 0, p = 0;
    while ((p = stb.find("#define STB_IMAGE_IMPLEMENTATION", p)) != std::string::npos) { ++n; ++p; }
    CHECK(n == 1);
}
