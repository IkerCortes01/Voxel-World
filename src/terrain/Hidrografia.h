#pragma once
// ============================================================================
// PHWE — PROCEDURAL HYDROGRAPHIC WORLD ENGINE (primera entrega)
// ============================================================================
// PEDIDO: un sistema hidrografico propio en el que "todo cuerpo de agua debe
// tener una elevacion de superficie, una elevacion de fondo, una profundidad
// local, un volumen", con "niveles independientes" por cuerpo, un "registro
// universal" (WaterBodyDefinition), propiedades calculadas "mediante funciones
// de profundidad, evitando almacenar datos repetidos por cada unidad de agua",
// y poder "inspeccionar cualquier posicion del mundo y determinar si contiene
// agua, a que cuerpo pertenece y cual es su profundidad real".
//
// ESTO ES LA CAPA DE CONSULTA Y REGISTRO (fases 1 a 3 del plan), no el
// rediseno entero. Lo que hace:
//
//   - Una sola pregunta, `consultar(x, z)`, responde por cualquier columna del
//     mundo: que cuerpo de agua la cubre, su superficie, su fondo real y lo
//     hondo que es. Sale del generador (es una funcion pura de la posicion y
//     la semilla), asi que da lo mismo se pregunte en el orden que se pregunte
//     y a un lado y otro de un borde de chunk.
//   - NIVEL DE SIMULACION 0, VOLUMEN IMPLICITO. No se guarda nada por celda ni
//     por columna: el mar de un mundo entero ocupa cero bytes aqui. El motor
//     hidraulico (VHFE) sigue siendo el unico que mueve agua, y solo donde el
//     jugador la toca.
//   - Cada cuerpo tiene SU nivel: el mar, la cota del mar; cada lago, la suya
//     (por encima del mar); el rio, la de su tramo.
//   - Las propiedades (zona batimetrica, presion, luz, densidad) son funciones
//     de la profundidad y del tipo de agua, calculadas al preguntar.
//
// Lo que NO hace todavia, y sigue como esta en el generador: la red de rios
// por drenaje (D8, acumulacion de flujo), el llenado de cuevas por
// conectividad en 3D, cenotes, acuiferos, mareas y lagunas costeras.
//
// 1 bloque = 1 metro. Sin OpenGL ni estado del juego: se prueba tal cual.
// ============================================================================

#include "TerrainGenerator.h"
#include <cmath>
#include <cstdint>

namespace PHWE {

enum class Tipo : uint8_t { NINGUNO = 0, OCEANO, RIO, AFLUENTE, LAGO };
inline const char* nombreDe(Tipo t) {
    switch (t) {
        case Tipo::OCEANO: return "OCEANO";
        case Tipo::RIO: return "RIO";
        case Tipo::AFLUENTE: return "AFLUENTE";
        case Tipo::LAGO: return "LAGO";
        default: return "TIERRA";
    }
}

// ----------------------------------------------------------------------------
// LA ESCALA BATIMETRICA
// ----------------------------------------------------------------------------
// Las cinco zonas reales (epipelagica 0-200 m, mesopelagica 200-1.000,
// batipelagica 1.000-4.000, abisopelagica 4.000-6.000, hadal mas de 6.000) no
// caben a escala: el mar de este mundo tiene unas decenas de bloques de fondo.
// Llevadas en proporcion directa, la primera mediria un bloque. Se reparten
// por limites configurables, en bloques bajo la superficie.
enum class Zona : uint8_t { EPIPELAGICA = 0, MESOPELAGICA, BATIPELAGICA, ABISOPELAGICA, HADOPELAGICA };
struct Batimetria {
    float limite[4] = { 8.0f, 20.0f, 36.0f, 50.0f };       // donde acaba cada una de las cuatro primeras
};
inline Zona zonaDe(float profundidad, const Batimetria& b = Batimetria()) {
    for (int k = 0; k < 4; ++k) if (profundidad < b.limite[k]) return (Zona)k;
    return Zona::HADOPELAGICA;
}
inline const char* nombreDe(Zona z) {
    static const char* N[5] = { "EPIPELAGICA", "MESOPELAGICA", "BATIPELAGICA", "ABISOPELAGICA", "HADOPELAGICA" };
    return N[(int)z];
}

// ----------------------------------------------------------------------------
// PROPIEDADES DEL AGUA: PERFILES COMPARTIDOS, NO DATOS POR CELDA
// ----------------------------------------------------------------------------
// Solo lo que tiene base: la salinidad media del mar (unos 35 g/kg) y el agua
// dulce por debajo de 0,5; la densidad del agua dulce a 4 grados (1.000 kg/m3)
// y como sube con la sal (unos 0,8 kg/m3 por g/kg).
inline float salinidadDe(Tipo t) { return t == Tipo::OCEANO ? 35.0f : (t == Tipo::NINGUNO ? 0.0f : 0.2f); }
inline float densidadDe(float salinidad) { return 1000.0f + 0.8f * salinidad; }
// Presion hidrostatica, en pascales: la de la superficie mas el peso del agua de encima.
constexpr float PRESION_SUPERFICIE = 101325.0f, GRAVEDAD = 9.81f;
inline float presionEn(float profundidad, float densidad) {
    return PRESION_SUPERFICIE + densidad * GRAVEDAD * (profundidad > 0.0f ? profundidad : 0.0f);
}
// La luz que llega: se apaga con la hondura (ley de Beer-Lambert). El
// coeficiente es de este mundo: deja un 5% a los 36 bloques.
inline float luzEn(float profundidad, float turbidez = 0.0f) {
    const float k = 0.083f * (1.0f + 3.0f * turbidez);
    return std::exp(-k * (profundidad > 0.0f ? profundidad : 0.0f));
}

// ----------------------------------------------------------------------------
// LA CONSULTA
// ----------------------------------------------------------------------------
struct Consulta {
    Tipo tipo = Tipo::NINGUNO;
    uint64_t id = 0;            // el cuerpo de agua; estable (sale de la semilla y del sitio)
    float superficie = 0.0f;    // cota de la lamina, en coordenadas de mundo
    float fondo = 0.0f;         // cota del fondo real (lo alto del terreno)
    float profundidad = 0.0f;   // superficie - fondo, nunca negativa
    float flujoX = 0.0f, flujoZ = 0.0f;     // hacia donde corre (unitario; 0 si esta quieta)
    bool hayAgua() const { return tipo != Tipo::NINGUNO; }
};

constexpr uint64_t ID_OCEANO = 1, ID_RIO = 2, ID_AFLUENTE = 3;
inline uint64_t idDeLago(int gx, int gz) {
    return 0x4C41474F00000000ull ^ ((uint64_t)(uint32_t)gx << 20) ^ (uint64_t)(uint32_t)gz;
}

// La columna (x, z): ¿hay agua?, ¿de quien?, ¿desde donde y hasta donde?
// El agua va SIEMPRE del fondo real a la superficie: profundidad = superficie - fondo.
inline Consulta consultar(const TerrainGen::TerrainGenerator& g, float x, float z) {
    using TerrainGen::TerrainGenerator;
    Consulta q;
    const TerrainGen::ColumnData col = g.GetColumnData(x, z);
    q.fondo = (float)col.surfaceHeight + 1.0f;              // la cara de arriba del bloque de fondo
    q.superficie = q.fondo;
    if (col.lakeLevel >= 0) {
        q.tipo = Tipo::LAGO;
        q.id = idDeLago((int)std::floor(x / (float)TerrainGenerator::LAKE_CELL), (int)std::floor(z / (float)TerrainGenerator::LAKE_CELL));
        q.superficie = (float)col.lakeLevel + 1.0f;
    } else if (col.isOcean) {
        q.tipo = Tipo::OCEANO;
        q.id = ID_OCEANO;
        q.superficie = (float)TerrainGenerator::SEA_LEVEL + 1.0f;
    } else if (col.isRiverBed) {
        const bool principal = g.Rivers().MainDistance(x, z) < 1.0f;
        q.tipo = principal ? Tipo::RIO : Tipo::AFLUENTE;
        q.id = principal ? ID_RIO : ID_AFLUENTE;
        // El rio tiene su cota (TerrainGenerator::ApplyRiver), no "tanto sobre el fondo".
        if (col.riverLevel >= 0) q.superficie = (float)col.riverLevel + 1.0f;
        float fx = 0.0f, fz = 0.0f;
        g.Rivers().GetFlow(x, z, fx, fz);
        const float f = std::sqrt(fx * fx + fz * fz);
        if (f > 0.0f) { q.flujoX = fx / f; q.flujoZ = fz / f; }
    }
    q.profundidad = q.superficie > q.fondo ? q.superficie - q.fondo : 0.0f;
    if (q.profundidad <= 0.0f) { q.tipo = Tipo::NINGUNO; q.id = 0; }
    return q;
}

// ¿Hay agua en este punto del espacio? Y a que hondura esta (bajo SU superficie).
inline bool hayAguaEn(const Consulta& q, float y) { return q.hayAgua() && y >= q.fondo && y < q.superficie; }
inline float profundidadEn(const Consulta& q, float y) { return hayAguaEn(q, y) ? q.superficie - y : 0.0f; }

// ----------------------------------------------------------------------------
// EL REGISTRO: LA FICHA DE UN CUERPO DE AGUA
// ----------------------------------------------------------------------------
// (La estructura del pedido, con los nombres del pedido.) Los rios y el mar
// no tienen volumen ni area cerrados -- no acaban --: ahi valen -1.
struct WaterBodyDefinition {
    uint64_t id = 0;
    Tipo type = Tipo::NINGUNO;
    int regionX = 0, regionZ = 0;       // la casilla hidrografica (lagos)
    double referenceSurface = 0.0;
    double minBedElevation = 0.0;
    double maxDepth = 0.0;
    double meanDepth = 0.0;
    double volume = -1.0;               // m3 (bloques)
    double surfaceArea = -1.0;          // m2
    float salinity = 0.0f;              // g/kg
    float averageFlow = 0.0f;           // bloques/s
    uint64_t generationSeed = 0;
};

// La ficha de un lago, MEDIDA sobre el terreno real: se recorre su casilla una
// vez (de 2 en 2 bloques) sumando columnas. Devuelve type NINGUNO si esa
// casilla no tiene lago.
inline WaterBodyDefinition definirLago(const TerrainGen::TerrainGenerator& g, int gx, int gz) {
    using TerrainGen::TerrainGenerator;
    WaterBodyDefinition d;
    const TerrainGenerator::Lake l = g.LakeOfCell(gx, gz);
    if (!l.hay) return d;
    d.id = idDeLago(gx, gz);
    d.type = Tipo::LAGO;
    d.regionX = gx; d.regionZ = gz;
    d.referenceSurface = (double)l.nivel + 1.0;
    d.salinity = salinidadDe(Tipo::LAGO);
    d.minBedElevation = d.referenceSurface;
    constexpr float PASO = 2.0f;
    const float tope = l.radio * 1.3f + TerrainGenerator::LAKE_RIM;
    double volumen = 0.0, area = 0.0;
    for (float x = l.cx - tope; x <= l.cx + tope; x += PASO)
        for (float z = l.cz - tope; z <= l.cz + tope; z += PASO) {
            const TerrainGen::ColumnData c = g.GetColumnData(x, z);
            if (c.lakeLevel < 0) continue;
            const double fondo = (double)c.surfaceHeight + 1.0;
            const double hondo = d.referenceSurface - fondo;
            if (hondo <= 0.0) continue;
            volumen += hondo * PASO * PASO;
            area += PASO * PASO;
            if (hondo > d.maxDepth) d.maxDepth = hondo;
            if (fondo < d.minBedElevation) d.minBedElevation = fondo;
        }
    d.volume = volumen;
    d.surfaceArea = area;
    d.meanDepth = area > 0.0 ? volumen / area : 0.0;
    return d;
}

// La ficha del cuerpo que cubre una columna.
inline WaterBodyDefinition definir(const TerrainGen::TerrainGenerator& g, float x, float z) {
    using TerrainGen::TerrainGenerator;
    const Consulta q = consultar(g, x, z);
    if (q.tipo == Tipo::LAGO)
        return definirLago(g, (int)std::floor(x / (float)TerrainGenerator::LAKE_CELL), (int)std::floor(z / (float)TerrainGenerator::LAKE_CELL));
    WaterBodyDefinition d;
    d.id = q.id;
    d.type = q.tipo;
    d.referenceSurface = q.superficie;
    d.minBedElevation = q.fondo;
    d.maxDepth = d.meanDepth = q.profundidad;       // lo que se sabe de un cuerpo sin fin: lo de aqui
    d.salinity = salinidadDe(q.tipo);
    d.averageFlow = (q.tipo == Tipo::RIO || q.tipo == Tipo::AFLUENTE) ? 1.3f : 0.0f;
    return d;
}

} // namespace PHWE
