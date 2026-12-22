#ifndef PECARI_ESPECIES_H
#define PECARI_ESPECIES_H

#include <cstdint>
#include "../terrain/BiomeTypes.h"

// ============================================================================
// ⭐ LAS ESPECIES DE PECARI DEL JUEGO, COMO DATOS (2026-12-17)
// ============================================================================
// PEDIDO: "ahora anade otro, el Pecari de labios blancos" ... "como SEGUNDA
// ESPECIE sobre el mismo motor de pecari, sin duplicar codigo: tabla/struct de
// especie (tamanos, masa, proporciones, atlas, tamano de manada, bioma, rareza,
// agresividad/defensa en grupo, castaneteo/vocalizacion en grupo como datos)".
//
// El motor (PecariMundo, PecariEntidad, la malla, el ragdoll, las heridas) es
// UNO. Lo que cambia entre especies vive en esta tabla y en
// Especies::pecari*() (PecariAnatomia.h, el cuerpo). PecariAgente::especie y
// Ragdoll::especie indexan esta tabla.
//
// Fuentes: AI simulator/Mamiferos/Pecaris/10_PECARI_BIOLOGIA.json (collar) y
// 15_TAYASSU_BIOLOGIA.json (labios blancos). Etiquetas como en el resto:
// MEDIDO (literatura / ficha del usuario), DERIVADO, ESTIMADO, DECISION DE JUEGO.
// ============================================================================

namespace Fauna {

enum EspeciePecariId : uint8_t {
    ESPECIE_PECARI_COLLAR  = 0,   // Pecari (Dicotyles) tajacu
    ESPECIE_PECARI_LABIOS  = 1,   // Tayassu pecari
    NUM_ESPECIES_PECARI
};

struct EspeciePecari {
    const char* nombre;          // comun, en espanol
    const char* cientifico;
    int   atlas;                 // indice de AtlasPecariDe (0 collar, 1 labios)

    // --- Cuerpo (MEDIDO; la malla usa Especies::pecari*()) ---
    float largoMinM, largoMaxM;  // cabeza-cuerpo
    float cruzMinM, cruzMaxM;    // altura a la cruz
    float masaMinKg, masaMaxKg;

    // --- Manada ---
    int   manadaRealMin, manadaRealMax;   // MEDIDO en la naturaleza
    int   manadaJuegoMin, manadaJuegoMax; // lo que el juego instancia (tope de rendimiento)
    float dispersionBloques;              // radio del grupo al nacer (compacidad)
    float recorridoDiarioKm;              // MEDIDO; dato, la IA no lo usa aun

    // --- Bioma y rareza ---
    // celdaManada: lado de la celda de Poisson de su manada, en bloques. A mas
    // celda, menos manadas: es la rareza. El de collar usa la de PecariSpawn
    // (96); aqui solo cuenta para las especies que la consultan por tabla.
    int   celdaManada;
    float probabilidadCelda;              // de las celdas con bioma valido, cuantas tienen manada

    // --- Conducta, como datos ---
    bool  diurno;
    float sesgoAudacia;          // se suma a AudaciaDeSemilla: mas audaz = encara antes
    bool  defensaEnGrupo;        // varios adultos encaran a la vez
    bool  castaneteo;            // clic de dientes de amenaza
    bool  vocalizacionGrupo;     // coro de la manada contra un depredador grande
    const char* estadoUICN;
    const char* estadoMexico;
};

// ----------------------------------------------------------------------------
// LA TABLA
// ----------------------------------------------------------------------------
inline const EspeciePecari& EspeciePecariDe(uint8_t id) {
    static const EspeciePecari TABLA[NUM_ESPECIES_PECARI] = {
        // ---------------------------------------------------------------- collar
        {
            "Pecari de collar", "Pecari tajacu", 0,
            0.70f, 1.10f,      // MEDIDO (ficha): 70-110 cm
            0.50f, 0.50f,      // MEDIDO (ficha): ~50 cm a la cruz
            15.0f, 30.0f,      // MEDIDO (ficha): 15-30 kg
            6, 20,             // MEDIDO (ficha): manadas de 6-20
            4, 15,             // el de siempre: PecariSpawn::RangoManada por bioma
            8.0f,              // PecariSpawn: DISPERSION 8 bloques
            0.0f,              // sin dato en la ficha
            96, 1.0f,          // PecariSpawn::MANADA_CELL e IdoneidadBioma (no se usa por tabla)
            true,              // MEDIDO (ficha): mayormente diurno
            0.0f,              // la IA del de collar NO se toca
            false,             // MEDIDO: el mobbing coordinado no esta documentado (PecariMundo)
            true,              // MEDIDO (ficha): castaneteo de dientes ante amenaza
            false,
            "Preocupacion menor (UICN)", "No listada en la NOM-059",
        },
        // ---------------------------------------------------------- labios blancos
        {
            "Pecari de labios blancos", "Tayassu pecari", 1,
            0.90f, 1.30f,      // MEDIDO (ficha): 90-130 cm (hasta ~139)
            0.50f, 0.60f,      // MEDIDO (ficha): 50-60 cm
            25.0f, 45.0f,      // MEDIDO (ficha): 25-45 kg
            // MEDIDO (ficha): "grupos de decenas a cientos". DECISION DE JUEGO:
            // 18-30 por manada. MEDIDO en este motor (banco pecari_manada,
            // ver 17_TAYASSU_TRAZABILIDAD.json): cada pecari a LOD 0 cuesta su
            // skinning y su pelo; una manada de cientos a la vista hundiria el
            // FPS en la UHD 620. 30 es una manada que se LEE como enorme (el
            // doble que la mayor del de collar) sin pasarse del presupuesto.
            30, 300,
            18, 30,
            // Mas COMPACTA que la del de collar: 30 animales en un radio de 7
            // bloques (4.2 m) en vez de 15 en 8. ESTIMADO (que es mas apretada,
            // MEDIDO: "manadas cohesivas que se mueven en bloque").
            7.0f,
            10.0f,             // MEDIDO (ficha): hasta ~10 km/dia
            // RAREZA. MEDIDO (ficha): "Vulnerable (UICN), En peligro en Mexico,
            // >80% de su area historica perdida". DECISION DE JUEGO: una celda
            // 4 veces mas ancha que la del de collar (384 frente a 96 bloques =
            // 16 veces menos celdas) y solo el 35% de ellas con manada, y
            // ademas SOLO en bosque: muy escaso, pero encontrable.
            384, 0.35f,
            true,              // MEDIDO (ficha): diurno
            // MEDIDO (ficha): "mas territorial y defensivo que el de collar".
            // +0.12 a la audacia de semilla. MEDIDO (200 000 semillas con la
            // formula de AudaciaDeSemilla): por encima de AUDACIA_ENCARA (0.78)
            // queda el 17,8% frente al 4,9% del de collar: se planta casi 4
            // veces mas. ESTIMADO (el +0.12).
            0.12f,
            true,              // MEDIDO (ficha): "en grupo ... ahuyentar a depredadores grandes"
            true,              // MEDIDO: castaneteo, como el de collar
            true,              // MEDIDO (ficha): vocaliza fuerte en grupo
            "Vulnerable (UICN)", "En peligro de extincion (NOM-059-SEMARNAT-2010)",
        },
    };
    return TABLA[id < NUM_ESPECIES_PECARI ? id : 0];
}

// Bioma: el de collar usa PecariSpawn::IdoneidadBioma (generalista). El de
// labios blancos SOLO selva/bosque humedo y subhumedo bien conservado.
//
// NOTA (pedida): src/terrain/BiomeTypes.h no tiene "selva humeda": el bioma
// mas cercano es BIOME_FOREST. Los ocotales (pino) quedan FUERA: la ficha dice
// selva tropical, no pinar de montana.
inline bool BiomaValidoLabios(TerrainGen::BiomeType b) {
    return b == TerrainGen::BIOME_FOREST;
}

} // namespace Fauna

#endif // PECARI_ESPECIES_H
