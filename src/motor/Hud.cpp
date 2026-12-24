// ============================================================================
// ⭐ HUD -- BARRAS, HOTBAR, MANO, CONTORNO Y GRIETAS
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ⭐ LAS TRES BARRAS, ARRIBA A LA IZQUIERDA.
//
// PEDIDO: "pon 3 barras del lado izquierdo hasta arriba": VIDA (roja),
// RESISTENCIA (azul) y ENERGIA (amarilla), cada una con su nombre y sus puntos.
// Lo que se acaba de perder se queda un instante en blanco y se va encogiendo,
// para que se note cuanto fue; por debajo de 25 la barra parpadea. La de
// energia avisa AGOTADO cuando no deja correr.
static void renderBarrasJugador(int width, int height, float dt) {
    (void)height;
    // Las medidas salen de OPCIONES > BARRAS (de fabrica: 260 x 20, 7 de aire).
    const float x = 16.0f, ancho = (std::min)((float)opN(Opciones::BARRAS_ANCHO), width * 0.30f);
    const float alto = (float)opN(Opciones::BARRAS_ALTO);
    const float paso = alto + (float)opN(Opciones::BARRAS_SEPARACION);
    const float umbral = (float)opN(Opciones::BARRAS_UMBRAL);
    // Cada barra llena es su maximo: la energia el suyo, que crece con la
    // resistencia (80..150, ver player/Barras.h), y lo dice: "87/115".
    struct Fila { const char* nombre; float valor, maximo; float r, g, b; };
    // ⭐ 2026-12-22, PEDIDO: "añade una nueva estadistica, el Aire": la cuarta,
    // celeste. 100 en tierra y a altura normal; baja bajo el agua (mas cuanto
    // mas hondo), en cuevas hondas y en lo mas alto (ver BarrasJugador).
    constexpr int NUM_FILAS = 4;
    const Fila filas[NUM_FILAS] = {
        { "VIDA", g_barras.vida, BarrasJugador::MAXIMO, 0.84f, 0.17f, 0.17f },
        { "RESISTENCIA", g_barras.resistencia, BarrasJugador::RESISTENCIA_MAX, 0.22f, 0.48f, 0.86f },
        { g_barras.agotado ? "AGOTADO" : "ENERGIA", g_barras.energia, g_barras.energiaMax(), 0.93f, 0.76f, 0.16f },
        { "AIRE", g_barras.aire, BarrasJugador::AIRE_MAX, 0.35f, 0.80f, 0.95f },
    };
    static float estela[NUM_FILAS] = { 100.0f, 100.0f, 100.0f, 100.0f };
    const float tiempo = (float)glfwGetTime();
    glDisable(GL_TEXTURE_2D);
    auto caja = [](float x0, float y0, float x1, float y1) {
        glBegin(GL_QUADS);
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
    };
    // El panel de fondo.
    glColor4f(0.03f, 0.03f, 0.05f, opF(Opciones::BARRAS_PANEL));
    caja(x - 6.0f, 10.0f, x + ancho + 6.0f, 16.0f + NUM_FILAS * paso + 1.0f);
    for (int i = 0; i < NUM_FILAS; ++i) {
        const Fila& f = filas[i];
        const float y = 16.0f + i * paso, v = (std::max)(0.0f, (std::min)(100.0f, 100.0f * f.valor / f.maximo));
        if (estela[i] < v || !opSi(Opciones::BARRAS_ESTELA)) estela[i] = v;
        else estela[i] = (std::max)(v, estela[i] - 35.0f * dt);
        const float lleno = ancho * v / 100.0f, hasta = ancho * estela[i] / 100.0f;
        const bool bajo = v < umbral && i != 1 && opSi(Opciones::BARRAS_PARPADEO);
        const float late = bajo ? 0.65f + 0.35f * std::sin(tiempo * 9.0f) : 1.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.85f);                    // el borde
        caja(x - 2.0f, y - 2.0f, x + ancho + 2.0f, y + alto + 2.0f);
        glColor4f(f.r * 0.22f, f.g * 0.22f, f.b * 0.22f, 0.95f);   // el canal vacio
        caja(x, y, x + ancho, y + alto);
        glColor4f(1.0f, 1.0f, 1.0f, 0.85f);                    // lo que se acaba de perder
        if (hasta > lleno) caja(x + lleno, y, x + hasta, y + alto);
        glBegin(GL_QUADS);                                      // lo que queda, con degradado
        glColor4f((std::min)(1.0f, f.r * 1.25f) * late, (std::min)(1.0f, f.g * 1.25f) * late, (std::min)(1.0f, f.b * 1.25f) * late, 1.0f);
        glVertex2f(x, y); glVertex2f(x + lleno, y);
        glColor4f(f.r * 0.70f * late, f.g * 0.70f * late, f.b * 0.70f * late, 1.0f);
        glVertex2f(x + lleno, y + alto); glVertex2f(x, y + alto);
        glEnd();
        glColor4f(1.0f, 1.0f, 1.0f, 0.22f);                    // el brillo de arriba
        caja(x, y, x + lleno, y + 3.0f);
        if (opSi(Opciones::BARRAS_MARCAS)) {
            glColor4f(0.0f, 0.0f, 0.0f, 0.30f);                // las marcas de 25 en 25
            for (int k = 1; k < 4; ++k) caja(x + ancho * k / 4.0f - 0.5f, y, x + ancho * k / 4.0f + 0.5f, y + alto);
        }
        // El nombre a la izquierda y los puntos a la derecha. La letra crece
        // con la barra (11 en la de 20 de alto).
        char num[16];
        const int puntos = (int)std::ceil((std::max)(0.0f, f.valor) - 0.001f);
        if (i == 2) std::snprintf(num, sizeof(num), "%d/%d", puntos, (int)std::lround(f.maximo));
        else std::snprintf(num, sizeof(num), "%d", puntos);
        const float letra = (std::max)(7.0f, alto * 0.55f), ty = y + (alto - letra) / 2.0f;
        const float xn = x + ancho - 6.0f - (float)std::strlen(num) * letra * 0.7f;
        const bool conNombre = opSi(Opciones::BARRAS_NOMBRES), conNumero = opSi(Opciones::BARRAS_NUMEROS);
        glColor4f(0.0f, 0.0f, 0.0f, 0.85f);
        if (conNombre) renderText(f.nombre, x + 7.0f, ty + 1.0f, letra);
        if (conNumero) renderText(num, xn + 1.0f, ty + 1.0f, letra);
        glColor4f(1.0f, 1.0f, 1.0f, 0.97f);
        if (conNombre) renderText(f.nombre, x + 6.0f, ty, letra);
        if (conNumero) renderText(num, xn, ty, letra);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

// El dano en la pantalla: un fogonazo rojo en los bordes al recibirlo, y el
// aviso del desmayo. Va aunque el HUD este oculto: es lo que le pasa al cuerpo.
void renderVeloDeDano(int width, int height) {
    const float W = (float)width, H = (float)height;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float poca = g_barras.vida < 25.0f ? (25.0f - g_barras.vida) / 25.0f * 0.30f : 0.0f;
    const float a = (std::min)(1.0f, (std::max)(0.55f * g_barras.golpe, poca) * opF(Opciones::HUD_DANO));
    if (a > 0.004f) {
        const float m = (std::min)(W, H) * 0.28f;
        auto borde = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
            glBegin(GL_QUADS);
            glColor4f(0.75f, 0.02f, 0.02f, a); glVertex2f(x0, y0); glVertex2f(x1, y1);
            glColor4f(0.75f, 0.02f, 0.02f, 0.0f); glVertex2f(x2, y2); glVertex2f(x3, y3);
            glEnd();
        };
        glShadeModel(GL_SMOOTH);
        borde(0, 0, W, 0, W, m, 0, m);
        borde(0, H, W, H, W, H - m, 0, H - m);
        borde(0, 0, 0, H, m, H, m, 0);
        borde(W, 0, W, H, W - m, H, W - m, 0);
    }
    if (g_desmayo > 0.0f) {
        const float k = (std::min)(1.0f, g_desmayo / 1.5f);
        glColor4f(0.0f, 0.0f, 0.0f, 0.75f * k * opF(Opciones::HUD_DESMAYO));
        glBegin(GL_QUADS);
        glVertex2f(0, 0); glVertex2f(W, 0); glVertex2f(W, H); glVertex2f(0, H);
        glEnd();
        const char* txt = "TE DESMAYASTE";
        const float letra = (std::max)(22.0f, H * 0.05f);
        glColor4f(1.0f, 0.85f, 0.80f, k);
        renderText(txt, W / 2.0f - (float)std::strlen(txt) * letra * 0.35f, H * 0.42f, letra);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}
static void renderHidroDebug(int width) {
    if (!g_hidroDebug || !g_gameState || !g_gameState->world.getWorldGen()) return;
    World& w = g_gameState->world;
    const Vec3 p = g_gameState->player.position;
    const int bx = (int)std::floor(p.x), bz = (int)std::floor(p.z);
    const PHWE::Consulta q = PHWE::consultar(w.getWorldGen()->Terrain(), (float)bx + 0.5f, (float)bz + 0.5f);
    // Lo que hay en los bloques de esta columna: la celda de agua mas alta y la mas baja.
    int arriba = -1, abajo = -1, huecos = 0;
    if (w.chunkCargadoEn(bx, bz)) {
        for (int y = CHUNK_HEIGHT - 1; y >= 1; --y) {
            const BlockType b = w.getBlock(bx, y, bz);
            if (esAguaCualquiera(b)) { if (arriba < 0) arriba = y; abajo = y; }
            else if (arriba >= 0 && b == BLOCK_AIR && y > abajo - 1 && y < arriba) ++huecos;
        }
        // Aire ENTRE el agua de arriba y la de abajo: lo que no debe existir.
        huecos = 0;
        for (int y = abajo + 1; y < arriba; ++y) if (w.getBlock(bx, y, bz) == BLOCK_AIR) ++huecos;
    }
    char L[9][96];
    int n = 0;
    std::snprintf(L[n++], 96, "PHWE  X %d  Z %d", bx, bz);
    std::snprintf(L[n++], 96, "CUERPO  %s", PHWE::nombreDe(q.tipo));
    if (q.hayAgua()) {
        std::snprintf(L[n++], 96, "ID  %llX", (unsigned long long)q.id);
        std::snprintf(L[n++], 96, "SUPERFICIE %.1f  FONDO %.1f", q.superficie, q.fondo);
        std::snprintf(L[n++], 96, "HONDO AQUI %.1f M", q.profundidad);
        const float hp = PHWE::profundidadEn(q, p.y);
        const float dens = PHWE::densidadDe(PHWE::salinidadDe(q.tipo));
        std::snprintf(L[n++], 96, "TU: %.1f M  %s", hp, hp > 0.0f ? PHWE::nombreDe(PHWE::zonaDe(hp)) : "FUERA DEL AGUA");
        std::snprintf(L[n++], 96, "PRESION %.0f KPA  LUZ %d%%", PHWE::presionEn(hp, dens) / 1000.0f, (int)(PHWE::luzEn(hp) * 100.0f));
    }
    if (arriba >= 0) std::snprintf(L[n++], 96, "BLOQUES: AGUA Y %d A %d  AIRE DENTRO %d", abajo, arriba, huecos);
    else std::snprintf(L[n++], 96, "BLOQUES: SIN AGUA");
    std::snprintf(L[n++], 96, "VHFE ACTIVAS %d", w.motorHidraulico().celdasActivas());
    const float x0 = (float)width - 330.0f, y0 = 120.0f, alto = 12.0f + 15.0f * (float)n;
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.04f, 0.05f, 0.08f, 0.72f);
    glBegin(GL_QUADS);
    glVertex2f(x0, y0); glVertex2f(x0 + 318.0f, y0); glVertex2f(x0 + 318.0f, y0 + alto); glVertex2f(x0, y0 + alto);
    glEnd();
    for (int k = 0; k < n; ++k) {
        if (k == 0) glColor4f(0.45f, 0.80f, 1.0f, 1.0f); else glColor4f(1.0f, 1.0f, 1.0f, 0.95f);
        renderText(L[k], x0 + 8.0f, y0 + 7.0f + 15.0f * (float)k, 10.0f);
    }
    glDisable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

static void renderBrujula(int width, const Vec3& adelante) {
    // Las medidas y lo que se ve salen de OPCIONES > BRUJULA.
    const float izq = 16.0f + (std::min)((float)opN(Opciones::BARRAS_ANCHO), width * 0.30f) + 30.0f;   // tras las barras
    const float der = (float)width - 30.0f - (float)opN(Opciones::TERMO_ANCHO) - (float)opN(Opciones::TERMO_MARGEN); // antes del termometro
    if (der - izq < 160.0f) return;
    const float cx = std::floor(0.5f * (izq + der));
    const float medio = std::floor((std::min)(0.5f * (der - izq), (float)opN(Opciones::BRUJULA_ANCHO)));
    const float Y0 = 12.0f, ALTO = (float)opN(Opciones::BRUJULA_ALTO);       // la placa
    const float VISTA = (float)opN(Opciones::BRUJULA_GRADOS);                 // grados a cada lado
    const float LETRA = (float)opN(Opciones::BRUJULA_LETRA);
    const float placa = opF(Opciones::BRUJULA_PLACA), borde = opF(Opciones::BRUJULA_BORDE);
    float rumbo = std::atan2(adelante.x, -adelante.z) * 57.29578f;              // 0 = norte, 90 = este
    if (rumbo < 0.0f) rumbo += 360.0f;
    glDisable(GL_TEXTURE_2D);
    auto caja = [](float x0, float y0, float x1, float y1) {
        glBegin(GL_QUADS);
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
    };
    // Lo que mide un texto con la fuente del juego (cada letra avanza 0,7; la ultima ocupa 0,6).
    auto anchoDe = [](const char* s, float tam) {
        const int n = (int)std::strlen(s);
        return n <= 0 ? 0.0f : ((float)(n - 1) * 0.7f + 0.6f) * tam;
    };
    const float x0 = cx - medio, x1 = cx + medio, y1 = Y0 + ALTO;
    // La placa: fondo parejo y borde fino.
    glColor4f(0.04f, 0.05f, 0.08f, placa);
    caja(x0, Y0, x1, y1);
    glColor4f(1.0f, 1.0f, 1.0f, borde);
    caja(x0, Y0, x1, Y0 + 1.0f); caja(x0, y1 - 1.0f, x1, y1);
    caja(x0, Y0, x0 + 1.0f, y1); caja(x1 - 1.0f, Y0, x1, y1);

    static const char* RUMBOS[8] = { "N", "NE", "E", "SE", "S", "SO", "O", "NO" };
    const float yMarca = y1 - 3.0f;                 // de donde suben las marcas
    const float yLetra = Y0 + 5.0f;
    for (int g = 0; g < 360; g += 15) {
        float d = (float)g - rumbo;
        while (d > 180.0f) d -= 360.0f;
        while (d < -180.0f) d += 360.0f;
        if (d < -VISTA || d > VISTA) continue;
        const float x = std::floor(cx + d / VISTA * (medio - 14.0f) + 0.5f);
        // Llenas casi todo el ancho; solo se apagan al llegar al borde.
        float a = (1.0f - std::fabs(d) / VISTA) / 0.18f;
        if (a > 1.0f) a = 1.0f;
        const bool rumboMayor = (g % 45) == 0, cardinal = (g % 90) == 0;
        if (!rumboMayor && !opSi(Opciones::BRUJULA_MARCAS)) continue;
        const float largo = cardinal ? 7.0f : (rumboMayor ? 5.0f : 3.0f);
        glColor4f(1.0f, 1.0f, 1.0f, (rumboMayor ? 0.85f : 0.45f) * a);
        caja(x - 1.0f, yMarca - largo, x + 1.0f, yMarca);
        if (!rumboMayor) continue;
        if (!cardinal && !opSi(Opciones::BRUJULA_INTERMEDIOS)) continue;
        const char* nombre = RUMBOS[g / 45];
        const float tx = std::floor(x - 0.5f * anchoDe(nombre, LETRA) + 0.5f);
        if (g == 0 && opSi(Opciones::BRUJULA_NORTE_ROJO))
            glColor4f(1.0f, 0.45f, 0.40f, a);                          // el norte: es el que se busca
        else glColor4f(1.0f, 1.0f, 1.0f, (cardinal ? 0.96f : 0.62f) * a);
        renderText(nombre, tx, yLetra, LETRA);
        glDisable(GL_TEXTURE_2D);
    }
    // La muesca fija del centro, arriba y abajo de la placa.
    glColor4f(1.0f, 0.86f, 0.35f, 1.0f);
    glBegin(GL_TRIANGLES);
    glVertex2f(cx - 5.0f, Y0 - 1.0f); glVertex2f(cx + 5.0f, Y0 - 1.0f); glVertex2f(cx, Y0 + 5.0f);
    glVertex2f(cx - 5.0f, y1 + 1.0f); glVertex2f(cx + 5.0f, y1 + 1.0f); glVertex2f(cx, y1 - 5.0f);
    glEnd();
    // Y el rumbo en grados, en su propia plaquita.
    if (opSi(Opciones::BRUJULA_NUMERO)) {
        char grados[8];
        std::snprintf(grados, sizeof(grados), "%03d", ((int)(rumbo + 0.5f)) % 360);
        const float lg = 10.0f, ag = anchoDe(grados, lg);
        glColor4f(0.04f, 0.05f, 0.08f, placa);
        caja(cx - 0.5f * ag - 6.0f, y1 + 3.0f, cx + 0.5f * ag + 6.0f, y1 + 3.0f + lg + 6.0f);
        glColor4f(1.0f, 1.0f, 1.0f, 0.92f);
        renderText(grados, std::floor(cx - 0.5f * ag + 0.5f), y1 + 6.0f, lg);
    }
    glDisable(GL_TEXTURE_2D);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void renderVidaCuerpo(GameState* state, int width, int height, float dt) {
    if (!state || state->screenState != SCREEN_IN_GAME) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // PEDIDO (2026-12-15): "que en creativo, no tenga salud,resistencia y energia y
    // que no tenga temperatura [...] que solo este la brujula".
    const bool hudCreativo = state->currentGameMode == 1;
    if (opSi(Opciones::HUD_BARRAS) && !hudCreativo) renderBarrasJugador(width, height, dt);
    if (g_gameState && opSi(Opciones::HUD_BRUJULA)) renderBrujula(width, g_gameState->player.getForward());
    renderHidroDebug(width);

    // --- LA TEMPERATURA ---
    // PEDIDO: "haz un poco mas pequeno y mejorado el diseno del medidor de
    // temperatura". Antes: 300 px de linea gruesa con tres bolas grandes en un
    // panel de 360 x 80. Ahora 170 px, en un panel de 198 x 50 con el mismo
    // borde y el mismo acabado que las barras de la izquierda: un canal con
    // degradado y brillo, una marca fina por nivel (mas larga en TEMPLADO),
    // un copo y una llama pequenos en los extremos en vez de bolas, y una
    // aguja blanca con su flecha del color del nivel.
    if (opSi(Opciones::HUD_TERMOMETRO) && !hudCreativo) {
        // Las medidas y lo que se ve salen de OPCIONES > TERMOMETRO.
        const float ancho = (float)opN(Opciones::TERMO_ANCHO), alto = (float)opN(Opciones::TERMO_ALTO);
        const float xb = width - (float)opN(Opciones::TERMO_MARGEN), xa = xb - ancho;
        const float y = (float)opN(Opciones::TERMO_ALTURA);   // el centro del canal; debajo del aviso de GUARDANDO
        auto caja = [](float x0, float y0, float x1, float y1) {
            glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
            glEnd();
        };
        const float t = g_temperatura.cuerpo;
        const TemperaturaJugador::Color cm = TemperaturaJugador::colorNivel(t);
        const TemperaturaJugador::Color fr = TemperaturaJugador::colorNivel(-5.0f),
                                        ca = TemperaturaJugador::colorNivel(5.0f);

        // El panel, con un filo del color del nivel por arriba.
        const float px0 = xa - 14.0f, px1 = xb + 14.0f, py0 = y - 22.0f, py1 = y + 28.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.55f);
        caja(px0 - 1.0f, py0 - 1.0f, px1 + 1.0f, py1 + 1.0f);
        glColor4f(0.05f, 0.05f, 0.08f, opF(Opciones::TERMO_PANEL));
        caja(px0, py0, px1, py1);
        if (opSi(Opciones::TERMO_FILO)) {
            glColor4f(cm.r, cm.g, cm.b, 0.85f);
            caja(px0, py0, px1, py0 + 2.0f);
        }

        // El canal: borde negro y el degradado del azul al blanco y al rojo.
        const float y0 = y - alto / 2.0f, y1 = y + alto / 2.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.90f);
        caja(xa - 2.0f, y0 - 2.0f, xb + 2.0f, y1 + 2.0f);
        glBegin(GL_QUAD_STRIP);
        for (int k = 0; k <= 20; ++k) {
            const float u = k / 20.0f;
            const TemperaturaJugador::Color c = TemperaturaJugador::colorNivel((u - 0.5f) * 10.0f);
            glColor4f((std::min)(1.0f, c.r * 1.12f), (std::min)(1.0f, c.g * 1.12f), (std::min)(1.0f, c.b * 1.12f), 1.0f);
            glVertex2f(xa + ancho * u, y0);
            glColor4f(c.r * 0.68f, c.g * 0.68f, c.b * 0.68f, 1.0f);
            glVertex2f(xa + ancho * u, y1);
        }
        glEnd();
        glColor4f(1.0f, 1.0f, 1.0f, 0.25f);          // el brillo de arriba
        caja(xa, y0, xb, y0 + 2.0f);
        // Una marca por nivel; la del centro (TEMPLADO), mas larga.
        for (int k = 1; k < 10 && opSi(Opciones::TERMO_MARCAS); ++k) {
            const float xk = xa + ancho * k / 10.0f;
            glColor4f(0.0f, 0.0f, 0.0f, k == 5 ? 0.75f : 0.32f);
            caja(xk - 0.5f, k == 5 ? y0 - 2.0f : y0, xk + 0.5f, k == 5 ? y1 + 2.0f : y1);
        }

        // Los extremos: un copo a la izquierda y una llama a la derecha.
        if (opSi(Opciones::TERMO_ICONOS)) {
            const float cx = xa - 1.0f, cy = y + 17.0f, r = 5.0f;
            glLineWidth(1.5f);
            glColor4f(fr.r * 0.6f + 0.4f, fr.g * 0.6f + 0.4f, fr.b * 0.4f + 0.6f, 1.0f);
            glBegin(GL_LINES);
            for (int k = 0; k < 3; ++k) {
                const float an = k * 1.0471976f;
                glVertex2f(cx - std::cos(an) * r, cy - std::sin(an) * r);
                glVertex2f(cx + std::cos(an) * r, cy + std::sin(an) * r);
            }
            glEnd();
            glLineWidth(1.0f);
            const float fx = xb + 1.0f, fy = y + 22.0f;
            glColor4f(ca.r, ca.g * 0.8f, ca.b * 0.6f, 1.0f);
            glBegin(GL_TRIANGLES);
            glVertex2f(fx - 4.5f, fy); glVertex2f(fx + 4.5f, fy); glVertex2f(fx + 0.5f, fy - 11.0f);
            glColor4f(1.0f, 0.86f, 0.35f, 1.0f);
            glVertex2f(fx - 2.2f, fy); glVertex2f(fx + 2.2f, fy); glVertex2f(fx, fy - 5.5f);
            glEnd();
        }

        // La aguja: donde esta el cuerpo. Blanca con borde negro, y encima la
        // flecha del color del nivel.
        const float xm = xa + ancho * (std::max)(0.0f, (std::min)(1.0f, 0.5f + t / 10.0f));
        if (opSi(Opciones::TERMO_AGUJA)) {
            glColor4f(0.0f, 0.0f, 0.0f, 0.95f);
            caja(xm - 3.0f, y0 - 4.0f, xm + 3.0f, y1 + 4.0f);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            caja(xm - 1.5f, y0 - 3.0f, xm + 1.5f, y1 + 3.0f);
            glColor4f(0.0f, 0.0f, 0.0f, 0.95f);
            glBegin(GL_TRIANGLES);
            glVertex2f(xm, y0 - 3.0f); glVertex2f(xm - 7.0f, y0 - 13.0f); glVertex2f(xm + 7.0f, y0 - 13.0f);
            glColor4f(cm.r, cm.g, cm.b, 1.0f);
            glVertex2f(xm, y0 - 5.5f); glVertex2f(xm - 4.5f, y0 - 11.5f); glVertex2f(xm + 4.5f, y0 - 11.5f);
            glEnd();
        }

        // El nombre del nivel, centrado bajo el canal, con su sombra.
        if (opSi(Opciones::TERMO_NOMBRE)) {
            const char* nombre = TemperaturaJugador::nombreNivel(g_temperatura.nivel());
            const float letra = 11.0f;
            const float tx = xa + ancho / 2.0f - (float)std::strlen(nombre) * letra * 0.35f, ty = y + 11.0f;
            glColor4f(0.0f, 0.0f, 0.0f, 0.85f);
            renderText(nombre, tx + 1.0f, ty + 1.0f, letra);
            glColor4f(cm.r * 0.5f + 0.5f, cm.g * 0.5f + 0.5f, cm.b * 0.5f + 0.5f, 1.0f);
            renderText(nombre, tx, ty, letra);
        }
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

// ⭐ EL VELO DE LA TEMPERATURA: el color del nivel sobre toda la pantalla y,
// en los extremos, los bordes que se oscurecen hacia ese color.
void renderVeloTemperatura(int width, int height) {
    const TemperaturaJugador::Efectos& f = g_efectosTemp;
    if (f.tinte[3] <= 0.0f && f.vineta <= 0.0f) return;
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    const float W = (float)width, H = (float)height;
    // Con calor el velo respira despacio (el aire que tiembla).
    const float ondea = 1.0f + 0.25f * f.ondulacion * std::sin((float)glfwGetTime() * 2.1f);
    glColor4f(f.tinte[0], f.tinte[1], f.tinte[2], f.tinte[3] * ondea);
    glBegin(GL_QUADS);
    glVertex2f(0, 0); glVertex2f(W, 0); glVertex2f(W, H); glVertex2f(0, H);
    glEnd();
    if (f.vineta > 0.0f) {
        const float a = 0.55f * f.vineta, r = f.tinte[0] * 0.35f, g = f.tinte[1] * 0.35f, b = f.tinte[2] * 0.35f;
        const float m = std::fmin(W, H) * 0.30f;
        auto borde = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3) {
            glBegin(GL_QUADS);
            glColor4f(r, g, b, a); glVertex2f(x0, y0); glVertex2f(x1, y1);
            glColor4f(r, g, b, 0.0f); glVertex2f(x2, y2); glVertex2f(x3, y3);
            glEnd();
        };
        borde(0, 0, W, 0, W, m, 0, m);
        borde(0, H, W, H, W, H - m, 0, H - m);
        borde(0, 0, 0, H, m, H, m, 0);
        borde(W, 0, W, H, W - m, H, W - m, 0);
    }
    glColor4f(1, 1, 1, 1);
}

// ============================================================================
// ⭐ LA HOTBAR SE DIBUJA SIEMPRE, PERO SE REHACE SOLO SI CAMBIA
// ============================================================================
// PEDIDO: "la hotbar siempre se estara renderizando pero se actualizara solo
// cuando un item tengas".
//
// Dibujarla son nueve fondos, nueve iconos (algunos cubos 3D), los numeros y
// las barras de vida: cientos de llamadas en modo inmediato, cada frame, para
// pintar lo mismo. Ahora se graba en una lista de OpenGL (display list) y se
// repite tal cual; solo se vuelve a grabar cuando cambia algo de lo que
// muestra: que item hay en cada casilla, cuantos, su desgaste, cual esta
// seleccionada o el tamano de la ventana.
//
// Dos cuidados:
//   - El frame en que cambia se dibuja SIN grabar, y se graba al siguiente: si
//     un icono crea su textura la primera vez, esa carga no puede quedar
//     metida dentro de la lista (se repetiria en cada frame).
//   - La lista repite sus propios glBindTexture, asi que despues hay que
//     olvidar la cache de "textura atada" del gestor.
// Con la depuracion de la hotbar (F6) no se graba: muestra datos que cambian.
// Y por si una textura llega tarde, se regraba igualmente cada pocos segundos.
void renderHotbar(Inventory* inventory, int width, int height) {
    static GLuint lista = 0;
    static uint64_t firmaGrabada = 0, firmaVista = 0;
    static int framesIgual = 0;
    static double grabadaEn = -1e9;
    if (DEBUG_HOTBAR || !inventory) { renderHotbarDirecto(inventory, width, height); return; }

    uint64_t f = 1469598103934665603ull;
    auto mezclar = [&f](uint64_t v) { f ^= v; f *= 1099511628211ull; };
    for (int i = 0; i < 9; ++i) {
        const auto& sl = inventory->slots[(size_t)i];
        mezclar((uint64_t)(uint32_t)sl.blockType);
        mezclar((uint64_t)(uint32_t)sl.count);
        mezclar((uint64_t)(uint32_t)sl.vidaMedios);
    }
    mezclar((uint64_t)(uint32_t)inventory->selectedSlot);
    mezclar((uint64_t)(uint32_t)width);
    mezclar((uint64_t)(uint32_t)height);
    // Las opciones de OPCIONES > HOTBAR: si cambian, se vuelve a grabar.
    for (int id = Opciones::HOTBAR_CASILLA; id <= Opciones::HOTBAR_DESGASTE; ++id)
        mezclar((uint64_t)(uint32_t)g_opciones[id]);

    framesIgual = (f == firmaVista) ? framesIgual + 1 : 0;
    firmaVista = f;
    const double ahora = glfwGetTime();
    const bool vigente = lista != 0 && f == firmaGrabada && ahora - grabadaEn < 5.0;
    if (vigente) {
        glCallList(lista);
    } else if (framesIgual >= 1) {
        // Lleva un frame igual: las texturas ya existen. Se graba.
        if (lista == 0) lista = glGenLists(1);
        if (g_textureManager) g_textureManager->resetBindCache();
        if (lista != 0) {
            glNewList(lista, GL_COMPILE_AND_EXECUTE);
            renderHotbarDirecto(inventory, width, height);
            glEndList();
            firmaGrabada = f;
            grabadaEn = ahora;
        } else {
            renderHotbarDirecto(inventory, width, height);
        }
    } else {
        renderHotbarDirecto(inventory, width, height);
    }
    if (g_textureManager) g_textureManager->resetBindCache();
}

void renderHotbarDirecto(Inventory* inventory, int width, int height) {
    // ========================================================================
    // ESTADO GL COMPLETO Y EXPLÍCITO (no heredar NADA del render del mundo)
    // ========================================================================
    // La hotbar solo desactivaba depth/fog/lighting. Todo lo demás lo
    // heredaba del render del mundo, y cualquiera de esos estados basta para
    // que los iconos no se vean:
    //
    //   GL_ALPHA_TEST   activo con GL_GREATER 0.1 (main.cpp:14319). Descarta
    //                   píxeles con alpha bajo. En texturas de item con
    //                   fondo transparente o canal alfa raro, recorta el
    //                   icono entero.
    //   glTexEnv        si el mundo lo dejó en GL_MODULATE con un color de
    //                   vértice oscuro, la textura sale negra. Se fuerza a
    //                   GL_REPLACE: el color de vértice se ignora y se pinta
    //                   la textura tal cual.
    //   Matriz GL_TEXTURE  si quedó una transformación de UV, las coordenadas
    //                   0..1 muestrean fuera de la imagen.
    //   GL_CULL_FACE    con winding contrario, el quad se descarta entero.
    //   GL_TEXTURE_GEN  generación automática de coordenadas: ignora glTexCoord.
    //
    // Se fija todo aquí sin condiciones. Es la parte "bruta" del arreglo, y
    // es la correcta: un renderizador de UI no debe depender del estado que
    // le dejó otro subsistema.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_FOG);
    glDisable(GL_LIGHTING);
    glDisable(GL_ALPHA_TEST);      // <- clave: no recortar píxeles del icono
    glDisable(GL_CULL_FACE);       // <- clave: no descartar el quad
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_TEXTURE_GEN_S);
    glDisable(GL_TEXTURE_GEN_T);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_STENCIL_TEST);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // MODULATE por defecto (los fondos y bordes usan glColor);
    // el icono cambia puntualmente a REPLACE al dibujarse.
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    // Matriz de textura limpia: UV 0..1 = imagen completa.
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);

    // Las medidas y lo que se ve salen de OPCIONES > HOTBAR.
    float slotSize = (float)opN(Opciones::HOTBAR_CASILLA);
    float spacing = (float)opN(Opciones::HOTBAR_SEPARACION);
    float totalWidth = 9 * slotSize + 8 * spacing;
    float startX = (width - totalWidth) / 2.0f;
    float startY = height - (float)opN(Opciones::HOTBAR_ALTURA);
    const float fondo = opF(Opciones::HOTBAR_FONDO), fondoElegida = opF(Opciones::HOTBAR_SELECCION);
    const bool bordes = opSi(Opciones::HOTBAR_BORDES);

    // Renderizar los 9 slots del hotbar
    for (int i = 0; i < 9; i++) {
        float x = startX + i * (slotSize + spacing);
        float y = startY;

        // ⭐ CRÍTICO: apagar el texturizado antes de los quads de color plano.
        // El icono del slot ANTERIOR dejó GL_TEXTURE_2D activo, así que el
        // fondo y el borde se dibujaban MULTIPLICADOS por esa textura en vez
        // de con su color: por eso los slots salían como cuadros grises
        // apagados y el icono real quedaba invisible bajo esa capa.
        glDisable(GL_TEXTURE_2D);

        // Fondo del slot (gris oscuro semi-transparente)
        if (i == inventory->selectedSlot) {
            // Slot seleccionado (más claro y con borde blanco)
            glColor4f(0.5f, 0.5f, 0.5f, fondoElegida);
        } else {
            glColor4f(0.2f, 0.2f, 0.2f, fondo);
        }

        glBegin(GL_QUADS);
        glVertex2f(x, y);
        glVertex2f(x + slotSize, y);
        glVertex2f(x + slotSize, y + slotSize);
        glVertex2f(x, y + slotSize);
        glEnd();

        // Borde del slot
        if (i == inventory->selectedSlot) {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f); // Blanco para seleccionado
            glLineWidth(3);
        } else {
            glColor4f(0.5f, 0.5f, 0.5f, 0.9f); // Gris para no seleccionados
            glLineWidth(2);
        }

        // Sin BORDES, la elegida se sigue marcando con su borde blanco.
        if (bordes || i == inventory->selectedSlot) {
            glBegin(GL_LINE_LOOP);
            glVertex2f(x, y);
            glVertex2f(x + slotSize, y);
            glVertex2f(x + slotSize, y + slotSize);
            glVertex2f(x, y + slotSize);
            glEnd();
        }
        glLineWidth(1.0f);

        // Renderizar el bloque (si hay)
        InventorySlot& slot = inventory->slots[i];
        if (!slot.isEmpty()) {
            float blockSize = slotSize * opF(Opciones::HOTBAR_ICONO);   // 40 en la casilla de 50
            float blockX = x + (slotSize - blockSize) / 2.0f;
            float blockY = y + (slotSize - blockSize) / 2.0f - 5.0f;

            // ================================================================
            // ICONO: cubo isométrico 3D para bloques, sprite para items
            // ================================================================
            // La resolución de textura y todo el dibujado viven en
            // drawItemIcon(), compartido con el inventario para que el mismo
            // objeto se vea igual en los dos sitios.
            drawItemIcon(slot.blockType,
                         blockX + blockSize * 0.5f,
                         blockY + blockSize * 0.5f,
                         blockSize);

            // Sin borde alrededor del icono: en un cubo isométrico el
            // rectángulo lo encajona y rompe la ilusión de volumen.

            // ================================================================
            // ⭐ BARRITA DE VIDA DE LA HERRAMIENTA
            // ================================================================
            // Va DEBAJO del icono, dentro del slot, y solo aparece en objetos
            // que se gastan (hoy, el hacha). Siempre visible mientras el
            // objeto esté ahí: no se desvanece ni sale solo al usarla, porque
            // el jugador tiene que poder mirar la hotbar y saber cuánta le
            // queda sin tener que golpear algo.
            //
            // El ancho es la vida que queda; el resto se ve como el canal
            // oscuro del fondo, así que se lee de un vistazo.
            const float vidaFrac = inventory->vidaFraccionSlot(i);
            if (vidaFrac >= 0.0f && opSi(Opciones::HOTBAR_DESGASTE)) {
                const float margen  = 6.0f;
                const float anchoTot = slotSize - margen * 2.0f;
                const float altura   = 4.0f;
                const float bx = x + margen;
                // Pegada al borde de abajo del slot, sin llegar a tocarlo.
                const float by = y + slotSize - altura - 5.0f;

                glDisable(GL_TEXTURE_2D);

                // Canal de fondo: el hueco de lo ya gastado.
                glColor4f(0.10f, 0.10f, 0.10f, 0.85f);
                glBegin(GL_QUADS);
                glVertex2f(bx, by);
                glVertex2f(bx + anchoTot, by);
                glVertex2f(bx + anchoTot, by + altura);
                glVertex2f(bx, by + altura);
                glEnd();

                // La vida, en rojo. Se mantiene roja siempre: es una barra de
                // "lo que le queda al hacha", no un semáforo de peligro, y
                // cambiarle el color la haría competir con los corazones.
                const float anchoVida = anchoTot * vidaFrac;
                if (anchoVida > 0.0f) {
                    glColor4f(0.85f, 0.13f, 0.13f, 1.0f);
                    glBegin(GL_QUADS);
                    glVertex2f(bx, by);
                    glVertex2f(bx + anchoVida, by);
                    glVertex2f(bx + anchoVida, by + altura);
                    glVertex2f(bx, by + altura);
                    glEnd();
                }
            }

            // Contador de items (si hay más de 1)
            // El contador se dibuja DESPUÉS del icono, así que queda siempre
            // por encima de la textura (requisito 13).
            if (!opSi(Opciones::HOTBAR_CANTIDAD)) {
                // HOTBAR > CANTIDAD en NO: sin contador.
            } else if (isInfiniteStack(slot.count)) {
                // ⭐ Stack inagotable (creativo): símbolo ∞ en vez de número.
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                drawInfinitySymbol(x + slotSize - 14.0f,
                                   y + slotSize - 12.0f, 16.0f);
            } else if (slot.count > 1) {
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                char countStr[8];
                snprintf(countStr, sizeof(countStr), "%d", slot.count);
                // Desplazamiento según el número de dígitos, para que un
                // contador de 3 cifras (hasta 187) no se salga del slot.
                const float digitShift = (slot.count >= 100) ? 26.0f
                                       : (slot.count >= 10  ? 22.0f : 18.0f);
                renderText(countStr, x + slotSize - digitShift, y + slotSize - 18, 12);
            }

            // ---- DEBUG_HOTBAR (F6) ----
            // ItemID arriba, TextureID abajo. Si el item usa la textura
            // "missing" se marca en rojo, lo que identifica al instante qué
            // slot no tiene textura y por qué.
            if (DEBUG_HOTBAR) {
                const bool real = g_itemTextures.hasValidTexture((int)slot.blockType);
                if (real) glColor4f(0.4f, 1.0f, 0.4f, 1.0f);
                else      glColor4f(1.0f, 0.3f, 0.3f, 1.0f);

                char dbg[16];
                snprintf(dbg, sizeof(dbg), "i%d", (int)slot.blockType);
                renderText(dbg, x + 2, y + 14, 8);

                snprintf(dbg, sizeof(dbg), "t%u",
                         (unsigned)g_itemTextures.resolve((int)slot.blockType));
                renderText(dbg, x + 2, y + 24, 8);
            }
        }

        // Número del slot (1-9)
        if (opSi(Opciones::HOTBAR_NUMEROS)) {
            glColor4f(0.8f, 0.8f, 0.8f, 0.9f);
            char numStr[2];
            snprintf(numStr, sizeof(numStr), "%d", i + 1);
            renderText(numStr, x + 3, y + 3, 10);
        }
    }

    // ---- DEBUG_HOTBAR: estadísticas globales ----
    if (DEBUG_HOTBAR) {
        glColor4f(1.0f, 1.0f, 0.4f, 1.0f);
        char stats[96];
        snprintf(stats, sizeof(stats), "HOTBAR items:%d/%d missing:%d",
                 g_itemTextures.getValidCount(),
                 g_itemTextures.getCachedCount(),
                 g_itemTextures.getMissingUsed());
        renderText(stats, startX, startY - 22.0f, 10);
    }

    // ---- RESTAURAR el estado que espera el render del mundo ----
    // Si no se devuelve, el frame siguiente dibujaría el terreno sin
    // alpha test ni culling y con la matriz de textura tocada.
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.1f);
}

// ============================================================================
// SELECTOR DE BLOQUE
// ============================================================================
// Marca el bloque al que apunta el jugador. Tres cosas lo definen:
//
//   1. SIGUE LA FORMA REAL. La caja sale de formaDeBloque(), la misma que
//      usan el raycast y la colision, asi que una capa de 3 px, una penca o
//      un maguey se marcan con su tamano y no con un cubo de 1x1x1.
//
//   2. SOLO LAS CARAS QUE SE VEN. Se marca cada cara que mira a la camara, y
//      ninguna de las que quedan de espaldas. Pintar las doce aristas hacia
//      que sobre un bloque bajo pareciera una jaula flotando; marcar una sola
//      cara se leia mal desde una esquina, donde el bloque se ve de tres
//      cuartos y hay dos o tres caras a la vista.
//
//   3. SE LEE SOBRE CUALQUIER FONDO. Se traza dos veces: una linea gruesa
//      oscura que hace de sombra y otra fina y clara encima. Asi el contorno
//      tiene borde propio y se recorta contra el verde del pasto, la arena o
//      la roca sin depender del color que haya detras. Un gris al 40% -- lo
//      que habia -- se perdia en cuanto el terreno estaba en sombra.
//
// Es generico: no pregunta que bloque es, dibuja la forma que le den. Un
// bloque nuevo se marca solo con declarar su caja en el proveedor.
void renderBlockOutline(Vec3i blockPos, Vec3 cameraPos, Vec3i normal) {
    if (!g_gameState || !opSi(Opciones::CONTORNO)) return;
    (void)normal;   // ya no hace falta: se marcan TODAS las caras visibles

    const BlockType bsel = g_gameState->world.getBlock(
        blockPos.x, blockPos.y, blockPos.z);

    // CACHE: la forma solo se recalcula al cambiar de bloque o de posicion.
    // Mientras se apunte a lo mismo, se reutiliza la de antes.
    static FormaBloque formaCache;
    static BlockType tipoCache = BLOCK_AIR;
    static Vec3i posCache(-99999, -99999, -99999);

    if (bsel != tipoCache || blockPos.x != posCache.x ||
        blockPos.y != posCache.y || blockPos.z != posCache.z) {
        formaCache = formaDeSeleccion(bsel,
            [&](int dx, int dy, int dz) {
                return g_gameState->world.getBlock(blockPos.x + dx,
                                                   blockPos.y + dy,
                                                   blockPos.z + dz);
            },
            blockPos.x, blockPos.y, blockPos.z);
        tipoCache = bsel;
        posCache = blockPos;
    }
    if (formaCache.n <= 0) return;

    // Separacion contra el z-fighting: lo justo para que la linea no pelee
    // con la cara del bloque, sin que parezca flotando.
    constexpr float SELECTION_OFFSET = 0.003f;

    // ⭐ DISCRETO: ENTERO, GRIS OSCURO, FINO Y DIFUMINADO
    //
    // PEDIDO: "haz que el selector de bloques con la mirada cubra todo el
    // bloque o nivel o bloque modificado, pero sea de color gris oscuro muy
    // delgado y no tan visible y muy difuminado".
    //
    // Se trazan las doce aristas de cada pieza (la caja ENTERA, no solo las
    // caras de delante), con la profundidad encendida para que lo que queda
    // detras del propio bloque no se vea a traves de el. El difuminado son
    // tres pasadas suavizadas del mismo gris: dos anchas casi transparentes,
    // que hacen de halo, y una fina en el centro.
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    const float bx = (float)blockPos.x;
    const float by = (float)blockPos.y;
    const float bz = (float)blockPos.z;

    // ⭐ SE MARCAN LAS CARAS QUE EL JUGADOR VE, NO UNA SOLA
    //
    // Antes se dibujaba unicamente la cara del impacto. Desde una esquina eso
    // se lee mal: el bloque se ve de tres cuartos, con dos o tres caras a la
    // vista, y solo una de ellas quedaba marcada. Parecia que el contorno se
    // hubiera despegado del bloque.
    //
    // Ahora se marca cada cara que MIRA A LA CAMARA, y ninguna de las que
    // quedan de espaldas -- que es justo lo pedido. La prueba es la de
    // siempre para saber si una cara se ve: el producto punto entre su
    // normal y el vector que va de la cara al ojo. Positivo = de cara.
    const CajaForma* piezas[MAX_PIEZAS_FORMA];
    int nPiezas = 0;
    for (int pz = 0; pz < formaCache.n && nPiezas < MAX_PIEZAS_FORMA; ++pz)
        piezas[nPiezas++] = &formaCache.piezas[pz];

    const float O = SELECTION_OFFSET;

    // Las seis caras, cada una con su normal.
    static const int NORMALES[6][3] = {
        { 0, 1, 0}, { 0,-1, 0}, { 1, 0, 0},
        {-1, 0, 0}, { 0, 0, 1}, { 0, 0,-1}
    };

    auto trazarCara = [&]() {
        for (int p = 0; p < nPiezas; ++p) {
            const CajaForma& c = *piezas[p];
            const float X0 = bx + c.x0 - O, Y0 = by + c.y0 - O, Z0 = bz + c.z0 - O;
            const float X1 = bx + c.x1 + O, Y1 = by + c.y1 + O, Z1 = bz + c.z1 + O;

            // Centro de la pieza, para saber hacia donde cae cada cara.
            const float cxm = (X0 + X1) * 0.5f;
            const float cym = (Y0 + Y1) * 0.5f;
            const float czm = (Z0 + Z1) * 0.5f;

            for (int f = 0; f < 6; ++f) {
                const float nx = (float)NORMALES[f][0];
                const float ny = (float)NORMALES[f][1];
                const float nz = (float)NORMALES[f][2];

                // Punto medio de ESTA cara
                const float fx = cxm + nx * (X1 - X0) * 0.5f;
                const float fy = cym + ny * (Y1 - Y0) * 0.5f;
                const float fz = czm + nz * (Z1 - Z0) * 0.5f;

                // ¿Mira hacia la camara?
                const float dx = cameraPos.x - fx;
                const float dy = cameraPos.y - fy;
                const float dz = cameraPos.z - fz;
                // Las de espaldas tambien se trazan (la caja entera): las
                // tapa la profundidad si el bloque es macizo.
                (void)(nx * dx + ny * dy + nz * dz);

                glBegin(GL_LINE_LOOP);
                if (f == 0) {              // arriba
                    glVertex3f(X0,Y1,Z0); glVertex3f(X1,Y1,Z0);
                    glVertex3f(X1,Y1,Z1); glVertex3f(X0,Y1,Z1);
                } else if (f == 1) {       // abajo
                    glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y0,Z1);
                    glVertex3f(X1,Y0,Z1); glVertex3f(X1,Y0,Z0);
                } else if (f == 2) {       // este
                    glVertex3f(X1,Y0,Z0); glVertex3f(X1,Y0,Z1);
                    glVertex3f(X1,Y1,Z1); glVertex3f(X1,Y1,Z0);
                } else if (f == 3) {       // oeste
                    glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y1,Z0);
                    glVertex3f(X0,Y1,Z1); glVertex3f(X0,Y0,Z1);
                } else if (f == 4) {       // sur
                    glVertex3f(X0,Y0,Z1); glVertex3f(X1,Y0,Z1);
                    glVertex3f(X1,Y1,Z1); glVertex3f(X0,Y1,Z1);
                } else {                   // norte
                    glVertex3f(X0,Y0,Z0); glVertex3f(X0,Y1,Z0);
                    glVertex3f(X1,Y1,Z0); glVertex3f(X1,Y0,Z0);
                }
                glEnd();
            }
        }
    };

    // El halo (dos pasadas anchas y tenues) y la linea fina.
    // MINADO > OPACIDAD y GROSOR DEL CONTORNO (NORMAL = las medidas de siempre).
    static const float PASADAS[3][2] = { { 5.0f, 0.045f }, { 2.8f, 0.09f }, { 1.0f, 0.30f } };
    const float opacidad = opF(Opciones::CONTORNO_OPACIDAD);
    const float grueso = Opciones::grosorLinea(g_opciones[Opciones::CONTORNO_GROSOR]) / 1.5f;
    for (const auto& pasada : PASADAS) {
        glColor4f(0.13f, 0.13f, 0.14f, (std::min)(1.0f, pasada[1] * opacidad));
        glLineWidth((std::max)(1.0f, pasada[0] * grueso));
        trazarCara();
    }

    glLineWidth(1.0f);
    glDisable(GL_LINE_SMOOTH);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
}

// ============================================================================
// ANIMACION DE ROTURA
// ============================================================================
// Las grietas se pintan sobre el bloque que se esta picando. Sigue las mismas
// dos reglas que el selector, y por los mismos motivos:
//
//   1. SE PEGA A LA FORMA REAL. La caja sale de formaDeBloque(), igual que el
//      contorno del selector. Antes estaba clavada a un cubo de 1x1x1, asi
//      que al picar una capa de 3 px las grietas salian FLOTANDO en el aire
//      por encima de ella, y en una penca o un maguey quedaban por fuera de
//      la planta. Ahora la animacion y el selector marcan exactamente lo
//      mismo.
//
//   2. SOLO LAS CARAS QUE SE VEN. Igual que el selector: las que dan la
//      espalda a la camara no se dibujan.
void renderBlockCrack(Vec3i blockPos, float progress) {
    if (progress <= 0.0f || !g_textureManager || !g_gameState) return;
    if (!opSi(Opciones::GRIETAS)) return;   // MINADO > GRIETAS AL PICAR

    // Obtener textura de destrucción según el progreso
    GLuint crackTexture = g_textureManager->getDestroyStageTexture(progress);
    if (crackTexture == 0) return;

    // Obtener posición de la cámara (jugador)
    Vec3 cameraPos = ojoDelJugador(g_gameState->player);

    // La forma REAL del bloque, la misma que usan el raycast, la colision y
    // el selector. Se cachea igual: solo se recalcula al cambiar de bloque.
    const BlockType bpic = g_gameState->world.getBlock(
        blockPos.x, blockPos.y, blockPos.z);

    static FormaBloque formaGrieta;
    static BlockType tipoGrieta = BLOCK_AIR;
    static Vec3i posGrieta(-99999, -99999, -99999);

    if (bpic != tipoGrieta || blockPos.x != posGrieta.x ||
        blockPos.y != posGrieta.y || blockPos.z != posGrieta.z) {
        formaGrieta = formaDeSeleccion(bpic,
            [&](int dx, int dy, int dz) {
                return g_gameState->world.getBlock(blockPos.x + dx,
                                                   blockPos.y + dy,
                                                   blockPos.z + dz);
            },
            blockPos.x, blockPos.y, blockPos.z);
        tipoGrieta = bpic;
        posGrieta = blockPos;
    }
    if (formaGrieta.n <= 0) return;

    glPushAttrib(GL_ALL_ATTRIB_BITS);

    // Configurar OpenGL para renderizar overlay de destrucción
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    if (g_textureManager) g_textureManager->bindForUI(crackTexture);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-3.0f, -3.0f);
    glDepthMask(GL_FALSE);
    glDisable(GL_ALPHA_TEST);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    const float bx = (float)blockPos.x;
    const float by = (float)blockPos.y;
    const float bz = (float)blockPos.z;
    const float e = 0.003f;

    static const int NORM_G[6][3] = {
        { 0, 1, 0}, { 0,-1, 0}, { 1, 0, 0},
        {-1, 0, 0}, { 0, 0, 1}, { 0, 0,-1}
    };

    glBegin(GL_QUADS);

    for (int p = 0; p < formaGrieta.n; ++p) {
        const CajaForma& c = formaGrieta.piezas[p];
        const float X0 = bx + c.x0 - e, Y0 = by + c.y0 - e, Z0 = bz + c.z0 - e;
        const float X1 = bx + c.x1 + e, Y1 = by + c.y1 + e, Z1 = bz + c.z1 + e;

        const float cxm = (X0 + X1) * 0.5f;
        const float cym = (Y0 + Y1) * 0.5f;
        const float czm = (Z0 + Z1) * 0.5f;

        for (int f = 0; f < 6; ++f) {
            const float nx = (float)NORM_G[f][0];
            const float ny = (float)NORM_G[f][1];
            const float nz = (float)NORM_G[f][2];

            // Punto medio de la cara y prueba de visibilidad
            const float fx = cxm + nx * (X1 - X0) * 0.5f;
            const float fy = cym + ny * (Y1 - Y0) * 0.5f;
            const float fz = czm + nz * (Z1 - Z0) * 0.5f;
            const float dx = cameraPos.x - fx;
            const float dy = cameraPos.y - fy;
            const float dz = cameraPos.z - fz;
            if (nx * dx + ny * dy + nz * dz <= 0.0f) continue;  // de espaldas

            if (f == 0) {              // arriba
                glTexCoord2f(0,0); glVertex3f(X0, Y1, Z0);
                glTexCoord2f(1,0); glVertex3f(X1, Y1, Z0);
                glTexCoord2f(1,1); glVertex3f(X1, Y1, Z1);
                glTexCoord2f(0,1); glVertex3f(X0, Y1, Z1);
            } else if (f == 1) {       // abajo
                glTexCoord2f(0,0); glVertex3f(X0, Y0, Z1);
                glTexCoord2f(1,0); glVertex3f(X1, Y0, Z1);
                glTexCoord2f(1,1); glVertex3f(X1, Y0, Z0);
                glTexCoord2f(0,1); glVertex3f(X0, Y0, Z0);
            } else if (f == 2) {       // este
                glTexCoord2f(0,0); glVertex3f(X1, Y0, Z0);
                glTexCoord2f(1,0); glVertex3f(X1, Y0, Z1);
                glTexCoord2f(1,1); glVertex3f(X1, Y1, Z1);
                glTexCoord2f(0,1); glVertex3f(X1, Y1, Z0);
            } else if (f == 3) {       // oeste
                glTexCoord2f(0,0); glVertex3f(X0, Y0, Z1);
                glTexCoord2f(1,0); glVertex3f(X0, Y0, Z0);
                glTexCoord2f(1,1); glVertex3f(X0, Y1, Z0);
                glTexCoord2f(0,1); glVertex3f(X0, Y1, Z1);
            } else if (f == 4) {       // sur (+Z)
                glTexCoord2f(0,0); glVertex3f(X0, Y0, Z1);
                glTexCoord2f(1,0); glVertex3f(X1, Y0, Z1);
                glTexCoord2f(1,1); glVertex3f(X1, Y1, Z1);
                glTexCoord2f(0,1); glVertex3f(X0, Y1, Z1);
            } else {                   // norte (-Z)
                glTexCoord2f(0,0); glVertex3f(X1, Y0, Z0);
                glTexCoord2f(1,0); glVertex3f(X0, Y0, Z0);
                glTexCoord2f(1,1); glVertex3f(X0, Y1, Z0);
                glTexCoord2f(0,1); glVertex3f(X1, Y1, Z0);
            }
        }
    }

    glEnd();

    glPopAttrib();
}

// ⭐ SISTEMA DE ITEMS: Determinar si un item es colocable en el mundo
bool isPlaceableItem(BlockType type) {
    // De la quimica solo se colocan los bloques.
    if (Quimica::enRango(type)) return Quimica::esBloque(type);
    // ⭐ LAS HOJAS YA NO SE COLOCAN (FollajeArbol.h): la copa es del arbol.
    if (Follaje::esNodoFollaje(type)) return false;
    // Items puros (no colocables) - solo para inventario y crafteo
    switch (type) {
        case BLOCK_DIRT_POWDER:  // Polvo de tierra - item puro
        case BLOCK_STICK:        // Palo - item puro
        case BLOCK_HOE:          // Hoz - herramienta, no colocable
        case BLOCK_COAL_ITEM:    // Carbón - item puro
        case BLOCK_RAW_ZINC:     // Zinc crudo - item puro
        case BLOCK_RAW_COPPER:   // Cobre crudo - item puro
        case BLOCK_HILO_IXTLE:   // Hilo de ixtle - item puro (fibra)
        case BLOCK_HACHA_PIEDRA: // Hacha de piedra - herramienta
        case BLOCK_MARTILLO_PIEDRA: // Martillo - herramienta de taller
        case BLOCK_PICO_PIEDRA:     // Pico - herramienta
        case BLOCK_PEDERNAL_AFILADO: // Pedernal afilado - item puro
        case BLOCK_OBSIDIANA_AFILADA: // Obsidiana afilada - item puro
        case BLOCK_HACHA_PEDERNAL:  // Hacha de pedernal - herramienta
        case BLOCK_PICO_PEDERNAL:   // Pico de pedernal - herramienta
        case BLOCK_PALA_PIEDRA:     // Palas, lanzas y daga - herramientas
        case BLOCK_PALA_PEDERNAL:
        case BLOCK_LANZA_PIEDRA:
        case BLOCK_LANZA_PEDERNAL:
        case BLOCK_DAGA_OBSIDIANA:
        case BLOCK_PINA_PINO:       // La pina - item puro
        case BLOCK_HOJA_ARBOL:      // La hoja de arbol - item puro (no se coloca: no se multiplica)
        case BLOCK_PEDAZO_ARCILLA:  // Se deja en el suelo (seTiraAlColocar), no se coloca como bloque
        case BLOCK_HACHA_COBRE:     // Herramientas de cobre
        case BLOCK_PICO_COBRE:
        case BLOCK_PICO_HIERRO:
        case BLOCK_SMITHSONITA:     // Los minerales nuevos - items puros
        case BLOCK_MINERAL_HIERRO: case BLOCK_MINERAL_ESCANDIO: case BLOCK_MINERAL_TITANIO:
        case BLOCK_MINERAL_VANADIO: case BLOCK_MINERAL_CROMO: case BLOCK_MINERAL_MANGANESO:
        case BLOCK_MINERAL_COBALTO: case BLOCK_MINERAL_NIQUEL:
        case BLOCK_MARTILLO_COBRE:
        case BLOCK_ACERO_HEMATITA_MAGNETITA:   // Los aceros - items puros
        case BLOCK_ACERO_LIMONITA_HEMATITA:
        case BLOCK_ACERO_LIMONITA_MAGNETITA:
        case BLOCK_ACERO_MAGNETITA_PIRITA:
        case BLOCK_ACERO_PIRITA_LIMONITA:
        case BLOCK_PIRITA:          // Lo que dan los cristales - items puros
        case BLOCK_PEDAZO_MAGNETITA:
        case BLOCK_LINGOTE_COBRE:   // Lo que sale del horno - items puros
        case BLOCK_LINGOTE_ZINC:
        case BLOCK_LINGOTE_LATON:
        case BLOCK_LINGOTE_HIERRO:
        case BLOCK_LINGOTE_ACERO:
        case BLOCK_CAL:
        case BLOCK_CENIZA:
        case BLOCK_MORTERO:
        case BLOCK_LADRILLO_BARRO:
        case BLOCK_MARTILLO_PEDERNAL: // Martillo de pedernal - herramienta
        case BLOCK_ESPINAS_NOPAL:   // Espinas - item puro
        case BLOCK_AGUAMIEL:        // Aguamiel - liquido, se recoge con tazon
        // Los tazones se USAN sobre el maguey, no se colocan en el mundo.
        case BLOCK_TAZON_PINO:
        case BLOCK_TAZON_ENCINO:
        case BLOCK_TAZON_OYAMEL:
        // Y los mismos llenos de agua: tampoco se colocan.
        case BLOCK_TAZON_PINO_AGUA:
        case BLOCK_TAZON_ENCINO_AGUA:
        case BLOCK_TAZON_OYAMEL_AGUA:
        // Y los de aguamiel: el jugo se bebe o se craftea, no se coloca.
        case BLOCK_TAZON_PINO_AGUAMIEL:
        case BLOCK_TAZON_ENCINO_AGUAMIEL:
        case BLOCK_TAZON_OYAMEL_AGUAMIEL:
        // Y los de las otras cinco maderas, igual.
        case BLOCK_TAZON_OCOTE: case BLOCK_TAZON_OCOTE_AGUA: case BLOCK_TAZON_OCOTE_AGUAMIEL:
        case BLOCK_TAZON_PATULA: case BLOCK_TAZON_PATULA_AGUA: case BLOCK_TAZON_PATULA_AGUAMIEL:
        case BLOCK_TAZON_PINONERO: case BLOCK_TAZON_PINONERO_AGUA: case BLOCK_TAZON_PINONERO_AGUAMIEL:
        case BLOCK_TAZON_ALTURAS: case BLOCK_TAZON_ALTURAS_AGUA: case BLOCK_TAZON_ALTURAS_AGUAMIEL:
        case BLOCK_TAZON_PSEUDOSTROBUS: case BLOCK_TAZON_PSEUDOSTROBUS_AGUA: case BLOCK_TAZON_PSEUDOSTROBUS_AGUAMIEL:
        // El BARRO es material en bruto: se lleva en la mano y se craftea,
        // pero todavia no es un bloque que se ponga en el suelo.
        case BLOCK_PEDAZO_BARRO:
        // ⭐ EL IXTLE VIEJO NO SE COLOCA.
        //
        // Estos bloques son de la lechuguilla que existia ANTES de que el
        // maguey fuese un modelo 3D. Ya no hay mesher que los dibuje: la
        // limpieza de buildChunkMesh los borra en cuanto se malla su chunk.
        //
        // Pero seguian siendo COLOCABLES (isPlaceableItem devolvia true por
        // defecto), asi que si a alguien le quedaba uno en el inventario
        // podia plantarlo junto a un maguey: un CUBO con textura de hoja
        // pegado al modelo, que es justo lo que se estaba persiguiendo.
        //
        // Se cierran aqui. Como ingrediente de crafteo siguen valiendo (la
        // receta del hilo de ixtle los acepta): esto solo impide ponerlos en
        // el mundo, no usarlos.
        //
        // La hoja (BLOCK_IXTLE_HOJA) ya no esta en esta lista: es lo que suelta
        // el maguey, y se coloca acostada como el nopal (ver agaveAlColocar).
        case BLOCK_IXTLE_PEQUENA:
        case BLOCK_IXTLE_GRANDE:
        case BLOCK_IXTLE_ENORME:
        case BLOCK_IXTLE_PUNTA:
        case BLOCK_IXTLE_TALLO:
        case BLOCK_IXTLE_TALLO_ARENA:
        case BLOCK_IXTLE_CON_HIERBA:
        case BLOCK_IXTLE_CON_FLOR:
        case BLOCK_IXTLE_DOBLE:

        // ⭐ EL HUEVO DE SPAWN NO SE COLOCA: SUELTA UN ANIMAL.
        //
        // Si esto faltara, el clic derecho lo pondria en el mundo como un
        // cubo con la textura del huevo pegada en las seis caras, y el
        // pecari no llegaria a aparecer nunca. Su uso real se maneja en
        // placeBlock(), ANTES de llegar a esta comprobacion.
        case BLOCK_HUEVO_PECARI:
        case BLOCK_HUEVO_COLIBRI_GARGANTA_RUBI:
        case BLOCK_HUEVO_COLIBRI_PICO_ANCHO:
        case BLOCK_HUEVO_COLIBRI_BERILO:
        case BLOCK_HUEVO_PECARI_LABIOS:
            return false;

        // El cadaver tampoco: se tira con Q y cae como ragdoll.
        case BLOCK_CADAVER_PECARI:
        case BLOCK_CADAVER_COLIBRI_GARGANTA_RUBI:
        case BLOCK_CADAVER_COLIBRI_PICO_ANCHO:
        case BLOCK_CADAVER_COLIBRI_BERILO:
        case BLOCK_CADAVER_PECARI_LABIOS:
            return false;

        case BLOCK_AIR:          // Aire no es colocable
            return false;

        default:
            return true;  // Todos los demás bloques son colocables
    }
}
