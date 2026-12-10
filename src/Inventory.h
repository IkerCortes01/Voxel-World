#pragma once

#include "BlockType.h"
#include <vector>

// ============================================================================
// INVENTARIO DEL JUGADOR
// ============================================================================
// Extraído de main.cpp: solo depende de BlockType, así que es testeable sin
// arrancar OpenGL (ver tests/test_inventory.cpp).
//
// Semántica propia de este motor (distinta del Inventory de Voxel-Genesis):
//  - MAX_STACK_SIZE es 187, no 100.
//  - Existen stacks INFINITOS para el modo creativo, marcados con un count
//    centinela; remove() sobre uno tiene éxito sin consumir.
//  - add() devuelve void y RECORTA al tope: los items que exceden
//    MAX_STACK_SIZE se descartan (el llamador decide qué dar por añadido con
//    canStack() antes de llamar).
//    ⚠️ Eso vale para add() SOBRE UN SLOT. addItem(), que es por donde entra
//    todo lo que el jugador recoge, NO pierde nada: acumula en los montones
//    del mismo tipo, reparte el sobrante y abre casillas si hace falta.

// Tamaño máximo de pila por slot. Fuente única de verdad: antes el 100
// estaba repetido en canStack(), add() y en el handler de clicks del
// inventario, así que cambiarlo exigía tocar tres sitios y era fácil que
// se desincronizaran.
static const int MAX_STACK_SIZE = 187;

// ============================================================================
// STACK INFINITO (modo creativo)
// ============================================================================
// Valor centinela que marca un slot que nunca se agota. Se elige un número
// imposible de alcanzar por juego normal (el tope real es MAX_STACK_SIZE=187),
// de modo que no puede confundirse con una cantidad legítima.
//
// Se usa un centinela en vez de un bool por slot porque el inventario se
// serializa al guardar: un campo nuevo rompería el formato de los mundos ya
// existentes, mientras que un count distinto viaja por el mismo hueco.
static const int INFINITE_COUNT = 1000000;

inline bool isInfiniteStack(int count) { return count >= INFINITE_COUNT; }

struct InventorySlot {
    BlockType blockType;
    int count;

    // ⭐ VIDA DE LA HERRAMIENTA, en puntos x2.
    //
    // Se guarda en MEDIOS PUNTOS (enteros) en vez de en float porque el
    // desgaste se cuenta en pasos de 0.5: una raíz o una rama gastan medio
    // punto. Con enteros no hay error de redondeo acumulado tras cientos de
    // golpes, que es justo lo que arruinaría una barra de durabilidad.
    //
    // 0 significa "sin estrenar": la vida real la pone quien crea el item.
    int vidaMedios;

    InventorySlot() : blockType(BLOCK_AIR), count(0), vidaMedios(0) {}

    bool isEmpty() const { return blockType == BLOCK_AIR || count <= 0; }

    // ⭐ VACIAR DE VERDAD
    //
    // Un slot con count = 0 pero blockType sin limpiar SIGUE contando como
    // "hay un bloque aqui" en todo el codigo que mira blockType sin pasar
    // por isEmpty(): la hotbar, lo que el jugador lleva en la mano, el
    // crafteo... De ahi que un hueco vacio se comportara como si tuviera
    // algo.
    //
    // Esto lo deja limpio: sin tipo, sin cuenta y sin vida de herramienta.
    void vaciar() {
        blockType = BLOCK_AIR;
        count = 0;
        vidaMedios = 0;
    }

    // Deja el slot coherente: si se ha quedado sin unidades, se vacia del
    // todo en vez de conservar el tipo.
    void normalizar() {
        if (count <= 0) vaciar();
    }

    bool canStack(BlockType type) const {
        // Un slot infinito no admite más: sumarle destruiría el centinela.
        if (isInfiniteStack(count)) return false;
        return isEmpty() || (blockType == type && count < MAX_STACK_SIZE);
    }

    void add(BlockType type, int amount = 1) {
        if (isEmpty()) {
            blockType = type;
            count = amount;
            if (count > MAX_STACK_SIZE) count = MAX_STACK_SIZE;
        } else if (blockType == type) {
            count += amount;
            if (count > MAX_STACK_SIZE) count = MAX_STACK_SIZE;
        }
    }

    bool remove(int amount = 1) {
        // ⭐ STACK INFINITO: en creativo el slot no se consume nunca.
        // Se devuelve true (la operación tiene éxito: el jugador sí obtiene
        // el bloque) pero el contador no baja.
        if (isInfiniteStack(count)) return true;

        if (count >= amount) {
            count -= amount;
            // Al quedarse sin unidades, el slot se vacia DEL TODO: si se
            // dejara el blockType puesto, el hueco seguiria contando como
            // "hay un bloque aqui" en el codigo que mira el tipo sin pasar
            // por isEmpty().
            if (count <= 0) vaciar();
            return true;
        }
        return false;
    }
};

// Inventario del jugador
//
// ============================================================================
// SLOTS SIN FONDO: EL INVENTARIO CRECE SOLO
// ============================================================================
// Las 45 casillas de siempre (5 filas de 9) siguen ahí y son las de arriba,
// las que se ven al abrir. Por debajo, el inventario CRECE cuando hace falta:
// si se recoge algo y las filas actuales están llenas, aparece otra fila.
//
// "Infinito" de verdad no cabe en memoria, así que se hace lo único que sí es
// posible: reservar bajo demanda. Como el crecimiento no tiene tope fijado,
// desde dentro del juego es indistinguible de infinito -- se seguirán abriendo
// filas mientras quede memoria.
//
// La ventaja de crecer en vez de reservar un millón de casillas de golpe: un
// jugador que acaba de empezar gasta lo de 45 slots, no lo de un millón.
struct Inventory {
    // Las casillas PRINCIPALES: la parrilla que se ve de un vistazo.
    // Se conserva el nombre SLOTS porque medio motor lo usa.
    static const int SLOTS = 45;  // 45 slots (5 filas de 9)
    static const int COLUMNAS = 9;

    // Todas las casillas, las 45 de arriba y las que hayan ido saliendo.
    // Nunca baja de SLOTS: las principales existen siempre.
    std::vector<InventorySlot> slots;
    int selectedSlot;

    // Cuántas filas se han desplazado con la rueda del ratón.
    int scroll;

    Inventory() : slots((size_t)SLOTS), selectedSlot(0), scroll(0) {
        // ⭐ Inventario vacío al inicio - el jugador debe conseguir items minando/crafteo
        // Los slots se inicializan automáticamente con BLOCK_AIR y count=0
    }

    // Cuántas casillas hay ahora mismo.
    int total() const { return (int)slots.size(); }

    // Acceso por índice. Si se pide una casilla que aún no existe, el
    // inventario CRECE hasta ahí: por eso nunca se queda sin sitio.
    //
    // ⚠️ CON UN LÍMITE DE SALTO. Sin él, un solo at(999999) -- por ejemplo
    // desde el dibujado, si el scroll se va lejos -- reservaba un MILLÓN de
    // casillas de golpe. Medido en la prueba: el inventario pasaba de 45 a
    // 1.000.000 en una llamada.
    //
    // Ahora se crece como mucho una pantalla más allá de lo que ya hay. Eso
    // basta para que el inventario nunca se llene (cada aporte abre su
    // casilla), pero impide que una lectura suelta dispare la memoria.
    InventorySlot& at(int i) {
        if (i < 0) i = 0;
        if ((size_t)i >= slots.size()) {
            const int MAX_SALTO = SLOTS;      // una pantalla de margen
            const int tope = total() + MAX_SALTO;
            const int hasta = (i < tope) ? i : tope;
            slots.resize((size_t)hasta + 1);
            if (i > hasta) {
                // Se pidió algo absurdamente lejos: se devuelve la última
                // casilla real en vez de reservar hasta ahí.
                return slots.back();
            }
        }
        return slots[(size_t)i];
    }
    const InventorySlot& at(int i) const {
        static InventorySlot vacio;
        if (i < 0 || (size_t)i >= slots.size()) return vacio;
        return slots[(size_t)i];
    }

    // ⭐ Limpiar completamente el inventario (para mundos nuevos)
    void clear() {
        slots.assign((size_t)SLOTS, InventorySlot());
        selectedSlot = 0;
        scroll = 0;
    }

    // ========================================================================
    // RECOGER ALGO: PRIMERO SE ACUMULA, DESPUES SE OCUPA SITIO
    // ========================================================================
    // Lo que se espera de un inventario: si ya llevas 3 piedras y recoges
    // otra, pasas a 4 -- no aparece un "1" en otra casilla.
    //
    // ⚠️ DOS BUGS QUE ESTO CORRIGE, los dos con perdida visible para el
    // jugador:
    //
    //   1. EL HUECO GANABA AL MONTON. El bucle preguntaba `canStack()`, y
    //      `canStack()` dice que SI a un slot VACIO (mira su `isEmpty()`).
    //      Como se recorre de izquierda a derecha, cualquier hueco anterior
    //      al stack se llevaba el item: con un inventario como
    //
    //          [piedra x3] [vacio] [tierra x5]
    //
    //      tirar una piedra y recogerla la metia en el hueco del medio y te
    //      dejaba DOS montones de piedra separados. Ahora se busca primero
    //      un monton del mismo tipo con sitio, y solo si no hay ninguno se
    //      usa un hueco.
    //
    //   2. LO QUE PASABA DEL TOPE SE EVAPORABA. `add()` RECORTA a
    //      MAX_STACK_SIZE sin avisar, asi que recoger 5 sobre un monton de
    //      185 daba 187 y se perdian 3 unidades. Ahora el sobrante sigue
    //      repartiendose por los demas montones y, si hace falta, abre
    //      casillas nuevas -- no se pierde ni una unidad.
    //
    // Devuelve siempre true: el inventario crece, asi que nunca esta lleno.
    // Se conserva el bool porque hay llamadas que lo comprueban.
    bool addItem(BlockType type, int amount = 1) {
        if (amount <= 0) return true;

        int porColocar = amount;

        // --- PASO 1: acumular en los montones que YA son de este tipo ---
        //
        // Se recorren todos, no solo el primero: si el inventario quedo con
        // varios montones del mismo material (por una partida anterior, o
        // porque uno se lleno), se rellenan en orden antes de ocupar sitio
        // nuevo. Es lo que mantiene el inventario compacto con el uso.
        for (int i = 0; i < total() && porColocar > 0; i++) {
            InventorySlot& s = slots[(size_t)i];

            // Ojo al orden: `isEmpty()` primero. Un hueco no es un monton de
            // este tipo, y en este paso solo se acumula.
            if (s.isEmpty()) continue;
            if (s.blockType != type) continue;
            if (isInfiniteStack(s.count)) continue;   // el creativo no se toca
            if (s.count >= MAX_STACK_SIZE) continue;  // ya lleno

            const int cabe = MAX_STACK_SIZE - s.count;
            const int pone = (porColocar < cabe) ? porColocar : cabe;
            s.count += pone;
            porColocar -= pone;
        }

        // --- PASO 2: lo que sobre, a los huecos que ya existan ---
        for (int i = 0; i < total() && porColocar > 0; i++) {
            InventorySlot& s = slots[(size_t)i];
            if (!s.isEmpty()) continue;

            const int pone = (porColocar < MAX_STACK_SIZE) ? porColocar
                                                           : MAX_STACK_SIZE;
            s.blockType  = type;
            s.count      = pone;
            s.vidaMedios = 0;
            porColocar -= pone;
        }

        // --- PASO 3: y si aun queda, el inventario crece ---
        //
        // Aqui es donde el inventario deja de tener fondo: nunca devuelve
        // "lleno". El bucle reparte en montones de MAX_STACK_SIZE, asi que
        // recoger una cantidad enorme de golpe abre las casillas que hagan
        // falta en vez de tirar el resto.
        while (porColocar > 0) {
            const int pone = (porColocar < MAX_STACK_SIZE) ? porColocar
                                                           : MAX_STACK_SIZE;
            slots.push_back(InventorySlot());
            slots.back().blockType  = type;
            slots.back().count      = pone;
            slots.back().vidaMedios = 0;
            porColocar -= pone;
        }

        return true;
    }

    // ============================================================================
    // RECOGER UNA HERRAMIENTA CONSERVANDO SU DESGASTE
    // ============================================================================
    // addItem() APILA por tipo, y para una herramienta eso destruye la
    // durabilidad: dos hachas con desgastes distintos acabarian en el mismo
    // slot, que solo tiene UN vidaMedios. Una de las dos vidas se pierde, y
    // como el slot conserva la del que llego primero, recoger un hacha
    // gastada junto a una nueva las igualaba a las dos.
    //
    // Por eso una herramienta con vida propia NO se apila: se le da su
    // casilla, igual que hacen los juegos del genero. Es lo que permite
    // llevar un hacha a medias y otra entera sin que se mezclen.
    //
    // `vidaMedios` = 0 significa "sin estrenar" (vida completa), que es como
    // entra una recien fabricada.
    void addHerramienta(BlockType type, int vidaMedios) {
        // Un hueco vacio que ya exista se aprovecha antes de crecer.
        for (int i = 0; i < total(); i++) {
            if (slots[(size_t)i].isEmpty()) {
                slots[(size_t)i].blockType  = type;
                slots[(size_t)i].count      = 1;
                slots[(size_t)i].vidaMedios = vidaMedios;
                return;
            }
        }
        slots.push_back(InventorySlot());
        slots.back().blockType  = type;
        slots.back().count      = 1;
        slots.back().vidaMedios = vidaMedios;
    }

    bool removeItem(BlockType type, int amount = 1) {
        for (int i = 0; i < total(); i++) {
            if (slots[i].blockType == type && slots[i].count >= amount) {
                slots[i].remove(amount);
                return true;
            }
        }
        return false;
    }

    BlockType getSelectedBlock() const {
        if (selectedSlot >= 0 && selectedSlot < SLOTS) {
            return slots[selectedSlot].blockType;
        }
        return BLOCK_AIR;
    }

    // ⭐ GASTAR VIDA DE LA HERRAMIENTA QUE SE LLEVA EN LA MANO
    //
    // Devuelve true si la herramienta se ha ROTO con este golpe (vida <= 0),
    // en cuyo caso el slot se vacia: un hacha gastada desaparece, como en
    // cualquier juego del genero.
    //
    // Si en la mano no hay un hacha, no hace nada y devuelve false: romper
    // bloques a mano nunca gasta nada.
    bool gastarHerramienta(int medios) {
        if (selectedSlot < 0 || selectedSlot >= (int)slots.size()) return false;
        InventorySlot& s = slots[selectedSlot];
        if (!esHerramientaGastable(s.blockType) || s.isEmpty()) return false;
        if (medios <= 0) return false;   // ese bloque no la gasta

        // Una herramienta recien hecha entra con la vida a 0 (sin estrenar):
        // la primera vez que se usa se le pone la vida completa, que depende
        // de CUAL sea (el pico aguanta mas que el hacha).
        if (s.vidaMedios <= 0) s.vidaMedios = vidaMaximaHerramienta(s.blockType);

        s.vidaMedios -= medios;
        if (s.vidaMedios <= 0) {
            // Se rompe: desaparece una del stack.
            s.count--;
            s.vidaMedios = 0;
            if (s.count <= 0) {
                s.blockType = BLOCK_AIR;
                s.count = 0;
            }
            return true;
        }
        return false;
    }

    // Vida que le queda a la herramienta de la mano, en PUNTOS (no medios).
    // Devuelve -1 si en la mano no hay una herramienta que se gaste.
    float vidaHerramienta() const {
        if (selectedSlot < 0 || selectedSlot >= (int)slots.size()) return -1.0f;
        const InventorySlot& s = slots[selectedSlot];
        if (!esHerramientaGastable(s.blockType) || s.isEmpty()) return -1.0f;
        const int m = (s.vidaMedios <= 0) ? vidaMaximaHerramienta(s.blockType)
                                          : s.vidaMedios;
        return (float)m * 0.5f;
    }

    // ¿Este objeto es una herramienta que se gasta?
    // Es lo que decide si se le dibuja la barrita de vida debajo.
    static bool esHerramienta(BlockType t) {
        return esHerramientaGastable(t);
    }

    // Vida que le queda a la herramienta de UN slot concreto, de 0 a 1.
    //
    // Devuelve -1 si ese slot no lleva una herramienta, que es la senal de
    // "no dibujes barra aqui".
    //
    // Una herramienta recien fabricada tiene vidaMedios = 0 (sin estrenar) y
    // aqui cuenta como llena: es lo mismo que hace gastarHerramienta al darle
    // la vida completa en el primer uso. Asi la barra sale entera desde que
    // se fabrica, en vez de aparecer vacia hasta el primer golpe.
    //
    // La fraccion se calcula contra la vida maxima de ESA herramienta, asi
    // que la barra del pico (340) y la del martillo (150) se llenan y vacian
    // con su propia escala.
    float vidaFraccionSlot(int i) const {
        if (i < 0 || i >= (int)slots.size()) return -1.0f;
        const InventorySlot& s = slots[i];
        if (s.isEmpty() || !esHerramientaGastable(s.blockType)) return -1.0f;

        const int maxima = vidaMaximaHerramienta(s.blockType);
        if (maxima <= 0) return -1.0f;

        const int m = (s.vidaMedios <= 0) ? maxima : s.vidaMedios;
        float f = (float)m / (float)maxima;
        if (f < 0.0f) f = 0.0f;
        if (f > 1.0f) f = 1.0f;
        return f;
    }

    bool hasSelectedBlock() const {
        if (selectedSlot >= 0 && selectedSlot < SLOTS) {
            return !slots[selectedSlot].isEmpty();
        }
        return false;
    }

    void consumeSelected() {
        if (selectedSlot >= 0 && selectedSlot < SLOTS) {
            slots[selectedSlot].remove(1);
        }
    }

    // ⭐ LO QUE SE LLEVA EN LA MANO SE CONVIERTE EN OTRA COSA, SIN CAERSE.
    // PEDIDO: "que los tazones al agarrar agua no caigan del inventario, que se
    // actualice en la hotbar". Antes el tazon se gastaba y el lleno se soltaba
    // al suelo a los pies del jugador: habia que volver a recogerlo y acababa
    // en otra casilla. Ahora, si en la mano hay UNO, esa misma casilla pasa a
    // tener el nuevo; si hay varios, se gasta uno y el nuevo entra al
    // inventario. En creativo (pila infinita) la pila no se toca.
    // Devuelve false solo si no hubo donde meterlo (quien llama lo suelta).
    bool cambiarSeleccionado(BlockType nuevo) {
        if (selectedSlot < 0 || selectedSlot >= SLOTS) return addItem(nuevo, 1);
        InventorySlot& s = slots[selectedSlot];
        if (s.isEmpty() || isInfiniteStack(s.count)) return addItem(nuevo, 1);
        if (s.count <= 1) {
            s.blockType = nuevo;
            s.count = 1;
            s.vidaMedios = 0;
            return true;
        }
        s.remove(1);
        return addItem(nuevo, 1);
    }
};
