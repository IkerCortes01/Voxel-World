// ============================================================================
// ⭐ MAIN.CPP -- EL ARRANQUE Y EL BUCLE PRINCIPAL
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "Motor.h"

static void initLogging() {
    namespace fs = std::filesystem;

    const char* localAppData = getenv("LOCALAPPDATA");
    fs::path logDir = (localAppData && *localAppData)
        ? fs::path(localAppData) / "VoxelWorld"
        : fs::path(getGameRootPath()) / "logs";

    std::error_code ec;
    fs::create_directories(logDir, ec);
    const fs::path logFile = logDir / "log.txt";

    if (freopen(logFile.string().c_str(), "w", stdout)) {
        _dup2(_fileno(stdout), _fileno(stderr));
    }

    // Sin buffer: si el juego se cierra de golpe, el log ya está completo en
    // disco en lugar de perderse lo último, que es justo lo que interesa.
    setvbuf(stdout, nullptr, _IONBF, 0);
    setvbuf(stderr, nullptr, _IONBF, 0);

    g_logFilePath = logFile.string();
    std::cout << "=== Voxel World " << versionDelJuego()
              << " (build " << fechaDelBuild() << ") ===" << std::endl;
    std::cout << "=== Log: " << g_logFilePath << " ===" << std::endl;
}
// La caja con la que se choca en una casilla: la del bloque y, si se le ha
// juntado algo, lo que abarcan todos juntos.
bool cajaDeCeldaMundo(BlockType type, int x, int y, int z,
                      float& minX, float& minY, float& minZ,
                      float& maxX, float& maxY, float& maxZ) {
    const bool propia = nopalHitboxMundo(type, x, y, z, minX, minY, minZ, maxX, maxY, maxZ);
    const std::vector<CeldasJuntas::Junto>& juntos = g_celdasJuntas.de(x, y, z);
    if (juntos.empty()) return propia;
    if (!propia) { minX = minY = minZ = 0.0f; maxX = maxY = maxZ = 1.0f; }
    for (const CeldasJuntas::Junto& j : juntos) {
        CeldasJuntas::Caja c[4];
        const int n = cajasDeCosa(j.tipo, j.y0, c);
        for (int k = 0; k < n; ++k) {
            if (c[k].x0 < minX) minX = c[k].x0;
            if (c[k].y0 < minY) minY = c[k].y0;
            if (c[k].z0 < minZ) minZ = c[k].z0;
            if (c[k].x1 > maxX) maxX = c[k].x1;
            if (c[k].y1 > maxY) maxY = c[k].y1;
            if (c[k].z1 > maxZ) maxZ = c[k].z1;
        }
    }
    return true;
}
static CargaDeArranque g_cargaDeArranque;


// ⭐ CUANTO TARDA EN ABRIR. Cada paso del arranque deja su marca en
// arranque.log (junto al juego): asi se ve DONDE se va el tiempo en vez de
// suponerlo. Son unas pocas lineas y se reescribe en cada arranque.
//
// ⭐ EN MICROSEGUNDOS Y DESDE QUE ARRANCA EL PROCESO. PEDIDO: "que mejore ...
// el tiempo de carga en microsegundos". Antes contaba con glfwGetTime, que
// empieza en glfwInit: lo de antes (CRT, log, opciones) no salia. Ahora es
// steady_clock, que en MSVC es QueryPerformanceCounter (100 ns), con el cero
// al cargar el .exe. Con VOXELWORLD_BENCH o VW_CARGA=1 cada marca sale
// ademas en log.txt como "[CARGA]", para comparar corridas del banco.
static const auto g_relojDelProceso = std::chrono::steady_clock::now();
static double usDesdeElInicio() {
    return std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now() - g_relojDelProceso).count();
}
static double g_cronoArranqueAntes = 0.0;
static bool g_cronoArranqueAbierto = false;
void marcaDeArranque(const char* paso) {
    const double us = usDesdeElInicio();
    if (FILE* f = fopen("arranque.log", g_cronoArranqueAbierto ? "ab" : "wb")) {
        fprintf(f, "%11.0f us  (+%10.0f)  %s\n", us, us - g_cronoArranqueAntes, paso);
        fclose(f);
    }
    static const bool alLog = getenv("VOXELWORLD_BENCH") || getenv("VW_CARGA");
    if (alLog) {
        std::cout << "[CARGA] " << (long long)us << " us (+" << (long long)(us - g_cronoArranqueAntes)
                  << ")  " << paso << std::endl;
    }
    g_cronoArranqueAbierto = true;
    g_cronoArranqueAntes = us;
}
static AudioDeArranque g_audioDeArranque;

int main() {
    // Lo primero: sin consola, hasta los errores del arranque se perderían.
    initLogging();

    // Las opciones del menu de pausa, de la partida anterior.
    Opciones::cargar(g_opciones, rutaOpciones());
    // Sin esto Windows duerme en escalones de ~15 ms, y el limite de FPS no
    // podria acertar con 60 o 144.
    timeBeginPeriod(1);
    Muestreo::arrancar();   // solo con VW_MUESTREO=1

    // ⭐ INSTALAR SIGNAL HANDLERS PARA GUARDADO DE EMERGENCIA
    setupSignalHandlers();

    marcaDeArranque("proceso: CRT, log, opciones y señales");
    // El dispositivo de audio, en otro hilo desde ya (ver AudioDeArranque):
    // waveOutOpen no necesita ni GLFW ni la ventana.
    g_audioDeArranque.empezar();
    if (!glfwInit()) {
        fatalError("Voxel World - Error al iniciar",
                   "No se pudo inicializar GLFW.\n"
                   "Comprueba que los controladores de la tarjeta grafica esten instalados.");
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);

    // ⭐ SIN MSAA: ERA LA FASE MAS CARA DEL FRAME
    //
    // Estaba en GLFW_SAMPLES=4 (antialiasing 4x). Eso obliga a la GPU a
    // calcular CADA PIXEL CUATRO VECES y a resolver el multisample al
    // presentar, y el coste no aparece en el render sino en el SWAP, que es
    // donde el driver se bloquea esperando a la tarjeta.
    //
    // Medido en este equipo (Intel HD 4000, una integrada de 2012):
    //     render = 7,8 ms   swap = 11,3 ms   -> 47 FPS
    // El swap era la fase MAS cara del frame, mas que dibujar el mundo entero.
    //
    // Y es justo el efecto que menos aporta aqui: en un juego de voxeles los
    // bordes son rectos y verticales, y la textura es pixel-art. El
    // antialiasing suaviza precisamente lo que se quiere ver nitido.
    //
    // 0 = desactivado. Es, con diferencia, el cambio que mas FPS da por linea.
    glfwWindowHint(GLFW_SAMPLES, 0);

    // Pruebas: VOXELWORLD_VENTANA=1920x1000 abre la ventana con ese tamano (para
    // ver el inventario a escala, InventarioLayout::escalaPantalla, sin tocarla).
    int anchoVentana = 1280, altoVentana = 720;
    if (const char* v = getenv("VOXELWORLD_VENTANA")) {
        int a = 0, b = 0;
        if (sscanf(v, "%dx%d", &a, &b) == 2 && a >= 320 && b >= 240) { anchoVentana = a; altoVentana = b; }
    }
    marcaDeArranque("glfwInit");
    // ⭐ EL DISPOSITIVO DE AUDIO SE ABRE EN PARALELO (waveOutOpen tarda de 0,2 a
    // casi 2 s, todo espera del servicio de audio). Ya va en su hilo desde
    // antes de glfwInit, y se recoge cuando esta: ver AudioDeArranque.
    GLFWwindow* window = glfwCreateWindow(anchoVentana, altoVentana, "Voxel World - Sandbox Infinito", NULL, NULL);
    if (!window) {
        fatalError("Voxel World - Error al iniciar",
                   "No se pudo crear la ventana de OpenGL.\n"
                   "El equipo necesita soporte de OpenGL 2.1 o superior.");
        glfwTerminate();
        return -1;
    }

    // ========================================================================
    // ⭐ EL ICONO DE LA VENTANA: EL BLOQUE DE PASTO
    // ========================================================================
    // Sin esto la ventana sale con el icono generico de Windows, que es lo que
    // se veia en la barra de tareas.
    //
    // El PNG lo genera `tools/generar_icono.py` proyectando las texturas
    // REALES del pasto sobre un cubo isometrico. Se genera y no se dibuja a
    // mano a proposito: asi el icono ES el bloque, y si manana cambia la
    // textura del pasto basta con volver a correr el script. Es el mismo
    // criterio que ya sigue el icono del pecari en el inventario.
    //
    // ⚠️ Se pasa por getGameRootPath() y no por una ruta relativa: `saves/`
    // ya dio ese problema (ver PENDIENTES 3.2) y lanzar el juego desde otra
    // carpeta dejaria la ventana sin icono en silencio.
    //
    // Que falle no es motivo para no arrancar: si el PNG no esta, Windows
    // pone el suyo y el juego sigue igual de jugable.
    {
        const std::string rutaIcono = gamePath("resourcepacks/Textures/UI/icono.png");
        int iw = 0, ih = 0, icanales = 0;
        // ⚠️ SIN VOLTEAR. El resto del motor carga con
        // stbi_set_flip_vertically_on_load(true) porque OpenGL tiene el origen
        // abajo, pero GLFW espera el icono con el origen ARRIBA, como el PNG.
        // Dejarlo volteado ponia el bloque del reves en la barra de tareas.
        // Con el volteo del HILO (render/StbVolteo.h): el global no cuenta en un
        // hilo que ya puso el suyo. Y el global, a su valor de reposo para
        // siempre (antes cada carga lo dejaba en true): un hilo que no ponga el
        // suyo sigue viendo lo de siempre.
        StbVolteo::iniciarGlobal();
        unsigned char* pix = StbVolteo::cargar(rutaIcono.c_str(), &iw, &ih,
                                               &icanales, STBI_rgb_alpha, false);
        if (pix) {
            GLFWimage img;
            img.width  = iw;
            img.height = ih;
            img.pixels = pix;
            glfwSetWindowIcon(window, 1, &img);
            stbi_image_free(pix);
            std::cout << "[ICONO] " << iw << "x" << ih << std::endl;
        } else {
            std::cout << "[ICONO] no se encontro " << rutaIcono
                      << " (la ventana usara el icono del sistema)" << std::endl;
        }
    }

    marcaDeArranque("ventana y contexto GL (glfwCreateWindow + icono)");
    glfwMakeContextCurrent(window);
    TiempoGPU::iniciar([](const char* n) { return (void*)glfwGetProcAddress(n); });

    // ========================================================================
    // ⭐ SIN VSYNC: ES LO QUE IMPEDIA PASAR DE 33 FPS
    // ========================================================================
    // Con VSync (swapInterval 1) el juego SOLO puede ir a los divisores del
    // refresco del monitor: en uno de 60 Hz, a 60, 30, 20 o 15 FPS. No hay
    // nada en medio. Si un frame tarda 17 ms -- una miseria por encima de los
    // 16,6 que caben en 60 Hz -- el swap espera al siguiente refresco entero
    // y el juego cae a 30 CLAVADOS.
    //
    // Eso era exactamente lo que se medía: 33 FPS de media con el peor frame
    // en 31-32 ms, que es medio refresco de 60 Hz bordado. El motor no iba
    // lento: iba esperando.
    //
    // Quitándolo, cada frame se muestra en cuanto está, y el framerate es el
    // que de verdad da la máquina -- 40, 47, lo que salga -- en vez de saltar
    // entre 60 y 30.
    //
    // El coste es el tearing (la imagen puede partirse en movimiento). A
    // cambio se ganan los FPS pedidos y, de propina, menos latencia de
    // entrada: el ratón responde antes porque no se encola un frame de espera.
    glfwSwapInterval(g_opciones[Opciones::VSYNC]);

    // VBO OPTIMIZATION: Cargar extensiones de VBO
    std::cout << "Cargando extensiones VBO..." << std::endl;
    loadVBOFunctions();
    marcaDeArranque("funciones GL");

    // ========================================================================
    // ⭐ EL CAMINO MODERNO DEL TERRENO: ARRAY DE TEXTURAS + SHADER
    // ========================================================================
    // Es opcional a proposito. Si esta maquina no lo soporta -- o si el
    // jugador pone VOXELWORLD_ARRAY=0 para comparar -- el motor dibuja por el
    // camino de siempre, una llamada por textura y por chunk. Ver
    // render/TerrenoGL.h para el porque de un array y no de un atlas.
    {
        const char* apagar = getenv("VOXELWORLD_ARRAY");
        const bool quiere = !(apagar && apagar[0] == '0');
        if (quiere && Render::cargarFunciones()) {
            g_progConRecorte = Render::crearPrograma(true);
            g_progMacizo = Render::crearPrograma(false);
            if (!g_progMacizo.valido()) g_progMacizo = g_progConRecorte;   // por si acaso: el de siempre
            g_progTerreno = g_progConRecorte;
        }
        marcaDeArranque("shaders del terreno (compilar y enlazar)");
        // El cuerpo del jugador: si faltan sus texturas en la cache comprimida,
        // se llenan desde ya en otro hilo (ver CuerpoEnFondo).
        CuerpoEnFondo::empezar(window);
        if (g_progTerreno.valido()) {
            std::cout << "[TERRENO] Shader de terreno listo." << std::endl;
        } else {
            std::cout << "[TERRENO] Sin shader: se dibuja por el camino de "
                         "siempre (una llamada por textura)." << std::endl;
        }
    }

    // ========================================================================
    // ⭐ QUE MAQUINA ES ESTA
    // ========================================================================
    // Va AQUI y no antes porque glGetString necesita un contexto de OpenGL ya
    // creado: sin el devuelve nullptr.
    //
    // De aqui sale la distancia de render, los hilos de trabajo y el
    // presupuesto de mallado. Antes eran constantes pensadas para la maquina
    // de desarrollo, lo que significaba que en un equipo mas lento el juego
    // iba a tirones y en uno mejor desperdiciaba tarjeta.
    //
    // El perfil es solo el PUNTO DE PARTIDA: el regulador adaptativo lo afina
    // en caliente con los FPS reales. Reconocer la GPU evita los primeros
    // segundos de tirones que costaria descubrirlo midiendo.
    {
        const char* glRenderer = (const char*)glGetString(GL_RENDERER);
        const char* glVendor   = (const char*)glGetString(GL_VENDOR);
        // La version real que entrega el driver (se pide 2.1, pero en
        // compatibilidad suele darse la mas alta que soporta). Decide si hay
        // sitio para shaders y texturas en array.
        {
            const char* v = (const char*)glGetString(GL_VERSION);
            // 0x8B8C = GL_SHADING_LANGUAGE_VERSION. El gl.h de Windows se
            // quedo en OpenGL 1.1 y no declara la constante.
            const char* s = (const char*)glGetString(0x8B8C);
            std::cout << "[GL] version=" << (v ? v : "?")
                      << " glsl=" << (s ? s : "?") << std::endl;
        }

        // RAM del sistema, en MB. Si la consulta falla se pasa 0 y el
        // clasificador lo trata como "no se sabe" (o sea, prudente).
        uint64_t ramMB = 0;
        MEMORYSTATUSEX mem;
        mem.dwLength = sizeof(mem);
        if (GlobalMemoryStatusEx(&mem)) {
            ramMB = (uint64_t)(mem.ullTotalPhys / (1024ull * 1024ull));
        }

        g_perfil = Render::detectar(glRenderer, glVendor,
                                    std::thread::hardware_concurrency(),
                                    ramMB);
        g_perfil.fpsMinimo = Opciones::fpsMinimo(g_opciones);

        std::cout << "======================================" << std::endl;
        std::cout << "  HARDWARE DETECTADO" << std::endl;
        std::cout << "======================================" << std::endl;
        std::cout << "GPU:        " << g_perfil.descripcionGPU << std::endl;
        std::cout << "Nucleos:    " << std::thread::hardware_concurrency()
                  << "   RAM: " << ramMB << " MB" << std::endl;
        std::cout << "Nivel:      " << Render::nombreNivel(g_perfil.nivel)
                  << std::endl;
        std::cout << "Distancia:  " << g_perfil.distanciaRender << " chunks"
                  << std::endl;
        std::cout << "Hilos:      " << g_perfil.hilosTrabajo << std::endl;
        std::cout << "Objetivo:   " << g_perfil.fpsObjetivo << " FPS"
                  << std::endl;
        std::cout << "======================================" << std::endl;
    }

    // Inicializar TextureManager (debe hacerse DESPUÉS de crear contexto OpenGL)
    std::cout << "Inicializando sistema de texturas..." << std::endl;
    marcaDeArranque("deteccion del hardware (glGetString, RAM, perfil)");
    g_textureManager = new TextureManager();
    // El array de texturas ANTES de cargar nada: asi cada textura que se
    // cargue se copia a su capa sobre la marcha (ver registrarCapa).
    g_textureManager->crearArrayTexturas();
    marcaDeArranque("array de texturas");
    g_cargaDeArranque.preparar();      // se apunta lo que hay que cargar; se carga con el menu abierto
    marcaDeArranque("texturas apuntadas");
    // ⭐ Y el barrido exhaustivo: sin esto, la primera vez que el mesher pide
    // una textura no listada lo hace desde un worker y recibe 0 -- que es el
    // parpadeo al romper un bloque. Ver precargarTodasLasCaras().

    // ⭐⭐⭐ PRECARGA DE TEXTURAS DE ITEMS
    // Registra TODOS los BlockType (no solo 1..15 como antes, que dejaba sin
    // textura los items nuevos: hoz, carbón, zinc, cobre...). A partir de
    // aquí el render resuelve siempre por caché, sin tocar el disco.
    std::cout << "Pre-cargando texturas de items para hotbar..." << std::endl;
    std::cout << "Sistema de texturas listo!" << std::endl;

    // ⭐ Inicializar SoundManager
    std::cout << "Inicializando sistema de audio..." << std::endl;
    g_soundManager = new SoundManager();
    marcaDeArranque("SoundManager");
    std::cout << "Sistema de audio listo! (Sonidos: pasos, romper, colocar)" << std::endl;


    // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Try-catch en inicialización de GameState
    try {
        g_gameState = new GameState();
        marcaDeArranque("GameState");

        // Mostrar la semilla del mundo
        std::cout << "======================================" << std::endl;
        std::cout << "  VOXEL WORLD - SANDBOX INFINITO" << std::endl;
        std::cout << "======================================" << std::endl;
        std::cout << "Seed del mundo: " << g_gameState->world.getSeed() << std::endl;
        std::cout << "Guarda esta semilla para regenerar este mundo!" << std::endl;
        std::cout << "======================================" << std::endl;

        // ⭐ El mundo adopta la distancia de render que decidio el perfil.
        // Tiene que ser DESPUES de crearlo (obviamente) y despues de detectar
        // el hardware, que ocurre en cuanto hay contexto de OpenGL.
        g_gameState->world.aplicarPerfil(g_perfil);
        g_gameState->renderDistance = g_perfil.distanciaRender;
    } catch (const std::exception& e) {
        // El "Presiona Enter" no servía de nada: sin consola, cin.get() vuelve
        // por EOF al instante y la ventana se cerraba sola.
        fatalError("Voxel World - Error al iniciar",
                   std::string("No se pudo crear el estado del juego:\n") + e.what());
        return -1;
    }

    // ========================================================================
    // INICIALIZAR EL CHARACTER CONTROLLER
    // ========================================================================
    // Debe crearse DESPUÉS de GameState, porque necesita una referencia al
    // mundo. El adaptador traduce las consultas de la física a getBlock().
    try {
        g_worldQuery = new EngineWorldAdapter(
            &g_gameState->world,
            isBlockSolid,      // predicado de solidez del motor
            BLOCK_WATER,
            BLOCK_LAVA,
            BLOCK_AIR,         // placeholder de escalera
            false              // aún no existe un bloque escalera
        );
        // Hitbox propia para los bloques que no llenan su voxel (cladodio y
        // fruto del nopal). Consulta el mundo para conocer los vecinos, que
        // son los que determinan la forma.
        g_worldQuery->setBlockBoxProvider(&cajaDeCeldaMundo);
        g_worldQuery->setLiquidProviders(&nivelDeLiquidoMundo, &corrienteDeLiquidoMundo);   // el agua, por nivel y con corriente
        g_worldQuery->setBlockBoxesProvider(&cajasDeCeldaMundo);      // caja a caja: por los huecos se pasa

        g_playerController = new PlayerSys::PlayerController(g_worldQuery);

        // Heredar la configuración que el jugador ya tenía en los menús.
        PlayerSys::MovementConfig& mc = g_playerController->getConfig();
        mc.mouseSensitivity = g_gameState->mouseSensitivity;
        mc.invertY          = g_gameState->invertYAxis;

        // Adoptar la posición inicial del jugador del motor.
        PlayerSys::pullFromEngine(*g_playerController, g_gameState->player);

        // Las 320 OPCIONES guardadas, a cada sistema (fisica, barras, sueno,
        // fauna, teclas...). Va aqui: necesita el controlador ya creado.
        aplicarOpcionEnVivo(-1);

        std::cout << "Character Controller inicializado (fisica a "
                  << (int)(1.0f / mc.fixedTimeStep) << " Hz)" << std::endl;

        // ---- AUDIO ----
        // Si el dispositivo no abre, el juego sigue sin sonido (no es fatal).
        marcaDeArranque("controlador de personaje y opciones");
        // Sin esperar al dispositivo: se recoge en cuanto acabe (ver
        // AudioDeArranque); el menu no lo necesita para salir.
        g_audioDeArranque.recoger(false);
    } catch (const std::exception& e) {
        std::cerr << "ERROR creando PlayerController: " << e.what() << std::endl;
        return -1;
    }

    // Inicializar botones del menú principal
    int width, height;
    glfwGetWindowSize(window, &width, &height);
    initMainMenuButtons(g_gameState, width, height);
    marcaDeArranque("controlador, pasos y botones del menu");

    glfwSetKeyCallback(window, keyCallback);
    glfwSetCharCallback(window, charCallback);
    glfwSetCursorPosCallback(window, mouseCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetScrollCallback(window, scrollCallback);  // ⭐ Scroll para cambiar slots

    // Cursor visible en el menú principal
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);

    // Configuración OpenGL mejorada para eliminar artefactos
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);  // Mejor manejo de z-fighting
    glDepthMask(GL_TRUE);

    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);  // Counter-clockwise es el frente

    // Configuración de alpha blending para transparencias
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Habilitar alpha testing para descartar píxeles completamente transparentes
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.1f);

    glClearColor(0.53f, 0.81f, 0.92f, 1.0f);
    glClearDepth(1.0);

    // ⭐⭐⭐ PROTECCIÓN CRÍTICA: Envolver generación de mundo en try-catch
    std::cout << "Generando mundo inicial alrededor del origen..." << std::endl;

    try {
        // ⭐ MEJORADO: Pasar ventana para procesar mensajes de Windows (evita "No responde")
        // OPTIMIZADO: 5x5 = 25 chunks (radio de 2) - Inicio más rápido
        // (El terreno inicial ya no se genera aqui, con la ventana en blanco:
        // lo hace CargaDeArranque por pasos, con el menu abierto.)

        // Construir todos los meshes
        std::cout << "🎨 Paso 2/3: Construyendo meshes..." << std::endl;

        // Marcar que la generación inicial ha terminado (activa rebuilds inmediatos)
        std::cout << "✨ Paso 3/3: Finalizando generación..." << std::endl;


    } catch (const std::exception& e) {
        std::cerr << "\n╔════════════════════════════════════════╗" << std::endl;
        std::cerr << "║  ❌ ERROR CRÍTICO AL GENERAR MUNDO     ║" << std::endl;
        std::cerr << "╚════════════════════════════════════════╝" << std::endl;
        std::cerr << "Error: " << e.what() << std::endl;
        std::cerr << "\n⚠️ Intentando recuperación..." << std::endl;

        // Intento de recuperación: Generar un mundo mínimo
        try {
            std::cout << "🔄 Generando mundo mínimo de emergencia..." << std::endl;
            g_gameState->world.getOrCreateChunk(Vec3i(0, 0, 0));
            g_gameState->world.finishInitialGeneration();
            std::cout << "✅ Mundo mínimo generado - El juego puede continuar" << std::endl;
        } catch (...) {
            fatalError("Voxel World - Error al generar el mundo",
                       "Fallo la generacion del terreno y tambien el intento de\n"
                       "recuperacion con un mundo minimo.");
            return -1;
        }
    }

    /* COMENTADO: El spawn ahora se hace al crear/cargar mundo, no al inicio
    // SISTEMA DE SPAWN SEGURO - El jugador SIEMPRE aparece en superficie
    std::cout << "Buscando posicion de spawn segura..." << std::endl;

    bool foundSafeSpawn = false;
    int spawnX = 0;
    int spawnZ = 0;
    int spawnY = 0;

    // Buscar en espiral desde el centro
    for (int radius = 0; radius <= 32 && !foundSafeSpawn; radius++) {
        for (int dx = -radius; dx <= radius && !foundSafeSpawn; dx++) {
            for (int dz = -radius; dz <= radius && !foundSafeSpawn; dz++) {
                // Solo buscar en el borde del radio actual (optimización)
                if (abs(dx) != radius && abs(dz) != radius) continue;

                int testX = dx;
                int testZ = dz;

                // Buscar la superficie desde arriba
                for (int y = CHUNK_HEIGHT - 1; y >= 1; y--) {
                    BlockType currentBlock = g_gameState->world.getBlock(testX, y, testZ);
                    BlockType blockBelow = g_gameState->world.getBlock(testX, y - 1, testZ);
                    BlockType blockAbove = g_gameState->world.getBlock(testX, y + 1, testZ);
                    BlockType blockAbove2 = g_gameState->world.getBlock(testX, y + 2, testZ);

                    // Condiciones para un spawn seguro:
                    // 1. Bloque actual es AIRE (no spawneamos dentro de bloques)
                    // 2. Bloque debajo es SÓLIDO (no AIRE, no AGUA)
                    // 3. Bloque encima es AIRE (espacio para la cabeza)
                    // 4. 2 bloques encima es AIRE (espacio completo)

                    bool currentIsAir = (currentBlock == BLOCK_AIR);
                    bool belowIsSolid = (blockBelow != BLOCK_AIR && blockBelow != BLOCK_WATER);
                    bool aboveIsAir = (blockAbove == BLOCK_AIR);
                    bool above2IsAir = (blockAbove2 == BLOCK_AIR);

                    // NO spawneamos en agua
                    bool notInWater = (currentBlock != BLOCK_WATER &&
                                      blockAbove != BLOCK_WATER &&
                                      blockAbove2 != BLOCK_WATER);

                    if (currentIsAir && belowIsSolid && aboveIsAir && above2IsAir && notInWater) {
                        // Verificar que NO sea una cueva (debe tener cielo encima)
                        bool hasSky = true;
                        for (int checkY = y + 3; checkY < CHUNK_HEIGHT; checkY++) {
                            BlockType skyBlock = g_gameState->world.getBlock(testX, checkY, testZ);
                            if (skyBlock != BLOCK_AIR && skyBlock != BLOCK_WATER) {
                                hasSky = false;
                                break;
                            }
                        }

                        if (hasSky) {
                            // ENCONTRADO! Posición segura
                            spawnX = testX;
                            spawnY = y;
                            spawnZ = testZ;
                            foundSafeSpawn = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    if (foundSafeSpawn) {
        g_gameState->player.position.x = spawnX + 0.5f;
        g_gameState->player.position.y = spawnY + 0.1f;  // Pequeño offset para estar sobre el bloque
        g_gameState->player.position.z = spawnZ + 0.5f;
        syncControllerFromPlayer();  // el controlador adopta el spawn
        std::cout << "Spawn seguro encontrado en: X=" << spawnX
                  << ", Y=" << spawnY << ", Z=" << spawnZ << std::endl;
    } else {
        // Fallback: buscar cualquier superficie (sin verificación de cielo)
        std::cout << "ADVERTENCIA: No se encontro spawn ideal, usando fallback..." << std::endl;
        for (int y = CHUNK_HEIGHT - 1; y >= 10; y--) {
            BlockType current = g_gameState->world.getBlock(0, y, 0);
            BlockType below = g_gameState->world.getBlock(0, y - 1, 0);

            if (current == BLOCK_AIR && below != BLOCK_AIR && below != BLOCK_WATER) {
                g_gameState->player.position.y = y + 0.1f;
                syncControllerFromPlayer();
                std::cout << "Spawn fallback en Y=" << y << std::endl;
                break;
            }
        }
    }

    std::cout << "Jugador spawneado en Y=" << g_gameState->player.position.y << std::endl;
    std::cout << "¡Mundo listo!" << std::endl;
    */ // FIN DEL COMENTARIO - El spawn ahora se hace al crear/cargar mundo


    double lastTime = glfwGetTime();
    int frameCount = 0;
    double fpsTimer = 0;

    // ========================================================================
    // INTERCEPTOR DE CIERRE DE VENTANA
    // ========================================================================
    // Al pulsar la X estando DENTRO de un mundo, no se cierra de golpe:
    // se cancela el cierre, se guarda con la animación rápida y solo
    // entonces se sale. Así no se pierde el progreso.
    //
    // En el menú principal la X cierra de inmediato (no hay nada que guardar).
    glfwSetWindowCloseCallback(window, [](GLFWwindow* w) {
        if (!g_gameState) return;   // sin estado: dejar que se cierre

        // Dentro de un mundo y aún sin guardar -> interceptar.
        if (g_gameState->screenState == SCREEN_IN_GAME &&
            !g_gameState->currentWorldName.empty() &&
            !g_gameState->isSaving) {

            // CANCELAR el cierre: el bucle sigue vivo para poder dibujar la
            // animación de guardado.
            glfwSetWindowShouldClose(w, GLFW_FALSE);

            g_gameState->isSaving = true;
            g_gameState->savingTimer = 0.45f;      // animación rápida
            g_gameState->returnToMenuAfterSave = false;
            g_gameState->quitAfterSave = true;     // salir al terminar
            g_gameState->showSavingIndicator = true;
            g_gameState->savingIndicatorTimer = 1.0f;

            std::cout << "Cierre solicitado: guardando el mundo antes de salir..." << std::endl;
        }
        // En cualquier otro caso (menú, ya guardando) se permite el cierre.
    });

    // Tiempos por fase del frame. Viven FUERA del bucle a proposito: el titulo
    // de la ventana se actualiza una vez por segundo, en un punto del bucle
    // ANTERIOR a donde se calculan estos valores. Declarados dentro, se
    // reiniciaban a 0 en cada frame y el titulo mostraba siempre
    // "Phys:0.0ms Chunks:0.0ms Render:0.0ms" — metricas que parecian reales y
    // no lo eran. Fuera del bucle conservan la medida del frame anterior, que
    // es justo lo que un indicador por segundo necesita.
    double physics_ms = 0, chunks_ms = 0, render_ms = 0;
    // El tiempo del swap: ver la nota junto a glfwSwapBuffers.
    double swap_ms = 0;

    // ========================================================================
    // ⭐ ARRANQUE DIRECTO A UN MUNDO, PARA MEDIR RENDIMIENTO
    // ========================================================================
    // Con VOXELWORLD_BENCH=<nombre de mundo> el juego entra solo en ese mundo
    // al arrancar, sin pasar por los menus.
    //
    // POR QUE HACE FALTA: las cifras del menu principal no valen para nada --
    // alli no hay mundo, y el desglose del frame sale "chunks=0 render=0".
    // Medir de verdad exigia entrar a mano cada vez, que ademas da numeros
    // distintos segun donde acabe el jugador.
    //
    // Con esto, medir el rendimiento es repetible y comparable entre cambios,
    // que es la unica forma de saber si una optimizacion sirvio de algo. Es
    // justo lo que le faltaba a los doce documentos de FPS que se escribieron
    // sin haber medido nada.
    //
    // No afecta al juego normal: sin la variable puesta, no hace nada.
    {
        const char* bench = getenv("VOXELWORLD_BENCH");
        if (bench && *bench) {
            scanSavedWorlds(g_gameState);
            int idx = -1;
            for (size_t i = 0; i < g_gameState->savedWorlds.size(); i++) {
                if (g_gameState->savedWorlds[i].name == bench) {
                    idx = (int)i;
                    break;
                }
            }
            if (idx >= 0) {
                std::cout << "[BENCH] Arrancando directo en '" << bench
                          << "'" << std::endl;
                loadWorld(g_gameState, idx, (float)glfwGetTime());

                // ⭐ HORA FIJA: VOXELWORLD_BENCH_HORA=18.2 arranca a esa hora.
                // Sin ella el cielo sale el que tuviera el mundo guardado, y no
                // se puede comparar un atardecer con otro. Va despues de cargar
                // porque loadWorld pone la hora del mundo.
                if (const char* hora = getenv("VOXELWORLD_BENCH_HORA")) {
                    const double hh = atof(hora);
                    if (hh >= 0.0 && hh < 24.0) {
                        g_horaDelMundoSegundos = hh / 24.0 * SEGUNDOS_POR_DIA;
                        std::cout << "[BENCH] Hora clavada en " << hh << std::endl;
                    }
                }

                // ⭐ POSICION Y ORIENTACION FIJAS.
                //
                // Sin esto cada arranque deja al jugador donde lo dejo la
                // partida, y la carga cambia MUCHISIMO segun el sitio: se han
                // medido 250.000 caras en un arranque y 556.000 en el
                // siguiente. Comparar dos versiones del motor con esos
                // numeros no dice nada.
                //
                // Con posicion fija, dos ejecuciones miden la MISMA vista y
                // la diferencia que salga es del codigo, no del azar.
                // ⭐ DISTANCIA DE RENDER CLAVADA.
                //
                // Sin esto no se pueden comparar dos versiones: el regulador
                // reparte el rendimiento sobrante en ver mas lejos, asi que
                // la version mas rapida acaba dibujando MAS mundo y el frame
                // vuelve a costar igual. Medido: 35 chunks y 288.000 caras
                // frente a 59 y 643.000, en la misma vista, solo porque una
                // version aguantaba distancia 7 donde la otra cayo a 5.
                const char* distStr = getenv("VOXELWORLD_BENCH_DISTANCIA");
                if (distStr && *distStr) {
                    const int d = atoi(distStr);
                    if (d > 0) {
                        g_gameState->world.clavarDistancia(d);
                        std::cout << "[BENCH] Distancia de render clavada en "
                                  << d << std::endl;
                    }
                }

                const char* posStr = getenv("VOXELWORLD_BENCH_POS");
                if (posStr && *posStr) {
                    float bx = 0, by = 0, bz = 0, byaw = 0, bpitch = 0;
                    if (sscanf(posStr, "%f,%f,%f,%f,%f",
                               &bx, &by, &bz, &byaw, &bpitch) >= 3) {
                        g_gameState->player.position = Vec3(bx, by, bz);
                        g_gameState->player.yaw = byaw;
                        g_gameState->player.pitch = bpitch;
                        syncControllerFromPlayer();
                        std::cout << "[BENCH] Posicion fijada en "
                                  << bx << "," << by << "," << bz << std::endl;
                    }
                }
                // VOXELWORLD_BENCH_MIRAR=yaw,pitch: solo hacia donde mira, sin
                // mover al jugador. Para fotografiar el cielo.
                if (const char* mirar = getenv("VOXELWORLD_BENCH_MIRAR")) {
                    float myaw = 0, mpitch = 0;
                    if (sscanf(mirar, "%f,%f", &myaw, &mpitch) == 2) {
                        g_gameState->player.yaw = myaw;
                        g_gameState->player.pitch = mpitch;
                        syncControllerFromPlayer();
                    }
                }
            } else {
                std::cout << "[BENCH] No existe el mundo '" << bench
                          << "'" << std::endl;
            }
        }
    }

    // Cierre automatico tras N segundos, para poder medir sin dejar el juego
    // abierto a mano. Se lee una sola vez.
    const char* benchSegundosStr = getenv("VOXELWORLD_BENCH_SEGUNDOS");
    const double benchSegundos = benchSegundosStr ? atof(benchSegundosStr) : 0.0;
    const double benchInicio = glfwGetTime();

    // ⭐ FOTOS DE LOS MENUS, PARA PROBARLOS SIN TECLADO NI RATON
    //
    // El menu de pausa no se puede comprobar con un test (es dibujo), y
    // probarlo a mano exige tener la ventana delante y hacer clic. Con
    //   VOXELWORLD_BENCH_PAUSA=N   a los 14 s se abre la pausa en la pantalla N
    //                              (0 los 20 botones, 1 opciones, 2 estadisticas,
    //                               3 logros, 4 bugs, 5 info, 6 controles, 7 acerca)
    //   VOXELWORLD_BENCH_PAGINA=P  la pagina de estadisticas
    //   VOXELWORLD_BENCH_FOTO=ruta 3 s despues guarda el frame ENTERO, menu
    //                              incluido, en ese PNG
    // se ve lo que veria el jugador aunque la ventana este tapada.
    // VOXELWORLD_BENCH_REFINERIA=<clase 0..4>: a los 14 s abre la mesa de
    // refineria con tablones y un hacha puestos, para fotografiarla.
    const char* benchRefineriaStr = getenv("VOXELWORLD_BENCH_REFINERIA");
    bool benchRefineriaHecha = false;
    const char* benchHornoStr = getenv("VOXELWORLD_BENCH_HORNO");
    if (getenv("VOXELWORLD_BENCH_HIDRO")) g_hidroDebug = true;
    bool benchHornoHecho = false;
    const char* benchPausaStr = getenv("VOXELWORLD_BENCH_PAUSA");
    const char* benchPaginaStr = getenv("VOXELWORLD_BENCH_PAGINA");
    const char* benchFotoStr = getenv("VOXELWORLD_BENCH_FOTO");
    bool benchPausaHecha = false, benchFotoHecha = false;
    // Para las tomas que montan su propia escena: el jugador se queda clavado
    // mirandola y la foto sale unos segundos despues (el banco, si no, lo mueve).
    double benchFijoHasta = 0.0, benchFotoEn = -1.0;
    Vec3 benchFijoPos(0.0f, 0.0f, 0.0f);
    float benchFijoYaw = 0.0f, benchFijoPitch = 0.0f;
    Vec3i grifoK(0, -1, 0);   // escena 'K': donde esta el grifo (y < 0: ninguno)
    double grifoHasta = 0.0;   // hasta cuando repone (glfwGetTime)
    Vec3i pozoP(0, -1, 0);    // escena 'P': lo alto del pozo (y < 0: ninguno)
    int pozoFondoP = 0;
    // Escena 'C' (2026-12-17): las cascadas que se despiertan (ver mas abajo).
    Vec3i escenaD(0, -1, 0);  // escena 'D' (el derrame): centro del suelo (y < 0: ninguna)
    double escenaDT0 = 0.0;   // cuando se suelta el agua (glfwGetTime)
    int escenaDPaso = 0;
    // escena 'N' (el nado, 2026-12-22): centro de la poza y cuando empieza el guion.
    Vec3i escenaN(0, -1, 0);
    double escenaNT0 = 0.0;
    Vec3i escenaC(0, -1, 0);  // x0, base, z0 de la escena (y < 0: ninguna)
    double escenaCT0 = 0.0;   // cuando se abren los huecos (glfwGetTime)
    int escenaCPaso = 0;      // que eventos ya se hicieron
    // VOXELWORLD_BENCH_FOTO_SEG=N: a los N segundos en vez de a los 17 (el arranque
    // se come casi todos: a los 17 el mundo apenas ha empezado a cargar).
    const double benchFotoSeg = getenv("VOXELWORLD_BENCH_FOTO_SEG") ? atof(getenv("VOXELWORLD_BENCH_FOTO_SEG")) : 17.0;

    // ⭐ CAMINAR SOLO, PARA MEDIR EL STREAMING
    //
    // La posicion fija de arriba sirve para comparar el coste de DIBUJAR una
    // misma vista. Pero el fallo que de verdad sufre el jugador --"solo se ven
    // los chunks del arranque"-- solo aparece MOVIENDOSE: es el pipeline de
    // carga el que se atasca, y con el jugador quieto no hay nada que cargar.
    //
    // Con VOXELWORLD_BENCH_CAMINAR=1 el jugador avanza en linea recta a
    // velocidad de carrera, que es el caso que llena las colas.
    const char* benchCaminarStr = getenv("VOXELWORLD_BENCH_CAMINAR");
    const bool benchCaminar = benchCaminarStr && *benchCaminarStr == '1';

    // ⭐ CON =3, PICANDO BLOQUES MIENTRAS ANDA.
    //
    // Es el caso que mide el coste de MODIFICAR el mundo, que es distinto del
    // de explorarlo: cada bloque roto dispara el recalculo de luz del chunk, la
    // costura con los vecinos y el remallado. Sin poder medirlo, "la
    // actualizacion al romper bloques va lenta" no se puede verificar.
    const bool benchPicar = benchCaminarStr && *benchCaminarStr == '3';

    // ⭐ Y CON =2, VOLANDO.
    //
    // Correr son 5,6 bloques/s; volar rapido son 21. Es una diferencia de casi
    // 4x, y el streaming se comporta de forma COMPLETAMENTE distinta: a pie el
    // pipeline va sobrado y a velocidad de vuelo el jugador adelanta al
    // terreno. Sin poder medir este caso, "carga brusca al volar" es un
    // sintoma que no se puede reproducir ni verificar.
    const bool benchVolar = benchCaminarStr && *benchCaminarStr == '2';

    // ⭐ PROTECCIÓN CONTRA CRASHES: Try-catch en el game loop
    try {
        while (!glfwWindowShouldClose(window)) {
            // Cierre automatico del banco de pruebas.
            if (benchSegundos > 0.0 &&
                glfwGetTime() - benchInicio > benchSegundos) {
                std::cout << "[BENCH] Fin de la medicion" << std::endl;
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }

            // VOXELWORLD_BENCH_CATALOGO="seccion,mini,texto": a los 14 s abre el
            // inventario creativo en esa seccion (para la foto).
            {
                static bool catalogoHecho = false;
                const char* bc = getenv("VOXELWORLD_BENCH_CATALOGO");
                if (bc && !catalogoHecho && g_gameState && g_gameState->screenState == SCREEN_IN_GAME &&
                    glfwGetTime() - benchInicio > 14.0) {
                    catalogoHecho = true;
                    int sec = 0, mini = 0;
                    char texto[64] = "";
                    sscanf(bc, "%d,%d,%63[^\n]", &sec, &mini, texto);
                    g_catalogo.e.irA(sec);
                    g_catalogo.e.miniRef() = mini;
                    g_catalogo.e.busca = texto;
                    g_gameState->inventoryOpen = true;
                    g_gameState->cursorLocked = false;
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
            }
            // VOXELWORLD_BENCH_SOLTAR=id (2026-12-17): a los 14 s pone ese huevo de
            // spawn en la mano y lo USA (placeBlock, el mismo camino que el clic
            // derecho): para la foto de un colibri recien soltado.
            {
                static bool soltarHecho = false;
                const char* bs = getenv("VOXELWORLD_BENCH_SOLTAR");
                if (bs && !soltarHecho && g_gameState && g_gameState->screenState == SCREEN_IN_GAME &&
                    glfwGetTime() - benchInicio > 14.0) {
                    soltarHecho = true;
                    InventorySlot& s = g_gameState->inventory.slots[(size_t)g_gameState->inventory.selectedSlot];
                    s.blockType = (BlockType)atoi(bs);
                    s.count = 2;
                    g_gameState->placeCooldown = 0.0f;
                    placeBlock(g_gameState);
                }
            }
            // VOXELWORLD_BENCH_RECETAS=1: a los 14 s abre el inventario con el
            // libro de recetas abierto (para la foto). =2 ademas da por
            // crafteados el hilo de ixtle y el hacha de pedernal (el
            // historial). VOXELWORLD_BENCH_RECETAS_BUSCAR=texto lo escribe en
            // el buscador. Como el ciclo de ordenes empieza al abrir, la foto a
            // los 20,7 s ensena el orden 1 de 2 y a los 22,2 s el 2 de 2.
            {
                static bool recetasHecho = false;
                const char* br = getenv("VOXELWORLD_BENCH_RECETAS");
                if (br && !recetasHecho && g_gameState && g_gameState->screenState == SCREEN_IN_GAME &&
                    glfwGetTime() - benchInicio > 14.0) {
                    recetasHecho = true;
                    if (atoi(br) == 2) {
                        libroAnotarCrafteo(g_gameState->currentWorldName, BLOCK_HILO_IXTLE);
                        libroAnotarCrafteo(g_gameState->currentWorldName, BLOCK_HACHA_PEDERNAL);
                    }
                    if (const char* bb = getenv("VOXELWORLD_BENCH_RECETAS_BUSCAR")) g_libro.busca = bb;
                    libroAbrir(true);
                    g_gameState->inventoryOpen = true;
                    g_gameState->cursorLocked = false;
                    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                }
            }
            // VOXELWORLD_BENCH_HORNO=1: a los 14 s pone un horno delante del
            // jugador, cargado y cociendo, y abre su pantalla (para la foto).
            if (benchHornoStr && !benchHornoHecho && g_gameState &&
                g_gameState->screenState == SCREEN_IN_GAME && glfwGetTime() - benchInicio > 14.0) {
                benchHornoHecho = true;
                const Vec3 pj = g_gameState->player.position;
                const Vec3 f = g_gameState->player.getForward();
                Vec3i ph((int)std::floor(pj.x + (f.x > 0.5f ? 2.0f : (f.x < -0.5f ? -2.0f : 0.0f))),
                         (int)std::floor(pj.y + 1.0f),
                         (int)std::floor(pj.z + (f.z > 0.5f ? 2.0f : (f.z < -0.5f ? -2.0f : 0.0f))));
                // Posado en el suelo, no flotando (un horno en el aire se cae).
                for (int k = 0; k < 6 && g_gameState->world.getBlock(ph.x, ph.y - 1, ph.z) == BLOCK_AIR; ++k) --ph.y;
                std::cout << "[BENCH] horno en " << ph.x << "," << ph.y << "," << ph.z << " jugador " << pj.x << ","
                          << pj.y << "," << pj.z << " debajo "
                          << (int)g_gameState->world.getBlock(ph.x, ph.y - 1, ph.z) << std::endl;
                g_gameState->world.setBlock(ph.x, ph.y, ph.z, BLOCK_HORNO);
                Horno::Estado& e = g_hornos[ph];
                e.entrada[0] = { BLOCK_RAW_COPPER, 6 };
                e.entrada[1] = { atoi(benchHornoStr) == 2 ? BLOCK_AIR : BLOCK_RAW_COPPER, atoi(benchHornoStr) == 2 ? 0 : 6 };
                e.combustible = { BLOCK_COAL_ITEM, 4 };
                e.salida[0] = { BLOCK_LINGOTE_LATON, 3 };
                e.salida[1] = { BLOCK_LADRILLO_BARRO, 12 };
                if (atoi(benchHornoStr) != 3) abrirHorno(g_gameState, ph);
            }

            // VOXELWORLD_BENCH_ITEMS=1: a los 14 s deja delante del jugador una
            // fila de items sueltos (para fotografiar como se dibujan).
            {
                static bool itemsBancoHechos = false;
                if (!itemsBancoHechos && getenv("VOXELWORLD_BENCH_ITEMS") && g_gameState &&
                    g_gameState->screenState == SCREEN_IN_GAME && glfwGetTime() - benchInicio > 14.0) {
                    itemsBancoHechos = true;
                    const Vec3 pj = g_gameState->player.position;
                    const Vec3 f = g_gameState->player.getForward();
                    const Vec3 lado(-f.z, 0.0f, f.x);
                    static const BlockType COSAS[7] = { BLOCK_PINA_PINO, BLOCK_PEDAZO_BARRO, BLOCK_LADRILLO_BARRO,
                                                        BLOCK_PEDAZO_ARCILLA, BLOCK_NOPAL_FRUTO, BLOCK_PINA_PINO,
                                                        BLOCK_LADRILLO_BARRO };
                    // =2: las HERRAMIENTAS (2026-12-13, para revisar sus modelos).
                    static const BlockType HERR[9] = { BLOCK_PICO_PIEDRA, BLOCK_HACHA_PIEDRA, BLOCK_MARTILLO_PIEDRA,
                                                       BLOCK_PALA_PIEDRA, BLOCK_LANZA_PIEDRA, BLOCK_PICO_COBRE,
                                                       BLOCK_HACHA_COBRE, BLOCK_PICO_PEDERNAL, BLOCK_DAGA_OBSIDIANA };
                    // =3 (2026-12-22): los HUEVOS Y CADAVERES de animal, para ver su modelo
                    // 3D suelto (dibujarAnimalComoItem).
                    static const BlockType ANIMALES[7] = { BLOCK_HUEVO_PECARI, BLOCK_HUEVO_PECARI_LABIOS,
                                                           BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI, BLOCK_HUEVO_COLIBRI_PICO_ANCHO,
                                                           BLOCK_HUEVO_COLIBRI_BERILO, BLOCK_CADAVER_PECARI_LABIOS,
                                                           BLOCK_CADAVER_COLIBRI_BERILO };
                    const bool animales = atoi(getenv("VOXELWORLD_BENCH_ITEMS")) == 3;
                    const bool herr = atoi(getenv("VOXELWORLD_BENCH_ITEMS")) == 2;
                    const int nCosas = herr ? 9 : 7;
                    for (int i = 0; i < nCosas; ++i) {
                        const float k = (float)(i - nCosas / 2) * (herr ? 0.55f : 0.75f);
                        g_gameState->dejarItem(Vec3(pj.x + f.x * 2.2f + lado.x * k, pj.y + 1.2f,
                                                    pj.z + f.z * 2.2f + lado.z * k), animales ? ANIMALES[i] : (herr ? HERR[i] : COSAS[i]));
                    }
                    // VOXELWORLD_BENCH_MANO=id: ese item en la mano (la casilla elegida).
                    if (const char* mano = getenv("VOXELWORLD_BENCH_MANO")) {
                        InventorySlot& s = g_gameState->inventory.slots[(size_t)g_gameState->inventory.selectedSlot];
                        s.blockType = (BlockType)atoi(mano);
                        s.count = 1;
                    }
                }
            }

            if (benchRefineriaStr && !benchRefineriaHecha && g_gameState &&
                g_gameState->screenState == SCREEN_IN_GAME && glfwGetTime() - benchInicio > 14.0) {
                benchRefineriaHecha = true;
                abrirRefineria(g_gameState);
                g_refineria.entrada = InventorySlot();
                g_refineria.entrada.blockType = BLOCK_PLANKS;
                g_refineria.entrada.count = 12;
                g_refineria.herramienta = InventorySlot();
                g_refineria.herramienta.blockType = BLOCK_HACHA_PIEDRA;
                g_refineria.herramienta.count = 1;
                g_refineria.clase = std::clamp(atoi(benchRefineriaStr), 0, 4);
                g_refineria.opcion = 0;
            }

            if (benchFotoEn > 0.0 && !benchFotoHecha && g_gameState) {
                static double ultimo = 0.0;
                if (glfwGetTime() - ultimo > 1.0) {
                    ultimo = glfwGetTime();
                    const Vec3i c0((int)std::floor(benchFijoPos.x) + 6, (int)std::floor(benchFijoPos.y) - 5, (int)std::floor(benchFijoPos.z));
                    std::cout << "[BENCH] t=" << glfwGetTime() << " pared ahora=" << (int)g_gameState->world.getBlock(c0.x - 5, c0.y + 1, c0.z)
                              << " agua=" << (int)g_gameState->world.getBlock(c0.x + 1, c0.y + 2, c0.z)
                              << " | jugador " << g_gameState->player.position.x << "," << g_gameState->player.position.y << "," << g_gameState->player.position.z
                              << " cargadoJug=" << g_gameState->world.chunkCargadoEn((int)std::floor(g_gameState->player.position.x), (int)std::floor(g_gameState->player.position.z))
                              << " c0=" << c0.x << "," << c0.y << "," << c0.z << " cargadoC0=" << g_gameState->world.chunkCargadoEn(c0.x, c0.z);
                    for (int yy = 60; yy <= 74; yy += 2) std::cout << " y" << yy << "=" << (int)g_gameState->world.getBlock(c0.x, yy, c0.z);
                    std::cout << std::endl;
                }
            }
            // La escena 'P': el perfil del agua del pozo al log cada 2 s (columna
            // por columna del corte central: '#' piedra, '.' aire, 1-8 el nivel).
            if (pozoP.y > 0 && g_gameState) {
                static double ultimoPozo = 0.0;
                if (glfwGetTime() - ultimoPozo > 2.0) {
                    ultimoPozo = glfwGetTime();
                    std::string perfil;
                    for (int y = pozoP.y + 1; y > pozoFondoP; --y) {
                        for (int dx = -1; dx <= 3; ++dx) {
                            const BlockType b = g_gameState->world.getBlock(pozoP.x + dx, y, pozoP.z);
                            const int v = Compuesto::Agua::esAgua(b) || b == BLOCK_WATER ? Compuesto::Agua::volumenDe(b) : -1;
                            perfil += b == BLOCK_AIR ? '.' : (v < 0 ? '#' : (char)('0' + (v + 31) / 32));
                        }
                        perfil += '|';
                    }
                    // Y el volumen total (de 256 por celda): el lago, el pozo y todo alrededor.
                    long long enLago = 0, enPozo = 0, fuera = 0;
                    for (int dx = -14; dx <= 17; ++dx)
                        for (int dz = -14; dz <= 14; ++dz)
                            for (int y = pozoFondoP - 30; y <= pozoP.y + 2; ++y) {
                                const BlockType b = g_gameState->world.getBlock(pozoP.x + dx, y, pozoP.z + dz);
                                if (!(Compuesto::Agua::esAgua(b) || b == BLOCK_WATER)) continue;
                                const int v = Compuesto::Agua::volumenDe(b);
                                if (dx >= 2 && dx <= 6 && dz >= -2 && dz <= 2 && y >= pozoP.y - 1) enLago += v;
                                else if (dx >= -1 && dx <= 1 && dz >= -4 && dz <= 2 && y > pozoFondoP) enPozo += v;
                                else fuera += v;
                            }
                    perfil = "lago=" + std::to_string(enLago) + " pozo=" + std::to_string(enPozo) + " fuera=" + std::to_string(fuera) + " " + perfil;
                    std::cout << "[POZO] t=" << glfwGetTime() << " " << perfil << std::endl;
                }
            }
            // ⭐ LA ESCENA 'C': LAS CASCADAS QUE SE DESPIERTAN (2026-12-17). PEDIDO:
            // "arregla que las cascadas no se actualizan de verdad, si un bloque detecta
            // minimo un espacio de aire, lo rellenara de todas las maneras fisicas
            // posibles, cayendo y creando cascadas". Cuatro estanques DORMIDOS en lo
            // alto de una torre; a los 6 s se les abre un hueco: A y B rompen la pared
            // del borde (B cae sobre ARENA), C quita el suelo (el agua baja por un pozo
            // y sale por un tunel), D tiene un grifo y su hueco se tapa y se destapa.
            // Al log, cada 0,25 s, el agua de arriba, la de abajo y la que cae.
            if (escenaC.y > 0 && g_gameState) {
                World& w = g_gameState->world;
                const int x0 = escenaC.x, base = escenaC.y, z0 = escenaC.z;
                const double tC = glfwGetTime() - escenaCT0;
                auto aguaEn = [&](int x, int y, int z) {
                    const BlockType b = w.getBlock(x, y, z);
                    return (Compuesto::Agua::esAgua(b) || b == BLOCK_WATER) ? Compuesto::Agua::volumenDe(b) : 0;
                };
                if (escenaCPaso == 0 && tC >= 0.0) {
                    escenaCPaso = 1;
                    for (int s = 0; s < 4; ++s) {
                        if (s == 2) continue;
                        const int zs = z0 + 4 * s;
                        for (int fz = 0; fz <= 1; ++fz)
                            for (int y = base + (s == 3 ? 8 : 7); y <= base + 8; ++y) w.setBlock(x0 + 6, y, zs + fz, BLOCK_AIR);
                    }
                    w.setBlock(x0 + 3, base + 6, z0 + 8, BLOCK_AIR);         // C: el suelo de debajo
                    std::cout << "[AGUA3] huecos abiertos t=" << glfwGetTime() << std::endl;
                }
                if (escenaCPaso == 1 && tC >= 3.0) {                          // D: se tapa...
                    escenaCPaso = 2;
                    for (int fz = 0; fz <= 1; ++fz) w.setBlock(x0 + 6, base + 8, z0 + 12 + fz, BLOCK_STONE);
                    std::cout << "[AGUA3] D tapado t=" << glfwGetTime() << std::endl;
                }
                if (escenaCPaso == 2 && tC >= 6.0) {                          // ...y se destapa
                    escenaCPaso = 3;
                    for (int fz = 0; fz <= 1; ++fz) w.setBlock(x0 + 6, base + 8, z0 + 12 + fz, BLOCK_AIR);
                    std::cout << "[AGUA3] D destapado t=" << glfwGetTime() << std::endl;
                }
                // El grifo de D: hasta los 20 s repone la celda del fondo del estanque.
                static double ultimoGrifoC = 0.0;
                if (tC > -6.0 && tC < 20.0 && glfwGetTime() - ultimoGrifoC > 0.25) {
                    ultimoGrifoC = glfwGetTime();
                    if (aguaEn(x0 + 1, base + 8, z0 + 12) < 256) {
                        w.ponerVolumenDeAgua(x0 + 1, base + 8, z0 + 12, 256);
                        w.notifyWaterPlaced(x0 + 1, base + 8, z0 + 12);
                    }
                }
                static double ultimoC = 0.0;
                if (tC > -1.0 && tC < 30.0 && glfwGetTime() - ultimoC > (tC > -0.1 && tC < 3.0 ? 0.04 : 0.25)) {
                    ultimoC = glfwGetTime();
                    std::cout << "[AGUA3] t=" << tC << " activas=" << w.motorHidraulico().celdasActivas() << " olas=" << w.motorHidraulico().olasDadas();
                    for (int s = 0; s < 4; ++s) {
                        const int zs = z0 + 4 * s;
                        long long sup = 0, inf = 0, total = 0;
                        int cae = 0, pie = 99;
                        for (int dx = -1; dx <= 17; ++dx)
                            for (int dz = -1; dz <= 2; ++dz)
                                for (int y = base - 1; y <= base + 12; ++y) {
                                    const int v = aguaEn(x0 + dx, y, zs + dz);
                                    if (v <= 0) continue;
                                    total += v;
                                    if (dx >= 1 && dx <= 5 && y >= base + 7) sup += v;
                                    else if (dx >= 7 && dx <= 15 && y <= base + 2) inf += v;
                                    if ((dx == 6 || dx == 7) && y > base) { ++cae; if (y - base < pie) pie = y - base; }
                                }
                        std::cout << " | " << (char)('A' + s) << " sup=" << sup << " inf=" << inf << " cae=" << cae
                                  << " pie=" << pie << " total=" << total;
                    }
                    std::cout << std::endl;
                }
            }
            // La escena 'N': el guion del nado (ver arriba).
            //   0.00-0.05 W, 0.05-0.12 suelta, luego W: el doble toque de verdad.
            //   hasta 2.5 s  nada en la superficie, mirando al frente
            //   2.5-5        mira abajo 40 grados: debe meterse bajo el agua
            //   5-8          da la vuelta y mira arriba 45: debe volver a la superficie
            //   8-12         suelta W: flota (a los 10 s mira abajo, para ver las piernas)
            if (escenaN.y > 0 && g_gameState && g_playerController) {
                const double tN = glfwGetTime() - escenaNT0;
                if (tN >= 0.0 && tN < 12.0) {
                    const bool w = tN < 0.05 || (tN >= 0.12 && tN < 8.0);
                    g_gameState->keys[(unsigned char)'w'] = w;
                    const float yaw = tN < 5.0 ? 180.0f : 0.0f;
                    const float pitch = tN < 2.5 ? 0.0f : tN < 5.0 ? -40.0f : tN < 8.0 ? 45.0f : tN < 10.0 ? 0.0f : -70.0f;
                    g_playerController->setRotation(yaw, pitch);
                    static double ultimoN = -1.0;
                    if (tN - ultimoN >= ((tN > 7.9 && tN < 10.6) ? 0.03 : 0.25)) {
                        ultimoN = tN;
                        const auto& st = g_playerController->getState();
                        std::cout << "[NADO] t=" << tN << " w=" << w << " pitch=" << pitch
                                  << " agua=" << st.isInWater << " nadando=" << st.isSwimming
                                  << " sumergido=" << st.isSubmerged << " inm=" << st.inmersion
                                  << " y=" << st.position.y << " z=" << st.position.z << " vy=" << st.velocity.y
                                  << " suelo=" << st.onGround << " pared=" << st.hitWall << " prof=" << st.profundidad
                                  << " energia=" << g_barras.energia << " aire=" << g_barras.aire << std::endl;
                    }
                } else if (tN >= 12.0 && tN < 12.1) {
                    g_gameState->keys[(unsigned char)'w'] = false;
                }
            }
            // La escena 'D': el derrame (ver arriba). Se suelta el agua y, cada 0,05 s,
            // el radio del frente (la celda mojada mas lejana del centro, en el suelo),
            // las celdas mojadas y las despiertas.
            if (escenaD.y > 0 && g_gameState) {
                World& w = g_gameState->world;
                const int cx = escenaD.x, base = escenaD.y, cz = escenaD.z;
                const double tD = glfwGetTime() - escenaDT0;
                if (escenaDPaso == 0 && tD >= 0.0) {
                    escenaDPaso = 1;
                    const double tS0 = glfwGetTime();
                    for (int dx = -2; dx <= 1; ++dx)
                        for (int dz = -2; dz <= 1; ++dz)
                            for (int y = base; y <= base + 5; ++y) w.setBlock(cx + dx, y, cz + dz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                    const double tS1 = glfwGetTime();
                    for (int dx = -2; dx <= 1; ++dx)
                        for (int dz = -2; dz <= 1; ++dz)
                            for (int y = base; y <= base + 5; ++y) w.notifyWaterPlaced(cx + dx, y, cz + dz);
                    std::cout << "[DERRAME] suelto t=" << glfwGetTime() << " ms: setBlock=" << (tS1 - tS0) * 1000.0
                              << " avisos=" << (glfwGetTime() - tS1) * 1000.0 << std::endl;
                }
                static double ultimoD = 0.0;
                if (escenaDPaso == 1 && tD < 30.0 && glfwGetTime() - ultimoD > 0.05) {
                    ultimoD = glfwGetTime();
                    double radio = 0.0;
                    int mojadas = 0;
                    for (int dx = -20; dx <= 20; ++dx)
                        for (int dz = -20; dz <= 20; ++dz) {
                            const BlockType b = w.getBlock(cx + dx, base, cz + dz);
                            if (!(Compuesto::Agua::esAgua(b) || b == BLOCK_WATER)) continue;
                            ++mojadas;
                            const double r = std::sqrt((dx + 0.5) * (dx + 0.5) + (dz + 0.5) * (dz + 0.5));
                            if (r > radio) radio = r;
                        }
                    std::cout << "[DERRAME] t=" << tD << " activas=" << w.motorHidraulico().celdasActivas()
                              << " radio=" << radio << " mojadas=" << mojadas << " olas=" << w.motorHidraulico().olasDadas() << std::endl;
                }
            }
            // El censo del agua colgada (VOXELWORLD_BENCH_AGUA_CENSO=s1,s2,...).
            if (const char* cs = getenv("VOXELWORLD_BENCH_AGUA_CENSO")) {
                static size_t hechos = 0;
                std::vector<double> ts;
                for (const char* p = cs; *p;) { ts.push_back(atof(p)); while (*p && *p != ',') ++p; if (*p) ++p; }
                if (hechos < ts.size() && g_gameState && glfwGetTime() - benchInicio > ts[hechos]) {
                    ++hechos;
                    const double tCen = glfwGetTime();
                    std::vector<std::string> ej;
                    const auto c = g_gameState->world.censarAguaColgada(&ej, 12);
                    std::cout << "[CENSO] t=" << (glfwGetTime() - benchInicio) << " agua=" << c.agua << " colgadas=" << c.colgadas
                              << " (abajoAire=" << c.abajoAire << " cornisa=" << c.cornisa << " ladoLleno=" << c.ladoLleno
                              << " barreraArena=" << c.barrera << " bordeChunk=" << c.bordeChunk << ") manantiales=" << c.manantiales
                              << " despiertas=" << c.despiertas << " activasMotor=" << g_gameState->world.motorHidraulico().celdasActivas()
                              << " ms=" << (glfwGetTime() - tCen) * 1000.0 << std::endl;
                    for (const auto& e : ej) std::cout << "[CENSO]   " << e << std::endl;
                }
            }
            // El grifo de la escena 'K': repone el agua de origen cada 0,5 s.
            // (Solo los primeros 20 s: un grifo sin fin inunda la plataforma y el banco
            // acaba midiendo la inundacion, no la cascada.)
            if (grifoK.y > 0 && g_gameState && glfwGetTime() < grifoHasta) {
                static double ultimoGrifo = 0.0;
                if (glfwGetTime() - ultimoGrifo > 0.5) {
                    ultimoGrifo = glfwGetTime();
                    for (int fz = 0; fz <= 1; ++fz) {
                        g_gameState->world.setBlock(grifoK.x, grifoK.y, grifoK.z + fz, BLOCK_WATER);
                        g_gameState->world.notifyWaterPlaced(grifoK.x, grifoK.y, grifoK.z + fz);
                    }
                }
            }
            if (benchFijoHasta > glfwGetTime() && g_gameState) {
                g_gameState->player.position = benchFijoPos;
                g_gameState->player.yaw = benchFijoYaw;
                g_gameState->player.pitch = benchFijoPitch;
                syncControllerFromPlayer();
            }
            // ⭐ VOXELWORLD_BENCH_PECARI=1|2|3 (2026-12-17): a los 12 s levanta un corral de
            // tierra de 15x15 delante del jugador (sin hierba alta que los tape) y suelta pecaries adultos vivos y un
            // cadaver de cada especie pedida (1 collar, 2 labios blancos, 3 las dos), para
            // fotografiar su atlas. VOXELWORLD_BENCH_LADO: 0 de cerca (2,5 bloques), 1 a
            // distancia de juego (12 bloques), 2 desde arriba.
            {
                static bool pecariPuesto = false;
                const char* bp = getenv("VOXELWORLD_BENCH_PECARI");
                // El mundo del banco no trae level.dat: sin el, loadWorld no llama a
                // iniciarFauna y no hay pecaries que soltar. Se arranca aqui.
                if (bp && g_gameState && !g_gameState->pecaries) g_gameState->iniciarFauna();
                if (bp && !pecariPuesto && g_gameState && g_gameState->pecaries &&
                    g_gameState->screenState == SCREEN_IN_GAME && glfwGetTime() - benchInicio >
                    (getenv("VOXELWORLD_BENCH_PECARI_SEG") ? atof(getenv("VOXELWORLD_BENCH_PECARI_SEG")) : 12.0)) {
                    pecariPuesto = true;
                    World& w = g_gameState->world;
                    const Vec3 pj = g_gameState->player.position;
                    // En TIERRA FIRME y a la altura del terreno (alturaSuelo del generador):
                    // la fisica del pecari pisa esa superficie, no bloques puestos muy por
                    // encima (a 110 los vivos caian a traves del corral), y delante del
                    // jugador del banco hay mar. Se busca en anillos (14..86 bloques, 16
                    // rumbos) el primer sitio con el centro y las 4 esquinas del corral por
                    // encima del agua (65; el mar esta a 64). Sin generador o sin tierra, 110.
                    int cx = (int)floorf(pj.x) + 14;
                    int cz = (int)floorf(pj.z);
                    int by = 110;
                    if (TerrainGen::WorldGeneratorAAA* g0 = w.getWorldGen()) {
                        AdaptadorMundoFauna ad0(g0, &w);
                        bool hallado = false;
                        for (int radio = 14; radio <= 86 && !hallado; radio += 6)
                            for (int r = 0; r < 16 && !hallado; ++r) {
                                const float ang = (float)r * 0.39269908f;
                                const int px = (int)floorf(pj.x + cosf(ang) * (float)radio);
                                const int pz = (int)floorf(pj.z + sinf(ang) * (float)radio);
                                const float s0 = ad0.alturaSuelo(px, pz);
                                bool seco = s0 >= 65.0f;
                                for (int q = 0; q < 4 && seco; ++q)
                                    seco = ad0.alturaSuelo(px + ((q & 1) ? 7 : -7), pz + ((q & 2) ? 7 : -7)) >= 65.0f;
                                if (seco) { cx = px; cz = pz; by = (int)std::floor(s0) - 1; hallado = true; }
                            }
                    }
                    std::cout << "[BENCH] corral de pecaries en " << cx << "," << by << "," << cz << std::endl;
                    for (int dx = -7; dx <= 7; ++dx)
                        for (int dz = -7; dz <= 7; ++dz)
                            for (int dy = 0; dy <= 9; ++dy) {
                                const bool muro = (dx == -7 || dx == 7 || dz == -7 || dz == 7) && dy <= 1;
                                w.setBlock(cx + dx, by + dy, cz + dz,
                                           dy == 0 ? BLOCK_DIRT : (muro ? BLOCK_COBBLESTONE : BLOCK_AIR));
                            }
                    TerrainGen::WorldGeneratorAAA* gen = w.getWorldGen();
                    if (gen) {
                        AdaptadorMundoFauna ad(gen, &w);
                        const int modo = atoi(bp);
                        const float y1 = (float)by + 1.0f;
                        // Con las dos (3), el de collar a la izquierda y el de labios
                        // blancos a la derecha; con una sola, en el centro.
                        const float lz[2] = { (modo == 3) ? -2.2f : -0.5f, (modo == 3) ? 2.2f : -0.5f };
                        // VOXELWORLD_BENCH_PECARI_MANADA=N: en vez de uno de cada, una
                        // manada de N (de la especie de `modo`) dentro del corral: para
                        // MEDIR el coste de una manada grande a la vista (tope de 30).
                        const int manadaBanco = getenv("VOXELWORLD_BENCH_PECARI_MANADA")
                                              ? atoi(getenv("VOXELWORLD_BENCH_PECARI_MANADA")) : 0;
                        if (manadaBanco > 0)
                            g_gameState->pecaries->soltarManada((float)cx + 1.5f, (float)cz + 0.5f, manadaBanco, ad, y1,
                                                                (uint8_t)((modo & 2) ? 1 : 0));
                        for (int e = 0; e < 2 && manadaBanco <= 0; ++e) {
                            if (!(modo & (1 << e))) continue;
                            const float oz = lz[e];
                            g_gameState->pecaries->soltarUno((float)cx + 0.5f, (float)cz + 0.5f + oz, Fauna::EtapaPecari::ADULTO,
                                                             ad, -1, y1, (uint8_t)e);
                            g_gameState->pecaries->soltarCadaver((float)cx + 3.0f, y1, (float)cz + 0.5f + oz, 0.7f, 0.0f, 0.0f,
                                                                 777u + (uint32_t)e, (uint8_t)e);
                        }
                    }
                    const int lado = getenv("VOXELWORLD_BENCH_LADO") ? atoi(getenv("VOXELWORLD_BENCH_LADO")) : 0;
                    if (lado == 1) {
                        benchFijoPos = Vec3((float)cx - 11.5f, (float)by + 4.5f, (float)cz + 0.5f);
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = -14.0f;
                    } else if (lado == 2) {
                        benchFijoPos = Vec3((float)cx - 2.5f, (float)by + 6.0f, (float)cz + 0.5f);
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = -62.0f;
                    } else {
                        benchFijoPos = Vec3((float)cx - 3.0f, (float)by + 2.2f, (float)cz + 0.5f);
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = -24.0f;
                    }
                    // VOXELWORLD_BENCH_PECARI_CAM="dx,dy,dz,yaw,pitch": camara libre
                    // respecto al centro del corral (para acercarse a la cara, etc.).
                    if (const char* pc = getenv("VOXELWORLD_BENCH_PECARI_CAM")) {
                        float d[5] = { -3.0f, 2.2f, 0.5f, 270.0f, -24.0f };
                        sscanf(pc, "%f,%f,%f,%f,%f", &d[0], &d[1], &d[2], &d[3], &d[4]);
                        benchFijoPos = Vec3((float)cx + d[0], (float)by + d[1], (float)cz + d[2]);
                        benchFijoYaw = d[3];
                        benchFijoPitch = d[4];
                    }
                    benchFijoHasta = glfwGetTime() + 60.0;
                    benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 3.0);
                }
            }
            // VOXELWORLD_BENCH_PIEZAS=1: a los 12 s pone delante del jugador una
            // pieza de cada clase y la mesa, para fotografiar como se dibujan.
            {
                static bool piezasPuestas = false;
                if (!piezasPuestas && getenv("VOXELWORLD_BENCH_PIEZAS") && g_gameState &&
                    g_gameState->screenState == SCREEN_IN_GAME &&
                    glfwGetTime() - benchInicio > (getenv("VOXELWORLD_BENCH_PIEZAS_SEG") ? atof(getenv("VOXELWORLD_BENCH_PIEZAS_SEG")) : 12.0)) {
                    piezasPuestas = true;
                    const Vec3 pj = g_gameState->player.position;
                    const int bx = (int)floorf(pj.x), by = (int)floorf(pj.y + 0.2f), bz = (int)floorf(pj.z);
                    // Con =2, en vez de piezas, una fila de magueyes maduros.
                    if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'A') {
                        // Un cubo de agua suelto sobre una losa, y la foto al
                        // instante desde el lado que diga VOXELWORLD_BENCH_LADO
                        // (0 desde el oeste, 1 este, 2 norte, 3 sur): para ver
                        // que las cuatro paredes del agua se dibujan.
                        World& w = g_gameState->world;
                        const int cx = bx + 9, cz = bz, y0 = by + 1;
                        for (int dx = -9; dx <= 9; ++dx)
                            for (int dz = -9; dz <= 9; ++dz)
                                for (int dy = 0; dy <= 9; ++dy) w.setBlock(cx + dx, by + dy, cz + dz, dy == 0 ? BLOCK_STONE : BLOCK_AIR);
                        // En medio, un pilar de piedra: sus caras bajo el agua tambien cuentan.
                        for (int dy = 0; dy <= 2; ++dy) w.setBlock(cx, y0 + dy, cz, BLOCK_COBBLESTONE);
                        for (int dx = -2; dx <= 2; ++dx)
                            for (int dz = -2; dz <= 2; ++dz)
                                for (int dy = 0; dy <= 3; ++dy)
                                    if (dx != 0 || dz != 0 || dy == 3)
                                        w.setBlock(cx + dx, y0 + dy, cz + dz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                        const int lado = getenv("VOXELWORLD_BENCH_LADO") ? atoi(getenv("VOXELWORLD_BENCH_LADO")) : 0;
                        static const float OX[4] = { -7.5f, 7.5f, 0.0f, 0.0f }, OZ[4] = { 0.0f, 0.0f, 7.5f, -7.5f };
                        static const float YAW[4] = { 270.0f, 90.0f, 180.0f, 0.0f };
                        benchFijoPos = Vec3((float)cx + 0.5f + OX[lado & 3], (float)y0 + 3.5f, (float)cz + 0.5f + OZ[lado & 3]);
                        benchFijoYaw = YAW[lado & 3];
                        benchFijoPitch = -14.0f;
                        benchFijoHasta = glfwGetTime() + 6.0;
                        benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 0.7);
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'K') {
                        // LA CASCADA Y EL POZO (2026-12-15): un acantilado de piedra con una
                        // fuente arriba (el agua corre al borde y cae: render/ChorroAgua.h) y,
                        // al lado, un pozo en el pasto con niveles 3 y 5, tablones y tierra
                        // (las uniones de niveles y las fibras ancladas a su bloque).
                        World& w = g_gameState->world;
                        const int cx = bx + 8, cz = bz, base = by + 12;
                        for (int dx = -8; dx <= 8; ++dx)
                            for (int dz = -6; dz <= 10; ++dz) {
                                w.setBlock(cx + dx, base - 1, cz + dz, BLOCK_STONE);
                                for (int dy = 0; dy <= 14; ++dy) w.setBlock(cx + dx, base + dy, cz + dz, BLOCK_AIR);
                            }
                        // El acantilado: x de cx-8 a cx-1, 8 de alto, con un canal arriba.
                        for (int dx = -8; dx <= -1; ++dx)
                            for (int dz = -6; dz <= 3; ++dz)
                                for (int dy = 0; dy <= 8; ++dy) w.setBlock(cx + dx, base + dy, cz + dz, BLOCK_STONE);
                        for (int dx = -6; dx <= -1; ++dx) {
                            w.setBlock(cx + dx, base + 8, cz, BLOCK_AIR);
                            w.setBlock(cx + dx, base + 8, cz + 1, BLOCK_AIR);
                        }
                        // Un GRIFO: cada medio segundo se reponen las dos celdas de origen
                        // (ver grifoK, mas abajo) y la cascada no se agota.
                        grifoK = Vec3i(cx - 6, base + 8, cz);
                        grifoHasta = glfwGetTime() + 20.0;
                        for (int fz = 0; fz <= 1; ++fz) {
                            w.setBlock(cx - 6, base + 8, cz + fz, BLOCK_WATER);
                            w.notifyWaterPlaced(cx - 6, base + 8, cz + fz);
                        }
                        // El pozo de pasto: pasto alrededor, tierra al fondo, niveles y tablones.
                        for (int dx = 0; dx <= 7; ++dx)
                            for (int dz = 5; dz <= 10; ++dz) {
                                w.setBlock(cx + dx, base, cz + dz, BLOCK_DIRT);
                                const bool borde = dx == 0 || dx == 7 || dz == 5 || dz == 10;
                                w.setBlock(cx + dx, base + 1, cz + dz, borde ? BLOCK_DIRT : BLOCK_AIR);
                                w.setBlock(cx + dx, base + 2, cz + dz, borde ? BLOCK_GRASS : BLOCK_AIR);
                            }
                        w.setBlock(cx + 2, base + 1, cz + 7, conNivel(BLOCK_GRASS, 3));
                        w.setBlock(cx + 3, base + 1, cz + 7, conNivel(BLOCK_GRASS, 5));
                        w.setBlock(cx + 4, base + 1, cz + 7, BLOCK_PLANKS);
                        w.setBlock(cx + 4, base + 1, cz + 8, conNivel(BLOCK_GRASS, 5));
                        w.setBlock(cx + 5, base + 1, cz + 7, BLOCK_DIRT);
                        w.setBlock(cx + 5, base + 2, cz + 7, conNivel(BLOCK_GRASS, 3));
                        benchFijoPos = Vec3((float)cx + 9.5f, (float)base + 7.0f, (float)cz + 3.0f);
                        benchFijoYaw = 90.0f;
                        benchFijoPitch = -22.0f;
                        benchFijoHasta = glfwGetTime() + 60.0;
                        benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 14.0);
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'P') {
                        // ⭐ LA CAIDA ALTA (2026-12-15). PEDIDO: "cuando cae de gran altura,
                        // toma esta figura, y no debe ser asi" (la captura: el agua que cae
                        // por un pozo hondo se abria en ESCALERA). Una torre de piedra de 36
                        // de alto con un pozo de 3 x 5 abierto por delante (z-) y un lago de
                        // 5 x 5 x 2 arriba que vierte por el borde del pozo; un grifo repone
                        // el lago. VOXELWORLD_BENCH_LADO=0: la foto desde delante; =1: desde
                        // arriba, mirando al fondo del pozo como en la captura.
                        World& w = g_gameState->world;
                        const int cx = bx + 10, cz = bz, yb = by - 24, yt = by + 12;
                        for (int dx = -4; dx <= 7; ++dx)
                            for (int dz = -4; dz <= 4; ++dz)
                                for (int y = yb; y <= yt + 3; ++y) {
                                    const bool pozo = dx >= -1 && dx <= 1 && dz >= -2 && dz <= 2 && y > yb;
                                    const bool frente = dx >= -1 && dx <= 1 && dz < -2 && y > yb + 8;   // la ranura (z-), con un pretil abajo
                                    const bool lago = dx >= 2 && dx <= 6 && dz >= -2 && dz <= 2 && y >= yt - 1;
                                    const bool encima = y > yt;
                                    w.setBlock(cx + dx, y, cz + dz, (pozo || frente || lago || encima) ? BLOCK_AIR : BLOCK_STONE);
                                }
                        for (int dx = 2; dx <= 6; ++dx)
                            for (int dz = -2; dz <= 2; ++dz)
                                for (int y = yt - 1; y <= yt; ++y) w.setBlock(cx + dx, y, cz + dz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                        for (int dz = -2; dz <= 2; ++dz) w.notifyWaterPlaced(cx + 2, yt, cz + dz);
                        grifoK = Vec3i(cx + 6, yt, cz);
                        grifoHasta = glfwGetTime() + 30.0;
                        pozoP = Vec3i(cx, yt, cz);
                        pozoFondoP = yb;
                        const int lado = getenv("VOXELWORLD_BENCH_LADO") ? atoi(getenv("VOXELWORLD_BENCH_LADO")) : 0;
                        if (lado == 1) {
                            benchFijoPos = Vec3((float)cx - 3.0f, (float)yt + 7.0f, (float)cz + 0.5f);
                            benchFijoYaw = 270.0f;
                            benchFijoPitch = -68.0f;
                        } else if (lado == 2) {
                            // =2 (2026-12-17): asomado a la ranura, mirando el chorro y su pie en el estanque.
                            benchFijoPos = Vec3((float)cx - 0.5f, (float)yb + 15.0f, (float)cz - 5.5f);
                            benchFijoYaw = 200.0f;
                            benchFijoPitch = -45.0f;
                        } else {
                            benchFijoPos = Vec3((float)cx + 1.0f, (float)yt - 14.0f, (float)cz - 22.0f);
                            benchFijoYaw = 180.0f;
                            benchFijoPitch = 8.0f;
                        }
                        benchFijoHasta = glfwGetTime() + 60.0;
                        benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 8.0);
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'C') {
                        // ⭐ LAS CASCADAS QUE SE DESPIERTAN (2026-12-17; ver escenaC, arriba).
                        // Una torre de piedra de 9 de alto con cuatro estanques de 5 x 2 x 2
                        // arriba, DORMIDOS, y debajo cuatro pilas. La pared del borde (x0 + 6)
                        // cae justo en la frontera de un chunk: el agua cruza de uno a otro.
                        World& w = g_gameState->world;
                        int x0 = bx + 6;
                        while (((x0 + 6) & 15) != 15) ++x0;
                        const int base = by + 10, z0 = bz - 6;
                        for (int dx = -1; dx <= 17; ++dx)
                            for (int dz = -2; dz <= 15; ++dz)
                                for (int y = base - 1; y <= base + 14; ++y) {
                                    BlockType q = BLOCK_AIR;
                                    if (y == base - 1) q = (dz >= 3 && dz <= 6 && dx >= 7) ? BLOCK_SAND : BLOCK_STONE;  // B: arena
                                    else if (dx >= 0 && dx <= 6 && dz >= -1 && dz <= 14 && y <= base + 8) q = BLOCK_STONE;   // la torre
                                    else if (dx >= 7 && dx <= 16 && dz >= -1 && dz <= 14 && y <= base + 2 &&
                                             (dx == 16 || ((dz + 1) & 3) == 0 || ((dz + 1) & 3) == 3)) q = BLOCK_STONE;   // las pilas
                                    if (w.getBlock(x0 + dx, y, z0 + dz) != q) w.setBlock(x0 + dx, y, z0 + dz, q);
                                }
                        // C: el pozo y el tunel por los que bajara el agua cuando se quite el suelo.
                        for (int y = base; y <= base + 5; ++y) w.setBlock(x0 + 3, y, z0 + 8, BLOCK_AIR);
                        for (int dx = 3; dx <= 6; ++dx) w.setBlock(x0 + dx, base, z0 + 8, BLOCK_AIR);
                        // Los estanques, llenos; se dejan dormir antes de abrirlos.
                        for (int s = 0; s < 4; ++s)
                            for (int dx = 1; dx <= 5; ++dx)
                                for (int fz = 0; fz <= 1; ++fz)
                                    for (int y = base + 7; y <= base + 8; ++y)
                                        w.setBlock(x0 + dx, y, z0 + 4 * s + fz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                        escenaC = Vec3i(x0, base, z0);
                        escenaCT0 = glfwGetTime() + 6.0;
                        benchFijoPos = Vec3((float)x0 + 25.0f, (float)base + 10.0f, (float)z0 + 6.5f);
                        benchFijoYaw = 90.0f;
                        benchFijoPitch = -24.0f;
                        benchFijoHasta = glfwGetTime() + 60.0;
                        benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 10.0);
                        std::cout << "[AGUA3] escena C en " << x0 << "," << base << "," << z0 << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'D') {
                        // ⭐ EL DERRAME (2026-12-20). PEDIDO: "mejora [...] la velocidad de
                        // expancion del agua, aumentala un 250%". Un suelo de piedra de 41 x 41
                        // con un murete; a los 6 s se suelta en el centro un bloque de agua de
                        // 4 x 4 x 6 de golpe (una presa que revienta) y se mide al log, cada
                        // 0,05 s, hasta donde llega el frente y cuanta agua sigue despierta.
                        World& w = g_gameState->world;
                        const int cx = bx + 30, cz = bz, base = by + 6;
                        for (int dx = -21; dx <= 21; ++dx)
                            for (int dz = -21; dz <= 21; ++dz)
                                for (int y = base - 1; y <= base + 10; ++y) {
                                    const bool muro = dx == -21 || dx == 21 || dz == -21 || dz == 21;
                                    const BlockType q = (y == base - 1 || (muro && y <= base + 1)) ? BLOCK_STONE : BLOCK_AIR;
                                    if (w.getBlock(cx + dx, y, cz + dz) != q) w.setBlock(cx + dx, y, cz + dz, q);
                                }
                        escenaD = Vec3i(cx, base, cz);
                        escenaDT0 = glfwGetTime() + 6.0;
                        benchFijoPos = Vec3((float)cx + 0.5f, (float)base + 26.0f, (float)cz - 21.0f);
                        benchFijoYaw = 180.0f;
                        benchFijoPitch = -50.0f;
                        benchFijoHasta = glfwGetTime() + 60.0;
                        benchFotoEn = glfwGetTime() + (getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 7.0);
                        std::cout << "[DERRAME] escena D en " << cx << "," << base << "," << cz << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'N') {
                        // ⭐ EL NADO (2026-12-22). PEDIDO: "aun no puedo nadar". Una poza de
                        // 15 x 15 y 8 de hondo, sellada; el jugador entra flotando en medio
                        // y sigue un guion con el teclado DE VERDAD (keys['w'], el doble
                        // toque incluido) y la vista: nada recto, mira abajo (bucea), mira
                        // arriba (sube), suelta W (flota). Al log cada 0,25 s: medio,
                        // nadando, inmersion, altura, energia y aire.
                        World& w = g_gameState->world;
                        // En el aire (30 bloques sobre el suelo): sin agua natural debajo ni al lado.
                        const int cx = bx + 30, cz = bz, base = by + 30;
                        for (int dx = -8; dx <= 8; ++dx)
                            for (int dz = -8; dz <= 8; ++dz)
                                for (int y = base - 1; y <= base + 14; ++y) {
                                    const bool muro = dx == -8 || dx == 8 || dz == -8 || dz == 8;
                                    BlockType q = BLOCK_AIR;
                                    if (y == base - 1 || (muro && y <= base + 8)) q = BLOCK_STONE;
                                    else if (!muro && y < base + 8) q = Compuesto::Agua::nuevo(Compuesto::Agua::LLENA);
                                    if (w.getBlock(cx + dx, y, cz + dz) != q) w.setBlock(cx + dx, y, cz + dz, q);
                                }
                        g_gameState->player.position = Vec3((float)cx + 0.5f, (float)base + 6.6f, (float)cz - 6.0f);
                        g_gameState->player.velocity = Vec3(0.0f, 0.0f, 0.0f);
                        g_gameState->player.yaw = 180.0f;          // hacia +Z: cruza la poza a lo largo
                        g_gameState->player.pitch = 0.0f;
                        syncControllerFromPlayer();
                        escenaN = Vec3i(cx, base, cz);
                        escenaNT0 = glfwGetTime() + 2.0;
                        std::cout << "[NADO] poza en " << cx << "," << base << "," << cz << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'V') {
                        // LA VEGETACION 3D (2026-12-13): una explanada de pasto en
                        // alto (lejos del agua), una fila de flores de las cuatro
                        // especies y tres arboles (encino, pino, mezquite), para
                        // fotografiar las flores y las hojas 3D (Flora3D.h, Follaje3D.h).
                        World& w = g_gameState->world;
                        const int cx = bx + 9, cz = bz, base = by + 12;
                        for (int dx = -11; dx <= 10; ++dx)
                            for (int dz = -11; dz <= 11; ++dz)
                                for (int dy = -1; dy <= 14; ++dy) {
                                    const BlockType q = dy == -1 ? BLOCK_STONE : (dy == 0 ? BLOCK_GRASS : BLOCK_AIR);
                                    if (w.getBlock(cx + dx, base + dy, cz + dz) != q) w.setBlock(cx + dx, base + dy, cz + dz, q);
                                }
                        for (int k = 0; k < 8; ++k)
                            w.setBlock(cx - 4, base + 1, cz - 7 + 2 * k,
                                       Compuesto::Flor::crear((uint16_t)(k & 3), Compuesto::Flor::ABIERTA, (uint16_t)(k * 5 & 15)));
                        const BlockType HOJAS[3] = { BLOCK_LEAVES_ENCINO, BLOCK_LEAVES, BLOCK_LEAVES_MEZQUITE };
                        // =C: en vez de las bolas de prueba, arboles que CRECEN de verdad
                        // (generarArbol: encino, mezquite, campeche...) por la explanada.
                        if (getenv("VOXELWORLD_BENCH_LADO") && *getenv("VOXELWORLD_BENCH_LADO") == 'C') {
                            const double tA = glfwGetTime();
                            const int TIPOS[6] = { 7, 15, 16, 17, 18, 19 };
                            for (int a = 0; a < 6; ++a)
                                w.generarArbol(cx + 1 + 6 * (a % 2), base + 1, cz - 8 + 6 * (a / 2) + 3 * (a % 2), TIPOS[a], a * 3);
                            std::cout << "[BENCH] 6 arboles crecidos en " << (glfwGetTime() - tA) * 1000.0 << " ms" << std::endl;
                        } else
                        for (int a = 0; a < 3; ++a) {
                            const int tx = cx + 3, tz = cz - 7 + 7 * a;
                            for (int dy = 1; dy <= 4; ++dy) w.setBlock(tx, base + dy, tz, BLOCK_WOOD);
                            for (int dx = -3; dx <= 3; ++dx)
                                for (int dy = -2; dy <= 3; ++dy)
                                    for (int dz = -3; dz <= 3; ++dz) {
                                        if (dx * dx + dy * dy + dz * dz > 8) continue;
                                        if (dx == 0 && dz == 0 && dy <= 0) continue;
                                        w.setBlock(tx + dx, base + 5 + dy, tz + dz, HOJAS[a]);
                                    }
                        }
                        benchFijoPos = Vec3((float)bx + 0.5f, (float)base + 3.0f, (float)bz + 0.5f);
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = getenv("VOXELWORLD_BENCH_PICADO") ? (float)atof(getenv("VOXELWORLD_BENCH_PICADO")) : -4.0f;
                        // VOXELWORLD_BENCH_FLORES_EMPUJE (2026-12-15): =1 un item suelto al
                        // lado de cada dos flores; =2 el jugador de pie junto a la fila. Para
                        // fotografiar que se DOBLAN sin deformarse (Flora3D.h).
                        if (const char* fe = getenv("VOXELWORLD_BENCH_FLORES_EMPUJE")) {
                            if (*fe == '2') {
                                benchFijoPos = Vec3((float)(cx - 4) - 0.35f, (float)base + 1.0f, (float)cz - 1.6f);
                                benchFijoPitch = -55.0f;
                            } else
                                for (int k = 0; k < 8; k += 2)
                                    g_gameState->dejarItem(Vec3((float)(cx - 4) + 0.85f, (float)base + 1.3f, (float)(cz - 7 + 2 * k) + 0.5f),
                                                           BLOCK_LADRILLO_BARRO);
                        }
                        const bool crecidos = getenv("VOXELWORLD_BENCH_LADO") && *getenv("VOXELWORLD_BENCH_LADO") == 'C';
                        benchFijoHasta = glfwGetTime() + (crecidos ? 26.0 : 14.0);   // (los crecidos tardan en remallarse)
                        benchFotoEn = glfwGetTime() + (crecidos ? 22.0 : 10.0);
                        std::cout << "[BENCH] vegetacion 3D en " << cx << "," << base << "," << cz << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'B') {
                        // ⭐ EL BOSQUE DENSO (2026-12-20, FollajeArbol.h). Para medir A/B
                        // y fotografiar la copa (VOXELWORLD_HOJAS_BLOQUE=1: la de antes).
                        // Una explanada de 48 x 48 en alto y una rejilla de 8 x 8 arboles
                        // crecidos cada 6 bloques. VOXELWORLD_BENCH_BOSQUE: los tipos de
                        // generarArbol separados por comas, en turno (7 encino, 9 ocote,
                        // 8 oyamel, 3 pino, 15 mezquite...); sin ella, el encinar (7).
                        // VOXELWORLD_BENCH_LADO: 1 bajo la copa, 2 a media distancia
                        // (desde el borde), 3 lejos y en alto, 4 DENTRO de una copa (el
                        // jugador la atraviesa: se aparta sin deformarse), 5 de cerca a
                        // un arbol del borde (ramas maestras y ramilletes).
                        World& w = g_gameState->world;
                        const int base = by + 14, x0 = bx + 6, z0 = bz - 24;
                        std::vector<int> tipos;
                        {
                            const char* lb = getenv("VOXELWORLD_BENCH_BOSQUE");
                            std::string s = lb ? lb : "7";
                            size_t i = 0;
                            while (i < s.size()) {
                                const size_t j = s.find(',', i);
                                tipos.push_back(atoi(s.substr(i, j == std::string::npos ? std::string::npos : j - i).c_str()));
                                if (j == std::string::npos) break;
                                i = j + 1;
                            }
                            if (tipos.empty()) tipos.push_back(7);
                        }
                        const double tB = glfwGetTime();
                        const bool lote = !w.enLote();
                        if (lote) w.abrirLote();
                        for (int dx = 0; dx < 48; ++dx)
                            for (int dz = 0; dz < 48; ++dz)
                                for (int dy = -2; dy <= 30; ++dy) {
                                    const BlockType q = dy < 0 ? BLOCK_STONE : (dy == 0 ? BLOCK_GRASS : BLOCK_AIR);
                                    if (w.getBlock(x0 + dx, base + dy, z0 + dz) != q) w.setBlock(x0 + dx, base + dy, z0 + dz, q);
                                }
                        int n = 0;
                        for (int a = 0; a < 8; ++a)
                            for (int b = 0; b < 8; ++b, ++n)
                                w.generarArbol(x0 + 3 + 6 * a + (b & 1), base + 1, z0 + 3 + 6 * b + (a & 1),
                                               tipos[(size_t)n % tipos.size()], n * 7);
                        if (lote) w.cerrarLote();
                        int nodos = 0;
                        for (int dx = 0; dx < 48; ++dx)
                            for (int dz = 0; dz < 48; ++dz)
                                for (int dy = 1; dy <= 30; ++dy)
                                    if (esHojaDeArbol(w.getBlock(x0 + dx, base + dy, z0 + dz))) ++nodos;
                        std::cout << "[BOSQUE] " << n << " arboles, " << nodos << " nodos de follaje en "
                                  << (glfwGetTime() - tB) * 1000.0 << " ms (follaje "
                                  << (Follaje::hojasSonBloque() ? "BLOQUE" : "ARBOL") << ")" << std::endl;
                        const char* ladoB = getenv("VOXELWORLD_BENCH_LADO");
                        const char lb = ladoB ? *ladoB : '1';
                        const float cxB = (float)x0 + 24.0f, czB = (float)z0 + 24.0f;
                        benchFijoYaw = 90.0f;
                        if (lb == '2')      { benchFijoPos = Vec3((float)x0 + 64.0f, (float)base + 5.0f, czB); benchFijoPitch = -4.0f; }
                        else if (lb == '3') { benchFijoPos = Vec3((float)x0 + 130.0f, (float)base + 34.0f, czB); benchFijoPitch = -14.0f; }
                        else if (lb == '4' || lb == '5') {
                            // El arbol de la esquina (a = 7, b = 3): su copa, buscada en la columna.
                            const int tx = x0 + 3 + 6 * 7 + 1, tz = z0 + 3 + 6 * 3 + 1;
                            int copa = base + 6;
                            for (int y = base + 1; y <= base + 30; ++y)
                                if (esHojaDeArbol(w.getBlock(tx + 1, y, tz))) { copa = y; break; }
                            if (lb == '4') { benchFijoPos = Vec3((float)tx + 1.6f, (float)copa + 0.5f, (float)tz + 0.5f); benchFijoPitch = 10.0f; }
                            else           { benchFijoPos = Vec3((float)tx + 7.5f, (float)copa - 0.5f, (float)tz + 0.5f); benchFijoPitch = 8.0f; }
                        } else              { benchFijoPos = Vec3(cxB + 2.5f, (float)base + 1.0f, czB + 0.5f); benchFijoPitch = 18.0f; }
                        const double espera = getenv("VOXELWORLD_BENCH_ESPERA") ? atof(getenv("VOXELWORLD_BENCH_ESPERA")) : 20.0;
                        benchFijoHasta = glfwGetTime() + 600.0;
                        benchFotoEn = glfwGetTime() + espera;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'H') {
                        // LOS COLIBRIES (2026-12-15, PEDIDO: el garganta rubi). Una
                        // explanada de pasto en alto con una fila de nochebuenas y
                        // dalias, dos postes, y cuatro garganta rubi puestos a mano
                        // y quietos (pausaIA): macho y hembra cerniendo junto a las
                        // flores y macho y hembra posados en los postes. El sol de la
                        // manana (VOXELWORLD_BENCH_HORA=9) queda a la espalda de la
                        // camara (mira al oeste): gorguera roja; por la tarde (=16)
                        // a contraluz: negra. VOXELWORLD_BENCH_LADO: 1 de cerca a los
                        // que cernen, 2 de cerca a los posados, otro: a distancia de juego.
                        World& w = g_gameState->world;
                        const int gx = bx - 8, gz = bz, base = by + 12, gy = base + 1;
                        for (int dx = -6; dx <= 9; ++dx)
                            for (int dz = -7; dz <= 7; ++dz)
                                for (int dy = -1; dy <= 8; ++dy) {
                                    const BlockType q = dy == -1 ? BLOCK_STONE : (dy == 0 ? BLOCK_GRASS : BLOCK_AIR);
                                    if (w.getBlock(gx + dx, base + dy, gz + dz) != q) w.setBlock(gx + dx, base + dy, gz + dz, q);
                                }
                        for (int k = -3; k <= 3; ++k)
                            w.setBlock(gx, gy, gz + k, Compuesto::Flor::crear((uint16_t)((k & 1) ? Compuesto::Flor::DALIA : Compuesto::Flor::NOCHEBUENA),
                                                                             Compuesto::Flor::ABIERTA, (uint16_t)((k + 3) * 5 & 15)));
                        w.setBlock(gx + 1, gy, gz + 1, BLOCK_WOOD_ENCINO);
                        w.setBlock(gx + 1, gy, gz + 2, BLOCK_WOOD_ENCINO);
                        Colibries::Mundo& cm = g_gameState->colibries;
                        cm.aves.clear();
                        cm.pausaIA = true;
                        // VOXELWORLD_BENCH_ESPECIE=<id de la tabla> ("pico_ancho", ...):
                        // la misma escena con otra especie; sin ella, el garganta rubi.
                        const char* espB = getenv("VOXELWORLD_BENCH_ESPECIE");
                        const int espI = espB ? Colibries::buscarEspecie(espB) : -1;
                        const int gr = espI > 0 ? espI : Colibries::ID_GARGANTA_RUBI;
                        const float alPer = Colibries::especieDe(gr).alturaPercha;
                        // yaw 0 = el pico hacia +Z; pi/2 = hacia +X (hacia la camara).
                        // Los que cernen, junto a las flores (a la altura de sus
                        // cabezas) y de tres cuartos hacia la camara para que se vea
                        // la gorguera; los posados, en lo alto de los postes.
                        // VOXELWORLD_BENCH_SIN_AVES: la misma escena sin ellos (A/B de coste).
                        if (!getenv("VOXELWORLD_BENCH_SIN_AVES")) {
                        cm.forzar(gr, true,  (float)gx + 0.62f, (float)gy + 1.12f, (float)gz - 1.45f, Colibries::ESTACIONARIO, 1.5708f + 0.75f);
                        cm.forzar(gr, false, (float)gx + 0.62f, (float)gy + 1.10f, (float)gz - 0.55f, Colibries::ESTACIONARIO, 1.5708f - 0.75f);
                        cm.forzar(gr, true,  (float)gx + 1.5f, (float)gy + 1.0f + alPer, (float)gz + 1.5f, Colibries::PERCHADO, 1.5708f + 0.6f);
                        cm.forzar(gr, false, (float)gx + 1.5f, (float)gy + 1.0f + alPer, (float)gz + 2.5f, Colibries::PERCHADO, 1.5708f - 0.6f);
                        // ⭐ FPS (2026-12-22): VOXELWORLD_BENCH_AVES=N anade N mas, cerniendo
                        // en una rejilla delante de la camara (las especies de la tabla por
                        // turno, macho y hembra), para medir el dibujo con muchas aves
                        // (el generador del creativo ya no tiene tope).
                        // VOXELWORLD_BENCH_AVES_ATRAS=d: la rejilla, d bloques mas lejos (a mas de
                        // 12 bloques se dibujan como de lejos: desde su VBO).
                        if (const char* nAv = getenv("VOXELWORLD_BENCH_AVES")) {
                            const int N = (std::max)(0, (std::min)(400, atoi(nAv)));
                            const float atras = getenv("VOXELWORLD_BENCH_AVES_ATRAS") ? (float)atof(getenv("VOXELWORLD_BENCH_AVES_ATRAS")) : 0.0f;
                            const int nEsp = Colibries::numEspecies();
                            for (int k = 0; k < N; ++k) {
                                const int esp = nEsp > 1 ? 1 + k % (nEsp - 1) : 0;
                                const float ax = (float)gx - 1.0f - atras - (float)((k / 13) % 6) * 1.1f;
                                const float az = (float)gz - 6.0f + (float)(k % 13);
                                const float ay = (float)gy + 1.2f + (float)(k / 78) * 0.9f;
                                cm.forzar(esp, (k & 1) == 0, ax, ay, az, Colibries::ESTACIONARIO, 1.5708f + 0.4f * (float)((k % 5) - 2));
                            }
                        }
                        // ANIMACIONES (2026-12-17). VOXELWORLD_BENCH_ANIM elige la escena:
                        //   TORPOR   los dos posados, en torpor (esponjados, respiracion lenta)
                        //   CORTEJO  solo un macho y una hembra: ella posada en el poste, el
                        //            haciendo su despliegue delante (la IA corre: sin pausa)
                        //   (sin ella) la escena de siempre, animada aunque la IA este quieta.
                        // VOXELWORLD_BENCH_LENTO=k ralentiza la animacion k veces.
                        if (const char* modoC = getenv("VOXELWORLD_BENCH_ANIM")) {
                            if (std::strcmp(modoC, "TORPOR") == 0) {
                                for (Colibries::Ave& a : cm.aves) if (a.estado == Colibries::PERCHADO) a.estado = Colibries::TORPOR;
                            } else if (std::strcmp(modoC, "CORTEJO") == 0) {
                                cm.aves.clear();
                                cm.pausaIA = false;
                                const int hembra = cm.forzar(gr, false, (float)gx + 1.5f, (float)gy + 1.0f + alPer, (float)gz + 1.5f, Colibries::PERCHADO, 1.5708f);
                                const int macho = cm.forzar(gr, true, (float)gx + 2.7f, (float)gy + 1.6f, (float)gz + 1.5f, Colibries::ESTACIONARIO, -1.5708f);
                                cm.forzarCortejo(macho, hembra);
                            }
                            // LA VIDA (2026-12-17):
                            //   DORMIDO  los dos posados duermen (normotermicos, sin torpor)
                            //   CADAVER  dos cadaveres (macho y hembra) en el pasto
                            //   NIDO     un nido con sus 2 huevos en lo alto del poste y la
                            //            hembra en el otro
                            //   POLLOS   el nido con 2 pollos a media crianza
                            else if (std::strcmp(modoC, "DORMIDO") == 0) {
                                for (Colibries::Ave& a : cm.aves) if (a.estado == Colibries::PERCHADO) a.dormido = true;
                            } else if (std::strcmp(modoC, "CADAVER") == 0) {
                                cm.aves.clear();
                                cm.soltarCadaver((float)gx + 1.75f, (float)gy, (float)gz + 1.05f, 0.5f, gr, true);
                                cm.soltarCadaver((float)gx + 1.55f, (float)gy, (float)gz + 2.05f, 2.4f, gr, false);
                                for (Colibries::Cadaver& c : cm.cadaveres) c.enSuelo = true;
                            } else if (std::strcmp(modoC, "NIDO") == 0 || std::strcmp(modoC, "POLLOS") == 0) {
                                const bool pollos = modoC[0] == 'P';
                                cm.aves.clear();
                                const int h = cm.forzar(gr, false, (float)gx + 1.5f, (float)gy + 1.0f + alPer, (float)gz + 2.5f, Colibries::PERCHADO, 1.5708f - 0.6f);
                                const int n = cm.forzarNido(gr, (float)gx + 1.5f, (float)gy + 1.0f, (float)gz + 1.5f,
                                                            pollos ? Colibries::N_POLLOS : Colibries::N_INCUBACION, h);
                                Colibries::Nido& N = cm.nidos[(size_t)n];
                                N.giro = 0.4f;
                                if (pollos) N.tEtapa = cm.dias - 0.55 * N.durEtapa;   // a media crianza
                                cm.aves[(size_t)h].percheX = (float)gx + 1.5f;           // ella, en su poste
                                cm.aves[(size_t)h].percheZ = (float)gz + 2.5f;
                            }
                        }
                        }
                        const char* ladoC = getenv("VOXELWORLD_BENCH_LADO");
                        const char lc = ladoC ? *ladoC : '0';
                        if (lc == '1')      { benchFijoPos = Vec3((float)gx + 1.55f, (float)gy - 0.50f, (float)gz - 1.0f); benchFijoPitch = 0.0f; }
                        else if (lc == '2') { benchFijoPos = Vec3((float)gx + 2.25f, (float)gy - 0.55f, (float)gz + 2.0f); benchFijoPitch = -8.0f; }
                        else                { benchFijoPos = Vec3((float)gx + 6.5f, (float)gy, (float)gz + 0.5f); benchFijoPitch = -8.0f; }
                        benchFijoYaw = 90.0f;     // mirando al oeste (-X)
                        // Los cadaveres y el nido se miran desde arriba.
                        if (const char* mC = getenv("VOXELWORLD_BENCH_ANIM"))
                            if (lc == '2' && (std::strcmp(mC, "CADAVER") == 0 || std::strcmp(mC, "NIDO") == 0 || std::strcmp(mC, "POLLOS") == 0))
                                benchFijoPitch = std::strcmp(mC, "CADAVER") == 0 ? -45.0f : -28.0f;
                        benchFijoHasta = glfwGetTime() + (getenv("VOXELWORLD_BENCH_AVES") ? 40.0 : 14.0);   // (con muchas aves, tiempo para medir)
                        benchFotoEn = glfwGetTime() + 10.0;
                        std::cout << "[BENCH] colibries en " << gx << "," << gy << "," << gz << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == 'N') {
                        // Dos nopales de Castilla sobre una explanada de pasto,
                        // para fotografiar el cubo, las espinas y las tunas.
                        // VOXELWORLD_BENCH_LADO=1 acerca la camara.
                        World& w = g_gameState->world;
                        const int cx = bx + 9, cz = bz;
                        for (int dx = -11; dx <= 8; ++dx)
                            for (int dz = -10; dz <= 10; ++dz)
                                for (int dy = 0; dy <= 18; ++dy) { const BlockType q = dy == 0 ? BLOCK_GRASS : BLOCK_AIR; if (w.getBlock(cx + dx, by + dy, cz + dz) != q) w.setBlock(cx + dx, by + dy, cz + dz, q); }
                        // Varios, para ver tallas distintas (la talla sale de la posicion).
                        for (int k = -2; k <= 2; ++k) w.generarNopal(cx + 2, by + 1, cz + k * 4);
                        w.generarNopal(cx + 6, by + 1, cz - 5);
                        w.generarNopal(cx + 6, by + 1, cz + 4);
                        const bool cerca = getenv("VOXELWORLD_BENCH_LADO") && atoi(getenv("VOXELWORLD_BENCH_LADO")) == 1;
                        benchFijoPos = Vec3((float)bx + (cerca ? 7.5f : 0.5f), (float)by + (cerca ? 3.2f : 6.0f), (float)bz + (cerca ? -1.5f : 0.5f));
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = cerca ? -4.0f : -6.0f;
                        benchFijoHasta = glfwGetTime() + 12.0;
                        benchFotoEn = glfwGetTime() + 8.0;
                        std::cout << "[BENCH] nopales en " << cx << "," << by + 1 << "," << cz - 2 << " pieza=" << (int)w.getBlock(cx, by + 1, cz - 2)
                                  << " encima=" << (int)w.getBlock(cx, by + 2, cz - 2) << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '9') {
                        // Un estanque de fondo irregular (piedra a varias alturas,
                        // niveles de tierra, arena y pasto) lleno de agua quieta,
                        // para fotografiar como se ve el fondo a traves del agua.
                        World& w = g_gameState->world;
                        const Vec3 f = g_gameState->player.getForward();
                        const float fl = std::sqrt(f.x * f.x + f.z * f.z);
                        (void)fl;
                        // Siempre hacia el este, y la camara fija en el borde, alta.
                        const int cx = bx + 9, cz = bz;
                        const int y0 = by + 1;                      // el fondo del estanque, sobre el suelo
                        benchFijoPos = Vec3((float)bx + 2.5f, (float)by + 7.0f, (float)bz + 0.5f);
                        benchFijoYaw = 270.0f;
                        benchFijoPitch = getenv("VOXELWORLD_BENCH_PICADO") ? (float)atof(getenv("VOXELWORLD_BENCH_PICADO")) : -38.0f;
                        benchFijoHasta = glfwGetTime() + 20.0;
                        benchFotoEn = glfwGetTime() + 16.0;
                        for (int dx = -8; dx <= 8; ++dx)
                            for (int dz = -8; dz <= 8; ++dz)
                                for (int dy = 0; dy <= 9; ++dy) w.setBlock(cx + dx, by + dy, cz + dz, dy == 0 ? BLOCK_STONE : BLOCK_AIR);
                        for (int dx = -6; dx <= 6; ++dx)
                            for (int dz = -6; dz <= 6; ++dz) {
                                const bool borde = std::abs(dx) == 6 || std::abs(dz) == 6;
                                if (borde) { for (int dy = 0; dy <= 4; ++dy) w.setBlock(cx + dx, y0 + dy, cz + dz, BLOCK_COBBLESTONE); continue; }
                                const uint32_t h = (uint32_t)(dx * 73856093) ^ (uint32_t)(dz * 19349663);
                                const int alto = (int)((h >> 5) % 3u);                 // 0..2 bloques de fondo
                                for (int dy = 0; dy < alto; ++dy)
                                    w.setBlock(cx + dx, y0 + dy, cz + dz, ((h >> 9) & 1u) ? BLOCK_DIRT : BLOCK_GRASS);
                                // Encima, a veces una capa parcial de algo.
                                int yAgua = y0 + alto;
                                const int clase = (int)((h >> 12) % 5u);
                                if (clase == 1) { w.setBlock(cx + dx, yAgua, cz + dz, conNivel(BLOCK_DIRT, 3)); ++yAgua; }
                                if (clase == 2) { w.setBlock(cx + dx, yAgua, cz + dz, conNivel(BLOCK_SAND, 5)); ++yAgua; }
                                if (clase == 3) { w.setBlock(cx + dx, yAgua, cz + dz, conNivel(BLOCK_GRASS, 2)); ++yAgua; }
                                for (int yy = yAgua; yy <= y0 + 3; ++yy)
                                    w.setBlock(cx + dx, yy, cz + dz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                            }
                        std::cout << "[BENCH] estanque en " << cx << "," << y0 << "," << cz << " pared=" << (int)w.getBlock(cx - 6, y0 + 2, cz)
                                  << " (adoquin " << (int)BLOCK_COBBLESTONE << ") agua=" << (int)w.getBlock(cx, y0 + 3, cz)
                                  << " suelo=" << (int)w.getBlock(cx, by, cz) << " cargado=" << w.chunkCargadoEn(cx, cz) << std::endl;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '8') {
                        // VHFE: un estanque con borde y, en medio, un deposito
                        // elevado lleno de agua al que se le abre una brecha
                        // abajo. Para fotografiar la rotura y el agua asentada.
                        World& w = g_gameState->world;
                        const Vec3 f = g_gameState->player.getForward();
                        const float fl = std::sqrt(f.x * f.x + f.z * f.z);
                        const Vec3 fh(fl > 0.01f ? f.x / fl : 1.0f, 0.0f, fl > 0.01f ? f.z / fl : 0.0f);
                        const int cx = bx + (int)std::lround(fh.x * 9.0f), cz = bz + (int)std::lround(fh.z * 9.0f);
                        for (int dx = -9; dx <= 9; ++dx)
                            for (int dz = -9; dz <= 9; ++dz)
                                for (int dy = -1; dy <= 9; ++dy)
                                    w.setBlock(cx + dx, by + dy, cz + dz, dy == -1 ? BLOCK_PLANKS : BLOCK_AIR);
                        for (int dx = -7; dx <= 7; ++dx)
                            for (int dz = -7; dz <= 7; ++dz)
                                if (std::abs(dx) == 7 || std::abs(dz) == 7)
                                    for (int dy = 0; dy <= 1; ++dy) w.setBlock(cx + dx, by + dy, cz + dz, BLOCK_STONE);
                        for (int dx = -2; dx <= 2; ++dx)
                            for (int dz = -2; dz <= 2; ++dz)
                                for (int dy = 0; dy <= 5; ++dy) {
                                    const bool pared = std::abs(dx) == 2 || std::abs(dz) == 2;
                                    if (pared) w.setBlock(cx + dx, by + dy, cz + dz, BLOCK_COBBLESTONE);
                                    else if (dy <= 4) w.setBlock(cx + dx, by + dy, cz + dz, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
                                }
                        // Unas columnas, para ver como las rodea.
                        w.setBlock(cx + 5, by, cz + 4, BLOCK_STONE);
                        w.setBlock(cx - 5, by, cz - 3, BLOCK_STONE);
                        w.setBlock(cx - 4, by, cz + 5, BLOCK_STONE);
                        // La brecha, en la pared que mira al jugador.
                        if (std::fabs(fh.x) > std::fabs(fh.z)) w.setBlock(cx - (fh.x > 0 ? 2 : -2), by, cz, BLOCK_AIR);
                        else w.setBlock(cx, by, cz - (fh.z > 0 ? 2 : -2), BLOCK_AIR);
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '6') {
                        // Un suelo de tablones y, delante, un item de cada clase
                        // de materia (MateriaItem.h), para fotografiar sus formas.
                        World& w = g_gameState->world;
                        for (int dx = -6; dx <= 6; ++dx)
                            for (int dz = -6; dz <= 6; ++dz)
                                for (int dy = -1; dy <= 5; ++dy)
                                    w.setBlock(bx + dx, by + dy, bz + dz, dy == -1 ? BLOCK_PLANKS : BLOCK_AIR);
                        const Vec3 f = g_gameState->player.getForward();
                        const float fl = std::sqrt(f.x * f.x + f.z * f.z);
                        const Vec3 fh(fl > 0.01f ? f.x / fl : 1.0f, 0.0f, fl > 0.01f ? f.z / fl : 0.0f);
                        const Vec3 lado(-fh.z, 0.0f, fh.x);
                        const int na = Quimica::cationDeElemento(8), fe = Quimica::cationDeElemento(22);
                        BlockType COSAS[14] = {
                            BLOCK_CENIZA, Quimica::deCompuesto(fe, Quimica::A_OXIDO, Quimica::POLVO),
                            Quimica::deCompuesto(na, Quimica::A_CLORURO, Quimica::MINERAL), BLOCK_SMITHSONITA,
                            BLOCK_COAL_ITEM, Quimica::deElemento(25, Quimica::MINERAL),
                            BLOCK_LINGOTE_COBRE, Quimica::deElemento(71, Quimica::PURO),
                            BLOCK_PEDAZO_COBRE, Quimica::deElemento(71, Quimica::PEPITA),
                            Quimica::deElemento(Quimica::E_O, Quimica::PURO), Quimica::deElemento(Quimica::E_CL, Quimica::PURO),
                            Quimica::deElemento(Quimica::E_S, Quimica::PURO), BLOCK_CAL };
                        if (getenv("VOXELWORLD_BENCH_NUEVOS")) {
                            // Los del segundo reparto: minerales naturales, aleaciones con nombre, hidratos...
                            auto nat = [](const char* nombre, Quimica::Forma fo) {
                                for (int k = 0; k < Quimica::numNaturales(); ++k)
                                    if (std::string(Quimica::natural(k).nombre) == nombre) return Quimica::deNatural(k, fo);
                                return BLOCK_STONE;
                            };
                            auto ale = [](const char* nombre) {
                                for (int k = 0; k < Quimica::numPropias(); ++k)
                                    if (std::string(Quimica::propia(k).nombre) == nombre) return Quimica::dePropia(k, Quimica::PURO);
                                return BLOCK_STONE;
                            };
                            const int cu = Quimica::cationDeElemento(25), zn = Quimica::cationDeElemento(26);
                            const BlockType N[14] = {
                                nat("CALCOPIRITA", Quimica::MINERAL), nat("MALAQUITA", Quimica::MINERAL),
                                nat("AZURITA", Quimica::MINERAL), nat("GALENA", Quimica::MINERAL),
                                nat("CUPRITA", Quimica::MINERAL), nat("TURQUESA", Quimica::MINERAL),
                                nat("MALAQUITA", Quimica::POLVO),
                                ale("ALPACA"), ale("ACERO AISI 1045"), ale("ACERO INOXIDABLE 316"),
                                Quimica::deHidrato(cu, Quimica::A_SULFATO), Quimica::deEstado2(cu, Quimica::A_CLORURO, Quimica::MINERAL),
                                Quimica::deCompuesto(zn, Quimica::A_ESTEARATO, Quimica::POLVO), nat("CALCANTITA", Quimica::MINERAL) };
                            for (int i = 0; i < 14; ++i) COSAS[i] = N[i];
                        }
                        if (getenv("VOXELWORLD_BENCH_TAZONES")) {
                            // Los tazones en 3D: vacios, con agua y con aguamiel.
                            for (int i = 0; i < 14; ++i) {
                                const JuegoDeTazon& j = juegoDeTazon(i % NUM_JUEGOS_DE_TAZON);
                                COSAS[i] = i < 5 ? j.vacio : (i < 10 ? j.agua : j.aguamiel);
                            }
                        }
                        for (int i = 0; i < 14; ++i) {
                            const float k = (float)(i % 7 - 3) * 0.62f, lejos = i < 7 ? 1.7f : 2.6f;
                            g_gameState->dejarItem(Vec3(pj.x + fh.x * lejos + lado.x * k, (float)by + 0.3f,
                                                        pj.z + fh.z * lejos + lado.z * k), COSAS[i]);
                        }
                        InventorySlot& s = g_gameState->inventory.at(g_gameState->inventory.selectedSlot);
                        s.blockType = getenv("VOXELWORLD_BENCH_TAZONES") ? COSAS[6]
                                    : (getenv("VOXELWORLD_BENCH_NUEVOS") ? COSAS[1] : Quimica::deElemento(71, Quimica::PURO));
                        s.count = 3;
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '5') {
                        // Un cuarto con las cuatro paredes de bloques de la
                        // quimica y unos items en el suelo, para fotografiarlos.
                        World& w = g_gameState->world;
                        std::vector<BlockType> bq, iq;
                        for (int q = Quimica::BASE; q < Quimica::FIN; ++q)
                            if (Quimica::esBloque((BlockType)q)) bq.push_back((BlockType)q);
                            else if (Quimica::es((BlockType)q)) iq.push_back((BlockType)q);
                        int n = 0;
                        for (int dx = -5; dx <= 5; ++dx)
                            for (int dz = -5; dz <= 5; ++dz)
                                for (int dy = -1; dy <= 5; ++dy) {
                                    const bool pared = std::abs(dx) == 5 || std::abs(dz) == 5;
                                    BlockType pon = BLOCK_AIR;
                                    if (dy == -1) pon = BLOCK_PLANKS;
                                    else if (pared && dy <= 3) pon = bq[(size_t)(n++ * 37) % bq.size()];
                                    w.setBlock(bx + dx, by + dy, bz + dz, pon);
                                }
                        for (int i = 0; i < 12; ++i)
                            g_gameState->dejarItem(Vec3(bx + 0.5f + (float)(i % 6 - 3) * 0.9f, by + 0.6f,
                                                        bz + 0.5f + (i < 6 ? 2.5f : -2.5f)),
                                                   iq[(size_t)(i * 331) % iq.size()]);
                        for (int i = 0; i < 9; ++i) {
                            InventorySlot& s = g_gameState->inventory.at(i);
                            s.blockType = iq[(size_t)(i * 457 + 3) % iq.size()];
                            s.count = 5;
                        }
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '4') {
                        // Un muro de piedra con las seis especies, en sus tres
                        // tamanos, agarradas a la pared, al suelo y al techo.
                        World& w = g_gameState->world;
                        const Vec3 f = g_gameState->player.getForward();
                        const int sx = std::fabs(f.x) > std::fabs(f.z) ? (f.x > 0 ? 1 : -1) : 0;
                        const int sz = sx == 0 ? (f.z > 0 ? 1 : -1) : 0;
                        for (int e = 0; e < (int)Mineral::N_ESPECIES; ++e)
                            for (int t = 0; t < 4; ++t) {
                                const int lado = (e - 3) * 1 + (e >= 3 ? 1 : 0), alto = t;
                                const int px = bx + sx * 4 + (sx == 0 ? lado : 0), pz = bz + sz * 4 + (sz == 0 ? lado : 0);
                                w.setBlock(px, by + alto, pz, BLOCK_STONE);
                                const uint16_t ag = Mineral::agarreHacia(-sx, 0, -sz);
                                w.setBlock(px - sx, by + alto, pz - sz, Mineral::crearCon((uint16_t)e, 1 + t * 3, ag, (uint16_t)(e + t)));       // de 1, 4, 7 y 10
                            }
                        for (int e = 0; e < (int)Mineral::N_ESPECIES; ++e) {
                            const int lado = (e - 3) + (e >= 3 ? 1 : 0);
                            const int px = bx + sx * 2 + (sx == 0 ? lado : 0), pz = bz + sz * 2 + (sz == 0 ? lado : 0);
                            if (w.getBlock(px, by, pz) == BLOCK_AIR && w.getBlock(px, by - 1, pz) != BLOCK_AIR)
                                w.setBlock(px, by, pz, Mineral::crear((uint16_t)e, Mineral::GRANDE, Mineral::SUELO, (uint16_t)e));
                        }
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '2') {
                        static const Compuesto::Familia FAMS[8] = {
                            Compuesto::FAM_MAGUEY_TOBAZICHE, Compuesto::FAM_AGAVE_KARWINSKII,
                            Compuesto::FAM_MAGUEY_MADRECUIXE, Compuesto::FAM_AGAVE_FOURCROYDES,
                            Compuesto::FAM_AGAVE_AMERICANA, Compuesto::FAM_MAGUEY_ESPADIN,
                            Compuesto::FAM_AGAVE_ALBOMARGINATA, Compuesto::FAM_MAGUEY_SALMIANA };
                        for (int i = 0; i < 8; ++i) {
                            const int xx = bx - 10 + i * 3;
                            for (int dx = -1; dx <= 1; ++dx)
                                for (int dz = -8; dz <= -6; ++dz) {
                                    g_gameState->world.setBlock(xx + dx, by - 1, bz + dz, BLOCK_DIRT);
                                    for (int dy = 0; dy < 5; ++dy)
                                        g_gameState->world.setBlock(xx + dx, by + dy, bz + dz, BLOCK_AIR);
                                }
                            const BlockType planta = Compuesto::AgaveRigido::nuevo(FAMS[i], Compuesto::AgaveAzul::MADURA, (uint16_t)i);
                            for (int dy = 0; dy < Compuesto::AgaveRigido::celdasDe(planta); ++dy)
                                g_gameState->world.setBlock(xx, by + dy, bz - 7,
                                                            Compuesto::AgaveRigido::conSegmento(planta, (uint16_t)dy));
                        }
                    } else if (*getenv("VOXELWORLD_BENCH_PIEZAS") == '3') {
                        // Con =3, las cuatro flores en sus cinco etapas (una
                        // fila por especie, del brote a la abierta) y un sisal.
                        // A los cuatro lados, para que se vean se mire a donde se mire.
                        for (int dx = -9; dx <= 9; ++dx)
                            for (int dz = -9; dz <= 9; ++dz) {
                                g_gameState->world.setBlock(bx + dx, by - 1, bz + dz, BLOCK_GRASS);
                                for (int dy = 0; dy < 5; ++dy)
                                    g_gameState->world.setBlock(bx + dx, by + dy, bz + dz, BLOCK_AIR);
                            }
                        for (int lado = 0; lado < 4; ++lado)
                            for (int e = 0; e < (int)Compuesto::Flor::N_ESPECIES; ++e)
                                for (int t = 0; t < (int)Compuesto::Flor::N_ETAPAS; ++t) {
                                    const int l = -4 + t * 2 + (e & 1), f = 3 + e;
                                    const int ox = lado == 0 ? l : (lado == 1 ? -l : (lado == 2 ? -f : f));
                                    const int oz = lado == 0 ? -f : (lado == 1 ? f : (lado == 2 ? l : -l));
                                    g_gameState->world.setBlock(bx + ox, by, bz + oz,
                                        Compuesto::Flor::crear((uint16_t)e, (uint16_t)t, (uint16_t)(e + t)));
                                }
                        const BlockType sisal = Compuesto::AgaveRigido::nuevo(Compuesto::FAM_MAGUEY_SISAL,
                                                                              Compuesto::AgaveAzul::MADURA, 3);
                        for (int esq = 0; esq < 4; ++esq)
                            for (int dy = 0; dy < Compuesto::AgaveRigido::celdasDe(sisal); ++dy)
                                g_gameState->world.setBlock(bx + ((esq & 1) ? 8 : -8), by + dy, bz + ((esq & 2) ? 8 : -8),
                                                            Compuesto::AgaveRigido::conSegmento(sisal, (uint16_t)dy));
                    } else {
                    static const BlockType MAT[6] = { BLOCK_PLANKS, BLOCK_STONE, BLOCK_DIRT, BLOCK_PLANKS_ENCINO,
                                                      BLOCK_COBBLESTONE, BLOCK_SAND };
                    for (int i = 0; i < 6; ++i) {
                        for (int dy = 0; dy < 3; ++dy)
                            for (int dz = -5; dz <= -3; ++dz)
                                g_gameState->world.setBlock(bx - 3 + i, by + dy, bz + dz, BLOCK_AIR);
                        const BlockType t = i < 5
                            ? Formas::pieza(Formas::materialDe(MAT[i]), i * Formas::POR_CLASE, 2)
                            : BLOCK_MESA_REFINERIA;
                        g_gameState->world.setBlock(bx - 3 + i, by, bz - 4, t);
                        // Detras, otra de la misma clase (la sexta de cada una).
                        if (i < 5)
                            g_gameState->world.setBlock(bx - 3 + i, by, bz - 5,
                                Formas::pieza(Formas::materialDe(MAT[(i + 1) % 5]), i * Formas::POR_CLASE + 6, 2));
                    }
                    }
                }
            }

            // Abrir la pausa en una pantalla concreta (ver benchPausaStr).
            if (benchPausaStr && !benchPausaHecha && g_gameState &&
                g_gameState->screenState == SCREEN_IN_GAME &&
                glfwGetTime() - benchInicio > 14.0) {
                benchPausaHecha = true;
                static const PauseMenuState PANTALLAS[] = {
                    PAUSE_MENU_MAIN, PAUSE_MENU_GRAPHICS, PAUSE_MENU_ESTADISTICAS, PAUSE_MENU_LOGROS,
                    PAUSE_MENU_BUGS, PAUSE_MENU_INFO_MUNDO, PAUSE_MENU_CONTROLES, PAUSE_MENU_ACERCA };
                const int n = std::clamp(atoi(benchPausaStr), 0, 7);
                g_gameState->isPaused = true;
                g_gameState->pauseMenuState = PANTALLAS[n];
                g_paginaEstad = benchPaginaStr ? atoi(benchPaginaStr) : 0;
                g_gameState->cursorLocked = false;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                std::cout << "[BENCH] pausa abierta en la pantalla " << n << std::endl;
            }

            // Avance automatico del banco de pruebas (ver benchCaminar).
            // Picar: se coloca y se rompe un bloque junto al jugador, en
            // alternancia, a un ritmo constante. Va por World::setBlock, o sea
            // exactamente la misma ruta que usa el jugador.
            if (benchPicar && g_gameState &&
                g_gameState->screenState == SCREEN_IN_GAME &&
                (glfwGetTime() - benchInicio) > 3.0) {
                static int tic = 0;
                if ((++tic % 6) == 0) {          // ~20 modificaciones/segundo
                    const int bx = (int)g_gameState->player.position.x + 2;
                    const int by = (int)g_gameState->player.position.y;
                    const int bz = (int)g_gameState->player.position.z;
                    static bool poner = true;
                    // ⚠️ CON LA MARCA DEL JUGADOR PUESTA.
                    //
                    // Sin esto el banco llamaba a setBlock "a pelo", sin pasar
                    // por el guard que usan placeBlock y updateMining. El
                    // resultado es que medía un camino que el jugador real
                    // nunca recorre: sin urgencia, sin prioridad en la cola y
                    // sin la telemetria de cuanto tarda en verse.
                    //
                    // Es el mismo error que ya tuvo este banco con
                    // keys[GLFW_KEY_W]: simular la accion por un atajo interno
                    // en vez de por la ruta de verdad.
                    AccionDelJugador marcaBench;
                    g_gameState->world.setBlock(bx, by, bz,
                        poner ? BLOCK_STONE : BLOCK_AIR);
                    poner = !poner;
                }
            }

            if ((benchCaminar || benchVolar || benchPicar) && g_gameState &&
                g_gameState->screenState == SCREEN_IN_GAME) {
                // ⚠️ keys['w'], NO keys[GLFW_KEY_W].
                //
                // GLFW_KEY_W vale 87 y 'w' vale 119: son casillas DISTINTAS del
                // array. El motor indexa por caracter (lo pone asi keyCallback),
                // asi que marcar la 87 no la leia nadie y el bench se quedaba
                // quieto -- dando mediciones preciosas de un jugador parado
                // (ent=278 sal=278 sin moverse, 160 FPS porque no habia nada
                // que cargar).
                g_gameState->keys['w'] = true;
                if (g_playerController) {
                    g_playerController->getInput().setForward(true);
                    g_playerController->getInput().setSprint(true);

                    // Volando: es el caso que de verdad estresa el streaming.
                    //
                    // Se espera 3 segundos antes de despegar. Sin esa espera el
                    // vuelo se activa en el primer frame dentro del mundo,
                    // cuando el terreno bajo el jugador todavia no esta mallado
                    // -- y el bench se quedaba sin producir un solo informe.
                    if (benchVolar && !g_playerController->isFlying() &&
                        (glfwGetTime() - benchInicio) > 3.0) {
                        g_playerController->setFlying(true);
                    }

                    // ⭐ Y SE GIRA DESPACIO, EN VEZ DE IR EN LINEA RECTA.
                    //
                    // Yendo recto el jugador acaba chocando contra una ladera o
                    // saliendo a mar abierto, y en los dos casos deja de cargar
                    // terreno: los contadores se congelan y la medicion no vale
                    // (se vieron corridas con ent=244 sal=244 sin moverse en 20
                    // segundos, dando 160 FPS porque no habia nada que hacer).
                    //
                    // Girando ~9 grados por segundo describe un circulo amplio,
                    // asi que cruza chunks nuevos durante toda la prueba sin
                    // alejarse tanto como para encallar. Es lo que hace que el
                    // numero medido sea el del streaming y no el de un jugador
                    // parado contra una pared.
                    // Por FRAME y no por segundo: aqui todavia no se ha
                    // calculado deltaTime (se hace mas abajo en el bucle). Para
                    // el banco de pruebas da igual que el giro dependa de los
                    // FPS -- lo que importa es que no vaya recto.
                    g_gameState->player.yaw += 0.06f;
                    if (g_playerController) {
                        g_playerController->getState().yaw = g_gameState->player.yaw;
                    }
                }
            }
            // ⭐ Las texturas, a ratos: 6 ms por cuadro mientras se esta en el
            // menu; de golpe lo que falte en cuanto se sale de el.
            if (!g_cargaDeArranque.hecha && g_gameState) {
                // (Los dos primeros cuadros, nada: primero se ENSENA el menu.)
                static int cuadrosVistos = 0;
                if (g_gameState->screenState != SCREEN_MAIN_MENU) g_cargaDeArranque.todo();
                else if (++cuadrosVistos > 2) g_cargaDeArranque.paso(0.004, true);
            }
            // ⭐ El audio: en el menu, si ya esta; fuera de el, se espera (ver
            // AudioDeArranque). Ya recogido, no cuesta nada.
            if (g_gameState) g_audioDeArranque.recoger(g_gameState->screenState != SCREEN_MAIN_MENU);

            // ⭐ Protección crítica: Verificar que el estado del juego es válido
            if (!g_gameState) {
                std::cerr << "❌ ERROR CRÍTICO: g_gameState es NULL en el bucle principal!" << std::endl;
                break;
            }

            // ⭐⭐⭐ NUEVO: Protección para TextureManager (asegurar que nunca sea null)
            if (g_textureManager == nullptr) {
                std::cerr << "⚠️ WARNING: g_textureManager es NULL! Re-inicializando..." << std::endl;
                g_textureManager = new TextureManager();
    // El array de texturas ANTES de cargar nada: asi cada textura que se
    // cargue se copia a su capa sobre la marcha (ver registrarCapa).
    g_textureManager->crearArrayTexturas();
                g_textureManager->loadAllBlockTextures();
                g_textureManager->precargarTodasLasCaras();
                std::cout << "✅ TextureManager re-inicializado exitosamente" << std::endl;
            }

            auto frame_start = std::chrono::high_resolution_clock::now();
            auto t1 = frame_start, t2 = frame_start;
            double currentTime = glfwGetTime();
            float deltaTime = (float)(currentTime - lastTime);
            lastTime = currentTime;

            // ⭐⭐⭐ PROTECCIÓN: Limitar deltaTime extremo (evita glitches en lag spikes)
            if (deltaTime > 0.1f) {
                deltaTime = 0.1f;  // Máximo 100ms (10 FPS mínimo)
                std::cout << "⚠️ Frame spike detectado, limitando deltaTime" << std::endl;
            }
            if (deltaTime < 0.001f) deltaTime = 0.001f;  // Mínimo 1ms

            // ⭐⭐⭐ ACTUALIZAR SISTEMA DE NIEBLA VOLUMÉTRICA ⭐⭐⭐
            g_gameState->fogSystem.update(deltaTime);

            // La musica: en partida (tambien en pausa) suena cuando le toca.
            {
                // OPCIONES > SONIDO: volumen, y si suena dormido o en los menus.
                const bool enJuego = g_gameState->screenState == SCREEN_IN_GAME;
                const bool suena = enJuego ? (!g_gameState->durmiendo || opSi(Opciones::MUSICA_DORMIDO))
                                           : opSi(Opciones::MUSICA_MENU);
                g_musica.actualizar(deltaTime, suena, (std::min)(1.0f, 0.55f * opF(Opciones::MUSICA_VOLUMEN)));
                // El volumen general, y callado sin el foco de la ventana si se pide.
                const bool sinFoco = opSi(Opciones::SILENCIO_SIN_FOCO) && !glfwGetWindowAttrib(window, GLFW_FOCUSED);
                g_audioMixer.setMasterVolume(sinFoco ? 0.0f : 0.85f * opF(Opciones::VOLUMEN_GENERAL));
            }
            // El corazon y la temperatura del jugador.
            if (!g_gameState->isPaused) actualizarVidaCuerpo(g_gameState, deltaTime);
            else if (g_gameState->screenState == SCREEN_IN_GAME && deltaTime < 0.5f)
                g_estad.sumar(Estadisticas::TIEMPO_PAUSA, deltaTime);

            // ⭐⭐⭐ CRÍTICO: Detector de freeze - si un frame tarda >500ms, algo está mal
            static auto lastFrameTime = std::chrono::high_resolution_clock::now();
            auto frameTime = std::chrono::high_resolution_clock::now();
            auto frameDuration = std::chrono::duration_cast<std::chrono::milliseconds>(frameTime - lastFrameTime).count();
            if (frameDuration > 500) {
                std::cout << "🔴 ADVERTENCIA: Frame tardó " << frameDuration << "ms (posible freeze)" << std::endl;
            }
            lastFrameTime = frameTime;

            // ⭐ MEDIDOR DE FPS
            // Escribe al log cada dos segundos: media, minimo y peor frame
            // de ese tramo. Sin esto no se puede saber si una optimizacion
            // sirve de algo -- solo suponerlo.
            {
                static int   fpsFrames = 0;
                static double fpsAcum  = 0.0;
                static double fpsPeor  = 0.0;
                // ⭐ DESGLOSE POR FASE, no solo el total.
                //
                // "Va a 57 FPS" no dice donde se va el tiempo, y sin eso
                // optimizar es adivinar. Estas cuatro cifras reparten el frame
                // entero, asi que la fase gorda salta a la vista y se ataca esa
                // -- y las demas se dejan en paz.
                static double acPhys = 0.0, acChunks = 0.0,
                              acRender = 0.0, acSwap = 0.0;
                // Reparto del PEOR frame del intervalo. La media dice donde
                // se va el tiempo en general; esto dice donde se fue en el
                // tiron, que suele ser otro sitio.
                static double peorFis = 0.0, peorChunks = 0.0,
                              peorRender = 0.0, peorSwap = 0.0;
                const double dt = (double)frameDuration / 1000.0;

                // ⭐ AVISO DE FRAME LENTO, CON LO QUE PASO EN EL.
                //
                // "peorFrame=185ms" no dice de que fue. Esto imprime el
                // reparto del frame culpable y si coincidio con subir mallas
                // a la GPU, que es la sospecha habitual.
                // DEPURACION > AVISO DE FRAME LENTO (0 = no avisar).
                const double umbralLento = Opciones::umbralFrameLento(g_opciones);
                if (umbralLento > 0.0 && dt > umbralLento) {
                    std::cout << "[LENTO] " << (int)(dt * 1000.0) << "ms"
                              << " fis=" << physics_ms
                              << " chunks=" << chunks_ms
                              << " render=" << render_ms
                              << " swap=" << swap_ms
                              << " | subidas=" << g_subidasEsteFrame
                              << " KB=" << (g_bytesSubidosEsteFrame / 1024)
                              << std::endl;
                }
                g_subidasEsteFrame = 0;
                g_bytesSubidosEsteFrame = 0;

                if (dt > 0.0) {
                    ++fpsFrames;
                    fpsAcum += dt;
                    if (dt > fpsPeor) {
                        fpsPeor = dt;
                        peorFis = physics_ms; peorChunks = chunks_ms;
                        peorRender = render_ms; peorSwap = swap_ms;
                    }
                    acPhys += physics_ms; acChunks += chunks_ms;
                    acRender += render_ms; acSwap += swap_ms;
                    if (fpsAcum >= 2.0) {
                        const double media = (double)fpsFrames / fpsAcum;
                        const double minimo = (fpsPeor > 0.0)
                                            ? 1.0 / fpsPeor : 0.0;
                        const double n = (double)fpsFrames;
                        const bool logFps = opSi(Opciones::LOG_FPS);   // DEPURACION > REGISTRO DE FPS
                        if (!logFps) for (int t = 0; t < T_NUM_TRAMOS; ++t) g_tramosMs[t] = 0.0;
                        if (logFps) {
                            static const char* const NOMBRES[T_NUM_TRAMOS] = {
                                "agua", "items", "fauna", "caidas", "luz", "hojas",
                                "anim", "minado", "particulas", "cielo", "mundo" };
                            std::cout << "[TRAMOS](ms/frame)";
                            for (int t = 0; t < T_NUM_TRAMOS; ++t) {
                                std::cout << " " << NOMBRES[t] << "="
                                          << (g_tramosMs[t] / (double)fpsFrames);
                                g_tramosMs[t] = 0.0;
                            }
                            std::cout << std::endl;
                        }
                        {
                            // El grabador (render/Inmediato.h): glBegin pedidos
                            // frente a llamadas que llegaron de verdad al driver.
                            const auto e = Render::Inmediato::tomarEstadisticas();
                            if (logFps) std::cout << "[LOTES](por cuadro) pedidos=" << (e.lotes / n)
                                                  << " dibujos=" << (e.dibujos / n)
                                                  << " vertices=" << (e.vertices / n)
                                                  << " lecturas=" << (e.lecturas / n)
                                                  << (Render::Inmediato::desactivado() ? " (VW_SIN_LOTES)" : "")
                                                  << std::endl;
                        }
                        if (logFps) TiempoGPU::informe(std::cout);
                        if (logFps) std::cout << "[FPS] media=" << (int)media
                                  << " minimo=" << (int)minimo
                                  << " peorFrame=" << (int)(fpsPeor * 1000.0)
                                  << "ms"
                                  << " | fis=" << (acPhys / n)
                                  << " chunks=" << (acChunks / n)
                                  << " render=" << (acRender / n)
                                  << " swap=" << (acSwap / n)
                                  << " (ms/frame)"
                                  << " | peor: fis=" << peorFis
                                  << " chunks=" << peorChunks
                                  << " render=" << peorRender
                                  << " swap=" << peorSwap
                                  << " | mallasGPU=" << (g_bytesMallasGPU >> 20) << "MB" << std::endl;
                        fpsFrames = 0; fpsAcum = 0.0; fpsPeor = 0.0;
                        acPhys = acChunks = acRender = acSwap = 0.0;
                    }
                }
            }

            // ⭐⭐⭐ NUEVO: Sistema de repetición automática de BACKSPACE
            if (g_gameState->backspacePressed) {
                double timeSinceFirstPress = currentTime - g_gameState->backspaceFirstPressTime;
                double timeSinceLastRepeat = currentTime - g_gameState->backspaceLastRepeatTime;

                // Después del delay inicial, empezar a repetir
                if (timeSinceFirstPress >= g_gameState->backspaceRepeatDelay) {
                    // Repetir a la velocidad configurada
                    if (timeSinceLastRepeat >= g_gameState->backspaceRepeatRate) {
                        // Borrar carácter según el contexto activo
                        if (g_gameState->isEditingWorldName && g_gameState->screenState == SCREEN_WORLD_SELECT) {
                            if (!g_gameState->editingWorldNewName.empty()) {
                                Utf8::borrar(g_gameState->editingWorldNewName);
                            }
                        } else if (g_gameState->screenState == SCREEN_WORLD_CREATE) {
                            if (g_gameState->isEditingNewWorldName && !g_gameState->newWorldName.empty()) {
                                Utf8::borrar(g_gameState->newWorldName);
                            } else if (g_gameState->isEditingNewWorldSeed && !g_gameState->newWorldSeed.empty()) {
                                g_gameState->newWorldSeed.pop_back();
                            }
                        }
                        g_gameState->backspaceLastRepeatTime = currentTime;
                    }
                }
            }

        frameCount++;
        fpsTimer += deltaTime;
        if (fpsTimer >= 1.0) {
            char title[256];
            // El literal fijo "[60FPS]" se mostraba aunque el juego fuera a 15
            // FPS: no era una medida, solo texto. El contador real ya va
            // justo detras.
            sprintf(title, "Voxel World | FPS:%d | Phys:%.1fms Chunks:%.1fms Render:%.1fms | Pos:%.0f,%.0f,%.0f",
                    frameCount, physics_ms, chunks_ms, render_ms,
                    g_gameState->player.position.x,
                    g_gameState->player.position.y,
                    g_gameState->player.position.z);
            glfwSetWindowTitle(window, title);
            frameCount = 0;
            fpsTimer = 0;
        }

        // EL CIELO CAMBIA CON LA HORA: del azul del mediodia al casi negro de
        // la noche, con naranja al amanecer y al atardecer. Se aplica al color
        // de limpieza, que es el fondo sobre el que se dibuja todo.
        //
        // Es el horizonte de la misma atmosfera que pinta la boveda y la
        // niebla (la del frame anterior: el cielo de este aun no se dibujo).
        // Antes salia de otra paleta, y donde asomaba el fondo --bajo el
        // ultimo anillo de la boveda-- se veia una franja de otro azul.
        // Fuera de la partida (menus, carga) no sopla nada.
        if (g_gameState->screenState != SCREEN_IN_GAME) {
            g_audioMixer.setViento(0.0f);
            g_audioMixer.setLluvia(0.0f, 0.0f, 1.0f);
            g_audioMixer.setAmbiente(0.0f, 0.0f, 0.0f);
        }
        if (g_gameState->screenState == SCREEN_IN_GAME) {
            const float* h = g_atmosfera.cielo.horizonte;
            glClearColor(h[0], h[1], h[2], 1.0f);
        }

        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        int width, height;
        glfwGetFramebufferSize(window, &width, &height);
        glViewport(0, 0, width, height);

        // Renderizar según el estado actual
        if (g_gameState->screenState == SCREEN_MAIN_MENU) {
            // Asegurar que el cursor esté visible
            if (g_gameState->cursorLocked) {
                g_gameState->cursorLocked = false;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            renderMainMenu(g_gameState, width, height, window);
            { static int cuadrosDeMenu = 0;
              if (cuadrosDeMenu < 3) marcaDeArranque(cuadrosDeMenu == 0 ? "primer cuadro del menu" : "otro cuadro del menu");
              ++cuadrosDeMenu; }
            // Para ver el menu sin tocar la ventana: VOXELWORLD_FOTO_MENU=ruta.png
            // guarda el frame a los 3 s y cierra (como VOXELWORLD_BENCH_FOTO).
            if (getenv("VOXELWORLD_FOTO_MUNDOS") && glfwGetTime() > 2.0) {
                scanSavedWorlds(g_gameState);
                initWorldSelectButtons(g_gameState, width, height);
                if (!g_gameState->savedWorlds.empty()) g_gameState->selectedWorldIndex = 0;
                g_gameState->screenState = SCREEN_WORLD_SELECT;
            }
            static const char* fotoMenu = getenv("VOXELWORLD_FOTO_MENU");
            static const char* fotoSeg = getenv("VOXELWORLD_FOTO_MENU_SEG");
            if (fotoMenu && glfwGetTime() > (fotoSeg ? atof(fotoSeg) : 3.0)) {
                glFinish();
                std::cout << "[MENU] foto " << (escribirFrameEnPNG(window, fotoMenu) ? "guardada" : "FALLIDA") << std::endl;
                fotoMenu = nullptr;
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        else if (g_gameState->screenState == SCREEN_WORLD_SELECT) {
            // Asegurar que el cursor esté visible
            if (g_gameState->cursorLocked) {
                g_gameState->cursorLocked = false;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            renderWorldSelect(g_gameState, width, height, window);
            // Para ver el selector sin tocar la ventana: VOXELWORLD_FOTO_MUNDOS=ruta.png
            static const char* fotoMundos = getenv("VOXELWORLD_FOTO_MUNDOS");
            static double fotoMundosDesde = glfwGetTime();
            if (fotoMundos && glfwGetTime() - fotoMundosDesde > 1.0) {
                glFinish();
                std::cout << "[MUNDOS] foto " << (escribirFrameEnPNG(window, fotoMundos) ? "guardada" : "FALLIDA") << std::endl;
                fotoMundos = nullptr;
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
        }
        else if (g_gameState->screenState == SCREEN_WORLD_CREATE) {  // ⭐⭐⭐ NUEVO
            // Asegurar que el cursor esté visible
            if (g_gameState->cursorLocked) {
                g_gameState->cursorLocked = false;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }
            renderWorldCreateScreen(g_gameState, width, height, window);
        }
        else if (g_gameState->screenState == SCREEN_LOADING) {
            // Pantalla de carga: cursor visible pero no interactivo
            if (g_gameState->cursorLocked) {
                g_gameState->cursorLocked = false;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
            }

            // ⭐ Avanzar la animación de carga antes de dibujarla: si no, se
            // quedaría siempre en el mismo cuadro.
            if (g_textureManager) g_textureManager->updateCargaAnimation(deltaTime);

            // Renderizar pantalla de carga con animación
            renderLoadingScreen(g_gameState, width, height, currentTime);

            // Calcular tiempo transcurrido
            float elapsed = currentTime - g_gameState->loadingStartTime;

            // ⭐ El cesped 3D, antes de que se malle nada de este mundo (ver
            // World::prepararCespedDenso). Ya preparado, no cuesta nada.
            if (g_cargaDeArranque.hecha) g_gameState->world.prepararCespedDenso();

            // ⭐ LO QUE PREPARABA EL PRIMER CUADRO, MIENTRAS SE ESPERAN LOS CHUNKS
            // (2026-12-20). PEDIDO: "mejora el rendimiento,tiempo de carga" y
            // los tirones al arrancar.
            // MEDIDO (sondas por tramo, banco, UHD 620): el primer cuadro dentro
            // del mundo tardaba 430-930 ms; de eso, preparar el cuerpo (cache
            // de texturas, shader, modelo) 63-145 ms, los cuadros del agua
            // 156-388 ms (ahora en otro hilo, aqui solo se recogen) y el musgo
            // (programa y parche). Aqui la pantalla de carga solo espera a los
            // hilos que generan los chunks: se hace una cosa por cuadro, en
            // ese rato, y el primer cuadro del mundo ya no las hace. Lo que se
            // dibuja despues es lo mismo (las mismas funciones, antes).
            if (g_cargaDeArranque.hecha) {
                static int precalentado = 0;
                if (precalentado == 0) prepararCuerpoGPU();
                else if (precalentado == 1) g_gameState->world.prepararMusgoGPU();
                else if (precalentado == 2 && g_textureManager) g_textureManager->animarAguaEnArray(g_relojMundo);
                if (precalentado < 3) ++precalentado;
            }

            // ⭐⭐⭐ GENERACIÓN OPTIMIZADA DE CHUNKS INICIALES
            // Generar chunks de forma GRADUAL para evitar freeze
            if (!g_gameState->spawnFound && elapsed >= 0.5f) {
                // Frame limiter: solo 1-2 chunks por frame durante carga
                static int chunksGeneratedInLoading = 0;
                static float lastChunkGenTime = 0.0f;

                // ⭐ PRIMERO, EL SITIO. Antes de cargar un solo chunk se elige
                // donde va a aparecer el jugador (tierra firme, segun el
                // generador) y se le lleva alli: asi los chunks que se cargan
                // durante la espera son los de ESE sitio, no los del origen.
                static float sitioElegidoEnCarga = -1.0f;
                static Vec3 sitioDeAparicion(0.5f, 100.0f, 0.5f);
                if (sitioElegidoEnCarga != g_gameState->loadingStartTime) {
                    sitioElegidoEnCarga = g_gameState->loadingStartTime;
                    sitioDeAparicion = elegirSitioDeAparicion(g_gameState->world);
                    // (Banco de pruebas: con VOXELWORLD_BENCH_POS se respeta
                    // esa posicion, para poder fotografiar un sitio concreto
                    // de un mundo recien hecho.)
                    const bool benchConPos = getenv("VOXELWORLD_BENCH") && getenv("VOXELWORLD_BENCH_POS");
                    if (benchConPos) sitioDeAparicion = g_gameState->player.position;
                    g_gameState->player.position = sitioDeAparicion;
                    g_gameState->player.previousPosition = sitioDeAparicion;
                    g_gameState->player.velocity = Vec3(0.0f, 0.0f, 0.0f);
                    syncControllerFromPlayer();
                    chunksGeneratedInLoading = 0;
                }

                // Generar chunks gradualmente (no todo de golpe)
                if (currentTime - lastChunkGenTime > 0.016f) {  // ~60 FPS
                    Vec3 previousPos = g_gameState->player.position;
                    g_gameState->world.updateChunks(g_gameState->player.position, previousPos);
                    lastChunkGenTime = currentTime;
                    chunksGeneratedInLoading++;
                }

                // Después de generar suficientes chunks (20+), buscar spawn
                if (chunksGeneratedInLoading >= 20 && elapsed >= 2.0f) {
                    std::cout << "Buscando spawn seguro (chunks: " << chunksGeneratedInLoading << ")..." << std::endl;
                    const bool benchConPos = getenv("VOXELWORLD_BENCH") && getenv("VOXELWORLD_BENCH_POS");
                    Vec3 safeSpawn = benchConPos ? sitioDeAparicion
                                                 : findSafeSpawn(g_gameState->world, sitioDeAparicion);
                    g_gameState->targetSpawnPosition = safeSpawn;
                    g_gameState->spawnFound = true;
                    g_gameState->player.position = safeSpawn;
                    if (!benchConPos) {
                        g_gameState->player.yaw = 0;
                        g_gameState->player.pitch = 0;
                    }
                    syncControllerFromPlayer();
                    std::cout << "✅ Spawn encontrado en Y=" << safeSpawn.y << std::endl;
                    chunksGeneratedInLoading = 0;  // Reset para próxima carga
                }
            }

            // ⭐ LA PANTALLA DE CARGA TERMINA CUANDO EL MUNDO ESTA LISTO, NO A
            // LOS 10 SEGUNDOS. PEDIDO: "que mejore ... el tiempo de carga".
            //
            // Antes se salia SOLO por reloj (loadingDuration = 10 s). Y con un
            // mundo guardado (spawnFound ya es true al cargar) en esos 10 s no
            // se cargaba NADA: updateChunks solo corria en la rama de arriba,
            // la del mundo nuevo. O sea, diez segundos mirando el reloj de
            // arena para entrar despues a un mundo vacio que empezaba a
            // cargarse en ese momento.
            //
            // Ahora, con el sitio ya decidido, se cargan los chunks durante la
            // pantalla y se entra en cuanto el jugador tiene debajo y alrededor
            // (radio 2: 13 chunks) chunks con geometria. Los 10 s quedan como
            // tope. VW_CARGA_FIJA=1 deja el comportamiento de antes (para
            // comparar en el mismo .exe).
            // MEDIDO (banco, mediana de 3, mismo .exe con y sin VW_CARGA_FIJA): la
            // pantalla de carga dura ~10,0 s -> ~3,4 s; fin de la carga contado
            // desde que arranca el proceso, 11,1 s -> 4,0 s.
            static const bool cargaFija = getenv("VW_CARGA_FIJA") != nullptr;
            bool mundoListo = false;
            if (!cargaFija && g_gameState->spawnFound) {
                g_gameState->world.updateChunks(g_gameState->player.position,
                                                g_gameState->player.position, deltaTime);
                mundoListo = elapsed >= 0.25f &&
                             g_gameState->world.alrededorListo(g_gameState->player.position, 2);
            }

            // Después de la duración de carga, cambiar al juego
            if (elapsed >= g_gameState->loadingDuration || mundoListo) {
                marcaDeArranque(mundoListo ? "mundo: chunks de alrededor listos, fin de la pantalla de carga"
                                           : "mundo: fin de la pantalla de carga (tope de 10 s)");
                g_marcarPrimerCuadroDelMundo = 2;   // este cuadro aun pinta la pantalla de carga
                std::cout << "Carga completada! Iniciando juego..." << std::endl;

                // ⭐⭐⭐ NUEVO: En modo creativo, llenar inventario con todos los bloques
                // Cargar gameMode del level.dat
                std::filesystem::path levelPath = std::filesystem::path("saves") / g_gameState->currentWorldName / "level.dat";
                int gameMode = 0;  // Default: Survival
                if (std::filesystem::exists(levelPath)) {
                    std::ifstream file(levelPath);
                    std::string line;
                    while (std::getline(file, line)) {
                        if (line.find("GameMode=") == 0) {
                            try {
                                gameMode = std::stoi(line.substr(9));
                            } catch (const std::exception&) {
                                std::cerr << "level.dat: GameMode ilegible, se usa Survival: "
                                          << line << std::endl;
                            }
                            break;
                        }
                    }
                    file.close();
                }

                // ⭐ Persistir el modo para el resto de la partida (lo consulta
                // la tecla V para permitir o bloquear el vuelo).
                g_gameState->currentGameMode = gameMode;
                // Y la copia global, que es la que puede leer la fisica del
                // jugador (definida mucho mas arriba que GameState).
                g_modoJuegoActual = gameMode;

                // (Banco de fotos: VOXELWORLD_BENCH_CATALOGO fuerza el creativo.)
                if (getenv("VOXELWORLD_BENCH_CATALOGO")) {
                    gameMode = 1;
                    g_gameState->currentGameMode = 1;
                    g_modoJuegoActual = 1;
                }
                if (gameMode == 1) {  // 1 = Creative
                    std::cout << "🎨 Modo CREATIVO: Llenando inventario con todos los bloques..." << std::endl;

                    // ⭐ CRÍTICO: Asegurar que TextureManager está inicializado
                    if (g_textureManager == nullptr) {
                        std::cout << "⚠️ TextureManager NULL! Inicializando..." << std::endl;
                        g_textureManager = new TextureManager();
    // El array de texturas ANTES de cargar nada: asi cada textura que se
    // cargue se copia a su capa sobre la marcha (ver registrarCapa).
    g_textureManager->crearArrayTexturas();
                        g_textureManager->loadAllBlockTextures();
                        g_textureManager->precargarTodasLasCaras();
                        prewarmItemTextures();
                    }

                    // ELIMINADA la "recarga de texturas para modo creativo".
                    // Era innecesaria (loadTexture ya cachea) y además
                    // filtraba 10 texturas GL en cada invocación, porque
                    // loadDestroyStageTextures() vaciaba su vector sin
                    // liberar los handles anteriores.
                    // El ItemTextureManager ya tiene todo resuelto desde el
                    // arranque, así que abrir el inventario creativo no
                    // necesita tocar el disco.

                    // ⭐ EL INVENTARIO YA NO ES EL CATALOGO (CatalogoCreativo.h).
                    // Antes se vaciaba y se llenaba con todo, en fila por ID:
                    // mas de 30.000 casillas. Ahora el jugador conserva SUS 45
                    // (lo que tenia puesto en la barra y debajo) y el catalogo
                    // va en un panel aparte, por secciones.
                    //
                    // Un mundo guardado con el creativo de antes trae aquel
                    // inventario gigante: se reconoce porque tiene pilas
                    // infinitas mas alla de la casilla 45. De ese se conserva
                    // la barra (lo que el jugador eligio) y el resto se tira.
                    {
                        Inventory& inv = g_gameState->inventory;
                        bool viejo = false;
                        for (int k = Inventory::SLOTS; k < inv.total() && !viejo; ++k)
                            viejo = isInfiniteStack(inv.slots[(size_t)k].count);
                        if (viejo) {
                            const std::vector<InventorySlot> barra(inv.slots.begin(), inv.slots.begin() + Inventory::COLUMNAS);
                            const int elegido = inv.selectedSlot;
                            inv.clear();
                            for (int k = 0; k < Inventory::COLUMNAS; ++k) inv.slots[(size_t)k] = barra[(size_t)k];
                            inv.selectedSlot = (elegido >= 0 && elegido < Inventory::COLUMNAS) ? elegido : 0;
                        }
                    }
                    g_catalogo.datos.limpiar();
                    g_catalogo.indexado = false;
                    g_catalogo.e = Catalogo::Estado();

                    // ========================================================
                    // INVENTARIO CREATIVO: ORDENADO POR ID Y CON STACKS
                    // INFINITOS
                    // ========================================================
                    // Se recorre el enum BlockType EN ORDEN NUMÉRICO en lugar
                    // de mantener una lista escrita a mano. Ventajas:
                    //   - El orden es exactamente el del ID (1, 2, 3, ...),
                    //     que es lo pedido.
                    //   - Al añadir un bloque nuevo al enum aparece solo en el
                    //     inventario creativo; con la lista manual había que
                    //     acordarse de añadirlo (de hecho faltaban varios:
                    //     carbón, zinc y cobre nunca estuvieron).
                    //
                    // Los slots se marcan con INFINITE_COUNT, un valor
                    // centinela que el consumo reconoce para no decrementar
                    // nunca (ver Inventory::consumeSelected).
                    // ⭐ CABEN TODOS, CADA UNO EN SU CASILLA
                    //
                    // Antes el recorrido cortaba en Inventory::SLOTS (45) y
                    // los 113 bloques colocables no cabian: 68 se quedaban
                    // fuera y nunca aparecian en creativo.
                    //
                    // Ahora el inventario CRECE hasta donde haga falta. No es
                    // gratis pero es barato: cada casilla son 12 bytes, asi
                    // que las ~114 del creativo suman poco mas de 1 KB. Lo
                    // que si esta prohibido es reservar de golpe un rango
                    // enorme, y por eso se usa at(), que crece de una en una
                    // y tiene tope de salto (ver Inventory::at).
                    //
                    // Cada bloque va en SU casilla y con su propio contador
                    // infinito: no se agrupan ni se comparten, que es
                    // justo lo que se pide de un menu creativo.
                    int creativeCount = 0;

                    // Cada uno va a SU seccion del catalogo (Catalogo::seccionDe).
                    auto ponerEnCreativo = [&](BlockType bt) {
                        // ⭐ Las hojas ya no son bloques (FollajeArbol.h): en el
                        // creativo esta su item, la Hoja (mas abajo). Con
                        // VOXELWORLD_HOJAS_BLOQUE=1 vuelven los bloques de hoja.
                        if (Follaje::fueraDelCreativoPorFollaje(bt)) return;
                        g_catalogo.datos.poner(bt);
                        ++creativeCount;
                    };

                    // Solo BLOQUES COLOCABLES: el recorrido llega hasta
                    // BLOCK_LAST_PLACEABLE, asi que los bloques retirados o
                    // sin implementar que viven despues en el enum no entran.
                    for (int id = 1; id <= BLOCK_LAST_PLACEABLE; ++id) {
                        const BlockType bt = (BlockType)id;

                        // Los NIVELES PARCIALES no salen en el menu: son 112
                        // variantes que llenarian el inventario de ruido. El
                        // nivel no se elige aqui, se consigue colocando --
                        // cada bloque entra como capa de 3 px y sube al
                        // seguir poniendo del mismo material.
                        if (esNivelParcial(bt)) continue;

                        // ====================================================
                        // ⭐ LOS QUE SE VEIAN COMO UN SEGUNDO BLOQUE DE PIEDRA
                        // ====================================================
                        // El menu tenia 47 casillas con el mismo cubo de
                        // piedra. Ninguna era piedra: son bloques sin textura
                        // propia que caen en el `default:` de getBlockTexture,
                        // y ese default devuelve "Piedra.png".
                        //
                        // Son de dos clases, y las dos son bloques MUERTOS que
                        // no deberian poder colocarse:
                        //
                        //   42  las lonchas de madera y tablon. La madera
                        //       salio de tablaNiveles() a proposito (un tronco
                        //       es un tronco entero, no una loncha de 3 px),
                        //       pero sus IDs siguen en el enum porque
                        //       quitarlos correria todo lo de detras. Al salir
                        //       de la tabla, `esNivelParcial` dejo de
                        //       reconocerlos -- y el filtro de arriba es
                        //       justamente `esNivelParcial`, asi que se
                        //       colaron.
                        //
                        //    5  los huecos que dejaron los minerales de veta
                        //       al retirarse. Siguen en el enum por el mismo
                        //       motivo (no correr los IDs guardados) y no son
                        //       bloques: no se generan ni tienen textura.
                        //
                        // ⚠️ Se filtran por lo que SON, no por su textura.
                        // Comparar contra Piedra.png tambien sacaria del menu
                        // al guijarro de piedra, que comparte esa imagen a
                        // proposito, y a la piedra misma.
                        if (esNivelDeMaderaHuerfano(bt)) continue;
                        if (esHuecoDeMineralRetirado(bt)) continue;
                        // Bloques que siguen existiendo para los mundos ya
                        // guardados pero ya no se pueden obtener: hoy, el
                        // tronco del nopal.
                        if (esBloqueRetirado(bt)) continue;
                        // Base de ixtle, piezas de maguey y pinos por dentro:
                        // fuera del menu a peticion (ver fueraDelCreativo).
                        if (fueraDelCreativo(bt)) continue;

                        ponerEnCreativo(bt);
                    }

                    // ⭐ Lo que vive FUERA del rango contiguo: el horno y las
                    // herramientas. Se anaden a mano porque el bucle de
                    // arriba no llega hasta ellos (estan al final del enum
                    // para no correr los IDs ya guardados).
                    //
                    // Del horno solo el apagado: el encendido no es un objeto
                    // que el jugador lleve, es un estado del horno.
                    ponerEnCreativo(BLOCK_HORNO);
                    ponerEnCreativo(BLOCK_MESA_REFINERIA);
                    // PEDIDO (2026-12-15): "añade en el inventario del creativo el ixtle y palo".
                    // Los dos viven despues de BLOCK_LAST_PLACEABLE (129 y 138), asi que el
                    // bucle de arriba nunca llegaba a ellos. (La HOJA de ixtle, 57, ya salia.)
                    ponerEnCreativo(BLOCK_STICK);
                    ponerEnCreativo(BLOCK_HILO_IXTLE);
                    ponerEnCreativo(BLOCK_HACHA_PIEDRA);
                    ponerEnCreativo(BLOCK_PICO_PIEDRA);
                    ponerEnCreativo(BLOCK_MARTILLO_PIEDRA);
                    ponerEnCreativo(BLOCK_PEDERNAL_AFILADO);
                    ponerEnCreativo(BLOCK_PEDAZO_OBSIDIANA);
                    ponerEnCreativo(BLOCK_OBSIDIANA_AFILADA);
                    ponerEnCreativo(BLOCK_HACHA_PEDERNAL);
                    ponerEnCreativo(BLOCK_PICO_PEDERNAL);
                    ponerEnCreativo(BLOCK_PALA_PIEDRA);
                    ponerEnCreativo(BLOCK_PALA_PEDERNAL);
                    ponerEnCreativo(BLOCK_LANZA_PIEDRA);
                    ponerEnCreativo(BLOCK_LANZA_PEDERNAL);
                    ponerEnCreativo(BLOCK_DAGA_OBSIDIANA);
                    ponerEnCreativo(BLOCK_PINA_PINO);
                    // PEDIDO (2026-12-20): "que sean totalmente el item de Hoja,
                    // que tambien debe estar en el inventario de creativo".
                    ponerEnCreativo(BLOCK_HOJA_ARBOL);
                    ponerEnCreativo(BLOCK_WOOD_MEZQUITE);
                    ponerEnCreativo(BLOCK_LEAVES_MEZQUITE);
                    ponerEnCreativo(BLOCK_PLANKS_MEZQUITE);
                    ponerEnCreativo(BLOCK_WOOD_DALBERGIA);
                    ponerEnCreativo(BLOCK_LEAVES_DALBERGIA);
                    ponerEnCreativo(BLOCK_PLANKS_DALBERGIA);
                    ponerEnCreativo(BLOCK_WOOD_CAMPECHE);
                    ponerEnCreativo(BLOCK_LEAVES_CAMPECHE);
                    ponerEnCreativo(BLOCK_PLANKS_CAMPECHE);
                    ponerEnCreativo(BLOCK_WOOD_PARKINSONIA);
                    ponerEnCreativo(BLOCK_LEAVES_PARKINSONIA);
                    ponerEnCreativo(BLOCK_PLANKS_PARKINSONIA);
                    ponerEnCreativo(BLOCK_WOOD_GUAYACAN);
                    ponerEnCreativo(BLOCK_LEAVES_GUAYACAN);
                    ponerEnCreativo(BLOCK_PLANKS_GUAYACAN);
                    ponerEnCreativo(BLOCK_BASALTO);
                    ponerEnCreativo(BLOCK_HACHA_COBRE);
                    ponerEnCreativo(BLOCK_PICO_COBRE);
                    ponerEnCreativo(BLOCK_PICO_HIERRO);
                    ponerEnCreativo(BLOCK_SMITHSONITA);
                    ponerEnCreativo(BLOCK_MINERAL_HIERRO);
                    ponerEnCreativo(BLOCK_MINERAL_ESCANDIO);
                    ponerEnCreativo(BLOCK_MINERAL_TITANIO);
                    ponerEnCreativo(BLOCK_MINERAL_VANADIO);
                    ponerEnCreativo(BLOCK_MINERAL_CROMO);
                    ponerEnCreativo(BLOCK_MINERAL_MANGANESO);
                    ponerEnCreativo(BLOCK_MINERAL_COBALTO);
                    ponerEnCreativo(BLOCK_MINERAL_NIQUEL);
                    ponerEnCreativo(BLOCK_MARTILLO_COBRE);
                    ponerEnCreativo(BLOCK_ACERO_HEMATITA_MAGNETITA);
                    ponerEnCreativo(BLOCK_ACERO_LIMONITA_HEMATITA);
                    ponerEnCreativo(BLOCK_ACERO_LIMONITA_MAGNETITA);
                    ponerEnCreativo(BLOCK_ACERO_MAGNETITA_PIRITA);
                    ponerEnCreativo(BLOCK_ACERO_PIRITA_LIMONITA);
                    ponerEnCreativo(BLOCK_PEDAZO_ARCILLA);
                    ponerEnCreativo(BLOCK_PIRITA);
                    ponerEnCreativo(BLOCK_PEDAZO_MAGNETITA);
                    ponerEnCreativo(BLOCK_LINGOTE_COBRE);
                    ponerEnCreativo(BLOCK_LINGOTE_ZINC);
                    ponerEnCreativo(BLOCK_LINGOTE_LATON);
                    ponerEnCreativo(BLOCK_LINGOTE_HIERRO);
                    ponerEnCreativo(BLOCK_LINGOTE_ACERO);
                    ponerEnCreativo(BLOCK_CAL);
                    ponerEnCreativo(BLOCK_CENIZA);
                    ponerEnCreativo(BLOCK_MORTERO);
                    ponerEnCreativo(BLOCK_LADRILLO_BARRO);
                    ponerEnCreativo(BLOCK_MARTILLO_PEDERNAL);
                    ponerEnCreativo(BLOCK_NOPAL_SECO);
                    ponerEnCreativo(BLOCK_ESPINAS_NOPAL);
                    ponerEnCreativo(BLOCK_TAZON_PINO);
                    ponerEnCreativo(BLOCK_TAZON_ENCINO);
                    ponerEnCreativo(BLOCK_TAZON_OYAMEL);
                    ponerEnCreativo(BLOCK_TAZON_PINO_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_ENCINO_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_OYAMEL_AGUA);
                    ponerEnCreativo(BLOCK_PEDAZO_GOETHITA);
                    ponerEnCreativo(BLOCK_PEDAZO_HEMATITE);
                    ponerEnCreativo(BLOCK_PEDAZO_LIMONITA);
                    ponerEnCreativo(BLOCK_PEDAZO_NIEVE);
                    // La pirita estaba aqui: era el unico mineral de veta que
                    // llego al inventario creativo. Retirada con el resto.

                    // ================================================================
                    // ⭐ LO QUE SE HABIA QUEDADO FUERA
                    // ================================================================
                    // Esta lista es MANUAL, asi que cada bloque nuevo hay que
                    // anadirlo aqui a mano -- y es justo lo que se olvida. Desde
                    // el ID 165 no se anadio ninguno, asi que todo esto existia
                    // en el juego pero no habia forma de cogerlo en creativo.
                    //
                    // Lo cubre ahora un test (test_creativo_completo.cpp) que lee
                    // esta misma lista y avisa si falta algo: el olvido pasa a ser
                    // un test rojo en vez de un bloque inalcanzable.

                    // --- Barro y tazones con aguamiel ---
                    ponerEnCreativo(BLOCK_PEDAZO_BARRO);
                    ponerEnCreativo(BLOCK_TAZON_PINO_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_ENCINO_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_OYAMEL_AGUAMIEL);
                    // --- El tazon de cada una de las otras maderas ---
                    ponerEnCreativo(BLOCK_TAZON_OCOTE);
                    ponerEnCreativo(BLOCK_TAZON_PATULA);
                    ponerEnCreativo(BLOCK_TAZON_PINONERO);
                    ponerEnCreativo(BLOCK_TAZON_ALTURAS);
                    ponerEnCreativo(BLOCK_TAZON_PSEUDOSTROBUS);
                    ponerEnCreativo(BLOCK_TAZON_OCOTE_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_PATULA_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_PINONERO_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_ALTURAS_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_PSEUDOSTROBUS_AGUA);
                    ponerEnCreativo(BLOCK_TAZON_OCOTE_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_PATULA_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_PINONERO_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_ALTURAS_AGUAMIEL);
                    ponerEnCreativo(BLOCK_TAZON_PSEUDOSTROBUS_AGUAMIEL);

                    // --- La penca cortada del tequilana ---
                    ponerEnCreativo(BLOCK_PENCA_AGAVE_AZUL);

                    // --- La penca de cada maguey ---
                    ponerEnCreativo(BLOCK_MAGUEY_ESPADIN_PENCA);
                    ponerEnCreativo(BLOCK_AGAVE_ALBOMARGINATA_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_SALMIANA_PENCA);
                    ponerEnCreativo(BLOCK_AGAVE_POTATORUM_PENCA);
                    ponerEnCreativo(BLOCK_AGAVE_KARWINSKII_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_MADRECUIXE_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_CUISHE_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_CIRIAL_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_SISAL_PENCA);
                    ponerEnCreativo(BLOCK_AGAVE_FOURCROYDES_PENCA);
                    ponerEnCreativo(BLOCK_AGAVE_AMERICANA_PENCA);
                    ponerEnCreativo(BLOCK_MAGUEY_TOBAZICHE_PENCA);

                    // --- Las flores (se plantan: nace un brote y crece) ---
                    ponerEnCreativo(BLOCK_FLOR_CEMPASUCHIL);
                    ponerEnCreativo(BLOCK_FLOR_NOCHEBUENA);
                    ponerEnCreativo(BLOCK_FLOR_COSMOS);
                    ponerEnCreativo(BLOCK_FLOR_DALIA);
                    ponerEnCreativo(BLOCK_AGAVE_ABISAII_PENCA);

                    // --- El ocote blanco (Pinus montezumae) ---
                    ponerEnCreativo(BLOCK_WOOD_OCOTE);
                    ponerEnCreativo(BLOCK_LEAVES_OCOTE);
                    ponerEnCreativo(BLOCK_PLANKS_OCOTE);
                    ponerEnCreativo(BLOCK_RAMA_OCOTE);

                    // --- El ocote chino (Pinus leiophylla) ---
                    ponerEnCreativo(BLOCK_WOOD_OCOTE_CHINO);
                    ponerEnCreativo(BLOCK_LEAVES_OCOTE_CHINO);

                    // --- Los cuatro pinos mexicanos nuevos ---
                    //
                    // Las cuatro piezas de cada uno: corteza, corte con los
                    // anillos, acicula y tablones. Van aqui a mano porque
                    // estan al final del enum, fuera del rango contiguo que
                    // recorre el bucle de arriba.
                    ponerEnCreativo(BLOCK_WOOD_PATULA);
                    ponerEnCreativo(BLOCK_LEAVES_PATULA);
                    ponerEnCreativo(BLOCK_PLANKS_PATULA);

                    ponerEnCreativo(BLOCK_WOOD_PINONERO);
                    ponerEnCreativo(BLOCK_LEAVES_PINONERO);
                    ponerEnCreativo(BLOCK_PLANKS_PINONERO);

                    ponerEnCreativo(BLOCK_WOOD_ALTURAS);
                    ponerEnCreativo(BLOCK_LEAVES_ALTURAS);
                    ponerEnCreativo(BLOCK_PLANKS_ALTURAS);

                    ponerEnCreativo(BLOCK_WOOD_PSEUDOSTROBUS);
                    ponerEnCreativo(BLOCK_LEAVES_PSEUDOSTROBUS);
                    ponerEnCreativo(BLOCK_PLANKS_PSEUDOSTROBUS);

                    // ⚠️ NO ENTRAN, Y ES DELIBERADO:
                    //
                    //   Las hojas CON RAMA dentro (…_RAMA) son celdas
                    //   compartidas que produce el generador, no objetos: en la
                    //   mano se verian iguales que las hojas normales.
                    //
                    //   La tierra/arena/pasto MOJADOS son un ESTADO del bloque
                    //   (se moja al tocar agua), no un material aparte.
                    //
                    //   Las piezas del agave (PENCA, PUNTA, PINA, QUIOTE, FLOR)
                    //   son etiquetas de textura para el mesher, no bloques que
                    //   el jugador coloque.
                    // ⭐ EL MAGUEY NO SALE EN EL CREATIVO
                    //
                    // Estuvieron aqui sus cinco etapas mas un ejemplar listo
                    // para ordeñar. Se retiraron: en el menu se veian como
                    // seis cubos verdes IDENTICOS, porque el icono del
                    // inventario usa la textura plana de la planta y no su
                    // modelo 3D -- asi que no habia forma de distinguir un
                    // brote de un productor, y solo ocupaban sitio.
                    //
                    // El bloque sigue existiendo y funcionando: los magueyes
                    // de los mundos ya explorados estan intactos, se pueden
                    // capar y ordeñar igual. Lo unico que se quita es su
                    // entrada en el menu.

                    // ================================================================
                    // ⭐ HUEVOS DE SPAWN
                    // ================================================================
                    // No son bloques: sueltan un animal vivo. Solo existen en
                    // creativo -- no se craftean, no caen de nada, y este bucle
                    // es la unica via por la que entran al inventario.
                    //
                    // Su icono NO es una textura plana: es el modelo 3D del
                    // animal (ver drawItemIcon). Justo lo que le faltaba al
                    // maguey de aqui arriba para no verse como un cubo verde
                    // mas.
                    ponerEnCreativo(BLOCK_HUEVO_PECARI);
                    // Y el cadaver, para poder tirarlo y probar el ragdoll
                    // sin tener que cazar un pecari antes.
                    ponerEnCreativo(BLOCK_CADAVER_PECARI);
                    // El pecari de labios blancos (2026-12-17): su huevo y su cadaver,
                    // junto a los del de collar (seccion VARIOS).
                    ponerEnCreativo(BLOCK_HUEVO_PECARI_LABIOS);
                    ponerEnCreativo(BLOCK_CADAVER_PECARI_LABIOS);
                    // Los huevos de los colibries (2026-12-17): uno por especie de la
                    // tabla; el icono es el macho de cada una.
                    ponerEnCreativo(BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI);
                    ponerEnCreativo(BLOCK_HUEVO_COLIBRI_PICO_ANCHO);
                    ponerEnCreativo(BLOCK_HUEVO_COLIBRI_BERILO);
                    // Y sus cadaveres (2026-12-17).
                    ponerEnCreativo(BLOCK_CADAVER_COLIBRI_GARGANTA_RUBI);
                    ponerEnCreativo(BLOCK_CADAVER_COLIBRI_PICO_ANCHO);
                    ponerEnCreativo(BLOCK_CADAVER_COLIBRI_BERILO);

                    // ⭐ LOS 5000 DE LA QUIMICA, al final: elementos,
                    // compuestos y aleaciones, en el orden de su rango.
                    // Van en la seccion de METALES, en mini secciones por
                    // elemento, del hidrogeno al mas pesado, y con una muestra
                    // de las sustancias calculadas al final (CatalogoCreativo.h).
                    g_catalogo.datos.ponerQuimica();

                    std::cout << "Inventario creativo: " << creativeCount
                              << " objetos de siempre y " << g_catalogo.datos.total()
                              << " entradas en el catalogo, en " << g_catalogo.datos.minis.size()
                              << " mini secciones de metales" << std::endl;

                    // ⭐ NO abrir inventario automáticamente
                    g_gameState->inventoryOpen = false;
                }
                else {
                    // ========================================================
                    // ⭐ SUPERVIVENCIA: EL INVENTARIO EMPIEZA VACIO
                    // ========================================================
                    // En supervivencia TODO lo que hay en el inventario tiene
                    // que haberlo conseguido el jugador: picando, crafteando
                    // o recogiendolo del suelo. Nada se regala.
                    //
                    // Sin esta limpieza se colaban los items del CREATIVO.
                    // `GameState` sobrevive a salir al menu y entrar a otro
                    // mundo, asi que el inventario de ~115 casillas que deja
                    // una partida creativa seguia en memoria al entrar aqui.
                    //
                    // ⭐ PEDIDO: "estas filas de casillas no guardan informacion".
                    //
                    // AQUI SE PERDIAN. Este bloque recortaba el inventario a
                    // las 45 casillas de la parrilla cada vez que se entraba
                    // a un mundo de supervivencia, dando por hecho que "en
                    // supervivencia el inventario nunca crece". Pero SI crece:
                    // al llenarse abre filas nuevas (ver Inventory::at). Esas
                    // filas se guardaban bien en player.dat, se leian bien...
                    // y al acabar la pantalla de carga se tiraban aqui.
                    //
                    // El recorte ya no hace falta para lo que nacio (que no se
                    // cuelen los items del creativo): los tres caminos de
                    // entrada dejan el inventario exacto por su cuenta --
                    // createNewWorld() y loadWorldData() sin player.dat lo
                    // vacian, y loadWorldData() con player.dat lo deja del
                    // tamano justo que dice el archivo.
                    Inventory& inv = g_gameState->inventory;
                    if (inv.selectedSlot >= inv.total() || inv.selectedSlot < 0)
                        inv.selectedSlot = 0;
                }

                // ============================================================
                // ⭐ ESTADO LIMPIO AL ENTRAR A UN MUNDO
                // ============================================================
                // BUG QUE ESTO CORRIGE: sales de un mundo creativo VOLANDO,
                // creas uno nuevo en supervivencia, y el jugador sigue volando.
                //
                // `GameState` es un objeto de la APLICACION, no de la partida:
                // sobrevive a salir al menu y entrar a otro mundo. Todo lo que
                // se quede escrito ahi se hereda. Y el vuelo es el caso mas
                // visible, pero no el unico: la velocidad, el estado de nado,
                // la escalera o el temporizador del doble toque de W venian
                // igual del mundo anterior.
                //
                // Se limpia TODO lo que es estado de partida, no de aplicacion.
                // Lo que de verdad pertenece al mundo --posicion, inventario--
                // ya lo carga loadWorldData; esto es lo transitorio que nadie
                // reseteaba.
                {
                    soltarCamposDeTexto(g_gameState);
                    // retirarHoces: la hoz ya no existe (ver RECETAS SIN HOZ).
                    for (int i = 0; i < Inventory::SLOTS; ++i) {
                        InventorySlot& hueco = g_gameState->inventory.at(i);
                        if (hueco.blockType == BLOCK_HOE) hueco.vaciar();
                    }
                    Player& pj = g_gameState->player;

                    // ⭐ EL REGISTRO DE CAPAS APILADAS ES DE ESTE MUNDO.
                    //
                    // Son COORDENADAS, y las del mundo anterior señalan sitios
                    // distintos aqui. Sin limpiarlo, una loma natural que
                    // cayera en las mismas coordenadas donde el jugador apilo
                    // algo en otra partida soltaria varios items.
                    //
                    // Es el mismo fallo que el inventario heredado: GameState
                    // es de la APLICACION, no de la partida.
                    g_nivelesDelJugador.clear();

                    // El vuelo NUNCA se hereda. Y si el mundo es de
                    // supervivencia, ademas no puede activarse (ver la tecla V).
                    pj.isFlying = false;

                    // El movimiento arrastrado del mundo anterior producia un
                    // "empujon" al aparecer en el nuevo.
                    pj.velocity = Vec3(0, 0, 0);
                    pj.isUnderwater = false;
                    pj.isInWater = false;
                    pj.onGround = false;

                    // Y el controlador de fisica, que lleva su propia copia:
                    // si no se sincroniza, vuelve a poner el vuelo en el
                    // siguiente frame (ver syncControllerFromPlayer).
                    if (g_playerController) {
                        g_playerController->setFlying(false);
                        g_playerController->getState().velocity =
                            PlayerSys::MoveVec3(0, 0, 0);
                    }
                }

                g_gameState->screenState = SCREEN_IN_GAME;
                g_gameState->isLoading = false;
                g_gameState->cursorLocked = true;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            }
        }
        else if (g_gameState->screenState == SCREEN_IN_GAME) {
            // ⭐⭐⭐ NUEVO: Tracking de tiempo de sesión para level.dat
            //
            // ⚠️ NO CUENTA EN PAUSA. El tiempo de sesion es "cuanto ha jugado
            // esta persona", y estar en el menu de pausa no es jugar. Sin esta
            // guarda, dejar el juego pausado una noche sumaba ocho horas al
            // contador -- y ese contador alimenta la barra de vida (un corazon
            // por hora jugada) y la maduracion de las tunas.
            if (!g_gameState->isPaused) {
                g_gameState->currentSessionTime += deltaTime;
            }
            // Asegurar que el cursor esté bloqueado cuando jugamos
            if (!g_gameState->cursorLocked && !g_gameState->isPaused && !g_gameState->inventoryOpen) {
                g_gameState->cursorLocked = true;
                glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
            }

            // Manejar proceso de guardado
            if (g_gameState->isSaving) {
                g_gameState->savingTimer -= deltaTime;

                if (g_gameState->savingTimer <= 0.0f) {
                    // Guardar el mundo
                    saveWorld(g_gameState);

                    // Finalizar guardado
                    g_gameState->isSaving = false;

                    // ⭐ CIERRE SOLICITADO CON LA X: ya está guardado, salir.
                    // Se limpia currentWorldName para que el handler de
                    // señales no vuelva a guardar (y recrear la carpeta) al
                    // recibir el SIGTERM del cierre.
                    if (g_gameState->quitAfterSave) {
                        g_gameState->quitAfterSave = false;
                        g_gameState->currentWorldName = "";
                        std::cout << "Mundo guardado. Cerrando el juego..." << std::endl;
                        glfwSetWindowShouldClose(window, GLFW_TRUE);
                        break;
                    }

                    if (g_gameState->returnToMenuAfterSave) {
                        // Volver al menú principal
                        g_gameState->screenState = SCREEN_MAIN_MENU;
                        g_gameState->isPaused = false;
                        g_gameState->cursorLocked = false;
                        g_gameState->returnToMenuAfterSave = false;

                        // ⭐ DESVINCULAR EL MUNDO al salir al menú.
                        // Si el nombre persistiera, borrar ese mundo desde el
                        // menú y cerrar después haría que el guardado de
                        // emergencia recreara su carpeta (mundo "resucitado").
                        // Ya está guardado justo arriba, así que no se pierde nada.
                        g_gameState->currentWorldName = "";

                        glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
                        std::cout << "Regresando al menú principal..." << std::endl;
                        continue; // Saltar al siguiente frame
                    }
                }
            }

            // ⭐⭐⭐ SISTEMA DE AUTO-GUARDADO PERIÓDICO ⭐⭐⭐
            if (!g_gameState->isPaused && !g_gameState->isSaving) {
                g_gameState->autoSaveTimer += deltaTime;

                // Auto-guardar cada 2 minutos (120 segundos)
                // MUNDO > AUTOGUARDADO: NUNCA deja el intervalo en 0 y no guarda solo.
                if (g_gameState->autoSaveInterval > 0.0f &&
                    g_gameState->autoSaveTimer >= g_gameState->autoSaveInterval) {
                    std::cout << "\n⏰ Auto-guardado activado..." << std::endl;

                    // ⭐ VIGILANCIA PERMANENTE DE CHUNKS ROTOS
                    //
                    // En cada guardado se apunta el estado de los chunks. Asi
                    // queda rastro en el log aunque no se pulse R: si algun
                    // dia sale un chunk invisible o sin textura, el log dice
                    // CUANDO empezo y en que estado estaba.
                    {
                        const auto c = g_gameState->world.censoChunks();
                        std::cout << "[VIGILANCIA] chunks=" << c.total
                                  << " sin_malla=" << c.sinMalla
                                  << " ATRAPADOS=" << c.atrapados
                                  << " esperando_vecinos=" << c.esperandoVecinos
                                  << " con_candado=" << c.conCandado
                                  << " reintentos_altos=" << c.reintentosAltos
                                  << std::endl;
                        if (c.atrapados > 0 || c.reintentosAltos > 0) {
                            std::cout << "[VIGILANCIA] AVISO: hay chunks que no "
                                         "se arreglan solos. Posiciones:";
                            for (const Vec3i& p : g_gameState->world.chunksInvisibles())
                                std::cout << " (" << p.x << "," << p.z << ")";
                            std::cout << "\n[VIGILANCIA] Pulsa R para recargarlos "
                                         "y ver si es fallo de mallado o de datos."
                                      << std::endl;
                        }
                        std::cout.flush();
                    }

                    // true = modo autosave: solo chunks modificados, encolados
                    // a los hilos de guardado sin bloquear el frame.
                    saveWorld(g_gameState, true);
                    g_gameState->autoSaveTimer = 0.0f;  // Reset timer

                    // Activar indicador visual
                    g_gameState->showSavingIndicator = true;
                    g_gameState->savingIndicatorTimer = (float)opN(Opciones::GUARDADO_SEG);  // PANTALLA > SEGUNDOS DEL AVISO (3)
                }

                // Actualizar indicador visual
                if (g_gameState->showSavingIndicator) {
                    g_gameState->savingIndicatorTimer -= deltaTime;
                    if (g_gameState->savingIndicatorTimer <= 0.0f) {
                        g_gameState->showSavingIndicator = false;
                    }
                }
            }

            // ================================================================
            // ⭐ EL STREAMING SIGUE EN PAUSA SI HAY UNA RECARGA URGENTE
            // ================================================================
            // La barra de distancia se mueve DESDE EL MENU DE PAUSA, y en pausa
            // no corre `updateChunks` -- esa es toda la simulacion del mundo, y
            // detenerla es correcto.
            //
            // Pero entonces subir la barra no hacia nada visible hasta cerrar
            // el menu: el jugador movia el tirador, veia el mismo mundo de
            // siempre, y la carga empezaba al volver al juego. El ajuste
            // parecia roto.
            //
            // Aqui se hace la UNICA excepcion: mientras dura la ventana de
            // recarga urgente (unos segundos tras mover la barra), el streaming
            // sigue trabajando aunque el juego este pausado. No se simula nada
            // mas -- ni agua, ni fauna, ni el reloj -- solo se cargan y mallan
            // los chunks que el jugador acaba de pedir.
            //
            // Asi el mundo se abre DETRAS del menu y, al cerrar, ya esta.
            if (g_gameState->isPaused && !g_gameState->isSaving &&
                g_gameState->world.recargaUrgente) {
                g_gameState->world.updateChunks(g_gameState->player.position,
                                                g_gameState->player.position,
                                                deltaTime);
            }

            // Solo actualizar físicas si no está pausado y no está guardando
            if (!g_gameState->isPaused && !g_gameState->isSaving) {
                // Posición antes de la física, para medir cuánto se avanzó.
                const Vec3 prevPosForAudio = g_gameState->player.position;
                const bool wasOnGroundForAudio = g_gameState->player.onGround;
                const float fallSpeedBefore = -g_gameState->player.velocity.y;

                updatePlayerPhysics(g_gameState->player, g_gameState->world, deltaTime,
                                    g_gameState->keys, g_gameState->durmiendo,
                                    // Con un menu delante, SHIFT y CTRL son del
                                    // menu, no del personaje.
                                    g_gameState->inventoryOpen ||
                                    g_gameState->isPaused);

                // ============================================================
                // SONIDO DE PASOS
                // ============================================================
                // La cadencia se deriva de la DISTANCIA recorrida, no de un
                // temporizador: así se acelera al correr y se detiene al parar,
                // sin necesidad de sincronizar nada a mano.
                if (g_footsteps.isReady() && !g_gameState->player.isFlying) {
                    const Vec3& p = g_gameState->player.position;
                    const float dx = p.x - prevPosForAudio.x;
                    const float dz = p.z - prevPosForAudio.z;

                    // Material del bloque bajo los pies. Se muestrea un poco
                    // por debajo de la base para caer dentro del voxel de apoyo.
                    const int fx = (int)floor(p.x);
                    const int fy = (int)floor(p.y - 0.15f);
                    const int fz = (int)floor(p.z);
                    BlockType ground = g_gameState->world.getBlock(fx, fy, fz);

                    // Si justo debajo hay vegetación (no sólida), mirar un
                    // bloque más abajo: es el suelo real que se pisa.
                    if (ground == BLOCK_AIR || isCrossSprite(ground)) {
                        ground = g_gameState->world.getBlock(fx, fy - 1, fz);
                    }

                    const Audio::StepMaterial mat = blockToStepMaterial(ground);
                    // ⭐ Y LA VOZ DEL BLOQUE QUE SE PISA: su tono y su brillo. El
                    // pasto no suena como la tierra ni el encino como el pino.
                    const Audio::VozDeBloque vozSuelo = vozDeBloqueReal(ground);
                    // ⭐ El pasto que se pisa, para la pisada con fisica (audio/PisadaPasto.h):
                    // el alto de su zona (el mismo que dibuja el cesped) y si esta mojado.
                    g_footsteps.pastoActivo = g_cespedActivo.load() &&
                        MataPasto::llevaMata((int)ground, (int)BLOCK_GRASS, (int)BLOCK_GRASS_MOJADA, (int)BLOCK_GRASS_L1);
                    if (g_footsteps.pastoActivo) {
                        g_footsteps.pasto.alto = Cesped::altoZona(fx, fz);
                        g_footsteps.pasto.humedad = ground == BLOCK_GRASS_MOJADA ? 1.0f : 0.0f;
                    }

                    // Aterrizaje: golpe más fuerte y grave al tocar suelo
                    // tras una caída apreciable.
                    if (!wasOnGroundForAudio && g_gameState->player.onGround) {
                        g_footsteps.playLanding(mat, fallSpeedBefore, vozSuelo.tono, vozSuelo.brillo);
                    } else {
                        bool sprinting = false, crouching = false;
                        if (g_playerController) {
                            sprinting = g_playerController->getState().isSprinting;
                            crouching = g_playerController->getState().isCrouching;
                        }
                        g_footsteps.update(dx, dz, g_gameState->player.onGround,
                                           mat, sprinting, crouching, vozSuelo.tono, vozSuelo.brillo);
                    }
                }

                // ⭐ EL VIENTO DE FONDO (audio/Viento.h): mas fuerte en lo alto
                // y a cielo abierto, casi nada bajo techo o en una cueva. La
                // luz del cielo en la celda de la cabeza dice cuanto cielo hay.
                {
                    const Vec3 cabeza = ojoDelJugador(g_gameState->player);
                    const int cy = (int)std::floor(cabeza.y);
                    int nivel = 18;
                    if (cy < CHUNK_HEIGHT && cy >= 0)
                        nivel = g_gameState->world.getLightLevel((int)std::floor(cabeza.x), cy,
                                                                 (int)std::floor(cabeza.z));
                    const bool callado = g_gameState->isPaused || g_gameState->durmiendo;
                    // ⭐ EL CLIMA (Clima.h): la tormenta sube el viento, y la
                    // lluvia y el granizo suenan, amortiguados bajo techo.
                    actualizarClima();
                    const float abierto = (float)nivel / 18.0f;
                    const float vientoClima = g_clima.p.viento * (0.25f + 0.75f * abierto * abierto);
                    // ⭐ LAS RACHAS DEL DIA (Ambiente.h): ratos de calma, brisa,
                    // viento y ventarron. El viento de siempre se escala con
                    // ellas, y la tormenta manda si sopla mas.
                    const float racha = Audio::rachaDelDia(g_horaDelMundoSegundos);
                    float vientoAhora = Audio::intensidadViento(cabeza.y, abierto) * (0.45f + 0.85f * racha);
                    vientoAhora = (std::min)(1.0f, (std::max)(vientoAhora, vientoClima));
                    g_audioMixer.setViento(callado ? 0.0f : vientoAhora * opF(Opciones::VIENTO_SON));
                    // ⭐ EL SONIDO DEL AGUA (audio/Agua.h). Cuatro veces por segundo
                    // se mira el agua de alrededor del jugador (13 x 7 x 13
                    // celdas): la que se mueve -- lo dice el motor hidraulico
                    // por su caudal, y los rios por su corriente -- hace de
                    // CORRIENTE; la abierta y quieta, de OLAS. Las dos pesan
                    // menos cuanto mas lejos.
                    {
                        static double proxAgua = 0.0;
                        static float sonCorriente = 0.0f, sonOlas = 0.0f;
                        if (glfwGetTime() >= proxAgua) {
                            proxAgua = glfwGetTime() + 0.25;
                            World& wa = g_gameState->world;
                            const int ax = (int)std::floor(cabeza.x), ay = (int)std::floor(cabeza.y), az = (int)std::floor(cabeza.z);
                            float mueve = 0.0f, abierta = 0.0f;
                            for (int dx = -6; dx <= 6; dx += 1)
                                for (int dz = -6; dz <= 6; dz += 1) {
                                    if (!wa.chunkCargadoEn(ax + dx, az + dz)) continue;
                                    for (int dy = -4; dy <= 2; ++dy) {
                                        const BlockType b = wa.getBlock(ax + dx, ay + dy, az + dz);
                                        if (!(b == BLOCK_WATER || Compuesto::Agua::esAgua(b))) continue;
                                        const float d2 = (float)(dx * dx + dy * dy + dz * dz);
                                        const float cerca = 1.0f / (1.0f + d2 * 0.12f);
                                        float fx = 0.0f, fz = 0.0f;
                                        wa.motorHidraulico().flujoEn(ax + dx, ay + dy, az + dz, fx, fz);
                                        float m = (std::fabs(fx) + std::fabs(fz)) * 6.0f;
                                        if (Compuesto::Agua::tieneCorriente(b)) m += 0.35f;      // un rio siempre suena
                                        // El agua que cae: una celda con aire debajo.
                                        if (wa.getBlock(ax + dx, ay + dy - 1, az + dz) == BLOCK_AIR) m += 0.8f;
                                        mueve += (m > 1.0f ? 1.0f : m) * cerca;
                                        if (wa.getBlock(ax + dx, ay + dy + 1, az + dz) == BLOCK_AIR)
                                            abierta += cerca * (Compuesto::Agua::esOrilla(b) ? 2.0f : 1.0f);
                                    }
                                }
                            sonCorriente = (std::min)(1.0f, mueve * 0.22f);
                            sonOlas = (std::min)(1.0f, abierta * 0.035f);
                            // Una lamina o un charco no hacen olas.
                            if (abierta < 3.0f) sonOlas = 0.0f;
                        }
                        g_audioMixer.setAgua(callado ? 0.0f : (std::min)(1.0f, sonCorriente * opF(Opciones::CORRIENTE_SON)),
                                             callado ? 0.0f : (std::min)(1.0f, sonOlas * opF(Opciones::OLAS_SON)));
                    }
                    // Las hojas secas que el viento arranca de los arboles.
                    if (!callado && opSi(Opciones::HOJAS_SECAS)) actualizarHojasSecas(deltaTime, vientoAhora, racha);

                    // ⭐ LAS HOJAS, LOS PAJAROS Y LOS GRILLOS (Ambiente.h).
                    //
                    // Cuantas hojas de arbol hay alrededor (17 x 11 x 17 bloques)
                    // se cuenta poco a poco: 450 celdas por frame, una pasada
                    // entera cada ~7 frames. Un arbol solo da un susurro bajo; un
                    // bosque, un mar de hojas.
                    static int hojasCuenta = 0, hojasParcial = 0, hojasCursor = 0;
                    static int hojasCx = 0, hojasCy = 0, hojasCz = 0;
                    {
                        constexpr int RX = 8, RY0 = -3, RY1 = 7;
                        constexpr int LX = 2 * RX + 1, LY = RY1 - RY0 + 1;
                        constexpr int TOTAL = LX * LY * LX;
                        if (hojasCursor == 0) {
                            hojasCx = (int)std::floor(cabeza.x);
                            hojasCy = cy;
                            hojasCz = (int)std::floor(cabeza.z);
                        }
                        for (int k = 0; k < 450 && hojasCursor < TOTAL; ++k, ++hojasCursor) {
                            const int ix = hojasCursor % LX;
                            const int iy = (hojasCursor / LX) % LY;
                            const int iz = hojasCursor / (LX * LY);
                            const int y = hojasCy + RY0 + iy;
                            if (y < 0 || y >= CHUNK_HEIGHT) continue;
                            if (esHojaDeArbol(g_gameState->world.getBlock(hojasCx - RX + ix, y,
                                                                          hojasCz - RX + iz)))
                                ++hojasParcial;
                        }
                        if (hojasCursor >= TOTAL) {
                            hojasCuenta = hojasParcial;
                            hojasParcial = 0;
                            hojasCursor = 0;
                        }
                    }
                    const float arboles = 1.0f - std::exp(-(float)hojasCuenta / 120.0f);
                    // Dentro de una casa o una cueva el ambiente de fuera llega
                    // apagado.
                    const float fuera = (std::min)(1.0f, 0.25f + (float)nivel / 14.0f);
                    const float mojado = (std::min)(1.0f, aguaAqui() * 1.6f + granizoAqui() +
                                                         nieveAqui() + g_clima.p.polvo);
                    const float dia = Clima::suave(0.25f, 0.55f, luzSolar());
                    const float templado = Clima::suave(0.25f, 0.45f, g_clima.lugar.temperatura);
                    const bool enAgua = !g_atmosfera.nieblaDelCielo;
                    const float hojasSuena = arboles * (0.12f + 0.88f * vientoAhora) * fuera;
                    const float pajaros = dia * (0.30f + 0.70f * arboles) * (1.0f - mojado) *
                                          templado * fuera * (1.0f - 0.6f * racha);
                    const float grillos = (1.0f - dia) * (0.45f + 0.55f * arboles) * (1.0f - mojado) *
                                          templado * fuera * (1.0f - 0.5f * racha);
                    // OPCIONES > AMBIENTE: cuanto suena cada cosa.
                    if (callado || enAgua) g_audioMixer.setAmbiente(0.0f, 0.0f, 0.0f);
                    else g_audioMixer.setAmbiente((std::min)(1.0f, hojasSuena * opF(Opciones::HOJAS_SON)),
                                                  (std::min)(1.0f, pajaros * opF(Opciones::PAJAROS)),
                                                  (std::min)(1.0f, grillos * opF(Opciones::GRILLOS)));
                    // Lo que cae aqui, y un rumor de la que cae cerca.
                    const float oir = (std::max)(g_clima.bajoNube, 0.35f * g_clima.cercaNube);
                    g_audioMixer.setLluvia(callado ? 0.0f : (std::min)(1.0f, g_clima.p.agua * oir * opF(Opciones::LLUVIA_SON)),
                                           callado ? 0.0f : (std::min)(1.0f, g_clima.p.granizo * oir * opF(Opciones::GRANIZO_SON)),
                                           abierto);
                    // ⭐ LOS COLIBRIES (audio/ColibriSonido.h, fauna/ColibriAnim.h;
                    // PEDIDO 2026-12-17): el zumbido de los mas cercanos (como mucho 4,
                    // estereo, con Doppler leve y el tono de su aleteo) y sus llamadas.
                    // OPCIONES > PAJAROS los regula como al resto de los pajaros; el
                    // volumen general lo aplica el mezclador.
                    {
                        Audio::CapaColibries& capa = g_audioMixer.colibries();
                        const float volP = (callado || enAgua) ? 0.0f : (std::min)(1.0f, opF(Opciones::PAJAROS));
                        Colibries::Oyente oy;
                        oy.x = cabeza.x; oy.y = cabeza.y; oy.z = cabeza.z;
                        const float yawO = g_gameState->player.yaw * 3.14159265f / 180.0f;
                        oy.derX = std::cos(yawO); oy.derY = 0.0f; oy.derZ = -std::sin(yawO);
                        Audio::ObjetivoZumbido zs[Audio::CapaColibries::MAX_ZUMBIDOS];
                        const int nz = volP > 0.0f ? Colibries::planificarZumbidos(g_gameState->colibries.aves, oy, zs, Audio::CapaColibries::MAX_ZUMBIDOS) : 0;
                        for (int i = 0; i < nz; ++i) {
                            const int clave = zs[i].timbre;
                            zs[i].timbre = capa.registrarTimbre(clave, Colibries::especieDe(clave / 2).sonido, (clave & 1) != 0);
                            zs[i].gananciaL *= volP; zs[i].gananciaR *= volP;
                        }
                        capa.fijarZumbidos(zs, nz);
                        for (Colibries::Ave& a : g_gameState->colibries.aves) {
                            if (!a.anim.evento) continue;
                            const Audio::Llamada tipo = (Audio::Llamada)a.anim.evento;
                            a.anim.evento = 0;
                            float gL = 0.0f, gR = 0.0f;
                            if (volP <= 0.0f || !Colibries::gananciaLlamada(a, oy, gL, gR)) continue;
                            const int clave = (int)a.especie * 2 + (a.macho ? 1 : 0);
                            const int ti = capa.registrarTimbre(clave, Colibries::especieDe(a.especie).sonido, a.macho);
                            // cada individuo con su tono (+-4 %)
                            const float tono = 0.96f + 0.08f * (float)(((a.ident * 2654435761u) >> 16) & 255u) / 255.0f;
                            capa.llamar(ti, tipo, gL * volP, gR * volP, tono);
                        }
                    }
                }

                // ⭐⭐⭐ ACTUALIZAR ESTADO DE NIEBLA SEGÚN JUGADOR
                // Detectar si está en agua o lava (basado en bloque en la cabeza)
                Vec3 eyePos = ojoDelJugador(g_gameState->player);
                int eyeX = (int)floor(eyePos.x);
                int eyeY = (int)floor(eyePos.y);
                int eyeZ = (int)floor(eyePos.z);
                BlockType eyeBlock = g_gameState->world.getBlock(eyeX, eyeY, eyeZ);

                // ⭐ CON NIVELES, "bajo el agua" ES UNA CUESTION DE ALTURA.
                //
                // No basta con que la celda de los ojos sea agua: si solo tiene
                // dos octavos, la lamina queda MUY por debajo de la cara y el
                // jugador no esta sumergido. Poner la niebla azul ahi haria que
                // vadear un charco por el tobillo se viera como bucear.
                //
                // Asi que se compara la cota real de la superficie con la
                // altura de los ojos dentro de la celda.
                bool isUnderwater = false;
                if (esAguaCualquiera(eyeBlock)) {
                    const float supAgua = eyeY + Compuesto::Agua::alturaVisual(eyeBlock);
                    isUnderwater = (eyePos.y < supAgua);
                }
                bool isInLava = (eyeBlock == BLOCK_LAVA);

                g_gameState->fogSystem.setUnderwater(isUnderwater);
                g_gameState->fogSystem.setInLava(isInLava);

                // ⭐ TIRAR ITEMS CON Q: Presionar Q para tirar el item seleccionado
                static bool qWasPressed = false;
                bool qPressed = (g_gameState->keys['Q'] || g_gameState->keys['q']);
                if (qPressed && !qWasPressed && !g_gameState->inventoryOpen) {
                    dropSelectedItem(g_gameState);
                }
                qWasPressed = qPressed;

                // ============================================================
                // ⭐ DORMIR CON Z
                // ============================================================
                // PEDIDO: "que no sea necesario dejar presionado Z, solo con
                // presionarlo una vez ya duerme". Una pulsacion acuesta y se
                // duerme del tiron hasta la manana; pulsar Z OTRA VEZ mientras
                // duerme lo despierta antes (de madrugada, si ya durmio lo
                // bastante). Asi siguen las dos salidas del ciclo.
                //
                // La comprobacion del refugio se hace UNA VEZ, al empezar. No
                // se repite cada frame a proposito: si un bloque cambiara
                // mientras duerme, despertarlo a mitad del fundido seria un
                // corte brusco sin que el jugador entienda por que.
                {
                    const bool zPulsada = (g_gameState->keys['Z'] ||
                                           g_gameState->keys['z']);
                    // Solo cuenta el momento de pulsar, no tenerla apretada.
                    static bool zWasPressed = false;
                    const bool zRecien = zPulsada && !zWasPressed;
                    zWasPressed = zPulsada;

                    if (g_gameState->durmiendo) {
                        g_gameState->tiempoDurmiendo += deltaTime;

                        const bool despierta = zRecien;
                        const bool acabó  =
                            Dormir::Terminado(g_gameState->tiempoDurmiendo);

                        if (despierta || acabó) {
                            // ¿Ha dormido lo suficiente como para que la hora
                            // cambie? Del tiron amanece entero; cortando a
                            // media noche, se levanta de madrugada.
                            const bool completo = acabó;
                            const bool cuenta = completo ||
                                Dormir::CuentaComoDormido(
                                    g_gameState->tiempoDurmiendo);

                            if (cuenta) {
                                // ⭐ SE ADELANTA EL RELOJ, NO SE RETROCEDE.
                                //
                                // La hora del mundo solo puede ir hacia
                                // adelante: poner las 7:00 cuando ya son las
                                // 9:00 haria retroceder el dia y, como el
                                // reloj cuenta dias enteros, se veria como un
                                // salto al pasado. Se avanza hasta la proxima
                                // vez que el reloj marque esa hora.
                                // De noche hasta la manana; de dia, una
                                // siesta de unas horas (Dormir::HorasDormidas).
                                const double ahora = horaDelMundo();
                                const double avance =
                                    Dormir::HorasDormidas(ahora, completo);

                                g_horaDelMundoSegundos +=
                                    avance / 24.0 * SEGUNDOS_POR_DIA;

                                std::cout << (Dormir::EsDeNoche(ahora) ? "Ha dormido "
                                                                       : "Siesta ")
                                          << (completo ? "entera" : "a ratos")
                                          << ": " << avance << " h" << std::endl;
                                g_estad.contar(Dormir::EsDeNoche(ahora) ? Estadisticas::VECES_DORMIDO
                                                                        : Estadisticas::SIESTAS);
                                g_estad.sumar(Estadisticas::HORAS_DORMIDAS, avance);
                            }

                            g_gameState->durmiendo = false;
                            g_gameState->tiempoDurmiendo = 0.0f;
                        }
                    }
                    else {
                        // No esta durmiendo: ¿acaba de pulsar Z?
                        if (zRecien &&
                            !g_gameState->inventoryOpen &&
                            !g_gameState->isPaused &&
                            !g_gameState->isSaving) {

                            // Los pies del jugador, en enteros.
                            const Vec3& pp = g_gameState->player.position;
                            const int px = (int)floorf(pp.x);
                            const int py = (int)floorf(pp.y);
                            const int pz = (int)floorf(pp.z);

                            World& w = g_gameState->world;

                            // Las dos consultas que Dormir.h necesita, atadas
                            // aqui a las funciones del motor. El header no
                            // conoce World: mismo patron que IWorldQuery.
                            // ⭐ SE PUEDE DORMIR SOBRE NIVELES Y BLOQUES MODIFICADOS.
                            // PEDIDO: "haz que el jugador pueda dormir en
                            // niveles y bloques modificados". Antes un nivel o
                            // una pieza contaban como un cubo macizo: tumbado
                            // sobre una losa "no habia sitio" y sobre un piso
                            // fino "no habia suelo". Ahora lo que no llena su
                            // casilla es SUELO si esta a los pies o debajo, y
                            // solo estorba al tumbarse si es alto (mas de media
                            // casilla).
                            auto altoParcial = [&w](int x, int y, int z) -> float {
                                const BlockType b = w.getBlock(x, y, z);
                                if (Formas::esPieza(b)) return Formas::altoDePieza(b);
                                if (esNivelParcial(b) || esCeldaDeCapas(b)) return alturaDe(b);
                                return -1.0f;          // no es de los que no llenan su casilla
                            };
                            auto esSolido = [&w, &altoParcial, px, py, pz](int x, int y, int z) -> bool {
                                if (y < 0 || y >= CHUNK_HEIGHT) return y < 0;
                                // El suelo bajo los pies: vale lo que haya en la
                                // propia casilla del jugador (el nivel o la pieza
                                // sobre la que esta) aunque debajo haya aire.
                                if (x == px && z == pz && y == py - 1 && altoParcial(px, py, pz) > 0.0f) return true;
                                const float alto = altoParcial(x, y, z);
                                if (alto >= 0.0f) return y < py ? alto > 0.0f : alto > 0.5f;
                                return isBlockSolid(w.getBlock(x, y, z));
                            };
                            auto esLiquido = [&w](int x, int y, int z) -> bool {
                                if (y < 0 || y >= CHUNK_HEIGHT) return false;
                                const BlockType b = w.getBlock(x, y, z);
                                return esAguaCualquiera(b) || b == BLOCK_LAVA;
                            };

                            const Dormir::Motivo m = Dormir::PuedeDormir(
                                px, py, pz, esSolido, esLiquido);

                            if (m == Dormir::Motivo::PUEDE) {
                                g_gameState->durmiendo = true;
                                g_gameState->tiempoDurmiendo = 0.0f;
                                std::cout << "Durmiendo..." << std::endl;
                            } else {
                                // No se puede: se dice POR QUE, y el aviso se
                                // queda un rato en pantalla.
                                g_gameState->motivoNoDormir = m;
                                g_gameState->avisoDormirTimer = 2.5f;
                            }
                        }
                    }

                    // La cuenta atras del aviso.
                    if (g_gameState->avisoDormirTimer > 0.0f) {
                        g_gameState->avisoDormirTimer -= deltaTime;
                    }
                }

                // ⭐⭐⭐ SISTEMA ANTI-ATRAPAMIENTO ELIMINADO ⭐⭐⭐
                // El usuario solicitó eliminar este sistema porque rompe bloques automáticamente
                // cuando el jugador queda atrapado. Ahora el jugador debe liberarse manualmente.

                // ⭐⭐⭐ PROTECCIÓN ANTI-VOID: Teletransportar jugador si cae al vacío ⭐⭐⭐
                if (g_gameState->player.position.y < -10.0f) {
                    std::cout << "\n⚠️ ANTI-VOID: Jugador cayó al vacío (Y=" << g_gameState->player.position.y << ")" << std::endl;
                    std::cout << "🔄 Teletransportando a la superficie..." << std::endl;

                    // Buscar superficie sólida en la posición X,Z actual
                    bool foundSurface = false;
                    int playerX = (int)g_gameState->player.position.x;
                    int playerZ = (int)g_gameState->player.position.z;

                    // Buscar desde arriba hacia abajo, desde el techo REAL del
                    // mundo. Con el literal 128 y la altura en 512, un jugador
                    // que cayera al vacio bajo una montana alta no encontraba
                    // su superficie (esta por encima de 128) y acababa
                    // teletransportado a Y=100 -- posiblemente dentro de la
                    // roca.
                    for (int y = CHUNK_HEIGHT - 1; y >= 10; y--) {
                        BlockType current = g_gameState->world.getBlock(playerX, y, playerZ);
                        BlockType below = g_gameState->world.getBlock(playerX, y - 1, playerZ);

                        if (current == BLOCK_AIR && below != BLOCK_AIR && below != BLOCK_WATER && below != BLOCK_LAVA) {
                            g_gameState->player.position.y = y + 0.1f;
                            foundSurface = true;
                            std::cout << "✅ Superficie encontrada en Y=" << y << std::endl;
                            break;
                        }
                    }

                    // Si no se encuentra superficie, teletransportar a Y=100
                    if (!foundSurface) {
                        g_gameState->player.position.y = 100.0f;
                        std::cout << "⚠️ No se encontró superficie, usando Y=100" << std::endl;
                    }

                    // Resetear velocidad vertical para evitar caída continua
                    g_gameState->player.velocity.y = 0.0f;
                    g_gameState->player.onGround = false;
                    // El controlador debe adoptar la posición de rescate; si no,
                    // seguiría cayendo desde la anterior y volvería al vacío.
                    syncControllerFromPlayer();

                    // Guardar automáticamente después de rescue anti-void
                    if (!g_gameState->currentWorldName.empty()) {
                        std::cout << "💾 Guardando posición después de rescue..." << std::endl;
                        saveWorld(g_gameState);
                    }
                }

                t2 = std::chrono::high_resolution_clock::now();
                physics_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
                t1 = t2;
                // ⭐⭐⭐ CARGA PREDICTIVA: Actualizar chunks con dirección de movimiento y throttling dinámico
                //
                // ⭐ LA CAMARA TAMBIEN PRIORIZA (§8, §24).
                //
                // Girar la vista tiene que recalcular que se carga primero: es
                // el caso "el jugador gira rapido y aparecen zonas sin
                // terreno". El sistema anterior no miraba la camara en
                // absoluto -- solo el movimiento -- asi que quedarse quieto
                // girando sobre uno mismo no reordenaba nada.
                //
                // La convencion del motor: forward = (-sin(yaw), -cos(yaw)),
                // la misma que usa MovementSystem::getForwardXZ y la matriz de
                // camara. Se toma de ahi para que no puedan divergir.
                {
                    const float yawRad = g_gameState->player.yaw * 3.14159265f / 180.0f;
                    g_gameState->world.ctxJugador.miradaX = -sinf(yawRad);
                    g_gameState->world.ctxJugador.miradaZ = -cosf(yawRad);
                }
                // ⭐ El presupuesto de streaming se ajusta contra el tiempo de
                // CPU, no contra el frame entero. Se le pasan los tiempos del
                // frame ANTERIOR (los de este aun no existen: render y swap van
                // despues), que es exactamente lo que se quiere: una media
                // suavizada de lo que cuesta el trabajo de CPU.
                g_gameState->world.anotarTiempoCpu(physics_ms, chunks_ms, render_ms);
                g_gameState->world.updateChunks(g_gameState->player.position, g_gameState->player.previousPosition, deltaTime);
                // Actualizar posición previa para el siguiente frame
                g_gameState->player.previousPosition = g_gameState->player.position;
                t2 = std::chrono::high_resolution_clock::now();
                chunks_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
                t1 = t2;

                // ⭐ SISTEMA DE FLUJO DE AGUA: Actualizar cada tick (basado en cola)
                static double waterUpdateTimer = 0.0;
                static bool waterFlowEnabled = true;  // ⭐ Cambiar a false para deshabilitar

                if (waterFlowEnabled) {
                    waterUpdateTimer += deltaTime;
                    // Cada 0.25 s, el ritmo del agua en Minecraft (5 ticks).
                    if (waterUpdateTimer >= 0.012) {         // VHFE: cada fotograma, una tanda de pasos (ver updateWaterFlow)
                        { MedirTramo m_(T_AGUA); g_gameState->world.updateWaterFlow(); }
                        waterUpdateTimer = 0.0;
                    }
                }

                // ⭐⭐⭐ SISTEMA DE FLUJO DE LAVA (mucho más lento)
                // Tick de 2.0 s frente a los 0.5 s del agua: la lava avanza
                // a la CUARTA parte de ritmo. Combinado con su caudal
                // reducido (6 bloques/tick contra 50) y su alcance corto
                // (3 bloques contra 7), el resultado se siente denso y
                // amenazante en vez de ligero.
                static double lavaUpdateTimer = 0.0;
                lavaUpdateTimer += deltaTime;
                if (lavaUpdateTimer >= 2.0) {
                    g_gameState->world.updateLavaFlow();
                    lavaUpdateTimer = 0.0;
                }

                { MedirTramo m_(T_ITEMS); g_gameState->updateItems(deltaTime); }

                // ⭐ FAUNA: las manadas de pecari se mueven y siguen el
                // terreno. Sale en la primera linea si no hay ninguno.
                { MedirTramo m_(T_FAUNA); g_gameState->actualizarFauna(deltaTime); }

                // ⭐ LA ARENA QUE SE QUEDO SIN SUELO.
                //
                // Va ANTES de avanzar los bloques en el aire: asi el grano que
                // se suelta en este frame ya empieza a caer en este mismo
                // frame, en vez de esperar al siguiente. Sale en la primera
                // linea si no hay nada apuntado.
                { MedirTramo m_(T_CAIDAS); actualizarGranulares(g_gameState); }

                // ⭐ BLOQUES EN EL AIRE: gravedad real (ver FisicaCaida.h).
                // Si no hay ninguno cayendo, sale en la primera linea y no
                // cuesta nada.
                { MedirTramo m_(T_CAIDAS); actualizarBloquesCayendo(g_gameState, deltaTime); }
                { MedirTramo m_(T_CAIDAS); actualizarPiezasCayendo(g_gameState, deltaTime); }

                // ⭐ LO QUE SE DESPRENDIO SE CONVIERTE EN ITEMS.
                //
                // `desprenderEstructura` borra los bloques y apunta aqui lo
                // que habia. Se hace en el bucle principal y no alli porque
                // crear items necesita GameState, que el modulo de soporte
                // estructural no conoce -- ni deberia (ver
                // g_sueltasPendientes).
                //
                // Se sueltan los DROPS de cada bloque, no el bloque en si:
                // getBlockDrops es la misma funcion que usa el minado, asi que
                // talar un arbol deja exactamente lo que dejaria picarlo
                // bloque a bloque.
                if (!g_sueltasPendientes.empty()) {
                    for (const SueltaPendiente& s : g_sueltasPendientes) {
                        const Vec3 pos((float)s.x + 0.5f,
                                       (float)s.y + 0.5f,
                                       (float)s.z + 0.5f);
                        // ⭐ LA COPA DE UN ARBOL TALADO (FollajeArbol.h): se
                        // deshace al caer con su tronco, y deja pocas hojas y
                        // palos (cosechaAlTalar), no los 7-11 de cada
                        // ramillete arrancado a mano -- eran ~1.500 items por
                        // arbol. Las hojas, a mano, en la copa en pie.
                        if (Follaje::esNodoFollaje(s.tipo)) {
                            const Follaje::Cosecha c = Follaje::cosechaAlTalar(s.x, s.y, s.z);
                            for (int n = 0; n < c.hojas; ++n) g_gameState->spawnItem(pos, BLOCK_HOJA_ARBOL);
                            for (int n = 0; n < c.palos; ++n) g_gameState->spawnItem(pos, BLOCK_STICK);
                            continue;
                        }
                        for (const BlockDrop& d :
                                 getBlockDrops(s.tipo, s.x, s.y, s.z)) {
                            if (d.chance < 1.0f) continue;
                            for (int n = 0; n < d.count; ++n)
                                g_gameState->spawnItem(pos, d.itemType);
                        }
                    }
                    g_sueltasPendientes.clear();
                }

                // ⭐ VIDA: un corazon por cada hora jugada.
                // Solo cuenta el tiempo DENTRO del mundo (no los menus ni la
                // pausa), que es lo que hace justo el contador.
                actualizarVida(g_gameState, deltaTime);

                // ⭐ EL RELOJ DEL MUNDO CORRE EN LOS DOS MODOS
                //
                // La hora es del MUNDO, no del jugador, asi que avanza
                // siempre: en creativo y en supervivencia por igual. Antes
                // vivia dentro de actualizarVida(), que se corta en seco si
                // el modo no es supervivencia, y en creativo no amanecia.
                //
                // Este reloj es INDEPENDIENTE del tiempo jugado: se guarda y
                // se carga por mundo, asi que cada partida lleva su hora.
                if (deltaTime > 0.0f && deltaTime <= 1.0f) {
                    // MUNDO > VELOCIDAD DEL TIEMPO y DURACION DE LAS NOCHES.
                    const double ritmoNoche = luzSolar() < 0.15f ? Opciones::factorNoches(g_opciones) : 1.0;
                    g_horaDelMundoSegundos += (double)deltaTime * Opciones::velocidadTiempo(g_opciones) * ritmoNoche;
                    // El reloj de las animaciones va aqui mismo, dentro de la
                    // guarda de pausa: es lo que hace que el agua se pare con
                    // el resto del mundo.
                    g_relojMundo += (double)deltaTime;
                }

                // El contador de tiempo JUGADO (corazones, maduracion de las
                // tunas, desbabado) es otra cosa y sigue su propia cuenta.
                // En supervivencia lo lleva actualizarVida(); en creativo hay
                // que llevarlo aqui, porque alli se corta.
                if (g_gameState->currentGameMode != 0 &&
                    deltaTime > 0.0f && deltaTime <= 1.0f) {
                    g_gameState->tiempoJugadoSegundos += (double)deltaTime;
                    g_tiempoJugadoSegundos = g_gameState->tiempoJugadoSegundos;
                }

                // ⭐ La luz del mundo sigue a la hora: al anochecer, lo que
                // esta a la intemperie se queda a oscuras.
                //
                // Va AQUI y no dentro de actualizarVida() a proposito: esa
                // funcion se corta en seco si el modo no es supervivencia, y
                // la noche tiene que oscurecer tambien en creativo.
                //
                // Solo hace algo cuando la luz cambia de escalon (amanecer y
                // atardecer); en pleno dia o de noche cerrada no cuesta nada.
                { MedirTramo m_(T_LUZ); g_gameState->world.actualizarLuzDelCielo(
                    g_gameState->player.position); }

                // ⭐ EL FOLLAJE DEL OCOTE SE MUEVE
                //
                // Dos pasos, y el orden importa: primero se publica el estado
                // que la deformacion necesita (reloj y posicion del jugador),
                // y solo despues se piden las mallas nuevas. Al reves, el
                // remallado de este frame usaria la posicion del frame
                // anterior y la hoja iria un paso por detras del jugador.
                //
                // La posicion es la de los OJOS, no la de los pies: es la
                // altura a la que el jugador atraviesa una copa, y la que hace
                // que las hojas se aparten a la altura de la cara.
                g_hojaTiempo   = (float)currentTime;
                g_hojaJugadorX = g_gameState->player.position.x;
                g_hojaJugadorY = g_gameState->player.position.y + 1.6f;
                g_hojaJugadorZ = g_gameState->player.position.z;

                { MedirTramo m_(T_HOJAS); g_gameState->world.actualizarHojasQueSeMueven(
                    g_gameState->player.position); }
                g_gameState->world.actualizarDetalleMata(g_gameState->player.position);

                // ANIMACIÓN: Actualizar animación de agua
                { MedirTramo m_(T_ANIM); g_textureManager->updateWaterAnimation(deltaTime); }

                // ⭐ EL FUEGO DEL HORNO
                //
                // La textura de cada cara se decide al MALLAR, así que para
                // que el fuego se mueva hay que rehacer la malla de los
                // chunks con horno. Solo cuando el cuadro CAMBIA de verdad
                // (8 veces por segundo), no en cada frame: a 60 FPS eso serían
                // siete remallados tirados por cada uno útil.
                {
                    const int antes = g_textureManager->getHornoFrameIndex();
                    g_textureManager->updateHornoAnimation(deltaTime);
                    if (g_textureManager->getHornoFrameIndex() != antes) {
                        g_gameState->world.marcarChunksConHorno();
                    }
                }
                // Y lo que cuecen: avanzan aunque su pantalla este cerrada.
                actualizarHornos(g_gameState, deltaTime);
                sonarHornos(g_gameState, deltaTime, false);
                actualizarCristales(g_gameState);

                // Sistema de minado progresivo (como Minecraft)
                if (!g_gameState->inventoryOpen) {
                    { MedirTramo m_(T_MINADO); updateMining(g_gameState, deltaTime); }

                    // ⭐ COLOCAR EN CONTINUO MIENTRAS EL CLIC DERECHO SIGA DADO.
                    //
                    // Simetrico al minado, que ya funcionaba asi. Construir
                    // una pared de treinta bloques eran treinta clics.
                    //
                    // El ritmo lo marca `placeCooldown`, que placeBlock ya
                    // gestionaba: sale por lo alto si aun corre y lo rearma al
                    // colocar. Por eso aqui basta con volver a llamarlo -- sin
                    // el temporizador se colocaria UN BLOQUE POR FRAME, que a
                    // 130 FPS son 130 por segundo y ademas distinto en cada
                    // maquina.
                    if (g_gameState->mouseRightPressed) {
                        placeBlock(g_gameState);
                    }
                }

                // Actualizar sistema de partículas (gravedad, vida, etc.)
                { MedirTramo m_(T_PARTICULAS); g_gameState->particles.update(deltaTime); actualizarOceano(deltaTime); actualizarEspuma(deltaTime); }   // ⭐ el oceano nuevo antes que la espuma

                // Decrementar cooldowns
                if (g_gameState->breakCooldown > 0) {
                    g_gameState->breakCooldown -= deltaTime;
                }
                if (g_gameState->placeCooldown > 0) {
                    g_gameState->placeCooldown -= deltaTime;
                }
            }

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        float aspect = (float)width / (float)height;
        float fov = (float)opN(Opciones::FOV);               // CAMARA > CAMPO DE VISION (70)
        float zNear = Opciones::planoCercano(g_opciones);   // RENDER > PLANO CERCANO (0,05)

        // ⭐ EL PLANO LEJANO SIGUE A LA DISTANCIA DE RENDER, NO ES FIJO.
        //
        // Estaba clavado en 128 con el razonamiento "la niebla ya tapa lo que
        // hay mas alla". Eso era cierto con RENDER_DISTANCE=4 (64 bloques de
        // niebla) y un mundo de 128 de alto, pero deja de serlo en dos casos
        // que ahora existen:
        //
        //   - LA BARRA DE OPCIONES llega a 28 chunks de radio = 448 bloques.
        //     Con zFar=128 el terreno se recortaba en seco a 128, muy por
        //     delante de donde cierra la niebla: un corte circular a media
        //     distancia, mucho mas feo que el borde que se queria evitar.
        //
        //   - LA ALTURA 512. Desde una cumbre de 300 mirando hacia abajo, o
        //     volando alto, la distancia a lo que se ve supera facilmente los
        //     128 bloques aunque el chunk este al lado en horizontal.
        //
        // Se deriva del radio cargado con margen para la diagonal, y se acota
        // por abajo para que nunca sea menor que lo que habia.
        const float distBloques = (float)g_gameState->world.distanciaRender() * 16.0f;
        float zFar = distBloques * 1.8f + (float)CHUNK_HEIGHT;
        if (zFar < 256.0f) zFar = 256.0f;
        zFar *= opF(Opciones::PLANO_LEJANO);                 // RENDER > PLANO LEJANO
        // La temperatura cambia la perspectiva: el frio la cierra y el calor
        // la abre y la hace latir despacio.
        const float fovTemp = fov + g_efectosTemp.campo +
                              1.5f * g_efectosTemp.ondulacion * std::sin((float)glfwGetTime() * 0.7f);
        float fH = tan(fovTemp * 3.14159f / 360.0f) * zNear;
        float fW = fH * aspect;
        glFrustum(-fW, fW, -fH, fH, zNear, zFar);

        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        // ====================================================================
        // ⭐ LA CAMARA SE ACUESTA
        // ====================================================================
        // Al dormir, el punto de vista hace lo que haria el de una persona que
        // se tumba: bajar hasta el suelo Y girar hacia arriba, porque acostado
        // se mira al techo.
        //
        // Las dos cosas van con la misma curva suavizada (ver
        // Dormir::AlturaCamara), asi que arrancan y paran despacio -- un
        // cuerpo que se acuesta acelera y frena, no baja a velocidad fija.
        //
        // Se aplica ANTES de la rotacion de la vista para que sea un giro de
        // la CABEZA sobre el cuello, no del mundo alrededor del jugador.
        float caidaCamara = 0.0f;
        if (g_gameState->durmiendo) {
            const float t = Dormir::AlturaCamara(g_gameState->tiempoDurmiendo);

            // 78 grados hacia arriba: casi mirando al techo, pero no del todo,
            // que se ve desorientador.
            glRotatef(-78.0f * t * Dormir::ajustes.inclinacion, 1, 0, 0);

            // Y la altura del ojo baja de 1.62 (de pie) a 0.30 (tumbado en el
            // suelo). Se guarda para restarla mas abajo, cuando se traslada.
            caidaCamara = t * 1.32f;
        }

        // ⭐ LA TEMPERATURA EN LA CAMARA: con frio tirita (sacudidas cortas e
        // irregulares); con calor la vista se balancea despacio, mareada.
        {
            const float tc = (float)glfwGetTime();
            const float tb = g_efectosTemp.temblor, on = g_efectosTemp.ondulacion;
            if (tb > 0.0f) {
                glRotatef((std::sin(tc * 41.0f) + 0.6f * std::sin(tc * 67.0f)) * 0.45f * tb, 1, 0, 0);
                glRotatef((std::sin(tc * 37.0f) + 0.5f * std::sin(tc * 59.0f)) * 0.40f * tb, 0, 1, 0);
            }
            if (on > 0.0f) glRotatef(std::sin(tc * 0.9f) * 1.6f * on, 0, 0, 1);
        }
        glRotatef(-g_gameState->player.pitch, 1, 0, 0);
        glRotatef(-g_gameState->player.yaw, 0, 1, 0);

        // ====================================================================
        // EL SOL Y LA LUNA
        // ====================================================================
        // Se dibujan AQUI, con la camara ya rotada pero SIN trasladar al ojo:
        // asi giran con la vista pero no se acercan ni se alejan al andar, que
        // es lo que hace que se vean infinitamente lejos.
        //
        // Van sin depth: se pintan al fondo y el terreno los tapa despues.
        {
            MedirTramo m_(T_CIELO);
            // ⭐ CON LA OPTIMIZACION POTENTE, EL CIELO VA A MEDIA RESOLUCION
            // (ver render/CieloBarato.h): eran de 7 a 17 ms por cuadro de
            // puro relleno de nubes, y asi son cuatro veces menos pixeles.
            GLint vp[4] = { 0, 0, 0, 0 };
            glGetIntegerv(GL_VIEWPORT, vp);
            if (g_opciones[Opciones::OPTIMIZACION] && vp[0] == 0 && vp[1] == 0 &&
                g_cieloBarato.empezar(vp[2], vp[3])) {
                const auto tCielo0 = std::chrono::high_resolution_clock::now();
                g_escalaCielo = 1.0f / (float)g_cieloBarato.divisor;
                dibujarCieloYAstros();
                g_escalaCielo = 1.0f;
                g_cieloBarato.acabar();
                if (g_textureManager) g_textureManager->invalidateBindCache();
                // Lo que costo, para que el cielo baje su resolucion si hace falta.
                g_cieloBarato.regular(std::chrono::duration<double, std::milli>(
                    std::chrono::high_resolution_clock::now() - tCielo0).count());
            } else {
                dibujarCieloYAstros();
            }
        }

        // ====================================================================
        // POSICIÓN DEL OJO: la calcula el CameraSystem, no el struct Player.
        // ====================================================================
        // Player::getEyePosition() usa una altura FIJA de 1.62, con lo que:
        //   - al agacharse la cámara no bajaba (la hitbox pasa a 0.95 de alto
        //     pero el ojo seguía a 1.62: la cámara quedaba por encima de la
        //     propia caja de colisión, dentro del techo del túnel);
        //   - el suavizado del escalón no se aplicaba nunca, así que subir un
        //     bloque daba un tirón vertical de 1.05 en un solo frame.
        Vec3 eye;
        if (g_playerController) {
            const PlayerSys::MoveVec3 e = g_playerController->getEyePosition();
            eye = Vec3(e.x, e.y, e.z);
        } else {
            eye = g_gameState->player.getEyePosition();
        }
        // La caida al acostarse se resta aqui, sobre la altura del ojo que ya
        // calculo el CameraSystem: asi se respeta el agachado y el suavizado
        // del escalon en vez de pisarlos con una altura fija.
        // Y del ojo de la capsula al de la cabeza del modelo (g_ojoCuerpo).
        glTranslatef(-(eye.x + g_ojoCuerpo.x), -(eye.y + g_ojoCuerpo.y - caidaCamara), -(eye.z + g_ojoCuerpo.z));

        // ⭐⭐⭐ CONFIGURAR SISTEMA DE NIEBLA VOLUMÉTRICA AVANZADO ⭐⭐⭐
        if (g_gameState->fogSystem.isEnabled()) {
            const VoxelFog::FogConfig& fogConfig = g_gameState->fogSystem.getConfig();

            // ⭐ MODO DE FOG (Linear/Exp/Exp2)
            switch (fogConfig.mode) {
                case VoxelFog::FOG_LINEAR:
                    glFogi(GL_FOG_MODE, GL_LINEAR);
                    break;
                case VoxelFog::FOG_EXP:
                    glFogi(GL_FOG_MODE, GL_EXP);
                    break;
                case VoxelFog::FOG_EXP2:
                    glFogi(GL_FOG_MODE, GL_EXP2);
                    break;
                default:
                    glFogi(GL_FOG_MODE, GL_LINEAR);
            }

            // ⭐ COLOR DE NIEBLA (dinámico según hora del día / dimensión / agua / lava)
            float finalFogColor[4];
            g_gameState->fogSystem.getFinalColor(finalFogColor);
            // Fuera del agua y la lava, el color del horizonte a esta hora: asi
            // el terreno lejano se funde con el cielo en vez de recortarse. Y de
            // noche la niebla ya no se queda azul claro.
            g_atmosfera.nieblaDelCielo = !fogConfig.isUnderwater && !fogConfig.isInLava;
            if (g_atmosfera.nieblaDelCielo) {
                const Atmosfera::Cielo& cielo = g_atmosfera.cielo;
                finalFogColor[0] = cielo.horizonte[0];
                finalFogColor[1] = cielo.horizonte[1];
                finalFogColor[2] = cielo.horizonte[2];
            }
            glFogfv(GL_FOG_COLOR, finalFogColor);

            // ⭐ DENSIDAD (con integración altura / agua / lava)
            float finalDensity = g_gameState->fogSystem.getFinalDensity(g_gameState->player.position.y);
            // ⭐ EL CLIMA ACERCA LA NIEBLA (ver Clima.h): la lluvia, la neblina,
            // la ventisca y la tolvanera se comen el horizonte.
            const float nieblaClima = g_atmosfera.nieblaDelCielo ? g_clima.p.niebla : 0.0f;

            if (fogConfig.mode == VoxelFog::FOG_LINEAR) {
                // ⭐ EL RADIO SALE DE LO QUE ESTA LISTO, NO DEL AJUSTE.
                //
                // Antes: `g_gameState->renderDistance * CHUNK_SIZE`, o sea la
                // preferencia del usuario. Pero lo que de verdad esta cargado
                // lo decide RENDER_DISTANCE del mundo, que el regulador mueve
                // en caliente por FPS -- y durante una carga fuerte ni siquiera
                // todo lo cargado esta mallado. Calibrar contra el numero
                // nominal deja a la vista justo la franja que falta.
                float chunkRadius = g_gameState->world.radioVisibleSeguro();

                // ⭐ DONDE EMPIEZA LA NIEBLA DEPENDE DE LA BARRA (Render::DistanciaVision)
                //
                // Era un 0.70 fijo: la niebla ocupaba siempre el ultimo 30% de
                // la vista, viera el jugador 2 chunks o 100. Eso hace imposible
                // lo que se pidio -- que a 40 difumine "un poco pero poco
                // notorio" y de 70 en adelante sea "totalmente difuminado".
                //
                // Ahora la fraccion sale de la barra y baja de 0.75 a 0.28, que
                // es lo que imita la perspectiva aerea: cuanto mas lejos
                // pretendes ver, antes empieza la bruma a comerse el detalle --
                // igual que en un paisaje real, donde lo que hay a 20 km ya se
                // ve lavado aunque la visibilidad teorica sea de 50.
                //
                // Y es lo que hace que la barra a 100 no mate la maquina: el
                // terreno lejano acaba siendo color de niebla, asi que ni se
                // malla fino ni se distingue que esta simplificado.
                float fracInicio = Render::nieblaInicioFraccion(
                    g_gameState->renderDistance);
                // Bajo el agua y en la lava, la de antes (0.75-0.28): alli la niebla ES
                // el agua turbia, y alejarla dejaria ver lejos bajo el agua.
                // (Calculada desde la barra, no desde fracInicio: la curva del cielo
                // cambio el 2026-12-12 y bajo el agua no debe cambiar.)
                if (!g_atmosfera.nieblaDelCielo) {
                    const int bAgua = Render::acotarBarra(g_gameState->renderDistance);
                    const float tAgua = bAgua <= 16 ? 0.0f : (float)(bAgua - 16) / (float)(Render::DISTANCIA_BARRA_MAX - 16);
                    fracInicio = 0.75f - tAgua * 0.47f;
                }
                // La opcion DIFUMINADO manda sobre la barra si no es NORMAL.
                const float inicioOpcion = Opciones::inicioNiebla(g_opciones);
                if (inicioOpcion > 0.0f) fracInicio = inicioOpcion;
                float fogStart = chunkRadius * fracInicio;
                float fogEnd = chunkRadius * 0.98f;
                if (inicioOpcion < 0.0f) {          // SIN NIEBLA
                    fogStart = 1.0e6f;
                    fogEnd = 1.0e6f + 1.0f;
                }

                // Ajustar por densidad (más denso = empieza antes)
                fogStart *= (1.0f - finalDensity * 0.5f);
                fogEnd *= (1.0f - finalDensity * 0.3f);

                fogStart *= 1.0f - 0.88f * nieblaClima;
                fogEnd *= 1.0f - 0.70f * nieblaClima;

                // ⭐ LA NIEBLA NO SALTA. El radio cargado lo mueve el regulador
                // de FPS a saltos de un chunk, y eso movia la niebla de golpe.
                // Se sigue con inercia: se acerca rapido (0,6 s, para tapar
                // lo que se descarga) y se aleja despacio (4 s). Bajo el agua
                // o en lava, y al quitarla, va directa.
                {
                    static float nInicio = -1.0f, nFin = -1.0f;
                    static double tNiebla = -1.0;
                    static bool cieloAntes = true;
                    const double ahoraN = glfwGetTime();
                    const float dtN = tNiebla < 0.0 ? 0.0f : (float)(std::min)(0.25, ahoraN - tNiebla);
                    tNiebla = ahoraN;
                    const bool directa = nInicio < 0.0f || fogStart > 1.0e5f || nInicio > 1.0e5f ||
                                         !g_atmosfera.nieblaDelCielo || cieloAntes != g_atmosfera.nieblaDelCielo;
                    cieloAntes = g_atmosfera.nieblaDelCielo;
                    if (directa) { nInicio = fogStart; nFin = fogEnd; }
                    else {
                        auto ir = [dtN](float& v, float m) {
                            const float tau = m < v ? 0.6f : 4.0f;
                            v += (m - v) * (1.0f - std::exp(-dtN / tau));
                        };
                        ir(nInicio, fogStart);
                        ir(nFin, fogEnd);
                    }
                    fogStart = nInicio;
                    fogEnd = (std::max)(nFin, nInicio + 1.0f);
                }

                glFogf(GL_FOG_START, fogStart);
                glFogf(GL_FOG_END, fogEnd);
            } else {
                // Modo exp/exp2: usar densidad
                glFogf(GL_FOG_DENSITY, finalDensity * (1.0f + 5.0f * nieblaClima));
            }
        } else {
            // Fog deshabilitado: usar fog clásico como fallback
            glFogi(GL_FOG_MODE, GL_LINEAR);
            float fogColor[4] = {0.53f, 0.81f, 0.92f, 1.0f};
            glFogfv(GL_FOG_COLOR, fogColor);
            float chunkRadius = g_gameState->world.radioVisibleSeguro();
            glFogf(GL_FOG_START, chunkRadius * 0.70f);
            glFogf(GL_FOG_END, chunkRadius * 0.98f);
        }

        // Pasar posición del jugador para near plane culling
        g_aguaAlFinal = (g_gameState->screenState == SCREEN_IN_GAME);
        // ⭐ QUIEN APARTA LA HIERBA ESTE CUADRO: el jugador siempre, y lo que
        // tenga mas cerca (animales, colibries, items).
        // 2026-12-06 (PEDIDO "mejora las fisicas y reacciones con items, jugador
        // y animales"): hasta 16, y LOS MAS CERCANOS (antes, los 8 primeros que
        // salian en la lista, aunque hubiera otro a un paso); la huella dura
        // mas (5 pisadas, se levanta en 4 s, como el pasto de verdad); y
        // corriendo se aparta mas hierba que andando.
        {
            g_tiempoMata = (float)std::fmod(glfwGetTime(), 3600.0);
            g_nEmpujeMata = 0;
            const Vec3 pj = g_gameState->player.position;
            struct Cand { float x, y, z, r, d2; float f[4]; };   // f: la caja (ver g_formaMata)
            static std::vector<Cand> cand;
            cand.clear();
            auto meter = [&](float x, float y, float z, float r) {
                const float dx = x - pj.x, dz = z - pj.z;
                const float d2 = dx * dx + dz * dz;
                if (d2 > 40.0f * 40.0f) return;               // el cesped llega a 40 m
                cand.push_back({ x, y, z, r, d2, { 0, 0, 0, 0 } });
            };
            // ⭐ UNA CAJA GIRADA: centro, medios lados y giro (radianes, el de glRotatef
            // en Y). El radio (para el terreno y para filtrar por anillo) es el que
            // la envuelve. El cesped se aplasta con su silueta (CespedDenso.h).
            auto caja = [&](float x, float yc, float z, float hx, float hy, float hz, float giro) {
                const float dx = x - pj.x, dz = z - pj.z;
                const float d2 = dx * dx + dz * dz;
                if (d2 > 40.0f * 40.0f) return;
                // OPTIMIZACION: el giro va ya como coseno (y el signo del seno en el del medio
                // alto): el shader no calcula cos/sin por vertice y por empuje.
                const float cg = std::cos(giro), sg = std::sin(giro);
                cand.push_back({ x, yc, z, std::sqrt(hx * hx + hz * hz) + 0.05f, d2, { hx, sg < 0.0f ? -hy : hy, hz, cg } });
            };
            {
                // Corriendo, el cuerpo abre mas la hierba (y la huella sale igual).
                static Vec3 antes = pj;
                static double tAntes = glfwGetTime();
                const double ahora = glfwGetTime();
                const float dt = (float)(std::max)(1e-3, ahora - tAntes);
                const float vel = std::sqrt((pj.x - antes.x) * (pj.x - antes.x) +
                                            (pj.z - antes.z) * (pj.z - antes.z)) / dt;
                antes = pj; tAntes = ahora;
                static float velSuave = 0.0f;
                velSuave += ((std::min)(vel, 12.0f) - velSuave) * 0.15f;
                // EL CUERPO, hueso a hueso (esferas, radio negativo: ver CespedDenso.h),
                // si se dibujo hace nada; si no (o sin cuerpo), el cilindro de siempre.
                if (g_nCuerpoEsferas > 0 && glfwGetTime() - g_cuerpoEsferasT < 0.25) {
                    const float extra = 0.012f * velSuave;          // corriendo abre algo mas
                    for (int i = 0; i < g_nCuerpoEsferas; ++i) {
                        const float* s = &g_cuerpoEsferas[i * 4];
                        cand.push_back({ s[0], s[1], s[2], -(s[3] + extra), -1.0f, { 0, 0, 0, 0 } });   // d2 < 0: van primero
                    }
                } else {
                    meter(pj.x, pj.y, pj.z, 0.9f + 0.05f * velSuave);
                }
            }
            // LA HUELLA: por donde paso el jugador la hierba sigue doblada y se
            // levanta sola en ~4 s (el radio del empuje se encoge con la edad).
            {
                constexpr int PISADAS = 5;
                constexpr float VIDA = 4.0f;
                struct Paso { float x, y, z, t, giro; };
                static Paso huella[PISADAS] = {};
                static bool iniciada = false;
                if (!iniciada) { for (Paso& p : huella) p = { 0, -999, 0, -99, 0 }; iniciada = true; }
                static int cabeza = 0;
                const Paso& ult = huella[(cabeza + PISADAS - 1) % PISADAS];
                const float mx = pj.x - ult.x, mz = pj.z - ult.z;
                if (mx * mx + mz * mz > 0.7f * 0.7f) {
                    huella[cabeza] = { pj.x, pj.y, pj.z, g_tiempoMata, std::atan2(mx, mz) };
                    cabeza = (cabeza + 1) % PISADAS;
                }
                for (const Paso& h : huella) {
                    const float edad = g_tiempoMata - h.t;
                    if (edad < 0.0f || edad > VIDA) continue;
                    // Se levanta deprisa al principio y despacio al final.
                    const float k = 1.0f - edad / VIDA;
                    // La huella es la del PASO (dos pies, 0.32 x 0.52), a lo largo de
                    // la marcha; su techo sube con la edad: la hierba se levanta.
                    const float techo = h.y + 0.55f * (1.0f - k * k);
                    caja(h.x, techo + 0.05f, h.z, 0.16f, 0.05f, 0.26f, h.giro);
                }
            }
            if (g_gameState->pecaries)
                for (const auto& a : g_gameState->pecaries->todos()) {
                    // El cuerpo del pecari: su caja (Fauna::HitboxDe), girada como
                    // mira. Bajo la PANZA solo se dobla la hierba alta.
                    const Fauna::HitboxPecari hb = Fauna::HitboxDe(a);
                    const float panza = a.y + 0.45f * hb.alto;
                    caja(a.x, 0.5f * (panza + a.y + hb.alto), a.z, hb.semiAncho, 0.5f * (a.y + hb.alto - panza),
                         hb.semiLargo, a.orientacion);
                }
            for (const auto& c : g_gameState->colibries.aves) meter(c.x, c.y - 0.3f, c.z, 0.5f);
            for (const auto& it : g_gameState->items) {
                // El item, con SU forma (la misma que dibuja): el bloque dejado es un
                // cubo de GROSOR; lo tirado, una pieza plana de su tamano; lo que
                // flota para recogerlo, un cubito.
                const float giro = it.giro * 0.01745329f;
                if (it.tirado && seDejaComoCubo(it.blockType)) {
                    const float h = 0.5f * ItemsTirados::GROSOR;
                    caja(it.position.x, it.position.y + h, it.position.z, h, h, h, giro);
                } else if (it.tirado) {
                    const float e = tamanoDeItemDejado(it.blockType, it.giro);
                    const float mg = esPencaDeMaguey(it.blockType) ? (0.05f * e + 0.01f) : 0.5f * ItemsTirados::GROSOR;
                    caja(it.position.x, it.position.y + mg, it.position.z, 0.2f * e, mg, 0.2f * e, giro);
                } else {
                    caja(it.position.x, it.position.y + 0.14f, it.position.z, 0.14f, 0.14f, 0.14f, giro);
                }
            }
            // ⭐ 2026-12-13: Y LOS BLOQUES QUE CAEN (arena, grava, lo que se suelta).
            // PEDIDO: "que reaccionen al viento y a las entidades, items, bloques
            // sueltos": el pasto, las flores y las hojas 3D se apartan a su paso.
            for (const Fisica::BloqueCayendo& b : g_bloquesCayendo)
                caja(b.x + 0.5f, b.y + 0.5f, b.z + 0.5f, 0.5f, 0.5f, 0.5f, 0.0f);
            // Los mas cercanos primero (el jugador, a distancia 0, siempre entra).
            const size_t n = (std::min)(cand.size(), (size_t)24);
            std::partial_sort(cand.begin(), cand.begin() + n, cand.end(),
                              [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
            for (size_t i = 0; i < n; ++i) {
                float* e = &g_empujeMata[g_nEmpujeMata++ * 4];
                e[0] = cand[i].x; e[1] = cand[i].y; e[2] = cand[i].z; e[3] = cand[i].r;
                for (int k = 0; k < 4; ++k) g_formaMata[i * 4 + k] = cand[i].f[k];
            }
        }
        TiempoGPU::marca(1);
        { MedirTramo m_(T_MUNDO); g_gameState->world.render(g_gameState->player.position); }
        TiempoGPU::marca(6);

        // ⭐ LA NIEBLA TAMBIEN PARA LO QUE NO ES TERRENO.
        //
        // BUG REPORTADO: los pecaris lejanos se veian como siluetas NEGRAS en
        // medio de la niebla. world.render() apaga GL_FOG al terminar (para
        // que no toque el HUD), y los animales, los items, los bloques que
        // caen, las hojas y el cuerpo se dibujan DESPUES, sin niebla: el
        // terreno de su alrededor se fundia en gris y ellos no. Se enciende
        // aqui, con los mismos parametros que acaba de usar el terreno, y se
        // apaga antes del contorno del bloque apuntado y del HUD.
        glEnable(GL_FOG);
        t2 = std::chrono::high_resolution_clock::now();
        render_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
        g_tramoDibujo.empezar();

        // Renderizar selección de bloque (wireframe)
        // ⭐⭐⭐ DESHABILITADO COMPLETAMENTE: Las líneas son molestas
        // ⭐ EL SELECTOR ESTABA APAGADO
        //
        // Este bloque -- el que dibuja el contorno adaptado a la forma, con
        // una sola cara y doble pasada -- vivia dentro de `if (false)`, asi
        // que NUNCA se ejecutaba. El cubo que se veia en el juego lo pintaba
        // otro sitio con el estilo viejo.
        //
        // Al activarlo, el selector pasa a ser el de aqui: la cara mirada,
        // recortada a la caja real del bloque.
        // Desactivado: el selector vive ahora en renderBlockOutline(), que es
        // el que de verdad dibuja el juego. Tener dos pintaba el contorno por
        // duplicado.
        if (false) {
            Vec3 origin = ojoDelJugador(g_gameState->player);
            Vec3 direction = g_gameState->player.getForward();
            RaycastResult result = raycastBlock(g_gameState->world, origin, direction, 5.0f);

            if (result.hit) {
                // Como Minecraft: mostrar wireframe en TODOS los bloques que detecta el raycast
                BlockType blockType = g_gameState->world.getBlock(result.blockPos.x, result.blockPos.y, result.blockPos.z);
                if (blockType != BLOCK_AIR && blockType != BLOCK_WATER) {
                    // Deshabilitar depth test para que las líneas se vean siempre
                    glDisable(GL_DEPTH_TEST);

                    // Deshabilitar culling para ver las líneas desde cualquier ángulo
                    glDisable(GL_CULL_FACE);

                    glPushMatrix();

                    // Posicionar en el bloque seleccionado
                    glTranslatef(result.blockPos.x, result.blockPos.y, result.blockPos.z);

                    // ⭐ EL RESALTADO SE ADAPTA A LA FORMA DEL BLOQUE
                    //
                    // Antes se dibujaba siempre el cubo 0..1, asi que sobre
                    // una capa de 3 px, una penca o un maguey aparecia un
                    // recuadro enorme que no correspondia con lo que se iba
                    // a romper.
                    //
                    // Ahora se pide la caja REAL -- la misma que usa la
                    // colision y el raycast -- y el recuadro se ajusta a
                    // ella. Lo que se resalta es lo que se toca.
                    // ⭐ SE PIDE LA FORMA COMPLETA, CON TODAS SUS PIEZAS
                    //
                    // formaDeBloque() devuelve la lista de cajas del bloque,
                    // sea un cubo, una losa, una planta o una rama con sus
                    // brazos. El selector no sabe -- ni necesita saber -- de
                    // que bloque se trata: dibuja lo que le den.
                    //
                    // Eso es lo que lo hace generico: un bloque nuevo con una
                    // forma nueva se contornea solo, sin tocar este codigo.
                    const BlockType bsel = g_gameState->world.getBlock(
                        result.blockPos.x, result.blockPos.y,
                        result.blockPos.z);

                    // ⭐ CACHE: la forma solo se recalcula si cambia el
                    // bloque mirado o su posicion. Mientras el jugador siga
                    // apuntando a lo mismo, se reutiliza la de antes.
                    static FormaBloque formaCache;
                    static BlockType tipoCache = BLOCK_AIR;
                    static Vec3i posCache(-99999, -99999, -99999);

                    if (bsel != tipoCache ||
                        result.blockPos.x != posCache.x ||
                        result.blockPos.y != posCache.y ||
                        result.blockPos.z != posCache.z) {
                        formaCache = formaDeSeleccion(bsel,
                            [&](int dx, int dy, int dz) {
                                return g_gameState->world.getBlock(
                                    result.blockPos.x + dx,
                                    result.blockPos.y + dy,
                                    result.blockPos.z + dz);
                            },
                            result.blockPos.x, result.blockPos.y,
                            result.blockPos.z);
                        tipoCache = bsel;
                        posCache = result.blockPos;
                    }

                    // Separacion del contorno respecto a la superficie.
                    // Lo justo para que la linea no pelee con la cara del
                    // bloque en el depth buffer, sin que parezca flotando.
                    constexpr float SELECTION_OFFSET = 0.002f;

                    // ⭐ ESTILO DEL SELECTOR: QUE SE ENTIENDA SIEMPRE
                    //
                    // Era gris oscuro al 40% con linea de 1.5 px. Sobre
                    // tierra, piedra o cualquier cosa en sombra se perdia: el
                    // jugador no sabia que estaba apuntando.
                    //
                    // El arreglo no es "subir el brillo" -- un blanco puro se
                    // pierde igual sobre arena o nieve. Se dibuja DOS VECES:
                    //
                    //   1. una linea GRUESA y oscura, que hace de sombra
                    //   2. una linea FINA y clara encima
                    //
                    // Asi el contorno tiene borde propio y se recorta contra
                    // cualquier fondo, claro u oscuro, sin depender del color
                    // que haya detras. Es el mismo truco que usa el texto de
                    // la interfaz para leerse sobre cualquier imagen.
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                    // El contorno se ve a traves de lo que tenga delante: si
                    // se apunta a un bloque medio tapado por una planta, la
                    // seleccion sigue siendo legible.
                    glDisable(GL_DEPTH_TEST);

                    // --- PASADA 1: la sombra ---
                    glColor4f(0.05f, 0.05f, 0.08f, 0.85f);
                    glLineWidth(4.0f);

                    // ⭐ SOLO LA CARA QUE SE ESTA MIRANDO
                    //
                    // Se marca UNA cara: la que el rayo tiene delante, que
                    // sale del normal del impacto. El recuadro queda pegado a
                    // la superficie que se va a picar y no tapa lo de
                    // alrededor.
                    //
                    // Es generico: la cara se recorta contra la pieza que el
                    // rayo toca, asi que se adapta a cualquier forma sin
                    // saber que bloque es.
                    //
                    // Se dibuja en una lambda porque hacen falta DOS pasadas
                    // (sombra gruesa + linea fina) y el contorno es el mismo.
                    auto trazarCara = [&]() {
                        // Con varias piezas, la que da a la cara mirada.
                        int mejor = 0;
                        for (int pz = 1; pz < formaCache.n; ++pz) {
                            const CajaForma& c = formaCache.piezas[pz];
                            const CajaForma& m = formaCache.piezas[mejor];
                            if (result.normal.y > 0 && c.y1 > m.y1) mejor = pz;
                            else if (result.normal.x > 0 && c.x1 > m.x1) mejor = pz;
                            else if (result.normal.x < 0 && c.x0 < m.x0) mejor = pz;
                            else if (result.normal.z > 0 && c.z1 > m.z1) mejor = pz;
                            else if (result.normal.z < 0 && c.z0 < m.z0) mejor = pz;
                            else if (result.normal.y < 0 && c.y0 < m.y0) mejor = pz;
                        }
                        const CajaForma& c = formaCache.piezas[mejor];
                        const float O = SELECTION_OFFSET;
                        const float X0 = c.x0 - O, Y0 = c.y0 - O, Z0 = c.z0 - O;
                        const float X1 = c.x1 + O, Y1 = c.y1 + O, Z1 = c.z1 + O;

                        glBegin(GL_LINE_LOOP);
                        if (result.normal.y > 0) {          // cara de arriba
                            glVertex3f(X0,Y1,Z0); glVertex3f(X1,Y1,Z0);
                            glVertex3f(X1,Y1,Z1); glVertex3f(X0,Y1,Z1);
                        } else if (result.normal.y < 0) {   // cara de abajo
                            glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y0,Z1);
                            glVertex3f(X1,Y0,Z1); glVertex3f(X1,Y0,Z0);
                        } else if (result.normal.x > 0) {   // este
                            glVertex3f(X1,Y0,Z0); glVertex3f(X1,Y0,Z1);
                            glVertex3f(X1,Y1,Z1); glVertex3f(X1,Y1,Z0);
                        } else if (result.normal.x < 0) {   // oeste
                            glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y1,Z0);
                            glVertex3f(X0,Y1,Z1); glVertex3f(X0,Y0,Z1);
                        } else if (result.normal.z > 0) {   // sur
                            glVertex3f(X0,Y0,Z1); glVertex3f(X1,Y0,Z1);
                            glVertex3f(X1,Y1,Z1); glVertex3f(X0,Y1,Z1);
                        } else {                            // norte
                            glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y1,Z0);
                            glVertex3f(X1,Y1,Z0); glVertex3f(X1,Y0,Z0);
                        }
                        glEnd();
                    };

                    // Pasada 1: la sombra (color y grosor ya puestos arriba)
                    trazarCara();

                    // --- PASADA 2: la linea clara, encima ---
                    // Un blanco ligeramente calido: destaca sobre el verde y
                    // el gris del terreno sin parecer un foco.
                    glColor4f(0.98f, 0.98f, 0.92f, 0.95f);
                    glLineWidth(1.6f);
                    trazarCara();

                    glEnable(GL_DEPTH_TEST);
                    glDisable(GL_BLEND);

                    // Renderizar grietas de minado (progreso)
                    if (g_gameState->isMining &&
                        result.blockPos.x == g_gameState->miningBlockPos.x &&
                        result.blockPos.y == g_gameState->miningBlockPos.y &&
                        result.blockPos.z == g_gameState->miningBlockPos.z) {

                        float progress = g_gameState->miningProgress;

                        // Color blanco con transparencia según progreso
                        glColor4f(1.0f, 1.0f, 1.0f, 0.3f + progress * 0.5f);
                        glLineWidth(2.0f);

                        // Las grietas aparecen en la cara que estás mirando
                        // (Las grietas no necesitan adaptarse por cara, se renderizan sobre la cara visible)
                    }

                    glPopMatrix();

                    // Re-habilitar depth test y culling
                    glEnable(GL_DEPTH_TEST);
                    glEnable(GL_CULL_FACE);
                }
            }
        }

        // ⭐ Solo renderizar items y efectos del juego si estamos EN EL JUEGO
        if (g_gameState->screenState == SCREEN_IN_GAME) {

            // ================================================================
            // FAUNA: LAS MANADAS DE PECARI
            // ================================================================
            // Se dibujan ANTES que los items para que un item que caiga sobre
            // un animal se vea por delante.
            //
            // Cada pecari son 10 cajas de color plano (sin textura): tronco en
            // barril, cabeza, hocico estrecho, collar claro, cresta dorsal,
            // cuatro patas y una cola minuscula. La geometria ya viene
            // colocada y orientada desde PecariEntidad.h; aqui solo se pintan
            // cubos.
        g_tramoDibujo.corte(1);
            if (g_gameState->pecaries) {
                // ================================================================
                // RENDER DE MALLA ORGANICA
                // ================================================================
                // Sustituye al dibujado por cajas. El animal ya no es un monton
                // de bloques: es una malla continua con normales suaves.
                //
                // FLUJO (punto 40 del encargo):
                //   simulacion -> prepararDibujo (culling + LOD)
                //              -> lista de instancias
                //              -> una malla COMPARTIDA por (especie,edad,LOD)
                //              -> dibujado
                //
                // MEMORIA: la geometria NO se duplica por animal. Cien pecaries
                // usan las mismas ~20 mallas cacheadas (430 KB en total), y cada
                // instancia solo aporta su transformacion.
                Fauna::CacheMallas& cacheMallas = cacheFauna();
                static std::vector<Fauna::MundoPecaries::InstanciaDibujo> instancias;

                // El radio de dibujo coincide con la distancia de carga de
                // chunks: mas alla no hay mundo que los sostenga, y ademas la
                // niebla ya es opaca.
                const float radioDibujo =
                    Opciones::radioAnimalesChunks(g_opciones) * (float)CHUNK_SIZE;

                // Direccion de la camara, para el culling por angulo.
                //
                // ⭐ ESTE ERA EL BUG DE "LOS PECARIES DESAPARECEN AL MIRARLOS".
                //
                // Aqui se calculaba a mano como (+sin(yaw), +cos(yaw)), pero
                // getForward() usa (-sin(yaw), -cos(yaw)): el motor mira hacia
                // Z NEGATIVO, que es la convencion de OpenGL. O sea que este
                // vector apuntaba justo al REVES que la camara.
                //
                // El efecto era exactamente ese: el culling por angulo
                // descartaba a los que tenias DELANTE y conservaba a los de
                // detras, asi que al girarte hacia una manada desaparecia.
                //
                // La solucion no es cambiar el signo a mano --eso deja otra vez
                // dos formulas que alguien tiene que mantener sincronizadas--
                // sino preguntarle al jugador, que es quien sabe hacia donde
                // mira.
                const Vec3 miradaCam = g_gameState->player.getForward();
                const float dirCamX = miradaCam.x;
                const float dirCamZ = miradaCam.z;

                g_gameState->pecaries->prepararDibujo(
                    instancias, cacheMallas,
                    g_gameState->player.position.x,
                    g_gameState->player.position.z,
                    dirCamX, dirCamZ,
                    radioDibujo);

                if (!instancias.empty()) {
                    glDisable(GL_TEXTURE_2D);   // color por vertice, sin textura
                    glEnable(GL_CULL_FACE);

                    // ⭐ BUFFERS DEL SKINNING, REUTILIZADOS.
                    //
                    // Son static a proposito: la malla deformada se reescribe
                    // entera cada animal y cada frame, asi que reservar
                    // memoria nueva cada vez seria tirar trabajo. Con esto se
                    // reserva una vez y ya.
                    static std::vector<Fauna::VerticeAnimal> vertsDeform;
                    static Fauna::PoseEsqueleto poseEsq;
                    static Fauna::TransHueso transHuesos[Fauna::NUM_HUESOS];

                    // El esqueleto en reposo depende de la ETAPA (una cria
                    // tiene las patas mas cortas), asi que se cachean los
                    // cinco y se reusan.
                    // Y de la ESPECIE (2026-12-17): el de labios blancos es mas
                    // grande, y su malla se doblaria con huesos que no son suyos.
                    static Fauna::EsqueletoReposo esqPorEtapa[2][5];
                    static bool esqListos = false;
                    if (!esqListos) {
                        for (int s = 0; s < 2; ++s)
                        for (int e = 0; e < 5; ++e) {
                            Fauna::ParametrosPecari pe = Fauna::CacheMallas::parametrosDe(
                                Fauna::MundoPecaries::MallaDeEspecie((uint8_t)s));
                            pe = Fauna::Especies::aplicarEdad(pe, e);
                            esqPorEtapa[s][e] = Fauna::EsqueletoDePecari(pe);
                        }
                        esqListos = true;
                    }

                    for (const auto& inst : instancias) {
                        const Fauna::MallaAnimal* malla = inst.malla;
                        if (!malla || malla->indices.empty()) continue;

                        // ============================================
                        // --- LUZ DEL BLOQUE: EL ANIMAL COPIA SU ENTORNO
                        // ============================================
                        // TRES BUGS CORREGIDOS AQUI, y los tres se veian:
                        //
                        // 1. ⭐ SE DIVIDIA ENTRE 15, Y LA ESCALA ES 18.
                        //    getLightAt devuelve 0..18 (ver LightVoxel y
                        //    computeSkylight, que siembra con 18). Dividir
                        //    entre 15 da hasta 1.2, o sea que el animal
                        //    SATURABA a plena luz: a cielo abierto se veia
                        //    lavado y mas brillante que el terreno que pisa,
                        //    que como mucho llega a 1.0.
                        //
                        // 2. ⭐ NO SE APLICABA EL CICLO DIA/NOCHE.
                        //    Falta multiplicar por luzSolar(). Un pecari a la
                        //    intemperie de noche se veia igual de iluminado
                        //    que a mediodia: el unico objeto del mundo al que
                        //    no le anochecia.
                        //
                        // 3. ⭐ MUESTREABA UNA SOLA CELDA -- LA DE SUS PIES.
                        //    Un pecari mide 0.5 m al lomo, pero ocupa casi un
                        //    bloque de largo. Con un solo muestreo, cruzar la
                        //    sombra de un arbol le cambiaba el brillo DE GOLPE
                        //    al pisar la celda siguiente. Ahora se promedia su
                        //    celda con las cuatro de alrededor y la de encima,
                        //    asi que la transicion es gradual: es lo que se
                        //    pidio con "que copie la iluminacion de los
                        //    bloques a su alrededor".
                        const int bx = (int)std::floor(inst.x);
                        const int by = (int)std::floor(inst.y);
                        const int bz = (int)std::floor(inst.z);

                        // El promedio del entorno. Se pesa mas la celda del
                        // animal (x3) que las de alrededor, para que el valor
                        // siga siendo el de DONDE ESTA y las vecinas solo
                        // suavicen la transicion.
                        int suma = g_gameState->world.getLightAt(bx, by, bz) * 3;
                        int peso = 3;
                        static const int ALRED[5][3] = {
                            { 1, 0, 0}, {-1, 0, 0}, { 0, 0, 1}, { 0, 0,-1},
                            { 0, 1, 0}    // la de encima: la que ve el cielo
                        };
                        for (const auto& a : ALRED) {
                            suma += g_gameState->world.getLightAt(
                                bx + a[0], by + a[1], bz + a[2]);
                            ++peso;
                        }
                        const float nivelProm = (float)suma / (float)peso;

                        // 18 es la escala real del motor, la misma que usan el
                        // mesher y los items sueltos. Tenerla escrita igual en
                        // los tres sitios es lo que hace que un animal, un
                        // bloque y un item tirado en el mismo punto se vean
                        // con el mismo brillo.
                        float raw = nivelProm / 18.0f;
                        if (raw > 1.0f) raw = 1.0f;

                        // El ciclo del dia, con la MISMA curva del mesher
                        // (LuzCielo.h): toda la luz es del cielo y de noche
                        // se apaga hasta la de la luna.
                        const float luzHora = brilloDeLuz(raw, luzSolarClima());

                        const float luzAmbiente = 0.18f + 0.82f * luzHora;

                        // Cuanta MAS luz hay, mas marcada es la sombra: con luz
                        // alta el contraste se dispara y solo se ilumina la cara
                        // expuesta.
                        const int arriba = g_gameState->world.getLightAt(bx, by + 1, bz);
                        const int nivel  = g_gameState->world.getLightAt(bx, by, bz);
                        const float intensidad = luzHora;
                        const float gradiente  = (float)(arriba - nivel) / 18.0f;
                        float contraste = 0.30f + 0.55f * intensidad
                                                + 0.30f * (gradiente > 0.0f ? gradiente : 0.0f);
                        if (contraste > 0.92f) contraste = 0.92f;

                        // Direccion de la luz: desde arriba, algo inclinada, para
                        // que el volumen se lea.
                        const float lx = 0.35f, ly = 0.90f, lz = 0.25f;

                        // --- ⭐ ARTICULAR: doblar la malla por sus huesos ---
                        //
                        // Aqui es donde el animal deja de ser una estatua. La
                        // malla cacheada esta en REPOSO y se comparte entre
                        // todos; esto produce la version doblada de ESTE
                        // animal en ESTE instante, en un buffer reutilizado.
                        //
                        // Solo para los cercanos (inst.articulado, LOD 0-1).
                        // Los lejanos se dibujan en reposo, que es lo que se
                        // hacia antes: a esa distancia no se nota y asi una
                        // manada lejana no cuesta mas que antes.
                        const std::vector<Fauna::VerticeAnimal>* verts =
                            &malla->vertices;

                        if (inst.articulado && inst.pesos) {
                            if (inst.libre) {
                                // Muerto: la pose la da el ragdoll.
                                poseEsq = inst.poseLibre;
                            } else {
                                Fauna::PoseDeMarcha(inst.fasePaso, inst.rapidez, poseEsq);

                                // --- ADAPTACION AL TERRENO ---
                                // El suelo bajo cada pata llega ya muestreado y
                                // suavizado desde la simulacion. Aqui solo se
                                // convierte de BLOQUES a METROS (el esqueleto
                                // vive en metros) y se suma a la pose de marcha.
                                Fauna::SueloBajoPatas sp;
                                constexpr float BLOQ_A_M = 0.60f;
                                sp.delanteraIzq = inst.sueloDI * BLOQ_A_M;
                                sp.delanteraDer = inst.sueloDD * BLOQ_A_M;
                                sp.traseraIzq   = inst.sueloTI * BLOQ_A_M;
                                sp.traseraDer   = inst.sueloTD * BLOQ_A_M;
                                Fauna::AplicarTerreno(sp, poseEsq);

                                // La cabeza gira aparte del cuerpo: es lo que
                                // permite que mire a los lados sin girarse entero.
                                poseEsq.giroY[(int)Fauna::HuesoAnimal::CABEZA] =
                                    inst.giroCabezaY;
                                poseEsq.giroX[(int)Fauna::HuesoAnimal::CABEZA] +=
                                    inst.giroCabezaX;
                            }
                            // Boca y ojos (fase 3).
                            Fauna::AplicarGesto(inst.gesto, poseEsq);

                            const int etapaIdx = inst.etapa;
                            Fauna::ResolverPose(
                                esqPorEtapa[inst.especie == 1 ? 1 : 0][(etapaIdx < 0 || etapaIdx > 4) ? 3 : etapaIdx],
                                poseEsq, transHuesos);

                            Fauna::DeformarMalla(*malla, *inst.pesos,
                                                 transHuesos, vertsDeform);
                            Fauna::AnimarParpados(*malla, inst.gesto, transHuesos,
                                                  vertsDeform);
                            // Respirar, la panza y los musculos (fase 4).
                            Fauna::AnimarMusculos(*malla, *inst.pesos, poseEsq,
                                                  transHuesos, inst.dinamica,
                                                  vertsDeform);
                            verts = &vertsDeform;
                        }

                        // --- TRANSFORMACION DE LA INSTANCIA ---
                        // La malla esta en METROS y en espacio local; el mundo va
                        // en BLOQUES de 0.60 m.
                        const float M_A_BLOQ = 1.0f / 0.60f;
                        const float esc = inst.escala * M_A_BLOQ;
                        const float cy = std::cos(inst.orientacion);
                        const float sy = std::sin(inst.orientacion);

                        // ⭐ RED DE SEGURIDAD: el indice tiene que estar dentro.
                        //
                        // Con una malla bien formada esto se cumple por
                        // construccion, asi que la comprobacion no deberia
                        // saltar nunca. Esta aqui porque es el punto EXACTO
                        // donde se materializaba el crash: si `malla` apuntara
                        // a memoria liberada, `indices` traeria basura y esto
                        // leeria una direccion arbitraria.
                        //
                        // La causa esa ya esta cerrada (ver AnimalMallaCache.h),
                        // pero un indice fuera de rango no puede tener como
                        // consecuencia que se cierre el juego: es geometria, y
                        // como mucho debe faltar un triangulo.
                        // Se lee de 'verts', que apunta a la malla en reposo o
                        // a la ya articulada segun el caso. Los INDICES son
                        // siempre los de la malla original: doblar mueve los
                        // vertices, no cambia como se conectan.
                        const size_t nVert = verts->size();

                        // El contraste con el que se sombrea ESTE animal: el del
                        // mundo, o una fraccion si lleva atlas (se fija abajo, al
                        // saber si el atlas cargo; ver ContrasteDibujoPecari).
                        float contrasteDibujo = contraste;
                        // Un vertice, de la malla local al mundo, con su luz.
                        // El cuerpo libre (ragdoll) lleva una rotacion completa.
                        auto emitir = [&](const Fauna::V3& p, const Fauna::V3& n,
                                          float r, float g, float b) {
                            float px, py, pz, nx, ny, nz;
                            if (inst.libre) {
                                const float* R = inst.rot;
                                px = R[0]*p.x + R[1]*p.y + R[2]*p.z;
                                py = R[3]*p.x + R[4]*p.y + R[5]*p.z;
                                pz = R[6]*p.x + R[7]*p.y + R[8]*p.z;
                                nx = R[0]*n.x + R[1]*n.y + R[2]*n.z;
                                ny = R[3]*n.x + R[4]*n.y + R[5]*n.z;
                                nz = R[6]*n.x + R[7]*n.y + R[8]*n.z;
                            } else {
                                px = p.x * cy + p.z * sy;
                                py = p.y;
                                pz = -p.x * sy + p.z * cy;
                                nx = n.x * cy + n.z * sy;
                                ny = n.y;
                                nz = -n.x * sy + n.z * cy;
                            }
                            // --- SOMBREADO ---
                            // GL_LIGHTING esta desactivado en el motor, asi
                            // que la iluminacion se calcula aqui por vertice.
                            // El pipeline fijo interpola el color entre
                            // vertices (Gouraud), y eso es lo que produce la
                            // superficie continua en vez de facetas.
                            float d = nx * lx + ny * ly + nz * lz;
                            if (d < 0.0f) d = 0.0f;
                            const float f = luzAmbiente * (1.0f - contrasteDibujo * (1.0f - d));
                            glColor3f(r * f, g * f, b * f);
                            if (inst.libre)
                                glVertex3f(inst.tx + px * esc, inst.ty + py * esc,
                                           inst.tz + pz * esc);
                            else
                                glVertex3f(inst.x + px * esc, inst.y + py * esc,
                                           inst.z + pz * esc);
                        };

                        // ============================================
                        // --- ⭐ EL ATLAS DE LA LAMINA (2026-12-17) ---
                        // ============================================
                        // PEDIDO: "has que el pecari tenga este texture map". Si la
                        // malla trae UV (CacheMallas + PecariTextura.h) y el atlas de
                        // su especie cargo, el color sale de la textura: el vertice
                        // solo pone la LUZ (blanco por el sombreado) y GL_MODULATE la
                        // multiplica. Sin atlas, el color por vertice de siempre.
                        // Una UV por ESQUINA (no por vertice): la costura de cada
                        // anillo separa la isla dorsal de la ventral sin duplicar
                        // vertices, asi que piel, heridas y musculos no cambian.
                        const GLuint atlasPec = malla->tieneUV() ? texturaPecari(inst.especieAtlas) : 0;
                        const float* uvE = atlasPec ? malla->uvEsquina.data() : nullptr;
                        // ⭐ PEDIDO (2026-12-22): "mejora la calidad" (casi negros).
                        // Con atlas, la sombra del mundo a la mitad: la lamina ya
                        // trae el volumen pintado (PecariTextura.h). Vale para todo
                        // el animal (piel, colmillos, pelo, heridas), asi que sigue
                        // siendo una sola luz. VOXELWORLD_PECARI_CONTRASTE=k la
                        // fraccion (banco A/B; 1 = la de antes).
                        {
                            static const float fraccion = getenv("VOXELWORLD_PECARI_CONTRASTE")
                                ? (float)atof(getenv("VOXELWORLD_PECARI_CONTRASTE"))
                                : Fauna::CONTRASTE_ATLAS_PECARI;
                            contrasteDibujo = Fauna::ContrasteDibujoPecari(contraste, atlasPec != 0, fraccion);
                        }
                        if (atlasPec) {
                            glEnable(GL_TEXTURE_2D);
                            ligarAtlasPecari(atlasPec);
                            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                        }
                        // Los colmillos van al final de los indices y SIN atlas
                        // (marfil por vertice): la lamina no los pinta.
                        const size_t finTex = malla->finAtlas < malla->indices.size()
                                            ? malla->finAtlas : malla->indices.size();
                        bool texturaPuesta = (uvE != nullptr);
                        glBegin(GL_TRIANGLES);
                        for (size_t t = 0; t + 2 < malla->indices.size(); t += 3) {
                            if (texturaPuesta && t >= finTex) {
                                glEnd();
                                glDisable(GL_TEXTURE_2D);
                                texturaPuesta = false;
                                glBegin(GL_TRIANGLES);
                            }
                            if (malla->indices[t]     >= nVert ||
                                malla->indices[t + 1] >= nVert ||
                                malla->indices[t + 2] >= nVert) continue;
                            for (int k = 0; k < 3; ++k) {
                                const Fauna::VerticeAnimal& v =
                                    (*verts)[malla->indices[t + k]];
                                if (texturaPuesta) {
                                    glTexCoord2f(uvE[(t + k) * 2], uvE[(t + k) * 2 + 1]);
                                    emitir(v.pos, v.normal, Fauna::GANANCIA_ATLAS_PECARI,
                                           Fauna::GANANCIA_ATLAS_PECARI, Fauna::GANANCIA_ATLAS_PECARI);
                                } else {
                                    emitir(v.pos, v.normal, v.r, v.g, v.b);
                                }
                            }
                        }
                        glEnd();
                        // El pelo vuelve a tomar el color del atlas.
                        if (atlasPec && !texturaPuesta) glEnable(GL_TEXTURE_2D);

                        // ============================================
                        // --- EL PELO (fase 5) ---
                        // ============================================
                        // Lineas desde la piel ya deformada. Solo de muy cerca
                        // y con DETALLE en ALTO: es lo mas caro del animal.
                        if (inst.lod == 0 && g_opciones[Opciones::DETALLE] == 2) {
                            const float tv = (float)g_relojMundo;
                            // Una brisa que cambia despacio, del mundo al
                            // espacio del animal.
                            const float vwx = std::sin(tv * 0.21f) * 0.8f;
                            const float vwz = std::cos(tv * 0.13f) * 0.6f;
                            Fauna::EntornoPelo ent;
                            ent.erizado = inst.erizado;
                            ent.rapidez = inst.dinamica.rapidez;
                            ent.panza = inst.dinamica.panza;
                            ent.tiempo = tv;
                            if (inst.libre) {
                                const float* R = inst.rot;
                                ent.vientoX = R[0] * vwx + R[6] * vwz;
                                ent.vientoZ = R[2] * vwx + R[8] * vwz;
                            } else {
                                ent.vientoX = vwx * cy - vwz * sy;
                                ent.vientoZ = vwx * sy + vwz * cy;
                            }
                            glLineWidth(1.3f);
                            glBegin(GL_LINES);
                            // Con atlas, cada cerda toma el color pintado donde nace
                            // (la UV de su vertice): se conserva el volumen del pelo,
                            // coloreado por la lamina.
                            const float* uvV = (atlasPec && malla->uvVertice.size() == (size_t)nVert * 2)
                                             ? malla->uvVertice.data() : nullptr;
                            for (const Fauna::Cerda& c : Fauna::CerdasDe(*malla)) {
                                if (c.vert >= nVert) continue;
                                const Fauna::VerticeAnimal& b = (*verts)[c.vert];
                                const Fauna::V3 punta = Fauna::PuntaCerda(c, b, ent);
                                if (uvV) {
                                    glTexCoord2f(uvV[c.vert * 2], uvV[c.vert * 2 + 1]);
                                    { const float gb = 0.80f * Fauna::GANANCIA_ATLAS_PECARI, gp = 0.62f * Fauna::GANANCIA_ATLAS_PECARI;
                                      emitir(b.pos, b.normal, gb, gb, gb);
                                      emitir(punta, b.normal, gp, gp, gp); }
                                    continue;
                                }
                                emitir(b.pos, b.normal, b.r * 0.80f, b.g * 0.80f, b.b * 0.80f);
                                emitir(punta, b.normal, b.r * 0.55f, b.g * 0.55f, b.b * 0.55f);
                            }
                            glEnd();
                        }

                        // ============================================
                        // --- LAS HERIDAS (fase 2: calcomanias) ---
                        // ============================================
                        // Cada una se rehace con los vertices YA deformados,
                        // asi que sigue a los huesos. Solo de cerca: a partir
                        // de LOD 2 son un par de pixeles.
                        if (inst.heridas && !inst.heridas->empty() && inst.lod <= 1) {
                            glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT |
                                         GL_POLYGON_BIT | GL_COLOR_BUFFER_BIT |
                                         GL_TEXTURE_BIT);
                            glEnable(GL_TEXTURE_2D);
                            glBindTexture(GL_TEXTURE_2D, texturaHerida());
                            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
                            glEnable(GL_BLEND);
                            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                            glDisable(GL_ALPHA_TEST);
                            glDepthMask(GL_FALSE);
                            // Como polygonOffset en la pagina: un pelo por
                            // delante de la piel, para que no parpadee.
                            glEnable(GL_POLYGON_OFFSET_FILL);
                            glPolygonOffset(-1.0f, -4.0f);
                            glBegin(GL_TRIANGLES);
                            for (const Fauna::Herida& h : *inst.heridas) {
                                for (const Fauna::PuntoCalca& q :
                                         Fauna::GeometriaHerida(*malla, h)) {
                                    if (q.a >= nVert || q.b >= nVert || q.c >= nVert) continue;
                                    const Fauna::VerticeAnimal& A = (*verts)[q.a];
                                    const Fauna::VerticeAnimal& B = (*verts)[q.b];
                                    const Fauna::VerticeAnimal& C = (*verts)[q.c];
                                    const float wa = 1.0f - q.wb - q.wc;
                                    const Fauna::V3 p(A.pos.x*wa + B.pos.x*q.wb + C.pos.x*q.wc,
                                                      A.pos.y*wa + B.pos.y*q.wb + C.pos.y*q.wc,
                                                      A.pos.z*wa + B.pos.z*q.wb + C.pos.z*q.wc);
                                    const Fauna::V3 n(A.normal.x*wa + B.normal.x*q.wb + C.normal.x*q.wc,
                                                      A.normal.y*wa + B.normal.y*q.wb + C.normal.y*q.wc,
                                                      A.normal.z*wa + B.normal.z*q.wb + C.normal.z*q.wc);
                                    glTexCoord2f(q.u, q.v);
                                    emitir(p, n, 1.0f, 1.0f, 1.0f);
                                }
                            }
                            glEnd();
                            glPopAttrib();
                            glDepthMask(GL_TRUE);
                            glDisable(GL_TEXTURE_2D);   // el cuerpo va sin textura
                        }
                        // Lo que viene despues del pecari se dibuja como estaba.
                        if (atlasPec) glDisable(GL_TEXTURE_2D);
                    }

                    glColor3f(1.0f, 1.0f, 1.0f);
                    g_gameState->pecaries->confirmarLOD(instancias);
                }
            }
            // ⭐ Aqui habia un '}' de mas.
            //
            // Venia emparejado con un 'if (g_gameState->pecaries)' que estaba
            // ESCRITO DOS VECES unas lineas mas arriba. Los dos errores se
            // cancelaban entre si, asi que el archivo cuadraba de llaves y el
            // problema no se veia -- salvo que el bloque del Profiler quedaba
            // fuera de SCREEN_IN_GAME, donde deltaTime no existe.
            //
            // Al quitar el 'if' duplicado hubo que quitar tambien este cierre:
            // arreglar solo uno de los dos deja el archivo peor que antes.

            // ================================================================
            // ⭐ LOS COLIBRIES (fauna/Colibri.h)
            // ================================================================
            // Cada especie de la TABLA trae sus mallas OBJ por pose y un atlas
            // por sexo (resourcepacks/Modelos/Animales/<carpeta>/); se cargan
            // la primera vez que aparece un ave de esa especie. Alas y cola son
            // tarjetas de doble cara con prueba de alfa, asi que va sin
            // descarte de caras. Cientos de triangulos y como mucho 8 en el
            // mundo: modo inmediato sobra.
            //
            // ANIMACION (2026-12-17, fauna/ColibriAnim.h). Cada malla se dibuja con
            // una matriz global (cabeceo, alabeo, plumaje; la de OpenGL) y, de cerca,
            // una relativa por pieza (cabeza, cola, patas) que solo pagan sus
            // vertices. Las alas de las especies con BORRON baten de verdad: dos
            // tarjetas (la isla del ala del atlas) en 2-3 copias a lo largo del
            // obturador, encima del abanico.
            //
            // ALETEO. El generico alterna sus mallas de estacionario y
            // direccional a 12 Hz visuales (la cifra de su modelo). Las especies
            // con Aleteo::BORRON (PEDIDO 2026-12-15, el garganta rubi: MEDIDO
            // 55-75 Hz, que a 60-120 FPS no se pueden dibujar) traen en la malla
            // un abanico translucido: se dibuja al final, con mezcla y sin
            // escribir profundidad.
            //
            // LUZ E IRIDISCENCIA (solo especies con normales/pesos): Lambert
            // con el sol, y la gorguera y el dorso con su color de la tabla
            // entre `sombra` y `sol` segun el reflejo N.H (H entre el sol y la
            // camara). PEDIDO: la garguera "a contraluz o sin sol directo puede
            // verse negra". Por vertice en CPU: ~2.000 vertices por ave.
            if (!g_gameState->colibries.aves.empty() || !g_gameState->colibries.nidos.empty() ||
                !g_gameState->colibries.cadaveres.empty()) {
                struct RecursosColibri {
                    Colibries::Malla mallas[Colibries::N_POSES];
                    Colibries::Rig rigs[Colibries::N_POSES];   // piezas y pivotes (ColibriAnim.h)
                    Colibries::CartaAla carta[2];              // el ala abierta que bate (isla del atlas)
                    bool alas = false;                         // hay tarjetas de ala para animar
                    GLuint tex[2] = { 0, 0 };   // atlas del macho y de la hembra
                    int estado = 0;             // 0 sin intentar, 1 listo, -1 falta
                    // El nido (2026-12-17): la taza y sus 2 huevos (separados por triangulo).
                    Colibries::Malla nido;
                    std::vector<uint8_t> tagNido;
                    float huevoC[2][3] = {};
                    bool huevosNido = false;
                    float medioAncho = 0.05f;   // de la malla de torpor: lo que sube tumbada de lado
                    // ⭐ FPS (2026-12-22): cada pose, tal cual, en un VBO con sus
                    // triangulos ORDENADOS POR PIEZA (ini[pz]..ini[pz+1], en vertices):
                    // el ave de lejos se dibuja con 1-3 glDrawArrays, sin pasar sus
                    // ~2.700 vertices por la CPU cada cuadro. 0 = sin VBO (como antes).
                    // El tramo N_PIEZAS es el de los triangulos marcados de borron en el OBJ
                    // (M.borron): el pase opaco nunca los dibuja, sea cual sea su pieza.
                    GLuint vbo[Colibries::N_POSES] = {};
                    uint32_t ini[Colibries::N_POSES][Colibries::N_PIEZAS + 2] = {};
                };
                static std::vector<RecursosColibri> recursos;
                if (recursos.size() < (size_t)Colibries::numEspecies()) recursos.resize((size_t)Colibries::numEspecies());
                // ⭐ FPS (2026-12-22): la especie se lee en el hilo de fondo
                // (g_cargaColibries, ColibriCarga.h); aqui solo se recogen sus datos
                // y se crean sus dos texturas. Mientras no esta lista, estado 0: el
                // ave no se dibuja ESE cuadro (y su especie pasa la primera de la
                // cola), en vez de parar el juego (MEDIDO: 167-674 ms).
                auto preparar = [&](int id) -> RecursosColibri& {
                    RecursosColibri& R = recursos[(size_t)id];
                    if (R.estado != 0) return R;
                    const Colibries::Especie& E = Colibries::especieDe(id);
                    const auto t0 = std::chrono::steady_clock::now();
                    Colibries::DatosEspecie sinc;
                    Colibries::DatosEspecie* D = nullptr;
                    if (colibriCargaSincrona()) {
                        cargarDatosColibri(id, sinc);     // como antes: todo aqui (A/B)
                        D = &sinc;
                    } else {
                        iniciarPrecargaColibries();       // (si el mundo no la arranco)
                        D = g_cargaColibries.datos(id);
                        if (!D) { g_cargaColibries.priorizar(id); return R; }
                    }
                    for (int i = 0; i < Colibries::N_POSES; ++i) {
                        R.mallas[i] = std::move(D->mallas[i]);
                        R.rigs[i] = std::move(D->rigs[i]);
                    }
                    R.carta[0] = D->carta[0]; R.carta[1] = D->carta[1];
                    R.alas = D->alas;
                    R.nido = std::move(D->nido);
                    R.tagNido = std::move(D->tagNido);
                    std::memcpy(R.huevoC, D->huevoC, sizeof(R.huevoC));
                    R.huevosNido = D->huevosNido;
                    R.medioAncho = D->medioAncho;
                    const Colibries::ImagenRGBA& A0 = D->atlas[0];
                    const Colibries::ImagenRGBA& A1 = D->mismoAtlas ? D->atlas[0] : D->atlas[1];
                    R.tex[0] = A0.ok() ? subirAtlasColibri(A0.px.data(), A0.w, A0.h) : 0;
                    R.tex[1] = D->mismoAtlas ? R.tex[0] : (A1.ok() ? subirAtlasColibri(A1.px.data(), A1.w, A1.h) : 0);
                    // Los pixeles ya estan en la GPU: fuera de la RAM.
                    for (Colibries::ImagenRGBA& im : D->atlas) std::vector<unsigned char>().swap(im.px);
                    R.estado = (D->mallasOk && R.tex[0] && R.tex[1]) ? 1 : -1;
                    // El VBO de cada pose (ver RecursosColibri::vbo).
                    if (R.estado == 1 && glGenBuffers && glBindBuffer && glBufferData && !colibriInmediato()) {
                        std::vector<float> buf;
                        for (int i = 0; i < Colibries::N_POSES; ++i) {
                            // Por tramos (su pieza; el borron aparte): Colibries::ordenarPorTramo.
                            if (!Colibries::ordenarPorTramo(R.mallas[i], R.rigs[i], buf, R.ini[i])) continue;
                            glGenBuffers(1, &R.vbo[i]);
                            glBindBuffer(GL_ARRAY_BUFFER, R.vbo[i]);
                            glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(buf.size() * sizeof(float)), buf.data(), GL_STATIC_DRAW);
                        }
                        glBindBuffer(GL_ARRAY_BUFFER, 0);
                    }
                    const double msAqui = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                    std::cout << "[COLIBRI] " << E.id << ": mallas " << (D->mallasOk ? "cargadas" : "FALTAN")
                              << " (" << R.mallas[0].triangulos() << " triangulos), rig " << (D->hayIslas ? "por islas" : "por posicion")
                              << ", alas " << (R.alas ? "animadas" : "fijas")
                              << " | MEDIDO: disco+CPU " << D->msCpu << " ms " << (colibriCargaSincrona() ? "(en el dibujo)" : "(hilo de fondo)")
                              << ", en el dibujo " << msAqui << " ms" << std::endl;
                    return R;
                };
                glEnable(GL_TEXTURE_2D);
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER, 0.5f);
                glDisable(GL_CULL_FACE);
                const float sol = luzSolarClima();
                float solX, solY, solZ;
                Colibries::direccionDelSol((float)horaDelMundo(), solX, solY, solZ);
                const Vec3 camC = ojoDeLaCapsula(g_gameState->player);
                const float tAleteo = (float)glfwGetTime();
                struct Borron { const Colibries::Ave* a; const RecursosColibri* R; Colibries::PoseDibujo D; GLuint tex; float f, escala, d; };
                static std::vector<Borron> borrones;
                borrones.clear();
                // MEDIDO (FPS 2026-12-22): la CPU del dibujo de las aves (sin el borron), cada 300 cuadros en el log.
                const auto tAvesIni = std::chrono::steady_clock::now();
                int avesVbo = 0;
                for (const Colibries::Ave& a : g_gameState->colibries.aves) {
                    RecursosColibri& R = preparar(a.especie);
                    if (R.estado != 1) continue;
                    const Colibries::Especie& E = Colibries::especieDe(a.especie);
                    const Colibries::Aspecto& A = Colibries::aspectoDe(E, a.macho);
                    const Colibries::Animacion& an = a.anim;
                    // La malla la elige la animacion (con histeresis en vuelo).
                    int pose = an.iniciada ? (int)an.pose : (int)Colibries::poseDe(a.estado);
                    const bool vuela = pose == Colibries::P_ESTACIONARIO || pose == Colibries::P_DIRECCIONAL;
                    if (vuela && E.aleteo == Colibries::Aleteo::ALTERNA_MALLAS) {
                        // medio ciclo en cada malla de vuelo
                        const int medio = (int)((tAleteo + a.fase) * 2.0f * E.aleteoVisualHz) & 1;
                        pose = medio ? Colibries::P_ESTACIONARIO : Colibries::P_DIRECCIONAL;
                    }
                    const Colibries::Malla& M = R.mallas[pose];
                    if (M.v.empty()) continue;
                    const Colibries::Rig& RG = R.rigs[pose];
                    Colibries::PoseDibujo D;
                    Colibries::prepararDibujo(a, E, pose, R.rigs, R.alas, D);
                    const float yawD = an.iniciada ? an.yawDibujo : a.yaw;
                    const int lx = (int)std::floor(a.x), ly = (int)std::floor(a.y), lz = (int)std::floor(a.z);
                    const float luz = (float)g_gameState->world.getLightAt(lx, ly, lz) / 15.0f;
                    const float f = (std::min)(1.0f, 0.18f + 0.82f * luz * (0.25f + 0.75f * sol));
                    const GLuint tex = R.tex[a.macho ? 0 : 1];
                    glBindTexture(GL_TEXTURE_2D, tex);
                    if (g_textureManager) g_textureManager->invalidateBindCache(tex);
                    glPushMatrix();
                    glTranslatef(a.x, a.y, a.z);
                    glRotatef(yawD * 57.29578f, 0.0f, 1.0f, 0.0f);
                    // Los volantones, algo menores (escalaEdad).
                    const float escAve = A.escala * g_gameState->colibries.escalaEdad(a);
                    if (escAve != 1.0f) glScalef(escAve, escAve, escAve);
                    // La matriz GLOBAL de la animacion (cabeceo, alabeo, plumaje, pico
                    // en la flor): la aplica OpenGL; los vertices del cuerpo no se tocan.
                    float g16[16];
                    D.G.aGL(g16);
                    glMultMatrixf(g16);
                    const size_t nTri = M.triangulos();
                    // Luz, iridiscencia y piezas solo de cerca: a mas de 12 bloques el ave
                    // mide unos pocos pixeles y el color plano y el cuerpo rigido bastan.
                    const float dcx = camC.x - a.x, dcy = camC.y - a.y, dcz = camC.z - a.z;
                    const float d2 = dcx * dcx + dcy * dcy + dcz * dcz;
                    const bool cerca = d2 < 12.0f * 12.0f;
                    const bool porVertice = cerca && !M.n.empty() && (E.sombreado || A.gorguera.activa || A.dorso.activa);
                    // De cerca, la malla POSADA (cabeza, cola y patas con su matriz y su
                    // peso; la gorguera desplegada): posarMalla transforma una vez cada
                    // vertice unico que se mueve. De lejos, la malla tal cual.
                    static std::vector<float> posC, norC, tmpC;
                    const bool posada = cerca && RG.base.size() == nTri * 9;
                    if (posada) Colibries::posarMalla(M, RG, D, posC, porVertice ? &norC : nullptr, tmpC);
                    // nr: su normal (se cambia por la posada), o nullptr.
                    auto posar = [&](size_t iv, float* p, float* nr) {
                        const float* s = posada ? &posC[iv * 3] : &M.v[iv * 5];
                        p[0] = s[0]; p[1] = s[1]; p[2] = s[2];
                        if (nr && posada && porVertice && norC.size() == nTri * 9) { nr[0] = norC[iv * 3]; nr[1] = norC[iv * 3 + 1]; nr[2] = norC[iv * 3 + 2]; }
                    };
                    auto oculto = [&](size_t t) {
                        return (!M.borron.empty() && M.borron[t]) || (t < RG.pieza.size() && D.ocultar[RG.pieza[t]]);
                    };
                    if (!porVertice && !posada && R.vbo[pose] != 0) {
                        ++avesVbo;
                        // ⭐ FPS (2026-12-22): de lejos, la malla quieta desde su VBO. La
                        // misma imagen que el glBegin de abajo: el mismo color plano y los
                        // mismos triangulos (los de las piezas que no se ocultan, sin los
                        // marcados de borron: ese abanico translucido va despues con mezcla).
                        const float fp = E.sombreado ? f * 0.82f : f;
                        glColor4f(fp, fp, fp, 1.0f);
                        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
                        glBindBuffer(GL_ARRAY_BUFFER, R.vbo[pose]);
                        if (Render::pglDisableVertexAttribArray)
                            for (GLuint at = 0; at < 4; ++at) Render::pglDisableVertexAttribArray(at);
                        glDisableClientState(GL_COLOR_ARRAY);
                        glDisableClientState(GL_NORMAL_ARRAY);
                        glEnableClientState(GL_VERTEX_ARRAY);
                        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                        glVertexPointer(3, GL_FLOAT, 5 * sizeof(float), (const void*)0);
                        glTexCoordPointer(2, GL_FLOAT, 5 * sizeof(float), (const void*)(3 * sizeof(float)));
                        // Una llamada por grupo de tramos visibles seguidos (Colibries::tramosVisibles).
                        Colibries::tramosVisibles(R.ini[pose], D.ocultar, [](int primero, int cuantos) { glDrawArrays(GL_TRIANGLES, primero, cuantos); });
                        glBindBuffer(GL_ARRAY_BUFFER, 0);
                        glPopClientAttrib();
                    } else if (!porVertice) {
                        const float fp = E.sombreado ? f * 0.82f : f;   // 0,82: el sombreado medio de cerca
                        glColor4f(fp, fp, fp, 1.0f);
                        glBegin(GL_TRIANGLES);
                        for (size_t t = 0; t < nTri; ++t) {
                            if (oculto(t)) continue;
                            for (size_t q = 0; q < 3; ++q) {
                                const size_t iv = t * 3 + q;
                                float p[3]; posar(iv, p, nullptr);
                                glTexCoord2f(M.v[iv * 5 + 3], M.v[iv * 5 + 4]);
                                glVertex3f(p[0], p[1], p[2]);
                            }
                        }
                        glEnd();
                    } else {
                        // Sol y vista al marco de la MALLA: deshacer el yaw y el giro de la animacion.
                        const float cy = std::cos(yawD), sy = std::sin(yawD);
                        auto aLocal = [&](float x, float y, float z, float* o) {
                            const float yx = x * cy - z * sy, yy = y, yz = x * sy + z * cy;
                            const float* r = D.rot.m;   // giro^-1 = traspuesta
                            o[0] = r[0] * yx + r[4] * yy + r[8] * yz;
                            o[1] = r[1] * yx + r[5] * yy + r[9] * yz;
                            o[2] = r[2] * yx + r[6] * yy + r[10] * yz;
                        };
                        float L[3], V[3], H[3];
                        aLocal(solX, solY, solZ, L);
                        float vx = camC.x - a.x, vy = camC.y - a.y, vz = camC.z - a.z;
                        const float vl = std::sqrt(vx * vx + vy * vy + vz * vz) + 1e-6f;
                        aLocal(vx / vl, vy / vl, vz / vl, V);
                        for (int e = 0; e < 3; ++e) H[e] = L[e] + V[e];
                        const float hl = std::sqrt(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]) + 1e-6f;
                        for (int e = 0; e < 3; ++e) H[e] /= hl;
                        // Sol DIRECTO: de dia, sobre el horizonte y con el ave a la luz del cielo.
                        const float directo = (solY > 0.02f ? 1.0f : 0.0f) * (std::min)(1.0f, sol) *
                                              (std::max)(0.0f, (std::min)(1.0f, (luz - 0.55f) / 0.35f));
                        glBegin(GL_TRIANGLES);
                        for (size_t t = 0; t < nTri; ++t) {
                            if (oculto(t)) continue;
                            for (size_t q = 0; q < 3; ++q) {
                                const size_t iv = t * 3 + q, k = iv * 5;
                                float n[3] = { M.n[iv * 3], M.n[iv * 3 + 1], M.n[iv * 3 + 2] };
                                float p[3]; posar(iv, p, n);
                                float c[3] = { f, f, f };
                                if (E.sombreado) {
                                    const float ndl = std::fabs(n[0] * L[0] + n[1] * L[1] + n[2] * L[2]);
                                    const float sh = 0.82f + ((0.56f + 0.58f * ndl) - 0.82f) * directo;
                                    for (int e = 0; e < 3; ++e) c[e] *= sh;
                                }
                                const float wg = M.w[iv * 2], wd = M.w[iv * 2 + 1];
                                if ((A.gorguera.activa && wg > 0.0f) || (A.dorso.activa && wd > 0.0f)) {
                                    const float s = (std::max)(0.0f, n[0] * H[0] + n[1] * H[1] + n[2] * H[2]);
                                    for (int z = 0; z < 2; ++z) {
                                        const Colibries::Iridiscencia& I = z == 0 ? A.gorguera : A.dorso;
                                        const float w = z == 0 ? wg : wd;
                                        if (!I.activa || w <= 0.0f) continue;
                                        const float brillo = Colibries::potencia(s, I.exponente) * directo;
                                        for (int e = 0; e < 3; ++e) {
                                            const float m = I.sombra[e] + (I.sol[e] - I.sombra[e]) * brillo;
                                            c[e] *= 1.0f + w * (m - 1.0f);
                                        }
                                    }
                                }
                                glColor4f((std::min)(1.0f, c[0]), (std::min)(1.0f, c[1]), (std::min)(1.0f, c[2]), 1.0f);
                                glTexCoord2f(M.v[k + 3], M.v[k + 4]);
                                glVertex3f(p[0], p[1], p[2]);
                            }
                        }
                        glEnd();
                    }
                    // Las patas al despegar y al aterrizar: las de la malla posada, que
                    // se recogen hacia atras (las mallas de vuelo no las traen).
                    if (cerca && D.patasPrestadas) {
                        const Colibries::Malla& MP = R.mallas[Colibries::P_PERCHADO];
                        const Colibries::Rig& RP = R.rigs[Colibries::P_PERCHADO];
                        glColor4f(f * 0.82f, f * 0.82f, f * 0.82f, 1.0f);
                        glBegin(GL_TRIANGLES);
                        for (size_t t = 0; t < MP.triangulos(); ++t) {
                            if (RP.pieza[t] != Colibries::PZ_PATAS) continue;
                            for (size_t q = 0; q < 3; ++q) {
                                const float* v = &MP.v[(t * 3 + q) * 5];
                                float p[3]; D.relPatas.aplicar(v, p);
                                glTexCoord2f(v[3], v[4]);
                                glVertex3f(p[0], p[1], p[2]);
                            }
                        }
                        glEnd();
                    }
                    // El ala que se estira (posado): la tarjeta abierta en lugar de la plegada.
                    if (cerca && D.ladoEstira >= 0 && R.alas) {
                        float q[20];
                        Colibries::alaEstirada(RG, R.carta[D.ladoEstira], D, D.ladoEstira, q);
                        glColor4f(f * 0.82f, f * 0.82f, f * 0.82f, 1.0f);
                        glBegin(GL_TRIANGLES);
                        static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
                        for (int i : idx) { glTexCoord2f(q[i * 5 + 3], q[i * 5 + 4]); glVertex3f(q[i * 5], q[i * 5 + 1], q[i * 5 + 2]); }
                        glEnd();
                    }
                    glPopMatrix();
                    if (vuela && E.aleteo == Colibries::Aleteo::BORRON) borrones.push_back({ &a, &R, D, tex, f, escAve, std::sqrt(d2) });
                }
                // ⭐ NIDOS Y CADAVERES (2026-12-17, PEDIDO: "que puedan dormir, morir y
                // tener cadaveres y reproducirse"). El nido: la taza de la especie, que
                // crece mientras la hembra la construye, con 0, 1 o 2 huevos; los pollos,
                // la malla de torpor pequena y oscura (piel desnuda al nacer) que crece y
                // aclara hasta volar (ESTIMADO). El cadaver: la de torpor, de lado.
                {
                    Colibries::Mundo& CM = g_gameState->colibries;
                    auto luzEn = [&](float x, float y, float z) {
                        const float l = (float)g_gameState->world.getLightAt((int)std::floor(x), (int)std::floor(y), (int)std::floor(z)) / 15.0f;
                        return (std::min)(1.0f, 0.18f + 0.82f * l * (0.25f + 0.75f * sol));
                    };
                    auto lejosCam = [&](float x, float y, float z) {
                        const float dx = camC.x - x, dy = camC.y - y, dz = camC.z - z;
                        return dx * dx + dy * dy + dz * dz > 64.0f * 64.0f;
                    };
                    auto emitir = [](const Colibries::Malla& M, const std::vector<uint8_t>* tag, int quiero) {
                        glBegin(GL_TRIANGLES);
                        for (size_t t = 0; t < M.triangulos(); ++t) {
                            if (!M.borron.empty() && M.borron[t]) continue;
                            if (tag && t < tag->size() && (int)(*tag)[t] != quiero) continue;
                            for (size_t k = t * 15; k < t * 15 + 15; k += 5) { glTexCoord2f(M.v[k + 3], M.v[k + 4]); glVertex3f(M.v[k], M.v[k + 1], M.v[k + 2]); }
                        }
                        glEnd();
                    };
                    auto atar = [](GLuint t) { glBindTexture(GL_TEXTURE_2D, t); if (g_textureManager) g_textureManager->invalidateBindCache(t); };
                    for (const Colibries::Nido& n : CM.nidos) {
                        if (lejosCam(n.x, n.y, n.z)) continue;
                        RecursosColibri& R = preparar(n.especie);
                        if (R.estado != 1 || R.nido.v.empty()) continue;
                        const float f = luzEn(n.x, n.y + 0.2f, n.z);
                        const float u = n.durEtapa > 0 ? (float)(std::min)(1.0, (std::max)(0.0, (CM.dias - n.tEtapa) / n.durEtapa)) : 1.0f;
                        const float crece = n.etapa == Colibries::N_CONSTRUYENDO ? 0.35f + 0.65f * u : 1.0f;
                        atar(R.tex[0]);
                        glColor4f(f, f, f, 1.0f);
                        glPushMatrix();
                        glTranslatef(n.x, n.y, n.z);
                        glRotatef(n.giro * 57.29578f, 0.0f, 1.0f, 0.0f);
                        glPushMatrix();
                        glScalef(crece, crece, crece);
                        emitir(R.nido, R.huevosNido ? &R.tagNido : nullptr, 0);
                        glPopMatrix();
                        if (R.huevosNido && n.huevos >= 1) emitir(R.nido, &R.tagNido, 1);
                        if (R.huevosNido && n.huevos >= 2) emitir(R.nido, &R.tagNido, 2);
                        if (n.pollos > 0) {
                            const Colibries::Malla& MT = R.mallas[Colibries::P_TORPOR];
                            const float e = 0.35f + 0.5f * u;
                            const float fc = f * (0.55f + 0.45f * u);
                            atar(R.tex[1]);
                            glColor4f(fc, fc, fc, 1.0f);
                            for (int k = 0; k < n.pollos && k < 2; ++k) {
                                const float* c = R.huevoC[k];
                                glPushMatrix();
                                glTranslatef(c[0], c[1] * 0.6f, c[2]);
                                glRotatef(k ? 200.0f : 20.0f, 0.0f, 1.0f, 0.0f);
                                glScalef(e, e, e);
                                emitir(MT, nullptr, 0);
                                glPopMatrix();
                            }
                        }
                        glPopMatrix();
                    }
                    for (const Colibries::Cadaver& c : CM.cadaveres) {
                        if (lejosCam(c.x, c.y, c.z)) continue;
                        RecursosColibri& R = preparar(c.especie);
                        if (R.estado != 1) continue;
                        const Colibries::Aspecto& A = Colibries::aspectoDe(Colibries::especieDe(c.especie), c.macho);
                        const float e = A.escala * (c.joven ? 0.92f : 1.0f);
                        const float f = luzEn(c.x, c.y + 0.2f, c.z) * 0.9f;
                        atar(R.tex[c.macho ? 0 : 1]);
                        glColor4f(f, f, f, 1.0f);
                        glPushMatrix();
                        glTranslatef(c.x, c.y + R.medioAncho * e, c.z);
                        glRotatef(c.yaw * 57.29578f, 0.0f, 1.0f, 0.0f);
                        glRotatef(90.0f, 0.0f, 0.0f, 1.0f);     // de lado
                        glScalef(e, e, e);
                        emitir(R.mallas[Colibries::P_TORPOR], nullptr, 0);
                        glPopMatrix();
                    }
                }
                // Las alas que baten: el abanico de la malla (translucido) y, de cerca,
                // 2-3 copias de cada ala a lo largo del obturador (ColibriAnim.h).
                {
                    static double usAves = 0.0; static long long avesSum = 0, vboSum = 0; static int cuadrosAves = 0;
                    usAves += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - tAvesIni).count();
                    avesSum += (long long)g_gameState->colibries.aves.size(); vboSum += avesVbo;
                    if (++cuadrosAves == 300) {
                        std::cout << "[COLIBRI] MEDIDO: dibujo " << usAves / 300.0 << " us/cuadro con " << avesSum / 300
                                  << " aves (" << vboSum / 300 << " de lejos desde su VBO)" << std::endl;
                        usAves = 0.0; avesSum = vboSum = 0; cuadrosAves = 0;
                    }
                }
                // Con mezcla y sin escribir profundidad.
                if (!borrones.empty()) {
                    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glAlphaFunc(GL_GREATER, 0.02f);
                    glDepthMask(GL_FALSE);
                    for (const Borron& b : borrones) {
                        glBindTexture(GL_TEXTURE_2D, b.tex);
                        if (g_textureManager) g_textureManager->invalidateBindCache(b.tex);
                        const Colibries::Animacion& an = b.a->anim;
                        const Colibries::Especie& E = Colibries::especieDe(b.a->especie);
                        const float abre = an.iniciada ? (std::min)(1.0f, (std::max)(0.0f, an.alas.x)) : 1.0f;
                        // Un temblor leve de opacidad: el ojo ve el aleteo como un parpadeo.
                        const float alfa = (b.D.alfaBorron + 0.07f * std::sin((tAleteo + b.a->fase) * 37.0f)) * abre;
                        glColor4f(b.f, b.f, b.f, alfa);
                        glPushMatrix();
                        glTranslatef(b.a->x, b.a->y, b.a->z);
                        glRotatef((an.iniciada ? an.yawDibujo : b.a->yaw) * 57.29578f, 0.0f, 1.0f, 0.0f);
                        if (b.escala != 1.0f) glScalef(b.escala, b.escala, b.escala);
                        float g16[16];
                        b.D.G.aGL(g16);
                        glMultMatrixf(g16);
                        const Colibries::Malla& M = b.R->mallas[b.D.malla];
                        glBegin(GL_TRIANGLES);
                        const size_t nTri = M.triangulos();
                        for (size_t t = 0; t < nTri; ++t) {
                            if (M.borron.empty() || !M.borron[t]) continue;
                            for (size_t k = t * 15; k < t * 15 + 15; k += 5) {
                                glTexCoord2f(M.v[k + 3], M.v[k + 4]);
                                glVertex3f(M.v[k], M.v[k + 1], M.v[k + 2]);
                            }
                        }
                        if (b.D.alasQueSeMueven && b.d < 12.0f) {
                            const int K = b.d < 5.0f ? 3 : 2;
                            const float obturador = an.pasoVisual < 0.25f ? an.pasoVisual * 0.6f : 0.30f;
                            static const float alfaCopia[3] = { 0.85f, 0.45f, 0.25f };
                            static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
                            for (int k = 0; k < K; ++k) {
                                glColor4f(b.f * 0.9f, b.f * 0.9f, b.f * 0.9f, alfaCopia[k] * abre);
                                const float fase = an.faseVisual - obturador * (float)k / (float)K;
                                for (int lado = 0; lado < 2; ++lado) {
                                    float q[20];
                                    Colibries::alaQueBate(*b.a, E, b.R->rigs[b.D.malla], b.R->carta[lado], b.D, lado, fase, q);
                                    for (int i : idx) { glTexCoord2f(q[i * 5 + 3], q[i * 5 + 4]); glVertex3f(q[i * 5], q[i * 5 + 1], q[i * 5 + 2]); }
                                }
                            }
                        }
                        glEnd();
                        glPopMatrix();
                    }
                    glPopAttrib();
                    glAlphaFunc(GL_GREATER, 0.5f);
                }
                glDisable(GL_ALPHA_TEST);
                glEnable(GL_CULL_FACE);
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                glDisable(GL_TEXTURE_2D);   // como lo dejo la fauna de arriba
                glAlphaFunc(GL_GREATER, 0.1f);   // el umbral de siempre (ver arranque)
            }

            // ================================================================
        g_tramoDibujo.corte(2);
            // EL CUERPO DEL JUGADOR (ver player/ModeloJugador.h y MallaJugador.h)
            // ================================================================
            // Al mirar abajo se ve el pecho, los brazos, las manos con sus
            // cinco dedos, las piernas y los pies descalzos. La cabeza gira
            // libre hasta donde da el cuello; pasado eso arrastra el cuerpo
            // (GiroCuerpo). Las medidas estan en la escala del jugador (1.8 de
            // alto, ojo a 1.62).
            //
            // Mirando hacia arriba no se ve nada del cuerpo: ni se genera.
            static const bool sinCuerpoPrueba = std::getenv("VW_SIN_CUERPO") != nullptr;   // A/B de rendimiento
            if (!sinCuerpoPrueba && g_playerController && !g_gameState->durmiendo && g_gameState->player.pitch < 40.0f) {
                const auto& st = g_playerController->getState();
                const Vec3 ojo = ojoDeLaCapsula(g_gameState->player);   // sin g_ojoCuerpo: el cuerpo lo define
                // La altura real del ojo, la que la camara va suavizando.
                const float altoOjo = st.alturaOjo > 0.0f ? st.alturaOjo
                    : (st.isProne ? 0.42f : (st.isCrouching ? 0.86f : 1.62f));

                // El paso avanza con lo andado, no con el tiempo: los pies no
                // patinan sobre el suelo.
                static float fasePaso = 0.0f, rapidezSuave = 0.0f, reloj = 0.0f;
                static float antX = ojo.x, antZ = ojo.z;
                static ModeloJugador::GiroCuerpo giroCuerpo;
                static ModeloJugador::Fisiologia fisiologia;
                const float dx = ojo.x - antX, dz = ojo.z - antZ;
                antX = ojo.x; antZ = ojo.z;
                float paso = std::sqrt(dx * dx + dz * dz);
                if (paso > 2.0f) paso = 0.0f;              // teletransporte
                const float dtc = deltaTime > 0.1f ? 0.1f : deltaTime;
                reloj += dtc;
                const float vh = std::sqrt(st.velocity.x * st.velocity.x +
                                           st.velocity.z * st.velocity.z);
                rapidezSuave += (vh - rapidezSuave) * (dtc * 10.0f > 1.0f ? 1.0f : dtc * 10.0f);
                const bool golpea = g_gameState->mouseLeftPressed && !g_gameState->inventoryOpen &&
                                    !g_gameState->isPaused;
                fisiologia.avanzar(dtc, rapidezSuave, golpea);
                const float giroCuello = giroCuerpo.avanzar(g_gameState->player.yaw,
                                                            rapidezSuave > 0.5f, dtc);

                ModeloJugador::Estado ea;
                // Arrastrandose, cada "zancada" es mucho mas corta.
                if (st.onGround && !st.isFlying)
                    fasePaso = ModeloJugador::avanzarPaso(fasePaso, paso * (st.isProne ? 2.6f : 1.0f));
                // Al pararse, la pierna vuelve al centro en vez de congelarse a
                // medio paso.
                if (rapidezSuave < 0.3f) fasePaso *= 0.85f;
                ea.fasePaso = fasePaso;
                ea.rapidez = rapidezSuave;
                ea.agachado = st.isCrouching && !st.isProne;
                ea.tumbado = st.isProne;
                ea.volando = st.isFlying;
                ea.tiempo = reloj;
                ea.giroCuello = giroCuello;
                ea.mirada = g_gameState->player.pitch;
                ea.faseRespira = fisiologia.faseRespira;

                // ⭐ EN EL AIRE SOLO SI SE CAE DE VERDAD
                //
                // PEDIDO: "la animacion de cuando caes de un bloque, solo se
                // vea cuando el jugador tiene 1 o 2 en adelante de bloques
                // completos, niveles no". Al bajar un nivel el jugador esta
                // en el aire una decima de segundo, y el cuerpo pasaba a la
                // pose de salto. Ahora esa pose solo sale si salto, si ya ha
                // caido un bloque entero o si cae rapido.
                //
                // Y los niveles tienen la suya: subir o bajar uno levanta la
                // pierna de delante (ModeloJugador::aplicarEscalon).
                {
                    static bool enAireAntes = false, salto = false;
                    static float yDespegue = 0.0f, yAntes = 0.0f, tEscalon = 9.0f;
                    static bool escSube = true;
                    static int escPierna = 1;
                    static int varianteSalto = 0;
                    static float tAire = 0.0f;
                    static uint32_t azarSalto = 0x2545F491u;
                    const bool suelo = st.onGround || st.isInWater || st.isFlying;
                    const float y = st.position.y;
                    const int piernaDelante =
                        std::fmod(fasePaso, 6.2831853f) < 3.1415927f ? 1 : 0;
                    if (!suelo && !enAireAntes) {
                        yDespegue = y;
                        salto = st.velocity.y > 1.0f;
                        tAire = 0.0f;
                        // Uno de los tres saltos, al azar.
                        azarSalto = azarSalto * 1664525u + 1013904223u;
                        varianteSalto = (int)((azarSalto >> 16) % 3u);
                    }
                    if (!suelo) tAire += dtc;
                    // ⭐ ATERRIZAR: lo fuerte del golpe sale de lo rapido que
                    // caia justo antes de tocar el suelo. Un nivel no cuenta.
                    static float velCaida = 0.0f, tAterrizaje = 9.0f, fuerzaCaida = 0.0f;
                    if (!suelo) velCaida = st.velocity.y;
                    if (suelo && enAireAntes && (salto || yDespegue - y >= 0.95f)) {
                        tAterrizaje = 0.0f;
                        fuerzaCaida = ModeloJugador::sujetar((-velCaida - 3.0f) / 12.0f, 0.15f, 1.0f);
                    }
                    tAterrizaje += dtc;
                    ea.aterrizaje = tAterrizaje < 0.6f ? tAterrizaje : -1.0f;
                    ea.fuerzaCaida = fuerzaCaida;
                    if (suelo && enAireAntes && !salto) {
                        const float bajo = yDespegue - y;
                        if (bajo > 0.05f && bajo < 0.95f) {
                            tEscalon = 0.0f; escSube = false; escPierna = piernaDelante;
                        }
                    }
                    if (suelo && !enAireAntes) {
                        const float subio = y - yAntes;
                        if (subio > 0.05f && subio < 0.95f) {
                            tEscalon = 0.0f; escSube = true; escPierna = piernaDelante;
                        }
                    }
                    enAireAntes = !suelo;
                    yAntes = y;
                    tEscalon += dtc;
                    const bool caeDeVerdad = salto || yDespegue - y >= 0.95f || st.velocity.y < -7.0f;
                    ea.enSuelo = suelo || !caeDeVerdad;
                    ea.escalon = tEscalon < 0.35f ? tEscalon / 0.35f : -1.0f;
                    ea.escalonSube = escSube;
                    ea.piernaEscalon = escPierna;
                    ea.saltoVariante = salto ? varianteSalto : 0;
                    ea.tAire = tAire;
                }

                // ⭐ EN EL AGUA HONDA: NADAR O FLOTAR (2026-12-22, PEDIDO: "con
                // animacion de nadar y flotes"). Antes el agua honda contaba como
                // suelo y el cuerpo ANDABA dentro de ella. Nadando (doble toque
                // de W) da brazadas de crol a ~0,8 por segundo (mas deprisa cuanto
                // mas rapido va); si no, flota pedaleando. Ninguno se apoya en el
                // suelo (ver `resolver` mas abajo).
                {
                    static float faseNado = 0.0f;
                    const bool hondo = st.isInWater && !st.isFlying;
                    ea.nadando = hondo && st.isSwimming;
                    ea.flotando = hondo && !st.isSwimming;
                    if (ea.nadando) faseNado = std::fmod(faseNado + dtc * 2.0f * 3.14159265f * (0.55f + 0.12f * rapidezSuave), 2.0f * 3.14159265f);
                    ea.faseNado = faseNado;
                    if (hondo) ea.enSuelo = false;
                }

                // Recoger con F, andar con sigilo o inspeccionando.
                {
                    static int recogidasVistas = 0;
                    static float tRecoger = 9.0f;
                    if (g_recogidas != recogidasVistas) { recogidasVistas = g_recogidas; tRecoger = 0.0f; }
                    tRecoger += dtc;
                    ea.tRecoger = tRecoger <= ModeloJugador::RECOGER_SEG ? tRecoger : -1.0f;
                    ea.sigilo = st.isSigilo;
                    // Cuanto lleva de pie sin hacer nada: los gestos de reposo.
                    static float quieto = 0.0f;
                    const bool haceAlgo = rapidezSuave > 0.3f || golpea || !st.onGround ||
                                          st.isCrouching || st.isSigilo || tRecoger < 1.0f;
                    quieto = haceAlgo ? 0.0f : quieto + dtc;
                    ea.quieto = quieto;
                    ea.inspeccion = st.isInspeccion;
                }

                // ⭐ LA HERRAMIENTA, EL BLOQUE Y EL SUELO: QUE ANIMACION TOCA
                const BlockType enMano = g_gameState->inventory.getSelectedBlock();
                using ModeloJugador::Herramienta;
                using ModeloJugador::ClaseBloque;
                using ModeloJugador::Accion;
                ea.herramienta = esPico(enMano) ? Herramienta::PICO
                               : esHacha(enMano) ? Herramienta::HACHA
                               : esMartillo(enMano) ? Herramienta::MARTILLO
                               : (enMano == BLOCK_HOE || esPala(enMano)) ? Herramienta::AZADA      // la pala cava como la azada
                               : esLanza(enMano) ? Herramienta::PICO                               // la lanza clava de arriba abajo
                               : esDaga(enMano) ? Herramienta::HACHA                               // la daga taja
                               : Herramienta::MANO;
                ea.pedernal = enMano == BLOCK_HACHA_PEDERNAL || enMano == BLOCK_PICO_PEDERNAL ||
                              enMano == BLOCK_MARTILLO_PEDERNAL || enMano == BLOCK_PALA_PEDERNAL ||
                              enMano == BLOCK_LANZA_PEDERNAL;
                auto esConstruido = [](BlockType b) {
                    b = bloqueBaseDe(plantaSeca(b));
                    return b == BLOCK_PLANKS || b == BLOCK_PLANKS_ENCINO || b == BLOCK_PLANKS_OYAMEL ||
                           b == BLOCK_COBBLESTONE || b == BLOCK_BRICKS;
                };
                auto claseDe = [&](BlockType b) {
                    if (esConstruido(b)) return ClaseBloque::CONSTRUIDO;
                    if (esOrganicoParaHacha(b) || esTroncoDeArbol(b) || esHojaDeArbol(b))
                        return ClaseBloque::MADERA;
                    if (blockToStepMaterial(bloqueBaseDe(b)) == Audio::StepMaterial::Stone ||
                        esRocaParaPico(b) && blockToStepMaterial(bloqueBaseDe(b)) != Audio::StepMaterial::Grass &&
                        blockToStepMaterial(bloqueBaseDe(b)) != Audio::StepMaterial::Sand &&
                        blockToStepMaterial(bloqueBaseDe(b)) != Audio::StepMaterial::Gravel &&
                        blockToStepMaterial(bloqueBaseDe(b)) != Audio::StepMaterial::Snow)
                        return ClaseBloque::PIEDRA;
                    return ClaseBloque::TIERRA;
                };

                // Agachado, segun lo que se pisa.
                {
                    const int cx = (int)std::floor(st.position.x), cz = (int)std::floor(st.position.z);
                    const BlockType pies = g_gameState->world.getBlock(cx, (int)std::floor(st.position.y + 0.1f), cz);
                    const BlockType bajo = g_gameState->world.getBlock(cx, (int)std::floor(st.position.y - 0.05f), cz);
                    ea.superficie = (st.isInWater || esAguaCualquiera(pies) || esAguaCualquiera(bajo))
                                        ? ModeloJugador::Superficie::LIQUIDO
                                  : esConstruido(bajo) ? ModeloJugador::Superficie::CONSTRUCCION
                                                       : ModeloJugador::Superficie::NATURAL;
                }

                // Golpes: al animal (lo cuenta updateMining), al aire (clic sin
                // nada delante) o picar un bloque mientras se mantiene.
                {
                    static int golpesVistos = 0;
                    static Accion disparo = Accion::NINGUNA;
                    static float tDisparo = 9.0f;
                    static int varDisparo = 0, ladoDisparo = 1;
                    static bool clicAntes = false;
                    RaycastResult rr{};
                    rr.hit = false;
                    if (golpea)
                        rr = raycastBlock(g_gameState->world, ojo, g_gameState->player.getForward(), 5.0f);
                    if (g_golpesAAnimal != golpesVistos) {
                        golpesVistos = g_golpesAAnimal;
                        disparo = Accion::GOLPE_ANIMAL;
                        tDisparo = 0.0f;
                        varDisparo = (g_golpesAAnimal - 1) % 3;
                        ladoDisparo = ((g_golpesAAnimal - 1) / 3) % 2 == 0 ? 1 : 0;
                    } else if (golpea && !clicAntes && !rr.hit && !rr.follaje) {   // (la copa no es "aire")
                        // Al aire: derecha, izquierda, derecha... (ver aplicarDisparo)
                        static int golpesAlAire = 0;
                        disparo = Accion::GOLPE_AIRE;
                        g_estad.contar(Estadisticas::GOLPES_AIRE);
                        g_estad.contar(Estadisticas::GOLPES);
                        tDisparo = 0.0f;
                        varDisparo = golpesAlAire++ % 2;
                    }
                    clicAntes = golpea;
                    tDisparo += dtc;
                    // ⭐ COLOCAR: toda colocacion que sale bien pone el
                    // placeCooldown a 0.25 (son una veintena de salidas en
                    // placeBlock); el salto de ese contador es la senal.
                    static float cooldownAntes = 0.0f;
                    if (g_gameState->placeCooldown > cooldownAntes + 0.1f && disparo == Accion::NINGUNA) {
                        disparo = Accion::COLOCAR;
                        tDisparo = 0.0f;
                    }
                    cooldownAntes = g_gameState->placeCooldown;
                    const float duracion = disparo == Accion::COLOCAR ? ModeloJugador::COLOCAR_SEG : 0.45f;
                    if (disparo != Accion::NINGUNA && tDisparo < duracion) {
                        ea.accion = disparo;
                        ea.tAccion = tDisparo;
                        ea.variante = varDisparo;
                        ea.ladoGolpe = ladoDisparo;
                    } else {
                        disparo = Accion::NINGUNA;
                        if (golpea && rr.hit) {
                            ea.accion = Accion::PICAR;
                            ea.bloque = claseDe(g_gameState->world.getBlock(rr.blockPos.x, rr.blockPos.y,
                                                                            rr.blockPos.z));
                        }
                    }
                }
                // ⭐ Lo que el cuerpo nota: si acelera o frena, si gira en el
                // sitio, y su manera propia de moverse (del mundo).
                {
                    static float rapAntes = 0.0f, acel = 0.0f, yawAntes = 0.0f, giroV = 0.0f, faseG = 0.0f;
                    const float kS = 1.0f - std::exp(-6.0f * dtc);
                    if (dtc > 0.0f) acel += ((rapidezSuave - rapAntes) / dtc - acel) * kS;
                    rapAntes = rapidezSuave;
                    const float dYaw = ModeloJugador::GiroCuerpo::envolver(giroCuerpo.yaw - yawAntes);
                    yawAntes = giroCuerpo.yaw;
                    if (dtc > 0.0f) giroV += (dYaw / dtc - giroV) * kS;
                    faseG += std::fabs(dYaw) * 3.1415927f / 30.0f;     // un paso cada 30 grados
                    ea.aceleracion = acel;
                    ea.giroVel = giroV;
                    ea.faseGiro = faseG;
                    ea.estilo = (uint32_t)g_gameState->world.getSeed() * 2654435761u + 17u;
                }
                // ⭐ Las transiciones: cada articulacion llega con inercia a su
                // pose (ModeloJugador::SuavizadoPose). Con una accion rapida en
                // marcha los brazos se endurecen para no perder el golpe.
                // ⭐ EL GESTO (tecla G): la animacion elegida en el avatar se
                // pone encima de la pose del juego. Se corta al echar a
                // andar, al golpear o con otra G; los muelles del suavizado
                // hacen que entre y salga sin saltos.
                cargarAvatar();
                ModeloJugador::Pose objetivo = ModeloJugador::poseDe(ea);
                if (AVATAR_ACTIVO) ModeloJugador::aplicarProporciones(g_avatar, objetivo);
                if (modeloImportado().cargada) {
                    proporcionesConModelo(objetivo.prop);
                    avatarAlModelo(objetivo.prop);
                    // Un modelo de bloques necesita mas sitio entre brazos,
                    // tronco y piernas (ver MallaImportada::separarMiembros).
                    // Corriendo, agachado y tumbado, mucho mas; y todo recto
                    // y robotico (ver hacerRobotico).
                    const bool manoLibre = ea.accion == ModeloJugador::Accion::NINGUNA && !ea.golpeando &&
                                           ea.tRecoger < 0.0f;
                    const float corre = ea.enSuelo && !ea.volando
                        ? ModeloJugador::suave((ea.rapidez - 4.6f) / 1.0f) : 0.0f;
                    modeloImportado().separarMiembros(objetivo, corre, manoLibre);
                    modeloImportado().hacerRobotico(objetivo, ea.giroCuello, !manoLibre);
                }
                // ⭐ La postura cabe en su hueco: el ojo de la pose, en la camara
                // (ver hundirHasta). Asi el cuerpo no se aplasta al agacharse.
                if (ea.tumbado) ModeloJugador::hundirHasta(objetivo, altoOjo, true);
                else if (ea.agachado) ModeloJugador::hundirHasta(objetivo, altoOjo, false);
                // ⭐ LA TEMPERATURA EN EL CUERPO (ver Temperatura.h). Solo si las
                // manos estan libres (sin golpe ni accion).
                if (ea.accion == ModeloJugador::Accion::NINGUNA && !ea.golpeando && !ea.tumbado) {
                    const float tc = (float)glfwGetTime();
                    const float temp = g_temperatura.cuerpo, tb = g_efectosTemp.temblor;
                    if (tb > 0.0f) {
                        // Tiritar: los hombros suben y los brazos tiemblan rapido.
                        for (int l = 0; l < 2; ++l) {
                            ModeloJugador::Brazo& b = objetivo.brazo[l];
                            b.encoger += 0.45f * tb;
                            b.flex += 0.04f * tb * std::sin(tc * 38.0f + l * 1.7f);
                            b.codo += 0.05f * tb * std::sin(tc * 33.0f + l);
                        }
                        objetivo.cuelloFlex += 0.10f * tb;
                    }
                    if (temp <= -3.5f && ea.rapidez < 2.0f) {
                        // Mucho frio: se abraza (los brazos cruzados sobre el pecho).
                        const float k = std::fmin(1.0f, (-temp - 3.5f) / 1.0f);
                        for (int l = 0; l < 2; ++l) {
                            ModeloJugador::Brazo& b = objetivo.brazo[l];
                            b.flex += (0.75f - b.flex) * k;
                            b.abd += (-0.05f - b.abd) * k;
                            b.rot += (0.95f - b.rot) * k;
                            b.codo += (2.05f - b.codo) * k;
                            b.prono += (0.9f - b.prono) * k;
                        }
                    }
                    if (temp >= 3.5f) {
                        // Calor: el cuerpo se afloja y cada ~9 s se seca la frente.
                        const float k = std::fmin(1.0f, (temp - 3.5f) / 1.5f);
                        objetivo.inclinacion += 0.06f * k;
                        for (ModeloJugador::Brazo& b : objetivo.brazo) b.encoger *= 1.0f - 0.5f * k;
                        const float ciclo = std::fmod(tc, 9.0f);
                        if (ciclo < 1.6f && ea.rapidez < 4.5f) {
                            const float u = std::sin(ciclo / 1.6f * 3.14159265f);
                            ModeloJugador::Brazo& b = objetivo.brazo[1];
                            b.flex += (2.35f - b.flex) * u;
                            b.abd += (0.35f - b.abd) * u;
                            b.codo += (2.35f - b.codo) * u;
                            b.rot += (0.6f + 0.35f * std::sin(ciclo * 6.0f) - b.rot) * u;
                            b.prono += (1.2f - b.prono) * u;
                            objetivo.cuelloFlex -= 0.15f * u;
                        }
                    }
                }                {
                    static float tGesto = -1.0f;
                    if (g_gestoPedido) {
                        g_gestoPedido = false;
                        tGesto = tGesto >= 0.0f ? -1.0f : 0.0f;
                    }
                    const Movimiento::Animacion* gesto = tGesto >= 0.0f ? animacionLlamada(g_avatar.gesto) : nullptr;
                    if (gesto && (ea.rapidez > 1.2f || ea.accion != ModeloJugador::Accion::NINGUNA ||
                                  (!gesto->bucle && tGesto > gesto->duracion))) gesto = nullptr;
                    if (gesto) {
                        Movimiento::aplicar(*gesto, tGesto, objetivo);
                        tGesto += dtc;
                    } else {
                        tGesto = -1.0f;
                    }
                }
                static ModeloJugador::SuavizadoPose suavizado;
                suavizado.rigido = modeloImportado().cargada && modeloImportado().esDeBloques();
                const ModeloJugador::Pose poseAhora = suavizado.avanzar(objetivo, dtc,
                                                                         ea.accion != ModeloJugador::Accion::NINGUNA);
                const ModeloJugador::Esqueleto esqAhora =
                    ModeloJugador::resolver(poseAhora, ea.enSuelo && !ea.volando);

                // La piel de este mundo: cada mundo, su dibujo de venas.
                static int semillaPiel = 0x7fffffff;
                static ModeloJugador::Piel piel;
                if (semillaPiel != g_gameState->world.getSeed()) {
                    semillaPiel = g_gameState->world.getSeed();
                    piel = ModeloJugador::generarPiel((uint32_t)semillaPiel);
                }
                // ⭐ EL AVATAR: color de piel de sus genes, la ropa y la forma
                // del cuerpo; el pelo y las unas crecen con los dias.
                cargarAvatar();
                g_avatar.crecer(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA);
                ModeloJugador::aplicarAvatar(g_avatar, piel);
                {
                    static double guardadoEn = 0.0;
                    if (glfwGetTime() - guardadoEn > 60.0) { guardadoEn = glfwGetTime(); guardarAvatar(); }
                }
                ModeloJugador::Calidad calidad;
                calidad.detalle = g_opciones[Opciones::DETALLE];
                calidad.venas = calidad.detalle >= 1;
                // La malla la hace el hilo del cuerpo (ver CuerpoEnHilo): se
                // pide la de esta pose y se dibuja la ultima terminada.
                static CuerpoEnHilo cuerpoHilo;
                static ModeloJugador::Malla malla;
                static ModeloJugador::Esqueleto esqDibujo;
                static ModeloJugador::Pose poseDibujo;
                // Con el modelo importado basta deformarlo (decimas de ms), sin
                // la cabeza: la camara esta dentro.
                if (modeloImportado().cargada) {
                    // En la GPU no hace falta la malla en la CPU.
                    if (prepararCuerpoGPU()) { malla.v.clear(); malla.i.clear(); }
                    else modeloImportado().deformar(esqAhora, malla, false);
                    esqDibujo = esqAhora;
                    poseDibujo = poseAhora;
                } else {
                    cuerpoHilo.pedir({ esqAhora, poseAhora, piel, fisiologia, calidad });
                    cuerpoHilo.recoger(malla, esqDibujo, poseDibujo);
                }
                const ModeloJugador::Esqueleto& esq = esqDibujo;
                const ModeloJugador::Pose& pose = poseDibujo;
                // El modelo importado no se aplasta (la pose ya cabe); el
                // procedural, como siempre.
                const bool importado = modeloImportado().cargada;
                const float ky = importado ? (std::max)(0.92f, ModeloJugador::escalaVertical(esq, altoOjo))
                                           : ModeloJugador::escalaVertical(esq, altoOjo);

                // ⭐ LA LUZ DE ALREDEDOR, CON LA CURVA DEL TERRENO
                //
                // La misma regla que los bloques y los items sueltos
                // (brilloDeNivel de LuzCielo.h): asi el cuerpo se ve igual de
                // iluminado que el suelo que pisa, de dia, de noche, en una
                // cueva o junto a una antorcha. Antes se usaba la curva de los
                // animales sobre una sola celda, y el cuerpo podia quedar mas
                // claro o mas oscuro que lo que lo rodea.
                //
                // Se mide a dos alturas (pies y pecho), cada una con su celda
                // y las 8 de alrededor que esten libres: una pared al lado no
                // es oscuridad, es una pared. Cada vertice mezcla las dos
                // segun su altura, y el valor se suaviza en el tiempo para que
                // cruzar una sombra no cambie el brillo de golpe.
                const float solCuerpo = luzSolarClima();
                auto luzEn = [&](int cx, int cy, int cz) -> float {
                    float suma = 0.0f, peso = 0.0f;
                    for (int ox = -1; ox <= 1; ++ox)
                        for (int oz = -1; oz <= 1; ++oz) {
                            const int x = cx + ox, z = cz + oz;
                            const bool centro = ox == 0 && oz == 0;
                            int nivel;
                            if (cy >= CHUNK_HEIGHT) nivel = 18;
                            else if (cy < 0) nivel = 0;
                            else {
                                if (!centro && isBlockSolid(g_gameState->world.getBlock(x, cy, z))) continue;
                                nivel = g_gameState->world.getLightLevel(x, cy, z);
                            }
                            const float w = centro ? 3.0f : 1.0f;
                            suma += brilloDeNivel(nivel, solCuerpo) * w;
                            peso += w;
                        }
                    return peso > 0.0f ? suma / peso : 0.0f;
                };
                const float pieY0 = ojo.y - altoOjo;
                const int bx = (int)std::floor(ojo.x), bz = (int)std::floor(ojo.z);
                const float luzPiesAhora = luzEn(bx, (int)std::floor(pieY0 + 0.3f), bz);
                const float luzPechoAhora = luzEn(bx, (int)std::floor(pieY0 + altoOjo * 0.75f), bz);
                static float luzPies = -1.0f, luzPecho = -1.0f;
                const float kLuz = 1.0f - std::exp(-8.0f * dtc);
                if (luzPies < 0.0f || paso > 1.5f) { luzPies = luzPiesAhora; luzPecho = luzPechoAhora; }
                luzPies += (luzPiesAhora - luzPies) * kLuz;
                luzPecho += (luzPechoAhora - luzPecho) * kLuz;

                // El cuerpo gira con su propio yaw; el cuello, que esta detras
                // del ojo, va donde mira la cabeza.
                const float yawC = g_gameState->player.yaw * 3.14159265f / 180.0f;
                const float yawB = giroCuerpo.yaw * 3.14159265f / 180.0f;
                const float fx = -std::sin(yawB), fz = -std::cos(yawB);   // +Z local
                const float rx = std::cos(yawB),  rz = -std::sin(yawB);   // +X local
                // ⭐ El cuerpo se ancla por SU cuello, no por el origen. Al
                // agacharse el torso se inclina y el cuello avanza: anclado
                // por el origen, el cuello y los hombros quedaban delante del
                // ojo y la camara los atravesaba.
                // ⭐ El modelo importado va CENTRADO EN SU HITBOX: el medio de lo
                // que ocupa en planta, en el centro de la capsula. La camara
                // queda dentro de la cabeza, que no se dibuja, y lo que la
                // rodea se ve solo por fuera (caras traseras descartadas).
                // ⭐ NADANDO, TENDIDO: el cuerpo se ancla por el cuello (tambien el
                // importado) y se sube hasta que su ojo cae en la camara. Asi la
                // cabeza va donde se mira y el cuerpo se estira por detras y por
                // debajo, en el agua; centrado en planta, la cabeza quedaba 80 cm
                // por delante y la camara bajaba hasta medio metro (bajo el agua).
                const bool tendidoEnAgua = ea.nadando && pose.tumbado > 0.0f;
                const bool anclaCuello = !importado || tendidoEnAgua;
                const float cuelloX = !anclaCuello ? ojo.x : ojo.x + std::sin(yawC) * ModeloJugador::M::ATRAS;
                const float cuelloZ = !anclaCuello ? ojo.z : ojo.z + std::cos(yawC) * ModeloJugador::M::ATRAS;
                const ModeloJugador::V cuelloLocal = !anclaCuello ? ModeloJugador::centroEnPlanta(esq) : esq.cuello.p;
                const float pieY = ojo.y - altoOjo + (tendidoEnAgua ? (std::max)(0.0f, altoOjo - esq.ojo) : 0.0f);
                // Al mirar abajo una persona dobla el cuello y el ojo se
                // adelanta sobre el pecho: por eso se ve los pies. Sin esto el
                // pecho, justo debajo del ojo, tapa todo lo demas. Se imita
                // echando el cuerpo atras desde los pies: estos no se mueven y
                // los hombros retroceden hasta 0.24.
                float baja = (-g_gameState->player.pitch - 20.0f) / 60.0f;
                baja = baja < 0.0f ? 0.0f : (baja > 1.0f ? 1.0f : baja);
                // Tambien con el modelo realista: si no, al mirar abajo la camara
                // (en su cabeza) queda encima del cuello y ve el cuerpo por dentro.
                // Agachado mucho menos: echar atras unas cuclillas las aplastaba
                // (los muslos se veian como tablas).
                // Con la camara en el medio de la cabeza (no en la nariz), el
                // cuerpo se aparta ademas lo que ella retrocedio: al mirar abajo
                // se ve el pecho por fuera, igual que antes.
                const float atrasCamara = importado ? modeloImportado().camaraAtras() : 0.0f;
                const float atrasPorAlto = (0.26f + atrasCamara) * baja / 1.45f * (1.0f - pose.tumbado) * (1.0f - 0.75f * ModeloJugador::sujetar(pose.agachado, 0.0f, 1.0f));
                // Tumbado, lo que se apoya es la malla entera (pecho, codos):
                // se ajusta al suelo por su punto mas bajo.
                float baseMalla = 0.0f;
                if (pose.tumbado > 0.0f && ea.enSuelo && !malla.v.empty()) {
                    baseMalla = 1e9f;
                    for (const ModeloJugador::VerticeJ& v : malla.v) baseMalla = std::fmin(baseMalla, v.p.y);
                }
                const float altoFigura = esq.ojo > 0.3f ? esq.ojo : 1.62f;

                // ⭐ LA HITBOX CON LA FORMA DEL CUERPO, para la vegetacion 3D.
                // PEDIDO (2026-12-06): "has que la hitbox del personaje sea de la
                // misma forma y tamaño del jugador, y ahi colisione y reaccione con
                // estos modelos 3D". Una esfera por hueso que toca el mundo
                // (tobillos, puntas de los pies, rodillas, pelvis, pecho, manos,
                // cabeza), sacadas del MISMO esqueleto que se dibuja este cuadro y
                // pasadas al mundo con la misma cuenta que la malla. El pasto, los
                // helechos, el musgo y las enredaderas reaccionan a ESTO (ver
                // CespedDenso.h: radio negativo = esfera). Con un margen de 5 cm:
                // la hierba se aparta justo antes de que la toques.
                // (Los choques contra BLOQUES siguen con la caja de 0.6 x 1.8: una
                // caja que siguiera el brazo se engancharia en cada esquina.)
                {
                    auto aMundoH = [&](const ModeloJugador::V& p) -> Vec3 {
                        const float lx = p.x - cuelloLocal.x;
                        const float ly = (p.y - baseMalla) * ky;
                        const float lz = p.z - p.y * atrasPorAlto - cuelloLocal.z;
                        return Vec3(cuelloX + rx * lx + fx * lz, pieY + ly, cuelloZ + rz * lx + fz * lz);
                    };
                    int n = 0;
                    auto pon = [&](const ModeloJugador::V& p, float radio) {
                        if (n >= 12) return;
                        const Vec3 w = aMundoH(p);
                        float* s = &g_cuerpoEsferas[n++ * 4];
                        s[0] = w.x; s[1] = w.y; s[2] = w.z; s[3] = radio + 0.05f;
                    };
                    for (int l = 0; l < 2; ++l) {
                        pon(esq.pie[l].tobillo.p, 0.10f);
                        pon(esq.pie[l].bola, 0.09f);
                        pon(esq.rodilla[l].p, 0.11f);
                        pon(esq.mano[l].muneca.p, 0.09f);
                    }
                    pon(esq.pelvis.p, 0.19f);
                    pon(esq.pecho.p, 0.23f);
                    pon(ModeloJugador::suma(esq.cuello.p, ModeloJugador::V{ 0.0f, 0.13f, 0.0f }), 0.14f);
                    g_nCuerpoEsferas = n;
                    g_cuerpoEsferasT = glfwGetTime();
                }

                // Al mundo, con la luz por vertice (el motor no usa
                // GL_LIGHTING): sol desde arriba y algo de lado, como en los
                // animales.
                // ⭐ LA CAMARA EN SUS OJOS: del ojo de la capsula al de la cabeza
                // del modelo, con su misma cuenta. Se queda dentro de la hitbox
                // y se suaviza un poco para que andar no la sacuda.
                if (importado) {
                    const ModeloJugador::V oj = modeloImportado().ojos(esq);
                    const float lx = oj.x - cuelloLocal.x, ly = (oj.y - baseMalla) * ky;
                    // SIN echar atras: la camara se queda donde iria la cabeza y
                    // el cuerpo se aparta por debajo de ella al mirar abajo.
                    const float lz = oj.z - cuelloLocal.z;
                    Vec3 meta(cuelloX + rx * lx + fx * lz - ojo.x, pieY + ly - ojo.y, cuelloZ + rz * lx + fz * lz - ojo.z);
                    // ⭐ AGACHADO Y TUMBADO, LA CAMARA VA CON LA CABEZA.
                    //
                    // PEDIDO: "que acostado la camara se mueva en la misma
                    // posicion de la cabeza, aun siendo invisible a 1ra
                    // persona". La camara se sujetaba a 24 cm del centro de la
                    // capsula, que de pie sobra. Tumbado el cuerpo se estira
                    // 80 cm hacia delante y la cabeza va en la punta: sujeta a
                    // 24, la camara se quedaba sobre la espalda, mirando el
                    // cuerpo desde dentro. Ahora el tope se abre con la
                    // postura -- 40 cm agachado, hasta 1,10 m tumbado -- y la
                    // camara llega a donde esta la cabeza, que no se dibuja.
                    const float tumb = ModeloJugador::sujetar(pose.tumbado, 0.0f, 1.0f);
                    const float agach = ModeloJugador::sujetar(pose.agachado, 0.0f, 1.0f) * (1.0f - tumb);
                    const float tope = 0.24f + 0.16f * agach + 0.86f * tumb;
                    const float h = std::sqrt(meta.x * meta.x + meta.z * meta.z);
                    if (h > tope) { meta.x *= tope / h; meta.z *= tope / h; }
                    meta.y = (std::max)(-0.30f - 0.20f * tumb, (std::min)(0.15f + 0.10f * tumb, meta.y));
                    const float k = 1.0f - std::exp(-20.0f * dtc);
                    g_ojoCuerpo.x += (meta.x - g_ojoCuerpo.x) * k;
                    g_ojoCuerpo.y += (meta.y - g_ojoCuerpo.y) * k;
                    g_ojoCuerpo.z += (meta.z - g_ojoCuerpo.z) * k;
                } else {
                    g_ojoCuerpo = Vec3(0.0f, 0.0f, 0.0f);
                }
                // ⭐ EL MODELO IMPORTADO EN LA GPU (ver render/CuerpoGL.h): la
                // misma cuenta que los vertices de abajo, puesta como matriz.
                bool dibujadoGPU = false;
                if (modeloImportado().cargada && prepararCuerpoGPU()) {
                    const float M[16] = { rx, 0.0f, rz, 0.0f,
                                          -fx * atrasPorAlto, ky, -fz * atrasPorAlto, 0.0f,
                                          fx, 0.0f, fz, 0.0f,
                                          cuelloX - rx * cuelloLocal.x - fx * cuelloLocal.z, pieY - baseMalla * ky,
                                          cuelloZ - rz * cuelloLocal.x - fz * cuelloLocal.z, 1.0f };
                    CuerpoGL::Luz luz;
                    const float lx = rx * 0.35f + rz * 0.25f, lz = fx * 0.35f + fz * 0.25f;
                    const float ll = std::sqrt(lx * lx + 0.81f + lz * lz);
                    luz.dir[0] = lx / ll; luz.dir[1] = 0.9f / ll; luz.dir[2] = lz / ll;
                    luz.pies = luzPies; luz.pecho = luzPecho;
                    luz.base = baseMalla; luz.alto = altoFigura;
                    // El giro del cuerpo al mundo invierte el sentido de las caras:
                    // con el determinante negativo, las de delante son las horarias.
                    luz.frenteHorario = (rx * fz - fx * rz) * ky < 0.0f;
                    luz.recorteCerca = 0.20f;   // solo lo pegado a la camara: los muslos agachado se ven enteros
                    glPushMatrix();
                    glMultMatrixf(M);
                    glDisable(GL_CULL_FACE);
                    dibujadoGPU = CuerpoGL::dibujar(modeloImportado(), esq, false, luz);
                    glPopMatrix();
                    if (g_textureManager) g_textureManager->invalidateBindCache();
                }
                if (!dibujadoGPU) {
                static std::vector<float> pos, col;
                pos.resize(malla.v.size() * 3);
                col.resize(malla.v.size() * 3);
                for (size_t i = 0; i < malla.v.size(); ++i) {
                    const ModeloJugador::VerticeJ& v = malla.v[i];
                    const float lx = v.p.x - cuelloLocal.x;
                    const float ly = (v.p.y - baseMalla) * ky;
                    const float lz = v.p.z - v.p.y * atrasPorAlto - cuelloLocal.z;
                    pos[i * 3 + 0] = cuelloX + rx * lx + fx * lz;
                    pos[i * 3 + 1] = pieY + ly;
                    pos[i * 3 + 2] = cuelloZ + rz * lx + fz * lz;
                    const float nx = rx * v.n.x + fx * v.n.z, nz = rz * v.n.x + fz * v.n.z;
                    float d = nx * 0.35f + v.n.y * 0.90f + nz * 0.25f;
                    if (d < 0.0f) d = 0.0f;
                    // Arriba como la cara de arriba de un bloque; los lados,
                    // como los lados.
                    float h = (v.p.y - baseMalla) / altoFigura;
                    h = h < 0.0f ? 0.0f : (h > 1.0f ? 1.0f : h);
                    // Un brillo leve donde la luz da de lleno: la piel y la
                    // tela no son mates del todo.
                    const float d2 = d * d, brillo = d2 * d2 * d2 * 0.06f;
                    const float k = (luzPies + (luzPecho - luzPies) * h) * (0.58f + 0.40f * d + brillo);
                    col[i * 3 + 0] = v.r * k;
                    col[i * 3 + 1] = v.g * k;
                    col[i * 3 + 2] = v.b * k;
                }

                // Con arrays de cliente: son ~10.000 vertices y uno a uno con
                // glVertex se notaria en la HD 4000. Se guarda y se devuelve el
                // estado de arrays que esperan los demas (terminarShaderTerreno
                // deja activos vertice, color y textura, y un array de textura
                // activo sin puntero leeria memoria cualquiera).
                const GLboolean teniaVert = glIsEnabled(GL_VERTEX_ARRAY);
                const GLboolean teniaColor = glIsEnabled(GL_COLOR_ARRAY);
                const GLboolean teniaTex = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
                const GLboolean teniaNormal = glIsEnabled(GL_NORMAL_ARRAY);
                // Las cabeceras de GL 1.1 de Windows no traen estos nombres.
                constexpr GLenum BUF_INDICES = 0x8893, BUF_ARRAY_ACTUAL = 0x8894,
                                 BUF_INDICES_ACTUAL = 0x8895;
                GLint bufArray = 0, bufIndices = 0;
                if (glBindBuffer) {
                    glGetIntegerv(BUF_ARRAY_ACTUAL, &bufArray);
                    glGetIntegerv(BUF_INDICES_ACTUAL, &bufIndices);
                    glBindBuffer(GL_ARRAY_BUFFER, 0);
                    glBindBuffer(BUF_INDICES, 0);
                }
                glDisableClientState(GL_TEXTURE_COORD_ARRAY);
                glDisableClientState(GL_NORMAL_ARRAY);
                glEnableClientState(GL_VERTEX_ARRAY);
                glEnableClientState(GL_COLOR_ARRAY);
                glDisable(GL_TEXTURE_2D);
                glDisable(GL_CULL_FACE);
                glVertexPointer(3, GL_FLOAT, 0, pos.data());
                glColorPointer(3, GL_FLOAT, 0, col.data());
                glDrawElements(GL_TRIANGLES, (GLsizei)malla.i.size(), GL_UNSIGNED_INT, malla.i.data());
                if (!teniaVert) glDisableClientState(GL_VERTEX_ARRAY);
                if (!teniaColor) glDisableClientState(GL_COLOR_ARRAY);
                if (teniaTex) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
                if (teniaNormal) glEnableClientState(GL_NORMAL_ARRAY);
                if (glBindBuffer) {
                    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)bufArray);
                    glBindBuffer(BUF_INDICES, (GLuint)bufIndices);
                }
                }   // !dibujadoGPU

                // ⭐ LO QUE LLEVA EN LA MANO, CON SU TEXTURA
                //
                // PEDIDO: "todos los items, bloques, herramientas etc tengan
                // su textura en un modelo 3D cuando el jugador lo tiene en la
                // mano". Es el MISMO modelo que el de los items tirados en el
                // suelo (dibujarItem3D): silueta con grosor o cubo texturizado.
                //
                // El marco del puno (ModeloJugador::agarre) pasa al mundo con
                // la misma cuenta que los vertices del cuerpo -- giro, cuello,
                // aplastado y el cuerpo echado atras al mirar abajo --, asi
                // que el item va pegado a la mano haga lo que haga.
                if (enMano != BLOCK_AIR && g_textureManager) {
                    // Con el modelo importado, en SU mano (ver MallaImportada::medirAgarre).
                    ModeloJugador::Junta g = modeloImportado().cargada
                        ? modeloImportado().agarre(esq) : ModeloJugador::agarre(esq);
                    // PEDIDO: "que las herramientas esten unos 5 cm mas
                    // adelante, en la mano". El marco del agarre tiene +Y hacia
                    // el codo, asi que hacia la punta de los dedos es -Y: la
                    // herramienta se corre 5 cm por la mano hacia delante. Solo
                    // las herramientas; los bloques y demas se quedan en la palma.
                    // (Despues: "un poco mas adelante las herramientas y mas
                    // adelante los items y items de bloques": todo se corre.)
                    {
                        const float adelante = (esHerramientaGastable(enMano) || enMano == BLOCK_STICK)
                            ? HERRAMIENTA_ADELANTE : ITEM_ADELANTE;
                        g.p = ModeloJugador::suma(g.p, g.r.aplicar({ 0.0f, -adelante, 0.0f }));
                    }
                    auto aMundo = [&](const ModeloJugador::V& p) -> Vec3 {
                        const float lx = p.x - cuelloLocal.x;
                        const float ly = (p.y - baseMalla) * ky;
                        const float lz = p.z - p.y * atrasPorAlto - cuelloLocal.z;
                        return Vec3(cuelloX + rx * lx + fx * lz, pieY + ly, cuelloZ + rz * lx + fz * lz);
                    };
                    const Vec3 enLaMano = aMundo(g.p);     // los ejes se miden desde aqui
                    Vec3 o = enLaMano;
                    // PEDIDO: "que el item de penca de nopal este mas a la
                    // derecha y en la mano y sea mas pequeno". La penca es
                    // ancha y, centrada en la palma, tapaba la mano y se iba
                    // hacia el centro de la pantalla. Se corre 6 cm hacia la
                    // derecha del jugador (rx, rz) y se dibuja al 70%.
                    const bool pencaEnMano = esNopalDeCastilla(enMano) || esCladodio(enMano) ||
                                             enMano == BLOCK_NOPAL_MOJADO || enMano == BLOCK_NOPAL_SECO;
                    if (pencaEnMano) { o.x += rx * PENCA_A_LA_DERECHA; o.z += rz * PENCA_A_LA_DERECHA; }
                    auto eje = [&](ModeloJugador::V d) {
                        const Vec3 q = aMundo(ModeloJugador::suma(g.p, g.r.aplicar(d)));
                        return Vec3(q.x - enLaMano.x, q.y - enLaMano.y, q.z - enLaMano.z);
                    };
                    // Las herramientas, algo mas pequenas que tiradas en el
                    // suelo: tan cerca de los ojos, a su tamano tapaban media
                    // pantalla.
                    const float tam = pencaEnMano ? PENCA_TAMANO
                                    : (esHerramientaGastable(enMano) || enMano == BLOCK_STICK) ? 0.95f : 1.0f;
                    const Vec3 ex = eje({ tam, 0, 0 }), ey = eje({ 0, tam, 0 }), ez = eje({ 0, 0, tam });
                    const GLfloat m[16] = { ex.x, ex.y, ex.z, 0.0f, ey.x, ey.y, ey.z, 0.0f,
                                            ez.x, ez.y, ez.z, 0.0f, o.x,  o.y,  o.z,  1.0f };
                    // La luz de la mano: la del pecho.
                    const float luzMano = luzPecho * 0.92f;
                    glEnable(GL_TEXTURE_2D);
                    glPushMatrix();
                    glMultMatrixf(m);
                    dibujarItem3D(enMano, luzMano, true);
                    glPopMatrix();
                    glDisable(GL_TEXTURE_2D);
                }
                glColor3f(1.0f, 1.0f, 1.0f);
            }

            // Renderizar items en el mundo (cubitos pequeños con texturas)
            // Deshabilitar culling para que todas las caras sean visibles
            glDisable(GL_CULL_FACE);
            glEnable(GL_TEXTURE_2D);

            // ================================================================
            // ⭐ LOS ITEMS SE APAGAN CON LA LUZ DE DONDE ESTAN
            // ================================================================
            // BUG QUE ESTO CORRIGE: los items sueltos se dibujaban con
            // glColor3f(1,1,1) fijo -- blanco puro, a plena intensidad. O sea
            // que un pedazo de cobre tirado en el fondo de una cueva sin
            // antorchas se veia EXACTAMENTE igual de brillante que a mediodia
            // al sol. Flotaban como si tuvieran luz propia.
            //
            // Es la misma regla que ya siguen los bloques que caen (ver
            // `luzDeCelda` mas abajo) y el mesher del mundo: se toma la luz de
            // la celda donde esta el objeto y se aplica al color de vertice.
            //
            // El CRITERIO TIENE QUE SER EL MISMO en los tres sitios. Si se
            // separaran, un bloque cambiaria de brillo al pasar de estar
            // puesto a caer y de caer a quedarse suelto en el suelo, que es un
            // parpadeo mucho mas visible que un item un poco oscuro.
            const float solItems = luzSolarClima();

            // ⭐ Y ADEMAS SE LES BAJA EL BRILLO DE BASE.
            //
            // Aunque estuvieran a plena luz, los items se veian mas brillantes
            // que el terreno que los rodea: el mundo pasa por el sombreado por
            // cara (los lados van al 60-92%) y ellos no, asi que un item a
            // 1.0 destaca contra un suelo que como mucho llega a 0.92.
            //
            // 0.82 los devuelve al rango del terreno. No es un valor de gusto:
            // es la media aproximada del sombreado direccional del mesher, de
            // modo que un item se ve como se veria el bloque del que salio.
            constexpr float BRILLO_ITEM = 0.82f;

            auto luzDelItem = [&](const Vec3& p) -> float {
                const int cx = (int)floorf(p.x);
                const int cy = (int)floorf(p.y);
                const int cz = (int)floorf(p.z);

                uint8_t nivel;
                if (cy >= CHUNK_HEIGHT)  nivel = 18;   // por encima: cielo
                else if (cy < 0)         nivel = 0;    // por debajo: fondo
                else nivel = g_gameState->world.getLightLevel(cx, cy, cz);

                // Misma curva que el terreno (LuzCielo.h).
                return brilloDeNivel(nivel, solItems) * BRILLO_ITEM;
            };

            glPushMatrix();
            g_tramoDibujo.corte(0);
            TiempoGPU::marca(7);
            // ⭐ NO SE DIBUJA LO QUE NO SE VE, Y DE LEJOS, CON MENOS DETALLE.
            // Fuera: los que quedan a la espalda y los de mas alla de 48
            // bloques (un item mide 0,4: a esa distancia es un punto). A mas
            // de 9 bloques, el modelo ligero (ver g_item3dLod).
            const Vec3 ojoIt = g_gameState->player.getEyePosition();
            const Vec3 miraIt = g_gameState->player.getForward();
            for (const ItemEntity& item : g_gameState->items) {
            {
                const float dxI = item.position.x - ojoIt.x, dyI = item.position.y - ojoIt.y,
                            dzI = item.position.z - ojoIt.z;
                const float d2 = dxI * dxI + dyI * dyI + dzI * dzI;
                if (d2 > 48.0f * 48.0f) continue;
                if (d2 > 9.0f && dxI * miraIt.x + dyI * miraIt.y + dzI * miraIt.z < -0.25f * std::sqrt(d2)) continue;
                g_item3dLod = d2 > 9.0f * 9.0f ? 2 : 1;
            }
            glPushMatrix();

            // La luz de este item, ya lista para multiplicar por el color de
            // cada cara. Se calcula UNA vez por item, no por vertice.
            const float luzIt = luzDelItem(item.position);

            // Dejado a proposito: acostado sobre su base, quieto.
            // ⭐ CADA PENCA DE MAGUEY, DE SU TAMANO. PEDIDO: "diferentes
            // tamanos de maguey colocado". La del salmiana es mas del doble
            // que la del potatorum, y dos de la misma especie tampoco salen
            // iguales (ver tamanoDePenca y tamanoDeItemDejado).
            const bool pencaMaguey = esPencaDeMaguey(item.blockType);
            // ⭐ EL BLOQUE DEJADO (con Q): su cubo, de pie y del alto justo de
            // la caja de la fisica (ItemsTirados::GROSOR), para que apoye en
            // el suelo y los que caigan encima se apilen sin hundirse. No se
            // tumba: un tronco dejado conserva su cara de arriba arriba.
            if (item.tirado && seDejaComoCubo(item.blockType)) {
                const float lado = ItemsTirados::GROSOR / 0.4f;       // el cubo del item mide 0,4
                glTranslatef(item.position.x, item.position.y + 0.5f * ItemsTirados::GROSOR, item.position.z);
                glRotatef(item.giro, 0, 1, 0);
                glScalef(lado, lado, lado);
                dibujarItem3D(item.blockType, luzIt, false);
                glPopMatrix();
                continue;
            }
            if (item.tirado) {
                const float e = tamanoDeItemDejado(item.blockType, item.giro);
                // Apoyada en el suelo: medio grosor de la hoja por encima
                // (una penca de maguey mide 0,1 de grueso por su tamano).
                float medioGrosor = pencaMaguey ? (0.05f * e + 0.01f) : 0.5f * ItemsTirados::GROSOR;
                if (item.blockType == BLOCK_PEDAZO_BARRO || item.blockType == BLOCK_LADRILLO_BARRO ||
                    item.blockType == BLOCK_PEDAZO_ARCILLA)
                    medioGrosor *= e * BarroAlSol::escalaAlto(item.blockType != BLOCK_LADRILLO_BARRO ? item.aplastado : 0.0f);
                glTranslatef(item.position.x, item.position.y + medioGrosor, item.position.z);
                glRotatef(item.giro, 0, 1, 0);
                glRotatef(-90.0f, 1, 0, 0);         // el modelo va de pie en su plano: se tumba
                if (e != 1.0f) glScalef(e, e, e);
                // El barro pisado: mas bajo y mas ancho (tumbado, su alto es Z).
                if ((item.blockType == BLOCK_PEDAZO_BARRO || item.blockType == BLOCK_PEDAZO_ARCILLA) && item.aplastado > 0.0f) {
                    const float lado = BarroAlSol::escalaLado(item.aplastado);
                    glScalef(lado, lado, BarroAlSol::escalaAlto(item.aplastado));
                }
                // El polvo dejado: su monton, mas extendido cuanto mas aplanado.
                if (item.aplastado > 0.0f && Materia::fisicaDe(item.blockType).seDesparrama) {
                    const float lado = Materia::ladoDelMonton(item.aplastado);
                    glTranslatef(0.0f, 0.0f, -0.5f * ItemsTirados::GROSOR);
                    glScalef(lado, lado, Materia::altoDelMonton(item.aplastado));
                    glTranslatef(0.0f, 0.0f, 0.5f * ItemsTirados::GROSOR);
                }
                g_itemTumbado = true;
                dibujarItem3D(item.blockType, luzIt, false);
                g_itemTumbado = false;
                glPopMatrix();
                continue;
            }

            // Movimiento de flotación suave (bobbing)
            float bobOffset = sin(item.lifetime * 3.0f) * 0.1f;
            glTranslatef(item.position.x, item.position.y + bobOffset, item.position.z);

            // Rotación animada basada en tiempo de vida
            glRotatef(item.lifetime * 100.0f, 0, 1, 0);

            // Suelta (recien cortada), tambien de su tamano.
            if (pencaMaguey) {
                const float e = tamanoDePenca(item.blockType);
                glScalef(e, e, e);
            }
            dibujarItem3D(item.blockType, luzIt, false);
            glPopMatrix();
        }
        g_item3dLod = 0;
        glPopMatrix();

        // ====================================================================
        g_tramoDibujo.corte(3); TiempoGPU::marca(8);
        // ⭐ EL AGUA, AHORA QUE YA ESTAN DETRAS LOS ITEMS Y EL CUERPO (World::pasadasAgua).
        g_gameState->world.dibujarAguaDiferida();
        // ⭐ LO QUE SE HA JUNTADO A UNA CASILLA (ver CeldasJuntas.h)
        // ====================================================================
        // El bloque de la casilla lo dibuja el mundo, como siempre. Lo que se
        // le ha juntado -- la pieza de la mesa, el nivel -- se dibuja aqui,
        // caja a caja, con la textura de su material y la luz de su sitio.
        if (g_celdasJuntas.celdas() > 0 && g_textureManager) {
            World& mundoJ = g_gameState->world;
            const Vec3 pjJ = g_gameState->player.position;
            const bool teniaTex = glIsEnabled(GL_TEXTURE_2D);
            const bool teniaCull = glIsEnabled(GL_CULL_FACE);
            glEnable(GL_TEXTURE_2D);
            glDisable(GL_CULL_FACE);
            std::vector<CeldasJuntas::Celda> huerfanas;
            for (const auto& [c, juntos] : g_celdasJuntas.todas()) {
                const float ddx = (float)c.x + 0.5f - pjJ.x, ddz = (float)c.z + 0.5f - pjJ.z;
                if (ddx * ddx + ddz * ddz > 72.0f * 72.0f) continue;
                if (!mundoJ.chunkCargadoEn(c.x, c.z)) continue;
                // Si el bloque de la casilla ya no esta (cayo, se lo llevo
                // el agua), uno de los juntados pasa a ocupar su sitio.
                if (mundoJ.getBlock(c.x, c.y, c.z) == BLOCK_AIR) { huerfanas.push_back(c); continue; }
                const float luzJ = luzDelItem(Vec3((float)c.x + 0.5f, (float)c.y + 0.5f, (float)c.z + 0.5f));
                for (const CeldasJuntas::Junto& j : juntos) {
                    CeldasJuntas::Caja cajas[4];
                    const int n = cajasDeCosa(j.tipo, j.y0, cajas);
                    for (int b = 0; b < n; ++b) {
                        const float x0 = (float)c.x + cajas[b].x0, x1 = (float)c.x + cajas[b].x1;
                        const float y0 = (float)c.y + cajas[b].y0, y1 = (float)c.y + cajas[b].y1;
                        const float z0 = (float)c.z + cajas[b].z0, z1 = (float)c.z + cajas[b].z1;
                        const float u0 = cajas[b].x0, u1 = cajas[b].x1, w0 = cajas[b].z0, w1 = cajas[b].z1;
                        const float v0 = cajas[b].y0 - j.y0, v1 = cajas[b].y1 - j.y0;
                        // Seis caras: cuatro esquinas (x, y, z, u, v) y su sombra.
                        const float Q[6][4][5] = {
                            { {x0,y1,z0,u0,w0}, {x0,y1,z1,u0,w1}, {x1,y1,z1,u1,w1}, {x1,y1,z0,u1,w0} },   // arriba
                            { {x0,y0,z0,u0,w0}, {x1,y0,z0,u1,w0}, {x1,y0,z1,u1,w1}, {x0,y0,z1,u0,w1} },   // abajo
                            { {x0,y0,z1,u0,v0}, {x1,y0,z1,u1,v0}, {x1,y1,z1,u1,v1}, {x0,y1,z1,u0,v1} },   // +Z
                            { {x0,y0,z0,u0,v0}, {x0,y1,z0,u0,v1}, {x1,y1,z0,u1,v1}, {x1,y0,z0,u1,v0} },   // -Z
                            { {x1,y0,z0,w0,v0}, {x1,y1,z0,w0,v1}, {x1,y1,z1,w1,v1}, {x1,y0,z1,w1,v0} },   // +X
                            { {x0,y0,z0,w0,v0}, {x0,y0,z1,w1,v0}, {x0,y1,z1,w1,v1}, {x0,y1,z0,w0,v1} },   // -X
                        };
                        static const float SOMBRA[6] = { 1.0f, 0.50f, 0.80f, 0.80f, 0.62f, 0.62f };
                        for (int cara = 0; cara < 6; ++cara) {
                            const GLuint tex = g_textureManager->getBlockTexture(j.tipo, cara);
                            if (tex == 0) continue;
                            g_textureManager->bindForUI(tex);
                            const float br = luzJ * SOMBRA[cara];
                            glColor4f(br, br, br, 1.0f);
                            glBegin(GL_QUADS);
                            for (int e = 0; e < 4; ++e) {
                                glTexCoord2f(Q[cara][e][3], Q[cara][e][4]);
                                glVertex3f(Q[cara][e][0], Q[cara][e][1], Q[cara][e][2]);
                            }
                            glEnd();
                        }
                    }
                }
            }
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            if (teniaCull) glEnable(GL_CULL_FACE);
            if (!teniaTex) glDisable(GL_TEXTURE_2D);
            for (const CeldasJuntas::Celda& c : huerfanas) {
                const CeldasJuntas::Junto j = g_celdasJuntas.quitarPrimero(c.x, c.y, c.z);
                if (j.tipo != BLOCK_AIR) mundoJ.setBlock(c.x, c.y, c.z, j.tipo);
            }
        }
        // ====================================================================
        // ⭐ LAS PENCAS DE NOPAL COLOCADAS: EL ITEM EN 3D, POSADO
        // ====================================================================
        // (Ver g_pencasPuestas.) Va tumbada sobre lo que tenga debajo, a la
        // altura de su caja de colision -- la misma de siempre, calculada por
        // calcularFormaNopalCon --, y girada segun su casilla para que varias
        // juntas no queden todas iguales.
        {
            World& mundo = g_gameState->world;
            const Vec3 pj = g_gameState->player.position;
            const int jx = (int)floorf(pj.x), jy = (int)floorf(pj.y), jz = (int)floorf(pj.z);
            static int capa = 0;
            const int yCapa = jy - PENCAS_ALTO + capa;
            capa = (capa + 1) % (2 * PENCAS_ALTO + 1);
            // Fuera las de la capa que toca (se vuelve a mirar), las que
            // quedaron lejos y las que ya no estan.
            g_pencasPuestas.erase(std::remove_if(g_pencasPuestas.begin(), g_pencasPuestas.end(),
                [&](const Vec3i& q) {
                    return q.y == yCapa || std::abs(q.x - jx) > PENCAS_RADIO || std::abs(q.z - jz) > PENCAS_RADIO ||
                           std::abs(q.y - jy) > PENCAS_ALTO || !esItemPosado(mundo.getBlock(q.x, q.y, q.z));
                }), g_pencasPuestas.end());
            if (yCapa >= 0 && yCapa < CHUNK_HEIGHT)
                for (int x = jx - PENCAS_RADIO; x <= jx + PENCAS_RADIO; ++x)
                    for (int z = jz - PENCAS_RADIO; z <= jz + PENCAS_RADIO; ++z)
                        if (esItemPosado(mundo.getBlock(x, yCapa, z)))
                            g_pencasPuestas.push_back(Vec3i(x, yCapa, z));

            for (const Vec3i& q : g_pencasPuestas) {
                // El mismo dibujo para las cuatro: el item de cada una, acostado.
                const BlockType puesto = mundo.getBlock(q.x, q.y, q.z);
                const BlockType suItem = itemDePosado(puesto);
                if (suItem == BLOCK_AIR) continue;
                const NopalForma f = calcularFormaNopalCon(
                    [&](int dx, int dy, int dz) { return mundo.getBlock(q.x + dx, q.y + dy, q.z + dz); },
                    q.x, q.y, q.z, puesto);
                const Vec3 centro(q.x + 0.5f, q.y + 0.5f * (f.minY + f.maxY), q.z + 0.5f);
                const uint32_t h = (uint32_t)q.x * 73856093u ^ (uint32_t)q.y * 19349663u ^ (uint32_t)q.z * 83492791u;
                glPushMatrix();
                glTranslatef(centro.x, centro.y, centro.z);
                glRotatef(90.0f * (float)(h >> 7 & 3u), 0, 1, 0);
                glRotatef(-90.0f, 1, 0, 0);         // el modelo va de pie en su plano: se tumba
                dibujarItem3D(suItem, luzDelItem(Vec3(centro.x, q.y + 0.5f, centro.z)), false);
                glPopMatrix();
            }
        }

        // ====================================================================
        // ⭐ LOS BLOQUES QUE ESTAN CAYENDO
        // ====================================================================
        // Mientras vuelan no estan en el mundo, asi que el mallado de chunks
        // no los dibuja: hay que pintarlos aqui, uno a uno, en su posicion
        // exacta. Son pocos y duran un instante, asi que el modo inmediato
        // basta y no merece un VBO.
        if (!g_bloquesCayendo.empty() || !g_piezasCayendo.empty()) {
            glEnable(GL_TEXTURE_2D);

            // ⭐ SIN CULLING: NO SE PIERDE NINGUNA CARA
            //
            // Un bloque que cae se ve desde donde sea -- desde abajo mientras
            // te pasa por encima, y desde dentro si te atraviesa. Con el
            // culling puesto, la cara que mira al otro lado se descarta y el
            // bloque se ve HUECO justo en ese momento.
            //
            // El mundo si puede permitirse el culling (nunca estas dentro de
            // un bloque solido), pero una pieza en el aire no: es un objeto
            // suelto que se mira desde todos lados. Son pocas caras y duran
            // un instante, asi que dibujar las dos caras no cuesta nada.
            glDisable(GL_CULL_FACE);

            // ⭐ Y CON SU LUZ, NO EN BLANCO
            //
            // Estaba fijo en blanco puro: un bloque se desprendia de noche o
            // dentro de una cueva y se encendia de golpe, mas brillante que
            // todo lo que tenia alrededor. Al aterrizar volvia a apagarse.
            //
            // Ahora cada cara toma la luz del sitio por el que va pasando,
            // con el mismo criterio que el mallado del mundo, asi que la
            // pieza mantiene su iluminacion durante toda la caida y al
            // posarse no pega ningun salto.
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

            // ================================================================
            // CADA CARA CON SU TEXTURA, Y AGRUPADAS POR TEXTURA
            // ================================================================
            // Dos cosas que antes se hacian mal:
            //
            // 1. TEXTURA EQUIVOCADA. Se pedia la cara 0 (la de arriba) para
            //    las SEIS caras, asi que un tronco cayendo mostraba sus
            //    anillos por los costados en vez de la corteza, y el pasto
            //    salia verde por los cuatro lados. El bloque cambiaba de
            //    aspecto justo al desprenderse.
            //
            //    Ahora cada cara pide SU textura, con el mismo criterio que
            //    usa el mallado del mundo: 0=arriba 1=abajo 2=norte 3=sur
            //    4=este 5=oeste. Un bloque que cae se ve identico a como se
            //    veia puesto.
            //
            // 2. UN glBegin POR BLOQUE. Con un arbol de 200 bloques eran 200
            //    bind de textura y 200 glBegin/glEnd por frame, y ahi es
            //    donde se iban los FPS.
            //
            //    Ahora se juntan todas las caras que comparten textura y se
            //    dibujan de una vez: un bind y un glBegin por textura, no por
            //    bloque. Un arbol entero pasa de ~200 lotes a 3 o 4 (corteza,
            //    anillos, hojas).
            //
            // Las caras se acumulan aqui: textura -> vertices
            // (x,y,z, u,v, r,g,b). El color va POR VERTICE porque cada cara
            // tiene su propia luz, igual que en el mallado del mundo.
            static std::map<GLuint, std::vector<float>> carasPorTextura;
            for (auto& e : carasPorTextura) e.second.clear();

            // ================================================================
            // LA LUZ DE UNA PIEZA QUE CAE
            // ================================================================
            // Mismo criterio que el mesher del mundo, para que un bloque se
            // vea IGUAL cayendo que puesto:
            //
            //   - la cara toma la luz del bloque de aire que la toca
            //     (faceLightLevel del mesher), no un valor unico por bloque;
            //   - misma curva lineal con minimo de ambiente;
            //   - mismo brillo direccional: arriba 1.0, lados 0.92, abajo 0.5.
            //
            // Si estos numeros se separaran de los del mesher, el bloque
            // cambiaria de brillo justo al aterrizar, que es el salto que
            // esto viene a quitar.
            const float solAhora = luzSolarClima();

            auto luzDeCelda = [&](int cx, int cy, int cz) -> float {
                // Por encima del mundo es cielo abierto; por debajo, fondo.
                uint8_t nivel;
                if (cy >= CHUNK_HEIGHT)     nivel = 18;
                else if (cy < 0)            nivel = 0;
                else nivel = g_gameState->world.getLightLevel(cx, cy, cz);

                // Misma curva que el terreno (LuzCielo.h).
                return brilloDeNivel(nivel, solAhora);
            };

            // Anade las seis caras de un cubo, cada una a su textura.
            auto acumularCubo = [&](BlockType tipo, float bx, float by, float bz) {
                if (!g_textureManager) return;

                // ⭐ UN NIVEL QUE CAE CONSERVA SU FORMA.
                //
                // BUG QUE ESTO CORRIGE: la altura estaba fijada a `by + 1.0f`,
                // o sea un CUBO ENTERO, para todo lo que cayera. Un nivel 1 de
                // tierra --que sobre el suelo se ve como una lamina de 2 px--
                // al desprenderse se hinchaba de golpe a bloque completo, caia
                // como un cubo, y al aterrizar volvia a encogerse. Cambiaba de
                // tamaño dos veces en el mismo movimiento.
                //
                // `alturaDe` es la misma funcion que usa el mesher del mundo y
                // la colision, asi que el bloque cayendo se ve EXACTAMENTE del
                // tamaño que tenia puesto. Para un bloque entero devuelve 1.0
                // y el comportamiento es el de siempre.
                const float alto = alturaDe(tipo);

                const float X0 = bx, X1 = bx + 1.0f;
                const float Y0 = by, Y1 = by + alto;
                const float Z0 = bz, Z1 = bz + 1.0f;

                // Las seis caras, en el orden que espera getBlockTexture.
                // Cada una son 4 vertices con su (u,v).
                const float CARAS[6][4][5] = {
                    // 0 arriba
                    {{X0,Y1,Z0, 0,0}, {X1,Y1,Z0, 1,0}, {X1,Y1,Z1, 1,1}, {X0,Y1,Z1, 0,1}},
                    // 1 abajo
                    {{X0,Y0,Z0, 0,0}, {X0,Y0,Z1, 1,0}, {X1,Y0,Z1, 1,1}, {X1,Y0,Z0, 0,1}},
                    // 2 norte (-Z)
                    {{X0,Y0,Z0, 0,0}, {X0,Y1,Z0, 1,0}, {X1,Y1,Z0, 1,1}, {X1,Y0,Z0, 0,1}},
                    // 3 sur (+Z)
                    {{X0,Y0,Z1, 0,0}, {X1,Y0,Z1, 1,0}, {X1,Y1,Z1, 1,1}, {X0,Y1,Z1, 0,1}},
                    // 4 este (+X)
                    {{X1,Y0,Z0, 0,0}, {X1,Y1,Z0, 1,0}, {X1,Y1,Z1, 1,1}, {X1,Y0,Z1, 0,1}},
                    // 5 oeste (-X)
                    {{X0,Y0,Z0, 0,0}, {X0,Y0,Z1, 1,0}, {X0,Y1,Z1, 1,1}, {X0,Y1,Z0, 0,1}}
                };

                // Hacia donde mira cada cara, en el mismo orden que CARAS.
                // Sirve para dos cosas: saber que celda muestrear (la de al
                // lado, que es por donde entra la luz) y cuanto brillo
                // direccional le toca.
                static const int NORMAL[6][3] = {
                    { 0, 1, 0},   // 0 arriba
                    { 0,-1, 0},   // 1 abajo
                    { 0, 0,-1},   // 2 norte
                    { 0, 0, 1},   // 3 sur
                    { 1, 0, 0},   // 4 este
                    {-1, 0, 0}    // 5 oeste
                };
                // Mismos valores que el mallado del mundo (BRILLO_ARRIBA,
                // BRILLO_LADO y BRILLO_ABAJO): si se separaran, el bloque
                // cambiaria de tono al posarse.
                static const float BRILLO[6] = {
                    1.00f,   // arriba
                    0.50f,   // abajo
                    0.92f, 0.92f, 0.92f, 0.92f   // los cuatro lados
                };

                // La celda que ocupa el bloque ahora mismo, para muestrear
                // desde ella hacia cada cara.
                const int celdaX = (int)floorf(bx);
                const int celdaY = (int)floorf(by);
                const int celdaZ = (int)floorf(bz);

                for (int cara = 0; cara < 6; ++cara) {
                    const GLuint tex = g_textureManager->getBlockTexture(tipo, cara);
                    if (tex == 0) continue;

                    // La luz que le llega a ESTA cara: la del aire que la
                    // toca, no la del centro del bloque.
                    const float luz = luzDeCelda(celdaX + NORMAL[cara][0],
                                                 celdaY + NORMAL[cara][1],
                                                 celdaZ + NORMAL[cara][2])
                                      * BRILLO[cara];

                    std::vector<float>& v = carasPorTextura[tex];
                    for (int k = 0; k < 4; ++k) {
                        v.push_back(CARAS[cara][k][0]);
                        v.push_back(CARAS[cara][k][1]);
                        v.push_back(CARAS[cara][k][2]);
                        v.push_back(CARAS[cara][k][3]);
                        v.push_back(CARAS[cara][k][4]);
                        v.push_back(luz);   // r
                        v.push_back(luz);   // g
                        v.push_back(luz);   // b
                    }
                }
            };

            // Las ESTRUCTURAS enteras (arboles, columnas, puentes).
            for (const Fisica::PiezaCayendo& pz : g_piezasCayendo) {
                // ⭐ EL ARBOL QUE SE VENCE SE DIBUJA GIRADO.
                //
                // Cada bloque describe un arco alrededor del pie del tronco.
                // Con el angulo a 0 sale exactamente donde estaba (cos=1,
                // sen=0), asi que el mismo codigo vale para los dos casos y
                // no hace falta una rama aparte.
                const float c = pz.vuelca ? cosf(pz.angulo) : 1.0f;
                const float s = pz.vuelca ? sinf(pz.angulo) : 0.0f;

                for (const auto& pieza : pz.bloques) {
                    const float dy = (float)pieza.dy;

                    // Al girar, la altura se reparte entre lo que sigue
                    // siendo alto (cos) y lo que ya avanza en horizontal
                    // (sen). A 90 grados toda la altura es avance: el arbol
                    // esta tumbado.
                    const float altura  = dy * c;
                    const float avance  = dy * s;

                    // ⭐ SE DIBUJA CON EL RUMBO CONTINUO, NO CON EL EJE ENTERO.
                    //
                    // `volcarX/Z` solo puede valer -1, 0 o 1, asi que usarlo
                    // aqui hacia que el arbol se venciera SIEMPRE hacia una de
                    // cuatro direcciones. `rumboX/Z` lleva el angulo real, y es
                    // lo unico que hay que cambiar para que la caida se vea en
                    // cualquiera de los 360 grados.
                    //
                    // El aterrizaje sigue usando el eje entero (ver
                    // actualizarPiezasCayendo): los bloques tienen que acabar
                    // cuadrados en la rejilla, aunque hayan caido en diagonal.
                    acumularCubo(pieza.tipo,
                        pz.x + (float)pieza.dx + avance * pz.rumboX,
                        pz.y + altura,
                        pz.z + (float)pieza.dz + avance * pz.rumboZ);
                }
            }

            // Y los bloques sueltos.
            for (const Fisica::BloqueCayendo& b : g_bloquesCayendo) {
                acumularCubo(b.tipo, b.x, b.y, b.z);
            }

            // Un bind y un lote por TEXTURA, no por bloque.
            for (const auto& entrada : carasPorTextura) {
                const std::vector<float>& v = entrada.second;
                if (v.empty()) continue;

                g_textureManager->bindOptimized(entrada.first);
                glBegin(GL_QUADS);
                // 8 floats por vertice: x,y,z, u,v, r,g,b.
                for (size_t k = 0; k + 8 <= v.size(); k += 8) {
                    glColor3f(v[k + 5], v[k + 6], v[k + 7]);
                    glTexCoord2f(v[k + 3], v[k + 4]);
                    glVertex3f(v[k], v[k + 1], v[k + 2]);
                }
                glEnd();
            }

            // El color vuelve a blanco para lo que se dibuje despues: si no,
            // la ultima luz aplicada tenria el resto de la escena.
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        }

        // Re-habilitar culling y deshabilitar texturas para el resto del renderizado
        glEnable(GL_CULL_FACE);
        glDisable(GL_TEXTURE_2D);

        // Las hojas secas que caen y las que estan tiradas.
        if (opSi(Opciones::HOJAS_SECAS)) dibujarHojasSecas();

        // Renderizar partículas (en modo 3D)
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        g_gameState->particles.render();
        dibujarEspuma();
        glDisable(GL_BLEND);

        // La lluvia, el granizo, la nieve o el polvo del clima.
        {
            const auto tP0 = std::chrono::high_resolution_clock::now();
            dibujarPrecipitacion();
            g_usPrecipitacion += std::chrono::duration_cast<std::chrono::microseconds>(
                                     std::chrono::high_resolution_clock::now() - tP0).count();
            ++g_nPrecipitacion;
        }

        // La mano de cubos de antes ya no se dibuja: lo que se lleva en la
        // mano lo dibuja el cuerpo del jugador, con su modelo 3D
        // (dibujarItem3D), y con las dos a la vez el item salia duplicado.

        glDisable(GL_FOG);

        // Renderizar outline del bloque apuntado
        Vec3 rayOrigin = ojoDelJugador(g_gameState->player);
        Vec3 rayDirection = g_gameState->player.getForward();
        RaycastResult rayResult = raycastBlock(g_gameState->world, rayOrigin, rayDirection, 4.0f);


        // ELIMINADO: línea de depuración del raycast.
        // Dibujaba un rayo verde (al apuntar a un bloque) o rojo (al aire)
        // desde los ojos del jugador, más un punto amarillo en el impacto.
        // Era una ayuda de depuración que se veía en el juego normal.
        // El bloque apuntado se sigue indicando con renderBlockOutline().
        //
        // De paso se ahorra un raycast completo por frame: el de abajo
        // (rayResult) ya calculaba exactamente lo mismo.

        // ====================================================================
        // ⭐ VISTA PREVIA DE LA PIEZA QUE SE VA A COLOCAR
        // ====================================================================
        // Con una pieza de la mesa en la mano se dibuja, en lineas, donde
        // quedaria y COMO: girada segun la mirada y normal o cabeza abajo
        // segun a donde se apunte. Usa la MISMA funcion que colocar
        // (Formas::alColocar), asi que lo que se ve es lo que queda.
        if (rayResult.hit && !g_gameState->isPaused && !g_gameState->inventoryOpen) {
            const BlockType enManoV = g_gameState->inventory.getSelectedBlock();
            if (Formas::esPieza(enManoV) && opSi(Opciones::VISTA_PIEZA)) {
                float alturaV = rayOrigin.y + rayDirection.y * rayResult.distance - (float)rayResult.blockPos.y;
                alturaV = alturaV < 0.0f ? 0.0f : (alturaV > 1.0f ? 1.0f : alturaV);
                const BlockType comoQueda = Formas::alColocar(enManoV, rayDirection.x, rayDirection.z,
                                                              rayResult.normal.y, alturaV);
                const Vec3i donde = rayResult.previousPos;
                if (g_gameState->world.getBlock(donde.x, donde.y, donde.z) == BLOCK_AIR) {
                    float cajasV[4][6];
                    const int nV = Formas::cajasDePieza(comoQueda, cajasV);
                    const bool teniaTexV = glIsEnabled(GL_TEXTURE_2D);
                    glDisable(GL_TEXTURE_2D);
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    glLineWidth(1.5f);
                    glColor4f(1.0f, 1.0f, 1.0f, opF(Opciones::VISTA_PIEZA_OPACIDAD));
                    for (int q = 0; q < nV; ++q) {
                        const float x0 = donde.x + cajasV[q][0], y0 = donde.y + cajasV[q][1], z0 = donde.z + cajasV[q][2];
                        const float x1 = donde.x + cajasV[q][3], y1 = donde.y + cajasV[q][4], z1 = donde.z + cajasV[q][5];
                        glBegin(GL_LINE_LOOP);
                        glVertex3f(x0, y0, z0); glVertex3f(x1, y0, z0); glVertex3f(x1, y0, z1); glVertex3f(x0, y0, z1);
                        glEnd();
                        glBegin(GL_LINE_LOOP);
                        glVertex3f(x0, y1, z0); glVertex3f(x1, y1, z0); glVertex3f(x1, y1, z1); glVertex3f(x0, y1, z1);
                        glEnd();
                        glBegin(GL_LINES);
                        glVertex3f(x0, y0, z0); glVertex3f(x0, y1, z0);
                        glVertex3f(x1, y0, z0); glVertex3f(x1, y1, z0);
                        glVertex3f(x1, y0, z1); glVertex3f(x1, y1, z1);
                        glVertex3f(x0, y0, z1); glVertex3f(x0, y1, z1);
                        glEnd();
                    }
                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                    glLineWidth(1.0f);
                    if (teniaTexV) glEnable(GL_TEXTURE_2D);
                }
            }
        }
        // (Con la copa delante no hay cubo que marcar: el clic arranca hojas,
        // no ese bloque de detras. Ni contorno ni grietas sobre el follaje.)
        if (rayResult.hit && !rayResult.copaDelante() && !g_gameState->isPaused) {
            renderBlockOutline(rayResult.blockPos, g_gameState->player.position,
                               rayResult.normal);

            // Renderizar grietas si estamos minando este bloque
            if (g_gameState->isMining &&
                rayResult.blockPos.x == g_gameState->miningBlockPos.x &&
                rayResult.blockPos.y == g_gameState->miningBlockPos.y &&
                rayResult.blockPos.z == g_gameState->miningBlockPos.z) {
                renderBlockCrack(rayResult.blockPos, g_gameState->miningProgress);
            }
        }

        // ====================================================================
        // DEPURACIÓN DEL CHARACTER CONTROLLER (F3 / F4)
        // ====================================================================
        // Dibuja hitbox, vector de velocidad, dirección de movimiento y
        // normal de colisión. Sigue dentro del contexto 3D, así que las
        // líneas quedan en el espacio del mundo.
        //
        // El buffer es estático y de tamaño fijo: sin asignaciones dinámicas
        // por frame, tal y como exige el requisito de optimización.
        if (g_playerController && g_playerDebug.anyEnabled()) {
            static PlayerSys::DebugLine debugLines[32];
            const int count = g_playerDebug.buildLines(*g_playerController, debugLines, 32);

            if (count > 0) {
                glDisable(GL_TEXTURE_2D);
                glDisable(GL_LIGHTING);
                glDisable(GL_DEPTH_TEST);   // ver la hitbox a través del terreno
                glLineWidth(2.0f);

                glBegin(GL_LINES);
                for (int i = 0; i < count; ++i) {
                    const PlayerSys::DebugLine& L = debugLines[i];
                    glColor3f(L.r, L.g, L.b);
                    glVertex3f(L.from.x, L.from.y, L.from.z);
                    glVertex3f(L.to.x,   L.to.y,   L.to.z);
                }
                glEnd();

                glLineWidth(1.0f);
                glEnable(GL_DEPTH_TEST);
                glEnable(GL_TEXTURE_2D);
                glColor3f(1.0f, 1.0f, 1.0f);
            }
        }

        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, width, height, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();

        glDisable(GL_DEPTH_TEST);

        // ⭐ CROSSHAIR (Centro de mira)
        //
        // Mas pequena (se pidio): 5 px de brazo en vez de 10 y linea de 1.5.
        // Las coordenadas van a medio pixel para que la cruz caiga entera en
        // una fila y una columna de pixeles y no se emborrone entre dos.
        // Todo sale de OPCIONES > MIRA: tamano, grueso, hueco, punto, sombra,
        // color y opacidad. De fabrica es la de siempre: 5 px, 1,5, blanca.
        if (!g_gameState->isPaused && opSi(Opciones::MIRA_VER)) {
            const float BRAZO = (float)opN(Opciones::MIRA_TAMANO);
            const float HUECO = (float)opN(Opciones::MIRA_HUECO);
            const float grueso = Opciones::grosorLinea(g_opciones[Opciones::MIRA_GROSOR]);
            const float cr = opN(Opciones::MIRA_ROJO) / 255.0f, cg = opN(Opciones::MIRA_VERDE) / 255.0f,
                        cb = opN(Opciones::MIRA_AZUL) / 255.0f, ca = opF(Opciones::MIRA_OPACIDAD);
            const float cx = std::floor(width * 0.5f) + 0.5f;
            const float cy = std::floor(height * 0.5f) + 0.5f;
            const GLboolean teniaTex = glIsEnabled(GL_TEXTURE_2D), teniaBlend = glIsEnabled(GL_BLEND);
            glDisable(GL_TEXTURE_2D);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            auto cruz = [&](float dx, float dy, float extra) {
                glLineWidth(grueso + extra);
                glBegin(GL_LINES);
                if (HUECO <= 0.0f) {
                    glVertex2f(cx - BRAZO + dx, cy + dy); glVertex2f(cx + BRAZO + 1.0f + dx, cy + dy);
                    glVertex2f(cx + dx, cy - BRAZO + dy); glVertex2f(cx + dx, cy + BRAZO + 1.0f + dy);
                } else {
                    // Cuatro brazos separados del centro.
                    const float a = HUECO, b = HUECO + BRAZO;
                    glVertex2f(cx - b + dx, cy + dy); glVertex2f(cx - a + dx, cy + dy);
                    glVertex2f(cx + a + 1.0f + dx, cy + dy); glVertex2f(cx + b + 1.0f + dx, cy + dy);
                    glVertex2f(cx + dx, cy - b + dy); glVertex2f(cx + dx, cy - a + dy);
                    glVertex2f(cx + dx, cy + a + 1.0f + dy); glVertex2f(cx + dx, cy + b + 1.0f + dy);
                }
                glEnd();
                if (opSi(Opciones::MIRA_PUNTO)) {
                    glPointSize(grueso + 1.0f + extra);
                    glBegin(GL_POINTS);
                    glVertex2f(cx + dx, cy + dy);
                    glEnd();
                    glPointSize(1.0f);
                }
            };
            if (opSi(Opciones::MIRA_SOMBRA)) {       // un contorno oscuro: se ve sobre la nieve
                glColor4f(0.0f, 0.0f, 0.0f, 0.55f * ca);
                cruz(1.0f, 1.0f, 1.0f);
            }
            glColor4f(cr, cg, cb, ca);
            cruz(0.0f, 0.0f, 0.0f);
            glLineWidth(1.0f);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            if (teniaTex) glEnable(GL_TEXTURE_2D);
            if (!teniaBlend) glDisable(GL_BLEND);
        }

        // ====================================================================
        // HUD DE ESTADO DEL CHARACTER CONTROLLER (F3)
        // ====================================================================
        // ELIMINADO PARA SIEMPRE (pedido del jugador): las lineas verdes de
        // estado del controlador. Se dibujaban con letra de 1,3 px: motas verdes
        // ilegibles en mitad de la pantalla.

        if (!g_gameState->isPaused) {
            // ELIMINADO PARA SIEMPRE (pedido del jugador): el texto de depuracion
            // de la esquina superior izquierda -- posicion, direccion, yaw/pitch,
            // bloque apuntado, distancia, "Mirando" y "Vertical". Se dibujaba en
            // TODAS las partidas, encima del juego. No volver a ponerlo en el HUD.

            // ⭐⭐⭐ OVERLAY DE AGUA: Renderizar filtro azul cuando estás bajo el agua
            // IMAGEN > FILTRO BAJO EL AGUA (cuanto) y PANTALLA > TEXTURA / TINTE.
            const float filtroAgua = opF(Opciones::FILTRO_AGUA);
            if (g_gameState->player.isUnderwater && filtroAgua > 0.0f) {
                // Configurar OpenGL para overlay 2D
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_LIGHTING);
                glDisable(GL_FOG);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                // Matriz ortográfica 2D para fullscreen quad
                glMatrixMode(GL_PROJECTION);
                glPushMatrix();
                glLoadIdentity();
                glOrtho(0, width, height, 0, -1, 1);
                glMatrixMode(GL_MODELVIEW);
                glPushMatrix();
                glLoadIdentity();

                // ⭐ Renderizar textura de agua muy transparente con tinte azul
                // Si tienes textura de agua, úsala; si no, solo el filtro
                if (g_textureManager && opSi(Opciones::FILTRO_TEXTURA)) {
                    glEnable(GL_TEXTURE_2D);
                    GLuint waterTexture = g_textureManager->getBlockTexture(BLOCK_WATER, 0);
                    if (g_textureManager) g_textureManager->bindForUI(waterTexture);

                    // Color azul con transparencia muy alta (95% transparente)
                    glColor4f(0.3f, 0.5f, 1.0f, (std::min)(1.0f, 0.15f * filtroAgua)); // Azul muy transparente

                    glBegin(GL_QUADS);
                    glTexCoord2f(0, 0); glVertex2f(0, 0);
                    glTexCoord2f(width/64.0f, 0); glVertex2f(width, 0);
                    glTexCoord2f(width/64.0f, height/64.0f); glVertex2f(width, height);
                    glTexCoord2f(0, height/64.0f); glVertex2f(0, height);
                    glEnd();

                    glDisable(GL_TEXTURE_2D);
                }

                // ⭐ Filtro azul adicional encima para el efecto submarino
                if (opSi(Opciones::FILTRO_TINTE)) {
                    glColor4f(0.2f, 0.4f, 0.8f, (std::min)(1.0f, 0.25f * filtroAgua)); // Azul semi-transparente
                    glBegin(GL_QUADS);
                    glVertex2f(0, 0);
                    glVertex2f(width, 0);
                    glVertex2f(width, height);
                    glVertex2f(0, height);
                    glEnd();
                }

                // Restaurar matrices
                glPopMatrix();
                glMatrixMode(GL_PROJECTION);
                glPopMatrix();
                glMatrixMode(GL_MODELVIEW);

                glEnable(GL_DEPTH_TEST);
            }

            // EL PARPADEO (ver ModeloJugador::Parpadeo y parpados): los dos
            // parpados a la vez, el de arriba bajando y el de abajo subiendo,
            // con el borde en arco y difuminado. 0.18 s cada 3 a 6 s. Va
            // debajo del HUD, que no desaparece al parpadear.
            //
            // ⭐ Antes solo se veia el de arriba: el HUD se dibuja con
            // GL_CULL_FACE encendido, y el de abajo, con sus vertices en el
            // otro sentido, se descartaba entero. Aqui se apaga el recorte.
            {
                static ModeloJugador::Parpadeo parpadeo;
                const bool activo = !g_gameState->isPaused && !g_gameState->inventoryOpen &&
                                    !g_gameState->durmiendo && opSi(Opciones::PARPADEO_OJOS);
                const float c = activo ? parpadeo.avanzar(deltaTime) : 0.0f;
                if (c > 0.0f) {
                    const ModeloJugador::Parpados pp = ModeloJugador::parpados(c);
                    const GLboolean teniaCull = glIsEnabled(GL_CULL_FACE);
                    glDisable(GL_CULL_FACE);
                    glDisable(GL_TEXTURE_2D);
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                    const float H = (float)height, W = (float)width;
                    const float borde = H * 0.07f * opF(Opciones::PARPADEO_BORDE);
                    constexpr int TRAMOS = 32;
                    for (int lado = 0; lado < 2; ++lado) {
                        // El negro del parpado.
                        glBegin(GL_QUAD_STRIP);
                        for (int k = 0; k <= TRAMOS; ++k) {
                            const float u = (float)k / TRAMOS;
                            const float cubre = H * (lado == 0 ? pp.arriba : pp.abajo) -
                                                H * ModeloJugador::curvaParpado(u);
                            const float filo = cubre - borde > 0.0f ? cubre - borde : 0.0f;
                            glColor4f(0, 0, 0, 1);
                            glVertex2f(W * u, lado == 0 ? 0.0f : H);
                            glVertex2f(W * u, lado == 0 ? filo : H - filo);
                        }
                        glEnd();
                        // Y su borde, de negro a transparente.
                        glBegin(GL_QUAD_STRIP);
                        for (int k = 0; k <= TRAMOS; ++k) {
                            const float u = (float)k / TRAMOS;
                            const float cubre = H * (lado == 0 ? pp.arriba : pp.abajo) -
                                                H * ModeloJugador::curvaParpado(u);
                            const float filo = cubre - borde > 0.0f ? cubre - borde : 0.0f;
                            const float hasta = cubre > 0.0f ? cubre : 0.0f;
                            glColor4f(0, 0, 0, 1);
                            glVertex2f(W * u, lado == 0 ? filo : H - filo);
                            glColor4f(0, 0, 0, 0);
                            glVertex2f(W * u, lado == 0 ? hasta : H - hasta);
                        }
                        glEnd();
                    }
                    glColor4f(1, 1, 1, 1);
                    if (teniaCull) glEnable(GL_CULL_FACE);
                }
            }

            // Renderizar hotbar (salvo con el HUD oculto desde el menu de pausa;
            // el inventario abierto la necesita, asi que entonces se dibuja).
        g_tramoDibujo.corte(4); TiempoGPU::marca(9);
            const bool hudVisible = !g_hudOculto || g_gameState->inventoryOpen;

            // Los velos van a pantalla completa: sin escala.
            renderVeloTemperatura(width, height);
            renderVeloDeDano(width, height);

            // ================================================================
            // ⭐ EL HUD, MAS GRANDE (Y A LA MEDIDA DEL JUGADOR)
            // ================================================================
            // PEDIDO: "haz un poco mas grande el HUD del juego". Todo el HUD
            // (hotbar, barras, brujula, temperatura, aviso de F) se dibuja en
            // una pantalla VIRTUAL de width/e x height/e y se agranda e veces.
            // Asi cada pieza sigue pegada a su borde (la hotbar abajo al
            // centro, la temperatura arriba a la derecha) y crece junta, sin
            // tocar las cuentas de cada una. La hotbar no recibe clics, asi
            // que no hay rectangulos de clic que desalinear.
            // La escala sale de HUD > TAMANO DEL HUD (125 % por defecto).
            if (hudVisible) {
                const float e = Opciones::escalaHud(g_opciones);
                const int hw = (std::max)(1, (int)std::lround(width / e));
                const int hh = (std::max)(1, (int)std::lround(height / e));
                glMatrixMode(GL_MODELVIEW);
                glPushMatrix();
                glScalef(e, e, 1.0f);
                // Con el inventario abierto, no: su primera fila ES la hotbar (con la
                // casilla elegida marcada), y con el inventario a escala la ayuda de
                // abajo caia encima de ella (2026-12-12).
                if (Opciones::muestra(g_opciones, Opciones::HUD_HOTBAR) && !g_gameState->inventoryOpen)
                    renderHotbar(&g_gameState->inventory, hw, hh);
                renderVidaCuerpo(g_gameState, hw, hh, deltaTime);
                // Y encima de todo, la tecla F si se mira un pedacito del suelo.
                if (opSi(Opciones::HUD_AVISO)) renderAvisoRecoger(g_gameState, hw, hh);
                glMatrixMode(GL_MODELVIEW);
                glPopMatrix();
            }


            // (El recuadro con el icono plano del item en la esquina de
            // abajo a la derecha ya no se dibuja: el item se ve en 3D en la
            // mano del cuerpo. Era el cuadro vacio que quedaba en pantalla.)

            // ================================================================
            // ⭐ DORMIR: LA PANTALLA SE VA A NEGRO
            // ================================================================
            // Va DESPUES del HUD y de la mano a proposito: al dormir se apaga
            // la vista entera, no solo el mundo. Si el fundido fuera antes, la
            // hotbar y los corazones seguirian brillando sobre el negro.
            //
            // Y va antes de los avisos de guardado, que si tienen que verse
            // pase lo que pase.
            if (g_gameState->durmiendo) {
                const float osc = Dormir::Oscuridad(g_gameState->tiempoDurmiendo) *
                                  opF(Opciones::DORMIR_OSCURO);          // PANTALLA > NEGRO AL DORMIR
                if (osc > 0.001f) {
                    glDisable(GL_TEXTURE_2D);
                    glDisable(GL_DEPTH_TEST);
                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                    glColor4f(0.0f, 0.0f, 0.0f, osc);
                    glBegin(GL_QUADS);
                    glVertex2f(0.0f,          0.0f);
                    glVertex2f((float)width,  0.0f);
                    glVertex2f((float)width,  (float)height);
                    glVertex2f(0.0f,          (float)height);
                    glEnd();

                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                    glEnable(GL_TEXTURE_2D);
                    glEnable(GL_DEPTH_TEST);
                }
            }

            // ⭐ EL AVISO DE POR QUE NO SE PUEDE DORMIR
            //
            // Sale cuando el jugador pulsa Z donde no debe. Dice el motivo
            // concreto --sin techo, sin paredes, sin sitio-- porque "no puedes
            // dormir aqui" a secas deja al jugador probando a ciegas.
            if (g_gameState->avisoDormirTimer > 0.0f && opSi(Opciones::HUD_AVISO_DORMIR)) {
                const char* txt =
                    Dormir::TextoDeMotivo(g_gameState->motivoNoDormir);
                if (txt && *txt) {
                    // Se desvanece en el ultimo medio segundo.
                    float a = g_gameState->avisoDormirTimer;
                    if (a > 1.0f) a = 1.0f;

                    glEnable(GL_BLEND);
                    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                    const float ancho = (float)strlen(txt) * 12.0f;
                    const float cx = width * 0.5f - ancho * 0.5f;
                    const float cy = height * 0.62f;

                    // Fondo oscuro para que el texto se lea sobre cualquier
                    // terreno.
                    glDisable(GL_TEXTURE_2D);
                    glColor4f(0.0f, 0.0f, 0.0f, opF(Opciones::AVISO_DORMIR_FONDO) * a);
                    glBegin(GL_QUADS);
                    glVertex2f(cx - 12.0f, cy - 8.0f);
                    glVertex2f(cx + ancho + 12.0f, cy - 8.0f);
                    glVertex2f(cx + ancho + 12.0f, cy + 26.0f);
                    glVertex2f(cx - 12.0f, cy + 26.0f);
                    glEnd();

                    glColor4f(1.0f, 0.85f, 0.55f, a);
                    renderText(txt, cx, cy, 2.0f);
                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                }
            }

            // ⭐⭐⭐ INDICADOR VISUAL DE AUTO-GUARDADO ⭐⭐⭐
            if (g_gameState->showSavingIndicator && opSi(Opciones::HUD_GUARDADO)) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

                // Calcular alpha basado en timer (fade out)
                float alpha = g_gameState->savingIndicatorTimer / (float)opN(Opciones::GUARDADO_SEG);
                if (alpha > 1.0f) alpha = 1.0f;
                if (alpha < 0.0f) alpha = 0.0f;

                // Posición: esquina superior derecha
                float indicatorX = width - 200;
                float indicatorY = 20;
                float indicatorWidth = 180;
                float indicatorHeight = 40;

                // Fondo semi-transparente
                glColor4f(0.0f, 0.0f, 0.0f, 0.7f * alpha);
                glBegin(GL_QUADS);
                glVertex2f(indicatorX, indicatorY);
                glVertex2f(indicatorX + indicatorWidth, indicatorY);
                glVertex2f(indicatorX + indicatorWidth, indicatorY + indicatorHeight);
                glVertex2f(indicatorX, indicatorY + indicatorHeight);
                glEnd();

                // Borde verde
                glColor4f(0.0f, 1.0f, 0.0f, alpha);
                glLineWidth(2.0f);
                glBegin(GL_LINE_LOOP);
                glVertex2f(indicatorX, indicatorY);
                glVertex2f(indicatorX + indicatorWidth, indicatorY);
                glVertex2f(indicatorX + indicatorWidth, indicatorY + indicatorHeight);
                glVertex2f(indicatorX, indicatorY + indicatorHeight);
                glEnd();

                // Icono de guardado (disco)
                float iconX = indicatorX + 10;
                float iconY = indicatorY + 10;
                float iconSize = 20;

                glColor4f(0.0f, 1.0f, 0.0f, alpha);
                glBegin(GL_QUADS);
                // Rectángulo del disco
                glVertex2f(iconX, iconY);
                glVertex2f(iconX + iconSize, iconY);
                glVertex2f(iconX + iconSize, iconY + iconSize);
                glVertex2f(iconX, iconY + iconSize);
                glEnd();

                // ⭐ Texto "...Guardando" (limpio y discreto)
                glColor4f(1.0f, 1.0f, 1.0f, alpha);
                renderText("...Guardando", indicatorX + 40, indicatorY + 12, 16);

                glDisable(GL_BLEND);
            }
        }

        // ====================================================================
        // OVERLAY DE GUARDADO AL CERRAR (pantalla completa)
        // ====================================================================
        // El indicador de arriba es discreto (esquina) y el overlay grande
        // vive dentro del menú de pausa, así que al pulsar la X sin pausar
        // no se veía NADA: la ventana parecía congelada mientras guardaba.
        // Este overlay se dibuja siempre que haya un guardado en curso
        // dentro del mundo, y da la señal visual de que se está guardando.
        if (g_gameState->isSaving) {
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            const float cx = width / 2.0f;
            const float cy = height / 2.0f;

            // Oscurecer la escena (PANTALLA > FONDO AL GUARDAR)
            glColor4f(0.0f, 0.0f, 0.0f, opF(Opciones::OSCURO_GUARDAR));
            glBegin(GL_QUADS);
            glVertex2f(0, 0); glVertex2f((float)width, 0);
            glVertex2f((float)width, (float)height); glVertex2f(0, (float)height);
            glEnd();

            // Texto
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderText(g_gameState->quitAfterSave ? "GUARDANDO Y SALIENDO"
                                                  : "GUARDANDO MUNDO",
                       cx - 110.0f, cy - 40.0f, 18);

            // Barra de progreso: el timer arranca en savingTimer y baja a 0.
            // Se normaliza con el valor inicial real (0.45 al cerrar, 0.5 en
            // el menú de pausa) para que la barra llegue siempre al 100%.
            const float total = g_gameState->quitAfterSave ? 0.45f : 0.5f;
            float progress = 1.0f - (g_gameState->savingTimer / total);
            if (progress < 0.0f) progress = 0.0f;
            if (progress > 1.0f) progress = 1.0f;

            // Marco
            glColor4f(0.35f, 0.35f, 0.35f, 1.0f);
            glBegin(GL_QUADS);
            glVertex2f(cx - 152, cy);      glVertex2f(cx + 152, cy);
            glVertex2f(cx + 152, cy + 26); glVertex2f(cx - 152, cy + 26);
            glEnd();

            // Relleno
            glColor4f(0.15f, 0.9f, 0.3f, 1.0f);
            glBegin(GL_QUADS);
            glVertex2f(cx - 148, cy + 4);
            glVertex2f(cx - 148 + 296.0f * progress, cy + 4);
            glVertex2f(cx - 148 + 296.0f * progress, cy + 22);
            glVertex2f(cx - 148, cy + 22);
            glEnd();

            glDisable(GL_BLEND);
        }
        } // ⭐ FIN de renderizado solo para SCREEN_IN_GAME

        // Renderizar overlay de pausa (el frame de la captura de pantalla no:
        // la foto es del juego, sin los botones encima).
        if (g_gameState->isPaused && !g_capturaPedida) {
            // Desactivar culling para renderizado 2D
            glDisable(GL_CULL_FACE);

            // Habilitar blending para transparencia
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            // Overlay oscuro semi-transparente (0, 0, 0, 0.5 = 50% transparencia)
            glColor4f(0.0f, 0.0f, 0.0f, 0.5f);
            glBegin(GL_QUADS);
            glVertex2f(0, 0);
            glVertex2f(width, 0);
            glVertex2f(width, height);
            glVertex2f(0, height);
            glEnd();

            // Si está guardando, mostrar mensaje y no renderizar menú
            if (g_gameState->isSaving) {
                float centerX = width / 2.0f;
                float centerY = height / 2.0f;

                // Texto "GUARDANDO..."
                glColor4f(1.0f, 1.0f, 0.0f, 1.0f);  // Amarillo
                glBegin(GL_QUADS);
                glVertex2f(centerX - 150, centerY - 30);
                glVertex2f(centerX + 150, centerY - 30);
                glVertex2f(centerX + 150, centerY + 30);
                glVertex2f(centerX - 150, centerY + 30);
                glEnd();

                // Barra de progreso
                float progress = 1.0f - (g_gameState->savingTimer / 0.5f);
                glColor4f(0.0f, 1.0f, 0.0f, 0.8f);  // Verde
                glBegin(GL_QUADS);
                glVertex2f(centerX - 140, centerY + 50);
                glVertex2f(centerX - 140 + (280 * progress), centerY + 50);
                glVertex2f(centerX - 140 + (280 * progress), centerY + 70);
                glVertex2f(centerX - 140, centerY + 70);
                glEnd();
            } else {
                // Renderizar menú normal

            // Obtener posición del mouse para hover
            double mouseX, mouseY;
            glfwGetCursorPos(window, &mouseX, &mouseY);

            float centerX = width / 2.0f;
            float buttonWidth = 300.0f;
            float buttonHeight = 50.0f;
            float buttonSpacing = 60.0f;

            if (g_gameState->pauseMenuState == PAUSE_MENU_MAIN) {
                // Los 20 botones en pared de ladrillo (ver ui/MenuPausa.h).
                renderMenuPausa(width, height, (float)mouseX, (float)mouseY);

            } else if (g_gameState->pauseMenuState == PAUSE_MENU_GRAPHICS) {
                renderOpciones(width, height, (float)mouseX, (float)mouseY);

            } else if (g_gameState->pauseMenuState == PAUSE_MENU_SENSITIVITY) {
                renderAvatar(window, width, height, (float)mouseX, (float)mouseY);

            } else {
                // Estadisticas, logros, bugs, info, controles y acerca de.
                renderPantallaDePausa(width, height, (float)mouseX, (float)mouseY);
            }

            } // Fin del else (renderizar menú normal cuando no está guardando)

            // Deshabilitar blending
            glDisable(GL_BLEND);

            // Re-habilitar culling para el siguiente frame
            glEnable(GL_CULL_FACE);
        }

        // Renderizar inventario si está abierto
        if (g_gameState->inventoryOpen) {
            // SEGURIDAD: Asegurar que todo el estado de VBO esté limpio antes del inventario
            glDisableClientState(GL_VERTEX_ARRAY);
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glDisable(GL_TEXTURE_2D);

            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

            // ⭐ Mismo saneamiento de estado que la hotbar: sin alpha test
            // (recortaría los iconos), sin depth, y matriz de textura limpia.
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_ALPHA_TEST);
            glDisable(GL_LIGHTING);
            glDisable(GL_FOG);
            glDisable(GL_TEXTURE_GEN_S);
            glDisable(GL_TEXTURE_GEN_T);
            glMatrixMode(GL_TEXTURE);
            glLoadIdentity();
            glMatrixMode(GL_MODELVIEW);

            // ⭐ TODA LA PANTALLA DEL INVENTARIO, A ESCALA (InventarioLayout::
            // escalaPantalla). Dentro, `width` y `height` son los de la pantalla
            // de DISENO: cada medida de abajo crece sola, sin tocarla.
            g_escalaInv = InventarioLayout::escalaPantalla((float)width, (float)height);
            const int anchoRealInv = width, altoRealInv = height;
            glPushMatrix();
            glScalef(g_escalaInv, g_escalaInv, 1.0f);
            {
            const int width  = (std::max)(1, (int)std::lround(anchoRealInv / g_escalaInv));
            const int height = (std::max)(1, (int)std::lround(altoRealInv / g_escalaInv));

            // Overlay oscuro
            glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
            glBegin(GL_QUADS);
            glVertex2f(0, 0);
            glVertex2f(width, 0);
            glVertex2f(width, height);
            glVertex2f(0, height);
            glEnd();

            // Título "INVENTARIO"
            glColor4f(1.0f, 0.8f, 0.2f, 1.0f);
            renderText("INVENTARIO", width / 2.0f - 80, 50, 24);

            // ⭐ EN QUE FILA SE ESTA
            // El inventario baja sin fin, asi que conviene decir por donde
            // va uno y recordar que la rueda sirve para moverse.
            {
                char aviso[96];
                const int filaActual = g_gameState->inventory.scroll + 1;
                snprintf(aviso, sizeof(aviso),
                         "FILA %d   RUEDA PARA BAJAR", filaActual);
                glColor4f(0.7f, 0.7f, 0.7f, 1.0f);
                renderText(aviso, width / 2.0f - 110, 82, 14);
            }

            // Configuración de la cuadrícula: compartida con el clic y el
            // tooltip (ui/InventarioLayout.h), para que no se desajusten.
            using namespace InventarioLayout;
            const float START_X = startX((float)width);

            // ⭐ SE DIBUJA LA VENTANA DE FILAS QUE TOQUE
            //
            // El inventario no tiene fondo, asi que no se pintan "todos" los
            // slots: se pinta la ventana de cinco filas en la que esta el
            // scroll. Bajar con la rueda mueve esa ventana.
            const int filaPrimera = g_gameState->inventory.scroll;
            const int slotPrimero = filaPrimera * COLS;
            const int slotUltimo  = slotPrimero + ROWS * COLS;

            for (int slot = slotPrimero; slot < slotUltimo; slot++) {
                const int fila = slot / COLS - filaPrimera;
                int row = fila;
                int col = slot % COLS;

                float x = START_X + col * (SLOT_SIZE + SPACING);
                float y = START_Y + row * (SLOT_SIZE + SPACING);

                // Fondo del slot
                bool isSelected = (slot == g_gameState->inventory.selectedSlot);
                if (isSelected) {
                    glColor4f(0.6f, 0.6f, 0.2f, 0.9f);  // Amarillo si está seleccionado
                } else {
                    glColor4f(0.3f, 0.3f, 0.3f, 0.9f);  // Gris normal
                }

                glBegin(GL_QUADS);
                glVertex2f(x, y);
                glVertex2f(x + SLOT_SIZE, y);
                glVertex2f(x + SLOT_SIZE, y + SLOT_SIZE);
                glVertex2f(x, y + SLOT_SIZE);
                glEnd();

                // Borde del slot
                glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
                glLineWidth(2);
                glBegin(GL_LINE_LOOP);
                glVertex2f(x, y);
                glVertex2f(x + SLOT_SIZE, y);
                glVertex2f(x + SLOT_SIZE, y + SLOT_SIZE);
                glVertex2f(x, y + SLOT_SIZE);
                glEnd();

                // ⭐⭐⭐ RENDERIZAR ITEM CON TEXTURA REAL (como Minecraft) ⭐⭐⭐
                // at() es seguro aunque el slot aun no exista: devuelve una
                // casilla vacia en vez de leer fuera del vector.
                if (!g_gameState->inventory.at(slot).isEmpty()) {
                    BlockType blockType = g_gameState->inventory.at(slot).blockType;
                    int count = g_gameState->inventory.at(slot).count;

                    float iconSize = SLOT_SIZE * 0.7f;  // Más grande para ver mejor la textura
                    float iconX = x + (SLOT_SIZE - iconSize) / 2.0f;
                    float iconY = y + (SLOT_SIZE - iconSize) / 2.0f;

                    // ⭐ RENDERIZAR CON TEXTURA REAL del bloque
                    // Usa el MISMO ItemTextureManager que la hotbar.
                    // Antes llamaba a getBlockTexture(), así que los items de
                    // la carpeta Items/ (palo, carbón, zinc, cobre...) se veían
                    // con su textura de bloque en el inventario y con la de
                    // item en la hotbar — dos apariencias para el mismo objeto.
                    // Además no comprobaba texture != 0: con handle 0 dibujaba
                    // un cuadrado blanco sólido.
                    // Cubo isométrico 3D (bloques) o sprite plano (items).
                    // Misma función que la hotbar: un objeto se ve igual en
                    // los dos sitios.
                    drawItemIcon(blockType,
                                 iconX + iconSize * 0.5f,
                                 iconY + iconSize * 0.5f,
                                 iconSize);
                    // Sin rama de fallback por color: g_itemTextures.resolve()
                    // garantiza un handle válido (damero "missing" si el item
                    // no tiene textura), así que el caso "sin textura" ya no
                    // existe como estado de render.

                    // Mostrar cantidad
                    if (isInfiniteStack(count)) {
                        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                        drawInfinitySymbol(x + 14.0f, y + SLOT_SIZE - 11.0f, 16.0f);
                    } else if (count > 1) {
                        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                        char countText[16];
                        sprintf(countText, "%d", count);
                        renderText(countText, x + 5, y + SLOT_SIZE - 15, 12);
                    }
                }
            }

            // ⭐⭐⭐ RENDERIZAR GRID DE CRAFTEO 3x3 (A LA DERECHA DEL INVENTARIO) ⭐⭐⭐
            // (Con la mesa de refineria abierta, en su lugar va su pantalla.)
            if (g_refineria.abierta) {
                dibujarRefineria(window, width, height);
            } else if (g_hornoUI.abierto) {
                dibujarHorno(window, width, height);
            } else
            {
                const float CRAFT_START_X = craftStartX((float)width);  // A la derecha del inventario

                // Título "CRAFTEO"
                glColor4f(0.2f, 0.8f, 1.0f, 1.0f);
                renderText("CRAFTEO", CRAFT_START_X + 30, CRAFT_START_Y - 40, 20);

                // Renderizar grid de crafteo 3x3
                for (int i = 0; i < 9; i++) {
                    int row = i / 3;
                    int col = i % 3;

                    float x = CRAFT_START_X + col * (CRAFT_SLOT_SIZE + CRAFT_SPACING);
                    float y = CRAFT_START_Y + row * (CRAFT_SLOT_SIZE + CRAFT_SPACING);

                    // Fondo del slot
                    glColor4f(0.2f, 0.3f, 0.4f, 0.9f);  // Azul oscuro
                    glBegin(GL_QUADS);
                    glVertex2f(x, y);
                    glVertex2f(x + CRAFT_SLOT_SIZE, y);
                    glVertex2f(x + CRAFT_SLOT_SIZE, y + CRAFT_SLOT_SIZE);
                    glVertex2f(x, y + CRAFT_SLOT_SIZE);
                    glEnd();

                    // Borde del slot
                    glColor4f(0.6f, 0.8f, 1.0f, 1.0f);  // Azul claro
                    glLineWidth(2);
                    glBegin(GL_LINE_LOOP);
                    glVertex2f(x, y);
                    glVertex2f(x + CRAFT_SLOT_SIZE, y);
                    glVertex2f(x + CRAFT_SLOT_SIZE, y + CRAFT_SLOT_SIZE);
                    glVertex2f(x, y + CRAFT_SLOT_SIZE);
                    glEnd();

                    // Renderizar item en el slot
                    if (!g_gameState->craftingGrid.slots[i].isEmpty()) {
                        BlockType blockType = g_gameState->craftingGrid.slots[i].blockType;
                        int count = g_gameState->craftingGrid.slots[i].count;

                        float iconSize = CRAFT_SLOT_SIZE * 0.7f;
                        float iconX = x + (CRAFT_SLOT_SIZE - iconSize) / 2.0f;
                        float iconY = y + (CRAFT_SLOT_SIZE - iconSize) / 2.0f;

                        // Cubo isometrico 3D o sprite plano segun el tipo.
                        drawItemIcon(blockType,
                                     iconX + iconSize * 0.5f,
                                     iconY + iconSize * 0.5f,
                                     iconSize);

                        // Mostrar cantidad
                        if (isInfiniteStack(count)) {
                            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                            drawInfinitySymbol(x + 14.0f, y + CRAFT_SLOT_SIZE - 11.0f, 16.0f);
                        } else if (count > 1) {
                            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                            char countText[16];
                            sprintf(countText, "%d", count);
                            renderText(countText, x + 5, y + CRAFT_SLOT_SIZE - 15, 12);
                        }
                    }
                }

                // Flecha decorativa (indica resultado)
                float arrowX = CRAFT_START_X + CRAFT_GRID_SIZE + 15.0f;
                float arrowY = CRAFT_START_Y + CRAFT_GRID_SIZE / 2.0f - 10.0f;
                glColor4f(1.0f, 0.8f, 0.2f, 1.0f);
                renderText("=>", arrowX, arrowY, 24);

                // Slot de resultado (a la derecha de la flecha)
                float resultX = resultadoX((float)width);
                float resultY = RESULTADO_Y;

                // Fondo del slot de resultado
                glColor4f(0.2f, 0.6f, 0.2f, 0.9f);  // Verde
                glBegin(GL_QUADS);
                glVertex2f(resultX, resultY);
                glVertex2f(resultX + CRAFT_SLOT_SIZE, resultY);
                glVertex2f(resultX + CRAFT_SLOT_SIZE, resultY + CRAFT_SLOT_SIZE);
                glVertex2f(resultX, resultY + CRAFT_SLOT_SIZE);
                glEnd();

                // Borde del slot de resultado
                glColor4f(0.4f, 1.0f, 0.4f, 1.0f);  // Verde claro
                glLineWidth(3);
                glBegin(GL_LINE_LOOP);
                glVertex2f(resultX, resultY);
                glVertex2f(resultX + CRAFT_SLOT_SIZE, resultY);
                glVertex2f(resultX + CRAFT_SLOT_SIZE, resultY + CRAFT_SLOT_SIZE);
                glVertex2f(resultX, resultY + CRAFT_SLOT_SIZE);
                glEnd();

                // Renderizar resultado del crafteo
                if (!g_gameState->craftingResult.isEmpty()) {
                    BlockType resultType = g_gameState->craftingResult.blockType;
                    int resultCount = g_gameState->craftingResult.count;

                    float iconSize = CRAFT_SLOT_SIZE * 0.7f;
                    float iconX = resultX + (CRAFT_SLOT_SIZE - iconSize) / 2.0f;
                    float iconY = resultY + (CRAFT_SLOT_SIZE - iconSize) / 2.0f;

                    // Cubo isometrico 3D o sprite plano segun el tipo.
                    drawItemIcon(resultType,
                                 iconX + iconSize * 0.5f,
                                 iconY + iconSize * 0.5f,
                                 iconSize);

                    // Mostrar cantidad del resultado
                    if (resultCount > 1) {
                        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                        char countText[16];
                        sprintf(countText, "%d", resultCount);
                        renderText(countText, resultX + 5, resultY + CRAFT_SLOT_SIZE - 15, 12);
                    }
                }

                // Ayuda de crafteo
                glColor4f(0.6f, 0.8f, 1.0f, 1.0f);
                renderText("Coloca items aqui", CRAFT_START_X - 10, CRAFT_START_Y + CRAFT_GRID_SIZE + 15, 12);
                renderText("para craftear", CRAFT_START_X + 5, CRAFT_START_Y + CRAFT_GRID_SIZE + 32, 12);

                // ⭐ EL LIBRO DE RECETAS: el boton y, abierto, su panel debajo.
                dibujarLibro(window, width, height, altoRealInv);
            }

            // Mensajes de ayuda
            glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
            renderText("PRESIONA E PARA CERRAR", width / 2.0f - 140, height - 100, 16);
            renderText("1-9 O RUEDA DEL MOUSE PARA CAMBIAR SLOT", width / 2.0f - 240, height - 75, 16);

            // Instrucciones de crafteo
            glColor4f(0.2f, 0.8f, 1.0f, 1.0f);
            renderText("CRAFTEO: Clic IZQ = tomar/poner todo | Clic DER = tomar/poner mitad", width / 2.0f - 380, height - 50, 14);
            renderText("Mueve items entre slots con el cursor del mouse", width / 2.0f - 270, height - 30, 14);

            // El catalogo del creativo, a la izquierda del inventario.
            // (Con la mesa de refineria abierta no: su panel REFINAR Y CREAR va en
            // ese mismo sitio, a la izquierda, y quedaba debajo del catalogo.)
            if (g_gameState->currentGameMode == 1 && !g_refineria.abierta) dibujarCatalogo(window, (int)width);

            // ⭐⭐⭐ RENDERIZAR ITEM EN EL CURSOR (HELD SLOT) ⭐⭐⭐
            if (!g_gameState->heldSlot.isEmpty()) {
                double mouseX, mouseY;
                cursorInventario(window, &mouseX, &mouseY);

                const float HELD_SIZE = 40.0f;  // Tamaño del item en el cursor
                float heldX = (float)mouseX - HELD_SIZE / 2.0f;
                float heldY = (float)mouseY - HELD_SIZE / 2.0f;

                // Sombra del item
                glColor4f(0.0f, 0.0f, 0.0f, 0.5f);
                glBegin(GL_QUADS);
                glVertex2f(heldX + 2, heldY + 2);
                glVertex2f(heldX + HELD_SIZE + 2, heldY + 2);
                glVertex2f(heldX + HELD_SIZE + 2, heldY + HELD_SIZE + 2);
                glVertex2f(heldX + 2, heldY + HELD_SIZE + 2);
                glEnd();

                // Cubo isometrico 3D o sprite plano segun el tipo.
                drawItemIcon(g_gameState->heldSlot.blockType,
                             heldX + HELD_SIZE * 0.5f,
                             heldY + HELD_SIZE * 0.5f,
                             HELD_SIZE);

                // Mostrar cantidad del item en el cursor
                if (isInfiniteStack(g_gameState->heldSlot.count)) {
                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                    drawInfinitySymbol(heldX + 14.0f, heldY + HELD_SIZE - 8.0f, 16.0f);
                } else if (g_gameState->heldSlot.count > 1) {
                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                    char countText[16];
                    sprintf(countText, "%d", g_gameState->heldSlot.count);
                    renderText(countText, heldX + 5, heldY + HELD_SIZE - 12, 12);
                }
            }

            // ================================================================
            // ⭐⭐ EL NOMBRE DEL ITEM BAJO EL RATON
            // ================================================================
            // PEDIDO: "que cuando pasas el cursor encima de la casilla del
            // item te muestre su nombre en una mini seccion abajo que se
            // sobrepondra del inventario, o sea tapara levemente lo que este
            // atras de el".
            //
            // Vale para todo lo que tenga casilla: inventario, rejilla de
            // crafteo y resultado. Va lo ULTIMO del inventario para quedar
            // encima de todo. No sale mientras se arrastra un item: el que
            // va en el cursor taparia la casilla y el nombre estorbaria.
            //
            // El fondo es casi opaco (0.88): tapa lo de atras lo bastante
            // para leer el nombre sobre cualquier icono, pero se intuye que
            // el inventario sigue debajo.
            if (g_gameState->heldSlot.isEmpty()) {
                double mx, my;
                cursorInventario(window, &mx, &my);

                Casilla c = casillaBajoCursor(
                    (float)mx, (float)my, (float)width,
                    g_gameState->inventory.scroll,
                    g_gameState->inventory.total());

                BlockType tipo = BLOCK_AIR;
                if (c.zona == Zona::INVENTARIO)
                    tipo = g_gameState->inventory.at(c.indice).blockType;
                else if (c.zona == Zona::CRAFTEO)
                    tipo = g_gameState->craftingGrid.slots[c.indice].blockType;
                else if (c.zona == Zona::RESULTADO)
                    tipo = g_gameState->craftingResult.blockType;
                // Y lo del catalogo del creativo.
                if (g_gameState->currentGameMode == 1 && !g_refineria.abierta) {
                    BlockType tc = BLOCK_AIR;
                    float cx = 0.0f, cy = 0.0f, cl = 0.0f;
                    if (catalogoBajoCursor((float)mx, (float)my, (int)width, tc, cx, cy, cl)) {
                        tipo = tc;
                        c.zona = Zona::INVENTARIO; c.indice = 0;
                        c.x = cx; c.y = cy; c.lado = cl;
                    }
                }
                // Y lo del libro de recetas (ingredientes y resultado).
                if (g_libro.abierto && !g_refineria.abierta && !g_hornoUI.abierto) {
                    BlockType tl = BLOCK_AIR;
                    float lx = 0.0f, ly = 0.0f, ll = 0.0f;
                    if (libroBajoCursor((float)mx, (float)my, (int)width, (int)height, tl, lx, ly, ll)) {
                        tipo = tl;
                        c.zona = Zona::INVENTARIO; c.indice = 0;
                        c.x = lx; c.y = ly; c.lado = ll;
                    }
                }

                const char* nombre = (tipo != BLOCK_AIR)
                                   ? NombreItem::nombreDeItem(tipo) : nullptr;
                if (nombre) {
                    const Etiqueta e = colocarEtiqueta(
                        c, (int)strlen(nombre), (float)width, (float)height);

                    glDisable(GL_TEXTURE_2D);

                    // Fondo: casi negro con un punto de azul, como la noche
                    // del juego, para que no parezca un hueco.
                    glColor4f(0.04f, 0.04f, 0.08f, 0.88f);
                    glBegin(GL_QUADS);
                    glVertex2f(e.x,           e.y);
                    glVertex2f(e.x + e.ancho, e.y);
                    glVertex2f(e.x + e.ancho, e.y + e.alto);
                    glVertex2f(e.x,           e.y + e.alto);
                    glEnd();

                    // Borde fino y claro: separa la etiqueta de las casillas
                    // grises de debajo.
                    glColor4f(0.85f, 0.75f, 0.45f, 0.9f);
                    glLineWidth(1.0f);
                    glBegin(GL_LINE_LOOP);
                    glVertex2f(e.x,           e.y);
                    glVertex2f(e.x + e.ancho, e.y);
                    glVertex2f(e.x + e.ancho, e.y + e.alto);
                    glVertex2f(e.x,           e.y + e.alto);
                    glEnd();

                    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                    renderText(nombre, e.x + TOOLTIP_PAD_X, e.y + TOOLTIP_PAD_Y,
                               TOOLTIP_TEXTO);
                }
            }
            }   // la pantalla de diseno
            glPopMatrix();

            glDisable(GL_BLEND);
            glEnable(GL_CULL_FACE);

            // ⭐⭐⭐ RESTAURAR GL_ALPHA_TEST
            //
            // BUG QUE ESTO CORRIGE (cuadrados negros en la hierba corta al
            // abrir el inventario):
            // Arriba se hace glDisable(GL_ALPHA_TEST) para que el alpha test
            // no recorte los iconos del inventario. Pero NO se volvía a
            // activar, y este bloque se ejecuta DESPUÉS del render del mundo.
            //
            // En el frame siguiente el terreno se dibujaba sin alpha test, así
            // que los píxeles transparentes de los sprites en cruz (hierba
            // corta) dejaban de descartarse y el blending los mezclaba como
            // NEGRO: de ahí los cuadrados negros alrededor de cada mata.
            //
            // Se restauran los mismos valores que fija el arranque del motor.
            glEnable(GL_ALPHA_TEST);
            glAlphaFunc(GL_GREATER, 0.1f);
        }

        glEnable(GL_DEPTH_TEST);

        } // Fin de SCREEN_IN_GAME

            // Profiler (F7): alimentar las metricas del frame y dibujar el
            // overlay. Sin esto el Profiler se compilaba pero no medía nada.
            {
                Profiler::FrameStats stats;
                stats.fps = (deltaTime > 0.0f) ? (float)(1.0 / deltaTime) : 0.0f;
                stats.frameTimeMs = (float)(deltaTime * 1000.0);
                stats.cpuTimeMs = (float)(physics_ms + chunks_ms + render_ms);
                if (g_gameState) {
                    stats.totalChunks = (int)g_gameState->world.getChunkCount();
                }
                Profiler::updateStats(stats);
                Profiler::endFrame();
                if (Profiler::isVisible()) {
                    int fbW = 0, fbH = 0;
                    glfwGetFramebufferSize(window, &fbW, &fbH);
                    Profiler::ProfilerManager::getInstance()->renderOverlay(fbW, fbH);
                }
            }

            // ⭐ EL SWAP SE MIDE APARTE
            //
            // Es el sospechoso numero uno cuando los FPS se quedan clavados en
            // una cifra sospechosamente redonda: si el driver esta esperando al
            // refresco del monitor, TODO el tiempo sobrante aparece aqui y no
            // en fisica, chunks ni render. Sin medirlo por separado, un motor
            // que espera y un motor saturado se ven exactamente igual.
            // La saturacion de las opciones, sobre TODO: mundo, cuerpo,
            // items, hotbar, inventario y menus (ver PaseSaturacion.h).
            {
                const float sat = g_opciones[Opciones::SATURACION] / 100.0f;
                if (std::fabs(sat - 1.0f) > 0.01f) {
                    int fw = 0, fh = 0;
                    glfwGetFramebufferSize(window, &fw, &fh);
                    if (g_paseSaturacion.aplicar(fw, fh, sat) && g_textureManager)
                        g_textureManager->invalidateBindCache();
                }
            }
        g_tramoDibujo.corte(5, true);   // el ultimo del cuadro (ver TramoStream)
            guardarCapturaSiSePidio(window);   // boton CAPTURA DE PANTALLA de la pausa
            static long long cuadrosBanco = 0;
            static double primerCuadroBanco = glfwGetTime();
            ++cuadrosBanco;
            if (benchFotoStr && !benchFotoHecha && ((benchFotoEn > 0.0 && glfwGetTime() > benchFotoEn) || glfwGetTime() - benchInicio > benchFotoSeg) &&
                g_gameState && g_gameState->screenState == SCREEN_IN_GAME) {
                benchFotoHecha = true;
                std::cout << "[BENCH] foto " << (escribirFrameEnPNG(window, benchFotoStr) ? "guardada" : "FALLIDA")
                          << ": " << benchFotoStr << std::endl;
                // Junto a la foto, donde estaba el jugador y cuanto mundo habia
                // cargado: para saber leer una foto que sale sin terreno.
                {
                    std::ofstream nota(std::string(benchFotoStr) + ".txt");
                    const Vec3 pj = g_gameState->player.position;
                    nota << "pos " << pj.x << " " << pj.y << " " << pj.z
                         << " | chunks " << g_gameState->world.getChunkCount()
                         << " | agua " << aguaAqui() << " nieve " << nieveAqui() << " mojado " << g_mojadoLluvia
                         << " | segundos " << (glfwGetTime() - benchInicio)
                         << " | minerales: " << g_minChunks.load() << " chunks, " << g_minCristales.load()
                         << " cristales, " << g_minMicros.load() / 1000 << " ms | dibujados " << g_minDibujados.load()
                         << " sinTextura " << g_minSinTextura.load() << " (especie " << g_minEspecieSinTextura.load()
                         << ") excepciones " << g_minExcepciones.load() << " | cuadros " << cuadrosBanco << " (" << (int)((double)cuadrosBanco / (std::max)(0.001, glfwGetTime() - primerCuadroBanco))
                         << " FPS de media, objetivo " << g_perfil.fpsMinimo << ", distancia " << g_gameState->renderDistance << ")"
                         << " | stream(ms media/peor):"
                         << " integrar " << g_tramoStream.ms[0] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[0]
                         << " escanear " << g_tramoStream.ms[1] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[1]
                         << " descargar " << g_tramoStream.ms[2] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[2]
                         << " lista " << g_tramoStream.ms[3] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[3]
                         << " subir " << g_tramoStream.ms[4] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[4]
                         << " encolar " << g_tramoStream.ms[5] / (double)(std::max)(1LL, g_tramoStream.n) << "/" << g_tramoStream.peor[5]
                         << " | dibujo(ms): previo " << g_tramoDibujo.ms[1] / (double)(std::max)(1LL, g_tramoDibujo.n)
                         << " fauna " << g_tramoDibujo.ms[2] / (double)(std::max)(1LL, g_tramoDibujo.n)
                         << " cuerpo " << g_tramoDibujo.ms[0] / (double)(std::max)(1LL, g_tramoDibujo.n)
                         << " items " << g_tramoDibujo.ms[3] / (double)(std::max)(1LL, g_tramoDibujo.n)
                         << " juntos+lluvia " << g_tramoDibujo.ms[4] / (double)(std::max)(1LL, g_tramoDibujo.n)
                         << " hud " << g_tramoDibujo.ms[5] / (double)(std::max)(1LL, g_tramoDibujo.n) << " | "
                         << " versionForma " << modeloImportado().versionForma << " | items " << g_gameState->items.size() << " (" << censoItemsBanco(g_gameState) << ") " << " evitados " << g_encargosEvitados << " aplazados " << g_malladosAplazados << " | mallados cerca/medio/lejos " << g_malladosPorDistancia[0] << "/" << g_malladosPorDistancia[1] << "/" << g_malladosPorDistancia[2] << " sinVecinos " << g_malladosPorDistancia[3] << " remallados " << g_malladosPorDistancia[4] << " | precipitacion " << (g_nPrecipitacion ? (double)g_usPrecipitacion / (double)g_nPrecipitacion / 1000.0 : 0.0) << " ms/cuadro"
                         << " mallados " << g_nMalladoWorker.load() << " quitadas " << g_rocaQuitada.size() << std::endl;
                }
            }
            {
                const auto tSwap = std::chrono::high_resolution_clock::now();
                TiempoGPU::marca(10);
                glfwSwapBuffers(window);
                if (g_marcarPrimerCuadroDelMundo > 0 && g_gameState &&
                    g_gameState->screenState == SCREEN_IN_GAME &&
                    --g_marcarPrimerCuadroDelMundo == 0) {
                    marcaDeArranque("mundo: primer cuadro dentro del mundo (tras el swap)");
                }
                TiempoGPU::finCuadro();
                TiempoGPU::marca(0);
                swap_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::high_resolution_clock::now() - tSwap).count();
            }
            glfwPollEvents();

            // LIMITE DE FPS (opcion). Se espera hasta la hora del siguiente
            // frame; si ya va tarde, no se intenta recuperar el retraso.
            {
                using Reloj = std::chrono::steady_clock;
                static Reloj::time_point proximo = Reloj::now();
                // RENDIMIENTO > FPS EN PAUSA: en pausa o en los menus, otro tope.
                int limite = Opciones::limiteFps(g_opciones);
                // (La pantalla de carga NO: ahi cada cuadro genera terreno, y
                // frenarla haria tardar mas en entrar al mundo.)
                const bool enPausa = g_gameState && g_gameState->screenState != SCREEN_LOADING &&
                                     (g_gameState->isPaused || g_gameState->screenState != SCREEN_IN_GAME);
                if (enPausa && Opciones::fpsEnPausa(g_opciones) > 0) limite = Opciones::fpsEnPausa(g_opciones);
                const Reloj::time_point ahora = Reloj::now();
                if (limite > 0) {
                    const auto paso = std::chrono::nanoseconds(1000000000LL / limite);
                    proximo += paso;
                    if (proximo < ahora) proximo = ahora;
                    else {
                        // A 200 FPS el cuadro es de 5 ms y Windows se pasa
                        // hasta ~1 ms al despertar: se duerme hasta 1,2 ms
                        // antes y el resto se apura cediendo el hilo, asi el
                        // tope cae en 200 y no en ~170.
                        const auto margen = std::chrono::microseconds(1200);
                        if (proximo - ahora > margen) std::this_thread::sleep_until(proximo - margen);
                        while (Reloj::now() < proximo) std::this_thread::yield();
                    }
                } else {
                    proximo = ahora;
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "\n╔════════════════════════════════════════╗" << std::endl;
        std::cerr << "║  ❌ ERROR CRÍTICO EN EL JUEGO          ║" << std::endl;
        std::cerr << "╚════════════════════════════════════════╝" << std::endl;
        std::cerr << "Tipo: " << typeid(e).name() << std::endl;
        std::cerr << "Mensaje: " << e.what() << std::endl;
        std::cerr << "\n⚠️ Intentando guardar el mundo antes de cerrar..." << std::endl;

        // Intento de guardado de emergencia
        if (g_gameState && !g_gameState->currentWorldName.empty()) {
            try {
                saveWorld(g_gameState);
                std::cerr << "✅ Mundo guardado exitosamente!" << std::endl;
            } catch (...) {
                std::cerr << "❌ No se pudo guardar el mundo" << std::endl;
            }
        }

        std::cerr << "Reporta este error en:" << std::endl;
        std::cerr << "   https://github.com/IkerCortes01/Voxel-World/issues" << std::endl;
        fatalError("Voxel World - Error critico",
                   std::string("El juego se detuvo por un error inesperado:\n") + e.what()
                   + "\n\nSe intento guardar el mundo antes de cerrar.");
    } catch (...) {
        std::cerr << "\n╔════════════════════════════════════════╗" << std::endl;
        std::cerr << "║  ❌ ERROR DESCONOCIDO CRÍTICO          ║" << std::endl;
        std::cerr << "╚════════════════════════════════════════╝" << std::endl;

        // Intento de guardado de emergencia
        if (g_gameState && !g_gameState->currentWorldName.empty()) {
            try {
                saveWorld(g_gameState);
                std::cerr << "✅ Mundo guardado exitosamente!" << std::endl;
            } catch (...) {
                std::cerr << "❌ No se pudo guardar el mundo" << std::endl;
            }
        }

        fatalError("Voxel World - Error critico",
                   "El juego se detuvo por un error desconocido.\n"
                   "Se intento guardar el mundo antes de cerrar.");
    }

    // ⭐ GUARDAR MUNDO ANTES DE CERRAR (guardado normal)
    //
    // Mismas condiciones estrictas que el guardado de emergencia: solo si
    // seguimos dentro del mundo Y su carpeta existe. Sin esto, cerrar tras
    // haber borrado mundos desde el menú recreaba la carpeta eliminada y el
    // mundo reaparecía en la lista al volver a abrir el juego.
    //
    // (Cuando el cierre viene de la X, el bucle ya guardó y dejó
    //  currentWorldName vacío, así que aquí no se repite el trabajo.)
    if (g_gameState && !g_gameState->currentWorldName.empty()
                    && g_gameState->screenState == SCREEN_IN_GAME) {
        std::error_code ec;
        const std::filesystem::path wp =
            std::filesystem::path("saves") / g_gameState->currentWorldName;

        if (std::filesystem::exists(wp, ec) && !ec) {
            std::cout << "\n=== GUARDANDO MUNDO AL CERRAR ===" << std::endl;
            try {
                saveWorld(g_gameState);
                std::cout << "Mundo guardado exitosamente!" << std::endl;
            } catch (const std::exception& e) {
                std::cerr << "❌ Error al guardar: " << e.what() << std::endl;
            }
        } else {
            std::cout << "El mundo ya no existe en disco: no se recrea." << std::endl;
        }
    }

    // Limpiar memoria de forma segura
    std::cout << "Liberando recursos..." << std::endl;
    // ⭐ EL CIERRE NO PUEDE COLGARSE (2026-12-05). MEDIDO en el banco: 2 de ~10
    // cierres se quedaban parados aqui, con el mundo YA guardado. Cada paso
    // deja su nombre en `g_faseCierre`; si en 8 s no se ha terminado, un hilo
    // vigia escribe en que paso se atasco y termina el proceso (nada se pierde:
    // el guardado ya ocurrio). Asi el juego nunca queda vivo en segundo plano.
    static std::atomic<const char*> g_faseCierre{"inicio"};
    std::thread([] {
        std::this_thread::sleep_for(std::chrono::seconds(8));
        std::cout << "[CIERRE] atascado en: " << g_faseCierre.load() << " -- se termina el proceso" << std::endl;
        std::cout.flush();
        TerminateProcess(GetCurrentProcess(), 0);
    }).detach();

    g_faseCierre = "sonidos";
    if (g_soundManager) {
        delete g_soundManager;
        g_soundManager = nullptr;
    }

    Muestreo::informe();    // VW_MUESTREO=1: antes de destruir nada
    // Cerrar el audio antes que nada: el callback de waveOut corre en otro
    // hilo y podría tocar estructuras que estamos a punto de destruir.
    g_faseCierre = "mezclador";
    // Por si se cierra antes de que el dispositivo acabara de abrirse: sin
    // esto, shutdown() no lo veria abierto y quedaria sin cerrar.
    if (g_audioDeArranque.hilo.joinable()) g_audioDeArranque.hilo.join();
    g_audioMixer.shutdown();
    g_faseCierre = "musica (MCI)";
    g_musica.cerrar();     // MCI, antes de salir: en la destruccion de estaticos se colgaba
    g_faseCierre = "hornos";
    sonarHornos(nullptr, 0.0f, true);     // y el sonido del horno, igual
    g_faseCierre = "avatar";
    guardarAvatar();

    // Liberar el character controller ANTES que GameState: el adaptador de
    // mundo guarda un puntero a g_gameState->world.
    g_faseCierre = "controlador";
    if (g_playerController) {
        delete g_playerController;
        g_playerController = nullptr;
    }
    if (g_worldQuery) {
        delete g_worldQuery;
        g_worldQuery = nullptr;
    }

    g_faseCierre = "estado del juego (hilos del mundo)";
    if (g_gameState) {
        delete g_gameState;
        g_gameState = nullptr;
    }

    g_faseCierre = "texturas";
    if (g_textureManager) {
        delete g_textureManager;
        g_textureManager = nullptr;
    }

    g_faseCierre = "ventana";
    CuerpoEnFondo::esperar();   // si aun llenaba la cache, antes de cerrar GLFW
    glfwDestroyWindow(window);
    glfwTerminate();

    std::cout << "Juego cerrado correctamente!" << std::endl;

    // ⭐ SALIR YA. Despues de este punto solo quedaban los destructores de
    // los objetos globales, y la ventana se quedaba mas de un minuto cerrandose
    // (medido: el proceso seguia vivo 60 s despues de este mensaje). Todo lo
    // que hay que guardar ya esta guardado arriba; lo demas lo libera Windows.
    std::fflush(stdout);
    std::fflush(stderr);
    std::_Exit(0);
}
