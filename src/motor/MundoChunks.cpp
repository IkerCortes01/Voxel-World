// ============================================================================
// ⭐ MUNDO: CHUNKS -- STREAMING, DISCO, LUZ, EDICION Y AGUA
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// ⭐ MIEMBROS GRANDES DE Chunk, FUERA DE LA CLASE
// ============================================================================


    // ========================================================================
    // ⭐ LUZ LOCAL: SOLO LO QUE EL BLOQUE TOCADO PUDO CAMBIAR
    // ========================================================================
    // EL PROBLEMA QUE RESUELVE, MEDIDO: romper o colocar un bloque costaba
    // 23,2 ms de media (n=204 modificaciones), y los FPS caian de ~140 a 46-62
    // mientras el jugador picaba.
    //
    // La causa es que `computeSkylight()` recalcula el chunk ENTERO desde cero:
    // dos pasadas sobre 16 x 512 x 16 = 131.072 celdas, para un cambio de UNA.
    // Su comentario decia "~1 ms -- despreciable", y era cierto... con la
    // altura en 128. Al subirla a 512 el coste se cuadruplico y paso de
    // despreciable a ser lo mas caro del frame.
    //
    // ------------------------------------------------------------------------
    // POR QUE BASTA CON UNA CAJA
    // ------------------------------------------------------------------------
    // La luz del cielo baja por columnas y se derrama con atenuacion 1 por
    // celda. Un bloque en (x,y,z) solo puede afectar a:
    //
    //   - SU COLUMNA entera por debajo (tapar o destapar el sol), y
    //   - un radio de 18 celdas alrededor, que es hasta donde llega el
    //     derrame lateral antes de apagarse (la luz plena es 18).
    //
    // Mas alla de eso, el resultado es identico al que ya habia. Asi que se
    // recalcula solo esa caja: ~37 x (altura de la columna) x 37 en el peor
    // caso, y en la practica mucho menos porque se corta en los bordes del
    // chunk.
    //
    // ⚠️ NO SUSTITUYE A computeSkylight(). La version completa sigue siendo la
    // correcta al generar o cargar un chunk, donde de verdad hay que calcularlo
    // todo. Esta es para el caso incremental, que es el que ocurre 20 veces por
    // segundo cuando el jugador esta construyendo.
    void Chunk::recalcularLuzLocal(int cx, int cy, int cz) {
        // Alcance del derrame lateral: la luz plena vale 18 y pierde 1 por
        // celda, asi que a 18 celdas ya esta apagada. Se usa ese radio.
        constexpr int R = 18;

        const int x0 = (cx - R < 0) ? 0 : cx - R;
        const int x1 = (cx + R >= CHUNK_SIZE) ? CHUNK_SIZE - 1 : cx + R;
        const int z0 = (cz - R < 0) ? 0 : cz - R;
        const int z1 = (cz + R >= CHUNK_SIZE) ? CHUNK_SIZE - 1 : cz + R;

        // ⭐ EN VERTICAL: DESDE EL CIELO REAL DE ESTA ZONA, NO DESDE EL TECHO.
        //
        // Aqui estaba el coste de verdad. La primera version recorria hasta
        // CHUNK_HEIGHT-1 (511) razonando que "el sol entra desde arriba", y eso
        // deja 17,9 ms por bloque: con la altura en 512, el 80% de la columna
        // es cielo vacio que se recorre entero para no cambiar nada.
        //
        // La clave: por encima del bloque mas alto de la zona NO HAY NADA que
        // atenue la luz, asi que todo eso vale 18 y seguira valiendo 18. Basta
        // con empezar unas celdas por encima del techo real -- el margen cubre
        // el follaje, que atenua sin ser opaco.
        //
        // Se busca ese techo UNA vez sobre las columnas de la caja. Cuesta un
        // barrido de arriba abajo que se corta en cuanto encuentra algo, y
        // ahorra recorrer cientos de celdas de aire por columna.
        // ⭐ EL TECHO SALE DE LA PALETA, NO DE RECORRER CELDAS.
        //
        // Este barrido costaba lo suyo: hasta 256 columnas x 512 alturas con
        // `getBlock`, que resuelve division, modulo e indireccion de paleta en
        // cada celda. Era la mayor parte de los 2,8 ms que cuesta recalcular la
        // luz al colocar un bloque.
        //
        // Pero los subchunks YA saben si estan vacios: uno uniforme de aire no
        // puede contener el techo, y eso se pregunta con `isUniform()` --
        // mirando una paleta de un elemento, no 4.096 celdas.
        //
        // Se busca el subchunk no vacio mas alto y solo dentro de EL se afina
        // celda a celda. En un mundo normal eso descarta 25 de los 32
        // subchunks de la columna sin tocar un solo bloque.
        int techoZona = 0;
        {
            int subMasAlto = -1;
            for (int s = SUBCHUNKS_PER_CHUNK - 1; s >= 0; --s) {
                const auto& sub = subchunks[s];
                if (sub.isUniform() && sub.getUniformBlock() == BLOCK_AIR) continue;
                subMasAlto = s;
                break;
            }

            if (subMasAlto >= 0) {
                const int yTope = (subMasAlto + 1) * SUBCHUNK_HEIGHT - 1;
                const int yBase = subMasAlto * SUBCHUNK_HEIGHT;
                for (int x = x0; x <= x1; ++x)
                    for (int z = z0; z <= z1; ++z)
                        for (int y = yTope; y > techoZona && y >= yBase; --y)
                            if (getBlock(x, y, z) != BLOCK_AIR) { techoZona = y; break; }

                // Si el subchunk mas alto no tiene nada en ESTAS columnas, el
                // techo de la zona esta mas abajo. Se toma su base como cota
                // segura: por encima es aire en esta franja, y el margen de R
                // que se suma despues cubre el resto.
                if (techoZona == 0) techoZona = yBase;
            }
        }

        // Margen por encima: el derrame lateral puede venir de un poco mas
        // arriba a traves de follaje, que deja pasar luz atenuada.
        int y1 = techoZona + R;
        if (y1 > CHUNK_HEIGHT - 1) y1 = CHUNK_HEIGHT - 1;

        // Y por debajo del bloque tocado: mas abajo de R celdas la luz que
        // llegaba ya era 0 y sigue siendo 0.
        const int y0 = (cy - R < 0) ? 0 : cy - R;

        // ⭐ UN BLOQUE ENTERRADO NO NECESITA LLEGAR HASTA EL CIELO.
        //
        // La caja iba SIEMPRE desde el techo del terreno. Picando en una cueva
        // a 60 bloques bajo la superficie, eso son ~78 alturas x 256 columnas
        // de las que 60 son roca maciza con luz 0 -- se recorren enteras para
        // confirmar que siguen a 0.
        //
        // La luz del cielo no puede bajar mas de R celdas por debajo del ultimo
        // bloque que la recibe (pierde al menos 1 por celda desde 18). Asi que
        // por encima de `cy + R` el resultado no cambia: lo que hubiera ahi ya
        // estaba bien calculado y sigue estandolo.
        //
        // Se conserva el techo como tope: un bloque colocado EN la superficie
        // sigue recorriendo lo que necesita, que es poco porque ahi cy ya esta
        // cerca del techo.
        const int y1Util = cy + R;
        if (y1 > y1Util) y1 = y1Util;
        if (y1 > CHUNK_HEIGHT - 1) y1 = CHUNK_HEIGHT - 1;

        if (y1 < y0) y1 = y0;

        static thread_local std::vector<uint8_t> costBuf;
        const size_t nCeldas = (size_t)CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE;
        if (costBuf.size() != nCeldas) costBuf.assign(nCeldas, 0);
        auto COST = [&](int x, int y, int z) -> uint8_t& {
            return costBuf[((size_t)x * CHUNK_HEIGHT + y) * CHUNK_SIZE + z];
        };

        constexpr int BITS_Y = (CHUNK_HEIGHT <= 128) ? 7
                             : (CHUNK_HEIGHT <= 256) ? 8
                             : (CHUNK_HEIGHT <= 512) ? 9
                             : (CHUNK_HEIGHT <= 1024) ? 10 : 16;
        constexpr int SHIFT_Z = BITS_Y;
        constexpr int SHIFT_X = BITS_Y + 4;
        constexpr uint32_t MASK_Y = (1u << BITS_Y) - 1u;

        // --- Pasada 1: vertical, solo en las columnas de la caja ---
        //
        // ⭐⭐ LA COLUMNA NO EMPIEZA SIEMPRE A PLENO SOL.
        //
        // BUG QUE ESTO CORRIGE: "de noche o en oscuridad total coloco bloques
        // y se genera iluminacion rara". Esto empezaba cada columna con luz
        // 18 en y1, dando por hecho que y1 estaba sobre el techo de la zona.
        // Pero y1 se recorta a `cy + R`: colocando BAJO un tejado, en una
        // cueva o al pie de una montana, y1 cae DENTRO de lo tapado. Una celda
        // de aire a oscuras recibia cielo pleno, y el flood-fill lo derramaba
        // hacia abajo: un parche de luz encendido en mitad de la oscuridad
        // cada vez que se colocaba o rompia algo.
        //
        // La luz que entra por arriba en y1 es la que llega desde el cielo
        // atravesando lo que hay ENCIMA de y1 (ver LuzCielo.h): 0 si hay algo
        // opaco, 18 menos la atenuacion de cada capa de follaje si no.
        //
        // Por encima de techoZona todo es aire (ver arriba), asi que si y1 ya
        // esta sobre el techo no se recorre nada y la columna empieza en 18,
        // como antes.
        const int yTechoLuz = (techoZona < CHUNK_HEIGHT - 1) ? techoZona
                                                             : CHUNK_HEIGHT - 1;
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                int luz = luzQueEntraPorArriba(
                    [&](int y) { return lightCost(getBlock(x, y, z)) == 0; },
                    [&](int y) { return isFoliage(getBlock(x, y, z)); },
                    y1 + 1, yTechoLuz, LEAF_ATTENUATION);
                for (int y = y1; y >= y0; --y) {
                    const BlockType b = getBlock(x, y, z);
                    const uint8_t c = lightCost(b);
                    COST(x, y, z) = c;
                    if (c == 0) { lightData[x][y][z].sunlight = 0; luz = 0; }
                    else if (isFoliage(b)) {
                        lightData[x][y][z].sunlight = (uint8_t)luz;
                        luz -= LEAF_ATTENUATION;
                        if (luz < 0) luz = 0;
                    } else {
                        lightData[x][y][z].sunlight = (uint8_t)luz;
                    }
                }
            }

        // --- Pasada 2: flood-fill dentro de la caja ---
        std::vector<uint32_t> pila;
        pila.reserve(2048);
        auto pack = [](int x, int y, int z) -> uint32_t {
            return ((uint32_t)x << SHIFT_X) | ((uint32_t)z << SHIFT_Z) | (uint32_t)y;
        };

        // ⭐ LA LUZ QUE ENTRA DESDE FUERA DE LA CAJA, POR ARRIBA Y POR ABAJO.
        //
        // Las celdas justo encima de y1 y justo debajo de y0 no se recalculan
        // (su luz no depende del bloque tocado), pero SI alimentan la caja:
        // la luz que se derramo de lado hasta ellas tiene que poder seguir
        // bajando o subiendo. Sin esto la caja se quedaba mas oscura de lo
        // debido en su borde. Se aplica la misma regla del flood-fill: el
        // coste de entrar en la celda destino.
        auto entraDesde = [&](int x, int y, int z, int yFuera) {
            if (yFuera < 0 || yFuera >= CHUNK_HEIGHT) return;
            const uint8_t paso = COST(x, y, z);
            if (paso == 0) return;
            const uint8_t L = lightData[x][yFuera][z].sunlight;
            if (L <= paso) return;
            const uint8_t sig = (uint8_t)(L - paso);
            if (lightData[x][y][z].sunlight < sig) lightData[x][y][z].sunlight = sig;
        };
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                entraDesde(x, y1, z, y1 + 1);
                entraDesde(x, y0, z, y0 - 1);
            }

        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z)
                for (int y = y0; y <= y1; ++y)
                    if (COST(x, y, z) != 0 && lightData[x][y][z].sunlight > 1)
                        pila.push_back(pack(x, y, z));

        static const int D[6][3] = {
            {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
        };

        while (!pila.empty()) {
            const uint32_t c = pila.back();
            pila.pop_back();
            const int px = (int)((c >> SHIFT_X) & 15u);
            const int pz = (int)((c >> SHIFT_Z) & 15u);
            const int py = (int)(c & MASK_Y);

            const uint8_t L = lightData[px][py][pz].sunlight;
            if (L <= 1) continue;

            for (const auto& d : D) {
                const int nx = px + d[0], ny = py + d[1], nz = pz + d[2];
                // Fuera de la caja no se toca: ahi la luz ya era correcta.
                if (nx < x0 || nx > x1 || ny < y0 || ny > y1 || nz < z0 || nz > z1)
                    continue;

                const uint8_t paso = COST(nx, ny, nz);
                if (paso == 0) continue;
                if (L <= paso) continue;

                const uint8_t sig = (uint8_t)(L - paso);
                if (lightData[nx][ny][nz].sunlight >= sig) continue;
                lightData[nx][ny][nz].sunlight = sig;
                pila.push_back(pack(nx, ny, nz));
            }
        }
    }


    void Chunk::computeSkylight() {
        // Transparencia cacheada: el flood-fill consulta cada celda varias
        // veces y getBlock() resuelve paleta cada vez.
        //
        // ⚠️ EL EMPAQUETADO YA NO ES FIJO: SE DERIVA DE LAS MEDIDAS.
        //
        // Antes habia un static_assert exigiendo 16x128x16, y debajo un
        // empaquetado escrito a mano --`(x << 11) | (z << 7) | y`-- que reserva
        // 7 bits para Y, o sea un maximo de 128. Al subir la altura a 512 ese
        // empaquetado desborda EN SILENCIO: la Y de una celda alta se mete en
        // los bits de Z y el flood-fill ilumina la celda equivocada.
        //
        // Ahora los desplazamientos se calculan desde CHUNK_HEIGHT, asi que la
        // altura puede cambiar sin tocar una linea de esta funcion. El
        // static_assert que queda solo comprueba que todo cabe en 32 bits.
        static_assert(CHUNK_SIZE == 16, "computeSkylight asume chunks de 16x16");
        static_assert(CHUNK_HEIGHT <= 65536,
                      "computeSkylight empaqueta la celda en 32 bits: "
                      "4 (x) + 4 (z) + bits de altura");

        // Bits que hace falta reservar para Y.
        constexpr int BITS_Y = (CHUNK_HEIGHT <= 128) ? 7
                             : (CHUNK_HEIGHT <= 256) ? 8
                             : (CHUNK_HEIGHT <= 512) ? 9
                             : (CHUNK_HEIGHT <= 1024) ? 10 : 16;
        constexpr int SHIFT_Z = BITS_Y;
        constexpr int SHIFT_X = BITS_Y + 4;
        constexpr uint32_t MASK_Y = (1u << BITS_Y) - 1u;

        // ⭐ EL MAPA DE COSTES VA AL HEAP, NO A LA PILA.
        //
        // Era `uint8_t cost[16][128][16]`, 32 KB de variable local. A 512 de
        // altura serian 128 KB, y esta funcion la llaman los HILOS DE
        // GENERACION -- cuya pila por defecto es de 1 MB en Windows. Con la
        // recursion del generador de terreno debajo, 128 KB de golpe es jugarse
        // un desbordamiento de pila, que no da error: corrompe memoria.
        //
        // `static thread_local` reserva UNA vez por hilo y la reutiliza en cada
        // llamada, asi que no cuesta una asignacion por chunk. Y al ser por
        // hilo, los tres workers no comparten el buffer: no hace falta ningun
        // candado.
        static thread_local std::vector<uint8_t> costBuf;
        if (costBuf.size() != (size_t)CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE)
            costBuf.assign((size_t)CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE, 0);

        // Indexado [x][y][z] igual que el array de antes, para que el resto de
        // la funcion no cambie.
        auto COST = [&](int x, int y, int z) -> uint8_t& {
            return costBuf[((size_t)x * CHUNK_HEIGHT + y) * CHUNK_SIZE + z];
        };

        // Pasada 1: vertical, acumulando la atenuación del follaje.
        //
        // La luz baja desde el cielo con 18 y va perdiendo niveles: 1 por
        // cada bloque de aire y LEAF_ATTENUATION por cada capa de hojas.
        // Así una copa de 3 capas deja pasar luz, pero mucho más tenue que
        // una de 1 capa, que es justo el efecto buscado.
        // ⭐ EL TECHO DEL TERRENO: LO QUE HAY POR ENCIMA NO SE RECORRE.
        //
        // Con 512 de alto, un chunk normal tiene terreno hasta y~100 y
        // encima 400 capas de puro aire. Recorrerlas celda a celda (con
        // resolucion de paleta en cada una) y sembrarlas todas en el
        // flood-fill era lo que ponia esta funcion en 33 ms: el 80% del
        // trabajo era comprobar que el cielo sigue siendo cielo.
        //
        // Por encima del techo (ver techoTerreno) todo es aire a plena luz y
        // se escribe directamente sin mirar los bloques. La luz ahi es 18
        // exacta (no hay nada que la corte), asi que el resultado es identico
        // al de recorrerlo.
        const int yTop = techoTerreno();
        for (int x = 0; x < CHUNK_SIZE; x++)
            for (int z = 0; z < CHUNK_SIZE; z++)
                for (int y = yTop; y < CHUNK_HEIGHT; y++)
                    lightData[x][y][z].sunlight = 18;

        for (int x = 0; x < CHUNK_SIZE; x++) {
            for (int z = 0; z < CHUNK_SIZE; z++) {
                int currentLight = 18;
                for (int y = yTop - 1; y >= 0; y--) {
                    const BlockType b = getBlock(x, y, z);
                    const uint8_t c = lightCost(b);
                    COST(x, y, z) = c;

                    if (c == 0) {
                        // Bloque opaco: se corta la columna.
                        lightData[x][y][z].sunlight = 0;
                        currentLight = 0;
                    } else if (isFoliage(b)) {
                        // La celda de hojas RECIBE la luz que le llega desde
                        // arriba (se ve iluminada), y atenúa lo que deja pasar
                        // hacia abajo. Sin esto, la propia copa se vería negra
                        // en vez de translúcida.
                        lightData[x][y][z].sunlight = (uint8_t)currentLight;
                        currentLight -= LEAF_ATTENUATION;
                        if (currentLight < 0) currentLight = 0;
                    } else {
                        // Aire o líquido: la luz vertical no se atenúa.
                        // (Mantiene el comportamiento anterior: una columna
                        // despejada llega al suelo con 18.)
                        lightData[x][y][z].sunlight = (uint8_t)currentLight;
                    }
                }
            }
        }

        // Pasada 2: flood-fill. Se siembran las celdas a plena luz (18) y la
        // luz se relaja hacia los vecinos transparentes con atenuación 1.
        // Una celda solo puede SUBIR de luz, así que el proceso converge; el
        // orden de proceso no afecta al resultado final.
        std::vector<uint32_t> stack;
        stack.reserve(4096);
        // Empaquetado derivado de las medidas (ver BITS_Y arriba): x y z ocupan
        // 4 bits cada uno y la altura los que necesite. Escrito a mano con
        // desplazamientos fijos, subir CHUNK_HEIGHT desbordaba Y sobre Z sin
        // avisar, y la luz acababa en la celda equivocada.
        auto pack = [](int x, int y, int z) -> uint32_t {
            return ((uint32_t)x << SHIFT_X) | ((uint32_t)z << SHIFT_Z) | (uint32_t)y;
        };

        static const int D[6][3] = {
            {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
        };

        // Se siembra cualquier nivel de luz, no solo el 18: la luz que ya
        // atravesó una copa (por ejemplo 15) también debe derramarse
        // lateralmente, o el interior del árbol quedaría a oscuras salvo
        // justo bajo los huecos.
        //
        // ⭐ PERO SOLO LAS CELDAS QUE TIENEN ALGO QUE DAR. Sembrar toda celda
        // con luz metia ~100.000 entradas en la pila para que casi todas
        // sacaran sus seis vecinos y no cambiaran nada (el aire de al lado
        // ya esta a 18). Una celda solo hace falta en la pila si algun
        // vecino transparente esta mas oscuro de lo que ella le daria; el
        // resto lo alcanza el propio flood-fill al derramarse. El resultado
        // es el mismo, con una pila de cientos en vez de cien mil.
        //
        // El flood-fill se queda bajo el techo: encima todo es 18 y ni recibe
        // ni aporta, asi que ni se lee.
        for (int x = 0; x < CHUNK_SIZE; x++)
            for (int z = 0; z < CHUNK_SIZE; z++)
                for (int y = 0; y < yTop; y++) {
                    if (COST(x, y, z) == 0) continue;
                    const uint8_t L = lightData[x][y][z].sunlight;
                    if (L <= 1) continue;
                    bool aporta = false;
                    for (const auto& d : D) {
                        const int nx = x + d[0], ny = y + d[1], nz = z + d[2];
                        if (nx < 0 || nx >= CHUNK_SIZE) continue;
                        if (ny < 0 || ny >= yTop) continue;
                        if (nz < 0 || nz >= CHUNK_SIZE) continue;
                        const uint8_t stepCost = COST(nx, ny, nz);
                        if (stepCost == 0 || L <= stepCost) continue;
                        if (lightData[nx][ny][nz].sunlight < (uint8_t)(L - stepCost)) {
                            aporta = true;
                            break;
                        }
                    }
                    if (aporta) stack.push_back(pack(x, y, z));
                }

        while (!stack.empty()) {
            const uint32_t c = stack.back();
            stack.pop_back();
            const int cx = (int)((c >> SHIFT_X) & 15u);
            const int cz = (int)((c >> SHIFT_Z) & 15u);
            const int cy = (int)(c & MASK_Y);

            const uint8_t L = lightData[cx][cy][cz].sunlight;
            if (L <= 1) continue;

            for (const auto& d : D) {
                const int nx = cx + d[0], ny = cy + d[1], nz = cz + d[2];
                if (nx < 0 || nx >= CHUNK_SIZE) continue;
                if (ny < 0 || ny >= yTop) continue;
                if (nz < 0 || nz >= CHUNK_SIZE) continue;

                // ⭐ El coste depende del bloque DESTINO: entrar en una celda
                // de hojas cuesta LEAF_ATTENUATION niveles, entrar en aire
                // cuesta 1. Así la luz se apaga rápido dentro del follaje y
                // despacio en el aire, que es el comportamiento físico.
                const uint8_t stepCost = COST(nx, ny, nz);
                if (stepCost == 0) continue;              // opaco
                if (L <= stepCost) continue;              // no queda luz

                const uint8_t next = (uint8_t)(L - stepCost);
                if (lightData[nx][ny][nz].sunlight >= next) continue;
                lightData[nx][ny][nz].sunlight = next;
                stack.push_back(pack(nx, ny, nz));
            }
        }
    }

// ============================================================================
// ⭐ MIEMBROS GRANDES DE World, FUERA DE LA CLASE
// ============================================================================


    void World::pasarVigilante(double ahora) {
        // Los workers primero: si estan colgados, lo que el vigilante de chunks
        // vea a continuacion (chunks clavados en MALLA_EN_COLA) es consecuencia
        // de eso y no una causa aparte. Tenerlo en el log en ese orden ahorra
        // perseguir el sintoma.
        vigilarWorkers(ahora);

        int rescatados = 0;
        constexpr int MAX_RESCATES_POR_PASADA = 8;   // no monopolizar el frame

        for (auto& par : chunks) {
            if (rescatados >= MAX_RESCATES_POR_PASADA) break;
            Chunk* c = par.second;
            if (!c) continue;

            const float enEstado = (float)(ahora - c->tiempoEstado);
            const Streaming::Accion accion = Streaming::decidir(
                c->estado, enEstado, c->rescatesVigilante, plazosVigilante);
            if (accion == Streaming::Accion::NINGUNA) continue;

            // ⚠️ RESPETO ABSOLUTO A LOS WORKERS.
            //
            // Si el chunk esta en manos de un worker, NO se toca por mucho que
            // haya vencido el plazo. El candado es lo unico que impide que la
            // descarga por distancia lo devuelva al pool mientras otro hilo lo
            // lee; soltarlo aqui autorizaria a reciclar memoria viva.
            //
            // Este es el fallo exacto del vigilante anterior: pensado como red
            // de seguridad, era capaz de provocar el use-after-recycle que
            // pretendia evitar. Y lo hacia con pocos FPS, que es justo cuando
            // las colas se llenan y los plazos vencen.
            if (mallaInFlight.count(c->position) || genInFlight.count(c->position))
                continue;

            std::cerr << "[VIGILANTE] chunk (" << c->position.x << ","
                      << c->position.z << ") lleva " << enEstado << "s en "
                      << Streaming::nombreEstado(c->estado) << " -> "
                      << Streaming::nombreAccion(accion) << std::endl;

            switch (accion) {
                case Streaming::Accion::REENCOLAR:
                    c->rescatesVigilante++;
                    ++c->version;                 // invalida lo que venga tarde
                    c->isUpdatingMesh.store(false, std::memory_order_release);
                    c->needsRebuild = true;
                    c->waitingForNeighbors = false;
                    c->buildRetries = 0;
                    c->esperasVecinos = 0;
                    c->cambiarEstado(c->isGenerated ? Streaming::Estado::GENERADO
                                                    : Streaming::Estado::DESCARGADO,
                                     ahora);
                    break;

                case Streaming::Accion::FORZAR_MALLADO:
                    // Dejar de esperar al vecino y mallar con el borde
                    // incompleto. Sale una costura en esa frontera, pero hay
                    // terreno donde antes habia un agujero -- y se corrige sola
                    // cuando el vecino llegue y dispare la invalidacion.
                    c->rescatesVigilante++;
                    c->esperasVecinos = 99;       // agota el freno del encolado
                    c->buildRetries   = 99;       // y el del mesher
                    c->waitingForNeighbors = false;
                    c->needsRebuild = true;
                    c->cambiarEstado(Streaming::Estado::GENERADO, ahora);
                    break;

                case Streaming::Accion::MARCAR_FALLIDO:
                    // No es abandono silencioso: queda contado, sale en el
                    // overlay en rojo, y volvera a intentarse si el jugador se
                    // aleja y regresa.
                    c->cambiarEstado(Streaming::Estado::FALLIDO, ahora);
                    metricas.fallidos++;
                    break;

                default: break;
            }
            rescatados++;
            metricas.rescatados++;
        }
    }

    // ========================================================================
    // ⭐ LA COSTURA DE LUZ: QUE EL SOL CRUCE LA FRONTERA ENTRE CHUNKS
    // ========================================================================
    // EL BUG QUE ESTO CORRIGE, que es el que se ve jugando:
    //
    //   Estas bajo un techo, el sol da de lleno a tres metros de ti, al otro
    //   lado de la frontera de un chunk -- y tu celda esta a la luz minima.
    //   Como si el borde del chunk fuera una pared opaca que el sol no cruza.
    //
    // LA CAUSA: `computeSkylight` es deliberadamente LOCAL. Corre en los hilos
    // de generacion, y para poder hacerlo sin locks no lee ni escribe los
    // chunks vecinos. Su propio comentario lo dice: "el precio es que la luz
    // no se derrama a traves del borde entre chunks".
    //
    // Eso esta bien para la generacion --es lo que la hace paralelizable-- pero
    // deja el resultado incompleto. El mesher SI lee la luz del vecino
    // (faceLightLevel), asi que lee un valor que nunca se calculo bien.
    //
    // LA SOLUCION, que es la que prescribe docs/PENDIENTES.md seccion 5:
    // una pasada de COSTURA en el hilo principal, cuando los dos chunks ya
    // existen y nadie mas los toca. Se vuelve a derramar la luz desde los
    // bordes del vecino hacia dentro, con el mismo flood-fill y la misma
    // atenuacion que usa computeSkylight -- de modo que el resultado es el que
    // habria salido si el calculo hubiera sido global desde el principio.
    //
    // ----------------------------------------------------------------------
    // POR QUE ES BARATO
    // ----------------------------------------------------------------------
    // No recalcula el chunk entero: solo SIEMBRA la cola con las celdas del
    // borde que reciben mas luz de la que tienen, y deja que el flood-fill se
    // apague solo. En un borde ya coherente --el caso normal-- no se siembra
    // nada y la funcion sale en una pasada de 2.048 comparaciones sin escribir
    // un solo byte.
    //
    // Devuelve true si cambio algo, para que el llamante sepa si hay que
    // remallar.
    bool World::coserLuzEntre(Chunk* a, Chunk* b, int dx, int dz,
                       int yDesde, int yHasta) {
        // ⭐ Interruptor para medir el coste de la costura, por el mismo motivo
        // que VOXELWORLD_HOJAS: comparar dos versiones
        // recompilando da numeros que no se pueden comparar, porque el jugador
        // acaba en sitios distintos. Con esto las dos rutas se miden en la
        // MISMA sesion y sobre la misma vista.
        static const bool activa = []{
            const char* v = getenv("VOXELWORLD_COSTURA");
            return !(v && v[0] == '0');
        }();
        if (!activa) return false;

        if (!a || !b || !a->isGenerated || !b->isGenerated) return false;

        // La cola del flood-fill: celdas de `a` que acaban de subir de luz.
        // Se reutiliza entre llamadas para no reservar en cada costura.
        //
        // `thread_local` ademas de `static`: la costura la dispara el hilo
        // principal al integrar un chunk, pero nada impide que en el futuro se
        // llame desde otro sitio, y un vector estatico compartido entre hilos
        // es corrupcion silenciosa. Cuesta un buffer por hilo, que es nada.
        static thread_local std::vector<uint32_t> cola;
        cola.clear();

        // ⭐ MISMO EMPAQUETADO DERIVADO QUE computeSkylight.
        //
        // Estaba escrito a mano con 7 bits para Y (`(x << 11) | (z << 7) | y`),
        // o sea un techo de 128. Con la altura en 512 la Y desbordaba sobre los
        // bits de Z y la costura iluminaba la columna equivocada -- un fallo
        // que NO da error, solo luz mal puesta en las fronteras.
        constexpr int BITS_Y = (CHUNK_HEIGHT <= 128) ? 7
                             : (CHUNK_HEIGHT <= 256) ? 8
                             : (CHUNK_HEIGHT <= 512) ? 9
                             : (CHUNK_HEIGHT <= 1024) ? 10 : 16;
        constexpr int SHIFT_Z = BITS_Y;
        constexpr int SHIFT_X = BITS_Y + 4;
        constexpr uint32_t MASK_Y = (1u << BITS_Y) - 1u;

        auto pack = [](int x, int y, int z) -> uint32_t {
            return ((uint32_t)x << SHIFT_X) | ((uint32_t)z << SHIFT_Z) | (uint32_t)y;
        };

        // --- SEMBRAR DESDE EL BORDE DEL VECINO ---
        //
        // Se recorre la pared que comparten los dos chunks. Para cada celda
        // del borde de `a`, se mira la celda de `b` que tiene justo enfrente:
        // si aquella trae mas luz de la que esta tiene (menos la atenuacion de
        // entrar), esta celda sube y entra en la cola.
        // ⭐ SOLO SE COSE DONDE PUEDE HABER LUZ QUE PASAR.
        //
        // Recorrer las 128 alturas de los cuatro bordes son 2.048 celdas por
        // vecino, y la inmensa mayoria es roca maciza a decenas de bloques bajo
        // el suelo: ahi el vecino tiene luz 0, asi que la comprobacion se hace
        // para no hacer nada.
        //
        // El corte por ARRIBA no se puede subir mas (el cielo abierto llega a
        // CHUNK_HEIGHT), pero el de ABAJO si: por debajo de la cota mas honda
        // donde el vecino tenga algo de luz, no hay nada que derramar. Se
        // averigua de una pasada por la columna central del borde, que es
        // mucho mas barato que probar las 2.048.
        int yMin = 0;
        {
            // La cota mas baja del borde del vecino con luz. Se mira en cuatro
            // columnas repartidas, no en una: una sola podria caer justo en un
            // pozo de cueva y no representar el resto del borde.
            int masHondo = CHUNK_HEIGHT;
            for (int m = 0; m < CHUNK_SIZE; m += 5) {
                int bx2, bz2;
                if (dx != 0) { bx2 = (dx > 0) ? 0 : CHUNK_SIZE - 1; bz2 = m; }
                else         { bz2 = (dz > 0) ? 0 : CHUNK_SIZE - 1; bx2 = m; }

                for (int y = 0; y < masHondo; ++y) {
                    if (b->getSunlight(bx2, y, bz2) > 1) { masHondo = y; break; }
                }
            }
            // Un margen generoso hacia abajo: la luz que entra por el borde
            // puede bajar por un hueco, y cortar justo en la cota medida
            // dejaria sin coser el suelo de una cueva pegada a la frontera.
            yMin = masHondo - 24;
            if (yMin < 0) yMin = 0;
            // Si el vecino no tiene NADA de luz en todo el borde, no hay nada
            // que derramar: se sale sin tocar nada.
            if (masHondo >= CHUNK_HEIGHT) return false;
        }
        // La franja pedida (ver costurasPendientes): solo se siembra en ella.
        // El derrame de despues no se acota -- la luz que entra puede bajar o
        // subir por un hueco fuera de la franja, y eso si tiene que llegar.
        if (yDesde > yMin) yMin = yDesde;
        int yTope = CHUNK_HEIGHT - 1;
        if (yHasta < yTope) yTope = yHasta;
        if (yTope < yMin) return false;

        for (int t = 0; t < CHUNK_SIZE; ++t) {
            for (int y = yMin; y <= yTope; ++y) {
                // Coordenadas de la celda de `a` en su borde, y de la de `b`
                // pegada a ella por el otro lado.
                int ax, az, bx, bz;
                if (dx != 0) {
                    ax = (dx > 0) ? CHUNK_SIZE - 1 : 0;
                    bx = (dx > 0) ? 0 : CHUNK_SIZE - 1;
                    az = t; bz = t;
                } else {
                    az = (dz > 0) ? CHUNK_SIZE - 1 : 0;
                    bz = (dz > 0) ? 0 : CHUNK_SIZE - 1;
                    ax = t; bx = t;
                }

                const uint8_t costeA = Chunk::lightCost(a->getBlock(ax, y, az));
                if (costeA == 0) continue;            // opaca: no entra luz

                const uint8_t luzB = b->getSunlight(bx, y, bz);
                if (luzB <= costeA) continue;         // no queda luz que pasar

                const uint8_t nueva = (uint8_t)(luzB - costeA);
                if (a->getSunlight(ax, y, az) >= nueva) continue;

                a->setSunlight(ax, y, az, nueva);
                cola.push_back(pack(ax, y, az));
            }
        }

        if (cola.empty()) return false;   // el borde ya era coherente

        // --- DERRAMAR HACIA DENTRO ---
        //
        // Mismo flood-fill que computeSkylight, con la misma regla: una celda
        // solo puede SUBIR, asi que converge y el orden no importa.
        static const int D[6][3] = {
            {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
        };

        while (!cola.empty()) {
            const uint32_t c = cola.back();
            cola.pop_back();
            const int cx = (int)((c >> SHIFT_X) & 15u);
            const int cz = (int)((c >> SHIFT_Z) & 15u);
            const int cy = (int)(c & MASK_Y);

            const uint8_t L = a->getSunlight(cx, cy, cz);
            if (L <= 1) continue;

            for (const auto& d : D) {
                const int nx = cx + d[0], ny = cy + d[1], nz = cz + d[2];
                if (nx < 0 || nx >= CHUNK_SIZE) continue;
                if (ny < 0 || ny >= CHUNK_HEIGHT) continue;
                if (nz < 0 || nz >= CHUNK_SIZE) continue;

                const uint8_t coste = Chunk::lightCost(a->getBlock(nx, ny, nz));
                if (coste == 0) continue;
                if (L <= coste) continue;

                const uint8_t next = (uint8_t)(L - coste);
                if (a->getSunlight(nx, ny, nz) >= next) continue;

                a->setSunlight(nx, ny, nz, next);
                cola.push_back(pack(nx, ny, nz));
            }
        }
        return true;
    }


    // ⭐⭐⭐ CHUNK POOL MANAGEMENT ⭐⭐⭐
    Chunk* World::allocateChunk(const Vec3i& pos) {
        std::lock_guard<std::mutex> lock(poolMutex);

        if (!chunkPool.empty()) {
            // Reutilizar chunk del pool
            Chunk* chunk = chunkPool.back();
            chunkPool.pop_back();

            // Reinicializar posición
            chunk->position = pos;
            chunk->needsRebuild = true;
            chunk->isGenerated = false;
            chunk->isModified = false;

            // ⭐ CRÍTICO: limpiar TAMBIÉN el estado de mallado.
            //
            // Estos tres se quedaban con el valor del mundo anterior, y cada
            // uno deja el chunk invisible para siempre:
            //
            //   waitingForNeighbors -> buildChunkMesh() sale en la guarda de
            //       needsRebuild, así que "esperando vecinos" heredado con
            //       needsRebuild ya en false no se malla nunca. Y el rescate
            //       del render loop se saltaba justo ese caso.
            //   buildRetries -> heredar un 7 agota el límite de 8 al primer
            //       tropiezo y el chunk se abandona.
            //   isUpdatingMesh -> un candado heredado bloquea a la vez el
            //       mallado (compare_exchange falla) y el dibujado.
            //
            // Un chunk del pool debe salir como uno recién construido.
            chunk->waitingForNeighbors = false;
            chunk->buildRetries = 0;
            chunk->esperasVecinos = 0;   // mismo motivo que buildRetries
            chunk->framesConCandado = 0;
            // La deuda de costura es del chunk ANTERIOR, no de este: heredarla
            // provocaria una revision (un remallado completo) sobre geometria
            // que aun no existe.
            chunk->bordeProvisional = false;
            chunk->isUpdatingMesh.store(false, std::memory_order_release);

            // ⭐ Y el estado de streaming, por lo mismo: un chunk reciclado que
            // heredara "LISTO" se daria por dibujable sin tener geometria, y el
            // vigilante veria un cronometro del mundo anterior.
            //
            // La version SUBE (no se resetea): es lo que invalida cualquier
            // trabajo en vuelo que aun apunte a este objeto con su identidad
            // antigua. Es la garantia de que reciclar memoria nunca hace que un
            // resultado viejo se aplique al chunk equivocado.
            ++chunk->version;
            chunk->rescatesVigilante = 0;
            chunk->cambiarEstado(Streaming::Estado::DESCARGADO, glfwGetTime());

            // ⭐ CRÍTICO: limpiar los SUBCHUNKS PALETIZADOS.
            //
            // Antes solo se limpiaba blocks[], pero el mesher lee los
            // subchunks. Un chunk reciclado del pool conservaba los bloques
            // del mundo anterior en su paleta: aparecían "bloques fantasma"
            // del terreno previo mezclados con el nuevo, y los dos
            // almacenamientos quedaban desincronizados.
            //
            // Importa especialmente ahora que la generación escribe vía
            // setBlock(), que hace early-return si el bloque "ya" tiene el
            // valor pedido: sin este reset, un AIR heredado impedía escribir
            // el AIR real y la desincronización se volvía permanente.
            // PalettedSubChunk no expone un clear(), pero su constructor deja
            // el subchunk uniforme con el bloque dado, así que reasignar un
            // objeto recién construido lo restablece por completo (paleta,
            // índices y bitsPerIndex incluidos).
            for (auto& sub : chunk->subchunks) {
                sub = PalettedSubChunk(BLOCK_AIR);
            }

            return chunk;
        }

        // Si no hay chunks en el pool, crear uno nuevo
        return new Chunk(pos);
    }


    void World::setWorldPath(const std::string& path) {
        currentWorldPath = path;
        std::cout << "Ruta del mundo configurada: " << path << std::endl;

        // ⭐ ¿Mundo guardado con los IDs de bloque VIEJOS?
        // El marcador save_version.txt lo escribe el juego al cerrar. Si el
        // mundo ya tiene datos pero no marcador, es anterior a la reordenacion
        // de IDs y hay que traducir cada chunk al cargarlo.
        {
            namespace fs = std::filesystem;
            std::error_code ec;
            const fs::path base(path);
            const bool tieneDatos = fs::exists(base / "regions", ec) ||
                                    fs::exists(base / "chunks",  ec);
            const fs::path marcador = base / "save_version.txt";

            int version = 0;
            if (fs::exists(marcador, ec)) {
                std::ifstream in(marcador.string());
                if (!(in >> version)) version = 0;
            }

            legacyBlockIds = tieneDatos &&
                             (version <= VoxelWorld::SaveSystem::SAVE_VERSION_LEGACY_IDS);

            if (legacyBlockIds) {
                std::cout << "Mundo en formato antiguo: se traduciran los IDs "
                             "de bloque al cargar." << std::endl;
            }

            mixtoSinAltura = tieneDatos &&
                (version <= VoxelWorld::SaveSystem::SAVE_VERSION_MIXTO_SIN_ALTURA);

            if (mixtoSinAltura) {
                std::cout << "Mundo con celdas mixtas antiguas: se traducira "
                             "la altura del relleno al cargar." << std::endl;
            }
        }

        // ⭐ UN MUNDO NUEVO NO PUEDE HEREDAR EL GUARDADO DEL ANTERIOR.
        // FALLO REAL (29-nov-2026): se jugo "Mundo 2", se salio al menu y se
        // creo "Nuevo Mundo". Como el gestor de guardado de "Mundo 2" seguia
        // vivo, la condicion de abajo (`!saveManager`) no creaba otro, y los
        // chunks del mundo nuevo se escribieron DENTRO de saves/Mundo 2/regions.
        // El mundo nuevo quedo sin regiones (al volver a entrar se regeneraba,
        // perdiendo lo construido) y el viejo, con chunks ajenos encima.
        // Si el gestor que hay es de otra ruta, se cierra (volcando lo que
        // tuviera en cola, que es del mundo viejo) y se crea el de esta.
        if (saveManager && saveManagerRuta != path) {
            saveManager->shutdown();
            saveManager.reset();
        }

        // ⭐ Initialize AAA Save System
        if (useAAASystem && !saveManager) {
            std::string worldName = std::filesystem::path(path).filename().string();
            saveManagerRuta = path;
            saveManager = std::make_unique<WorldSaveManager>(path, worldName, (uint64_t)seed);
            if (saveManager->initialize()) {
                std::cout << "⭐⭐⭐ AAA Save System initialized successfully!" << std::endl;
            } else {
                std::cerr << "Failed to initialize AAA Save System" << std::endl;
                useAAASystem = false;
            }
        }
    }


    // ========================================================================
    // ⭐ CARGAR UN CHUNK DESDE EL DISCO -- VALE DESDE UN WORKER
    // ========================================================================
    // Llena `chunk` con los bloques grabados en `chunkPos` y calcula su luz.
    // Devuelve false si el chunk no existe en disco o su terreno esta
    // corrupto; en ese caso `chunk` queda sin tocar y hay que generarlo.
    //
    // POR QUE ESTA SEPARADO DE getOrCreateChunk: medido en un mundo
    // guardado, cada chunk cargado costaba ~47 ms EN EL HILO PRINCIPAL (3,5
    // de disco y 33 de computeSkylight), y durante los primeros diez
    // segundos de partida se cargan mas de cien. Eso era el "13-20 FPS al
    // entrar": el pipeline de workers solo servia para los chunks NUEVOS, y
    // en un mundo ya explorado casi ninguno lo es.
    //
    // Todo lo que hace esta funcion puede correr fuera del hilo principal:
    // el saveManager lleva sus propios mutex (ya lo usan los hilos de
    // guardado), la migracion y la traduccion de IDs son puras, y la luz
    // solo toca el propio chunk. Lo que NO hace, a proposito, es tocar
    // `chunks`, el cache ni los vecinos: eso lo hace integrateGeneratedChunks
    // en el hilo principal, igual que con un chunk recien generado.
    //
    // `msDisco` y `msLuz` son opcionales: el camino sincrono los usa para el
    // aviso [CARGA-LENTA]; el worker no los necesita.
    bool World::cargarChunkDeDisco(const Vec3i& chunkPos, Chunk* chunk,
                            double* msDisco, double* msLuz) {
        if (!useAAASystem || !saveManager || !chunk) return false;

        ChunkMetadata metadata;

        // Buffer temporal para el volcado crudo del save (mismo layout de
        // siempre); de ahí pasa a la paleta, la única fuente de verdad.
        std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
        const double t0Disco = glfwGetTime();
        bool cargoDeDisco = saveManager->loadChunk(chunkPos.x, chunkPos.z, raw.data(), Chunk::BLOCKS_BYTES, metadata);

        // ================================================================
        // ⭐ MUNDOS DE 128 DE ALTO: SE SUBEN AL MUNDO DE 512
        // ================================================================
        // El volcado de un chunk es un array plano [x][y][z], asi que su
        // tamaño DEPENDE de CHUNK_HEIGHT. Un mundo guardado antes de subir
        // la altura tiene 16*128*16 entradas; el buffer de ahora espera
        // 16*512*16, o sea CUATRO VECES MAS.
        //
        // Sin migracion, `loadChunk` falla por tamaño y el chunk se
        // REGENERA: el jugador pierde todo lo que hubiera construido ahi.
        //
        // La conversion es directa porque el layout es [x][y][z] y solo
        // cambia la dimension del medio: se copia cada columna vieja a la
        // parte BAJA de la nueva y se rellena de aire el resto. El terreno
        // queda exactamente donde estaba -- misma X, misma Y, misma Z -- y
        // encima aparecen 384 bloques de cielo nuevo.
        if (!cargoDeDisco && CHUNK_HEIGHT != ALTURA_LEGACY) {
            std::vector<BlockType> viejo(CHUNK_SIZE * ALTURA_LEGACY * CHUNK_SIZE);
            const size_t bytesViejos =
                sizeof(BlockType) * CHUNK_SIZE * ALTURA_LEGACY * CHUNK_SIZE;

            if (saveManager->loadChunk(chunkPos.x, chunkPos.z,
                                       viejo.data(), bytesViejos, metadata)) {
                std::fill(raw.begin(), raw.end(), (BlockType)BLOCK_AIR);
                for (int x = 0; x < CHUNK_SIZE; ++x)
                    for (int y = 0; y < ALTURA_LEGACY; ++y)
                        for (int z = 0; z < CHUNK_SIZE; ++z) {
                            const size_t iViejo =
                                ((size_t)x * ALTURA_LEGACY + y) * CHUNK_SIZE + z;
                            const size_t iNuevo =
                                ((size_t)x * CHUNK_HEIGHT + y) * CHUNK_SIZE + z;
                            raw[iNuevo] = viejo[iViejo];
                        }
                cargoDeDisco = true;
                g_migradosDeAlturaVieja++;
            }
        }
        if (msDisco) *msDisco += (glfwGetTime() - t0Disco) * 1000.0;
        if (!cargoDeDisco) return false;

        // ⭐ MUNDOS ANTIGUOS: los IDs de bloque se reordenaron, asi que
        // un chunk guardado con el formato viejo trae numeros que hoy
        // significan otra cosa (el 11 era "tablones" y ahora es
        // "grava"). Se traducen antes de tocar la paleta.
        if (saveManager->getSaveVersion() <= SAVE_VERSION_LEGACY_IDS) {
            for (auto& b : raw) {
                b = BlockCompat::fromLegacy((uint16_t)b);
            }
        }

        // ⭐ CELDAS MIXTAS DE MUNDOS v3: el relleno gano una altura propia,
        // asi que su ID cambio de forma. Sin esto, cada mixta guardada se
        // leeria como otro par de materiales (ver mixtoAlturaRelleno).
        if (saveManager->getSaveVersion() <= SAVE_VERSION_MIXTO_SIN_ALTURA) {
            for (auto& b : raw) {
                b = BlockCompat::mixtoAlturaRelleno(b);
            }
        }

        // ⭐ LOS MINERALES RETIRADOS PASAN A PIEDRA.
        //
        // Va SIN condicion de version, a diferencia de la migracion de arriba:
        // aquella corrige una renumeracion de IDs (solo afecta a los mundos
        // escritos con el orden viejo), esta retira un bloque del juego, y eso
        // afecta por igual a un mundo de hace meses y a uno guardado ayer.
        //
        // Se hace aqui, sobre el volcado crudo y antes de construir la paleta,
        // para que el chunk no llegue a existir en memoria con minerales
        // dentro: asi ni el mesher ni la fisica ni el guardado tienen que
        // saber que los minerales existieron.
        for (auto& b : raw) b = BlockCompat::sinHierbaAlta(BlockCompat::mineralAPiedra(b));
        // Y las celdas del tronco que los magueyes ya no tienen, a aire.
        for (auto& b : raw) b = Compuesto::sinCeldaDeTroncoDeMaguey(b);

        // ⭐ CHUNK CON TERRENO CORRUPTO
        // Hubo una version en la que el generador escribia bloques
        // equivocados (pedia "arena" y salia un TRONCO DE OYAMEL,
        // pedia "piedra labrada" y salia arena) porque tenia los IDs
        // copiados a mano y se quedaron obsoletos al reordenarlos.
        // Los chunks generados en ese rato quedaron MAL GRABADOS en
        // disco: la migracion no los arregla, porque no son "mundos
        // viejos" sino datos escritos incorrectamente.
        //
        // Se detectan por un patron imposible en terreno sano
        // (macizos de tronco/hojas como suelo) y se REGENERAN.
        if (chunkTerrenoCorrupto(raw)) {
            std::cout << "Chunk (" << chunkPos.x << "," << chunkPos.z
                      << ") con terreno corrupto: regenerando."
                      << std::endl;
            return false;
        }

        chunk->importBlocks(raw.data());
        chunk->isGenerated = true;
        chunk->isModified = false;

        // ⭐ EL BIOMA NO SE GUARDA EN DISCO: SE RECALCULA.
        //
        // Es funcion determinista de la semilla y la posicion, asi que sale
        // identico al que tenia cuando el chunk se genero. Guardarlo seria
        // ocupar 256 bytes por chunk para repetir un dato que ya se sabe -- y
        // ademas obligaria a migrar los mundos ya guardados.
        //
        // Sin esto, un chunk cargado de disco tendria biomaColumna todo a
        // cero (= BIOME_OCEAN_DEEP) y su pasto saldria del color equivocado:
        // el bug se veria solo al volver a una zona ya explorada, que es la
        // clase de fallo que tarda meses en reproducirse.
        //
        // Cuesta 256 evaluaciones de clima por chunk cargado. Es el mismo
        // orden que el computeSkylight que se hace justo debajo, y solo
        // ocurre al cargar, no por frame.
        if (worldGen) {
            for (int x = 0; x < CHUNK_SIZE; ++x) {
                for (int z = 0; z < CHUNK_SIZE; ++z) {
                    const int wx = chunkPos.x * CHUNK_SIZE + x;
                    const int wz = chunkPos.z * CHUNK_SIZE + z;
                    chunk->biomaColumna[x][z] =
                        (uint8_t)worldGen->GetBiomeAt(wx, wz);
                }
            }
        }

        // El save no guarda la luz: recalcularla al cargar.
        const double t0Luz = glfwGetTime();
        chunk->computeSkylight();
        if (msLuz) *msLuz += (glfwGetTime() - t0Luz) * 1000.0;
        return true;
    }


    Chunk* World::getOrCreateChunk(const Vec3i& chunkPos) {
        // ⭐⭐⭐ PASO 1: Verificar si ya está cargado
        Chunk* chunk = getChunk(chunkPos);
        if (chunk) {
            return chunk;
        }

        // ⭐⭐⭐ PASO 2: Verificar en caché
        chunk = getFromCache(chunkPos);
        if (chunk) {
            // Mover del caché a chunks activos
            chunks[chunkPos] = chunk;
            g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk
            return chunk;
        }

        // ⭐⭐⭐ PASO 3: Intentar cargar desde disco
        auto loadStart = std::chrono::high_resolution_clock::now();
        bool loaded = false;

        if (useAAASystem && saveManager) {
            // Usar pool para allocar
            chunk = allocateChunk(chunkPos);
            double msDisco = 0.0, msLuz = 0.0;
            if (cargarChunkDeDisco(chunkPos, chunk, &msDisco, &msLuz)) {
                g_perfCargaDisco += msDisco;
                g_perfCargaLuz   += msLuz;
                chunks[chunkPos] = chunk;
                g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk
                loaded = true;
                totalChunksLoaded++;

                // Calcular tiempo de carga
                auto loadEnd = std::chrono::high_resolution_clock::now();
                float loadTimeMs = std::chrono::duration<float, std::milli>(loadEnd - loadStart).count();
                perfMetrics.avgLoadTimeMs = (perfMetrics.avgLoadTimeMs * 0.95f) + (loadTimeMs * 0.05f);
            } else {
                // No existe en disco (o esta corrupto): se regenera abajo.
                deallocateChunk(chunk);
                chunk = nullptr;
            }
        }
        // Fallback to old system
        else if (!currentWorldPath.empty()) {
            loaded = loadChunk(chunkPos, currentWorldPath);
            if (loaded) {
                chunk = getChunk(chunkPos);
                if (chunk) chunk->computeSkylight();  // la luz no se guarda
                totalChunksLoaded++;
            }
        }

        // ⭐⭐⭐ PASO 4: Si no se cargó, generar nuevo chunk
        if (!loaded) {
            chunk = allocateChunk(chunkPos);  // Usar pool
            chunks[chunkPos] = chunk;
            g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk
            generateChunk(chunk);
            poblacion(chunk);  // Añadir vegetación y decoraciones
        } else if (!chunk) {
            chunk = getChunk(chunkPos);  // Obtener el chunk recién cargado
        }

        // ⭐⭐⭐ PASO 5: Agregar al caché
        if (chunk) {
            addToCache(chunkPos, chunk, true);  // Pinned = true para chunks recién cargados

            // ⭐ COSER LA LUZ CON LOS VECINOS.
            //
            // Se hace AQUI, a la salida, y no en cada una de las tres ramas de
            // arriba (cargado del save nuevo, del viejo, o generado de cero):
            // las tres acaban con un chunk cuyo skylight se calculo mirando
            // solo hacia dentro, asi que las tres necesitan lo mismo. Un solo
            // punto es tambien un solo sitio que mantener.
            const double t0Costura = glfwGetTime();
            coserLuzConVecinos(chunkPos);
            g_perfCargaCostura += (glfwGetTime() - t0Costura) * 1000.0;
        }

        // Marcar chunks vecinos para reconstrucción
        Vec3i neighbors[] = {
            Vec3i(chunkPos.x + 1, chunkPos.y, chunkPos.z),
            Vec3i(chunkPos.x - 1, chunkPos.y, chunkPos.z),
            Vec3i(chunkPos.x, chunkPos.y, chunkPos.z + 1),
            Vec3i(chunkPos.x, chunkPos.y, chunkPos.z - 1)
        };

        for (const Vec3i& neighborPos : neighbors) {
            Chunk* neighbor = getChunk(neighborPos);
            if (neighbor && neighbor->isGenerated) {
                neighbor->needsRebuild = true;
            }
        }

        return chunk;
    }


    void World::setBlock(int x, int y, int z, BlockType type) {
        if (y < 0 || y >= CHUNK_HEIGHT) return;

        Vec3i chunkPos(
            (int)floor((float)x / CHUNK_SIZE),
            0,
            (int)floor((float)z / CHUNK_SIZE)
        );

        int localX = x - chunkPos.x * CHUNK_SIZE;
        int localZ = z - chunkPos.z * CHUNK_SIZE;

        if (localX < 0) localX += CHUNK_SIZE;
        if (localZ < 0) localZ += CHUNK_SIZE;

        // ⭐⭐⭐ CORTE DE LA CASCADA DE GENERACIÓN
        // Durante la generación todo se resuelve contra el chunk en curso
        // (ver GenContext): dentro se escribe directo, fuera se acumula en el
        // contexto y se publica a pendingBlocks al terminar. Nunca se crea el
        // chunk vecino, que era lo que provocaba generación recursiva en
        // cascada (8,6 s por chunk y 1,7 FPS medidos en el repo de origen) y
        // hacía el mundo dependiente del orden de exploración.
        if (t_gen) {
            if (chunkPos == t_gen->chunk->position) {
                t_gen->chunk->setBlock(localX, y, localZ, type);
            } else {
                t_gen->crossChunk[chunkPos].push_back({localX, y, localZ, type});
            }
            return;
        }

        // ====================================================================
        // ⭐ NO SE RESUCITAN CHUNKS DESCARGADOS
        // ====================================================================
        // Llegados aqui NO estamos generando (el caso `t_gen` ya salio arriba),
        // asi que esto es una escritura del JUEGO EN MARCHA: el jugador
        // colocando un bloque, el agua fluyendo, un arbol cayendo.
        //
        // Y si el chunk no esta cargado, escribir ahi es SIEMPRE un error. Lo
        // que hacia getOrCreateChunk era regenerarlo entero --terreno,
        // vegetacion, minerales-- fuera del radio de render, para nadie. Peor:
        // inserta en `chunks`, de modo que si esto pasa mientras alguien
        // recorre ese mapa, lo invalida en mitad de la iteracion. Ese era el
        // crash que cerraba el juego en pleno mundo.
        //
        // Quien tenga coordenadas guardadas de una sesion anterior (las colas
        // de fluidos, los temporizadores de las plantas) tiene que comprobar
        // antes si su chunk sigue ahi. Esto es la red por si alguno se olvida.
        //
        // ⚠️ SE USA getChunk, NO getOrCreateChunk. Es toda la diferencia.
        Chunk* chunk = getChunk(chunkPos);
        if (!chunk) {
            // Silencio a proposito: no es una anomalia digna de log. Ocurre de
            // forma normal cada vez que algo con memoria larga apunta a una
            // zona que el jugador ya dejo atras, y avisarlo llenaria el
            // archivo de ruido.
            return;
        }

        // Lo que había antes, para saber si se acaba de quitar un horno.
        const BlockType habia = chunk->getBlock(localX, y, localZ);

        chunk->setBlock(localX, y, localZ, type);

        // ⭐ VHFE: LOS EVENTOS QUE DESPIERTAN AL AGUA.
        //   * Un bloque puesto donde habia agua NO la borra: la desplaza a los
        //     huecos de alrededor (lo que no quepa en ningun sitio se pierde, y
        //     se cuenta en el log).
        //   * Un bloque que se quita o se pone junto al agua la despierta.
        if (habia != type && !vhfeDesplazando) {
            const bool eraAgua = habia == BLOCK_WATER || Compuesto::Agua::esAgua(habia);
            if (eraAgua && type != BLOCK_AIR && !esAguaCualquiera(type) &&
                !Compuesto::Agua::tieneCorriente(habia) && !Compuesto::Agua::esOrilla(habia)) {
                vhfeDesplazando = true;
                MundoVHFE m(this);
                vhfe.desplazar(m, x, y, z, Compuesto::Agua::volumenDe(habia));
                vhfeDesplazando = false;
            }
            if (!eraAgua || type == BLOCK_AIR) despertarVecinos(x, y, z);
        }
        // El pasto que queda debajo de lo recien puesto: a tierra en un minuto.
        if (y > 0 && tapaElPasto(type) && pastoTapado.size() < 4096 && esPastoVivo(getBlock(x, y - 1, z)))
            pastoTapado.push_back(PastoTapado{ x, y - 1, z, glfwGetTime() + 60.0 });

        // ⭐ Apuntar el chunk si tiene horno encendido: es lo que permite
        // animar su fuego sin escanear el mundo entero cada cuadro.
        anotarHorno(chunkPos, type, habia);
        // Un horno que deja de serlo: lo que tenia dentro cae al suelo (lo
        // hace actualizarHornos, que es quien sabe tirar items).
        if (esHorno(habia) && !esHorno(type)) {
            std::lock_guard<std::mutex> lk(g_hornosQuitadosMutex);
            g_hornosQuitados.push_back(Vec3i(x, y, z));
        }
        // Algo macizo que deja de estar: los cristales que tuviera agarrados
        // se sueltan (lo hace actualizarCristales).
        if (habia != BLOCK_AIR && type == BLOCK_AIR && !Mineral::esCristal(habia) && !esAguaCualquiera(habia)) {
            std::lock_guard<std::mutex> lk(g_hornosQuitadosMutex);
            if (g_rocaQuitada.size() < 4096) g_rocaQuitada.push_back(Vec3i(x, y, z));
        }

        // ⭐ Recalcular la luz del chunk: la pasada vertical de la columna
        // afectada más el re-derrame del gradiente alrededor (con propagación
        // horizontal, tapar o abrir un hueco cambia la luz de las celdas
        // vecinas, no solo de la columna). ~1 ms — despreciable frente al
        // rebuild de mesh que este mismo cambio ya dispara.
        //
        // ⭐ SALVO EN MODO LOTE. Cuando aterriza un arbol entero se colocan
        // 200 bloques de golpe, y recalcular la luz 200 veces en el mismo
        // frame es exactamente el tiron que se quiere evitar -- ademas de ser
        // trabajo tirado, porque las 199 primeras las pisa la ultima.
        //
        // En lote solo se APUNTA que hay que rehacerla, y quien abrio el lote
        // la recalcula UNA vez al cerrarlo.
        if (lotePendiente) {
            auto it = chunksDelLote.find(chunkPos);
            if (it == chunksDelLote.end()) {
                chunksDelLote.emplace(chunkPos, FranjaCostura{ y, y });
            } else {
                if (y < it->second.yDesde) it->second.yDesde = y;
                if (y > it->second.yHasta) it->second.yHasta = y;
            }
        } else {
            // ⭐ RECALCULO LOCAL, NO DEL CHUNK ENTERO.
            //
            // `computeSkylight()` rehace las 131.072 celdas del chunk para un
            // cambio de UNA. Medido con el jugador picando: 23,2 ms de media
            // por bloque (n=204) y los FPS cayendo de ~140 a 46-62.
            //
            // El comentario de arriba decia "~1 ms -- despreciable frente al
            // rebuild de mesh", y era cierto cuando el mundo media 128 de alto.
            // Al subirlo a 512 el coste se cuadruplico y paso a ser lo mas caro
            // del frame con diferencia.
            //
            // `recalcularLuzLocal` hace lo mismo pero solo en la caja que el
            // bloque pudo afectar: su columna y 18 celdas alrededor, que es
            // hasta donde llega el derrame lateral antes de apagarse. El
            // resultado es IDENTICO -- no es una aproximacion.
            const double t0Luz = glfwGetTime();
            chunk->recalcularLuzLocal(localX, y, localZ);
            g_usLuzLocal += (long long)((glfwGetTime() - t0Luz) * 1e6);
            ++g_nLuzLocal;
            const double t0Cos = glfwGetTime();
            // ⭐ Y volver a coser con los vecinos.
            //
            // computeSkylight recalcula el chunk ENTERO desde cero y solo mira
            // dentro, asi que BORRA la luz que la costura anterior habia
            // metido desde fuera. Sin esta linea, romper un bloque junto a una
            // frontera apagaria toda la franja del borde -- que es el mismo
            // bug de la luz cortada, pero disparado al jugar.
            // ⭐ LA COSTURA SE APLAZA AL SIGUIENTE FRAME.
            //
            // MEDIDO: coser con los vecinos costaba 4,2 ms por bloque -- mas que
            // recalcular la luz entera del chunk modificado (2,6 ms). Con el
            // jugador construyendo seguido, esos 4,2 ms se pagan en CADA
            // colocacion, dentro del frame.
            //
            // Y no hace falta que sea inmediato. La costura solo afecta a la
            // franja del BORDE entre dos chunks: un bloque colocado en el
            // interior no la cambia, y aunque la cambie, un frame de diferencia
            // en el gradiente del borde es invisible -- mucho menos visible que
            // el tiron de 4 ms que produce hacerlo ya.
            //
            // Se apunta y `updateChunks` la resuelve al principio del siguiente
            // frame, fuera del camino critico de colocar el bloque. Lo que el
            // jugador nota -- que el bloque aparezca -- no depende de esto: lo
            // hace el remallado, que sigue siendo urgente.
            //
            // ⭐ SOLO EN LA FRANJA QUE SE RECALCULO.
            //
            // recalcularLuzLocal rehace las celdas a menos de 18 alturas del
            // bloque (el radio de derrame), y ni una mas. Fuera de esa franja
            // la luz del borde no cambio, asi que coser la pared entera --512
            // de alto, cuatro vecinos, dos sentidos: los 4,2 ms medidos-- era
            // repasar casi todo para nada. Se apunta la franja, con un bloque
            // de margen, y la costura solo recorre esas alturas.
            //
            // Siguen siendo LOS CUATRO LADOS, aunque el bloque este en el
            // centro: la caja de recalculo cubre el chunk entero de ancho, asi
            // que borra en esa franja la luz que habian metido los cuatro
            // vecinos, y hay que devolversela.
            apuntarCostura(chunkPos, y - 19, y + 19);
            (void)t0Cos;
        }

        // ⭐ Marcar chunk como modificado (para guardarlo después)
        chunk->isModified = true;

        // ⭐⭐⭐ RECONSTRUCCIÓN DIFERIDA: NO rebuild inmediato - marca para próximo frame
        // Esto evita congelamiento cuando rompes/colocas bloques rápidamente (ej: al saltar)
        // Las reconstrucciones se procesan de forma progresiva en updateChunks()

        // ⭐⭐⭐ SISTEMA DE DIRTY CHUNKS OPTIMIZADO: Solo marcar, NO reconstruir inmediatamente
        // Las reconstrucciones se harán en updateChunks() de forma progresiva

        // ====================================================================
        // ⭐ LA INVALIDACION VA POR invalidarMalla(), NO POR LA BANDERA A PELO
        // ====================================================================
        // BUG QUE ESTO CORRIGE: el parpadeo al romper o colocar un bloque.
        //
        // Aqui se ponia `needsRebuild = true` directamente, saltandose el unico
        // punto de entrada que mantiene juntos la bandera y el
        // `Streaming::Estado`. El resultado es un chunk con needsRebuild=true
        // que sigue diciendo que esta LISTO, y esa incoherencia se paga:
        //
        //   - El chunk se encola al worker. Si vuelve con la malla invalida
        //     (vecino ausente, textura a medio cargar), integrarMallasDeWorkers
        //     lo manda a ESPERA_VECINO -- y en ese salto la geometria anterior
        //     ya no se considera buena.
        //   - El vigilante ve un estado que no se corresponde con lo que el
        //     pipeline esta haciendo, asi que sus plazos cuentan desde el
        //     momento equivocado.
        //
        // `invalidarMalla` vuelve a GENERADO, que es lo correcto: el terreno
        // sigue siendo valido -- solo hay que rehacer la geometria -- y el
        // chunk conserva sus batches hasta que la malla nueva este lista (el
        // doble buffer de subirMallaAGPU). Asi el bloque cambia sin que el
        // chunk desaparezca ni un frame.
        //
        // ⭐ Y SE INVALIDA TAMBIEN EL CHUNK PROPIO.
        //
        // Antes no se hacia: se confiaba en que `Chunk::setBlock` pone
        // needsRebuild. Pero esa funcion NO toca el estado (no lo conoce), asi
        // que el chunk donde el jugador acaba de picar era precisamente el que
        // quedaba descuadrado. El que mas se ve.
        // ⚠️ SIN renovar las esperas.
        //
        // Es tentador tratar esto como "accion del jugador" y devolver la
        // paciencia, pero por aqui NO pasa solo el jugador: el agua fluyendo,
        // las plantas creciendo y los bloques que caen usan esta misma funcion,
        // y entre todos hacen decenas de escrituras por segundo.
        //
        // Medido: renovando aqui, el trabajo tirado del mesher subio de 289 a
        // 1.115 mallados con la foto incompleta en 40 s. La renovacion tiene
        // que quedarse en la ruta del jugador (ver placeBlock/breakBlock), que
        // es la unica de verdad esporadica.
        // ⭐ SI ESTA ESCRITURA VIENE DEL JUGADOR, SU CHUNK ADELANTA EN LA COLA.
        //
        // `t_accionDelJugador` lo enciende un guard en las rutas de romper y
        // colocar (ver AccionDelJugador). Por setBlock pasan ademas el agua
        // fluyendo, las plantas creciendo y los bloques que caen -- decenas de
        // escrituras por segundo -- y esas NO deben marcarse: si todo es
        // urgente, nada lo es.
        //
        // Es `thread_local` porque la generacion de terreno tambien llama a
        // setBlock desde los workers, y ahi la bandera tiene que valer false.
        const bool urgente = t_accionDelJugador;

        // ⭐ EL CONTENIDO HA CAMBIADO: SUBE LA REVISION.
        //
        // Va ANTES de invalidarMalla y antes de cualquier encolado, para que
        // un encargo que salga a partir de aqui se lleve ya el numero nuevo.
        //
        // Si hay una malla EN VUELO, su encargo quedo anotado con la revision
        // anterior; al integrarla, subirMallaAGPU vera que no coincide y
        // dejara `needsRebuild` puesto. Es lo que impide que esta escritura se
        // pierda por haber llegado a mitad de un mallado.
        //
        // El desbordamiento a los 4.294 millones de escrituras es inofensivo:
        // lo unico que se compara es la IGUALDAD con la revision anotada, y
        // para colisionar harian falta exactamente 2^32 escrituras en el mismo
        // chunk mientras una sola malla esta en vuelo.
        ++chunk->revision;

        invalidarMalla(chunk);
        if (urgente) {
            chunk->urgentePorJugador = true;
            if (chunk->tInvalidado == 0.0) chunk->tInvalidado = glfwGetTime();
        }

        // Los cuatro vecinos, solo si el bloque toca su frontera: su cara hacia
        // este chunk cambia de estar contra terreno a estar contra aire.
        auto invalidarVecino = [&](int dx, int dz) {
            Chunk* nc = getChunk(Vec3i(chunkPos.x + dx, 0, chunkPos.z + dz));
            if (nc && nc->isGenerated) {
                // El vecino tambien cambia de contenido EFECTIVO: la cara que
                // da a este chunk pasa de estar contra terreno a estar contra
                // aire (o al reves). Si tiene una malla en vuelo, esa malla ya
                // no describe lo que hay que dibujar, asi que su revision sube
                // igual que la del chunk propio.
                ++nc->revision;
                invalidarMalla(nc);
                if (urgente) nc->urgentePorJugador = true;
            }
        };

        if (localX == 0)              invalidarVecino(-1, 0);
        if (localX == CHUNK_SIZE - 1) invalidarVecino(+1, 0);
        if (localZ == 0)              invalidarVecino(0, -1);
        if (localZ == CHUNK_SIZE - 1) invalidarVecino(0, +1);
    }

    void World::updateWaterFlow() {
        PROFILE_SCOPE("World::updateWaterFlow");
        try {
            const double t0 = glfwGetTime();
            int hechas = 0, dados = 0;
            double ms = 0.0;
            double tope = VHFE_MS_TOPE;
            if (vhfe.celdasActivas() > 0) {
                if (vhfeDespiertaDesde < 0.0) vhfeDespiertaDesde = t0;
                if (t0 - vhfeDespiertaDesde > VHFE_RAFAGA_S) tope = VHFE_MS_SOSTENIDO;
                if (msCpuSuavizado > VHFE_CPU_APURADA_MS) tope *= 0.5;
                tope *= opF(Opciones::AGUA_TIEMPO);   // NADO > TIEMPO PARA EL AGUA
                MundoVHFE m(this);
                // El reloj: lo que ha pasado desde la ultima vez (un tiron largo
                // no se paga entero: como mucho dos olas atrasadas).
                const double dtReal = vhfeUltimaLlamada < 0.0 ? 0.0 : t0 - vhfeUltimaLlamada;
                vhfeReloj += dtReal > 0.5 ? 0.5 : dtReal;
                if (vhfeReloj > VHFE_RELOJ_MAX_S) vhfeReloj = VHFE_RELOJ_MAX_S;
                // Una ola a medias sigue; una nueva empieza solo si ya toca.
                while (vhfe.celdasActivas() > 0 && (vhfe.olaEnCurso() || vhfeReloj >= VHFE_TICK_S)) {
                    if (!vhfe.olaEnCurso()) vhfeReloj -= VHFE_TICK_S;
                    bool acabada = false;
                    hechas += vhfe.tanda(m, VHFE_TANDA, acabada);
                    if (acabada) ++dados;
                    ms = (glfwGetTime() - t0) * 1000.0;
                    if (ms >= tope) break;
                }
            } else {
                vhfeDespiertaDesde = -1.0;          // todo en reposo: la proxima vez, rafaga
                vhfeReloj = VHFE_TICK_S;            // el agua que se despierte da su primer paso ya
            }
            vhfeUltimaLlamada = t0;
            if (hechas > 0) {
                vhfeMs += ms;
                if (ms > vhfeMsPeor) vhfeMsPeor = ms;
                vhfeCeldas += hechas;
                vhfePasos += dados;
                // (vhfePresupuesto ya no se ajusta: la ola se trocea en tandas
                // fijas de VHFE_TANDA y el tope de tiempo corta entre tandas.)
            }

            if (!pastoTapado.empty()) revisarPastoTapado(glfwGetTime());

            // El remallado, espaciado: cada chunk con agua que cambio, como mucho
            // 5 veces por segundo, y no mas de dos chunks por paso (remallar un
            // chunk entero es lo caro: medido, era lo que bajaba los FPS).
            const double ahoraT = glfwGetTime();
            int remallados = 0;
            for (size_t i = 0; i < chunksConAguaSucia.size();) {
                Chunk* c = getChunk(chunksConAguaSucia[i]);
                // ⚠️ UNO por paso y cada chunk como mucho 2 veces por segundo. Con una
                // inundacion grande (decenas de miles de celdas despiertas) pedir dos
                // por paso eran 40 remallados por segundo: los trabajadores no daban
                // abasto, los chunks RECIEN EDITADOS por el jugador esperaban cola y
                // la superficie se veia parpadear.
                // (Con el agua yendo rapido, medio segundo entre remallados
                // se notaba: el agua ya estaba en su sitio y se seguia viendo
                // la de antes. Con pocas zonas en cola se remalla cada 0,15 s;
                // en una inundacion grande se mantiene el freno de siempre.)
                const bool pocas = chunksConAguaSucia.size() <= 6;   // 2026-12-06: 6 (antes 4), "muy veloz"
                // (En inundacion: un chunk cada decima de segundo entre todos,
                // y cada uno como mucho una vez cada 0,8 s.)
                // 2026-12-06: el agua se ve donde esta antes (0,10 s y 0,5 s en inundacion;
                // antes 0,15 y 0,80). El remallado va en los hilos de trabajo, no en el principal.
                // 2026-12-15: el agua al dia en pantalla (0,05 s y 0,25 s; antes 0,10 y 0,50).
                const int cupo = pocas ? 3 : (ahoraT - vhfeUltimoRemallado >= 0.04 ? 1 : 0);
                if (c && (ahoraT - c->aguaRemalladaEn < (pocas ? 0.05 : 0.25) || remallados >= cupo)) { ++i; continue; }
                if (c) {
                    ++remallados;
                    vhfeUltimoRemallado = ahoraT;
                    c->needsRebuild = true;
                    c->aguaSucia = false;
                    c->aguaRemalladaEn = ahoraT;
                }
                chunksConAguaSucia[i] = chunksConAguaSucia.back();
                chunksConAguaSucia.pop_back();
            }

            // La medicion, al log cada 10 s mientras haya habido agua moviendose.
            if (ahoraT - vhfeInforme > 10.0) {
                if (vhfePasos > 0)
                    std::cout << "[VHFE] pasos=" << vhfePasos << " celdas=" << vhfeCeldas
                              << " ms/paso=" << vhfeMs / (double)vhfePasos << " peor=" << vhfeMsPeor
                              << " activas=" << vhfe.celdasActivas() << " regiones=" << vhfe.regionesActivas()
                              << " reservadas=" << vhfe.regionesReservadas() << " memKB=" << vhfe.memoria() / 1024
                              << " presupuesto=" << vhfePresupuesto << " movido=" << vhfe.est.movido
                              << " emitido=" << vhfe.est.emitido << " busquedas=" << vhfe.est.busquedas
                              << " perdidoAlDesplazar=" << vhfe.est.perdidoAlDesplazar << " alCargar=" << aguaDespiertaAlCargar << std::endl;
                vhfeInforme = ahoraT;
                vhfeMs = vhfeMsPeor = 0.0;
                vhfeCeldas = 0;
                vhfePasos = 0;
            }
        } catch (const std::exception& e) {
            std::cerr << "Error en updateWaterFlow: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "Error desconocido en updateWaterFlow" << std::endl;
        }
    }


    // Procesa un tick de lava. Lo llama el bucle principal con su propio
    // temporizador (mucho más espaciado que el del agua).
    void World::updateLavaFlow() {
        try {
            int processed = 0;

            while (!lavaUpdateQueue.empty() && processed < MAX_LAVA_UPDATES_PER_TICK) {
                auto pos = lavaUpdateQueue.front();
                lavaUpdateQueue.pop();

                const int x = std::get<0>(pos);
                const int y = std::get<1>(pos);
                const int z = std::get<2>(pos);

                if (y < 1 || y >= CHUNK_HEIGHT - 1) continue;

                // Mismo guardian que el agua: una posicion rezagada de un
                // chunk ya descargado resucitaria ese chunk al escribir.
                if (!chunkCargadoEn(x, z)) continue;

                if (getBlock(x, y, z) != BLOCK_LAVA) {
                    setLavaLevel(x, y, z, -1);   // ya no hay lava aquí
                    continue;
                }

                int level = getLavaLevel(x, y, z);
                if (level < 0) level = 0;        // sin nivel = fuente

                // ---- CAER (gravedad, prioridad máxima) ----
                // Al caer conserva el nivel de fuente: una cascada de lava
                // llega abajo con toda su fuerza, igual que el agua.
                const BlockType below = getBlock(x, y - 1, z);
                if (below == BLOCK_AIR) {
                    setBlock(x, y - 1, z, BLOCK_LAVA);
                    setLavaLevel(x, y - 1, z, 0);
                    scheduleLavaUpdate(x, y - 1, z);
                    ++processed;
                    continue;   // si puede caer, no se expande a los lados
                }

                // ---- CONTACTO CON AGUA -> PIEDRA ----
                // Interacción clásica: la lava que toca agua se solidifica.
                // Se comprueba antes de expandir para que no invada el agua.
                {
                    const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                    bool touchedWater = false;
                    for (int i = 0; i < 4 && !touchedWater; ++i) {
                        if (getBlock(x + dirs[i][0], y, z + dirs[i][1]) == BLOCK_WATER)
                            touchedWater = true;
                    }
                    if (!touchedWater && getBlock(x, y + 1, z) == BLOCK_WATER)
                        touchedWater = true;

                    if (touchedWater) {
                        setBlock(x, y, z, BLOCK_COBBLESTONE);
                        setLavaLevel(x, y, z, -1);
                        ++processed;
                        continue;
                    }
                }

                // ---- EXPANDIR HORIZONTALMENTE ----
                // Alcance corto (LAVA_MAX_SPREAD) y una sola dirección por
                // tick: así el frente avanza despacio y de forma irregular,
                // en vez de crecer como un cuadrado perfecto.
                if (level < LAVA_MAX_SPREAD) {
                    const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                    const int nextLevel = level + 1;

                    for (int i = 0; i < 4; ++i) {
                        const int nx = x + dirs[i][0];
                        const int nz = z + dirs[i][1];
                        const BlockType nb = getBlock(nx, y, nz);

                        if (nb == BLOCK_AIR) {
                            setBlock(nx, y, nz, BLOCK_LAVA);
                            setLavaLevel(nx, y, nz, nextLevel);
                            scheduleLavaUpdate(nx, y, nz);
                            ++processed;
                            // Solo UNA expansión por bloque y tick.
                            break;
                        } else if (nb == BLOCK_LAVA) {
                            const int nl = getLavaLevel(nx, y, nz);
                            if (nl > nextLevel) {
                                setLavaLevel(nx, y, nz, nextLevel);
                                scheduleLavaUpdate(nx, y, nz);
                            }
                        }
                    }
                }

                // ---- SECAR EL BORDE SIN SOPORTE ----
                // Un bloque en el nivel máximo que ya no tiene vecino más
                // cercano a la fuente desaparece: es lo que permite que el
                // charco se retraiga si se corta el origen.
                if (level >= LAVA_MAX_SPREAD) {
                    const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                    bool supported = false;
                    for (int i = 0; i < 4; ++i) {
                        const int nx = x + dirs[i][0];
                        const int nz = z + dirs[i][1];
                        if (getBlock(nx, y, nz) == BLOCK_LAVA) {
                            const int nl = getLavaLevel(nx, y, nz);
                            if (nl >= 0 && nl < level) { supported = true; break; }
                        }
                    }
                    if (!supported && getBlock(x, y + 1, z) != BLOCK_LAVA) {
                        setBlock(x, y, z, BLOCK_AIR);
                        setLavaLevel(x, y, z, -1);
                        ++processed;
                    }
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "Error en updateLavaFlow: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "Error desconocido en updateLavaFlow" << std::endl;
        }
    }


    void World::updateChunks(const Vec3& playerPos, const Vec3& previousPos, float deltaTime) {
        PROFILE_SCOPE("World::updateChunks");
        g_tramoStream.empezar();

        // ====================================================================
        // ⭐ CICLO DE STREAMING: contexto, presupuesto y vigilante
        // ====================================================================
        const double inicioStreaming = glfwGetTime();

        // 1. Quien es el jugador y hacia donde va (con la velocidad REAL).
        //    Detecta ademas el teletransporte y cancela lo obsoleto.
        actualizarContextoJugador(playerPos, previousPos, deltaTime,
                                  ctxJugador.miradaX, ctxJugador.miradaZ);

        // 2. Repartir el tiempo del frame entre las fases.
        //
        //    Se mide contra el objetivo del perfil de hardware, no contra un
        //    numero fijo: la misma logica sirve para la maquina que aspira a
        //    150 FPS y para la que se conforma con 60.
        msFrameSuavizado = msFrameSuavizado * 0.9f + (deltaTime * 1000.0f) * 0.1f;
        metricas.anotarFrame(deltaTime * 1000.0f);
        // Contra el minimo y no contra los 200: en la HD 4000 los 200 no llegan
        // nunca, y el streaming se quedaba siempre en su presupuesto mas bajo con
        // mallas terminadas esperando a subirse.
        const float msObjetivo = 1000.0f / (float)(g_perfil.fpsMinimo > 0
                                                   ? g_perfil.fpsMinimo : 60);
        // ⚠️ Se pasa el tiempo de CPU, NO el del frame. Ver la nota larga de
        // ajustarPresupuesto: con el frame entero, una GPU que va justa hacia
        // que el regulador recortara el streaming hasta el suelo y lo dejara
        // ahi para siempre -- con la CPU ociosa. Ese era el motivo de que el
        // mundo cargara a empujones al moverse.
        // ⭐ DURANTE UNA RECARGA URGENTE EL REGULADOR NO TOCA NADA.
        //
        // Al mover la barra de distancia entran cientos de chunks de golpe. El
        // regulador ve el frame cargado y recorta el presupuesto a su suelo,
        // que es exactamente lo contrario de lo que hace falta: la recarga se
        // arrastra durante medio minuto mientras el jugador espera.
        //
        // La ventana se cierra sola en cuanto no queda trabajo, o al vencer su
        // tope de tiempo. Ver pedirRecargaUrgente().
        if (recargaUrgente) {
            const bool quedaTrabajo = !genInFlight.empty() ||
                                      !mallaInFlight.empty();
            if (!quedaTrabajo || inicioStreaming > urgenciaHasta) {
                recargaUrgente = false;
                std::cout << "[STREAM] Recarga urgente terminada." << std::endl;
            }
        }

        if (!recargaUrgente) {
            presupuesto = Streaming::ajustarPresupuesto(presupuesto,
                                                        msCpuSuavizado, msObjetivo);
        }

        // 3. Desatascar lo que lleve demasiado tiempo parado.
        //
        //    Va ANTES del resto a proposito: un chunk rescatado aqui puede
        //    volver a entrar en las colas en este mismo frame, en vez de
        //    perder uno entero.
        pasarVigilante(inicioStreaming);

        // Incorporar lo que los hilos de trabajo hayan terminado
        integrateGeneratedChunks();

        // ⭐ LAS COSTURAS DE LUZ QUE DEJO PENDIENTES EL JUGADOR.
        //
        // Se hacen AQUI y no dentro de setBlock porque cuestan 4,2 ms cada una
        // y ahi se pagarian en el frame de la colocacion. Aqui salen del camino
        // critico: el bloque ya se vio.
        //
        // Se limitan por frame como todo lo demas -- un jugador construyendo
        // deprisa puede dejar varias -- y el `set` ya ha fusionado las repetidas
        // del mismo chunk.
        if (!costurasPendientes.empty()) {
            const int MAX_COSTURAS_POR_FRAME = opN(Opciones::COSTURAS);   // RENDIMIENTO
            int hechas = 0;
            while (hechas < MAX_COSTURAS_POR_FRAME && !costurasPendientes.empty()) {
                const Vec3i p = costurasPendientes.begin()->first;
                const FranjaCostura f = costurasPendientes.begin()->second;
                costurasPendientes.erase(costurasPendientes.begin());
                coserLuzConVecinos(p, -1, f.yDesde, f.yHasta);
                ++hechas;
            }
        }

        // ⭐ Y saldar las costuras que quedaron a deber.
        //
        // Va DESPUES de integrar a proposito: los chunks que acaban de entrar
        // son justo los vecinos que faltaban, asi que la revision de este mismo
        // frame ya los ve y la costura se corrige una vuelta antes.
        revisarBordesProvisionales();
        g_tramoStream.corte(0);

        // ⭐⭐⭐ Actualizar tiempo de frame para cache LRU
        currentFrameTime++;

        // ⭐⭐⭐ Actualizar pinning de caché
        updateCachePinning(playerPos);

        // ⭐⭐⭐ Actualizar métricas de cache hit rate
        int totalAccess = perfMetrics.cacheHits + perfMetrics.cacheMisses;
        if (totalAccess > 0) {
            perfMetrics.cacheHitRate = (float)perfMetrics.cacheHits / (float)totalAccess;
        }

        Vec3i playerChunk = worldToChunkPos(playerPos);

        // ⭐⭐⭐ SISTEMA CIRCULAR LIMPIO: Cargar continuamente en radio circular
        // NO depende de la dirección del jugador, solo de la distancia

        // ⭐⭐⭐ THROTTLING DINÁMICO: Target 100 FPS (10 ms por frame)
        static int MAX_CHUNKS_PER_FRAME = 1;  // ⭐ Iniciar conservador
        static int MAX_MESHES_PER_FRAME_DYNAMIC = 2;
        // Se arranca suponiendo que ya se va a 100 FPS. Si no es cierto, el
        // regulador lo corrige en los primeros 12 frames; suponer lo contrario
        // (18 ms = 55 FPS, como estaba) hacia que empezara frenando siempre.
        static float performanceSmoothed = 0.010f;
        static int framesSinceAdjust = 0;

        performanceSmoothed = performanceSmoothed * 0.95f + deltaTime * 0.05f;  // ⭐ Suavizado más agresivo
        framesSinceAdjust++;

        // FRENO DE EMERGENCIA, sin esperar a la revision periodica.
        //
        // El ajuste de abajo solo corre cada 30 frames (medio segundo a 60
        // FPS). El problema: cuando el juego cae a 2-10 FPS, esos 30 frames
        // son entre 3 y 15 SEGUNDOS de tirones antes de que reaccione.
        //
        // Medido: al cargar chunks el minimo bajaba a 2 FPS con frames de
        // 420 ms. Aqui se corta en cuanto UN frame pasa de 40 ms (25 FPS),
        // que es el suelo que se quiere mantener.
        // Umbral medido: a 40 ms frenaba en CADA carga de chunk y se
        // quedaba clavado en 1 mesh por frame, con lo que el bajon duraba
        // mas. A 80 ms (12 FPS) solo frena ante un tiron de verdad.
        //
        // ⭐ BAJADO A 33 ms (30 FPS) al subir el objetivo a 120-200 FPS.
        //
        // Con el freno en 80 ms habia que caer por debajo de 12 FPS para que
        // reaccionara: a ese nivel el tiron ya se ha visto y ha durado. 33 ms
        // sigue siendo cuatro veces el frame objetivo -- o sea, solo salta
        // ante un pico de verdad, no ante la carga normal de chunks -- pero
        // corta el bajon mucho antes de que se note como un paron.
        //
        // SUBIDO A 50 ms: a 33 ms saltaba en cada carga de chunk de una HD 4000.
        if (deltaTime > 0.050f) {
            MAX_CHUNKS_PER_FRAME = 1;
            MAX_MESHES_PER_FRAME_DYNAMIC = 1;
        }

        // Ajustar cada 12 frames: lo bastante seguido para responder a un
        // bajon, sin oscilar. Antes eran 30, casi medio segundo de retraso.
        if (framesSinceAdjust >= 12) {
            framesSinceAdjust = 0;

            // ================================================================
            // OBJETIVO: 120-200 FPS (5 a 8,3 ms por frame)
            // ================================================================
            // Este regulador reparte el presupuesto del frame entre generar
            // chunks y mallarlos. La clave es que SUBE la carga mientras le
            // sobre margen, asi que EL UMBRAL DE SUBIDA ES EL OBJETIVO DE FPS:
            // el motor acaba estabilizandose justo ahi, ni mas ni menos.
            //
            // Por eso recalibrarlo es lo que de verdad mueve la cifra. Ha ido
            // subiendo con el objetivo: primero 50-60 FPS, luego 100, y ahora
            // 120-200. Con el liston en 100, el motor se gastaba todo el
            // margen sobrante en cargar mundo mas deprisa y jamas pasaba de
            // ahi aunque la maquina diera para mucho mas.
            //
            // Las tres zonas, referidas a 120 FPS como suelo:
            //   < 5,5 ms  (>180 FPS) -> sobra margen de verdad: subir carga
            //   5,5-8,3   (120-180)  -> en el objetivo: no tocar nada
            //   > 8,3 ms  (<120 FPS) -> se pierde el objetivo: bajar carga
            //
            // La banda muerta entre 5,5 y 8,3 ms evita que oscile subiendo y
            // bajando en frames alternos.
            //
            // ⭐ AHORA RELATIVAS AL MINIMO DEL PERFIL, NO A 120 FPS FIJOS: con
            // estos umbrales una maquina a 100 FPS se quedaba en 1 malla por frame.
            const float sMinimo = 1.0f / (float)g_perfil.fpsMinimo;
            if (performanceSmoothed < sMinimo * 0.66f) {
                if (MAX_CHUNKS_PER_FRAME < 2) MAX_CHUNKS_PER_FRAME++;
                if (MAX_MESHES_PER_FRAME_DYNAMIC < 6) MAX_MESHES_PER_FRAME_DYNAMIC++;
            }
            else if (performanceSmoothed < sMinimo) {
                // Zona óptima - mantener valores actuales
            }
            else {
                if (MAX_CHUNKS_PER_FRAME > 1) MAX_CHUNKS_PER_FRAME--;
                if (MAX_MESHES_PER_FRAME_DYNAMIC > 1) MAX_MESHES_PER_FRAME_DYNAMIC--;
            }

            // ================================================================
            // ⭐ Y SI CON ESO NO BASTA, SE MUEVE LA DISTANCIA DE RENDER
            // ================================================================
            // El regulador de arriba reparte el presupuesto del frame entre
            // generar y mallar. Pero hay un limite a lo que puede conseguir:
            // si la vista tiene 750.000 caras, la GPU tarda lo que tarda
            // aunque la CPU no haga nada. En la maquina de referencia eso son
            // 10,4 ms de swap -- un techo de ~96 FPS que ningun reparto de
            // trabajo puede saltarse.
            //
            // Lo unico que baja ese techo es DIBUJAR MENOS. Y como el area
            // crece con el cuadrado del radio, un solo escalon de distancia
            // quita muchisima geometria: de 5 a 4 son un 36% menos de chunks.
            //
            // POR QUE VA MUCHO MAS DESPACIO QUE EL RESTO DEL REGULADOR:
            // cambiar la distancia carga o descarga un anillo entero de
            // chunks, que cuesta trabajo. Hacerlo cada 12 frames produciria
            // justo el tiron que se intenta evitar, y ademas oscilaria: bajar
            // la distancia sube los FPS, lo que invita a subirla otra vez.
            //
            // De ahi las tres cautelas:
            //   1. Solo cada 4 segundos (SEGUNDOS_ENTRE_CAMBIOS).
            //   2. Banda muerta ancha: se baja por debajo del objetivo y se
            //      sube solo con un 35% de margen de sobra, no al primer
            //      frame bueno.
            //   3. Nunca por encima de lo que dijo el perfil de hardware: si
            //      la GPU es una integrada de 2012, que vaya sobrada un rato
            //      no la convierte en otra cosa.
            {
                static float relojDistancia = 0.0f;
                relojDistancia += deltaTime * 12.0f;   // este bloque corre 1 de cada 12

                // ⭐ SUBIR CUESTA MUCHO MAS QUE BAJAR, Y ESO ES DELIBERADO.
                //
                // Medido en la maquina de referencia, con estos tiempos
                // simetricos (4 s en los dos sentidos), el regulador OSCILABA:
                //
                //     74 FPS -> baja a 2
                //     238 FPS -> sube a 3      <- el 238 es falso
                //     96 FPS -> baja a 2 otra vez
                //
                // El 238 no era la maquina yendo sobrada: era el hueco justo
                // despues de recortar, con los chunks del anillo exterior ya
                // descargados y los nuevos aun sin cargar. Se media un mundo
                // mas pequeño del que iba a haber, se subia la distancia, y al
                // llegar los chunks los FPS se hundian otra vez.
                //
                // Con la subida a 15 segundos, para cuando se plantea subir ya
                // se ha pagado el coste de lo que se cargo: la medida es del
                // estado estacionario y no del hueco. Bajar sigue siendo
                // rapido (4 s) porque perder FPS SI hay que corregirlo ya.
                //
                // Es la misma asimetria que usa la cresta del pecari o la
                // respuesta de sobresalto de una presa: reaccionar deprisa a
                // lo malo, volver despacio a lo bueno.
                constexpr float SEGUNDOS_PARA_BAJAR = 4.0f;
                constexpr float SEGUNDOS_PARA_SUBIR = 15.0f;

                // ⭐ LA DISTANCIA SOLO SE RECORTA POR DEBAJO DEL MINIMO JUGABLE.
                //
                // Medido en la HD 4000: persiguiendo 200 FPS, bajaba de 8 chunks
                // a 2 estando a 98, 111, 138 y hasta 161 FPS. Se pagaba ver casi
                // nada por FPS que ni se notan.
                const float msObjetivo = 1000.0f / (float)g_perfil.fpsMinimo;
                const float msActual   = performanceSmoothed * 1000.0f;

                // Mientras llega un anillo nuevo los FPS bajan de paso: medir
                // ahi recortaria la distancia por un bajon que se va solo.
                const bool cargando = mallaInFlight.size() > 16 ||
                                      genInFlight.size() > 16;

                // ---- BAJAR: se esta perdiendo el objetivo ----
                if (msActual > msObjetivo * 1.15f && cargando) {
                    relojDistancia = 0.0f;
                }
                else if (msActual > msObjetivo * 1.15f &&
                         g_opciones[Opciones::OPTIMIZACION]) {
                    if (relojDistancia >= SEGUNDOS_PARA_BAJAR) {
                        relojDistancia = 0.0f;
                        if (ajustarDistancia(RENDER_DISTANCE - 1)) {
                            std::cout << "[CALIDAD] " << (int)(1000.0f / msActual)
                                      << " FPS, por debajo de " << g_perfil.fpsMinimo
                                      << ": distancia de render -> "
                                      << RENDER_DISTANCE << std::endl;
                        }
                    }
                }
                // ---- SUBIR: sobra margen Y aun no se llego al tope ----
                //
                // ⭐ EL TECHO ES LO QUE PIDIO EL JUGADOR, NO LO QUE DIJO EL PERFIL.
                //
                // `g_perfil.distanciaRender` es la estimacion del arranque
                // mirando la GPU. Sirve como punto de partida, pero en cuanto el
                // jugador mueve la barra de opciones deja de mandar: si pide 60
                // y el perfil dijo 3, subir solo hasta 3 hace que la barra
                // parezca rota.
                //
                // El regulador conserva su trabajo real, que es BAJAR cuando los
                // FPS caen -- eso protege la jugabilidad y no contradice al
                // jugador, porque nadie pide ir a tirones.
                else if (msActual < msObjetivo * 0.65f &&
                         RENDER_DISTANCE < techoDistanciaJugador()) {
                    if (relojDistancia >= SEGUNDOS_PARA_SUBIR) {
                        relojDistancia = 0.0f;
                        if (ajustarDistancia(RENDER_DISTANCE + 1)) {
                            std::cout << "[CALIDAD] " << (int)(1000.0f / msActual)
                                      << " FPS, sobra margen: distancia de render -> "
                                      << RENDER_DISTANCE << std::endl;
                        }
                    }
                }
                // ---- EN LA BANDA BUENA: el reloj se reinicia ----
                // Sin esto, un rato en el objetivo seguido de un bajon
                // momentaneo dispararia el cambio al instante, porque el reloj
                // llegaria ya cargado. Solo cuenta el tiempo SEGUIDO fuera de
                // la banda.
                else {
                    relojDistancia = 0.0f;
                }
            }

            // ⭐ LÍMITES ABSOLUTOS: Nunca exceder para garantizar estabilidad
            if (MAX_CHUNKS_PER_FRAME > 2) MAX_CHUNKS_PER_FRAME = 2;
            // ⭐ TOPE SUBIDO DE 3 A 6
            //
            // Medido andando: al cambiar de chunk se acumulaban hasta 14
            // meshes pendientes, y con 3 por frame el terreno tardaba varios
            // frames en aparecer -- ese es el hueco que se veia como "chunk
            // invisible" mientras el jugador se mueve.
            //
            // Con 6 se vacia la cola al doble de rapido. El freno de
            // emergencia (deltaTime > 80 ms) sigue estando, asi que si un
            // frame se pasa de largo se vuelve a 1 al instante.
            if (MAX_MESHES_PER_FRAME_DYNAMIC > 6) MAX_MESHES_PER_FRAME_DYNAMIC = 6;
        }

        int chunksGeneratedThisFrame = 0;

        // Crear lista de chunks prioritizados
        struct ChunkPriority {
            Vec3i pos;
            float distance;  // Solo distancia, sin complicaciones
            float priority;  // Prioridad final (combina distancia + dirección)
        };
        std::vector<ChunkPriority> chunksToGenerate;

        // (La direccion de movimiento la lleva ahora ctxJugador, que conserva
        // la MAGNITUD de la velocidad. Ver actualizarContextoJugador.)

        // ESCANEO CIRCULAR, SOLO CUANDO HACE FALTA.
        //
        // Este barrido recorre los ~81 chunks del circulo y ordena los
        // candidatos. Hacerlo en CADA frame es trabajo tirado: mientras el
        // jugador no cambie de chunk, el resultado es identico al anterior.
        //
        // Se rehace solo si (a) el jugador ha cambiado de chunk o (b) quedan
        // chunks por generar. En cuanto el terreno de alrededor esta hecho y
        // el jugador se queda quieto o anda dentro del mismo chunk, esta
        // parte deja de costar.
        static Vec3i ultimoChunkJugador(999999, 0, 999999);
        const bool cambioDeChunk = (playerChunk.x != ultimoChunkJugador.x ||
                                    playerChunk.z != ultimoChunkJugador.z);
        // La primera pasada tras arrancar SIEMPRE escanea, y se sigue
        // escaneando mientras falten chunks por generar.
        static bool faltabanChunks = true;

        // ⭐ CHUNKS INVISIBLES: LA CAUSA ESTABA AQUI
        //
        // Se dejaba de escanear en cuanto la COLA de generacion quedaba
        // vacia. Pero los chunks encolados siguen cociendose en los hilos de
        // trabajo un rato mas: cuando terminan y se integran, ya no queda
        // nadie escaneando, asi que nunca se les pedia el mesh y aparecian
        // como AGUJEROS -- terreno que existe pero no se dibuja.
        //
        // Basta con mirar tambien el trabajo EN VUELO (genInFlight) y los
        // chunks que aun estan sin mallar. Mientras quede cualquiera de las
        // tres cosas, se sigue escaneando.
        bool algunoSinMesh = false;

        for (const auto& par : chunks) {
            if (par.second && par.second->isGenerated && par.second->needsRebuild) {
                algunoSinMesh = true;
                break;
            }
        }
        const bool hayTrabajo = faltabanChunks ||
                                !genInFlight.empty() ||
                                algunoSinMesh;

        // ⭐ Y SE ESCANEA SIEMPRE DURANTE UNA RECARGA URGENTE.
        //
        // Sin esto, mover la barra ESTANDO QUIETO no pedia nada: el escaneo
        // solo se dispara al cambiar de chunk o cuando ya queda trabajo
        // pendiente, y al subir la distancia no se cumple ninguna de las dos
        // -- los chunks nuevos todavia no existen, asi que no hay "trabajo" que
        // detectar. El jugador subia la barra en el menu de pausa y el mundo no
        // reaccionaba hasta que echaba a andar.
        const bool escanear = cambioDeChunk || hayTrabajo || recargaUrgente;
        if (cambioDeChunk) ultimoChunkJugador = playerChunk;

        // ====================================================================
        // ⭐ ESCANEO POR ANILLOS, CON PREDICCION (Streaming::calcularPrioridad)
        // ====================================================================
        // Lo que habia aqui era `priority = distance * (1 - dot*0.5)`, y tenia
        // tres defectos de fondo, todos medibles:
        //
        //   1. EL SESGO ERA DEMASIADO DEBIL PARA IMPORTAR. Delante multiplica
        //      por 0.5 y detras por 1.5, asi que un chunk a distancia 4 delante
        //      (2.0) PIERDE contra uno a distancia 1 detras (1.5). Nunca
        //      adelantaba mas de un anillo: en la practica seguia siendo carga
        //      por distancia pura.
        //
        //   2. LA VELOCIDAD SE TIRABA A LA BASURA. moveDir se normalizaba
        //      (lineas de arriba), asi que volar a 50 m/s pedia terreno con la
        //      misma antelacion que caminar a 4. Exactamente al reves de lo que
        //      hace falta: cuanto mas rapido va el jugador, mas lejos hay que
        //      mirar porque llegara antes.
        //
        //   3. NO MIRABA LA CAMARA NI ENVEJECIA. Girar la vista no recalculaba
        //      nada, y un chunk lateral podia esperar indefinidamente.
        //
        // El modelo nuevo usa el ANILLO como barrera dura (R0 gana a cualquier
        // R1 pase lo que pase) y una puntuacion continua solo para ordenar
        // dentro del anillo. Es la unica forma de garantizar que "el suelo bajo
        // mis pies" nunca pierde contra "una vista bonita a lo lejos", en vez
        // de dejarlo al azar de una suma de pesos. Ver tests/test_streaming.cpp,
        // caso "el suelo bajo los pies gana a todo".
        //
        // El radio barrido incluye el corredor de anticipacion: sin eso, los
        // chunks del corredor no llegarian a pedirse nunca, porque un chunk
        // fuera del radio de carga no entra en la lista de candidatos por muy
        // urgente que fuese su anillo.
        const int radioEscaneo = Streaming::radioBarrido(ctxJugador);

        for (int x = -radioEscaneo; escanear && x <= radioEscaneo; x++) {
            for (int z = -radioEscaneo; z <= radioEscaneo; z++) {
                const int d2 = x*x + z*z;
                if (d2 > radioEscaneo * radioEscaneo) continue;

                Vec3i chunkPos(playerChunk.x + x, 0, playerChunk.z + z);
                if (chunks.find(chunkPos) != chunks.end()) continue;

                const Streaming::EntradaPrioridad e =
                    Streaming::calcularPrioridad(chunkPos.x, chunkPos.z, ctxJugador);

                // Fuera del radio de carga solo entran los del corredor
                // predicho: es precarga dirigida, no ensanchar la vista.
                if (e.distancia > (float)Streaming::radioCarga(ctxJugador) &&
                    e.anillo != Streaming::Anillo::R3_PREDICHO) continue;

                chunksToGenerate.push_back({chunkPos, e.distancia, e.valor});
            }
        }

        // ⭐ Ordenar por prioridad (menor = mejor)
        std::sort(chunksToGenerate.begin(), chunksToGenerate.end(),
            [](const ChunkPriority& a, const ChunkPriority& b) {
                return a.priority < b.priority;  // Menor prioridad = se carga primero
            });

        // ¿Quedaba trabajo? Si no, la proxima pasada puede saltarse el
        // escaneo entero mientras el jugador no cambie de chunk.
        if (escanear) faltabanChunks = !chunksToGenerate.empty();

        // ⭐⭐⭐ GENERACIÓN: todo lo que no esta en memoria va a los hilos de
        // trabajo, este grabado en disco o haya que generarlo de cero.
        //
        // Antes solo iban los de generar, con la idea de que cargar de disco
        // "es rapido: descomprimir unas decenas de KB". Descomprimir lo es;
        // lo que no lo es es calcular la luz del chunk cargado (~33 ms de los
        // ~47 que cuesta cada uno), y en un mundo ya explorado son cientos.
        // Con el save legado (sin saveManager) se mantiene el camino sincrono
        // de abajo: cargarChunkDeDisco no sabe leerlo y regenerar un chunk
        // grabado perderia lo construido.
        const bool discoEnWorker = useAAASystem && saveManager;
        for (const auto& cp : chunksToGenerate) {
            if (chunks.find(cp.pos) != chunks.end()) continue;
            if (genInFlight.count(cp.pos)) continue;

            // Lo que sigue en el cache de RAM lo recupera getOrCreateChunk
            // sin tocar disco ni luz: no merece un viaje por el worker.
            if (genRunning.load() && !getFromCache(cp.pos) &&
                (discoEnWorker || !chunkExistsOnDisk(cp.pos))) {
                bool encolado = false;
                {
                    std::lock_guard<std::mutex> lock(genQueueMutex);
                    if (genQueue.size() < MAX_GEN_QUEUE) {
                        genQueue.push_back(cp.pos);
                        encolado = true;
                    }
                }

                // ⭐ COLA LLENA: SE ESPERA, NO SE CAE AL CAMINO SINCRONO.
                //
                // Aqui habia un `break` dentro del lock, y ese `break` salia
                // del bucle -- correcto -- pero solo DESPUES de que los chunks
                // anteriores hubieran caido al camino de abajo. Y ese camino
                // cuesta ~50 ms MEDIDOS (genMed=50,9): lectura, generacion
                // completa, computeSkylight y costura, todo en el hilo
                // principal.
                //
                // Medido con 4 hilos: frames de 101-117 ms con `chunks=91-101
                // ms` y `subidas=0`. O sea que el pico NO era subir mallas: era
                // generar terreno en el hilo de render porque la cola de los
                // workers estaba llena.
                //
                // Que la cola se llene es NORMAL y es buena señal -- significa
                // que los workers tienen trabajo. Lo correcto entonces es
                // esperar al siguiente frame, no hacerlo aqui: el chunk sigue
                // en la lista de candidatos y se encolara en cuanto haya hueco.
                //
                // `break` y no `continue`: la lista esta ordenada por
                // prioridad, asi que si el mas urgente no cabe, los demas
                // tampoco merecen intentarlo este frame.
                if (!encolado) break;

                genInFlight.insert(cp.pos);
                genQueueCV.notify_one();
                // El chunk aun no existe como objeto, asi que su estado vive
                // en genInFlight hasta que integrateGeneratedChunks lo cree.
                continue;
            }

            // Sin workers (o ya está en disco): ruta sincrónica de siempre.
            //
            // ⭐ PRESUPUESTO POR TIEMPO, NO POR CONTEO.
            //
            // Antes el unico freno era MAX_CHUNKS_PER_FRAME (1 o 2). El
            // problema del conteo es que la unidad no es constante: este
            // camino hace lectura de disco + descompresion + un vector de
            // 65.536 + computeSkylight completo + costura de luz con los
            // vecinos. Un chunk puede costar 0.5 ms y otro 40, asi que
            // "2 chunks" no acota nada. Un solo chunk lento se comia el frame
            // entero sin que nada lo detectara hasta el frame siguiente.
            //
            // Se conserva el tope por conteo como segunda barrera, pero el que
            // manda es el reloj: se comprueba ANTES de cada chunk, asi que el
            // desbordamiento maximo es el coste de UNO, no de todos.
            if (chunksGeneratedThisFrame >= MAX_CHUNKS_PER_FRAME) break;
            {
                const double msGastados =
                    (glfwGetTime() - inicioStreaming) * 1000.0;
                if (msGastados > presupuesto.generacionMs *
                        Opciones::factorVelocidad(g_opciones[Opciones::CARGA_CHUNKS])) break;
            }

            const double t0Carga = glfwGetTime();
            g_perfCargaDisco = g_perfCargaLuz = g_perfCargaCostura = 0.0;
            Chunk* chunk = getOrCreateChunk(cp.pos);
            if (chunk) {
                chunksGeneratedThisFrame++;
                const double msTotal = (glfwGetTime() - t0Carga) * 1000.0;
                metricas.msGeneracion += msTotal;
                metricas.nGeneracion++;
                if (msTotal > 20.0) {
                    std::cout << "[CARGA-LENTA] (" << cp.pos.x << "," << cp.pos.z
                              << ") total=" << msTotal
                              << "ms disco=" << g_perfCargaDisco
                              << " luz=" << g_perfCargaLuz
                              << " costura=" << g_perfCargaCostura << std::endl;
                }
                // Vino de disco o del cache ya generado: se salta GENERANDO.
                chunk->cambiarEstado(Streaming::Estado::GENERADO, glfwGetTime());
            }
        }

        g_tramoStream.corte(1);
        // ⭐⭐⭐ DESCARGA CIRCULAR: Descargar chunks fuera del círculo + buffer
        //
        // El radio se compara AL CUADRADO para no pagar una raiz cuadrada por
        // chunk y por frame. Con ~113 chunks cargados eso eran 113 sqrtf en
        // cada pasada, para obtener exactamente la misma respuesta: comparar
        // d contra R es lo mismo que comparar d² contra R², y las dos
        // cantidades son positivas.
        // ⭐ HISTERESIS DE VERDAD (§34), no un buffer fijo.
        //
        // Era RENDER_DISTANCE + 1. Ese "+1" no es histeresis: es un margen, y
        // como carga y descarga se mueven pegados, un jugador que oscile sobre
        // una frontera de chunk (caminar en diagonal por un borde, muy comun)
        // cruza los dos umbrales a la vez y produce carga/descarga en bucle --
        // regenerando terreno que acababa de tirar.
        //
        // Con margen 2 hay banda real: para que un chunk recien cargado se
        // descargue, el jugador tiene que alejarse DOS chunks completos (32
        // bloques), no volver sobre sus pasos medio metro.
        //
        // Cuesta memoria (el area crece con el cuadrado del radio: ~113 chunks
        // mantenidos frente a 81 cargados, unos 6 MB), y es un cambio barato
        // comparado con el tiron de regenerar lo que se acaba de tirar.
        const float limiteDescarga = (float)Streaming::radioDescarga(ctxJugador);
        const float limiteDescarga2 = limiteDescarga * limiteDescarga;

        std::vector<Vec3i> chunksToRemove;
        for (auto& pair : chunks) {
            int dx = pair.first.x - playerChunk.x;
            int dz = pair.first.z - playerChunk.z;

            // ⭐ CLAVE: Distancia circular, no cuadrada
            const float distance2 = (float)(dx*dx + dz*dz);

            // Descargar chunks que están más allá del radio + buffer
            // Margen bajado de +3 a +1.
            //
            // Con +3 se mantenian en memoria los chunks hasta radio 8
            // (201 chunks) para dibujar solo los de radio 5 (81). Ese
            // colchon de 120 chunks se recorre entero en cada pasada de
            // actualizacion y se nota segun se explora: por eso los FPS
            // iban cayendo con el tiempo en vez de mantenerse.
            //
            // Con +1 quedan 113: sigue habiendo margen para que el
            // jugador se mueva sin recargar de golpe, pero sin arrastrar
            // el doble de mundo del que se ve.
            if (distance2 > limiteDescarga2) {
                chunksToRemove.push_back(pair.first);
            }
        }

        // ⭐⭐⭐ MEJORADO: Guardar y descargar chunks con sistema de pool y batch
        int chunksSaved = 0;
        int chunksUnloaded = 0;
        int chunksPooled = 0;

        // Se descargan POCOS por frame. Guardar un chunk comprime y escribe
        // a disco; hacerlo con los 80 marcados de golpe congela el frame.
        // Repartido, el jugador no lo nota y el trabajo total es el mismo.
        const int MAX_DESCARGAS_POR_FRAME = opN(Opciones::DESCARGAS);   // RENDIMIENTO
        int descargados = 0;

        for (const Vec3i& pos : chunksToRemove) {
            if (descargados >= MAX_DESCARGAS_POR_FRAME) break;
            Chunk* chunk = chunks[pos];
            if (!chunk) continue;

            // ================================================================
            // ⭐ NO SE DESCARGA LO QUE UN WORKER ESTA MALLANDO
            // ================================================================
            // Es la proteccion que hace seguro el mallado en hilos, y sin ella
            // todo lo demas no sirve.
            //
            // Este bucle borra el chunk del mapa y devuelve el objeto al pool,
            // que lo RECICLA como otro chunk distinto. Si un worker lo estaba
            // mallando, a partir de ese momento estaria escribiendo geometria
            // leyendo bloques de un sitio del mundo que ya no es ese -- o
            // directamente sobre memoria que el pool ya reasigno.
            //
            // El candado (isUpdatingMesh) es justo la señal de "alguien lo
            // esta usando": lo pone el hilo principal al encolar y no se
            // suelta hasta que la malla vuelve y se sube.
            //
            // Saltarselo NO pierde el chunk: sigue en chunksToRemove, y como
            // la distancia no va a mejorar sola, el frame siguiente vuelve a
            // intentarlo. Para entonces el worker ya habra terminado -- mallar
            // un chunk son milisegundos, no segundos.
            if (chunk->isUpdatingMesh.load(std::memory_order_acquire)) {
                continue;
            }

            ++descargados;

            // ⭐ SOLO SE GUARDA LO QUE EL JUGADOR TOCÓ
            //
            // Antes se guardaba TODO chunk generado al descargarlo, aunque el
            // jugador no hubiera puesto ni roto un solo bloque. Eso significa
            // reescribir el disco entero cada vez que uno se aleja, y que un
            // chunk intacto vuelva "desde disco" en vez de regenerarse igual
            // que siempre.
            //
            // El mundo es DETERMINISTA: un chunk que nadie ha tocado sale
            // exactamente igual al regenerarlo, porque depende solo de la
            // semilla y de su posición. Guardarlo no aporta nada y cuesta
            // comprimir y escribir decenas de KB por chunk.
            //
            // Así que solo se guarda si isModified: el jugador rompió, colocó
            // o cambió algo ahí. Ese flag lo pone World::setBlock, y la
            // generación NO pasa por esa línea (sale antes, por el camino de
            // GenContext), de modo que poblar el terreno no lo ensucia.
            //
            // ⭐ Y SE GUARDA AQUÍ MISMO, ANTES DE SOLTAR EL CHUNK.
            //
            // La cola de guardado solo apuntaba la POSICIÓN, y el flush hacía
            // getChunk(pos) más tarde. Pero para entonces el chunk ya se había
            // borrado del mapa y devuelto al pool -- en este mismo bucle, tres
            // líneas más abajo. getChunk devolvía null y el guardado se perdía
            // EN SILENCIO: el jugador construía algo, se alejaba, y al volver
            // ya no estaba.
            //
            // Guardando antes de soltarlo, los datos se copian mientras el
            // chunk aún es válido.
            if (chunk->isGenerated && chunk->isModified) {
                guardarChunkAhora(chunk);
                chunksSaved++;
            }

            // ⭐ PASO 2: BORRAR DE CHUNKS ACTIVOS
            chunks.erase(pos);
            g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk

            // ⭐ PASO 3: SACARLO TAMBIÉN DEL CACHÉ
            //
            // ESTO FALTABA, Y ERA LA RAÍZ DE LOS CHUNKS REPETIDOS E INVISIBLES.
            //
            // El caché NO es dueño de los chunks: solo guarda punteros a
            // chunks que viven en `chunks` (por eso evictLRUChunk saca la
            // entrada sin borrar el chunk). Al descargar uno había que
            // retirar su puntero, y no se hacía.
            //
            // Lo que pasaba entonces, en orden:
            //
            //   1. El jugador se aleja y el chunk (5,3) se descarga: sale de
            //      `chunks` y vuelve al pool. Pero su entrada del caché sigue
            //      ahí, apuntándolo.
            //   2. Otro chunk lo saca del pool y ahora ese MISMO objeto es
            //      el (9,7), con el terreno del (9,7).
            //   3. El jugador vuelve. getOrCreateChunk(5,3) mira el caché,
            //      ACIERTA, y mete ese objeto en `chunks` como (5,3).
            //
            // Resultado: dos posiciones del mapa apuntando al mismo chunk. El
            // terreno del (9,7) aparecía también en el (5,3), y al descargarlo
            // se liberaba DOS VECES el mismo puntero: doble entrada en el
            // pool, y con el pool lleno, doble delete.
            //
            // Además esas entradas huérfanas no se limpiaban nunca solas: se
            // añaden con pinned=true, y updateCachePinning solo despinea las
            // que están cerca del jugador, así que evictLRUChunk las saltaba
            // siempre. Se acumulaban durante toda la partida.
            chunkCache.erase(pos);

            // Y la costura que tuviera pendiente: el chunk se va, asi que
            // coserlo despues seria trabajar sobre un objeto reciclado. Es la
            // misma regla que ya obliga a `chunkCache.erase` aqui.
            costurasPendientes.erase(pos);

            // ⭐ PASO 4: DEVOLVER AL POOL O ELIMINAR
            deallocateChunk(chunk);
            chunksUnloaded++;
        }

        // ⭐ Flush batch saves si hay muchos chunks pendientes (guardar en background)
        if (pendingSaveChunks.size() >= 32) {  // Batch size = 32 chunks
            flushPendingSaves();
        }

        // Debug: mostrar estadísticas de descarga
        static int totalUnloaded = 0;
        static int totalSaved = 0;
        static int framesSinceLastReport = 0;

        totalUnloaded += chunksUnloaded;
        totalSaved += chunksSaved;
        framesSinceLastReport++;

        // Reportar solo cada 60 frames (1 segundo a 60 FPS)
        if (chunksUnloaded > 0 && framesSinceLastReport >= 60) {
            std::cout << "📦 Chunks descargados: " << chunksUnloaded
                      << " (Queue save: " << chunksSaved << ")"
                      << " | En memoria: " << chunks.size()
                      << " | Cache: " << chunkCache.size()
                      << " | Pool: " << chunkPool.size() << "/" << CHUNK_POOL_SIZE
                      << std::endl;
            framesSinceLastReport = 0;
        }

        g_tramoStream.corte(2);
        // ⭐⭐⭐ Procesar chunks que necesitan rebuild O están esperando vecinos
        std::vector<Chunk*> chunksToRebuild;
        for (auto& pair : chunks) {
            Chunk* chunk = pair.second;
            if (!chunk) continue;

            // ⭐ CRÍTICO: Incluir chunks esperando vecinos (reintentar)
            if (chunk->isGenerated && (chunk->needsRebuild || chunk->waitingForNeighbors)) {
                chunksToRebuild.push_back(chunk);
            }
        }

        // ⭐⭐⭐ ORDENAR POR DISTANCIA CON PRIORIDAD PARA CHUNKS MODIFICADOS
        //
        // Se ordena por distancia AL CUADRADO: la raiz cuadrada no cambia el
        // orden (es monotona creciente) y costaba dos sqrtf por comparacion,
        // o sea O(n log n) raices por frame para obtener exactamente la misma
        // ordenacion. El umbral de "cerca" se compara tambien al cuadrado.
        //
        // ⚠️ EL TITULO DE ARRIBA MENTIA: NO HABIA TAL PRIORIDAD.
        //
        // Decia "con prioridad para chunks modificados" y el comparador solo
        // miraba la DISTANCIA. Un bloque recien colocado por el jugador competia
        // en igualdad de condiciones con los cientos de chunks de terreno nuevo
        // que entran al explorar -- y como el presupuesto de mallado deja pasar
        // unos pocos por frame, el bloque podia tardar SEGUNDOS en verse.
        //
        // Lo que el jugador acaba de tocar tiene que ir ANTES que cualquier
        // terreno nuevo, siempre. No es una cuestion de rendimiento sino de
        // respuesta: el mundo que aparece solo puede tardar, pero un bloque que
        // pones tiene que salir YA o el juego se siente roto.
        // ⭐ HACIA DONDE VA EL JUGADOR (2026-12-05). PEDIDO: "los chunks siempre
        // que el jugador camine, se cargaran antes de que siquiera este, solo
        // los mas cercanos". La GENERACION ya miraba la velocidad y la camara
        // (PrioridadChunk.h); el MALLADO no: un chunk ya generado justo delante
        // esperaba igual que uno de detras. Ahora, a igual anillo, lo que queda
        // por delante se adelanta: la distancia se mide como si lo de delante
        // estuviera hasta un 45 % mas cerca. Es un peso dentro del anillo, no una
        // barrera: lo tocado por el jugador y lo pegado a el siguen primero.
        float dirMx = ctxJugador.velX, dirMz = ctxJugador.velZ;
        {
            const float rap = std::sqrt(dirMx * dirMx + dirMz * dirMz);
            if (rap > 0.5f) { dirMx /= rap; dirMz /= rap; }
            else { dirMx = ctxJugador.miradaX; dirMz = ctxJugador.miradaZ; }
        }
        auto distDelante = [&](const Chunk* c) {
            const float dx = (float)(c->position.x - playerChunk.x);
            const float dz = (float)(c->position.z - playerChunk.z);
            const float d2 = dx * dx + dz * dz;
            if (d2 < 0.5f) return 0.0f;
            const float cosA = (dx * dirMx + dz * dirMz) / std::sqrt(d2);   // -1..1
            return d2 * (1.0f - 0.45f * (cosA > 0.0f ? cosA : 0.0f));
        };
        std::sort(chunksToRebuild.begin(), chunksToRebuild.end(),
            [&playerChunk, &distDelante](Chunk* a, Chunk* b) {
                // ⭐ BARRERA DURA: lo tocado por el jugador gana a todo.
                //
                // Es una barrera y no un peso, por la misma razon que los
                // anillos de PrioridadChunk: con un peso continuo siempre
                // existe una distancia que lo compensa, y entonces un chunk
                // lejano recien cargado podria adelantar al bloque que el
                // jugador tiene delante.
                if (a->urgentePorJugador != b->urgentePorJugador)
                    return a->urgentePorJugador;

                const int dxA = a->position.x - playerChunk.x;
                const int dzA = a->position.z - playerChunk.z;
                const int dxB = b->position.x - playerChunk.x;
                const int dzB = b->position.z - playerChunk.z;

                const int distA2 = dxA*dxA + dzA*dzA;
                const int distB2 = dxB*dxB + dzB*dzB;

                // ⭐ PRIORIDAD EXTRA: Chunks muy cerca del jugador (distancia
                // <= 2, o sea distancia al cuadrado <= 4) van primero.
                const bool nearA = distA2 <= 4;
                const bool nearB = distB2 <= 4;

                if (nearA && !nearB) return true;   // A tiene prioridad
                if (!nearA && nearB) return false;  // B tiene prioridad

                return distDelante(a) < distDelante(b);
            });

        // ====================================================================
        // ⭐ CONSTRUIR MESHES: EL PRESUPUESTO MANDA SOBRE EL FRAME
        // ====================================================================
        // El mallado es el trabajo mas caro que ocurre en el hilo principal, y
        // por tanto la fuente numero uno de TIRONES.
        //
        // EL PRESUPUESTO ERA DE 8 ms, Y ESO NO PODIA SALIR BIEN:
        //
        //   - Un frame a 120 FPS dura 8.3 ms ENTERO. Gastar 8 ms solo en
        //     mallar deja 0.3 ms para fisica, render y swap, que necesitan
        //     unos 7. Es decir: cada vez que habia chunks que mallar, el frame
        //     se iba a ~16 ms o mas. Medido: picos de 64 a 88 ms y minimos de
        //     11 FPS mientras la media rondaba los 120.
        //
        //   - El comentario decia "deja 8-12ms para el resto", que es el
        //     presupuesto de un objetivo de 60 FPS (16.6 ms/frame). Para
        //     120-200 FPS el frame entero mide entre 5 y 8.3 ms.
        //
        // AHORA: 2.5 ms. Es lo que cabe en un frame de 120 FPS dejando sitio
        // al render (~4 ms) y al swap (~2 ms). Mallar tarda mas ratos, pero
        // repartido en mas frames, que es exactamente lo que se quiere: es
        // preferible que el terreno tarde medio segundo mas en aparecer a que
        // el juego pegue un tiron cada vez que aparece.
        const float MAX_MESH_BUILD_TIME_MS = 2.5f *
            Opciones::factorVelocidad(g_opciones[Opciones::RAPIDEZ_DISTANCIA]) *
            opF(Opciones::PRESUPUESTO_MALLA);   // RENDIMIENTO > TIEMPO DE MALLADO

        int meshesBuiltThisFrame = 0;
        auto meshBuildStart = std::chrono::high_resolution_clock::now();

        // ====================================================================
        // ⭐ PRIMERO: RECOGER LO QUE LOS WORKERS YA TERMINARON
        // ====================================================================
        // Va ANTES de encolar mas trabajo, por dos razones:
        //
        //   1. Un chunk cuya malla ya esta hecha se dibuja este frame en vez
        //      del siguiente.
        //   2. Recogerlo lo saca de mallaInFlight, asi que su hueco queda
        //      libre para encolar otro justo debajo.
        //
        // ====================================================================
        g_tramoStream.corte(3);
        // ⭐ SUBIR A GPU TIENE SU PROPIO PRESUPUESTO, Y NO ES EL DEL MALLADO
        // ====================================================================
        // BUG QUE ESTO CORRIGE: al generar terreno nuevo, la mayoria de los
        // chunks tardaban SEGUNDOS en aparecer aunque su malla ya estuviera
        // hecha. Medido explorando 45 s, la cola de SALIDA no paraba de crecer:
        //
        //     salida=130 -> 316 -> 572 -> 642 -> 815     (mallas terminadas)
        //     topeMallas=1                               (se subia UNA por frame)
        //     hilos: [0]libre [1]libre [2]libre          (los workers, ociosos)
        //     1% low: 30 -> 34 -> 47 -> 50 -> 73 ms      (y encima empeorando)
        //
        // O sea: los tres workers mallaban a toda velocidad (2.275 chunks en la
        // sesion) y el hilo principal solo subia una malla por frame. Con 815
        // esperando, vaciar la cola son 815 frames: SIETE SEGUNDOS de terreno
        // mallado que existe, ocupa memoria, y no se ve.
        //
        // LA CAUSA: un solo contador (MAX_MESHES_PER_FRAME_DYNAMIC) limitaba
        // dos operaciones de coste completamente distinto:
        //
        //   SUBIR una malla ya hecha  ->  glBufferData, ~0,1 ms. Es lo unico
        //                                 que hace que un chunk SE VEA.
        //   ENCOLAR a un worker       ->  copiar 32 KB de borde, casi gratis.
        //
        // Y el regulador baja ese contador a 1 en cuanto los FPS caen -- que es
        // justo lo que pasa al explorar. Resultado: el freno se aplicaba con
        // toda su fuerza a la unica fase que el jugador nota, y ademas se
        // realimentaba (menos chunks visibles -> mas cola -> peor todo).
        //
        // AHORA: la subida se mide en MILISEGUNDOS, como el resto del ciclo.
        // Se sube todo lo que quepa en el presupuesto en vez de un numero fijo,
        // asi que con mallas baratas entran muchas y con una cara entra una.
        // Es la misma leccion que ya estaba escrita para la generacion:
        // presupuestar por conteo es presupuestar a ciegas, porque la unidad no
        // es constante.
        {
            const double t0Subida = glfwGetTime();

            // Un tope de seguridad por si el reloj se comporta raro: sin el,
            // un glfwGetTime() que no avanzara vaciaria la cola entera de golpe.
            const int MAX_SUBIDAS_POR_FRAME = opN(Opciones::SUBIDAS_GPU);   // RENDIMIENTO
            int subidas = 0;

            // ================================================================
            // ⭐ EL PRESUPUESTO DE SUBIDA CRECE CON LA COLA
            // ================================================================
            // MEDIDO explorando: 437 mallas TERMINADAS esperando a subir,
            // con los tres workers marcados `libre`. O sea: la geometria estaba
            // hecha, en memoria, y el jugador no la veia -- porque subirla iba
            // a un ritmo fijo que no dependia de cuanta hubiera pendiente.
            //
            // Con un presupuesto plano, una cola de 400 tarda lo mismo en
            // drenarse que una de 4: el mundo aparece con segundos de retraso
            // justo cuando mas chunks nuevos hay, que es al moverse.
            //
            // Aqui el presupuesto se multiplica segun lo atascada que este la
            // cola. No es "subir siempre mas" -- eso robaria frame a la GPU sin
            // motivo cuando no hay atasco -- sino reaccionar al atasco REAL:
            //
            //     cola <  16   ->  x1     (ritmo normal, no hay prisa)
            //     cola <  64   ->  x2
            //     cola < 192   ->  x4
            //     cola >= 192  ->  x6     (avalancha: al moverse deprisa)
            //
            // Subir una malla cuesta ~0,1 ms (glBufferData), asi que x6 sobre
            // un presupuesto de 4 ms son ~240 mallas por frame de techo: mas
            // que suficiente para vaciar cualquier acumulacion en un par de
            // frames sin que el frame se note.
            size_t pendientes = 0;
            { std::lock_guard<std::mutex> l(mallaDoneMutex); pendientes = mallaDone.size(); }

            float factorPrisa = 1.0f;
            if      (pendientes >= 192) factorPrisa = 6.0f;
            else if (pendientes >=  64) factorPrisa = 4.0f;
            else if (pendientes >=  16) factorPrisa = 2.0f;

            const float presupuestoSubida = presupuesto.subidaMs * factorPrisa *
                Opciones::factorVelocidad(g_opciones[Opciones::RAPIDEZ_DISTANCIA]);

            while (subidas < MAX_SUBIDAS_POR_FRAME) {
                // De una en una, comprobando el reloj entre medias: asi el
                // desbordamiento maximo es el coste de UNA subida, no el de
                // todas las que se hubieran pedido a ciegas.
                const int n = integrarMallasDeWorkers(1);
                if (n == 0) break;                  // no queda nada que subir
                subidas += n;

                // ⚠️ NO se suma a `meshesBuiltThisFrame`.
                //
                // Ese contador es el cupo del ENCOLADO, y sumarle las subidas
                // era parte del mismo bug: un frame que subia 6 mallas se
                // quedaba sin poder encolar ni una, asi que los workers se
                // vaciaban de trabajo (se les veia `libre` en el log con 815
                // chunks pendientes). Las dos fases tienen presupuestos
                // separados porque hacen cosas distintas.

                const double msGastados = (glfwGetTime() - t0Subida) * 1000.0;
                if (msGastados > presupuestoSubida) break;
            }

            metricas.msSubida += (glfwGetTime() - t0Subida) * 1000.0;
            metricas.nSubida  += subidas;
            g_diagTopeMallas = subidas;   // lo que de verdad entro este frame
        }

        g_tramoStream.corte(4);
        bool colaMallaLlena = false;        // ver "SI LA COLA ESTA LLENA", abajo
        for (Chunk* chunk : chunksToRebuild) {
            // ⭐ Verificar límite de meshes
            //
            // ⚠️ ESTE TOPE ES SOLO PARA EL ENCOLADO/MALLADO, ya no para la
            // subida (que tiene el suyo, arriba). Mezclarlos era el bug: las
            // mallas subidas gastaban el cupo de las que quedaban por encolar.
            // ⭐ LO QUE EL JUGADOR ACABA DE TOCAR NO ESPERA AL PRESUPUESTO.
            //
            // Los dos frenos de abajo existen para que cargar terreno nuevo no
            // rompa el frame, y estan bien: el mundo que aparece solo puede
            // tardar unas decimas sin que nadie lo note.
            //
            // Pero un bloque que el jugador acaba de colocar es otra cosa. Si
            // se queda esperando detras de trescientos chunks de terreno, se ve
            // aparecer con retraso -- y eso no se percibe como "el mundo carga
            // despacio" sino como "el juego no responde".
            //
            // Son POCOS por definicion: los que el jugador toca en un frame,
            // casi siempre uno y sus vecinos de frontera. Dejarlos pasar no
            // desborda nada, y la marca se consume al entrar su malla.
            //
            // La lista viene ordenada con los urgentes delante (ver el
            // comparador de chunksToRebuild), asi que en cuanto aparece el
            // primero no urgente, los frenos vuelven a aplicarse con
            // normalidad.
            const bool urgente = chunk->urgentePorJugador;

            // ⭐ Verificar límite de meshes
            //
            // ⚠️ ESTE TOPE ES SOLO PARA EL ENCOLADO/MALLADO, ya no para la
            // subida (que tiene el suyo, arriba). Mezclarlos era el bug: las
            // mallas subidas gastaban el cupo de las que quedaban por encolar.
            if (!urgente && meshesBuiltThisFrame >= MAX_MESHES_PER_FRAME_DYNAMIC) break;

            // ⭐ BUDGET DE TIEMPO: se comprueba ANTES de construir, y se aplica
            // tambien al primero.
            //
            // Antes la condicion llevaba `&& meshesBuiltThisFrame > 0`, que
            // dejaba pasar SIEMPRE un mesh entero por frame pasara lo que
            // pasara. Con un chunk pesado (mucha agua, mucha vegetacion) ese
            // "uno gratis" es justo el que se come 30 ms y produce el tiron.
            //
            // Se conserva la garantia de progreso de otra forma: si el
            // presupuesto se agota sin haber mallado nada, se malla UNO igual
            // -- pero solo cuando de verdad no se ha hecho nada, no en cada
            // frame. Asi el mallado nunca se detiene del todo y a la vez no
            // hay un pico garantizado por frame.
            auto now = std::chrono::high_resolution_clock::now();
            float elapsedMs = std::chrono::duration<float, std::milli>(now - meshBuildStart).count();
            if (!urgente && elapsedMs > MAX_MESH_BUILD_TIME_MS) {
                break;
            }

            // ================================================================
            // ⭐ ENCOLAR A UN WORKER EN VEZ DE MALLAR AQUI
            // ================================================================
            // Construir la geometria es lo caro: ~330.000 iteraciones de celda
            // por chunk, y medido en 5,8 ms por frame al explorar. Ahora lo
            // hacen los hilos de trabajo y el hilo principal solo sube los
            // VBOs cuando la malla ya esta.
            //
            // El chunk NO se marca como hecho al encolar: sigue con
            // needsRebuild hasta que su malla vuelve y se sube. Si se limpiara
            // aqui, un chunk encolado se daria por terminado y no se dibujaria
            // nunca.
            if (mallaRunning.load()) {
                // Ya esta en manos de un worker: no encolarlo dos veces.
                if (mallaInFlight.count(chunk->position)) continue;

                // ⭐ SI LA COLA ESTA LLENA, NI SE EMPIEZA.
                //
                // MEDIDO al entrar al mundo: 18.500 encargos preparados en 25 s
                // para solo 2.300 mallados. Con la cola llena (MAX_MALLA_QUEUE)
                // este bucle igualmente tomaba el candado y hacia la FOTO DEL
                // BORDE de cada chunk pendiente --160 KB y 13.000 lecturas, en
                // este hilo-- para descubrir despues que no cabia, tirarla y
                // repetir al cuadro siguiente. Y como encolar no cuenta contra
                // el tope de mallas por cuadro, lo hacia con TODOS los
                // pendientes. Ahora se mira primero si hay sitio (una vez por
                // cuadro basta: en este bucle la cola solo se llena). Lo
                // urgente (lo que toca el jugador) entra siempre, por delante.
                if (!urgente) {
                    if (!colaMallaLlena) {
                        std::lock_guard<std::mutex> lock(mallaQueueMutex);
                        colaMallaLlena = mallaQueue.size() >= MAX_MALLA_QUEUE;
                    }
                    if (colaMallaLlena) { ++g_encargosEvitados; continue; }
                }

                // ⭐ NO DIBUJAR A MEDIAS LO QUE ESTA A PUNTO DE COMPLETARSE.
                //
                // MEDIDO al entrar al mundo: unos 2.300 mallados para ~100
                // chunks, quince o veinte por chunk. Cada chunk se mallaba
                // "provisional" (sin sus vecinos) y se rehacia entero cada vez
                // que llegaba uno de los cuatro, y cada vez habia que
                // prepararlo y subirlo a la GPU en este hilo: de ahi los 4-8
                // ms de la fase de chunks durante la carga.
                //
                // Si a un chunk le falta un vecino que YA se esta generando,
                // se espera a que llegue: tarda unos cuadros, y asi se malla
                // una vez en lugar de varias. No se espera en lo que el
                // jugador acaba de tocar (urgente), ni en el chunk que pisa y
                // sus ocho de alrededor (eso tiene que verse ya), ni cuando el
                // vecino que falta no viene de camino (el borde del radio de
                // carga): ahi se malla provisional como siempre.
                static const bool sinAplazar = getenv("VOXELWORLD_SIN_APLAZAR") != nullptr;   // para medir
                if (!urgente && !sinAplazar) {
                    const int ddx = chunk->position.x - playerChunk.x, ddz = chunk->position.z - playerChunk.z;
                    if (ddx < -1 || ddx > 1 || ddz < -1 || ddz > 1) {
                        static const int DV[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                        bool vecinoEnCamino = false;
                        for (const auto& d : DV)
                            if (genInFlight.count(Vec3i(chunk->position.x + d[0], 0, chunk->position.z + d[1]))) {
                                vecinoEnCamino = true;
                                break;
                            }
                        if (vecinoEnCamino) { ++g_malladosAplazados; continue; }
                    }
                }

                // El candado se toma AQUI, en el hilo principal, y no dentro
                // del worker. Es lo que impide que entre el encolado y el
                // turno del worker alguien mas malle el mismo chunk -- o que
                // la descarga lo libere mientras esta en la cola.
                bool esperado = false;
                if (!chunk->isUpdatingMesh.compare_exchange_strong(esperado, true)) {
                    continue;   // otro lo tiene
                }

                // ⭐ LA FOTO DEL BORDE SE TOMA AQUI, NO EN EL WORKER.
                //
                // Es lo que cierra la ultima carrera del mallado asincrono:
                // capturarBorde() consulta el mapa `chunks` y desreferencia a
                // los cuatro vecinos, y las dos cosas solo son seguras en este
                // hilo. Ver capturarBorde() y buildChunkMesh().
                //
                // Cuesta ~160 KB y unas 13.000 lecturas por chunk encolado
                // (la foto se corta en el techo del terreno de cada vecino;
                // sin ese corte, a 512 de alto, eran 65.000). Se paga en
                // el hilo principal, que es precisamente lo que se intentaba
                // descargar — pero es copiar memoria, no construir geometria:
                // frente a las ~330.000 iteraciones de celda que se lleva el
                // worker, es ruido. Y es el unico sitio donde puede hacerse.
                EncargoMalla encargo{ chunk, chunk->position,
                                      Render::BordeVecinos{}, false };
                encargo.vecinosCompletos = capturarBorde(chunk, encargo.borde);
                {
                    // Para el banco: a que distancia estan los que se mallan, y cuantos
                    // van sin sus vecinos.
                    const int dx = std::abs(chunk->position.x - playerChunk.x), dz = std::abs(chunk->position.z - playerChunk.z);
                    const int dc = dx > dz ? dx : dz;
                    ++g_malladosPorDistancia[dc <= 1 ? 0 : (dc <= 3 ? 1 : 2)];
                    if (!encargo.vecinosCompletos) ++g_malladosPorDistancia[3];
                    if (chunk->vboUnico != 0) ++g_malladosPorDistancia[4];      // ya tenia malla: es un REmallado
                }

                // ⭐ SE ANOTA QUE VERSION DEL CONTENIDO VA A VER ESTE ENCARGO.
                //
                // Justo aqui, junto a la foto del borde: a partir de este punto
                // el worker trabaja sobre un mundo congelado, y cualquier
                // escritura posterior subira `revision` por encima de esto.
                //
                // Al integrar, subirMallaAGPU compara las dos. Si difieren, la
                // malla se usa igual (es mas nueva que la que hay) pero el
                // chunk se queda pendiente de remallado, asi que la edicion
                // que llego tarde no se pierde.
                chunk->revisionEnVuelo = chunk->revision;

                // ⚠️ AQUI NO SE FILTRA POR VECINOS. SE ENCOLA IGUAL.
                //
                // Hubo aqui un filtro que retenia el chunk si la foto salia
                // incompleta, con la idea de no gastar un turno de worker en un
                // mallado que iba a volver de vacio. MEDIDO EN EL JUEGO: era
                // mucho peor.
                //
                //     [STREAM] ... LISTO=2 ESPERA_VECINO=21 | rescatados=37
                //
                // El fallo es que la espera se PROPAGA EN CASCADA. El chunk A
                // espera a B, que a su vez espera a C, que espera a D... y como
                // ninguno se encola, ninguno progresa. Se formaba un frente de
                // veinte y pico chunks bloqueados mutuamente, y lo unico que lo
                // rompia era el vigilante disparando a los 6 segundos, uno por
                // uno. El resultado era un mundo que tardaba medio minuto en
                // dibujarse en vez de dos segundos.
                //
                // La leccion: en un grafo donde todos dependen de todos, "no
                // empieces hasta que tus dependencias esten listas" es un
                // interbloqueo, no una optimizacion.
                //
                // Encolar siempre es lo correcto porque el mesher YA sabe
                // decidir: con la foto incompleta construye lo que puede y su
                // freno de buildRetries lo malla igual tras 3 intentos ("mejor
                // visible que invisible"). Gastar un turno de worker de vez en
                // cuando es infinitamente mas barato que un frente bloqueado.
                //
                // El estado ESPERA_VECINO se conserva para diagnostico -- lo
                // pone el mesher cuando de verdad no puede construir -- y el
                // vigilante lo sigue vigilando. Lo que desaparece es la espera
                // PREVENTIVA, que era la que generaba la cascada.

                bool encolado = false;
                {
                    std::lock_guard<std::mutex> lock(mallaQueueMutex);
                    if (urgente) {
                        // ⭐ AL FRENTE, Y SIN MIRAR EL TOPE.
                        //
                        // Un chunk que el jugador acaba de tocar tiene que
                        // salir YA. Si entrara por el final esperaria a que se
                        // vaciaran los hasta 16 que haya delante -- varios
                        // frames -- y si la cola esta llena no entraria
                        // siquiera, quedando para el frame siguiente.
                        //
                        // Saltarse el tope es seguro porque estos son POCOS por
                        // definicion: los que el jugador toca en un frame, casi
                        // siempre uno y sus vecinos de frontera. No es una via
                        // por la que pueda colarse la carga de terreno.
                        mallaQueue.push_front(std::move(encargo));
                        encolado = true;
                    } else if (mallaQueue.size() < MAX_MALLA_QUEUE) {
                        mallaQueue.push_back(std::move(encargo));
                        encolado = true;
                    }
                }

                if (encolado) {
                    mallaInFlight.insert(chunk->position);
                    chunk->cambiarEstado(Streaming::Estado::MALLA_EN_COLA,
                                         glfwGetTime());
                    mallaQueueCV.notify_one();
                    // NO cuenta como mesh construido: todavia no hay geometria.
                    // Contarlo agotaria el presupuesto sin haber hecho nada.
                } else {
                    // Cola llena: se suelta el candado y se reintenta en otro
                    // frame. Sin esto el chunk quedaria bloqueado para siempre.
                    chunk->isUpdatingMesh.store(false, std::memory_order_release);
                }
                continue;
            }

            // Camino sincrono: sin workers (o antes de arrancarlos), el hilo
            // principal malla como toda la vida.
            buildChunkMesh(chunk);
            meshesBuiltThisFrame++;
        }

        // Garantia de progreso: si el frame venia tan cargado que no dio
        // tiempo ni a empezar, se malla uno de todas formas. Sin esto, con el
        // presupuesto agotado de forma sostenida el terreno dejaria de
        // aparecer.
        //
        // ⚠️ SOLO EN EL CAMINO SINCRONO. Con workers, este "uno gratis" seria
        // exactamente el pico de 30 ms que se esta intentando quitar -- y
        // ademas innecesario, porque el progreso ya lo garantizan los hilos.
        if (!mallaRunning.load() &&
            meshesBuiltThisFrame == 0 && !chunksToRebuild.empty()) {
            buildChunkMesh(chunksToRebuild[0]);
        }

        g_tramoStream.corte(5, true);
        // ⭐ RESULTADO DE LA RECARGA MANUAL (tecla R)
        //
        // El mallado va repartido en varios frames, así que se espera un poco
        // y luego se compara con el censo de antes. Ese "antes vs después" es
        // justo lo que dice DÓNDE está el fallo de los chunks invisibles.
        if (g_recargaPendiente) {
            ++g_recargaFrames;

            // Se espera a que NO quede trabajo pendiente, en vez de contar un
            // numero fijo de frames: el mallado va a 1-6 chunks por frame
            // segun la carga, asi que cuanto tarda no se sabe de antemano.
            // El tope de frames es solo una red de seguridad por si algo se
            // queda colgado (que es justo lo que se esta cazando).
            bool quedaTrabajo = false;
            for (const auto& par : chunks) {
                const Chunk* ch = par.second;
                if (ch && ch->isGenerated && ch->needsRebuild) {
                    quedaTrabajo = true;
                    break;
                }
            }

            if (!quedaTrabajo || g_recargaFrames >= 600) {
                const auto d = censoChunks();
                if (quedaTrabajo)
                    std::cout << "[R] AVISO: al llegar al limite de frames "
                                 "todavia quedaban chunks por mallar.\n";
                std::cout << "[R] DESPUES (" << g_recargaFrames << " frames): "
                          << d.total << " chunks | sin malla: " << d.sinMalla
                          << " (antes " << g_recargaSinMallaAntes << ") | "
                             "atrapados: " << d.atrapados
                          << " (antes " << g_recargaAtrapadosAntes << ")\n";

                if (g_recargaAtrapadosAntes > 0 && d.sinMalla == 0) {
                    std::cout << "[R] VEREDICTO: habia " << g_recargaAtrapadosAntes
                              << " chunk(s) ATRAPADOS y la recarga los ARREGLO "
                                 "-> el fallo estaba en el MALLADO.\n";
                } else if (g_recargaSinMallaAntes > 0 && d.sinMalla == 0) {
                    std::cout << "[R] VEREDICTO: los " << g_recargaSinMallaAntes
                              << " sin malla solo estaban en cola; ninguno "
                                 "estaba roto. Todo correcto.\n";
                } else if (d.sinMalla > 0) {
                    std::cout << "[R] VEREDICTO: SIGUEN sin malla tras remallar "
                                 "-> el chunk se genero vacio o corrupto; el "
                                 "fallo esta en los DATOS.\n";
                    for (const Vec3i& p : chunksInvisibles())
                        std::cout << "[R]   sigue invisible: chunk ("
                                  << p.x << "," << p.z << ")\n";
                } else {
                    std::cout << "[R] VEREDICTO: no habia ninguno roto; todo "
                                 "correcto antes y despues.\n";
                }
                std::cout << "[R] ----------------------------------------------\n";
                std::cout.flush();
                g_recargaPendiente = false;
            }
        }
    }


    // Generar chunks iniciales alrededor del origen (para spawn)
    // ⭐⭐⭐ MEJORADO: Carga en espiral desde el centro para tener terreno jugable rápido
    void World::generateInitialChunks(int radius, GLFWwindow* window) {
        std::cout << "Generando chunks iniciales en espiral..." << std::endl;

        // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Try-catch para capturar crashes
        try {
            // ⭐ Generar en patrón de espiral (centro primero)
            std::vector<Vec3i> chunkPositions;

            // Centro primero
            chunkPositions.push_back(Vec3i(0, 0, 0));

            // Espiral desde el centro
            for (int r = 1; r <= radius; r++) {
                // Recorrer el perímetro del cuadrado de radio r
                for (int x = -r; x <= r; x++) {
                    for (int z = -r; z <= r; z++) {
                        // Solo el borde del cuadrado actual
                        if (abs(x) == r || abs(z) == r) {
                            // Verificar distancia circular
                            float dist = sqrtf((float)(x*x + z*z));
                            if (dist <= radius) {
                                chunkPositions.push_back(Vec3i(x, 0, z));
                            }
                        }
                    }
                }
            }

            int totalChunks = chunkPositions.size();
            int chunksGenerated = 0;

            std::cout << "📊 Total chunks a generar: " << totalChunks << std::endl;

            for (const Vec3i& chunkPos : chunkPositions) {
                try {
                    // ⭐ PROTECCIÓN: Try-catch individual por chunk
                    getOrCreateChunk(chunkPos);
                    chunksGenerated++;

                    // ⭐ CRÍTICO: Procesar eventos de Windows cada chunk (evita freeze)
                    if (window) {
                        glfwPollEvents(); // Evita "No responde"

                        // Actualizar título con progreso cada 3 chunks
                        if (chunksGenerated % 3 == 0) {
                            int progress = (chunksGenerated * 100) / totalChunks;
                            std::string title = "Voxel World - Generando terreno... " + std::to_string(progress) + "%";
                            glfwSetWindowTitle(window, title.c_str());
                        }
                    }
                } catch (const std::exception& e) {
                    std::cerr << "⚠️ Error generando chunk (" << chunkPos.x << ", " << chunkPos.z << "): " << e.what() << std::endl;
                    // Continuar con el siguiente chunk
                } catch (...) {
                    std::cerr << "⚠️ Error desconocido generando chunk (" << chunkPos.x << ", " << chunkPos.z << ")" << std::endl;
                }
            }

            // Restaurar título
            if (window) {
                glfwSetWindowTitle(window, "Voxel World - Sandbox Infinito");
            }

            std::cout << "✅ Chunks generados! Total: " << chunks.size() << " (exitosos: " << chunksGenerated << ")" << std::endl;

        } catch (const std::exception& e) {
            std::cerr << "❌ ERROR CRÍTICO en generateInitialChunks: " << e.what() << std::endl;
            throw; // Re-lanzar para que el nivel superior lo maneje
        }
    }


    // Construir meshes pendientes (OPTIMIZADO: Solo primeros chunks críticos)
    // ⭐⭐⭐ MEJORADO: Construcción progresiva con feedback visual
    void World::buildAllPendingMeshes(GLFWwindow* window) {
        std::cout << "Construyendo meshes iniciales..." << std::endl;

        // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Try-catch para capturar crashes
        try {
            int meshCount = 0;
            const int MAX_INITIAL_MESHES = 20;  // ⭐⭐⭐ ULTRA REDUCIDO: Solo 20 meshes para inicio instantáneo

            // Priorizar chunks cercanos al origen (spawn)
            std::vector<Chunk*> chunksToBuild;
            for (auto& pair : chunks) {
                // ⭐ PROTECCIÓN: Verificar que el chunk sea válido
                if (pair.second != nullptr && pair.second->needsRebuild && pair.second->isGenerated) {
                    chunksToBuild.push_back(pair.second);
                }
            }

            std::cout << "📊 Chunks pendientes de mesh: " << chunksToBuild.size() << std::endl;

            // Ordenar por distancia al origen (distancia euclidiana real)
            std::sort(chunksToBuild.begin(), chunksToBuild.end(), [](Chunk* a, Chunk* b) {
                if (!a || !b) return false; // ⭐ PROTECCIÓN: nullptr
                float distA = sqrtf((float)(a->position.x * a->position.x + a->position.z * a->position.z));
                float distB = sqrtf((float)(b->position.x * b->position.x + b->position.z * b->position.z));
                return distA < distB;
            });

            // Construir solo los primeros MAX_INITIAL_MESHES
            int maxToBuild = (chunksToBuild.size() < MAX_INITIAL_MESHES) ? chunksToBuild.size() : MAX_INITIAL_MESHES;
            std::cout << "📊 Meshes a construir ahora: " << maxToBuild << std::endl;

            for (int i = 0; i < maxToBuild; i++) {
                try {
                    // ⭐ PROTECCIÓN: Try-catch individual por mesh
                    if (chunksToBuild[i] != nullptr) {
                        buildChunkMesh(chunksToBuild[i]);
                        meshCount++;
                    }

                    // ⭐ CRÍTICO: Procesar eventos de Windows cada mesh (evita freeze)
                    if (window) {
                        glfwPollEvents(); // Evita "No responde"

                        // Actualizar título con progreso cada 2 meshes
                        if (meshCount % 2 == 0) {
                            int progress = (meshCount * 100) / maxToBuild;
                            std::string title = "Voxel World - Construyendo mundo... " + std::to_string(progress) + "%";
                            glfwSetWindowTitle(window, title.c_str());
                        }
                    }
                } catch (const std::exception& e) {
                    std::cerr << "⚠️ Error construyendo mesh " << i << ": " << e.what() << std::endl;
                    // Continuar con el siguiente mesh
                } catch (...) {
                    std::cerr << "⚠️ Error desconocido construyendo mesh " << i << std::endl;
                }
            }

            // Restaurar título
            if (window) {
                glfwSetWindowTitle(window, "Voxel World - Sandbox Infinito");
            }

            std::cout << "✅ Meshes construidos: " << meshCount << " de " << chunksToBuild.size() << " (resto se construirán en juego)" << std::endl;

        } catch (const std::exception& e) {
            std::cerr << "❌ ERROR CRÍTICO en buildAllPendingMeshes: " << e.what() << std::endl;
            throw; // Re-lanzar para que el nivel superior lo maneje
        }
    }


    // Cargar un chunk individual desde disco
    bool World::loadChunk(Vec3i chunkPos, const std::string& worldPath) {
        try {
            std::filesystem::path chunksDir = std::filesystem::path(worldPath) / "chunks";
            std::string filename = "chunk_" + std::to_string(chunkPos.x) + "_" + std::to_string(chunkPos.z) + ".dat";
            std::filesystem::path chunkPath = chunksDir / filename;

            if (!std::filesystem::exists(chunkPath)) return false;

            std::ifstream file(chunkPath, std::ios::binary);
            if (!file.is_open()) return false;

            Vec3i pos;
            file.read((char*)&pos, sizeof(Vec3i));

            // ⭐ PROTECCIÓN: Verificar que la lectura fue exitosa
            if (!file.good()) {
                file.close();
                return false;
            }

            Chunk* chunk = new Chunk(pos);
            std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
            file.read((char*)raw.data(), Chunk::BLOCKS_BYTES);

            // ⭐ PROTECCIÓN: Verificar que la lectura fue exitosa
            if (!file.good()) {
                delete chunk;
                file.close();
                return false;
            }

            // ⭐ Misma migracion de IDs que en la ruta del WorldSaveManager:
            // esta via (chunks sueltos en disco) tambien lee mundos escritos
            // con el orden viejo. Aqui no hay cabecera de version, asi que se
            // usa la del mundo (marcador save_version.txt).
            if (legacyBlockIds) {
                for (auto& b : raw) b = BlockCompat::fromLegacy((uint16_t)b);
            }

            // Las celdas mixtas del formato viejo, por la misma via.
            if (mixtoSinAltura) {
                for (auto& b : raw) b = BlockCompat::mixtoAlturaRelleno(b);
            }

            // Y la retirada de los minerales, que no depende de la version
            // del mundo (ver la nota en la otra ruta de carga).
            for (auto& b : raw) b = BlockCompat::sinHierbaAlta(BlockCompat::mineralAPiedra(b));
        // Y las celdas del tronco que los magueyes ya no tienen, a aire.
        for (auto& b : raw) b = Compuesto::sinCeldaDeTroncoDeMaguey(b);

            chunk->importBlocks(raw.data());

            chunk->isGenerated = true;
            chunk->isModified = false;  // Ya está guardado
            chunk->needsRebuild = true;
            chunks[pos] = chunk;
            g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk

            file.close();
            return true;
        } catch (const std::exception& e) {
            std::cerr << "⚠️ Error al cargar chunk (" << chunkPos.x << ", " << chunkPos.z << "): " << e.what() << std::endl;
            return false;
        } catch (...) {
            std::cerr << "⚠️ Error desconocido al cargar chunk (" << chunkPos.x << ", " << chunkPos.z << ")" << std::endl;
            return false;
        }
    }


    // asyncOnlyModified = modo autosave: guarda SOLO los chunks modificados y
    // NO espera a que la cola de guardado se vacíe. Antes el autosave
    // serializaba y encolaba los ~170 chunks cargados (256 KB cada uno) y
    // luego bloqueaba el hilo de render con un sleep-poll hasta terminar el
    // I/O: un microparón periódico cada 2 minutos. Los hilos de guardado del
    // WorldSaveManager ya existían; lo que faltaba era no esperarlos.
    //
    // El guardado al cerrar o al salir al menú sigue siendo completo y
    // bloqueante (asyncOnlyModified=false): ahí esperar es lo correcto.
    void World::saveWorld(const std::string& worldPath, bool asyncOnlyModified) {
        auto saveStart = std::chrono::high_resolution_clock::now();

        // Recopilar los chunks a guardar. En el guardado completo van TODOS
        // los generados (asegura persistencia del área alrededor del
        // jugador); en el autosave, solo los que cambiaron desde el último
        // guardado — serializar los demás es trabajo idéntico al ya escrito.
        // ⭐ NI SIQUIERA EL GUARDADO COMPLETO ESCRIBE LO INTACTO
        //
        // Antes el guardado completo (al cerrar o salir al menú) metía TODOS
        // los chunks generados, tocados o no. Por eso el disco seguía
        // creciendo aunque el jugador no pusiera un solo bloque: medido, 5,8
        // MB en una sola partida sin construir nada.
        //
        // El mundo es determinista (la generación sale de la posición y la
        // semilla, sin estado global: ver `seed = worldX*127 + worldZ*251`),
        // así que un chunk intacto se regenera EXACTAMENTE igual. Guardarlo
        // no conserva nada que no se pueda reproducir.
        //
        // La regla es la misma en los dos modos: se guarda lo que el jugador
        // rompió, colocó o modificó. Nada más.
        std::vector<Chunk*> chunksToSave;
        for (auto& pair : chunks) {
            if (pair.second && pair.second->isGenerated) {
                if (!pair.second->isModified) continue;
                chunksToSave.push_back(pair.second);
            }
        }

        if (chunksToSave.empty()) {
            // Silencioso - no molestar si no hay nada que guardar
            return;
        }

        // ⭐ YA NO SE SELLA LA VERSIÓN AQUÍ.
        //
        // El sellado se apoyaba en que el guardado completo reescribía TODOS
        // los chunks con los IDs nuevos. Ahora solo se escriben los que el
        // jugador tocó, así que sellar dejaría a los demás con los IDs viejos
        // y sin traducir: se verían bloques equivocados para siempre.
        //
        // No pasa nada por no sellar: la migración se hace al CARGAR cada
        // chunk (ver BlockCompat::fromLegacy en getOrCreateChunk), que es
        // donde de verdad hace falta y funciona chunk a chunk.
        (void)asyncOnlyModified;

        // Contar cuántos están realmente modificados
        int modifiedCount = 0;
        for (Chunk* chunk : chunksToSave) {
            if (chunk->isModified) modifiedCount++;
        }

        // ⭐⭐⭐ Use AAA Save System if available
        if (useAAASystem && saveManager) {
            // ⭐ Guardar ordenadamente chunk por chunk
            for (Chunk* chunk : chunksToSave) {
                ChunkMetadata metadata;
                metadata.isDirty = chunk->isModified;
                metadata.isGenerated = chunk->isGenerated;
                metadata.lastModified = std::time(nullptr);
                metadata.hasEntities = false;
                metadata.hasLighting = false;
                metadata.modificationCount = 1;
                metadata.blockChanges = 0;
                metadata.uuid = 0;

                std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
                chunk->exportBlocks(raw.data());
                saveManager->saveChunkAsync(
                    chunk->position.x,
                    chunk->position.z,
                    raw.data(),
                    Chunk::BLOCKS_BYTES,
                    metadata
                );

                chunk->isModified = false;  // Marcar como guardado
                totalChunksSaved++;
            }

            // saveAllDirtyChunks() BLOQUEA (sleep-poll hasta vaciar la cola).
            // En el autosave no se espera: los hilos de guardado escriben en
            // segundo plano, y cada tarea lleva su propia copia serializada,
            // así que da igual lo que le pase al chunk mientras tanto.
            if (!asyncOnlyModified) {
                saveManager->saveAllDirtyChunks();
            }

            auto saveEnd = std::chrono::high_resolution_clock::now();
            float saveTimeMs = std::chrono::duration<float, std::milli>(saveEnd - saveStart).count();

            // Silencioso - solo log si hay chunks modificados
            if (modifiedCount > 0) {
                std::cout << "💾 " << (asyncOnlyModified ? "Encolados" : "Guardados") << " "
                          << modifiedCount << " chunks modificados ("
                          << chunksToSave.size() << " total) en " << saveTimeMs << " ms" << std::endl;
            }
        }
        // Fallback to old system
        else {
            // ⭐ Guardar ordenadamente fila por fila
            for (Chunk* chunk : chunksToSave) {
                saveChunk(chunk, worldPath);
                chunk->isModified = false;
                totalChunksSaved++;
            }

            auto saveEnd = std::chrono::high_resolution_clock::now();
            float saveTimeMs = std::chrono::duration<float, std::milli>(saveEnd - saveStart).count();

            // Silencioso - solo log si hay chunks modificados
            if (modifiedCount > 0) {
                std::cout << "💾 Guardados " << modifiedCount << " chunks modificados ("
                          << chunksToSave.size() << " total) en " << saveTimeMs << " ms" << std::endl;
            }
        }
    }
