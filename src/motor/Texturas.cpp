// ============================================================================
// ⭐ TEXTURAS -- LA CARGA Y LA ELECCION DE TEXTURAS (TextureManager)
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// ⭐ MIEMBROS GRANDES DE TextureManager, FUERA DE LA CLASE
// ============================================================================


    // Copia una textura recien creada a su capa. Solo entran las de 16x16:
    // las demas (UI, iconos grandes) no las dibuja nunca el mesher.
    void TextureManager::registrarCapa(GLuint handle, int w, int h, int channels,
                       const unsigned char* data, int capaDestino) {
        // ⭐ LOS RECHAZOS SE DICEN, NO SE CALLAN.
        //
        // Este `return` mudo es lo que escondio durante mucho tiempo que las
        // texturas grandes no entraban al array. Un rechazo silencioso aqui
        // tira el chunk entero al camino lento (~10 rangos en vez de 3) sin
        // que nada lo diga.
        //
        // Con el motivo en el log, "el render va lento" pasa a ser "esta
        // textura concreta no entro, y por esto".
        auto rechazo = [&](const char* motivo) {
            static std::set<GLuint> yaAvisados;
            if (yaAvisados.insert(handle).second) {
                std::cout << "[ARRAY] textura " << handle << " (" << w << "x" << h
                          << ") fuera del array: " << motivo << std::endl;
            }
        };

        if (!arrayListo || !data) return;
        if (w <= 0 || h <= 0) { rechazo("tamano invalido"); return; }
        if (handle == 0 || handle >= MAX_HANDLE) { rechazo("handle fuera de rango"); return; }
        if (capaPorHandle[handle] >= 0) return;         // ya tiene
        if (capaDestino < 0 && capasUsadas >= MAX_CAPAS) { rechazo("array lleno"); return; }

        // ====================================================================
        // ⭐ CUALQUIER TAMANO ENTRA: SE REESCALA A LA RESOLUCION DEL ARRAY
        // ====================================================================
        // Antes habia aqui un `if (w != 16 || h != 16) return;` -- un rechazo
        // MUDO. Una textura de 2048x2048 se cargaba perfectamente como
        // GL_TEXTURE_2D y se quedaba fuera del array sin que nada lo dijera.
        //
        // Y el precio era alto: basta con que UN batch de un chunk no tenga
        // capa para que el chunk entero vuelva al dibujado por textura (ver
        // `fundir`), de 3 rangos a ~11. Con el pasto en casi todos los chunks,
        // una sola textura HD habria tirado el mundo al camino lento.
        //
        // EL REESCALADO ES POR AREA, NO POR VECINO MAS CERCANO.
        //
        // Reducir 2048 -> 64 significa que cada texel de destino cubre 32x32
        // de origen. Tomar solo uno de esos 1024 pixeles (nearest) da un
        // resultado que CAMBIA por completo segun cual toque: una brizna de
        // hierba clara puede convertirse en un texel casi blanco. Promediando
        // el bloque entero, el color resultante es el que el ojo ve al mirar
        // esa zona de lejos, que es exactamente para lo que sirve esta copia.
        std::vector<unsigned char> escalada(LADO_CAPA * LADO_CAPA * 4, 255);

        for (int dy = 0; dy < LADO_CAPA; ++dy) {
            // Bloque del origen que cae en esta fila de destino.
            const int sy0 = (dy * h) / LADO_CAPA;
            int sy1 = ((dy + 1) * h) / LADO_CAPA;
            if (sy1 <= sy0) sy1 = sy0 + 1;              // al menos una fila

            for (int dx = 0; dx < LADO_CAPA; ++dx) {
                const int sx0 = (dx * w) / LADO_CAPA;
                int sx1 = ((dx + 1) * w) / LADO_CAPA;
                if (sx1 <= sx0) sx1 = sx0 + 1;

                unsigned long acum[4] = { 0, 0, 0, 0 };
                unsigned long n = 0;

                for (int sy = sy0; sy < sy1 && sy < h; ++sy) {
                    for (int sx = sx0; sx < sx1 && sx < w; ++sx) {
                        const unsigned char* p =
                            data + ((size_t)sy * w + sx) * channels;

                        if (channels >= 3) {
                            acum[0] += p[0]; acum[1] += p[1]; acum[2] += p[2];
                        } else {
                            // Escala de grises: el mismo valor en los tres.
                            acum[0] += p[0]; acum[1] += p[0]; acum[2] += p[0];
                        }
                        acum[3] += (channels == 4) ? p[3] : 255;
                        ++n;
                    }
                }

                if (n == 0) n = 1;
                unsigned char* d =
                    &escalada[((size_t)dy * LADO_CAPA + dx) * 4];
                d[0] = (unsigned char)(acum[0] / n);
                d[1] = (unsigned char)(acum[1] / n);
                d[2] = (unsigned char)(acum[2] / n);
                d[3] = (unsigned char)(acum[3] / n);
            }
        }

        glBindTexture(GL_TEXTURE_2D_ARRAY, arrayTex);
        Render::pglTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0,
                                 0, 0, (capaDestino >= 0 ? capaDestino : capasUsadas),
                                 LADO_CAPA, LADO_CAPA, 1,
                                 GL_RGBA, GL_UNSIGNED_BYTE, escalada.data());
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        if (capaDestino >= 0) {   // hereda una capa ya contada: solo sus mipmaps
            capaPorHandle[handle] = capaDestino;
            rehacerMipmapsDelArray();
            return;
        }
        capaPorHandle[handle] = capasUsadas++;

        // ⭐ REHACER LOS MIPMAPS DEL ARRAY.
        //
        // El array se dibuja a media y larga distancia --es el camino de los
        // chunks fundidos-- asi que es justo donde el centelleo se ve mas.
        //
        // Se regenera el array ENTERO en cada capa nueva, y es aceptable
        // porque solo ocurre al CARGAR una textura: son ~130 veces en toda la
        // partida, casi todas en el arranque. Hacerlo por capa suelta no es
        // posible con glGenerateMipmap, que trabaja sobre el objeto completo.
        //
        // ⭐ ...SALVO EN EL ARRANQUE, QUE SE HACE POR TANDAS.
        //
        // MEDIDO (arranque.log, HD 4000): cada textura de bloque tardaba de 80
        // a 150 ms en cargarse, y casi todo era esto: rehacer los mipmaps del
        // array ENTERO, que cuesta mas cuantas mas capas tiene. Con ~170
        // texturas eran mas de doce segundos de menu a tirones (el arranque
        // carga con el menu ya abierto). Mientras `mipmapsPorTandas` esta
        // puesto, se rehacen cada MIPMAPS_CADA capas y una ultima vez al
        // acabar (rehacerMipmapsDelArray): la imagen final es la misma.
        if (mipmapsPorTandas && (capasUsadas % MIPMAPS_CADA) != 0) {
            mipmapsPendientes = true;
            return;
        }
        rehacerMipmapsDelArray();
    }


    // Cargar textura desde archivo PNG
    GLuint TextureManager::loadTexture(const std::string& filename) {
        // Si ya está cargada, retornarla (lectura compartida: ver texturasMutex)
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(filename);
            if (it != textures.end()) return it->second;
        }
        if (colaDiferida) { colaDiferida->push_back(filename); return 0; }     // se cargara luego

        // ⭐ SEGUNDA PUERTA, POR SI ALGUIEN NO PASA POR getTexture().
        //
        // Esta funcion hace I/O de disco y crea texturas de OpenGL. Desde un
        // hilo de trabajo eso es comportamiento indefinido, y el sintoma seria
        // el contexto corrupto o el juego cerrandose -- de forma intermitente
        // y dificil de reproducir.
        //
        // Se comprueba tambien aqui y no solo en getTexture porque hay nueve
        // metodos del gestor que el mesher usa, y basta que uno llame directo
        // a loadTexture para saltarse la primera puerta.
        if (!puedeCargar()) return 0;

        std::string fullPath = resourcePath + filename;

        int width, height, channels;
        // Voltear verticalmente para OpenGL (PNG origin = top-left, OpenGL origin = bottom-left).
        // El del HILO (render/StbVolteo.h): el mesher tambien pasa por aqui.
        StbVolteo::reposo();
        unsigned char* data = Predecod::cargar(fullPath.c_str(), &width, &height, &channels);

        // ====================================================================
        // ⭐⭐ `channels` ES DEL ARCHIVO; EL BUFFER SIEMPRE TIENE 4
        // ====================================================================
        // BUG REPORTADO: "la arena, grava, troncos, pasto son de color azul
        // claro con blanco".
        //
        // LA CAUSA. Se pide STBI_rgb_alpha, que convierte SIEMPRE a RGBA, pero
        // `channels` no dice cuantos canales tiene el BUFFER: dice cuantos
        // tenia el ARCHIVO. Un PNG sin transparencia devuelve channels = 3 y
        // un buffer de 4 bytes por pixel. Los dos consumidores se lo creian:
        //
        //   1. glTexImage2D cogia GL_RGB y leia el buffer de 3 en 3 sobre
        //      datos de 4. Cada pixel se desplaza un byte mas que el anterior,
        //      asi que el rojo del pixel N acaba siendo el alfa del N-1: la
        //      imagen sale con los canales rotados y desplazandose en
        //      diagonal. Con alfa 255 en todas partes, el canal que se cuela
        //      es blanco -- de ahi el lavado a blanco azulado.
        //
        //   2. registrarCapa avanzaba `* channels` sobre el mismo buffer, con
        //      el mismo desfase, asi que la copia del array salia igual de
        //      rota. Por eso el fallo se ve tanto de cerca como de lejos.
        //
        // POR QUE APARECIO AHORA. Las texturas de siempre son PNG de 16x16
        // CON transparencia: 4 canales, y entonces el numero coincidia por
        // casualidad y todo funcionaba. Las nuevas en alta resolucion se
        // exportaron SIN alfa -- el log las lista como "3 canales" -- y ahi el
        // desfase se hizo visible. El bug llevaba ahi desde siempre; lo que
        // cambio fue el material que lo destapa.
        //
        // EL ARREGLO. El buffer es RGBA y punto, asi que se dice la verdad. Se
        // conserva `channels` con lo que informo stbi por si algun dia hace
        // falta saber si el ORIGEN tenia alfa, pero nadie debe usarlo para
        // recorrer `data`.
        const int canalesEnArchivo = channels;   // solo informativo
        channels = 4;                            // lo que de verdad hay en `data`
        (void)canalesEnArchivo;

        if (!data) {
            // ⭐ CACHÉ NEGATIVA *SOLO* SI EL ARCHIVO NO EXISTE.
            //
            // Distinguir el fallo PERMANENTE del TRANSITORIO es crítico: un
            // PNG que no está en disco no va a aparecer solo, así que
            // cachearlo evita reintentar I/O en cada frame. Pero un fallo
            // transitorio (archivo bloqueado por el antivirus/indexador de
            // Windows, disco ocupado, memoria momentáneamente agotada al
            // generar chunks) SÍ se recupera solo — y grabar un 0 en el caché
            // lo convertía en permanente para toda la partida.
            //
            // Ese era el bug de "chunks que pierden la textura de la nada":
            // bastaba un stbi_load fallido en el pico de I/O de la generación
            // para que ESE bloque quedara sin textura hasta reiniciar.
            std::error_code ec;
            const bool falta = !std::filesystem::exists(fullPath, ec);

            std::cerr << "ERROR: No se pudo cargar textura: " << fullPath << std::endl;
            std::cerr << "  Motivo: " << stbi_failure_reason()
                      << (falta ? " [archivo ausente: no se reintentará]"
                                : " [fallo transitorio: se reintentará]") << std::endl;

            if (falta) {                          // permanente -> cachear
                std::unique_lock<std::shared_mutex> lock(texturasMutex);
                textures[filename] = 0;
            }
            return 0;                            // transitorio -> NO cachear
        }

        std::cout << "Textura cargada: " << filename << " (" << width << "x" << height << ", " << channels << " canales)" << std::endl;

        // Limpiar cualquier error de GL previo: glGetError() devuelve errores
        // ACUMULADOS, así que un error ajeno pendiente (de la UI, del mesher)
        // se atribuiría a esta carga y descartaría una textura perfectamente
        // válida. Vaciar la cola antes deja la comprobación de abajo limpia.
        while (glGetError() != GL_NO_ERROR) { /* descartar errores ajenos */ }

        GLuint textureID = 0;
        glGenTextures(1, &textureID);

        // ⭐ PROTECCIÓN: Verificar que se generó la textura correctamente
        if (textureID == 0) {
            // Quedarse sin handles/VRAM es TRANSITORIO (se libera al descargar
            // chunks), así que aquí NO se cachea: se reintenta más adelante.
            std::cerr << "❌ ERROR: No se pudo generar textura OpenGL para "
                      << filename << " [transitorio: se reintentará]" << std::endl;
            stbi_image_free(data);
            return 0;
        }

        glBindTexture(GL_TEXTURE_2D, textureID);

        // Cargar imagen a OpenGL (optimizado - usar RGB en lugar de RGBA cuando sea posible)
        GLenum format = (channels == 4) ? GL_RGBA : GL_RGB;
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);

        // Y una copia a la capa que le toque del array de texturas (ver
        // registrarCapa): es lo que permite dibujar un chunk entero de una
        // vez en vez de una llamada por textura.
        registrarCapa(textureID, width, height, channels, data);

        // ⭐ PROTECCIÓN: Verificar errores de OpenGL
        GLenum error = glGetError();
        if (error != GL_NO_ERROR) {
            std::cerr << "❌ ERROR OpenGL al cargar textura " << filename << ": "
                      << error << " [transitorio: se reintentará]" << std::endl;
            glDeleteTextures(1, &textureID);
            // El handle recién borrado sigue siendo el bind activo de GL y el
            // caché de bind lo daría por válido, así que hay que invalidarlo:
            // si no, el siguiente bindOptimized() de ESE id se omitiría y el
            // terreno se dibujaría con la textura que hubiera quedado activa.
            invalidateBindCache(textureID);
            stbi_image_free(data);
            return 0;   // sin caché negativa: el fallo puede ser puntual
        }

        // ====================================================================
        // ⭐ FILTROS: NITIDO DE CERCA, SIN CENTELLEO DE LEJOS
        // ====================================================================
        // MAGNIFICACION siempre GL_NEAREST. Es lo que da el pixel art: al
        // acercarse a un bloque se ven los texeles cuadrados, no un borron
        // interpolado. Esto NO se toca.
        //
        // MINIFICACION es otra historia, y es donde estaba el problema. Con
        // GL_NEAREST, cuando una textura ocupa menos pixeles en pantalla que
        // texeles tiene, la GPU elige UNO de los muchos que caen dentro de
        // cada pixel -- y al moverse la camara elige otro distinto cada frame.
        // Eso es el CENTELLEO.
        //
        // Con 16x16 apenas se notaba porque la textura rara vez es mas grande
        // que su area en pantalla. Con una textura HD de 2048x2048, a diez
        // bloques de distancia hay ~200 texeles por pixel y el suelo entero
        // hierve.
        //
        // GL_LINEAR_MIPMAP_LINEAR (trilineal) lo resuelve: la GPU tiene
        // versiones prereducidas de la textura y mezcla las dos que mejor
        // encajan con el tamano en pantalla. Es el promedio correcto en vez de
        // una muestra al azar.
        //
        // ⚠️ SOLO SI HAY MIPMAPS. Pedir un filtro de mipmap sin haberlos
        // generado deja la textura INCOMPLETA y OpenGL la dibuja en NEGRO. De
        // ahi que el filtro se elija segun si la generacion funciono.
        bool conMipmaps = false;
        if (Render::pglGenerateMipmap) {
            Render::pglGenerateMipmap(GL_TEXTURE_2D);
            conMipmaps = (glGetError() == GL_NO_ERROR);
        }

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        conMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        if (conMipmaps) aplicarAnisotropia(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

        // Wrap mode - REPEAT para texturas repetidas (compatible con OpenGL 1.1)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        stbi_image_free(data);

        // ⭐ Acabamos de dejar `textureID` bindeada. El cache de bind seguia
        // apuntando a otra textura, asi que estaba MINTIENDO: el siguiente
        // bindOptimized() de esa otra textura no haria nada y el terreno se
        // dibujaria con ESTA. Como getTexture() se llama desde el mesher, el
        // fallo aparecia justo al cargar chunks: montones de chunks sin su
        // textura. Se sincroniza el cache con la realidad de GL.
        lastBoundTexture = textureID;

        {
            std::unique_lock<std::shared_mutex> lock(texturasMutex);
            textures[filename] = textureID;
        }
        return textureID;
    }

    void TextureManager::prepararAguaAnimada(bool enHilo) {
        aguaAnimPreparada = true;
        std::ifstream f(resourcePath + "Agua.gif", std::ios::binary | std::ios::ate);
        if (!f) return;
        const std::streamsize tam = f.tellg();
        f.seekg(0, std::ios::beg);
        std::vector<unsigned char> datos((size_t)tam);
        if (!f.read(reinterpret_cast<char*>(datos.data()), tam)) return;
        int w = 0, h = 0, n = 0, canales = 0;
        int* retardos = nullptr;
        // En otro hilo, el volteo de ESE hilo (el global es del principal). Y en el
        // principal tambien: alli el global deja de contar en cuanto el cesped pone
        // el suyo (render/StbVolteo.h), y la animacion salia volteada.
        (void)enHilo;
        unsigned char* todos = StbVolteo::cargarGif(datos.data(), (int)tam, &retardos, &w, &h, &n, &canales, 4, false);
        if (!todos || n <= 1 || w <= 0 || h <= 0) {
            if (todos) stbi_image_free(todos);
            if (retardos) STBI_FREE(retardos);
            return;
        }
        if (retardos) {
            double suma = 0.0; int validos = 0;
            for (int i = 0; i < n; ++i) if (retardos[i] > 0) { suma += retardos[i]; ++validos; }
            if (validos > 0) aguaRetardo = (std::max)(0.02, suma / validos / 1000.0);
            STBI_FREE(retardos);
        }
        // La cadena de mipmaps de una capa: LADO_CAPA, LADO_CAPA/2 ... 1.
        aguaNiveles = 1;
        if (Render::pglGenerateMipmap) for (int l = LADO_CAPA; l > 1; l /= 2) ++aguaNiveles;
        aguaBytesCuadro = 0;
        for (int k = 0, l = LADO_CAPA; k < aguaNiveles; ++k, l /= 2) aguaBytesCuadro += (size_t)l * l * 4;
        aguaCuadros.assign(aguaBytesCuadro * (size_t)n, 0);
        for (int c = 0; c < n; ++c) {
            const unsigned char* cuadro = todos + (size_t)c * w * h * 4;
            unsigned char* dst = aguaCuadros.data() + aguaBytesCuadro * (size_t)c;
            // Nivel 0: reducido por AREA, como registrarCapa, y volteado como lo
            // carga stbi_load (el primer cuadro, que es el que ya estaba en la capa).
            for (int dy = 0; dy < LADO_CAPA; ++dy) {
                const int sy0 = dy * h / LADO_CAPA, sy1 = (std::max)(sy0 + 1, (dy + 1) * h / LADO_CAPA);
                for (int dx = 0; dx < LADO_CAPA; ++dx) {
                    const int sx0 = dx * w / LADO_CAPA, sx1 = (std::max)(sx0 + 1, (dx + 1) * w / LADO_CAPA);
                    unsigned long acum[4] = { 0, 0, 0, 0 }, cuenta = 0;
                    for (int sy = sy0; sy < sy1 && sy < h; ++sy)
                        for (int sx = sx0; sx < sx1 && sx < w; ++sx) {
                            const unsigned char* p = cuadro + ((size_t)(h - 1 - sy) * w + sx) * 4;
                            for (int q = 0; q < 4; ++q) acum[q] += p[q];
                            ++cuenta;
                        }
                    if (cuenta == 0) cuenta = 1;
                    for (int q = 0; q < 4; ++q) dst[((size_t)dy * LADO_CAPA + dx) * 4 + q] = (unsigned char)(acum[q] / cuenta);
                }
            }
            // Los demas niveles: la media de cada 2 x 2 del anterior.
            unsigned char* ant = dst;
            for (int k = 1, l = LADO_CAPA / 2; k < aguaNiveles; ++k, l /= 2) {
                unsigned char* sig = ant + (size_t)(l * 2) * (l * 2) * 4;
                for (int y = 0; y < l; ++y)
                    for (int x = 0; x < l; ++x)
                        for (int q = 0; q < 4; ++q) {
                            const int L2 = l * 2;
                            const int s = ant[((size_t)(2 * y) * L2 + 2 * x) * 4 + q] + ant[((size_t)(2 * y) * L2 + 2 * x + 1) * 4 + q] +
                                          ant[((size_t)(2 * y + 1) * L2 + 2 * x) * 4 + q] + ant[((size_t)(2 * y + 1) * L2 + 2 * x + 1) * 4 + q];
                            sig[((size_t)y * l + x) * 4 + q] = (unsigned char)(s / 4);
                        }
                ant = sig;
            }
        }
        stbi_image_free(todos);
        aguaNCuadros = n;
        std::cout << "[AGUA] textura animada: " << n << " cuadros cada " << aguaRetardo << " s, "
                  << aguaCuadros.size() / 1024 << " KB" << std::endl;
    }


    // ========================================================================
    // ANIMACIÓN POR TIRA DE SPRITES
    // ========================================================================
    // Corta una imagen ancha en N cuadros del mismo tamaño y sube cada uno
    // como su propia textura. La tira del horno es 64x16: cuatro cuadros de
    // 16x16, uno detrás de otro.
    //
    // No se usa el mapa `textures` a propósito: ahí la clave es el nombre del
    // archivo, y aquí de un archivo salen varias texturas. Los handles que
    // devuelve son propiedad de quien llama, que tiene que borrarlos.
    //
    // OJO con el volteo vertical: stbi_set_flip_vertically_on_load(true) está
    // puesto para todo el motor (OpenGL cuenta las filas al revés que un PNG).
    // Con la imagen ya volteada, cortar por columnas sigue siendo correcto
    // porque el corte es HORIZONTAL: el orden de los cuadros no cambia.
    std::vector<GLuint> TextureManager::recortarTira(const std::string& filename, int numFrames) {
        std::vector<GLuint> frames;
        if (numFrames <= 0) return frames;

        const std::string fullPath = resourcePath + filename;

        int width, height, channels;
        unsigned char* data = StbVolteo::cargar(fullPath.c_str(), &width, &height,
                                                &channels, STBI_rgb_alpha, true);
        if (!data) {
            std::cerr << "ERROR: no se pudo cargar la tira: " << fullPath
                      << " (" << stbi_failure_reason() << ")" << std::endl;
            return frames;
        }

        const int frameW = width / numFrames;
        if (frameW <= 0 || width % numFrames != 0) {
            // Si la tira no se divide exacta, el recorte saldría torcido y
            // cada cuadro arrastraría un trozo del siguiente.
            std::cerr << "ERROR: la tira " << filename << " mide " << width
                      << "px y no se divide en " << numFrames << " cuadros"
                      << std::endl;
            stbi_image_free(data);
            return frames;
        }

        while (glGetError() != GL_NO_ERROR) { /* descartar errores ajenos */ }

        std::vector<unsigned char> buffer((size_t)frameW * height * 4);

        for (int f = 0; f < numFrames; ++f) {
            // Copiar fila a fila la ventana de este cuadro.
            for (int y = 0; y < height; ++y) {
                const unsigned char* src =
                    data + ((size_t)y * width + (size_t)f * frameW) * 4;
                unsigned char* dst = buffer.data() + (size_t)y * frameW * 4;
                std::copy(src, src + (size_t)frameW * 4, dst);
            }

            GLuint tex = 0;
            glGenTextures(1, &tex);
            if (tex == 0) continue;

            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, frameW, height, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, buffer.data());

            // Su capa en el array: el agua y el horno se mallan como
            // cualquier bloque y tienen que poder dibujarse con el resto.
            registrarCapa(tex, frameW, height, 4, buffer.data());

            // Igual que el resto de bloques: pixel art nítido, sin difuminar.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

            if (glGetError() != GL_NO_ERROR) {
                glDeleteTextures(1, &tex);
                continue;
            }
            frames.push_back(tex);
        }

        stbi_image_free(data);
        std::cout << "Tira cargada: " << filename << " -> " << frames.size()
                  << " cuadros de " << frameW << "x" << height << std::endl;
        return frames;
    }


    // ========================================================================
    // GIF ANIMADO: TODOS LOS CUADROS, NO SOLO EL PRIMERO
    // ========================================================================
    // stbi_load() se queda con el primer cuadro de un GIF, y por eso la
    // pantalla de carga salía CONGELADA: el archivo tiene 86 cuadros y solo
    // se veía uno.
    //
    // stbi_load_gif_from_memory sí los devuelve todos, uno detrás de otro en
    // un único bloque de memoria, más un array con el retardo de cada uno en
    // milisegundos (que es lo que dice a qué velocidad va la animación).
    //
    // Devuelve los handles y, por referencia, el retardo medio en segundos.
    std::vector<GLuint> TextureManager::cargarGifAnimado(const std::string& filename,
                                         double& retardoSegundos) {
        std::vector<GLuint> frames;
        retardoSegundos = 0.1;   // 10 cuadros/s si el GIF no lo dice

        const std::string fullPath = resourcePath + filename;

        // El GIF hay que leerlo a memoria: la variante que devuelve todos los
        // cuadros solo existe en la versión "_from_memory".
        std::ifstream f(fullPath, std::ios::binary | std::ios::ate);
        if (!f) {
            std::cerr << "ERROR: no se pudo abrir el GIF: " << fullPath << std::endl;
            return frames;
        }
        const std::streamsize tam = f.tellg();
        f.seekg(0, std::ios::beg);
        std::vector<unsigned char> datos((size_t)tam);
        if (!f.read(reinterpret_cast<char*>(datos.data()), tam)) {
            std::cerr << "ERROR: no se pudo leer el GIF: " << fullPath << std::endl;
            return frames;
        }

        int w = 0, h = 0, n = 0, canales = 0;
        int* retardos = nullptr;
        // Sin voltear (ver la nota de abajo), y con el volteo del HILO: el global
        // no cuenta en el principal desde el cesped (render/StbVolteo.h).
        unsigned char* todos = StbVolteo::cargarGif(
            datos.data(), (int)tam, &retardos, &w, &h, &n, &canales, 4, false);

        if (!todos || n <= 0) {
            std::cerr << "ERROR: no se pudo decodificar el GIF: " << fullPath
                      << " (" << stbi_failure_reason() << ")" << std::endl;
            if (todos) stbi_image_free(todos);
            if (retardos) STBI_FREE(retardos);
            return frames;
        }

        // Retardo medio de la animación. Se usa la media y no el de cada
        // cuadro porque la pantalla de carga no necesita respetar tiempos
        // distintos por cuadro, y así el bucle es un simple contador.
        if (retardos) {
            double suma = 0.0;
            int validos = 0;
            for (int i = 0; i < n; ++i) {
                if (retardos[i] > 0) { suma += retardos[i]; ++validos; }
            }
            if (validos > 0) retardoSegundos = (suma / validos) / 1000.0;
            if (retardoSegundos < 0.02) retardoSegundos = 0.02;  // tope: 50/s
        }

        while (glGetError() != GL_NO_ERROR) { /* descartar errores ajenos */ }

        // stbi_load_gif_from_memory NO respeta el volteo vertical, así que
        // los cuadros vienen con el origen arriba (como el PNG) mientras
        // OpenGL lo espera abajo. Se voltea a mano fila por fila; si no, la
        // animación de carga sale del revés.
        const size_t bytesPorCuadro = (size_t)w * h * 4;
        std::vector<unsigned char> volteado(bytesPorCuadro);

        for (int i = 0; i < n; ++i) {
            const unsigned char* cuadro = todos + (size_t)i * bytesPorCuadro;

            for (int y = 0; y < h; ++y) {
                const unsigned char* src = cuadro + (size_t)(h - 1 - y) * w * 4;
                unsigned char* dst = volteado.data() + (size_t)y * w * 4;
                std::copy(src, src + (size_t)w * 4, dst);
            }

            GLuint tex = 0;
            glGenTextures(1, &tex);
            if (tex == 0) continue;

            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, volteado.data());
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            // GL_CLAMP (no GL_REPEAT): la animación se dibuja como una
            // estampa suelta en pantalla, y con REPEAT el filtrado del borde
            // le pegaría el lado contrario. GL_CLAMP_TO_EDGE sería lo ideal,
            // pero es de OpenGL 1.2 y el header de Windows solo trae 1.1;
            // el resto del motor usa GL_CLAMP por lo mismo.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);

            if (glGetError() != GL_NO_ERROR) {
                glDeleteTextures(1, &tex);
                continue;
            }
            frames.push_back(tex);
        }

        stbi_image_free(todos);
        if (retardos) STBI_FREE(retardos);

        std::cout << "GIF animado: " << filename << " -> " << frames.size()
                  << " cuadros de " << w << "x" << h << ", "
                  << (int)(retardoSegundos * 1000) << " ms cada uno" << std::endl;
        return frames;
    }


    // ANIMACIÓN: Cargar texturas de destrucción de bloques (grietas)
    void TextureManager::loadDestroyStageTextures() {
        if (colaDiferida) { colaDiferida->push_back("#grietas"); return; }     // se cargara luego
        // ⭐⭐⭐ GUARDA DE IDEMPOTENCIA — CORRIGE LA FUGA PRINCIPAL DE VRAM
        //
        // Estas texturas NO viven en el mapa `textures`, así que ni el caché
        // de loadTexture ni el destructor las conocían. El clear() de abajo
        // vaciaba el vector SIN llamar a glDeleteTextures, de modo que cada
        // invocación filtraba 10 texturas GL irrecuperables.
        //
        // Combinado con la llamada a loadAllBlockTextures() que había dentro
        // del bucle de render de la hotbar, esto filtraba hasta 90 texturas
        // POR FRAME. Al agotarse los handles/VRAM, glGenTextures empezaba a
        // fallar, más items devolvían 0, y eso disparaba más recargas: el
        // bucle de retroalimentación que hacía "desaparecer" las texturas.
        //
        // Con esta guarda, la segunda llamada y siguientes no hacen nada.
        if (!destroyStageTextures.empty()) {
            return;
        }

        std::cout << "=== Cargando texturas de destrucción de bloques ===" << std::endl;

        std::string animPath = gamePath("resourcepacks/Textures/Blocks/Animaciones/");

        // Defensa adicional: si alguna vez se fuerza una recarga real,
        // liberar los handles antiguos antes de perder sus IDs.
        for (GLuint t : destroyStageTextures) {
            if (t != 0) glDeleteTextures(1, &t);
        }
        destroyStageTextures.clear();

        // Cargar las 10 etapas (destroy_stage_0.png a destroy_stage_9.png)
        for (int i = 0; i < 10; i++) {
            std::string filename = animPath + "destroy_stage_" + std::to_string(i) + ".png";

            int width, height, channels;
            unsigned char* data = StbVolteo::cargar(filename.c_str(), &width, &height, &channels, STBI_rgb_alpha, true);

            if (!data) {
                std::cerr << "ERROR: No se pudo cargar textura de destrucción: " << filename << std::endl;
                destroyStageTextures.push_back(0);
                continue;
            }

            GLuint textureID;
            glGenTextures(1, &textureID);
            glBindTexture(GL_TEXTURE_2D, textureID);

            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);

            // Filtros para estilo pixelado
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);

            stbi_image_free(data);
            destroyStageTextures.push_back(textureID);

            std::cout << "  Cargado: destroy_stage_" << i << ".png (" << width << "x" << height << ")" << std::endl;
        }

        std::cout << "=== " << destroyStageTextures.size() << " texturas de destrucción cargadas ===" << std::endl;

        // El bucle de arriba dejo bindeada la ultima etapa sin avisar al
        // cache. Sincronizarlo (ver loadTexture).
        if (!destroyStageTextures.empty() && destroyStageTextures.back() != 0) {
            lastBoundTexture = destroyStageTextures.back();
        }
    }


    // Cargar todas las texturas de bloques
    void TextureManager::loadAllBlockTextures() {
        // ⭐ CRONOMETRO DEL ARRANQUE.
        //
        // Sin medir no se puede optimizar: la primera sospecha fue el disco y
        // resulto ser la DESCOMPRESION de los PNG. Este par de lineas deja el
        // dato en el log de cada partida, asi que una regresion futura se ve
        // sola en vez de descubrirse por "va lento".
        const auto t0Tex = std::chrono::steady_clock::now();
        std::cout << "=== Cargando texturas de bloques ===" << std::endl;

        // Texturas básicas
        loadTexture("Piedra.png");          // BLOCK_STONE
        // ⚠️ "Bloque de Tierra.png", no "Tierra.png".
        //
        // El codigo pedia "Tierra.png" en CINCO sitios y ese archivo NO EXISTE
        // -- el que hay en disco siempre se llamo "Bloque de Tierra.png". La
        // tierra llevaba todo este tiempo sin textura.
        //
        // No daba error en ningun sitio: getTexture devuelve 0, el mesher lo
        // lee como "aun no esta, reintenta", y el bloque se queda sin textura
        // reintentandose para siempre. Lo caso el test de texturas al anadirle
        // las del suelo.
        loadTexture("Bloque de Tierra.png");          // BLOCK_DIRT
        loadTexture("Arena.png");           // BLOCK_SAND

        // Texturas de madera/tronco
        // ⭐ El tronco original es PINO: los archivos se renombraron de
        // "Roble" a "Pino", pero el codigo seguia pidiendo el nombre viejo
        // y la textura no cargaba (aparecia el bloque sin textura).
        loadTexture("Tronco de Pino corteza.png");            // BLOCK_WOOD sides
        loadTexture("Tronco de Pino por dentro.png"); // BLOCK_WOOD top/bottom

        // ---- ESPECIES NUEVAS ----
        loadTexture("Troco de Encino Corteza.png");
        loadTexture("Tronco de Encino por dentro.png");
        loadTexture("Hojas de encino.png");
        loadTexture("Tronco de Oyame Corteza.png");
        loadTexture("Tronco de oyame por dentro.png");
        loadTexture("Hojas de Oyame.png");
        // El ocote (Pinus montezumae): corteza en placas, corte resinoso y
        // las aciculas largas de cinco en cinco.
        loadTexture("Tronco de Pinus montezumae corteza.png");
        loadTexture("tronco de Ocote Blanco por dentro.png");
        loadTexture("Pinus montezumae hojas.png");
        // El ocote CHINO (Pinus leiophylla): corteza rojiza, corte cerrado y
        // aciculas finas.
        //
        // Su copa usa UNA sola textura de hoja: los mechones de aciculas son
        // sprites orientados en todas direcciones, asi que no hay "cara de
        // arriba" que necesite una imagen aparte (ver AciculaOcote.h).
        loadTexture("Tronco de Ocote chino corteza.png");
        loadTexture("tronco de Ocote chino por dentro.png");
        loadTexture("Hojas de ocote chino.png");
        // ⚠️ Los tablones de ocote chino NO se precargan: no existe el bloque.
        //
        // El ocote chino tiene tronco y hojas, pero no llego a tener tablones
        // propios (no hay BLOCK_PLANKS_OCOTE_CHINO en el enum). Aqui se
        // precargaba "Madera de Ocote chino.png", que no la pedia ningun
        // `case` de getBlockTexture: una textura cargada en VRAM para nadie.
        //
        // La imagen nueva en alta ("Tablones de Madera de Ocote Chino.png")
        // esta en resourcepacks/ lista para el dia que se anada el bloque;
        // precargarla hoy seria repetir el mismo gasto inutil.

        // ====================================================================
        // LOS CUATRO PINOS NUEVOS
        // ====================================================================
        // Cada uno con sus cuatro piezas: corteza, corte con anillos, acicula
        // y tablones. Se precargan aqui, con el resto del arbolado, para que
        // el mesher nunca tenga que tocar disco durante el render.
        //
        // PATULA (Pinus patula) -- el pino llorón.
        loadTexture("Tronco de Pino patula.png");
        loadTexture("Tronco de Pino patula por dentro.png");
        loadTexture("Tablones de Madera de Pino patula.png");
        // ⚠️ SUS HOJAS SON LAS DEL PSEUDOSTROBUS, A PROPOSITO.
        //
        // No existe "Hojas de Pino patula.png" en resourcepacks/. Las dos
        // especies son pinos de acicula larga y PENDULA del mismo subgenero,
        // asi que es la sustituta mas defendible de las que hay en disco --
        // mucho mas que la del pino comun, que es corta y erecta.
        //
        // El dia que exista la textura propia, esto es cambiar una linea en
        // getBlockTexture: el bloque BLOCK_LEAVES_PATULA ya es suyo.

        // PIÑONERO MEXICANO (Pinus cembroides) -- el del piñon.
        //
        // ⚠️ SIN "Ñ" EN EL NOMBRE DEL ARCHIVO, Y NO ES POR ESTILO.
        //
        // Los archivos llegaron como "Pino piñonero mexicano.png". En disco
        // esa ñ son dos bytes UTF-8 (C3 B1), pero MSVC compila el literal de
        // la cadena a la pagina de codigos del sistema, asi que el nombre que
        // pide el codigo y el que hay en disco dejan de coincidir: fopen
        // falla, getTexture devuelve 0, y el mesher lee ese 0 como "textura
        // aun no cargada" -- marca el chunk para reintentar y lo remalla 60
        // veces por segundo, para siempre (ver PENDIENTES.md, "Rebuild
        // infinito si falta una textura").
        //
        // Se detecto porque test_texturas_existen paso de 4 fallos a 5.
        //
        // Por eso los archivos se renombraron a "pinonero" y NINGUNA otra
        // textura del proyecto lleva tildes ni ñ: es la convencion que ya
        // seguian las ~200 anteriores, solo que no estaba escrita.
        loadTexture("Tronco de Pino pinonero mexicano.png");
        loadTexture("Tronco de Pino pinonero mexicano por dentro.png");
        loadTexture("Hojas de Pino pinonero mexicano.png");
        loadTexture("Tablones de Madera de Pino pinonero mexicano.png");

        // DE LAS ALTURAS (Pinus hartwegii) -- el limite arboreo.
        loadTexture("Tronco de Pino de las alturas.png");
        loadTexture("Tronco de Pino de las alturas por dentro.png");
        loadTexture("Hojas de Pino de las alturas.png");
        loadTexture("Tablones de Madera de Pino de las alturas.png");

        // PSEUDOSTROBUS (Pinus pseudostrobus) -- el pino liso.
        loadTexture("Tronco de Pseudostrobus.png");
        loadTexture("Tronco de Pseudostrobus por dentro.png");
        loadTexture("Hojas de Pseudostrobus.png");
        loadTexture("Tablones de madera de Pino de pseudostrobus.png");

        // Texturas de pasto (múltiples)
        // Sol y luna del ciclo de dia y noche.
        loadTexture("Objetos cosmicos/Sol.png");
        loadTexture("Objetos cosmicos/Luna llena.png");

        loadTexture("Bloque de Pasto UP.png"); // BLOCK_GRASS top
        // Variante florida del pasto: no es un bloque, solo otra textura para
        // la cara de arriba (ver getTexturaPastoFlores).
        // (La variante florida "Bloque de Pasto Up v1.png" ya no se carga: eliminada.)
        loadTexture("Bloque de pasto.png");    // BLOCK_GRASS side
        // Y el costado florido, que va con la de arriba: un bloque que
        // florece lo hace entero (ver getTexturaPastoFlores).
        // (Ni su costado, "Bloque de Pasto v1.png": dos capas del array libres.)

        // Texturas de hojas
        loadTexture("Hojas de Pino.png");      // BLOCK_LEAVES

        // Texturas de vegetación
        loadTexture("Pasto corto.png");        // BLOCK_TALLGRASS (retirado del mundo; queda el icono)
        cargarMataPasto();                     // ⭐ la mata 3D del pasto (textura generada)

        // Texturas de agua y lava
        loadTexture("Agua.gif");               // BLOCK_WATER
        loadTexture("Lava.png");               // BLOCK_LAVA (será tratada como PNG)

        // Texturas adicionales
        loadTexture("Grava.png");              // BLOCK_GRAVEL
        loadTexture("Bloque de Arcilla.png");  // BLOCK_CLAY
        // BLOCK_ORANGE_FLOWER usa Lava.gif (ya cargada arriba)
        loadTexture("nieve.png");              // BLOCK_SNOW
        loadTexture("granizo.png");            // BLOCK_GRANIZO (2026-12-13)
        loadTexture("Piedra Labrada.png");     // BLOCK_COBBLESTONE (textura mejorada)
        loadTexture("Tablones de Madera de Pino.png");   // BLOCK_PLANKS
        loadTexture("Tablones de Madera de Encino.png");    // BLOCK_PLANKS_ENCINO
        loadTexture("Tablones de Madera de Oyame.png");  // BLOCK_PLANKS_OYAMEL
        loadTexture("Tablones de Madera de Ocote Blanco.png");  // BLOCK_PLANKS_OCOTE
        loadTexture("Piedra caliza.png");                // BLOCK_LIMESTONE
        // Nopal de Castilla (la base tiene una variante por tipo de suelo)
        loadTexture("Tallo de Nopal de Castilla.png");
        loadTexture("Techo de Hojas.png");
        // ⭐ "Cladodio" y "penca" son LA MISMA PIEZA, y el archivo se llama ya
        // por su nombre comun: `Cladodio de Nopal de Castilla.png` paso a
        // llamarse `Penca de Nopal de Castilla.png`. El codigo seguia pidiendo
        // el nombre viejo, asi que la textura no se encontraba -- y al pasar el
        // cuerpo de la planta a ser pencas, eso dejaba el nopal entero sin
        // textura, no solo un brote.
        //
        // Son DOS archivos distintos, y el sufijo es lo que los separa:
        // `Blocks/Penca de Nopal de Castilla.png` es la penca de la PLANTA
        // (la que forma el cuerpo del nopal), y
        // las pieles de la penca limpia, mojada y seca.
        loadTexture("Penca de Nopal de Castilla.png");
        loadTexture("Espina de nopal.png");      // la piel de las espinas del cubo (color paja)
        loadTexture("Penca de nopal de castilla mojado sin espinas.png");
        loadTexture("Penca de nopal de castilla seco sin espinas.png");
        // La marca de union (la cicatriz por donde una penca nace de otra) hoy
        // NO esta en disco. Se sigue pidiendo a proposito: el sitio que la usa
        // (ver "LA MARCA DE UNION") ya degrada a la penca lisa cuando vale 0,
        // asi que basta con volver a poner el archivo para recuperarla.
        loadTexture("Penca Nopal de Castilla conectado al  Cladodio.png");

        // ⭐ Los que se dibujan como BLOQUE usando su textura de item.
        //
        // Sin cargarlas aqui, getBlockTexture las pide y no las encuentra, asi
        // que caen al `default` -- que devuelve piedra. Es exactamente el fallo
        // silencioso que hacia que el barro y los tazones con aguamiel se
        // vieran como montones de piedra gris.
        loadTexture("../Items/Pedazo de barro.png");
        loadTexture("../Items/Tazon de madera de pino con aguamiel.png");
        loadTexture("../Items/Tazon de madera de encino con aguamiel.png");
        loadTexture("../Items/Tazon de madera de Oyame con aguamiel.png");
        loadTexture("../Items/Tazon de madera Pinus montezumae con aguamiel.png");
        loadTexture("../Items/Tazon de Madera de Pino patula con aguamiel.png");
        loadTexture("../Items/Tazon Madera de Pino pinonero mexicano con aguamiel.png");
        loadTexture("../Items/Tazon Madera de Pino de las alturas con aguamiel.png");
        loadTexture("../Items/Tazon madera de Pino de pseudostrobus con aguamiel.png");
        // Corazones del HUD de vida
        loadTexture("../Entitys/Player/corazon del jugador.png");
        // "a la mitad" y "vacio" aun no estan en el resourcepack; se cargaran
        // solas en cuanto existan (getTexture las pide bajo demanda).
        // ⚠️ LOS NOMBRES, EXACTOS: esta lista y getBlockTexture tienen que pedir
        // LA MISMA CADENA. El mapa de texturas compara byte a byte, asi que
        // "en pasto" aqui y "en Pasto" alli son dos entradas distintas: la
        // precarga no sirve de nada y el mesher recibe 0 (geometria blanca).
        //
        // Las de TIERRA y TIERRA ARCILLOSA no se piden: no estan en el
        // resourcepack. getBlockTexture las resuelve al tallo generico, que si
        // existe. Pedirlas aqui solo llenaba el log de errores.
        loadTexture("Tallo de Nopal de Castilla en Pasto.png");
        loadTexture("Tallo de Nopal de Castilla.png");
        loadTexture("Tallo de Nopal de Castilla en arena.png");
        loadTexture("Tallo de Nopal de Castilla en arena arcillosa.png");
        loadTexture("Tierra Arcillosa.png");             // BLOCK_CLAY_DIRT
        loadTexture("Arena Arcillosa.png");              // BLOCK_CLAY_SAND
        // Los ITEMS (polvo de tierra, palo, hoz, carbón, zinc, cobre) NO se
        // precargan aquí: sus PNG viven en Textures/Items/, no en Blocks/, así
        // que estas llamadas fallaban siempre y sólo ensuciaban el log. Quien
        // los carga —desde la carpeta correcta— es getItemTexture().

        // ⭐ LAS TEXTURAS DE LAS VETAS: RETIRADAS, Y ESO LIBERA CAPAS.
        //
        // Aqui se cargaban ocho PNG de mineral de veta (oro, plata, carbon,
        // desecho, pirita, diamante y dos veces Piedra.png como sustituto
        // temporal del hierro). No es solo codigo que sobra: cada loadTexture
        // ocupa una CAPA del GL_TEXTURE_2D_ARRAY, que es un recurso contado
        // (MAX_CAPAS), asi que retirarlas devuelve seis capas al presupuesto.
        //
        // Los PNG siguen en el resourcepack. No se borran: no estorban, pesan
        // poco, y son justo lo que haria falta si los minerales vuelven algun
        // dia en otra forma.
        // La biznaga: costados acanalados y tapa con la roseta de espinas.
        loadTexture("Biznaga.png");
        loadTexture("Biznaga up y down.png");
        // Los tres hierros de superficie y la nieve suelta: se usan como
        // guijarros, pero la textura es de bloque (llena el cuadro entero).
        // ⚠️ Los nombres tienen que ser LOS MISMOS que pide getBlockTexture:
        // si aqui se precarga uno y alla se pide otro, la textura se carga
        // igualmente pero en pleno mesher y desde un hilo de trabajo, que es
        // justo lo que la precarga existe para evitar.
        loadTexture("Magnetita.png");
        loadTexture("Hematita.png");
        loadTexture("Siderita.png");
        // Las de los cristales de mineral que faltaban (ver Minerales.h).
        loadTexture("Limonita.png");
        loadTexture("Cristal de carbon.png");
        loadTexture("Mineral de Pirita 3D.png");
        loadTexture("Cristal.png");
        loadTexture("Quimica metal.png");
        loadTexture("Quimica cristal.png");
        loadTexture("Quimica terron.png");
        loadTexture("Quimica roca.png");
        for (int e = Mineral::COBRE; e < (int)Mineral::N_ESPECIES; ++e) loadTexture(Mineral::texturaDe((uint16_t)e));
        // El mezquite.
        loadTexture("Tronco de Mezquite.png");
        loadTexture("Tronco de Mezquite por dentro.png");
        loadTexture("Hojas de Mezquite.png");
        loadTexture("Tablones de Madera de Mezquite.png");
        loadTexture("Basalto.png");
        for (const char* arbol : { "Dalbergia", "Campeche", "Parkinsonia", "Guayacan" }) {
            loadTexture(std::string("Tronco de ") + arbol + ".png");
            loadTexture(std::string("Tronco de ") + arbol + " por dentro.png");
            loadTexture(std::string("Hojas de ") + arbol + ".png");
            loadTexture(std::string("Tablones de Madera de ") + arbol + ".png");
        }

        std::cout << "=== " << textures.size() << " texturas cargadas ===" << std::endl;

        // Cargar animación de agua
        loadWaterAnimation();
        std::cout << "=== Animación de agua inicializada ===" << std::endl;

        // El horno: la cara apagada y sus partes (lados y tapa)
        loadTexture("Horno de Barro.png");
        loadTexture("partes del horno.png");
        // Las CUATRO del horno de barro (frente, arriba, abajo y lados). Se
        // precargan porque el horno se mira de cerca y una textura que llegue
        // tarde deja la cara en blanco hasta el siguiente remallado (ver la
        // nota de texSegura).
        loadTexture("Horno de Barro.png");
        loadTexture("Horno de Barro por arriba.png");
        loadTexture("Horno de Barro por abajo.png");
        loadTexture("Horno de Barro por lados.png");

        // Cargar el fuego del horno (tira de 4 cuadros)
        loadHornoAnimation();

        // Cargar texturas de destrucción de bloques
        loadDestroyStageTextures();

        // Cargar animación de carga (los 86 cuadros del GIF, no solo el
        // primero: antes se veía congelada)
        loadTexture("Animaciones/Animacion de Carga.gif");   // respaldo
        loadCargaAnimation();
        std::cout << "=== Animación de carga inicializada ===" << std::endl;

        // La precarga EXHAUSTIVA va aparte, en precargarTodasLasCaras(): tiene
        // que llamar a getBlockTexture, que se define mas abajo en esta misma
        // clase. Se invoca justo despues de esta funcion.

        const auto t1Tex = std::chrono::steady_clock::now();
        const long long msTex = std::chrono::duration_cast<
            std::chrono::milliseconds>(t1Tex - t0Tex).count();
        std::cout << "[ARRANQUE] texturas de bloque: " << msTex << " ms ("
                  << textures.size() << " imagenes)" << std::endl;
    }


    // ========================================================================
    // ⭐ BARRIDO EXHAUSTIVO: NINGUNA TEXTURA SIN CARGAR AL ARRANCAR
    // ========================================================================
    // `loadAllBlockTextures` es una LISTA ESCRITA A MANO, y el comentario de
    // `puedeCargar` ya advertia del riesgo: "basta una textura nueva que
    // alguien olvide anadir para que el fallo aparezca meses despues, de forma
    // intermitente y solo en la maquina donde ese bloque llegue a generarse".
    //
    // Ese fallo ES el bug de "al romper un bloque desaparecen las texturas del
    // chunk durante un segundo", y el mecanismo es este:
    //
    //   1. El mallado corre en WORKERS, y ahi getBlockTexture devuelve 0 para
    //      cualquier textura que no este ya en el cache -- la barrera
    //      puedeCargar() lo impone a proposito, porque abrir un PNG y crear una
    //      textura de GL desde un hilo de trabajo cuelga el driver (es
    //      exactamente lo que paso con cargarTunaSinHuecos).
    //   2. El jugador pica un bloque y destapa una cara que nadie habia pedido
    //      todavia: el interior de la tierra, una veta, una raiz.
    //   3. texSegura marca `texturasFaltantes`, el chunk no llegaba a LISTO, el
    //      rescate lo reencolaba, y el ciclo se repetia hasta que el hilo
    //      principal cargaba esa textura por otra via. Durante ese rato el
    //      chunk parpadea.
    //
    // La solucion de fondo no es tratar mejor el 0: es que NO HAYA CEROS. Aqui
    // se recorre el enum entero pidiendo las seis caras de cada bloque, desde
    // el hilo principal y una sola vez al arrancar.
    //
    // COSTE: unos 1.100 getBlockTexture sobre texturas que en su mayoria YA
    // estan cargadas por la lista (la llamada es un find en un mapa). Las que
    // no, se cargan ahora en vez de a mitad de partida, que es lo que se busca.
    void TextureManager::precargarTodasLasCaras() {
        const size_t antes = textures.size();

        // Hasta BLOCK_TYPE_MAX, que es el centinela que ya usa
        // prewarmItemTextures para lo mismo. Los bloques COMPUESTOS (maguey,
        // agave, agua con nivel) viven en el espacio de IDs alto y resuelven su
        // textura por familia, asi que no entran aqui: sus imagenes las pide la
        // lista de loadAllBlockTextures.
        for (int id = 0; id <= BLOCK_TYPE_MAX; ++id) {
            const BlockType b = (BlockType)id;
            if (b == BLOCK_AIR) continue;
            // Las seis caras: un bloque puede usar una imagen distinta arriba,
            // abajo y a los lados (el pasto usa tres).
            for (int cara = 0; cara < 6; ++cara) {
                getBlockTexture(b, cara);
            }
        }

        // ====================================================================
        // ⭐ LAS TUNAS NO ENTRAN POR getBlockTexture, Y POR ESO ERAN INVISIBLES
        // ====================================================================
        // BUG QUE ESTO CORRIGE: las tunas no se dibujaban NUNCA. No es que
        // tardaran: el fruto simplemente no estaba.
        //
        // LA CADENA COMPLETA, QUE ATRAVIESA TRES DECISIONES CORRECTAS:
        //
        //   1. La textura de una tuna depende de su POSICION EN EL MUNDO: la
        //      variedad sale de una rejilla de 8 y la madurez de un hash de la
        //      celda (ver getTexturaTuna). Asi que NO se puede pedir con
        //      `getBlockTexture(tipo, cara)` -- le faltan las coordenadas.
        //
        //      Consecuencia: el bucle de arriba, que recorre el enum entero
        //      pidiendo las seis caras de cada bloque, NUNCA llega a la tuna.
        //
        //   2. El unico sitio que llama a getTexturaTuna es el mesher, y el
        //      mesher corre en WORKERS. Alli `puedeCargar()` es false a
        //      proposito -- abrir un PNG y crear una textura de GL desde un
        //      hilo de trabajo cuelga el driver -- asi que cargarTunaSinHuecos
        //      devuelve 0.
        //
        //   3. El mesher hace `if (texT != 0)` y, si es 0, NO EMITE NINGUNA
        //      CARA. Y como esa rama no pasa por `texSegura`, tampoco marca
        //      `texturasFaltantes`: el chunk llega a LISTO tan tranquilo, sin
        //      tunas, y nadie vuelve a pedir el remallado.
        //
        // Las tres piezas son razonables por separado. Juntas dejaban la tuna
        // en un punto ciego permanente: nadie la carga y nadie se queja.
        //
        // LA SOLUCION es la misma idea que el barrido de arriba -- que NO HAYA
        // CEROS -- aplicada a la puerta que se salta el enum. Se cargan aqui,
        // desde el hilo principal, TODAS las imagenes que getTexturaTuna puede
        // llegar a pedir. A partir de ahi el worker las encuentra en el cache y
        // `puedeCargar()` ni se consulta: el `return` del cache esta ANTES de
        // la barrera.
        //
        // Son TRES archivos para cuatro casos: el fruto sin madurar y la
        // variedad verde comparten "Tuna verde.png" (uno nace verde y
        // el otro se queda verde, pero la imagen es la misma).
        //
        // Estan enumerados a mano porque son los que el switch de
        // getTexturaTuna puede elegir; si se anade una variedad, este es el
        // sitio que hay que tocar. La marca de `texturasFaltantes` del mesher
        // es la red de seguridad para cuando alguien lo olvide.
        {
            const size_t antesTunas = textures.size();
            // La lista vive en render/TexturaTuna.h, junto a la funcion que
            // ELIGE el archivo. Tenerlas separadas es como nacio el bug: la
            // precarga cargaria unas imagenes y el mesher pediria otras.
            size_t nTunas = 0;
            const char* const* ARCHIVOS_TUNA =
                Render::archivosTunaPrecarga(nTunas);
            for (size_t i = 0; i < nTunas; ++i) {
                const char* arch = ARCHIVOS_TUNA[i];
                char ruta[224];
                snprintf(ruta, sizeof(ruta),
                         "resourcepacks/Textures/Items/%s", arch);
                // Misma llamada que hace el mesher: asi se cachea con la MISMA
                // clave ("<archivo>#macizo") y el relleno de huecos ya hecho.
                // Pedirla por loadTexture cargaria la version CON agujeros y
                // bajo otra clave, que no serviria de nada.
                cargarTunaSinHuecos(arch, gamePath(ruta));
            }
            std::cout << "=== Precarga de tunas: "
                      << (int)(textures.size() - antesTunas)
                      << " texturas ===" << std::endl;
        }

        std::cout << "=== Precarga exhaustiva: "
                  << (int)(textures.size() - antes) << " texturas nuevas, "
                  << textures.size() << " en cache ===" << std::endl;
    }


    // ========================================================================
    // TUNAS: COLOR POR PLANTA, TAMANO POR MADUREZ
    // ========================================================================
    // Un nopal real da tunas de UN color: es la variedad de la planta, no algo
    // que cambie de fruto a fruto. Por eso el color se saca de la posicion del
    // TALLO (que es la misma para toda la planta) y no de la del fruto.
    //
    // La madurez si es de cada tuna: nacen verdes y pequenas, y al crecer
    // pasan a su color final y a la textura "crecida", que es mas grande.
    // Las tres etapas se dibujan con las 6 texturas que hay:
    //
    //     tuna verde        ->  brote tierno (cualquier variedad)
    //     Tuna verde crecida->  madura, si la planta es de tuna verde
    //     Tuna roja/amarilla crecida -> madura, segun la variedad
    //
    // `wx,wz` son los del TALLO (color de la planta) y `fx,fy,fz` los del
    // fruto (madurez individual).
    GLuint TextureManager::getTexturaTuna(BlockType tipo, int fx, int fy, int fz) {
        // --- Variedad: la dice el BLOQUE, no un hash ---
        // Cada variedad es un bloque distinto, asi que al romper una tuna roja
        // el jugador recoge una tuna roja. El color no puede salir de la
        // posicion: tiene que salir del bloque, o lo que se ve y lo que se
        // recoge no coincidirian.
        const int variedad = (tipo == BLOCK_TUNA_AMARILLA) ? 1
                           : (tipo == BLOCK_TUNA_ROJA)     ? 2
                                                           : 0;

        // --- Madurez de ESTA tuna: CRECE CON EL TIEMPO ---
        // Cada fruto tiene su propia "fecha de maduracion", repartida en las
        // primeras horas de juego. Al superarla, la tuna pasa de brote verde a
        // fruto maduro con el color de su variedad.
        //
        // El reloj es `tiempoJugadoSegundos`, el mismo del sistema de vida, que
        // se guarda con el mundo: la maduracion sobrevive a salir y volver a
        // entrar, y no depende del reloj del ordenador. Y como la fecha sale
        // de la POSICION, no hace falta guardar nada por fruto: cada tuna
        // recuerda su edad sola, sin ocupar un byte en el chunk.
        unsigned hf = (unsigned)(fx * 374761393) ^ (unsigned)(fy * 668265263)
                    ^ (unsigned)(fz * 2246822519u);
        hf ^= hf >> 15; hf *= 2654435761u; hf ^= hf >> 13;

        // Un tercio nacen ya maduras, para que un mundo recien creado no salga
        // entero de frutos verdes. El resto van madurando repartidas POR IGUAL
        // a lo largo de TUNA_HORAS_MADURAR.
        //
        // El reparto tiene que ser uniforme sobre las que faltan, no sobre el
        // total: usando el hash en crudo, las que caian por debajo del umbral
        // de "ya madura" se amontonaban al final y el nopal pasaba una hora
        // sin cambiar y luego maduraba de golpe.
        constexpr float YA_MADURAS = 0.33f;
        const float r = (float)(hf % 1000u) / 1000.0f;      // 0..1
        const float horas = (float)(g_tiempoJugadoSegundos / 3600.0);

        bool madura;
        if (r < YA_MADURAS) {
            madura = true;                                   // nacio madura
        } else {
            // Se reescala 0.33..1 a 0..1 para que el plazo se cubra entero.
            const float t = (r - YA_MADURAS) / (1.0f - YA_MADURAS);
            madura = (horas >= t * TUNA_HORAS_MADURAR);
        }

        // TEXTURA COMPLETA, SIN DEFORMAR NI AGUJEROS.
        // Se usan las versiones "crecida" porque su dibujo llena mas la
        // imagen: 28% de pixeles vacios frente al 58% de las pequenas.
        //
        // Pero ese 28% seguia viendose como agujeros en la caja 3D, asi que
        // la textura pasa por cargarTunaSinHuecos(), que rellena las zonas
        // transparentes expandiendo el pixel opaco mas cercano.
        //
        // El fruto TIERNO se distingue por el color (verde), no por recortar
        // la textura: recortarla deformaria el dibujo, que es justo lo que se
        // queria evitar.
        //
        // La ELECCION del archivo vive en render/TexturaTuna.h, en la misma
        // funcion que usa la precarga para saber que subir a la GPU. Tenerlas
        // en dos sitios es como nacio el bug de las tunas invisibles: la
        // precarga cargaba unas imagenes y el mesher pedia otras.
        const char* arch = Render::archivoTuna(
            (Render::VariedadTuna)variedad, madura);
        char ruta[224];
        snprintf(ruta, sizeof(ruta), "resourcepacks/Textures/Items/%s", arch);
        return cargarTunaSinHuecos(arch, gamePath(ruta));
    }


    // ========================================================================
    // TEXTURA DE TUNA SIN ZONAS TRANSPARENTES
    // ========================================================================
    // El dibujo de la tuna es redondo sobre fondo transparente: medido, las
    // versiones "crecida" tienen un 28% de pixeles vacios y las pequenas un
    // 58%. Sobre un item plano eso esta bien -- recorta la silueta -- pero
    // sobre la caja 3D de la tuna esas esquinas se ven como AGUJEROS por los
    // que se mira a traves del fruto.
    //
    // Aqui se rellenan: cada pixel transparente toma el color del pixel
    // OPACO MAS CERCANO. Asi el fruto queda macizo sin inventar ningun color
    // -- todo sale de la propia textura -- y el dibujo del centro no se toca,
    // porque solo se rellena lo que estaba vacio.
    //
    // Se hace una sola vez al cargar y se cachea como cualquier otra textura.
    GLuint TextureManager::cargarTunaSinHuecos(const char* clave, const std::string& ruta) {
        char id[256];
        snprintf(id, sizeof(id), "%s#macizo", clave);
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(id);
            if (it != textures.end()) return it->second;
        }

        // ⭐ TERCERA PUERTA. ESTA FALTABA, Y COLGABA EL JUEGO.
        //
        // BUG QUE ESTO CORRIGE: los tres hilos de mallado se quedaban muertos
        // dentro del mesher y el mundo dejaba de dibujarse — 4 chunks LISTO de
        // 47 cargados, la cola de entrada clavada en su tope de 16 y
        // MALLA_EN_COLA=19 para siempre. Reproducido de forma determinista con
        // VOXELWORLD_BENCH en (42,79,149): el proceso no termina nunca.
        //
        // El diagnostico salio de las balizas: `dentro=3 baliza=1` con
        // `ticks` y `celdas` CONGELADOS. Congelados es el dato que lo resuelve
        // — un bucle infinito seguiria contando celdas; que no cuente significa
        // que los hilos estan BLOQUEADOS, no girando. Y `ultBloque=40`
        // (BLOCK_TUNA) señalaba donde.
        //
        // POR QUE SE ESCAPO DE LAS OTRAS DOS PUERTAS. Las demas rutas de
        // textura del mesher (getBlockTexture, getTexturaHoja,
        // getTexturaRaices, getTexturaPastoFlores...) acaban TODAS en
        // getTexture(), que ya comprueba `puedeCargar()` y devuelve 0 — el
        // valor que el mesher sabe interpretar como "aun no esta, reintenta".
        //
        // getTexturaTuna es la unica que se sale de ese camino: llama aqui
        // directamente. Y aqui se hacia stbi_load (I/O de disco), glGenTextures,
        // glTexImage2D y una escritura en el mapa `textures` — las cuatro cosas
        // desde un hilo de trabajo, sobre un contexto de OpenGL que pertenece
        // al hilo principal. Tocar GL desde otro hilo sin contexto es
        // comportamiento indefinido, y en este driver se manifiesta como un
        // bloqueo dentro del propio driver: de ahi los tres workers muertos.
        //
        // La nota de la cabecera de esta funcion decia "se hace una sola vez al
        // cargar y se cachea como cualquier otra textura". Eso era cierto
        // cuando el mallado corria en el hilo principal; dejo de serlo al
        // sacarlo a workers, y nadie volvio a mirar esta puerta.
        //
        // Devolver 0 es el contrato correcto: el mesher marca el chunk como
        // texturasFaltantes y lo reintenta, y para entonces el hilo principal
        // ya habra creado la textura por la ruta normal.
        if (!puedeCargar()) return 0;

        int w = 0, h = 0, canales = 0;
        unsigned char* px = StbVolteo::cargar(ruta.c_str(), &w, &h, &canales, STBI_rgb_alpha, true);
        if (!px) return loadTextureFromPath(ruta);   // sin cache negativa

        // Cada pixel vacio toma el color del opaco mas cercano, y la imagen
        // queda maciza. EN TIEMPO LINEAL (ver render/RellenoTextura.h): la
        // busqueda directa de antes recorria la imagen entera por cada pixel
        // vacio, y con una textura de 1286x1223 el juego se quedaba colgado
        // aqui, antes de abrir el menu. Lo que llega enorme, ademas, se reduce
        // antes a 256 px de lado: no se ve la diferencia y carga 25 veces antes.
        int wChica = w, hChica = h;
        const std::vector<unsigned char> chica =
            RellenoTextura::reducir(px, w, h, RellenoTextura::divisorPara(w, h), wChica, hChica);
        stbi_image_free(px);
        w = wChica;
        h = hChica;
        const std::vector<unsigned char> out = RellenoTextura::rellenar(chica.data(), w, h);

        while (glGetError() != GL_NO_ERROR) { /* limpiar errores ajenos */ }

        GLuint tex = 0;
        glGenTextures(1, &tex);
        if (tex == 0) return loadTextureFromPath(ruta);   // transitorio

        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, out.data());
        if (glGetError() != GL_NO_ERROR) {
            glDeleteTextures(1, &tex);
            invalidateBindCache(tex);
            return loadTextureFromPath(ruta);
        }
        // La tuna la dibuja el MESHER, asi que su textura tiene que estar en
        // el array o el chunk que la contenga cae al camino lento. Mismo
        // motivo que en loadTextureFromPath.
        registrarCapa(tex, w, h, 4, out.data());

        bool tunaConMipmaps = false;
        if (Render::pglGenerateMipmap) {
            Render::pglGenerateMipmap(GL_TEXTURE_2D);
            tunaConMipmaps = (glGetError() == GL_NO_ERROR);
        }

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        tunaConMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        if (tunaConMipmaps) aplicarAnisotropia(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        lastBoundTexture = tex;
        {
            std::unique_lock<std::shared_mutex> lock(texturasMutex);
            textures[id] = tex;
        }
        return tex;
    }


    GLuint TextureManager::getTexturaRaicesConexion(BlockType encima, int mascara, int variante) {
        // Solo hay piezas de conexion para pino y oyamel, y solo sobre pasto:
        // son las que se dibujaron. El resto usa la raiz simple de siempre.
        const char* esp = nullptr;
        switch (encima) {
            case BLOCK_WOOD:        esp = "pino";  break;
            case BLOCK_WOOD_OYAMEL: esp = "oyame"; break;
            default: return 0;
        }
        const bool pino = (encima == BLOCK_WOOD);

        char ruta[192];

        // --- RECTA: norte-sur u oeste-este ---
        // Solo existe dibujada para el pino. Para el oyamel se usa la gruesa,
        // que tambien atraviesa el bloque.
        const bool NS = (mascara & (RAIZ_N | RAIZ_S)) == (RAIZ_N | RAIZ_S);
        const bool OE = (mascara & (RAIZ_O | RAIZ_E)) == (RAIZ_O | RAIZ_E);
        if (pino && (NS || OE) && !(NS && OE)) {
            // Medido: v1=N+S(SE)  v1.1=O+E(NE)  v1.2=N+S(NO)  v1.3=O+E(SO)
            static const char* kRectaNS[2] = { "conecion de raices de pino v1",
                                               "conecion de raices de pino v1.2" };
            static const char* kRectaOE[2] = { "conecion de raices de pino v1.1",
                                               "conecion de raices de pino v1.3" };
            const char* base = NS ? kRectaNS[variante & 1] : kRectaOE[variante & 1];
            // Texturas borradas: se salta y se usa la del suelo.
            (void)base;
        }

        // --- CODO / ESQUINA: dos lados en angulo ---
        // La pieza de esquina es casi todo suelo con un trocito de raiz en el
        // vertice: sirve para doblar y para rellenar diagonales sin que se vea
        // un pegote.
        {
            const bool n = (mascara & RAIZ_N) != 0, s = (mascara & RAIZ_S) != 0;
            const bool o = (mascara & RAIZ_O) != 0, e = (mascara & RAIZ_E) != 0;
            int cuad = -1;                        // 0=NO 1=NE 2=SO 3=SE
            if (n && o && !s && !e) cuad = 0;
            else if (n && e && !s && !o) cuad = 1;
            else if (s && o && !n && !e) cuad = 2;
            else if (s && e && !n && !o) cuad = 3;
            if (cuad >= 0) {
                // Medido en las 16 texturas de esquina:
                //   pino  v1=NO v2=SO v3=SE v4=NE   (juego A)
                //   pino  v1.0=NO v1.1=SO v1.2=SE v1.3=NE (juego B)
                //   oyame v1=NO v2=SO v3=SE v4=NE   (juego A)
                //   oyame 1.2=NO 1.3=SO 1.4=SE 1.1=NE (juego B)
                static const char* kPinoA[4] = { "esquina de raices de pino v1",
                                                 "esquina de raices de pino v4",
                                                 "esquina de raices de pino v2",
                                                 "esquina de raices de pino v3" };
                static const char* kPinoB[4] = { "esquina de raices depino v1.0",
                                                 "esquina de raices depino v1.3",
                                                 "esquina de raices depino v1.1",
                                                 "esquina de raices depino v1.2" };
                static const char* kOyaA[4]  = { "esquina de raices de oyame v1",
                                                 "esquina de raices de oyame v4",
                                                 "esquina de raices de oyame v2",
                                                 "esquina de raices de oyame v3" };
                static const char* kOyaB[4]  = { "esquina de oyame 1.2",
                                                 "esquina de oyame 1.1",
                                                 "esquina de oyame 1.3",
                                                 "esquina de oyame 1.4" };
                const char* const* juego = pino ? ((variante & 1) ? kPinoB : kPinoA)
                                                : ((variante & 1) ? kOyaB  : kOyaA);
                snprintf(ruta, sizeof(ruta), "%s.png", juego[cuad]);   // carpeta borrada
                const GLuint t = getTexture(ruta);
                if (t) return t;
            }
        }

        // --- GRUESA: tramo ancho, para el bloque pegado al tronco ---
        // Su borde lleno (16 px) marca por donde empalma. Se elige el lado
        // "principal": el primero de la mascara.
        {
            int lado = -1;                        // 0=N 1=S 2=O 3=E
            if (mascara & RAIZ_N) lado = 0;
            else if (mascara & RAIZ_S) lado = 1;
            else if (mascara & RAIZ_O) lado = 2;
            else if (mascara & RAIZ_E) lado = 3;
            if (lado >= 0) {
                // Medido, borde lleno por familia (indice = N,S,O,E):
                //   pino 2.*  : 2.3=N 2.1=S 2.4=O 2.2=E
                //   oyame 1.* : 1.4=N 1.2=S 1.1=O 1.3=E
                // Las familias 3.* (pino) y 2.* (oyame) son mas ramificadas y
                // no tienen un borde lleno claro: se usan como segundo juego.
                static const char* kPinoA[4] = { "coneccion de raices de pino 2.3",
                                                 "coneccion de raices de pino 2.1",
                                                 "coneccion de raices de pino 2.4",
                                                 "coneccion de raices de pino 2.2" };
                static const char* kPinoB[4] = { "coneccion de raices de pino 3.1",
                                                 "coneccion de raices de pino 3.2",
                                                 "coneccion de raices de pino 3.3",
                                                 "coneccion de raices de pino 3.4" };
                static const char* kOyaA[4]  = { "coneccion de oyame 1.4",
                                                 "coneccion de oyame 1.2",
                                                 "coneccion de oyame 1.1",
                                                 "coneccion de oyame 1.3" };
                static const char* kOyaB[4]  = { "coneccion de oyame 2.1",
                                                 "coneccion de oyame 2.2",
                                                 "coneccion de oyame 2.3",
                                                 "coneccion de oyame 2.4" };
                const char* const* juego = pino ? ((variante & 1) ? kPinoB : kPinoA)
                                                : ((variante & 1) ? kOyaB  : kOyaA);
                snprintf(ruta, sizeof(ruta), "%s.png", juego[lado]);   // carpeta borrada
                const GLuint t = getTexture(ruta);
                if (t) return t;
            }
        }

        (void)esp;
        return 0;
    }


    GLuint TextureManager::getTexturaRaices(BlockType suelo, BlockType encima, int wx, int wz,
                            int dirTronco) {
        // Solo la cara SUPERIOR del suelo lleva raices.
        const char* base = nullptr;

        // Las 4 variantes son rotaciones, pero NO todas las familias giran en
        // el mismo sentido: se midio que "Encino en tierra" y "Arena con
        // raices de nopal" van al reves que las otras seis. `invertida` marca
        // esas dos para que la tabla de direcciones siga saliendo bien.
        bool invertida = false;

        switch (encima) {
            case BLOCK_WOOD:            // pino
                if (suelo == BLOCK_GRASS) base = "Pasto con raices de Pino v";
                else if (suelo == BLOCK_DIRT) base = "Raices de Pino en Tierra v";
                break;
            case BLOCK_WOOD_ENCINO:
                if (suelo == BLOCK_GRASS) base = "Raices de Encino en pasto v";
                else if (suelo == BLOCK_DIRT) {
                    base = "Raices de Encino en tierra v";
                    invertida = true;   // esta familia gira al reves
                }
                break;
            case BLOCK_WOOD_OYAMEL:
                if (suelo == BLOCK_GRASS) base = "Raices de Oyame en pasto v";
                else if (suelo == BLOCK_DIRT) base = "Raices de Oyame en tierra v";
                break;
            case BLOCK_NOPAL_BASE_PASTO:
            case BLOCK_NOPAL_BASE_TIERRA:
            case BLOCK_NOPAL_BASE_ARENA:
            case BLOCK_NOPAL_BASE_T_ARCILLA:
            case BLOCK_NOPAL_BASE_A_ARCILLA:
                if (suelo == BLOCK_GRASS) base = "Pasto con raices de nopal v";
                else if (suelo == BLOCK_SAND) {
                    base = "Arena con raices de nopal v";
                    invertida = true;   // esta familia gira al reves
                }
                // No hay textura de nopal en TIERRA ni en las arcillas. Se usa
                // la de arena, que es el suelo mas parecido visualmente y
                // evita que un nopal en tierra se quede sin raices.
                else if (suelo == BLOCK_DIRT || suelo == BLOCK_CLAY_DIRT ||
                         suelo == BLOCK_CLAY_SAND) {
                    base = "Arena con raices de nopal v";
                    invertida = true;
                }
                break;
            default:
                break;
        }
        if (!base) return 0;

        // ------------------------------------------------------------------
        // ELEGIR LA VARIANTE QUE MIRA AL TRONCO
        // ------------------------------------------------------------------
        // Medido rotando las imagenes pixel a pixel, el lado por el que la
        // raiz ENTRA en cada variante es:
        //
        //     familia normal :  v1=N  v2=O  v3=S  v4=E
        //     familia inversa:  v1=N  v2=E  v3=S  v4=O
        //
        // Se elige la variante cuyo lado denso apunta al arbol, para que la
        // raiz nazca del tronco y empalme con la del bloque de al lado.
        int v;
        if (dirTronco < 0) {
            // El tronco esta justo ENCIMA: no hay un lado preferente, la raiz
            // rodea al arbol por igual. Aqui si conviene variar por posicion,
            // para que dos arboles vecinos no se vean calcados.
            unsigned h = (unsigned)(wx * 73856093) ^ (unsigned)(wz * 19349663);
            h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
            v = 1 + (int)(h % 4u);
        } else {
            //                      norte sur oeste este
            static const int kNormal[4]  = { 1,  3,  2,  4 };
            static const int kInversa[4] = { 1,  3,  4,  2 };
            v = invertida ? kInversa[dirTronco] : kNormal[dirTronco];
        }

        char ruta[192];
        // ⭐ DESACTIVADO: las texturas de raiz vivian en "Variantes
        // vegetales", que se borro. Sin archivo, getTexture devuelve 0 y el
        // bloque se pinta con basura. Devolviendo 0 aqui, quien llama usa la
        // textura normal del suelo y no se ve nada raro.
        (void)base; (void)v;
        return 0;
    }


    GLuint TextureManager::getBlockTexture(BlockType type, int face) {
    type = plantaSeca(type);
        // Una pieza de la mesa de refineria lleva la textura de su material.
        if (Formas::esPieza(type)) type = Formas::materialBloque(type);
        // face: 0=top, 1=bottom, 2=north, 3=south, 4=east, 5=west

        // ⭐ NIVELES: un bloque parcial usa la MISMA textura que el entero.
        // No hay textura nueva ni recorte: lo que cambia es la geometria, y
        // las UV se ajustan al alto real del bloque para que el dibujo no se
        // estire (ver el mesher).
        if (esNivelParcial(type)) type = bloqueBaseDe(type);

        // ⭐ CELDA MIXTA: aqui se responde con la textura de su capa de
        // ABAJO. Es el valor por defecto sensato para quien pida "la textura
        // de esta celda" sin saber que son dos (la niebla, el minimapa, las
        // particulas al picar...).
        //
        // El mesher NO pasa por aqui con el ID mixto: pide la textura de cada
        // capa por separado, con su material ya resuelto. Pero este metodo lo
        // llama medio motor, y sin esta linea un ID mixto caeria al default
        // del switch y saldria una textura equivocada o ninguna.
        if (esCeldaDeCapas(type)) type = materialAbajo(type);

        // ⭐ EL AGUA CON NIVEL
        //
        // Usa la MISMA textura que el agua de siempre: lo que cambia con el
        // nivel es la geometria (lo alto que llega), no el dibujo. Asi el
        // agua a medias y la llena se ven del mismo material, que es lo
        // correcto -- media celda de agua no es otro liquido.
        //
        // Va aqui arriba por lo mismo que la biznaga: su ID vive fuera del
        // enum y no puede ser un `case` del switch.
        if (Compuesto::Agua::esAgua(type)) {
            type = BLOCK_WATER;
        }
        // ⭐ LOS BLOQUES DE LA QUIMICA: una de cuatro texturas grises, que el
        // mesher tine con el color del compuesto (ver Quimica::colorDe).
        if (Quimica::enRango(type)) return getTexture(Quimica::texturaDeBloque(type));

        // ⭐ LA TIERRA MOJADA usa la textura de la tierra SECA.
        //
        // No hay archivo de textura para el suelo empapado, y no hace falta:
        // lo que distingue a la tierra mojada de verdad es que se ve mas
        // OSCURA, no que tenga otro dibujo. Ese oscurecido se aplica en el
        // mesher (ver el tinte de humedad), asi que aqui basta con devolver
        // la textura del bloque del que viene.
        //
        // Sin esta linea los tres bloques mojados caerian al `default` del
        // switch y saldrian con textura de PIEDRA -- el mismo bug que tuvo la
        // biznaga.
        if (estaMojado(type)) type = versionSeca(type);

        // ⭐ LA BIZNAGA
        //
        // Va ANTES del switch porque su ID vive fuera del enum (es un bloque
        // compuesto, con su estado dentro del numero), asi que no puede ser
        // un `case`.
        //
        // Dos texturas: los costados acanalados y la tapa vista desde arriba,
        // que es donde se ve la roseta de espinas.
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) == Compuesto::FAM_BIZNAGA) {
            if (face == 0 || face == 1)
                return getTexture("Biznaga up y down.png");
            return getTexture("Biznaga.png");
        }

        // ⭐ NINGUN COMPUESTO PUEDE ACABAR SIENDO PIEDRA
        //
        // El `default` de este switch devuelve Piedra.png, y para un bloque
        // del enum es un fallback razonable. Para un COMPUESTO no lo es: su
        // ID esta cientos de miles por encima del enum, asi que si su familia
        // no tiene caso arriba, cae al default y la planta entera se dibuja
        // con textura de roca.
        //
        // Eso es lo que paso con la biznaga: se generaba en el desierto y
        // salia como parches grises de piedra sobre el terreno. Un fallback
        // de PLANTA deja el fallo a la vista como una planta rara, no como
        // terreno corrupto, y no vuelve a confundirse con un bug del mundo.
        // ⭐ EL MAGUEY: SUS TEXTURAS PROPIAS
        //
        // El mesher pide la textura de CADA PARTE por separado (la hoja, la
        // espina, el cajete), asi que normalmente no llega aqui con el ID del
        // compuesto. Pero medio motor si lo hace -- las particulas al romper,
        // la niebla, el icono del inventario -- y sin esta rama caia al
        // fallback de abajo.
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) == Compuesto::FAM_MAGUEY) {
            return getTexture("Penca de Maguey.png");
        }

        // ⭐ EL AGAVE TEQUILANA AZUL
        //
        // Misma red que el maguey: el mesher pide cada parte por separado
        // (penca, punta, piña, quiote), pero medio motor -- particulas al
        // romper, niebla, icono del inventario -- llega aqui con el ID del
        // compuesto entero. La textura que se devuelve depende de la FASE,
        // porque una planta jimada ya no tiene hojas azules que mostrar.
        // El espadin entero (particulas, icono): su hoja.
        if (Compuesto::MagueyEspadin::esEspadin(type))
            return getTexture("Maguey Espadin.png");
        // Los cinco de despues (potatorum y los de tronco): la hoja de su tabla.
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) >= Compuesto::FAM_AGAVE_POTATORUM &&
            Compuesto::familiaDe(type) <= Compuesto::FAM_MAGUEY_SISAL)
            return getBlockTexture(Compuesto::AgaveRigido::formaDe(Compuesto::familiaDe(type)).penca, face);
        // El fourcroydes y el americana: igual, la hoja de su tabla.
        if (Compuesto::esCompuesto(type) &&
            (Compuesto::familiaDe(type) == Compuesto::FAM_AGAVE_FOURCROYDES ||
             Compuesto::familiaDe(type) == Compuesto::FAM_AGAVE_AMERICANA ||
             Compuesto::familiaDe(type) == Compuesto::FAM_MAGUEY_TOBAZICHE))
            return getBlockTexture(Compuesto::AgaveRigido::formaDe(Compuesto::familiaDe(type)).penca, face);
        // Las flores: la imagen de la planta entera, la misma del item.
        if (Compuesto::Flor::esFlor(type))
            return getBlockTexture(itemDeFlor((int)Compuesto::Flor::especieDe(type)), face);
        // Un cristal de mineral: la roca de su especie. (Un modelo traido de
        // Magnific lleva el color en cada cara y usa la textura clara comun.)
        if (Mineral::esCristal(type)) {
            const int esp = (int)Mineral::especieDe(type);
            if (CristalModelo::DE_MAGNIFIC[Mineral::modeloDe((uint16_t)esp)]) return getTexture("Cristal.png");
            return getTexture(Mineral::texturaDe((uint16_t)esp));
        }
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) == Compuesto::FAM_AGAVE_ALBOMARGINATA)
            return getTexture("Agave albomarginata penca.png");
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) == Compuesto::FAM_MAGUEY_SALMIANA)
            return getTexture("Maguey de salmiana.png");
        if (Compuesto::esCompuesto(type) &&
            Compuesto::familiaDe(type) == Compuesto::FAM_AGAVE_AZUL) {
            namespace A = Compuesto::AgaveAzul;
            switch (A::faseDe(type)) {
                case A::PINA:
                    return getTexture("Penca de Maguey.png");
                case A::QUIOTE_F:
                    return getTexture("Maguey de Tequilana azulado.png");
                default:
                    return getTexture("Maguey de Tequilana azulado.png");
            }
        }

        // ⭐ NINGUN COMPUESTO PUEDE ACABAR SIENDO PIEDRA
        //
        // Red de seguridad para las familias que aun no tienen caso propio.
        // El `default` del switch devuelve Piedra.png, que para un bloque del
        // enum es razonable pero para una PLANTA no: se dibujaria como roca y
        // parece terreno corrupto, no un fallo de textura.
        if (Compuesto::esCompuesto(type)) {
            // El NOPAL tiene su propia penca. Sin esta rama caia en la red de
            // seguridad de abajo y la mata entera se dibujaba con la textura
            // del maguey: verde, si, pero de otra planta.
            // La MATA compuesta es volumen igual que el cladodio suelto, asi
            // que le toca la misma piel teselable. Ver la nota larga en
            // BLOCK_NOPAL_CLADODIO.
            if (Compuesto::familiaDe(type) == Compuesto::FAM_NOPAL)
                return getTexture("Tallo de Nopal de Castilla.png");
            return getTexture("Penca de Maguey.png");
        }

        switch (type) {
            // ⭐ EL HORNO PREHISPÁNICO
            //
            // Apagado y encendido son dos bloques distintos (el motor no
            // guarda metadatos por celda: el estado ES el ID). Comparten la
            // tapa y los lados; lo que cambia es la BOCA, que es la cara
            // norte: apagada la de siempre, encendida el fuego animado.
            //
            // getCurrentHornoFrame() devuelve el cuadro que toca ahora, así
            // que el mesher recoge la textura del momento en que malla. Como
            // el bloque se remalla al cambiar de cuadro (ver el tick del
            // horno), el fuego se ve moverse.
            // ⭐ EL MAGUEY MADURO
            //
            // La punta gruesa, el tocon ya capado y el aguamiel que se junta
            // dentro. El hueco usa la textura del maguey por dentro, que es
            // justo lo que se ve al cortar la punta.
            //
            // ⚠️ 2026-12-13: "Puntas de Maguey.png", "Maguei por dentro.png",
            // "Aguamiel en el maguei.gif", "Agave abisaii punta.png", "punta de
            // Maguey de Tequilana azul.png" y "Tallo de Maguey en Pasto/arena.png"
            // eran texturas viejas de 16x16 que se borraron al pasar al pack HD
            // (octubre-noviembre), y el codigo las seguia pidiendo: esos bloques e
            // items salian con la textura de reserva. Ahora usan la HD mas
            // parecida (la hoja de su especie, el tallo de nopal en pasto/arena,
            // el agua animada). Cuando haya arte propio, basta cambiar el nombre.
            case BLOCK_MAGUEY_PUNTA:
                return getTexture("Penca de Maguey.png");
            case BLOCK_MAGUEY_HUECO:
                return getTexture("Penca de Maguey.png");
            case BLOCK_AGUAMIEL:
                return getTexture("Agua.gif");

            // ⭐ LAS PIEZAS DEL AGAVE TEQUILANA AZUL
            //
            // La penca y la punta tienen textura PROPIA: son las dos que
            // definen la especie (el azul plateado de la cera y la espina
            // terminal oscura).
            case BLOCK_AGAVE_AZUL_PENCA:
            // La penca suelta, ya cortada, usa la misma imagen: es la misma
            // hoja azul plateada, solo que en la mano en vez de en la planta.
            case BLOCK_PENCA_AGAVE_AZUL:
                return getTexture("Maguey de Tequilana azulado.png");
            case BLOCK_AGAVE_AZUL_PUNTA:
                return getTexture("Maguey de Tequilana azulado.png");

            // ⚠️ LAS TRES DE ABAJO AUN NO TIENEN TEXTURA PROPIA.
            //
            // Se reutiliza la mas parecida de las que ya hay, para que la
            // planta se vea entera desde el primer momento en vez de salir
            // con el fallback. Cuando existan sus PNG, basta cambiar el
            // nombre aqui: el modelo 3D no cambia.
            //
            //   PIÑA   -> "Penca de Maguey.png" es justo el corte del
            //             tallo central: fibroso y claro, que es como se ve
            //             la piña recien jimada.
            //   QUIOTE -> el tallo comparte la cera azulada de la planta.
            //   FLOR   -> el amarillo aun no existe en el pack; se usa la
            //             hoja de encino como marcador visible.
            case BLOCK_AGAVE_AZUL_PINA:
                return getTexture("Penca de Maguey.png");
            case BLOCK_AGAVE_AZUL_QUIOTE:
                return getTexture("Maguey de Tequilana azulado.png");
            case BLOCK_AGAVE_AZUL_FLOR:
                return getTexture("Hojas de encino.png");

            // ⭐ LAS DOS PIEZAS DEL AGAVE ABISAII
            //
            // Mismo reparto que el tequilana: la hoja lleva una imagen y la
            // espina otra. No es un capricho de organizacion -- es lo que
            // permite que el mesher cambie de textura a mitad de la hoja
            // escribiendo en otro vector, sin tocar UVs.
            case BLOCK_AGAVE_ABISAII_PENCA:
                return getTexture("Agave abisaii penca.png");
            case BLOCK_AGAVE_ABISAII_PUNTA:
                return getTexture("Agave abisaii penca.png");

            // El maguey espadin: la cara de la hoja y su espina.
            case BLOCK_MAGUEY_ESPADIN_PENCA:
                return getTexture("Maguey Espadin.png");
            case BLOCK_AGAVE_POTATORUM_PENCA:   return getTexture("Agave potatorum.png");
            case BLOCK_AGAVE_KARWINSKII_PENCA:  return getTexture("Agave karwinskii.png");
            case BLOCK_MAGUEY_MADRECUIXE_PENCA: return getTexture("Agave Madrecuixe.png");
            case BLOCK_MAGUEY_CUISHE_PENCA:     return getTexture("Agave Cuishe.png");
            case BLOCK_MAGUEY_CIRIAL_PENCA:     return getTexture("Agave Cirial.png");
            case BLOCK_MAGUEY_SISAL_PENCA:      return getTexture("maguey sisal.png");
            case BLOCK_AGAVE_FOURCROYDES_PENCA: return getTexture("Agave fourcroydes.png");
            case BLOCK_AGAVE_AMERICANA_PENCA:   return getTexture("Agave Americana.png");
            case BLOCK_MAGUEY_TOBAZICHE_PENCA:  return getTexture("Agave Tobaziche.png");
            case BLOCK_FLOR_CEMPASUCHIL:        return getTexture("../Items/Cempasuchil.png");
            case BLOCK_FLOR_NOCHEBUENA:         return getTexture("../Items/Nochebuena.png");
            case BLOCK_FLOR_COSMOS:             return getTexture("../Items/Cosmos.png");
            case BLOCK_FLOR_DALIA:              return getTexture("../Items/Dalia.png");
            case BLOCK_AGAVE_ALBOMARGINATA_PENCA:
                return getTexture("Agave albomarginata penca.png");
            case BLOCK_MAGUEY_SALMIANA_PENCA:
                return getTexture("Maguey de salmiana.png");
            case BLOCK_MAGUEY_ESPADIN_PUNTA:
                return getTexture("Maguey Espadin.png");   // la espina sale de la misma foto

            // ⭐ TECHO DE HOJAS: entramado de ramas con follaje.
            // Teselable y 100% opaca, asi que no necesita recorte por alfa.
            // Las DOS orientaciones comparten textura: es el mismo material,
            // solo cambia de donde crece dentro de la celda.
            case BLOCK_TECHO_HOJAS:
            case BLOCK_TECHO_SUELO:
                return getTexture("Techo de Hojas.png");

            case BLOCK_NOPAL_SECO:
                return getTexture("Penca de nopal de castilla seco sin espinas.png");

            // ================================================================
            // ⭐ EL HORNO DE BARRO: UNA TEXTURA POR CARA
            // ================================================================
            // El resourcepack trae SIETE imagenes dedicadas al horno --arriba,
            // abajo, costados, boca-- y el motor no pedia ninguna: usaba dos
            // genericas ("partes del horno" para cinco caras y "Horno
            // preispanico" para la boca), asi que la tapa y el suelo se veian
            // con la misma imagen que los lados.
            //
            // Aqui se conectan las que YA ESTAN EN DISCO. Cada cara recibe la
            // suya, que es para lo que se dibujaron:
            //
            //   cara 0  arriba     la boca de carga, vista cenital
            //   cara 1  abajo      la base que toca el suelo
            //   cara 2  frente     donde va el fuego cuando esta encendido
            //   3..5    costados   el barro liso
            // La mesa de refineria: el tablero de trabajo arriba, la base de
            // piedra abajo y el armazon de madera y piedra en los cuatro lados.
            case BLOCK_MESA_REFINERIA:
                if (face == 0) return getTexture("mesa de refineria arriba.png");
                if (face == 1) return getTexture("mesa de refineria de abajo.png");
                return getTexture("mesa de refineria de lado.png");

            // ⭐ LA BOCA VA EN LA CARA HACIA LA QUE MIRA ESTE HORNO (caraDeLaBoca):
            // la que daba al jugador cuando lo coloco. PEDIDO: "que se vea la
            // textura [de la boca] en la cara que siempre mira al jugador al
            // colocar, como en minecraft".
            case BLOCK_HORNO:
            case BLOCK_HORNO_ESTE: case BLOCK_HORNO_SUR: case BLOCK_HORNO_OESTE:
                if (face == 0) return getTexture("Horno de Barro por arriba.png");
                if (face == 1) return getTexture("Horno de Barro por abajo.png");
                if (face == caraDeLaBoca(type)) return getTexture("Horno de Barro.png");
                return getTexture("Horno de Barro por lados.png");

            case BLOCK_HORNO_ENCENDIDO_ESTE: case BLOCK_HORNO_ENCENDIDO_SUR: case BLOCK_HORNO_ENCENDIDO_OESTE:
            case BLOCK_HORNO_ENCENDIDO:
                // Mismo reparto, salvo la BOCA: ahi va el cuadro de la
                // animacion del fuego que toque ahora. Es lo que hace que se
                // vea arder, y por eso no se cachea.
                if (face == 0) return getTexture("Horno de Barro por arriba.png");
                if (face == 1) return getTexture("Horno de Barro por abajo.png");
                if (face == caraDeLaBoca(type)) return getCurrentHornoFrame();
                return getTexture("Horno de Barro por lados.png");

            case BLOCK_GRASS:
            // ⭐ CON EL CESPED 3D, sus caras son la FOTO de las fibras (Cesped::
            // hornearArriba \/ hornearCostado), no los PNG de pasto. PEDIDO: "que
            // la textura de [...] ya no se vean y se remplazen por el pasto 3D".
            if (face != 1 && g_cespedActivo.load()) {
                const GLuint t = getTexture(face == 0 ? Cesped::NOMBRE_ARRIBA : Cesped::NOMBRE_COSTADO);
                if (t) return t;
            }
                if (face == 0) return getTexture("Bloque de Pasto UP.png"); // Top
                else if (face == 1) return getTexture("Bloque de Tierra.png");         // Bottom
                else return getTexture("Bloque de pasto.png");               // Sides

            case BLOCK_DIRT:
                return getTexture("Bloque de Tierra.png");

            case BLOCK_STONE:
                return getTexture("Piedra.png");

            case BLOCK_SAND:
                return getTexture("Arena.png");

            // Los palos caidos (SueltoEnSuelo.h): corteza de pino en todas sus
            // caras; los cantos se reparten la imagen en trozos de 3x3.
            case BLOCK_PALOS_SUELO:
                return getTexture("Tronco de Pino corteza.png");

            case BLOCK_WOOD:
                // Tronco: anillos en top/bottom, corteza en sides
                if (face == 0 || face == 1) return getTexture("Tronco de Pino por dentro.png"); // Top/Bottom
                else return getTexture("Tronco de Pino corteza.png");                                   // Sides

            case BLOCK_WOOD_ENCINO:
                if (face == 0 || face == 1) return getTexture("Tronco de Encino por dentro.png");
                else return getTexture("Troco de Encino Corteza.png");

            case BLOCK_WOOD_OYAMEL:
                if (face == 0 || face == 1) return getTexture("Tronco de oyame por dentro.png");
                else return getTexture("Tronco de Oyame Corteza.png");

            case BLOCK_LEAVES_ENCINO:
                return getTexture("Hojas de encino.png");

            case BLOCK_LEAVES_OYAMEL:
                return getTexture("Hojas de Oyame.png");

            // ⭐ EL OCOTE (Pinus montezumae)
            //
            // A diferencia de las otras especies, su corte tiene ID PROPIO
            // (BLOCK_WOOD_OCOTE_DENTRO) en vez de resolverse por la cara. Eso
            // permite que el generador lo coloque donde toca -- el tocon que
            // queda al talar, por ejemplo -- en vez de depender de que se mire
            // el tronco desde arriba.
            //
            // Aun asi el tronco entero sigue mostrando el corte por arriba y
            // por abajo, como las demas: es lo que hace que una columna de
            // troncos se lea como un arbol y no como un poste.
            case BLOCK_WOOD_OCOTE:
                if (face == 0 || face == 1)
                    return getTexture("tronco de Ocote Blanco por dentro.png");
                else
                    return getTexture("Tronco de Pinus montezumae corteza.png");

            case BLOCK_WOOD_OCOTE_DENTRO:
                // El corte visto por todas sus caras: la madera resinosa.
                return getTexture("tronco de Ocote Blanco por dentro.png");

            // ================================================================
            // ⭐ LAS ACICULAS DEL OCOTE BLANCO: DOS TEXTURAS, UNA POR CARA
            // ================================================================
            // Una copa de pino vista DESDE ARRIBA no se parece a la misma copa
            // vista de lado: arriba se ven los manojos de aciculas apuntando
            // al cielo, de lado se ve la masa del follaje.
            //
            //   cara 0 (arriba, el "polo norte")  -> "hojas up.png"
            //   los cuatro lados                   -> "hojas.png"
            //   cara 1 (abajo, el "polo sur")      -> NO SE DIBUJA
            //
            // ⚠️ LA CARA DE ABAJO SE SUPRIME EN EL MESHER, NO AQUI.
            //
            // Aqui se devuelve la textura de los lados por si algun camino del
            // motor la pide de todos modos: devolver 0 haria que el mesher
            // marcara el chunk como "le falta una textura" y lo reintentara
            // sin fin, 60 veces por segundo, para siempre.
            //
            // Es la misma regla que ya sigue el ocote chino.
            // ⭐ UNA SOLA TEXTURA, SIN CARA DE ARRIBA.
            //
            // Antes habia una textura distinta para la cara superior. Ya no
            // tiene sentido: las aciculas dejaron de ser un cubo y pasaron a
            // ser MECHONES sueltos (ver AciculaOcote.h), que no tienen "cara
            // de arriba" -- son sprites orientados en todas direcciones y
            // todos usan la misma imagen.
            //
            // Ademas ese archivo ya no esta en disco, y pedirlo devolvia 0:
            // el mesher lo lee como "textura aun no cargada", marca el chunk
            // para reintentar y lo remalla 60 veces por segundo para siempre.
            case BLOCK_LEAVES_OCOTE:
            case BLOCK_LEAVES_OCOTE_RAMA:
                return getTexture("Pinus montezumae hojas.png");

            // ================================================================
            // ⭐ EL OCOTE CHINO (Pinus leiophylla)
            // ================================================================
            // El tronco muestra el CORTE por arriba y por abajo, y la corteza
            // por los cuatro lados. Es la misma regla que el ocote blanco: lo
            // que hace que una columna de troncos se lea como un arbol y no
            // como un poste.
            case BLOCK_WOOD_OCOTE_CHINO:
                if (face == 0 || face == 1)
                    return getTexture("tronco de Ocote chino por dentro.png");
                else
                    return getTexture("Tronco de Ocote chino corteza.png");

            case BLOCK_WOOD_OCOTE_CHINO_DENTRO:
                // El corte visto por todas sus caras.
                return getTexture("tronco de Ocote chino por dentro.png");

            // ================================================================
            // ⭐ LAS HOJAS: ARRIBA SI, ABAJO NADA
            // ================================================================
            // La copa se ve desde arriba como una masa de acicula apretada
            // ("Hojas de ocote chino up.png") y desde los lados como el
            // follaje suelto, con huecos entre manojos.
            //
            // Y por DEBAJO no se dibuja nada: mirando hacia arriba desde el
            // pie del arbol se ve el INTERIOR de la copa -- el ramaje entre
            // las hojas -- en vez de un techo liso. Es lo que se pidio, y
            // ademas es lo que se ve de verdad bajo un pino.
            //
            // La cara de abajo se suprime en el mesher (ver shouldRenderFace);
            // aqui se devuelve la textura de los lados por si algun camino
            // del motor la pide de todos modos: devolver 0 haria que el
            // mesher marcara el chunk para reintentar sin fin.
            // Mismo caso que el ocote blanco: una sola textura. Los mechones
            // no tienen cara de arriba, y el archivo "up" ya no esta en disco.
            case BLOCK_LEAVES_OCOTE_CHINO:
            case BLOCK_LEAVES_OCOTE_CHINO_RAMA:
                return getTexture("Hojas de ocote chino.png");

            // ================================================================
            // ⭐ LOS CUATRO PINOS NUEVOS
            // ================================================================
            // Todos siguen la MISMA regla que los dos ocotes:
            //
            //   caras 0 y 1 (arriba y abajo)  el corte, con sus anillos
            //   los cuatro lados              la corteza
            //
            // Es lo que hace que una columna de troncos se lea como un arbol
            // y no como un poste: al talar uno se ve el corte, y en pie se ve
            // la corteza.
            //
            // El bloque …_DENTRO devuelve el corte por las SEIS caras: es la
            // madera ya labrada, el tocon que queda al talar.

            // --- PARKINSONIA (palo verde), GUAYACAN y BASALTO ---
            case BLOCK_WOOD_PARKINSONIA:
                return getTexture(face == 0 || face == 1 ? "Tronco de Parkinsonia por dentro.png" : "Tronco de Parkinsonia.png");
            case BLOCK_WOOD_PARKINSONIA_DENTRO:
                return getTexture("Tronco de Parkinsonia por dentro.png");
            case BLOCK_LEAVES_PARKINSONIA:
                return getTexture("Hojas de Parkinsonia.png");
            case BLOCK_PLANKS_PARKINSONIA:
                return getTexture("Tablones de Madera de Parkinsonia.png");
            case BLOCK_WOOD_GUAYACAN:
                return getTexture(face == 0 || face == 1 ? "Tronco de Guayacan por dentro.png" : "Tronco de Guayacan.png");
            case BLOCK_WOOD_GUAYACAN_DENTRO:
                return getTexture("Tronco de Guayacan por dentro.png");
            case BLOCK_LEAVES_GUAYACAN:
                return getTexture("Hojas de Guayacan.png");
            case BLOCK_PLANKS_GUAYACAN:
                return getTexture("Tablones de Madera de Guayacan.png");
            case BLOCK_BASALTO:
                return getTexture("Basalto.png");

            // --- DALBERGIA (granadillo) y CAMPECHE (palo de tinte) ---
            case BLOCK_WOOD_DALBERGIA:
                return getTexture(face == 0 || face == 1 ? "Tronco de Dalbergia por dentro.png" : "Tronco de Dalbergia.png");
            case BLOCK_WOOD_DALBERGIA_DENTRO:
                return getTexture("Tronco de Dalbergia por dentro.png");
            case BLOCK_LEAVES_DALBERGIA:
                return getTexture("Hojas de Dalbergia.png");
            case BLOCK_PLANKS_DALBERGIA:
                return getTexture("Tablones de Madera de Dalbergia.png");
            case BLOCK_WOOD_CAMPECHE:
                return getTexture(face == 0 || face == 1 ? "Tronco de Campeche por dentro.png" : "Tronco de Campeche.png");
            case BLOCK_WOOD_CAMPECHE_DENTRO:
                return getTexture("Tronco de Campeche por dentro.png");
            case BLOCK_LEAVES_CAMPECHE:
                return getTexture("Hojas de Campeche.png");
            case BLOCK_PLANKS_CAMPECHE:
                return getTexture("Tablones de Madera de Campeche.png");
            case BLOCK_PLANKS_MEZQUITE:
                return getTexture("Tablones de Madera de Mezquite.png");

            // --- MEZQUITE (Prosopis) ---
            case BLOCK_WOOD_MEZQUITE:
                if (face == 0 || face == 1)
                    return getTexture("Tronco de Mezquite por dentro.png");
                else
                    return getTexture("Tronco de Mezquite.png");
            case BLOCK_WOOD_MEZQUITE_DENTRO:
                return getTexture("Tronco de Mezquite por dentro.png");
            case BLOCK_LEAVES_MEZQUITE:
                return getTexture("Hojas de Mezquite.png");

            // --- PINO PATULA (Pinus patula) ---
            case BLOCK_WOOD_PATULA:
                if (face == 0 || face == 1)
                    return getTexture("Tronco de Pino patula por dentro.png");
                else
                    return getTexture("Tronco de Pino patula.png");

            case BLOCK_WOOD_PATULA_DENTRO:
                return getTexture("Tronco de Pino patula por dentro.png");

            // ⚠️ LA ACICULA DEL PATULA ES LA DEL PSEUDOSTROBUS, A PROPOSITO.
            //
            // No hay "Hojas de Pino patula.png" en disco. Las dos especies
            // son pinos de acicula LARGA Y COLGANTE del mismo subgenero, asi
            // que comparten imagen hasta que exista la propia. Pedir un
            // archivo que no esta devolveria 0, y el mesher lee ese 0 como
            // "textura aun no cargada": marcaria el chunk para reintentar y lo
            // remallaria 60 veces por segundo, para siempre.
            //
            // Cambiarlo el dia que exista la textura es esta linea y nada mas.
            case BLOCK_LEAVES_PATULA:
                return getTexture("Hojas de Pseudostrobus.png");

            case BLOCK_PLANKS_PATULA:
                return getTexture("Tablones de Madera de Pino patula.png");

            // --- PIÑONERO MEXICANO (Pinus cembroides) ---
            case BLOCK_WOOD_PINONERO:
                if (face == 0 || face == 1)
                    return getTexture("Tronco de Pino pinonero mexicano por dentro.png");
                else
                    return getTexture("Tronco de Pino pinonero mexicano.png");

            case BLOCK_WOOD_PINONERO_DENTRO:
                return getTexture("Tronco de Pino pinonero mexicano por dentro.png");

            case BLOCK_LEAVES_PINONERO:
                return getTexture("Hojas de Pino pinonero mexicano.png");

            case BLOCK_PLANKS_PINONERO:
                return getTexture("Tablones de Madera de Pino pinonero mexicano.png");

            // --- PINO DE LAS ALTURAS (Pinus hartwegii) ---
            case BLOCK_WOOD_ALTURAS:
                if (face == 0 || face == 1)
                    return getTexture("Tronco de Pino de las alturas por dentro.png");
                else
                    return getTexture("Tronco de Pino de las alturas.png");

            case BLOCK_WOOD_ALTURAS_DENTRO:
                return getTexture("Tronco de Pino de las alturas por dentro.png");

            case BLOCK_LEAVES_ALTURAS:
                return getTexture("Hojas de Pino de las alturas.png");

            case BLOCK_PLANKS_ALTURAS:
                return getTexture("Tablones de Madera de Pino de las alturas.png");

            // --- PSEUDOSTROBUS (Pinus pseudostrobus) ---
            case BLOCK_WOOD_PSEUDOSTROBUS:
                if (face == 0 || face == 1)
                    return getTexture("Tronco de Pseudostrobus por dentro.png");
                else
                    return getTexture("Tronco de Pseudostrobus.png");

            case BLOCK_WOOD_PSEUDOSTROBUS_DENTRO:
                return getTexture("Tronco de Pseudostrobus por dentro.png");

            case BLOCK_LEAVES_PSEUDOSTROBUS:
                return getTexture("Hojas de Pseudostrobus.png");

            case BLOCK_PLANKS_PSEUDOSTROBUS:
                return getTexture("Tablones de madera de Pino de pseudostrobus.png");

            case BLOCK_LEAVES:
                return getTexture("Hojas de Pino.png");

            case BLOCK_WATER:
                // AGUA ANIMADA: Retornar frame actual
                return getCurrentWaterFrame();

            case BLOCK_TALLGRASS:
                return getTexture("Pasto corto.png");

            case BLOCK_GRAVEL:
                return getTexture("Grava.png");

            case BLOCK_CLAY:
                return getTexture("Bloque de Arcilla.png");

            // BLOCK_ORANGE_FLOWER retirada: apuntaba a Lava.gif, que es lo
            // que hacía que las "flores" fueran manchas de lava animada.
            // Los mundos antiguos que la contengan usarán la textura por
            // defecto en lugar de la lava.

            case BLOCK_SNOW:
                return getTexture("nieve.png");
            case BLOCK_GRANIZO:
                return getTexture("granizo.png");

            case BLOCK_COBBLESTONE:
                return getTexture("Piedra Labrada.png");

            case BLOCK_PLANKS:
                return getTexture("Tablones de Madera de Pino.png");

            // Nombres tal cual estan en disco: uno lleva "de" y el otro no.
            case BLOCK_PLANKS_ENCINO:
                return getTexture("Tablones de Madera de Encino.png");

            case BLOCK_PLANKS_OYAMEL:
                return getTexture("Tablones de Madera de Oyame.png");

            case BLOCK_PLANKS_OCOTE:
                return getTexture("Tablones de Madera de Ocote Blanco.png");

            // --- NOPAL DE CASTILLA ---
            // Las BASES son bloques COMPLETOS y su textura ya lleva el
            // terreno incrustado, por eso hay una por tipo de suelo.
            // ⚠️ LOS NOMBRES VAN EXACTOS, MAYUSCULAS INCLUIDAS.
            //
            // `getTexture` busca en un std::map<std::string, GLuint>: la
            // comparacion es BYTE A BYTE, asi que "en pasto" y "en Pasto" son
            // dos claves distintas. Windows no distingue mayusculas al abrir el
            // archivo, pero el fallo ocurre ANTES, en el mapa.
            //
            // Tres de estas cinco pedian el nombre con la caja equivocada
            // ("en pasto", "de nopal", "de castilla") y devolvian 0 -- geometria
            // sin textura, o sea BLANCA.
            //
            // ⭐ LA CARA DE ARRIBA NO LLEVA SUELO. PEDIDO: "lo que esta conectado
            // al suelo, no se vea en la cara del polo norte, ahi se vera el
            // Nopal de castilla". La tierra o la arena incrustada solo tiene
            // sentido en los costados; arriba se ve la piel de la penca.
            case BLOCK_NOPAL_BASE_PASTO:
            case BLOCK_NOPAL_BASE_TIERRA:
            case BLOCK_NOPAL_BASE_ARENA:
            case BLOCK_NOPAL_BASE_T_ARCILLA:
            case BLOCK_NOPAL_BASE_A_ARCILLA:
                if (face == 0) return getTexture("Tallo de Nopal de Castilla.png");
                switch (type) {
            case BLOCK_NOPAL_BASE_PASTO:
                return getTexture("Tallo de Nopal de Castilla en Pasto.png");
            case BLOCK_NOPAL_BASE_TIERRA:
                // No hay textura propia de tierra en disco: se usa el tallo
                // generico, que es el mismo cladodio sin suelo incrustado.
                // Mejor el tallo correcto que un hueco blanco.
                return getTexture("Tallo de Nopal de Castilla.png");
            case BLOCK_NOPAL_BASE_ARENA:
                return getTexture("Tallo de Nopal de Castilla en arena.png");
            case BLOCK_NOPAL_BASE_T_ARCILLA:
                // Tampoco existe la de tierra arcillosa: cae al generico.
                return getTexture("Tallo de Nopal de Castilla.png");
            case BLOCK_NOPAL_BASE_A_ARCILLA:
                return getTexture("Tallo de Nopal de Castilla en arena arcillosa.png");
            default: break;
                }
                return getTexture("Tallo de Nopal de Castilla.png");

            // Tallo: bloque COMPLETO.
            case BLOCK_NOPAL_TALLO:
                return getTexture("Tallo de Nopal de Castilla.png");

            // Cladodio: SPRITE 3D.
            case BLOCK_NOPAL_CLADODIO:
            case BLOCK_NOPAL_CLADODIO_X2:
            case BLOCK_NOPAL_CLADODIO_X3:
            case BLOCK_NOPAL_CLADODIO_Z2:
            case BLOCK_NOPAL_CLADODIO_Z3:
            case BLOCK_NOPAL_CLADODIO_DIAG:
                // ============================================================
                // ⭐⭐ EL BLOQUE COLOCADO USA LA PIEL DEL CACTUS, NO EL RECORTE
                // ============================================================
                // PEDIDO: que la penca colocada en el suelo tenga la textura de
                // piel de nopal (`Tallo de Nopal de Castilla.png`) y que el
                // ITEM siga teniendo su dibujo recortado.
                //
                // POR QUE SON DOS TEXTURAS DISTINTAS, y no es un capricho:
                //
                //   `Penca de Nopal de Castilla.png`   es la FOTO de una penca
                //   entera sobre fondo transparente. Sirve para un item --que
                //   se dibuja como una silueta plana-- pero puesta sobre un
                //   bloque 3D es un desastre: su contorno difuminado (~8.700 px
                //   de rampa de alfa) lo corta el alpha test en seco y deja el
                //   borde deshilachado con agujeros. Ademas su dibujo tiene UN
                //   SOLO centro, asi que al repetirlo por las seis caras de la
                //   pieza se ve la misma penca estampada seis veces.
                //
                //   `Tallo de Nopal de Castilla.png`   es piel de cactus
                //   TESELABLE: 256x256, 100% opaca, sin un pixel transparente.
                //   Es lo que necesita un volumen -- se repite por las caras sin
                //   costura, no hay nada que recortar y por tanto no puede
                //   haber agujeros ni borde dentado.
                //
                // Es la misma distincion que ya hace el motor con los troncos:
                // la corteza es teselable, y el item de madera tiene su dibujo.
                return getTexture("Tallo de Nopal de Castilla.png");

            // --- RAMAS: cada especie usa la textura de SU tronco ---
            case BLOCK_RAMA_PINO:
                return getTexture("Tronco de Pino corteza.png");
            case BLOCK_RAMA_ENCINO:
                return getTexture("Troco de Encino Corteza.png");
            case BLOCK_RAMA_OYAMEL:
                return getTexture("Tronco de Oyame Corteza.png");
            case BLOCK_RAMA_OCOTE:
                return getTexture("Tronco de Pinus montezumae corteza.png");

            // --- RAICES: corteza de encino ---
            // Es la mas oscura y neutra de las tres, y una raiz bajo tierra
            // se ve mas apagada que la rama que le da el sol. Los cuatro
            // grosores comparten textura: lo que cambia es el tamano, no la
            // madera.
            case BLOCK_RAIZ_PEQUENA:
            case BLOCK_RAIZ_MEDIANA:
            case BLOCK_RAIZ_GRANDE:
            case BLOCK_RAIZ_ENORME:
                return getTexture("Troco de Encino Corteza.png");

            // PENCA de Nopal de Castilla. Es la penca en si, NO la tuna: la
            // tuna es el fruto que le crece encima y tiene su propia textura
            // (ver getTexturaTuna). Cuando la penca toca un cladodio, el
            // mesher cambia SOLO esa cara por la version "conectado".
            // ⭐⭐ LA PENCA COLOCADA EN EL SUELO USA LA PIEL, NO EL RECORTE.
            //
            // BUG REPORTADO: la penca suelta puesta en el suelo sale con la
            // textura rota y agujeros.
            //
            // `BLOCK_NOPAL_FRUTO` es la penca que el jugador COLOCA: un bloque
            // con volumen, igual que el cladodio de la mata. Pedia el PNG del
            // ITEM --una foto recortada con fondo transparente y ~8.700 px de
            // borde difuminado-- y el alpha test cortaba esa rampa en seco:
            // contorno dentado y huecos por los que se ve el fondo.
            //
            // Con la piel teselable (256x256, 100% opaca) no hay nada que
            // recortar, asi que no puede haber agujeros. Es la misma textura
            // que ya usan el cladodio y la mata compuesta -- las tres son la
            // misma pieza fisica y ahora se ven iguales.
            case BLOCK_NOPAL_FRUTO:
            case BLOCK_NOPAL_PUESTO:
            case BLOCK_PENCA_NOPAL_PUESTA:
                return getTexture("Tallo de Nopal de Castilla.png");

            // Nopal ya lavado y desespinado.
            case BLOCK_NOPAL_MOJADO:
                return getTexture("Penca de nopal de castilla mojado sin espinas.png");

            // Nopal cortado en tiras: se puede colocar, y en agua se desbaba.
            case BLOCK_NOPAL_TIRAS:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Penca de Nopal de Castilla en tiras.png"));

            // Lo que sale del desbabado.
            case BLOCK_NOPAL_SIN_BABA:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Penca de Nopal de Castilla en tiras mojado.png"));
            case BLOCK_NOPAL_BABA:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Baba de nopal.png"));

            // --- IXTLE (lechuguilla) ---
            case BLOCK_PEDAZO_GRAVA:
                return getTexture("Grava.png");
            case BLOCK_PEDAZO_OBSIDIANA:
                // Como el pedernal: el dibujo no llena el cuadro, asi que se
                // rellena para que el canto no se vea agujereado.
                return cargarTunaSinHuecos("obsidiana",
                    gamePath("resourcepacks/Textures/Items/Obsidiana.png"));
            case BLOCK_PEDAZO_PEDERNAL:
                // ⭐ SIN ZONAS INVISIBLES
                //
                // La textura del pedernal es un canto dibujado sobre fondo
                // transparente: solo el 44% de la imagen tiene pixel. Al
                // envolver con ella un guijarro 3D, ese 56% vacio se veia
                // como AGUJEROS -- se miraba a traves del canto.
                //
                // cargarTunaSinHuecos() rellena cada pixel vacio con el
                // color del opaco mas cercano, asi que la imagen queda
                // maciza y el canto se ve solido desde cualquier lado. Es la
                // misma solucion que ya usaban las tunas.
                return cargarTunaSinHuecos("pedernal",
                    gamePath("resourcepacks/Textures/Items/pedernal.png"));
            case BLOCK_PEDAZO_CALIZA:
                // Solo el 32% de la imagen tiene pixel: sin rellenar, el
                // canto 3D se veia agujereado. Mismo tratamiento que el
                // pedernal y el polvo de tierra.
                return cargarTunaSinHuecos("pedazo de piedra caliza",
                    gamePath("resourcepacks/Textures/Items/pedazo de piedra caliza.png"));
            case BLOCK_PEDAZO_TIERRA:
                // Igual que el pedernal: solo el 37% tiene pixel, y ademas
                // esta textura tiene huecos EN MEDIO del dibujo. Rellenada,
                // el terron se ve macizo.
                return cargarTunaSinHuecos("polvo de tierra",
                    gamePath("resourcepacks/Textures/Items/polvo de tierra.png"));
            case BLOCK_PEDAZO_COBRE:
                // 53% opaco, 121 huecos. Igual que los demas.
                return cargarTunaSinHuecos("cobre crudo",
                    gamePath("resourcepacks/Textures/Items/cobre crudo.png"));

            // ⭐ LOS TRES HIERROS Y LA NIEVE
            //
            // Estas texturas SI llenan el cuadro entero (son de Blocks/, no
            // de Items/), asi que no hace falta rellenarles los huecos: cada
            // cara del canto muestra material y el guijarro se ve macizo tal
            // cual. Es el mismo motivo por el que el pedazo de piedra usa
            // "Piedra.png" y no el icono del item.
            // ⭐ LAS TRES IMAGENES NUEVAS, EN ALTA.
            //
            // Los tres cantos de hierro pasan de los marcadores de 16x16
            // (~600 bytes) a las texturas de verdad. El ID del bloque NO
            // cambia -- se cambia la imagen que usa, no la especie -- asi que
            // los mundos guardados siguen leyendose igual.
            //
            // El emparejamiento sigue a la mineralogia: la hematita es la que
            // ya se llamaba asi; la magnetita (negra, magnetica) toma el sitio
            // de la goethita y la siderita (carbonato, pardo claro) el de la
            // limonita, que son los dos cantos mas parecidos a cada una.
            case BLOCK_PEDAZO_GOETHITA:
                return getTexture("Magnetita.png");
            case BLOCK_PEDAZO_HEMATITE:
                return getTexture("Hematita.png");
            case BLOCK_PEDAZO_LIMONITA:
                return getTexture("Siderita.png");
            case BLOCK_PEDAZO_NIEVE:
                return getTexture("nieve.png");


            // ================================================================
            // ⭐ LOS QUE CAIAN AL FALLBACK DE PIEDRA
            // ================================================================
            // El `default` de este switch devuelve "Piedra.png", asi que un
            // bloque sin su `case` NO da error: sale como un monton de piedra
            // gris. Es un fallo silencioso, y estos siete lo sufrian.
            //
            // Los detecta ahora un test (test_creativo_completo.cpp) que lee
            // este mismo switch y avisa si un bloque nuevo se queda fuera.

            // --- Barro y tazones con aguamiel: tienen textura propia ---
            case BLOCK_PEDAZO_BARRO:
                return getTexture("../Items/Pedazo de barro.png");
            case BLOCK_TAZON_PINO_AGUAMIEL:
                return getTexture("../Items/Tazon de madera de pino con aguamiel.png");
            case BLOCK_TAZON_ENCINO_AGUAMIEL:
                return getTexture("../Items/Tazon de madera de encino con aguamiel.png");
            case BLOCK_TAZON_OYAMEL_AGUAMIEL:
                return getTexture("../Items/Tazon de madera de Oyame con aguamiel.png");
            case BLOCK_TAZON_OCOTE_AGUAMIEL:
                return getTexture("../Items/Tazon de madera Pinus montezumae con aguamiel.png");
            case BLOCK_TAZON_PATULA_AGUAMIEL:
                return getTexture("../Items/Tazon de Madera de Pino patula con aguamiel.png");
            case BLOCK_TAZON_PINONERO_AGUAMIEL:
                return getTexture("../Items/Tazon Madera de Pino pinonero mexicano con aguamiel.png");
            case BLOCK_TAZON_ALTURAS_AGUAMIEL:
                return getTexture("../Items/Tazon Madera de Pino de las alturas con aguamiel.png");
            case BLOCK_TAZON_PSEUDOSTROBUS_AGUAMIEL:
                return getTexture("../Items/Tazon madera de Pino de pseudostrobus con aguamiel.png");

            // --- La tierra que ha bebido agua ---
            //
            // No tienen PNG propio, y no hace falta: un bloque mojado es el
            // MISMO material, solo que saturado. Reutiliza la textura de su
            // version seca y el motor lo oscurece por color (ver getBlockColor),
            // que es como se ve la tierra humeda de verdad.
            //
            // Antes salian como piedra gris, que es justo lo contrario de lo
            // que son.
            case BLOCK_DIRT_MOJADA:
                return getTexture("Bloque de Tierra.png");
            case BLOCK_SAND_MOJADA:
                return getTexture("Arena.png");
            case BLOCK_GRASS_MOJADA:
            // ⭐ CON EL CESPED 3D, sus caras son la FOTO de las fibras (Cesped::
            // hornearArriba \/ hornearCostado), no los PNG de pasto. PEDIDO: "que
            // la textura de [...] ya no se vean y se remplazen por el pasto 3D".
            if (face != 1 && g_cespedActivo.load()) {
                const GLuint t = getTexture(face == 0 ? Cesped::NOMBRE_ARRIBA : Cesped::NOMBRE_COSTADO);
                if (t) return t;
            }
                if (face == 0) return getTexture("Bloque de Pasto UP.png");
                if (face == 1) return getTexture("Bloque de Tierra.png");
                return getTexture("Bloque de pasto.png");

            case BLOCK_PEDAZO_PIEDRA:
                // La textura de PIEDRA, no la del item. El item es el
                // monton dibujado sobre fondo transparente -- sirve para el
                // icono del inventario, pero al envolver con el un canto 3D
                // se veria el dibujo entero repetido en cada cara, con sus
                // bordes redondeados marcados.
                //
                // "Piedra.png" es una superficie de roca que llena el cuadro
                // entero, asi que cada cara del canto muestra roca y el
                // guijarro se ve macizo.
                return getTexture("Piedra.png");

            case BLOCK_IXTLE_TALLO:
                return getTexture("Tallo de Nopal de Castilla en Pasto.png");
            case BLOCK_IXTLE_TALLO_ARENA:
                // El maguey en arena tiene su propia textura de base, con el
                // terreno arenoso incrustado en vez del pasto.
                return getTexture("Tallo de Nopal de Castilla en arena.png");
            case BLOCK_MAGUEY_PUESTO:
            case BLOCK_IXTLE_HOJA:
            case BLOCK_IXTLE_PEQUENA:
            case BLOCK_IXTLE_GRANDE:
            case BLOCK_IXTLE_ENORME:
                return getTexture("Penca de Maguey.png");
            case BLOCK_IXTLE_PUNTA:
                return getTexture("Penca de Maguey.png");

            // Celdas COMPARTIDAS: llevan una hoja de ixtle dentro, asi que
            // usan su textura. La pieza acompanante la dibuja el mesher con
            // la suya propia.
            case BLOCK_IXTLE_CON_HIERBA:
            case BLOCK_IXTLE_CON_FLOR:
            case BLOCK_IXTLE_DOBLE:
                return getTexture("Penca de Maguey.png");

            // LA TUNA. El color y la madurez los decide el mesher segun la
            // posicion (ver getTexturaTuna); esta es la de respaldo, para el
            // inventario y el item en el suelo. Se usa la verde tierna.
            case BLOCK_TUNA:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Tuna verde.png"));
            case BLOCK_TUNA_AMARILLA:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Tuna amarilla.png"));
            case BLOCK_TUNA_ROJA:
                return loadTextureFromPath(gamePath(
                    "resourcepacks/Textures/Items/Tuna roja.png"));

            // --- Bloques nuevos ---
            case BLOCK_LIMESTONE:
                return getTexture("Piedra caliza.png");

            case BLOCK_CLAY_DIRT:
                return getTexture("Tierra Arcillosa.png");

            case BLOCK_CLAY_SAND:
                return getTexture("Arena Arcillosa.png");

            // ⭐ ITEMS: sus PNG viven en Textures/Items/, NO en Blocks/.
            // Estas rutas apuntaban a Blocks/ y los archivos ya no estan ahi,
            // asi que devolvian 0 y el item salia sin textura. Se cargan desde
            // la carpeta correcta con rutas absolutas.
            case BLOCK_DIRT_POWDER:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/polvo de tierra.png"));

            case BLOCK_STICK:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/palo.png"));
            case BLOCK_HOE:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/Hoz.png"));

            case BLOCK_COAL_ITEM:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/carbon.png"));

            case BLOCK_RAW_ZINC:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/Mineral de Zink.png"));

            case BLOCK_RAW_COPPER:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/cobre crudo.png"));

            // Los siete minerales de veta tenian aqui su textura (carbon,
            // pirita, oro, plata, diamante, desecho y el hierro sin
            // implementar). Retirados del juego: sus PNG siguen en
            // resourcepacks/ pero ya no los pide nadie.

            case BLOCK_LAVA:
                return getTexture("Lava.png");

            default:
                // Si no hay textura, usar piedra como fallback
                return getTexture("Piedra.png");
        }
    }

    GLuint TextureManager::loadTextureFromPath(const std::string& fullPath) {
        // Si ya está cargada, retornarla (lectura compartida: ver texturasMutex)
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(fullPath);
            if (it != textures.end()) return it->second;
        }

        // ⭐ CUARTA PUERTA, POR EL MISMO MOTIVO QUE LAS OTRAS TRES.
        //
        // Esta funcion hace I/O y crea texturas de GL igual que loadTexture, y
        // no tenia barrera. Se alcanza desde un worker por dos vias, las dos
        // reales: es el fallback de cargarTunaSinHuecos (tres veces: PNG que no
        // carga, glGenTextures que devuelve 0, y error de glTexImage2D), asi
        // que arreglar solo la tuna habria dejado el mismo cuelgue detras de
        // cualquier fallo de carga.
        //
        // Ademas escribe en el mapa `textures` (la cache negativa de abajo), y
        // ese mapa lo lee y muta el hilo principal sin ningun mutex: un
        // std::map reestructurandose mientras otro hilo lo recorre es la misma
        // clase de fallo que ya obligo a copiar el borde de los vecinos en vez
        // de guardar punteros (ver BordeVecinos.h).
        if (!puedeCargar()) return 0;

        int width, height, channels;
        StbVolteo::reposo();   // volteado, con el volteo del HILO (render/StbVolteo.h)
        unsigned char* data = Predecod::cargar(fullPath.c_str(), &width, &height, &channels);

        if (!data) {
            std::cerr << "ERROR: No se pudo cargar textura: " << fullPath << std::endl;
            std::cerr << "  Motivo: " << stbi_failure_reason() << std::endl;
            // ⭐ CACHÉ NEGATIVA (ver loadTexture): sin esto, un item cuyo PNG
            // falte provoca I/O de disco en CADA frame desde la hotbar.
            {
                std::unique_lock<std::shared_mutex> lock(texturasMutex);
                textures[fullPath] = 0;
            }
            return 0;
        }

        std::cout << "Textura de item cargada: " << fullPath << " (" << width << "x" << height << ")" << std::endl;

        GLuint textureID;
        glGenTextures(1, &textureID);
        glBindTexture(GL_TEXTURE_2D, textureID);

        GLenum format = (channels == 4) ? GL_RGBA : GL_RGB;
        glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, format, GL_UNSIGNED_BYTE, data);

        // ====================================================================
        // ⭐⭐ ESTA TEXTURA TAMBIEN ENTRA AL ARRAY
        // ====================================================================
        // MEDIDO, Y ERA LA CAUSA DE QUE CASI NINGUN CHUNK SE FUNDIERA:
        //
        //     sinFundir=191  batchSinCapa=567  texCulpable=115
        //
        // O sea 191 chunks cayendo al camino lento (~10 rangos de dibujo en
        // vez de 3) por culpa de una textura sin capa en el array.
        //
        // `registrarCapa` estaba SOLO en `loadTexture`. Esta funcion --que se
        // llama "de item" pero la usan el nopal, las tunas, el agave y varios
        // bloques de terreno-- creaba la textura y nunca la registraba.
        //
        // Y fundir es un `all_of`: basta UNA textura sin capa para tumbar el
        // chunk entero. Como el nopal y el agave salen por medio mundo, el
        // efecto era general.
        //
        // No se detecto antes porque el rechazo era MUDO: la textura se
        // cargaba perfectamente, se dibujaba bien, y lo unico que pasaba es
        // que su chunk dibujaba mas lento. Nada en pantalla lo delata.
        registrarCapa(textureID, width, height, channels, data);

        // Y los mismos mipmaps que el otro cargador, por lo mismo: sin ellos
        // una textura grande centellea al alejarse. Ver la nota larga en
        // loadTexture.
        bool conMipmaps = false;
        if (Render::pglGenerateMipmap) {
            Render::pglGenerateMipmap(GL_TEXTURE_2D);
            conMipmaps = (glGetError() == GL_NO_ERROR);
        }

        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        conMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        if (conMipmaps) aplicarAnisotropia(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        stbi_image_free(data);

        // Sincronizar el cache de bind (ver loadTexture): esta textura queda
        // activa en GL y el cache debe reflejarlo.
        lastBoundTexture = textureID;

        {
            std::unique_lock<std::shared_mutex> lock(texturasMutex);
            textures[fullPath] = textureID;
        }
        return textureID;
    }


    GLuint TextureManager::getTexturaHojaVarianteDesactivada(const char* base, int variante) {
        const int k = ((variante % HOJA_VARIANTES) + HOJA_VARIANTES)
                      % HOJA_VARIANTES;
        // La variante 0 es la textura tal cual: se reutiliza la ya cargada.
        if (k == 0) return getTexture(base);

        char clave[256];
        snprintf(clave, sizeof(clave), "%s#hoja%d", base, k);
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(clave);
            if (it != textures.end()) return it->second;
        }

        // --- Cargar los pixeles de la textura base ---
        const std::string ruta = gamePath("resourcepacks/Textures/Blocks/") + base;
        int w = 0, h = 0, canales = 0;
        unsigned char* src = StbVolteo::cargar(ruta.c_str(), &w, &h, &canales, STBI_rgb_alpha, true);
        if (!src) {
            // Sin cache negativa: si el PNG no esta disponible ahora mismo,
            // se usa la textura normal y se reintentara mas adelante.
            return getTexture(base);
        }

        std::vector<unsigned char> dst((size_t)w * h * 4);

        // Decodificar `k`: 8 simetrias x desplazamiento en X x en Y.
        const int sim = k % 8;
        const int dx  = (k / 8) % w;
        const int dy  = (k / (8 * w)) % h;

        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                // Deshacer el desplazamiento ciclico...
                int sx = (x + dx) % w;
                int sy = (y + dy) % h;
                // ...y la simetria. Solo tiene sentido girar si la textura es
                // cuadrada; si no lo fuera, se limita al reflejo.
                if (w == h) {
                    for (int r = 0; r < (sim & 3); ++r) {
                        const int tx = sy;
                        const int ty = w - 1 - sx;
                        sx = tx; sy = ty;
                    }
                }
                if (sim & 4) sx = w - 1 - sx;

                const size_t o = ((size_t)y * w + x) * 4;
                const size_t i = ((size_t)sy * w + sx) * 4;
                dst[o + 0] = src[i + 0];
                dst[o + 1] = src[i + 1];
                dst[o + 2] = src[i + 2];
                dst[o + 3] = src[i + 3];   // el hueco viaja con su pixel
            }
        }
        stbi_image_free(src);

        while (glGetError() != GL_NO_ERROR) { /* limpiar errores ajenos */ }

        GLuint id = 0;
        glGenTextures(1, &id);
        if (id == 0) return getTexture(base);   // transitorio: sin cachear

        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, dst.data());
        if (glGetError() != GL_NO_ERROR) {
            glDeleteTextures(1, &id);
            invalidateBindCache(id);
            return getTexture(base);
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        lastBoundTexture = id;
        {
            std::unique_lock<std::shared_mutex> lock(texturasMutex);
            textures[clave] = id;
        }
        return id;
    }
