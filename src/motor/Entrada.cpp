// ============================================================================
// ⭐ ENTRADA -- TECLADO, RATON, OPCIONES Y MENU DE PAUSA
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"
// Escribir PNG (la captura de pantalla del menu de pausa). Va vendorizado con
// GLFW; STATIC para que sus simbolos no salgan de este archivo.
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "glfw/deps/stb_image_write.h"

void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    if (!g_gameState) return;
    // Sin cuenta abierta no se juega: las teclas van a su formulario.
    if (cuentaPideEntrada()) { cuentaTecla(key, action); return; }

    // Manejo de teclas especiales en modo edición
    // (el mismo cuadro sirve en la lista de mundos y, jugando, en la pausa)
    // (Solo cuenta con la pausa abierta en INFO DEL MUNDO: si la pausa se cerro
    // por otro camino, el cuadro se da por cancelado y las teclas vuelven.)
    if (g_gameState->renombrandoEnPausa &&
        !(g_gameState->screenState == SCREEN_IN_GAME && g_gameState->isPaused &&
          g_gameState->pauseMenuState == PAUSE_MENU_INFO_MUNDO))
        g_gameState->renombrandoEnPausa = false;
    const bool editaEnPausa = g_gameState->renombrandoEnPausa;
    if ((g_gameState->isEditingWorldName && g_gameState->screenState == SCREEN_WORLD_SELECT) || editaEnPausa) {
        // BACKSPACE - borrar último carácter (con soporte para mantener presionado)
        if (key == GLFW_KEY_BACKSPACE) {
            if (action == GLFW_REPEAT && editaEnPausa) {
                if (!g_gameState->editingWorldNewName.empty()) Utf8::borrar(g_gameState->editingWorldNewName);
            } else if (action == GLFW_PRESS && editaEnPausa) {
                if (!g_gameState->editingWorldNewName.empty()) Utf8::borrar(g_gameState->editingWorldNewName);
                g_gameState->avisoNombre.clear();
            } else if (action == GLFW_PRESS) {
                // Primer press: borrar inmediatamente
                if (!g_gameState->editingWorldNewName.empty()) {
                    Utf8::borrar(g_gameState->editingWorldNewName);
                }
                // Iniciar sistema de repetición
                g_gameState->backspacePressed = true;
                g_gameState->backspaceFirstPressTime = glfwGetTime();
                g_gameState->backspaceLastRepeatTime = glfwGetTime();
            } else if (action == GLFW_RELEASE) {
                // Soltar tecla: detener repetición
                g_gameState->backspacePressed = false;
            }
            return;
        }

        // ENTER - guardar y cerrar
        if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
            // ⭐ UNA SOLA RUTA PARA GUARDAR (confirmarNombreEditado): la usan
            // ENTER y el boton GUARDAR, aqui y en la pausa. Si el nombre no
            // vale, el cuadro NO se cierra: dice por que y deja corregirlo.
            // (Antes se cerraba igual y el fallo solo salia por la consola.)
            if (action != GLFW_PRESS) return;
            if (editaEnPausa) {
                confirmarNombreEditado(g_gameState, indiceDelMundoAbierto(g_gameState));
                return;
            }
            confirmarNombreEditado(g_gameState, g_gameState->selectedWorldIndex);
            // Los botones de la lista llevan el nombre con el que se crearon:
            // se rehacen para que el nuevo se vea al instante.
            {
                int anchoV = 0, altoV = 0;
                glfwGetWindowSize(window, &anchoV, &altoV);
                initWorldSelectButtons(g_gameState, anchoV, altoV);
            }
            return;
        }

        // ESC - cancelar edición
        if (key == GLFW_KEY_ESCAPE) {
            if (action == GLFW_PRESS) cancelarNombreEditado(g_gameState);
            return;
        }
        // Escribiendo el nombre en la pausa, ninguna otra tecla hace nada mas
        // (ni cierra la pausa, ni mueve al personaje, ni abre el inventario).
        if (editaEnPausa) return;
    }

    // ⭐⭐⭐ NUEVO: Manejo de teclas en pantalla de creación de mundo
    if (g_gameState->screenState == SCREEN_WORLD_CREATE) {
        // BACKSPACE - borrar último carácter del campo activo (con repetición)
        if (key == GLFW_KEY_BACKSPACE) {
            if (action == GLFW_PRESS) {
                // Primer press: borrar inmediatamente
                if (g_gameState->isEditingNewWorldName && !g_gameState->newWorldName.empty()) {
                    Utf8::borrar(g_gameState->newWorldName);
                } else if (g_gameState->isEditingNewWorldSeed && !g_gameState->newWorldSeed.empty()) {
                    g_gameState->newWorldSeed.pop_back();
                }
                // Iniciar sistema de repetición
                g_gameState->backspacePressed = true;
                g_gameState->backspaceFirstPressTime = glfwGetTime();
                g_gameState->backspaceLastRepeatTime = glfwGetTime();
            } else if (action == GLFW_RELEASE) {
                // Soltar tecla: detener repetición
                g_gameState->backspacePressed = false;
            }
            return;
        }

        // El resto de teclas solo en PRESS
        if (action != GLFW_PRESS) return;

        // TAB - cambiar entre campos
        if (key == GLFW_KEY_TAB) {
            if (g_gameState->isEditingNewWorldName) {
                g_gameState->isEditingNewWorldName = false;
                g_gameState->isEditingNewWorldSeed = true;
            } else if (g_gameState->isEditingNewWorldSeed) {
                g_gameState->isEditingNewWorldSeed = false;
                g_gameState->isEditingNewWorldName = true;
            } else {
                g_gameState->isEditingNewWorldName = true;
            }
            return;
        }

        // ESC - volver a selección de mundos
        if (key == GLFW_KEY_ESCAPE) {
            std::cout << "❌ Creación de mundo cancelada (ESC)" << std::endl;
            g_gameState->screenState = SCREEN_WORLD_SELECT;
            g_gameState->isEditingNewWorldName = false;
            g_gameState->isEditingNewWorldSeed = false;
            return;
        }
    }

    // ========================================================================
    // ESCRIBIENDO EN UN CAMPO DE TEXTO: NINGUNA TECLA ES UN ATAJO
    // ========================================================================
    // Con un campo activo, cada letra que se teclea es TEXTO y nada más. El
    // carácter en sí lo entrega charCallback(), que es el que conoce el
    // teclado real del usuario; este callback solo ve códigos físicos.
    //
    // BUG QUE ESTO CORRIGE: los bloques de edición de arriba solo interceptan
    // BACKSPACE, ENTER, ESC y TAB. Cualquier OTRA tecla seguía cayendo hacia
    // abajo y disparaba su atajo mientras el jugador escribía: teclear el
    // nombre "Bosque" activaba la accion de la B, "Valle" el vuelo, y los
    // digitos de una semilla cambiaban de slot en el inventario.
    //
    // El corte va AQUI a proposito, despues de las teclas de control: esas
    // tienen que seguir funcionando (borrar, aceptar, cancelar, cambiar de
    // campo) porque son parte de escribir. Lo que se corta es todo lo demas.
    //
    // Es una regla general, no un parche por tecla: cualquier atajo que se
    // añada en el futuro queda protegido sin tocar nada de esto.
    // ⭐ BUG: "cuando creo un nuevo mundo, en survival, el personaje ni nada
    // me deja interactuar". La pantalla de crear mundo se abre YA escribiendo
    // el nombre (isEditingNewWorldName = true) y el boton CREAR MUNDO no lo
    // apagaba. Esta guarda miraba la bandera sin mirar en que pantalla se
    // estaba, asi que ya dentro del juego seguia tragandose TODAS las teclas:
    // ni moverse, ni E, ni ESC -- solo quedaba Alt+F4. Y pasaba siempre con un
    // mundo nuevo, nunca al cargar uno guardado (que no pasa por esa pantalla).
    //
    // Tres cierres, para que no pueda volver:
    //   1. aqui: una bandera de campo solo cuenta en la pantalla de SU campo;
    //   2. al pulsar CREAR MUNDO se apagan (handleWorldCreateClick);
    //   3. al entrar a cualquier mundo se apagan todas (soltarCamposDeTexto).
    if (campoDeTextoActivo(g_gameState)) {
        return;
    }
    // Lo mismo con el buscador del catalogo creativo: borrar, aceptar y
    // cancelar; ninguna otra tecla hace de atajo (la E no cierra el inventario
    // mientras se escribe "cobre").
    if (g_catalogo.e.escribiendo) {
        if (!(g_gameState->inventoryOpen && g_gameState->screenState == SCREEN_IN_GAME && !g_gameState->isPaused)) {
            g_catalogo.e.escribiendo = false;
        } else {
            if (key == GLFW_KEY_BACKSPACE && action != GLFW_RELEASE) {
                if (!g_catalogo.e.busca.empty()) Utf8::borrar(g_catalogo.e.busca);
            } else if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && action == GLFW_PRESS) {
                g_catalogo.e.escribiendo = false;
            } else if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
                // La primera vacia la busqueda; con la caja ya vacia, la suelta.
                if (g_catalogo.e.busca.empty()) g_catalogo.e.escribiendo = false;
                else g_catalogo.e.busca.clear();
            }
            return;
        }
    }
    // El buscador del libro de recetas: las mismas reglas.
    if (g_libro.escribiendo) {
        if (!(g_gameState->inventoryOpen && g_gameState->screenState == SCREEN_IN_GAME && !g_gameState->isPaused)) {
            g_libro.escribiendo = false;
        } else {
            if (key == GLFW_KEY_BACKSPACE && action != GLFW_RELEASE) {
                if (!g_libro.busca.empty()) Utf8::borrar(g_libro.busca);
            } else if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && action == GLFW_PRESS) {
                g_libro.escribiendo = false;
            } else if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
                if (g_libro.busca.empty()) g_libro.escribiendo = false;
                else g_libro.busca.clear();
            }
            return;
        }
    }

    // Las teclas que el jugador eligio (ver rehacerTeclas). Despues de los
    // campos de texto, que reciben la tecla tal cual.
    if (g_traduceTeclaListo && key >= 0 && key <= GLFW_KEY_LAST) {
        key = g_traduceTecla[key];
        if (key == GLFW_KEY_UNKNOWN) return;
    }

    // F1 (o la que se elija): ocultar o mostrar el HUD, como en el menu de pausa.
    if (key == GLFW_KEY_F1 && action == GLFW_PRESS && g_gameState->screenState == SCREEN_IN_GAME)
        g_hudOculto = !g_hudOculto;

    // En una seccion de las opciones, Esc vuelve a la pared de ladrillos (y
    // solo desde la pared cierra las opciones, como antes).
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS &&
        g_gameState->pauseMenuState == PAUSE_MENU_GRAPHICS && opcionesEscVuelveALaPared())
        return;

    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS) {
        // ⭐ CON EL INVENTARIO ABIERTO, ESC LO CIERRA (COMO E).
        //
        // Antes ESC pausaba el juego con el inventario abierto detras. Ahora
        // la primera pulsacion solo cierra el inventario y vuelve al juego;
        // para pausar hay que pulsar ESC otra vez. La regla vive en
        // TeclasDeMenu.h (accionDeEsc), con sus tests.
        const PlayerSys::AccionEsc accion = PlayerSys::accionDeEsc(
            g_gameState->inventoryOpen, g_gameState->isPaused);

        if (accion == PlayerSys::AccionEsc::CERRAR_INVENTARIO) {
            cerrarInventario(window);
            return;
        }

        if (accion == PlayerSys::AccionEsc::MENU_DE_PAUSA) {
            // Si estamos en un submenú, volver al menú principal
            if (g_gameState->pauseMenuState != PAUSE_MENU_MAIN) {
                g_gameState->pauseMenuState = PAUSE_MENU_MAIN;
            } else {
                // ⭐ GUARDADO AUTOMÁTICO: Guardar antes de reanudar el juego (como Minecraft)
                if (!g_gameState->currentWorldName.empty() && g_gameState->screenState == SCREEN_IN_GAME) {
                    std::cout << "\n💾 Guardando mundo al despausar..." << std::endl;
                    saveWorld(g_gameState);
                }

                // Si ya estamos en el menú principal, reanudar el juego
                g_gameState->isPaused = false;
                g_gameState->cursorLocked = true;
                g_gameState->firstMouse = true;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            }
        } else {
            // Pausar el juego
            g_gameState->isPaused = true;
            g_estad.contar(Estadisticas::PAUSAS);
            g_gameState->pauseMenuState = PAUSE_MENU_MAIN; // Siempre empezar en el menú principal
            g_gameState->cursorLocked = false;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

            // ⭐ SE SUELTAN LOS BOTONES AL PAUSAR.
            //
            // Los dos guardan si estan pulsados para actuar en continuo. Si el
            // jugador pausa CON EL BOTON DADO y lo suelta dentro del menu, el
            // evento de RELEASE llega mientras el juego esta en pausa: la
            // bandera se queda encendida y, al reanudar, el mundo sigue
            // picando o colocando sin que nadie toque el raton.
            //
            // Es el fallo clasico de toda entrada con estado, y solo se ve
            // cuando alguien pausa justo mientras construye.
            g_gameState->mouseLeftPressed = false;
            g_gameState->mouseRightPressed = false;
        }
    }

    // Tecla F11 para pantalla completa
    if (key == GLFW_KEY_F11 && action == GLFW_PRESS) {
        alternarPantallaCompleta(window);
        anotarOpcion(Opciones::PANTALLA_COMPLETA, g_isFullscreen ? 1 : 0);
    }

    // ========================================================================
    // TECLA R: RECARGAR LOS CHUNKS (sin tocar el mundo)
    // ========================================================================
    // Rehace las mallas de todo lo cargado. El mundo NO se modifica: no se
    // coloca ni se rompe nada, no se regenera terreno y no se guarda. Se
    // vuelven a dibujar los MISMOS bloques.
    //
    // Además deja en el log un censo del ANTES y el DESPUÉS, que es lo que
    // permite cazar de dónde salen los chunks invisibles:
    //
    //   - Si antes había chunks sin malla y después no, el fallo estaba en el
    //     mallado (algo dejó al chunk sin reconstruir) -> mirar "atrapados".
    //   - Si siguen sin malla después de R, el fallo está en los DATOS: el
    //     chunk se generó vacío o corrupto, y remallarlo no puede arreglarlo.
    //
    // Se imprimen también las posiciones, para poder ir a verlas.
    if (key == GLFW_KEY_R && action == GLFW_PRESS && !g_gameState->isPaused &&
        !g_gameState->inventoryOpen && g_gameState->screenState == SCREEN_IN_GAME &&
        // Si ya hay una recarga en curso se ignora la pulsacion: si no, cada
        // R nuevo reiniciaba la espera y el veredicto de la anterior no
        // llegaba a imprimirse nunca (pasaba al pulsar R varias veces
        // seguidas).
        !g_recargaPendiente) {

        const auto antes = g_gameState->world.censoChunks();
        const auto rotos = g_gameState->world.chunksInvisibles();

        std::cout << "\n[R] RECARGA DE CHUNKS ---------------------------------\n";
        // OJO CON LEER ESTO: "sin malla" NO es lo mismo que "roto".
        //
        // El mallado va a 1-6 chunks por frame, asi que justo despues de
        // cargar terreno hay chunks sin malla que solo estan ESPERANDO SU
        // TURNO. Eso es normal y se arregla solo en un segundo.
        //
        // Lo que de verdad indica un fallo son los ATRAPADOS: sin malla y sin
        // nada que los vaya a reconstruir. Esos no se arreglan solos.
        const int enCola = antes.pendientes < antes.sinMalla
                         ? antes.pendientes : antes.sinMalla;
        std::cout << "[R] ANTES: " << antes.total << " chunks cargados | "
                  << "sin malla: " << antes.sinMalla
                  << " (de ellos " << enCola << " solo esperando turno) | "
                  << "ATRAPADOS (fallo de verdad): " << antes.atrapados << "\n";
        std::cout << "[R]        pendientes: " << antes.pendientes
                  << " | esperando vecinos: " << antes.esperandoVecinos
                  << " | con candado: " << antes.conCandado
                  << " | reintentos>=3: " << antes.reintentosAltos << "\n";

        if (!rotos.empty()) {
            std::cout << "[R] INVISIBLES en chunk(x,z):";
            for (size_t i = 0; i < rotos.size() && i < 20; ++i)
                std::cout << " (" << rotos[i].x << "," << rotos[i].z << ")";
            if (rotos.size() > 20)
                std::cout << " ... y " << (rotos.size() - 20) << " mas";
            std::cout << "\n";
            std::cout << "[R] DIAGNOSTICO: si tras la recarga desaparecen, el "
                         "fallo estaba en el MALLADO.\n"
                         "[R]              si siguen, el chunk se genero mal "
                         "(fallo en los DATOS).\n";
        } else {
            std::cout << "[R] Ningun chunk invisible ahora mismo.\n";
        }

        const int n = g_gameState->world.recargarMallas();
        std::cout << "[R] Remallando " << n << " chunks. El mundo NO se toca.\n";
        // Volcar ya: si el juego se cierra antes de tiempo, el diagnostico
        // tiene que estar en el log igualmente.
        std::cout.flush();

        // Se apunta para revisar el resultado cuando hayan terminado de
        // reconstruirse (el mallado va repartido en varios frames).
        g_recargaPendiente = true;
        g_recargaSinMallaAntes = antes.sinMalla;
        g_recargaAtrapadosAntes = antes.atrapados;
        g_recargaFrames = 0;
    }

    // Aviso si se pulsa R mientras la recarga anterior sigue en marcha.
    if (key == GLFW_KEY_R && action == GLFW_PRESS && g_recargaPendiente &&
        !g_gameState->isPaused && !g_gameState->inventoryOpen &&
        g_gameState->screenState == SCREEN_IN_GAME) {
        std::cout << "[R] Ya hay una recarga en curso; espera al veredicto.\n";
        std::cout.flush();
    }

    // Tecla E para inventario
    if (key == GLFW_KEY_E && action == GLFW_PRESS && !g_gameState->isPaused) {
        g_gameState->inventoryOpen = !g_gameState->inventoryOpen;
        g_catalogo.e.escribiendo = false;
        g_libro.escribiendo = false;
        g_libro.arrastrando = false;
        if (g_gameState->inventoryOpen) {
            g_estad.contar(Estadisticas::INVENTARIOS);
            // Cancelar el sprint por doble toque: al abrir el inventario el
            // teclado deja de alimentar el movimiento, así que si no se
            // cancela el jugador saldría corriendo al volver al juego.
            if (g_playerController) {
                g_playerController->getInput().cancelDoubleTapSprint();
            }
            g_gameState->cursorLocked = false;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

            // Igual que al pausar: si se abre el inventario con el boton dado
            // y se suelta dentro, el RELEASE se pierde y al cerrar el mundo
            // seguiria picando o colocando solo. Ver la nota del menu de pausa.
            g_gameState->mouseLeftPressed = false;
            g_gameState->mouseRightPressed = false;
        } else {
            cerrarInventario(window);
        }
    }

    // ========================================================================
    // F3: HUD DE DEPURACIÓN DEL CHARACTER CONTROLLER
    // ========================================================================
    // Muestra hitbox, vectores de velocidad, normales de colisión, dirección
    // de movimiento y estado del jugador.
    // No se hace `return`: otros handlers del motor pueden querer F3 también.
    if (key == GLFW_KEY_F3 && action == GLFW_PRESS) {
        g_playerDebug.toggleAll();
        std::cout << "Debug del jugador: "
                  << (g_playerDebug.anyEnabled() ? "ACTIVADO" : "desactivado") << std::endl;
        anotarDepuracion();
    }

    // F4: solo la hitbox (menos intrusivo que el HUD completo)
    if (key == GLFW_KEY_F4 && action == GLFW_PRESS) {
        g_playerDebug.showHitbox = !g_playerDebug.showHitbox;
        anotarDepuracion();
    }

    // F8: el inspector hidrografico (PHWE). Dice que cuerpo de agua cubre la
    // columna del jugador, su superficie, su fondo y lo hondo que es.
    if (key == GLFW_KEY_F8 && action == GLFW_PRESS) { g_hidroDebug = !g_hidroDebug; anotarDepuracion(); }

    // F7: overlay de rendimiento (FPS, ms por fase, chunks, memoria).
    // El Profiler ya estaba compilado y enlazado, pero no tenia ni un solo
    // punto de uso: no habia forma de saber en que se iba el tiempo. Va en F7
    // porque F3/F4 son el debug del jugador y F6 el de la hotbar.
    if (key == GLFW_KEY_F7 && action == GLFW_PRESS) {
        Profiler::toggle();
        std::cout << "Overlay de rendimiento: "
                  << (Profiler::isVisible() ? "ACTIVADO" : "desactivado") << std::endl;
        anotarDepuracion();
    }

    // F6: DEBUG_HOTBAR — diagnóstico del renderizado de items.
    // Muestra ItemID y TextureID de cada slot, además de las estadísticas
    // de caché, para poder ver de un vistazo por qué un item no se dibuja.
    if (key == GLFW_KEY_F6 && action == GLFW_PRESS) {
        DEBUG_HOTBAR = !DEBUG_HOTBAR;
        std::cout << "DEBUG_HOTBAR: " << (DEBUG_HOTBAR ? "ON" : "off")
                  << "  | items validos: " << g_itemTextures.getValidCount()
                  << "/" << g_itemTextures.getCachedCount()
                  << "  | missing usados: " << g_itemTextures.getMissingUsed()
                  << std::endl;
        anotarDepuracion();
    }

    // ⭐⭐⭐ NUEVO: Tecla V para toggle de vuelo libre en modo CREATIVO
    // CRÍTICO: Solo funcionar en SCREEN_IN_GAME
    // ⭐⭐⭐ TECLA V: Toggle modo vuelo (PROTEGIDO contra Windows clipboard)
    if (key == GLFW_KEY_V && action == GLFW_PRESS && !g_gameState->isPaused && !g_gameState->inventoryOpen) {

        // ⭐ EL VUELO ES EXCLUSIVO DEL MODO CREATIVO.
        // En supervivencia la tecla queda BLOQUEADA EN SILENCIO: no vuela y
        // no muestra ningún mensaje. Se consume el evento igual, para que
        // Windows no capture la V (portapapeles) ni se filtre a otro handler.
        if (g_gameState->currentGameMode != 1) {
            return;
        }

        // Toggle del vuelo (solo llega aquí en creativo)
        g_gameState->player.isFlying = !g_gameState->player.isFlying;

        if (g_gameState->player.isFlying) {
            // Cancelar velocidad vertical al activar vuelo
            g_gameState->player.velocity.y = 0;
        }

        // ⭐ PROTECCIÓN: Consumir el evento para prevenir que Windows lo capture
        return;  // No procesar nada más con esta tecla
    }

    // ⭐⭐⭐ Teclas 1-9 para seleccionar slots del inventario CON ACUMULACIÓN
    if (action == GLFW_PRESS && !g_gameState->isPaused && !g_gameState->inventoryOpen) {
        if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
            int targetSlot = key - GLFW_KEY_1;
            double currentTime = glfwGetTime();
            double timeSinceLastPress = currentTime - g_gameState->lastSlotPressTime;

            // Si presionas la MISMA tecla dentro de 0.5 segundos Y ese slot tiene items
            if (targetSlot == g_gameState->lastPressedSlot &&
                timeSinceLastPress < 0.5 &&
                !g_gameState->inventory.slots[targetSlot].isEmpty()) {

                // ⭐ INCREMENTAR la cantidad del item en ese slot
                BlockType itemType = g_gameState->inventory.slots[targetSlot].blockType;
                g_gameState->inventory.slots[targetSlot].add(itemType, 1);

                std::cout << "📦 Stack incrementado: "
                          << g_gameState->inventory.slots[targetSlot].count
                          << "x en slot " << (targetSlot + 1) << std::endl;
            } else {
                // Comportamiento normal: simplemente seleccionar el slot
                g_gameState->inventory.selectedSlot = targetSlot;
            }

            // Actualizar tracking
            g_gameState->lastPressedSlot = targetSlot;
            g_gameState->lastSlotPressTime = currentTime;
        }
    }

    // No procesar teclas de movimiento si está pausado o inventario abierto
    if (g_gameState->isPaused || g_gameState->inventoryOpen) return;

    // F recoge el pedacito que se mira. Solo al pulsar, no al mantener.
    if (action == GLFW_PRESS && key == GLFW_KEY_F &&
        g_gameState->screenState == SCREEN_IN_GAME) {
        recogerPedazoMirado(g_gameState);
    }
    // G hace el gesto elegido en Avatar > MOVIMIENTO (otra vez G lo corta).
    if (action == GLFW_PRESS && key == GLFW_KEY_G && g_gameState->screenState == SCREEN_IN_GAME) {
        g_gestoPedido = true;
        g_estad.contar(Estadisticas::GESTOS);
    }

    if (action == GLFW_PRESS) {
        // ⭐⭐⭐ TECLAS A-Z (minúsculas) + Ñ
        if (key == GLFW_KEY_A) g_gameState->keys['a'] = true;
        if (key == GLFW_KEY_B) g_gameState->keys['b'] = true;
        if (key == GLFW_KEY_C) g_gameState->keys['c'] = true;
        if (key == GLFW_KEY_D) g_gameState->keys['d'] = true;
        if (key == GLFW_KEY_E) g_gameState->keys['e'] = true;
        if (key == GLFW_KEY_F) g_gameState->keys['f'] = true;
        if (key == GLFW_KEY_G) g_gameState->keys['g'] = true;
        if (key == GLFW_KEY_H) g_gameState->keys['h'] = true;
        if (key == GLFW_KEY_I) g_gameState->keys['i'] = true;
        if (key == GLFW_KEY_J) g_gameState->keys['j'] = true;
        if (key == GLFW_KEY_K) g_gameState->keys['k'] = true;
        if (key == GLFW_KEY_L) g_gameState->keys['l'] = true;
        if (key == GLFW_KEY_M) g_gameState->keys['m'] = true;
        if (key == GLFW_KEY_N) g_gameState->keys['n'] = true;
        if (key == GLFW_KEY_O) g_gameState->keys['o'] = true;
        if (key == GLFW_KEY_P) g_gameState->keys['p'] = true;
        if (key == GLFW_KEY_Q) g_gameState->keys['q'] = true;
        if (key == GLFW_KEY_R) g_gameState->keys['r'] = true;
        if (key == GLFW_KEY_S) g_gameState->keys['s'] = true;
        if (key == GLFW_KEY_T) g_gameState->keys['t'] = true;
        if (key == GLFW_KEY_U) g_gameState->keys['u'] = true;
        if (key == GLFW_KEY_V) g_gameState->keys['v'] = true;
        if (key == GLFW_KEY_W) g_gameState->keys['w'] = true;
        if (key == GLFW_KEY_X) g_gameState->keys['x'] = true;
        if (key == GLFW_KEY_Y) g_gameState->keys['y'] = true;
        if (key == GLFW_KEY_Z) g_gameState->keys['z'] = true;

        // ⭐ Ñ (se mapea a código ASCII extendido 241 o se puede usar un slot especial)
        // GLFW no tiene GLFW_KEY_Ñ nativo, pero podemos usar un slot personalizado
        // Usaremos el índice 164 que corresponde a 'ñ' en Latin-1
        if (key == 164 || key == 209) g_gameState->keys[164] = true;  // ñ/Ñ

        // ⭐ ESPACIO
        if (key == GLFW_KEY_SPACE) g_gameState->keys[' '] = true;
    } else if (action == GLFW_RELEASE) {
        // ⭐⭐⭐ RELEASE A-Z (minúsculas) + Ñ
        if (key == GLFW_KEY_A) g_gameState->keys['a'] = false;
        if (key == GLFW_KEY_B) g_gameState->keys['b'] = false;
        if (key == GLFW_KEY_C) g_gameState->keys['c'] = false;
        if (key == GLFW_KEY_D) g_gameState->keys['d'] = false;
        if (key == GLFW_KEY_E) g_gameState->keys['e'] = false;
        if (key == GLFW_KEY_F) g_gameState->keys['f'] = false;
        if (key == GLFW_KEY_G) g_gameState->keys['g'] = false;
        if (key == GLFW_KEY_H) g_gameState->keys['h'] = false;
        if (key == GLFW_KEY_I) g_gameState->keys['i'] = false;
        if (key == GLFW_KEY_J) g_gameState->keys['j'] = false;
        if (key == GLFW_KEY_K) g_gameState->keys['k'] = false;
        if (key == GLFW_KEY_L) g_gameState->keys['l'] = false;
        if (key == GLFW_KEY_M) g_gameState->keys['m'] = false;
        if (key == GLFW_KEY_N) g_gameState->keys['n'] = false;
        if (key == GLFW_KEY_O) g_gameState->keys['o'] = false;
        if (key == GLFW_KEY_P) g_gameState->keys['p'] = false;
        if (key == GLFW_KEY_Q) g_gameState->keys['q'] = false;
        if (key == GLFW_KEY_R) g_gameState->keys['r'] = false;
        if (key == GLFW_KEY_S) g_gameState->keys['s'] = false;
        if (key == GLFW_KEY_T) g_gameState->keys['t'] = false;
        if (key == GLFW_KEY_U) g_gameState->keys['u'] = false;
        if (key == GLFW_KEY_V) g_gameState->keys['v'] = false;
        if (key == GLFW_KEY_W) g_gameState->keys['w'] = false;
        if (key == GLFW_KEY_X) g_gameState->keys['x'] = false;
        if (key == GLFW_KEY_Y) g_gameState->keys['y'] = false;
        if (key == GLFW_KEY_Z) g_gameState->keys['z'] = false;

        // ⭐ Ñ
        if (key == 164 || key == 209) g_gameState->keys[164] = false;  // ñ/Ñ

        // ⭐ ESPACIO
        if (key == GLFW_KEY_SPACE) g_gameState->keys[' '] = false;
    }
}

// ⭐⭐⭐ CALLBACK DE SCROLL DEL MOUSE (Cambiar slots del hotbar) ⭐⭐⭐
void scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    if (!g_gameState) return;

    // En la pantalla de AVATAR la rueda acerca el personaje o desplaza el panel.
    if ((g_gameState->isPaused || (g_gameState->screenState == SCREEN_MAIN_MENU && g_subMenuPrincipal == 2)) &&
        g_gameState->pauseMenuState == PAUSE_MENU_SENSITIVITY) {
        g_ruedaAvatar += yoffset;
        return;
    }

    // En ESTADISTICAS la rueda pasa de pagina.
    if (g_gameState->isPaused && g_gameState->pauseMenuState == PAUSE_MENU_ESTADISTICAS) {
        if (yoffset < 0) ++g_paginaEstad;
        else if (yoffset > 0 && g_paginaEstad > 0) --g_paginaEstad;
        return;
    }
    if (g_gameState->isPaused) return;   // en pausa la rueda no cambia de casilla

    // Solo funciona en juego, no en menús
    if (g_gameState->screenState != SCREEN_IN_GAME) return;

    // ⭐ CON EL INVENTARIO ABIERTO, LA RUEDA BAJA POR LOS SLOTS
    //
    // El inventario no tiene fondo: por debajo de las cinco filas visibles
    // van saliendo mas segun se llenan. La rueda es lo que deja llegar a
    // ellas, y se puede seguir bajando indefinidamente.
    if (g_gameState->inventoryOpen) {
        // En creativo, sobre el catalogo, la rueda es suya.
        if (g_gameState->currentGameMode == 1 && !g_refineria.abierta) {
            double rx = 0.0, ry = 0.0;
            int rw = 0, rh = 0;
            const float escRueda = escalaInventarioDe(window, rw, rh);   // la pantalla de diseno
            glfwGetCursorPos(window, &rx, &ry);
            rx /= escRueda; ry /= escRueda;
            if (ruedaCatalogo((float)rx, (float)ry, rw, yoffset)) return;
        }
        // Sobre el libro de recetas abierto, la rueda baja por sus recetas.
        if (g_libro.abierto && !g_refineria.abierta && !g_hornoUI.abierto) {
            double rx = 0.0, ry = 0.0;
            int rw = 0, rh = 0;
            const float escRueda = escalaInventarioDe(window, rw, rh);
            glfwGetCursorPos(window, &rx, &ry);
            rx /= escRueda; ry /= escRueda;
            if (ruedaLibro((float)rx, (float)ry, rw, rh, yoffset)) return;
        }
        Inventory& inv = g_gameState->inventory;

        // Hasta donde se puede bajar: la ultima fila que tiene algo, mas un
        // par de filas de aire por debajo para que siempre haya sitio a la
        // vista donde soltar cosas.
        int ultimaFilaConAlgo = 0;
        for (int i = 0; i < inv.total(); ++i) {
            if (!inv.slots[(size_t)i].isEmpty()) {
                ultimaFilaConAlgo = i / Inventory::COLUMNAS;
            }
        }
        const int FILAS_VISIBLES = 5;
        const int topeScroll = ultimaFilaConAlgo + 2 - FILAS_VISIBLES + 1;

        if (yoffset > 0) {
            inv.scroll--;                       // subir
        } else if (yoffset < 0) {
            inv.scroll++;                       // bajar
        }

        if (inv.scroll < 0) inv.scroll = 0;
        if (inv.scroll > topeScroll && topeScroll > 0) inv.scroll = topeScroll;
        if (topeScroll <= 0) inv.scroll = 0;
        return;
    }

    // ⭐ Cambiar slot seleccionado con la rueda del mouse
    // yoffset > 0 = scroll arriba (slot anterior)
    // yoffset < 0 = scroll abajo (slot siguiente)

    if (yoffset > 0) {
        // Scroll arriba - slot anterior
        g_gameState->inventory.selectedSlot--;
        if (g_gameState->inventory.selectedSlot < 0) {
            g_gameState->inventory.selectedSlot = 8;  // Volver al último slot del hotbar
        }
    } else if (yoffset < 0) {
        // Scroll abajo - slot siguiente
        g_gameState->inventory.selectedSlot++;
        if (g_gameState->inventory.selectedSlot > 8) {
            g_gameState->inventory.selectedSlot = 0;  // Volver al primer slot
        }
    }
}

// ============================================================================
// ⭐ LA PANTALLA DE OPCIONES: UNA PARED DE 32 LADRILLOS
// ============================================================================
// PEDIDO: "en las opciones optimizala para 32 botones en forma de pared de
// ladrillo, y que tenga todos los botones una seccion propia que te lleva a
// cada uno una seccion con 10 botones".
//
// DOS PANTALLAS:
//   LA PARED     8 hileras de 4 ladrillos, cada hilera corrida medio ladrillo
//                respecto a la de abajo (el aparejo "a soga" de una pared de
//                verdad). Cada ladrillo es una SECCION (Opciones::Seccion) y
//                lleva su nombre. Abajo, VOLVER al menu.
//   LA SECCION   las 10 opciones de ese ladrillo en 2 columnas de 5, con el
//                mismo control de siempre: flecha izquierda, valor, flecha
//                derecha, y barra arrastrable en las numericas. Abajo,
//                RESTABLECER (solo esta seccion) y VOLVER a la pared. Esc
//                tambien vuelve a la pared.
//
// Que hay en cada seccion y que hace cada opcion vive en ui/Opciones.h (sin
// OpenGL, con tests). Aqui solo la disposicion, el dibujo y los clics, y las
// dos cosas las saca de la MISMA funcion de disposicion para que no se
// desalineen nunca.

int g_opcionArrastrada = -1;

// Una sola funcion para el dibujo y para los clics: asi no se desalinean.
DisposicionOpciones disponerOpciones(int width, int height) {
    DisposicionOpciones d{};
    const float W = (float)width, H = (float)height;

    // ---- La pared ----
    // 4 ladrillos por hilera mas medio de corrimiento = 4,5 anchos; la junta
    // (el mortero) es fija. El alto se ajusta para que quepan las 8 hileras.
    constexpr int POR_HILERA = Opciones::NUM_SECCIONES / 8;
    constexpr float JUNTA = 7.0f;
    float lw = (W - 60.0f - (POR_HILERA - 0.5f) * JUNTA) / (POR_HILERA + 0.5f);
    if (lw > 250.0f) lw = 250.0f;
    float lh = (H - 56.0f - 24.0f - 50.0f - 40.0f - 7.0f * JUNTA) / 8.0f;
    if (lh > 48.0f) lh = 48.0f;
    if (lh < 24.0f) lh = 24.0f;
    const float anchoMuro = POR_HILERA * lw + (POR_HILERA - 1) * JUNTA + (lw + JUNTA) / 2.0f;
    const float altoMuro = 8.0f * lh + 7.0f * JUNTA;
    const float altoTotal = 56.0f + altoMuro + 24.0f + 50.0f;
    float y0 = (H - altoTotal) / 2.0f;
    if (y0 < 10.0f) y0 = 10.0f;
    d.tituloY = y0;
    const float mx = (W - anchoMuro) / 2.0f, my = y0 + 56.0f;
    d.muro = { mx - JUNTA, my - JUNTA, anchoMuro + 2.0f * JUNTA, altoMuro + 2.0f * JUNTA };
    for (int s = 0; s < Opciones::NUM_SECCIONES; ++s) {
        const int fila = s / POR_HILERA, col = s % POR_HILERA;
        // Las hileras pares empiezan pegadas a la izquierda; las impares,
        // medio ladrillo mas adentro: la junta vertical cae siempre en el
        // centro del ladrillo de abajo.
        const float corre = (fila % 2) ? (lw + JUNTA) / 2.0f : 0.0f;
        d.ladrillo[s] = { mx + corre + col * (lw + JUNTA), my + fila * (lh + JUNTA), lw, lh };
    }
    // La letra mas grande que deja el nombre mas largo dentro del ladrillo.
    size_t largo = 1;
    for (int s = 0; s < Opciones::NUM_SECCIONES; ++s)
        largo = (std::max)(largo, Utf8::largo(Opciones::nombreSeccion(s)));
    d.letraLadrillo = (std::min)((std::min)(14.0f, lh * 0.36f), (lw - 14.0f) / ((float)largo * 0.7f));

    // ---- La seccion: 2 columnas de 5 ----
    constexpr float SEP = 16.0f, ALTO = 50.0f, PASO = 60.0f;
    float ancho = (W - 40.0f - SEP) / 2.0f;
    if (ancho > 330.0f) ancho = 330.0f;
    const float x0 = (W - (2.0f * ancho + SEP)) / 2.0f;
    const float yb = y0 + 70.0f;
    for (int k = 0; k < Opciones::POR_SECCION; ++k)
        d.celda[k] = { x0 + (k % 2) * (ancho + SEP), yb + (k / 2) * PASO, ancho, ALTO };
    const float yAbajo = yb + 5.0f * PASO + 18.0f;
    d.restablecer = { W / 2.0f - 310.0f, yAbajo, 300.0f, 50.0f };

    // VOLVER: en la pared, centrado bajo el muro; en la seccion, junto a
    // RESTABLECER.
    if (g_seccionOpciones < 0) d.volver = { W / 2.0f - 150.0f, my + altoMuro + 24.0f, 300.0f, 50.0f };
    else                       d.volver = { W / 2.0f + 10.0f, yAbajo, 300.0f, 50.0f };
    return d;
}

bool dentro(const CeldaUI& c, float x, float y) {
    return x >= c.x && x <= c.x + c.w && y >= c.y && y <= c.y + c.h;
}

constexpr float FLECHA = 26.0f;   // ancho de la zona de cada flecha

// La DISTANCIA es la misma barra de siempre: va con el mundo, no con el archivo.
void aplicarDistanciaBarra(int nuevo) {
    nuevo = Render::acotarBarra(nuevo);
    if (nuevo == g_gameState->renderDistance) return;
    g_gameState->renderDistance = nuevo;
    const int radio = Render::radioCargado(nuevo);
    g_barraDistancia = nuevo;
    // El techo antes de ajustar: si no, el regulador la devolveria al perfil.
    g_gameState->world.techoDistanciaUsuario = radio;
    if (g_gameState->world.ajustarDistancia(radio))
        g_gameState->world.pedirRecargaUrgente();
}

// Lo que no se lee en vivo se aplica aqui, y todo se guarda.
void opcionCambiada(int id) {
    if (id == Opciones::DISTANCIA) {
        aplicarDistanciaBarra(g_opciones[Opciones::DISTANCIA]);
        return;
    }
    aplicarOpcionEnVivo(id);
    Opciones::guardar(g_opciones, rutaOpciones());
}

// ============================================================================
// ⭐ LAS OPCIONES QUE NO SE LEEN CADA FRAME
// ============================================================================
// El HUD, la mira, el cielo, el clima o el sonido leen g_opciones al dibujar.
// Lo demas vive en sistemas con sus propias constantes (la fisica del jugador,
// las barras, el sueno, la temperatura, los pecaries...): aqui se les pasa
// cada valor, SIEMPRE desde el de fabrica por el factor (nunca sobre lo que ya
// tenian, que se iria acumulando). Con todo al 100 % queda lo de siempre.
void aplicarAjustes() {
    // ---- El jugador: CAMARA, MOVIMIENTO, SALTO y NADO ----
    if (g_playerController) {
        PlayerSys::MovementConfig& mc = g_playerController->getConfig();
        // Los valores de fabrica, tomados la primera vez.
        static PlayerSys::MovementConfig base;
        static bool conBase = false;
        if (!conBase) { base = mc; conBase = true; }
        mc.walkSpeed       = base.walkSpeed * opF(Opciones::CAMINAR);
        mc.sprintSpeed     = base.sprintSpeed * opF(Opciones::CORRER);
        mc.crouchSpeed     = base.crouchSpeed * opF(Opciones::AGACHADO);
        mc.sigiloSpeed     = base.sigiloSpeed * opF(Opciones::SIGILO);
        mc.proneSpeed      = base.proneSpeed * opF(Opciones::TUMBADO);
        mc.inspeccionSpeed = base.inspeccionSpeed * opF(Opciones::INSPECCION);
        mc.swimSpeed       = base.swimSpeed * opF(Opciones::NADAR);
        mc.paddleSpeed     = base.paddleSpeed * opF(Opciones::NADAR);   // chapotear, igual
        mc.flySpeed        = base.flySpeed * opF(Opciones::VUELO);
        mc.flySprintSpeed  = base.flySprintSpeed * opF(Opciones::VUELO_RAPIDO);
        mc.ladderSpeed     = base.ladderSpeed * opF(Opciones::ESCALERA);
        mc.jumpHeight      = base.jumpHeight * opF(Opciones::SALTO_ALTURA);
        mc.sprintJumpBoost = base.sprintJumpBoost * opF(Opciones::IMPULSO_CORRER);
        mc.gravity         = base.gravity * opF(Opciones::GRAVEDAD);
        mc.fallGravityMult = base.fallGravityMult * opF(Opciones::CAIDA_MULT);
        mc.maxFallSpeed    = base.maxFallSpeed * opF(Opciones::CAIDA_MAX);
        mc.coyoteTime      = base.coyoteTime * opF(Opciones::COYOTE);
        mc.jumpBufferTime  = base.jumpBufferTime * opF(Opciones::SALTO_ANTICIPADO);
        mc.groundAccel     = base.groundAccel * opF(Opciones::ACELERACION);
        mc.groundFriction  = base.groundFriction * opF(Opciones::FRICCION);
        mc.airAccel        = base.airAccel * opF(Opciones::CONTROL_AIRE);
        mc.waterJumpSpeed  = base.waterJumpSpeed * opF(Opciones::NADO_SUBIR);
        mc.waterGravity    = base.waterGravity * opF(Opciones::GRAVEDAD_AGUA);
        mc.waterAccel      = base.waterAccel * opF(Opciones::ACEL_AGUA);
        mc.waterFriction   = base.waterFriction * opF(Opciones::FRENO_AGUA);
        mc.wadeDrag        = (std::min)(0.99f, base.wadeDrag * opF(Opciones::VADEO_FRENO));
        mc.currentPush     = base.currentPush * opF(Opciones::CORRIENTE);
        mc.stepHeight      = base.stepHeight * opF(Opciones::ESCALON);
        mc.stepSmoothTime  = base.stepSmoothTime * opF(Opciones::TIEMPO_ESCALON);
        mc.postureEyeRate  = base.postureEyeRate * opF(Opciones::RITMO_POSTURA);
        mc.mouseSensitivity = g_gameState->mouseSensitivity * opF(Opciones::SENSIBILIDAD);
        mc.invertY         = g_gameState->invertYAxis != opSi(Opciones::INVERTIR_Y);
        mc.maxPitch        = opN(Opciones::PITCH_MAX) >= 90 ? base.maxPitch : (float)opN(Opciones::PITCH_MAX);
        mc.enableCameraSmoothing = opSi(Opciones::SUAVIZADO);
    }
    // ---- VIDA, ENERGIA y el dano de la TEMPERATURA ----
    {
        BarrasJugador::Ajustes& a = BarrasJugador::ajustes;
        a.caidaLibre = opF(Opciones::CAIDA_LIBRE);     a.danoCaida = opF(Opciones::DANO_CAIDA);
        a.aire = opF(Opciones::AIRE);                  a.ahogo = opF(Opciones::AHOGO);
        a.lava = opF(Opciones::LAVA);                  a.fuego = opF(Opciones::FUEGO);
        a.temperatura = opF(Opciones::TEMP_DANO);      a.extrema = opF(Opciones::TEMP_EXTREMO);
        a.esperaCurar = opF(Opciones::ESPERA_CURAR);   a.cura = opF(Opciones::CURACION);
        a.curaDormido = opF(Opciones::CURA_DORMIDO);   a.danoGlobal = opF(Opciones::DANO_RECIBIDO);
        a.gastoCorrer = opF(Opciones::GASTO_CORRER);   a.gastoNadar = opF(Opciones::GASTO_NADAR);
        a.gastoGolpear = opF(Opciones::GASTO_GOLPEAR); a.gastoSalto = opF(Opciones::GASTO_SALTO);
        a.recargaParado = opF(Opciones::RECARGA_PARADO); a.recargaDormido = opF(Opciones::RECARGA_DORMIDO);
        a.recargaSigilo = opF(Opciones::RECARGA_SIGILO); a.energiaCurar = opF(Opciones::ENERGIA_CURAR);
        a.energiaCorrer = opF(Opciones::ENERGIA_CORRER); a.recuperarAire = opF(Opciones::RECUPERAR_AIRE);
    }
    // ---- DORMIR ----
    {
        Dormir::Ajustes& d = Dormir::ajustes;
        d.duracion = opF(Opciones::DURACION_SUENO);     d.temprano = opF(Opciones::SUENO_MINIMO);
        d.bajada = opF(Opciones::BAJADA_CAMARA);        d.inclinacion = opF(Opciones::INCLINACION);
        d.fundidoInicio = opF(Opciones::FUNDIDO_INICIO); d.fundidoFin = opF(Opciones::FUNDIDO_FIN);
        d.horaAmanecer = Opciones::horaDespertarExtra(g_opciones);
        d.horaTemprano = Opciones::horaTempranoExtra(g_opciones);
        d.siesta = opF(Opciones::SIESTA);               d.siestaCorta = opF(Opciones::SIESTA_CORTA);
    }
    // ---- TEMPERATURA y sus efectos en pantalla ----
    {
        TemperaturaJugador::Ajustes& t = TemperaturaJugador::ajustes;
        t.rapidez = opF(Opciones::TEMP_RAPIDEZ);  t.mojado = opF(Opciones::TEMP_MOJADO);  t.secado = opF(Opciones::TEMP_SECADO);
        t.fuego = opF(Opciones::TEMP_FUEGO);      t.altura = opF(Opciones::TEMP_ALTURA);  t.lluvia = opF(Opciones::TEMP_LLUVIA);
        t.agua = opF(Opciones::TEMP_AGUA);        t.moverse = opF(Opciones::TEMP_MOVERSE);
        t.tinte = opF(Opciones::VELO_TEMPERATURA); t.vineta = opF(Opciones::VINETA);       t.temblor = opF(Opciones::TEMBLOR_FRIO);
        t.ondulacion = opF(Opciones::ONDULACION_CALOR); t.campo = opF(Opciones::FOV_TEMPERATURA);
    }
    // ---- PRECIPITACION (lo que se ve caer) ----
    {
        Precipitacion::Ajustes& p = Precipitacion::ajustes;
        p.cuanto[0] = opF(Opciones::GOTAS);  p.cuanto[1] = opF(Opciones::BOLAS_GRANIZO);
        p.cuanto[2] = opF(Opciones::COPOS);  p.cuanto[3] = opF(Opciones::GRANOS_POLVO);
        p.velocidad = opF(Opciones::CAIDA_VELOCIDAD); p.largo = opF(Opciones::GOTA_LARGO);
        p.opacidad = opF(Opciones::GOTAS_OPACIDAD);   p.deriva = opF(Opciones::DERIVA);
        p.meceo = opF(Opciones::MECEO_NIEVE);         p.noche = opF(Opciones::GOTAS_NOCHE);
    }
    // ---- PASOS ----
    {
        Audio::AjustesPasos& s = Audio::ajustesPasos;
        s.caminar = opF(Opciones::PASOS_CAMINAR);   s.correr = opF(Opciones::PASOS_CORRER);
        s.agachado = opF(Opciones::PASOS_AGACHADO); s.aterrizaje = opF(Opciones::PASOS_ATERRIZAJE);
        s.zancada = opF(Opciones::ZANCADA);         s.zancadaCorrer = opF(Opciones::ZANCADA_CORRER);
        s.zancadaAgachado = opF(Opciones::ZANCADA_AGACHADO);
        s.tono = opF(Opciones::PASOS_TONO);         s.variacion = opF(Opciones::PASOS_VARIACION);
        s.caidaQueSuena = opF(Opciones::CAIDA_QUE_SUENA);
    }
    // ---- FAUNA y PECARIES ----
    {
        namespace M = Fauna::PecariMovimiento;
        namespace A = Fauna::PecariAmenaza;
        M::VEL_ANDANDO = M::VEL_ANDANDO_FABRICA * opF(Opciones::PEC_ANDAR);
        M::VEL_TROTANDO = M::VEL_TROTANDO_FABRICA * opF(Opciones::PEC_TROTAR);
        M::VEL_GIRO = M::VEL_GIRO_FABRICA * opF(Opciones::PEC_GIRO);
        M::ACELERACION = M::ACELERACION_FABRICA * opF(Opciones::PEC_ACELERACION);
        // CONFIANZA llega a 175 %: 12,25 bloques, por debajo de la alarma (14).
        M::RADIO_COMODO_BLOQUES = M::RADIO_COMODO_BLOQUES_FABRICA * opF(Opciones::CONFIANZA);
        M::TIEMPO_DECISION_MIN = M::TIEMPO_DECISION_MIN_FABRICA * opF(Opciones::DECISION);
        M::TIEMPO_DECISION_MAX = M::TIEMPO_DECISION_MAX_FABRICA * opF(Opciones::DECISION);
        M::RADIO_DEAMBULAR = M::RADIO_DEAMBULAR_FABRICA * opF(Opciones::DEAMBULAR);
        A::DISTANCIA_HUIDA_BASE = A::DISTANCIA_HUIDA_BASE_FABRICA * opF(Opciones::PEC_DISTANCIA_HUIDA);
        A::VEL_HUIDA = A::VEL_HUIDA_FABRICA * opF(Opciones::PEC_HUIR);
        A::DURACION_ALERTA = A::DURACION_ALERTA_FABRICA * opF(Opciones::PEC_ALERTA);
        A::DURACION_DEFENSA = A::DURACION_DEFENSA_FABRICA * opF(Opciones::PEC_DEFENSA);
        A::RADIO_ALARMA = A::RADIO_ALARMA_FABRICA * opF(Opciones::PEC_ALARMA);
        A::RADIO_CRIA = A::RADIO_CRIA_FABRICA * opF(Opciones::PEC_CRIAS);
        A::ALCANCE_EMBESTIDA = A::ALCANCE_EMBESTIDA_FABRICA * opF(Opciones::EMBESTIDA);
        // Los niveles de detalle, siempre en orden (cerca < medio < lejos).
        namespace L = Fauna::LOD;
        L::DIST_LOD0 = L::DIST_LOD0_FABRICA * opF(Opciones::LOD_CERCA);
        L::DIST_LOD1 = (std::max)(L::DIST_LOD0 + 1.0f, L::DIST_LOD1_FABRICA * opF(Opciones::LOD_MEDIO));
        L::DIST_LOD2 = (std::max)(L::DIST_LOD1 + 1.0f, L::DIST_LOD2_FABRICA * opF(Opciones::LOD_LEJOS));
        Fauna::PecariRepoblacion::DENSIDAD_OBJETIVO_IND_POR_BLOQUE2 =
            Fauna::PecariRepoblacion::DENSIDAD_OBJETIVO_IND_POR_BLOQUE2_FABRICA * opF(Opciones::POBLACION);
    }
    // ---- MUNDO: lo que tardan las cosas en cambiar solas ----
    PASTO_MUERE_SEG = PASTO_MUERE_SEG_FABRICA * opF(Opciones::PASTO_MUERE);
    HOJA_PUDRIR_MIN = HOJA_PUDRIR_MIN_FABRICA * opF(Opciones::HOJAS_PUDRIR);
    HOJA_PUDRIR_MAX = HOJA_PUDRIR_MAX_FABRICA * opF(Opciones::HOJAS_PUDRIR);
    TIRAS_DESBABAR_SEG = TIRAS_DESBABAR_SEG_FABRICA * opF(Opciones::TIRAS_DESBABAR);
    PENCA_SECAR_SEG = PENCA_SECAR_SEG_FABRICA * opF(Opciones::PENCA_SECAR);
    AGUAMIEL_SEG = AGUAMIEL_SEG_FABRICA * opF(Opciones::AGUAMIEL);
    TUNA_HORAS_MADURAR = TUNA_HORAS_MADURAR_FABRICA * opF(Opciones::TUNAS);
    NUBES_CADA_S = Opciones::nubesCadaS(g_opciones);
    if (g_gameState) g_gameState->autoSaveInterval = Opciones::autoguardadoSeg(g_opciones);
    // ---- SONIDO ----
    ::HORNO_SE_OYE_A = HORNO_SE_OYE_A_FABRICA * opF(Opciones::HORNO_DISTANCIA);
    ::HORNO_VOLUMEN = HORNO_VOLUMEN_FABRICA * opF(Opciones::HORNO_VOLUMEN);
    g_musica.activa = opSi(Opciones::MUSICA);
    // ---- ATAJOS, TECLAS y RENDIMIENTO ----
    PlayerSys::InputManager::DOUBLE_TAP_WINDOW = Opciones::dobleToque(g_opciones);
    rehacerTeclas();
    g_perfil.fpsMinimo = Opciones::fpsMinimo(g_opciones);
    // ---- DEPURACION ----
    g_playerDebug.showHitbox = opSi(Opciones::DBG_HITBOX);
    g_playerDebug.showVelocity = opSi(Opciones::DBG_VELOCIDAD);
    g_playerDebug.showNormals = opSi(Opciones::DBG_NORMALES);
    g_playerDebug.showMoveDir = opSi(Opciones::DBG_DIRECCION);
    g_playerDebug.showStateText = opSi(Opciones::DBG_ESTADO);
    if (Profiler::isVisible() != opSi(Opciones::DBG_RENDIMIENTO)) Profiler::toggle();
    g_hidroDebug = opSi(Opciones::DBG_AGUA);
    DEBUG_HOTBAR = opSi(Opciones::DBG_HOTBAR);
}

// La opcion `id` acaba de cambiar (o -1, al arrancar: todas).
void aplicarOpcionEnVivo(int id) {
    aplicarAjustes();
    GLFWwindow* ventana = glfwGetCurrentContext();
    if (!ventana) return;
    if (id == Opciones::VSYNC) glfwSwapInterval(g_opciones[Opciones::VSYNC]);
    if ((id == Opciones::PANTALLA_COMPLETA || id < 0) &&
        g_isFullscreen != opSi(Opciones::PANTALLA_COMPLETA))
        alternarPantallaCompleta(ventana);
}

static float fraccionBarra(const CeldaUI& c, float x) {
    return (x - (c.x + FLECHA)) / (c.w - 2 * FLECHA);
}

void arrastrarOpcion(float x, int width, int height) {
    const int id = g_opcionArrastrada;
    if (id < 0 || g_seccionOpciones < 0) return;
    const DisposicionOpciones d = disponerOpciones(width, height);
    const int k = Opciones::posicionEnSeccion(id);
    if (k < 0) return;
    const int antes = g_opciones[id];
    g_opciones.ponerFraccion(id, fraccionBarra(d.celda[k], x));
    if (g_opciones[id] != antes) opcionCambiada(id);
}

// Esc dentro de una seccion vuelve a la pared (y no cierra las opciones).
bool opcionesEscVuelveALaPared() {
    if (g_seccionOpciones < 0) return false;
    g_seccionOpciones = -1;
    g_opcionArrastrada = -1;
    return true;
}

void clicOpciones(float x, float y, int width, int height) {
    const DisposicionOpciones d = disponerOpciones(width, height);
    if (g_seccionOpciones < 0) {
        // ---- La pared ----
        if (dentro(d.volver, x, y)) {
            g_gameState->pauseMenuState = PAUSE_MENU_MAIN;
            return;
        }
        for (int s = 0; s < Opciones::NUM_SECCIONES; ++s)
            if (dentro(d.ladrillo[s], x, y)) { g_seccionOpciones = s; return; }
        return;
    }
    // ---- Una seccion ----
    const int s = g_seccionOpciones;
    if (dentro(d.volver, x, y)) { g_seccionOpciones = -1; return; }
    if (dentro(d.restablecer, x, y)) {
        for (int k = 0; k < Opciones::POR_SECCION; ++k) {
            const int id = Opciones::opcionDeSeccion(s, k);
            if (id == Opciones::DISTANCIA) continue;      // va con el mundo
            if (g_opciones[id] == Opciones::def(id).porDefecto) continue;
            g_opciones.poner(id, Opciones::def(id).porDefecto);
            opcionCambiada(id);
        }
        return;
    }
    g_opciones.v[Opciones::DISTANCIA] = g_gameState->renderDistance;
    for (int k = 0; k < Opciones::POR_SECCION; ++k) {
        const CeldaUI& c = d.celda[k];
        if (!dentro(c, x, y)) continue;
        const int i = Opciones::opcionDeSeccion(s, k);
        if (x < c.x + FLECHA) g_opciones.anterior(i);
        else if (x > c.x + c.w - FLECHA) g_opciones.siguiente(i);
        else if (Opciones::def(i).tipo != Opciones::LISTA) {
            g_opciones.ponerFraccion(i, fraccionBarra(c, x));
            g_opcionArrastrada = i;
        } else {
            g_opciones.siguiente(i);
        }
        opcionCambiada(i);
        return;
    }
}

void rectUI(float x0, float y0, float x1, float y1) {
    glBegin(GL_QUADS);
    glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
}
void bordeUI(const CeldaUI& c) {
    glBegin(GL_LINE_LOOP);
    glVertex2f(c.x, c.y); glVertex2f(c.x + c.w, c.y);
    glVertex2f(c.x + c.w, c.y + c.h); glVertex2f(c.x, c.y + c.h);
    glEnd();
}
void textoCentrado(const std::string& s, float cx, float y, float size) {
    // El ancho, en caracteres: una vocal con acento son dos bytes y una letra.
    renderText(s.c_str(), cx - Utf8::largo(s) * size * 0.7f / 2.0f, y, size);
}

// Un boton plano de abajo (VOLVER, RESTABLECER).
static void botonPlanoOpciones(const CeldaUI& b, const char* texto, float mx, float my) {
    const bool hv = dentro(b, mx, my);
    if (hv) ratonSobreBoton();
    glColor4f(hv ? 0.5f : 0.3f, hv ? 0.5f : 0.3f, hv ? 0.5f : 0.3f, 0.9f);
    rectUI(b.x, b.y, b.x + b.w, b.y + b.h);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    textoCentrado(texto, b.x + b.w / 2.0f, b.y + 15, 20);
}

// Un ladrillo: barro cocido, cada uno de un tono algo distinto (fijo, sale de
// su numero), con la cara de arriba mas clara y la de abajo mas oscura para
// que se lea el relieve, y unas pecas de la coccion.
static void dibujarLadrillo(const CeldaUI& c, int s, bool hover, float letra) {
    uint32_t h = (uint32_t)s * 2654435761u;
    auto azar = [&h]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return (h & 1023u) / 1023.0f; };
    const float tono = 0.86f + 0.22f * azar();
    float r = 0.62f * tono, g = 0.27f * tono, b = 0.17f * tono;
    if (hover) { r = (std::min)(1.0f, r * 1.30f + 0.05f); g = (std::min)(1.0f, g * 1.30f + 0.03f); b = (std::min)(1.0f, b * 1.25f); }
    const float x0 = c.x, y0 = c.y, x1 = c.x + c.w, y1 = c.y + c.h;
    // La cara, con un degradado de arriba (luz) a abajo (sombra).
    glBegin(GL_QUADS);
    glColor4f((std::min)(1.0f, r * 1.12f), (std::min)(1.0f, g * 1.12f), (std::min)(1.0f, b * 1.12f), 1.0f);
    glVertex2f(x0, y0); glVertex2f(x1, y0);
    glColor4f(r * 0.82f, g * 0.82f, b * 0.82f, 1.0f);
    glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
    // Arista de luz arriba-izquierda y de sombra abajo-derecha.
    glColor4f(1.0f, 0.78f, 0.62f, 0.35f);
    rectUI(x0, y0, x1, y0 + 2.0f);
    rectUI(x0, y0, x0 + 2.0f, y1);
    glColor4f(0.0f, 0.0f, 0.0f, 0.35f);
    rectUI(x0, y1 - 3.0f, x1, y1);
    rectUI(x1 - 2.0f, y0, x1, y1);
    // Las pecas.
    glColor4f(0.18f, 0.07f, 0.04f, 0.30f);
    for (int k = 0; k < 7; ++k) {
        const float px = x0 + 6.0f + azar() * (c.w - 12.0f), py = y0 + 5.0f + azar() * (c.h - 10.0f);
        rectUI(px, py, px + 2.0f, py + 2.0f);
    }
    if (hover) {
        glLineWidth(2.0f);
        glColor4f(1.0f, 0.93f, 0.80f, 1.0f);
        bordeUI(c);
        glLineWidth(1.0f);
    }
    // El nombre, con sombra para que se lea sobre el barro.
    const std::string nombre = Opciones::nombreSeccion(s);
    const float ty = c.y + (c.h - letra) / 2.0f;
    glColor4f(0.10f, 0.03f, 0.01f, 0.85f);
    textoCentrado(nombre, c.x + c.w / 2.0f + 1.0f, ty + 1.0f, letra);
    glColor4f(1.0f, 0.95f, 0.88f, 1.0f);
    textoCentrado(nombre, c.x + c.w / 2.0f, ty, letra);
}

void renderOpciones(int width, int height, float mx, float my) {
    const DisposicionOpciones d = disponerOpciones(width, height);
    g_opciones.v[Opciones::DISTANCIA] = g_gameState->renderDistance;
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    if (g_seccionOpciones < 0) {
        // ---- La pared ----
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        textoCentrado("OPCIONES", width / 2.0f, d.tituloY, 32);
        // El mortero: un gris calizo detras de todos los ladrillos.
        glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
        rectUI(d.muro.x + 5.0f, d.muro.y + 6.0f, d.muro.x + d.muro.w + 5.0f, d.muro.y + d.muro.h + 6.0f);
        glColor4f(0.58f, 0.55f, 0.50f, 0.96f);
        rectUI(d.muro.x, d.muro.y, d.muro.x + d.muro.w, d.muro.y + d.muro.h);
        for (int s = 0; s < Opciones::NUM_SECCIONES; ++s) {
            const bool hover = dentro(d.ladrillo[s], mx, my);
            if (hover) ratonSobreBoton();
            dibujarLadrillo(d.ladrillo[s], s, hover, d.letraLadrillo);
        }
        botonPlanoOpciones(d.volver, "VOLVER", mx, my);
        return;
    }

    // ---- Una seccion ----
    const int s = g_seccionOpciones;
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    textoCentrado(Opciones::nombreSeccion(s), width / 2.0f, d.tituloY, 30);
    glColor4f(0.62f, 0.50f, 0.42f, 1.0f);
    textoCentrado("OPCIONES  -  ESC PARA VOLVER A LA PARED", width / 2.0f, d.tituloY + 38.0f, 11);

    for (int k = 0; k < Opciones::POR_SECCION; ++k) {
        const int i = Opciones::opcionDeSeccion(s, k);
        const CeldaUI& c = d.celda[k];
        const bool hover = dentro(c, mx, my) || g_opcionArrastrada == i;
        if (hover) ratonSobreBoton();
        glColor4f(hover ? 0.17f : 0.10f, hover ? 0.19f : 0.11f, hover ? 0.26f : 0.16f, 0.94f);
        rectUI(c.x, c.y, c.x + c.w, c.y + c.h);
        glLineWidth(hover ? 2.0f : 1.0f);
        if (hover) glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        else glColor4f(0.40f, 0.45f, 0.56f, 1.0f);
        bordeUI(c);
        glLineWidth(1.0f);
        // Una marca del color del ladrillo si no esta en su valor de fabrica.
        if (g_opciones[i] != Opciones::def(i).porDefecto) {
            glColor4f(0.85f, 0.42f, 0.26f, 1.0f);
            rectUI(c.x, c.y, c.x + 3.0f, c.y + c.h);
        }

        glColor4f(0.72f, 0.78f, 0.90f, 1.0f);
        renderText(Opciones::def(i).nombre, c.x + 10, c.y + 7, 11);

        // Las flechas.
        const float fy = c.y + 30.0f;
        glColor4f(1.0f, 1.0f, 1.0f, 0.9f);
        glBegin(GL_TRIANGLES);
        glVertex2f(c.x + 9, fy); glVertex2f(c.x + 18, fy - 6); glVertex2f(c.x + 18, fy + 6);
        glVertex2f(c.x + c.w - 9, fy); glVertex2f(c.x + c.w - 18, fy - 6);
        glVertex2f(c.x + c.w - 18, fy + 6);
        glEnd();

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        textoCentrado(g_opciones.texto(i), c.x + c.w / 2.0f, c.y + 23, 13);

        if (Opciones::def(i).tipo != Opciones::LISTA) {
            const float bx0 = c.x + FLECHA, bx1 = c.x + c.w - FLECHA;
            const float by = c.y + c.h - 8.0f;
            glColor4f(0.25f, 0.27f, 0.33f, 1.0f);
            rectUI(bx0, by, bx1, by + 3);
            glColor4f(0.40f, 0.70f, 1.0f, 1.0f);
            rectUI(bx0, by, bx0 + (bx1 - bx0) * g_opciones.fraccion(i), by + 3);
        }
    }
    botonPlanoOpciones(d.restablecer, "RESTABLECER", mx, my);
    botonPlanoOpciones(d.volver, "VOLVER", mx, my);
}

// ============================================================================
// ⭐ EL MENU DE PAUSA DE 20 BOTONES
// ============================================================================
// La disposicion (que botones, en que fila, que rectangulo) vive en
// ui/MenuPausa.h, sin OpenGL y con tests. Aqui esta lo que necesita el motor:
// el dibujo, los rotulos que cambian (MUSICA: SI / NO) y lo que hace cada uno.
//
// Las pantallas de dentro (estadisticas, logros, info, controles...) son todas
// la misma: un titulo y una lista de filas "nombre ... valor" con paginas.
// `filasDePantallaDePausa` da las filas y la usan el dibujo Y el clic, para
// que los dos cuenten las mismas paginas.

std::string g_avisoPausa;            // la linea bajo los botones ("PARTIDA GUARDADA")
double g_avisoPausaHasta = 0.0;
static void avisarEnPausa(const std::string& s) {
    g_avisoPausa = s;
    g_avisoPausaHasta = glfwGetTime() + 4.0;
}

// Las capturas van junto al log y las opciones (%LOCALAPPDATA%\VoxelWorld):
// la carpeta del juego puede no dejar escribir si esta en Archivos de programa.
static std::string carpetaDeCapturas() {
    const char* base = getenv("LOCALAPPDATA");
    return (base && *base) ? std::string(base) + "\\VoxelWorld\\capturas"
                           : std::string("capturas");
}

static void abrirCarpeta(const std::string& ruta) {
    try {
        std::filesystem::create_directories(ruta);
        const std::string abs = std::filesystem::absolute(ruta).string();
        ShellExecuteA(nullptr, "open", abs.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    } catch (const std::exception& e) {
        std::cerr << "No se pudo abrir la carpeta " << ruta << ": " << e.what() << std::endl;
        avisarEnPausa("NO SE PUDO ABRIR LA CARPETA");
    }
}

// ⭐ LA CAPTURA SE HACE JUSTO ANTES DEL SWAP, NO AL PULSAR EL BOTON.
//
// Al pulsar, lo que hay dibujado es el menu de pausa: la foto saldria con los
// 20 botones encima. El boton solo levanta g_capturaPedida; ese frame el menu
// no se dibuja (ver el bucle principal) y aqui, con el frame ya terminado
// -- saturacion incluida --, se lee la imagen. Dura un frame: no se nota.
// Lee el frame que hay en el back buffer y lo escribe en `ruta` como PNG.
bool escribirFrameEnPNG(GLFWwindow* window, const std::string& ruta) {
    int w = 0, h = 0;
    glfwGetFramebufferSize(window, &w, &h);
    if (w <= 0 || h <= 0) return false;

    std::vector<unsigned char> px((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);      // filas de 3*w bytes, sin relleno
    glReadBuffer(GL_BACK);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    // OpenGL entrega la fila de abajo primero; un PNG empieza por arriba.
    const size_t fila = (size_t)w * 3;
    std::vector<unsigned char> tmp(fila);
    for (int y = 0; y < h / 2; ++y) {
        unsigned char* a = px.data() + (size_t)y * fila;
        unsigned char* b = px.data() + (size_t)(h - 1 - y) * fila;
        memcpy(tmp.data(), a, fila);
        memcpy(a, b, fila);
        memcpy(b, tmp.data(), fila);
    }
    return stbi_write_png(ruta.c_str(), w, h, 3, px.data(), (int)fila) != 0;
}

void guardarCapturaSiSePidio(GLFWwindow* window) {
    if (!g_capturaPedida) return;
    g_capturaPedida = false;

    char nombre[64] = "captura.png";
    const time_t ahora = time(nullptr);
    if (const tm* t = localtime(&ahora)) strftime(nombre, sizeof(nombre), "captura-%Y%m%d-%H%M%S.png", t);

    const std::string carpeta = carpetaDeCapturas();
    std::error_code ec;
    std::filesystem::create_directories(carpeta, ec);
    const std::string ruta = carpeta + "\\" + nombre;
    if (escribirFrameEnPNG(window, ruta)) {
        g_estad.contar(Estadisticas::CAPTURAS);
        avisarEnPausa(std::string("CAPTURA GUARDADA: ") + nombre);
        std::cout << "Captura guardada: " << ruta << std::endl;
    } else {
        avisarEnPausa("NO SE PUDO GUARDAR LA CAPTURA");
        std::cerr << "No se pudo escribir la captura: " << ruta << std::endl;
    }
}

static std::string rotuloDePausa(int boton) {
    switch (boton) {
        case MenuPausa::VOLVER:            return "VOLVER A JUGAR";
        case MenuPausa::OPCIONES:          return "OPCIONES";
        case MenuPausa::ESTADISTICAS:      return "ESTADISTICAS";
        case MenuPausa::LOGROS:            return "LOGROS";
        case MenuPausa::BUGS:              return "REPORTAR BUGS";
        case MenuPausa::GUARDAR:           return "GUARDAR PARTIDA";
        case MenuPausa::CARPETA_MUNDO:     return "CARPETA DEL MUNDO";
        case MenuPausa::INFO_MUNDO:        return "INFO DEL MUNDO";
        case MenuPausa::CONTROLES:         return "CONTROLES";
        case MenuPausa::CAPTURA:           return "CAPTURA DE PANTALLA";
        case MenuPausa::VER_CAPTURAS:      return "VER CAPTURAS";
        case MenuPausa::PANTALLA_COMPLETA: return g_isFullscreen ? "MODO VENTANA" : "PANTALLA COMPLETA";
        case MenuPausa::HUD:               return g_hudOculto ? "HUD: OCULTO" : "HUD: VISIBLE";
        case MenuPausa::MUSICA:            return g_musica.activa ? "MUSICA: SI" : "MUSICA: NO";
        case MenuPausa::SIGUIENTE_CANCION: return "SIGUIENTE CANCION";
        case MenuPausa::DEPURACION:        return g_playerDebug.anyEnabled() ? "DEPURACION: SI" : "DEPURACION: NO";
        case MenuPausa::RECARGAR_CHUNKS:   return "RECARGAR CHUNKS";
        case MenuPausa::ACERCA:            return "ACERCA DE";
        case MenuPausa::SALIR_MENU:        return "GUARDAR Y SALIR AL MENU";
        case MenuPausa::SALIR_JUEGO:       return "SALIR DEL JUEGO";
    }
    return "";
}

// ⭐ EL BOTON, CON VOLUMEN. PEDIDO: "quiero que mejores el diseno de los
// botones". Antes era un rectangulo plano con un borde. Ahora parece una tecla
// de bloque: sombra debajo, la cara con degradado (clara arriba, oscura abajo),
// un bisel de luz por arriba y por la izquierda y otro de sombra por abajo y
// por la derecha, el borde negro fino, y el rotulo con su sombra. Con el raton
// encima se aclara, sube un pixel y enciende una linea del color del boton.
void botonDePausa(const MenuPausa::Rect& r, const std::string& rotulo, float letraMax,
                         bool hover, float cr, float cg, float cb) {
    if (hover) ratonSobreBoton();
    const float sube = hover ? 1.0f : 0.0f;
    const float x0 = r.x, y0 = r.y - sube, x1 = r.x + r.w, y1 = r.y + r.h - sube;
    const float k = hover ? 1.45f : 1.0f;
    auto c = [&](float f, float a) {
        glColor4f(std::fmin(cr * k * f, 1.0f), std::fmin(cg * k * f, 1.0f), std::fmin(cb * k * f, 1.0f), a);
    };

    // La sombra que deja sobre el mundo.
    glColor4f(0.0f, 0.0f, 0.0f, 0.38f);
    rectUI(x0 + 3.0f, y0 + 4.0f + sube, x1 + 3.0f, y1 + 4.0f + sube);

    // La cara: degradado de arriba abajo.
    glBegin(GL_QUADS);
    c(1.35f, 0.96f); glVertex2f(x0, y0); glVertex2f(x1, y0);
    c(0.80f, 0.96f); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();

    // El bisel: luz arriba y a la izquierda, sombra abajo y a la derecha.
    const float B = 2.0f;
    c(2.10f, 0.95f);
    rectUI(x0, y0, x1, y0 + B);
    rectUI(x0, y0, x0 + B, y1);
    c(0.45f, 0.95f);
    rectUI(x0, y1 - B, x1, y1);
    rectUI(x1 - B, y0, x1, y1);

    // El borde, y la linea encendida con el raton encima.
    glLineWidth(1.0f);
    glColor4f(0.02f, 0.02f, 0.03f, 1.0f);
    bordeUI(CeldaUI{ x0, y0, r.w, r.h });
    if (hover) {
        glColor4f(1.0f, 1.0f, 1.0f, 0.95f);
        bordeUI(CeldaUI{ x0 - 1.0f, y0 - 1.0f, r.w + 2.0f, r.h + 2.0f });
        c(3.2f, 1.0f);
        rectUI(x0 + 6.0f, y1 - B - 3.0f, x1 - 6.0f, y1 - B - 1.0f);
    }

    // El rotulo, con su sombra.
    const float letra = MenuPausa::letraQueCabe(r, (int)rotulo.size(), letraMax);
    const float ty = y0 + (r.h - letra) / 2.0f;
    glColor4f(0.0f, 0.0f, 0.0f, 0.75f);
    textoCentrado(rotulo, r.x + r.w / 2.0f + 1.5f, ty + 1.5f, letra);
    if (hover) glColor4f(1.0f, 1.0f, 0.82f, 1.0f);
    else glColor4f(0.94f, 0.95f, 0.98f, 1.0f);
    textoCentrado(rotulo, r.x + r.w / 2.0f, ty, letra);
}

void renderMenuPausa(int width, int height, float mx, float my) {
    const MenuPausa::Disposicion d = MenuPausa::disponer(width, height);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.0f, 0.0f, 0.0f, 0.22f);       // un velo mas: los botones destacan
    rectUI(0, 0, (float)width, (float)height);

    glColor4f(0.0f, 0.0f, 0.0f, 0.75f);
    textoCentrado("PAUSA", width / 2.0f + 2.0f, d.tituloY + 8.0f, 34);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    textoCentrado("PAUSA", width / 2.0f, d.tituloY + 6.0f, 34);

    for (int b = 0; b < MenuPausa::NUM; ++b) {
        const MenuPausa::Rect& r = d.boton[b];
        // Verde el de volver, rojo los de salir, y el resto como las opciones.
        float cr = 0.20f, cg = 0.23f, cb = 0.31f;
        if (b == MenuPausa::VOLVER) { cr = 0.16f; cg = 0.42f; cb = 0.20f; }
        else if (b == MenuPausa::SALIR_MENU || b == MenuPausa::SALIR_JUEGO) { cr = 0.46f; cg = 0.17f; cb = 0.15f; }
        botonDePausa(r, rotuloDePausa(b), d.letra, r.contiene(mx, my), cr, cg, cb);
    }

    if (!g_avisoPausa.empty() && glfwGetTime() < g_avisoPausaHasta) {
        glColor4f(1.0f, 0.9f, 0.3f, 1.0f);
        textoCentrado(g_avisoPausa, width / 2.0f, d.avisoY, 13);
    }
    glLineWidth(1.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

static const char* tituloDePantallaDePausa(PauseMenuState s) {
    switch (s) {
        case PAUSE_MENU_ESTADISTICAS: return "ESTADISTICAS";
        case PAUSE_MENU_LOGROS:       return "LOGROS";
        case PAUSE_MENU_BUGS:         return "REPORTAR BUGS";
        case PAUSE_MENU_INFO_MUNDO:   return "INFO DEL MUNDO";
        case PAUSE_MENU_CONTROLES:    return "CONTROLES";
        case PAUSE_MENU_ACERCA:       return "ACERCA DE";
        default:                      return "";
    }
}

static FilasDePausa filasDePantallaDePausa(PauseMenuState s) {
    FilasDePausa f;
    char b[96];
    switch (s) {
        case PAUSE_MENU_ESTADISTICAS:
            for (int i = 0; i < Estadisticas::NUM; ++i)
                f.push_back({ Estadisticas::info(i).nombre,
                              Estadisticas::formato(i, g_estad.v[i], g_estad.tiene[i]) });
            break;

        case PAUSE_MENU_INFO_MUNDO: {
            const GameState* st = g_gameState;
            f.push_back({ "MUNDO", st->currentWorldTitle.empty() ? st->currentWorldName : st->currentWorldTitle });
            f.push_back({ "SEMILLA", std::to_string(st->world.getSeed()) });
            f.push_back({ "MODO", st->currentGameMode == 0 ? "SUPERVIVENCIA" : "CREATIVO" });
            const double dias = g_horaDelMundoSegundos / SEGUNDOS_POR_DIA;
            f.push_back({ "DIA", std::to_string((long long)std::floor(dias) + 1) });
            const double hora = (dias - std::floor(dias)) * 24.0;
            snprintf(b, sizeof(b), "%02d:%02d", (int)hora, (int)((hora - (int)hora) * 60.0));
            f.push_back({ "HORA DEL MUNDO", b });
            snprintf(b, sizeof(b), "X %.0f  Y %.0f  Z %.0f",
                     std::floor(st->player.position.x), std::floor(st->player.position.y),
                     std::floor(st->player.position.z));
            f.push_back({ "POSICION", b });
            f.push_back({ "TIEMPO JUGADO",
                          Estadisticas::formato(Estadisticas::TIEMPO_JUGADO,
                                                g_estad.v[Estadisticas::TIEMPO_JUGADO]) });
            f.push_back({ "CHUNKS CARGADOS", std::to_string((int)st->world.getChunkCount()) });
            f.push_back({ "DISTANCIA DE VISION", std::to_string(st->renderDistance) + " CHUNKS" });
            f.push_back({ "CANCIONES EN LA CARPETA", std::to_string(g_musica.cuantas()) });
            break;
        }

        case PAUSE_MENU_CONTROLES:
            f = {
                { "MOVERSE", "W A S D" },
                { "CORRER", "W DOS VECES" },
                { "SALTAR / NADAR HACIA ARRIBA", "ESPACIO" },
                { "AGACHARSE / TUMBARSE", "SHIFT" },
                { "SIGILO", "CTRL" },
                { "MINAR / GOLPEAR", "CLIC IZQUIERDO" },
                { "COLOCAR", "CLIC DERECHO" },
                { "ELEGIR CASILLA", "1-9 O LA RUEDA" },
                { "INVENTARIO", "E" },
                { "TIRAR OBJETO", "Q" },
                { "RECOGER DEL SUELO", "F" },
                { "DORMIR", "Z" },
                { "GESTO", "G" },
                { "VOLAR (CREATIVO)", "V" },
                { "RECARGAR CHUNKS", "R" },
                { "DEPURACION", "F3" },
                { "RENDIMIENTO", "F7" },
                { "PANTALLA COMPLETA", "F11" },
                { "PAUSA", "ESC" },
            };
            break;

        case PAUSE_MENU_ACERCA:
            f.push_back({ "JUEGO", "VOXEL WORLD" });
            f.push_back({ "VERSION", versionDelJuego() });
            f.push_back({ "COMPILADO", fechaDelBuild() });
            f.push_back({ "MOTOR", "PROPIO, EN C++ Y OPENGL" });
            f.push_back({ "ESTADISTICAS QUE SE LLEVAN", std::to_string((int)Estadisticas::NUM) });
            break;

        // LOGROS y REPORTAR BUGS estan vacias a proposito (PEDIDO: "Logros,
        // que por ahora estara vacio, otro sera de Reportar bugs que estara
        // vacia su seccion").
        default: break;
    }
    return f;
}
static CuadroDeNombre cuadroDeNombre(int width, int height, const MenuPausa::Listado& l) {
    CuadroDeNombre c;
    const float W = (float)width, H = (float)height;
    c.abrir = { l.volver.x, l.volver.y - l.volver.h - 12.0f, l.volver.w, l.volver.h };
    const float cw = (std::min)(620.0f, W - 32.0f), ch = 196.0f;
    c.caja = { (W - cw) / 2.0f, (std::max)(8.0f, (H - ch) / 2.0f), cw, ch };
    c.campo = { c.caja.x + 20.0f, c.caja.y + 52.0f, cw - 40.0f, 42.0f };
    const float bw = (cw - 60.0f) / 2.0f;
    c.guardar = { c.caja.x + 20.0f, c.caja.y + ch - 58.0f, bw, 42.0f };
    c.cancelar = { c.caja.x + 40.0f + bw, c.caja.y + ch - 58.0f, bw, 42.0f };
    return c;
}

void renderPantallaDePausa(int width, int height, float mx, float my) {
    const PauseMenuState s = g_gameState->pauseMenuState;
    const FilasDePausa filas = filasDePantallaDePausa(s);
    const MenuPausa::Listado l = MenuPausa::listar(width, height, (int)filas.size());
    int pagina = 0;
    if (s == PAUSE_MENU_ESTADISTICAS)
        pagina = g_paginaEstad = MenuPausa::paginaValida(g_paginaEstad, l.paginas);

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Un velo mas: detras sigue el mundo, y una lista larga no se leeria.
    glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
    rectUI(0, 0, (float)width, (float)height);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    textoCentrado(tituloDePantallaDePausa(s), width / 2.0f, l.tituloY, 32);

    const float cw = l.letra * 0.7f;        // ancho de un caracter
    const int desde = pagina * l.porPagina;
    for (int k = 0; k < l.porPagina && desde + k < (int)filas.size(); ++k) {
        const int col = k / l.filas, fil = k % l.filas;
        const float x = l.x0 + col * (l.anchoColumna + 30.0f);
        const float y = l.y0 + fil * l.pasoFila;
        if (fil % 2 == 0) {                 // una fila si y otra no, para seguir la linea
            glColor4f(1.0f, 1.0f, 1.0f, 0.06f);
            rectUI(x - 6.0f, y - 4.0f, x + l.anchoColumna + 6.0f, y + l.pasoFila - 4.0f);
        }
        const auto& fila = filas[desde + k];
        glColor4f(0.80f, 0.85f, 0.95f, 1.0f);
        renderText(fila.first.c_str(), x, y, l.letra);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderText(fila.second.c_str(), x + l.anchoColumna - fila.second.size() * cw, y, l.letra);
    }

    if (l.paginas > 1) {
        char b[32];
        snprintf(b, sizeof(b), "PAGINA %d/%d", pagina + 1, l.paginas);
        glColor4f(0.75f, 0.80f, 0.90f, 1.0f);
        textoCentrado(b, width / 2.0f, l.volver.y - 20.0f, 12);
        botonDePausa(l.anterior, "ANTERIOR", 16, l.anterior.contiene(mx, my), 0.20f, 0.23f, 0.31f);
        botonDePausa(l.siguiente, "SIGUIENTE", 16, l.siguiente.contiene(mx, my), 0.20f, 0.23f, 0.31f);
    }
    botonDePausa(l.volver, "VOLVER", 18, l.volver.contiene(mx, my), 0.20f, 0.23f, 0.31f);

    // ⭐ CAMBIAR EL NOMBRE DEL MUNDO, JUGANDO. PEDIDO: "que en cualquier
    // momento [...] el usuario pueda modificar el nombre de su mundo". En INFO
    // DEL MUNDO hay un boton; abre un cuadro donde se escribe el nombre nuevo.
    if (s != PAUSE_MENU_INFO_MUNDO) g_gameState->renombrandoEnPausa = false;
    if (s == PAUSE_MENU_INFO_MUNDO) {
        const CuadroDeNombre c = cuadroDeNombre(width, height, l);
        if (!g_gameState->renombrandoEnPausa) {
            botonDePausa(c.abrir, "CAMBIAR NOMBRE", 16, c.abrir.contiene(mx, my), 0.16f, 0.42f, 0.22f);
        } else {
            glDisable(GL_TEXTURE_2D);
            glColor4f(0.0f, 0.0f, 0.0f, 0.70f);
            rectUI(0.0f, 0.0f, (float)width, (float)height);
            glColor4f(0.09f, 0.10f, 0.14f, 0.98f);
            rectUI(c.caja.x, c.caja.y, c.caja.x + c.caja.w, c.caja.y + c.caja.h);
            glColor4f(0.45f, 0.75f, 1.0f, 1.0f);
            bordeUI(CeldaUI{ c.caja.x, c.caja.y, c.caja.w, c.caja.h });
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            textoCentrado("NOMBRE DEL MUNDO", width / 2.0f, c.caja.y + 16.0f, 20);
            glColor4f(0.03f, 0.03f, 0.05f, 1.0f);
            rectUI(c.campo.x, c.campo.y, c.campo.x + c.campo.w, c.campo.y + c.campo.h);
            glColor4f(0.55f, 0.60f, 0.70f, 1.0f);
            bordeUI(CeldaUI{ c.campo.x, c.campo.y, c.campo.w, c.campo.h });
            // Lo escrito, con el cursor que parpadea; la letra se encoge si no cabe.
            const std::string& t = g_gameState->editingWorldNewName;
            const size_t letras = Utf8::largo(t);
            const float letra = (std::min)(18.0f, (c.campo.w - 24.0f) / ((float)(letras + 1) * 0.7f));
            const float ty = c.campo.y + (c.campo.h - letra) / 2.0f;
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderTextoTal(t.c_str(), c.campo.x + 12.0f, ty, letra);
            if (std::fmod(glfwGetTime(), 1.0) < 0.55) {
                const float cx = c.campo.x + 12.0f + (float)letras * letra * 0.7f + 1.0f;
                rectUI(cx, ty - 1.0f, cx + 2.0f, ty + letra + 1.0f);
            }
            if (!g_gameState->avisoNombre.empty()) {
                glColor4f(1.0f, 0.45f, 0.40f, 1.0f);
                textoCentrado(g_gameState->avisoNombre, width / 2.0f, c.campo.y + c.campo.h + 8.0f, 12);
            } else {
                glColor4f(0.62f, 0.68f, 0.78f, 1.0f);
                textoCentrado("ENTER GUARDA   ESC CANCELA", width / 2.0f, c.campo.y + c.campo.h + 8.0f, 12);
            }
            botonDePausa(c.guardar, "GUARDAR", 16, c.guardar.contiene(mx, my), 0.16f, 0.42f, 0.22f);
            botonDePausa(c.cancelar, "CANCELAR", 16, c.cancelar.contiene(mx, my), 0.45f, 0.17f, 0.15f);
        }
    }
    glLineWidth(1.0f);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void clicPantallaDePausa(float x, float y, int width, int height) {
    const PauseMenuState s = g_gameState->pauseMenuState;
    const MenuPausa::Listado l =
        MenuPausa::listar(width, height, (int)filasDePantallaDePausa(s).size());
    if (s == PAUSE_MENU_INFO_MUNDO) {
        const CuadroDeNombre c = cuadroDeNombre(width, height, l);
        if (g_gameState->renombrandoEnPausa) {
            // Con el cuadro abierto, el clic es suyo.
            if (c.guardar.contiene(x, y))
                confirmarNombreEditado(g_gameState, indiceDelMundoAbierto(g_gameState));
            else if (c.cancelar.contiene(x, y))
                cancelarNombreEditado(g_gameState);
            return;
        }
        if (c.abrir.contiene(x, y)) {
            g_gameState->renombrandoEnPausa = true;
            g_gameState->avisoNombre.clear();
            g_gameState->editingWorldNewName = g_gameState->currentWorldTitle.empty()
                ? g_gameState->currentWorldName : g_gameState->currentWorldTitle;
            return;
        }
    }
    if (l.volver.contiene(x, y)) {
        g_gameState->pauseMenuState = PAUSE_MENU_MAIN;
        return;
    }
    if (s == PAUSE_MENU_ESTADISTICAS && l.paginas > 1) {
        if (l.anterior.contiene(x, y)) --g_paginaEstad;
        if (l.siguiente.contiene(x, y)) ++g_paginaEstad;
        g_paginaEstad = MenuPausa::paginaValida(g_paginaEstad, l.paginas);
    }
}

void clicMenuPausa(GLFWwindow* window, float x, float y, int width, int height) {
    GameState* st = g_gameState;
    const int boton = MenuPausa::botonEn(MenuPausa::disponer(width, height), x, y);
    switch (boton) {
        case MenuPausa::VOLVER:
            st->isPaused = false;
            st->cursorLocked = true;
            st->firstMouse = true;
            glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            break;

        case MenuPausa::OPCIONES:     st->pauseMenuState = PAUSE_MENU_GRAPHICS; g_seccionOpciones = -1; break;
        case MenuPausa::ESTADISTICAS: st->pauseMenuState = PAUSE_MENU_ESTADISTICAS; g_paginaEstad = 0; break;
        case MenuPausa::LOGROS:       st->pauseMenuState = PAUSE_MENU_LOGROS; break;
        case MenuPausa::BUGS:         st->pauseMenuState = PAUSE_MENU_BUGS; break;
        case MenuPausa::INFO_MUNDO:   st->pauseMenuState = PAUSE_MENU_INFO_MUNDO; break;
        case MenuPausa::CONTROLES:    st->pauseMenuState = PAUSE_MENU_CONTROLES; break;
        case MenuPausa::ACERCA:       st->pauseMenuState = PAUSE_MENU_ACERCA; break;

        case MenuPausa::GUARDAR:
            if (st->currentWorldName.empty()) { avisarEnPausa("NO HAY MUNDO ABIERTO"); break; }
            saveWorld(st);
            avisarEnPausa("PARTIDA GUARDADA");
            break;

        case MenuPausa::CARPETA_MUNDO:
            if (st->currentWorldName.empty()) { avisarEnPausa("NO HAY MUNDO ABIERTO"); break; }
            abrirCarpeta("saves/" + st->currentWorldName);
            break;

        case MenuPausa::CAPTURA:
            g_capturaPedida = true;      // se hace al acabar el frame, sin el menu
            break;

        case MenuPausa::VER_CAPTURAS:
            abrirCarpeta(carpetaDeCapturas());
            break;

        case MenuPausa::PANTALLA_COMPLETA:
            alternarPantallaCompleta(window);
            anotarOpcion(Opciones::PANTALLA_COMPLETA, g_isFullscreen ? 1 : 0);
            break;

        case MenuPausa::HUD:
            g_hudOculto = !g_hudOculto;
            break;

        case MenuPausa::MUSICA:
            // Es la misma que OPCIONES > SONIDO > MUSICA: se guarda con ellas.
            g_opciones.v[Opciones::MUSICA] = g_musica.activa ? 0 : 1;
            opcionCambiada(Opciones::MUSICA);
            break;

        case MenuPausa::SIGUIENTE_CANCION:
            if (g_musica.cuantas() == 0) { avisarEnPausa("NO HAY CANCIONES EN SOUNDS/MUSIC"); break; }
            g_musica.activa = true;      // pedir otra cancion es querer musica
            g_musica.siguiente();
            avisarEnPausa("SUENA OTRA CANCION");
            break;

        case MenuPausa::DEPURACION:
            g_playerDebug.toggleAll();
            break;

        case MenuPausa::RECARGAR_CHUNKS: {
            const int n = st->world.recargarMallas();
            avisarEnPausa("REMALLANDO " + std::to_string(n) + " CHUNKS. EL MUNDO NO SE TOCA");
            break;
        }

        case MenuPausa::SALIR_MENU:
            st->isSaving = true;
            st->savingTimer = 0.5f;
            st->returnToMenuAfterSave = true;
            break;

        case MenuPausa::SALIR_JUEGO:
            // Lo mismo que cerrar con la X: guardar y, al terminar, salir.
            st->isSaving = true;
            st->savingTimer = 0.45f;
            st->returnToMenuAfterSave = false;
            st->quitAfterSave = true;
            st->showSavingIndicator = true;
            st->savingIndicatorTimer = 1.0f;
            break;

        default: break;
    }
}

void mouseCallback(GLFWwindow* window, double xpos, double ypos) {
    if (!g_gameState) return;

    // Si el cursor no está bloqueado (estamos en menús), actualizar hover de botones
    if (!g_gameState->cursorLocked) {
        // ⭐ ARRASTRE DE LA BARRA DE DISTANCIA DE RENDER.
        //
        // Va antes del hover porque mientras se arrastra el raton puede salirse
        // de la barra (es normal: se mueve rapido) y el ajuste tiene que seguir
        // respondiendo. Es el comportamiento de cualquier slider: lo que manda
        // es donde EMPEZO el arrastre, no donde esta el cursor ahora.
        if (g_opcionArrastrada >= 0 &&
            g_gameState->pauseMenuState == PAUSE_MENU_GRAPHICS) {
            int w = 0, h = 0;
            glfwGetWindowSize(window, &w, &h);
            arrastrarOpcion((float)xpos, w, h);
            return;
        }

        updateButtonHover(g_gameState, (float)xpos, (float)ypos);
        return;
    }

    if (g_gameState->firstMouse) {
        g_gameState->lastMouseX = xpos;
        g_gameState->lastMouseY = ypos;
        g_gameState->firstMouse = false;
    }

    // ⭐ DURMIENDO NO SE MIRA ALREDEDOR.
    //
    // La camara esta haciendo su propio movimiento --acostarse-- y dejar que
    // el raton la gire encima rompe la ilusion: se veria al jugador tumbado
    // girando la cabeza como si nada.
    //
    // Se actualiza lastMouse ANTES de salir. Si no, el raton movido durante el
    // sueno se acumularia y al despertar la vista pegaria un latigazo con todo
    // el desplazamiento de golpe.
    if (g_gameState->durmiendo) {
        g_gameState->lastMouseX = xpos;
        g_gameState->lastMouseY = ypos;
        return;
    }

    // ⭐⭐⭐ CÁLCULO DE DELTA (SISTEMA FPS ESTÁNDAR) ⭐⭐⭐
    // Calcular desplazamiento relativo del mouse desde la última posición
    double xoffset = xpos - g_gameState->lastMouseX;
    double yoffset = g_gameState->lastMouseY - ypos;  // Invertido porque Y aumenta hacia abajo

    g_gameState->lastMouseX = xpos;
    g_gameState->lastMouseY = ypos;

    // ========================================================================
    // ACUMULAR EL DELTA EN EL INPUT MANAGER
    // ========================================================================
    // NO se rota la cámara aquí. Los eventos de ratón pueden llegar varias
    // veces por frame; si cada uno rotara directamente, el giro dependería
    // del número de eventos recibidos. El InputManager los acumula y el
    // CameraSystem los aplica UNA vez por frame.
    //
    // La sensibilidad y la inversión de Y las aplica el InputManager desde
    // MovementConfig, así que aquí se pasa el delta CRUDO.
    //
    // SIGNO DEL YAW: se niega xoffset.
    // La matriz de cámara del motor es glRotatef(-yaw, 0,1,0), lo que hace
    // que un yaw CRECIENTE gire la vista hacia la IZQUIERDA (se verificó
    // numéricamente: yaw=90 mira a -X). Para que mover el ratón a la derecha
    // gire a la derecha hace falta, por tanto, DECREMENTAR el yaw.
    //
    // El sistema aplica `yaw += delta` (CameraSystem::rotate), así que el
    // delta que se le entrega debe venir ya negado.
    if (g_playerController) {
        // yoffset ya viene invertido arriba (Y de pantalla crece hacia abajo),
        // así que representa "mirar arriba positivo".
        g_playerController->getInput().addMouseDelta(-(float)xoffset, (float)yoffset);
    }
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    if (!g_gameState) return;

    // ⭐ SOLTAR EL BOTON TERMINA EL ARRASTRE DE LA BARRA, SIEMPRE.
    //
    // Va lo PRIMERO y sin condiciones de pantalla a proposito: si el jugador
    // suelta el raton fuera de la barra, o cierra el menu a media pasada, el
    // flag tiene que bajar igual. Un flag de arrastre que se queda puesto hace
    // que la barra siga siguiendo al raton despues de soltarlo, que es el fallo
    // clasico de los sliders hechos a mano.
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_RELEASE) {
        g_gameState->arrastrandoBarraRender = false;
        g_opcionArrastrada = -1;
    }

    // El mini sonido de los botones: antes de que el clic cambie de pantalla.
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) sonarClicDeBoton();

    // Manejar clics en menús
    if (g_gameState->screenState == SCREEN_MAIN_MENU ||
        g_gameState->screenState == SCREEN_WORLD_SELECT ||
        g_gameState->screenState == SCREEN_WORLD_CREATE) {  // ⭐ AGREGADO
        if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS) {
            double xpos, ypos;
            glfwGetCursorPos(window, &xpos, &ypos);

            int width, height;
            glfwGetWindowSize(window, &width, &height);

            if (g_gameState->screenState == SCREEN_MAIN_MENU) {
                // Sin cuenta abierta, el clic es del formulario de la cuenta.
                if (cuentaPideEntrada()) { cuentaClic((float)xpos, (float)ypos, width, height); return; }
                // La insignia de abajo a la derecha: cambiar la foto.
                if (g_subMenuPrincipal == 0 && cuentaClicInsignia((float)xpos, (float)ypos, width, height)) return;
                // Dentro de Opciones o Avatar, el clic es suyo.
                if (g_subMenuPrincipal == 1) { clicOpciones((float)xpos, (float)ypos, width, height); return; }
                if (g_subMenuPrincipal == 2) return;   // renderAvatar lee el raton
                handleMainMenuClick(g_gameState, (float)xpos, (float)ypos, width, height);
                return;
            } else if (g_gameState->screenState == SCREEN_WORLD_SELECT) {
                float currentTime = (float)glfwGetTime();
                handleWorldSelectClick(g_gameState, (float)xpos, (float)ypos, width, height, currentTime);
                return;
            } else if (g_gameState->screenState == SCREEN_WORLD_CREATE) {  // ⭐ NUEVO handler
                float currentTime = (float)glfwGetTime();
                handleWorldCreateClick(g_gameState, (float)xpos, (float)ypos, width, height, currentTime);
                return;
            }
        }
    }

    // ⭐⭐⭐ MANEJAR CLICKS EN EL INVENTARIO Y CRAFTEO (ESTILO MINECRAFT) ⭐⭐⭐
    if (g_gameState->inventoryOpen && action == GLFW_PRESS) {
        double xpos, ypos;
        int width, height;
        // En la pantalla de DISENO, como se dibujo (InventarioLayout::escalaPantalla).
        const float escClic = escalaInventarioDe(window, width, height);
        glfwGetCursorPos(window, &xpos, &ypos);
        xpos /= escClic; ypos /= escClic;

        // Configuración del inventario: la misma del render y del tooltip
        // (ui/InventarioLayout.h). Antes era una copia a mano con un
        // "debe coincidir con el renderizado".
        using namespace InventarioLayout;
        const float START_X = startX((float)width);

        // En creativo, el catalogo va primero: coger de el, cambiar de
        // seccion, activar el buscador.
        if (g_gameState->currentGameMode == 1 && !g_refineria.abierta) {
            const bool mayus = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                               glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
            if (clicCatalogo((float)xpos, (float)ypos, width, mayus)) return;
        }
        // El libro de recetas: su boton y su panel (con la rejilla de crafteo).
        if (!g_refineria.abierta && !g_hornoUI.abierto &&
            clicLibro((float)xpos, (float)ypos, width, height, button == GLFW_MOUSE_BUTTON_LEFT)) return;

        // Lambda para intercambiar slots (tipo Minecraft)
        auto swapSlots = [](InventorySlot& slot1, InventorySlot& slot2) {
            InventorySlot temp = slot1;
            slot1 = slot2;
            slot2 = temp;
            // Tras el intercambio, cualquiera de los dos puede haberse
            // quedado con un tipo puesto y cero unidades. Eso hace que un
            // hueco vacio siga contando como bloque en el resto del juego,
            // asi que aqui se deja limpio.
            slot1.normalizar();
            slot2.normalizar();
        };

        // Lambda para mover items entre slots
        auto handleSlotClick = [&](InventorySlot& clickedSlot, bool isLeftClick) {
            if (isLeftClick) {
                // CLICK IZQUIERDO: Tomar/Colocar todo el stack
                if (g_gameState->heldSlot.isEmpty()) {
                    // Si no tenemos nada en la mano, tomar el slot completo
                    if (!clickedSlot.isEmpty()) {
                        swapSlots(g_gameState->heldSlot, clickedSlot);
                    }
                } else {
                    // Si tenemos algo en la mano
                    if (clickedSlot.isEmpty()) {
                        // Slot vacío: colocar todo
                        swapSlots(g_gameState->heldSlot, clickedSlot);
                    } else if (clickedSlot.blockType == g_gameState->heldSlot.blockType) {
                        // Mismo tipo: intentar combinar
                        int spaceAvailable = MAX_STACK_SIZE - clickedSlot.count;
                        int toTransfer = (spaceAvailable < g_gameState->heldSlot.count) ? spaceAvailable : g_gameState->heldSlot.count;

                        clickedSlot.count += toTransfer;
                        g_gameState->heldSlot.count -= toTransfer;

                        if (g_gameState->heldSlot.count <= 0) {
                            g_gameState->heldSlot.blockType = BLOCK_AIR;
                            g_gameState->heldSlot.count = 0;
                        }
                    } else {
                        // Diferente tipo: intercambiar
                        swapSlots(g_gameState->heldSlot, clickedSlot);
                    }
                }
            } else {
                // CLICK DERECHO: Colocar/Tomar la mitad
                if (g_gameState->heldSlot.isEmpty()) {
                    // Si no tenemos nada, tomar la mitad del slot
                    if (!clickedSlot.isEmpty()) {
                        int half = (clickedSlot.count + 1) / 2;  // Redondear hacia arriba

                        g_gameState->heldSlot.blockType = clickedSlot.blockType;
                        g_gameState->heldSlot.count = half;
                        clickedSlot.count -= half;

                        if (clickedSlot.count <= 0) {
                            clickedSlot.blockType = BLOCK_AIR;
                            clickedSlot.count = 0;
                        }
                    }
                } else {
                    // Si tenemos algo, colocar 1 item
                    if (clickedSlot.isEmpty()) {
                        // Slot vacío: colocar 1
                        clickedSlot.blockType = g_gameState->heldSlot.blockType;
                        clickedSlot.count = 1;
                        g_gameState->heldSlot.count--;

                        if (g_gameState->heldSlot.count <= 0) {
                            g_gameState->heldSlot.blockType = BLOCK_AIR;
                            g_gameState->heldSlot.count = 0;
                        }
                    } else if (clickedSlot.blockType == g_gameState->heldSlot.blockType && clickedSlot.count < MAX_STACK_SIZE) {
                        // Mismo tipo y hay espacio: agregar 1
                        clickedSlot.count++;
                        g_gameState->heldSlot.count--;

                        if (g_gameState->heldSlot.count <= 0) {
                            g_gameState->heldSlot.blockType = BLOCK_AIR;
                            g_gameState->heldSlot.count = 0;
                        }
                    }
                }
            }
        };

        bool clickHandled = false;

        // ⭐ EL CLIC TIENE QUE MIRAR LA MISMA VENTANA QUE EL DIBUJADO
        //
        // El inventario se dibuja desde la fila del scroll, pero esta prueba
        // empezaba SIEMPRE en el slot 0. Con el inventario bajado, el jugador
        // veia la fila 5 y clicaba sobre la casilla de la fila 0: los items
        // se movian a un sitio distinto del que se estaba tocando.
        //
        // Ahora recorre exactamente la misma ventana de cinco filas que pinta
        // el render, y usa at() para no salirse si el inventario es corto.
        const int filaPrimera = g_gameState->inventory.scroll;
        const int slotPrimero = filaPrimera * COLS;
        const int slotUltimo  = slotPrimero + ROWS * COLS;

        for (int slot = slotPrimero; slot < slotUltimo; slot++) {
            if (slot >= g_gameState->inventory.total()) break;

            int row = slot / COLS - filaPrimera;
            int col = slot % COLS;

            float x = START_X + col * (SLOT_SIZE + SPACING);
            float y = START_Y + row * (SLOT_SIZE + SPACING);

            if (xpos >= x && xpos <= x + SLOT_SIZE && ypos >= y && ypos <= y + SLOT_SIZE) {
                handleSlotClick(g_gameState->inventory.at(slot), button == GLFW_MOUSE_BUTTON_LEFT);
                clickHandled = true;
                break;
            }
        }

        if (clickHandled) return;

        // Con la mesa de refineria abierta no hay rejilla de crafteo: en su
        // sitio estan las tres casillas y el panel de la mesa.
        if (g_refineria.abierta) {
            clicRefineria((float)xpos, (float)ypos, width, height, button == GLFW_MOUSE_BUTTON_LEFT);
            return;
        }
        // Con el horno abierto, igual: en su sitio estan sus seis casillas.
        if (g_hornoUI.abierto) {
            clicHorno((float)xpos, (float)ypos, width, button == GLFW_MOUSE_BUTTON_LEFT);
            return;
        }

        // Configuración del grid de crafteo (compartida, ver arriba)
        const float CRAFT_START_X = craftStartX((float)width);

        // Verificar clicks en slots del crafting grid
        for (int i = 0; i < 9; i++) {
            int row = i / 3;
            int col = i % 3;

            float x = CRAFT_START_X + col * (CRAFT_SLOT_SIZE + CRAFT_SPACING);
            float y = CRAFT_START_Y + row * (CRAFT_SLOT_SIZE + CRAFT_SPACING);

            if (xpos >= x && xpos <= x + CRAFT_SLOT_SIZE && ypos >= y && ypos <= y + CRAFT_SLOT_SIZE) {
                handleSlotClick(g_gameState->craftingGrid.slots[i], button == GLFW_MOUSE_BUTTON_LEFT);

                // Actualizar resultado del crafteo
                g_gameState->updateCraftingResult();
                clickHandled = true;
                break;
            }
        }

        if (clickHandled) return;

        // Verificar click en slot de resultado (solo botón izquierdo)
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            float resultX = resultadoX((float)width);
            float resultY = RESULTADO_Y;

            if (xpos >= resultX && xpos <= resultX + CRAFT_SLOT_SIZE &&
                ypos >= resultY && ypos <= resultY + CRAFT_SLOT_SIZE) {

                // ⭐ NUEVO: Detectar SHIFT+CLICK para crafteo rápido (tipo Minecraft)
                bool shiftPressed = (glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                                    glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS);

                if (!g_gameState->craftingResult.isEmpty()) {
                    if (shiftPressed) {
                        // ⭐⭐⭐ SHIFT+CLICK: Craftear TODO lo del grid y mandar al inventario ⭐⭐⭐
                        int totalCrafted = 0;

                        // Craftear hasta que no se pueda más (solo con items del grid, SIN auto-refill)
                        while (!g_gameState->craftingResult.isEmpty()) {
                            BlockType resultType = g_gameState->craftingResult.blockType;
                            int resultCount = g_gameState->craftingResult.count;

                            // Intentar agregar al inventario
                            if (g_gameState->inventory.addItem(resultType, resultCount)) {
                                g_estad.sumar(Estadisticas::ITEMS_FABRICADOS, resultCount);
                                if (esHerramientaGastable(resultType))
                                    g_estad.sumar(Estadisticas::HERRAMIENTAS_HECHAS, resultCount);
                            } else {
                                // Inventario lleno
                                std::cout << "Inventario lleno! Crafteados: " << totalCrafted << " items" << std::endl;
                                break;
                            }

                            // Ejecutar crafteo (consume materiales del grid)
                            if (!g_gameState->executeCrafting()) {
                                break;
                            }

                            totalCrafted += resultCount;

                            // Actualizar resultado para la siguiente iteración
                            // (solo continuará si quedan suficientes items en el grid)
                            g_gameState->updateCraftingResult();
                        }

                        if (totalCrafted > 0) {
                            std::cout << "Crafteo rapido! Total: " << totalCrafted << " items" << std::endl;
                        }
                    } else if (g_gameState->heldSlot.isEmpty()) {
                        // ⭐ CLICK NORMAL: Tomar resultado en la mano
                        BlockType resultType = g_gameState->craftingResult.blockType;
                        int resultCount = g_gameState->craftingResult.count;

                        // Ejecutar crafteo (consume items del grid)
                        if (g_gameState->executeCrafting()) {
                            // Poner el resultado en la mano
                            g_gameState->heldSlot.blockType = resultType;
                            g_gameState->heldSlot.count = resultCount;

                            std::cout << "Crafteo exitoso! +" << resultCount << "x " << resultType << std::endl;
                        }
                    }
                }
                return;
            }
        }
    }

    // Si estamos jugando (no pausado ni inventario)
    if (!g_gameState->isPaused && !g_gameState->inventoryOpen) {
        if (button == GLFW_MOUSE_BUTTON_LEFT) {
            // Mantener click izquierdo = minar (sistema Minecraft)
            if (action == GLFW_PRESS) {
                g_gameState->mouseLeftPressed = true;
            } else if (action == GLFW_RELEASE) {
                g_gameState->mouseLeftPressed = false;
            }
        } else if (button == GLFW_MOUSE_BUTTON_RIGHT) {
            // Mantener click derecho = colocar en continuo, igual que el
            // izquierdo mina en continuo. Ver updatePlacing.
            if (action == GLFW_PRESS) {
                g_gameState->mouseRightPressed = true;

                // ⭐ EL PRIMER BLOQUE VA EN EL ACTO.
                //
                // Es lo que mantiene el clic suelto igual de inmediato que
                // antes: si se dejara al bucle, colocar un solo bloque tendria
                // hasta un frame de retraso y se sentiria pastoso.
                //
                // placeBlock arma su propio cooldown, asi que el segundo
                // bloque ya respeta el ritmo sin que haya que tocarlo aqui.
                placeBlock(g_gameState);
            } else if (action == GLFW_RELEASE) {
                g_gameState->mouseRightPressed = false;

                // Al soltar se rearma, para que el siguiente clic suelto sea
                // otra vez inmediato en vez de heredar la espera del anterior.
                g_gameState->placeCooldown = 0.0f;
            }
        }
        return;
    }

    // Si estamos en el menú de pausa
    if (!g_gameState->isPaused) return;
    if (button != GLFW_MOUSE_BUTTON_LEFT || action != GLFW_PRESS) return;

    double xpos, ypos;
    glfwGetCursorPos(window, &xpos, &ypos);

    int width, height;
    glfwGetWindowSize(window, &width, &height);

    float centerX = width / 2.0f;
    float buttonWidth = 300.0f;
    float buttonHeight = 50.0f;
    float buttonSpacing = 60.0f;

    if (g_gameState->pauseMenuState == PAUSE_MENU_MAIN) {
        // Los 20 botones (ver ui/MenuPausa.h y clicMenuPausa).
        clicMenuPausa(window, (float)xpos, (float)ypos, width, height);
        return;

    } else if (g_gameState->pauseMenuState == PAUSE_MENU_GRAPHICS) {
        clicOpciones((float)xpos, (float)ypos, width, height);
        return;

    } else if (g_gameState->pauseMenuState == PAUSE_MENU_SENSITIVITY) {
        // AVATAR: los clics, arrastres y la rueda los lee renderAvatar.
        return;

    } else {
        // Estadisticas, logros, bugs, info, controles y acerca de.
        clicPantallaDePausa((float)xpos, (float)ypos, width, height);
        return;
    }
}
