#ifndef RIVER_GENERATOR_H
#define RIVER_GENERATOR_H

#include "NoiseSystem.h"
#include "ClimateGenerator.h"

// ============================================================================
// RIVER GENERATOR - Ríos continentales
// ============================================================================
// RESPONSABILIDAD UNICA: decidir si una columna pertenece al cauce de un río
// y cuánto hay que excavar.
//
// ----------------------------------------------------------------------------
// ALGORITMO: LA LINEA CERO DE UN CAMPO DE RUIDO
// ----------------------------------------------------------------------------
// Un río es una CURVA, no una mancha. Umbralizar ruido (`if n > k`) produce
// regiones, que darían lagos alargados, no cauces.
//
// La técnica correcta es tomar el conjunto de nivel CERO de un campo continuo:
//
//     |noise(x,z)| < w   ->  estás dentro del cauce
//
// El conjunto donde un campo suave vale ~0 es una curva de grosor 2w que
// serpentea por todo el mundo y NUNCA se corta: exactamente la topología de
// un río. Cuanto más cerca de cero, más cerca del centro del cauce, lo que
// además da gratis el perfil en V (más profundo en el medio).
//
// Se aplica domain warping para que el trazado no sea una sinusoide regular
// sino que tenga meandros y recodos.
//
// ----------------------------------------------------------------------------
// POR QUE LOS RIOS NO LLEGAN AL MAR NI A LA MONTAÑA ALTA
// ----------------------------------------------------------------------------
// El cauce se desvanece por dos factores continuos:
//   - continentalidad baja (cerca del océano): el río se funde con el mar en
//     vez de cortarlo con un canal artificial.
//   - altitud muy alta: no se excavan cañones en las cumbres.
// Ambos factores son suaves, así que el río se estrecha gradualmente en vez
// de terminar de golpe.
// ============================================================================

namespace TerrainGen {

class RiverGenerator {
private:
    int seed;

    int seedMain()   const { return seed + 3529471; }
    int seedWarp()   const { return seed + 3643229; }
    int seedWidth()  const { return seed + 3756987; }
    int seedBranch() const { return seed + 3870745; }

public:
    // ---- PARAMETROS AJUSTABLES ----

    // ⭐ PEDIDO: "haz que los rios tengan en promedio de profundidad 9
    // bloques, y que midan 100 bloques de ancho y sea indefinido el largo".
    //
    // ANCHO. El cauce es la franja donde |campo| < semianchura, asi que mide
    // (2 x semianchura) / (lo que cambia el campo por bloque), y eso ultimo lo
    // da la frecuencia. Para pasar de 20 bloques a 100 sin que medio mundo sea
    // rio, la frecuencia baja a la mitad (los rios quedan mas separados: uno
    // cada mil y pico bloques) y la semianchura sube. Medido en el test.
    static constexpr float RIVER_SCALE = 0.00070f;
    static constexpr float RIVER_WIDTH = 0.070f;

    // Segunda red, los afluentes: mas estrechos (unos 40 bloques).
    static constexpr float BRANCH_SCALE = 0.00120f;
    static constexpr float BRANCH_WIDTH = 0.060f;

    // HONDO. Lo que se excava en el centro. El agua llena tres cuartos (el
    // resto es la orilla que asoma), y el fondo ya no es una V sino una
    // artesa -- plano casi todo el ancho, con los taludes en el borde
    // (TALUD) --, asi que la media de agua a lo ancho sale de unos 9 bloques.
    static constexpr float RIVER_DEPTH = 14.0f;
    static constexpr float TALUD = 0.28f;       // la parte de la semianchura que es talud
    // La humedad del clima (0 arido, 1 selvatico) por debajo de la cual no
    // hay agua, y a partir de la cual la hay toda.
    static constexpr float HUMEDAD_SECA = 0.16f, HUMEDAD_PLENA = 0.30f;

    explicit RiverGenerator(int s) : seed(s) {}

    // ========================================================================
    // INTENSIDAD DE RIO EN UN PUNTO -> [0, 1]
    // ========================================================================
    // 0   = sin río
    // 1   = centro del cauce (máxima profundidad)
    // Los valores intermedios forman las orillas, lo que da el perfil en V.
    float GetRiverStrength(float x, float z, const ClimateData& c) const {
        // ---- Factores de supresión ----
        // Cerca del océano el río se disuelve en el mar.
        const float landFactor = Noise::smoothstep(0.46f, 0.58f, c.continentalness);
        if (landFactor <= 0.001f) return 0.0f;

        // ⭐ PEDIDO POSTERIOR, que manda: el agua "solo se podra generar en
        // niveles [de] menos altitud y por bioma". (Antes de esto se habia
        // quitado el corte de altura para que el rio no tuviera final.)
        //   ALTITUD: por encima de la cota 88 el cauce se va cerrando y a la
        //            104 no queda: no hay rios en la alta montana.
        //   BIOMA:   lo decide la humedad del clima, que es lo que separa el
        //            desierto del bosque. En lo arido no corre agua; en lo
        //            humedo, toda.
        // Los dos son suaves: el rio se estrecha y se hace somero antes de
        // acabarse, no se corta en seco.
        const float altitudeFactor =
            (1.0f - Noise::smoothstep(88.0f, 104.0f, c.baseHeight)) *
            Noise::smoothstep(HUMEDAD_SECA, HUMEDAD_PLENA, c.humidity);
        if (altitudeFactor <= 0.001f) return 0.0f;

        // ---- Trazado principal ----
        // Domain warping: sin él, la curva cero sería demasiado regular y los
        // ríos parecerían trazados con regla.
        float wx, wz;
        Noise::warp2D(seedWarp(),
                      x * RIVER_SCALE,
                      z * RIVER_SCALE,
                      0.55f, wx, wz);

        const float field = Noise::fbmSimplex2D(seedMain(), wx, wz, 3, 2.0f, 0.5f);

        // Anchura variable: el río se ensancha y estrecha a lo largo del cauce.
        const float widthMod = Noise::toUnit(
            Noise::fbmSimplex2D(seedWidth(), x * 0.0009f, z * 0.0009f, 2));
        const float halfWidth = RIVER_WIDTH * (0.65f + widthMod * 0.8f);

        // |field| < halfWidth -> dentro del cauce.
        const float d = fabsf(field);
        float strength = 0.0f;
        if (d < halfWidth) {
            strength = perfil(1.0f - (d / halfWidth));
        }

        // ---- Segunda red (afluentes) ----
        // Otra escala y otro seed: se cruzan con la principal formando
        // confluencias y aumentando la densidad total de ríos.
        float bx, bz;
        Noise::warp2D(seedBranch() + 11,
                      x * BRANCH_SCALE,
                      z * BRANCH_SCALE,
                      0.45f, bx, bz);
        const float branch = Noise::fbmSimplex2D(seedBranch(), bx, bz, 3, 2.0f, 0.5f);

        const float bd = fabsf(branch);
        if (bd < BRANCH_WIDTH) {
            float bs = perfil(1.0f - (bd / BRANCH_WIDTH));
            // Los afluentes son algo menos profundos que el cauce principal.
            bs *= 0.8f;
            if (bs > strength) strength = bs;
        }

        return strength * landFactor * altitudeFactor;
    }

    // Lo dentro que esta un punto del cauce PRINCIPAL: 0 en el centro, 1 en la
    // orilla, mas de 1 fuera. (Para medir el ancho en los tests.)
    float MainDistance(float x, float z) const {
        float wx, wz;
        Noise::warp2D(seedWarp(), x * RIVER_SCALE, z * RIVER_SCALE, 0.55f, wx, wz);
        const float field = Noise::fbmSimplex2D(seedMain(), wx, wz, 3, 2.0f, 0.5f);
        const float widthMod = Noise::toUnit(Noise::fbmSimplex2D(seedWidth(), x * 0.0009f, z * 0.0009f, 2));
        return fabsf(field) / (RIVER_WIDTH * (0.65f + widthMod * 0.8f));
    }

    // El corte del cauce: `t` va de 0 en la orilla a 1 en el centro. Sube en el
    // talud y luego es plano: una artesa, no una V.
    static float perfil(float t) {
        float s = t / TALUD;
        if (s >= 1.0f) return 1.0f;
        if (s <= 0.0f) return 0.0f;
        return s * s * (3.0f - 2.0f * s);
    }

    // ========================================================================
    // HACIA DONDE CORRE
    // ========================================================================
    // A lo LARGO del cauce: el rio es una curva de nivel del campo, y la
    // direccion de una curva de nivel es la del gradiente girada un cuarto de
    // vuelta. El gradiente no cambia de signo al cruzar el rio, asi que las
    // dos orillas y el centro corren hacia el mismo lado. (Antes se usaba el
    // gradiente de la fuerza, que apunta al centro: el agua "corria" de la
    // orilla al medio, y en el fondo plano de ahora no daria nada.)
    void GetFlow(float x, float z, float& fx, float& fz) const {
        auto campoMain = [&](float px, float pz) {
            float wx, wz;
            Noise::warp2D(seedWarp(), px * RIVER_SCALE, pz * RIVER_SCALE, 0.55f, wx, wz);
            return Noise::fbmSimplex2D(seedMain(), wx, wz, 3, 2.0f, 0.5f);
        };
        auto campoBranch = [&](float px, float pz) {
            float bx, bz;
            Noise::warp2D(seedBranch() + 11, px * BRANCH_SCALE, pz * BRANCH_SCALE, 0.45f, bx, bz);
            return Noise::fbmSimplex2D(seedBranch(), bx, bz, 3, 2.0f, 0.5f);
        };
        // El que este mas dentro de su cauce manda.
        const float dm = fabsf(campoMain(x, z)) / RIVER_WIDTH, db = fabsf(campoBranch(x, z)) / BRANCH_WIDTH;
        constexpr float D = 3.0f;
        float gx, gz;
        if (dm <= db) { gx = campoMain(x + D, z) - campoMain(x - D, z); gz = campoMain(x, z + D) - campoMain(x, z - D); }
        else { gx = campoBranch(x + D, z) - campoBranch(x - D, z); gz = campoBranch(x, z + D) - campoBranch(x, z - D); }
        fx = -gz;
        fz = gx;
    }

    // ========================================================================
    // EXCAVACION: bloques a RESTAR de la altura del terreno
    // ========================================================================
    float GetRiverCarve(float x, float z, const ClimateData& c) const {
        const float s = GetRiverStrength(x, z, c);
        if (s <= 0.0f) return 0.0f;
        return s * RIVER_DEPTH;
    }

    // Un punto es lecho de río si la intensidad supera este umbral.
    // Se usa para decidir dónde poner arcilla y arena.
    static constexpr float BED_THRESHOLD = 0.35f;
    static bool IsRiverBed(float strength) {
        return strength > BED_THRESHOLD;
    }
};

} // namespace TerrainGen

#endif // RIVER_GENERATOR_H
