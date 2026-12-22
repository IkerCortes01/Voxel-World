// LA ULTIMA BUSQUEDA EN UN MAPA, RECORDADA (src/UltimoBuscado.h).
// PEDIDO: "mejora el rendimiento,tiempo de carga". World::getChunk recuerda el
// ultimo chunk encontrado; estas pruebas comprueban que devuelve SIEMPRE lo
// mismo que el find del std::map, con altas, bajas, vaciados y reasignaciones
// (subiendo la epoca como lo hace World), y con dos mapas a la vez.
#include "doctest/doctest.h"
#include "UltimoBuscado.h"

#include <atomic>
#include <cstdio>
#include <map>
#include <string>
#include <memory>
#include <random>
#include <vector>

namespace {
struct Pos {
    int x = 0, z = 0;
    bool operator==(const Pos& o) const { return x == o.x && z == o.z; }
    bool operator<(const Pos& o) const { return x != o.x ? x < o.x : z < o.z; }
};
struct Cosa { int id = 0; };
int* nada = nullptr;
}

TEST_CASE("UltimoBuscado: igual que el find del mapa con altas, bajas y vaciados") {
    std::map<Pos, Cosa*> mapa;
    std::vector<std::unique_ptr<Cosa>> almacen;          // el "pool": se reciclan
    for (int i = 0; i < 64; ++i) almacen.push_back(std::make_unique<Cosa>(Cosa{ i }));
    std::atomic<uint32_t> epoca{ 1 };
    UltimoBuscado<Pos, Cosa> ultimo;
    std::mt19937 rng(12345);
    auto r = [&](int n) { return (int)(rng() % (unsigned)n); };
    long comprobadas = 0, recordadas = 0;
    for (int paso = 0; paso < 200000; ++paso) {
        const Pos p{ r(6) - 3, r(6) - 3 };
        const int que = r(100);
        if (que < 8) {                                  // alta (no sube la epoca)
            if (!mapa.count(p)) mapa[p] = almacen[(size_t)r(64)].get();
        } else if (que < 12) {                          // reasignar: sube
            mapa[p] = almacen[(size_t)r(64)].get();
            epoca.fetch_add(1);
        } else if (que < 17) {                          // baja: sube
            mapa.erase(p);
            epoca.fetch_add(1);
        } else if (que < 18) {                          // vaciar: sube
            mapa.clear();
            epoca.fetch_add(1);
        } else if (que < 19) {                          // un nullptr guardado
            if (!mapa.count(p)) mapa[p] = nullptr;
        } else {
            const bool estabaRecordado = ultimo.valor && ultimo.clave == p && ultimo.epoca == epoca.load();
            auto it = mapa.find(p);
            Cosa* esperado = it == mapa.end() ? nullptr : it->second;
            REQUIRE(ultimo.buscar(mapa, &mapa, epoca.load(), p) == esperado);
            ++comprobadas;
            if (estabaRecordado) ++recordadas;
        }
    }
    CHECK(comprobadas > 150000);
    CHECK(recordadas > 1000);      // y de verdad se ahorra la busqueda
    (void)nada;
}

TEST_CASE("UltimoBuscado: con dos mapas no se cruzan") {
    std::map<Pos, Cosa*> a, b;
    Cosa ca{ 1 }, cb{ 2 };
    a[{ 0, 0 }] = &ca;
    b[{ 0, 0 }] = &cb;
    UltimoBuscado<Pos, Cosa> ultimo;
    for (int i = 0; i < 10; ++i) {
        CHECK(ultimo.buscar(a, &a, 7, Pos{ 0, 0 }) == &ca);
        CHECK(ultimo.buscar(b, &b, 7, Pos{ 0, 0 }) == &cb);
    }
    // Lo que no esta no se recuerda: un alta posterior se ve sin subir la epoca.
    CHECK(ultimo.buscar(a, &a, 7, Pos{ 5, 5 }) == nullptr);
    Cosa nueva{ 3 };
    a[{ 5, 5 }] = &nueva;
    CHECK(ultimo.buscar(a, &a, 7, Pos{ 5, 5 }) == &nueva);
}

TEST_CASE("UltimoBuscado: World::getChunk lo usa y cada cambio del mapa sube la epoca") {
    // Comprobacion de fuente: getChunk pasa por aqui, y cada erase/clear/
    // asignacion de `chunks` en main.cpp va seguida de la subida de epoca.
    std::FILE* f = std::fopen(RAIZ_PROYECTO "/src/main.cpp", "rb");
    REQUIRE(f != nullptr);
    std::string src;
    char buf[1 << 16];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) src.append(buf, n);
    std::fclose(f);
    CHECK(src.find("thread_local UltimoBuscado<Vec3i, Chunk> ultimo;") != std::string::npos);
    const std::string sube = "g_epocaChunks.fetch_add(1, std::memory_order_relaxed);";
    int cambios = 0, sinSubir = 0;
    size_t pos = 0;
    while ((pos = src.find('\n', pos)) != std::string::npos) {
        const size_t ini = pos + 1;
        const size_t fin = src.find('\n', ini);
        if (fin == std::string::npos) break;
        const std::string linea = src.substr(ini, fin - ini);
        const size_t p = linea.find_first_not_of(' ');
        const std::string l = p == std::string::npos ? "" : linea.substr(p);
        const bool cambia = l.rfind("chunks.erase(", 0) == 0 || l.rfind("chunks.clear();", 0) == 0 ||
                            (l.rfind("chunks[", 0) == 0 && l.find("] = ") != std::string::npos);
        if (cambia) {
            ++cambios;
            const size_t fin2 = src.find('\n', fin + 1);
            const std::string siguiente = src.substr(fin + 1, fin2 - fin - 1);
            if (siguiente.find(sube) == std::string::npos) ++sinSubir;
        }
        pos = fin;
    }
    CHECK(cambios >= 8);
    CHECK(sinSubir == 0);
}
