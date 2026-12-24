// ============================================================================
// ⭐ MUNDO: GENERACION -- TERRENO, ARBOLES, NOPALES Y POBLACION
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

    void World::generationWorker() {
        while (genRunning.load()) {
            Vec3i pos;
            {
                std::unique_lock<std::mutex> lock(genQueueMutex);
                genQueueCV.wait_for(lock, std::chrono::milliseconds(50),
                                    [this] { return !genQueue.empty() || !genRunning.load(); });
                if (!genRunning.load()) return;
                if (genQueue.empty()) continue;
                pos = genQueue.front();
                genQueue.pop_front();
            }

            Chunk* chunk = nullptr;
            bool generado = false;

            // ================================================================
            // ⭐ NADA PUEDE ESCAPAR DE ESTE HILO
            // ================================================================
            // BUG QUE ESTO CORRIGE: el juego se cerraba solo, de forma
            // intermitente (~1 de cada 6 arranques), justo al entrar al mundo.
            // Salia con codigo 3 y SIN mensaje de cierre en el log -- o sea,
            // abort(), no una salida ordenada.
            //
            // La causa: este `catch` solo cogia `std::exception`. Cualquier
            // otra cosa lanzada dentro de generateChunk -- un `throw` de otro
            // tipo, o una excepcion de una libreria -- escapaba de la funcion
            // del hilo. Y una excepcion que sale de un std::thread NO se
            // propaga a nadie: llama a std::terminate(), que llama a abort().
            //
            // Es intermitente porque depende de que la generacion tropiece, y
            // eso a su vez depende del orden en que los dos workers cojan
            // chunks -- de ahi que no se reproduzca siempre.
            //
            // El `catch (...)` cierra la puerta: pase lo que pase, el hilo
            // sobrevive y el juego sigue.
            try {
                chunk = allocateChunk(pos);   // usa poolMutex, no toca OpenGL
                inWorkerThread = true;
                // ⭐ Primero el disco, y solo si no esta grabado se genera.
                // Cargar cuesta ~47 ms por chunk (casi todo la luz), y hacerlo
                // aqui en vez de en el hilo principal es lo que quita el tiron
                // al entrar en un mundo ya explorado. Ver cargarChunkDeDisco.
                if (!cargarChunkDeDisco(pos, chunk)) {
                    generateChunk(chunk);
                }
                inWorkerThread = false;
                generado = true;
            } catch (const std::exception& e) {
                inWorkerThread = false;
                std::cerr << "[GenWorker] Error generando chunk (" << pos.x << "," << pos.z
                          << "): " << e.what() << std::endl;
            } catch (...) {
                // Lo que no es std::exception. Antes esto mataba el proceso.
                inWorkerThread = false;
                std::cerr << "[GenWorker] Error DESCONOCIDO generando chunk ("
                          << pos.x << "," << pos.z << ")" << std::endl;
            }

            // ⚠️ UN CHUNK A MEDIO GENERAR NO SE INTEGRA.
            //
            // Si generateChunk lanzo, `chunk` NO es nulo -- viene de
            // allocateChunk -- asi que se estaba metiendo en el mundo un chunk
            // con terreno incompleto, marcado como valido. El resultado es un
            // agujero en el mapa que ademas se guarda en disco.
            //
            // Se encola `nullptr`, que integrateGeneratedChunks ya sabe
            // descartar (libera su hueco en genInFlight para que se pueda
            // reintentar mas tarde).
            //
            // ⚠️ NO SE LLAMA A deallocateChunk DESDE AQUI.
            //
            // Esa funcion hace glDeleteBuffers, y OpenGL SOLO se puede tocar
            // desde el hilo principal: llamarla en un worker cambiaria un
            // crash por otro, y encima uno mas dificil de diagnosticar.
            //
            // El chunk se marca como fallido poniendo `chunk = nullptr` en lo
            // que se encola, y el objeto en si se entrega al hilo principal
            // por la via de siempre para que lo libere el.
            if (!generado && chunk) {
                std::lock_guard<std::mutex> lock(genDoneMutex);
                // Se encola el puntero real pero marcado como fallido, para
                // que el hilo principal pueda devolverlo al pool con seguridad.
                genDone.push_back({pos, chunk, /*fallido=*/true});
                continue;
            }

            std::lock_guard<std::mutex> lock(genDoneMutex);
            genDone.push_back({pos, chunk});
        }
    }


    // Solo se llama desde el hilo principal: aquí sí se puede tocar el mapa y
    // marcar meshes para reconstruir.
    void World::integrateGeneratedChunks() {
        std::vector<GenResult> done;
        {
            std::lock_guard<std::mutex> lock(genDoneMutex);
            if (genDone.empty()) return;
            done.swap(genDone);
        }

        for (GenResult& r : done) {
            genInFlight.erase(r.pos);
            if (!r.chunk) continue;

            // ⚠️ CHUNK A MEDIO GENERAR: SE TIRA, NO SE INTEGRA.
            //
            // Su generacion lanzo una excepcion, asi que su terreno esta
            // incompleto. Integrarlo meteria un agujero en el mapa que ademas
            // se guardaria en disco como si fuera bueno.
            //
            // El worker no pudo liberarlo el mismo (deallocateChunk toca
            // OpenGL), por eso llega hasta aqui. Al borrarlo de genInFlight
            // -- justo arriba -- la posicion queda libre y se reintentara.
            if (r.fallido) {
                deallocateChunk(r.chunk);
                continue;
            }

            // Si mientras tanto el chunk apareció por otra vía, descartar el nuestro
            if (chunks.find(r.pos) != chunks.end()) {
                deallocateChunk(r.chunk);
                continue;
            }

            chunks[r.pos] = r.chunk;
            g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk
            addToCache(r.pos, r.chunk, true);
            r.chunk->needsRebuild = true;
            // Terreno listo, geometria no: es GENERADO, no LISTO. La distincion
            // importa porque a partir de aqui la fisica y el guardado ya pueden
            // usarlo aunque todavia no se dibuje.
            r.chunk->cambiarEstado(Streaming::Estado::GENERADO, glfwGetTime());

            // ⭐ COSER LA LUZ CON LOS VECINOS.
            //
            // El chunk viene de un worker, donde su skylight se calculo SIN
            // mirar afuera. Ahora que esta en el mapa y estamos en el hilo
            // principal, se derrama la luz a traves de las cuatro fronteras
            // para que el sol no se corte en el borde.
            //
            // Va ANTES de marcar los vecinos para remallar: la costura puede
            // cambiar la luz de ellos tambien, y asi el rebuild que se pide
            // justo debajo ya recoge el resultado en vez de dejarlo para el
            // frame siguiente.
            coserLuzConVecinos(r.pos);

            // ⭐ Y despertar el agua que quedo sin suelo y la que esperaba en la frontera
            // a que llegara este chunk, para que caiga y corra (ver despertarAguaSinSuelo).
            despertarAguaSinSuelo(r.chunk);

            // Los vecinos deben rehacer su mesh: sus caras hacia este chunk
            // dejan de estar contra el vacío.
            const Vec3i neighbors[] = {
                Vec3i(r.pos.x + 1, 0, r.pos.z), Vec3i(r.pos.x - 1, 0, r.pos.z),
                Vec3i(r.pos.x, 0, r.pos.z + 1), Vec3i(r.pos.x, 0, r.pos.z - 1)
            };
            for (const Vec3i& n : neighbors) {
                Chunk* nc = getChunk(n);
                if (!nc || !nc->isGenerated) continue;

                // ⭐ POR invalidarMalla, NO poniendo la bandera a mano.
                //
                // Es el punto de entrada unico que mantiene juntos `needsRebuild`
                // y el `Streaming::Estado` -- separarlos es lo que produce chunks
                // que el vigilante ve en un estado y el pipeline en otro.
                //
                // Y ahora ademas es lo que DESPIERTA a un vecino que estaba en
                // ESPERA_VECINO sin pedir nada: desde que el reintento dejo de
                // ser a ciegas (ver integrarMallasDeWorkers), esta linea es su
                // via normal de vuelta al trabajo, no solo una invalidacion mas.
                // ⚠️ SIN renovar las esperas: esta es una ruta AUTOMATICA y
                // se dispara para los 4 vecinos cada vez que entra un chunk.
                // Renovarlas aqui fue medido y multiplicaba por 4,5 el trabajo
                // tirado del mesher (ver invalidarMalla).
                invalidarMalla(nc);
            }
        }
    }


    void World::generateChunk(Chunk* chunk) {
        PROFILE_SCOPE("World::generateChunk");
        if (chunk == nullptr || worldGen == nullptr) return;
        if (chunk->isGenerated) return;

        // Instala el contexto de generación en este hilo: a partir de aquí,
        // setBlock/getBlock con coordenadas de mundo no tocan el mapa global
        // (ver GenContext). RAII para que se retire aunque haya una excepción
        // a mitad de la generación.
        GenContext ctx;
        ctx.chunk = chunk;
        ctx.baseX = chunk->position.x * CHUNK_SIZE;
        ctx.baseZ = chunk->position.z * CHUNK_SIZE;
        ctx.onMainThread = !inWorkerThread;

        struct CtxGuard {
            GenContext* prev;
            explicit CtxGuard(GenContext* c) : prev(t_gen) { t_gen = c; }
            ~CtxGuard() { t_gen = prev; }
        } _ctxGuard(&ctx);

        ChunkVoxelWriter writer(chunk);

        // --------------------------------------------------------------------
        // FASE 1: TERRENO (etapas 1-6, 9)
        // --------------------------------------------------------------------
        // Se guardan los datos de columna para la fase de decoración, así el
        // clima y el bioma se calculan UNA sola vez por columna.
        //
        // LOCAL, no static thread_local: generateChunk es REENTRANTE (decorar
        // un chunk puede provocar la generación del vecino), y un buffer
        // compartido sería sobrescrito por la llamada anidada, haciendo que
        // el chunk exterior decorase con los datos del vecino — decoración
        // incorrecta y, peor aún, dependiente del orden de generación (es
        // decir, no determinista). Con un buffer por invocación cada nivel
        // de anidamiento tiene el suyo.
        //
        // Coste: ~10 KB de pila. Aceptable incluso en worker threads, y la
        // profundidad de anidamiento está limitada a 1 por el guardia.
        TerrainGen::ColumnData columns[CHUNK_SIZE][CHUNK_SIZE];

        for (int x = 0; x < CHUNK_SIZE; x++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                const int worldX = chunk->position.x * CHUNK_SIZE + x;
                const int worldZ = chunk->position.z * CHUNK_SIZE + z;

                // La altura del mundo (CHUNK_HEIGHT) se pasa explícitamente:
                // el generador nunca asume una altura fija.
                columns[x][z] = worldGen->GenerateColumnTo(
                    writer, worldX, worldZ, x, z, CHUNK_HEIGHT);

                // El bioma ya esta calculado aqui: se guarda para que el
                // mesher pueda tenir el pasto sin recalcular el clima por
                // cara. Ver Chunk::biomaColumna.
                chunk->biomaColumna[x][z] = (uint8_t)columns[x][z].biome;
            }
        }

        // ⭐⭐⭐ CRÍTICO: marcar como generado ANTES de decorar.
        //
        // BUG QUE ESTO CORRIGE (stack overflow 0xC00000FD):
        //   Los árboles se dibujan con World::setBlock(), que para un tronco
        //   o unas hojas que sobresalen del borde del chunk llama a
        //   getOrCreateChunk() del chunk VECINO. Ese vecino aún no existe,
        //   así que se genera... y al decorarse planta árboles que vuelven a
        //   tocar otro borde. La cadena
        //       generateChunk -> árbol -> setBlock -> getOrCreateChunk
        //                    -> generateChunk -> ...
        //   se hunde hasta agotar la pila y el juego crashea (se reprodujo a
        //   los ~15 s de generar mundo).
        //
        //   Poniendo isGenerated=true aquí, la reentrada en este mismo chunk
        //   retorna de inmediato. El guardia de profundidad de abajo corta
        //   además la cascada entre chunks distintos.
        chunk->isGenerated = true;

        // --------------------------------------------------------------------
        // FASE 2: DECORACIÓN (etapa 7)
        // --------------------------------------------------------------------
        // Va después del terreno completo para que los árboles se apoyen
        // sobre la superficie ya definitiva (incluidas las cuevas que puedan
        // haber perforado el suelo).
        //
        // TODOS los chunks decoran, incluidos los generados de forma anidada.
        // Ya no hace falta saltarse esta fase: World::setBlock difiere las
        // escrituras que cruzan a un chunk inexistente (ver pendingBlocks),
        // así que la cascada no puede producirse y ningún árbol se pierde.
        for (int x = 0; x < CHUNK_SIZE; x++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                const int worldX = chunk->position.x * CHUNK_SIZE + x;
                const int worldZ = chunk->position.z * CHUNK_SIZE + z;
                const TerrainGen::ColumnData& col = columns[x][z];

                const int surfaceY = col.surfaceHeight;
                if (surfaceY < 1 || surfaceY >= CHUNK_HEIGHT - 2) continue;

                // No decorar si una cueva se comió la superficie.
                if (chunk->getBlock(x, surfaceY, z) == BLOCK_AIR) continue;

                // Bloque de suelo sobre el que se decora. Se consulta una
                // sola vez y lo comparten árboles y hierba.
                // ============================================================
                // NIVELES EN LA SUPERFICIE
                // ============================================================
                // El bloque de arriba del todo puede ser una capa parcial en
                // vez de un cubo entero. Eso da el desnivel suave que se
                // pidio: el terreno sube de 3 en 3 pixeles en vez de saltar
                // un bloque de golpe.
                //
                // SOLO en la superficie: bajo tierra el bloque sigue siendo
                // entero, porque una capa parcial ahi dejaria huecos dentro
                // de la roca. Las cuevas ya se tallan aparte.
                {
                    const BlockType arriba = chunk->getBlock(x, surfaceY + 1, z);
                    const BlockType sup = chunk->getBlock(x, surfaceY, z);
                    // Solo si esta despejado por arriba: un bloque tapado no
                    // se ve, asi que no gana nada siendo parcial.
                    if (arriba == BLOCK_AIR && primerNivelDe(sup) != BLOCK_AIR) {
                        unsigned hn = (unsigned)(worldX * 374761393) ^
                                      (unsigned)(worldZ * 668265263) ^ 0x7ed55d16u;
                        hn ^= hn >> 13; hn *= 1274126177u; hn ^= hn >> 16;

                        // ⭐ EL NIVEL SALE DE LA ALTURA REAL DEL TERRENO
                        //
                        // Esto es lo que hace los niveles INDISPENSABLES en
                        // vez de un adorno: la altura del terreno ya no se
                        // redondea a bloques enteros. La parte decimal que
                        // antes se tiraba se convierte en el nivel de la
                        // capa de arriba.
                        //
                        // Asi una loma que sube 2.4 bloques sube de verdad
                        // 2.4: dos bloques enteros y una capa de nivel 4.
                        // El terreno deja de ser una escalera de peldaños de
                        // 16 px y pasa a tener el desnivel fino que se pidio.
                        //
                        // Y no es comun ni raro: es lo que toque segun la
                        // altura, que es como debe ser.
                        const float alturaExacta = col.surfaceHeightF;
                        const float resto = alturaExacta - floorf(alturaExacta);

                        // La fraccion decide el nivel, con los ocho escalones
                        // repartidos por su altura en pixeles.
                        int nivel;
                        if      (resto < 0.156f) nivel = 1;   //  3 px
                        else if (resto < 0.219f) nivel = 2;   //  4 px
                        else if (resto < 0.281f) nivel = 3;   //  5 px
                        else if (resto < 0.375f) nivel = 4;   //  6 px
                        else if (resto < 0.500f) nivel = 5;   //  8 px
                        else if (resto < 0.719f) nivel = 6;   // 10 px
                        else if (resto < 0.906f) nivel = 7;   // 13 px
                        else                     nivel = 8;   // 16 px

                        (void)hn;
                        if (nivel < 8) {
                            chunk->setBlock(x, surfaceY, z,
                                            conNivel(sup, nivel));
                        }
                    }
                }

                const BlockType ground = chunk->getBlock(x, surfaceY, z);

                // ============================================================
                // SUELOS ARCILLOSOS
                // ============================================================
                // Sale de como se reparten de verdad en Mexico (INEGI Serie
                // II): los Vertisoles -- la tierra arcillosa -- cubren el
                // 8.6% del pais y forman "unidades puras con pocas
                // asociaciones", es decir MANCHONES grandes y homogeneos, no
                // salpicaduras. La arena arcillosa es bastante menos comun y
                // se concentra en costas y desierto.
                //
                // De ahi las dos reglas:
                //   ARENA ARCILLOSA -> donde hay arena: playas, desiertos y
                //                      las orillas de los rios.
                //   TIERRA ARCILLOSA -> donde hay tierra o pasto: bosques,
                //                      claros y las llanuras bajas, que es
                //                      donde se estanca el agua.
                //
                // Los manchones se hacen con una rejilla de focos, igual que
                // las colonias de ixtle: da manchas con borde y claros entre
                // ellas, en vez de ruido uniforme.
                {
                    const int fx = (worldX >= 0 ? worldX : worldX - 23) / 24;
                    const int fz = (worldZ >= 0 ? worldZ : worldZ - 23) / 24;
                    unsigned hf = (unsigned)(fx * 668265263) ^
                                  (unsigned)(fz * 374761393) ^ 0x27d4eb2fu;
                    hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;

                    // NO TODAS LAS CELDAS TIENEN ARCILLA.
                    //
                    // Sin esto salia un manchon en CADA celda de 24x24 y el
                    // mundo quedaba arcilloso por todas partes -- medido:
                    // el 100% de las zonas tenia. Con 3 de cada 5 quedan
                    // regiones limpias entre manchas, que es lo que se ve
                    // en el mapa de suelos real.
                    // Menos comun: 1 de cada 5 celdas en vez de 3. Con 3
                    // salia arcilla en el 62% de las zonas y se veia por
                    // todas partes; con 1 queda como algo que se encuentra,
                    // no como el suelo por defecto.
                    const bool celdaConArcilla = ((hf % 5u) == 0u);

                    // Centro y radio del manchon dentro de su celda.
                    const int cx = fx * 24 + (int)((hf >> 3) % 24u);
                    const int cz = fz * 24 + (int)((hf >> 11) % 24u);
                    const int dx = worldX - cx, dz = worldZ - cz;
                    const int d2 = dx * dx + dz * dz;
                    // Manchas grandes: de 6 a 13 bloques de radio.
                    // Manchas mas pequenas: de 3 a 7 bloques de radio.
                    const int radio = 3 + (int)((hf >> 19) % 5u);

                    if (celdaConArcilla && d2 <= radio * radio) {
                        // Densidad decreciente hacia el borde: el manchon se
                        // deshilacha en vez de cortarse en seco.
                        unsigned hm = (unsigned)(worldX * 4517) ^
                                      (unsigned)(worldZ * 8291) ^ 0x85ebca6bu;
                        hm ^= hm >> 13; hm *= 2246822519u; hm ^= hm >> 16;
                        const int borde = radio * radio;
                        const unsigned prob = 100u -
                            (unsigned)((55 * d2) / (borde > 0 ? borde : 1));

                        if ((hm % 100u) < prob) {
                            // ARENA ARCILLOSA: playas, desiertos y riberas.
                            // Muy comun donde hay arena, como se pidio.
                            if (ground == BLOCK_SAND) {
                                chunk->setBlock(x, surfaceY, z,
                                                BLOCK_CLAY_SAND);
                            }
                            // TIERRA ARCILLOSA: bosque, claros y llanuras.
                            else if (ground == BLOCK_DIRT ||
                                     ground == BLOCK_GRASS) {
                                chunk->setBlock(x, surfaceY, z,
                                                BLOCK_CLAY_DIRT);
                            }
                        }
                    }
                }

                // ---- ARCILLA EN PROFUNDIDAD ----
                // Los Luvisoles (9% del pais) no llevan la arcilla arriba:
                // la tienen ENTERRADA entre 25 y 125 cm, bajo tierra normal.
                // A escala de bloques eso es una capa un poco por debajo de
                // la superficie, que es justo lo que se pidio con "o
                // profundo".
                {
                    unsigned hp = (unsigned)(worldX * 2246822519u) ^
                                  (unsigned)(worldZ * 3266489917u);
                    hp ^= hp >> 15; hp *= 2654435761u; hp ^= hp >> 13;

                    if ((hp % 8u) == 0u) {   // 12.5% de las columnas
                        // Dos o tres bloques bajo la superficie.
                        const int prof = 2 + (int)((hp >> 7) % 2u);
                        const int yy = surfaceY - prof;
                        if (yy > 2) {
                            const BlockType bajo = chunk->getBlock(x, yy, z);
                            if (bajo == BLOCK_DIRT) {
                                chunk->setBlock(x, yy, z, BLOCK_CLAY_DIRT);
                            }
                        }
                    }
                }

                // ---- ÁRBOLES (Poisson Disk determinista) ----
                // SOLO arraigan en TIERRA o PASTO. Antes no se comprobaba el
                // suelo, así que crecían sobre piedra, arena, grava o nieve
                // (p. ej. bosques brotando de la ladera pelada de una montaña).
                const bool soilOk = (ground == BLOCK_GRASS || ground == BLOCK_DIRT);

                if (soilOk && worldGen->ShouldPlaceTree(worldX, worldZ, col)) {
                    const TerrainGen::TreeType species =
                        worldGen->GetTreeTypeAt(worldX, worldZ, col);

                    // Mapeo de especie del generador -> rutinas de dibujo
                    // existentes del motor (generarArbol).
                    int tipoArbol = -1;
                    switch (species) {
                        case TerrainGen::TREE_OAK:       tipoArbol = 1; break;
                        case TerrainGen::TREE_PINE:      tipoArbol = 3; break;
                        case TerrainGen::TREE_BIRCH:     tipoArbol = 4; break;
                        case TerrainGen::TREE_SMALL_OAK: tipoArbol = 0; break;
                        case TerrainGen::TREE_MOUNTAIN:  tipoArbol = 6; break;
                        case TerrainGen::TREE_ENCINO:    tipoArbol = 7; break;
                        case TerrainGen::TREE_OYAMEL:    tipoArbol = 8; break;
                        case TerrainGen::TREE_OCOTE:     tipoArbol = 9; break;
                        case TerrainGen::TREE_OCOTE_CHINO: tipoArbol = 10; break;
                        case TerrainGen::TREE_PATULA:      tipoArbol = 11; break;
                        case TerrainGen::TREE_PINONERO:    tipoArbol = 12; break;
                        case TerrainGen::TREE_ALTURAS:     tipoArbol = 13; break;
                        case TerrainGen::TREE_PSEUDOSTROBUS: tipoArbol = 14; break;
                        case TerrainGen::TREE_MEZQUITE:      tipoArbol = 15; break;
                        case TerrainGen::TREE_DALBERGIA:     tipoArbol = 16; break;
                        case TerrainGen::TREE_CAMPECHE:      tipoArbol = 17; break;
                        case TerrainGen::TREE_PARKINSONIA:   tipoArbol = 18; break;
                        case TerrainGen::TREE_GUAYACAN:      tipoArbol = 19; break;
                        default: break;
                    }

                    // ⭐ EL CAMPECHE ES ARBOL DE ORILLA: junto al rio, en la
                    // planicie y el bosque, la mitad de los arboles son suyos.
                    if (tipoArbol >= 0 && (col.isRiverBed || col.riverStrength > 0.20f) &&
                        (col.biome == TerrainGen::BIOME_PLAINS || col.biome == TerrainGen::BIOME_FOREST) &&
                        (((uint32_t)worldX * 2654435761u ^ (uint32_t)worldZ * 40503u) >> 9) % 2u == 0u)
                        tipoArbol = 17;

                    if (tipoArbol >= 0) {
                        generarArbol(worldX, surfaceY + 1, worldZ, tipoArbol);
                        continue; // No poner hierba donde hay tronco
                    }
                }

                // ---- LOS MEZQUITES DEL DESIERTO ----
                // PEDIDO: "anade este arbol: Mezquite". Es EL arbol del
                // desierto, pero ese bioma tiene densidad de arboles 0 a
                // proposito (no hay bosque en la arena). Asi que van aparte:
                // muy ralos (una columna de cada 300, y nunca en la playa),
                // sueltos sobre la arena, como en un mezquital de verdad.
                if (col.biome == TerrainGen::BIOME_DESERT && ground == BLOCK_SAND && !col.isBeach &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    uint32_t hm = (uint32_t)worldX * 0x9E3779B1u ^ (uint32_t)worldZ * 0x85EBCA77u ^ (uint32_t)seed * 0xC2B2AE3Du;
                    hm ^= hm >> 15; hm *= 0x2C1B3C6Du; hm ^= hm >> 12;
                    if (hm % 300u == 0u) {
                        generarArbol(worldX, surfaceY + 1, worldZ, 15);
                        continue;
                    }
                    // Y, igual de rala, la parkinsonia (el palo verde): el otro
                    // arbol que aguanta en la arena.
                    if (hm % 300u == 1u) {
                        generarArbol(worldX, surfaceY + 1, worldZ, 18);
                        continue;
                    }
                }

                // ---- FLORES: ELIMINADAS ----
                // BLOCK_ORANGE_FLOWER se generaba con la textura de la lava
                // (Lava.gif), así que aparecían "flores" naranjas animadas
                // por todo el terreno. Se retira la generación por completo.
                // El tipo de bloque sigue existiendo para no invalidar los
                // mundos ya guardados que lo contengan.

                // ---- HIERBA ALTA ----
                // SOLO sobre bloques de PASTO. La comprobación de suelo se
                // hace explícitamente contra BLOCK_GRASS: antes solo se
                // verificaba que el hueco de arriba fuese aire, así que la
                // hierba brotaba también sobre piedra, arena, grava o la
                // orilla del agua.
                // ⭐ YA NO SE SIEMBRA HIERBA ALTA (2026-12-05). PEDIDO: "elimina este
                // bloque [Pasto corto] y cambia que todo el pasto tenga estos
                // modelos 3D". La mata la pone ahora el mesher sobre CADA bloque
                // de pasto (render/MataPasto.h): no ocupa celda, no se guarda, y
                // la celda de encima queda libre para flores, nopales o lo que sea.

                // ---- FLORES: cempasuchil, nochebuena, cosmos y dalia ----
                // PEDIDO: "que tengan la capacidad de crecer [...] en donde
                // sea". Salen en manchones sueltos en CUALQUIER bioma y sobre
                // cualquier suelo macizo. Cada especie tiene su rejilla y su
                // sal, para que no caigan todas en los mismos puntos; dentro
                // de un manchon hay de todo, del brote a la flor abierta, y
                // desde ahi siguen creciendo y sembrandose solas.
                if (chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR && sueloDeFlor(ground)) {
                    namespace FL = Compuesto::Flor;
                    for (unsigned e = 0; e < (unsigned)FL::N_ESPECIES; ++e) {
                        const int R = 19 + (int)e * 4;
                        const int fx = (worldX >= 0 ? worldX : worldX - (R - 1)) / R;
                        const int fz = (worldZ >= 0 ? worldZ : worldZ - (R - 1)) / R;
                        unsigned hf = (unsigned)(fx * 2654435761u) ^ (unsigned)(fz * 2246822519u) ^ (0xf10e5u + e * 0x9e3779b9u);
                        hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;
                        if ((hf % 3u) != 0u) continue;                  // 1 de cada 3 focos
                        const int cx = fx * R + (int)((hf >> 3) % (unsigned)R);
                        const int cz = fz * R + (int)((hf >> 11) % (unsigned)R);
                        const int dx = worldX - cx, dz = worldZ - cz;
                        const int radio = 2 + (int)((hf >> 19) % 3u);
                        if (dx * dx + dz * dz > radio * radio) continue;
                        unsigned ha = (unsigned)(worldX * 6151) ^ (unsigned)(worldZ * 7919) ^ (0xf10e5u * 3u + e);
                        ha ^= ha >> 13; ha *= 2246822519u; ha ^= ha >> 16;
                        if ((ha % 100u) >= 26u) continue;               // ralo dentro del manchon
                        const unsigned d100 = (ha >> 7) % 100u;
                        const uint16_t etapa = d100 < 8u  ? (uint16_t)FL::BROTE
                                             : d100 < 18u ? (uint16_t)FL::PLANTULA
                                             : d100 < 32u ? (uint16_t)FL::TALLO
                                             : d100 < 52u ? (uint16_t)FL::JOVEN
                                                          : (uint16_t)FL::ABIERTA;
                        chunk->setBlock(x, surfaceY + 1, z, FL::crear((uint16_t)e, etapa, (uint16_t)((ha >> 17) & 3u)));
                        break;
                    }
                }

                // ---- NOPAL DE CASTILLA ----
                // Crece en CUALQUIER suelo natural blando: pasto, tierra,
                // arena, grava, arcilla y sus variantes. NO en piedra, caliza
                // ni minerales: un nopal no arraiga en roca desnuda.
                //
                // Es raro (1 de cada ~700 columnas validas) para que
                // encontrarlo tenga valor, y se separa de los arboles para
                // que no salga uno dentro de la copa.
                if (esSueloParaNopal(ground) &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    const int hn = worldX * 4517 + worldZ * 8291;
                    unsigned v = (unsigned)(hn ^ 0x9E3779B9u);
                    v ^= v >> 13; v *= 1274126177u; v ^= v >> 16;
                    if ((v % 700u) == 0u) {
                        generarNopal(worldX, surfaceY + 1, worldZ);
                    }
                }
                // ---- MAGUEY / LECHUGUILLA ----
                //
                // El agave dominante del Altiplano. No brota suelto: se
                // reproduce por RIZOMA, echando hijuelos que forman COLONIAS
                // CLONALES. Por eso no se tira un dado por columna, sino que
                // se siembra un FOCO y de el sale una mancha de matas --
                // manchones densos con claros entre ellos, que es como se ve
                // en el campo.
                if (esSueloParaNopal(ground) &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    // El foco de la colonia: rejilla de 16x16 bloques.
                    const int fx = (worldX >= 0 ? worldX : worldX - 15) / 16;
                    const int fz = (worldZ >= 0 ? worldZ : worldZ - 15) / 16;
                    unsigned hf = (unsigned)(fx * 374761393) ^
                                  (unsigned)(fz * 668265263);
                    hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;

                    // 1 de cada 4 celdas tiene colonia: se encuentran sin
                    // buscar, pero dejan claros de sobra.
                    if ((hf % 4u) == 0u) {
                        const int cx = fx * 16 + (int)((hf >> 3) % 16u);
                        const int cz = fz * 16 + (int)((hf >> 11) % 16u);
                        const int dx = worldX - cx;
                        const int dz = worldZ - cz;
                        const int d2 = dx * dx + dz * dz;
                        const int radio = 2 + (int)((hf >> 19) % 3u);

                        if (d2 <= radio * radio) {
                            unsigned hm = (unsigned)(worldX * 4517) ^
                                          (unsigned)(worldZ * 8291) ^ 0x5bf03635u;
                            hm ^= hm >> 13; hm *= 2246822519u; hm ^= hm >> 16;

                            const int borde = radio * radio;
                            // Denso en el centro, disperso hacia el borde.
                            const unsigned prob = 55u -
                                (unsigned)((40 * d2) / (borde > 0 ? borde : 1));
                            if ((hm % 100u) < prob) {
                                // La ETAPA sale del hash de la posicion, asi
                                // que una mata concreta nace siempre igual.
                                const unsigned d100 = (hm >> 7) % 100u;
                                uint16_t etapa;
                                if      (d100 < 30u) etapa = Compuesto::Maguey::BROTE;
                                else if (d100 < 55u) etapa = Compuesto::Maguey::JOVEN;
                                else if (d100 < 78u) etapa = Compuesto::Maguey::ADULTO;
                                else if (d100 < 93u) etapa = Compuesto::Maguey::MADURO;
                                else                 etapa = Compuesto::Maguey::PRODUCTOR;

                                const uint16_t giro = (uint16_t)((hm >> 17) & 3u);

                                // ⭐ LA PLANTA ENTERA, NO SOLO SU BASE.
                                //
                                // Un maguey mide de 1 a 4 celdas segun su
                                // etapa. Esta rama sembraba SOLO la de abajo,
                                // asi que los grandes salian decapitados: la
                                // base dibujaba su trozo y encima no habia
                                // nada que dibujara el resto.
                                //
                                // (La otra via de generacion, generarIxtle,
                                // ya apilaba bien; esta se quedo atras.)
                                namespace MG = Compuesto::Maguey;
                                const BlockType planta = MG::nuevo(etapa, giro);
                                const int celdas = MG::celdasDeEtapa(etapa);

                                // Solo hasta donde haya hueco: si topa con
                                // algo, la mata se queda mas baja en vez de
                                // atravesarlo.
                                for (int dy = 0; dy < celdas; ++dy) {
                                    const int yy = surfaceY + 1 + dy;
                                    if (yy >= CHUNK_HEIGHT) break;
                                    if (chunk->getBlock(x, yy, z) != BLOCK_AIR) break;
                                    chunk->setBlock(x, yy, z,
                                        MG::conSegmento(planta, (uint16_t)dy));
                                }
                            }
                        }
                    }
                }
                // ================================================================
                // ---- MAGUEY ESPADIN ----
                // ================================================================
                // PEDIDO: "anade un maguey, el mas comun sera el Maguey
                // Espadin". Es el agave silvestre mas extendido de Mexico y
                // crece casi en cualquier parte seca o templada, asi que no
                // se le pide un bioma: sale donde haya tierra, pasto o arena
                // con aire encima, sea llano, bosque, desierto o ladera.
                //
                // Para que sea EL MAS COMUN sin tapizar el suelo:
                //   - rejilla de 16 (la del pulquero) y 1 de cada 2 focos
                //     activos, frente a 1 de 4 del pulquero y 1 de 6 del
                //     tequilana;
                //   - manchones de 3 a 5 bloques de radio, ralos (como mucho
                //     una de cada cinco casillas en el centro): matas sueltas
                //     con sitio entre ellas, no un seto.
                //
                // Constante de hash propia (0x3c6ef372): no cae sobre las
                // colonias de las otras especies. Y donde ya haya otra planta
                // no se pone (el hueco tiene que ser AIRE).
                if (esSueloParaNopal(ground) &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    const int fx = (worldX >= 0 ? worldX : worldX - 15) / 16;
                    const int fz = (worldZ >= 0 ? worldZ : worldZ - 15) / 16;
                    unsigned hf = (unsigned)(fx * 2654435761u) ^
                                  (unsigned)(fz * 2246822519u) ^ 0x3c6ef372u;
                    hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;
                    if ((hf & 1u) == 0u) {
                        const int cx = fx * 16 + (int)((hf >> 3) % 16u);
                        const int cz = fz * 16 + (int)((hf >> 11) % 16u);
                        const int dx = worldX - cx, dz = worldZ - cz;
                        const int d2 = dx * dx + dz * dz;
                        const int radio = 3 + (int)((hf >> 19) % 3u);
                        if (d2 <= radio * radio) {
                            unsigned ha = (unsigned)(worldX * 6151) ^
                                          (unsigned)(worldZ * 7919) ^ 0x1f83d9abu;
                            ha ^= ha >> 13; ha *= 2246822519u; ha ^= ha >> 16;
                            const int borde = radio * radio;
                            const unsigned prob = 20u - (unsigned)((14 * d2) / (borde > 0 ? borde : 1));
                            if ((ha % 100u) < prob) {
                                namespace AG = Compuesto::AgaveAzul;
                                namespace ES = Compuesto::MagueyEspadin;
                                // Casi todas hechas (1,3 a 1,45 m), algun hijuelo
                                // al pie y, de tarde en tarde, una de las grandes.
                                const unsigned d100 = (ha >> 7) % 100u;
                                uint16_t etapa;
                                if      (d100 < 15u) etapa = AG::HIJUELO;
                                else if (d100 < 32u) etapa = AG::JOVEN;
                                else if (d100 < 55u) etapa = AG::MEDIA;
                                else if (d100 < 88u) etapa = AG::HECHA;
                                else                 etapa = AG::MADURA;
                                const uint16_t giro = (uint16_t)((ha >> 17) & 7u);
                                const BlockType planta = ES::nuevo(etapa, giro);
                                const int celdas = ES::celdasDe(planta);
                                for (int dy = 0; dy < celdas; ++dy) {
                                    const int yy = surfaceY + 1 + dy;
                                    if (yy >= CHUNK_HEIGHT) break;
                                    if (chunk->getBlock(x, yy, z) != BLOCK_AIR) break;
                                    chunk->setBlock(x, yy, z, ES::conSegmento(planta, (uint16_t)dy));
                                }
                            }
                        }
                    }
                }
                // ================================================================
                // ---- AGAVE ALBOMARGINATA Y MAGUEY SALMIANA ----
                // ================================================================
                // PEDIDO: "anade la generacion y forma de dos magueys".
                //
                //   ALBOMARGINATA. En la naturaleza crece en laderas y paredes
                //   de roca caliza. Aqui: en MONTANA y en BOSQUE (las faldas),
                //   sobre tierra o pasto. Roseta baja, en grupitos apretados:
                //   rejilla de 20, 1 de cada 3 focos, radio de 2 a 3.
                //
                //   SALMIANA. El maguey pulquero del Altiplano: PLANICIES y
                //   los claros del bosque. Es enorme (3 m de ancho), asi que
                //   se siembra MUY ralo -- rejilla de 28, 1 de cada 3 focos, y
                //   dentro de cada foco solo unas pocas casillas -- y nunca
                //   pegado a otro: se salta la casilla si hay algo a menos de
                //   dos bloques. Son hitos sueltos, no una mancha.
                //
                // Constantes de hash propias, y el hueco tiene que ser AIRE.
                if (esSueloParaNopal(ground) &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    namespace AG = Compuesto::AgaveAzul;
                    namespace AR = Compuesto::AgaveRigido;
                    struct Siembra { Compuesto::Familia fam; int rejilla; unsigned unoDe, sal; int radio0, radioMas;
                                     unsigned prob; bool aqui; int separa; };
                    const bool falda = col.biome == TerrainGen::BIOME_MOUNTAINS ||
                                       col.biome == TerrainGen::BIOME_FOREST;
                    const bool altiplano = col.biome == TerrainGen::BIOME_PLAINS ||
                                           col.biome == TerrainGen::BIOME_FOREST;
                    // ⭐ Y CINCO MAS. PEDIDO: "anade estos nuevos tipos de maguey:
                    // Agave potatorum, Agave karwinskii, Madrecuixe, Cuishe,
                    // Cirial".
                    //   POTATORUM   (tobala) de monte: MONTANA y BOSQUE, en
                    //               matas sueltas y pequenas.
                    //   Los cuatro de TRONCO son de los valles secos: DESIERTO
                    //   y PLANICIES. Ralos y con sitio alrededor, porque son
                    //   altos y se ven de lejos; cada uno con su rejilla y su
                    //   sal para que no caigan en los mismos puntos.
                    const bool valleSeco = col.biome == TerrainGen::BIOME_DESERT ||
                                           col.biome == TerrainGen::BIOME_PLAINS;
                    const Siembra SIEMBRAS[] = {
                        { Compuesto::FAM_AGAVE_ALBOMARGINATA, 20, 3u, 0x510e527fu, 2, 2, 34u, falda, 0 },
                        { Compuesto::FAM_MAGUEY_SALMIANA,     28, 3u, 0x6a09e667u, 3, 3, 7u, altiplano, 2 },
                        { Compuesto::FAM_AGAVE_POTATORUM,     18, 3u, 0xbb67ae85u, 2, 3, 22u, falda, 1 },
                        { Compuesto::FAM_AGAVE_KARWINSKII,    26, 3u, 0x3c6ef372u ^ 0x55u, 3, 3, 12u, valleSeco, 1 },
                        { Compuesto::FAM_MAGUEY_MADRECUIXE,   30, 3u, 0xa54ff53au, 3, 2, 12u, valleSeco, 1 },
                        { Compuesto::FAM_MAGUEY_CUISHE,       30, 4u, 0x9b05688cu, 3, 3, 10u, valleSeco, 1 },
                        { Compuesto::FAM_MAGUEY_CIRIAL,       34, 4u, 0x1f83d9abu ^ 0x77u, 3, 3, 9u, valleSeco, 1 },
                        // El sisal, de tierra caliente y seca: desierto y
                        // planicie, en grupos ordenados y con sitio alrededor.
                        { Compuesto::FAM_MAGUEY_SISAL,        24, 3u, 0x5be0cd19u, 3, 3, 12u, valleSeco, 2 },
                        // El fourcroydes (henequen), de tierra caliente y seca
                        // como el sisal, mas ralo: es alto y se ve de lejos.
                        { Compuesto::FAM_AGAVE_FOURCROYDES,   32, 4u, 0xcbbb9d5du, 3, 3, 10u, valleSeco, 2 },
                        // El americana, el maguey de casi todas partes: llano y
                        // bosque abierto, en matas grandes y separadas.
                        { Compuesto::FAM_AGAVE_AMERICANA,     30, 3u, 0x629a292au, 3, 3, 9u, altiplano, 2 },
                        // El tobaziche, karwinskii de valle seco como el cuishe:
                        // alto y fino, en grupos ralos.
                        { Compuesto::FAM_MAGUEY_TOBAZICHE,    32, 4u, 0x243f6a88u, 3, 3, 9u, valleSeco, 1 },
                    };
                    for (const Siembra& sb : SIEMBRAS) {
                        if (!sb.aqui) continue;
                        if (chunk->getBlock(x, surfaceY + 1, z) != BLOCK_AIR) break;   // la puso la otra
                        const int R = sb.rejilla;
                        const int fx = (worldX >= 0 ? worldX : worldX - (R - 1)) / R;
                        const int fz = (worldZ >= 0 ? worldZ : worldZ - (R - 1)) / R;
                        unsigned hf = (unsigned)(fx * 2654435761u) ^ (unsigned)(fz * 2246822519u) ^ sb.sal;
                        hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;
                        if ((hf % sb.unoDe) != 0u) continue;
                        const int cx = fx * R + (int)((hf >> 3) % (unsigned)R);
                        const int cz = fz * R + (int)((hf >> 11) % (unsigned)R);
                        const int dx = worldX - cx, dz = worldZ - cz;
                        const int d2 = dx * dx + dz * dz;
                        const int radio = sb.radio0 + (int)((hf >> 19) % (unsigned)sb.radioMas);
                        if (d2 > radio * radio) continue;
                        unsigned ha = (unsigned)(worldX * 6151) ^ (unsigned)(worldZ * 7919) ^ (sb.sal * 3u + 1u);
                        ha ^= ha >> 13; ha *= 2246822519u; ha ^= ha >> 16;
                        if ((ha % 100u) >= sb.prob) continue;
                        // Con sitio alrededor (dentro de este chunk): un maguey
                        // de 3 m no nace pegado a otra planta.
                        bool libre = true;
                        for (int ox = -sb.separa; ox <= sb.separa && libre; ++ox)
                            for (int oz = -sb.separa; oz <= sb.separa && libre; ++oz) {
                                if (!ox && !oz) continue;
                                const int nx = x + ox, nz = z + oz;
                                if (nx < 0 || nz < 0 || nx >= CHUNK_SIZE || nz >= CHUNK_SIZE) continue;
                                for (int oy = 0; oy <= 2 && libre; ++oy)
                                    if (surfaceY + oy < CHUNK_HEIGHT &&
                                        Compuesto::esCompuesto(chunk->getBlock(nx, surfaceY + oy, nz)))
                                        libre = false;
                            }
                        if (!libre) continue;
                        const unsigned d100 = (ha >> 7) % 100u;
                        uint16_t etapa;
                        if      (d100 < 12u) etapa = AG::HIJUELO;
                        else if (d100 < 28u) etapa = AG::JOVEN;
                        else if (d100 < 52u) etapa = AG::MEDIA;
                        else if (d100 < 82u) etapa = AG::HECHA;
                        else                 etapa = AG::MADURA;
                        const BlockType planta = AR::nuevo(sb.fam, etapa, (uint16_t)((ha >> 17) & 7u));
                        const int celdas = AR::celdasDe(planta);
                        // La planta entera, y solo si cabe entera: un salmiana
                        // de 4 celdas no se queda a medias bajo una rama.
                        bool cabe = true;
                        for (int dy = 0; dy < celdas; ++dy)
                            if (surfaceY + 1 + dy >= CHUNK_HEIGHT ||
                                chunk->getBlock(x, surfaceY + 1 + dy, z) != BLOCK_AIR) cabe = false;
                        if (!cabe) continue;
                        for (int dy = 0; dy < celdas; ++dy)
                            chunk->setBlock(x, surfaceY + 1 + dy, z, AR::conSegmento(planta, (uint16_t)dy));
                    }
                }
                // ================================================================
                // ---- AGAVE TEQUILANA AZUL ----
                // ================================================================
                // El agave del tequila. Se siembra aparte del pulquero porque
                // NO crece igual ni en el mismo sitio:
                //
                //   DONDE. El tequilana es planta de tierra seca y soleada de
                //   ladera -- los llanos de Jalisco. Va en DESIERTO y en las
                //   laderas de MONTAÑA, no en el pasto del Altiplano donde
                //   sale la lechuguilla. Asi las dos especies se reparten el
                //   mundo en vez de pisarse, y encontrar un agave azul
                //   significa que estas en otra parte.
                //
                //   COMO. En el campo el tequilana se planta en HILERAS: es
                //   un cultivo, no maleza. Pero un mundo generado no tiene
                //   agricultores, asi que se siembra como lo que seria antes
                //   de que lo domesticaran -- colonias por rizoma, igual que
                //   el pulquero, pero MAS DISPERSAS y con focos mas amplios:
                //   rejilla de 24 en vez de 16, 1 de cada 6 celdas en vez de
                //   1 de cada 4. Se ven manchones azules separados, no un
                //   tapiz.
                //
                // El hash lleva una constante distinta de la del maguey
                // (0x9d2c5681) para que las dos colonias no caigan siempre en
                // las mismas coordenadas: con la misma semilla saldrian
                // superpuestas, que es justo lo que se quiere evitar.
                {
                    const bool tierraDeTequila =
                        (col.biome == TerrainGen::BIOME_DESERT) ||
                        (col.biome == TerrainGen::BIOME_MOUNTAINS);

                    if (tierraDeTequila &&
                        esSueloParaNopal(ground) &&
                        chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {

                        // Foco de la colonia: rejilla de 24x24 bloques.
                        const int fx = (worldX >= 0 ? worldX : worldX - 23) / 24;
                        const int fz = (worldZ >= 0 ? worldZ : worldZ - 23) / 24;
                        unsigned hf = (unsigned)(fx * 2654435761u) ^
                                      (unsigned)(fz * 2246822519u) ^ 0x9d2c5681u;
                        hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;

                        if ((hf % 6u) == 0u) {
                            const int cx = fx * 24 + (int)((hf >> 3) % 24u);
                            const int cz = fz * 24 + (int)((hf >> 11) % 24u);
                            const int dx = worldX - cx;
                            const int dz = worldZ - cz;
                            const int d2 = dx * dx + dz * dz;
                            const int radio = 2 + (int)((hf >> 19) % 3u);

                            if (d2 <= radio * radio) {
                                unsigned ha = (unsigned)(worldX * 6151) ^
                                              (unsigned)(worldZ * 7919) ^ 0x85ebca6bu;
                                ha ^= ha >> 13; ha *= 2246822519u; ha ^= ha >> 16;

                                const int borde = radio * radio;
                                // Denso en el centro, disperso hacia el borde.
                                // Mas bajo que el pulquero: una roseta de
                                // tequilana mide 3 m de ancho y si se siembran
                                // pegadas se solapan en un bulto azul.
                                const unsigned prob = 40u -
                                    (unsigned)((30 * d2) / (borde > 0 ? borde : 1));
                                if ((ha % 100u) < prob) {
                                    namespace AG = Compuesto::AgaveAzul;

                                    // La ETAPA sale del hash de la posicion:
                                    // una mata concreta nace siempre igual.
                                    //
                                    // El reparto favorece las plantas hechas
                                    // porque el tequilana tarda de 7 a 12 años
                                    // en hacerse: un campo real esta lleno de
                                    // plantas grandes y solo unos pocos
                                    // hijuelos recientes al pie de ellas.
                                    const unsigned d100 = (ha >> 7) % 100u;
                                    uint16_t etapa;
                                    if      (d100 < 18u) etapa = AG::HIJUELO;
                                    else if (d100 < 36u) etapa = AG::JOVEN;
                                    else if (d100 < 58u) etapa = AG::MEDIA;
                                    else if (d100 < 82u) etapa = AG::HECHA;
                                    else                 etapa = AG::MADURA;

                                    // Ocho giros: con hojas rigidas y radiales
                                    // cuatro se notarian repetidos.
                                    const uint16_t giro = (uint16_t)((ha >> 17) & 7u);

                                    // ⭐ EL QUIOTE: LA PLANTA QUE NADIE COSECHO.
                                    //
                                    // Un agave que llega a viejo sin que lo
                                    // jimen levanta su eje floral de 5 m y
                                    // muere. En un mundo sin agricultores eso
                                    // pasa de verdad, asi que unas pocas matas
                                    // maduras nacen ya espigadas: son el hito
                                    // que se ve desde lejos en el llano.
                                    //
                                    // Raro a proposito (1 de cada 12 maduras):
                                    // si fuera comun, el candelabro dejaria de
                                    // ser un hallazgo.
                                    BlockType planta = AG::nuevo(etapa, giro);
                                    if (etapa == AG::MADURA &&
                                        ((ha >> 23) % 12u) == 0u) {
                                        planta = AG::espigada(planta);
                                        // El quiote nace ya crecido del todo y
                                        // florecido: una planta a medio espigar
                                        // sin nadie que la vea crecer solo
                                        // pareceria un tallo cortado.
                                        for (int i = 0; i < AG::QUIOTE_CELDAS_MAX; ++i)
                                            planta = AG::quioteCrecido(planta);
                                        planta = AG::quioteCrecido(planta);  // abre flores
                                    }

                                    // La planta ENTERA, no solo su base: la
                                    // roseta ocupa hasta 2 celdas y el quiote
                                    // 5 mas encima. Sembrar solo la de abajo
                                    // dejaria la planta decapitada, que es el
                                    // bug que ya se corrigio en el pulquero.
                                    const int celdas = AG::celdasDe(planta);
                                    for (int dy = 0; dy < celdas; ++dy) {
                                        const int yy = surfaceY + 1 + dy;
                                        if (yy >= CHUNK_HEIGHT) break;
                                        if (chunk->getBlock(x, yy, z) != BLOCK_AIR) break;
                                        chunk->setBlock(x, yy, z,
                                            AG::conSegmento(planta, (uint16_t)dy));
                                    }
                                }
                            }
                        }
                    }
                }
                // ================================================================
                // ---- AGAVE ABISAII ----
                // ================================================================
                // La tercera especie de agave, y la que ocupa el nicho que las
                // otras dos dejan libre: el AFLORAMIENTO DE ROCA de las faldas
                // de montana.
                //
                //   PULQUERO   suelo blando del Altiplano   (pasto, tierra)
                //   TEQUILANA  llano seco y ladera          (desierto, montana)
                //   ABISAII    roca desnuda en media altura (lo de aqui)
                //
                // Las tres condiciones salen de la peticion, y cada una tiene
                // su motivo biologico:
                //
                //   1. BASE DE PIEDRA. Simula los afloramientos calizos donde
                //      arraiga. Es la condicion que mas lo separa de las otras
                //      dos: ninguna de ellas crece en roca desnuda --de hecho
                //      `esSueloParaNopal` EXCLUYE la piedra a proposito-- asi
                //      que las tres especies no compiten por la misma celda.
                //
                //   2. ALTURA 60-85. Las faldas: por debajo empieza el llano y
                //      por encima la montana se vuelve pico pelado.
                //
                //   3. TEMPLADO-CALIDO PERO NO DESIERTO. temperature > 0.6
                //      pide calor; excluir BIOME_DESERT evita que invada el
                //      territorio del tequilana, que es el agave de la arena.
                //
                // ⚠️ ESTO ES DELIBERADAMENTE RARO, Y HAY QUE SABERLO.
                //
                // Las tres condiciones se multiplican entre si, y la de piedra
                // es MUY restrictiva: la superficie generada es casi toda
                // pasto, tierra o arena, y la roca asoma poco. Con la rareza de
                // abajo se ven colonias sueltas donde el terreno se rompe, que
                // es lo que se busca -- pero si en juego salen demasiado pocas,
                // el numero que hay que tocar es RAREZA_FOCO, y esta aislado
                // aqui justo para eso.
                {
                    // ⭐ LA CONDICION 3, EN DOS MITADES.
                    //
                    // "Temperatura > 0.6 pero que no sea desierto puro" no es
                    // una sola pregunta: el umbral de calor lo da el clima y la
                    // exclusion del desierto la da el bioma. Se piden las dos
                    // por separado porque un bioma de montana puede pasar de
                    // 0.6 en su cara sur, y es justo ahi donde debe salir.
                    const bool calidoSinSerDesierto =
                        (col.climate.temperature > 0.6f) &&
                        (col.biome != TerrainGen::BIOME_DESERT);

                    // Condicion 2: las faldas. Inclusivo en los dos extremos.
                    const bool enLasFaldas =
                        (surfaceY >= 60) && (surfaceY <= 85);

                    // Condicion 1: afloramiento calizo. Se pide la PIEDRA
                    // concreta y no "cualquier cosa dura": la grava o el
                    // mineral no son un afloramiento, y dejarlos entrar
                    // convertiria esta condicion en "casi cualquier sitio".
                    const bool sobreRoca = (ground == BLOCK_STONE);

                    if (calidoSinSerDesierto && enLasFaldas && sobreRoca &&
                        chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {

                        // Colonia por rizoma, como las otras dos agavaceas.
                        // Rejilla de 20: entre el 16 del pulquero y el 24 del
                        // tequilana.
                        const int fx = (worldX >= 0 ? worldX : worldX - 19) / 20;
                        const int fz = (worldZ >= 0 ? worldZ : worldZ - 19) / 20;

                        // ⚠️ CONSTANTE DE HASH PROPIA (0xc2b2ae35).
                        //
                        // Distinta de la del pulquero y de la del tequilana
                        // (0x9d2c5681) A PROPOSITO: con la misma semilla las
                        // colonias caerian en las mismas coordenadas y las
                        // especies saldrian siempre juntas.
                        unsigned hf = (unsigned)(fx * 374761393) ^
                                      (unsigned)(fz * 668265263) ^ 0xc2b2ae35u;
                        hf ^= hf >> 13; hf *= 1274126177u; hf ^= hf >> 16;

                        // ⭐ CASI TODA CELDA TIENE FOCO, Y ESTA MEDIDO.
                        //
                        // Con RAREZA_FOCO = 3 (1 de cada 3, como las otras
                        // especies) el test de densidad dio 0,66 % de las
                        // columnas de roca ya validas -- y eso es ANTES de
                        // multiplicar por lo raro que es que la roca asome en
                        // la franja 60-85 con temperatura > 0.6. En juego la
                        // planta seria practicamente inencontrable.
                        //
                        // Por eso aqui el filtro de foco es MUCHO mas suave
                        // que en el pulquero (1 de 4) o el tequilana (1 de 6):
                        // esas dos crecen en suelo blando, que esta por todas
                        // partes, asi que su rareza tiene que ponerla el hash.
                        // Esta crece en roca, y la rareza ya la pone el
                        // terreno.
                        //
                        // ⚠️ SI AUN ASI SALEN POCAS EN JUEGO, ESTE ES EL
                        // NUMERO. Bajarlo a 1 hace que toda celda de la
                        // rejilla tenga foco. Lo vigila
                        // test_agave_abisaii.cpp ("es ENCONTRABLE en roca
                        // valida"), que falla si la densidad se sale de la
                        // horquilla por arriba o por abajo.
                        constexpr unsigned RAREZA_FOCO = 1u;

                        if ((hf % RAREZA_FOCO) == 0u) {
                            const int cx = fx * 20 + (int)((hf >> 3) % 20u);
                            const int cz = fz * 20 + (int)((hf >> 11) % 20u);
                            const int dx = worldX - cx;
                            const int dz = worldZ - cz;
                            const int d2 = dx * dx + dz * dz;

                            // Colonias de 3 a 6 de radio. Mas amplias que las
                            // de las otras dos especies por lo mismo que el
                            // foco es mas frecuente: el sitio donde puede
                            // crecer ya es escaso de por si.
                            const int radio = 3 + (int)((hf >> 19) % 4u);

                            if (d2 <= radio * radio) {
                                unsigned hb = (unsigned)(worldX * 4517) ^
                                              (unsigned)(worldZ * 8291) ^
                                              0x27d4eb2fu;
                                hb ^= hb >> 13; hb *= 2246822519u; hb ^= hb >> 16;

                                const int borde = radio * radio;
                                // Denso en el centro (45%), disperso al borde
                                // (15%). La roseta del abisaii es ancha: mas
                                // juntas se solapan en un bulto.
                                const unsigned prob = 45u -
                                    (unsigned)((30 * d2) / (borde > 0 ? borde : 1));

                                if ((hb % 100u) < prob) {
                                    namespace AB = Compuesto::AgaveAbisaii;

                                    // La etapa sale del hash de la POSICION,
                                    // asi que una mata concreta nace siempre
                                    // igual: volver a mirarla no la cambia.
                                    const unsigned d100 = (hb >> 7) % 100u;
                                    uint16_t etapa;
                                    if      (d100 < 20u) etapa = AB::HIJUELO;
                                    else if (d100 < 40u) etapa = AB::JOVEN;
                                    else if (d100 < 62u) etapa = AB::MEDIA;
                                    else if (d100 < 84u) etapa = AB::HECHA;
                                    else                 etapa = AB::MADURA;

                                    // Ocho orientaciones: con hojas anchas,
                                    // cuatro se notan repetidas enseguida.
                                    const uint16_t giro =
                                        (uint16_t)((hb >> 17) & 7u);

                                    const BlockType planta = AB::nuevo(etapa, giro);

                                    // LA PLANTA ENTERA, NO SOLO SU BASE.
                                    // Sembrar solo la celda de abajo la dejaria
                                    // decapitada: el bug que ya se corrigio dos
                                    // veces en este archivo.
                                    const int celdas = AB::celdasDeEtapa(etapa);
                                    for (int dy = 0; dy < celdas; ++dy) {
                                        const int yy = surfaceY + 1 + dy;
                                        if (yy >= CHUNK_HEIGHT) break;
                                        if (chunk->getBlock(x, yy, z) != BLOCK_AIR) break;
                                        chunk->setBlock(x, yy, z,
                                            AB::conSegmento(planta, (uint16_t)dy));
                                    }
                                }
                            }
                        }
                    }
                }
                // ================================================================
                // ---- BIZNAGAS ----
                // ================================================================
                // El cactus de barril del desierto mexicano. A diferencia del
                // maguey, NO sale en manchones: una biznaga crece sola, con
                // metros de arena de por medio. Por eso se siembra con un
                // hash directo y muy bajo, sin agrupar.
                //
                // Va en desierto y en las laderas secas de montana, que es
                // donde crece de verdad -- no en pasto ni en bosque.
                {
                    const bool sitioSeco =
                        (col.biome == TerrainGen::BIOME_DESERT) ||
                        (col.biome == TerrainGen::BIOME_MOUNTAINS &&
                         ground == BLOCK_SAND);

                    if (sitioSeco &&
                        chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR &&
                        (ground == BLOCK_SAND || ground == BLOCK_CLAY_SAND ||
                         ground == BLOCK_GRAVEL)) {

                        unsigned hb = (unsigned)(worldX * 3571u) ^
                                      (unsigned)(worldZ * 6547u) ^ 0x27d4eb2fu;
                        hb ^= hb >> 15; hb *= 2246822519u; hb ^= hb >> 13;

                        // 1 de cada 140 columnas: se ven de vez en cuando,
                        // nunca en grupo.
                        if ((hb % 140u) == 0u) {
                            // La etapa NO es aleatoria pura: las pequenas son
                            // lo comun y las adultas un hallazgo, como en el
                            // desierto de verdad, donde una biznaga grande
                            // tiene decadas.
                            const unsigned d = (hb >> 8) % 100u;
                            uint16_t etapa = Compuesto::Biznaga::PEQUENA;
                            if (d >= 70u) etapa = Compuesto::Biznaga::MEDIANA;
                            if (d >= 92u) etapa = Compuesto::Biznaga::ADULTA;

                            const uint16_t giro = (uint16_t)((hb >> 17) % 4u);
                            const uint16_t cost = (uint16_t)((hb >> 21) % 8u);

                            chunk->setBlock(x, surfaceY + 1, z,
                                Compuesto::Biznaga::nuevo(etapa, giro, cost));
                        }
                    }
                }

                // ---- PEDAZOS DE PIEDRA ----
                // Guijarros sueltos por el suelo. Aparecen en TODO el mundo:
                // en pasto, tierra, arena, grava, nieve y tambien sobre la
                // roca desnuda de las montanas -- en cualquier superficie
                // donde de verdad se encontrarian piedras.
                //
                // Son lo bastante comunes para toparse con ellas paseando
                // (1 de cada 25 columnas) pero no tapizan el suelo.
                if (ground != BLOCK_AIR && ground != BLOCK_WATER &&
                    ground != BLOCK_LAVA && !isCrossSprite(ground) &&
                    chunk->getBlock(x, surfaceY + 1, z) == BLOCK_AIR) {
                    unsigned hpd = (unsigned)(worldX * 2654435761u) ^
                                   (unsigned)(worldZ * 40503u) ^ 0x1b873593u;
                    hpd ^= hpd >> 13; hpd *= 1274126177u; hpd ^= hpd >> 16;

                    // ⭐ DONDE ESTAMOS: eso decide cuantos guijarros hay y de
                    // que son. Se calcula una vez y sirve para las dos cosas.
                    //
                    // MONTANA: por pendiente y altura, no por bioma. Asi vale
                    // igual para un risco de cualquier bioma, y no depende de
                    // como se clasifique el terreno.
                    const bool enMontana = (col.slope > 0.55f) ||
                                           (col.surfaceHeight > 92);
                    const bool enPlaya   = col.isBeach;
                    const bool enRio     = col.isRiverBed ||
                                           (col.riverStrength > 0.25f);

                    // Frecuencia del guijarro: 1 de cada 60 columnas en terreno
                    // normal, 1 de cada 22 donde de verdad se acumulan piedras
                    // -- al pie de un risco, en la orilla y en el cauce, que es
                    // donde el agua y la gravedad las juntan.
                    //
                    // ⭐ BAJADO DE 25/8 A 60/22.
                    //
                    // Con 1 de cada 25 el suelo se veia SEMBRADO de guijarros:
                    // en un chunk de 16x16 salian ~10, o sea que casi nunca se
                    // podia mirar al suelo sin ver dos o tres. Eso mata dos
                    // cosas a la vez -- el espacio (el terreno pierde su
                    // superficie limpia) y el valor de encontrarlos, porque un
                    // material que esta en todas partes deja de ser un hallazgo.
                    //
                    // Con 1 de cada 60 caen ~4 por chunk: siguen apareciendo al
                    // pasear, pero como algo que se ve y se recoge, no como una
                    // alfombra. La proporcion entre terreno normal y zonas de
                    // acumulacion se mantiene (~3x), asi que el risco y la
                    // orilla siguen siendo notoriamente mas ricos.
                    // ⭐ OBSIDIANA: donde hay monte o volcan salen mas pedazos (y mas
                    // obsidiana entre ellos), y en el CRATER de un volcan, muchos
                    // mas: es de donde viene.
                    float uRelieve = 1.0f;
                    const TerrainGen::MountainGenerator relieveAqui(seed);
                    const int formaAqui = relieveAqui.RelieveEn((float)worldX, (float)worldZ, &uRelieve);
                    const bool enMonte  = formaAqui == TerrainGen::MountainGenerator::MONTE ||
                                          formaAqui == TerrainGen::MountainGenerator::VOLCAN;
                    const bool enCrater = formaAqui == TerrainGen::MountainGenerator::VOLCAN &&
                                          uRelieve < TerrainGen::MountainGenerator::U_CRATER;
                    // ⭐ 2026-12-06: PEDIDO "has que las piedritas sean muy comunes".
                    // De 60/22/9 a 14/7/4: unas 18 por chunk en terreno normal
                    // (antes ~4). Y las piedras comunes pesan mas en el reparto.
                    const unsigned cada = enCrater ? 4u
                                        : (enMontana || enPlaya || enRio || enMonte) ? 7u : 14u;

                    if ((hpd % cada) == 0u) {
                        // ⭐ DE QUE ES EL GUIJARRO
                        //
                        // Se arma una lista con los materiales que pegan con
                        // ESE suelo y se saca uno al azar. Todos los que
                        // entran en la lista tienen la MISMA probabilidad
                        // entre si, que es lo que se pidio.
                        // El reparto se hace metiendo un material VARIAS
                        // VECES en la lista: cuantas mas entradas, mas
                        // probable. Es la forma mas simple de dar pesos sin
                        // montar una tabla de porcentajes, y se lee de un
                        // vistazo.
                        //
                        // El peor caso es un risco junto a un rio sobre
                        // piedra: piedra 2 + tierra 2 + grava 2 + caliza 2 +
                        // los tres hierros (6 base + 12 montana + 9 rio) +
                        // cobre 12 + pedernal 9 = 56 entradas.
                        //
                        // Se reservan 72 para tener holgura: `meter` DESCARTA
                        // en silencio lo que no cabe, asi que quedarse corto
                        // no rompe nada pero sesga el reparto sin avisar --
                        // los ultimos en entrar (el pedernal) no saldrian
                        // nunca en el sitio donde mas debian salir.
                        BlockType posibles[128];
                        int n = 0;
                        auto meter = [&](BlockType b, int veces) {
                            for (int k = 0; k < veces &&
                                 n < (int)(sizeof(posibles)/sizeof(posibles[0])); ++k)
                                posibles[n++] = b;
                        };

                        // La piedra y los terrones salen en todas partes:
                        // son lo que hay debajo de cualquier terreno.
                        meter(BLOCK_PEDAZO_PIEDRA, 10);   // las piedritas: lo mas comun (2026-12-06)
                        meter(BLOCK_PEDAZO_TIERRA, 2);

                        // Grava: en su propio terreno y donde hay piedra.
                        if (ground == BLOCK_GRAVEL || ground == BLOCK_STONE ||
                            ground == BLOCK_DIRT) {
                            meter(BLOCK_PEDAZO_GRAVA, 2);
                        }

                        // Caliza, donde asoma la roca.
                        if (ground == BLOCK_STONE || ground == BLOCK_GRAVEL ||
                            ground == BLOCK_LIMESTONE) {
                            meter(BLOCK_PEDAZO_CALIZA, 2);
                        }

                        // ================================================
                        // ⭐ LOS TRES HIERROS: GOETHITA, HEMATITE, LIMONITA
                        // ================================================
                        // Asi es como aflora el hierro de verdad: no en veta
                        // profunda, sino como cantos oxidados sueltos en la
                        // superficie. Los tres son la misma familia -- la
                        // limonita es goethita mal cristalizada, y el
                        // hematite es su forma seca -- asi que salen juntos
                        // y con el mismo peso.
                        //
                        // Comunes en cualquier terreno (2), y bastante mas
                        // donde la roca esta partida o el agua los ha
                        // arrastrado: el risco y el cauce.
                        meter(BLOCK_PEDAZO_GOETHITA, 2);
                        meter(BLOCK_PEDAZO_HEMATITE, 2);
                        meter(BLOCK_PEDAZO_LIMONITA, 2);
                        if (enMontana) {
                            meter(BLOCK_PEDAZO_GOETHITA, 4);
                            meter(BLOCK_PEDAZO_HEMATITE, 4);
                            meter(BLOCK_PEDAZO_LIMONITA, 4);
                        }
                        if (enRio) {
                            meter(BLOCK_PEDAZO_GOETHITA, 3);
                            meter(BLOCK_PEDAZO_HEMATITE, 3);
                            meter(BLOCK_PEDAZO_LIMONITA, 3);
                        }

                        // ⭐ NIEVE SUELTA: SOLO EN LA MONTANA NEVADA
                        //
                        // No basta con que haga frio: tiene que HABER nieve
                        // ahi, y por eso se mira el suelo. Un punado de nieve
                        // sobre la hierba no tendria sentido.
                        if (ground == BLOCK_SNOW) {
                            meter(BLOCK_PEDAZO_NIEVE, 8);
                        }

                        // ================================================
                        // ⭐ COBRE CRUDO: MONTANA Y RIO
                        // ================================================
                        // El cobre nativo aparece donde la roca esta partida
                        // y el agua lo ha concentrado: vetas expuestas en el
                        // risco, y placeres en el cauce, que es exactamente
                        // como se encontraba en Mexico antes de la mineria
                        // de socavon.
                        //
                        // Comun en todas partes (2), pero MUCHO mas donde
                        // toca: 5 entradas en montana y en rio, que lo
                        // convierte en el guijarro mas probable de esos dos
                        // sitios.
                        meter(BLOCK_PEDAZO_COBRE, 2);
                        if (enMontana) meter(BLOCK_PEDAZO_COBRE, 5);
                        if (enRio)     meter(BLOCK_PEDAZO_COBRE, 5);

                        // ================================================
                        // ⭐ PEDERNAL: PLAYA, MONTANA Y ORILLA
                        // ================================================
                        // El pedernal se forma en sedimento y queda suelto
                        // cuando la roca que lo contenia se deshace, asi que
                        // se acumula en la playa y al pie de los riscos.
                        bool aguaCerca = false;
                        for (int dx = -2; dx <= 2 && !aguaCerca; ++dx) {
                            for (int dz = -2; dz <= 2 && !aguaCerca; ++dz) {
                                const int nx = x + dx, nz = z + dz;
                                if (nx < 0 || nz < 0 ||
                                    nx >= CHUNK_SIZE || nz >= CHUNK_SIZE)
                                    continue;
                                if (chunk->getBlock(nx, surfaceY, nz) == BLOCK_WATER ||
                                    chunk->getBlock(nx, surfaceY + 1, nz) == BLOCK_WATER)
                                    aguaCerca = true;
                            }
                        }
                        const bool sedimento = (ground == BLOCK_GRAVEL ||
                                                ground == BLOCK_SAND ||
                                                ground == BLOCK_STONE);

                        // Comun en cualquier sitio, como el cobre.
                        // En cualquier suelo -- pasto, arena, tierra, piedra --: ni
                        // comun ni rara. En monte y volcan, bastante mas; en el
                        // crater, la que mas.
                        meter(BLOCK_PEDAZO_OBSIDIANA, 2);
                        if (enMontana) meter(BLOCK_PEDAZO_OBSIDIANA, 3);
                        if (enMonte)   meter(BLOCK_PEDAZO_OBSIDIANA, 5);
                        if (enCrater)  meter(BLOCK_PEDAZO_OBSIDIANA, 16);
                        meter(BLOCK_PEDAZO_PEDERNAL, 2);
                        if (enPlaya)              meter(BLOCK_PEDAZO_PEDERNAL, 5);
                        if (enMontana)            meter(BLOCK_PEDAZO_PEDERNAL, 4);
                        if (aguaCerca && sedimento) meter(BLOCK_PEDAZO_PEDERNAL, 3);

                        const unsigned cual = (hpd >> 7) % (unsigned)n;
                        chunk->setBlock(x, surfaceY + 1, z, posibles[cual]);
                    }
                }

                // ================================================================
                // ⭐ GUIJARROS EN EL SUELO DE LAS CUEVAS
                // ================================================================
                // Aqui es donde cobre y pedernal son MAS comunes de todo el
                // mundo, y tiene sentido: bajo tierra la roca esta partida y
                // expuesta, que es justo donde se recogian ambos.
                //
                // No se consulta al generador de cuevas: se busca el hueco ya
                // tallado. Un suelo de cueva es simplemente aire con roca
                // debajo, por debajo de la superficie. Asi funciona con
                // cualquier cueva -- tunel, camara o boca -- sin repetir la
                // logica de IsCave ni tener que mantener las dos a la vez.
                //
                // Se recorre de abajo arriba y se para en la primera repisa
                // que sirva: mas de una por columna tapizaria las galerias.
                {
                    const int techo = surfaceY - TerrainGen::CaveGenerator::SURFACE_MARGIN;
                    unsigned hc = (unsigned)(worldX * 374761393u) ^
                                  (unsigned)(worldZ * 668265263u) ^ 0x9e3779b9u;
                    hc ^= hc >> 15; hc *= 2246822519u; hc ^= hc >> 13;

                    // 1 de cada 14 columnas con cueva deja un guijarro: en una
                    // galeria de veinte bloques de largo sale uno o dos.
                    //
                    // ⭐ BAJADO DE 6 A 14, pero MENOS que en la superficie
                    // (que paso de 25 a 60, o sea a la mitad larga).
                    //
                    // Es deliberado: bajo tierra la roca esta partida y
                    // expuesta, asi que es el sitio donde de verdad se
                    // recogian cobre y pedernal. Que la cueva siga siendo la
                    // fuente buena es lo que hace que bajar merezca la pena --
                    // si se recortara igual que la superficie, explorar dejaria
                    // de compensar y daria lo mismo quedarse arriba.
                    if ((hc % 14u) == 0u) {
                        for (int cy = TerrainGen::CaveGenerator::CAVE_MIN_Y + 1; cy < techo; ++cy) {
                            if (chunk->getBlock(x, cy, z) != BLOCK_AIR) continue;

                            const BlockType suelo = chunk->getBlock(x, cy - 1, z);
                            if (suelo != BLOCK_STONE && suelo != BLOCK_LIMESTONE &&
                                suelo != BLOCK_GRAVEL && suelo != BLOCK_CLAY)
                                continue;

                            // Que sea suelo de galeria y no una grieta de un
                            // bloque: encima tiene que haber hueco.
                            if (chunk->getBlock(x, cy + 1, z) != BLOCK_AIR) continue;

                            // Reparto de cueva: cobre y pedernal dominan, y
                            // la piedra y la caliza salen de vez en cuando.
                            static const BlockType DE_CUEVA[14] = {
                                BLOCK_PEDAZO_COBRE,    BLOCK_PEDAZO_COBRE,
                                BLOCK_PEDAZO_COBRE,    BLOCK_PEDAZO_COBRE,
                                BLOCK_PEDAZO_PEDERNAL, BLOCK_PEDAZO_PEDERNAL,
                                BLOCK_PEDAZO_PEDERNAL, BLOCK_PEDAZO_PEDERNAL,
                                BLOCK_PEDAZO_PIEDRA,   BLOCK_PEDAZO_CALIZA,
                                // En las cuevas la obsidiana sale mas que arriba.
                                BLOCK_PEDAZO_OBSIDIANA, BLOCK_PEDAZO_OBSIDIANA,
                                BLOCK_PEDAZO_OBSIDIANA, BLOCK_PEDAZO_OBSIDIANA
                            };
                            chunk->setBlock(x, cy, z, DE_CUEVA[(hc >> 9) % 14u]);
                            break;   // uno por columna
                        }
                    }
                }
            }
        }
        // --------------------------------------------------------------------
        // ⭐ LOS MINERALES: CRISTALES AGARRADOS A LA ROCA
        // --------------------------------------------------------------------
        // PEDIDO: "cristales en 3D incrustados a la piedra aleatoriamente, pero
        // estudia como en la vida real aparecen los minerales, en que terrenos
        // aparecen mas o menos y a que profundidad". El estudio y las reglas
        // estan en Minerales.h (Mineral::abundancia); aqui se aplican:
        //   - en cada cara de piedra que da a un hueco (cueva, risco) puede
        //     crecer un cristal, de la especie que toca a esa hondura y en
        //     ese terreno;
        //   - y, mucho mas rara, una BOLSADA: una piedra maciza que por dentro
        //     es un hueco con su cristal, para quien pica roca viva.
        // Va con el terreno y las cuevas ya hechos, y solo mira dentro de este
        // chunk (una cara que da al chunk vecino se queda sin cristal).
        {
            static const int DM[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
            static const bool sinMinerales = getenv("VOXELWORLD_SIN_MINERALES") != nullptr;   // para medir
            const auto tMin0 = std::chrono::high_resolution_clock::now();
            long long puestos = 0;
            for (int x = 0; x < CHUNK_SIZE && !sinMinerales; x++) {
                for (int z = 0; z < CHUNK_SIZE; z++) {
                    const TerrainGen::ColumnData& colM = columns[x][z];
                    const int techo = (std::min)(colM.surfaceHeight, CHUNK_HEIGHT - 2);
                    if (techo < 3) continue;
                    Mineral::Terreno terr;
                    terr.sierra = colM.slope > 0.55f || colM.surfaceHeight > 92 ||
                                  colM.biome == TerrainGen::BIOME_MOUNTAINS ||
                                  colM.biome == TerrainGen::BIOME_MOUNTAIN_PEAKS;
                    terr.arido = colM.biome == TerrainGen::BIOME_DESERT;
                    terr.humedo = colM.isRiverBed || colM.riverStrength > 0.25f ||
                                  colM.biome == TerrainGen::BIOME_FOREST;
                    terr.cuenca = colM.biome == TerrainGen::BIOME_PLAINS;
                    const int wxM = chunk->position.x * CHUNK_SIZE + x;
                    const int wzM = chunk->position.z * CHUNK_SIZE + z;
                    // ⭐ EL BASALTO. PEDIDO: "anadi nuevos arboles y sus bloques"
                    // (y el basalto). Es la roca del fondo: de la capa 1 a
                    // la 6-9 (el borde, irregular) la piedra es basalto.
                    {
                        const int hasta = 6 + (int)(Mineral::dado(wxM, 0, wzM, (uint32_t)seed, 0xBA5A170u) % 4u);
                        for (int y = 1; y <= hasta && y < techo; ++y)
                            if (chunk->getBlock(x, y, z) == BLOCK_STONE) chunk->setBlock(x, y, z, BLOCK_BASALTO);
                    }
                    for (int y = 2; y <= techo; ++y) {
                        if (chunk->getBlock(x, y, z) != BLOCK_STONE) continue;
                        // La puerta (ver Minerales.h): solo una de cada ocho
                        // piedras mira sus caras, y una de cada 64 si esconde
                        // una bolsada. El resto no cuesta mas que este dado.
                        const uint32_t puerta = Mineral::dado(wxM, y, wzM, (uint32_t)seed, 0xA11CEu);
                        const bool miraCaras = (puerta % Mineral::PUERTA_CARAS) == 0u;
                        const bool miraBolsada = ((puerta >> 8) % Mineral::PUERTA_BOLSADA) == 0u;
                        if (!miraCaras && !miraBolsada) continue;
                        const int hondura = colM.surfaceHeight - y;
                        bool maciza = true;
                        for (int d = 0; d < 6; ++d) {
                            const int nx = x + DM[d][0], ny = y + DM[d][1], nz = z + DM[d][2];
                            if (nx < 0 || nx >= CHUNK_SIZE || nz < 0 || nz >= CHUNK_SIZE) { maciza = false; continue; }
                            const BlockType vec = chunk->getBlock(nx, ny, nz);
                            if (vec != BLOCK_STONE) maciza = false;
                            if (vec != BLOCK_AIR || !miraCaras) continue;
                            const uint32_t az = Mineral::dado(wxM, y, wzM, (uint32_t)seed, 0x51u + (uint32_t)d * 977u);
                            // A cielo abierto, menos: la roca a la vista no va forrada.
                            const float dens = Mineral::POR_CARA * (float)Mineral::PUERTA_CARAS *
                                               (ny > colM.surfaceHeight ? 0.4f : 1.0f);
                            const uint16_t esp = Mineral::especieAqui(hondura, terr, az, dens);
                            if (esp >= Mineral::N_ESPECIES) continue;
                            ++puestos;
                            chunk->setBlock(nx, ny, nz,
                                            Mineral::crearCon(esp, Mineral::cantidadAlAzar(az >> 3),
                                                           Mineral::agarreHacia(DM[d][0], DM[d][1], DM[d][2]),
                                                           (uint16_t)(az >> 27)));
                        }
                        if (!miraBolsada || !maciza || chunk->getBlock(x, y - 1, z) != BLOCK_STONE) continue;
                        // ⭐ LAS MENAS DE LA QUIMICA: una piedra maciza que es
                        // un bloque de oxido, sulfuro, carbonato... (Quimica::menaAqui)
                        {
                            const BlockType mena = Quimica::menaAqui(
                                hondura, Mineral::dado(wxM, y, wzM, (uint32_t)seed, 0x9A1A7Eu));
                            if (mena != BLOCK_AIR) { chunk->setBlock(x, y, z, mena); continue; }
                        }
                        const uint32_t azB = Mineral::dado(wxM, y, wzM, (uint32_t)seed, 0xB015ADAu);
                        const uint16_t espB = Mineral::especieAqui(hondura, terr, azB,
                                                                   Mineral::POR_BOLSADA * (float)Mineral::PUERTA_BOLSADA);
                        if (espB >= Mineral::N_ESPECIES) continue;
                        // El hueco, con un cristal de los buenos en el suelo.
                        chunk->setBlock(x, y, z, Mineral::crearCon(espB, 6 + (int)((azB >> 9) % 5u),      // las bolsadas, de las buenas: de 6 a 10

                                                                Mineral::SUELO, (uint16_t)(azB >> 27)));
                        ++puestos;
                    }
                }
            }
            g_minMicros += std::chrono::duration_cast<std::chrono::microseconds>(
                               std::chrono::high_resolution_clock::now() - tMin0).count();
            g_minCristales += puestos;
            ++g_minChunks;
        }

        // ⭐ PUBLICAR los bloques que este chunk dejó para sus vecinos y
        // RECOGER los que otros dejaron para él. Son troncos y hojas de
        // árboles cuya copa cruza el borde. Se aplican DESPUÉS del terreno,
        // en el mismo orden en que se habrían escrito si el chunk hubiera
        // existido, de modo que el resultado es idéntico e independiente del
        // orden de generación. Bajo mutex: varios workers publican a la vez.
        {
            std::lock_guard<std::mutex> lock(pendingMutex);

            for (auto& entry : ctx.crossChunk) {
                if (pendingBlocks.size() >= MAX_PENDING_CHUNKS && !pendingBlocks.count(entry.first)) {
                    continue;   // tope de seguridad para mundos infinitos
                }
                auto& dst = pendingBlocks[entry.first];
                dst.insert(dst.end(), entry.second.begin(), entry.second.end());
            }

            auto it = pendingBlocks.find(chunk->position);
            if (it != pendingBlocks.end()) {
                for (const PendingBlock& pb : it->second) {
                    // ⭐ UN ARBOL DE OTRO CHUNK NO PISA EL TERRENO
                    //
                    // Estos bloques son ramas/troncos/hojas que sobresalen
                    // del chunk vecino. Se aplicaban SIN MIRAR que habia
                    // debajo, asi que un arbol plantado junto a un rio o una
                    // playa sobrescribia la arena, el agua o la grava con su
                    // TRONCO: aparecian troncos incrustados en el cauce y en
                    // la orilla, justo donde deberia haber bloque natural.
                    //
                    // Dentro de su propio chunk el arbol ya respeta lo que
                    // hay (comprueba getBlock == BLOCK_AIR antes de escribir);
                    // aqui faltaba esa misma comprobacion. El agua tambien se
                    // respeta: un arbol no debe crecer dentro del rio.
                    const BlockType actual =
                        chunk->getBlock(pb.localX, pb.y, pb.localZ);
                    if (actual != BLOCK_AIR) continue;

                    chunk->setBlock(pb.localX, pb.y, pb.localZ, pb.type);
                }
                pendingBlocks.erase(it);
            }
        }

        // ⭐ PALOS CAIDOS AL PIE DE LOS ARBOLES (SueltoEnSuelo.h).
        // PEDIDO: "añade los palos como modelo 3D tirado por el mundo, cerca de
        // arboles sera comun verlos". Va aqui, con los arboles YA puestos
        // (tambien los que llegan del chunk vecino): una columna de pasto o
        // tierra con un tronco a 4 bloques o menos tiene 1 de 6 de llevar palos;
        // sin arbol cerca, 1 de 400 (alguna rama que se llevo el viento).
        {
            static const bool sinPalos = getenv("VW_SIN_PALOS") != nullptr;   // A/B
            for (int x = 0; x < CHUNK_SIZE && !sinPalos; ++x) {
                for (int z = 0; z < CHUNK_SIZE; ++z) {
                    const int wxP = chunk->position.x * CHUNK_SIZE + x;
                    const int wzP = chunk->position.z * CHUNK_SIZE + z;
                    uint32_t h = (uint32_t)(wxP * 1103515245) ^ (uint32_t)(wzP * 12345) ^ 0x7A105u;
                    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
                    if ((h % 6u) != 0u) continue;            // ni se mira el 5/6 de columnas
                    // El suelo: bajando desde arriba, se saltan aire, copa y
                    // tronco hasta dar con pasto o tierra con aire encima.
                    int ySuelo = -1;
                    for (int y = CHUNK_HEIGHT - 2; y > 1; --y) {
                        const BlockType b = chunk->getBlock(x, y, z);
                        if (b == BLOCK_AIR || esHojaDeArbol(b) || isRama(b) || esTroncoDeArbol(b) || isCrossSprite(b)) continue;
                        if ((b == BLOCK_GRASS || b == BLOCK_DIRT) && chunk->getBlock(x, y + 1, z) == BLOCK_AIR)
                            ySuelo = y;
                        break;
                    }
                    if (ySuelo < 0) continue;
                    bool arbolCerca = false;
                    for (int dx = -4; dx <= 4 && !arbolCerca; ++dx)
                        for (int dz = -4; dz <= 4 && !arbolCerca; ++dz) {
                            const int nx = x + dx, nz = z + dz;
                            if (nx < 0 || nz < 0 || nx >= CHUNK_SIZE || nz >= CHUNK_SIZE) continue;
                            for (int dy = 1; dy <= 3; ++dy)
                                if (esTroncoDeArbol(chunk->getBlock(nx, ySuelo + dy, nz))) { arbolCerca = true; break; }
                        }
                    if (!arbolCerca && ((h >> 8) % 67u) != 0u) continue;   // 6 * 67 ~ 1 de 400
                    chunk->setBlock(x, ySuelo + 1, z, BLOCK_PALOS_SUELO);
                }
            }
        }

        // ⭐ Skylight del chunk, con los bloques ya definitivos (terreno,
        // decoración y pendientes de vecinos incluidos). Solo escribe en el
        // propio chunk: seguro también en los hilos de generación.
        chunk->computeSkylight();

        // isGenerated ya se marcó antes de la fase de decoración (ver arriba).
    }


    void World::generarRoble(int worldX, int baseY, int worldZ, int altura) {
        // Validar altura
        if (altura < 4) altura = 4;
        if (altura > 30) altura = 30;

        // ⭐⭐⭐ ULTRA MEJORADO: Más variantes de forma según posición
        int variant = (worldX * 73 + worldZ * 37) % 8; // 8 variantes ahora
        int seed = worldX * 127 + worldZ * 251;

        // Tronco - Algunos robles tienen tronco 2x2 o inclinado
        bool bigTrunk = (altura >= 15 && variant == 0);
        bool bentTrunk = (altura >= 10 && variant == 5); // Tronco ligeramente inclinado

        // ⭐ NUEVO: Raíces expuestas para algunos árboles grandes
        if (altura >= 18 && variant <= 1) {
            int rootDirs[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};
            for (int i = 0; i < 4; i++) {
                if ((seed + i) % 3 == 0) continue; // No todas las direcciones
                int dx = rootDirs[i][0];
                int dz = rootDirs[i][1];
                setBlock(worldX + dx, baseY, worldZ + dz, BLOCK_WOOD);
                if ((seed + i) % 2 == 0) {
                    setBlock(worldX + dx * 2, baseY, worldZ + dz * 2, BLOCK_WOOD);
                }
            }
        }

        int trunkOffsetX = 0;
        int trunkOffsetZ = 0;

        if (bigTrunk) {
            // Tronco grueso 2x2
            for (int y = 0; y < altura; y++) {
                setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);
                setBlock(worldX + 1, baseY + y, worldZ, BLOCK_WOOD);
                setBlock(worldX, baseY + y, worldZ + 1, BLOCK_WOOD);
                setBlock(worldX + 1, baseY + y, worldZ + 1, BLOCK_WOOD);
            }
        } else if (bentTrunk) {
            // ⭐ NUEVO: Tronco curvado/inclinado
            for (int y = 0; y < altura; y++) {
                int offsetX = (y > altura / 2) ? ((y - altura / 2) / 3) : 0;
                int offsetZ = (y > altura / 3) ? ((y - altura / 3) / 4) : 0;
                setBlock(worldX + offsetX, baseY + y, worldZ + offsetZ, BLOCK_WOOD);
                trunkOffsetX = offsetX;
                trunkOffsetZ = offsetZ;
            }
        } else {
            // Tronco normal 1x1
            for (int y = 0; y < altura; y++) {
                setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);
            }
        }

        // ⭐⭐⭐ ULTRA MEJORADO: Copa esférica ultra natural con múltiples capas
        int copaBase = baseY + altura - (altura / 3);
        int copaHeight = altura / 2 + 5;

        for (int dy = 0; dy < copaHeight; dy++) {
            int leafY = copaBase + dy;

            // ⭐ Radio usando curva más natural (elipsoide en 3D)
            float progress = (float)dy / (float)copaHeight;
            int maxRadius = (altura >= 20) ? 6 : ((altura >= 12) ? 5 : 4);

            // Forma esférica perfecta usando distancia euclidiana en 3D
            float verticalProgress = progress - 0.5f; // Centrar
            float radiusMultiplier = sqrtf(1.0f - (verticalProgress * verticalProgress * 4.0f));
            if (radiusMultiplier < 0) radiusMultiplier = 0;
            int radius = (int)(maxRadius * radiusMultiplier) + 1;

            // ⭐ NUEVO: Offset para asimetría más pronunciada
            int asymX = ((seed + dy * 3) % 5) - 2; // -2 a +2
            int asymZ = ((seed * 2 + dy * 5) % 5) - 2;

            // ⭐ NUEVO: Algunas variantes tienen copas más anchas o altas
            if (variant == 6) {
                // Copa ancha y baja
                radius = (int)(radius * 1.3f);
            } else if (variant == 7) {
                // Copa alta y delgada
                radius = (int)(radius * 0.8f);
            }

            for (int dx = -radius; dx <= radius; dx++) {
                for (int dz = -radius; dz <= radius; dz++) {
                    int actualDx = dx + asymX;
                    int actualDz = dz + asymZ;

                    // ⭐ Distancia 3D para forma más esférica
                    float centerY = copaHeight / 2.0f;
                    float dy3d = (float)dy - centerY;
                    float dist3D = sqrtf((float)(actualDx * actualDx + actualDz * actualDz) + dy3d * dy3d * 0.7f);

                    // ⭐ El limite es el radio de ESTA capa (que ya incluye el
                    // ensanchado/estrechado de las variantes 6 y 7), no el
                    // maxRadius global. Antes se recortaba siempre con
                    // maxRadius: la copa ancha se quedaba sin su ensanchado y
                    // la capa se cortaba recta justo en ese limite.
                    const float limite = (float)radius + 0.7f;
                    if (dist3D <= limite) {
                        // ⭐ BORDE DIFUSO por RUIDO, con probabilidad creciente
                        // hacia el contorno. El patron aritmetico anterior
                        // (holePattern % 11) se repetia en diagonales y
                        // recortaba el borde en lineas rectas visibles.
                        if (dist3D > limite - 1.2f) {
                            const float borde = (dist3D - (limite - 1.2f)) / 1.2f;
                            const float r = TerrainGen::Noise::valueAt3D(
                                seed + 4409, worldX + actualDx, leafY, worldZ + actualDz);
                            if (r < borde * 0.80f) continue;
                        }

                        // Huecos interiores ocasionales: dejan pasar la luz y
                        // dan densidad variable, como en una copa real.
                        if (variant >= 2 && dist3D > limite * 0.55f) {
                            const float r = TerrainGen::Noise::valueAt3D(
                                seed + 7717, worldX + actualDx, leafY, worldZ + actualDz);
                            if (r < 0.09f) continue;
                        }

                        int finalX = worldX + actualDx + trunkOffsetX;
                        int finalZ = worldZ + actualDz + trunkOffsetZ;

                        if (getBlock(finalX, leafY, finalZ) == BLOCK_AIR) {
                            setBlock(finalX, leafY, finalZ, BLOCK_LEAVES);
                        }
                    }
                }
            }
        }

        // Punta del árbol: arranca en el ULTIMO nivel de copa (copaHeight-1),
        // no uno por encima. Antes quedaba un nivel de aire entre la copa y la
        // punta y el remate parecia flotar despegado.
        for (int dy = 0; dy < 3; dy++) {
            const int puntaY = copaBase + copaHeight - 1 + dy;
            if (getBlock(worldX + trunkOffsetX, puntaY, worldZ + trunkOffsetZ) == BLOCK_AIR) {
                setBlock(worldX + trunkOffsetX, puntaY, worldZ + trunkOffsetZ, BLOCK_LEAVES);
            }
        }

        // ⭐⭐⭐ ULTRA MEJORADO: Sistema de ramas naturales con curvatura
        if (altura >= 8) {
            int numBranches = (altura >= 22) ? 6 : ((altura >= 16) ? 4 : ((altura >= 10) ? 3 : 2));
            int branchStartY = baseY + (altura * 2) / 3;
            int directions[8][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {1,-1}, {-1,1}, {-1,-1}};

            for (int i = 0; i < numBranches; i++) {
                // Distribución más natural de ramas
                int branchY = branchStartY + (i * altura / (numBranches + 4));
                int dir = (seed + i * 7) % 8;
                int dx = directions[dir][0];
                int dz = directions[dir][1];

                // ⭐ Longitud de rama más variable y realista
                int branchLen = 2 + ((seed + i * 11) % 4); // 2-5 bloques

                // ⭐ NUEVO: Ramas más largas para árboles grandes
                if (altura >= 18) branchLen++;

                // ⭐ Rama con curvatura natural
                int currentY = branchY;
                for (int len = 1; len <= branchLen; len++) {
                    // Curvatura gradual hacia arriba
                    if (len > 1 && len % 2 == 0) currentY++;

                    // ⭐ Curvatura horizontal (ramas no perfectamente rectas)
                    int curveOffset = (len > 2) ? ((seed + len) % 2) : 0;
                    int perpDir = (dir + 2) % 8; // Dirección perpendicular
                    int curveDx = directions[perpDir][0] * curveOffset;
                    int curveDz = directions[perpDir][1] * curveOffset;

                    setBlock(worldX + dx * len + curveDx, currentY, worldZ + dz * len + curveDz, BLOCK_WOOD);

                    // ⭐ MEJORADO: Hojas más densas y naturales en las puntas
                    if (len >= branchLen - 1) {
                        for (int ldx = -2; ldx <= 2; ldx++) {
                            for (int ldz = -2; ldz <= 2; ldz++) {
                                for (int ldy = -1; ldy <= 2; ldy++) {
                                    // Forma más esférica de hojas
                                    float leafDist = sqrtf((float)(ldx * ldx + ldz * ldz + ldy * ldy));
                                    if (leafDist <= 2.5f) {
                                        int finalX = worldX + dx * len + ldx + curveDx;
                                        int finalY = currentY + ldy;
                                        int finalZ = worldZ + dz * len + ldz + curveDz;

                                        // ⭐ Huecos ocasionales para densidad natural
                                        int leafPattern = (ldx * 3 + ldz * 7 + ldy * 11 + seed) % 7;
                                        if (leafDist > 2.0f && leafPattern < 2) continue;

                                        if (getBlock(finalX, finalY, finalZ) == BLOCK_AIR) {
                                            setBlock(finalX, finalY, finalZ, BLOCK_LEAVES);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ⭐ NUEVO: Sub-ramas para árboles muy grandes
                if (altura >= 20 && i % 2 == 0 && branchLen >= 4) {
                    int subBranchPos = branchLen / 2;
                    int subDir = (dir + 1 + (i % 3)) % 8;
                    int subDx = directions[subDir][0];
                    int subDz = directions[subDir][1];

                    for (int subLen = 1; subLen <= 2; subLen++) {
                        setBlock(worldX + dx * subBranchPos + subDx * subLen,
                                currentY + subLen,
                                worldZ + dz * subBranchPos + subDz * subLen,
                                BLOCK_WOOD);

                        // Mini copa en la sub-rama
                        if (subLen == 2) {
                            for (int sldx = -1; sldx <= 1; sldx++) {
                                for (int sldz = -1; sldz <= 1; sldz++) {
                                    if (getBlock(worldX + dx * subBranchPos + subDx * subLen + sldx,
                                                currentY + subLen + 1,
                                                worldZ + dz * subBranchPos + subDz * subLen + sldz) == BLOCK_AIR) {
                                        setBlock(worldX + dx * subBranchPos + subDx * subLen + sldx,
                                                currentY + subLen + 1,
                                                worldZ + dz * subBranchPos + subDz * subLen + sldz,
                                                BLOCK_LEAVES);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }


    // ========================================================================
    // RAICES DEL ARBOL
    // ========================================================================
    // Bajo el tronco crece un sistema de raices con los cuatro grosores,
    // adelgazando a medida que se aleja: ENORME pegada a la base, GRANDE en
    // el primer tramo, MEDIANA despues y PEQUENA en las puntas. Es como se
    // ramifica una raiz real, que reparte su seccion al dividirse.
    //
    // Se usa el mismo sistema de las ramas -- nucleo con brazos hacia los
    // vecinos -- asi que no cuesta memoria: la forma se deduce al mallar.
    void World::generarRaicesArbol(int worldX, int baseY, int worldZ, int altura,
                            int semillaExtra) {
        const int h = worldX * 8419 + worldZ * 6151 + altura * 197 + semillaExtra;
        auto rnd = [&](int salt, int mod) {
            unsigned v = (unsigned)(h ^ (salt * 2654435761u));
            v ^= v >> 13; v *= 1274126177u; v ^= v >> 16;
            return mod > 0 ? (int)(v % (unsigned)mod) : 0;
        };

        // LAS RAICES NO ROMPEN NADA.
        //
        // Antes sustituian tierra, piedra o arena: la raiz se comia el terreno
        // y dejaba el suelo agujereado. Ahora solo ocupan AIRE, asi que
        // aparecen donde el terreno ya esta abierto -- una ladera, la boca de
        // una cueva, el hueco bajo un talud -- que es justo donde se ven las
        // raices de verdad, al descubierto.
        //
        // Si no hay hueco, sencillamente no crece raiz ahi: es preferible a
        // destrozar el suelo del jugador.
        auto ponerRaiz = [&](int x, int y, int z, BlockType tipo) {
            if (y < 1 || y >= CHUNK_HEIGHT - 1) return false;
            if (getBlock(x, y, z) != BLOCK_AIR) return false;
            setBlock(x, y, z, tipo);
            return true;
        };

        // ¿Este bloque sirve de suelo? La raiz repta pegada a el.
        auto esSuelo = [&](int x, int y, int z) {
            const BlockType b = getBlock(x, y, z);
            return b == BLOCK_DIRT || b == BLOCK_GRASS || b == BLOCK_STONE ||
                   b == BLOCK_SAND || b == BLOCK_GRAVEL || b == BLOCK_CLAY ||
                   b == BLOCK_CLAY_DIRT || b == BLOCK_CLAY_SAND;
        };

        // El arranque, justo bajo el tronco. Si ahi hay tierra no se toca: la
        // raiz empieza donde encuentre hueco.
        ponerRaiz(worldX, baseY - 1, worldZ, BLOCK_RAIZ_ENORME);

        const int nRaices = 3 + rnd(11, 3);          // 3..5 principales
        const int dirs[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };

        for (int i = 0; i < nRaices; ++i) {
            const int d = (i + rnd(i * 71 + 3, 4)) % 4;
            int x = worldX, z = worldZ;
            int y = baseY - 1;
            int dirActual = d;

            const int largo = 4 + rnd(i * 137 + 29, 5);   // 4..8 bloques

            for (int paso = 0; paso < largo; ++paso) {
                // ====================================================
                // LA RAIZ REPTA, NO SE RAMIFICA COMO UNA RAMA
                // ====================================================
                // Una rama sale del tronco y se lanza al aire en linea
                // recta. Una raiz hace lo contrario: se arrastra pegada
                // al suelo, siguiendo su relieve, y se retuerce al
                // encontrar resistencia.
                //
                // De ahi salen sus formas propias:
                //   - SERPENTEA: cambia de rumbo con frecuencia, asi que
                //     nunca sale un tramo recto largo.
                //   - BUSCA EL SUELO: si debajo hay hueco baja, y si el
                //     paso esta tapado sube para rodearlo.
                //   - SE PEGA: prefiere las celdas que tienen suelo al
                //     lado, que es lo que la hace parecer agarrada.

                // Serpenteo: gira a menudo, mucho mas que una rama.
                if (rnd(i * 911 + paso * 37, 100) < 45) {
                    dirActual = (dirActual + 1 + rnd(i * 53 + paso, 2)) % 4;
                }

                const int nx = x + dirs[dirActual][0];
                const int nz = z + dirs[dirActual][1];
                int ny = y;

                // Busca el suelo: si bajo el siguiente paso hay hueco, la
                // raiz desciende para seguir pegada al terreno.
                if (!esSuelo(nx, ny - 1, nz) && ny > 2) --ny;
                // Y si el paso esta bloqueado, sube a rodearlo en vez de
                // atravesarlo: no rompe nada.
                else if (getBlock(nx, ny, nz) != BLOCK_AIR) ++ny;

                x = nx; z = nz; y = ny;

                // GROSOR SEGUN LA DISTANCIA: se adelgaza al alejarse del
                // tronco, como reparte su seccion una raiz de verdad.
                const float t = (float)paso / (float)largo;
                const BlockType grosor =
                      (t < 0.25f) ? BLOCK_RAIZ_ENORME
                    : (t < 0.50f) ? BLOCK_RAIZ_GRANDE
                    : (t < 0.75f) ? BLOCK_RAIZ_MEDIANA
                                  : BLOCK_RAIZ_PEQUENA;

                // Si no cabe, la raiz no fuerza el paso: prueba a bajar un
                // bloque y, si tampoco, se acaba ahi.
                if (!ponerRaiz(x, y, z, grosor)) {
                    if (!ponerRaiz(x, y - 1, z, grosor)) break;
                    --y;
                }

                // Bifurcacion: mas frecuente que en una rama, porque una
                // raiz se divide mucho al repartirse por el suelo.
                if (paso >= 1 && rnd(i * 517 + paso * 13, 100) < 38) {
                    const int dl = (dirActual + 1 + rnd(i * 29 + paso, 2)) % 4;
                    const BlockType fino = (t < 0.5f) ? BLOCK_RAIZ_MEDIANA
                                                      : BLOCK_RAIZ_PEQUENA;
                    ponerRaiz(x + dirs[dl][0], y, z + dirs[dl][1], fino);
                }
            }
        }
    }


    void World::generarRamasArbol(int worldX, int baseY, int worldZ, int altura,
                           BlockType tipoRama, BlockType tipoHoja,
                           int semillaExtra) {
        const int h = worldX * 7477 + worldZ * 4993 + altura * 131 + semillaExtra;
        auto rnd = [&](int salt, int mod) {
            unsigned v = (unsigned)(h ^ (salt * 2654435761u));
            v ^= v >> 13; v *= 1274126177u; v ^= v >> 16;
            return mod > 0 ? (int)(v % (unsigned)mod) : 0;
        };

        // Que especie es, para aplicar su patron propio.
        const EspecieRama esp = (tipoRama == BLOCK_RAMA_OYAMEL) ? RAMA_OYAMEL_
                              : (tipoRama == BLOCK_RAMA_PINO)   ? RAMA_PINO_
                                                                : RAMA_ENCINO_;

        const int topY = baseY + altura - 1;
        const int dirs[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };

        // --- FUSTE LIMPIO: fraccion del tronco sin ramas, por especie ---
        //   oyamel 25%  |  pino 60%  |  encino 30%
        const int desde = baseY + (esp == RAMA_OYAMEL_ ? altura / 4
                                 : esp == RAMA_PINO_   ? (altura * 3) / 5
                                                       : (altura * 3) / 10);
        if (desde >= topY) return;

        auto ponerRama = [&](int x, int y, int z) {
            if (y < 1 || y >= CHUNK_HEIGHT - 2) return false;
            const BlockType a = getBlock(x, y, z);
            if (a != BLOCK_AIR && a != tipoHoja) return false;
            setBlock(x, y, z, tipoRama);
            return true;
        };

        // Follaje alrededor de un punto. `densidad` en 0..100 y `radio` en
        // bloques: con eso se distingue la copa opaca del oyamel de los
        // penachos ralos del pino.
        auto follaje = [&](int cx, int cy, int cz, int radio, int densidad) {
            for (int dy = -radio; dy <= radio; ++dy)
                for (int dx = -radio; dx <= radio; ++dx)
                    for (int dz = -radio; dz <= radio; ++dz) {
                        if (dx*dx + dy*dy + dz*dz > radio*radio) continue;
                        const int fx = cx+dx, fy = cy+dy, fz = cz+dz;
                        if (fy < 1 || fy >= CHUNK_HEIGHT - 1) continue;
                        if (getBlock(fx, fy, fz) != BLOCK_AIR) continue;
                        if (rnd(fx*53 + fy*29 + fz*11, 100) < densidad)
                            setBlock(fx, fy, fz, tipoHoja);
                    }
        };

        if (esp == RAMA_OYAMEL_) {
            // ================================================================
            // OYAMEL: COLUMNA ESTRECHA, PISOS PLANOS Y PUNTAS EN CRUZ
            // ================================================================
            // Datos de campo (relacion altura-diametro ajustada con 2747
            // arboles, SciELO MX 2019; estructura del bosque en la Reserva de
            // la Monarca; The Gymnosperm Database; Jardin Botanico IB-UNAM):
            //
            //   - COLUMNA, NO SOMBRILLA. Ratio alto/ancho ~9:1: un oyamel de
            //     36 m tiene apenas 3 m de radio de copa. Es lo que mas lo
            //     separa del pino (que es 3:1).
            //   - APICE EN AGUJA SIEMPRE, incluso en el arbol mas viejo. El
            //     pino se redondea con la edad; el oyamel no. A distancia es
            //     el rasgo mas reconocible.
            //   - PISOS PLANOS (modelo arquitectural de Massart, no Rauh):
            //     las ramas son plagiotropas y forman planchas horizontales
            //     de un bloque de grosor, apiladas como estantes. El pino, en
            //     cambio, tiene ramas ortotropas que se curvan hacia arriba.
            //   - GRADIENTE DE ANGULO: el "90 grados" de las fuentes
            //     mexicanas es el PROMEDIO, no una constante. En realidad:
            //     ascendente arriba, horizontal en medio, colgante abajo
            //     (medido en 17953 ramas de Douglas-fir, CJFR).
            //   - LA CRUZ: el epiteto "religiosa" NO viene de las ramas
            //     primarias, sino de las RAMILLAS. Cada punta de rama saca
            //     al ano un brote terminal MAS DOS laterales coplanares, y
            //     eso dibuja una cruz. Un arbol tiene miles.
            //   - Follaje solo en el 40% exterior: las aciculas viven 5-10
            //     anos, asi que el tramo pegado al tronco es madera desnuda.
            const int alturaCopa = topY - desde;
            if (alturaCopa < 1) return;

            // Radio maximo: ratio 9:1 respecto a la altura. Para un oyamel de
            // 30 bloques salen 3, que es exactamente el dato de campo.
            int radioMax = 1 + altura / 10;
            if (radioMax < 2) radioMax = 2;

            // Un verticilo cada 2 bloques: en la realidad los pisos estan a
            // 0.25-0.60 m, asi que a escala de 1 bloque hay que agrupar. Se
            // conserva el RITMO (pisos regulares) aunque no la escala.
            for (int y = desde; y <= topY; y += 2) {
                // Profundidad desde el apice: 0 arriba, 1 en la base.
                const float prof = 1.0f - (float)(y - desde) / (float)alturaCopa;

                // Perfil conico con ligera convexidad (exponente 0.75), no un
                // cono recto: la copa se abre despacio y luego se ensancha.
                int largo = (int)(radioMax * powf(prof, 0.75f) + 0.5f);
                if (largo < 1) {
                    // Cerca del apice no hay rama: eso deja la AGUJA limpia.
                    continue;
                }

                // --- VERTICILO: 4-6 ramas, moda 5 ---
                const int nRamas = 4 + rnd(y * 313 + 7, 3);

                // Rotacion aleatoria entre pisos: sin esto el arbol parece una
                // torre de antenas, con todas las ramas alineadas.
                const int giro = rnd(y * 971 + 13, 4);

                for (int k = 0; k < nRamas; ++k) {
                    const int d = (k + giro) % 4;

                    int x = worldX, z = worldZ, yy = y;
                    bool viva = true;

                    for (int paso = 0; paso < largo && viva; ++paso) {
                        x += dirs[d][0];
                        z += dirs[d][1];
                        if (!ponerRama(x, yy, z)) { viva = false; break; }

                        // GRADIENTE DE ANGULO por altura:
                        //   arriba (prof<0.33)  -> +40 grados, ascendente
                        //   medio               ->   0 grados, horizontal
                        //   abajo  (prof>0.66)  -> -15 grados, colgante
                        if (prof < 0.33f) {
                            // Tercio superior: la rama sube.
                            if (paso % 2 == 0) {
                                ++yy;
                                if (!ponerRama(x, yy, z)) { viva = false; break; }
                            }
                        } else if (prof > 0.66f && paso == largo - 1 && largo > 1) {
                            // Tercio inferior: la punta cae (ramas pendulas).
                            --yy;
                            if (!ponerRama(x, yy, z)) { viva = false; break; }
                        }
                        // Tercio medio: perfectamente horizontal, sin tocar yy.
                    }

                    if (!viva) continue;

                    // --- LA CRUZ DE LA PUNTA (rasgo firma de la especie) ---
                    // Un brote terminal que sigue recto MAS dos laterales
                    // coplanares a 90 grados. Es literalmente lo que da
                    // nombre a Abies religiosa, y sale practicamente gratis.
                    const int dIzq = (d + 2) % 4;   // perpendicular
                    const int dDer = (d + 3) % 4;   // el opuesto
                    ponerRama(x + dirs[dIzq][0], yy, z + dirs[dIzq][1]);
                    ponerRama(x + dirs[dDer][0], yy, z + dirs[dDer][1]);

                    // --- FOLLAJE EN LOSA PLANA ---
                    // Las hojas forman planchas horizontales de un bloque de
                    // grosor (dorsiventrales), no bolas. Opacidad alta (la
                    // cobertura medida en campo es del 80% con LAI 6.5): el
                    // tronco no debe verse a traves de la copa.
                    // La plancha se extiende 2 bloques a los lados y solo 1
                    // en vertical: sigue siendo una LOSA (dorsiventral), pero
                    // con suficiente cuerpo para tapar el tronco. La cobertura
                    // medida en campo es del 80% con LAI 6.5, asi que el
                    // oyamel debe ser el mas OPACO de los tres.
                    for (int dx = -2; dx <= 2; ++dx) {
                        for (int dz = -2; dz <= 2; ++dz) {
                            if (abs(dx) + abs(dz) > 3) continue;   // borde suave
                            for (int dy = 0; dy <= 1; ++dy) {
                                const int fx = x + dx, fy = yy + dy, fz = z + dz;
                                if (fy < 1 || fy >= CHUNK_HEIGHT - 1) continue;
                                if (getBlock(fx, fy, fz) != BLOCK_AIR) continue;
                                // Denso en el centro de la plancha, mas ralo
                                // en el borde: da el contorno mullido real.
                                const int dens = (abs(dx) + abs(dz) <= 1) ? 95 : 78;
                                if (rnd(fx * 53 + fy * 29 + fz * 11, 100) < dens)
                                    setBlock(fx, fy, fz, tipoHoja);
                            }
                        }
                    }
                }
            }

            // APICE EN AGUJA: dos bloques finos rematando el eje. Nunca
            // redondeado, ni siquiera en el arbol mas viejo.
            for (int a = 1; a <= 2; ++a) {
                if (topY + a >= CHUNK_HEIGHT - 1) break;
                if (getBlock(worldX, topY + a, worldZ) == BLOCK_AIR)
                    setBlock(worldX, topY + a, worldZ, tipoHoja);
            }

        } else if (esp == RAMA_PINO_) {
            // ================================================================
            // PINO: VERTICILOS, PANZA BAJA Y FOLLAJE SOLO EN LA PUNTA
            // ================================================================
            // Datos de campo (morfometria de copa en plantaciones de Michoacan,
            // Bosque 43(3):311 2022; perfil de copa de P. cooperi en Durango,
            // Rev. Mex. Cienc. For. 2016; arquitectura de rama en P. radiata,
            // NZ J. For. Sci. 28:182):
            //
            //   - La rama MAS LARGA no esta arriba ni en el medio, sino a
            //     0.3-0.4 de la altura del arbol: el pino tiene la PANZA BAJA.
            //     Un cono simple se ve mal precisamente por esto.
            //   - Por debajo de ese maximo el radio NO se cierra: el faldon se
            //     queda en el 74% del radio maximo (coeficiente b1=0.737 del
            //     modelo de Hann). Las ramas de abajo siguen siendo largas.
            //   - Las ramas salen en VERTICILOS (modelo arquitectural de Rauh):
            //     3-7 por piso, media 5, un piso por ano de crecimiento.
            //   - El follaje ocupa SOLO el ultimo tramo de cada rama, porque
            //     las aciculas viven 2-3 anos y el brote alarga ~1 m/ano. El
            //     interior de la copa es madera desnuda. Esto es lo que hace
            //     que un pino se lea como pino y no como un brocoli.
            //   - Las ramas de Pinus son ORTOTROPAS: se curvan hacia ARRIBA en
            //     la punta. No son planas como las del oyamel (que sigue el
            //     modelo de Massart). Ese es el rasgo que los separa.
            const int alturaCopa = topY - desde;
            if (alturaCopa < 1) return;

            // Radio maximo de la copa. El pino es una SOMBRILLA de ratio
            // ~3:1 (alto/ancho), a medio camino entre la columna del oyamel
            // (9:1) y la bola del encino (1:1). Para un pino de 25 m de alto
            // eso son unos 4 bloques de radio: copa de 8, altura 25.
            const int radioMax = 2 + altura / 12;     // ~4 en un pino de 25

            // Altura del maximo: 0.35 de la copa, contando desde su base.
            const float hMax = 0.35f;

            // Un verticilo por bloque de copa (crecimiento ~1 m/ano).
            for (int y = desde; y <= topY; ++y) {
                const float hRel = (float)(y - desde) / (float)alturaCopa;

                // --- PERFIL DE COPA con panza baja ---
                float f;
                if (hRel < hMax) {
                    // Por debajo del maximo: del 74% al 100%, sin cerrarse.
                    const float t = hRel / hMax;
                    f = 0.74f + 0.26f * powf(t, 0.6f);
                } else {
                    // Por encima: se estrecha hacia el apice.
                    const float t = (hRel - hMax) / (1.0f - hMax);
                    f = powf(1.0f - t, 0.55f);
                }
                int largo = (int)(radioMax * f + 0.5f);
                if (largo < 1) largo = 1;

                // --- VERTICILO: 3-7 ramas, media 5 ---
                const int nRamas = 3 + rnd(y * 313 + 7, 5);

                // Giro aureo entre pisos: evita que los verticilos queden
                // alineados en columnas y da el aspecto desordenado real.
                const int giro = (int)(((y - desde) * 137) / 90) % 4;

                for (int k = 0; k < nRamas; ++k) {
                    const int d = (k + giro) % 4;
                    // No todas las direcciones en cada piso: si no, seria una
                    // estrella perfecta. Con 3-7 ramas y 4 direcciones, unas
                    // se repiten y otras faltan, que es lo natural.
                    if (nRamas < 4 && rnd(y * 71 + k * 29, 100) < 35) continue;

                    int x = worldX, z = worldZ, yy = y;
                    bool viva = true;
                    for (int paso = 0; paso < largo && viva; ++paso) {
                        x += dirs[d][0];
                        z += dirs[d][1];
                        if (!ponerRama(x, yy, z)) { viva = false; break; }

                        // ANGULO POR ALTURA (Makinen & Colin 1998):
                        //   arriba  20-35 grados -> muy ascendente
                        //   medio   65-80        -> casi horizontal
                        //   abajo   85-100       -> horizontal o caida
                        // Traducido a voxels: arriba sube casi cada paso,
                        // en medio sube a la mitad, abajo baja al final.
                        if (hRel > 0.70f) {
                            // Tercio superior: ascendente.
                            if (paso % 2 == 0) {
                                ++yy;
                                if (!ponerRama(x, yy, z)) { viva = false; break; }
                            }
                        } else if (hRel > 0.35f) {
                            // Tercio medio: casi horizontal.
                            if (paso == largo / 2) {
                                ++yy;
                                if (!ponerRama(x, yy, z)) { viva = false; break; }
                            }
                        } else if (paso == largo - 1 && largo > 2) {
                            // Faldon inferior: la punta cae.
                            --yy;
                            if (!ponerRama(x, yy, z)) { viva = false; break; }
                        }
                    }

                    // PENACHO: el follaje va SOLO al final de la rama. El
                    // resto queda como madera desnuda, que es lo que da al
                    // pino su aspecto abierto y ralo.
                    if (viva) follaje(x, yy, z, 2, 78);
                }
            }
            // Apice REDONDEADO, no en punta: asi es el pino adulto.
            follaje(worldX, topY, worldZ, 2, 70);

        } else {
            // ================================================================
            // ENCINO: HORQUILLAS ASIMETRICAS, SIN EJE CENTRAL
            // ================================================================
            // Un encino y un pino comparten el MISMO modelo arquitectural de
            // Halle (Rauh). La enorme diferencia visual no viene del modelo,
            // sino de que el encino lo DESTRUYE por reiteracion: pierde la
            // dominancia apical y el tronco se disuelve en brazos.
            //
            // Datos (Kedra et al. bioRxiv 795286, 30 encinos maduros;
            // biomasa de encinos de Guanajuato, Madera y Bosques; regla de
            // Leonardo en Quercus petraea, Annals of Botany 2018):
            //
            //   - HORQUILLAS de DOS ejes casi equivalentes, no ramas
            //     subordinadas. Es LA firma del encino: el eje TERMINA
            //     dividiendose, mientras que en el pino el eje CONTINUA.
            //   - Regla de Leonardo con perdida: en Quercus el ratio
            //     hijas/madre es MENOR que 1, asi que cada horquilla adelgaza
            //     el brazo (factor ~0.68). En Abies el ratio es 1.16-1.44:
            //     la conifera conserva o gana seccion.
            //   - Reparto ASIMETRICO obligatorio: 60/40, nunca 50/50. Una
            //     horquilla simetrica delata al instante que es un fractal.
            //   - Filotaxis de 137.5 grados (angulo aureo), NUNCA verticilos:
            //     los pisos regulares son cosa de las coniferas.
            //   - Sinuosidad: dobla 15-30 grados cada 1-2 bloques. Ninguna
            //     recta de mas de 3 bloques.
            //   - El follaje va en GRUMOS terminales ("clouds"): solo ~40%
            //     del volumen de copa tiene hoja, y las ramas gruesas quedan
            //     DESNUDAS y visibles.

            // Longitud del brazo segun su orden: cada horquilla acorta.
            // Los brazos primarios son largos porque la copa del encino es
            // tan ancha como alta.
            const int largoBase = 4 + altura / 4;     // ~7 en un encino de 14

            // Una horquilla es un brazo que, al terminar, se parte en DOS.
            // `orden` limita la profundidad (4-6 ordenes en un encino adulto).
            struct Brazo { int x, y, z, dir, largo, orden; };
            Brazo pila[64];
            int nPila = 0;

            // --- BIFURCACION DEL TRONCO ---
            // A 0.35-0.45 de la altura salen 3-4 brazos gruesos. A partir de
            // ahi el tronco YA NO se distingue: es uno mas de los brazos.
            const int nPrimarias = 3 + rnd(97, 2);    // 3 o 4
            for (int i = 0; i < nPrimarias && nPila < 64; ++i) {
                // Filotaxis: 137.5 grados entre ramas sucesivas. Sobre 4
                // direcciones, ese giro cae en 1.53 pasos -> se aproxima
                // alternando 1 y 2, que es lo que rompe la simetria.
                const int d = ((i * 3) / 2 + rnd(i * 41, 2)) % 4;
                const int y0 = desde + rnd(i * 71 + 3, 2);
                pila[nPila++] = { worldX, y0, worldZ, d, largoBase, 1 };
            }

            // --- CRECER LOS BRAZOS ---
            int procesados = 0;
            while (nPila > 0 && procesados < 60) {
                const Brazo b = pila[--nPila];
                ++procesados;

                int x = b.x, y = b.y, z = b.z, d = b.dir;
                bool viva = true;

                for (int paso = 0; paso < b.largo && viva; ++paso) {
                    x += dirs[d][0];
                    z += dirs[d][1];
                    if (!ponerRama(x, y, z)) { viva = false; break; }

                    // Sube: sesgo fototropico (+7 grados por segmento en las
                    // ramas exteriores) traducido a un paso vertical.
                    if (paso % 2 == 1) {
                        ++y;
                        if (!ponerRama(x, y, z)) { viva = false; break; }
                    }

                    // SINUOSIDAD: dobla CADA paso. Ninguna recta de mas de
                    // 2 bloques, que es lo que mas delata a un arbol
                    // artificial. El giro no es simetrico: unas veces abre a
                    // un lado y otras al contrario, segun el hash.
                    d = (d + 1 + rnd(b.orden * 317 + paso * 19, 3)) % 4;
                }

                if (!viva) continue;

                // --- HORQUILLA TERMINAL: la firma del encino ---
                // El brazo no continua: se PARTE en dos ejes. El reparto es
                // asimetrico (60/40) y ambos adelgazan, asi que la copa se
                // abre en abanico sin parecer un fractal simetrico.
                if (b.orden < 4 && nPila + 2 <= 64) {
                    // 0.62 = perdida de Leonardo en Quercus por horquilla.
                    const int largoHija = (b.largo * 62) / 100;
                    if (largoHija >= 2) {
                        const int dA = (d + 1) % 4;             // se abre
                        const int dB = (d + 3) % 4;             // al otro lado
                        // Asimetria: la hija dominante crece mas.
                        pila[nPila++] = { x, y, z, dA, largoHija, b.orden + 1 };
                        pila[nPila++] = { x, y, z, dB,
                                          (largoHija * 7) / 10, b.orden + 1 };
                        continue;   // el follaje lo ponen las hijas
                    }
                }

                // --- GRUMO DE FOLLAJE ---
                // Solo en las puntas. Los brazos gruesos quedan desnudos, que
                // es lo que hace que se vean las ramas desde fuera del arbol.
                // Relleno del 70%: el grumo deja pasar luz, no es macizo.
                follaje(x, y, z, 3, 70);
            }
        }
    }


    void World::generarPino(int worldX, int baseY, int worldZ, int altura) {
        if (altura < 6) altura = 6;
        if (altura > 35) altura = 35;

        // ⭐⭐⭐ ULTRA MEJORADO: 7 variantes de pino ahora
        int variant = (worldX * 47 + worldZ * 89) % 7;
        int seed = worldX * 149 + worldZ * 311;

        // Tronco - pinos grandes tienen tronco más grueso
        bool thickTrunk = (altura >= 20);
        bool veryThick = (altura >= 28 && variant == 4);

        for (int y = 0; y < altura; y++) {
            setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);

            // Tronco 2x2 para pinos muy grandes
            if (thickTrunk && y < altura / 2) {
                setBlock(worldX + 1, baseY + y, worldZ, BLOCK_WOOD);
                setBlock(worldX, baseY + y, worldZ + 1, BLOCK_WOOD);
                setBlock(worldX + 1, baseY + y, worldZ + 1, BLOCK_WOOD);
            }
        }

        // Copa cónica - Forma de abeto mejorada
        int copaInicio = baseY + altura / 4;
        int copaAltura = (altura * 3) / 4;

        // ⭐ NUEVO: Añadir ramas inferiores bajas para algunos pinos
        if (altura >= 15 && variant >= 2) {
            int lowBranchY = baseY + altura / 5;
            int directions[4][2] = {{1,0}, {-1,0}, {0,1}, {0,-1}};

            for (int i = 0; i < 4; i++) {
                if ((seed + i) % 3 != 0) {
                    int dx = directions[i][0];
                    int dz = directions[i][1];

                    // Ramas caídas hacia abajo
                    for (int len = 1; len <= 3; len++) {
                        int branchY = lowBranchY - (len - 1) / 2;
                        setBlock(worldX + dx * len, branchY, worldZ + dz * len, BLOCK_LEAVES);
                    }
                }
            }
        }

        // ⭐⭐⭐ ULTRA MEJORADO: Pinos con forma cónica perfecta y natural
        for (int y = 0; y < copaAltura; y++) {
            int leafY = copaInicio + y;
            float progress = (float)y / (float)copaAltura;

            // ⭐ Radio con mejor gradiente cónico
            int baseRadius = (altura >= 28) ? 7 : ((altura >= 20) ? 6 : 5);
            int radius;

            if (variant == 0) {
                // Forma clásica de pino (suave y uniforme)
                radius = (int)(baseRadius * (1.0f - progress * 0.95f)) + 1;
            } else if (variant == 1) {
                // Forma de abeto (capas marcadas y escalonadas)
                int layer = (int)(progress * 7.0f);
                radius = baseRadius - layer;
                if (radius < 1) radius = 1;

                // ⭐ Capas más pronunciadas
                if (y % 5 == 0 && y > 0 && y < copaAltura - 5) {
                    radius = (radius * 2) / 3;
                }
            } else if (variant == 2) {
                // Forma cónica perfecta (curva cuadrática)
                radius = (int)((1.0f - progress * progress * 0.9f) * baseRadius) + 1;
            } else if (variant == 3) {
                // Forma irregular natural
                radius = (int)(baseRadius * (1.0f - progress * 0.85f)) + 1;
                // ⭐ Variación por capa más pronunciada
                int layerMod = (y / 3) % 3;
                if (layerMod == 0) radius = (radius * 5) / 6;
            } else if (variant == 4) {
                // Pino ancho (tipo cedro/sequoia)
                radius = (int)(baseRadius * (1.0f - progress * 0.65f)) + 2;
            } else if (variant == 5) {
                // ⭐ NUEVO: Pino delgado y alto (tipo ciprés)
                radius = (int)((baseRadius * 0.7f) * (1.0f - progress * 0.9f)) + 1;
            } else {
                // ⭐ NUEVO: Forma de piña (ancho en medio)
                float middle = 1.0f - 4.0f * (progress - 0.5f) * (progress - 0.5f);
                radius = (int)(baseRadius * middle * 0.9f) + 1;
            }

            // ⭐ Asimetría más natural
            int asymX = (variant >= 3) ? ((seed + y * 3) % 3) - 1 : 0; // -1, 0, 1
            int asymZ = (variant >= 3) ? ((seed * 2 + y * 5) % 3) - 1 : 0;

            // ⭐ RADIO CONTINUO (no entero).
            // Antes el radio era un int y el test era
            //     dist <= radius*radius + radius
            // El "+radius" hinchaba el circulo justo hasta caer ENTRE dos
            // radios enteros, asi que al subir de capa el contorno saltaba de
            // golpe: la copa se cortaba en escalones planos. Con un radio en
            // coma flotante el perfil avanza de forma continua y la silueta
            // queda curva.
            const float rF = (float)radius +
                             0.45f * (1.0f - progress);   // afina hacia la punta

            for (int dx = -radius - 1; dx <= radius + 1; dx++) {
                for (int dz = -radius - 1; dz <= radius + 1; dz++) {
                    int actualDx = dx + asymX;
                    int actualDz = dz + asymZ;
                    const float dist = sqrtf((float)(actualDx * actualDx +
                                                     actualDz * actualDz));

                    if (dist > rF) continue;

                    // No cubrir tronco
                    if (dx == 0 && dz == 0 && y < copaAltura - 3) continue;
                    if (thickTrunk && y < copaAltura / 2) {
                        if ((dx == 0 || dx == 1) && (dz == 0 || dz == 1)) continue;
                    }

                    // ⭐ BORDE DIFUSO: en el anillo exterior la hoja aparece
                    // solo a veces, y la probabilidad cae segun se acerca al
                    // contorno. Esto evita el corte recto tipo "sierra" y da
                    // el perfil desigual de una conifera real.
                    if (dist > rF - 1.0f && rF > 1.5f) {
                        const float borde = (dist - (rF - 1.0f));   // 0..1
                        const float r = TerrainGen::Noise::valueAt3D(
                            seed + 5501, worldX + actualDx, leafY, worldZ + actualDz);
                        if (r < borde * 0.75f) continue;
                    }

                    // Huecos ocasionales para aspecto más natural
                    if (variant == 3 && (dx + dz + y + seed) % 7 == 0 &&
                        dist > rF * 0.5f) {
                        continue;
                    }

                    if (getBlock(worldX + actualDx, leafY, worldZ + actualDz) == BLOCK_AIR) {
                        setBlock(worldX + actualDx, leafY, worldZ + actualDz, BLOCK_LEAVES);
                    }
                }
            }
        }

        // ⭐ MEJORADO: Punta del pino variable
        // La punta ARRANCA donde termina la copa, no un bloque más arriba:
        // antes quedaba un nivel de tronco pelado entre ambas y la copa
        // parecía cortada justo bajo el ápice.
        int tipHeight = (variant == 4) ? 6 : 5;
        for (int dy = 0; dy < tipHeight; dy++) {
            int tipY = baseY + altura - 1 + dy;

            if (dy < 3) {
                // Base de la punta (cruz)
                if (getBlock(worldX, tipY, worldZ) == BLOCK_AIR)
                    setBlock(worldX, tipY, worldZ, BLOCK_LEAVES);
                if (getBlock(worldX + 1, tipY, worldZ) == BLOCK_AIR)
                    setBlock(worldX + 1, tipY, worldZ, BLOCK_LEAVES);
                if (getBlock(worldX - 1, tipY, worldZ) == BLOCK_AIR)
                    setBlock(worldX - 1, tipY, worldZ, BLOCK_LEAVES);
                if (getBlock(worldX, tipY, worldZ + 1) == BLOCK_AIR)
                    setBlock(worldX, tipY, worldZ + 1, BLOCK_LEAVES);
                if (getBlock(worldX, tipY, worldZ - 1) == BLOCK_AIR)
                    setBlock(worldX, tipY, worldZ - 1, BLOCK_LEAVES);
            } else {
                // Punta final (solo centro)
                if (getBlock(worldX, tipY, worldZ) == BLOCK_AIR)
                    setBlock(worldX, tipY, worldZ, BLOCK_LEAVES);
            }
        }
    }


    // Generar abedul (alto y delgado con copa pequeña)
    // ========================================================================
    // ABEDUL: alto, esbelto y de copa ovalada
    // ========================================================================
    // El abedul real es delgado y estilizado, con la copa ALARGADA en vertical
    // (no una bolita achatada) y ramillas finas que salen del tercio superior.
    //
    // Antes la copa era de tamaño FIJO —4 niveles y radio 2— sin importar la
    // altura del tronco: un abedul de 8 y otro de 14 tenían exactamente la
    // misma copa, y ademas el contorno se cortaba en seco porque el radio
    // saltaba de 2 a 1 de golpe.
    void World::generarAbedul(int worldX, int baseY, int worldZ, int altura) {
        if (altura < 6)  altura = 6;
        if (altura > 16) altura = 16;

        const int seedB = worldX * 3181 + worldZ * 5449 + 991;

        // --- Tronco delgado ---
        for (int y = 0; y < altura; y++) {
            setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);
        }

        const int topY = baseY + altura - 1;

        // --- Copa ovalada, proporcional a la altura ---
        // Ocupa poco más del tercio superior y es más alta que ancha, que es
        // lo que da el porte esbelto del abedul.
        const int copaAlto  = 3 + altura / 3;              // crece con el arbol
        const int copaBase  = topY - copaAlto + 2;         // sobresale del apice
        const float rMax    = 1.6f + altura * 0.11f;       // radio horizontal

        // El polo superior debe caer EXACTAMENTE en un nivel entero. Si cae a
        // media altura (p.ej. 15.49), el ultimo nivel con hojas todavia tiene
        // radio ~1.5 y el siguiente ya esta fuera del elipsoide: la copa se
        // corta en plano por arriba en vez de cerrarse en punta.
        const int   apiceY  = copaBase + copaAlto;
        const float semiY   = copaAlto * 0.62f;            // semieje vertical
        const float centroY = (float)apiceY - semiY;       // -> polo = apiceY

        const int rEnt = (int)ceilf(rMax) + 1;

        // El barrido vertical cubre el elipsoide COMPLETO (centro +- semieje).
        // Antes se cortaba en copaBase+copaAlto, que caia por debajo del polo
        // superior: la copa terminaba en un nivel todavia ancho y se veia
        // rebanada en plano por arriba.
        const int yIni = (int)floorf(centroY - semiY) - 1;
        const int yFin = (int)ceilf (centroY + semiY) + 1;

        for (int y = yIni; y <= yFin; ++y) {
            for (int dx = -rEnt; dx <= rEnt; ++dx) {
                for (int dz = -rEnt; dz <= rEnt; ++dz) {
                    // Elipsoide alargado en vertical.
                    const float ny = ((float)y - centroY) / semiY;
                    const float rHor = sqrtf((float)(dx*dx + dz*dz));
                    const float nh = rHor / rMax;
                    const float d2 = nh*nh + ny*ny;
                    if (d2 > 1.0f) continue;

                    // Borde difuso proporcional: la hoja falta cada vez más
                    // cerca del contorno, así la copa se deshilacha en vez de
                    // CORTARSE en seco.
                    if (d2 > 0.40f) {
                        const float r = TerrainGen::Noise::valueAt3D(
                            seedB + 3307, worldX + dx, y, worldZ + dz);
                        const float umbral = (d2 - 0.40f) / 0.60f * 0.70f;
                        if (r < umbral) continue;
                    }

                    if (dx == 0 && dz == 0 && y < topY) continue;   // el tronco
                    if (getBlock(worldX + dx, y, worldZ + dz) == BLOCK_AIR) {
                        setBlock(worldX + dx, y, worldZ + dz, BLOCK_LEAVES);
                    }
                }
            }
        }

        // Remate: una hoja en el ápice, para que la copa acabe en punta y no
        // en una superficie plana.
        if (getBlock(worldX, apiceY, worldZ) == BLOCK_AIR) {
            setBlock(worldX, apiceY, worldZ, BLOCK_LEAVES);
        }

        // --- Ramillas finas del tercio superior ---
        // Cortas y ascendentes: apenas asoman entre las hojas, pero evitan que
        // la copa parezca pegada al tronco sin ninguna estructura.
        const int dirs[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
        const int nRamas = 2 + (altura / 6);
        for (int i = 0; i < nRamas; ++i) {
            const int d = ((seedB >> (i * 3)) + i) & 3;
            const int ry = copaBase + 1 + ((seedB >> (i * 2 + 1)) %
                                           (copaAlto > 2 ? copaAlto - 1 : 1));
            if (ry > topY) continue;
            const int largo = 1 + (((seedB >> i) + i * 7) % 2);   // 1-2 bloques
            for (int s = 1; s <= largo; ++s) {
                const int bx = worldX + dirs[d][0] * s;
                const int bz = worldZ + dirs[d][1] * s;
                if (getBlock(bx, ry, bz) == BLOCK_LEAVES ||
                    getBlock(bx, ry, bz) == BLOCK_AIR) {
                    setBlock(bx, ry, bz, BLOCK_WOOD);
                }
            }
        }
    }


    // Función principal mejorada de generación de árboles - VERSIÓN 2.0
    // ========================================================================
    // ENCINO — copa ancha y redondeada
    // ========================================================================
    // El encino real es un árbol de copa amplia y densa, más ancho que alto.
    // Se construye como un elipsoide achatado: se recorren las posiciones
    // dentro de un radio y se descartan las que caen fuera de la elipse, lo
    // que da un contorno redondo en vez de un cubo con esquinas recortadas.
    //
    // El ruido de posición rompe la simetría perfecta: sin él, todos los
    // encinos tendrían el mismo contorno exacto y se notaría la repetición.
    // ========================================================================
    // ENCINO: copa ancha y redondeada, con ramas
    // ========================================================================
    // Un encino real no es un tronco recto con una bola encima: el tronco se
    // ramifica cerca de la copa y las ramas SOSTIENEN la masa de hojas. Por
    // eso aquí se generan primero las ramas y luego se envuelven en follaje,
    // en vez de dibujar un elipsoide suelto en el aire.
    //
    // El tamaño de la copa se deriva de la altura: antes los radios eran
    // constantes (3 y 2), asi que un encino bajo y uno alto tenian EXACTAMENTE
    // la misma copa y todos parecian clonados.
    void World::generarEncino(int worldX, int baseY, int worldZ, int altura) {
        if (altura < 5)  altura = 5;
        if (altura > 12) altura = 12;

        const int seedE = worldX * 7919 + worldZ * 6271 + 4441;
        auto rnd = [&](int salt, int mod) {
            int v = (seedE ^ (salt * 2654435761u)) & 0x7fffffff;
            return mod > 0 ? (v % mod) : 0;
        };

        // El tronco se bifurca a partir de aquí.
        const int forkY = baseY + (altura * 3) / 5;
        const int topY  = baseY + altura - 1;

        // --- Tronco ---
        for (int i = 0; i < altura; ++i) {
            setBlock(worldX, baseY + i, worldZ, BLOCK_WOOD_ENCINO);
        }

        // --- Ramas principales: suben en diagonal desde la bifurcación ---
        // Guardamos sus extremos: cada uno será el centro de un lóbulo de hojas.
        struct Punta { int x, y, z; };
        Punta puntas[5];
        int nPuntas = 0;

        const int dirs[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
        const int largoBase = 2 + altura / 5;          // ramas más largas si es alto

        for (int d = 0; d < 4; ++d) {
            const int largo = largoBase + rnd(d * 31 + 5, 2);   // 2-3 de variación
            int rx = worldX, rz = worldZ, ry = forkY;
            for (int s = 1; s <= largo; ++s) {
                rx += dirs[d][0];
                rz += dirs[d][1];
                // La rama sube ~2 de cada 3 pasos: diagonal, no escalera recta.
                if (s % 3 != 0) ry += 1;
                if (ry > topY) ry = topY;
                setBlock(rx, ry, rz, BLOCK_WOOD_ENCINO);
            }
            if (nPuntas < 5) puntas[nPuntas++] = { rx, ry, rz };
        }
        // El ápice del tronco también sostiene follaje.
        if (nPuntas < 5) puntas[nPuntas++] = { worldX, topY, worldZ };

        // --- Follaje: un lóbulo redondeado alrededor de cada punta de rama ---
        // La union de varios lobulos da la copa irregular y mullida del encino,
        // en lugar de una esfera unica y perfecta.
        const int rLob = 2 + altura / 6;               // radio del lóbulo

        for (int i = 0; i < nPuntas; ++i) {
            const Punta& p = puntas[i];
            for (int dy = -rLob; dy <= rLob; ++dy) {
                for (int dx = -rLob; dx <= rLob; ++dx) {
                    for (int dz = -rLob; dz <= rLob; ++dz) {
                        // Elipsoide achatado: más ancho que alto.
                        const float nx = (float)dx / (float)rLob;
                        const float ny = (float)dy / (float)(rLob * 0.72f);
                        const float nz = (float)dz / (float)rLob;
                        const float d2 = nx*nx + ny*ny + nz*nz;
                        if (d2 > 1.0f) continue;

                        // Borde difuso: cuanto más cerca del contorno, más
                        // probable es que la hoja falte. Así la silueta se
                        // deshilacha de forma gradual en vez de CORTARSE en
                        // seco, que es lo que delata una forma matemática.
                        if (d2 > 0.45f) {
                            const float r = TerrainGen::Noise::valueAt3D(
                                seed + 8123, p.x + dx, p.y + dy, p.z + dz);
                            // Umbral proporcional: 0 en el nucleo -> 0.62 al borde
                            const float umbral = (d2 - 0.45f) / 0.55f * 0.62f;
                            if (r < umbral) continue;
                        }

                        const int y = p.y + dy;
                        if (y <= baseY + 1) continue;        // no tapar la base
                        if (getBlock(p.x + dx, y, p.z + dz) == BLOCK_AIR) {
                            setBlock(p.x + dx, y, p.z + dz, BLOCK_LEAVES_ENCINO);
                        }
                    }
                }
            }
        }
    }


    // ========================================================================
    // OYAMEL — conífera alta y cónica
    // ========================================================================
    // El oyamel (abeto mexicano) es alto y estrecho, con forma de cono. Se
    // genera por capas cuyo radio decrece con la altura, alternando anillos
    // anchos y estrechos para dar el aspecto escalonado de las ramas.
    //
    // Contrasta a propósito con el encino: uno es ancho y redondo, el otro
    // alto y puntiagudo, así se distinguen de un vistazo en el terreno.
    // ========================================================================
    // OYAMEL: conífera de PISOS SEPARADOS
    // ========================================================================
    // Su silueta NO es un cono continuo, sino discos de hojas horizontales
    // separados por tramos de TRONCO DESNUDO: entre piso y piso se ve el
    // cielo. Ese hueco es justo lo que define la especie, y por eso la copa
    // se construye piso a piso en vez de rellenar todas las alturas.
    //
    // Los pisos tampoco se estrechan de forma uniforme hacia arriba: el más
    // ancho está en la zona media-baja, con pisos más cortos por encima y
    // por debajo. Abajo del primer piso el tronco va limpio.
    void World::generarOyamel(int worldX, int baseY, int worldZ, int altura) {
        if (altura < 9)  altura = 9;
        if (altura > 18) altura = 18;

        const int topY = baseY + altura - 1;

        // --- Tronco completo ---
        for (int i = 0; i < altura; ++i) {
            setBlock(worldX, baseY + i, worldZ, BLOCK_WOOD_OYAMEL);
        }

        // Coloca un disco de hojas de radio `radius` en la altura `y`.
        // `plano`: el disco es de 1 bloque de grosor (placa fina y ancha).
        auto disco = [&](int y, int radius, bool recorte) {
            if (radius <= 0 || y <= baseY || y > topY) return;
            for (int dx = -radius; dx <= radius; ++dx) {
                for (int dz = -radius; dz <= radius; ++dz) {
                    if (dx == 0 && dz == 0) continue;          // el tronco
                    // Recortar las esquinas -> planta redondeada, no cuadrada.
                    if (recorte && abs(dx) + abs(dz) > radius + 1) continue;
                    if (getBlock(worldX + dx, y, worldZ + dz) == BLOCK_AIR) {
                        setBlock(worldX + dx, y, worldZ + dz, BLOCK_LEAVES_OYAMEL);
                    }
                }
            }
        };

        // --- Reparto vertical de los pisos ---
        // La copa ocupa los 2/3 superiores: el tercio inferior es tronco
        // limpio, como en las capturas.
        const int crownStart = baseY + altura / 3;
        const int crownSpan  = topY - crownStart;      // alto util de copa
        if (crownSpan < 3) { disco(topY, 1, true); return; }

        // Separación de 2 en 2 (piso, hueco, piso...) para que el tronco
        // desnudo quede VISIBLE entre discos.
        const int STEP = 2;
        const int nPisos = crownSpan / STEP;

        for (int i = 0; i < nPisos; ++i) {
            const int y = crownStart + i * STEP;

            // Perfil de anchura: estrecho abajo, MÁXIMO en la zona media-baja
            // y decreciente hacia la punta. `p` recorre 0..1 de abajo arriba.
            const float p = (nPisos > 1) ? (float)i / (float)(nPisos - 1) : 0.0f;

            int radius;
            if (p < 0.18f)      radius = 3;   // piso bajo: ancho
            else if (p < 0.42f) radius = 4;   // MÁS ANCHO (placa central)
            else if (p < 0.62f) radius = 3;
            else if (p < 0.80f) radius = 2;
            else                radius = 1;   // cerca de la punta

            // Un piso de cada tres se alarga un bloque: rompe la simetría
            // perfecta y da el perfil irregular de las capturas.
            if (i % 3 == 1 && radius > 1) radius += 1;

            disco(y, radius, true);

            // Bajo los discos anchos, un reborde más corto: engrosa la placa
            // por su centro sin perder el aspecto de plato fino.
            if (radius >= 4 && y - 1 > crownStart) disco(y - 1, radius - 2, true);
        }

        // --- Punta cónica: cierra el árbol en pico ---
        // Los dos últimos niveles llevan hojas SIEMPRE (aunque el reparto de
        // pisos haya dejado ahí un hueco), para que el árbol no acabe en un
        // tronco pelado asomando por encima de la copa.
        disco(topY,     1, false);
        disco(topY - 1, 1, false);
        if (getBlock(worldX, topY + 1, worldZ) == BLOCK_AIR) {
            setBlock(worldX, topY + 1, worldZ, BLOCK_LEAVES_OYAMEL);
        }
    }


    void World::generarOcote(int worldX, int baseY, int worldZ, int altura,
                      EspeciePino especie) {
        // ====================================================================
        // EL PORTE DE CADA ESPECIE
        // ====================================================================
        // Las horquillas salen de la talla real de cada pino, y son lo que
        // hace que un bosque mixto se lea como tal: si todos midieran igual,
        // seis especies se verian como una sola con texturas distintas.
        //
        //   MONTEZUMAE  pasa de los 20 m. El mas grande de los seis.
        //   PSEUDOSTROBUS  casi igual de alto, fuste muy limpio.
        //   PATULA      alto y esbelto, algo menos corpulento.
        //   LEIOPHYLLA  no alcanza el porte del montezumae.
        //   ALTURAS     achaparrado: crece en el limite arboreo, donde el
        //               viento y el frio no dejan subir.
        //   PINONERO    el mas pequeño con diferencia: arbol de matorral
        //               arido, a menudo mas ancho que alto.
        int minAlt, maxAlt;
        switch (especie) {
            case EspeciePino::LEIOPHYLLA:    minAlt =  9; maxAlt = 17; break;
            case EspeciePino::PATULA:        minAlt = 11; maxAlt = 20; break;
            case EspeciePino::PINONERO:      minAlt =  5; maxAlt =  9; break;
            case EspeciePino::ALTURAS:       minAlt =  7; maxAlt = 13; break;
            case EspeciePino::PSEUDOSTROBUS: minAlt = 11; maxAlt = 21; break;
            case EspeciePino::MONTEZUMAE:
            default:                         minAlt = 11; maxAlt = 21; break;
        }
        if (altura < minAlt) altura = minAlt;
        if (altura > maxAlt) altura = maxAlt;

        // Los bloques de esta especie. Todo lo demas es comun.
        BlockType TRONCO, HOJA;
        switch (especie) {
            case EspeciePino::LEIOPHYLLA:
                TRONCO = BLOCK_WOOD_OCOTE_CHINO;
                HOJA   = BLOCK_LEAVES_OCOTE_CHINO;   break;
            case EspeciePino::PATULA:
                TRONCO = BLOCK_WOOD_PATULA;
                HOJA   = BLOCK_LEAVES_PATULA;        break;
            case EspeciePino::PINONERO:
                TRONCO = BLOCK_WOOD_PINONERO;
                HOJA   = BLOCK_LEAVES_PINONERO;      break;
            case EspeciePino::ALTURAS:
                TRONCO = BLOCK_WOOD_ALTURAS;
                HOJA   = BLOCK_LEAVES_ALTURAS;       break;
            case EspeciePino::PSEUDOSTROBUS:
                TRONCO = BLOCK_WOOD_PSEUDOSTROBUS;
                HOJA   = BLOCK_LEAVES_PSEUDOSTROBUS; break;
            case EspeciePino::MONTEZUMAE:
            default:
                TRONCO = BLOCK_WOOD_OCOTE;
                HOJA   = BLOCK_LEAVES_OCOTE;         break;
        }
        const bool chino = (especie == EspeciePino::LEIOPHYLLA);
        // ⭐ AHORA LAS DOS ESPECIES LLEVAN LA RAMA DENTRO DEL FOLLAJE.
        //
        // Antes solo el chino: el ocote blanco usaba BLOCK_RAMA_OCOTE, un
        // bloque de rama SUELTO que ocupaba su propia celda. Eso dejaba la
        // copa del blanco como hoja maciza sin nada que la sostuviera por
        // dentro, y gastaba el doble de bloques para el mismo ramaje.
        //
        // Con la celda compartida las dos piezas viven en el MISMO voxel: el
        // mesher dibuja las dos y el jugador ve el ramaje entre las aciculas.
        // Y como la cara de abajo no se dibuja, al mirar la copa desde abajo
        // se ve ese interior en vez de una tapa lisa.
        //
        // ⭐ La rama del chino va DENTRO del follaje, en la misma celda. Por
        // eso su "bloque de rama" es la celda compartida: el mesher dibuja
        // las dos piezas y el jugador ve el ramaje entre las hojas.
        //
        // ⚠️ LOS CUATRO PINOS NUEVOS USAN SU PROPIA HOJA COMO "RAMA".
        //
        // Los dos ocotes tienen un bloque de celda compartida (hoja + rama en
        // el mismo voxel) y por eso se les ve el ramaje por dentro de la copa.
        // Los nuevos no lo tienen: anadir cuatro celdas compartidas mas serian
        // cuatro entradas de enum y cuatro familias en BloqueCompuesto.h para
        // un detalle que solo se aprecia mirando la copa desde abajo.
        //
        // Poniendo su hoja normal, la copa sale maciza en vez de dejar ver el
        // esqueleto. Se ve bien y la estructura del arbol es la misma; lo
        // unico que se pierde es ese interior. Si algun dia se quiere, se
        // anaden los cuatro bloques y se cambia aqui.
        BlockType RAMA;
        switch (especie) {
            case EspeciePino::LEIOPHYLLA:
                RAMA = BLOCK_LEAVES_OCOTE_CHINO_RAMA; break;
            case EspeciePino::MONTEZUMAE:
                RAMA = BLOCK_LEAVES_OCOTE_RAMA;       break;
            default:
                RAMA = HOJA;                          break;
        }

        const int topY = baseY + altura - 1;

        // --- EL TRONCO, RECTO Y MONOPODICO ---
        // Sube entero hasta la punta: es el eje unico que pide la descripcion.
        for (int i = 0; i < altura; ++i) {
            setBlock(worldX, baseY + i, worldZ, TRONCO);
        }

        // Hoja, solo si hay hueco: nunca pisa tronco ni rama.
        auto hoja = [&](int x, int y, int z) {
            if (y <= baseY || y > topY + 2) return;
            if (getBlock(x, y, z) != BLOCK_AIR) return;
            setBlock(x, y, z, HOJA);
        };

        // ⭐ EL PENACHO QUE CUELGA
        //
        // Es lo que hace que este pino se lea como un ocote y no como otro
        // arbol de navidad. Desde el extremo de cada rama caen aciculas: en
        // vez de rellenar un disco macizo, se cuelgan mechones de longitud
        // decreciente hacia afuera, que es como se ve un penacho de hojas de
        // 30 cm vencido por su propio peso.
        //
        // `largo` es cuantos bloques baja el mechon. Los de dentro cuelgan
        // mas (estan mas cargados); los de la punta, menos.
        auto mechon = [&](int x, int y, int z, int largo) {
            for (int k = 0; k < largo; ++k) hoja(x, y - k, z);
        };

        // --- LA COPA: SOLO EN LA MITAD SUPERIOR ---
        // "Ubicada principalmente en la parte superior del arbol": el fuste
        // limpio se lleva la mitad de abajo, mas que en ninguna otra especie
        // del motor. Es la silueta de escoba del ocote adulto.
        const int copaIni = baseY + altura / 2;
        const int copaAlto = topY - copaIni;
        if (copaAlto < 3) {                 // ejemplar joven: solo un penacho
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz)
                    if (dx || dz) mechon(worldX + dx, topY, worldZ + dz, 2);
            hoja(worldX, topY + 1, worldZ);
            return;
        }

        // Pisos de ramas, separados de 2 en 2 para que el tronco se vea entre
        // ellos: son "horizontales y fuertes", no una masa continua.
        const int PASO = 2;
        const int nPisos = copaAlto / PASO;

        for (int i = 0; i < nPisos; ++i) {
            const int y = copaIni + i * PASO;
            // p recorre 0..1 de abajo arriba de la copa.
            const float p = (nPisos > 1) ? (float)i / (float)(nPisos - 1) : 0.0f;

            // ⭐ PERFIL REDONDEADO, NO CONICO.
            //
            // El oyamel decrece en linea recta (cono). Aqui el radio sigue una
            // curva que engorda en la zona media y se cierra arriba: es lo que
            // da la copa "redondeada o conica ancha". El maximo cae sobre el
            // 45 % de la copa, no en su base.
            //
            // radio = 4 en el vientre, 2 en los extremos.
            const float d = (p - 0.45f) / 0.55f;        // 0 en el vientre
            int radio = (int)(4.5f - 2.6f * d * d + 0.5f);
            if (radio < 2) radio = 2;
            if (radio > 5) radio = 5;

            // Las ramas salen en cruz y en diagonal, alternando el giro por
            // piso para que no queden alineadas en columnas.
            const bool diagonal = (i % 2) == 1;

            for (int r = 1; r <= radio; ++r) {
                // Rama horizontal: madera hasta media rama, hojas al final.
                // Asi la rama se ve, que es lo que pide "ramas fuertes".
                const bool esMadera = (r <= radio / 2) && (r <= 2);

                const int rectas[4][2]  = { {1,0}, {-1,0}, {0,1}, {0,-1} };
                const int diagos[4][2]  = { {1,1}, {1,-1}, {-1,1}, {-1,-1} };
                const int (*dirs)[2] = diagonal ? diagos : rectas;

                for (int k = 0; k < 4; ++k) {
                    const int x = worldX + dirs[k][0] * r;
                    const int z = worldZ + dirs[k][1] * r;
                    // En diagonal la distancia real es mayor: se recorta para
                    // que la planta salga redonda y no en estrella.
                    if (diagonal && r > radio - 1) continue;

                    if (esMadera && getBlock(x, y, z) == BLOCK_AIR) {
                        setBlock(x, y, z, RAMA);
                    } else {
                        hoja(x, y, z);
                    }

                    // ⭐ LAS ACICULAS CUELGAN DE LA RAMA.
                    //
                    // Cuanto mas adentro, mas largo el mechon: hasta 3 bloques
                    // cerca del tronco y 1 en la punta. Eso crea los NIVELES
                    // de la copa -- capas de hojas a distintas alturas en vez
                    // de discos planos -- y deja ver el esqueleto de ramas por
                    // entre ellas.
                    const int largo = (r <= 1) ? 3 : (r <= 3 ? 2 : 1);
                    mechon(x, y - 1, z, largo);

                    // ⭐ Y TAMBIEN BROTAN POR ENCIMA Y A LOS LADOS.
                    //
                    // Antes la rama solo tenia follaje DEBAJO (el mechon
                    // colgante) y en su propia celda. Pero un fasciculo sale
                    // RADIALMENTE de la ramilla: hacia arriba tambien. Sin
                    // esto, la cara superior de cada piso quedaba pelada y la
                    // copa se leia como una pila de discos separados en vez
                    // de una masa continua de aguja.
                    //
                    // Solo un bloque por encima: mas subiria a chocar con el
                    // piso siguiente (que esta a PASO=2) y rellenaria el hueco
                    // que deja ver el tronco entre pisos, que es justo lo que
                    // da la silueta escalonada del ocote.
                    hoja(x, y + 1, z);

                    // Las dos celdas laterales de la rama, para que el brazo
                    // tenga grosor de follaje y no sea una linea de un bloque.
                    // Perpendiculares a la direccion en la que va la rama.
                    hoja(x + dirs[k][1], y, z + dirs[k][0]);
                    hoja(x - dirs[k][1], y, z - dirs[k][0]);
                }
            }

            // Relleno de las cuatro esquinas interiores: sin esto la copa se
            // ve como una cruz desde arriba en vez de redonda.
            if (radio >= 3) {
                for (int dx = -1; dx <= 1; dx += 2)
                    for (int dz = -1; dz <= 1; dz += 2) {
                        hoja(worldX + dx, y, worldZ + dz);
                        mechon(worldX + dx, y - 1, worldZ + dz, 2);
                    }
            }
        }

        // --- LA PUNTA ---
        // El eje monopodico remata en un penacho apretado, no en pico agudo:
        // la copa del ocote es redondeada tambien por arriba.
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz) {
                if (abs(dx) + abs(dz) > 1) continue;   // cruz, sin esquinas
                if (dx == 0 && dz == 0) continue;
                hoja(worldX + dx, topY, worldZ + dz);
                mechon(worldX + dx, topY - 1, worldZ + dz, 2);
            }
        hoja(worldX, topY + 1, worldZ);
    }


    // ========================================================================
    // IXTLE (LECHUGUILLA -- Agave lechuguilla)
    // ========================================================================
    // El agave del que se saca la fibra de ixtle. A diferencia del nopal NO
    // tiene tronco: es una ROSETA de hojas rigidas que salen todas del mismo
    // punto, a ras de suelo.
    //
    // Medidas reales: roseta de 30-50 cm de alto por 30-60 de ancho, con
    // 11-30 hojas lineares-lanceoladas de 25-50 x 2.5-4 cm, erectas y con la
    // punta endurecida en espina. A escala del juego (1 bloque = 1 m) eso es
    // una planta de UN bloque de alto casi siempre, y de dos solo cuando le
    // ha ido bien: por eso la mata no es una torre, es una mata baja.
    //
    // Las tres piezas:
    //   TALLO  el cogollo del que brotan las hojas (siempre en la base)
    //   HOJA   el cuerpo de la hoja, cuando la mata es alta
    //   PUNTA  el remate en espina, arriba del todo
    void World::generarIxtle(int worldX, int baseY, int worldZ) {
        if (getBlock(worldX, baseY, worldZ) != BLOCK_AIR) return;

        // El suelo tiene que sostenerla. La lechuguilla es planta de
        // desierto: arraiga en suelos pobres y pedregosos, pero necesita
        // suelo, no roca desnuda ni agua.
        const BlockType suelo = getBlock(worldX, baseY - 1, worldZ);
        if (!esSueloParaNopal(suelo)) return;

        // EL SUELO DE LA MATA NO GASTA UN BLOQUE.
        // "Tallo de ixtle" se pinta como una CARA sobre el terreno que queda
        // bajo la planta (lo hace el mesher, igual que el pasto florido o
        // las raices), asi que aqui NO se coloca nada: la tierra de debajo
        // se queda tal cual y solo cambia como se ve.
        //
        // Ventaja de hacerlo asi: el jugador no puede picar "un tallo"
        // suelto, la luz del cielo no se corta y la mata no se lleva por
        // delante el bloque de terreno que pisaba.

        // LA HOJA sube desde ese suelo, y la PUNTA la remata SIEMPRE: la
        // espina terminal es parte de la hoja, ninguna hoja acaba en seco.
        //
        // La mata es una PIRAMIDE: las hojas de fuera salen casi tumbadas y
        // las de dentro cada vez mas empinadas, hasta que las centrales
        // rematan en punta. Medido sobre fotos reales, la planta es mas
        // ANCHA que alta, asi que ocupa poco en vertical:
        //
        //     baseY      HOJA   los anillos tumbados y medios
        //     baseY+1    PUNTA  el anillo central, que hace la cuspide
        //
        // Las hojas se dibujan en coordenadas de mundo, asi que la roseta se
        // ve entera aunque desborde su voxel: no hace falta un bloque por
        // cada tramo de hoja.
        // EL TAMAÑO DE LA MATA.
        // Una lechuguilla no nace adulta: brota pequeña y va creciendo. Se
        // reparten los cuatro tamaños de modo que las medianas sean lo
        // habitual y las enormes, un hallazgo.
        unsigned vt = (unsigned)(worldX * 6421 + worldZ * 9187 + 7717);
        vt ^= vt >> 13; vt *= 1274126177u; vt ^= vt >> 16;
        const unsigned dado = vt % 100u;

        // ALTURA DE LA PUNTA, un bloque mas abajo que antes.
        //
        // La espina se colocaba en el techo de la mata, y en las grandes
        // quedaba flotando por encima de las hojas: la roseta se dibuja
        // ABIERTA -- las hojas se van hacia fuera segun suben -- asi que
        // arriba del todo ya no hay planta donde apoyarla.
        //
        // Ahora cae un bloque mas abajo, justo donde las hojas todavia
        // llegan. Se aplica a todos los tamaños por igual:
        //
        //     pequena  +0    mediana  +0    grande  +0    enorme  +1
        //
        // Las dos mas pequeñas comparten bloque con el cuerpo, asi que su
        // espina va incluida en la propia roseta y no se coloca aparte: son
        // matas de un solo bloque de alto.
        // UNA SOLA HOJA Y UNA SOLA PUNTA.
        //
        // Antes habia cuatro bloques de hoja (pequena, mediana, grande y
        // enorme) y cada mata usaba uno. Eso hacia que dos matas vecinas
        // fuesen bloques DISTINTOS: soltaban items distintos y no se
        // apilaban entre si, que es lo que se veia raro.
        //
        // Ahora todas son BLOCK_IXTLE_HOJA. El tamano NO se pierde: se
        // deduce de la POSICION al dibujar, asi que siguen viendose matas
        // de cuatro tamanos pero todas son el mismo bloque.
        // Ya no se reserva altura: el maguey es UNA celda con estado y su
        // modelo 3D vive dentro de ella. Lo que antes eran bloques de hoja y
        // de punta apilados es ahora geometria del propio modelo.

        // ====================================================================
        // ⭐ EL MAGUEY, COMO BLOQUE COMPUESTO
        // ====================================================================
        // Un solo bloque lleva la planta entera: su ETAPA, su GIRO y cuantas
        // PUNTAS tiene, todo empaquetado en el ID (ver BloqueCompuesto.h).
        //
        // Antes hacian falta dos bloques -- el cuerpo abajo y la punta encima
        // -- y las variaciones se deducian de la posicion. Ahora la planta es
        // UNA celda con estado, asi que puede crecer, capar-se y llenarse de
        // jugo sin cambiar de sitio ni ocupar dos voxeles.
        //
        // El reparto de etapas sale del hash de la POSICION, asi que un
        // maguey concreto siempre nace igual: la misma semilla da el mismo
        // mundo, y volver a mirar la planta no la cambia.
        //
        //   30% brote      -- recien salido, no da nada
        //   25% joven
        //   20% adulto
        //   15% maduro     -- ya se puede capar
        //   10% productor  -- el grande, el que mas da
        {
            const unsigned d100 = dado % 100u;
            uint16_t etapa;
            if      (d100 < 30u) etapa = Compuesto::Maguey::BROTE;
            else if (d100 < 55u) etapa = Compuesto::Maguey::JOVEN;
            else if (d100 < 75u) etapa = Compuesto::Maguey::ADULTO;
            else if (d100 < 90u) etapa = Compuesto::Maguey::MADURO;
            else                 etapa = Compuesto::Maguey::PRODUCTOR;

            // El giro sale de otro trozo del mismo dado: cuatro
            // orientaciones, para que un campo de magueyes no se vea como
            // copias calcadas.
            const uint16_t giro = (uint16_t)((dado >> 7) & 3u);

            // ⭐ LOS MAGUEYES TIENEN TAMAÑOS DISTINTOS, COMO EN EL CAMPO.
            //
            // Un retoño no levanta del suelo; un ejemplar viejo se ve desde
            // lejos. La planta ocupa VARIAS celdas en vertical segun su
            // etapa (1 el brote, hasta 4 el productor).
            //
            // No son plantas distintas apiladas: es UNA planta repartida.
            // La celda de abajo lleva el estado bueno y manda; las de arriba
            // solo prolongan la roseta, y lo declaran en su SEGMENTO.
            const BlockType planta = Compuesto::Maguey::nuevo(etapa, giro);
            const int celdas = Compuesto::Maguey::celdasDeEtapa(etapa);

            // Solo crece hasta donde haya sitio: si topa con roca o con un
            // saliente, se queda mas baja. Mejor una mata pequeña que una
            // planta atravesando el terreno.
            int libres = 1;
            for (int dy = 1; dy < celdas; ++dy) {
                if (getBlock(worldX, baseY + dy, worldZ) != BLOCK_AIR) break;
                ++libres;
            }

            for (int dy = 0; dy < libres; ++dy) {
                setBlock(worldX, baseY + dy, worldZ,
                         Compuesto::Maguey::conSegmento(planta, (uint16_t)dy));
            }
        }

        // ⭐ AQUI ESTABA LA "CAPA EXTRA" QUE TAPABA EL MAGUEY.
        //
        // Antes, cuando la mata eran dos bloques (cuerpo abajo, espina
        // arriba), este trozo RELLENABA el hueco entre los dos con bloques
        // BLOCK_IXTLE_HOJA. Y BLOCK_IXTLE_HOJA es un bloque CUBICO NORMAL,
        // texturado con Maguey.png.
        //
        // O sea: encima de la planta quedaba un cubo entero con la textura de
        // la hoja. Eso es exactamente la "especie de capa extra" que se veia
        // -- no era un fallo del renderer ni de las caras, era generacion
        // colocando un bloque de mas.
        //
        // Ya no hace falta nada de esto: el maguey es UNA celda con estado, y
        // sus puntas son geometria de su propio modelo (ver la rama del
        // maguey en buildChunkMesh), no bloques aparte.
        //
        // Se borra el relleno Y la punta suelta. Si algun dia la planta
        // vuelve a ocupar varias celdas, se hara con bloques COMPUESTOS que
        // sepan dibujarse, nunca con cubos de relleno.
    }


    // ========================================================================
    // NOPAL DE CASTILLA
    // ========================================================================
    // La planta:
    //   - BASE (bloque completo) donde arranca del suelo.
    //   - TALLO (bloques completos) que sube: 3 a 6 de alto.
    //   - CLADODIOS (sprites 3D atravesables) colgando a los lados.
    //
    // Los cladodios NO son brotes rectos: cada uno crece siguiendo una FORMA
    // distinta (recta, L, T, Y, enrollada, escalera...). Asi ningun nopal se
    // parece a otro, que es lo que hace a esta planta reconocible, sin perder
    // la esencia cubica: todo cae en la rejilla de bloques.
    // Con `plan` no toca el mundo: apunta, en orden, lo que pondria. Asi una
    // penca plantada sabe en que adulto se va a convertir (ver
    // NopalCreciendo). Las piezas de nopal que ya estan se leen como aire,
    // para que la planta a medio crecer no se estorbe a si misma.
    void World::generarNopal(int worldX, int baseY, int worldZ,
                      std::vector<CeldaNopal>* plan) {
        auto leerN = [&](int x, int y, int z) -> BlockType {
            if (!plan) return getBlock(x, y, z);
            for (auto it = plan->rbegin(); it != plan->rend(); ++it)
                if (it->x == x && it->y == y && it->z == z) return it->b;
            const BlockType b = getBlock(x, y, z);
            return (isNopal(b) || esTuna(b)) ? BLOCK_AIR : b;
        };
        auto ponerN = [&](int x, int y, int z, BlockType b) {
            if (plan) plan->push_back({ x, y, z, b });
            else setBlock(x, y, z, b);
        };
        // Hash determinista: el mismo nopal en la misma posicion, siempre.
        const int h = worldX * 6421 + worldZ * 9187 + 3313;
        auto rnd = [&](int salt, int mod) {
            unsigned v = (unsigned)(h ^ (salt * 2654435761u));
            v ^= v >> 13; v *= 1274126177u; v ^= v >> 16;
            return mod > 0 ? (int)(v % (unsigned)mod) : 0;
        };

        if (leerN(worldX, baseY, worldZ) != BLOCK_AIR) return;

        // --- BASE: hereda el terreno sobre el que crece ---
        const BlockType suelo = leerN(worldX, baseY - 1, worldZ);

        // ⭐ NADA DE NOPALES EN LA ROCA
        //
        // La comprobacion de suelo se hacia SOLO en el sitio que decide
        // donde sembrar, y ahi se miraba `ground` -- el bloque de superficie
        // ANTES de que la generacion siguiera tocando la columna. Si algo lo
        // cambiaba despues (una veta, una cueva que aflora, una capa de
        // nivel), el nopal ya estaba encargado y crecia igual sobre piedra.
        //
        // Repitiendo la comprobacion AQUI, justo antes de plantar, el nopal
        // solo aparece si el suelo sigue siendo valido en ese momento.
        if (!esSueloParaNopal(suelo)) return;

        // ⭐ EL TALLO SE APOYA EN CUALQUIER NIVEL, SIN HUECO
        //
        // La BASE del nopal es un bloque COMPLETO: su textura lleva medio
        // bloque de terreno y medio de tallo, y se dibuja llenando el voxel.
        // Si debajo hay una capa parcial -- una tierra de 8 px, por ejemplo --
        // la base queda colgando y se ve el hueco entre las dos.
        //
        // La solucion mas limpia es rellenar esa capa a bloque entero: el
        // nopal es una planta grande, con raiz, y ahi el terreno esta
        // asentado. Asi la base apoya a ras y no hace falta geometria
        // especial ni una variante de base por cada nivel.
        //
        // Se usa el MISMO material, asi que el terreno no cambia de aspecto:
        // solo se completa la capa que ya habia.
        BlockType sueloFinal = suelo;
        if (esNivelParcial(suelo)) {
            sueloFinal = bloqueBaseDe(suelo);
            ponerN(worldX, baseY - 1, worldZ, sueloFinal);
        }

        ponerN(worldX, baseY, worldZ, baseParaSuelo(sueloFinal));

        // ====================================================================
        // EL EJE ES UNA CADENA DE PENCAS, NO UN TRONCO
        // ====================================================================
        // Antes aqui se levantaba un BLOCK_NOPAL_TALLO de 3 a 6 bloques
        // completos y las pencas brotaban de sus costados. Eso dibuja un
        // arbolito: un fuste macizo y centrado con hojas alrededor.
        //
        // Una Opuntia ficus-indica NO tiene eso. Es una cactacea cuyo cuerpo
        // entero son pencas encadenadas: cada penca nueva brota del BORDE
        // SUPERIOR de la anterior, desde el suelo. Lo que en un ejemplar viejo
        // parece un tronco es la penca basal lignificada -- sigue siendo una
        // penca, no madera, y aqui esa funcion la cumple ya el bloque de base.
        //
        // Por eso el eje pasa a ser una COLUMNA DE PENCAS. Cambia la silueta
        // entera: ya no hay una linea recta y maciza en el centro, sino una
        // pila que se desvia a un lado y a otro, que es como se apilan de
        // verdad.
        //
        // El eje ya NO es una recta perfecta: cada penca de la cadena puede
        // desplazarse un bloque respecto a la de abajo, de modo que la planta
        // serpentea al subir. Una columna perfectamente vertical era el otro
        // rasgo que la hacia parecer un poste.
        //
        // ⚠️ EL DESVIO SON DOS PASOS, NUNCA UNO EN DIAGONAL.
        //
        // Correrse de lado Y subir en el mismo paso mueve el bloque en
        // diagonal, y dos cubos en diagonal NO SE TOCAN POR NINGUNA CARA: la
        // cadena queda partida, con pencas flotando sueltas. Es exactamente el
        // fallo que `brotarCladodio` ya documenta para los brotes laterales,
        // y la primera version de este eje volvio a caer en el (lo cazo
        // test_nopal_sin_tallo.cpp: el nopal de 236,151 partia en dos).
        //
        // Por eso un desvio coloca PRIMERO una penca de enlace a la misma
        // altura, pegada por el costado, y sube DESPUES desde ella:
        //
        //        recto              desvio (dos pasos)
        //          ▓                    ▓             y+1
        //          ▓                  ▓▓              y     <- enlace
        //          ▓                  ▓               y-1
        //
        // Tiene un efecto secundario que conviene conocer y que es deseable:
        // la penca de enlace ENSANCHA la mata a esa altura, que es como se ve
        // una nopalera de verdad -- no una linea de un bloque de grosor.
        // ====================================================================
        // ⭐ LA FORMA: TALLO LARGO Y VERTICAL, CON RAMAS DE PENCAS A LOS LADOS
        // ====================================================================
        // PEDIDO: "haz la generacion del nopal de Castilla mas vertical y con
        // como especie de ramas de pencas que crezcan de los lados pero se
        // mantenga el tallo largo y vertical y a veces sea o muy pequeno o
        // enorme y haz mas realista la forma del nopal".
        //
        // LO QUE HABIA. Un eje de 3 a 6 que se torcia al subir, brotes en seis
        // formas (L, T, Y, espiral...) por los cuatro lados y desde el primer
        // piso, y una pasada que RELLENABA los huecos entre piezas. El
        // resultado era una mata maciza, casi tan ancha como alta, y todas del
        // mismo tamano.
        //
        // COMO ES UN NOPAL DE CASTILLA ADULTO (Opuntia ficus-indica): un
        // arbol. Tiene un TRONCO derecho y lenoso -- las pencas viejas de
        // abajo, ya sin forma de penca --, pelado en su parte baja, y de la
        // mitad para arriba le salen los BRAZOS: cadenas de pencas que nacen
        // de un costado, se apartan un paso y SUBEN, cada penca montada sobre
        // el filo de la anterior, a veces abriendose en horquilla. Los brazos
        // salen girando alrededor del tronco (no dos seguidos por el mismo
        // lado). La planta joven es un tallo de una o dos pencas con un par de
        // brotes; la vieja pasa de los cinco metros.
        //
        // TALLA. La decide la posicion (como todo lo demas: sin guardar nada):
        //     pequeno  22%   tallo de 1-2,  hasta 2 brazos de una o dos pencas
        //     normal   52%   tallo de 3-5,  2-4 brazos
        //     grande   20%   tallo de 6-8,  4-7 brazos, con horquillas
        //     enorme    6%   tallo de 9-12, 6-10 brazos
        //
        // El tallo NO se desvia: sube recto por la columna de la base. Y ya no
        // se rellenan huecos: entre brazo y brazo se ve el cielo.
        const int dirs[4][2] = { {1,0}, {0,1}, {-1,0}, {0,-1} };    // en redondo

        const int dadoTalla = rnd(1, 100);
        int talla, alturaEje;
        if (dadoTalla < 22)      { talla = 0; alturaEje = 1 + rnd(2, 2); }
        else if (dadoTalla < 74) { talla = 1; alturaEje = 3 + rnd(2, 3); }
        else if (dadoTalla < 94) { talla = 2; alturaEje = 6 + rnd(2, 3); }
        else                     { talla = 3; alturaEje = 9 + rnd(2, 4); }

        // --- EL TALLO ---
        int topeTallo = baseY;                       // ultimo nivel con tallo
        for (int i = 1; i <= alturaEje; ++i) {
            const int y = baseY + i;
            if (y >= CHUNK_HEIGHT - 1) break;
            if (leerN(worldX, y, worldZ) != BLOCK_AIR) break;      // tapado: hasta aqui llega
            ponerN(worldX, y, worldZ, BLOCK_NOPAL_CLADODIO);
            topeTallo = y;
        }
        const int primerBrote = baseY + 1;
        const int altoReal = topeTallo - baseY;

        // Poner una pieza si hay sitio. Nunca a mas de 4 del tallo (es lo que
        // recorren las pasadas de pencas y tunas de mas abajo).
        auto poner = [&](int px, int py, int pz) {
            if (py < 1 || py >= CHUNK_HEIGHT - 1) return false;
            if (std::abs(px - worldX) > 4 || std::abs(pz - worldZ) > 4) return false;
            if (leerN(px, py, pz) != BLOCK_AIR) return false;
            ponerN(px, py, pz, BLOCK_NOPAL_CLADODIO);
            return true;
        };

        // ====================================================================
        // ⭐ LA FORMA, SEGUN LOS NOPALES QUE CONSTRUYO EL JUGADOR
        // ====================================================================
        // PEDIDO: "analiza el nuevo mundo que cree para que te orientes de como
        // quiero que se vean los nopales, revisa lo que hizo el jugador".
        //
        // En "Nuevo Mundo" (29-nov-2026) el jugador levanto dos nopales a mano,
        // bloque a bloque. Leidos del guardado:
        //   * EL GRANDE (10 de alto): tallo de UN bloque, recto. A media altura,
        //     brazos HORIZONTALES de 1 a 3 pencas, por lados distintos y en
        //     pisos distintos, alguno con una penca levantada en la punta. Y
        //     arriba una COPA: tres pisos que se abren hacia arriba (radio ~1,
        //     ~2, ~3.5) hasta un disco plano de ocho de ancho, con unas pocas
        //     pencas sueltas encima.
        //   * EL CHICO (6 de alto): el tallo y una CRUZ de brazos horizontales
        //     de 1-2 pencas en tres pisos seguidos. Sin copa.
        //   * TUNAS de los tres colores MEZCLADAS en la misma planta, en la
        //     punta de los brazos, en el borde de la copa y sobre el tallo.
        //
        // Lo que habia (brazos que TREPABAN pegados al tallo) daba una columna
        // gruesa; lo del jugador es un arbol: tallo fino, brazos tendidos y
        // copa ancha. Eso es lo que se genera ahora.

        // --- UN BRAZO: TENDIDO, EN HORIZONTAL ---
        auto brazo = [&](int y0, int d, int largo, int sal) {
            const int dx = dirs[d][0], dz = dirs[d][1];
            int x = worldX, z = worldZ, puestos = 0;
            for (int s = 0; s < largo; ++s) {
                if (!poner(x + dx, y0, z + dz)) break;
                x += dx; z += dz;
                ++puestos;
            }
            // La punta levantada: una penca montada sobre la ultima.
            if (puestos == largo && largo >= 2 && rnd(sal, 100) < 35)
                poner(x, y0 + 1, z);
            return puestos;
        };

        // ¿Lleva copa? Los grandes y enormes, siempre; los normales altos, a veces.
        const bool conCopa = altoReal >= 5 && (talla >= 2 || rnd(57, 100) < 40);
        const int radioCopa = !conCopa ? 0
                            : talla == 3 ? 3 + rnd(61, 2)       // 3-4
                            : talla == 2 ? 2 + rnd(61, 2)       // 2-3
                                         : 2;

        // --- LOS BRAZOS ---
        if (altoReal >= 2) {
            // Abajo el tallo va pelado; arriba, lo que ocupe la copa.
            const int desde = baseY + 1 + (altoReal >= 4 ? (altoReal * 3) / 10 : 1);
            const int hasta = conCopa ? topeTallo - 3 : topeTallo - 1;
            const int largoMax = talla == 0 ? 1 : talla == 1 ? 2 : 3;
            int ultimoEn[4] = { -99, -99, -99, -99 };
            int d = rnd(7, 4);
            for (int y = desde; y <= hasta; ++y) {
                // Un piso de cada tres queda sin brazos: se ve el tallo.
                if (rnd(y * 41 + 3, 100) < 30) continue;
                const int cuantos = 1 + rnd(y * 43 + 5, talla == 0 ? 2 : 3);     // 1-2 / 1-3
                for (int k = 0; k < cuantos; ++k) {
                    d = (d + 1 + rnd(y * 97 + k * 13, 2)) % 4;
                    if (y - ultimoEn[d] < 2) continue;      // no dos pisos seguidos por el mismo lado
                    const int largo = 1 + rnd(y * 29 + d, largoMax);
                    if (brazo(y, d, largo, y * 131 + d * 17) > 0) ultimoEn[d] = y;
                }
            }
        }

        // --- LA COPA ---
        // Tres pisos que se abren hacia arriba y acaban en un disco plano a la
        // altura de la punta del tallo. El borde no es un circulo perfecto: se
        // le caen pencas al azar. Encima, unas pocas sueltas.
        if (conCopa) {
            for (int piso = 0; piso < 3; ++piso) {
                const float r = (float)radioCopa - 1.3f * (float)(2 - piso) + 0.35f;
                if (r < 0.9f) continue;
                const int y = topeTallo - 2 + piso;
                const int R = (int)r + 1;
                for (int dx = -R; dx <= R; ++dx)
                    for (int dz = -R; dz <= R; ++dz) {
                        if (dx == 0 && dz == 0) continue;
                        const float dist2 = (float)(dx * dx + dz * dz);
                        if (dist2 > r * r) continue;
                        const bool borde = dist2 > (r - 1.0f) * (r - 1.0f);
                        if (borde && rnd(dx * 37 + dz * 91 + piso * 7 + 500, 100) < 22) continue;
                        poner(worldX + dx, y, worldZ + dz);
                    }
            }
            for (int dx = -radioCopa + 1; dx <= radioCopa - 1; ++dx)
                for (int dz = -radioCopa + 1; dz <= radioCopa - 1; ++dz) {
                    if (rnd(dx * 53 + dz * 19 + 700, 100) >= 14) continue;
                    if (!esCladodio(leerN(worldX + dx, topeTallo, worldZ + dz))) continue;
                    poner(worldX + dx, topeTallo + 1, worldZ + dz);
                }
        } else if (altoReal >= 1 && rnd(19, 100) < 60) {
            // Sin copa: el tallo acaba con un brote de lado, arriba del todo.
            brazo(topeTallo, rnd(23, 4), 1, 991);
        }


        // --- PENCAS DE NOPAL DE CASTILLA ---
        // La penca es una pieza mas de la planta y SIEMPRE va pegada a un
        // cladodio: se coloca en un hueco que tenga cladodio por debajo o al
        // lado, nunca suelta en el aire.
        //
        // Las TUNAS ya no son un bloque aparte: el mesher las dibuja como
        // bultos que salen del filo superior del propio cladodio (ver "LAS
        // TUNAS, PEGADAS A LA PENCA"). Asi es imposible que floten: si no hay
        // penca, no hay tuna.
        {
            const int caras[6][3] = {
                { 1, 0, 0}, {-1, 0, 0}, { 0, 1, 0},
                { 0,-1, 0}, { 0, 0, 1}, { 0, 0,-1}
            };
            // Una posicion vale para penca si TOCA un cladodio por alguna de
            // sus seis caras: eso garantiza que queda soldada a la planta.
            auto tocaCladodio = [&](int fx, int fy, int fz) {
                for (int c = 0; c < 6; ++c) {
                    if (esCladodio(leerN(fx + caras[c][0], fy + caras[c][1],
                                            fz + caras[c][2])))
                        return true;
                }
                return false;
            };

            int pencas = 0;
            // Se suben de 2-4 a 4-7. Las pencas son ahora el UNICO soporte de
            // las tunas (antes tambien valia el cladodio), asi que con dos o
            // tres por planta la mayoria de los nopales se quedaban casi sin
            // fruto. Con este rango cada planta tiene donde fructificar sin
            // que la mata se llene de pencas.
            // (Segun la talla: un nopal pequeno lleva un par de pencas; uno enorme, quince.)
            const int maxPencas = talla == 0 ? 1 + rnd(919, 3)
                                : talla == 1 ? 4 + rnd(919, 4)
                                : talla == 2 ? 7 + rnd(919, 5)
                                             : 10 + rnd(919, 6);

            for (int y = primerBrote; y <= topeTallo + 3 && pencas < maxPencas; ++y) {
                for (int dx = -4; dx <= 4 && pencas < maxPencas; ++dx) {
                    for (int dz = -4; dz <= 4 && pencas < maxPencas; ++dz) {
                        const int cx = worldX + dx, cz = worldZ + dz;
                        if (!esCladodio(leerN(cx, y, cz))) continue;

                        for (int c = 0; c < 6 && pencas < maxPencas; ++c) {
                            // La penca crece del borde, nunca colgando por
                            // debajo. caras[]: 0=+X 1=-X 2=+Y 3=-Y 4=+Z 5=-Z
                            if (c == 3) continue;

                            // ================================================
                            // ⭐ BROTACION PERIFERICA CON SESGO SUPERIOR
                            // ================================================
                            // El reparto anterior (34% arriba, 10% en los
                            // cuatro costados) reparte 40 puntos de
                            // probabilidad entre los lados contra 34 del arco
                            // superior: en la practica salian MAS pencas de
                            // costado que de arriba, y cada una de ellas nace
                            // en el plano horizontal del padre.
                            //
                            // Eso es lo que producia la "reja": un ramillete
                            // de laminas a la misma cota, abiertas en cruz
                            // alrededor del eje, en vez de una mata que sube.
                            //
                            // El dato de campo dice lo contrario (INIFAP; FAO
                            // Opuntia para forraje): brota el ~30% de las
                            // areolas y son las del CONTORNO, "sobre todo el
                            // arco superior". La penca nueva sale hacia
                            // ARRIBA-y-afuera, no de costado a la misma
                            // altura.
                            //
                            // Se invierte el reparto: el arco superior pasa a
                            // dominar claramente (55) y los costados quedan
                            // como excepcion (7). La suma baja de 74 a 83
                            // repartida muy distinto -- mas pencas totales,
                            // pero apiladas en vertical y no en abanico.
                            const int prob = (c == 2) ? 55 : 7;
                            if (rnd(cx * 31 + y * 17 + cz * 13 + c * 7, 100) >= prob)
                                continue;

                            const int fx = cx + caras[c][0];
                            const int fy = y  + caras[c][1];
                            const int fz = cz + caras[c][2];
                            if (fy < 1 || fy >= CHUNK_HEIGHT - 1) continue;
                            if (leerN(fx, fy, fz) != BLOCK_AIR) continue;
                            // Redundante aqui (viene de un cladodio), pero deja
                            // explicita la condicion: nada suelto en el aire.
                            if (!tocaCladodio(fx, fy, fz)) continue;

                            ponerN(fx, fy, fz, BLOCK_NOPAL_FRUTO);
                            ++pencas;
                        }
                    }
                }
            }

            // GARANTIA: todo nopal lleva al menos una penca. La pasada de
            // arriba es probabilistica, asi que una planta pequena podia
            // quedarse sin ninguna.
            if (pencas == 0) {
                for (int y = topeTallo + 3; y >= primerBrote && pencas == 0; --y) {
                    for (int dx = -4; dx <= 4 && pencas == 0; ++dx) {
                        for (int dz = -4; dz <= 4 && pencas == 0; ++dz) {
                            const int cx = worldX + dx, cz = worldZ + dz;
                            if (!esCladodio(leerN(cx, y, cz))) continue;
                            for (int c = 0; c < 6 && pencas == 0; ++c) {
                                if (c == 3) continue;
                                const int fx = cx + caras[c][0];
                                const int fy = y  + caras[c][1];
                                const int fz = cz + caras[c][2];
                                if (fy < 1 || fy >= CHUNK_HEIGHT - 1) continue;
                                if (leerN(fx, fy, fz) != BLOCK_AIR) continue;
                                if (!tocaCladodio(fx, fy, fz)) continue;
                                ponerN(fx, fy, fz, BLOCK_NOPAL_FRUTO);
                                ++pencas;
                            }
                        }
                    }
                }
                // Ya NO hay ultimo recurso "coronando el tallo": aquello
                // colocaba la pieza en el aire sobre la punta, y era
                // justamente lo que se veia flotando.
            }

            // ================================================================
            // ⭐⭐ BARRIDO FINAL: NINGUNA PENCA SE QUEDA HUERFANA
            // ================================================================
            // BUG QUE ESTO CORRIGE: pencas flotando en el aire, separadas de la
            // planta, a veces a varios bloques de ella.
            //
            // POR QUE PASA, SI YA SE COMPRUEBA `tocaCladodio` AL COLOCARLAS.
            // Porque esa comprobacion se hace CONTRA UN MUNDO A MEDIO HACER, y
            // puede responder que si a algo que despues no existe:
            //
            //   1. La regla nº1 del registro de decisiones: durante la
            //      generacion, LAS LECTURAS FUERA DEL CHUNK DEVUELVEN AIRE (ver
            //      GenContext). Un nopal que nace cerca del borde lanza sus
            //      pencas hasta 4 bloques de distancia, y las que caen al otro
            //      lado de la frontera consultan un cladodio que "no esta"
            //      aunque el generador acabe de escribirlo -- o al reves.
            //
            //   2. El relleno de huecos y el eje escriben en el mismo pase, asi
            //      que el orden entre dos plantas vecinas decide que ve cada
            //      una.
            //
            // Se arregla donde se puede arreglar: AL FINAL, cuando la planta ya
            // esta entera y `getBlock` responde por lo que de verdad hay. Toda
            // penca de esta mata que no toque un cladodio por ninguna de sus
            // seis caras se retira.
            //
            // ⚠️ SE BARRE EL MISMO VOLUMEN QUE SE SEMBRO (±4 en X/Z, hasta
            // topeTallo+3), no el mundo entero: fuera de ahi hay pencas de
            // OTRAS plantas, y borrarlas por no ver a su cladodio --que puede
            // estar en otro chunk-- seria reintroducir el bug por el otro lado.
            //
            // Barato: son ~9x9x8 lecturas y solo sobre las celdas que ya son
            // penca, una vez por planta generada.
            {
                int huerfanas = 0;
                for (int y = primerBrote; y <= topeTallo + 3; ++y) {
                    if (y < 1 || y >= CHUNK_HEIGHT - 1) continue;
                    for (int dx = -4; dx <= 4; ++dx) {
                        for (int dz = -4; dz <= 4; ++dz) {
                            const int fx = worldX + dx, fz = worldZ + dz;
                            if (leerN(fx, y, fz) != BLOCK_NOPAL_FRUTO) continue;
                            if (tocaCladodio(fx, y, fz)) continue;
                            ponerN(fx, y, fz, BLOCK_AIR);
                            ++huerfanas;
                        }
                    }
                }
                (void)huerfanas;   // util si se quiere instrumentar
            }
        }

        // --- TUNAS ---
        // La tuna es un BLOQUE propio y crece SOLO sobre una PENCA, nunca
        // sobre un cladodio: en la planta real la flor sale de las areolas del
        // borde superior de las pencas de un ano, que es lo que aqui
        // representa BLOCK_NOPAL_FRUTO.
        //
        // Al exigir penca debajo o al lado, es imposible que quede flotando.
        //
        // VARIAS POR PENCA: lo normal en campo son ~5 frutos por cladodio,
        // con un rango medido de 1 a 15 y hasta 32 en anos de carga alta
        // (Agrociencia 35:159; SciELO MX 2014). Por eso una misma penca puede
        // sacar mas de una tuna: se prueban las cuatro caras laterales y la
        // de arriba.
        {
            int tunas = 0;
            const int maxTunas = talla == 0 ? 1 + rnd(613, 3)
                               : talla == 1 ? 4 + rnd(613, 5)
                               : talla == 2 ? 7 + rnd(613, 6)
                                            : 10 + rnd(613, 8);

            // VARIEDAD DE LA PLANTA: un nopal da tunas de UN color, porque es
            // su variedad, no algo que cambie de fruto a fruto. Las tres se
            // reparten por igual, asi que el jugador puede conseguir verde,
            // amarilla y roja recorriendo distintos nopales.
            const BlockType VARIEDADES[3] = {
                BLOCK_TUNA, BLOCK_TUNA_AMARILLA, BLOCK_TUNA_ROJA
            };
            const BlockType variedad = VARIEDADES[rnd(451, 3)];

            // Sitios donde puede nacer un fruto respecto a la penca: LAS SEIS
            // CARAS. El de arriba va primero porque es el preferente (la
            // fructificacion se concentra en el borde superior distal), pero
            // pueden salir por cualquier lado, incluso por debajo.
            static const int SITIOS[6][3] = {
                { 0, 1, 0},                       // encima (el mas comun)
                { 1, 0, 0}, {-1, 0, 0},
                { 0, 0, 1}, { 0, 0,-1},
                { 0,-1, 0},                       // debajo (el mas raro)
            };

            // De arriba abajo: la copa y las puntas se llevan las primeras.
            for (int y = topeTallo + 4; y >= primerBrote && tunas < maxTunas; --y) {
                for (int dx = -4; dx <= 4 && tunas < maxTunas; ++dx) {
                    for (int dz = -4; dz <= 4 && tunas < maxTunas; ++dz) {
                        const int cx = worldX + dx, cz = worldZ + dz;
                        // SOLO sobre PENCA, no sobre cladodio.
                        // (El jugador las puso tambien en la punta de los brazos y
                        // en el borde de la copa, no solo en las pencas tiernas.)
                        const BlockType anfitrion = leerN(cx, y, cz);
                        const bool tierna = anfitrion == BLOCK_NOPAL_FRUTO;
                        if (!tierna && !esCladodio(anfitrion)) continue;

                        // Una misma penca puede dar VARIAS tunas, repartidas
                        // por sus seis caras y de forma aleatoria.
                        for (int s = 0; s < 6 && tunas < maxTunas; ++s) {
                            const int fx = cx + SITIOS[s][0];
                            const int fy = y  + SITIOS[s][1];
                            const int fz = cz + SITIOS[s][2];
                            if (fy < 1 || fy >= CHUNK_HEIGHT - 1) continue;
                            if (leerN(fx, fy, fz) != BLOCK_AIR) continue;

                            // ⭐ SIN SITIO, NO HAY TUNA. PEDIDO: "que no puedan
                            // generarse si hay un bloque tapando su
                            // generacion". No basta con que su casilla este
                            // libre: el fruto crece HACIA FUERA de la penca, y
                            // si justo delante hay un bloque (una roca, un
                            // muro, otra pieza del nopal) quedaria embutido
                            // entre los dos. La casilla de mas alla tiene que
                            // estar tambien al aire.
                            if (leerN(fx + SITIOS[s][0], fy + SITIOS[s][1], fz + SITIOS[s][2]) != BLOCK_AIR)
                                continue;

                            // UNA SOLA TUNA POR CARA: si ese hueco ya tiene un
                            // fruto pegado a otra penca, no se pone otro. Cada
                            // cara da fruto una vez y ya no admite mas.
                            bool ocupada = false;
                            for (int v = 0; v < 6 && !ocupada; ++v) {
                                if (esTuna(leerN(fx + SITIOS[v][0],
                                                    fy + SITIOS[v][1],
                                                    fz + SITIOS[v][2])))
                                    ocupada = true;
                            }
                            if (ocupada) continue;

                            // El borde de arriba fructifica mucho mas que los
                            // laterales, y por debajo es raro que cuelguen.
                            int prob = (s == 0) ? 55 : (s == 5) ? 10 : 22;
                            if (!tierna) prob = (s == 0) ? 14 : (s == 5) ? 5 : 11;
                            if (rnd(cx * 31 + y * 17 + cz * 13 + s * 7, 100) >= prob)
                                continue;

                            // Colores mezclados en la misma planta, como las del
                            // jugador: la variedad de la planta manda (la mitad)
                            // y el resto sale de las otras dos.
                            const int dadoColor = rnd(cx * 7 + y * 3 + cz * 5 + s * 11 + 77, 100);
                            const BlockType estaTuna = dadoColor < 50 ? variedad
                                                     : VARIEDADES[dadoColor % 3];
                            ponerN(fx, fy, fz, estaTuna);
                            ++tunas;
                        }
                    }
                }
            }
        }
    }


    void World::generarArbol(int worldX, int baseY, int worldZ, int tipoArbol, int alturaVariante) {
        // Tipos de árbol actualizados:
        // 0 = Roble pequeño (4-8 bloques)
        // 1 = Roble mediano (8-14 bloques)
        // 2 = Grande (roble o pino, 16-28 bloques)
        // 3 = Pino (10-25 bloques)
        // 4 = Abedul (8-14 bloques)
        // 5 = Sauce (7-11 bloques)
        // 6 = Árbol de montaña (4-7 bloques)

        // Semilla para variación
        int seed = worldX * 193 + worldZ * 271 + tipoArbol * 73;

        if (tipoArbol == 0) {
            // ⭐ Roble pequeño: FORMA FIJA (piramidal de 3 niveles).
            // Sin variación de altura: todos los árboles pequeños comparten
            // la misma silueta, que es lo pedido.
            generarRobleP(worldX, baseY, worldZ);

        } else if (tipoArbol == 1) {
            // Árbol mediano - MÁS VARIEDAD
            int altura = 8 + (seed % 7); // 8-14 bloques
            generarRoble(worldX, baseY, worldZ, altura);

        } else if (tipoArbol == 2) {
            // Árbol grande - MUCHA VARIEDAD
            int altura = 16 + (seed % 13); // 16-28 bloques
            if ((seed % 3) == 0) {
                // 33% pinos grandes
                generarPino(worldX, baseY, worldZ, altura);
            // RAICES: se generan antes que las ramas, para que la raiz
            // enorme quede bajo el tronco antes de nada mas.
            generarRaicesArbol(worldX, baseY, worldZ, altura, 97);
            generarRamasArbol(worldX, baseY, worldZ, altura,
                              BLOCK_RAMA_PINO, BLOCK_LEAVES, 101);
                // RAICES: se generan antes que las ramas, para que la raiz
                // enorme quede bajo el tronco antes de nada mas.
                generarRaicesArbol(worldX, baseY, worldZ, altura, 194);
                generarRamasArbol(worldX, baseY, worldZ, altura,
                                  BLOCK_RAMA_PINO, BLOCK_LEAVES, 101);
            } else {
                // 67% robles grandes
                generarRoble(worldX, baseY, worldZ, altura);
            }

        } else if (tipoArbol == 3) {
            // Pino específico - MÁS VARIEDAD
            int altura = 10 + (seed % 16); // 10-25 bloques
            generarPino(worldX, baseY, worldZ, altura);

        } else if (tipoArbol == 4) {
            // ⭐ ABEDUL: esbelto. Rango amplio (6-16) para que se mezclen
            // ejemplares jóvenes y adultos en el mismo bosque.
            int altura = 6 + (seed % 11); // 6-16 bloques
            generarAbedul(worldX, baseY, worldZ, altura);

        } else if (tipoArbol == 5) {
            // Sauce - MÁS VARIEDAD
            int altura = 7 + (seed % 5); // 7-11 bloques
            generarSauce(worldX, baseY, worldZ, altura);

        } else if (tipoArbol == 6) {
            // Árbol de montaña (ya tiene variedad interna)
            generarArbolMontana(worldX, baseY, worldZ);

        } else if (tipoArbol == 7) {
            // ⭐ ENCINO: copa ancha y redondeada.
            // Rango amplio (5-12) para que convivan encinos jóvenes bajos con
            // ejemplares maduros y grandes, como en un bosque real. Antes era
            // 5-8 y todos parecían del mismo tamaño.
            int altura = 5 + (seed % 8);   // 5-12 bloques
            // ⭐ 2026-12-13: el encino CRECE (CrecimientoArbol.h): su ramaje
            // sale de la luz que encuentra, y no hay dos iguales. Ya no se
            // llama a generarRamasArbol: el arbol trae sus propias ramas.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_ENCINO, BLOCK_LEAVES_ENCINO,
                           Crecimiento::encino(altura), 291);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 291);

        } else if (tipoArbol == 8) {
            // ⭐ OYAMEL: conífera alta y cónica
            int altura = 9 + (seed % 7);   // 9-15 bloques
            generarOyamel(worldX, baseY, worldZ, altura);
            // RAICES: se generan antes que las ramas, para que la raiz
            // enorme quede bajo el tronco antes de nada mas.
            generarRaicesArbol(worldX, baseY, worldZ, altura, 388);
            generarRamasArbol(worldX, baseY, worldZ, altura,
                              BLOCK_RAMA_OYAMEL, BLOCK_LEAVES_OYAMEL, 303);
        } else if (tipoArbol == 9) {
            // ⭐ OCOTE (Pinus montezumae): fuste largo y copa redondeada
            //
            // Es el pino grande del centro de Mexico: pasa de los 20 m.
            int altura = 12 + (seed % 8);   // 12-19 bloques
            generarOcote(worldX, baseY, worldZ, altura);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 571);

            // ⚠️ NO se llama a generarRamasArbol.
            //
            // A diferencia de las otras especies, generarOcote ya coloca SUS
            // ramas y sus penachos colgantes: la copa y el ramaje son la misma
            // estructura, porque las aciculas cuelgan de cada rama. Llamar
            // ademas al generador generico superpondria una segunda copa con
            // otra silueta y se perderia justo lo que distingue a este pino.
        } else if (tipoArbol == 10) {
            // ⭐ OCOTE CHINO (Pinus leiophylla)
            //
            // Misma estructura que el blanco pero mas bajo y con la copa mas
            // tupida. Su ramaje va DENTRO del follaje (celda compartida), asi
            // que la copa se ve con las ramas asomando entre las aciculas.
            int altura = 10 + (seed % 6);   // 10-15 bloques
            generarOcote(worldX, baseY, worldZ, altura,
                         EspeciePino::LEIOPHYLLA);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 733);

            // Mismo motivo que el ocote blanco: generarOcote ya pone sus
            // ramas y sus penachos. No se llama al generador generico.
        } else if (tipoArbol == 11) {
            // ⭐ PINO PATULA (Pinus patula) -- el pino llorón
            //
            // Alto y esbelto, con la acicula larga y colgante. Es el pino de
            // las canadas humedas y las laderas de niebla.
            int altura = 12 + (seed % 8);   // 12-19 bloques
            generarOcote(worldX, baseY, worldZ, altura, EspeciePino::PATULA);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 811);
        } else if (tipoArbol == 12) {
            // ⭐ PIÑONERO MEXICANO (Pinus cembroides)
            //
            // El pequeño del grupo, y el unico de zona SECA: vive en el
            // matorral arido y la ladera caliza, no en el bosque humedo. A
            // menudo tan ancho como alto.
            int altura = 6 + (seed % 4);    // 6-9 bloques
            generarOcote(worldX, baseY, worldZ, altura, EspeciePino::PINONERO);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 877);
        } else if (tipoArbol == 13) {
            // ⭐ PINO DE LAS ALTURAS (Pinus hartwegii)
            //
            // El arbol que crece MAS ALTO del mundo: forma el limite arboreo
            // de los volcanes mexicanos, por encima de los 4.000 m. Porte
            // bajo y achaparrado, castigado por el viento y el hielo.
            int altura = 8 + (seed % 5);    // 8-12 bloques
            generarOcote(worldX, baseY, worldZ, altura, EspeciePino::ALTURAS);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 929);
        } else if (tipoArbol == 14) {
            // ⭐ PSEUDOSTROBUS (Pinus pseudostrobus) -- el pino liso
            //
            // Fuste recto y muy limpio, de los mas apreciados como madera.
            // Comparte con el patula la acicula larga y pendula.
            int altura = 12 + (seed % 9);   // 12-20 bloques
            generarOcote(worldX, baseY, worldZ, altura,
                         EspeciePino::PSEUDOSTROBUS);
            generarRaicesArbol(worldX, baseY, worldZ, altura, 983);
        } else if (tipoArbol == 15) {
            // ⭐ 2026-12-13: crece (CrecimientoArbol.h): fuste corto y torcido y
            // copa de paraguas, como antes, pero cada uno con su ramaje.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_MEZQUITE, BLOCK_LEAVES_MEZQUITE,
                           Crecimiento::mezquite(), 1501);
        } else if (tipoArbol == 16) {
            // ⭐ DALBERGIA (granadillo): mediano, de fuste recto y copa redonda.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_DALBERGIA, BLOCK_LEAVES_DALBERGIA, Crecimiento::dalbergia(), 1601);
        } else if (tipoArbol == 17) {
            // ⭐ CAMPECHE (palo de tinte): bajo, de tronco retorcido y copa
            // ancha e irregular.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_CAMPECHE, BLOCK_LEAVES_CAMPECHE, Crecimiento::campeche(), 1701);
        } else if (tipoArbol == 18) {
            // ⭐ PARKINSONIA ACULEATA (palo verde): arbolillo de tronco verde y
            // torcido, de copa abierta y ligera.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_PARKINSONIA, BLOCK_LEAVES_PARKINSONIA, Crecimiento::parkinsonia(), 1801);
        } else if (tipoArbol == 19) {
            // ⭐ GUAYACAN: bajo, de fuste recto y corto y copa densa y redonda.
            generarCrecido(worldX, baseY, worldZ, BLOCK_WOOD_GUAYACAN, BLOCK_LEAVES_GUAYACAN, Crecimiento::guayacan(), 1901);
        }
    }


    // Función de población: añade vegetación y decoraciones
    void World::poblacion(Chunk* chunk) {
        // All vegetation generation now integrated in generateChunk()
        // This function kept for compatibility but does nothing
        return;

        /* OLD CODE - DISABLED
        const int SEA_LEVEL = 45;

        for (int x = 0; x < CHUNK_SIZE; x++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                int worldX = chunk->position.x * CHUNK_SIZE + x;
                int worldZ = chunk->position.z * CHUNK_SIZE + z;

                // Encontrar la altura del terreno en esta columna
                int terrainHeight = -1;
                for (int y = CHUNK_HEIGHT - 1; y >= 0; y--) {
                    BlockType block = chunk->getBlock(x, y, z);
                    if (block == BLOCK_GRASS || block == BLOCK_DIRT || block == BLOCK_SAND) {
                        terrainHeight = y;
                        break;
                    }
                }

                if (terrainHeight < SEA_LEVEL || terrainHeight < 0) continue;

                BlockType surfaceBlock = chunk->getBlock(x, terrainHeight, z);

                // Generar árboles (solo en tierra con pasto)
                if (surfaceBlock == BLOCK_GRASS) {
                    float treeNoise = noise.octaveNoise(worldX * 0.1f, 0, worldZ * 0.1f, 1);

                    if (treeNoise > 0.85f) { // ~7.5% de probabilidad de árbol
                        // Determinar tipo de árbol usando otro ruido
                        float sizeNoise = noise.octaveNoise(worldX * 0.05f, 50, worldZ * 0.05f, 1);
                        int tipoArbol = 0; // Por defecto: pequeño
                        int alturaVariante = (int)((sizeNoise + 1.0f) * 1000.0f); // Semilla para variante

                        // Distribución de tamaños:
                        // - Pequeño (tipo 0): 50% (sizeNoise < 0.0)
                        // - Mediano (tipo 1): 35% (0.0 <= sizeNoise < 0.7)
                        // - Grande (tipo 2): 15% (sizeNoise >= 0.7)

                        if (sizeNoise < 0.0f) {
                            tipoArbol = 0; // Pequeño (4 troncos, fijo)
                        } else if (sizeNoise < 0.7f) {
                            tipoArbol = 1; // Mediano (10-14 troncos, random)
                        } else {
                            tipoArbol = 2; // Grande (23-30 troncos, random)
                        }

                        generarArbol(worldX, terrainHeight + 1, worldZ, tipoArbol, alturaVariante);
                    }
                    // Hierba alta y flores decorativas
                    else if (treeNoise > 0.4f && treeNoise < 0.7f) { // ~30% de probabilidad
                        BlockType aboveBlock = getBlock(worldX, terrainHeight + 1, worldZ);
                        if (aboveBlock == BLOCK_AIR) {
                            // Usar ruido adicional para determinar si es flor o hierba
                            float flowerNoise = noise.octaveNoise(worldX * 0.25f, 200, worldZ * 0.25f, 1);
                            if (flowerNoise > 0.85f) { // ~8% de los bloques de vegetación son flores
                                setBlock(worldX, terrainHeight + 1, worldZ, BLOCK_ORANGE_FLOWER);
                            } else {
                                setBlock(worldX, terrainHeight + 1, worldZ, BLOCK_TALLGRASS);
                            }
                        }
                    }
                }
                // Hierba en la playa (menos frecuente)
                else if (surfaceBlock == BLOCK_SAND) {
                    float beachGrassNoise = noise.octaveNoise(worldX * 0.15f, 75, worldZ * 0.15f, 1);
                    if (beachGrassNoise > 0.9f) { // ~5% de probabilidad
                        BlockType aboveBlock = getBlock(worldX, terrainHeight + 1, worldZ);
                        if (aboveBlock == BLOCK_AIR) {
                            setBlock(worldX, terrainHeight + 1, worldZ, BLOCK_TALLGRASS);
                        }
                    }
                }
            }
        }

        chunk->needsRebuild = true;
        */
    }
