// ============================================================================
// ⭐ SIMULACION -- ESTRUCTURAS QUE CAEN, VIDA DEL MUNDO Y DEL JUGADOR
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// LO QUE ESTA PEGADO CAE JUNTO
// ============================================================================
// Un arbol no es un monton de bloques sueltos: es UNA PIEZA. Si le quitas el
// suelo no se deshace en el aire, se viene abajo entero.
//
// Para saber que forma parte de la pieza se recorre lo que esta CONECTADO
// (un flood fill por las seis caras) partiendo del bloque que se quedo
// colgando. Mientras se recorre se comprueba si ALGO de lo encontrado toca
// suelo firme:
//
//   - si algo lo toca, la estructura esta sujeta y no cae NADA;
//   - si no lo toca nada, se desprende entera.
//
// Eso vale igual para un arbol que para una columna que hayas construido o
// para un puente de piedra: no hay codigo especifico de arboles, solo
// conectividad. Lo que sujeta es el terreno.

// Cuantos bloques como mucho puede tener una pieza. Mas alla de esto se deja
// donde esta: recorrer una montana entera bloque a bloque congelaria el
// frame, y ese caso (tirar medio mundo) no es el que interesa.
constexpr int MAX_BLOQUES_PIEZA = 512;

// ¿Es TERRENO firme, de lo que sujeta una estructura?
//
// La clave del sistema. Sujetan los bloques del suelo -- piedra, tierra,
// arena, minerales -- y NO sujetan las partes de una planta: un tronco no
// puede sostenerse a si mismo, ni una rama sostener al arbol.
//
// Sin esta distincion, un arbol nunca caeria: su tronco se apoyaria en el
// tronco de abajo y el flood fill siempre encontraria "suelo".

// Recorre la estructura conectada a (x,y,z) y la desprende si nada de ella
// esta apoyado en suelo firme.
//
// Devuelve true si se desprendio algo.
bool desprenderEstructura(World& world, int x, int y, int z) {
    if (g_piezasCayendo.size() >= MAX_PIEZAS_CAYENDO) return false;

    const BlockType inicial = world.getBlock(x, y, z);
    if (!puedeCaer(inicial)) return false;

    // El techo de hojas tiene su propia regla de soporte (por los lados, ver
    // revisarTechos). Si el recorrido de estructuras empezara en el, lo daria
    // por suelto en cuanto no tuviera suelo DEBAJO y lo convertiria en items.
    if (esTechoDeHojas(inicial)) return false;

    // --- Flood fill por las seis caras ---
    //
    // ⭐ LAS TRES ESTRUCTURAS SON `static`, Y ESO ES LO QUE EVITA EL TIRON.
    //
    // Antes eran locales, asi que cada bloque roto reservaba y liberaba
    // memoria para hasta 512 posiciones, y esto se llama CINCO veces por
    // rotura (el de arriba y los cuatro de al lado). Eran miles de
    // asignaciones en el mismo frame: justo el pico que se notaba al talar.
    //
    // Siendo static, la memoria se reserva UNA vez en la primera rotura de la
    // partida y se reutiliza siempre. Solo hay que vaciarlas al entrar, que
    // no libera nada.
    //
    // Y `vistos` pasa de std::set a unordered_set: el set ordenaba las
    // posiciones (que no le importan a nadie) y pedia un nodo suelto por
    // cada una. La tabla hash solo comprueba pertenencia, que es lo unico
    // que se necesita.
    static std::vector<Vec3i> encontrados;
    static std::unordered_set<long long> vistos;
    static std::vector<Vec3i> pila;

    encontrados.clear();
    vistos.clear();
    pila.clear();

    // Empaqueta la posicion en un solo entero: mas rapido de comparar y de
    // hashear que una tupla de tres. Con 21 bits por eje cubre de sobra el
    // mundo (+-1.000.000 bloques).
    auto clave = [](int cx, int cy, int cz) -> long long {
        return ((long long)(cx + 1048576) << 42) |
               ((long long)(cy + 1048576) << 21) |
               ((long long)(cz + 1048576));
    };

    pila.push_back(Vec3i(x, y, z));
    vistos.insert(clave(x, y, z));

    bool apoyada = false;

    static const int CARAS[6][3] = {
        { 1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
    };

    while (!pila.empty()) {
        const Vec3i p = pila.back();
        pila.pop_back();

        // Demasiado grande: se deja donde esta.
        if ((int)encontrados.size() >= MAX_BLOQUES_PIEZA) return false;

        encontrados.push_back(p);

        for (int i = 0; i < 6; ++i) {
            const int nx = p.x + CARAS[i][0];
            const int ny = p.y + CARAS[i][1];
            const int nz = p.z + CARAS[i][2];

            if (ny < 0) { apoyada = true; continue; }   // el fondo sujeta
            if (ny >= CHUNK_HEIGHT) continue;

            const BlockType vec = world.getBlock(nx, ny, nz);

            // ⭐ ¿ESTA PEGADA A TERRENO FIRME? PERO SOLO CUENTA POR DEBAJO,
            // Y SOLO SI QUIEN LO TOCA AGUANTA PESO.
            //
            // Antes valia cualquier contacto: si UNA hoja rozaba una ladera o
            // una rama tocaba la pared de al lado, el arbol entero se
            // consideraba sujeto y no caia nunca. Un arbol en pendiente o
            // pegado a una roca era intalable.
            //
            // Dos correcciones:
            //
            //   1. Solo cuenta el contacto POR DEBAJO (ny < p.y). Rozar una
            //      pared de lado no sostiene nada -- un arbol apoyado en un
            //      muro se cae igual.
            //
            //   2. Y solo si el bloque que toca es de los que AGUANTAN PESO.
            //      Las hojas y las ramas no: son follaje, no cimiento. Asi un
            //      arbol medio enterrado en hojarasca o con las ramas metidas
            //      en el suelo se sigue viniendo abajo.
            const bool porDebajo = (ny < p.y);
            const BlockType propio = world.getBlock(p.x, p.y, p.z);
            const bool aguantaPeso =
                // (2026-12-20: TODO el follaje, por su predicado: la lista
                // vieja tenia 4 especies de 15, y la copa de un mezquite que
                // rozara el suelo lo dejaba en pie sin tronco.)
                !(esHojaDeArbol(propio) || isRama(propio) ||
                  esRaiz(propio));

            if (porDebajo && aguantaPeso && esSueloFirme(vec)) {
                apoyada = true;
                continue;
            }

            // Si es parte de la estructura, se sigue por ahi.
            if (!puedeCaer(vec)) continue;

            const long long k = clave(nx, ny, nz);
            if (vistos.count(k)) continue;
            vistos.insert(k);
            pila.push_back(Vec3i(nx, ny, nz));
        }

        if (apoyada) return false;   // ya se sabe que no cae: no seguir
    }

    if (apoyada || encontrados.empty()) return false;

    // ========================================================================
    // ⭐⭐ SE DESPRENDE: LOS BLOQUES DESAPARECEN Y QUEDAN LOS ITEMS
    // ========================================================================
    // Lo que se pidio: al romper el bloque de abajo, el arbol NO se viene
    // abajo como una pieza solida. Los bloques se borran y en su sitio quedan
    // los items sueltos, exactamente como al romper un bloque a mano.
    //
    // QUE HABIA ANTES, Y POR QUE SE CAMBIA
    //
    // Antes se armaba una `Fisica::PiezaCayendo`: la estructura entera bajaba
    // como un solido, se volcaba si era mas alta que ancha, y al aterrizar se
    // RECOLOCABA bloque a bloque en el mundo. Era vistoso, pero tenia una
    // consecuencia que el jugador acaba notando: el arbol talado seguia ahi,
    // ahora tumbado en el suelo, y habia que picarlo entero otra vez.
    //
    // Con items, talar termina en un gesto: rompes el pie y recoges.
    //
    // LO QUE SE SUELTA ES EL DROP REAL DE CADA BLOQUE, no el bloque en si. Asi
    // las hojas sueltan lo que sueltan las hojas (normalmente nada) y el
    // tronco suelta madera, igual que si se hubieran roto uno a uno. Se usa
    // `getBlockDrops`, que es la MISMA funcion que usa el minado -- si manana
    // cambia lo que suelta un tronco, esto cambia solo.
    //
    // LA COLA. Aqui no hay GameState (ver la nota de g_sueltasPendientes), asi
    // que solo se apunta la posicion y el tipo; el bucle principal crea los
    // items. Dos beneficios de paso: el pico de crear cientos de entidades no
    // cae dentro del flood fill, y el tope MAX_SUELTAS_PENDIENTES protege el
    // frame si alguien derriba un bosque.
    //
    // ⭐ EN LOTE: UNA PASADA DE LUZ, NO UNA POR BLOQUE.
    //
    // Cada setBlock suelto recalcula la luz local (~1,1 ms MEDIDO en partida).
    // Un arbol de 150 bloques eran 150 recalculos en el frame del hachazo:
    // del orden de 160 ms con la pantalla parada. En lote se apuntan y se
    // recalcula una vez por chunk al cerrar.
    const bool abroLote = !world.enLote();
    if (abroLote) world.abrirLote();
    for (const Vec3i& p : encontrados) {
        const BlockType t = world.getBlock(p.x, p.y, p.z);

        if (g_sueltasPendientes.size() < MAX_SUELTAS_PENDIENTES) {
            g_sueltasPendientes.push_back({ p.x, p.y, p.z, t });
        }

        world.setBlock(p.x, p.y, p.z, BLOCK_AIR);
    }
    if (abroLote) world.cerrarLote();

    // Se consume la direccion del golpe: ya no la usa nadie para volcar, pero
    // dejarla puesta haria que el SIGUIENTE desprendimiento heredara un rumbo
    // que no le corresponde.
    g_golpeDirX = 0;
    g_golpeDirZ = 0;

    return true;
}

// Mira si lo que hay alrededor se ha quedado sin soporte. Se llama despues
// de romper o mover algo.
// ============================================================================
// ¿ESTA HOJA SIGUE UNIDA A UN TRONCO?
// ============================================================================
// Busca un tronco partiendo de la hoja y avanzando SOLO por hojas, hasta
// HOJA_ALCANCE pasos. Es una anchura primero (BFS) acotada: en cuanto
// encuentra madera, corta y devuelve true.
//
// POR QUE BFS Y NO PROFUNDIDAD: se quiere la distancia MAS CORTA. Con
// profundidad primero, una rama larga de hojas podria gastar los 4 pasos
// alejandose y dar por muerta una hoja que tenia el tronco al lado.
//
// El coste esta acotado por construccion: como mucho se visitan las celdas a
// distancia &lt;= 4, que son 129 en el peor caso, y en la practica muchas menos
// porque solo se avanza por hojas.
bool hojaTieneSoporte(World& world, int x, int y, int z) {
    // Se reutilizan entre llamadas para no pedir memoria en cada hoja: esto
    // se llama una vez por hoja de la copa. Mismo motivo que en
    // desprenderEstructura.
    static std::vector<Vec3i> frente;
    static std::vector<Vec3i> siguiente;
    static std::unordered_set<long long> vistos;

    frente.clear();
    siguiente.clear();
    vistos.clear();

    auto clave = [](int cx, int cy, int cz) -> long long {
        return ((long long)(cx + 1048576) << 42) |
               ((long long)(cy + 1048576) << 21) |
               ((long long)(cz + 1048576));
    };

    frente.push_back(Vec3i(x, y, z));
    vistos.insert(clave(x, y, z));

    static const int CARAS[6][3] = {
        { 1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
    };

    for (int paso = 0; paso < HOJA_ALCANCE; ++paso) {
        siguiente.clear();

        for (const Vec3i& p : frente) {
            for (int i = 0; i < 6; ++i) {
                const int nx = p.x + CARAS[i][0];
                const int ny = p.y + CARAS[i][1];
                const int nz = p.z + CARAS[i][2];
                if (ny < 0 || ny >= CHUNK_HEIGHT) continue;

                const long long k = clave(nx, ny, nz);
                if (vistos.count(k)) continue;

                const BlockType vec = world.getBlock(nx, ny, nz);

                // TRONCO: la hoja esta viva. No hay mas que buscar.
                if (esTroncoDeArbol(vec)) return true;

                // Solo se sigue por hojas. Las ramas NO conducen: una rama
                // suelta, sin tronco, tampoco sostiene una copa.
                if (!esHojaDeArbol(vec)) continue;

                vistos.insert(k);
                siguiente.push_back(Vec3i(nx, ny, nz));
            }
        }

        if (siguiente.empty()) break;   // no queda hoja por donde seguir
        frente.swap(siguiente);
    }

    return false;
}

// Apunta una hoja para que se pudra, si no lo estaba ya.
//
// El plazo sale de un hash de la POSICION, no de un contador ni del azar: asi
// dos hojas vecinas caen en momentos distintos (la copa se deshace en
// cascada, no de golpe) y ademas la misma hoja tarda siempre lo mismo, que es
// lo que hace el efecto reproducible.
void apuntarHojaPudriendose(int x, int y, int z) {
    if (g_hojasPudriendose.size() >= MAX_HOJAS_PUDRIENDOSE) return;

    for (const HojaPudriendose& h : g_hojasPudriendose)
        if (h.x == x && h.y == y && h.z == z) return;   // ya estaba

    unsigned s = (unsigned)(x * 73856093) ^ (unsigned)(y * 19349663) ^
                 (unsigned)(z * 83492791);
    s ^= s >> 13; s *= 1274126177u; s ^= s >> 16;

    const double t = (double)(s % 1000u) / 1000.0;      // 0..1
    const double plazo = HOJA_PUDRIR_MIN +
                         t * (HOJA_PUDRIR_MAX - HOJA_PUDRIR_MIN);

    g_hojasPudriendose.push_back({ x, y, z, g_tiempoJugadoSegundos, plazo });
}

// Revisa las hojas de alrededor de un punto y apunta las que se han quedado
// sin tronco.
//
// El radio es HOJA_ALCANCE + 1: una hoja a 5 de distancia podia estar
// sostenida por una cadena que pasaba justo por el bloque que se acaba de
// romper, asi que tambien hay que mirarla.
void revisarHojasSueltas(World& world, int x, int y, int z) {
    // PEDIDO: "elimina lo de que los bloques de hojas de arboles desaparezcan".
    // Las hojas que se quedan sin tronco cerca ya no se apuntan para pudrirse:
    // se quedan donde estan hasta que alguien las rompa. (Talar un arbol sigue
    // tumbandolo entero: eso lo hace desprenderEstructura, no esto.)
    (void)world; (void)x; (void)y; (void)z;
    return;
    constexpr int R = HOJA_ALCANCE + 1;

    for (int dx = -R; dx <= R; ++dx)
        for (int dy = -R; dy <= R; ++dy)
            for (int dz = -R; dz <= R; ++dz) {
                const int hx = x + dx, hy = y + dy, hz = z + dz;
                if (hy < 0 || hy >= CHUNK_HEIGHT) continue;

                if (!esHojaDeArbol(world.getBlock(hx, hy, hz))) continue;
                if (hojaTieneSoporte(world, hx, hy, hz)) continue;

                apuntarHojaPudriendose(hx, hy, hz);
            }
}

// ============================================================================
// ⭐ APUNTAR UNA CELDA PARA LA REVISION GRANULAR
// ============================================================================
// No mira nada: solo anota. La comprobacion se hace al procesar, porque entre
// el apunte y el proceso el mundo puede haber cambiado.
void apuntarGranular(int x, int y, int z) {
    if (y < 0 || y >= CHUNK_HEIGHT) return;
    if (g_granularesPendientes.size() >= MAX_GRANULARES_PENDIENTES) return;
    g_granularesPendientes.push_back({ x, y, z });
}

// ============================================================================
// ⭐ LA ARENA QUE SE QUEDA SIN SUELO
// ============================================================================
// Caida POR COLUMNA, al estilo de Minecraft: cada celda mira UNICAMENTE la de
// abajo. Sin flood fill, sin arrastrar vecinos.
//
// La cascada sale sola y no hace falta recorrer la columna entera: cuando un
// grano se va de su celda, se apunta la de ENCIMA. Asi la duna se desmorona de
// abajo hacia arriba, un grano por vuelta, repartido entre frames.
void actualizarGranulares(GameState* state) {
    if (g_granularesPendientes.empty()) return;

    World& world = state->world;
    int hechas = 0;

    while (hechas < MAX_GRANULARES_POR_FRAME && !g_granularesPendientes.empty()) {
        const RevisionGranular r = g_granularesPendientes.back();
        g_granularesPendientes.pop_back();
        ++hechas;

        const BlockType aqui = world.getBlock(r.x, r.y, r.z);
        if (!Fisica::esGranular(aqui)) continue;

        // El fondo del mundo no se cae.
        if (r.y <= 0) continue;

        // ¿Que hay debajo? Solo cae si el hueco es aire o liquido: cualquier
        // otra cosa --roca, tierra, un tablon, otro grano-- lo sostiene.
        const BlockType debajo = world.getBlock(r.x, r.y - 1, r.z);
        const bool hueco = (debajo == BLOCK_AIR) || esAguaCualquiera(debajo) ||
                           (debajo == BLOCK_LAVA);
        if (!hueco) continue;

        // ⚠️ TOPE DE BLOQUES EN EL AIRE.
        //
        // Si no cabe uno mas, la celda se deja COMO ESTA y se vuelve a apuntar
        // para el frame siguiente. Descartarla sin mas dejaria arena flotando
        // de forma permanente, que es justo lo que este sistema evita.
        if (g_bloquesCayendo.size() >= MAX_BLOQUES_CAYENDO) {
            apuntarGranular(r.x, r.y, r.z);
            break;
        }

        // Sale de su celda y empieza a caer con fisica real (la misma que usan
        // los bloques desprendidos: gravedad 9.80665 y arrastre por densidad).
        world.setBlock(r.x, r.y, r.z, BLOCK_AIR);
        g_bloquesCayendo.emplace_back(r.x, r.y, r.z, aqui);

        // Y el de encima se queda sin suelo: ahi sigue la cascada.
        apuntarGranular(r.x, r.y + 1, r.z);
    }
}

// ============================================================================
// ⭐⭐ ¿QUE AGARRA UN TECHO DE HOJAS?
// ============================================================================
// Lo que hace de pared o de poste: cualquier bloque solido. Incluidos los
// troncos -- un tejado sobre postes de madera es la construccion mas basica
// que hay, y aqui el tronco lo ha puesto el jugador.
//
// No agarran el follaje (una hoja no es una viga), las plantas que se dibujan
// como sprite, ni otro techo: el techo de al lado es parte del MISMO tejado, y
// lo recorre `Fisica::techoSostenidoCon`, no cuenta como apoyo por si solo.
bool sujetaTecho(BlockType v) {
    if (esTechoDeHojas(v)) return false;
    if (esHojaDeArbol(v))  return false;
    if (isCrossSprite(v))  return false;
    return isBlockSolid(v);
}

// ¿Sigue agarrado el techo de (x,y,z)? Si no, `grupo` trae el tejado entero
// que se ha quedado en el aire.
bool techoSostenido(World& world, int x, int y, int z,
                    std::vector<Fisica::CeldaTecho>& grupo) {
    return Fisica::techoSostenidoCon(
        [&](int cx, int cy, int cz) { return world.getBlock(cx, cy, cz); },
        sujetaTecho, x, y, z, grupo);
}

// ============================================================================
// ⭐⭐ EL TEJADO QUE SE QUEDA SIN PAREDES SE CAE
// ============================================================================
// Se llama al romper algo. Mira los seis vecinos: si alguno es techo y su
// tejado ya no toca ninguna pared, el tejado ENTERO cae con la gravedad real
// de los bloques sueltos (la misma de la arena: 9.80665 y arrastre por
// densidad). Al aterrizar se recoloca como bloque, no como item -- es un
// techo que se desploma, no uno que se rompe.
void revisarTechos(World& world, int x, int y, int z) {
    static const int CARAS[6][3] = {
        { 1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}
    };
    std::vector<Fisica::CeldaTecho> grupo;

    for (const auto& d : CARAS) {
        const int nx = x + d[0], ny = y + d[1], nz = z + d[2];
        if (ny < 0 || ny >= CHUNK_HEIGHT) continue;

        // Ya pudo caer con el grupo de una cara anterior: entonces aqui hay
        // aire y esTechoDeHojas corta.
        if (!esTechoDeHojas(world.getBlock(nx, ny, nz))) continue;
        if (techoSostenido(world, nx, ny, nz, grupo)) continue;

        for (const Fisica::CeldaTecho& c : grupo) {
            // Sin sitio en la lista de bloques en el aire, el resto del tejado
            // se queda puesto. La proxima rotura cercana lo vuelve a mirar.
            if (g_bloquesCayendo.size() >= MAX_BLOQUES_CAYENDO) return;

            const BlockType t = world.getBlock(c.x, c.y, c.z);
            world.setBlock(c.x, c.y, c.z, BLOCK_AIR);
            g_bloquesCayendo.emplace_back(c.x, c.y, c.z, t);

            // La arena que hubiera encima del tejado se queda sin suelo.
            apuntarGranular(c.x, c.y + 1, c.z);
        }
    }
}

void revisarSoporte(World& world, int x, int y, int z) {
    // ⭐ EL TECHO DE HOJAS, POR SU CUENTA.
    //
    // Va primero y con su propia regla (ver revisarTechos): se sostiene por
    // los lados, no por debajo como las estructuras.
    revisarTechos(world, x, y, z);

    // ⭐ LO GRANULAR, ANTES QUE NADA.
    //
    // La arena de encima cae SIEMPRE que se le quita el suelo, sea natural o
    // puesta por el jugador, y no depende del flood fill de estructuras: para
    // el fill la arena sigue siendo terreno (no lo arrastra), y aqui es un
    // arido suelto que se desmorona. Ver Fisica::esGranular.
    //
    // Se apuntan los cinco vecinos que pueden haberse quedado sin apoyo: el de
    // encima --el caso normal-- y los cuatro de al lado, que cubren el caso de
    // picar en horizontal dentro de una duna.
    apuntarGranular(x, y + 1, z);
    apuntarGranular(x + 1, y, z);
    apuntarGranular(x - 1, y, z);
    apuntarGranular(x, y, z + 1);
    apuntarGranular(x, y, z - 1);

    // El de encima, que es el candidato mas probable.
    if (y + 1 < CHUNK_HEIGHT) desprenderEstructura(world, x, y + 1, z);

    // Y los cuatro de al lado, por si eran parte de un saliente.
    static const int LADOS[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
    for (int i = 0; i < 4; ++i)
        desprenderEstructura(world, x + LADOS[i][0], y, z + LADOS[i][1]);

    // Y las hojas que se hayan quedado colgadas de nada.
    revisarHojasSueltas(world, x, y, z);
}

// Avanza la caida de todos los bloques en el aire.
// ============================================================================
// AVANZAR LAS ESTRUCTURAS QUE CAEN
// ============================================================================
// La pieza entera baja con UNA sola velocidad, calculada con la masa y el
// area de todo el conjunto (ver aceleracionPieza en FisicaCaida.h).
//
// Al aterrizar se recoloca BLOQUE A BLOQUE: cada uno busca su celda y, si
// esta ocupada, sube hasta encontrar hueco. Asi la estructura se adapta al
// relieve en vez de incrustarse en el.
void actualizarPiezasCayendo(GameState* state, float deltaTime) {
    if (g_piezasCayendo.empty()) return;
    if (deltaTime <= 0.0f || deltaTime > 0.5f) return;

    World& world = state->world;

    for (size_t i = 0; i < g_piezasCayendo.size(); ) {
        Fisica::PiezaCayendo& pz = g_piezasCayendo[i];

        // ====================================================================
        // ⭐ EL ARBOL QUE SE VIENE ABAJO
        // ====================================================================
        // No baja recto: gira sobre su pie como una bisagra, igual que un
        // arbol talado de verdad. El pie NO se mueve; lo que describe el arco
        // es la copa.
        //
        // Cuando llega a la horizontal, se planta tumbado en el suelo.
        if (pz.vuelca) {
            // La velocidad angular la lleva guardada en `velocidad`, que en
            // este caso son radianes/s en vez de bloques/s.
            pz.velocidad += Fisica::aceleracionVuelco(pz.alturaBloques,
                                                      pz.angulo) * deltaTime;
            pz.angulo += pz.velocidad * deltaTime;

            // 90 grados: ya esta tumbado del todo.
            if (pz.angulo < 1.5708f) { ++i; continue; }

            pz.angulo = 1.5708f;

            // --- SE PLANTA TUMBADO ---
            //
            // Cada bloque pasa de su altura a una distancia horizontal: lo
            // que estaba a 8 de alto acaba a 8 bloques de distancia en la
            // direccion del vuelco. Es girar 90 grados sobre el pie.
            const int baseX = (int)floorf(pz.x);
            const int baseY = (int)floorf(pz.y);
            const int baseZ = (int)floorf(pz.z);

            int colocados = 0;

            // ⭐ LA ALTURA DE CADA COLUMNA SE CALCULA UNA SOLA VEZ
            //
            // AQUI ESTABA EL CONGELAMIENTO. Antes cada bloque buscaba su
            // suelo recorriendo la columna entera, hasta 256 llamadas a
            // getBlock -- y cada una hace dos floor y una busqueda en
            // std::map. Con un arbol de 200 bloques eran unas 50.000
            // busquedas de mapa EN UN SOLO FRAME. De ahi el tiron.
            //
            // Dos arreglos:
            //
            //   1. La busqueda se ACOTA a 24 bloques arriba y abajo del
            //      punto de partida. Un arbol no cae en un pozo de 200 de
            //      hondo; si no hay suelo cerca, ese bloque se descarta.
            //
            //   2. Y el resultado se GUARDA por columna. Un tronco tumbado
            //      apila varios bloques en la misma (x,z), y todos comparten
            //      la misma altura de suelo: se calcula para el primero y los
            //      demas la leen.
            //
            // Un arbol de 200 bloques ocupa ~30 columnas, asi que se pasa de
            // ~50.000 consultas a poco mas de 700.
            static std::unordered_map<long long, int> alturaColumna;
            alturaColumna.clear();

            // Un solo recalculo de luz para todo el arbol, no uno por bloque.
            world.abrirLote();

            for (const auto& b : pz.bloques) {
                // El giro: la altura (dy) se convierte en avance horizontal,
                // y lo que sobresalia a los lados se queda donde estaba.
                const int avance = b.dy;
                const int cx = baseX + b.dx + pz.volcarX * avance;
                const int cz = baseZ + b.dz + pz.volcarZ * avance;

                const long long clave = ((long long)(cx + 1048576) << 21) |
                                        (long long)(cz + 1048576);

                int cy;
                auto it = alturaColumna.find(clave);
                if (it != alturaColumna.end()) {
                    // Ya se sabe donde esta el suelo de esta columna: los
                    // bloques se van apilando uno sobre otro.
                    cy = it->second;
                } else {
                    // Primera vez en esta columna: buscar el suelo, pero solo
                    // en un margen razonable.
                    constexpr int MARGEN = 24;
                    const int minY = (baseY - MARGEN > 0) ? baseY - MARGEN : 0;
                    const int maxY = (baseY + MARGEN < CHUNK_HEIGHT - 1)
                                   ? baseY + MARGEN : CHUNK_HEIGHT - 1;

                    int suelo = baseY;
                    while (suelo > minY &&
                           world.getBlock(cx, suelo - 1, cz) == BLOCK_AIR)
                        --suelo;
                    while (suelo < maxY &&
                           world.getBlock(cx, suelo, cz) != BLOCK_AIR)
                        ++suelo;
                    cy = suelo;
                }

                if (cy < 0 || cy >= CHUNK_HEIGHT) continue;

                // ============================================================
                // ⭐ EL ARBOL APLASTA LO QUE PILLA DEBAJO
                // ============================================================
                // Antes esto era `if (... != BLOCK_AIR) continue;`: si en la
                // celda habia CUALQUIER cosa, el bloque del arbol se
                // DESCARTABA. Es decir, talar un pino sobre un maguey no
                // aplastaba el maguey: hacia desaparecer medio arbol sin
                // dejar rastro, que es lo contrario de lo que se espera.
                //
                // Ahora un tronco que se viene abajo revienta lo blando --
                // maguey, nopal, biznaga, hierba, capas sueltas de tierra --
                // y ocupa su sitio, como haria de verdad.
                //
                // Lo que NO aplasta (ver aplastablePorArbol en FisicaCaida.h):
                // el terreno firme y la roca (se apoya encima, no perfora el
                // suelo), las piezas del propio arbol, y el agua.
                //
                // ⚠️ SOLO LA CELDA QUE OCUPA, NI UNA MAS.
                //
                // Un maguey de tres celdas de alto pierde EXACTAMENTE la que
                // el tronco viene a ocupar; las de abajo siguen en pie. No se
                // borra la planta entera ni se propaga hacia abajo: el arbol
                // pesa sobre donde cae, no sobre toda la columna.
                const BlockType enCelda = world.getBlock(cx, cy, cz);

                // ============================================================
                // ⭐ LA HOJA NO ROMPE NADA: SE POSA
                // ============================================================
                // Una acicula pesa gramos. Que el TRONCO aplaste un maguey al
                // caerle encima es fisica; que lo haga el follaje que lo
                // acompaña, no -- una copa que roza una planta al derrumbarse
                // no la revienta, se le queda encima.
                //
                // Asi que la hoja tiene su propia regla, mas estricta que la
                // del tronco: solo entra si la celda esta VACIA. Si hay algo,
                // se descarta en vez de destruirlo.
                //
                // Y con eso se cumple lo pedido de una sola vez: la hoja que
                // cae no rompe niveles ni bloques, y tampoco se queda flotando
                // -- porque la altura `cy` ya viene de bajar hasta topar con
                // suelo, asi que se posa PEGADA a lo que haya debajo.
                if (Acicula::esAciculaOcote(b.tipo) || esHojaDeArbol(b.tipo)) {
                    if (enCelda != BLOCK_AIR) continue;
                } else if (enCelda != BLOCK_AIR &&
                           !Fisica::aplastablePorArbol(enCelda)) {
                    continue;
                }

                world.setBlock(cx, cy, cz, b.tipo);
                ++colocados;

                // La proxima pieza de esta columna se apoya encima de esta.
                alturaColumna[clave] = cy + 1;
            }

            world.cerrarLote();

            if (colocados > 0) {
                state->particles.spawnBlockBreakParticles(
                    Vec3((float)baseX + 0.5f, (float)baseY + 0.5f,
                         (float)baseZ + 0.5f),
                    pz.bloques[0].tipo);
            }

            g_piezasCayendo[i] = std::move(g_piezasCayendo.back());
            g_piezasCayendo.pop_back();
            continue;
        }

        pz.velocidad += Fisica::aceleracionPieza(pz.masaTotal, pz.areaTotal,
                                                 pz.velocidad) * deltaTime;

        const float nuevaY = pz.y - pz.velocidad * deltaTime;
        const int desplazado = (int)floorf(nuevaY) - (int)floorf(pz.y);

        // ¿Choca algo de la pieza al bajar? Se prueba la posicion nueva
        // completa: basta con que UN bloque tope para que pare toda.
        bool choca = false;
        if (desplazado != 0 || nuevaY < 0.0f) {
            for (const auto& b : pz.bloques) {
                const int cx = (int)floorf(pz.x) + b.dx;
                const int cy = (int)floorf(nuevaY) + b.dy;
                const int cz = (int)floorf(pz.z) + b.dz;

                if (cy < 0) { choca = true; break; }

                const BlockType enDestino = world.getBlock(cx, cy, cz);
                if (enDestino != BLOCK_AIR && enDestino != BLOCK_WATER &&
                    enDestino != BLOCK_LAVA) {
                    choca = true;
                    break;
                }
            }
        }

        if (!choca) {
            pz.y = nuevaY;
            ++i;
            continue;
        }

        // --- ATERRIZAJE: cada bloque busca su sitio ---
        //
        // Se colocan de ABAJO ARRIBA. Es importante: si se hiciera al reves,
        // un bloque de arriba ocuparia la celda que necesita el de abajo y
        // la estructura se desarmaria.
        std::vector<const Fisica::PiezaCayendo::Pieza*> orden;
        orden.reserve(pz.bloques.size());
        for (const auto& b : pz.bloques) orden.push_back(&b);
        std::sort(orden.begin(), orden.end(),
                  [](const Fisica::PiezaCayendo::Pieza* a,
                     const Fisica::PiezaCayendo::Pieza* b) {
                      return a->dy < b->dy;
                  });

        const int baseX = (int)floorf(pz.x);
        const int baseY = (int)floorf(pz.y);
        const int baseZ = (int)floorf(pz.z);

        int colocados = 0;
        world.abrirLote();

        // ====================================================================
        // ⭐⭐ NADA SE MATERIALIZA DENTRO DEL JUGADOR
        // ====================================================================
        // ESTA ERA LA SOFOCACION.
        //
        // `placeBlock` ya comprueba que el bloque no se ponga dentro del
        // jugador -- esa parte estaba bien. Pero un bloque que CAE no pasa por
        // ahi: aterriza y hace `world.setBlock` sin preguntarle a nadie. Si el
        // jugador estaba en esa celda, se quedaba dentro de la piedra.
        //
        // El caso tipico era justo el pilar: colocas un bloque en el aire, se
        // desprende, tu caes con el, y al tocar suelo el bloque se recoloca en
        // la celda que ocupas.
        //
        // La caja del jugador se calcula UNA vez, fuera del bucle: se consulta
        // por cada bloque de la pieza y no cambia entre ellos.
        const Render::CajaJugador cajaJug = Render::cajaDelJugador(
            state->player.position.x, state->player.position.y,
            state->player.position.z,
            state->player.WIDTH, state->player.HEIGHT);

        auto pisaAlJugador = [&](int cx, int cy, int cz) {
            return Render::celdaPisaAlJugador(cx, cy, cz, cajaJug);
        };

        for (const auto* b : orden) {
            int cx = baseX + b->dx;
            int cy = baseY + b->dy;
            int cz = baseZ + b->dz;

            if (cy < 0) cy = 0;

            // Si su celda esta ocupada, sube hasta encontrar hueco. Es lo que
            // hace que la estructura se pose sobre un relieve irregular en
            // vez de meterse dentro de el.
            //
            // ⭐ Y EL JUGADOR CUENTA COMO OCUPADA. Asi el bloque le pasa por
            // ENCIMA en vez de dentro: es el mismo mecanismo que ya salvaba el
            // relieve irregular, aplicado a una celda que esta "ocupada" por
            // una persona. Si no cabe arriba, el `continue` de abajo lo
            // descarta -- mejor perder un bloque que enterrar al jugador.
            int intentos = 0;
            while (intentos < 8 && cy < CHUNK_HEIGHT &&
                   (world.getBlock(cx, cy, cz) != BLOCK_AIR ||
                    pisaAlJugador(cx, cy, cz))) {
                ++cy; ++intentos;
            }

            // Si tras subir sigue encima del jugador, no se coloca.
            if (pisaAlJugador(cx, cy, cz)) continue;

            if (cy >= CHUNK_HEIGHT || world.getBlock(cx, cy, cz) != BLOCK_AIR)
                continue;

            // ================================================================
            // ⭐ SE ACOPLA AL NIVEL QUE HAYA DEBAJO, NO SE QUEDA FLOTANDO
            // ================================================================
            // El terreno de este motor no va de celda en celda: una celda
            // puede tener una CAPA de 1 a 7 octavos de alto. Al posarse justo
            // encima de una capa asi, plantar el bloque en la celda de arriba
            // dejaba a la vista el hueco que la capa no llena -- hasta 14 px
            // de aire entre el suelo y lo que acaba de caer.
            //
            //     ANTES                      AHORA
            //     ┌────────────┐             ┌────────────┐
            //     │ ▓▓ CAIDO ▓▓│  <- flota   │            │
            //     ├────────────┤             ├────────────┤
            //     │            │  <- hueco   │ ▓▓ CAIDO ▓▓│  <- pegado
            //     ├─ ─ ─ ─ ─ ─ ┤             ├─ ─ ─ ─ ─ ─ ┤
            //     │███ CAPA ███│             │███ CAPA ███│
            //     └────────────┘             └────────────┘
            //
            // Es el mismo criterio que ya usa placeBlock al colocar a mano
            // (ver "MATERIAL DISTINTO: SE QUEDA EN LA MISMA CELDA"): lo que
            // cae se mete en la MISMA celda que la capa, empezando justo
            // donde ella acaba. Asi no queda hueco y no puede flotar.
            //
            // Solo aplica a la primera fila de la pieza (dy == 0): es la que
            // toca el suelo. Las de arriba se apilan sobre ella con normalidad.
            bool acoplado = false;
            if (b->dy == 0 && cy > 0) {
                const BlockType debajo = world.getBlock(cx, cy - 1, cz);

                if (esNivelParcial(debajo)) {
                    // ========================================================
                    // ⭐⭐ UNA SOLA ARITMETICA PARA TODO LO QUE SE JUNTA
                    // ========================================================
                    // PEDIDO: "que los bloques enteros puedan juntarse con
                    // cualquier nivel o desnivel de bloques sin problemas".
                    //
                    // Aqui habia una COPIA de la cuenta de `fusionarNiveles`,
                    // escrita a mano, y le faltaban dos casos:
                    //
                    //   1. MISMO MATERIAL con suma > 8 (p. ej. una capa de 5/8
                    //      y un bloque entero): el `if (suma <= 8)` fallaba, no
                    //      se acoplaba nada y la pieza se quedaba FLOTANDO
                    //      encima. Con un entero cayendo eso pasaba siempre que
                    //      la capa tuviera 1/8 o mas -- o sea, casi siempre.
                    //
                    //   2. MATERIAL DISTINTO: `mixto()` llena la celda de suelo
                    //      a techo sin mirar cuanto cae, asi que una capa de
                    //      3/8 mas un entero (11/8) se quedaba en 8/8 y se
                    //      PERDIAN 3 octavos. La materia desaparecia.
                    //
                    // `fusionarNiveles` ya resuelve los dos --y el sobrante
                    // sube con SU material-- asi que se llama a ella en vez de
                    // mantener dos versiones de la misma regla, que es como
                    // acaban divergiendo.
                    const Fusion fus = fusionarNiveles(b->tipo, debajo);

                    if (fus.tipo == ResultadoFusion::FUSIONADOS) {
                        world.setBlock(cx, cy - 1, cz, fus.resultado);
                        ++colocados;
                        acoplado = true;

                        // Lo que no cupo se queda en la celda de la pieza, que
                        // es justo la de encima. Asi la columna crece sin
                        // perder ni un octavo.
                        if (fus.sobrante != BLOCK_AIR) {
                            world.setBlock(cx, cy, cz, fus.sobrante);
                        }
                    }
                }
            }

            if (!acoplado) {
                world.setBlock(cx, cy, cz, b->tipo);
                ++colocados;
            }
        }

        world.cerrarLote();

        // Ruido y polvo del golpe, una vez por pieza y no por bloque.
        if (colocados > 0) {
            state->particles.spawnBlockBreakParticles(
                Vec3((float)baseX + 0.5f, (float)baseY + 0.5f,
                     (float)baseZ + 0.5f),
                pz.bloques[0].tipo);
        }

        g_piezasCayendo[i] = std::move(g_piezasCayendo.back());
        g_piezasCayendo.pop_back();
    }
}

void actualizarBloquesCayendo(GameState* state, float deltaTime) {
    if (g_bloquesCayendo.empty()) return;
    if (deltaTime <= 0.0f || deltaTime > 0.5f) return;   // frame raro: saltar

    World& world = state->world;

    for (size_t i = 0; i < g_bloquesCayendo.size(); ) {
        Fisica::BloqueCayendo& b = g_bloquesCayendo[i];

        // ⭐ AQUI ESTA LA FISICA: aceleracion real segun el material.
        //
        // La gravedad es la misma para todos (9.80665); lo que cambia entre
        // materiales es cuanto los frena el aire, que depende de su masa.
        b.velocidad += Fisica::aceleracionCaida(b.tipo, b.velocidad) * deltaTime;
        // ⭐ EL OCEANO: el bloque que se hunde en el mar se lo lleva la ola de
        // lado (menos cuanto mas hondo); nunca a traves de algo macizo.
        {
            Oceano::Agua a;
            if (oceanoAguaEn((double)b.x + 0.5, (double)b.z + 0.5, a) && b.y < a.superficie) {
                const float k = 0.45f * std::exp(-(a.superficie - b.y) / 3.0f) * deltaTime;
                const float nx = b.x + a.vx * k, nz = b.z + a.vz * k;
                const int iy = (int)floorf(b.y);
                if (!isBlockSolid(world.getBlock((int)floorf(nx), iy, (int)floorf(b.z)))) b.x = nx;
                if (!isBlockSolid(world.getBlock((int)floorf(b.x), iy, (int)floorf(nz)))) b.z = nz;
            }
        }

        const float nuevaY = b.y - b.velocidad * deltaTime;

        // ¿Ha llegado al suelo? Se mira la celda bajo la posicion nueva.
        const int celdaX = (int)floorf(b.x);
        const int celdaZ = (int)floorf(b.z);
        const int celdaAbajo = (int)floorf(nuevaY);

        bool aterriza = false;
        int destinoY = celdaAbajo;

        if (celdaAbajo < 0) {
            // Se salio por el fondo del mundo: se pierde.
            g_bloquesCayendo[i] = g_bloquesCayendo.back();
            g_bloquesCayendo.pop_back();
            continue;
        }

        const BlockType enDestino = world.getBlock(celdaX, celdaAbajo, celdaZ);
        // ⭐ EL CHAPUZON DEL BLOQUE QUE CAE (Chapuzon.h): un bloque entero de
        // 60 cm, con su masa de verdad (granito 572 kg, nieve 21 kg). Y dentro
        // del agua, el agua lo frena (arrastre ~800 veces el del aire).
        if (esAguaCualquiera(enDestino)) {
            const int celdaAntes = (int)floorf(b.y);
            if (celdaAntes != celdaAbajo && !esAguaCualquiera(world.getBlock(celdaX, celdaAntes, celdaZ)))
                chapuzonEn(b.x + 0.5f, (float)celdaAbajo + 0.5f, b.z + 0.5f,
                           Chapuzon::Cuerpo{ Fisica::densidadDe(b.tipo), Fisica::masaDe(b.tipo) },
                           b.velocidad * Fisica::LADO_M);
            const float tope = Fisica::densidadDe(b.tipo) > 1000.0f ? 4.0f : 1.0f;     // bloques/s dentro del agua
            if (b.velocidad > tope) b.velocidad = tope + (b.velocidad - tope) * std::exp(-6.0f * deltaTime);
        }
        if (enDestino != BLOCK_AIR && enDestino != BLOCK_WATER &&
            enDestino != BLOCK_LAVA) {
            // Choca: se queda en la celda de encima.
            aterriza = true;
            destinoY = celdaAbajo + 1;
        }
        // ⭐ UN NIVEL QUE CAE EN AGUA TAMBIEN SE PARA AHI.
        //
        // Antes el agua no contaba como destino, asi que un nivel de tierra la
        // ATRAVESABA y seguia cayendo hasta topar con roca. Lo que se pidio es
        // que la desplace y ocupe su sitio, y para eso hay que detenerlo en la
        // celda del agua -- la fusion de mas abajo hace el resto.
        else if (esNivelParcial(b.tipo) && esAguaCualquiera(enDestino)) {
            aterriza = true;
            destinoY = celdaAbajo;
        }

        if (aterriza) {
            // ================================================================
            // ⭐ SI CAE UN NIVEL SOBRE OTRO, SE JUNTAN
            // ================================================================
            // Antes esto no existia: la celda de abajo contaba como "ocupada",
            // el nivel que caia se colocaba en la de ARRIBA --flotando sobre
            // media celda vacia-- y si no habia hueco en tres intentos se
            // BORRABA.
            //
            // Ahora se suman las alturas (ver fusionarNiveles en BlockType.h):
            // un nivel 1 sobre un nivel 1 da un nivel 2, con la textura del
            // que ya estaba. Y si el destino es agua, el solido la desplaza
            // en vez de sumarse con ella.
            //
            // Vale para CUALQUIER par de materiales y cualquier combinacion de
            // niveles: es aritmetica sobre las alturas, no una tabla de casos.
            {
                const BlockType debajo =
                    world.getBlock(celdaX, celdaAbajo, celdaZ);
                const Fusion fus = fusionarNiveles(b.tipo, debajo);

                if (fus.tipo != ResultadoFusion::NO_FUSIONA) {
                    // El agua que tapa se va: las vecinas se recalculan.
                    if (fus.tipo == ResultadoFusion::SOLO_EL_QUE_CAE &&
                        esAguaCualquiera(debajo))
                        world.notifyWaterRemoved(celdaX, celdaAbajo, celdaZ);

                    world.setBlock(celdaX, celdaAbajo, celdaZ, fus.resultado);

                    // Lo que no cupo sube a la celda de encima.
                    //
                    // ⭐ Salvo que ahi este el jugador: esa celda es
                    // justamente donde estan sus pies si se cayo un nivel
                    // debajo de el, y meterle el sobrante lo sofocaria. Se
                    // pierde el sobrante antes que enterrarlo.
                    const int cyArr = celdaAbajo + 1;
                    const bool sobreJugador = Render::celdaPisaAlJugador(
                        celdaX, cyArr, celdaZ,
                        Render::cajaDelJugador(
                            state->player.position.x, state->player.position.y,
                            state->player.position.z,
                            state->player.WIDTH, state->player.HEIGHT));

                    if (fus.sobrante != BLOCK_AIR && !sobreJugador &&
                        cyArr < CHUNK_HEIGHT &&
                        world.getBlock(celdaX, cyArr, celdaZ) == BLOCK_AIR) {
                        world.setBlock(celdaX, cyArr, celdaZ, fus.sobrante);
                    }

                    state->particles.spawnMiningParticles(
                        Vec3((float)celdaX + 0.5f, (float)celdaAbajo + 0.5f,
                             (float)celdaZ + 0.5f), b.tipo);

                    revisarSoporte(world, celdaX, celdaAbajo, celdaZ);

                    g_bloquesCayendo[i] = g_bloquesCayendo.back();
                    g_bloquesCayendo.pop_back();
                    continue;
                }
            }

            // Si la celda de aterrizaje esta ocupada, se busca hueco arriba.
            // Si no lo hay en tres intentos, el bloque se pierde antes que
            // machacar lo que haya.
            //
            // ⭐ Y EL JUGADOR CUENTA COMO OCUPADA, igual que en las piezas
            // (ver `pisaAlJugador` en actualizarPiezasCayendo). Un bloque que
            // cae no pasa por la comprobacion de placeBlock, asi que sin esto
            // aterriza DENTRO del jugador y lo deja sofocado.
            const Render::CajaJugador cajaJugB = Render::cajaDelJugador(
                state->player.position.x, state->player.position.y,
                state->player.position.z,
                state->player.WIDTH, state->player.HEIGHT);
            auto pisaJugadorB = [&](int cy) {
                return Render::celdaPisaAlJugador(celdaX, cy, celdaZ, cajaJugB);
            };

            int intentos = 0;
            while (intentos < 3 && destinoY < CHUNK_HEIGHT &&
                   (world.getBlock(celdaX, destinoY, celdaZ) != BLOCK_AIR ||
                    pisaJugadorB(destinoY))) {
                ++destinoY; ++intentos;
            }

            if (destinoY < CHUNK_HEIGHT && !pisaJugadorB(destinoY) &&
                world.getBlock(celdaX, destinoY, celdaZ) == BLOCK_AIR) {
                world.setBlock(celdaX, destinoY, celdaZ, b.tipo);

                // Sonido y polvo al golpear, con la fuerza del impacto.
                state->particles.spawnMiningParticles(
                    Vec3((float)celdaX + 0.5f, (float)destinoY + 0.5f,
                         (float)celdaZ + 0.5f), b.tipo);

                // Al posarse puede dejar colgando a sus vecinos.
                revisarSoporte(world, celdaX, destinoY, celdaZ);
            }

            g_bloquesCayendo[i] = g_bloquesCayendo.back();
            g_bloquesCayendo.pop_back();
            continue;
        }

        b.y = nuevaY;
        ++i;
    }
}

void actualizarVida(GameState* state, float deltaTime) {
    if (!state) return;
    if (state->currentGameMode != 0) return;   // 0 = supervivencia

    // Descartar deltas absurdos (un pico tras cargar el mundo o al salir de
    // pausa dispararia el contador de golpe).
    if (deltaTime <= 0.0f || deltaTime > 1.0f) return;

    state->tiempoJugadoSegundos += (double)deltaTime;

    // El mesher lo necesita para saber que frutos ya maduraron, y no tiene
    // acceso al GameState: se refleja aqui, que es donde el reloj avanza.
    g_tiempoJugadoSegundos = state->tiempoJugadoSegundos;

    // ⭐ EL MAGUEY BEBE SE PISA
    //
    // PEDIDO: "si estas atrapado en una hitbox de un bloque como el maguey
    // [...] al pisar un maguey bebe [...] desaparezca si esta justo encima; si
    // es adulto o joven, no se aplicara la regla".
    //
    // Solo el BROTE (una celda de alto): el jugador encima de su nucleo, o
    // dentro de el, lo aplasta. Si estaba en el agua, deja el agua.
    {
        const Vec3& pp = state->player.position;
        const int px = (int)std::floor(pp.x), pz = (int)std::floor(pp.z);
        for (const float off : { 0.02f, -0.06f }) {
            const int py = (int)std::floor(pp.y + off);
            const BlockType b = state->world.getBlock(px, py, pz);
            const BlockType seca = plantaSeca(b);
            if (Compuesto::esCompuesto(seca) &&
                Compuesto::familiaDe(seca) == Compuesto::FAM_MAGUEY &&
                Compuesto::Maguey::etapaDe(seca) == Compuesto::Maguey::BROTE) {
                state->world.setBlock(px, py, pz,
                    esPlantaEnAgua(b) ? Compuesto::Agua::nuevo((uint16_t)nivelDePlantaEnAgua(b))
                                      : BLOCK_AIR);
            }
        }
    }

    // --- TIRAS EN REMOJO: A LOS 10 SEGUNDOS SUELTAN LA BABA ---
    // Cada tira da UNA desbabada y DOS babas. Las tiras se quedan en su sitio
    // ya limpias, y la baba sale como item para recogerla.
    // --- PASTO TAPADO: AL MINUTO SE VUELVE TIERRA ---
    if (!g_pastoTapado.empty()) {
        for (size_t i = 0; i < g_pastoTapado.size(); ) {
            const PastoTapado& pt = g_pastoTapado[i];

            // Si ya no hay pasto ahi (lo rompieron, lo cambiaron), se
            // descarta el aviso en vez de convertir un bloque ajeno.
            const BlockType actual = state->world.getBlock(pt.x, pt.y, pt.z);
            if (actual != BLOCK_GRASS) {
                g_pastoTapado[i] = g_pastoTapado.back();
                g_pastoTapado.pop_back();
                continue;
            }

            // Si lo han destapado, la hierba se salva.
            const BlockType encima = state->world.getBlock(pt.x, pt.y + 1, pt.z);
            if (!ahogaAlPasto(encima)) {
                g_pastoTapado[i] = g_pastoTapado.back();
                g_pastoTapado.pop_back();
                continue;
            }

            if (state->tiempoJugadoSegundos - pt.t0 >= PASTO_MUERE_SEG) {
                state->world.setBlock(pt.x, pt.y, pt.z, BLOCK_DIRT);
                g_pastoTapado[i] = g_pastoTapado.back();
                g_pastoTapado.pop_back();
            } else {
                ++i;
            }
        }
    }

    // ------------------------------------------------------------------
    // EL NOPAL REACCIONA AL AGUA AUNQUE LE LLEGUE DESPUES
    // ------------------------------------------------------------------
    // Colocar solo cubre el agua que ya estaba. Con este barrido tambien vale
    // la que llega fluyendo, y las tiras y pencas limpias de un mundo recargado
    // retoman su proceso: sus temporizadores no se guardan en disco.
    //
    // Una vez por segundo y ~8.000 lecturas: no se nota, ni en la HD 4000.
    {
        static double ultimoBarridoNopal = 0.0;
        if (state->tiempoJugadoSegundos < ultimoBarridoNopal ||
            state->tiempoJugadoSegundos - ultimoBarridoNopal >= 1.0) {
            ultimoBarridoNopal = state->tiempoJugadoSegundos;
            const int px = (int)floor(state->player.position.x);
            const int py = (int)floor(state->player.position.y);
            const int pz = (int)floor(state->player.position.z);
            for (int y = py - 6; y <= py + 6; ++y) {
                if (y < 1 || y >= CHUNK_HEIGHT - 1) continue;
                for (int x = px - 12; x <= px + 12; ++x) {
                    for (int z = pz - 12; z <= pz + 12; ++z) {
                        const BlockType b = plantaSeca(state->world.getBlock(x, y, z));
                        auto vecino = [&](int dx, int dy, int dz) {
                            return state->world.getBlock(x + dx, y + dy, z + dz);
                        };
                        if (b == BLOCK_NOPAL_SIN_BABA) {
                            bool apuntada = false;
                            for (const PencaSecandose& p : g_pencasSecandose)
                                if (p.x == x && p.y == y && p.z == z) apuntada = true;
                            if (!apuntada)
                                g_pencasSecandose.push_back(
                                    { x, y, z, state->tiempoJugadoSegundos });
                            continue;
                        }
                        // FRUTO solo si esta suelto: los de una mata son planta.
                        // Solo el nopal: la hoja de maguey colocada tambien
                        // cuenta como suelta, pero el agua no le hace nada.
                        const bool suelto = esNopalDeCastilla(b) &&
                                            pencaPuestaPorJugador(b, vecino);
                        if (b != BLOCK_NOPAL_TIRAS && !suelto) continue;
                        if (!tocaAgua(vecino)) continue;
                        if (b != BLOCK_NOPAL_TIRAS) {
                            state->world.setBlock(x, y, z, BLOCK_NOPAL_MOJADO);
                            continue;
                        }
                        bool apuntadas = false;
                        for (const TirasDesbabando& t : g_tirasDesbabando)
                            if (t.x == x && t.y == y && t.z == z) apuntadas = true;
                        if (!apuntadas)
                            g_tirasDesbabando.push_back(
                                { x, y, z, state->tiempoJugadoSegundos });
                    }
                }
            }
        }
    }

    if (!g_tirasDesbabando.empty()) {
        for (size_t i = 0; i < g_tirasDesbabando.size(); ) {
            const TirasDesbabando& t = g_tirasDesbabando[i];
            const double dt = state->tiempoJugadoSegundos - t.t0;

            // Si ya no hay tiras ahi (el jugador las rompio o las movio), se
            // descarta el temporizador en vez de convertir un bloque ajeno.
            const BlockType actual = state->world.getBlock(t.x, t.y, t.z);
            if (plantaSeca(actual) != BLOCK_NOPAL_TIRAS) {
                g_tirasDesbabando[i] = g_tirasDesbabando.back();
                g_tirasDesbabando.pop_back();
                continue;
            }

            if (dt >= TIRAS_DESBABAR_SEG) {
                // Las tiras quedan limpias...
                state->world.setBlock(t.x, t.y, t.z,
                                      conLaMismaAgua(actual, BLOCK_NOPAL_SIN_BABA));
                // ...y sueltan DOS babas y DOS espinas, que caen como item.
                //
                // ⭐ Las espinas son lo que se le quita a la penca al
                // limpiarla: si el nopal sale "sin espinas", esas espinas
                // tienen que ir a alguna parte. Ahora se recogen.
                const Vec3 pos(t.x + 0.5f, t.y + 0.5f, t.z + 0.5f);
                state->spawnItem(pos, BLOCK_NOPAL_BABA);
                state->spawnItem(pos, BLOCK_NOPAL_BABA);
                state->spawnItem(pos, BLOCK_ESPINAS_NOPAL);
                state->spawnItem(pos, BLOCK_ESPINAS_NOPAL);

                // ⭐ Y EMPIEZA A SECARSE: la penca queda limpia y mojada, y
                // a partir de aqui pierde el agua. A los 20 segundos estara
                // seca.
                g_pencasSecandose.push_back({ t.x, t.y, t.z,
                                              state->tiempoJugadoSegundos });

                g_tirasDesbabando[i] = g_tirasDesbabando.back();
                g_tirasDesbabando.pop_back();
            } else {
                ++i;
            }
        }
    }

    // --- LAS BIZNAGAS CRECEN CADA 48 MINUTOS ---
    //
    // Se compara contra el reloj de juego, no contra un contador que se
    // acumule por frame: asi el crecimiento no depende de los FPS ni se
    // desfasa al pausar, y sobrevive a salir y volver a entrar al mundo.
    // --- EL GRANIZO SE ACUMULA Y SE DERRITE (World::granizoEnSuelo), 4 veces por segundo ---
    {
        static double ultimoGranizo = -1e9;
        const double t = state->tiempoJugadoSegundos;
        if (t < ultimoGranizo) ultimoGranizo = t;
        if (t - ultimoGranizo >= 0.25) {
            const float dt = (float)(std::min)(1.0, t - ultimoGranizo);
            ultimoGranizo = t;
            state->world.granizoEnSuelo(state->player.position, granizoAqui(), dt);
            static double ultimoLog = 0.0;
            if (t - ultimoLog >= 10.0) {
                ultimoLog = t;
                World& w = state->world;
                static const bool enBanco = std::getenv("VOXELWORLD_BENCH") != nullptr;   // solo en el banco de pruebas
                if (enBanco && (granizoAqui() > 0.01f || w.granizoPuestas || w.granizoFundidas))
                    std::cout << "[GRANIZO] cae=" << granizoAqui() << " puestas=" << w.granizoPuestas
                              << " sinBase=" << w.granizoSinBase << " fundidas=" << w.granizoFundidas
                              << " sinCaer=" << (int)w.granizoSinCaer << "s" << std::endl;
            }
        }
    }

    // --- LAS COPAS CRECEN (World::crecerCopas): un chunk cercano por segundo ---
    {
        static double ultimaCopa = -1e9;
        if (state->tiempoJugadoSegundos - ultimaCopa >= 1.0 || state->tiempoJugadoSegundos < ultimaCopa) {
            ultimaCopa = state->tiempoJugadoSegundos;
            state->world.crecerCopas(state->player.position);
        }
    }

    if (state->tiempoJugadoSegundos - g_ultimoCrecerBiznagas
            >= BIZNAGA_CRECER_SEG) {
        g_ultimoCrecerBiznagas = state->tiempoJugadoSegundos;
        state->world.crecerBiznagas();
    }

    // --- LAS PENCAS PLANTADAS CRECEN HASTA NOPAL ADULTO EN 3 DIAS ---
    //
    // Cada 2 s se mira cuanto del plazo ha pasado y se ponen las piezas que
    // tocan, en el orden en que las sembraria el mundo. Una pieza que el
    // jugador haya roto vuelve a salir: la planta sigue creciendo.
    {
        // ====================================================================
        // ⭐ LA LLUVIA MOJA Y DEJA CHARCOS
        // ====================================================================
        // PEDIDO: "que cuando llueva deje charcos que se encharcan o que
        // fluyen, y pon mas oscuro [...] todo lo que quede tiempo en la
        // lluvia". Las reglas estan en Charcos.h y AguaFlujo.h; aqui se
        // aplican al mundo, cada medio segundo:
        //   - lo mojado sube mientras llueve y baja al escampar; cuando
        //     cambia de paso, los chunks se redibujan mas oscuros o mas claros;
        //   - lloviendo, nacen charcos sobre el suelo macizo a la intemperie;
        //   - sin lluvia, los charcos de lluvia se van secando.
        {
            static double ultimaLluvia = -1e9;
            static uint32_t dadoLluvia = 0x9E3779B9u;
            const double ahoraL = state->tiempoJugadoSegundos;
            double dtL = ahoraL - ultimaLluvia;
            if (dtL >= Charcos::TANDA_S || dtL < 0.0) {
                if (dtL < 0.0 || dtL > 5.0) dtL = Charcos::TANDA_S;
                ultimaLluvia = ahoraL;
                auto azarL = [&]() {
                    dadoLluvia ^= dadoLluvia << 13; dadoLluvia ^= dadoLluvia >> 17; dadoLluvia ^= dadoLluvia << 5;
                    return dadoLluvia;
                };
                // La nieve y el granizo no encharcan.
                const float llueve = nieveAqui() > 0.05f ? 0.0f : aguaAqui();
                g_mojadoLluvia = Charcos::mojadoTras(g_mojadoLluvia, llueve, (float)dtL);
                const int pasoL = Charcos::pasoDe(g_mojadoLluvia);
                if (pasoL != g_mojadoPaso) {
                    g_mojadoPaso = pasoL;
                    for (const auto& par : state->world.getChunks())
                        if (par.second) par.second->needsRebuild = true;
                }

                World& mundoL = state->world;
                const Vec3 pjL = state->player.position;
                const int jx = (int)std::floor(pjL.x), jy = (int)std::floor(pjL.y), jz = (int)std::floor(pjL.z);
                const unsigned ladoL = (unsigned)(2 * Charcos::RADIO + 1);
                const bool secando = llueve < Charcos::ESCAMPA;
                const int muestras = llueve >= Charcos::LLUEVE ? Charcos::MUESTRAS
                                                               : (secando ? Charcos::MUESTRAS_SECAR : 0);
                for (int m = 0; m < muestras; ++m) {
                    const int x = jx + (int)(azarL() % ladoL) - Charcos::RADIO;
                    const int z = jz + (int)(azarL() % ladoL) - Charcos::RADIO;
                    if (!mundoL.chunkCargadoEn(x, z) || !mundoL.chunkCargadoEn(x + 1, z) ||
                        !mundoL.chunkCargadoEn(x - 1, z) || !mundoL.chunkCargadoEn(x, z + 1) ||
                        !mundoL.chunkCargadoEn(x, z - 1))
                        continue;
                    // Lo mas alto de la columna: ahi cae la lluvia.
                    int y = (std::min)(CHUNK_HEIGHT - 2, jy + 48);
                    const int yBajo = (std::max)(2, jy - 24);
                    while (y > yBajo && mundoL.getBlock(x, y, z) == BLOCK_AIR) --y;
                    if (y <= yBajo) continue;
                    const BlockType arriba = mundoL.getBlock(x, y, z);
                    if (secando) {
                        // Escampo: el charco de lluvia se seca.
                        if (Compuesto::Agua::esCharcoDeLluvia(arriba)) mundoL.setBlock(x, y, z, BLOCK_AIR);
                        continue;
                    }
                    if (!esBloqueMacizoOpaco(arriba)) continue;        // ni agua, ni hojas, ni plantas
                    int cerrados = 0;
                    static const int LD[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
                    for (const auto& l : LD)
                        if (esBloqueMacizoOpaco(mundoL.getBlock(x + l[0], y + 1, z + l[1]))) ++cerrados;
                    if (!Charcos::naceCharco(x, z, cerrados, llueve, azarL())) continue;
                    mundoL.setBlock(x, y + 1, z, Compuesto::Agua::charco(true));
                    mundoL.scheduleWaterUpdate(x, y + 1, z);
                }
            }
        }
        // ====================================================================
        // ⭐ LAS PINAS CAEN DE LOS PINOS
        // ====================================================================
        // PEDIDO: "haz que esto este en el suelo o caiga de las hojas de los
        // arboles, solo de la especie de la vida real que da esto".
        //
        // Se miran casillas al azar alrededor del jugador. Donde hay copa de
        // PINO (daPinas: ni encino ni oyamel) con aire debajo, de vez en
        // cuando se suelta una pina: nace bajo la hoja, cae con su fisica y
        // se queda en el suelo, donde se recoge como cualquier cosa dejada.
        // Si cerca ya hay bastantes, no cae ninguna mas.
        {
            static double ultimaPina = -1e9;
            static uint32_t dadoPina = 0x2545F491u;
            const double ahoraP = state->tiempoJugadoSegundos;
            if (ahoraP - ultimaPina >= 1.0 || ahoraP < ultimaPina) {
                ultimaPina = ahoraP;
                auto azar = [&]() {
                    dadoPina ^= dadoPina << 13; dadoPina ^= dadoPina >> 17; dadoPina ^= dadoPina << 5;
                    return dadoPina;
                };
                const Vec3 pjP = state->player.position;
                int cerca = 0;
                for (const ItemEntity& it : state->items) {
                    if (it.blockType != BLOCK_PINA_PINO) continue;
                    const float dx = it.position.x - pjP.x, dz = it.position.z - pjP.z;
                    if (dx * dx + dz * dz < 48.0f * 48.0f) ++cerca;
                }
                if (cerca < PinasDePino::MAXIMAS) {
                    World& mundoP = state->world;
                    const int jx = (int)std::floor(pjP.x), jy = (int)std::floor(pjP.y), jz = (int)std::floor(pjP.z);
                    const unsigned lado = (unsigned)(2 * PinasDePino::RADIO + 1);
                    for (int m = 0; m < PinasDePino::MUESTRAS; ++m) {
                        const int x = jx + (int)(azar() % lado) - PinasDePino::RADIO;
                        const int z = jz + (int)(azar() % lado) - PinasDePino::RADIO;
                        if (!mundoP.chunkCargadoEn(x, z)) continue;
                        // De arriba abajo: la hoja mas baja de la copa, la que
                        // tiene aire debajo.
                        const int yAlto = (std::min)(CHUNK_HEIGHT - 2, jy + 40);
                        const int yBajo = (std::max)(2, jy - 12);
                        for (int y = yBajo; y <= yAlto; ++y) {
                            if (!daPinas(plantaSeca(mundoP.getBlock(x, y, z)))) continue;
                            if (mundoP.getBlock(x, y - 1, z) != BLOCK_AIR) break;     // copa cerrada: de aqui no cae
                            if (azar() % PinasDePino::UNO_DE == 0u)
                                state->dejarItem(Vec3((float)x + 0.5f, (float)y - 0.35f, (float)z + 0.5f),
                                                 BLOCK_PINA_PINO);
                            break;
                        }
                    }
                }
            }
        }
        // ====================================================================
        // ⭐ LAS FLORES CRECEN, Y SE SIEMBRAN SOLAS
        // ====================================================================
        // PEDIDO: "que tengan la capacidad de crecer de forma realista y en
        // donde sea". No se lleva lista de flores: se miran casillas al azar
        // alrededor del jugador y, donde hay una flor, se le deja crecer. La
        // edad va en el propio bloque, asi que no hay nada mas que guardar y
        // una flor que se quedo lejos sigue donde estaba al volver.
        //
        //   - de brote a abierta, etapa a etapa (ver Flor::segundosPorEtapa);
        //   - una flor abierta suelta semilla a pocos pasos, si alli hay
        //     suelo y no esta ya lleno de flores: asi se hacen los manchones;
        //   - si se queda sin suelo debajo, se pierde.
        {
            namespace FL = Compuesto::Flor;
            static double ultimaFlor = -1e9;
            static uint32_t dadoFlor = 0x9e3779b9u;
            const double ahoraF = state->tiempoJugadoSegundos;
            if (ahoraF - ultimaFlor >= (double)FL::PASO_S || ahoraF < ultimaFlor) {
                ultimaFlor = ahoraF;
                auto azar = [&]() {
                    dadoFlor ^= dadoFlor << 13; dadoFlor ^= dadoFlor >> 17; dadoFlor ^= dadoFlor << 5;
                    return dadoFlor;
                };
                World& mundoF = state->world;
                const int jx = (int)std::floor(state->player.position.x);
                const int jy = (int)std::floor(state->player.position.y);
                const int jz = (int)std::floor(state->player.position.z);
                const unsigned lado = (unsigned)(2 * FL::RADIO + 1);
                for (int m = 0; m < FL::MUESTRAS; ++m) {
                    const int x = jx + (int)(azar() % lado) - FL::RADIO;
                    const int z = jz + (int)(azar() % lado) - FL::RADIO;
                    if (!mundoF.chunkCargadoEn(x, z)) continue;
                    const int yAlto = (std::min)(CHUNK_HEIGHT - 1, jy + 14);
                    const int yBajo = (std::max)(1, jy - 14);
                    for (int y = yAlto; y >= yBajo; --y) {
                        const BlockType b = mundoF.getBlock(x, y, z);
                        if (!FL::esFlor(b)) continue;
                        if (!sueloDeFlor(mundoF.getBlock(x, y - 1, z))) {
                            mundoF.setBlock(x, y, z, BLOCK_AIR);            // sin suelo no vive
                            break;
                        }
                        const uint32_t dado = azar();
                        if (FL::etapaDe(b) < FL::ABIERTA) {
                            if (dado % FL::UNO_DE_CRECER == 0u) mundoF.setBlock(x, y, z, FL::crecida(b));
                        } else if (dado % FL::UNO_DE_SEMBRAR == 0u) {
                            const int al = 2 * FL::ALCANCE_SEMILLA + 1;
                            const int sx = x + (int)(azar() % (unsigned)al) - FL::ALCANCE_SEMILLA;
                            const int sz = z + (int)(azar() % (unsigned)al) - FL::ALCANCE_SEMILLA;
                            if (!mundoF.chunkCargadoEn(sx, sz)) break;
                            for (int sy = (std::min)(CHUNK_HEIGHT - 2, y + 2); sy >= (std::max)(1, y - 2); --sy) {
                                if (mundoF.getBlock(sx, sy, sz) != BLOCK_AIR ||
                                    !sueloDeFlor(mundoF.getBlock(sx, sy - 1, sz))) continue;
                                int cerca = 0;
                                for (int ox = -2; ox <= 2; ++ox)
                                    for (int oz = -2; oz <= 2; ++oz)
                                        for (int oy = -1; oy <= 1; ++oy)
                                            if (FL::esFlor(mundoF.getBlock(sx + ox, sy + oy, sz + oz))) ++cerca;
                                if (cerca < FL::MAX_VECINAS)
                                    mundoF.setBlock(sx, sy, sz, FL::crear(FL::especieDe(b), FL::BROTE,
                                                                          (uint16_t)(azar() & 3u)));
                                break;
                            }
                        }
                        break;      // una flor por columna
                    }
                }
            }
        }

        static double ultimoCrecer = -1e9;
        const double ahora = state->tiempoJugadoSegundos;
        if (!g_nopalesCreciendo.empty() &&
            (ahora - ultimoCrecer >= 2.0 || ahora < ultimoCrecer)) {
            ultimoCrecer = ahora;
            auto esBase = [](BlockType b) {
                b = plantaSeca(b);
                return b == BLOCK_NOPAL_BASE_PASTO || b == BLOCK_NOPAL_BASE_TIERRA ||
                       b == BLOCK_NOPAL_BASE_ARENA || b == BLOCK_NOPAL_BASE_T_ARCILLA ||
                       b == BLOCK_NOPAL_BASE_A_ARCILLA;
            };
            std::vector<CeldaNopal> plan, orden;
            for (size_t i = 0; i < g_nopalesCreciendo.size(); ) {
                const NopalCreciendo n = g_nopalesCreciendo[i];
                // La penca recien plantada sigue POSADA (se ve como su item)
                // hasta que brota la primera pieza; entonces pasa a ser la base.
                const BlockType enCelda = state->world.getBlock(n.x, n.y, n.z);
                const bool semilla = enCelda == BLOCK_PENCA_NOPAL_PUESTA;
                const BlockType sueloSemilla = state->world.getBlock(n.x, n.y - 1, n.z);
                if ((!esBase(enCelda) && !semilla) || (semilla && !esSueloParaNopal(sueloSemilla))) {
                    g_nopalesCreciendo[i] = g_nopalesCreciendo.back();
                    g_nopalesCreciendo.pop_back();
                    continue;
                }
                double f = (ahora - n.t0) / NOPAL_CRECER_SEG;
                f = f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f);
                plan.clear();
                state->world.generarNopal(n.x, n.y, n.z, &plan);
                // Cada casilla una vez, en el orden en que aparece, con lo
                // ultimo que se puso en ella (las pasadas de remate cambian
                // pencas sueltas por diagonales o dobles).
                orden.clear();
                for (const CeldaNopal& c : plan) {
                    if (c.y <= n.y && c.x == n.x && c.z == n.z) continue;   // base y suelo
                    if (c.y < n.y) continue;
                    bool vista = false;
                    for (CeldaNopal& o : orden)
                        if (o.x == c.x && o.y == c.y && o.z == c.z) { o.b = c.b; vista = true; break; }
                    if (!vista) orden.push_back(c);
                }
                const size_t k = (size_t)(f * (double)orden.size() + 1e-6);
                if (semilla && (k > 0 || f >= 1.0))
                    state->world.setBlock(n.x, n.y, n.z, World::baseParaSuelo(
                        esNivelParcial(sueloSemilla) ? bloqueBaseDe(sueloSemilla) : sueloSemilla));
                for (size_t j = 0; j < k && j < orden.size(); ++j) {
                    const CeldaNopal& c = orden[j];
                    if (state->world.getBlock(c.x, c.y, c.z) != BLOCK_AIR) continue;    // tapada: no brota
                    // ⭐ La tuna, solo si su penca llego a brotar. El plano se
                    // hace sin mirar lo que el jugador haya puesto despues: si
                    // un bloque ocupa el sitio de la penca, esa penca no sale
                    // (la linea de arriba) y su tuna quedaba sola en el aire.
                    if (esTuna(c.b)) {
                        bool conPenca = false;
                        static const int L6[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
                        for (const auto& d : L6)
                            if (isNopal(state->world.getBlock(c.x + d[0], c.y + d[1], c.z + d[2]))) { conPenca = true; break; }
                        if (!conPenca) continue;
                    }
                    state->world.setBlock(c.x, c.y, c.z, bloqueDeNopalQueCrece(c.b));
                }
                if (f >= 1.0) {
                    g_nopalesCreciendo[i] = g_nopalesCreciendo.back();
                    g_nopalesCreciendo.pop_back();
                } else {
                    ++i;
                }
            }
        }
    }

    // --- LA PENCA LIMPIA SE SECA A LOS 20 SEGUNDOS ---
    if (!g_pencasSecandose.empty()) {
        for (size_t i = 0; i < g_pencasSecandose.size(); ) {
            const PencaSecandose& p = g_pencasSecandose[i];
            const double dt = state->tiempoJugadoSegundos - p.t0;

            // Si ya no esta ahi la penca mojada, se descarta el temporizador.
            const BlockType celdaPenca = state->world.getBlock(p.x, p.y, p.z);
            if (plantaSeca(celdaPenca) != BLOCK_NOPAL_SIN_BABA) {
                g_pencasSecandose[i] = g_pencasSecandose.back();
                g_pencasSecandose.pop_back();
                continue;
            }

            if (dt >= PENCA_SECAR_SEG) {
                state->world.setBlock(p.x, p.y, p.z,
                                      conLaMismaAgua(celdaPenca, BLOCK_NOPAL_SECO));
                g_pencasSecandose[i] = g_pencasSecandose.back();
                g_pencasSecandose.pop_back();
            } else {
                ++i;
            }
        }
    }

    // ------------------------------------------------------------------
    // LAS HOJAS SEPARADAS DEL ARBOL SE ROMPEN Y SUELTAN SU ITEM
    // ------------------------------------------------------------------
    // Mismo patron que las tiras y las pencas: se apunto donde y cuando, y
    // aqui se cumple el plazo. Cada hoja tiene el suyo (ver
    // apuntarHojaPudriendose), asi que la copa se deshace en cascada en vez
    // de desaparecer entera en un frame.
    if (!g_hojasPudriendose.empty()) {
        for (size_t i = 0; i < g_hojasPudriendose.size(); ) {
            const HojaPudriendose& h = g_hojasPudriendose[i];

            const BlockType actual = state->world.getBlock(h.x, h.y, h.z);

            // Si ya no hay una hoja ahi (la rompio el jugador, se la llevo un
            // arbol al caer...), se descarta el temporizador en vez de
            // convertir un bloque ajeno. Misma guarda que el resto.
            if (!esHojaDeArbol(actual)) {
                g_hojasPudriendose[i] = g_hojasPudriendose.back();
                g_hojasPudriendose.pop_back();
                continue;
            }

            // ⭐ SE COMPRUEBA OTRA VEZ EL SOPORTE ANTES DE ROMPERLA.
            //
            // Entre que se apunto y le toca el turno pueden pasar segundos, y
            // en ese rato el jugador puede haber puesto un tronco al lado o
            // haber recolocado el arbol. Sin esta segunda comprobacion, la
            // hoja se caeria igual aunque ya estuviera sostenida: se veria
            // como que el arbol se deshace solo.
            if (hojaTieneSoporte(state->world, h.x, h.y, h.z)) {
                g_hojasPudriendose[i] = g_hojasPudriendose.back();
                g_hojasPudriendose.pop_back();
                continue;
            }

            if (state->tiempoJugadoSegundos - h.t0 >= h.plazo) {
                const Vec3 pos((float)h.x + 0.5f, (float)h.y + 0.5f,
                               (float)h.z + 0.5f);

                state->world.setBlock(h.x, h.y, h.z, BLOCK_AIR);

                // Suelta lo que dejaria esa hoja al romperse. spawnItem pasa
                // el tipo por getDroppedItem, que es donde vive la
                // probabilidad: si no toca, no cae nada y ya esta.
                state->spawnItem(pos, actual);

                state->particles.spawnBlockBreakParticles(pos, actual);

                // Al desaparecer esta hoja, las que colgaban de ella se
                // quedan sin cadena: hay que revisarlas.
                revisarHojasSueltas(state->world, h.x, h.y, h.z);

                g_hojasPudriendose[i] = g_hojasPudriendose.back();
                g_hojasPudriendose.pop_back();
            } else {
                ++i;
            }
        }
    }

    // --- EL MAGUEY CAPADO SUELTA AGUAMIEL CADA 7 MINUTOS ---
    if (!g_magueyesManando.empty()) {
        for (size_t i = 0; i < g_magueyesManando.size(); ) {
            const MagueyManando& m = g_magueyesManando[i];
            const BlockType actual = state->world.getBlock(m.x, m.y, m.z);

            // Si el hueco desaparecio (lo rompieron o lo taparon), fuera.
            if (actual != BLOCK_MAGUEY_HUECO && actual != BLOCK_AGUAMIEL) {
                g_magueyesManando[i] = g_magueyesManando.back();
                g_magueyesManando.pop_back();
                continue;
            }

            // Si ya hay aguamiel esperando, no se acumula mas: el hueco da
            // para un tazon. El contador no vuelve a correr hasta que el
            // jugador lo recoja (ahi se reinicia t0).
            if (actual == BLOCK_AGUAMIEL) { ++i; continue; }

            if (state->tiempoJugadoSegundos - m.t0 >= AGUAMIEL_SEG) {
                state->world.setBlock(m.x, m.y, m.z, BLOCK_AGUAMIEL);
            }
            ++i;
        }
    }

    // Mientras dura la caida hay que rehacer el mesh para que se vea girar.
    // Es el unico momento en que un bloque de nopal cuesta algo, y dura 0.4 s:
    // en cuanto termina, la penca se queda quieta y no vuelve a costar nada.
    if (!g_pencasCayendo.empty()) {
        for (size_t i = 0; i < g_pencasCayendo.size(); ) {
            const PencaCayendo& p = g_pencasCayendo[i];
            const double dt = state->tiempoJugadoSegundos - p.t0;

            // Se marca el chunk para rehacer, tanto durante la caida como en
            // el frame en que acaba (para que quede dibujada ya tumbada).
            state->world.marcarChunkDe(p.x, p.y, p.z);

            if (dt >= PENCA_CAIDA_SEG) {
                g_pencasCayendo[i] = g_pencasCayendo.back();
                g_pencasCayendo.pop_back();
            } else {
                ++i;
            }
        }
    }

    // --- QUE LAS TUNAS MADUREN A LA VISTA ---
    // La madurez la decide el mesher, asi que un fruto que acaba de madurar
    // se seguiria viendo verde hasta que su chunk se reconstruyera por otro
    // motivo. Cada cierto rato se marcan los chunks para rehacer, y el cambio
    // aparece solo mientras el jugador juega.
    //
    // El intervalo se saca del propio rango de maduracion, dividido en pasos:
    // suficientes para que el cambio se perciba gradual, y lo bastante
    // espaciados para que remallar no cueste nada (una vez cada varios
    // minutos, frente a 60 frames por segundo).
    {
        constexpr int PASOS = 12;
        const double intervalo =
            (double)TUNA_HORAS_MADURAR * 3600.0 / (double)PASOS;
        static int ultimoPaso = -1;
        const int paso = (int)(state->tiempoJugadoSegundos / intervalo);
        if (paso != ultimoPaso) {
            ultimoPaso = paso;
            state->world.marcarChunksConTunas();
        }
    }


    constexpr double SEGUNDOS_POR_HORA = 3600.0;
    const int horasJugadas = (int)(state->tiempoJugadoSegundos / SEGUNDOS_POR_HORA);

    // Corazones ganados = 1 de inicio + 1 por cada hora completa.
    int corazones = GameState::CORAZONES_INICIALES + horasJugadas;
    if (corazones > GameState::CORAZONES_MAX) corazones = GameState::CORAZONES_MAX;

    const int nuevoMax = corazones * GameState::MEDIOS_POR_CORAZON;
    if (nuevoMax > state->vidaMaxMedios) {
        // Al ganar un corazon nuevo, entra lleno.
        const int ganado = nuevoMax - state->vidaMaxMedios;
        state->vidaMaxMedios = nuevoMax;
        state->vidaMedios += ganado;
        std::cout << "Vida: " << corazones << " corazon"
                  << (corazones == 1 ? "" : "es")
                  << " (" << horasJugadas << " h jugadas)" << std::endl;
    }

    // Nunca por encima del maximo (el dano aun no existe, pero la invariante
    // debe cumplirse desde ya).
    if (state->vidaMedios > state->vidaMaxMedios) {
        state->vidaMedios = state->vidaMaxMedios;
    }
}

// (La fila de corazones de vida que iba sobre la hotbar se quito: PEDIDO
// "elimina esta linea de corazones para siempre". La vida se sigue contando
// en GameState; lo que avisa en el HUD es el corazon que late, abajo.)
// ⭐ LAS ESTADISTICAS QUE CRECEN CON EL TIEMPO (ver Estadisticas.h): las
// distancias, los tiempos y los records salen de mirar al jugador cada frame;
// lo que es un suceso (minar, colocar, recoger...) se cuenta donde pasa.
void actualizarEstadisticas(GameState* state, float dt, float rapidez, bool enAgua,
                            const TemperaturaJugador::Entorno& e, float amenaza) {
    using namespace Estadisticas;
    if (!state || dt <= 0.0f || dt > 0.5f) return;
    if (g_estadMundo != state->currentWorldName) cargarEstadisticas(state->currentWorldName);
    Registro& E = g_estad;
    const Player& j = state->player;
    static std::string mundo;
    static Vec3 antes;
    static bool enAireAntes = false, aguaAntes = false, agachAntes = false, tumbAntes = false;
    static float yMaxAire = 0.0f, sesion = 0.0f;
    static long long diaAntes = -1;
    static int slotAntes = -1, cancionesAntes = -1;
    if (mundo != state->currentWorldName) {          // mundo nuevo: nada de lo anterior
        mundo = state->currentWorldName;
        antes = j.position;
        enAireAntes = !j.onGround;
        yMaxAire = j.position.y;
        sesion = 0.0f;
        diaAntes = -1;
        slotAntes = state->inventory.selectedSlot;
    }
    sesion += dt;
    E.record(SESION_LARGA, sesion);
    if (state->inventoryOpen) E.sumar(TIEMPO_INVENTARIO, dt);

    // --- El estado del cuerpo ---
    bool agachado = false, tumbado = false, corriendo = false;
    if (g_playerController) {
        const auto& st = g_playerController->getState();
        agachado = st.isCrouching; tumbado = st.isProne; corriendo = st.isSprinting;
    }
    const bool volando = j.isFlying;
    const bool agua = enAgua || j.isInWater;
    const bool suelo = j.onGround;
    const BlockType enMano = state->inventory.getSelectedBlock();
    const bool herramienta = esHerramientaGastable(enMano);
    const double hora = e.hora;
    const bool noche = hora >= 19.0 || hora < 5.0;
    const bool lluvia = e.lluvia > 0.1f;
    const bool cueva = e.cielo < 0.05f && j.position.y < 60.0f;
    const bool alturas = j.position.y >= 100.0f;
    const int temp = g_temperatura.nivel();

    // --- Distancias ---
    Vec3 d(j.position.x - antes.x, j.position.y - antes.y, j.position.z - antes.z);
    antes = j.position;
    float h = std::sqrt(d.x * d.x + d.z * d.z);
    if (h > 20.0f || std::fabs(d.y) > 40.0f) { h = 0.0f; d = Vec3(0, 0, 0); }   // teletransporte o carga
    if (h > 0.0005f) {
        if (volando) E.sumar(VOLADO, h);
        else if (agua) E.sumar(NADADO, h);
        else if (tumbado) E.sumar(ARRASTRADO, h);
        else if (agachado) E.sumar(AGACHADO, h);
        else if (corriendo) E.sumar(CORRIDO, h);
        else if (suelo) E.sumar(CAMINADO, h);
        if (suelo && !volando && !agua) E.sumar(PASOS, h / (corriendo ? 1.1f : 0.75f));
        E.sumar(RECORRIDO_TOTAL, h);
        if (noche) E.sumar(RECORRIDO_NOCHE, h);
        if (lluvia) E.sumar(RECORRIDO_LLUVIA, h);
        if (cueva) E.sumar(RECORRIDO_CUEVA, h);
        if (alturas) E.sumar(RECORRIDO_ALTURA, h);
        if (herramienta) E.sumar(RECORRIDO_CARGADO, h);
        if (temp <= -1) E.sumar(RECORRIDO_FRIO, h);
        if (temp >= 1) E.sumar(RECORRIDO_CALOR, h);
    }
    if (!volando) {
        if (d.y < 0.0f) E.sumar(CAIDO, -d.y);
        else if (d.y > 0.0f && suelo) E.sumar(SUBIDO, d.y);
    }

    // --- Tiempos ---
    E.sumar(TIEMPO_JUGADO, dt);
    E.sumar(noche ? TIEMPO_NOCHE : TIEMPO_DIA, dt);
    if (hora >= 5.0 && hora < 7.5) E.sumar(TIEMPO_AMANECER, dt);
    if (hora >= 17.5 && hora < 19.5) E.sumar(TIEMPO_ATARDECER, dt);
    if (lluvia) E.sumar(TIEMPO_LLUVIA, dt);
    if (agua) E.sumar(TIEMPO_AGUA, dt);
    if (j.isUnderwater) E.sumar(TIEMPO_BUCEANDO, dt);
    if (agachado) E.sumar(TIEMPO_AGACHADO, dt);
    if (tumbado) E.sumar(TIEMPO_TUMBADO, dt);
    if (rapidez < 0.2f) E.sumar(TIEMPO_QUIETO, dt);
    if (!suelo && !volando && !agua) E.sumar(TIEMPO_AIRE, dt);
    if (volando) E.sumar(TIEMPO_VOLANDO, dt);
    if (corriendo && rapidez > 2.0f) E.sumar(TIEMPO_CORRIENDO, dt);
    else if (suelo && rapidez > 0.5f) E.sumar(TIEMPO_CAMINANDO, dt);
    if (state->durmiendo) E.sumar(TIEMPO_DURMIENDO, dt);
    if (cueva) E.sumar(TIEMPO_CUEVA, dt);
    if (alturas) E.sumar(TIEMPO_ALTURA, dt);
    if (state->isMining) E.sumar(TIEMPO_MINANDO, dt);
    if (herramienta) E.sumar(TIEMPO_HERRAMIENTA, dt);
    else if (enMano == BLOCK_AIR) E.sumar(TIEMPO_MANOS_VACIAS, dt);
    if (g_musica.sonando()) E.sumar(TIEMPO_MUSICA, dt);
    if (g_corazon.pulso > 100.0f) E.sumar(TIEMPO_PULSO_ALTO, dt);
    if (amenaza > 0.05f) E.sumar(TIEMPO_CERCA_ANIMAL, dt);
    E.sumar((Id)(TEMP_DEMASIADO_FRIO + std::clamp(temp, -5, 5) + 5), dt);

    // --- El cuerpo ---
    E.sumar(LATIDOS, g_corazon.pulso / 60.0f * dt);
    E.sumar(RESPIRACIONES, (14.0f + (g_corazon.pulso - 70.0f) * 0.25f) / 60.0f * dt);
    const bool enAire = !suelo && !volando && !agua;
    if (enAire && !enAireAntes) {
        yMaxAire = j.position.y;
        if (j.velocity.y > 1.0f) E.contar(SALTOS);
    }
    if (enAire) yMaxAire = std::fmax(yMaxAire, j.position.y);
    if (!enAire && enAireAntes && suelo) {
        E.contar(ATERRIZAJES);
        const float caida = yMaxAire - j.position.y;
        if (caida > 0.0f) E.record(CAIDA_MAX, caida);
        if (caida > 4.0f) E.contar(CAIDAS_FUERTES);
    }
    enAireAntes = enAire;
    if (agachado && !agachAntes) E.contar(VECES_AGACHADO);
    if (tumbado && !tumbAntes) E.contar(VECES_TUMBADO);
    if (agua && !aguaAntes) E.contar(ZAMBULLIDAS);
    agachAntes = agachado; tumbAntes = tumbado; aguaAntes = agua;

    // --- Los dias, la hotbar y la musica ---
    const long long dia = (long long)(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA);
    if (diaAntes >= 0 && dia > diaAntes) E.sumar(DIAS_VIVIDOS, (double)(dia - diaAntes));
    diaAntes = dia;
    if (state->inventory.selectedSlot != slotAntes) { if (slotAntes >= 0) E.contar(CAMBIOS_HOTBAR); slotAntes = state->inventory.selectedSlot; }
    if (cancionesAntes >= 0 && g_musica.tocadas() > cancionesAntes) E.contar(CANCIONES);
    cancionesAntes = g_musica.tocadas();

    // --- Records ---
    E.record(ALTURA_MAX, j.position.y);
    E.minimo(ALTURA_MIN, j.position.y);
    if (!volando && dt > 0.0f && h > 0.0f) E.record(VELOCIDAD_MAX, std::fmin(h / dt, 40.0f));
    E.record(LEJOS_CENTRO, std::sqrt(j.position.x * j.position.x + j.position.z * j.position.z));
}

// Un bloque roto por el jugador: cuantos, de que, con que, y los arboles.
void contarMinado(GameState* state, BlockType b, int x, int y, int z) {
    using namespace Estadisticas;
    if (!state || g_estadMundo != state->currentWorldName) return;
    Registro& E = g_estad;
    E.contar(BLOQUES_MINADOS);
    E.contar(GOLPES);
    const BlockType enMano = state->inventory.getSelectedBlock();
    E.contar(esPico(enMano) ? MINADOS_PICO : esHacha(enMano) ? MINADOS_HACHA : esMartillo(enMano) ? MINADOS_MARTILLO
             : enMano == BLOCK_HOE ? MINADOS_AZADA : MINADOS_MANO);
    const BlockType base = bloqueBaseDe(plantaSeca(b));
    const bool construido = base == BLOCK_PLANKS || base == BLOCK_PLANKS_ENCINO || base == BLOCK_PLANKS_OYAMEL ||
                            base == BLOCK_COBBLESTONE || base == BLOCK_BRICKS || esTablon(base);
    if (construido) E.contar(MINADOS_CONSTRUIDO);
    else if (esOrganicoParaHacha(b) || esTroncoDeArbol(b) || esHojaDeArbol(b)) E.contar(MINADOS_MADERA);
    else if (esRocaParaPico(b)) E.contar(MINADOS_PIEDRA);
    else E.contar(MINADOS_TIERRA);
    if (esTroncoDeArbol(b)) {
        E.contar(TRONCOS);
        // Un arbol talado: el tronco de abajo del todo (lo de debajo ya no es tronco).
        const BlockType abajo = y > 0 ? state->world.getBlock(x, y - 1, z) : BLOCK_AIR;
        if (!esTroncoDeArbol(abajo)) E.contar(ARBOLES_TALADOS);
    }
    if (esHojaDeArbol(b)) E.contar(HOJAS);
    if (esTuna(b)) E.contar(TUNAS);
    if (esCladodio(b) || esNopalDeCastilla(b)) E.contar(PENCAS);
    const double h = std::fmod(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA * 24.0, 24.0);
    if (h >= 19.0 || h < 5.0) E.contar(MINADOS_NOCHE);
    // La racha: bloques seguidos sin parar mas de 3 s entre uno y otro.
    static double ultimo = -100.0;
    static int racha = 0;
    const double ahora = glfwGetTime();
    racha = ahora - ultimo < 3.0 ? racha + 1 : 1;
    ultimo = ahora;
    E.record(RACHA_MINADO, racha);
}
// Un bloque colocado: capa (crece de octavo en octavo) o entero.
void contarColocado(BlockType b) {
    using namespace Estadisticas;
    g_estad.contar(BLOQUES_COLOCADOS);
    g_estad.contar(esNivelParcial(b) ? CAPAS_COLOCADAS : ENTEROS_COLOCADOS);
}

// Las entradas del corazon y la temperatura, medidas en el mundo.
void actualizarVidaCuerpo(GameState* state, float dt) {
    if (!state || state->screenState != SCREEN_IN_GAME) return;
    const Player& j = state->player;
    const float rapidez = std::sqrt(j.velocity.x * j.velocity.x + j.velocity.z * j.velocity.z);
    static float quieto = 0.0f;
    quieto = rapidez < 0.2f ? quieto + dt : 0.0f;
    const int px = (int)std::floor(j.position.x), pz = (int)std::floor(j.position.z);
    const int py = (int)std::floor(j.position.y + 0.01f);
    auto solido = [&](int x, int y, int z) { return y < 0 || (y < CHUNK_HEIGHT && isBlockSolid(state->world.getBlock(x, y, z))); };

    // Lo que se mide con calma (cada medio segundo): la caida de alrededor,
    // el fuego cerca y si esta en el agua.
    static float cada = 0.0f, caida = 0.0f, fuego = 0.0f;
    static bool enAgua = false;
    cada -= dt;
    if (cada <= 0.0f) {
        cada = 0.5f;
        // La caida: en su columna y a metro y medio alrededor, lo mas hondo.
        caida = 0.0f;
        static const int D[5][2] = { { 0, 0 }, { 2, 0 }, { -2, 0 }, { 0, 2 }, { 0, -2 } };
        for (const auto& d : D) {
            int y = py - 1, n = 0;
            while (n < 64 && !solido(px + d[0], y, pz + d[1])) { --y; ++n; }
            caida = std::fmax(caida, (float)n);
        }
        // El fuego: lava u horno encendido a menos de 4 bloques.
        fuego = 0.0f;
        for (int x = -4; x <= 4; ++x)
            for (int y = -2; y <= 3; ++y)
                for (int z = -4; z <= 4; ++z) {
                    const int wy = py + y;
                    if (wy < 0 || wy >= CHUNK_HEIGHT) continue;
                    const BlockType b = state->world.getBlock(px + x, wy, pz + z);
                    if (b == BLOCK_LAVA || esHornoEncendido(b)) {
                        const float d2 = (float)(x * x + y * y + z * z);
                        fuego = std::fmax(fuego, 1.0f / (1.0f + 0.25f * d2));
                    }
                }
        const BlockType pies = py >= 0 && py < CHUNK_HEIGHT ? state->world.getBlock(px, py, pz) : BLOCK_AIR;
        const BlockType pecho = py + 1 >= 0 && py + 1 < CHUNK_HEIGHT ? state->world.getBlock(px, py + 1, pz) : BLOCK_AIR;
        enAgua = esAguaCualquiera(pies) || esAguaCualquiera(pecho);
    }
    // El miedo: los animales cerca, por su tamano, lo erizados y cerca que esten.
    float amenaza = 0.0f;
    if (state->pecaries) {
        for (const auto& a : state->pecaries->agentes()) {
            if (a.vidaMedios <= 0) continue;
            const float dx = a.x - j.position.x, dz = a.z - j.position.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d > 20.0f) continue;
            const float cerca = 1.0f - d / 20.0f;
            amenaza += a.escala * (0.35f + 0.8f * a.erizado + 0.25f * a.audacia) * cerca * cerca;
        }
    }
    // La temperatura del sitio.
    TemperaturaJugador::Entorno e;
    e.bioma = g_clima.lugar.temperatura;
    e.hora = (float)std::fmod(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA * 24.0, 24.0);
    e.altura = j.position.y;
    {
        const int cy = (int)std::floor(j.position.y + 1.6f);
        e.cielo = cy >= CHUNK_HEIGHT ? 1.0f : (cy < 0 ? 0.0f : (float)state->world.getLightLevel(px, cy, pz) / 18.0f);
        e.cielo = e.cielo * e.cielo;
    }
    e.lluvia = aguaAqui();
    e.nieve = nieveAqui();
    e.viento = g_clima.p.viento;
    e.nubes = g_clima.p.cobertura;
    e.enAgua = enAgua;
    e.fuego = fuego;
    g_temperatura.avanzar(dt, e, rapidez);
    g_efectosTemp = TemperaturaJugador::efectos(g_temperatura.cuerpo);
    // PEDIDO (2026-12-15): "que en creativo [...] no tenga temperatura ni las
    // animaciones del cambio de temperatura". Sin velo, vineta, temblor,
    // ondulacion ni cambio de FOV.
    if (state->currentGameMode == 1) g_efectosTemp = TemperaturaJugador::Efectos{};

    CorazonJugador::Entradas c;
    c.rapidez = rapidez;
    c.corriendo = rapidez > 5.0f;
    c.durmiendo = state->durmiendo;
    c.quieto = quieto;
    c.caida = caida;
    c.temperatura = g_temperatura.cuerpo;
    c.amenaza = amenaza;
    g_corazon.avanzar(dt, c);
    actualizarEstadisticas(state, dt, rapidez, enAgua, e, amenaza);

    // ========================================================================
    // ⭐ LAS TRES BARRAS: VIDA, RESISTENCIA Y ENERGIA (ver player/Barras.h)
    // ========================================================================
    // Aqui solo se MIDE lo que le pasa al jugador; las reglas (cuanto quita
    // cada cosa, cuanto recarga) estan en la cabecera, con sus tests.
    {
        using namespace BarrasJugador;
        // Otro mundo: barras llenas y lo entrenado de ese mundo (lo unico que
        // se guarda, ver cargarEntrenamiento).
        static float enEsteMundo = 0.0f;
        static double horaAntes = 0.0;
        if (g_barrasMundo != state->currentWorldName) {
            cargarEntrenamiento(state->currentWorldName);
            g_desmayo = 0.0f;
            enEsteMundo = 0.0f;
            horaAntes = g_horaDelMundoSegundos;
        }
        enEsteMundo += dt;
        // Los dias/noche que pasan, para el desentrenamiento (dormir salta
        // horas: cuentan; poner la hora atras no descuenta).
        const double diasPasados = (g_horaDelMundoSegundos - horaAntes) / SEGUNDOS_POR_DIA;
        horaAntes = g_horaDelMundoSegundos;
        g_desmayo = (std::max)(0.0f, g_desmayo - dt);
        const bool creativo = state->currentGameMode == 1;
        bool corre = false, sigilo = false;
        if (g_playerController) {
            const auto& st = g_playerController->getState();
            corre = st.isSprinting; sigilo = st.isSigilo;
        }

        // El salto y la caida: de donde despego (lo mas alto) a donde aterriza.
        // Volando, en el agua o recien entrado al mundo no cuenta.
        static bool enAireAntes = false;
        static float yMaxAire = 0.0f;
        const bool enAire = !j.onGround && !j.isFlying && !j.isInWater && !enAgua;
        if (enAire && !enAireAntes) {
            yMaxAire = j.position.y;
            if (j.velocity.y > 1.0f && !creativo) g_barras.saltar();
        }
        if (enAire) yMaxAire = std::fmax(yMaxAire, j.position.y);
        if (!enAire && enAireAntes && j.onGround && !creativo && enEsteMundo > 5.0f && !state->durmiendo)
            g_barras.aterrizar(yMaxAire - j.position.y);
        if (j.isFlying || j.isInWater || enAgua) yMaxAire = j.position.y;     // el agua frena la caida
        enAireAntes = enAire;

        // Los animales: el que se defiende (lo acaban de golpear, o cuida a sus
        // crias) y alcanza al jugador, lo embiste. Un golpe cada 1,2 s.
        static float entreGolpes = 0.0f;
        entreGolpes -= dt;
        if (!creativo && entreGolpes <= 0.0f && state->pecaries) {
            for (const auto& a : state->pecaries->agentes()) {
                if (a.vidaMedios <= 0 || a.conducta != Fauna::ConductaPecari::DEFENSA) continue;
                const float dx = a.x - j.position.x, dz = a.z - j.position.z, dy = a.y - j.position.y;
                if (dx * dx + dz * dz > 1.9f * 1.9f || std::fabs(dy) > 2.0f) continue;
                g_barras.danar((6.0f + 6.0f * a.escala) * opF(Opciones::DANO_ANIMALES), Causa::ANIMAL);
                entreGolpes = 1.2f;
                break;
            }
        }

        // La lava: dentro de ella (se mira cada frame: quema deprisa).
        bool enLava = false;
        for (int dy = 0; dy <= 1 && !enLava; ++dy) {
            const int wy = py + dy;
            enLava = wy >= 0 && wy < CHUNK_HEIGHT && state->world.getBlock(px, wy, pz) == BLOCK_LAVA;
        }

        Entradas b;
        b.rapidez = rapidez;
        b.corriendo = corre;
        b.sigilo = sigilo;
        b.durmiendo = state->durmiendo;
        b.enSuelo = j.onGround;
        // Nadando, para la energia, solo en agua honda (2 bloques, ver
        // MovementConfig "NADAR Y SUMERGIRSE"); vadeando cuenta como andar.
        // `corre` alli es nadar (el doble toque de W).
        b.nadando = j.isInWater;
        // ⭐ EL AIRE SOLO BAJA CON LA CARA DENTRO (2026-12-22). MEDIDO (escena 'N'):
        // flotando y nadando a crol el ojo va justo en la lamina (linea de
        // flotacion 0,90 x 1,80 = 1,62 = la altura del ojo), y "sumergido" salia
        // verdadero: el aire bajaba en la superficie (97 -> 85 en 2 s nadando).
        // Respira mientras la lamina no le pase 12 cm por encima del ojo.
        {
            const Vec3 ojoB = ojoDelJugador(j);
            const float yb = ojoB.y + 0.12f;
            const int cy = (int)std::floor(yb);
            const BlockType bo = state->world.getBlock((int)std::floor(ojoB.x), cy, (int)std::floor(ojoB.z));
            b.bajoAgua = j.isUnderwater && esAguaCualquiera(bo) && yb < (float)cy + Compuesto::Agua::alturaVisual(bo);
        }
        b.enLava = enLava;
        b.golpeando = state->isMining;
        b.volando = j.isFlying;
        b.fuego = fuego;
        b.temperatura = g_temperatura.cuerpo;
        b.creativo = creativo;
        b.dias = diasPasados > 0.0 ? (float)diasPasados : 0.0f;
        // ⭐ EL AIRE (ver BarrasJugador, "EL AIRE: UNA BARRA NUEVA"). Se mira dos
        // veces por segundo, columna arriba desde la cabeza: el agua que hay
        // encima (bajo ella) o los bloques solidos hasta el cielo (en una
        // cueva); el cielo es la primera celda con el sol entero (18). Como
        // mucho 160 lecturas de bloque cada medio segundo: nada por frame.
        {
            static float tAire = 1.0f, profAgua = 0.0f, rocaEncima = 0.0f;
            tAire += dt;
            if (tAire >= 0.5f) {
                tAire = 0.0f;
                const int cabeza = py + 1;
                profAgua = 0.0f;
                if (j.isUnderwater) {
                    for (int y = cabeza + 1; y < CHUNK_HEIGHT && y <= cabeza + 64; ++y) {
                        const BlockType bb = state->world.getBlock(px, y, pz);
                        if (!(Compuesto::Agua::esAgua(bb) || bb == BLOCK_WATER)) break;
                        profAgua += 1.0f;
                    }
                }
                int roca = 0;
                for (int y = cabeza; y >= 0 && y < CHUNK_HEIGHT && y <= cabeza + 96; ++y) {
                    const BlockType bb = state->world.getBlock(px, y, pz);
                    if (isBlockSolid(bb)) { ++roca; continue; }
                    if (state->world.getLightLevel(px, y, pz) >= 18) break;   // cielo abierto
                }
                rocaEncima = (float)roca;
            }
            b.profundidad = profAgua;
            b.aireLugar = BarrasJugador::aireDelLugar(j.position.y, rocaEncima);
        }
        g_barras.avanzar(dt, b);
        if (g_playerController) g_playerController->getState().sinEnergia = !creativo && !g_barras.puedeCorrer();

        // Sin vida: se desmaya y despierta donde empezo, con las barras llenas.
        if (g_barras.sinVida()) {
            std::cout << "El jugador se desmayo (" << nombre(g_barras.ultimaCausa) << ")" << std::endl;
            state->player.position = state->targetSpawnPosition;
            state->player.velocity = Vec3(0.0f, 0.0f, 0.0f);
            syncControllerFromPlayer();
            g_barras.reponer();
            g_desmayo = 4.0f;
            enEsteMundo = 0.0f;         // y la caida del traslado no cuenta
            enAireAntes = false;
        }
    }
}
