// ============================================================================
// ⭐ AMBIENTE -- CLIMA, OCEANO, ESPUMA, PRECIPITACION Y CIELO
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// FUNCION MAIN
// ============================================================================

// Envoltorio no-plantilla para el adaptador de fisica: consulta el mundo real
// para conocer los vecinos del bloque (son los que definen su forma).
bool nopalHitboxMundo(BlockType type, int x, int y, int z,
                      float& minX, float& minY, float& minZ,
                      float& maxX, float& maxY, float& maxZ) {
    if (!g_gameState) return false;

    auto vecino = [&](int dx, int dy, int dz) {
        return g_gameState->world.getBlock(x + dx, y + dy, z + dz);
    };

    // ------------------------------------------------------------------
    // RAMA: la caja envuelve el nucleo Y los brazos conectados
    // ------------------------------------------------------------------
    // El mesher dibuja un nucleo de 4/16 y un brazo hacia cada vecino
    // encadenado. La colision usa EXACTAMENTE el mismo criterio, asi que
    // el jugador choca justo donde ve la madera: si la rama se prolonga
    // hacia el este, su caja llega hasta el borde este del voxel.
    // La RAIZ usa el mismo criterio, con su propio grosor (4, 8, 12 o 16) y
    // su propia regla de conexion: se agarra al suelo, no a las hojas.
    if (isRama(type) || esRaiz(type)) {
        const bool raiz = esRaiz(type);
        const float G = raiz ? (float)grosorRaiz(type) / 16.0f
                             : 4.0f / 16.0f;
        const float n0 = 0.5f - G * 0.5f;
        const float n1 = 0.5f + G * 0.5f;

        minX = n0; maxX = n1;
        minY = n0; maxY = n1;
        minZ = n0; maxZ = n1;

        auto une = [&](int dx, int dy, int dz) {
            const BlockType v = vecino(dx, dy, dz);
            return raiz ? raizEncadena(v) : ramaEncadena(v);
        };

        if (une( 1, 0, 0)) maxX = 1.0f;
        if (une(-1, 0, 0)) minX = 0.0f;
        if (une( 0, 1, 0)) maxY = 1.0f;
        if (une( 0,-1, 0)) minY = 0.0f;
        if (une( 0, 0, 1)) maxZ = 1.0f;
        if (une( 0, 0,-1)) minZ = 0.0f;
        return true;
    }

    return nopalHitboxCon(type, vecino,
        x, y, z, minX, minY, minZ, maxX, maxY, maxZ);
}

// ============================================================================
// EL CLIMA, CADA FRAME
// ============================================================================
// Lee el clima del bioma (cada 2 s: GetColumnData evalua la columna entera),
// saca el tiempo que hace donde esta el jugador, y mira que rayos se ven y
// que truenos llegan en este frame. Ver Clima.h.
void actualizarClima() {
    if (!g_gameState) return;
    const double t = g_horaDelMundoSegundos;
    const Vec3& pie = g_gameState->player.position;

    // VOXELWORLD_CLIMA=<numero o nombre> clava un tiempo: sirve para ver cada
    // tormenta sin esperar a que toque.
    static bool leido = false;
    if (!leido) {
        leido = true;
        if (const char* f = getenv("VOXELWORLD_CLIMA")) {
            std::string pedido(f);
            for (char& ch : pedido) ch = (ch == '_') ? ' ' : (char)toupper((unsigned char)ch);
            for (int k = 0; k < Clima::NUM_TIPOS; ++k)
                if (pedido == Clima::nombre(k) || pedido == std::to_string(k)) g_clima.forzado = k;
            if (g_clima.forzado >= 0)
                std::cout << "[CLIMA] Clavado en " << Clima::nombre(g_clima.forzado) << std::endl;
        }
    }

    if (std::fabs(t - g_clima.tLugar) > 2.0) {
        g_clima.tLugar = t;
        if (auto* gen = g_gameState->world.getWorldGen()) {
            const auto col = gen->GetColumnData((int)std::floor(pie.x), (int)std::floor(pie.z));
            float temp = col.climate.temperature;
            // En lo alto hace frio: en las cumbres la lluvia es nieve.
            if (pie.y > 110.0f) temp -= (pie.y - 110.0f) / 160.0f;
            g_clima.lugar.temperatura = Clima::sat(temp);
            g_clima.lugar.humedad = Clima::sat(col.climate.humidity);
        }
    }

    // ⭐ EL CLIMA DE CADA REGION, MEDIDO EN SU CENTRO (ver Clima::perfilEnLugares).
    // Cinco columnas alrededor del centro, promediadas: un rio o una loma no
    // deciden el tiempo de 640 bloques. Se guardan las ultimas regiones.
    struct LugarRegion { int64_t i, j; Clima::Lugar l; };
    static LugarRegion cache[16];
    static int nCache = 0, proximo = 0;
    static int semillaCache = 0;
    if (semillaCache != g_gameState->world.getSeed()) { semillaCache = g_gameState->world.getSeed(); nCache = 0; }
    auto lugarDe = [&](int64_t i, int64_t j) -> Clima::Lugar {
        for (int k = 0; k < nCache; ++k) if (cache[k].i == i && cache[k].j == j) return cache[k].l;
        Clima::Lugar l = g_clima.lugar;
        if (auto* gen = g_gameState->world.getWorldGen()) {
            const double cx = Clima::centroRegion(i), cz = Clima::centroRegion(j);
            static const double D[5][2] = { { 0, 0 }, { 160, 0 }, { -160, 0 }, { 0, 160 }, { 0, -160 } };
            float temp = 0.0f, hum = 0.0f;
            for (const auto& d : D) {
                const auto col = gen->GetColumnData((int)std::floor(cx + d[0]), (int)std::floor(cz + d[1]));
                temp += col.climate.temperature;
                hum += col.climate.humidity;
            }
            l.temperatura = Clima::sat(temp / 5.0f);
            l.humedad = Clima::sat(hum / 5.0f);
        }
        cache[proximo] = { i, j, l };
        proximo = (proximo + 1) % 16;
        if (nCache < 16) ++nCache;
        return l;
    };

    // OPCIONES > CLIMA > CLIMA: AUTOMATICO deja el de siempre; cualquier otro
    // lo clava, como el clima forzado.
    const int fijo = Opciones::climaFijo(g_opciones);
    const int forzado = fijo >= 0 ? fijo : g_clima.forzado;
    Clima::Perfil meta;
    int tipo = forzado;
    if (forzado >= 0) meta = Clima::perfilDe(forzado);
    else meta = Clima::perfilEnLugares(t, pie.x, pie.z, lugarDe, &tipo);
    // En lo alto hace frio: lo que cae en las cumbres es nieve. Por la altura
    // del jugador, poco a poco entre 110 y 170 (la cota de nieve).
    if (forzado < 0) {
        const float helada = Clima::suave(110.0f, 170.0f, (float)pie.y);
        meta.nieve += meta.agua * 0.8f * helada;
        meta.agua *= 1.0f - helada;
        meta.granizo *= 1.0f - 0.5f * helada;
    }
    // OPCIONES > CLIMA: cuanto de cada cosa (todo de 0 a 1, como el perfil).
    {
        auto escala = [](float v, int id) { return Clima::sat(v * opF(id)); };
        meta.agua = escala(meta.agua, Opciones::LLUVIA);
        meta.granizo = escala(meta.granizo, Opciones::GRANIZO);
        meta.nieve = escala(meta.nieve, Opciones::NIEVE);
        meta.polvo = escala(meta.polvo, Opciones::POLVO);
        meta.viento = escala(meta.viento, Opciones::VIENTO);
        meta.niebla = escala(meta.niebla, Opciones::NIEBLA_CLIMA);
        meta.cobertura = escala(meta.cobertura, Opciones::NUBLADO);
    }
    // ⭐ CON INERCIA: el cielo, la niebla y la lluvia siguen al tiempo que
    // toca en ~25 s reales. Sin esto, correr entre regiones o un cambio de
    // bioma movia la niebla y las nubes de golpe. Al cargar, al clavar un
    // clima o tras dormir (el reloj salta) se pone directo.
    static double tReal = -1.0;
    const double ahora = glfwGetTime();
    const float dtReal = tReal < 0.0 ? 0.0f : (float)(std::min)(0.25, ahora - tReal);
    tReal = ahora;
    static int forzadoAntes = -2;
    const bool saltoReloj = g_clima.tAnterior < 0.0 || t < g_clima.tAnterior || t - g_clima.tAnterior > 30.0;
    const bool directo = saltoReloj || forzado != forzadoAntes || forzado >= 0;
    forzadoAntes = forzado;
    g_clima.p = directo ? meta : Clima::seguir(g_clima.p, meta, dtReal, 25.0f);
    g_clima.tipo = tipo;

    // Los rayos de los ultimos 25 s: los que acaban de caer se ven, y de los
    // demas puede estar llegando el trueno.
    const double px = pie.x, pz = pie.z;
    const float masRayos = opF(Opciones::RAYOS);       // CLIMA > RAYOS
    auto ritmo = [&](double s) {
        return masRayos * (forzado >= 0 ? Clima::perfilDe(forzado).rayos
                                        : Clima::perfilEnLugares(s, px, pz, lugarDe).rayos);
    };
    double t0 = g_clima.tAnterior;
    if (t0 < 0.0 || t < t0 || t - t0 > 30.0) t0 = t;   // salto de tiempo (dormir): sin truenos
    static Clima::Rayo rayos[64];
    const int n = Clima::rayosEntre(t - 25.0, t, ritmo, rayos, 64);
    g_clima.nRayosVivos = 0;
    g_clima.destello = 0.0f;
    const bool callado = g_gameState->isPaused || g_gameState->durmiendo;
    for (int i = 0; i < n; ++i) {
        const Clima::Rayo& r = rayos[i];
        const double llega = r.t + Clima::retrasoTrueno(r);
        if (!callado && llega > t0 && llega <= t && opF(Opciones::TRUENOS) > 0.0f)
            g_audioMixer.tronar(Clima::fuerzaTrueno(r) * opF(Opciones::TRUENOS));   // AMBIENTE > TRUENOS
        const double dt = t - r.t;
        if (dt >= 0.0 && dt < 0.6 && g_clima.nRayosVivos < 8) {
            g_clima.rayosVivos[g_clima.nRayosVivos++] = r;
            g_clima.destello = (std::max)(g_clima.destello, Clima::destello(r, dt));
        }
    }
    g_clima.destello *= opF(Opciones::DESTELLO);      // CLIMA > DESTELLO DE RAYOS
    g_clima.tAnterior = t;

    // Las nubes que tiene encima y alrededor: las mismas que se dibujan.
    // Meterse bajo una nube o salir de ella tambien es gradual (~5 s): el
    // borde de una nube de lluvia no es una pared.
    const float cob = g_clima.p.cobertura, crece = g_clima.p.oscuridad;
    const float bajo = Nubes::lluviaEn(px, pz, t, cob, crece);
    float cerca = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const double a = k * 0.7853981634;
        cerca += Nubes::lluviaEn(px + 56.0 * std::cos(a), pz + 56.0 * std::sin(a), t, cob, crece);
    }
    const float sombra = Nubes::suave(0.35f, 0.85f,
        Nubes::masa(px - Nubes::VIENTO_X * t, pz - Nubes::VIENTO_Z * t, t, cob, crece));
    const float tauNube = directo ? 0.0f : 5.0f;
    auto ir = [&](float& v, float m) { v = tauNube <= 0.0f ? m : Clima::seguir(v, m, dtReal, tauNube); };
    ir(g_clima.bajoNube, bajo);
    ir(g_clima.cercaNube, (std::max)(bajo, cerca / 8.0f));
    ir(g_clima.sombraNube, sombra);
}

// ============================================================================
// LA LLUVIA, EL GRANIZO, LA NIEVE Y EL POLVO
// ============================================================================
// Ver render/Precipitacion.h. Va despues de todo lo opaco, con profundidad
// (el terreno tapa las gotas) pero sin escribirla. Bajo techo no cae: cada
// columna sabe donde esta su bloque mas alto.
// ============================================================================
// LAS HOJAS SECAS (ver render/HojasSecas.h)
// ============================================================================
HojasSecas::Sistema g_hojasSecas;

// Lo que hay en una celda para una hoja seca: 0 aire o hierba, la altura de
// lo que la sostiene (bloque, losa, agua), o -1 en una copa de arbol.
float celdaParaHoja(int x, int y, int z) {
    if (!g_gameState || y < 0 || y >= CHUNK_HEIGHT) return 0.0f;
    const BlockType b = g_gameState->world.getBlock(x, y, z);
    if (b == BLOCK_AIR || isCrossSprite(b)) return 0.0f;
    if (esHojaDeArbol(b)) return -1.0f;
    if (esAguaCualquiera(b)) return 0.88f;
    if (esNivelParcial(b)) return alturaDe(b);
    return 1.0f;
}

// Un paso: se sueltan de los arboles cercanos (mas con viento) y caen,
// ruedan o se quedan tiradas. `viento` 0..1 y `racha` 0..1 son los del sonido.
void actualizarHojasSecas(float dt, float viento, float racha) {
    if (!g_gameState) return;
    const Player& j = g_gameState->player;
    // Celdas probadas por segundo: cuantas resultan ser hoja con aire debajo
    // lo decide el bosque. Un arbol solo suelta alguna; un bosque, muchas.
    static float intentos = 0.0f;
    intentos += dt * (30.0f + 150.0f * viento);
    const int n = (int)intentos;
    intentos -= (float)n;
    g_hojasSecas.buscarArboles(j.position.x, j.position.y, j.position.z, n,
        [](int x, int y, int z) {
            return y >= 0 && y < CHUNK_HEIGHT && esHojaDeArbol(g_gameState->world.getBlock(x, y, z));
        },
        celdaParaHoja);
    // El rumbo del viento es el de las nubes y la lluvia.
    const float v = 0.6f + 6.5f * viento;
    g_hojasSecas.avanzar(dt, v * 0.94f, v * 0.34f, racha,
                         j.position.x, j.position.y, j.position.z, j.velocity.x, j.velocity.z,
                         celdaParaHoja);
    // La luz de cada hoja, por turnos: unas cien por frame.
    static int turno = 0;
    for (int k = 0; k < 100; ++k) {
        turno = (turno + 1) % HojasSecas::MAX;
        HojasSecas::Hoja& o = g_hojasSecas.h[turno];
        if (o.estado == HojasSecas::LIBRE) continue;
        float raw = (float)g_gameState->world.getLightAt((int)std::floor(o.x), (int)std::floor(o.y + 0.1f),
                                                         (int)std::floor(o.z)) / 18.0f;
        if (raw > 1.0f) raw = 1.0f;
        o.luz = raw;
    }
}

// ============================================================================
// ⭐ LA ESPUMA DEL AGUA (Espuma.h)
// ============================================================================
// PEDIDO: "que [rios, lagos y oceanos] tengan corrientes, solo particulas
// blancas de espuma que son similares a las nubes pero salpican gotas de agua
// o fluyen uniforme".
Espuma::Sistema g_espuma;
// ============================================================================
// ⭐ EL OCEANO: OLAS, LUNA Y MAREA
// ============================================================================
// PEDIDO (2026-12-15): olas procedurales de 1 a 5+ bloques segun el clima y el
// fondo, de muchos poligonos y con espuma, que muevan al jugador, los animales,
// los items y los bloques que caen "con fuerza [y] la inercia"; la luna las
// escala (nueva: casi nada; llena: hasta 8 m) y el mar sube y baja (marea).
// La matematica: OceanoOlas.h. La mascara y la fisica: OceanoMundo.h. El
// dibujo: render/OceanoGL.h. Aqui solo se junta con el mundo.
//
// CONTROL (variables de entorno, leidas una vez):
//   VOXELWORLD_OCEANO=0            apaga todo (vuelve el agua de siempre)
//   VOXELWORLD_OCEANO_CALIDAD=0..3 vertices de la malla: 81^2, 129^2, 193^2, 255^2
//   VOXELWORLD_OCEANO_RADIO=32..112 la region con olas (bloques desde la camara)
//   VOXELWORLD_LUNA=0..1           fuerza la luna (0 nueva, 1 llena)
//   VOXELWORLD_MAREA=-1..1         fuerza la marea (fraccion del tope)
//   VOXELWORLD_OLAS_H=metros       fuerza la H del mar abierto
// Y la opcion OLEAJE (NADO) escala la altura de las olas (0 = mar plano).
unsigned g_oceanoCuadro = 0;
static int g_oceanoCalidad = 2;
static float g_oceanoLunaForzada = -1.0f, g_oceanoMareaForzada = -2.0f, g_oceanoHForzada = -1.0f;
static float g_oceanoLuna = 0.0f;      // la ultima luz de luna (para el log)

bool oceanoNivelBloque(BlockType b, int x, int y, int z, float& nivel) {
    if (!g_oceanoActivo || !g_oceanoRegion.activa) return false;
    if (y < Oceano::COTA_AGUA - 6 || y > Oceano::COTA_AGUA + 6) return false;
    if (g_oceanoMascara.en(x, z) < 2) return false;
    if (y <= Oceano::COTA_AGUA) { if (!esAguaCualquiera(b)) return false; }
    else if (b != BLOCK_AIR) return false;
    // La cota de la columna, una vez por cuadro (la fisica da varios pasos).
    static int cX = 0x7fffffff, cZ = 0x7fffffff;
    static unsigned cCuadro = ~0u;
    static float cSup = 0.0f;
    static bool cHay = false;
    if (x != cX || z != cZ || cCuadro != g_oceanoCuadro) {
        Oceano::Agua a;
        cHay = oceanoAguaEn((double)x + 0.5, (double)z + 0.5, a);
        cSup = a.superficie; cX = x; cZ = z; cCuadro = g_oceanoCuadro;
    }
    if (!cHay) return false;
    nivel = Oceano::nivelCelda(cSup, y);
    return true;
}

void actualizarOceano(float dt) {
    static bool leido = false;
    if (!leido) {
        leido = true;
        auto num = [](const char* n, float def) { const char* v = getenv(n); return v && *v ? (float)atof(v) : def; };
        const char* on = getenv("VOXELWORLD_OCEANO");
        // ⭐ 2026-12-15, BUG ("el agua se ve horrible y deja vacio el modelo"). MEDIDO
        // (fotos del banco 'A' con y sin oceano): con el oceano, el agua sale a manchas
        // -- unas columnas las pinta esta malla, otras el mallador, con otro color y
        // transparencia -- y con huecos en la frontera (la mascara va ~34 s tarde).
        // Sin el, uniforme. APAGADO POR DEFECTO hasta que convivan bien;
        // VOXELWORLD_OCEANO=1 lo enciende para probarlo.
        g_oceanoActivo = on && on[0] == '1';
        g_oceanoCalidad = (int)num("VOXELWORLD_OCEANO_CALIDAD", 2.0f);
        if (g_oceanoCalidad < 0) g_oceanoCalidad = 0;
        if (g_oceanoCalidad > 3) g_oceanoCalidad = 3;
        g_oceanoRegion.radio = (std::max)(32.0f, (std::min)(112.0f, num("VOXELWORLD_OCEANO_RADIO", 96.0f)));
        g_oceanoLunaForzada = num("VOXELWORLD_LUNA", -1.0f);
        g_oceanoMareaForzada = num("VOXELWORLD_MAREA", -2.0f);
        g_oceanoHForzada = num("VOXELWORLD_OLAS_H", -1.0f);
        std::cout << "[OCEANO] " << (g_oceanoActivo ? "activo" : "APAGADO") << " calidad=" << g_oceanoCalidad
                  << " radio=" << g_oceanoRegion.radio << std::endl;
    }
    ++g_oceanoCuadro;
    if (!g_gameState || !g_oceanoActivo || dt <= 0.0f) { g_oceanoRegion.activa = false; return; }
    if (dt > 0.1f) dt = 0.1f;
    // PRUEBAS: VOXELWORLD_OCEANO_CAMARA_Y=y clava al jugador a esa altura (un
    // tripode para fotografiar el mar desde arriba sin que se hunda ni flote).
    {
        static const float camY = [] { const char* v = getenv("VOXELWORLD_OCEANO_CAMARA_Y"); return v ? (float)atof(v) : -1.0f; }();
        if (camY > 0.0f && g_playerController) {
            PlayerSys::MovementState& st = g_playerController->getState();
            st.position.y = camY;
            st.velocity.x = st.velocity.y = st.velocity.z = 0.0f;
            g_gameState->player.position.y = camY;
            g_oceanoDerivaX = g_oceanoDerivaZ = 0.0f;
        }
    }
    const Vec3 pj = g_gameState->player.position;

    // --- La luna, el temporal y la marea ---
    static double reloj = 0.0;
    reloj = std::fmod(reloj + (double)dt, (double)Oceano::PERIODO_RELOJ);
    const double dias = g_horaDelMundoSegundos / SEGUNDOS_POR_DIA;
    const double edad = Atmosfera::edadLunar(dias);
    g_oceanoLuna = g_oceanoLunaForzada >= 0.0f ? Oceano::sat(g_oceanoLunaForzada) : Oceano::luzDeLuna(edad);
    const float temporal = Oceano::temporal(g_clima.p.viento, g_clima.p.agua);
    const float meta = g_oceanoHForzada >= 0.0f ? (std::min)(g_oceanoHForzada, Oceano::H_MAX)
                     : Oceano::alturaMarAbierto(g_oceanoLuna, temporal, opF(Opciones::OLEAJE));
    // El mar no cambia de golpe con el clima: ~20 s para hacerse (o calmarse).
    static bool primera = true;
    if (primera || g_oceanoHForzada >= 0.0f) g_oceanoEstado.hAbierto = meta;
    else g_oceanoEstado.hAbierto += (meta - g_oceanoEstado.hAbierto) * (1.0f - std::exp(-dt / 20.0f));
    primera = false;
    g_oceanoEstado.marea = g_oceanoMareaForzada > -1.5f
                         ? Oceano::MAREA_TOPE * (std::max)(-1.0f, (std::min)(1.0f, g_oceanoMareaForzada))
                         : Oceano::marea(dias, edad);

    // --- La region y la mascara ---
    const int P = Oceano::Region::PASO_CENTRO;
    g_oceanoRegion.cx = (int)std::floor(pj.x / P + 0.5f) * P;
    g_oceanoRegion.cz = (int)std::floor(pj.z / P + 0.5f) * P;
    g_oceanoRegion.activa = true;
    Oceano::fijarCentro(g_oceanoEstado, (double)g_oceanoRegion.cx, (double)g_oceanoRegion.cz, (float)reloj);
    g_oceanoMascara.centrar((int)std::floor(pj.x), (int)std::floor(pj.z));
    const auto t0 = std::chrono::steady_clock::now();
    MundoDeOceano mw{ g_gameState->world };
    // MEDIDO (2026-12-15): una columna cuesta ~1 us (hasta 26 getBlock en el mar
    // hondo). Con 3000 + 600 por cuadro eran 0,74 ms/cuadro: ahora 500 de las que
    // acaban de entrar (vuelo rapido: ~90 por cuadro) y 32 de repaso (la ventana
    // entera en ~34 s: lo que tarda en enterarse de un bloque puesto en el mar).
    const int medidas = g_oceanoMascara.medir(mw, 500, 32);
    const auto t1 = std::chrono::steady_clock::now();

    // --- La GPU: la rejilla, la mascara y los indices (hilo del contexto) ---
    static float usGL = 0.0f;
    if (g_progTerreno.valido() && g_oceanoMalla.iniciar()) {
        static const int M[4] = { 40, 64, 96, 127 };
        if (g_oceanoMalla.lado != 2 * M[g_oceanoCalidad] + 1 || g_oceanoMalla.ultimoRadio != g_oceanoRegion.radio)
            g_oceanoMalla.construirRejilla(M[g_oceanoCalidad], g_oceanoRegion.radio);
        // La mascara sube con los indices: si una columna pasa a ser mar antes de
        // que la malla la cubra, el mallador la quitaria y quedaria un hueco.
        const bool rehecho = g_oceanoMalla.rehacerIndices(g_oceanoMascara, g_oceanoRegion);
        // MEDIDO: subir la mascara (64 KB) cada cuadro costaba ~0,1-0,3 ms en esta
        // Intel: solo con los indices o, si solo cambio un fondo, cada 30 cuadros.
        static int cuadrosSinSubir = 0;
        if (rehecho || (g_oceanoMascara.version == g_oceanoMalla.ultimaVersion && ++cuadrosSinSubir >= 30)) {
            g_oceanoMalla.subirMascara(g_oceanoMascara);
            cuadrosSinSubir = 0;
        }
    }
    const auto t2 = std::chrono::steady_clock::now();

    // --- EL JUGADOR: el mar lo arrastra con inercia (y lo sube y baja) ---
    {
        Oceano::Agua a;
        const bool enMar = !g_gameState->player.isFlying && oceanoAguaEn(pj.x, pj.z, a) && pj.y < a.superficie;
        // Lo arrastra mas cuanto mas hundido (los pies en la espuma: poco).
        const float hundido = enMar ? Oceano::sat((a.superficie - pj.y) / 1.2f) : 0.0f;
        g_oceanoDerivaX = Oceano::seguir(g_oceanoDerivaX, enMar ? a.vx * hundido : 0.0f, enMar ? 1.3f : 4.0f, dt);
        g_oceanoDerivaZ = Oceano::seguir(g_oceanoDerivaZ, enMar ? a.vz * hundido : 0.0f, enMar ? 1.3f : 4.0f, dt);
        if (enMar && g_playerController) {
            PlayerSys::MovementState& st = g_playerController->getState();
            // Solo cerca de la lamina: lo hondo no siente la ola (decae con e^(k z)).
            const float cerca = 1.0f - Oceano::sat((a.superficie - pj.y - 1.8f) / 1.5f);
            if (st.isInWater) st.velocity.y = Oceano::seguir(st.velocity.y, a.vy * 0.8f, 1.2f * cerca, dt);
        }
    }

    // --- LOS PECARIES: el mar los empuja por el fondo o flotando ---
    if (g_gameState->pecaries) {
        // (agentes() es const; el vector es del PecariMundo, que no es const.)
        using ListaAgentes = std::decay_t<decltype(g_gameState->pecaries->agentes())>;
        auto& ag = const_cast<ListaAgentes&>(g_gameState->pecaries->agentes());
        World& w = g_gameState->world;
        for (auto& p : ag) {
            const float ddx = p.x - pj.x, ddz = p.z - pj.z;
            if (ddx * ddx + ddz * ddz > 64.0f * 64.0f) continue;
            Oceano::Agua a;
            if (!oceanoAguaEn(p.x, p.z, a) || p.y > a.superficie - 0.2f) continue;
            const float k = 0.7f * Oceano::sat((a.superficie - p.y) / 1.0f);
            const float nx = p.x + a.vx * k * dt, nz = p.z + a.vz * k * dt;
            const int iy = (int)std::floor(p.y + 0.1f);
            auto libre = [&](float x, float z) {
                const int ix = (int)std::floor(x), iz = (int)std::floor(z);
                return !isBlockSolid(w.getBlock(ix, iy, iz)) && !isBlockSolid(w.getBlock(ix, iy + 1, iz));
            };
            if (libre(nx, p.z)) p.x = nx;
            if (libre(p.x, nz)) p.z = nz;
        }
    }

    // MEDIDO: el coste de la CPU del oceano, cada 10 s en el log.
    static float acu = 0.0f, usMedir = 0.0f; static int nMed = 0, cuadros = 0;
    usMedir += std::chrono::duration<float, std::micro>(t1 - t0).count();
    usGL += std::chrono::duration<float, std::micro>(t2 - t1).count();
    nMed += medidas; ++cuadros; acu += dt;
    if (acu >= 10.0f) {
        std::cout << "[OCEANO] H=" << g_oceanoEstado.hAbierto << "m luna=" << g_oceanoLuna
                  << " temporal=" << temporal << " marea=" << g_oceanoEstado.marea
                  << " cuadrosMalla=" << g_oceanoMalla.cuadrosDibujados
                  << " columnas/cuadro=" << (cuadros ? nMed / cuadros : 0)
                  << " usMascara=" << (cuadros ? usMedir / cuadros : 0.0f)
                  << " usGL=" << (cuadros ? usGL / cuadros : 0.0f)
                  << " jugadorY=" << pj.y << " enAgua=" << (g_playerController ? (int)g_playerController->getState().isInWater : -1)
                  << " inmersion=" << (g_playerController ? g_playerController->getState().inmersion : 0.0f) << std::endl;
        // Donde esta el mar mas hondo de la ventana (para fotos y pruebas).
        if (getenv("VOXELWORLD_OCEANO_DIAG")) {
            int mejor = 0, bx = 0, bz = 0;
            for (int z = g_oceanoMascara.oz; z < g_oceanoMascara.oz + Oceano::MASCARA_N; z += 2)
                for (int x = g_oceanoMascara.ox; x < g_oceanoMascara.ox + Oceano::MASCARA_N; x += 2)
                    if (g_oceanoMascara.en(x, z) > mejor) { mejor = g_oceanoMascara.en(x, z); bx = x; bz = z; }
            std::cout << "[OCEANO] mas hondo: " << (mejor - 1) << " bloques en " << bx << "," << bz << std::endl;
        }
        acu = 0.0f; usMedir = 0.0f; usGL = 0.0f; nMed = 0; cuadros = 0;
    }
}

// Dibuja la malla del oceano en la pasada del agua en curso (la llama
// World::pasadasAgua, despues de los chunks de agua, en las dos pasadas).
void dibujarOceanoEnPasada(float scrollU, float scrollV) {
    if (!g_oceanoActivo || !g_oceanoRegion.activa || !g_oceanoMalla.listo() || !g_textureManager) return;
    const GLuint arr = g_textureManager->getArrayTex();
    if (!arr) return;
    static int capa = -1;
    if (capa < 0) {
        const GLuint t = g_textureManager->getBlockTextureCache(BLOCK_WATER, 0);
        capa = t ? g_textureManager->capaDe(t) : -1;
        if (capa < 0) return;
    }
    Render::OceanoGL::Malla::Luz l;
    {
        GLfloat c[4] = { 0.5f, 0.7f, 1.0f, 1.0f };
        GLint modoGL = GL_LINEAR;
        glGetFloatv(GL_FOG_COLOR, c);
        glGetFloatv(GL_FOG_START, &l.nieblaIni);
        glGetFloatv(GL_FOG_END, &l.nieblaFin);
        glGetFloatv(GL_FOG_DENSITY, &l.nieblaDensidad);
        glGetIntegerv(GL_FOG_MODE, &modoGL);
        l.nieblaModo = 3;
        if (glIsEnabled(GL_FOG)) l.nieblaModo = modoGL == GL_LINEAR ? 0 : (modoGL == GL_EXP ? 1 : 2);
        for (int i = 0; i < 3; ++i) { l.niebla[i] = c[i]; l.cielo[i] = c[i]; }
    }
    {
        // La misma luz que la lamina a cielo abierto del mallador (TerrenoGL.h).
        float sol = luzSolar(); sol = sol < 0.0f ? 0.0f : (sol > 1.0f ? 1.0f : sol);
        float ahora = (LUZ_DE_LUNA_CIELO + (1.0f - LUZ_DE_LUNA_CIELO) * sol) * factorLuzClima() + g_clima.destello * 0.7f;
        if (ahora > 1.0f) ahora = 1.0f;
        const Opciones::LuzShader op = Opciones::luzShader(g_opciones);
        const float mejora = g_opciones[Opciones::ATMOSFERA] / 100.0f;
        float v = (0.10f + 0.90f * ahora) * op.intensidad;
        if (v < op.luzMinima) v = op.luzMinima;
        v = std::pow(v, op.gamma) * op.brillo;
        for (int i = 0; i < 3; ++i) {
            l.luz[i] = v * (1.0f + (g_atmosfera.cielo.luzSol[i] - 1.0f) * mejora);
            l.solOjo[i] = g_atmosfera.solOjo[i];
        }
        l.solBrilla = sol * (1.0f - 0.85f * g_clima.p.cobertura);
    }
    g_oceanoMalla.dibujar(g_oceanoRegion, g_oceanoEstado, arr, capa, scrollU, scrollV, l);
    g_textureManager->invalidateBindCache();
}

// ⭐ EL AGUA QUE SIENTE EL JUGADOR (ver MovementConfig, "EL AGUA, COMO AGUA").
// Cuanto llena el liquido una casilla: su nivel de verdad -- una lamina es una
// lamina --, con la ola encima si es la superficie del mar. La lava, entera.
float nivelDeLiquidoMundo(World* w, int x, int y, int z) {
    if (!w->chunkCargadoEn(x, z)) return 0.0f;
    const BlockType b = w->getBlock(x, y, z);
    if (b == BLOCK_LAVA) return 1.0f;
    // ⭐ EL OCEANO NUEVO: en el mar con olas manda la lamina de verdad (con la
    // cresta por encima de la cota y el valle por debajo, y la marea).
    { float n; if (oceanoNivelBloque(b, x, y, z, n)) return n; }
    if (!esAguaCualquiera(b)) return 0.0f;
    if (esAguaCualquiera(w->getBlock(x, y + 1, z))) return 1.0f;
    float h = Compuesto::Agua::alturaVisual(b);
    int fondo = 0;
    while (fondo < Oleaje::FONDO_PLENO && esAguaCualquiera(w->getBlock(x, y - 1 - fondo, z))) ++fondo;
    const float amp = Oleaje::amplitudDeColumna(fondo, Compuesto::Agua::tieneCorriente(b), Oleaje::esCotaDeMar(y));
    if (amp > 0.03f)
        h += Oleaje::altura((float)x + 0.5f, (float)z + 0.5f, (float)std::fmod(glfwGetTime(), 3600.0), amp);
    return h < 0.02f ? 0.02f : h;
}
// Hacia donde corre: lo mismo que ve la espuma (el rio, o el caudal del motor).
bool corrienteDeLiquidoMundo(World* w, int x, int y, int z, float& vx, float& vz) {
    vx = vz = 0.0f;
    if (!w->chunkCargadoEn(x, z)) return false;
    // ⭐ EL OCEANO NUEVO: la corriente del mar es la deriva del jugador (la
    // velocidad orbital de la ola con inercia, ver actualizarOceano). Este
    // proveedor solo lo usa la fisica del jugador (g_worldQuery).
    if (g_oceanoActivo && g_oceanoMascara.en(x, z) >= 2 &&
        (g_oceanoDerivaX != 0.0f || g_oceanoDerivaZ != 0.0f)) {
        Oceano::Agua a;
        if (oceanoAguaEn((double)x + 0.5, (double)z + 0.5, a)) {
            vx = g_oceanoDerivaX; vz = g_oceanoDerivaZ;
            return true;
        }
    }
    MundoDeEspuma m{ *w };
    return m.corriente(x, y, z, vx, vz);
}

// ⭐ EL CHAPUZON (Chapuzon.h). PEDIDO (2026-12-13): "dependiendo de cuantos
// bloques de agua en el radio del item o bloque caiga, dara un nivel de
// salpicar particulas de agua y dar espuma [...] su densidad y peso".
// Cuenta el agua en una esfera de radio 2 alrededor del punto donde entra y
// le pide a Chapuzon cuantas gotas, con que fuerza, que abanico y cuanta
// espuma. `velocidadMs` en metros por segundo.
void chapuzonEn(float x, float y, float z, const Chapuzon::Cuerpo& c, float velocidadMs) {
    if (!g_gameState || !opSi(Opciones::ESPUMA)) return;
    const Vec3 pj = g_gameState->player.position;
    const float dx = x - pj.x, dz = z - pj.z;
    if (dx * dx + dz * dz > 64.0f * 64.0f) return;         // nadie lo ve: no se gasta
    MundoDeEspuma m{ g_gameState->world };
    const int cx = (int)std::floor(x), cy = (int)std::floor(y), cz = (int)std::floor(z);
    // El punto de entrada: la celda de agua de esa columna mas alta cerca de `y`.
    int sy = cy;
    if (!m.esAgua(cx, sy, cz)) { if (m.esAgua(cx, sy - 1, cz)) --sy; else if (m.esAgua(cx, sy - 2, cz)) sy -= 2; else return; }
    while (m.esAgua(cx, sy + 1, cz) && sy < cy + 3) ++sy;
    int celdas = 0;
    const int R = Chapuzon::RADIO_AGUA;
    for (int ix = -R; ix <= R; ++ix)
        for (int iy = -R; iy <= R; ++iy)
            for (int iz = -R; iz <= R; ++iz)
                if (ix * ix + iy * iy + iz * iz <= R * R && m.esAgua(cx + ix, sy + iy, cz + iz)) ++celdas;
    const Chapuzon::Salpicadura s = Chapuzon::calcular(c, velocidadMs, celdas);
    if (s.gotas <= 0) return;
    const float mas = opF(Opciones::SALPICADURA);           // PARTICULAS > SALPICADURAS
    const float ys = (float)sy + m.altura(cx, sy, cz) + 0.03f;
    // El abanico: lo ligero abre ancho y bajo; lo denso levanta la columna.
    const int nGotas = (int)std::lround((float)s.gotas * mas);
    const float radio = 0.15f + 0.55f * s.abertura;
    for (int k = 0; k < nGotas; ++k) {
        const float a = g_espuma.entre(0.0f, 6.2831853f), r = g_espuma.entre(0.0f, radio);
        g_espuma.salpicar(x + std::cos(a) * r, ys, z + std::sin(a) * r, 1, s.fuerza * (0.6f + 0.8f * s.abertura));
        if (!g_espuma.motas.empty() && g_espuma.motas.back().gota)
            g_espuma.motas.back().vy *= 1.0f + 0.8f * (1.0f - s.abertura) * s.fuerza;     // la columna sube
    }
    const int nEspuma = (int)std::lround((float)s.espuma * mas);
    for (int k = 0; k < nEspuma; ++k) {
        const float a = g_espuma.entre(0.0f, 6.2831853f), r = g_espuma.entre(0.1f, 0.4f + 0.8f * s.abertura * s.intensidad);
        g_espuma.copo(x + std::cos(a) * r, ys, z + std::sin(a) * r,
                      std::cos(a) * 0.5f * s.intensidad, std::sin(a) * 0.5f * s.intensidad);
    }
}

void actualizarEspuma(float dt) {
    if (!g_gameState) return;
    if (!opSi(Opciones::ESPUMA)) { g_espuma.motas.clear(); return; }   // NADO > ESPUMA
    MundoDeEspuma m{ g_gameState->world };
    const Vec3 pj = g_gameState->player.position;
    // EL CHAPUZON DEL JUGADOR: 70 kg y densidad de cuerpo humano (Chapuzon.h).
    {
        static bool piesEnAgua = false;
        const int ax = (int)std::floor(pj.x), ay = (int)std::floor(pj.y + 0.2f), az = (int)std::floor(pj.z);
        const bool ahora = m.esAgua(ax, ay, az);
        const float cae = -g_gameState->player.velocity.y;
        if (ahora && !piesEnAgua && cae > 2.5f && !g_gameState->player.isFlying)
            chapuzonEn(pj.x, (float)ay, pj.z, Chapuzon::jugador(), cae * Fisica::LADO_M);
        piesEnAgua = ahora;
    }
    // Y EL DE LOS PECARIES (25 kg): el que cae al agua tambien salpica.
    if (g_gameState->pecaries) {
        static std::vector<unsigned char> enAguaAntes;
        const auto& ag = g_gameState->pecaries->agentes();
        if (enAguaAntes.size() != ag.size()) enAguaAntes.assign(ag.size(), 1);   // al cambiar la lista, nadie salpica
        for (size_t i = 0; i < ag.size(); ++i) {
            const auto& a = ag[i];
            const float ddx = a.x - pj.x, ddz = a.z - pj.z;
            if (ddx * ddx + ddz * ddz > 48.0f * 48.0f) { enAguaAntes[i] = 1; continue; }
            const int ix = (int)std::floor(a.x), iy = (int)std::floor(a.y + 0.1f), iz = (int)std::floor(a.z);
            const bool ahora = m.esAgua(ix, iy, iz);
            if (ahora && !enAguaAntes[i] && a.vy < -1.5f)
                chapuzonEn(a.x, (float)iy, a.z, Chapuzon::pecari(), -a.vy * Fisica::LADO_M);
            enAguaAntes[i] = ahora ? 1 : 0;
        }
    }
    g_espuma.reloj = (float)std::fmod(glfwGetTime(), 3600.0);       // la misma hora que g_tiempoDeOla
    g_espuma.sembrar(m, pj.x, pj.y, pj.z, dt);
    g_espuma.paso(m, dt);
}
// ⭐ LA ESPUMA, EN 3D. PEDIDO: "que la espuma sea 3D y realista". Cada copo es
// un monton de burbujas (Espuma::Sistema::cubos): bloquecitos bajos con su tapa
// clara y sus costados en sombra azulada, medio hundidos en el agua, que suben
// y bajan con la ola sobre la que nacieron. Las gotas, cubitos.
void dibujarEspuma() {
    if (g_espuma.motas.empty()) return;
    static std::vector<float> pv, pc;
    pv.clear(); pc.clear();
    const float l = 0.30f + 0.70f * luzSolarClima();
    Espuma::Cubo q[Espuma::MAX_CUBOS];
    auto vert = [&](float x, float y, float z, float tono, float alfa) {
        pv.push_back(x); pv.push_back(y); pv.push_back(z);
        // La sombra de la espuma no es gris: es el azul del agua de debajo.
        pc.push_back(l * (1.0f - 1.6f * (1.0f - tono))); pc.push_back(l * (1.0f - 1.15f * (1.0f - tono)));
        pc.push_back(l * (1.0f - 0.55f * (1.0f - tono))); pc.push_back(alfa);
    };
    for (const Espuma::Mota& m : g_espuma.motas) {
        const int n = Espuma::Sistema::cubos(m, q);
        if (n == 0) continue;
        const float alfa = Espuma::Sistema::opacidad(m);
        const float sube = (!m.gota && m.ola > 0.0f)
                         ? Oleaje::altura(m.x, m.z, g_tiempoDeOla, m.ola) * opF(Opciones::OLEAJE) : 0.0f;
        for (int i = 0; i < n; ++i) {
            const float s = q[i].lado * 0.5f;
            const float x0 = q[i].x - s, x1 = q[i].x + s, z0 = q[i].z - s, z1 = q[i].z + s;
            const float y0 = q[i].y + sube - (m.gota ? s : 0.0f), y1 = y0 + q[i].alto;
            // la tapa
            vert(x0, y1, z0, 1.0f, alfa); vert(x0, y1, z1, 1.0f, alfa); vert(x1, y1, z1, 1.0f, alfa); vert(x1, y1, z0, 1.0f, alfa);
            // los cuatro costados (abajo, mas oscuros: la burbuja se mete en el agua)
            vert(x0, y0, z0, 0.78f, alfa); vert(x1, y0, z0, 0.78f, alfa); vert(x1, y1, z0, 0.90f, alfa); vert(x0, y1, z0, 0.90f, alfa);
            vert(x1, y0, z1, 0.78f, alfa); vert(x0, y0, z1, 0.78f, alfa); vert(x0, y1, z1, 0.90f, alfa); vert(x1, y1, z1, 0.90f, alfa);
            vert(x0, y0, z1, 0.72f, alfa); vert(x0, y0, z0, 0.72f, alfa); vert(x0, y1, z0, 0.84f, alfa); vert(x0, y1, z1, 0.84f, alfa);
            vert(x1, y0, z0, 0.72f, alfa); vert(x1, y0, z1, 0.72f, alfa); vert(x1, y1, z1, 0.84f, alfa); vert(x1, y1, z0, 0.84f, alfa);
        }
    }
    if (pv.empty()) return;
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pv.data());
    glColorPointer(4, GL_FLOAT, 0, pc.data());
    glDrawArrays(GL_QUADS, 0, (GLsizei)(pv.size() / 3));
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glPopAttrib();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void dibujarHojasSecas() {
    if (!g_gameState || g_hojasSecas.vivas == 0) return;
    static float pv[HojasSecas::MAX * 12], pc[HojasSecas::MAX * 12];
    const float sol = luzSolarClima();
    int nq = 0;
    for (int i = 0; i < HojasSecas::MAX; ++i) {
        const HojasSecas::Hoja& o = g_hojasSecas.h[i];
        if (o.estado == HojasSecas::LIBRE) continue;
        HojasSecas::Sistema::vertices(o, pv + nq * 12);
        const float l = 0.18f + 0.82f * brilloDeLuz(o.luz, sol);
        for (int k = 0; k < 4; ++k) {
            // Las puntas, un poco mas oscuras: la hoja se curva.
            const float f = l * (k % 2 == 0 ? 0.82f : 1.0f);
            pc[nq * 12 + k * 3 + 0] = o.r * f;
            pc[nq * 12 + k * 3 + 1] = o.g * f;
            pc[nq * 12 + k * 3 + 2] = o.b * f;
        }
        ++nq;
    }
    if (nq == 0) return;
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(3, GL_FLOAT, 0, pv);
    glColorPointer(3, GL_FLOAT, 0, pc);
    glDrawArrays(GL_QUADS, 0, nq * 4);
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glPopAttrib();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void dibujarPrecipitacion() {
    const Clima::Perfil& p = g_clima.p;
    if (!g_gameState || p.agua + p.granizo + p.nieve + p.polvo < 0.01f) return;
    if (!g_atmosfera.nieblaDelCielo) return;   // bajo el agua o en la lava, no
    const Vec3 ojo = ojoDelJugador(g_gameState->player);
    const int ox = (int)std::floor(ojo.x), oy = (int)std::floor(ojo.y), oz = (int)std::floor(ojo.z);

    static Precipitacion::Techos techos;
    auto& mundo = g_gameState->world;
    // ⭐ EL CHUNK, UNA VEZ POR COLUMNA (2026-12-17). PEDIDO: "has un agente que
    // mejore el rendiminto". Eran 64 columnas x 31 alturas = ~2000
    // World::getBlock por cuadro, y cada uno busca su chunk en el mapa
    // (std::map): MEDIDO (VW_MUESTREO, banco con lluvia) 1,8 % de las muestras
    // del hilo principal en esta lambda. La columna entera cae en un chunk: se
    // busca una vez y se lee dentro. Las mismas cuentas que World::getBlock,
    // asi que el techo es el mismo.
    techos.renovar(ox, oz, [&](int x, int z) {
        const Vec3i cpos((int)floor((float)x / CHUNK_SIZE), 0, (int)floor((float)z / CHUNK_SIZE));
        Chunk* ch = mundo.getChunk(cpos);
        if (!ch) return -100000;                       // sin chunk, getBlock daba aire
        int lx = x - cpos.x * CHUNK_SIZE, lz = z - cpos.z * CHUNK_SIZE;
        if (lx < 0) lx += CHUNK_SIZE;
        if (lz < 0) lz += CHUNK_SIZE;
        for (int y = oy + 18; y >= oy - 12; --y) {
            if (y < 0 || y >= CHUNK_HEIGHT) continue;
            const BlockType b = ch->getBlock(lx, y, lz);
            if (b != BLOCK_AIR && !isCrossSprite(b)) return y + 1;
        }
        return -100000;
    });

    Precipitacion::Entrada e;
    e.t = g_horaDelMundoSegundos;
    e.ojoX = ojo.x; e.ojoY = ojo.y; e.ojoZ = ojo.z;
    e.agua = p.agua; e.granizo = p.granizo; e.nieve = p.nieve; e.polvo = p.polvo;
    // El mismo rumbo que las nubes (Nubes::VIENTO_X/Z), mas fuerte con tormenta.
    const float v = 1.5f + 11.0f * p.viento;
    e.vientoX = v * 0.94f;
    e.vientoZ = v * 0.34f;
    e.luz = luzSolarClima();
    // Solo cae de las nubes grandes: las mismas que se ven arriba.
    e.nubeCob = p.cobertura;
    e.nubeCrece = p.oscuridad;

    static Precipitacion::Trazo tr[Precipitacion::MAX_GOTAS];
    const int n = Precipitacion::generar(e, techos, tr, Precipitacion::MAX_GOTAS);
    if (n <= 0) return;

    // A arreglos de vertices: rayas (lluvia, polvo) y puntos (granizo, nieve).
    static float lv[Precipitacion::MAX_GOTAS * 6], lc[Precipitacion::MAX_GOTAS * 8];
    static float gv[Precipitacion::MAX_GOTAS * 3], gc[Precipitacion::MAX_GOTAS * 4];
    static float nv[Precipitacion::MAX_GOTAS * 3], nc[Precipitacion::MAX_GOTAS * 4];
    int nl = 0, ng = 0, nn = 0;
    for (int i = 0; i < n; ++i) {
        const Precipitacion::Trazo& o = tr[i];
        if (o.clase == 0 || o.clase == 3) {
            float* pv = lv + nl * 6;
            float* pc = lc + nl * 8;
            pv[0] = o.x0; pv[1] = o.y0; pv[2] = o.z0; pv[3] = o.x1; pv[4] = o.y1; pv[5] = o.z1;
            // La cola de la raya, casi transparente: se ve como una estela.
            pc[0] = o.r; pc[1] = o.g; pc[2] = o.b; pc[3] = o.a * 0.15f;
            pc[4] = o.r; pc[5] = o.g; pc[6] = o.b; pc[7] = o.a;
            ++nl;
        } else {
            float* pv = (o.clase == 1 ? gv + ng * 3 : nv + nn * 3);
            float* pc = (o.clase == 1 ? gc + ng * 4 : nc + nn * 4);
            pv[0] = o.x1; pv[1] = o.y1; pv[2] = o.z1;
            pc[0] = o.r; pc[1] = o.g; pc[2] = o.b; pc[3] = o.a;
            if (o.clase == 1) ++ng; else ++nn;
        }
    }

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_POINT_BIT |
                 GL_LINE_BIT | GL_CURRENT_BIT);
    glPushMatrix();
    glTranslatef(ojo.x, ojo.y, ojo.z);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    if (nl > 0) {
        glLineWidth(1.0f);
        glVertexPointer(3, GL_FLOAT, 0, lv);
        glColorPointer(4, GL_FLOAT, 0, lc);
        glDrawArrays(GL_LINES, 0, nl * 2);
    }
    if (ng > 0) {
        glPointSize(3.0f);
        glVertexPointer(3, GL_FLOAT, 0, gv);
        glColorPointer(4, GL_FLOAT, 0, gc);
        glDrawArrays(GL_POINTS, 0, ng);
    }
    if (nn > 0) {
        glPointSize(2.5f);
        glVertexPointer(3, GL_FLOAT, 0, nv);
        glColorPointer(4, GL_FLOAT, 0, nc);
        glDrawArrays(GL_POINTS, 0, nn);
    }
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glPopMatrix();
    glPopAttrib();
    glDepthMask(GL_TRUE);
}

// ============================================================================
// DIBUJAR EL SOL Y LA LUNA
// ============================================================================
// Salen y se ponen como en la realidad, con las ecuaciones de posicion solar
// de verdad en vez de un arco inventado.
//
// El sol recorre un circulo completo alrededor del observador (el ANGULO
// HORARIO, 15 grados por hora), y de ese circulo se sacan sus dos coordenadas
// en el cielo:
//
//   ALTURA  cuanto se levanta sobre el horizonte
//           sin(alt) = sin(lat)*sin(dec) + cos(lat)*cos(dec)*cos(H)
//
//   AZIMUT  por donde sale y se pone, medido desde el norte
//
// `lat` es la latitud del mundo y `dec` la declinacion del sol, que es lo que
// hace que en verano salga mas al noreste y en invierno mas al sureste. Aqui
// se usa una latitud media del centro de Mexico (~23 grados, el tropico de
// Cancer) porque es donde crecen los nopales del juego.
//
// La diferencia con el arco anterior es visible: antes el sol salia siempre
// exactamente por el mismo punto y describia una curva simetrica arbitraria.
// Ahora sale por el ESTE, cruza el cielo inclinado hacia el sur -- como en el
// hemisferio norte -- y se pone por el OESTE, y en su recorrido bajo el
// horizonte de verdad esta debajo, no simplemente oculto.
void dibujarCieloYAstros() {
    if (!g_textureManager) return;

    const double h = horaDelMundo();
    constexpr double GRADOS = 3.14159265358979 / 180.0;

    // Latitud del mundo: 23 grados norte, el tropico de Cancer.
    constexpr double LAT = 23.0 * GRADOS;
    // Declinacion solar. Con el ciclo de dia y noche fijo del juego no hay
    // estaciones, asi que se toma un valor de media primavera, que da dias y
    // noches parejos.
    constexpr double DEC = 8.0 * GRADOS;

    // Angulo horario: 0 al mediodia solar, y avanza 15 grados por hora. A las
    // 6 de la manana vale -90 y a las 18 vale +90.
    const double H = (h - 12.0) * 15.0 * GRADOS;

    // Devuelve la direccion en el cielo (x este, y arriba, z sur) de un astro
    // con ese angulo horario.
    auto direccionAstro = [&](double angH, double& dx, double& dy, double& dz) {
        const double senAlt = sin(LAT) * sin(DEC) +
                              cos(LAT) * cos(DEC) * cos(angH);
        const double alt = asin(senAlt < -1.0 ? -1.0 : (senAlt > 1.0 ? 1.0 : senAlt));

        // Azimut medido desde el NORTE hacia el este.
        const double cosAz = (sin(DEC) - sin(alt) * sin(LAT)) /
                             (cos(alt) * cos(LAT) + 1e-9);
        double az = acos(cosAz < -1.0 ? -1.0 : (cosAz > 1.0 ? 1.0 : cosAz));
        // Por la manana el sol esta al este; por la tarde, al oeste.
        if (sin(angH) > 0.0) az = 2.0 * 3.14159265358979 - az;

        // A coordenadas del mundo. En este motor, +X es el este y +Z el sur
        // (norte = +Z segun DIR_VEC, asi que el sur es -Z... y por eso el
        // termino de abajo lleva signo negativo).
        dx = cos(alt) * sin(az);
        dy = sin(alt);
        dz = -cos(alt) * cos(az);
    };

    const double angSol = H;

    glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);       // no escriben profundidad: van al fondo
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_LIGHTING);
    glDisable(GL_ALPHA_TEST);    // sus texturas son opacas
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    // ------------------------------------------------------------------
    // LA BOVEDA, Y LAS ESTRELLAS
    // ------------------------------------------------------------------
    // Sin shaders y con muy pocos vertices: el color se interpola entre anillos.
    // Va antes que los astros para que queden encima de ella.
    {
        double sx, sy, sz;
        direccionAstro(angSol, sx, sy, sz);
        const float luz = luzSolar();
        Atmosfera::Cielo cielo = Atmosfera::cieloPara(luz);
        cieloConClima(cielo, g_clima.p, g_clima.destello);

        // Publicar la atmosfera del frame. El sol pasa a espacio de ojo con la
        // rotacion de la camara, que es lo unico que hay en la matriz ahora
        // (la traslacion al ojo va despues): asi el shader del terreno puede
        // comparar cada pixel con el sol sin saber nada de la camara. Es UNA
        // lectura de matriz por frame.
        g_atmosfera.cielo = cielo;
        {
            GLfloat m[16];
            glGetFloatv(GL_MODELVIEW_MATRIX, m);
            const float wx = (float)sx, wy = (float)sy, wz = (float)sz;
            g_atmosfera.solOjo[0] = m[0] * wx + m[4] * wy + m[8]  * wz;
            g_atmosfera.solOjo[1] = m[1] * wx + m[5] * wy + m[9]  * wz;
            g_atmosfera.solOjo[2] = m[2] * wx + m[6] * wy + m[10] * wz;
        }

        constexpr float RADIO_BOVEDA = 110.0f;
        // Mas anillos y sectores que antes: el halo del sol y la franja del
        // horizonte son degradados finos, y con 6 anillos se veian a tramos.
        constexpr int SECTORES = 96;
        // Altura de cada anillo, en seno. El ultimo tramo va bajo el horizonte
        // para que no asome el color de limpieza entre el terreno y el cielo.
        //
        // ⭐ 42 ANILLOS EN VEZ DE 13. PEDIDO: "que no este partido en colores el
        // cielo". El color se calcula en cada anillo y entre dos anillos la
        // tarjeta lo une en linea recta: con 13, cada anillo era una esquina
        // del degradado y se veia como una raya que partia el cielo en bandas.
        // Van mas juntos cerca del horizonte, que es donde mas cambia el color.
        constexpr int N_ANILLOS = 42;
        static float ANILLOS[N_ANILLOS];
        static bool anillosListos = false;
        if (!anillosListos) {
            ANILLOS[0] = -0.40f;
            for (int k = 1; k < N_ANILLOS; ++k)
                ANILLOS[k] = powf((float)(k - 1) / (float)(N_ANILLOS - 2), 1.7f);
            anillosListos = true;
        }

        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        auto vertice = [&](float senAlt, int sector) {
            const float cosAlt = sqrtf(1.0f - senAlt * senAlt);
            const float ang = (float)sector / (float)SECTORES * 6.2831853f;
            const float dx = cosAlt * cosf(ang), dz = cosAlt * sinf(ang);
            float c[3];
            Atmosfera::colorEn(cielo, senAlt,
                               dx * (float)sx + senAlt * (float)sy + dz * (float)sz, c);
            // MEJORA ATMOSFERICA al 0 %: el cielo liso, del color del horizonte.
            const float mejora = g_opciones[Opciones::ATMOSFERA] / 100.0f;
            for (int k = 0; k < 3; ++k)
                c[k] = cielo.horizonte[k] + (c[k] - cielo.horizonte[k]) * mejora;
            glColor3f(c[0], c[1], c[2]);
            glVertex3f(dx * RADIO_BOVEDA, senAlt * RADIO_BOVEDA, dz * RADIO_BOVEDA);
        };
        // ⭐ LA BOVEDA SE CALCULA CUANDO CAMBIA, NO EN CADA CUADRO.
        //
        // Son 41 anillos de 97 pares de vertices (casi 8.000), y el color de
        // cada uno son una raiz, un seno, un coseno y la cuenta de la atmosfera:
        // todo en la CPU, cuadro a cuadro, para un cielo que de un cuadro al
        // siguiente es el mismo. Ahora los colores se guardan y solo se
        // rehacen cuando el sol se ha movido o el cielo ha cambiado de color
        // lo bastante para notarse (un relampago lo cambia de golpe y se
        // rehace en ese mismo cuadro). Se dibuja de una vez, con arrays.
        {
            constexpr int POR_TIRA = (SECTORES + 1) * 2;
            constexpr int N_VERT = (N_ANILLOS - 1) * POR_TIRA;
            static std::vector<float> pos((size_t)N_VERT * 3), col((size_t)N_VERT * 3);
            static bool posHechas = false;
            static Atmosfera::Cielo cieloDe;
            static float solDe[3] = { 9.0f, 9.0f, 9.0f }, mejoraDe = -1.0f;
            const float mejora = g_opciones[Opciones::ATMOSFERA] / 100.0f;
            bool rehacer = !posHechas || mejora != mejoraDe ||
                           std::fabs((float)sx - solDe[0]) > 0.004f || std::fabs((float)sy - solDe[1]) > 0.004f ||
                           std::fabs((float)sz - solDe[2]) > 0.004f;
            if (!rehacer) {
                const float* x = (const float*)&cielo;
                const float* y = (const float*)&cieloDe;
                for (size_t k = 0; k < sizeof(Atmosfera::Cielo) / sizeof(float); ++k)
                    if (std::fabs(x[k] - y[k]) > 0.006f) { rehacer = true; break; }
            }
            if (rehacer) {
                size_t i = 0;
                for (int a = 0; a + 1 < N_ANILLOS; ++a)
                    for (int s = 0; s <= SECTORES; ++s)
                        for (int cual = 0; cual < 2; ++cual) {
                            const float senAlt = ANILLOS[cual == 0 ? a + 1 : a];
                            const float cosAlt = sqrtf(1.0f - senAlt * senAlt);
                            const float ang = (float)s / (float)SECTORES * 6.2831853f;
                            const float dx = cosAlt * cosf(ang), dz = cosAlt * sinf(ang);
                            float c[3];
                            Atmosfera::colorEn(cielo, senAlt, dx * (float)sx + senAlt * (float)sy + dz * (float)sz, c);
                            for (int k = 0; k < 3; ++k)
                                col[i * 3 + k] = cielo.horizonte[k] + (c[k] - cielo.horizonte[k]) * mejora;
                            pos[i * 3] = dx * RADIO_BOVEDA; pos[i * 3 + 1] = senAlt * RADIO_BOVEDA; pos[i * 3 + 2] = dz * RADIO_BOVEDA;
                            ++i;
                        }
                posHechas = true;
                cieloDe = cielo; mejoraDe = mejora;
                solDe[0] = (float)sx; solDe[1] = (float)sy; solDe[2] = (float)sz;
            }
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_COLOR_ARRAY);
            glVertexPointer(3, GL_FLOAT, 0, pos.data());
            glColorPointer(3, GL_FLOAT, 0, col.data());
            for (int a = 0; a + 1 < N_ANILLOS; ++a) glDrawArrays(GL_QUAD_STRIP, a * POR_TIRA, POR_TIRA);
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);
        }
        (void)vertice;

        // ⭐ EL CIELO DE NOCHE (ver Atmosfera.h): 1.400 estrellas con su brillo
        // y su color, la Via Lactea, y alguna estrella fugaz. Giran alrededor
        // del polo celeste con las mismas cuentas que mueven al sol, asi que
        // salen por el este y se ponen por el oeste, y la polar no se mueve.
        const float brillo = (std::min)(1.0f, Atmosfera::brilloEstrellas(luz) *
                             (g_opciones[Opciones::ATMOSFERA] / 100.0f) * tapaCielo() *
                             opF(Opciones::ESTRELLAS));           // CIELO > BRILLO DE ESTRELLAS
        if (brillo > 0.01f) {
            constexpr int N = Atmosfera::N_CATALOGO;
            static Atmosfera::Estrella cat[N];
            static int orden[N];              // por tamano: tenues, medias, brillantes
            static int finClase[3] = {};
            static bool listo = false;
            auto claseDe = [](float b) { return b < 0.36f ? 0 : (b < 0.70f ? 1 : 2); };
            if (!listo) {
                for (int i = 0; i < N; ++i) cat[i] = Atmosfera::estrellaCatalogo(i);
                int n = 0;
                for (int c = 0; c < 3; ++c) {
                    for (int i = 0; i < N; ++i)
                        if (claseDe(cat[i].brillo) == c) orden[n++] = i;
                    finClase[c] = n;
                }
                listo = true;
            }
            const double dias = g_horaDelMundoSegundos / SEGUNDOS_POR_DIA;
            // El tiempo sideral: el angulo horario del sol mas lo que el sol
            // lleva recorrido del ano. Por eso el cielo de cada noche va un
            // poco corrido respecto al de la anterior.
            const double ts = H + 6.283185307179586 * dias / Atmosfera::ANO_SIDERAL;
            const float cosTS = (float)cos(ts), senTS = (float)sin(ts);
            const float cosLat = (float)cos(LAT), senLat = (float)sin(LAT);
            // La luna alta y llena lava el cielo: se pierden las tenues.
            double lx, ly, lz;
            direccionAstro(angSol - Atmosfera::elongacion(dias), lx, ly, lz);
            (void)lx; (void)lz;
            const float luna = Atmosfera::iluminada(dias) *
                               (float)(ly < 0.0 ? 0.0 : (ly > 0.25 ? 1.0 : ly * 4.0));
            const float R = RADIO_BOVEDA * 0.97f;

            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE);     // son luz: se suman al cielo

            // LA VIA LACTEA: un velo a lo largo de la franja, en dos capas (una
            // ancha y muy tenue, otra estrecha), claro en el eje y nada en el
            // borde. Mas denso hacia el centro de la galaxia.
            {
                const float fuerza = brillo * brillo * (1.0f - 0.55f * luna);
                constexpr int TRAMOS = 72;
                static const float ANCHO[2] = { 0.42f, 0.17f };
                static const float ALFA[2] = { 0.075f, 0.11f };
                for (int capa = 0; capa < 2 && fuerza > 0.02f; ++capa) {
                    for (int ladoV = -1; ladoV <= 1; ladoV += 2) {
                        glBegin(GL_QUAD_STRIP);
                        for (int k = 0; k <= TRAMOS; ++k) {
                            const float l = (float)k / TRAMOS * 6.2831853f - 3.14159265f;
                            const float dens = Atmosfera::viaLactea(l);
                            float e[3], w[3];
                            Atmosfera::puntoGalactico(l, 0.0f, e);
                            Atmosfera::ecuatorialAMundo(e, cosTS, senTS, cosLat, senLat, w);
                            glColor4f(0.74f, 0.82f, 1.0f,
                                      ALFA[capa] * opF(Opciones::VIA_LACTEA) * dens * fuerza *
                                      Atmosfera::extincion(w[1]));
                            glVertex3f(w[0] * R, w[1] * R, w[2] * R);
                            Atmosfera::puntoGalactico(l, ladoV * ANCHO[capa] * (0.7f + 0.5f * dens), e);
                            Atmosfera::ecuatorialAMundo(e, cosTS, senTS, cosLat, senLat, w);
                            glColor4f(0.74f, 0.82f, 1.0f, 0.0f);
                            glVertex3f(w[0] * R, w[1] * R, w[2] * R);
                        }
                        glEnd();
                    }
                }
            }

            // LAS ESTRELLAS, en tres tamanos. Titilan mas cuanto mas bajas
            // estan (mas aire que cruzar), cada una a su ritmo.
            const float tTitilar = (float)glfwGetTime();
            static const float TAM[3] = { 1.5f, 2.2f, 3.2f };
            int desde = 0;
            for (int c = 0; c < 3; ++c) {
                glPointSize((std::max)(1.0f, TAM[c] * g_escalaCielo * opF(Opciones::ESTRELLAS_TAM)));
                if (c > 0) glEnable(GL_POINT_SMOOTH);
                glBegin(GL_POINTS);
                for (int j = desde; j < finClase[c]; ++j) {
                    const int i = orden[j];
                    const Atmosfera::Estrella& e = cat[i];
                    float w[3];
                    Atmosfera::ecuatorialAMundo(e.d, cosTS, senTS, cosLat, senLat, w);
                    if (w[1] < 0.0f) continue;                 // bajo el horizonte
                    const float ext = Atmosfera::extincion(w[1]);
                    float a = Atmosfera::visible(brillo, e.brillo) * ext;
                    if (a < 0.02f) continue;
                    const float amp = (std::min)(1.0f, (0.10f + 0.32f * (1.0f - w[1])) * opF(Opciones::TITILEO));
                    a *= 1.0f - amp + amp * sinf(tTitilar * (3.6f - 2.0f * e.brillo) + (float)i * 2.399f);
                    a *= (0.62f + 0.38f * e.brillo) * (1.0f - luna * 0.45f * (1.0f - e.brillo));
                    glColor4f(e.color[0], e.color[1], e.color[2], a);
                    glVertex3f(w[0] * R, w[1] * R, w[2] * R);
                }
                glEnd();
                desde = finClase[c];
            }
            glDisable(GL_POINT_SMOOTH);

            // UNA ESTRELLA FUGAZ, de vez en cuando: un trazo que se apaga
            // hacia atras.
            if (brillo > 0.5f && opSi(Opciones::FUGACES)) {
                const Atmosfera::Meteoro m = Atmosfera::meteoro(g_horaDelMundoSegundos);
                if (m.hay) {
                    glLineWidth(1.6f);
                    glBegin(GL_LINES);
                    glColor4f(1.0f, 0.97f, 0.88f, m.brillo * brillo);
                    glVertex3f(m.cabeza[0] * R, m.cabeza[1] * R, m.cabeza[2] * R);
                    glColor4f(1.0f, 0.97f, 0.88f, 0.0f);
                    glVertex3f(m.cola[0] * R, m.cola[1] * R, m.cola[2] * R);
                    glEnd();
                    glLineWidth(1.0f);
                }
            }
            glPointSize(1.0f);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
    }

    // Distancia a la que se dibujan: lejos, pero dentro de la boveda.
    constexpr float DIST = 100.0f;
    constexpr float RADIO = 9.0f;    // medio ancho del astro

    // Emite un astro en el punto del cielo que le toca a ese angulo horario.
    // `ladoLuz`: si es la luna, de que lado de la imagen esta la parte
    // iluminada (+1 la derecha, -1 la izquierda, 0 llena o nueva): el disco se
    // gira para que ese lado mire hacia el sol, como en el cielo de verdad.
    auto astro = [&](GLuint tex, double angH, float r, float g, float b,
                     float a, float tam = 1.0f, float ladoLuz = 0.0f) {
        const float RADIO = 9.0f * tam;
        if (tex == 0 || a <= 0.01f) return;

        // Direccion real en el cielo, de las ecuaciones de posicion solar.
        double ddx, ddy, ddz;
        direccionAstro(angH, ddx, ddy, ddz);

        const float cx = (float)(ddx * DIST);
        const float cy = (float)(ddy * DIST);
        const float cz = (float)(ddz * DIST);

        // Base ortonormal para orientar el quad de frente a la camara: como
        // el astro esta en la direccion (cx,cy,cz), basta con dos vectores
        // perpendiculares a esa direccion.
        const float len = sqrtf(cx*cx + cy*cy + cz*cz);
        if (len < 1e-3f) return;
        const float dx = cx/len, dy = cy/len, dz = cz/len;

        // Derecha = normalizar(cruz(arriba_mundo, direccion)).
        float rx = -dz, ry = 0.0f, rz = dx;
        const float rl = sqrtf(rx*rx + rz*rz);
        if (rl < 1e-3f) { rx = 1.0f; ry = 0.0f; rz = 0.0f; }
        else            { rx /= rl; rz /= rl; }

        // Arriba = cruz(direccion, derecha).
        float ux = dy*rz - dz*ry;
        float uy = dz*rx - dx*rz;
        float uz = dx*ry - dy*rx;

        if (ladoLuz != 0.0f) {
            double sdx, sdy, sdz;
            direccionAstro(angSol, sdx, sdy, sdz);
            const float pd = (float)(sdx * dx + sdy * dy + sdz * dz);
            const float px = (float)sdx - dx * pd, py = (float)sdy - dy * pd, pz = (float)sdz - dz * pd;
            const float ax = px * rx + py * ry + pz * rz, ay = px * ux + py * uy + pz * uz;
            if (ax * ax + ay * ay > 1e-8f) {
                float th = atan2f(ay, ax);
                if (ladoLuz < 0.0f) th += 3.14159265f;
                const float c = cosf(th), sn = sinf(th);
                const float nrx = rx * c + ux * sn, nry = ry * c + uy * sn, nrz = rz * c + uz * sn;
                const float nux = -rx * sn + ux * c, nuy = -ry * sn + uy * c, nuz = -rz * sn + uz * c;
                rx = nrx; ry = nry; rz = nrz;
                ux = nux; uy = nuy; uz = nuz;
            }
        }

        g_textureManager->bindOptimized(tex);
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f);
        glVertex3f(cx - rx*RADIO - ux*RADIO, cy - ry*RADIO - uy*RADIO,
                   cz - rz*RADIO - uz*RADIO);
        glTexCoord2f(1.0f, 0.0f);
        glVertex3f(cx + rx*RADIO - ux*RADIO, cy + ry*RADIO - uy*RADIO,
                   cz + rz*RADIO - uz*RADIO);
        glTexCoord2f(1.0f, 1.0f);
        glVertex3f(cx + rx*RADIO + ux*RADIO, cy + ry*RADIO + uy*RADIO,
                   cz + rz*RADIO + uz*RADIO);
        glTexCoord2f(0.0f, 1.0f);
        glVertex3f(cx - rx*RADIO + ux*RADIO, cy - ry*RADIO + uy*RADIO,
                   cz - rz*RADIO + uz*RADIO);
        glEnd();
    };

    // Altura sobre el horizonte de un astro, en el rango -1..1.
    auto alturaDe = [&](double angH) {
        double ax, ay, az;
        direccionAstro(angH, ax, ay, az);
        (void)ax; (void)az;
        return (float)ay;
    };

    // ------------------------------------------------------------------
    // EL HALO
    // ------------------------------------------------------------------
    // La luz que el aire dispersa alrededor del astro. Sin el, el sol era
    // una pegatina sobre un cielo liso; con el, el cielo se aclara a su
    // alrededor como pasa de verdad. Es un abanico de 17 vertices, del color
    // del astro en el centro a transparente en el borde, sumado al cielo
    // (GL_ONE): solo aclara, nunca tapa.
    //
    // Va ANTES que el astro, para que la textura quede encima.
    const float mejoraCielo = g_opciones[Opciones::ATMOSFERA] / 100.0f;
    auto halo = [&](double angH, float radio, float r, float g, float b,
                    float a) {
        if (a <= 0.01f) return;
        double ddx, ddy, ddz;
        direccionAstro(angH, ddx, ddy, ddz);
        const float dx = (float)ddx, dy = (float)ddy, dz = (float)ddz;
        float rx = -dz, rz = dx;
        const float rl = sqrtf(rx * rx + rz * rz);
        if (rl < 1e-3f) { rx = 1.0f; rz = 0.0f; } else { rx /= rl; rz /= rl; }
        const float ux = dy * rz, uy = dz * rx - dx * rz, uz = -dy * rx;
        const float d = DIST * 1.01f;     // detras del astro
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(r, g, b, a);
        glVertex3f(dx * d, dy * d, dz * d);
        constexpr int LADOS = 16;
        for (int k = 0; k <= LADOS; ++k) {
            const float ang = (float)k / LADOS * 6.2831853f;
            const float cs = cosf(ang) * radio, sn = sinf(ang) * radio;
            glColor4f(r, g, b, 0.0f);
            glVertex3f(dx * d + rx * cs + ux * sn,
                       dy * d + uy * sn,
                       dz * d + rz * cs + uz * sn);
        }
        glEnd();
        glEnable(GL_TEXTURE_2D);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    };

    // Las texturas de los astros no cambian: se buscan una vez, no con una
    // cadena y un candado en cada frame.
    static GLuint texSol = 0;
    if (texSol == 0)  texSol  = g_textureManager->getTexture("Objetos cosmicos/Sol.png");
    // Las ocho fases de la luna (ver Atmosfera::faseLunar), del mismo tamano y
    // centradas en el mismo disco: al cambiar de fase la luna no se mueve.
    // Lo oscuro de cada imagen es transparente: deja ver el cielo.
    static const char* const FASES[Atmosfera::NUM_FASES] = {
        "Objetos cosmicos/Luna nueva.png",
        "Objetos cosmicos/Creciente.png",
        "Objetos cosmicos/Cuarto creciente.png",
        "Objetos cosmicos/Luna gibosa creciente.png",
        "Objetos cosmicos/Luna llena.png",
        "Objetos cosmicos/Luna gibosa menguante.png",
        "Objetos cosmicos/Cuarto menguante.png",
        "Objetos cosmicos/Luna menguante.png",
    };
    static GLuint texFase[Atmosfera::NUM_FASES] = {};
    const double diasMundo = g_horaDelMundoSegundos / SEGUNDOS_POR_DIA;
    const int fase = Atmosfera::faseLunar(diasMundo);
    if (texFase[fase] == 0) texFase[fase] = g_textureManager->getTexture(FASES[fase]);
    const GLuint texLuna = texFase[fase];

    // ------------------------------------------------------------------
    // EL SOL
    // ------------------------------------------------------------------
    // Se desvanece al rozar el horizonte, igual que en la realidad: no
    // desaparece de golpe, se apaga a medida que se hunde.
    //
    // El margen es pequeno (0.08 de altura, unos 5 grados) porque el sol
    // tarda poco en ocultarse una vez toca el horizonte.
    constexpr float MARGEN = 0.08f;
    const float altSol = alturaDe(angSol);
    if (altSol > -MARGEN) {
        const float vis = (altSol < 0.0f ? (1.0f + altSol / MARGEN) : 1.0f) * tapaCielo();
        // Al amanecer y al atardecer el sol se ve rojizo: la luz atraviesa
        // mas atmosfera y se filtran los azules. Es el mismo motivo por el
        // que el cielo se tine de naranja a esas horas.
        const float bajo = 1.0f - fminf(altSol / 0.25f, 1.0f);
        // El halo crece y se calienta al bajar: al atardecer la luz cruza
        // mucho mas aire y se dispersa en un resplandor ancho y naranja; a
        // mediodia queda un aro blanco y discreto.
        halo(angSol, RADIO * (3.0f + 3.5f * bajo) * opF(Opciones::SOL_TAM),
             1.0f, 0.92f - 0.35f * bajo, 0.75f - 0.55f * bajo,
             (0.28f + 0.30f * bajo) * vis * mejoraCielo * opF(Opciones::HALO_SOL));
        // La textura del sol (Sol.png, de "Sol total") lleva su propio
        // resplandor alrededor: el cuadro es mas grande que el disco.
        astro(texSol,
              angSol,
              1.0f,
              1.0f - bajo * 0.25f,
              1.0f - bajo * 0.55f,
              vis, 1.6f * opF(Opciones::SOL_TAM));
    }

    // ------------------------------------------------------------------
    // LA LUNA
    // ------------------------------------------------------------------
    // Va por detras del sol tanto como dice su fase (la elongacion): junto a
    // el en luna nueva, un cuarto de vuelta en los cuartos, enfrente en la
    // llena. Por eso en los cuartos se ve DE DIA. Recorre el mismo cielo con
    // las mismas ecuaciones: sale por el este y se pone por el oeste.
    const double angLuna = angSol - Atmosfera::elongacion(diasMundo);
    const float iluminado = Atmosfera::iluminada(diasMundo);
    const float opacidad = Atmosfera::opacidadLuna(luzSolar());
    const float altLuna = alturaDe(angLuna);
    if (altLuna > -MARGEN) {
        const float vis = (altLuna < 0.0f ? (1.0f + altLuna / MARGEN) : 1.0f) * tapaCielo();
        // La luna baja tambien se ve mas calida, pero mucho menos marcada
        // que el sol: su luz es reflejada y mucho mas tenue.
        const float bajo = 1.0f - fminf(altLuna / 0.25f, 1.0f);
        // La luna tambien tiene halo, frio y tenue: solo se ve de noche,
        // cuando no hay cielo claro que lo tape.
        // El halo crece con lo iluminada que esta: en luna nueva no hay.
        halo(angLuna, RADIO * 2.6f * opF(Opciones::LUNA_TAM), 0.62f, 0.72f, 1.0f,
             0.16f * vis * iluminado * (1.0f - luzSolar()) * mejoraCielo * opF(Opciones::HALO_LUNA));
        // El disco de la fase de esta noche; de dia, palido.
        astro(texLuna,
              angLuna,
              1.0f,
              1.0f - bajo * 0.10f,
              1.0f - bajo * 0.20f,
              vis * opacidad, 0.62f * opF(Opciones::LUNA_TAM),
              fase == 0 || fase == 4 ? 0.0f : (fase < 4 ? 1.0f : -1.0f));
    }

    // ------------------------------------------------------------------
    // LAS NUBES
    // ------------------------------------------------------------------
    // Despues del sol y la luna: los tapan al pasar. Cumulos de bolas que
    // nacen, respiran y se deshacen (ver render/Nubes.h y NubesGL.h). Con la
    // MEJORA ATMOSFERICA a 0 no se dibujan: es la opcion de quien necesita
    // cada frame.
    if (mejoraCielo > 0.0f && g_gameState && opSi(Opciones::NUBES)) {   // CIELO > VER NUBES
        static Nubes::Bola bolas[Nubes::MAX_BOLAS];
        static Render::DibujoNubes dibujoNubes;
        const Vec3& pie = g_gameState->player.position;
        // Cuantas y que tan grandes las decide el clima: con tormenta se
        // juntan en un manto bajo y oscuro.
        // ⭐ LAS NUBES SE RECALCULAN UNAS VECES POR SEGUNDO, NO EN CADA CUADRO
        // (ver Render::DibujoNubes::montar): generarlas, ordenarlas y
        // mandarlas una a una eran 12 ms por cuadro con el cielo cubierto.
        // Se rehacen cada NUBES_CADA_S, y antes si el jugador se ha movido
        // mucho (cayendo, volando en creativo) o el tiempo cambia de golpe.
        {
            static double ultimaVez = -1e9;
            static float px0 = 0.0f, py0 = 0.0f, pz0 = 0.0f, cob0 = -1.0f;
            const double ahoraN = glfwGetTime();
            const float mx = pie.x - px0, my = pie.y - py0, mz = pie.z - pz0;
            if (ahoraN - ultimaVez >= NUBES_CADA_S || mx * mx + my * my + mz * mz > 9.0f ||
                std::fabs(g_clima.p.cobertura - cob0) > 0.05f || dibujoNubes.nMontadas == 0) {
                const int n = Nubes::generar(g_horaDelMundoSegundos, pie.x, pie.y + 1.62, pie.z,
                                             bolas, Nubes::MAX_BOLAS, g_clima.p.cobertura,
                                             g_clima.p.oscuridad);
                Nubes::ordenar(bolas, n);
                dibujoNubes.montar(bolas, n);
                ultimaVez = ahoraN;
                px0 = pie.x; py0 = pie.y; pz0 = pie.z; cob0 = g_clima.p.cobertura;
            }
        }

        // El sol y "arriba" en espacio de ojo: la matriz ahora solo tiene la
        // rotacion de la camara.
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, m);
        const float arriba[3] = { m[4], m[5], m[6] };
        float sol[3];
        {
            double sx, sy, sz;
            direccionAstro(angSol, sx, sy, sz);
            // De noche la luz que llega es la de la luna.
            if (sy < -0.05) direccionAstro(angLuna, sx, sy, sz);
            const float wx = (float)sx, wy = (float)sy, wz = (float)sz;
            sol[0] = m[0] * wx + m[4] * wy + m[8]  * wz;
            sol[1] = m[1] * wx + m[5] * wy + m[9]  * wz;
            sol[2] = m[2] * wx + m[6] * wy + m[10] * wz;
        }
        const float luz = luzSolar();
        const Atmosfera::Cielo& cielo = g_atmosfera.cielo;
        // De noche apenas la luz de la luna, tenue y fria.
        // Las de tormenta, de un gris plomizo: casi no les llega el sol.
        const float fuerza = (0.07f + 0.93f * luz) * (1.0f - 0.88f * mantoClima());
        float luzSol[3], arribaC[3], abajoC[3];
        for (int k = 0; k < 3; ++k) {
            // Al atardecer les llega ademas la brasa del horizonte: se
            // encienden de naranja y rosa por el lado del sol.
            luzSol[k] = cielo.luzSol[k] * fuerza + cielo.resplandor[k] * 0.55f +
                        g_clima.destello * 1.6f;
            arribaC[k] = (cielo.cenit[k] * 0.55f + cielo.horizonte[k] * 0.45f) * 1.15f;
            abajoC[k] = cielo.horizonte[k] * 0.62f;
            arribaC[k] *= 1.0f - 0.30f * mantoClima();
            abajoC[k] *= 1.0f - 0.45f * mantoClima();
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);       // los punteros son de memoria, no de un VBO
        dibujoNubes.dibujar(sol, arriba, luzSol, arribaC, abajoC, cielo.horizonte);
    }

    // ------------------------------------------------------------------
    // LOS RAYOS
    // ------------------------------------------------------------------
    // Un zigzag de la base de las nubes al suelo, en el rumbo y a la
    // distancia a la que cayo (ver Clima.h), con un resplandor ancho y un
    // nucleo fino, y a veces una rama. Dura lo que su destello: menos de un
    // segundo. Los lejanos quedan mas alla de la boveda y se ven pequenos.
    if (g_clima.nRayosVivos > 0 && g_gameState) {
        const float ojoY = g_gameState->player.position.y + 1.62f;
        const float arribaY = (std::max)(Nubes::SOBRE_OJO, Nubes::ALTURA - ojoY) - 12.0f;
        const float abajoY = -14.0f;
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        for (int i = 0; i < g_clima.nRayosVivos; ++i) {
            const Clima::Rayo& r = g_clima.rayosVivos[i];
            const float a = Clima::destello(r, g_horaDelMundoSegundos - r.t) * 1.8f;
            if (a < 0.02f) continue;
            const float d = (std::min)(r.distancia / 0.6f, 215.0f);
            const float cx = cosf(r.angulo) * d, cz = sinf(r.angulo) * d;
            const float px = -sinf(r.angulo), pz = cosf(r.angulo);   // de lado
            constexpr int TRAMOS = 16;
            float xs[TRAMOS + 1], ys[TRAMOS + 1], zs[TRAMOS + 1];
            uint32_t s = r.semilla;
            float lado = 0.0f;
            for (int k = 0; k <= TRAMOS; ++k) {
                if (k > 0) lado += (Clima::azar(s += 0x9E3779B9u) - 0.5f) * d * 0.045f;
                ys[k] = arribaY + (abajoY - arribaY) * (float)k / (float)TRAMOS;
                xs[k] = cx + px * lado;
                zs[k] = cz + pz * lado;
            }
            for (int pase = 0; pase < 2; ++pase) {
                glLineWidth(pase == 0 ? 6.0f : 2.0f);
                glColor4f(0.78f, 0.84f, 1.0f, (std::min)(1.0f, a * (pase == 0 ? 0.22f : 1.0f)));
                glBegin(GL_LINE_STRIP);
                for (int k = 0; k <= TRAMOS; ++k) glVertex3f(xs[k], ys[k], zs[k]);
                glEnd();
                // La rama: sale de un punto del tercio alto y se abre.
                if (r.semilla & 4u) {
                    const int k0 = 3 + (int)(r.semilla >> 8) % 5;
                    float bx = xs[k0], by = ys[k0], bz = zs[k0];
                    const float abre = (r.semilla & 8u) ? 1.0f : -1.0f;
                    glBegin(GL_LINE_STRIP);
                    glVertex3f(bx, by, bz);
                    for (int k = 1; k <= 5; ++k) {
                        const float paso = (abajoY - arribaY) / (float)TRAMOS;
                        by += paso * 0.8f;
                        bx += px * abre * d * 0.03f + (Clima::azar(s += 0x85EBCA6Bu) - 0.5f) * d * 0.02f;
                        bz += pz * abre * d * 0.03f;
                        glVertex3f(bx, by, bz);
                    }
                    glEnd();
                }
            }
        }
        glLineWidth(1.0f);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    glPopAttrib();
    // glPopAttrib no restaura la mascara de profundidad en todas las
    // implementaciones: se pone a mano para no dejar el render sin depth.
    glDepthMask(GL_TRUE);
}
int cajasDeCeldaMundo(BlockType type, int x, int y, int z, float cajas[][6], int maximo) {
    int n = 0;
    auto anadir = [&](float x0, float y0, float z0, float x1, float y1, float z1) {
        if (n >= maximo) return;
        cajas[n][0] = x0; cajas[n][1] = y0; cajas[n][2] = z0;
        cajas[n][3] = x1; cajas[n][4] = y1; cajas[n][5] = z1;
        ++n;
    };
    const BlockType t = plantaSeca(type);
    if (Formas::esPieza(t)) {
        float c[32][6];
        const int k = Formas::cajasDeChoque(t, [&](int dx, int dy, int dz) {
            return g_gameState ? g_gameState->world.getBlock(x + dx, y + dy, z + dz) : BLOCK_AIR;
        }, c, 32);
        for (int i = 0; i < k; ++i) anadir(c[i][0], c[i][1], c[i][2], c[i][3], c[i][4], c[i][5]);
    } else {
        float a, b, c, d, e, f;
        if (nopalHitboxMundo(type, x, y, z, a, b, c, d, e, f)) anadir(a, b, c, d, e, f);
        else anadir(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    }
    for (const CeldasJuntas::Junto& j : g_celdasJuntas.de(x, y, z)) {
        CeldasJuntas::Caja c[4];
        const int k = cajasDeCosa(j.tipo, j.y0, c);
        for (int i = 0; i < k; ++i) anadir(c[i].x0, c[i].y0, c[i].z0, c[i].x1, c[i].y1, c[i].z1);
    }
    return n;
}
