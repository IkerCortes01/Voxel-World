// ⭐⭐ LAS HOJAS YA NO SON BLOQUES: SON EL FOLLAJE DEL ARBOL (src/FollajeArbol.h), 2026-12-20.
// PEDIDO: "has que las hojas no sean bloques, que sean totalmente el item de
// Hoja, que tambien debe estar en el inventario de creativo [...] se muevan
// con el aire y con el jugador reaccionan sin perder su forma [...] y no
// ocupen casillas, si no que sean modelos que dependen de las ramas".
#include "doctest/doctest.h"
#include "FuenteMotor.h"   // el motor ya no es solo main.cpp (2026-12-23)

#include "FollajeArbol.h"
#include "render/Follaje3D.h"
#include "PalettedStorage.h"
#include "LuzCielo.h"
#include "CatalogoCreativo.h"
#include "Horno.h"
#include "fauna/Colibri.h"

#include <cmath>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace {
// Fuerza un modo mientras vive y deja el del entorno al salir.
struct Modo {
    explicit Modo(int m) { Follaje::modoForzado() = m; }
    ~Modo() { Follaje::modoForzado() = -1; }
};

const BlockType HOJAS[] = {
    BLOCK_LEAVES, BLOCK_LEAVES_ENCINO, BLOCK_LEAVES_OYAMEL, BLOCK_LEAVES_OCOTE, BLOCK_LEAVES_OCOTE_CHINO,
    BLOCK_LEAVES_OCOTE_CHINO_RAMA, BLOCK_LEAVES_OCOTE_RAMA, BLOCK_LEAVES_PATULA, BLOCK_LEAVES_PINONERO,
    BLOCK_LEAVES_ALTURAS, BLOCK_LEAVES_PSEUDOSTROBUS, BLOCK_LEAVES_MEZQUITE, BLOCK_LEAVES_DALBERGIA,
    BLOCK_LEAVES_CAMPECHE, BLOCK_LEAVES_PARKINSONIA, BLOCK_LEAVES_GUAYACAN };

// Un encino de prueba: tronco en (8, 0..5, 8) y copa esferica de radio 3 en (8, 6, 8).
BlockType arbolEn(int x, int y, int z, BlockType hoja = BLOCK_LEAVES_ENCINO) {
    if (x == 8 && z == 8 && y >= 0 && y <= 5) return BLOCK_WOOD_ENCINO;
    const int dx = x - 8, dy = y - 6, dz = z - 8;
    if (dx * dx + dy * dy + dz * dz <= 9 && y >= 3) return hoja;
    return BLOCK_AIR;
}
int tipoDe(BlockType v) {
    if (v == BLOCK_AIR) return 0;
    if (esHojaDeArbol(v)) return 1;
    if (esTroncoDeArbol(v)) return 2;
    return 3;
}
// El modelo de una celda, leyendo el mundo con `bloque`.
template <class F>
void modeloDe(F bloque, int x, int y, int z, std::vector<Flora3D::Cuadro>& q, std::vector<Follaje3D::Anclaje>* an = nullptr) {
    Follaje3D::Celda c;
    c.especie = Follaje3D::especieDe(bloque(x, y, z));
    c.x = x; c.y = y; c.z = z; c.detalle = 2;
    Follaje3D::vecindad(c, [&](int dx, int dy, int dz) { return tipoDe(bloque(x + dx, y + dy, z + dz)); });
    Follaje3D::construir(c, q, an);
}

std::string leer(const std::string& ruta) {
    std::ifstream f(ruta, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
std::string raiz() {
#ifdef RAIZ_PROYECTO
    std::string r = RAIZ_PROYECTO;
    if (!r.empty() && r.back() != '/' && r.back() != '\\') r += '/';
    return r;
#else
    return {};
#endif
}
} // namespace

TEST_CASE("FollajeArbol: las hojas son nodos del arbol, no bloques; con VOXELWORLD_HOJAS_BLOQUE=1, como antes") {
    {
        Modo m(0);
        for (BlockType h : HOJAS) {
            INFO("hoja " << (int)h);
            CHECK(Follaje::esNodoFollaje(h));
            CHECK(Follaje::itemDeHoja(h) == BLOCK_HOJA_ARBOL);       // su item es la Hoja
            CHECK(Follaje::fueraDelCreativoPorFollaje(h));           // no sale en el creativo
            CHECK(Follaje::desplazableAlColocar(h));                 // no ocupa la casilla
        }
        // Lo demas no cambia.
        for (BlockType b : { BLOCK_STONE, BLOCK_WOOD_ENCINO, BLOCK_HOJA_ARBOL, BLOCK_STICK, BLOCK_TECHO_HOJAS }) {
            CHECK_FALSE(Follaje::esNodoFollaje(b));
            CHECK(Follaje::itemDeHoja(b) == b);
            CHECK_FALSE(Follaje::fueraDelCreativoPorFollaje(b));
        }
    }
    {
        Modo m(1);
        for (BlockType h : HOJAS) {
            CHECK_FALSE(Follaje::esNodoFollaje(h));
            CHECK(Follaje::itemDeHoja(h) == h);
        }
    }
}

TEST_CASE("FollajeArbol: un mundo con hojas guardado y vuelto a cargar da la MISMA copa (migracion = identidad)") {
    // Los ids no cambian ni se reutilizan: lo que habia en el mundo viejo es
    // exactamente el follaje del nuevo. Se guarda un subchunk con un arbol y
    // se compara, celda a celda, el modelo de la copa antes y despues.
    PalettedSubChunk sub(BLOCK_AIR);
    for (int x = 0; x < 16; ++x)
        for (int y = 0; y < 16; ++y)
            for (int z = 0; z < 16; ++z) sub.setBlock(x, y, z, arbolEn(x, y, z));
    std::vector<uint8_t> buf;
    sub.serialize(buf);
    size_t off = 0;
    const PalettedSubChunk otro = PalettedSubChunk::deserialize(buf.data(), off);
    CHECK(off == buf.size());
    Modo m(0);
    auto antes = [&](int x, int y, int z) { return (x < 0 || y < 0 || z < 0 || x > 15 || y > 15 || z > 15) ? BLOCK_AIR : sub.getBlock(x, y, z); };
    auto despues = [&](int x, int y, int z) { return (x < 0 || y < 0 || z < 0 || x > 15 || y > 15 || z > 15) ? BLOCK_AIR : otro.getBlock(x, y, z); };
    int nodos = 0;
    std::vector<Flora3D::Cuadro> a, b;
    for (int x = 0; x < 16; ++x)
        for (int y = 0; y < 16; ++y)
            for (int z = 0; z < 16; ++z) {
                REQUIRE(antes(x, y, z) == despues(x, y, z));
                if (!Follaje::esNodoFollaje(antes(x, y, z))) continue;
                ++nodos;
                modeloDe(antes, x, y, z, a);
                modeloDe(despues, x, y, z, b);
                REQUIRE(a.size() == b.size());
                for (size_t i = 0; i < a.size(); ++i)
                    for (int k = 0; k < 4; ++k)
                        for (int e = 0; e < 3; ++e) CHECK(a[i].p[k][e] == b[i].p[k][e]);
            }
    CHECK(nodos > 60);
}

TEST_CASE("FollajeArbol: la Hoja esta en el creativo, en la seccion de vegetacion, y los bloques de hoja no") {
    CHECK(Catalogo::seccionDe(BLOCK_HOJA_ARBOL) == Catalogo::VEGETACION);
    const std::string r = raiz();
    REQUIRE_FALSE(r.empty());
    const std::string m = FuenteMotor::con([&](const std::string& r_) { return leer(r + r_); });
    REQUIRE_FALSE(m.empty());
    CHECK(m.find("ponerEnCreativo(BLOCK_HOJA_ARBOL);") != std::string::npos);
    CHECK(m.find("if (Follaje::fueraDelCreativoPorFollaje(bt)) return;") != std::string::npos);
}

TEST_CASE("FollajeArbol: las recetas con hojas aceptan la Hoja (techo de hojas y horno)") {
    // El techo de hojas se fabricaba solo con bloques de hoja: sin la Hoja en
    // la receta no se podria hacer en supervivencia.
    const std::string m = FuenteMotor::con([&](const std::string& r_) { return leer(raiz() + r_); });
    const size_t i = m.find("CraftingRecipe recipe(BLOCK_TECHO_HOJAS, 8, true);");
    REQUIRE(i != std::string::npos);
    const size_t lista = m.rfind("const BlockType HOJAS[] = {", i);
    REQUIRE(lista != std::string::npos);
    CHECK(m.substr(lista, i - lista).find("BLOCK_HOJA_ARBOL") != std::string::npos);
    // Y arde como la hojarasca.
    CHECK(Horno::esHoja(BLOCK_HOJA_ARBOL));
    CHECK(Horno::combustibleDe(BLOCK_HOJA_ARBOL).segundos > 0.0f);
}

TEST_CASE("FollajeArbol: las hojas no se pueden colocar, no frenan, y el rayo atraviesa la copa") {
    const std::string m = FuenteMotor::con([&](const std::string& r_) { return leer(raiz() + r_); });
    const size_t pl = m.find("bool isPlaceableItem(BlockType type) {");
    REQUIRE(pl != std::string::npos);
    CHECK(m.substr(pl, 400).find("if (Follaje::esNodoFollaje(type)) return false;") != std::string::npos);
    const size_t so = m.find("bool isBlockSolid(BlockType type) {");
    REQUIRE(so != std::string::npos);
    CHECK(m.substr(so, 1200).find("if (Follaje::esNodoFollaje(type)) return false;") != std::string::npos);
    const size_t ra = m.rfind("RaycastResult raycastBlock(World& world");   // la definicion (la declaracion va antes, en Motor.h)
    REQUIRE(ra != std::string::npos);
    CHECK(m.substr(ra, 9000).find("if (Follaje::esNodoFollaje(block)) {") != std::string::npos);
}

TEST_CASE("FollajeArbol: bajo la copa sigue habiendo sombra (la luz se filtra por el follaje)") {
    // La copa sigue en el mundo como follaje: la luz del cielo que baja la
    // atraviesa atenuada capa a capa (LuzCielo.h), en todas las especies.
    Modo m(0);
    for (BlockType h : HOJAS) {
        // 4 capas de copa entre y = 20 y 23, aire alrededor.
        const int luz = luzQueEntraPorArriba(
            [&](int) { return false; },
            [&](int y) { return y >= 20 && y <= 23 && esHojaDeArbol(h); },
            10, 40, 3);
        CHECK(luz == 18 - 4 * 3);
    }
    // Y main.cpp trata como follaje (filtra, no opaco) a las quince.
    const std::string src = FuenteMotor::con([&](const std::string& r_) { return leer(raiz() + r_); });
    const size_t f = src.find("static bool isFoliage(BlockType b) {");
    REQUIRE(f != std::string::npos);
    CHECK(src.substr(f, 2200).find("return esHojaDeArbol(b);") != std::string::npos);
}

TEST_CASE("FollajeArbol: los colibries siguen encontrando percha en la copa") {
    // La percha la elige fauna/Colibri.h leyendo los mismos ids: lo mas alto
    // con aire encima y, mejor, hoja de arbol. La copa ya no frena al jugador,
    // pero para el colibri sigue siendo donde posarse.
    namespace C = Colibries;
    struct Mundo : C::IMundo {
        BlockType bloque(int x, int y, int z) const override {
            if (y <= 10) return BLOCK_GRASS;
            const int dx = x, dy = y - 16, dz = z;
            if (x == 0 && z == 0 && y <= 15) return BLOCK_WOOD_ENCINO;
            if (dx * dx + dy * dy + dz * dz <= 16 && y >= 13) return BLOCK_LEAVES_ENCINO;
            return BLOCK_AIR;
        }
        int sueloEn(int x, int z) const override {
            for (int y = 30; y > 0; --y) if (C::solido(bloque(x, y, z))) return y;
            return -1;
        }
        bool cargado(int, int) const override { return true; }
    } mundo;
    Modo m(0);
    int enCopa = 0;
    for (int k = 0; k < 40; ++k) {
        C::Mundo aves;
        for (int j = 0; j < k; ++j) { aves.soltar(mundo, 1, -50.0f, 20.0f, 0.0f, 0.0f, -51.0f, 0.0f); aves.aves.clear(); }   // otra semilla
        aves.aves.clear();
        // Soltado a 5 bloques del arbol, mirando hacia el: busca posadero alrededor del tronco.
        if (aves.soltar(mundo, 1, -5.0f, 20.0f, 0.0f, 0.0f, -6.0f, 0.0f) < 0) continue;
        const C::Ave& a = aves.aves.back();
        // Posado SOBRE la copa: aire donde esta y hoja de arbol a menos de 3 bloques debajo.
        const int px = (int)std::floor(a.percheX), py = (int)std::floor(a.percheY), pz = (int)std::floor(a.percheZ);
        bool hojaDebajo = false;
        for (int y = py - 3; y < py; ++y) hojaDebajo = hojaDebajo || esHojaDeArbol(mundo.bloque(px, y, pz));
        if (hojaDebajo && mundo.bloque(px, py, pz) == BLOCK_AIR) ++enCopa;
    }
    CHECK(enCopa >= 24);
}

TEST_CASE("FollajeArbol: la UV trae el ancla y el peso exactos (codificar / decodificar)") {
    for (float ax = -1.9375f; ax <= 1.9f; ax += 0.3125f)
        for (float py = 0.01f; py < 1.0f; py += 0.37f) {
            const float P[3] = { 1234.0f + 0.41f, 70.0f + py, -512.0f + 0.93f };
            const float A[3] = { std::floor(P[0]) + ax, std::floor(P[1]) + 0.5f, std::floor(P[2]) - ax * 0.5f };
            float U, V;
            Follaje::codificar(0.3f, 0.6f, P, A, 0.6f, U, V);
            float u, v, B[3], peso;
            Follaje::decodificar(U, V, P, u, v, B, peso);
            CHECK(std::fabs(u - 0.3f) < 1e-3f);
            CHECK(std::fabs(v - 0.6f) < 1e-3f);
            CHECK(std::fabs(peso - 0.6f) < 0.04f);
            for (int e = 0; e < 3; ++e) CHECK(std::fabs(B[e] - Follaje::ajustarAncla(A[e])) < 1e-3f);
        }
}

TEST_CASE("FollajeArbol: con viento y con el jugador encima, el ramillete se mueve ENTERO y vuelve a su sitio") {
    // Cada vertice del ramillete decodifica la misma ancla: el desplazamiento
    // es el mismo para los cuatro, asi que las distancias entre ellos (su
    // FORMA) no cambian. Y como el desplazamiento no tiene memoria, al irse el
    // jugador vuelve exactamente a lo que hace el viento solo.
    Modo m(0);
    std::vector<Flora3D::Cuadro> q;
    std::vector<Follaje3D::Anclaje> an;
    auto mundo = [](int x, int y, int z) { return arbolEn(x, y, z); };
    modeloDe(mundo, 10, 7, 8, q, &an);
    REQUIRE(q.size() == an.size());
    REQUIRE(!q.empty());
    const Follaje::Empuje jugador{ 10.5f, 7.0f, 8.5f, -0.9f };
    int ramilletes = 0;
    for (size_t n = 0; n < q.size(); ++n) {
        // Solo los ramilletes (las ramitas se tienden entre dos nudos a proposito).
        bool rigido = true;
        for (int i = 1; i < 4; ++i)
            for (int e = 0; e < 3; ++e) rigido = rigido && an[n].a[i][e] == an[n].a[0][e];
        if (!rigido) continue;
        ++ramilletes;
        float W[4][3], D0[4][3];
        for (int i = 0; i < 4; ++i) {
            const float P[3] = { 10.0f + q[n].p[i][0], 7.0f + q[n].p[i][1], 8.0f + q[n].p[i][2] };
            const float A[3] = { 10.0f + an[n].a[i][0], 7.0f + an[n].a[i][1], 8.0f + an[n].a[i][2] };
            float U, V, u, v, B[3], peso;
            Follaje::codificar(q[n].uv[i][0], q[n].uv[i][1], P, A, an[n].peso[i], U, V);
            Follaje::decodificar(U, V, P, u, v, B, peso);
            float d[3];
            Follaje::desplazar(B, peso, 3.7f, 0.9f, &jugador, 1, d);
            float d0[3];
            Follaje::desplazar(B, peso, 3.7f, 0.9f, nullptr, 0, d0);
            for (int e = 0; e < 3; ++e) { W[i][e] = P[e] + d[e]; D0[i][e] = d0[e]; }
            if (i > 0)
                for (int e = 0; e < 3; ++e) CHECK(std::fabs(d0[e] - D0[0][e]) < 1e-5f);
        }
        // La forma: las seis distancias entre esquinas, iguales que en reposo.
        for (int i = 0; i < 4; ++i)
            for (int j = i + 1; j < 4; ++j) {
                float l0 = 0, l1 = 0;
                for (int e = 0; e < 3; ++e) {
                    l0 += (q[n].p[i][e] - q[n].p[j][e]) * (q[n].p[i][e] - q[n].p[j][e]);
                    l1 += (W[i][e] - W[j][e]) * (W[i][e] - W[j][e]);
                }
                CHECK(std::fabs(std::sqrt(l0) - std::sqrt(l1)) < 1e-3f);
            }
    }
    CHECK(ramilletes > 4);
    // Algo se mueve de verdad con el jugador dentro de la copa...
    const float A[3] = { 10.5f, 7.0f, 8.4f };
    float d[3], d0[3];
    Follaje::desplazar(A, 0.55f, 1.0f, 0.2f, &jugador, 1, d);
    Follaje::desplazar(A, 0.55f, 1.0f, 0.2f, nullptr, 0, d0);
    CHECK(std::fabs(d[0] - d0[0]) + std::fabs(d[2] - d0[2]) > 0.05f);
    // ...y sin peso (pegado al tronco) no se mueve nada.
    Follaje::desplazar(A, 0.0f, 1.0f, 1.0f, nullptr, 0, d0);
    CHECK(std::fabs(d0[0]) + std::fabs(d0[1]) + std::fabs(d0[2]) < 1e-6f);
    // Y el viento nunca lo saca de su sitio mas de unos centimetros.
    for (float t = 0.0f; t < 30.0f; t += 0.7f) {
        Follaje::desplazar(A, 1.0f, t, 1.0f, nullptr, 0, d0);
        CHECK(std::sqrt(d0[0] * d0[0] + d0[1] * d0[1] + d0[2] * d0[2]) < 0.20f);
    }
}

TEST_CASE("FollajeArbol: las ramas maestras salen del tronco, se abren hacia la copa y no se salen de ella") {
    auto hoja = [](int dx, int dy, int dz) {
        const BlockType v = arbolEn(8 + dx, 5 + dy, 8 + dz);
        if (!esHojaDeArbol(v)) return -2;
        const int e = Follaje3D::especieDe(v);
        return e >= 0 ? e : -1;
    };
    std::vector<Flora3D::Cuadro> q;
    std::vector<Follaje3D::Anclaje> an;
    Follaje3D::ramasDeTronco(8, 5, 8, hoja, q, &an);
    REQUIRE(!q.empty());
    REQUIRE(q.size() == an.size());
    CHECK(q.size() % 12 == 0);                       // 3 tramos de 4 caras por rama
    const int ramas = (int)q.size() / 12;
    CHECK(ramas >= 2);
    CHECK(ramas <= 3);
    for (int r = 0; r < ramas; ++r) {
        const Flora3D::Cuadro& base = q[(size_t)r * 12];
        // Nace dentro del tronco (la celda 0..1) y quieta (peso 0).
        for (int i = 0; i < 2; ++i) {
            CHECK(base.p[i][0] > 0.0f); CHECK(base.p[i][0] < 1.0f);
            CHECK(base.p[i][2] > 0.0f); CHECK(base.p[i][2] < 1.0f);
            CHECK(an[(size_t)r * 12].peso[i] == 0.0f);
        }
        // Gruesa en el tronco, fina en la punta.
        const Flora3D::Cuadro& punta = q[(size_t)r * 12 + 4];
        auto ancho = [](const Flora3D::Cuadro& c, int a, int b) {
            float s = 0; for (int e = 0; e < 3; ++e) s += (c.p[a][e] - c.p[b][e]) * (c.p[a][e] - c.p[b][e]);
            return std::sqrt(s);
        };
        CHECK(ancho(base, 0, 1) > ancho(punta, 2, 3) * 3.0f);
        // La punta, dentro de la copa (en una celda de hoja o pegada a ella).
        const float ex = 8.0f + punta.p[2][0], ey = 5.0f + punta.p[2][1], ez = 8.0f + punta.p[2][2];
        bool cerca = false;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dz = -1; dz <= 1; ++dz)
                    cerca = cerca || esHojaDeArbol(arbolEn((int)std::floor(ex) + dx, (int)std::floor(ey) + dy, (int)std::floor(ez) + dz));
        CHECK(cerca);
    }
    // Un tronco sin copa alrededor no echa ramas.
    std::vector<Flora3D::Cuadro> nada;
    Follaje3D::ramasDeTronco(8, 1, 8, [](int, int, int) { return -2; }, nada);
    CHECK(nada.empty());
}

TEST_CASE("FollajeArbol: la copa lejana son pocas tarjetas grandes, sin ramita ni cubo") {
    auto mundo = [](int x, int y, int z) { return arbolEn(x, y, z); };
    for (int e = 0; e < Follaje3D::N_ESPECIES; ++e) {
        Follaje3D::Celda c;
        c.especie = e; c.x = 8; c.y = 9; c.z = 8; c.detalle = 0;
        Follaje3D::vecindad(c, [&](int dx, int dy, int dz) { return tipoDe(mundo(8 + dx, 9 + dy, 8 + dz)); });
        std::vector<Flora3D::Cuadro> q;
        std::vector<Follaje3D::Anclaje> an;
        Follaje3D::construir(c, q, &an);
        CHECK(q.size() >= 2);
        CHECK(q.size() <= 4);                         // 1 o 2 ramilletes de 2 mitades
        REQUIRE(an.size() == q.size());
        for (const auto& a : an)                      // sin ramita: todo es ramillete rigido
            for (int i = 1; i < 4; ++i)
                for (int k = 0; k < 3; ++k) CHECK(a.a[i][k] == a.a[0][k]);
    }
}

TEST_CASE("FollajeArbol: un arbol talado deja pocas hojas, no un item por ramillete") {
    int hojas = 0, palos = 0, nodos = 0;
    for (int x = 5; x <= 11; ++x)
        for (int y = 3; y <= 9; ++y)
            for (int z = 5; z <= 11; ++z) {
                if (!esHojaDeArbol(arbolEn(x, y, z))) continue;
                ++nodos;
                const Follaje::Cosecha c = Follaje::cosechaAlTalar(x, y, z);
                hojas += c.hojas; palos += c.palos;
            }
    CHECK(nodos > 60);
    CHECK(hojas > nodos / 4);
    CHECK(hojas < nodos);
    CHECK(palos > 0);
    CHECK(palos < nodos / 4);
}

// ⭐ FPS (2026-12-22): EL FOLLAJE DE UNA CARA (main.cpp, emitirFollaje). Cada
// tarjeta va una sola vez, sin descarte de caras, y el shader oscurece su dorso
// con gl_FrontFacing (Follaje3D::DORSO). Es la misma imagen que las dos copias
// de antes si: (1) el dorso es el mismo factor que se horneaba (0,80), y (2) las
// ramas y ramitas, que antes iban a 0,85/0,80 por detras, son tubos cuya cara
// (el orden de sus vertices) mira HACIA FUERA: desde fuera se ve su cara, nunca
// su dorso. Esto comprueba las dos cosas.
TEST_CASE("FollajeArbol (FPS): una cara por tarjeta da la misma imagen: dorso 0,80 y tubos que miran hacia fuera") {
    CHECK(Follaje3D::DORSO == doctest::Approx(0.80f));
    auto haciaFuera = [](const std::vector<Flora3D::Cuadro>& q, size_t desde, size_t n) {
        // El eje del tubo: el centro de sus n caras.
        double c[3] = { 0, 0, 0 };
        for (size_t k = desde; k < desde + n; ++k)
            for (int i = 0; i < 4; ++i) for (int e = 0; e < 3; ++e) c[e] += q[k].p[i][e] / (4.0 * (double)n);
        int bien = 0;
        for (size_t k = desde; k < desde + n; ++k) {
            const auto& p = q[k].p;
            const double a[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
            const double b[3] = { p[3][0] - p[0][0], p[3][1] - p[0][1], p[3][2] - p[0][2] };
            const double nr[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            double m[3] = { 0, 0, 0 };
            for (int i = 0; i < 4; ++i) for (int e = 0; e < 3; ++e) m[e] += p[i][e] / 4.0;
            const double d = nr[0] * (m[0] - c[0]) + nr[1] * (m[1] - c[1]) + nr[2] * (m[2] - c[2]);
            bien += d > 0.0 ? 1 : 0;
        }
        return bien;
    };
    // Las ramas maestras: tramos de 4 caras.
    auto hoja = [](int dx, int dy, int dz) {
        const BlockType v = arbolEn(8 + dx, 5 + dy, 8 + dz);
        if (!esHojaDeArbol(v)) return -2;
        const int e = Follaje3D::especieDe(v);
        return e >= 0 ? e : -1;
    };
    std::vector<Flora3D::Cuadro> q;
    Follaje3D::ramasDeTronco(8, 5, 8, hoja, q);
    REQUIRE(!q.empty());
    REQUIRE(q.size() % 4 == 0);
    for (size_t t = 0; t < q.size(); t += 4) CHECK(haciaFuera(q, t, 4) == 4);
    // La ramita de cada celda (las 4 primeras piezas de construir, con madre).
    int celdas = 0;
    for (int x = 0; x < 16; ++x)
        for (int y = 0; y < 16; ++y)
            for (int z = 0; z < 16; ++z) {
                if (!esHojaDeArbol(arbolEn(x, y, z))) continue;
                Follaje3D::Celda cel;
                cel.especie = Follaje3D::especieDe(arbolEn(x, y, z));
                if (cel.especie < 0) continue;
                cel.x = x; cel.y = y; cel.z = z;
                cel.detalle = 2;
                Follaje3D::vecindad(cel, [&](int dx, int dy, int dz) { return tipoDe(arbolEn(x + dx, y + dy, z + dz)); });
                std::vector<Flora3D::Cuadro> pz;
                Follaje3D::construir(cel, pz);
                const bool conMadre = cel.madreX != 0 || cel.madreY != 0 || cel.madreZ != 0;
                if (!conMadre || pz.size() < 4) continue;
                CHECK(haciaFuera(pz, 0, 4) == 4);
                ++celdas;
            }
    CHECK(celdas > 10);
}
