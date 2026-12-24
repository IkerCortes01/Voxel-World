// ============================================================================
// ⭐ ESTADO DEL JUEGO -- RECETAS, ITEMS SUELTOS Y FAUNA (GameState)
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// ⭐ MIEMBROS GRANDES DE CraftingSystem, FUERA DE LA CLASE
// ============================================================================


    void CraftingSystem::initializeRecipes() {
        recipes.clear();

        // ========================================================================
        // RECETAS BÁSICAS
        // ========================================================================

        // ========================================================================
        // HILO DE IXTLE
        // ========================================================================
        // Tres pedazos de piedra y una hoja de ixtle dan CUATRO hilos.
        //
        // Es como se saca la fibra de verdad: la hoja de lechuguilla se
        // machaca contra una piedra para deshacer la pulpa y dejar solo las
        // hebras. De ahi que hagan falta las dos cosas.
        //
        // Va SIN FORMA a proposito: asi vale en cualquier rincon de la
        // rejilla y no hay que acertar la esquina exacta.
        {
            // Una receta por cada tamaño de hoja: las cuatro dan lo
            // mismo. Asi da igual de que mata venga la hoja.
            const BlockType HOJAS[] = {
                BLOCK_IXTLE_HOJA, BLOCK_IXTLE_PEQUENA,
                BLOCK_IXTLE_GRANDE, BLOCK_IXTLE_ENORME
            };
            for (BlockType h : HOJAS) {
                CraftingRecipe recipe(BLOCK_HILO_IXTLE, 4, true);
                recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;
                recipe.pattern[1] = BLOCK_PEDAZO_PIEDRA;
                recipe.pattern[2] = BLOCK_PEDAZO_PIEDRA;
                recipe.pattern[3] = h;
                recipes.push_back(recipe);
            }
        }

        // ========================================================================
        // TECHO DE HOJAS
        // ========================================================================
        // Dos hojas y dos palos, en diagonal:
        //
        //     [hojas] [palo ]
        //     [palo ] [hojas]
        //
        // Es como se arma una enramada de verdad: las ramas hacen la retícula
        // y el follaje se teje encima para dar sombra. De ahí que hagan falta
        // las dos cosas y en la misma cantidad.
        //
        // Da OCHO: es material de construcción, no una herramienta. Con dos
        // hojas y dos palos se cubre un buen trozo de techo, que es lo que
        // hace que valga la pena frente a poner bloques enteros.
        //
        // Va SIN FORMA (shapeless) por dos razones:
        //
        //   1. Vale CUALQUIER especie de hoja. Un techo se arma con lo que
        //      haya a mano, no con una sola clase de árbol. Una receta por
        //      especie sería cuatro recetas idénticas.
        //   2. Así no hay que acertar la esquina exacta de la rejilla: las
        //      cuatro piezas en cualquier hueco dan lo mismo.
        {
            const BlockType HOJAS[] = {
                BLOCK_LEAVES,         // pino
                BLOCK_LEAVES_ENCINO,
                BLOCK_LEAVES_OYAMEL,
                BLOCK_LEAVES_OCOTE,
                // ⭐ 2026-12-20: Y LA HOJA, item. Es lo unico que suelta la copa
                // desde que las hojas no son bloques (FollajeArbol.h): sin ella
                // el techo de hojas no se podia fabricar en supervivencia. Las
                // de arriba se quedan para los inventarios que aun las tengan.
                BLOCK_HOJA_ARBOL
            };
            for (BlockType h : HOJAS) {
                CraftingRecipe recipe(BLOCK_TECHO_HOJAS, 8, true);
                recipe.pattern[0] = h;
                recipe.pattern[1] = BLOCK_STICK;
                recipe.pattern[2] = BLOCK_STICK;
                recipe.pattern[3] = h;
                recipes.push_back(recipe);
            }
        }

        // ========================================================================
        // HACHA DE PIEDRA
        // ========================================================================
        // Un pedazo de piedra y un hilo de ixtle arriba, y un palo debajo:
        //
        //     [piedra] [hilo ] [     ]
        //     [      ] [palo ] [     ]
        //     [      ] [     ] [     ]
        //
        // Es como se ata un hacha de verdad: la piedra es la cabeza, el hilo
        // la amarra al mango y el palo es el mango. Va CON FORMA porque la
        // posicion importa -- la cabeza tiene que ir sobre el mango.
        //
        // Da UNA sola: es una herramienta, no material.
        {
            CraftingRecipe recipe(BLOCK_HACHA_PIEDRA, 1, false);
            recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;   // arriba izquierda
            recipe.pattern[1] = BLOCK_HILO_IXTLE;      // arriba centro
            recipe.pattern[4] = BLOCK_STICK;           // centro: el mango
            recipes.push_back(recipe);
        }

        // ⭐ MARTILLO DE PIEDRA: la cabeza atada al mango, en vertical.
        //
        //     .  P  .      P = pedazo de piedra (la cabeza)
        //     .  H  .      H = hilo de ixtle (la atadura)
        //     .  M  .      M = palo (el mango)
        //
        // No sirve para picar: es la herramienta de TALLER. Con ella en la
        // rejilla, un pedernal se convierte en pedernal afilado.
        {
            CraftingRecipe recipe(BLOCK_MARTILLO_PIEDRA, 1, false);
            recipe.pattern[1] = BLOCK_PEDAZO_PIEDRA;   // arriba centro
            recipe.pattern[4] = BLOCK_HILO_IXTLE;      // centro
            recipe.pattern[7] = BLOCK_STICK;           // abajo centro
            recipes.push_back(recipe);
        }

        // ⭐ MARTILLO DE PEDERNAL: la misma pieza, con la cabeza de pedernal.
        //
        //     .  F  .      F = pedernal afilado (la cabeza)
        //     .  H  .      H = hilo de ixtle (la atadura)
        //     .  M  .      M = palo (el mango)
        //
        // Aguanta 250 golpes de taller en vez de 150. Sirve para lo mismo
        // que el de piedra, incluido afilar mas pedernal: la herramienta
        // buena no puede hacer menos que la mala.
        {
            CraftingRecipe recipe(BLOCK_MARTILLO_PEDERNAL, 1, false);
            recipe.pattern[1] = BLOCK_PEDERNAL_AFILADO;  // arriba centro
            recipe.pattern[4] = BLOCK_HILO_IXTLE;        // centro
            recipe.pattern[7] = BLOCK_STICK;             // abajo centro
            recipes.push_back(recipe);
        }

        // ⭐ PICO DE PIEDRA: dos puntas de piedra y un mango largo.
        //
        //     P  H  P      P = pedazo de piedra (las dos puntas)
        //     .  M  .      H = hilo de ixtle (la atadura del centro)
        //     .  M  .      M = palo (mango de dos piezas)
        //
        // Aguanta 340 bloques de roca, mas que el hacha: es la herramienta
        // que abre la mineria.
        {
            CraftingRecipe recipe(BLOCK_PICO_PIEDRA, 1, false);
            recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;   // arriba izquierda
            recipe.pattern[1] = BLOCK_HILO_IXTLE;      // arriba centro
            recipe.pattern[2] = BLOCK_PEDAZO_PIEDRA;   // arriba derecha
            recipe.pattern[4] = BLOCK_STICK;           // centro: mango
            recipe.pattern[7] = BLOCK_STICK;           // abajo centro: mango
            recipes.push_back(recipe);
        }

        // ⭐ MESA DE REFINERIA.
        //
        //     H  P  K      H = hacha      P = pedernal      K = pico
        //     T  M  T      T = tablones   M = martillo
        //     S  S  S      S = pedazo de piedra
        //
        // Vale cualquier hacha, pico y martillo (de piedra o de pedernal) y
        // cualquier tablon, los dos del mismo tipo. Las herramientas no se
        // consumen: se gastan un uso, como en las demas recetas.
        {
            const BlockType HACHAS[] = { BLOCK_HACHA_PIEDRA, BLOCK_HACHA_PEDERNAL, BLOCK_HACHA_COBRE };
            const BlockType PICOS[] = { BLOCK_PICO_PIEDRA, BLOCK_PICO_PEDERNAL, BLOCK_PICO_COBRE, BLOCK_PICO_HIERRO };
            const BlockType MARTILLOS[] = { BLOCK_MARTILLO_PIEDRA, BLOCK_MARTILLO_PEDERNAL, BLOCK_MARTILLO_COBRE };
            // ⭐ PEDIDO: "que las maderas y arboles nuevos den lo mismo que
            // [los] demas [...] sea posible ponerlo en la mesa de refineria".
            // Faltaban seis: el pino de las alturas y las cinco maderas nuevas
            // (mezquite, dalbergia, campeche, parkinsonia y guayacan). Con sus
            // tablones no se podia fabricar la mesa.
            const BlockType TABLONES[] = { BLOCK_PLANKS, BLOCK_PLANKS_ENCINO, BLOCK_PLANKS_OYAMEL,
                                           BLOCK_PLANKS_OCOTE, BLOCK_PLANKS_PATULA,
                                           BLOCK_PLANKS_PINONERO, BLOCK_PLANKS_ALTURAS, BLOCK_PLANKS_PSEUDOSTROBUS,
                                           BLOCK_PLANKS_MEZQUITE, BLOCK_PLANKS_DALBERGIA, BLOCK_PLANKS_CAMPECHE,
                                           BLOCK_PLANKS_PARKINSONIA, BLOCK_PLANKS_GUAYACAN };
            for (BlockType h : HACHAS) for (BlockType k : PICOS)
                for (BlockType m : MARTILLOS) for (BlockType t : TABLONES) {
                    CraftingRecipe recipe(BLOCK_MESA_REFINERIA, 1, false);
                    recipe.pattern[0] = h;
                    recipe.pattern[1] = BLOCK_PEDAZO_PEDERNAL;
                    recipe.pattern[2] = k;
                    recipe.pattern[3] = t;
                    recipe.pattern[4] = m;
                    recipe.pattern[5] = t;
                    recipe.pattern[6] = BLOCK_PEDAZO_PIEDRA;
                    recipe.pattern[7] = BLOCK_PEDAZO_PIEDRA;
                    recipe.pattern[8] = BLOCK_PEDAZO_PIEDRA;
                    recipes.push_back(recipe);
                }
            // ⭐ EL HORNO DE BARRO. PEDIDO: "que este sea el crafteo del horno
            // [siete ladrillos alrededor, una piedra en el centro y un tablon
            // abajo en medio] y que se pueda con todos los tipos de tablones".
            //
            //     L  L  L      L = ladrillo de barro (el barro secado al sol)
            //     L  S  L      S = pedazo de piedra
            //     L  T  L      T = tablones, de la madera que sea
            const BlockType TABLONES_HORNO[] = { BLOCK_PLANKS, BLOCK_PLANKS_ENCINO, BLOCK_PLANKS_OYAMEL,
                                                 BLOCK_PLANKS_OCOTE, BLOCK_PLANKS_PATULA, BLOCK_PLANKS_PINONERO,
                                                 BLOCK_PLANKS_ALTURAS, BLOCK_PLANKS_PSEUDOSTROBUS,
                                                 BLOCK_PLANKS_MEZQUITE, BLOCK_PLANKS_DALBERGIA,
                                                 BLOCK_PLANKS_CAMPECHE, BLOCK_PLANKS_PARKINSONIA,
                                                 BLOCK_PLANKS_GUAYACAN };
            for (BlockType t : TABLONES_HORNO) {
                CraftingRecipe recipe(BLOCK_HORNO, 1, false);
                for (int i = 0; i < 9; ++i) recipe.pattern[i] = BLOCK_LADRILLO_BARRO;
                recipe.pattern[4] = BLOCK_PEDAZO_PIEDRA;
                recipe.pattern[7] = t;
                recipes.push_back(recipe);
            }
        }

        // ⭐ PICO DE PEDERNAL: el mismo montaje, mejores puntas.
        //
        //     F  H  F      F = pedernal afilado (las dos puntas)
        //     .  M  .      H = hilo de ixtle (la atadura del centro)
        //     .  M  .      M = palo (mango de dos piezas)
        //
        // Misma forma que el de piedra a proposito: es la MISMA herramienta,
        // solo que con el filo mejor. Rompe la roca al mismo ritmo (1,5 s)
        // pero aguanta 540 bloques en vez de 340, porque el pedernal tarda
        // mucho mas en mellarse que la piedra comun.
        {
            CraftingRecipe recipe(BLOCK_PICO_PEDERNAL, 1, false);
            recipe.pattern[0] = BLOCK_PEDERNAL_AFILADO;  // arriba izquierda
            recipe.pattern[1] = BLOCK_HILO_IXTLE;        // arriba centro
            recipe.pattern[2] = BLOCK_PEDERNAL_AFILADO;  // arriba derecha
            recipe.pattern[4] = BLOCK_STICK;             // centro: mango
            recipe.pattern[7] = BLOCK_STICK;             // abajo centro: mango
            recipes.push_back(recipe);
        }

        // ⭐ PEDERNAL AFILADO: se golpea el pedernal con el martillo.
        //
        // Sin forma (shapeless): basta con poner el martillo y el pedernal en
        // la rejilla, da igual dónde. Es un gesto, no un montaje.
        //
        // OJO: esta receta consume el pedernal pero NO el martillo -- al
        // martillo se le quita UN USO. Eso lo resuelve executeCrafting, que
        // reconoce las herramientas y las gasta en vez de tragárselas.
        {
            CraftingRecipe recipe(BLOCK_PEDERNAL_AFILADO, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_PIEDRA;
            recipe.pattern[1] = BLOCK_PEDAZO_PEDERNAL;
            recipes.push_back(recipe);
        }

        // Y lo mismo con el martillo de PEDERNAL. Hace falta una receta
        // aparte porque las recetas comparan el tipo exacto de bloque, y sin
        // esto la herramienta MEJOR no serviria para el trabajo de la peor,
        // que es justo al reves de lo que uno espera.
        {
            CraftingRecipe recipe(BLOCK_PEDERNAL_AFILADO, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_PEDERNAL;
            recipe.pattern[1] = BLOCK_PEDAZO_PEDERNAL;
            recipes.push_back(recipe);
        }

        // ⭐ OBSIDIANA AFILADA: OBSIDIANA + MARTILLO. PEDIDO: "que con el
        // martillo hagas su version afilada". El mismo gesto que con el
        // pedernal, con cualquiera de los dos martillos; se gasta la
        // obsidiana y al martillo se le quita un uso.
        {
            CraftingRecipe recipe(BLOCK_OBSIDIANA_AFILADA, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_PIEDRA;
            recipe.pattern[1] = BLOCK_PEDAZO_OBSIDIANA;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_OBSIDIANA_AFILADA, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_PEDERNAL;
            recipe.pattern[1] = BLOCK_PEDAZO_OBSIDIANA;
            recipes.push_back(recipe);
        }

        // ====================================================================
        // ⭐ PALAS, LANZAS Y LA DAGA DE OBSIDIANA
        // ====================================================================
        // PEDIDO: "anade la pala de piedra, lanza de piedra, daga de obsidiana,
        // lanza de pedernal, pala de pedernal", con las recetas de las
        // capturas. Las tres llevan lo mismo -- la cabeza, hilo de ixtle y un
        // palo --; lo que las distingue es COMO se colocan:
        //
        //   PALA    en columna, a la izquierda     cabeza / hilo / palo
        //   LANZA   en diagonal                    cabeza \ hilo \ palo
        //   DAGA    en fila, arriba                cabeza - hilo - palo
        {
            CraftingRecipe recipe(BLOCK_PALA_PIEDRA, 1, false);
            recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;     // arriba izquierda
            recipe.pattern[3] = BLOCK_HILO_IXTLE;        // centro izquierda
            recipe.pattern[6] = BLOCK_STICK;             // abajo izquierda
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_PALA_PEDERNAL, 1, false);
            recipe.pattern[0] = BLOCK_PEDERNAL_AFILADO;
            recipe.pattern[3] = BLOCK_HILO_IXTLE;
            recipe.pattern[6] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_LANZA_PIEDRA, 1, false);
            recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;     // arriba izquierda
            recipe.pattern[4] = BLOCK_HILO_IXTLE;        // centro
            recipe.pattern[8] = BLOCK_STICK;             // abajo derecha
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_LANZA_PEDERNAL, 1, false);
            recipe.pattern[0] = BLOCK_PEDERNAL_AFILADO;
            recipe.pattern[4] = BLOCK_HILO_IXTLE;
            recipe.pattern[8] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_DAGA_OBSIDIANA, 1, false);
            recipe.pattern[0] = BLOCK_OBSIDIANA_AFILADA; // arriba izquierda
            recipe.pattern[1] = BLOCK_HILO_IXTLE;        // arriba centro
            recipe.pattern[2] = BLOCK_STICK;             // arriba derecha
            recipes.push_back(recipe);
        }

        // ========================================================================
        // MACHACAR PIEDRA LABRADA: 1 BLOQUE -> 5 PEDAZOS
        // ========================================================================
        // El martillo desmenuza el adoquin y lo devuelve a lo que era antes
        // de labrarse: un monton de cascotes.
        //
        // POR QUE CINCO. Un bloque entero son 16x16x16 px de roca y un pedazo
        // es un puñado: cinco es "un bloque da para un buen rato" sin llegar
        // a que machacar salga mas a cuenta que recoger del suelo, que es la
        // via que debe seguir siendo la natural. Tambien deja la cuenta
        // redonda al reves: las recetas que piden 3 pedazos (el hilo de
        // ixtle) salen a bloque y medio.
        //
        // EL MARTILLO NO SE GASTA, SE DESGASTA. Igual que al afilar pedernal:
        // `executeCrafting` reconoce las herramientas y les quita UN USO en
        // vez de tragarselas. Lo que se consume es la piedra labrada.
        //
        // SIN FORMA, como las demas recetas de martillo: es un gesto --
        // golpear algo-- no un montaje con posiciones.
        //
        // Los DOS martillos valen, y hace falta una receta por cada uno
        // porque el emparejado compara el tipo exacto de bloque. Sin la
        // segunda, el martillo MEJOR no serviria para el trabajo del peor,
        // que es justo al reves de lo que uno espera.
        for (BlockType martillo : { BLOCK_MARTILLO_PIEDRA,
                                    BLOCK_MARTILLO_PEDERNAL, BLOCK_MARTILLO_COBRE }) {
            CraftingRecipe recipe(BLOCK_PEDAZO_PIEDRA, 5, true);
            recipe.pattern[0] = martillo;
            recipe.pattern[1] = BLOCK_COBBLESTONE;
            recipes.push_back(recipe);
        }

        // ========================================================================
        // JUNTAR CASCOTES: 4 PEDAZOS -> 1 PIEDRA LABRADA
        // ========================================================================
        // La INVERSA de machacar, que esta justo arriba. Cuatro cascotes
        // encajados dan de nuevo un adoquin.
        //
        // ⚠️ EL CAMBIO NO ES REVERSIBLE, Y ES A PROPOSITO:
        //
        //     1 piedra labrada  --martillo-->  5 pedazos
        //     4 pedazos         --juntar--->   1 piedra labrada
        //
        // Machacar da 5 y rehacer cuesta 4, asi que el ciclo completo GANA un
        // pedazo por vuelta. Eso NO es un bucle de dinero infinito: cada
        // machacado gasta un uso del martillo (uno de sus 150), asi que el
        // "beneficio" esta topado por la durabilidad de la herramienta y
        // acaba costando otro martillo. Lo que se consigue es que desmenuzar
        // y rehacer no sea una perdida neta, que es lo que haria que nadie
        // usara ninguna de las dos recetas.
        //
        // SIN FORMA, aunque en la imagen de referencia los cuatro vayan en
        // cuadrado. Una receta CON forma exige coincidencia exacta de
        // casilla (ver matchesRecipe: no hay desplazamiento del patron), asi
        // que el cuadrado solo valdria en la esquina superior izquierda y en
        // ningun otro sitio de la rejilla -- un acertijo gratuito. Shapeless
        // acepta el cuadrado de la imagen y cualquier otra colocacion de los
        // cuatro.
        //
        // No choca con ninguna receta existente: la del hilo de ixtle usa
        // TRES pedazos mas una hoja de maguey, asi que el recuento de slots
        // por tipo nunca coincide con este.
        {
            CraftingRecipe recipe(BLOCK_COBBLESTONE, 1, true);
            recipe.pattern[0] = BLOCK_PEDAZO_PIEDRA;
            recipe.pattern[1] = BLOCK_PEDAZO_PIEDRA;
            recipe.pattern[2] = BLOCK_PEDAZO_PIEDRA;
            recipe.pattern[3] = BLOCK_PEDAZO_PIEDRA;
            recipes.push_back(recipe);
        }

        // ⭐ HACHA DE PEDERNAL AFILADO
        //
        //     .  H  F      H = hilo de ixtle (la atadura)
        //     .  M  F      F = pedernal afilado (el filo, DOS piezas)
        //     .  M  .      M = palo (el mango, DOS palos)
        //
        // PEDIDO (2026-12-15, con captura): "has que el hacha sea ahora asi". La
        // cabeza es una hoja larga de dos pedernales a un lado de un mango de dos
        // palos, amarrada arriba con el hilo. El espejo (la cabeza a la izquierda)
        // tambien vale: lo acepta el crafteo (ACEPTA_ESPEJO).
        //
        // La evolucion del hacha de piedra: corta lo mismo, aguanta 400
        // bloques en vez de 250, y es la UNICA que puede con la punta del
        // maguey maduro.
        {
            CraftingRecipe recipe(BLOCK_HACHA_PEDERNAL, 1, false);
            recipe.pattern[1] = BLOCK_HILO_IXTLE;        // arriba centro
            recipe.pattern[2] = BLOCK_PEDERNAL_AFILADO;  // arriba derecha
            recipe.pattern[4] = BLOCK_STICK;             // centro: el mango
            recipe.pattern[5] = BLOCK_PEDERNAL_AFILADO;  // centro derecha: el resto del filo
            recipe.pattern[7] = BLOCK_STICK;             // abajo centro: el mango sigue
            recipes.push_back(recipe);
        }

        // ⭐ TAZONES DE MADERA
        //
        //     .  .  .      T = tablones (las paredes y el fondo del tazon)
        //     T  P  T      P = pedazo de piedra (para vaciar la madera)
        //     .  T  .
        //
        // PEDIDO: "cambia el crafteo de los tazones a esto con todas las
        // maderas". Tres tablones en U y la piedra en el hueco; antes eran dos
        // palos, la piedra y un tablon.
        //
        // ⭐ CADA MADERA, SU TAZON. PEDIDO: "arregla que cada tablones de
        // madera tenga su propio tazon". Los tres tablones han de ser de la
        // misma madera, y el tazon sale de esa: ocho maderas, ocho tazones
        // (JUEGOS_DE_TAZON, en BlockType.h). Antes habia tres y las otras
        // cinco daban el de pino. Sirven para recoger agua y aguamiel.
        {
            for (int k = 0; k < NUM_JUEGOS_DE_TAZON; ++k) {
                const struct { BlockType tablon, tazon; } t = { juegoDeTazon(k).tablon, juegoDeTazon(k).vacio };
                CraftingRecipe recipe(t.tazon, 1, false);
                recipe.pattern[3] = t.tablon;             // centro izquierda
                recipe.pattern[4] = BLOCK_PEDAZO_PIEDRA;  // centro
                recipe.pattern[5] = t.tablon;             // centro derecha
                recipe.pattern[7] = t.tablon;             // abajo centro
                recipes.push_back(recipe);
            }
        }

        // ⭐ NUEVO: 1 Wood = 6 Planks (más eficiente)
        {
            CraftingRecipe recipe(BLOCK_PLANKS, 6, true);
            recipe.pattern[0] = BLOCK_WOOD;
            recipes.push_back(recipe);
        }

        // Cada especie da SU tablon: el encino produce tablones de encino y
        // el oyamel los suyos, igual que el pino con BLOCK_PLANKS.
        {
            CraftingRecipe recipe(BLOCK_PLANKS_ENCINO, 6, true);
            recipe.pattern[0] = BLOCK_WOOD_ENCINO;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_PLANKS_OYAMEL, 6, true);
            recipe.pattern[0] = BLOCK_WOOD_OYAMEL;
            recipes.push_back(recipe);
        }
        // ====================================================================
        // ⭐ LOS DOS OCOTES DAN EL MISMO TABLON
        // ====================================================================
        // Se pidio que "los arboles de ocote compartan la misma tablones de
        // madera", y ademas habia un agujero: el ocote CHINO (Pinus
        // leiophylla) no tenia NINGUNA receta de tablones. Su tronco no servia
        // para nada -- se podia talar y quedarse con madera inutilizable.
        //
        // Ahora las cuatro entradas --los dos troncos de cada especie, por
        // fuera y por dentro-- dan BLOCK_PLANKS_OCOTE.
        //
        // Y tiene sentido mas alla de lo practico: las dos son OCOTE. Pinus
        // montezumae y Pinus leiophylla se aprovechan igual y su madera se
        // vende bajo el mismo nombre; lo que las separa en el monte es la cota
        // y la corteza, no la tabla que sale de ellas. Por eso el TRONCO de
        // cada una conserva su textura propia (rojiza el chino, en placas
        // gruesas el blanco) y solo se unifica el producto final.
        //
        // Los cuatro troncos entran porque al talar quedan los dos IDs de cada
        // arbol --el de corteza y el del corte-- y seria raro que uno sirviera
        // y el otro no.
        for (BlockType tronco : { BLOCK_WOOD_OCOTE,
                                  BLOCK_WOOD_OCOTE_DENTRO,
                                  BLOCK_WOOD_OCOTE_CHINO,
                                  BLOCK_WOOD_OCOTE_CHINO_DENTRO }) {
            CraftingRecipe recipe(BLOCK_PLANKS_OCOTE, 6, true);
            recipe.pattern[0] = tronco;
            recipes.push_back(recipe);
        }

        // ====================================================================
        // ⭐ LOS CUATRO PINOS NUEVOS: CADA UNO DA SU PROPIO TABLON
        // ====================================================================
        // A diferencia de los ocotes, que comparten tablon porque su madera se
        // vende bajo el mismo nombre, estos CUATRO tienen cada uno su textura
        // de tablones en disco -- y maderas que de verdad se distinguen en el
        // aserradero: el pseudostrobus es madera fina de fuste limpio y el
        // piñonero es un arbolillo retorcido de zona seca.
        //
        // Las DOS entradas de cada especie (corteza y corte) dan lo mismo: al
        // talar quedan los dos IDs y seria raro que uno sirviera y el otro no.
        // Es la misma regla que siguen los ocotes.
        //
        // 6 tablones por tronco, como todas las demas especies.
        {
            struct ParMadera { BlockType tronco, dentro, tablon; };
            const ParMadera MADERAS[] = {
                { BLOCK_WOOD_PATULA,        BLOCK_WOOD_PATULA_DENTRO,
                  BLOCK_PLANKS_PATULA },
                { BLOCK_WOOD_PINONERO,      BLOCK_WOOD_PINONERO_DENTRO,
                  BLOCK_PLANKS_PINONERO },
                { BLOCK_WOOD_ALTURAS,       BLOCK_WOOD_ALTURAS_DENTRO,
                  BLOCK_PLANKS_ALTURAS },
                { BLOCK_WOOD_PSEUDOSTROBUS, BLOCK_WOOD_PSEUDOSTROBUS_DENTRO,
                  BLOCK_PLANKS_PSEUDOSTROBUS },
                // El mezquite, la dalbergia y el campeche: cada uno sus tablones.
                { BLOCK_WOOD_MEZQUITE,  BLOCK_WOOD_MEZQUITE_DENTRO,  BLOCK_PLANKS_MEZQUITE },
                { BLOCK_WOOD_DALBERGIA, BLOCK_WOOD_DALBERGIA_DENTRO, BLOCK_PLANKS_DALBERGIA },
                { BLOCK_WOOD_CAMPECHE,  BLOCK_WOOD_CAMPECHE_DENTRO,  BLOCK_PLANKS_CAMPECHE },
                // Y la parkinsonia y el guayacan.
                { BLOCK_WOOD_PARKINSONIA, BLOCK_WOOD_PARKINSONIA_DENTRO, BLOCK_PLANKS_PARKINSONIA },
                { BLOCK_WOOD_GUAYACAN,    BLOCK_WOOD_GUAYACAN_DENTRO,    BLOCK_PLANKS_GUAYACAN },
            };
            for (const ParMadera& m : MADERAS) {
                for (BlockType t : { m.tronco, m.dentro }) {
                    CraftingRecipe recipe(m.tablon, 6, true);
                    recipe.pattern[0] = t;
                    recipes.push_back(recipe);
                }
                // Y sus tablones dan palos, igual que los demas: sin esto la
                // madera nueva no serviria para fabricar nada.
                // (PEDIDO: "elimina el Hoz". La hoz ya no se fabrica con
                // ninguna madera; ver RECETAS SIN HOZ mas abajo.)
                {
                    CraftingRecipe recipe(BLOCK_STICK, 8, false);
                    recipe.pattern[1] = m.tablon;
                    recipe.pattern[4] = m.tablon;
                    recipes.push_back(recipe);
                }
            }
        }

        // 1 Nopal mojado = 4 tiras de nopal.
        //
        // Sin forma: basta con poner el nopal lavado en cualquier casilla,
        // como quien lo corta en la tabla. Una penca da para cuatro raciones.
        {
            CraftingRecipe recipe(BLOCK_NOPAL_TIRAS, 4, true);
            recipe.pattern[0] = BLOCK_NOPAL_MOJADO;
            recipes.push_back(recipe);
        }

        // ====================================================================
        // ⭐ LAS HERRAMIENTAS DE COBRE
        // ====================================================================
        // PEDIDO: "actualice y anadi mas cosas, agregalas" (hacha, pico y
        // martillo de cobre). La misma forma que las de pedernal, con un
        // LINGOTE DE COBRE (del horno) donde iba el pedernal afilado:
        //
        //   HACHA       .  H  C        PICO     C  H  C       MARTILLO   .  C  .
        //               .  M  .                 .  M  .                  .  H  .
        //               .  .  .                 .  M  .                  .  M  .
        //
        //   C = lingote de cobre, H = hilo de ixtle, M = palo.
        // Cortan y pican un 30 % mas deprisa y aguantan mucho mas (650 y 900
        // bloques, 420 golpes de taller).
        {
            CraftingRecipe recipe(BLOCK_HACHA_COBRE, 1, false);
            recipe.pattern[1] = BLOCK_HILO_IXTLE;
            recipe.pattern[2] = BLOCK_LINGOTE_COBRE;
            recipe.pattern[4] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_PICO_COBRE, 1, false);
            recipe.pattern[0] = BLOCK_LINGOTE_COBRE;
            recipe.pattern[1] = BLOCK_HILO_IXTLE;
            recipe.pattern[2] = BLOCK_LINGOTE_COBRE;
            recipe.pattern[4] = BLOCK_STICK;
            recipe.pattern[7] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_MARTILLO_COBRE, 1, false);
            recipe.pattern[1] = BLOCK_LINGOTE_COBRE;
            recipe.pattern[4] = BLOCK_HILO_IXTLE;
            recipe.pattern[7] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        // ⭐ EL PICO DE HIERRO: la misma forma, con dos lingotes de hierro.
        {
            CraftingRecipe recipe(BLOCK_PICO_HIERRO, 1, false);
            recipe.pattern[0] = BLOCK_LINGOTE_HIERRO;
            recipe.pattern[1] = BLOCK_HILO_IXTLE;
            recipe.pattern[2] = BLOCK_LINGOTE_HIERRO;
            recipe.pattern[4] = BLOCK_STICK;
            recipe.pattern[7] = BLOCK_STICK;
            recipes.push_back(recipe);
        }
        // El martillo de cobre afila el pedernal y la obsidiana, como los otros.
        {
            CraftingRecipe recipe(BLOCK_PEDERNAL_AFILADO, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_COBRE;
            recipe.pattern[1] = BLOCK_PEDAZO_PEDERNAL;
            recipes.push_back(recipe);
        }
        {
            CraftingRecipe recipe(BLOCK_OBSIDIANA_AFILADA, 1, true);
            recipe.pattern[0] = BLOCK_MARTILLO_COBRE;
            recipe.pattern[1] = BLOCK_PEDAZO_OBSIDIANA;
            recipes.push_back(recipe);
        }

        // ⭐ EL BLOQUE DE ARCILLA SE DESHACE EN CUATRO PEDAZOS, que se pueden
        // dejar en el suelo (PEDIDO: "que sea colocable el barro y arcilla").
        {
            CraftingRecipe recipe(BLOCK_PEDAZO_ARCILLA, 4, true);
            recipe.pattern[0] = BLOCK_CLAY;
            recipes.push_back(recipe);
        }

        // ⭐ NUEVO: 1 Dirt = 1 Dirt Powder (procesar tierra)
        {
            CraftingRecipe recipe(BLOCK_DIRT_POWDER, 1, true);
            recipe.pattern[0] = BLOCK_DIRT;
            recipes.push_back(recipe);
        }

        // 2 Planks (vertical centro) = 8 Sticks ⭐ MEJORADO
        {
            CraftingRecipe recipe(BLOCK_STICK, 8, false);
            recipe.pattern[1] = BLOCK_PLANKS;
            recipe.pattern[4] = BLOCK_PLANKS;
            recipes.push_back(recipe);
        }

        // ⭐ RECETAS SIN HOZ. PEDIDO: "elimina el Hoz". Aqui estaba su receta
        // (dos tablones en vertical a la izquierda), y otra igual por cada
        // madera. Se quitaron todas: la hoz ya no se puede fabricar, no esta
        // en el catalogo creativo y las que hubiera en un inventario guardado
        // se retiran al entrar al mundo (retirarHoces). El ID del bloque se
        // conserva en el enum solo para no mover los demas.

        // ========================================================================
        // LA RAIZ DA PALOS
        // ========================================================================
        // Una raiz, del tamaño que sea, da CUATRO palos.
        //
        // Es la via temprana al palo, y por eso importa: hasta ahora el palo
        // salia solo de TABLONES, y para tener tablones hace falta talar un
        // arbol, que a su vez pide un hacha, que pide un palo. Las raices
        // estan a ras de suelo desde el primer minuto, asi que rompen ese
        // circulo sin regalar nada: siguen costando ir a buscarlas.
        //
        // LOS CUATRO TAMAÑOS DAN LO MISMO, y es deliberado. Una raiz de 4 px
        // y una de 16 se parten en el mismo puñado de varas utiles -- lo que
        // cambia en la raiz gruesa es el grosor del leño, no cuantos palos
        // rectos salen de el. Premiar la raiz enorme con mas palos empujaria
        // a cavar buscando la mas gorda, que no es el juego que se quiere.
        //
        // SIN FORMA, por lo mismo que el nopal en tiras: se pone la raiz en
        // cualquier casilla de la rejilla y listo. No hay que acertar el
        // hueco, que con una sola pieza seria un acertijo gratuito.
        //
        // Una receta por tamaño porque el emparejado compara el bloque
        // EXACTO, igual que pasa con las hojas de ixtle y con los tablones de
        // cada especie.
        for (BlockType raiz : { BLOCK_RAIZ_PEQUENA, BLOCK_RAIZ_MEDIANA,
                                BLOCK_RAIZ_GRANDE,  BLOCK_RAIZ_ENORME }) {
            CraftingRecipe recipe(BLOCK_STICK, 4, true);
            recipe.pattern[0] = raiz;
            recipes.push_back(recipe);
        }

        // Los tablones de encino y oyamel sirven igual que los de pino para
        // palos. Las recetas comparan el bloque exacto, asi que cada especie
        // necesita su propia entrada.
        for (BlockType tablon : { BLOCK_PLANKS_ENCINO, BLOCK_PLANKS_OYAMEL,
                                  BLOCK_PLANKS_OCOTE }) {
            CraftingRecipe recipe(BLOCK_STICK, 8, false);
            recipe.pattern[1] = tablon;
            recipe.pattern[4] = tablon;
            recipes.push_back(recipe);
        }

        // ========================================================================
        // EL BARRO: TIERRA AMASADA CON AGUA
        // ========================================================================
        // Un tazon LLENO DE AGUA mas polvo de tierra dan un pedazo de barro.
        // Es como se hace de verdad: el agua liga el polvo hasta dejar una
        // pasta que se puede modelar.
        //
        // Vale CUALQUIERA de los tres tazones (pino, encino, oyamel): lo que
        // importa es el agua que llevan dentro, no de que arbol salio la
        // madera. Una receta por cada uno, igual que se hace con las hojas de
        // maguey en la receta del hilo de ixtle.
        //
        // SIN FORMA, para que valga en cualquier rincon de la rejilla y no
        // haya que acertar la casilla exacta.
        //
        // ⭐ EL TAZON NO SE CONSUME: SE VACIA. El recipiente vuelve al
        // jugador, ya sin agua (lo hace executeCrafting, igual que con el
        // martillo, que se gasta en vez de desaparecer). Tragarse el tazon
        // obligaria a tallar uno nuevo por cada barro, que no tiene sentido.
        {
            for (int k = 0; k < NUM_JUEGOS_DE_TAZON; ++k) {
                const BlockType t = juegoDeTazon(k).agua;      // el de cualquier madera
                // PEDIDO: "cuando lo combinas con polvo de tierra, te da 2 de
                // barro y se queda en el crafteo el tazon vacio".
                CraftingRecipe recipe(BLOCK_PEDAZO_BARRO, 2, true);
                recipe.pattern[0] = t;
                recipe.pattern[1] = BLOCK_DIRT_POWDER;
                recipes.push_back(recipe);
            }
        }

        // 3 Planks (fila superior) = Wooden Pickaxe (representado con 3 planks)
        {
            CraftingRecipe recipe(BLOCK_PLANKS, 1, false);
            recipe.pattern[0] = BLOCK_PLANKS;
            recipe.pattern[1] = BLOCK_PLANKS;
            recipe.pattern[2] = BLOCK_PLANKS;
            recipe.pattern[4] = BLOCK_STICK;  // Palo central
            recipe.pattern[7] = BLOCK_STICK;  // Palo abajo
            recipes.push_back(recipe);
        }

        // 3 Stone (fila superior) = Stone Pickaxe
        {
            CraftingRecipe recipe(BLOCK_STONE, 1, false);
            recipe.pattern[0] = BLOCK_STONE;
            recipe.pattern[1] = BLOCK_STONE;
            recipe.pattern[2] = BLOCK_STONE;
            recipe.pattern[4] = BLOCK_STICK;  // Palo central
            recipe.pattern[7] = BLOCK_STICK;  // Palo abajo
            recipes.push_back(recipe);
        }

        // 4 Dirt = 1 Grass (compactar tierra)
        {
            CraftingRecipe recipe(BLOCK_GRASS, 1, true);
            recipe.pattern[0] = BLOCK_DIRT;
            recipe.pattern[1] = BLOCK_DIRT;
            recipe.pattern[3] = BLOCK_DIRT;
            recipe.pattern[4] = BLOCK_DIRT;
            recipes.push_back(recipe);
        }

        // 9 Stone = 1 Stone block (comprimir para almacenamiento)
        {
            CraftingRecipe recipe(BLOCK_STONE, 1, true);
            for (int i = 0; i < 9; i++) {
                recipe.pattern[i] = BLOCK_STONE;
            }
            recipes.push_back(recipe);
        }

        // 4 Sand = 4 Glass (simple crafting)
        {
            CraftingRecipe recipe(BLOCK_GLASS, 4, true);
            recipe.pattern[0] = BLOCK_SAND;
            recipe.pattern[1] = BLOCK_SAND;
            recipe.pattern[3] = BLOCK_SAND;
            recipe.pattern[4] = BLOCK_SAND;
            recipes.push_back(recipe);
        }

        // Aqui habia dos recetas de mineral (3 de hierro = 1 bloque, y lo
        // mismo con el oro). Los bloques de mineral se retiraron del juego,
        // asi que la receta no tenia ni ingrediente ni resultado: se va con
        // ellos.
    }

// ============================================================================
// ⭐ MIEMBROS GRANDES DE GameState, FUERA DE LA CLASE
// ============================================================================


    // ⭐ Determinar qué item debe caer cuando se rompe un bloque
    BlockType GameState::getDroppedItem(BlockType brokenBlock) {
    brokenBlock = plantaSeca(brokenBlock);
        // ⭐ LA TIERRA MOJADA SUELTA TIERRA NORMAL.
        //
        // Va antes del switch porque el bloque mojado no tiene que repetir
        // cada caso de su version seca: se traduce y sigue. Sin esto, romper
        // tierra empapada daria un item "tierra mojada" que se acumularia en
        // el inventario como si fuera otro material.
        if (estaMojado(brokenBlock)) brokenBlock = versionSeca(brokenBlock);

        // ⭐ EL AGUA NO SE RECOGE A MANO. Se coge con un tazon.
        if (esAguaCualquiera(brokenBlock)) return BLOCK_AIR;

        // ====================================================================
        // ⭐⭐ LA MATA DE NOPAL SUELTA PENCAS, NO "UNA MATA"
        // ====================================================================
        // PEDIDO: que el bloque de penca que crece en el nopal completo de el
        // item de la penca SUELTA (Items/...suelto.png), no el dibujo de la
        // penca EN LA PLANTA (Blocks/...).
        //
        // La mata vive en el rango compuesto (FAM_NOPAL), y el `switch` de
        // abajo solo conoce los IDs del enum: sin esta linea caia al `default`
        // y no soltaba nada, o soltaba su propio ID compuesto -- un item que
        // en el inventario no tiene ni nombre ni textura.
        //
        // Devolviendo BLOCK_NOPAL_CLADODIO entra por el MISMO camino que ya
        // siguen el tallo, las bases y los cladodios apilados, que es
        // justamente el que usa la textura de item:
        //
        //   en la PLANTA   Blocks/Penca de Nopal de Castilla.png
        //                  (la que se ve creciendo, con su fondo)
        //   como ITEM      Items/Penca de Nopal de Castilla suelto.png
        //                  (recortada, fondo transparente)
        //
        // Ese reparto ya estaba resuelto para el cladodio: `getBlockTexture`
        // da la de Blocks/ al dibujar el bloque, y la silueta del item 3D pide
        // la de Items/ (ver BLOCK_NOPAL_CLADODIO en `siluetaPNG`). Lo unico
        // que faltaba era que la mata entrara por ahi.
        if (Compuesto::Nopal::esNopal(brokenBlock))
            return BLOCK_NOPAL_FRUTO;

        switch (brokenBlock) {
            case BLOCK_GRASS:
                // El bloque de pasto suelta tierra
                return BLOCK_DIRT;

            case BLOCK_DIRT:
                // La tierra suelta tierra
                return BLOCK_DIRT;

            case BLOCK_STONE:
                // La piedra suelta piedra labrada (cobblestone)
                return BLOCK_COBBLESTONE;

            case BLOCK_TALLGRASS:
            case BLOCK_ORANGE_FLOWER:
                // Plantas/flores no sueltan nada (retornar AIR para no spawnear)
                return BLOCK_AIR;

            // ⭐ EL AGUAMIEL NO SE COGE CON LA MANO (ver getBlockDrops).
            // Solo con un tazon. Aqui tambien, porque esta es la SEGUNDA
            // tabla de drops del motor y minar pasa por las dos: si solo se
            // cerrara una, el aguamiel seguiria saliendo por la otra.
            case BLOCK_AGUAMIEL:
            // La punta del maguey tampoco suelta nada: capar abre la planta,
            // no la cosecha (ver getBlockDrops).
            case BLOCK_MAGUEY_PUNTA:
            case BLOCK_MAGUEY_HUECO:
                return BLOCK_AIR;

            // El NOPAL si suelta item: cualquier parte da un nopal, que en el
            // inventario se ve como textura plana 2D (ver isFlatItem).
            case BLOCK_NOPAL_BASE_PASTO:
        case BLOCK_NOPAL_BASE_TIERRA:
        case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA:
        case BLOCK_NOPAL_BASE_A_ARCILLA:
            case BLOCK_NOPAL_TALLO:
            case BLOCK_NOPAL_CLADODIO:
            case BLOCK_NOPAL_CLADODIO_X2:
            case BLOCK_NOPAL_CLADODIO_X3:
            case BLOCK_NOPAL_CLADODIO_Z2:
            case BLOCK_NOPAL_CLADODIO_Z3:
            case BLOCK_NOPAL_CLADODIO_DIAG:
            case BLOCK_NOPAL_FRUTO:
            case BLOCK_NOPAL_PUESTO:
                return BLOCK_NOPAL_FRUTO;

            // La hoja de maguey colocada vuelve a ser su item.
            case BLOCK_MAGUEY_PUESTO:
            case BLOCK_AGAVE_AZUL_PUESTO:
            case BLOCK_PENCA_NOPAL_PUESTA:
                return itemDePosado(brokenBlock);

            // Una rama da un PALO: es exactamente lo que es.
            case BLOCK_RAMA_PINO:
            case BLOCK_RAMA_ENCINO:
            case BLOCK_RAMA_OYAMEL:
            case BLOCK_RAMA_OCOTE:
                return BLOCK_STICK;

            // ⭐ LAS DOS ORIENTACIONES DEL TECHO SUELTAN EL MISMO ITEM.
            //
            // `BLOCK_TECHO_SUELO` es una variante de colocacion, no un
            // material aparte: en el inventario solo existe el techo normal.
            // Sin esto, picar un techo apoyado daria un item que no se puede
            // craftear ni aparece en ningun sitio.
            case BLOCK_TECHO_SUELO:
                return BLOCK_TECHO_HOJAS;

            // La tuna se recoge entera: es fruta, se arranca y ya.
            case BLOCK_TUNA:
            case BLOCK_TUNA_AMARILLA:
            case BLOCK_TUNA_ROJA:
                return brokenBlock;   // cada variedad se recoge tal cual

            // ⭐ LAS HOJAS DE LAS CUATRO ESPECIES, CON LA MISMA REGLA
            //
            // Antes solo el PINO tenia caso propio: encino, oyamel y ocote
            // caian al `default` y se soltaban SIEMPRE. O sea, tres de las
            // cuatro especies daban hoja garantizada y una solo el 20% de las
            // veces, sin ningun motivo -- es el sesgo tipico de anadir
            // especies nuevas sin repasar las reglas viejas.
            //
            // Ahora las cuatro comparten la regla del pino. Vale igual si la
            // rompe el jugador que si la hoja se pudre al quedarse sin arbol:
            // las dos rutas pasan por aqui (ver spawnItem).
            case BLOCK_LEAVES:
            case BLOCK_LEAVES_ENCINO:
            case BLOCK_LEAVES_OYAMEL:
            case BLOCK_LEAVES_OCOTE:
            case BLOCK_LEAVES_OCOTE_CHINO:
            // ⭐ Y LAS DE LOS CUATRO PINOS NUEVOS.
            //
            // Entran aqui EXPRESAMENTE, no por el `default`. Es justo el
            // sesgo que describe el comentario de arriba: sin su caso, estas
            // cuatro caerian al `default` y soltarian hoja el 100% de las
            // veces mientras las otras cinco lo hacen el 20%. Anadir una
            // especie y olvidar esta lista es el error que ya se cometio una
            // vez con el encino, el oyamel y el ocote.
                if ((rand() % 100) < 20) {
                    return brokenBlock;   // su propia hoja, no la del pino
                }
                return BLOCK_AIR;

            // ⭐ LOS ARBOLES NUEVOS DAN PALOS. PEDIDO: "que las maderas y
            // arboles nuevos den lo mismo que [los] demas arboles, o sea,
            // palos". El pino, el encino, el oyamel y los ocotes llevan RAMAS
            // dentro de la copa, y una rama rota es un palo. Estas nueve
            // especies no tienen bloque de rama: de sus copas no salia ni un
            // palo. Ahora el ramaje va en la propia hoja -- al romperla, o al
            // pudrirse sin arbol: un 20% suelta su hoja, como todas, y otro
            // 15% suelta un palo.
            case BLOCK_LEAVES_MEZQUITE:
            case BLOCK_LEAVES_DALBERGIA:
            case BLOCK_LEAVES_CAMPECHE:
            case BLOCK_LEAVES_PARKINSONIA:
            case BLOCK_LEAVES_GUAYACAN:
            case BLOCK_LEAVES_PATULA:
            case BLOCK_LEAVES_PINONERO:
            case BLOCK_LEAVES_ALTURAS:
            case BLOCK_LEAVES_PSEUDOSTROBUS: {
                const int dado = rand() % 100;
                if (dado < 20) return brokenBlock;
                if (dado < 35) return BLOCK_STICK;
                return BLOCK_AIR;
            }

            // La celda de hoja+rama del ocote chino suelta la HOJA, no la
            // celda entera: un item "hojas con rama dentro" no tendria
            // sentido en el inventario. La rama se pierde con el follaje,
            // igual que pasa al romper cualquier copa.
            case BLOCK_LEAVES_OCOTE_CHINO_RAMA:
                if ((rand() % 100) < 20) {
                    return BLOCK_LEAVES_OCOTE_CHINO;
                }
                return BLOCK_AIR;

            // Lo mismo en el ocote blanco: suelta su hoja, no la celda.
            case BLOCK_LEAVES_OCOTE_RAMA:
                if ((rand() % 100) < 20) {
                    return BLOCK_LEAVES_OCOTE;
                }
                return BLOCK_AIR;

            default:
                // Por defecto, el bloque se suelta a sí mismo
                return brokenBlock;
        }
    }


    // ⭐ `vidaMedios` = la durabilidad que trae la herramienta que se suelta.
    //
    // Por defecto 0, que significa "sin estrenar" y es lo correcto para todo
    // lo que cae de un bloque al picarlo: un pedazo de piedra no tiene vida
    // que conservar. Solo el jugador tirando una herramienta de la mano pasa
    // un valor aqui (ver dropSelectedItem).
    void GameState::spawnItem(Vec3 position, BlockType blockType, int vidaMedios) {
        // ⭐ EL CADAVER CAE COMO CUERPO, NO COMO ITEM.
        //
        // Todo lo que tira un item al mundo pasa por aqui (Q, soltar fuera
        // del inventario...), asi que es el unico sitio donde hace falta.
        // Sale lanzado hacia donde mira el jugador, lo bastante flojo para
        // que caiga a sus pies y no salga volando.
        // El de un colibri (2026-12-17): cae a los pies, como cuerpo.
        if (esCadaverColibri(blockType)) {
            const int esp = Colibries::buscarEspecie(especieDeCadaverColibri(blockType));
            const Vec3 f = player.getForward();
            Vec3 pie = position + Vec3(f.x * 0.5f, -0.4f, f.z * 0.5f);
            if (isBlockSolid(world.getBlock((int)std::floor(pie.x), (int)std::floor(pie.y), (int)std::floor(pie.z)))) {
                pie = player.position; pie.y += 0.3f;
            }
            if (esp > 0) colibries.soltarCadaver(pie.x, pie.y, pie.z, std::atan2(f.x, f.z) + 1.5707963f, esp, true);
            return;
        }
        if (esCadaverDePecari(blockType) && pecaries) {
            const Vec3 f = player.getForward();
            float hx = f.x, hz = f.z;
            const float l = std::sqrt(hx * hx + hz * hz);
            if (l > 1e-4f) { hx /= l; hz /= l; } else { hx = 0.0f; hz = 1.0f; }
            // Si el punto de salida cae dentro de un bloque (tirarlo contra
            // una pared), sale de los pies del jugador.
            // `position` llega a la altura del ojo: el cuerpo sale algo mas
            // abajo, a la altura del pecho, y cae desde ahi.
            Vec3 pie = position;
            pie.y -= 0.4f;
            if (isBlockSolid(world.getBlock((int)std::floor(pie.x),
                                            (int)std::floor(pie.y),
                                            (int)std::floor(pie.z)))) {
                pie = player.position;
                pie.y += 0.3f;
            }
            // Atravesado: el cuerpo cae de lado respecto a la mirada.
            const float orientacion = std::atan2(hx, hz) + 1.5707963f;
            pecaries->soltarCadaver(pie.x, pie.y, pie.z, orientacion,
                                    hx * 2.0f, hz * 2.0f, (uint32_t)rand(),
                                    (uint8_t)especieDePecariItem(blockType));
            return;
        }

        // ⭐ Determinar qué item debe caer (una hoja cae como la Hoja, item:
        // FollajeArbol.h)
        BlockType droppedItem = Follaje::itemDeHoja(getDroppedItem(blockType));

        // Si no debe soltar nada (BLOCK_AIR), no spawnear
        if (droppedItem == BLOCK_AIR) {
            return;
        }

        // Añadir pequeña velocidad aleatoria y spawn un poco más arriba
        ItemEntity item(position, droppedItem, vidaMedios);
        item.position.y += 0.3f;  // Spawn 0.3 bloques más arriba
        item.velocity = Vec3(
            (rand() % 100 - 50) / 100.0f,  // Más velocidad horizontal
            0.3f,  // Más velocidad hacia arriba
            (rand() % 100 - 50) / 100.0f
        );
        items.push_back(item);
    }


    void GameState::updateItems(float deltaTime) {
        // Los items dejados a proposito: cuerpos con fisica. Chocan con el
        // suelo, las paredes y el techo, se amontonan, y los empujan el
        // jugador y los animales (ver ItemsTirados.h).
        {
            static std::vector<ItemsTirados::Cuerpo> cuerpos;
            static std::vector<size_t> cual;
            static std::vector<ItemsTirados::Empujador> empujan;
            cuerpos.clear();
            cual.clear();
            for (size_t i = 0; i < items.size(); ++i) {
                if (!items[i].tirado) continue;
                cual.push_back(i);
                ItemsTirados::Cuerpo c;
                c.x = items[i].position.x; c.y = items[i].position.y; c.z = items[i].position.z;
                c.vx = items[i].velocity.x; c.vy = items[i].velocity.y; c.vz = items[i].velocity.z;
                c.enSuelo = items[i].onGround;
                {
                    const Materia::Fisica f = Materia::fisicaDe(items[i].blockType);
                    c.rebote = f.rebote; c.roce = f.roce; c.empuje = f.empuje;
                    // Un BLOQUE dejado (ver seDejaComoCubo): cae a plomo, casi
                    // no rebota, no resbala y hay que empujarlo con ganas.
                    if (seDejaComoCubo(items[i].blockType)) {
                        c.rebote *= 0.35f; c.roce *= 1.8f; c.empuje *= 0.45f;
                    }
                }
                // ⭐ EN EL AGUA: flota o se hunde con su densidad de verdad.
                c.densidad = densidadDeItem(items[i].blockType);
                c.enAgua = items[i].enAgua;
                cuerpos.push_back(c);
            }
            if (!cuerpos.empty()) {
                empujan.clear();
                ItemsTirados::Empujador yo;
                yo.x = player.position.x; yo.z = player.position.z;
                yo.yPies = player.position.y; yo.alto = 1.8f; yo.radio = 0.32f;
                empujan.push_back(yo);
                if (pecaries) {
                    for (const auto& a : pecaries->agentes()) {
                        if (a.vidaMedios <= 0) continue;
                        const float dx = a.x - player.position.x, dz = a.z - player.position.z;
                        if (dx * dx + dz * dz > 48.0f * 48.0f) continue;
                        ItemsTirados::Empujador e;
                        e.x = a.x; e.z = a.z; e.yPies = a.y;
                        e.alto = 0.7f * a.escala + 0.2f; e.radio = 0.38f * a.escala + 0.1f;
                        empujan.push_back(e);
                    }
                }
                // ⭐ EL OCEANO: la ola arrastra lo que flota (y algo lo hundido
                // cerca de la lamina), con inercia: lo ligero la sigue enseguida.
                for (ItemsTirados::Cuerpo& c : cuerpos) {
                    Oceano::Agua a;
                    if (!c.enAgua || !oceanoAguaEn(c.x, c.z, a) || c.y > a.superficie) continue;
                    const float cerca = std::exp(-(a.superficie - c.y) / 1.5f);
                    const float k = (c.densidad < 1000.0f ? 4.5f : 1.2f) * cerca;
                    c.vx = Oceano::seguir(c.vx, a.vx, k, deltaTime);
                    c.vz = Oceano::seguir(c.vz, a.vz, k, deltaTime);
                }
                ItemsTirados::paso(cuerpos, deltaTime,
                                   [&](int x, int y, int z) { return celdaParaItem(x, y, z); },
                                   empujan.data(), (int)empujan.size(),
                                   [&](int x, int y, int z) { return aguaParaItem(x, y, z); });
                // ⭐ EL CHAPUZON: lo que acaba de entrar al agua salpica segun su
                // densidad, su peso, lo rapido que cae y el agua que hay alrededor.
                for (size_t k = 0; k < cual.size(); ++k) {
                    items[cual[k]].enAgua = cuerpos[k].enAgua;
                    if (!cuerpos[k].chapuzon) continue;
                    chapuzonEn(cuerpos[k].x, cuerpos[k].y + 0.1f, cuerpos[k].z,
                               Chapuzon::item(cuerpos[k].densidad), cuerpos[k].vChapuzon * Fisica::LADO_M);
                }
                for (size_t k = 0; k < cual.size(); ++k) {
                    ItemEntity& it = items[cual[k]];
                    // ⭐ LA MATERIA: el polvo que cae se desparrama (mas cuanto
                    // mas fuerte cae) y lo que rueda, gira al moverse.
                    const Materia::Fisica fm = Materia::fisicaDe(it.blockType);
                    if (fm.seDesparrama && !it.onGround && cuerpos[k].enSuelo)
                        it.aplastado = Materia::desparramadoAlCaer(it.aplastado, -it.velocity.y);
                    if (fm.gira > 0.0f && cuerpos[k].enSuelo) {
                        const float anda = std::sqrt(cuerpos[k].vx * cuerpos[k].vx + cuerpos[k].vz * cuerpos[k].vz);
                        it.giro = std::fmod(it.giro + anda * deltaTime * fm.gira, 360.0f);
                    }
                    it.position = Vec3(cuerpos[k].x, cuerpos[k].y, cuerpos[k].z);
                    it.velocity = Vec3(cuerpos[k].vx, cuerpos[k].vy, cuerpos[k].vz);
                    it.onGround = cuerpos[k].enSuelo;
                }
            }
        }
        // ⭐ EL BARRO DEJADO: SE APLASTA AL PISARLO Y SE SECA AL SOL
        // (las reglas, en BarroAlSol.h). A los dos minutos de sol es un
        // ladrillo, que ya solo se empuja.
        {
            static float relojSol = 0.0f;
            relojSol += deltaTime;
            const bool tocaMirarElSol = relojSol >= 0.5f;
            const float dtSol = relojSol;
            if (tocaMirarElSol) relojSol = 0.0f;
            const float hora = (float)horaDelMundo();
            // El polvo dejado tambien se aplana al pisarlo (y asi se queda).
            for (ItemEntity& it : items) {
                if (!it.tirado || !it.onGround || it.aplastado >= 1.0f) continue;
                if (!Materia::fisicaDe(it.blockType).seDesparrama) continue;
                const float dxP = player.position.x - it.position.x, dzP = player.position.z - it.position.z;
                const float dyP = player.position.y - it.position.y;
                if (dxP * dxP + dzP * dzP < 0.55f * 0.55f && dyP > -0.2f && dyP < 0.45f)
                    it.aplastado = Materia::desparramadoAlPisar(it.aplastado, deltaTime);
            }
            for (ItemEntity& it : items) {
                if (!it.tirado || (it.blockType != BLOCK_PEDAZO_BARRO && it.blockType != BLOCK_PEDAZO_ARCILLA)) continue;
                const float alto = ItemsTirados::GROSOR * BarroAlSol::TAMANO * BarroAlSol::escalaAlto(it.aplastado);
                const bool pisan = BarroAlSol::pisado(player.position.x - it.position.x, player.position.z - it.position.z,
                                                      player.position.y - it.position.y, alto,
                                                      ItemsTirados::MEDIO * BarroAlSol::TAMANO, 0.30f);
                it.aplastado = BarroAlSol::aplastadoTras(it.aplastado, pisan, deltaTime);
                if (!tocaMirarElSol || it.blockType != BLOCK_PEDAZO_BARRO) continue;      // la arcilla no se cuece sola
                (void)hora;
                const int ix = (int)std::floor(it.position.x), iz = (int)std::floor(it.position.z);
                const int iy0 = (int)std::floor(it.position.y + 0.1f);
                int iy = (int)std::floor(it.position.y + 0.5f);
                if (!world.chunkCargadoEn(ix, iz)) continue;
                bool cielo = true;
                for (; cielo && iy < CHUNK_HEIGHT; ++iy)
                    if (world.getBlock(ix, iy, iz) != BLOCK_AIR) cielo = false;
                // ⭐ "AL SOL O EN UN LUGAR SECO SIN AGUA": se seca donde sea
                // (bajo techo y de noche tambien) si no tiene agua pegada --en
                // su casilla, debajo o a los lados-- ni le llueve encima.
                bool agua = false;
                for (int dx = -1; dx <= 1 && !agua; ++dx)
                    for (int dz = -1; dz <= 1 && !agua; ++dz)
                        for (int dy = -1; dy <= 0 && !agua; ++dy)
                            agua = esAguaCualquiera(world.getBlock(ix + dx, iy0 + dy, iz + dz));
                it.secado = BarroAlSol::secadoTras(
                    it.secado, BarroAlSol::seSeca(agua, cielo && g_mojadoLluvia > 0.02f), dtSol);
                if (BarroAlSol::yaEsLadrillo(it.secado)) {
                    it.blockType = BLOCK_LADRILLO_BARRO;
                    it.aplastado = 0.0f;
                    it.secado = 0.0f;
                }
            }
        }
        for (size_t i = 0; i < items.size(); ) {
            // ⭐⭐⭐ Pasar posición del jugador para atracción magnética
            items[i].update(deltaTime, player.position);

            // EL NOPAL TIRADO AL AGUA SALE MOJADO. Se mira tambien la celda de
            // debajo porque el item flota por encima de la superficie.
            if (items[i].blockType == BLOCK_NOPAL_FRUTO) {
                const int ix = (int)floor(items[i].position.x);
                const int iy = (int)floor(items[i].position.y);
                const int iz = (int)floor(items[i].position.z);
                if (esAguaCualquiera(world.getBlock(ix, iy, iz)) ||
                    esAguaCualquiera(world.getBlock(ix, iy - 1, iz)))
                    items[i].blockType = BLOCK_NOPAL_MOJADO;
            }

            // Un item dejado a proposito no pasa por lo de abajo (rebote,
            // flotar a 1,2 del suelo, recogerse al pasar): ya se movio arriba.
            // Si se cae del mundo, desaparece.
            if (items[i].tirado) {
                if (items[i].position.y < -32.0f) items.erase(items.begin() + i);
                else ++i;
                continue;
            }

            // ⭐ COLISIÓN CON EL SUELO (solo si NO está siendo atraído)
            if (!items[i].isBeingAttracted) {
                Vec3 itemPos = items[i].position;
                int blockX = (int)floor(itemPos.x);
                int blockY = (int)floor(itemPos.y - 0.1f);
                int blockZ = (int)floor(itemPos.z);

                BlockType blockBelow = world.getBlock(blockX, blockY, blockZ);
                if (blockBelow != BLOCK_AIR && items[i].velocity.y < 0) {
                    // Rebote al caer (solo si está cayendo)
                    if (!items[i].onGround && items[i].velocity.y < -0.5f) {
                        items[i].velocity.y *= -0.4f;  // Rebote del 40% de la velocidad
                    } else {
                        items[i].onGround = true;
                        items[i].velocity.y = 0;
                    }
                    items[i].position.y = blockY + 1.2f;  // Flotar un poco sobre el bloque
                } else if (blockBelow == BLOCK_AIR) {
                    items[i].onGround = false;  // Está en el aire
                }
            }

            // ⭐⭐⭐ RECOGER ITEM (Radio más pequeño para recogida final)
            if (items[i].pickupDelay <= 0) {
                Vec3 toItem = items[i].position - player.position;
                float dist = toItem.length();

                // ⭐ Radio de recogida final: 0.8 bloques (más pequeño que atracción)
                if (dist < 0.8f) {
                    // ⭐ UNA HERRAMIENTA VUELVE CON LA VIDA QUE TENIA.
                    //
                    // Va por camino aparte porque addItem() apila por tipo, y
                    // apilar herramientas mezcla durabilidades: el slot solo
                    // guarda un vidaMedios, asi que la del hacha recogida se
                    // perderia. addHerramienta() le da su casilla.
                    if (esHerramientaGastable(items[i].blockType)) {
                        inventory.addHerramienta(items[i].blockType,
                                                 items[i].vidaMedios);
                        items.erase(items.begin() + i);
                        continue;
                    }
                    if (inventory.addItem(items[i].blockType, 1)) {
                        g_estad.contar(Estadisticas::ITEMS_RECOGIDOS);
                        items.erase(items.begin() + i);
                        continue;
                    }
                }
            }

            i++;
        }
    }


    // Un paso de simulacion de toda la fauna.
    void GameState::actualizarFauna(float deltaTime) {
        if (!pecaries) return;
        TerrainGen::WorldGeneratorAAA* gen = world.getWorldGen();
        if (!gen) return;

        tiempoJuegoFauna += (double)deltaTime;

        // --- Poblar los chunks cargados ---
        //
        // Se hace aqui y no dentro de World porque World NO conoce GameState:
        // esa separacion es deliberada y conviene no romperla por comodidad.
        //
        // PRESUPUESTO POR FRAME: se pueblan como mucho unos pocos chunks por
        // frame. El motor ya trabaja asi en todas partes (MAX_CHUNKS_PER_FRAME
        // para generacion, 4 ms de presupuesto para terreno), y sin este tope
        // entrar a un mundo nuevo poblaria ~113 chunks de golpe en un solo
        // frame, con el tiron correspondiente.
        //
        // Los chunks ya poblados se descartan solos dentro de alCargarChunk
        // (lleva su propio registro), asi que repetir la pasada es barato.
        const int MAX_CHUNKS_FAUNA_POR_FRAME = opN(Opciones::FAUNA_CHUNKS);   // RENDIMIENTO
        int poblados = 0;
        for (const auto& par : world.getChunks()) {
            if (poblados >= MAX_CHUNKS_FAUNA_POR_FRAME) break;
            if (par.second == nullptr || !par.second->isGenerated) continue;
            poblarChunkConFauna(par.first.x, par.first.z);
            ++poblados;
        }

        AdaptadorMundoFauna adaptador(gen, &world);
        // FLUIDEZ DE ANIMALES: a menos herzios, menos coste y movimiento mas
        // a saltos. El tiempo que se salta no se pierde: se acumula.
        {
            static float acumulado = 0.0f;
            acumulado += deltaTime;
            int hz = Opciones::hzAnimales(g_opciones);
            // ⭐ CON LA OPTIMIZACION POTENTE: si el juego va por debajo de su
            // objetivo de FPS, los animales piensan a 30 Hz hasta que vuelva
            // a ir sobrado (medido: 4-5 ms por cuadro con una manada cerca).
            // La opcion sigue siendo el techo: nunca van mas rapido que ella.
            {
                static float dtSuave = 1.0f / 100.0f;
                static bool ahorrando = false;
                dtSuave += (deltaTime - dtSuave) * 0.05f;
                const float fps = dtSuave > 1e-5f ? 1.0f / dtSuave : 1000.0f;
                const float objetivo = (float)(g_perfil.fpsMinimo > 0 ? g_perfil.fpsMinimo : 100);
                if (fps < objetivo * 1.05f) ahorrando = true;
                else if (fps > objetivo * 1.35f) ahorrando = false;
                if (g_opciones[Opciones::OPTIMIZACION] && ahorrando && (hz == 0 || hz > 30)) hz = 30;
            }
            if (hz == 0 || acumulado >= 1.0f / (float)hz) {
                pecaries->actualizar(acumulado, adaptador);
                acumulado = 0.0f;
            }
        }

        // Soltar los que quedaron muy lejos, para que la poblacion no crezca
        // sin limite segun el jugador explora.
        //
        // El radio es generoso respecto a la distancia de carga de chunks
        // (RENDER_DISTANCE * CHUNK_SIZE = 80 bloques) para que un animal no
        // desaparezca justo al borde de lo visible.
        pecaries->descargarLejos(player.position.x, player.position.z, 220.0f);

        // ⭐ LOS COLIBRIES (fauna/Colibri.h). PEDIDO: "implementa el generador
        // de colibri". Aparecen solos junto a flores abiertas, de dia; comen,
        // defienden su mancha, huyen del jugador y pasan la noche en torpor.
        {
            AdaptadorColibri adC;   // (arriba, a nivel de archivo: tambien lo usa el generador)
            adC.w = &world; adC.g = gen;
            // El dia del ano para las migratorias (el juego no tiene estaciones:
            // ver Colibries::diaDelAnoDeJuego). VOXELWORLD_DIA_DEL_ANO lo fija (pruebas).
            {
                static const char* fijo = std::getenv("VOXELWORLD_DIA_DEL_ANO");
                colibries.diaDelAno = fijo ? (float)std::atof(fijo)
                    : Colibries::diaDelAnoDeJuego(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA);
            }
            // El jugador como lo ven (2026-12-17): su rapidez (huyen antes si viene
            // deprisa) y si lleva en la mano algo de color vivo (una flor: curiosidad).
            {
                static Vec3 antes = player.position;
                Colibries::Jugador jc;
                jc.x = player.position.x; jc.y = player.position.y; jc.z = player.position.z;
                const float mx = player.position.x - antes.x, mz = player.position.z - antes.z;
                jc.velocidad = deltaTime > 1e-4f ? std::sqrt(mx * mx + mz * mz) / deltaTime : 0.0f;
                if (jc.velocidad > 40.0f) jc.velocidad = 0.0f;     // un teletransporte no es correr
                antes = player.position;
                const BlockType mano = inventory.getSelectedBlock();
                jc.vistoso = Colibries::daNectar(mano) || Compuesto::Flor::esFlor(mano);
                colibries.actualizar(deltaTime, adC, (float)horaDelMundo(), jc);
            }
            // ⭐ LA ANIMACION (fauna/ColibriAnim.h; PEDIDO 2026-12-17: "DALE
            // ANIMACIONES Y SONIDOS A LOS COLIBRIS"): cada cuadro, aunque la IA
            // este en pausa (las fotos del banco). VOXELWORLD_BENCH_LENTO=k: camara
            // lenta k veces, solo la animacion (para ver el ocho del ala).
            {
                static const float lento = std::getenv("VOXELWORLD_BENCH_LENTO")
                    ? (std::max)(1.0f, (float)std::atof(std::getenv("VOXELWORLD_BENCH_LENTO"))) : 1.0f;
                for (Colibries::Ave& a : colibries.aves) Colibries::animar(a, Colibries::especieDe(a.especie), deltaTime / lento);
            }
        }

        // ⭐ COLISION CON EL JUGADOR
        //
        // El pecari NO es un fantasma: tiene cuerpo y el jugador choca con el.
        // La caja sale de la anatomia MEDIDA y se escala por la etapa vital,
        // asi que un bebe estorba menos que un adulto.
        //
        // Se empuja al JUGADOR, no al animal: si se empujara al animal, el
        // jugador podria arrastrar una manada entera por el mapa, y ademas la
        // manada se descolocaria respecto a su centro.
        {
            // Medidas del jugador. El radio sale de su hitbox de colision.
            constexpr float RADIO_JUGADOR  = 0.30f;
            constexpr float ALTURA_JUGADOR = 1.80f;

            // 1. El animal aparta al jugador.
            float empujeX = 0.0f, empujeZ = 0.0f;
            if (pecaries->empujeSobreJugador(player.position.x,
                                             player.position.y,
                                             player.position.z,
                                             RADIO_JUGADOR, ALTURA_JUGADOR,
                                             empujeX, empujeZ)) {
                // Se aplica con suavizado para que el contacto no sea un
                // rebote brusco: el jugador se apoya en el animal y resbala.
                //
                // El factor es BAJO (0.25) porque el jugador tambien empuja al
                // animal justo debajo. Si los dos empujaran a tope, el
                // contacto vibraria.
                constexpr float SUAVIZADO = 0.25f;
                player.position.x += empujeX * SUAVIZADO;
                player.position.z += empujeZ * SUAVIZADO;
            }

            // 2. ⭐ Y EL JUGADOR APARTA AL ANIMAL.
            //
            // Es lo que hace que el contacto se sienta como dos cuerpos y no
            // como chocar contra una pared. El reparto no es simetrico: se
            // pondera por la MASA del animal, derivada de los pesos MEDIDOS
            // (0.5 kg al nacer, 18.7 kg adulto).
            //
            // Resultado: una cria sale casi despedida, un adulto apenas cede,
            // y en ambos casos el animal eriza la cresta — que es su respuesta
            // de alarma MEDIDA.
            pecaries->jugadorEmpuja(player.position.x,
                                    player.position.y,
                                    player.position.z,
                                    RADIO_JUGADOR, ALTURA_JUGADOR,
                                    0.85f);

            // 3. ⭐ Y A LOS MUERTOS.
            //
            // El ragdoll se empuja punto a punto: el cuerpo se arrastra, gira
            // si se le pisa la cabeza y se dobla contra lo que tenga detras.
            // El reparto es por la masa del animal que era, y lo que no cede
            // el cuerpo lo cede el jugador, con el mismo suavizado de arriba:
            // un cadaver de 18 kg estorba, no se atraviesa como humo.
            float devueltoX = 0.0f, devueltoZ = 0.0f;
            if (pecaries->jugadorEmpujaCadaveres(player.position.x,
                                                 player.position.y,
                                                 player.position.z,
                                                 RADIO_JUGADOR, ALTURA_JUGADOR,
                                                 devueltoX, devueltoZ) > 0) {
                constexpr float SUAVIZADO = 0.25f;
                player.position.x += devueltoX * SUAVIZADO;
                player.position.z += devueltoZ * SUAVIZADO;
            }
        }
    }


    // ⭐⭐⭐ CRAFTEO: Ejecutar el crafteo (cuando el jugador toma el resultado)
    bool GameState::executeCrafting() {
        if (craftingResult.isEmpty()) {
            return false;  // No hay nada que craftear
        }

        // Consumir items del crafting grid.
        //
        // ⭐ LAS HERRAMIENTAS NO SE CONSUMEN: SE GASTAN.
        //
        // El martillo afila el pedernal golpeándolo, así que sigue ahí
        // después: lo que pierde es UN USO de sus 150. Tragárselo como un
        // ingrediente más sería absurdo (fabricar un martillo por cada
        // pedernal) y además rompería la barrita de vida, que existe
        // justamente para llevar esa cuenta.
        //
        // Cuando se le acaba la vida, ahí sí desaparece del slot.
        for (int i = 0; i < CraftingGrid::SIZE; i++) {
            InventorySlot& s = craftingGrid.slots[i];
            if (s.isEmpty()) continue;

            if (esHerramientaGastable(s.blockType)) {
                const int maxima = vidaMaximaHerramienta(s.blockType);
                if (s.vidaMedios <= 0) s.vidaMedios = maxima;

                s.vidaMedios -= 2;              // un uso = 1 punto = 2 medios
                if (s.vidaMedios <= 0) {
                    // Se rompió: se gasta una del stack.
                    s.vidaMedios = 0;
                    s.remove(1);
                    if (s.count <= 0) {
                        s.blockType = BLOCK_AIR;
                        s.count = 0;
                    }
                    std::cout << "La herramienta se ha roto al usarla"
                              << std::endl;
                }
                continue;                        // NO se consume la pieza
            }

            // ⭐ LOS TAZONES NO SE CONSUMEN: SE VACIAN.
            //
            // Un tazon es un RECIPIENTE, no un ingrediente. Lo que la receta
            // del barro gasta es el AGUA que lleva dentro, no la madera: por
            // eso al craftear el tazon se queda, pero vacio.
            //
            // Sin esto, hacer barro se tragaria el tazon entero y habria que
            // tallar uno nuevo cada vez -- que es justo lo que no pasa cuando
            // amasas barro en un cuenco de verdad.
            //
            // Se hace en el sitio: el slot conserva su cuenta y solo cambia de
            // tipo, asi que un stack de tazones se vacia de uno en uno.
            if (esTazonConAgua(s.blockType)) {
                const BlockType vacio = tazonVaciado(s.blockType);
                if (vacio != BLOCK_AIR) {
                    s.blockType = vacio;
                    continue;                    // se queda, ya sin agua
                }
            }

            s.remove(1);
        }

        // El resultado ya se colocó en heldSlot en el mouseButtonCallback
        // Solo necesitamos limpiar y actualizar

        // Limpiar resultado
        BlockType resultType = craftingResult.blockType;
        int resultCount = craftingResult.count;

        // ⭐ EL HISTORIAL DEL LIBRO DE RECETAS: lo crafteado sale primero.
        libroAnotarCrafteo(currentWorldName, resultType);

        craftingResult.blockType = BLOCK_AIR;
        craftingResult.count = 0;

        // Actualizar para ver si hay otra receta válida
        updateCraftingResult();

        return true;
    }
