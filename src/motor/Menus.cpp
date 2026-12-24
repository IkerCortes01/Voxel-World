// ============================================================================
// ⭐ MENUS -- AVATAR, CUENTA, MENU PRINCIPAL Y MUNDOS
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

static bool cuentaSesionRecordada();   // mas abajo (DPAPI)

// ============================================================================
// ⭐ LA PANTALLA DE AVATAR
// ============================================================================
// PEDIDO: "en Avatar, la seccion donde se ve el personaje en 3D parado de la
// nada, que puedes girar, y a su lado izquierdo una seccion grande con
// minisecciones: cabeza, cuello, hombros... hasta los pies; pelo y su
// crecimiento, unas, altura, fuerza, edad, genero, y una seccion para
// modificar tus genes y ADN".
//
//   IZQUIERDA   las familias, de la cabeza a los pies, en pestanas; debajo,
//               los deslizadores de la elegida (o los genes). La rueda la
//               desplaza si no cabe.
//   DERECHA     el personaje entero, de pie sobre la nada. Arrastrando se
//               gira; la rueda acerca y aleja; CUERPO y CARA encuadran.
//
// Todo se maneja aqui mismo leyendo el raton (clic, arrastre y rueda), asi
// los deslizadores se pueden arrastrar. Se guarda en avatar.txt al cambiar.
void renderAvatar(GLFWwindow* window, int width, int height, float mx, float my) {
    using namespace Avatar;
    cargarAvatar();

    // --- EL RATON: clic, arrastre y rueda ---
    static bool antes = true;
    static double vistoEn = -10.0;
    const bool abajo = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
    // Recien entrado: el clic que abrio la pantalla no cuenta.
    if (glfwGetTime() - vistoEn > 0.25) antes = abajo;
    vistoEn = glfwGetTime();
    const bool clic = abajo && !antes;
    antes = abajo;
    static int arrastre = -1;              // -1 nada, -2 girar, >= 0 un deslizador
    static float giro = 20.0f, ultimoX = 0.0f;
    static float distancia = 3.3f;
    static int familiaSel = 0;             // NUM_FAMILIAS = los genes
    static float scroll = 0.0f;
    static bool cambiado = false;
    static double cambiadoEn = 0.0;
    // Lo que muestra la vista: 0 de pie, 1 una animacion, 2 la pose libre.
    static int modoVista = 0;
    static std::string animVista;
    static double animDesde = 0.0;
    static ModeloJugador::Pose poseLibre;
    if (!abajo) arrastre = -1;

    auto rect = [](float x, float y, float w, float h, float r, float g, float b, float a) {
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
    };
    auto dentro = [&](float x, float y, float w, float h) { return mx >= x && mx < x + w && my >= y && my < y + h; };
    auto texto = [](const std::string& s, float x, float y, float tam, float r = 1, float g = 1, float b = 1) {
        glColor4f(r, g, b, 1.0f);
        renderText(s.c_str(), x, y, tam);
    };
    auto boton = [&](const char* t, float x, float y, float w, float h) {
        const bool sobre = dentro(x, y, w, h);
        if (sobre) ratonSobreBoton();
        rect(x, y, w, h, sobre ? 0.45f : 0.28f, sobre ? 0.42f : 0.26f, sobre ? 0.36f : 0.22f, 0.92f);
        texto(t, x + (w - (float)strlen(t) * 12.0f * 0.7f) * 0.5f, y + (h - 12.0f) * 0.5f, 12.0f);
        return sobre && clic;
    };

    const float panelX = 14.0f, panelW = (std::min)(600.0f, width * 0.48f);
    const float vistaX = panelX + panelW + 14.0f, vistaY = 14.0f;
    const float vistaW = (float)width - vistaX - 14.0f, vistaH = (float)height - 28.0f;

    // ===================== LA VISTA 3D =====================
    rect(vistaX, vistaY, vistaW, vistaH, 0.10f, 0.11f, 0.13f, 0.96f);
    // La rueda: sobre la vista acerca y aleja; sobre el panel, desplaza.
    const double rueda = g_ruedaAvatar;
    g_ruedaAvatar = 0.0;
    if (mx >= vistaX) distancia = (std::max)(0.55f, (std::min)(5.5f, distancia * (float)std::pow(0.88, rueda)));
    else scroll = (std::max)(0.0f, scroll - (float)rueda * 40.0f);
    if (clic && dentro(vistaX, vistaY, vistaW, vistaH - 40.0f)) { arrastre = -2; ultimoX = mx; }
    if (arrastre == -2) { giro += (mx - ultimoX) * 0.5f; ultimoX = mx; }
    {
        const Fenotipo fen = g_avatar.fenotipo();
        ModeloJugador::Pose pose;
        if (modoVista == 2) pose = poseLibre;
        else for (ModeloJugador::Brazo& b : pose.brazo) { b.abd = 0.20f; b.codo = 0.20f; }
        pose.respira = std::sin((float)glfwGetTime() * 1.7f) * 0.7f;
        // Los huesos y la flexibilidad del avatar, y la animacion elegida
        // (sin bucle se repite con una pausa para verla entera).
        ModeloJugador::aplicarProporciones(g_avatar, pose);
        const bool importado = modeloImportado().cargada;
        if (importado) { proporcionesConModelo(pose.prop); avatarAlModelo(pose.prop); }
        const Movimiento::Animacion* anim = modoVista == 1 ? animacionLlamada(animVista) : nullptr;
        if (anim) {
            float t = (float)(glfwGetTime() - animDesde);
            if (!anim->bucle) t = std::fmod(t, anim->duracion + 0.8f);
            Movimiento::aplicar(*anim, t, pose);
        }
        ModeloJugador::limitar(pose);
        const ModeloJugador::Esqueleto esq = ModeloJugador::resolver(pose, true);
        static ModeloJugador::Piel piel = ModeloJugador::generarPiel(12345u);
        ModeloJugador::aplicarAvatar(g_avatar, piel);
        ModeloJugador::Calidad q;
        q.detalle = 2;
        q.venas = true;
        ModeloJugador::Fisiologia fis;
        static ModeloJugador::Malla cuerpo, cabeza;
        const bool enGPU = importado && prepararCuerpoGPU();
        if (importado) {
            if (enGPU) cuerpo.limpiar();
            else modeloImportado().deformar(esq, cuerpo, true);
            cabeza.limpiar();
        } else {
            ModeloJugador::generar(esq, pose, piel, fis, q, cuerpo);
            ModeloJugador::generarCabeza(esq, g_avatar, q, cabeza);
        }

        int fbw = width, fbh = height;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        const float kx = (float)fbw / (float)width, ky = (float)fbh / (float)height;
        const GLint vx = (GLint)(vistaX * kx), vy = (GLint)(((float)height - vistaY - vistaH) * ky);
        const GLsizei vw = (GLsizei)(vistaW * kx), vh = (GLsizei)(vistaH * ky);
        glViewport(vx, vy, vw, vh);
        glEnable(GL_SCISSOR_TEST);
        glScissor(vx, vy, vw, vh);
        glClear(GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        const float cerca = 0.05f, aspecto = vistaW / vistaH;
        const float th = cerca * 0.42f;
        glFrustum(-th * aspecto, th * aspecto, -th, th, cerca, 30.0f);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        // Mas cerca, se mira a la cara; lejos, al cuerpo entero.
        const float escala = fen.alturaCm / 180.0f;
        const float acerca = (std::max)(0.0f, (std::min)(1.0f, (3.3f - distancia) / 2.6f));
        const float mirarY = (0.92f + 0.70f * acerca) * escala;
        glTranslatef(0.0f, 0.0f, -distancia);
        glRotatef(8.0f, 1, 0, 0);
        glTranslatef(0.0f, -mirarY, 0.0f);
        glRotatef(giro, 0, 1, 0);
        glScalef(escala, escala, escala);
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_CULL_FACE);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glDisable(GL_FOG);
        glDisable(GL_LIGHTING);
        glDisable(GL_ALPHA_TEST);
        // El suelo de la nada: una sombra suave bajo los pies.
        glBegin(GL_TRIANGLE_FAN);
        glColor3f(0.05f, 0.05f, 0.06f);
        glVertex3f(0.0f, 0.001f, 0.0f);
        glColor3f(0.10f, 0.11f, 0.13f);
        for (int k = 0; k <= 32; ++k) {
            const float a = k * 6.2831853f / 32.0f;
            glVertex3f(std::cos(a) * 0.55f, 0.0f, std::sin(a) * 0.40f);
        }
        glEnd();
        // La luz: de arriba, delante y a la izquierda de la camara, fija
        // aunque el personaje gire.
        const float gr = -giro * 3.14159265f / 180.0f;
        const float Lx0 = -0.45f, Ly = 0.80f, Lz0 = 0.55f;
        const float Lx = Lx0 * std::cos(gr) + Lz0 * std::sin(gr), Lz = -Lx0 * std::sin(gr) + Lz0 * std::cos(gr);
        static std::vector<float> pos, col;
        auto dibujar = [&](const ModeloJugador::Malla& m) {
            pos.resize(m.v.size() * 3);
            col.resize(m.v.size() * 3);
            for (size_t i = 0; i < m.v.size(); ++i) {
                const ModeloJugador::VerticeJ& v = m.v[i];
                pos[i * 3] = v.p.x; pos[i * 3 + 1] = v.p.y; pos[i * 3 + 2] = v.p.z;
                float d = v.n.x * Lx + v.n.y * Ly + v.n.z * Lz;
                d = d < 0.0f ? 0.0f : d;
                const float d2 = d * d, brillo = d2 * d2 * d2 * 0.10f;
                const float k = 0.42f + 0.62f * d + brillo;
                col[i * 3] = (std::min)(1.0f, v.r * k);
                col[i * 3 + 1] = (std::min)(1.0f, v.g * k);
                col[i * 3 + 2] = (std::min)(1.0f, v.b * k);
            }
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_COLOR_ARRAY);
            glVertexPointer(3, GL_FLOAT, 0, pos.data());
            glColorPointer(3, GL_FLOAT, 0, col.data());
            glDrawElements(GL_TRIANGLES, (GLsizei)m.i.size(), GL_UNSIGNED_INT, m.i.data());
            glDisableClientState(GL_COLOR_ARRAY);
            glDisableClientState(GL_VERTEX_ARRAY);
        };
        if (enGPU) {
            CuerpoGL::Luz luz;
            const float ll = std::sqrt(Lx * Lx + Ly * Ly + Lz * Lz);
            luz.dir[0] = Lx / ll; luz.dir[1] = Ly / ll; luz.dir[2] = Lz / ll;
            luz.pies = luz.pecho = 1.0f;
            luz.niebla = false;
            CuerpoGL::dibujar(modeloImportado(), esq, true, luz);
            if (g_textureManager) g_textureManager->invalidateBindCache();
        } else {
            dibujar(cuerpo);
            dibujar(cabeza);
        }        glPopAttrib();
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, fbw, fbh);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // Encuadres y ayuda.
        if (boton("CUERPO", vistaX + 10.0f, vistaY + 10.0f, 110.0f, 30.0f)) distancia = 3.3f;
        if (boton("CARA", vistaX + 126.0f, vistaY + 10.0f, 90.0f, 30.0f)) distancia = 0.75f;
        char lin[96];
        std::snprintf(lin, sizeof(lin), "%.2f M   %s", fen.alturaCm / 100.0f, fen.varon ? "XY" : "XX");
        texto(lin, vistaX + 10.0f, vistaY + vistaH - 52.0f, 12.0f, 0.85f, 0.85f, 0.85f);
        if (anim) texto(anim->nombre, vistaX + 230.0f, vistaY + 18.0f, 12.0f, 1.0f, 0.85f, 0.55f);
        else if (modoVista == 2) texto("POSE LIBRE", vistaX + 230.0f, vistaY + 18.0f, 12.0f, 1.0f, 0.85f, 0.55f);
        texto("ARRASTRA PARA GIRAR - RUEDA PARA ACERCAR", vistaX + 10.0f, vistaY + vistaH - 28.0f, 10.0f, 0.6f, 0.6f, 0.6f);
    }

    // ===================== EL PANEL =====================
    rect(panelX, vistaY, panelW, vistaH, 0.13f, 0.12f, 0.11f, 0.94f);
    texto("AVATAR", panelX + 14.0f, vistaY + 12.0f, 24.0f, 1.0f, 0.85f, 0.55f);

    // Las pestanas: las familias, de la cabeza a los pies, los genes y el
    // movimiento.
    const int columnas = 3;
    const float tabW = (panelW - 28.0f - (columnas - 1) * 4.0f) / columnas, tabH = 24.0f;
    const float tabsY = vistaY + 48.0f;
    for (int k = 0; k <= NUM_FAMILIAS + 1; ++k) {
        const float x = panelX + 14.0f + (k % columnas) * (tabW + 4.0f);
        const float y = tabsY + (k / columnas) * (tabH + 4.0f);
        const char* nombre = k < NUM_FAMILIAS ? familia(k).nombre : (k == NUM_FAMILIAS ? "GENES Y ADN" : "MOVIMIENTO");
        const bool sel = k == familiaSel, sobre = dentro(x, y, tabW, tabH);
        if (k >= NUM_FAMILIAS) rect(x, y, tabW, tabH, sel ? 0.20f : 0.12f, sel ? 0.45f : 0.30f, sel ? 0.32f : 0.22f, 0.95f);
        else rect(x, y, tabW, tabH, sel ? 0.55f : (sobre ? 0.32f : 0.22f), sel ? 0.40f : (sobre ? 0.30f : 0.20f),
                  sel ? 0.20f : (sobre ? 0.26f : 0.17f), 0.95f);
        const float tam = (std::min)(10.0f, (tabW - 8.0f) / ((float)strlen(nombre) * 0.7f));
        texto(nombre, x + 5.0f, y + (tabH - tam) * 0.5f, tam);
        if (sobre && clic) { familiaSel = k; scroll = 0.0f; }
    }
    const int filasTabs = (NUM_FAMILIAS + 2 + columnas - 1) / columnas;
    const float contY = tabsY + filasTabs * (tabH + 4.0f) + 8.0f;
    const float contH = vistaY + vistaH - 56.0f - contY;
    glEnable(GL_SCISSOR_TEST);
    {
        int fbw = width, fbh = height;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        const float kx = (float)fbw / (float)width, ky = (float)fbh / (float)height;
        glScissor((GLint)(panelX * kx), (GLint)(((float)height - contY - contH) * ky),
                  (GLsizei)(panelW * kx), (GLsizei)(contH * ky));
    }
    float y = contY - scroll;
    const float x0 = panelX + 14.0f, anchoUtil = panelW - 28.0f;
    const bool dentroCont = my >= contY && my < contY + contH;
    float altoContenido = 0.0f;

    if (familiaSel < NUM_FAMILIAS) {
        // --- LOS DESLIZADORES ---
        const Familia& fa = familia(familiaSel);
        for (int p = fa.desde; p < fa.hasta; ++p) {
            const InfoParam& in = info(p);
            const float barX = x0 + anchoUtil * 0.47f, barW = anchoUtil * 0.36f, barY = y + 9.0f;
            texto(in.nombre, x0, y + 8.0f, 10.0f, 0.9f, 0.9f, 0.88f);
            rect(barX, barY, barW, 6.0f, 0.30f, 0.29f, 0.27f, 1.0f);
            const float u = (g_avatar[p] - in.minimo) / (in.maximo - in.minimo);
            rect(barX, barY, barW * u, 6.0f, 0.85f, 0.62f, 0.30f, 1.0f);
            rect(barX + barW * u - 5.0f, barY - 5.0f, 10.0f, 16.0f, 0.95f, 0.92f, 0.85f, 1.0f);
            if (clic && dentroCont && dentro(barX - 8.0f, y, barW + 16.0f, 26.0f)) arrastre = p;
            if (arrastre == p) {
                const float nu = (std::max)(0.0f, (std::min)(1.0f, (mx - barX) / barW));
                g_avatar.poner(p, in.minimo + (in.maximo - in.minimo) * nu);
                cambiado = true;
                cambiadoEn = glfwGetTime();
            }
            char val[48];
            if (in.unidad[0]) std::snprintf(val, sizeof(val), "%.1f %s", g_avatar[p], in.unidad);
            else if (in.minimo >= 0.5f) std::snprintf(val, sizeof(val), "%d%%", (int)std::lround(g_avatar[p] * 100.0f));
            else std::snprintf(val, sizeof(val), "%d", (int)std::lround(g_avatar[p] * 100.0f));
            texto(val, barX + barW + 12.0f, y + 8.0f, 10.0f, 0.75f, 0.85f, 0.95f);
            y += 30.0f;
            altoContenido += 30.0f;
        }
        // Lo que sale de los genes, para que se vea que manda en el color.
        if (familiaSel == 5 || familiaSel == 15) {
            const Fenotipo f = g_avatar.fenotipo();
            char l[96];
            std::snprintf(l, sizeof(l), "CANAS %d%%   CALVICIE %d%%   RIZO %d%%", (int)(f.canas * 100),
                          (int)(f.calvicie * 100), (int)(f.rizo * 100));
            texto(l, x0, y + 8.0f, 9.0f, 0.65f, 0.80f, 0.65f);
            y += 24.0f;
            altoContenido += 24.0f;
        }
        texto("EL COLOR DE PIEL, OJOS Y PELO LO DECIDEN LOS GENES", x0, y + 10.0f, 8.0f, 0.55f, 0.55f, 0.55f);
        altoContenido += 30.0f;
    } else if (familiaSel == NUM_FAMILIAS) {
        // --- LOS GENES ---
        const Fenotipo f = g_avatar.fenotipo();
        char l[128];
        std::snprintf(l, sizeof(l), "SEXO %s   GRUPO %s   LACTOSA %s", f.varon ? "XY VARON" : "XX MUJER", f.grupo,
                      f.toleraLactosa ? "SI" : "NO");
        texto(l, x0, y + 4.0f, 10.0f, 0.65f, 0.90f, 0.70f);
        std::snprintf(l, sizeof(l), "ALTURA %.0f CM   MUSCULO %d%%   POTENCIA %d%%", f.alturaCm, (int)(f.musculo * 100),
                      (int)(f.potencia * 100));
        texto(l, x0, y + 22.0f, 10.0f, 0.65f, 0.90f, 0.70f);
        if (f.albino) texto("ALBINISMO OCA1", x0, y + 40.0f, 10.0f, 1.0f, 0.75f, 0.6f);
        texto("CLIC EN UN ALELO PARA CAMBIARLO: PADRE / MADRE", x0, y + 58.0f, 8.0f, 0.6f, 0.6f, 0.6f);
        y += 78.0f;
        altoContenido += 78.0f;
        for (int g = 0; g < NUM_GENES; ++g) {
            const InfoGen& in = infoGen(g);
            rect(x0 - 4.0f, y, anchoUtil + 8.0f, 58.0f, g % 2 ? 0.16f : 0.19f, g % 2 ? 0.15f : 0.18f, 0.16f, 0.9f);
            std::snprintf(l, sizeof(l), "%s  %s", in.nombre, in.cromosoma);
            texto(l, x0, y + 5.0f, 11.0f, 1.0f, 0.88f, 0.6f);
            texto(in.variante, x0, y + 22.0f, 8.0f, 0.75f, 0.75f, 0.75f);
            texto(in.cambio, x0, y + 34.0f, 8.0f, 0.55f, 0.75f, 0.95f);
            texto(in.efecto, x0, y + 46.0f, 7.0f, 0.70f, 0.85f, 0.70f);
            // Los dos alelos: el del padre y el de la madre.
            for (int lado = 0; lado < 2; ++lado) {
                const float bw = 78.0f, bx = x0 + anchoUtil - (2 - lado) * (bw + 6.0f), by = y + 4.0f;
                const bool sinX = in.herencia == LIGADO_X && esXY(g_avatar.genes) && lado == 1;
                const char* nombre = sinX ? "(Y)" : in.alelo[g_avatar.genes.a[g][lado] % in.nAlelos];
                const bool fijo = sinX || (g == G_SRY && lado == 0);
                const bool sobre = dentro(bx, by, bw, 22.0f) && dentroCont;
                rect(bx, by, bw, 22.0f, fijo ? 0.20f : (sobre ? 0.30f : 0.22f), fijo ? 0.20f : (sobre ? 0.42f : 0.32f),
                     fijo ? 0.22f : (sobre ? 0.55f : 0.45f), 1.0f);
                const float tam = (std::min)(10.0f, (bw - 8.0f) / ((float)strlen(nombre) * 0.7f));
                texto(nombre, bx + 4.0f, by + (22.0f - tam) * 0.5f, tam);
                if (sobre && clic && !fijo) {
                    g_avatar.ciclarAlelo(g, lado);
                    cambiado = true;
                    cambiadoEn = glfwGetTime();
                }
            }
            y += 62.0f;
            altoContenido += 62.0f;
        }
    } else {
        // --- EL MOVIMIENTO ---
        // Arriba las animaciones (clic: se ve y queda para la tecla G);
        // debajo cada articulacion con su rango sano, para armar una pose.
        auto& anims = animacionesTodas();
        texto("TECLA G EN EL JUEGO: " + g_avatar.gesto, x0, y + 4.0f, 10.0f, 0.65f, 0.90f, 0.70f);
        texto("TUS ANIMACIONES VAN EN LA CARPETA ANIMACIONES (TXT)", x0, y + 22.0f, 8.0f, 0.6f, 0.6f, 0.6f);
        y += 40.0f;
        altoContenido += 40.0f;
        const float bw = (anchoUtil - 6.0f) * 0.5f, bh = 26.0f;
        for (size_t i = 0; i < anims.size(); ++i) {
            const float bx = x0 + (float)(i % 2) * (bw + 6.0f), by = y + (float)(i / 2) * (bh + 4.0f);
            const bool viendo = modoVista == 1 && animVista == anims[i].nombre;
            const bool sobre = dentro(bx, by, bw, bh) && dentroCont;
            const bool elegida = g_avatar.gesto == anims[i].nombre;
            rect(bx, by, bw, bh, viendo ? 0.55f : (sobre ? 0.32f : 0.22f), viendo ? 0.40f : (sobre ? 0.30f : 0.20f),
                 viendo ? 0.20f : (sobre ? 0.26f : 0.17f), 0.95f);
            if (elegida) rect(bx, by, 5.0f, bh, 0.45f, 0.85f, 0.55f, 1.0f);
            const std::string n = anims[i].nombre + (anims[i].origen.empty() ? "" : " *");
            const float tam = (std::min)(10.0f, (bw - 14.0f) / ((float)n.size() * 0.7f));
            texto(n, bx + 10.0f, by + (bh - tam) * 0.5f, tam);
            if (sobre && clic) {
                modoVista = 1;
                animVista = anims[i].nombre;
                animDesde = glfwGetTime();
                g_avatar.gesto = anims[i].nombre;
                cambiado = true;
                cambiadoEn = glfwGetTime();
            }
        }
        const float filas = (float)((anims.size() + 1) / 2);
        y += filas * (bh + 4.0f) + 6.0f;
        altoContenido += filas * (bh + 4.0f) + 6.0f;
        const float b3 = (anchoUtil - 12.0f) / 3.0f;
        if (dentroCont && boton("DE PIE", x0, y, b3, 28.0f)) modoVista = 0;
        if (dentroCont && boton("RECARGAR", x0 + b3 + 6.0f, y, b3, 28.0f)) animacionesTodas(true);
        if (dentroCont && boton("GUARDAR POSE", x0 + 2.0f * (b3 + 6.0f), y, b3, 28.0f)) {
            // La pose libre, como una animacion de una clave sostenida.
            const ModeloJugador::Pose neutra;
            Movimiento::Animacion a;
            int n = 1;
            std::error_code ec;
            std::filesystem::create_directories("animaciones", ec);
            while (std::filesystem::exists("animaciones/pose_" + std::to_string(n) + ".txt", ec)) ++n;
            a.nombre = "POSE " + std::to_string(n);
            a.duracion = 2.6f;
            Movimiento::Clave c0{ 0.8f, {} };
            for (int c = 0; c < (int)Movimiento::canales().size(); ++c) {
                const float v = Movimiento::leer(poseLibre, c);
                if (std::fabs(v - Movimiento::leer(neutra, c)) > 0.5f * (Movimiento::canales()[c].unidad == Movimiento::GRADOS ? 1.0f : 0.01f))
                    c0.valores.push_back({ c, v });
            }
            Movimiento::Clave c1 = c0;
            c1.t = 1.8f;
            a.claves = { c0, c1 };
            std::ofstream out("animaciones/pose_" + std::to_string(n) + ".txt", std::ios::binary);
            out << "# Guardada desde Avatar > MOVIMIENTO. Se puede editar a mano.\n" << Movimiento::textoDe(a);
            out.close();
            animacionesTodas(true);
            modoVista = 1;
            animVista = a.nombre;
            animDesde = glfwGetTime();
        }
        y += 40.0f;
        altoContenido += 40.0f;
        texto("ARTICULACIONES - RANGOS DE UNA PERSONA SANA", x0, y + 4.0f, 10.0f, 1.0f, 0.85f, 0.55f);
        texto("LOS MUSCULOS QUE CRUZAN DOS ARTICULACIONES TAMBIEN LIMITAN", x0, y + 20.0f, 7.0f, 0.6f, 0.6f, 0.6f);
        y += 36.0f;
        altoContenido += 36.0f;
        ModeloJugador::Pose conLimites = poseLibre;
        ModeloJugador::aplicarProporciones(g_avatar, conLimites);
        ModeloJugador::limitar(conLimites);
        for (int c = 0; c < (int)Movimiento::canales().size(); ++c) {
            const Movimiento::Canal& ca = Movimiento::canales()[c];
            const float barX = x0 + anchoUtil * 0.47f, barW = anchoUtil * 0.36f, barY = y + 9.0f;
            texto(ca.etiqueta, x0, y + 8.0f, 9.0f, 0.9f, 0.9f, 0.88f);
            rect(barX, barY, barW, 6.0f, 0.30f, 0.29f, 0.27f, 1.0f);
            const float v = Movimiento::leer(conLimites, c);
            const float u = (std::max)(0.0f, (std::min)(1.0f, (v - ca.minimo) / (ca.maximo - ca.minimo)));
            const float u0 = (std::max)(0.0f, (std::min)(1.0f, -ca.minimo / (ca.maximo - ca.minimo)));
            rect(barX + barW * (std::min)(u, u0), barY, barW * std::fabs(u - u0), 6.0f, 0.40f, 0.70f, 0.85f, 1.0f);
            rect(barX + barW * u - 5.0f, barY - 5.0f, 10.0f, 16.0f, 0.95f, 0.92f, 0.85f, 1.0f);
            if (clic && dentroCont && dentro(barX - 8.0f, y, barW + 16.0f, 22.0f)) arrastre = 1000 + c;
            if (arrastre == 1000 + c) {
                const float nu = (std::max)(0.0f, (std::min)(1.0f, (mx - barX) / barW));
                if (modoVista != 2) modoVista = 2;
                Movimiento::poner(poseLibre, c, ca.minimo + (ca.maximo - ca.minimo) * nu);
                ModeloJugador::aplicarProporciones(g_avatar, poseLibre);
                ModeloJugador::limitar(poseLibre);
            }
            char val[32];
            if (ca.unidad == Movimiento::GRADOS) std::snprintf(val, sizeof(val), "%d GR", (int)std::lround(v));
            else std::snprintf(val, sizeof(val), "%d%%", (int)std::lround(v * 100.0f));
            texto(val, barX + barW + 12.0f, y + 8.0f, 9.0f, 0.75f, 0.85f, 0.95f);
            y += 24.0f;
            altoContenido += 24.0f;
        }
        if (dentroCont && boton("POSE NEUTRA", x0, y + 6.0f, 160.0f, 26.0f)) poseLibre = ModeloJugador::Pose{};
        y += 40.0f;
        altoContenido += 40.0f;
    }
    glDisable(GL_SCISSOR_TEST);
    scroll = (std::min)(scroll, (std::max)(0.0f, altoContenido - contH));

    // --- ABAJO: reiniciar y volver ---
    const float by = vistaY + vistaH - 46.0f;
    if (boton("REINICIAR", panelX + 14.0f, by, 150.0f, 34.0f)) {
        const double dia = g_avatar.ultimoDia;
        g_avatar.reiniciar();
        g_avatar.ultimoDia = dia;
        cambiado = true;
        cambiadoEn = 0.0;
    }
    if (boton("VOLVER", panelX + panelW - 164.0f, by, 150.0f, 34.0f)) {
        guardarAvatar();
        cambiado = false;
        g_gameState->pauseMenuState = PAUSE_MENU_MAIN;
    }
    // Se guarda solo, al poco de dejar de tocar.
    if (cambiado && glfwGetTime() - cambiadoEn > 1.0) {
        guardarAvatar();
        cambiado = false;
    }
}

// ⭐⭐⭐ ESCANEAR CARPETA DE MUNDOS GUARDADOS (MEJORADO con level.dat) ⭐⭐⭐
void scanSavedWorlds(GameState* state) {
    state->savedWorlds.clear();

    std::filesystem::path worldsPath = "saves";
    if (!std::filesystem::exists(worldsPath)) {
        std::filesystem::create_directory(worldsPath);
    }

    for (const auto& entry : std::filesystem::directory_iterator(worldsPath)) {
        if (entry.is_directory()) {
            std::string worldName = entry.path().filename().string();
            std::string worldPath = entry.path().string();

            // ⭐ RESTOS DE UN BORRADO: si al borrar un mundo algun fichero
            // seguia bloqueado, la carpeta se aparta con el sufijo
            // ".borrado". Ahora ya nadie la tiene abierta, asi que se
            // reintenta eliminarla, y en cualquier caso NO se muestra en la
            // lista: para el jugador ese mundo ya no existe.
            if (worldName.size() > 8 &&
                worldName.compare(worldName.size() - 8, 8, ".borrado") == 0) {
                std::error_code limpiezaEc;
                std::filesystem::remove_all(entry.path(), limpiezaEc);
                continue;
            }

            // Crear WorldInfo temporal
            WorldInfo worldInfo;
            worldInfo.name = worldName;
            worldInfo.folderPath = worldPath;

            // ⭐⭐⭐ NUEVO: Cargar level.dat si existe para obtener metadata completa
            bool levelDatLoaded = loadLevelDat(worldPath, worldInfo);

            // ⭐ CARPETA VACIA = MUNDO BORRADO A MEDIAS.
            // Si el borrado no pudo eliminar la carpeta (un fichero seguia
            // bloqueado) pero si vacio su contenido, lo que queda no es un
            // mundo: no tiene level.dat ni regiones. Mostrarlo haria que un
            // mundo ya borrado "reapareciera" en la lista.
            if (!levelDatLoaded) {
                std::error_code vacEc;
                const bool hayRegiones =
                    std::filesystem::exists(entry.path() / "regions", vacEc) ||
                    std::filesystem::exists(entry.path() / "chunks",  vacEc);
                if (!hayRegiones) {
                    std::error_code rmEc;
                    std::filesystem::remove_all(entry.path(), rmEc);
                    continue;
                }
            }

            // Si no se pudo cargar level.dat, usar tiempo de última modificación como fallback
            if (!levelDatLoaded) {
                auto ftime = std::filesystem::last_write_time(entry);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
                auto time = std::chrono::system_clock::to_time_t(sctp);
                worldInfo.lastPlayed = time;
                worldInfo.creationDate = time;
            }

            state->savedWorlds.push_back(worldInfo);
        }
    }

    // Ordenar por último jugado (más reciente primero)
    std::sort(state->savedWorlds.begin(), state->savedWorlds.end(),
        [](const WorldInfo& a, const WorldInfo& b) {
            return a.lastPlayed > b.lastPlayed;
        });
}

// Inicializar botones del menú principal
void initMainMenuButtons(GameState* state, int screenWidth, int screenHeight) {
    float centerX = screenWidth / 2.0f;
    float buttonWidth = (std::min)(400.0f, screenWidth - 40.0f);
    float buttonHeight = 60;
    float spacing = 80;
    float startY = (std::max)(screenHeight * 0.46f, 200.0f);
    // En ventanas bajas se aprietan para que quepan todos.
    const int cuantos = AVATAR_ACTIVO ? 4 : 3;
    const float sitio = screenHeight - 50.0f - startY;
    if (cuantos * spacing > sitio && sitio > 0.0f) {
        spacing = sitio / cuantos;
        buttonHeight = (std::max)(28.0f, spacing * 0.75f);
    }

    state->btnMundosSolitarios = Button(centerX - buttonWidth/2, startY, buttonWidth, buttonHeight, "Mundos Solitarios");
    state->btnOpciones = Button(centerX - buttonWidth/2, startY + spacing, buttonWidth, buttonHeight, "Opciones");
    // Sin avatar (AVATAR_ACTIVO) su boton no esta: SALIR sube a su sitio.
    state->btnAvatar = AVATAR_ACTIVO ? Button(centerX - buttonWidth/2, startY + spacing * 2, buttonWidth, buttonHeight, "Avatar")
                                     : Button(-10000.0f, -10000.0f, 0.0f, 0.0f, "Avatar");
    state->btnSalir = Button(centerX - buttonWidth/2, startY + spacing * (AVATAR_ACTIVO ? 3 : 2), buttonWidth, buttonHeight, "Salir");
}

// Inicializar botones de selección de mundos
void initWorldSelectButtons(GameState* state, int screenWidth, int screenHeight) {
    float centerX = screenWidth / 2.0f;
    // ⭐ TARJETAS. Mas anchas y altas que los botones de antes (600 x 60, donde
    // las tres lineas de datos se pisaban), y si hay tantos mundos que no caben
    // entre el titulo y los botones, se aprietan en vez de salirse por abajo.
    float buttonWidth = (std::min)(760.0f, (float)screenWidth - 80.0f);
    float buttonHeight = 76;
    float startY = 128;
    float spacing = 88;
    {
        const float sitio = ((float)screenHeight - 205.0f) - startY;
        const float n = (float)state->savedWorlds.size();
        if (n > 0.0f && n * spacing > sitio) {
            spacing = (std::max)(34.0f, sitio / n);
            buttonHeight = (std::max)(30.0f, spacing - 8.0f);
        }
    }

    state->worldButtons.clear();

    for (size_t i = 0; i < state->savedWorlds.size(); i++) {
        float y = startY + i * spacing;
        state->worldButtons.push_back(Button(centerX - buttonWidth/2, y, buttonWidth, buttonHeight,
                                             state->savedWorlds[i].name.c_str()));
    }

    // Botones de gestión (centrados en la parte inferior)
    float actionButtonWidth = 200;
    float actionButtonHeight = 50;
    float actionSpacing = 220;
    float actionY = screenHeight - 180;

    state->btnJugarMundo = Button(centerX - actionSpacing * 1.5f, actionY, actionButtonWidth, actionButtonHeight, "Jugar");
    state->btnEditarMundo = Button(centerX - actionSpacing * 0.5f, actionY, actionButtonWidth, actionButtonHeight, "Editar");
    state->btnRespaldoMundo = Button(centerX + actionSpacing * 0.5f, actionY, actionButtonWidth, actionButtonHeight, "Respaldar");
    state->btnBorrarMundo = Button(centerX + actionSpacing * 1.5f, actionY, actionButtonWidth, actionButtonHeight, "Borrar");

    state->btnCrearMundo = Button(centerX - 150, screenHeight - 120, 300, 50, "Crear Nuevo Mundo");
    state->btnVolverMenu = Button(50, screenHeight - 80, 200, 50, "<- Volver");
}

// Renderizar letra bitmap simple
void renderBitmapChar(char c, float x, float y, float size) {
    float w = size * 0.6f;
    float h = size;

    // Convertir a mayúscula para simplificar
    if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';

    glBegin(GL_QUADS);

    // Para cada letra, dibujamos píxeles formando la letra
    // Usamos una cuadrícula 5x7
    bool pixels[7][5] = {false};

    switch(c) {
        case 'A':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'B':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'C':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = true;
            pixels[3][0] = true;
            pixels[4][0] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'D':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'E':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][0] = true;
            pixels[2][0] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = true;
            pixels[5][0] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case 'F':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][0] = true;
            pixels[2][0] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = true;
            pixels[5][0] = true;
            pixels[6][0] = true;
            break;
        case 'G':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = true;
            pixels[3][0] = pixels[3][2] = pixels[3][3] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'H':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'I':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][2] = true;
            pixels[2][2] = true;
            pixels[3][2] = true;
            pixels[4][2] = true;
            pixels[5][2] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case 'J':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][2] = true;
            pixels[2][2] = true;
            pixels[3][2] = true;
            pixels[4][2] = true;
            pixels[5][0] = pixels[5][2] = true;
            pixels[6][1] = pixels[6][2] = true;
            break;
        case 'K':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][3] = true;
            pixels[2][0] = pixels[2][2] = true;
            pixels[3][0] = pixels[3][1] = true;
            pixels[4][0] = pixels[4][2] = true;
            pixels[5][0] = pixels[5][3] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'L':
            pixels[0][0] = true;
            pixels[1][0] = true;
            pixels[2][0] = true;
            pixels[3][0] = true;
            pixels[4][0] = true;
            pixels[5][0] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case 'M':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][1] = pixels[1][3] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][2] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'N':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][1] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][2] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][2] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][3] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][3] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'O':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'P':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = true;
            pixels[5][0] = true;
            pixels[6][0] = true;
            break;
        case 'Q':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][2] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][3] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][4] = true;
            break;
        case 'R':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = pixels[4][2] = true;
            pixels[5][0] = pixels[5][3] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'S':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][0] = true;
            pixels[2][0] = true;
            pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][4] = true;
            pixels[5][4] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'T':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][2] = true;
            pixels[2][2] = true;
            pixels[3][2] = true;
            pixels[4][2] = true;
            pixels[5][2] = true;
            pixels[6][2] = true;
            break;
        case 'U':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case 'V':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][1] = pixels[4][3] = true;
            pixels[5][1] = pixels[5][3] = true;
            pixels[6][2] = true;
            break;
        case 'W':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][2] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][1] = pixels[5][3] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'X':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][1] = pixels[2][3] = true;
            pixels[3][2] = true;
            pixels[4][1] = pixels[4][3] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][0] = pixels[6][4] = true;
            break;
        case 'Y':
            pixels[0][0] = pixels[0][4] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][1] = pixels[2][3] = true;
            pixels[3][2] = true;
            pixels[4][2] = true;
            pixels[5][2] = true;
            pixels[6][2] = true;
            break;
        case 'Z':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][4] = true;
            pixels[2][3] = true;
            pixels[3][2] = true;
            pixels[4][1] = true;
            pixels[5][0] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case '0':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][3] = pixels[2][4] = true;
            pixels[3][0] = pixels[3][2] = pixels[3][4] = true;
            pixels[4][0] = pixels[4][1] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '1':
            pixels[0][1] = pixels[0][2] = true;
            pixels[1][0] = pixels[1][2] = true;
            pixels[2][2] = true;
            pixels[3][2] = true;
            pixels[4][2] = true;
            pixels[5][2] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case '2':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][4] = true;
            pixels[3][3] = true;
            pixels[4][2] = true;
            pixels[5][1] = true;
            pixels[6][0] = pixels[6][1] = pixels[6][2] = pixels[6][3] = pixels[6][4] = true;
            break;
        case '3':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][4] = true;
            pixels[3][2] = pixels[3][3] = true;
            pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '4':
            pixels[0][3] = true;
            pixels[1][2] = pixels[1][3] = true;
            pixels[2][1] = pixels[2][3] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = pixels[3][4] = true;
            pixels[4][3] = true;
            pixels[5][3] = true;
            pixels[6][3] = true;
            break;
        case '5':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][0] = true;
            pixels[2][0] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '6':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = true;
            pixels[3][0] = pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '7':
            pixels[0][0] = pixels[0][1] = pixels[0][2] = pixels[0][3] = pixels[0][4] = true;
            pixels[1][4] = true;
            pixels[2][3] = true;
            pixels[3][3] = true;
            pixels[4][2] = true;
            pixels[5][2] = true;
            pixels[6][2] = true;
            break;
        case '8':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            pixels[4][0] = pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '9':
            pixels[0][1] = pixels[0][2] = pixels[0][3] = true;
            pixels[1][0] = pixels[1][4] = true;
            pixels[2][0] = pixels[2][4] = true;
            pixels[3][1] = pixels[3][2] = pixels[3][3] = pixels[3][4] = true;
            pixels[4][4] = true;
            pixels[5][0] = pixels[5][4] = true;
            pixels[6][1] = pixels[6][2] = pixels[6][3] = true;
            break;
        case '.':
            pixels[5][2] = true;
            pixels[6][2] = true;
            break;
        case '<':
            pixels[1][3] = true;
            pixels[2][2] = true;
            pixels[3][1] = true;
            pixels[4][2] = true;
            pixels[5][3] = true;
            break;
        case '-':
            pixels[3][1] = pixels[3][2] = pixels[3][3] = true;
            break;
        case ' ':
            // Espacio vacío
            break;
        default:
            // Cualquier otra letra - dibujamos un rectángulo simple
            for (int row = 0; row < 7; row++) {
                for (int col = 0; col < 5; col++) {
                    pixels[row][col] = (row > 0 && row < 6 && col > 0 && col < 4);
                }
            }
            break;
    }

    // Dibujar los píxeles
    float pixelW = w / 5.0f;
    float pixelH = h / 7.0f;

    for (int row = 0; row < 7; row++) {
        for (int col = 0; col < 5; col++) {
            if (pixels[row][col]) {
                float px = x + col * pixelW;
                float py = y + row * pixelH;
                glVertex2f(px, py);
                glVertex2f(px + pixelW, py);
                glVertex2f(px + pixelW, py + pixelH);
                glVertex2f(px, py + pixelH);
            }
        }
    }

    glEnd();
}

void renderText(const char* text, float x, float y, int screenWidth, int screenHeight) {
    if (!text) return;

    float size = 20.0f;
    float spacing = size * 0.7f;

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);

    // Renderizar sombra
    // (Lee UTF-8: las letras y los numeros siguen siendo los de esta fuente;
    // los acentos, la enie, la arroba y los signos salen de FuenteBits.h.)
    const std::string s(text);
    auto pasada = [&](float dx, float dy) {
        float currentX = x;
        Render::Inmediato::Grupo lote(Render::Inmediato::grabadora());   // una llamada por pasada
        for (size_t i = 0; i < s.size();) {
            const unsigned cp = Utf8::mayuscula(Utf8::leer(s, i));
            if ((cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == ' ')
                renderBitmapChar((char)cp, currentX + dx, y + dy, size);
            else
                dibujarGlifoBits(cp, currentX + dx, y + dy, size);
            currentX += spacing;
        }
    };
    glColor4f(0.0f, 0.0f, 0.0f, 0.9f);
    pasada(2.0f, 2.0f);                       // la sombra
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    pasada(0.0f, 0.0f);
}

// ============================================================================
// ⭐ EL FONDO DEL MENU PRINCIPAL: UN ATARDECER DE BLOQUES
// ============================================================================
// PEDIDO: "mejora muchisimo el diseno de botones y fondo del menu principal".
// Antes era un degradado azul liso. Ahora es un paisaje del propio juego,
// dibujado a mano con rectangulos (sin texturas: no depende de ningun archivo)
// y que se mueve despacio:
//
//   - El cielo del atardecer: de anil arriba a naranja en el horizonte.
//   - Estrellas que titilan en lo alto, y un sol cuadrado con su resplandor.
//   - Nubes de bloques que pasan.
//   - Tres filas de cerros escalonados, de lejos a cerca, que se deslizan a
//     distinta velocidad (paralaje); los de delante llevan pasto y arboles.
//   - Un velo oscuro en los bordes, para que el titulo y los botones destaquen.
static float azarMenu(uint32_t n) {
    n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
    return (float)(n & 0xffffffu) / 16777215.0f;
}
// ⭐ LA MINI IA QUE JUEGA SOLA (ver ui/MenuVivo.h): el primer plano del paisaje
// es su mundo. Aqui solo se dibuja; lo que decide y hace esta en la cabecera.
// La camara la sigue (queda a un cuarto de la pantalla, a la izquierda de los
// botones), asi que el suelo se desliza cuando anda y se para cuando trabaja.
static MenuVivo::Sim g_menuVivo;
static void dibujarMenuVivo(int w, int h, float dt) {
    using namespace MenuVivo;
    Sim& s = g_menuVivo;
    if (!s.lista) s.iniciar((uint32_t)std::time(nullptr));
    s.avanzar(dt);

    const float W = (float)w, H = (float)h;
    const float B = H * 0.055f, paso = B * 0.5f, base = H * 0.80f, ancla = W * 0.24f;
    static float cam = -1.0f, yPies = -1.0f;
    if (cam < 0.0f) cam = s.x;
    cam = envolver(cam + delta(cam, s.x) * (1.0f - std::exp(-2.5f * dt)));
    auto rect = [](float x0, float y0, float x1, float y1) {
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    };
    auto yDe = [&](int i) { return base - s.col[mod(i)].alto * paso; };
    const int i0 = (int)std::floor(cam - ancla / B) - 3, n = (int)(W / B) + 8;
    const bool talando = s.tarea == Tarea::TALAR;

    glBegin(GL_QUADS);
    // Las casas, detras de todo.
    for (const Casa& c : s.casas) {
        const float cx = ancla + delta(cam, (float)c.centro + 0.5f) * B;
        if (cx < -3.0f * B || cx > W + 3.0f * B) continue;
        const float y = yDe(c.centro), tr = 2.6f * B / 3.0f, fila = 0.80f * B;
        for (int k = 0; k < (std::min)(c.piezas, 6); ++k) {
            const int col = k % 3, piso = k / 3;
            const float x0 = cx - 1.3f * B + col * tr, y1 = y - piso * fila, y0 = y1 - fila;
            const float tono = ((col + piso) & 1) ? 0.90f : 1.0f;
            glColor3f(0.46f * tono, 0.30f * tono, 0.17f * tono);
            rect(x0, y0, x0 + tr, y1);
            glColor3f(0.30f, 0.19f, 0.10f);
            rect(x0, y1 - 2.0f, x0 + tr, y1);
            if (k == 1) { glColor3f(0.15f, 0.08f, 0.05f); rect(x0 + tr * 0.25f, y0 + fila * 0.15f, x0 + tr * 0.75f, y1); }
            if (k == 4) {
                if (c.piezas >= PIEZAS_CASA) glColor3f(1.0f, 0.82f, 0.40f); else glColor3f(0.12f, 0.10f, 0.14f);
                rect(x0 + tr * 0.25f, y0 + fila * 0.25f, x0 + tr * 0.75f, y0 + fila * 0.75f);
            }
        }
        const float yt = y - 2.0f * fila;
        if (c.piezas >= 7) { glColor3f(0.40f, 0.15f, 0.13f); rect(cx - 1.6f * B, yt - 0.32f * B, cx + 1.6f * B, yt); }
        if (c.piezas >= 8) { glColor3f(0.48f, 0.19f, 0.15f); rect(cx - 1.0f * B, yt - 0.64f * B, cx + 1.0f * B, yt - 0.32f * B); }
    }
    // Los arboles.
    for (int k = 0; k < n; ++k) {
        const int i = i0 + k;
        const Columna& c = s.col[mod(i)];
        if (!c.arbol) continue;
        float xm = ancla + ((float)i + 0.5f - cam) * B;
        const float y = yDe(i);
        if (talando && mod(i) == s.destino) xm += 2.5f * std::sin(s.golpe * 3.1416f) * (c.golpes + 1) * 0.5f;
        const float e = c.arbol == 1 ? 0.30f : (c.arbol == 2 ? 0.62f : 1.0f);
        const float tr = 0.26f * B * e, alto = 1.5f * B * e, copa = 1.5f * B * e;
        glColor3f(0.20f, 0.12f, 0.08f);
        rect(xm - tr * 0.5f, y - alto, xm + tr * 0.5f, y);
        glColor3f(0.09f, 0.22f, 0.14f);
        rect(xm - copa * 0.5f, y - alto - copa * 0.75f, xm + copa * 0.5f, y - alto + copa * 0.15f);
        rect(xm - copa * 0.3f, y - alto - copa * 1.05f, xm + copa * 0.3f, y - alto - copa * 0.75f);
        glColor3f(0.16f, 0.36f, 0.19f);
        rect(xm - copa * 0.3f, y - alto - copa * 1.05f, xm + copa * 0.3f, y - alto - copa * 0.95f);
        rect(xm - copa * 0.5f, y - alto - copa * 0.75f, xm - copa * 0.3f, y - alto - copa * 0.65f);
    }
    glEnd();
    // El suelo, con su pasto.
    glShadeModel(GL_SMOOTH);
    glBegin(GL_QUADS);
    for (int k = 0; k < n; ++k) {
        const int i = i0 + k;
        const float x = ancla + ((float)i - cam) * B, y = yDe(i);
        glColor3f(0.10f, 0.12f, 0.12f); glVertex2f(x, y); glVertex2f(x + B + 1.0f, y);
        glColor3f(0.03f, 0.04f, 0.05f); glVertex2f(x + B + 1.0f, H); glVertex2f(x, H);
        glColor3f(0.17f, 0.34f, 0.20f);
        rect(x, y, x + B + 1.0f, y + B * 0.20f);
        glColor3f(0.32f, 0.54f, 0.27f);
        rect(x, y, x + B + 1.0f, y + B * 0.07f);
    }
    glEnd();
    glShadeModel(GL_FLAT);

    // El personaje.
    const float px = ancla + delta(cam, s.x) * B;
    const float yMeta = yDe((int)std::floor(s.x));
    if (yPies < 0.0f) yPies = yMeta;
    yPies += (yMeta - yPies) * (1.0f - std::exp(-14.0f * dt));
    const float u = B * 0.22f, d = (float)s.dir;
    const bool anda = s.tarea == Tarea::IR;
    const bool agachado = s.tarea == Tarea::PLANTAR;
    const float zanca = anda ? std::sin(s.fase) : 0.0f;
    const float bote = anda ? std::fabs(std::cos(s.fase)) * u * 0.25f : 0.0f;
    const float pies = yPies - bote, cadera = pies - 2.2f * u + (agachado ? 0.8f * u : 0.0f);
    const float hombro = cadera - 2.6f * u, cabeza = hombro - 2.0f * u;
    // El brazo: 0 cuelga, pi/2 apunta adelante, mas es arriba.
    float brazo = anda ? -0.6f * zanca : 0.15f;
    const bool golpea = s.tarea == Tarea::TALAR || s.tarea == Tarea::CONSTRUIR || s.tarea == Tarea::DESMONTAR ||
                        s.tarea == Tarea::ALLANAR;
    if (golpea) { const float g = (std::min)(1.0f, s.golpe); brazo = 2.5f - 1.9f * g * g * g; }
    if (s.tarea == Tarea::ALLANAR) brazo -= 0.7f;              // pica hacia el suelo
    if (agachado) brazo = 0.9f;
    glBegin(GL_QUADS);
    glColor4f(0.0f, 0.0f, 0.0f, 0.30f);                         // su sombra
    rect(px - 1.4f * u, yPies - 0.05f * u, px + 1.4f * u, yPies + 0.35f * u);
    glColor3f(0.16f, 0.20f, 0.42f);                             // las piernas
    rect(px - 0.9f * u + zanca * 0.7f * u, cadera, px - 0.1f * u + zanca * 0.7f * u, pies);
    glColor3f(0.21f, 0.26f, 0.52f);
    rect(px + 0.1f * u - zanca * 0.7f * u, cadera, px + 0.9f * u - zanca * 0.7f * u, pies);
    glColor3f(0.15f, 0.55f, 0.58f);                             // el cuerpo
    rect(px - 1.0f * u, hombro, px + 1.0f * u, cadera);
    glColor3f(0.86f, 0.66f, 0.50f);                             // la cabeza
    rect(px - 1.0f * u, cabeza, px + 1.0f * u, hombro);
    glColor3f(0.28f, 0.17f, 0.10f);                             // el pelo
    rect(px - 1.0f * u, cabeza, px + 1.0f * u, cabeza + 0.55f * u);
    rect(px - d * 1.0f * u, cabeza, px - d * 0.5f * u, cabeza + 1.3f * u);
    glColor3f(0.08f, 0.08f, 0.10f);                             // el ojo, hacia donde mira
    rect(px + d * 0.35f * u, cabeza + 0.85f * u, px + d * 0.75f * u, cabeza + 1.25f * u);
    // El brazo y lo que lleva en la mano.
    {
        const float sx0 = px + d * 0.2f * u, sy0 = hombro + 0.5f * u, L = 2.5f * u;
        const float ax = d * std::sin(brazo), ay = std::cos(brazo);     // a lo largo
        const float nx = -ay * 0.42f * u, ny = ax * 0.42f * u;          // a lo ancho
        const float mx = sx0 + ax * L, my = sy0 + ay * L;
        if (golpea) {
            // El mango, cruzado en la mano, y la cabeza de la herramienta.
            const float hx = d * std::sin(brazo + 1.2f), hy = std::cos(brazo + 1.2f), M = 2.6f * u;
            const float qx = -hy * 0.18f * u, qy = hx * 0.18f * u;
            glColor3f(0.42f, 0.28f, 0.15f);
            glVertex2f(mx - qx, my - qy); glVertex2f(mx + qx, my + qy);
            glVertex2f(mx + hx * M + qx, my + hy * M + qy); glVertex2f(mx + hx * M - qx, my + hy * M - qy);
            const float tx = mx + hx * M, ty = my + hy * M, r = (s.tarea == Tarea::ALLANAR ? 0.55f : 0.75f) * u;
            if (s.tarea == Tarea::TALAR) glColor3f(0.80f, 0.82f, 0.86f);
            else if (s.tarea == Tarea::ALLANAR) glColor3f(0.62f, 0.64f, 0.70f);
            else glColor3f(0.48f, 0.44f, 0.42f);
            if (s.tarea == Tarea::ALLANAR) rect(tx - 2.0f * r, ty - r * 0.6f, tx + 2.0f * r, ty + r * 0.6f);
            else rect(tx - r, ty - r, tx + r, ty + r);
        } else if (agachado) {
            glColor3f(0.16f, 0.36f, 0.19f);                     // el retono
            rect(mx - 0.5f * u, my - 0.9f * u, mx + 0.5f * u, my);
        }
        glColor3f(0.11f, 0.45f, 0.48f);
        glVertex2f(sx0 - nx, sy0 - ny); glVertex2f(sx0 + nx, sy0 + ny);
        glVertex2f(mx + nx, my + ny); glVertex2f(mx - nx, my - ny);
        glColor3f(0.86f, 0.66f, 0.50f);
        rect(mx - 0.45f * u, my - 0.45f * u, mx + 0.45f * u, my + 0.45f * u);
    }
    glEnd();

    // Lo que esta haciendo, sobre su cabeza, y lo que lleva, abajo.
    {
        const std::string que = rotulo(s.tarea);
        const float letra = (std::max)(10.0f, H * 0.016f), ancho = que.size() * letra * 0.7f + 12.0f;
        const float ty = cabeza - letra - 14.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.55f);
        rectUI(px - ancho * 0.5f, ty - 4.0f, px + ancho * 0.5f, ty + letra + 4.0f);
        glColor4f(1.0f, 0.93f, 0.66f, 0.95f);
        textoCentrado(que, px, ty, letra);
        const std::string lleva = "IA: " + que + "   MADERA " + std::to_string(s.madera) + "   PIEDRA " +
                                  std::to_string(s.piedra) + "   CASAS " + std::to_string((int)s.casas.size());
        const float l2 = (std::max)(11.0f, H * 0.018f);
        glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
        renderText(lleva.c_str(), 15.0f, H - l2 - 11.0f, l2);
        glColor4f(0.86f, 0.84f, 0.78f, 0.75f);
        renderText(lleva.c_str(), 14.0f, H - l2 - 12.0f, l2);
    }
}

static void fondoDelMenuPrincipal(int w, int h, float t, float dt) {
    const float W = (float)w, H = (float)h;
    const float horizonte = H * 0.66f;
    auto rect = [](float x0, float y0, float x1, float y1) {
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    };
    glDisable(GL_TEXTURE_2D);
    glShadeModel(GL_SMOOTH);

    // El cielo, en dos tramos.
    glBegin(GL_QUADS);
    glColor3f(0.04f, 0.05f, 0.16f); glVertex2f(0, 0); glVertex2f(W, 0);
    glColor3f(0.30f, 0.20f, 0.44f); glVertex2f(W, horizonte * 0.60f); glVertex2f(0, horizonte * 0.60f);
    glVertex2f(0, horizonte * 0.60f); glVertex2f(W, horizonte * 0.60f);
    glColor3f(0.98f, 0.56f, 0.28f); glVertex2f(W, horizonte); glVertex2f(0, horizonte);
    glVertex2f(0, horizonte); glVertex2f(W, horizonte);
    glColor3f(0.60f, 0.26f, 0.20f); glVertex2f(W, H); glVertex2f(0, H);
    glEnd();

    // Las estrellas: mas arriba, mas se ven.
    glBegin(GL_QUADS);
    for (uint32_t i = 0; i < 150; ++i) {
        const float x = azarMenu(i * 3u + 1u) * W, y = azarMenu(i * 3u + 2u) * horizonte * 0.62f;
        const float brillo = 0.55f + 0.45f * std::sin(t * (0.8f + 2.0f * azarMenu(i * 3u + 3u)) + (float)i);
        const float a = brillo * (1.0f - y / (horizonte * 0.62f));
        const float s = azarMenu(i + 900u) > 0.85f ? 3.0f : 2.0f;
        glColor4f(1.0f, 0.96f, 0.86f, a);
        rect(x, y, x + s, y + s);
    }
    glEnd();

    // El sol, cuadrado, con su resplandor.
    {
        const float cx = W * 0.72f, cy = horizonte - H * 0.20f, r = H * 0.055f;
        glBegin(GL_QUADS);
        for (int k = 5; k >= 1; --k) {
            const float g = r * (1.0f + 0.55f * k);
            glColor4f(1.0f, 0.72f, 0.35f, 0.07f);
            rect(cx - g, cy - g, cx + g, cy + g);
        }
        glColor3f(1.0f, 0.90f, 0.62f); glVertex2f(cx - r, cy - r); glVertex2f(cx + r, cy - r);
        glColor3f(1.0f, 0.70f, 0.36f); glVertex2f(cx + r, cy + r); glVertex2f(cx - r, cy + r);
        glEnd();
    }

    // Las nubes de bloques.
    glBegin(GL_QUADS);
    for (uint32_t i = 0; i < 8; ++i) {
        const float u = H * 0.022f * (0.8f + 0.9f * azarMenu(i + 40u));            // el tamano de su bloque
        const float y = H * (0.10f + 0.36f * azarMenu(i + 50u));
        const float vuelta = W + 24.0f * u;
        float x = std::fmod(azarMenu(i + 60u) * vuelta + t * (5.0f + 9.0f * azarMenu(i + 70u)), vuelta) - 12.0f * u;
        glColor4f(1.0f, 0.80f, 0.72f, 0.34f);
        rect(x, y, x + 10.0f * u, y + u);
        rect(x + 2.0f * u, y - u, x + 7.0f * u, y);
        glColor4f(0.55f, 0.32f, 0.42f, 0.30f);
        rect(x + u, y + u, x + 9.0f * u, y + 1.6f * u);                             // el vientre, en sombra
    }
    glEnd();

    // Los cerros: tres filas, de lejos a cerca.
    struct Fila { float bloque, base, alto, vel, fase; float r, g, b; bool pasto; };
    const Fila filas[3] = {
        { H * 0.030f, 0.02f, 0.10f,  4.0f, 1.3f, 0.42f, 0.30f, 0.50f, false },
        { H * 0.040f, -0.02f, 0.09f,  9.0f, 4.1f, 0.22f, 0.19f, 0.36f, false },
        { H * 0.055f, -0.13f, 0.10f, 18.0f, 7.7f, 0.07f, 0.11f, 0.13f, true },
    };
    glBegin(GL_QUADS);
    for (int f = 0; f < 2; ++f) {      // la tercera, la de delante, es ahora el mundo de la IA
        const Fila& c = filas[f];
        const float s = t * c.vel;
        const int i0 = (int)std::floor(s / c.bloque) - 2, n = (int)(W / c.bloque) + 5;
        for (int k = 0; k < n; ++k) {
            const int i = i0 + k;
            const float x = i * c.bloque - s;
            const float onda = 0.55f * std::sin(i * 0.11f + c.fase) + 0.30f * std::sin(i * 0.043f + c.fase * 2.0f) +
                               0.15f * std::sin(i * 0.31f + c.fase * 3.0f);
            float alto = H * (c.base + c.alto * (1.0f + onda));
            alto = std::floor(alto / (c.bloque * 0.5f)) * c.bloque * 0.5f;          // escalonado
            const float y = horizonte - alto;
            // Arboles en las dos filas de delante.
            if (f >= 1 && azarMenu((uint32_t)(i * 7 + f * 1000 + 100000)) > 0.86f) {
                const float tr = c.bloque * 0.30f, copa = c.bloque * (1.1f + 0.5f * azarMenu((uint32_t)(i + 5000)));
                const float xm = x + c.bloque * 0.5f, yt = y - c.bloque * 1.3f;
                glColor3f(c.r * 0.8f, c.g * 0.7f, c.b * 0.7f);
                rect(xm - tr * 0.5f, yt, xm + tr * 0.5f, y);
                if (c.pasto) glColor3f(0.09f, 0.20f, 0.14f); else glColor3f(c.r * 0.9f, c.g, c.b * 0.9f);
                rect(xm - copa * 0.5f, yt - copa * 0.8f, xm + copa * 0.5f, yt + copa * 0.2f);
                rect(xm - copa * 0.3f, yt - copa * 1.15f, xm + copa * 0.3f, yt - copa * 0.8f);
            }
            glColor3f(c.r, c.g, c.b); glVertex2f(x, y); glVertex2f(x + c.bloque + 1.0f, y);
            glColor3f(c.r * 0.55f, c.g * 0.55f, c.b * 0.55f); glVertex2f(x + c.bloque + 1.0f, H); glVertex2f(x, H);
            if (c.pasto) {
                glColor3f(0.17f, 0.34f, 0.20f);
                rect(x, y, x + c.bloque + 1.0f, y + c.bloque * 0.22f);
                glColor3f(0.30f, 0.52f, 0.26f);
                rect(x, y, x + c.bloque + 1.0f, y + c.bloque * 0.07f);
            }
        }
    }
    glEnd();

    glShadeModel(GL_FLAT);
    dibujarMenuVivo(w, h, dt);
    glShadeModel(GL_SMOOTH);

    // El velo de los bordes.
    glBegin(GL_QUADS);
    glColor4f(0, 0, 0, 0.45f); glVertex2f(0, 0); glVertex2f(W, 0);
    glColor4f(0, 0, 0, 0.0f); glVertex2f(W, H * 0.30f); glVertex2f(0, H * 0.30f);
    glVertex2f(0, H * 0.62f); glVertex2f(W, H * 0.62f);
    glColor4f(0, 0, 0, 0.60f); glVertex2f(W, H); glVertex2f(0, H);
    glColor4f(0, 0, 0, 0.30f); glVertex2f(0, 0); glVertex2f(0, H);
    glColor4f(0, 0, 0, 0.0f); glVertex2f(W * 0.45f, H); glVertex2f(W * 0.45f, 0);
    glVertex2f(W * 0.55f, 0); glVertex2f(W * 0.55f, H);
    glColor4f(0, 0, 0, 0.30f); glVertex2f(W, H); glVertex2f(W, 0);
    glEnd();
    glShadeModel(GL_FLAT);
}

// El titulo: letras grandes de bloque con canto (relieve hacia abajo-derecha),
// que flotan un poco, y una raya dorada debajo.
static void tituloDelMenuPrincipal(int w, int h, float t) {
    const std::string titulo = "VOXEL WORLD";
    const float letra = (std::max)(34.0f, (std::min)(w / 15.0f, h * 0.13f));
    const float cx = w / 2.0f, y = h * 0.15f + 3.0f * std::sin(t * 1.1f);
    const float canto = (std::max)(3.0f, letra * 0.09f);
    glColor4f(0.0f, 0.0f, 0.0f, 0.35f);
    textoCentrado(titulo, cx + canto + 5.0f, y + canto + 7.0f, letra);
    for (float d = canto; d >= 1.0f; d -= 1.0f) {
        glColor3f(0.36f, 0.16f, 0.06f);
        textoCentrado(titulo, cx + d, y + d, letra);
    }
    glColor3f(1.0f, 0.93f, 0.66f);
    textoCentrado(titulo, cx, y, letra);
    // La raya: dorada en el centro, se apaga hacia los lados.
    const float ancho = titulo.size() * letra * 0.7f * 0.56f, yr = y + letra + canto + 14.0f;
    glShadeModel(GL_SMOOTH);
    glBegin(GL_QUADS);
    for (int lado = -1; lado <= 1; lado += 2) {
        glColor4f(1.0f, 0.80f, 0.30f, 0.95f); glVertex2f(cx, yr); glVertex2f(cx, yr + 4.0f);
        glColor4f(1.0f, 0.80f, 0.30f, 0.0f); glVertex2f(cx + lado * ancho, yr + 4.0f); glVertex2f(cx + lado * ancho, yr);
    }
    glEnd();
    glShadeModel(GL_FLAT);
    glColor3f(1.0f, 0.86f, 0.40f);
    rectUI(cx - 5.0f, yr - 3.0f, cx + 5.0f, yr + 7.0f);
}
PantallaCuenta g_cuentaUI;
constexpr const char* ARCHIVO_CUENTA = "cuenta.dat";
constexpr const char* ARCHIVO_CUENTA_ANTERIOR = "cuenta_anterior.dat";

// ============================================================================
// ⭐ DONDE VIVE LA CUENTA
// ============================================================================
// PEDIDO: "arregla que no permite guardar cuentas el juego".
//
// EL FALLO. cuenta.dat (y la foto) se escribian con ruta RELATIVA, o sea en la
// carpeta desde la que se ARRANCO el juego, que no es siempre la misma:
//   - abierto desde un lanzador (Ludora) o un acceso directo sin "Iniciar en",
//     esa carpeta puede ser una de Windows en la que no se puede escribir, y
//     salia "NO SE PUDO GUARDAR LA CUENTA EN ESTE EQUIPO";
//   - abierto unas veces desde la instalacion y otras desde build/, cada sitio
//     tenia su propia cuenta y la creada en uno "no estaba" en el otro.
// Es el mismo problema que PENDIENTES 3.2 apunta para saves/.
//
// AHORA la cuenta vive en una carpeta FIJA y que siempre se puede escribir:
// %LOCALAPPDATA%\VoxelWorld, la misma de opciones.txt y del log. Se crea si
// no existe, y el archivo se escribe entero en un .tmp y luego se cambia de
// nombre: un corte a medias no deja la cuenta rota.
//
// La primera vez se TRAE la cuenta de antes desde donde estuviera (la carpeta
// de trabajo, la del juego o %APPDATA%\VoxelWorld, que es donde instala el
// instalador), la mas reciente que sea valida. El original no se borra.
static std::filesystem::path cuentaCarpeta() {
    static std::filesystem::path carpeta;
    if (carpeta.empty()) {
        // En ancho: un nombre de usuario de Windows con acentos no se rompe.
        const wchar_t* base = _wgetenv(L"LOCALAPPDATA");
        carpeta = (base && *base) ? std::filesystem::path(base) / L"VoxelWorld"
                                  : std::filesystem::path(getGameRootPath());
    }
    return carpeta;
}
static std::filesystem::path cuentaRuta(const std::string& archivo) {
    return cuentaCarpeta() / archivo;
}
static std::string cuentaLeerTexto(const std::filesystem::path& ruta) {
    std::ifstream f(ruta, std::ios::binary);
    if (!f.good()) return std::string();
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}
// Escribe el archivo entero o no lo toca.
static bool cuentaEscribir(const std::filesystem::path& ruta, const std::string& texto) {
    std::error_code ec;
    std::filesystem::create_directories(ruta.parent_path(), ec);
    std::filesystem::path tmp = ruta;
    tmp += L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f.is_open()) return false;
        f << texto;
        f.flush();
        if (!f.good()) { f.close(); std::filesystem::remove(tmp, ec); return false; }
    }
    std::filesystem::rename(tmp, ruta, ec);          // reemplaza el viejo
    if (ec) {
        std::error_code ec2;
        std::filesystem::copy_file(tmp, ruta, std::filesystem::copy_options::overwrite_existing, ec2);
        std::filesystem::remove(tmp, ec);
        return !ec2;
    }
    return true;
}
static void cuentaTraerLaDeAntes() {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (fs::exists(cuentaRuta(ARCHIVO_CUENTA), ec)) return;
    std::vector<fs::path> sitios;
    sitios.push_back(fs::current_path(ec));
    sitios.push_back(fs::path(getGameRootPath()));
    {
        wchar_t exe[MAX_PATH] = {0};
        if (GetModuleFileNameW(NULL, exe, MAX_PATH)) sitios.push_back(fs::path(exe).parent_path());
    }
    if (const wchar_t* roaming = _wgetenv(L"APPDATA"); roaming && *roaming)
        sitios.push_back(fs::path(roaming) / L"VoxelWorld");
    fs::path mejor;
    fs::file_time_type cuando{};
    for (const fs::path& s : sitios) {
        if (s.empty()) continue;
        const fs::path p = s / ARCHIVO_CUENTA;
        if (!fs::exists(p, ec)) continue;
        if (!Cuenta::deTexto(cuentaLeerTexto(p)).valido()) continue;
        const fs::file_time_type t = fs::last_write_time(p, ec);
        if (ec) continue;
        if (mejor.empty() || t > cuando) { mejor = p; cuando = t; }
    }
    if (mejor.empty()) return;
    Cuenta::Registro r = Cuenta::deTexto(cuentaLeerTexto(mejor));
    // La foto viaja con ella (antes era relativa a la carpeta de la cuenta).
    if (!r.foto.empty()) {
        const fs::path origen = fs::path(r.foto).is_absolute() ? fs::path(r.foto) : mejor.parent_path() / r.foto;
        const std::string nombreFoto = "cuenta_foto" + origen.extension().string();
        fs::create_directories(cuentaCarpeta(), ec);
        fs::copy_file(origen, cuentaRuta(nombreFoto), fs::copy_options::overwrite_existing, ec);
        r.foto = ec ? std::string() : nombreFoto;
    }
    cuentaEscribir(cuentaRuta(ARCHIVO_CUENTA), Cuenta::aTexto(r));
}
static void cuentaLeer() {
    PantallaCuenta& c = g_cuentaUI;
    c.leida = true;
    cuentaTraerLaDeAntes();
    const std::string texto = cuentaLeerTexto(cuentaRuta(ARCHIVO_CUENTA));
    if (texto.empty()) { c.hay = false; return; }
    c.reg = Cuenta::deTexto(texto);
    c.hay = c.reg.valido();
    if (c.hay) {
        c.usuario = c.reg.cuenta.substr(0, c.reg.cuenta.find('@'));
        c.foco = 1;                // la cuenta ya viene puesta: a la contrasena
    }
    // ⭐ Ya entro antes en este equipo: no se le vuelve a pedir la contrasena.
    if (c.hay && cuentaSesionRecordada()) c.dentro = true;
}
static bool cuentaGuardar() {
    return cuentaEscribir(cuentaRuta(ARCHIVO_CUENTA), Cuenta::aTexto(g_cuentaUI.reg));
}
// Antes de poner OTRA cuenta en su lugar, la que habia se guarda aparte: no se
// pierde por un clic.
static void cuentaRespaldar() {
    std::error_code ec;
    const std::filesystem::path actual = cuentaRuta(ARCHIVO_CUENTA);
    if (std::filesystem::exists(actual, ec))
        std::filesystem::copy_file(actual, cuentaRuta(ARCHIVO_CUENTA_ANTERIOR),
                                   std::filesystem::copy_options::overwrite_existing, ec);
}
static Cuenta::Bytes cuentaAzar(size_t n) {
    std::random_device rd;         // en Windows, el generador del sistema
    Cuenta::Bytes b(n);
    for (size_t i = 0; i < n; ++i) b[i] = (uint8_t)(rd() & 0xff);
    return b;
}
// ============================================================================
// ⭐ LA SESION RECORDADA (Cuenta.h, fichaDeSesion). La ficha va cifrada con
// DPAPI (CryptProtectData): solo este usuario de Windows en este equipo la
// descifra. La contrasena no se guarda en ningun sitio.
// ============================================================================
constexpr const char* ARCHIVO_SESION = "sesion.dat";
static void cuentaRecordarSesion() {
    const Cuenta::Registro& r = g_cuentaUI.reg;
    if (!r.valido()) return;
    const std::string ficha = Cuenta::fichaDeSesion(r, cuentaAzar(32));
    DATA_BLOB entra{ (DWORD)ficha.size(), (BYTE*)ficha.data() }, sale{ 0, nullptr };
    const wchar_t* desc = L"Voxel World - sesion";
    if (!CryptProtectData(&entra, desc, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale)) return;
    cuentaEscribir(cuentaRuta(ARCHIVO_SESION), std::string((const char*)sale.pbData, sale.cbData));
    LocalFree(sale.pbData);
}
static void cuentaOlvidarSesion() {
    std::error_code ec;
    std::filesystem::remove(cuentaRuta(ARCHIVO_SESION), ec);
}
// true si hay una sesion recordada que vale para la cuenta de este equipo.
static bool cuentaSesionRecordada() {
    const Cuenta::Registro& r = g_cuentaUI.reg;
    if (!r.valido()) return false;
    const std::string cifrada = cuentaLeerTexto(cuentaRuta(ARCHIVO_SESION));
    if (cifrada.empty()) return false;
    DATA_BLOB entra{ (DWORD)cifrada.size(), (BYTE*)cifrada.data() }, sale{ 0, nullptr };
    if (!CryptUnprotectData(&entra, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &sale)) {
        cuentaOlvidarSesion();          // de otro usuario o de otro equipo: no sirve
        return false;
    }
    const std::string ficha((const char*)sale.pbData, sale.cbData);
    SecureZeroMemory(sale.pbData, sale.cbData);
    LocalFree(sale.pbData);
    const bool vale = Cuenta::sesionVale(r, ficha);
    if (!vale) cuentaOlvidarSesion();   // la cuenta o su contrasena cambiaron
    return vale;
}
bool cuentaPideEntrada() {
    return g_gameState && g_gameState->screenState == SCREEN_MAIN_MENU && !g_cuentaUI.dentro;
}
// Los campos de ahora: cuales son y como se llaman.
//
// ⭐ PEDIDO: "arregla que no pida codigo, que puedas crear una cuenta
// libremente pero use el arroba ludora.engine y contrasena y nombre". Ya no hay
// paso del autenticador: crear son tres campos y entrar, dos.
static int cuentaCampos(std::string* campo[3], const char* rotulo[3]) {
    PantallaCuenta& c = g_cuentaUI;
    if (!c.hay) {
        campo[0] = &c.nombre;  rotulo[0] = "TU NOMBRE";
        campo[1] = &c.usuario; rotulo[1] = "CUENTA";
        campo[2] = &c.clave;   rotulo[2] = "CONTRASE\xC3\x91" "A  (6 O M\xC3\x81S)";
        return 3;
    }
    campo[0] = &c.usuario; rotulo[0] = "CUENTA";
    campo[1] = &c.clave;   rotulo[1] = "CONTRASE\xC3\x91" "A";
    campo[2] = &c.clave;   rotulo[2] = "";
    return 2;
}
static LayoutCuenta layoutCuenta(int width, int height) {
    LayoutCuenta l;
    const PantallaCuenta& c = g_cuentaUI;
    const float W = (float)width, H = (float)height;
    const float pw = (std::min)(580.0f, W - 24.0f);
    const int n = c.hay ? 2 : 3;
    // Siempre caben los dos botones de abajo: tambien al iniciar sesion
    // (CREAR OTRA CUENTA e IMPORTAR CUENTA).
    const float alto = 70.0f + n * 68.0f + 124.0f;
    const float px = (W - pw) / 2.0f, py = (std::max)(10.0f, (H - alto) / 2.0f);
    l.panel = { px, py, pw, alto };
    l.yTitulo = py + 18.0f;
    float y = py + 70.0f;
    for (int i = 0; i < 3; ++i) { l.campo[i] = { px + 24.0f, y + 16.0f, pw - 48.0f, 40.0f }; if (i < n) y += 68.0f; }
    l.principal = { px + 24.0f, y + 6.0f, pw - 48.0f, 46.0f };
    const float bw = (pw - 60.0f) / 2.0f;
    l.izq = { px + 24.0f, y + 62.0f, bw, 36.0f };
    l.der = { px + 36.0f + bw, y + 62.0f, bw, 36.0f };
    return l;
}
// Elegir un archivo con el dialogo de Windows. Devuelve "" si se cancela.
static std::string cuentaElegirArchivo(const char* filtro, const char* titulo) {
    char ruta[MAX_PATH] = "";
    OPENFILENAMEA o = {};
    o.lStructSize = sizeof(o);
    o.lpstrFilter = filtro;
    o.lpstrFile = ruta;
    o.nMaxFile = MAX_PATH;
    o.lpstrTitle = titulo;
    // NOCHANGEDIR: las partidas se buscan en la carpeta de trabajo; el dialogo
    // no puede moverla.
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    return GetOpenFileNameA(&o) ? std::string(ruta) : std::string();
}
// Copia la imagen elegida junto a la cuenta y la deja como su foto.
static void cuentaPonerFoto(const std::string& origen) {
    if (origen.empty()) return;
    std::error_code ec;
    std::string ext = std::filesystem::path(origen).extension().string();
    for (char& ch : ext) ch = (char)tolower((unsigned char)ch);
    if (ext != ".png" && ext != ".jpg" && ext != ".jpeg" && ext != ".bmp") return;
    // Junto a cuenta.dat, en su carpeta fija; en el archivo va solo el nombre.
    const std::string destino = std::string("cuenta_foto") + ext;
    std::filesystem::create_directories(cuentaCarpeta(), ec);
    std::filesystem::copy_file(origen, cuentaRuta(destino), std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return;
    g_cuentaUI.reg.foto = destino;
    g_cuentaUI.fotoMirada = false;       // que se vuelva a cargar
    g_cuentaUI.texFoto = 0;
}
static void cuentaEnviar() {
    PantallaCuenta& c = g_cuentaUI;
    c.avisoBueno = false;
    if (!c.hay) {
        // Crear: nombre, cuenta y contrasena. Sin codigos.
        while (!c.nombre.empty() && c.nombre.back() == ' ') c.nombre.pop_back();
        if (!Cuenta::nombreVale(c.nombre)) { c.aviso = "PON TU NOMBRE"; c.foco = 0; return; }
        if (!Cuenta::usuarioVale(Cuenta::normalizarUsuario(c.usuario))) {
            c.aviso = "LA CUENTA: DE 3 A 24 LETRAS O NUMEROS, SIN ESPACIOS"; c.foco = 1; return;
        }
        if (!Cuenta::claveVale(c.clave)) { c.aviso = "LA CONTRASENA: DE 6 A 64 CARACTERES"; c.foco = 2; return; }
        const std::string foto = c.fotoElegida;
        const Cuenta::Registro antes = c.reg;
        c.reg = Cuenta::crear(c.nombre, c.usuario, c.clave, cuentaAzar(16));
        cuentaPonerFoto(foto);
        cuentaRespaldar();                         // si habia otra, a cuenta_anterior.dat
        if (!cuentaGuardar()) {
            c.reg = antes;
            c.aviso = "NO SE PUDO GUARDAR LA CUENTA EN ESTE EQUIPO";
            return;
        }
        c.hay = true;
        c.creandoOtra = false;
        c.dentro = true;
    } else {
        const Cuenta::Entrada e = Cuenta::entrar(c.reg, c.usuario, c.clave);
        if (e != Cuenta::Entrada::DENTRO) {
            c.aviso = Cuenta::mensaje(e);
            c.clave.assign(c.clave.size(), '\0');
            c.clave.clear();
            c.foco = 1;
            return;
        }
        // Una cuenta de antes (con @ludora.engine, @voxelworld o autenticador)
        // se guarda ya con la forma de ahora: usuario@gmail.com.
        cuentaGuardar();
        c.dentro = true;
    }
    // Se recuerda la sesion: la proxima vez entra directo (sin contrasena).
    cuentaRecordarSesion();
    // Dentro: lo tecleado no se queda en memoria.
    c.clave.assign(c.clave.size(), '\0');
    c.clave.clear();
    c.aviso.clear();
}
void cuentaChar(unsigned int cp) {
    PantallaCuenta& c = g_cuentaUI;
    if (!Utf8::seEscribe(cp)) return;         // minusculas, acentos, arroba, signos
    std::string* campo[3];
    const char* rot[3];
    const int n = cuentaCampos(campo, rot);
    if (c.foco < 0 || c.foco >= n) return;
    std::string& t = *campo[c.foco];
    if (&t == &c.nombre) {
        if (Utf8::largo(t) < Cuenta::NOMBRE_MAX && !(cp == ' ' && t.empty())) Utf8::anadir(t, cp);
    } else if (&t == &c.usuario) {
        // Letras (se guardan en minuscula), numeros, punto y guiones; y la
        // arroba, por si se escribe la cuenta entera: lo de detras no cuenta.
        const bool vale = cp < 128 && (isalnum((int)cp) || cp == '.' || cp == '-' || cp == '_' || cp == '@');
        if (vale && t.size() < Cuenta::USUARIO_MAX + 12 && !(cp == '@' && t.find('@') != std::string::npos)) t += (char)cp;
    } else if (&t == &c.clave) {
        if (Utf8::largo(t) < Cuenta::CLAVE_MAX) Utf8::anadir(t, cp);
    }
    c.aviso.clear();
}
void cuentaTecla(int key, int action) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    PantallaCuenta& c = g_cuentaUI;
    std::string* campo[3];
    const char* rot[3];
    const int n = cuentaCampos(campo, rot);
    if (key == GLFW_KEY_ESCAPE && action == GLFW_PRESS && c.creandoOtra) {
        // Se arrepintio de crear otra: vuelve a la que habia, intacta.
        c.creandoOtra = false;
        c.nombre.clear();
        c.clave.clear();
        c.fotoElegida.clear();
        c.aviso.clear();
        cuentaLeer();
        return;
    }
    if (key == GLFW_KEY_BACKSPACE) {
        if (c.foco >= 0 && c.foco < n) Utf8::borrar(*campo[c.foco]);      // un caracter entero
    } else if (key == GLFW_KEY_TAB || key == GLFW_KEY_DOWN) {
        c.foco = (c.foco + 1) % n;
    } else if (key == GLFW_KEY_UP) {
        c.foco = (c.foco + n - 1) % n;
    } else if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && action == GLFW_PRESS) {
        // Enter pasa al siguiente campo vacio; con todo puesto, envia.
        for (int i = 0; i < n; ++i)
            if (campo[i]->empty()) { c.foco = i; return; }
        cuentaEnviar();
    }
}
void cuentaClic(float mx, float my, int width, int height) {
    PantallaCuenta& c = g_cuentaUI;
    const LayoutCuenta l = layoutCuenta(width, height);
    std::string* campo[3];
    const char* rot[3];
    const int n = cuentaCampos(campo, rot);
    for (int i = 0; i < n; ++i)
        if (l.campo[i].contiene(mx, my)) { c.foco = i; return; }
    if (l.principal.contiene(mx, my)) { cuentaEnviar(); return; }
    // Con cuenta: el boton de la izquierda deja CREAR OTRA (la de ahora se
    // guarda en cuenta_anterior.dat al confirmar; Esc vuelve sin tocar nada).
    if (c.hay && l.izq.contiene(mx, my)) {
        c.hay = false;
        c.creandoOtra = true;
        c.nombre.clear();
        c.usuario.clear();
        c.clave.clear();
        c.fotoElegida.clear();
        c.foco = 0;
        c.aviso = "CUENTA NUEVA. ESC PARA VOLVER A LA TUYA";
        c.avisoBueno = true;
        return;
    }
    if (!c.hay && l.izq.contiene(mx, my)) {
        const std::string f = cuentaElegirArchivo("Imagenes\0*.png;*.jpg;*.jpeg;*.bmp\0", "Foto de tu cuenta");
        if (!f.empty()) { c.fotoElegida = f; c.aviso = "FOTO ELEGIDA"; c.avisoBueno = true; }
    } else if (l.der.contiene(mx, my)) {
        const std::string f = cuentaElegirArchivo("Cuenta de Voxel World\0*.vwcuenta;*.dat;*.txt\0Todos\0*.*\0",
                                                  "Importar la cuenta creada en la pagina");
        if (f.empty()) return;
        std::ifstream in(f, std::ios::binary);
        const std::string texto((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const Cuenta::Registro r = Cuenta::deTexto(texto);
        if (!r.valido()) { c.aviso = "ESE ARCHIVO NO ES UNA CUENTA DE VOXEL WORLD"; c.avisoBueno = false; return; }
        const Cuenta::Registro antes = c.reg;
        c.reg = r;
        c.reg.foto.clear();
        cuentaRespaldar();
        if (!cuentaGuardar()) { c.reg = antes; c.aviso = "NO SE PUDO GUARDAR LA CUENTA EN ESTE EQUIPO"; return; }
        c.hay = true;
        c.creandoOtra = false;
        c.usuario = r.cuenta.substr(0, r.cuenta.find('@'));
        c.clave.clear();
        c.foco = 1;
        c.aviso = "CUENTA IMPORTADA. ENTRA CON TU CONTRASENA";
        c.avisoBueno = true;
    }
}

void dibujarCuenta(GLFWwindow* window, int width, int height) {
    PantallaCuenta& c = g_cuentaUI;
    if (!c.leida) cuentaLeer();
    const LayoutCuenta l = layoutCuenta(width, height);
    double mxd = 0.0, myd = 0.0;
    glfwGetCursorPos(window, &mxd, &myd);
    const float mx = (float)mxd, my = (float)myd;
    const float cx = l.panel.x + l.panel.w / 2.0f;
    glDisable(GL_TEXTURE_2D);

    // El velo y el panel.
    glColor4f(0.0f, 0.0f, 0.0f, 0.62f);
    rectUI(0.0f, 0.0f, (float)width, (float)height);
    glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
    rectUI(l.panel.x + 5.0f, l.panel.y + 6.0f, l.panel.x + l.panel.w + 5.0f, l.panel.y + l.panel.h + 6.0f);
    glColor4f(0.08f, 0.09f, 0.13f, 0.97f);
    rectUI(l.panel.x, l.panel.y, l.panel.x + l.panel.w, l.panel.y + l.panel.h);
    glColor4f(0.45f, 0.75f, 1.0f, 1.0f);
    rectUI(l.panel.x, l.panel.y, l.panel.x + l.panel.w, l.panel.y + 3.0f);
    glColor4f(0.30f, 0.36f, 0.50f, 1.0f);
    bordeUI(CeldaUI{ l.panel.x, l.panel.y, l.panel.w, l.panel.h });

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    textoCentrado(c.hay ? "INICIA SESI\xC3\x93N" : "CREA TU CUENTA", cx, l.yTitulo, 24);
    glColor4f(0.62f, 0.68f, 0.80f, 1.0f);
    if (c.hay) textoCentrado(c.reg.nombre + "  -  PARA JUGAR HACE FALTA TU CUENTA", cx, l.yTitulo + 32.0f, 11);
    else textoCentrado("PARA JUGAR HACE FALTA UNA CUENTA. SE GUARDA EN ESTE EQUIPO", cx, l.yTitulo + 32.0f, 11);

    std::string* campo[3];
    const char* rot[3];
    const int n = cuentaCampos(campo, rot);
    for (int i = 0; i < n; ++i) {
        const MenuPausa::Rect& r = l.campo[i];
        const bool foco = i == c.foco, sobre = r.contiene(mx, my);
        if (sobre) ratonSobreBoton();
        glColor4f(0.70f, 0.76f, 0.88f, 1.0f);
        renderText(rot[i], r.x + 2.0f, r.y - 15.0f, 11);
        glColor4f(0.03f, 0.03f, 0.05f, 1.0f);
        rectUI(r.x, r.y, r.x + r.w, r.y + r.h);
        if (foco) glColor4f(0.45f, 0.75f, 1.0f, 1.0f);
        else glColor4f(sobre ? 0.55f : 0.32f, sobre ? 0.60f : 0.36f, sobre ? 0.72f : 0.46f, 1.0f);
        glLineWidth(foco ? 2.0f : 1.0f);
        bordeUI(CeldaUI{ r.x, r.y, r.w, r.h });
        glLineWidth(1.0f);
        const std::string& t = *campo[i];
        const bool secreta = campo[i] == &c.clave;
        const float tam = 17.0f, paso = tam * 0.7f, ty = r.y + (r.h - tam) / 2.0f;
        float fin = r.x + 12.0f;
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        if (secreta) {
            // La contrasena no se ensena: un punto por caracter.
            for (size_t k = 0; k < Utf8::largo(t) && fin + paso < r.x + r.w - 12.0f; ++k, fin += paso)
                rectUI(fin + 2.0f, ty + 5.0f, fin + paso - 3.0f, ty + tam - 5.0f);
        } else {
            const size_t caben = (size_t)((r.w - 30.0f) / paso);
            const std::string ver = Utf8::cola(t, caben);
            renderTextoTal(ver.c_str(), fin, ty, tam);            // tal como se escribe
            fin += (float)Utf8::largo(ver) * paso;
            // La arroba ya se dibuja: el dominio, en gris, si no lo ha puesto.
            if (campo[i] == &c.usuario && !t.empty() && t.find('@') == std::string::npos &&
                fin + 12.0f * paso < r.x + r.w) {
                glColor4f(0.45f, 0.50f, 0.62f, 1.0f);
                renderTextoTal(Cuenta::DOMINIO, fin, ty, tam);
            }
        }
        if (foco && std::fmod(glfwGetTime(), 1.0) < 0.55) {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            rectUI(fin + 1.0f, ty - 1.0f, fin + 3.0f, ty + tam + 1.0f);
        }
    }

    botonDePausa(l.principal, c.hay ? "ENTRAR" : "CREAR CUENTA", 20, l.principal.contiene(mx, my), 0.17f, 0.42f, 0.24f);
    if (!c.hay)
        botonDePausa(l.izq, c.fotoElegida.empty() ? "ELEGIR FOTO" : "CAMBIAR FOTO", 13, l.izq.contiene(mx, my),
                     0.20f, 0.23f, 0.31f);
    else
        botonDePausa(l.izq, "CREAR OTRA CUENTA", 13, l.izq.contiene(mx, my), 0.20f, 0.23f, 0.31f);
    botonDePausa(l.der, "IMPORTAR CUENTA", 13, l.der.contiene(mx, my), 0.20f, 0.23f, 0.31f);
    if (!c.aviso.empty()) {
        if (c.avisoBueno) glColor4f(0.55f, 0.95f, 0.60f, 1.0f);
        else glColor4f(1.0f, 0.48f, 0.42f, 1.0f);
        const float tam = (std::min)(12.0f, (l.panel.w - 30.0f) / ((float)c.aviso.size() * 0.7f));
        textoCentrado(c.aviso, cx, l.panel.y + l.panel.h - 20.0f, tam);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}
static InsigniaCuenta insigniaCuenta(int width, int height) {
    const std::string& nombre = g_cuentaUI.reg.nombre;
    const float ancho = (std::max)((float)Utf8::largo(nombre) * 16.0f * 0.7f, 17.0f * 10.0f * 0.7f);
    InsigniaCuenta i;
    i.r = 24.0f;
    i.x1 = (float)width - 14.0f;
    i.x0 = i.x1 - ancho - 2.0f * i.r - 24.0f;
    i.cx = i.x0 + 8.0f + i.r;
    i.cy = (float)height - 68.0f;
    return i;
}
bool cuentaClicInsignia(float mx, float my, int width, int height) {
    if (!g_cuentaUI.dentro) return false;
    const InsigniaCuenta i = insigniaCuenta(width, height);
    // "CERRAR SESION", encima de la insignia: olvida la sesion recordada y
    // vuelve a pedir la contrasena.
    {
        const float by1 = i.cy - i.r - 10.0f, by0 = by1 - 24.0f;
        if (mx >= i.x1 - 150.0f && mx <= i.x1 && my >= by0 && my <= by1) {
            cuentaOlvidarSesion();
            PantallaCuenta& c = g_cuentaUI;
            c.dentro = false;
            c.clave.clear();
            c.aviso = "SESION CERRADA";
            c.avisoBueno = true;
            c.foco = 1;
            return true;
        }
    }
    if (mx < i.x0 || mx > i.x1 || my < i.cy - i.r - 6.0f || my > i.cy + i.r + 6.0f) return false;
    const std::string f = cuentaElegirArchivo("Imagenes\0*.png;*.jpg;*.jpeg;*.bmp\0", "Foto de tu cuenta");
    if (!f.empty()) { cuentaPonerFoto(f); cuentaGuardar(); }
    return true;
}
void dibujarInsigniaDeCuenta(int width, int height) {
    PantallaCuenta& c = g_cuentaUI;
    if (!c.dentro) return;
    if (!c.fotoMirada) {
        c.fotoMirada = true;
        c.texFoto = 0;
        std::error_code ec;
        if (!c.reg.foto.empty() && g_textureManager) {
            const std::filesystem::path p = std::filesystem::path(c.reg.foto).is_absolute()
                                                ? std::filesystem::path(c.reg.foto) : cuentaRuta(c.reg.foto);
            if (std::filesystem::exists(p, ec)) c.texFoto = g_textureManager->loadItemTextureAbsolute(p.string());
        }
    }
    const InsigniaCuenta i = insigniaCuenta(width, height);
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.03f, 0.04f, 0.07f, 0.72f);
    rectUI(i.x0, i.cy - i.r - 6.0f, i.x1, i.cy + i.r + 6.0f);
    glColor4f(0.30f, 0.36f, 0.50f, 0.9f);
    bordeUI(CeldaUI{ i.x0, i.cy - i.r - 6.0f, i.x1 - i.x0, 2.0f * i.r + 12.0f });
    constexpr int LADOS = 40;
    auto circulo = [&](float r, bool conTextura) {
        glBegin(GL_TRIANGLE_FAN);
        if (conTextura) glTexCoord2f(0.5f, 0.5f);
        glVertex2f(i.cx, i.cy);
        for (int k = 0; k <= LADOS; ++k) {
            const float a = (float)k / LADOS * 6.2831853f, dx = cosf(a), dy = sinf(a);
            if (conTextura) glTexCoord2f(0.5f + 0.5f * dx, 0.5f - 0.5f * dy);
            glVertex2f(i.cx + dx * r, i.cy + dy * r);
        }
        glEnd();
    };
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    circulo(i.r + 2.0f, false);                       // el aro
    if (c.texFoto) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, c.texFoto);
        circulo(i.r, true);
        glDisable(GL_TEXTURE_2D);
    } else {
        // Sin foto: un color que sale de la cuenta y su inicial.
        unsigned h = 2166136261u;
        for (char ch : c.reg.cuenta) h = (h ^ (unsigned char)ch) * 16777619u;
        glColor4f(0.25f + 0.45f * ((h & 255) / 255.0f), 0.25f + 0.45f * ((h >> 8 & 255) / 255.0f),
                  0.30f + 0.45f * ((h >> 16 & 255) / 255.0f), 1.0f);
        circulo(i.r, false);
        // La inicial: el primer caracter ENTERO (puede ser una vocal con acento).
        size_t fin1 = 0;
        if (!c.reg.nombre.empty()) Utf8::leer(c.reg.nombre, fin1);
        const std::string inicial = c.reg.nombre.empty() ? std::string("?") : c.reg.nombre.substr(0, fin1);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderTextoTal(inicial.c_str(), i.cx - 24.0f * 0.35f, i.cy - 12.0f, 24);
    }
    const float tx = i.cx + i.r + 12.0f;
    glColor4f(0.0f, 0.0f, 0.0f, 0.8f);
    renderTextoTal(c.reg.nombre.c_str(), tx + 1.0f, i.cy - 17.0f, 16);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    renderTextoTal(c.reg.nombre.c_str(), tx, i.cy - 18.0f, 16);
    glColor4f(0.55f, 0.95f, 0.60f, 1.0f);
    renderText("CUENTA REGISTRADA", tx, i.cy + 5.0f, 10);
    // El boton de cerrar sesion (ver cuentaClicInsignia).
    {
        const float by1 = i.cy - i.r - 10.0f, by0 = by1 - 24.0f, bx0 = i.x1 - 150.0f;
        double rx = 0, ry = 0;
        if (GLFWwindow* w = glfwGetCurrentContext()) glfwGetCursorPos(w, &rx, &ry);
        const bool encima = rx >= bx0 && rx <= i.x1 && ry >= by0 && ry <= by1;
        glColor4f(encima ? 0.45f : 0.10f, encima ? 0.12f : 0.06f, encima ? 0.12f : 0.08f, 0.80f);
        rectUI(bx0, by0, i.x1, by1);
        glColor4f(0.60f, 0.30f, 0.30f, 0.9f);
        bordeUI(CeldaUI{ bx0, by0, i.x1 - bx0, by1 - by0 });
        glColor4f(1.0f, 0.88f, 0.88f, 1.0f);
        renderText("CERRAR SESION", bx0 + 18.0f, by0 + 7.0f, 10);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}
void renderMainMenu(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window) {
    // Recalcular posiciones de botones según el tamaño actual de la ventana
    initMainMenuButtons(state, screenWidth, screenHeight);

    // CONFIGURACIÓN CRÍTICA DE OPENGL PARA UI
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);  // CRÍTICO: Deshabilitar culling para UI 2D
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, screenWidth, screenHeight, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    // El fondo: el atardecer de bloques (ver fondoDelMenuPrincipal).
    const float tMenu = (float)glfwGetTime();
    static float tMenuAntes = tMenu;
    const float dtMenu = (std::max)(0.0f, (std::min)(0.1f, tMenu - tMenuAntes));
    tMenuAntes = tMenu;
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    fondoDelMenuPrincipal(screenWidth, screenHeight, tMenu, dtMenu);

    // ⭐ SIN CUENTA ABIERTA, EL MENU ES SOLO EL FORMULARIO (sobre su fondo). No
    // se dibujan los botones ni se atienden: no hay camino a los mundos.
    if (!g_cuentaUI.dentro) {
        int ww = screenWidth, wh = screenHeight;
        glfwGetWindowSize(window, &ww, &wh);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, ww, wh, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        tituloDelMenuPrincipal(ww, wh, tMenu);
        dibujarCuenta(window, ww, wh);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        return;
    }
    if (g_subMenuPrincipal != 0) {
        // Con Opciones encima, mas oscuro: que se lea.
        glColor4f(0.0f, 0.0f, 0.0f, 0.55f);
        rectUI(0.0f, 0.0f, (float)screenWidth, (float)screenHeight);
    }

    // ⭐ OPCIONES O AVATAR ABIERTOS DESDE AQUI: se dibujan sobre el fondo y
    // nada mas. Al pulsar VOLVER ellas ponen PAUSE_MENU_MAIN y se cierra.
    if (g_subMenuPrincipal == 1 && state->pauseMenuState != PAUSE_MENU_GRAPHICS) g_subMenuPrincipal = 0;
    if (g_subMenuPrincipal == 2 && state->pauseMenuState != PAUSE_MENU_SENSITIVITY) g_subMenuPrincipal = 0;
    if (g_subMenuPrincipal != 0) {
        double mx = 0.0, my = 0.0;
        glfwGetCursorPos(window, &mx, &my);
        int ww = screenWidth, wh = screenHeight;
        glfwGetWindowSize(window, &ww, &wh);
        // Esas pantallas piensan en coordenadas de ventana, como el raton.
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glOrtho(0, ww, wh, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW);
        if (g_subMenuPrincipal == 1) renderOpciones(ww, wh, (float)mx, (float)my);
        else renderAvatar(window, ww, wh, (float)mx, (float)my);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        return;
    }
    tituloDelMenuPrincipal(screenWidth, screenHeight, tMenu);

    // Los botones: la misma tecla de bloque del menu de pausa (botonDePausa),
    // mas grande. Cada uno con su color: verde jugar, azul opciones, rojo salir.
    double mouseX, mouseY;
    glfwGetCursorPos(window, &mouseX, &mouseY);
    auto boton = [&](const Button& b, const char* rotulo, float cr, float cg, float cb) {
        const MenuPausa::Rect r{ b.x, b.y, b.width, b.height };
        botonDePausa(r, rotulo, (std::min)(24.0f, b.height * 0.42f), b.contains((float)mouseX, (float)mouseY), cr, cg, cb);
    };
    boton(state->btnMundosSolitarios, "MUNDOS SOLITARIOS", 0.17f, 0.40f, 0.22f);
    boton(state->btnOpciones, "OPCIONES", 0.17f, 0.27f, 0.47f);
    if (AVATAR_ACTIVO) boton(state->btnAvatar, "AVATAR", 0.50f, 0.33f, 0.13f);
    boton(state->btnSalir, "SALIR", 0.47f, 0.16f, 0.16f);

    // Versión del juego en la esquina inferior derecha. Sale de git vía
    // Version.h (generado en cada build): antes era un literal fijo "v1.0.0"
    // y no había forma de saber qué binario estaba corriendo.
    {
        const std::string v = versionDelJuego();
        const float lv = 13.0f, xv = screenWidth - v.size() * lv * 0.7f - 14.0f, yv = screenHeight - lv - 12.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
        renderText(v.c_str(), xv + 1.0f, yv + 1.0f, lv);
        glColor4f(0.86f, 0.84f, 0.78f, 0.75f);
        renderText(v.c_str(), xv, yv, lv);
    }
    dibujarInsigniaDeCuenta(screenWidth, screenHeight);

    // Restaurar matrices
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    // Restaurar estados para renderizado 3D
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// Función para borrar un mundo (ULTRA MEJORADO - NUNCA FALLA)
bool deleteWorld(GameState* state, int worldIndex) {
    // ========================================================================
    // BORRAR UN MUNDO
    // ========================================================================
    // Un mundo debe poder borrarse SIEMPRE, tenga 1 KB o 500 MB, sin colgar
    // el juego ni crashear.
    //
    // POR QUE FALLABA ANTES:
    //   1. No se cerraba el WorldSaveManager. Sus dos hilos de guardado
    //      seguian vivos con los ficheros de region ABIERTOS, y Windows no
    //      deja borrar un fichero abierto: remove_all fallaba con
    //      ERROR_SHARING_VIOLATION (codigo 32), asi que no habia forma de
    //      borrar el mundo en el que acababas de jugar.
    //   2. Se intentaba compensar con 15 reintentos y esperas crecientes
    //      (400 ms, 800 ms, 1200 ms...) que sumaban ~48 s CONGELANDO el
    //      juego, y aun asi fallaban: esperar no cierra un fichero abierto.
    //   3. Antes de borrar se recorria el mundo entero para calcular su
    //      tamano en MB. En un mundo grande son decenas de miles de ficheros
    //      escaneados solo para imprimir una cifra.
    //
    // AHORA: se cierra el mundo (que suelta los handles) y se borra. Sin
    // esperas magicas: si el primer intento funciona, es instantaneo.
    try {
        if (!state) {
            std::cerr << "Error: state es NULL" << std::endl;
            return false;
        }
        if (worldIndex < 0 || worldIndex >= (int)state->savedWorlds.size()) {
            std::cerr << "Error: indice de mundo invalido (" << worldIndex << ")" << std::endl;
            return false;
        }

        // Copiar los datos ANTES de tocar nada: al reescanear la lista, una
        // referencia al elemento dejaria de ser valida.
        const std::string worldPath = state->savedWorlds[worldIndex].folderPath;
        const std::string worldName = state->savedWorlds[worldIndex].name;

        if (worldPath.empty()) {
            std::cerr << "Error: ruta de mundo vacia" << std::endl;
            return false;
        }

        std::cout << "\n=== BORRANDO MUNDO: " << worldName << " ===" << std::endl;
        std::cout << "Ruta: " << worldPath << std::endl;

        // --------------------------------------------------------------------
        // PASO 1: SOLTAR EL MUNDO (la parte que faltaba)
        // --------------------------------------------------------------------
        try {
            std::error_code sameEc;
            const std::string abierto = state->world.getWorldPath();
            const bool esElAbierto =
                (state->currentWorldName == carpetaDe(state->savedWorlds[worldIndex])) ||
                (!abierto.empty() &&
                 std::filesystem::exists(abierto, sameEc) &&
                 std::filesystem::exists(worldPath, sameEc) &&
                 std::filesystem::equivalent(abierto, worldPath, sameEc) && !sameEc);

            if (esElAbierto) {
                std::cout << "Cerrando el mundo abierto (se descartan cambios)..." << std::endl;
                state->currentWorldName = "";
                // descartarCambios=true: guardar aqui seria absurdo (el mundo
                // se borra a continuacion) y ademas recrearia los ficheros.
                state->world.closeWorld(true);
                std::cout << "Mundo cerrado: handles liberados." << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "Aviso al cerrar el mundo: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "Aviso desconocido al cerrar el mundo" << std::endl;
        }

        // --------------------------------------------------------------------
        // PASO 2: BORRAR
        // --------------------------------------------------------------------
        std::error_code ec;
        if (!std::filesystem::exists(worldPath, ec)) {
            std::cout << "La carpeta ya no existe; nada que borrar." << std::endl;
        } else {
            bool borrado = false;

            // Hasta 3 intentos. El primero deberia bastar; los otros dos
            // cubren que el antivirus o el indexador de Windows tenga un
            // fichero abierto un instante.
            for (int intento = 1; intento <= 3 && !borrado; ++intento) {
                ec.clear();
                std::filesystem::remove_all(worldPath, ec);

                std::error_code existsEc;
                if (!ec || !std::filesystem::exists(worldPath, existsEc)) {
                    borrado = true;
                    break;
                }

                std::cerr << "Intento " << intento << " fallido: "
                          << ec.message() << " (codigo " << ec.value() << ")"
                          << std::endl;

                if (intento < 3) {
                    // Quitar el atributo de solo-lectura, la otra causa
                    // habitual de "acceso denegado", y reintentar.
                    std::error_code permEc;
                    auto it = std::filesystem::recursive_directory_iterator(
                        worldPath,
                        std::filesystem::directory_options::skip_permission_denied,
                        permEc);
                    const auto end = std::filesystem::recursive_directory_iterator();
                    for (; !permEc && it != end; ++it) {
                        std::error_code e2;
                        std::filesystem::permissions(it->path(),
                            std::filesystem::perms::owner_write,
                            std::filesystem::perm_options::add, e2);
                    }
                    #ifdef _WIN32
                    Sleep(150);
                    #endif
                }
            }

            if (!borrado) {
                // Ultimo recurso: apartar la carpeta. Aunque un fichero siga
                // bloqueado, el mundo DESAPARECE de la lista y se puede crear
                // otro con el mismo nombre; los restos se limpian al arrancar.
                // Windows tampoco deja RENOMBRAR una carpeta que contiene un
                // fichero abierto, asi que primero se vacia todo lo que si se
                // pueda borrar: asi el mundo queda inservible (sin level.dat
                // ni regiones) aunque quede un fichero suelto atascado.
                std::error_code vaciarEc;
                auto it = std::filesystem::recursive_directory_iterator(
                    worldPath,
                    std::filesystem::directory_options::skip_permission_denied,
                    vaciarEc);
                const auto endIt = std::filesystem::recursive_directory_iterator();
                std::vector<std::filesystem::path> aBorrar;
                for (; !vaciarEc && it != endIt; ++it) aBorrar.push_back(it->path());
                // De mas profundo a mas superficial, para vaciar los directorios.
                for (auto rit = aBorrar.rbegin(); rit != aBorrar.rend(); ++rit) {
                    std::error_code delEc;
                    std::filesystem::remove(*rit, delEc);
                }

                std::error_code mvEc;
                const std::filesystem::path base(worldPath);
                const std::filesystem::path papelera =
                    base.parent_path() / (base.filename().string() + ".borrado");

                std::filesystem::remove_all(papelera, mvEc);
                mvEc.clear();
                std::filesystem::rename(base, papelera, mvEc);

                // Si ni renombrar funciona, al menos la carpeta quedo vacia:
                // el mundo ya no es cargable y scanSavedWorlds lo descarta.
                if (mvEc) {
                    std::error_code rmEc;
                    std::filesystem::remove_all(base, rmEc);
                    if (!std::filesystem::exists(base, rmEc)) mvEc.clear();
                }

                if (!mvEc) {
                    std::cout << "Carpeta apartada como .borrado "
                                 "(se limpiara al reiniciar)." << std::endl;
                    borrado = true;
                } else {
                    std::cerr << "No se pudo borrar ni apartar el mundo: "
                              << mvEc.message() << std::endl;
                }
            }

            if (borrado) {
                std::cout << "Mundo borrado." << std::endl;
            }
        }

        // --------------------------------------------------------------------
        // PASO 3: ACTUALIZAR LA LISTA
        // --------------------------------------------------------------------
        scanSavedWorlds(state);
        state->selectedWorldIndex = -1;
        state->confirmingDelete = false;
        state->isEditingWorldName = false;

        // Exito = el mundo ya no es cargable. Normalmente la carpeta ha
        // desaparecido; si algun fichero seguia bloqueado por el sistema, basta
        // con que no queden datos utiles (sin level.dat ni regiones,
        // scanSavedWorlds ya lo descarta y el jugador no lo ve).
        std::error_code finalEc;
        if (!std::filesystem::exists(worldPath, finalEc)) return true;

        const std::filesystem::path base(worldPath);
        const bool quedanDatos =
            std::filesystem::exists(base / "level.dat", finalEc) ||
            std::filesystem::exists(base / "regions",  finalEc) ||
            std::filesystem::exists(base / "chunks",   finalEc);
        return !quedanDatos;

    } catch (const std::exception& e) {
        std::cerr << "Error al borrar mundo: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "Error desconocido al borrar mundo" << std::endl;
    }

    // Pase lo que pase, dejar la interfaz en un estado coherente.
    try {
        scanSavedWorlds(state);
        state->selectedWorldIndex = -1;
        state->confirmingDelete = false;
        state->isEditingWorldName = false;
    } catch (...) {}

    return false;
}

// Función para crear respaldo de un mundo (MEJORADO)
bool backupWorld(GameState* state, int worldIndex) {
    if (worldIndex < 0 || worldIndex >= (int)state->savedWorlds.size()) {
        std::cerr << "Error: Indice de mundo invalido" << std::endl;
        return false;
    }

    std::string worldPath = state->savedWorlds[worldIndex].folderPath;
    std::string worldName = state->savedWorlds[worldIndex].name;

    std::cout << "\n=== CREANDO RESPALDO ===" << std::endl;
    std::cout << "Mundo: " << worldName << std::endl;

    // Crear nombre de respaldo con timestamp
    time_t now = time(0);
    tm* ltm = localtime(&now);
    char timestamp[50];
    sprintf(timestamp, "%04d%02d%02d_%02d%02d%02d",
            1900 + ltm->tm_year, 1 + ltm->tm_mon, ltm->tm_mday,
            ltm->tm_hour, ltm->tm_min, ltm->tm_sec);

    std::string backupName = worldName + "_backup_" + timestamp;
    std::string backupPath = "saves/" + backupName;

    std::cout << "Respaldo: " << backupName << std::endl;

    try {
        // Verificar que el mundo original existe
        if (!std::filesystem::exists(worldPath)) {
            std::cerr << "Error: El mundo no existe" << std::endl;
            return false;
        }

        // Verificar que no existe ya un backup con el mismo nombre
        if (std::filesystem::exists(backupPath)) {
            std::cerr << "Error: Ya existe un respaldo con ese nombre" << std::endl;
            return false;
        }

        // Calcular tamaño total
        uintmax_t totalSize = 0;
        int fileCount = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(worldPath)) {
            if (entry.is_regular_file()) {
                totalSize += entry.file_size();
                fileCount++;
            }
        }

        std::cout << "Archivos a copiar: " << fileCount << std::endl;
        std::cout << "Tamaño total: " << (totalSize / 1024.0f / 1024.0f) << " MB" << std::endl;
        std::cout << "Copiando archivos..." << std::endl;

        // Copiar recursivamente
        std::filesystem::copy(worldPath, backupPath,
            std::filesystem::copy_options::recursive |
            std::filesystem::copy_options::overwrite_existing);

        std::cout << "Respaldo creado exitosamente!" << std::endl;
        std::cout << "========================" << std::endl;

        // Recargar la lista de mundos para mostrar el respaldo
        scanSavedWorlds(state);
        return true;

    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << "Error filesystem al crear respaldo: " << e.what() << std::endl;
        std::cerr << "Path1: " << e.path1() << std::endl;
        if (!e.path2().empty()) {
            std::cerr << "Path2: " << e.path2() << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error general al crear respaldo: " << e.what() << std::endl;
    }
    return false;
}

// Función para renombrar un mundo (MEJORADO)
bool renameWorld(GameState* state, int worldIndex, const std::string& newName) {
    if (worldIndex < 0 || worldIndex >= (int)state->savedWorlds.size()) {
        std::cerr << "Error: Indice de mundo invalido" << std::endl;
        return false;
    }

    // ⭐ RENOMBRAR YA NO MUEVE LA CARPETA (ver WorldName::limpiarTitulo).
    //
    // Antes se movia la carpeta, de saves/viejo a saves/nuevo. Fallaba si
    // existia otra carpeta con ese nombre, si solo cambiaban las mayusculas,
    // si el nombre no valia como carpeta de Windows y, con el mundo abierto,
    // siempre: sus archivos estan en uso. Y el fallo solo salia en la consola.
    //
    // Ahora el nombre que se ve es el `LevelName` de level.dat y nada mas: se
    // cambia esa linea (sin tocar la semilla, las fechas ni el tiempo jugado),
    // se cambia en la lista que ya esta en memoria, y si es el mundo abierto,
    // tambien en la partida. No hay nada que mover ni que reescanear, asi que
    // no hay nada que pueda quedar a medias.
    const std::string titulo = WorldName::limpiarTitulo(newName);
    if (titulo.empty()) return false;

    WorldInfo& w = state->savedWorlds[worldIndex];
    std::error_code ec;
    if (!std::filesystem::is_directory(w.folderPath, ec)) {
        std::cerr << "Error: la carpeta del mundo no existe: " << w.folderPath << std::endl;
        return false;
    }
    const std::string anterior = w.name;
    w.name = titulo;
    bool escrito = renombrarEnLevelDat(w.folderPath, titulo);
    if (!escrito) {
        // Un mundo sin level.dat (muy antiguo): se le crea con lo que se sabe de el.
        saveLevelDat(w.folderPath, w, 0.0f);
        escrito = std::filesystem::exists(std::filesystem::path(w.folderPath) / "level.dat", ec);
    }
    if (!escrito) {
        w.name = anterior;
        return false;
    }
    if (carpetaDe(w) == state->currentWorldName) state->currentWorldTitle = titulo;
    std::cout << "Mundo renombrado: '" << anterior << "' -> '" << titulo << "' (carpeta " << carpetaDe(w)
              << ", sin mover)" << std::endl;
    return true;
}

// El mundo abierto, en la lista de mundos guardados (-1 si no esta).
int indiceDelMundoAbierto(GameState* state) {
    if (!state || state->currentWorldName.empty()) return -1;
    for (int vuelta = 0; vuelta < 2; ++vuelta) {
        for (size_t i = 0; i < state->savedWorlds.size(); ++i)
            if (carpetaDe(state->savedWorlds[i]) == state->currentWorldName) return (int)i;
        if (vuelta == 0) scanSavedWorlds(state);      // la lista puede estar sin leer
    }
    return -1;
}

void cancelarNombreEditado(GameState* state) {
    state->isEditingWorldName = false;
    state->renombrandoEnPausa = false;
    state->editingWorldNewName.clear();
    state->avisoNombre.clear();
}

// Guardar el nombre que se esta escribiendo. Si no se puede, el cuadro sigue
// abierto con el motivo en `avisoNombre`; si se puede, se cierra.
bool confirmarNombreEditado(GameState* state, int worldIndex) {
    const std::string titulo = WorldName::limpiarTitulo(state->editingWorldNewName);
    if (worldIndex < 0 || worldIndex >= (int)state->savedWorlds.size()) {
        state->avisoNombre = "NO SE ENCUENTRA EL MUNDO";
        return false;
    }
    if (titulo.empty()) {
        state->avisoNombre = "EL NOMBRE NO PUEDE ESTAR VACIO";
        return false;
    }
    // El mismo nombre de antes: no hay nada que escribir, y no es un error.
    if (titulo != state->savedWorlds[worldIndex].name && !renameWorld(state, worldIndex, titulo)) {
        state->avisoNombre = "NO SE PUDO GUARDAR EL NOMBRE";
        return false;
    }
    cancelarNombreEditado(state);       // cierra el cuadro
    return true;
}

// Renderizar selección de mundos
void renderWorldSelect(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window) {
    // Recalcular posiciones de botones según el tamaño actual de la ventana
    initWorldSelectButtons(state, screenWidth, screenHeight);

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);  // CRÍTICO: Deshabilitar culling para UI 2D
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    // Usar coordenadas de píxeles
    glOrtho(0, screenWidth, screenHeight, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // ========================================================================
    // ⭐ EL SELECTOR DE MUNDOS, REDISENADO
    // ========================================================================
    // PEDIDO: "anade un mejor diseno al selector de mundos en su menu".
    //
    // Antes: un degradado azul, botones grises de 600 x 60 con tres lineas de
    // datos encimadas (iban cada 15 px con letra de 20) y cuatro botones de
    // colores sin relacion. Ahora: fondo oscuro con un panel, una TARJETA por
    // mundo (miniatura del color de su semilla, nombre, datos en letra chica
    // y la insignia de su modo) y botones con un mismo estilo.
    // Los botones siguen donde los pone initWorldSelectButtons: los clics no
    // cambian.
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    double mouseX, mouseY;
    glfwGetCursorPos(window, &mouseX, &mouseY);

    const float W = (float)screenWidth, H = (float)screenHeight;
    auto caja = [](float x, float y, float w, float h) {
        glBegin(GL_QUADS);
        glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
    };
    auto cajaV = [](float x, float y, float w, float h, float r0, float g0, float b0, float a0,
                    float r1, float g1, float b1, float a1) {
        glBegin(GL_QUADS);
        glColor4f(r0, g0, b0, a0); glVertex2f(x, y); glVertex2f(x + w, y);
        glColor4f(r1, g1, b1, a1); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
    };
    auto marco = [](float x, float y, float w, float h, float grosor) {
        glLineWidth(grosor);
        glBegin(GL_LINE_LOOP);
        glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
        glLineWidth(1.0f);
    };
    auto anchoTxt = [](const std::string& s, float size) {
        size_t n = 0;
        for (size_t i = 0; i < s.size();) { Utf8::leer(s, i); ++n; }
        return (float)n * size * 0.7f;
    };
    auto textoC = [&](const std::string& s, float cx, float y, float size) {
        renderText(s.c_str(), cx - anchoTxt(s, size) * 0.5f, y, size);
    };
    // Un boton del menu: sombra, cuerpo en degradado, filo claro arriba y texto centrado.
    auto boton = [&](const Button& bt, float r, float g, float b, const char* texto, bool fuerte) {
        const bool hover = bt.contains((float)mouseX, (float)mouseY);
        const float k = hover ? 1.25f : 1.0f;
        glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
        caja(bt.x + 3, bt.y + 4, bt.width, bt.height);
        cajaV(bt.x, bt.y, bt.width, bt.height, r * k, g * k, b * k, 1.0f, r * k * 0.62f, g * k * 0.62f, b * k * 0.62f, 1.0f);
        glColor4f(1.0f, 1.0f, 1.0f, hover ? 0.35f : 0.18f);
        caja(bt.x + 1, bt.y + 1, bt.width - 2, 2);
        if (fuerte) glColor4f(1.0f, 0.86f, 0.35f, 1.0f); else glColor4f(0.0f, 0.0f, 0.0f, 0.65f);
        marco(bt.x, bt.y, bt.width, bt.height, fuerte ? 3.0f : 2.0f);
        glColor4f(0.0f, 0.0f, 0.0f, 0.6f);
        textoC(texto, bt.x + bt.width * 0.5f + 1.5f, bt.y + bt.height * 0.5f - 6.5f, 16.0f);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        textoC(texto, bt.x + bt.width * 0.5f, bt.y + bt.height * 0.5f - 8.0f, 16.0f);
    };

    // ---- Fondo: EL MISMO PAISAJE VIVO DEL MENU PRINCIPAL (2026-12-05) ----
    // PEDIDO: "mejora el diseno del apartado de Selector de mundos". Antes era
    // un degradado plano: al pasar del menu al selector el mundo se apagaba de
    // golpe. Ahora sigue el mismo atardecer de bloques, con un velo oscuro para
    // que las tarjetas se lean, y la transicion entre pantallas es continua.
    {
        const float tSel = (float)glfwGetTime();
        static float tSelAntes = tSel;
        const float dtSel = (std::max)(0.0f, (std::min)(0.1f, tSel - tSelAntes));
        tSelAntes = tSel;
        fondoDelMenuPrincipal(screenWidth, screenHeight, tSel, dtSel);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        cajaV(0, 0, W, H, 0.03f, 0.06f, 0.07f, 0.62f, 0.01f, 0.02f, 0.03f, 0.86f);
        cajaV(0, 0, W, 104, 0.06f, 0.16f, 0.15f, 0.85f, 0.06f, 0.16f, 0.15f, 0.0f);
    }

    // ---- Titulo ----
    glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
    textoC("SELECCIONAR MUNDO", W * 0.5f + 2.0f, 34.0f, 30.0f);
    glColor4f(1.0f, 0.93f, 0.72f, 1.0f);
    textoC("SELECCIONAR MUNDO", W * 0.5f, 32.0f, 30.0f);
    glColor4f(1.0f, 0.78f, 0.22f, 1.0f);
    caja(W * 0.5f - 150.0f, 72.0f, 300.0f, 3.0f);
    {
        const size_t n = state->savedWorlds.size();
        const std::string cuantos = n == 0 ? "SIN MUNDOS" : (std::to_string(n) + (n == 1 ? " MUNDO" : " MUNDOS"));
        glColor4f(0.62f, 0.72f, 0.70f, 1.0f);
        textoC(cuantos, W * 0.5f, 84.0f, 13.0f);
    }

    // ---- El panel de la lista ----
    {
        const float pw = (std::min)(800.0f, W - 40.0f), px = W * 0.5f - pw * 0.5f;
        const float py = 112.0f, ph = (H - 198.0f) - py;
        glColor4f(0.0f, 0.0f, 0.0f, 0.34f);
        caja(px, py, pw, ph);
        glColor4f(1.0f, 1.0f, 1.0f, 0.07f);
        marco(px, py, pw, ph, 1.0f);
    }

    if (state->savedWorlds.empty()) {
        glColor4f(0.85f, 0.88f, 0.86f, 1.0f);
        textoC("NO HAY MUNDOS GUARDADOS", W * 0.5f, H * 0.5f - 90.0f, 20.0f);
        glColor4f(0.58f, 0.66f, 0.64f, 1.0f);
        textoC("CREA UNO NUEVO PARA EMPEZAR", W * 0.5f, H * 0.5f - 58.0f, 14.0f);
        state->selectedWorldIndex = -1;
        state->confirmingDelete = false;
    } else {
        for (size_t i = 0; i < state->worldButtons.size() && i < state->savedWorlds.size(); i++) {
            const auto& btn = state->worldButtons[i];
            const WorldInfo& world = state->savedWorlds[i];
            const bool hover = btn.contains((float)mouseX, (float)mouseY);
            const bool selected = (state->selectedWorldIndex == (int)i);
            const bool compacta = btn.height < 60.0f;       // muchos mundos: una sola linea
            const bool creativo = world.gameMode != 0;

            // Sombra y cuerpo.
            glColor4f(0.0f, 0.0f, 0.0f, 0.45f);
            caja(btn.x + 3, btn.y + 4, btn.width, btn.height);
            if (selected)   cajaV(btn.x, btn.y, btn.width, btn.height, 0.20f, 0.30f, 0.30f, 1.0f, 0.12f, 0.19f, 0.20f, 1.0f);
            else if (hover) cajaV(btn.x, btn.y, btn.width, btn.height, 0.19f, 0.22f, 0.23f, 1.0f, 0.12f, 0.14f, 0.15f, 1.0f);
            else            cajaV(btn.x, btn.y, btn.width, btn.height, 0.13f, 0.15f, 0.16f, 1.0f, 0.09f, 0.10f, 0.11f, 1.0f);
            glColor4f(1.0f, 1.0f, 1.0f, selected ? 0.20f : 0.08f);
            caja(btn.x + 1, btn.y + 1, btn.width - 2, 1);
            if (selected) { glColor4f(1.0f, 0.80f, 0.25f, 1.0f); marco(btn.x, btn.y, btn.width, btn.height, 2.5f); }
            else          { glColor4f(0.0f, 0.0f, 0.0f, 0.7f);   marco(btn.x, btn.y, btn.width, btn.height, 1.5f); }
            // La franja del lado: dorada el elegido, del color del modo los demas.
            if (selected) glColor4f(1.0f, 0.80f, 0.25f, 1.0f);
            else if (creativo) glColor4f(0.35f, 0.62f, 0.95f, 0.9f);
            else glColor4f(0.40f, 0.78f, 0.42f, 0.9f);
            caja(btn.x, btn.y, 5, btn.height);

            // La miniatura: un paisaje pequeno con los colores de su semilla.
            const float m = btn.height - 16.0f, mx = btn.x + 16.0f, my = btn.y + 8.0f;
            {
                const uint32_t s = (uint32_t)world.seed * 2654435761u;
                const float tono = (float)(s & 255u) / 255.0f, tono2 = (float)((s >> 8) & 255u) / 255.0f;
                cajaV(mx, my, m, m * 0.58f, 0.30f + 0.25f * tono2, 0.55f + 0.20f * tono, 0.85f, 1.0f,
                      0.62f + 0.25f * tono2, 0.80f, 0.90f, 1.0f);
                const float lomo = m * (0.50f + 0.14f * tono);
                cajaV(mx, my + lomo, m, m - lomo, 0.25f + 0.30f * tono, 0.55f - 0.15f * tono2, 0.22f, 1.0f,
                      0.30f + 0.20f * tono, 0.24f, 0.14f, 1.0f);
                glColor4f(1.0f, 0.95f, 0.70f, 0.95f);
                caja(mx + m * (0.18f + 0.55f * tono2), my + m * 0.12f, m * 0.16f, m * 0.16f);     // el sol
                glColor4f(0.0f, 0.0f, 0.0f, 0.8f);
                marco(mx, my, m, m, 1.5f);
            }

            const float tx = mx + m + 16.0f;
            // La insignia del modo, a la derecha.
            const char* modo = creativo ? "CREATIVO" : "SUPERVIVENCIA";
            const float bw = anchoTxt(modo, 12.0f) + 18.0f, bx = btn.x + btn.width - bw - 14.0f;
            const float byI = compacta ? btn.y + btn.height * 0.5f - 10.0f : btn.y + 12.0f;
            if (creativo) glColor4f(0.16f, 0.34f, 0.58f, 1.0f); else glColor4f(0.16f, 0.42f, 0.20f, 1.0f);
            caja(bx, byI, bw, 20.0f);
            if (creativo) glColor4f(0.45f, 0.72f, 1.0f, 1.0f); else glColor4f(0.50f, 0.90f, 0.52f, 1.0f);
            marco(bx, byI, bw, 20.0f, 1.0f);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderText(modo, bx + 9.0f, byI + 4.0f, 12.0f);

            // El nombre, tal como se escribio.
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderTextoTalConSombra(world.name.c_str(), tx, compacta ? btn.y + btn.height * 0.5f - 10.0f : btn.y + 11.0f);
            if (!compacta) {
                glColor4f(0.66f, 0.74f, 0.72f, 1.0f);
                const std::string l1 = "JUGADO " + formatPlaytime(world.totalPlaytime) + "   TAMANO " +
                                       formatFileSize(world.worldSizeBytes);
                renderText(l1.c_str(), tx, btn.y + 38.0f, 12.0f);
                glColor4f(0.48f, 0.55f, 0.54f, 1.0f);
                const std::string l2 = "ULTIMA VEZ " + formatTimestamp(world.lastPlayed) + "   SEMILLA " +
                                       std::to_string(world.seed);
                renderText(l2.c_str(), tx, btn.y + 55.0f, 12.0f);
                // El elegido respira: un brillo suave que dice "este es".
                if (selected) {
                    const float pulso = 0.10f + 0.08f * std::sin((float)glfwGetTime() * 3.0f);
                    glColor4f(1.0f, 0.85f, 0.40f, pulso);
                    caja(btn.x + 5, btn.y, btn.width - 5, btn.height);
                }
            }
        }
    }

    // ---- Los botones de lo que se hace con el mundo elegido ----
    if (state->selectedWorldIndex >= 0 && state->selectedWorldIndex < (int)state->savedWorlds.size()) {
        boton(state->btnJugarMundo, 0.24f, 0.66f, 0.28f, "JUGAR", true);
        boton(state->btnEditarMundo, 0.30f, 0.34f, 0.38f, "RENOMBRAR", false);
        boton(state->btnRespaldoMundo, 0.22f, 0.42f, 0.62f, "RESPALDAR", false);
        if (state->confirmingDelete) boton(state->btnBorrarMundo, 0.95f, 0.12f, 0.10f, "CONFIRMAR BORRADO", true);
        else boton(state->btnBorrarMundo, 0.62f, 0.16f, 0.14f, "BORRAR", false);
    } else if (!state->savedWorlds.empty()) {
        glColor4f(0.58f, 0.66f, 0.64f, 1.0f);
        textoC("ELIGE UN MUNDO DE LA LISTA", W * 0.5f, state->btnJugarMundo.y + 17.0f, 14.0f);
    }
    if (!state->savedWorlds.empty()) {
        glColor4f(0.50f, 0.58f, 0.56f, 0.9f);
        textoC("CLIC PARA ELEGIR  -  OTRO CLIC PARA JUGAR", W * 0.5f, H - 30.0f, 12.0f);
    }
    boton(state->btnCrearMundo, 0.72f, 0.52f, 0.14f, "CREAR NUEVO MUNDO", state->savedWorlds.empty());
    boton(state->btnVolverMenu, 0.26f, 0.28f, 0.30f, "VOLVER", false);
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    // === OVERLAY DE EDICIÓN DE NOMBRE ===
    if (state->isEditingWorldName && state->selectedWorldIndex >= 0 && state->selectedWorldIndex < (int)state->savedWorlds.size()) {
        // Overlay semi-transparente sobre toda la pantalla
        glColor4f(0.0f, 0.0f, 0.0f, 0.7f);
        glBegin(GL_QUADS);
        glVertex2f(0, 0);
        glVertex2f(screenWidth, 0);
        glVertex2f(screenWidth, screenHeight);
        glVertex2f(0, screenHeight);
        glEnd();

        // Modal box centrado
        float modalWidth = 500;
        float modalHeight = 280;
        float modalX = screenWidth/2.0f - modalWidth/2;
        float modalY = screenHeight/2.0f - modalHeight/2;

        // Sombra del modal
        glColor4f(0.0f, 0.0f, 0.0f, 0.5f);
        glBegin(GL_QUADS);
        glVertex2f(modalX + 5, modalY + 5);
        glVertex2f(modalX + modalWidth + 5, modalY + 5);
        glVertex2f(modalX + modalWidth + 5, modalY + modalHeight + 5);
        glVertex2f(modalX + 5, modalY + modalHeight + 5);
        glEnd();

        // Fondo del modal
        glColor4f(0.25f, 0.3f, 0.35f, 1.0f);
        glBegin(GL_QUADS);
        glVertex2f(modalX, modalY);
        glVertex2f(modalX + modalWidth, modalY);
        glVertex2f(modalX + modalWidth, modalY + modalHeight);
        glVertex2f(modalX, modalY + modalHeight);
        glEnd();

        // Borde del modal
        glColor4f(0.5f, 0.6f, 0.7f, 1.0f);
        glLineWidth(3);
        glBegin(GL_LINE_LOOP);
        glVertex2f(modalX, modalY);
        glVertex2f(modalX + modalWidth, modalY);
        glVertex2f(modalX + modalWidth, modalY + modalHeight);
        glVertex2f(modalX, modalY + modalHeight);
        glEnd();
        glLineWidth(1);

        // Título del modal
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderText("EDITAR NOMBRE DEL MUNDO", modalX + 90, modalY + 20, screenWidth, screenHeight);

        // Línea separadora
        glColor4f(0.5f, 0.6f, 0.7f, 0.5f);
        glLineWidth(2);
        glBegin(GL_LINES);
        glVertex2f(modalX + 20, modalY + 55);
        glVertex2f(modalX + modalWidth - 20, modalY + 55);
        glEnd();
        glLineWidth(1);

        // Mostrar nombre actual
        glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
        renderText("Nombre actual:", modalX + 30, modalY + 75, screenWidth, screenHeight);
        glColor4f(1.0f, 1.0f, 0.5f, 1.0f);
        renderTextoTalConSombra(state->savedWorlds[state->selectedWorldIndex].name.c_str(), modalX + 30, modalY + 100);

        // Campo de texto para nuevo nombre
        glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
        renderText("Nuevo nombre:", modalX + 30, modalY + 135, screenWidth, screenHeight);

        // Fondo del input
        float inputX = modalX + 30;
        float inputY = modalY + 155;
        float inputWidth = modalWidth - 60;
        float inputHeight = 35;

        glColor4f(0.15f, 0.15f, 0.2f, 1.0f);
        glBegin(GL_QUADS);
        glVertex2f(inputX, inputY);
        glVertex2f(inputX + inputWidth, inputY);
        glVertex2f(inputX + inputWidth, inputY + inputHeight);
        glVertex2f(inputX, inputY + inputHeight);
        glEnd();

        // Borde del input
        glColor4f(0.4f, 0.5f, 0.6f, 1.0f);
        glLineWidth(2);
        glBegin(GL_LINE_LOOP);
        glVertex2f(inputX, inputY);
        glVertex2f(inputX + inputWidth, inputY);
        glVertex2f(inputX + inputWidth, inputY + inputHeight);
        glVertex2f(inputX, inputY + inputHeight);
        glEnd();
        glLineWidth(1);

        // Texto del input (nombre siendo editado)
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        std::string displayText = state->editingWorldNewName + "_";  // Cursor parpadeante
        renderTextoTalConSombra(displayText.c_str(), inputX + 10, inputY + 10);
        // Por que no se guardo, si no se guardo (el cuadro sigue abierto).
        if (!state->avisoNombre.empty()) {
            glColor4f(1.0f, 0.45f, 0.40f, 1.0f);
            renderText(state->avisoNombre.c_str(), inputX, inputY + inputHeight + 6, 12.0f);
        }

        // Inicializar botones de edición
        state->btnGuardarNombre.x = modalX + 50;
        state->btnGuardarNombre.y = modalY + modalHeight - 60;
        state->btnGuardarNombre.width = 180;
        state->btnGuardarNombre.height = 40;

        state->btnCancelarEdicion.x = modalX + modalWidth - 230;
        state->btnCancelarEdicion.y = modalY + modalHeight - 60;
        state->btnCancelarEdicion.width = 180;
        state->btnCancelarEdicion.height = 40;

        // Botón GUARDAR (verde)
        bool hoverGuardar = state->btnGuardarNombre.contains((float)mouseX, (float)mouseY);
        if (hoverGuardar) {
            glColor3f(0.3f, 0.7f, 0.3f);
        } else {
            glColor3f(0.2f, 0.6f, 0.2f);
        }
        glBegin(GL_QUADS);
        glVertex2f(state->btnGuardarNombre.x, state->btnGuardarNombre.y);
        glVertex2f(state->btnGuardarNombre.x + state->btnGuardarNombre.width, state->btnGuardarNombre.y);
        glVertex2f(state->btnGuardarNombre.x + state->btnGuardarNombre.width, state->btnGuardarNombre.y + state->btnGuardarNombre.height);
        glVertex2f(state->btnGuardarNombre.x, state->btnGuardarNombre.y + state->btnGuardarNombre.height);
        glEnd();
        glColor3f(0.1f, 0.3f, 0.1f);
        glLineWidth(2);
        glBegin(GL_LINE_LOOP);
        glVertex2f(state->btnGuardarNombre.x, state->btnGuardarNombre.y);
        glVertex2f(state->btnGuardarNombre.x + state->btnGuardarNombre.width, state->btnGuardarNombre.y);
        glVertex2f(state->btnGuardarNombre.x + state->btnGuardarNombre.width, state->btnGuardarNombre.y + state->btnGuardarNombre.height);
        glVertex2f(state->btnGuardarNombre.x, state->btnGuardarNombre.y + state->btnGuardarNombre.height);
        glEnd();
        glColor3f(1.0f, 1.0f, 1.0f);
        renderText("GUARDAR", state->btnGuardarNombre.x + 45, state->btnGuardarNombre.y + 13, screenWidth, screenHeight);

        // Botón CANCELAR (gris)
        bool hoverCancelar = state->btnCancelarEdicion.contains((float)mouseX, (float)mouseY);
        if (hoverCancelar) {
            glColor3f(0.5f, 0.5f, 0.5f);
        } else {
            glColor3f(0.3f, 0.3f, 0.3f);
        }
        glBegin(GL_QUADS);
        glVertex2f(state->btnCancelarEdicion.x, state->btnCancelarEdicion.y);
        glVertex2f(state->btnCancelarEdicion.x + state->btnCancelarEdicion.width, state->btnCancelarEdicion.y);
        glVertex2f(state->btnCancelarEdicion.x + state->btnCancelarEdicion.width, state->btnCancelarEdicion.y + state->btnCancelarEdicion.height);
        glVertex2f(state->btnCancelarEdicion.x, state->btnCancelarEdicion.y + state->btnCancelarEdicion.height);
        glEnd();
        glColor3f(0.15f, 0.15f, 0.15f);
        glLineWidth(2);
        glBegin(GL_LINE_LOOP);
        glVertex2f(state->btnCancelarEdicion.x, state->btnCancelarEdicion.y);
        glVertex2f(state->btnCancelarEdicion.x + state->btnCancelarEdicion.width, state->btnCancelarEdicion.y);
        glVertex2f(state->btnCancelarEdicion.x + state->btnCancelarEdicion.width, state->btnCancelarEdicion.y + state->btnCancelarEdicion.height);
        glVertex2f(state->btnCancelarEdicion.x, state->btnCancelarEdicion.y + state->btnCancelarEdicion.height);
        glEnd();
        glColor3f(1.0f, 1.0f, 1.0f);
        renderText("CANCELAR", state->btnCancelarEdicion.x + 45, state->btnCancelarEdicion.y + 13, screenWidth, screenHeight);
    }

    // Restaurar estados para renderizado 3D
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ⭐⭐⭐ NUEVA: Renderizar pantalla de configuración de creación de mundo
void renderWorldCreateScreen(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);

    // Configurar matrices para renderizado 2D
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, screenWidth, screenHeight, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    // Fondo degradado (azul oscuro a negro)
    glBegin(GL_QUADS);
    glColor3f(0.1f, 0.2f, 0.4f);
    glVertex2f(0, 0);
    glVertex2f((float)screenWidth, 0);
    glColor3f(0.05f, 0.05f, 0.1f);
    glVertex2f((float)screenWidth, (float)screenHeight);
    glVertex2f(0, (float)screenHeight);
    glEnd();

    // Título
    glColor3f(1.0f, 1.0f, 1.0f);
    renderText("CREAR NUEVO MUNDO", screenWidth / 2 - 150, 80, screenWidth, screenHeight);

    float centerX = screenWidth / 2.0f;
    float startY = 180.0f;
    float fieldWidth = 500.0f;
    float fieldHeight = 50.0f;
    float spacing = 80.0f;

    // ===== CAMPO: NOMBRE DEL MUNDO =====
    glColor3f(0.8f, 0.8f, 0.8f);
    renderText("Nombre del mundo:", centerX - 240, startY - 25, screenWidth, screenHeight);

    // Fondo del campo de nombre
    if (state->isEditingNewWorldName) {
        glColor4f(0.3f, 0.4f, 0.5f, 0.8f);
    } else {
        glColor4f(0.2f, 0.2f, 0.3f, 0.8f);
    }
    glBegin(GL_QUADS);
    glVertex2f(centerX - fieldWidth/2, startY);
    glVertex2f(centerX + fieldWidth/2, startY);
    glVertex2f(centerX + fieldWidth/2, startY + fieldHeight);
    glVertex2f(centerX - fieldWidth/2, startY + fieldHeight);
    glEnd();

    // Borde del campo
    glColor3f(0.5f, 0.5f, 0.6f);
    glLineWidth(2);
    glBegin(GL_LINE_LOOP);
    glVertex2f(centerX - fieldWidth/2, startY);
    glVertex2f(centerX + fieldWidth/2, startY);
    glVertex2f(centerX + fieldWidth/2, startY + fieldHeight);
    glVertex2f(centerX - fieldWidth/2, startY + fieldHeight);
    glEnd();

    // Texto del nombre
    glColor3f(1.0f, 1.0f, 1.0f);
    std::string displayName;
    if (state->isEditingNewWorldName) {
        // Modo edición: mostrar lo que hay (vacío si está vacío) + cursor
        displayName = state->newWorldName + "_";
    } else {
        // Modo no-edición: mostrar placeholder si está vacío
        displayName = state->newWorldName.empty() ? "Nuevo Mundo" : state->newWorldName;
    }
    renderTextoTalConSombra(displayName.c_str(), centerX - 230, startY + 17);

    // ===== CAMPO: SEMILLA =====
    float seedY = startY + spacing;
    glColor3f(0.8f, 0.8f, 0.8f);
    renderText("Semilla (opcional):", centerX - 240, seedY - 25, screenWidth, screenHeight);

    // Fondo del campo de semilla
    if (state->isEditingNewWorldSeed) {
        glColor4f(0.3f, 0.4f, 0.5f, 0.8f);
    } else {
        glColor4f(0.2f, 0.2f, 0.3f, 0.8f);
    }
    glBegin(GL_QUADS);
    glVertex2f(centerX - fieldWidth/2, seedY);
    glVertex2f(centerX + fieldWidth/2, seedY);
    glVertex2f(centerX + fieldWidth/2, seedY + fieldHeight);
    glVertex2f(centerX - fieldWidth/2, seedY + fieldHeight);
    glEnd();

    // Borde
    glColor3f(0.5f, 0.5f, 0.6f);
    glLineWidth(2);
    glBegin(GL_LINE_LOOP);
    glVertex2f(centerX - fieldWidth/2, seedY);
    glVertex2f(centerX + fieldWidth/2, seedY);
    glVertex2f(centerX + fieldWidth/2, seedY + fieldHeight);
    glVertex2f(centerX - fieldWidth/2, seedY + fieldHeight);
    glEnd();

    // Texto de la semilla
    glColor3f(1.0f, 1.0f, 1.0f);
    std::string displaySeed;
    if (state->isEditingNewWorldSeed) {
        // Modo edición: mostrar lo que hay (vacío si está vacío) + cursor
        displaySeed = state->newWorldSeed + "_";
    } else {
        // Modo no-edición: mostrar placeholder si está vacío
        displaySeed = state->newWorldSeed.empty() ? "(aleatorio)" : state->newWorldSeed;
    }
    renderText(displaySeed.c_str(), centerX - 230, seedY + 17, screenWidth, screenHeight);

    // ===== MODO DE JUEGO =====
    float modeY = seedY + spacing;
    glColor3f(0.8f, 0.8f, 0.8f);
    renderText("Modo de juego:", centerX - 240, modeY - 25, screenWidth, screenHeight);

    float buttonWidth = 230.0f;
    float buttonHeight = 50.0f;
    float buttonSpacing = 20.0f;

    // Obtener posición del mouse
    double mouseX, mouseY;
    glfwGetCursorPos(window, &mouseX, &mouseY);

    // Botón SURVIVAL
    state->btnGameModeSurvival = Button(centerX - fieldWidth/2, modeY, buttonWidth, buttonHeight, "SURVIVAL");
    bool hoverSurvival = state->btnGameModeSurvival.contains((float)mouseX, (float)mouseY);

    if (state->newWorldGameMode == 0) {
        glColor3f(0.3f, 0.6f, 0.3f);  // Verde si está seleccionado
    } else if (hoverSurvival) {
        glColor3f(0.4f, 0.4f, 0.5f);
    } else {
        glColor3f(0.3f, 0.3f, 0.4f);
    }
    glBegin(GL_QUADS);
    glVertex2f(state->btnGameModeSurvival.x, state->btnGameModeSurvival.y);
    glVertex2f(state->btnGameModeSurvival.x + state->btnGameModeSurvival.width, state->btnGameModeSurvival.y);
    glVertex2f(state->btnGameModeSurvival.x + state->btnGameModeSurvival.width, state->btnGameModeSurvival.y + state->btnGameModeSurvival.height);
    glVertex2f(state->btnGameModeSurvival.x, state->btnGameModeSurvival.y + state->btnGameModeSurvival.height);
    glEnd();

    glColor3f(0.6f, 0.6f, 0.7f);
    glLineWidth(state->newWorldGameMode == 0 ? 3 : 2);
    glBegin(GL_LINE_LOOP);
    glVertex2f(state->btnGameModeSurvival.x, state->btnGameModeSurvival.y);
    glVertex2f(state->btnGameModeSurvival.x + state->btnGameModeSurvival.width, state->btnGameModeSurvival.y);
    glVertex2f(state->btnGameModeSurvival.x + state->btnGameModeSurvival.width, state->btnGameModeSurvival.y + state->btnGameModeSurvival.height);
    glVertex2f(state->btnGameModeSurvival.x, state->btnGameModeSurvival.y + state->btnGameModeSurvival.height);
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
    renderText("SURVIVAL", state->btnGameModeSurvival.x + 50, state->btnGameModeSurvival.y + 17, screenWidth, screenHeight);

    // Botón CREATIVE
    state->btnGameModeCreative = Button(centerX + buttonSpacing, modeY, buttonWidth, buttonHeight, "CREATIVE");
    bool hoverCreative = state->btnGameModeCreative.contains((float)mouseX, (float)mouseY);

    if (state->newWorldGameMode == 1) {
        glColor3f(0.6f, 0.3f, 0.6f);  // Morado si está seleccionado
    } else if (hoverCreative) {
        glColor3f(0.4f, 0.4f, 0.5f);
    } else {
        glColor3f(0.3f, 0.3f, 0.4f);
    }
    glBegin(GL_QUADS);
    glVertex2f(state->btnGameModeCreative.x, state->btnGameModeCreative.y);
    glVertex2f(state->btnGameModeCreative.x + state->btnGameModeCreative.width, state->btnGameModeCreative.y);
    glVertex2f(state->btnGameModeCreative.x + state->btnGameModeCreative.width, state->btnGameModeCreative.y + state->btnGameModeCreative.height);
    glVertex2f(state->btnGameModeCreative.x, state->btnGameModeCreative.y + state->btnGameModeCreative.height);
    glEnd();

    glColor3f(0.6f, 0.6f, 0.7f);
    glLineWidth(state->newWorldGameMode == 1 ? 3 : 2);
    glBegin(GL_LINE_LOOP);
    glVertex2f(state->btnGameModeCreative.x, state->btnGameModeCreative.y);
    glVertex2f(state->btnGameModeCreative.x + state->btnGameModeCreative.width, state->btnGameModeCreative.y);
    glVertex2f(state->btnGameModeCreative.x + state->btnGameModeCreative.width, state->btnGameModeCreative.y + state->btnGameModeCreative.height);
    glVertex2f(state->btnGameModeCreative.x, state->btnGameModeCreative.y + state->btnGameModeCreative.height);
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
    renderText("CREATIVE", state->btnGameModeCreative.x + 50, state->btnGameModeCreative.y + 17, screenWidth, screenHeight);

    // ===== BOTONES DE ACCIÓN =====
    float actionY = screenHeight - 120.0f;

    // Botón CREAR MUNDO
    state->btnCreateWorldConfirm = Button(centerX - 160, actionY, 300, 60, "CREAR MUNDO");
    bool hoverCreate = state->btnCreateWorldConfirm.contains((float)mouseX, (float)mouseY);

    if (hoverCreate) {
        glColor3f(0.4f, 0.7f, 0.4f);
    } else {
        glColor3f(0.3f, 0.6f, 0.3f);
    }
    glBegin(GL_QUADS);
    glVertex2f(state->btnCreateWorldConfirm.x, state->btnCreateWorldConfirm.y);
    glVertex2f(state->btnCreateWorldConfirm.x + state->btnCreateWorldConfirm.width, state->btnCreateWorldConfirm.y);
    glVertex2f(state->btnCreateWorldConfirm.x + state->btnCreateWorldConfirm.width, state->btnCreateWorldConfirm.y + state->btnCreateWorldConfirm.height);
    glVertex2f(state->btnCreateWorldConfirm.x, state->btnCreateWorldConfirm.y + state->btnCreateWorldConfirm.height);
    glEnd();

    glColor3f(0.7f, 0.9f, 0.7f);
    glLineWidth(3);
    glBegin(GL_LINE_LOOP);
    glVertex2f(state->btnCreateWorldConfirm.x, state->btnCreateWorldConfirm.y);
    glVertex2f(state->btnCreateWorldConfirm.x + state->btnCreateWorldConfirm.width, state->btnCreateWorldConfirm.y);
    glVertex2f(state->btnCreateWorldConfirm.x + state->btnCreateWorldConfirm.width, state->btnCreateWorldConfirm.y + state->btnCreateWorldConfirm.height);
    glVertex2f(state->btnCreateWorldConfirm.x, state->btnCreateWorldConfirm.y + state->btnCreateWorldConfirm.height);
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
    renderText("CREAR MUNDO", state->btnCreateWorldConfirm.x + 55, state->btnCreateWorldConfirm.y + 20, screenWidth, screenHeight);

    // Botón CANCELAR
    state->btnCreateWorldCancel = Button(centerX + 160, actionY, 150, 60, "CANCELAR");
    bool hoverCancel = state->btnCreateWorldCancel.contains((float)mouseX, (float)mouseY);

    if (hoverCancel) {
        glColor3f(0.6f, 0.3f, 0.3f);
    } else {
        glColor3f(0.4f, 0.2f, 0.2f);
    }
    glBegin(GL_QUADS);
    glVertex2f(state->btnCreateWorldCancel.x, state->btnCreateWorldCancel.y);
    glVertex2f(state->btnCreateWorldCancel.x + state->btnCreateWorldCancel.width, state->btnCreateWorldCancel.y);
    glVertex2f(state->btnCreateWorldCancel.x + state->btnCreateWorldCancel.width, state->btnCreateWorldCancel.y + state->btnCreateWorldCancel.height);
    glVertex2f(state->btnCreateWorldCancel.x, state->btnCreateWorldCancel.y + state->btnCreateWorldCancel.height);
    glEnd();

    glColor3f(0.8f, 0.5f, 0.5f);
    glLineWidth(2);
    glBegin(GL_LINE_LOOP);
    glVertex2f(state->btnCreateWorldCancel.x, state->btnCreateWorldCancel.y);
    glVertex2f(state->btnCreateWorldCancel.x + state->btnCreateWorldCancel.width, state->btnCreateWorldCancel.y);
    glVertex2f(state->btnCreateWorldCancel.x + state->btnCreateWorldCancel.width, state->btnCreateWorldCancel.y + state->btnCreateWorldCancel.height);
    glVertex2f(state->btnCreateWorldCancel.x, state->btnCreateWorldCancel.y + state->btnCreateWorldCancel.height);
    glEnd();

    glColor3f(1.0f, 1.0f, 1.0f);
    renderText("CANCELAR", state->btnCreateWorldCancel.x + 25, state->btnCreateWorldCancel.y + 20, screenWidth, screenHeight);

    // Restaurar matrices
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    // Restaurar estados
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// Renderizar pantalla de carga con animación
void renderLoadingScreen(GameState* state, int screenWidth, int screenHeight, float currentTime) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, screenWidth, screenHeight, 0, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    // Fondo negro
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glColor3f(0.0f, 0.0f, 0.0f);
    glVertex2f(0, 0);
    glVertex2f(screenWidth, 0);
    glVertex2f(screenWidth, screenHeight);
    glVertex2f(0, screenHeight);
    glEnd();

    // Renderizar GIF de animación de carga centrado.
    // ⭐ El cuadro que toca AHORA: el GIF tiene 86 y antes se dibujaba
    // siempre el primero, así que la animación se veía parada.
    glEnable(GL_TEXTURE_2D);
    GLuint loadingTexture = g_textureManager->getCurrentCargaFrame();

    if (loadingTexture != 0) {
        if (g_textureManager) g_textureManager->bindForUI(loadingTexture);

        // Tamaño de la animación (ajusta según el tamaño de tu GIF)
        float animSize = 256.0f;  // Tamaño en píxeles
        float animX = (screenWidth - animSize) / 2.0f;
        float animY = (screenHeight - animSize) / 2.0f;

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2f(animX, animY);
        glTexCoord2f(1, 0); glVertex2f(animX + animSize, animY);
        glTexCoord2f(1, 1); glVertex2f(animX + animSize, animY + animSize);
        glTexCoord2f(0, 1); glVertex2f(animX, animY + animSize);
        glEnd();
    }

    glDisable(GL_TEXTURE_2D);

    // Calcular progreso (0.0 a 1.0)
    float elapsed = currentTime - state->loadingStartTime;
    float progressRaw = elapsed / state->loadingDuration;
    float progress = (progressRaw < 1.0f) ? progressRaw : 1.0f;

    // Texto de carga debajo de la animación
    int dots = ((int)(currentTime * 2)) % 4;
    char loadingText[64];
    strcpy(loadingText, "Cargando");
    for (int i = 0; i < dots; i++) {
        strcat(loadingText, ".");
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    renderText(loadingText, screenWidth/2.0f - 60, screenHeight/2.0f + 150, screenWidth, screenHeight);

    // Porcentaje
    char percentText[32];
    sprintf(percentText, "%d%%", (int)(progress * 100));
    glColor4f(0.8f, 0.8f, 0.8f, 1.0f);
    renderText(percentText, screenWidth/2.0f - 20, screenHeight/2.0f + 180, screenWidth, screenHeight);

    // Restaurar estados
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
}

// ============================================================================
// ⭐ DONDE APARECE EL JUGADOR: SIEMPRE EN TIERRA FIRME
// ============================================================================
// PEDIDO: "que jamas puedas aparecer en el oceano, rios y lugares no solidos al
// crear un mundo". Ver terrain/Aparicion.h: primero se elige el SITIO con el
// generador (elegirSitioDeAparicion, puede estar lejos del origen) y luego,
// con sus chunks ya cargados, el BLOQUE (findSafeSpawn).

// El sitio de tierra firme mas cercano al origen, segun el generador.
Vec3 elegirSitioDeAparicion(World& world) {
    TerrainGen::WorldGeneratorAAA* gen = world.getWorldGen();
    if (!gen) return Vec3(0.5f, 100.0f, 0.5f);
    int sx = 0, sz = 0;
    const bool hay = Aparicion::buscar(gen->Terrain(), 0, 0, sx, sz);
    const auto col = gen->GetColumnData(sx, sz);
    std::cout << "Sitio de aparicion: X=" << sx << " Z=" << sz << " suelo=" << col.surfaceHeight
              << (hay ? "" : " (NO se encontro tierra firme: mundo sin tierra)") << std::endl;
    return Vec3(sx + 0.5f, (float)col.surfaceHeight + 3.0f, sz + 0.5f);
}

// ¿Se puede estar de pie en esta columna? Devuelve la altura de los pies, o -1.
// Se mira de arriba abajo: lo primero que no sea aire ni hierba es el "techo"
// de la columna, y tiene que ser SUELO MACIZO. Si es agua (de mar, de rio o
// una lamina), una copa o un tronco, la columna no vale.
static int alturaParaAparecer(World& world, int x, int z) {
    if (!world.chunkCargadoEn(x, z)) return -1;
    for (int y = CHUNK_HEIGHT - 3; y >= 2; --y) {
        const BlockType b = world.getBlock(x, y, z);
        if (b == BLOCK_AIR) continue;
        if (esAguaCualquiera(b) || b == BLOCK_LAVA) return -1;       // liquido: nunca
        if (!isBlockSolid(b)) continue;                              // hierba, flores: se atraviesan
        if (esHojaDeArbol(b) || esTroncoDeArbol(b)) return -1;       // encima de un arbol, no
        // Suelo. Hace falta sitio para el cuerpo: dos celdas sin nada macizo ni liquido.
        for (int k = 1; k <= 2; ++k) {
            const BlockType a = world.getBlock(x, y + k, z);
            if (esAguaCualquiera(a) || a == BLOCK_LAVA || isBlockSolid(a)) return -1;
        }
        return y + 1;
    }
    return -1;
}

// El bloque exacto, alrededor del sitio elegido. Ni el ni los cuatro de al
// lado pueden ser agua.
Vec3 findSafeSpawn(World& world, const Vec3& sitio) {
    const int cx = (int)std::floor(sitio.x), cz = (int)std::floor(sitio.z);
    std::cout << "Buscando posicion de spawn segura cerca de X=" << cx << " Z=" << cz << "..." << std::endl;
    for (int radius = 0; radius <= 24; radius++) {
        for (int dx = -radius; dx <= radius; dx++) {
            for (int dz = -radius; dz <= radius; dz++) {
                if (abs(dx) != radius && abs(dz) != radius) continue;     // solo el borde del anillo
                const int x = cx + dx, z = cz + dz;
                const int y = alturaParaAparecer(world, x, z);
                if (y < 0) continue;
                if (alturaParaAparecer(world, x + 1, z) < 0 || alturaParaAparecer(world, x - 1, z) < 0 ||
                    alturaParaAparecer(world, x, z + 1) < 0 || alturaParaAparecer(world, x, z - 1) < 0) continue;
                std::cout << "Spawn seguro encontrado en: X=" << x << ", Y=" << y << ", Z=" << z << std::endl;
                return Vec3(x + 0.5f, y + 0.1f, z + 0.5f);
            }
        }
    }
    // Sin chunks cargados todavia (o todo arboles): el sitio del generador, que
    // ya es tierra firme. Un poco por encima del suelo; el jugador se posa.
    std::cout << "ADVERTENCIA: no se encontro bloque libre; se usa el sitio del generador" << std::endl;
    return sitio;
}

// ⭐⭐⭐ CONVERTIR STRING A SEMILLA NUMÉRICA (soporta texto alfanumérico)
int stringToSeed(const std::string& seedString) {
    if (seedString.empty()) {
        // Generar semilla aleatoria si está vacío
        auto nowHiRes = std::chrono::high_resolution_clock::now();
        auto duration = nowHiRes.time_since_epoch();
        auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        return static_cast<int>(millis % 2147483647);
    }

    // Intentar convertir a número si es puramente numérico
    bool isNumeric = true;
    for (char c : seedString) {
        if (!isdigit(c) && c != '-') {
            isNumeric = false;
            break;
        }
    }

    if (isNumeric) {
        try {
            return std::stoi(seedString);
        } catch (...) {
            // Si falla, usar hash
        }
    }

    // Para strings alfanuméricos, usar hash simple pero efectivo
    // Similar al algoritmo Java String.hashCode()
    int hash = 0;
    for (size_t i = 0; i < seedString.length(); i++) {
        hash = 31 * hash + static_cast<int>(seedString[i]);
    }
    return hash;
}

// Crear nuevo mundo
// ⭐⭐⭐ CREAR NUEVO MUNDO (MEJORADO con level.dat) ⭐⭐⭐
void createNewWorld(GameState* state, float currentTime) {
    iniciarPrecargaColibries();   // FPS 2026-12-22: sus mallas y atlas en un hilo de fondo (ColibriCarga.h)
    // ⭐ EL MUNDO SE LLAMA COMO LO ESCRIBIO EL JUGADOR.
    //
    // BUG: "no te permita modificar el nombre de tu juego asi al instante y se
    // guarde como Mundo N". El campo de la pantalla de crear se rellenaba,
    // pero aqui se ignoraba y el mundo salia siempre como "Mundo 1",
    // "Mundo 2"... Ahora se usa el nombre escrito (limpio para ser carpeta);
    // si ya hay un mundo con ese nombre, se le anade un numero: "Casa 2".
    const std::string base = WorldName::limpiar(state->newWorldName);
    std::string worldName = base;
    std::filesystem::path worldPath = std::filesystem::path("saves") / worldName;
    for (int n = 2; std::filesystem::exists(worldPath); ++n) {
        std::string sufijo = " " + std::to_string(n);
        worldName = base.substr(0, WorldName::MAX_LENGTH - sufijo.size()) + sufijo;
        worldPath = std::filesystem::path("saves") / worldName;
    }

    std::filesystem::create_directories(worldPath);

    state->currentWorldName = worldName;
    // Un jugador nuevo: resistencia 0 (ver cargarEntrenamiento). Aunque se
    // llame como uno borrado que siga en memoria.
    g_mundoRecienCreado = worldName;
    g_barrasMundo.clear();
    // El nombre que se ve: lo que se escribio, con sus acentos y minusculas.
    // (La carpeta es `worldName`, hecha solo con lo que vale como ruta.)
    const std::string tituloNuevo = WorldName::limpiarTitulo(state->newWorldName).empty()
        ? worldName : WorldName::limpiarTitulo(state->newWorldName);
    state->currentWorldTitle = tituloNuevo;

    // ⭐⭐⭐ USAR SEMILLA DEL USUARIO (alfanumérica) o generar aleatoria
    int newSeed = stringToSeed(state->newWorldSeed);
    std::cout << "🌱 Semilla generada: " << newSeed;
    if (!state->newWorldSeed.empty()) {
        std::cout << " (de: \"" << state->newWorldSeed << "\")";
    } else {
        std::cout << " (aleatoria)";
    }
    std::cout << std::endl;

    // ⭐ Establecer la nueva semilla en el objeto World
    state->world.setSeed(newSeed);
    state->iniciarFauna();   // ⭐ FAUNA: poblacion nueva para la semilla nueva

    // ⭐ Configurar la ruta del mundo en el objeto World para guardar chunks
    state->world.setWorldPath(worldPath.string());

    // ⭐⭐⭐ NUEVO: Crear level.dat inicial con metadata completa
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);

    WorldInfo newWorldInfo;
    newWorldInfo.name = tituloNuevo;
    newWorldInfo.folderPath = worldPath.string();
    newWorldInfo.creationDate = timestamp;
    newWorldInfo.lastPlayed = timestamp;
    newWorldInfo.totalPlaytime = 0;
    newWorldInfo.seed = newSeed;  // ⭐ Usar la nueva semilla generada
    newWorldInfo.versionCreated = "1.0.0";
    // ⭐ Respetar el modo elegido en la pantalla de creación.
    // Antes estaba fijo a 0 (Survival), así que un mundo creado en CREATIVO
    // se guardaba como supervivencia y el vuelo con V quedaba bloqueado.
    newWorldInfo.gameMode = state->newWorldGameMode;
    newWorldInfo.spawnX = 0;
    newWorldInfo.spawnY = 128;
    newWorldInfo.spawnZ = 0;

    // Guardar level.dat inicial (sin playtime de sesión aún)
    saveLevelDat(worldPath.string(), newWorldInfo, 0.0f);

    // ⭐ Fijar el modo de la partida en curso. La pantalla de carga también
    // lo lee del level.dat, pero establecerlo aquí evita depender de ese
    // orden y garantiza que el vuelo funcione nada más crear un mundo creativo.
    state->currentGameMode = state->newWorldGameMode;

    // ⭐ Inicializar tracking de sesión
    state->sessionStartTime = currentTime;
    state->currentSessionTime = 0.0f;

    // ⭐ Limpiar inventario y estado del jugador para mundo nuevo
    std::cout << "🧹 Limpiando inventario y estado para mundo nuevo..." << std::endl;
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

    // ⭐ UN MUNDO NUEVO EMPIEZA DE DIA, SIEMPRE
    //
    // Da igual el modo (creativo o supervivencia) y da igual a que hora se
    // dejo el mundo anterior: al crear uno nuevo el reloj se pone a las
    // 06:00, con el sol saliendo.
    //
    // Sin esto, el reloj se quedaba donde lo hubiera dejado la partida
    // anterior de la misma sesion, y un mundo recien creado podia empezar
    // de noche cerrada.
    // MUNDO > HORA AL EMPEZAR (de fabrica, las 7).
    g_horaDelMundoSegundos = (double)opN(Opciones::HORA_INICIO) / 24.0 * SEGUNDOS_POR_DIA;

    // Iniciar pantalla de carga
    state->screenState = SCREEN_LOADING;
    state->isLoading = true;
    state->loadingStartTime = currentTime;
    state->spawnFound = false;
    state->cursorLocked = false;

    // Escanear de nuevo para actualizar la lista
    scanSavedWorlds(state);

    std::cout << "Mundo '" << worldName << "' creado con semilla " << newSeed << "! Iniciando carga..." << std::endl;
}

// ⭐⭐⭐ CARGAR MUNDO EXISTENTE (MEJORADO con session tracking) ⭐⭐⭐
void loadWorld(GameState* state, int worldIndex, float currentTime) {
    if (worldIndex >= 0 && worldIndex < (int)state->savedWorlds.size()) {
        // La carpeta identifica al mundo; el nombre es solo lo que se ve
        // (antes se usaba el nombre como carpeta: con un nombre cambiado no
        // se habria encontrado la partida).
        state->currentWorldName = carpetaDe(state->savedWorlds[worldIndex]);
        state->currentWorldTitle = state->savedWorlds[worldIndex].name;

        // Intentar cargar datos guardados
        marcaDeArranque("mundo: empieza la carga (loadWorld)");
        precargarModeloImportado();   // el cuerpo del jugador, en un hilo mientras carga el mundo
        iniciarPrecargaColibries();   // FPS 2026-12-22: los colibries tambien (ColibriCarga.h): sin tiron al aparecer
        bool hasPlayerData = loadWorldData(state, state->currentWorldName);
        marcaDeArranque("mundo: datos de la partida leidos (loadWorldData)");

        // ⭐⭐⭐ NUEVO: Inicializar tracking de sesión
        state->sessionStartTime = currentTime;
        state->currentSessionTime = 0.0f;

        // Iniciar pantalla de carga
        state->screenState = SCREEN_LOADING;
        state->isLoading = true;
        state->loadingStartTime = currentTime;
        state->cursorLocked = false;

        // Si tiene datos guardados, el spawn ya está listo
        if (hasPlayerData) {
            state->spawnFound = true;
            state->targetSpawnPosition = state->player.position;

            // ⭐ CRÍTICO: el character controller debe ADOPTAR la posición
            // cargada del disco.
            //
            // BUG QUE ESTO CORRIGE: el controlador es la fuente de verdad de
            // la física y cada frame sobrescribe player.position con la suya.
            // Sin este sync conservaba la posición del mundo anterior (o el
            // (0,100,0) inicial), así que al cargar una partida el jugador
            // aparecía en el sitio equivocado — y el autoguardado escribía esa
            // posición errónea encima del fichero, destruyendo la partida.
            //
            // El otro punto de sincronización de la carga está dentro de
            // `if (!spawnFound)`, que aquí es precisamente falso.
            syncControllerFromPlayer();
        } else {
            // Si no tiene datos, necesitamos buscar spawn durante la carga
            state->spawnFound = false;
        }

        // Actualizar último tiempo jugado
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        state->savedWorlds[worldIndex].lastPlayed = time;

        std::cout << "Mundo '" << state->currentWorldName << "' cargando..." << std::endl;
    }
}

// ⭐⭐⭐ NUEVO: Manejar clicks en pantalla de creación de mundo
void handleWorldCreateClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime) {
    // Botón para cambiar modo de juego a SURVIVAL
    if (state->btnGameModeSurvival.contains(mouseX, mouseY)) {
        state->newWorldGameMode = 0;  // Survival
        std::cout << "Modo cambiado a: SURVIVAL" << std::endl;
        return;
    }

    // Botón para cambiar modo de juego a CREATIVE
    if (state->btnGameModeCreative.contains(mouseX, mouseY)) {
        state->newWorldGameMode = 1;  // Creative
        std::cout << "Modo cambiado a: CREATIVE" << std::endl;
        return;
    }

    // Botón CREAR MUNDO - Confirmar y crear el mundo
    if (state->btnCreateWorldConfirm.contains(mouseX, mouseY)) {
        std::cout << "✅ Confirmando creación de mundo..." << std::endl;
        std::cout << "   Nombre: " << (state->newWorldName.empty() ? "Nuevo Mundo" : state->newWorldName) << std::endl;
        std::cout << "   Semilla: " << (state->newWorldSeed.empty() ? "(aleatorio)" : state->newWorldSeed) << std::endl;
        std::cout << "   Modo: " << (state->newWorldGameMode == 0 ? "Survival" : "Creative") << std::endl;

        // Ya no se escribe en ningun campo: sin esto el juego arrancaba con el
        // teclado "dentro" del campo del nombre (ver campoDeTextoActivo).
        state->isEditingNewWorldName = false;
        state->isEditingNewWorldSeed = false;

        // Crear el mundo (esta función ya existe)
        createNewWorld(state, currentTime);

        std::cout << "🌍 Mundo creado y cargando..." << std::endl;
        return;
    }

    // Botón CANCELAR - Volver a selección de mundos
    if (state->btnCreateWorldCancel.contains(mouseX, mouseY)) {
        std::cout << "❌ Creación de mundo cancelada" << std::endl;
        state->screenState = SCREEN_WORLD_SELECT;
        return;
    }

    // Campos de texto editables - detectar clic para activar edición
    float centerX = screenWidth / 2.0f;
    float startY = 180.0f;
    float fieldWidth = 500.0f;
    float fieldHeight = 50.0f;
    float spacing = 80.0f;

    // Clic en campo de NOMBRE
    float nameX = centerX - fieldWidth/2;
    float nameY = startY;
    if (mouseX >= nameX && mouseX <= nameX + fieldWidth &&
        mouseY >= nameY && mouseY <= nameY + fieldHeight) {
        state->isEditingNewWorldName = true;
        state->isEditingNewWorldSeed = false;
        std::cout << "📝 Editando nombre del mundo..." << std::endl;
        return;
    }

    // Clic en campo de SEMILLA
    float seedY = startY + spacing;
    if (mouseX >= nameX && mouseX <= nameX + fieldWidth &&
        mouseY >= seedY && mouseY <= seedY + fieldHeight) {
        state->isEditingNewWorldName = false;
        state->isEditingNewWorldSeed = true;
        std::cout << "📝 Editando semilla del mundo..." << std::endl;
        return;
    }

    // Clic fuera de campos - dejar de editar
    state->isEditingNewWorldName = false;
    state->isEditingNewWorldSeed = false;
}

// Manejar clic en menú principal
void handleMainMenuClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight) {
    if (state->btnMundosSolitarios.contains(mouseX, mouseY)) {
        scanSavedWorlds(state);
        initWorldSelectButtons(state, screenWidth, screenHeight);
        state->screenState = SCREEN_WORLD_SELECT;
    }
    else if (state->btnSalir.contains(mouseX, mouseY)) {
        // Señal para cerrar el juego
        glfwSetWindowShouldClose(glfwGetCurrentContext(), GLFW_TRUE);
    }
    // ⭐ OPCIONES Y AVATAR DESDE EL MENU PRINCIPAL: las mismas pantallas que
    // en la pausa. Se marcan con pauseMenuState, que es lo que esas pantallas
    // miran (y ponen a PAUSE_MENU_MAIN al pulsar VOLVER).
    else if (state->btnOpciones.contains(mouseX, mouseY)) {
        g_subMenuPrincipal = 1;
        state->pauseMenuState = PAUSE_MENU_GRAPHICS;
        g_seccionOpciones = -1;
    }
    else if (AVATAR_ACTIVO && state->btnAvatar.contains(mouseX, mouseY)) {
        g_subMenuPrincipal = 2;
        state->pauseMenuState = PAUSE_MENU_SENSITIVITY;
    }
}

// Manejar clic en selección de mundos
void handleWorldSelectClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime) {
    // Manejo de overlay de edición (tiene prioridad sobre otros clics)
    if (state->isEditingWorldName) {
        // Botón GUARDAR
        if (state->btnGuardarNombre.contains(mouseX, mouseY)) {
            // La misma ruta que ENTER (confirmarNombreEditado): si el nombre
            // no vale, el cuadro sigue abierto y dice por que.
            confirmarNombreEditado(state, state->selectedWorldIndex);
            initWorldSelectButtons(state, screenWidth, screenHeight);
            return;
        }

        // Botón CANCELAR
        if (state->btnCancelarEdicion.contains(mouseX, mouseY)) {
            cancelarNombreEditado(state);
            return;
        }

        // Si se hace clic fuera del modal, no hacer nada (no cerrar)
        return;
    }

    if (state->btnVolverMenu.contains(mouseX, mouseY)) {
        state->screenState = SCREEN_MAIN_MENU;
        state->selectedWorldIndex = -1;  // Reset selection
        return;
    }

    // ⭐⭐⭐ Botón CREAR MUNDO - Ir a pantalla de configuración
    if (state->btnCrearMundo.contains(mouseX, mouseY)) {
        // Ir a la pantalla de configuración de nuevo mundo
        // (BUG: "no te permita modificar el nombre de tu juego asi al
        // instante": habia que hacer clic en el campo para poder escribir, y
        // encima con "Nuevo Mundo" ya escrito. Ahora se abre escribiendo el
        // nombre, vacio; si se deja vacio se llama "Nuevo Mundo".)
        state->screenState = SCREEN_WORLD_CREATE;
        state->newWorldName = "";
        state->newWorldSeed = "";
        state->newWorldGameMode = 0;  // Survival por defecto
        state->isEditingNewWorldName = true;
        state->isEditingNewWorldSeed = false;
        std::cout << "📝 Abriendo pantalla de configuración de mundo..." << std::endl;
        return;
    }

    // Verificar botones de gestión (solo si hay un mundo seleccionado)
    if (state->selectedWorldIndex >= 0 && state->selectedWorldIndex < (int)state->savedWorlds.size()) {
        // Botón JUGAR - cargar el mundo seleccionado
        if (state->btnJugarMundo.contains(mouseX, mouseY)) {
            loadWorld(state, state->selectedWorldIndex, currentTime);
            return;
        }

        // Botón EDITAR - abrir overlay de edición de nombre
        if (state->btnEditarMundo.contains(mouseX, mouseY)) {
            state->isEditingWorldName = true;
            state->avisoNombre.clear();
            state->editingWorldNewName = state->savedWorlds[state->selectedWorldIndex].name;
            std::cout << "Editando mundo: " << state->savedWorlds[state->selectedWorldIndex].name << std::endl;
            return;
        }

        // Botón RESPALDAR - crear backup del mundo
        if (state->btnRespaldoMundo.contains(mouseX, mouseY)) {
            // ⭐ VALIDACIÓN: Verificar índice válido antes de acceder
            if (state->selectedWorldIndex >= 0 && state->selectedWorldIndex < (int)state->savedWorlds.size()) {
                std::cout << "\n=== CREANDO RESPALDO ===" << std::endl;
                if (backupWorld(state, state->selectedWorldIndex)) {
                    std::cout << "Respaldo creado exitosamente!" << std::endl;
                } else {
                    std::cout << "Error al crear respaldo" << std::endl;
                }
                std::cout << "========================\n" << std::endl;
            } else {
                std::cout << "❌ Error: No hay mundo seleccionado para respaldar" << std::endl;
            }
            return;
        }

        // Botón BORRAR - eliminar el mundo con confirmación visual
        if (state->btnBorrarMundo.contains(mouseX, mouseY)) {
            // ⭐ VALIDACIÓN: Verificar índice válido antes de acceder
            if (state->selectedWorldIndex < 0 || state->selectedWorldIndex >= (int)state->savedWorlds.size()) {
                std::cout << "❌ Error: No hay mundo seleccionado para borrar" << std::endl;
                state->confirmingDelete = false;
                return;
            }

            if (state->confirmingDelete) {
                // Segundo clic: confirmar borrado
                std::cout << "Borrando mundo: " << state->savedWorlds[state->selectedWorldIndex].name << std::endl;
                if (deleteWorld(state, state->selectedWorldIndex)) {
                    std::cout << "Mundo borrado exitosamente!" << std::endl;
                    // ⭐ CRÍTICO: Actualizar botones después de borrar para evitar crash
                    initWorldSelectButtons(state, screenWidth, screenHeight);
                } else {
                    std::cout << "Error al borrar el mundo" << std::endl;
                    // ⭐ Actualizar botones incluso si falla el borrado
                    initWorldSelectButtons(state, screenWidth, screenHeight);
                }
                state->confirmingDelete = false;
            } else {
                // Primer clic: pedir confirmación
                std::cout << "Presiona BORRAR nuevamente para confirmar" << std::endl;
                state->confirmingDelete = true;
            }
            return;
        } else {
            // Si se hace clic en cualquier otro lugar, cancelar confirmación
            if (state->confirmingDelete) {
                std::cout << "Borrado cancelado" << std::endl;
                state->confirmingDelete = false;
            }
        }
    }

    // Verificar clic en mundos - ahora solo SELECCIONA, no carga
    for (size_t i = 0; i < state->worldButtons.size(); i++) {
        if (state->worldButtons[i].contains(mouseX, mouseY)) {
            // Si ya está seleccionado, deseleccionar
            if (state->selectedWorldIndex == (int)i) {
                state->selectedWorldIndex = -1;
                std::cout << "Mundo deseleccionado" << std::endl;
            } else {
                // Seleccionar este mundo
                state->selectedWorldIndex = i;
                std::cout << "Mundo seleccionado: " << state->savedWorlds[i].name << std::endl;
            }
            // Resetear confirmación de borrado al cambiar selección
            state->confirmingDelete = false;
            return;
        }
    }
}

// Actualizar hover de botones
void updateButtonHover(GameState* state, float mouseX, float mouseY) {
    if (state->screenState == SCREEN_MAIN_MENU) {
        state->btnMundosSolitarios.isHovered = state->btnMundosSolitarios.contains(mouseX, mouseY);
        state->btnOpciones.isHovered = state->btnOpciones.contains(mouseX, mouseY);
        state->btnAvatar.isHovered = state->btnAvatar.contains(mouseX, mouseY);
        state->btnSalir.isHovered = state->btnSalir.contains(mouseX, mouseY);
    }
    else if (state->screenState == SCREEN_WORLD_SELECT) {
        state->btnCrearMundo.isHovered = state->btnCrearMundo.contains(mouseX, mouseY);
        state->btnVolverMenu.isHovered = state->btnVolverMenu.contains(mouseX, mouseY);

        for (auto& btn : state->worldButtons) {
            btn.isHovered = btn.contains(mouseX, mouseY);
        }
    }
}

// ⭐⭐⭐ SISTEMA DE LEVEL.DAT (Inspirado en Minecraft pero MEJORADO) ⭐⭐⭐

// Calcular tamaño total del mundo en bytes
long long calculateWorldSize(const std::string& worldPath) {
    long long totalSize = 0;
    try {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(worldPath)) {
            if (entry.is_regular_file()) {
                totalSize += entry.file_size();
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "⚠️ Error al calcular tamaño del mundo: " << e.what() << std::endl;
    }
    return totalSize;
}

// Formatear tamaño de archivo a formato legible (KB, MB, GB)
std::string formatFileSize(long long bytes) {
    const long long KB = 1024;
    const long long MB = KB * 1024;
    const long long GB = MB * 1024;

    char buffer[64];
    if (bytes >= GB) {
        snprintf(buffer, sizeof(buffer), "%.1f GB", (double)bytes / GB);
    } else if (bytes >= MB) {
        snprintf(buffer, sizeof(buffer), "%.1f MB", (double)bytes / MB);
    } else if (bytes >= KB) {
        snprintf(buffer, sizeof(buffer), "%.1f KB", (double)bytes / KB);
    } else {
        snprintf(buffer, sizeof(buffer), "%lld bytes", bytes);
    }
    return std::string(buffer);
}

// Formatear tiempo de juego a formato legible (Xh Ym)
std::string formatPlaytime(float seconds) {
    int totalMinutes = (int)(seconds / 60.0f);
    int hours = totalMinutes / 60;
    int minutes = totalMinutes % 60;

    char buffer[64];
    if (hours > 0) {
        snprintf(buffer, sizeof(buffer), "%dh %dm", hours, minutes);
    } else {
        snprintf(buffer, sizeof(buffer), "%dm", minutes);
    }
    return std::string(buffer);
}

// Formatear timestamp a formato legible
std::string formatTimestamp(long long timestamp) {
    time_t time = (time_t)timestamp;
    struct tm* timeinfo = localtime(&time);

    char buffer[64];
    strftime(buffer, sizeof(buffer), "%d/%m/%Y %H:%M", timeinfo);
    return std::string(buffer);
}
