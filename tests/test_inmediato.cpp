#include <doctest/doctest.h>
#include "render/Inmediato.h"

#include <vector>

// ============================================================================
// EL GRABADOR DE DIBUJO INMEDIATO (render/Inmediato.h), SIN GPU
// ============================================================================
// Un backend falso apunta lo que le llega. Lo que importa comprobar es que el
// grabador da EXACTAMENTE lo que habria dibujado glBegin/glEnd: mismos
// vertices, mismos colores, mismo orden, y el color "actual" del API igual
// que tras un glEnd de verdad.
// ============================================================================

using namespace Render::Inmediato;

namespace {
struct Falso {
    struct Llamada { unsigned modo; std::vector<Vertice> v; };
    std::vector<Llamada> dibujos;
    float color[4] = { 0.5f, 0.25f, 0.125f, 1.0f };   // lo que "tiene" el API
    float tex[2] = { 0.0f, 0.0f };
    int lecturas = 0;

    static Falso& de(void* c) { return *static_cast<Falso*>(c); }
    void conectar(Grabadora& g) {
        g.backend.ctx = this;
        g.backend.dibujar = [](void* c, unsigned m, const Vertice* v, int n) {
            de(c).dibujos.push_back({ m, std::vector<Vertice>(v, v + n) });
            de(c).color[0] = -9.0f;   // como OpenGL: tras un array, el color queda indefinido
        };
        g.backend.leerActual = [](void* c, float col[4], float t[2]) {
            for (int i = 0; i < 4; ++i) col[i] = de(c).color[i];
            t[0] = de(c).tex[0]; t[1] = de(c).tex[1];
            ++de(c).lecturas;
        };
        g.backend.fijarColor = [](void* c, const float col[4]) { for (int i = 0; i < 4; ++i) de(c).color[i] = col[i]; };
        g.backend.fijarTex = [](void* c, const float t[2]) { de(c).tex[0] = t[0]; de(c).tex[1] = t[1]; };
    }
};

void cuadro(Grabadora& g, float x) {
    g.empezar(CUADROS);
    g.vertice(x, 0, 0); g.vertice(x + 1, 0, 0); g.vertice(x + 1, 1, 0); g.vertice(x, 1, 0);
    g.terminar();
}
} // namespace

TEST_CASE("Inmediato: sin grupo, cada glEnd es un dibujo con sus vertices tal cual") {
    Grabadora g; Falso f; f.conectar(g);
    cuadro(g, 0);
    cuadro(g, 5);
    REQUIRE(f.dibujos.size() == 2);
    CHECK(f.dibujos[0].modo == CUADROS);
    REQUIRE(f.dibujos[1].v.size() == 4);
    CHECK(f.dibujos[1].v[0].x == doctest::Approx(5.0f));
    CHECK(f.dibujos[1].v[2].y == doctest::Approx(1.0f));
    CHECK(g.est.lotes == 2);
    CHECK(g.est.dibujos == 2);
}

TEST_CASE("Inmediato: el primer glBegin lee el color del API una sola vez") {
    Grabadora g; Falso f; f.conectar(g);
    cuadro(g, 0);
    cuadro(g, 1);
    CHECK(f.lecturas == 1);
    // El vertice lleva el color que tenia el API (glColor de antes del grabador).
    CHECK(f.dibujos[0].v[0].r == doctest::Approx(0.5f));
    CHECK(f.dibujos[0].v[0].b == doctest::Approx(0.125f));
}

TEST_CASE("Inmediato: en un grupo, los cuadros seguidos salen en UNA llamada") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo lote(g);
        for (int i = 0; i < 40; ++i) cuadro(g, (float)i);   // una frase de 40 letras
        CHECK(f.dibujos.empty());                            // aun nada: esta pendiente
    }
    REQUIRE(f.dibujos.size() == 1);
    CHECK(f.dibujos[0].v.size() == 160);
    CHECK(f.dibujos[0].v[159].x == doctest::Approx(39.0f));  // el orden se respeta
    CHECK(g.est.lotes == 40);
    CHECK(g.est.dibujos == 1);
}

TEST_CASE("Inmediato: los colores van en cada vertice, aunque cambien entre lotes") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo lote(g);
        g.color(0, 0, 0, 0.9f); cuadro(g, 0);    // la sombra
        g.color(1, 1, 1, 1);    cuadro(g, 0);    // el texto
    }
    REQUIRE(f.dibujos.size() == 1);
    CHECK(f.dibujos[0].v[0].a == doctest::Approx(0.9f));
    CHECK(f.dibujos[0].v[4].r == doctest::Approx(1.0f));
    // Y al acabar, el color actual del API es el ultimo pedido (tras un glEnd real).
    CHECK(f.color[0] == doctest::Approx(1.0f));
}

TEST_CASE("Inmediato: un glColor dentro de glBegin cambia los vertices siguientes y el color final") {
    Grabadora g; Falso f; f.conectar(g);
    g.empezar(TRIANGULOS);
    g.color(1, 0, 0, 1); g.vertice(0, 0, 0);
    g.color(0, 1, 0, 1); g.vertice(1, 0, 0);
    g.color(0, 0, 1, 1); g.vertice(0, 1, 0);
    g.terminar();
    REQUIRE(f.dibujos.size() == 1);
    CHECK(f.dibujos[0].v[0].r == doctest::Approx(1.0f));
    CHECK(f.dibujos[0].v[1].g == doctest::Approx(1.0f));
    CHECK(f.dibujos[0].v[2].b == doctest::Approx(1.0f));
    // El backend dejo el color "indefinido" (-9): el grabador lo devolvio al ultimo.
    CHECK(f.color[0] == doctest::Approx(0.0f));
    CHECK(f.color[2] == doctest::Approx(1.0f));
}

TEST_CASE("Inmediato: las tiras y los abanicos no se juntan nunca") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo lote(g);
        for (int k = 0; k < 2; ++k) {
            g.empezar(TIRA_TRIANGULOS);
            g.vertice(0, 0, 0); g.vertice(1, 0, 0); g.vertice(0, 1, 0); g.vertice(1, 1, 0);
            g.terminar();
        }
    }
    CHECK(f.dibujos.size() == 2);
}

TEST_CASE("Inmediato: cambiar de primitiva dentro del grupo vacia lo pendiente, en orden") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo lote(g);
        cuadro(g, 0);
        g.empezar(LINEAS); g.vertice(0, 0, 0); g.vertice(1, 1, 0); g.terminar();
        cuadro(g, 2);
    }
    REQUIRE(f.dibujos.size() == 3);
    CHECK(f.dibujos[0].modo == CUADROS);
    CHECK(f.dibujos[1].modo == LINEAS);
    CHECK(f.dibujos[2].modo == CUADROS);
}

TEST_CASE("Inmediato: un cuadro a medias se descarta y no descoloca a los demas") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo lote(g);
        g.empezar(CUADROS); g.vertice(9, 9, 9); g.vertice(9, 9, 9); g.vertice(9, 9, 9); g.terminar();
        cuadro(g, 1);
    }
    REQUIRE(f.dibujos.size() == 1);
    REQUIRE(f.dibujos[0].v.size() == 4);
    CHECK(f.dibujos[0].v[0].x == doctest::Approx(1.0f));
}

TEST_CASE("Inmediato: glVertex fuera de glBegin no dibuja nada (como OpenGL)") {
    Grabadora g; Falso f; f.conectar(g);
    g.vertice(1, 2, 3);
    g.vaciar();
    CHECK(f.dibujos.empty());
}

TEST_CASE("Inmediato: olvidar obliga a releer el color al siguiente glBegin") {
    Grabadora g; Falso f; f.conectar(g);
    cuadro(g, 0);
    CHECK(f.lecturas == 1);
    f.color[0] = 0.75f; f.color[1] = 0.0f; f.color[2] = 0.0f; f.color[3] = 1.0f;   // un glPopAttrib lo cambio
    g.olvidar();
    cuadro(g, 0);
    CHECK(f.lecturas == 2);
    CHECK(f.dibujos[1].v[0].r == doctest::Approx(0.75f));
}

TEST_CASE("Inmediato: un glColor fuera de glBegin va al API en el acto") {
    Grabadora g; Falso f; f.conectar(g);
    g.color(0.2f, 0.3f, 0.4f, 0.5f);
    CHECK(f.color[3] == doctest::Approx(0.5f));
    g.texCoord(0.25f, 0.75f);
    CHECK(f.tex[1] == doctest::Approx(0.75f));
    // Y como color y textura ya se conocen, empezar no pregunta nada.
    cuadro(g, 0);
    CHECK(f.lecturas == 0);
    CHECK(f.dibujos[0].v[0].u == doctest::Approx(0.25f));
}

TEST_CASE("Inmediato: los grupos anidados solo vacian al cerrar el de fuera") {
    Grabadora g; Falso f; f.conectar(g);
    {
        Grupo a(g);
        cuadro(g, 0);
        {
            Grupo b(g);
            cuadro(g, 1);
        }
        CHECK(f.dibujos.empty());
        cuadro(g, 2);
    }
    REQUIRE(f.dibujos.size() == 1);
    CHECK(f.dibujos[0].v.size() == 12);
}
