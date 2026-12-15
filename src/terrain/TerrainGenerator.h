#ifndef TERRAIN_GENERATOR_H
#define TERRAIN_GENERATOR_H

#include "NoiseSystem.h"
#include "ClimateGenerator.h"
#include "BiomeGenerator.h"
#include "MountainGenerator.h"
#include "OceanGenerator.h"
#include "BeachGenerator.h"
#include "RiverGenerator.h"
#include "DecorationSystem.h"
#include "BiomeTypes.h"
#include <unordered_map>

// ============================================================================
// TERRAIN GENERATOR - ETAPA 3 (Relieve multicapa) + ETAPA 10 (Transiciones)
// ============================================================================
// RESPONSABILIDAD UNICA: componer la ALTURA final del terreno y el bioma
// efectivo de cada columna, combinando los modulos especializados.
//
// ARQUITECTURA MULTICAPA (de mayor a menor escala):
//
//   CAPA 1  Continentes    -> ClimateGenerator (spline de continentalidad)
//   CAPA 2  Macro relieve  -> FBM de baja frecuencia
//   CAPA 3  Montanas       -> MountainGenerator (ridged + cordilleras)
//   CAPA 4  Oceanos        -> OceanGenerator (batimetria)
//   CAPA 5  Colinas        -> FBM de frecuencia media
//   CAPA 6  Micro relieve  -> FBM de frecuencia alta, por bioma
//   CAPA 7  Detalles       -> dunas, rugosidad de superficie
//
// Cada capa se SUMA, y cada una esta modulada por factores continuos
// (erosion, continentalidad, mezcla de biomas). Como todos los moduladores
// son campos continuos, la suma tambien lo es: no hay discontinuidades y
// por tanto no hay bordes rectos entre biomas (ETAPA 10).
//
// CACHE DE COLUMNA:
//   Calcular el clima cuesta ~15 evaluaciones de FBM. Hacerlo por voxel
//   (128 veces por columna) seria inviable. Aqui se calcula UNA VEZ por
//   columna y se reutiliza para los 128 voxeles verticales.
// ============================================================================

namespace TerrainGen {

// ----------------------------------------------------------------------------
// Datos precalculados de una columna del terreno
// ----------------------------------------------------------------------------
struct ColumnData {
    ClimateData climate;
    BiomeType   biome;        // Bioma efectivo (ya resuelta la playa)
    int         surfaceHeight;// Altura del bloque solido mas alto
    // Altura SIN redondear. Antes se tiraba al pasar a entero; ahora su
    // parte decimal decide el NIVEL de la capa de arriba, de modo que el
    // terreno sube de 3 en 3 pixeles en vez de a saltos de bloque.
    float       surfaceHeightF;
    float       slope;        // |grad(altura)|, para playas y arboles
    bool        isBeach;
    bool        isOcean;
    float       riverStrength;// [0,1] intensidad del cauce (0 = sin rio)
    bool        isRiverBed;   // true si es lecho de rio (arcilla/arena)
    // La cota de la lamina de un LAGO que cubre esta columna (-1 = no hay).
    // El agua llega justo hasta ahi, plana, sea como sea el fondo.
    int         lakeLevel = -1;
    // La cota de la lamina del RIO en esta columna (el bloque de agua mas
    // alto), o -1 si no lleva agua de rio. Ver TerrainGenerator::ApplyRiver.
    int         riverLevel = -1;
    // La costa aqui: mas de 0, tendida y de arena; menos de 0, de roca y en
    // escalon (ver TerrainGenerator::ApplyCoast).
    float       coast = 0.0f;
    bool        rockyShore = false;   // la franja de roca de una costa rocosa
};

class TerrainGenerator {
private:
    int seed;

    ClimateGenerator  climate;
    BiomeGenerator    biomes;
    MountainGenerator mountains;
    OceanGenerator    oceans;
    BeachGenerator    beaches;
    RiverGenerator    rivers;
    DecorationSystem  decor;

    int seedHills()  const { return seed + 2986471; }
    int seedMicro()  const { return seed + 3100227; }
    int seedDetail() const { return seed + 3213983; }

public:
    static constexpr int SEA_LEVEL = ClimateGenerator::SEA_LEVEL;

    explicit TerrainGenerator(int s)
        : seed(s),
          climate(s),
          biomes(s),
          mountains(s),
          oceans(s),
          beaches(s),
          rivers(s),
          decor(s) {}

    // Acceso a los submodulos (los usa ChunkGenerator).
    const ClimateGenerator&  Climate()    const { return climate; }
    const BiomeGenerator&    Biomes()     const { return biomes;  }
    const DecorationSystem&  Decoration() const { return decor;   }
    const RiverGenerator&    Rivers()     const { return rivers;  }

    // ========================================================================
    // ALTURA DEL TERRENO (nucleo del sistema)
    // ========================================================================
    // Combina TODAS las capas de relieve. Funcion pura de (x,z) y la seed.
    //
    // Se separa de GetColumnData porque BeachGenerator necesita evaluar la
    // altura en los puntos vecinos para calcular la pendiente, y hacerlo a
    // traves de la columna completa seria recursivo.
    float GetTerrainHeight(float x, float z, const ClimateData& c) const {
        // ---- CAPA 1: altura base continental (ya incluye la spline) ----
        float height = c.baseHeight;

        // ---- CAPA 4: batimetria oceanica ----
        height += oceans.GetOceanDetail(x, z, c);

        // ---- CAPA 3: montanas ----
        height += mountains.GetMountainHeight(x, z, c);

        // ---- CAPA 3b: cerros, montes y volcanes inactivos ----
        height += mountains.GetLandformHeight(x, z, c);

        // Factor de tierra firme: atenua las capas terrestres bajo el agua,
        // donde el relieve es mas suave.
        const float landFactor = Noise::smoothstep(0.44f, 0.56f, c.continentalness);

        // ---- CAPA 5: COLINAS ----
        // Frecuencia media. Moduladas por erosion: el terreno erosionado es
        // mas plano, el joven mas ondulado.
        // ⭐ COLINAS MAS SUAVES
        //
        // Iban de 11 bloques de amplitud, que junto con las montanas daba
        // desniveles de golpe dentro de un mismo bioma. Bajadas a 4, el
        // terreno sigue ondulando -- no es una mesa de billar -- pero ya no
        // levanta paredes donde no tocan.
        const float hillAmplitude = Noise::lerp(4.0f, 1.5f, c.erosion);
        const float hills = Noise::fbmSimplex2D(seedHills(),
                                                x * 0.0042f,
                                                z * 0.0042f, 4, 2.0f, 0.5f);
        height += hills * hillAmplitude * landFactor;

        // ---- CAPA 6: MICRO RELIEVE ----
        // Ondulacion pequena que rompe las superficies planas. Sin esto, las
        // planicies se ven como una mesa de billar.
        const float micro = Noise::fbmSimplex2D(seedMicro(),
                                                x * 0.019f,
                                                z * 0.019f, 3, 2.0f, 0.5f);
        height += micro * 2.6f * landFactor;

        // ---- CAPA 7: DETALLE FINO ----
        // Rugosidad de 1 bloque. Da textura a la superficie.
        const float detail = Noise::fbmSimplex2D(seedDetail(),
                                                 x * 0.075f,
                                                 z * 0.075f, 2);
        height += detail * 1.1f * landFactor;

        return ClampToWorldCeiling(height);
    }

    // ========================================================================
    // LIMITADOR DE TECHO CON COMPRESION SUAVE
    // ========================================================================
    // El mundo tiene una altura finita (WORLD_HEIGHT). Un clamp duro
    // (`if (h > max) h = max`) decapitaria las montanas dejando mesetas
    // planas y artificiales, todas exactamente a la misma cota.
    //
    // En su lugar se aplica una COMPRESION ASINTOTICA por encima de
    // SOFT_CEILING: la altura sigue creciendo pero cada vez mas despacio,
    // acercandose a HARD_CEILING sin alcanzarlo nunca. Las cimas conservan
    // su forma y su variacion relativa, simplemente se aplastan un poco.
    //
    // Debajo de SOFT_CEILING (la inmensa mayoria del terreno) la funcion es
    // la identidad, por lo que no altera el relieve normal.
    static float ClampToWorldCeiling(float h) {
        // ⭐ EL TECHO SUBE CON LA ALTURA DEL MUNDO (128 -> 512).
        //
        // ⚠️ PERO EL NIVEL DEL MAR NO SE TOCA, Y ESA ES LA DECISION CLAVE.
        //
        // Lo facil habria sido multiplicar todo por 4 al subir la altura. Seria
        // un error de diseño: el mar quedaria en la cota 248 y el jugador
        // tendria que cavar 200 bloques para llegar al agua, o volar 200 para
        // ver el cielo. Todo el contenido --playas, cuevas, arboles, la fauna--
        // esta calibrado alrededor de SEA_LEVEL=62, y moverlo obligaria a
        // recalibrarlo entero sin ganar nada.
        //
        // Lo que se gana con la altura NO es "el mundo entero mas grande": es
        // CABECERA. El suelo se queda donde estaba y lo que crece es lo que
        // puede levantarse sobre el:
        //
        //     mar y costas      62          <- IGUAL que antes
        //     colinas y bosque  65-90       <- IGUAL que antes
        //     montanas          hasta 124   -> hasta 300
        //     cielo libre       4 bloques   -> 212 bloques
        //
        // O sea: las cordilleras dejan de estar decapitadas contra el techo
        // (con 124 todas las cimas acababan a la misma cota, que es lo que se
        // veia como "montanas planas por arriba") y queda sitio de verdad para
        // volar.
        constexpr float SOFT_CEILING = 200.0f;  // donde empieza la compresion
        constexpr float HARD_CEILING = 300.0f;  // asintota, MUY por debajo de 512
        constexpr float FLOOR        = 4.0f;   // sobre la bedrock

        // Suelo duro: la combinacion de fosas oceanicas + taludes puede
        // empujar la altura a valores negativos. Aunque ChunkGenerator la
        // acota antes de escribir, un surfaceHeight negativo se propagaria a
        // GetWaterDepth y a la clasificacion de oceano profundo, dando
        // profundidades incoherentes. Se corta aqui, en el origen.
        if (h < FLOOR) return FLOOR;

        if (h <= SOFT_CEILING) return h;

        const float excess = h - SOFT_CEILING;
        const float range  = HARD_CEILING - SOFT_CEILING;
        // Compresion hiperbolica: excess/(1+excess/range) -> range
        const float compressed = excess / (1.0f + excess / range);
        return SOFT_CEILING + compressed;
    }

    // ========================================================================
    // ALTURA CON DETALLE ESPECIFICO DE BIOMA
    // ========================================================================
    // ETAPA 10: la clave de las transiciones suaves.
    //
    // El detalle propio del bioma (dunas de desierto, rugosidad de bosque)
    // se aplica ESCALADO POR blendWeight. En el centro del bioma se aplica
    // al 100%; en la frontera se desvanece a 0. Resultado: las dunas del
    // desierto se aplanan progresivamente al acercarse a la planicie, en
    // lugar de cortarse de golpe en una linea.
    float ApplyBiomeDetail(float x, float z, float baseHeight,
                           const BiomeSample& sample, const ClimateData& c) const {
        const BiomeDefinition& def = GetBiome(sample.dominant);

        // Bajo el agua no se aplica detalle de bioma terrestre.
        const float landFactor = Noise::smoothstep(0.46f, 0.58f, c.continentalness);
        if (landFactor <= 0.001f) return baseHeight;

        float h = baseHeight;

        // Peso de mezcla: 0 en frontera -> el detalle se desvanece.
        const float w = sample.blendWeight * landFactor;

        // --- Detalle generico del bioma ---
        const float biomeNoise = Noise::fbmSimplex2D(seed + 3327739 + (int)sample.dominant * 131,
                                                     x * def.detailFrequency,
                                                     z * def.detailFrequency, 3);
        h += biomeNoise * def.heightVariation * 0.32f * w;

        // --- ETAPA 8: dunas, exclusivas del desierto ---
        if (sample.dominant == BIOME_DESERT) {
            h += decor.GetDuneHeight(x, z) * w;
        }

        // El detalle de bioma tambien puede empujar contra el techo.
        return ClampToWorldCeiling(h);
    }

    // ========================================================================
    // ⭐ LOS LAGOS
    // ========================================================================
    // PEDIDO: "haz mas grandes y anchos los rios y lagos y mas profundos la
    // mayoria". El generador no tenia lagos en tierra: solo rios y mar.
    //
    // El mundo se parte en casillas de LAKE_CELL bloques y algo mas de la
    // mitad -- casi todas las que no caen en mar o en cuesta -- lleva UN lago, con el centro movido dentro de la casilla (nunca
    // tan cerca del borde como para salirse de ella), un radio de 26 a 62
    // bloques y de 6 a 16 de hondo -- la mayoria, de 9 para arriba.
    //
    // Lo que hace lago a un lago es que su lamina es PLANA: la cota se toma
    // del terreno en el centro y vale para todo el. Por dentro el terreno se
    // rebaja en cuenco (la orilla queda un bloque bajo el agua, el centro lo
    // que mida de hondo), y en un anillo de fuera se sube lo que quedara por
    // debajo de la lamina, para que el agua no tenga por donde salirse.
    //
    // No hay lago donde el terreno cae mucho (haria falta una presa de diez
    // bloques), ni casi a nivel del mar, ni en la alta montana.
    static constexpr float ROCKY_COAST = -0.12f;    // por debajo de esto la costa es de roca
    static constexpr int   LAKE_CELL = 300;
    static constexpr float LAKE_RIM  = 9.0f;
    struct Lake {
        bool  hay = false;
        float cx = 0, cz = 0, radio = 0, hondo = 0;
        int   nivel = -1;       // el bloque de agua mas alto
    };
    Lake LakeOfCell(int gx, int gz) const {
        // Lo mismo para todas las columnas de la casilla: se guarda. (Un mapa
        // por hilo: el terreno se genera en varios a la vez.)
        struct Clave { int s, x, z; bool operator==(const Clave& o) const { return s == o.s && x == o.x && z == o.z; } };
        struct Hash { size_t operator()(const Clave& k) const { return (size_t)detail::hash3D(k.s, k.x, k.z, 77); } };
        thread_local std::unordered_map<Clave, Lake, Hash> cache;
        const Clave k{ seed, gx, gz };
        const auto it = cache.find(k);
        if (it != cache.end()) return it->second;
        if (cache.size() > 2048) cache.clear();

        Lake l;
        const uint32_t h = detail::hash2D(seed + 5119873, gx, gz);
        if ((h & 255u) < 225u) {                                            // ~88% (luego se descartan las de mar o cuesta)
            const float ux = detail::hashToUnit(detail::hash2D(seed + 5119874, gx, gz));
            const float uz = detail::hashToUnit(detail::hash2D(seed + 5119875, gx, gz));
            const float ur = detail::hashToUnit(detail::hash2D(seed + 5119876, gx, gz));
            const float uh = detail::hashToUnit(detail::hash2D(seed + 5119877, gx, gz));
            l.radio = 26.0f + 36.0f * ur;
            l.hondo = 6.0f + 10.0f * std::sqrt(uh);                         // la raiz: la mayoria, hondos
            const float margen = l.radio * 1.3f + LAKE_RIM + 4.0f;
            l.cx = (float)gx * LAKE_CELL + margen + ux * ((float)LAKE_CELL - 2.0f * margen);
            l.cz = (float)gz * LAKE_CELL + margen + uz * ((float)LAKE_CELL - 2.0f * margen);
            const ClimateData cc = climate.GetClimateData(l.cx, l.cz);
            const float hc = GetTerrainHeight(l.cx, l.cz, cc);
            float lo = hc, hi = hc;
            for (int a = 0; a < 8; ++a) {
                const float ang = (float)a * 0.7853982f;
                const float px = l.cx + std::cos(ang) * l.radio, pz = l.cz + std::sin(ang) * l.radio;
                const float hp = GetTerrainHeight(px, pz, climate.GetClimateData(px, pz));
                if (hp < lo) lo = hp;
                if (hp > hi) hi = hp;
            }
            l.nivel = (int)floorf((hc + lo) * 0.5f) - 1;
            // Solo en cotas bajas y medias (nada de lagos en la alta montana) y
            // donde el clima es humedo: en lo arido no se sostiene un lago.
            l.hay = lo > (float)SEA_LEVEL + 7.0f && hi < 96.0f && (hi - lo) < 16.0f &&
                    cc.humidity > RiverGenerator::HUMEDAD_PLENA;
        }
        cache.emplace(k, l);
        return l;
    }
    // Lo que el lago le hace a la altura `h` de esta columna. Devuelve la cota
    // de la lamina si la columna queda bajo el agua, o -1.
    int ApplyLake(float x, float z, float& h, bool* enAnillo = nullptr) const {
        const int gx = (int)floorf(x / (float)LAKE_CELL), gz = (int)floorf(z / (float)LAKE_CELL);
        const Lake l = LakeOfCell(gx, gz);
        if (!l.hay) return -1;
        const float dx = x - l.cx, dz = z - l.cz;
        const float tope = l.radio * 1.3f + LAKE_RIM;
        if (dx * dx + dz * dz > tope * tope) return -1;
        // La orilla no es un circulo: el radio cambia con la direccion.
        const float forma = Noise::fbmSimplex2D(seed + 5119878, x * 0.021f, z * 0.021f, 2, 2.0f, 0.5f);
        const float radio = l.radio * (1.0f + 0.28f * forma);
        const float d = std::sqrt(dx * dx + dz * dz);
        const float nivel = (float)l.nivel;
        if (d < radio) {
            // Dentro: cuenco. En la orilla, un bloque de agua; en el centro, todo el hondo.
            float t = 1.0f - d / radio;
            t = t * t * (3.0f - 2.0f * t);
            float fondo = nivel - 0.5f - l.hondo * t;
            if (fondo < (float)SEA_LEVEL + 1.0f) fondo = (float)SEA_LEVEL + 1.0f;     // nunca por debajo del mar: seria oceano
            if (fondo > nivel - 0.5f) fondo = nivel - 0.5f;
            if (h > fondo) h = fondo;
            // (Un rio que cruce el lago puede haber excavado mas: tampoco baja del mar.)
            if (h < (float)SEA_LEVEL + 1.0f) h = (float)SEA_LEVEL + 1.0f;
            return l.nivel;
        }
        if (d < radio + LAKE_RIM) {
            if (enAnillo) *enAnillo = true;
            // El anillo: nada por debajo de la lamina, y lo de encima sube poco a poco.
            const float u = (d - radio) / LAKE_RIM;
            const float lo = nivel + 0.25f;
            const float hi = nivel + 1.0f + u * u * 14.0f;
            if (h < lo) h = lo;
            if (h > hi) h = hi;
        }
        return -1;
    }

    // ========================================================================
    // ⭐ LAS COSTAS
    // ========================================================================
    // PEDIDO: "mejora la generacion de costas, terreno y todo para que sea mas
    // realista". Todas las costas eran iguales: el terreno entraba en el mar
    // con la pendiente que trajera y una franja de arena a la altura del agua.
    //
    // Ahora cada tramo de costa tiene un caracter, que cambia despacio (cada
    // varios cientos de bloques) y sin saltos:
    //
    //   TENDIDA (tipo > 0)  la franja de alrededor del nivel del mar se aplana
    //       hasta la mitad de su pendiente: playa ancha por arriba y, por
    //       debajo, un bajio que gana fondo poco a poco. Es donde hay arena.
    //   ROCOSA  (tipo < 0)  al reves: lo que asoma sube de golpe (un cantil de
    //       hasta cuatro bloques) y lo sumergido cae pronto. Sin arena: roca
    //       y grava.
    //
    // Solo toca la franja de la costa (de 10 bloques bajo el mar a 13 sobre
    // el) y se desvanece en sus bordes, DESPACIO: si el escalon se deshiciera
    // en menos bloques de los que mide, el terreno se daria la vuelta (lo mas
    // alto quedaria por debajo). El interior y el mar abierto no cambian.
    float CoastType(float x, float z) const {
        return Noise::fbmSimplex2D(seed + 6200417, x * 0.0030f, z * 0.0030f, 2, 2.0f, 0.5f);
    }
    void ApplyCoast(float x, float z, float& h) const {
        const float d = h - (float)SEA_LEVEL;
        if (d < -10.0f || d > 13.0f) return;
        const float t = CoastType(x, z);
        if (t >= 0.0f) {
            const float k = Noise::smoothstep(0.0f, 0.35f, t);
            const float w = 1.0f - Noise::smoothstep(3.0f, d < 0.0f ? 7.0f : 9.0f, fabsf(d));
            h = (float)SEA_LEVEL + d * (1.0f - 0.5f * k * w);
        } else {
            const float k = Noise::smoothstep(0.0f, 0.35f, -t);
            if (d > 0.5f) {
                const float w = Noise::smoothstep(0.5f, 2.5f, d) * (1.0f - Noise::smoothstep(5.0f, 13.0f, d));
                h += 4.0f * k * w;
            } else if (d < 0.0f) {
                const float w = Noise::smoothstep(0.0f, 2.0f, -d) * (1.0f - Noise::smoothstep(4.0f, 10.0f, -d));
                h -= 3.0f * k * w;
            }
        }
    }

    // ========================================================================
    // ⭐ SIN CASCADAS DEL TAMANO DE UNA MONTANA
    // ========================================================================
    // PEDIDO: "elimina que las cascadas sean de montanas enteras".
    //
    // DE DONDE SALIAN. El rio es una franja de cien bloques que serpentea por
    // el mapa sin mirar el relieve, y su agua se pone "hasta la cota del
    // terreno" de cada columna. En llano eso es un rio. Pero cuando la franja
    // cruzaba una montana, un cerro o un volcan, el agua subia y bajaba con la
    // ladera: una lamina de cien bloques de ancho tumbada sobre el monte, de
    // la base a la cumbre. El corte de altitud que ya habia mira la altura
    // BASE del continente, que no incluye las montanas, asi que no lo evitaba.
    //
    // Ahora el cauce se cierra donde hay relieve levantado: con menos de
    // RIO_RELIEVE_LIBRE bloques de monte el rio va entero; a partir de ahi se
    // estrecha y se hace somero, y con RIO_RELIEVE_CORTE ya no queda. El rio
    // rodea el pie de la montana en vez de escalarla.
    static constexpr float RIO_RELIEVE_LIBRE = 1.5f;
    static constexpr float RIO_RELIEVE_CORTE = 6.0f;
    float RiverStrengthAt(float x, float z, const ClimateData& c) const {
        const float s = rivers.GetRiverStrength(x, z, c);
        if (s <= 0.0f) return 0.0f;
        float relieve = mountains.GetMountainHeight(x, z, c) + mountains.GetLandformHeight(x, z, c);
        if (relieve < 0.0f) relieve = 0.0f;
        return s * (1.0f - Noise::smoothstep(RIO_RELIEVE_LIBRE, RIO_RELIEVE_CORTE, relieve));
    }

    // ========================================================================
    // ⭐ EL RIO TIENE SU COTA, COMO UN LAGO
    // ========================================================================
    // Quitar el rio de las laderas no bastaba. El agua se ponia "tantos bloques
    // sobre el fondo" de cada columna, y el fondo era el terreno de ESA columna
    // menos lo excavado: la lamina subia y bajaba con cada ondulacion del
    // suelo. MEDIDO: una de cada tres parejas de columnas vecinas del mismo rio
    // tenia el agua a distinta altura, y habia paredes de agua de diez bloques
    // (cien de ancho) donde el fondo bajaba del nivel del mar o tocaba el
    // borde de un lago.
    //
    // Ahora la lamina es una cota PROPIA y suave: RIO_BAJO_LA_BASE bloques por
    // debajo de la altura base del continente (la que cambia a lo largo de
    // cientos de bloques, sin colinas ni rugosidad), y nunca por debajo del
    // mar. El terreno se adapta a ella, no al reves:
    //   - donde hay agua (lo de dentro del cauce) el fondo se excava DESDE la
    //     lamina: un bloque en la orilla, RIO_HONDO mas en el centro;
    //   - la franja de fuera es la ORILLA: baja en cuesta hasta quedar justo
    //     por encima de la lamina, y si el terreno era mas bajo que el agua,
    //     sube hasta ahi (un ribazo). El agua no tiene por donde salirse;
    //   - cerca de la costa la cota es la del mar y el cauce es una ria: se
    //     llena como mar, a su nivel, sin escalon.
    // Devuelve la cota de la lamina si la columna lleva agua de rio, o -1.
    static constexpr float RIO_BAJO_LA_BASE = 5.0f;
    static constexpr float RIO_HONDO = 10.0f;
    static constexpr float RIO_ORILLA = 0.6f;       // lo que asoma la orilla sobre la lamina
    int RiverLevel(const ClimateData& c) const {
        const int nivel = (int)floorf(c.baseHeight - RIO_BAJO_LA_BASE);
        return nivel < SEA_LEVEL ? SEA_LEVEL : nivel;
    }
    int ApplyRiver(float s, const ClimateData& c, float& h) const {
        if (s <= 0.0f) return -1;
        const int nivel = RiverLevel(c);
        if (RiverGenerator::IsRiverBed(s)) {
            const float u = (s - RiverGenerator::BED_THRESHOLD) / (1.0f - RiverGenerator::BED_THRESHOLD);
            const float fondo = (float)nivel - 0.5f - RIO_HONDO * u;
            if (h > fondo) h = fondo;
            // (El fondo puede quedar por debajo de la cota del mar: sigue
            // siendo rio y se llena hasta SU lamina. Ver col.isOcean.)
            return nivel;
        }
        // La orilla. (A nivel del mar no hace falta ribazo: lo que quede por
        // debajo es mar, a la misma cota.) Su cota se redondea hacia arriba:
        // la lamina cambia de bloque en bloque a lo largo del rio, y la orilla
        // tiene que cubrir tambien la de la columna de al lado.
        const float orilla = floorf(c.baseHeight - RIO_BAJO_LA_BASE + 0.5f) + RIO_ORILLA;
        if (h > orilla) h += (orilla - h) * Noise::smoothstep(0.0f, RiverGenerator::BED_THRESHOLD, s);
        else if (orilla > (float)SEA_LEVEL + 1.0f) h += (orilla - h) * Noise::smoothstep(0.0f, 0.06f, s);
        return -1;
    }

    // ========================================================================
    // ALTURA FINAL (incluye bioma) - punto de entrada para el muestreo
    // ========================================================================
    // ⭐ SIN ISLOTES A RAS DEL MAR (2026-12-15). PEDIDO: "en islas pequenas no
    // pase este error y que el agua lo cubra por completo por que no esta a un
    // nivel superior del agua, solo pueden haber islas si estan a 2 o mas
    // bloques a nivel del mar".
    // MEDIDO (captura del usuario): una franja de arena seca a cota 62-63 en
    // pleno mar. El relleno de mar solo pone agua si la superficie < SEA_LEVEL,
    // asi que una columna a 62 queda seca, su capa parcial queda POR DEBAJO de
    // la lamina vecina (63) y el agua de al lado dibuja una pared vertical.
    // Regla: la tierra que no sube al menos 2 bloques sobre el mar se hunde
    // bajo el. Es continua por debajo (no hace escalones en el fondo) y nunca
    // sube una columna; de 64 para arriba no se toca nada.
    static float HundirRasDelMar(float h) {
        const float corte = (float)SEA_LEVEL + 2.0f;
        if (h >= corte) return h;
        const float hundida = (float)SEA_LEVEL - 1.0f - (corte - h) * 0.5f;
        return hundida < h ? hundida : h;
    }

    float GetFinalHeight(float x, float z) const {
        const ClimateData c = climate.GetClimateData(x, z);
        const float base = GetTerrainHeight(x, z, c);
        const BiomeSample s = biomes.SampleBiome(climate, x, z);
        float h = ApplyBiomeDetail(x, z, base, s, c);
        ApplyCoast(x, z, h);
        // El cauce debe verse tambien aqui: esta funcion alimenta el calculo
        // de pendiente, y sin el rio las orillas parecerian planas.
        const int rio = ApplyRiver(RiverStrengthAt(x, z, c), c, h);
        const int lago = ApplyLake(x, z, h);
        if (rio < 0 && lago < 0) h = HundirRasDelMar(h);
        return h;
    }

    // ========================================================================
    // DATOS COMPLETOS DE UNA COLUMNA
    // ========================================================================
    // Calcula todo lo necesario para rellenar la columna vertical.
    // ESTA es la funcion que llama ChunkGenerator, una vez por columna.
    ColumnData GetColumnData(float x, float z) const {
        ColumnData col;

        col.climate = climate.GetClimateData(x, z);

        // El jitter de frontera desplaza el punto de evaluacion del bioma.
        // A esa distancia (~6 bloques) los campos climaticos son practicamente
        // identicos, por lo que se reutiliza el clima ya calculado en vez de
        // volver a evaluarlo: ahorra una GetClimateData completa por columna.
        float jx, jz;
        biomes.JitterPosition(x, z, jx, jz);
        const BiomeSample sample =
            biomes.SampleBiomeFromClimate(climate, jx, jz, col.climate);

        // Altura en el punto
        const float baseH = GetTerrainHeight(x, z, col.climate);
        float h = ApplyBiomeDetail(x, z, baseH, sample, col.climate);

        // ---- COSTAS: tendida o rocosa (ver ApplyCoast) ----
        // Antes que el rio, para que el cauce corte la costa ya formada.
        ApplyCoast(x, z, h);
        col.coast = CoastType(x, z);

        // ---- RIOS: excavar el cauce ----
        // Se resta DESPUES del detalle de bioma para que el rio corte por
        // encima de dunas y rugosidad; si se restara antes, el micro relieve
        // volveria a rellenar el lecho y el cauce quedaria roto.
        // (RiverStrengthAt: el cauce se cierra en las laderas, ver arriba.)
        col.riverStrength = RiverStrengthAt(x, z, col.climate);
        col.riverLevel = ApplyRiver(col.riverStrength, col.climate, h);
        col.isRiverBed = col.riverLevel >= 0;
        // ---- LAGOS: el cuenco y su anillo (ver ApplyLake) ----
        // Bajo un lago la columna se trata como lecho: fondo de arena, sin
        // arboles, y el generador de cuevas no la perfora.
        bool enAnilloDeLago = false;
        col.lakeLevel = ApplyLake(x, z, h, &enAnilloDeLago);
        if (col.lakeLevel >= 0) {
            col.isRiverBed = true;
            col.riverLevel = -1;            // manda la lamina del lago
            if (col.riverStrength < 0.5f) col.riverStrength = 0.5f;
        } else if (enAnilloDeLago && col.riverStrength > 0.0f) {
            // ⭐ EL BORDE DEL LAGO ES TIERRA, NO RIO. El anillo de un lago es el
            // dique que lo contiene. Si por ahi pasaba un cauce, quedaban
            // pegadas dos aguas a distinta cota (la del lago y la del rio): un
            // escalon de agua rodeando el lago. En el anillo no hay rio, y el
            // dique asoma tambien por encima de la lamina del rio de al lado.
            const int nivelRio = RiverLevel(col.climate);
            if (nivelRio > SEA_LEVEL && h < (float)nivelRio + RIO_ORILLA) h = (float)nivelRio + RIO_ORILLA;
            col.riverStrength = 0.0f;
            col.isRiverBed = false;
            col.riverLevel = -1;
        }

        // --------------------------------------------------------------------
        // PENDIENTE (diferencias finitas centradas)
        // --------------------------------------------------------------------
        // Necesaria para dos cosas criticas:
        //   1. Impedir playas en acantilados (ETAPA 6)
        //   2. Impedir arboles flotando en paredes verticales (ETAPA 7)
        //
        // OPTIMIZACION IMPORTANTE:
        // Se muestrea GetTerrainHeight (relieve base) y NO GetFinalHeight
        // (que ademas evalua bioma y detalle). Motivo:
        //
        //   GetFinalHeight llama a SampleBiome, que a su vez hace 5
        //   evaluaciones climaticas. Usarlo 4 veces costaba 25 evaluaciones
        //   de clima por columna -> 58 us/columna -> ~15 ms por chunk solo
        //   en pendiente. Medido con perfilador.
        //
        // La pendiente solo se usa para umbrales gruesos (es acantilado?
        // es demasiado inclinado para un arbol?), y el detalle de bioma
        // aporta +-2 bloques sobre una escala de decenas. Muestrear el
        // relieve base da la misma decision a 1/5 del coste.
        //
        // Se reutiliza el clima YA calculado en los 4 puntos vecinos, que
        // es una aproximacion valida porque los campos climaticos varian en
        // escalas de cientos de bloques y aqui D=2.
        // (Rios y lagos tienen su propia lamina: no se tocan.)
        if (!col.isRiverBed) h = HundirRasDelMar(h);

        constexpr float D = 2.0f; // distancia de muestreo
        const float hxm = GetTerrainHeight(x - D, z, col.climate);
        const float hxp = GetTerrainHeight(x + D, z, col.climate);
        const float hzm = GetTerrainHeight(x, z - D, col.climate);
        const float hzp = GetTerrainHeight(x, z + D, col.climate);

        col.slope = BeachGenerator::ComputeSlope(hxm, hxp, hzm, hzp, D);

        col.surfaceHeight = (int)floorf(h);
        col.surfaceHeightF = h;   // se conserva el decimal para el nivel

        // --------------------------------------------------------------------
        // RESOLUCION DEL BIOMA EFECTIVO
        // --------------------------------------------------------------------
        BiomeType effective = sample.dominant;

        // ⭐ LA MONTANA SE DECIDE POR SU ALTURA, NO SOLO POR EL CLIMA.
        //
        // El selector de biomas tiene apagada la rama de montana (asignaba
        // roca por erosion aunque el terreno fuera llano). Aqui se pone donde
        // de verdad hay cordillera: ladera rocosa por encima de 35 bloques de
        // montana, y picos nevados por encima de 80 en las cordilleras raras
        // (weirdness alta). Los cerros, montes y volcanes conservan el bioma
        // de su clima: un cerro en el bosque es un cerro con bosque.
        {
            const float mont = mountains.GetMountainHeight(x, z, col.climate);
            if (mont > 80.0f && col.climate.weirdness > 0.52f) effective = BIOME_MOUNTAIN_PEAKS;
            else if (mont > 35.0f) effective = BIOME_MOUNTAINS;
        }

        // (El fondo de un rio que corre por encima del mar puede bajar de la
        // cota 62 sin ser mar: su agua llega a la lamina del rio.)
        col.isOcean = (col.surfaceHeight < SEA_LEVEL) && !(col.riverLevel > SEA_LEVEL);

        // ETAPA 6: la playa se decide GEOMETRICAMENTE, no por clima.
        // Solo se evalua si el bioma base no es ya oceano profundo ni montana:
        // esto refuerza que nunca se corte una montana con arena.
        col.isBeach = false;
        if (effective != BIOME_MOUNTAINS &&
            effective != BIOME_MOUNTAIN_PEAKS &&
            effective != BIOME_OCEAN_DEEP) {

            // En la costa rocosa no hay playa: hay una franja de roca.
            if (col.coast < ROCKY_COAST) {
                col.rockyShore = !col.isRiverBed && col.surfaceHeight >= SEA_LEVEL - 3 && col.surfaceHeight <= SEA_LEVEL + 3;
            } else if (beaches.IsBeach(x, z, SEA_LEVEL, col.surfaceHeight, col.slope)) {
                effective = BIOME_BEACH;
                col.isBeach = true;
            }
        }

        // Coherencia: si el terreno quedo bajo el agua pero el bioma es
        // terrestre, se reclasifica como oceano. Evita "bosques sumergidos".
        if (col.isOcean && !col.isBeach && !IsOceanBiome(effective)) {
            const int depth = SEA_LEVEL - col.surfaceHeight;
            effective = (depth > 14) ? BIOME_OCEAN_DEEP : BIOME_OCEAN;
        }

        col.biome = effective;
        return col;
    }
};

} // namespace TerrainGen

#endif // TERRAIN_GENERATOR_H
