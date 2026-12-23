// RENDIMIENTO, RONDA 2 (2026-12-20). PEDIDO: "mejora el rendimiento,tiempo de
// carga". Comprobaciones de fuente de lo que no se puede ejecutar sin ventana
// ni GL: el orden de las cosas en el arranque y en el primer cuadro.
#include "doctest/doctest.h"

#include <cstdio>
#include <string>

namespace {
std::string leerMain() {
    std::FILE* f = std::fopen(RAIZ_PROYECTO "/src/main.cpp", "rb");
    if (!f) return {};
    std::string s;
    char buf[1 << 16];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    std::fclose(f);
    return s;
}
size_t en(const std::string& s, const char* que, size_t desde = 0) { return s.find(que, desde); }
}

TEST_CASE("Rendimiento r2: el menu no espera al dispositivo de audio") {
    const std::string src = leerMain();
    REQUIRE_FALSE(src.empty());
    const size_t m = en(src, "\nint main() {");
    REQUIRE(m != std::string::npos);
    // Se abre en su hilo antes de glfwInit...
    const size_t empieza = en(src, "g_audioDeArranque.empezar();", m);
    const size_t glfw = en(src, "if (!glfwInit()) {", m);
    REQUIRE(empieza != std::string::npos);
    REQUIRE(glfw != std::string::npos);
    CHECK(empieza < glfw);
    // ...ya no hay join antes del bucle: se recoge sin esperar...
    const size_t bucle = en(src, "while (!glfwWindowShouldClose(window))", m);
    REQUIRE(bucle != std::string::npos);
    const std::string antes = src.substr(m, bucle - m);
    CHECK(antes.find("hiloAudio.t.join()") == std::string::npos);
    CHECK(antes.find("g_audioDeArranque.recoger(false);") != std::string::npos);
    // ...en el bucle, esperando solo fuera del menu...
    CHECK(en(src, "g_audioDeArranque.recoger(g_gameState->screenState != SCREEN_MAIN_MENU);", bucle) != std::string::npos);
    // ...nadie toca el mezclador antes (clic y golpes miran g_audioListo)...
    CHECK(en(src, "if (!g_audioListo.load()) return;") != std::string::npos);
    CHECK(en(src, "!g_audioListo.load() || !g_audioMixer.isReady()") != std::string::npos);
    // ...y al cerrar se espera al hilo antes de shutdown().
    const size_t une = en(src, "if (g_audioDeArranque.hilo.joinable()) g_audioDeArranque.hilo.join();");
    const size_t cierra = en(src, "    g_audioMixer.shutdown();");
    REQUIRE(une != std::string::npos);
    REQUIRE(cierra != std::string::npos);
    CHECK(une < cierra);
}

TEST_CASE("Rendimiento r2: la cache comprimida del cuerpo se llena en otro hilo") {
    const std::string src = leerMain();
    // Arranca tras los shaders del terreno (ya hay glGenerateMipmap)...
    const size_t shaders = en(src, "marcaDeArranque(\"shaders del terreno (compilar y enlazar)\");");
    const size_t empieza = en(src, "CuerpoEnFondo::empezar(window);");
    REQUIRE(shaders != std::string::npos);
    REQUIRE(empieza != std::string::npos);
    CHECK(shaders < empieza);
    // ...prepararCuerpoGPU espera al hilo antes de leer la cache...
    const size_t prep = en(src, "bool prepararCuerpoGPU() {");
    REQUIRE(prep != std::string::npos);
    const size_t espera = en(src, "CuerpoEnFondo::esperar();", prep);
    const size_t lee = en(src, "CuerpoGL::subirTexturaArchivo(", prep);
    REQUIRE(espera != std::string::npos);
    REQUIRE(lee != std::string::npos);
    CHECK(espera < lee);
    // ...hace lo mismo que subirTextura (DXT1 + glGenerateMipmap) y guarda...
    const size_t fondo = en(src, "namespace CuerpoEnFondo {");
    REQUIRE(fondo != std::string::npos);
    const std::string f = src.substr(fondo, prep - fondo);
    CHECK(f.find("(GLint)CuerpoGL::DXT1") != std::string::npos);
    CHECK(f.find("Render::pglGenerateMipmap(GL_TEXTURE_2D);") != std::string::npos);
    CHECK(f.find("CuerpoGL::CacheTexturas::guardar(") != std::string::npos);
    // ...con la clave del contexto PRINCIPAL, y antes de cerrar GLFW se espera.
    CHECK(f.find("CuerpoGL::CacheTexturas::ruta(archivo)") < f.find("hilo = std::thread"));
    const size_t ventana = en(src, "g_faseCierre = \"ventana\";");
    REQUIRE(ventana != std::string::npos);
    CHECK(en(src, "CuerpoEnFondo::esperar();", ventana) < en(src, "glfwTerminate();", ventana));
}

TEST_CASE("Rendimiento r2: los tramos de dibujo solo cuentan dentro del cuadro") {
    const std::string src = leerMain();
    const size_t t = en(src, "struct TramoStream {");
    REQUIRE(t != std::string::npos);
    const std::string tramo = src.substr(t, 1500);
    CHECK(tramo.find("if (!abierto) return;") != std::string::npos);
    CHECK(tramo.find("++n; abierto = true;") != std::string::npos);
    CHECK(en(src, "g_tramoDibujo.corte(5, true);") != std::string::npos);
    CHECK(en(src, "g_tramoStream.corte(5, true);") != std::string::npos);
}

TEST_CASE("Rendimiento r2: lo del primer cuadro se adelanta a la carga") {
    const std::string src = leerMain();
    // Los cuadros del agua, en otro hilo al acabar la fase 3...
    const size_t f3 = en(src, "} else if (fase == 3) {");
    const size_t f4 = en(src, "} else if (fase == 4) {", f3);
    REQUIRE(f3 != std::string::npos);
    REQUIRE(f4 != std::string::npos);
    CHECK(src.substr(f3, f4 - f3).find("g_textureManager->prepararAguaAnimadaEnFondo();") != std::string::npos);
    // ...y animarAguaEnArray lo recoge antes de usarlos.
    const size_t anima = en(src, "void animarAguaEnArray(double t) {");
    REQUIRE(anima != std::string::npos);
    CHECK(en(src, "if (aguaHilo.joinable()) aguaHilo.join();", anima) < en(src, "if (!aguaAnimPreparada) prepararAguaAnimada();", anima));
    // En el hilo, el volteo de stb es el del hilo (el global es del principal).
    // (2026-12-22: con StbVolteo::cargarGif, que pone el del hilo en CUALQUIER hilo.)
    CHECK(en(src, "unsigned char* todos = StbVolteo::cargarGif(datos.data(), (int)tam, &retardos, &w, &h, &n, &canales, 4, false);") != std::string::npos);
    // La pantalla de carga prepara el cuerpo, el musgo y el agua, despues del cesped.
    const size_t cesped = en(src, "if (g_cargaDeArranque.hecha) g_gameState->world.prepararCespedDenso();");
    REQUIRE(cesped != std::string::npos);
    const size_t pre = en(src, "static int precalentado = 0;", cesped);
    REQUIRE(pre != std::string::npos);
    const std::string p = src.substr(pre, 600);
    CHECK(p.find("prepararCuerpoGPU();") != std::string::npos);
    CHECK(p.find("prepararMusgoGPU();") != std::string::npos);
    CHECK(p.find("animarAguaEnArray(g_relojMundo);") != std::string::npos);
    CHECK(en(src, "void prepararMusgoGPU() { dibujarMusgoGPU(true); }") != std::string::npos);
}
