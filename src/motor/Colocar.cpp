// ============================================================================
// ⭐ COLOCAR -- PONER BLOQUES Y PIEZAS (placeBlock)
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// ⭐ ¿ES UN BLOQUE MACIZO QUE NO PUEDE COMPARTIR CELDA CON UNA CAPA?
// ============================================================================
// Troncos, tablones sin niveles, hojas, el horno: llenan su voxel entero y NO
// admiten niveles. Puestos sobre una capa se PEGAN ENCIMA de ella, en su
// misma celda, como capa de arriba hasta el techo -- si el material puede
// formar capa (ver "UN BLOQUE ENTERO SOBRE UNA CAPA" en placeBlock).
//
// Fuera quedan las cosas que no son un cubo aunque cuenten como solidas:
// plantas en cruz, ramas, raices, pencas, guijarros y compuestos. Esas se
// apoyan encima de la capa como siempre, sin desplazarla.
bool esMacizoSinCapas(BlockType t) {
    if (t == BLOCK_AIR) return false;
    if (esNivelParcial(t) || esCeldaDeCapas(t) || admiteNiveles(t)) return false;
    if (Compuesto::esCompuesto(t)) return false;
    if (isCrossSprite(t) || isRama(t) || esRaiz(t) || esCladodio(t) ||
        esNopalDeCastilla(t) || esPencaDeMaguey(t) || esGuijarro(t)) return false;
    return isBlockSolid(t) && alturaDe(t) >= 1.0f;
}

// La celda que resulta de pegar el bloque macizo `enMano` ENCIMA de las capas
// de `tocado`, llenando lo que quede hasta el techo. BLOCK_AIR si no se puede:
// no es macizo, la celda ya esta llena, ya tiene tres capas, o el material no
// puede formar capa (hojas, horno).
BlockType pegarEncimaDeCapas(BlockType enMano, BlockType tocado) {
    if (!esMacizoSinCapas(enMano) || celdaLlena(tocado)) return BLOCK_AIR;
    if (!esNivelParcial(tocado) && !esCeldaDeCapas(tocado)) return BLOCK_AIR;
    Capas k = capasDe(tocado);
    if (k.n <= 0 || k.n >= MAX_CAPAS) return BLOCK_AIR;
    k.c[k.n++] = { enMano, 8 - k.total() };
    return celdaDeCapas(k);
}

// ============================================================================
// ⭐⭐ UN BLOQUE COMPLETO SOBRE UN NIVEL LO SUSTITUYE
// ============================================================================
// PEDIDO: "resuelve el bug de bloques completos al colocarlos encima de un
// nivel cualquiera, se duplica y divide en niveles [...] haz solo que al
// colocar un bloque, reemplace el nivel de abajo del bloque completo".
//
// Antes, un bloque entero puesto sobre un nivel parcial se PEGABA encima de
// el en la misma celda (pegarEncimaDeCapas) o se repartia por la columna
// (depositarEnColumna): la celda quedaba partida en capas de dos materiales y,
// segun el camino, aparecia otro bloque arriba. Ahora es simple: el bloque
// entero ocupa la celda del nivel.
//
// ⭐ EL NIVEL NO SE PIERDE: queda GUARDADO DEBAJO, sin verse, en
// g_nivelesCubiertos. Al romper el bloque entero, la celda vuelve a ser el
// nivel que tapo (ver NivelesCubiertos.h).
//
// Solo con BLOQUES ENTEROS. Un nivel puesto sobre otro nivel se sigue
// apilando como siempre, y lo que no es un cubo (plantas, pencas, ramas,
// guijarros) no sustituye nada. Devuelve el bloque a poner, o BLOCK_AIR si la
// regla no se aplica.
BlockType enteroQueSustituyeNivel(BlockType enMano, BlockType nivel) {
    if (!(esNivelParcial(nivel) || (esCeldaDeCapas(nivel) && !celdaLlena(nivel)))) return BLOCK_AIR;
    if (esNivelParcial(enMano) || enMano == BLOCK_AIR) return BLOCK_AIR;
    // ⭐ LO QUE SE COLOCA POR NIVELES NO SUSTITUYE: SE APILA.
    //
    // BUG REPORTADO: "pones un nivel y otro, el segundo se convierte en
    // bloque completo". El item en la mano es el bloque ENTERO (tierra,
    // arena...), pero al colocarse entra como un nivel. Esta regla lo tomaba
    // por un cubo y tapaba la capa de abajo con un bloque lleno. Si el
    // material admite niveles, el segundo clic tiene que subir UN nivel.
    // (Ahora el item entero SI es un cubo -- se coloca entero, ver
    // seColocaEntero --: solo las capas suben de nivel.)
    if (admiteNiveles(enMano) && !seColocaEntero(enMano)) return BLOCK_AIR;
    if (esTechoDeHojas(enMano)) return BLOCK_TECHO_HOJAS;
    const BlockType b = admiteNiveles(enMano) ? bloqueBaseDe(enMano) : enMano;
    if (Compuesto::esCompuesto(b) || isCrossSprite(b) || isRama(b) || esRaiz(b) ||
        esCladodio(b) || esNopalDeCastilla(b) || esPencaDeMaguey(b) || esGuijarro(b))
        return BLOCK_AIR;
    if (!isBlockSolid(b) || alturaDe(b) < 1.0f) return BLOCK_AIR;
    return b;
}
void placeBlock(GameState* state) {
    if (state->placeCooldown > 0) return;

    // ⭐ CLIC DERECHO SOBRE LA MESA DE REFINERIA: se abre, se lleve lo que se
    // lleve en la mano (tambien con la mano vacia). Va antes que nada de lo de
    // colocar.
    {
        const RaycastResult mira = raycastBlock(state->world, ojoDelJugador(state->player),
                                                state->player.getForward(), 5.0f);
        if (mira.hit && state->world.getBlock(mira.blockPos.x, mira.blockPos.y, mira.blockPos.z) ==
                            BLOCK_MESA_REFINERIA) {
            abrirRefineria(state);
            state->placeCooldown = 0.30f;
            return;
        }
        // ⭐ CLIC DERECHO SOBRE EL HORNO (apagado o encendido): se abre el suyo.
        if (mira.hit) {
            const BlockType b = state->world.getBlock(mira.blockPos.x, mira.blockPos.y, mira.blockPos.z);
            if (esHorno(b)) {
                abrirHorno(state, mira.blockPos);
                state->placeCooldown = 0.30f;
                return;
            }
        }
    }
    if (!state->inventory.hasSelectedBlock()) return;
    // ========================================================================
    // ⭐ EL HACHA REBAJA LA MADERA, CAPA A CAPA
    // ========================================================================
    // PEDIDO: "si con el hacha le haces clic derecho solo a los bloques de
    // troncos y tablones y todo lo de madera, le quita una fila de pixeles
    // [...] y te suelta capas de madera que puedes volver a anadir al
    // bloque". Las reglas, en Formas::rebajadoPorHacha. Gasta un uso del hacha.
    if (esHacha(state->inventory.getSelectedBlock())) {
        const RaycastResult miraH = raycastBlock(state->world, ojoDelJugador(state->player),
                                                 state->player.getForward(), 5.0f);
        if (miraH.hit) {
            const BlockType tocada = state->world.getBlock(miraH.blockPos.x, miraH.blockPos.y, miraH.blockPos.z);
            BlockType queda = BLOCK_AIR, suelta = BLOCK_AIR;
            if (Formas::rebajadoPorHacha(tocada, queda, suelta)) {
                AccionDelJugador marcaHacha;
                state->world.setBlock(miraH.blockPos.x, miraH.blockPos.y, miraH.blockPos.z, queda);
                state->spawnItem(Vec3((float)miraH.blockPos.x + 0.5f, (float)miraH.blockPos.y + 1.05f,
                                      (float)miraH.blockPos.z + 0.5f), suelta);
                sonarBloque(Audio::GestoBloque::COLOCAR, tocada, 0.55f);
                // Un uso del hacha, como al refinar en la mesa.
                InventorySlot& hacha = state->inventory.slots[state->inventory.selectedSlot];
                if (hacha.vidaMedios <= 0) hacha.vidaMedios = vidaMaximaHerramienta(hacha.blockType);
                hacha.vidaMedios -= 2;
                if (hacha.vidaMedios <= 0) { hacha.vidaMedios = 0; hacha.count -= 1; }
                hacha.normalizar();
                state->placeCooldown = 0.28f;
                return;
            }
        }
    }

    // ========================================================================
    // ⭐ EL MARTILLO GIRA LA PIEZA
    // ========================================================================
    // PEDIDO: "que al presionar clic derecho con el martillo cambies la
    // orientacion de norte, sur, este, oeste, noreste, sureste, suroeste,
    // noroeste". Con un martillo en la mano, el clic derecho sobre una pieza
    // de la mesa la pasa a la orientacion siguiente, en ese orden, y de la
    // ultima otra vez al norte. No gasta el martillo ni mueve la pieza.
    if (esMartillo(state->inventory.getSelectedBlock())) {
        const RaycastResult miraM = raycastBlock(state->world, ojoDelJugador(state->player),
                                                 state->player.getForward(), 5.0f);
        if (miraM.hit) {
            const BlockType tocada = state->world.getBlock(miraM.blockPos.x, miraM.blockPos.y, miraM.blockPos.z);
            // La pieza, girada. Y un bloque entero o un nivel de bloque,
            // tambien: se vuelve pieza con su misma forma y se gira (PEDIDO:
            // "que tambien aplique con bloques enteros o con todos los
            // niveles de bloques").
            // El horno tambien: un cuarto de vuelta, encendido o apagado.
            if (esHorno(tocada)) {
                const BlockType girado = hornoCon(giroDeHorno(tocada) + 1, esHornoEncendido(tocada));
                state->world.setBlock(miraM.blockPos.x, miraM.blockPos.y, miraM.blockPos.z, girado);
                sonarBloque(Audio::GestoBloque::COLOCAR, girado, 0.45f);
                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                return;
            }
            const BlockType girada = Formas::giradoPorMartillo(tocada);
            if (girada != BLOCK_AIR) {
                state->world.setBlock(miraM.blockPos.x, miraM.blockPos.y, miraM.blockPos.z, girada);
                sonarBloque(Audio::GestoBloque::COLOCAR, girada, 0.45f);
                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                return;
            }
        }
    }

    // ⭐ Todo lo que esta funcion escriba cuenta como accion del jugador, asi
    // que su chunk adelanta a cualquier terreno nuevo en la cola de mallado.
    // Ver AccionDelJugador y el comparador de chunksToRebuild.
    AccionDelJugador marcaUrgencia;

    // Las estadisticas: si al salir de aqui la casilla tiene uno menos, se
    // coloco (hay muchas salidas; asi se cuentan todas).
    struct ContarAlSalir {
        GameState* s; BlockType tipo; int antes;
        ~ContarAlSalir() {
            const InventorySlot& c = s->inventory.slots[s->inventory.selectedSlot];
            if (c.blockType != tipo || c.count < antes) contarColocado(tipo);
        }
    } contarColocadoAlSalir{ state, state->inventory.getSelectedBlock(),
                             state->inventory.slots[state->inventory.selectedSlot].count };

    // ⭐ UN GUIJARRO PUESTO CUESTA LO QUE MUESTRA (SueltoEnSuelo.h).
    // Al romperlo da tantos items como cantos se ven (de 1 a 5 segun la
    // casilla). Si colocarlo costara 1, poner y quitar duplicaria piedras. Asi
    // que al salir: si en la celda apuntada aparecio un guijarro, se gastan los
    // que faltan; si no los hay, no se coloca y se devuelve lo gastado.
    // Una sola guarda para las muchas salidas de esta funcion.
    struct GuijarroCuestaLoQueMuestra {
        GameState* s; Vec3i pos; bool valida; BlockType antes; int cuenta;
        ~GuijarroCuestaLoQueMuestra() {
            if (!valida) return;
            const BlockType ahora = s->world.getBlock(pos.x, pos.y, pos.z);
            if (ahora == antes || !esGuijarro(ahora)) return;
            InventorySlot& c = s->inventory.slots[s->inventory.selectedSlot];
            if (c.count >= cuenta) return;                 // creativo: la pila no baja
            const int faltan = Suelto::cuantos(ahora == BLOCK_PALOS_SUELO, pos.x, pos.y, pos.z) - 1;
            if (faltan <= 0) return;
            if (c.count >= faltan) { c.remove(faltan); return; }
            s->world.setBlock(pos.x, pos.y, pos.z, antes);  // no alcanza: no se pone
            s->inventory.addItem(ahora, cuenta - c.count);
        }
    };
    GuijarroCuestaLoQueMuestra guijarroCuesta = [&]() {
        const BlockType enMano = state->inventory.getSelectedBlock();
        if (!esGuijarro(enMano)) return GuijarroCuestaLoQueMuestra{ state, {}, false, BLOCK_AIR, 0 };
        const RaycastResult r = raycastBlock(state->world, ojoDelJugador(state->player),
                                             state->player.getForward(), 5.0f);
        if (!r.hit) return GuijarroCuestaLoQueMuestra{ state, {}, false, BLOCK_AIR, 0 };
        return GuijarroCuestaLoQueMuestra{ state, r.previousPos, true,
                   state->world.getBlock(r.previousPos.x, r.previousPos.y, r.previousPos.z),
                   state->inventory.slots[state->inventory.selectedSlot].count };
    }();

    // ========================================================================
    // ⭐ APILAR BAJO LOS PIES TE SUBE ENCIMA, NO TE ATASCA
    // ========================================================================
    // LO QUE SE PIDIO: manteniendo el clic derecho y colocando niveles debajo
    // de uno mismo, sin saltar, que el jugador se eleve lo justo para no
    // quedarse atrapado dentro de lo que acaba de colocar.
    //
    // POR QUE HACE FALTA AQUI Y NO EN LA COLISION:
    //
    // La comprobacion de solape que ya existe mas abajo protege el camino
    // NORMAL (colocar un bloque entero en una celda libre) y su respuesta es
    // no colocar nada. Pero las ramas de APILADO DE NIVELES salen por `return`
    // mucho antes de llegar ahi: suben el nivel de una celda que el jugador ya
    // esta pisando y nadie mira si eso lo encierra. Ese es exactamente el caso
    // que se atasca -- y no se puede arreglar prohibiendolo, porque levantar
    // el suelo bajo los pies es el gesto que se quiere conservar.
    //
    // La respuesta correcta es la del ESCALON: si la superficie sube, el
    // jugador sube con ella. El motor ya sabe hacerlo (step-up en
    // CollisionSystem), solo que alli es el jugador el que se mueve contra un
    // bloque quieto y aqui es el suelo el que crece bajo un jugador quieto.
    //
    // ⚠️ SE LLAMA DESPUES DEL setBlock, NUNCA ANTES.
    //
    // La altura se lee del bloque YA COLOCADO, con `alturaDe()` -- la misma
    // funcion que usan el mesher y la colision. Calcularla por adelantado
    // obligaria a predecir el resultado de la fusion de niveles en cada rama,
    // que es justo la clase de logica duplicada que este archivo ya ha pagado
    // caro (dos listas de suelo firme, dos cajas de la penca).
    auto subirSiApilaBajoLosPies = [state](int cx, int cy, int cz) {
        // La caja se construye con la altura REAL de la fisica, no con las
        // constantes obsoletas de `Player` (WIDTH/HEIGHT ya no definen la
        // hitbox: lo dice su propio comentario). Agachado el cuerpo mide
        // menos, y usar la altura de pie levantaria al jugador de mas.
        float ancho = 0.6f, alto = 1.8f;
        if (g_playerController) {
            const PlayerSys::MovementConfig& mc = g_playerController->getConfig();
            ancho = mc.width;
            alto  = g_playerController->getState().isProne ? mc.proneHeight
                  : g_playerController->getState().isCrouching ? mc.crouchHeight
                                                               : mc.height;
        }

        const Render::CajaJugador caja = Render::cajaDelJugador(
            state->player.position.x, state->player.position.y,
            state->player.position.z, ancho, alto);

        const BlockType puesto = state->world.getBlock(cx, cy, cz);

        // ⭐ EL TECHO DE HOJAS NO LEVANTA A NADIE.
        //
        // Esta funcion existe para el caso "la capa crece BAJO MIS PIES, asi
        // que subo con ella". El techo de hojas crece al reves: cuelga de la
        // cara de arriba de su celda y engorda hacia ABAJO. Nada sube bajo
        // los pies del jugador, asi que no hay nada que seguir.
        //
        // Sin esta salida, `alturaDe()` diria "esta capa mide 3 px" y el
        // jugador daria un salto de 3 px por cada techo colocado a sus pies,
        // persiguiendo una superficie que en realidad esta en el techo.
        if (bloqueBaseDe(puesto) == BLOCK_TECHO_HOJAS) return;

        const float subida = Render::subidaPorApilado(
            cx, cy, cz, alturaDe(puesto), caja);

        if (subida <= 0.0f) return;

        // ⚠️ Y SOLO SI ARRIBA CABE.
        //
        // Apilando bajo un techo bajo, subir al jugador lo meteria dentro de
        // lo que tiene encima: se habria cambiado quedarse atascado abajo por
        // quedarse atascado arriba. Si no cabe, se deja donde esta -- el
        // bloque ya esta puesto y la fisica resolvera el resto.
        const float nuevaY = state->player.position.y + subida;
        const int pies   = (int)floorf(nuevaY + 0.001f);
        const int cabeza = (int)floorf(nuevaY + alto - 0.001f);
        for (int y = pies; y <= cabeza; ++y) {
            if (y == cy) continue;   // la celda que se acaba de apilar
            if (isBlockSolid(state->world.getBlock(cx, y, cz))) return;
        }

        // ⭐⭐ Y TAMPOCO SI HAY TECHO JUSTO ENCIMA.
        //
        // Misma regla que en la rama del pilar con bloques enteros (ver "SI HAY
        // TECHO, EL PILAR SE PARA AQUI"), y hace falta aqui ademas porque este
        // es el camino de los NIVELES: apilar capa a capa bajo una cornisa
        // levantaba al jugador hasta encajarlo igual.
        //
        // El bucle de arriba mira de `pies` a `cabeza`; lo que falta es la
        // celda SIGUIENTE. Si ahi hay algo macizo, el jugador cabe ahora pero
        // el siguiente nivel lo sofocaria -- y entonces ya es tarde, porque la
        // capa estaria puesta.
        //
        // Cuenta como techo cualquier cosa que ocupe la celda: un cubo, una
        // mixta o una capa parcial. Un nivel de 3 px basta para golpearse.
        {
            const int sobreLaCabeza = cabeza + 1;
            if (sobreLaCabeza < CHUNK_HEIGHT && sobreLaCabeza != cy) {
                const BlockType techo =
                    state->world.getBlock(cx, sobreLaCabeza, cz);
                if (isBlockSolid(techo) || esNivelParcial(techo) ||
                    esCeldaDeCapas(techo))
                    return;
            }
        }

        state->player.position.y = nuevaY;

        // El controlador es la fuente de verdad de la simulacion: si no se le
        // avisa, el siguiente frame sobrescribe la posicion con la suya y la
        // subida se pierde.
        //
        // ⚠️ NO SE USA pullFromEngine / setPosition AQUI, Y ES DELIBERADO.
        //
        // `setPosition` esta pensado para TELETRANSPORTES (spawn, cargar
        // partida): ademas de mover, PONE LA VELOCIDAD A CERO y borra el
        // `stepSmoothOffset`. Las dos cosas estan mal para un escalon:
        //
        //   - anular la velocidad congelaria al jugador en el aire a mitad de
        //     una caida o de un salto, con el clic derecho dado;
        //   - borrar el offset de camara es justo lo contrario de lo que se
        //     busca, porque ESE offset es el suavizado.
        //
        // Un escalon no es un teletransporte: la Y sube y todo lo demas sigue
        // igual. Por eso se toca solo la Y del estado, como hace el propio
        // step-up de CollisionSystem.
        if (g_playerController) {
            PlayerSys::MovementState& ms = g_playerController->getState();
            ms.position.y         += subida;
            ms.previousPosition.y += subida;   // sin esto la interpolacion de
                                               // render dibuja el salto

            // Se declara como escalon para que la CAMARA lo reabsorba en
            // 0,1 s en vez de dar un tiron vertical. Sin esto la vista salta
            // a cada octavo y marea.
            g_playerController->getCamera().notifyStepUp(ms, subida);
        }
    };

    // ⭐⭐ JUNTAR MATERIAL EN UNA COLUMNA, EMPEZANDO EN (x,y,z).
    //
    // Rellena lo que quepa y sube lo que sobre (planearDeposito). Si no tiene
    // donde acabar devuelve false SIN escribir ni gastar el item.
    auto depositarEnColumna = [&](int x, int y, int z, BlockType material) -> bool {
        EscrituraColumna esc[MAX_ESCRITURAS_COLUMNA];
        int n = 0;
        const bool ok = planearDeposito(
            [&](int cy) { return state->world.getBlock(x, cy, z); },
            [](BlockType t) {
                const bool ocupaSitio = esCladodio(t) || esNopalDeCastilla(t) || esPiezaPosada(t) ||
                                        isRama(t) || esRaiz(t) ||
                                        Compuesto::esCompuesto(t);
                return t == BLOCK_AIR || (isCrossSprite(t) && !ocupaSitio);
            },
            y, CHUNK_HEIGHT, material, esc, n);
        if (!ok) return false;

        for (int i = 0; i < n; ++i) {
            state->world.setBlock(x, esc[i].y, z, esc[i].tipo);
            if (!celdaLlena(esc[i].tipo) || esCeldaDeCapas(esc[i].tipo))
                marcarNivelDelJugador(x, esc[i].y, z);
        }
        state->inventory.consumeSelected();
        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
        for (int i = 0; i < n; ++i) subirSiApilaBajoLosPies(x, esc[i].y, z);
        return true;
    };

    BlockType selectedBlock = state->inventory.getSelectedBlock();

    // ========================================================================
    // ⭐ EL HUEVO DE SPAWN: SOLTAR UN PECARI
    // ========================================================================
    // Va ANTES de la comprobacion de "es colocable", igual que el tazon: el
    // huevo no se pone en el mundo, se USA.
    //
    //   clic derecho          un adulto suelto
    //   SHIFT + clic derecho  una manada completa con su reparto de edades
    //
    // POR QUE SE APOYA EN EL SUELO Y NO DONDE APUNTA LA MIRA:
    // el raycast da la CARA de un bloque, que es donde se pega un cubo. Un
    // animal no se pega a una pared: necesita suelo. Por eso se toma la
    // columna XZ del punto apuntado y el propio mundo decide la altura
    // (soltarUno consulta alturaSuelo), que es lo mismo que hacen las manadas
    // naturales al aparecer.
    // ========================================================================
    // ⭐ LOS HUEVOS DE COLIBRI: SOLTAR UNO (PEDIDO 2026-12-17)
    // ========================================================================
    // Como el del pecari, pero un colibri no se apoya en el suelo: nace EN EL
    // AIRE donde se apunta (la celda libre pegada a la cara, como un bloque)
    // o, si la mira no toca nada a 5 bloques, a dos bloques delante de los
    // ojos. Cierne un segundo mirando al jugador y luego se va a su posadero:
    // desde ahi es uno normal (Colibries::Mundo::soltar).
    //
    // Va ANTES del huevo del pecari: aquel sale si no hay pecaries cargados.
    if (esHuevoDeColibri(selectedBlock)) {
        const int especie = Colibries::buscarEspecie(especieDeHuevoColibri(selectedBlock));
        if (especie <= 0) return;
        const Vec3 ori = ojoDelJugador(state->player);
        const Vec3 dir = state->player.getForward();
        RaycastResult r = raycastBlock(state->world, ori, dir, 5.0f);
        float sx, sy, sz;
        if (r.hit) {
            sx = (float)r.previousPos.x + 0.5f;
            sy = (float)r.previousPos.y + 0.5f;
            sz = (float)r.previousPos.z + 0.5f;
        } else {
            sx = ori.x + dir.x * 2.0f;
            sy = ori.y + dir.y * 2.0f;
            sz = ori.z + dir.z * 2.0f;
        }
        AdaptadorColibri ad;
        ad.w = &state->world;
        ad.g = state->world.getWorldGen();
        const float yaw = std::atan2(ori.x - sx, ori.z - sz);   // mirando al jugador
        const int id = state->colibries.soltar(ad, especie, sx, sy, sz, yaw, ori.x, ori.z);
        if (id >= 0) {
            const Colibries::Ave& a = state->colibries.aves[(size_t)id];
            std::cout << "[Huevo] Colibri " << Colibries::especieDe(especie).id << (a.macho ? " macho" : " hembra")
                      << " en (" << sx << ", " << sy << ", " << sz << ")" << std::endl;
            state->inventory.consumeSelected();
            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
        } else {
            // Sin tope desde 2026-12-20: solo falla si la especie no existe.
            // No se gasta el huevo.
            std::cout << "[Huevo] Especie de colibri desconocida: no se suelta" << std::endl;
        }
        return;
    }

    if (esHuevoDeSpawn(selectedBlock)) {

        // Sin fauna cargada no hay donde meterlo. Pasa si el mundo aun no
        // termino de iniciarse.
        if (!state->pecaries) return;

        const Vec3 ori = ojoDelJugador(state->player);
        const Vec3 dir = state->player.getForward();
        RaycastResult r = raycastBlock(state->world, ori, dir, 5.0f);

        // Donde cae. Si la mira no toca nada, se suelta unos pasos delante:
        // asi el huevo tambien sirve en campo abierto mirando al horizonte,
        // que es justo cuando uno quiere poblar una llanura.
        // ⭐⭐ Y TAMBIEN LA ALTURA: NACE DONDE SE APUNTA.
        //
        // BUG REPORTADO: al poner pecaris en creativo a 70 o mas bloques de
        // altura, aparecian ABAJO DEL TODO y sofocados dentro del pilar.
        //
        // La causa era que aqui solo se tomaban X y Z, y la altura la decidia
        // `soltarUno` con `alturaSuelo` -- la superficie del terreno. Daba
        // igual que el jugador estuviera en lo alto de una torre: el animal
        // nacia en el suelo de esa columna, y si el pilar ocupaba esa celda,
        // dentro de la piedra.
        //
        // Ahora se usa `previousPos`, que es la celda de AIRE pegada a la cara
        // apuntada -- exactamente donde se pondria un bloque. Es el sitio que
        // el jugador esta senalando, y esta libre por definicion.
        //
        // Si cae en el aire, no pasa nada: el animal nace con `enSuelo` en
        // false y la fisica de caida lo baja desde el primer frame. Eso es lo
        // que se pidio -- que aparezca donde marca el huevo y que las fisicas
        // hagan el resto.
        float sx, sz;
        float sy = std::numeric_limits<float>::quiet_NaN();   // = al suelo
        if (r.hit) {
            sx = (float)r.previousPos.x + 0.5f;
            sz = (float)r.previousPos.z + 0.5f;
            sy = (float)r.previousPos.y;
        } else {
            sx = state->player.position.x + dir.x * 3.0f;
            sz = state->player.position.z + dir.z * 3.0f;
        }

        TerrainGen::WorldGeneratorAAA* gen = state->world.getWorldGen();
        if (!gen) return;
        AdaptadorMundoFauna adaptador(gen, &state->world);

        // SHIFT = manada entera. El tamano sale del mismo rango que usan las
        // manadas naturales, para que una piara puesta a mano no se distinga
        // de una nacida sola.
        //
        // Se pregunta a GLFW y NO al array state->keys: ese array es de 256 y
        // se indexa por caracter ('w', 'a'...), mientras que GLFW_KEY_LEFT_SHIFT
        // vale 340. Leerlo ahi seria escribir fuera del buffer.
        GLFWwindow* ventana = glfwGetCurrentContext();
        const bool conShift =
            ventana &&
            (glfwGetKey(ventana, GLFW_KEY_LEFT_SHIFT)  == GLFW_PRESS ||
             glfwGetKey(ventana, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);

        // La especie del huevo (2026-12-17). La manada con SHIFT, del tamano
        // tipico de su especie: 8 la de collar, 18 (el minimo de juego) la de
        // labios blancos (PecariEspecies.h).
        const uint8_t especieHuevo = (uint8_t)especieDePecariItem(selectedBlock);
        const int manadaHuevo = especieHuevo == 1
            ? Fauna::EspeciePecariDe(especieHuevo).manadaJuegoMin : 8;
        int puestos = 0;
        if (conShift) {
            puestos = state->pecaries->soltarManada(sx, sz, manadaHuevo, adaptador, sy, especieHuevo);
            std::cout << "[Huevo] Manada de " << puestos
                      << " pecaries en (" << sx << ", " << sz << ")" << std::endl;
        } else {
            const int id = state->pecaries->soltarUno(
                sx, sz, Fauna::EtapaPecari::ADULTO, adaptador, -1, sy, especieHuevo);
            puestos = (id >= 0) ? 1 : 0;
            std::cout << "[Huevo] " << Fauna::EspeciePecariDe(especieHuevo).nombre
                      << " adulto en (" << sx << ", " << sz << ")"
                      << std::endl;
        }

        // Si se llego al tope de poblacion no se gasta el huevo: seria
        // cobrarle al jugador por algo que no ha pasado. En creativo el stack
        // es infinito de todos modos, pero la regla vale igual.
        if (puestos > 0) {
            state->inventory.consumeSelected();
            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
        }
        return;
    }

    // ========================================================================
    // ⭐ RECOGER EL AGUAMIEL CON UN TAZON
    // ========================================================================
    // Va ANTES de la comprobacion de "es colocable": el tazon no se pone en
    // el mundo, se USA sobre el maguey capado. Apuntar al hueco con aguamiel
    // y hacer clic derecho cambia el tazon vacio por uno lleno.
    //
    // El hueco vuelve a quedar vacio y su contador se reinicia, asi que a los
    // 10 minutos habra otra vez: un maguey capado se ordena muchas veces,
    // como el de verdad.
    //
    // ⭐ ENTRA CUALQUIER TAZON, no solo el vacio.
    //
    // Se pidio poder recoger "con cualquier tipo de tazon". El de agua sirve
    // (tira el agua y se queda el jugo) y el que ya lleva aguamiel tambien
    // (lo rellena). Ojo: llenar en el RIO sigue siendo cosa solo de los
    // vacios -- eso se comprueba dentro, en su propia rama.

    if (esTazon(selectedBlock)) {

        const Vec3 ori = ojoDelJugador(state->player);
        const Vec3 dir = state->player.getForward();

        // ====================================================================
        // ⭐ LLENAR EL TAZON EN EL AGUA
        // ====================================================================
        // El raycast normal ATRAVIESA el agua (la trata como aire para poder
        // apuntar al fondo del rio), asi que apuntando a un bloque de agua
        // nunca devolveria impacto. Aqui se recorre el rayo a mano, a pasos
        // cortos, y se para en la PRIMERA celda con agua.
        //
        // Se para tambien si antes aparece algo solido: si hay una pared
        // delante, no se puede llenar el tazon en el rio que hay detras.
        {
            const float ALCANCE = 5.0f;
            const float PASO    = 0.1f;

            for (float d = 0.0f; d <= ALCANCE; d += PASO) {
                const int bx = (int)floorf(ori.x + dir.x * d);
                const int by = (int)floorf(ori.y + dir.y * d);
                const int bz = (int)floorf(ori.z + dir.z * d);

                const BlockType b = state->world.getBlock(bx, by, bz);
                if (b == BLOCK_AIR) continue;

                // PEDIDO: "al hacer clic derecho con cualquier tazon a cualquier
                // nivel de agua y agua completa, el tazon lo obtiene".
                if (esAguaCualquiera(b)) {
                    // ⭐ SOLO SE LLENA EN EL RIO UN TAZON VACIO.
                    //
                    // Ahora esta rama la alcanzan tambien los tazones que ya
                    // llevan algo (para poder recoger aguamiel con
                    // cualquiera). Sin esta guarda, meter en el agua un tazon
                    // de aguamiel lo cambiaria por agua: se perderia el jugo
                    // sin querer, que cuesta 10 minutos de espera conseguir.
                    if (!esTazonVacio(selectedBlock)) break;

                    // Llenar un tazon no gasta la fuente, como un frasco en
                    // Minecraft.
                    // El tazon vacio se cambia por el mismo tazon con agua.
                    const BlockType lleno = tazonLleno(selectedBlock);
                    // Un charco cabe entero en el tazon: se lo lleva. El rio y
                    // el agua que corre no se gastan.
                    if (Compuesto::Agua::esCharco(b)) state->world.setBlock(bx, by, bz, BLOCK_AIR);
                    // El tazon lleno se queda en la misma casilla de la mano.
                    if (!state->inventory.cambiarSeleccionado(lleno))
                        state->spawnItem(Vec3(state->player.position.x, state->player.position.y + 1.0f,
                                              state->player.position.z), lleno);

                    state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                    return;
                }

                // Cualquier otra cosa corta el rayo: es solida o vegetacion,
                // y el agua que hubiera detras no se alcanza.
                break;
            }
        }

        RaycastResult r = raycastBlock(state->world, ori, dir, 5.0f);

        if (r.hit && state->world.getBlock(r.blockPos.x, r.blockPos.y,
                                           r.blockPos.z) == BLOCK_AGUAMIEL) {
            // El hueco se vacia y vuelve a manar desde cero.
            state->world.setBlock(r.blockPos.x, r.blockPos.y, r.blockPos.z,
                                  BLOCK_MAGUEY_HUECO);
            for (auto& m : g_magueyesManando) {
                if (m.x == r.blockPos.x && m.y == r.blockPos.y &&
                    m.z == r.blockPos.z) {
                    m.t0 = state->tiempoJugadoSegundos;
                    break;
                }
            }

            // ⭐ EL TAZON SALE LLENO DE AGUAMIEL
            //
            // Antes esto soltaba el aguamiel como item suelto y el tazon se
            // consumia: el jugador perdia el recipiente y se quedaba con un
            // liquido en la mano sin nada donde llevarlo.
            //
            // Ahora el tazon se transforma. tazonConAguamiel acepta CUALQUIER
            // tazon -- vacio, con agua o ya con aguamiel -- porque se pidio
            // que valiera "cualquier tipo de tazon"; el que llevara agua la
            // pierde, que es lo que haria cualquiera al cambiarla por algo
            // mejor.
            const BlockType conJugo = tazonConAguamiel(selectedBlock);
            if (!state->inventory.cambiarSeleccionado(conJugo))
                state->spawnItem(Vec3(state->player.position.x, state->player.position.y + 1.0f,
                                      state->player.position.z), conJugo);

            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
            return;
        }
        // ====================================================================
        // ⭐ VERTER EL TAZON: UN CHARCO EN EL SUELO
        // ====================================================================
        // PEDIDO: "y puede colocar el jugador un nivel minimo de agua en el
        // suelo". Con un tazon con agua, el clic derecho sobre un bloque
        // deja un charco (agua de nivel minimo) en la casilla libre de
        // delante, y el tazon se queda vacio. El charco baja o escurre si
        // puede, y moja la tierra que tenga debajo.
        // ⭐ SOBRE UN NIVEL O UN BLOQUE MODIFICADO, EL AGUA ENTRA EN SU CASILLA.
        // PEDIDO: "haz que [los niveles y bloques modificados] tambien puedan
        // tener agua". La pieza no se pierde: pasa a estar JUNTADA a la
        // casilla (CeldasJuntas, como cuando se juntan dos piezas) y el agua
        // ocupa el resto. Si el agua se va, la pieza vuelve a ser el bloque
        // de la casilla (ver las casillas huerfanas en el dibujo).
        if (esTazonConAgua(selectedBlock) && r.hit) {
            const Vec3i c = r.blockPos;
            const BlockType hay = state->world.getBlock(c.x, c.y, c.z);
            // ⚠️ NO sobre un bloque hecho de niveles: el agua ocupaba SU casilla y,
            // al moverse, se lo llevaba por delante ("el agua al ser colocada
            // desaparece el bloque hecho por niveles de abajo"). Ahi el agua va
            // a la casilla de encima, por la rama de abajo.
            if (cosaQueSeJunta(hay) && !esAguaCualquiera(hay) && !esNivelParcial(hay) && !esCeldaDeCapas(hay) &&
                g_celdasJuntas.juntar(c.x, c.y, c.z, hay, 0.0f)) {
                state->world.setBlock(c.x, c.y, c.z, Compuesto::Agua::charco(false));
                state->world.scheduleWaterUpdate(c.x, c.y, c.z);
                const BlockType vacio = tazonVaciado(selectedBlock);
                if (!state->inventory.cambiarSeleccionado(vacio))
                    state->spawnItem(Vec3(state->player.position.x, state->player.position.y + 1.0f,
                                          state->player.position.z), vacio);
                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                return;
            }
        }
        if (esTazonConAgua(selectedBlock) && r.hit) {
            Vec3i donde = r.previousPos;
            {
                // Apuntando a una capa, el agua va encima de ella.
                const BlockType tocada = state->world.getBlock(r.blockPos.x, r.blockPos.y, r.blockPos.z);
                if ((esNivelParcial(tocada) || esCeldaDeCapas(tocada)) &&
                    state->world.getBlock(r.blockPos.x, r.blockPos.y + 1, r.blockPos.z) == BLOCK_AIR)
                    donde = Vec3i(r.blockPos.x, r.blockPos.y + 1, r.blockPos.z);
            }
            if (state->world.getBlock(donde.x, donde.y, donde.z) == BLOCK_AIR) {
                state->world.setBlock(donde.x, donde.y, donde.z, Compuesto::Agua::charco(false));
                state->world.scheduleWaterUpdate(donde.x, donde.y, donde.z);
                const BlockType vacio = tazonVaciado(selectedBlock);
                if (!state->inventory.cambiarSeleccionado(vacio))
                    state->spawnItem(Vec3(state->player.position.x, state->player.position.y + 1.0f,
                                          state->player.position.z), vacio);
                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                return;
            }
        }
        // Sin aguamiel delante, el tazon no hace nada (no se coloca).
        return;
    }

    // ⭐ Verificar si el item seleccionado es colocable
    // ⭐ LO QUE SE DEJA EN EL SUELO PASA AUNQUE "NO SEA COLOCABLE". El barro, la
    // arcilla, el ladrillo y la pina no son bloques (isPlaceableItem dice que
    // no), pero se DEJAN como item con fisica mas abajo (seTiraAlColocar). Esta
    // salida iba antes de esa rama y se los comia: por eso no se podian poner.
    //
    // ⭐ Y AHORA TODOS. PEDIDO: "a todos anadeles la habilidad de colocarlos
    // sueltos, como el nopal y maguey pero adaptado a la forma y modelo 3D y
    // estado material del item". Lo que NO es un bloque -- un mineral, un
    // lingote, un polvo, un frasco de liquido o de gas, una herramienta, una
    // tuna -- ya no se queda en la mano al hacer clic derecho: se deja en el
    // mundo con su modelo 3D y la fisica de su materia (ver Materia::fisicaDe:
    // el polvo se desparrama, la pepita rueda, el lingote cae a plomo, el
    // frasco queda de pie). Los usos propios de cada item (comer, llenar el
    // tazon, encender...) van antes y ya han salido de la funcion.
    const bool seDejaSuelto = seTiraAlColocar(selectedBlock) || !isPlaceableItem(selectedBlock);

    Vec3 origin = ojoDelJugador(state->player);
    Vec3 direction = state->player.getForward();

    RaycastResult result = raycastBlock(state->world, origin, direction, 5.0f);
    // ⭐ La altura del punto apuntado dentro de su casilla (0 abajo, 1 arriba):
    // decide si una pieza de la mesa se coloca normal o cabeza abajo cuando se
    // apunta a una cara de lado (ver Formas::alColocar).
    float alturaApuntada = 0.0f;
    if (result.hit) {
        alturaApuntada = origin.y + direction.y * result.distance - (float)result.blockPos.y;
        alturaApuntada = alturaApuntada < 0.0f ? 0.0f : (alturaApuntada > 1.0f ? 1.0f : alturaApuntada);
    }

    // ⭐ EL NOPAL Y EL MAGUEY NO SE CONVIERTEN EN BLOQUE: SE DEJA EL ITEM.
    //
    // PEDIDO: "arregla que el maguey desaparece cuando quiero colocarlo y que
    // solo de el item tirado en 3D, y elimina que el item de Nopal de Castilla
    // de un bloque solido: de el item 3D tirado, y que si colocas mas y mas en
    // el mismo lugar se acumulan y tienen fisica y gravedad".
    //
    // Va ANTES de todo lo demas de colocar (si cabe el jugador, compartir
    // celda, niveles, soporte...): nada de eso aplica, porque no se pone
    // ningun bloque. El item sale en el punto exacto al que se apunta, un
    // poco separado de la cara tocada, y desde ahi cae y se posa (o se
    // amontona sobre los que ya haya): ver ItemsTirados.h y dejarItem.
    if (result.hit && seDejaSuelto) {
        Vec3 punto(origin.x + direction.x * result.distance,
                   origin.y + direction.y * result.distance,
                   origin.z + direction.z * result.distance);
        // Dentro de la celda libre de delante, no de la del bloque tocado.
        const Vec3i c = result.previousPos;
        punto.x = (std::max)(c.x + 0.12f, (std::min)(c.x + 0.88f, punto.x));
        punto.z = (std::max)(c.z + 0.12f, (std::min)(c.z + 0.88f, punto.z));
        punto.y = (std::max)((float)c.y, (std::min)(c.y + 0.9f, punto.y)) + 0.06f;
        // Se suelta con un empujoncito hacia donde se mira: cae, resbala un
        // poco y se para, o rebota en la pared que tenga delante.
        // La herramienta se deja con su desgaste (se lee ANTES de consumir).
        int vidaDejada = 0;
        if (esHerramientaGastable(selectedBlock))
            vidaDejada = state->inventory.at(state->inventory.selectedSlot).vidaMedios;
        state->dejarItem(punto, selectedBlock,
                         Vec3(direction.x * 1.6f, 0.6f, direction.z * 1.6f), vidaDejada);
        state->inventory.consumeSelected();
        // Las pencas y el barro se dejan seguidas; lo demas, de una en una y
        // con calma: mantener el clic no vacia el inventario en el suelo.
        state->placeCooldown = seTiraAlColocar(selectedBlock) ? 0.25f : 0.45f;
        return;
    }
    if (!isPlaceableItem(selectedBlock)) return;      // no es un bloque y no habia donde dejarlo

    // ========================================================================
    // ⭐⭐ JUNTAR EN LA MISMA CASILLA
    // ========================================================================
    // PEDIDO: "que los bloques modificados en la mesa de refineria no se
    // repelan de los niveles y se junten sin predominar uno; que cada nivel
    // tenga su propia casilla [...] y deje espacio para los demas, sin limite
    // de combinarse y apilarse".
    //
    // Si lo que se lleva es una PIEZA de la mesa o un NIVEL, y se apunta a una
    // casilla que ya tiene una pieza o un nivel, lo nuevo entra EN ESA MISMA
    // casilla, en el hueco que quede: en el suelo si esta libre, o apoyado
    // encima de lo que haya (ver CeldasJuntas::buscarHueco). No se borra ni se
    // tapa nada. Solo si no cabe sin atravesar algo se sigue con lo de
    // siempre (la casilla de al lado).
    //
    // Un nivel sobre otro nivel, sin piezas por medio, sigue con su apilado
    // de toda la vida: aqui solo entra lo que antes se repelia.
    if (result.hit) {
        BlockType nuevo = BLOCK_AIR;
        if (Formas::esPieza(selectedBlock))
            nuevo = Formas::alColocar(selectedBlock, direction.x, direction.z, result.normal.y, alturaApuntada);
        else if (esNivelParcial(selectedBlock))
            nuevo = selectedBlock;
        else if (admiteNiveles(selectedBlock) && !seColocaEntero(selectedBlock))
            nuevo = primerNivelDe(bloqueBaseDe(selectedBlock));
        if (nuevo != BLOCK_AIR && cosaQueSeJunta(nuevo)) {
            const Vec3i donde[2] = { result.blockPos, result.previousPos };
            for (const Vec3i& c : donde) {
                const BlockType hay = state->world.getBlock(c.x, c.y, c.z);
                if (!cosaQueSeJunta(hay)) continue;
                const std::vector<CeldasJuntas::Junto>& juntos = g_celdasJuntas.de(c.x, c.y, c.z);
                if (!Formas::esPieza(nuevo) && !Formas::esPieza(hay) && juntos.empty()) continue;
                CeldasJuntas::Caja puestas[4 + 4 * CeldasJuntas::MAX_POR_CELDA];
                int np = cajasDeCosa(hay, 0.0f, puestas);
                for (const CeldasJuntas::Junto& j : juntos) np += cajasDeCosa(j.tipo, j.y0, puestas + np);
                CeldasJuntas::Caja nuevas[4];
                const int nn = cajasDeCosa(nuevo, 0.0f, nuevas);
                float alto = 0.0f;
                for (int q = 0; q < nn; ++q) if (nuevas[q].y1 > alto) alto = nuevas[q].y1;
                const float y0 = CeldasJuntas::buscarHueco(puestas, np, nuevas, nn, alto);
                if (y0 < 0.0f) continue;                    // no cabe sin atravesar algo
                if (!g_celdasJuntas.juntar(c.x, c.y, c.z, nuevo, y0)) continue;
                sonarBloque(Audio::GestoBloque::COLOCAR, nuevo, 0.60f);
                state->inventory.consumeSelected();
                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                return;
            }
        }
    }
    if (result.hit) {
        // ⭐ UN BLOQUE COMPLETO REEMPLAZA AL NIVEL SELECCIONADO. PEDIDO: "que los
        // bloques completos puedan reemplazar el bloque de la casilla
        // seleccionada". Si se apunta a una capa parcial llevando un bloque
        // entero en la mano, el bloque ocupa ESA casilla y la capa que habia
        // cae al suelo como item, en vez de irse el bloque a la casilla de al
        // lado o quedarse encima.
        {
            const BlockType capa = state->world.getBlock(result.blockPos.x, result.blockPos.y, result.blockPos.z);
            if (esNivelParcial(capa) && !esNivelParcial(selectedBlock) && isBlockSolid(selectedBlock) &&
                !isCrossSprite(selectedBlock) && alturaDe(selectedBlock) >= 1.0f) {
                state->world.setBlock(result.blockPos.x, result.blockPos.y, result.blockPos.z, BLOCK_AIR);
                state->dejarItem(Vec3((float)result.blockPos.x + 0.5f, (float)result.blockPos.y + 0.25f,
                                      (float)result.blockPos.z + 0.5f), capa);
                result.previousPos = result.blockPos;
            }
        }
        Vec3i placePos = result.previousPos;

        // ================================================================
        // COLOCAR SOBRE UN NIVEL PARCIAL
        // ================================================================
        // Un nivel ocupa solo la parte de abajo de su voxel, asi que ENCIMA
        // de el, en la MISMA celda, queda sitio libre. El DDA no lo sabe:
        // avanza por voxeles enteros y devuelve como "anterior" el de al
        // lado o el de arriba, segun por donde entrase el rayo.
        //
        // Resultado: al apuntar a la cara de arriba de una capa de tierra el
        // bloque se colocaba un voxel MAS ARRIBA, con un hueco de aire en
        // medio, o directamente al lado.
        //
        // Aqui se corrige: si se ha tocado un nivel parcial y hay hueco
        // encima de el dentro de su propia celda, el bloque nuevo va AHI.
        {
            const BlockType tocado = state->world.getBlock(
                result.blockPos.x, result.blockPos.y, result.blockPos.z);

            // ⭐ SE MIRA TAMBIEN LA CELDA MIXTA Y LA LLENA
            //
            // AQUI ESTABA EL BUG DE "AL TERCERO SE VA AL LADO".
            //
            // Esta rama solo entraba con un nivel PARCIAL. Pero apilar pasa
            // por tres estados, y solo el primero es parcial:
            //
            //   1. tierra L3            -> parcial     -> entraba aqui, bien
            //   2. + arena  = MIXTA     -> NO parcial  -> se caia de la rama
            //   3. + lo que sea         -> se iba por el camino normal, que
            //                              usa previousPos: EL VOXEL DE AL
            //                              LADO. De ahi el bloque que
            //                              aparecia al costado, pisando lo
            //                              que hubiera ahi.
            //
            // Ahora entra cualquier celda que admita apilado -- parcial,
            // mixta o llena -- y cada caso sabe a donde va lo siguiente.
            //
            // ⭐ Y TAMBIEN LOS BLOQUES SIN NIVELES (troncos, tablones).
            //
            // AQUI ESTABA EL BLOQUE QUE APARECIA AL LADO. admiteNiveles() es
            // false para la madera, asi que apuntar a la tapa de un tronco se
            // caia de esta rama y acababa en previousPos -- el voxel de al
            // lado -- en vez de subir la columna.
            //
            // Lo que decide si una celda apila NO es tener niveles, sino ser
            // un bloque MACIZO: si ocupa su voxel entero, lo siguiente va
            // encima, tenga niveles o no. Con esto un tronco apila sobre otro
            // tronco igual que la piedra sobre la piedra.
            const bool macizoSinNiveles =
                !esNivelParcial(tocado) && !esCeldaDeCapas(tocado) &&
                !admiteNiveles(tocado) && isBlockSolid(tocado) &&
                !isCrossSprite(tocado) && alturaDe(tocado) >= 1.0f;

            // Las celdas de capas (mixta o pila) apilan igual: si les queda
            // sitio, lo siguiente entra dentro; si estan llenas, va encima.
            const bool celdaApilable = esNivelParcial(tocado) ||
                                       esCeldaDeCapas(tocado) ||
                                       admiteNiveles(tocado) ||
                                       macizoSinNiveles;

            if (celdaApilable) {
                // Se mira si el rayo entro por ARRIBA de la capa. La normal
                // apunta hacia el jugador desde el bloque tocado; si tiene
                // componente Y positiva, se estaba mirando su tapa.
                const bool desdeArriba = (result.normal.y > 0);

                if (desdeArriba) {
                    // Se apila EN LA MISMA CELDA: el bloque nuevo se apoya
                    // en la cara de arriba de la capa, sin hueco.
                    //
                    // Si lo que se coloca es del mismo material, se SUBE de
                    // nivel en vez de poner un bloque encima: es lo que hace
                    // que las capas se acumulen.
                    const BlockType enMano =
                        state->inventory.getSelectedBlock();
                    const BlockType base = bloqueBaseDe(tocado);

                    // Un bloque entero sobre un nivel: lo sustituye (ver
                    // enteroQueSustituyeNivel).
                    if (const BlockType entero = enteroQueSustituyeNivel(enMano, tocado);
                        entero != BLOCK_AIR) {
                        g_nivelesCubiertos.cubrir(result.blockPos.x, result.blockPos.y,
                                                  result.blockPos.z, tocado, entero);
                        state->world.setBlock(result.blockPos.x, result.blockPos.y,
                                              result.blockPos.z, entero);
                        state->inventory.consumeSelected();
                        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                        subirSiApilaBajoLosPies(result.blockPos.x, result.blockPos.y,
                                                result.blockPos.z);
                        return;
                    }

                    // ⭐ CELDA YA LLENA: LO SIGUIENTE VA ARRIBA, NUNCA AL LADO
                    //
                    // Una celda MIXTA (dos materiales) o un bloque ENTERO ya
                    // no tienen sitio dentro. Antes esto se escapaba de la
                    // rama y acababa en previousPos -- el voxel de al lado --
                    // machacando lo que hubiera ahi.
                    //
                    // La columna sigue hacia ARRIBA, que es lo unico que
                    // tiene sentido cuando apuntas a la tapa de algo lleno.
                    // Y arranca por su nivel 1 si el material lo admite, para
                    // que se pueda seguir apilando desde ahi igual que antes.
                    //
                    // ⚠️⚠️ "LLENO" SE MIDE EN OCTAVOS, NO POR EL TIPO.
                    //
                    // BUG QUE ESTO CORRIGE: "cuando colocas un nivel distinto
                    // al de abajo, el juego se piensa que es un bloque
                    // completo".
                    //
                    // La condicion era `esMixto(tocado) ||
                    // !esNivelParcial(tocado)`, o sea: toda celda mixta se
                    // daba por llena. Eso valia cuando una mixta era por
                    // fuerza 8 octavos, pero desde que el relleno tiene
                    // altura propia una mixta puede ser "3 de tierra + 2 de
                    // arena" = 5, con TRES OCTAVOS LIBRES.
                    //
                    // Resultado: colocabas un nivel de otro material, la
                    // celda pasaba a mixta, y el siguiente clic ya no entraba
                    // ahi -- se iba a la celda de arriba como si estuviera
                    // llena. Desde fuera se ve exactamente como "el nivel
                    // recien colocado se comporta como un bloque entero".
                    //
                    // `celdaLlena` hace la cuenta de verdad y es la misma que
                    // usan la fusion y el resto de guardas, asi que las tres
                    // no pueden volver a discrepar.
                    if (celdaLlena(tocado)) {
                        const Vec3i arriba(result.blockPos.x,
                                           result.blockPos.y + 1,
                                           result.blockPos.z);

                        if (arriba.y >= CHUNK_HEIGHT) return;

                        const BlockType encima = state->world.getBlock(
                            arriba.x, arriba.y, arriba.z);

                        // ⭐ LA HIERBA NO CUENTA COMO "OCUPADO"
                        //
                        // ESTE ERA EL BUG DEL HUECO ENTRE BLOQUES.
                        //
                        // La comprobacion era `encima == BLOCK_AIR`. Si sobre
                        // la piedra habia una brizna de hierba -- y el mundo
                        // esta sembrado de ellas -- esa celda no era aire, asi
                        // que la rama no colocaba ahi: caia a `placePos =
                        // arriba` y el bloque acababa UN VOXEL MAS ALTO,
                        // dejando en medio un hueco de aire con la hierba
                        // dentro. Dos piedras flotando separadas, que es justo
                        // lo que se veia.
                        //
                        // La vegetacion NO ocupa volumen: es un sprite plano
                        // que se atraviesa. Al construir se sustituye, igual
                        // que ya hace la rama de "vegetacion reemplazable"
                        // cuando se le apunta directamente. Aqui faltaba el
                        // mismo criterio.
                        //
                        // Se excluye lo que SI ocupa sitio (ramas, nopal,
                        // maguey): eso son piezas reales y machacarlas al
                        // apilar seria destruir cosas sin querer.
                        const bool ocupaSitio =
                            esCladodio(encima) || esNopalDeCastilla(encima) || esPiezaPosada(encima) ||
                            isRama(encima) || esRaiz(encima) ||
                            Compuesto::esCompuesto(encima);
                        const bool libre = (encima == BLOCK_AIR) ||
                                           Follaje::desplazableAlColocar(encima) ||   // la copa no ocupa
                                           (isCrossSprite(encima) && !ocupaSitio);

                        // Si arriba ya hay algo solido, esta rama no coloca:
                        // se apunta el destino y sigue el camino normal, que
                        // ya sabe tratar ese caso (y comprueba la colision
                        // con el jugador antes de poner nada).
                        if (libre) {
                            // ⭐⭐ UNA CAPA, NO EL CUBO ENTERO.
                            //
                            // Esta rama entra al apuntar a la TAPA de una
                            // celda llena: el bloque va a la de ENCIMA, que
                            // esta vacia.
                            //
                            // Antes aqui se ponia el cubo COMPLETO, por el
                            // mismo motivo que en el camino principal (el
                            // miedo a dejar una lamina flotando con 13 px de
                            // aire). Y por el mismo motivo ya no aplica: una
                            // capa crece desde el SUELO de su celda, asi que
                            // sobre la tapa del bloque de abajo se apoya sin
                            // dejar ni un pixel de hueco.
                            //
                            // Tenia que cambiar aqui tambien: si no, apuntar
                            // a la tapa de un bloque seguiria dando cubos
                            // enteros y la regla nueva solo valdria para la
                            // mitad de los clics.
                            //
                            // La piedra labrada y el techo de hojas conservan
                            // su excepcion y van enteros (seColocaEntero). El
                            // techo faltaba aqui: apuntando a la tapa de un
                            // bloque nacia como lamina.
                            BlockType aPoner = enMano;
                            if (esTechoDeHojas(aPoner)) {
                                aPoner = BLOCK_TECHO_HOJAS;
                            } else if (admiteNiveles(aPoner) &&
                                       !esNivelParcial(aPoner) &&
                                       !seColocaEntero(aPoner)) {
                                aPoner = conNivel(bloqueBaseDe(aPoner), 1);
                            }

                            state->world.setBlock(arriba.x, arriba.y,
                                                  arriba.z, aPoner);
                            // Si lo que acaba de nacer es una capa, queda
                            // apuntada como apilado del jugador: al picarla
                            // devolvera lo que costo (ver g_nivelesDelJugador).
                            if (esNivelParcial(aPoner))
                                marcarNivelDelJugador(arriba.x, arriba.y,
                                                      arriba.z);
                            state->inventory.consumeSelected();
                            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                            // `arriba` puede ser la celda de los propios pies
                            // (apuntando al suelo que se pisa): entonces la
                            // capa nueva nace dentro del jugador.
                            subirSiApilaBajoLosPies(arriba.x, arriba.y,
                                                    arriba.z);
                            return;
                        }

                        // ⭐ ARRIBA OCUPADO: SE EMPIEZA UNA CAPA EN LA MISMA
                        //    CELDA SI TODAVIA CABE.
                        //
                        // Parte del mismo bug: con un bloque entero encima, la
                        // unica salida era `placePos = arriba` -- una celda
                        // que YA esta ocupada -- asi que el camino normal la
                        // rechazaba y el clic se perdia.
                        //
                        // Si la celda apuntada es un nivel parcial, todavia
                        // tiene sitio dentro: se sube su nivel (o se mezcla)
                        // en vez de intentar salir a una celda llena. Solo si
                        // tampoco cabe ahi se deja el destino de antes.
                        if (esNivelParcial(tocado)) {
                            const BlockType baseT = bloqueBaseDe(tocado);
                            if (enMano == baseT || bloqueBaseDe(enMano) == baseT) {
                                const int nuevo = nivelDe(tocado) + 1;
                                state->world.setBlock(
                                    result.blockPos.x, result.blockPos.y,
                                    result.blockPos.z,
                                    (nuevo > 8) ? baseT : conNivel(baseT, nuevo));
                                // Apilado del jugador: al picarla devolvera
                                // tantos items como capas puso (ver
                                // g_nivelesDelJugador).
                                marcarNivelDelJugador(result.blockPos.x,
                                                      result.blockPos.y,
                                                      result.blockPos.z);
                                state->inventory.consumeSelected();
                                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                                subirSiApilaBajoLosPies(result.blockPos.x,
                                                        result.blockPos.y,
                                                        result.blockPos.z);
                                return;
                            }
                        }

                        // ⭐ UNA MIXTA CON SITIO ADMITE MAS, COMO CUALQUIERA.
                        //
                        // Es la otra mitad del bug: con `celdaLlena` ya no se
                        // desvian arriba las mixtas a medio llenar, asi que
                        // ahora llegan hasta aqui y hay que saber tratarlas.
                        // Sin esto caerian en `placePos = arriba` y el clic
                        // acabaria otra vez en la celda de encima.
                        //
                        // `fusionarNiveles` sabe anadirle material a una
                        // mixta (ver "UNA MIXTA A MEDIO LLENAR: SE LE ANADE
                        // AL RELLENO"), asi que se delega ahi en vez de
                        // repetir la cuenta -- que es como aparecieron las
                        // discrepancias entre guardas.
                        if (esCeldaDeCapas(tocado) && !celdaLlena(tocado)) {
                            const BlockType aFund =
                                esNivelParcial(enMano)
                                    ? enMano
                                    : conNivel(bloqueBaseDe(enMano), 1);
                            const Fusion fm = fusionarNiveles(aFund, tocado);

                            if (fm.tipo == ResultadoFusion::FUSIONADOS) {
                                state->world.setBlock(result.blockPos.x,
                                                      result.blockPos.y,
                                                      result.blockPos.z,
                                                      fm.resultado);
                                marcarNivelDelJugador(result.blockPos.x,
                                                      result.blockPos.y,
                                                      result.blockPos.z);

                                // Lo que no quepa arranca la celda de encima,
                                // que se apoya en esta ya llena.
                                if (fm.sobrante != BLOCK_AIR &&
                                    arriba.y < CHUNK_HEIGHT) {
                                    const BlockType hueco =
                                        state->world.getBlock(arriba.x,
                                                              arriba.y,
                                                              arriba.z);
                                    if (hueco == BLOCK_AIR ||
                                        isCrossSprite(hueco)) {
                                        state->world.setBlock(arriba.x,
                                                              arriba.y,
                                                              arriba.z,
                                                              fm.sobrante);
                                        marcarNivelDelJugador(arriba.x,
                                                              arriba.y,
                                                              arriba.z);
                                    }
                                }

                                state->inventory.consumeSelected();
                                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                                subirSiApilaBajoLosPies(result.blockPos.x,
                                                        result.blockPos.y,
                                                        result.blockPos.z);
                                return;
                            }
                        }

                        placePos = arriba;
                    } else

                    // ========================================================
                    // ⭐⭐ UN BLOQUE ENTERO SOBRE UNA CAPA: SE JUNTAN SIN HUECO
                    // ========================================================
                    // PEDIDO: "que los bloques completos al ser colocados
                    // sobre niveles no floten ni dejen espacio, pero que no se
                    // sobreponga ni el bloque completo ni el nivel: que se
                    // junten bien".
                    //
                    // Hay dos clases de bloque entero y cada una se junta a
                    // su manera, porque una celda solo puede tener lo que su
                    // formato admite.
                    //
                    // --- 1. ADMITE NIVELES PERO VA ENTERO (piedra labrada,
                    //        techo de hojas) ---
                    //
                    // Antes aqui se recortaba a UNA capa de 1/8 antes de
                    // mezclarlo: el jugador ponia un bloque y le salia una
                    // lamina. Ahora entra con sus OCHO octavos en la misma
                    // aritmetica de siempre (fusionarNiveles), que reparte
                    // sin perder ni inventar nada:
                    //
                    //     capa de tierra 3/8 + piedra labrada 8/8 = 11/8
                    //       -> esta celda queda LLENA: tierra abajo, piedra
                    //          justo encima de ella (sin hueco)
                    //       -> los 3/8 que sobran suben como capa de piedra
                    //          a la celda de arriba
                    //
                    // El bloque sigue midiendo un bloque, y empieza
                    // EXACTAMENTE donde acaba la capa.
                    if (seColocaEntero(enMano)) {
                        const BlockType entero = esTechoDeHojas(enMano)
                                               ? BLOCK_TECHO_HOJAS
                                               : bloqueBaseDe(enMano);
                        // Lo que sobra sube y se funde con lo que haya arriba.
                        // Si no tiene donde acabar, el clic no gasta nada.
                        depositarEnColumna(result.blockPos.x, result.blockPos.y,
                                           result.blockPos.z, entero);
                        return;
                    } else

                    // --- 2. NO ADMITE NIVELES (troncos, tablones de los
                    //        pinos sin niveles) ---
                    //
                    // PEDIDO: "que cuando colocas un bloque completo encima de
                    // cualquier nivel, el bloque no elimine el nivel, que solo
                    // se pegue encima".
                    //
                    // (Antes de este pedido el bloque ocupaba la celda de la
                    // capa y la capa salia como items. Se retiro: la capa se
                    // queda.)
                    //
                    // Un tronco no tiene lonchas, pero SI puede ser la capa
                    // de ARRIBA de una celda de capas: ocupa desde donde
                    // acaban las de debajo hasta el techo de la celda, sin
                    // partirse. Asi queda pegado a la capa, sin aire en medio
                    // y sin taparla:
                    //
                    //     ┌────────────┐ 16
                    //     │▓▓ TRONCO ▓▓│  de la capa al techo
                    //     ├────────────┤  3
                    //     │███ TIERRA █│  la capa, intacta
                    //     └────────────┘  0
                    //
                    // Vale sobre un nivel y sobre una celda que ya tenga dos
                    // capas (queda de tres). Con la pila entran las ocho
                    // maderas, no solo pino, encino y oyamel.
                    //
                    // Lo que el formato no sabe guardar (hojas, horno; o una
                    // celda que ya tiene tres capas) sigue por el camino de
                    // siempre: va a la celda de encima, con la capa intacta.
                    if (const BlockType pegado = pegarEncimaDeCapas(enMano, tocado);
                        pegado != BLOCK_AIR) {
                        state->world.setBlock(result.blockPos.x,
                                              result.blockPos.y,
                                              result.blockPos.z, pegado);
                        state->inventory.consumeSelected();
                        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                        subirSiApilaBajoLosPies(result.blockPos.x,
                                                result.blockPos.y,
                                                result.blockPos.z);
                        return;
                    } else

                    if (enMano == base || bloqueBaseDe(enMano) == base) {
                        const int nuevo = nivelDe(tocado) + 1;

                        // ⭐ APILAR NO TIENE TOPE
                        //
                        // Una celda solo aguanta 8 niveles. Antes, al llegar
                        // al octavo la capa se convertia en bloque entero y
                        // ahi se acababa: el siguiente clic se comia el
                        // bloque de la mano SIN COLOCAR NADA, porque esta
                        // rama solo sabia subir de nivel dentro de la celda.
                        //
                        // Ahora, cuando la celda se llena, la siguiente capa
                        // ARRANCA EN EL VOXEL DE ARRIBA con nivel 1. Asi se
                        // puede seguir apilando indefinidamente, celda tras
                        // celda, que es lo que uno espera al mantener el
                        // clic: la columna crece y no se pierde nada.
                        if (nuevo > 8) {
                            const Vec3i arriba(result.blockPos.x,
                                               result.blockPos.y + 1,
                                               result.blockPos.z);
                            const BlockType encima = state->world.getBlock(
                                arriba.x, arriba.y, arriba.z);

                            // ⭐ La hierba no estorba: se sustituye, igual que
                            // en la rama de arriba. Sin esto, al llenar una
                            // celda bajo una brizna el clic se perdia: no
                            // colocaba nada y el jugador no entendia por que.
                            const bool ocupaSitio2 =
                                esCladodio(encima) ||
                                esNopalDeCastilla(encima) || esPiezaPosada(encima) ||
                                isRama(encima) || esRaiz(encima) ||
                                Compuesto::esCompuesto(encima);
                            const bool libre2 =
                                (encima == BLOCK_AIR) ||
                                (isCrossSprite(encima) && !ocupaSitio2);

                            // ⭐ SI ARRIBA HAY ALGO, LA CELDA SE LLENA IGUAL.
                            //
                            // BUG QUE ESTO CORRIGE: no se podian colocar
                            // niveles si habia un bloque entero encima. La
                            // celda estaba en el nivel 8 y el sitio de arriba
                            // ocupado, asi que esta rama salia SIN HACER NADA:
                            // el clic se perdia y el jugador no entendia por
                            // que un hueco de un bloque no se podia rellenar.
                            //
                            // El caso es justo el de rellenar bajo un techo, y
                            // ahi la respuesta correcta no es "no cabe" sino
                            // COMPLETAR la celda: ocho octavos son un bloque
                            // entero, y encaja exacto con lo de arriba sin
                            // dejar hueco. Es ademas lo que pide la regla de
                            // que nada quede flotando.
                            if (libre2 && arriba.y < CHUNK_HEIGHT) {
                                state->world.setBlock(arriba.x, arriba.y,
                                                      arriba.z,
                                                      conNivel(base, 1));
                                marcarNivelDelJugador(arriba.x, arriba.y,
                                                      arriba.z);
                                state->inventory.consumeSelected();
                                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                                subirSiApilaBajoLosPies(arriba.x, arriba.y,
                                                        arriba.z);
                            } else {
                                // Arriba ocupado: se remata ESTA celda como
                                // bloque entero en vez de perder el clic.
                                state->world.setBlock(result.blockPos.x,
                                                      result.blockPos.y,
                                                      result.blockPos.z,
                                                      base);
                                state->inventory.consumeSelected();
                                state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                                // La celda pasa de 7/8 a llena justo bajo los
                                // pies: es el caso que mas atasca.
                                subirSiApilaBajoLosPies(result.blockPos.x,
                                                        result.blockPos.y,
                                                        result.blockPos.z);
                            }
                            return;
                        }

                        state->world.setBlock(result.blockPos.x,
                                              result.blockPos.y,
                                              result.blockPos.z,
                                              conNivel(base, nuevo));
                        marcarNivelDelJugador(result.blockPos.x,
                                              result.blockPos.y,
                                              result.blockPos.z);
                        state->inventory.consumeSelected();
                        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                        // La capa acaba de crecer: si era la que pisa el
                        // jugador, sube con ella en vez de quedarse dentro.
                        subirSiApilaBajoLosPies(result.blockPos.x,
                                                result.blockPos.y,
                                                result.blockPos.z);
                        return;
                    }

                    // ⭐ MATERIAL DISTINTO: SE QUEDA EN LA MISMA CELDA
                    //
                    // Aqui estaba el bloque flotando. El material nuevo se
                    // iba al voxel de ARRIBA -- un salto de 16 px -- mientras
                    // la capa de abajo medía 5, así que quedaban 11 px de
                    // aire a la vista.
                    //
                    // Ahora los dos comparten celda: abajo la capa que ya
                    // había, y de ahí hasta el techo el material nuevo. Al
                    // empezar EXACTAMENTE donde acaba la otra, no queda hueco
                    // y no puede flotar.
                    //
                    //     ┌────────────┐ 16
                    //     │▒▒▒ ARENA ▒▒│  el que se acaba de poner
                    //     ├────────────┤  5
                    //     │███ TIERRA █│  la capa de antes
                    //     └────────────┘  0
                    // ⚠️⚠️ POR `fusionarNiveles`, NO POR `mixto`.
                    //
                    // Aqui habia una llamada a `mixto(base, nivelDe(tocado),
                    // bloqueBaseDe(enMano))`, y tenia el mismo bug que ya se
                    // corrigio en la otra rama de material distinto (ver "EL
                    // NIVEL COLOCADO SIGUE SIENDO NIVEL"): `bloqueBaseDe`
                    // descarta el nivel de lo que se coloca, y el relleno de
                    // una celda mixta va SIEMPRE de la capa al techo. Poner
                    // una lamina de arena sobre una capa de tierra llenaba
                    // los siete octavos que quedaban -- el jugador colocaba
                    // 3 px y le salia un bloque casi entero.
                    //
                    // `fusionarNiveles` es la misma aritmetica que usa la
                    // arena al CAER: cada material conserva su altura y lo
                    // que no cabe sube a la celda de arriba. Con esto las dos
                    // ramas de material distinto --colocar de lado y colocar
                    // encima-- hacen por fin lo mismo, que es lo que se pidio
                    // al decir que los niveles "se junten sin sobreponer uno".
                    const BlockType aFundir =
                        esNivelParcial(enMano) ? enMano
                                               : conNivel(bloqueBaseDe(enMano), 1);
                    const Fusion fusAqui = fusionarNiveles(aFundir, tocado);
                    // ⭐ SUBE_ENTERO tambien cuenta: significa "aqui ya no
                    // cabe, ponlo arriba con su nivel intacto". Antes ese
                    // caso devolvia NO_FUSIONA y la cadena de apilado se
                    // cortaba -- era una de las barreras.
                    if (fusAqui.tipo == ResultadoFusion::FUSIONADOS ||
                        fusAqui.tipo == ResultadoFusion::SUBE_ENTERO) {
                        // Lo que no cabe sube y se funde con lo que encuentre.
                        // Antes, si arriba no estaba vacio, se gastaba el item
                        // y ese material desaparecia.
                        depositarEnColumna(result.blockPos.x, result.blockPos.y,
                                           result.blockPos.z, aFundir);
                        return;
                    }

                    // Si la pareja no se puede mezclar (el material nuevo no
                    // admite niveles: una planta, agua...), va al voxel de
                    // encima como siempre.
                    placePos = Vec3i(result.blockPos.x,
                                     result.blockPos.y + 1,
                                     result.blockPos.z);
                }
            }
        }

        // NOTA: las pencas que coloca el jugador NO se combinan entre si.
        // Se pueden poner pegadas, pero cada una ocupa su propio bloque y
        // conserva su forma. Una penca suelta no esta plantada: no forma
        // parte de una mata, asi que no tiene sentido que se fusione con la
        // de al lado como si hubieran crecido juntas.
        //
        // Las matas de varias pencas siguen existiendo, pero solo donde de
        // verdad crecen: en la GENERACION del nopal (ver "MATAS DE VARIAS
        // PENCAS"), no al construir.

        // ⭐ VEGETACIÓN REEMPLAZABLE
        // Si se apunta directamente a un sprite en cruz (hierba, flor), el
        // bloque nuevo lo SUSTITUYE en vez de colocarse delante. Como la
        // vegetación no ocupa volumen, colocar un bloque "pegado" a ella
        // dejaría un hueco y se sentiría como que el juego ignora el clic.
        {
            BlockType targetBlock = state->world.getBlock(
                result.blockPos.x, result.blockPos.y, result.blockPos.z);

            // EXCEPCION: el cladodio y el fruto SI ocupan volumen (son una
            // caja de 5/16, no un plano), y encadenan entre si. Si se
            // sustituyeran, seria imposible construir una penca a partir de
            // otra: cada clic reemplazaria la anterior en vez de anadir.
            // Ahora que ramas y nopal SI ocupan volumen, ninguno debe ser
            // sustituido: el bloque nuevo se coloca al lado, como con
            // cualquier bloque solido. Solo la hierba se reemplaza.
            const bool encadenable = (esPlantaEnAgua(targetBlock) ||
                                      esCladodio(targetBlock) ||
                                      esNopalDeCastilla(targetBlock) || esPiezaPosada(targetBlock) ||
                                      isRama(targetBlock));

            if (isCrossSprite(targetBlock) && !encadenable) {
                placePos = result.blockPos;
            }
        }

        // ====================================================================
        // ⭐ ¿EL BLOQUE COMPLETO CAE DENTRO DEL JUGADOR?
        // ====================================================================
        // La caja se construye con la hitbox REAL de la fisica (0.6 de ancho,
        // y la altura agachado cuando toca), no con `Player::WIDTH/HEIGHT`:
        // esas dos constantes estan marcadas como obsoletas en su propia
        // declaracion ("sin efecto en la fisica") y daban 0.5, asi que este
        // test y la colision de verdad no decidian lo mismo en los bordes.
        //
        // Se usa `celdaPisaAlJugador`, que es la MISMA prueba que emplean la
        // fisica de caida y el resto del motor. Antes habia aqui un AABB
        // escrito a mano: dos copias de la misma regla es justo el patron que
        // este archivo ya ha pagado caro varias veces.
        float anchoJug = 0.6f, altoJug = 1.8f;
        if (g_playerController) {
            const PlayerSys::MovementConfig& mc = g_playerController->getConfig();
            anchoJug = mc.width;
            altoJug  = g_playerController->getState().isProne ? mc.proneHeight
                     : g_playerController->getState().isCrouching
                     ? mc.crouchHeight : mc.height;
        }
        const Render::CajaJugador cajaJug = Render::cajaDelJugador(
            state->player.position.x, state->player.position.y,
            state->player.position.z, anchoJug, altoJug);

        // ⭐⭐ UNA CAPA SE PRUEBA DONDE VA A CAER, NO DONDE SE APUNTA.
        //
        // Una capa nunca se queda en el aire: baja hasta posarse (ver "UNA CAPA
        // NUNCA NACE CON HUECO DEBAJO"), y si se posa sobre otra capa con sitio
        // se funde con ella. Pero esta prueba miraba la celda APUNTADA: una
        // capa a la altura del pecho se rechazaba por "caer dentro del jugador"
        // aunque iba a acabar en el suelo, a sus pies.
        //
        // Los bloques enteros no bajan, asi que para ellos sigue siendo la celda
        // apuntada.
        int yPrueba = placePos.y;
        const BlockType aPoner = state->inventory.getSelectedBlock();
        const bool seraCapa = esNivelParcial(aPoner) ||
                              (admiteNiveles(aPoner) && !seColocaEntero(aPoner));
        {
            if (seraCapa) {
                const BlockType aqui = state->world.getBlock(
                    placePos.x, yPrueba, placePos.z);
                if (aqui == BLOCK_AIR || isCrossSprite(aqui)) {
                    for (int i = 0; i < 8 && yPrueba > 0; ++i) {
                        const BlockType abajo = state->world.getBlock(
                            placePos.x, yPrueba - 1, placePos.z);
                        if (abajo != BLOCK_AIR && !isCrossSprite(abajo)) {
                            // Va a fundirse con esa capa: ahi es donde crece.
                            if (celdaAdmiteMas(abajo) &&
                                (esNivelParcial(abajo) || esCeldaDeCapas(abajo)))
                                --yPrueba;
                            break;
                        }
                        --yPrueba;
                    }
                }
            }
        }

        bool intersects = Render::celdaPisaAlJugador(
            placePos.x, yPrueba, placePos.z, cajaJug);

        // ====================================================================
        // ⭐⭐ UN BLOQUE ENTERO BAJO LOS PIES TAMBIEN TE SUBE ENCIMA
        // ====================================================================
        // LO QUE SE PIDIO: lo mismo que ya hacen los niveles, pero con los
        // bloques completos.
        //
        // EL COMPORTAMIENTO DE ANTES: si el cubo caia dentro del jugador, el
        // clic NO HACIA NADA. Ni colocaba, ni avisaba, ni gastaba el item --
        // un no-op silencioso. Mirando al suelo y manteniendo el clic derecho,
        // la columna no crecia y no habia forma de saber por que.
        //
        // AHORA: si el cubo va DEBAJO (solapa por los pies, no por el pecho) y
        // el jugador cabe encima, se coloca y el jugador sube. Es el pilar de
        // toda la vida, pero sin tener que saltar -- que es exactamente lo que
        // se pidio.
        //
        // ⚠️ SOLO POR DEBAJO, Y ESTO NO ES UN DETALLE.
        //
        // Un bloque que te intersecta a la altura del PECHO no es un suelo que
        // crece: es alguien tapiandose a si mismo. Subir al jugador ahi seria
        // empujarlo hacia arriba por colocar de frente, que no es construir
        // sino un ascensor involuntario. Ese caso se sigue rechazando igual
        // que siempre.
        //
        // La frontera es la misma que ya usa `sostieneAlJugador` para el
        // andamio: la celda tiene que empezar en los pies o por debajo. Asi un
        // cubo puesto en la celda de los pies (que es donde apunta la mira al
        // mirar al suelo) sube, y uno puesto a la altura del torso no.
        if (intersects) {
            // Un cubo llega al techo de su celda. Una capa solo hasta donde
            // suma con lo que ya hay: subir un bloque entero por un octavo
            // rechazaria el clic bajo cualquier techo bajo.
            int octavosFinal = 8;
            if (seraCapa) {
                octavosFinal = octavosOcupados(state->world.getBlock(
                                   placePos.x, yPrueba, placePos.z)) + 1;
                if (octavosFinal > 8) octavosFinal = 8;
            }
            const float superficie =
                (float)yPrueba + (float)alturaNivelPx(octavosFinal) / 16.0f;
            const float subida     = superficie - cajaJug.minY;

            // La capa acaba por debajo de los pies: no toca al jugador.
            if (seraCapa && subida <= 0.0f) intersects = false;

            // Que nazca en los pies o mas abajo, y que la subida sea de
            // escalon. `+1` porque la celda de los pies empieza justo en
            // minY y tiene que entrar.
            const bool naceBajoLosPies =
                ((float)yPrueba <= cajaJug.minY + 0.001f);

            if (naceBajoLosPies && subida > 0.0f && subida <= 1.05f + 1e-4f) {
                // ¿Cabe el cuerpo entero en su nueva altura? Se miran las
                // celdas que ocuparia, saltandose la que se va a colocar.
                const float nuevaY = state->player.position.y + subida;
                const int pies   = (int)floorf(nuevaY + 0.001f);
                const int cabeza = (int)floorf(nuevaY + altoJug - 0.001f);

                bool cabe = true;
                for (int y = pies; y <= cabeza && cabe; ++y) {
                    if (y == yPrueba) continue;
                    if (isBlockSolid(state->world.getBlock(placePos.x, y,
                                                           placePos.z)))
                        cabe = false;
                }

                // ============================================================
                // ⭐⭐ SI HAY TECHO, EL PILAR SE PARA AQUI
                // ============================================================
                // PEDIDO: "si colocas bloques debajo de ti y subes, y arriba en
                // la cabeza hay un nivel o bloque, que ya no te permita colocar
                // bloques encima tuyo".
                //
                // EL CASO QUE ESTO EVITA. Construyendo un pilar hacia arriba
                // bajo una cornisa, un techo o una capa:
                //
                //     ███████  <- el techo
                //              <- un hueco
                //       O      <- el jugador, subiendo
                //      ███     <- el pilar
                //
                // Con el ultimo bloque el jugador sube y su cabeza entra en el
                // techo. Quedaba SOFOCADO: dentro de la roca, sin aire y sin
                // forma de salir salvo picando.
                //
                // El bucle de arriba NO lo cazaba, y conviene entender por que:
                // recorre de `pies` a `cabeza` DESPUES de subir, pero ambos se
                // calculan con `altoJug`, que agachado mide menos. En el borde
                // --cuando el techo esta justo a la altura de la coronilla-- la
                // celda del techo cae fuera del rango por milesimas y el pilar
                // se dejaba crecer igual.
                //
                // ⚠️ SE MIRA UNA CELDA POR ENCIMA DE LA CABEZA, NO LA CABEZA.
                //
                // La de la cabeza ya la cubre el bucle. Lo que falta es la
                // SIGUIENTE: si ahi hay algo macizo, el jugador cabe ahora pero
                // no podra dar el siguiente paso, y cada bloque que coloque lo
                // acerca mas a quedarse encajado. Pararlo aqui es lo que
                // convierte "te quedas atrapado" en "el clic no hace nada".
                //
                // ⚠️ Y SOLO AFECTA AL PILAR BAJO LOS PIES. Esta rama es la del
                // bloque que te SUBE; colocar de frente, de lado o en el suelo
                // no pasa por aqui y sigue igual. Tampoco se toca el minado: si
                // el jugador pica el techo, el hueco aparece y el pilar vuelve
                // a crecer sin mas.
                if (cabe) {
                    const int sobreLaCabeza = cabeza + 1;
                    if (sobreLaCabeza < CHUNK_HEIGHT) {
                        const BlockType techo = state->world.getBlock(
                            placePos.x, sobreLaCabeza, placePos.z);

                        // Cuenta como techo cualquier cosa que ocupe su celda:
                        // un cubo macizo, una celda mixta o una capa parcial.
                        // Un nivel de 3 px basta para golpearse la cabeza, asi
                        // que `esNivelParcial` entra igual que lo demas -- es
                        // literalmente lo que se pidio ("un nivel/bloque").
                        if (isBlockSolid(techo) || esNivelParcial(techo) ||
                            esCeldaDeCapas(techo))
                            cabe = false;
                    }
                }

                // Si cabe, se deja pasar al camino normal de colocacion: asi
                // el bloque entra por la MISMA ruta que cualquier otro (agua
                // desplazada, sonido, pasto tapado, soporte...) y no hay una
                // segunda copia de todo eso aqui. La subida se aplica despues,
                // ya con el bloque puesto.
                if (cabe) intersects = false;
            }
        }

        if (!intersects) {
            BlockType blockToPlace = state->inventory.getSelectedBlock();

            // ⭐ EL NOPAL Y EL MAGUEY SE COLOCAN CON EL MISMO CODIGO (ver
            // posadoAlColocar en BlockType.h): el nopal de Castilla, la penca
            // de nopal y las pencas de maguey quedan posados y se ven como su
            // item en 3D, acostado. Aqui se decide en que bloque se convierte
            // lo que hay en la mano; todo lo demas del camino es comun.
            const BlockType enLaMano = blockToPlace;
            const BlockType posado = posadoAlColocar(blockToPlace, tocaAgua(
                [&](int dx, int dy, int dz) {
                    return state->world.getBlock(placePos.x + dx, placePos.y + dy, placePos.z + dz);
                }));
            // (Lo de compartir celda, justo debajo, sigue viendo lo de siempre:
            // la penca de maguey ya convertida y el resto como item.)
            if (esPencaDeMaguey(blockToPlace)) blockToPlace = posado;

            // ⭐ UNA FLOR SE PLANTA: de la flor cortada nace un BROTE, que
            // crece solo. "En donde sea": sobre cualquier bloque macizo.
            if (esItemDeFlor(blockToPlace)) {
                if (!sueloDeFlor(state->world.getBlock(placePos.x, placePos.y - 1, placePos.z))) return;
                blockToPlace = Compuesto::Flor::crear((uint16_t)especieDeItemDeFlor(blockToPlace),
                                                      Compuesto::Flor::BROTE, (uint16_t)(rand() & 3));
            }

            // Una pieza de la mesa de refineria se coloca DE FRENTE a quien la
            // pone: la escalera sube alejandose de el y la pared queda al fondo.
            if (Formas::esPieza(blockToPlace))
                blockToPlace = Formas::alColocar(blockToPlace, direction.x, direction.z, result.normal.y, alturaApuntada);
            // ⭐ EL HORNO SE COLOCA CON LA BOCA HACIA EL JUGADOR, como en
            // Minecraft: mira al lado contrario de la mirada de quien lo pone.
            if (blockToPlace == BLOCK_HORNO)
                blockToPlace = hornoCon(giroDeHornoAlColocar(direction.x, direction.z), false);

            // ================================================================
            // DOS BLOQUES EN EL MISMO ESPACIO
            // ================================================================
            // Si se apunta a una hoja de ixtle y se coloca algo que puede
            // convivir con ella, el bloque nuevo NO va al hueco de al lado:
            // entra en la MISMA celda. Las dos piezas comparten voxel y cada
            // una conserva su caja, asi que se siguen pudiendo seleccionar y
            // romper por separado.
            //
            // Funciona porque la roseta del ixtle es abierta: entre hoja y
            // hoja quedan huecos donde cabe otra planta sin solaparse.
            {
                const BlockType destino = state->world.getBlock(
                    result.blockPos.x, result.blockPos.y, result.blockPos.z);
                const BlockType junto = combinar(destino, blockToPlace);
                if (junto != BLOCK_AIR) {
                    state->world.setBlock(result.blockPos.x,
                                          result.blockPos.y,
                                          result.blockPos.z, junto);
                    state->inventory.consumeSelected();
                    state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                    return;
                }
            }

            // ================================================================
            // LA PUNTA DE IXTLE, UNA VEZ ROTA, NO SE VUELVE A CONECTAR
            // ================================================================
            // La punta es la espina terminal de la hoja: crece SIENDO parte de
            // ella. Al arrancarla se lleva su union, asi que ya no puede
            // volver a rematar una hoja: se coloca suelta, como cualquier
            // objeto, pero nunca vuelve a formar planta.
            //
            // Se traduce en una regla simple: la punta que el JUGADOR coloca
            // no puede ir pegada a un ixtle. Las que crecen en el mundo no
            // pasan por aqui -- las siembra la generacion -- asi que las matas
            // naturales conservan sus espinas.
            // ⭐ YA NO HACE FALTA COMPROBAR NADA AQUI.
            //
            // La punta de ixtle (y el resto del ixtle viejo) dejo de ser
            // colocable: isPlaceableItem la rechaza, asi que este camino no
            // se alcanza nunca con ella. La regla de "no se vuelve a
            // conectar" se cumple sola, porque no se puede poner.

            // ================================================================
            // UNA PENCA EN EL AGUA SE LAVA AL INSTANTE
            // ================================================================
            // Meter un nopal en agua le quita las espinas: es lo que se hace
            // en la cocina antes de comerlo. Aqui la penca se convierte en el
            // acto en NOPAL MOJADO, que ya viene limpio y se rompe en 1.5 s en
            // vez de 3.
            //
            // Cuenta como agua tanto el hueco donde se coloca (si estaba
            // inundado) como cualquiera de sus seis caras: basta con que la
            // penca toque el agua para que se moje.
            //
            // Y SECA TAMPOCO SE QUEDA COMO FRUTO: ese ID es la penca que nace de
            // la mata y se une a ella. Puesta a mano es BLOCK_NOPAL_PUESTO.
            // (La conversion la hizo posadoAlColocar, arriba: seca queda
            // BLOCK_NOPAL_PUESTO y tocando agua BLOCK_NOPAL_MOJADO.)
            blockToPlace = posado;
            (void)enLaMano;

            // TIRAS EN REMOJO: si se colocan tocando agua, empiezan a
            // desbabarse. A los 10 segundos sueltan la baba y quedan limpias.
            if (blockToPlace == BLOCK_NOPAL_TIRAS) {
                const bool enAgua = tocaAgua(
                    [&](int dx, int dy, int dz) {
                        return state->world.getBlock(placePos.x + dx,
                                                     placePos.y + dy,
                                                     placePos.z + dz);
                    });
                if (enAgua) {
                    g_tirasDesbabando.push_back({ placePos.x, placePos.y,
                                                  placePos.z,
                                                  g_tiempoJugadoSegundos });
                }
            }

            // ⭐ UNA PENCA LIMPIA COLOCADA EMPIEZA A SECARSE
            //
            // Vale tanto si viene del desbabado como si el jugador la
            // coloca a mano: en cuanto esta puesta al aire, los 20 segundos
            // corren. Se apunta aqui para que el secado no dependa de por
            // donde haya llegado la penca al mundo.
            if (blockToPlace == BLOCK_NOPAL_SIN_BABA) {
                g_pencasSecandose.push_back({ placePos.x, placePos.y,
                                              placePos.z,
                                              g_tiempoJugadoSegundos });
            }

            // ⭐ LA PENCA DE NOPAL SE PLANTA (ver NopalCreciendo)
            //
            // Solo en un suelo donde crece un nopal; en cualquier otro sitio
            // no se coloca. Puesta suelta seria una pieza de planta que al
            // romperla daria Nopal de Castilla de la nada.
            //
            // ⭐ YA NO SE CONVIERTE EN LA BASE AL COLOCARLA. PEDIDO: "arregla
            // que la penca de nopal no coloque el bloque de nivel raro, que de
            // el item 3D acostado". La base del nopal lleva el suelo
            // incrustado y recien puesta era un bloque raro donde el jugador
            // esperaba ver su penca. Ahora queda POSADA (BLOCK_PENCA_NOPAL_PUESTA)
            // y se puede poner en cualquier sitio, como el nopal de Castilla.
            // Sobre un suelo donde crece un nopal, ademas, queda plantada: se
            // apunta aqui y es el crecimiento quien, cuando le toca brotar, la
            // cambia por la base (ver "LAS PENCAS PLANTADAS CRECEN").
            if (blockToPlace == BLOCK_PENCA_NOPAL_PUESTA) {
                const BlockType suelo = state->world.getBlock(placePos.x, placePos.y - 1, placePos.z);
                if (esSueloParaNopal(suelo))
                    g_nopalesCreciendo.push_back({ placePos.x, placePos.y, placePos.z,
                                                   g_tiempoJugadoSegundos });
            }

            // ====================================================================
            // ⭐⭐ UN BLOQUE COMPLETO SE COLOCA COMPLETO
            // ====================================================================
            // BUG REPORTADO: los bloques quedan separados o desalineados al
            // ponerlos uno encima de otro.
            //
            // LA CAUSA, y NO es de coordenadas. El mallado es exacto: la cara
            // de arriba de la celda `layer` se emite en `layer + 1` y la de
            // abajo de la celda siguiente en `layer`. Mismo numero, mismo
            // float, cero hueco (ver `emitQuad`). La base del chunk es
            // `position.x * CHUNK_SIZE`, multiplicacion entera sin redondeo.
            //
            // El problema era ESTA LINEA: convertia TODO bloque colocado en su
            // NIVEL 1, que mide 3 px de 16 (ver `alturaNivelPx`). Asi que el
            // jugador pedia un cubo y recibia una lamina fina. Dos laminas
            // apiladas dejan 13 px de aire entre ellas -- la "separacion" de la
            // captura. No faltaba precision: faltaba bloque.
            //
            // La intencion original era buena (poder hacer capas finas de
            // piedra o tablon) pero el reparto estaba al reves: la capa fina
            // era el caso POR DEFECTO y el cubo entero no se podia colocar.
            //
            // ------------------------------------------------------------------
            // EL REPARTO CORRECTO
            // ------------------------------------------------------------------
            //   - Apuntando a la TAPA de una capa parcial del mismo material,
            //     se sigue subiendo esa capa de nivel. Eso lo resuelve el bloque
            //     "COLOCAR SOBRE UN NIVEL PARCIAL" de mas arriba, que se
            //     ejecuta ANTES que esto y hace `return`: el camino de las
            //     capas finas sigue intacto.
            //   - En cualquier otro sitio --suelo raso, sobre un cubo, de
            //     lado-- se coloca el bloque ENTERO, que es lo que el jugador
            //     tiene en la mano y lo que ve en el inventario.
            //
            // Asi dos bloques contiguos comparten EXACTAMENTE el limite de sus
            // celdas, sin hueco, sin solape y sin agrandar nada: el cubo mide
            // 1.0 de celda, que es su medida de siempre.
            //
            // ⚠️ LO QUE NO SE TOCA. Plantas, agua, lava, guijarros y todo lo
            // que no llena su celda a proposito no pasaba por aqui ni pasa
            // ahora: `admiteNiveles` es falso para ellos. Esta correccion solo
            // afecta a los macizos de geometria cubica.
            //
            // ====================================================================
            // ⭐⭐ Y AHORA, LA VUELTA DE LAS CAPAS: NIVEL A NIVEL SOBRE EL SUELO
            // ====================================================================
            // PEDIDO: "que si tienes bloques que tienen niveles, al colocarlos
            // sea nivel por nivel como antes, pero sin eliminar las
            // correcciones".
            //
            // Las dos cosas son compatibles porque el fallo NUNCA fue colocar
            // una capa: fue colocar una capa DONDE NO TOCABA. La separacion de
            // 13 px salia de poner una lamina FLOTANDO sobre una celda ya
            // llena, no de las laminas en si.
            //
            // Asi que la regla se afina en vez de volver atras:
            //
            //   SOBRE ALGO LLENO (un cubo, una celda mixta)  -> BLOQUE ENTERO.
            //       Ahi una lamina quedaria colgada con aire debajo: es el bug
            //       que se arreglo y no vuelve.
            //
            //   SOBRE EL SUELO O APOYADO EN UNA CAPA          -> NIVEL 1.
            //       Aqui la lamina SE APOYA, no flota. Es el comportamiento de
            //       antes y el que permite hacer capas finas, rampas y
            //       entrelazar materiales distintos.
            //
            // El resto de combinaciones --subir una capa existente, mezclar dos
            // materiales en la misma celda, el sobrante que sube a la de
            // arriba-- las resuelven `fusionarNiveles` y la rama de "COLOCAR
            // SOBRE UN NIVEL PARCIAL", que se ejecutan ANTES y hacen `return`.
            // ⭐⭐ REESCRITO: UN BLOQUE CON NIVELES SE COLOCA SIEMPRE COMO
            //    CAPA. SIN EXCEPCIONES SALVO UNA.
            //
            // PEDIDO: "que el jugador no coloque los bloques que tienen
            // niveles; los niveles deben colocarse siempre y no un bloque
            // completo. Solo una excepcion: la piedra labrada".
            //
            // LO QUE HABIA ANTES, Y POR QUE SE VA. La regla miraba lo que
            // habia DEBAJO del destino: sobre algo lleno ponia el CUBO
            // ENTERO, y solo sobre suelo parcial o aire ponia la capa. Nacio
            // para evitar que una lamina quedara "colgada con aire debajo".
            //
            // Ese miedo ya no aplica: una capa crece desde el SUELO de su
            // celda hacia arriba (ver alturaDe), asi que puesta encima de un
            // cubo se apoya en su cara superior exactamente igual que se
            // apoya en el terreno. No queda ni un pixel de aire en medio. El
            // bug original era poner la lamina en la celda EQUIVOCADA, no la
            // lamina en si, y de eso se encargan las ramas de apilado que
            // corren antes.
            //
            // Resultado: poner tierra, piedra, arena o grava deja SIEMPRE una
            // capa de 3 px que crece al seguir poniendo. Para tener un bloque
            // macizo hay que apilar sus ocho octavos, que es justo la mecanica
            // que se quiere.
            //
            // ⭐ LA EXCEPCION: LA PIEDRA LABRADA.
            //
            // Es el material de CONSTRUCCION del juego --lo que sale de picar
            // piedra y de juntar cuatro cascotes-- y con el se levantan muros
            // y suelos. Obligar a ocho clics por bloque haria inviable
            // construir cualquier cosa. Va entera, como siempre.
            //
            // Y una segunda excepcion: el techo de hojas, que se coloca
            // siempre como bloque completo (ver abajo).
            if (admiteNiveles(blockToPlace) && !esNivelParcial(blockToPlace) &&
                !seColocaEntero(blockToPlace) &&
                placePos.y > 0) {
                blockToPlace = conNivel(bloqueBaseDe(blockToPlace), 1);
            }

            // ================================================================
            // ⭐⭐ EL TECHO DE HOJAS SE COLOCA COMO BLOQUE COMPLETO
            // ================================================================
            // PEDIDO: "que si se coloque se ponga y sea ahora un bloque
            // completo".
            //
            // Se coloca donde sea, y va siempre ENTERO: el ID base
            // `BLOCK_TECHO_HOJAS`, que es el nivel 8 de la familia. Si se
            // sostiene o cae lo decide despues `techoSostenido`.
            //
            // Ya no se colocan ni la lamina colgada ni la variante apoyada
            // `BLOCK_TECHO_SUELO`. Los IDs se conservan porque los mundos
            // guardados pueden tenerlos, y se siguen dibujando y picando
            // igual; lo que cambia es solo lo que nace al colocar.
            if (esTechoDeHojas(blockToPlace)) {
                blockToPlace = BLOCK_TECHO_HOJAS;
            }

            // ================================================================
            // ⭐ NADA SE QUEDA FLOTANDO SOBRE UNA CAPA
            // ================================================================
            // BUG QUE ESTO CORRIGE: al poner un bloque sobre un nivel parcial,
            // el bloque nuevo ocupaba la celda de arriba ENTERA mientras la
            // capa de abajo medía 3 px. Entre los dos quedaban 13 px de aire a
            // la vista: el bloque se veia flotando sobre la capa.
            //
            // La solucion no es bajar el bloque -- una celda no puede estar a
            // media altura -- sino METERLO EN LA MISMA CELDA que la capa. Para
            // eso existen las celdas mixtas: abajo el material que ya estaba,
            // y de ahi al techo el nuevo. Al empezar EXACTAMENTE donde acaba la
            // otra, no puede quedar hueco.
            //
            //     ┌────────────┐ 16
            //     │▒▒ NUEVO ▒▒▒│  lo que se acaba de poner
            //     ├────────────┤  3
            //     │██ LA CAPA ██│  el nivel que ya estaba
            //     └────────────┘  0
            //
            // Solo aplica si la celda de abajo es una capa parcial CON SITIO y
            // los dos materiales se pueden mezclar. Si no, se coloca como
            // siempre.
            if (placePos.y > 0) {
                const BlockType debajo = state->world.getBlock(
                    placePos.x, placePos.y - 1, placePos.z);

                const BlockType actual = state->world.getBlock(
                    placePos.x, placePos.y, placePos.z);

                // La celda destino tiene que estar libre: si ya hay algo, este
                // no es el caso de "flotando sobre una capa".
                const bool destinoLibre =
                    (actual == BLOCK_AIR) || isCrossSprite(actual);

                // ⚠️⚠️ SOLO APUNTANDO HACIA ARRIBA. ANTES NO MIRABA LA CARA,
                //      Y ESE ERA EL BUG DE LOS LADOS.
                //
                // BUG QUE ESTO CORRIGE: "no permite colocar niveles a los
                // lados de un bloque completo".
                //
                // Esta rama existe para que nada quede FLOTANDO sobre una
                // capa: si apuntas a la cara de arriba de una lamina, el
                // material nuevo entra en SU celda en vez de colgarse encima.
                // Para eso es correcta.
                //
                // Pero no miraba por donde habia entrado el rayo, asi que
                // tambien se disparaba apuntando AL COSTADO de un cubo:
                //
                //      [cubo] <- apuntas aqui, de lado
                //      [capa] <- y como debajo del destino hay una capa...
                //
                //   ...el nivel no se ponia donde apuntabas: se iba a subir
                //   esa capa de abajo. Desde fuera se ve como "no me deja
                //   poner niveles al lado de un bloque".
                //
                // `normal.y > 0` = el rayo entro por una cara SUPERIOR, que
                // es el unico caso donde "flotar encima" puede pasar. De
                // lado (normal.x o normal.z) y por debajo, el bloque va
                // donde el jugador apunta.
                const bool apuntaHaciaArriba = (result.normal.y > 0);

                if (apuntaHaciaArriba && destinoLibre &&
                    esNivelParcial(debajo) && !esCeldaDeCapas(debajo)) {
                    const BlockType baseAbajo = bloqueBaseDe(debajo);
                    const int nivelAbajo = nivelDe(debajo);

                    // Mismo material: sube el nivel de la capa de abajo en vez
                    // de crear un bloque nuevo encima. Es lo que hace que las
                    // capas se acumulen sin escalones de aire.
                    //
                    // ⚠️ SOLO SI LO QUE SE PONE ES UNA CAPA. Un bloque entero
                    // del mismo material (piedra labrada sobre su capa) no
                    // suma un octavo: suma OCHO, y eso lo reparte la fusion
                    // de abajo (llena esta celda y sube el resto).
                    if (esNivelParcial(blockToPlace) &&
                        bloqueBaseDe(blockToPlace) == baseAbajo &&
                        nivelAbajo >= 1 && nivelAbajo < 8) {
                        state->world.setBlock(
                            placePos.x, placePos.y - 1, placePos.z,
                            (nivelAbajo + 1 >= 8) ? baseAbajo
                                                  : conNivel(baseAbajo, nivelAbajo + 1));
                        // El jugador acaba de subir esta capa: cuenta como
                        // apilado suyo aunque la primera la pusiera el mundo
                        // -- lo que recupera al picarla es lo que metio.
                        marcarNivelDelJugador(placePos.x, placePos.y - 1,
                                              placePos.z);
                        state->inventory.consumeSelected();
                        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                        // Esta rama sube la capa de ABAJO, que es justo la
                        // celda donde se apoyan los pies al mirar al suelo.
                        subirSiApilaBajoLosPies(placePos.x, placePos.y - 1,
                                                placePos.z);
                        return;
                    }

                    // ========================================================
                    // ⭐ MATERIAL DISTINTO: EL NIVEL COLOCADO SIGUE SIENDO NIVEL
                    // ========================================================
                    // BUG QUE ESTO CORRIGE: colocar un nivel de arena sobre un
                    // nivel de tierra convertia la arena en BLOQUE ENTERO. La
                    // llamada era:
                    //
                    //     mixto(baseAbajo, nivelAbajo, bloqueBaseDe(blockToPlace))
                    //
                    // y `bloqueBaseDe` descarta el nivel del que se coloca: el
                    // relleno de una celda mixta va SIEMPRE de la capa al techo,
                    // asi que un nivel 1 de arena acababa ocupando los 7 octavos
                    // que quedaban. El jugador colocaba una lamina fina y le
                    // salia un bloque.
                    //
                    // Ahora se pasa por `fusionarNiveles`, que es la misma
                    // aritmetica que usa la arena al caer: cada material conserva
                    // su altura, y lo que no cabe en la celda SUBE a la de arriba
                    // en vez de estirarse. Un solo camino para las dos formas de
                    // apilar -- tirar y colocar-- que antes divergian.
                    const Fusion fus = fusionarNiveles(blockToPlace, debajo);
                    if (fus.tipo == ResultadoFusion::FUSIONADOS) {
                        state->world.setBlock(placePos.x, placePos.y - 1,
                                              placePos.z, fus.resultado);

                        // Lo que no cupo se queda en la celda de encima, que es
                        // justo donde el jugador apunto. Asi la pila crece hacia
                        // arriba sin perder ni un octavo.
                        if (fus.sobrante != BLOCK_AIR) {
                            state->world.setBlock(placePos.x, placePos.y,
                                                  placePos.z, fus.sobrante);
                        }

                        state->inventory.consumeSelected();
                        state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                        subirSiApilaBajoLosPies(placePos.x, placePos.y - 1,
                                                placePos.z);
                        return;
                    }
                }
            }

            // ================================================================
            // ⭐⭐ UNA CAPA NUNCA NACE CON HUECO DEBAJO
            // ================================================================
            // BUG REPORTADO: al colocar un nivel junto a una columna quedaba
            // una franja de aire entre la capa y el suelo de al lado -- el
            // hueco que encuadra el cursor en la captura.
            //
            // LA CAUSA. `placePos` sale del raycast: es la celda VACIA por la
            // que entro el rayo. Si apuntas al costado de un bloque que esta
            // a media altura, esa celda vacia puede tener OTRA celda vacia (o
            // a medio llenar) justo debajo. La capa nace en el suelo de SU
            // celda, 16 px por encima del suelo real, y entre las dos queda
            // aire a la vista.
            //
            // LA REGLA. Una capa parcial no puede empezar en el aire: tiene
            // que apoyarse. Asi que antes de colocar se mira hacia ABAJO y se
            // baja el destino mientras haya sitio libre. Es la misma idea que
            // "un bloque puesto en el aire se cae", pero resuelta ANTES de
            // ponerlo, para que no haya ni un frame con el hueco.
            //
            // ⚠️ SOLO PARA CAPAS PARCIALES. Un bloque entero colocado al
            // costado de una pared es construccion legitima --un saliente, un
            // puente-- y de el ya se encarga la regla de caida de mas abajo,
            // que lo suelta si de verdad no tiene nada debajo. Bajarlo aqui
            // haria imposible construir en horizontal.
            //
            // ⚠️ Y SOLO SI LO DE ABAJO NO TIENE SITIO. Si la celda inferior
            // es una capa del mismo material con hueco, la rama de fusion de
            // mas arriba ya se ocupo: aqui solo quedan los casos de aire.
            if (esNivelParcial(blockToPlace) && placePos.y > 0) {
                int destinoY = placePos.y;

                // Se baja mientras lo de debajo sea AIRE: la capa cae hasta
                // posarse. El tope son 8 celdas, que es mas de lo que puede
                // abarcar un clic -- sin tope, un agujero profundo haria
                // recorrer media columna.
                for (int intentos = 0; intentos < 8 && destinoY > 0; ++intentos) {
                    const BlockType abajo = state->world.getBlock(
                        placePos.x, destinoY - 1, placePos.z);
                    const BlockType aqui = state->world.getBlock(
                        placePos.x, destinoY, placePos.z);

                    // Si la celda actual ya tiene algo, no se puede bajar mas.
                    if (!(aqui == BLOCK_AIR || isCrossSprite(aqui))) break;

                    // Si debajo hay algo que sostenga, ya esta posada.
                    if (abajo != BLOCK_AIR && !isCrossSprite(abajo)) break;

                    --destinoY;
                }

                // ⭐ TAMBIEN SI NO BAJA NINGUNA CELDA. Puesta de lado justo encima
                // de una capa con sitio, nacia en el suelo de su celda, flotando
                // sobre la de abajo. Se funde igual que si hubiera bajado.
                {
                    placePos.y = destinoY;

                    // ⭐ Y SI AL BAJAR SE POSA SOBRE UNA CAPA, SE FUNDEN.
                    //
                    // Sin esto la capa quedaria ENCIMA de la otra en vez de
                    // sumarse: dos laminas de 3 px apoyadas una en otra en
                    // celdas distintas, que es medio hueco otra vez. Se pasa
                    // por `fusionarNiveles`, la misma aritmetica que usa todo
                    // lo demas, asi que el resultado es identico a apilar
                    // normalmente.
                    const BlockType soporte = state->world.getBlock(
                        placePos.x, placePos.y - 1, placePos.z);

                    if (esNivelParcial(soporte) || esCeldaDeCapas(soporte)) {
                        const Fusion fb = fusionarNiveles(blockToPlace, soporte);
                        if (fb.tipo == ResultadoFusion::FUSIONADOS) {
                            state->world.setBlock(placePos.x, placePos.y - 1,
                                                  placePos.z, fb.resultado);
                            marcarNivelDelJugador(placePos.x, placePos.y - 1,
                                                  placePos.z);

                            // Lo que no quepa arranca la celda de encima, que
                            // es justo esta: se apoya en la de abajo, ya llena.
                            if (fb.sobrante != BLOCK_AIR) {
                                state->world.setBlock(placePos.x, placePos.y,
                                                      placePos.z, fb.sobrante);
                                marcarNivelDelJugador(placePos.x, placePos.y,
                                                      placePos.z);
                            }

                            state->inventory.consumeSelected();
                            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                            subirSiApilaBajoLosPies(placePos.x, placePos.y - 1,
                                                    placePos.z);
                            return;
                        }
                    }
                }
            }

            // ================================================================
            // ⭐⭐ LA CELDA DESTINO TIENE QUE ESTAR LIBRE
            // ================================================================
            // BUG REPORTADO: "aun me deja colocar y se gastan y solo
            // desaparecen".
            //
            // LA CAUSA. Este `setBlock` era INCONDICIONAL: escribia en la celda
            // de destino sin mirar si ya habia algo. Y justo debajo,
            // `consumeSelected()` gastaba el item pasara lo que pasara.
            //
            // Las dos consecuencias que se veian:
            //
            //   1. SE PIERDE EL BLOQUE. Si el destino ya estaba ocupado por un
            //      bloque entero, el nuevo lo SOBRESCRIBIA -- destruyendo el que
            //      habia-- o, en los caminos donde placePos apunta a una celda
            //      llena, se gastaba el item y lo escrito era lo mismo que ya
            //      estaba: el bloque "desaparecia" de la mano sin aparecer en el
            //      mundo.
            //
            //   2. SE PISA LO QUE HAY. Un bloque colocado encima de otro borraba
            //      el anterior en silencio, que es el peor fallo posible en un
            //      juego de construccion: el jugador pierde trabajo hecho.
            //
            // LA REGLA: solo se escribe en AIRE o en vegetacion reemplazable (un
            // sprite en cruz no ocupa volumen, y sustituirlo es lo que el motor
            // ya hace a proposito en la rama de "vegetacion reemplazable").
            // Cualquier otra cosa es una celda ocupada y el clic no hace nada --
            // sin gastar el item, que es la mitad que faltaba.
            //
            // ⚠️ VA ANTES DE `consumeSelected`, Y ESE ES EL PUNTO.
            // Rechazar despues de consumir es exactamente el bug que se
            // reporto. El `return` sale sin tocar el inventario.
            {
                const BlockType ocupante = state->world.getBlock(
                    placePos.x, placePos.y, placePos.z);

                // El agua NO cuenta como ocupante: colocar dentro del agua es
                // valido y le quita la celda.
                // ⭐ Y EL FOLLAJE TAMPOCO (FollajeArbol.h): no ocupa la casilla.
                // El bloque nuevo aparta las ramillas que hubiera ahi.
                const bool libre = (ocupante == BLOCK_AIR) ||
                                   Follaje::desplazableAlColocar(ocupante) ||
                                   (esAguaCualquiera(ocupante) &&
                                    !esPlantaEnAgua(ocupante)) ||
                                   (isCrossSprite(ocupante) &&
                                    !esPlantaEnAgua(ocupante) &&
                                    !esPiezaPosada(ocupante));
                if (!libre) {
                    // ⭐⭐ SI EL DESTINO ES UNA CAPA CON SITIO, SE JUNTAN.
                    //
                    // PEDIDO: "que en cualquier direccion de mirada y posicion
                    // del jugador puedas juntar niveles sin limites".
                    //
                    // Mirando de lado o en diagonal, el rayo cruza el hueco de
                    // una capa y choca con el bloque de al lado: el destino es
                    // ESA capa. Antes el clic se perdia aqui, aunque le quedara
                    // sitio. Ya no depende de por donde entro el rayo.
                    if (!celdaLlena(ocupante) &&
                        (esNivelParcial(ocupante) || esCeldaDeCapas(ocupante))) {
                        // Un bloque entero: sustituye al nivel, no se pega
                        // encima ni se reparte por la columna.
                        if (const BlockType entero = enteroQueSustituyeNivel(blockToPlace, ocupante);
                            entero != BLOCK_AIR) {
                            g_nivelesCubiertos.cubrir(placePos.x, placePos.y, placePos.z,
                                                      ocupante, entero);
                            state->world.setBlock(placePos.x, placePos.y, placePos.z, entero);
                            state->inventory.consumeSelected();
                            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                            subirSiApilaBajoLosPies(placePos.x, placePos.y, placePos.z);
                            return;
                        }
                        const BlockType pegado =
                            pegarEncimaDeCapas(blockToPlace, ocupante);
                        if (pegado != BLOCK_AIR) {
                            state->world.setBlock(placePos.x, placePos.y,
                                                  placePos.z, pegado);
                            state->inventory.consumeSelected();
                            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);
                            subirSiApilaBajoLosPies(placePos.x, placePos.y,
                                                    placePos.z);
                        } else {
                            depositarEnColumna(placePos.x, placePos.y,
                                               placePos.z, blockToPlace);
                        }
                    }
                    return;
                }
            }

            // ¿Habia agua aqui? Se lee ahora: al colocar el dato se pierde.
            const BlockType aguaAntes =
                state->world.getBlock(placePos.x, placePos.y, placePos.z);
            const bool tapaAgua = esAguaCualquiera(aguaAntes);

            // UNA PIEZA DEL NOPAL O DEL MAGUEY SE QUEDA DENTRO DEL AGUA, CON EL
            // NIVEL QUE HABIA. Una caida cuenta como 7 para no crear una fuente.
            const bool quedaEnAgua = tapaAgua && sePuedeInundar(blockToPlace);
            int nivelEnAgua = 0;
            if (quedaEnAgua) {
                nivelEnAgua = AguaFlujo::fuerza(aguaAntes);
                if (Compuesto::Agua::estaCayendo(aguaAntes)) nivelEnAgua = 7;
            }

            state->world.setBlock(placePos.x, placePos.y, placePos.z,
                                  quedaEnAgua ? plantaConAgua(blockToPlace, nivelEnAgua)
                                              : blockToPlace);
            // ⭐ Si lo que se acaba de poner es una CAPA, queda apuntada como
            // apilado del jugador: al picarla devolvera lo que costo. Un
            // nivel que puso el MUNDO no esta en el registro y suelta uno.
            if (esNivelParcial(blockToPlace))
                marcarNivelDelJugador(placePos.x, placePos.y, placePos.z);
            state->inventory.consumeSelected();

            // ================================================================
            // ⭐ UN BLOQUE PUESTO EN EL AIRE SE CAE
            // ================================================================
            // Pegar un bloque a media pared lo dejaba flotando: la pared no
            // lo sujeta -- solo cuenta el contacto por DEBAJO -- pero el
            // soporte solo se revisaba al ROMPER, nunca al colocar.
            //
            // Ahora, si lo que acabas de poner no tiene nada debajo, se viene
            // abajo en el acto con su fisica. Para construir en alto hay que
            // subir desde el suelo o levantar un andamio.
            //
            // ⚠️ SE SUELTA SOLO ESE BLOQUE, NO LA ESTRUCTURA.
            //
            // Es la diferencia que evita reabrir un bug ya arreglado. El
            // recorrido de estructuras (desprenderEstructura) esta pensado
            // para arboles, y el terreno esta excluido de el a proposito: si
            // se metiera en la piedra, se comeria la columna hacia abajo y
            // acabaria derrumbando parches enteros de suelo -- que es
            // exactamente lo que pasaba antes.
            //
            // Aqui no hace falta ese recorrido: se sabe QUE bloque se acaba
            // de poner y donde. Basta con mirar si tiene suelo. Asi un bloque
            // de piedra colgado en el aire cae, pero la piedra del mundo
            // sigue sin poder derrumbarse jamas.
            //
            // Las plantas quedan fuera: un nopal o una rama pegados a la
            // pared son vegetacion, no construccion.
            {
                const bool esVegetacion =
                    isCrossSprite(blockToPlace) || isRama(blockToPlace) ||
                    esRaiz(blockToPlace) ||
                    blockToPlace == BLOCK_LEAVES ||
                    blockToPlace == BLOCK_LEAVES_ENCINO ||
                    blockToPlace == BLOCK_LEAVES_OYAMEL ||
                    blockToPlace == BLOCK_LEAVES_OCOTE;

                const bool sinSuelo =
                    (placePos.y > 0) &&
                    !esSueloFirme(state->world.getBlock(placePos.x,
                                                        placePos.y - 1,
                                                        placePos.z));

                // ============================================================
                // ⭐⭐ EL BLOQUE QUE SOSTIENE AL JUGADOR NO SE CAE
                // ============================================================
                // ESTE ES EL PILAR SALTANDO, y hay que protegerlo
                // explicitamente: se pidio arreglar la sofocacion "solo
                // cuidando que no detenga la habilidad de colocar pilares
                // saltando y colocando bloques desde abajo".
                //
                // El gesto es: saltas, y en el aire pones un bloque bajo tus
                // pies. En ese instante el bloque NO tiene nada debajo --
                // estas construyendo hacia arriba, el pilar aun no llega--
                // asi que la regla de "lo que se pone en el aire se cae" lo
                // mandaba abajo. El jugador caia con el, y al aterrizar el
                // bloque se recolocaba DENTRO de el: sofocado.
                //
                // La regla correcta no es "tiene suelo" sino "hay algo que lo
                // justifique". Un bloque puesto justo bajo los pies del
                // jugador lo sostiene a EL, que es soporte de sobra: es
                // exactamente lo que hace un andamio.
                //
                // Se mira la columna del jugador y una franja de un bloque por
                // debajo de sus pies, que es donde cae el bloque del pilar.
                const bool bajoLosPies = Render::sostieneAlJugador(
                    placePos.x, placePos.y, placePos.z,
                    Render::cajaDelJugador(
                        state->player.position.x, state->player.position.y,
                        state->player.position.z,
                        state->player.WIDTH, state->player.HEIGHT));

                // ============================================================
                // ⭐⭐ EL TECHO DE HOJAS SE AGARRA DE LAS PAREDES
                // ============================================================
                // PEDIDO: "si lo colocas en techo con bloques a los lados de
                // paredes, ahi se mantendra y podra conectar a otros bloques
                // de techo de hojas, pero si no hay un soporte, caera como un
                // bloque con gravedad normal".
                //
                // Un techo es una lamina que vuela sobre el hueco agarrada de
                // los bordes. Con la regla general ("sin suelo debajo -> cae")
                // solo se podrian hacer techos de una casilla.
                //
                // Antes se miraba un solo paso (un vecino techo o firme). Ahora
                // se recorre el tejado CONECTADO hasta encontrar una pared: asi
                // el mismo criterio vale al colocar y al romper -- quitar la
                // pared tira el tejado que colgaba de ella (revisarTechos).
                std::vector<Fisica::CeldaTecho> tejado;
                const bool techoApoyado =
                    esTechoDeHojas(blockToPlace) &&
                    techoSostenido(state->world, placePos.x, placePos.y,
                                   placePos.z, tejado);

                if (!esVegetacion && sinSuelo && !bajoLosPies && !techoApoyado &&
                    g_piezasCayendo.size() < MAX_PIEZAS_CAYENDO) {

                    // Se saca del mundo y se manda a caer como pieza de un
                    // solo bloque, para que baje con la misma fisica que
                    // todo lo demas (densidad, arrastre, aterrizaje).
                    state->world.setBlock(placePos.x, placePos.y, placePos.z,
                                          BLOCK_AIR);

                    Fisica::PiezaCayendo pz;
                    pz.x = (float)placePos.x;
                    pz.y = (float)placePos.y;
                    pz.z = (float)placePos.z;
                    pz.velocidad = 0.0f;
                    pz.bloques.push_back({ 0, 0, 0, blockToPlace });
                    pz.masaTotal = Fisica::masaDe(blockToPlace);
                    pz.areaTotal = Fisica::AREA_M2;
                    pz.vuelca = false;   // un solo bloque no se vuelca

                    g_piezasCayendo.push_back(std::move(pz));
                }
            }

            // ⭐ ¿SE HA TAPADO UN PASTO?
            // Si debajo queda hierba y lo que se ha puesto la ahoga, se
            // apunta para que se seque dentro de un minuto.
            {
                const BlockType debajo = state->world.getBlock(
                    placePos.x, placePos.y - 1, placePos.z);
                if (debajo == BLOCK_GRASS && ahogaAlPasto(blockToPlace)) {
                    g_pastoTapado.push_back({ placePos.x, placePos.y - 1,
                                              placePos.z,
                                              g_tiempoJugadoSegundos });
                }
            }
            state->placeCooldown = 0.25f / opF(Opciones::RITMO_COLOCAR);  // 250ms cooldown

            // PENCA QUE SE CAE: si se coloca sobre suelo firme, se apunta
            // para que caiga girando en vez de aparecer tumbada de golpe.
            //
            // ⭐ LA CONDICION TIENE QUE SER LA MISMA QUE LA DEL MESHER.
            //
            // BUG QUE ESTO CORRIGE: la penca no se tumbaba sobre ciertos
            // bloques. La causa era que aqui se usaba una lista de excepciones
            // ESCRITA A MANO (aire, agua, lava, nopal) y el mesher usa otra
            // distinta -- `esApoyo`, que ademas descarta hojas, hierba, ramas
            // y raices.
            //
            // Con las dos listas separadas, un bloque que estuviera en una y
            // no en la otra daba el peor resultado posible: la ANIMACION de
            // caida se disparaba (aqui decia "firme") pero al terminar el
            // mesher decidia que no habia apoyo y dejaba la penca DE PIE. La
            // penca se caia y se volvia a levantar sola.
            //
            // Llamando a la misma funcion, las dos deciden siempre lo mismo.
            // Y como `esApoyo` acepta los NIVELES de bloque --no estan en sus
            // excepciones-- la penca se tumba tambien sobre medio bloque, que
            // es lo que se pidio.
            //
            // ⭐⭐ SOLO SI DE VERDAD VA A QUEDAR CAIDA.
            //
            // Desde que la penca PEGADA A UN NOPAL conserva su forma de
            // planta, "se coloca" y "se cae" dejaron de ser lo mismo: poner
            // una penca junto a una mata la deja DE PIE, encadenada con sus
            // vecinas.
            //
            // Si la animacion se lanzara igualmente, se veria caer y volver a
            // levantarse de golpe al terminar -- el mismo sintoma que ya costo
            // arreglar cuando las dos condiciones no coincidian.
            //
            // Se pregunta a `pencaPuestaPorJugador`, que es la MISMA funcion
            // que usan el mesher y la caja de colision. Las tres deciden
            // siempre lo mismo porque son literalmente la misma pregunta.
            //
            // ⚠️ Y SE CONSULTA EL MUNDO YA ESCRITO: el bloque acaba de
            // colocarse, asi que los vecinos que ve la funcion son los
            // definitivos.
            // Se ve desde este mismo frame, sin esperar al barrido (las cuatro
            // piezas posadas: ver esItemPosado).
            if (esItemPosado(blockToPlace))
                g_pencasPuestas.push_back(Vec3i(placePos.x, placePos.y, placePos.z));
            if (blockToPlace == BLOCK_NOPAL_PUESTO) {
                const bool quedaraCaida = pencaPuestaPorJugador(
                    blockToPlace,
                    [&](int dx, int dy, int dz) {
                        return state->world.getBlock(placePos.x + dx,
                                                     placePos.y + dy,
                                                     placePos.z + dz);
                    });

                if (quedaraCaida) {
                    g_pencasCayendo.push_back({ placePos.x, placePos.y,
                                                placePos.z,
                                                g_tiempoJugadoSegundos });
                }
            }

            // ⭐ SISTEMA DE AGUA: Si se coloca agua, programar actualización
            if (blockToPlace == BLOCK_WATER) {
                state->world.notifyWaterPlaced(placePos.x, placePos.y, placePos.z);
            }
            // UN BLOQUE PUESTO EN EL AGUA OCUPA SU CELDA Y YA. No empuja agua a
            // ningun sitio: las vecinas se recalculan y bajan si esta las
            // alimentaba.
            else if (tapaAgua) {
                state->world.notifyWaterRemoved(placePos.x, placePos.y, placePos.z);
                if (quedaEnAgua)
                    state->world.scheduleWaterUpdate(placePos.x, placePos.y, placePos.z);
            }
            // ⭐ SISTEMA DE LAVA: la lava colocada a mano es fuente y empieza
            // a fluir (despacio) desde ese punto.
            if (blockToPlace == BLOCK_LAVA) {
                state->world.notifyLavaPlaced(placePos.x, placePos.y, placePos.z);
            }

            // ⭐ SONIDO: Reproducir sonido de colocar bloque
            // (Sintetizado, con la voz de ese bloque: ver audio/SonidoBloque.h.)
            sonarBloque(Audio::GestoBloque::COLOCAR, blockToPlace, 0.60f);

            // ⭐ Y SI EL BLOQUE NACIO BAJO LOS PIES, SUBIR ENCIMA.
            //
            // Va al FINAL y no en la rama que decidio dejarlo pasar, porque la
            // altura se lee del bloque YA COLOCADO: entre medias el camino
            // normal puede haberlo convertido en otra cosa (nivel 1, celda
            // mixta, penca tumbada). Leerlo aqui es leer la verdad.
            //
            // Es la misma llamada que usan las ramas de apilado, asi que la
            // regla vive en un solo sitio para los dos casos.
            subirSiApilaBajoLosPies(placePos.x, placePos.y, placePos.z);
        }
    }
}
