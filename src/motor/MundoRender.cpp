// ============================================================================
// ⭐ MUNDO: RENDER -- PASADAS DEL TERRENO, AGUA, CESPED Y MUSGO
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

    void World::granizoEnSuelo(const Vec3& jugador, float intensidad, float dt) {
        static uint32_t azar = 0x9E3779B9u;
        auto dado = [&]() { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5; return azar; };
        const float porSeg = GranizoSuelo::columnasPorSegundo(intensidad);
        if (porSeg > 0.0f) {
            granizoSinCaer = 0.0;
            granizoResto += porSeg * dt;
            int n = (int)granizoResto;
            granizoResto -= (float)n;
            if (n > 16) n = 16;
            for (int k = 0; k < n; ++k) {
                const uint32_t r = dado();
                const float ang = (float)(r & 0xFFFFu) / 65535.0f * 6.2831853f;
                const float rad = std::sqrt((float)((r >> 16) & 0xFFFFu) / 65535.0f) * GranizoSuelo::RADIO;
                const int x = (int)std::floor(jugador.x + std::cos(ang) * rad);
                const int z = (int)std::floor(jugador.z + std::sin(ang) * rad);
                // Lo primero al cielo de la columna (hasta 60 bloques sobre el jugador).
                int y = (std::min)(CHUNK_HEIGHT - 2, (int)jugador.y + 60);
                const int fondo = (std::max)(1, (int)jugador.y - 40);
                while (y > fondo && getBlock(x, y, z) == BLOCK_AIR) --y;
                if (y <= fondo) continue;
                const BlockType t = getBlock(x, y, z);
                // ⭐ CASI TODO EL TERRENO SON NIVELES (MEDIDO: con solo bloques
                // enteros, 557 de 557 columnas no tenian donde posarse). El
                // granizo se pone ENCIMA de las capas de la celda, en la misma
                // celda (celdaDeCapas: pasto 5 + granizo 1), y si esta llena,
                // en la de arriba.
                Capas cap = capasDe(t);
                if (cap.n > 0 && cap.total() < 8) {
                    if (materialDeCapa(cap.c[cap.n - 1].material) == BLOCK_GRANIZO) {
                        if (cap.c[cap.n - 1].octavos >= GranizoSuelo::NIVEL_MAX) continue;
                        cap.c[cap.n - 1].octavos += 1;
                    } else if (cap.n < MAX_CAPAS) {
                        cap.c[cap.n++] = { BLOCK_GRANIZO, 1 };
                    } else { ++granizoSinBase; continue; }
                    const BlockType nueva = celdaDeCapas(cap);
                    if (nueva != BLOCK_AIR) { setBlock(x, y, z, nueva); ++granizoPuestas; }
                    else ++granizoSinBase;
                } else if ((baseParaGranizo(t) || (cap.n > 0 && cap.total() >= 8)) && y + 1 < CHUNK_HEIGHT - 1) {
                    setBlock(x, y + 1, z, nivelGranizo(1));
                    ++granizoPuestas;
                } else {
                    ++granizoSinBase;
                }
            }
            return;
        }
        granizoSinCaer += dt;
        // --- El deshielo: 3 chunks cercanos por llamada, por turno ---
        const int pcx = (int)std::floor(jugador.x / (float)CHUNK_SIZE);
        const int pcz = (int)std::floor(jugador.z / (float)CHUNK_SIZE);
        static std::vector<Chunk*> cerca;
        cerca.clear();
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (!c || !c->isGenerated) continue;
            if (std::abs(par.first.x - pcx) > 4 || std::abs(par.first.z - pcz) > 4) continue;
            cerca.push_back(c);
        }
        if (cerca.empty()) return;
        for (int vuelta = 0; vuelta < 3; ++vuelta) {
            Chunk* c = cerca[cursorGranizo++ % cerca.size()];
            const int ox = c->position.x * CHUNK_SIZE, oz = c->position.z * CHUNK_SIZE;
            for (size_t s = 0; s < c->subchunks.size(); ++s) {
                const PalettedSubChunk& sc = c->subchunks[s];
                auto llevaGranizo = [](BlockType t) {
                    if (bloqueBaseDe(t) == BLOCK_GRANIZO) return true;
                    if (!esCeldaDeCapas(t)) return false;
                    const Capas k = capasDe(t);
                    for (int i = 0; i < k.n; ++i) if (materialDeCapa(k.c[i].material) == BLOCK_GRANIZO) return true;
                    return false;
                };
                bool con = false;
                for (size_t i = 0; i < sc.getPaletteSize() && !con; ++i)
                    con = llevaGranizo(sc.tipoDePaleta(i));
                if (!con) continue;
                for (int ly = 0; ly < SUBCHUNK_HEIGHT; ++ly)
                    for (int lx = 0; lx < CHUNK_SIZE; ++lx)
                        for (int lz = 0; lz < CHUNK_SIZE; ++lz) {
                            const BlockType t = sc.getBlock(lx, ly, lz);
                            if (!llevaGranizo(t)) continue;
                            const int x = ox + lx, y = (int)s * SUBCHUNK_HEIGHT + ly, z = oz + lz;
                            const int permitido = GranizoSuelo::nivelPermitido((float)granizoSinCaer,
                                                                               GranizoSuelo::hashCelda(x, y, z));
                            if (bloqueBaseDe(t) == BLOCK_GRANIZO) {
                                if (nivelDe(t) > permitido) { setBlock(x, y, z, nivelGranizo(permitido)); ++granizoFundidas; }
                                continue;
                            }
                            // En una celda de capas: solo baja la del granizo; lo de abajo queda igual.
                            Capas k = capasDe(t);
                            bool cambia = false;
                            for (int i = 0; i < k.n; ++i)
                                if (materialDeCapa(k.c[i].material) == BLOCK_GRANIZO && k.c[i].octavos > permitido) {
                                    k.c[i].octavos = permitido;
                                    cambia = true;
                                }
                            if (!cambia) continue;
                            const BlockType nueva = celdaDeCapas(k);
                            setBlock(x, y, z, nueva);
                            ++granizoFundidas;
                        }
            }
        }
    }

    // `soloPreparar`: hace la preparacion y vuelve sin dibujar.
    void World::dibujarCespedDenso(bool soloPreparar) {
        static const bool apagado = getenv("VW_SIN_CESPED") != nullptr;
        if (apagado || g_opciones[Opciones::DETALLE] == 0) return;
        if (!Render::pglUseProgram || !glGenBuffers) return;

        typedef void (APIENTRY *PFN_DrawInst)(GLenum, GLint, GLsizei, GLsizei);
        typedef void (APIENTRY *PFN_Divisor)(GLuint, GLuint);
        typedef void (APIENTRY *PFN_Attrib4f)(GLuint, GLfloat, GLfloat, GLfloat, GLfloat);
        typedef void (APIENTRY *PFN_DrawElemInst)(GLenum, GLsizei, GLenum, const void*, GLsizei);
        struct Estado { bool listo = false, roto = false; GLuint prog = 0, vbo = 0, vboInst = 0;
                        GLuint ibo = 0;   // 2026-12-15: los indices de las hojas con tramos
                        GLint uTiempo = -1, uAncho = -1, uNum = -1, uEmp = -1;
                        GLint uForma = -1;
                        GLint uCara = -1;
                        NieblaShader niebla;
                        PFN_DrawInst dibujar = nullptr; PFN_Divisor divisor = nullptr;
                        PFN_DrawElemInst dibujarIdx = nullptr;
                        PFN_Attrib4f attrib4f = nullptr; };
        static Estado e;
        if (e.roto) return;
        enum { A_POS = 0, A_DATOS = 1, A_LADO = 2, A_COLOR = 3, A_INST0 = 4, A_INST1 = 5, A_ANCHO = 6 };
        const GLenum ELEMENTOS = 0x8893;   // GL_ELEMENT_ARRAY_BUFFER (gl/GL.h es 1.1)
        if (!e.listo) {
            const auto tPreparar = std::chrono::steady_clock::now();
            e.roto = true;   // si algo falla abajo, no se reintenta cada cuadro
            auto get = [](const char* n) { return (void*)wglGetProcAddress(n); };
            e.dibujar  = (PFN_DrawInst)get("glDrawArraysInstanced");
            if (!e.dibujar) e.dibujar = (PFN_DrawInst)get("glDrawArraysInstancedARB");
            e.divisor  = (PFN_Divisor)get("glVertexAttribDivisor");
            if (!e.divisor) e.divisor = (PFN_Divisor)get("glVertexAttribDivisorARB");
            e.dibujarIdx = (PFN_DrawElemInst)get("glDrawElementsInstanced");
            if (!e.dibujarIdx) e.dibujarIdx = (PFN_DrawElemInst)get("glDrawElementsInstancedARB");
            e.attrib4f = (PFN_Attrib4f)get("glVertexAttrib4f");
            if (!e.attrib4f) return;
            // Con la cache de programas (ver Render::programaConCache): antes se
            // compilaba aqui, en el primer cuadro dentro del mundo.
            e.prog = Render::programaConCache(Cesped::VERTEX_SHADER, Cesped::FRAGMENT_SHADER, "CESPED", [](GLuint pr) {
                Render::pglBindAttribLocation(pr, A_POS,   "aPos");
                Render::pglBindAttribLocation(pr, A_DATOS, "aDatos");
                Render::pglBindAttribLocation(pr, A_LADO,  "aLado");
                Render::pglBindAttribLocation(pr, A_COLOR, "aColor");
                Render::pglBindAttribLocation(pr, A_INST0, "aInst0");
                Render::pglBindAttribLocation(pr, A_INST1, "aInst1");
                Render::pglBindAttribLocation(pr, A_ANCHO, "aAncho");
            });
            if (!e.prog) return;
            e.niebla.cargar(e.prog);
            e.uTiempo = Render::pglGetUniformLocation(e.prog, "uTiempo");
            e.uAncho  = Render::pglGetUniformLocation(e.prog, "uAncho");
            e.uNum    = Render::pglGetUniformLocation(e.prog, "uNumEmpuje");
            e.uEmp    = Render::pglGetUniformLocation(e.prog, "uEmpuje");
            e.uForma  = Render::pglGetUniformLocation(e.prog, "uForma");
            e.uCara   = Render::pglGetUniformLocation(e.prog, "uCara");

            // Las texturas de las que nacen las fibras, al derecho (fila 0 =
            // arriba): el volteo de OpenGL se apaga solo para este hilo y se
            // devuelve como estaba.
            stbi_set_flip_vertically_on_load_thread(0);
            Cesped::Imagen arriba, costado;
            int c = 0;
            unsigned char* pxArriba = stbi_load(gamePath("resourcepacks/Textures/Blocks/Bloque de Pasto UP.png").c_str(),
                                                &arriba.w, &arriba.h, &c, STBI_rgb_alpha);
            unsigned char* pxCostado = stbi_load(gamePath("resourcepacks/Textures/Blocks/Bloque de pasto.png").c_str(),
                                                 &costado.w, &costado.h, &c, STBI_rgb_alpha);
            stbi_set_flip_vertically_on_load_thread(1);
            arriba.pixels = pxArriba;
            costado.pixels = pxCostado;
            const auto t0 = std::chrono::steady_clock::now();
            const std::vector<Cesped::Vtx> parche = Cesped::construirParche(arriba, costado);
            const double msParche = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const float verdeArriba = Cesped::fraccionVerde(arriba), verdeCostado = Cesped::fraccionVerde(costado);
            // ⭐ EL SUELO, HORNEADO DESDE LAS FIBRAS (Cesped::hornearArriba): las
            // caras del bloque de pasto dejan de mostrar los PNG y muestran la
            // foto del cesped 3D sobre la tierra. Se lee la tierra al derecho.
            Cesped::Imagen tierra;
            stbi_set_flip_vertically_on_load_thread(0);
            unsigned char* pxTierra = stbi_load(gamePath("resourcepacks/Textures/Blocks/Bloque de Tierra.png").c_str(),
                                                &tierra.w, &tierra.h, &c, STBI_rgb_alpha);
            stbi_set_flip_vertically_on_load_thread(1);
            tierra.pixels = pxTierra;
            float cubArriba = 0.0f, cubCostado = 0.0f;
            const auto tH = std::chrono::steady_clock::now();
            const std::vector<uint8_t> hArriba = Cesped::hornearArriba(parche, tierra, Cesped::HORNEO_N, 24000, &cubArriba);
            const std::vector<uint8_t> hCostado = Cesped::hornearCostado(parche, tierra, Cesped::HORNEO_N, &cubCostado);
            const double msHorneo = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tH).count();
            if (pxTierra) stbi_image_free(pxTierra);
            bool horneado = false;
            if (g_textureManager) {
                const GLuint ta = g_textureManager->loadTexturePixels(Cesped::NOMBRE_ARRIBA, Cesped::HORNEO_N, Cesped::HORNEO_N, hArriba.data());
                const GLuint tc = g_textureManager->loadTexturePixels(Cesped::NOMBRE_COSTADO, Cesped::HORNEO_N, Cesped::HORNEO_N, hCostado.data());
                g_textureManager->heredarCapa(ta, "Bloque de Pasto UP.png", Cesped::HORNEO_N, Cesped::HORNEO_N, hArriba.data());
                g_textureManager->heredarCapa(tc, "Bloque de pasto.png", Cesped::HORNEO_N, Cesped::HORNEO_N, hCostado.data());
                for (GLuint t : { ta, tc }) {   // se repiten en las caras fusionadas del greedy
                    if (!t) continue;
                    glBindTexture(GL_TEXTURE_2D, t);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                }
                glBindTexture(GL_TEXTURE_2D, tc);   // la ultima atada, como cree la cache de binds
                horneado = ta && tc;
            }
            std::cout << "[CESPED] Suelo horneado desde las fibras en " << (int)msHorneo << " ms: arriba "
                      << (int)(cubArriba * 100) << "% cubierto, costado " << (int)(cubCostado * 100) << "%"
                      << (horneado ? "" : " (NO se pudo registrar: quedan los PNG)") << std::endl;
            if (pxArriba) stbi_image_free(pxArriba);
            if (pxCostado) stbi_image_free(pxCostado);

            glGenBuffers(1, &e.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
            glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(parche.size() * sizeof(Cesped::Vtx)),
                         parche.data(), GL_STATIC_DRAW);
            glGenBuffers(1, &e.vboInst);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            // Los indices de las hojas con tramos (Cesped::construirIndices). Sin
            // glDrawElementsInstanced, todo se dibuja como triangulos (seg = 1).
            if (e.dibujarIdx) {
                const std::vector<uint16_t> ix = Cesped::construirIndices();
                glGenBuffers(1, &e.ibo);
                glBindBuffer(ELEMENTOS, e.ibo);
                glBufferData(ELEMENTOS, (ptrdiff_t)(ix.size() * sizeof(uint16_t)), ix.data(), GL_STATIC_DRAW);
                glBindBuffer(ELEMENTOS, 0);
            }
            e.roto = false; e.listo = true;
            g_cespedActivo.store(true);
            g_generacionTexturas.fetch_add(1);   // las caches de textura por bloque, de nuevo
            // Los chunks ya mallados llevan aun la cara verde del bloque de pasto y
            // las briznas del mallador: se rehacen una vez, ya como tierra.
            // (Preparado antes de mallar, no hay casi ninguno: ver
            // prepararCespedDenso. `remallados` lo dice en el log.)
            int remallados = 0;
            for (auto& kv : chunks)
                if (kv.second && kv.second->isGenerated) { kv.second->needsRebuild = true; ++remallados; }
            std::cout << "[CESPED] Listo: " << Cesped::FIBRAS << " fibras arriba + " << Cesped::FIBRAS_PARED
                      << " por pared" << (e.ibo ? ", de cerca hojas de 3 tramos" : ", solo triangulos") << "; verde arriba " << (int)(verdeArriba * 100) << "%, costado "
                      << (int)(verdeCostado * 100) << "%; parche en " << (int)msParche << " ms, "
                      << ((e.dibujar && e.divisor) ? "con instancing" : "SIN instancing (una llamada por bloque)")
                      << "; preparado en " << (long long)std::chrono::duration<double, std::micro>(
                             std::chrono::steady_clock::now() - tPreparar).count()
                      << " us" << (soloPreparar ? " (antes de mallar)" : " (primer cuadro)")
                      << ", chunks a remallar " << remallados << std::endl;
            marcaDeArranque("  cesped 3D listo (shader, suelo horneado, parche)");
        }
        if (soloPreparar) return;

        // ---- Las instancias de este cuadro, repartidas por anillo ----
        // Se miran los chunks que pueden tener pasto a menos de RADIO, y de cada
        // bloque: distancia y si cae delante de la camara (un cono generoso:
        // lo de detras no se manda a la GPU). Los bloques con alguna pared al
        // aire van ademas a la lista de paredes: un bloque de llano no gasta ni
        // un vertice en ellas.
        // ⭐ LA CALIDAD ADAPTATIVA: un cuadro mas para el control (objetivo, el
        // FPS MINIMO de las opciones). Ver render/CalidadAdaptativa.h.
        {
            static double tAnt = -1.0;
            const double t = glfwGetTime();
            // VW_CESPED_Q=0.34..1: calidad FIJA (A/B de rendimiento sin el control).
            static const float qFija = getenv("VW_CESPED_Q") ? (float)atof(getenv("VW_CESPED_Q")) : -1.0f;
            if (qFija > 0.0f) g_calidadCesped.q = (std::min)(1.0f, qFija);
            else if (tAnt > 0.0) g_calidadCesped.cuadro((float)(t - tAnt), (float)Opciones::fpsMinimo(g_opciones));
            tAnt = t;
            static double tLog = 0.0;
            if (t - tLog > 5.0) {
                tLog = t;
                std::cout << "[CESPED] calidad " << (int)(g_calidadCesped.q * 100.0f) << "% (cuadro medio "
                          << g_calidadCesped.msMedio << " ms, objetivo " << Opciones::fpsMinimo(g_opciones) << " FPS)" << std::endl;
            }
        }
        const float px = g_hojaJugadorX, py = g_hojaJugadorY, pz = g_hojaJugadorZ;   // los ojos
        // Las paredes, por anillo Y por lado: cada lado se dibuja aparte, solo con
        // los bloques que lo tienen al aire y de cara a la camara.
        static std::vector<float> anillo[Cesped::NUM_ANILLOS], pared[Cesped::NUM_ANILLOS][4];
        // DETALLE MEDIO: cada bloque, con el detalle del anillo siguiente.
        const int bajar = g_opciones[Opciones::DETALLE] >= 2 ? 0 : 1;

        // ⭐ LA LISTA NO SE REHACE CADA CUADRO. Recorrer miles de bloques, ordenarlos
        // por anillo y subirlos a la GPU solo hace falta si cambio algo: el jugador
        // se movio 30 cm, la camara giro ~5 grados, algun chunk cambio su cesped, o
        // hay pasto creciendo. Si no, se dibuja lo que ya esta en la GPU. Para que
        // un giro pequeno no deje huecos en los bordes de la pantalla, el recorte
        // por camara lleva margen (crece con la distancia: 5 grados a d metros).
        float mvC[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, mvC);
        const float vfx = -mvC[2], vfy = -mvC[6], vfz = -mvC[10];
        static float cPx = 1e9f, cPy = 0.0f, cPz = 0.0f, cFx = 0.0f, cFy = 0.0f, cFz = 0.0f;
        static unsigned cVer = ~0u;
        static int cBajar = -1;
        static bool hayCreciendo = false;
        // MEDIDO (2026-12-08, "que valla a 1000 fps"): mientras un chunk recien
        // cargado hacia crecer su pasto, la lista ENTERA (todo el pasto hasta 40 m)
        // se rehacia y se subia a la GPU cada cuadro. El crecimiento dura un par de
        // segundos: con rehacerla 10 veces por segundo se ve igual de suave.
        static double tCrecio = 0.0;
        const bool tocaCrecer = hayCreciendo && glfwGetTime() - tCrecio > 0.1;
        if (tocaCrecer) tCrecio = glfwGetTime();
        const unsigned ver = g_cespedVersion.load();
        const bool rehacer = tocaCrecer || ver != cVer || bajar != cBajar ||
            (px - cPx) * (px - cPx) + (py - cPy) * (py - cPy) + (pz - cPz) * (pz - cPz) > 0.09f ||
            vfx * cFx + vfy * cFy + vfz * cFz < 0.996f;
        const auto tListaIni = std::chrono::steady_clock::now();
        if (rehacer) {
        cPx = px; cPy = py; cPz = pz; cFx = vfx; cFy = vfy; cFz = vfz; cVer = ver; cBajar = bajar;
        hayCreciendo = false;
        const double ahoraC = glfwGetTime();
        VistaGL fr; fr.tomar();
        for (auto& a : anillo) a.clear();
        for (auto& a : pared) for (auto& l : a) l.clear();
        const int R = (int)std::ceil(Cesped::RADIO / (float)CHUNK_SIZE) + 1;
        const int ccx = (int)std::floor(px / (float)CHUNK_SIZE), ccz = (int)std::floor(pz / (float)CHUNK_SIZE);
        const float R2 = Cesped::RADIO * Cesped::RADIO;
        for (int dx = -R; dx <= R; ++dx)
            for (int dz = -R; dz <= R; ++dz) {
                // El chunk entero fuera del radio: ni se abre.
                const float bx0 = (float)((ccx + dx) * CHUNK_SIZE), bz0 = (float)((ccz + dz) * CHUNK_SIZE);
                const float qx = (std::max)(bx0, (std::min)(px, bx0 + CHUNK_SIZE)) - px;
                const float qz = (std::max)(bz0, (std::min)(pz, bz0 + CHUNK_SIZE)) - pz;
                if (qx * qx + qz * qz > R2) continue;
                Chunk* c = getChunk(Vec3i(ccx + dx, 0, ccz + dz));
                if (!c) continue;
                std::lock_guard<std::mutex> l(c->cespedMutex);
                const std::vector<float>& v = c->cesped;
                // Pasto recien llegado: crece desde el suelo (no aparece de golpe).
                const float crece = c->cespedNace < 0.0 ? 1.0f
                    : CalidadAdaptativa::crecimiento((float)(ahoraC - c->cespedNace));
                if (crece < 1.0f) hayCreciendo = true;
                for (size_t i = 0; i + 7 < v.size(); i += 8) {
                    const float ax = v[i] + 0.5f - px, ay = v[i + 1] - py, az = v[i + 2] + 0.5f - pz;
                    const float d2 = ax * ax + az * az;
                    if (d2 > R2) continue;
                    const float d = std::sqrt(d2 + ay * ay);
                    // Fuera de la pantalla: ni se manda (esfera del bloque con su pasto).
                    if (d > 1.5f && !fr.ve(v[i] + 0.5f, v[i + 1] + 0.3f, v[i + 2] + 0.5f, 1.3f + 0.09f * d)) continue;
                    int a = Cesped::anilloDe(d);
                    if (a < 0) continue;
                    a = (std::min)(a + bajar, Cesped::NUM_ANILLOS - 1);
                    anillo[a].insert(anillo[a].end(), v.begin() + i, v.begin() + i + 8);
                    if (crece < 1.0f) anillo[a].back() *= (std::max)(0.02f, crece);
                    if (((int)v[i + 3] & 15) != 0) {   // (encima de los 4 bits va el nivel)
                        // Solo las paredes que dan hacia la camara (con 0.3 de margen:
                        // la fibra sale de la pared y se asoma por arriba).
                        int vis = 0;
                        if (px < v[i] + 0.3f)     vis |= Cesped::LADO_XMENOS;
                        if (px > v[i] + 0.7f)     vis |= Cesped::LADO_XMAS;
                        if (pz < v[i + 2] + 0.3f) vis |= Cesped::LADO_ZMENOS;
                        if (pz > v[i + 2] + 0.7f) vis |= Cesped::LADO_ZMAS;
                        const int lados = (int)v[i + 3] & vis;
                        for (int l = 0; l < 4; ++l)
                            if (lados & (1 << l)) {
                                pared[a][l].insert(pared[a][l].end(), v.begin() + i, v.begin() + i + 8);
                                if (crece < 1.0f) pared[a][l].back() *= (std::max)(0.02f, crece);
                            }
                    }
                }
            }
        }   // if (rehacer)
        g_usPastoLista += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tListaIni).count();
        if (rehacer) ++g_nPastoRehecho;

        const GLboolean cullAntes = glIsEnabled(GL_CULL_FACE);
        if (cullAntes) glDisable(GL_CULL_FACE);   // la fibra se ve por las dos caras
        // Los arreglos fijos que el terreno deja encendidos chocan con el atributo
        // generico 0 en algunos drivers: fuera mientras dure, y se devuelven.
        const GLboolean arrV = glIsEnabled(GL_VERTEX_ARRAY), arrC = glIsEnabled(GL_COLOR_ARRAY),
                        arrT = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        Render::pglUseProgram(e.prog);
        Render::pglUniform1f(e.uTiempo, g_tiempoMata);
        e.niebla.poner();
        // Los empujes van por anillo (empujesDeBanda): ver `tramo`.
        float empAnillo[24 * 4];
        auto empujesAnillo = [&](int a) {
            const float lo = a == 0 ? 0.0f : Cesped::ANILLOS[a - 1].hasta, hi = Cesped::ANILLOS[a].hasta;
            float formaAnillo[24 * 4];
            const int n = Render::pglUniform4fv ? empujesDeBanda(lo, hi, px, pz, empAnillo, formaAnillo) : 0;
            Render::pglUniform1i(e.uNum, n);
            if (n > 0) { Render::pglUniform4fv(e.uEmp, n, empAnillo); Render::pglUniform4fv(e.uForma, n, formaAnillo); }
        };

        glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
        const GLsizei paso = sizeof(Cesped::Vtx);
        Render::pglEnableVertexAttribArray(A_POS);
        Render::pglEnableVertexAttribArray(A_DATOS);
        Render::pglEnableVertexAttribArray(A_LADO);
        Render::pglEnableVertexAttribArray(A_COLOR);
        Render::pglEnableVertexAttribArray(A_ANCHO);
        Render::pglVertexAttribPointer(A_POS,   3, GL_FLOAT, GL_FALSE, paso, (const void*)0);
        Render::pglVertexAttribPointer(A_DATOS, 2, GL_FLOAT, GL_FALSE, paso, (const void*)(3 * sizeof(float)));
        Render::pglVertexAttribPointer(A_LADO,  3, GL_FLOAT, GL_FALSE, paso, (const void*)(5 * sizeof(float)));
        Render::pglVertexAttribPointer(A_COLOR, 4, GL_FLOAT, GL_FALSE, paso, (const void*)(8 * sizeof(float)));
        Render::pglVertexAttribPointer(A_ANCHO, 3, GL_FLOAT, GL_FALSE, paso, (const void*)(12 * sizeof(float)));

        const bool conInstancias = e.dibujar && e.divisor;
        int bloquesDibujados = 0;
        if (conInstancias) {
            // Todas las instancias en un solo envio; cada tramo apunta a lo suyo. Solo
            // se rehace y se sube cuando la lista cambio (ver `rehacer`).
            static std::vector<float> todo;
            static size_t inicio[Cesped::NUM_ANILLOS], inicioP[Cesped::NUM_ANILLOS][4];
            if (rehacer) {
            todo.clear();
            for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) {
                inicio[a] = todo.size();  todo.insert(todo.end(), anillo[a].begin(), anillo[a].end());
                for (int l = 0; l < 4; ++l) {
                    inicioP[a][l] = todo.size(); todo.insert(todo.end(), pared[a][l].begin(), pared[a][l].end());
                }
            }
            if (!todo.empty()) {
                glBindBuffer(GL_ARRAY_BUFFER, e.vboInst);
                glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(todo.size() * sizeof(float)), nullptr, 0x88E8 /* GL_DYNAMIC_DRAW */);
                glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(todo.size() * sizeof(float)), todo.data(), 0x88E8 /* GL_DYNAMIC_DRAW */);
            }
            }   // if (rehacer)
            if (!todo.empty()) {
                glBindBuffer(GL_ARRAY_BUFFER, e.vboInst);
                Render::pglEnableVertexAttribArray(A_INST0);
                Render::pglEnableVertexAttribArray(A_INST1);
                e.divisor(A_INST0, 1);
                e.divisor(A_INST1, 1);
                const GLsizei pasoI = Cesped::FLOATS_INSTANCIA * sizeof(float);
                // ⭐ 2026-12-15: `seg` > 1 dibuja las MISMAS fibras como hojas con
                // tramos (indexadas: ver Cesped::construirIndices); 1, el triangulo.
                auto tramo = [&](size_t ini, size_t floats, GLint primero, int fibras, float ancho, int seg, bool esPared) {
                    const GLsizei n = (GLsizei)(floats / Cesped::FLOATS_INSTANCIA);
                    if (n == 0 || fibras == 0) return;
                    const size_t off = ini * sizeof(float);
                    Render::pglVertexAttribPointer(A_INST0, 4, GL_FLOAT, GL_FALSE, pasoI, (const void*)off);
                    Render::pglVertexAttribPointer(A_INST1, 4, GL_FLOAT, GL_FALSE, pasoI, (const void*)(off + 4 * sizeof(float)));
                    Render::pglUniform1f(e.uAncho, ancho);
                    if (seg > 1 && e.ibo)
                        e.dibujarIdx(GL_TRIANGLES, (GLsizei)(fibras * Cesped::indicesPorFibra(seg)), GL_UNSIGNED_SHORT,
                                     (const void*)((size_t)Cesped::primerIndice(seg, esPared) * sizeof(uint16_t)), n);
                    else
                        e.dibujar(GL_TRIANGLES, primero, (GLsizei)(fibras * 3), n);
                };
                if (e.ibo) glBindBuffer(ELEMENTOS, e.ibo);
                // A/B: VW_CESPED_SEG=1 todo triangulos (como antes), =2 hojas de 2 tramos como mucho.
                static const int segMax = getenv("VW_CESPED_SEG") ? atoi(getenv("VW_CESPED_SEG")) : 3;
                for (int a = 0; a < Cesped::NUM_ANILLOS; ++a) {
                    const Cesped::Anillo& an = Cesped::ANILLOS[a];
                    if (!anillo[a].empty()) empujesAnillo(a);
                    // A/B de rendimiento: VW_CESPED_PRUEBA=1 sin paredes, =2 sin arriba.
                    static const int prueba = getenv("VW_CESPED_PRUEBA") ? atoi(getenv("VW_CESPED_PRUEBA")) : 0;
                    // La calidad adaptativa: menos fibras y mas anchas, misma cobertura;
                    // y antes, hojas mas simples (Cesped::segmentosConCalidad).
                    const int nA = g_calidadCesped.fibras(an.fibras), nP = g_calidadCesped.fibras(an.pared);
                    const int seg = Cesped::segmentosConCalidad(an.seg, g_calidadCesped.q, segMax);
                    if (!(prueba & 2)) tramo(inicio[a], anillo[a].size(), 0, nA, an.ancho * g_calidadCesped.ancho(an.fibras, nA), seg, false);
                    if (!(prueba & 1)) for (int l = 0; l < 4; ++l)
                        if (!pared[a][l].empty()) { Render::pglUniform1f(e.uCara, (float)(l + 1));
                        tramo(inicioP[a][l], pared[a][l].size(), Cesped::primeroDePared(l + 1), nP,
                              an.ancho * g_calidadCesped.ancho(an.pared, nP), seg, true); }
                    bloquesDibujados += (int)(anillo[a].size() / Cesped::FLOATS_INSTANCIA);
                }
                if (e.ibo) glBindBuffer(ELEMENTOS, 0);   // sin VAO: no dejarlo atado a los demas
                e.divisor(A_INST0, 0);
                e.divisor(A_INST1, 0);
                Render::pglDisableVertexAttribArray(A_INST0);
                Render::pglDisableVertexAttribArray(A_INST1);
            }
        } else {
            // Sin instancing: hasta 16 m, un bloque por llamada y como mucho con
            // el detalle del anillo 2 (100 000 fibras por bloque sin instancing
            // serian demasiado por llamada).
            for (int a = 0; a < 5; ++a) {
                const Cesped::Anillo& an = Cesped::ANILLOS[(std::max)(a, 2)];
                empujesAnillo(a);
                Render::pglUniform1f(e.uAncho, an.ancho);
                const std::vector<float>& v = anillo[a];
                for (size_t i = 0; i + 7 < v.size(); i += 8) {
                    e.attrib4f(A_INST0, v[i], v[i + 1], v[i + 2], v[i + 3]);
                    e.attrib4f(A_INST1, v[i + 4], v[i + 5], v[i + 6], v[i + 7]);
                    glDrawArrays(GL_TRIANGLES, 0, an.fibras * 3);
                    for (int l = 0; l < 4; ++l)
                        if ((int)v[i + 3] & (1 << l)) { Render::pglUniform1f(e.uCara, (float)(l + 1)); glDrawArrays(GL_TRIANGLES, Cesped::primeroDePared(l + 1), an.pared * 3); }
                    ++bloquesDibujados;
                }
            }
        }
        g_cespedBloquesCuadro = bloquesDibujados;

        Render::pglDisableVertexAttribArray(A_POS);
        Render::pglDisableVertexAttribArray(A_DATOS);
        Render::pglDisableVertexAttribArray(A_LADO);
        Render::pglDisableVertexAttribArray(A_COLOR);
        Render::pglDisableVertexAttribArray(A_ANCHO);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        Render::pglUseProgram(0);
        if (arrV) glEnableClientState(GL_VERTEX_ARRAY);
        if (arrC) glEnableClientState(GL_COLOR_ARRAY);
        if (arrT) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        if (cullAntes) glEnable(GL_CULL_FACE);
    }

    void World::dibujarMusgoGPU(bool soloPreparar) {
        static const bool apagado = getenv("VW_SIN_MUSGO") != nullptr;
        if (apagado || !g_cespedActivo.load() || g_opciones[Opciones::DETALLE] == 0) return;
        typedef void (APIENTRY *PFN_DrawInst)(GLenum, GLint, GLsizei, GLsizei);
        typedef void (APIENTRY *PFN_Divisor)(GLuint, GLuint);
        struct Estado { bool listo = false, roto = false; GLuint prog = 0, vbo = 0, vboInst = 0;
                        GLint uTiempo = -1, uDias = -1, uAncho = -1, uNum = -1, uEmp = -1;
                        NieblaShader niebla;
                        PFN_DrawInst dibujar = nullptr; PFN_Divisor divisor = nullptr; };
        static Estado e;
        if (e.roto) return;
        enum { A_CARA = 0, A_AZAR = 1, A_I0 = 2, A_I1 = 3, A_I2 = 4 };
        if (!e.listo) {
            e.roto = true;
            auto get = [](const char* n) { return (void*)wglGetProcAddress(n); };
            e.dibujar = (PFN_DrawInst)get("glDrawArraysInstanced");
            if (!e.dibujar) e.dibujar = (PFN_DrawInst)get("glDrawArraysInstancedARB");
            e.divisor = (PFN_Divisor)get("glVertexAttribDivisor");
            if (!e.divisor) e.divisor = (PFN_Divisor)get("glVertexAttribDivisorARB");
            if (!e.dibujar || !e.divisor) { std::cout << "[MUSGO] Sin instancing: se queda el musgo del mallador" << std::endl; return; }
            // Con la cache de programas (ver Render::programaConCache).
            e.prog = Render::programaConCache(MusgoGPU::VERTEX_SHADER, MusgoGPU::FRAGMENT_SHADER, "MUSGO", [](GLuint pr) {
                Render::pglBindAttribLocation(pr, A_CARA, "aCara");
                Render::pglBindAttribLocation(pr, A_AZAR, "aAzar");
                Render::pglBindAttribLocation(pr, A_I0, "aInst0");
                Render::pglBindAttribLocation(pr, A_I1, "aInst1");
                Render::pglBindAttribLocation(pr, A_I2, "aInst2");
            });
            if (!e.prog) return;
            e.niebla.cargar(e.prog);
            e.uTiempo = Render::pglGetUniformLocation(e.prog, "uTiempo");
            e.uDias   = Render::pglGetUniformLocation(e.prog, "uDias");
            e.uAncho  = Render::pglGetUniformLocation(e.prog, "uAncho");
            e.uNum    = Render::pglGetUniformLocation(e.prog, "uNumEmpuje");
            e.uEmp    = Render::pglGetUniformLocation(e.prog, "uEmpuje");
            const std::vector<MusgoGPU::Vtx> parche = MusgoGPU::construirParche();
            glGenBuffers(1, &e.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
            glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(parche.size() * sizeof(MusgoGPU::Vtx)), parche.data(), GL_STATIC_DRAW);
            glGenBuffers(1, &e.vboInst);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            e.roto = false; e.listo = true;
            std::cout << "[MUSGO] Listo: " << MusgoGPU::FIBRAS << " fibras por cara, formas y crecimiento en el shader" << std::endl;
            marcaDeArranque("  musgo listo (shader)");
        }
        if (soloPreparar) return;

        const float px = g_hojaJugadorX, py = g_hojaJugadorY, pz = g_hojaJugadorZ;
        static std::vector<float> anillo[MusgoGPU::NUM_ANILLOS];
        const int bajar = g_opciones[Opciones::DETALLE] >= 2 ? 0 : 1;
        const int F = MusgoGPU::FLOATS_INSTANCIA;
        // ⭐ LA LISTA DEL MUSGO SE GUARDA. MEDIDO (2026-12-08, PEDIDO: "optimizalo
        // tanto que valla a 1000 fps"): cada cuadro se recorria TODO el musgo del
        // radio, con su prueba de vista una por una, y se volvia a subir a la GPU,
        // aunque nada se hubiera movido. Como el cesped: solo se rehace si el
        // jugador anda 30 cm, gira la vista o cambia el musgo de algun chunk.
        float mvM[16];
        glGetFloatv(GL_MODELVIEW_MATRIX, mvM);
        const float mfx = -mvM[2], mfy = -mvM[6], mfz = -mvM[10];
        static float mPx = 1e9f, mPy = 0.0f, mPz = 0.0f, mFx = 0.0f, mFy = 0.0f, mFz = 0.0f;
        static unsigned mVer = ~0u;
        static int mBajar = -1;
        const unsigned verM = g_cespedVersion.load();
        const bool rehacerM = verM != mVer || bajar != mBajar ||
            (px - mPx) * (px - mPx) + (py - mPy) * (py - mPy) + (pz - mPz) * (pz - mPz) > 0.09f ||
            mfx * mFx + mfy * mFy + mfz * mFz < 0.996f;
        static std::vector<float> todo;
        static size_t inicio[MusgoGPU::NUM_ANILLOS];
        if (rehacerM) {
        mPx = px; mPy = py; mPz = pz; mFx = mfx; mFy = mfy; mFz = mfz; mVer = verM; mBajar = bajar;
        VistaGL fr; fr.tomar();
        for (auto& a : anillo) a.clear();
        const int R = (int)std::ceil(MusgoGPU::RADIO / (float)CHUNK_SIZE) + 1;
        const int ccx = (int)std::floor(px / (float)CHUNK_SIZE), ccz = (int)std::floor(pz / (float)CHUNK_SIZE);
        const float R2 = MusgoGPU::RADIO * MusgoGPU::RADIO;
        for (int dx = -R; dx <= R; ++dx)
            for (int dz = -R; dz <= R; ++dz) {
                const float bx0 = (float)((ccx + dx) * CHUNK_SIZE), bz0 = (float)((ccz + dz) * CHUNK_SIZE);
                const float qx = (std::max)(bx0, (std::min)(px, bx0 + CHUNK_SIZE)) - px;
                const float qz = (std::max)(bz0, (std::min)(pz, bz0 + CHUNK_SIZE)) - pz;
                if (qx * qx + qz * qz > R2) continue;
                Chunk* c = getChunk(Vec3i(ccx + dx, 0, ccz + dz));
                if (!c) continue;
                std::lock_guard<std::mutex> l(c->cespedMutex);
                const std::vector<float>& v = c->musgo;
                for (size_t i = 0; i + F - 1 < v.size(); i += F) {
                    const float ax = v[i] + 0.5f - px, ay = v[i + 1] + 0.5f - py, az = v[i + 2] + 0.5f - pz;
                    const float d2 = ax * ax + ay * ay + az * az;
                    if (d2 > R2) continue;
                    const float d = std::sqrt(d2);
                    // La cara de espaldas a la camara no se ve: fuera (la mitad, de media).
                    { const int cara = (int)v[i + 3];
                      if ((cara == 1 && px > v[i] + 0.15f) || (cara == 2 && px < v[i] + 0.85f) ||
                          (cara == 3 && pz > v[i + 2] + 0.15f) || (cara == 4 && pz < v[i + 2] + 0.85f)) continue; }
                    if (d > 1.5f && !fr.ve(v[i] + 0.5f, v[i + 1] + 0.5f, v[i + 2] + 0.5f, 1.0f)) continue;
                    int a = MusgoGPU::anilloDe(d);
                    if (a < 0) continue;
                    a = (std::min)(a + bajar, MusgoGPU::NUM_ANILLOS - 1);
                    anillo[a].insert(anillo[a].end(), v.begin() + i, v.begin() + i + F);
                }
            }
        todo.clear();
        for (int a = 0; a < MusgoGPU::NUM_ANILLOS; ++a) { inicio[a] = todo.size(); todo.insert(todo.end(), anillo[a].begin(), anillo[a].end()); }
        }   // if (rehacerM)
        if (todo.empty()) return;

        const GLboolean cullAntes = glIsEnabled(GL_CULL_FACE);
        if (cullAntes) glDisable(GL_CULL_FACE);
        const GLboolean arrV = glIsEnabled(GL_VERTEX_ARRAY), arrC = glIsEnabled(GL_COLOR_ARRAY),
                        arrT = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        Render::pglUseProgram(e.prog);
        Render::pglUniform1f(e.uTiempo, g_tiempoMata);
        e.niebla.poner();
        Render::pglUniform1f(e.uDias, (float)(g_horaDelMundoSegundos / SEGUNDOS_POR_DIA));

        glBindBuffer(GL_ARRAY_BUFFER, e.vbo);
        const GLsizei paso = sizeof(MusgoGPU::Vtx);
        Render::pglEnableVertexAttribArray(A_CARA);
        Render::pglEnableVertexAttribArray(A_AZAR);
        Render::pglVertexAttribPointer(A_CARA, 3, GL_FLOAT, GL_FALSE, paso, (const void*)0);
        Render::pglVertexAttribPointer(A_AZAR, 3, GL_FLOAT, GL_FALSE, paso, (const void*)(3 * sizeof(float)));

        glBindBuffer(GL_ARRAY_BUFFER, e.vboInst);
        if (rehacerM) {   // solo se sube cuando cambia
        glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(todo.size() * sizeof(float)), nullptr, 0x88E0 /* GL_STREAM_DRAW */);
        glBufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(todo.size() * sizeof(float)), todo.data(), 0x88E0);
        }
        Render::pglEnableVertexAttribArray(A_I0);
        Render::pglEnableVertexAttribArray(A_I1);
        Render::pglEnableVertexAttribArray(A_I2);
        e.divisor(A_I0, 1); e.divisor(A_I1, 1); e.divisor(A_I2, 1);
        const GLsizei pasoI = F * sizeof(float);
        float empAnillo[24 * 4];
        static const float ANCHO[MusgoGPU::NUM_ANILLOS] = { 1.0f, 1.5f, 2.2f, 3.4f, 5.5f, 9.0f };
        for (int a = 0; a < MusgoGPU::NUM_ANILLOS; ++a) {
            const GLsizei n = (GLsizei)(anillo[a].size() / F);
            if (n == 0) continue;
            const float lo = a == 0 ? 0.0f : MusgoGPU::ANILLOS[a - 1].hasta;
            const int ne = Render::pglUniform4fv ? empujesDeBanda(lo, MusgoGPU::ANILLOS[a].hasta, px, pz, empAnillo) : 0;
            Render::pglUniform1i(e.uNum, ne);
            if (ne > 0) Render::pglUniform4fv(e.uEmp, ne, empAnillo);
            const int nf = g_calidadCesped.fibras(MusgoGPU::ANILLOS[a].fibras);   // la calidad adaptativa
            Render::pglUniform1f(e.uAncho, ANCHO[a] * g_calidadCesped.ancho(MusgoGPU::ANILLOS[a].fibras, nf));
            const size_t off = inicio[a] * sizeof(float);
            Render::pglVertexAttribPointer(A_I0, 4, GL_FLOAT, GL_FALSE, pasoI, (const void*)off);
            Render::pglVertexAttribPointer(A_I1, 4, GL_FLOAT, GL_FALSE, pasoI, (const void*)(off + 4 * sizeof(float)));
            Render::pglVertexAttribPointer(A_I2, 4, GL_FLOAT, GL_FALSE, pasoI, (const void*)(off + 8 * sizeof(float)));
            e.dibujar(GL_TRIANGLES, 0, nf * 3, n);
        }
        e.divisor(A_I0, 0); e.divisor(A_I1, 0); e.divisor(A_I2, 0);
        Render::pglDisableVertexAttribArray(A_I0);
        Render::pglDisableVertexAttribArray(A_I1);
        Render::pglDisableVertexAttribArray(A_I2);
        Render::pglDisableVertexAttribArray(A_CARA);
        Render::pglDisableVertexAttribArray(A_AZAR);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        Render::pglUseProgram(0);
        if (arrV) glEnableClientState(GL_VERTEX_ARRAY);
        if (arrC) glEnableClientState(GL_COLOR_ARRAY);
        if (arrT) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        if (cullAntes) glEnable(GL_CULL_FACE);
    }


    void World::actualizarHojasQueSeMueven(const Vec3& posJugador) {
        // ⭐ INTERRUPTOR PARA MEDIR EL COSTE DEL EFECTO.
        //
        // VOXELWORLD_HOJAS=0 desactiva el refresco: el follaje se queda quieto
        // y el remallado por movimiento no ocurre. Existe por el mismo motivo
        // que VOXELWORLD_COSTURA -- comparar dos versiones
        // recompilando da numeros que no se pueden comparar, porque el jugador
        // acaba en sitios distintos y la carga cambia por completo. Con el
        // interruptor, las dos rutas se miden en la MISMA sesion.
        static const bool activo = []{
            const char* v = getenv("VOXELWORLD_HOJAS");
            return !(v && v[0] == '0');
        }();
        if (!activo) return;
        if (g_opciones[Opciones::DETALLE] == 0) return;   // DETALLE BAJO: quieto
        if (!opSi(Opciones::HOJAS_AL_ANDAR)) return;      // RENDER > HOJAS QUE SE MUEVEN

        // ====================================================================
        // ⚠️ EL PRESUPUESTO DE ESTO ES MINUSCULO, Y ESTA MEDIDO
        // ====================================================================
        // Remallar NO es "recalcular las hojas": reconstruye la geometria
        // ENTERA del chunk, unas 330.000 iteraciones de celda. Da igual que
        // solo hayan cambiado veinte vertices de acicula.
        //
        // Medido en el juego (mundo real, vista fija, mismo binario, con el
        // interruptor de arriba para comparar las dos rutas en la misma
        // sesion):
        //
        //                          fase `chunks`     FPS minimo
        //     sin refresco           0.056 ms          45-50
        //     refrescando 9 chunks   4 a 16 ms         23-27     <- inaceptable
        //         cada 0.35 s
        //
        // O sea: una "brisa" de fondo con el jugador QUIETO costaba mas que
        // todo lo demas del frame junto y partia por la mitad el peor caso.
        //
        // De ahi las dos decisiones que siguen, y que son lo que hace que el
        // efecto sea gratis en la practica:
        //
        //   1. NO HAY BRISA GLOBAL. El follaje solo se rehace cuando el
        //      jugador SE MUEVE. Parado no se paga ni un microsegundo, que es
        //      justo el caso medido arriba. Se pierde el temblor de fondo en
        //      una copa lejana; a cambio, mirar alrededor sin andar sigue
        //      costando cero.
        //
        //   2. EL ANILLO ES DE 1 CHUNK, NO DE 3x3. Solo el chunk que pisa el
        //      jugador y sus vecinos EN LA DIRECCION en la que va -- que es
        //      donde estan las hojas que puede tocar. El empuje llega a 1.6
        //      bloques; un chunk mide 16.
        //
        // El resultado es que el coste aparece solo mientras se camina, que es
        // exactamente cuando el efecto se ve, y desaparece al pararse.

        // Cuanto tiene que andar el jugador para que se rehaga el follaje.
        //
        // ⭐ ESTE NUMERO ES EL QUE MANDA EN EL COSTE.
        //
        // Un bloque entero: andando (4.3 bloques/s) sale a ~4 refrescos por
        // segundo, no a 60. Por debajo de un bloque el arco de la hoja cambia
        // en milimetros -- invisible -- pero el remallado se paga completo.
        constexpr float PASO_MINIMO = 1.0f;

        const float dx = posJugador.x - hojasUltimaX;
        const float dz = posJugador.z - hojasUltimaZ;
        const float movido2 = dx * dx + dz * dz;

        // Sin movimiento no hay nada que actualizar. Es la linea que devuelve
        // los 0.056 ms de la tabla de arriba cuando el jugador esta parado.
        if (movido2 < PASO_MINIMO * PASO_MINIMO) return;

        hojasUltimaX = posJugador.x;
        hojasUltimaZ = posJugador.z;

        const int cjx = (int)floorf(posJugador.x / (float)CHUNK_SIZE);
        const int cjz = (int)floorf(posJugador.z / (float)CHUNK_SIZE);

        // Los cuatro candidatos: el chunk del jugador y los tres que comparten
        // esquina en la direccion en la que se mueve. Con el radio 3x3 anterior
        // se remallaban nueve, y los de detras no aportan nada -- el jugador ya
        // ha pasado por ahi.
        const int haciaX = (dx >= 0.0f) ? 1 : -1;
        const int haciaZ = (dz >= 0.0f) ? 1 : -1;
        const int candidatos[4][2] = {
            { 0, 0 }, { haciaX, 0 }, { 0, haciaZ }, { haciaX, haciaZ }
        };

        for (const auto& c2 : candidatos) {
                auto it = chunks.find(Vec3i(cjx + c2[0], 0, cjz + c2[1]));
                if (it == chunks.end()) continue;
                Chunk* c = it->second;
                if (!c || !c->isGenerated || c->needsRebuild) continue;

                // ⭐ SOLO SI ESTE CHUNK TIENE FOLLAJE DE OCOTE.
                //
                // Sin esta comprobacion se remallarian los cuatro chunks en
                // cada paso, incluso caminando por un desierto donde no hay una
                // sola acicula. La respuesta se cachea en el propio chunk al
                // mallarlo (ver tieneAciculas), asi que preguntar es leer un
                // bool -- no recorrer los 32.768 bloques.
                if (!c->tieneAciculas) continue;

                g_diagRemalladoFollaje.fetch_add(1);   // TEMPORAL (medicion)
                c->needsRebuild = true;
        }
    }


    void World::prepararShaderTerreno(bool agua, float scrollU, float scrollV) {
        // ⚠️ SIN ARRAY DE TEXTURAS NO SE ENCIENDE EL SHADER.
        //
        // El shader lee `sampler2DArray`. Si el array no llego a crearse
        // --porque la GPU no lo soporta, porque glTexImage3D fallo, o porque se
        // apago con VOXELWORLD_ARRAY=0-- el sampler queda sin enlazar y la
        // llamada de dibujo entra en territorio indefinido: en esta maquina
        // (HD 4000, driver de 2015) cuelga o aborta el proceso.
        //
        // Se comprueba aqui y no solo al arrancar porque son dos cosas
        // independientes: el PROGRAMA puede compilar (el log decia "Shader de
        // terreno listo") y aun asi no haber array al que apuntar.
        if (g_textureManager->getArrayTex() == 0) return;

        Render::pglUseProgram(g_progTerreno.id);

        Render::pglActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, g_textureManager->getArrayTex());
        Render::pglUniform1i(g_progTerreno.uTexturas, 0);

        GLfloat colorNiebla[4] = {0.5f, 0.7f, 1.0f, 1.0f};
        GLfloat ini = 0.0f, fin = 1.0f, densidad = 0.0f;
        GLint modoGL = GL_LINEAR;
        glGetFloatv(GL_FOG_COLOR, colorNiebla);
        glGetFloatv(GL_FOG_START, &ini);
        glGetFloatv(GL_FOG_END, &fin);
        glGetFloatv(GL_FOG_DENSITY, &densidad);
        glGetIntegerv(GL_FOG_MODE, &modoGL);

        // ⚠️ EL MODO HAY QUE MIRARLO, NO DARLO POR LINEAL.
        //
        // Aqui habia una formula lineal fija, y el terreno entero salia del
        // color del cielo: con niebla EXPonencial, GL_FOG_START y GL_FOG_END
        // se quedan en sus valores por defecto (0 y 1), asi que "distancia
        // entre inicio y fin" daba 1 -- niebla al maximo -- para todo lo que
        // estuviera a mas de un metro.
        int modo = 3;                                   // 3 = sin niebla
        if (glIsEnabled(GL_FOG)) {
            if      (modoGL == GL_LINEAR) modo = 0;
            else if (modoGL == GL_EXP)    modo = 1;
            else if (modoGL == GL_EXP2)   modo = 2;
        }

        Render::pglUniform3f(g_progTerreno.uNieblaColor,
                             colorNiebla[0], colorNiebla[1], colorNiebla[2]);
        Render::pglUniform1f(g_progTerreno.uNieblaIni, ini);
        Render::pglUniform1f(g_progTerreno.uNieblaFin, fin);
        Render::pglUniform1i(g_progTerreno.uNieblaModo, modo);
        Render::pglUniform1f(g_progTerreno.uNieblaDensidad, densidad);
        {
            const Opciones::LuzShader l = Opciones::luzShader(g_opciones);
            Render::pglUniform1f(g_progTerreno.uBrillo, l.brillo);
            Render::pglUniform1f(g_progTerreno.uLuzMin, l.luzMinima);
            Render::pglUniform1f(g_progTerreno.uGamma, l.gamma);
            Render::pglUniform1f(g_progTerreno.uIntensidad, l.intensidad);
            // Con el pase final activo, el terreno no la aplica dos veces.
            Render::pglUniform1f(g_progTerreno.uSaturacion, g_paseSaturacion.listo() ? 1.0f : l.saturacion);
        }

        // LA ATMOSFERA: la niebla toma el color del cielo que hay detras (con
        // el brillo del sol al atardecer) y la luz del cielo se tine con el
        // color del sol. La MEJORA ATMOSFERICA escala las dos cosas, igual que
        // escala la boveda: al 0 % la niebla es plana y la luz, blanca.
        {
            const AtmosferaFrame& at = g_atmosfera;
            const float mejora = g_opciones[Opciones::ATMOSFERA] / 100.0f;
            const float brilla = at.nieblaDelCielo ? mejora : 0.0f;
            Render::pglUniform3f(g_progTerreno.uSolOjo,
                                 at.solOjo[0], at.solOjo[1], at.solOjo[2]);
            Render::pglUniform3f(g_progTerreno.uResplandor,
                                 at.cielo.resplandor[0] * brilla,
                                 at.cielo.resplandor[1] * brilla,
                                 at.cielo.resplandor[2] * brilla);
            Render::pglUniform3f(g_progTerreno.uContraluz,
                                 at.cielo.contraluz[0] * brilla,
                                 at.cielo.contraluz[1] * brilla,
                                 at.cielo.contraluz[2] * brilla);
            Render::pglUniform3f(g_progTerreno.uLuzSol,
                                 1.0f + (at.cielo.luzSol[0] - 1.0f) * mejora,
                                 1.0f + (at.cielo.luzSol[1] - 1.0f) * mejora,
                                 1.0f + (at.cielo.luzSol[2] - 1.0f) * mejora);
        }

        // El agua se desplaza; el terreno no. Antes esto era una matriz de
        // textura empujada con glPushMatrix, que el shader no mira.
        Render::pglUniform2f(g_progTerreno.uScroll,
                             agua ? scrollU : 0.0f, agua ? scrollV : 0.0f);
        Render::pglUniform1f(g_progTerreno.uRecorte, 0.0f);
        if (g_progTerreno.uSoloProf >= 0)   // solo el prepase del agua lo enciende (pasadasAgua)
            Render::pglUniform1f(g_progTerreno.uSoloProf, soloProfAgua ? 1.0f : 0.0f);
        // La mata de pasto que se mueve (TerrenoGL.h): su capa, el reloj y quien
        // la aparta este cuadro (g_empujeMata, lo rellena main).
        if (g_progTerreno.uCapaMata >= 0) {
            static GLuint texMata = 0;
            if (texMata == 0 && g_textureManager) texMata = g_textureManager->getTexture(MataPasto::NOMBRE_TEXTURA);
            static GLuint texHoja = 0;
            if (texHoja == 0 && g_textureManager) texHoja = g_textureManager->getTexture(MataPasto::NOMBRE_HOJA);
            Render::pglUniform1f(g_progTerreno.uCapaHoja, (float)(texHoja ? g_textureManager->capaDe(texHoja) : -1));
            static GLuint texFlora = 0;
            if (texFlora == 0 && g_textureManager) texFlora = g_textureManager->getTexture(Flora3D::NOMBRE_ATLAS);
            if (g_progTerreno.uCapaFlora >= 0)
                Render::pglUniform1f(g_progTerreno.uCapaFlora, (float)(texFlora ? g_textureManager->capaDe(texFlora) : -1));
            static GLuint texFollaje = 0;
            if (texFollaje == 0 && g_textureManager) texFollaje = g_textureManager->getTexture(Follaje3D::NOMBRE_ATLAS);
            if (g_progTerreno.uCapaFollaje >= 0)
                Render::pglUniform1f(g_progTerreno.uCapaFollaje, (float)(texFollaje ? g_textureManager->capaDe(texFollaje) : -1));
            // ⭐ La copa rigida y el viento del clima (FollajeArbol.h, 2026-12-20).
            if (g_progTerreno.uFollajeRigido >= 0)
                Render::pglUniform1f(g_progTerreno.uFollajeRigido, Follaje::hojasSonBloque() ? 0.0f : 1.0f);
            if (g_progTerreno.uVientoFollaje >= 0)
                Render::pglUniform1f(g_progTerreno.uVientoFollaje, g_clima.p.viento);
            // ⭐ FPS (2026-12-22): el dorso del follaje de una cara (0 = dos copias, como antes).
            if (g_progTerreno.uDorsoFollaje >= 0)
                Render::pglUniform1f(g_progTerreno.uDorsoFollaje, follajeDeUnaCara() ? Follaje3D::DORSO : 0.0f);
            const int capa = texMata ? g_textureManager->capaDe(texMata) : -1;
            Render::pglUniform1f(g_progTerreno.uCapaMata, (float)capa);
            Render::pglUniform1f(g_progTerreno.uTiempoMata, g_tiempoMata);
            Render::pglUniform1i(g_progTerreno.uNumEmpuje, Render::pglUniform4fv ? (std::min)(g_nEmpujeMata, 16) : 0);
            if (Render::pglUniform4fv && g_nEmpujeMata > 0)
                Render::pglUniform4fv(g_progTerreno.uEmpuje, (std::min)(g_nEmpujeMata, 16), g_empujeMata);
        }
        // VHFE: el oleaje, solo en el pase del agua (3 cm de ola: casi plana).
        if (g_progTerreno.uOla >= 0)
            Render::pglUniform2f(g_progTerreno.uOla, agua ? 0.03f * opF(Opciones::OLEAJE) : 0.0f, g_tiempoDeOla);
        // ⭐ EL OCEANO NUEVO: la marea y la region donde la malla del oceano
        // sustituye a la lamina de mar del mallador (TerrenoGL.h, uOceano).
        {
            const bool oc = agua && g_oceanoActivo && g_oceanoMalla.listo() && g_oceanoRegion.activa;
            if (g_progTerreno.uMareaOceano >= 0)
                Render::pglUniform1f(g_progTerreno.uMareaOceano, agua && g_oceanoActivo ? g_oceanoEstado.marea : 0.0f);
            if (g_progTerreno.uOceano >= 0 && g_oceanoMalla.uniform4f)
                g_oceanoMalla.uniform4f(g_progTerreno.uOceano, (float)g_oceanoRegion.cx, (float)g_oceanoRegion.cz,
                                        g_oceanoRegion.radio, oc ? 1.0f : 0.0f);
            if (oc) g_oceanoMalla.atarMascara();
        }

        // Los atributos que va a leer el shader. Y se apagan los arrays de la
        // tuberia fija: si se quedan encendidos, el driver sigue leyendo
        // punteros viejos que ya no apuntan a nada util.
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        Render::pglEnableVertexAttribArray(Render::ATRIB_POS);
        Render::pglEnableVertexAttribArray(Render::ATRIB_UV);
        Render::pglEnableVertexAttribArray(Render::ATRIB_COLOR);
        Render::pglEnableVertexAttribArray(Render::ATRIB_CAPA);

        // El recorte lo hace el shader con discard. Dejar encendido ademas el
        // test de alfa de la tuberia fija solo quitaria early-Z.
        glDisable(GL_ALPHA_TEST);
    }


    void World::pasadasAgua(const std::vector<Chunk*>& lista, float waterOffsetU, float waterOffsetV) {
        auto dibujarBatchesAgua = [&](bool soloProfundidad) {
            soloProfAgua = soloProfundidad;   // lo lee prepararShaderTerreno
            const bool hayVBO = (glBindBuffer != nullptr);
            const bool conShader = g_progTerreno.valido() && g_textureManager &&
                                   g_textureManager->arrayDisponible();

            bool shaderEncendido = false;
            if (conShader) {
                // El desplazamiento del agua viaja como uniform. La matriz de
                // textura de abajo es para el camino de siempre.
                prepararShaderTerreno(true, waterOffsetU, waterOffsetV);
                shaderEncendido = true;
            }

            glMatrixMode(GL_TEXTURE);
            glPushMatrix();
            glTranslatef(waterOffsetU, waterOffsetV, 0.0f);
            glMatrixMode(GL_MODELVIEW);

            for (Chunk* c : lista) {
                if (!hayVBO) break;
                if (c->vboUnico == 0) continue;

                bool bufferAtado = false;
                for (auto* batch : c->batches) {
                    if (!batch) continue;

                    // ⭐ PASE 2: solo el agua/lava (marca del mesh, no comparar
                    // IDs). Va PRIMERO: descarta la mayoria sin validar nada.
                    if (!batch->transparente) continue;

                    // ⭐⭐⭐ VALIDACIÓN EXHAUSTIVA: Detectar batches corruptos
                    if (batch->vertexCount == 0 || batch->vertexCount > 1000000) continue;
                    if (batch->vertexCount % 4 != 0) continue;
                    if (batch->texture == 0) continue;

                    const bool porCapa = conShader && batch->porCapa;

                    // ⭐ EL SHADER SE ENCIENDE Y SE APAGA SEGUN EL BATCH.
                    //
                    // Mismo fallo que tenia el pase opaco, y aqui era peor: no
                    // habia NINGUNA rama que apagara el shader. Un batch de agua
                    // sin capa se dibujaba con el programa activo y los arrays
                    // de la tuberia fija deshabilitados -- o sea, leyendo
                    // punteros que nadie habia colocado.
                    //
                    // Estado mixto entre tuberia fija y programable: el
                    // resultado es indefinido y en esta GPU cuelga el driver.
                    if (porCapa != shaderEncendido) {
                        if (porCapa) prepararShaderTerreno(true, waterOffsetU, waterOffsetV);
                        else         terminarShaderTerreno();
                        shaderEncendido = porCapa;
                        bufferAtado = false;   // los punteros cambian de modo
                    }

                    // El buffer del chunk, una vez y solo si hay agua.
                    if (!bufferAtado) {
                        glBindBuffer(GL_ARRAY_BUFFER, c->vboUnico);
                        atarPunteros(porCapa);
                        bufferAtado = true;
                    }

                    // En la pasada de profundidad la textura da igual: no se
                    // escribe color. Se ata igual porque el test de alfa SI
                    // sigue activo, y es lo que recorta los bordes -- sin la
                    // textura correcta, la pasada A grabaria profundidad en
                    // pixeles que la B va a descartar, y ahi quedaria un
                    // agujero.
                    if (!porCapa) g_textureManager->bindOptimized(batch->texture);

                    if (porCapa) pasarSolMalla(c);
                    glDrawArrays(GL_QUADS, batch->primerVertice, batch->vertexCount);

                    // ⭐ LAS ESTADISTICAS SOLO LAS CUENTA LA PASADA DE COLOR.
                    //
                    // Si las contaran las dos, el `[GPU]` del log diria el
                    // doble de batches y caras de agua de las que hay, y la
                    // metrica de µs por batch --que es la que guio todo el
                    // trabajo de rendimiento-- quedaria falseada.
                    if (!soloProfundidad) {
                    }
                }
            }

            if (shaderEncendido) terminarShaderTerreno();

            glMatrixMode(GL_TEXTURE);
            glPopMatrix();
            glMatrixMode(GL_MODELVIEW);
        };

        // --- PASADA A: solo profundidad ---
        //
        // `glColorMask` apaga la escritura de color: no pinta nada, solo deja
        // en el z-buffer la cota del agua MAS CERCANA de cada pixel. El depth
        // mask va ENCENDIDO, que es justo lo contrario del pase de siempre.
        // ⭐ INTERRUPTOR PARA MEDIR EL A/B, igual que VOXELWORLD_ARRAY.
        //
        // `VOXELWORLD_AGUA_PREPASE=0` vuelve al camino de siempre (una sola
        // pasada, sin profundidad previa). Es como se midio el coste de esta
        // pasada, y queda para poder repetir la medida.
        static const bool prepaseAgua = []{
            const char* v = getenv("VOXELWORLD_AGUA_PREPASE");
            return !(v && v[0] == '0');
        }();
        // ⭐ EL OLEAJE, CON LA MISMA HORA EN LAS DOS PASADAS.
        // BUG ("en agua las caras [...] no se renderizan"): la ola mueve los
        // vertices con la hora, y la hora se leia del reloj en CADA pasada. La
        // B llegaba unas decimas de milisegundo despues que la A, la ola ya se
        // habia movido un pelo, y con GL_EQUAL un pelo es todo: los pixeles
        // cuya cota no coincidia EXACTAMENTE se quedaban sin pintar -- trozos
        // de superficie y de pared que faltaban en diente de sierra, y que
        // cambiaban segun desde donde se mirase. Ahora la hora se toma una vez.
        g_tiempoDeOla = (float)std::fmod(glfwGetTime(), 3600.0);
        // ⭐ LA LAMINA DEL AGUA SE VE POR LAS DOS CARAS: desde arriba y desde
        // dentro, mirando hacia arriba. Con el descarte de caras traseras
        // puesto, buceando no se veia la superficie. La pasada de profundidad
        // deja una sola lamina por pixel, asi que no se pintan dos veces.
        glDisable(GL_CULL_FACE);
        if (prepaseAgua) {
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glDepthMask(GL_TRUE);
            dibujarBatchesAgua(/*soloProfundidad=*/true);
            dibujarOceanoEnPasada(waterOffsetU, waterOffsetV);   // ⭐ el oceano nuevo, misma cota en las dos pasadas
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        }

        // --- PASADA B: el color ---
        //
        // `GL_EQUAL` deja pasar unicamente el fragmento cuya profundidad
        // coincide con la que dejo la pasada A: UNA lamina por pixel, la de
        // delante. Con eso el orden de los quads dentro del chunk deja de
        // importar, que es la causa del bug.
        //
        // El depth mask se apaga: la cota ya esta escrita y reescribirla no
        // aporta nada.
        // Sin la pasada A no hay profundidad que igualar: el GL_EQUAL dejaria
        // fuera casi todos los fragmentos y el agua desapareceria.
        if (prepaseAgua) glDepthFunc(GL_EQUAL);
        glDepthMask(GL_FALSE);
        dibujarBatchesAgua(/*soloProfundidad=*/false);
        soloProfAgua = false;
        dibujarOceanoEnPasada(waterOffsetU, waterOffsetV);       // ⭐ el oceano nuevo (render/OceanoGL.h)

        // ⚠️ DEVOLVER EL TEST DE PROFUNDIDAD A LO DE SIEMPRE.
        //
        // Todo lo que se dibuja despues de render() --el HUD, la mano, los
        // menus-- da por hecho `GL_LEQUAL`. Dejar `GL_EQUAL` puesto hace que
        // casi ningun fragmento pase y la pantalla se quede en negro.
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_CULL_FACE);      // (se apago para la lamina del agua)
    }


    void World::render(const Vec3& playerPos) {
        PROFILE_SCOPE("World::render");
        // ⭐ Reparto de `render` por fases, para no optimizar a ciegas.
        // Se acumula en microsegundos y sale en el log [GPU].
        const auto tRenderIni = std::chrono::steady_clock::now();
        auto tCull = tRenderIni, tOrden = tRenderIni, tPase1 = tRenderIni;
        // ⭐ Invalidar el caché de bind al empezar el frame.
        //
        // El caché es una optimización válida DENTRO de un pase de render,
        // pero no puede sobrevivir entre frames: en medio se dibuja la UI,
        // que cambia la textura activa. Si el caché conserva el valor del
        // frame anterior, bindOptimized() omite un bind necesario y el
        // terreno se dibuja con la textura que dejó la hotbar.
        //
        // Resetear aquí hace que el estado del render no dependa de lo que
        // haya ocurrido antes, que es la garantía que faltaba.
        if (g_textureManager) g_textureManager->resetBindCache();

        // Asegurar estados de OpenGL correctos
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_TRUE);

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);

        // ⭐⭐⭐ NIEBLA CIRCULAR MEJORADA: Oculta el borde del radio de carga circular
        // NOTA: La configuración avanzada de fog se hace ANTES de llamar a render()
        // desde el main loop. Aquí solo aseguramos que fog esté habilitado.
        glEnable(GL_FOG);

        // ⭐ NIEBLA POR VERTICE, NO POR PIXEL
        //
        // Estaba en GL_NICEST, que obliga a calcular la niebla PIXEL A PIXEL.
        // Como la niebla cubre la pantalla entera, eso es un calculo extra por
        // cada pixel dibujado -- y en una integrada como la HD 4000 se nota.
        //
        // GL_FASTEST la calcula por VERTICE y la interpola por el triangulo.
        // En un mundo de cubos la diferencia es practicamente invisible: las
        // caras son planas y pequeñas, asi que interpolar entre sus esquinas
        // da casi el mismo resultado que evaluarla en cada pixel. Donde se
        // notaria es en poligonos grandes y muy inclinados, que aqui no hay.
        // RENDER > NIEBLA FINA en SI la pide por pixel (mas cara, mas suave).
        glHint(GL_FOG_HINT, opSi(Opciones::NIEBLA_PIXEL) ? GL_NICEST : GL_FASTEST);

        // FRUSTUM CULLING - Solo renderizar chunks en vista
        float projection[16], modelview[16], viewProj[16];
        glGetFloatv(GL_PROJECTION_MATRIX, projection);
        glGetFloatv(GL_MODELVIEW_MATRIX, modelview);

        // Multiplicar matrices: viewProj = projection * modelview
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                viewProj[i * 4 + j] = 0;
                for (int k = 0; k < 4; k++) {
                    viewProj[i * 4 + j] += projection[k * 4 + j] * modelview[i * 4 + k];
                }
            }
        }

        Frustum frustum;
        frustum.extractFromMatrix(viewProj);

        int chunksRendered = 0;
        int chunksCulled = 0;
        int facesRendered = 0;
        int batchesRendered = 0;
        // Batches que se recorren en el pase opaco y se descartan sin dibujar
        // (son de agua/transparentes). Recorrerlos cuesta CPU igual.
        int batchesVacios = 0;

        // ⭐ OPTIMIZACIÓN: Crear lista de chunks visibles con distancia para sorting
        struct ChunkRenderInfo {
            Chunk* chunk;
            float distanceSquared;
        };
        std::vector<ChunkRenderInfo> visibleChunks;

        // ====================================================================
        // ⭐ SOLO SE MIRAN LOS CHUNKS QUE PODRIAN VERSE
        // ====================================================================
        // Antes esta pasada recorria `chunks` ENTERO y descartaba por distancia
        // dentro del bucle. Pero `chunks` no contiene solo lo visible: la
        // descarga por distancia va a 4 chunks por frame como mucho, asi que
        // tras un viaje rapido o un cambio de distancia de render el mapa
        // arrastra cientos de chunks que ya nadie va a dibujar. Cada uno
        // costaba un salto de puntero de std::map (nodos dispersos en memoria,
        // que es lo peor para el cache) mas una raiz cuadrada.
        //
        // El area que de verdad puede verse es el cuadrado de lado
        // 2*RENDER_DISTANCE+1 centrado en el jugador: 81 chunks con la
        // distancia por defecto de 4. Recorrer ESE cuadrado y buscar cada
        // posicion es trabajo acotado y predecible -- no depende de cuantos
        // chunks queden sin descargar.
        //
        // ⚠️ EL RADIO QUE SE BARRE ES RENDER_DISTANCE + 1, NO RENDER_DISTANCE.
        //
        // Es tentador usar RENDER_DISTANCE a secas razonando que la niebla ya
        // tapa lo que hay mas alla, pero NO es cierto y la diferencia se ve:
        //
        //   - fogEnd es RENDER_DISTANCE*16*0.98, y la distancia se mide contra
        //     la esquina MAS CERCANA del chunk (se resta media diagonal,
        //     11.3 bloques), no contra su centro.
        //   - Se mide desde la posicion del jugador, no desde el centro de su
        //     chunk, asi que estando pegado a un borde el alcance efectivo se
        //     corre casi 16 bloques hacia ese lado.
        //
        // Con RENDER_DISTANCE=4 y el jugador en el borde de su chunk, un chunk
        // del anillo RD+1 queda a 60.7 de distancia efectiva contra un fogEnd
        // de 62.7: pasaba el corte de niebla y SE DIBUJABA. Barrer solo RD lo
        // haria desaparecer de golpe en vez de desvanecerse, que es justo el
        // borde recto de terreno que la niebla existe para evitar.
        //
        // RD+1 es ademas el radio que usa la descarga (ver limiteDescarga), o
        // sea el conjunto exacto de lo que puede estar cargado. Coincidir con
        // el hace que este bucle no pueda dejarse nada fuera por definicion.
        const int radioBarrido = RENDER_DISTANCE + 1;

        const Vec3i centroJugador(
            (int)std::floor(playerPos.x / (float)CHUNK_SIZE), 0,
            (int)std::floor(playerPos.z / (float)CHUNK_SIZE));

        visibleChunks.reserve((size_t)(2 * radioBarrido + 1) *
                              (size_t)(2 * radioBarrido + 1));

        for (int cx = centroJugador.x - radioBarrido;
                 cx <= centroJugador.x + radioBarrido; ++cx)
        for (int cz = centroJugador.z - radioBarrido;
                 cz <= centroJugador.z + radioBarrido; ++cz) {

            auto itChunk = chunks.find(Vec3i(cx, 0, cz));
            if (itChunk == chunks.end()) continue;
            Chunk* chunk = itChunk->second;

            // ⭐ PROTECCIÓN CRÍTICA: Validar puntero del chunk
            if (!chunk) continue;

            // ⭐⭐⭐ Validación mejorada con logging silencioso
            if (!chunk->isGenerated) continue;

            // Si está actualizando mesh, skip (normal)
            //
            // ⭐ VIGILANTE DEL CANDADO. Un chunk generado, sin mesh y con el
            // candado puesto muchos frames seguidos puede no estar trabajando:
            // el candado se filtró (excepción, return sin liberar, estado
            // heredado). Y mientras siga puesto bloquea las DOS salidas: no se
            // malla (compare_exchange falla) y no se dibuja (este mismo skip).
            //
            // ⚠️ PERO SOLO SI NADIE LO TIENE DE VERDAD.
            //
            // El texto original decia "el mallado es sincrono: ocupa UN frame y
            // libera", y de ahi salia el umbral de 60 frames. Con el mallado en
            // workers eso ya no es cierto: un chunk puede estar legitimamente
            // en `mallaQueue` (tope 16) o esperando en `mallaDone` a que
            // integrarMallasDeWorkers lo recoja (1-6 por frame). Si la maquina
            // va cargada, superar 60 frames ahi es normal, no un fallo.
            //
            // Y soltarle el candado a un chunk que un worker esta leyendo no es
            // inofensivo: el candado es JUSTO lo que impide que la descarga por
            // distancia lo devuelva al pool (ver la guarda de chunksToRemove).
            // Liberarlo autoriza a reciclar memoria que otro hilo esta usando.
            // O sea que el vigilante, pensado como red de seguridad, era capaz
            // de provocar el fallo que pretendia evitar -- y precisamente con
            // pocos FPS, que es cuando la cola se llena.
            //
            // `mallaInFlight` es la respuesta exacta a "¿lo tiene un worker?":
            // solo lo toca el hilo principal, que es este. Si el chunk esta
            // ahi, el candado tiene dueño y no se toca.
            if (chunk->isUpdatingMesh.load(std::memory_order_acquire)) {
                // TEMPORAL (diagnostico): contar los que se saltan por candado.
                ++g_diagSaltadosPorCandado;
                if (!mallaInFlight.count(chunk->position)) {
                    ++g_diagCandadoSinDueno;
                    if (!chunk->batches.empty()) ++g_diagCandadoConMalla;
                }
                if (chunk->batches.empty() && !mallaInFlight.count(chunk->position)) {
                    if (++chunk->framesConCandado > 60) {
                        std::cerr << "AVISO: chunk (" << chunk->position.x << ","
                                  << chunk->position.z << ") con el candado de "
                                     "mallado atascado. Liberando." << std::endl;
                        chunk->isUpdatingMesh.store(false, std::memory_order_release);
                        chunk->needsRebuild = true;
                        chunk->framesConCandado = 0;
                    }
                } else {
                    // En vuelo o ya con geometria: el contador se reinicia para
                    // que el tiempo en cola no cuente como atasco.
                    chunk->framesConCandado = 0;
                }

                // ============================================================
                // ⭐ UN CHUNK QUE SE ESTA REMALLANDO SIGUE DIBUJANDOSE
                // ============================================================
                // AQUI ESTABA LA CAUSA MAS DIRECTA DEL PARPADEO AL MOVERSE.
                //
                // Habia un `continue` seco: cualquier chunk con el candado
                // puesto se saltaba el dibujado ENTERO. Y el candado se pone
                // cada vez que el chunk entra en la cola de mallado, cosa que
                // ocurre constantemente al caminar -- por el refresco del
                // follaje, por la costura de luz, o porque acaba de llegar un
                // vecino. O sea: el chunk bajo los pies del jugador DESAPARECIA
                // durante todo el tiempo que tardara su remallado, y volvia al
                // terminar. Exactamente el sintoma reportado.
                //
                // ⚠️ POR QUE ES SEGURO DIBUJARLO.
                //
                // El candado protege el SWAP de batches, no la lectura. Y el
                // swap (ver subirMallaAGPU) construye la lista NUEVA completa
                // antes de tocar la vieja -- es un doble buffer. Mientras el
                // worker trabaja, `chunk->batches` sigue conteniendo la
                // geometria anterior, intacta y con sus VBOs validos.
                //
                // Dibujar esa geometria vieja un par de frames mas es justo lo
                // que se quiere: el jugador ve el chunk como estaba hasta que
                // la version nueva esta lista, y el cambio ocurre de un frame
                // al siguiente sin pasar por el vacio.
                //
                // Los que NO tienen geometria si se saltan: ahi no hay nada que
                // dibujar y el rescate de abajo se encarga de ellos.
                if (chunk->batches.empty()) continue;
                // Con geometria: cae al camino normal de dibujado.
            } else {
                chunk->framesConCandado = 0;
            }

            // ⭐ CRÍTICO: generado y sin batches = invisible. SIEMPRE se reencola.
            //
            // Antes se excluía a los chunks con waitingForNeighbors, y ese era
            // justo el estado del que no se podía salir: el rescate los
            // ignoraba por estar "esperando" y nadie más los reactivaba.
            // Poner needsRebuild ya estando puesto no cuesta nada, así que la
            // excepción no ahorraba trabajo: solo perdía chunks.
            if (chunk->batches.empty()) {
                chunk->needsRebuild = true;
                continue;
            }

            // Frustum culling
            float chunkWorldX = chunk->position.x * CHUNK_SIZE;
            float chunkWorldZ = chunk->position.z * CHUNK_SIZE;

            // ⭐ LO QUE LA NIEBLA YA TAPA, NO SE DIBUJA
            //
            // La niebla se vuelve OPACA a fogEnd (renderDistance*16*0.98). Un
            // chunk que empiece mas alla de ahi se dibuja entero -- geometria,
            // texturas, todos sus pixeles -- para acabar cubierto por completo
            // de color de niebla. Es trabajo cuyo resultado no se ve.
            //
            // El frustum culling no lo pilla: esos chunks SI estan dentro del
            // campo de vision, solo que invisibles por la niebla. Son dos
            // descartes distintos y hacen falta los dos.
            //
            // Se mide contra la esquina MAS CERCANA del chunk (por eso se resta
            // su diagonal): asi solo se descarta cuando el chunk entero esta
            // detras de la pared de niebla, nunca uno que asome.
            {
                const float dxc = chunkWorldX + CHUNK_SIZE * 0.5f - playerPos.x;
                const float dzc = chunkWorldZ + CHUNK_SIZE * 0.5f - playerPos.z;
                const float dist = sqrtf(dxc * dxc + dzc * dzc)
                                 - CHUNK_SIZE * 0.7072f;   // media diagonal
                // Se usa RENDER_DISTANCE, que es lo que de verdad decide hasta
                // donde se CARGAN chunks. (El renderDistance de GameState, que
                // es el que configura la niebla, no se puede leer aqui: su
                // tipo aun no esta definido en este punto del archivo. Da
                // igual, porque nunca se dibuja mas alla de lo que se carga.)
                //
                // ⭐ Y ahora que RENDER_DISTANCE cambia en caliente -- lo mueve
                // el perfil de hardware al arrancar y el regulador durante la
                // partida -- la niebla lo sigue SOLA. Es justo lo que hace que
                // recortar la vista no se note: el borde de lo cargado y el
                // punto donde la niebla se vuelve opaca son el mismo sitio,
                // asi que el terreno no aparece cortado, se desvanece.
                //
                // ⭐ AHORA SE MIDE CONTRA EL RADIO REALMENTE VISIBLE.
                //
                // Es el mismo numero que configura la niebla (ver
                // radioVisibleSeguro), asi que los dos no pueden separarse. Si
                // el culling usara el radio nominal y la niebla el real, el
                // motor dibujaria una franja que la niebla ya tapa por
                // completo: puro trabajo invisible.
                //
                // El maximo con RENDER_DISTANCE-1 evita el caso degenerado de
                // que un radio seguro momentaneamente pequeño (durante una
                // carga fuerte) recorte terreno que SI se esta viendo. Ante la
                // duda se dibuja de mas, que solo cuesta rendimiento; dibujar
                // de menos cuesta un agujero.
                const float fogEndSeguro = radioNieblaSuavizado > 0.0f
                    ? radioNieblaSuavizado * 0.98f
                    : RENDER_DISTANCE * (float)CHUNK_SIZE * 0.98f;
                const float fogEndMin = (RENDER_DISTANCE - 1) * (float)CHUNK_SIZE * 0.98f;
                const float fogEnd = fogEndSeguro > fogEndMin ? fogEndSeguro : fogEndMin;

                // ⭐ SEGUNDA RED: LO CERCANO NO SE DESCARTA NUNCA.
                //
                // Aunque el radio de niebla se hunda por lo que sea, un chunk a
                // menos de 3 de distancia SE VE con toda seguridad -- esta
                // practicamente bajo los pies del jugador. Descartarlo produce
                // el agujero mas visible posible.
                //
                // Esta guarda es barata y hace IMPOSIBLE la clase entera de
                // fallo "el terreno de alrededor parpadea al moverme", sin
                // depender de que el calculo del radio sea perfecto.
                // ⭐ DIFUMINADO DE RENDERIZADO POR DISTANCIA.
                //
                // El descarte de abajo es binario: o se dibuja o no. Esto lo
                // complementa con una medida CONTINUA de cuanto va a tapar la
                // niebla a este chunk, y descarta ademas los que ya son
                // indistinguibles del color del cielo -- pixeles que cuestan y
                // no se ven.
                //
                // Va acompasado con la niebla por construccion (los dos salen
                // de nieblaInicioFraccion), asi que el chunk se funde y
                // desaparece en el mismo punto: no hay un "pop" donde uno acaba
                // y el otro empieza.
                //
                // Con la barra baja no descarta practicamente nada (la niebla
                // apenas cierra); con la barra alta es lo que permite pedir
                // mucha distancia sin pagarla entera, que es justo para lo que
                // se diseño la barra 2-100.
                {
                    const float distChunks = dist / (float)CHUNK_SIZE;
                    const float dif = Render::difuminadoDeChunk(
                        g_barraDistancia, distChunks, RENDER_DISTANCE);
                    if (Render::chunkInvisiblePorNiebla(dif)) {
                        chunksCulled++;
                        continue;
                    }
                }

                const float DIST_SIEMPRE_VISIBLE = 3.0f * (float)CHUNK_SIZE;
                if (dist > fogEnd && dist > DIST_SIEMPRE_VISIBLE) {
                    chunksCulled++;
                    continue;
                }
            }

            // ====================================================================
            // ⭐ LA CAJA DEL FRUSTUM SE AJUSTA A LO QUE EL CHUNK CONTIENE
            // ====================================================================
            // Antes se probaba la columna ENTERA: 16 x 512 x 16. Un chunk de 512
            // de alto cuyo terreno ocupa 30 bloques sigue siendo, para el test,
            // una torre que va del fondo del mundo hasta el cielo -- y eso
            // intersecta el frustum casi siempre, mirase donde mirase el jugador.
            //
            // El resultado medido: culled=41 de 102 chunks. La mitad de lo que se
            // enviaba a la GPU no tenia geometria a la vista, y aun asi pagaba sus
            // draw calls y su procesado de vertices.
            //
            // Con la caja acotada al terreno real (suelo..techo, que la paleta ya
            // sabe y cuesta 32 comparaciones) el test descarta de verdad: mirando
            // al horizonte, los chunks que quedan muy por encima o por debajo de
            // la vista se van.
            //
            // ⚠️ SE AMPLIA UN SUBCHUNK POR ARRIBA. Las plantas, las ramas y la
            // nieve se dibujan en la celda que ocupan, pero el sprite puede
            // sobresalir de ella; sin el margen, un arbol en el borde superior del
            // chunk podria recortarse al mirarlo desde abajo. 16 bloques cubren de
            // sobra cualquier sprite del motor.
            const int yBase  = chunk->sueloTerreno();
            const int yTecho = chunk->techoTerreno();

            // Un chunk de puro aire no tiene nada que dibujar: techo == suelo.
            // Se descarta aqui y ni siquiera llega al test de planos.
            if (yTecho <= yBase) {
                chunksCulled++;
                continue;
            }

            const float cajaBase = (float)yBase;
            const float cajaAlto = (float)(yTecho - yBase + SUBCHUNK_HEIGHT);

            if (frustum.isChunkVisible(chunkWorldX, cajaBase, chunkWorldZ,
                                       CHUNK_SIZE, cajaAlto)) {
                // Calcular distancia al jugador (squared para evitar sqrt)
                float dx = chunkWorldX + CHUNK_SIZE/2.0f - playerPos.x;
                float dz = chunkWorldZ + CHUNK_SIZE/2.0f - playerPos.z;
                float distSq = dx*dx + dz*dz;

                visibleChunks.push_back({chunk, distSq});
                chunksRendered++;
            } else {
                chunksCulled++;
            }
        }

        tCull = std::chrono::steady_clock::now();

        // ⭐ OPTIMIZACIÓN: Ordenar chunks por distancia (más cercanos primero)
        // Esto mejora la coherencia de caché y el early Z-testing
        std::sort(visibleChunks.begin(), visibleChunks.end(),
            [](const ChunkRenderInfo& a, const ChunkRenderInfo& b) {
                return a.distanceSquared < b.distanceSquared;
            });

        // VBO RENDERING: Habilitar vertex arrays
        glEnable(GL_TEXTURE_2D);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);

        // ANIMACIÓN DE AGUA/LAVA: Obtener texturas para comparación
        GLuint waterTexture = g_textureManager->getWaterTexture();
        GLuint lavaTexture = g_textureManager->getTexture("Lava.png");
        // BLOCK_ORANGE_FLOWER también usa textura de lava
        //
        // ⭐ SE USA EL RELOJ DEL MUNDO, QUE SE CONGELA EN PAUSA.
        //
        // Estaba en `glfwGetTime()`, el reloj absoluto de la aplicacion, asi
        // que el agua seguia corriendo con el juego pausado: se abria el menu y
        // la superficie del mar continuaba desplazandose de fondo. "Todo en
        // pausa" incluye esto.
        //
        // `g_relojMundo` solo avanza mientras se juega (ver el bucle
        // principal), asi que la animacion se detiene y se reanuda exactamente
        // donde estaba -- sin el salto que daria volver a un reloj absoluto.
        const double currentTime = g_relojMundo;
        float waterOffsetU = (float)fmod(currentTime * 0.05, 1.0); // Scroll horizontal lento
        float waterOffsetV = (float)fmod(currentTime * 0.03, 1.0); // Scroll vertical más lento
        // El GIF del bloque de agua, cuadro a cuadro sobre su capa (ver animarAguaEnArray).
        if (g_textureManager) g_textureManager->animarAguaEnArray(currentTime);

        tOrden = std::chrono::steady_clock::now();

        // ⭐⭐⭐ PASE 1: RENDERIZAR BLOQUES OPACOS (sin blending) ⭐⭐⭐
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);  // Escribir en depth buffer

        // ⭐ EL TEST DE ALFA SE APAGA AQUI: DEJA TRABAJAR AL EARLY-Z
        //
        // El motor enciende GL_ALPHA_TEST al arrancar y lo deja puesto para
        // todo. El problema es que, con el test activo, la GPU NO PUEDE
        // descartar un pixel antes de texturizarlo: necesita leer la textura
        // para saber el alfa y decidir si lo tira. Eso desactiva el early-Z,
        // que es justo la optimizacion que evita sombrear lo que queda tapado.
        //
        // En una integrada como la HD 4000 eso duele mucho: el terreno tiene
        // muchisimo overdraw (colinas que tapan colinas), y sin early-Z se
        // paga el texturizado de cada pixel oculto.
        //
        // Los batches OPACOS no lo necesitan: su textura no tiene zonas
        // transparentes -- por definicion, o serian del otro pase. Los que si
        // lo necesitan (hierba, flores, hojas) lo encienden ellos mismos, y
        // desde aqui hasta el final del pase transparente nadie mas lo toca.
        //
        // Como los chunks ya vienen ordenados de CERCA a LEJOS, lo cercano se
        // dibuja primero y llena el z-buffer, y la GPU descarta gratis casi
        // todo lo que hay detras.
        glDisable(GL_ALPHA_TEST);
        bool alphaTestActivo = false;   // espejo del estado real de OpenGL

        // ====================================================================
        // ⭐ LOS BATCHES SE AGRUPAN POR TEXTURA, NO POR CHUNK
        // ====================================================================
        // MEDIDO: 930 batches por frame y `render` a 7.7 ms. Son ~8 us por
        // batch, y eso es coste de CPU (cambiar de estado y llamar al driver),
        // no de GPU: bajar la resolucion a la cuarta parte no cambio nada.
        //
        // EL PROBLEMA ERA EL ORDEN DEL RECORRIDO. Se iba chunk por chunk, y
        // dentro de cada uno, sus texturas:
        //
        //     chunk A: tierra, piedra, pasto
        //     chunk B: tierra, piedra, pasto     <- se rebindea todo otra vez
        //     chunk C: tierra, piedra, pasto     <- y otra
        //
        // Los 52 chunks visibles repiten las mismas ~20 texturas, asi que el
        // cache de bindOptimized() no servia de nada: cada batch cambiaba la
        // textura respecto al anterior. Resultado: ~930 binds por frame.
        //
        // Agrupando por textura, el recorrido pasa a ser:
        //
        //     tierra: chunk A, chunk B, chunk C, ...   <- UN bind
        //     piedra: chunk A, chunk B, chunk C, ...   <- UN bind
        //
        // De ~930 binds a ~20. Los draw calls siguen siendo los mismos (cada
        // chunk tiene su VBO), pero el cambio de estado -- que es la parte
        // cara en un driver viejo -- se paga una vez por textura.
        //
        // Ademas el orden agrupa por `recortado`, asi que el glEnable/
        // glDisable del test de alfa tambien deja de alternar.
        //
        // El vector es static para no reservar memoria en cada frame; se vacia
        // con clear(), que conserva la capacidad ya reservada.
        // ====================================================================
        // ⭐ SE RECORRE POR CHUNK, NO POR TEXTURA
        // ====================================================================
        // Antes se juntaban todos los batches opacos de todos los chunks y se
        // ordenaban por textura, para que el bind de textura cambiara ~20
        // veces en vez de 400. Medido en esta maquina, eso valia 0,8 ms de
        // los 4,4 que costaba el pase.
        //
        // Pero los otros 3,6 ms eran las ~8 llamadas al driver de
        // glBindBuffer + glInterleavedArrays que HABIA QUE REPETIR EN CADA
        // BATCH, porque cada uno tenia su propio buffer y los punteros de
        // vertice cuelgan del buffer atado al llamarlos.
        //
        // Ahora la geometria de un chunk vive en un solo buffer, asi que esas
        // llamadas se pagan una vez por chunk. El precio es volver a cambiar
        // de textura mas a menudo (cada chunk recorre las suyas), y sale muy
        // a cuenta: un bind de textura cuesta ~2 µs y el par
        // bind+punteros ~7 µs.
        //
        // El orden dentro del chunk (macizos antes que recortados, y por
        // textura) ya viene dado desde subirMallaAGPU, hecho una sola vez al
        // integrar la malla en vez de en cada frame.
        //
        // El early-Z sale mejor parado que antes: los chunks ya vienen
        // ordenados de cerca a lejos y ahora ese orden se respeta entero, en
        // vez de perderse al reagrupar por textura.
        {
            const bool hayVBO = (glBindBuffer != nullptr);

            // ⭐ ¿Se puede dibujar con el array de texturas y el shader?
            // Solo si el programa enlazo y hay capas cargadas. Si no, todo lo
            // de abajo cae solo al camino de siempre.
            const bool conShader = g_progTerreno.valido() && g_textureManager &&
                                   g_textureManager->arrayDisponible();
            bool shaderEncendido = false;

            bool cullApagado = false;
            const GLuint texHojaCull = g_textureManager ? g_textureManager->getTexture(MataPasto::NOMBRE_HOJA) : 0;
            const GLuint texMataCull = g_textureManager ? g_textureManager->getTexture(MataPasto::NOMBRE_TEXTURA) : 0;
            // ⭐ DOS FASES: PRIMERO TODO LO MACIZO, LUEGO TODO LO RECORTADO.
            // Cada una con su programa (ver crearPrograma en TerrenoGL.h): el
            // macizo no lleva `discard`, asi que la GPU descarta lo tapado ANTES
            // de pintarlo. Y el recorte llega con el z-buffer ya lleno de suelo.
            for (int fase = 0; fase < 2; ++fase) {
            if (conShader) {
                if (shaderEncendido) terminarShaderTerreno();
                g_progTerreno = (fase == 0) ? g_progMacizo : g_progConRecorte;
                prepararShaderTerreno(false);
                shaderEncendido = true;
            }
            for (const auto& info : visibleChunks) {
                Chunk* c = info.chunk;
                if (!hayVBO || c->vboUnico == 0 || c->batches.empty()) continue;

                bool bufferAtado = false;
                for (auto* batch : c->batches) {
                    if (!batch) continue;
                    if (batch->transparente) { batchesVacios++; continue; }
                    if (batch->recortado != (fase == 1)) continue;   // cada cosa en su fase
                    // La hierba 3D se ve por las dos caras SIN duplicar vertices:
                    // solo para sus batches se apaga el descarte de caras traseras.
                    {
                        // FPS 2026-12-22: y el rango del follaje de una cara (TextureBatch::dosCaras).
                        const bool dosCaras = batch->dosCaras || ((batch->texture == texHojaCull || batch->texture == texMataCull) && batch->texture != 0);
                        if (dosCaras != cullApagado) {
                            if (dosCaras) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE);
                            cullApagado = dosCaras;
                        }
                    }

                    // ⭐ VALIDACION EXHAUSTIVA: Detectar batches corruptos
                    if (batch->vertexCount == 0 ||
                        batch->vertexCount > 1000000) continue;
                    if (batch->vertexCount % 4 != 0) {
                        std::cerr << "⚠️ BATCH CORRUPTO: vertexCount no es múltiplo de 4: "
                                  << batch->vertexCount << std::endl;
                        continue;
                    }
                    if (batch->texture == 0) {
                        std::cerr << "⚠️ BATCH CORRUPTO: textura nula" << std::endl;
                        continue;
                    }

                    const bool porCapa = conShader && batch->porCapa;

                    // ⚠️ Si este rango NO va por capa pero el shader esta
                    // encendido, hay que apagarlo antes de dibujarlo: con el
                    // programa activo y los arrays de la tuberia fija
                    // apagados, un rango de los de siempre no dibuja NADA.
                    // Pasa cuando una textura se quedo sin capa y el chunk no
                    // pudo fundir sus rangos.
                    if (conShader && !porCapa && shaderEncendido) {
                        terminarShaderTerreno();
                        shaderEncendido = false;
                        bufferAtado = false;
                    }

                    // ⭐ Y AL REVES: SI TOCA CAPA Y EL SHADER ESTA APAGADO,
                    // HAY QUE VOLVER A ENCENDERLO.
                    //
                    // BUG QUE ESTO CORRIGE: el juego abortaba o se colgaba al
                    // entrar al mundo (4 de 4 intentos; con VOXELWORLD_ARRAY=0
                    // arrancaba siempre, lo que senalo al camino del shader).
                    //
                    // La rama de arriba apaga el shader cuando aparece un batch
                    // sin capa, pero no habia ninguna que lo volviera a
                    // encender. Asi que en cuanto UN batch se quedaba sin capa
                    // --una textura que no entro en el array, que es normal--
                    // todos los batches posteriores del frame, incluidos los
                    // que SI van por capa, se dibujaban con el programa apagado
                    // y los atributos genericos todavia habilitados.
                    //
                    // Eso es estado mixto: la tuberia fija leyendo punteros que
                    // no estan puestos y atributos genericos apuntando a un
                    // programa que ya no esta activo. El comportamiento es
                    // indefinido, y en esta GPU (HD 4000, driver de 2015) se
                    // manifiesta como un cuelgue dentro del driver.
                    //
                    // `bufferAtado = false` fuerza a recolocar los punteros con
                    // el modo correcto, que es lo que hace el cambio seguro.
                    if (conShader && porCapa && !shaderEncendido) {
                        prepararShaderTerreno(false);
                        shaderEncendido = true;
                        bufferAtado = false;
                    }

                    // El buffer y los punteros, UNA vez por chunk, y solo si
                    // de verdad hay algo opaco que dibujar.
                    if (!bufferAtado) {
                        glBindBuffer(GL_ARRAY_BUFFER, c->vboUnico);
                        atarPunteros(porCapa);
                        bufferAtado = true;
                    }

                    if (porCapa) {
                        // El recorte lo hace el shader con `discard`: el test
                        // de alfa de la tuberia fija no pinta nada aqui.
                        Render::pglUniform1f(g_progTerreno.uRecorte,
                                             batch->recortado ? 1.0f : 0.0f);
                    } else {
                        // El recorte por alfa, solo donde hace falta (ver la
                        // nota de mas arriba). Con el orden de los rangos,
                        // esto cambia como mucho una vez por chunk.
                        if (batch->recortado != alphaTestActivo) {
                            if (batch->recortado) glEnable(GL_ALPHA_TEST);
                            else                  glDisable(GL_ALPHA_TEST);
                            alphaTestActivo = batch->recortado;
                        }
                        g_textureManager->bindOptimized(batch->texture);
                    }

                    if (porCapa) pasarSolMalla(c);
                    glDrawArrays(GL_QUADS, batch->primerVertice, batch->vertexCount);

                    facesRendered += batch->vertexCount / 4;
                    batchesRendered++;
                }
            }
            TiempoGPU::marca(fase == 0 ? 2 : 3);   // macizo / recorte, por separado
            }   // fin de la fase
            if (cullApagado) glEnable(GL_CULL_FACE);

            if (shaderEncendido) terminarShaderTerreno();
            g_progTerreno = g_progConRecorte;   // el de siempre, para lo que venga despues
            // MEDIDO (2026-12-08): cuanto del paso opaco es el cesped y el musgo.
            const auto tPastoIni = std::chrono::steady_clock::now();
            dibujarCespedDenso(); TiempoGPU::marca(4);  // 10 000 fibras por bloque, todo el pasto hasta 40 m (render/CespedDenso.h)
            dibujarMusgoGPU();      // musgo y enredaderas: 9000 fibras por cara, crecen con los dias (render/MusgoGPU.h)
            g_usRenderPasto += std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - tPastoIni).count();
        }

        tPase1 = std::chrono::steady_clock::now();
        TiempoGPU::marca(5);

        // ⭐⭐⭐ PASE 2: RENDERIZAR BLOQUES TRANSPARENTES (agua con blending) ⭐⭐⭐
        //
        // ====================================================================
        // ⭐⭐ POR QUE HAY UNA PASADA DE PROFUNDIDAD ANTES DE MEZCLAR
        // ====================================================================
        // BUG REPORTADO: "al mirar un rio, las texturas de otros niveles de
        // agua del fondo se sobreponen y visualmente esta fatal".
        //
        // LA CAUSA, y no es face culling -- eso ya esta bien: es el ORDEN DE
        // MEZCLA. Con `glDepthMask(GL_FALSE)` el agua lee el z-buffer pero no
        // lo escribe, asi que NINGUNA cara de agua puede tapar a otra cara de
        // agua. Todas se mezclan, sin importar cual esta delante.
        //
        // El pase ordena los CHUNKS de lejos a cerca, y eso basta mientras cada
        // chunk aporte una lamina. Pero dentro de un chunk las caras salen en
        // el orden del mesher (barrido por Y, luego X, luego Z), que no tiene
        // nada que ver con la distancia a la camara. En un rio eso se ve fatal
        // porque es justo el caso peor:
        //
        //   - un cauce tiene celdas a MUCHOS niveles distintos (1/8, 3/8, 6/8)
        //   - cada nivel pone su lamina a una altura distinta
        //   - mirando rio abajo, la camara atraviesa decenas de esas laminas
        //
        // Resultado: cada pixel acumula seis o siete mezclas de laminas que
        // estan detras unas de otras, y el fondo del rio "sube" por encima de
        // la superficie. Es exactamente lo reportado.
        //
        // --------------------------------------------------------------------
        // LA SOLUCION: PRIMERO LA PROFUNDIDAD, DESPUES EL COLOR
        // --------------------------------------------------------------------
        // Se dibuja el agua DOS VECES:
        //
        //   PASADA A (esta)   solo profundidad, sin tocar el color. Deja en el
        //                     z-buffer la cara de agua MAS CERCANA de cada
        //                     pixel, que es la unica que el jugador ve.
        //   PASADA B (abajo)  el color, con `GL_EQUAL`: solo pasa el fragmento
        //                     cuya profundidad coincide con la que dejo A. O
        //                     sea, se mezcla UNA sola lamina por pixel.
        //
        // Con eso el orden dentro del chunk deja de importar: gane quien gane
        // la carrera del mesher, el z-buffer ya decidio cual es la de delante.
        //
        // --------------------------------------------------------------------
        // POR QUE NO SE ORDENAN LOS QUADS, QUE SERIA LO "CLASICO"
        // --------------------------------------------------------------------
        // Porque la geometria vive en un VBO por chunk y el orden de los quads
        // se fija AL MALLAR, no al dibujar. Ordenar por distancia cada frame
        // obligaria a reescribir el VBO de cada chunk con agua en cada frame --
        // varios MB de trafico por frame para resolver lo que el z-buffer
        // resuelve gratis. La pasada de profundidad cuesta una segunda
        // recorrida de los batches de agua (que son pocos: 3 rangos por chunk)
        // y ni un byte de trafico nuevo.
        //
        // --------------------------------------------------------------------
        // LO QUE SE PIERDE, DICHO CLARO
        // --------------------------------------------------------------------
        // Ver DOS laminas de agua a la vez (mirar a traves de una cascada y ver
        // el estanque detras teñido dos veces). Se gana que el agua se vea
        // solida y bien ordenada, que es lo que se pidio. Para un voxel de
        // agua opaca al 60% la mezcla doble no aportaba informacion: aportaba
        // el barro que motivo este reporte.
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        // ⭐ Se devuelve el test de alfa a como estaba al entrar en render().
        //
        // El pase opaco lo iba encendiendo y apagando por batch, asi que aqui
        // puede estar en cualquiera de los dos estados. Todo lo que se dibuja
        // despues -- el agua de este pase, y sobre todo el HUD, la mano y los
        // menus, que estan fuera de esta funcion -- da por hecho que sigue
        // encendido, como lo dejo el arranque. Sin esta linea, un frame que
        // acabara el pase opaco con un batch macizo dejaria la UI sin recorte
        // y los iconos saldrian con su fondo.
        if (!alphaTestActivo) glEnable(GL_ALPHA_TEST);

        // ⭐ OPTIMIZACIÓN: Renderizar transparentes de atrás hacia adelante (back-to-front)
        // Para blending correcto, invertir el orden de los chunks.
        //
        // ⚠️ AQUI NO SE PUEDE AGRUPAR POR TEXTURA COMO EN EL PASE OPACO.
        //
        // El pase 1 ordena por textura porque con el z-buffer el orden de
        // dibujo no altera el resultado. Con blending SI lo altera: dos laminas
        // de agua se mezclan en el orden en que se pintan, asi que agruparlas
        // por textura rompe el resultado. El orden lejos->cerca es obligatorio.
        //
        // Lo que SI se puede quitar es el trabajo por batch que no depende del
        // orden, y eso es lo que se hace aqui:
        //
        //   1. La matriz de textura se pone UNA VEZ para todo el pase en vez de
        //      un glPushMatrix/glTranslatef/glPopMatrix por batch. Todos los
        //      batches de este pase reciben el mismo desplazamiento (agua y
        //      lava comparten el scroll), asi que empujarla y sacarla mil veces
        //      dejaba exactamente la misma matriz que ponerla una.
        //
        //   2. Los batches opacos se filtran ANTES de pagar las validaciones.
        //      Estaban al reves: se validaba el batch entero -- cinco
        //      comprobaciones -- y solo despues se miraba si era del otro pase,
        //      descartando la mayoria. En un chunk tipico casi todos los
        //      batches son opacos.
        // ⭐ EL BUCLE DEL AGUA, EN UNA LAMBDA PORQUE SE RECORRE DOS VECES.
        //
        // La pasada de profundidad y la de color dibujan EXACTAMENTE la misma
        // geometria; lo unico que cambia es el estado de OpenGL que las rodea.
        // Tenerlo en un solo sitio es lo que garantiza que no se separen: si
        // las dos pasadas dibujaran conjuntos distintos, el `GL_EQUAL` de la
        // segunda no encontraria su pareja y el agua desapareceria a parches.
        // ⭐ EL AGUA: AHORA O AL FINAL DEL CUADRO (ver pasadasAgua).
        {
            std::vector<Chunk*> listaAgua;
            listaAgua.reserve(visibleChunks.size());
            for (auto it = visibleChunks.rbegin(); it != visibleChunks.rend(); ++it)
                listaAgua.push_back(it->chunk);              // de lejos a cerca
            if (g_aguaAlFinal) {
                aguaPendiente.swap(listaAgua);
                aguaOffU = waterOffsetU; aguaOffV = waterOffsetV;
            } else {
                aguaPendiente.clear();
                pasadasAgua(listaAgua, waterOffsetU, waterOffsetV);
            }
        }

        // Reparto de esta llamada a render(), en microsegundos.
        {
            using us = std::chrono::microseconds;
            const auto fin = std::chrono::steady_clock::now();
            g_usRenderCull  += std::chrono::duration_cast<us>(tCull  - tRenderIni).count();
            g_usRenderOrden += std::chrono::duration_cast<us>(tOrden - tCull).count();
            g_usRenderPase1 += std::chrono::duration_cast<us>(tPase1 - tOrden).count();
            g_usRenderPase2 += std::chrono::duration_cast<us>(fin    - tPase1).count();
            g_nRenderFrames++;
        }

        // Restaurar depth write
        glDepthMask(GL_TRUE);

        // VBO RENDERING: Desactivar vertex arrays
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        // ⭐ El formato de ahora (T2F_C4UB_V3F) ya no lleva normales, pero se
        // apaga igual: el formato anterior SI las encendia, y una partida que
        // venga de ese camino dejaria el puntero puesto apuntando a nada. Es
        // una llamada por frame y cierra la puerta del todo.
        glDisableClientState(GL_NORMAL_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glDisable(GL_FOG);  // Desactivar niebla para no afectar UI/HUD

        // ⭐ CUANTO TRABAJO SE LE MANDA A LA GPU, AL LOG
        //
        // El tiempo de render por si solo no dice si el problema es el numero
        // de LLAMADAS (batches) o el de PIXELES (caras): son cuellos distintos
        // y se arreglan de forma distinta. Cada 5 segundos basta para verlo sin
        // ensuciar el log.
        {
            static double ultimoAviso = 0.0;
            const double ahora = glfwGetTime();
            if (ahora - ultimoAviso >= 5.0) {
                ultimoAviso = ahora;
                std::cout << "[GPU] chunks=" << chunksRendered
                          << " culled=" << chunksCulled
                          << " batches=" << batchesRendered
                          << " vacios=" << batchesVacios
                          << " caras=" << facesRendered;
                if (g_nRenderFrames > 0) {
                    const double n = (double)g_nRenderFrames;
                    std::cout << " | render(ms): cull=" << (g_usRenderCull / 1000.0 / n)
                              << " orden=" << (g_usRenderOrden / 1000.0 / n)
                              << " opaco=" << (g_usRenderPase1 / 1000.0 / n) << " (pasto=" << (g_usRenderPasto / 1000.0 / n) << " lista=" << (g_usPastoLista / 1000.0 / n) << " rehecha " << g_nPastoRehecho << "/" << n << ")"
                              << " agua=" << (g_usRenderPase2 / 1000.0 / n);
                    g_usRenderCull = g_usRenderOrden = 0;
                    g_usRenderPase1 = g_usRenderPase2 = 0; g_usRenderPasto = 0; g_usPastoLista = 0; g_nPastoRehecho = 0;
                    g_nRenderFrames = 0;
                }
                std::cout << std::endl;

                // ============================================================
                // ⭐ CENSO DE ESTADOS Y FRAME PACING (§61, §62)
                // ============================================================
                // Esto es lo que convierte "a veces se ven agujeros" en un
                // dato accionable. Sin el censo, un chunk atascado es
                // indistinguible de un chunk que todavia no ha llegado, y las
                // dos cosas se arreglan de forma distinta.
                //
                // Se imprime solo lo que NO esta en el camino feliz: en
                // regimen estacionario la linea sale corta (todo LISTO) y
                // cualquier cosa rara salta a la vista.
                metricas.limpiar();
                for (const auto& p : chunks)
                    if (p.second) metricas.enEstado[(int)p.second->estado]++;

                std::cout << "[STREAM]";
                for (int i = 0; i < (int)Streaming::Estado::_COUNT; ++i) {
                    if (metricas.enEstado[i] == 0) continue;
                    std::cout << " " << Streaming::nombreEstado((Streaming::Estado)i)
                              << "=" << metricas.enEstado[i];
                }
                std::cout << " | rescatados=" << metricas.rescatados
                          << " cancelados=" << metricas.cancelados
                          << " fallidos=" << metricas.fallidos;

                // ⭐ Solo aparece si vale algo distinto de 0, y si aparece es un
                // BUG: un hilo de mallado muerto dentro del mesher. El detalle
                // (chunk, celda, bloque) va a cerr desde vigilarWorkers; aqui
                // solo el recuento, para que salte a la vista en el informe.
                if (metricas.workersColgados > 0)
                    std::cout << " | ⚠️ WORKERS COLGADOS=" << metricas.workersColgados;

                // Costuras: cuantas veces se mallo sin los cuatro vecinos,
                // cuantas se horneo igual (cada una es un parpadeo potencial) y
                // cuantas de esas se corrigieron solas al llegar el vecino.
                {
                    int deuda = 0;
                    for (const auto& p : chunks)
                        if (p.second && p.second->bordeProvisional) ++deuda;
                    std::cout << " | costuras: sinVecinos=" << g_diagMalladoSinVecinos.load()
                              << " provisionales=" << g_diagMalladoBordeRoto.load()
                              << " saldadas=" << g_diagBordesSaldados
                              << " | setBlock: n=" << g_nLuzLocal
                              << " luz=" << (g_nLuzLocal ? g_usLuzLocal / g_nLuzLocal : 0) << "us"
                              << " | espera: n=" << g_nEsperaJugador
                              << " media=" << (g_nEsperaJugador ? g_msEsperaJugador / g_nEsperaJugador : 0.0) << "ms"
                              << " peor=" << g_msPeorEsperaJugador << "ms porTex=" << g_nEsperaPorTextura << " descUrg=" << g_nDescarteUrgente
                              << " desfasadas=" << g_nMallaDesfasada
                              << " sinFundir=" << g_nChunkSinFundir
                              << " batchSinCapa=" << g_nBatchSinCapa
                              << " texCulpable=" << g_texSinCapa
                              << " pendientes=" << deuda
                              << " follaje=" << g_diagRemalladoFollaje.load();
                }

                std::cout << " | presup(ms) gen=" << presupuesto.generacionMs
                          << " malla=" << presupuesto.malladoMs
                          << " subida=" << presupuesto.subidaMs;

                // Estado por worker: cual esta dentro del mesher, en que chunk y
                // cuanto lleva. Sustituye a la baliza global, que con tres hilos
                // escribiendo encima no distinguia "uno colgado" de "tres".
                {
                    const double ahoraB = glfwGetTime();
                    std::cout << " | hilos:";
                    for (size_t i = 0; i < mallaThreads.size() &&
                                       i < (size_t)MAX_WORKERS_MALLA; ++i) {
                        const BalizaWorker& b = g_baliza[i];
                        if (!b.activo.load()) { std::cout << " [" << i << "]libre"; continue; }
                        std::cout << " [" << i << "](" << b.chunkX.load() << ","
                                  << b.chunkZ.load() << ")f" << b.fase.load()
                                  << " " << (ahoraB - b.ultimoLatido.load()) << "s";
                    }
                }

                // TEMPORAL (diagnostico del candado atascado).
                std::cout << " | candado: saltados=" << g_diagSaltadosPorCandado
                          << " sinDueno=" << g_diagCandadoSinDueno
                          << " conMalla=" << g_diagCandadoConMalla;
                g_diagSaltadosPorCandado = 0;
                g_diagCandadoSinDueno = 0;
                g_diagCandadoConMalla = 0;

                // TEMPORAL: estado real de las colas de mallado.
                {
                    size_t qIn = 0, qOut = 0;
                    { std::lock_guard<std::mutex> l(mallaQueueMutex); qIn = mallaQueue.size(); }
                    { std::lock_guard<std::mutex> l(mallaDoneMutex);  qOut = mallaDone.size(); }
                    std::cout << " | colas: entrada=" << qIn << " salida=" << qOut
                              << " inFlight=" << mallaInFlight.size()
                              << " topeMallas=" << g_diagTopeMallas
                              << " workers=" << mallaThreads.size()
                              << " run=" << (mallaRunning.load() ? 1 : 0)
                              << " | integradas=" << g_diagIntegradas
                              << " descPos=" << g_diagDescartadasPos
                              << " descNoOk=" << g_diagDescartadasNoOk
                              << " | worker: ent=" << g_diagWorkerEntradas.load()
                              << " sal=" << g_diagWorkerSalidas.load()
                              << " dentro=" << g_diagWorkerDentro.load()
                              << " baliza=" << g_diagBalizaFase.load()
                              << " ticks=" << g_diagBalizaTicks.load()
                              << " celdas=" << g_diagBalizaCeldas.load()
                              << " ultCelda=(" << ((g_diagBalizaCelda.load() >> 20) & 0xFFF)
                              << "," << ((g_diagBalizaCelda.load() >> 8) & 0xFFF)
                              << "," << (g_diagBalizaCelda.load() & 0xFF) << ")"
                              << " ultBloque=" << g_diagBalizaBloque.load();
                    g_diagIntegradas = 0;
                    g_diagDescartadasPos = 0;
                    g_diagDescartadasNoOk = 0;
                }

                // ⭐ FRAME PACING (§52): la media miente.
                //
                // Un juego a 140 FPS de media con caidas a 20 se siente peor
                // que uno clavado a 90. El 1% y el 0.1% low son los que
                // delatan el microstuttering que el promedio esconde.
                if (!metricas.muestrasFrame.empty()) {
                    std::cout << " | 1%low=" << metricas.percentilPeor(0.01f)
                              << "ms 0.1%low=" << metricas.percentilPeor(0.001f)
                              << "ms";
                }

                // Coste medio por fase, para saber DONDE se va el tiempo.
                if (metricas.nGeneracion > 0)
                    std::cout << " | genMed=" << (metricas.msGeneracion / metricas.nGeneracion) << "ms";
                // Coste medio de mallar un chunk, medido dentro del worker.
                {
                    const int n = g_nMalladoWorker.load();
                    if (n > 0)
                        std::cout << " mallaMed="
                                  << (g_usMalladoWorker.load() / 1000.0 / n) << "ms"
                                  << " (celdas=" << (g_usMallaCeldas.load() / 1000.0 / n)
                                  << " greedy=" << (g_usMallaGreedy.load() / 1000.0 / n)
                                  << " empaque=" << (g_usMallaEmpaque.load() / 1000.0 / n)
                                  << ")";
                }
                std::cout << std::endl;
            }
        }
    }
