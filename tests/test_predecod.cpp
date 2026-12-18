#include <doctest/doctest.h>
#include "stb/stb_image.h"          // solo declaraciones: la implementacion esta en test_items_sueltos.cpp
#include "render/Predecod.h"

#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

// ============================================================================
// ⭐ PREDECOD CON VARIOS HILOS: LAS MISMAS IMAGENES, BYTE A BYTE
// ============================================================================
// PEDIDO: "has un agente que mejore el rendiminto y tiempo de carga y
// actualizacion". La descompresion del arranque paso de un hilo a varios
// (render/Predecod.h). Lo que NO puede cambiar es lo que sale: cada imagen
// tiene que ser exactamente la de stbi_load con el volteo vertical, la pida el
// principal antes, durante o despues de que un hilo la haga.
// ============================================================================

namespace {

std::string raiz() {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    return r;
#else
    return {};
#endif
}

std::vector<std::string> unasTexturas(size_t cuantas) {
    std::vector<std::string> v;
    const std::string dir = raiz() + "resourcepacks/Textures/Blocks/";
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        if (e.path().extension() != ".png") continue;
        v.push_back(e.path().string());
        if (v.size() >= cuantas) break;
    }
    return v;
}

struct Ref { std::vector<unsigned char> px; int w = 0, h = 0, c = 0; };

Ref referencia(const std::string& ruta) {
    Ref r;
    stbi_set_flip_vertically_on_load_thread(1);
    unsigned char* p = stbi_load(ruta.c_str(), &r.w, &r.h, &r.c, STBI_rgb_alpha);
    stbi_set_flip_vertically_on_load_thread(0);
    if (p) { r.px.assign(p, p + (size_t)r.w * r.h * 4); stbi_image_free(p); }
    return r;
}

// Pide todas en orden y compara con la referencia.
void comprobarTodas(Predecod::Cola& cola, const std::vector<std::string>& rutas) {
    stbi_set_flip_vertically_on_load_thread(1);      // el principal tambien voltea
    for (const std::string& ruta : rutas) {
        const Ref ref = referencia(ruta);
        stbi_set_flip_vertically_on_load_thread(1);
        int w = 0, h = 0, c = 0;
        unsigned char* p = cola.cargar(ruta.c_str(), &w, &h, &c);
        REQUIRE(p != nullptr);
        CHECK(w == ref.w);
        CHECK(h == ref.h);
        CHECK(c == ref.c);
        CHECK(std::memcmp(p, ref.px.data(), ref.px.size()) == 0);
        stbi_image_free(p);
    }
    stbi_set_flip_vertically_on_load_thread(0);
}

} // namespace

TEST_CASE("Predecod: con 1, 2 y 3 hilos da lo mismo que stbi_load") {
    const std::vector<std::string> rutas = unasTexturas(48);   // mas que el TOPE (32)
    REQUIRE(rutas.size() >= 40);
    for (int hilos : { 1, 2, 3 }) {
        CAPTURE(hilos);
        Predecod::Cola cola;
        cola.empezar(rutas, hilos);
        comprobarTodas(cola, rutas);
        cola.cerrar();
        cola.esperarFin();
        CHECK_FALSE(cola.vivo());
    }
}

TEST_CASE("Predecod: pedirlas al reves (el principal se adelanta a los hilos)") {
    std::vector<std::string> rutas = unasTexturas(40);
    REQUIRE(rutas.size() >= 40);
    Predecod::Cola cola;
    cola.empezar(rutas, 3);
    std::vector<std::string> alReves(rutas.rbegin(), rutas.rend());
    comprobarTodas(cola, alReves);
    cola.cerrar();
    cola.esperarFin();
}

TEST_CASE("Predecod: una ruta que no existe falla igual que stbi_load, sin colgarse") {
    std::vector<std::string> rutas = unasTexturas(4);
    rutas.insert(rutas.begin() + 1, raiz() + "resourcepacks/Textures/Blocks/__no_existe__.png");
    Predecod::Cola cola;
    cola.empezar(rutas, 2);
    int w = 0, h = 0, c = 0;
    stbi_set_flip_vertically_on_load_thread(1);
    for (size_t i = 0; i < rutas.size(); ++i) {
        unsigned char* p = cola.cargar(rutas[i].c_str(), &w, &h, &c);
        if (i == 1) CHECK(p == nullptr);
        else { CHECK(p != nullptr); stbi_image_free(p); }
    }
    stbi_set_flip_vertically_on_load_thread(0);
    cola.cerrar();
    cola.esperarFin();
}

TEST_CASE("Predecod: cerrar a mitad no deja hilos vivos ni imagenes") {
    const std::vector<std::string> rutas = unasTexturas(48);
    REQUIRE(rutas.size() >= 40);
    Predecod::Cola cola;
    cola.empezar(rutas, 3);
    int w = 0, h = 0, c = 0;
    stbi_set_flip_vertically_on_load_thread(1);
    unsigned char* p = cola.cargar(rutas[0].c_str(), &w, &h, &c);
    CHECK(p != nullptr);
    if (p) stbi_image_free(p);
    stbi_set_flip_vertically_on_load_thread(0);
    cola.cerrar();
    cola.esperarFin();
    CHECK_FALSE(cola.vivo());
    CHECK_FALSE(cola.falta(rutas[5]));
}

TEST_CASE("Predecod: los hilos por defecto, entre 1 y 3") {
    const int n = Predecod::hilosPorDefecto();
    CHECK(n >= 1);
    CHECK(n <= 3);
}
