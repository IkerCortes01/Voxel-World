// ============================================================================
// ⭐ INTERACCION -- RAYCAST, LO QUE SUELTA CADA BLOQUE Y EL PICADO
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

GameState* g_gameState = nullptr;

// Definición del sincronizador declarado junto a g_playerController.
// Va aquí porque necesita GameState completo.
void syncControllerFromPlayer() {
    if (g_playerController && g_gameState) {
        PlayerSys::pullFromEngine(*g_playerController, g_gameState->player);
    }
}
int g_windowedWidth = 1280;
int g_windowedHeight = 720;
int g_windowedPosX = 100;
int g_windowedPosY = 100;

// Pantalla completa <-> ventana. Lo usan F11 y el boton del menu de pausa.
void alternarPantallaCompleta(GLFWwindow* window) {
    g_isFullscreen = !g_isFullscreen;

    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    const GLFWvidmode* mode = glfwGetVideoMode(monitor);

    if (g_isFullscreen) {
        // Guardar posición y tamaño de ventana antes de ir a pantalla completa
        glfwGetWindowPos(window, &g_windowedPosX, &g_windowedPosY);
        glfwGetWindowSize(window, &g_windowedWidth, &g_windowedHeight);

        // Cambiar a pantalla completa
        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        // Volver a modo ventana
        glfwSetWindowMonitor(window, nullptr, g_windowedPosX, g_windowedPosY, g_windowedWidth, g_windowedHeight, 0);
    }
}

// Raycast principal (como Minecraft - detecta todos los bloques excepto aire y agua)
RaycastResult raycastBlock(World& world, Vec3 origin, Vec3 direction, float maxDistance) {
    RaycastResult result;

    // EPSILON para evitar división por cero y mejorar estabilidad
    const float EPSILON = 0.00001f;

    // Normalizar dirección
    direction = direction.normalize();

    // Proteger contra valores muy cercanos a cero
    if (fabs(direction.x) < EPSILON) direction.x = EPSILON;
    if (fabs(direction.y) < EPSILON) direction.y = EPSILON;
    if (fabs(direction.z) < EPSILON) direction.z = EPSILON;

    // Posición actual en el grid
    int x = (int)floor(origin.x);
    int y = (int)floor(origin.y);
    int z = (int)floor(origin.z);

    // Dirección de paso (1 o -1)
    int stepX = direction.x > 0 ? 1 : -1;
    int stepY = direction.y > 0 ? 1 : -1;
    int stepZ = direction.z > 0 ? 1 : -1;

    // Distancia para avanzar un voxel en cada eje
    float tDeltaX = (direction.x != 0) ? fabs(1.0f / direction.x) : 1000000.0f;
    float tDeltaY = (direction.y != 0) ? fabs(1.0f / direction.y) : 1000000.0f;
    float tDeltaZ = (direction.z != 0) ? fabs(1.0f / direction.z) : 1000000.0f;

    // Distancia al próximo borde del voxel
    float tMaxX, tMaxY, tMaxZ;

    // Calcular tMax con protección contra división por cero
    if (direction.x != 0) {
        if (direction.x > 0)
            tMaxX = ((x + 1) - origin.x) / direction.x;
        else
            tMaxX = (x - origin.x) / direction.x;
    } else {
        tMaxX = 1000000.0f;  // Infinito efectivo
    }

    if (direction.y != 0) {
        if (direction.y > 0)
            tMaxY = ((y + 1) - origin.y) / direction.y;
        else
            tMaxY = (y - origin.y) / direction.y;
    } else {
        tMaxY = 1000000.0f;  // Infinito efectivo
    }

    if (direction.z != 0) {
        if (direction.z > 0)
            tMaxZ = ((z + 1) - origin.z) / direction.z;
        else
            tMaxZ = (z - origin.z) / direction.z;
    } else {
        tMaxZ = 1000000.0f;  // Infinito efectivo
    }

    // Bloque anterior (para colocar bloques)
    Vec3i prevBlock(x, y, z);

    // Raycast usando DDA 3D
    float t = 0.0f;
    int stepCount = 0;
    const int maxSteps = (int)(maxDistance * 2.0f) + 10; // Límite de pasos para evitar bucles infinitos

    while (t < maxDistance && stepCount < maxSteps) {
        stepCount++;

        // Guardar posición anterior ANTES de verificar
        prevBlock = Vec3i(x, y, z);

        // Avanzar al siguiente voxel PRIMERO
        if (tMaxX < tMaxY && tMaxX < tMaxZ) {
            x += stepX;
            t = tMaxX;
            tMaxX += tDeltaX;
        } else if (tMaxY < tMaxZ) {
            y += stepY;
            t = tMaxY;
            tMaxY += tDeltaY;
        } else {
            z += stepZ;
            t = tMaxZ;
            tMaxZ += tDeltaZ;
        }

        // AHORA verificar el bloque (después de avanzar). De una planta en agua
        // se selecciona la planta.
        BlockType block = plantaSeca(world.getBlock(x, y, z));

        // ⭐ EL FOLLAJE NO PARA EL RAYO (FollajeArbol.h): se apunta el primero
        // y se sigue. Asi se pica el tronco o se pone un bloque a traves de la
        // copa, y quien quiera hojas las arranca (RaycastResult::copaDelante).
        if (Follaje::esNodoFollaje(block)) {
            if (!result.follaje && t <= maxDistance) {
                result.follaje = true;
                result.follajePos = Vec3i(x, y, z);
                result.follajeDist = t;
            }
            continue;
        }

        // Detectar TODOS los bloques sólidos (como Minecraft - solo ignora aire y agua)
        //
        // ⭐ "AGUA" INCLUYE EL AGUA CON NIVEL, NO SOLO BLOCK_WATER.
        //
        // BUG QUE ESTO CORRIGE: el jugador podia seleccionar y ROMPER los
        // niveles de agua -- el agua a medio llenar que deja un derrame al bajar
        // por un escalon.
        //
        // La condicion comprobaba `block != BLOCK_WATER`, y eso era correcto
        // cuando el agua era un unico ID. Pero el agua con volumen vive en el
        // espacio de los bloques COMPUESTOS (Compuesto::Agua, familia FAM_AGUA:
        // el nivel viaja dentro del ID), asi que `Agua::nuevo(3)` no es igual a
        // BLOCK_WATER y pasaba el filtro como si fuera terreno solido.
        //
        // El resultado era que apuntando a un charco se seleccionaba el agua en
        // vez del suelo de debajo, y al picar se "rompia" -- algo que no tiene
        // sentido y ademas descuadra el balance del fluido, que esta construido
        // sobre que el agua no se crea ni se destruye, solo se reparte.
        //
        // `esAguaCualquiera` es el predicado que el motor ya usa en el mesher y
        // en la fisica para esto mismo: reconoce las dos formas.
        if (block != BLOCK_AIR && !esAguaCualquiera(block)) {
            // ============================================================
            // SELECCION ADAPTADA A LA FORMA DEL BLOQUE
            // ============================================================
            // El DDA avanza por VOXELES, asi que un bloque que no llena su
            // cubo —el cladodio y el fruto son cajas de 5/16— se seleccionaba
            // apuntando al aire que lo rodea. Aqui se comprueba que el rayo
            // atraviese de verdad SU caja; si no, se sigue avanzando y se
            // selecciona lo que haya detras.
            // ========================================================
            // CELDA COMPARTIDA: ELEGIR LA PIEZA QUE SE MIRA
            // ========================================================
            // Aqui hay VARIOS bloques en el mismo voxel. Se prueba el rayo
            // contra la caja de cada uno y gana el que entra ANTES: es el
            // que el jugador tiene delante. Asi se rompen por separado
            // aunque compartan celda.
            //
            // ⭐ El bucle va hasta piezasDe(block), no hasta 2: una celda de
            // tres piezas funcionaria aqui sin tocar nada.
            // (Las piezas de la mesa de refineria no van por aqui: este camino
            // prueba las cajas de "cuerpo y puntas" de las plantas, que no son
            // las suyas, y por eso una pared no se dejaba seleccionar. Van por
            // el de abajo, con las cajas de su forma.)
            if ((esCompartido(block) || Compuesto::esCompuesto(block)) && !Formas::esPieza(block)) {
                float mejorT = 0.0f;
                bool  hayImpacto = false;
                int   cualIdx = 0;

                // Un bloque COMPUESTO declara sus componentes segun su estado
                // (un maguey sin jugo no tiene fluido que tocar); una celda
                // compartida, sus piezas. Los dos se recorren igual.
                const int nPiezas = Compuesto::esCompuesto(block)
                                  ? Compuesto::componentesDe(block)
                                  : piezasDe(block);
                for (int pieza = 0; pieza < nPiezas; ++pieza) {
                    float px0, py0, pz0, px1, py1, pz1;
                    cajaDePiezaN(block, pieza,
                                 px0, py0, pz0, px1, py1, pz1);
                    px0 += (float)x; px1 += (float)x;
                    py0 += (float)y; py1 += (float)y;
                    pz0 += (float)z; pz1 += (float)z;

                    float tEnt = 0.0f, tSal = maxDistance;
                    bool ok = true;
                    const float O[3] = { origin.x, origin.y, origin.z };
                    const float D[3] = { direction.x, direction.y, direction.z };
                    const float P0[3] = { px0, py0, pz0 };
                    const float P1[3] = { px1, py1, pz1 };
                    for (int e = 0; e < 3 && ok; ++e) {
                        if (fabsf(D[e]) < 1e-6f) {
                            if (O[e] < P0[e] || O[e] > P1[e]) ok = false;
                        } else {
                            float t1 = (P0[e] - O[e]) / D[e];
                            float t2 = (P1[e] - O[e]) / D[e];
                            if (t1 > t2) { const float tmp = t1; t1 = t2; t2 = tmp; }
                            if (t1 > tEnt) tEnt = t1;
                            if (t2 < tSal) tSal = t2;
                            if (tEnt > tSal) ok = false;
                        }
                    }
                    if (!ok) continue;
                    if (!hayImpacto || tEnt < mejorT) {
                        mejorT = tEnt; hayImpacto = true; cualIdx = pieza;
                    }
                }

                // Ninguna de las piezas: se sigue buscando detras.
                if (!hayImpacto) continue;

                result.hit = true;
                result.blockPos = Vec3i(x, y, z);
                result.previousPos = prevBlock;
                result.normal = Vec3i(prevBlock.x - x, prevBlock.y - y,
                                      prevBlock.z - z);
                result.distance = t;
                result.piezaIndice  = cualIdx;
                result.piezaSegunda = (cualIdx >= 1);
                return result;
            }

            // ⭐ EL RAYCAST PRUEBA TODAS LAS PIEZAS
            //
            // Un bloque de varias piezas -- una rama con brazos, una celda
            // compartida -- se atravesaba antes contra su caja envolvente,
            // asi que se podia seleccionar apuntando al hueco entre piezas.
            //
            // Ahora se prueba pieza a pieza: si el rayo no toca NINGUNA, se
            // sigue buscando detras. El punto de impacto corresponde a la
            // geometria real.
            {
                FormaBloque fm = formaDeBloque(block,
                    [&](int dx, int dy, int dz) {
                        return world.getBlock(x + dx, y + dy, z + dz);
                    }, x, y, z);
                anadirJuntos(fm, x, y, z);

                // ⭐ PEDIDO: "que las paredes sean seleccionables sin problemas".
                // Una pieza se selecciona si el rayo toca ALGUNA de sus cajas,
                // tenga una (pared, piso, columna) o varias (escalera): antes
                // esto solo se miraba con mas de una caja.
                if (fm.n > 1 || (fm.n == 1 && Formas::esPieza(block))) {
                    bool tocaAlguna = false;
                    for (int pz = 0; pz < fm.n && !tocaAlguna; ++pz) {
                        const CajaForma& c = fm.piezas[pz];
                        const float P0[3] = { c.x0 + (float)x,
                                              c.y0 + (float)y,
                                              c.z0 + (float)z };
                        const float P1[3] = { c.x1 + (float)x,
                                              c.y1 + (float)y,
                                              c.z1 + (float)z };
                        float tEnt = 0.0f, tSal = maxDistance;
                        bool ok = true;
                        const float O[3] = { origin.x, origin.y, origin.z };
                        const float D[3] = { direction.x, direction.y,
                                             direction.z };
                        for (int e = 0; e < 3 && ok; ++e) {
                            if (fabsf(D[e]) < 1e-6f) {
                                if (O[e] < P0[e] || O[e] > P1[e]) ok = false;
                            } else {
                                float t1 = (P0[e] - O[e]) / D[e];
                                float t2 = (P1[e] - O[e]) / D[e];
                                if (t1 > t2) { const float tp=t1; t1=t2; t2=tp; }
                                if (t1 > tEnt) tEnt = t1;
                                if (t2 < tSal) tSal = t2;
                                if (tEnt > tSal) ok = false;
                            }
                        }
                        if (ok) tocaAlguna = true;
                    }
                    if (!tocaAlguna) continue;   // ninguna pieza: sigue detras

                    result.hit = true;
                    result.blockPos = Vec3i(x, y, z);
                    result.previousPos = prevBlock;
                    result.normal = Vec3i(prevBlock.x - x, prevBlock.y - y,
                                          prevBlock.z - z);
                    result.distance = t;
                    return result;
                }
            }

            // La cara de la CAJA REAL por la que entro el rayo, si el bloque
            // tiene una caja propia mas pequena que su voxel. Ver la nota larga
            // donde se calcula: es lo que arregla que un nivel parcial apuntado
            // por su tapa colocara el bloque al lado.
            Vec3i normalCajaReal(0, 0, 0);
            bool  tieneNormalCaja = false;

            float bx0, by0, bz0, bx1, by1, bz1;
            if (nopalHitboxCon(block,
                    [&](int dx, int dy, int dz) {
                        return world.getBlock(x + dx, y + dy, z + dz);
                    },
                    x, y, z, bx0, by0, bz0, bx1, by1, bz1)) {

                // Caja en coordenadas de mundo.
                bx0 += (float)x; bx1 += (float)x;
                by0 += (float)y; by1 += (float)y;
                bz0 += (float)z; bz1 += (float)z;

                // Interseccion rayo-AABB (slab method).
                float tEnt = 0.0f, tSal = maxDistance;
                bool atraviesa = true;
                const float O[3] = { origin.x, origin.y, origin.z };
                const float D[3] = { direction.x, direction.y, direction.z };
                const float B0[3] = { bx0, by0, bz0 };
                const float B1[3] = { bx1, by1, bz1 };

                // ⭐ QUE CARA DE LA CAJA ATRAVESO EL RAYO.
                //
                // El eje cuyo `t1` fue el ULTIMO en elevar tEnt es, por
                // definicion del slab method, la cara por la que el rayo entro
                // de verdad en la caja. -1 = el origen ya estaba dentro.
                int ejeEntrada = -1;
                bool entroPorMin = false;   // ¿por la cara baja del eje?

                for (int e = 0; e < 3 && atraviesa; ++e) {
                    if (fabsf(D[e]) < 1e-6f) {
                        // Rayo paralelo a este eje: debe estar dentro.
                        if (O[e] < B0[e] || O[e] > B1[e]) atraviesa = false;
                    } else {
                        float t1 = (B0[e] - O[e]) / D[e];
                        float t2 = (B1[e] - O[e]) / D[e];
                        bool porMin = true;
                        if (t1 > t2) {
                            const float tmp = t1; t1 = t2; t2 = tmp;
                            porMin = false;   // se cruzo la cara alta primero
                        }
                        if (t1 > tEnt) { tEnt = t1; ejeEntrada = e; entroPorMin = porMin; }
                        if (t2 < tSal) tSal = t2;
                        if (tEnt > tSal) atraviesa = false;
                    }
                }

                // No toca la penca: seguir buscando detras.
                if (!atraviesa) continue;

                // ============================================================
                // ⭐ LA NORMAL SALE DE LA CAJA REAL, NO DEL VOXEL
                // ============================================================
                // BUG QUE ESTO CORRIGE: apuntando a la cara de ARRIBA de un
                // nivel parcial desde 2-4 bloques de distancia, el bloque nuevo
                // se colocaba AL LADO en vez de encima.
                //
                // La normal se calculaba abajo como `prevBlock - pos`: por que
                // cara del VOXEL entro el rayo. Para un cubo entero eso es
                // correcto, porque la caja ocupa el voxel completo.
                //
                // Pero un nivel de 3 px mide 3/16 de su voxel. Mirandolo desde
                // lejos y algo elevado, el rayo entra al voxel por un LATERAL
                // -- varios pixeles por encima de la capa -- y solo despues
                // baja hasta tocar su cara superior. La normal salia horizontal
                // y `placeBlock` la interpretaba como "me apuntan de lado":
                // placePos acababa en previousPos, el voxel contiguo.
                //
                // Cuanto mas lejos y mas rasante el angulo, mas ocurre -- de ahi
                // que el fallo aparezca a 2-4 bloques y no pegado al bloque.
                //
                // Ahora la normal sale de la cara de la CAJA que el rayo
                // atraveso de verdad, que es lo que el jugador esta viendo.
                if (ejeEntrada >= 0) {
                    const int signo = entroPorMin ? -1 : +1;
                    normalCajaReal = Vec3i(
                        ejeEntrada == 0 ? signo : 0,
                        ejeEntrada == 1 ? signo : 0,
                        ejeEntrada == 2 ? signo : 0);
                    tieneNormalCaja = true;
                }
            }

            // ⭐ UN PEDACITO ENCIMA GANA, Y SOLO ESO.
            //
            // PEDIDO: "si detecta un pedazo [...] prefiera elegir ese antes que
            // el bloque de abajo, pero solo exclusivo de esto". El pedernal o la
            // piedrita es un bulto de pocos pixeles: el rayo toca antes el suelo
            // y se llevaba la seleccion, y con ella el aviso de la tecla F.
            //
            // Si encima no hay un pedacito, no cambia nada.
            {
                const BlockType arriba = world.getBlock(x, y + 1, z);
                float ax0, ay0, az0, ax1, ay1, az1;
                if (seRecogeConF(arriba) &&
                    nopalHitboxCon(arriba,
                        [&](int dx, int dy, int dz) {
                            return world.getBlock(x + dx, y + 1 + dy, z + dz);
                        },
                        x, y + 1, z, ax0, ay0, az0, ax1, ay1, az1)) {
                    // Con un poco de margen: es lo que de verdad cuesta apuntar.
                    constexpr float MARGEN = 0.10f;
                    const float P0[3] = { ax0 + (float)x - MARGEN,
                                          ay0 + (float)(y + 1) - MARGEN,
                                          az0 + (float)z - MARGEN };
                    const float P1[3] = { ax1 + (float)x + MARGEN,
                                          ay1 + (float)(y + 1) + MARGEN,
                                          az1 + (float)z + MARGEN };
                    const float O[3] = { origin.x, origin.y, origin.z };
                    const float D[3] = { direction.x, direction.y, direction.z };
                    float tEnt = 0.0f, tSal = maxDistance;
                    bool toca = true;
                    for (int e = 0; e < 3 && toca; ++e) {
                        if (fabsf(D[e]) < 1e-6f) {
                            if (O[e] < P0[e] || O[e] > P1[e]) toca = false;
                        } else {
                            float t1 = (P0[e] - O[e]) / D[e];
                            float t2 = (P1[e] - O[e]) / D[e];
                            if (t1 > t2) { const float tp = t1; t1 = t2; t2 = tp; }
                            if (t1 > tEnt) tEnt = t1;
                            if (t2 < tSal) tSal = t2;
                            if (tEnt > tSal) toca = false;
                        }
                    }
                    if (toca) {
                        result.hit = true;
                        result.blockPos = Vec3i(x, y + 1, z);
                        result.previousPos = Vec3i(x, y + 2, z);
                        result.normal = Vec3i(0, 1, 0);
                        result.distance = t;
                        return result;
                    }
                }
            }

            result.hit = true;
            result.blockPos = Vec3i(x, y, z);

            // ⭐ LA CARA DE LA CAJA REAL MANDA, PERO SOLO DONDE HACE FALTA.
            //
            // Para un cubo entero la caja llena el voxel y las dos normales
            // coinciden, asi que corregir no aporta nada. Para un NIVEL PARCIAL
            // no: el rayo entra al voxel por un lateral -- varios pixeles por
            // encima de la capa -- y solo despues baja a tocar su tapa. La
            // normal del voxel decia "de lado" cuando el jugador esta viendo la
            // cara de arriba, y el bloque nuevo acababa en el voxel contiguo.
            //
            // ⚠️ SE ACOTA A LOS NIVELES PARCIALES A PROPOSITO.
            //
            // La primera version corregia SIEMPRE que el bloque tuviera caja
            // propia (pencas, tunas, ramas, magueyes...). Medido: los FPS
            // cayeron de 106-124 a 18-33. Cambiar `previousPos` en bloques cuya
            // normal ya era correcta desviaba la colocacion a celdas
            // equivocadas, y cada intento fallido genera invalidaciones y
            // remallados que no llevan a ninguna parte.
            //
            // El bug reportado es especificamente de los niveles, que es donde
            // la caja es mucho mas baja que el voxel. Ahi se corrige; en el
            // resto se conserva el comportamiento que ya funcionaba.
            const bool corregirNormal = tieneNormalCaja && esNivelParcial(block);

            if (corregirNormal) {
                result.normal = normalCajaReal;
                result.previousPos = Vec3i(x + normalCajaReal.x,
                                           y + normalCajaReal.y,
                                           z + normalCajaReal.z);
            } else {
                result.previousPos = prevBlock;
                result.normal = Vec3i(prevBlock.x - x, prevBlock.y - y,
                                      prevBlock.z - z);
            }
            result.distance = t;
            return result;
        }
    }

    return result;
}
std::vector<BlockDrop> getBlockDrops(BlockType blockType,
                                     int bx, int by, int bz) {
    const bool conPosicion = (bx != DROP_SIN_POSICION);
    // ⭐ EL GRANIZO NO SUELTA NADA: es hielo que se derrite (2026-12-13).
    if (bloqueBaseDe(blockType) == BLOCK_GRANIZO) return {};
    // ⭐ LA COPA 3D SUELTA LO QUE SE VE (render/Follaje3D.h). PEDIDO: "si en el
    // modelo se ve X cantidad de hojas y X cantidad de palos, al romperlos, los
    // dara". Una hoja por ramillete que dibuja la celda de cerca y un palo si
    // tiene ramita -- la misma cuenta que usa el mallador. (Y sigue la
    // posibilidad de sacar el bloque de hojas entero, para construir.) Sin
    // posicion -- un arbol que se viene abajo entero --, lo de siempre.
    if (conPosicion && g_gameState && Follaje3D::especieDe(blockType) >= 0) {
        World& wF = g_gameState->world;
        Follaje3D::Celda cel;
        cel.especie = Follaje3D::especieDe(blockType);
        cel.x = bx; cel.y = by; cel.z = bz;
        Follaje3D::vecindad(cel, [&](int dx, int dy, int dz) {
            const BlockType v = wF.getBlock(bx + dx, by + dy, bz + dz);
            if (v == BLOCK_AIR || isCrossSprite(v) || esAguaCualquiera(v)) return 0;
            if (esHojaDeArbol(v)) return 1;
            if (esTroncoDeArbol(v) || isRama(v)) return 2;
            return 3;
        });
        const Follaje3D::Botin bt = Follaje3D::botin(cel);
        std::vector<BlockDrop> dropsF;
        dropsF.push_back({BLOCK_HOJA_ARBOL, bt.hojas, 1.0f});
        if (bt.palos > 0) dropsF.push_back({BLOCK_STICK, bt.palos, 1.0f});
        // El 20% de siempre: el bloque de hojas entero. Solo si las hojas aun
        // son bloques (VOXELWORLD_HOJAS_BLOQUE=1): ahora no hay tal bloque.
        if (Follaje::hojasSonBloque() && rand() % 100 < 20) dropsF.push_back({blockType, 1, 1.0f});
        return dropsF;
    }
    std::vector<BlockDrop> drops = getBlockDropsBase(blockType, conPosicion ? bx : 0, by, bz);
    if (conPosicion && esGuijarro(blockType)) {
        const int n = Suelto::cuantos(blockType == BLOCK_PALOS_SUELO, bx, by, bz);
        for (BlockDrop& d : drops) d.count *= n;
    }
    // ⭐ Lo que salga como hoja (el ocote y su celda con rama, que no son de
    // Follaje3D) sale como la Hoja, item: la copa no da bloques (FollajeArbol.h).
    for (BlockDrop& d : drops) d.itemType = Follaje::itemDeHoja(d.itemType);
    return drops;
}

std::vector<BlockDrop> getBlockDropsBase(BlockType blockType, int bx, int by, int bz) {
    blockType = plantaSeca(blockType);
    std::vector<BlockDrop> drops;

    // Un bloque de la quimica se suelta a si mismo.
    if (Quimica::enRango(blockType)) {
        drops.push_back({blockType, 1, 1.0f});
        return drops;
    }

    // Un bloque COMPUESTO no suelta "un compuesto": lo que da lo decide la
    // ruta de rotura, que sabe QUE COMPONENTE se ha golpeado (una punta
    // suelta una espina; el cuerpo, las que le quedaran). Aqui se devuelve
    // vacio para que el camino generico no spawnee un item del propio ID,
    // que en el inventario no tendria ni textura ni sentido.
    // ⭐ LA MATA DE NOPAL SI SUELTA, Y SUELTA LAS PENCAS QUE SE VEN.
    //
    // Va ANTES del corte de los compuestos porque la mata ES un compuesto
    // (FAM_NOPAL): su numero de pencas viaja dentro del ID. Sin este caso
    // caeria en el `return` de abajo con el vector vacio, y el drop lo
    // acabaria decidiendo `getDroppedItem` -- que da UNA penca, mida lo que
    // mida la mata. Una mata de siete pencas soltaba lo mismo que una de una.
    //
    // `extrasDe` son las pencas ADICIONALES a la primera, de ahi el +1.
    if (Compuesto::Nopal::esNopal(blockType)) {
        const int pencas = 1 + (int)Compuesto::Nopal::extrasDe(blockType);
        drops.push_back({BLOCK_NOPAL_FRUTO, pencas, 1.0f});
        drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});   // la penca que se planta
        return drops;
    }

    if (Compuesto::esCompuesto(blockType)) return drops;

    // Los troncos "por dentro" ya no son un item (ver fueraDelCreativo): si
    // queda alguno en un mundo viejo, suelta el tronco de su especie.
    blockType = troncoDeSuDentro(blockType);

    // (Aqui estuvo la regla "un nivel suelta tantos items como octavos
    // tiene", con su registro de lo apilado por el jugador. Se quito a
    // peticion: ver la nota de abajo.)
    //
    // ⭐⭐ UN NIVEL SUELTA TANTAS CAPAS COMO OCTAVOS TIENE; UN BLOQUE ENTERO, UNO
    //
    // PEDIDO: "regresa el sistema que dependiendo del nivel te da la cantidad
    // de items por su tamano, pero haz que si hay un bloque completo, no te de
    // 8 bloques asi maximo, te de uno pero ese bloque al colocarlo esta
    // totalmente completo que rellena una casilla".
    //
    // Ahora hay dos items de cada material con niveles:
    //   - la CAPA (el nivel 1): se coloca como 1/8 y crece clic a clic;
    //   - el BLOQUE (el entero): se coloca entero (ver seColocaEntero).
    // Un nivel n suelta n capas, lo haya puesto el jugador o el terreno
    // (PEDIDO: "quiero que cada nivel te de un bloque por su nivel, 1-8 pero
    // el 8 sera lo de que te da un bloque completo"). Y el nivel 8, el bloque
    // entero, suelta UN bloque entero.
    int capasQueSuelta = 0;          // 0: no era un nivel
    if (esNivelParcial(blockType)) {
        consumirNivelDelJugador(bx, by, bz);     // la celda se rompe: se olvida
        capasQueSuelta = nivelDe(blockType);
        blockType = bloqueBaseDe(blockType);
    }

    // Una celda de capas suelta la de ARRIBA: es la que se quita al picarla
    // (updateMining la pela por arriba y deja las de abajo en pie). Si algun
    // otro camino la borra entera, al menos suelta algo en vez de nada.
    if (esCeldaDeCapas(blockType)) blockType = materialArriba(blockType);

    // Un horno encendido se recoge APAGADO: el fuego no se lleva en el
    // inventario. Si no, al picarlo saldria un item "horno encendido" que al
    // colocarlo ya vendria ardiendo sin combustible.
    // (Y mire a donde mire: en el inventario solo hay un horno.)
    if (esHorno(blockType)) blockType = BLOCK_HORNO;

    // La tierra empapada se recoge SECA, por lo mismo: el agua que llevaba
    // dentro se queda en el suelo, no viaja en el inventario. (Es la segunda
    // tabla de drops del motor; la otra es getDroppedItem, y minar pasa por
    // las dos, asi que las dos tienen que saberlo.)
    if (estaMojado(blockType)) blockType = versionSeca(blockType);

    switch (blockType) {
        // Los palos caidos dan palos (tantos como se ven: ver getBlockDrops).
        case BLOCK_PALOS_SUELO:
            drops.push_back({BLOCK_STICK, 1, 1.0f});
            break;

        // ⭐ LOS GUIJARROS SUELTAN SU ITEM, NO EL BLOQUE
        //
        // El bloque del suelo es un monton de cantos 3D; el ITEM es el
        // dibujo plano que ya existia en Items/. Sin esto se recogia el
        // bloque, y en la mano se veia como un cubo deformado con la
        // textura del canto envuelta.
        case BLOCK_PEDAZO_PEDERNAL:
            // (el pedernal no tenia item propio: se le da el suyo)
            drops.push_back({BLOCK_PEDAZO_PEDERNAL, 1, 1.0f});
            break;
        case BLOCK_PEDAZO_OBSIDIANA:
            drops.push_back({BLOCK_PEDAZO_OBSIDIANA, 1, 1.0f});
            break;

        case BLOCK_PEDAZO_TIERRA:
            // Los terrones sueltos son POLVO DE TIERRA, que ya es un item
            // del juego y se usa en crafteos.
            drops.push_back({BLOCK_DIRT_POWDER, 1, 1.0f});
            break;

        case BLOCK_PEDAZO_COBRE:
            // El cobre crudo del suelo es el mismo item que sale de fundir.
            drops.push_back({BLOCK_RAW_COPPER, 1, 1.0f});
            break;

        // ====================================================================
        // ⭐ LOS MINERALES: SE LLEVA LOS CRISTALES QUE PICO
        // ====================================================================
        // La cantidad NO es fija: sale de los cristales que tenia ese bloque
        // (ver Cristal::LeyDelBloque). Un bloque con veta rica da mas que uno
        // con un cristal suelto, y la diferencia se VE antes de picar -- el
        // jugador puede elegir a que bloque dedicarle el pico.
        //
        // Antes esto era `1` siempre, asi que todos los bloques valian igual y
        // los cristales eran decoracion. Ahora significan algo.
        // ====================================================================
        // LOS MINERALES DE VETA: RETIRADOS
        // ====================================================================
        // Aqui estaban los drops de carbon, desecho, pirita, oro, plata,
        // hierro y diamante, con la cantidad calculada a partir de la ley del
        // bloque (Cristal::LeyDelBloque). Los siete bloques se eliminaron del
        // juego, asi que no hay nada que picar y el caso entero se va.
        //
        // ⚠️ LOS ITEMS QUE SOLTABAN SIGUEN EXISTIENDO: el carbon
        // (BLOCK_COAL_ITEM), el zinc y el cobre crudos (BLOCK_RAW_ZINC,
        // BLOCK_RAW_COPPER) y los cantos de hierro (BLOCK_PEDAZO_*). Lo que
        // desaparece es esta via de obtenerlos; los guijarros del suelo, que
        // son su otra fuente, no se han tocado.

        // ⭐ EL AGUAMIEL NO SE COGE CON LA MANO
        //
        // Es un LIQUIDO dentro del cajete del maguey: se raspa y se recoge
        // con un tazon, que es como se saca de verdad. Sin esto caia por el
        // `default` de mas abajo y romperlo a mano soltaba un item de
        // aguamiel, con lo que el tazon no servia para nada.
        //
        // Devolver el vector VACIO es lo correcto (no un drop de AIR): el
        // bucle que consume esto llama a spawnItem por cada entrada, y un
        // drop de aire spawnearia un item invisible.
        //
        // La ruta buena sigue viva y esta en placeBlock: con un tazon vacio
        // en la mano, apuntar al aguamiel lo recoge y vacia el cajete.
        case BLOCK_AGUAMIEL:
            break;

        // ⭐ LA PUNTA DEL MAGUEY NO SUELTA ESPINAS
        //
        // Capar la planta la ABRE para que mane; lo que se saca de ella es el
        // aguamiel, no material. Se cierra aqui ademas de en la ruta de
        // capado porque hay dos tablas de drops y minar pasa por las dos: si
        // solo se tapara una, las espinas seguirian saliendo por la otra.
        case BLOCK_MAGUEY_PUNTA:
        case BLOCK_MAGUEY_HUECO:
            break;

        // ====================================================================
        // ⭐⭐ EL NOPAL SOLO DA PENCAS. NUNCA OTRA COSA.
        // ====================================================================
        // PEDIDO: "que los nopales solo te den este item y nunca los otros,
        // pero aun te de tunas".
        //
        // EL PROBLEMA QUE ESTO CIERRA. Un nopal no es un bloque: es una
        // planta de varias piezas --la base que lo ancla al suelo (una por
        // tipo de terreno), el tallo, y los cladodios sueltos, dobles,
        // triples y en diagonal--. Al TALARLO se desprende entero, y cada
        // pieza pasaba por el `default` de aqui abajo, que suelta EL PROPIO
        // BLOQUE. Resultado: del nopal caian "tallo en pasto", "cladodio X2"
        // y demas piezas internas, que son andamiaje del generador y no
        // items que el jugador deba tener.
        //
        // `getDroppedItem` ya traducia todo eso a penca, pero NO cierra esta
        // puerta: es la SEGUNDA tabla de drops (ver PENDIENTES.md, "Dos
        // tablas de drops que no coinciden"), y el multiplicador por octavos
        // del final se aplica DESPUES, asi que una pieza con nivel parcial
        // soltaba varias copias de su propio ID.
        //
        // ⭐ EL ITEM ES BLOCK_NOPAL_FRUTO. PEDIDO (con captura): "que los
        // nopales solo suelten este item, solo ese y tunas". La captura es el
        // icono a rayas de FRUTO. Antes salian DOS items: CLADODIO de estos
        // casos y FRUTO del `default`. FRUTO es ademas el que alimenta la
        // cadena: colocado junto al agua se vuelve NOPAL_MOJADO.
        //
        // Aqui se decide de una vez: TODA pieza de nopal da PENCAS y solo
        // pencas. Y se aprovecha para que la cuenta sea la correcta --un
        // cladodio doble da DOS pencas y uno triple TRES--, que es lo que el
        // jugador ve en la planta.
        //
        // ⚠️ LA TUNA NO ENTRA AQUI, Y ES DELIBERADO. Es el FRUTO, no la
        // planta: cae por su propio camino (`esTuna` mas arriba y el bucle de
        // frutos laterales del minado) y se sigue recogiendo entera. Eso es
        // justo lo que se pidio conservar.
        //
        // (Y antes de la planta, el suelo:)
        // ⭐ EL PASTO SUELTA TIERRA. PEDIDO: "que los bloques de pasto no se
        // puedan conseguir asi de simple, que te de tierra". El pasto es
        // tierra con raices encima: al picarlo, las raices se quedan. (Si es
        // un nivel, sale en capas de tierra: ver al final.)
        case BLOCK_GRASS:
            drops.push_back({BLOCK_DIRT, 1, 1.0f});
            break;

        case BLOCK_NOPAL_BASE_PASTO:
        case BLOCK_NOPAL_BASE_TIERRA:
        case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA:
        case BLOCK_NOPAL_BASE_A_ARCILLA:
        case BLOCK_NOPAL_TALLO:
            // La base y el tallo son ANCLAJE, no cosecha: sueltan la PENCA
            // DE NOPAL, la que se vuelve a plantar. Solo esa: si soltaran
            // tambien Nopal de Castilla, plantar y arrancar la base al
            // instante seria una fuente infinita.
            drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});
            break;

        // Cada pieza de la planta suelta lo que se come (Nopal de Castilla)
        // y una PENCA DE NOPAL para plantar.
        case BLOCK_NOPAL_CLADODIO:
        case BLOCK_NOPAL_CLADODIO_DIAG:
            drops.push_back({BLOCK_NOPAL_FRUTO, 1, 1.0f});
            drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});
            break;

        // Dos y tres pencas juntas: sueltan las que se ven.
        case BLOCK_NOPAL_CLADODIO_X2:
        case BLOCK_NOPAL_CLADODIO_Z2:
            drops.push_back({BLOCK_NOPAL_FRUTO, 2, 1.0f});
            drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});
            break;

        case BLOCK_NOPAL_CLADODIO_X3:
        case BLOCK_NOPAL_CLADODIO_Z3:
            drops.push_back({BLOCK_NOPAL_FRUTO, 3, 1.0f});
            drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});
            break;

        // La penca colocada o generada se suelta a si misma. Con caso propio
        // para que quede claro que es EL item del nopal, no un descuido del
        // `default`.
        case BLOCK_NOPAL_FRUTO:
        case BLOCK_NOPAL_PUESTO:
            drops.push_back({BLOCK_NOPAL_FRUTO, 1, 1.0f});
            break;

        case BLOCK_MAGUEY_PUESTO:
            drops.push_back({BLOCK_IXTLE_HOJA, 1, 1.0f});
            break;
        case BLOCK_AGAVE_AZUL_PUESTO:
            drops.push_back({BLOCK_PENCA_AGAVE_AZUL, 1, 1.0f});
            break;
        // La penca de nopal posada devuelve la penca.
        case BLOCK_PENCA_NOPAL_PUESTA:
            drops.push_back({BLOCK_NOPAL_CLADODIO, 1, 1.0f});
            break;

        case BLOCK_TALLGRASS:
        case BLOCK_ORANGE_FLOWER:
            // VEGETACIÓN: no suelta NADA al romperse.
            // Se devuelve el vector vacío en lugar de un drop de BLOCK_AIR,
            // porque el bucle que consume esto llama a spawnItem() por cada
            // entrada y spawnearía un item invisible de tipo aire.
            //
            // (Existe otra función, getDroppedItem, que ya devolvía AIR para
            // estos bloques, pero NO es la que usa updateMining: el drop real
            // salía por el `default` de aquí abajo, así que la hierba sí
            // soltaba item.)
            break;

        default:
            // Todos los demás bloques dropean ellos mismos
            drops.push_back({blockType, 1, 1.0f});
            break;
    }

    // ========================================================================
    // ⭐⭐ Y AQUI SE MULTIPLICA POR LOS OCTAVOS
    // ========================================================================
    // Al FINAL y no en el `default`, a proposito: asi vale para TODOS los
    // caminos de arriba. Una capa de arena de nivel 4 suelta 4 arenas, y una
    // capa de un bloque que dropea otra cosa suelta 4 de esa otra cosa -- la
    // regla es "cuatro octavos de material dan cuatro veces lo que da uno", y
    // no depende de que suelte cada bloque.
    //
    // Si se hubiera puesto solo en el `default`, los bloques con drop propio
    // (los que sueltan pedernal, polvo de tierra, cobre...) habrian seguido
    // dando 1 al picarlos en capa, y la perdida de material volveria por esa
    // puerta.
    //
    // Lo que sale de un nivel sale como CAPAS (si el material las tiene): asi
    // al volver a ponerlo crece de octavo en octavo y no aparece un bloque
    // entero de la nada.
    // (La piedra labrada, el techo y los tablones no tienen capa: un nivel
    // suyo suelta uno entero.)
    if (capasQueSuelta > 0) {
        for (BlockDrop& d : drops) {
            if (!admiteNiveles(d.itemType) || vaSiempreEntero(d.itemType)) continue;
            d.count *= capasQueSuelta;
            if (!esNivelParcial(d.itemType)) d.itemType = conNivel(d.itemType, 1);
        }
    }
    return drops;
}

// Sistema de minado progresivo (como Minecraft)
// Las mallas del pecari, compartidas por el dibujo y por las heridas.
Fauna::CacheMallas& cacheFauna() {
    static Fauna::CacheMallas c;
    return c;
}

// ⭐ EL ATLAS DEL PECARI (2026-12-17). PEDIDO: "has que el pecari tenga este
// texture map" y "ahora anade otro, el Pecari de labios blancos". Uno por
// especie (0 collar, 1 labios blancos), de resourcepacks/Modelos/Animales/Pecari/
// (los genera tools/pecari/ConstruirPecari.ps1 desde las laminas). Se carga la
// primera vez que se dibuja un pecari de esa especie. DERIVADO: 1024x1024 RGBA =
// 4 MB, con mipmaps 5,3 MB por especie. 0 = no hay atlas (se dibuja con el color
// por vertice de antes). VOXELWORLD_PECARI_SIN_ATLAS=1 lo apaga (banco A/B).
GLuint texturaPecari(int especieAtlas) {
    static GLuint tex[2] = { 0, 0 };
    static bool intentado[2] = { false, false };
    const int e = especieAtlas == 1 ? 1 : 0;
    if (intentado[e]) return tex[e];
    intentado[e] = true;
    if (getenv("VOXELWORLD_PECARI_SIN_ATLAS")) return 0;
    const std::string ruta = gamePath(e == 1 ? "resourcepacks/Modelos/Animales/Pecari/pecari_labios_blancos_atlas.png"
                                             : "resourcepacks/Modelos/Animales/Pecari/pecari_collar_atlas.png");
    int w = 0, h = 0, c = 0;
    // La UV de PecariTextura.h tiene v hacia ABAJO, como la imagen: sin voltear.
    // Con el setter DEL HILO: el cesped 3D (al cargar el mundo) deja puesto
    // stbi_set_flip_vertically_on_load_thread(1) en este hilo, y en stb_image
    // eso manda sobre el global para siempre. MEDIDO (2026-12-21, volcado del
    // nivel 0 con glGetTexImage): con el setter global el atlas subia VOLTEADO y
    // cada UV caia en otra isla (el animal salia gris oscuro liso, sin collar ni
    // hocico). Mismo patron que el cesped: 0 para cargar y se deja en 1.
    // (Ahora con StbVolteo::cargar, que hace eso mismo: ver render/StbVolteo.h.)
    unsigned char* px = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, 4, false);
    if (!px) {
        std::cout << "[Pecari] No se pudo cargar el atlas " << ruta << std::endl;
        return 0;
    }
    // ⭐ LA LAMINA, ACLARADA ANTES DE SUBIRLA (2026-12-22). PEDIDO: "mejora la
    // calidad" (se veian casi negros). Ver GAMMA_ATLAS_PECARI en PecariTextura.h:
    // la lamina pinta el lomo en 61/255 y GL_MODULATE no puede pasar de ahi.
    // VOXELWORLD_PECARI_GAMMA=g cambia la curva (banco A/B; 1 = sin aclarar).
    {
        static const float gamma = getenv("VOXELWORLD_PECARI_GAMMA")
                                 ? (float)atof(getenv("VOXELWORLD_PECARI_GAMMA"))
                                 : Fauna::GAMMA_ATLAS_PECARI;
        if (gamma > 0.05f && gamma < 4.0f)
            Fauna::AclararAtlasPecari(px, (size_t)w * (size_t)h, gamma);
    }
    glGenTextures(1, &tex[e]);
    glBindTexture(GL_TEXTURE_2D, tex[e]);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (Render::pglGenerateMipmap) Render::pglGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    Render::pglGenerateMipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE */);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F /* GL_CLAMP_TO_EDGE */);
    if (g_textureManager) g_textureManager->invalidateBindCache(tex[e]);
    stbi_image_free(px);
    std::cout << "[Pecari] Atlas " << ruta << " (" << w << "x" << h << ")" << std::endl;
    return tex[e];
}

// La textura de las heridas: una mancha oscura de bordes irregulares, hecha en
// codigo para no depender de un archivo.
GLuint texturaHerida() {
    static GLuint tex = 0;
    if (tex) return tex;
    constexpr int T = 64;
    std::vector<unsigned char> px(T * T * 4);
    for (int y = 0; y < T; ++y)
        for (int x = 0; x < T; ++x) {
            const float fx = (x + 0.5f) / T * 2.0f - 1.0f;
            const float fy = (y + 0.5f) / T * 2.0f - 1.0f;
            const float ang = std::atan2(fy, fx);
            // Borde que sube y baja: no es un circulo perfecto.
            const float borde = 0.62f + 0.12f * std::sin(ang * 5.0f + 1.3f) +
                                0.07f * std::sin(ang * 11.0f + 0.4f);
            const float r = std::sqrt(fx * fx + fy * fy) / borde;
            float a = 1.0f - (r - 0.75f) / 0.25f;
            a = a < 0 ? 0 : (a > 1 ? 1 : a);
            const float centro = 1.0f - (r < 1 ? r : 1);
            unsigned char* p = &px[(y * T + x) * 4];
            p[0] = (unsigned char)(70 + 40 * centro);   // rojo sangre, mas oscuro al borde
            p[1] = (unsigned char)(10 + 6 * centro);
            p[2] = (unsigned char)(12 + 6 * centro);
            p[3] = (unsigned char)(a * 225);
        }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, T, T, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return tex;
}
void updateMining(GameState* state, float deltaTime) {
    // ⭐ Romper un bloque es accion del jugador: su chunk adelanta a todo el
    // terreno nuevo que haya en cola de mallado. Ver AccionDelJugador.
    AccionDelJugador marcaUrgencia;

    Vec3 origin = ojoDelJugador(state->player);
    Vec3 direction = state->player.getForward();

    // Detectar qué bloque estamos mirando (como Minecraft Java: 5 bloques de alcance)
    RaycastResult result = raycastBlock(state->world, origin, direction, 5.0f);
    // ⭐ RECOGER DE LA COPA (FollajeArbol.h). PEDIDO: "que sean totalmente el
    // item de Hoja". Si lo primero que hay delante es follaje, el golpe es
    // para el: se arranca ese ramillete y suelta lo que se ve (Follaje3D::
    // botin, por getBlockDrops con posicion: hojas y un palo si tenia ramita).
    // Detras sigue lo de siempre: el rayo ya lo habia atravesado.
    if (result.copaDelante()) {
        result.hit = true;
        result.blockPos = result.follajePos;
        result.distance = result.follajeDist;
    }

    // Si NO estamos presionando click izquierdo, resetear minado
    if (!state->mouseLeftPressed) {
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
        state->golpeSoltado = true;   // al soltar, se rearma el golpe
        state->breakCooldown = 0.0f;  // y se puede romper de inmediato
        return;
    }

    // ========================================================================
    // ⭐ EL RITMO DE EXCAVADO EN CREATIVO
    // ========================================================================
    // PROBLEMA QUE ESTO CORRIGE: en creativo el tiempo de rotura es
    // practicamente cero, y este bucle NO tenia ningun freno entre bloque y
    // bloque. Mientras el boton siguiera pulsado se rompia UNO POR FRAME.
    //
    // Medido: a 130 FPS eran 130 bloques por segundo. Un roce del raton abria
    // un tunel de veinte bloques antes de poder reaccionar. Y ademas dependia
    // de la maquina -- el mismo gesto rompia el doble en un PC rapido que en
    // uno lento, porque el ritmo lo marcaba el framerate.
    //
    // La solucion NO es hacer el bloque mas lento de romper: es poner un
    // intervalo entre roturas. Asi el PRIMER clic sigue siendo instantaneo --
    // que es lo comodo de construir -- y mantenerlo pulsado excava a un ritmo
    // constante y seguible con la vista.
    //
    // 0.13 s -> ~7-8 bloques por segundo. Bastante mas rapido que picar en
    // supervivencia, pero se puede parar donde uno quiere.
    if (state->breakCooldown > 0.0f) {
        state->breakCooldown -= deltaTime;
        if (state->breakCooldown > 0.0f) {
            // Aun en espera: no se rompe nada este frame, pero se mantiene el
            // estado de minado para que el bloque siga resaltado.
            return;
        }
        state->breakCooldown = 0.0f;
    }

    // ========================================================================
    // ⭐ PEGARLE A UN ANIMAL
    // ========================================================================
    // Va ANTES que el minado: si hay un pecari entre el jugador y el bloque,
    // el golpe es para el animal. Lo contrario seria absurdo -- picar una
    // pared a traves de un jabali.
    //
    // ⚠️ UN GOLPE POR CLIC, no uno por frame.
    //
    // El minado es continuo a proposito (mantener pulsado pica el bloque),
    // pero un ataque no puede serlo: a 120 fps, mantener el boton medio
    // segundo darian 60 golpes y cualquier animal moriria al instante. Se
    // exige soltar el boton entre golpe y golpe, que es lo que hace
    // `golpeSoltado`.
    // ⭐ PEGARLE A UN COLIBRI (2026-12-17): un golpe lo mata (pesa 3-4 g) y
    // deja su cadaver. Despierto huye a 3-5 bloques, asi que casi solo se le
    // alcanza en torpor, que es cuando no responde (como en la realidad).
    if (state->golpeSoltado) {
        const float alcance = GameState::ALCANCE_GOLPE_FAUNA * opF(Opciones::ALCANCE_FAUNA) +
                              alcanceExtraDeArma(state->inventory.getSelectedBlock());
        const int ic = state->colibries.aveApuntada(origin.x, origin.y, origin.z,
                                                    direction.x, direction.y, direction.z, alcance);
        if (ic >= 0) {
            const Colibries::Ave& av = state->colibries.aves[(size_t)ic];
            const float dx = av.x - origin.x, dy = av.y - origin.y, dz = av.z - origin.z;
            const float dAve = std::sqrt(dx * dx + dy * dy + dz * dz);
            // No a traves de una pared.
            if (!(result.hit && result.distance < dAve)) {
                state->golpeSoltado = false;
                state->colibries.matarAve(ic, Colibries::C_JUGADOR);
                ++g_golpesAAnimal;
                g_estad.contar(Estadisticas::GOLPES_ANIMALES);
                g_estad.contar(Estadisticas::GOLPES);
                g_estad.contar(Estadisticas::ANIMALES_CAZADOS);
                state->isMining = false;
                state->miningProgress = 0.0f;
                return;
            }
        }
    }
    if (state->pecaries && state->golpeSoltado) {
        const int idTocado = state->pecaries->pecariApuntado(
            origin.x, origin.y, origin.z,
            direction.x, direction.y, direction.z,
            GameState::ALCANCE_GOLPE_FAUNA * opF(Opciones::ALCANCE_FAUNA) +
                alcanceExtraDeArma(state->inventory.getSelectedBlock()));

        if (idTocado >= 0) {
            state->golpeSoltado = false;   // consumido hasta que suelte

            // El daño sale de lo que lleve en la mano. Un hacha corta mucho
            // mas que un puño, que es lo que ya distingue el motor para los
            // bloques.
            const BlockType enMano = state->inventory.getSelectedBlock();
            const int dano = esArma(enMano)    ? danoDeArma(enMano)       // lanza o daga
                           : esHacha(enMano)   ? 6
                           : esPico(enMano)    ? 4
                           : esHerramientaGastable(enMano) ? 3
                                               : 2;   // a mano limpia
            // Las armas se gastan al herir (las herramientas, al picar).
            if (esArma(enMano)) state->inventory.gastarHerramienta(2);

            TerrainGen::WorldGeneratorAAA* gen = state->world.getWorldGen();
            AdaptadorMundoFauna adaptador(gen, &state->world);

            // La herida, donde toco el golpe. Va antes del dano: si lo mata,
            // pasa al cuerpo con todo lo demas.
            state->pecaries->marcarHerida(idTocado, origin.x, origin.y, origin.z,
                                          direction.x, direction.y, direction.z,
                                          cacheFauna());
            ++g_golpesAAnimal;     // el brazo elige golpe (ver el cuerpo)

            const bool murio = state->pecaries->recibirDano(
                idTocado, dano,
                state->player.position.x, state->player.position.z,
                adaptador);
            g_estad.contar(Estadisticas::GOLPES_ANIMALES);
            g_estad.contar(Estadisticas::GOLPES);
            g_estad.sumar(Estadisticas::DANO_ANIMALES, dano);
            if (murio) g_estad.contar(Estadisticas::ANIMALES_CAZADOS);

            // Un poco de eco: polvo donde se dio el golpe.
            state->particles.spawnBlockBreakParticles(
                origin + direction * 1.5f,
                murio ? BLOCK_DIRT : BLOCK_TALLGRASS);


            // No se pica nada este frame.
            state->isMining = false;
            state->miningProgress = 0.0f;
            return;
        }
    }

    // ⭐⭐⭐ NUEVO: Si no hay bloque frente a nosotros, intentar romper bloque sobre la cabeza
    if (!result.hit) {
        // Verificar bloque directamente encima de la cabeza del jugador
        Vec3 headPos = state->player.position;
        headPos.y += state->player.HEIGHT; // Posición de la cabeza

        int headBlockX = (int)floor(headPos.x);
        int headBlockY = (int)floor(headPos.y);
        int headBlockZ = (int)floor(headPos.z);

        BlockType headBlock = state->world.getBlock(headBlockX, headBlockY, headBlockZ);

        // Si hay un bloque sólido sobre la cabeza, permitir romperlo
        if (isBlockSolid(headBlock) && headBlock != BLOCK_BEDROCK) {
            // Crear un resultado "falso" para el bloque de la cabeza
            result.hit = true;
            result.blockPos = Vec3i(headBlockX, headBlockY, headBlockZ);
            result.distance = 0.5f;
            // (Aqui habia un std::cout que se escribia en CADA frame mientras
            // se picaba: la salida va sin bufer a un archivo, asi que eran
            // varias escrituras a disco por frame. Retirado.)
        } else {
            // No hay nada que romper
            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }
    }

    const BlockType celdaAntes = state->world.getBlock(
        result.blockPos.x, result.blockPos.y, result.blockPos.z);
    BlockType blockType = plantaSeca(celdaAntes);

    // ROMPER UNA PLANTA EN AGUA DEJA EL AGUA. Al salir, por el camino que sea:
    // este codigo tiene muchos `return` despues de quitar el bloque.
    struct DevolverAgua {
        GameState* state;
        Vec3i pos;
        BlockType antes;
        ~DevolverAgua() {
            if (!esPlantaEnAgua(antes)) return;
            if (state->world.getBlock(pos.x, pos.y, pos.z) != BLOCK_AIR) return;
            state->world.setBlock(pos.x, pos.y, pos.z, Compuesto::Agua::nuevo(
                (uint16_t)nivelDePlantaEnAgua(antes)));
            state->world.scheduleWaterUpdate(pos.x, pos.y, pos.z);
            state->world.notifyWaterRemoved(pos.x, pos.y, pos.z);
        }
    } devolverAgua{ state, result.blockPos, celdaAntes };

    // LOS PEDACITOS DEL SUELO NO SE PICAN: se recogen con F (ver
    // recogerPedazoMirado).
    if (seRecogeConF(blockType)) {
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
        return;
    }

    // Solo no minar aire (el agua no se puede romper según getBlockBreakTime)
    if (blockType == BLOCK_AIR) {
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
        return;
    }

    // No minar bloques irrompibles (bedrock y agua según getBlockBreakTime)
    float checkBreakTime = getBlockBreakTime(blockType);
    if (checkBreakTime >= 999.0f) {
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
        return;
    }

    // Si cambiamos de bloque, resetear progreso
    if (state->isMining && (result.blockPos.x != state->miningBlockPos.x ||
                            result.blockPos.y != state->miningBlockPos.y ||
                            result.blockPos.z != state->miningBlockPos.z)) {
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
    }

    // Iniciar minado de nuevo bloque
    if (!state->isMining) {
        state->isMining = true;
        state->miningBlockPos = result.blockPos;
        state->miningProgress = 0.0f;
    }

    // Incrementar progreso según el tiempo de rotura del bloque.
    // ⭐ Depende del MODO DE JUEGO: en supervivencia el tronco tarda 8 min
    // (romper madera a mano debe ser inviable); en creativo, lo normal.
    // ⭐ Y de la HERRAMIENTA que se lleve: el hacha tumba lo orgánico en 1 s,
    // el pico rompe la roca en 1,5 s, y cada una tarda 13 min fuera de lo
    // suyo.
    const BlockType herramienta = state->inventory.getSelectedBlock();
    float breakTime = getBlockBreakTimeForMode(blockType,
                                               state->currentGameMode,
                                               herramienta);
    // Las herramientas de cobre, un 30 % mas deprisa en lo suyo (lo que tarda
    // segundos; lo que la herramienta no sabe hacer sigue costando minutos).
    if (breakTime < 30.0f) {
        // MINADO > VENTAJA DEL METAL: lo que se acortan los tiempos con cobre
        // o hierro (al 0 % el metal pica como la piedra; al 200 %, el doble).
        const float ventaja = 1.0f - ritmoDeHerramienta(herramienta);
        breakTime *= (std::max)(0.05f, 1.0f - ventaja * opF(Opciones::COBRE_RAPIDEZ));
    }
    // MINADO > RAPIDEZ AL PICAR.
    breakTime /= opF(Opciones::VELOCIDAD_MINADO);

    // Si el bloque es instantáneo (TALLGRASS) o muy rápido
    if (breakTime < 0.1f) {
        state->miningProgress = 1.0f;
    } else {
        state->miningProgress += deltaTime / breakTime;

        // ⭐ CADA GOLPE SUENA, con el material y la voz del bloque. Uno cada
        // 0,24 s mientras se pica (el ritmo del brazo), y el primero nada mas
        // empezar.
        {
            static double ultimoGolpe = -1e9;
            static Vec3i celdaGolpeada(-999999, -999999, -999999);
            const double ahoraG = glfwGetTime();
            const bool otraCelda = celdaGolpeada.x != result.blockPos.x || celdaGolpeada.y != result.blockPos.y ||
                                   celdaGolpeada.z != result.blockPos.z;
            if (otraCelda || ahoraG - ultimoGolpe >= 0.24) {
                ultimoGolpe = ahoraG;
                celdaGolpeada = result.blockPos;
                sonarBloque(Audio::GestoBloque::GOLPEAR, blockType, 0.50f);
            }
        }

        // PARTÍCULAS PROGRESIVAS mientras se mina
        state->miningParticleTimer += deltaTime;
        if (state->miningParticleTimer >= 0.1f) {  // Cada 0.1 segundos
            state->particles.spawnMiningParticles(
                Vec3(result.blockPos.x, result.blockPos.y, result.blockPos.z),
                blockType
            );
            state->miningParticleTimer = 0.0f;
        }
    }

    // Si completamos el minado, romper el bloque
    if (state->miningProgress >= 1.0f) {
        sonarBloque(Audio::GestoBloque::ROMPER, blockType, 0.80f);       // se rompe: mas cuerpo y escombro
        // ⭐ CASILLA CON COSAS JUNTAS: se quita lo ULTIMO que se junto (lo de
        // encima del monton) y lo demas se queda. El bloque de la casilla
        // solo se rompe cuando ya no tiene nada juntado.
        if (g_celdasJuntas.tiene(result.blockPos.x, result.blockPos.y, result.blockPos.z)) {
            const CeldasJuntas::Junto j = g_celdasJuntas.quitarUltimo(
                result.blockPos.x, result.blockPos.y, result.blockPos.z);
            if (state->currentGameMode != 1 && j.tipo != BLOCK_AIR) {
                const Vec3 cae(result.blockPos.x + 0.5f, result.blockPos.y + 0.5f, result.blockPos.z + 0.5f);
                if (Formas::esPieza(j.tipo)) {
                    state->spawnItem(cae, Formas::alRecoger(j.tipo));
                } else {
                    for (const auto& d : getBlockDrops(j.tipo)) {
                        if (d.chance < 1.0f) continue;
                        for (int n = 0; n < d.count; ++n) state->spawnItem(cae, d.itemType);
                    }
                }
            }
            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }
        // ⭐ ARMA EL FRENO PARA EL SIGUIENTE BLOQUE (solo en creativo).
        //
        // En supervivencia no hace falta: el propio tiempo de rotura del
        // material ya marca el ritmo. En creativo ese tiempo es casi cero, asi
        // que sin esto se romperia un bloque por frame (ver la nota de arriba).
        if (state->currentGameMode == 1) {
            state->breakCooldown = 0.13f;
        }

        // ⭐ LA HERRAMIENTA SE GASTA CON CADA BLOQUE DE LO SUYO
        //
        // Solo gasta si el bloque es de su terreno: el hacha con lo orgánico,
        // el pico con la roca (ver desgasteHerramienta). Romper lo que no le
        // toca no le quita vida -- ya se paga con los 13 minutos.
        // Sin herramienta en la mano, esto no hace nada.
        if (state->inventory.gastarHerramienta(
                desgasteHerramienta(herramienta, Formas::esPieza(blockType)
                                                     ? Formas::materialBloque(blockType) : blockType))) {
            std::cout << "La herramienta se ha roto" << std::endl;
        }

        int bx = result.blockPos.x;
        int by = result.blockPos.y;
        int bz = result.blockPos.z;

        // ⭐ MEJORADO: Si es agua, notificar remoción
        if (esAguaCualquiera(blockType)) {
            state->world.notifyWaterRemoved(bx, by, bz);
        }
        // ⭐ Igual para la lava: al abrir un hueco, la lava vecina debe fluir.
        state->world.notifyLavaRemoved(bx, by, bz);

        // ================================================================
        // CELDA COMPARTIDA: SE ROMPE SOLO LA PIEZA QUE SE MIRA
        // ================================================================
        // Aqui hay dos bloques en el mismo voxel. El raycast ya decidio cual
        // esta mirando el jugador (result.piezaSegunda), asi que se quita esa
        // y la OTRA se queda en pie: la celda no se vacia, solo deja de estar
        // compartida.
        //
        // Es la propiedad que se pidio: dos bloques juntos en un mismo
        // espacio, pero seleccionables -- y rompibles -- por separado.
        // ====================================================================
        // ROMPER UN BLOQUE COMPUESTO: SE VA LO QUE SE MIRA
        // ====================================================================
        // Golpear las PUNTAS arranca una y la planta se queda; golpear el
        // CUERPO se lleva la planta entera. El FLUIDO no se rompe nunca: es
        // liquido, solo sale con un recipiente.
        //
        // Es la misma regla que las celdas compartidas, pero por COMPONENTE:
        // el raycast ya dijo cual se estaba mirando (result.piezaIndice).
        // ================================================================
        // ⭐ UN CRISTAL DE MINERAL: DA MAS CUANTO MAS GRANDE
        // ⚠️ VA ANTES DE LA RAMA DE LOS COMPUESTOS. Un cristal ES un bloque
        // compuesto, y esa rama (la de las plantas) se lo llevaba primero: lo
        // quitaba sin soltar nada. Por eso "los minerales no sueltan sus items".
        // ================================================================
        // PEDIDO: "puedes romper cada cristal por separado y dependiendo de
        // que tan pequeno o grande te dara diferente cantidad del mineral".
        // La piedra que lo sostiene no se toca.
        if (Mineral::esCristal(blockType)) {
            contarMinado(state, blockType, bx, by, bz);
            const Vec3 posCristal(bx + 0.5f, by + 0.5f, bz + 0.5f);
            for (int i = 0; i < Mineral::cuantoDa(blockType); ++i)
                state->spawnItem(posCristal, Mineral::itemDe(Mineral::especieDe(blockType)));
            state->world.setBlock(bx, by, bz, BLOCK_AIR);
            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }

        if (Compuesto::esCompuesto(blockType)) {
            const int comp = result.piezaIndice;

            // El jugo aguanta los golpes: no pasa nada.
            if (!Compuesto::componenteRompible(blockType, comp)) {
                state->isMining = false;
                state->miningProgress = 0.0f;
                state->miningParticleTimer = 0.0f;
                return;
            }

            const Vec3 pos(bx + 0.5f, by + 0.5f, bz + 0.5f);

            // ⭐ SOLO EL PULQUERO TIENE PUNTAS QUE ARRANCAR.
            //
            // BUG: "cuando rompo una variante del maguey, aparece el maguey
            // normal de la nada y la hitbox de la otra especie se pone
            // arriba". Esta rama arranca una punta y deja la planta, y lo hace
            // con las funciones del PULQUERO (Maguey::conPuntas), que escriben
            // el bloque como FAM_MAGUEY. Entraba cualquier compuesto cuya
            // pieza golpeada fuera el "adorno" -- la punta de un espadin, de
            // un salmiana, de un tequilana --, asi que la celda golpeada se
            // convertia en un maguey pulquero y el resto de la planta de la
            // otra especie se quedaba encima, suelto.
            //
            // Ahora solo entra el pulquero. En las demas especies, golpear la
            // punta es golpear la planta: cae entera, como al darle al cuerpo.
            if (Compuesto::familiaDe(blockType) == Compuesto::FAM_MAGUEY &&
                Compuesto::componenteN(blockType, comp) ==
                Compuesto::COMP_ADORNO) {
                // Una punta: se arranca UNA y la planta sigue en pie.
                namespace M = Compuesto::Maguey;
                const uint16_t p = M::puntasDe(blockType);
                if (p > 0) {
                    BlockType nuevo = M::conPuntas(blockType,
                                                   (uint16_t)(p - 1));

                    // ⭐ ARRANCAR LA PUNTA SUELTA EL AGUAMIEL ACUMULADO
                    //
                    // Cortar una penca de un maguey cargado lo desangra: el
                    // jugo sale por el corte. Es una forma tosca de sacarlo
                    // -- mas vale ordeñarlo con el tazon, que no gasta la
                    // planta -- pero funciona, y es lo que pasaria de verdad.
                    //
                    // Se entrega en TAZONES DE PINO. Un liquido suelto no se
                    // puede llevar en el inventario: BLOCK_AGUAMIEL existe
                    // como bloque del mundo, no como objeto, y spawnearlo
                    // daria un item que getDroppedItem descarta -- o sea,
                    // nada. El tazon es el envase que el juego ya usa para
                    // esto en la via buena.
                    const uint16_t jugoQueTenia = M::aguamielDe(blockType);
                    if (jugoQueTenia >= M::AGUAMIEL_PARA_TAZON) {
                        // Solo si habia bastante para llenar algo. Un fondo de
                        // jugo se pierde en el corte, que es lo justo: la via
                        // tosca desperdicia.
                        state->spawnItem(pos, BLOCK_TAZON_PINO_AGUAMIEL);
                        nuevo = M::vaciado(nuevo);   // se ha derramado
                    } else if (jugoQueTenia > 0) {
                        // Poco jugo: se pierde entero al cortar.
                        nuevo = M::vaciado(nuevo);
                    }

                    state->world.setBlock(bx, by, bz, nuevo);

                    // ⭐ EL MAGUEY NO DA ESPINAS.
                    //
                    // Arrancarle una pua se ve en el modelo (la penca pierde
                    // su remate), pero no entrega nada al inventario. Las
                    // espinas de nopal siguen saliendo del NOPAL, que es de
                    // donde vienen: son dos plantas distintas y mezclarlas
                    // hacia que el maguey fuese una fuente facil de un
                    // material que no es suyo.
                }
                state->isMining = false;
                state->miningProgress = 0.0f;
                state->miningParticleTimer = 0.0f;
                return;
            }

            // El cuerpo: cae la planta entera.
            //
            // ⭐ Y NO SUELTA ESPINAS. Antes daba una por cada pua que le
            // quedara -- hasta seis de golpe -- lo que convertia al maguey en
            // la forma mas comoda de conseguir espinas de NOPAL, que es otra
            // planta. Ahora la mata cae sin dejar material de espinas.

            // ================================================================
            // ⭐ LA COSECHA: PENCAS DE MAGUEY, SEGUN EL FILO Y EL TAMAÑO
            // ================================================================
            // Tumbar un maguey a mano no deja nada aprovechable: las pencas son
            // fibrosas y correosas, y arrancarlas a tirones las destroza. Con
            // FILO -- hacha de piedra o de pedernal afilado -- se cortan
            // limpias y se las lleva uno.
            //
            // Es la misma regla que ya rige el ixtle en el campo: la penca se
            // corta, no se arranca. Y encaja con como funciona ya el motor,
            // donde la herramienta decide si un bloque entrega material
            // (esOrganicoParaHacha / esRocaParaPico).
            //
            // CUANTAS. Salen de la ETAPA, porque una mata da lo que tiene: un
            // brote a ras de suelo no tiene pencas que valgan y un ejemplar
            // hecho tiene la roseta llena. El reparto sigue las celdas que
            // ocupa la planta, que es la medida de tamaño que ya usa todo el
            // motor (mesher, hitbox y seleccion leen de ahi):
            //
            //     BROTE      1 celda    -> 1 penca
            //     JOVEN      2 celdas   -> 2
            //     ADULTO     3 celdas   -> 3
            //     MADURO     4 celdas   -> 4
            //     PRODUCTOR  4 celdas   -> 4
            //
            // O sea de 1 a 4 segun el tamaño, que es justo lo que se pide.
            //
            // Las dos hachas dan lo MISMO. La de pedernal ya se distingue por
            // donde importa -- aguanta 390 bloques frente a 250 y es la unica
            // que puede con la punta del maguey -- y hacerla ademas mas
            // productiva la volveria obligatoria en vez de preferible.
            //
            // ⚠️ CADA FAMILIA DA LO SUYO.
            //
            // Esta rama se ejecuta para CUALQUIER bloque compuesto, no solo
            // para el maguey. Antes aplicaba las medidas del pulquero a todo,
            // asi que un agave azul se cosechaba con las etapas de otra planta
            // -- que por casualidad no reventaba, porque los dos usan campos
            // del mismo ancho, pero daba el numero equivocado.
            //
            // Ahora se pregunta por la familia, que es el dato real.
            // ⭐ UNA LASCA DE PIEDRA TAMBIEN COSECHA.
            //
            // Sin esto, permitir que el pedazo de piedra CORTE el maguey (ver
            // getBlockBreakTimeForMode) no habria servido de nada: la planta
            // caia y no soltaba una sola penca, que es justo lo que se va a
            // buscar. Cortar sin cosechar es peor que no poder cortar.
            //
            // Es el mismo criterio que el tiempo de rotura: lo que tiene filo
            // sirve, la mano no. Un agave se ha jimado con lasca desde mucho
            // antes de que existiera el metal.
            // ⭐ UNA FLOR SE CORTA CON LA MANO. Si ya abrio da su flor, y dos
            // si esta del todo abierta: con una se queda uno y la otra se
            // vuelve a plantar. Antes de florecer no da nada.
            if (Compuesto::Flor::esFlor(blockType)) {
                namespace FL = Compuesto::Flor;
                const int cuantas = FL::etapaDe(blockType) >= FL::ABIERTA ? 2
                                  : (FL::etapaDe(blockType) >= FL::JOVEN ? 1 : 0);
                for (int i = 0; i < cuantas; ++i)
                    state->spawnItem(pos, itemDeFlor((int)FL::especieDe(blockType)));
            }

            const bool tieneFilo = esHacha(herramienta) ||
                                   herramienta == BLOCK_PEDAZO_PIEDRA ||
                                   herramienta == BLOCK_PEDAZO_PEDERNAL || herramienta == BLOCK_OBSIDIANA_AFILADA || esDaga(herramienta) ||
                                   herramienta == BLOCK_PEDAZO_CALIZA;

            if (tieneFilo) {
                const Compuesto::Familia fam = Compuesto::familiaDe(blockType);

                if (fam == Compuesto::FAM_MAGUEY) {
                    namespace M = Compuesto::Maguey;
                    const int pencas = M::celdasDeEtapa(M::etapaDe(blockType));
                    for (int i = 0; i < pencas; ++i)
                        state->spawnItem(pos, BLOCK_IXTLE_HOJA);

                } else if (fam == Compuesto::FAM_AGAVE_AZUL) {
                    // ⭐ EL TEQUILANA DA SU PROPIA PENCA.
                    //
                    // Item distinto del pulquero a proposito: son dos plantas
                    // distintas y se ven distintas (azul plateado mate frente
                    // a verde). Compartir item borraria la diferencia.
                    //
                    // La cantidad sale de las celdas que ocupa la ROSETA, la
                    // misma regla que el pulquero. Se usa celdasDeEtapa y no
                    // celdasDe porque esta ultima suma el quiote, y un tallo
                    // floral de 5 m no son cinco pencas mas: la hoja esta en
                    // la roseta.
                    namespace AG = Compuesto::AgaveAzul;
                    if (AG::faseDe(blockType) == AG::PINA) {
                        // Ya jimada: las pencas se cortaron en su momento, lo
                        // que queda es el corazon. No da hoja.
                    } else {
                        const int pencas =
                            AG::celdasDeEtapa(AG::etapaDe(blockType));
                        for (int i = 0; i < pencas; ++i)
                            state->spawnItem(pos, BLOCK_PENCA_AGAVE_AZUL);
                    }
                } else if (fam == Compuesto::FAM_FORMA) {
                    state->spawnItem(pos, Formas::alRecoger(blockType));
                } else if (Compuesto::AgaveRigido::esRigido(fam)) {
                    // ⭐ CADA MAGUEY DA SU PENCA. PEDIDO: "que cada maguey
                    // tenga su item". Antes el espadin, el salmiana y los
                    // demas soltaban todos la penca del pulquero; ahora cada
                    // especie suelta la suya (la misma hoja con la que se
                    // dibuja la planta: Compuesto::AgaveRigido::formaDe).
                    // Tantas como celdas llena la mata, y una mas si esta
                    // hecha (el salmiana grande, hasta cinco).
                    const uint16_t et = Compuesto::AgaveAzul::etapaDe(blockType);
                    const int pencas = Compuesto::AgaveRigido::celdasDeEtapa(fam, et) +
                                       (et >= Compuesto::AgaveAzul::HECHA ? 1 : 0);
                    const BlockType suPenca = Compuesto::AgaveRigido::formaDe(fam).penca;
                    for (int i = 0; i < pencas; ++i)
                        state->spawnItem(pos, suPenca);
                } else if (fam == Compuesto::FAM_AGAVE_ABISAII) {
                    // El abisaii no soltaba nada. Da su hoja, como los demas.
                    namespace AB = Compuesto::AgaveAbisaii;
                    const int pencas = AB::celdasDeEtapa(AB::etapaDe(blockType));
                    for (int i = 0; i < pencas; ++i)
                        state->spawnItem(pos, BLOCK_AGAVE_ABISAII_PENCA);
                }
            }

            // ⭐ CAE LA PLANTA ENTERA, NO SOLO LA CELDA GOLPEADA.
            //
            // Un maguey grande ocupa varias celdas. Si se borrase solo la que
            // recibio el hachazo, el resto quedaria FLOTANDO -- trozos de
            // planta colgados en el aire sin nada debajo.
            //
            // Se busca la base (bajando mientras siga siendo el mismo maguey)
            // y desde ahi se limpian todas sus celdas hacia arriba.
            //
            // ⚠️ VALE PARA CUALQUIER FAMILIA, NO SOLO EL MAGUEY.
            //
            // Antes `mismaPlanta` exigia FAM_MAGUEY, asi que al talar un agave
            // azul solo se borraba la celda golpeada y el resto de la roseta
            // -- y su quiote de 5 m -- se quedaba FLOTANDO en el aire. El
            // sintoma es el mismo que el bug que esto vino a corregir, solo
            // que en la otra planta.
            //
            // Se compara por FAMILIA y por SEGMENTO en vez de por los campos
            // concretos de una especie: dos celdas son de la misma planta si
            // son de la misma familia y forman una columna de segmentos
            // consecutivos. Eso vale para todas las familias presentes y para
            // las que vengan.
            {
                const Compuesto::Familia famPlanta =
                    Compuesto::familiaDe(blockType);

                auto mismaFamilia = [&](int yy) {
                    const BlockType b = state->world.getBlock(bx, yy, bz);
                    return Compuesto::esCompuesto(b) &&
                           Compuesto::familiaDe(b) == famPlanta;
                };

                // El segmento de una celda, sea de la familia que sea: los dos
                // lo guardan en su estado, aunque en campos distintos.
                auto segmentoDeCelda = [&](int yy) -> int {
                    const BlockType b = state->world.getBlock(bx, yy, bz);
                    if (!Compuesto::esCompuesto(b)) return -1;
                    if (Compuesto::familiaDe(b) == Compuesto::FAM_MAGUEY)
                        return (int)Compuesto::Maguey::segmentoDe(b);
                    if (Compuesto::AgaveRigido::esRigido(Compuesto::familiaDe(b)))
                        return (int)Compuesto::AgaveAzul::segmentoDe(b);
                    return 0;   // familias de una sola celda
                };

                // Bajar hasta la celda base (segmento 0).
                int baseY = by;
                while (baseY > 0 && mismaFamilia(baseY - 1) &&
                       segmentoDeCelda(baseY) > 0)
                    --baseY;

                // Y limpiar hacia arriba mientras siga siendo la misma planta:
                // misma familia y segmentos que suben de uno en uno. El tope
                // duro son 8 celdas, que es lo que cabe en el campo SEGMENTO.
                for (int dy = 0; dy < 8; ++dy) {
                    const int yy = baseY + dy;
                    if (!mismaFamilia(yy)) break;
                    if (segmentoDeCelda(yy) != dy) break;
                    state->world.setBlock(bx, yy, bz, BLOCK_AIR);
                }
            }
            state->world.setBlock(bx, by, bz, BLOCK_AIR);
            state->particles.spawnBlockBreakParticles(
                pos, Formas::esPieza(blockType) ? Formas::materialBloque(blockType) : BLOCK_IXTLE_HOJA);
            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }

        if (esCompartido(blockType)) {
            // ⭐ EL AGUAMIEL NO SE ROMPE NUNCA
            //
            // Es un LIQUIDO: darle golpes no hace nada. La unica forma de
            // sacarlo es recogerlo con un tazon (clic derecho), que es como
            // se hace de verdad.
            //
            // Solo se protege el LIQUIDO. El cajete que lo contiene si se
            // puede romper, y al romperlo se lleva el jugo con el: si los dos
            // fueran irrompibles, un maguey capado quedaria clavado en el
            // mundo para siempre sin manera de quitarlo.
            if (blockType == BLOCK_AGUAMIEL && result.piezaSegunda) {
                state->isMining = false;
                state->miningProgress = 0.0f;
                state->miningParticleTimer = 0.0f;
                return;
            }

            const BlockType rota = result.piezaSegunda
                                 ? piezaSegunda(blockType)
                                 : piezaPrimera(blockType);
            const BlockType queda = quitarPieza(blockType,
                                                result.piezaSegunda);

            contarMinado(state, rota, bx, by, bz);
            // Suelta el item de la pieza rota, no el de la celda entera.
            const Vec3 pos(bx + 0.5f, by + 0.5f, bz + 0.5f);
            for (const auto& d : getBlockDrops(rota)) {
                if (d.chance < 1.0f) continue;
                for (int i = 0; i < d.count; ++i)
                    state->spawnItem(pos, d.itemType);
            }

            state->world.setBlock(bx, by, bz, queda);

            // El resto del minado (drops de la celda, vegetacion sin
            // soporte...) no aplica: la celda sigue ocupada.
            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }

        // ================================================================
        // CELDA DE CAPAS: SE QUITA LA DE ARRIBA Y QUEDAN LAS DEMAS
        // ================================================================
        // Una celda de capas (mixta o pila) son varias capas apiladas. Al
        // picarla se retira SOLO la de arriba -- que es lo que se estaba
        // tocando -- y las de debajo se quedan como estaban, con su altura.
        //
        // Picar otra vez quita la siguiente, que es lo normal. Lo que queda se
        // vuelve a codificar con celdaDeCapas: de una pila de tres sale una
        // mixta, y de una mixta un nivel -- igual que antes.
        if (esCeldaDeCapas(blockType)) {
            Capas resto = capasDe(blockType);
            // La capa de arriba con lo que mide: suelta capas, no un bloque
            // entero (ver getBlockDrops).
            const BlockType relleno = resto.n > 0
                ? conNivel(resto.c[resto.n - 1].material, resto.c[resto.n - 1].octavos)
                : materialArriba(blockType);
            if (resto.n > 0) --resto.n;
            BlockType queda = celdaDeCapas(resto);
            if (queda == BLOCK_AIR && resto.n > 0)
                queda = conNivel(resto.c[0].material, resto.c[0].octavos);

            const Vec3 pos(bx + 0.5f, by + 0.5f, bz + 0.5f);
            // Se pasa la posicion: el relleno de una celda mixta puede ser un
            // nivel parcial, y de la posicion depende saber si lo apilo el
            // jugador (ver g_nivelesDelJugador).
            contarMinado(state, relleno, bx, by, bz);
            for (const auto& d : getBlockDrops(relleno, bx, by, bz)) {
                if (d.chance < 1.0f) continue;
                for (int i = 0; i < d.count; ++i)
                    state->spawnItem(pos, d.itemType);
            }

            state->world.setBlock(bx, by, bz, queda);

            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }

        // ====================================================================
        // ⭐ CAPAR EL MAGUEY: LA PUNTA NO DESAPARECE, QUEDA HUECA
        // ====================================================================
        // Cortar la punta de un maguey maduro no la borra del mundo: deja el
        // tocon abierto, que es el "cajete" donde se junta el aguamiel. Es
        // exactamente como se hace el pulque -- se capa la planta y el hueco
        // recoge lo que mana.
        //
        // ⭐ CAPAR NO SUELTA NADA.
        //
        // Antes daba 4 espinas. Se quitan a proposito: capar un maguey no es
        // cosecharlo, es ABRIRLO para que mane. Lo que se saca de la planta es
        // el aguamiel, y darle ademas un puñado de espinas convertia el
        // capado en una fuente de material gratis.
        //
        // El hueco queda apuntado para que empiece a manar a los 10 minutos.
        if (blockType == BLOCK_MAGUEY_PUNTA) {
            const Vec3 pos(bx + 0.5f, by + 0.5f, bz + 0.5f);

            state->world.setBlock(bx, by, bz, BLOCK_MAGUEY_HUECO);

            // ⭐ SOLO 1 DE CADA 4 MAGUEYES MADUROS DA AGUAMIEL
            //
            // No todas las plantas sirven: un maguey se capa cuando esta en
            // su punto, y muchos no lo estan. Asi capar deja de ser un
            // tramite y hay que buscar el bueno.
            //
            // El dado sale del HASH DE LA POSICION, no de rand(): asi un
            // maguey concreto da aguamiel o no de forma FIJA. Con rand() el
            // jugador podria volver a capar hasta que le tocara, y ademas dos
            // partidas con la misma semilla darian mundos distintos.
            //
            // El que no da nada queda igualmente hueco (se ve capado), pero
            // nunca se apunta en g_magueyesManando, asi que no mana jamas.
            {
                unsigned h = (unsigned)(bx * 73856093)
                           ^ (unsigned)(by * 19349663)
                           ^ (unsigned)(bz * 83492791);
                h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;

                if ((h % 100u) < 25u) {
                    g_magueyesManando.push_back({ bx, by, bz,
                                                  state->tiempoJugadoSegundos });
                }
            }

            state->particles.spawnBlockBreakParticles(pos, blockType);

            state->isMining = false;
            state->miningProgress = 0.0f;
            state->miningParticleTimer = 0.0f;
            return;
        }

        // Romper el bloque. Si tapaba un nivel, el nivel vuelve a verse (ver
        // g_nivelesCubiertos); si no, la celda queda vacia.
        state->world.setBlock(bx, by, bz,
                              g_nivelesCubiertos.destapar(bx, by, bz, celdaAntes));

        // ⭐ LO QUE HABIA ENCIMA SE CAE
        //
        // Al quitar este bloque, el de arriba (y los de los lados, si eran un
        // saliente) se quedan sin apoyo. Se sueltan y caen con su fisica.
        // Si al posarse dejan a otro colgando, ese cae en el siguiente
        // aterrizaje: el derrumbe se propaga solo.
        // ⭐ POR DONDE LE HAS PEGADO: el arbol caera al lado contrario.
        //
        // Se toma la direccion en que MIRA el jugador y se queda con el eje
        // dominante, porque al recolocar los bloques solo hay cuatro rumbos
        // posibles en una rejilla de voxeles.
        {
            const Vec3 mira = state->player.getForward();
            if (fabsf(mira.x) >= fabsf(mira.z)) {
                g_golpeDirX = (mira.x >= 0.0f) ? 1 : -1;
                g_golpeDirZ = 0;
            } else {
                g_golpeDirX = 0;
                g_golpeDirZ = (mira.z >= 0.0f) ? 1 : -1;
            }
        }

        revisarSoporte(state->world, bx, by, bz);

        // ⭐ VEGETACIÓN SIN SOPORTE
        // Un sprite en cruz necesita un bloque debajo. Al romper el soporte,
        // la planta quedaría flotando en el aire, así que se retira también.
        //
        // BUG QUE ESTO CORRIGE: antes solo se miraba UN bloque hacia arriba y
        // se borraba sin mas. Con tres cladodios apilados, al romper el de
        // abajo el segundo desaparecia SIN SOLTAR NADA y el tercero se quedaba
        // flotando. Lo mismo con pencas y tunas.
        //
        // Ahora se recorre la columna entera hacia arriba, y cada pieza que se
        // queda sin soporte SUELTA SU ITEM antes de irse. La hierba sigue sin
        // soltar nada, porque getBlockDrops ya devuelve vacio para ella: la
        // diferencia la marca el propio bloque, no este bucle.
        // Las tunas pegadas al bloque que se acaba de romper: si era una penca
        // o un cladodio, sus frutos laterales se quedan sin soporte.
        if (isCrossSprite(blockType)) {
            static const int LAT[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
            for (int k = 0; k < 4; ++k) {
                const int tx = bx + LAT[k][0], tz = bz + LAT[k][1];
                const BlockType lat = state->world.getBlock(tx, by, tz);
                if (!esTuna(lat)) continue;

                const Vec3 pt(tx + 0.5f, by + 0.5f, tz + 0.5f);
                for (const auto& d : getBlockDrops(lat)) {
                    if (d.chance < 1.0f) continue;
                    for (int i = 0; i < d.count; ++i)
                        state->spawnItem(pt, d.itemType);
                }
                state->world.setBlock(tx, by, tz, BLOCK_AIR);
            }
        }

        // ================================================================
        // LA MATA DE IXTLE SE ROMPE ENTERA
        // ================================================================
        // Las hojas de arriba y las de abajo son la MISMA planta: la roseta
        // se dibuja de una pieza y sus hojas se cruzan y se apoyan unas en
        // otras. Por eso romper la de abajo se lleva tambien la punta, como
        // si fuesen un solo bloque.
        //
        // No sirve el bucle de "vegetacion sin soporte" que hay debajo: ese
        // se para en el primer hueco de AIRE, y la punta de la mata esta
        // varios bloques mas arriba con aire en medio (los bloques centrales
        // se dejan vacios a proposito, porque la hoja ya pasa dibujada por
        // ahi). Asi que la mata se recorre aparte, saltando esos huecos.
        if (esIxtleHoja(blockType) || esCompartido(blockType)) {
            // Alto maximo de una mata: la enorme llega a ~4 bloques.
            constexpr int ALTO_MATA = 5;
            for (int ny = by + 1; ny <= by + ALTO_MATA &&
                                  ny < CHUNK_HEIGHT; ++ny) {
                const BlockType arriba = state->world.getBlock(bx, ny, bz);
                if (!esIxtle(arriba)) continue;   // hueco: la hoja pasa por ahi

                const Vec3 pos(bx + 0.5f, ny + 0.5f, bz + 0.5f);
                for (const auto& d : getBlockDrops(arriba)) {
                    if (d.chance < 1.0f) continue;
                    for (int i = 0; i < d.count; ++i)
                        state->spawnItem(pos, d.itemType);
                }
                state->world.setBlock(bx, ny, bz, BLOCK_AIR);
            }
        }

        for (int ny = by + 1; ny < CHUNK_HEIGHT; ++ny) {
            const BlockType arriba = state->world.getBlock(bx, ny, bz);
            if (!isCrossSprite(arriba)) break;   // fin de la cadena

            // Antes de quitarla, se sueltan sus drops en su propia posicion.
            const Vec3 posCaida(bx + 0.5f, ny + 0.5f, bz + 0.5f);

            // ⭐ LOS BLOQUES COMPUESTOS SUELTAN LO SUYO
            //
            // BUG QUE ESTO CORRIGE: al romper el suelo bajo un maguey, este
            // bucle lo borraba con setBlock(AIR) SIN SOLTAR NADA -- la planta
            // desaparecia del mundo sin dejar rastro.
            //
            // La causa: getBlockDrops() devuelve vacio para los compuestos a
            // proposito, porque lo que sueltan depende de QUE COMPONENTE se
            // golpea, y eso solo lo sabe la ruta de rotura. Pero aqui no hay
            // golpe: la planta cae entera, asi que suelta lo que tuviera.
            // ⭐ EL MAGUEY NO DA ESPINAS DE NOPAL, TAMPOCO AL CAER.
            //
            // Aqui soltaba una espina de nopal por cada pua que le quedara,
            // asi que bastaba con romper el suelo bajo un maguey grande para
            // sacar hasta seis espinas de golpe -- la via mas comoda del juego
            // para un material que NO es suyo: las espinas de nopal salen del
            // NOPAL, al limpiar la penca (ver g_tirasDesbabando).
            //
            // Es la misma regla que ya cumple la rotura a golpes ("EL MAGUEY
            // NO DA ESPINAS", en la ruta de mineria): esta era la puerta
            // trasera que se habia quedado abierta.
            //
            // La planta cae sin soltar nada. No se pone `continue`: el
            // setBlock(AIR) de abajo tiene que ejecutarse igual para que la
            // mata no quede flotando.
            if (Compuesto::esCompuesto(arriba)) {
                // Sin drops: ni espinas, ni nada.
            } else {
                const std::vector<BlockDrop> caidos = getBlockDrops(arriba);
                for (const auto& d : caidos) {
                    if (d.chance < 1.0f) continue;
                    for (int i = 0; i < d.count; ++i)
                        state->spawnItem(posCaida, d.itemType);
                }
            }

            state->world.setBlock(bx, ny, bz, BLOCK_AIR);

            // Las TUNAS no siempre cuelgan encima: salen por las seis caras
            // de la penca. Al caer esta, las de los lados se quedarian
            // flotando, asi que se recogen tambien.
            static const int LADOS[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
            for (int k = 0; k < 4; ++k) {
                const int tx = bx + LADOS[k][0], tz = bz + LADOS[k][1];
                const BlockType lat = state->world.getBlock(tx, ny, tz);
                if (!esTuna(lat)) continue;

                const Vec3 pt(tx + 0.5f, ny + 0.5f, tz + 0.5f);
                for (const auto& d : getBlockDrops(lat)) {
                    if (d.chance < 1.0f) continue;
                    for (int i = 0; i < d.count; ++i)
                        state->spawnItem(pt, d.itemType);
                }
                state->world.setBlock(tx, ny, tz, BLOCK_AIR);
            }
        }

        // ⭐ SISTEMA DE AGUA: Notificar agua adyacente para que fluya
        // Revisar los 6 bloques adyacentes
        int directions[6][3] = {{1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}};
        for (int d = 0; d < 6; d++) {
            int nx = bx + directions[d][0];
            int ny = by + directions[d][1];
            int nz = bz + directions[d][2];

            // Si hay agua adyacente, programar su actualización
            if (esAguaCualquiera(state->world.getBlock(nx, ny, nz))) {
                state->world.scheduleWaterUpdate(nx, ny, nz);
            }
        }

        // ⭐ SONIDO: Reproducir sonido de romper bloque

        // EXPLOSIÓN FINAL - Generar muchas partículas de rotura
        state->particles.spawnBlockBreakParticles(
            Vec3(result.blockPos.x, result.blockPos.y, result.blockPos.z),
            blockType
        );

        contarMinado(state, blockType, result.blockPos.x, result.blockPos.y, result.blockPos.z);
        // ⭐ SISTEMA DE DROPS: Spawnear items según el tipo de bloque
        Vec3 itemPos(result.blockPos.x + 0.5f, result.blockPos.y + 0.5f, result.blockPos.z + 0.5f);
        // ⭐ La hoja de un PINO, a veces, traia una pina.
        if (daPinas(blockType) && (rand() % 100) < PinasDePino::AL_ROMPER_DE_100)
            state->spawnItem(itemPos, BLOCK_PINA_PINO);
        // Se pasa la POSICION: los minerales la necesitan para saber cuantos
        // cristales tenia ese bloque, que es lo que decide cuanto sueltan.
        std::vector<BlockDrop> drops = getBlockDrops(
            blockType, result.blockPos.x, result.blockPos.y, result.blockPos.z);
        for (const auto& drop : drops) {
            // Verificar probabilidad de drop (siempre 100% por ahora)
            if (drop.chance >= 1.0f) {
                for (int i = 0; i < drop.count; i++) {
                    state->spawnItem(itemPos, drop.itemType);
                }
            }
        }

        // Resetear minado
        state->isMining = false;
        state->miningProgress = 0.0f;
        state->miningParticleTimer = 0.0f;
    }
}
