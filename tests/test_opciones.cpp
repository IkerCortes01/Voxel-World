#include <doctest/doctest.h>
#include "ui/Opciones.h"
#include "ui/NombreItem.h"
#include <cstdio>
#include <cstring>
#include <iterator>
#include <set>
#include <string>

using namespace Opciones;

// ---------------------------------------------------------------------------
// LA PARED: 32 secciones de 10 botones
// ---------------------------------------------------------------------------
TEST_CASE("Opciones: son 320, en 32 secciones de 10, en orden") {
    CHECK(NUM_SECCIONES == 32);
    CHECK(POR_SECCION == 10);
    CHECK(NUM == NUM_SECCIONES * POR_SECCION);
    int n[NUM_SECCIONES] = {};
    for (int i = 0; i < NUM; ++i) {
        // La tabla va seccion a seccion: el id dice en que seccion esta.
        CHECK(def(i).seccion == i / POR_SECCION);
        CHECK(seccionDe(i) == i / POR_SECCION);
        CHECK(posicionEnSeccion(i) == i % POR_SECCION);
        CHECK(opcionDeSeccion(i / POR_SECCION, i % POR_SECCION) == i);
        ++n[def(i).seccion];
    }
    for (int s = 0; s < NUM_SECCIONES; ++s) CHECK(n[s] == POR_SECCION);
}

TEST_CASE("Opciones: cada clave de opciones.txt es unica") {
    std::set<std::string> vistas;
    for (int i = 0; i < NUM; ++i) {
        const std::string c = def(i).clave;
        CHECK(!c.empty());
        CHECK(c.find('=') == std::string::npos);
        CHECK(c.find(' ') == std::string::npos);
        CHECK(vistas.insert(c).second);
    }
}

TEST_CASE("Opciones: los valores de fabrica caen dentro y en su escalon") {
    for (int i = 0; i < NUM; ++i) {
        const Def& d = def(i);
        CAPTURE(d.clave);
        CHECK(d.min <= d.max);
        CHECK(d.paso >= 1);
        CHECK(d.porDefecto >= d.min);
        CHECK(d.porDefecto <= d.max);
        CHECK((d.porDefecto - d.min) % d.paso == 0);
        if (d.tipo == LISTA) CHECK(d.etiquetas != nullptr);
        else CHECK(d.etiquetas == nullptr);
    }
}

TEST_CASE("Opciones: cada lista tiene una etiqueta por valor") {
    struct Lista { const char* const* p; int n; };
    const Lista L[] = {
        { NO_SI, (int)std::size(NO_SI) }, { DIFUMINADO_E, (int)std::size(DIFUMINADO_E) },
        { SUAVIDAD_E, (int)std::size(SUAVIDAD_E) }, { LIMITE_E, (int)std::size(LIMITE_E) },
        { FLUIDEZ_E, (int)std::size(FLUIDEZ_E) }, { VELOCIDAD_E, (int)std::size(VELOCIDAD_E) },
        { DETALLE_E, (int)std::size(DETALLE_E) }, { FPS_MIN_E, (int)std::size(FPS_MIN_E) },
        { CERCANO_E, (int)std::size(CERCANO_E) }, { FPS_PAUSA_E, (int)std::size(FPS_PAUSA_E) },
        { NUBES_HZ_E, (int)std::size(NUBES_HZ_E) }, { GROSOR_E, (int)std::size(GROSOR_E) },
        { CLIMA_E, (int)std::size(CLIMA_E) }, { HORA_TEMPRANO_E, (int)std::size(HORA_TEMPRANO_E) },
        { PART_MAX_E, (int)std::size(PART_MAX_E) }, { TIEMPO_E, (int)std::size(TIEMPO_E) },
        { NOCHES_E, (int)std::size(NOCHES_E) }, { AUTOGUARDADO_E, (int)std::size(AUTOGUARDADO_E) },
        { DOBLE_TOQUE_E, (int)std::size(DOBLE_TOQUE_E) }, { LOG_LENTO_E, (int)std::size(LOG_LENTO_E) },
        { TECLAS_E, (int)std::size(TECLAS_E) },
    };
    CHECK((int)std::size(TECLAS_E) == NUM_TECLAS);
    for (int i = 0; i < NUM; ++i) {
        const Def& d = def(i);
        if (d.tipo != LISTA) continue;
        CAPTURE(d.clave);
        int n = -1;
        for (const Lista& l : L) if (l.p == d.etiquetas) n = l.n;
        REQUIRE(n > 0);                       // usa una lista conocida
        CHECK(n == d.max - d.min + 1);
    }
}

// ---------------------------------------------------------------------------
// DE FABRICA, EL JUEGO DE SIEMPRE
// ---------------------------------------------------------------------------
TEST_CASE("Opciones: los valores por defecto dejan el juego como estaba") {
    Valores o;
    const LuzShader l = luzShader(o);
    CHECK(l.brillo == doctest::Approx(1.0f));
    CHECK(l.intensidad == doctest::Approx(1.0f));
    CHECK(l.saturacion == doctest::Approx(1.0f));
    CHECK(l.luzMinima == doctest::Approx(0.0f));
    CHECK(l.gamma == doctest::Approx(1.0f));
    CHECK(inicioNiebla(o) == doctest::Approx(0.0f));
    CHECK(pasosDeLuz(o) == 32);
    // PEDIDO: "que este por defecto a 200-100 fps": tope 200, suelo 100.
    // PEDIDO (2026-12-06): "que vaya a 300 fps o mas": el tope de fabrica, 300.
    CHECK(limiteFps(o) == 1000);   // y luego "500", y luego "que valla a 1000 fps maximo"
    CHECK(std::string(o.texto(VELOCIDAD_RENDER)) == "1000");
    CHECK(hzAnimales(o) == 0);
    // PEDIDO: "mejora la optimizacion a 100 fps por defecto para siempre".
    CHECK(fpsMinimo(o) == 100);
    CHECK(std::string(o.texto(FPS_MINIMO)) == "100");
    {
        // Todos los escalones siguen ahi, de menor a mayor, y el indice 4 de
        // un opciones.txt antiguo (era 120) ahora es 100.
        Valores e;
        int antes = 0;
        for (int v = def(FPS_MINIMO).min; v <= def(FPS_MINIMO).max; ++v) {
            e.poner(FPS_MINIMO, v);
            CHECK(fpsMinimo(e) > antes);
            antes = fpsMinimo(e);
        }
        CHECK(antes == 120);
        e.poner(FPS_MINIMO, 4);
        CHECK(fpsMinimo(e) == 100);
        e.poner(FPS_MINIMO, 2);
        CHECK(fpsMinimo(e) == 60);
    }
    CHECK(radioAnimalesChunks(o) == doctest::Approx(8.0f));
    CHECK(o[OPTIMIZACION] == 1);
    CHECK(factorVelocidad(o[CARGA_CHUNKS]) == doctest::Approx(1.0f));
}

TEST_CASE("Opciones: de fabrica, cada ajuste reproduce la constante de antes") {
    Valores o;
    // El HUD, un poco mas grande (lo pedido); todo lo demas, como estaba.
    CHECK(escalaHud(o) == doctest::Approx(1.50f));   // PEDIDO: HUD mas grande (150 %)
    CHECK(o[FOV] == 70);
    CHECK(planoCercano(o) == doctest::Approx(0.05f));
    CHECK(nubesCadaS(o) == doctest::Approx(0.125));
    CHECK(climaFijo(o) == -1);
    CHECK(velocidadTiempo(o) == doctest::Approx(1.0));
    CHECK(factorNoches(o) == doctest::Approx(1.0));
    CHECK(autoguardadoSeg(o) == doctest::Approx(30.0f));
    CHECK(dobleToque(o) == doctest::Approx(0.35));
    CHECK(umbralFrameLento(o) == doctest::Approx(0.10));
    CHECK(horaDespertarExtra(o) == doctest::Approx(0.0));
    CHECK(horaTempranoExtra(o) == doctest::Approx(0.0));
    CHECK(fpsEnPausa(o) == 60);     // en pausa y en los menus no hace falta mas
    CHECK(o[HORA_INICIO] == 7);
    CHECK(grosorLinea(o[MIRA_GROSOR]) == doctest::Approx(1.5f));
    CHECK(grosorLinea(o[CONTORNO_GROSOR]) == doctest::Approx(1.5f));
    // Las medidas del HUD son las que estaban escritas a mano.
    CHECK(o[BARRAS_ANCHO] == 260); CHECK(o[BARRAS_ALTO] == 20); CHECK(o[BARRAS_SEPARACION] == 7);
    CHECK(o[BRUJULA_GRADOS] == 75); CHECK(o[BRUJULA_ALTO] == 30); CHECK(o[BRUJULA_LETRA] == 12);
    CHECK(o[TERMO_ANCHO] == 170); CHECK(o[TERMO_ALTO] == 9); CHECK(o[TERMO_ALTURA] == 74);
    CHECK(o[HOTBAR_CASILLA] == 50); CHECK(o[HOTBAR_SEPARACION] == 4); CHECK(o[HOTBAR_ALTURA] == 80);
    CHECK(f(o, HOTBAR_ICONO) * 50.0f == doctest::Approx(40.0f));
    CHECK(o[MIRA_TAMANO] == 5);
    // Los multiplicadores de las secciones de juego valen 100 %.
    for (int s : { S_MOVIMIENTO, S_SALTO, S_PASOS, S_AMBIENTE, S_VIDA, S_ENERGIA, S_PECARIES }) {
        for (int k = 0; k < POR_SECCION; ++k) {
            const int id = opcionDeSeccion(s, k);
            CAPTURE(def(id).clave);
            if (def(id).tipo == PORCENTAJE) CHECK(o[id] == 100);
        }
    }
}

TEST_CASE("Opciones: las teclas de fabrica son las de siempre y no se pisan") {
    Valores o;
    CHECK(tecla(o, T_ADELANTE) == 'W');
    CHECK(tecla(o, T_ATRAS) == 'S');
    CHECK(tecla(o, T_IZQUIERDA) == 'A');
    CHECK(tecla(o, T_DERECHA) == 'D');
    CHECK(tecla(o, T_SALTAR) == 32);
    CHECK(tecla(o, T_INVENTARIO) == 'E');
    CHECK(tecla(o, T_PANTALLA) == 300);     // GLFW_KEY_F11
    CHECK(tecla(o, T_OCULTAR_HUD) == 290);  // GLFW_KEY_F1
    CHECK(tecla(o, T_DEPURAR) == 292);      // GLFW_KEY_F3
    CHECK(codigoTecla(-1) == -1);
    CHECK(codigoTecla(NUM_TECLAS) == -1);
    std::set<int> usadas;
    for (int id = T_ADELANTE; id <= T_AGUA; ++id) {
        CAPTURE(def(id).clave);
        CHECK(usadas.insert(tecla(o, id)).second);
    }
}

TEST_CASE("Opciones: el limite de FPS no baja de 60") {
    Valores o;
    for (int v = def(VELOCIDAD_RENDER).min; v <= def(VELOCIDAD_RENDER).max; ++v) {
        o.poner(VELOCIDAD_RENDER, v);
        const int l = limiteFps(o);
        CHECK((l == 0 || l >= 60));
    }
}

TEST_CASE("Opciones: las flechas y la barra no se salen del rango") {
    Valores o;
    for (int i = 0; i < NUM; ++i) {
        for (int k = 0; k < 40; ++k) o.siguiente(i);
        CHECK(o[i] >= def(i).min);
        CHECK(o[i] <= def(i).max);
        for (int k = 0; k < 40; ++k) o.anterior(i);
        CHECK(o[i] >= def(i).min);
        o.ponerFraccion(i, 2.0f);
        CHECK(o[i] <= def(i).max);
        o.ponerFraccion(i, -1.0f);
        CHECK(o[i] == def(i).min);
    }
}

TEST_CASE("Opciones: la oscuridad aclara por debajo de 50 y hunde por encima") {
    Valores o;
    o.poner(OSCURIDAD, 0);
    CHECK(luzShader(o).luzMinima > 0.0f);
    CHECK(luzShader(o).gamma == doctest::Approx(1.0f));
    o.poner(OSCURIDAD, 100);
    CHECK(luzShader(o).luzMinima == doctest::Approx(0.0f));
    CHECK(luzShader(o).gamma > 1.0f);
}

TEST_CASE("Opciones: todo lo que sale en pantalla se puede dibujar") {
    Valores o;
    for (int i = 0; i < NUM; ++i) {
        CAPTURE(def(i).clave);
        for (const char* p = def(i).nombre; *p; ++p)
            CHECK((NombreItem::caracterDibujable(*p) || *p == '%'));
        for (int v = def(i).min; v <= def(i).max; v += def(i).paso) {
            o.poner(i, v);
            for (char ch : o.texto(i))
                CHECK((NombreItem::caracterDibujable(ch) || ch == '%'));
        }
    }
    for (int s = 0; s < NUM_SECCIONES; ++s) {
        CHECK(std::strlen(nombreSeccion(s)) > 0);
        for (const char* p = nombreSeccion(s); *p; ++p)
            CHECK(NombreItem::caracterDibujable(*p));
    }
}

TEST_CASE("Opciones: se guardan y se cargan, menos la distancia") {
    Valores o;
    o.poner(BRILLO, 130);
    o.poner(VSYNC, 1);
    o.poner(SATURACION, 40);
    o.poner(DISTANCIA, 50);
    o.poner(ESCALA_HUD, 150);
    o.poner(MIRA_ROJO, 100);
    o.poner(T_ADELANTE, 0);          // ADELANTE en la A
    o.poner(LOG_FPS, 0);
    const std::string ruta = "opciones_prueba.txt";
    REQUIRE(guardar(o, ruta));
    Valores l;
    REQUIRE(cargar(l, ruta));
    std::remove(ruta.c_str());
    CHECK(l[BRILLO] == 130);
    CHECK(l[VSYNC] == 1);
    CHECK(l[SATURACION] == 40);
    CHECK(l[ESCALA_HUD] == 150);
    CHECK(l[MIRA_ROJO] == 100);
    CHECK(l[T_ADELANTE] == 0);
    CHECK(l[LOG_FPS] == 0);
    CHECK(l[DISTANCIA] == def(DISTANCIA).porDefecto);
}
