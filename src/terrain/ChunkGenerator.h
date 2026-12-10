#ifndef CHUNK_GENERATOR_H
#define CHUNK_GENERATOR_H

#include "TerrainGenerator.h"
#include "CaveGenerator.h"
#include "BiomeTypes.h"
#include "../BloqueCompuesto.h"   // Agua::conOrilla / conCorriente
#include <cmath>                  // fabsf

// ============================================================================
// CHUNK GENERATOR - ETAPA 11 (Optimizacion) + ETAPA 12 (Determinismo)
// ============================================================================
// RESPONSABILIDAD UNICA: convertir datos de terreno en VOXELES concretos
// dentro de un buffer de chunk.
//
// ----------------------------------------------------------------------------
// SEGURIDAD DE MEMORIA
// ----------------------------------------------------------------------------
// La version anterior de este sistema tenia un desbordamiento grave:
// GenerateColumn declaraba `int chunkBlocks[][256][16]` mientras que el
// buffer real del motor es `BlockType[16][128][16]`. El generador escribia
// hasta y=255 con un stride de 256, desbordando ~900 KB fuera del array y
// corrompiendo el resto del struct Chunk.
//
// Aqui se elimina esa clase de bug por construccion:
//   - La altura del mundo es un parametro (worldHeight), no una constante
//     duplicada en dos sitios.
//   - Se escribe a traves de un CALLBACK/interfaz de escritura tipada, de
//     modo que el generador NUNCA toca la memoria del chunk directamente ni
//     necesita conocer su layout.
//   - Todos los bucles verticales estan acotados por worldHeight.
//
// ----------------------------------------------------------------------------
// DETERMINISMO Y THREADING (ETAPAS 11 y 12)
// ----------------------------------------------------------------------------
// Todos los metodos son const y solo dependen de (seed, coordenadas de
// mundo). No hay estado mutable compartido, no hay RNG con estado, no hay
// dependencia del orden de generacion. Esto significa que:
//   - Se puede generar cualquier numero de chunks en paralelo sin locks.
//   - La misma seed produce siempre el mismo mundo.
//   - Un chunk generado ahora es identico al mismo chunk generado despues.
// ============================================================================

namespace TerrainGen {

// ----------------------------------------------------------------------------
// INTERFAZ DE ESCRITURA DE VOXELES
// ----------------------------------------------------------------------------
// Desacopla el generador del layout de memoria del motor. El motor
// implementa este interfaz sobre su propia estructura de chunk (array plano,
// subchunks paletizados, etc.) sin que el generador tenga que saberlo.
//
// Es un template para que la llamada se inline por completo: no hay coste de
// llamada virtual por voxel.
// ----------------------------------------------------------------------------

// Ejemplo de writer sobre un array 3D crudo [X][Y][Z].
// El motor puede usar este o proveer el suyo.
template <typename BlockT, int SX, int SY, int SZ>
struct ArrayChunkWriter {
    BlockT (*blocks)[SY][SZ];

    explicit ArrayChunkWriter(BlockT (*b)[SY][SZ]) : blocks(b) {}

    inline void Set(int lx, int y, int lz, Blocks::Id block) {
        // Guardas defensivas: nunca escribir fuera de rango.
        if (lx < 0 || lx >= SX) return;
        if (y  < 0 || y  >= SY) return;
        if (lz < 0 || lz >= SZ) return;
        blocks[lx][y][lz] = (BlockT)block;
    }

    static constexpr int Height() { return SY; }
};


class ChunkGenerator {
private:
    int seed;
    TerrainGenerator terrain;
    CaveGenerator    caves;

    int seedBedrock() const { return seed + 3327739; }
    int seedSurface() const { return seed + 3441495; }

public:
    static constexpr int SEA_LEVEL = TerrainGenerator::SEA_LEVEL;

    explicit ChunkGenerator(int s)
        : seed(s), terrain(s), caves(s) {}

    const TerrainGenerator& Terrain() const { return terrain; }
    const CaveGenerator&    Caves()   const { return caves;   }

    // ========================================================================
    // ⭐ LO QUE LAS CUEVAS CLASICAS NECESITAN SABER DE LA COLUMNA
    // ========================================================================
    // TIERRA SECA = donde un gusano o un barranco puede atravesar la
    // superficie y dejar una boca abierta. Se excluye todo lo que tiene agua
    // encima o al lado:
    //   - mar y playa (el agua del mar entraria por la boca),
    //   - cauce, lago y orilla de rio (riverStrength > 0),
    //   - costa rocosa,
    //   - y lo que este a menos de 3 bloques sobre el mar.
    // Ademas, la boca solo se abre POR ENCIMA del nivel del mar (ver
    // CuevasClasicas::TallarColumna), asi que ni con un mar al lado puede
    // colarse agua.
    //
    // Es static y publica para que los tests usen EXACTAMENTE la misma regla
    // que el generador (tests/test_cuevas_clasicas.cpp).
    static CuevasClasicas::Columna InfoCuevasClasicas(const ColumnData& col,
                                                      int surfaceY) {
        CuevasClasicas::Columna c;
        c.surfaceY  = surfaceY;
        c.nivelMar  = SEA_LEVEL;
        c.caveMinY  = CaveGenerator::CAVE_MIN_Y;
        c.margen    = CaveGenerator::SURFACE_MARGIN;
        c.losaLecho = CaveGenerator::LOSA_LECHO;
        c.esLecho   = col.isRiverBed;
        c.cercaAgua = col.riverStrength > 0.0f || col.lakeLevel >= 0;
        c.sueloSeco = !col.isOcean && !col.isBeach && !col.isRiverBed &&
                      !col.rockyShore && col.lakeLevel < 0 &&
                      col.riverStrength <= 0.0f &&
                      surfaceY >= SEA_LEVEL + 3;
        return c;
    }

    // ========================================================================
    // GENERAR UNA COLUMNA
    // ========================================================================
    // writer      : destino de escritura (ver ArrayChunkWriter)
    // worldX/Z    : coordenadas de MUNDO (garantiza continuidad entre chunks)
    // lx, lz      : coordenadas LOCALES dentro del chunk
    // worldHeight : altura del mundo en bloques (NO hardcodeada)
    //
    // Devuelve los datos de la columna, que el motor puede usar para la
    // fase de decoracion (arboles, etc.).
    template <typename Writer>
    ColumnData GenerateColumn(Writer& writer,
                              int worldX, int worldZ,
                              int lx, int lz,
                              int worldHeight) const {

        const ColumnData col = terrain.GetColumnData((float)worldX, (float)worldZ);
        const BiomeDefinition& def = GetBiome(col.biome);

        // Altura de superficie acotada al mundo. Esta es la guarda que
        // impide cualquier escritura fuera de rango.
        int surfaceY = col.surfaceHeight;
        if (surfaceY < 1) surfaceY = 1;
        if (surfaceY > worldHeight - 1) surfaceY = worldHeight - 1;

        // --------------------------------------------------------------------
        // 1. BEDROCK (base indestructible, con superficie irregular)
        // --------------------------------------------------------------------
        // Altura variable 1-4 para que no sea una losa plana perfecta.
        const float bedrockNoise = Noise::valueAt2D(seedBedrock(), worldX, worldZ);
        const int bedrockTop = 1 + (int)(bedrockNoise * 3.0f);

        writer.Set(lx, 0, lz, Blocks::BEDROCK);
        for (int y = 1; y <= bedrockTop && y < worldHeight; ++y) {
            writer.Set(lx, y, lz, Blocks::BEDROCK);
        }

        // --------------------------------------------------------------------
        // 2. PIEDRA hasta la superficie
        // --------------------------------------------------------------------
        const int subsurfaceStart = surfaceY - def.subsurfaceDepth;

        // ====================================================================
        // ⭐ CUEVAS CLASICAS: el perfil de la columna, de una vez
        // ====================================================================
        // PEDIDO: "cuevas como las de minecraft en versiones viejas, con
        // entradas abiertas" + "grietas gigantes mas realistas y con erosion".
        // Los gusanos y barrancos (CuevasClasicas.h) se tallan por COLUMNA, no
        // por voxel: una sola pasada sobre los nodos cercanos rellena que cota
        // es tunel, barranco o canchal de grava. Donde se puede abrir boca lo
        // decide InfoCuevasClasicas (arriba).
        const CuevasClasicas::Columna infoClasica = InfoCuevasClasicas(col, surfaceY);
        CuevasClasicas::Perfil perfilClasico;
        caves.Clasicas().TallarColumna(worldX, worldZ, infoClasica, perfilClasico);

        // Celda de abajo ya hueca: la grava del canchal no se pone sobre un
        // hueco (quedaria colgando); ahi se deja aire.
        bool huecoDebajo = false;

        for (int y = bedrockTop + 1; y <= surfaceY && y < worldHeight; ++y) {
            const uint8_t clasica = perfilClasico.en(y);
            if (clasica == CuevasClasicas::GRAVA && !huecoDebajo) {
                writer.Set(lx, y, lz, Blocks::GRAVEL);
                huecoDebajo = false;
                continue;
            }
            const bool hueco = clasica != CuevasClasicas::NADA ||
                               caves.IsCave((float)worldX, y, (float)worldZ, surfaceY,
                                            col.isRiverBed);
            huecoDebajo = hueco;
            // --- ETAPA 9: CUEVAS ---
            // Se consultan ANTES de colocar el bloque: si hay cueva, se deja
            // aire.
            //
            // ⭐ SIN LAGOS DE LAVA.
            //
            // Antes el fondo del mundo (y <= LAVA_LEVEL) se inundaba de lava.
            // Se retiro a peticion de diseño: la lava dejaba el fondo de las
            // cuevas intransitable y convertia el descenso en una carrera de
            // obstaculos en vez de una exploracion.
            //
            // ⚠️ LO QUE **NO** SE HA TOCADO, Y ES DELIBERADO:
            //   - El bloque BLOCK_LAVA sigue existiendo en el enum.
            //   - Su simulacion (updateLavaFlow) sigue viva.
            //   - Los mundos ya guardados conservan la lava que tuvieran.
            // Asi el cambio es REVERSIBLE: si algun dia se quiere lava en el
            // fondo, se vuelve a poner aqui y todo lo demas sigue en su sitio.
            // Lo unico que desaparece es la lava GENERADA de cero.
            // ⭐ `col.isRiverBed` viaja hasta el generador de cuevas para que
            // no vacie la losa de roca que sostiene el agua del cauce (ver
            // CaveGenerator::LOSA_LECHO). Mas abajo de esa losa la cueva sigue
            // permitida: se puede pasar por debajo de un rio.
            //
            // ⭐ `hueco` (arriba) junta la red de ruido (IsCave) con los
            // gusanos y barrancos clasicos: los dos se inundan con las mismas
            // reglas (mar encima o lago subterraneo).
            if (hueco) {
                // ============================================================
                // ⭐ CUEVA BAJO EL MAR: SE INUNDA
                // ============================================================
                // Una cueva excavada bajo el lecho marino esta por debajo del
                // nivel freatico, asi que en la realidad esta ANEGADA. Antes
                // quedaba con aire, y el resultado era una burbuja seca bajo
                // el oceano: se picaba el fondo del mar y aparecia una caverna
                // vacia con el agua flotando por encima sin caer.
                //
                // LA CONDICION ES `col.isOcean`, NO `y < SEA_LEVEL`.
                //
                // Son cosas muy distintas y la diferencia es el mundo entero:
                //   - `col.isOcean` -> esta columna tiene mar encima. Es lo
                //     que se pidio: "siempre que hay una cueva bajo el mar".
                //   - `y < SEA_LEVEL` -> cualquier cueva por debajo de la cota
                //     62, incluidas las de tierra firme y las de montana. Las
                //     cuevas de este motor bajan hasta y=8, asi que eso
                //     inundaria CASI TODO el subsuelo del mundo y acabaria con
                //     la exploracion en seco.
                //
                // Se usa Blocks::WATER (celda llena) y no una celda con nivel:
                // es agua de mar en reposo, igual que la del oceano de arriba,
                // y asi la simulacion de fluidos la trata como fuente estable
                // en vez de intentar repartirla.
                //
                // ⚠️ El agua NO cruza a las columnas vecinas de tierra: cada
                // columna decide por si misma, asi que la pared de roca que
                // separa una cueva submarina de una terrestre sigue seca por
                // el otro lado. Si el jugador la pica, el flujo normal se
                // encarga -- que es justo lo que deberia pasar.
                // ⭐ Y SI NO HAY MAR ENCIMA, TODAVIA PUEDE HABER LAGO.
                //
                // El agua subterranea de la zona (ver NivelLagoEn) anega las
                // partes hondas de los pisos inferiores. Es lo que convierte
                // el subsuelo en un karst de verdad en vez de un laberinto
                // seco -- y da al descenso un final que merece la pena.
                //
                // El ORDEN importa: el mar manda sobre el lago. Bajo el oceano
                // la cueva esta anegada entera hasta arriba, no solo hasta la
                // cota del lago.
                const bool anegada =
                    col.isOcean ||
                    caves.HayLagoSubterraneo((float)worldX, y, (float)worldZ);

                writer.Set(lx, y, lz, anegada ? Blocks::WATER : Blocks::AIR);
                continue;
            }

            Blocks::Id block;

            if (y < subsurfaceStart) {
                // Roca profunda. Aqui vivian los minerales de veta (carbon,
                // pirita, desecho, hierro, oro, plata y diamante), retirados
                // del juego: el subsuelo es ahora roca limpia.
                block = Blocks::STONE;
            }
            else if (y < surfaceY) {
                // Capa de subsuelo (tierra bajo la hierba, arena bajo la
                // superficie del desierto...).
                block = col.isOcean ? def.underwaterBlock : def.subsurfaceBlock;
            }
            else {
                // --- SUPERFICIE ---
                if (col.rockyShore) {
                    // ---- COSTA ROCOSA: roca viva, con canchales de grava ----
                    const float canto = Noise::valueAt2D(seed + 4177305, worldX, worldZ);
                    block = canto > 0.72f ? Blocks::GRAVEL : Blocks::STONE;
                } else if (col.isRiverBed) {
                    // ---- LECHO DE RIO O DE LAGO ----
                    // ⭐ PEDIDO: "que el agua no necesariamente necesite un
                    // bloque de arena o arcilla o grava para generar el cuerpo
                    // de agua". El lecho era SIEMPRE arena: un rio cruzando un
                    // bosque iba por una zanja de playa. Ahora el fondo es del
                    // material del sitio:
                    //   montana o ladera fuerte .. roca, con grava donde se junta
                    //   desierto, playa ........... arena (es lo que hay)
                    //   lo demas .................. el SUELO del bioma (tierra, casi
                    //       siempre), con bancos de arena y de grava sueltos
                    // La arcilla sigue siendo escasa: vetas en el centro del cauce.
                    const float banco = Noise::fbmSimplex2D(seed + 4177300, (float)worldX * 0.045f, (float)worldZ * 0.045f, 2);
                    const bool montana = col.biome == BIOME_MOUNTAINS || col.biome == BIOME_MOUNTAIN_PEAKS || col.slope > 0.5f;
                    if (montana) {
                        block = banco > 0.10f ? Blocks::GRAVEL : Blocks::STONE;
                    } else if (def.surfaceBlock == Blocks::SAND) {
                        block = Blocks::SAND;
                    } else {
                        block = def.subsurfaceBlock;
                        if (banco > 0.34f) block = Blocks::SAND;
                        else if (banco < -0.38f) block = Blocks::GRAVEL;
                        if (col.riverStrength > 0.80f) {
                            const float clayVein = Noise::valueAt2D(seed + 4177291, worldX, worldZ);
                            if (clayVein > 0.78f) block = Blocks::CLAY;
                        }
                    }
                } else if (col.isBeach && col.climate.temperature < 0.28f) {
                    // Las playas de clima frio son de grava, no de arena.
                    block = Blocks::GRAVEL;
                } else if (col.isOcean) {
                    block = def.underwaterBlock;
                } else {
                    // ⚠️ AQUI HUBO UN ANILLO DE PIEDRA ALREDEDOR DE LAS BOCAS.
                    //
                    // Se retiro a peticion de diseño: se veia como parches de
                    // roca sueltos en mitad del pasto, no como el borde de una
                    // sima. La boca ya se ve sin el -- el agujero es lo que
                    // llama la atencion, no su marco.
                    //
                    // Lo que SI se conserva es que la boca llegue hasta la
                    // superficie sin techo encima, que es lo que de verdad
                    // hacia falta (ver IsCaveEntrance).
                    block = def.surfaceBlock;
                }
            }

            writer.Set(lx, y, lz, block);
        }

        // --------------------------------------------------------------------
        // 3. ENTRADAS A CUEVAS
        // --------------------------------------------------------------------
        // Perforan el techo solido para conectar la red con el exterior.
        //
        // ⭐ EL RANGO LO MANDA LA BOCA, NO EL MARGEN DE LA CUEVA.
        //
        // Antes este bucle recorria solo SURFACE_MARGIN (5) bloques, mientras
        // que IsCaveEntrance estaba escrita para trabajar sobre 22. O sea: se
        // calculaba un embudo de 22 y se perforaban 5. El pozo se quedaba en
        // un mordisco en la superficie que no llegaba a ninguna parte.
        //
        // Ahora los dos hablan del mismo rango, y es la propia funcion la que
        // decide donde para: baja hasta encontrar la galeria (ver
        // ENTRADA_MAX_HONDURA).
        //
        // ⭐ Y aqui igual: una boca no puede abrirse en el fondo de un cauce.
        // Era el 9.78% de las columnas de rio (medido), y cada una dejaba el
        // agua flotando sobre el agujero.
        for (int y = surfaceY;
             y >= surfaceY - CaveGenerator::ENTRADA_MAX_HONDURA; --y) {
            if (y < 1 || y >= worldHeight) continue;
            if (caves.IsCaveEntrance((float)worldX, y, (float)worldZ, surfaceY,
                                     col.isRiverBed)) {
                // ⭐ Y la BOCA tambien se inunda si esta bajo el mar.
                //
                // Sin esto quedaba el caso incoherente: la galeria llena de
                // agua (arriba) y el pozo que baja hasta ella, seco. Una boca
                // submarina es un cenote -- un sumidero anegado--, no un
                // agujero con aire dentro del oceano.
                writer.Set(lx, y, lz, col.isOcean ? Blocks::WATER : Blocks::AIR);
            }
        }

        // --------------------------------------------------------------------
        // 4. AGUA (ETAPA 5)
        // --------------------------------------------------------------------
        // Cota hasta la que llega el agua del rio. Se usa mas abajo para que
        // el bucle de aire NO la sobrescriba.
        int riverWaterTop = -1;
        // Rellena desde la superficie del terreno hasta el nivel del mar.
        // (Un rio con la lamina por encima del mar no es mar aunque su fondo
        // baje de la cota 62: va por la rama del rio, hasta SU cota.)
        if (surfaceY < SEA_LEVEL && !(col.isRiverBed && col.lakeLevel < 0 && col.riverLevel > SEA_LEVEL)) {
            const int waterTop = (SEA_LEVEL < worldHeight - 1) ? SEA_LEVEL : worldHeight - 1;

            // ⭐ LA FRANJA DE ORILLA: DONDE ROMPEN LAS OLAS
            //
            // Es el agua somera pegada a la playa, no todo el mar. Se
            // reconoce porque el fondo esta a uno o dos bloques bajo la
            // superficie del agua: mas hondo que eso ya es mar abierto y ahi
            // el oleaje no llega al fondo.
            //
            // Solo la celda de ARRIBA de esa franja oscila. Las de debajo se
            // quedan llenas: una ola mueve la lamina superficial, no vacia la
            // columna entera hasta la arena.
            const int hondura = waterTop - surfaceY;   // celdas de agua
            const bool esOrilla = (hondura >= 1 && hondura <= 2);

            for (int y = surfaceY + 1; y <= waterTop; ++y) {
                if (esOrilla && y == waterTop) {
                    // La marca viaja dentro del ID, asi que se guarda con el
                    // chunk y no necesita estructura aparte.
                    writer.Set(lx, y, lz, (Blocks::Id)
                        Compuesto::Agua::conOrilla(
                            Compuesto::Agua::nuevo(Compuesto::Agua::LLENA), true));
                } else {
                    writer.Set(lx, y, lz, Blocks::WATER);
                }
            }
        }
        // ---- AGUA DEL RIO (por encima del nivel del mar) ----
        // El cauce se excavo restando altura, asi que hay que rellenarlo.
        // Se rellena hasta la cota original del terreno (antes de excavar),
        // que es lo que hace que el rio siga la pendiente del valle en vez
        // de quedar como una zanja seca.
        else if (col.isRiverBed) {
            // ---- AGUA DEL RIO: HASTA SU COTA ----
            // El rio tiene su lamina (ColumnData::riverLevel, ver
            // TerrainGenerator::ApplyRiver), la misma para las columnas de
            // alrededor: ya no es "tantos bloques sobre el fondo de cada una",
            // que hacia escalones de agua. Un LAGO se llena hasta la suya.
            const int riverTop = col.lakeLevel >= 0 ? col.lakeLevel : col.riverLevel;
            const int top = (riverTop < worldHeight - 1) ? riverTop : worldHeight - 1;

            // ---- LA DIRECCION DE LA CORRIENTE ----
            //
            // No hay un campo "hacia donde va el rio", pero se puede deducir:
            // el agua baja por el cauce, y el cauce es mas profundo donde
            // `riverStrength` es mayor. Muestreando la fuerza a los cuatro
            // lados se sabe hacia donde desciende el valle.
            //
            // Es una aproximacion --el gradiente de la fuerza, no de la
            // altura-- pero da una corriente COHERENTE a lo largo del cauce,
            // que es lo que importa: dos celdas vecinas del mismo rio apuntan
            // al mismo sitio en vez de contradecirse.
            uint16_t dirCorriente = Compuesto::Agua::SIN_CORRIENTE;
            if (col.lakeLevel < 0) {
                // A lo largo del cauce (RiverGenerator::GetFlow), no hacia su centro.
                float gradX = 0.0f, gradZ = 0.0f;
                terrain.Rivers().GetFlow((float)worldX, (float)worldZ, gradX, gradZ);

                if (fabsf(gradX) > fabsf(gradZ)) {
                    dirCorriente = (gradX > 0.0f) ? Compuesto::Agua::HACIA_ESTE
                                                  : Compuesto::Agua::HACIA_OESTE;
                } else if (fabsf(gradZ) > 0.0f) {
                    dirCorriente = (gradZ > 0.0f) ? Compuesto::Agua::HACIA_SUR
                                                  : Compuesto::Agua::HACIA_NORTE;
                }
            }

            for (int y = surfaceY + 1; y <= top; ++y) {
                if (y == top && col.lakeLevel < 0) {
                    // La lamina de arriba: un bloque completo, con corriente.
                    BlockType agua = Compuesto::Agua::nuevo(Compuesto::Agua::LLENA);
                    agua = Compuesto::Agua::conCorriente(agua, dirCorriente);
                    writer.Set(lx, y, lz, (Blocks::Id)agua);
                } else {
                    // Debajo, agua llena: es el cuerpo del cauce.
                    writer.Set(lx, y, lz, Blocks::WATER);
                }
            }
            riverWaterTop = top;   // el bucle de aire debe empezar por encima
        }

        // --------------------------------------------------------------------
        // 5. AIRE por encima
        // --------------------------------------------------------------------
        // BUG CORREGIDO: cuando el rio esta POR ENCIMA del nivel del mar,
        // airStart valia surfaceY+1, que es justo donde se acababa de
        // escribir el agua del cauce. El bucle la borraba entera y el rio
        // aparecia SECO. Ahora el aire empieza por encima del agua.
        int airStart = (surfaceY > SEA_LEVEL) ? surfaceY + 1 : SEA_LEVEL + 1;
        if (riverWaterTop >= 0 && airStart <= riverWaterTop) {
            airStart = riverWaterTop + 1;
        }
        for (int y = airStart; y < worldHeight; ++y) {
            writer.Set(lx, y, lz, Blocks::AIR);
        }

        // --------------------------------------------------------------------
        // 6. NIEVE en picos
        // --------------------------------------------------------------------
        // (Si un gusano o un barranco abrio la superficie, no se tapa la boca
        // con nieve.)
        if (def.isSnowy && !col.isOcean && surfaceY + 1 < worldHeight &&
            perfilClasico.en(surfaceY) == CuevasClasicas::NADA) {
            // Linea de nieve difusa: no todos los picos se cubren a la misma
            // altura exacta.
            const float snowNoise = Noise::fbmSimplex2D(seedSurface(),
                                                        (float)worldX * 0.01f,
                                                        (float)worldZ * 0.01f, 2);
            const float snowLine = 96.0f + snowNoise * 8.0f;
            if ((float)surfaceY > snowLine) {
                writer.Set(lx, surfaceY, lz, Blocks::SNOW);
            }
        }

        return col;
    }
};

} // namespace TerrainGen

#endif // CHUNK_GENERATOR_H
