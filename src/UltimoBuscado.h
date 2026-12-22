#pragma once
// ============================================================================
// ⭐ LA ULTIMA BUSQUEDA EN UN MAPA, RECORDADA (2026-12-20)
// ============================================================================
// PEDIDO: "mejora el rendimiento,tiempo de carga".
// MEDIDO (VW_MUESTREO, vuelo del banco, UHD 620): World::getChunk -- un
// std::map<Vec3i, Chunk*>::find -- dentro de World::getBlock era la linea mas
// vista del hilo principal (2,35 % de las muestras), mas el _Find del arbol
// (0,8 %). Casi todas las consultas seguidas caen en el MISMO chunk (una
// columna, los vecinos de un bloque, el jugador, la lluvia), asi que basta
// recordar la ultima.
//
// Lo recordado vale mientras no cambie la `epoca`: quien quita, vacia o
// reasigna algo en el mapa la sube. Solo se recuerdan las encontradas (un
// "no esta" puede dejar de serlo con un insert, que no sube la epoca).
// Es por hilo: cada hilo lleva su propia copia (thread_local en quien la usa).
// Resultado: exactamente el del find. Ver tests/test_ultimo_buscado.cpp.
// ============================================================================
#include <atomic>
#include <cstdint>

template <class Clave, class Valor>
struct UltimoBuscado {
    const void* dueno = nullptr;
    uint32_t epoca = 0;
    Clave clave{};
    Valor* valor = nullptr;

    // `mapa` es el std::map<Clave, Valor*>; `dueno`, quien lo tiene (por si
    // hay varios mundos); `epocaAhora`, la epoca actual.
    template <class Mapa>
    Valor* buscar(const Mapa& mapa, const void* duenoMapa, uint32_t epocaAhora, const Clave& c) {
        if (dueno == duenoMapa && epoca == epocaAhora && valor && clave == c) return valor;
        auto it = mapa.find(c);
        if (it == mapa.end()) return nullptr;
        if (it->second) { dueno = duenoMapa; epoca = epocaAhora; clave = c; valor = it->second; }
        return it->second;
    }
};
