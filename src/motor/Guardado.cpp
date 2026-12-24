// ============================================================================
// ⭐ GUARDADO -- LEVEL.DAT, GUARDAR Y CARGAR EL MUNDO, FALLOS
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// ⭐ CAMBIAR SOLO EL NOMBRE DE level.dat, SIN TOCAR NADA MAS
// ============================================================================
// BUG REPORTADO: al renombrar un mundo, el nombre nuevo no se veia al
// instante. Y con una condicion explicita: que la INFORMACION del mundo no
// cambie para nada.
//
// POR QUE NO SE VEIA. `renameWorld` renombraba la CARPETA y volvia a escanear,
// pero `scanSavedWorlds` hace esto:
//
//     worldInfo.name = <nombre de la carpeta>;   // el nuevo
//     loadLevelDat(...);                         // y esto lo PISA
//
// y dentro de loadLevelDat, `LevelName=` sobrescribe el nombre con el que
// quedo guardado en el archivo -- el VIEJO. O sea que la carpeta se renombraba
// bien y la lista seguia mostrando el nombre anterior.
//
// POR QUE NO SE USA saveLevelDat. Esa funcion reescribe el archivo ENTERO y de
// paso recalcula cosas: suma la sesion actual al tiempo jugado y vuelve a
// medir el tamano del mundo en disco. Llamarla aqui cambiaria datos del mundo
// por el hecho de renombrarlo, que es exactamente lo que se pidio evitar.
//
// Asi que esto hace lo minimo: lee el archivo, cambia LA LINEA de LevelName y
// lo vuelve a escribir tal cual. Todo lo demas --semilla, fechas, tiempo
// jugado, posicion, modo de juego-- pasa byte a byte sin que nadie lo mire.
//
// Si el archivo no existe o no tiene LevelName, no pasa nada: el nombre saldra
// de la carpeta, que ya es el nuevo.
bool renombrarEnLevelDat(const std::string& worldPath,
                         const std::string& nombreNuevo) {
    const std::filesystem::path levelPath =
        std::filesystem::path(worldPath) / "level.dat";

    std::error_code ec;
    if (!std::filesystem::exists(levelPath, ec)) return false;

    // --- Leer entero ---
    std::vector<std::string> lineas;
    {
        std::ifstream in(levelPath);
        if (!in.is_open()) return false;
        std::string l;
        while (std::getline(in, l)) lineas.push_back(l);
    }

    // --- Cambiar SOLO la linea del nombre ---
    bool cambiada = false;
    for (std::string& l : lineas) {
        // Mismo criterio que usa loadLevelDat al parsear: clave antes del '='.
        if (l.rfind("LevelName=", 0) == 0) {
            l = "LevelName=" + nombreNuevo;
            cambiada = true;
            break;   // solo puede haber una
        }
    }

    // Si el archivo no la tenia, se anade: asi un mundo viejo sin ese campo
    // queda con el nombre correcto a partir de ahora.
    if (!cambiada) lineas.push_back("LevelName=" + nombreNuevo);

    // --- Volver a escribir ---
    // A un archivo aparte que luego ocupa el sitio del bueno: si algo falla a
    // medias (disco lleno, se va la luz), el level.dat de antes sigue entero.
    const std::filesystem::path temporal = std::filesystem::path(worldPath) / "level.dat.nombre";
    {
        std::ofstream out(temporal, std::ios::trunc);
        if (!out.is_open()) return false;
        for (const std::string& l : lineas) out << l << "\n";
        out.flush();
        if (!out.good()) { out.close(); std::filesystem::remove(temporal, ec); return false; }
    }
    std::filesystem::rename(temporal, levelPath, ec);
    if (ec) { std::filesystem::remove(temporal, ec); return false; }
    return true;
}

// ⭐⭐⭐ GUARDAR LEVEL.DAT (Como Minecraft pero mejorado con formato de texto) ⭐⭐⭐
void saveLevelDat(const std::string& worldPath, const WorldInfo& worldInfo, float sessionPlaytime) {
    std::filesystem::path levelPath = std::filesystem::path(worldPath) / "level.dat";

    std::ofstream file(levelPath);
    if (!file.is_open()) {
        std::cerr << "❌ Error al guardar level.dat" << std::endl;
        return;
    }

    // Calcular tiempo de juego total (sesión actual + previo)
    float totalPlaytime = worldInfo.totalPlaytime + sessionPlaytime;

    // Calcular tamaño del mundo
    long long worldSize = calculateWorldSize(worldPath);

    file << "# VoxelWorld Level Data (Formato mejorado inspirado en Minecraft level.dat)\n";
    file << "# Este archivo contiene metadata completa del mundo\n";
    file << "version=1.0\n";
    file << "\n";

    file << "# Información básica\n";
    file << "LevelName=" << worldInfo.name << "\n";
    file << "RandomSeed=" << worldInfo.seed << "\n";
    file << "\n";

    file << "# Timestamps\n";
    file << "CreationDate=" << worldInfo.creationDate << "\n";
    file << "LastPlayed=" << worldInfo.lastPlayed << "\n";
    file << "\n";

    file << "# Estadísticas\n";
    file << "TotalPlaytime=" << totalPlaytime << "\n";
    file << "SizeOnDisk=" << worldSize << "\n";
    // La hora del mundo va con el mundo, no con el jugador: cada partida
    // guarda y recupera la suya.
    file << "WorldTime=" << g_horaDelMundoSegundos << "\n";
    file << "\n";

    file << "# Configuración del mundo\n";
    file << "GameMode=" << worldInfo.gameMode << "\n";
    file << "SpawnX=" << worldInfo.spawnX << "\n";
    file << "SpawnY=" << worldInfo.spawnY << "\n";
    file << "SpawnZ=" << worldInfo.spawnZ << "\n";
    file << "\n";

    file << "# Versión\n";
    file << "VersionCreated=" << worldInfo.versionCreated << "\n";
    file << "\n";

    file << "# Checksum (para validación de integridad)\n";
    file << "Checksum=0xVOXELWORLD\n";

    file.close();

    // ⭐ Guardado silencioso - no molestar la vista del jugador
    // std::cout << "   ✅ level.dat guardado (Tamaño: " << formatFileSize(worldSize)
    //           << ", Tiempo: " << formatPlaytime(totalPlaytime) << ")" << std::endl;
}

// ⭐⭐⭐ CARGAR LEVEL.DAT ⭐⭐⭐
bool loadLevelDat(const std::string& worldPath, WorldInfo& worldInfo) {
    std::filesystem::path levelPath = std::filesystem::path(worldPath) / "level.dat";

    if (!std::filesystem::exists(levelPath)) {
        // Silencioso - no molestar con warnings
        return false;
    }

    std::ifstream file(levelPath);
    if (!file.is_open()) {
        return false;
    }

    std::string line;
    bool validChecksum = false;

    while (std::getline(file, line)) {
        // Ignorar comentarios y líneas vacías
        if (line.empty() || line[0] == '#') continue;

        // Parsear clave=valor
        size_t pos = line.find('=');
        if (pos == std::string::npos) continue;

        std::string key = line.substr(0, pos);
        std::string value = line.substr(pos + 1);

        // std::sto* lanza con valores vacíos o no numéricos: un level.dat
        // corrupto NO debe tirar la aplicación. Esto se llama desde el menú de
        // selección de mundos, fuera del try/catch que cubre el bucle de juego,
        // así que un solo mundo dañado impedía abrir el menú entero. El campo
        // ilegible se ignora y se conserva el valor por defecto.
        try {
        // Parsear cada campo
        if (key == "LevelName") {
            worldInfo.name = value;
        } else if (key == "RandomSeed") {
            worldInfo.seed = (unsigned int)std::stoul(value);
        } else if (key == "CreationDate") {
            worldInfo.creationDate = std::stoll(value);
        } else if (key == "LastPlayed") {
            worldInfo.lastPlayed = std::stoll(value);
        } else if (key == "TotalPlaytime") {
            worldInfo.totalPlaytime = std::stof(value);
        } else if (key == "WorldTime") {
            worldInfo.worldTime = std::stod(value);
        } else if (key == "SizeOnDisk") {
            worldInfo.worldSizeBytes = std::stoll(value);
        } else if (key == "GameMode") {
            worldInfo.gameMode = std::stoi(value);
        } else if (key == "SpawnX") {
            worldInfo.spawnX = std::stoi(value);
        } else if (key == "SpawnY") {
            worldInfo.spawnY = std::stoi(value);
        } else if (key == "SpawnZ") {
            worldInfo.spawnZ = std::stoi(value);
        } else if (key == "VersionCreated") {
            worldInfo.versionCreated = value;
        } else if (key == "Checksum") {
            validChecksum = (value == "0xVOXELWORLD");
        }
        } catch (const std::exception&) {
            std::cerr << "level.dat: campo ilegible '" << key << "=" << value
                      << "' en " << worldPath << " (ignorado)" << std::endl;
        }
    }

    file.close();

    // ⭐ Carga silenciosa - no molestar la vista del jugador
    // if (!validChecksum) {
    //     std::cout << "⚠️ Checksum de level.dat inválido" << std::endl;
    // }

    return true;
}

// ⭐⭐⭐ GUARDAR MUNDO COMPLETO A DISCO (MEJORADO AAA) ⭐⭐⭐
// isAutoSave: guardado periódico en mitad de la partida — los chunks van solo
// si están modificados y se encolan sin esperar el I/O (ver World::saveWorld).
// Los archivos pequeños (player.dat, world.cfg, level.dat) se escriben igual
// en ambos modos: son unos KB y no merecen un camino aparte.
void saveWorld(GameState* state, bool isAutoSave) {
    // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Prevenir guardado concurrente
    static std::atomic<bool> isSaving(false);
    if (isSaving.exchange(true)) {
        std::cout << "⚠️ Ya hay un guardado en progreso, saltando..." << std::endl;
        return;
    }

    // ⭐ RAII guard para asegurar que isSaving se resetea
    struct SaveGuard {
        ~SaveGuard() { isSaving.store(false); }
    } guard;

    if (state->currentWorldName.empty()) {
        std::cout << "⚠️ No hay mundo activo para guardar" << std::endl;
        return;
    }
    if (g_estadMundo == state->currentWorldName) {
        g_estad.contar(Estadisticas::GUARDADOS);
        guardarEstadisticas(state->currentWorldName);
    }
    guardarEntrenamiento(state->currentWorldName);    // saves/<mundo>/entrenamiento.txt
    libroGuardarHistorial(state->currentWorldName);   // saves/<mundo>/recetas.txt, si cambio

    auto saveStartTime = std::chrono::high_resolution_clock::now();

    std::cout << "\n╔════════════════════════════════════════╗" << std::endl;
    std::cout << "║  💾 GUARDANDO MUNDO: " << state->currentWorldName << std::endl;
    std::cout << "╚════════════════════════════════════════╝" << std::endl;

    std::filesystem::path worldPath = std::filesystem::path("saves") / state->currentWorldName;

    // ⭐⭐⭐ GUARDA ANTI-RESURRECCIÓN
    //
    // Si la carpeta del mundo NO existe, hay dos posibilidades:
    //   a) es un mundo nuevo que se está creando -> createNewWorld ya la creó
    //      antes de llegar aquí, así que este caso no se da;
    //   b) el mundo fue BORRADO -> recrearlo aquí lo resucitaría.
    //
    // Por eso este punto NO crea la carpeta si falta: se aborta el guardado.
    // Es la última línea de defensa contra que un autoguardado o un guardado
    // de emergencia haga reaparecer un mundo que el jugador eliminó.
    {
        std::error_code ec;
        if (!std::filesystem::exists(worldPath, ec)) {
            std::cerr << "⚠️ El mundo '" << state->currentWorldName
                      << "' ya no existe en disco. Guardado CANCELADO "
                         "(no se recrea una carpeta eliminada)." << std::endl;
            state->isSaving = false;
            state->showSavingIndicator = false;
            return;
        }
    }

    // ⭐⭐⭐ PROTECCIÓN: Try-catch para crear subdirectorios internos
    try {
        std::filesystem::create_directories(worldPath);
    } catch (const std::exception& e) {
        std::cerr << "❌ ERROR: No se pudo crear directorio de guardado: " << e.what() << std::endl;
        return;
    }

    // Los items dejados en el suelo (ver ItemsTirados.h): son del mundo, como
    // un bloque colocado, asi que se guardan con el. Lo que suelta un bloque al
    // romperse no: eso se recoge o se pierde, como siempre.
    {
        std::ofstream f(worldPath / "items_tirados.dat", std::ios::binary);
        if (f.is_open()) {
            uint32_t n = 0;
            for (const ItemEntity& it : state->items) if (it.tirado) ++n;
            f.write(reinterpret_cast<const char*>(&n), sizeof(n));
            for (const ItemEntity& it : state->items) {
                if (!it.tirado) continue;
                const float v[4] = { it.position.x, it.position.y, it.position.z, it.giro };
                const int32_t tipo = (int32_t)it.blockType;
                f.write(reinterpret_cast<const char*>(v), sizeof(v));
                f.write(reinterpret_cast<const char*>(&tipo), sizeof(tipo));
            }
            // Detras, lo del barro (aplastado y secado), en el mismo orden.
            // Un archivo antiguo no lo trae y se lee igual.
            for (const ItemEntity& it : state->items) {
                if (!it.tirado) continue;
                const float b[2] = { it.aplastado, it.secado };
                f.write(reinterpret_cast<const char*>(b), sizeof(b));
            }
        }
    }

    // ⭐ LOS COLIBRIES (2026-12-17): la poblacion entera -los de cerca y los de
    // lejos, los migratorios que estan fuera, nidos, cadaveres y la rejilla de
    // celdas-, que sigue viva aunque no se vea. Binario versionado (Colibri.h).
    {
        std::vector<uint8_t> b;
        state->colibries.guardar(b);
        std::ofstream f(worldPath / "colibries.dat", std::ios::binary);
        if (f.is_open()) f.write(reinterpret_cast<const char*>(b.data()), (std::streamsize)b.size());
    }

    // Las pencas plantadas que siguen creciendo (ver NopalCreciendo).
    {
        std::ofstream f(worldPath / "nopales.dat", std::ios::binary);
        if (f.is_open()) {
            const uint32_t n = (uint32_t)g_nopalesCreciendo.size();
            f.write(reinterpret_cast<const char*>(&n), sizeof(n));
            for (const NopalCreciendo& c : g_nopalesCreciendo) {
                f.write(reinterpret_cast<const char*>(&c.x), sizeof(int));
                f.write(reinterpret_cast<const char*>(&c.y), sizeof(int));
                f.write(reinterpret_cast<const char*>(&c.z), sizeof(int));
                f.write(reinterpret_cast<const char*>(&c.t0), sizeof(double));
            }
        }
    }

    // Lo que hay dentro de cada horno (ver g_hornos y Horno.h).
    {
        std::ofstream f(worldPath / "hornos.dat", std::ios::binary);
        if (f.is_open()) {
            const uint32_t n = (uint32_t)g_hornos.size();
            f.write(reinterpret_cast<const char*>(&n), sizeof(n));
            for (const auto& h : g_hornos) {
                const int32_t p[3] = { h.first.x, h.first.y, h.first.z };
                f.write(reinterpret_cast<const char*>(p), sizeof(p));
                Horno::escribir(f, h.second);
            }
        }
    }

    // Los niveles tapados por bloques enteros (ver g_nivelesCubiertos).
    {
        std::ofstream f(worldPath / "niveles_cubiertos.dat", std::ios::binary);
        if (f.is_open()) g_nivelesCubiertos.guardar(f);
    }
    // Lo que se ha juntado a cada casilla (ver CeldasJuntas.h).
    {
        std::ofstream f(worldPath / "celdas_juntas.dat", std::ios::binary);
        if (f.is_open()) g_celdasJuntas.guardar(f);
    }

    // ⭐ PASO 1: Guardar datos del jugador
    std::cout << "📍 Guardando jugador..." << std::endl;
    std::filesystem::path playerPath = worldPath / "player.dat";
    std::ofstream playerFile(playerPath, std::ios::binary);
    if (playerFile.is_open()) {
        // HEADER para validación
        const char header[4] = {'P', 'L', 'Y', 'R'};
        playerFile.write(header, 4);
        // ⭐ VERSION 2: cada slot guarda ademas la VIDA de la herramienta.
        //
        // Sin esto, el desgaste del hacha se perdia al salir del mundo: se
        // volvia a entrar con el hacha como nueva. La vida es parte del
        // objeto, asi que tiene que viajar con el.
        //
        // Las partidas de la version 1 se siguen leyendo (ver la carga): lo
        // unico que pasa es que sus hachas entran sin estrenar, que es
        // exactamente como estaban antes de este cambio.
        // ⭐ VERSION 3: el inventario guarda CUANTAS casillas tiene.
        //
        // Hasta la v2 se escribian 45 fijas, y todo lo que hubiera por encima
        // se perdia en silencio. En creativo el inventario pasa de 110.
        const uint32_t version = 3;
        playerFile.write(reinterpret_cast<const char*>(&version), sizeof(uint32_t));

        // Posición
        playerFile.write(reinterpret_cast<const char*>(&state->player.position.x), sizeof(float));
        playerFile.write(reinterpret_cast<const char*>(&state->player.position.y), sizeof(float));
        playerFile.write(reinterpret_cast<const char*>(&state->player.position.z), sizeof(float));

        // Rotación
        playerFile.write(reinterpret_cast<const char*>(&state->player.yaw), sizeof(float));
        playerFile.write(reinterpret_cast<const char*>(&state->player.pitch), sizeof(float));

        // Velocidad (para preservar estado de movimiento)
        playerFile.write(reinterpret_cast<const char*>(&state->player.velocity.x), sizeof(float));
        playerFile.write(reinterpret_cast<const char*>(&state->player.velocity.y), sizeof(float));
        playerFile.write(reinterpret_cast<const char*>(&state->player.velocity.z), sizeof(float));

        // Estados booleanos
        playerFile.write(reinterpret_cast<const char*>(&state->player.onGround), sizeof(bool));

        // ⭐ INVENTARIO COMPLETO, SEA DEL TAMAÑO QUE SEA (v3)
        //
        // Antes se escribian siempre 45 casillas fijas. El inventario CRECE
        // (en creativo pasa de 110, y en supervivencia crece al recoger), asi
        // que todo lo que hubiera por encima de 45 SE PERDIA al guardar sin
        // decir nada.
        //
        // Ahora se escribe primero cuantas hay y luego esas. El numero se
        // acota al leer, no aqui: lo que se guarda es la verdad.
        const int numSlots = state->inventory.total();
        playerFile.write(reinterpret_cast<const char*>(&numSlots), sizeof(int));

        for (int i = 0; i < numSlots; i++) {
            int blockType = static_cast<int>(state->inventory.slots[i].blockType);
            playerFile.write(reinterpret_cast<const char*>(&blockType), sizeof(int));
            playerFile.write(reinterpret_cast<const char*>(&state->inventory.slots[i].count), sizeof(int));
            // Vida de la herramienta (v2). En un slot que no sea herramienta
            // vale 0 y no significa nada.
            playerFile.write(reinterpret_cast<const char*>(&state->inventory.slots[i].vidaMedios), sizeof(int));
        }
        playerFile.write(reinterpret_cast<const char*>(&state->inventory.selectedSlot), sizeof(int));

        // Checksum para validación
        uint32_t checksum = 0xDEADBEEF;  // Simple checksum
        playerFile.write(reinterpret_cast<const char*>(&checksum), sizeof(uint32_t));

        playerFile.close();
        std::cout << "   ✅ Jugador guardado (Pos: "
                  << (int)state->player.position.x << ", "
                  << (int)state->player.position.y << ", "
                  << (int)state->player.position.z << ")" << std::endl;
    } else {
        std::cerr << "   ❌ Error al guardar jugador" << std::endl;
    }

    // ⭐ PASO 2: Guardar configuración del mundo
    std::cout << "⚙️ Guardando configuración..." << std::endl;
    std::filesystem::path worldCfgPath = worldPath / "world.cfg";
    std::ofstream cfgFile(worldCfgPath);
    if (cfgFile.is_open()) {
        cfgFile << "# VoxelWorld Save File\n";
        cfgFile << "version=1\n";
        cfgFile << "seed=" << state->world.getSeed() << "\n";
        cfgFile << "render_distance=" << state->renderDistance << "\n";

        // Timestamp
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        cfgFile << "last_save=" << time << "\n";

        cfgFile.close();
        std::cout << "   ✅ Configuración guardada" << std::endl;
    } else {
        std::cerr << "   ❌ Error al guardar configuración" << std::endl;
    }

    // ⭐ PASO 3: Guardar chunks modificados del mundo
    std::cout << "🗺️ Guardando chunks..." << std::endl;
    state->world.saveWorld(worldPath.string(), isAutoSave);

    // ⭐ PASO 4: Crear archivo de lock para prevenir corrupción
    std::filesystem::path lockPath = worldPath / "save.lock";
    if (std::filesystem::exists(lockPath)) {
        std::filesystem::remove(lockPath);  // Remover lock anterior
    }

    // ⭐ PASO 5: Actualizar timestamp en la lista de mundos
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    for (auto& worldInfo : state->savedWorlds) {
        if (carpetaDe(worldInfo) == state->currentWorldName) {
            worldInfo.lastPlayed = time;
            break;
        }
    }

    // ⭐⭐⭐ PASO 5.5: GUARDAR LEVEL.DAT (Inspirado en Minecraft pero MEJORADO) ⭐⭐⭐
    // Guardado silencioso - no molestar la vista

    // Encontrar el WorldInfo del mundo actual
    WorldInfo* currentWorldInfo = nullptr;
    for (auto& worldInfo : state->savedWorlds) {
        if (carpetaDe(worldInfo) == state->currentWorldName) {
            currentWorldInfo = &worldInfo;
            break;
        }
    }

    if (currentWorldInfo != nullptr) {
        // Calcular tiempo de sesión actual
        float sessionPlaytime = state->currentSessionTime;

        // Actualizar información del mundo
        currentWorldInfo->seed = state->world.getSeed();
        currentWorldInfo->lastPlayed = time;

        // Guardar level.dat con metadata completa
        saveLevelDat(worldPath.string(), *currentWorldInfo, sessionPlaytime);

        // Actualizar el playtime total en la estructura
        currentWorldInfo->totalPlaytime += sessionPlaytime;
    } else {
        std::cerr << "   ⚠️ No se encontró WorldInfo para guardar level.dat" << std::endl;
    }

    // ⭐ PASO 6: Calcular tiempo total de guardado
    auto saveEndTime = std::chrono::high_resolution_clock::now();
    float saveDuration = std::chrono::duration<float, std::milli>(saveEndTime - saveStartTime).count();

    std::cout << "\n╔════════════════════════════════════════╗" << std::endl;
    std::cout << "║  ✅ MUNDO GUARDADO EXITOSAMENTE" << std::endl;
    std::cout << "║  ⏱️ Tiempo: " << saveDuration << " ms" << std::endl;
    std::cout << "╚════════════════════════════════════════╝\n" << std::endl;
}

// ⭐⭐⭐ CARGAR MUNDO COMPLETO DESDE DISCO (MEJORADO AAA) ⭐⭐⭐
bool loadWorldData(GameState* state, const std::string& worldName) {
    auto loadStartTime = std::chrono::high_resolution_clock::now();

    std::cout << "\n╔════════════════════════════════════════╗" << std::endl;
    std::cout << "║  📂 CARGANDO MUNDO: " << worldName << std::endl;
    std::cout << "╚════════════════════════════════════════╝" << std::endl;

    std::filesystem::path worldPath = std::filesystem::path("saves") / worldName;

    if (!std::filesystem::exists(worldPath)) {
        std::cerr << "❌ ERROR: Mundo no encontrado: " << worldPath << std::endl;
        return false;
    }

    // ⭐ Verificar archivo de lock (mundo corrupto?)
    std::filesystem::path lockPath = worldPath / "save.lock";
    if (std::filesystem::exists(lockPath)) {
        std::cout << "⚠️ ADVERTENCIA: Se detectó un archivo de lock" << std::endl;
        std::cout << "   El mundo podría estar corrupto por un cierre inesperado" << std::endl;
        std::cout << "   Intentando cargar de todos modos..." << std::endl;
    }

    // ⭐ Configurar la ruta del mundo en el objeto World para cargar chunks guardados
    state->world.setWorldPath(worldPath.string());

    // ⭐⭐⭐ PASO 0.5: Cargar SEMILLA del level.dat (CRÍTICO - debe hacerse ANTES de generar chunks)
    std::cout << "🌱 Cargando semilla del mundo..." << std::endl;
    WorldInfo tempWorldInfo;
    tempWorldInfo.folderPath = worldPath.string();
    if (loadLevelDat(worldPath.string(), tempWorldInfo)) {
        // ⭐ CRÍTICO: Establecer la semilla ANTES de generar cualquier chunk
        state->world.setSeed(tempWorldInfo.seed);
        state->iniciarFauna();   // ⭐ FAUNA: la poblacion sale de esta semilla
        std::cout << "   ✅ Semilla cargada desde level.dat: " << tempWorldInfo.seed << std::endl;

        // ⭐ VIDA: el tiempo jugado se arrastra entre sesiones, asi que los
        // corazones ganados NO se pierden al salir y volver. Se reconstruye
        // el estado a partir del total guardado en level.dat.
        state->tiempoJugadoSegundos = (double)tempWorldInfo.totalPlaytime;
        // Al cargar hay que reflejarlo YA, antes de mallar el primer chunk:
        // si no, las tunas que llevaban horas maduras se dibujarian verdes
        // hasta el siguiente frame.
        g_tiempoJugadoSegundos = state->tiempoJugadoSegundos;

        // ⭐ LA HORA DEL MUNDO SE RECUPERA DEL MUNDO
        // Cada partida guarda la suya en su level.dat, asi que al entrar se
        // vuelve a la hora que era al salir. Se refleja YA, antes de mallar
        // el primer chunk: si no, el mundo se dibujaria un frame con la luz
        // de la partida anterior.
        g_horaDelMundoSegundos = tempWorldInfo.worldTime;
        {
            const int horas = (int)(state->tiempoJugadoSegundos / 3600.0);
            int corazones = GameState::CORAZONES_INICIALES + horas;
            if (corazones > GameState::CORAZONES_MAX)
                corazones = GameState::CORAZONES_MAX;
            state->vidaMaxMedios = corazones * GameState::MEDIOS_POR_CORAZON;
            state->vidaMedios    = state->vidaMaxMedios;
            std::cout << "   Vida: " << corazones << " corazon"
                      << (corazones == 1 ? "" : "es")
                      << " (" << horas << " h jugadas)" << std::endl;
        }
    } else {
        // Fallback: Intentar cargar desde world.cfg
        std::filesystem::path worldCfgPath = worldPath / "world.cfg";
        if (std::filesystem::exists(worldCfgPath)) {
            std::ifstream cfgFile(worldCfgPath);
            std::string line;
            while (std::getline(cfgFile, line)) {
                if (line.find("seed=") == 0) {
                    try {
                        int savedSeed = std::stoi(line.substr(5));
                        state->world.setSeed(savedSeed);
                        state->iniciarFauna();   // ⭐ FAUNA
                        std::cout << "   ✅ Semilla cargada desde world.cfg: " << savedSeed << std::endl;
                    } catch (const std::exception&) {
                        std::cerr << "   world.cfg: semilla ilegible, se usa la actual: "
                                  << line << std::endl;
                    }
                    break;
                }
            }
            cfgFile.close();
        }
    }

    // ⭐ PASO 1: Cargar configuración del mundo
    std::cout << "⚙️ Cargando configuración..." << std::endl;
    std::filesystem::path worldCfgPath = worldPath / "world.cfg";
    if (std::filesystem::exists(worldCfgPath)) {
        std::ifstream cfgFile(worldCfgPath);
        std::string line;
        while (std::getline(cfgFile, line)) {
            try {
                if (line.find("render_distance=") == 0) {
                    // ⭐ Se acota al rango de la barra: un world.cfg viejo (o
                    // editado a mano) podria traer cualquier cosa, y un valor
                    // fuera de rango acabaria en radioCargado() como basura.
                    state->renderDistance =
                        Render::acotarBarra(std::stoi(line.substr(16)));
                    // 2026-12-12, PEDIDO: "aumenta el radio de chunks de render del
                    // jugador". Los mundos guardaban 3 o 4 (lo que daba el perfil
                    // viejo): nunca menos que lo que da ahora el perfil de la maquina.
                    // El regulador de FPS la sigue bajando si la maquina no llega.
                    state->renderDistance = (std::max)(state->renderDistance, g_perfil.distanciaRender);
                    // Y se fija el techo, para que el regulador automatico no
                    // deshaga la preferencia guardada en la primera revision.
                    const int radio = Render::radioCargado(state->renderDistance);
                    g_barraDistancia = state->renderDistance;
                    state->world.techoDistanciaUsuario = radio;
                    state->world.ajustarDistancia(radio);
                }
                else if (line.find("last_save=") == 0) {
                    time_t lastSave = std::stoll(line.substr(10));
                    std::cout << "   Último guardado: " << ctime(&lastSave);
                }
            } catch (const std::exception&) {
                std::cerr << "   world.cfg: línea ilegible ignorada: " << line << std::endl;
            }
        }
        cfgFile.close();
        std::cout << "   ✅ Configuración cargada" << std::endl;
    } else {
        std::cout << "   ⚠️ No se encontró configuración, usando valores por defecto" << std::endl;
    }

    // Los items dejados en el suelo de este mundo (y ninguno del anterior).
    state->items.clear();
    {
        std::ifstream f(worldPath / "items_tirados.dat", std::ios::binary);
        uint32_t n = 0;
        if (f.is_open() && f.read(reinterpret_cast<char*>(&n), sizeof(n)) && n < 100000u) {
            for (uint32_t i = 0; i < n; ++i) {
                float v[4];
                int32_t tipo = 0;
                f.read(reinterpret_cast<char*>(v), sizeof(v));
                f.read(reinterpret_cast<char*>(&tipo), sizeof(tipo));
                if (!f) break;
                if (tipo <= 0 || (tipo > BLOCK_TYPE_MAX && !Quimica::es((BlockType)tipo)) || !std::isfinite(v[0] + v[1] + v[2] + v[3])) continue;
                ItemEntity it(Vec3(v[0], v[1], v[2]), (BlockType)tipo);
                it.tirado = true;
                it.pickupDelay = 0.0f;
                it.giro = v[3];
                state->items.push_back(it);
            }
            // Lo del barro, si el archivo lo trae. Va por orden de la lista,
            // asi que solo vale si no se salto ninguno al leerla.
            const bool completa = state->items.size() == (size_t)n;
            for (ItemEntity& it : state->items) {
                float b[2] = { 0.0f, 0.0f };
                if (!completa || !f.read(reinterpret_cast<char*>(b), sizeof(b)) || !std::isfinite(b[0] + b[1])) break;
                it.aplastado = b[0] < 0.0f ? 0.0f : (b[0] > 1.0f ? 1.0f : b[0]);
                it.secado = b[1] < 0.0f ? 0.0f : b[1];
            }
        }
    }

    // Los colibries de este mundo (y ninguno del anterior). Sin archivo (mundo
    // viejo o nuevo) la poblacion se siembra sola segun se explora: la que
    // generaria el bioma.
    {
        const bool pausa = state->colibries.pausaIA;
        state->colibries = Colibries::Mundo();
        state->colibries.pausaIA = pausa;
        std::ifstream f(worldPath / "colibries.dat", std::ios::binary);
        if (f.is_open()) {
            std::vector<uint8_t> b((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
            if (!state->colibries.cargar(b.data(), b.size()))
                std::cout << "[COLIBRI] colibries.dat no se pudo leer: la poblacion se vuelve a sembrar" << std::endl;
        }
    }

    // Las pencas plantadas de este mundo (y ninguna del anterior).
    g_nopalesCreciendo.clear();
    {
        std::ifstream f(worldPath / "nopales.dat", std::ios::binary);
        uint32_t n = 0;
        if (f.is_open() && f.read(reinterpret_cast<char*>(&n), sizeof(n)) && n < 100000u) {
            for (uint32_t i = 0; i < n; ++i) {
                NopalCreciendo c{};
                f.read(reinterpret_cast<char*>(&c.x), sizeof(int));
                f.read(reinterpret_cast<char*>(&c.y), sizeof(int));
                f.read(reinterpret_cast<char*>(&c.z), sizeof(int));
                f.read(reinterpret_cast<char*>(&c.t0), sizeof(double));
                if (!f) break;
                g_nopalesCreciendo.push_back(c);
            }
        }
    }

    // Los hornos de este mundo (y ninguno del anterior).
    g_hornos.clear();
    g_hornoUI.abierto = false;
    {
        std::lock_guard<std::mutex> lk(g_hornosQuitadosMutex);
        g_hornosQuitados.clear();
    }
    {
        std::ifstream f(worldPath / "hornos.dat", std::ios::binary);
        uint32_t n = 0;
        if (f.is_open() && f.read(reinterpret_cast<char*>(&n), sizeof(n)) && n < 100000u) {
            for (uint32_t i = 0; i < n; ++i) {
                int32_t p[3] = { 0, 0, 0 };
                Horno::Estado e;
                f.read(reinterpret_cast<char*>(p), sizeof(p));
                if (!f || !Horno::leer(f, e)) break;
                g_hornos[Vec3i(p[0], p[1], p[2])] = e;
            }
        }
    }

    // Los niveles tapados de este mundo (y ninguno del anterior).
    g_nivelesCubiertos.clear();
    {
        std::ifstream f(worldPath / "niveles_cubiertos.dat", std::ios::binary);
        if (f.is_open()) g_nivelesCubiertos.cargar(f);
    }
    // Y las casillas con cosas juntas de este mundo (y ninguna del anterior).
    g_celdasJuntas.clear();
    {
        std::ifstream f(worldPath / "celdas_juntas.dat", std::ios::binary);
        if (f.is_open()) g_celdasJuntas.cargar(f);
    }

    // ⭐ PASO 2: Cargar datos del jugador con validación
    std::cout << "📍 Cargando jugador..." << std::endl;
    std::filesystem::path playerPath = worldPath / "player.dat";
    if (std::filesystem::exists(playerPath)) {
        std::ifstream playerFile(playerPath, std::ios::binary);
        if (playerFile.is_open()) {
            // Validar HEADER
            char header[4];
            playerFile.read(header, 4);
            if (header[0] != 'P' || header[1] != 'L' || header[2] != 'Y' || header[3] != 'R') {
                std::cerr << "   ❌ ERROR: Archivo de jugador corrupto (header inválido)" << std::endl;
                playerFile.close();
                return false;
            }

            // Validar VERSION
            // v1: 45 casillas fijas, sin vida de herramienta.
            // v2: 45 casillas fijas, con vida de herramienta.
            // v3: numero de casillas variable (el inventario crece).
            // Las tres se leen; la v1 deja las hachas sin estrenar.
            uint32_t version;
            playerFile.read(reinterpret_cast<char*>(&version), sizeof(uint32_t));
            if (version != 1 && version != 2 && version != 3) {
                std::cerr << "   ❌ ERROR: Versión de archivo no soportada: " << version << std::endl;
                playerFile.close();
                return false;
            }

            // Posición
            playerFile.read(reinterpret_cast<char*>(&state->player.position.x), sizeof(float));
            playerFile.read(reinterpret_cast<char*>(&state->player.position.y), sizeof(float));
            playerFile.read(reinterpret_cast<char*>(&state->player.position.z), sizeof(float));

            // Rotación
            playerFile.read(reinterpret_cast<char*>(&state->player.yaw), sizeof(float));
            playerFile.read(reinterpret_cast<char*>(&state->player.pitch), sizeof(float));

            // Velocidad
            playerFile.read(reinterpret_cast<char*>(&state->player.velocity.x), sizeof(float));
            playerFile.read(reinterpret_cast<char*>(&state->player.velocity.y), sizeof(float));
            playerFile.read(reinterpret_cast<char*>(&state->player.velocity.z), sizeof(float));

            // Estados booleanos
            playerFile.read(reinterpret_cast<char*>(&state->player.onGround), sizeof(bool));

            // ⭐ INVENTARIO: TANTAS CASILLAS COMO DIGA EL ARCHIVO (v3)
            //
            // Antes de la v3 eran siempre 45. Desde la v3 el numero va
            // escrito delante, porque el inventario crece.
            int numSlots = Inventory::SLOTS;
            if (version >= 3) {
                playerFile.read(reinterpret_cast<char*>(&numSlots), sizeof(int));

                // Acotar: el numero viene del archivo, asi que un valor
                // absurdo (corrupto o tocado a mano) reservaria memoria sin
                // control. El tope son 4096 casillas, muy por encima de lo
                // que produce el creativo (~115) y aun asi solo ~48 KB.
                constexpr int MAX_SLOTS_ARCHIVO = 4096;
                if (numSlots < Inventory::SLOTS) numSlots = Inventory::SLOTS;
                if (numSlots > MAX_SLOTS_ARCHIVO) {
                    std::cerr << "   ⚠️ Inventario con " << numSlots
                              << " casillas: recortado a " << MAX_SLOTS_ARCHIVO
                              << std::endl;
                    numSlots = MAX_SLOTS_ARCHIVO;
                }
            }

            // Dejar el inventario EXACTAMENTE del tamaño que toca antes de
            // llenarlo.
            //
            // ⚠️ ANTES SOLO CRECIA (`if (total() < numSlots)`), y de ahi
            // salia el bug de los items de creativo en supervivencia:
            //
            //   1. Juegas un mundo CREATIVO -> el inventario crece a ~115
            //      casillas con un bloque infinito en cada una.
            //   2. Sales al menu. `GameState` es de la APLICACION, no de la
            //      partida, asi que esas 115 casillas siguen ahi.
            //   3. Entras a un mundo de SUPERVIVENCIA cuyo player.dat dice
            //      45 casillas. Como 115 > 45, el resize no hacia nada.
            //   4. El bucle de abajo sobrescribia las 45 primeras... y las
            //      casillas 45 a 115 se quedaban con los items del creativo.
            //
            // Encoger tambien es lo correcto por si solo: el inventario debe
            // reflejar el archivo que se esta leyendo, no el maximo historico
            // de la sesion.
            state->inventory.slots.assign((size_t)numSlots, InventorySlot());

            for (int i = 0; i < numSlots; i++) {
                int blockType;
                playerFile.read(reinterpret_cast<char*>(&blockType), sizeof(int));
                playerFile.read(reinterpret_cast<char*>(&state->inventory.slots[i].count), sizeof(int));
                // ⭐ Los bloques de hojas de un inventario viejo pasan a ser la
                // Hoja, item, uno por uno (FollajeArbol.h): ya no se colocan.
                state->inventory.slots[i].blockType = Follaje::itemDeHoja(static_cast<BlockType>(blockType));

                if (version >= 2) {
                    int vida = 0;
                    playerFile.read(reinterpret_cast<char*>(&vida), sizeof(int));
                    // Acotar contra un archivo manipulado o corrupto: una vida
                    // negativa rompería el hacha al primer golpe, y una mayor
                    // que el máximo la haría casi eterna.
                    if (vida < 0) vida = 0;
                    if (vida > HACHA_VIDA_MEDIOS) vida = HACHA_VIDA_MEDIOS;
                    state->inventory.slots[i].vidaMedios = vida;
                } else {
                    // v1 no la guardaba: el hacha entra sin estrenar (0 = se
                    // le pone la vida completa en el primer uso).
                    state->inventory.slots[i].vidaMedios = 0;
                }
            }
            playerFile.read(reinterpret_cast<char*>(&state->inventory.selectedSlot), sizeof(int));

            // Validar CHECKSUM
            uint32_t checksum;
            playerFile.read(reinterpret_cast<char*>(&checksum), sizeof(uint32_t));
            if (checksum != 0xDEADBEEF) {
                std::cerr << "   ⚠️ ADVERTENCIA: Checksum inválido (el archivo podría estar corrupto)" << std::endl;
            }

            playerFile.close();

            // ⭐ PROTECCIÓN ANTI-VOID: Validar posición Y cargada
            if (state->player.position.y < 5.0f || state->player.position.y > 250.0f) {
                std::cout << "   ⚠️ ADVERTENCIA: Posición Y inválida detectada (Y="
                          << state->player.position.y << ")" << std::endl;
                std::cout << "   🔄 Usando posición segura por defecto..." << std::endl;

                // ⭐ CRÍTICO: NO intentar buscar spawn porque los chunks no existen todavía
                // Simplemente usar una altura segura (100) y dejar que el jugador caiga naturalmente
                state->player.position.y = 100.0f;
                state->player.velocity.y = 0.0f;
                state->player.onGround = false;

                std::cout << "   ✅ Posición Y corregida a Y=100 (el jugador caerá al suelo)" << std::endl;
            }

            // ⭐ MEJORADO: Mantener inventario guardado (como Minecraft Java)
            std::cout << "   ✅ Jugador cargado (Pos: "
                      << (int)state->player.position.x << ", "
                      << (int)state->player.position.y << ", "
                      << (int)state->player.position.z << ")" << std::endl;

            // Contar items en inventario
            int totalItems = 0;
            for (int i = 0; i < Inventory::SLOTS; i++) {
                if (state->inventory.slots[i].blockType != BLOCK_AIR) {
                    totalItems += state->inventory.slots[i].count;
                }
            }
            std::cout << "   🎒 Inventario cargado - " << totalItems << " items restaurados" << std::endl;

            // ⭐ PASO 3: Calcular tiempo total de carga
            auto loadEndTime = std::chrono::high_resolution_clock::now();
            float loadDuration = std::chrono::duration<float, std::milli>(loadEndTime - loadStartTime).count();

            std::cout << "\n╔════════════════════════════════════════╗" << std::endl;
            std::cout << "║  ✅ MUNDO CARGADO EXITOSAMENTE" << std::endl;
            std::cout << "║  ⏱️ Tiempo: " << loadDuration << " ms" << std::endl;
            std::cout << "╚════════════════════════════════════════╝\n" << std::endl;

            return true;
        }
    }

    // Si no hay archivo de jugador, es mundo nuevo - limpiar inventario y usar spawn por defecto
    std::cout << "   ℹ️ No se encontró archivo de jugador, usando spawn por defecto" << std::endl;
    std::cout << "   🧹 Limpiando inventario y estado para mundo nuevo..." << std::endl;

    // ⭐ CRÍTICO: Limpiar inventario para que no se transfieran items entre mundos
    state->inventory.clear();
    state->heldSlot.blockType = BLOCK_AIR;
    state->heldSlot.count = 0;

    // Limpiar grid de crafteo
    for (int i = 0; i < 9; i++) {
        state->craftingGrid.slots[i].blockType = BLOCK_AIR;
        state->craftingGrid.slots[i].count = 0;
    }
    state->craftingResult.blockType = BLOCK_AIR;
    state->craftingResult.count = 0;

    // Limpiar items sueltos en el mundo (ItemEntity)
    state->items.clear();

    return false;
}

// ============================================================================
// SIGNAL HANDLERS PARA GUARDADO DE EMERGENCIA
// ============================================================================

// Marcador de crash: descriptor abierto al arrancar para que el manejador solo
// necesite _write() (async-signal-safe).
//
// El manejador anterior llamaba a saveWorld() completo -- filesystem, ofstream,
// cerr, mutexes y heap -- desde SIGSEGV. Nada de eso se puede usar dentro de un
// manejador de senal: desde un proceso ya corrupto podia bloquearse esperando un
// mutex que nunca se libera o, peor, sobrescribir un save bueno con memoria
// basura. Ahora solo deja una marca en disco y re-lanza la senal; el aviso al
// jugador se da en el siguiente arranque, ya en contexto normal.
//
// No se pierde cobertura de guardado: cerrar por la X o salir al menu pasan por
// el guardado normal del final de main(), y el autosave cubre el resto.
static int g_crashMarkerFd = -1;
static std::string g_crashMarkerPath;

void emergencySaveHandler(int signal) {
    // Contexto de senal: SOLO operaciones async-signal-safe.
    if (g_crashMarkerFd >= 0) {
        // ⭐ SE APUNTA QUE SEÑAL FUE.
        //
        // Antes escribia "CRASH" a secas, y eso no distingue una violacion de
        // acceso de un abort() -- que son dos fallos completamente distintos y
        // se buscan en sitios distintos. Con el nombre, la siguiente sesion ya
        // sabe por donde empezar.
        //
        // Son literales de cadena: no hay formateo ni asignacion de memoria,
        // asi que sigue siendo seguro dentro de un manejador de señal.
        const char* que =
            (signal == SIGSEGV) ? "CRASH\nsenal=SIGSEGV (acceso invalido)\n" :
            (signal == SIGABRT) ? "CRASH\nsenal=SIGABRT (abort: assert fallido"
                                  " o excepcion no capturada)\n" :
            (signal == SIGILL)  ? "CRASH\nsenal=SIGILL (instruccion ilegal)\n" :
            (signal == SIGFPE)  ? "CRASH\nsenal=SIGFPE (error aritmetico)\n" :
                                  "CRASH\nsenal=(otra)\n";
        unsigned n = 0;
        while (que[n] != '\0') ++n;   // strlen a mano: sin llamadas de libreria
        _write(g_crashMarkerFd, que, n);
        _commit(g_crashMarkerFd);
    }
    // Restaurar el manejador por defecto y re-lanzar la senal para que el
    // sistema genere el volcado y el codigo de salida correctos.
    std::signal(signal, SIG_DFL);
    std::raise(signal);
}

// ============================================================================
// ⭐ EL CRASH QUE NO DEJABA RASTRO
// ============================================================================
// EL PROBLEMA: en Windows, `std::signal(SIGSEGV, ...)` NO captura una
// violacion de acceso de verdad. Esas viajan por SEH (Structured Exception
// Handling), que es un mecanismo del sistema operativo, no de la libreria de C.
//
// Consecuencia medida: el juego se cerraba de golpe en pleno mundo, el
// crash.marker quedaba con "CRASH" -- porque eso si lo escribe la ruta de
// salida-- pero el log se cortaba en seco sin una sola linea de diagnostico.
// Un crash sin informacion no se puede arreglar: solo se puede adivinar.
//
// Esto lo cierra. SetUnhandledExceptionFilter engancha el ULTIMO recurso del
// sistema: se llama cuando nadie mas ha atendido la excepcion, justo antes de
// que Windows mate el proceso.
//
// ----------------------------------------------------------------------------
// QUE SE PUEDE HACER AQUI DENTRO, Y QUE NO
// ----------------------------------------------------------------------------
// El proceso ya esta roto: el heap puede estar corrupto y hay hilos parados en
// mitad de lo que estuvieran haciendo. Por eso NO se guarda el mundo (ver la
// nota del handler de senales, arriba: sobrescribir un save bueno con memoria
// basura es peor que perder la partida).
//
// Lo que si es seguro: escribir en un descriptor de fichero YA ABIERTO con la
// API cruda del sistema. Nada de std::string, nada de new, nada de mutex.
// Todo lo que se escribe sale de buffers en la PILA.
LONG WINAPI filtroExcepcion(EXCEPTION_POINTERS* info) {
    if (g_crashMarkerFd >= 0) {
        // Se apunta el CODIGO de excepcion y la DIRECCION donde ocurrio. Con
        // esos dos numeros y el .pdb se localiza la linea exacta.
        char buf[256];
        const DWORD codigo = info && info->ExceptionRecord
                           ? info->ExceptionRecord->ExceptionCode : 0;
        const void* dir = info && info->ExceptionRecord
                        ? info->ExceptionRecord->ExceptionAddress : nullptr;

        // Nombre legible de los codigos que de verdad se dan en un motor.
        const char* nombre =
            (codigo == EXCEPTION_ACCESS_VIOLATION)      ? "ACCESO INVALIDO (puntero colgante o nulo)" :
            (codigo == EXCEPTION_STACK_OVERFLOW)        ? "DESBORDAMIENTO DE PILA (recursion infinita)" :
            (codigo == EXCEPTION_INT_DIVIDE_BY_ZERO)    ? "DIVISION ENTERA POR CERO" :
            (codigo == EXCEPTION_ARRAY_BOUNDS_EXCEEDED) ? "INDICE FUERA DE RANGO" :
            (codigo == EXCEPTION_ILLEGAL_INSTRUCTION)   ? "INSTRUCCION ILEGAL" :
                                                          "OTRO";

        int n = _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                            "CRASH\ncodigo=0x%08lX %s\ndireccion=%p\n",
                            (unsigned long)codigo, nombre, dir);

        // Y en un acceso invalido, QUE se intentaba tocar y para que. Es el
        // dato que distingue "lei un puntero ya liberado" de "escribi fuera
        // de un buffer".
        if (codigo == EXCEPTION_ACCESS_VIOLATION && info->ExceptionRecord &&
            info->ExceptionRecord->NumberParameters >= 2) {
            const ULONG_PTR tipo = info->ExceptionRecord->ExceptionInformation[0];
            const ULONG_PTR ptr  = info->ExceptionRecord->ExceptionInformation[1];
            const char* op = (tipo == 0) ? "LEER" : (tipo == 1) ? "ESCRIBIR"
                                                                : "EJECUTAR";
            n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE,
                             "intento de %s en 0x%p\n", op, (void*)ptr);
        }

        if (n > 0) {
            _write(g_crashMarkerFd, buf, (unsigned)n);
            _commit(g_crashMarkerFd);
        }
    }

    // Que Windows siga con lo suyo: generar el volcado si esta configurado y
    // devolver el codigo de salida correcto.
    return EXCEPTION_CONTINUE_SEARCH;
}

void setupSignalHandlers() {
    namespace fs = std::filesystem;

    const char* localAppData = getenv("LOCALAPPDATA");
    fs::path dir = (localAppData && *localAppData)
        ? fs::path(localAppData) / "VoxelWorld"
        : fs::path(getGameRootPath()) / "logs";

    std::error_code ec;
    fs::create_directories(dir, ec);
    const fs::path markerPath = dir / "crash.marker";

    // El marcador se abre truncado en cada arranque, asi que queda en 0 bytes
    // durante el juego normal y solo crece si el manejador llega a escribir.
    // Por tanto, encontrarlo con contenido significa que la sesion anterior
    // termino en crash.
    if (fs::exists(markerPath, ec) && fs::file_size(markerPath, ec) > 0) {
        // ⭐ SE LEE EL MARCADOR Y SE ENSEÑA LO QUE DICE.
        //
        // Antes el aviso era generico: "se cerro inesperadamente". Eso no
        // sirve para arreglar nada. Ahora el marcador lleva el codigo de
        // excepcion, la direccion y que se intentaba tocar (ver
        // filtroExcepcion), y todo eso se muestra y se deja en el log.
        std::string detalle;
        {
            std::ifstream f(markerPath, std::ios::binary);
            if (f) {
                std::ostringstream ss;
                ss << f.rdbuf();
                detalle = ss.str();
                // Acotado: es un diagnostico, no un volcado.
                if (detalle.size() > 400) detalle.resize(400);
            }
        }

        std::cerr << "Se detecto un cierre inesperado en la sesion anterior"
                  << std::endl;
        if (!detalle.empty())
            std::cerr << "--- diagnostico del crash ---\n" << detalle
                      << "-----------------------------" << std::endl;

        // ⚠️ AQUI SE PROMETIAN COPIAS DE SEGURIDAD QUE NO EXISTEN.
        //
        // El texto decia "Hay copias de seguridad en saves\<mundo>\backups\".
        // BackupManager::createBackup esta implementado (SaveSystem.cpp:720)
        // pero NO SE LLAMA DESDE NINGUN SITIO, asi que esa carpeta no se crea
        // nunca: se mandaba al jugador que acababa de perder progreso a un
        // sitio vacio. Mentir sobre los datos de alguien es peor que no decir
        // nada.
        //
        // Lo que SI es cierto y sirve: el mundo en si esta protegido (journal
        // + CRC32 por chunk + escritura que no pisa datos buenos), asi que lo
        // guardado no se corrompe; lo unico que se pierde es lo hecho desde el
        // ultimo autoguardado. Y el log tiene el diagnostico.
        //
        // Si algun dia se activan las copias de verdad (una llamada a
        // createBackup al abrir el mundo), este texto vuelve a tener sitio.
        std::string msg =
            "Voxel World se cerro inesperadamente la ultima vez.\n\n"
            "El mundo guardado esta intacto: lo unico que puede haberse\n"
            "perdido es lo hecho desde el ultimo autoguardado.\n\n"
            "Detalles en:\n" + g_logFilePath + "\n";
        if (!detalle.empty())
            msg += "\nDetalle tecnico:\n" + detalle;

        MessageBoxA(nullptr, msg.c_str(),
                    "Voxel World - Aviso", MB_OK | MB_ICONWARNING);
    }

    g_crashMarkerPath = markerPath.string();
    g_crashMarkerFd = _open(g_crashMarkerPath.c_str(),
                            _O_CREAT | _O_WRONLY | _O_TRUNC,
                            _S_IREAD | _S_IWRITE);

    // Solo senales de crash real. SIGINT/SIGTERM se dejan con el comportamiento
    // por defecto: su caso lo cubren el cierre limpio y el autoguardado.
    std::signal(SIGSEGV, emergencySaveHandler);  // Segmentation fault
    std::signal(SIGABRT, emergencySaveHandler);  // Abort
    std::signal(SIGILL,  emergencySaveHandler);  // Illegal instruction
    std::signal(SIGFPE,  emergencySaveHandler);  // Floating point exception

    // ⭐ Y EL DE VERDAD: el filtro SEH.
    //
    // Las señales de C no ven una violacion de acceso en Windows. Sin esto, el
    // juego se cerraba en pleno mundo y lo unico que quedaba era un marcador
    // que decia "CRASH" sin decir de que. Ahora deja el codigo, la direccion y
    // que se intentaba tocar.
    SetUnhandledExceptionFilter(filtroExcepcion);

    // ⭐ Y LA TERCERA VIA: una EXCEPCION DE C++ que nadie captura.
    //
    // Ni las señales ni el filtro SEH la ven. Cuando ocurre, la libreria llama
    // a std::terminate(), que llama a abort() y el proceso muere con codigo 3.
    //
    // Es el caso mas probable en este motor por un motivo concreto: hay HILOS
    // (dos de generacion, dos de guardado). Una excepcion que escape del cuerpo
    // de un hilo NO se puede capturar desde main -- mata el proceso entero
    // directamente, sin pasar por ningun catch.
    //
    // Aqui se apunta el mensaje de la excepcion, que suele decir exactamente
    // que paso (un `bad_alloc`, un `out_of_range` de un vector, un `.at()` que
    // se salio de rango).
    std::set_terminate([]() {
        if (g_crashMarkerFd >= 0) {
            char buf[512];
            int n = _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                                "CRASH\ntipo=excepcion C++ no capturada\n");

            // Si hay una excepcion viva, se le saca el mensaje. Va en
            // try/catch porque rethrow desde terminate puede volver a lanzar.
            try {
                auto ex = std::current_exception();
                if (ex) std::rethrow_exception(ex);
            } catch (const std::exception& e) {
                n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE,
                                 "que=%s\n", e.what());
            } catch (...) {
                n += _snprintf_s(buf + n, sizeof(buf) - n, _TRUNCATE,
                                 "que=(tipo desconocido)\n");
            }

            if (n > 0) {
                _write(g_crashMarkerFd, buf, (unsigned)n);
                _commit(g_crashMarkerFd);
            }
        }
        std::abort();
    });

    std::cout << "Detector de crashes instalado (marcador: " << g_crashMarkerPath << ")" << std::endl;
}
