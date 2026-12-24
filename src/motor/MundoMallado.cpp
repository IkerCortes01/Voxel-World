// ============================================================================
// ⭐ MUNDO: MALLADO -- LA MALLA DE CADA CHUNK Y SU SUBIDA A LA GPU
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"


    // ------------------------------------------------------------------------
    // EL WORKER DE MALLADO
    // ------------------------------------------------------------------------
    // Saca una posicion de la cola, busca el chunk, construye su geometria y
    // deja el resultado para el hilo principal. No toca OpenGL ni una vez.
    // ------------------------------------------------------------------------
    // RECOGER LO QUE LOS WORKERS HAYAN TERMINADO
    // ------------------------------------------------------------------------
    // Solo hilo principal: aqui se suben los VBOs, que es lo unico del mallado
    // que exige contexto de OpenGL.
    //
    // Devuelve cuantas mallas se integraron.
    int World::integrarMallasDeWorkers(int tope) {
        std::vector<MallaPendiente> lote;
        {
            std::lock_guard<std::mutex> lock(mallaDoneMutex);
            if (mallaDone.empty()) return 0;

            // Se coge un LOTE ACOTADO, no todo lo que haya. Subir VBOs cuesta,
            // y vaciar la lista entera en un frame produciria justo el tiron
            // que se intenta evitar -- solo que en otro sitio.
            // ⭐ LAS MALLAS DEL JUGADOR SE COGEN PRIMERO.
            //
            // BUG QUE ESTO CORRIGE: al romper un bloque, su chunk tardaba hasta
            // 2,2 SEGUNDOS en volver a verse (medido: peor=2199 ms, media
            // inicial 613 ms) -- primero invisible, luego aparecia.
            //
            // El chunk urgente ya entraba el primero a la cola de ENTRADA
            // (push_front) y se mallaba enseguida. Pero esta lista -- la de
            // SALIDA, las mallas ya construidas esperando subir a la GPU -- se
            // vaciaba en estricto orden de llegada, y se midio con 73 mallas
            // dentro. Da igual lo rapido que se construya la malla del jugador
            // si luego espera detras de setenta.
            //
            // Se ordena de forma ESTABLE poniendo delante las de chunks
            // marcados como urgentes. Estable para no alterar el orden relativo
            // del resto, que llega ya priorizado por distancia.
            //
            // Cuesta una pasada sobre una lista de decenas de elementos, una
            // vez por frame. Nada comparado con los 2 segundos que ahorra.
            std::stable_sort(mallaDone.begin(), mallaDone.end(),
                [](const MallaPendiente& a, const MallaPendiente& b) {
                    const bool ua = a.chunk && a.chunk->urgentePorJugador;
                    const bool ub = b.chunk && b.chunk->urgentePorJugador;
                    return ua && !ub;
                });

            // ⭐ Y LAS URGENTES NO CUENTAN CONTRA EL TOPE.
            //
            // El tope existe para que subir VBOs no rompa el frame, y con la
            // carga alta el regulador lo baja hasta 1. Si la malla del jugador
            // tuviera que competir por ese unico hueco, seguiria esperando
            // varios frames aunque vaya la primera de la lista.
            //
            // Son POCAS por definicion -- las que el jugador toca, casi siempre
            // una y sus vecinos de frontera -- asi que ampliar el lote por
            // ellas no desborda nada.
            int urgentesDelante = 0;
            for (const MallaPendiente& m : mallaDone) {
                if (!m.chunk || !m.chunk->urgentePorJugador) break;
                ++urgentesDelante;
            }

            const int topeEfectivo = tope > urgentesDelante ? tope : urgentesDelante;
            const int n = (int)mallaDone.size() < topeEfectivo
                        ? (int)mallaDone.size() : topeEfectivo;
            lote.reserve(n);
            for (int i = 0; i < n; ++i) {
                lote.push_back(std::move(mallaDone[i]));
            }
            mallaDone.erase(mallaDone.begin(), mallaDone.begin() + n);
        }

        int integradas = 0;
        for (MallaPendiente& r : lote) {
            mallaInFlight.erase(r.pos);

            // Aqui SI se puede usar getChunk: esto corre en el hilo principal,
            // que es el dueño del mapa. Se comprueba que el chunk siga siendo
            // el mismo objeto -- si se descargo y el pool reciclo su hueco, el
            // puntero de la cola ya no vale.
            Chunk* c = getChunk(r.pos);
            if (!c || c != r.chunk) {
                // El chunk se descargo mientras se mallaba. No hay nada que
                // soltar (se fue con el chunk) ni nada que subir.
                ++g_diagDescartadasPos;
                continue;
            }

            // ⭐ DOS FORMAS DE NO TENER MALLA, Y LAS DOS SE REINTENTAN.
            //
            //   !r.ok            el worker lanzo una excepcion.
            //   !r.malla.valida  el mesher salio antes de construir nada (por
            //                    ejemplo esperando a que carguen los vecinos).
            //
            // El segundo caso hay que mirarlo aparte: el worker marca ok=true
            // en cuanto buildChunkMesh vuelve sin excepcion, aunque no haya
            // llegado a mallar. Sin esta comprobacion se subia una malla sin
            // batches como si fuera buena, lo que BORRA la geometria que el
            // chunk ya tenia y lo deja invisible.
            //
            // Ojo con no confundirlo con un chunk de puro aire: ese tiene
            // valida=true y batches vacios, y es un resultado correcto que SI
            // hay que integrar (para que borre lo que hubiera antes).
            if (!r.ok || !r.malla.valida) {
                ++g_diagDescartadasNoOk;
                // TEMPORAL: ¿se descarta la malla de algo que el jugador acaba
                // de tocar? Eso seria el retraso que se esta buscando.
                if (c->tInvalidado > 0.0) ++g_nDescarteUrgente;
                // El worker no pudo: se suelta el candado.
                c->isUpdatingMesh.store(false, std::memory_order_release);

                // ⭐ NO SE REENCOLA A CIEGAS. SE ESPERA AL VECINO.
                //
                // Aqui habia un `needsRebuild = true` incondicional, y era un
                // ciclo caro: el chunk volvia a la cola en el MISMO frame, un
                // worker lo cogia, encontraba al mismo vecino todavia ausente y
                // devolvia otra malla invalida. Una y otra vez hasta que el
                // vecino llegaba por su cuenta.
                //
                // Medido caminando 40 s: 868 mallados con la foto incompleta
                // para 94 costuras reales. O sea que ~9 de cada 10 pasadas del
                // mesher -- la parte mas cara del motor, ~330.000 iteraciones de
                // celda cada una -- eran trabajo tirado, y ademas ocupaban los
                // huecos de worker que necesitaban los chunks que SI podian
                // mallarse.
                //
                // Ahora solo se reencola si hay alguna posibilidad de que salga
                // mejor: si los cuatro vecinos ya estan. Si no, el chunk se
                // queda en ESPERA_VECINO sin pedir nada, y lo despierta:
                //
                //   - integrateGeneratedChunks, que marca a los cuatro vecinos
                //     en cuanto uno nuevo entra (que es justo lo que faltaba), o
                //   - el vigilante a los 6 s con FORZAR_MALLADO, si el vecino no
                //     va a llegar nunca (borde del mundo cargado).
                //
                // ⚠️ Esto NO es la espera preventiva que hubo que quitar de
                // updateChunks. Aquella retenia el chunk ANTES de encolarlo,
                // suponiendo el resultado; esta actua DESPUES, con la respuesta
                // del mesher en la mano. La diferencia importa: aquella creaba
                // un frente de 20+ chunks esperandose en cascada porque nadie
                // llegaba a mirar la foto. Aqui la foto ya se miro.
                bool puedeMejorar = true;
                {
                    const Vec3i vec[4] = {
                        Vec3i(c->position.x + 1, 0, c->position.z),
                        Vec3i(c->position.x - 1, 0, c->position.z),
                        Vec3i(c->position.x, 0, c->position.z + 1),
                        Vec3i(c->position.x, 0, c->position.z - 1)
                    };
                    for (const Vec3i& v : vec) {
                        auto iv = chunks.find(v);
                        if (iv == chunks.end() || !iv->second || !iv->second->isGenerated) {
                            puedeMejorar = false;
                            break;
                        }
                    }
                }
                c->needsRebuild = puedeMejorar;

                // ⭐ UN CHUNK QUE YA SE VE NO DEJA DE VERSE POR ESTO.
                //
                // Sus batches siguen intactos -- aqui no se ha tocado la
                // geometria, solo se ha descartado una malla nueva que no valia.
                // Asi que mandarlo a ESPERA_VECINO seria mentir sobre lo que el
                // jugador tiene delante: el chunk esta dibujado y es correcto.
                //
                // Y no es cosmetico. El estado lo leen la niebla adaptativa
                // (radioVisibleSeguro cuenta solo los LISTO para decidir hasta
                // donde abrir) y el vigilante. Con un chunk visible marcado como
                // "esperando", la niebla se cierra sobre terreno que SI esta
                // dibujado: el mundo se estrecha de golpe y vuelve a abrirse un
                // instante despues. Eso es parpadeo, y del que mas se nota
                // porque afecta a la vista entera, no a una costura.
                //
                // Solo baja a ESPERA_VECINO el que de verdad no tiene nada que
                // enseñar.
                if (c->batches.empty()) {
                    // El estado se marca AQUI y no en el worker: estos campos
                    // los lee y escribe el hilo principal, y tocarlos desde
                    // otro hilo seria una carrera. La causa mas comun de volver
                    // de vacio es que faltaran vecinos, asi que el chunk queda
                    // vigilado y, si el vecino no llega en 6 s, el vigilante
                    // fuerza el mallado.
                    c->cambiarEstado(Streaming::Estado::ESPERA_VECINO, glfwGetTime());
                }
                continue;
            }

            // El candado sigue puesto desde que el worker entro en
            // buildChunkMesh. El guard se lo queda hasta el swap de batches,
            // igual que en el camino sincrono.
            GuardMallado guard(c);
            subirMallaAGPU(c, r.malla, r.malla.texturasFaltantes, guard);
            ++integradas;
            ++g_diagIntegradas;
        }
        return integradas;
    }


    // ========================================================================
    // ⭐ LA FOTO DEL BORDE SE TOMA AQUI, EN EL HILO PRINCIPAL
    // ========================================================================
    // Devuelve true si los cuatro vecinos estaban presentes y generados.
    //
    // POR QUE ESTA FUNCION EXISTE, SI EL MESHER YA COPIABA EL BORDE.
    //
    // El mesher tomaba la foto EL MISMO, y para eso necesitaba primero los
    // cuatro punteros:
    //
    //     Chunk* northChunk = getChunk(northChunkPos);   // <- lee `chunks`
    //     ...
    //     bordeVec.norte.poner(i, y, northChunk->getBlock(i, y, 0));
    //
    // Con el mallado en el hilo principal eso era seguro. Con workers no: esas
    // cuatro llamadas a getChunk() hacen `chunks.find()` sobre un std::map que
    // el hilo principal reestructura con insert() y erase() sin ningun mutex.
    // Recorrer un arbol rojo-negro mientras otro hilo lo reequilibra puede
    // devolver basura o saltar a un nodo a medio enlazar.
    //
    // Y aunque el find() saliera bien, los punteros devueltos se
    // desreferencian durante las ~40 lineas de la copia. La descarga por
    // distancia respeta el candado DEL CHUNK QUE SE MALLA, pero no el de sus
    // vecinos: nada impedia que uno de los cuatro volviera al pool justo ahi.
    // Y el pool RECICLA, asi que el puntero no apunta a memoria liberada:
    // apunta a otro chunk del mundo.
    //
    // Trayendo la captura aqui, el worker recibe un objeto que es SUYO y que
    // nadie mas toca. Es la misma razon por la que el borde se copiaba en vez
    // de guardarse por puntero; lo que faltaba era mover el momento de la copia
    // al unico hilo donde leer el mapa es legitimo.
    bool World::capturarBorde(Chunk* chunk, Render::BordeVecinos& borde) {
        // Las medidas del snapshot tienen que ser las del motor. Si alguien
        // cambia una de las dos, el build para aqui en vez de leer fuera del
        // vector en un hilo de trabajo.
        static_assert(Render::BORDE_LADO == CHUNK_SIZE,
                      "BordeVecinos y el motor no coinciden en el lado del chunk");
        static_assert(Render::BORDE_ALTO == CHUNK_HEIGHT,
                      "BordeVecinos y el motor no coinciden en la altura del chunk");

        borde.limpiar();
        if (!chunk) return false;

        Chunk* northChunk = getChunk(Vec3i(chunk->position.x, 0, chunk->position.z + 1));
        Chunk* southChunk = getChunk(Vec3i(chunk->position.x, 0, chunk->position.z - 1));
        Chunk* eastChunk  = getChunk(Vec3i(chunk->position.x + 1, 0, chunk->position.z));
        Chunk* westChunk  = getChunk(Vec3i(chunk->position.x - 1, 0, chunk->position.z));

        // Se copia la columna del vecino que TOCA a este chunk:
        //   norte (+Z) -> su z=0        sur (-Z) -> su z=15
        //   este  (+X) -> su x=0        oeste (-X) -> su x=15
        // Cada celda copia DOS cosas: el bloque y su nivel de luz. Las dos
        // hacen falta porque el mesher tenia dos funciones leyendo los vecinos
        // (getNeighborBlockCached y faceLightLevel).
        // ⭐ Solo hasta el techo del terreno de cada vecino: por encima,
        // reservar() ya deja aire a plena luz, que es exactamente lo que hay.
        // A 512 de alto eran 65.000 lecturas por chunk encolado, en el hilo
        // principal; con el techo quedan en una quinta parte.
        if (northChunk && northChunk->isGenerated) {
            borde.norte.reservar();
            for (int i = 0; i < CHUNK_SIZE; ++i)
                for (int y = 0, top = northChunk->techoTerreno(); y < top; ++y) {
                    borde.norte.poner(i, y, northChunk->getBlock(i, y, 0));
                    borde.norte.ponerLuz(i, y, northChunk->getLightLevel(i, y, 0));
                }
        }
        if (southChunk && southChunk->isGenerated) {
            borde.sur.reservar();
            for (int i = 0; i < CHUNK_SIZE; ++i)
                for (int y = 0, top = southChunk->techoTerreno(); y < top; ++y) {
                    borde.sur.poner(i, y, southChunk->getBlock(i, y, CHUNK_SIZE - 1));
                    borde.sur.ponerLuz(i, y, southChunk->getLightLevel(i, y, CHUNK_SIZE - 1));
                }
        }
        if (eastChunk && eastChunk->isGenerated) {
            borde.este.reservar();
            for (int i = 0; i < CHUNK_SIZE; ++i)
                for (int y = 0, top = eastChunk->techoTerreno(); y < top; ++y) {
                    borde.este.poner(i, y, eastChunk->getBlock(0, y, i));
                    borde.este.ponerLuz(i, y, eastChunk->getLightLevel(0, y, i));
                }
        }
        if (westChunk && westChunk->isGenerated) {
            borde.oeste.reservar();
            for (int i = 0; i < CHUNK_SIZE; ++i)
                for (int y = 0, top = westChunk->techoTerreno(); y < top; ++y) {
                    borde.oeste.poner(i, y, westChunk->getBlock(CHUNK_SIZE - 1, y, i));
                    borde.oeste.ponerLuz(i, y, westChunk->getLightLevel(CHUNK_SIZE - 1, y, i));
                }
        }

        return borde.completo();
    }


    // `indice` es el hueco de baliza que le toca a este hilo. Se asigna al
    // crearlo (no se reparte con un contador atomico dentro del hilo) para que
    // sea estable y reproducible: el worker 2 es siempre el worker 2, tambien
    // entre arranques, lo que hace comparables dos logs distintos.
    void World::mallaWorker(int indice) {
        t_indiceWorkerMalla = indice;

        while (mallaRunning.load()) {
            EncargoMalla enc{ nullptr, Vec3i(0, 0, 0), Render::BordeVecinos{}, false };
            {
                std::unique_lock<std::mutex> lock(mallaQueueMutex);
                mallaQueueCV.wait_for(lock, std::chrono::milliseconds(50),
                    [this] { return !mallaQueue.empty() || !mallaRunning.load(); });
                if (!mallaRunning.load()) return;
                if (mallaQueue.empty()) continue;
                // Se MUEVE, no se copia: el encargo lleva la foto del borde
                // (~160 KB en vectores a 512 de alto) y copiarla aqui, con el
                // mutex de la cola cogido, ponia en fila a los tres workers.
                enc = std::move(mallaQueue.front());
                mallaQueue.pop_front();
            }

            MallaPendiente res;
            res.chunk = enc.chunk;
            res.pos   = enc.pos;
            res.ok    = false;

            try {
                // ⚠️ NO SE LLAMA A getChunk() DESDE AQUI.
                //
                // getChunk lee el mapa `chunks`, que el hilo principal
                // modifica sin proteccion. Se usa el puntero que vino en la
                // cola, que es valido porque el chunk se encolo con el candado
                // puesto y la descarga respeta el candado (ver la nota de
                // EncargoMalla y la guarda de chunksToRemove).
                //
                // ⭐ Y LA FOTO DEL BORDE VIENE HECHA, por lo mismo. Hasta ahora
                // el mesher la tomaba el mismo, lo que le obligaba a llamar a
                // getChunk() cuatro veces DESDE ESTE HILO para localizar a los
                // vecinos. Pasandola ya tomada, esta funcion cumple lo que su
                // propio comentario prometia: cero accesos al mapa compartido.
                if (enc.chunk && enc.chunk->isGenerated) {
                    // ⭐ ENTRADA Y SALIDA CON GUARD RAII, NO A MANO.
                    //
                    // `dentro` y la baliza tienen que desarmarse SIEMPRE, y una
                    // excepcion a mitad del mesher se salta cualquier linea que
                    // pongamos despues de la llamada. Desarmarlo en el catch
                    // tampoco vale: la excepcion puede saltar antes de haberlo
                    // armado, y entonces se restaria de mas y el contador
                    // quedaria en negativo.
                    //
                    // El destructor de un objeto local corre en los tres
                    // caminos (return, final, y desenrollado por excepcion), que
                    // es exactamente la garantia que hace falta. Es el mismo
                    // razonamiento que llevo a GuardMallado para el candado.
                    struct GuardBaliza {
                        BalizaWorker* b;
                        explicit GuardBaliza(const Vec3i& pos) : b(nullptr) {
                            g_diagWorkerEntradas.fetch_add(1);
                            g_diagWorkerDentro.fetch_add(1);
                            if (t_indiceWorkerMalla >= 0 &&
                                t_indiceWorkerMalla < MAX_WORKERS_MALLA) {
                                b = &g_baliza[t_indiceWorkerMalla];
                                b->chunkX.store(pos.x);
                                b->chunkZ.store(pos.z);
                                b->fase.store(0);
                                b->ultimoLatido.store(glfwGetTime());
                                b->activo.store(true);
                            }
                        }
                        ~GuardBaliza() {
                            if (b) {
                                b->activo.store(false);
                                b->fase.store(0);
                            }
                            g_diagWorkerDentro.fetch_sub(1);
                            g_diagWorkerSalidas.fetch_add(1);
                        }
                    } guardBaliza(enc.pos);

                    const auto t0 = std::chrono::steady_clock::now();
                    buildChunkMesh(enc.chunk, &res.malla, &enc.borde, enc.vecinosCompletos);
                    g_usMalladoWorker.fetch_add(
                        std::chrono::duration_cast<std::chrono::microseconds>(
                            std::chrono::steady_clock::now() - t0).count());
                    g_nMalladoWorker.fetch_add(1);
                    res.ok = true;
                }
            } catch (...) {
                // Un fallo mallando NO puede tirar el hilo: se descarta esa
                // malla y el chunk se reintenta desde el hilo principal.
                // (La baliza y los contadores los desarma el guard de arriba,
                // tambien por este camino.)
                res.ok = false;
                ++g_minExcepciones;
            }

            {
                std::lock_guard<std::mutex> lock(mallaDoneMutex);
                mallaDone.push_back(std::move(res));
            }
        }
    }


    void World::buildChunkMesh(Chunk* chunk,
                        Render::MallaChunk* salidaCPU,
                        const Render::BordeVecinos* bordePrehecho,
                        bool vecinosCompletosPrehecho) {
        PROFILE_SCOPE("World::buildChunkMesh");
        // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Validar chunk antes de procesar
        if (!chunk) return;
        // ⭐ Esperar por vecinos TAMBIÉN es motivo para entrar.
        //
        // Antes solo se miraba needsRebuild, y el planificador (que sí encola
        // los chunks con waitingForNeighbors) se topaba con este return: el
        // chunk se encolaba cada frame y salía por la puerta sin hacer nada.
        // Estado atrapado: waitingForNeighbors=true + needsRebuild=false.
        //
        // ⚠️ ESTAS DOS SALIDAS TIENEN QUE MARCAR LA MALLA COMO NO VALIDA.
        //
        // Estan ANTES del GuardMallado, asi que en el camino del worker nadie
        // suelta el candado por ellas -- lo puso el hilo principal al encolar.
        // Y peor: mallaWorker daria el encargo por bueno (`res.ok = true`, no
        // hubo excepcion) con una MallaChunk recien construida, o sea
        // `valida = true` y cero batches. subirMallaAGPU haria el swap y
        // BORRARIA la geometria que el chunk ya tenia, dejandolo invisible.
        //
        // Marcar `valida = false` es la señal que integrarMallasDeWorkers ya
        // sabe interpretar: descarta la malla, suelta el candado y reencola.
        // Es el mismo contrato que usa la salida por vecinos incompletos.
        //
        // Se alcanza de verdad: entre que el chunk se encola y el worker lo
        // coge, otro encargo del mismo chunk puede haberse integrado y dejado
        // needsRebuild en false.
        // ⚠️ EN UN WORKER NO SE MIRA `needsRebuild`. SE MALLA Y YA.
        //
        // BUG QUE ESTO CORRIGE: al romper o colocar un bloque, el cambio tardaba
        // SEGUNDOS en verse y el chunk se quedaba invisible entre medias.
        //
        // MEDIDO: el 61% de las mallas de chunks que el jugador acababa de tocar
        // se DESCARTABAN (descUrg=160 de n=263) y habia que rehacerlas enteras.
        //
        // La causa la anticipaba el comentario de abajo, que describia el caso
        // como excepcional cuando en realidad es LO NORMAL al construir:
        // `setBlock` invalida el chunk Y sus vecinos de frontera, asi que un
        // mismo chunk entra varias veces en la cola. Cuando un worker coge el
        // segundo encargo, el primero ya se integro y dejo `needsRebuild` en
        // false -- entonces el mesher sale por aqui, marca la malla invalida, y
        // el hilo principal la tira y vuelve a encolar. Un ciclo completo
        // perdido por cada golpe.
        //
        // La bandera es del HILO PRINCIPAL: dice "este chunk esta pendiente de
        // mallar", no "este encargo sigue siendo valido". Un worker que ya tiene
        // el encargo en la mano y el candado puesto debe construir la geometria
        // -- sera la del estado ACTUAL del chunk, que es justo lo que se quiere.
        // Mallar de mas cuesta un turno de worker; descartar cuesta el turno
        // igual, mas otro ciclo entero, mas el retraso que ve el jugador.
        //
        // El camino sincrono (salidaCPU == nullptr) SI la respeta: ahi no hay
        // encargo previo y la bandera es la unica señal de que hay trabajo.
        if (!salidaCPU && !chunk->needsRebuild && !chunk->waitingForNeighbors) {
            return;
        }
        if (!chunk->isGenerated) {
            if (salidaCPU) salidaCPU->valida = false;
            return;
        }

        // ====================================================================
        // ⭐ EL FRENO DEL CHUNK QUE NO ENCUENTRA SU TEXTURA
        // ====================================================================
        // Si getBlockTexture devuelve 0 de forma PERMANENTE (el archivo no
        // existe), este chunk vuelve a entrar aqui cada frame para siempre, y
        // cada vuelta cuesta el mesher completo: ~330.000 iteraciones de
        // celda, el escaneo de NaN de todos los vertices y VBOs nuevos. Sesenta
        // veces por segundo. Un solo chunk asi se come el presupuesto de
        // mallado entero y el mundo deja de cargar.
        //
        // Reintentar SIEMPRE es deliberado y se conserva -- una textura que
        // falta suele ser transitoria y rendirse hornea un chunk gris para
        // siempre. Lo que se anade es el ESPACIADO: los primeros 30 intentos
        // van seguidos (medio segundo, que es donde se resuelve el caso
        // normal) y a partir de ahi uno de cada 30 frames.
        //
        // ⚠️ TIENE QUE ESTAR AQUI Y NO AL FINAL. El rescate de render() vuelve
        // a poner needsRebuild=true en el mismo frame a todo chunk que se
        // quede sin batches -- que es exactamente este caso. Bajar la bandera
        // al final no frena nada; salir por aqui, si.
        // ⚠️ LAS DOS GUARDAS DE ABAJO SON DEL HILO PRINCIPAL, NO DEL WORKER.
        //
        // Cuando `salidaCPU` viene puesto, esta llamada la hace un hilo de
        // trabajo sobre un chunk que el hilo principal YA preparo: le tomo el
        // candado antes de encolarlo y decidio que tocaba mallarlo.
        //
        // Aplicarle aqui las mismas guardas rompia el mallado entero:
        //
        //   EL FRENO POR REINTENTOS no es suyo. buildRetries lo lleva el hilo
        //   principal; el worker solo tiene que construir lo que le mandaron.
        //
        //   EL COMPARE_EXCHANGE era el fallo grave. El candado ya esta puesto
        //   -- lo puso el hilo principal al encolar -- asi que el intercambio
        //   SIEMPRE fallaba y el worker salia por el return de "ya se esta
        //   procesando" sin mallar ni una cara. Pero el worker marcaba
        //   res.ok = true igualmente, asi que el hilo principal integraba una
        //   malla VACIA como si fuera buena: el chunk se quedaba con cero
        //   batches y por tanto invisible.
        //
        // Ese es el otro motor del bug de "no se ve ninguna textura", y explica
        // por que fallaban TODOS los chunks a la vez y en bucle.
        if (!salidaCPU) {
            if (chunk->buildRetries > 30 && (chunk->buildRetries % 30) != 0) {
                chunk->buildRetries++;
                return;
            }

            // ⭐ PROTECCIÓN: Evitar race conditions en threading
            bool expected = false;
            if (!chunk->isUpdatingMesh.compare_exchange_strong(expected, true)) {
                return; // Ya se está procesando este chunk
            }
        }

        // ⭐ A PARTIR DE AQUI EL CANDADO SE SUELTA SOLO.
        //
        // Salga esta funcion por donde salga -- por cualquiera de sus return,
        // por el final, o porque una excepcion desenrolle la pila -- el
        // destructor del guard suelta el candado. Antes habia tres sueltas
        // escritas a mano y cualquier excepcion entre medias dejaba el chunk
        // bloqueado para siempre, invisible y sin posibilidad de remallarse.
        // Ver la nota larga en GuardMallado.
        GuardMallado guardCandado(chunk);

        // ¿Alguna cara se quedó sin textura durante ESTA construcción? Si es
        // así el mesh está incompleto y hay que rehacerlo (ver más abajo).
        bool texturasFaltantes = false;

        // ⭐ EL CENSO DE FOLLAJE SE REHACE EN CADA MALLADO.
        //
        // Se pone a false ANTES de recorrer los bloques, y el recorrido lo
        // vuelve a levantar si encuentra una acicula. Sin este reset, un chunk
        // cuyos ocotes se talaran se quedaria marcado para siempre y seguiria
        // remallandose cada vez que el jugador pasa cerca -- pagando el
        // refresco de un follaje que ya no existe.
        chunk->tieneAciculas = false;

        // ⭐ EL ANILLO DE DETALLE DE LA HIERBA 3D para TODO este chunk (MataPasto.h).
        // Por chunk y no por bloque: asi un solo numero dice si hay que rehacerlo.
        chunk->tieneMata = false;
        int nivelMataChunk = 0;
        {
            const float cdx = (float)(chunk->position.x * CHUNK_SIZE) + 8.0f - g_hojaJugadorX;
            const float cdz = (float)(chunk->position.z * CHUNK_SIZE) + 8.0f - g_hojaJugadorZ;
            nivelMataChunk = MataPasto::nivelPorDistancia(std::sqrt(cdx * cdx + cdz * cdz));
            chunk->nivelMata.store(nivelMataChunk);
        }
        // El cesped denso de este chunk: se llena abajo, con el pasto, y se
        // entrega al salir (sea por donde sea) bajo el candado del chunk.
        std::vector<float> cespedLocal, musgoLocal;
        struct EntregarCesped {
            Chunk* c; std::vector<float>& v; std::vector<float>& m;
            ~EntregarCesped() { std::lock_guard<std::mutex> l(c->cespedMutex); c->cespedNuevo.swap(v); c->musgoNuevo.swap(m); c->cespedPendiente = true; }
        } entregarCesped{ chunk, cespedLocal, musgoLocal };

        // ⭐ CHUNKS QUE SALEN SIN TEXTURA
        //
        // Las texturas se suben a OpenGL desde el hilo principal. Mientras
        // siguen cargando, getBlockTexture() devuelve 0 -- y el mesher, que
        // corre a la vez que se generan y cargan chunks, se comía ese 0 y
        // horneaba la malla igual. Resultado: un chunk SIN TEXTURA, y como la
        // malla quedaba "hecha", nadie la volvía a construir: se quedaba así
        // para siempre.
        //
        // Solo la ruta del greedy meshing comprobaba el 0. Las otras -- los
        // sprites, los niveles, las celdas mixtas, las plantas -- no, y por
        // ahí se colaba el fallo.
        //
        // Esta función es el único sitio por el que el mesher pide texturas:
        // si sale 0, se apunta y el chunk se reintenta en el siguiente frame,
        // cuando la textura ya esté cargada.
        // ⭐ TEXTURAS QUE NECESITAN RECORTE POR ALFA (GL_ALPHA_TEST)
        //
        // No es lo mismo TRANSPARENTE que RECORTADO:
        //   - transparente (agua, lava) -> se mezcla, va en el pase 2
        //   - recortado (hierba, flores, ramas, nopal) -> es OPACO donde
        //     pinta, pero su PNG tiene zonas vacias que hay que descartar
        //
        // Se anotan aparte porque el pase opaco APAGA el alpha test para que
        // la GPU pueda usar early-Z (ver la nota en el pase 1), y solo lo
        // enciende para los batches que de verdad lo necesitan. Sin esta
        // distincion, apagarlo dejaria la hierba con un cuadro negro alrededor.
        std::set<GLuint> texturasRecortadas;

        // Ultima textura marcada como recortada: las caras vecinas casi
        // siempre repiten textura, y asi el std::set solo se toca al cambiar.
        GLuint ultimaRecortada = 0;
        auto texSegura = [&](BlockType b, int cara) -> GLuint {
            const GLuint t = g_textureManager->getBlockTextureCache(b, cara);
            if (t == 0) texturasFaltantes = true;

            // ⭐ El marcado va AQUI, y no en cada rama del mesher, porque este
            // es el unico sitio por el que se piden texturas. Las ramas son
            // muchas (sprites, niveles, mixtos, nopal, raices, plantas) y
            // marcar en cada una es garantia de olvidarse de alguna: la que
            // se olvidara saldria con un cuadro negro alrededor.
            //
            // Se decide por TIPO DE BLOQUE, que es el dato real. Si la misma
            // imagen la comparte un bloque macizo, el batch conserva el
            // recorte: como mucho ese batch renuncia al early-Z, que es el
            // lado seguro del error.
            // ================================================================
            // ⭐⭐ LA PENCA COLOCADA YA NO NECESITA RECORTE
            // ================================================================
            // Su textura paso a ser `Tallo de Nopal de Castilla.png`: piel de
            // cactus teselable, 256x256 y **100% opaca**, sin un solo pixel
            // transparente.
            //
            // Con la textura anterior el recorte era obligatorio (su PNG era
            // una foto recortada con fondo vacio). Ahora no hay nada que
            // descartar, y mantener el alpha test solo hace dano:
            //
            //   - el test es BINARIO y cortaba el borde difuminado de la foto
            //     vieja en seco, dejando el contorno dentado con agujeros
            //   - ademas impide el early-Z de la GPU, que es gratis en un
            //     bloque opaco
            //
            // ⚠️ ESTO SOLO ES SEGURO PORQUE LA TEXTURA ES OPACA. Con una que
            // tuviera zonas vacias, quitar el recorte las pintaria de NEGRO:
            // se cambiarian los agujeros por un recuadro. Si algun dia se le
            // devuelve una textura con alfa, hay que quitar esta excepcion.
            // ⚠️ SE LISTAN LAS QUE DE VERDAD USAN LA PIEL OPACA, UNA A UNA.
            //
            // No vale `esPencaDeNopal()`: ese grupo incluye la MOJADA, la SECA,
            // la DESBABADA y las TIRAS, que conservan su propio dibujo
            // recortado (no hay piel teselable para una penca sin espinas). Si
            // se les quitara el recorte, su fondo transparente se pintaria
            // NEGRO -- se cambiarian los agujeros por un recuadro.
            //
            // Las tres de aqui son las unicas que piden
            // `Tallo de Nopal de Castilla.png`, que es 100% opaca:
            //   - el cladodio de la mata (y sus variantes apiladas)
            //   - la penca que el jugador COLOCA (BLOCK_NOPAL_FRUTO)
            //   - la mata compuesta (FAM_NOPAL)
            const bool pielOpaca = esCladodio(b) ||
                                   esNopalDeCastilla(b) ||
                                   b == BLOCK_NOPAL_MOJADO ||
                                   b == BLOCK_NOPAL_SECO ||
                                   Compuesto::Nopal::esNopal(b);

            if (t != 0 && t != ultimaRecortada && !esBloqueMacizoOpaco(b) &&
                !pielOpaca) {
                texturasRecortadas.insert(t);
                ultimaRecortada = t;
            }

            return t;
        };

        // ⭐ OPTIMIZACIÓN: Early exit si el chunk está vacío.
        //
        // La paleta ya sabe la respuesta: basta mirar los 16 subchunks en vez
        // de recorrer los 65.536 bloques con getBlock(), que en cada uno hace
        // división, módulo e indirección de paleta. Y esto corría en CADA
        // reconstrucción de malla, no solo una vez.
        //
        // Es equivalente exacto: un subchunk no uniforme tiene por definición
        // entradas distintas en su paleta, así que al menos una no es aire.
        bool hasBlocks = false;
        for (const PalettedSubChunk& sub : chunk->subchunks) {
            if (!sub.isUniform() || sub.getUniformBlock() != BLOCK_AIR) {
                hasBlocks = true;
                break;
            }
        }

        if (!hasBlocks) {
            // ⭐ UN WORKER NO PUEDE TOCAR LOS BATCHES.
            //
            // `delete batch` libera VBOs de OpenGL, y `chunk->batches` es lo
            // que el hilo principal recorre para dibujar. Las dos cosas son
            // suyas: hacerlas desde un hilo de trabajo es borrar geometria por
            // debajo del que esta dibujando.
            //
            // Un chunk vacio de verdad existe -- todo aire por encima de una
            // cueva, o el cielo sobre el terreno -- asi que este camino se
            // recorre de continuo, no es un caso raro.
            //
            // El worker se limita a devolver una malla VACIA. El hilo
            // principal la recoge en integrarMallasDeWorkers y es el quien
            // borra los batches viejos, con su contexto de OpenGL y sin
            // carreras. Y el candado se ENTREGA, por lo mismo que en el final
            // de la funcion: su dueño es el hilo principal.
            if (salidaCPU) {
                *salidaCPU = Render::MallaChunk{};   // sin batches: chunk vacio
                guardCandado.entregar();
                return;
            }

            // Camino sincrono: aqui SI estamos en el hilo principal.
            chunk->liberarMalla();
            chunk->needsRebuild = false;
            chunk->waitingForNeighbors = false;
            // El candado lo suelta el guard al salir (ver GuardMallado).
            return;
        }

        // ⭐⭐⭐ CORREGIDO: Verificar vecinos pero REDUCIR reintentos de 10 a 3
        // 10 reintentos era muy alto y causaba chunks visibles tardíos
        //
        // ⚠️ CUANDO LA FOTO VIENE HECHA, ESTO NO CONSULTA EL MAPA.
        //
        // Antes habia aqui cuatro getChunk() incondicionales, y son justo los
        // que hacian que un worker leyera `chunks` mientras el hilo principal
        // lo reestructuraba. Ahora solo se ejecutan en el camino sincrono, que
        // ES el hilo principal y por tanto puede.
        bool missingNeighbors;

        // ⭐ ¿ESTA MALLA SE VA A CONSTRUIR CON EL BORDE INCOMPLETO?
        //
        // Tiene que ser una variable local y viajar DENTRO de la MallaChunk,
        // no escribirse en `*salidaCPU` sobre la marcha. Razon medida: el final
        // del mesher hace `*salidaCPU = mallaCPU;`, que SOBRESCRIBE el objeto
        // entero con el que devuelve `desdeMapas` -- cualquier campo puesto
        // antes en salidaCPU se pierde ahi.
        //
        // (Se detecto con el contador `marcadas`: 144 mallas provisionales y 0
        // marcas llegando al chunk.)
        bool bordeIncompleto = false;

        // ====================================================================
        // ⭐ LA FOTO DEL BORDE DE LOS VECINOS
        // ====================================================================
        // A partir de aqui el mesher NO vuelve a tocar los punteros de los
        // chunks vecinos: lee esta copia.
        //
        // POR QUE. Los punteros se guardaban y se leian durante las ~6.500
        // lineas siguientes. Mientras el mallado corria en el hilo principal
        // eso era seguro -- el que descarga chunks es el mismo hilo, asi que
        // no podia pasar entre medias. En cuanto el mallado se va a un worker
        // deja de serlo: updateChunks hace chunks.erase() y devuelve el chunk
        // al pool, que RECICLA objetos. El puntero del worker no apuntaria a
        // memoria liberada, apuntaria a OTRO CHUNK -- y la malla saldria con
        // datos de otro sitio del mundo, o se cerraria el juego.
        //
        // Copiar el borde elimina esa clase de fallo entera: lo que el worker
        // lee es suyo y nadie mas lo toca.
        //
        // CUESTA 32 KB por chunk en vuelo. Solo se copia la columna que da a
        // este chunk (16x128 por lado), no los vecinos enteros, porque es lo
        // unico que el mesher llegaba a leer -- comprobado rama por rama en
        // getNeighborBlockCached.
        //
        // Es una FOTO: si el jugador rompe un bloque en el vecino mientras
        // esto se malla, la cara del borde sale con el estado anterior. No
        // importa, porque romper un bloque ya marca needsRebuild en los chunks
        // afectados y el siguiente mallado usa la foto nueva. Lo peor es un
        // frame de retraso en una cara del borde.
        Render::BordeVecinos bordeLocal;

        // ⭐ DOS PROCEDENCIAS, UNA SOLA REFERENCIA A PARTIR DE AQUI.
        //
        // Camino asincrono: la foto viene del hilo principal (capturarBorde),
        // que es el unico que puede leer `chunks` con seguridad.
        //
        // Camino sincrono: la toma esta misma funcion, porque ya ESTA en el
        // hilo principal y hacerlo aqui evita recorrer el mapa dos veces.
        //
        // El resto del mesher lee `bordeVec` y no sabe —ni necesita saber— de
        // donde salio.
        if (bordePrehecho) {
            missingNeighbors = !vecinosCompletosPrehecho;
        } else {
            missingNeighbors = !capturarBorde(chunk, bordeLocal);
        }

        const Render::BordeVecinos& bordeVec = bordePrehecho ? *bordePrehecho
                                                             : bordeLocal;

        if (missingNeighbors) {
            // ⭐ ESTE CONTADOR ES `esperasVecinos`, NO `buildRetries`.
            //
            // BUG QUE ESTO CORRIGE (el parpadeo al caminar). Medido andando 40
            // segundos: 132 mallados con la foto del borde incompleta, y 40 de
            // ellos HORNEADOS ASI. Cada uno es una costura que aparece con el
            // borde mal y cambia unos frames despues, cuando el vecino llega y
            // dispara el remallado. Eso es exactamente lo que se ve parpadear.
            //
            // Aqui se usaba `buildRetries`, que ya tenia DOS duenos mas: el
            // freno de la textura que falta (que cuenta hasta 30 y luego
            // espacia) y el rescate de subirMallaAGPU (que se rinde a los 8).
            // Mezclar los tres tiene dos consecuencias, y las dos se notan:
            //
            //   - Un chunk que espero 2 veces por vecinos llega al freno de
            //     texturas con el contador ya gastado.
            //   - Y al reves: `chunk->buildRetries = 0` unas lineas mas abajo
            //     (cuando el mallado sale bien) borraba tambien la cuenta de
            //     esperas, asi que un chunk en el borde del mundo podia
            //     alternar espera/exito indefinidamente sin agotarlas nunca.
            //
            // `esperasVecinos` existe DESDE HACE TIEMPO para esto exacto -- su
            // comentario en `struct Chunk` dice "Esperas por vecinos ANTES de
            // encolar a un worker. Contador aparte. No se reutiliza
            // buildRetries a proposito" -- pero el mesher nunca llego a usarlo.
            chunk->esperasVecinos++;
            g_diagMalladoSinVecinos.fetch_add(1);   // TEMPORAL (medicion)

            // ⭐ EL PLAZO SUBE DE 3 A 8 INTENTOS.
            //
            // Los 3 venian de cuando el mallado era SINCRONO: 3 reintentos eran
            // 3 frames, ~50 ms, y pasado eso era razonable suponer que el
            // vecino no iba a llegar. Con el mallado en workers un reintento ya
            // no es un frame: el chunk pasa por la cola de entrada (tope 16),
            // el turno de un worker y la cola de salida, asi que 3 intentos se
            // agotan mientras el vecino todavia se esta generando.
            //
            // De ahi los 40 horneados con el borde roto: no es que el vecino no
            // existiera, es que no habia llegado TODAVIA.
            //
            // 8 intentos siguen siendo un plazo corto (decimas de segundo) y no
            // reintroducen el bloqueo en cascada, porque esto NO es una espera
            // preventiva: el chunk se encola igual y el mesher decide con la
            // foto en la mano. Lo unico que cambia es cuanta paciencia tiene
            // antes de dar el borde por definitivo.
            //
            // El vigilante sigue siendo la red: si el vecino de verdad no llega
            // nunca (borde del mundo cargado), a los 6 segundos fuerza el
            // mallado con FORZAR_MALLADO, que pone esperasVecinos=99.
            constexpr int MAX_ESPERAS_VECINOS = 8;

            if (chunk->esperasVecinos < MAX_ESPERAS_VECINOS) {
                chunk->waitingForNeighbors = true;
                // INVARIANTE: esperar vecinos implica seguir pendiente. Si se
                // pierde este flag el chunk deja de reconstruirse para
                // siempre; mantenerlos juntos cierra ese agujero.
                chunk->needsRebuild = true;

                // En un worker hay que ENTREGAR el candado (su dueño es el
                // hilo principal) y dejar la malla marcada como no valida:
                // aqui no se construyo nada, y sin la marca el hilo principal
                // subiria una malla vacia y dejaria el chunk invisible.
                if (salidaCPU) {
                    salidaCPU->valida = false;
                    guardCandado.entregar();
                    // ⚠️ El estado NO se toca desde el worker: `estado` y
                    // `tiempoEstado` son campos planos que el hilo principal
                    // lee y escribe, y escribirlos desde aqui seria una carrera.
                    // Lo marca integrarMallasDeWorkers al recoger el resultado,
                    // que ya corre en el hilo principal.
                    return;
                }

                // Camino sincrono: aqui SI estamos en el hilo principal.
                //
                // Este es el unico sitio donde ESPERA_VECINO es real: el mesher
                // miro la foto y de verdad no puede construir. (Hubo un filtro
                // equivalente antes del encolado, y habia que quitarlo: al
                // retener los chunks *preventivamente* creaba un frente de 20+
                // chunks esperandose unos a otros en cascada. Ver la nota en
                // updateChunks.)
                chunk->cambiarEstado(Streaming::Estado::ESPERA_VECINO,
                                     glfwGetTime());

                // El candado lo suelta el guard al salir (ver GuardMallado).
                return;  // Se reintentará en el próximo frame
            }
            // Si llega aquí, se agotó la paciencia: construir de todas formas
            // (mejor visible que invisible).
            //
            // ⭐ PERO SE DEJA ANOTADO QUE ESTA MALLA ES PROVISIONAL.
            //
            // Sin esta marca, la malla con el borde roto es indistinguible de
            // una buena: el chunk pasa a LISTO y nadie vuelve a mirarlo. Si el
            // vecino llega mas tarde, el remallado depende de que ALGUIEN lo
            // pida -- y esa peticion existe (integrateGeneratedChunks marca a
            // los cuatro vecinos), pero solo cuando el vecino se INTEGRA. Un
            // vecino que ya estaba en memoria y simplemente no tenia la malla
            // hecha no dispara nada.
            //
            // Marcandolo, el chunk queda pendiente de una revision barata en
            // cuanto sus cuatro vecinos esten (ver revisarBordesProvisionales).
            g_diagMalladoBordeRoto.fetch_add(1);   // TEMPORAL (medicion)
            bordeIncompleto = true;
        }

        // ⚠️ `buildRetries` NO se pone a cero aqui: se hacia, y por eso el freno
        // de las texturas que faltan no actuaba nunca. Se limpia al subir una
        // malla sin caras sin textura.
        //
        // ⚠️ `esperasVecinos` tampoco, y es deliberado: si se pusiera a
        // cero, un chunk en el borde del mundo cargado alternaria espera/exito
        // sin agotar las esperas jamas. Se limpia en subirMallaAGPU, cuando la
        // malla de verdad entra con los cuatro vecinos presentes.

        // Todos los vecinos existen, proceder con construcción
        chunk->waitingForNeighbors = false;

        // (El doble buffer de batches vive ahora en subirMallaAGPU, que es
        // donde de verdad se usa: un TextureBatch lleva handles de OpenGL, asi
        // que no tiene sentido en la mitad que puede correr en un worker.)

        // MAPA TEMPORAL: agrupar vértices por textura
        std::map<GLuint, std::vector<float>> verticesByTexture;
        std::map<GLuint, std::vector<float>> colorsByTexture;
        std::map<GLuint, std::vector<float>> uvsByTexture;

        // Texturas que corresponden a bloques transparentes (agua/lava). Se
        // anotan aqui, al construir, en lugar de que el render intente
        // deducirlo comparando IDs de textura (ver TextureBatch::transparente).
        std::set<GLuint> texturasTransparentes;

        // (texturasRecortadas ya se declaro arriba, junto a texSegura, que es
        // quien lo rellena: el marcado va en el unico sitio por el que pasan
        // todas las peticiones de textura.)

        int facesRendered = 0;  // Contador para debug

            // ================================================================
            // ⭐ TINTE DE BIOMA, PRECALCULADO POR COLUMNA
            // ================================================================
            // El pasto de un pastizal de altiplano, el de un encinar y el de
            // un matorral de desierto usan la MISMA textura: lo que los
            // distingue es este color, que se multiplica al escribir los
            // vertices (la textura aporta la FORMA, el bioma el COLOR).
            //
            // SE CALCULA UNA VEZ POR COLUMNA, no por cara. Un chunk tiene 256
            // columnas y decenas de miles de caras; hacerlo por cara seria
            // repetir el mismo promedio cientos de veces.
            //
            // LA MEZCLA DE FRONTERA. Sin suavizar, el color cambia en la linea
            // exacta donde cambia el bioma y se ve como un recorte de tijera
            // sobre el prado. Se promedia una vecindad de 5x5 columnas, que a
            // 0.6 m por bloque son unos 3 metros de degradado: suficiente para
            // que no se vea la costura y corto para que el bioma siga
            // leyendose como tal.
            //
            // La vecindad se sale del chunk a proposito -- lee biomas de los
            // chunks de al lado a traves del generador -- porque si se cortara
            // en el borde, el degradado se interrumpiria justo ahi y volveria
            // a verse la cuadricula de chunks, que es lo que se quiere evitar.
            static thread_local uint8_t tinteCol[CHUNK_SIZE][CHUNK_SIZE][3];
            {
                constexpr int RADIO_MEZCLA = 2;   // 5x5 columnas

                // ⭐ RHCE: CADA COLUMNA DE FUERA, UNA SOLA VEZ.
                //
                // biomaVecinoParaTinte es GetColumnData: la columna de terreno
                // ENTERA (alturas, biomas, rios), no una consulta barata. Antes
                // se pedia dentro del 5x5 de cada columna, asi que las 144 del
                // anillo de fuera se calculaban 924 veces por malla: 6,4 veces
                // cada una. Ahora se apuntan primero en una rejilla de 20x20 y
                // la mezcla lee de ahi. Mismas sumas y en el mismo orden: el
                // tinte sale identico, bit a bit.
                constexpr int LADO_T = CHUNK_SIZE + 2 * RADIO_MEZCLA;
                Render::TinteRGB tinteRejilla[LADO_T][LADO_T];
                for (int gx = 0; gx < LADO_T; ++gx) {
                    for (int gz = 0; gz < LADO_T; ++gz) {
                        const int nx = gx - RADIO_MEZCLA, nz = gz - RADIO_MEZCLA;
                        TerrainGen::BiomeType bio;
                        if (nx >= 0 && nx < CHUNK_SIZE &&
                            nz >= 0 && nz < CHUNK_SIZE) {
                            // Dentro del chunk: lectura de array.
                            bio = (TerrainGen::BiomeType)chunk->biomaColumna[nx][nz];
                        } else {
                            // Fuera: se pregunta al generador (`const`, seguro
                            // desde un worker). 144 columnas, una vez cada una.
                            bio = biomaVecinoParaTinte(
                                chunk->position.x * CHUNK_SIZE + nx,
                                chunk->position.z * CHUNK_SIZE + nz);
                        }
                        tinteRejilla[gx][gz] = Render::tintePasto(bio);
                    }
                }

                for (int cx = 0; cx < CHUNK_SIZE; ++cx) {
                    for (int cz = 0; cz < CHUNK_SIZE; ++cz) {
                        Render::TinteRGB vecinos[(RADIO_MEZCLA * 2 + 1) *
                                                 (RADIO_MEZCLA * 2 + 1)];
                        int n = 0;

                        for (int dx = -RADIO_MEZCLA; dx <= RADIO_MEZCLA; ++dx) {
                            for (int dz = -RADIO_MEZCLA; dz <= RADIO_MEZCLA; ++dz) {
                                vecinos[n++] = tinteRejilla[cx + dx + RADIO_MEZCLA]
                                                           [cz + dz + RADIO_MEZCLA];
                            }
                        }

                        const Render::TinteRGB t =
                            Render::mezclarTintes(vecinos, n);

                        // A byte: es lo que permite que el greedy compare
                        // tintes por igualdad sin que el ruido del sexto
                        // decimal impida toda fusion en la franja de mezcla.
                        auto aByte = [](float v) -> uint8_t {
                            const float c = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
                            return (uint8_t)(c * 255.0f + 0.5f);
                        };
                        tinteCol[cx][cz][0] = aByte(t.r);
                        tinteCol[cx][cz][1] = aByte(t.g);
                        tinteCol[cx][cz][2] = aByte(t.b);
                    }
                }
            }

        // OPTIMIZACIÓN: Reset texture bind cache para este chunk
        g_textureManager->resetBindCache();

        // ⭐ NOTA: NO pre-reservamos aquí porque los mapas están vacíos
        // La reserva se hace dinámicamente cuando se agrega la primera cara de cada textura
        // (ver push_back más abajo - el map crea el vector automáticamente)

        // Lambda para obtener bloques vecinos de forma optimizada usando cache
        // ====================================================================
        // ⭐ FOTO PLANA DE LOS BLOQUES DEL CHUNK, HASTA EL TECHO DEL TERRENO
        // ====================================================================
        // Medido por fases: el greedy se llevaba 19-20 ms de los ~30 del
        // mallado, y la pasada por celda otros 7-8. Casi todo era
        // chunk->getBlock(): comprobacion de limites, division y modulo para
        // dar con el subchunk, y desempaquetado de bits de la paleta -- y el
        // greedy lo pide unas doce veces por celda (seis direcciones, cada
        // una con su vecino).
        //
        // Aqui se decodifica cada celda UNA vez en un array plano y las dos
        // pasadas leen de el. Los subchunks uniformes (aire, piedra maciza)
        // se rellenan de golpe sin tocar la paleta. Por encima del techo no
        // hay bloques, asi que la foto acaba ahi (ver techoTerreno).
        //
        // thread_local: el mesher corre en tres workers, cada uno con la suya.
        const int yTecho = chunk->techoTerreno();
        static thread_local std::vector<BlockType> fotoBloques;
        fotoBloques.resize((size_t)CHUNK_SIZE * yTecho * CHUNK_SIZE);
        for (int sy = 0; sy * SUBCHUNK_HEIGHT < yTecho; ++sy) {
            const PalettedSubChunk& sc = chunk->subchunks[sy];
            const int y0 = sy * SUBCHUNK_HEIGHT;
            if (sc.isUniform()) {
                const BlockType u = sc.getUniformBlock();
                for (int x = 0; x < CHUNK_SIZE; ++x) {
                    BlockType* fila = &fotoBloques[((size_t)x * yTecho + y0) * CHUNK_SIZE];
                    std::fill(fila, fila + SUBCHUNK_HEIGHT * CHUNK_SIZE, u);
                }
                continue;
            }
            for (int x = 0; x < CHUNK_SIZE; ++x)
                for (int ly = 0; ly < SUBCHUNK_HEIGHT; ++ly) {
                    BlockType* fila = &fotoBloques[((size_t)x * yTecho + y0 + ly) * CHUNK_SIZE];
                    for (int z = 0; z < CHUNK_SIZE; ++z) fila[z] = sc.getBlock(x, ly, z);
                }
        }
        // Lectura local: x y z ya estan dentro del chunk; y puede pasarse
        // del techo (entonces es aire) pero no ser negativa.
        auto bloqueLocal = [&](int x, int y, int z) -> BlockType {
            if (y >= yTecho) return BLOCK_AIR;
            return fotoBloques[((size_t)x * yTecho + y) * CHUNK_SIZE + z];
        };

        // ⭐ LO MOJADO POR LA LLUVIA. PEDIDO: "pon mas oscuro el pasto, la
        // madera, las hojas de los arboles y todo lo que quede tiempo en la
        // lluvia". Se moja lo que esta a la intemperie: lo mas alto de cada
        // columna (bajo techo, o bajo la copa, no llueve). Aqui se mira, una
        // vez por chunk, donde esta ese techo.
        const int mojadoPasoMalla = g_mojadoPaso;
        int16_t techoLluvia[CHUNK_SIZE][CHUNK_SIZE];
        if (mojadoPasoMalla > 0) {
            for (int tx = 0; tx < CHUNK_SIZE; ++tx)
                for (int tz = 0; tz < CHUNK_SIZE; ++tz) {
                    int ty = CHUNK_HEIGHT - 1;
                    while (ty > 0 && chunk->getBlock(tx, ty, tz) == BLOCK_AIR) --ty;
                    techoLluvia[tx][tz] = (int16_t)ty;
                }
        }
        auto getNeighborBlockCached = [&](int x, int y, int z, int dx, int dy, int dz) -> BlockType {
            int nx = x + dx;
            int ny = y + dy;
            int nz = z + dz;

            // Bounds checking vertical
            if (ny < 0 || ny >= CHUNK_HEIGHT) return BLOCK_AIR;

            // Dentro del mismo chunk (caso más común): se lee la foto plana.
            if (nx >= 0 && nx < CHUNK_SIZE && nz >= 0 && nz < CHUNK_SIZE) {
                return bloqueLocal(nx, ny, nz);
            }

            // ⭐ FUERA DEL CHUNK: SE LEE LA FOTO, NO EL VECINO.
            //
            // Aqui habia cuatro ramas que desreferenciaban northChunk,
            // southChunk, eastChunk y westChunk. Ahora las cuatro viven dentro
            // de BordeVecinos::consultar, que lee una copia propia de este
            // mallado -- ver la nota larga donde se toma la foto.
            //
            // El comportamiento es el MISMO, y hay tests que lo fijan
            // (tests/test_borde_vecinos.cpp): cada lado responde con su
            // vecino, la esquina diagonal da AIRE para no dejar huecos, y una
            // coordenada imposible da PIEDRA, que es el lado seguro (no
            // dibujar una cara de mas).
            return bordeVec.consultar(nx, ny, nz);
        };

        // ⭐ LUZ POR CARA: cada cara toma el skylight del bloque ADYACENTE a
        // ella (el aire que la toca), no un valor único por bloque.
        //
        // Con un único muestreo por bloque, tapar un bloque por arriba
        // apagaba TODAS sus caras: los laterales de un bloque recién cubierto
        // se veían negros aunque estuvieran a plena luz. Con muestreo por
        // cara, la cara superior tapada queda en sombra (correcto: no le
        // llega el cielo) y los laterales se iluminan por el aire de al lado,
        // que es como se comportan las sombras reales.
        //
        // Nivel crudo (0-18) del bloque adyacente. Separado del factor porque
        // el greedy meshing fusiona caras comparando este nivel: dos caras
        // solo se unen en un quad si tienen la misma luz, o el gradiente de
        // las sombras se aplanaría al fusionar.
        auto faceLightLevel = [&](int bx, int by, int bz, int dx, int dy, int dz) -> uint8_t {
            int nx = bx + dx, ny = by + dy, nz = bz + dz;

            if (ny >= CHUNK_HEIGHT) return 18;    // por encima del mundo: cielo
            if (ny < 0) return 0;                 // fondo del mundo
            if (nx >= 0 && nx < CHUNK_SIZE && nz >= 0 && nz < CHUNK_SIZE) {
                const uint8_t l = chunk->getLightLevel(nx, ny, nz);
                // ⭐ LUZ CADUCADA AL CAVAR (2026-12-15). MEDIDO (captura): la tapa de
                // un bloque en un pozo recien cavado salia casi NEGRA y sus lados no:
                // la celda de aire de encima guardaba la luz 0 de cuando era tierra
                // (el recalculo va por lotes y puede llegar despues del mallado). Un
                // aire a oscuras justo bajo un aire con luz no existe en un mapa de
                // luz al dia: se toma la de encima menos uno. En una cueva (todo 0)
                // no cambia nada.
                if (l == 0 && ny + 1 < CHUNK_HEIGHT && bloqueLocal(nx, ny, nz) == BLOCK_AIR) {
                    const uint8_t arriba = chunk->getLightLevel(nx, ny + 1, nz);
                    if (arriba > 1) return (uint8_t)(arriba - 1);
                }
                return l;
            }

            // ⭐ FUERA DEL CHUNK: LA FOTO, NO EL VECINO.
            //
            // Esta era la SEGUNDA funcion que desreferenciaba los punteros a
            // los chunks vecinos (la otra es getNeighborBlockCached). Copiar
            // solo los bloques habria dejado la mitad del problema en pie, y
            // esa mitad cierra el juego igual.
            //
            // Sigue devolviendo 18 (luz plena) cuando no hay dato: iluminar de
            // mas en un borde es mucho menos visible que pintarlo negro, y el
            // remallado al integrarse el vecino lo corrige.
            return bordeVec.consultarLuz(nx, ny, nz);
        };

        // ⭐ LA NOCHE OSCURECE LO QUE ESTA A LA INTEMPERIE
        //
        // Toda la luz de este mundo es SKYLIGHT: el nivel de un bloque mide
        // cuanto cielo ve. 18 es cielo abierto, y baja segun se entra bajo
        // techo o bajo tierra. Eso es justo lo que hace falta para distinguir
        // "afuera" de "adentro" sin calcular nada nuevo:
        //
        //   - A la intemperie (18) la luz del sol se va ENTERA al caer la
        //     noche, que es lo que se pidio: de noche, fuera, no se ve.
        //   - En una cueva profunda (luz baja) casi no habia sol que quitar,
        //     asi que la noche apenas la cambia: sigue igual de oscura de dia
        //     que de noche, como debe ser.
        //
        // Se calcula una vez por chunk (no por cara) y se captura por valor.
        const float sol = luzSolar();

        // Curva de luz: LINEAL (sin gamma), con un ambiente minimo, y todo lo
        // que pasa del minimo es luz del cielo que de noche se apaga. Vive en
        // LuzCielo.h (brilloDeNivel) porque es la misma para items, bloques
        // que caen y animales -- ahi esta tambien el bug que corrige: la curva
        // vieja hacia que un cuarto cerrado brillara de noche mas que la calle.
        //
        // ⭐ SIN GAMMA 1.2: pow(raw, 1.2) oscurecia todo lo que no fuera luz
        // maxima (un 20% con luz 6), y sumado al sombreado por cara el
        // terreno se veia apagado.
        auto lightToFactor = [sol](uint8_t light) -> float {
            return brilloDeNivel(light, sol);
        };

        auto faceLightFactor = [&](int bx, int by, int bz, int dx, int dy, int dz) -> float {
            return lightToFactor(faceLightLevel(bx, by, bz, dx, dy, dz));
        };

        // Baliza propia de este hilo (nullptr si malla el hilo principal).
        BalizaWorker* bal = (t_indiceWorkerMalla >= 0 &&
                             t_indiceWorkerMalla < MAX_WORKERS_MALLA)
                          ? &g_baliza[t_indiceWorkerMalla] : nullptr;

        g_diagBalizaFase.store(1);   // baliza: entrando al bucle principal
        if (bal) {
            bal->fase.store(1);
            bal->ultimoLatido.store(glfwGetTime());
        }
        // Marcas de tiempo por fase (ver g_usMallaCeldas y compañía).
        const auto tFase1 = std::chrono::steady_clock::now();
        auto tFase2 = tFase1;

        // ⭐ LAS DOS PASADAS SE QUEDAN BAJO EL TECHO DEL TERRENO.
        //
        // Medido: mallar un chunk costaba 83 ms en el worker. Con 512 de
        // alto, ~400 de esas capas son cielo, y tanto este bucle como el
        // greedy de abajo las recorrian celda a celda para no emitir nada.
        // Por encima del techo no hay bloque alguno, asi que no hay cara,
        // sprite ni nivel que dibujar: acotar ahi no cambia la malla.
        // (yTecho se calculo arriba, al tomar la foto plana de bloques.)

        // ⭐ LA HONDURA DEL AGUA, UNA VEZ POR COLUMNA.
        // Cada celda de la superficie pregunta por el fondo de su columna y de
        // las ocho de alrededor (para el color y el oleaje de las esquinas):
        // nueve columnas, hasta doce bloques hacia abajo cada una. En un chunk
        // de mar eran unas 27.000 lecturas de bloque repetidas -- la misma
        // columna se media nueve veces. Aqui se apunta: (columna, altura) ->
        // hondura. Vale solo para este mallado.
        struct HonduraApuntada { int16_t y; int8_t h; };
        HonduraApuntada honduras[(CHUNK_SIZE + 2) * (CHUNK_SIZE + 2)];
        for (HonduraApuntada& ha : honduras) ha.y = -1;
        auto honduraDeColumna = [&](int x, int y, int z, int ax, int az) -> int {
            HonduraApuntada& ha = honduras[(x + ax + 1) * (CHUNK_SIZE + 2) + (z + az + 1)];
            if (ha.y == (int16_t)y) return ha.h;
            int h = 0;
            while (h < Oleaje::FONDO_MAX && esAguaCualquiera(getNeighborBlockCached(x, y, z, ax, -(h + 1), az))) ++h;
            ha.y = (int16_t)y;
            ha.h = (int8_t)h;
            return h;
        };

        unsigned celdasDesdeBaliza = 0;
        for (int x = 0; x < CHUNK_SIZE; x++) {
            g_diagBalizaTicks.fetch_add(1);
            // El latido se refresca UNA VEZ POR COLUMNA, no por celda: son 16
            // latidos por chunk, bastantes para que el vigilante distinga
            // "avanzando despacio" de "parado", y lo bastante pocos para que
            // llamar al reloj no aparezca en el perfil.
            if (bal) {
                bal->ticks.fetch_add(1);
                bal->ultimoLatido.store(glfwGetTime());
            }
            for (int z = 0; z < CHUNK_SIZE; z++) {
                bool plantaPendiente = false;
                for (int y = 0; y < yTecho || plantaPendiente; y++) {
                    BlockType block;
                    if (plantaPendiente) {
                        // Segunda vuelta de la misma celda: ahora la planta.
                        --y;
                        plantaPendiente = false;
                        block = plantaSeca(bloqueLocal(x, y, z));
                    } else {
                        block = bloqueLocal(x, y, z);
                        // UNA PLANTA EN AGUA SON DOS COSAS EN LA CELDA: primero
                        // se dibuja su agua y en la siguiente vuelta, ella.
                        if (esPlantaEnAgua(block)) {
                            plantaPendiente = true;
                            block = Compuesto::Agua::nuevo(
                                (uint16_t)nivelDePlantaEnAgua(block));
                        }
                    }
                    if (block == BLOCK_AIR) continue;
                    // Baliza fina: que celda y que bloque se esta procesando.
                    //
                    // Cada 256 celdas y no en todas: son atomicos compartidos
                    // por los workers, y escribirlos por celda les hacia pelear
                    // por la misma linea de cache solo por instrumentar.
                    if ((++celdasDesdeBaliza & 0xFF) == 0) {
                        g_diagBalizaCelda.store((x << 20) | (y << 8) | z,
                                                std::memory_order_relaxed);
                        g_diagBalizaBloque.store((int)block,
                                                 std::memory_order_relaxed);
                        g_diagBalizaCeldas.fetch_add(256, std::memory_order_relaxed);
                    }
                    if (bal) {
                        bal->celda.store((x << 20) | (y << 8) | z);
                        bal->bloque.store((int)block);
                        bal->celdas.fetch_add(1);
                    }

                    // ⭐ OPTIMIZACIÓN: Early exit si el bloque está completamente rodeado (no tiene caras visibles)
                    // Solo aplica a bloques opacos (no agua/lava/vegetación)
                    bool isWaterOrLava = (block == BLOCK_WATER ||
                                          block == BLOCK_LAVA ||
                                          isCrossSprite(block) ||
                                          esNivelParcial(block));
                    if (!isWaterOrLava) {
                        BlockType top = getNeighborBlockCached(x, y, z, 0, 1, 0);
                        BlockType bottom = getNeighborBlockCached(x, y, z, 0, -1, 0);
                        BlockType north = getNeighborBlockCached(x, y, z, 0, 0, 1);
                        BlockType south = getNeighborBlockCached(x, y, z, 0, 0, -1);
                        BlockType east = getNeighborBlockCached(x, y, z, 1, 0, 0);
                        BlockType west = getNeighborBlockCached(x, y, z, -1, 0, 0);

                        // Un vecino solo TAPA de verdad si es un cubo opaco.
                        // Aire, agua, lava y vegetación en cruz dejan ver a
                        // través, así que el bloque sigue teniendo caras visibles.
                        //
                        // BUG QUE ESTO CORRIGE: la vegetación no estaba en la
                        // lista de excepciones, así que un bloque de pasto con
                        // hierba encima la contaba como "vecino opaco". Si los
                        // otros 5 vecinos eran sólidos, el bloque entero se
                        // descartaba y su cara superior DESAPARECÍA, dejando un
                        // agujero en el suelo justo bajo cada mata de hierba.
                        auto occludes = [](BlockType b) {
                            // Un NIVEL PARCIAL deja hueco por arriba, asi que
                            // tampoco tapa: si contara como opaco, el bloque
                            // de al lado perderia su cara y el nivel se
                            // dibujaria como si fuese un cubo entero.
                            if (esNivelParcial(b)) return false;
                            return b != BLOCK_AIR && b != BLOCK_WATER &&
                                   b != BLOCK_LAVA && !isCrossSprite(b);
                        };

                        // ⭐ UN BLOQUE CON SUS SEIS VECINOS OPACOS NO SE VE.
                        //
                        // Este atajo estaba DESACTIVADO con este razonamiento:
                        // "ahora se dibujan TODAS las caras, asi que saltarse
                        // los bloques rodeados dejaria el cambio a medias".
                        //
                        // Ese razonamiento ya no vale: `shouldRenderFace` SI
                        // hace face culling -- sus cuatro reglas terminan en
                        // "si mi vecino es opaco, me tapa: fuera". El
                        // comentario describia un estado del motor que dejo de
                        // existir hace tiempo, y nadie volvio a mirar el atajo.
                        //
                        // Con el desactivado, cada bloque enterrado paga el
                        // cuerpo entero del bucle -- calcular su posicion, sus
                        // seis niveles de luz, sus texturas, probar las seis
                        // caras -- para que shouldRenderFace las descarte todas
                        // una por una. Y bajo tierra la inmensa mayoria de los
                        // bloques son eso.
                        //
                        // Con la altura en 512 el desperdicio se cuadruplico:
                        // hay cuatro veces mas roca maciza por columna.
                        //
                        // Es EXACTAMENTE equivalente: si los seis vecinos
                        // ocluyen, las seis llamadas a shouldRenderFace habrian
                        // devuelto false. Se comprueba antes y se ahorra todo.
                        //
                        // ⚠️ SOLO SI EL PROPIO BLOQUE ES OPACO.
                        //
                        // `shouldRenderFace` tiene una regla ANTES de mirar al
                        // vecino: "si YO no soy opaco, mi cara se ve". Unas
                        // hojas o un cristal enterrados en piedra SI emiten sus
                        // caras -- se ven desde dentro, y ademas el greedy las
                        // trata aparte.
                        //
                        // Sin esta condicion el atajo las descartaria y
                        // desapareceria la vegetacion que quedara rodeada, que
                        // es exactamente la clase de bug que ya produjo una vez
                        // la hierba (ver el comentario de `occludes`).
                        if (isBlockOpaque(block) &&
                            occludes(top) && occludes(bottom) &&
                            occludes(north) && occludes(south) &&
                            occludes(east) && occludes(west)) {
                            continue;
                        }
                    }

                    int worldX = chunk->position.x * CHUNK_SIZE + x;
                    int worldY = y;
                    int worldZ = chunk->position.z * CHUNK_SIZE + z;

                    float wx = (float)worldX;
                    float wy = (float)worldY;
                    float wz = (float)worldZ;

                    // ⭐ EL AGUA SE COMBINA CON LOS NIVELES. PEDIDO: "que pueda
                    // combinarse con niveles de bloques y no quede asi" (el agua
                    // parada en el borde de la casilla, con un escalon seco al
                    // lado). Una casilla con una capa baja (tierra, pasto, arena,
                    // o varias mezcladas) que tiene agua mas alta al lado se
                    // dibuja CUBIERTA por esa agua, a su misma altura: la lamina
                    // pasa por encima de la capa en vez de pararse en su borde.
                    if ((esNivelParcial(block) || esCeldaDeCapas(block)) && !esTechoColgante(block) &&
                        getNeighborBlockCached(x, y, z, 0, 1, 0) == BLOCK_AIR) {
                        const float hCapa = alturaDe(block);
                        float hAgua = 0.0f;
                        static const int LADO4[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
                        for (const auto& l : LADO4) {
                            const BlockType v = getNeighborBlockCached(x, y, z, l[0], 0, l[1]);
                            if (!esAguaCualquiera(v)) continue;
                            const float h = esAguaCualquiera(getNeighborBlockCached(x, y, z, l[0], 1, l[1]))
                                                ? 1.0f : Compuesto::Agua::alturaVisual(v);
                            if (h > hAgua) hAgua = h;
                        }
                        if (hAgua > hCapa + 0.03f) {
                            const GLuint texAgua = texSegura(BLOCK_WATER, 0);
                            texturasTransparentes.insert(texAgua);
                            const float lf = faceLightFactor(x, y, z, 0, 1, 0);
                            // Poca agua encima de la capa: clara (el shader saca la
                            // transparencia de este mismo tono).
                            const float cr = lf * 0.70f * 0.95f, cg = lf * 0.85f, cb = lf;
                            const float ya = wy + hAgua;
                            auto& vA = verticesByTexture[texAgua];
                            auto& cA = colorsByTexture[texAgua];
                            auto& uA = uvsByTexture[texAgua];
                            const float PX[4] = { wx, wx, wx + 1.0f, wx + 1.0f };
                            const float PZ[4] = { wz, wz + 1.0f, wz + 1.0f, wz };
                            const float PU[4] = { 0.0f, 0.0f, 1.0f, 1.0f }, PV[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                            for (int i = 0; i < 4; ++i) {
                                vA.push_back(PX[i]); vA.push_back(ya); vA.push_back(PZ[i]);
                                cA.push_back(cr); cA.push_back(cg); cA.push_back(cb); cA.push_back(0.45f);
                                uA.push_back(PU[i]); uA.push_back(PV[i]);
                            }
                        }
                    }

                    // ⭐ La luz ya NO se muestrea una vez por bloque: cada
                    // cara la toma de su bloque adyacente (faceLightFactor).
                    // Para la vegetación en cruz se usa la celda de la propia
                    // planta, que al ser transparente al cielo tiene la luz
                    // correcta del punto donde vive.

                    // COLORED LIGHTING - Obtener color de luz
                    float lightColorR, lightColorG, lightColorB;
                    chunk->getLightColor(x, y, z, lightColorR, lightColorG, lightColorB);

                    // ⭐ TIERRA MOJADA: la misma textura, mas oscura.
                    //
                    // Es lo que le pasa al suelo empapado de verdad: el agua
                    // rellena los huecos entre granos y refleja menos luz, asi
                    // que se ve mas oscuro y un poco mas frio. No hace falta
                    // una textura nueva -- basta con bajarle el brillo a la
                    // que ya tiene.
                    //
                    // Se aplica ANTES del tinte del agua para que las dos
                    // cosas puedan coincidir en la misma celda sin pelearse.
                    if (estaMojado(block)) {
                        lightColorR *= 0.62f;
                        lightColorG *= 0.64f;
                        lightColorB *= 0.70f;   // menos al azul: queda frio
                    } else if (mojadoPasoMalla > 0 && y >= techoLluvia[x][z]) {
                        // A la intemperie y lloviendo: mojado, mas oscuro.
                        Charcos::oscurecer(mojadoPasoMalla, lightColorR, lightColorG, lightColorB);
                    }

                    // AGUA: Configurar color azulado
                    // Reconoce las DOS aguas: la clasica y la que lleva nivel.
                    bool isWater = esAguaCualquiera(block);
                    bool isLava = (block == BLOCK_LAVA);
                    // La LAVA ya NO se agrupa con la flor naranja.
                    // Antes compartían la misma rama y la lava heredaba el
                    // tratamiento de "flor": tinte naranja de vegetación y
                    // alpha 0.6 (semi-transparente). La lava es un líquido
                    // OPACO y debe renderizarse con su propia textura, sin
                    // teñir ni transparencia.
                    bool isTransparent = isWater;
                    float uvAnimOffset = 0.0f; // Sin offset - la animación se maneja en el render

                    // Anotar la textura del agua como transparente para que el
                    // render la mande al pase con blending. Se registra la
                    // textura REAL que usara el batch (el frame animado), asi
                    // que la clasificacion no puede desincronizarse.
                    if (isTransparent) {
                        texturasTransparentes.insert(
                            texSegura(block, 0));
                    }

                    if (isWater) {
                        // Color azulado semi-transparente para agua
                        lightColorR *= 0.7f;
                        lightColorG *= 0.85f;
                        lightColorB *= 1.0f;
                    } else if (isLava) {
                        // Lava: emisiva (brilla por sí misma), sin transparencia.
                        lightColorR *= 1.35f;
                        lightColorG *= 0.85f;
                        lightColorB *= 0.45f;
                    }

                    // ========================================================
                    // SPRITES EN CRUZ (vegetación: hierba corta, flores)
                    // ========================================================
                    // En lugar de un cubo, se dibujan DOS quads verticales
                    // cruzados en diagonal formando una X vista desde arriba.
                    // Es la técnica estándar para vegetación en motores voxel:
                    // barata (2 quads frente a 6 caras) y con buena silueta
                    // desde cualquier ángulo.
                    //
                    // Detalles de implementación:
                    //  - Los quads se dibujan a DOBLE CARA (se emiten los
                    //    vértices en ambos sentidos) porque el back-face
                    //    culling está activo y si no la cruz desaparecería
                    //    al mirarla desde el lado contrario.
                    //  - Se insertan con un margen de 0.07 respecto al borde
                    //    del voxel para que no haya z-fighting con el bloque
                    //    de al lado.
                    //  - Alpha 1.0 + GL_ALPHA_TEST (ya activo en el motor)
                    //    recorta el fondo transparente del PNG.
                    // Los NIVELES entran por aqui (no llenan el voxel, asi
                    // que no valen para el greedy meshing), pero tienen su
                    // propia rama mas abajo con la caja de altura reducida.
                    // ============================================
                    // LA BIZNAGA: EL BARRIL DEL DESIERTO
                    // ============================================
                    // BUG QUE ESTO CORRIGE: la biznaga se GENERABA, tenia su
                    // textura y su caja de colision, pero NO tenia rama aqui.
                    //
                    // Sin rama no llegaba al `continue` que salta el cubo, asi
                    // que caia al camino generico y se dibujaba como un CUBO
                    // ENTERO. Y como su ID vive fuera del enum, el switch de
                    // getBlockTexture no la reconocia y devolvia su
                    // `default: Piedra.png`.
                    //
                    // Resultado en pantalla: parches grises macizos tirados
                    // sobre el pasto, con cuadros verdes incrustados donde
                    // asomaban las caras del terreno de al lado. Parecia
                    // terreno roto, pero era la planta dibujada como roca.
                    //
                    // Ademas el jugador la atravesaba a medias: chocaba con la
                    // caja de la bola (que si estaba bien declarada) mientras
                    // veia un cubo -- de ahi la sensacion de "no colisiona".
                    //
                    // Se dibuja con las MISMAS medidas que declara
                    // nopalHitboxCon(), que es lo que hace que lo que se ve y
                    // lo que se toca coincidan.
                    // ================================================
                    // EL MAGUEY: ROSETA DE PENCAS LANCEOLADAS
                    // ================================================
                    // Modelo hecho sobre fotos de agave real.
                    //
                    // ⭐ LA DIFERENCIA CLAVE CON EL MODELO ANTERIOR: cada
                    // penca es un PRISMA ORIENTADO, no una cadena de cajas.
                    //
                    // Una caja esta alineada a los ejes del mundo, asi que una
                    // penca que sale en diagonal se dibujaba ESCALONADA -- una
                    // escalerita de cubos en vez de una hoja lisa. Con ocho
                    // vertices colocados en la direccion real de la penca, la
                    // hoja sale recta y afilada mire donde mire.
                    //
                    // Lo que se reproduce de las fotos:
                    //
                    //   LA PIÑA. Base compacta y abombada de donde nacen todas
                    //   las pencas. Es el corazon donde se acumulan los
                    //   azucares, y donde se abre el cajete al capar.
                    //
                    //   PENCAS LANCEOLADAS. Anchas en la base (7 px), se
                    //   estrechan hasta acabar en punta. Carnosas: 3 px de
                    //   canto, no laminas planas.
                    //
                    //   ESPIRAL AUREA. Cada penca gira 137.5 grados respecto a
                    //   la anterior, que es el angulo real de las plantas: con
                    //   el, ninguna hoja tapa a la de abajo y la roseta se ve
                    //   densa y ordenada.
                    //
                    //   LA PUA. Espina dura y oscura rematando cada penca. Es
                    //   lo que mas resalta en las fotos.
                    // ⭐ GUARDA CONTRA LA GEOMETRIA FANTASMA
                    //
                    // Un compuesto de una familia que todavia no tiene mesher
                    // no encaja en ninguna rama de abajo y CAERIA AL MESHER
                    // CUBICO: saldria un cubo con una textura cualquiera.
                    //
                    // Eso es justo el "cubo fantasma". No se tapa ni se hace
                    // transparente: NO SE EMITE NADA. La celda conserva su
                    // estado (no se borra el bloque: un save de una version
                    // mas nueva volveria a verse bien al actualizar el juego),
                    // pero no ensucia la pantalla.
                    if (Compuesto::esCompuesto(block) &&
                        !Compuesto::puedeDibujarse(block)) {
                        continue;   // sin geometria, sin cubo
                    }

                    if (Compuesto::esCompuesto(block) &&
                        Compuesto::familiaDe(block) == Compuesto::FAM_MAGUEY) {
                        namespace M = Compuesto::Maguey;

                        const uint16_t etapa  = M::etapaDe(block);
                        const uint16_t giro   = M::giroDe(block);
                        const uint16_t nPunt  = M::puntasDe(block);
                        const uint16_t jugo   = M::aguamielDe(block);
                        const bool     capado = M::capadoDe(block);
                        const float    esc    = M::escalaDeEtapa(etapa);

                        // ================================================
                        // ⭐ LA PLANTA PUEDE MEDIR VARIAS CELDAS
                        // ================================================
                        // Un maguey de verdad va de retoño a ejemplar de
                        // varios metros, y eso no cabe en un voxel. La planta
                        // ocupa CELDAS segun su etapa (1 el brote, 4 el
                        // productor) y cada celda dibuja SU TROZO.
                        //
                        // Aqui NO se dibuja "un maguey pequeño por celda":
                        // eso se veria como una torre de matas apiladas. Se
                        // dibuja la planta ENTERA, grande, y cada celda emite
                        // solo la parte que le cae dentro -- lo que sobra
                        // hacia arriba lo pone la celda de encima.
                        //
                        // Asi la silueta es una sola planta continua aunque
                        // se esten mallando cuatro bloques por separado.
                        const int CELDAS = M::celdasDeEtapa(etapa);
                        const int SEG    = (int)M::segmentoDe(block);

                        // ====================================================
                        // ⭐ LA PLANTA ENTERA SE DIBUJA DESDE SU CELDA BASE
                        // ====================================================
                        // BUG QUE ESTO CORRIGE: las pencas salian desconectadas
                        // del cuerpo -- trozos de hoja flotando, huecos entre el
                        // nucleo y las hojas, y hojas que empezaban en el aire.
                        //
                        // LA CAUSA NO ERA EL PUNTO DE NACIMIENTO. Ese ya estaba
                        // bien: la penca nace a RADIO*0.34 y la piña llega a
                        // RADIO*0.52, o sea que el arranque cae DENTRO del
                        // volumen del nucleo en las cinco etapas (comprobado
                        // etapa por etapa). El problema era otro:
                        //
                        // Cada celda dibujaba solo su franja vertical y tiraba
                        // los quads que se salieran de ella:
                        //
                        //     if (hi < -0.02f || lo > 1.02f) continue;
                        //
                        // Pero una penca sale hacia ARRIBA y hacia AFUERA, asi
                        // que cruza la frontera entre celdas EN DIAGONAL. Un
                        // quad asi se sale por arriba en la celda de abajo y
                        // por abajo en la de arriba: las DOS lo descartaban y
                        // no lo dibujaba ninguna.
                        //
                        // Medido sobre la geometria real, se perdia:
                        //     BROTE    (1 celda)   0 %   <- por eso se veia bien
                        //     JOVEN    (2 celdas) 45 %
                        //     ADULTO   (3 celdas) 59 %
                        //     MADURO   (4 celdas) 68 %
                        //     PRODUCTOR(4 celdas) 67 %
                        //
                        // O sea: cuanto mas grande la planta, mas rota. El
                        // brote se veia perfecto y el productor era un amasijo
                        // de trozos sueltos -- exactamente el sintoma.
                        //
                        // EL ARREGLO. La geometria se emite COMPLETA desde la
                        // celda de abajo y las de arriba no dibujan nada. Un
                        // quad no se parte nunca, asi que no hay frontera donde
                        // perderse y la planta es una sola pieza continua:
                        // suelo -> piña -> pencas, sin cortes.
                        //
                        // Cabe de sobra: la roseta mide como mucho 2.80 de alto
                        // y 1.12 de radio, y el mesher alcanza todo el chunk.
                        //
                        // ⚠️ Las celdas altas SIGUEN existiendo en el mundo: son
                        // las que dan la colision y las que ocupan el espacio.
                        // Lo unico que cambia es quien las pinta.
                        if (SEG != 0) continue;

                        // ⭐ ALTO Y DIAMETRO, DEL MISMO NUMERO.
                        //
                        // La descripcion pide que la roseta sea tan ancha como
                        // alta (1.5-3.0 m las dos cosas). La unica forma de
                        // garantizarlo es sacar ambas del mismo dato: si se
                        // calculan por separado, cualquier tope que salte en
                        // una rompe la proporcion.
                        //
                        // Es lo que pasaba: el alto crecia con las celdas
                        // mientras el radio se quedaba clavado en su maximo,
                        // y salia un mastil de hojas (proporcion 1.79 cuando
                        // toca 1.00).
                        const float ALTO = M::alturaReal(CELDAS);

                        // ⭐ Y A LO ANCHO CRECE IGUAL QUE A LO ALTO.
                        //
                        // La descripcion botanica es tajante: la roseta mide
                        // 1.5-3.0 m de alto y 1.5-3.0 m de DIAMETRO. O sea
                        // que es tan ancha como alta -- una media esfera.
                        //
                        // El modelo tenia el ancho topado en media celda
                        // mientras subia hasta cuatro bloques: proporcion 4:1
                        // donde toca 1:1. Por eso se veia como un mastil de
                        // hojas y no como un maguey.
                        //
                        // Ahora el radio sale de las celdas que ocupa, asi que
                        // diametro y alto van de la mano.
                        const float RADIO = M::radioDeCeldas(CELDAS);

                        // La geometria se calcula en coordenadas de la PLANTA
                        // (0 = su suelo) y se baja por el segmento para caer
                        // en la celda que se esta mallando.
                        //
                        // ⭐ Y SE POSA SOBRE EL SUELO QUE TENGA DEBAJO.
                        //
                        // El terreno tiene NIVELES PARCIALES: una capa de
                        // tierra puede medir 3, 4, 5... de 16 px en vez del
                        // bloque entero. La planta se coloca en la celda de
                        // ENCIMA de esa capa, asi que si dibujara desde el
                        // suelo de SU celda quedaria FLOTANDO -- sobre un
                        // nivel 1 el hueco es de 13 px, casi un bloque
                        // entero de aire entre la mata y la tierra.
                        //
                        // Se resuelve bajando el modelo justo lo que le falta
                        // al bloque de abajo para ser entero. Asi la planta
                        // se posa sobre la tierra, no sobre la reja invisible
                        // de la cuadricula.
                        //
                        // Solo la celda BASE se baja: las de arriba van
                        // pegadas a ella y la siguen solas por el DESP_Y.
                        float POSADA = 0.0f;
                        {
                            const BlockType abajo =
                                getNeighborBlockCached(x, y, z, 0, -1, 0);
                            // alturaDe() ya traduce niveles y celdas mixtas.
                            // Un bloque entero da 1.0 y no baja nada.
                            if (abajo != BLOCK_AIR) {
                                const float h = alturaDe(abajo);
                                if (h > 0.0f && h < 1.0f) POSADA = 1.0f - h;
                            }
                        }

                        // ⭐ EL MODELO SE LEVANTA UN POCO DEL SUELO.
                        //
                        // La piña arrancaba justo en y = 0, asi que su mitad
                        // inferior quedaba METIDA en el bloque de abajo: por
                        // fuera solo asomaba el casquete, y en los retoños
                        // -- donde la piña mide 2 px -- practicamente no se
                        // veia el modelo, solo las hojas saliendo del suelo.
                        //
                        // Subiendola un pelo, la cupula se ve entera y la
                        // planta se lee como POSADA sobre la tierra en vez de
                        // como enterrada en ella.
                        //
                        // ⚠️ ESTO ES SOLO VISUAL. DESP_Y lo usa unicamente el
                        // mesher: la HITBOX la dan cajaDePiezaN y
                        // nopalHitboxCon, que no miran esta variable. La
                        // planta se sigue seleccionando y colisionando en su
                        // celda, y sigue plantada en la tierra/arena.
                        //
                        // Es pequeño a proposito (1.5 px de 16). Mas alto
                        // empezaria a verse FLOTANDO, que es el defecto
                        // contrario y peor: una planta despegada del suelo.
                        constexpr float ELEVADO = 1.5f / 16.0f;

                        const float DESP_Y = -(float)SEG - POSADA + ELEVADO;

                        const float lzm = faceLightFactor(x, y, z, 0, 1, 0);
                        auto tope1 = [](float v) { return v > 1.0f ? 1.0f : v; };

                        const GLuint texHoja = texSegura(BLOCK_IXTLE_HOJA, 0);
                        const GLuint texPua  = texSegura(BLOCK_MAGUEY_PUNTA, 0);

                        constexpr float PXL = 1.0f / 16.0f;
                        const float CEN = 0.5f;

                        // ---- LA PENCA: SUPERFICIE BARRIDA SOBRE UNA CURVA ----
                        //
                        // ⭐ NO ES UNA CAJA NI UN PRISMA. Es una superficie
                        // generada recorriendo una CURVA y colocando en cada
                        // paso una SECCION TRANSVERSAL EN V.
                        //
                        // Por que el modelo anterior se veia cubico, medido:
                        // con escala 1.90 la penca llegaba a 0.44 de largo
                        // pero 0.61 de ANCHO -- mas ancha que larga. Un
                        // cuerpo asi es una caja, se le pongan los vertices
                        // donde se le pongan. Ademas la piña eran literalmente
                        // tres cajas apiladas en el centro de la silueta.
                        //
                        // Aqui la penca se define por:
                        //
                        //   P(s) = punto de la curva en s = 0..1
                        //   w(s) = ancho en ese punto  (lanceolado)
                        //   g(s) = grosor en ese punto (carnoso, se afila)
                        //
                        // y en cada s se emite un anillo de CINCO puntos que
                        // forman una V abierta -- el canal central del agave:
                        //
                        //        0           4        <- bordes altos
                        //         \         /
                        //          1     3
                        //             2             <- fondo del canal
                        //
                        // Al unir anillos consecutivos sale una superficie
                        // acanalada y continua, con volumen real y bordes que
                        // se estrechan hasta un PICO de verdad (en s = 1 el
                        // ancho es 0 y los cinco puntos colapsan).
                        //
                        // Se emite en QUADS porque el motor dibuja GL_QUADS;
                        // en el pico el quad degenera a triangulo, que es
                        // exactamente lo que se quiere.
                        constexpr int PASOS = 6;   // tramos por penca
                        constexpr int LADOS = 4;   // quads por anillo (5 pts)

                        auto pencaCurva = [&](GLuint tex,
                                              float dirX, float dirZ,
                                              float largo,      // alcance horizontal
                                              float alto,       // altura que gana
                                              float caida,      // cuanto se vence al final
                                              float anchoMax,   // en su parte mas ancha
                                              float grosor,
                                              float torsion,    // giro sobre su eje
                                              float y0,         // donde nace
                                              float r0,         // a que radio nace
                                              float br) {
                            if (tex == 0) return;

                            const float lf = tope1(lzm) * br;
                            const float cr = tope1(lf * lightColorR);
                            const float cg = tope1(lf * lightColorG);
                            const float cb = tope1(lf * lightColorB);

                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];

                            // Perpendicular horizontal: por ahi se ensancha.
                            const float px = -dirZ, pz = dirX;

                            // Un anillo de la seccion en V, en s.
                            struct Pt { float x, y, z; };
                            Pt anillo[2][LADOS + 1];
                            float uAnt = 0.0f;

                            for (int paso = 0; paso <= PASOS; ++paso) {
                                const float s = (float)paso / (float)PASOS;

                                // --- LA CURVA ---
                                // Sube deprisa al principio y se vence al
                                // final: es el perfil de una hoja de agave.
                                // sin(s*PI/2) da esa subida que se aplana.
                                const float subida = sinf(s * 1.5707963f);
                                const float rad    = r0 + largo * s;
                                const float cy     = y0 + alto * subida
                                                   - caida * s * s * s;

                                // --- ANCHO LANCEOLADO ---
                                // Estrecha en la base, ancha al ~35%, y en
                                // punta fina al final. sin(s*PI)^0.7 sube
                                // rapido y baja despacio: la forma de lanza.
                                float w = anchoMax
                                        * powf(sinf(s * 3.14159265f), 0.62f);
                                // Que no nazca de un hilo: la base tiene carne.
                                if (s < 0.18f) {
                                    const float k = s / 0.18f;
                                    const float wb = anchoMax * 0.55f;
                                    w = wb + (w - wb) * k;
                                }
                                if (paso == PASOS) w = 0.0f;   // PICO

                                // --- GROSOR ---
                                // Carnosa abajo, afilada arriba.
                                const float g = grosor * (1.0f - 0.85f * s * s);

                                // --- TORSION ---
                                // La penca gira un poco sobre su eje segun
                                // avanza. Es lo que hace que dos pencas
                                // vecinas no se lean como copias.
                                const float tw = torsion * s;
                                const float ct = cosf(tw), st = sinf(tw);

                                const float bx = CEN + dirX * rad;
                                const float bz = CEN + dirZ * rad;

                                const int cur = paso & 1;
                                for (int i = 0; i <= LADOS; ++i) {
                                    // q: -1 en un borde, +1 en el otro.
                                    const float q = (float)i / (float)LADOS
                                                  * 2.0f - 1.0f;
                                    // CANAL EN V: los bordes suben y el
                                    // centro se hunde. q*q hace la parabola.
                                    const float hondo = (q * q - 0.5f) * g;

                                    // Ancho y hondo, girados por la torsion.
                                    const float lat = q * w * 0.5f;
                                    const float lx = lat * ct - hondo * st;
                                    const float ly = lat * st + hondo * ct;

                                    // DESP_Y baja la geometria al segmento
                                    // que le toca a esta celda: la planta se
                                    // piensa entera y cada celda dibuja su
                                    // franja.
                                    anillo[cur][i].x = bx + px * lx;
                                    anillo[cur][i].y = cy + ly + DESP_Y;
                                    anillo[cur][i].z = bz + pz * lx;
                                }

                                if (paso == 0) { uAnt = 0.0f; continue; }

                                const int ant = (paso - 1) & 1;

                                // ⭐ LA TEXTURA SE ESTIRA EN LA BASE DE LA
                                // PENCA.
                                //
                                // La V avanzaba con `s` a secas -- reparto
                                // LINEAL a lo largo de la hoja -- pero la
                                // penca NO es un rectangulo: es lanceolada,
                                // asi que abajo mide `anchoMax * 0.55` y en
                                // su parte mas ancha llega al `anchoMax`
                                // entero.
                                //
                                // Con la V lineal, esa base estrecha recibe la
                                // misma FRANJA de textura que la parte ancha,
                                // pero tiene MENOS superficie donde ponerla:
                                // el dibujo se comprime contra el arranque de
                                // la hoja y deja ver el hueco entre la penca y
                                // la piña -- los espacios vacios del modelo.
                                //
                                // Se arregla dandole a la base MAS textura de
                                // la que le tocaria por longitud: se estira
                                // hacia el arranque para que cubra hasta el
                                // nacimiento de la hoja.
                                //
                                // s^ESTIRADO_BASE con el exponente < 1 empuja
                                // la V hacia arriba: el primer tramo de la
                                // hoja se queda con una porcion mayor del
                                // mapa, que es justo estirar la textura donde
                                // la penca es estrecha.
                                constexpr float ESTIRADO_BASE = 0.68f;
                                const float uAct = powf(s, ESTIRADO_BASE);

                                for (int i = 0; i < LADOS; ++i) {
                                    // El quad entre dos anillos.
                                    const Pt& a = anillo[ant][i];
                                    const Pt& b = anillo[ant][i + 1];
                                    const Pt& c = anillo[cur][i + 1];
                                    const Pt& d = anillo[cur][i];

                                    // ⭐ SIN RECORTE POR CELDA.
                                    //
                                    // AQUI ESTABA EL HUECO. Este descarte
                                    // tiraba el quad que cruzaba la frontera de
                                    // celda en diagonal -- y una penca la cruza
                                    // siempre, porque sale hacia arriba y hacia
                                    // afuera a la vez. Ni la celda de abajo ni
                                    // la de arriba lo dibujaban: hasta el 68 %
                                    // de la hoja desaparecia en un MADURO.
                                    //
                                    // El motivo por el que existia era evitar
                                    // que las cuatro celdas emitieran la planta
                                    // entera y salieran cuatro magueyes
                                    // encajados. Ese problema ya lo resuelve el
                                    // `if (SEG != 0) continue` de arriba, que
                                    // deja dibujar SOLO a la celda base -- y lo
                                    // resuelve sin partir un solo quad.

                                    // U de la textura: a lo ancho de la hoja.
                                    const float u0 = (float)i / (float)LADOS;
                                    const float u1 = (float)(i + 1) / (float)LADOS;

                                    // Los bordes un pelin mas oscuros que el
                                    // centro: da relieve al canal sin luz por
                                    // pixel.
                                    const float mid = fabsf((float)i
                                                    / (float)LADOS - 0.5f);
                                    const float sh  = 1.0f - 0.14f * (1.0f - mid * 2.0f);
                                    const float qr = tope1(cr * sh);
                                    const float qg = tope1(cg * sh);
                                    const float qb = tope1(cb * sh);

                                    const float PX_[4] = { a.x, b.x, c.x, d.x };
                                    const float PY_[4] = { a.y, b.y, c.y, d.y };
                                    const float PZ_[4] = { a.z, b.z, c.z, d.z };
                                    const float TU[4]  = { u0, u1, u1, u0 };
                                    const float TV[4]  = { uAnt, uAnt, uAct, uAct };

                                    // Se emite POR LAS DOS CARAS: una hoja es
                                    // una superficie, no un solido, y sin el
                                    // reverso desapareceria segun el angulo.
                                    for (int i2 = 0; i2 < 4; ++i2) {
                                        V.push_back(wx + PX_[i2]);
                                        V.push_back(wy + PY_[i2]);
                                        V.push_back(wz + PZ_[i2]);
                                        C.push_back(qr); C.push_back(qg);
                                        C.push_back(qb); C.push_back(1.0f);
                                        U.push_back(TU[i2]); U.push_back(TV[i2]);
                                    }
                                    for (int i2 = 3; i2 >= 0; --i2) {
                                        V.push_back(wx + PX_[i2]);
                                        V.push_back(wy + PY_[i2]);
                                        V.push_back(wz + PZ_[i2]);
                                        C.push_back(qr * 0.82f);
                                        C.push_back(qg * 0.82f);
                                        C.push_back(qb * 0.82f);
                                        C.push_back(1.0f);
                                        U.push_back(TU[i2]); U.push_back(TV[i2]);
                                    }
                                }
                                uAnt = uAct;
                            }
                        };

                        // ---- LA PUA: CONO DE VERDAD ----
                        //
                        // Una piramide de base cuadrada que se afila a un
                        // punto. No es una caja escalada: los cuatro vertices
                        // de arriba colapsan en el pico.
                        auto pua = [&](GLuint tex,
                                       float bx, float by, float bz,
                                       float tx, float ty, float tz,
                                       float radio, float br) {
                            if (tex == 0) return;
                            const float lf = tope1(lzm) * br;
                            const float cr = tope1(lf * lightColorR);
                            const float cg = tope1(lf * lightColorG);
                            const float cb = tope1(lf * lightColorB);
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];

                            // Base circular de 5 puntos alrededor de (bx,by,bz).
                            constexpr int N = 5;
                            float BX[N], BY[N], BZ[N];
                            // Eje de la pua.
                            float ex = tx - bx, ey = ty - by, ez = tz - bz;
                            const float el = sqrtf(ex*ex + ey*ey + ez*ez);
                            if (el < 1e-5f) return;
                            ex /= el; ey /= el; ez /= el;
                            // Dos perpendiculares al eje.
                            float ux = -ez, uy = 0.0f, uz = ex;
                            const float ul = sqrtf(ux*ux + uz*uz);
                            if (ul > 1e-5f) { ux /= ul; uz /= ul; }
                            else { ux = 1.0f; uz = 0.0f; }
                            const float vx2 = ey*uz - ez*uy;
                            const float vy2 = ez*ux - ex*uz;
                            const float vz2 = ex*uy - ey*ux;

                            for (int i = 0; i < N; ++i) {
                                const float a = 6.2831853f * (float)i / (float)N;
                                const float ca = cosf(a) * radio;
                                const float sa = sinf(a) * radio;
                                BX[i] = bx + ux*ca + vx2*sa;
                                BY[i] = by + uy*ca + vy2*sa;
                                BZ[i] = bz + uz*ca + vz2*sa;
                            }
                            for (int i = 0; i < N; ++i) {
                                const int j = (i + 1) % N;
                                // Quad degenerado: los dos ultimos puntos son
                                // el pico. Sale un triangulo.
                                const float PX_[4] = { BX[i], BX[j], tx, tx };
                                const float PY_[4] = { BY[i], BY[j], ty, ty };
                                const float PZ_[4] = { BZ[i], BZ[j], tz, tz };
                                const float TU[4] = { 0.2f, 0.8f, 0.5f, 0.5f };
                                const float TV[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                                for (int k = 0; k < 4; ++k) {
                                    V.push_back(wx + PX_[k]);
                                    V.push_back(wy + PY_[k]);
                                    V.push_back(wz + PZ_[k]);
                                    C.push_back(cr); C.push_back(cg);
                                    C.push_back(cb); C.push_back(1.0f);
                                    U.push_back(TU[k]); U.push_back(TV[k]);
                                }
                            }
                        };

                        // Caja recta, para la piña y el cajete (que si son
                        // formas alineadas a los ejes).
                        auto caja = [&](GLuint tex,
                                        float x0, float y0, float z0,
                                        float x1, float y1, float z1,
                                        float br) {
                            if (tex == 0) return;
                            if (x1-x0 < 0.002f || y1-y0 < 0.002f || z1-z0 < 0.002f)
                                return;
                            const float lf = tope1(lzm) * br;
                            const float r = tope1(lf * lightColorR);
                            const float g = tope1(lf * lightColorG);
                            const float b = tope1(lf * lightColorB);
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];
                            const float P[6][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}},
                              {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}},
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}},
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}},
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}},
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}},
                            };
                            const float T[6][4][2] = {
                              {{x0,z0},{x0,z1},{x1,z1},{x1,z0}},
                              {{x0,z0},{x1,z0},{x1,z1},{x0,z1}},
                              {{z0,1-y1},{z0,1-y0},{z1,1-y0},{z1,1-y1}},
                              {{z0,1-y0},{z1,1-y0},{z1,1-y1},{z0,1-y1}},
                              {{x0,1-y0},{x1,1-y0},{x1,1-y1},{x0,1-y1}},
                              {{x0,1-y0},{x0,1-y1},{x1,1-y1},{x1,1-y0}},
                            };
                            for (int cara = 0; cara < 6; ++cara)
                                for (int i = 0; i < 4; ++i) {
                                    V.push_back(wx + P[cara][i][0]);
                                    V.push_back(wy + P[cara][i][1]);
                                    V.push_back(wz + P[cara][i][2]);
                                    C.push_back(r); C.push_back(g);
                                    C.push_back(b); C.push_back(1.0f);
                                    U.push_back(T[cara][i][0]);
                                    U.push_back(T[cara][i][1]);
                                }
                        };

                        // Semilla estable: la misma planta se dibuja igual
                        // siempre, y dos vecinas no salen calcadas.
                        unsigned hm = (unsigned)((int)wx * 73856093)
                                    ^ (unsigned)((int)wy * 19349663)
                                    ^ (unsigned)((int)wz * 83492791)
                                    ^ (unsigned)(giro * 2654435761u);
                        hm ^= hm >> 13; hm *= 1274126177u; hm ^= hm >> 16;
                        auto dado = [&](unsigned sal) {
                            unsigned v = hm ^ (sal * 2654435761u);
                            v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                            v *= 3266489917u; v ^= v >> 16;
                            return v;
                        };

                        // ---- TAMAÑO ----
                        // (CELDAS, SEG, ALTO, RADIO y DESP_Y se calculan mas
                        // arriba, antes de las lambdas que los usan.)

                        // ---- LA PIÑA: CUPULA, NO CUBOS ----
                        //
                        // ⭐ AQUI ESTABA EL BUG MAS VISIBLE. La piña eran
                        // TRES CAJAS APILADAS, y estan justo en el centro de
                        // la silueta: lo primero que ve el ojo. Por muy bien
                        // que salieran las hojas, el corazon de la planta era
                        // literalmente un monton de cubos.
                        //
                        // Ahora es una cupula de revolucion: anillos de radio
                        // decreciente segun un cuarto de circulo, unidos en
                        // quads. Redonda de verdad y desde cualquier angulo.
                        // ⭐ SOLO EN LA CELDA DE ABAJO. La piña es el corazon
                        // de la planta y esta a ras de suelo; las celdas de
                        // arriba solo llevan hojas.
                        if (SEG == 0) {
                            // ⚠️ LA PIÑA TIENE QUE SER GORDA.
                            //
                            // Era 0.085 + 0.05*esc: entre 0.11 y 0.18 de
                            // radio, o sea 1.8-2.9 px. Un boton diminuto en
                            // el centro de una planta de cuatro bloques -- por
                            // eso las hojas parecian no salir de ningun sitio
                            // y la mata se veia "no conectada".
                            //
                            // La piña de un maguey pulquero es un cuerpo
                            // macizo del que arrancan TODAS las pencas: es el
                            // corazon que se cuece para el mezcal. Tiene que
                            // leerse como tal, y ademas darles a las hojas una
                            // base ancha de la que nacer.
                            const float pr = RADIO * 0.52f;
                            const float ph = M::altoHoja(esc) * 0.30f;
                            constexpr int ANI  = 4;   // anillos en altura
                            constexpr int SEGS = 8;   // segmentos alrededor

                            for (int k = 0; k < ANI; ++k) {
                                const float t0 = (float)k / (float)ANI;
                                const float t1 = (float)(k + 1) / (float)ANI;
                                // Cuarto de circulo: radio = cos, altura = sin.
                                // Da el perfil abombado de la piña.
                                const float r0 = pr * cosf(t0 * 1.5707963f);
                                const float r1 = pr * cosf(t1 * 1.5707963f);
                                // POSADA baja la piña hasta el suelo real: si
                                // debajo hay un nivel parcial, se hunde lo que
                                // le falta a esa capa para ser bloque entero.
                                // + ELEVADO: la piña sube lo mismo que las
                                // hojas (que lo llevan dentro de DESP_Y). Si
                                // solo subieran las hojas, quedarian
                                // despegadas del cuerpo del que nacen.
                                //
                                // ⭐ Y EL ARRANQUE SE HUNDE EN LA TIERRA.
                                //
                                // La piña es una CUPULA: abierta por abajo, sin
                                // tapa. Con ELEVADO subiendola 1.5 px quedaba un
                                // hueco entre su borde y el suelo, y desde un
                                // angulo bajo se veia POR DEBAJO de la planta --
                                // el hueco entre la mata y el terreno.
                                //
                                // Se resuelve arrancando el primer anillo por
                                // DEBAJO del suelo (SOTERRADO). Como el terreno
                                // lo tapa, no se ve hundida: se ve plantada. Es
                                // la pequeña interseccion tecnica que hace falta
                                // para que no queden gaps.
                                //
                                // Solo afecta al anillo de abajo (t0 == 0): el
                                // resto de la cupula conserva su perfil.
                                constexpr float SOTERRADO = 2.5f / 16.0f;
                                const float hundido = (t0 <= 0.0f) ? SOTERRADO : 0.0f;
                                const float y0 = ph * sinf(t0 * 1.5707963f)
                                               - POSADA + ELEVADO - hundido;
                                const float y1 = ph * sinf(t1 * 1.5707963f) - POSADA + ELEVADO;
                                const float brk = 0.80f + 0.14f * t0;

                                for (int s = 0; s < SEGS; ++s) {
                                    const float a0 = 6.2831853f * (float)s / (float)SEGS;
                                    const float a1 = 6.2831853f * (float)(s+1) / (float)SEGS;
                                    const float c0 = cosf(a0), n0 = sinf(a0);
                                    const float c1 = cosf(a1), n1 = sinf(a1);

                                    const float PX_[4] = {
                                        CEN + c0*r0, CEN + c1*r0,
                                        CEN + c1*r1, CEN + c0*r1 };
                                    const float PY_[4] = { y0, y0, y1, y1 };
                                    const float PZ_[4] = {
                                        CEN + n0*r0, CEN + n1*r0,
                                        CEN + n1*r1, CEN + n0*r1 };

                                    const float lf = tope1(lzm) * brk;
                                    const float qr = tope1(lf * lightColorR);
                                    const float qg = tope1(lf * lightColorG);
                                    const float qb = tope1(lf * lightColorB);
                                    auto& V = verticesByTexture[texHoja];
                                    auto& C = colorsByTexture[texHoja];
                                    auto& U = uvsByTexture[texHoja];
                                    if (texHoja == 0) break;
                                    const float TU[4] = {
                                        (float)s/(float)SEGS, (float)(s+1)/(float)SEGS,
                                        (float)(s+1)/(float)SEGS, (float)s/(float)SEGS };
                                    const float TV[4] = { t0, t0, t1, t1 };
                                    for (int i2 = 0; i2 < 4; ++i2) {
                                        V.push_back(wx + PX_[i2]);
                                        V.push_back(wy + PY_[i2]);
                                        V.push_back(wz + PZ_[i2]);
                                        C.push_back(qr); C.push_back(qg);
                                        C.push_back(qb); C.push_back(1.0f);
                                        U.push_back(TU[i2]); U.push_back(TV[i2]);
                                    }
                                }
                            }
                        }

                        // ---- LAS PENCAS ----
                        //
                        // En espiral aurea: cada una gira 137.5 grados sobre
                        // la anterior, que es el angulo real de las plantas.
                        // Con el, ninguna hoja tapa a la de abajo.
                        //
                        // ⚠️ LA PROPORCION ES LO QUE HACE QUE PAREZCA UNA
                        // PLANTA Y NO UNA CAJA.
                        //
                        // El modelo anterior fallaba aqui, y se puede medir:
                        // con escala 1.90 la penca alcanzaba 0.44 de largo
                        // pero 0.61 de ANCHO. Una hoja mas ancha que larga es
                        // una caja, da igual como se emitan sus vertices.
                        //
                        // Regla nueva: el ancho es una FRACCION del recorrido
                        // real de la penca, nunca un valor suelto. Asi la
                        // esbeltez esta garantizada por construccion y no
                        // depende de acertar constantes a mano.
                        // ⚠️ EL NUMERO DE HOJAS DECIDE SI SE VE LA LUZ.
                        //
                        // Se pidio expresamente que quedara hueco entre las
                        // pencas, y eso se puede medir: sumando el angulo que
                        // tapa cada hoja a su altura media. Con 12..18 hojas
                        // esa suma daba 10.15 radianes contra los 6.28 del
                        // circulo -- se solapaban vez y media y la roseta se
                        // cerraba en un bulto macizo. Repartiendolas entre
                        // las celdas de la planta se abre: se ve el fondo
                        // entre hoja y hoja, que es lo que la hace leerse
                        // como vegetacion y no como un volumen solido.
                        //
                        // ⭐ MAS PENCAS CUANTO MAS GRANDE.
                        //
                        // Sale de la etapa, no de la escala: es un dato de
                        // diseño de la planta (7 en el brote, 26 en el
                        // productor) y vive junto al resto de sus medidas.
                        //
                        // Como la planta ahora es ALTA, esas pencas se
                        // reparten en varias celdas: no se amontonan todas en
                        // el mismo bloque, asi que la roseta sigue dejando
                        // pasar la luz aunque tenga muchas mas.
                        const int NPENCAS = M::pencasDeEtapa(etapa);
                        constexpr float ANG_ORO = 2.39996f;   // 137.5 grados

                        for (int p = 0; p < NPENCAS; ++p) {
                            const unsigned d = dado((unsigned)p);

                            const float ang = (float)giro * 1.5707963f
                                            + ANG_ORO * (float)p;
                            const float dx = cosf(ang), dz = sinf(ang);

                            // t = 0 la mas interior (vertical, joven), 1 la
                            // mas exterior (tumbada, vieja).
                            const float t = (float)p / (float)(NPENCAS - 1);

                            // Variacion por hoja: ni dos iguales, pero todas
                            // deterministas -- la misma planta se redibuja
                            // igual siempre.
                            const float var  = 0.86f + (float)(d % 28u) * 0.01f;
                            const float var2 = 0.90f + (float)((d>>8) % 20u) * 0.01f;

                            // ⭐ REALISMO: NO TODAS LAS HOJAS TIENEN LA MISMA
                            // EDAD.
                            //
                            // Un agave de verdad no es un abanico regular: en
                            // la misma mata conviven hojas nuevas -- cortas y
                            // erguidas, apretadas en el cogollo -- con hojas
                            // viejas largas y vencidas, y alguna reseca.
                            //
                            // Sin esto, la roseta sale de una regularidad de
                            // molde: todas las hojas separadas el mismo
                            // angulo, con el mismo largo por posicion. Se lee
                            // como geometria, no como planta.
                            //
                            // Una de cada cinco es VIEJA: se alarga, se
                            // tumba mas y pierde color.
                            const bool vieja = ((d >> 20) % 5u) == 0u;
                            // Y una de cada nueve se quedo pequeña, como si
                            // hubiera brotado tarde.
                            const bool tardia = ((d >> 24) % 9u) == 0u;

                            // --- RECORRIDO DE LA PENCA ---
                            // Las de dentro suben mucho y se abren poco; las
                            // de fuera se abren mucho y suben poco.
                            // ⚠️ LAS HOJAS NO LLEGAN AL TECHO DE LA PLANTA.
                            //
                            // Era `ALTO * 0.94` para la mas interior, o sea
                            // que una hoja subia 3.5 de los 3.72 que mide un
                            // maduro. Con el ancho topado eso da un 10:1, y
                            // ademas amontona todas las puas en la punta.
                            //
                            // Un agave es una ROSETA: las hojas salen en
                            // abanico desde la piña, no en columna. La altura
                            // de la planta es la que alcanza la hoja mas
                            // erguida al INCLINARSE, no un mastil.
                            //
                            // Bajando el reparto a 0.80..0.30 la roseta se
                            // abre y las proporciones caen al 4-6:1 real.
                            // El reparto de la roseta: las de dentro suben
                            // casi rectas, las de fuera se abren. Ninguna se
                            // tumba del todo -- una penca de agave se arquea,
                            // no se echa al suelo -- asi que la de fuera
                            // conserva un tercio de su altura.
                            // Donde nace la hoja, medido desde el centro:
                            // pegada a la piña.
                            //
                            // ⚠️ NACE DENTRO DE LA PIÑA, NO FUERA DE ELLA.
                            //
                            // La piña tiene radio RADIO*0.52. Si la hoja
                            // arranca mas afuera, queda un anillo de aire
                            // entre el cuerpo y las hojas: la planta se ve
                            // desmembrada. Arrancando por dentro del bulbo, la
                            // union queda tapada y las hojas SALEN de el.
                            //
                            // M::ARRANQUE es el MISMO numero con el que
                            // radioDeCeldas() reparte el techo entre el
                            // arranque y el recorrido de la hoja. Si los dos
                            // se separan, el radio deja de caber y vuelven a
                            // faltar pencas: por eso se lee de alli en vez de
                            // repetir el 0.34 a mano.
                            const float r0 = RADIO * M::ARRANQUE;

                            // ⚠️ `largo` ES EL RECORRIDO DESDE r0, NO EL
                            // ALCANCE DESDE EL CENTRO.
                            //
                            // Aqui estaba el doble conteo que dejaba las
                            // rosetas grandes sin pencas exteriores. La
                            // formula daba el ALCANCE total desde el eje de
                            // la planta, pero la geometria lo usa como la
                            // longitud A PARTIR de donde nace la hoja:
                            //
                            //     rad = r0 + largo * s        (en pencaCurva)
                            //
                            // asi que r0 se sumaba DOS VECES. En un MADURO
                            // eso son 0.476 de mas -- un tercio del radio
                            // entero -- y por eso el acotado al voxel tenia
                            // que recortar 13 de 21 pencas: no es que no
                            // cupieran, es que se pedia mas sitio del que la
                            // hoja necesita de verdad.
                            //
                            // Restando r0, `largo` pasa a ser lo que dice
                            // ser, y el alcance final (r0 + largo) vuelve a
                            // cuadrar con el RADIO que toca por etapa.
                            float largo = RADIO * (M::ARRANQUE
                                                 + t * (1.0f - M::ARRANQUE))
                                        * var - r0;
                            if (largo < 0.02f) largo = 0.02f;   // nunca nula
                            float alto  = ALTO  * (0.86f - t * 0.42f) * var2;

                            // Las viejas se alargan y se vencen; las tardias
                            // se quedan cortas y erguidas.
                            if (vieja)  { largo *= 1.12f; alto *= 0.80f; }
                            if (tardia) { largo *= 0.62f; alto *= 0.72f; }

                            // ⭐ EL RETOÑO NO ES UN ADULTO EN MINIATURA.
                            //
                            // Los manuales de agave lo describen igual: la
                            // fase juvenil es "una roseta compacta de hojas
                            // CORTAS Y GRUESAS", y la adulta "una roseta
                            // abierta de hojas alargadas". No es la misma
                            // planta a otra escala: cambia la FORMA.
                            //
                            // El modelo anterior solo encogia al adulto, y por
                            // eso el brote salia como un manojo de pelillos
                            // verticales de 1 px -- se perdia contra el pasto.
                            //
                            // Un retoño de verdad se ve como una piñita
                            // achaparrada: hojas cortas, anchas para lo que
                            // miden, y ABIERTAS hacia los lados en vez de
                            // apuntando al cielo.
                            // ⚠️ Sin pasarse: si se achata demasiado deja de
                            // ser una hoja y se lee como un boton. Se busca
                            // que quede CHAPARRO, no aplastado.
                            if (etapa == M::BROTE) {
                                largo *= 1.30f;   // se abre a los lados
                                alto  *= 0.80f;   // y levanta poco
                            } else if (etapa == M::JOVEN) {
                                largo *= 1.15f;
                                alto  *= 0.90f;
                            }

                            // Las de fuera se vencen por su propio peso.
                            //
                            // ⚠️ ACOTADA AL SUELO. La caida se resta de la
                            // altura, y si supera a donde nace la hoja, la
                            // punta se HUNDE BAJO EL BLOQUE: se veria salir
                            // del terreno por debajo. Pasaba en el brote, con
                            // caida 0.20*ALTO contra un nacimiento a
                            // 0.10*ALTO.
                            //
                            // El tope deja siempre un dedo de margen sobre el
                            // suelo de la celda.
                            // ⚠️ NACE EN LA PIÑA, NO A UN DECIMO DE LA PLANTA.
                            //
                            // Era `ALTO * 0.10`, y ALTO es la altura de la
                            // planta ENTERA. En un maguey de cuatro celdas eso
                            // son 0.37: las hojas arrancaban a mas de un
                            // tercio de bloque por encima de la piña, o sea
                            // DESPEGADAS del cuerpo. Es parte de lo que se
                            // veia como "no conectado".
                            //
                            // Las hojas salen de la piña, que esta a ras de
                            // suelo, asi que su arranque depende de la piña,
                            // no de lo alta que llegue a ser la planta.
                            const float y0 = M::altoHoja(esc) * 0.08f;
                            float caida = ALTO * t * t * 0.20f;
                            if (caida > y0 * 0.80f) caida = y0 * 0.80f;

                            // Donde nace, medido desde el centro: pegada a la
                            // piña. Hace falta ya aqui porque el acotado al
                            // voxel (mas abajo) lo descuenta del sitio
                            // disponible.
                            // ⚠️ NACE DENTRO DE LA PIÑA, NO FUERA DE ELLA.
                            //
                            // (r0 se declara ARRIBA, antes de `largo`: este lo
                            // descuenta para no contar dos veces el radio de
                            // nacimiento. Ver la nota alli.)

                            // Recorrido total, para sacar de ahi el ancho.
                            const float recorrido = sqrtf(largo*largo + alto*alto);

                            // --- ANCHO: SIEMPRE ESBELTA ---
                            // Como mucho, un cuarto de lo que mide de largo.
                            // Un agave real anda por 1:6; aqui se deja algo
                            // mas ancha porque a esta escala una hoja de 1:6
                            // se veria como un hilo.
                            // ⚠️⚠️ AQUI ESTABA EL BUG DE "MUY DELGADO".
                            //
                            // El ancho salia de `recorrido * 0.26`, o sea: se
                            // deducia de LO LARGA que era la hoja. Suena
                            // razonable y es justo lo que rompe el modelo,
                            // porque desde que la planta es ALTA el recorrido
                            // se dispara mientras el ancho topa en 0.15.
                            //
                            // Medido en el modelo anterior:
                            //
                            //   hoja interior de un MADURO -> 3.50 de alto
                            //   por 0.0825 de ancho = ratio 42:1
                            //
                            // Un agave real (Agave salmiana, el pulquero) mide
                            // 100-200 cm de largo por 25-36 cm de ancho: ratio
                            // 4:1 a 6:1. O sea que el modelo era SIETE VECES
                            // mas estrecho de lo que debe. A eso se le suma un
                            // grosor de 0.22-1.08 px -- menos de un pixel de
                            // textura -- y el resultado es lo que se veia:
                            // hilos que desaparecen segun el angulo.
                            //
                            // LA REGLA NUEVA: el ancho sale del TAMAÑO DE LA
                            // PLANTA (su radio de roseta), no de lo larga que
                            // sea la hoja. Asi una mata grande tiene hojas
                            // anchas aunque sean largas, que es como funciona
                            // de verdad.
                            // ⭐ EL ANCHO DE LA PENCA, DE LA DESCRIPCION:
                            //
                            //   "de 1 a 2 m de largo y de 15 a 25 cm de
                            //    ancho, siendo muy gruesas y carnosas"
                            //
                            // A escala 1 bloque = 1 metro eso es 0.15-0.25 de
                            // bloque, o sea 2.4 a 4.0 px de textura. Se
                            // reparte con el tamaño de la mata: un retoño se
                            // queda en el minimo y un ejemplar viejo llega al
                            // maximo.
                            constexpr float ANCHO_REAL_MIN = 0.15f;
                            constexpr float ANCHO_REAL_MAX = 0.25f;
                            const float fracEtapa = (float)(CELDAS - 1) / 3.0f;
                            float anchoMax = ANCHO_REAL_MIN
                                           + (ANCHO_REAL_MAX - ANCHO_REAL_MIN)
                                           * fracEtapa;

                            // Y no mas ancha que un cuarto de lo que mide:
                            // el ratio real de la penca es 4:1 a 13:1, asi que
                            // 4:1 es el limite rechoncho.
                            const float ANCHO_MAX_RATIO = recorrido * 0.25f;
                            if (anchoMax > ANCHO_MAX_RATIO) anchoMax = ANCHO_MAX_RATIO;

                            // Suelo duro: por debajo de 2.4 px (los 15 cm
                            // reales) la hoja se pierde contra el fondo. Es lo
                            // que hacia desaparecer los retoños.
                            constexpr float ANCHO_MINIMO = 2.4f / 16.0f;
                            if (anchoMax < ANCHO_MINIMO) anchoMax = ANCHO_MINIMO;

                            // ⚠️ LAS DE DENTRO, ALGO MAS ESTRECHAS.
                            //
                            // Una hoja interior es CORTA, y una hoja corta
                            // tapa mucho angulo aunque sea estrecha: esta
                            // cerca del centro, donde el circulo es pequeño.
                            // Sin afinarlas, la roseta se cierra en un bulto.
                            //
                            // Pero MUCHO menos que antes (0.80 en vez de
                            // 0.55): afinarlas tanto era parte de por que el
                            // cogollo se veia como un manojo de hilos.
                            anchoMax *= 0.80f + 0.20f * t;

                            // --- GROSOR: CARNOSA, NO PLANA ---
                            // Un tercio del ancho: es lo que da el canal en V
                            // sin que la hoja se lea como un tronco.
                            //
                            // ⭐ Y ENGORDA CON LA EDAD. Es la parte de
                            // "que el ancho y el grosor se multipliquen" que
                            // SI se puede cumplir: a lo ancho la roseta topa
                            // en su celda, pero cada hoja puede ser mas
                            // carnosa sin invadir a nadie.
                            //
                            // ⚠️ CON TOPE. Si el grosor pasa de la mitad del
                            // ancho, la hoja deja de leerse como hoja y pasa
                            // a verse como un PALO -- que es volver al
                            // problema de los cubos por otra puerta.
                            //
                            // Con engrosado 1.75 la cuenta daba 0.595 del
                            // ancho: por encima del limite. Se topa en 0.45,
                            // que es carnoso de verdad pero todavia plano.
                            const float gordo = M::engrosado(etapa);
                            float grosor = anchoMax * 0.34f * gordo;
                            const float TOPE_GROSOR = anchoMax * 0.45f;
                            if (grosor > TOPE_GROSOR) grosor = TOPE_GROSOR;

                            // ⚠️ SUELO DURO: 1.5 px DE CANTO COMO MINIMO.
                            //
                            // El modelo anterior daba grosores de 0.22 a 1.08
                            // px. Una hoja de menos de un pixel de canto NO
                            // SE VE de perfil: desaparece al girar la camara,
                            // y eso es exactamente lo que se veia en los
                            // retoños -- "solo desaparecen su textura".
                            //
                            // Un agave es una planta SUCULENTA: sus hojas son
                            // gruesas y carnosas, no laminas. El minimo tiene
                            // que garantizar que siempre haya canto visible.
                            // ⚠️ EL ORDEN IMPORTA: primero el tope relativo,
                            // DESPUES el suelo absoluto.
                            //
                            // Al reves, el tope volvia a bajar el canto por
                            // debajo del minimo en las hojas mas estrechas
                            // (el brote se quedaba en 0.96 px) y volvia a
                            // desaparecer de perfil, que es justo lo que este
                            // minimo existe para impedir.
                            //
                            // Con este orden el suelo SIEMPRE gana: mas vale
                            // una hoja un pelo gorda que una invisible.
                            if (grosor > anchoMax * 0.5f) grosor = anchoMax * 0.5f;
                            constexpr float GROSOR_MINIMO = 1.5f / 16.0f;
                            if (grosor < GROSOR_MINIMO) grosor = GROSOR_MINIMO;

                            // ================================================
                            // ⚠️ EL ACOTADO AL VOXEL, POR CONSTRUCCION
                            // ================================================
                            // "El maguey ocupa UNA SOLA CELDA" es la regla
                            // firme, y no basta con topar RADIO y ALTO: esos
                            // topan la LINEA CENTRAL de la hoja, pero encima
                            // se suman el medio ancho (la hoja asoma de lado)
                            // y la variacion por planta (var, hasta 1.13).
                            //
                            // Medido: con solo los topes de antes, una penca
                            // de un adulto llegaba a 0.65 desde el centro
                            // (limite 0.5) y la cima a 1.17 (limite 1.0). O
                            // sea, se metia en la celda del vecino -- que es
                            // justo el "bloque raro al lado del maguey" que
                            // se lleva persiguiendo varias iteraciones.
                            //
                            // Aqui se le da la vuelta: en vez de confiar en
                            // que los numeros salgan, se calcula lo que la
                            // hoja NECESITA y se recorta a lo que HAY. Asi la
                            // garantia no depende de acertar constantes.
                            {
                                // Margen para no rozar la cara del bloque.
                                constexpr float BORDE = 0.02f;

                                // ⭐ A LO ANCHO: HASTA EL RADIO REAL DE LA
                                // ROSETA, que puede pasar de la celda.
                                //
                                // Antes el tope era 0.5 -- media celda -- y
                                // eso es lo que aplastaba la planta contra su
                                // columna. La descripcion pide un diametro
                                // igual al alto, o sea 1.5-3 bloques, que no
                                // cabe en una celda por definicion.
                                //
                                // Asomar es correcto y no rompe nada: el
                                // recorte del dibujado es por CHUNK (16
                                // bloques), no por celda. Lo unico que tiene
                                // que quedarse dentro es la COLISION, y esa
                                // la da la piña, no las hojas -- se atraviesan
                                // como la hierba alta.
                                // ⭐⭐ LA PENCA SE ADAPTA AL TAMAÑO, NO SE
                                // TRUNCA.
                                //
                                // ⚠️ AQUI FALTABAN PENCAS EN LAS MATAS
                                // GRANDES. Medido, con el recorte anterior:
                                //
                                //   ADULTO ......  3 de 16 pencas recortadas
                                //   MADURO ...... 13 de 21
                                //   PRODUCTOR ... 16 de 26   (el 62%)
                                //
                                // El motivo: `dispoR` se mide contra
                                // radioMaximoReal() (1.40), que es el tope de
                                // la planta MAS GRANDE. Pero en un MADURO
                                // RADIO ya vale 1.40, asi que r0 (0.476) y el
                                // medio ancho se comen el presupuesto y solo
                                // quedan 0.78 de los 1.40 que la hoja pide.
                                //
                                // Y como el recorte era un TOPE DURO
                                // (largo = dispoR), todas las pencas de fuera
                                // se quedaban clavadas en el MISMO alcance
                                // (~1.26): la roseta perdia su abanico
                                // exterior y se veia truncada, con las hojas
                                // largas cortadas de golpe a media longitud.
                                //
                                // LA REGLA NUEVA: si la penca no cabe, se
                                // ESCALA ENTERA -- largo Y alto en la misma
                                // proporcion -- en vez de cortarle el largo.
                                // Asi conserva su forma y su direccion, la
                                // roseta mantiene el abanico completo, y
                                // ninguna hoja desaparece ni se queda a medias.
                                //
                                // Es la diferencia entre "recortar la hoja" y
                                // "dibujar la hoja mas pequeña": lo segundo es
                                // lo que hace una planta de verdad cuando
                                // crece en un sitio justo.
                                // ⚠️ LA PENCA NACE EN r0 Y LLEGA A r0+largo.
                                //
                                // Lo que tiene que caber en el tope es esa
                                // SUMA, no `largo` a secas. Comparar solo el
                                // largo contra un presupuesto al que ya se le
                                // habia restado r0 descontaba el arranque dos
                                // veces, y dejaba el limite mas corto de lo
                                // que la planta da de si.
                                //
                                // ⭐⭐ Y EL TOPE CRECE CON LA MATA.
                                //
                                // Medido, el alcance que PIDE la penca de
                                // fuera de cada etapa:
                                //
                                //   BROTE 0.37 | JOVEN 0.87 | ADULTO 1.41
                                //   MADURO 1.88 | PRODUCTOR 1.88
                                //
                                // ...contra un tope FIJO de 1.40. O sea que a
                                // partir del ADULTO la planta se define mas
                                // grande que su propio limite, y de ahi que
                                // faltaran pencas justo en las matas grandes
                                // (16 de 26 en un PRODUCTOR) y en ninguna
                                // pequeña.
                                //
                                // El tope sale ahora del RADIO de ESTA planta,
                                // que es de donde sale su geometria, mas el
                                // arranque en la piña. Asi cada etapa tiene el
                                // sitio que su propio modelo necesita y la
                                // roseta sale COMPLETA en todos los tamaños.
                                //
                                // Se conserva radioMaximoReal() como techo
                                // duro de seguridad: es lo que impide que una
                                // hoja cruce el borde del CHUNK, donde el
                                // recorte del dibujado si corta.
                                const float alcancePide = r0 + RADIO;
                                const float techoDuro   = M::radioMaximoReal();
                                const float alcanceMax  =
                                    ((alcancePide < techoDuro) ? alcancePide
                                                               : techoDuro)
                                    - BORDE - anchoMax * 0.5f;
                                const float dispoR = alcanceMax - r0;
                                if (largo > dispoR && largo > 0.0001f) {
                                    // Factor <1 que hace que la penca quepa.
                                    const float k = (dispoR > 0.0f)
                                                  ? (dispoR / largo) : 0.0f;
                                    largo *= k;
                                    // El alto sigue al largo: la penca se
                                    // encoge, no se aplasta. Sin esto la hoja
                                    // se quedaria igual de alta pero mas
                                    // corta, o sea MAS VERTICAL que sus
                                    // vecinas -- se romperia el abanico.
                                    alto  *= k;
                                    // Y la caida, que se mide sobre el alto.
                                    caida *= k;
                                }

                                // A lo ALTO: hasta el techo de la PLANTA, que
                                // son sus celdas. Una mata de cuatro celdas
                                // puede levantar cuatro bloques; lo que no
                                // puede es pasarse de ahi.
                                const float techo = (float)CELDAS - BORDE;
                                const float dispoY = techo - y0 - grosor;
                                if (alto > dispoY) alto = dispoY > 0.0f
                                                        ? dispoY : 0.0f;
                            }

                            // Torsion: cada hoja gira un poco sobre su eje.
                            const float torsion = ((float)((d>>16) % 21u) - 10.0f)
                                                * 0.022f;


                            // Las de fuera, mas oscuras: profundidad sin luz
                            // por pixel.
                            float br = 1.0f - 0.18f * t;

                            // ⭐ REALISMO: EL TONO NO ES PLANO.
                            //
                            // Un agave no es de un solo verde. El cogollo
                            // nuevo sale claro, las hojas expuestas se
                            // decoloran con el sol y las viejas tiran a
                            // pajizo. Ademas cada hoja lleva una capa cerosa
                            // que le da un velo azulado y desigual.
                            //
                            // Con un tono unico la mata se ve de plastico:
                            // es lo que mas delata a una planta hecha por
                            // ordenador. Basta con romper la uniformidad.
                            br *= 0.90f + (float)((d >> 12) % 21u) * 0.01f;
                            // Las viejas, mas apagadas y resecas.
                            if (vieja) br *= 0.82f;
                            // Las nuevas del centro, un punto mas claras.
                            if (t < 0.25f) br *= 1.06f;

                            pencaCurva(texHoja, dx, dz,
                                       largo, alto, caida,
                                       anchoMax, grosor, torsion,
                                       y0, r0, br);

                            // ---- LA PUA ----
                            //
                            // Espina dura rematando la penca, siguiendo su
                            // direccion. Solo la llevan las que le quedan a la
                            // planta: nPunt sale del ESTADO, asi que
                            // arrancarlas se ve.
                            // ⭐⭐ AQUI ESTABAN LAS "ESPINAS VOLANDO ARRIBA".
                            //
                            // Era `p < nPunt`: las espinas iban a las
                            // PRIMERAS pencas. Y las primeras son las
                            // INTERIORES, que son las que mas suben -- en un
                            // maduro rematan a 2.95-3.57 de altura, todas
                            // amontonadas en la punta de la planta.
                            //
                            // Como esas hojas ademas eran hilos de 1 px que
                            // apenas se veian, el resultado en pantalla era
                            // justo lo descrito: un puñado de espinas sueltas
                            // flotando arriba, sin planta visible que las
                            // sujete.
                            //
                            // En un agave real TODA hoja acaba en pua. Lo que
                            // cuenta nPunt es cuantas le QUEDAN sin arrancar,
                            // asi que se reparten por la roseta entera en vez
                            // de amontonarse en las de dentro: se quitan
                            // empezando por fuera, que son las que el jugador
                            // alcanza.
                            bool llevaPua = false;
                            if (nPunt > 0) {
                                const int tope = M::puntasDeEtapa(etapa);
                                if (tope <= 0 || nPunt >= (uint16_t)tope) {
                                    // Intacta: todas las hojas con su pua.
                                    llevaPua = true;
                                } else {
                                    // Le arrancaron algunas. Se pierden las de
                                    // FUERA (las que se alcanzan de pie), y
                                    // las de dentro conservan la suya.
                                    const float frac = (float)nPunt / (float)tope;
                                    llevaPua = (t <= frac);
                                }
                            }
                            if (llevaPua) {
                                // El pico de la hoja, con la misma curva que
                                // usa pencaCurva en s = 1.
                                //
                                // DESP_Y lleva dentro el segmento Y la posada
                                // sobre el nivel de abajo: sin el, la espina
                                // se quedaria flotando donde estaba la hoja
                                // antes de bajarla.
                                const float ex = CEN + dx * (r0 + largo);
                                const float ey = y0 + alto - caida + DESP_Y;
                                const float ez = CEN + dz * (r0 + largo);
                                const float alt = (0.045f + 0.05f * esc) * var;

                                // Sigue la tangente de la hoja: hacia fuera y
                                // un poco hacia abajo si la hoja se vencia.
                                const float ty = alt * (0.55f - t * 0.65f);
                                pua(texPua,
                                    ex, ey, ez,
                                    ex + dx * alt * 0.85f,
                                    ey + ty,
                                    ez + dz * alt * 0.85f,
                                    grosor * 0.55f, 1.0f);

                                // ---- LOS DIENTES DEL BORDE ----
                                //
                                // ⭐ LO QUE MAS DELATA A UN AGAVE DE CERCA.
                                //
                                // El borde de la penca no es liso: lleva una
                                // fila de dientes ganchudos, y es de las
                                // primeras cosas que se reconocen al mirar la
                                // planta. Sin ellos la hoja parece una hoja
                                // cualquiera, no un maguey.
                                //
                                // Van solo en las plantas HECHAS (adulto para
                                // arriba) y en las hojas de fuera: en un
                                // brote no se aprecian, y ponerlos en todas
                                // multiplicaria los triangulos sin que se
                                // noten.
                                if (etapa >= M::ADULTO && t > 0.35f) {
                                    // Perpendicular a la hoja: por ahi salen.
                                    const float mx = -dz, mz = dx;
                                    // Dos o tres dientes por borde, segun el
                                    // tamaño de la planta.
                                    const int nD = (etapa >= M::MADURO) ? 3 : 2;

                                    for (int k = 0; k < nD; ++k) {
                                        // Repartidos por la mitad exterior de
                                        // la hoja, que es donde estan de
                                        // verdad (cerca de la base no hay).
                                        const float s = 0.45f + 0.42f
                                                      * ((float)(k + 1)
                                                       / (float)(nD + 1));
                                        // Punto de la hoja en ese avance,
                                        // siguiendo la misma curva.
                                        const float rr = r0 + largo * s;
                                        const float yy = y0 + alto
                                                       * sinf(s * 1.5707963f)
                                                       - caida * s * s * s
                                                       + DESP_Y;
                                        // Medio ancho de la hoja ahi.
                                        const float ww = anchoMax * 0.5f
                                            * powf(sinf(s * 3.14159265f), 0.62f);
                                        const float dl = grosor * 0.42f;

                                        for (int lado = -1; lado <= 1; lado += 2) {
                                            const float bx = CEN + dx * rr
                                                           + mx * ww * (float)lado;
                                            const float bz = CEN + dz * rr
                                                           + mz * ww * (float)lado;
                                            // El diente apunta hacia fuera y
                                            // hacia la punta: es GANCHUDO,
                                            // como el de verdad.
                                            pua(texPua, bx, yy, bz,
                                                bx + mx * dl * 2.2f * (float)lado
                                                   + dx * dl * 1.1f,
                                                yy + dl * 0.5f,
                                                bz + mz * dl * 2.2f * (float)lado
                                                   + dz * dl * 1.1f,
                                                dl * 0.55f, 0.95f);
                                        }
                                    }
                                }
                            }
                        }

                        // ---- EL CAJETE Y EL AGUAMIEL ----
                        //
                        // Capar es cortarle el cogollo: queda un cuenco
                        // abierto EN LA PIÑA, que es donde se acumulan los
                        // azucares. El jugo se junta ahi.
                        // ⭐ SOLO EN LA CELDA DE ABAJO. El cajete se abre en la
                        // piña, que esta a ras de suelo: es donde se junta el
                        // jugo y donde el jugador mete el tazon.
                        if (capado && SEG == 0) {
                            const GLuint texCaj = texSegura(BLOCK_MAGUEY_HUECO, 0);

                            const float cR  = M::radioCajete(esc);
                            const float cP  = 0.035f;
                            // Sobre la altura de SU celda, no la de la planta
                            // entera: el cuenco esta abajo del todo. Y baja
                            // con la planta si esta posada sobre un nivel.
                            // + ELEVADO como la piña: el cajete se abre EN
                            // ella, asi que tiene que subir con ella o el
                            // cuenco quedaria hundido dentro del cuerpo.
                            const float cy0 = M::altoHoja(esc) * 0.20f - POSADA + ELEVADO;
                            const float cH  = M::hondoCajete(esc);

                            caja(texCaj, CEN-cR, cy0, CEN-cR,
                                         CEN+cR, cy0+cP, CEN+cR, 0.92f);
                            caja(texCaj, CEN-cR, cy0, CEN-cR,
                                         CEN-cR+cP, cy0+cH, CEN+cR, 0.86f);
                            caja(texCaj, CEN+cR-cP, cy0, CEN-cR,
                                         CEN+cR, cy0+cH, CEN+cR, 0.86f);
                            caja(texCaj, CEN-cR+cP, cy0, CEN-cR,
                                         CEN+cR-cP, cy0+cH, CEN-cR+cP, 0.86f);
                            caja(texCaj, CEN-cR+cP, cy0, CEN+cR-cP,
                                         CEN+cR-cP, cy0+cH, CEN+cR, 0.86f);

                            if (jugo > 0) {
                                const GLuint texJug = texSegura(BLOCK_AGUAMIEL, 0);
                                const float frac = (float)jugo / 15.0f;
                                const float jy0 = cy0 + cP;
                                const float jy1 = jy0 + (cH - cP)
                                                * (0.15f + 0.80f * frac);
                                caja(texJug, CEN-cR+cP, jy0, CEN-cR+cP,
                                             CEN+cR-cP, jy1, CEN+cR-cP, 1.0f);
                            }
                        }

                        continue;   // no emitir las caras del cubo
                    }

                    // ================================================
                    // ⭐ LAS PIEZAS DE LA MESA DE REFINERIA
                    // ================================================
                    // Una pieza es una lista de cajas (Formas.h) pintadas con
                    // la textura de su material. Cada cara lleva el trozo de
                    // textura que le toca, asi el dibujo no se estira: una
                    // pared de tablones se ve como un corte del tablon.
                    if (Formas::esPieza(block)) {
                        const BlockType mat = Formas::materialBloque(block);
                        GLuint texCara[6];
                        // arriba, abajo y los cuatro lados (las caras 2..5 del
                        // material: en casi todos son la misma).
                        static const int CARA_MAT[6] = { 0, 1, 4, 5, 3, 2 };
                        for (int k = 0; k < 6; ++k) texCara[k] = texSegura(mat, CARA_MAT[k]);
                        auto tope1 = [](float v) { return v > 1.0f ? 1.0f : v; };
                        // ⭐ LAS PIEZAS COPIAN LA LUZ DE LOS BLOQUES ENTEROS DE ALREDEDOR.
                        //
                        // PEDIDO (1): "haz que los bloques modificados por el
                        // martillo la luz no los vuelva oscuros nunca y su luz
                        // se mantenga normal". PEDIDO (2): "haz que los bloques
                        // modificados copien la luz alrededor de los bloques
                        // completos".
                        //
                        // Un bloque entero ilumina cada cara con la luz de la
                        // casilla que tiene DELANTE de esa cara. La pieza hace
                        // ahora exactamente lo mismo, cara a cara, asi que una
                        // escalera o una losa se ve con la misma luz que los
                        // bloques enteros que tiene pegados: clara donde ellos
                        // estan claros y en penumbra donde ellos lo estan.
                        //
                        // Lo unico propio: una cara que da a un bloque macizo
                        // (el techo que tiene encima, la pared de al lado) no
                        // tiene luz delante --en un bloque entero esa cara ni
                        // se dibuja--, pero en una pieza si se ve, porque la
                        // pieza no llena su casilla. Esa cara toma la del lado
                        // mas iluminado de los seis. Por eso ya no se quedan
                        // negras, y sin el brillo fijo de antes (0,72), que las
                        // hacia relucir de noche y en las cuevas.
                        float luzCara[6];
                        {
                            // En el orden de las caras de abajo: arriba, abajo, +X, -X, +Z, -Z.
                            static const int DL[6][3] = { { 0, 1, 0 }, { 0, -1, 0 }, { 1, 0, 0 },
                                                          { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                            bool tapada[6];
                            float mejor = 0.0f;
                            for (int k = 0; k < 6; ++k) {
                                const BlockType vec = getNeighborBlockCached(x, y, z, DL[k][0], DL[k][1], DL[k][2]);
                                // Macizo de verdad: llena su casilla y no deja pasar luz.
                                tapada[k] = isBlockSolid(vec) && !isCrossSprite(vec) && !esNivelParcial(vec) &&
                                            !Formas::esPieza(vec) && !Compuesto::esCompuesto(vec) &&
                                            !esCeldaDeCapas(vec);
                                luzCara[k] = faceLightFactor(x, y, z, DL[k][0], DL[k][1], DL[k][2]);
                                if (!tapada[k] && luzCara[k] > mejor) mejor = luzCara[k];
                            }
                            // Encerrada por los seis lados: la mejor que haya, sea la que sea.
                            if (mejor <= 0.0f)
                                for (int k = 0; k < 6; ++k) if (luzCara[k] > mejor) mejor = luzCara[k];
                            for (int k = 0; k < 6; ++k) if (tapada[k]) luzCara[k] = mejor;
                        }
                        // La sombra de cada cara, como en cualquier bloque.
                        static const float SOMBRA[6] = { 1.0f, 0.55f, 0.80f, 0.80f, 0.90f, 0.70f };
                        float cajas[8][6];
                        // Con las vecinas: una escalera que hace esquina con otra
                        // se dibuja con su esquina (ver Formas::unionDeEscalera).
                        const int nCajas = Formas::cajasDePiezaEnMundo(block,
                            [&](int dx, int dy, int dz) { return getNeighborBlockCached(x, y, z, dx, dy, dz); }, cajas);
                        // En diagonal, cada vertice se gira 45 grados sobre el
                        // centro de la casilla.
                        const bool enDiagonal = Formas::diagonalDe(block);
                        for (int q = 0; q < nCajas; ++q) {
                            const float x0 = cajas[q][0], y0 = cajas[q][1], z0 = cajas[q][2];
                            const float x1 = cajas[q][3], y1 = cajas[q][4], z1 = cajas[q][5];
                            const float P[6][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}}, // arriba
                              {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}, // abajo
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}}, // +X
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}, // -X
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}, // +Z
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}}, // -Z
                            };
                            const float T[6][4][2] = {
                              {{x0,z0},{x0,z1},{x1,z1},{x1,z0}},
                              {{x0,z0},{x1,z0},{x1,z1},{x0,z1}},
                              {{z0,1-y0},{z0,1-y1},{z1,1-y1},{z1,1-y0}},
                              {{z0,1-y0},{z1,1-y0},{z1,1-y1},{z0,1-y1}},
                              {{x0,1-y0},{x1,1-y0},{x1,1-y1},{x0,1-y1}},
                              {{x0,1-y0},{x0,1-y1},{x1,1-y1},{x1,1-y0}},
                            };
                            for (int cara = 0; cara < 6; ++cara) {
                                auto& V = verticesByTexture[texCara[cara]];
                                auto& C = colorsByTexture[texCara[cara]];
                                auto& U = uvsByTexture[texCara[cara]];
                                const float s = SOMBRA[cara];
                                // La luz de ESTA cara (la de la casilla que tiene delante).
                                const float R = tope1(luzCara[cara] * lightColorR);
                                const float G = tope1(luzCara[cara] * lightColorG);
                                const float B = tope1(luzCara[cara] * lightColorB);
                                for (int i = 0; i < 4; ++i) {
                                    float px = P[cara][i][0], pz = P[cara][i][2];
                                    if (enDiagonal) Formas::puntoEnDiagonal(px, pz);
                                    V.push_back(wx + px);
                                    V.push_back(wy + P[cara][i][1]);
                                    V.push_back(wz + pz);
                                    C.push_back(R * s); C.push_back(G * s);
                                    C.push_back(B * s); C.push_back(1.0f);
                                    // Arriba y abajo, la textura gira con la pieza.
                                    float tu = T[cara][i][0], tv = T[cara][i][1];
                                    if (cara < 2) Formas::uvGirada(Formas::giroDePieza(block), tu, tv);
                                    U.push_back(tu);
                                    U.push_back(tv);
                                }
                            }
                        }
                        continue;   // no emitir las caras del cubo
                    }

                    // ================================================
                    // EL AGAVE TEQUILANA AZUL: TRES SILUETAS
                    // ================================================
                    // La misma planta se dibuja de tres formas distintas
                    // segun su FASE, que es lo que pide la descripcion:
                    //
                    //   ROSETA  corona de pencas rigidas y erectas, azul
                    //           plateado mate, borde aserrado y espina
                    //           terminal. Mas ANCHA que alta (3 m x 2 m).
                    //
                    //   PIÑA    al jimarla queda el tallo central: una bola
                    //           fibrosa blanca y verde claro, con las
                    //           cicatrices de las pencas cortadas.
                    //
                    //   QUIOTE  si no se cosecha, levanta un eje vertical de
                    //           hasta 5 m que se abre arriba en candelabro
                    //           con racimos de flores amarillas.
                    //
                    // ⚠️ LA DIFERENCIA DE SILUETA CON EL PULQUERO ES LO QUE
                    // HAY QUE VER DE LEJOS. El maguey pulquero arquea sus
                    // pencas (sube y se vence); este las lleva RIGIDAS, casi
                    // rectas, como espadas. Por eso su `caida` es una
                    // decima parte de la del pulquero, y no un valor
                    // parecido: si se acercan, las dos especies se
                    // confunden y el trabajo de modelarlas aparte se pierde.
                    //
                    // ⭐ Y EL MAGUEY ESPADIN, CON ESTA MISMA RAMA. Es la misma
                    // roseta de hojas rigidas (el tequilana es una variedad
                    // suya) y su estado tiene los mismos campos, asi que no se
                    // repite la geometria: cambian el alto, el ancho y las
                    // texturas (ver Compuesto::MagueyEspadin).
                    //
                    // ⭐ Y EL ALBOMARGINATA Y EL SALMIANA. Ya no se pregunta
                    // "eres el espadin": cada especie trae su FORMA de la tabla
                    // (Compuesto::AgaveRigido::formaDe) y la rama es la misma.
                    if (Compuesto::esCompuesto(block) &&
                        Compuesto::AgaveRigido::esRigido(Compuesto::familiaDe(block))) {
                        namespace A = Compuesto::AgaveAzul;
                        const Compuesto::Familia ESPECIE = Compuesto::familiaDe(block);
                        const Compuesto::AgaveRigido::Forma FORMA = Compuesto::AgaveRigido::formaDe(ESPECIE);

                        const uint16_t fase  = A::faseDe(block);
                        const uint16_t etapa = A::etapaDe(block);
                        const uint16_t giro  = A::giroDe(block);
                        const int      SEG   = (int)A::segmentoDe(block);

                        // ====================================================
                        // ⭐ LA PLANTA ENTERA SE DIBUJA DESDE SU CELDA BASE
                        // ====================================================
                        // BUG QUE ESTO CORRIGE: la roseta salia agujereada, con
                        // trozos de penca que faltaban en pleno aire.
                        //
                        // LA CAUSA. Antes cada celda de la planta dibujaba solo
                        // "su" franja vertical, descartando los quads que se
                        // salian de ella (hi < -0.02 || lo > 1.02). Eso funciona
                        // para una columna -- el tallo del quiote -- pero NO
                        // para una roseta: sus pencas salen hacia arriba Y hacia
                        // afuera, asi que cruzan la frontera entre celdas EN
                        // DIAGONAL. Un quad que la atraviesa se sale por arriba
                        // en la celda de abajo y por abajo en la de arriba, o
                        // sea que las DOS lo descartaban y no lo dibujaba nadie.
                        // De ahi los huecos, y de ahi que aparecieran justo a la
                        // altura del salto de celda.
                        //
                        // EL ARREGLO. Lo mismo que ya hace el maguey pulquero,
                        // que no tiene este problema: la geometria se emite
                        // COMPLETA desde la celda de abajo y las de arriba no
                        // dibujan nada. Un quad no se parte nunca, asi que no
                        // hay frontera donde perderse.
                        //
                        // Se puede hacer porque la planta cabe de sobra en el
                        // alcance del mesher: 2 celdas de roseta y hasta 5 de
                        // quiote, todas dentro del mismo chunk (el radio esta
                        // topado a 1.45 justo para eso).
                        //
                        // ⚠️ Las celdas altas SIGUEN existiendo en el mundo: son
                        // las que dan la colision y las que ocupan el espacio.
                        // Lo unico que cambia es quien las pinta.
                        if (SEG != 0) continue;

                        // Celdas que ocupa SOLO la roseta. El quiote se
                        // cuenta aparte porque sale por encima de ella.
                        const int CELDAS = A::celdasDeEtapa(etapa);

                        // ⭐ ALTO Y ANCHO NO SALEN DEL MISMO NUMERO.
                        //
                        // En el maguey pulquero si (es tan ancho como alto).
                        // Aqui NO: la descripcion dice 2 m de alto por 3 m de
                        // ancho, o sea 1:1.5. El radio se saca del alto con
                        // ese factor, dentro de radioDeEtapa().
                        const float ALTO  = Compuesto::AgaveRigido::alturaReal(ESPECIE, etapa);
                        const float RADIO = ESPECIE == Compuesto::FAM_AGAVE_AZUL
                            ? A::radioDeEtapa(etapa)
                            : Compuesto::AgaveRigido::radioDeEtapa(ESPECIE, etapa);

                        // Se posa sobre el suelo real, igual que el maguey:
                        // si debajo hay un nivel parcial, la planta baja lo
                        // que le falta a esa capa para ser bloque entero.
                        float POSADA = 0.0f;
                        {
                            const BlockType abajo =
                                getNeighborBlockCached(x, y, z, 0, -1, 0);
                            if (abajo != BLOCK_AIR) {
                                const float h = alturaDe(abajo);
                                if (h > 0.0f && h < 1.0f) POSADA = 1.0f - h;
                            }
                        }
                        constexpr float ELEVADO = 1.5f / 16.0f;
                        // Ya no resta SEG: aqui SEG siempre es 0 porque solo la
                        // celda base llega a dibujar (ver el `continue` de
                        // arriba). Se deja la expresion completa para que siga
                        // siendo correcta si algun dia se reparte otra vez.
                        // ⭐ EL TRONCO (karwinskii, madrecuixe, cuishe, cirial): la
                        // roseta no nace del suelo, va subida en su tallo. Todo lo
                        // que dibuja la roseta sale desplazado esa altura.
                        const float TRONCO = Compuesto::AgaveRigido::troncoDeEtapa(ESPECIE, etapa);
                        const float DESP_Y = -(float)SEG - POSADA + ELEVADO + TRONCO;

                        const float lzm = faceLightFactor(x, y, z, 0, 1, 0);
                        auto tope1 = [](float v) { return v > 1.0f ? 1.0f : v; };

                        // ⭐ NINGUNA PIEZA DESAPARECE POR FALTA DE TEXTURA.
                        //
                        // `quad` y `revolucion` empiezan con `if (tex == 0)
                        // return`, asi que una textura que no cargue no deja un
                        // cuadro raro: deja un AGUJERO, que es el sintoma que
                        // se estaba persiguiendo y el mas dificil de atribuir
                        // (no hay nada que mirar para saber que falta).
                        //
                        // La penca es la unica pieza imprescindible: si ella
                        // falla, `texSegura` ya devuelve la textura de reserva
                        // del gestor y ademas marca el chunk para reintento.
                        // Las demas se apoyan en ella antes que no dibujarse:
                        // un quiote con el azul de la hoja es tolerable; un
                        // quiote invisible es el bug.
                        const GLuint texPenca  = texSegura(FORMA.penca, 0);
                        auto oPenca = [&](GLuint t) { return t != 0 ? t : texPenca; };
                        const GLuint texPunta  = oPenca(texSegura(FORMA.punta, 0));
                        const GLuint texPina   = oPenca(texSegura(BLOCK_AGAVE_AZUL_PINA, 0));
                        const GLuint texQuiote = oPenca(texSegura(BLOCK_AGAVE_AZUL_QUIOTE, 0));
                        const GLuint texFlor   = oPenca(texSegura(BLOCK_AGAVE_AZUL_FLOR, 0));

                        const float CEN = 0.5f;

                        // El tallo: una columna del suelo a la base de la roseta
                        // (y un poco dentro de ella, para que no quede un hueco),
                        // con la hoja de la planta oscurecida: son las bases
                        // secas de las pencas viejas.
                        if (TRONCO > 0.02f) {
                            const float rt = FORMA.radioTronco * (0.6f + 0.4f * (float)etapa / 4.0f);
                            const float x0 = CEN - rt, x1 = CEN + rt, z0 = CEN - rt, z1 = CEN + rt;
                            const float y0 = -POSADA, y1 = -POSADA + ELEVADO + TRONCO + 0.12f;
                            const float lt = tope1(lzm);
                            auto& V = verticesByTexture[texPenca];
                            auto& C = colorsByTexture[texPenca];
                            auto& U = uvsByTexture[texPenca];
                            const float P[5][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}}, // arriba
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}}, // +X
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}, // -X
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}, // +Z
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}}, // -Z
                            };
                            static const float SOMBRA[5] = { 0.85f, 0.70f, 0.70f, 0.78f, 0.62f };
                            // La textura, a lo alto: un trozo por cada bloque de tallo.
                            const float T[5][4][2] = {
                              {{0.3f,0.3f},{0.3f,0.7f},{0.7f,0.7f},{0.7f,0.3f}},
                              {{0.2f,y0},{0.2f,y1},{0.8f,y1},{0.8f,y0}},
                              {{0.2f,y0},{0.8f,y0},{0.8f,y1},{0.2f,y1}},
                              {{0.2f,y0},{0.8f,y0},{0.8f,y1},{0.2f,y1}},
                              {{0.2f,y0},{0.2f,y1},{0.8f,y1},{0.8f,y0}},
                            };
                            for (int cara = 0; cara < 5; ++cara)
                                for (int i = 0; i < 4; ++i) {
                                    V.push_back(wx + P[cara][i][0]);
                                    V.push_back(wy + P[cara][i][1]);
                                    V.push_back(wz + P[cara][i][2]);
                                    const float s = SOMBRA[cara] * lt;
                                    C.push_back(tope1(s * lightColorR)); C.push_back(tope1(s * lightColorG));
                                    C.push_back(tope1(s * lightColorB)); C.push_back(1.0f);
                                    U.push_back(T[cara][i][0]);
                                    U.push_back(T[cara][i][1]);
                                }
                        }

                        // Semilla estable: la misma planta se dibuja igual
                        // siempre, y dos vecinas no salen calcadas.
                        unsigned ha = (unsigned)((int)wx * 73856093)
                                    ^ (unsigned)((int)wy * 19349663)
                                    ^ (unsigned)((int)wz * 83492791)
                                    ^ (unsigned)(giro * 2654435761u);
                        ha ^= ha >> 13; ha *= 1274126177u; ha ^= ha >> 16;
                        auto dadoA = [&](unsigned sal) {
                            unsigned v = ha ^ (sal * 2654435761u);
                            v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                            v *= 3266489917u; v ^= v >> 16;
                            return v;
                        };

                        // ---- QUAD SUELTO, en coordenadas de la celda ----
                        // Lo usan las piezas que no son ni penca ni caja: los
                        // dientes del borde y los petalos.
                        auto quad = [&](GLuint tex,
                                        const float PX_[4], const float PY_[4],
                                        const float PZ_[4], float br) {
                            if (tex == 0) return;
                            const float lf = tope1(lzm) * br;
                            const float cr = tope1(lf * lightColorR);
                            const float cg = tope1(lf * lightColorG);
                            const float cb = tope1(lf * lightColorB);
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];
                            const float TU[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                            const float TV[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                            // Por las dos caras: son superficies, no solidos.
                            for (int i = 0; i < 4; ++i) {
                                V.push_back(wx + PX_[i]);
                                V.push_back(wy + PY_[i]);
                                V.push_back(wz + PZ_[i]);
                                C.push_back(cr); C.push_back(cg);
                                C.push_back(cb); C.push_back(1.0f);
                                U.push_back(TU[i]); U.push_back(TV[i]);
                            }
                            for (int i = 3; i >= 0; --i) {
                                V.push_back(wx + PX_[i]);
                                V.push_back(wy + PY_[i]);
                                V.push_back(wz + PZ_[i]);
                                C.push_back(cr * 0.82f); C.push_back(cg * 0.82f);
                                C.push_back(cb * 0.82f); C.push_back(1.0f);
                                U.push_back(TU[i]); U.push_back(TV[i]);
                            }
                        };

                        // ---- CUERPO DE REVOLUCION ----
                        // Una superficie girada alrededor del eje Y, definida
                        // por su perfil: radio(t) y altura(t) con t = 0..1.
                        // Con ella se hacen la piña (media esfera achatada) y
                        // el tallo del quiote (cono muy alargado), que son las
                        // dos formas redondas de esta planta.
                        //
                        // Se hace asi y no con cajas por lo mismo que el
                        // maguey aprendio a la fuerza: una bola hecha de
                        // cubos apilados se ve como cubos apilados, y la piña
                        // es literalmente el centro de la silueta.
                        auto revolucion = [&](GLuint tex, int anillos, int lados,
                                              float y0, float y1,
                                              const std::function<float(float)>& radio,
                                              float br0, float br1) {
                            if (tex == 0) return;
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];

                            for (int k = 0; k < anillos; ++k) {
                                const float t0 = (float)k / (float)anillos;
                                const float t1 = (float)(k + 1) / (float)anillos;
                                const float r0 = radio(t0);
                                const float r1 = radio(t1);
                                const float cy0 = y0 + (y1 - y0) * t0 + DESP_Y;
                                const float cy1 = y0 + (y1 - y0) * t1 + DESP_Y;

                                // Sin recorte: la planta entera se emite desde
                                // la celda base, asi que el quiote sube sus 5
                                // metros de una pieza. Antes cada anillo que
                                // caia fuera de la celda se perdia, y el tallo
                                // salia a trozos.

                                const float br = br0 + (br1 - br0) * t0;
                                const float lf = tope1(lzm) * br;
                                const float cr = tope1(lf * lightColorR);
                                const float cg = tope1(lf * lightColorG);
                                const float cb = tope1(lf * lightColorB);

                                for (int s = 0; s < lados; ++s) {
                                    const float a0 = 6.2831853f * (float)s / (float)lados;
                                    const float a1 = 6.2831853f * (float)(s+1) / (float)lados;
                                    const float c0 = cosf(a0), n0 = sinf(a0);
                                    const float c1 = cosf(a1), n1 = sinf(a1);

                                    const float PX_[4] = {
                                        CEN + c0*r0, CEN + c1*r0,
                                        CEN + c1*r1, CEN + c0*r1 };
                                    const float PY_[4] = { cy0, cy0, cy1, cy1 };
                                    const float PZ_[4] = {
                                        CEN + n0*r0, CEN + n1*r0,
                                        CEN + n1*r1, CEN + n0*r1 };
                                    const float U0 = (float)s / (float)lados;
                                    const float U1 = (float)(s+1) / (float)lados;
                                    const float TU[4] = { U0, U1, U1, U0 };
                                    const float TV[4] = { t0, t0, t1, t1 };

                                    for (int i = 0; i < 4; ++i) {
                                        V.push_back(wx + PX_[i]);
                                        V.push_back(wy + PY_[i]);
                                        V.push_back(wz + PZ_[i]);
                                        C.push_back(cr); C.push_back(cg);
                                        C.push_back(cb); C.push_back(1.0f);
                                        U.push_back(TU[i]); U.push_back(TV[i]);
                                    }
                                }
                            }
                        };

                        // ================================================
                        // SILUETA 1: LA ROSETA
                        // ================================================
                        if (fase == A::ROSETA) {
                            // ---- LA PENCA RIGIDA ----
                            //
                            // Misma tecnica que el pulquero -- superficie
                            // barrida con seccion en V, que es lo que da el
                            // canal central del agave -- pero con el perfil
                            // de ESTA especie:
                            //
                            //   * casi RECTA (caida minima): es rigida.
                            //   * mas ESTRECHA en proporcion a su largo: la
                            //     hoja del tequilana es lanceolada y afilada,
                            //     no ancha como la del pulquero.
                            //   * borde ASERRADO: dientes oscuros a los lados,
                            //     que es la marca de la especie.
                            constexpr int PASOS = 7;
                            constexpr int LADOS = 4;

                            const int NPENCAS = Compuesto::AgaveRigido::hojasDeEtapa(ESPECIE, etapa);
                            const float GRUESO = A::engrosado(etapa) * FORMA.grueso;
                            const float CAIDA  = A::caidaDeEtapa(etapa) + FORMA.caida;
                            const int   NDIENTES = A::dientesDeEtapa(etapa);
                            constexpr float ANG_ORO = 2.39996f;   // 137.5 grados

                            for (int p = 0; p < NPENCAS; ++p) {
                                const unsigned d = dadoA((unsigned)p);

                                const float ang = (float)giro * 0.7853982f
                                                + ANG_ORO * (float)p;
                                const float dirX = cosf(ang), dirZ = sinf(ang);

                                // t = 0 la mas interior (vertical), 1 la mas
                                // exterior (abierta). En esta especie ni
                                // siquiera la de fuera se tumba del todo:
                                // conserva mas de la mitad de su altura.
                                const float t = (float)p / (float)(NPENCAS - 1);

                                const float var  = 0.88f + (float)(d % 24u) * 0.01f;
                                const float var2 = 0.92f + (float)((d>>8) % 16u) * 0.01f;

                                const float r0 = RADIO * A::ARRANQUE;
                                float largo = RADIO * (A::ARRANQUE
                                                     + t * (1.0f - A::ARRANQUE))
                                            * var - r0;
                                if (largo < 0.02f) largo = 0.02f;

                                // ⭐ AQUI ESTA LO ERECTO.
                                //
                                // El reparto va de 0.95 (la interior, casi
                                // vertical) a 0.55 (la exterior). En el
                                // pulquero baja hasta 0.30: sus hojas de
                                // fuera casi se tumban. Las de esta se
                                // quedan claramente levantadas, que es la
                                // silueta de espadas que se busca.
                                float alto = ALTO * (0.95f - t * 0.40f) * var2;

                                // ⭐ ESTRECHA Y AFILADA.
                                //
                                // El ancho es una FRACCION del recorrido, no
                                // un valor suelto: asi la esbeltez esta
                                // garantizada por construccion. 0.30 la deja
                                // claramente mas larga que ancha.
                                const float recorrido = r0 + largo;
                                const float anchoMax = recorrido * 0.30f * GRUESO;
                                const float grosor   = anchoMax * 0.34f;

                                // Torsion minima: es rigida, apenas gira.
                                const float torsion = ((float)((d>>16) % 9u) - 4.0f) * 0.03f;

                                // Perpendicular horizontal: por ahi se ensancha.
                                const float px = -dirZ, pz = dirX;

                                struct Pt { float x, y, z; };
                                Pt anillo[2][LADOS + 1];
                                float uAnt = 0.0f;

                                // Se guardan los bordes para colgar de ellos
                                // los dientes del aserrado.
                                float bordeX[PASOS + 1][2];
                                float bordeY[PASOS + 1][2];
                                float bordeZ[PASOS + 1][2];

                                const float lf = tope1(lzm) * (0.86f + 0.12f * (1.0f - t));
                                const float cr = tope1(lf * lightColorR);
                                const float cg = tope1(lf * lightColorG);
                                const float cb = tope1(lf * lightColorB);

                                auto& V = verticesByTexture[texPenca];
                                auto& C = colorsByTexture[texPenca];
                                auto& U = uvsByTexture[texPenca];

                                for (int paso = 0; paso <= PASOS; ++paso) {
                                    const float s = (float)paso / (float)PASOS;

                                    // LA CURVA. Casi recta: `subida` es s
                                    // elevado a algo mayor que 1 para que
                                    // suba sostenido en vez de aplanarse
                                    // como el pulquero (que usa un seno).
                                    const float subida = powf(s, 0.88f);
                                    const float rad = r0 + largo * s;
                                    const float cy  = alto * subida
                                                    - CAIDA * s * s * s;

                                    // ANCHO LANCEOLADO, con el punto mas
                                    // ancho cerca de la base (0.45) porque
                                    // la hoja se afila desde muy abajo.
                                    float w = anchoMax
                                            * powf(sinf(s * 3.14159265f), 0.55f);
                                    if (s < 0.16f) {
                                        const float k = s / 0.16f;
                                        const float wb = anchoMax * 0.62f;
                                        w = wb + (w - wb) * k;
                                    }
                                    if (paso == PASOS) w = 0.0f;   // PICO

                                    // GROSOR: carnosa abajo, afilada arriba.
                                    const float g = grosor * (1.0f - 0.80f * s * s);

                                    const float tw = torsion * s;
                                    const float ct = cosf(tw), st = sinf(tw);

                                    const float bx = CEN + dirX * rad;
                                    const float bz = CEN + dirZ * rad;

                                    const int cur = paso & 1;
                                    for (int i = 0; i <= LADOS; ++i) {
                                        const float q = (float)i / (float)LADOS
                                                      * 2.0f - 1.0f;
                                        // Canal en V: bordes altos, centro
                                        // hundido. Es el perfil real de la
                                        // hoja de agave.
                                        const float hondo = (q * q - 0.5f) * g;
                                        const float lat = q * w * 0.5f;
                                        const float lx = lat * ct - hondo * st;
                                        const float ly = lat * st + hondo * ct;

                                        anillo[cur][i].x = bx + px * lx;
                                        anillo[cur][i].y = cy + ly + DESP_Y;
                                        anillo[cur][i].z = bz + pz * lx;
                                    }
                                    // Bordes de este paso, para los dientes.
                                    bordeX[paso][0] = anillo[cur][0].x;
                                    bordeY[paso][0] = anillo[cur][0].y;
                                    bordeZ[paso][0] = anillo[cur][0].z;
                                    bordeX[paso][1] = anillo[cur][LADOS].x;
                                    bordeY[paso][1] = anillo[cur][LADOS].y;
                                    bordeZ[paso][1] = anillo[cur][LADOS].z;

                                    if (paso == 0) { uAnt = 0.0f; continue; }

                                    const int ant = (paso - 1) & 1;

                                    // ⭐ LA TEXTURA SIGUE LA HOJA DE PUNTA A
                                    // PUNTA, SIN COMPRIMIRSE.
                                    //
                                    // Antes era powf(s, 0.68f), una curva que
                                    // amontonaba la textura contra el pico: los
                                    // ultimos pasos de la hoja -- los mas
                                    // estrechos -- se llevaban una tajada
                                    // desproporcionada del mapa, asi que el
                                    // patron se veia apelmazado ahi y estirado
                                    // en la base.
                                    //
                                    // Con el reparto lineal, avanzar un tramo de
                                    // hoja avanza el mismo tramo de textura. El
                                    // dibujo va parejo en todo el recorrido, que
                                    // es lo que hace que la penca se lea como
                                    // una superficie continua y no como una
                                    // imagen deformada sobre ella.
                                    const float uAct = s;

                                    for (int i = 0; i < LADOS; ++i) {
                                        const Pt& a = anillo[ant][i];
                                        const Pt& b = anillo[ant][i + 1];
                                        const Pt& c = anillo[cur][i + 1];
                                        const Pt& e2 = anillo[cur][i];

                                        // ⭐ SIN RECORTE POR CELDA.
                                        //
                                        // Aqui estaba el hueco: este `continue`
                                        // tiraba el quad que cruzaba la
                                        // frontera de celda en diagonal, y
                                        // ninguna de las dos celdas lo dibujaba.
                                        // Ahora la planta entera sale de la
                                        // celda base, asi que no hay franja que
                                        // respetar: se emiten todos los quads.

                                        const float u0 = (float)i / (float)LADOS;
                                        const float u1 = (float)(i + 1) / (float)LADOS;

                                        // Relieve del canal sin luz por pixel.
                                        const float mid = fabsf((float)i
                                                        / (float)LADOS - 0.5f);
                                        const float sh = 1.0f - 0.14f * (1.0f - mid * 2.0f);
                                        const float qr = tope1(cr * sh);
                                        const float qg = tope1(cg * sh);
                                        const float qb = tope1(cb * sh);

                                        const float PX_[4] = { a.x, b.x, c.x, e2.x };
                                        const float PY_[4] = { a.y, b.y, c.y, e2.y };
                                        const float PZ_[4] = { a.z, b.z, c.z, e2.z };
                                        const float TU[4]  = { u0, u1, u1, u0 };
                                        const float TV[4]  = { uAnt, uAnt, uAct, uAct };

                                        for (int i2 = 0; i2 < 4; ++i2) {
                                            V.push_back(wx + PX_[i2]);
                                            V.push_back(wy + PY_[i2]);
                                            V.push_back(wz + PZ_[i2]);
                                            C.push_back(qr); C.push_back(qg);
                                            C.push_back(qb); C.push_back(1.0f);
                                            U.push_back(TU[i2]); U.push_back(TV[i2]);
                                        }
                                        for (int i2 = 3; i2 >= 0; --i2) {
                                            V.push_back(wx + PX_[i2]);
                                            V.push_back(wy + PY_[i2]);
                                            V.push_back(wz + PZ_[i2]);
                                            C.push_back(qr * 0.82f);
                                            C.push_back(qg * 0.82f);
                                            C.push_back(qb * 0.82f);
                                            C.push_back(1.0f);
                                            U.push_back(TU[i2]); U.push_back(TV[i2]);
                                        }
                                    }
                                    uAnt = uAct;
                                }

                                // ---- EL BORDE ASERRADO ----
                                //
                                // ⭐ ES LA MARCA DE LA ESPECIE, ASI QUE SE VE.
                                //
                                // La descripcion insiste: "bordes fuertemente
                                // aserrados con espinas oscuras y afiladas".
                                // No se sugiere con la textura -- se emite
                                // geometria, un dientecillo por muesca a cada
                                // lado de la hoja, con la textura OSCURA de
                                // la punta para que contrasten contra el azul
                                // plateado de la penca.
                                //
                                // Se cuelgan de los bordes que se acaban de
                                // guardar, asi que siguen la hoja aunque esta
                                // se curve o se tuerza.
                                for (int di = 0; di < NDIENTES; ++di) {
                                    // Repartidos por el tramo medio de la
                                    // hoja: ni en el arranque (ahi la penca
                                    // esta metida en la piña) ni en el pico
                                    // (ahi manda la espina terminal).
                                    const float sd = 0.22f + 0.62f
                                                   * ((float)di / (float)(NDIENTES - 1));
                                    const int paso = (int)(sd * PASOS);
                                    if (paso < 1 || paso > PASOS - 1) continue;

                                    for (int lado = 0; lado < 2; ++lado) {
                                        const float ex = bordeX[paso][lado];
                                        const float ey = bordeY[paso][lado];
                                        const float ez = bordeZ[paso][lado];

                                        // Sin recorte: la planta entera sale de
                                        // la celda base. Antes este descarte
                                        // dejaba hojas altas SIN dientes, que
                                        // es la mitad del sintoma -- la penca
                                        // se veia lisa justo donde cruzaba de
                                        // celda.

                                        // El diente apunta hacia afuera de la
                                        // hoja y un poco hacia su punta: es
                                        // como crecen de verdad, ganchudos
                                        // hacia el apice.
                                        const float sgn = (lado == 0) ? -1.0f : 1.0f;
                                        const float dl = anchoMax * 0.30f;
                                        const float tipX = ex + px * sgn * dl
                                                         + dirX * dl * 0.55f;
                                        const float tipY = ey + dl * 0.35f;
                                        const float tipZ = ez + pz * sgn * dl
                                                         + dirZ * dl * 0.55f;

                                        // Triangulo (quad degenerado): base
                                        // en el borde, vertice en la espina.
                                        const float bw = anchoMax * 0.16f;
                                        const float PX_[4] = {
                                            ex - dirX * bw, ex + dirX * bw,
                                            tipX,           tipX };
                                        const float PY_[4] = { ey, ey, tipY, tipY };
                                        const float PZ_[4] = {
                                            ez - dirZ * bw, ez + dirZ * bw,
                                            tipZ,           tipZ };
                                        quad(texPunta, PX_, PY_, PZ_, 0.72f);
                                    }
                                }

                                // ---- LA ESPINA TERMINAL ----
                                //
                                // "Terminando en una espina central muy dura
                                // y picuda en la punta". Es lo que remata
                                // CADA hoja, asi que va siempre, no solo en
                                // las plantas grandes.
                                {
                                    const float sTip = 1.0f;
                                    const float radTip = r0 + largo * sTip;
                                    const float yTip = alto * powf(sTip, 0.88f)
                                                     - CAIDA + DESP_Y;
                                    // Sin recorte por celda: antes las pencas
                                    // que remataban por encima del primer
                                    // bloque perdian su espina terminal, y esta
                                    // planta se reconoce justamente por acabar
                                    // TODA hoja en pua.
                                    {
                                        const float bxT = CEN + dirX * radTip;
                                        const float bzT = CEN + dirZ * radTip;
                                        // La espina prolonga la hoja en su
                                        // misma direccion: es su continuacion
                                        // endurecida, no un adorno pegado.
                                        const float len = anchoMax * 0.85f;
                                        const float exT = bxT + dirX * len;
                                        const float eyT = yTip + len * 0.30f;
                                        const float ezT = bzT + dirZ * len;
                                        const float hw = anchoMax * 0.20f;
                                        const float PX_[4] = {
                                            bxT - px * hw, bxT + px * hw, exT, exT };
                                        const float PY_[4] = { yTip, yTip, eyT, eyT };
                                        const float PZ_[4] = {
                                            bzT - pz * hw, bzT + pz * hw, ezT, ezT };
                                        quad(texPunta, PX_, PY_, PZ_, 0.68f);
                                    }
                                }
                            }

                            // ---- EL CORAZON, VISTO POR FUERA ----
                            //
                            // De aqui nacen todas las pencas. Solo en la
                            // celda de abajo: es el cuerpo a ras de suelo.
                            // Sin el, las hojas parecen salir de la nada.
                            if (SEG == 0) {
                                const float pr = RADIO * 0.34f;
                                const float ph = ALTO * 0.20f;
                                // Igual que la piña del pulquero: el cuerpo
                                // arranca por DEBAJO del suelo para que no
                                // quede hueco entre la planta y el terreno.
                                // La cupula esta abierta por abajo, asi que sin
                                // esto se ve por dentro desde un angulo rasante.
                                constexpr float SOTERRADO = 2.5f / 16.0f;
                                revolucion(texPenca, 4, 9,
                                           -POSADA + ELEVADO - SOTERRADO,
                                           ph - POSADA + ELEVADO,
                                           [pr](float t) {
                                               return pr * cosf(t * 1.5707963f);
                                           },
                                           0.78f, 0.92f);
                            }

                            continue;   // no emitir las caras del cubo
                        }

                        // ================================================
                        // SILUETA 2: LA PIÑA (planta jimada)
                        // ================================================
                        // "Este tallo esferico y fibroso se revela con un
                        // aspecto identico al de una piña gigante de color
                        // blanco y verde claro."
                        //
                        // Una bola achatada, mas ancha que alta, con las
                        // cicatrices de las pencas cortadas alrededor.
                        if (fase == A::PINA) {
                            const float pr = A::radioPina(etapa);
                            const float phh = A::altoPina(etapa);

                            // El cuerpo: elipsoide achatado. El perfil usa un
                            // seno completo para que sea redondo por ARRIBA y
                            // por ABAJO -- una bola posada, no una cupula.
                            revolucion(texPina, 6, 10,
                                       -POSADA + ELEVADO,
                                       phh - POSADA + ELEVADO,
                                       [pr](float t) {
                                           return pr * sinf(t * 3.14159265f) * 1.02f
                                                + pr * 0.16f;
                                       },
                                       0.80f, 0.96f);

                            // ---- LAS CICATRICES DE LA JIMA ----
                            //
                            // Lo que hace que se lea como PIÑA y no como una
                            // roca: los tocones de las pencas cortadas,
                            // repartidos en la misma espiral aurea que tenian
                            // las hojas. Es la textura de escamas que da a la
                            // piña su aspecto caracteristico.
                            constexpr float ANG_ORO = 2.39996f;
                            const int NCIC = 18;
                            for (int c = 0; c < NCIC; ++c) {
                                const float ang = (float)giro * 0.7853982f
                                                + ANG_ORO * (float)c;
                                const float dirX = cosf(ang), dirZ = sinf(ang);
                                // Repartidas en altura, siguiendo la curva de
                                // la bola: cada vuelta de espiral sube.
                                const float tv = 0.18f + 0.64f
                                               * ((float)c / (float)(NCIC - 1));
                                const float rr = pr * sinf(tv * 3.14159265f) * 1.02f
                                               + pr * 0.16f;
                                const float cy = phh * tv - POSADA + ELEVADO;
                                // Sin recorte por celda (ver la nota de arriba):
                                // la piña se emite entera desde su celda base.

                                const float bx = CEN + dirX * rr;
                                const float bz = CEN + dirZ * rr;
                                // Tocon: un triangulito que sobresale, como
                                // la base de la penca que se corto.
                                const float len = pr * 0.20f;
                                const float hw  = pr * 0.15f;
                                const float px2 = -dirZ, pz2 = dirX;
                                const float PX_[4] = {
                                    bx - px2 * hw, bx + px2 * hw,
                                    bx + dirX * len, bx + dirX * len };
                                const float PY_[4] = {
                                    cy, cy, cy + len * 0.5f, cy + len * 0.5f };
                                const float PZ_[4] = {
                                    bz - pz2 * hw, bz + pz2 * hw,
                                    bz + dirZ * len, bz + dirZ * len };
                                quad(texPina, PX_, PY_, PZ_, 0.70f);
                            }

                            continue;   // no emitir las caras del cubo
                        }

                        // ================================================
                        // SILUETA 3: EL QUIOTE (floracion final)
                        // ================================================
                        // "Este eje floral crece verticalmente de forma
                        // impresionante hasta alcanzar los 5 metros,
                        // abriendose en la punta como si fuera un candelabro
                        // con racimos de flores amarillas."
                        //
                        // La planta conserva su roseta abajo (el quiote sale
                        // DE ella) y levanta el tallo por encima.
                        if (fase == A::QUIOTE_F) {
                            const int qCeldas = (int)A::quioteDe(block);

                            // --- La roseta sigue ahi, en las celdas de abajo ---
                            // Se dibuja igual que en fase ROSETA pero mas
                            // apagada: la planta esta gastando todo en
                            // florecer y las hojas se van secando.
                            if (SEG < CELDAS) {
                                constexpr int PASOS = 6;
                                constexpr int LADOS = 4;
                                const int NPENCAS = Compuesto::AgaveRigido::hojasDeEtapa(ESPECIE, etapa);
                                const float GRUESO = A::engrosado(etapa) * FORMA.grueso;
                                constexpr float ANG_ORO = 2.39996f;

                                for (int p = 0; p < NPENCAS; ++p) {
                                    const unsigned d = dadoA((unsigned)p);
                                    const float ang = (float)giro * 0.7853982f
                                                    + ANG_ORO * (float)p;
                                    const float dirX = cosf(ang), dirZ = sinf(ang);
                                    const float t = (float)p / (float)(NPENCAS - 1);
                                    const float var = 0.88f + (float)(d % 24u) * 0.01f;

                                    const float r0 = RADIO * A::ARRANQUE;
                                    float largo = RADIO * (A::ARRANQUE
                                                         + t * (1.0f - A::ARRANQUE))
                                                * var - r0;
                                    if (largo < 0.02f) largo = 0.02f;
                                    // Al florecer las hojas se vencen: la
                                    // planta se esta muriendo.
                                    float alto = ALTO * (0.80f - t * 0.45f);

                                    const float recorrido = r0 + largo;
                                    const float anchoMax = recorrido * 0.28f * GRUESO;
                                    const float grosor = anchoMax * 0.32f;
                                    const float px = -dirZ, pz = dirX;

                                    struct Pt { float x, y, z; };
                                    Pt anillo[2][LADOS + 1];
                                    float uAnt = 0.0f;

                                    // Mas apagada: la cera se pierde al secarse.
                                    const float lf = tope1(lzm) * 0.74f;
                                    const float cr = tope1(lf * lightColorR);
                                    const float cg = tope1(lf * lightColorG);
                                    const float cb = tope1(lf * lightColorB);
                                    auto& V = verticesByTexture[texPenca];
                                    auto& C = colorsByTexture[texPenca];
                                    auto& U = uvsByTexture[texPenca];

                                    for (int paso = 0; paso <= PASOS; ++paso) {
                                        const float s = (float)paso / (float)PASOS;
                                        const float rad = r0 + largo * s;
                                        const float cy = alto * powf(s, 0.88f)
                                                       - 0.22f * s * s * s;
                                        float w = anchoMax
                                                * powf(sinf(s * 3.14159265f), 0.55f);
                                        if (paso == PASOS) w = 0.0f;
                                        const float g = grosor * (1.0f - 0.80f * s * s);
                                        const float bx = CEN + dirX * rad;
                                        const float bz = CEN + dirZ * rad;

                                        const int cur = paso & 1;
                                        for (int i = 0; i <= LADOS; ++i) {
                                            const float q = (float)i / (float)LADOS
                                                          * 2.0f - 1.0f;
                                            const float hondo = (q * q - 0.5f) * g;
                                            const float lat = q * w * 0.5f;
                                            anillo[cur][i].x = bx + px * lat;
                                            anillo[cur][i].y = cy + hondo + DESP_Y;
                                            anillo[cur][i].z = bz + pz * lat;
                                        }
                                        if (paso == 0) { uAnt = 0.0f; continue; }

                                        const int ant = (paso - 1) & 1;
                                        // Reparto lineal, igual que en la
                                        // roseta: la textura avanza al ritmo de
                                        // la hoja en vez de amontonarse en la
                                        // punta.
                                        const float uAct = s;
                                        for (int i = 0; i < LADOS; ++i) {
                                            const Pt& a = anillo[ant][i];
                                            const Pt& b = anillo[ant][i + 1];
                                            const Pt& c = anillo[cur][i + 1];
                                            const Pt& e2 = anillo[cur][i];
                                            // Sin recorte por celda: las pencas
                                            // secas de la planta espigada
                                            // tambien cruzaban en diagonal y
                                            // perdian trozos.
                                            const float u0 = (float)i / (float)LADOS;
                                            const float u1 = (float)(i + 1) / (float)LADOS;
                                            const float PX_[4] = { a.x, b.x, c.x, e2.x };
                                            const float PY_[4] = { a.y, b.y, c.y, e2.y };
                                            const float PZ_[4] = { a.z, b.z, c.z, e2.z };
                                            const float TU[4] = { u0, u1, u1, u0 };
                                            const float TV[4] = { uAnt, uAnt, uAct, uAct };
                                            for (int i2 = 0; i2 < 4; ++i2) {
                                                V.push_back(wx + PX_[i2]);
                                                V.push_back(wy + PY_[i2]);
                                                V.push_back(wz + PZ_[i2]);
                                                C.push_back(cr); C.push_back(cg);
                                                C.push_back(cb); C.push_back(1.0f);
                                                U.push_back(TU[i2]); U.push_back(TV[i2]);
                                            }
                                            for (int i2 = 3; i2 >= 0; --i2) {
                                                V.push_back(wx + PX_[i2]);
                                                V.push_back(wy + PY_[i2]);
                                                V.push_back(wz + PZ_[i2]);
                                                C.push_back(cr*0.82f); C.push_back(cg*0.82f);
                                                C.push_back(cb*0.82f); C.push_back(1.0f);
                                                U.push_back(TU[i2]); U.push_back(TV[i2]);
                                            }
                                        }
                                        uAnt = uAct;
                                    }
                                }
                            }

                            // --- EL TALLO ---
                            //
                            // Sube desde el centro de la roseta y atraviesa
                            // todas las celdas del quiote. Cada celda dibuja
                            // el tramo que le toca, igual que las pencas.
                            //
                            // `tGlobal` es la altura dentro del quiote
                            // ENTERO (0 = donde nace, 1 = la punta), y de ahi
                            // sale el grosor: por eso se afila de forma
                            // continua aunque se malle celda a celda.
                            {
                                const float yNace = ALTO * 0.55f;
                                const float alturaQuiote = (float)qCeldas;
                                const int anillos = 3;

                                for (int k = 0; k < anillos; ++k) {
                                    const float f0 = (float)k / (float)anillos;
                                    const float f1 = (float)(k + 1) / (float)anillos;
                                    // Altura absoluta desde la base de la
                                    // planta, luego bajada a esta celda.
                                    const float ya = yNace + alturaQuiote * f0;
                                    const float yb = yNace + alturaQuiote * f1;
                                    const float cy0 = ya + DESP_Y;
                                    const float cy1 = yb + DESP_Y;
                                    // Sin recorte por celda: el candelabro
                                    // remata a 5 m de altura y antes se perdia
                                    // casi entero -- solo sobrevivia el tramo
                                    // que caia justo dentro de una celda.

                                    const float g0 = A::grosorQuiote(f0);
                                    const float g1 = A::grosorQuiote(f1);

                                    const float lf = tope1(lzm) * (0.80f + 0.12f * f0);
                                    const float cr = tope1(lf * lightColorR);
                                    const float cg = tope1(lf * lightColorG);
                                    const float cb = tope1(lf * lightColorB);
                                    auto& V = verticesByTexture[texQuiote];
                                    auto& C = colorsByTexture[texQuiote];
                                    auto& U = uvsByTexture[texQuiote];

                                    constexpr int LADOS_Q = 7;
                                    for (int s = 0; s < LADOS_Q; ++s) {
                                        const float a0 = 6.2831853f * (float)s / (float)LADOS_Q;
                                        const float a1 = 6.2831853f * (float)(s+1) / (float)LADOS_Q;
                                        const float c0 = cosf(a0), n0 = sinf(a0);
                                        const float c1 = cosf(a1), n1 = sinf(a1);
                                        const float PX_[4] = {
                                            CEN + c0*g0, CEN + c1*g0,
                                            CEN + c1*g1, CEN + c0*g1 };
                                        const float PY_[4] = { cy0, cy0, cy1, cy1 };
                                        const float PZ_[4] = {
                                            CEN + n0*g0, CEN + n1*g0,
                                            CEN + n1*g1, CEN + n0*g1 };
                                        const float U0 = (float)s / (float)LADOS_Q;
                                        const float U1 = (float)(s+1) / (float)LADOS_Q;
                                        const float TU[4] = { U0, U1, U1, U0 };
                                        const float TV[4] = { f0, f0, f1, f1 };
                                        for (int i = 0; i < 4; ++i) {
                                            V.push_back(wx + PX_[i]);
                                            V.push_back(wy + PY_[i]);
                                            V.push_back(wz + PZ_[i]);
                                            C.push_back(cr); C.push_back(cg);
                                            C.push_back(cb); C.push_back(1.0f);
                                            U.push_back(TU[i]); U.push_back(TV[i]);
                                        }
                                    }
                                }

                                // --- EL CANDELABRO ---
                                //
                                // "Abriendose en la punta como si fuera un
                                // candelabro con racimos de flores
                                // amarillas". Solo cuando el quiote ya llego
                                // arriba: antes es un tallo desnudo que
                                // todavia esta subiendo.
                                if (A::florecidoDe(block)) {
                                    const float yPunta = yNace + alturaQuiote;
                                    for (int b = 0; b < A::BRAZOS_CANDELABRO; ++b) {
                                        // Los brazos se reparten en espiral y
                                        // bajan segun se alejan: los de abajo
                                        // son mas largos, como un abeto
                                        // invertido. Es la silueta del
                                        // candelabro.
                                        const float fb = (float)b
                                                       / (float)(A::BRAZOS_CANDELABRO - 1);
                                        const float ang = (float)giro * 0.7853982f
                                                        + 2.39996f * (float)b;
                                        const float dirX = cosf(ang), dirZ = sinf(ang);
                                        // Los primeros brazos abajo y largos,
                                        // los ultimos arriba y cortos.
                                        const float yb = yPunta - 0.62f * (1.0f - fb);
                                        const float largoB = 0.42f * (1.0f - fb * 0.55f);

                                        const float cy = yb + DESP_Y;
                                        if (cy < -0.10f || cy > 1.10f) continue;

                                        // El brazo: un quad fino horizontal.
                                        const float px2 = -dirZ, pz2 = dirX;
                                        const float hw = 0.022f;
                                        const float ex = CEN + dirX * largoB;
                                        const float ez = CEN + dirZ * largoB;
                                        const float ey = cy + 0.10f;   // se alza
                                        {
                                            const float PX_[4] = {
                                                CEN - px2*hw, CEN + px2*hw,
                                                ex + px2*hw,  ex - px2*hw };
                                            const float PY_[4] = { cy, cy, ey, ey };
                                            const float PZ_[4] = {
                                                CEN - pz2*hw, CEN + pz2*hw,
                                                ez + pz2*hw,  ez - pz2*hw };
                                            quad(texQuiote, PX_, PY_, PZ_, 0.86f);
                                        }

                                        // EL RACIMO DE FLORES AMARILLAS, en
                                        // la punta del brazo. Tres quads
                                        // cruzados: desde cualquier angulo se
                                        // ve una mata de flores, no una carta.
                                        const float fr = 0.13f;
                                        for (int q2 = 0; q2 < 3; ++q2) {
                                            const float aq = 1.0471976f * (float)q2;
                                            const float qx = cosf(aq) * fr;
                                            const float qz = sinf(aq) * fr;
                                            const float PX_[4] = {
                                                ex - qx, ex + qx, ex + qx, ex - qx };
                                            const float PY_[4] = {
                                                ey - fr*0.5f, ey - fr*0.5f,
                                                ey + fr,      ey + fr };
                                            const float PZ_[4] = {
                                                ez - qz, ez + qz, ez + qz, ez - qz };
                                            quad(texFlor, PX_, PY_, PZ_, 1.0f);
                                        }
                                    }
                                }
                            }

                            continue;   // no emitir las caras del cubo
                        }

                        continue;   // fase desconocida: no dibujar cubo
                    }

                    // ========================================================
                    // ⭐⭐ EL AGAVE ABISAII: LA ROSETA DE HOJA ANCHA
                    // ========================================================
                    // La tercera especie de agave. Comparte el ESQUELETO del
                    // dibujado con el tequilana --barrido de anillos con
                    // seccion en V, dientes colgados del borde, espina
                    // terminal-- y se diferencia en tres numeros:
                    //
                    //   ANCHO   la hoja es mucho mas ancha (0.46 del recorrido
                    //           frente a 0.30), que es el rasgo de la especie.
                    //   CAIDA   se ARQUEA: sube, llega a su punto alto y se
                    //           vence por su peso. El tequilana es rigido.
                    //   HOJAS   menos, porque cada una tapa mucho mas.
                    //
                    // ⚠️ NO SE FACTORIZA CON LA RAMA DEL TEQUILANA, y es
                    // deliberado. Son ~200 lineas parecidas, pero fundirlas
                    // obligaria a pasar una docena de parametros de forma y a
                    // preguntar "de que especie eres" dentro de cada bucle del
                    // barrido -- justo lo que BloqueCompuesto.h evita al darle
                    // familia propia a cada planta. Si algun dia hay una
                    // cuarta especie de roseta, ENTONCES vale la pena extraer
                    // un generador comun; con dos, el parametrizado cuesta mas
                    // de lo que ahorra.
                    if (Compuesto::esCompuesto(block) &&
                        Compuesto::familiaDe(block) == Compuesto::FAM_AGAVE_ABISAII) {
                        namespace B = Compuesto::AgaveAbisaii;

                        const uint16_t etapa = B::etapaDe(block);
                        const uint16_t giro  = B::giroDe(block);
                        const int      SEG   = (int)B::segmentoDe(block);

                        // LA PLANTA ENTERA SE DIBUJA DESDE SU CELDA BASE.
                        // Misma regla que el tequilana y por el mismo motivo:
                        // las hojas cruzan la frontera de celda EN DIAGONAL, y
                        // un quad recortado por altura se pierde en las dos
                        // celdas a la vez. Las celdas altas siguen existiendo
                        // (dan colision); simplemente no pintan.
                        if (SEG != 0) continue;

                        const float ALTO  = B::alturaReal(etapa);
                        const float RADIO = B::radioDeEtapa(etapa);
                        const float CAIDA = B::caidaDeEtapa(etapa);
                        const float GRUESO = B::engrosado(etapa);
                        const int   NHOJAS = B::hojasDeEtapa(etapa);
                        const int   NDIENTES = B::dientesDeEtapa(etapa);

                        // Se posa sobre el suelo real: si debajo hay un nivel
                        // parcial, la planta baja lo que le falte a esa capa
                        // para ser bloque entero.
                        float POSADA = 0.0f;
                        {
                            const BlockType abajo =
                                getNeighborBlockCached(x, y, z, 0, -1, 0);
                            if (abajo != BLOCK_AIR) {
                                const float h = alturaDe(abajo);
                                if (h > 0.0f && h < 1.0f) POSADA = 1.0f - h;
                            }
                        }
                        // 1.5 px de 16: solo visual, para que no se vea
                        // flotando. La hitbox no mira esto.
                        constexpr float ELEVADO = 1.5f / 16.0f;
                        const float DESP_Y = -POSADA + ELEVADO;

                        const float lzm = faceLightFactor(x, y, z, 0, 1, 0);
                        auto tope1 = [](float v) { return v > 1.0f ? 1.0f : v; };

                        // Cascada de reserva: si la punta no carga se dibuja
                        // con la textura de la hoja. Un agujero es el peor
                        // sintoma posible porque no hay nada que mirar para
                        // saber que falta.
                        const GLuint texPenca =
                            texSegura(BLOCK_AGAVE_ABISAII_PENCA, 0);
                        const GLuint texPuntaRaw =
                            texSegura(BLOCK_AGAVE_ABISAII_PUNTA, 0);
                        const GLuint texPunta =
                            (texPuntaRaw != 0) ? texPuntaRaw : texPenca;

                        const float CEN = 0.5f;

                        // Semilla estable por posicion: la misma planta se
                        // dibuja igual siempre, y dos vecinas no salen
                        // calcadas.
                        unsigned ha = (unsigned)((int)wx * 73856093)
                                    ^ (unsigned)((int)wy * 19349663)
                                    ^ (unsigned)((int)wz * 83492791)
                                    ^ (unsigned)(giro * 2654435761u);
                        ha ^= ha >> 13; ha *= 1274126177u; ha ^= ha >> 16;
                        auto dadoB = [&](unsigned sal) {
                            unsigned v = ha ^ (sal * 2654435761u);
                            v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                            v *= 3266489917u; v ^= v >> 16;
                            return v;
                        };

                        // Quad suelto por las dos caras (dientes y espinas).
                        auto quadB = [&](GLuint tex,
                                         const float PX_[4], const float PY_[4],
                                         const float PZ_[4], float br) {
                            if (tex == 0) return;
                            const float lf = tope1(lzm) * br;
                            const float cr = tope1(lf * lightColorR);
                            const float cg = tope1(lf * lightColorG);
                            const float cb = tope1(lf * lightColorB);
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];
                            const float TU[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                            const float TV[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                            for (int i = 0; i < 4; ++i) {
                                V.push_back(wx + PX_[i]);
                                V.push_back(wy + PY_[i]);
                                V.push_back(wz + PZ_[i]);
                                C.push_back(cr); C.push_back(cg);
                                C.push_back(cb); C.push_back(1.0f);
                                U.push_back(TU[i]); U.push_back(TV[i]);
                            }
                            for (int i = 3; i >= 0; --i) {
                                V.push_back(wx + PX_[i]);
                                V.push_back(wy + PY_[i]);
                                V.push_back(wz + PZ_[i]);
                                C.push_back(cr * 0.82f); C.push_back(cg * 0.82f);
                                C.push_back(cb * 0.82f); C.push_back(1.0f);
                                U.push_back(TU[i]); U.push_back(TV[i]);
                            }
                        };

                        // ---- LAS HOJAS ----
                        constexpr int PASOS = 7;
                        constexpr int LADOS = 4;
                        constexpr float ANG_ORO = 2.39996f;   // 137.5 grados

                        // Bordes de cada paso, para colgar los dientes.
                        float bordeX[PASOS + 1][2];
                        float bordeY[PASOS + 1][2];
                        float bordeZ[PASOS + 1][2];

                        for (int p = 0; p < NHOJAS; ++p) {
                            // Espiral aurea: es como se reparten las hojas de
                            // una roseta de verdad, y evita que se alineen.
                            const float ang = giro * 0.7853982f + ANG_ORO * p;
                            const float dirX = cosf(ang);
                            const float dirZ = sinf(ang);
                            const float px = -dirZ, pz = dirX;

                            // Variacion por hoja: ni dos iguales dentro de la
                            // misma planta.
                            const unsigned dv = dadoB((unsigned)p);
                            const float var = 0.86f + (float)(dv % 29u) * 0.01f;

                            const float r0 = RADIO * B::ARRANQUE;
                            const float largo = (RADIO - r0) * var;
                            const float alto = ALTO * var;
                            const float recorrido = r0 + largo;

                            // ⭐ AQUI ESTA LA ESPECIE: 0.46 frente al 0.30 del
                            // tequilana. La hoja del abisaii es ANCHA, y es lo
                            // primero que se ve de ella.
                            const float anchoMax = recorrido * 0.46f * GRUESO;

                            // ⭐ EL GROSOR CARNOSO, LOS 4 PX PEDIDOS.
                            //
                            // 0.25 de bloque = 4/16, que es el grosor con el
                            // que el motor dibuja hoja carnosa (la penca suelta
                            // de nopal usa el mismo criterio). Se toma como
                            // TOPE y no como valor fijo: una hoja estrecha no
                            // puede ser mas gruesa que ancha, o se ve como un
                            // palo. Por eso se coge el menor de los dos.
                            constexpr float GRUESO_4PX = 4.0f / 16.0f;
                            const float porAncho = anchoMax * 0.34f;
                            const float grosor = (porAncho < GRUESO_4PX)
                                               ? porAncho : GRUESO_4PX;

                            // Torsion leve: la hoja ancha se gira un poco
                            // sobre su eje, que es lo que impide que la roseta
                            // se vea como un molinillo plano.
                            const float torsion =
                                ((float)(dv >> 8 & 15u) / 15.0f - 0.5f) * 0.55f;

                            struct Pt { float x, y, z; };
                            Pt anillo[2][LADOS + 1];
                            float uAnt = 0.0f;

                            const float lf = tope1(lzm);
                            const float cr = tope1(lf * lightColorR);
                            const float cg = tope1(lf * lightColorG);
                            const float cb = tope1(lf * lightColorB);

                            auto& V = verticesByTexture[texPenca];
                            auto& C = colorsByTexture[texPenca];
                            auto& U = uvsByTexture[texPenca];

                            for (int paso = 0; paso <= PASOS; ++paso) {
                                const float s = (float)paso / (float)PASOS;

                                // ⭐ LA CURVA QUE LA DEFINE.
                                //
                                // `subida` con exponente < 1 sube deprisa al
                                // principio y se aplana arriba; el termino
                                // cubico de CAIDA la vence al final. Juntos dan
                                // el arco de la hoja pesada: sube, se asoma y
                                // cae.
                                //
                                // El tequilana usa el mismo esqueleto con
                                // exponente 0.88 y CAIDA diez veces menor, y
                                // por eso sale recto como una espada.
                                const float subida = powf(s, 0.72f);
                                const float rad = r0 + largo * s;
                                const float cy  = alto * subida
                                                - CAIDA * s * s * s;

                                // Ancho lanceolado, mas panzudo que el
                                // tequilana (exponente 0.42 frente a 0.55):
                                // la hoja ensancha antes y mantiene el cuerpo.
                                float w = anchoMax
                                        * powf(sinf(s * 3.14159265f), 0.42f);
                                if (s < 0.14f) {
                                    const float k = s / 0.14f;
                                    const float wb = anchoMax * 0.70f;
                                    w = wb + (w - wb) * k;
                                }
                                if (paso == PASOS) w = 0.0f;   // el pico

                                // Grosor: carnosa abajo, afilada arriba.
                                const float g = grosor * (1.0f - 0.78f * s * s);

                                const float tw = torsion * s;
                                const float ct = cosf(tw), st = sinf(tw);

                                const float bx = CEN + dirX * rad;
                                const float bz = CEN + dirZ * rad;

                                const int cur = paso & 1;
                                for (int i = 0; i <= LADOS; ++i) {
                                    const float q = (float)i / (float)LADOS
                                                  * 2.0f - 1.0f;
                                    // Canal en V: bordes altos, centro
                                    // hundido. Es el perfil real de la hoja
                                    // de agave, y lo que le da grosor visible
                                    // sin gastar geometria en una caja.
                                    const float hondo = (q * q - 0.5f) * g;
                                    const float lat = q * w * 0.5f;
                                    const float lx = lat * ct - hondo * st;
                                    const float ly = lat * st + hondo * ct;

                                    anillo[cur][i].x = bx + px * lx;
                                    anillo[cur][i].y = cy + ly + DESP_Y;
                                    anillo[cur][i].z = bz + pz * lx;
                                }
                                bordeX[paso][0] = anillo[cur][0].x;
                                bordeY[paso][0] = anillo[cur][0].y;
                                bordeZ[paso][0] = anillo[cur][0].z;
                                bordeX[paso][1] = anillo[cur][LADOS].x;
                                bordeY[paso][1] = anillo[cur][LADOS].y;
                                bordeZ[paso][1] = anillo[cur][LADOS].z;

                                if (paso == 0) { uAnt = 0.0f; continue; }

                                const int ant = (paso - 1) & 1;

                                // Reparto LINEAL de la textura a lo largo de
                                // la hoja: avanzar un tramo de hoja avanza el
                                // mismo tramo de imagen. Con una curva la
                                // textura se amontona contra el pico, que es
                                // un bug que ya se corrigio en el tequilana.
                                const float uAct = s;

                                for (int i = 0; i < LADOS; ++i) {
                                    const Pt& a  = anillo[ant][i];
                                    const Pt& b  = anillo[ant][i + 1];
                                    const Pt& c  = anillo[cur][i + 1];
                                    const Pt& e2 = anillo[cur][i];

                                    const float u0 = (float)i / (float)LADOS;
                                    const float u1 = (float)(i + 1) / (float)LADOS;

                                    // Relieve del canal sin luz por pixel.
                                    const float mid = fabsf((float)i
                                                    / (float)LADOS - 0.5f);
                                    const float sh = 1.0f
                                                   - 0.14f * (1.0f - mid * 2.0f);
                                    const float qr = tope1(cr * sh);
                                    const float qg = tope1(cg * sh);
                                    const float qb = tope1(cb * sh);

                                    const float PX_[4] = { a.x, b.x, c.x, e2.x };
                                    const float PY_[4] = { a.y, b.y, c.y, e2.y };
                                    const float PZ_[4] = { a.z, b.z, c.z, e2.z };
                                    const float TU[4]  = { u0, u1, u1, u0 };
                                    const float TV[4]  = { uAnt, uAnt, uAct, uAct };

                                    for (int i2 = 0; i2 < 4; ++i2) {
                                        V.push_back(wx + PX_[i2]);
                                        V.push_back(wy + PY_[i2]);
                                        V.push_back(wz + PZ_[i2]);
                                        C.push_back(qr); C.push_back(qg);
                                        C.push_back(qb); C.push_back(1.0f);
                                        U.push_back(TU[i2]); U.push_back(TV[i2]);
                                    }
                                    // Por detras: es superficie, no solido.
                                    for (int i2 = 3; i2 >= 0; --i2) {
                                        V.push_back(wx + PX_[i2]);
                                        V.push_back(wy + PY_[i2]);
                                        V.push_back(wz + PZ_[i2]);
                                        C.push_back(qr * 0.82f);
                                        C.push_back(qg * 0.82f);
                                        C.push_back(qb * 0.82f);
                                        C.push_back(1.0f);
                                        U.push_back(TU[i2]); U.push_back(TV[i2]);
                                    }
                                }
                                uAnt = uAct;
                            }

                            // ---- DIENTES DEL BORDE ----
                            // Con la textura de PUNTA: son espinas, no hoja.
                            // Se cuelgan de los bordes guardados arriba, asi
                            // que siguen la hoja aunque se curve o se tuerza.
                            for (int di = 0; di < NDIENTES; ++di) {
                                const float sd = 0.24f + 0.58f
                                               * ((float)di / (float)(NDIENTES > 1
                                                                    ? NDIENTES - 1
                                                                    : 1));
                                const int paso = (int)(sd * PASOS);
                                if (paso < 1 || paso > PASOS - 1) continue;

                                for (int lado = 0; lado < 2; ++lado) {
                                    const float ex = bordeX[paso][lado];
                                    const float ey = bordeY[paso][lado];
                                    const float ez = bordeZ[paso][lado];

                                    const float sgn = (lado == 0) ? -1.0f : 1.0f;
                                    const float dl = anchoMax * 0.22f;
                                    const float tipX = ex + px * sgn * dl
                                                     + dirX * dl * 0.55f;
                                    const float tipY = ey + dl * 0.30f;
                                    const float tipZ = ez + pz * sgn * dl
                                                     + dirZ * dl * 0.55f;

                                    const float bw = anchoMax * 0.13f;
                                    const float PX_[4] = {
                                        ex - dirX * bw, ex + dirX * bw,
                                        tipX,           tipX };
                                    const float PY_[4] = { ey, ey, tipY, tipY };
                                    const float PZ_[4] = {
                                        ez - dirZ * bw, ez + dirZ * bw,
                                        tipZ,           tipZ };
                                    quadB(texPunta, PX_, PY_, PZ_, 0.72f);
                                }
                            }

                            // ---- LA ESPINA TERMINAL ----
                            //
                            // ⭐ AQUI SE RESUELVE "LA PUNTA EN LA SECCION
                            // FINAL DE LA HOJA", Y NO CON UV.
                            //
                            // La espina es GEOMETRIA APARTE con su propia
                            // textura, prolongando la hoja en su misma
                            // direccion. No es un tramo del mapa de la penca.
                            //
                            // Por que no por UV: el motor tesela con
                            // GL_REPEAT y las capas del texture array son
                            // imagenes completas de 16x16. Reservar el tramo
                            // final del mapa para la punta obligaria a que
                            // las dos imagenes vivieran en la misma capa, y
                            // entonces el repetido de la hoja barreria tambien
                            // la espina. Con dos capas cada una se tesela sola.
                            {
                                const float radTip = r0 + largo;
                                const float yTip = alto * powf(1.0f, 0.72f)
                                                 - CAIDA + DESP_Y;
                                const float bxT = CEN + dirX * radTip;
                                const float bzT = CEN + dirZ * radTip;

                                // La espina del abisaii es mas corta y ancha
                                // que la del tequilana: la hoja acaba en punta
                                // roma con pua, no en estilete.
                                const float len = anchoMax * 0.55f;
                                const float exT = bxT + dirX * len;
                                // Sigue la caida de la hoja: si la hoja se
                                // vence, su espina apunta hacia abajo.
                                const float eyT = yTip - CAIDA * 0.18f;
                                const float ezT = bzT + dirZ * len;
                                const float hw = anchoMax * 0.16f;

                                const float PX_[4] = {
                                    bxT - px * hw, bxT + px * hw, exT, exT };
                                const float PY_[4] = { yTip, yTip, eyT, eyT };
                                const float PZ_[4] = {
                                    bzT - pz * hw, bzT + pz * hw, ezT, ezT };
                                quadB(texPunta, PX_, PY_, PZ_, 0.68f);
                            }
                        }

                        continue;   // no emitir las caras del cubo
                    }

                    // Y los bloques SUELTOS del sistema viejo del maguey: la
                    // punta, el tocon capado y el aguamiel. Misma razon.
                    //
                    // ⭐ TAMBIEN LAS CELDAS COMPARTIDAS CON HOJA DE IXTLE.
                    //
                    // BLOCK_IXTLE_CON_HIERBA, _CON_FLOR y _DOBLE son celdas
                    // que llevan una HOJA DE IXTLE dentro, mas un acompañante
                    // (hierba, flor u otra hoja). Se colaban por el hueco que
                    // dejaba esta limpieza: los sueltos si se borraban, pero
                    // los compartidos no, asi que en un mundo viejo seguian
                    // apareciendo hojas de ixtle sueltas junto a los
                    // magueyes, ajenas al modelo 3D.
                    //
                    // esCompartido() las cubre a las tres. El AGUAMIEL
                    // tambien es compartida, y ya estaba contemplado arriba.
                    if (block == BLOCK_MAGUEY_PUNTA ||
                        block == BLOCK_MAGUEY_HUECO ||
                        block == BLOCK_AGUAMIEL ||
                        esIxtleHoja(block) ||
                        block == BLOCK_IXTLE_PUNTA ||
                        esCompartido(block) ||
                        esTalloIxtle(block)) {
                        chunk->setBlock(x, y, z, BLOCK_AIR);
                        chunk->needsRebuild = true;
                        continue;   // no emitir las caras del cubo
                    }

                    // ================================================
                    // ⭐ UN CRISTAL DE MINERAL, EN 3D
                    // ================================================
                    // PEDIDO: "que sean cristales en 3D incrustados a la
                    // piedra". El modelo de su especie (CristalesModelos.h),
                    // colocado contra la cara de roca que lo sostiene, a su
                    // tamano y girado segun su variante (Mineral::aLaCasilla).
                    // Cada triangulo va como un cuadro con el ultimo vertice
                    // repetido: la malla del mundo se dibuja con GL_QUADS.
                    if (Mineral::esCristal(block)) {
                        // El de una bolsada (encerrado en roca por los seis
                        // lados) no se ve: no se dibuja hasta que lo destapan.
                        {
                            static const int DC[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
                                                          { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                            bool tapado = true;
                            for (int d = 0; d < 6 && tapado; ++d) {
                                const BlockType vc = getNeighborBlockCached(x, y, z, DC[d][0], DC[d][1], DC[d][2]);
                                if (!isBlockSolid(vc) || isCrossSprite(vc) || esNivelParcial(vc) ||
                                    Compuesto::esCompuesto(vc))
                                    tapado = false;
                            }
                            if (tapado) continue;
                        }
                        const GLuint texM = texSegura(block, 0);
                        if (texM == 0) {
                            ++g_minSinTextura;
                            g_minEspecieSinTextura = (int)Mineral::especieDe(block);
                            continue;
                        }
                        ++g_minDibujados;
                        const int esp = (int)Mineral::especieDe(block);
                        // El modelo de su habito (Mineral::modeloDe): las once
                        // especies nuevas comparten los seis modelos.
                        const int mod = Mineral::modeloDe((uint16_t)esp);
                        const CristalModelo::Modelo mo = CristalModelo::modelo(mod, (int)Mineral::varianteDe(block));
                        const bool colorPropio = CristalModelo::DE_MAGNIFIC[mod] != 0;
                        const float lzm = faceLightFactor(x, y, z, 0, 1, 0);
                        auto tope1m = [](float v) { return v > 1.0f ? 1.0f : v; };
                        const float Rm = lzm * lightColorR, Gm = lzm * lightColorG, Bm = lzm * lightColorB;
                        auto& VM = verticesByTexture[texM];
                        auto& CM = colorsByTexture[texM];
                        auto& UM = uvsByTexture[texM];
                        // Segun el agarre, la colocacion puede dar la vuelta a
                        // las caras (un espejo): se mira una vez y se corrige.
                        float o[3], ex[3], ey[3], ez[3];
                        Mineral::aLaCasilla(block, 0, 0, 0, o[0], o[1], o[2]);
                        Mineral::aLaCasilla(block, 1, 0, 0, ex[0], ex[1], ex[2]);
                        Mineral::aLaCasilla(block, 0, 1, 0, ey[0], ey[1], ey[2]);
                        Mineral::aLaCasilla(block, 0, 0, 1, ez[0], ez[1], ez[2]);
                        for (int i = 0; i < 3; ++i) { ex[i] -= o[i]; ey[i] -= o[i]; ez[i] -= o[i]; }
                        const float det = ex[0] * (ey[1] * ez[2] - ey[2] * ez[1]) -
                                          ex[1] * (ey[0] * ez[2] - ey[2] * ez[0]) +
                                          ex[2] * (ey[0] * ez[1] - ey[1] * ez[0]);
                        const bool espejo = det < 0.0f;
                        for (int k = 0; k < mo.n; ++k) {
                            const CristalModelo::Tri& tr = mo.tris[k];
                            const int orden[4] = { 0, espejo ? 2 : 1, espejo ? 1 : 2, espejo ? 1 : 2 };
                            for (int q = 0; q < 4; ++q) {
                                const float* mp = &tr.p[orden[q] * 3];
                                float px, py, pz;
                                Mineral::aLaCasilla(block, mp[0], mp[1], mp[2], px, py, pz);
                                VM.push_back(wx + px); VM.push_back(wy + py); VM.push_back(wz + pz);
                                CM.push_back(tope1m(Rm * tr.r)); CM.push_back(tope1m(Gm * tr.g));
                                CM.push_back(tope1m(Bm * tr.b)); CM.push_back(1.0f);
                                if (colorPropio) {
                                    UM.push_back(0.3f + 0.4f * (mp[0] + 0.5f)); UM.push_back(0.3f + 0.4f * mp[1]);
                                } else {
                                    // La roca de su especie, proyectada sobre el modelo.
                                    UM.push_back(0.05f + 0.9f * (0.55f * (mp[0] + 0.5f) + 0.45f * mp[1]));
                                    UM.push_back(0.05f + 0.9f * (0.55f * (mp[2] + 0.5f) + 0.45f * mp[1]));
                                }
                            }
                            facesRendered++;
                        }
                        continue;       // no hay cubo que dibujar
                    }

                    // ========================================================
                    // ⭐ LAS FLORES, EN 3D
                    // ========================================================
                    // Tres laminas cruzadas a 60 grados con la planta entera
                    // (o solo su tallo y hojas mientras no ha florecido), y
                    // la corola tumbada encima: desde arriba se ve la flor.
                    // Todo a doble cara, porque el mundo descarta las caras
                    // de espaldas.
                    // ⭐ 2026-12-13: Y DE CERCA (hasta ~56 m, el anillo 2 del pasto),
                    // LA FLOR DE VERDAD: tallo, hojas con su nervio y petalos uno a
                    // uno (render/Flora3D.h), meciendose con el viento y apartandose
                    // al paso del jugador, los animales y los items, como el pasto.
                    // Mas lejos sigue la de las tres laminas (no se distingue y
                    // cuesta diez veces menos).
                    // ================================================================
                    // ⭐ LAS HOJAS DE LOS ARBOLES, HOJAS DE VERDAD (render/Follaje3D.h)
                    // ================================================================
                    // PEDIDO (2026-12-13): "que las hojas no sean bloques, si que que
                    // sean literalmente hojas de arbol, con la forma real del arbol
                    // [...] y que las ramas se unan a las hojas". De cerca (hasta
                    // ~56 m, el anillo 2 del pasto) la celda de hoja no es un cubo:
                    // es una ramita que va hacia la madera o la hoja de la que
                    // cuelga, con sus ramilletes de la forma de la hoja de su
                    // especie hacia el aire. Se mecen con el viento y se apartan al
                    // paso (shader, uCapaFollaje). Mas lejos sigue el cubo de siempre.
                    // ================================================================
                    // ⭐⭐ 2026-12-20: LA COPA ES DEL ARBOL, NO DE CUBOS (FollajeArbol.h)
                    // ================================================================
                    // PEDIDO: "que las hojas tengan un modelo que sea ramas pegadas al
                    // arbol o ramas muy gruesas y se expandan las ramas [...] y no
                    // ocupen casillas". Tres cambios, todos aqui y todos en la GPU:
                    //   1. LAS RAMAS MAESTRAS: cada celda de tronco rodeada de copa
                    //      echa hasta tres ramas gruesas hacia el follaje
                    //      (Follaje3D::ramasDeTronco). Se dibujan ADEMAS del tronco.
                    //   2. LA COPA LEJANA tampoco es de cubos: pasado el anillo 2,
                    //      tarjetas grandes hacia fuera (Celda::detalle = 0).
                    //   3. EL MOVIMIENTO RIGIDO: cada vertice lleva en su UV el ancla
                    //      (su nudo) y el peso; el shader mueve el ramillete entero
                    //      sin deformarlo (Follaje::codificar / TerrenoGL.h).
                    // Con VOXELWORLD_HOJAS_BLOQUE=1, exactamente lo de antes.
                    const bool follajeNuevo = !Follaje::hojasSonBloque();
                    static thread_local std::vector<Follaje3D::Anclaje> anclasFo;
                    // Emite las piezas del follaje por sus dos caras con la luz dada.
                    // ⭐ FPS (2026-12-22): UNA SOLA CARA POR TARJETA. PEDIDO: "mejora la
                    // calidad, fps" (con la camara dentro del bosque las hojas nuevas
                    // iban mas lentas que las de bloque). Cada tarjeta se mandaba DOS
                    // veces (la cara y el dorso, con el orden de vertices al reves) para
                    // que el descarte de caras traseras dejara ver la de cada lado. Con
                    // el shader, el batch del follaje se dibuja SIN descarte de caras y
                    // el fragmento oscurece el dorso con gl_FrontFacing
                    // (Follaje3D::DORSO, el mismo 0,80): la misma imagen con la mitad
                    // de vertices (y de memoria de malla, y de subida). Las ramas
                    // (0,85) son tubos cerrados: su dorso no se ve. Sin shader, dos
                    // caras como antes. A/B: VOXELWORLD_FOLLAJE_DOS_CARAS=1.
                    auto emitirFollaje = [&](GLuint texFo, const std::vector<Flora3D::Cuadro>& piezas,
                                             float R, float G, float B, float bx, float by, float bz, float apagaDorso) {
                        const bool conPeso = g_progTerreno.valido();
                        const bool rigido = follajeNuevo && conPeso && anclasFo.size() == piezas.size();
                        const int nCaras = follajeDeUnaCara() ? 1 : 2;
                        auto& VH = verticesByTexture[texFo];
                        auto& CH = colorsByTexture[texFo];
                        auto& UH = uvsByTexture[texFo];
                        for (size_t n = 0; n < piezas.size(); ++n) {
                            const Flora3D::Cuadro& q = piezas[n];
                            for (int cara = 0; cara < nCaras; ++cara)
                                for (int k = 0; k < 4; ++k) {
                                    const int i = cara == 0 ? k : 3 - k;
                                    const float P[3] = { bx + q.p[i][0], by + q.p[i][1], bz + q.p[i][2] };
                                    VH.push_back(P[0]); VH.push_back(P[1]); VH.push_back(P[2]);
                                    const float br = q.brillo * (cara == 0 ? 1.0f : apagaDorso);
                                    CH.push_back(R * br); CH.push_back(G * br); CH.push_back(B * br); CH.push_back(1.0f);
                                    if (rigido) {
                                        const Follaje3D::Anclaje& an = anclasFo[n];
                                        const float A[3] = { bx + an.a[i][0], by + an.a[i][1], bz + an.a[i][2] };
                                        float U, V;
                                        Follaje::codificar(q.uv[i][0], q.uv[i][1], P, A, an.peso[i], U, V);
                                        UH.push_back(U); UH.push_back(V);
                                    } else {
                                        UH.push_back(conPeso ? Flora3D::uConPeso(q.uv[i][0], q.peso[i]) : q.uv[i][0]);
                                        UH.push_back(q.uv[i][1]);
                                    }
                                }
                            facesRendered++;
                        }
                    };
                    // --- 1. LAS RAMAS MAESTRAS (el tronco se sigue dibujando, sin `continue`) ---
                    // Solo del FUSTE (madera encima de madera, sin madera al lado: las
                    // ramas de madera que ya trae el arbol no echan otras) y en una de
                    // cada dos alturas. MEDIDO en la foto del encinar (banco 'B', lado 2):
                    // con todas las celdas de madera la copa era un abanico de rayos
                    // marrones que tapaba las hojas.
                    bool fusteConRamas = false;
                    if (follajeNuevo && nivelMataChunk >= 2 && esTroncoDeArbol(block) && ((int)std::floor(wy) & 1) == 0 &&
                        esTroncoDeArbol(getNeighborBlockCached(x, y, z, 0, -1, 0))) {
                        fusteConRamas = true;
                        static const int L4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                        for (const auto& l : L4)
                            if (esTroncoDeArbol(getNeighborBlockCached(x, y, z, l[0], 0, l[1]))) fusteConRamas = false;
                    }
                    if (fusteConRamas) {
                        const GLuint texFo = g_textureManager ? g_textureManager->getTexture(Follaje3D::NOMBRE_ATLAS) : 0;
                        if (texFo != 0) {
                            static thread_local std::vector<Flora3D::Cuadro> piezasRama;
                            const int tx = (int)std::floor(wx), ty = (int)std::floor(wy), tz = (int)std::floor(wz);
                            Follaje3D::ramasDeTronco(tx, ty, tz, [&](int dx, int dy, int dz) {
                                const BlockType v = getNeighborBlockCached(x, y, z, dx, dy, dz);
                                if (!esHojaDeArbol(v)) return -2;
                                const int e = Follaje3D::especieDe(v);
                                return e >= 0 ? e : -1;
                            }, piezasRama, &anclasFo);
                            if (!piezasRama.empty()) {
                                chunk->tieneMata = true;            // al cambiar de anillo, rehacerla
                                texturasRecortadas.insert(texFo);
                                // La luz de la rama: la del lado mas claro del tronco (dentro de la copa).
                                float lz = 0.0f;
                                static const int LADOS4[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                                for (const auto& l : LADOS4) lz = (std::max)(lz, faceLightFactor(x, y, z, l[0], 0, l[1]));
                                auto tope1r = [](float v) { return v > 1.0f ? 1.0f : v; };
                                emitirFollaje(texFo, piezasRama, tope1r(lz * lightColorR) * 0.92f, tope1r(lz * lightColorG) * 0.92f,
                                              tope1r(lz * lightColorB) * 0.92f, (float)tx, (float)ty, (float)tz, 0.85f);
                            }
                        }
                    }
                    if (nivelMataChunk >= 2 || (follajeNuevo && Follaje3D::especieDe(block) >= 0)) {
                        const int espHoja = Follaje3D::especieDe(block);
                        const GLuint texFo = espHoja >= 0 && g_textureManager
                            ? g_textureManager->getTexture(Follaje3D::NOMBRE_ATLAS) : 0;
                        if (texFo != 0) {
                            static thread_local std::vector<Flora3D::Cuadro> piezasHoja;
                            chunk->tieneMata = true;            // al cambiar de anillo, rehacerla
                            texturasRecortadas.insert(texFo);
                            Follaje3D::Celda cel;
                            cel.especie = espHoja;
                            cel.x = (int)std::floor(wx); cel.y = (int)std::floor(wy); cel.z = (int)std::floor(wz);
                            cel.detalle = nivelMataChunk >= 3 ? 2 : (nivelMataChunk >= 2 ? 1 : 0);
                            Follaje3D::vecindad(cel, [&](int dx, int dy, int dz) {
                                const BlockType v = getNeighborBlockCached(x, y, z, dx, dy, dz);
                                if (v == BLOCK_AIR || isCrossSprite(v) || esAguaCualquiera(v)) return 0;
                                if (esHojaDeArbol(v)) return 1;
                                if (esTroncoDeArbol(v) || isRama(v)) return 2;
                                return 3;
                            });
                            Follaje3D::construir(cel, piezasHoja, follajeNuevo ? &anclasFo : nullptr);
                            auto tope1h = [](float v) { return v > 1.0f ? 1.0f : v; };
                            const float lzh = faceLightFactor(x, y, z, 0, 1, 0);
                            // Dentro de la copa, a la sombra de las de fuera.
                            const float sombra = Follaje3D::carasAlAire(cel) == 0 ? 0.70f : 1.0f;
                            const float Rh = tope1h(lzh * lightColorR) * sombra, Gh = tope1h(lzh * lightColorG) * sombra,
                                        Bh = tope1h(lzh * lightColorB) * sombra;
                            emitirFollaje(texFo, piezasHoja, Rh, Gh, Bh, (float)cel.x, (float)cel.y, (float)cel.z, Follaje3D::DORSO);
                            continue;       // no hay cubo que dibujar
                        }
                    }
                    if (Compuesto::Flor::esFlor(block)) chunk->tieneMata = true;   // al cambiar de anillo, rehacerla
                    if (Compuesto::Flor::esFlor(block) && nivelMataChunk >= 2) {
                        static thread_local std::vector<Flora3D::Cuadro> piezas;
                        const GLuint texA = g_textureManager ? g_textureManager->getTexture(Flora3D::NOMBRE_ATLAS) : 0;
                        if (texA != 0) {
                            namespace FL = Compuesto::Flor;
                            texturasRecortadas.insert(texA);
                            const uint32_t semilla = (uint32_t)wx * 73856093u ^ (uint32_t)wy * 19349663u ^ (uint32_t)wz * 83492791u;
                            Flora3D::construirFlor((int)FL::especieDe(block), FL::abierta(block), FL::altoDe(block),
                                                   (float)FL::giroDe(block) * 0.3927f, semilla,
                                                   nivelMataChunk >= 3 ? 2 : 1, piezas);
                            auto tope1q = [](float v) { return v > 1.0f ? 1.0f : v; };
                            const float lzq = faceLightFactor(x, y, z, 0, 1, 0);
                            const float Rq = tope1q(lzq * lightColorR), Gq = tope1q(lzq * lightColorG), Bq = tope1q(lzq * lightColorB);
                            const bool conPeso = g_progTerreno.valido();
                            auto& VQ = verticesByTexture[texA];
                            auto& CQ = colorsByTexture[texA];
                            auto& UQ = uvsByTexture[texA];
                            for (const Flora3D::Cuadro& q : piezas) {
                                // Por las dos caras: el mundo descarta las de espaldas.
                                for (int cara = 0; cara < 2; ++cara)
                                    for (int k = 0; k < 4; ++k) {
                                        const int i = cara == 0 ? k : 3 - k;
                                        const float vx = wx + q.p[i][0], vy = wy + q.p[i][1], vz = wz + q.p[i][2];
                                        VQ.push_back(vx); VQ.push_back(vy); VQ.push_back(vz);
                                        const float br = q.brillo * (cara == 0 ? 1.0f : 0.88f);
                                        CQ.push_back(Rq * br); CQ.push_back(Gq * br); CQ.push_back(Bq * br); CQ.push_back(1.0f);
                                        // 2026-12-15: su esqueleto (raiz + ancla): se dobla entera, rigida.
                                        UQ.push_back(conPeso ? Flora3D::uFlora(q.uv[i][0], q.ancla[i], vx, vy, vz, wx, wy, wz) : q.uv[i][0]);
                                        UQ.push_back(q.uv[i][1]);
                                    }
                                facesRendered++;
                            }
                            continue;       // no hay cubo que dibujar
                        }
                    }
                    if (Compuesto::Flor::esFlor(block)) {
                        namespace FL = Compuesto::Flor;
                        const GLuint texF = texSegura(block, 2);
                        if (texF == 0) continue;
                        const FL::Medidas md = FL::medidasDe(FL::especieDe(block));
                        const bool flor = FL::abierta(block);
                        const float H = FL::altoDe(block);
                        // Sin flor se ensena de vTallo para abajo, a su proporcion.
                        const float v0 = flor ? 0.0f : md.vTallo;
                        float W = H / (1.0f - v0);
                        if (W > 1.6f * H + 0.2f) W = 1.6f * H + 0.2f;
                        auto tope1f = [](float v) { return v > 1.0f ? 1.0f : v; };
                        const float lzf = faceLightFactor(x, y, z, 0, 1, 0);
                        const float Rf = tope1f(lzf * lightColorR), Gf = tope1f(lzf * lightColorG),
                                    Bf = tope1f(lzf * lightColorB);
                        auto& VF = verticesByTexture[texF];
                        auto& CF = colorsByTexture[texF];
                        auto& UF = uvsByTexture[texF];
                        auto vert = [&](float px, float py, float pz, float u, float v, float br) {
                            VF.push_back(wx + px); VF.push_back(wy + py); VF.push_back(wz + pz);
                            CF.push_back(Rf * br); CF.push_back(Gf * br); CF.push_back(Bf * br); CF.push_back(1.0f);
                            UF.push_back(u); UF.push_back(v);
                        };
                        // Un cuadrilatero por sus cuatro esquinas, por las dos caras.
                        auto cuadro = [&](const float P[4][3], const float T[4][2], float br) {
                            for (int i = 0; i < 4; ++i) vert(P[i][0], P[i][1], P[i][2], T[i][0], T[i][1], br);
                            for (int i = 3; i >= 0; --i) vert(P[i][0], P[i][1], P[i][2], T[i][0], T[i][1], br);
                        };
                        const float giro = (float)FL::giroDe(block) * 0.3927f;         // 22,5 grados por paso
                        for (int k = 0; k < 3; ++k) {
                            const float a = giro + (float)k * 1.0472f;                 // 60 grados
                            const float ca = std::cos(a), sa = std::sin(a);
                            // El pie del tallo cae en el centro de la celda.
                            const float i0 = -md.uPie * W, i1 = (1.0f - md.uPie) * W;
                            const float P[4][3] = {
                                { 0.5f + ca * i0, 0.0f, 0.5f + sa * i0 },
                                { 0.5f + ca * i1, 0.0f, 0.5f + sa * i1 },
                                { 0.5f + ca * i1, H,    0.5f + sa * i1 },
                                { 0.5f + ca * i0, H,    0.5f + sa * i0 } };
                            // (Las imagenes se cargan volteadas: en la textura
                            // v = 0 es el PIE de la imagen y v = 1 su borde de
                            // arriba. Las medidas de Flor van como en el
                            // dibujo, de arriba abajo, asi que se les da la
                            // vuelta aqui.)
                            const float T[4][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f },
                                                    { 1.0f, 1.0f - v0 }, { 0.0f, 1.0f - v0 } };
                            cuadro(P, T, k == 0 ? 1.0f : (k == 1 ? 0.92f : 0.86f));
                        }
                        if (flor) {
                            // La corola: el recorte de la flor, tumbado a la
                            // altura de su centro y un pelo inclinado.
                            const float r = md.rCab * H * 0.92f;
                            const float yc = H * (1.0f - md.vCab);
                            const float cx = 0.5f + (md.uCab - md.uPie) * H * std::cos(giro);
                            const float cz = 0.5f + (md.uCab - md.uPie) * H * std::sin(giro);
                            const float inc = r * 0.18f;
                            const float P[4][3] = {
                                { cx - r, yc - inc, cz - r }, { cx + r, yc - inc, cz - r },
                                { cx + r, yc + inc, cz + r }, { cx - r, yc + inc, cz + r } };
                            const float vA = 1.0f - (md.vCab + md.rCab), vB = 1.0f - (md.vCab - md.rCab);
                            const float T[4][2] = {
                                { md.uCab - md.rCab, vA }, { md.uCab + md.rCab, vA },
                                { md.uCab + md.rCab, vB }, { md.uCab - md.rCab, vB } };
                            cuadro(P, T, 1.0f);
                        }
                        continue;       // no hay cubo que dibujar
                    }

                    if (Compuesto::esCompuesto(block) &&
                        Compuesto::familiaDe(block) == Compuesto::FAM_BIZNAGA) {
                        namespace B = Compuesto::Biznaga;

                        const float esc = B::escalaDeEtapa(B::etapaDe(block));
                        const int   nCost = B::costillasReales(block);

                        auto tope1b = [](float v) { return v > 1.0f ? 1.0f : v; };
                        const float lzb = faceLightFactor(x, y, z, 0, 1, 0);
                        const float Rb = tope1b(lzb * lightColorR);
                        const float Gb = tope1b(lzb * lightColorG);
                        const float Bb = tope1b(lzb * lightColorB);

                        // Los costados llevan la textura acanalada; la tapa,
                        // la corona de espinas vista desde arriba. Son las dos
                        // que ya declara getBlockTexture para esta familia.
                        const GLuint texLado = texSegura(block, 2);
                        const GLuint texTapa = texSegura(block, 0);

                        auto cajaB = [&](GLuint tex,
                                         float x0, float y0, float z0,
                                         float x1, float y1, float z1,
                                         float br) {
                            if (tex == 0) return;
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];
                            const float r = Rb * br, g = Gb * br, b = Bb * br;
                            const float P[6][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}},
                              {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}},
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}},
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}},
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}},
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}},
                            };
                            const float T[6][4][2] = {
                              {{x0,z0},{x0,z1},{x1,z1},{x1,z0}},
                              {{x0,z0},{x1,z0},{x1,z1},{x0,z1}},
                              {{z0,1-y1},{z0,1-y0},{z1,1-y0},{z1,1-y1}},
                              {{z0,1-y0},{z1,1-y0},{z1,1-y1},{z0,1-y1}},
                              {{x0,1-y0},{x1,1-y0},{x1,1-y1},{x0,1-y1}},
                              {{x0,1-y0},{x0,1-y1},{x1,1-y1},{x1,1-y0}},
                            };
                            // La tapa y el suelo van con su textura propia; el
                            // resto, con la de los costados. Se emite cara a
                            // cara para poder repartirlas entre dos batches.
                            for (int cara = 0; cara < 6; ++cara) {
                                const GLuint dest =
                                    (cara <= 1 && texTapa != 0) ? texTapa : tex;
                                auto& VV = verticesByTexture[dest];
                                auto& CC = colorsByTexture[dest];
                                auto& UU = uvsByTexture[dest];
                                for (int i = 0; i < 4; ++i) {
                                    VV.push_back(wx + P[cara][i][0]);
                                    VV.push_back(wy + P[cara][i][1]);
                                    VV.push_back(wz + P[cara][i][2]);
                                    CC.push_back(r); CC.push_back(g);
                                    CC.push_back(b); CC.push_back(1.0f);
                                    UU.push_back(T[cara][i][0]);
                                    UU.push_back(T[cara][i][1]);
                                }
                            }
                            (void)V; (void)C; (void)U;
                        };

                        // Un Ferocactus es mas ancho que alto: mide en alto
                        // ~0.75 de lo que mide de ancho. Mismos numeros que la
                        // caja de colision.
                        const float r    = esc * 0.5f;
                        const float alto = esc * 0.75f;

                        // El CUERPO: el barril, un pelo mas estrecho que su
                        // caja para que las costillas sobresalgan de el.
                        const float rc = r * 0.86f;
                        cajaB(texLado, 0.5f - rc, 0.0f, 0.5f - rc,
                                       0.5f + rc, alto, 0.5f + rc, 1.0f);

                        // LAS COSTILLAS: los gajos verticales que recorren el
                        // cactus de arriba abajo. Son lo que le da su silueta
                        // acanalada en vez de parecer una caja.
                        //
                        // Se reparten en circulo, tantas como diga su estado
                        // (13 a 20, fijadas al brotar). Se colocan por angulo,
                        // asi que el numero real se ve en la planta.
                        const float PI2 = 6.28318531f;
                        for (int c = 0; c < nCost; ++c) {
                            const float ang = (PI2 * (float)c) / (float)nCost;
                            const float cx = 0.5f + cosf(ang) * rc;
                            const float cz = 0.5f + sinf(ang) * rc;
                            // Cada costilla es una lasca fina pegada al
                            // cuerpo, del suelo a la corona.
                            const float g = r * 0.13f;
                            cajaB(texLado, cx - g, 0.0f, cz - g,
                                           cx + g, alto * 0.97f, cz + g, 0.88f);
                        }

                        continue;   // no emitir las caras del cubo
                    }

                    // ================================================
                    // ⭐ LOS CRISTALES DE MINERAL
                    // ================================================
                    // El mineral deja de ser una textura: de la roca SALEN
                    // cristales hacia el hueco, con la forma de cada especie
                    // (ver src/CristalMineral.h).
                    //
                    // ⚠️ EL BLOQUE SIGUE SIENDO UN CUBO.
                    //
                    // Aqui NO se hace `continue`: la roca se emite despues por
                    // el greedy como siempre, y esto solo AÑADE los cristales
                    // encima. Es la diferencia con la biznaga o el maguey, que
                    // sustituyen el cubo por su modelo.
                    //
                    // Por eso los minerales SIGUEN en esGreedyBlock: si se
                    // sacaran, la roca desapareceria y quedarian los cristales
                    // flotando en el aire.
                    if (Cristal::tieneCristales(block)) {
                        const Cristal::Especie esp = Cristal::EspecieDe(block);
                        const GLuint texCr = texSegura(block, 0);

                        if (texCr != 0) {
                            // Color base del bloque, realzado por el brillo de
                            // la especie: los metales relucen, el carbon no.
                            const float lf = faceLightFactor(x, y, z, 0, 1, 0);
                            const float cr = lf * lightColorR * esp.brillo;
                            const float cg = lf * lightColorG * esp.brillo;
                            const float cb = lf * lightColorB * esp.brillo;

                            auto& VC = verticesByTexture[texCr];
                            auto& CC2 = colorsByTexture[texCr];
                            auto& UC = uvsByTexture[texCr];

                            // Un prisma: cuatro caras laterales que se juntan
                            // en una punta. Se emite como piramide de base
                            // cuadrada -- cuatro triangulos, pero en quads
                            // degenerados para no mezclar primitivas (el
                            // batch entero se dibuja con GL_QUADS).
                            auto prisma = [&](float bx, float by_, float bz,
                                              float nx, float ny, float nz,
                                              float alto, float ancho) {
                                // Ejes perpendiculares a la normal, para
                                // construir la base del prisma sobre la cara.
                                float ux, uy, uz, vx2, vy2, vz2;
                                if (ny != 0.0f) {      // cara horizontal
                                    ux = 1; uy = 0; uz = 0;
                                    vx2 = 0; vy2 = 0; vz2 = 1;
                                } else if (nx != 0.0f) {
                                    ux = 0; uy = 1; uz = 0;
                                    vx2 = 0; vy2 = 0; vz2 = 1;
                                } else {
                                    ux = 1; uy = 0; uz = 0;
                                    vx2 = 0; vy2 = 1; vz2 = 0;
                                }

                                // La punta, separada de la cara.
                                const float px = bx + nx * alto;
                                const float py = by_ + ny * alto;
                                const float pz = bz + nz * alto;

                                // Las cuatro esquinas de la base.
                                const float e[4][3] = {
                                    { bx - ux*ancho - vx2*ancho,
                                      by_ - uy*ancho - vy2*ancho,
                                      bz - uz*ancho - vz2*ancho },
                                    { bx + ux*ancho - vx2*ancho,
                                      by_ + uy*ancho - vy2*ancho,
                                      bz + uz*ancho - vz2*ancho },
                                    { bx + ux*ancho + vx2*ancho,
                                      by_ + uy*ancho + vy2*ancho,
                                      bz + uz*ancho + vz2*ancho },
                                    { bx - ux*ancho + vx2*ancho,
                                      by_ - uy*ancho + vy2*ancho,
                                      bz - uz*ancho + vz2*ancho },
                                };

                                // Cuatro caras: cada una va de una arista de
                                // la base a la punta. El cuarto vertice repite
                                // la punta, que es como se hace un triangulo
                                // con un quad.
                                static const float UV[4][2] = {
                                    {0.15f,0.85f},{0.85f,0.85f},
                                    {0.5f,0.1f},{0.5f,0.1f}
                                };
                                for (int c = 0; c < 4; ++c) {
                                    const int d = (c + 1) & 3;
                                    const float V[4][3] = {
                                        { e[c][0], e[c][1], e[c][2] },
                                        { e[d][0], e[d][1], e[d][2] },
                                        { px, py, pz },
                                        { px, py, pz },
                                    };
                                    for (int i = 0; i < 4; ++i) {
                                        VC.push_back(wx + V[i][0]);
                                        VC.push_back(wy + V[i][1]);
                                        VC.push_back(wz + V[i][2]);
                                        CC2.push_back(cr); CC2.push_back(cg);
                                        CC2.push_back(cb); CC2.push_back(1.0f);
                                        UC.push_back(UV[i][0]);
                                        UC.push_back(UV[i][1]);
                                    }
                                    facesRendered++;
                                }
                            };

                            // Las seis caras del voxel. Solo las que dan a un
                            // hueco llevan cristal: en roca maciza no hay
                            // sitio para que crezca, y ademas seria geometria
                            // que nadie ve.
                            static const int NRM[6][3] = {
                                { 1,0,0}, {-1,0,0}, {0,1,0},
                                {0,-1,0}, {0,0,1}, {0,0,-1}
                            };
                            for (int c = 0; c < 6; ++c) {
                                const BlockType vec = getNeighborBlockCached(
                                    x, y, z, NRM[c][0], NRM[c][1], NRM[c][2]);
                                // Solo hacia el hueco: aire, agua o cueva.
                                if (vec != BLOCK_AIR && !esAguaCualquiera(vec))
                                    continue;

                                const int n = Cristal::CuantosEn(
                                    block,
                                    (int)wx + NRM[c][0] * 7,
                                    (int)wy + NRM[c][1] * 7,
                                    (int)wz + NRM[c][2] * 7);

                                for (int k = 0; k < n; ++k) {
                                    // Reparto por hash: cada cristal en su
                                    // sitio, siempre el mismo.
                                    unsigned hk =
                                        (unsigned)((int)wx * 6151) ^
                                        (unsigned)((int)wy * 7919) ^
                                        (unsigned)((int)wz * 5387) ^
                                        (unsigned)((c * 31 + k) * 2654435761u);
                                    hk ^= hk >> 13; hk *= 1274126177u;
                                    hk ^= hk >> 16;

                                    // Posicion sobre la cara, sin pegarse al
                                    // borde (o el cristal asomaria al voxel
                                    // de al lado).
                                    const float a = 0.25f +
                                        (float)(hk % 500u) / 1000.0f;
                                    const float b2 = 0.25f +
                                        (float)((hk >> 9) % 500u) / 1000.0f;
                                    // Tamaño variable: ni todos iguales ni
                                    // tan grandes que se salgan.
                                    const float esc = 0.65f +
                                        (float)((hk >> 18) % 700u) / 1000.0f;

                                    // El punto de la cara donde nace.
                                    float bx, by_, bz;
                                    if (NRM[c][0] != 0) {
                                        bx  = (NRM[c][0] > 0) ? 1.0f : 0.0f;
                                        by_ = a; bz = b2;
                                    } else if (NRM[c][1] != 0) {
                                        by_ = (NRM[c][1] > 0) ? 1.0f : 0.0f;
                                        bx  = a; bz = b2;
                                    } else {
                                        bz  = (NRM[c][2] > 0) ? 1.0f : 0.0f;
                                        bx  = a; by_ = b2;
                                    }

                                    prisma(bx, by_, bz,
                                           (float)NRM[c][0], (float)NRM[c][1],
                                           (float)NRM[c][2],
                                           esp.altura * esc,
                                           esp.grosor * esc);
                                }
                            }
                        }
                        // Sin `continue`: la roca la sigue emitiendo el greedy.
                    }


                    // ============================================
                    // LA PUNTA DEL MAGUEY: UNA ESPINA 3D GRUESA
                    // ============================================
                    // El quiote que remata un maguey de cinco años. Se
                    // dibujaba como un CUBO, que ni parecia una punta ni se
                    // distinguia del resto de la planta.
                    //
                    // Ahora es un CONO ESCALONADO: una pila de cajas que van
                    // menguando hacia arriba. Cada escalon es una caja CERRADA
                    // -- con sus seis caras -- asi que no queda ni un hueco sin
                    // textura por ningun angulo, que es el fallo tipico de
                    // apilar prismas abiertos.
                    //
                    // Es GRUESA a proposito: arranca ocupando 12 de los 16 px
                    // del voxel. Un maguey maduro se reconoce por su punta, y
                    // una espina fina no se veria desde lejos.
                    if (block == BLOCK_MAGUEY_PUNTA) {
                        const GLuint texPunta = texSegura(BLOCK_MAGUEY_PUNTA, 0);
                        auto tope1p = [](float v) { return v > 1.0f ? 1.0f : v; };
                        const float lzp = faceLightFactor(x, y, z, 0, 1, 0);
                        const float Rp = tope1p(lzp * lightColorR);
                        const float Gp = tope1p(lzp * lightColorG);
                        const float Bp = tope1p(lzp * lightColorB);

                        auto& VP = verticesByTexture[texPunta];
                        auto& CP = colorsByTexture[texPunta];
                        auto& UP = uvsByTexture[texPunta];

                        // Una caja con las SEIS caras. Cerrarlas todas es lo
                        // que evita los huecos: un escalon visto desde abajo o
                        // de lado enseña pared, nunca el vacio del interior.
                        auto cajaP = [&](float x0, float y0, float z0,
                                         float x1, float y1, float z1,
                                         float br) {
                            const float r = Rp * br, g = Gp * br, b = Bp * br;
                            const float P[6][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}},
                              {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}},
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}},
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}},
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}},
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}},
                            };
                            // La UV se recorta al trozo real de cada cara, asi
                            // el dibujo de la espina conserva su escala en
                            // todos los escalones en vez de estirarse.
                            const float T[6][4][2] = {
                              {{x0,z0},{x0,z1},{x1,z1},{x1,z0}},
                              {{x0,z0},{x1,z0},{x1,z1},{x0,z1}},
                              {{z0,1-y1},{z0,1-y0},{z1,1-y0},{z1,1-y1}},
                              {{z0,1-y0},{z1,1-y0},{z1,1-y1},{z0,1-y1}},
                              {{x0,1-y0},{x1,1-y0},{x1,1-y1},{x0,1-y1}},
                              {{x0,1-y0},{x0,1-y1},{x1,1-y1},{x1,1-y0}},
                            };
                            for (int cara = 0; cara < 6; ++cara)
                                for (int i = 0; i < 4; ++i) {
                                    VP.push_back(wx + P[cara][i][0]);
                                    VP.push_back(wy + P[cara][i][1]);
                                    VP.push_back(wz + P[cara][i][2]);
                                    CP.push_back(r); CP.push_back(g);
                                    CP.push_back(b); CP.push_back(1.0f);
                                    UP.push_back(T[cara][i][0]);
                                    UP.push_back(T[cara][i][1]);
                                }
                        };

                        // Cinco escalones del ancho a la punta. El primero
                        // ocupa 12/16 (bien gruesa) y el ultimo 2/16, casi un
                        // pico. Las alturas se reparten el voxel entero.
                        constexpr int ESCALONES = 5;
                        static const float ANCHO[ESCALONES] =
                            { 12.0f/16.0f, 9.0f/16.0f, 6.0f/16.0f,
                               4.0f/16.0f, 2.0f/16.0f };

                        for (int e = 0; e < ESCALONES; ++e) {
                            const float a  = ANCHO[e] * 0.5f;
                            const float y0 = (float)e / ESCALONES;
                            const float y1 = (float)(e + 1) / ESCALONES;
                            // Los de arriba, un pelo mas oscuros: da volumen
                            // al cono sin necesidad de luz por vertice.
                            const float br = 1.0f - 0.04f * (float)e;
                            cajaP(0.5f - a, y0, 0.5f - a,
                                  0.5f + a, y1, 0.5f + a, br);
                        }

                        continue;   // no emitir las caras del cubo
                    }

                    // ============================================
                    // EL MAGUEY CAPADO: UN CUENCO CON AGUAMIEL
                    // ============================================
                    // El tocon no es un cubo macizo: tiene suelo y cuatro
                    // paredes de maguey, y en medio un AGUJERO CUADRADO. En
                    // ese hueco se junta el jugo, que se dibuja como una
                    // lamina de liquido hundida, sin llegar al borde.
                    //
                    // Las dos piezas se dibujan aqui juntas porque son la
                    // misma planta vista por dentro: el aguamiel solo existe
                    // dentro del cajete, y sus medidas salen de las mismas
                    // constantes (CAJETE_*), asi que no pueden descuadrar.
                    if (block == BLOCK_MAGUEY_HUECO ||
                        block == BLOCK_AGUAMIEL) {
                        // Las paredes y el fondo llevan SIEMPRE la textura de
                        // maguey por dentro: es lo que se ve al cortar la
                        // punta, tambien cuando hay jugo encima.
                        const GLuint texPared = texSegura(BLOCK_MAGUEY_HUECO, 0);
                        // (clamp1 se declara mas abajo en esta funcion, asi
                        // que aqui se acota a mano: mismo resultado.)
                        auto tope1 = [](float v) { return v > 1.0f ? 1.0f : v; };
                        const float lz = faceLightFactor(x, y, z, 0, 1, 0);
                        const float R = tope1(lz * lightColorR);
                        const float G = tope1(lz * lightColorG);
                        const float B = tope1(lz * lightColorB);

                        // Caja con las seis caras, en coordenadas 0..1 dentro
                        // del voxel. La textura se recorta a la porcion que
                        // ocupa cada cara para que el pixel no se estire.
                        auto caja = [&](GLuint tex,
                                        float x0, float y0, float z0,
                                        float x1, float y1, float z1,
                                        float br) {
                            auto& V = verticesByTexture[tex];
                            auto& C = colorsByTexture[tex];
                            auto& U = uvsByTexture[tex];
                            const float r = R * br, g = G * br, b = B * br;

                            // Cada cara: 4 vertices en sentido antihorario
                            // vistos desde fuera, para que el back-face
                            // culling no se las coma.
                            const float P[6][4][3] = {
                              {{x0,y1,z0},{x0,y1,z1},{x1,y1,z1},{x1,y1,z0}}, // arriba
                              {{x0,y0,z0},{x1,y0,z0},{x1,y0,z1},{x0,y0,z1}}, // abajo
                              {{x1,y0,z0},{x1,y1,z0},{x1,y1,z1},{x1,y0,z1}}, // +X
                              {{x0,y0,z0},{x0,y0,z1},{x0,y1,z1},{x0,y1,z0}}, // -X
                              {{x0,y0,z1},{x1,y0,z1},{x1,y1,z1},{x0,y1,z1}}, // +Z
                              {{x0,y0,z0},{x0,y1,z0},{x1,y1,z0},{x1,y0,z0}}, // -Z
                            };
                            // UV recortada al trozo real de cada cara: asi el
                            // dibujo de la madera conserva su escala.
                            const float T[6][4][2] = {
                              {{x0,z0},{x0,z1},{x1,z1},{x1,z0}},
                              {{x0,z0},{x1,z0},{x1,z1},{x0,z1}},
                              {{z0,1-y1},{z0,1-y0},{z1,1-y0},{z1,1-y1}},
                              {{z0,1-y0},{z1,1-y0},{z1,1-y1},{z0,1-y1}},
                              {{x0,1-y0},{x1,1-y0},{x1,1-y1},{x0,1-y1}},
                              {{x0,1-y0},{x0,1-y1},{x1,1-y1},{x1,1-y0}},
                            };
                            for (int cara = 0; cara < 6; ++cara)
                                for (int i = 0; i < 4; ++i) {
                                    V.push_back(wx + P[cara][i][0]);
                                    V.push_back(wy + P[cara][i][1]);
                                    V.push_back(wz + P[cara][i][2]);
                                    C.push_back(r); C.push_back(g);
                                    C.push_back(b); C.push_back(1.0f);
                                    U.push_back(T[cara][i][0]);
                                    U.push_back(T[cara][i][1]);
                                }
                        };

                        // El cuenco: fondo y cuatro paredes. Los laterales
                        // van algo mas oscuros que la tapa, igual que en
                        // cualquier bloque, para que se les vea el volumen.
                        const float P = CAJETE_PARED, S = CAJETE_SUELO;
                        caja(texPared, 0,0,0, 1,S,1, 1.0f);              // fondo
                        caja(texPared, 0,S,0, P,1,1, 0.92f);             // -X
                        caja(texPared, 1-P,S,0, 1,1,1, 0.92f);           // +X
                        caja(texPared, P,S,0, 1-P,1,P, 0.92f);           // -Z
                        caja(texPared, P,S,1-P, 1-P,1,1, 0.92f);         // +Z

                        // Y el jugo dentro, si lo hay. Se hunde respecto al
                        // borde (AGUAMIEL_ALTO < 1) para que se vea que esta
                        // DENTRO del cuenco y no encima del bloque.
                        if (block == BLOCK_AGUAMIEL) {
                            const GLuint texJugo = texSegura(BLOCK_AGUAMIEL, 0);
                            caja(texJugo, P, S, P,
                                 1-P, AGUAMIEL_ALTO, 1-P, 1.0f);
                        }

                        continue;   // no emitir las caras del cubo
                    }

                    // ⭐ EL AGUA CON NIVEL ENTRA AQUI TAMBIEN.
                    //
                    // Sin este termino, `Compuesto::Agua` no cumplia ninguna
                    // de las tres condiciones y se iba al camino generico del
                    // cubo: por eso un octavo de agua se veia como una celda
                    // llena. Dentro hay una rama propia para ella (busca "EL
                    // AGUA SE DIBUJA A LA ALTURA DE SU NIVEL").
                    // ⭐ EL AGUA CON NIVEL YA NO ENTRA AQUI. PEDIDO: "que el cambio
                    // [...] del agua sea mas suave". Habia DOS malladores de agua:
                    // el mar (BLOCK_WATER) salia por el de superficie continua,
                    // con su color segun el fondo, y el agua con nivel -- la
                    // lamina de los rios, la orilla, toda la que el motor
                    // hidraulico ha movido -- por una rama propia de aqui dentro,
                    // de un solo tono claro y con paredes. Donde se tocaban las
                    // dos, el agua cambiaba de color de golpe en una linea recta.
                    // Ahora toda va por el mismo (mas abajo: "LA ALTURA DEL AGUA").
                    // ⭐ LA MATA 3D DEL PASTO (render/MataPasto.h).
                    //
                    // PEDIDO: "cambia que todo el pasto tenga estos modelos
                    // 3D". Va ENCIMA de cada bloque de pasto con aire arriba;
                    // el bloque sigue su camino (el greedy pone sus caras), por
                    // eso aqui no hay `continue`. La geometria baja con la
                    // distancia (3/2/1/0 planos) igual que la copa del ocote, y
                    // el color sale del mismo tinte de bioma que el suelo que
                    // pisa: la mata y el pasto nunca desentonan.
                    static const bool sinMataPrueba = std::getenv("VW_SIN_MATA") != nullptr;   // A/B de rendimiento
                    // ⭐⭐ HIERBA 3D DE VERDAD (render/MataPasto.h, construir).
                    // PEDIDO: "este por todo el bloque de pasto, no solo por
                    // bioma, este siempre arriba del bloque de pasto". Todo
                    // pasto la lleva: el entero, el mojado y los 7 niveles de
                    // ladera (antes solo BLOCK_GRASS: por eso faltaba en las
                    // pendientes y tras la lluvia). Nace en la cara de arriba
                    // del bloque, sea cual sea su altura.
                    if (!sinMataPrueba &&
                        MataPasto::llevaMata((int)block, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1) &&
                        // 2026-12-06: tambien bajo piedritas y palos sueltos. PEDIDO: "que los
                        // pedazos que estan tirados en el pasto no eliminen la hierba, si no
                        // que esten rodeados de ella y cubiertos".
                        [&]{ const BlockType sobre = getNeighborBlockCached(x, y, z, 0, 1, 0);
                             // Y bajo los magueys y cualquier planta que no tape el suelo:
                             // "que aparezcan en magueys desde dentro del piso" (2026-12-06).
                             return sobre == BLOCK_AIR || esGuijarro(sobre) ||
                                    (!isBlockOpaque(sobre) && !esAguaCualquiera(sobre)); }()) {
                        chunk->tieneMata = true;   // aunque hoy este lejos: al acercarse hay que rehacerlo
                      if (nivelMataChunk > 0) {
                        const GLuint texHoja = g_textureManager
                            ? g_textureManager->getTexture(MataPasto::NOMBRE_HOJA) : 0;
                        const GLuint texMata = g_textureManager
                            ? g_textureManager->getTexture(MataPasto::NOMBRE_TEXTURA) : 0;
                        if (texHoja == 0 || texMata == 0) {
                            texturasFaltantes = true;      // se rehace cuando esten: nunca un chunk pelado
                        } else {
                            const float lf = faceLightFactor(x, y, z, 0, 1, 0);
                            constexpr float INV255 = 1.0f / 255.0f;
                            const bool mojada = (block == BLOCK_GRASS_MOJADA);
                            const float baseR = lf * lightColorR * (float)tinteCol[x][z][0] * INV255 * (mojada ? 0.82f : 1.0f);
                            const float baseG = lf * lightColorG * (float)tinteCol[x][z][1] * INV255 * (mojada ? 0.86f : 1.0f);
                            const float baseB = lf * lightColorB * (float)tinteCol[x][z][2] * INV255 * (mojada ? 0.90f : 1.0f);
                            // La paja de las briznas secas (MEDIDO: SECA2 de las fotos).
                            const float pajaR = lf * lightColorR * 0.62f, pajaG = lf * lightColorG * 0.54f, pajaB = lf * lightColorB * 0.27f;
                            const int nivelBloque = esNivelParcial(block) ? nivelDe(block) : 8;
                            const float yBase = wy + (float)nivelBloque / 8.0f - 0.015f;
                            if (nivelMataChunk >= 2) {   // hasta ~56 m: el cesped denso (CespedDenso.h, RADIO 40)
                                // Que lados dan al aire: por ahi las fibras cuelgan por la pared.
                                auto alAire = [&](int ddx, int ddz) {
                                    const BlockType n = getNeighborBlockCached(x, y, z, ddx, 0, ddz);
                                    // Y el ESCALON de un nivel mas bajo (2026-12-06, "nivel [...] no quede
                                    // flotando"): su cara al aire tambien lleva fibras.
                                    if (esNivelParcial(n) && MataPasto::llevaMata((int)n, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1)
                                        && nivelDe(n) < nivelBloque) return true;
                                    return n == BLOCK_AIR || isCrossSprite(n) || esGuijarro(n);
                                };
                                const int lados = (alAire(-1, 0) ? Cesped::LADO_XMENOS : 0) |
                                                  (alAire(+1, 0) ? Cesped::LADO_XMAS : 0) |
                                                  (alAire(0, -1) ? Cesped::LADO_ZMENOS : 0) |
                                                  (alAire(0, +1) ? Cesped::LADO_ZMAS : 0);
                                float mr = (std::min)(baseR, 1.0f), mg = (std::min)(baseG, 1.0f), mb = (std::min)(baseB, 1.0f);
                                Cesped::manchaCampo((int)wx, (int)wz, mr, mg, mb);   // las manchas del campo
                                // ⭐ EL NIVEL DEL BLOQUE VIAJA CON LA INSTANCIA (2026-12-15). PEDIDO:
                                // "que el modelo de fibras de pasto este anclada a el bloque y nivel o
                                // desnivel, que no sea solo una fachada". Los 4 bits bajos son los lados;
                                // encima, 16 x (8 - nivel): un bloque entero vale lo mismo que antes.
                                // El shader recorta con el las fibras de pared a la pared REAL del bloque.
                                const int ladosYNivel = lados + 16 * (8 - nivelBloque);
                                cespedLocal.insert(cespedLocal.end(),
                                    { (float)wx, yBase + 0.012f, (float)wz, (float)ladosYNivel, mr, mg, mb,
                                      Cesped::altoZona((int)wx, (int)wz) });   // muy largo, semi largo, corto, muy corto
                            }
                            auto tope = [](float v) { return v > 1.0f ? 1.0f : v; };
                            MataPasto::construir(nivelMataChunk, wx, yBase, wz,
                                [&](const MataPasto::VtxH (&q)[4], bool tarjeta) {
                                    if (tarjeta) texturasRecortadas.insert(texMata);
                                    const GLuint tx = tarjeta ? texMata : texHoja;
                                    auto& V = verticesByTexture[tx];
                                    auto& C = colorsByTexture[tx];
                                    auto& U = uvsByTexture[tx];
                                    for (int k = 0; k < 4; ++k) {
                                        const MataPasto::VtxH& p = q[k];
                                        V.push_back(p.x); V.push_back(p.y); V.push_back(p.z);
                                        const float r = baseR + (pajaR - baseR) * p.seco;
                                        const float g = baseG + (pajaG - baseG) * p.seco;
                                        const float b = baseB + (pajaB - baseB) * p.seco;
                                        C.push_back(tope(r * p.luz)); C.push_back(tope(g * p.luz));
                                        C.push_back(tope(b * p.luz)); C.push_back(1.0f);
                                        U.push_back(p.u); U.push_back(p.v);
                                    }
                                    facesRendered++;
                                }, !(nivelMataChunk >= 3 && g_cespedActivo.load()));   // cerca, las briznas son de la GPU
                        }
                      }
                    }

                    // ⭐⭐ MUSGO Y ENREDADERAS (render/MusgoEnredadera.h).
                    // PEDIDO: "que pueda crecer por las paredes con nuevos modelos:
                    // enredaderas, musgo. que estos crezcan en arboles, piedras, y
                    // cuevas expuestas". En las caras de lado al aire de troncos y
                    // piedra (tambien las paredes de las cuevas), con la textura y
                    // la capa de las hojas de la mata: el viento y el cuerpo las
                    // mueven igual que a la hierba. Solo hasta el anillo 2 (~56 m).
                    if (!sinMataPrueba && nivelMataChunk >= 2) {
                        const bool tronco = esTroncoDeArbol(block);
                        const bool piedra = block == BLOCK_STONE || block == BLOCK_COBBLESTONE ||
                                            block == BLOCK_BASALTO;
                        if (tronco || piedra) {
                            chunk->tieneMata = true;   // al cambiar de anillo, rehacerlo
                            const GLuint texHojaM = g_textureManager
                                ? g_textureManager->getTexture(MataPasto::NOMBRE_HOJA) : 0;
                            if (texHojaM == 0) {
                                texturasFaltantes = true;
                            } else {
                                static const int DX[5] = { 0, -1, +1, 0, 0 }, DZ[5] = { 0, 0, 0, -1, +1 };
                                for (int cara = 1; cara <= 4; ++cara) {
                                    if (getNeighborBlockCached(x, y, z, DX[cara], 0, DZ[cara]) != BLOCK_AIR) continue;
                                    // ⭐ CON LA GPU (render/MusgoGPU.h): 9000 fibras, forma y
                                    // crecimiento en el shader. Aqui solo se apunta la cara.
                                    if (g_cespedActivo.load()) {
                                        // (2026-12-13: con PROPAGACION: una cara sin semilla
                                        // hereda la de la vecina, mas tarde. MusgoGPU::propagado.)
                                        const MusgoGPU::Propagado cub = MusgoGPU::propagado((int)wx, (int)wy, (int)wz, cara, tronco);
                                        if (!cub.musgo && !cub.enredadera) continue;
                                        const float lf = faceLightFactor(x, y, z, DX[cara], 0, DZ[cara]);
                                        const float lr = (std::min)(1.0f, lf * lightColorR);
                                        const float lg = (std::min)(1.0f, lf * lightColorG);
                                        const float lb = (std::min)(1.0f, lf * lightColorB);
                                        for (int tipo = 0; tipo < 2; ++tipo) {
                                            if (tipo == 0 ? !cub.musgo : !cub.enredadera) continue;
                                            // La enredadera, por COLUMNA (semilla y nacimiento sin
                                            // la altura): sus tallos empalman y baja de arriba abajo.
                                            const int yS = tipo == 0 ? (int)wy : 0;
                                            const uint32_t sem = Musgo::hash((int)wx, yS, (int)wz, 0x5EEDu + (uint32_t)cara) & 0xFFFFu;
                                            const float nace = tipo == 0 ? cub.naceMusgo : cub.naceEnredadera;
                                            (void)yS;
                                            float prof = 0.0f;   // bloques de enredadera que tiene encima
                                            if (tipo == 1) {
                                                for (int k = 1; k <= 12; ++k) {
                                                    const BlockType arriba = getNeighborBlockCached(x, y, z, 0, k, 0);
                                                    const bool mismo = tronco ? esTroncoDeArbol(arriba)
                                                        : (arriba == BLOCK_STONE || arriba == BLOCK_COBBLESTONE || arriba == BLOCK_BASALTO);
                                                    if (!mismo || getNeighborBlockCached(x, y, z, DX[cara], k, DZ[cara]) != BLOCK_AIR) break;
                                                    prof += 1.0f;
                                                }
                                            }
                                            musgoLocal.insert(musgoLocal.end(), {
                                                (float)wx, (float)wy, (float)wz, (float)cara,
                                                (float)tipo, (float)sem, prof, tronco ? 1.0f : 0.0f,
                                                lr, lg, lb, nace });
                                        }
                                        continue;
                                    }
                                    const float lf = faceLightFactor(x, y, z, DX[cara], 0, DZ[cara]);
                                    auto& V = verticesByTexture[texHojaM];
                                    auto& C = colorsByTexture[texHojaM];
                                    auto& U = uvsByTexture[texHojaM];
                                    Musgo::construir((int)wx, (int)wy, (int)wz, cara, tronco,
                                        [&](const Musgo::VtxM (&q)[4], int que) {
                                            // Musgo verde oscuro; enredadera, verde hoja.
                                            const float r0 = que == 0 ? 0.30f : 0.34f;
                                            const float g0 = que == 0 ? 0.46f : 0.62f;
                                            const float b0 = que == 0 ? 0.16f : 0.22f;
                                            for (int k = 0; k < 4; ++k) {
                                                const Musgo::VtxM& p = q[k];
                                                V.push_back(p.x); V.push_back(p.y); V.push_back(p.z);
                                                const float l = lf * p.luz;
                                                C.push_back((std::min)(1.0f, r0 * l * lightColorR));
                                                C.push_back((std::min)(1.0f, g0 * l * lightColorG));
                                                C.push_back((std::min)(1.0f, b0 * l * lightColorB));
                                                C.push_back(1.0f);
                                                U.push_back(p.u); U.push_back(p.v);
                                            }
                                            facesRendered++;
                                        });
                                }
                            }
                        }
                    }

                    if (isCrossSprite(block) || esNivelParcial(block) ||
                        esCeldaDeCapas(block)) {
                        GLuint texture = texSegura(block, 0);

                        // ====================================================
                        // ⭐⭐ SIN TEXTURA NO SE EMITE GEOMETRIA
                        // ====================================================
                        // BUG REPORTADO: "en los nopales hay pencas raras
                        // blancas".
                        //
                        // LA CAUSA. `texSegura` devuelve 0 cuando la textura no
                        // esta cargada todavia (o su PNG no existe), y marca
                        // `texturasFaltantes` para que el chunk se rehaga. Pero
                        // ESTA rama seguia adelante y metia los vertices en
                        // `verticesByTexture[0]`.
                        //
                        // Ese batch con textura 0 SI llega a la GPU:
                        // `desdeMapas` solo descarta los vacios, no los de
                        // textura nula. Y en el render, `bindOptimized` ignora
                        // el id 0 (`textureID > 0`), asi que el quad se dibuja
                        // con LO QUE HUBIERA ATADO ANTES -- o con nada, que en
                        // la tuberia fija es BLANCO LISO. De ahi las pencas
                        // blancas: no es un color mal calculado, es geometria
                        // sin textura.
                        //
                        // Por que le toca al nopal mas que a nadie: el
                        // cladodio pide ADEMAS la textura de union
                        // ("Penca Nopal de Castilla conectado al  Cladodio.png",
                        // con dos espacios), que hoy no esta en disco. Esa
                        // tiene su propio guardia (`texUnion == 0`), pero la
                        // penca base entra por aqui y no tenia ninguno.
                        //
                        // EL ARREGLO es el que la pasada greedy ya hacia bien
                        // desde siempre (busca `cell.tex == 0` mas abajo): si
                        // no hay textura, no se emite. El chunk queda marcado y
                        // se reconstruye cuando la textura este; mientras
                        // tanto se ve un hueco, que es MUCHO mejor que una
                        // mancha blanca -- el hueco desaparece solo, la mancha
                        // se queda hasta reiniciar.
                        //
                        // ⚠️ `texturasFaltantes` ya lo marco `texSegura`. No
                        // hace falta repetirlo aqui, y ponerlo otra vez daria a
                        // entender que son dos condiciones distintas.
                        if (texture == 0) continue;

                        // ⭐ Esta textura lleva fondo que hay que recortar.
                        //
                        // Se marca en cuanto UN sprite en cruz la usa: si la
                        // misma imagen la comparte otro bloque, el batch
                        // entero conserva el recorte. Es la eleccion segura --
                        // como mucho, ese batch renuncia al early-Z; al reves
                        // (no marcarla) apareceria un cuadro negro alrededor
                        // de la planta.
                        // ⚠️ Y HAY QUE EXCLUIRLAS AQUI TAMBIEN.
                        //
                        // `isCrossSprite` da por sprite al cladodio y a sus
                        // estados (lo son: estan en esa lista), asi que sin
                        // esta guarda este sitio volveria a marcar su textura y
                        // desharia la exclusion de `texSegura`. Ver alli el
                        // porque.
                        // Mismas tres excepciones que en `texSegura`, y por el
                        // mismo motivo: solo las que usan la piel OPACA pueden
                        // renunciar al recorte. Las pencas trabajadas (mojada,
                        // seca, tiras) conservan su dibujo con fondo vacio y
                        // sin recorte saldrian con un recuadro negro.
                        if (isCrossSprite(block) && texture != 0 &&
                            !esCladodio(block) &&
                            !esNopalDeCastilla(block) &&
                            block != BLOCK_NOPAL_MOJADO &&
                            block != BLOCK_NOPAL_SECO)
                            texturasRecortadas.insert(texture);

                        // NOTA: la marca de union con el cladodio ya NO se
                        // aplica al bloque entero. Antes bastaba con tener un
                        // cladodio cerca para que la cicatriz se dibujara en
                        // las seis caras, incluidas las que dan al aire. Ahora
                        // se decide CARA POR CARA mas abajo (ver `texLado`),
                        // que es donde en la planta real se ve la union.

                        // Luz de la celda de la planta (transparente al cielo).
                        const float lightFactor = faceLightFactor(x, y, z, 0, 0, 0);

                        // Sin sombreado direccional: una cruz no tiene caras
                        // con orientación fija, así que un brillo uniforme
                        // se ve mejor.
                        //
                        // CLAMP A 1.0: antes se multiplicaba por 1.05 sin
                        // acotar. Con luz alta el color de vértice pasaba de
                        // 1.0, OpenGL lo saturaba a blanco puro y aparecían
                        // destellos/rayas BLANCAS en los bordes del sprite.
                        auto clamp1 = [](float v) { return v > 1.0f ? 1.0f : v; };

                        // ⭐ TINTE DE BIOMA PARA LA HIERBA ALTA.
                        //
                        // La hierba alta NO pasa por el greedy (es un sprite en
                        // cruz, no un cubo), asi que necesita su propia linea:
                        // sin esto, el pasto del suelo cambiaria de color con
                        // el bioma y las matas que crecen encima seguirian
                        // todas del mismo verde. Se veria como hierba de otro
                        // sitio plantada ahi.
                        //
                        // Se lee de la misma tabla precalculada por columna, asi
                        // que el color de la mata y el del suelo que pisa
                        // coinciden exactamente.
                        Render::TinteRGB tinteSprite{ 1.0f, 1.0f, 1.0f };
                        if (Render::caraSeTine(block, 0)) {
                            constexpr float INV255 = 1.0f / 255.0f;
                            tinteSprite.r = (float)tinteCol[x][z][0] * INV255;
                            tinteSprite.g = (float)tinteCol[x][z][1] * INV255;
                            tinteSprite.b = (float)tinteCol[x][z][2] * INV255;
                        }

                        const float cr = clamp1(lightFactor * lightColorR * tinteSprite.r);
                        const float cg = clamp1(lightFactor * lightColorG * tinteSprite.g);
                        const float cb = clamp1(lightFactor * lightColorB * tinteSprite.b);
                        const float ca = 1.0f;

                        // MARGEN DE MEDIO TÉXEL EN LAS UV.
                        // La textura usa GL_REPEAT + GL_NEAREST. Muestrear
                        // exactamente U=0.0 y U=1.0 hace que el borde derecho
                        // "envuelva" al izquierdo, y como las columnas
                        // extremas de Pasto corto.png están casi vacías, se
                        // dibujaban HILOS VERTICALES de 1 píxel a los lados
                        // de cada mata (las rayas cian: era el cielo visto a
                        // través de esas costuras).
                        //
                        // Con 16 téxeles, medio téxel = 0.5/16 = 0.03125.
                        constexpr float TEX = 16.0f;
                        constexpr float U0 = 0.5f / TEX;
                        constexpr float U1 = 1.0f - 0.5f / TEX;

                        auto& verts = verticesByTexture[texture];
                        auto& cols  = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        const float M  = 0.07f;         // margen al borde
                        const float lo = M;
                        const float hi = 1.0f - M;
                        const float h  = 1.0f;          // altura del sprite

                        // Emite un quad vertical y su gemelo invertido.
                        //
                        // ORIENTACIÓN DE LA TEXTURA (corregida):
                        // Se sigue la MISMA convención que las caras laterales
                        // del cubo, verificada en el propio mesher:
                        //     base del quad (wy)    -> V = 0
                        //     alto del quad (wy+h)  -> V = 1
                        // Antes estaba al revés (base=1, alto=0), lo que
                        // mostraba la textura de la hierba boca abajo.
                        auto pushQuad = [&](float ax, float az, float bx, float bz) {
                            // Cara frontal: A-abajo, B-abajo, B-arriba, A-arriba
                            verts.push_back(wx+ax); verts.push_back(wy);   verts.push_back(wz+az);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U0); uvCoords.push_back(U0);

                            verts.push_back(wx+bx); verts.push_back(wy);   verts.push_back(wz+bz);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U1); uvCoords.push_back(U0);

                            verts.push_back(wx+bx); verts.push_back(wy+h); verts.push_back(wz+bz);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U1); uvCoords.push_back(U1);

                            verts.push_back(wx+ax); verts.push_back(wy+h); verts.push_back(wz+az);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U0); uvCoords.push_back(U1);

                            // Cara trasera (orden inverso) -> visible desde atrás
                            verts.push_back(wx+ax); verts.push_back(wy+h); verts.push_back(wz+az);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U0); uvCoords.push_back(U1);

                            verts.push_back(wx+bx); verts.push_back(wy+h); verts.push_back(wz+bz);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U1); uvCoords.push_back(U1);

                            verts.push_back(wx+bx); verts.push_back(wy);   verts.push_back(wz+bz);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U1); uvCoords.push_back(U0);

                            verts.push_back(wx+ax); verts.push_back(wy);   verts.push_back(wz+az);
                            cols.push_back(cr); cols.push_back(cg); cols.push_back(cb); cols.push_back(ca);
                            uvCoords.push_back(U0); uvCoords.push_back(U0);
                        };

                        if (isRama(block) || esRaiz(block)) {
                            // ========================================
                            // RAMA Y RAIZ: NUCLEO + UN BRAZO POR CONEXION
                            // ========================================
                            // La rama es de 4 px. La RAIZ usa el mismo sistema
                            // pero viene en cuatro grosores -- 4, 8, 12 y 16 --
                            // porque una raiz real se engrosa al acercarse al
                            // tronco: fina en la punta, gruesa en el arranque.
                            //
                            // Con 16 px la raiz llena el voxel entero, que es
                            // justo lo que se quiere para el tramo pegado a la
                            // base del arbol.
                            const float G = esRaiz(block)
                                          ? (float)grosorRaiz(block) / 16.0f
                                          : 4.0f / 16.0f;
                            const float n0 = 0.5f - G * 0.5f;
                            const float n1 = 0.5f + G * 0.5f;
                            // Margen para no quedar coplanar con el vecino
                            // (si no, las caras pelean en el depth buffer y
                            // desaparecen segun el angulo de camara).
                            constexpr float E = 0.0005f;

                            // La raiz encadena con lo suyo: otras raices, el
                            // tronco del que nace y el suelo en el que se
                            // agarra. Asi se ve enterrada de verdad en vez de
                            // flotando en un hueco.
                            auto conecta = [&](int dx, int dy, int dz) {
                                const BlockType v =
                                    getNeighborBlockCached(x, y, z, dx, dy, dz);
                                if (esRaiz(block)) return raizEncadena(v);
                                return ramaEncadena(v);
                            };

                            const bool cXp = conecta( 1, 0, 0);
                            const bool cXm = conecta(-1, 0, 0);
                            const bool cYp = conecta( 0, 1, 0);
                            const bool cYm = conecta( 0,-1, 0);
                            const bool cZp = conecta( 0, 0, 1);
                            const bool cZm = conecta( 0, 0,-1);

                            // Emite una caja con sus 6 caras, cada una a
                            // doble winding para que GL_CULL_FACE no pueda
                            // descartar ninguna.
                            auto pushCaja = [&](float ax, float ay, float az,
                                                float bx_, float by_, float bz_) {
                                auto cara = [&](float p0x,float p0y,float p0z,
                                                float p1x,float p1y,float p1z,
                                                float p2x,float p2y,float p2z,
                                                float p3x,float p3y,float p3z) {
                                    const float PX[4]={p0x,p1x,p2x,p3x};
                                    const float PY[4]={p0y,p1y,p2y,p3y};
                                    const float PZ[4]={p0z,p1z,p2z,p3z};
                                    const float U[4] ={U0,U1,U1,U0};
                                    const float V[4] ={U0,U0,U1,U1};
                                    for (int i = 0; i < 4; ++i) {
                                        verts.push_back(wx+PX[i]);
                                        verts.push_back(wy+PY[i]);
                                        verts.push_back(wz+PZ[i]);
                                        cols.push_back(cr); cols.push_back(cg);
                                        cols.push_back(cb); cols.push_back(ca);
                                        uvCoords.push_back(U[i]);
                                        uvCoords.push_back(V[i]);
                                    }
                                    for (int i = 3; i >= 0; --i) {
                                        verts.push_back(wx+PX[i]);
                                        verts.push_back(wy+PY[i]);
                                        verts.push_back(wz+PZ[i]);
                                        cols.push_back(cr); cols.push_back(cg);
                                        cols.push_back(cb); cols.push_back(ca);
                                        uvCoords.push_back(U[i]);
                                        uvCoords.push_back(V[i]);
                                    }
                                };
                                cara(ax,ay,bz_, ax,ay,az, ax,by_,az, ax,by_,bz_);
                                cara(bx_,ay,az, bx_,ay,bz_, bx_,by_,bz_, bx_,by_,az);
                                cara(ax,ay,az, bx_,ay,az, bx_,by_,az, ax,by_,az);
                                cara(bx_,ay,bz_, ax,ay,bz_, ax,by_,bz_, bx_,by_,bz_);
                                cara(ax,by_,az, bx_,by_,az, bx_,by_,bz_, ax,by_,bz_);
                                cara(ax,ay,bz_, bx_,ay,bz_, bx_,ay,az, ax,ay,az);
                            };

                            // Nucleo central: siempre presente, de modo que
                            // una rama suelta sigue siendo un cubito visible.
                            pushCaja(n0, n0, n0, n1, n1, n1);

                            // Un brazo por cada conexion, hasta el borde.
                            if (cXm) pushCaja(E,  n0, n0, n0, n1, n1);
                            if (cXp) pushCaja(n1, n0, n0, 1.0f-E, n1, n1);
                            if (cYm) pushCaja(n0, E,  n0, n1, n0, n1);
                            if (cYp) pushCaja(n0, n1, n0, n1, 1.0f-E, n1);
                            if (cZm) pushCaja(n0, n0, E,  n1, n1, n0);
                            if (cZp) pushCaja(n0, n0, n1, n1, n1, 1.0f-E);

                            continue;   // no emitir las caras del cubo
                        }

                        // ============================================
                        // IXTLE (LECHUGUILLA): ROSETA DE HOJAS RIGIDAS
                        // ============================================
                        // El Agave lechuguilla no tiene tronco: las hojas
                        // salen TODAS del mismo punto, a ras de suelo, y se
                        // abren en abanico. Por eso no se dibuja como una
                        // cruz de hierba (dos planos fijos) sino como una
                        // ROSETA: N hojas repartidas alrededor del centro,
                        // cada una un prisma largo y estrecho que sale del
                        // cogollo y se inclina hacia fuera.
                        //
                        // MEDIDAS, de la planta real a pixeles.
                        // Roseta de 30-50 cm de alto por 30-60 de ancho, con
                        // hojas de 25-50 x 2.5-4 cm, lineares-lanceoladas.
                        // Con 1 bloque = 1 m = 16 px:
                        //     hoja  ~40 cm de largo -> 6.5 px
                        //     hoja  ~3 cm de ancho  -> 0.5 px (se deja 1,
                        //                              que es el minimo que
                        //                              se ve)
                        // Asi la mata entera ocupa poco mas de medio bloque
                        // de alto, que es lo que mide de verdad: una planta
                        // baja, no un arbusto.
                        //
                        // El numero de hojas (11-30 en la planta real) sale
                        // del hash de la posicion, de modo que cada mata es
                        // distinta y siempre la misma al recargar el chunk.
                        // ====================================================
                        // ⭐ EL AGUA SE DIBUJA A LA ALTURA DE SU NIVEL
                        // ====================================================
                        // BUG QUE ESTO CORRIGE: una celda con 1 octavo de agua
                        // se veia como un CUBO LLENO. El nivel existia, se
                        // guardaba y se simulaba, pero no se veia por ninguna
                        // parte: un charco de nivel 1 y un mar de nivel 8 se
                        // dibujaban exactamente igual.
                        //
                        // LA CAUSA: `esNivelParcial()` solo consulta la tabla
                        // de niveles del TERRENO (BlockType.h), y el agua con
                        // volumen no vive ahi -- vive en el espacio de bloques
                        // compuestos (`Compuesto::Agua`, familia FAM_AGUA).
                        // Asi que el agua nunca entraba en la rama de caja
                        // rebajada y caia al camino generico del cubo.
                        //
                        // ----------------------------------------------------
                        // POR QUE NO SE REUSA LA RAMA DE NIVELES
                        // ----------------------------------------------------
                        // Porque el agua es TRANSPARENTE, y eso lo cambia todo:
                        //
                        //   - Un nivel de tierra emite sus cuatro lados
                        //     siempre. Si el agua hiciera lo mismo, dentro de
                        //     un mar se verian las paredes internas de cada
                        //     celda: una reja azul flotando bajo el agua.
                        //     Aqui cada cara se emite SOLO si da a algo que no
                        //     es agua.
                        //
                        //   - La tapa de un nivel va a su altura y basta. La
                        //     del agua tiene que ir a la altura del NIVEL, y
                        //     ademas no dibujarse si encima hay mas agua --
                        //     seria una lamina intermedia dentro del liquido.
                        //
                        // El agua ya estaba marcada como transparente mas
                        // arriba (texturasTransparentes), asi que estos quads
                        // salen en el pase con blending sin tocar nada mas.
                        // (La rama que dibujaba aqui el agua con nivel se quito:
                        // ver la nota de arriba, "EL AGUA CON NIVEL YA NO ENTRA AQUI".)

                        // ============================================
                        // NIVELES: UNA CAJA MAS BAJA, SIN DEFORMAR
                        // ============================================
                        // El bloque ocupa solo su altura (3 a 13 px). La
                        // clave para que la textura NO se estire es que las
                        // UV verticales se recorten a esa misma fraccion: un
                        // bloque de 8 px enseña la MITAD de la imagen, no la
                        // imagen entera aplastada.
                        if (esNivelParcial(block) || esCeldaDeCapas(block)) {
                            // ⭐ UNA CELDA DE CAPAS SON VARIAS CAPAS
                            //
                            // Se dibuja igual que un nivel normal, una vez
                            // por capa: cada una con su material, y cada una
                            // empezando EXACTAMENTE donde acaba la de debajo.
                            // No queda aire en medio y nada flota.
                            //
                            // Vale para la mixta (2 capas) y para la pila
                            // (hasta 3): las dos se leen con capasDe(), asi
                            // que el mesher no distingue el formato. Un nivel
                            // normal es una sola capa.
                            const bool deCapas = esCeldaDeCapas(block);
                            const Capas capasCelda = deCapas ? capasDe(block)
                                                             : Capas{};
                            const int nCapas = deCapas ? capasCelda.n : 1;
                            int octavosDebajo = 0;   // suma de las capas ya dibujadas
                            for (int capa = 0; capa < nCapas; ++capa) {

                            // Material y franja vertical de ESTA capa
                            BlockType mat;
                            float yIni, yFin;
                            if (!deCapas) {
                                mat  = block;
                                // ========================================
                                // ⭐ EL TECHO DE HOJAS CUELGA, NO SE APOYA
                                // ========================================
                                // Todos los niveles crecen desde el SUELO de
                                // su celda. Para un techo eso esta al reves:
                                // una lamina de 3 px a ras de suelo es una
                                // ALFOMBRA, y lo que se quiere es un techo.
                                //
                                // Asi que esta familia -- y solo esta -- se
                                // pega a la cara de ARRIBA de la celda: la
                                // franja va de 16-h a 16 en vez de 0 a h.
                                //
                                // Con eso, apuntar al bloque de abajo y
                                // colocar el techo lo deja a la altura de la
                                // cabeza, que es donde tiene que estar.
                                //
                                // El resto del dibujado ya estaba preparado:
                                // la geometria sale de yIni/yFin, y la cara
                                // de ABAJO ya existe (se anadio justamente
                                // porque de techo se veia el cielo a traves).
                                // ⭐ SOLO LA VARIANTE COLGANTE.
                                //
                                // El techo tiene dos: `BLOCK_TECHO_HOJAS`
                                // cuelga y `BLOCK_TECHO_SUELO` se apoya. La
                                // segunda es la que se coloca cuando el
                                // jugador esta ENCIMA de la celda, y se
                                // dibuja como cualquier otro nivel.
                                if (esTechoColgante(block)) {
                                    yFin = 1.0f;
                                    yIni = 1.0f - alturaDe(block);
                                } else {
                                    yIni = 0.0f;
                                    yFin = alturaDe(block);
                                }
                            } else {
                                // ⭐ CADA CAPA, A SU ALTURA REAL.
                                //
                                // La franja va de donde acaban las capas de
                                // debajo hasta donde acaba esta, medido con
                                // la MISMA curva que la colision
                                // (alturaNivelPx sobre los octavos
                                // acumulados). Asi lo que se ve y lo que
                                // frena coinciden, y la frontera entre dos
                                // capas cae en el mismo pixel para las dos.
                                //
                                // Antes la capa de arriba de una mixta podia
                                // estirarse hasta el techo; ahora cada una
                                // lleva su altura y ninguna tapa a otra.
                                const Capa& cp = capasCelda.c[capa];
                                const int desde = octavosDebajo;
                                const int hasta = octavosDebajo + cp.octavos;
                                octavosDebajo = hasta;

                                yIni = (desde <= 0) ? 0.0f
                                     : (float)alturaNivelPx(desde) / 16.0f;
                                yFin = (hasta >= 8) ? 1.0f
                                     : (float)alturaNivelPx(hasta) / 16.0f;

                                // La capa de abajo se pide como su nivel (asi
                                // lo hacia la mixta) y las demas como el
                                // material entero: la textura es la misma, y
                                // con esto la mixta de siempre sale identica.
                                mat = (capa == 0 && admiteNiveles(cp.material) &&
                                       cp.octavos < 8)
                                    ? conNivel(cp.material, cp.octavos)
                                    : cp.material;
                            }
                            // ¿Hay otra capa encima, dentro de esta celda?
                            const bool hayCapaEncima = deCapas && capa + 1 < nCapas;
                            const float alto = yFin;
                            // Con el cesped de la GPU, los niveles de pasto tambien se pintan
                            // como tierra (las fibras van encima). Ver bVis en el greedy.
                            const BlockType matVis = (g_cespedActivo.load() &&
                                MataPasto::llevaMata((int)mat, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1))
                                ? BLOCK_DIRT : mat;
                            const GLuint texN =
                                texSegura(mat, 0);     // arriba, el pasto (capa de debajo de las fibras)
                            const GLuint texL =
                                texSegura(matVis, 2);

                            auto& vN = verticesByTexture[texL];
                            auto& cN = colorsByTexture[texL];
                            auto& uN = uvsByTexture[texL];

                            // LADOS: la V se recorta al alto real, asi que
                            // el pixel sigue siendo cuadrado.
                            // ⭐ LA MISMA LUZ QUE UN BLOQUE NORMAL
                            //
                            // Los bloques macizos se sombrean POR CARA: la de
                            // arriba a plena luz, la de abajo al 50% y los
                            // lados al 80% y 60%. Eso es lo que da el
                            // volumen; sin ello, un bloque se ve plano y
                            // "apagado" al lado de los demas.
                            //
                            // Los niveles se dibujaban con la luz uniforme de
                            // los sprites (que para una planta esta bien,
                            // porque no tiene caras claras), y por eso no
                            // encajaban con el terreno de alrededor.
                            //
                            // Son los mismos numeros que usa el greedy
                            // meshing en DIR_BRIGHT, para que un nivel y el
                            // bloque entero de al lado se vean igual.
                            // Los mismos valores que DIR_BRIGHT, para que
                            // un nivel y el bloque entero de al lado se vean
                            // exactamente igual.
                            constexpr float BRILLO_LADO   = 0.92f;
                            constexpr float BRILLO_ARRIBA = 1.0f;

                            // ⭐ LA LUZ SE TOMA DEL VECINO, NO DE LA PROPIA CELDA
                            //
                            // Aqui estaba el fallo de que los niveles salieran
                            // OSCUROS. La rama de sprites usa
                            // faceLightFactor(x,y,z, 0,0,0): la luz de la
                            // celda del PROPIO bloque. Para una planta eso es
                            // correcto -- es transparente al cielo, asi que su
                            // celda esta iluminada -- pero un nivel es SOLIDO:
                            // su celda tiene la luz baja de un bloque macizo, y
                            // por eso se veia en penumbra al lado del terreno.
                            //
                            // Los bloques normales toman la luz del vecino que
                            // hay AL OTRO LADO de cada cara, que es aire y esta
                            // iluminado. Se hace lo mismo:
                            //   la tapa   -> del bloque de encima
                            //   los lados -> del vecino de esa direccion
                            const float luzArriba =
                                faceLightFactor(x, y, z, 0, 1, 0);
                            // ⭐ EL TINTE DEL BIOMA EN LA TAPA (2026-12-15): como el greedy
                            // (Render::caraSeTine). Sin el, la tapa de un nivel de pasto salia
                            // gris verdosa y oscura al lado del pasto entero: "diferenciados",
                            // si, pero por un fallo, no por su forma.
                            float tR = 1.0f, tG = 1.0f, tB = 1.0f;
                            if (Render::caraSeTine(mat, 0)) {
                                tR = (float)tinteCol[x][z][0] / 255.0f;
                                tG = (float)tinteCol[x][z][1] / 255.0f;
                                tB = (float)tinteCol[x][z][2] / 255.0f;
                                if (matVis != mat) { tR *= 0.86f; tG *= 0.90f; tB *= 0.84f; }   // suelo de fibras, como el greedy
                            }
                            const float crA = clamp1(luzArriba * lightColorR) * tR;
                            const float cgA = clamp1(luzArriba * lightColorG) * tG;
                            const float cbA = clamp1(luzArriba * lightColorB) * tB;

                            auto lado = [&](float ax,float az,float bx,float bz,
                                            int dx, int dz){
                                // ⭐ CADA CARA MIRA A SU VECINO (2026-12-15). PEDIDO: "que el
                                // bloque completo o desnivel de bloque, se pegue, uniendose
                                // perfectamente pero que esten diferenciados, osea que ninguno
                                // tape o coma al otro". Antes las cuatro se emitian SIEMPRE:
                                // contra un bloque entero quedaban dentro de el, y contra otro
                                // nivel, dos caras en el mismo plano peleandose (z-fighting).
                                //   - contra un bloque opaco: no se ve, no se emite;
                                //   - contra un nivel o capas apoyado en el suelo: solo la
                                //     franja que ASOMA por encima de el.
                                const BlockType nb = getNeighborBlockCached(x, y, z, dx, 0, dz);
                                float yDesde = yIni;
                                if (isBlockOpaque(nb)) return;
                                if ((esNivelParcial(nb) || esCeldaDeCapas(nb)) && !esTechoColgante(nb)) {
                                    const float hv = alturaDe(nb);
                                    if (hv >= yFin - 0.001f) return;
                                    if (hv > yDesde) yDesde = hv;
                                }
                                const float yIni = yDesde;   // (sombra a proposito: el resto usa la recortada)
                                // Luz del vecino de ESTA cara: es aire, asi
                                // que esta iluminado como el resto del
                                // terreno.
                                const float lf =
                                    faceLightFactor(x, y, z, dx, 0, dz);
                                const float lr =
                                    clamp1(lf * lightColorR) * BRILLO_LADO;
                                const float lg =
                                    clamp1(lf * lightColorG) * BRILLO_LADO;
                                const float lb =
                                    clamp1(lf * lightColorB) * BRILLO_LADO;
                                const float PX4[4] = { ax, bx, bx, ax };
                                const float PZ4[4] = { az, bz, bz, az };
                                const float PY4[4] = { yIni, yIni, yFin, yFin };
                                const float U4[4]  = { U0, U1, U1, U0 };
                                // ⭐ LA TEXTURA SE RECORTA POR ARRIBA
                                //
                                // Un bloque de nivel 5 no es "la mitad de
                                // abajo de la textura estirada": es la capa
                                // de tierra que ha quedado, y lo que se ve de
                                // ella es su parte SUPERIOR -- la que toca el
                                // aire.
                                //
                                // Antes se tomaba desde U0 hacia arriba, que
                                // daba el trozo de abajo del dibujo. Ahora se
                                // toma desde el TOPE hacia abajo, de modo que
                                // el bloque enseña justo la franja alta de la
                                // imagen, con el pixel a su tamaño real.
                                // El recorte usa el GROSOR de esta capa, no su
                                // altura sobre el suelo: si no, el relleno de
                                // una celda mixta saldria con la textura
                                // estirada.
                                const float grosorCapa = yFin - yIni;
                                const float vTope = U1;
                                const float vBase = U1 - (U1 - U0) * grosorCapa;
                                const float V4[4]  = { vBase, vBase,
                                                       vTope, vTope };
                                for (int i = 0; i < 4; ++i) {
                                    vN.push_back(wx + PX4[i]);
                                    vN.push_back(wy + PY4[i]);
                                    vN.push_back(wz + PZ4[i]);
                                    cN.push_back(lr); cN.push_back(lg);
                                    cN.push_back(lb); cN.push_back(ca);
                                    uN.push_back(U4[i]); uN.push_back(V4[i]);
                                }
                            };
                            // ⭐ LOS EXTREMOS VAN AL REVES
                            //
                            // Con el orden anterior las CUATRO caras miraban
                            // hacia DENTRO del bloque: comprobado con el
                            // producto cruz, la normal apuntaba al centro en
                            // las cuatro. Con GL_CULL_FACE eso hace que se
                            // vea la cara de atras y desaparezca la de
                            // delante, que es justo el sintoma descrito.
                            //
                            // Intercambiando los extremos (a <-> b) el
                            // winding se invierte y cada cara mira ya hacia
                            // fuera.
                            lado(1.0f, 0.0f, 0.0f, 0.0f,  0, -1);   // -Z
                            lado(0.0f, 1.0f, 1.0f, 1.0f,  0,  1);   // +Z
                            lado(0.0f, 0.0f, 0.0f, 1.0f, -1,  0);   // -X
                            lado(1.0f, 1.0f, 1.0f, 0.0f,  1,  0);   // +X

                            // TAPA: la cara de arriba, con su textura propia
                            // (la del pasto es distinta de la del lado).
                            //
                            // Solo la capa de ARRIBA la enseña: la tapa de
                            // una capa interior queda pegada al suelo de la
                            // siguiente y no se ve desde ningun lado.
                            // (Con un bloque opaco pegado encima, la tapa queda dentro: fuera.)
                            const bool tapaTapada = alto >= 0.999f &&
                                isBlockOpaque(getNeighborBlockCached(x, y, z, 0, 1, 0));
                            if (!hayCapaEncima && !tapaTapada) {
                            auto& vT = verticesByTexture[texN];
                            auto& cT = colorsByTexture[texN];
                            auto& uT = uvsByTexture[texN];
                            const float TX[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                            const float TZ[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                            const float TU[4] = { U0, U0, U1, U1 };
                            const float TV[4] = { U0, U1, U1, U0 };
                            for (int i = 0; i < 4; ++i) {
                                vT.push_back(wx + TX[i]);
                                vT.push_back(wy + alto);
                                vT.push_back(wz + TZ[i]);
                                cT.push_back(crA * BRILLO_ARRIBA);
                                cT.push_back(cgA * BRILLO_ARRIBA);
                                cT.push_back(cbA * BRILLO_ARRIBA);
                                cT.push_back(ca);
                                uT.push_back(TU[i]); uT.push_back(TV[i]);
                            }
                            }

                            // ================================================
                            // ⭐ LA CARA DE ABAJO
                            // ================================================
                            // Un nivel se dibujaba SIN suelo: solo los lados y
                            // la tapa. Mientras esta en el suelo da igual --
                            // nadie ve por debajo -- pero puesto de TECHO se
                            // veia hueco: se miraba hacia arriba y a traves de
                            // la capa se veia el cielo.
                            //
                            // Ahora se cierra por abajo, y el nivel se
                            // comporta como un bloque de verdad SIN perder su
                            // forma: sigue midiendo su alto real, solo que ya
                            // no es una cascara abierta.
                            //
                            // Solo se emite si se puede VER, que es cuando el
                            // bloque de abajo no la tapa. Si hay terreno
                            // macizo debajo, esta cara no se ve nunca y
                            // emitirla seria gastar vertices para nada -- el
                            // caso normal de un nivel apoyado en el suelo.
                            {
                                const BlockType debajo =
                                    getNeighborBlockCached(x, y, z, 0, -1, 0);

                                // Se ve si abajo hay hueco, o algo que no tapa
                                // (otro nivel parcial, una planta, agua).
                                const bool seVe = (debajo == BLOCK_AIR) ||
                                                  !isBlockOpaque(debajo);

                                // Y en una celda de capas, solo la de ABAJO
                                // enseña su suelo: el de las demas lo tapa
                                // la capa que tienen debajo.
                                const bool tapadaPorLaOtraCapa =
                                    (deCapas && capa > 0);

                                if (seVe && !tapadaPorLaOtraCapa) {
                                    // La luz sale del vecino de ABAJO, igual
                                    // que hacen los bloques macizos.
                                    const float luzAbajo =
                                        faceLightFactor(x, y, z, 0, -1, 0);

                                    // 0.5 es lo que usa DIR_BRIGHT para la
                                    // cara inferior: sin esto, el suelo de la
                                    // capa saldria tan claro como su tapa y
                                    // el bloque se veria plano.
                                    constexpr float BRILLO_ABAJO = 0.5f;
                                    const float crB = clamp1(luzAbajo * lightColorR) * BRILLO_ABAJO;
                                    const float cgB = clamp1(luzAbajo * lightColorG) * BRILLO_ABAJO;
                                    const float cbB = clamp1(luzAbajo * lightColorB) * BRILLO_ABAJO;

                                    // (La de ABAJO del material: la tierra, no la tapa de
                                    // pasto. MEDIDO: eran los cuadros verde oscuro "flotando"
                                    // de la captura, vistos por el hueco entre dos niveles.)
                                    const GLuint texB = texSegura(matVis, 1);
                                    auto& vB = verticesByTexture[texB];
                                    auto& cB = colorsByTexture[texB];
                                    auto& uB = uvsByTexture[texB];

                                    // Orden INVERSO al de la tapa: mirando
                                    // hacia abajo, para que el culling no se
                                    // la coma.
                                    const float BX[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
                                    const float BZ[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                                    const float BU[4] = { U0, U1, U1, U0 };
                                    const float BV[4] = { U0, U0, U1, U1 };

                                    for (int i = 0; i < 4; ++i) {
                                        vB.push_back(wx + BX[i]);
                                        vB.push_back(wy + yIni);
                                        vB.push_back(wz + BZ[i]);
                                        cB.push_back(crB);
                                        cB.push_back(cgB);
                                        cB.push_back(cbB);
                                        cB.push_back(ca);
                                        uB.push_back(BU[i]); uB.push_back(BV[i]);
                                    }
                                }
                            }

                            }   // fin del bucle de capas (celda mixta)

                            continue;   // no emitir las caras del cubo
                        }

                        // ============================================
                        // PEDAZOS DE PIEDRA: MILES DE DISPOSICIONES
                        // ============================================
                        // Un montoncito de guijarros esparcidos por el
                        // suelo. Cada bloque saca SU disposicion de un hash
                        // de la posicion, asi que no hay dos iguales y no
                        // cuesta ni un byte: la forma no se guarda, se
                        // deduce.
                        //
                        // Cuantas variantes salen, contando de verdad:
                        //     3 a 6 piedras            4 opciones
                        //     x 8 posiciones cada una  (rejilla 3x3 sin
                        //                               el centro)
                        //     x 4 alturas
                        //     x 4 anchos
                        //     x 8 giros
                        // Con 5 piedras eso ya son 4 * (8*4*4*8)^5
                        // combinaciones: muy por encima de los miles
                        // pedidos, y todas con los MISMOS colores porque
                        // todas usan la misma textura sin teñir.
                        if (esGuijarro(block)) {
                            constexpr float PXL = 1.0f / 16.0f;
                            constexpr float EPS = 0.0005f;

                            // ⭐ SE POSAN SOBRE LO QUE HAYA DEBAJO
                            //
                            // Si el bloque de abajo es una capa parcial -- una
                            // tierra de 8 px, por ejemplo -- el guijarro tiene
                            // que apoyarse EN SU CARA DE ARRIBA, no en el
                            // suelo del voxel: si no, queda flotando con un
                            // hueco debajo.
                            //
                            // Se resta 1 al voxel porque el guijarro esta en
                            // el bloque de encima del suelo.
                            float apoyo = 0.0f;
                            {
                                const BlockType abajo =
                                    getNeighborBlockCached(x, y, z, 0, -1, 0);
                                if (esNivelParcial(abajo)) {
                                    // La capa de abajo llega hasta aqui; el
                                    // guijarro empieza justo donde ella acaba,
                                    // que en coordenadas de ESTE voxel es un
                                    // valor negativo.
                                    apoyo = alturaDe(abajo) - 1.0f;
                                }
                            }

                            unsigned hp = (unsigned)((int)wx * 73856093)
                                        ^ (unsigned)((int)wy * 19349663)
                                        ^ (unsigned)((int)wz * 83492791);
                            hp ^= hp >> 13; hp *= 1274126177u; hp ^= hp >> 16;
                            auto mez = [&](unsigned sal) {
                                unsigned v = hp ^ (sal * 2654435761u);
                                v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                                v *= 3266489917u; v ^= v >> 16;
                                return v;
                            };

                            // ⭐ CUANTAS PIEZAS: las MISMAS que da al romperlo
                            // (SueltoEnSuelo.h). PEDIDO: "si se ven 3, le dara 3".
                            const bool sonPalos = (block == BLOCK_PALOS_SUELO);
                            const int nPiedras = Suelto::cuantos(sonPalos, (int)wx, (int)wy, (int)wz);

                            // Las ocho casillas de una rejilla 3x3 sin el
                            // centro: reparte los cantos sin amontonarlos.
                            static const float CX[8] = {
                                0.22f, 0.50f, 0.78f, 0.22f,
                                0.78f, 0.22f, 0.50f, 0.78f };
                            static const float CZ[8] = {
                                0.22f, 0.22f, 0.22f, 0.50f,
                                0.50f, 0.78f, 0.78f, 0.78f };

                            const GLuint texP = texture;
                            auto& vP = verticesByTexture[texP];
                            auto& cP = colorsByTexture[texP];
                            auto& uP = uvsByTexture[texP];

                            // Un canto: caja achatada, mas ancha que alta,
                            // como el monton de la textura (14 x 9 px).
                            // `largo` (opcional): una caja alargada -- el palo. `subir`: para que
                            // un palo cruzado sobre otro no se funda con el.
                            auto canto = [&](float cx, float cz, float ancho,
                                             float alto, float giro,
                                             unsigned semillaCara, float largo = -1.0f, float subir = 0.0f) {
                                const float co = cosf(giro), si = sinf(giro);
                                const float h = ancho * 0.5f;
                                const float hl = (largo > 0.0f ? largo : ancho) * 0.5f;

                                // SEIS CELDAS DISTINTAS de la rejilla 3x3.
                                // Se barajan las nueve y se toman las seis
                                // primeras, de modo que NINGUNA cara repite
                                // el trozo de otra.
                                int baraja[9] = {0,1,2,3,4,5,6,7,8};
                                unsigned r = semillaCara | 1u;
                                for (int i = 8; i > 0; --i) {
                                    r ^= r << 13; r ^= r >> 17; r ^= r << 5;
                                    const int j = (int)(r % (unsigned)(i + 1));
                                    const int t = baraja[i];
                                    baraja[i] = baraja[j];
                                    baraja[j] = t;
                                }
                                const int* celdaCara = baraja;

                                // Cuatro esquinas giradas en el plano del
                                // suelo: el giro es lo que hace que dos
                                // cantos del mismo tamaño no se vean igual.
                                const float ex[4] = { -hl, hl, hl, -hl };
                                const float ez[4] = { -h, -h, h, h };
                                float px_[4], pz_[4];
                                for (int i = 0; i < 4; ++i) {
                                    px_[i] = cx + ex[i]*co - ez[i]*si;
                                    pz_[i] = cz + ex[i]*si + ez[i]*co;
                                }

                                const float y0 = apoyo + EPS + subir;
                                const float y1 = apoyo + EPS + subir + alto;

                                // Emite un quad con la textura entera.
                                // NINGUNA CARA SE PIERDE.
                                // El mundo se dibuja con GL_CULL_FACE, que
                                // descarta el quad cuyo winding no coincide
                                // con el sentido esperado. La tapa se emite
                                // en sentido antihorario vista desde arriba
                                // y el fondo al reves (ver la llamada), que
                                // es el orden que OpenGL espera para que las
                                // dos se vean.
                                //
                                // Se emite UNA vez por cara, no dos: los
                                // guijarros salen en el 4% de las columnas
                                // del mundo y duplicar sus triangulos se
                                // notaba en los FPS (medido: -7 de media).
                                // ⭐ CADA CARA, UN TROZO DISTINTO
                                //
                                // Antes las seis caras usaban la textura
                                // ENTERA (U0..U1), asi que lo que estuviera
                                // dibujado -- la mancha blanca del pedernal,
                                // por ejemplo -- salia repetido seis veces y
                                // el canto parecia un calco de si mismo.
                                //
                                // Ahora la imagen se reparte en una rejilla
                                // de 3x3 y cada cara toma UNA celda distinta,
                                // elegida por el hash del canto. Asi ninguna
                                // cara repite el trozo de otra, y como la
                                // celda es cuadrada la textura tampoco se
                                // estira.
                                const float PASO = (U1 - U0) / 3.0f;
                                auto trozo = [&](int celda, float* uu, float* vv) {
                                    const int cx3 = celda % 3, cy3 = (celda / 3) % 3;
                                    const float u0c = U0 + (float)cx3 * PASO;
                                    const float v0c = U0 + (float)cy3 * PASO;
                                    uu[0] = u0c;        vv[0] = v0c;
                                    uu[1] = u0c + PASO; vv[1] = v0c;
                                    uu[2] = u0c + PASO; vv[2] = v0c + PASO;
                                    uu[3] = u0c;        vv[3] = v0c + PASO;
                                };

                                auto cara = [&](int a,int b,int c,int d,
                                                bool arriba) {
                                    const float QX[4] = { px_[a],px_[b],px_[c],px_[d] };
                                    const float QZ[4] = { pz_[a],pz_[b],pz_[c],pz_[d] };
                                    float U_[4], V_[4];
                                    trozo(arriba ? celdaCara[0] : celdaCara[1],
                                          U_, V_);
                                    const float yy = arriba ? y1 : y0;
                                    for (int i = 0; i < 4; ++i) {
                                        vP.push_back(wx + QX[i]);
                                        vP.push_back(wy + yy);
                                        vP.push_back(wz + QZ[i]);
                                        cP.push_back(cr); cP.push_back(cg);
                                        cP.push_back(cb); cP.push_back(ca);
                                        uP.push_back(U_[i]);
                                        uP.push_back(V_[i]);
                                    }
                                };

                                // Tapa y fondo.
                                //
                                // EL ORDEN VA INVERTIDO respecto al que
                                // parece natural, y hay una razon medida: el
                                // mundo se dibuja con GL_CULL_FACE(GL_BACK) y
                                // GL_FRONT_FACE(GL_CCW), asi que OpenGL solo
                                // pinta el triangulo cuyo recorrido se ve
                                // ANTIHORARIO desde el ojo.
                                //
                                // Los cuatro vertices base del canto se
                                // recorren en sentido horario visto desde
                                // arriba, de modo que con el orden directo
                                // las SEIS caras salian descartadas desde
                                // fuera: se veian solo las de dentro, que es
                                // justo el sintoma que habia.
                                cara(3,2,1,0,true);
                                cara(0,1,2,3,false);

                                // Los cuatro costados: dan el volumen 3D.
                                for (int e = 0; e < 4; ++e) {
                                    // Mismo motivo que la tapa: el costado
                                    // se recorre de b hacia a para que su
                                    // cara visible sea la EXTERIOR.
                                    const int a = (e+1) & 3, b = e;
                                    const float LX[4] = { px_[a],px_[b],px_[b],px_[a] };
                                    const float LZ[4] = { pz_[a],pz_[b],pz_[b],pz_[a] };
                                    const float LY[4] = { y0,y0,y1,y1 };
                                    // Cada costado, su propia celda.
                                    float U_[4], V_[4];
                                    trozo(celdaCara[2 + e], U_, V_);
                                    for (int i = 0; i < 4; ++i) {
                                        vP.push_back(wx + LX[i]);
                                        vP.push_back(wy + LY[i]);
                                        vP.push_back(wz + LZ[i]);
                                        cP.push_back(cr); cP.push_back(cg);
                                        cP.push_back(cb); cP.push_back(ca);
                                        uP.push_back(U_[i]);
                                        uP.push_back(V_[i]);
                                    }
                                }
                            };

                            // Reparte los cantos por casillas distintas: se
                            // recorre la rejilla desde un punto de arranque
                            // que tambien sale del hash.
                            // ⭐ LOS PALOS: ramas secas tumbadas, de 55 a 95 cm,
                            // cruzadas al azar; cada una un poco mas arriba que
                            // la anterior para que al cruzarse no se fundan.
                            if (sonPalos) {
                                for (int i = 0; i < nPiedras; ++i) {
                                    const unsigned m = mez(300u + (unsigned)i);
                                    const float largo = 0.55f + 0.40f * (float)(m % 1000u) / 1000.0f;
                                    const float grueso = (1.3f + (float)((m >> 10) % 3u) * 0.35f) * PXL;
                                    const float giro = (float)((m >> 12) % 64u) * 0.0490874f;   // 64 giros
                                    const float cx = 0.5f + ((float)((m >> 18) % 9u) - 4.0f) * 0.035f;
                                    const float cz = 0.5f + ((float)((m >> 22) % 9u) - 4.0f) * 0.035f;
                                    canto(cx, cz, grueso, grueso, giro, m ^ 0x51A7u, largo, (float)i * grueso * 0.8f);
                                }
                                continue;   // no emitir las caras del cubo
                            }

                            const unsigned inicio = mez(2) % 8u;
                            for (int i = 0; i < nPiedras; ++i) {
                                const int casilla = (int)((inicio + i) % 8u);
                                const unsigned m = mez(100u + (unsigned)i);

                                // Tamaño: de 3 a 6 px de ancho y de 2 a 5
                                // de alto. Achatados, como guijarros.
                                const float ancho = (3.0f + (float)(m % 4u)) * PXL;
                                const float alto  = (2.0f + (float)((m >> 4) % 4u)) * PXL;
                                const float giro  = (float)((m >> 8) % 8u) *
                                                    0.3926991f;   // 8 giros

                                // Desplazamiento fino dentro de su casilla,
                                // para que no queden en cuadricula.
                                const float dx = ((float)((m >> 12) % 5u) - 2.0f) * PXL * 0.5f;
                                const float dz = ((float)((m >> 16) % 5u) - 2.0f) * PXL * 0.5f;

                                canto(CX[casilla] + dx, CZ[casilla] + dz,
                                      ancho, alto, giro, m ^ 0x9E3779B9u);
                            }

                            continue;   // no emitir las caras del cubo
                        }

                        // ============================================
                        // IXTLE: LA ROSETA DE LA LECHUGUILLA
                        // ============================================
                        // Tres piezas con tres papeles distintos, cada una
                        // con su textura:
                        //
                        //   TALLO   el SUELO de la mata. Es un bloque macizo
                        //           (su textura es opaca al 100%), no un
                        //           sprite: de el arranca la planta.
                        //   HOJA    el cuerpo de la hoja. Crece desde FUERA
                        //           y se enrolla hacia el centro.
                        //   PUNTA   el remate en espina. Su textura acaba en
                        //           triangulo, asi que siempre va arriba del
                        //           todo, cerrando la hoja.
                        //
                        // El TALLO no pasa por aqui: al ser bloque completo
                        // lo dibuja la pasada normal del mesher, con sus seis
                        // caras y su greedy meshing.
                        // ============================================
                        // CELDA COMPARTIDA: SE DIBUJAN LAS DOS PIEZAS
                        // ============================================
                        // La acompanante va en su esquina, con su propia
                        // textura, y ocupa justo la caja que el raycast usa
                        // para seleccionarla: lo que se ve es lo que se toca.
                        //
                        // Despues NO se hace `continue`: se deja seguir para
                        // que el mismo bloque dibuje tambien la roseta del
                        // ixtle, que es la otra pieza de la pareja.
                        if (esCompartido(block)) {
                            const BlockType acomp = piezaSegunda(block);
                            const GLuint texA =
                                texSegura(acomp, 0);
                            if (texA != 0) {
                                float ax0, ay0, az0, ax1, ay1, az1;
                                cajaDePieza(block, true,
                                            ax0, ay0, az0, ax1, ay1, az1);

                                auto& vA = verticesByTexture[texA];
                                auto& cA = colorsByTexture[texA];
                                auto& uA = uvsByTexture[texA];

                                // Cruz de dos quads: es una planta pequena,
                                // no hace falta volumen.
                                auto quad = [&](float x0,float z0,
                                                float x1,float z1) {
                                    const float PX2[8] = { x0,x1,x1,x0,
                                                           x0,x1,x1,x0 };
                                    const float PZ2[8] = { z0,z1,z1,z0,
                                                           z0,z1,z1,z0 };
                                    const float PY2[8] = { ay0,ay0,ay1,ay1,
                                                           ay1,ay1,ay0,ay0 };
                                    const float UU[8] = { U0,U1,U1,U0,
                                                          U0,U1,U1,U0 };
                                    const float VV[8] = { U0,U0,U1,U1,
                                                          U1,U1,U0,U0 };
                                    for (int i = 0; i < 8; ++i) {
                                        vA.push_back(wx + PX2[i]);
                                        vA.push_back(wy + PY2[i]);
                                        vA.push_back(wz + PZ2[i]);
                                        cA.push_back(cr); cA.push_back(cg);
                                        cA.push_back(cb); cA.push_back(ca);
                                        uA.push_back(UU[i]);
                                        uA.push_back(VV[i]);
                                    }
                                };
                                quad(ax0, az0, ax1, az1);
                                quad(ax0, az1, ax1, az0);
                            }
                        }

                        // ============================================
                        // IXTLE VIEJO: SE RETIRA DEL MUNDO
                        // ============================================
                        // Los mundos jugados antes de quitar el maguey tienen
                        // estas matas guardadas en sus chunks. Ya no hay
                        // modelo que las dibuje, asi que dejarlas produciria
                        // bloques INVISIBLES CON COLISION -- peor que no
                        // tenerlas.
                        //
                        // Se borran al mallar, que es cuando se sabe que el
                        // bloque existe y esta cargado. Pasa una sola vez por
                        // mata y el chunk queda limpio al guardarse.
                        if (esIxtleHoja(block) ||
                            block == BLOCK_IXTLE_PUNTA ||
                            esCompartido(block)) {
                            chunk->setBlock(x, y, z, BLOCK_AIR);
                            chunk->needsRebuild = true;
                            continue;   // no emitir las caras del cubo
                        }

                        // ============================================
                        // TIRAS Y BABA: LOSA TUMBADA MIRANDO AL SUR
                        // ============================================
                        // No son hierba: son piezas de cocina apoyadas en el
                        // suelo. Se dibujan como una losa fina y horizontal,
                        // con la textura de frente hacia el POLO SUR (-Z),
                        // que es la cara por la que se leen.
                        //
                        // La losa es plana a proposito: unas tiras cortadas o
                        // un charco de baba no tienen volumen, estan echados
                        // sobre la superficie.
                        //
                        // ⭐⭐ Y LA PENCA SUELTA, CUANDO ESTA EN EL SUELO.
                        //
                        // Se pidio que la penca tirada tenga ESTA MISMA FORMA
                        // --la losa plana-- pero con SU textura (la de la
                        // penca de Castilla, que ya usa: ver getBlockTexture).
                        //
                        // Reusar esta rama en vez de copiar la geometria es lo
                        // que garantiza que las dos piezas se vean igual de
                        // planas: si se duplicara, en cuanto alguien tocara una
                        // las dos dejarian de coincidir. Es el mismo error que
                        // ya produjo tres bugs en esta sesion (la caja de la
                        // caida contra la de reposo, las dos listas de "suelo
                        // firme", y la precarga de tunas contra el mesher).
                        //
                        // ⚠️ SOLO EN EL SUELO. La penca que crece EN LA MATA
                        // sigue con su caja adaptativa de siempre, que es la
                        // que le permite soldarse con el tallo y las vecinas.
                        // Esta rama es para la pieza CORTADA que el jugador
                        // deja caer, que es otra cosa.
                        //
                        // "En el suelo" se decide con nopalTieneApoyo, la misma
                        // funcion que usan la colocacion y el mesher para lo
                        // mismo. Acepta los NIVELES parciales, asi que la penca
                        // se tumba igual sobre media losa -- que es lo que se
                        // pidio ("en bloques/niveles de todos los bloques").
                        // ⚠️ Y SOLO SI LA PUSO EL JUGADOR. La penca que nace
                        // de un nopal esta pegada a la planta y conserva su
                        // forma de siempre -- se distingue por eso, no por el
                        // ID, que es el mismo en las dos. Ver
                        // pencaPuestaPorJugador.
                        const bool pencaEnSuelo = pencaPuestaPorJugador(
                            block,
                            [&](int dx, int dy, int dz) {
                                return getNeighborBlockCached(x, y, z,
                                                              dx, dy, dz);
                            });

                        if (block == BLOCK_NOPAL_TIRAS ||
                            block == BLOCK_NOPAL_SIN_BABA ||
                            block == BLOCK_NOPAL_BABA ||
                            pencaEnSuelo) {
                            constexpr float EPS = 0.0005f;
                            // 3 px de alto: lo justo para que se vea el canto.
                            // La penca entera es algo mas gruesa que unas tiras
                            // cortadas, pero sigue siendo una lamina.
                            const float ALTO = pencaEnSuelo ? (5.0f / 16.0f)
                                                            : (3.0f / 16.0f);
                            // Deja un margen para que no toque el borde del
                            // voxel y pelee con el bloque de al lado.
                            constexpr float M = 1.0f / 16.0f;

                            // ⭐ SOBRE UN NIVEL PARCIAL, LA LOSA BAJA CON EL.
                            //
                            // Media losa llega a 0.5, no a 1.0. Sin esto la
                            // pieza se dibuja pegada al suelo de SU voxel y
                            // queda flotando medio bloque por encima del nivel
                            // que deberia estar pisando.
                            //
                            // Es el mismo ajuste que ya hacen los guijarros.
                            float baja = 0.0f;
                            {
                                const BlockType abajoLosa =
                                    getNeighborBlockCached(x, y, z, 0, -1, 0);
                                if (esNivelParcial(abajoLosa))
                                    baja = 1.0f - alturaDe(abajoLosa);
                            }

                            const float x0 = M,        x1 = 1.0f - M;
                            const float y0 = EPS - baja, y1 = EPS + ALTO - baja;
                            const float z0 = M,        z1 = 1.0f - M;

                            auto cara = [&](float ax,float ay,float az,
                                            float bx_,float by_,float bz_,
                                            float cx_,float cy_,float cz_,
                                            float dx_,float dy_,float dz_) {
                                const float PX[4] = { ax, bx_, cx_, dx_ };
                                const float PY[4] = { ay, by_, cy_, dy_ };
                                const float PZ[4] = { az, bz_, cz_, dz_ };
                                const float U[4]  = { U0, U1, U1, U0 };
                                const float V[4]  = { U0, U0, U1, U1 };
                                for (int i = 0; i < 4; ++i) {
                                    verts.push_back(wx+PX[i]);
                                    verts.push_back(wy+PY[i]);
                                    verts.push_back(wz+PZ[i]);
                                    cols.push_back(cr); cols.push_back(cg);
                                    cols.push_back(cb); cols.push_back(ca);
                                    uvCoords.push_back(U[i]);
                                    uvCoords.push_back(V[i]);
                                }
                                for (int i = 3; i >= 0; --i) {
                                    verts.push_back(wx+PX[i]);
                                    verts.push_back(wy+PY[i]);
                                    verts.push_back(wz+PZ[i]);
                                    cols.push_back(cr); cols.push_back(cg);
                                    cols.push_back(cb); cols.push_back(ca);
                                    uvCoords.push_back(U[i]);
                                    uvCoords.push_back(V[i]);
                                }
                            };

                            // Las seis caras de la losa. La de ARRIBA y la del
                            // SUR llevan la textura de frente, que son las dos
                            // por las que se mira una pieza tumbada.
                            cara(x0,y1,z0, x1,y1,z0, x1,y1,z1, x0,y1,z1); // +Y
                            cara(x0,y0,z1, x1,y0,z1, x1,y0,z0, x0,y0,z0); // -Y
                            cara(x0,y0,z0, x1,y0,z0, x1,y1,z0, x0,y1,z0); // -Z sur
                            cara(x1,y0,z1, x0,y0,z1, x0,y1,z1, x1,y1,z1); // +Z
                            cara(x0,y0,z1, x0,y0,z0, x0,y1,z0, x0,y1,z1); // -X
                            cara(x1,y0,z0, x1,y0,z1, x1,y1,z1, x1,y1,z0); // +X

                            continue;   // no emitir las caras del cubo
                        }

                        // ⭐ EL NOPAL COMPUESTO ENTRA POR AQUI TAMBIEN.
                        //
                        // `esCladodio` solo reconoce los IDs del enum. Un
                        // bloque de FAM_NOPAL vive en el rango compuesto, asi
                        // que sin este termino se iria al camino generico del
                        // cubo y la mata no se dibujaria nunca. Dentro hay una
                        // rama propia para el (busca "LA MATA: LAS PENCAS
                        // EXTRA").
                        // ⭐ LA PENCA COLOCADA NO SE MALLA: se dibuja aparte,
                        // con el modelo 3D del item (ver g_pencasPuestas y
                        // "LAS PENCAS DE NOPAL COLOCADAS" en el bucle principal).
                        // (Las cuatro piezas posadas: nopal de Castilla, penca
                        // de nopal y pencas de maguey. Ver esItemPosado.)
                        if (esItemPosado(block)) continue;

                        if (esCladodio(block) ||
                            esNopalDeCastilla(block) ||
                            block == BLOCK_NOPAL_MOJADO ||
                            Compuesto::Nopal::esNopal(block) ||
                            esTuna(block)) {
                            // ============================================
                            // CLADODIO Y FRUTO: CAJA ADAPTATIVA
                            // ============================================
                            // NO es una cruz como la hierba: la penca es un
                            // volumen. Se dibuja como una CAJA con sus SEIS
                            // caras, cada una emitida por separado y con su
                            // normal correcta.
                            //
                            // Antes las caras salian de pushQuad(), que emite
                            // un quad vertical A DOBLE CARA y siempre de la
                            // base al techo del voxel. Eso tenia dos
                            // consecuencias malas: la caja no tenia tapa ni
                            // fondo (se veia hueca por arriba) y las caras
                            // laterales compartian vertices con su gemela
                            // invertida, de modo que segun el angulo una de
                            // ellas ganaba el z-fight y la otra desaparecia:
                            // ese era el bug de "la cara norte sin textura".
                            //
                            // Ahora cada cara es un quad UNICO con su
                            // orientacion, y la caja se recorta contra los
                            // SEIS vecinos: crece hasta el borde por el lado
                            // donde la planta continua, y la cara interior de
                            // esa union no se dibuja. De ahi salen las formas
                            // (losa vertical, losa horizontal, bloque
                            // achatado, L, T...) sin codigo especial para
                            // cada una: son consecuencia de que vecinos hay.
                            const NopalForma nf = calcularFormaNopalCon(
                                [&](int dx, int dy, int dz) {
                                    return getNeighborBlockCached(x, y, z,
                                                                  dx, dy, dz);
                                },
                                (int)wx, (int)wy, (int)wz, block);

                            // Limites de la caja en el voxel. Cada eje se
                            // estira al borde si hay continuacion por ese
                            // lado; si no, se queda en el grosor de la penca.
                            // ⭐ NUNCA TOCAR EL BORDE EXACTO DEL VOXEL
                            //
                            // Al estirar la caja hasta 0.0 / 1.0 por el lado
                            // conectado, sus caras quedaban EN EL MISMO PLANO
                            // que las del bloque vecino. Dos superficies
                            // coplanares compiten en el depth buffer y el
                            // resultado depende del angulo de camara: por eso
                            // "al mirar desde arriba desaparece la cara norte"
                            // y "de lado se pierden este/norte/sur". Eso es
                            // z-fighting, no un problema de winding.
                            //
                            // Con vecinos a AMBOS lados de un eje la caja
                            // llegaba a ocupar el voxel entero (medido:
                            // X[0..1] Z[0..1]) y el sintoma se veia siempre.
                            //
                            // Se deja un margen minusculo: la union sigue
                            // viendose continua (media milesima de bloque es
                            // invisible) pero ya no hay dos planos peleando.
                            constexpr float EPS = 0.0005f;

                            // ⭐ LA PENCA SUELTA USA SU CAJA TAL CUAL.
                            //
                            // Este estirado a los bordes del voxel existe para
                            // los cladodios de una MATA, que tienen que
                            // soldarse con sus vecinos.
                            //
                            // Una penca TIRADA EN EL SUELO esta caida y
                            // conserva su silueta (ver `pencaCaida`). Si aqui
                            // se estirara igualmente, la losa plana volveria a
                            // crecer hasta el voxel entero -- que es el
                            // "se estira" que se reporto, entrando por la
                            // ultima puerta que quedaba abierta.
                            //
                            // Es la misma regla que ya siguen las TIRAS de
                            // nopal: su caja es su forma, sin ajustes.
                            // Solo la que puso el jugador: la de la mata SI
                            // tiene que estirarse hacia sus vecinas, que es
                            // lo que suelda la planta sin costuras.
                            const bool sueltaTirada = pencaEnSuelo;

                            float bx0 = (nf.uneXm && !sueltaTirada) ? EPS        : nf.minX;
                            float bx1 = (nf.uneXp && !sueltaTirada) ? 1.0f - EPS : nf.maxX;
                            float by0 = (nf.uneAbajo  && !sueltaTirada) ? EPS        : nf.minY;
                            float by1 = (nf.uneArriba && !sueltaTirada) ? 1.0f - EPS : nf.maxY;
                            float bz0 = (nf.uneZm && !sueltaTirada) ? EPS        : nf.minZ;
                            float bz1 = (nf.uneZp && !sueltaTirada) ? 1.0f - EPS : nf.maxZ;

                            // La PENCA conserva su forma de penca: es una
                            // pieza de la planta, no el fruto. La tuna se
                            // dibuja aparte, encima de ella.

                            // Emite UNA cara de la caja, con sus 4 vertices en
                            // el orden que le da la normal correcta.
                            // Emite UNA cara de la caja... y su gemela con el
                            // orden de vertices INVERTIDO.
                            //
                            // POR QUE A DOBLE CARA: el render del mundo tiene
                            // GL_CULL_FACE activo, asi que OpenGL DESCARTA
                            // ENTERO cualquier quad cuyo winding no coincida
                            // con el sentido esperado. Basta equivocarse en el
                            // orden de una cara para que esa cara desaparezca
                            // por completo: es exactamente el sintoma de "no
                            // renderiza sus caras".
                            //
                            // Emitiendo las dos versiones, la cara se ve
                            // SIEMPRE, mire el jugador desde donde mire y sin
                            // depender de acertar el winding en las seis. El
                            // coste es el doble de triangulos en una planta
                            // pequena, que es irrelevante, y a cambio el
                            // resultado es robusto: no puede volver a faltar
                            // una cara.
                            // `texCara` permite que UNA cara concreta use otra
                            // textura distinta a la del resto del bloque: es
                            // lo que hace que la marca de union con el
                            // cladodio se vea SOLO en el lado por el que de
                            // verdad conecta, y no envuelva la penca entera.
                            // `zoom` recorta las UV hacia el centro de la
                            // textura. Sirve para las TUNAS: su dibujo es
                            // redondo sobre fondo transparente, asi que
                            // mapeando la imagen entera las cuatro esquinas
                            // vacias se veian como AGUJEROS en el fruto.
                            // Muestreando solo la zona opaca del centro, la
                            // caja queda maciza.
                            float uvZoom = 0.0f;

                            // ================================================
                            // ⭐ EL CUERPO UTIL DE LA RODAJA, PARA LA UV
                            // ================================================
                            // Que trozo del voxel ocupa de verdad la pieza que
                            // se esta emitiendo, en 0..1. Lo publica la rodaja
                            // de la penca antes de sus caras, y lo consume
                            // pushCaraTex para estirar la textura hasta el
                            // borde del dibujo en vez de recortarla (ver "LA
                            // TEXTURA SIGUE A LA SILUETA").
                            //
                            // `uvCuerpoAncho` en 0 = desactivado: es el valor
                            // que ve TODO lo que no sea una rodaja de penca, y
                            // deja el mapeo de siempre intacto.
                            float uvCuerpoAncho  = 0.0f;
                            float uvCuerpoX0 = 0.0f, uvCuerpoLargoX = 1.0f;
                            float uvCuerpoZ0 = 0.0f, uvCuerpoLargoZ = 1.0f;

                            // El eje FINO de la pieza (el del grosor), para que
                            // la tapa recorra la imagen entera en vez de una
                            // rendija. Ver "LA TAPA ENSEÑA LA IMAGEN ENTERA".
                            // `uvTapaEnZ` dice cual de los dos ejes es el fino.
                            float uvTapaFino0  = 0.0f, uvTapaFinoLg = 0.0f;
                            bool  uvTapaEnZ    = true;

                            // Tinte y transparencia de la cara que se emite.
                            // 1.0 / 1.0 = tal cual; las espinas los bajan para
                            // salir oscuras y semitransparentes.
                            float tinte = 1.0f;
                            float alfaCara = 1.0f;
                            auto pushCaraTex = [&](GLuint tex,
                                                float ax, float ay, float az,
                                                float bx_, float by_, float bz_,
                                                float cx_, float cy_, float cz_,
                                                float dx_, float dy_, float dz_) {
                                const float PX[4] = { ax, bx_, cx_, dx_ };
                                const float PY[4] = { ay, by_, cy_, dy_ };
                                const float PZ[4] = { az, bz_, cz_, dz_ };

                                // ============================================
                                // UV POR POSICION: TEXTURA SIN DEFORMAR
                                // ============================================
                                // Antes cada cara recibia la textura ENTERA
                                // (0..1), fuera del tamano que fuera. Como la
                                // penca se dibuja en 8 rodajas de 2 px de alto,
                                // cada una aplastaba los 16 px de la imagen en
                                // 2: la textura salia estirada hasta 6.9 veces
                                // mas en un eje que en el otro, y se repetia
                                // ocho veces a lo alto.
                                //
                                // Ahora cada vertice toma su UV de DONDE ESTA
                                // dentro del bloque. El resultado es que las
                                // rodajas encajan entre si como trozos de una
                                // misma imagen: la textura se ve identica a la
                                // asignada, con sus pixeles cuadrados, y la
                                // forma de la penca no cambia nada.
                                //
                                // El eje que se usa para U depende de la
                                // orientacion de la cara: se toma el que mas
                                // varia entre los cuatro vertices, que es
                                // siempre el "horizontal" de esa cara.
                                // Se mira que eje NO varia entre los cuatro
                                // vertices: ese es la normal de la cara, y los
                                // otros dos son los que llevan la textura.
                                auto constante = [&](const float* P) {
                                    return fabsf(P[0]-P[1]) < 1e-6f &&
                                           fabsf(P[0]-P[2]) < 1e-6f &&
                                           fabsf(P[0]-P[3]) < 1e-6f;
                                };
                                const bool planoX = constante(PX);   // cara -X/+X
                                const bool planoY = constante(PY);   // cara -Y/+Y

                                // ============================================
                                // UV DE UNA CARA GIRADA
                                // ============================================
                                // La deteccion de arriba busca el eje CONSTANTE
                                // para saber cual es la normal. En una cara
                                // rotada no hay ninguno: ni X ni Z se mantienen,
                                // asi que `planoX` y `planoY` salen los dos
                                // false y U/V tomarian X e Y -- la textura se
                                // comprime segun el angulo, y a 45 grados se ve
                                // aplastada a la mitad.
                                //
                                // Para un costado girado, la U correcta es la
                                // DISTANCIA RECORRIDA sobre la cara en el plano
                                // horizontal, no la proyeccion en un eje. Se
                                // mide desde el primer vertice.
                                const bool costadoGirado =
                                    !planoX && !planoY && !constante(PZ);

                                float U[4], V[4];
                                if (costadoGirado) {
                                    // Vector del lado en el plano XZ.
                                    const float lx = PX[1] - PX[0];
                                    const float lz = PZ[1] - PZ[0];
                                    const float len = sqrtf(lx*lx + lz*lz);
                                    const float inv = (len > 1e-6f) ? 1.0f / len : 0.0f;
                                    for (int i = 0; i < 4; ++i) {
                                        // Proyeccion de cada vertice sobre el
                                        // lado: da 0..len a lo ancho de la cara.
                                        const float d = ((PX[i] - PX[0]) * lx +
                                                         (PZ[i] - PZ[0]) * lz) * inv;
                                        U[i] = U0 + (U1 - U0) * d;
                                        V[i] = U0 + (U1 - U0) * PY[i];
                                    }
                                } else {
                                for (int i = 0; i < 4; ++i) {
                                    // U y V son siempre los dos ejes que SI
                                    // varian en esta cara.
                                    float u = planoX ? PZ[i] : PX[i];
                                    float v = planoY ? PZ[i] : PY[i];

                                    // ========================================
                                    // ⭐ LA TEXTURA SIGUE A LA SILUETA
                                    // ========================================
                                    // Tomar la UV de la posicion DENTRO DEL
                                    // VOXEL asume que la pieza llena el voxel.
                                    // La penca no: es un ovalo recortado, y en
                                    // las rodajas de los extremos llega a medir
                                    // 12 de 16 px.
                                    //
                                    // Con la UV cruda, esa rodaja estrecha
                                    // muestra solo la BANDA CENTRAL de la
                                    // imagen (de 0.125 a 0.875) y se come el
                                    // borde del dibujo. Como cada rodaja tiene
                                    // un ancho distinto, cada una enseña un
                                    // trozo distinto: la textura se ve cortada
                                    // a tiras y desalineada de la forma -- que
                                    // es justo lo que se pidio arreglar.
                                    //
                                    // La penca real tiene su dibujo repartido
                                    // por TODA la hoja, borde incluido. Asi que
                                    // la UV se REESCALA al cuerpo util de la
                                    // pieza: lo que ocupa la rodaja pasa a
                                    // cubrir la imagen entera. El resultado es
                                    // que las espinas del contorno caen en el
                                    // contorno, y el mismo dibujo se estira o
                                    // encoge con la silueta en vez de asomarse
                                    // por una ventana movil.
                                    //
                                    // `uvCuerpo*` lo publica la rodaja justo
                                    // antes de emitir sus caras; vale 0..1
                                    // (sin reescalado) para todo lo que no sea
                                    // penca, asi que el resto del mesher no se
                                    // entera.
                                    if (uvCuerpoAncho > 1e-6f) {
                                        const float lo = planoX ? uvCuerpoZ0 : uvCuerpoX0;
                                        const float an = planoX ? uvCuerpoLargoZ
                                                                : uvCuerpoLargoX;
                                        if (an > 1e-6f) u = (u - lo) / an;

                                        // ====================================
                                        // ⭐⭐ LA TAPA ENSEÑA LA IMAGEN ENTERA
                                        // ====================================
                                        // PEDIDO: "que toda la imagen este
                                        // desde arriba completa y no tan
                                        // pixeleada".
                                        //
                                        // En la tapa (planoY) la V se tomaba de
                                        // Z, y la penca es FINA en Z: apenas 5
                                        // de 16 px. O sea que la tapa
                                        // muestreaba una FRANJA de 5 px de la
                                        // imagen y la repetia a lo ancho --
                                        // cuatro rayas de color estiradas, que
                                        // es lo que se veia desde arriba.
                                        //
                                        // Ahora la V de la tapa se reescala al
                                        // grosor real de la pieza, igual que ya
                                        // se hacia con la U. Asi la cara de
                                        // arriba recorre la imagen COMPLETA de
                                        // 0 a 1 en vez de asomarse por una
                                        // rendija, y el dibujo se lee entero.
                                        if (planoY && uvTapaFinoLg > 1e-6f) {
                                            // En la tapa, `v` sale de Z (ver
                                            // arriba). Si la pieza es ancha en
                                            // X, el eje fino ES Z y hay que
                                            // reescalar la V; si es ancha en Z,
                                            // el fino es X y la que va por el
                                            // eje fino es la U.
                                            if (uvTapaEnZ)
                                                v = (v - uvTapaFino0) / uvTapaFinoLg;
                                            else
                                                u = (u - uvTapaFino0) / uvTapaFinoLg;
                                        }
                                    }

                                    // Del rango 0..1 del bloque al 0..1 de la
                                    // textura, con el margen de medio texel que
                                    // evita que el borde derecho envuelva al
                                    // izquierdo (GL_REPEAT + NEAREST).
                                    U[i] = U0 + (U1 - U0) * u;
                                    V[i] = U0 + (U1 - U0) * v;
                                }
                                }   // fin del camino sin giro

                                // El zoom sigue disponible para las tunas: acerca
                                // las UV al centro de la imagen.
                                if (uvZoom != 0.0f) {
                                    for (int i = 0; i < 4; ++i) {
                                        U[i] = 0.5f + (U[i] - 0.5f) * (1.0f - 2.0f * uvZoom);
                                        V[i] = 0.5f + (V[i] - 0.5f) * (1.0f - 2.0f * uvZoom);
                                    }
                                }

                                auto& vv = verticesByTexture[tex];
                                auto& cc = colorsByTexture[tex];
                                auto& uu = uvsByTexture[tex];

                                // Color de la cara. `tinte` lo oscurece y
                                // `alfa` lo hace translucido: se usa en las
                                // ESPINAS, que van del color mas oscuro de la
                                // propia textura y semitransparentes.
                                const float fr = cr * tinte;
                                const float fg = cg * tinte;
                                const float fb = cb * tinte;
                                const float fa = ca * alfaCara;

                                // Sentido directo.
                                for (int i = 0; i < 4; ++i) {
                                    vv.push_back(wx + PX[i]);
                                    vv.push_back(wy + PY[i]);
                                    vv.push_back(wz + PZ[i]);
                                    cc.push_back(fr); cc.push_back(fg);
                                    cc.push_back(fb); cc.push_back(fa);
                                    uu.push_back(U[i]);
                                    uu.push_back(V[i]);
                                }
                                // Sentido inverso: la misma cara vista desde
                                // el otro lado.
                                for (int i = 3; i >= 0; --i) {
                                    vv.push_back(wx + PX[i]);
                                    vv.push_back(wy + PY[i]);
                                    vv.push_back(wz + PZ[i]);
                                    cc.push_back(fr); cc.push_back(fg);
                                    cc.push_back(fb); cc.push_back(fa);
                                    uu.push_back(U[i]);
                                    uu.push_back(V[i]);
                                }
                            };
                            auto pushCara = [&](float ax, float ay, float az,
                                                float bx_, float by_, float bz_,
                                                float cx_, float cy_, float cz_,
                                                float dx_, float dy_, float dz_) {
                                pushCaraTex(texture, ax, ay, az, bx_, by_, bz_,
                                            cx_, cy_, cz_, dx_, dy_, dz_);
                            };

                            // ============================================
                            // LA MARCA DE UNION, SOLO DONDE CONECTA
                            // ============================================
                            // "Penca ... conectado al Cladodio" es la textura
                            // que muestra la cicatriz por donde la penca nace
                            // de otra. Antes se aplicaba al bloque ENTERO en
                            // cuanto hubiera un cladodio cerca, asi que la
                            // cicatriz se veia por las seis caras, incluso por
                            // las que dan al aire.
                            //
                            // Ahora se guarda aparte y solo se usa en la cara
                            // que toca al cladodio: es ahi donde en la planta
                            // real se ve la union.
                            const GLuint texUnion = g_textureManager->getTexture(
                                "Penca Nopal de Castilla conectado al  Cladodio.png");
                            auto texLado = [&](int dx_, int dy_, int dz_) -> GLuint {
                                if (texUnion == 0) return texture;
                                return esCladodio(getNeighborBlockCached(
                                           x, y, z, dx_, dy_, dz_))
                                       ? texUnion : texture;
                            };

                            // ============================================
                            // SILUETA DE PENCA: OVALO CUBICO
                            // ============================================
                            // Una penca de nopal no es un rectangulo: es un
                            // ovalo. Para que lo parezca sin dejar de ser
                            // voxel, la caja se corta en TRES rodajas a lo
                            // alto y a las de los extremos se les quitan 2
                            // pixeles por cada lado. Queda el perfil de un
                            // ovalo cubico, con las esquinas mordidas:
                            //
                            //      ..####..     <- 2 px menos por lado
                            //      ########     <- centro completo
                            //      ..####..     <- 2 px menos por lado
                            //
                            // El recorte solo se aplica por los lados donde la
                            // planta NO continua: si hay una penca pegada, ese
                            // lado tiene que llegar al borde o quedaria un
                            // escalon en la union.
                            constexpr float CURVA = 2.0f / 16.0f;   // los 2 px


                            // Alto de cada rodaja. Las de los extremos son las
                            // que se recortan.
                            const float ah = (by1 - by0) / 3.0f;
                            const float yc0 = by0 + ah;         // fin rodaja baja
                            const float yc1 = by1 - ah;         // inicio rodaja alta

                            // Emite una caja completa (6 caras) entre dos
                            // alturas, con el recorte lateral que se le pase.
                            // El estrechamiento se aplica SOLO al eje ANCHO de
                            // la penca, nunca al del GROSOR.
                            //
                            // Medido en 108 cladodios (Ramirez-Castano 2023):
                            // el grosor es practicamente constante en todo el
                            // cuerpo (1.13 apice, 1.15 derecha, 1.14 izquierda
                            // cm) y solo se engrosa en la insercion (2.80). O
                            // sea: una PLACA de grosor uniforme, no una cuna.
                            //
                            // Antes el mordisco se restaba a los dos ejes, y
                            // como el grosor solo tiene 5 px, la rodaja de la
                            // base se quedaba en -0.5 px: la penca se dibujaba
                            // como un cubo con las esquinas apenas limadas.
                            const bool anchoEnX = (nf.orientacion == 0 ||
                                                   nf.orientacion == 1);
                            // `tapaAbajo`/`tapaArriba`: si esta rodaja cierra el
                            // volumen por ese lado. Solo la primera y la ultima
                            // las llevan -- ver la nota de "LAS TAPAS, SOLO EN
                            // LOS EXTREMOS" al final de esta lambda.
                            auto pushRodaja = [&](float y0, float y1, float mordisco,
                                                  bool tapaAbajo = true,
                                                  bool tapaArriba = true) {
                                // Solo se recorta el lado libre: por donde la
                                // planta sigue, la caja llega al borde.
                                const float mX = anchoEnX ? mordisco : 0.0f;
                                const float mZ = anchoEnX ? 0.0f : mordisco;
                                float rx0 = bx0 + (nf.uneXm ? 0.0f : mX);
                                float rx1 = bx1 - (nf.uneXp ? 0.0f : mX);
                                float rz0 = bz0 + (nf.uneZm ? 0.0f : mZ);
                                float rz1 = bz1 - (nf.uneZp ? 0.0f : mZ);

                                // PENCA DIAGONAL: cada rodaja se corre un poco
                                // mas que la de abajo, asi que la penca sube
                                // torcida en vez de recta. Es lo que da las
                                // formas dobladas y en codo de un nopal real,
                                // donde el 95% de las pencas se inclinan menos
                                // de 50 grados (Sortibran 2005).
                                // GIRO DIAGONAL: en los rumbos NE, SE, SO y NO
                                // la penca no queda alineada con los ejes del
                                // mundo, sino cruzada. Se consigue corriendo
                                // cada rodaja un poco en el eje perpendicular,
                                // proporcional a su altura: el conjunto sube
                                // en diagonal aunque cada pieza siga siendo
                                // una caja. Es lo que da los rumbos
                                // intermedios sin geometria rotada.
                                if ((nf.giro & 1) != 0) {
                                    const float t = (y0 + y1) * 0.5f - 0.5f;
                                    // Sentido segun el cuadrante del rumbo.
                                    const float sx = (nf.giro == 1 || nf.giro == 3) ? 1.0f : -1.0f;
                                    const float sz = (nf.giro == 1 || nf.giro == 7) ? 1.0f : -1.0f;
                                    const float d = 0.28f * t;
                                    rx0 += d * sx; rx1 += d * sx;
                                    rz0 += d * sz; rz1 += d * sz;
                                    const float E = 0.0005f;
                                    if (rx0 < E) { rx1 += E - rx0; rx0 = E; }
                                    if (rz0 < E) { rz1 += E - rz0; rz0 = E; }
                                    if (rx1 > 1.0f - E) { rx0 -= rx1 - (1.0f - E); rx1 = 1.0f - E; }
                                    if (rz1 > 1.0f - E) { rz0 -= rz1 - (1.0f - E); rz1 = 1.0f - E; }
                                }

                                if (nf.inclina != 0.0f) {
                                    // Desplazamiento proporcional a la altura:
                                    // 0 abajo, `inclina` arriba.
                                    const float t = (y0 + y1) * 0.5f;
                                    const float d = nf.inclina * (t - 0.5f);
                                    if (nf.inclinaEnX) { rx0 += d; rx1 += d; }
                                    else               { rz0 += d; rz1 += d; }
                                    // Sin salirse del voxel: invadir al vecino
                                    // rompe la colision, que va celda a celda.
                                    const float E = 0.0005f;
                                    if (rx0 < E) { rx1 += E - rx0; rx0 = E; }
                                    if (rz0 < E) { rz1 += E - rz0; rz0 = E; }
                                    if (rx1 > 1.0f - E) { rx0 -= rx1 - (1.0f - E); rx1 = 1.0f - E; }
                                    if (rz1 > 1.0f - E) { rz0 -= rz1 - (1.0f - E); rz1 = 1.0f - E; }
                                }

                                // Si el mordisco se comiera la rodaja entera,
                                // no se emite nada (evita caras invertidas).
                                if (rx1 <= rx0 || rz1 <= rz0) return;

                                // ⭐ LA TEXTURA SE ESTIRA AL CUERPO DE ESTA
                                // RODAJA, no al voxel. Con esto la rodaja
                                // estrecha de la punta enseña el dibujo
                                // COMPLETO encogido, en vez de la banda central
                                // de la imagen -- que es lo que partia la
                                // textura a tiras entre rodajas.
                                //
                                // Se publica solo en el eje ANCHO: el del
                                // grosor mide 5 px y estirarlo ahi repetiria el
                                // dibujo a lo largo del canto.
                                //
                                // ⚠️ Se restaura al salir de la lambda (ver el
                                // guard justo antes del return), porque las
                                // espinas y las caras de union se emiten con la
                                // misma pushCaraTex y no llevan recorte.
                                uvCuerpoAncho  = 1.0f;
                                uvCuerpoX0     = anchoEnX ? rx0 : 0.0f;
                                uvCuerpoLargoX = anchoEnX ? (rx1 - rx0) : 1.0f;
                                uvCuerpoZ0     = anchoEnX ? 0.0f : rz0;
                                uvCuerpoLargoZ = anchoEnX ? 1.0f : (rz1 - rz0);

                                // ⭐ EL EJE FINO, PARA LA TAPA.
                                //
                                // Los `uvCuerpo*` de arriba describen el eje
                                // ANCHO y valen 0..1 en el otro -- justo lo que
                                // la tapa NO necesita. Ella recorre los DOS
                                // ejes horizontales, y el fino es el que mide 5
                                // px: sin sus limites reales, la cara de arriba
                                // muestrea una rendija de la imagen.
                                //
                                // Se publican aparte para no tocar el
                                // significado de los otros cuatro, que usan los
                                // costados.
                                uvTapaFino0  = anchoEnX ? rz0 : rx0;
                                uvTapaFinoLg = anchoEnX ? (rz1 - rz0) : (rx1 - rx0);
                                uvTapaEnZ    = anchoEnX;
                                // ⚠️ SE RESTAURAN LOS DOS, y el segundo importa
                                // tanto como el primero: las espinas se emiten
                                // con la misma `pushCaraTex` DESPUES de salir de
                                // aqui. Si `uvTapaFinoLg` se quedara puesto,
                                // sus tapas se reescalarian con el grosor de la
                                // penca y saldrian con la textura estirada.
                                struct RestaurarUV {
                                    float& a; float& b;
                                    ~RestaurarUV() { a = 0.0f; b = 0.0f; }
                                } restaurarUV{ uvCuerpoAncho, uvTapaFinoLg };

                                // ============================================
                                // GIRO DE VERDAD: SE ROTAN LAS ESQUINAS
                                // ============================================
                                // La rodaja deja de ser una caja alineada con
                                // los ejes del mundo. Sus cuatro esquinas se
                                // rotan alrededor del centro del voxel, asi que
                                // la penca puede quedar cruzada a cualquier
                                // angulo y no solo a 0 o 45 grados.
                                //
                                // Por que importa: el desplazamiento por rodaja
                                // que habia antes inclinaba el CONJUNTO, pero
                                // cada pieza seguia siendo un cubo alineado. Una
                                // mata entera de cubos paralelos se lee como una
                                // reja por mucho que el conjunto vaya torcido.
                                //
                                // ⚠️ SE ROTA DENTRO DEL VOXEL, SIN SALIRSE. La
                                // colision va celda a celda (ver nopalHitboxCon),
                                // asi que una esquina que invadiera al vecino se
                                // veria pero no se podria tocar. Al rotar, la
                                // diagonal de la rodaja es mas larga que su lado,
                                // asi que primero se ENCOGE lo justo para que la
                                // pieza girada siga cabiendo.
                                //
                                // ⚠️ EL ENCOGIDO NO ES CODIGO MUERTO, aunque un
                                // barrido del cladodio normal diga que nunca se
                                // activa. Medido, el factor `k` que hace falta:
                                //
                                //   cladodio de mata 8x7, centrado ... 1.000 (no
                                //     toca nada: la pieza ya cabe girada)
                                //   penca suelta 15x13 ............... 0.804 a 41 grados
                                //   rodaja descentrada (mx=0.75) ..... 0.748 a 41 grados
                                //   rodaja muy descentrada (mx=0.90) . 0.297 a 41 grados
                                //
                                // O sea: se activa en la penca suelta y en las
                                // rodajas corridas hacia un lado (las que quedan
                                // asi al soldarse por una cara). Quitarlo deja
                                // justo esos casos asomando fuera de su celda.
                                const float cx = 0.5f, cz = 0.5f;
                                const float ang = nf.anguloY;
                                const float ca_ = cosf(ang), sa_ = sinf(ang);

                                // Semiejes de la rodaja respecto a su centro.
                                float hx = (rx1 - rx0) * 0.5f;
                                float hz = (rz1 - rz0) * 0.5f;
                                const float mx = (rx0 + rx1) * 0.5f;
                                const float mz = (rz0 + rz1) * 0.5f;

                                // Media diagonal proyectada tras rotar: es el
                                // radio que la pieza girada necesita en cada eje.
                                const float aca = fabsf(ca_), asa = fabsf(sa_);
                                const float radX = hx * aca + hz * asa;
                                const float radZ = hx * asa + hz * aca;
                                // Cuanto hay desde el centro de la rodaja al
                                // borde util del voxel, por el lado mas corto.
                                constexpr float EB = 0.0015f;
                                const float libreX = fminf(mx - EB, (1.0f - EB) - mx);
                                const float libreZ = fminf(mz - EB, (1.0f - EB) - mz);
                                // Si la pieza girada no cabe, se encoge en
                                // bloque (los dos semiejes por igual, para no
                                // deformar la silueta que acaba de calcularse).
                                float k = 1.0f;
                                if (radX > libreX && radX > 1e-6f) k = fminf(k, libreX / radX);
                                if (radZ > libreZ && radZ > 1e-6f) k = fminf(k, libreZ / radZ);
                                if (k < 0.15f) k = 0.15f;   // nunca desaparece
                                hx *= k; hz *= k;

                                // Las cuatro esquinas, ya rotadas. Orden fijo
                                // (-,-) (+,-) (+,+) (-,+) para que las caras
                                // laterales salgan con el winding correcto.
                                const float ex[4] = { -hx, +hx, +hx, -hx };
                                const float ez[4] = { -hz, -hz, +hz, +hz };
                                float px[4], pz[4];
                                for (int q = 0; q < 4; ++q) {
                                    px[q] = cx + (mx - cx) + ex[q] * ca_ - ez[q] * sa_;
                                    pz[q] = cz + (mz - cz) + ex[q] * sa_ + ez[q] * ca_;
                                }

                                // Cada cara consulta SU vecino: la cicatriz de
                                // union sale solo por el lado que toca a un
                                // cladodio, el resto lleva la textura normal.
                                //
                                // El vecino que se consulta sigue siendo el del
                                // eje del mundo mas parecido a esa cara: la
                                // cicatriz es una pista visual, y girarla con la
                                // penca la dejaria mirando a un lado donde no hay
                                // nada. Se elige por el signo del seno/coseno.
                                const bool giroCasiX = (aca >= asa);
                                auto vecinoDe = [&](int lado) {
                                    // lado: 0 = (-,-)->(+,-)  1 = (+,-)->(+,+)
                                    //       2 = (+,+)->(-,+)  3 = (-,+)->(-,-)
                                    switch (lado) {
                                        case 0: return giroCasiX ? texLado(0,0,-1) : texLado( 1,0,0);
                                        case 1: return giroCasiX ? texLado( 1,0,0) : texLado(0,0, 1);
                                        case 2: return giroCasiX ? texLado(0,0, 1) : texLado(-1,0,0);
                                        default:return giroCasiX ? texLado(-1,0,0) : texLado(0,0,-1);
                                    }
                                };

                                // Los cuatro costados.
                                for (int q = 0; q < 4; ++q) {
                                    const int r = (q + 1) & 3;
                                    pushCaraTex(vecinoDe(q),
                                        px[q], y0, pz[q],  px[r], y0, pz[r],
                                        px[r], y1, pz[r],  px[q], y1, pz[q]);
                                }
                                // ========================================
                                // ⭐⭐ LAS TAPAS, SOLO EN LOS EXTREMOS
                                // ========================================
                                // BUG REPORTADO: vista desde arriba, la penca
                                // colocada se ve "pixeleada" y rota, como un
                                // amasijo en vez de una hoja limpia.
                                //
                                // LA CAUSA: cada rodaja emitia SU PROPIA tapa y
                                // SU PROPIO fondo. Con 10 rodajas eso son
                                // VEINTE laminas horizontales apiladas dentro
                                // de la pieza, una cada 1,6 px de altura.
                                //
                                // Ninguna de las 18 interiores se ve nunca
                                // --quedan tapadas por la rodaja de encima y la
                                // de abajo-- pero el recorte por alfa las deja
                                // asomar por los huecos del contorno, y
                                // mirando desde arriba se ven TODAS a la vez
                                // superpuestas. De ahi el aspecto picado.
                                //
                                // Y ademas peleaban entre si en el z-buffer:
                                // la tapa de la rodaja i y el fondo de la i+1
                                // comparten EXACTAMENTE el mismo plano.
                                //
                                // Ahora solo se emiten las dos que de verdad
                                // cierran el volumen: la tapa de la ultima
                                // rodaja y el fondo de la primera. Las caras de
                                // los cuatro costados siguen saliendo en todas,
                                // que es lo que da la curva del perfil.
                                if (tapaArriba) {
                                    pushCaraTex(texLado(0, 1,0),
                                        px[0], y1, pz[0],  px[1], y1, pz[1],
                                        px[2], y1, pz[2],  px[3], y1, pz[3]);   // +Y
                                }
                                if (tapaAbajo) {
                                    pushCaraTex(texLado(0,-1,0),
                                        px[3], y0, pz[3],  px[2], y0, pz[2],
                                        px[1], y0, pz[1],  px[0], y0, pz[0]);   // -Y
                                }
                            };

                            // ============================================
                            // SILUETA BOTANICA DE LA PENCA
                            // ============================================
                            // Una penca de nopal no es un rectangulo ni un
                            // ovalo simetrico: es OBOVADA. Se estrecha mucho
                            // en la base (por donde se une a la penca madre,
                            // con un cuello muy marcado) y se ensancha hacia
                            // arriba, con el punto mas ancho en el tercio
                            // superior y el apice redondeado.
                            //
                            // Se dibuja en RODAJAS a lo alto, y cada una se
                            // estrecha segun el perfil. Mas rodajas que las
                            // tres de antes: hacen falta para que la curva se
                            // note en vez de verse como tres escalones.
                            //
                            // El estrechamiento solo se aplica por los lados
                            // libres: donde la planta continua, la union tiene
                            // que quedar recta o apareceria un escalon.
                            if (nf.cuboTotal) {
                                // ========================================
                                // ⭐⭐ EL NOPAL, CUBO TOTAL CON ESPINAS
                                // ========================================
                                // PEDIDO: "cambia que los nopales de Castilla
                                // sean cubos totales con espinas realistas".
                                //
                                // La pieza de la planta ya no es una penca
                                // tallada en diez rodajas (que de cerca se
                                // veia como aros huecos): es su casilla
                                // entera, con la piel de la penca en las seis
                                // caras. Entre dos cubos de nopal no hay cara:
                                // la planta es un solo cuerpo, sin laminas por
                                // dentro. Son como mucho 6 caras por pieza,
                                // frente a las 60 de antes.
                                //
                                // (El medio milesimo de margen es el de
                                // siempre: evita que la cara caiga en el mismo
                                // plano que la del bloque de al lado.)
                                constexpr float C0 = EPS, C1 = 1.0f - EPS;
                                static const int DIRC[6][3] = {
                                    { 1, 0, 0}, {-1, 0, 0}, { 0, 0, 1},
                                    { 0, 0,-1}, { 0, 1, 0}, { 0,-1, 0} };
                                BlockType vecC[6];
                                bool caraC[6];
                                for (int d = 0; d < 6; ++d) {
                                    vecC[d] = getNeighborBlockCached(x, y, z, DIRC[d][0], DIRC[d][1], DIRC[d][2]);
                                    caraC[d] = !nopalEsCuboTotal(vecC[d]);
                                }
                                if (caraC[0]) pushCaraTex(texture, C1,C0,C0, C1,C0,C1, C1,C1,C1, C1,C1,C0);
                                if (caraC[1]) pushCaraTex(texture, C0,C0,C1, C0,C0,C0, C0,C1,C0, C0,C1,C1);
                                if (caraC[2]) pushCaraTex(texture, C1,C0,C1, C0,C0,C1, C0,C1,C1, C1,C1,C1);
                                if (caraC[3]) pushCaraTex(texture, C0,C0,C0, C1,C0,C0, C1,C1,C0, C0,C1,C0);
                                if (caraC[4]) pushCaraTex(texture, C0,C1,C0, C1,C1,C0, C1,C1,C1, C0,C1,C1);
                                if (caraC[5]) pushCaraTex(texture, C0,C0,C1, C1,C0,C1, C1,C0,C0, C0,C0,C0);

                                // ----------------------------------------
                                // LAS ESPINAS, COMO EN LA PLANTA
                                // ----------------------------------------
                                // En un nopal las espinas no salen sueltas ni
                                // del canto: nacen de las AREOLAS, unos
                                // cojincillos repartidos por toda la cara en
                                // filas al tresbolillo. De cada areola sale un
                                // manojo: una espina larga, casi perpendicular
                                // y algo caida, y una o dos cortas abiertas
                                // hacia los lados. Son de color paja, no
                                // negras, con la base mas clara.
                                //
                                // Aqui: ocho sitios por cara (3-2-3), de los
                                // que prende mas o menos la mitad -- el nopal
                                // de Castilla es de los poco espinosos --, cada
                                // uno corrido un poco de su sitio. Solo en las
                                // caras que dan al AIRE (ni contra un bloque
                                // ni contra una tuna) y no en la de abajo.
                                const GLuint texEsp = g_textureManager->getTexture("Espina de nopal.png");
                                const GLuint tEsp = texEsp != 0 ? texEsp : texture;
                                const float tinteEsp = texEsp != 0 ? 1.0f : 0.22f;
                                static const float SITIO[8][2] = {
                                    { 3.0f,  3.0f}, { 8.0f,  3.0f}, {13.0f,  3.0f},
                                    { 5.5f,  8.0f}, {10.5f,  8.0f},
                                    { 3.0f, 13.0f}, { 8.0f, 13.0f}, {13.0f, 13.0f} };
                                // Un quad afilado de S a S+D, ancho segun W.
                                auto espina = [&](const float* S, const float* D, const float* W) {
                                    pushCaraTex(tEsp,
                                        S[0] - W[0], S[1] - W[1], S[2] - W[2],
                                        S[0] + D[0] - 0.25f * W[0], S[1] + D[1] - 0.25f * W[1], S[2] + D[2] - 0.25f * W[2],
                                        S[0] + D[0] + 0.25f * W[0], S[1] + D[1] + 0.25f * W[1], S[2] + D[2] + 0.25f * W[2],
                                        S[0] + W[0], S[1] + W[1], S[2] + W[2]);
                                };
                                for (int d = 0; d < 5; ++d) {
                                    if (!caraC[d] || vecC[d] != BLOCK_AIR) continue;
                                    const float n[3] = { (float)DIRC[d][0], (float)DIRC[d][1], (float)DIRC[d][2] };
                                    // Los dos ejes de la cara: t1 a lo ancho, t2 a lo alto
                                    // (en la tapa, los dos horizontales).
                                    float t1[3] = { 0.0f, 0.0f, 0.0f }, t2[3] = { 0.0f, 1.0f, 0.0f };
                                    if (d < 2) t1[2] = 1.0f;
                                    else if (d < 4) t1[0] = 1.0f;
                                    else { t1[0] = 1.0f; t2[1] = 0.0f; t2[2] = 1.0f; }
                                    const bool tapa = (d == 4);
                                    for (int s = 0; s < 8; ++s) {
                                        unsigned he = (unsigned)((int)wx * 92837111)
                                                    ^ (unsigned)((int)wy * 689287499)
                                                    ^ (unsigned)((int)wz * 283923481)
                                                    ^ (unsigned)((d * 8 + s + 1) * 2654435761u);
                                        he ^= he >> 13; he *= 1274126177u; he ^= he >> 16;
                                        if ((int)(he % 100u) >= 55) continue;
                                        auto azar = [&](unsigned sal) {
                                            unsigned v = he ^ (sal * 2654435761u);
                                            v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                                            return (float)(v % 1000u) / 1000.0f;
                                        };
                                        const float a = (SITIO[s][0] + (azar(1u) - 0.5f) * 1.6f) / 16.0f - 0.5f;
                                        const float b = (SITIO[s][1] + (azar(2u) - 0.5f) * 1.6f) / 16.0f - 0.5f;
                                        const float largo = (2.0f + 1.6f * azar(3u)) / 16.0f;
                                        // El pie de la areola, sobre la cara.
                                        float P[3];
                                        for (int e = 0; e < 3; ++e)
                                            P[e] = 0.5f + n[e] * (0.5f - EPS) + t1[e] * a + t2[e] * b;

                                        // La areola: un cojincillo de un pixel, pegado a la piel.
                                        alfaCara = 1.0f;
                                        tinte = tinteEsp * 0.62f;
                                        {
                                            constexpr float Q = 0.55f / 16.0f, SEP = 0.004f;
                                            float A[4][3];
                                            static const float SG[4][2] = { {-1,-1}, {1,-1}, {1,1}, {-1,1} };
                                            for (int q = 0; q < 4; ++q)
                                                for (int e = 0; e < 3; ++e)
                                                    A[q][e] = P[e] + n[e] * SEP + t1[e] * Q * SG[q][0] + t2[e] * Q * SG[q][1];
                                            pushCaraTex(tEsp, A[0][0], A[0][1], A[0][2], A[1][0], A[1][1], A[1][2],
                                                              A[2][0], A[2][1], A[2][2], A[3][0], A[3][1], A[3][2]);
                                        }

                                        // La espina central: hacia fuera y algo caida
                                        // (en la tapa, algo ladeada). Dos planos en aspa.
                                        tinte = tinteEsp * (0.86f + 0.14f * azar(4u));
                                        constexpr float G = 0.32f / 16.0f;
                                        float D[3], W1[3], W2[3];
                                        const float cae = tapa ? (azar(5u) - 0.5f) * 0.5f : -0.28f;
                                        const float lad = (azar(6u) - 0.5f) * 0.3f;
                                        for (int e = 0; e < 3; ++e) {
                                            D[e] = (n[e] + t2[e] * cae + t1[e] * lad) * largo;
                                            W1[e] = t1[e] * G;
                                            W2[e] = t2[e] * G;
                                        }
                                        espina(P, D, W1);
                                        espina(P, D, W2);

                                        // Las radiales: mas cortas, abiertas a los lados.
                                        const int radiales = 1 + (int)(he >> 7 & 1u);
                                        for (int k = 0; k < radiales; ++k) {
                                            const float sg = (k == 0) == ((he >> 9 & 1u) != 0u) ? 1.0f : -1.0f;
                                            const float lr = largo * (0.50f + 0.20f * azar(7u + (unsigned)k));
                                            float D2[3];
                                            for (int e = 0; e < 3; ++e)
                                                D2[e] = (n[e] * 0.62f + t1[e] * 0.70f * sg + t2[e] * (tapa ? 0.25f * sg : -0.22f)) * lr;
                                            espina(P, D2, W2);
                                        }
                                    }
                                }
                                tinte = 1.0f;
                                alfaCara = 1.0f;
                            } else if (!esTuna(block)) {
                                // PERFIL OBOVADO, con los numeros medidos:
                                //
                                //  - El cuello de insercion baja al 20-30% del
                                //    ancho maximo (Ramirez-Castano 2023, n=108).
                                //    Antes estaba en 45%: demasiado ancho, por
                                //    eso la penca parecia un cubo.
                                //  - El punto mas ancho cae a 0.58-0.60 del
                                //    largo desde la base, no en el centro: eso
                                //    es lo que la hace obovada y no eliptica.
                                //  - El apice es redondeado y ANCHO, sin
                                //    escotadura (Reyes-Aguero 2005).
                                //
                                // ============================================
                                // EL PERFIL SE CALCULA, NO SE COPIA DE UNA TABLA
                                // ============================================
                                // Antes esto era una tabla `static const` de 8
                                // valores, IDENTICA en todas las pencas del
                                // mundo. La curva era correcta pero clonada: una
                                // nopalera entera con el mismo recorte se lee
                                // como un patron repetido, y eso es justo lo que
                                // delata que es procedural.
                                //
                                // Ahora la curva se evalua con los tres numeros
                                // que trae cada penca (ver "LA SILUETA PROPIA DE
                                // ESTA PENCA"): donde esta su punto mas ancho,
                                // cuanto se cierra su cuello y cuanto escala su
                                // ancho. Misma botanica, 10.000 siluetas.
                                //
                                // ⭐ 10 RODAJAS, Y EL NUMERO ESTA MEDIDO.
                                //
                                // Suben de 8 porque con el punto mas ancho ya
                                // variable, 8 escalones dejaban ver el salto
                                // justo donde la curva cambia de sentido. Pero
                                // no se sube mas, y la razon es que cada rodaja
                                // son SEIS caras: el coste es lineal y el nopal
                                // es denso en el desierto.
                                //
                                // Error maximo de silueta frente a la curva
                                // continua, sobre el ancho de 8 px del cladodio:
                                //
                                //     6 rodajas  1.34 px   36 caras
                                //     8 rodajas  1.01 px   48 caras
                                //    10 rodajas  0.81 px   60 caras   <- aqui
                                //    12 rodajas  0.67 px   72 caras
                                //    16 rodajas  0.51 px   96 caras
                                //
                                // De 10 a 12 se gana 0.14 px -- menos de un
                                // pixel de textura, o sea invisible -- y se
                                // paga un 20% mas de geometria. Por debajo de
                                // 10 el escalon si se ve. 10 es donde la curva
                                // de rendimiento decreciente se cruza con el
                                // limite de lo que el ojo distingue.
                                constexpr int RODAJAS = 10;
                                const float alto = (by1 - by0) / (float)RODAJAS;

                                // Ancho relativo (0..1) a la altura `t` (0..1).
                                // Dos arcos cosenoidales unidos en el punto mas
                                // ancho: por debajo sube desde el cuello, por
                                // encima baja hasta el apice. El coseno da las
                                // tangentes suaves que una parabola no tiene, y
                                // es lo que hace que el contorno se vea curvo y
                                // no como dos rectas.
                                auto anchoRel = [&](float t) {
                                    const float pico = nf.alturaMaxAncho;
                                    const float cuello = nf.cuello;
                                    // Apice: ancho y redondeado, sin escotadura
                                    // (Reyes-Aguero 2005). No baja tanto como el
                                    // cuello -- una penca no acaba en punta.
                                    constexpr float APICE = 0.62f;
                                    float w;
                                    if (t <= pico) {
                                        // Del cuello al maximo.
                                        const float u = (pico > 1e-4f) ? (t / pico) : 1.0f;
                                        w = cuello + (1.0f - cuello) *
                                            (0.5f - 0.5f * cosf(u * 3.14159265f));
                                    } else {
                                        // Del maximo al apice.
                                        const float u = (1.0f - pico > 1e-4f)
                                                      ? ((t - pico) / (1.0f - pico)) : 1.0f;
                                        w = APICE + (1.0f - APICE) *
                                            (0.5f + 0.5f * cosf(u * 3.14159265f));
                                    }
                                    w *= nf.escalaAncho;
                                    if (w > 1.0f) w = 1.0f;
                                    if (w < 0.08f) w = 0.08f;
                                    return w;
                                };
                                // Cuanto se puede morder como maximo: lo que
                                // sobra del ancho, dejando siempre un minimo
                                // para que la rodaja no desaparezca.
                                const float anchoTotal = anchoEnX ? (bx1 - bx0)
                                                                  : (bz1 - bz0);
                                const float margenMax = anchoTotal * 0.5f - 0.03f;

                                for (int i = 0; i < RODAJAS; ++i) {
                                    const float ya = by0 + alto * i;
                                    const float yb = ya + alto;
                                    // El ancho se evalua en el CENTRO de la
                                    // rodaja: tomarlo en el borde sesga la
                                    // silueta media rodaja hacia arriba.
                                    const float t = ((float)i + 0.5f) / (float)RODAJAS;
                                    // Lo que le falta a esta rodaja para
                                    // alcanzar el ancho maximo, repartido a
                                    // los dos lados.
                                    float m = (1.0f - anchoRel(t)) * anchoTotal * 0.5f;
                                    if (m > margenMax) m = margenMax;
                                    if (m < 0.0f) m = 0.0f;
                                    // Si la planta sigue por arriba o por
                                    // abajo, esa union va recta.
                                    if (i == 0 && nf.uneAbajo) m = 0.0f;
                                    if (i == RODAJAS - 1 && nf.uneArriba) m = 0.0f;

                                    // ================================
                                    // ⭐⭐ LAS TAPAS DE LOS EXTREMOS, SIEMPRE
                                    // ================================
                                    // BUG REPORTADO: a las pencas naturales les
                                    // falta textura en un trozo del bloque --
                                    // se ve un hueco vacio.
                                    //
                                    // LA CAUSA, y fue un error mio del cambio
                                    // anterior: las tapas se suprimian cuando la
                                    // planta continuaba por ese lado
                                    // (`!nf.uneArriba` / `!nf.uneAbajo`),
                                    // dando por hecho que la penca vecina la
                                    // taparia.
                                    //
                                    // No la tapa. Las rodajas se ESTRECHAN hacia
                                    // las puntas (ver `anchoRel`): la union va a
                                    // ancho completo en ESTA celda, pero la
                                    // vecina empieza con el ancho que le toque
                                    // por su propio perfil -- casi siempre MAS
                                    // ESTRECHO, porque alli es el cuello de la
                                    // penca. La corona que sobra queda sin
                                    // cerrar y se ve el interior hueco.
                                    //
                                    // Se emiten SIEMPRE las dos tapas de los
                                    // extremos. El z-fighting que esto podia
                                    // causar ya no existe: las 18 tapas
                                    // interiores --que eran el problema de
                                    // verdad-- siguen suprimidas, y estas dos
                                    // caen en el plano de la union, donde como
                                    // mucho coinciden con la cara de una penca
                                    // vecina que casi nunca tiene su mismo
                                    // ancho.
                                    //
                                    // Cerrar de mas cuesta dos quads por penca;
                                    // cerrar de menos deja un agujero. El lado
                                    // seguro del error esta claro.
                                    const bool esPrimera = (i == 0);
                                    const bool esUltima  = (i == RODAJAS - 1);
                                    pushRodaja(ya, yb, m, esPrimera, esUltima);
                                }

                                // ========================================
                                // ESPINAS QUE SOBRESALEN
                                // ========================================
                                // Las areolas van en el CONTORNO de la penca,
                                // separadas 1.5-2.3 cm, y de cada una salen
                                // 3-6 espinas de ~30 mm. Aqui se dibujan como
                                // pinchos finos que asoman del borde: son lo
                                // que hace que la penca se lea como un cactus
                                // y no como una hoja.
                                //
                                // Salen del BORDE (los lados del ancho), no de
                                // la cara plana, que es donde estan las
                                // areolas fertiles de verdad.
                                // Una espina es un pincho de 1 PIXEL de grueso,
                                // del color mas oscuro de la propia textura de
                                // la penca -- medido, rgb(18,16,6), el marron
                                // casi negro de las areolas -- y semitranslucido
                                // para que se vea fina y no como una barra.
                                //
                                // El color no se pinta a mano: se OSCURECE la
                                // textura del bloque, asi que la espina siempre
                                // pega con la penca aunque se cambie el
                                // resourcepack.
                                constexpr float ESP_LARGO = 2.5f / 16.0f;
                                constexpr float ESP_GRUESO = 1.0f / 16.0f;
                                constexpr float ESP_TINTE  = 0.22f;  // casi negro
                                constexpr float ESP_ALFA   = 0.72f;  // se ve, pero fina

                                tinte = ESP_TINTE;
                                alfaCara = ESP_ALFA;

                                // ------------------------------------------
                                // REPARTO AL AZAR
                                // ------------------------------------------
                                // Antes salian clavadas en la rejilla: una por
                                // rodaja, en su centro exacto, en el centro del
                                // grosor y siempre horizontales. Se leian como
                                // un peine.
                                //
                                // Ahora cada espina tiene su propia altura, su
                                // sitio en el grosor, su largo y su angulo. Se
                                // sortean de un hash de la posicion, asi que
                                // siguen siendo estables -- no bailan al
                                // recargar el chunk -- pero ya no hay dos
                                // iguales ni alineadas.
                                //
                                // Se dibuja UN quad cruzado por espina en vez
                                // de una caja de 6 caras: a 1 px de grosor la
                                // caja no aporta nada y cuesta seis veces mas.
                                const int N_ESPINAS = 10;
                                for (int k = 0; k < N_ESPINAS; ++k) {
                                    unsigned he = (unsigned)((int)wx * 92837111)
                                                ^ (unsigned)((int)wy * 689287499)
                                                ^ (unsigned)((int)wz * 283923481)
                                                ^ (unsigned)(k * 2654435761u);
                                    he ^= he >> 13; he *= 1274126177u; he ^= he >> 16;

                                    // No todas prenden: asi el reparto queda
                                    // irregular y cada penca lleva un numero
                                    // distinto.
                                    if ((int)(he % 100u) >= 62) continue;

                                    // Sorteos independientes. Cada uno sale de
                                    // volver a mezclar el hash, no de
                                    // desplazarlo: a partir del bit 25 quedan
                                    // menos de 128 valores posibles y el
                                    // sorteo se repetia (medido: solo 27
                                    // inclinaciones distintas en 200 pencas).
                                    auto mezcla = [](unsigned v, unsigned s) {
                                        v ^= s * 2654435761u;
                                        v ^= v >> 15; v *= 2246822519u; v ^= v >> 13;
                                        return v;
                                    };
                                    const float rAlt  = (float)(mezcla(he, 1u) % 1000u) / 1000.0f;
                                    const float rProf = (float)(mezcla(he, 2u) % 1000u) / 1000.0f;
                                    const float rLar  = (float)(mezcla(he, 3u) % 1000u) / 1000.0f;
                                    const float rIncl = (float)(mezcla(he, 4u) % 1000u) / 1000.0f;
                                    const bool  lado  = (mezcla(he, 5u) & 1u) != 0;

                                    // Altura libre dentro de la penca, sin
                                    // pegarse a los extremos.
                                    const float yc = by0 + (by1 - by0) * (0.08f + 0.84f * rAlt);

                                    // El ancho de la penca a ESA altura, para
                                    // que la espina salga del borde real y no
                                    // del rectangulo que la envuelve.
                                    // Se evalua la curva EN LA ALTURA EXACTA de
                                    // la espina, sin redondear a rodaja: antes
                                    // habia que buscar el escalon mas cercano
                                    // en la tabla PERFIL, pero `anchoRel` es
                                    // continua y acepta cualquier t. La espina
                                    // sale del borde real y no del escalon.
                                    const float t = (yc - by0) / (by1 - by0);
                                    float m = (1.0f - anchoRel(t)) * anchoTotal * 0.5f;
                                    if (m > margenMax) m = margenMax;
                                    if (m < 0.0f) m = 0.0f;

                                    // Largo variable: unas asoman mucho y otras
                                    // apenas se ven.
                                    const float largo = ESP_LARGO * (0.45f + 0.55f * rLar);
                                    // Inclinacion: la punta se desvia arriba o
                                    // abajo, asi que no salen todas paralelas.
                                    const float incl = (rIncl - 0.5f) * 0.20f;
                                    const float g = ESP_GRUESO * 0.5f;

                                    if (anchoEnX) {
                                        // Sale por el borde izquierdo o derecho.
                                        const float x0e = lado ? (bx0 + m) : (bx1 - m);
                                        const float x1e = lado ? (x0e - largo) : (x0e + largo);
                                        if (x1e < 0.0f || x1e > 1.0f) continue;
                                        // Profundidad libre dentro del grosor.
                                        const float zc = bz0 + (bz1 - bz0) * (0.2f + 0.6f * rProf);
                                        const float ya = yc, yb2 = yc + incl;
                                        // Quad cruzado: dos planos en aspa, que
                                        // es lo que hace que la espina se vea
                                        // desde cualquier angulo.
                                        pushCara(x0e, ya-g, zc-g, x1e, yb2-g, zc-g,
                                                 x1e, yb2+g, zc+g, x0e, ya+g, zc+g);
                                        pushCara(x0e, ya-g, zc+g, x1e, yb2-g, zc+g,
                                                 x1e, yb2+g, zc-g, x0e, ya+g, zc-g);
                                    } else {
                                        const float z0e = lado ? (bz0 + m) : (bz1 - m);
                                        const float z1e = lado ? (z0e - largo) : (z0e + largo);
                                        if (z1e < 0.0f || z1e > 1.0f) continue;
                                        const float xc = bx0 + (bx1 - bx0) * (0.2f + 0.6f * rProf);
                                        const float ya = yc, yb2 = yc + incl;
                                        pushCara(xc-g, ya-g, z0e, xc-g, yb2-g, z1e,
                                                 xc+g, yb2+g, z1e, xc+g, ya+g, z0e);
                                        pushCara(xc+g, ya-g, z0e, xc+g, yb2-g, z1e,
                                                 xc-g, yb2+g, z1e, xc-g, ya+g, z0e);
                                    }
                                }

                                // Se restaura: solo las espinas van tenidas.
                                tinte = 1.0f;
                                alfaCara = 1.0f;
                            }

                            // ============================================
                            // LA TUNA: BLOQUE PROPIO
                            // ============================================
                            // Ya no se dibuja aqui dentro: es un bloque con su
                            // ID (BLOCK_TUNA), su caja y su dureza, que crece
                            // en el voxel de encima de la penca. El jugador la
                            // selecciona y la arranca por separado, y la penca
                            // se queda intacta.
                            if (esTuna(block)) {
                                // TEXTURA COMPLETA Y SIN DEFORMAR.
                                // Antes se recortaban las UV al nucleo de la
                                // imagen para tapar las esquinas transparentes,
                                // pero eso dejaba fuera la mayor parte del
                                // dibujo. Ya no hace falta: las texturas
                                // "crecida" que usa el bloque ocupan la imagen
                                // entera (medido: 0 px de margen vacio), asi
                                // que se ven completas y sin agujeros.
                                //
                                // El recorte se queda en 0: cualquier valor
                                // distinto escalaria el dibujo y lo deformaria.
                                uvZoom = 0.0f;

                                // Bulto de 6 de alto por 4x4, apoyado en el
                                // fondo del voxel y ESTIRADO hacia las pencas
                                // vecinas para que las piezas se toquen.
                                //
                                // Sale de tunaCajaCon(), la MISMA funcion que
                                // usa la caja de colision: lo que se ve y lo
                                // que se toca no pueden desincronizarse.
                                float tx0, ty0, tz0, tx1, ty1, tz1;
                                tunaCajaCon(
                                    [&](int ddx, int ddy, int ddz) {
                                        return getNeighborBlockCached(x, y, z,
                                                                      ddx, ddy, ddz);
                                    },
                                    tx0, ty0, tz0, tx1, ty1, tz1,
                                    /*empotrar=*/true,
                                    tunaCrecimiento((int)wx, (int)wy, (int)wz));

                                // Color: la variedad es de la PLANTA (una
                                // rejilla de 8 la identifica) y la madurez de
                                // cada tuna.
                                const GLuint texT = g_textureManager->getTexturaTuna(
                                    block, (int)wx, (int)wy, (int)wz);

                                // ⭐ UN CERO AQUI TIENE QUE QUEJARSE.
                                //
                                // Sin esta linea, una tuna sin textura
                                // desaparecia EN SILENCIO: el `if` de abajo no
                                // emitia caras, la rama no pasa por texSegura
                                // --que es quien marca el fallo para el resto
                                // del mesher-- y el chunk llegaba a LISTO sin
                                // fruto y sin nada pendiente. Nadie volvia a
                                // pedir el remallado nunca.
                                //
                                // La precarga de precargarTodasLasCaras() ya
                                // hace que esto no deberia ocurrir, pero el
                                // punto ciego era justo ese "no deberia": si
                                // alguien anade una variedad y olvida
                                // anadirla alli, el fruto vuelve a esfumarse
                                // sin dejar rastro. Marcandolo, el chunk se
                                // reintenta y el hilo principal acaba cargando
                                // la textura -- que es el contrato que el
                                // resto del mesher ya cumple.
                                if (texT == 0) texturasFaltantes = true;

                                if (texT != 0) {
                                    // Las seis caras: es un volumen cerrado.
                                    pushCaraTex(texT, tx0,ty0,tz1, tx0,ty0,tz0,
                                                      tx0,ty1,tz0, tx0,ty1,tz1);
                                    pushCaraTex(texT, tx1,ty0,tz0, tx1,ty0,tz1,
                                                      tx1,ty1,tz1, tx1,ty1,tz0);
                                    pushCaraTex(texT, tx0,ty0,tz0, tx1,ty0,tz0,
                                                      tx1,ty1,tz0, tx0,ty1,tz0);
                                    pushCaraTex(texT, tx1,ty0,tz1, tx0,ty0,tz1,
                                                      tx0,ty1,tz1, tx1,ty1,tz1);
                                    pushCaraTex(texT, tx0,ty1,tz0, tx1,ty1,tz0,
                                                      tx1,ty1,tz1, tx0,ty1,tz1);
                                    pushCaraTex(texT, tx0,ty0,tz1, tx1,ty0,tz1,
                                                      tx1,ty0,tz0, tx0,ty0,tz0);
                                }
                                uvZoom = 0.0f;   // el resto usa la textura entera
                            }

                            // ====================================================
                            // ⭐⭐ LA MATA: LAS PENCAS EXTRA DE ESTA MISMA CELDA
                            // ====================================================
                            // PEDIDO: "que el nopal permita tener 3 o 4 pencas mas
                            // en su misma casilla en cualquier direccion --
                            // encima, abajo, al lado, este, sur, norte, oeste,
                            // mil formas; y que el tallo se conecte con las pencas
                            // y haga una especie de rollo, y alrededor crezcan las
                            // pencas sueltas".
                            //
                            // Hasta 7 pencas extra brotan del PERIMETRO de la
                            // penca base, cada una con su direccion, su giro, su
                            // inclinacion y su tamano. Nada de eso se guarda: el
                            // estado del bloque lleva solo las decisiones
                            // (cuantas, hacia donde las tres primeras, la
                            // semilla) y la forma sale de un hash de la posicion.
                            // Ver la nota de FAM_NOPAL en BloqueCompuesto.h.
                            //
                            // ⚠️ TODO SE DIBUJA DESDE ESTA CELDA. Es la regla que
                            // ya siguen el maguey y el agave: una planta que
                            // ocupa mas de una celda se dibuja entera desde la de
                            // abajo, porque repartir la geometria y recortar cada
                            // franja pierde los quads que cruzan la frontera en
                            // diagonal. Por eso `colocar()` acota el centro a
                            // [0.12, 0.88]: la penca extra se queda DENTRO de su
                            // casilla y no invade la del vecino.
                            if (Compuesto::Nopal::esNopal(block)) {
                                using namespace Compuesto;
                                const int nExtra = (int)Nopal::extrasDe(block);

                                // --- EL ROLLO DEL TALLO ---
                                //
                                // "que el tallo se conecte con las pencas y haga
                                // una especie de rollo". El tallo deja de ser una
                                // columna recta: se dibuja como un prisma corto y
                                // GIRADO que enlaza con cada penca, de modo que
                                // el conjunto se lee como un rollo de pencas
                                // encadenadas y no como un palo con hojas.
                                //
                                // Va ANTES que las pencas para que estas queden
                                // por encima en el orden de dibujo.
                                if (Nopal::tieneRollo(block) && nExtra > 0) {
                                    const unsigned hr =
                                        Nopal::hashPos((int)wx, (int)wy, (int)wz,
                                                       Nopal::semillaDe(block));
                                    // Grosor del rollo: crece con el numero de
                                    // pencas, porque un tallo que sostiene siete
                                    // pencas es mas grueso que el que sostiene una.
                                    const float gr = (2.5f + 0.45f * (float)nExtra) / 16.0f;
                                    const float ar = Nopal::aleatorio01(hr, 11) * 1.5707963f;
                                    const float ca = cosf(ar), sa = sinf(ar);

                                    // Prisma de 4 caras alrededor del eje vertical,
                                    // girado `ar`. Las cuatro esquinas se rotan a
                                    // mano: es un cuadrado torcido, no una caja
                                    // alineada, y eso es lo que da el aspecto de
                                    // rollo.
                                    const float ex[4] = { -gr,  gr,  gr, -gr };
                                    const float ez[4] = { -gr, -gr,  gr,  gr };
                                    float px[4], pz[4];
                                    for (int k = 0; k < 4; ++k) {
                                        px[k] = 0.5f + ex[k] * ca - ez[k] * sa;
                                        pz[k] = 0.5f + ex[k] * sa + ez[k] * ca;
                                    }
                                    const float ry0 = 0.02f, ry1 = 0.98f;
                                    for (int k = 0; k < 4; ++k) {
                                        const int k2 = (k + 1) & 3;
                                        pushCaraTex(texture,
                                            px[k],  ry0, pz[k],
                                            px[k2], ry0, pz[k2],
                                            px[k2], ry1, pz[k2],
                                            px[k],  ry1, pz[k]);
                                    }
                                }

                                // --- LAS PENCAS SUELTAS ALREDEDOR ---
                                for (int ip = 0; ip < nExtra; ++ip) {
                                    const Nopal::Extra ex =
                                        Nopal::colocar(block, ip,
                                                       (int)wx, (int)wy, (int)wz);

                                    // Semiejes de esta penca. La extra es mas
                                    // pequena que la base (ex.escala), y conserva
                                    // GROSOR REAL: es una pieza carnosa, no una
                                    // calcomania plana. Es la misma regla que ya
                                    // obligo a dar 4 px a la penca suelta.
                                    // ⭐ SEMIEJES DE LA PENCA ENCADENADA.
                                    //
                                    // ⚠️ `SEMIEJE_PENCA` TIENE QUE COINCIDIR
                                    // con el de `Nopal::colocar` en
                                    // BloqueCompuesto.h: alli se usa para
                                    // espaciar la cadena (alto = 2*semieje) y
                                    // aqui para dibujarla. Si los dos se
                                    // separan, las pencas dejan de tocarse por
                                    // el borde -- se solapan o se despegan -- y
                                    // no hay ningun aviso: compila y se ve mal.
                                    //
                                    // El valor es pequeno a proposito: con 7
                                    // pencas encadenadas dentro de UNA celda,
                                    // cada eslabon solo puede medir una
                                    // fraccion. Con 0.42 la cadena medía mas de
                                    // tres celdas y el acotado la aplastaba
                                    // contra el techo (medido: 85% de las
                                    // pencas saturaban el limite).
                                    const float sLargo  =
                                        Compuesto::Nopal::SEMIEJE * ex.escala;
                                    const float sAncho  = 0.115f * ex.escala;
                                    const float sGrueso = 0.045f * ex.escala;

                                    const float ca = cosf(ex.anguloY);
                                    const float sa = sinf(ex.anguloY);

                                    // Las 8 esquinas de la caja, rotadas en Y y
                                    // volcadas por `inclina`. El volcado desplaza
                                    // la tapa de arriba respecto a la de abajo,
                                    // que es como se vence una penca real.
                                    //
                                    // ⭐ EL UV SE RESUELVE SOLO. `pushCaraTex`
                                    // deduce los dos ejes que varian en cada cara
                                    // y, para las caras GIRADAS, proyecta la
                                    // distancia recorrida sobre el lado en vez de
                                    // la proyeccion en un eje. Por eso una penca
                                    // a 23 grados no sale con la textura
                                    // aplastada: ese trabajo ya estaba hecho.
                                    const float incX = ex.inclina * ca;
                                    const float incZ = ex.inclina * sa;

                                    // ========================================
                                    // ⭐⭐ LA PENCA ES UN OVALO, NO UNA CAJA
                                    // ========================================
                                    // PEDIDO: "que puedan tener mas figuras las
                                    // pencas y que la textura este acorde a la
                                    // forma sin deformarse o tener partes
                                    // invisibles".
                                    //
                                    // Antes eran 8 esquinas: un ladrillo. Un
                                    // cladodio de Opuntia es un OVALO EN LAGRIMA
                                    // --estrecho en el cuello por donde nace,
                                    // ancho en el vientre, redondeado arriba--
                                    // y eso no se puede insinuar con 4 vertices
                                    // por tapa.
                                    //
                                    // Ahora se construye por RODAJAS: N niveles
                                    // a lo alto, cada uno con su semiancho. El
                                    // perfil de anchos es lo que da la figura, y
                                    // va en una tabla por FORMA -- de ahi salen
                                    // las "mas figuras" que pediste, sin tocar
                                    // la geometria.
                                    //
                                    // ⭐ POR QUE NO SE DEFORMA LA TEXTURA.
                                    //
                                    // Cada rodaja recibe su franja de UV segun su
                                    // ALTURA REAL dentro de la penca (v = t), no
                                    // "la textura entera estirada". Asi el pixel
                                    // sigue siendo cuadrado aunque la rodaja sea
                                    // estrecha, que es justo lo que evita el
                                    // aplastamiento.
                                    //
                                    // ⭐ POR QUE NO HAY PARTES INVISIBLES.
                                    //
                                    // El cinturon de cada rodaja se cierra con
                                    // sus CUATRO costados y ademas se emiten la
                                    // tapa de abajo y la de arriba. Antes, con
                                    // la caja, las tapas existian pero los lados
                                    // de una penca girada compartian plano con
                                    // su gemela y el culling se comia uno de los
                                    // dos.
                                    constexpr int RODAJAS = 5;

                                    // LAS FIGURAS. Cada fila es el semiancho
                                    // relativo de las 5 rodajas, de la base a la
                                    // punta. Son siluetas reales de cladodio:
                                    //
                                    //   0 LAGRIMA  el canonico: cuello fino,
                                    //             vientre ancho, punta redonda.
                                    //   1 RAQUETA  casi tan ancho arriba como en
                                    //             el medio: la penca madura.
                                    //   2 LANCEOLA alargado y estrecho: los
                                    //             brotes jovenes.
                                    //   3 ABANICO  se ensancha hacia arriba: las
                                    //             pencas de borde.
                                    static const float FIGURAS[4][RODAJAS] = {
                                        { 0.42f, 0.82f, 1.00f, 0.88f, 0.46f },
                                        { 0.55f, 0.90f, 1.00f, 0.96f, 0.70f },
                                        { 0.38f, 0.66f, 0.80f, 0.70f, 0.34f },
                                        { 0.34f, 0.62f, 0.86f, 1.00f, 0.74f },
                                    };
                                    // La figura sale del hash: es estable y
                                    // distinta en cada penca de la cadena.
                                    const int figura = (int)(
                                        Compuesto::Nopal::aleatorio01(
                                            Compuesto::Nopal::hashPos(
                                                (int)wx, (int)wy, (int)wz,
                                                Compuesto::Nopal::semillaDe(block))
                                            ^ (unsigned)(ip * 0x27D4EB2Du), 7)
                                        * 4.0f) & 3;

                                    // Un punto del contorno de la rodaja `r`.
                                    // `lado` 0..3 recorre el perimetro: la penca
                                    // es fina en Z y ancha en X, asi que el
                                    // contorno es un rectangulo achatado al que
                                    // el perfil le da la curva.
                                    auto vert = [&](int r, int lado,
                                                    float& ox, float& oy, float& oz) {
                                        const float t = (float)r / (float)(RODAJAS - 1);
                                        const float w = FIGURAS[figura][r];
                                        // -1 o +1 en cada eje segun el lado.
                                        const float sx = (lado == 0 || lado == 3) ? -1.0f : 1.0f;
                                        const float sz = (lado < 2) ? -1.0f : 1.0f;

                                        const float lx = sx * sAncho  * w;
                                        const float lz = sz * sGrueso * w;
                                        const float ly = (t * 2.0f - 1.0f) * sLargo;

                                        const float rx = lx * ca - lz * sa;
                                        const float rz = lx * sa + lz * ca;
                                        // El volcado crece con la altura: la
                                        // penca se vence poco a poco, no de
                                        // golpe a media altura como antes.
                                        ox = ex.cx + rx + incX * t;
                                        oy = ex.cy + ly;
                                        oz = ex.cz + rz + incZ * t;
                                    };
                                    // --- EL CINTURON: rodaja con rodaja ---
                                    //
                                    // Cada par de rodajas consecutivas se cose
                                    // por sus cuatro costados. De ahi sale la
                                    // superficie curva: el ancho cambia de una
                                    // rodaja a la siguiente, asi que el costado
                                    // no es vertical sino inclinado, y es eso lo
                                    // que redondea el perfil.
                                    for (int r = 0; r + 1 < RODAJAS; ++r) {
                                        for (int lado = 0; lado < 4; ++lado) {
                                            const int l2 = (lado + 1) & 3;
                                            float ax,ay,az, bx2,by2,bz2;
                                            float cx2,cy2,cz2, dx2,dy2,dz2;
                                            vert(r,     lado, ax,  ay,  az);
                                            vert(r,     l2,   bx2, by2, bz2);
                                            vert(r + 1, l2,   cx2, cy2, cz2);
                                            vert(r + 1, lado, dx2, dy2, dz2);
                                            pushCaraTex(texture,
                                                        ax,  ay,  az,
                                                        bx2, by2, bz2,
                                                        cx2, cy2, cz2,
                                                        dx2, dy2, dz2);
                                        }
                                    }

                                    // --- LAS DOS TAPAS ---
                                    //
                                    // Sin ellas la penca se ve HUECA por los
                                    // extremos: un tubo abierto. Son el caso de
                                    // "partes invisibles" mas facil de olvidar,
                                    // porque solo se notan mirando desde arriba
                                    // o desde abajo.
                                    //
                                    // El winding de la de abajo va al reves que
                                    // el de la de arriba: las dos miran hacia
                                    // fuera de la penca, que es lo que espera
                                    // GL_CULL_FACE(GL_BACK).
                                    {
                                        float t0[4][3], t1[4][3];
                                        for (int lado = 0; lado < 4; ++lado) {
                                            vert(0, lado,
                                                 t0[lado][0], t0[lado][1], t0[lado][2]);
                                            vert(RODAJAS - 1, lado,
                                                 t1[lado][0], t1[lado][1], t1[lado][2]);
                                        }
                                        pushCaraTex(texture,
                                            t0[0][0],t0[0][1],t0[0][2],
                                            t0[3][0],t0[3][1],t0[3][2],
                                            t0[2][0],t0[2][1],t0[2][2],
                                            t0[1][0],t0[1][1],t0[1][2]);
                                        pushCaraTex(texture,
                                            t1[0][0],t1[0][1],t1[0][2],
                                            t1[1][0],t1[1][1],t1[1][2],
                                            t1[2][0],t1[2][1],t1[2][2],
                                            t1[3][0],t1[3][1],t1[3][2]);
                                    }
                                }
                            }

                        } else if (Acicula::esAciculaOcote(block)) {
                            // ================================================
                            // ⭐ LOS MECHONES DE ACICULAS DEL OCOTE
                            // ================================================
                            // La hoja del pino no tapa una cara: es una AGUJA,
                            // y no crece suelta sino en FASCICULOS -- manojos
                            // de 5 abrazados por una vaina en la base.
                            //
                            // Asi que la celda no emite un sprite en cruz de
                            // dos planos, sino VARIOS MECHONES repartidos de
                            // forma RADIAL, que es la palabra que usa la
                            // descripcion botanica: los fasciculos salen en
                            // todas las direcciones alrededor de la ramilla.
                            //
                            // Cada mechon son dos quads cruzados en su propio
                            // eje, asi que se ve desde cualquier angulo. Es
                            // 2.5D: planos con textura que juntos se leen como
                            // masa, dejando pasar la luz entre ellos -- que es
                            // lo que hace un pino y no hacia un cubo opaco.
                            //
                            // Ver src/AciculaOcote.h para la biologia de la
                            // que salen las proporciones.
                            // Este chunk tiene follaje, asi que entra en el
                            // refresco por cercania del jugador. Se anota aqui
                            // porque es donde ya sabemos que hay una acicula:
                            // preguntarlo aparte costaria recorrer el chunk.
                            chunk->tieneAciculas = true;

                            // ================================================
                            // ⭐ LA LUZ DE LA HOJA: DE FUERA, NO DE DENTRO
                            // ================================================
                            // BUG QUE ESTO CORRIGE: el follaje del ocote salia
                            // CASI NEGRO, sobre todo en el interior de la copa.
                            //
                            // La causa: `cr/cg/cb` vienen de
                            // faceLightFactor(x,y,z, 0,0,0), o sea la luz de la
                            // PROPIA celda. Para una mata de hierba eso esta
                            // bien --esta suelta, le da el cielo-- pero una
                            // acicula vive DENTRO de una copa densa, rodeada de
                            // mas acicula y de rama. Su celda tiene skylight
                            // bajo, asi que el mechon entero se pintaba con esa
                            // luz de sotobosque.
                            //
                            // Y es fisicamente al reves: los mechones SOBRESALEN
                            // de la celda --miden hasta 0.78 de bloque y apuntan
                            // en todas direcciones-- asi que la mayoria de sus
                            // agujas estan en el AIRE de al lado, no en el
                            // interior oscuro. La luz que les da es la del aire
                            // que las rodea.
                            //
                            // Se toma la MEJOR de las seis vecinas y de la
                            // propia. Es barato (seis lecturas ya cacheadas),
                            // no necesita smooth lighting, y hace que la copa
                            // se vea iluminada por fuera y en penumbra por
                            // dentro, que es justo como se ve un pino.
                            float luzHoja = faceLightFactor(x, y, z, 0, 0, 0);
                            {
                                static const int VEC[6][3] = {
                                    { 0, 1, 0}, { 0,-1, 0}, { 1, 0, 0},
                                    {-1, 0, 0}, { 0, 0, 1}, { 0, 0,-1}
                                };
                                for (const auto& v : VEC) {
                                    const float l =
                                        faceLightFactor(x, y, z, v[0], v[1], v[2]);
                                    if (l > luzHoja) luzHoja = l;
                                }
                            }

                            // El tinte de la copa: las agujas del interior
                            // quedan algo mas apagadas que las del borde, que
                            // es lo que da profundidad al follaje en vez de un
                            // color plano. 0.88 es suave a proposito -- el
                            // objetivo era quitar la oscuridad, no cambiarla
                            // por un verde lavado.
                            constexpr float TINTE_COPA = 0.88f;

                            auto tope1h = [](float v) { return v > 1.0f ? 1.0f : v; };
                            const float hr = tope1h(luzHoja * lightColorR * TINTE_COPA);
                            const float hg = tope1h(luzHoja * lightColorG * TINTE_COPA);
                            const float hb = tope1h(luzHoja * lightColorB * TINTE_COPA);

                            // ================================================
                            // ⭐ DONDE HAY MADERA ALREDEDOR DE ESTA CELDA
                            // ================================================
                            // Es lo que decide que parte del follaje sale
                            // TIESA y que parte cuelga: la acicula que nace
                            // de una rama esta sujeta; la que da al aire, no.
                            //
                            // Se mira una vez por celda --seis lecturas ya
                            // cacheadas-- y sirve para los ~14 mechones que
                            // salgan de ella.
                            //
                            // Cuenta como madera el tronco, la rama suelta y
                            // la celda compartida hoja+rama, que por dentro
                            // lleva su rama. Las 64 combinaciones posibles de
                            // estos seis bits son las que dan la variedad de
                            // siluetas de la copa.
                            uint8_t maderaAlrededor = 0;
                            for (int L = 0; L < 6; ++L) {
                                const BlockType vn = getNeighborBlockCached(
                                    x, y, z,
                                    Acicula::VECINOS_MADERA[L][0],
                                    Acicula::VECINOS_MADERA[L][1],
                                    Acicula::VECINOS_MADERA[L][2]);

                                const bool esMadera =
                                    isRama(vn) || esTroncoDeArbol(vn) ||
                                    vn == BLOCK_LEAVES_OCOTE_RAMA ||
                                    vn == BLOCK_LEAVES_OCOTE_CHINO_RAMA;

                                if (esMadera) maderaAlrededor |= (uint8_t)(1u << L);
                            }

                            // La propia celda compartida lleva la rama DENTRO,
                            // asi que su follaje nace de madera aunque no
                            // tenga ni un vecino leñoso. Sin esto, una rama
                            // aislada dentro de la copa tendria sus agujas
                            // colgando como si estuviera al aire.
                            if (block == BLOCK_LEAVES_OCOTE_RAMA ||
                                block == BLOCK_LEAVES_OCOTE_CHINO_RAMA) {
                                maderaAlrededor |= Acicula::MADERA_ABAJO;
                            }

                            // El tope lo fija AciculaOcote.h, que es donde se
                            // decide cuantos mechones puede pedir una celda.
                            // Cuando estaba escrito a mano aqui (un 12
                            // literal), subir la densidad en el header habria
                            // dejado el array corto sin que nada avisara.
                            Acicula::Mechon mech[Acicula::MAX_MECHONES];

                            // ================================================
                            // ⭐ LOD DE ACICULAS: MENOS MECHONES DE LEJOS
                            // ================================================
                            // MEDIDO: el follaje de ocote era el 75-85% de las
                            // caras del mundo. Una celda de acicula emite 14
                            // mechones x 2 planos cruzados x 2 caras = 56
                            // quads, frente a los 6 de un cubo normal. Un
                            // ocote entero son ~6.700 caras.
                            //
                            // Los 14 mechones estan justificados DE CERCA, y
                            // su propio comentario lo dice: "con 6 la copa se
                            // leia como sprites CONTABLES... con 14 el ojo
                            // deja de contarlos". Eso es cierto a diez metros.
                            // A cincuenta, con niebla encima, no se distingue
                            // un pino de una mancha verde -- y ahi se estan
                            // pagando 56 quads por celda para nada.
                            //
                            // ⚠️ SE RECORTA CON `maxSalida`, NO TOCANDO LA
                            // TABLA DE LA ESPECIE. Es lo que hace que esto sea
                            // gratis: MechonesDe reparte los mechones con una
                            // espiral de Fibonacci sobre la esfera, que se
                            // redistribuye sola para cualquier n. O sea que
                            // con 5 mechones la copa sigue siendo radial y
                            // equilibrada, solo menos tupida -- no se queda un
                            // lado pelado, que es lo que pasaria recortando
                            // los ultimos de la lista.
                            //
                            // La distancia se mide en horizontal y por celda.
                            // El jugador viene de g_hojaJugador*, los mismos
                            // escalares que ya usa el viento de la hoja (ver
                            // su nota: se leen sin sincronizar a proposito, y
                            // un frame de desfase aqui solo puede cambiar el
                            // detalle de una copa lejana).
                            int topeMech = Acicula::MAX_MECHONES;
                            {
                                const float ddx = wx - g_hojaJugadorX;
                                const float ddz = wz - g_hojaJugadorZ;
                                const float d2  = ddx * ddx + ddz * ddz;

                                // Los cortes son en bloques al cuadrado para
                                // no pagar una raiz por celda de follaje.
                                //   < 32 bloques : copa completa, como antes
                                //   < 64 bloques : la mitad
                                //   mas alla     : lo minimo que sigue
                                //                  leyendose como follaje
                                if      (d2 < 32.0f * 32.0f) topeMech = Acicula::MAX_MECHONES;
                                else if (d2 < 64.0f * 64.0f) topeMech = 7;
                                else                          topeMech = 4;
                            }

                            const int nMech = Acicula::MechonesDe(
                                block, (int)wx, (int)wy, (int)wz,
                                mech, topeMech, maderaAlrededor);

                            // Emite un quad plano orientado libremente. Es como
                            // pushQuad pero sin obligar a que sea vertical: un
                            // mechon apunta hacia donde le toca.
                            // ⭐ LA HOJA SE DOBLA, Y SE DOBLA POR DONDE DEBE.
                            //
                            // Los cuatro vertices del quad NO son
                            // intercambiables: A y B son la BASE del mechon --
                            // donde el fasciculo nace de la ramilla -- y C y D
                            // son la PUNTA libre. Por eso el desplazamiento se
                            // aplica con t01 = 0 a los dos primeros y t01 = 1 a
                            // los dos ultimos.
                            //
                            // Ese reparto es lo que produce el efecto pedido:
                            // la hoja se VENCE en arco en vez de trasladarse
                            // entera, porque su punto de anclaje se queda
                            // exactamente donde estaba. Ver la nota sobre la
                            // viga en voladizo en AciculaOcote.h.
                            //
                            // El vertice se deforma en coordenadas de MUNDO
                            // (wx+P), que es donde vive el jugador: la hoja
                            // tiene que reaccionar a donde esta el, no a su
                            // posicion dentro del voxel.
                            // La fase entra por PARAMETRO y no por captura: la
                            // lambda se define una vez, fuera del bucle, y cada
                            // mechon tiene la suya.
                            auto quadLibre = [&](float faseMech, float sujMech,
                                                 float ax, float ay, float az,
                                                 float bx, float by, float bz,
                                                 float cx, float cy, float cz,
                                                 float dx2, float dy2, float dz2) {
                                const float P[4][3] = {
                                    {ax,ay,az}, {bx,by,bz}, {cx,cy,cz}, {dx2,dy2,dz2}
                                };
                                // Cuanto de libre esta cada vertice: 0 pegado a
                                // la rama, 1 en el extremo que ondea.
                                const float LIBRE[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
                                const float T[4][2] = {
                                    {U0,U0}, {U1,U0}, {U1,U1}, {U0,U1}
                                };
                                // Las dos caras: un mechon se ve por delante y
                                // por detras, como cualquier sprite.
                                for (int cara = 0; cara < 2; ++cara) {
                                    for (int k = 0; k < 4; ++k) {
                                        const int i = (cara == 0) ? k : (3 - k);
                                        const float vx = wx + P[i][0];
                                        const float vy = wy + P[i][1];
                                        const float vz = wz + P[i][2];

                                        float ddx, ddy, ddz;
                                        Acicula::DesplazarHoja(
                                            vx, vy, vz, LIBRE[i], faseMech,
                                            g_hojaTiempo,
                                            g_hojaJugadorX, g_hojaJugadorY,
                                            g_hojaJugadorZ,
                                            ddx, ddy, ddz, sujMech);

                                        verts.push_back(vx + ddx);
                                        verts.push_back(vy + ddy);
                                        verts.push_back(vz + ddz);
                                        // La luz del follaje, no la de la celda
                                        // (ver la nota de luzHoja arriba).
                                        cols.push_back(hr); cols.push_back(hg);
                                        cols.push_back(hb); cols.push_back(ca);
                                        uvCoords.push_back(T[i][0]);
                                        uvCoords.push_back(T[i][1]);
                                    }
                                    facesRendered++;
                                }
                            };

                            for (int i = 0; i < nMech; ++i) {
                                const Acicula::Mechon& m = mech[i];

                                // La punta del mechon.
                                const float px = m.ox + m.dx * m.largo;
                                const float py = m.oy + m.dy * m.largo;
                                const float pz = m.oz + m.dz * m.largo;

                                // Dos ejes perpendiculares a la direccion, para
                                // cruzar los planos alrededor de ella. Se toma
                                // el eje del mundo menos alineado con la
                                // direccion: asi el producto vectorial nunca
                                // sale degenerado.
                                float ux, uy, uz;
                                if (std::fabs(m.dy) < 0.9f) {
                                    ux = -m.dz; uy = 0.0f; uz = m.dx;   // d x Y
                                } else {
                                    ux = 1.0f;  uy = 0.0f; uz = 0.0f;
                                }
                                float ul = std::sqrt(ux*ux + uy*uy + uz*uz);
                                if (ul > 1e-4f) { ux/=ul; uy/=ul; uz/=ul; }

                                // El segundo eje: perpendicular a los otros dos.
                                float vx2 = m.dy*uz - m.dz*uy;
                                float vy2 = m.dz*ux - m.dx*uz;
                                float vz2 = m.dx*uy - m.dy*ux;

                                // ⭐ EL LADEO: GIRAR LOS DOS EJES ALREDEDOR DE
                                //    LA DIRECCION DEL MECHON.
                                //
                                // Hasta aqui `u` salia siempre del producto
                                // vectorial con el eje Y del mundo, asi que
                                // TODOS los mechones cruzaban sus planos en la
                                // misma orientacion relativa. Mirando la copa
                                // se veia el patron: cruces alineadas entre si.
                                //
                                // Girar la pareja (u,v) sobre `d` no cambia que
                                // sigan siendo perpendiculares a la direccion
                                // --por eso el sprite no se deforma-- pero deja
                                // cada mechon presentando su cara con un angulo
                                // propio. Es el "ligeramente inclinado" que
                                // convierte una rejilla en follaje.
                                //
                                // Como u y v ya son ortonormales y estan sobre
                                // el plano perpendicular a d, la rotacion es la
                                // de 2D de toda la vida sobre ese plano: no
                                // hace falta Rodrigues ni una matriz.
                                {
                                    const float cs = std::cos(m.ladeo);
                                    const float sn = std::sin(m.ladeo);
                                    const float nux = ux*cs + vx2*sn;
                                    const float nuy = uy*cs + vy2*sn;
                                    const float nuz = uz*cs + vz2*sn;
                                    vx2 = vx2*cs - ux*sn;
                                    vy2 = vy2*cs - uy*sn;
                                    vz2 = vz2*cs - uz*sn;
                                    ux = nux; uy = nuy; uz = nuz;
                                }

                                const float a = m.ancho * 0.5f;

                                // ⭐ EL MECHON SE ABRE HACIA LA PUNTA.
                                //
                                // En la base todas las aciculas salen juntas de
                                // la vaina, y hacia el extremo se separan. Por
                                // eso el quad es un TRAPECIO, estrecho abajo y
                                // ancho arriba, en vez de un rectangulo.
                                const float aBase = a * 0.25f;

                                // Plano 1, sobre el eje u.
                                quadLibre(m.fase, m.sujecion,
                                    m.ox - ux*aBase, m.oy - uy*aBase, m.oz - uz*aBase,
                                    m.ox + ux*aBase, m.oy + uy*aBase, m.oz + uz*aBase,
                                    px   + ux*a,     py   + uy*a,     pz   + uz*a,
                                    px   - ux*a,     py   - uy*a,     pz   - uz*a);

                                // Plano 2, cruzado sobre el eje v.
                                quadLibre(m.fase, m.sujecion,
                                    m.ox - vx2*aBase, m.oy - vy2*aBase, m.oz - vz2*aBase,
                                    m.ox + vx2*aBase, m.oy + vy2*aBase, m.oz + vz2*aBase,
                                    px   + vx2*a,     py   + vy2*a,     pz   + vz2*a,
                                    px   - vx2*a,     py   - vy2*a,     pz   - vz2*a);
                            }

                        } else {
                            // Diagonal 1: esquina (lo,lo) -> (hi,hi)
                            pushQuad(lo, lo, hi, hi);
                            // Diagonal 2: esquina (lo,hi) -> (hi,lo)
                            pushQuad(lo, hi, hi, lo);
                        }

                        continue;  // no emitir las 6 caras del cubo
                    }

                    // ⭐ GREEDY MESHING: los bloques normales se emiten en la
                    // pasada greedy de más abajo, que fusiona caras contiguas
                    // con la misma textura y luz en un solo quad. Por este
                    // bucle solo siguen agua y lava, que tienen transparencia,
                    // animación y color propios y no se fusionan.
                    if (!isWater && !isLava) continue;

                    // ========================================================
                    // ⭐ LA ALTURA DEL AGUA: AQUI ES DONDE SE VE EL NIVEL
                    // ========================================================
                    // Una celda de agua ya no llena siempre el cubo: ocupa la
                    // fraccion que le toca por su nivel (8/8 llena, 4/8 media,
                    // 1/8 una lamina). Es lo que hace que el agua derramada se
                    // vea BAJAR por escalones en vez de desaparecer de golpe.
                    //
                    // La lava sigue llenando el cubo entero: su sistema de
                    // niveles es el viejo y no se toca aqui.
                    const float altura = isWater
                        ? Compuesto::Agua::alturaVisual(block)
                        : 1.0f;

                    // La cota de la superficie, en coordenadas de mundo. Todas
                    // las caras la usan, asi que el techo y los cuatro lados no
                    // pueden descuadrarse entre si.
                    const float ySup = wy + altura;

                    // ⭐ VHFE: SUPERFICIE CONTINUA, NO CUBOS.
                    // PEDIDO: "No renderices el agua mediante cubos individuales
                    // [...] interpolacion de alturas, superficies conectadas".
                    //
                    // Cada ESQUINA de la celda toma la media de la altura de las
                    // (hasta cuatro) celdas de agua que la comparten; si alguna
                    // tiene agua encima, la esquina llega arriba del todo. Como
                    // las cuatro celdas calculan lo mismo para la esquina que
                    // comparten, la superficie queda cosida: una rampa suave de
                    // la celda llena a la lamina, sin escalones ni paredes.
                    //   orden: (0,0) (0,1) (1,1) (1,0)
                    float hEsq[4] = { altura, altura, altura, altura };
                    float alphaLiquido = 0.6f;
                    float vTipoAgua = 0.0f;     // el tipo de agua, en la parte entera de V (ver AguaTipo.h)
                    bool cae = false;
                    bool bordeDeCascada = false;
                    // ¿La celda (relativa) es agua que cae? (ver EL CHORRO ENTERO, mas abajo)
                    auto aireAlLado = [&](int dx, int dy, int dz) {
                        return getNeighborBlockCached(x, y, z, dx - 1, dy, dz) == BLOCK_AIR ||
                               getNeighborBlockCached(x, y, z, dx + 1, dy, dz) == BLOCK_AIR ||
                               getNeighborBlockCached(x, y, z, dx, dy, dz - 1) == BLOCK_AIR ||
                               getNeighborBlockCached(x, y, z, dx, dy, dz + 1) == BLOCK_AIR;
                    };
                    auto esChorroEn = [&](int dx, int dy, int dz) -> bool {
                        const BlockType b = (dx | dy | dz) == 0 ? block : getNeighborBlockCached(x, y, z, dx, dy, dz);
                        if (!esAguaCualquiera(b)) return false;
                        if (Compuesto::Agua::estaCayendo(b)) return true;
                        const BlockType d = getNeighborBlockCached(x, y, z, dx, dy - 1, dz);
                        if (d == BLOCK_AIR) return true;
                        return esAguaCualquiera(d) && aireAlLado(dx, dy - 1, dz) && aireAlLado(dx, dy, dz);
                    };
                    int tipoAguaCelda = 0;      // AguaTipo: la forma de la cascada depende de el
                    float kEsq[4] = { 1.0f, 1.0f, 1.0f, 1.0f };       // el oscurecido de cada esquina, sobre el de la celda
                    int olaEsq[4] = { 0, 0, 0, 0 };                   // el oleaje de cada esquina (ver Oleaje.h)
                    if (isWater) {
                        const bool aguaEncima = esAguaCualquiera(getNeighborBlockCached(x, y, z, 0, 1, 0));
                        if (aguaEncima) {
                            hEsq[0] = hEsq[1] = hEsq[2] = hEsq[3] = 1.0f;
                        } else {
                            auto aguaEn = [&](int dx, int dz, float& h) -> bool {
                                const BlockType v = (dx == 0 && dz == 0) ? block : getNeighborBlockCached(x, y, z, dx, 0, dz);
                                if (!esAguaCualquiera(v)) return false;
                                h = esAguaCualquiera(getNeighborBlockCached(x, y, z, dx, 1, dz))
                                        ? 1.0f : Compuesto::Agua::alturaVisual(v);
                                return true;
                            };
                            static const int ESQ[4][2] = { {0, 0}, {0, 1}, {1, 1}, {1, 0} };
                            for (int e = 0; e < 4; ++e) {
                                float suma = 0.0f, hmax = 0.0f;
                                int nAgua = 0;
                                for (int ax = ESQ[e][0] - 1; ax <= ESQ[e][0]; ++ax)
                                    for (int az = ESQ[e][1] - 1; az <= ESQ[e][1]; ++az) {
                                        float h = 0.0f;
                                        if (!aguaEn(ax, az, h)) continue;
                                        suma += h;
                                        ++nAgua;
                                        if (h > hmax) hmax = h;
                                    }
                                hEsq[e] = hmax >= 1.0f ? 1.0f : (nAgua > 0 ? suma / (float)nAgua : altura);
                            }
                        }
                        // ⭐ COLOR Y OPACIDAD SEGUN LA PROFUNDIDAD (absorcion de la
                        // luz): el agua somera es clara y se ve el fondo; la honda,
                        // oscura y densa. Y el agua que CAE (sin apoyo debajo) va
                        // blanqueada: la espuma de la cascada.
                        const int hondura = honduraDeColumna(x, y, z, 0, 0);
                        const BlockType debajoAgua = getNeighborBlockCached(x, y, z, 0, -1, 0);
                        cae = debajoAgua == BLOCK_AIR ||
                                         (esAguaCualquiera(debajoAgua) && Compuesto::Agua::volumenDe(debajoAgua) < 200 && !aguaEncima && altura < 0.5f);
                        // ⭐ EL CHORRO ENTERO (2026-12-15, ver render/ChorroAgua.h).
                        // MEDIDO (foto del banco 'K'): el motor del agua (VHFE) NUNCA marca
                        // CAYENDO -- conVolumen la borra --, asi que el chorro no se veia:
                        // las celdas del medio de la columna salian como agua quieta. Se
                        // decide por la FORMA: agua con aire debajo, o con agua debajo que
                        // tiene aire al lado (una columna al aire). Un estanque no tiene
                        // aire junto a su agua de dentro: no se confunde.
                        // El BORDE (el agua que se asoma, sin agua encima, con chorro debajo)
                        // era la lamina inclinada finisima de la captura del usuario.
                        cae = cae || esChorroEn(0, 0, 0);
                        bordeDeCascada = !aguaEncima && cae && esChorroEn(0, -1, 0);
                        alphaLiquido = 0.40f + 0.0375f * (float)hondura;
                        if (altura < 0.2f && hondura == 0) alphaLiquido = 0.32f;     // una lamina: casi transparente
                        {
                            // ⭐ QUE AGUA ES ESTA (render/AguaTipo.h). Cuantas de sus
                            // ocho vecinas son agua: un charco suelto tiene pocas.
                            int vecinasAgua = 0;
                            for (int ax = -1; ax <= 1; ++ax)
                                for (int az = -1; az <= 1; ++az)
                                    if ((ax | az) != 0 && esAguaCualquiera(getNeighborBlockCached(x, y, z, ax, 0, az))) ++vecinasAgua;
                            const int tipoA = AguaTipo::clasificar(chunk->biomaColumna[x][z],
                                Compuesto::Agua::tieneCorriente(block), Oleaje::esCotaDeMar(worldY),
                                hondura, vecinasAgua);
                            vTipoAgua = AguaTipo::codigoV(tipoA);
                            tipoAguaCelda = tipoA;
                            if (tipoA == AguaTipo::SUELTA) alphaLiquido = 0.21f;   // camino sin shader: igual de transparente
                        }
                        // (Oleaje::sombraDeFondo: el mismo oscuro que antes, pero a
                        // los 12 bloques de fondo y no a los 6 -- cambia mas despacio.)
                        const float oscuro = 1.0f - Oleaje::sombraDeFondo((float)hondura);
                        lightColorR *= oscuro * 0.95f;
                        lightColorG *= oscuro;
                        // ⭐ LA HONDURA, POR ESQUINA. Iba por celda y, al ser el agua
                        // translucida, cada casilla con mas fondo se veia como un
                        // CUBO oscuro bajo la superficie. Ahora cada esquina lleva
                        // la media de las columnas que la comparten y el color (y
                        // con el la transparencia) cambia en degradado.
                        if (!aguaEncima) {
                            float hond[3][3];
                            bool hayAguaEn[3][3];
                            // ⭐ EL OLEAJE (Oleaje.h). Cada columna dice cuanto se
                            // mueve (por su fondo, y si es mar) y cada esquina
                            // lleva la media de las que la comparten: asi las
                            // cuatro celdas de una esquina calculan lo mismo y la
                            // superficie no se rasga. Una columna de tierra cuenta
                            // como cero -- la ola muere en la orilla --; el aire
                            // no cuenta.
                            float olaCol[3][3];
                            bool tierraEn[3][3];
                            const bool cotaDeMar = Oleaje::esCotaDeMar(worldY);
                            for (int ax = -1; ax <= 1; ++ax)
                                for (int az = -1; az <= 1; ++az) {
                                    const BlockType v = (ax == 0 && az == 0) ? block : getNeighborBlockCached(x, y, z, ax, 0, az);
                                    hayAguaEn[ax + 1][az + 1] = esAguaCualquiera(v);
                                    const int h = hayAguaEn[ax + 1][az + 1] ? honduraDeColumna(x, y, z, ax, az) : 0;
                                    hond[ax + 1][az + 1] = (float)h;
                                    tierraEn[ax + 1][az + 1] = !hayAguaEn[ax + 1][az + 1] && v != BLOCK_AIR && !isCrossSprite(v);
                                    olaCol[ax + 1][az + 1] = hayAguaEn[ax + 1][az + 1]
                                        ? Oleaje::amplitudDeColumna(h, Compuesto::Agua::tieneCorriente(v), cotaDeMar) : 0.0f;
                                }
                            static const int ESQH[4][2] = { {0, 0}, {0, 1}, {1, 1}, {1, 0} };
                            for (int e = 0; e < 4; ++e) {
                                float suma = 0.0f;
                                int nH = 0;
                                for (int ax = ESQH[e][0]; ax <= ESQH[e][0] + 1; ++ax)
                                    for (int az = ESQH[e][1]; az <= ESQH[e][1] + 1; ++az)
                                        if (hayAguaEn[ax][az]) { suma += hond[ax][az]; ++nH; }
                                const float media = nH > 0 ? suma / (float)nH : (float)hondura;
                                kEsq[e] = (1.0f - Oleaje::sombraDeFondo(media)) / oscuro;
                                float sumaOla = 0.0f;
                                int nOla = 0;
                                for (int ax = ESQH[e][0]; ax <= ESQH[e][0] + 1; ++ax)
                                    for (int az = ESQH[e][1]; az <= ESQH[e][1] + 1; ++az)
                                        if (hayAguaEn[ax][az] || tierraEn[ax][az]) { sumaOla += olaCol[ax][az]; ++nOla; }
                                // Sin shader no hay quien lea el codigo de la U: nada de oleaje.
                                if (nOla > 0 && g_progTerreno.valido()) olaEsq[e] = Oleaje::codigo(sumaOla / (float)nOla);
                                // ⭐ LA ORILLA: EL AGUA SE CURVA HASTA TOCAR EL SUELO.
                                // PEDIDO (2026-12-06): "al estar el oceano o lago en
                                // bloques muy cortos, el agua se curva hasta tocar el
                                // piso, mas en playas". Una esquina que toca TIERRA y
                                // cuyas aguas son todas someras (suelo justo debajo) baja
                                // hasta el suelo: la lamina se adelgaza hasta cero en la
                                // playa, en vez de acabar en un escalon. Las cuatro celdas
                                // de la esquina hacen la misma cuenta: no se rasga. Y se
                                // marca (+16 en el codigo de la U) para que el shader le
                                // ponga la marea, la resaca y la espuma.
                                if (g_progTerreno.valido() && !cae && hEsq[e] < 1.0f) {
                                    bool tocaTierra = false, someras = true;
                                    for (int ax = ESQH[e][0]; ax <= ESQH[e][0] + 1; ++ax)
                                        for (int az = ESQH[e][1]; az <= ESQH[e][1] + 1; ++az) {
                                            if (tierraEn[ax][az]) tocaTierra = true;
                                            if (hayAguaEn[ax][az]) {
                                                const BlockType bajoV = getNeighborBlockCached(x, y, z, ax - 1, -1, az - 1);
                                                if (bajoV == BLOCK_AIR || esAguaCualquiera(bajoV)) someras = false;
                                            }
                                        }
                                    if (tocaTierra && someras) { hEsq[e] = 0.04f; olaEsq[e] += 16; }
                                }
                            }
                        }
                        if (cae) {
                            // ⭐ 2026-12-17, PEDIDO: "has que el agua tenga todas sus texturas
                            // como un bloque". El chorro iba al 55% de blanco: se veia una
                            // franja blanca, no la textura del agua. Ahora apenas aclarado
                            // (agua aireada) y la textura se ve entera (TerrenoGL.h, uvBloque).
                            lightColorR = lightColorR * 0.88f + 0.12f;
                            lightColorG = lightColorG * 0.88f + 0.12f;
                            lightColorB = lightColorB * 0.88f + 0.12f;
                            alphaLiquido = 0.70f;
                            olaEsq[0] = olaEsq[1] = olaEsq[2] = olaEsq[3] = 0;     // el chorro que cae no ondea
                            // ⭐ Y SE MARCA (+32 en la V, sobre el tipo): el shader le hace
                            // correr la textura hacia ABAJO, con rayas de espuma. PEDIDO:
                            // "cuando cae en cascada, una corriente vertical en Y- y espuma".
                            if (g_progTerreno.valido()) vTipoAgua += 32.0f;
                        }
                    }
                    // ⭐ EL AGUA QUE CAE, UN CHORRO PEGADO A LA PARED. PEDIDO: "que
                    // fluya en vertical pegado a la pared si cae de altura [...] y
                    // dependiendo de cuanta agua fluye, la corriente es mas grande
                    // o pequena". La celda que cae no se dibuja como un cubo
                    // entero: su ancho es el del caudal (del 25% al 100%) y se
                    // arrima a la pared maciza que tenga al lado; sin pared, cae
                    // por el centro.
                    float insXa = 0.0f, insXb = 0.0f, insZa = 0.0f, insZb = 0.0f;
                    float huecoChorro = 0.0f;   // bloques de aire bajo un paquete que cae: se tapan
                    bool pieEnAgua = false;     // y el hueco acaba en la superficie de un estanque
                    if (isWater && cae) {
                        // ⭐ UNA PARED DE AGUA (render/ChorroAgua.h). PEDIDO: "que se vea como
                        // nivel 1-8, pero que este como el modelo de las paredes pero de agua
                        // [...] y dependiendo del agua que este hacia atras para una cascada".
                        // Ancho: la casilla entera. Grosor: el caudal que la alimenta, en
                        // octavos. Pegada al lado de donde viene el agua (o a la pared).
                        auto nivelAgua = [](BlockType b) -> int {
                            const int v = Compuesto::Agua::volumenDe(b);
                            return v <= 0 ? 0 : (v + 31) / 32;
                        };
                        struct CeldaCh { BlockType b; bool cae; };
                        const ChorroAgua::Forma fc = ChorroAgua::forma(
                            [&](int dx, int dy, int dz) {
                                const BlockType b = (dx | dy | dz) == 0 ? block : getNeighborBlockCached(x, y, z, dx, dy, dz);
                                return CeldaCh{ b, esAguaCualquiera(b) && esChorroEn(dx, dy, dz) };
                            },
                            [](const CeldaCh& c) { return esAguaCualquiera(c.b); },
                            [](const CeldaCh& c) { return c.cae; },
                            [&](const CeldaCh& c) { return nivelAgua(c.b); },
                            [](const CeldaCh& c) { return llenaSuVoxelFrenteALiquido(c.b); });
                        const ChorroAgua::Recorte rc = ChorroAgua::recorte(fc);
                        insXa = rc.xa; insXb = rc.xb; insZa = rc.za; insZb = rc.zb;
                        // El borde lleva arriba su propio nivel (el agua que se asoma); el
                        // resto del chorro cruza la casilla entera.
                        // ⭐ LOS PAQUETES SE UNEN (2026-12-15). MEDIDO (foto del banco 'K'): el
                        // motor deja caer el agua en paquetes con huecos de aire entre ellos, y
                        // la cascada se veia como rayas sueltas en la pared. Cada paquete cubre
                        // su casilla entera y se ESTIRA hacia abajo hasta tapar el hueco que
                        // tiene debajo (como mucho 6): juntos, un chorro continuo.
                        // Arriba, solo el BORDE (el agua que se asoma con su alimentacion al
                        // lado) lleva su propio nivel; un paquete suelto cruza la casilla.
                        const bool aguaArriba = esAguaCualquiera(getNeighborBlockCached(x, y, z, 0, 1, 0));
                        bool alimentado = false;
                        for (int l = 0; l < 4 && !alimentado; ++l) {
                            static const int LD[4][2] = { {-1, 0}, {1, 0}, {0, -1}, {0, 1} };
                            alimentado = esAguaCualquiera(getNeighborBlockCached(x, y, z, LD[l][0], 0, LD[l][1])) &&
                                         !esChorroEn(LD[l][0], 0, LD[l][1]);
                        }
                        const float hTop = (aguaArriba || !alimentado) ? 1.0f : altura;
                        hEsq[0] = hEsq[1] = hEsq[2] = hEsq[3] = hTop;
                        // ⭐ 2026-12-17: y si debajo del hueco esta la superficie de un estanque,
                        // hasta ella (render/ChorroAgua.h, puenteAbajo): el pie toca el agua.
                        huecoChorro = ChorroAgua::puenteAbajo(
                            [&](int dy) { return getNeighborBlockCached(x, y, z, 0, dy, 0) == BLOCK_AIR; },
                            [&](int dy) -> float {
                                const BlockType b = getNeighborBlockCached(x, y, z, 0, dy, 0);
                                if (!esAguaCualquiera(b) || esChorroEn(0, dy, 0)) return -1.0f;
                                return Compuesto::Agua::alturaVisual(b);
                            },
                            &pieEnAgua);
                    }
                    const float wxA = (float)wx + insXa, wxB = (float)wx + 1.0f - insXb;
                    const float wzA = (float)wz + insZa, wzB = (float)wz + 1.0f - insZb;
                    const float y00 = wy + hEsq[0], y01 = wy + hEsq[1], y11 = wy + hEsq[2], y10 = wy + hEsq[3];

                    // ⭐ EL AGUA NO FLOTA SOBRE UN NIVEL. PEDIDO: "que el agua no
                    // flote sobre los niveles, que el codigo piense que relleno
                    // con un nivel mas un nivel [...] y no [quede] limitado al
                    // final de una casilla".
                    // Si debajo hay una capa parcial (tierra de 3 px, arena de
                    // 5...), el agua de esta celda BAJA hasta tocarla: su fondo y
                    // sus paredes se dibujan desde lo alto de esa capa, no desde
                    // el borde de la casilla.
                    float yFondoAgua = (float)wy - huecoChorro;   // el chorro baja tapando el hueco
                    if (isWater && huecoChorro == 0.0f) {
                        const BlockType bajo = getNeighborBlockCached(x, y, z, 0, -1, 0);
                        if (esNivelParcial(bajo) || esCeldaDeCapas(bajo)) {
                            const float hb = alturaDe(bajo);
                            if (hb < 1.0f) yFondoAgua = (float)wy - (1.0f - hb);
                        }
                    }

                    // ⭐ QUE CARAS SE EMITEN.
                    //
                    // El AGUA usa la regla que conoce la direccion
                    // (deberiaDibujarCaraAgua): con niveles, la respuesta
                    // depende de si la cara mira arriba, abajo o al lado, y
                    // tratarlas por igual era lo que dejaba caras dobles
                    // peleando por el mismo plano -- el agua "vista a traves".
                    //
                    // La LAVA sigue por el camino de siempre: llena el cubo
                    // entero, asi que es simetrica y no necesita saber la
                    // direccion.
                    const bool aguaAlAire = isWater && getNeighborBlockCached(x, y, z, 0, 1, 0) == BLOCK_AIR;
                    auto caraLiquida = [&](BlockType propio, BlockType vecino,
                                           int dy) {
                        // VHFE: entre agua y agua no hay cara (la superficie es continua).
                        (void)dy;
                        if (isWater && esAguaCualquiera(vecino)) return false;
                        // ⭐ LAS CARAS DE LOS LADOS VUELVEN, SOLO DONDE SE VEN.
                        // PEDIDO (el ultimo, que manda): "arregla que las caras de
                        // los lados no se renderizan, haz que ya se dibujen sin dar
                        // lag". Se habian quitado las cuatro paredes del agua, y
                        // donde el agua acaba contra el AIRE -- el borde de un
                        // estanque, un escalon, agua puesta en un hueco -- se veia
                        // un corte: la lamina de arriba flotando sin canto.
                        // Ahora la pared se emite cuando al otro lado no hay agua
                        // ni un bloque macizo (lo decide shouldRenderFace, mas
                        // abajo). Contra el terreno y entre agua y agua sigue sin
                        // haber cara: en un mar o un rio enteros no se anade ni un
                        // triangulo, solo en los bordes al aire. Por eso no pesa.
                        if (isWater && dy == 0 && (esNivelParcial(vecino) || esCeldaDeCapas(vecino)) &&
                            !esTechoColgante(vecino) && alturaDe(vecino) < altura) {
                            // ⭐ LA DENSIDAD: EL AGUA SE ESTIRA HASTA TAPAR EL HUECO
                            // (2026-12-13). PEDIDO: "vera que nivel de bloque hay bajo
                            // el y si hay aire arriba, si cumple todo esto, la textura
                            // se estirara todo lo posible para rellenar cualquier hueco
                            // de aire o bloque". Contra una capa mas baja que su
                            // superficie (tierra de 3 px, arena de 5...) esta pared no
                            // se dibujaba, y entre lo alto de la capa y la superficie
                            // quedaba un hueco de aire por el que se veia el agua por
                            // dentro. Ahora, si la superficie esta al aire y todas sus
                            // esquinas quedan por encima de la capa, la pared baja de
                            // la superficie justo hasta lo alto de la capa (baseLateral):
                            // ni hueco ni dos caras en el mismo plano.
                            if (!aguaAlAire) return false;
                            const float hv = alturaDe(vecino) + 0.02f;
                            return hEsq[0] > hv && hEsq[1] > hv && hEsq[2] > hv && hEsq[3] > hv;
                        }
                        return shouldRenderFace(propio, vecino);
                    };

                    // ⭐ DONDE EMPIEZA LA PARED LATERAL.
                    //
                    // La pared iba SIEMPRE de `wy` (el fondo del cubo) a
                    // `ySup`. Contra una celda de agua mas baja eso dibuja la
                    // parte sumergida DENTRO del vecino: dos superficies
                    // transparentes solapadas, que es la otra mitad del "se ve
                    // a traves del agua".
                    //
                    // Lo que se ve de verdad es solo el ESCALON: de la
                    // superficie del vecino para arriba. Contra cualquier cosa
                    // que no sea agua (terreno, aire) la pared sigue bajando
                    // hasta el fondo, como debe.
                    auto baseLateral = [&](BlockType vecino) -> float {
                        if (!isWater) return (float)wy;
                        // Contra una capa baja: desde lo alto de la capa (ver caraLiquida).
                        if ((esNivelParcial(vecino) || esCeldaDeCapas(vecino)) && !esTechoColgante(vecino) &&
                            alturaDe(vecino) < altura)
                            return (std::max)(yFondoAgua, (float)wy + alturaDe(vecino));
                        if (!esAguaCualquiera(vecino)) return yFondoAgua;
                        return (float)wy + Compuesto::Agua::alturaVisual(vecino);
                    };

                    // Variable para multiplicador de brillo por cara
                    float faceBrightness;

                    // Top face (+Y) - face index 0
                    BlockType topNeighbor = getNeighborBlockCached(x, y, z, 0, 1, 0);
                    if (caraLiquida(block, topNeighbor, 1)) {
                        GLuint texture = texSegura(block, 0);
                        float faceBrightness = 1.0f; // Top = más brillante
                        const float lightFactor = faceLightFactor(x, y, z, 0, 1, 0);
                        float alpha = isTransparent ? alphaLiquido : 1.0f; // Agua/Lava semi-transparente
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        // Vértice 1
                        verts.push_back(wxA); verts.push_back(y00); verts.push_back(wzA);
                        cols.push_back(r * kEsq[0]); cols.push_back(g * kEsq[0]); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[0]); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);
                        // Vértice 2
                        verts.push_back(wxA); verts.push_back(y01); verts.push_back(wzB);
                        cols.push_back(r * kEsq[1]); cols.push_back(g * kEsq[1]); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[1]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);
                        // Vértice 3
                        verts.push_back(wxB); verts.push_back(y11); verts.push_back(wzB);
                        cols.push_back(r * kEsq[2]); cols.push_back(g * kEsq[2]); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[2]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);
                        // Vértice 4
                        verts.push_back(wxB); verts.push_back(y10); verts.push_back(wzA);
                        cols.push_back(r * kEsq[3]); cols.push_back(g * kEsq[3]); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[3]); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        facesRendered++;

                        // (La superficie se ve tambien desde dentro sin hacer nada mas:
                        // el pase del agua no descarta caras traseras. Se probo a
                        // emitirla dos veces y las dos laminas se peleaban: un
                        // rayado sobre todo lo que habia debajo.)
                    }

                    // Bottom face (-Y) - face index 1
                    BlockType bottomNeighbor = getNeighborBlockCached(x, y, z, 0, -1, 0);

                    // ⭐ LA COPA DE LOS OCOTES NO TIENE SUELO.
                    //
                    // ⚠️ ESTE ES EL SEGUNDO SITIO QUE HAY QUE TOCAR, Y ES EL
                    // QUE SE OLVIDA.
                    //
                    // El mesher dibuja las caras por DOS caminos distintos:
                    // este (cara a cara, para bloques que el greedy no fusiona)
                    // y el greedy meshing de mas abajo. Suprimir la cara solo
                    // en el greedy no basta: el follaje pasa por los dos, asi
                    // que la cara inferior seguia saliendo por aqui.
                    //
                    // Que la cara NO SE EMITA es distinto de dibujarla negra o
                    // transparente: no hay geometria, asi que se ve lo que hay
                    // detras -- el interior del follaje y el ramaje. Una cara
                    // transparente seguiria escribiendo en el buffer de
                    // profundidad y taparia lo de dentro.
                    const bool copaSinSuelo =
                        (block == BLOCK_LEAVES_OCOTE ||
                         block == BLOCK_LEAVES_OCOTE_RAMA ||
                         block == BLOCK_LEAVES_OCOTE_CHINO ||
                         block == BLOCK_LEAVES_OCOTE_CHINO_RAMA);

                    // ⭐ EL AGUA ES SU SUPERFICIE. PEDIDO: "solo tendra 2 lugares
                    // donde se vera la textura, desde arriba, y desde dentro del
                    // agua, abajo [...] en geometria, el agua es plana". El agua
                    // ya no tiene cara de abajo (ni paredes, ver caraLiquida): es
                    // UNA lamina, la de su nivel, que se ve por las dos caras. La
                    // unica agua con cuerpo es el chorro que cae.
                    // ⭐ 2026-12-17, PEDIDO (el ultimo, que manda): "has que el agua
                    // tenga todas sus texturas como un bloque". La cara de abajo vuelve
                    // donde un bloque la tendria: contra lo que no es agua y no la tapa
                    // (aire, un cristal, una hoja...). Contra lo macizo la sigue quitando
                    // caraLiquida, y entre agua y agua no hay cara: un lago no gana ni
                    // un triangulo, solo el agua que asoma por debajo (el chorro, un
                    // voladizo).
                    if (!copaSinSuelo && !pieEnAgua && (!isWater || !esAguaCualquiera(bottomNeighbor)) && caraLiquida(block, bottomNeighbor, -1)) {
                        GLuint texture = texSegura(block, 1);
                        faceBrightness = 0.5f; // Bottom = más oscuro
                        const float lightFactor = faceLightFactor(x, y, z, 0, -1, 0);
                        float alpha = isWater ? alphaLiquido : 1.0f;
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        verts.push_back(wxA); verts.push_back(isWater ? yFondoAgua : (float)wy); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(isWater ? yFondoAgua : (float)wy); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(isWater ? yFondoAgua : (float)wy); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(isWater ? yFondoAgua : (float)wy); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        facesRendered++;
                    }

                    // Las CUATRO CARAS LATERALES suben solo hasta ySup, no
                    // hasta el techo del cubo. Si llegaran arriba se veria una
                    // pared de agua por encima de su propia superficie: el
                    // borde de un charco a medias se dibujaria como un vaso
                    // transparente vacio.
                    //
                    // (El borde de ARRIBA de cada pared lleva en la U el mismo codigo
                    // de oleaje que la esquina de la superficie que toca: asi sube
                    // y baja con ella y no queda una rendija entre pared y lamina.)
                    // North face (+Z) - face index 2
                    BlockType northNeighbor = getNeighborBlockCached(x, y, z, 0, 0, 1);
                    if (caraLiquida(block, northNeighbor, 0)) {
                        // El borde inferior de la pared: el escalon, no el fondo.
                        const float yBase = baseLateral(northNeighbor);
                        GLuint texture = texSegura(block, 2);
                        faceBrightness = 0.8f; // N/S faces
                        const float lightFactor = faceLightFactor(x, y, z, 0, 0, 1);
                        float alpha = isWater ? alphaLiquido : 1.0f;
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        verts.push_back(wxA); verts.push_back(yBase); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(yBase); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(y11); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[2]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(y01); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[1]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        facesRendered++;
                    }

                    // South face (-Z) - face index 3
                    BlockType southNeighbor = getNeighborBlockCached(x, y, z, 0, 0, -1);
                    if (caraLiquida(block, southNeighbor, 0)) {
                        // El borde inferior de la pared: el escalon, no el fondo.
                        const float yBase = baseLateral(southNeighbor);
                        GLuint texture = texSegura(block, 3);
                        faceBrightness = 0.8f; // N/S faces
                        const float lightFactor = faceLightFactor(x, y, z, 0, 0, -1);
                        float alpha = isWater ? alphaLiquido : 1.0f;
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        verts.push_back(wxB); verts.push_back(yBase); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(yBase); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(y00); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[0]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(y10); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[3]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        facesRendered++;
                    }

                    // East face (+X) - face index 4
                    BlockType eastNeighbor = getNeighborBlockCached(x, y, z, 1, 0, 0);
                    if (caraLiquida(block, eastNeighbor, 0)) {
                        // El borde inferior de la pared: el escalon, no el fondo.
                        const float yBase = baseLateral(eastNeighbor);
                        GLuint texture = texSegura(block, 4);
                        faceBrightness = 0.6f; // E/W faces = más oscuro
                        const float lightFactor = faceLightFactor(x, y, z, 1, 0, 0);
                        float alpha = isWater ? alphaLiquido : 1.0f;
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        verts.push_back(wxB); verts.push_back(yBase); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(yBase); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(y10); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[3]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxB); verts.push_back(y11); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[2]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        facesRendered++;
                    }

                    // West face (-X) - face index 5
                    BlockType westNeighbor = getNeighborBlockCached(x, y, z, -1, 0, 0);
                    if (caraLiquida(block, westNeighbor, 0)) {
                        // El borde inferior de la pared: el escalon, no el fondo.
                        const float yBase = baseLateral(westNeighbor);
                        GLuint texture = texSegura(block, 5);
                        faceBrightness = 0.6f; // E/W faces = más oscuro
                        const float lightFactor = faceLightFactor(x, y, z, -1, 0, 0);
                        float alpha = isWater ? alphaLiquido : 1.0f;
                        float r = lightFactor * lightColorR * faceBrightness;
                        float g = lightFactor * lightColorG * faceBrightness;
                        float b = lightFactor * lightColorB * faceBrightness;

                        // VBO BATCHING: Agregar vértices al batch de esta textura
                        auto& verts = verticesByTexture[texture];
                        auto& cols = colorsByTexture[texture];
                        auto& uvCoords = uvsByTexture[texture];

                        verts.push_back(wxA); verts.push_back(yBase); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(yBase); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset); uvCoords.push_back(0 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(y01); verts.push_back(wzB);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(1 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[1]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        verts.push_back(wxA); verts.push_back(y00); verts.push_back(wzA);
                        cols.push_back(r); cols.push_back(g); cols.push_back(b); cols.push_back(alpha);
                        uvCoords.push_back(0 + uvAnimOffset + Oleaje::PASO_UV * (float)olaEsq[0]); uvCoords.push_back(1 + uvAnimOffset + vTipoAgua);

                        facesRendered++;
                    }
                }
            }
        }

        // ====================================================================
        // ⭐ GREEDY MESHING (bloques opacos)
        // ====================================================================
        // (baliza: el bucle principal termino; empieza el greedy)
        // Fusiona caras coplanares contiguas con la misma textura, la misma
        // luz y el mismo brillo direccional en un único quad. En terreno
        // llano esto colapsa cientos de caras en unas pocas: menos vértices,
        // menos memoria de VBO y menos trabajo por frame.
        //
        // La LUZ forma parte de la clave de fusión a propósito: fusionar
        // caras con luz distinta aplanaría el gradiente de las sombras
        // (recién validado en vivo). En zonas de luz uniforme —la mayoría—
        // los quads siguen siendo grandes; en un borde de sombra los quads se
        // parten justo donde cambia el nivel, que es exactamente lo visible.
        //
        // Las UV del quad van de 0..w / 0..h: las texturas de bloque usan
        // GL_REPEAT, así que la textura se tesela una vez por bloque, igual
        // que con caras individuales.
        {
            g_diagBalizaFase.store(2);   // baliza: dentro del greedy
            if (bal) { bal->fase.store(2); bal->ultimoLatido.store(glfwGetTime()); }
            tFase2 = std::chrono::steady_clock::now();
            g_usMallaCeldas.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(tFase2 - tFase1).count());
            struct FaceCell {
                GLuint tex = 0;
                uint8_t light = 0;
                bool visible = false;
                /// ⭐ EL GIRO DE LA TEXTURA, POR BLOQUE (0..3).
                ///
                /// BUG QUE ARREGLA (PEDIDO: "al colocar bloques en cualquier
                /// lado, los bloques cambian y organizan [...] sus texturas,
                /// eso no debe pasar y deben mantenerse igual"): el giro se
                /// sacaba de la ESQUINA DEL QUAD fusionado. Colocar un bloque
                /// cambia como el greedy parte la cara en rectangulos, cambia
                /// la esquina, y la textura de toda la franja giraba de golpe.
                /// Ahora sale de la posicion del bloque en el mundo y entra en
                /// la comparacion: solo se fusionan celdas con el mismo giro,
                /// asi que cada bloque conserva el suyo pase lo que pase.
                uint8_t giro = 0;
                /// El bloque tiene alguna cara oculta, asi que esta cara se
                /// emite tambien invertida para verse desde dentro. Entra en
                /// la comparacion del greedy: una cara con interior y otra sin
                /// el no pueden fusionarse, o el quad resultante emitiria (o
                /// se saltaria) gemelas que no le tocan.
                bool interior = false;

                /// ⭐ TINTE DE BIOMA. El pasto de un desierto y el de un
                /// encinar usan la MISMA textura y se distinguen por este
                /// color, que se multiplica al escribir los vertices.
                ///
                /// ENTRA EN LA COMPARACION DEL GREEDY, y es imprescindible:
                /// sin eso, el fusionador uniria una cara de pradera con otra
                /// de desierto en un solo quad, y el quad entero saldria con
                /// el color de la primera. La frontera entre biomas se veria
                /// como un escalon recto de hasta 16 bloques.
                ///
                /// Se cuantiza a byte a proposito (ver tinteCuantizado): dos
                /// columnas del mismo bioma dan floats identicos, pero dos
                /// columnas de una MEZCLA de frontera dan valores que diferian
                /// en el sexto decimal y habrian impedido toda fusion en la
                /// zona de degradado -- justo donde mas caras hay.
                uint8_t tinteR = 255, tinteG = 255, tinteB = 255;
            };

            // Órdenes de vértice y UV idénticos a las caras individuales de
            // arriba (mismo winding, mismo espejado de textura por cara).
            // ⭐ SOMBREADO POR CARA MAS SUAVE
            //
            // Estaba en 1.0 / 0.5 / 0.8 / 0.6: la cara de abajo a la mitad y
            // las de este-oeste al 60%, que con la curva de luz encima
            // dejaba varias caras muy oscuras.
            //
            // Se sube el suelo del rango. Sigue habiendo relieve -- la cara
            // de arriba es la mas clara y la de abajo la mas oscura, que es
            // lo que da volumen -- pero ninguna cara se apaga.
            const float DIR_BRIGHT[6] = { 1.0f, 0.75f, 0.92f, 0.92f, 0.85f, 0.85f };

            // Cuanto se oscurece la cara vista DESDE DENTRO respecto a la
            // misma cara vista desde fuera. Sin este matiz, asomarse al hueco
            // de un bloque se ve plano: las cinco caras interiores salen con
            // el mismo brillo que las exteriores y el hueco no se lee como
            // interior. 0.72 basta para que se note que estas dentro sin
            // apagar la textura.
            const float kInteriorDim = 0.72f;
            const int DIR_VEC[6][3] = {
                { 0, 1, 0}, { 0,-1, 0},   // top, bottom
                { 0, 0, 1}, { 0, 0,-1},   // north, south
                { 1, 0, 0}, {-1, 0, 0}    // east, west
            };

            const float baseWX = (float)(chunk->position.x * CHUNK_SIZE);
            const float baseWZ = (float)(chunk->position.z * CHUNK_SIZE);

            auto esGreedyBlock = [&](BlockType b) {
                // Las hojas que de cerca son 3D (Follaje3D.h) ya se dibujaron arriba.
                if ((nivelMataChunk >= 2 || !Follaje::hojasSonBloque()) && Follaje3D::especieDe(b) >= 0) return false;   // (y lejos tambien, sin cubos: FollajeArbol.h)
                // ⭐ LOS NIVELES NO PASAN POR EL GREEDY MESHING
                //
                // Aqui estaba el fallo: el greedy fusiona caras de bloques
                // CUBICOS, asi que al aceptar un nivel parcial lo dibujaba
                // como un cubo entero y la geometria de altura reducida no
                // llegaba a verse nunca.
                //
                // Sacandolos de aqui, caen en la rama de sprites, que es la
                // que emite su caja de 3 a 13 px con la textura recortada.
                // Una celda de CAPAS (mixta o pila) tampoco: son varias capas
                // de materiales distintos, y el greedy solo sabe de cubos de
                // un material.
                if (esNivelParcial(b) || esCeldaDeCapas(b)) return false;

                // ⭐⭐ AQUI ESTABA EL CUBO GIGANTE QUE TAPABA EL MAGUEY.
                //
                // Un BLOQUE COMPUESTO (maguey, biznaga) no es un cubo: es un
                // modelo 3D que se emite en la pasada de arriba, la de
                // geometria propia. Esa pasada acaba con `continue` para no
                // sacar las caras cubicas... pero el `continue` solo sale de
                // SU bucle. El greedy meshing es una pasada APARTE, mas
                // abajo, y volvia a recorrer los mismos bloques.
                //
                // Como el compuesto no estaba excluido aqui, el greedy lo
                // trataba como un cubo normal Y ADEMAS lo FUSIONABA con sus
                // vecinos: las cuatro celdas de un maguey alto se unian en un
                // unico bloque macizo con textura de hoja, dibujado encima
                // del modelo. De ahi los dos cubos enormes de la captura, y
                // de ahi que taparan la planta entera.
                //
                // No se arregla ocultando caras ni con transparencias: se
                // saca del greedy, que es quien no deberia haberlo visto
                // nunca. La geometria buena ya la pone la pasada de arriba.
                if (Compuesto::esCompuesto(b)) return false;

                return b != BLOCK_AIR && b != BLOCK_WATER && b != BLOCK_LAVA &&
                       !isCrossSprite(b);
            };

            // ============================================================
            // POR DONDE SIGUE LA RAIZ (y como se garantiza que empalme)
            // ============================================================
            // Una raiz que nace del arbol en (wax,waz) y pasa por el bloque
            // (wx,wz) puede seguir hacia otro lado, o pararse ahi.
            //
            // Todo depende SOLO de esas dos posiciones, asi que el bloque que
            // continua la raiz calcula exactamente el mismo valor que el que
            // la empieza. No hay que guardar nada ni comunicar chunks: dos
            // bloques vecinos siempre coinciden en si la raiz pasa de uno a
            // otro. Es lo que impide que quede una raiz cortada.
            //
            // Devuelve la direccion de salida (0=N 1=S 2=O 3=E) o -1 si la
            // raiz termina en ese bloque.
            auto raizSalida = [](int wax, int waz, int wx, int wz) -> int {
                unsigned h = (unsigned)(wax * 374761393) ^ (unsigned)(waz * 668265263)
                           ^ (unsigned)(wx  * 2246822519u) ^ (unsigned)(wz * 3266489917u);
                h ^= h >> 15; h *= 2654435761u; h ^= h >> 13;

                // Solo un 55% de las raices se alargan al segundo bloque: si
                // se alargaran todas, el suelo alrededor del arbol seria una
                // maraña y no se distinguiria ninguna raiz.
                if ((int)(h % 100u) >= 55) return -1;

                // La raiz se aleja del arbol: nunca vuelve hacia el, que se
                // veria como un tramo que se pisa a si mismo. Se elige entre
                // seguir recto o doblar a un lado.
                const int dx = wx - wax, dz = wz - waz;
                int recto;
                if (dz < 0) recto = 0;              // el arbol quedo al sur
                else if (dz > 0) recto = 1;
                else if (dx < 0) recto = 2;
                else recto = 3;

                // 60% sigue recto, 40% dobla: da raices con codos sin que
                // parezcan un zigzag.
                const unsigned g = (h >> 8);
                if ((int)(g % 100u) < 60) return recto;
                // Doblar 90 grados hacia uno de los dos lados.
                static const int GIRO[4][2] = {
                    { 2, 3 },   // norte  -> oeste o este
                    { 2, 3 },   // sur    -> oeste o este
                    { 0, 1 },   // oeste  -> norte o sur
                    { 0, 1 },   // este   -> norte o sur
                };
                return GIRO[recto][(g >> 8) & 1];
            };

            // Que juego de texturas usa este bloque (hay dos por especie).
            auto raizVariante = [](int wx, int wz) -> int {
                unsigned h = (unsigned)(wx * 73856093) ^ (unsigned)(wz * 19349663);
                h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
                return (int)(h & 1u);
            };

            // `interior`: ademas de la cara normal, emite su GEMELA con los
            // vertices en orden inverso. El mundo se dibuja con
            // GL_CULL_FACE(GL_BACK), asi que la normal solo se ve desde fuera
            // y la gemela solo desde dentro. Es lo que permite asomarse por el
            // hueco de una cara oculta y ver el interior del bloque en vez del
            // vacio. Ver carasOcultas() en BlockType.h.
            // ⭐ CACHE DE UNA ENTRADA PARA LOS DESTINOS DEL QUAD.
            //
            // Cada quad hacia tres busquedas en std::map por textura mas una
            // en el set de giro. El greedy emite las caras agrupadas por
            // textura, asi que la inmensa mayoria de quads seguidos van al
            // mismo sitio: se recuerda el ultimo y solo se busca al cambiar.
            // Los punteros a valores de std::map son estables aunque el mapa
            // crezca, por eso se pueden guardar.
            GLuint             quadTexAnt   = 0;
            std::vector<float>* quadVerts   = nullptr;
            std::vector<float>* quadCols    = nullptr;
            std::vector<float>* quadUvs     = nullptr;
            bool               quadGirable  = false;

            auto emitQuad = [&](int dir, GLuint tex, uint8_t light,
                                int layer, int u0, int v0, int w, int h,
                                bool interior = false,
                                uint8_t tinteR = 255, uint8_t tinteG = 255,
                                uint8_t tinteB = 255, uint8_t giroBloque = 0) {
                const float f = lightToFactor(light) * DIR_BRIGHT[dir];

                // ⭐ EL COLOR DEL BIOMA SE MULTIPLICA SOBRE LA LUZ.
                //
                // La textura del pasto es UNA para todo el mundo: aporta la
                // FORMA (briznas, grano). El color lo pone el bioma aqui. Es
                // el mismo principio que usa Minecraft desde hace quince anos,
                // y lo que permite que un pastizal de altiplano, un encinar y
                // un matorral de desierto se vean distintos sin tres texturas.
                //
                // Va MULTIPLICADO y no sustituyendo porque la luz ya esta en
                // `f`: sustituir dejaria el pasto igual de brillante en una
                // cueva que a pleno sol.
                //
                // Con tinte 255,255,255 (todo lo que no es hierba) esto es
                // exactamente f, asi que el resto del mundo no cambia ni un
                // bit respecto a antes.
                constexpr float INV255 = 1.0f / 255.0f;
                const float fr = f * (float)tinteR * INV255;
                const float fg = f * (float)tinteG * INV255;
                const float fb = f * (float)tinteB * INV255;
                if (tex != quadTexAnt || !quadVerts) {
                    quadTexAnt  = tex;
                    quadVerts   = &verticesByTexture[tex];
                    quadCols    = &colorsByTexture[tex];
                    quadUvs     = &uvsByTexture[tex];
                    quadGirable = (g_texturasGirables.count(tex) != 0);
                }
                auto& verts = *quadVerts;
                auto& cols  = *quadCols;
                auto& uvs   = *quadUvs;

                // Marca donde empieza esta cara: al terminar de escribirla se
                // releen sus cuatro vertices para copiarlos al reves.
                const size_t baseVert = verts.size();
                const size_t baseCol  = cols.size();
                const size_t baseUV   = uvs.size();

                // ============================================================
                // ROTACION NATURAL DE LA TEXTURA
                // ============================================================
                // Sin esto, todos los bloques de un mismo tipo enseñan la
                // imagen en la MISMA orientacion, y una ladera de piedra o un
                // prado se ven como papel pintado: el ojo engancha enseguida
                // la cuadricula.
                //
                // La textura de estos bloques es RUIDO -- granos de arena,
                // briznas, grietas -- asi que girarla 90, 180 o 270 grados
                // sigue siendo una textura valida y las juntas no cantan. De
                // ahi que el cambio no se vea brusco: es la misma imagen,
                // solo que orientada distinto.
                //
                // Coste: cero. No hay textura nueva ni memoria extra; se
                // permutan las cuatro esquinas al escribir las UV, que es
                // trabajo que ya se estaba haciendo.
                //
                // QUE NO ENTRA, a proposito:
                //   - Los TRONCOS: su textura tiene la veta en un sentido y
                //     girarla se notaria como un error.
                //   - Los guijarros (pedernal, cobre, caliza, piedritas,
                //     polvo de tierra): no pasan por aqui -- los dibuja el
                //     mesher de sprites con su propio reparto de caras -- asi
                //     que se quedan como estan y no se deforman.
                // Se decide por TEXTURA, que es lo que hay a mano en este
                // punto del mesher. Se prepara una vez por chunk: comparar
                // handles es solo un puñado de enteros.
                const bool puedeGirar = quadGirable;

                // El giro sale de la POSICION DEL BLOQUE (FaceCell::giro), no
                // de la esquina del quad: antes, colocar un bloque cambiaba
                // como se partia la cara y la textura de toda la franja giraba.
                // Todas las celdas de un quad comparten giro (el greedy solo
                // funde iguales), asi que cada bloque se ve siempre igual.
                int giro = 0;
                if (puedeGirar) giro = (int)(giroBloque & 3u);

                auto pushV = [&](float px, float py, float pz, float tu, float tv) {
                    // Girar la UV es permutar la esquina: (u,v) -> (v, 1-u)
                    // por cada cuarto de vuelta. Se hace sobre el tamaño del
                    // quad (fw x fh) para que la textura siga encajando
                    // cuando el greedy ha fusionado varios bloques.
                    float ru = tu, rv = tv;
                    const float mw = (float)w, mh = (float)h;
                    for (int q = 0; q < giro; ++q) {
                        const float nu = rv;
                        const float nv = mw - ru;
                        ru = nu; rv = nv;
                    }
                    verts.push_back(px); verts.push_back(py); verts.push_back(pz);
                    cols.push_back(fr); cols.push_back(fg); cols.push_back(fb);
                    cols.push_back(1.0f);
                    uvs.push_back(ru); uvs.push_back(rv);
                    (void)mh;
                };

                const float fw = (float)w, fh = (float)h;
                switch (dir) {
                    case 0: {   // Top (+Y): u=x, v=z
                        const float yy = (float)(layer + 1);
                        const float xa = baseWX + u0, za = baseWZ + v0;
                        pushV(xa,      yy, za,      0,  0);
                        pushV(xa,      yy, za + fh, 0,  fh);
                        pushV(xa + fw, yy, za + fh, fw, fh);
                        pushV(xa + fw, yy, za,      fw, 0);
                        break;
                    }
                    case 1: {   // Bottom (-Y): u=x, v=z
                        const float yy = (float)layer;
                        const float xa = baseWX + u0, za = baseWZ + v0;
                        pushV(xa,      yy, za,      0,  0);
                        pushV(xa + fw, yy, za,      fw, 0);
                        pushV(xa + fw, yy, za + fh, fw, fh);
                        pushV(xa,      yy, za + fh, 0,  fh);
                        break;
                    }
                    case 2: {   // North (+Z): u=x, v=y
                        const float zz = baseWZ + layer + 1;
                        const float xa = baseWX + u0, ya = (float)v0;
                        pushV(xa,      ya,      zz, 0,  0);
                        pushV(xa + fw, ya,      zz, fw, 0);
                        pushV(xa + fw, ya + fh, zz, fw, fh);
                        pushV(xa,      ya + fh, zz, 0,  fh);
                        break;
                    }
                    case 3: {   // South (-Z): u=x (espejado en U), v=y
                        const float zz = baseWZ + layer;
                        const float xa = baseWX + u0, ya = (float)v0;
                        pushV(xa + fw, ya,      zz, 0,  0);
                        pushV(xa,      ya,      zz, fw, 0);
                        pushV(xa,      ya + fh, zz, fw, fh);
                        pushV(xa + fw, ya + fh, zz, 0,  fh);
                        break;
                    }
                    case 4: {   // East (+X): u=z (espejado en U), v=y
                        const float xx = baseWX + layer + 1;
                        const float za = baseWZ + u0, ya = (float)v0;
                        pushV(xx, ya,      za + fw, 0,  0);
                        pushV(xx, ya,      za,      fw, 0);
                        pushV(xx, ya + fh, za,      fw, fh);
                        pushV(xx, ya + fh, za + fw, 0,  fh);
                        break;
                    }
                    default: {  // 5 West (-X): u=z, v=y
                        const float xx = baseWX + layer;
                        const float za = baseWZ + u0, ya = (float)v0;
                        pushV(xx, ya,      za,      0,  0);
                        pushV(xx, ya,      za + fw, fw, 0);
                        pushV(xx, ya + fh, za + fw, fw, fh);
                        pushV(xx, ya + fh, za,      0,  fh);
                        break;
                    }
                }

                // ============================================================
                // GEMELA INTERIOR
                // ============================================================
                // La cara que se acaba de escribir se copia con los cuatro
                // vertices en orden INVERSO. Al invertir el recorrido se
                // invierte tambien el sentido en que OpenGL la ve, de modo que
                // la copia pasa el culling justo cuando la original no: desde
                // dentro del bloque.
                //
                // Se copian los vertices ya escritos en vez de recalcularlos:
                // asi la gemela hereda exactamente la misma geometria, las
                // mismas UV (con su rotacion ya aplicada) y el mismo tamano de
                // quad greedy, sin repetir el switch de arriba ni arriesgarse
                // a que las dos versiones se desincronicen.
                if (interior) {
                    // Se recorren los 4 vertices de atras hacia delante,
                    // manteniendo el orden DENTRO de cada uno (x,y,z).
                    for (int i = 3; i >= 0; --i) {
                        const size_t v = baseVert + static_cast<size_t>(i) * 3;
                        const size_t c = baseCol  + static_cast<size_t>(i) * 4;
                        const size_t t = baseUV   + static_cast<size_t>(i) * 2;
                        if (v + 2 >= verts.size() || c + 3 >= cols.size() ||
                            t + 1 >= uvs.size())
                            break;   // defensa: la cara no se escribio entera

                        verts.push_back(verts[v]);
                        verts.push_back(verts[v + 1]);
                        verts.push_back(verts[v + 2]);

                        // El interior se oscurece un poco respecto a la cara
                        // exterior: sin esto, asomarse al hueco se ve plano y
                        // el bloque no da sensacion de volumen hueco.
                        cols.push_back(cols[c]     * kInteriorDim);
                        cols.push_back(cols[c + 1] * kInteriorDim);
                        cols.push_back(cols[c + 2] * kInteriorDim);
                        cols.push_back(cols[c + 3]);   // alfa sin tocar

                        uvs.push_back(uvs[t]);
                        uvs.push_back(uvs[t + 1]);
                    }
                    facesRendered++;
                }

                facesRendered++;
            };

            // La máscara más grande es 16 (u) x 128 (v); se reutiliza.
            static thread_local FaceCell mask[CHUNK_SIZE][CHUNK_HEIGHT];
            GLuint giroTexAnt = 0;      // la ultima textura mirada en g_texturasGirables
            bool giroTexSi = false;


            for (int dir = 0; dir < 6; dir++) {
                const int dx = DIR_VEC[dir][0], dy = DIR_VEC[dir][1], dz = DIR_VEC[dir][2];
                const bool vertical = (dir < 2);

                // Capas perpendiculares a la normal; ejes (u,v) en el plano.
                // En Y se para en el techo del terreno (ver yTecho arriba).
                const int layerCount = vertical ? yTecho : CHUNK_SIZE;
                const int maxU = CHUNK_SIZE;                       // x (o z en E/W)
                const int maxV = vertical ? CHUNK_SIZE : yTecho;

                for (int layer = 0; layer < layerCount; layer++) {
                    // 1) Construir la máscara de caras visibles de esta capa
                    for (int u = 0; u < maxU; u++) {
                        for (int v = 0; v < maxV; v++) {
                            int bx, by, bz;
                            if (vertical)      { bx = u; by = layer; bz = v; }
                            else if (dir < 4)  { bx = u; by = v;     bz = layer; }
                            else               { bz = u; by = v;     bx = layer; }

                            FaceCell& cell = mask[u][v];
                            cell.visible = false;

                            const BlockType b = bloqueLocal(bx, by, bz);
                            if (!esGreedyBlock(b)) continue;
                            const BlockType nb = getNeighborBlockCached(bx, by, bz, dx, dy, dz);
                            if (!shouldRenderFace(b, nb)) continue;

                            // ================================================
                            // ⭐ CARAS OCULTAS: EL BLOQUE SE VE POR DENTRO
                            // ================================================
                            // Un bloque puede declarar caras que no dibuja
                            // (ver carasOcultas() en BlockType.h). La copa del
                            // ocote, por ejemplo, no tiene suelo: mirando
                            // hacia arriba desde el pie del arbol se ve el
                            // INTERIOR de la copa --el ramaje entre el
                            // follaje-- en vez de un techo liso.
                            //
                            // No se hace en shouldRenderFace porque esa
                            // funcion no sabe QUE cara se le esta pidiendo:
                            // solo recibe el bloque y su vecino. Aqui si, y
                            // es el unico sitio del mesher que lo sabe.
                            if (caraEstaOculta(b, dir)) continue;

                            // Si el bloque tiene alguna cara oculta, ESTA cara
                            // se emite tambien del reves, para que se vea
                            // desde dentro por el hueco. Sin la gemela, el
                            // culling la descarta y el bloque se ve vacio.
                            cell.interior = muestraInterior(b);

                            // ⭐ 2026-12-06, PEDIDO: "elimina el bloque de pasto, y que el
                            // modelo 3D de fibras de pasto este encima de la tierra". Con el
                            // cesped de la GPU encendido, el bloque de pasto se PINTA como
                            // tierra (sin tinte) y lo verde lo ponen solo las fibras. El
                            // bloque sigue siendo pasto: mundos, drops y colocar no cambian.
                            // La cara de ARRIBA se queda con la textura de pasto,
                            // oscurecida: es la capa de debajo de las fibras, como en los
                            // juegos AAA ("que cubran todo sin dejar ver la tierra"), y de
                            // lejos, donde ya no hay fibras, el campo sigue verde.
                            const bool sueloDePasto = g_cespedActivo.load() &&
                                MataPasto::llevaMata((int)b, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1);
                            const BlockType bVis = (dir != 0 && g_cespedActivo.load() &&
                                MataPasto::llevaMata((int)b, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1))
                                ? (b == BLOCK_GRASS_MOJADA ? BLOCK_DIRT_MOJADA : BLOCK_DIRT) : b;
                            cell.tex = texSegura(bVis, dir);

                            // ⭐ EL TINTE DE SU BIOMA.
                            //
                            // Solo la vegetacion herbacea: tenir la tierra, la
                            // piedra o la arena las pondria del color del
                            // pasto, que es justo el error que esto arregla.
                            // La cara de ABAJO de un bloque de pasto es
                            // tierra, y por eso se decide por (bloque, cara).
                            if (Render::caraSeTine(bVis, dir)) {
                                // La columna del bloque, no la del quad: el
                                // greedy fusiona despues, y para entonces ya
                                // se comparo que el tinte coincide.
                                cell.tinteR = tinteCol[bx][bz][0];
                                cell.tinteG = tinteCol[bx][bz][1];
                                cell.tinteB = tinteCol[bx][bz][2];
                                if (sueloDePasto) {   // la sombra de las fibras sobre su suelo
                                    cell.tinteR = (uint8_t)(cell.tinteR * 0.86f);   // el horneado ya trae su sombra
                                    cell.tinteG = (uint8_t)(cell.tinteG * 0.90f);
                                    cell.tinteB = (uint8_t)(cell.tinteB * 0.84f);
                                }
                            } else if (Quimica::enRango(b)) {
                                // Los bloques de la quimica comparten textura:
                                // el color es el de su compuesto.
                                const Quimica::Color cq = Quimica::colorDe(b);
                                cell.tinteR = cq.r; cell.tinteG = cq.g; cell.tinteB = cq.b;
                            } else {
                                cell.tinteR = cell.tinteG = cell.tinteB = 255;
                            }

                            // ================================================
                            // HOJAS GENERATIVAS
                            // ================================================
                            // Cada zona de copa usa una variante distinta de
                            // la MISMA textura de hoja (ver
                            // getTexturaHojaVariante): mismos colores, mismos
                            // huecos, solo cambia donde caen. Asi un bosque
                            // deja de verse como un sello repetido.
                            //
                            // La variante se toma por REJILLA de 4 bloques, no
                            // bloque a bloque: el greedy mesher fusiona caras
                            // contiguas que compartan textura, y darle una
                            // distinta a cada hoja impediria toda fusion y
                            // multiplicaria los draw calls. Con rejilla de 4 se
                            // rompe la repeticion a la vista y se conserva la
                            // fusion dentro de cada zona.
                            if (b == BLOCK_LEAVES || b == BLOCK_LEAVES_ENCINO ||
                                b == BLOCK_LEAVES_OYAMEL ||
                                b == BLOCK_LEAVES_OCOTE) {
                                const int gx = (chunk->position.x * CHUNK_SIZE + bx) >> 2;
                                const int gy = by >> 2;
                                const int gz = (chunk->position.z * CHUNK_SIZE + bz) >> 2;
                                const GLuint th =
                                    g_textureManager->getTexturaHoja(b, gx, gy, gz);
                                if (th != 0) cell.tex = th;
                            }

                            // ================================================
                            // PASTO CON FLORES
                            // ================================================
                            // Algunos bloques de pasto se dibujan floridos. NO
                            // es un bloque nuevo ni una planta encima: es el
                            // mismo pasto con otra textura en su cara de
                            // arriba, como las raices.
                            //
                            // Va ANTES que las raices a proposito: si un arbol
                            // nace justo ahi, mandan las raices, que es lo que
                            // de verdad tapa la hierba al pie del tronco.
                            //
                            // Solo la cara superior y solo si esta despejada:
                            // un bloque tapado por otro no florece.
                            //
                            // ⭐ Y TAMBIEN EN LOS COSTADOS.
                            //
                            // Antes solo se floria la cara de arriba, porque
                            // era la unica variante que habia. Con la textura
                            // de costado florido, un bloque que florece lo
                            // hace entero: si no, el cambio se ve como un
                            // corte justo en la arista superior.
                            //
                            // La condicion de la cara superior sigue exigiendo
                            // que este DESPEJADA (un bloque tapado no
                            // florece), pero los costados no: un talud de
                            // pasto florido se ve de lado aunque tenga algo
                            // encima.
                            if (b == BLOCK_GRASS &&
                                (dir == 0 ? (nb == BLOCK_AIR) : (dir >= 2))) {
                                const int wxf = chunk->position.x * CHUNK_SIZE + bx;
                                const int wzf = chunk->position.z * CHUNK_SIZE + bz;
                                const GLuint flores =
                                    g_textureManager->getTexturaPastoFlores(
                                        wxf, by, wzf, dir);
                                if (flores != 0) cell.tex = flores;
                            }

                            // ================================================
                            // EL SUELO DE LA MATA DE IXTLE
                            // ================================================
                            // "Tallo de ixtle" NO es un bloque: es una CARA.
                            // Igual que el pasto florido o las raices, se
                            // pinta sobre la cara de arriba del terreno que
                            // hay bajo una lechuguilla, y el bloque sigue
                            // siendo el pasto o la tierra de siempre.
                            //
                            // Asi la mata se ve arraigada en su propio suelo
                            // sin gastar un bloque, sin cortar la luz y sin
                            // que el jugador pueda picar "un tallo": lo que
                            // rompe es la tierra de debajo, como debe ser.
                            if (dir == 0 && nb != BLOCK_AIR &&
                                esIxtle(nb) &&
                                (b == BLOCK_GRASS || b == BLOCK_DIRT ||
                                 b == BLOCK_SAND  || b == BLOCK_GRAVEL ||
                                 b == BLOCK_CLAY_DIRT || b == BLOCK_CLAY_SAND)) {
                                // En ARENA se usa la variante de arena:
                                // la lechuguilla es planta de desierto y la
                                // mayoria crece en suelo arenoso.
                                //
                                // Vale tambien si el suelo es una CAPA de
                                // arena (un nivel parcial): lo que cuenta es
                                // el material, no si el bloque esta entero.
                                const BlockType matSuelo = esNivelParcial(b)
                                                         ? bloqueBaseDe(b) : b;
                                const BlockType cual =
                                    (matSuelo == BLOCK_SAND ||
                                     matSuelo == BLOCK_CLAY_SAND)
                                    ? BLOCK_IXTLE_TALLO_ARENA
                                    : BLOCK_IXTLE_TALLO;
                                const GLuint suelo =
                                    texSegura(cual, 0);
                                if (suelo != 0) cell.tex = suelo;
                            }

                            // ================================================
                            // RAICES QUE SE EXPANDEN 1 O 2 BLOQUES
                            // ================================================
                            // La raiz ya no es un solo bloque pegado al tronco:
                            // se alarga hasta 2 bloques hacia fuera, y cada
                            // tramo elige la pieza que EMPALMA con el anterior
                            // (recta, codo o esquina), como las vias de un tren.
                            // Asi nunca queda una raiz cortada a la mitad.
                            //
                            // El truco para que siempre conecten: el tramo que
                            // sale del arbol y el que viene detras se calculan
                            // con el MISMO hash. Los dos bloques llegan por su
                            // cuenta a la misma conclusion sobre por donde pasa
                            // la raiz, sin hablar entre ellos ni guardar nada.
                            //
                            // Sigue sin ser un bloque nuevo: es el mismo pasto
                            // o la misma tierra con otra textura.
                            if (dir == 0 &&
                                (b == BLOCK_GRASS || b == BLOCK_DIRT ||
                                 b == BLOCK_SAND)) {
                                const int wxr = chunk->position.x * CHUNK_SIZE + bx;
                                const int wzr = chunk->position.z * CHUNK_SIZE + bz;

                                //   0=norte(-Z) 1=sur(+Z) 2=oeste(-X) 3=este(+X)
                                static const int CARA[4][2] = {
                                    {  0, -1 }, {  0,  1 }, { -1,  0 }, {  1,  0 },
                                };
                                // Bit de la direccion, y el bit del lado por el
                                // que se ENTRA al bloque de destino (el opuesto).
                                static const int BIT[4]  = { 1, 2, 4, 8 };   // N S O E
                                static const int OPUE[4] = { 2, 1, 8, 4 };   // S N E O

                                // 1) Tronco justo ENCIMA: la base del arbol.
                                GLuint raices = g_textureManager->getTexturaRaices(
                                    b, nb, wxr, wzr, -1);

                                // 2) Tronco PEGADO a una cara: primer tramo de
                                //    raiz. Ademas de apuntar al arbol, decide
                                //    si la raiz sigue mas alla de este bloque.
                                if (raices == 0) {
                                    for (int c = 0; c < 4 && raices == 0; ++c) {
                                        const int tx = bx + CARA[c][0];
                                        const int tz = bz + CARA[c][1];
                                        const BlockType arriba =
                                            getNeighborBlockCached(tx, by, tz, 0, 1, 0);
                                        if (!g_textureManager->getTexturaRaices(
                                                b, arriba, wxr, wzr, c)) continue;

                                        // El arbol esta en la direccion `c`. La
                                        // raiz entra por ahi; ahora se mira si
                                        // continua hacia otro lado.
                                        const int wtx = chunk->position.x * CHUNK_SIZE + tx;
                                        const int wtz = chunk->position.z * CHUNK_SIZE + tz;
                                        int mascara = BIT[c];
                                        const int salida = raizSalida(wtx, wtz, wxr, wzr);
                                        if (salida >= 0) mascara |= BIT[salida];

                                        const int var = raizVariante(wxr, wzr);
                                        raices = g_textureManager->getTexturaRaicesConexion(
                                            arriba, mascara, var);
                                        // Si no hay pieza para esa forma, la
                                        // raiz simple orientada al tronco sirve.
                                        if (raices == 0)
                                            raices = g_textureManager->getTexturaRaices(
                                                b, arriba, wxr, wzr, c);
                                    }
                                }

                                // 3) SEGUNDO tramo: el bloque anterior ya decidio
                                //    que la raiz sale hacia aca. Se recalcula esa
                                //    misma decision para saber por donde entra.
                                if (raices == 0) {
                                    for (int c = 0; c < 4 && raices == 0; ++c) {
                                        const int px = bx + CARA[c][0];
                                        const int pz = bz + CARA[c][1];
                                        // El vecino en `c` tiene que ser un primer
                                        // tramo: o sea, tener el arbol pegado.
                                        const int wpx = chunk->position.x * CHUNK_SIZE + px;
                                        const int wpz = chunk->position.z * CHUNK_SIZE + pz;
                                        for (int t = 0; t < 4 && raices == 0; ++t) {
                                            const int ax = px + CARA[t][0];
                                            const int az = pz + CARA[t][1];
                                            const BlockType arriba =
                                                getNeighborBlockCached(ax, by, az, 0, 1, 0);
                                            if (!g_textureManager->getTexturaRaices(
                                                    b, arriba, wpx, wpz, t)) continue;

                                            // Ese vecino tiene el arbol al lado.
                                            // Sale su raiz hacia ESTE bloque?
                                            const int watx = chunk->position.x * CHUNK_SIZE + ax;
                                            const int watz = chunk->position.z * CHUNK_SIZE + az;
                                            const int salida =
                                                raizSalida(watx, watz, wpx, wpz);
                                            if (salida < 0) continue;
                                            if (px + CARA[salida][0] != bx ||
                                                pz + CARA[salida][1] != bz) continue;

                                            // Si: la raiz entra por el lado
                                            // opuesto y aqui se acaba.
                                            const int var = raizVariante(wxr, wzr);
                                            raices = g_textureManager->getTexturaRaicesConexion(
                                                arriba, OPUE[salida], var);
                                        }
                                    }
                                }

                                if (raices != 0) cell.tex = raices;
                            }
                            // Si la textura no resolvió, el mesh NO debe
                            // hornear ese 0: el batch quedaría descartado en
                            // el render ("textura nula") y el chunk perdería
                            // esas caras hasta reiniciar el juego. Se anota
                            // para reconstruirlo cuando la textura ya esté.
                            if (cell.tex == 0) { texturasFaltantes = true; continue; }
                            cell.light = faceLightLevel(bx, by, bz, dx, dy, dz);
                            // El giro, del BLOQUE (ver FaceCell::giro). Solo las
                            // texturas girables; las demas, siempre 0.
                            cell.giro = 0;
                            if (cell.tex != giroTexAnt) {
                                giroTexAnt = cell.tex;
                                giroTexSi = g_texturasGirables.count(cell.tex) != 0;
                            }
                            if (giroTexSi) {
                                const int wxg = chunk->position.x * CHUNK_SIZE + bx;
                                const int wzg = chunk->position.z * CHUNK_SIZE + bz;
                                unsigned hr = (unsigned)wxg * 73856093u ^
                                              (unsigned)by * 19349663u ^
                                              (unsigned)wzg * 83492791u ^
                                              (unsigned)dir * 2654435761u;
                                hr ^= hr >> 13; hr *= 1274126177u; hr ^= hr >> 16;
                                cell.giro = (uint8_t)(hr & 3u);
                            }
                            cell.visible = true;
                        }
                    }

                    // 2) Fusión greedy: rectángulos máximos de celdas iguales
                    for (int u = 0; u < maxU; u++) {
                        for (int v = 0; v < maxV; ) {
                            const FaceCell& c = mask[u][v];
                            if (!c.visible) { v++; continue; }

                            // Extender a lo alto (v) mientras la celda sea igual
                            int h = 1;
                            while (v + h < maxV) {
                                const FaceCell& n = mask[u][v + h];
                                // ⭐ EL TINTE ENTRA EN LA COMPARACION.
                                //
                                // Sin esto, el greedy fusionaria una cara de
                                // pradera con una de desierto en un solo quad,
                                // y el quad entero saldria del color de la
                                // primera: la frontera entre biomas se veria
                                // como un escalon recto de hasta 16 bloques.
                                if (!n.visible || n.tex != c.tex || n.light != c.light || n.giro != c.giro ||
                                    n.interior != c.interior ||
                                    n.tinteR != c.tinteR || n.tinteG != c.tinteG ||
                                    n.tinteB != c.tinteB) break;
                                h++;
                            }

                            // Extender a lo ancho (u): la columna entera debe coincidir
                            int w = 1;
                            bool grow = true;
                            while (grow && u + w < maxU) {
                                for (int k = 0; k < h; k++) {
                                    const FaceCell& n = mask[u + w][v + k];
                                    if (!n.visible || n.tex != c.tex || n.light != c.light || n.giro != c.giro ||
                                        n.interior != c.interior ||
                                        n.tinteR != c.tinteR || n.tinteG != c.tinteG ||
                                        n.tinteB != c.tinteB) {
                                        grow = false;
                                        break;
                                    }
                                }
                                if (grow) w++;
                            }

                            // El quad usa (u,v) como (ancho, alto) según el eje:
                            // en caras verticales u=x/v=z; en laterales u=x|z, v=y.
                            emitQuad(dir, c.tex, c.light, layer, u, v, w, h, c.interior,
                                     c.tinteR, c.tinteG, c.tinteB, c.giro);

                            // Consumir el rectángulo
                            for (int du = 0; du < w; du++)
                                for (int dv = 0; dv < h; dv++)
                                    mask[u + du][v + dv].visible = false;

                            v += h;
                        }
                    }
                }
            }
        }

        // ====================================================================
        // ⭐ AQUI ACABA EL TRABAJO DE CPU Y EMPIEZA EL DE GPU
        // ====================================================================
        // Todo lo de arriba -- las ~5.600 lineas de geometria -- solo ha
        // llenado tres mapas de floats. No ha tocado OpenGL ni una vez.
        //
        // Se empaqueta en un `Render::MallaChunk`, que es un contenedor SIN
        // OpenGL y por tanto movible entre hilos. Ese es el paso que permite
        // sacar el mallado del hilo principal: el worker produciria esta
        // estructura y el hilo principal solo haria la subida de abajo.
        //
        // MEDIDO, que es de donde sale esto: durante la carga de mundo el
        // mallado en el hilo principal se come 25.3 ms por frame y el FPS cae
        // de 199 a 30. La generacion, en cambio, cuesta 0.06 ms -- por eso el
        // problema no se arregla con mas hilos de generacion.
        //
        // De paso, la VALIDACION (tamaños coherentes, quads completos) vive
        // ahora dentro de MallaChunk y esta cubierta por tests que corren sin
        // arrancar OpenGL (ver tests/test_malla_chunk.cpp).
        const auto tFase3 = std::chrono::steady_clock::now();
        g_usMallaGreedy.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(tFase3 - tFase2).count());
        g_diagBalizaFase.store(3);   // baliza: greedy terminado, empaquetando
        if (bal) { bal->fase.store(3); bal->ultimoLatido.store(glfwGetTime()); }
        // ⭐ DIAGNOSTICO (2026-12-07): geometria con textura 0. MEDIDO: "[FUNDIR] sin
        // capa: handle 0" en 1948 chunks -- casi ninguno se fundia (11 rangos de
        // dibujo por chunk en vez de 3). Se anota DE QUE BLOQUE sale, una vez.
        {
            auto it0 = verticesByTexture.find(0);
            if (it0 != verticesByTexture.end() && it0->second.size() >= 3) {
                static std::atomic<int> avisos{0};
                if (avisos.fetch_add(1) < 6) {
                    const float vx = it0->second[0], vy = it0->second[1], vz = it0->second[2];
                    const int lx = (int)std::floor(vx) - chunk->position.x * CHUNK_SIZE;
                    const int ly = (int)std::floor(vy), lz = (int)std::floor(vz) - chunk->position.z * CHUNK_SIZE;
                    std::ostringstream os;
                    os << "[TEX0] " << it0->second.size() / 3 << " vertices; el 1o en (" << vx << "," << vy << "," << vz << ") bloques:";
                    for (int dy = -1; dy <= 1; ++dy)
                        if (lx >= 0 && lx < CHUNK_SIZE && lz >= 0 && lz < CHUNK_SIZE && ly + dy >= 0 && ly + dy < CHUNK_HEIGHT)
                            os << " y" << (ly + dy) << "=" << (int)chunk->getBlock(lx, ly + dy, lz);
                    std::cout << os.str() << std::endl;
                }
            }
        }
        Render::MallaChunk mallaCPU = Render::MallaChunk::desdeMapas(
            std::move(verticesByTexture), std::move(colorsByTexture),
            std::move(uvsByTexture),
            texturasTransparentes, texturasRecortadas, texturasFaltantes,
            bordeIncompleto);
        mallaCPU.sol = sol;       // con que luz del dia se horneo (ver uSolMalla)

        // ⭐ La capa de cada batch en el array de texturas, antes de
        // entrelazar: entrelazar() la escribe en cada vertice. Es una lectura
        // de un array plano, segura desde un worker (ver capaPorHandle).
        for (Render::BatchCPU& b : mallaCPU.batches) {
            b.capa = g_textureManager ? g_textureManager->capaDe((GLuint)b.textura)
                                      : -1;
        }

        // ⭐ El entrelazado para la GPU se hace AQUI, en el worker. Antes lo
        // hacia el hilo principal al subir cada batch (una copia entera de
        // la malla, mas un escaneo de NaN), que era trabajo de CPU pura
        // colado en el unico hilo que no puede permitirselo.
        mallaCPU.entrelazarTodo();
        g_usMallaEmpaque.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::steady_clock::now() - tFase3).count());

        // ====================================================================
        // ⭐ FIN DEL CAMINO PARA UN HILO DE TRABAJO
        // ====================================================================
        // Todo lo de arriba es CPU pura. Lo de abajo es OpenGL, y OpenGL solo
        // se puede tocar desde el hilo que tiene el contexto.
        //
        // Un worker deja la malla aqui y se va. El hilo principal la recoge
        // mas tarde y hace la subida a GPU, que es lo unico que le queda.
        //
        // NO se marca needsRebuild=false: la malla existe pero todavia no se
        // puede dibujar, asi que el chunk sigue pendiente hasta que el hilo
        // principal suba sus VBOs. Si se limpiara aqui, un chunk mallado por
        // un worker se daria por terminado y no se dibujaria nunca.
        if (salidaCPU) {
            *salidaCPU = std::move(mallaCPU);

            // ⭐ EL CANDADO NO SE SUELTA AQUI: SE ENTREGA.
            //
            // ESTE ERA EL BUG DE "NO SE VE NINGUNA TEXTURA".
            //
            // El candado de un chunk encolado NO lo tomo esta funcion: lo tomo
            // el HILO PRINCIPAL antes de meterlo en la cola (ver el
            // compare_exchange de updateChunks), y su dueño es
            // integrarMallasDeWorkers, que lo conserva hasta el swap de
            // batches y lo suelta alli.
            //
            // Pero al entrar en buildChunkMesh se construye un GuardMallado
            // sobre el MISMO chunk. Sin este entregar(), el destructor de ese
            // guard soltaba el candado al salir por aqui -- o sea que el
            // candado quedaba libre mientras la malla seguia viajando en la
            // cola hacia el hilo principal.
            //
            // A partir de ahi, dos dueños del mismo candado:
            //   1. El chunk sigue con needsRebuild (correcto: aun no se ha
            //      subido a la GPU), pero ya sin candado.
            //   2. updateChunks lo ve libre y pendiente, y lo vuelve a tomar.
            //   3. integrarMallasDeWorkers llega despues y arma su guard sobre
            //      un candado que ya es de otro.
            //   4. La malla que se sube y la que se estaba construyendo se
            //      pisan, y el chunk termina con CERO batches.
            //
            // Y un chunk sin batches es un chunk invisible: se ve el mundo sin
            // una sola textura. El sintoma se veia en el log como "sin mesh
            // pese a tener bloques" en TODOS los chunks, en bucle -- porque el
            // rescate de render() los volvia a marcar y la carrera se repetia.
            //
            // Es exactamente la situacion que la nota de entregar() describe:
            // "dejarselo no romperia nada... pero entonces el codigo tendria
            // dos dueños del mismo candado y no se sabria cual manda". Aqui SI
            // rompia, porque los dos dueños estan en hilos distintos.
            guardCandado.entregar();
            return;
        }

        // ---- SUBIDA A GPU (esto SI tiene que correr en el hilo principal) ----
        subirMallaAGPU(chunk, mallaCPU, texturasFaltantes, guardCandado);
    }


    // ========================================================================
    // LA OTRA MITAD: DE MALLA A VBOs
    // ========================================================================
    // Recibe una malla ya construida -- por este mismo hilo o por un worker --
    // y la convierte en batches dibujables.
    //
    // TIENE QUE CORRER EN EL HILO PRINCIPAL, siempre: aqui viven todas las
    // llamadas a OpenGL del mallado (glGenBuffers, glBufferData,
    // glDeleteBuffers), y OpenGL solo responde al hilo que tiene el contexto.
    //
    // Se llama desde dos sitios:
    //   - el final de buildChunkMesh, cuando malla el propio hilo principal
    //   - integrarMallasDeWorkers, cuando la malla la trajo un worker
    // `mallaCPU` no es const: si llega sin entrelazar (camino sincrono) se
    // entrelaza aqui, y los bytes se suben directamente desde ella.
    void World::subirMallaAGPU(Chunk* chunk,
                        Render::MallaChunk& mallaCPU,
                        bool texturasFaltantes,
                        GuardMallado& guardCandado) {
        // DOBLE BUFFER: se construyen los batches nuevos sin tocar los viejos,
        // asi el chunk sigue dibujandose con su malla anterior hasta que la
        // nueva esta lista. Sin esto se veria parpadear.
        std::vector<Chunk::TextureBatch*> newBatches;

        // Toda la geometria del chunk, concatenada, para subirla de una vez.
        // static: el buffer se reutiliza entre chunks y deja de reservar
        // memoria en cada malla integrada (esto es hilo principal, uno solo).
        static std::vector<uint8_t> bytesChunk;
        bytesChunk.clear();

        // ====================================================================
        // ⭐ CON ARRAY DE TEXTURAS, LOS RANGOS SE FUNDEN
        // ====================================================================
        // Si todos los batches de este chunk tienen capa, el shader puede
        // dibujarlos JUNTOS: la textura deja de ser un cambio de estado, es
        // un numero mas en cada vertice. Entonces no hacen falta once rangos
        // por chunk, sino tres -- macizo, recortado y agua --, que es de
        // donde sale la mejora grande.
        //
        // Basta con que UNO no tenga capa (textura rara, array lleno) para
        // volver al reparto por textura: mezclarlos daria el dibujo mal.
        const bool fundir = g_progTerreno.valido() &&
                            g_textureManager &&
                            g_textureManager->arrayDisponible() &&
                            !mallaCPU.batches.empty() &&
                            std::all_of(mallaCPU.batches.begin(),
                                        mallaCPU.batches.end(),
                                        [](const Render::BatchCPU& b) {
                                            return b.capa >= 0;
                                        });

        // ====================================================================
        // ⭐ DIAGNOSTICO: ¿QUE IMPIDE FUNDIR?
        // ====================================================================
        // MEDIDO en el bench: 465 batches para 48 chunks, o sea ~10 por chunk.
        // Si se estuviera fundiendo serian 3 (macizo, recortado y agua), asi
        // que el camino rapido NO se esta usando -- y con el, la mejora grande
        // de dibujar un chunk entero de una vez.
        //
        // La condicion es un `all_of`, asi que basta UNA textura sin capa para
        // tumbar el chunk entero. Saber CUAL es la diferencia entre arreglarlo
        // y adivinar: se cuenta cuantos batches se quedan fuera y se anota la
        // primera textura culpable, que es la que hay que meter en el array.
        //
        // Va detras de un contador global y sale en el log de STREAM: no
        // cuesta nada cuando todo funde (el bucle no se recorre) y es lo unico
        // que convierte "va lento" en "esta textura es la que falta".
        if (!fundir && !mallaCPU.batches.empty() &&
            g_textureManager && g_textureManager->arrayDisponible()) {
            for (const Render::BatchCPU& b : mallaCPU.batches) {
                if (b.capa < 0) {
                    ++g_nBatchSinCapa;
                    if (g_texSinCapa == 0) {
                        g_texSinCapa = (GLuint)b.textura;
                        // ⭐ Y SU NOMBRE, que es lo unico accionable: un
                        // numero de handle no dice que arreglar.
                        if (g_textureManager) {
                            std::cout << "[FUNDIR] sin capa: handle "
                                      << g_texSinCapa << " = '"
                                      << g_textureManager->nombreDe((GLuint)b.textura)
                                      << "'" << std::endl;
                        }
                    }
                }
            }
            ++g_nChunkSinFundir;
        }

        // Al fundir se ordena por grupo para que cada rango salga contiguo.
        if (fundir) {
            std::sort(mallaCPU.batches.begin(), mallaCPU.batches.end(),
                      [](const Render::BatchCPU& a, const Render::BatchCPU& b) {
                          if (a.transparente != b.transparente)
                              return !a.transparente;   // opacos primero
                          if (a.recortado != b.recortado)
                              return !a.recortado;      // macizos antes
                          // FPS 2026-12-22: lo de dos caras (el follaje de una cara), al final de lo suyo
                          return !esDeDosCaras(a.textura) && esDeDosCaras(b.textura);
                      });
        }

        // Grupo del batch anterior, para saber cuando abrir un rango nuevo.
        Chunk::TextureBatch* rangoAbierto = nullptr;

        for (Render::BatchCPU& src : mallaCPU.batches) {
            const GLuint texture = (GLuint)src.textura;

            // ⚠️ AQUI YA NO SE VALIDA NI SE COPIA NADA.
            //
            // Que los tres vectores cuadren y los quads esten completos lo
            // comprueba `BatchCPU::coherente()` en `desdeMapas`; que no haya
            // NaN/Inf y el entrelazado al formato de la GPU lo hace
            // `BatchCPU::entrelazar()` -- en el worker, no aqui. Un batch que
            // llega a este bucle es coherente y ya trae sus bytes listos.
            //
            // El camino sincrono (sin workers) llega con los vectores de
            // floats sin entrelazar: se hace ahora. Es el unico caso.
            if (src.entrelazado.empty() && !src.entrelazar()) {
                std::cerr << "❌ BATCH DESCARTADO: Datos corruptos (NaN/Inf)" << std::endl;
                continue;
            }
            const size_t expectedVertCount = src.numVertices();

            // ¿Cabe en el rango que ya esta abierto? Solo al fundir, y solo
            // si pertenece al mismo grupo (mismo pase y mismo recorte).
            const bool mismoGrupo = fundir && rangoAbierto &&
                                    rangoAbierto->transparente == src.transparente &&
                                    rangoAbierto->recortado    == src.recortado &&
                                    rangoAbierto->dosCaras     == esDeDosCaras(texture);

            if (mismoGrupo) {
                rangoAbierto->vertexCount += (int)expectedVertCount;
            } else {
                // Crear nuevo batch: de momento solo el rango, el buffer va luego.
                Chunk::TextureBatch* batch = new Chunk::TextureBatch();
                // Al fundir, la textura ya no manda nada (la elige cada
                // vertice con su capa); se guarda la primera solo para que las
                // comprobaciones de "batch corrupto" sigan teniendo sentido.
                batch->texture = texture;
                batch->vertexCount = (int)expectedVertCount;
                batch->primerVertice = (int)(bytesChunk.size() / Render::BatchCPU::BYTES_POR_VERTICE);
                // Las marcas viajan YA resueltas dentro del batch de CPU, en vez
                // de volver a consultar los sets aqui. Asi el dato de "en que pase
                // se dibuja esto" se decide una sola vez, del lado del mallado.
                batch->transparente = src.transparente;
                batch->recortado    = src.recortado;
                batch->porCapa      = fundir;
                batch->dosCaras     = esDeDosCaras(texture);

                // Agregar batch a la lista temporal (NO a chunk->batches todavía)
                newBatches.push_back(batch);
                rangoAbierto = batch;
            }

            bytesChunk.insert(bytesChunk.end(),
                              src.entrelazado.begin(), src.entrelazado.end());
        }

        // ====================================================================
        // UN SOLO BUFFER ENTRELAZADO PARA TODO EL CHUNK
        // ====================================================================
        // El formato es GL_T2F_C4UB_V3F: 24 bytes por vertice. Antes era
        // T2F_C4F_N3F_V3F, 48 bytes, de los que 12 eran una normal fija que
        // nadie leia (no hay GL_LIGHTING) y 16 un color en floats para
        // guardar 4 valores de 0 a 1.
        //
        // Y antes habia un buffer POR BATCH. Ahora hay uno por CHUNK y cada
        // batch es un rango dentro de el: dibujar deja de repetir
        // glBindBuffer + glInterleavedArrays en cada batch (ver la nota de
        // TextureBatch). Los bytes vienen ya montados desde el worker.
        //
        // El orden de los rangos se decide AQUI, una vez, y no en cada frame:
        // primero los macizos y luego los recortados (asi el pase opaco
        // enciende el test de alfa una sola vez por chunk), y dentro de cada
        // grupo por textura, para que los binds se agrupen.
        std::sort(newBatches.begin(), newBatches.end(),
                  [](const Chunk::TextureBatch* a, const Chunk::TextureBatch* b) {
                      if (a->recortado != b->recortado) return !a->recortado;
                      return a->texture < b->texture;
                  });

        // ⭐ EL BUFFER DEL CHUNK SE REUTILIZA; NO SE CREA Y DESTRUYE.
        //
        // Crear uno nuevo y borrar el viejo en cada remallado costaba un
        // PARON DE ~185 ms, medido: el driver no puede liberar un buffer que
        // la GPU quiza siga leyendo del frame anterior, asi que se sincroniza
        // -- y con la geometria del chunk entera en un solo buffer de ~800 KB
        // el paron se nota mucho mas que cuando eran once de 70 KB.
        //
        // Llamar a glBufferData sobre el MISMO nombre es la receta clasica
        // ("orphaning"): el driver aparta el contenido viejo, lo recicla
        // cuando la GPU termine con el, y entrega sitio nuevo al momento. Sin
        // esperas y sin crear ni destruir nombres.
        //
        // Ojo: esto pisa el contenido que los rangos VIEJOS estaban usando.
        // Es seguro porque el cambio de rangos ocurre unas lineas mas abajo,
        // en esta misma funcion y en el mismo hilo, antes de que se dibuje
        // nada: nadie llega a ver el buffer nuevo con los rangos viejos.
        GLuint nuevoVbo = chunk->vboUnico;
        if (!bytesChunk.empty()) {
            if (nuevoVbo == 0) {
                glGenBuffers(1, &nuevoVbo);
                if (nuevoVbo == 0) {
                    // Sin buffer no hay nada que dibujar: se descarta la malla
                    // nueva y el chunk conserva la que tenia.
                    for (auto* b : newBatches) delete b;
                    guardCandado.entregar();
                    return;
                }
            }
            glBindBuffer(GL_ARRAY_BUFFER, nuevoVbo);
            glBufferData(GL_ARRAY_BUFFER,
                         (ptrdiff_t)bytesChunk.size(),
                         bytesChunk.data(), GL_STATIC_DRAW);
            ++g_subidasEsteFrame;
            g_bytesSubidosEsteFrame += bytesChunk.size();
            g_bytesMallasGPU += (long long)bytesChunk.size() - (long long)chunk->bytesVbo;
            chunk->bytesVbo = bytesChunk.size();
        }

        // Desbindear
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        // ⭐⭐⭐ FIX RACE CONDITION: Swap VERDADERAMENTE atómico
        // PROBLEMA: El vector swap NO es atómico, hay ventana donde batches está corrupto
        // SOLUCIÓN: Mantener isUpdatingMesh = true hasta DESPUÉS del swap completo
        chunk->isUpdatingMesh.store(true, std::memory_order_release);

        // Hacer swap de batches Y del buffer (PROTEGIDO por isUpdatingMesh).
        // Los dos cambian juntos: un rango solo significa algo dentro de su
        // propio buffer, asi que dejarlos desparejados aunque sea un instante
        // dibujaria geometria de otra malla.
        auto oldBatches = chunk->batches;
        const GLuint oldVbo = chunk->vboUnico;
        chunk->batches = newBatches;
        // El pasto y el musgo de esta malla, a la vez que ella (ver cespedNuevo).
        {
            std::lock_guard<std::mutex> l(chunk->cespedMutex);
            if (chunk->cespedPendiente) {
                const bool primero = chunk->cesped.empty() && !chunk->cespedNuevo.empty();
                chunk->cesped.swap(chunk->cespedNuevo);
                if (primero) chunk->cespedNace = glfwGetTime();
                g_cespedVersion.fetch_add(1);
                chunk->musgo.swap(chunk->musgoNuevo);
                chunk->cespedPendiente = false;
            }
        }
        chunk->solMallado = mallaCPU.sol;
        chunk->vboUnico = nuevoVbo;

        // ⭐ CRÍTICO: Usar memory fence para garantizar que el swap es visible
        std::atomic_thread_fence(std::memory_order_seq_cst);

        // AHORA es seguro desbloquear (swap ya completado y visible)
        chunk->isUpdatingMesh.store(false, std::memory_order_release);

        // ⭐ EL GUARD YA NO TIENE NADA QUE SOLTAR.
        //
        // Este tramo se protege el candado el mismo -- lo re-arma para el
        // swap y lo suelta aqui -- asi que se lo quita al guard. Dejarselo no
        // romperia nada (soltar dos veces un atomico es inofensivo), pero
        // entonces el codigo tendria dos duenos del mismo candado y no se
        // sabria cual manda. Con esto hay uno solo en cada tramo.
        guardCandado.entregar();

        // ⭐⭐⭐ Limpiar la malla vieja DESPUÉS del swap (ya no se usa).
        // Un batch ya no posee nada de OpenGL: el buffer era uno solo, el del
        // chunk, y se borra aqui una vez.
        try {
            for (auto batch : oldBatches) delete batch;
            // El buffer solo se borra si de verdad se cambio por otro. En el
            // caso normal se reutiliza el mismo nombre (ver el orphaning de
            // arriba) y borrarlo aqui destruiria la malla recien subida.
            if (oldVbo && oldVbo != chunk->vboUnico) glDeleteBuffers(1, &oldVbo);
        } catch (...) {
            std::cerr << "⚠️ Error al limpiar batches viejos" << std::endl;
        }

        // ====================================================================
        // RED DE SEGURIDAD: UN CHUNK CON BLOQUES JAMÁS QUEDA INVISIBLE
        // ====================================================================
        // Si llegados aquí el chunk tiene bloques sólidos pero NINGÚN batch,
        // algo falló durante la construcción (VBO no creado, textura nula,
        // vértices descartados por validación, excepción tragada...).
        //
        // Marcar needsRebuild=false en ese estado es lo que produce el chunk
        // invisible PERMANENTE: nunca se vuelve a intentar, y el jugador ve
        // un agujero por el que se aprecia el interior del terreno.
        //
        // Aquí se detecta ese estado y se DEJA needsRebuild=true para que el
        // siguiente frame lo reintente. Es una condición de reintento, no un
        // parche visual: si el mesh se construyó bien, no cambia nada.
        {
            // ⭐ CARAS SIN TEXTURA: el mesh se construyó, pero incompleto.
            // Es el caso de "el chunk pierde SUS TEXTURAS de la nada": la
            // geometría está, y sin embargo parte del terreno salía sin
            // textura (o directamente descartada) de forma permanente.
            // Reintentar es barato y en cuanto la textura carga, se arregla.
            // ⭐ SIN LIMITE DE REINTENTOS AQUI: NUNCA SE DA POR VENCIDO
            //
            // Antes se rendia a los 8 intentos y horneaba la malla sin
            // textura PARA SIEMPRE. Pero que falte una textura es un estado
            // PASAJERO: se estan subiendo a OpenGL desde el hilo principal
            // mientras el mesher trabaja, y basta esperar a que terminen.
            //
            // Ocho intentos son ocho frames -- una cuarta parte de segundo --
            // y cargar todas las texturas puede llevar mas que eso justo al
            // entrar al mundo, que es cuando el jugador ve el chunk gris.
            //
            // Reintentar es barato (una malla mas) y el chunk se arregla solo
            // en cuanto la textura esta. Se avisa de vez en cuando para que
            // quede rastro, sin llenar el log.
            //
            // ⭐ Y AHORA SI SE RINDE, A LOS 30 INTENTOS. Medido en la HD 4000:
            // con ocho archivos renombrados se hacian unas 430 mallas por cada
            // 5-9 chunks nuevos, siempre las mismas, y el mundo tardaba minutos
            // en cargar. Todas las texturas se suben al arrancar, asi que tras
            // 30 intentos el archivo no existe: esas caras no se dibujan y el
            // chunk deja de costar. Si luego cambia, se malla como cualquiera.
            if (!texturasFaltantes) {
                chunk->buildRetries = 0;
            } else if (chunk->buildRetries < 30) {
                chunk->buildRetries++;
                if (chunk->buildRetries == 1 || chunk->buildRetries % 60 == 0) {
                    std::cerr << "AVISO: chunk (" << chunk->position.x << ","
                              << chunk->position.z << ") esperando texturas "
                                 "(intento " << chunk->buildRetries << ")."
                              << std::endl;
                }

                // ⭐ SE SIGUE REINTENTANDO SIEMPRE, PERO NO A 60 POR SEGUNDO.
                //
                // El reintento sin tope es correcto y se queda: una textura que
                // falta suele ser transitoria (se estan subiendo a OpenGL
                // mientras el mesher trabaja) y rendirse hornea un chunk gris
                // para siempre.
                //
                // Lo que faltaba era distinguir TRANSITORIO de DEFINITIVO. Si
                // el archivo no existe en disco, getBlockTexture devuelve 0
                // para siempre, y con reintento inmediato este chunk paga el
                // mesher completo -- ~330.000 iteraciones de celda, mas el
                // escaneo de NaN, mas VBOs nuevos -- SESENTA VECES POR SEGUNDO
                // hasta que se cierre el juego. Un solo chunk asi se come el
                // presupuesto de mallado entero y el mundo deja de cargar.
                //
                // Con esto, los primeros 30 intentos van seguidos (que es el
                // medio segundo en el que se resuelve el caso normal), y a
                // partir de ahi se espacia: uno de cada 30 frames. No se
                // abandona nunca -- el chunk se arregla solo en cuanto la
                // textura aparezca -- pero un fallo permanente cuesta un 3% de
                // lo que costaba en vez de bloquear el mallado.
                //
                // ⚠️ EL FRENO SE PONE A LA ENTRADA, NO AQUI.
                //
                // No sirve de nada bajar `needsRebuild` en este punto: el
                // rescate de render() lo vuelve a subir en el MISMO frame para
                // cualquier chunk que se haya quedado sin batches -- que es
                // justo el estado de un chunk al que le falta la textura. El
                // espaciado real vive en la guarda del principio de esta
                // funcion, que es la unica que el rescate no puede deshacer.
                chunk->needsRebuild = true;   // rehacer, con el freno de la entrada

                // ⭐ PERO NO SE SALE SIN MAS: EL CHUNK SE QUEDA VISIBLE.
                //
                // BUG QUE ESTO CORRIGE: al romper o colocar un bloque, las
                // texturas del chunk DESAPARECIAN cerca de un segundo.
                //
                // Aqui habia un `return` seco. Para cuando se llega a esta
                // linea el swap de batches YA SE HIZO -- la geometria nueva
                // esta puesta -- pero salir por aqui se saltaba las dos lineas
                // del final: `needsRebuild = false` y el paso a LISTO.
                //
                // POR QUE SE DISPARA JUSTO AL PICAR UN BLOQUE. `texSegura`
                // marca `texturasFaltantes` en cuanto getBlockTexture devuelve
                // 0, y en un WORKER eso pasa con cualquier textura que no este
                // ya en el cache: la barrera puedeCargar() devuelve 0 a
                // proposito (cargar un PNG y crear una textura de GL desde un
                // hilo de trabajo cuelga el driver -- ver cargarTunaSinHuecos).
                //
                // Asi que basta romper un bloque que destape una textura aun no
                // usada --la cara interior de la tierra, una veta, una raiz--
                // para que ese chunk entre en el ciclo: se malla, se marca
                // "faltan texturas", no llega a LISTO, el rescate lo reencola,
                // y vuelta a empezar hasta que el hilo principal carga la
                // textura por su cuenta. Durante ese rato el chunk parpadea.
                //
                // La correccion es no tratar "falta UNA textura" como "la malla
                // no vale". La geometria construida es buena: lo que pueda
                // faltar es que algun batch salga con la textura de reserva.
                // Mucho mejor eso --que apenas se nota-- que un chunk que se
                // apaga y se enciende. El reintento se conserva, asi que en
                // cuanto la textura este el chunk se rehace y queda perfecto.
                // Medicion: esta salida tambien cuenta como "ya se ve".
                if (chunk->tInvalidado > 0.0) {
                    const double ms = (glfwGetTime() - chunk->tInvalidado) * 1000.0;
                    g_msEsperaJugador += ms;
                    ++g_nEsperaJugador;
                    if (ms > g_msPeorEsperaJugador) g_msPeorEsperaJugador = ms;
                    chunk->tInvalidado = 0.0;
                    ++g_nEsperaPorTextura;
                }
                chunk->cambiarEstado(Streaming::Estado::LISTO, glfwGetTime());
                return;
            }

            // ⭐ LA PALETA YA SABE SI EL CHUNK TIENE ALGO.
            //
            // BUG QUE ESTO CORRIGE: al romper o colocar un bloque, su chunk
            // tardaba segundos en volver a verse -- primero invisible, luego
            // aparecia.
            //
            // Aqui habia un triple bucle sobre 16 x 512 x 16 = 131.072 celdas,
            // con `getBlock` en cada una (division, modulo e indireccion de
            // paleta). Y se ejecuta en el HILO PRINCIPAL, en CADA subida de
            // malla, solo para responder "¿este chunk tiene algun bloque?".
            //
            // Con la altura en 128 eran 32.768 celdas y pasaba desapercibido.
            // Al subirla a 512 se cuadruplico y se convirtio en el retraso que
            // el jugador ve al picar.
            //
            // Los subchunks con paleta responden lo mismo mirando UNA entrada:
            // un subchunk uniforme de aire esta vacio por definicion, y basta
            // que uno solo no lo este para que el chunk tenga bloques. Son 32
            // comprobaciones en vez de 131.072, y el resultado es identico.
            bool hasSolidBlocks = false;
            for (int s = 0; s < SUBCHUNKS_PER_CHUNK && !hasSolidBlocks; ++s) {
                const auto& sub = chunk->subchunks[s];
                if (!sub.isUniform() || sub.getUniformBlock() != BLOCK_AIR)
                    hasSolidBlocks = true;
            }

            if (hasSolidBlocks && chunk->batches.empty()) {
                // Contador para no reintentar indefinidamente si el chunk
                // está realmente corrupto (evita un bucle infinito de CPU).
                chunk->buildRetries++;
                if (chunk->buildRetries < 8) {
                    std::cerr << "AVISO: chunk (" << chunk->position.x << ","
                              << chunk->position.z << ") sin mesh pese a tener "
                                 "bloques. Reintentando ("
                              << chunk->buildRetries << "/8)." << std::endl;
                    chunk->needsRebuild = true;   // reintentar el próximo frame
                    return;
                }
                std::cerr << "ERROR: chunk (" << chunk->position.x << ","
                          << chunk->position.z << ") no pudo mallarse tras 8 "
                             "intentos." << std::endl;
            }
            // buildRetries no se toca: si llega a cero aqui, el freno de las texturas no actua.
        }

        // ====================================================================
        // ⭐ SOLO SE DA EL TRABAJO POR HECHO SI LA MALLA VIO EL CONTENIDO ACTUAL
        // ====================================================================
        // BUG QUE ESTO CORRIGE: colocar un nivel y romperlo INMEDIATAMENTE
        // dejaba el bloque de debajo con la geometria vieja, de forma
        // permanente.
        //
        // Aqui habia un `needsRebuild = false` a secas. El problema es que
        // entre que el worker saca su foto de los bloques y entrega la malla
        // pasan uno o varios frames, y en ese hueco el jugador puede escribir.
        // Cuando eso ocurre, la escritura pone `needsRebuild = true`... y esta
        // linea lo borraba al integrar una malla que NO la incluye.
        //
        // Resultado: chunk en LISTO, bandera en false, geometria obsoleta, y
        // nadie que vuelva a pedir el remallado. El bloque se quedaba mal hasta
        // que otra cosa invalidara el chunk por casualidad.
        //
        // Se dispara justo con "coloco y rompo rapido" porque son dos
        // escrituras seguidas en el mismo chunk: la primera lanza el mallado y
        // la segunda cae dentro de su ventana.
        //
        // LA MALLA SE INTEGRA IGUAL, Y ES IMPORTANTE QUE ASI SEA. Aunque le
        // falte la ultima edicion, es mas nueva que la que el chunk tiene
        // puesta: descartarla devolveria el parpadeo que costo arreglar (el
        // 61% de mallas tiradas, ver la nota de buildChunkMesh). Lo unico que
        // cambia es que la bandera se queda puesta y el chunk vuelve a la cola.
        const bool mallaAlDia = Render::mallaAlDia(chunk->revisionEnVuelo,
                                                   chunk->revision);

        // La malla se queda en los dos casos; lo que cambia es si el chunk
        // sigue pendiente. El `else` no va aqui sino al final de la funcion,
        // despues de que se limpien `urgentePorJugador` y `tInvalidado`: si se
        // pusieran antes, esas dos limpiezas los borrarian acto seguido.
        if (mallaAlDia) {
            chunk->needsRebuild = false;
        }

        // La malla entro bien: la proxima vez que este chunk necesite
        // remallarse vuelve a tener derecho a esperar por sus vecinos. Sin
        // esto, un chunk que agoto las esperas en el borde del mundo no las
        // recuperaria nunca, y al avanzar el jugador -- cuando ya SI tiene
        // vecinos que valdria la pena esperar -- se mallaria con la foto
        // incompleta y dejaria una costura.
        chunk->esperasVecinos = 0;

        // ⭐ ¿ESTA MALLA QUEDO CON UNA COSTURA PENDIENTE?
        //
        // La marca viaja con la malla desde el worker (mallaCPU) o la dejo
        // puesta el camino sincrono en el propio chunk. Si esta, el chunk queda
        // apuntado para revisarse cuando sus vecinos esten; si no, se BORRA --
        // esta malla ya es buena y la deuda anterior (si la habia) esta saldada.
        if (mallaCPU.bordeProvisional) chunk->bordeProvisional = true;

        // ⭐ LISTO: tiene VBOs validos y el render puede dibujarlo.
        //
        // Es el unico sitio del motor que produce este estado, que es lo que
        // hace cierta la separacion "el renderer solo recibe chunks LISTO".
        // Se limpian los contadores de rescate: el chunk completo el camino,
        // asi que el historial de tropiezos deja de ser relevante.
        chunk->rescatesVigilante = 0;

        // ⭐ La urgencia se consume al entrar la malla. Si no se limpiara, el
        // chunk adelantaria en la cola para siempre -- y con unos cuantos asi,
        // la prioridad dejaria de significar nada.
        chunk->urgentePorJugador = false;

        // TEMPORAL (medicion): cuanto tardo la malla del jugador en entrar.
        if (chunk->tInvalidado > 0.0) {
            const double ms = (glfwGetTime() - chunk->tInvalidado) * 1000.0;
            g_msEsperaJugador += ms;
            ++g_nEsperaJugador;
            if (ms > g_msPeorEsperaJugador) g_msPeorEsperaJugador = ms;
            chunk->tInvalidado = 0.0;
        }

        chunk->cambiarEstado(Streaming::Estado::LISTO, glfwGetTime());

        // ====================================================================
        // ⭐ LA MALLA ERA VIEJA: EL CHUNK VUELVE A LA COLA, YA
        // ====================================================================
        // Va DESPUES de pasar a LISTO, y el orden es deliberado:
        //
        //   - LISTO es correcto aunque la malla este desfasada. El chunk TIENE
        //     geometria valida en la GPU y el render debe dibujarla; lo que le
        //     falta es una edicion, no la malla entera. Dejarlo fuera de LISTO
        //     lo haria desaparecer, que es peor que verlo un frame desfasado.
        //
        //   - Y tiene que ir despues de las limpiezas de `urgentePorJugador` y
        //     `tInvalidado` de mas arriba, que se ejecutan siempre. Puesto
        //     antes, se borrarian justo despues de ponerlo.
        //
        // Esto cierra la ventana: la escritura que llego mientras el worker
        // trabajaba queda registrada como trabajo pendiente en vez de perderse.
        if (!mallaAlDia) {
            chunk->needsRebuild = true;
            // La desincronizacion nace de una accion del jugador, asi que el
            // remallado conserva su prioridad: va por delante del terreno
            // nuevo, igual que la escritura que lo provoco.
            chunk->urgentePorJugador = true;
            chunk->tInvalidado = glfwGetTime();
            // ⚠️ Y vuelve a GENERADO. Si se quedara en LISTO con needsRebuild
            // puesto, se repetiria exactamente la incoherencia que
            // invalidarMalla existe para evitar (ver su nota): bandera y
            // estado diciendo cosas distintas. GENERADO es lo correcto -- el
            // terreno es valido, solo falta rehacer la geometria -- y el chunk
            // conserva sus batches mientras tanto, asi que se sigue viendo.
            chunk->cambiarEstado(Streaming::Estado::GENERADO, glfwGetTime());
            ++g_nMallaDesfasada;   // medicion
        }
    }
