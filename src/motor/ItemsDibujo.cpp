// ============================================================================
// ⭐ ITEMS -- RECOGER, DIBUJAR ITEMS EN 3D Y SUS ICONOS
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// LOS PEDACITOS DEL SUELO SE RECOGEN CON F
// ============================================================================
// PEDIDO: "en vez de romperse, cuando el jugador lo mira [...] te aparece una
// imagen arriba de tu hotbar del boton F, y al presionarlo recoge
// automaticamente el pedazo".

// ¿El jugador esta mirando un pedacito? Devuelve su celda en `pos`.
bool pedazoMirado(GameState* state, Vec3i& pos) {
    const RaycastResult r = raycastBlock(state->world, ojoDelJugador(state->player),
                                         state->player.getForward(), 5.0f);
    if (!r.hit) return false;
    if (!seRecogeConF(state->world.getBlock(r.blockPos.x, r.blockPos.y,
                                            r.blockPos.z)))
        return false;
    pos = r.blockPos;
    return true;
}

// ============================================================================
// EL CADAVER DEL PECARI TAMBIEN SE RECOGE CON F
// ============================================================================
// PEDIDO: "que si le presionas F, te de un nuevo item llamado Cadaver de
// Pecari".
//
// Indice del cadaver mirado, o -1. Se recoge el cuerpo solo si esta MAS CERCA
// que el primer bloque macizo de la mirada: a traves de una pared no se coge
// nada. La hierba y las plantas no tapan: el cuerpo suele estar tirado
// encima de ellas.
int cadaverMirado(GameState* state) {
    if (!state->pecaries) return -1;
    const Vec3 ojo = ojoDelJugador(state->player);
    const Vec3 dir = state->player.getForward();
    constexpr float ALCANCE = 5.0f;
    float distancia = ALCANCE;
    const int i = state->pecaries->cadaverApuntado(ojo.x, ojo.y, ojo.z,
                                                   dir.x, dir.y, dir.z,
                                                   ALCANCE, distancia);
    if (i < 0) return -1;
    const RaycastResult r = raycastBlock(state->world, ojo, dir, ALCANCE);
    if (r.hit && r.distance < distancia &&
        isBlockSolid(state->world.getBlock(r.blockPos.x, r.blockPos.y, r.blockPos.z)))
        return -1;
    return i;
}

// El cuerpo sale del mundo y entra al inventario. Si no cabe, se queda donde
// esta: dejarlo caer "como item" seria tirarlo al suelo otra vez.
bool recogerCadaverMirado(GameState* state) {
    const int i = cadaverMirado(state);
    if (i < 0) return false;
    // El item de SU especie (2026-12-17): el de labios blancos tiene el suyo.
    const BlockType item = state->pecaries->especieDeCadaver(i) == 1 ? BLOCK_CADAVER_PECARI_LABIOS
                                                                     : BLOCK_CADAVER_PECARI;
    if (!state->inventory.addItem(item, 1)) return true;
    state->pecaries->retirarCadaver(i);
    return true;
}

// Y el de un colibri (2026-12-17), igual: F lo recoge si no hay pared delante.
int cadaverColibriMirado(GameState* state) {
    const Vec3 ojo = ojoDelJugador(state->player);
    const Vec3 dir = state->player.getForward();
    constexpr float ALCANCE = 5.0f;
    const int i = state->colibries.cadaverApuntado(ojo.x, ojo.y, ojo.z, dir.x, dir.y, dir.z, ALCANCE);
    if (i < 0) return -1;
    const Colibries::Cadaver& c = state->colibries.cadaveres[(size_t)i];
    const float dx = c.x - ojo.x, dy = c.y - ojo.y, dz = c.z - ojo.z;
    const RaycastResult r = raycastBlock(state->world, ojo, dir, ALCANCE);
    if (r.hit && r.distance + 0.3f < std::sqrt(dx * dx + dy * dy + dz * dz) &&
        isBlockSolid(state->world.getBlock(r.blockPos.x, r.blockPos.y, r.blockPos.z)))
        return -1;
    return i;
}
bool recogerCadaverColibriMirado(GameState* state) {
    const int i = cadaverColibriMirado(state);
    if (i < 0) return false;
    const Colibries::Cadaver& c = state->colibries.cadaveres[(size_t)i];
    const BlockType item = cadaverColibriDe(Colibries::especieDe(c.especie).id);
    if (item == BLOCK_AIR || !state->inventory.addItem(item, 1)) return true;
    state->colibries.retirarCadaver(i);
    return true;
}

// Lo que suelta va directo al inventario. Si no cabe, cae al suelo.
// El item dejado en el suelo que se esta mirando (indice en state->items), o -1.
// No se coge a traves de una pared: tiene que estar antes que el primer bloque
// macizo de la mirada.
int itemTiradoMirado(GameState* state) {
    static std::vector<ItemsTirados::Cuerpo> cuerpos;
    static std::vector<int> cual;
    cuerpos.clear();
    cual.clear();
    for (size_t i = 0; i < state->items.size(); ++i) {
        const ItemEntity& it = state->items[i];
        if (!it.tirado) continue;
        cual.push_back((int)i);
        cuerpos.push_back({ it.position.x, it.position.y, it.position.z, 0.0f, it.onGround });
    }
    if (cuerpos.empty()) return -1;
    const Vec3 o = ojoDelJugador(state->player), d = state->player.getForward();
    float alcance = ItemsTirados::ALCANCE_F;
    const RaycastResult r = raycastBlock(state->world, o, d, 5.0f);
    if (r.hit && isBlockSolid(state->world.getBlock(r.blockPos.x, r.blockPos.y, r.blockPos.z)))
        alcance = (std::min)(alcance, r.distance + 0.6f);
    const int k = ItemsTirados::mirado(cuerpos, o.x, o.y, o.z, d.x, d.y, d.z, alcance);
    return k < 0 ? -1 : cual[(size_t)k];
}
bool recogerItemTirado(GameState* state) {
    const int i = itemTiradoMirado(state);
    if (i < 0) return false;
    if (esHerramientaGastable(state->items[(size_t)i].blockType)) {
        // Con la vida que tenia al dejarla (addItem apila y la perderia).
        state->inventory.addHerramienta(state->items[(size_t)i].blockType,
                                        state->items[(size_t)i].vidaMedios);
    } else if (!state->inventory.addItem(state->items[(size_t)i].blockType, 1)) return false;   // sin sitio
    g_estad.contar(Estadisticas::ITEMS_RECOGIDOS);
    state->items.erase(state->items.begin() + i);
    return true;
}

void recogerPedazoMirado(GameState* state) {
    // El cuerpo va primero: esta tirado encima del suelo, asi que si se le
    // mira, se le mira a el y no al pedacito que tenga debajo.
    if (recogerCadaverMirado(state)) { ++g_recogidas; return; }
    if (recogerCadaverColibriMirado(state)) { ++g_recogidas; return; }
    // Luego lo que el jugador dejo a proposito (nopal, maguey).
    if (recogerItemTirado(state)) { ++g_recogidas; return; }

    Vec3i p;
    if (!pedazoMirado(state, p)) return;
    ++g_recogidas;       // el cuerpo hace el gesto de recoger
    g_estad.contar(Estadisticas::PEDAZOS_RECOGIDOS);
    const BlockType t = state->world.getBlock(p.x, p.y, p.z);

    const Vec3 suelo(p.x + 0.5f, p.y + 0.5f, p.z + 0.5f);
    for (const BlockDrop& d : getBlockDrops(t, p.x, p.y, p.z)) {
        if (d.chance < 1.0f) continue;
        for (int i = 0; i < d.count; ++i)
            if (!state->inventory.addItem(d.itemType, 1))
                state->spawnItem(suelo, d.itemType);
    }

    state->world.setBlock(p.x, p.y, p.z, BLOCK_AIR);
    revisarSoporte(state->world, p.x, p.y, p.z);
    static const int LADOS[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0},
                                     {0,-1,0}, {0,0,1}, {0,0,-1} };
    for (const auto& l : LADOS)
        if (esAguaCualquiera(state->world.getBlock(p.x + l[0], p.y + l[1], p.z + l[2])))
            state->world.scheduleWaterUpdate(p.x + l[0], p.y + l[1], p.z + l[2]);
}
const ModeloItem3D::Malla& modeloInflado(const std::string& ruta, ModeloItem3D::Forma forma) {
    static std::unordered_map<std::string, ModeloItem3D::Malla> cache;
    const std::string clave = ruta + "#" + std::to_string((int)forma) + "#" + std::to_string(g_item3dLod);
    auto it = cache.find(clave);
    if (it != cache.end()) return it->second;
    std::vector<unsigned char> opaco;
    int w = 0, h = 0;
    ModeloItem3D::Malla m;
    if (SiluetaItem::leerAlpha(ruta.c_str(), opaco, w, h)) {
        int rw = 0, rh = 0;
        // 2026-12-13: siempre a medio pixel (S=2). Con S=1 una linea de una
        // celda de ancho (el mango lejano) tenia sus cuatro esquinas en el borde
        // y salia PLANA, de grosor cero: de canto no se veia. Para no pagarlo en
        // triangulos, el suelto cercano baja de 32 a 20 de lado.
        const int lado = g_item3dLod == 2 ? 10 : (g_item3dLod == 1 ? 20 : 32);
        const std::vector<unsigned char> chica = ModeloItem3D::reducir(opaco, w, h, lado, rw, rh);
        m = ModeloItem3D::construir(chica, rw, rh, ModeloItem3D::radioPara(forma, rw > rh ? rw : rh), 2);
    }
    return cache.emplace(clave, std::move(m)).first->second;
}
GLuint texturaModelo3D(const std::string& ruta) {
    static std::unordered_map<std::string, GLuint> cache;
    auto it = cache.find(ruta);
    if (it != cache.end()) return it->second;
    GLuint tex = 0;
    int w = 0, h = 0, canales = 0;
    // Sin voltear, con el volteo del HILO (render/StbVolteo.h): con el global, en
    // cuanto el cesped ponia el suyo, salia volteada.
    unsigned char* datos = StbVolteo::cargar(ruta.c_str(), &w, &h, &canales, 4, false);
    if (datos && w > 0 && h > 0) {
        std::vector<unsigned char> rgba(datos, datos + (size_t)w * h * 4);
        ModeloItem3D::rellenarTransparente(rgba, w, h);
        // Las texturas enormes (1536 de lado) no hacen falta tan grandes en un item.
        while (w > 512 || h > 512) {
            const int nw = (std::max)(1, w / 2), nh = (std::max)(1, h / 2);
            std::vector<unsigned char> chica((size_t)nw * nh * 4);
            for (int y = 0; y < nh; ++y)
                for (int x = 0; x < nw; ++x)
                    for (int c = 0; c < 4; ++c) {
                        int s = 0;
                        for (int dy = 0; dy < 2; ++dy)
                            for (int dx = 0; dx < 2; ++dx)
                                s += rgba[(((size_t)(std::min)(h - 1, y * 2 + dy)) * w + (std::min)(w - 1, x * 2 + dx)) * 4 + c];
                        chica[((size_t)y * nw + x) * 4 + c] = (unsigned char)(s / 4);
                    }
            rgba.swap(chica); w = nw; h = nh;
        }
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F /* GL_CLAMP_TO_EDGE */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        if (g_textureManager) g_textureManager->bindForUI(0);
        else glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (datos) stbi_image_free(datos);
    return cache.emplace(ruta, tex).first->second;
}
static const MuestraDeIcono& muestraDeIcono(BlockType t) {
    static std::unordered_map<int, MuestraDeIcono> cache;
    auto it = cache.find((int)t);
    if (it != cache.end()) return it->second;
    MuestraDeIcono m;
    const std::string ruta = g_itemTextures.rutaDe((int)t);
    std::vector<unsigned char> opaco;
    int w = 0, h = 0;
    if (!ruta.empty() && SiluetaItem::leerAlpha(ruta.c_str(), opaco, w, h) && w > 0 && h > 0) {
        double sx = 0.0, sy = 0.0, n = 0.0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (opaco[(size_t)y * w + x]) { sx += x; sy += y; n += 1.0; }
        if (n > 0.0) {
            const int cx = (int)(sx / n), cy = (int)(sy / n);
            // El cuadrado mas grande alrededor del centro que sigue (casi) todo dentro.
            int r = 1;
            const int tope = (std::min)(w, h) / 3;
            for (int prueba = 2; prueba <= tope; ++prueba) {
                int dentro = 0, total = 0;
                for (int y = cy - prueba; y <= cy + prueba; ++y)
                    for (int x = cx - prueba; x <= cx + prueba; ++x) {
                        ++total;
                        if (x >= 0 && y >= 0 && x < w && y < h && opaco[(size_t)y * w + x]) ++dentro;
                    }
                if (dentro * 100 < total * 97) break;
                r = prueba;
            }
            m.u = ((float)cx + 0.5f) / (float)w;
            m.v = 1.0f - ((float)cy + 0.5f) / (float)h;      // la textura va con el eje vertical al reves
            m.ru = (float)r / (float)w;
            m.rv = (float)r / (float)h;
            m.hay = r >= 2;
        }
    }
    return cache.emplace((int)t, m).first->second;
}
static void dibujarMateria(BlockType t, Materia::Clase clase, float luzIt, bool enMano) {
    const MateriaModelo::Modelo mo = Materia::modeloDe(t);
    if (!mo.tris || mo.n <= 0) return;
    const float W = Materia::anchoDe(clase) * (enMano ? 0.80f : 1.0f);
    const MuestraDeIcono& mu = muestraDeIcono(t);
    const bool conTextura = mu.hay && clase != Materia::FRASCO;
    float col[3] = { 0.78f, 0.78f, 0.78f };
    if (Quimica::enRango(t)) {
        const Quimica::Color cq = Quimica::colorDe(t);
        col[0] = cq.r / 255.0f; col[1] = cq.g / 255.0f; col[2] = cq.b / 255.0f;
    }
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    if (conTextura) {
        glEnable(GL_TEXTURE_2D);
        if (g_textureManager) g_textureManager->bindForUI((GLuint)g_itemTextures.resolve((int)t));
    } else {
        glDisable(GL_TEXTURE_2D);
    }
    if (enMano) glTranslatef(0.0f, 0.0f, 0.2f * 0.35f);
    const bool tumbado = g_itemTumbado && !enMano;
    const float medio = 0.5f * mo.alto;
    glBegin(GL_TRIANGLES);
    for (int k = 0; k < mo.n; ++k) {
        const MateriaModelo::Tri& tr = mo.tris[k];
        // Por donde se proyecta la textura: por el eje hacia el que mas mira la cara.
        const float ax = tr.p[3] - tr.p[0], ay = tr.p[4] - tr.p[1], az = tr.p[5] - tr.p[2];
        const float bx = tr.p[6] - tr.p[0], by = tr.p[7] - tr.p[1], bz = tr.p[8] - tr.p[2];
        const float nx = std::fabs(ay * bz - az * by), ny = std::fabs(az * bx - ax * bz), nz = std::fabs(ax * by - ay * bx);
        const int eje = (ny >= nx && ny >= nz) ? 1 : (nx >= nz ? 0 : 2);
        float f = luzIt * tr.luz;
        float r = f, g = f, b = f;
        if (!conTextura) { r *= col[0]; g *= col[1]; b *= col[2]; }
        if (tr.parte == 1) { r = f * 0.80f; g = f * 0.90f; b = f * 0.94f; }            // vidrio
        else if (tr.parte == 2) { r = f * 0.56f; g = f * 0.39f; b = f * 0.24f; }       // corcho
        glColor3f(r > 1.0f ? 1.0f : r, g > 1.0f ? 1.0f : g, b > 1.0f ? 1.0f : b);
        for (int v = 0; v < 3; ++v) {
            const float mx = tr.p[v * 3], my = tr.p[v * 3 + 1], mz = tr.p[v * 3 + 2];
            if (conTextura) {
                const float s = eje == 0 ? mz : mx;
                const float q = eje == 1 ? mz : (my - medio);
                glTexCoord2f(mu.u + mu.ru * 1.8f * s, mu.v + mu.rv * 1.8f * q);
            }
            if (tumbado) glVertex3f(mx * W, -mz * W, my * W - 0.5f * ItemsTirados::GROSOR);
            else         glVertex3f(mx * W, (my - medio) * W, mz * W);
        }
    }
    glEnd();
    glPopAttrib();
    if (g_textureManager) g_textureManager->invalidateBindCache();
}

// ============================================================================
// EL TAZON EN 3D, CON SU LIQUIDO
// ============================================================================
// PEDIDO: "que los tazones sean 3D y sean de su forma pero el agua sea 3D, o
// sea, que tenga las texturas pero cambie la forma a la adaptada a la idea".
//
// Un cuenco torneado: un perfil (radio, altura) girado en 14 gajos, con pared
// por fuera y por dentro. Va vestido con la madera de SU icono (la del tazon
// vacio de su misma madera, para que el azul del agua del dibujo no acabe en
// las paredes). Si lleva agua o aguamiel, dentro va el liquido: un disco con su
// color, translucido y un poco abombado en el borde (el menisco).
static void dibujarTazon(BlockType t, float luzIt, bool enMano) {
    const BlockType vacio = esTazonVacio(t) ? t : juegoDeTazon(juegoDelTazon(t)).vacio;
    const MuestraDeIcono& mu = muestraDeIcono(vacio);
    const float W = enMano ? 0.36f : 0.44f;
    //                              radio  altura
    static const float PF[9][2] = { {0.00f, 0.00f}, {0.30f, 0.00f}, {0.44f, 0.10f}, {0.50f, 0.24f}, {0.50f, 0.30f},
                                    {0.45f, 0.30f}, {0.41f, 0.15f}, {0.27f, 0.07f}, {0.00f, 0.07f} };
    constexpr int GAJOS = 14;
    constexpr float ALTO = 0.30f, DOS_PI = 6.2831853f;
    const bool tumbado = g_itemTumbado && !enMano;
    auto V = [&](float x, float y, float z) {
        if (tumbado) glVertex3f(x * W, -z * W, y * W - 0.5f * ItemsTirados::GROSOR);
        else         glVertex3f(x * W, (y - 0.5f * ALTO) * W, z * W);
    };
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_COLOR_BUFFER_BIT);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    if (mu.hay) {
        glEnable(GL_TEXTURE_2D);
        if (g_textureManager) g_textureManager->bindForUI((GLuint)g_itemTextures.resolve((int)vacio));
    } else {
        glDisable(GL_TEXTURE_2D);
    }
    if (enMano) glTranslatef(0.0f, 0.0f, 0.2f * 0.35f);
    glBegin(GL_TRIANGLES);
    for (int s = 0; s < GAJOS; ++s) {
        const float a0 = DOS_PI * (float)s / (float)GAJOS, a1 = DOS_PI * (float)(s + 1) / (float)GAJOS;
        const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
        // Una luz de lado, para que se lea redondo.
        const float lado = 0.78f + 0.22f * std::cos(0.5f * (a0 + a1) - 0.9f);
        for (int k = 0; k < 8; ++k) {
            const float r0 = PF[k][0], y0 = PF[k][1], r1 = PF[k + 1][0], y1 = PF[k + 1][1];
            const bool dentro = k >= 5;
            float f = luzIt * lado * (dentro ? 0.78f : 1.0f) * (k == 0 ? 0.70f : 1.0f);
            if (f > 1.0f) f = 1.0f;
            if (mu.hay) glColor3f(f, f, f); else glColor3f(f * 0.62f, f * 0.45f, f * 0.28f);
            auto P = [&](float r, float y, float cs, float sn) {
                if (mu.hay) glTexCoord2f(mu.u + mu.ru * 1.7f * r * cs, mu.v + mu.rv * 1.7f * r * sn);
                V(r * cs, y, r * sn);
            };
            P(r0, y0, c0, s0); P(r1, y1, c0, s0); P(r1, y1, c1, s1);
            P(r0, y0, c0, s0); P(r1, y1, c1, s1); P(r0, y0, c1, s1);
        }
    }
    glEnd();
    // El liquido.
    const bool agua = esTazonConAgua(t), miel = esTazonConAguamiel(t);
    if (agua || miel) {
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        const float lr = agua ? 0.22f : 0.86f, lg = agua ? 0.52f : 0.66f, lb = agua ? 0.88f : 0.26f;
        const float f = luzIt > 1.0f ? 1.0f : luzIt;
        constexpr float NIVEL = 0.245f, RADIO = 0.435f;
        glBegin(GL_TRIANGLES);
        for (int s = 0; s < GAJOS; ++s) {
            const float a0 = DOS_PI * (float)s / (float)GAJOS, a1 = DOS_PI * (float)(s + 1) / (float)GAJOS;
            // El centro, mas claro (el brillo); el borde sube un pelo: el menisco.
            glColor4f(f * (lr + 0.25f), f * (lg + 0.22f), f * (lb + 0.10f > 1.0f ? 1.0f : lb + 0.10f), 0.80f);
            V(0.0f, NIVEL, 0.0f);
            glColor4f(f * lr, f * lg, f * lb, 0.86f);
            V(RADIO * std::cos(a0), NIVEL + 0.012f, RADIO * std::sin(a0));
            V(RADIO * std::cos(a1), NIVEL + 0.012f, RADIO * std::sin(a1));
        }
        glEnd();
    }
    glPopAttrib();
    if (g_textureManager) g_textureManager->invalidateBindCache();
}
void dibujarItem3D(BlockType tipoItem, float luzIt, bool enMano) {
    static const bool sinListas = getenv("VOXELWORLD_SIN_LISTAS") != nullptr;     // para medir
    if (enMano || sinListas) { dibujarItem3DDirecto(tipoItem, luzIt, enMano); return; }
    constexpr int ESCALONES = 20;
    int cubo = (int)(luzIt * (float)ESCALONES + 0.5f);
    cubo = cubo < 0 ? 0 : (cubo > 2 * ESCALONES ? 2 * ESCALONES : cubo);
    static std::unordered_map<uint64_t, GLuint> listas;       // 0 = visto una vez, aun sin grabar
    const uint64_t clave = ((uint64_t)(uint32_t)tipoItem << 9) | (uint64_t)cubo | ((uint64_t)g_item3dLod << 6) |
                           (g_itemTumbado ? 0x100u : 0u);
    auto it = listas.find(clave);
    if (it == listas.end()) {
        if (listas.size() > 6000) {                           // tope: se tiran todas y se vuelve a empezar
            for (const auto& par : listas) if (par.second) glDeleteLists(par.second, 1);
            listas.clear();
        }
        listas.emplace(clave, 0u);
        dibujarItem3DDirecto(tipoItem, luzIt, false);
        return;
    }
    if (it->second == 0u) {
        const GLuint lista = glGenLists(1);
        if (lista == 0u) { dibujarItem3DDirecto(tipoItem, luzIt, false); return; }
        // Que el enlace de la textura quede GRABADO en la lista: si la cuenta de
        // texturas cree que ya esta enlazada, se lo salta y la lista saldria con
        // la textura que hubiera en ese momento.
        if (g_textureManager) g_textureManager->invalidateBindCache();
        glNewList(lista, GL_COMPILE);
        dibujarItem3DDirecto(tipoItem, (float)cubo / (float)ESCALONES, false);
        glEndList();
        it->second = lista;
    }
    glCallList(it->second);
    // La lista cambia la textura enlazada por debajo de quien lleva la cuenta.
    if (g_textureManager) g_textureManager->invalidateBindCache();
}
void dibujarItem3DDirecto(BlockType tipoItem, float luzIt, bool enMano) {
    // Los huevos de spawn y los cadaveres: el animal en pequeno, no un cubo de
    // piedra (no tienen PNG; ver dibujarAnimalComoItem).
    if (dibujarAnimalComoItem(tipoItem, luzIt, enMano)) return;
    // Los tazones, torneados y con su liquido dentro.
    if (esTazon(tipoItem)) { dibujarTazon(tipoItem, luzIt, enMano); return; }
    // Lo que tiene clase de materia lleva la forma de su clase (MateriaItem.h).
    {
        const Materia::Clase mc = Materia::claseDe(tipoItem);
        if (mc != Materia::NINGUNA) { dibujarMateria(tipoItem, mc, luzIt, enMano); return; }
    }
    // El cuerpo es el del bucle de antes, que leia `item.blockType`.
    const struct { BlockType blockType; } item{ tipoItem };

            // Escala más pequeña (0.2 = 20% del tamaño normal)
            float scale = 0.2f;

            // ================================================================
            // ⭐⭐ LA PENCA SUELTA OCUPA SU CASILLA
            // ================================================================
            // PEDIDO: "que el bloque de penca de nopal suelto no sea la textura
            // de imagen solo, quiero que sea del mismo tamano que el espacio y
            // 3D".
            //
            // `scale` es el SEMILADO: con 0.2 el item mide 0.4 bloques, menos
            // de la mitad de su casilla. Para un pedazo de cobre o un pedernal
            // esta bien --son objetos pequenos-- pero una penca de nopal es una
            // pieza grande: tirada en el suelo tiene que leerse como la penca
            // que era, no como una ficha.
            //
            // 0.45 de semilado = 0.9 bloques de lado: llena la celda dejando un
            // margen minimo para que no se incruste en los bloques de al lado
            // al rotar (el item gira sobre su eje, y en la diagonal un cuadrado
            // de lado L barre L*1.41).
            //
            // ⚠️ SOLO LAS PENCAS, NO TODO `esCactusSuelto`.
            //
            // Ese grupo incluye tambien la BABA, las ESPINAS y las TUNAS, que
            // son piezas pequenas: una tuna del tamano de la casilla seria una
            // sandia, y la baba es un charco de mucilago, no una hoja.
            //
            // Las CINCO que si son penca --y las cinco tienen que ir juntas, o
            // lavar una penca la encogeria a la mitad delante del jugador:
            //
            //   CLADODIO   la penca recien cortada
            //   MOJADO     la misma, ya lavada y sin espinas
            //   SECO       la misma, curada al sol
            //   SIN_BABA   la misma, desbabada
            //   TIRAS      la misma, cortada en tiras (sigue siendo el cladodio
            //              entero: se corta, no se parte en trozos sueltos)
            //
            // `esPencaDeNopal` vive en BlockType.h para que esta lista no se
            // duplique: el grosor de mas abajo pregunta lo mismo.
            if (esPencaDeNopal(item.blockType)) scale = 0.45f;

            auto ajusteMano = [&](bool plano) {
                if (!enMano) return;
                if (plano) {
                    glRotatef(-45.0f, 0, 0, 1);
                    glTranslatef(scale * 0.80f, 0.0f, 0.0f);
                } else {
                    glTranslatef(0.0f, 0.0f, scale * 0.45f);
                    glScalef(0.50f, 0.50f, 0.50f);
                }
            };

            // ================================================================
            // ITEMS 3D: LA SILUETA DE LA TEXTURA, CON GROSOR
            // ================================================================
            // Los items sueltos se dibujaban como un CUBO con la textura
            // envuelta en las seis caras. Para un bloque eso esta bien, pero
            // para un pedazo de cobre o un pedernal se veia como un cubo con
            // el dibujo estampado, no como el objeto.
            //
            // Ahora estos items se dibujan como su PROPIA FORMA: la textura
            // se pone a doble cara (delante y detras) y se le da grosor con
            // un borde, de modo que se ve como una pieza plana con volumen,
            // igual que en el genero. La silueta sale sola porque el PNG
            // lleva su fondo transparente y GL_ALPHA_TEST lo recorta.
            //
            // Ventajas frente a construir un modelo por voxeles de la
            // textura: no hay que analizar la imagen en tiempo de dibujado,
            // el color es EXACTAMENTE el de la textura (no se recolorea
            // nada), y no quedan huecos porque la silueta es la del propio
            // dibujo.
            //
            // Solo para los items que se pidieron; los bloques siguen
            // saliendo como cubos, que es lo correcto para ellos.
            const bool item3D = (item.blockType == BLOCK_RAW_COPPER ||
                                 item.blockType == BLOCK_PEDAZO_COBRE ||
                                 item.blockType == BLOCK_PEDAZO_PEDERNAL ||
                                 item.blockType == BLOCK_PEDAZO_OBSIDIANA ||
                                 item.blockType == BLOCK_OBSIDIANA_AFILADA ||
                                 item.blockType == BLOCK_DIRT_POWDER ||
                                 item.blockType == BLOCK_PEDAZO_TIERRA ||
                                 item.blockType == BLOCK_PEDAZO_CALIZA ||
                                 item.blockType == BLOCK_RAW_ZINC ||
                                 item.blockType == BLOCK_COAL_ITEM ||
                                 esPencaDeMaguey(item.blockType));

            // ⭐ LAS PENCAS DE MAGUEY SON MAS GRUESAS QUE UN PEDAZO DE MINERAL.
            //
            // Una hoja de agave es CARNOSA -- es lo que la distingue de una
            // hoja cualquiera, y de donde sale el aguamiel. Como lamina fina
            // no se lee como lo que es.
            //
            // 4 px de grosor sobre los 16 de ancho y alto: un cuarto del lado.
            // `scale` es el SEMILADO (medio ancho), asi que el semigrosor es
            // scale * 0.25 para dar 4 px de los 16.
            //
            // Las PUNTAS van con el mismo cuerpo que la hoja de la que salen:
            // son la espina terminal de esa misma penca, no una lamina aparte.
            const bool esCarnosa = esPencaDeMaguey(item.blockType) ||
                                   item.blockType == BLOCK_AGAVE_AZUL_PENCA ||
                                   item.blockType == BLOCK_IXTLE_PUNTA ||
                                   item.blockType == BLOCK_MAGUEY_PUNTA ||
                                   item.blockType == BLOCK_AGAVE_AZUL_PUNTA;

            // ⭐ EL CACTUS ES LO MAS GRUESO DE TODO.
            //
            // Una penca de nopal es una hoja SUCULENTA: guarda agua, y por eso
            // es visiblemente mas gorda que la hoja fibrosa de un agave. Lo
            // mismo vale para la tuna (un fruto redondo) y para la biznaga
            // (un barril). Dibujarlas con el grosor de una hoja las aplanaria.
            //
            // 5 px sobre los 16 del lado = 5/16 = 0.3125, frente a los 4 px
            // (0.25) del agave y los ~3 (0.18) de una herramienta.
            const bool esCactus = esCactusSuelto(item.blockType);
            const float FACTOR_GROSOR = esCactus  ? (5.0f / 16.0f)
                                      : esCarnosa ? 0.25f
                                                  : 0.18f;

            // ⭐ ITEMS FINOS: el canto sale del CONTORNO, no del borde del cuadro.
            //
            // El camino item3D de abajo levanta el canto con cuatro tiras
            // pegadas al borde de la textura. Eso vale para un item que llena
            // su cuadro, pero el palo ocupa el 19.5% y es diagonal: de los 64
            // pixeles del borde solo 5 son opacos. Con aquello el palo saldria
            // como dos laminas planas con el hueco a la vista por el costado,
            // mas cinco astillas sueltas flotando en el aire.
            //
            // Aqui el canto se levanta pixel a pixel donde la figura toca el
            // vacio: 86 tiras que siguen el palo de verdad. Queda un solido
            // cerrado, con su forma y sin nada invisible.
            //
            // ------------------------------------------------------------
            // POR QUE ESTA LISTA CRECIO
            // ------------------------------------------------------------
            // Aqui solo estaba el palo, y eso dejaba fuera a dos grupos que
            // sufren EL MISMO problema, cada uno a su manera:
            //
            //   HERRAMIENTAS (hacha, pico, martillo). Caian al cubo del
            //   final, asi que un hacha tirada al suelo se veia como un dado
            //   con el hacha estampada en las seis caras. Son objetos
            //   diagonales que no llenan su cuadro: es exactamente el caso
            //   del palo.
            //
            //   MAGUEY (la penca y la punta). Estas SI entraban en item3D,
            //   pero su canto salia de las cuatro tiras del borde -- y el
            //   borde de "Penca de Maguey.png" esta VACIO por los lados: 0 de 16
            //   pixeles opacos en la columna izquierda y 0 de 16 en la
            //   derecha (arriba y abajo si tienen 14 de 16). Con el alpha
            //   test a 0.5, las tiras este y oeste se descartaban ENTERAS y
            //   la penca quedaba abierta por los dos costados. Ese es el
            //   "no cargan las caras este y oeste": no faltaba la textura,
            //   faltaba dibujo opaco donde se iba a muestrear.
            //
            // Con el contorno real el problema no se arregla, DESAPARECE: el
            // canto nace donde hay figura, asi que no puede caer en una
            // columna transparente.
            //
            // La textura del maguey vive en Blocks/ y la de las herramientas
            // en Items/, por eso la ruta se guarda desde `resourcepacks/`.
            const char* siluetaPNG = nullptr;
            switch (item.blockType) {
                case BLOCK_STICK:
                    siluetaPNG = "Textures/Items/palo.png"; break;

                // --- Herramientas: las seis, de piedra y de pedernal ---
                case BLOCK_HACHA_PIEDRA:
                    siluetaPNG = "Textures/Items/Hacha de piedra.png"; break;
                case BLOCK_PICO_PIEDRA:
                    siluetaPNG = "Textures/Items/pico de Piedra.png"; break;
                case BLOCK_MARTILLO_PIEDRA:
                    siluetaPNG = "Textures/Items/Martillo de Piedra.png"; break;
                case BLOCK_HACHA_PEDERNAL:
                    // El hacha de pedernal, no el pedernal suelto: con la
                    // silueta del pedernal el modelo 3D salia con su forma y
                    // la textura del hacha encima.
                    siluetaPNG = "Textures/Items/Hacha de Pedernal afilado.png"; break;
                case BLOCK_PICO_PEDERNAL:
                    siluetaPNG = "Textures/Items/pico de pedernal afilado.png"; break;
                case BLOCK_PALA_PIEDRA:
                    siluetaPNG = "Textures/Items/Pala de piedra.png"; break;
                case BLOCK_PALA_PEDERNAL:
                    siluetaPNG = "Textures/Items/Pala de Pedernal.png"; break;
                case BLOCK_LANZA_PIEDRA:
                    siluetaPNG = "Textures/Items/Lanza de piedra.png"; break;
                case BLOCK_LANZA_PEDERNAL:
                    siluetaPNG = "Textures/Items/Lanza de pedernal afilado.png"; break;
                case BLOCK_DAGA_OBSIDIANA:
                    siluetaPNG = "Textures/Items/Daga de Obsidiana.png"; break;
                case BLOCK_PINA_PINO:
                    siluetaPNG = "Textures/Items/Pina de Pino.png"; break;
                case BLOCK_HOJA_ARBOL:
                    siluetaPNG = "Textures/Items/Hoja de arbol.png"; break;
                case BLOCK_PEDAZO_BARRO:
                    siluetaPNG = "Textures/Items/Pedazo de barro.png"; break;
                case BLOCK_PEDAZO_ARCILLA:
                    siluetaPNG = "Textures/Items/Arcilla.png"; break;
                case BLOCK_HACHA_COBRE:
                    siluetaPNG = "Textures/Items/Hacha de Cobre.png"; break;
                case BLOCK_PICO_COBRE:
                    siluetaPNG = "Textures/Items/Pico de Cobre.png"; break;
                case BLOCK_PICO_HIERRO:
                    siluetaPNG = "Textures/Items/Pico de Hierro.png"; break;
                case BLOCK_HOE:
                    siluetaPNG = "Textures/Items/Hoz.png"; break;
                case BLOCK_SMITHSONITA:       siluetaPNG = "Textures/Items/Smithsonita.png"; break;
                case BLOCK_MINERAL_HIERRO:    siluetaPNG = "Textures/Items/Mineral de Hierro.png"; break;
                case BLOCK_MINERAL_ESCANDIO:  siluetaPNG = "Textures/Items/Mineral de Escandio.png"; break;
                case BLOCK_MINERAL_TITANIO:   siluetaPNG = "Textures/Items/Mineral de Titanio.png"; break;
                case BLOCK_MINERAL_VANADIO:   siluetaPNG = "Textures/Items/Mineral de Vanadio.png"; break;
                case BLOCK_MINERAL_CROMO:     siluetaPNG = "Textures/Items/Mineral de Cromo.png"; break;
                case BLOCK_MINERAL_MANGANESO: siluetaPNG = "Textures/Items/Mineral de Manganeso.png"; break;
                case BLOCK_MINERAL_COBALTO:   siluetaPNG = "Textures/Items/Mineral de Cobalto.png"; break;
                case BLOCK_MINERAL_NIQUEL:    siluetaPNG = "Textures/Items/Mineral de Niquel.png"; break;
                case BLOCK_MARTILLO_COBRE:
                    siluetaPNG = "Textures/Items/Martillo de Cobre.png"; break;
                case BLOCK_ACERO_HEMATITA_MAGNETITA:
                    siluetaPNG = "Textures/Items/Acero hematita magnetita.png"; break;
                case BLOCK_ACERO_LIMONITA_HEMATITA:
                    siluetaPNG = "Textures/Items/Acero limonita hematita.png"; break;
                case BLOCK_ACERO_LIMONITA_MAGNETITA:
                    siluetaPNG = "Textures/Items/Acero limonita magnetita.png"; break;
                case BLOCK_ACERO_MAGNETITA_PIRITA:
                    siluetaPNG = "Textures/Items/Acero magnetita pirita.png"; break;
                case BLOCK_ACERO_PIRITA_LIMONITA:
                    siluetaPNG = "Textures/Items/Acero pirita limonita.png"; break;
                case BLOCK_LINGOTE_COBRE:
                    siluetaPNG = "Textures/Items/Lingote de cobre.png"; break;
                case BLOCK_LINGOTE_ZINC:
                    siluetaPNG = "Textures/Items/Lingote de zinc.png"; break;
                case BLOCK_LINGOTE_LATON:
                    siluetaPNG = "Textures/Items/Lingote de laton.png"; break;
                case BLOCK_LINGOTE_HIERRO:
                    siluetaPNG = "Textures/Items/Lingote de hierro.png"; break;
                case BLOCK_LINGOTE_ACERO:
                    siluetaPNG = "Textures/Items/Lingote de acero.png"; break;
                case BLOCK_CAL:
                    siluetaPNG = "Textures/Items/Cal.png"; break;
                case BLOCK_CENIZA:
                    siluetaPNG = "Textures/Items/Ceniza.png"; break;
                case BLOCK_MORTERO:
                    siluetaPNG = "Textures/Items/Mortero.png"; break;
                case BLOCK_LADRILLO_BARRO:
                    siluetaPNG = "Textures/Items/Ladrillo cocido.png"; break;
                case BLOCK_MARTILLO_PEDERNAL:
                    siluetaPNG = "Textures/Items/Martillo de Pedernal afilado.png"; break;

                // --- Maguey: las piezas que se sueltan como item ---
                //
                // La hoja del pulquero y la penca del tequilana son las dos
                // que el jugador recoge al talar. Las puntas caen al cortar
                // el quiote. Todas son hojas o espinas: laminas con forma
                // propia, nunca cubos.
                case BLOCK_IXTLE_HOJA:
                    siluetaPNG = "Textures/Blocks/Penca de Maguey.png"; break;
                case BLOCK_IXTLE_PUNTA:
                case BLOCK_MAGUEY_PUNTA:
                    siluetaPNG = "Textures/Blocks/Penca de Maguey.png"; break;
                case BLOCK_PENCA_AGAVE_AZUL:
                case BLOCK_AGAVE_AZUL_PENCA:
                    siluetaPNG = "Textures/Blocks/Maguey de Tequilana azulado.png"; break;
                // La penca de cada especie, con la foto de su hoja.
                case BLOCK_AGAVE_ABISAII_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave abisaii penca.png"; break;
                case BLOCK_MAGUEY_ESPADIN_PENCA:
                    siluetaPNG = "Textures/Blocks/Maguey Espadin.png"; break;
                case BLOCK_AGAVE_ALBOMARGINATA_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave albomarginata penca.png"; break;
                case BLOCK_MAGUEY_SALMIANA_PENCA:
                    siluetaPNG = "Textures/Blocks/Maguey de salmiana.png"; break;
                case BLOCK_AGAVE_POTATORUM_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave potatorum.png"; break;
                case BLOCK_AGAVE_KARWINSKII_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave karwinskii.png"; break;
                case BLOCK_MAGUEY_MADRECUIXE_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave Madrecuixe.png"; break;
                case BLOCK_MAGUEY_CUISHE_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave Cuishe.png"; break;
                case BLOCK_MAGUEY_CIRIAL_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave Cirial.png"; break;
                case BLOCK_MAGUEY_SISAL_PENCA:
                    siluetaPNG = "Textures/Blocks/maguey sisal.png"; break;
                case BLOCK_AGAVE_FOURCROYDES_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave fourcroydes.png"; break;
                case BLOCK_AGAVE_AMERICANA_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave Americana.png"; break;
                case BLOCK_MAGUEY_TOBAZICHE_PENCA:
                    siluetaPNG = "Textures/Blocks/Agave Tobaziche.png"; break;
                // Las flores cortadas: su silueta, con grosor.
                case BLOCK_FLOR_CEMPASUCHIL:
                    siluetaPNG = "Textures/Items/Cempasuchil.png"; break;
                case BLOCK_FLOR_NOCHEBUENA:
                    siluetaPNG = "Textures/Items/Nochebuena.png"; break;
                case BLOCK_FLOR_COSMOS:
                    siluetaPNG = "Textures/Items/Cosmos.png"; break;
                case BLOCK_FLOR_DALIA:
                    siluetaPNG = "Textures/Items/Dalia.png"; break;
                case BLOCK_AGAVE_AZUL_PUNTA:
                    siluetaPNG = "Textures/Blocks/Maguey de Tequilana azulado.png"; break;

                // --- CACTUS: nopal y sus productos, y las tunas ---
                //
                // Entran por el mismo motivo que el maguey, y con el mismo
                // sintoma si no entraran: sus texturas tampoco llenan el
                // cuadro, asi que el canto de cuatro tiras del camino item3D
                // se descartaria en las columnas transparentes y la penca
                // saldria abierta por los costados.
                //
                // Con el contorno real el solido se cierra siempre, sea cual
                // sea la forma del dibujo: es lo que hace que "se rendericen
                // las caras de todo en 3D".
                // FRUTO es el item "Nopal de Castilla", lo unico que sueltan los
                // nopales ademas de las tunas. En el suelo se ve igual que su
                // icono: ni como tuna (lo que sugiere su nombre de ID) ni como
                // la penca recortada, que se pidio expresamente que no salga.
                case BLOCK_NOPAL_FRUTO:
                    siluetaPNG = "Textures/Blocks/Tallo de Nopal de Castilla.png"; break;
                case BLOCK_NOPAL_CLADODIO:
                    siluetaPNG = "Textures/Blocks/Tallo de Nopal de Castilla.png"; break;
                case BLOCK_NOPAL_MOJADO:
                    siluetaPNG = "Textures/Blocks/Penca de nopal de castilla mojado sin espinas.png"; break;
                case BLOCK_NOPAL_SECO:
                    siluetaPNG = "Textures/Blocks/Penca de nopal de castilla seco sin espinas.png"; break;
                case BLOCK_NOPAL_TIRAS:
                    siluetaPNG = "Textures/Items/Penca de Nopal de Castilla en tiras.png"; break;
                case BLOCK_NOPAL_SIN_BABA:
                    siluetaPNG = "Textures/Items/Penca de Nopal de Castilla en tiras mojado.png"; break;
                case BLOCK_NOPAL_BABA:
                    siluetaPNG = "Textures/Items/Baba de nopal.png"; break;
                case BLOCK_ESPINAS_NOPAL:
                    siluetaPNG = "Textures/Items/Espinas de Nopal de castilla.png"; break;

                // Las tunas: fruto redondo, cada variedad con su color.
                case BLOCK_TUNA:
                    siluetaPNG = "Textures/Items/Tuna verde.png"; break;
                case BLOCK_TUNA_AMARILLA:
                    siluetaPNG = "Textures/Items/Tuna amarilla.png"; break;
                case BLOCK_TUNA_ROJA:
                    siluetaPNG = "Textures/Items/Tuna roja.png"; break;

                default: break;
            }

            // ⭐⭐ LA FORMA DE VERDAD: LA SILUETA INFLADA (ModeloItem3D.h)
            //
            // Todo lo que tiene su dibujo en un PNG -- herramientas, palos,
            // pencas, tunas, pedacitos -- se dibuja abombado: lo estrecho
            // sale redondo (el mango es una vara) y lo ancho, con cuerpo. Los
            // bloques macizos siguen siendo cubos con sus seis caras.
            {
                std::string ruta = siluetaPNG ? gamePath("resourcepacks/") + siluetaPNG
                                              : g_itemTextures.rutaDe((int)item.blockType);
                // ⭐ TODO ITEM CON IMAGEN PROPIA TIENE SU MODELO 3D.
                // PEDIDO: "haz que todos los items que falten de tener modelo
                // 3D propio tengan". Antes solo lo tenian los de la lista de
                // arriba (item3D) y los de `siluetaPNG`; los demas --lingotes,
                // aceros, cal, ceniza, polvos, tazones...-- caian a la rama de
                // los bloques y salian como un cubo. Ahora basta con que el
                // item tenga su PNG en Items/ y no sea un bloque que se coloca.
                if (!ruta.empty() && (siluetaPNG || item3D || !isBlockSolid(item.blockType) ||
                                      !isPlaceableItem(item.blockType) || Quimica::enRango(item.blockType))) {
                    using ModeloItem3D::Forma;
                    const BlockType t = item.blockType;
                    const Forma forma =
                        (esHerramientaGastable(t) || t == BLOCK_STICK) ? Forma::HERRAMIENTA
                        : (esPencaDeNopal(t) || esPencaDeMaguey(t) || t == BLOCK_ESPINAS_NOPAL ||
                           t == BLOCK_PENCA_AGAVE_AZUL || t == BLOCK_AGAVE_AZUL_PENCA)
                              ? Forma::PLACA
                              : Forma::REDONDO;
                    const ModeloItem3D::Malla& mi = modeloInflado(ruta, forma);
                    if (mi.valido) {
                        // 2026-12-13: con su textura RELLENA y sin prueba de alfa (ver
                        // texturaModelo3D): la silueta la pone la geometria, sin agujeros.
                        const GLuint texRellena = texturaModelo3D(ruta);
                        const GLuint tex = texRellena ? texRellena : (GLuint)g_itemTextures.resolve((int)t);
                        if (g_textureManager) g_textureManager->bindForUI(tex);
                        if (texRellena) glDisable(GL_ALPHA_TEST);
                        else { glEnable(GL_ALPHA_TEST); glAlphaFunc(GL_GREATER, 0.1f); }
                        float sx = scale, sy = scale;
                        if (mi.ancho > mi.alto) sy = scale * (float)mi.alto / (float)mi.ancho;
                        else if (mi.alto > mi.ancho) sx = scale * (float)mi.ancho / (float)mi.alto;
                        // ⭐ EL MANGO MAS LARGO. PEDIDO: "mas largos los mangos
                        // de las herramientas". En la mano, el tramo del mango
                        // (del agarre hasta donde empieza la cabeza, el 40% del
                        // final) se estira a lo largo del eje; la cabeza queda
                        // igual. El palo no es herramienta: sigue como es.
                        float alUx = 1.0f, alUy = 0.0f, alCabeza = 0.0f;
                        const float AL_MANGO = 1.55f;
                        const bool alargar = enMano && forma == Forma::HERRAMIENTA && esHerramientaGastable(t);
                        auto alargado = [&](float px, float py, float& qx, float& qy) {
                            qx = px; qy = py;
                            if (!alargar) return;
                            const float s = px * alUx + py * alUy;
                            if (s >= alCabeza) return;
                            const float d = (alCabeza - (alCabeza - s) * AL_MANGO) - s;
                            qx += alUx * d; qy += alUy * d;
                        };
                        if (enMano && forma == Forma::HERRAMIENTA) {
                            // El mango en el puno: el eje de la figura (de la
                            // punta fina a la cabeza) va hacia el pulgar, y el
                            // final del mango asoma un poco por debajo del puno.
                            const float ex = mi.ejeX * sx, ey = mi.ejeY * sy;
                            const float l = std::sqrt(ex * ex + ey * ey);
                            const float ux = l > 0 ? ex / l : 1.0f, uy = l > 0 ? ey / l : 0.0f;
                            alUx = ux; alUy = uy;
                            if (alargar) {
                                float sMax = -1e9f;
                                for (const ModeloItem3D::Vert& v : mi.v) sMax = std::fmax(sMax, v.x * sx * ux + v.y * sy * uy);
                                const float sAgarre = mi.agarreX * sx * ux + mi.agarreY * sy * uy;
                                alCabeza = sMax - 0.40f * (sMax - sAgarre);
                            }
                            float gx, gy;
                            alargado(mi.agarreX * sx, mi.agarreY * sy, gx, gy);
                            const float a = gx * ux + gy * uy;         // el agarre sobre el eje
                            const float b = -gx * uy + gy * ux;        // y de lado
                            // La cabeza (el filo del hacha, la boca del
                            // martillo) va por delante del golpe: hacia los
                            // nudillos (-Y de la mano), no hacia el codo. Si
                            // la textura la tiene del otro lado, se voltea.
                            const float espejo = mi.ladoCabeza > 0.0f ? -1.0f : 1.0f;
                            // (En OpenGL lo que se llama primero se aplica lo
                            // ultimo: girar, voltear y luego llevar al puno.)
                            glTranslatef(-(a + scale * 0.30f), -b * espejo, 0.0f);
                            glScalef(1.0f, espejo, 1.0f);
                            glRotatef(-std::atan2(ey, ex) * 57.29578f, 0, 0, 1);
                        } else if (enMano) {
                            // Lo demas, en la palma: un poco por delante y mas
                            // pequeno.
                            glTranslatef(0.0f, 0.0f, scale * 0.35f);
                            glScalef(0.6f, 0.6f, 0.6f);
                        }
                        // Luz desde arriba y de frente, en el espacio del item.
                        const float lx = 0.30f, ly = 0.55f, lz = 0.78f;
                        glBegin(GL_TRIANGLES);
                        for (uint32_t k : mi.i) {
                            const ModeloItem3D::Vert& v = mi.v[k];
                            float d = v.nx * lx + v.ny * ly + std::fabs(v.nz) * lz;
                            if (d < 0.0f) d = 0.0f;
                            const float f = luzIt * (0.50f + 0.50f * d);
                            glColor3f(f, f, f);
                            glTexCoord2f(v.u, v.v);
                            float qx, qy;
                            alargado(v.x * sx, v.y * sy, qx, qy);
                            glVertex3f(qx, qy, v.z * scale);
                        }
                        glEnd();
                        glDisable(GL_ALPHA_TEST);
                        return;
                    }
                }
            }

            if (siluetaPNG) {
                // ⭐ EL GROSOR NO ES IGUAL PARA TODOS.
                //
                // El palo y las herramientas son laminas finas; una penca de
                // agave es CARNOSA, y como lamina fina no se lee como lo que
                // es. Se reutiliza FACTOR_GROSOR (0.25 para las pencas, 0.18
                // para el resto) en vez del 0.09 fijo que habia, para que la
                // hoja tenga el mismo cuerpo que ya tenia por el otro camino.
                //
                // El modelo se cachea por ruta Y el grosor forma parte de la
                // geometria, asi que dos items con la misma textura y distinto
                // grosor compartirian modelo. Hoy no ocurre (cada ruta la usa
                // un grupo con el mismo grosor), pero conviene saberlo.
                //
                // ⚠️ AQUI HABIA UN FACTOR 2 DE MAS, Y HACIA LOS ITEMS LA MITAD
                // DE GRUESOS DE LO QUE DECIA SU NUMERO.
                //
                // La cuenta completa, que es lo que hay que tener delante:
                //
                //     lado del item   = 2 * scale          (de -scale a +scale)
                //     semiGrosor real = semiGrosor * scale (lo que se pasa aqui)
                //     grosor total    = 2 * semiGrosor * scale
                //
                // O sea que grosor/lado == semiGrosor: el valor que se pasa YA
                // ES la fraccion del lado, y multiplicarlo por 0.5 la partia en
                // dos. Con el 0.5 la penca de agave salia a 2 px en vez de los
                // 4 que documenta su constante, y el cactus habria salido a
                // 2.5 en vez de 5.
                //
                // Lo caza el test "Cactus: 5 px de grosor sobre los 16 del lado".
                const float semiGrosor = FACTOR_GROSOR;

                const std::string ruta =
                    gamePath("resourcepacks/") + siluetaPNG;
                const SiluetaItem::Modelo& mod =
                    SiluetaItem::obtener(ruta, semiGrosor);

                if (mod.valido) {
                    const GLuint tex =
                        (GLuint)g_itemTextures.resolve((int)item.blockType);
                    if (g_textureManager) g_textureManager->bindForUI(tex);

                    // ====================================================
                    // ⭐⭐ EL UMBRAL DE RECORTE: 0.1, NO 0.5
                    // ====================================================
                    // PEDIDO: "que no tenga agujeros en la textura y sea
                    // completa".
                    //
                    // Con 0.5 se descarta TODO pixel por debajo de alfa 128, y
                    // eso no son solo los del fondo. Medido en la textura de la
                    // penca:
                    //
                    //     6.601 px semitransparentes en el BORDE  (antialias)
                    //       195 px semitransparentes en el INTERIOR
                    //
                    // Los 195 del interior se convertian en AGUJEROS que
                    // atraviesan la pieza, y los 6.601 del borde se comian el
                    // contorno suave: la silueta salia dentada.
                    //
                    // Con 0.1 solo se descarta lo verdaderamente transparente
                    // (el fondo, que esta a alfa 0). Es ademas el umbral que YA
                    // usa el render del mundo para la vegetacion, asi que el
                    // item tirado y la planta de la que salio se recortan con
                    // el mismo criterio.
                    glEnable(GL_ALPHA_TEST);
                    glAlphaFunc(GL_GREATER, 0.1f);

                    const float g = semiGrosor * scale;

                    // ====================================================
                    // ⭐⭐ LA TEXTURA NO SE DEFORMA: MANDA SU PROPORCION
                    // ====================================================
                    // PEDIDO: "que no tenga agujeros en la textura y sea
                    // completa y 3D sin deformar mucho".
                    //
                    // Las dos caras planas iban SIEMPRE de -scale a +scale en
                    // los dos ejes, con la textura entera estirada encima. Para
                    // un PNG cuadrado da igual; para uno de 1024x1536 --que es
                    // lo que mide la penca-- el dibujo se achata un 33%: la
                    // penca salia mas ancha y mas baja de lo que es.
                    //
                    // Aqui el cuadro se ajusta a la PROPORCION REAL de la
                    // imagen. El lado mayor conserva `scale` y el menor se
                    // encoge a su proporcion, asi que el pixel sigue siendo
                    // cuadrado y la silueta es la del dibujo.
                    //
                    // `mod.ancho`/`mod.alto` los rellena SiluetaItem al leer el
                    // PNG, asi que no hay que abrir el archivo otra vez ni
                    // mantener una tabla de tamanos aparte.
                    float sx = scale, sy = scale;
                    if (mod.ancho > 0 && mod.alto > 0) {
                        if (mod.ancho >= mod.alto)
                            sy = scale * (float)mod.alto / (float)mod.ancho;
                        else
                            sx = scale * (float)mod.ancho / (float)mod.alto;
                    }

                    // La cara plana, a la luz del sitio donde esta el item.
                    glColor3f(luzIt, luzIt, luzIt);

                    ajusteMano(true);
                    glBegin(GL_QUADS);
                    // Cara de delante
                    glTexCoord2f(0, 0); glVertex3f(-sx, -sy,  g);
                    glTexCoord2f(1, 0); glVertex3f( sx, -sy,  g);
                    glTexCoord2f(1, 1); glVertex3f( sx,  sy,  g);
                    glTexCoord2f(0, 1); glVertex3f(-sx,  sy,  g);
                    // Cara de detras (al reves, para que mire al otro lado)
                    glTexCoord2f(0, 1); glVertex3f(-sx,  sy, -g);
                    glTexCoord2f(1, 1); glVertex3f( sx,  sy, -g);
                    glTexCoord2f(1, 0); glVertex3f( sx, -sy, -g);
                    glTexCoord2f(0, 0); glVertex3f(-sx, -sy, -g);
                    glEnd();

                    // El CANTO: el contorno real, ya calculado y cacheado.
                    // Se oscurece un poco para que el volumen se lea. El 0.78
                    // es el sombreado del canto; la luz del entorno se
                    // multiplica encima, no lo sustituye.
                    glColor3f(0.78f * luzIt, 0.78f * luzIt, 0.78f * luzIt);
                    glBegin(GL_QUADS);
                    for (const SiluetaItem::Vertice& v : mod.canto) {
                        // La V se invierte porque la silueta se leyo sin
                        // voltear y la textura si esta volteada en GL.
                        glTexCoord2f(v.u, 1.0f - v.v);
                        // ⚠️ EL CANTO USA LOS MISMOS SEMILADOS QUE LAS CARAS.
                        //
                        // Si aqui se dejara `scale` en los dos ejes, el
                        // contorno quedaria MAS GRANDE que la cara plana en el
                        // eje corto: se veria un reborde desalineado alrededor
                        // del dibujo, que es peor que la deformacion que se
                        // acaba de quitar. La Z si va con `scale` porque el
                        // grosor no depende de la proporcion de la imagen.
                        glVertex3f(v.x * sx, v.y * sy, v.z * scale);
                    }
                    glEnd();

                    glDisable(GL_ALPHA_TEST);
                    return;   // no dibujar el cubo
                }
                // Si el PNG no se pudo leer, cae al camino normal de abajo.
            }

            if (item3D) {
                ajusteMano(true);
                const GLuint tex =
                    (GLuint)g_itemTextures.resolve((int)item.blockType);
                if (g_textureManager) g_textureManager->bindForUI(tex);

                // ALPHA TEST: es lo que recorta el fondo transparente del
                // PNG y deja SOLO la silueta del objeto. Sin esto se veria
                // un rectangulo con el dibujo dentro, que es justo lo que se
                // queria quitar.
                // 0.1 y no 0.5, por lo mismo que el camino de arriba: con
                // medio alfa se descartan tambien los pixeles del borde
                // suavizado y los semitransparentes del interior, que salen
                // como agujeros. Ver la nota larga de `siluetaPNG`.
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GREATER, 0.1f);

                // Grosor de la pieza: fino, como una lamina con cuerpo. Las
                // pencas de maguey van mas gruesas (ver FACTOR_GROSOR): son
                // hojas carnosas, no laminas.
                const float gr = scale * FACTOR_GROSOR;

                glColor3f(luzIt, luzIt, luzIt);
                glBegin(GL_QUADS);
                // Cara de delante
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale,  gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale,  gr);
                glTexCoord2f(1, 0); glVertex3f( scale,  scale,  gr);
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale,  gr);
                // Cara de detras (orden invertido para que mire al otro lado)
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale, -gr);
                glTexCoord2f(1, 0); glVertex3f( scale,  scale, -gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale, -gr);
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale, -gr);
                glEnd();

                // El CANTO: cuatro tiras que unen las dos caras y le dan el
                // volumen. Cada tira toma su color del borde de la textura
                // que le toca, asi que no hay color inventado.
                glColor3f(0.75f * luzIt, 0.75f * luzIt, 0.75f * luzIt);
                glBegin(GL_QUADS);
                // arriba
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale, -gr);
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale,  gr);
                glTexCoord2f(1, 0); glVertex3f( scale,  scale,  gr);
                glTexCoord2f(1, 0); glVertex3f( scale,  scale, -gr);
                // abajo
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale,  gr);
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale, -gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale, -gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale,  gr);
                // izquierda
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale, -gr);
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale, -gr);
                glTexCoord2f(0, 1); glVertex3f(-scale, -scale,  gr);
                glTexCoord2f(0, 0); glVertex3f(-scale,  scale,  gr);
                // derecha
                glTexCoord2f(1, 0); glVertex3f( scale,  scale,  gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale,  gr);
                glTexCoord2f(1, 1); glVertex3f( scale, -scale, -gr);
                glTexCoord2f(1, 0); glVertex3f( scale,  scale, -gr);
                glEnd();

                glDisable(GL_ALPHA_TEST);
                return;   // no dibujar el cubo
            }

            ajusteMano(false);
            // Dibujar cubo pequeño con texturas del bloque
            // Face 0 = Top (+Y)
            GLuint texTop = g_textureManager->getBlockTexture(item.blockType, 0);
            if (g_textureManager) g_textureManager->bindForUI(texTop);
            glBegin(GL_QUADS);
            // El sombreado por cara se CONSERVA y la luz del entorno se
            // multiplica encima: el cubo sigue teniendo volumen, pero ahora
            // ademas se apaga en la oscuridad.
            glColor3f(luzIt, luzIt, luzIt);  // Más brillante
            glTexCoord2f(0, 0); glVertex3f(-scale,  scale, -scale);
            glTexCoord2f(0, 1); glVertex3f(-scale,  scale,  scale);
            glTexCoord2f(1, 1); glVertex3f( scale,  scale,  scale);
            glTexCoord2f(1, 0); glVertex3f( scale,  scale, -scale);
            glEnd();

            // Face 1 = Bottom (-Y)
            GLuint texBottom = g_textureManager->getBlockTexture(item.blockType, 1);
            if (g_textureManager) g_textureManager->bindForUI(texBottom);
            glBegin(GL_QUADS);
            glColor3f(0.5f * luzIt, 0.5f * luzIt, 0.5f * luzIt);  // Más oscuro
            glTexCoord2f(0, 0); glVertex3f(-scale, -scale, -scale);
            glTexCoord2f(1, 0); glVertex3f( scale, -scale, -scale);
            glTexCoord2f(1, 1); glVertex3f( scale, -scale,  scale);
            glTexCoord2f(0, 1); glVertex3f(-scale, -scale,  scale);
            glEnd();

            // Face 2 = North (+Z)
            GLuint texNorth = g_textureManager->getBlockTexture(item.blockType, 2);
            if (g_textureManager) g_textureManager->bindForUI(texNorth);
            glBegin(GL_QUADS);
            glColor3f(0.8f * luzIt, 0.8f * luzIt, 0.8f * luzIt);  // N/S faces
            glTexCoord2f(0, 0); glVertex3f(-scale, -scale,  scale);
            glTexCoord2f(1, 0); glVertex3f( scale, -scale,  scale);
            glTexCoord2f(1, 1); glVertex3f( scale,  scale,  scale);
            glTexCoord2f(0, 1); glVertex3f(-scale,  scale,  scale);
            glEnd();

            // Face 3 = South (-Z)
            GLuint texSouth = g_textureManager->getBlockTexture(item.blockType, 3);
            if (g_textureManager) g_textureManager->bindForUI(texSouth);
            glBegin(GL_QUADS);
            glColor3f(0.8f * luzIt, 0.8f * luzIt, 0.8f * luzIt);  // N/S faces
            glTexCoord2f(0, 0); glVertex3f( scale, -scale, -scale);
            glTexCoord2f(1, 0); glVertex3f(-scale, -scale, -scale);
            glTexCoord2f(1, 1); glVertex3f(-scale,  scale, -scale);
            glTexCoord2f(0, 1); glVertex3f( scale,  scale, -scale);
            glEnd();

            // Face 4 = East (+X)
            GLuint texEast = g_textureManager->getBlockTexture(item.blockType, 4);
            if (g_textureManager) g_textureManager->bindForUI(texEast);
            glBegin(GL_QUADS);
            glColor3f(0.6f * luzIt, 0.6f * luzIt, 0.6f * luzIt);  // E/W faces = más oscuro
            glTexCoord2f(0, 0); glVertex3f( scale, -scale,  scale);
            glTexCoord2f(1, 0); glVertex3f( scale, -scale, -scale);
            glTexCoord2f(1, 1); glVertex3f( scale,  scale, -scale);
            glTexCoord2f(0, 1); glVertex3f( scale,  scale,  scale);
            glEnd();

            // Face 5 = West (-X)
            GLuint texWest = g_textureManager->getBlockTexture(item.blockType, 5);
            if (g_textureManager) g_textureManager->bindForUI(texWest);
            glBegin(GL_QUADS);
            glColor3f(0.6f * luzIt, 0.6f * luzIt, 0.6f * luzIt);  // E/W faces = más oscuro
            glTexCoord2f(0, 0); glVertex3f(-scale, -scale, -scale);
            glTexCoord2f(1, 0); glVertex3f(-scale, -scale,  scale);
            glTexCoord2f(1, 1); glVertex3f(-scale,  scale,  scale);
            glTexCoord2f(0, 1); glVertex3f(-scale,  scale, -scale);
            glEnd();

}

// El aviso sobre la hotbar: la tecla F y lo que hace.
void renderAvisoRecoger(GameState* state, int width, int height) {
    Vec3i p;
    if (cadaverMirado(state) < 0 && cadaverColibriMirado(state) < 0 && itemTiradoMirado(state) < 0 && !pedazoMirado(state, p)) return;

    // Las medidas de la hotbar (ver renderHotbar): la tecla va centrada sobre
    // el quinto slot, que es el del medio.
    constexpr float SLOT = 50.0f, ESPACIO = 4.0f;
    const float inicioHotbar = (width - (9 * SLOT + 8 * ESPACIO)) / 2.0f;
    const float centroX = inicioHotbar + 4 * (SLOT + ESPACIO) + SLOT / 2.0f;

    constexpr float TECLA = 44.0f;
    constexpr float LETRA = 24.0f;            // la F mide 0.6 de ancho por 1 de alto
    const float x = centroX - TECLA / 2.0f;
    const float y = height - 80.0f - 14.0f - TECLA;

    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    auto cuadro = [](float x0, float y0, float x1, float y1) {
        glBegin(GL_QUADS);
        glVertex2f(x0, y0); glVertex2f(x1, y0);
        glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
    };

    // Sombra, para que se lea sobre un fondo oscuro.
    glColor4f(0.0f, 0.0f, 0.0f, 0.35f);
    cuadro(x + 3.0f, y + 3.0f, x + TECLA + 3.0f, y + TECLA + 3.0f);
    // La tecla: negra, con un borde gris claro de 2 px.
    glColor4f(0.85f, 0.85f, 0.85f, 1.0f);
    cuadro(x, y, x + TECLA, y + TECLA);
    glColor4f(0.0f, 0.0f, 0.0f, 1.0f);
    cuadro(x + 2.0f, y + 2.0f, x + TECLA - 2.0f, y + TECLA - 2.0f);

    // La F blanca, centrada.
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    renderChar('F', centroX - LETRA * 0.3f, y + (TECLA - LETRA) / 2.0f, LETRA);

    // Lo que hace, a su derecha, sin mover la tecla del centro.
    constexpr float TEXTO = 16.0f;
    glColor4f(1.0f, 1.0f, 1.0f, 0.95f);
    renderText("RECOGER", x + TECLA + 10.0f, y + (TECLA - TEXTO) / 2.0f, TEXTO);
}

void breakBlock(GameState* state) {
    // Iniciar el proceso de minado al presionar click izquierdo
    state->mouseLeftPressed = true;
}

// ⭐ SISTEMA DE TIRAR ITEMS: Implementación
void dropSelectedItem(GameState* state) {
    // Verificar que hay un item seleccionado
    if (!state->inventory.hasSelectedBlock()) {
        return;
    }
    g_estad.contar(Estadisticas::ITEMS_TIRADOS);

    // Obtener el item seleccionado
    BlockType itemType = state->inventory.getSelectedBlock();

    // ⭐ LA VIDA SE LEE ANTES DE CONSUMIR EL SLOT.
    //
    // consumeSelected() puede vaciarlo del todo (vaciar() pone vidaMedios a
    // 0), asi que si se leyera despues siempre saldria 0 = "sin estrenar" y
    // el hacha caeria al suelo reparada. Este es el orden que hace que tirar
    // y recoger deje de ser una forma gratuita de reparar herramientas.
    int vidaSoltada = 0;
    if (esHerramientaGastable(itemType)) {
        const InventorySlot& s =
            state->inventory.at(state->inventory.selectedSlot);
        // Sin estrenar (0) se deja en 0: el que la recoja la entendera como
        // llena, que es justo lo que era.
        vidaSoltada = s.vidaMedios;
    }

    // Calcular posición de spawn (frente al jugador)
    Vec3 playerEye = ojoDelJugador(state->player);
    Vec3 forward = state->player.getForward();
    Vec3 spawnPos = playerEye + (forward * 1.5f); // 1.5 bloques adelante

    // ⭐ UN BLOQUE SOLTADO CON Q SE QUEDA DONDE CAE.
    // PEDIDO: "con los bloques sea el mismo codigo [que dejar suelto un item]
    // pero que sea cuando lo sueltas con Q, aun se mantenga el boton de click
    // derecho". El clic derecho sigue COLOCANDO el bloque; la Q lo deja como
    // objeto: un cubo pequeno que sale hacia donde se mira, cae, se posa y se
    // amontona, no se recoge solo al pasar (se recoge con F) y se guarda con
    // el mundo. Lo que no es un bloque se sigue soltando como siempre.
    if (seDejaComoCubo(itemType)) {
        Vec3 sale = playerEye + (forward * 0.7f);
        sale.y -= 0.25f;
        state->dejarItem(sale, itemType, Vec3(forward.x * 4.2f, forward.y * 4.2f + 1.6f, forward.z * 4.2f));
        state->inventory.consumeSelected();
        return;
    }

    // Spawnear el item en el mundo
    state->spawnItem(spawnPos, itemType, vidaSoltada);

    // Remover 1 item del inventario
    state->inventory.consumeSelected();

    std::cout << "Item tirado: " << itemType << std::endl;
}
void prewarmItemTextures() {
    if (g_textureManager == nullptr) return;

    if (!g_itemTextures.isInitialized()) {
        g_itemTextures.init(g_textureManager, uiLoadTextureCB, uiCreateTextureCB);
        // Los 5000 de la quimica: su icono se carga la primera vez que se ve.
        g_itemTextures.perezosa = [](int id, std::string& ruta) {
            if (!Quimica::es((BlockType)id)) return false;
            ruta = gamePath("resourcepacks/") + Quimica::rutaDeIcono((BlockType)id);
            return true;
        };
    }

    const std::string itemsDir = gamePath("resourcepacks/Textures/Items/");

    // ---- Items con textura propia en Items/ ----
    struct ItemTex { BlockType id; const char* file; };
    static const ItemTex ITEM_TEXTURES[] = {
        { BLOCK_DIRT_POWDER, "Polvo de Tierra.png" },
        { BLOCK_STICK,       "Palo.png"            },
        { BLOCK_COAL_ITEM,   "carbon.png"          },
        { BLOCK_RAW_COPPER,  "cobre crudo.png"     },
        // La TUNA se ve como item PLANO 2D (entra por isCrossSprite, que ya
        // dibuja el icono como un quad y no como un cubo isometrico). Se
        // registra aqui para que use la textura de fruto maduro, en vez de
        // heredar la del bloque, que es la verde tierna.
        { BLOCK_TUNA,          "Tuna verde.png"    },
        { BLOCK_TUNA_AMARILLA, "Tuna amarilla.png" },
        { BLOCK_TUNA_ROJA,     "Tuna roja.png"     },
        // ⭐ LA PENCA RECOGIDA USA EL DIBUJO DE ITEM, NO EL DE LA PLANTA.
        //
        // Es el item que sueltan TODAS las partes del nopal al romperse (ver
        // getDroppedItem: el tallo, las bases, los cladodios apilados y la
        // mata compuesta devuelven este mismo ID).
        //
        // Sin esta fila el icono caia a `getBlockTexture`, que para un
        // cladodio devuelve `Blocks/Penca de Nopal de Castilla.png`: la penca
        // TAL COMO CRECE EN LA PLANTA. En el inventario se veia la textura de
        // la planta en vez del item recortado.
        //
        // Son dos dibujos distintos a proposito y conviene no mezclarlos:
        //   Blocks/...  la penca viva, pensada para la geometria de la mata
        //   Items/...suelto.png   la penca cortada, con fondo transparente
        { BLOCK_NOPAL_CLADODIO, "../Blocks/Tallo de Nopal de Castilla.png" },
        { BLOCK_NOPAL_TIRAS,   "Penca de Nopal de Castilla en tiras.png" },
        { BLOCK_NOPAL_SIN_BABA,"Penca de Nopal de Castilla en tiras mojado.png" },
        { BLOCK_NOPAL_BABA,    "Baba de Nopal.png"                       },
        { BLOCK_NOPAL_MOJADO,  "../Blocks/Penca de nopal de castilla mojado sin espinas.png" },
        // Los PEDAZOS DE PIEDRA se dibujan en el mundo con la textura de
        // roca (que llena el cuadro, y por eso el canto 3D se ve macizo),
        // pero en el INVENTARIO conservan su dibujo propio: el montoncito
        // sobre fondo transparente, que es lo que identifica al item de un
        // vistazo.
        { BLOCK_PEDAZO_PIEDRA, "Pedazo de piedra.png"                    },
        { BLOCK_PEDAZO_PEDERNAL,"pedernal.png"                           },
        { BLOCK_PEDAZO_OBSIDIANA, "Obsidiana.png"                        },
        { BLOCK_OBSIDIANA_AFILADA, "Obsidiana afilada.png"               },
        { BLOCK_PEDAZO_TIERRA, "Polvo de Tierra.png"                     },
        { BLOCK_PEDAZO_CALIZA, "pedazo de piedra caliza.png"             },
        { BLOCK_PEDAZO_COBRE,  "Pepita de cobre.png"                     },
        // Lo que el jugador anadio: herramientas de cobre y aceros de dos minerales.
        { BLOCK_HACHA_COBRE,    "Hacha de Cobre.png"                     },
        { BLOCK_PICO_COBRE,     "Pico de Cobre.png"                      },
        { BLOCK_PICO_HIERRO,    "Pico de Hierro.png"                     },
        { BLOCK_HOE,            "Hoz.png"                                },
        // Los minerales nuevos (y el zinc crudo, con la imagen de su mineral).
        { BLOCK_RAW_ZINC,          "Mineral de Zink.png"                 },
        { BLOCK_SMITHSONITA,       "Smithsonita.png"                     },
        { BLOCK_MINERAL_HIERRO,    "Mineral de Hierro.png"               },
        { BLOCK_MINERAL_ESCANDIO,  "Mineral de Escandio.png"             },
        { BLOCK_MINERAL_TITANIO,   "Mineral de Titanio.png"              },
        { BLOCK_MINERAL_VANADIO,   "Mineral de Vanadio.png"              },
        { BLOCK_MINERAL_CROMO,     "Mineral de Cromo.png"                },
        { BLOCK_MINERAL_MANGANESO, "Mineral de Manganeso.png"            },
        { BLOCK_MINERAL_COBALTO,   "Mineral de Cobalto.png"              },
        { BLOCK_MINERAL_NIQUEL,    "Mineral de Niquel.png"               },
        { BLOCK_MARTILLO_COBRE, "Martillo de Cobre.png"                  },
        { BLOCK_ACERO_HEMATITA_MAGNETITA, "Acero hematita magnetita.png" },
        { BLOCK_ACERO_LIMONITA_HEMATITA,  "Acero limonita hematita.png"  },
        { BLOCK_ACERO_LIMONITA_MAGNETITA, "Acero limonita magnetita.png" },
        { BLOCK_ACERO_MAGNETITA_PIRITA,   "Acero magnetita pirita.png"   },
        { BLOCK_ACERO_PIRITA_LIMONITA,    "Acero pirita limonita.png"    },
        // ⭐ LOS CANTOS DE MINERAL DE HIERRO.
        //
        // Sus bloques existian desde hace tiempo (BLOCK_PEDAZO_HEMATITE y
        // BLOCK_PEDAZO_LIMONITA, IDs 161 y 162) pero NO estaban en esta tabla:
        // caian al `default` y se dibujaban con textura de piedra, asi que en
        // el inventario los tres cantos de hierro se veian identicos a un
        // pedazo de roca corriente.
        //
        // Sus imagenes ya estaban en el resourcepack, sin usar. Aqui solo se
        // conectan: no se anade ningun bloque ni ninguna textura nueva.
        //
        // ⚠️ La GOETHITA (BLOCK_PEDAZO_GOETHITA, 160) se queda fuera a
        // proposito: no tiene dibujo propio en disco. Inventarle uno prestado
        // la haria pasar por otro mineral, que es peor que el generico.
        { BLOCK_PEDAZO_HEMATITE, "../Blocks/Hematita.png"                 },
        { BLOCK_PEDAZO_LIMONITA, "../Blocks/Limonita.png"                 },
        // Lo que dan los cristales de pirita y de magnetita.
        { BLOCK_PIRITA,          "../Blocks/Mineral de Pirita 3D.png"     },
        { BLOCK_PEDAZO_ARCILLA,  "Arcilla.png"                            },
        { BLOCK_PEDAZO_MAGNETITA, "../Blocks/Magnetita.png"               },
        { BLOCK_HILO_IXTLE,    "Hilo de Ixtle.png"                       },
        { BLOCK_FLOR_CEMPASUCHIL, "Cempasuchil.png"                      },
        { BLOCK_FLOR_NOCHEBUENA,  "Nochebuena.png"                       },
        { BLOCK_FLOR_COSMOS,      "Cosmos.png"                           },
        { BLOCK_FLOR_DALIA,       "Dalia.png"                            },
        { BLOCK_HACHA_PIEDRA,  "hacha de piedra.png"                     },
        { BLOCK_MARTILLO_PIEDRA, "Martillo de Piedra.png"                },
        { BLOCK_PICO_PIEDRA,     "Pico de piedra.png"                    },
        { BLOCK_PEDERNAL_AFILADO, "pedernal afilado.png"                 },
        // ⭐ EL HACHA DE PEDERNAL USA EL DIBUJO DEL HACHA.
        //
        // Apuntaba a "Pedernal afilado.png", que es la LASCA de pedernal
        // suelta, no la herramienta: el hacha y la piedra en bruto se veian
        // igual en el inventario. Su dibujo propio
        // ("Hacha de Pedernal afilado.png") ya estaba en disco, sin usar.
        { BLOCK_HACHA_PEDERNAL, "Hacha de Pedernal afilado.png" },
        { BLOCK_PICO_PEDERNAL, "pico de pedernal afilado.png"                    },
        { BLOCK_PALA_PIEDRA,    "Pala de piedra.png"                             },
        { BLOCK_PALA_PEDERNAL,  "Pala de Pedernal.png"                           },
        { BLOCK_LANZA_PIEDRA,   "Lanza de piedra.png"                            },
        { BLOCK_LANZA_PEDERNAL, "Lanza de pedernal afilado.png"                  },
        { BLOCK_DAGA_OBSIDIANA, "Daga de Obsidiana.png"                          },
        { BLOCK_PINA_PINO,      "Pina de Pino.png"                               },
        { BLOCK_HOJA_ARBOL,     "Hoja de arbol.png"                              },
        // Lo que sale del horno.
        { BLOCK_LINGOTE_COBRE,  "Lingote de cobre.png"                           },
        { BLOCK_LINGOTE_ZINC,   "Lingote de zinc.png"                            },
        { BLOCK_LINGOTE_LATON,  "Lingote de laton.png"                           },
        { BLOCK_LINGOTE_HIERRO, "Lingote de hierro.png"                          },
        { BLOCK_LINGOTE_ACERO,  "Lingote de acero.png"                           },
        { BLOCK_CAL,            "Cal.png"                                        },
        { BLOCK_CENIZA,         "Ceniza.png"                                     },
        { BLOCK_MORTERO,        "Mortero.png"                                    },
        { BLOCK_LADRILLO_BARRO, "Ladrillo cocido.png"                            },
        { BLOCK_MARTILLO_PEDERNAL, "Martillo de Pedernal afilado.png"            },
        { BLOCK_NOPAL_SECO,    "../Blocks/Penca de nopal de castilla seco sin espinas.png" },
        { BLOCK_ESPINAS_NOPAL, "Espinas de Nopal de castilla.png"        },
        { BLOCK_TAZON_PINO, "tazon de madera de pino.png" },
        { BLOCK_TAZON_PINO_AGUA, "Tazon de madera de pino con agua.png" },
        { BLOCK_TAZON_ENCINO, "tazon de madera de encino.png" },
        { BLOCK_TAZON_ENCINO_AGUA, "Tazon de madera de encino con agua.png" },
        { BLOCK_TAZON_OYAMEL, "Tazon Madera de Oyame.png" },
        { BLOCK_TAZON_OYAMEL_AGUA, "Tazon de madera de Oyame con agua.png" },
        { BLOCK_TAZON_OCOTE, "Tazon de madera Pinus montezumae.png" },
        { BLOCK_TAZON_OCOTE_AGUA, "Tazon de madera Pinus montezumae con agua.png" },
        { BLOCK_TAZON_PATULA, "Tazon de Madera de Pino patula.png" },
        { BLOCK_TAZON_PATULA_AGUA, "Tazon de Madera de Pino patula con agua.png" },
        { BLOCK_TAZON_PINONERO, "Tazon Madera de Pino pinonero mexicano.png" },
        { BLOCK_TAZON_PINONERO_AGUA, "Tazon Madera de Pino pinonero mexicano con agua.png" },
        { BLOCK_TAZON_ALTURAS, "Tazon Madera de Pino de las alturas.png" },
        { BLOCK_TAZON_ALTURAS_AGUA, "Tazon Madera de Pino de las alturas con agua.png" },
        { BLOCK_TAZON_PSEUDOSTROBUS, "Tazon madera de Pino de pseudostrobus.png" },
        { BLOCK_TAZON_PSEUDOSTROBUS_AGUA, "Tazon madera de Pino de pseudostrobus con agua.png" },
        { BLOCK_PEDAZO_BARRO,  "Pedazo de barro.png"                     },
        { BLOCK_TAZON_PINO_AGUAMIEL, "Tazon de madera de pino con aguamiel.png" },
        { BLOCK_TAZON_ENCINO_AGUAMIEL, "Tazon de madera de encino con aguamiel.png" },
        { BLOCK_TAZON_OYAMEL_AGUAMIEL, "Tazon de madera de Oyame con aguamiel.png" },
        { BLOCK_TAZON_OCOTE_AGUAMIEL, "Tazon de madera Pinus montezumae con aguamiel.png" },
        { BLOCK_TAZON_PATULA_AGUAMIEL, "Tazon de Madera de Pino patula con aguamiel.png" },
        { BLOCK_TAZON_PINONERO_AGUAMIEL, "Tazon Madera de Pino pinonero mexicano con aguamiel.png" },
        { BLOCK_TAZON_ALTURAS_AGUAMIEL, "Tazon Madera de Pino de las alturas con aguamiel.png" },
        { BLOCK_TAZON_PSEUDOSTROBUS_AGUAMIEL, "Tazon madera de Pino de pseudostrobus con aguamiel.png" },
    };

    if (g_prewarmListar) {
        for (const ItemTex& it : ITEM_TEXTURES) g_prewarmListar->push_back(itemsDir + it.file);
        return;
    }
    {
        static size_t iTex = 0;
        const size_t nTex = sizeof(ITEM_TEXTURES) / sizeof(ITEM_TEXTURES[0]);
        g_prewarmFalta = false;
        for (; iTex < nTex; ++iTex) {
            const std::string path = itemsDir + ITEM_TEXTURES[iTex].file;
            if (g_prewarmLimite > 0.0 && (glfwGetTime() > g_prewarmLimite || Predecod::falta(path))) {
                g_prewarmFalta = true;
                return;
            }
            g_itemTextures.registerItem((int)ITEM_TEXTURES[iTex].id, path.c_str());
        }
    }

    // ---- El resto de bloques: se usa su textura de cara superior ----
    // Se registra el HANDLE ya resuelto (no una ruta), porque esas texturas
    // las gestiona TextureManager y así se comparte el mismo objeto GL.
    for (int id = 0; id <= (int)BLOCK_TYPE_MAX; ++id) {
        const BlockType bt = (BlockType)id;
        if (bt == BLOCK_AIR) continue;
        if (g_itemTextures.isResolved(id)) continue;  // ya tiene textura propia

        const GLuint h = g_textureManager->getBlockTexture(bt, 0);
        g_itemTextures.registerItemHandle(id, (UI::TextureHandle)h);
    }

    // ⭐ QUE TEXTURAS PUEDEN GIRAR
    //
    // Se llena aqui, una sola vez, con los handles ya resueltos: durante el
    // mallado solo hay que mirar si el handle esta en el set.
    //
    // Entran las texturas de RUIDO -- tierra, piedra, arena, hojas... -- que
    // giradas 90, 180 o 270 grados siguen siendo validas y hacen que un
    // prado o una ladera dejen de verse como papel pintado.
    //
    // NO entran, a proposito:
    //   - los TRONCOS, cuya veta tiene un sentido y girarla cantaria;
    //   - los tablones y bloques construidos, por lo mismo;
    //   - los guijarros (pedernal, cobre, caliza, piedritas, polvo de
    //     tierra), que ni siquiera pasan por aqui: los dibuja el mesher de
    //     sprites con su propio reparto de caras.
    if (g_textureManager) {
        static const BlockType GIRABLES[] = {
            // El PASTO se queda fuera: su cara de arriba lleva el degradado
            // verde que engrana con la tierra de los lados, y al girarla ese
            // borde deja de casar entre bloques vecinos.
            BLOCK_DIRT, BLOCK_STONE, BLOCK_COBBLESTONE,
            BLOCK_LIMESTONE, BLOCK_SAND, BLOCK_GRAVEL, BLOCK_CLAY,
            BLOCK_CLAY_DIRT, BLOCK_CLAY_SAND, BLOCK_SNOW,
            BLOCK_LEAVES, BLOCK_LEAVES_ENCINO, BLOCK_LEAVES_OYAMEL
        };
        for (BlockType b : GIRABLES) {
            for (int cara = 0; cara < 6; ++cara) {
                const GLuint t = g_textureManager->getBlockTexture(b, cara);
                if (t != 0) g_texturasGirables.insert(t);
            }
        }
        std::cout << "Texturas girables: " << g_texturasGirables.size()
                  << std::endl;
    }

    // ⭐ PRECARGA DE LAS TEXTURAS RELLENADAS
    //
    // cargarTunaSinHuecos() sube la textura a la GPU, y eso SOLO funciona en
    // el hilo principal. El mesher corre en otro hilo: al pedirla desde alli
    // devolvia 0 y el guijarro se quedaba sin dibujar -- un bloque invisible
    // con su caja de seleccion, que es el bug que se veia en la arena.
    //
    // Cargandolas aqui, con el contexto GL activo, cuando el mesher las pida
    // ya estan en cache y solo se devuelve el handle.
    if (g_textureManager) {
        g_textureManager->getBlockTexture(BLOCK_PEDAZO_PEDERNAL, 0);
        g_textureManager->getBlockTexture(BLOCK_PEDAZO_OBSIDIANA, 0);
        g_textureManager->getBlockTexture(BLOCK_PEDAZO_TIERRA, 0);
        g_textureManager->getBlockTexture(BLOCK_PEDAZO_CALIZA, 0);
        g_textureManager->getBlockTexture(BLOCK_PEDAZO_COBRE, 0);
        // El tallo de maguey en arena: lo pide el mesher, que corre en otro
        // hilo, asi que se carga aqui con el contexto GL activo.
        g_textureManager->getBlockTexture(BLOCK_IXTLE_TALLO_ARENA, 0);
        g_textureManager->getBlockTexture(BLOCK_TUNA, 0);
        g_textureManager->getBlockTexture(BLOCK_TUNA_AMARILLA, 0);
        g_textureManager->getBlockTexture(BLOCK_TUNA_ROJA, 0);
    }

    {
        int sinModelo = 0, animales = 0;
        for (int id = 1; id <= (int)BLOCK_TYPE_MAX; ++id) {
            const BlockType bt = (BlockType)id;
            if (isPlaceableItem(bt) || esNivelParcial(bt)) continue;
            // ⭐ (2026-12-22) Los huevos y cadaveres de animal no tienen PNG A
            // PROPOSITO: su icono es el modelo 3D del animal (drawItemIcon) y,
            // suelto o en la mano, tambien (dibujarAnimalComoItem). No faltan.
            if (esItemConAnimal3D(bt)) { ++animales; continue; }
            if (!g_itemTextures.rutaDe(id).empty()) continue;
            const char* nom = NombreItem::nombreDeItem(bt);
            if (!nom) continue;
            ++sinModelo;
            std::cout << "[MODELO3D] sin imagen propia: " << id << " " << nom << std::endl;
        }
        std::cout << "[MODELO3D] items no colocables sin modelo propio: " << sinModelo << std::endl;
        std::cout << "[MODELO3D] huevos y cadaveres con el animal en 3D (sin PNG a proposito): " << animales << std::endl;
    }
    std::cout << "ItemTextureManager: " << g_itemTextures.getValidCount()
              << "/" << g_itemTextures.getCachedCount()
              << " items con textura valida" << std::endl;

    // ========================================================================
    // ⭐ AUDITORIA: QUE ITEMS DEL CREATIVO SALEN CON TEXTURA DE PIEDRA
    // ========================================================================
    // El `default:` de getBlockTexture devuelve Piedra.png cuando un bloque no
    // tiene entrada propia. Eso convierte cualquier ID sin textura en un
    // "bloque de piedra" a la vista, y llena el inventario creativo de
    // cuadritos identicos que no son piedra.
    //
    // Esto los localiza comparando su textura resuelta con la de la piedra: si
    // coinciden y el bloque NO es de la familia de la piedra, esta cayendo en
    // el fallback. Se escribe al log al arrancar, que es donde se puede leer
    // sin tener que abrir el inventario.
    //
    // Solo se recorre el rango que el creativo muestra de verdad
    // (1..BLOCK_LAST_PLACEABLE, saltando niveles parciales), que es
    // exactamente lo que el jugador ve.
    {
        const GLuint texPiedra = g_textureManager->getTexture("Piedra.png");
        int sinTextura = 0;

        std::cout << "[AUDIT] Items del creativo que caen en el fallback de "
                     "piedra:" << std::endl;

        for (int id = 1; id <= BLOCK_LAST_PLACEABLE; ++id) {
            const BlockType bt = (BlockType)id;

            // ⚠️ LOS MISMOS FILTROS QUE EL BUCLE DEL CREATIVO, Y EN EL MISMO
            // ORDEN. Si esta lista se separa de la de alla, la auditoria
            // empieza a mentir: o denuncia bloques que el menu ya no muestra,
            // o calla los que si muestra.
            if (esNivelParcial(bt)) continue;
            if (esNivelDeMaderaHuerfano(bt)) continue;
            if (esHuecoDeMineralRetirado(bt)) continue;
            if (esBloqueRetirado(bt)) continue;
            if (fueraDelCreativo(bt)) continue;

            // Los que SI son piedra de verdad no son un fallo.
            if (bt == BLOCK_STONE || bt == BLOCK_COBBLESTONE) continue;

            // El pedazo de piedra comparte "Piedra.png" a proposito para su
            // malla 3D del mundo, pero en el inventario se dibuja con su
            // sprite de item (ver drawItemIcon), asi que no es un duplicado.
            if (bt == BLOCK_PEDAZO_PIEDRA) continue;

            const GLuint tex = g_textureManager->getBlockTexture(bt, 0);
            if (tex != texPiedra || texPiedra == 0) continue;

            ++sinTextura;
            std::cout << "  id=" << id
                      << "  nivelParcial=" << (esNivelParcial(bt) ? "SI" : "no")
                      << "  admiteNiveles=" << (admiteNiveles(bt) ? "SI" : "no")
                      << "  base=" << (int)bloqueBaseDe(bt)
                      << "  nivel=" << nivelDe(bt)
                      << std::endl;
        }

        std::cout << "[AUDIT] total sin textura propia: " << sinTextura
                  << " de los " << "items del creativo" << std::endl;
    }

    // Volcado detallado solo bajo DEBUG_HOTBAR (F6 lo activa en runtime,
    // pero aquí sirve para diagnosticar la precarga desde consola).
    if (DEBUG_HOTBAR) {
        for (int id = 1; id <= (int)BLOCK_RAW_COPPER; ++id) {
            std::cout << "  item " << id << " -> tex "
                      << g_itemTextures.resolve(id)
                      << (g_itemTextures.hasValidTexture(id) ? "" : "  [MISSING]")
                      << std::endl;
        }
    }
}

// ============================================================================
// SÍMBOLO DE INFINITO (∞) PARA STACKS INAGOTABLES
// ============================================================================
// Se dibuja con geometría propia en lugar de con renderText porque la fuente
// del motor es vectorial por segmentos y solo cubre A-Z y 0-9: no tiene el
// carácter ∞, y a 12 px un glifo improvisado se vería como una mancha.
//
// Son dos circunferencias tangentes trazadas con GL_LINE_STRIP. A tamaño
// pequeño se lee con claridad y no depende de ninguna textura.
void drawInfinitySymbol(float cx, float cy, float size) {
    const float r = size * 0.25f;      // radio de cada lóbulo
    const float dx = r * 0.95f;        // separación entre centros

    glDisable(GL_TEXTURE_2D);
    glLineWidth(2.0f);

    for (int lobe = 0; lobe < 2; ++lobe) {
        const float ox = cx + (lobe == 0 ? -dx : dx);
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= 14; ++i) {
            const float a = (float)i / 14.0f * 6.28318f;
            glVertex2f(ox + cosf(a) * r, cy + sinf(a) * r * 1.15f);
        }
        glEnd();
    }

    glLineWidth(1.0f);
}

// ⭐ EL ICONO DE UNA PIEZA ES SU FORMA. PEDIDO: "haz que los iconos de los
// bloques que se modifican sean igual a la forma fisica al ser colocados".
// Antes salia el cubo de su material y una escalera, una pared y una columna de
// tablones eran tres casillas iguales.
//
// Se dibujan las mismas cajas que en el mundo (Formas.h), vistas en diagonal
// desde arriba como el cubo de los demas bloques, cada cara con su trozo de la
// textura del material. De cada caja se ven tres caras (arriba y las dos de
// delante) y las cajas se pintan de atras adelante.
void dibujarIconoDePieza(BlockType pieza, float cx, float cy, float size) {
    if (!g_textureManager) return;
    const BlockType mat = Formas::materialBloque(pieza);
    const Formas::Forma& f = Formas::forma(Formas::formaDePieza(pieza));
    // Media vuelta: asi lo bajo queda delante (en una escalera, los peldanos).
    Formas::Caja cajas[4];
    int orden[4];
    for (int i = 0; i < f.n; ++i) { cajas[i] = Formas::girar(f.c[i], 2); orden[i] = i; }
    // El que mira esta en +X +Z, arriba: va primero lo de mas atras y mas abajo.
    auto fondo = [&](int i) { return cajas[i].x0 + cajas[i].z0 + cajas[i].y0; };
    for (int a = 0; a < f.n; ++a)
        for (int b = a + 1; b < f.n; ++b)
            if (fondo(orden[b]) < fondo(orden[a])) std::swap(orden[a], orden[b]);

    const float A = size * 0.46f, B = size * 0.23f, C = size * 0.52f;
    auto px = [&](float x, float z) { return cx + (x - z) * A; };
    auto py = [&](float x, float y, float z) { return cy + (x + z - 1.0f) * B - (y - 0.5f) * C; };
    const GLuint tex[3] = { g_textureManager->getBlockTexture(mat, 0),      // arriba
                            g_textureManager->getBlockTexture(mat, 4),      // +X
                            g_textureManager->getBlockTexture(mat, 5) };    // +Z
    static const float SOMBRA[3] = { 1.0f, 0.62f, 0.80f };
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    for (int k = 0; k < f.n; ++k) {
        const Formas::Caja& c = cajas[orden[k]];
        const float x0 = c.x0 / 16.0f, y0 = c.y0 / 16.0f, z0 = c.z0 / 16.0f;
        const float x1 = c.x1 / 16.0f, y1 = c.y1 / 16.0f, z1 = c.z1 / 16.0f;
        // Cada cara: cuatro esquinas (x, y, z) y su (u, v) en la textura.
        const float Q[3][4][5] = {
            { {x0,y1,z0, x0,z0}, {x1,y1,z0, x1,z0}, {x1,y1,z1, x1,z1}, {x0,y1,z1, x0,z1} },      // arriba
            { {x1,y1,z0, z0,y1}, {x1,y1,z1, z1,y1}, {x1,y0,z1, z1,y0}, {x1,y0,z0, z0,y0} },      // +X
            { {x0,y1,z1, x0,y1}, {x1,y1,z1, x1,y1}, {x1,y0,z1, x1,y0}, {x0,y0,z1, x0,y0} },      // +Z
        };
        for (int cara = 0; cara < 3; ++cara) {
            glBindTexture(GL_TEXTURE_2D, tex[cara]);
            glColor4f(SOMBRA[cara], SOMBRA[cara], SOMBRA[cara], 1.0f);
            glBegin(GL_QUADS);
            for (int i = 0; i < 4; ++i) {
                glTexCoord2f(Q[cara][i][3], Q[cara][i][4]);
                glVertex2f(px(Q[cara][i][0], Q[cara][i][2]), py(Q[cara][i][0], Q[cara][i][1], Q[cara][i][2]));
            }
            glEnd();
        }
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    // ⭐ SE APAGA LA TEXTURA AL SALIR.
    //
    // BUG: "cuando estoy ya en las ultimas dos filas de inventario, todo se
    // pone oscuro, el inventario y la zona de crafteo". Las piezas de la mesa
    // de refineria estan en esas filas, y este icono encendia GL_TEXTURE_2D y
    // se iba sin apagarlo. Todo lo que se pinta despues sin textura -- el
    // fondo de las casillas, la parrilla de crafteo -- salia multiplicado por
    // un pixel de la ultima textura puesta: oscuro. Los demas iconos
    // (drawItemIcon) ya lo apagaban; este era el unico que no.
    glDisable(GL_TEXTURE_2D);
}

// ============================================================================
// ⭐ LOS COLIBRIES: SU ATLAS Y EL ICONO DE SUS HUEVOS DE SPAWN
// ============================================================================
// El atlas (PNG) de un colibri como textura de OpenGL. Lo usan el dibujo de
// los colibries del mundo y el icono de sus huevos del creativo.
// ⭐ FPS (2026-12-22): la subida a OpenGL, aparte de la lectura del PNG, para
// que el atlas se pueda decodificar en el hilo de fondo (ColibriCarga.h) y
// aqui solo se cree la textura.
GLuint subirAtlasColibri(const unsigned char* px, int w, int h) {
    if (!px || w <= 0 || h <= 0) return 0;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (Render::pglGenerateMipmap) Render::pglGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    Render::pglGenerateMipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (g_textureManager) g_textureManager->invalidateBindCache(t);
    return t;
}

// El PNG del atlas, decodificado en el hilo que llame (el de fondo de la carga
// de los colibries). Con StbVolteo::cargar (render/StbVolteo.h): el volteo del HILO.
bool decodificarAtlasColibri(const std::string& ruta, Colibries::ImagenRGBA& out) {
    int w = 0, h = 0, c = 0;
    unsigned char* px = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, 4, true);    // uv del OBJ: origen abajo
    if (!px) return false;
    out.px.assign(px, px + (size_t)w * (size_t)h * 4u);
    out.w = w; out.h = h;
    stbi_image_free(px);
    return true;
}

GLuint cargarAtlasColibri(const std::string& ruta) {
    int w = 0, h = 0, c = 0;
    unsigned char* px = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, 4, true);    // uv del OBJ: origen abajo
    if (!px) return 0;
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (Render::pglGenerateMipmap) Render::pglGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    Render::pglGenerateMipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    if (g_textureManager) g_textureManager->invalidateBindCache(t);
    stbi_image_free(px);
    return t;
}
bool colibriCargaSincrona() {
    static const bool s = [] { const char* e = std::getenv("VOXELWORLD_COLIBRI_SINCRONO"); return e && e[0] == '1'; }();
    return s;
}
// VOXELWORLD_COLIBRI_INMEDIATO=1: el ave de lejos, por la CPU como antes (sin VBO; A/B).
bool colibriInmediato() {
    static const bool s = [] { const char* e = std::getenv("VOXELWORLD_COLIBRI_INMEDIATO"); return e && e[0] == '1'; }();
    return s;
}
std::string carpetaColibri(int id) {
    return gamePath(std::string("resourcepacks/Modelos/Animales/") + Colibries::especieDe(id).carpeta + "/");
}
// La carga de una especie en el hilo que llame (la sincrona, del A/B, en el dibujo).
void cargarDatosColibri(int id, Colibries::DatosEspecie& D) {
    Colibries::cargarDatosEspecie(Colibries::especieDe(id), carpetaColibri(id), decodificarAtlasColibri, D);
}
void iniciarPrecargaColibries() {
    if (colibriCargaSincrona() || g_cargaColibries.iniciado()) return;
    // Las de la tabla nueva primero; la 0 (el generico de 2026-12-05) al final.
    std::vector<int> ids;
    for (int id = 1; id < Colibries::numEspecies(); ++id) ids.push_back(id);
    ids.push_back(0);
    // Las rutas, aqui (hilo principal): el hilo de fondo no toca nada global.
    std::vector<std::string> bases((size_t)Colibries::numEspecies());
    for (int id = 0; id < Colibries::numEspecies(); ++id) bases[(size_t)id] = carpetaColibri(id);
    g_cargaColibries.iniciar(ids, [bases](int id, Colibries::DatosEspecie& D) {
        Colibries::cargarDatosEspecie(Colibries::especieDe(id), bases[(size_t)id], decodificarAtlasColibri, D);
    });
}

// El icono del huevo de un colibri (PEDIDO 2026-12-17): el MACHO de la especie,
// posado, de tres cuartos, con su atlas -- como el pecari, el icono ES el animal.
//
// Los colibries no viven en el cache de mallas de la fauna (Fauna::CacheMallas:
// son OBJ con atlas, no mallas generadas), asi que su icono se arma aqui y se
// guarda la PRIMERA vez: los triangulos ya girados, encajados en el cuadro y
// ORDENADOS DE ATRAS ADELANTE. Cada cuadro solo se emiten (unos 900
// triangulos); sin depth test, el orden pinta bien el ala del otro lado.
// muerto (2026-12-17): el icono de su CADAVER: la malla de torpor tumbada de lado.
void dibujarIconoColibri(int especie, float cx, float cy, float tam, bool muerto) {
    struct Icono { int estado = 0; GLuint tex = 0; std::vector<float> v; };   // x,y,u,v,luz por vertice
    static std::vector<Icono> cache;
    if (especie <= 0 || especie >= Colibries::numEspecies()) return;
    if (cache.size() < (size_t)Colibries::numEspecies() * 2) cache.resize((size_t)Colibries::numEspecies() * 2);
    Icono& I = cache[(size_t)especie * 2 + (muerto ? 1 : 0)];
    if (I.estado == 0) {
        I.estado = -1;
        const Colibries::Especie& E = Colibries::especieDe(especie);
        const std::string base = gamePath(std::string("resourcepacks/Modelos/Animales/") + E.carpeta + "/");
        Colibries::Malla M;
        if (Colibries::cargarObj(base + E.mallas[muerto ? Colibries::P_TORPOR : Colibries::P_PERCHADO], M) && M.triangulos() > 0 &&
            (I.tex = cargarAtlasColibri(base + E.macho.atlas)) != 0) {
            const float ry = UI::ICONO_GIRO_Y_GRADOS * 3.14159265f / 180.0f;
            const float rx = UI::ICONO_GIRO_X_GRADOS * 3.14159265f / 180.0f;
            const float cY = std::cos(ry), sY = std::sin(ry), cX = std::cos(rx), sX = std::sin(rx);
            const size_t nt = M.triangulos();
            std::vector<float> p(nt * 3 * 6);   // x, y, z (pantalla), u, v, luz
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
            if (muerto) {
                // De lado: giro de 90 grados sobre su eje largo (z), vertices y normales.
                for (size_t iv = 0; iv < nt * 3; ++iv) { float* v = &M.v[iv * 5]; const float x = v[0]; v[0] = v[1]; v[1] = -x; }
                for (size_t iv = 0; iv < M.n.size() / 3; ++iv) { float* n = &M.n[iv * 3]; const float x = n[0]; n[0] = n[1]; n[1] = -x; }
            }
            for (size_t iv = 0; iv < nt * 3; ++iv) {
                const float* v = &M.v[iv * 5];
                const float xa = v[0] * cY + v[2] * sY, za = -v[0] * sY + v[2] * cY;
                const float yb = v[1] * cX - za * sX, zb = v[1] * sX + za * cX;
                float luz = 0.85f;
                if (M.n.size() == nt * 9) {
                    const float* n = &M.n[iv * 3];
                    const float nxa = n[0] * cY + n[2] * sY, nza = -n[0] * sY + n[2] * cY;
                    const float nyb = n[1] * cX - nza * sX, nzb = n[1] * sX + nza * cX;
                    // las tarjetas (alas, cola) se ven por las dos caras: |d|
                    const float d = std::fabs(nxa * UI::ICONO_LUZ_X + nyb * UI::ICONO_LUZ_Y + nzb * UI::ICONO_LUZ_Z);
                    luz = 1.0f - UI::ICONO_CONTRASTE * (1.0f - (std::min)(1.0f, d));
                }
                float* o = &p[iv * 6];
                o[0] = xa; o[1] = yb; o[2] = zb; o[3] = v[3]; o[4] = v[4]; o[5] = luz;
                x0 = (std::min)(x0, xa); x1 = (std::max)(x1, xa); y0 = (std::min)(y0, yb); y1 = (std::max)(y1, yb);
            }
            const float mayor = (std::max)(x1 - x0, y1 - y0);
            const float esc = mayor > 1e-6f ? 0.86f / mayor : 1.0f;    // 14 % de aire
            const float mx = (x0 + x1) * 0.5f, my = (y0 + y1) * 0.5f;
            std::vector<std::pair<float, uint32_t>> orden;
            orden.reserve(nt);
            for (size_t t = 0; t < nt; ++t) {
                if (!M.borron.empty() && M.borron[t]) continue;
                orden.push_back({ p[t * 18 + 2] + p[t * 18 + 8] + p[t * 18 + 14], (uint32_t)t });
            }
            // +Z de pantalla mira al jugador (glOrtho): primero lo de atras.
            std::sort(orden.begin(), orden.end());
            I.v.reserve(orden.size() * 15);
            for (const auto& o : orden)
                for (int k = 0; k < 3; ++k) {
                    const float* q = &p[(o.second * 3 + k) * 6];
                    I.v.push_back((q[0] - mx) * esc); I.v.push_back((q[1] - my) * esc);
                    I.v.push_back(q[3]); I.v.push_back(q[4]); I.v.push_back(q[5]);
                }
            I.estado = 1;
        }
        std::cout << "[COLIBRI] icono de " << E.id << (I.estado == 1 ? ": listo" : ": FALTA su malla o su atlas") << std::endl;
    }
    if (I.estado != 1) return;
    const bool teniaDepth = glIsEnabled(GL_DEPTH_TEST), teniaCull = glIsEnabled(GL_CULL_FACE);
    const bool teniaAlfa = glIsEnabled(GL_ALPHA_TEST), teniaTex = glIsEnabled(GL_TEXTURE_2D);
    GLint modoEnv = GL_MODULATE;
    glGetTexEnviv(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, &modoEnv);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, I.tex);
    if (g_textureManager) g_textureManager->invalidateBindCache(I.tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i + 4 < I.v.size(); i += 5) {
        const float* q = &I.v[i];
        glColor4f(q[4], q[4], q[4], 1.0f);
        glTexCoord2f(q[2], q[3]);
        // Y de pantalla crece hacia abajo: por eso el signo menos.
        glVertex2f(cx + q[0] * tam, cy - q[1] * tam);
    }
    glEnd();
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glAlphaFunc(GL_GREATER, 0.1f);   // el umbral de siempre de la interfaz
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, modoEnv);
    if (!teniaAlfa) glDisable(GL_ALPHA_TEST);
    if (!teniaTex) glDisable(GL_TEXTURE_2D);
    if (teniaCull) glEnable(GL_CULL_FACE);
    if (teniaDepth) glEnable(GL_DEPTH_TEST);
}

// ============================================================================
// ⭐ LOS ANIMALES COMO ITEM 3D: SUELTOS EN EL SUELO Y EN LA MANO (2026-12-22)
// ============================================================================
// PEDIDO: "mejora la calidad" -> los huevos (434-436, 188, 440) y cadaveres
// (437-439, 226, 441) salian en el log con "[MODELO3D] sin imagen propia". En
// el inventario y el creativo YA tienen icono (el modelo 3D, drawItemIcon), pero
// tirados en el suelo o en la mano pasaban por el camino de los bloques y salian
// como un CUBO con la textura por defecto (la piedra): no tienen PNG, y no deben
// tenerlo (el icono ES el animal, ver UI/IconoAnimal3D.h).
//
// Aqui se dibuja el animal de verdad en pequeno, en el espacio del item (el
// mismo que el cubo: centrado en el origen), con su atlas:
//   PECARI  -> su malla de la cache de los iconos (LOD 3, la mas baja), con el
//              texture map de su especie; el cadaver, tumbado de lado.
//   COLIBRI -> el OBJ del macho (posado, o en torpor el cadaver) con su atlas.
// COSTE: suelto en el suelo va a una lista de GL (dibujarItem3D), asi que por
// cuadro es un glCallList; la malla se arma una vez. El primer dibujo de cada
// clave es directo (no se graba), y es el que carga atlas y OBJ: nunca se crea
// una textura dentro de una lista (glTexImage2D se grabaria en vez de hacerse).
// ============================================================================
Fauna::CacheMallas& cacheIconosAnimal() {
    static Fauna::CacheMallas c;
    return c;
}

bool dibujarAnimalComoItem(BlockType t, float luzIt, bool enMano) {
    const bool pecari = t == BLOCK_HUEVO_PECARI || t == BLOCK_HUEVO_PECARI_LABIOS || esCadaverDePecari(t);
    const bool colibri = esHuevoDeColibri(t) || esCadaverColibri(t);
    if (!pecari && !colibri) return false;
    const bool muerto = esCadaverDePecari(t) || esCadaverColibri(t);
    // Grabando una lista: solo si lo de la GPU ya esta cargado (ver arriba).
    GLint grabando = 0;
    glGetIntegerv(GL_LIST_INDEX, &grabando);
    // El lado mayor del animal, en bloques: algo mas que el cubo de un item
    // (0.4), que es un animal entero; en la mano, mas pequeno.
    const float LADO = enMano ? 0.36f : 0.55f;
    // La luz del item: la del sitio, con una sombra suave (la direccion es la
    // del animal del mundo).
    const float LX = 0.35f, LY = 0.90f, LZ = 0.25f, CONTRASTE = 0.40f;
    const bool teniaCull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);

    if (pecari) {
        static bool atlasPedido[2] = { false, false };
        const int esp = especieDePecariItem(t);
        const Fauna::MallaAnimal* m = cacheIconosAnimal().obtener(
            Fauna::MundoPecaries::MallaDeEspecie((uint8_t)esp), (int)Fauna::EtapaPecari::ADULTO, 3);
        if (!m || m->indices.empty()) { if (teniaCull) glEnable(GL_CULL_FACE); return false; }
        const int ea = Fauna::EspeciePecariDe((uint8_t)esp).atlas == 1 ? 1 : 0;
        GLuint atlas = 0;
        if (!grabando || atlasPedido[ea]) { atlas = texturaPecari(ea); atlasPedido[ea] = true; }
        const float* uvE = (atlas && m->tieneUV()) ? m->uvEsquina.data() : nullptr;
        const float ancho = m->maximo.x - m->minimo.x, alto = m->maximo.y - m->minimo.y,
                    largo = m->maximo.z - m->minimo.z;
        float mayor = (std::max)(ancho, (std::max)(alto, largo));
        if (mayor < 1e-4f) mayor = 1e-4f;
        const float esc = LADO / mayor;
        const float mx = (m->maximo.x + m->minimo.x) * 0.5f, my = (m->maximo.y + m->minimo.y) * 0.5f,
                    mz = (m->maximo.z + m->minimo.z) * 0.5f;
        if (uvE) {
            glEnable(GL_TEXTURE_2D);
            ligarAtlasPecari(atlas);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
        // Con atlas, la misma ganancia y la misma sombra a medias que en el mundo.
        const float contraste = Fauna::ContrasteDibujoPecari(CONTRASTE * 2.0f, uvE != nullptr);
        const size_t finTex = (std::min)(m->finAtlas, m->indices.size());
        bool conTex = uvE != nullptr;
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i + 2 < m->indices.size(); i += 3) {
            if (conTex && i >= finTex) { glEnd(); glDisable(GL_TEXTURE_2D); conTex = false; glBegin(GL_TRIANGLES); }
            for (int k = 0; k < 3; ++k) {
                const uint16_t vi = m->indices[i + k];
                if (vi >= m->vertices.size()) continue;
                const Fauna::VerticeAnimal& v = m->vertices[vi];
                float x = v.pos.x - mx, y = v.pos.y - my;
                const float z = v.pos.z - mz;
                float nx = v.normal.x, ny = v.normal.y;
                if (muerto) {   // tumbado sobre el costado, como el icono
                    const float x0 = x; x = -y; y = x0;
                    const float n0 = nx; nx = -ny; ny = n0;
                }
                float d = nx * LX + ny * LY + v.normal.z * LZ;
                if (d < 0.0f) d = 0.0f;
                const float f = luzIt * (1.0f - contraste * (1.0f - d));
                if (conTex) {
                    glTexCoord2f(uvE[(i + k) * 2], uvE[(i + k) * 2 + 1]);
                    const float g = f * Fauna::GANANCIA_ATLAS_PECARI;
                    glColor3f(g, g, g);
                } else {
                    glColor3f(v.r * f, v.g * f, v.b * f);
                }
                glVertex3f(x * esc, y * esc, z * esc);
            }
        }
        glEnd();
    } else {
        // El colibri: el OBJ y el atlas del macho, una vez por especie y estado.
        struct ItemColibri { int estado = 0; GLuint tex = 0; Colibries::Malla M; float c[3] = {0, 0, 0}; float esc = 1.0f; };
        static std::vector<ItemColibri> cache;
        const int especie = Colibries::buscarEspecie(muerto ? especieDeCadaverColibri(t) : especieDeHuevoColibri(t));
        if (especie <= 0 || especie >= Colibries::numEspecies()) { if (teniaCull) glEnable(GL_CULL_FACE); return false; }
        if (cache.size() < (size_t)Colibries::numEspecies() * 2) cache.resize((size_t)Colibries::numEspecies() * 2);
        ItemColibri& I = cache[(size_t)especie * 2 + (muerto ? 1 : 0)];
        if (I.estado == 0 && !grabando) {
            I.estado = -1;
            const Colibries::Especie& E = Colibries::especieDe(especie);
            const std::string base = gamePath(std::string("resourcepacks/Modelos/Animales/") + E.carpeta + "/");
            if (Colibries::cargarObj(base + E.mallas[muerto ? Colibries::P_TORPOR : Colibries::P_PERCHADO], I.M) &&
                I.M.triangulos() > 0 && (I.tex = cargarAtlasColibri(base + E.macho.atlas)) != 0) {
                float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
                for (size_t q = 0; q < I.M.triangulos() * 3; ++q) {
                    float* v = &I.M.v[q * 5];
                    if (muerto) { const float x = v[0]; v[0] = v[1]; v[1] = -x; }   // de lado
                    for (int a = 0; a < 3; ++a) { lo[a] = (std::min)(lo[a], v[a]); hi[a] = (std::max)(hi[a], v[a]); }
                }
                if (muerto && I.M.n.size() == I.M.triangulos() * 9)
                    for (size_t q = 0; q < I.M.n.size() / 3; ++q) { float* n = &I.M.n[q * 3]; const float x = n[0]; n[0] = n[1]; n[1] = -x; }
                float mayor = (std::max)(hi[0] - lo[0], (std::max)(hi[1] - lo[1], hi[2] - lo[2]));
                for (int a = 0; a < 3; ++a) I.c[a] = (lo[a] + hi[a]) * 0.5f;
                I.esc = mayor > 1e-6f ? 1.0f / mayor : 1.0f;
                I.estado = 1;
            }
            std::cout << "[COLIBRI] item 3D de " << E.id << (I.estado == 1 ? ": listo" : ": FALTA su malla o su atlas") << std::endl;
        }
        if (I.estado != 1) { if (teniaCull) glEnable(GL_CULL_FACE); return false; }
        const bool teniaAlfa = glIsEnabled(GL_ALPHA_TEST);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, I.tex);
        if (g_textureManager) g_textureManager->invalidateBindCache(I.tex);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.5f);
        const float esc = LADO * I.esc;
        const bool conN = I.M.n.size() == I.M.triangulos() * 9;
        glBegin(GL_TRIANGLES);
        for (size_t tri = 0; tri < I.M.triangulos(); ++tri) {
            if (!I.M.borron.empty() && I.M.borron[tri]) continue;   // el abanico translucido de las alas
            for (int k = 0; k < 3; ++k) {
                const size_t q = tri * 3 + k;
                const float* v = &I.M.v[q * 5];
                float f = luzIt;
                if (conN) {   // las tarjetas se ven por las dos caras: |n.l|
                    const float* n = &I.M.n[q * 3];
                    const float d = (std::min)(1.0f, std::fabs(n[0] * LX + n[1] * LY + n[2] * LZ));
                    f = luzIt * (1.0f - CONTRASTE * (1.0f - d));
                }
                glColor3f(f, f, f);
                glTexCoord2f(v[3], v[4]);
                glVertex3f((v[0] - I.c[0]) * esc, (v[1] - I.c[1]) * esc, (v[2] - I.c[2]) * esc);
            }
        }
        glEnd();
        glAlphaFunc(GL_GREATER, 0.1f);   // el umbral de siempre
        if (!teniaAlfa) glDisable(GL_ALPHA_TEST);
    }
    glColor3f(1.0f, 1.0f, 1.0f);
    glEnable(GL_TEXTURE_2D);   // quien llama dibuja con textura
    if (teniaCull) glEnable(GL_CULL_FACE);
    if (g_textureManager) g_textureManager->invalidateBindCache();
    return true;
}

void drawItemIcon(BlockType blockType, float cx, float cy, float size) {
    if (blockType == BLOCK_AIR) return;
    if (Formas::esPieza(blockType)) { dibujarIconoDePieza(blockType, cx, cy, size); return; }

    // ---- HUEVOS DE SPAWN: EL ANIMAL DE VERDAD, EN 3D ----
    //
    // No hay PNG para esto, y no deberia haberlo: el modelo del pecari se
    // genera de su anatomia documentada, asi que usarlo como icono hace que
    // el icono ES el animal. Si manana se corrige el hocico, el icono se
    // corrige solo -- un dibujo a mano se quedaria desfasado.
    //
    // La malla se pide prestada al mismo cache que usa el mundo, en su LOD
    // mas bajo: un icono de 32 px no da para mas detalle.
    //
    // El cadaver usa el mismo modelo, tumbado sobre el costado: se distingue
    // del huevo a simple vista y sigue siendo el animal.
    // Los de los colibries: el modelo 3D del macho de su especie (OBJ + atlas).
    if (esHuevoDeColibri(blockType)) {
        dibujarIconoColibri(Colibries::buscarEspecie(especieDeHuevoColibri(blockType)), cx, cy, size);
        return;
    }
    if (esCadaverColibri(blockType)) {
        dibujarIconoColibri(Colibries::buscarEspecie(especieDeCadaverColibri(blockType)), cx, cy, size, true);
        return;
    }
    if (esHuevoDeSpawn(blockType) || esCadaverDePecari(blockType)) {
        Fauna::CacheMallas& cacheIconos = cacheIconosAnimal();   // la misma que los items 3D (2026-12-22)
        // ⭐ Con el texture map de su especie (2026-12-17), el mismo que el
        // animal del mundo. Sin atlas (no cargo), color por vertice como antes.
        const int esp = especieDePecariItem(blockType);
        const GLuint atlas = texturaPecari(Fauna::EspeciePecariDe((uint8_t)esp).atlas);
        if (atlas) ligarAtlasPecari(atlas);
        UI::dibujarIconoAnimal3D(cacheIconos,
                                 Fauna::MundoPecaries::MallaDeEspecie((uint8_t)esp),
                                 (int)Fauna::EtapaPecari::ADULTO,
                                 cx, cy, size,
                                 esCadaverDePecari(blockType),
                                 atlas != 0);
        return;
    }

    // ---- ITEMS PUROS Y VEGETACION: sprite plano ----
    // Un cubo isometrico con la textura de una planta se ve absurdo (seis
    // caras de hierba/nopal). La vegetacion se dibuja con su textura tal
    // cual, en 2D, aunque SI sea colocable.
    //
    // ⭐ EL PEDAZO DE PIEDRA TAMBIEN, Y ESTO QUITA EL "SEGUNDO BLOQUE DE
    // PIEDRA" DEL INVENTARIO.
    //
    // Un guijarro es colocable, asi que caia por el camino del cubo
    // isometrico. Y la textura de MUNDO del pedazo de piedra es "Piedra.png"
    // a proposito (el canto 3D necesita una roca que llene el cuadro; con el
    // dibujo del montoncito se veria el PNG entero repetido en cada cara,
    // bordes redondeados incluidos -- esta explicado en getBlockTexture).
    //
    // Resultado: en el menu salia un cubo de roca IDENTICO al bloque de
    // piedra. Dos casillas con el mismo dibujo.
    //
    // Su sprite propio ya estaba registrado en la tabla de items
    // ("Pedazo de piedra.png"); lo que faltaba era llegar hasta el. Ademas de
    // quitar el duplicado es lo correcto: un canto suelto no es un cubo.
    //
    // ⚠️ SOLO ESTE, no `esGuijarro()` entero. Los otros guijarros (grava,
    // pedernal, caliza, los tres hierros, la nieve) ya tienen su propia
    // textura de bloque y se distinguen bien como cubo; ademas cinco de ellos
    // NO estan en la tabla de items, asi que mandarlos al camino plano los
    // dejaria sin icono.
    if (!isPlaceableItem(blockType) || isCrossSprite(blockType) ||
        esPencaDeMaguey(blockType) ||
        blockType == BLOCK_PEDAZO_PIEDRA) {
        const GLuint tex = (GLuint)g_itemTextures.resolve((int)blockType);

        // ⭐ EL ICONO VA DERECHO
        //
        // Las texturas PNG guardan la primera fila arriba, pero OpenGL
        // cuenta la V de abajo hacia arriba, asi que un quad con V de 0 a 1
        // muestra la imagen BOCA ABAJO. La vegetacion ya lo corregia
        // invirtiendo la V; los items puros no, y por eso el hacha salia
        // del reves.
        //
        // Ahora se invierte para TODOS: es la misma imagen y el mismo
        // problema, no habia razon para tratarlos distinto.
        float v0 = 1.0f, v1 = 0.0f;

        const float h = size * 0.5f;
        glEnable(GL_TEXTURE_2D);
        g_textureManager->bindForUI(tex);

        // Mismo motivo que en la vegetación: los items (palo, carbón...)
        // tienen fondo transparente, y sin alpha test esos píxeles se
        // mezclarían como un cuadrado negro alrededor del icono.
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.1f);

        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0, v0); glVertex2f(cx - h, cy - h);
        glTexCoord2f(1, v0); glVertex2f(cx + h, cy - h);
        glTexCoord2f(1, v1); glVertex2f(cx + h, cy + h);
        glTexCoord2f(0, v1); glVertex2f(cx - h, cy + h);
        glEnd();

        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        return;
    }

    // ---- VEGETACIÓN EN CRUZ: también plana ----
    // Una mata de hierba no es un cubo; dibujarla como tal sería falso.
    if (isCrossSprite(blockType)) {
        const GLuint tex = (GLuint)g_itemTextures.resolve((int)blockType);
        const float h = size * 0.5f;

        glEnable(GL_TEXTURE_2D);
        g_textureManager->bindForUI(tex);

        // ⭐ ALPHA TEST PARA EL FONDO TRANSPARENTE
        //
        // BUG QUE ESTO CORRIGE (píxeles negros alrededor de la hierba):
        // La textura de la hierba corta es casi toda transparente. Con
        // GL_REPLACE el alpha de la textura sustituye al del color, pero
        // SIN alpha test esos píxeles transparentes igualmente se escriben
        // al framebuffer, y el blending los mezcla como NEGRO.
        //
        // El alpha test los DESCARTA antes de llegar al blending, que es lo
        // que hace que se vea solo la silueta de la mata.
        //
        // Se activa solo aquí (no globalmente en la UI) porque los iconos de
        // bloque sí quieren dibujar todos sus píxeles.
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.1f);

        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);

        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 1); glVertex2f(cx - h, cy - h);
        glTexCoord2f(1, 1); glVertex2f(cx + h, cy - h);
        glTexCoord2f(1, 0); glVertex2f(cx + h, cy + h);
        glTexCoord2f(0, 0); glVertex2f(cx - h, cy + h);
        glEnd();

        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_ALPHA_TEST);   // restaurar: solo el sprite lo necesitaba
        glDisable(GL_TEXTURE_2D);
        return;
    }

    // ========================================================================
    // BLOQUE: CUBO ISOMÉTRICO
    // ========================================================================
    UI::ItemIconRenderer::P p[7];
    UI::ItemIconRenderer::computeIso(cx, cy, size, p);

    // Texturas por cara. face: 0=top, 4=east(derecha), 5=west(izquierda).
    const GLuint texTop   = g_textureManager->getBlockTexture(blockType, 0);
    const GLuint texLeft  = g_textureManager->getBlockTexture(blockType, 5);
    const GLuint texRight = g_textureManager->getBlockTexture(blockType, 4);

    // Si alguna cara no resolviera, se cae al icono genérico del item para
    // no dibujar un hueco.
    const GLuint fallback = (GLuint)g_itemTextures.resolve((int)blockType);
    const GLuint tTop   = texTop   ? texTop   : fallback;
    const GLuint tLeft  = texLeft  ? texLeft  : fallback;
    const GLuint tRight = texRight ? texRight : fallback;

    glEnable(GL_TEXTURE_2D);
    // MODULATE (no REPLACE): aquí SÍ queremos que el color de vértice module
    // la textura, porque es lo que aplica el sombreado por cara.
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);

    const float sT = UI::ItemIconRenderer::SHADE_TOP;
    const float sL = UI::ItemIconRenderer::SHADE_LEFT;
    const float sR = UI::ItemIconRenderer::SHADE_RIGHT;

    // ---- CARA SUPERIOR (rombo A-B-D-C) ----
    // El mapeo UV lleva las 4 esquinas de la textura a las 4 del rombo, así
    // que la textura se ve "en perspectiva" sobre la cara.
    g_textureManager->bindForUI(tTop);
    glColor4f(sT, sT, sT, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 1); glVertex2f(p[1].x, p[1].y);  // B  izquierda
    glTexCoord2f(1, 1); glVertex2f(p[0].x, p[0].y);  // A  arriba
    glTexCoord2f(1, 0); glVertex2f(p[2].x, p[2].y);  // C  derecha
    glTexCoord2f(0, 0); glVertex2f(p[3].x, p[3].y);  // D  centro
    glEnd();

    // ---- CARA IZQUIERDA (B-D-G-E) ----
    g_textureManager->bindForUI(tLeft);
    glColor4f(sL, sL, sL, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 1); glVertex2f(p[1].x, p[1].y);  // B  arriba-izq
    glTexCoord2f(1, 1); glVertex2f(p[3].x, p[3].y);  // D  arriba-der
    glTexCoord2f(1, 0); glVertex2f(p[6].x, p[6].y);  // G  abajo-der
    glTexCoord2f(0, 0); glVertex2f(p[4].x, p[4].y);  // E  abajo-izq
    glEnd();

    // ---- CARA DERECHA (D-C-F-G) ----
    g_textureManager->bindForUI(tRight);
    glColor4f(sR, sR, sR, 1.0f);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 1); glVertex2f(p[3].x, p[3].y);  // D  arriba-izq
    glTexCoord2f(1, 1); glVertex2f(p[2].x, p[2].y);  // C  arriba-der
    glTexCoord2f(1, 0); glVertex2f(p[5].x, p[5].y);  // F  abajo-der
    glTexCoord2f(0, 0); glVertex2f(p[6].x, p[6].y);  // G  abajo-izq
    glEnd();

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
    glDisable(GL_TEXTURE_2D);
}
