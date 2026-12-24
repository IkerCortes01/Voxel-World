// ============================================================================
// ⭐ MOTOR.H -- LA CABECERA COMUN DEL MOTOR
// ============================================================================
// PEDIDO: "quiero que refines la estructura del motor para que sea mas
// compacto y eficiente".
//
// Antes todo el juego vivia en un unico main.cpp de ~68 700 lineas: tocar
// una coma recompilaba el motor entero (MEDIDO: 6 min 12 s en Release) y el
// compilador no podia repartir el trabajo entre nucleos. Ahora:
//
//   Motor.h            tipos, constantes, globales (inline) y declaraciones
//                      de todo lo que se comparte; las funciones pequenas
//                      y calientes siguen aqui como inline, para que el
//                      compilador las pueda seguir metiendo en los bucles.
//   motor/*.cpp        los cuerpos grandes, por tema (mallado, generacion,
//                      render del mundo, HUD, menus, guardado...).
//   main.cpp           el arranque y el bucle principal.
//
// Va como cabecera precompilada (CMakeLists.txt): se analiza una vez y cada
// modulo solo compila lo suyo. La logica, las constantes y el orden de las
// cosas son los de antes: solo cambia en que archivo vive cada funcion.
// ============================================================================
#pragma once
// Voxel World - Juego Sandbox Infinito
// Motor 3D extraido de AniWorld (sin keyframes ni timeline)
// Con bloques 3D, chunks infinitos, y fisica de gravedad

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#ifdef _WIN32
#include <windows.h>
#include <gl/GL.h>
#include <mmsystem.h>
#include <shellapi.h>   // ShellExecute: abrir carpetas desde el menu de pausa
#pragma comment(lib, "opengl32.lib")
#pragma comment(lib, "winmm.lib")
#include <wincrypt.h>    // DPAPI: la sesion recordada de la cuenta (cuentaRecordarSesion)
#pragma comment(lib, "crypt32.lib")
#endif

// Threading para construcción de meshes en paralelo
#include <thread>
#include <mutex>
#include <queue>
#include <deque>
#include <set>
#include <atomic>
#include <condition_variable>

// ============================================================================
// VBO EXTENSION LOADING (OpenGL 1.5+)
// ============================================================================
#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#define GL_STATIC_DRAW 0x88E4
typedef void (APIENTRY *PFNGLGENBUFFERSPROC)(GLsizei n, GLuint *buffers);
typedef void (APIENTRY *PFNGLDELETEBUFFERSPROC)(GLsizei n, const GLuint *buffers);
typedef void (APIENTRY *PFNGLBINDBUFFERPROC)(GLenum target, GLuint buffer);
typedef void (APIENTRY *PFNGLBUFFERDATAPROC)(GLenum target, ptrdiff_t size, const void *data, GLenum usage);

inline PFNGLGENBUFFERSPROC glGenBuffers = NULL;
inline PFNGLDELETEBUFFERSPROC glDeleteBuffers = NULL;
inline PFNGLBINDBUFFERPROC glBindBuffer = NULL;
inline PFNGLBUFFERDATAPROC glBufferData = NULL;
#endif

// ⭐ TODO EL DIBUJO INMEDIATO (glBegin/glVertex/glColor/glEnd) PASA POR AQUI:
// lo junta en lotes y es la costura del futuro backend Vulkan. Tiene que ir
// ANTES de cualquier codigo o cabecera que dibuje. Ver render/Inmediato.h.
#include "render/InmediatoGL.h"
#include "render/TiempoGPU.h"          // VW_GPU=1: cuanto tarda la GPU en cada fase del cuadro

#include <cmath>
#include <map>
#include <vector>
#include <queue>
#include <unordered_set>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <shared_mutex>
#include <atomic>
#include <vector>
#include <iostream>
#include <fstream>

// ⭐⭐⭐ SISTEMA DE NIEBLA VOLUMÉTRICA AVANZADO ⭐⭐⭐
#include "FogSystem.h"
#include <sstream>
#include <filesystem>
#include <ctime>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <csignal>
// _open/_write/_commit: las únicas primitivas de E/S que el manejador de
// señales puede usar sin riesgo (ver emergencySaveHandler).
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>

// ============================================================================
// AAA SAVE SYSTEM
// ============================================================================
#include "SaveSystem.h"
using namespace VoxelWorld::SaveSystem;
#include "../external/stb_image.h"
// stb solo define STBI_FREE en su implementacion (ahora en motor/Stb.cpp); el motor
// lo usa para soltar lo que devuelve stbi_load. Es el mismo free() de antes.
#ifndef STBI_FREE
#define STBI_FREE(p) free(p)
#endif
// ⭐ EL VOLTEO DE STB, SIEMPRE EL DEL HILO QUE CARGA (render/StbVolteo.h, 2026-12-22)
#include "render/StbVolteo.h"
// ⭐ PREDECOD: LOS PNG DEL ARRANQUE SE DESCOMPRIMEN EN OTROS HILOS (render/Predecod.h)
#include "render/Predecod.h"

// ============================================================================
// PROFILER SYSTEM - Performance monitoring
// ============================================================================
#include "Profiler.h"
#include "Muestreo.h"     // VW_MUESTREO=1: donde se va el tiempo, por linea

// ============================================================================
// SISTEMA DE MOVIMIENTO DEL JUGADOR (Character Controller modular)
// ============================================================================
// InputManager -> PlayerController -> PhysicsSystem (fixed timestep)
//                                       |-- CollisionSystem
//                                       |-- GravitySystem
//                                       |-- MovementSystem
//                                       |-- JumpSystem
//                                     CameraSystem
#include "player/PlayerController.h"
#include "player/TeclasDeMenu.h"       // con un menu delante, SHIFT no agacha
#include "player/PlayerDebug.h"
#include "player/ModeloJugador.h"   // el cuerpo que se ve al mirar abajo
#include "player/MallaJugador.h"    // su piel: musculos, tendones y venas
#include "player/CabezaJugador.h"   // la cabeza, el pelo y el avatar (genes y ajustes)
#include "player/Movimiento.h"      // canales de cada articulacion y animaciones programables
#include "player/MallaImportada.h"  // el modelo realista importado (GLB -> jugador.vwm) con el esqueleto
#include "render/CuerpoGL.h"        // ese modelo en la GPU: skinning en el shader y texturas DXT1
#include "player/Barras.h"           // vida, resistencia y energia (las tres barras del HUD)
#include "player/Corazon.h"          // el pulso del jugador (el corazon del HUD)
#include "player/Temperatura.h"      // la temperatura del jugador y sus efectos
#include "player/Postura.h"         // SHIFT y ESPACIO: de pie, agachado, tumbado
#include "player/EngineAdapter.h"

// ============================================================================
// SISTEMA DE AUDIO (mezclador propio + síntesis de pasos)
// ============================================================================
// AudioMixer: mezclador waveOut, varios sonidos simultáneos con pitch/volumen.
// FootstepSynth: genera los sonidos de pisada por síntesis (no hay .wav).
// FootstepSystem: cadencia por distancia recorrida y variación por paso.
#include "audio/AudioMixer.h"
#include "audio/ClicBoton.h"         // el mini sonido de los botones
#include "ItemsTirados.h"            // el nopal y el maguey dejados en el suelo: caen y se amontonan
#include "Minerales.h"               // los cristales de mineral: especies y donde salen
#include "Quimica.h"                 // los 5000 items y bloques de elementos y compuestos
#include "MateriaItem.h"             // la forma y la fisica de un item segun de que esta hecho
#include "CristalesModelos.h"        // sus modelos 3D (generado por tools/preparar_cristales.py)
#include "BarroAlSol.h"              // el barro dejado: se aplasta y se seca al sol
#include "Horno.h"                   // el horno: combustibles y sus 50 combinaciones
#include "Formas.h"                  // las 50 piezas de la mesa de refineria
#include "Cuenta.h"                  // la cuenta del jugador: contrasena y autenticador
#include "ui/FuenteBits.h"           // minusculas, acentos, arroba y signos de la fuente
#include "ui/TextoUtf8.h"            // el texto que escribe el jugador, en UTF-8
#include <commdlg.h>                 // elegir la foto de la cuenta
#include <ctime>
#include <random>
#pragma comment(lib, "comdlg32.lib")
#include "audio/FootstepSynth.h"
#include "audio/FootstepSystem.h"
#include "audio/SonidoBloque.h"      // colocar, golpear y romper: 100 capas por material y la voz de cada bloque
#include "CeldasJuntas.h"            // varias cosas en la misma casilla, cada una en su hueco
#include "render/RellenoTextura.h"   // rellenar los huecos de una textura, en tiempo lineal
#include "audio/Musica.h"            // las piezas de sounds/Music, al azar y en momentos al azar
#include "Charcos.h"                 // la lluvia en el suelo: lo mojado y los charcos

// ============================================================================
// SISTEMA DE UI / INVENTARIO
// ============================================================================
// ItemTextureManager: ItemID -> TextureID estable, con caché positiva Y
//   negativa, y textura "missing" garantizada. Cero I/O en el render.
// UIRenderer: sprites 2D con batching por textura, independiente del mundo 3D.
#include "ui/ItemTextureManager.h"
#include "ui/UIRenderer.h"
#include "ui/ItemIconRenderer.h"
#include "ui/IconoAnimal3D.h"
#include "ui/NombreItem.h"
#include "ui/InventarioLayout.h"
#include "CatalogoCreativo.h"        // el creativo: cinco secciones, mini secciones por elemento y buscador
#include "ui/MenuVivo.h"               // la mini IA que juega sola en el fondo del menu principal
#include "ui/MenuPausa.h"              // los 20 botones de la pausa, en pared de ladrillo

// ============================================================================
// VBO FUNCTION LOADER
// ============================================================================
// ============================================================================
// RUTAS PORTABLES (relativas al ejecutable)
// ============================================================================
// El motor tenía 9 rutas absolutas a "D:/Respaldo/Voxel World/...", así que
// solo funcionaba en la máquina de desarrollo: al copiar el juego a otro PC
// no encontraba ni texturas ni sonidos.
//
// Ahora todo se resuelve desde la carpeta donde está el .exe, de modo que la
// carpeta del juego se puede mover, renombrar o copiar a otro equipo.
//
// Se busca en dos sitios, en este orden:
//   1. junto al .exe            -> distribución (juego empaquetado)
//   2. una carpeta más arriba   -> desarrollo (build/bin/Release/VoxelWorld.exe)
// Así el mismo binario sirve para ambos casos sin recompilar.
inline std::string getGameRootPath() {
    static std::string cached;
    if (!cached.empty()) return cached;

    char exePath[MAX_PATH] = {0};
    GetModuleFileNameA(NULL, exePath, MAX_PATH);

    std::filesystem::path dir = std::filesystem::path(exePath).parent_path();

    // Subir hasta encontrar la carpeta de recursos (máx. 4 niveles).
    std::filesystem::path probe = dir;
    for (int i = 0; i < 4; ++i) {
        std::error_code ec;
        if (std::filesystem::exists(probe / "resourcepacks", ec)) {
            cached = probe.string() + "/";
            return cached;
        }
        if (!probe.has_parent_path()) break;
        probe = probe.parent_path();
    }

    // Si no se encuentra, usar la carpeta del .exe.
    cached = dir.string() + "/";
    return cached;
}

// Ruta absoluta a un recurso, a partir de una ruta relativa a la raíz.
inline std::string gamePath(const std::string& relative) {
    return getGameRootPath() + relative;
}

// ============================================================================
// LOG A ARCHIVO
// ============================================================================
// El binario se enlaza con /SUBSYSTEM:WINDOWS, es decir, sin consola. Los
// cientos de cout/cerr repartidos por el motor no iban a ninguna parte: se
// escribían sobre descriptores cerrados y se perdían. En la práctica, cualquier
// fallo era invisible — un mundo corrupto simplemente "no cargaba", sin
// explicación ni rastro que revisar después.
//
// Redirigir stdout/stderr a un archivo recupera todos esos mensajes sin tocar
// ni una sola de las llamadas existentes.
inline std::string g_logFilePath;

// Error del que no se puede continuar: al no haber consola, sin esto el juego
// se cerraba en silencio y el jugador no tenía forma de saber por qué.
inline void fatalError(const std::string& titulo, const std::string& mensaje) {
    std::cerr << "FATAL: " << titulo << " - " << mensaje << std::endl;
    const std::string texto = mensaje + "\n\nDetalles en:\n" + g_logFilePath;
    MessageBoxA(nullptr, texto.c_str(), titulo.c_str(), MB_OK | MB_ICONERROR);
}

inline void loadVBOFunctions() {
    glGenBuffers = (PFNGLGENBUFFERSPROC)wglGetProcAddress("glGenBuffers");
    glDeleteBuffers = (PFNGLDELETEBUFFERSPROC)wglGetProcAddress("glDeleteBuffers");
    glBindBuffer = (PFNGLBINDBUFFERPROC)wglGetProcAddress("glBindBuffer");
    glBufferData = (PFNGLBUFFERDATAPROC)wglGetProcAddress("glBufferData");

    if (!glGenBuffers || !glDeleteBuffers || !glBindBuffer || !glBufferData) {
        // Este exit(1) era el peor de los cierres silenciosos: sin consola, el
        // juego simplemente desaparecía al arrancar y no quedaba ni un mensaje.
        fatalError("Voxel World - GPU no compatible",
                   "La tarjeta grafica no soporta VBOs (OpenGL 1.5+).\n"
                   "El motor los necesita para dibujar el mundo.");
        exit(1);
    }
    std::cout << "VBO Extensions cargadas correctamente!" << std::endl;
}

// ============================================================================
// ESTRUCTURAS MATEMATICAS
// ============================================================================

struct Vec3 {
    float x, y, z;
    Vec3(float x = 0, float y = 0, float z = 0) : x(x), y(y), z(z) {}
    Vec3 operator+(const Vec3& v) const { return Vec3(x + v.x, y + v.y, z + v.z); }
    Vec3 operator-(const Vec3& v) const { return Vec3(x - v.x, y - v.y, z - v.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
    Vec3 operator/(float s) const { return Vec3(x / s, y / s, z / s); }
    float length() const { return sqrtf(x * x + y * y + z * z); }
    Vec3 normalize() const {
        float len = length();
        return len > 0 ? (*this) / len : Vec3();
    }
    float dot(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; }
};

struct Vec3i {
    int x, y, z;
    Vec3i(int x = 0, int y = 0, int z = 0) : x(x), y(y), z(z) {}
    bool operator<(const Vec3i& v) const {
        if (x != v.x) return x < v.x;
        if (y != v.y) return y < v.y;
        return z < v.z;
    }
    bool operator==(const Vec3i& v) const {
        return x == v.x && y == v.y && z == v.z;
    }
};

// ============================================================================
// TIPOS DE BLOQUES
// ============================================================================

#include <functional>

#include "BlockType.h"
// Fisica de caida (densidades reales, gravedad, arrastre del aire).
// Va aqui arriba porque la lista de bloques cayendo se declara pronto.
#include "FisicaCaida.h"
#include "NivelesCubiertos.h"
#include "LuzCielo.h"
// Los cristales que salen de la roca: su forma por especie y la ley del
// bloque (cuanto mineral da al picarlo).
#include "CristalMineral.h"
// Los mechones de aciculas del ocote: la hoja del pino no es un cubo, es un
// fasciculo de agujas que sale radialmente de la ramilla.
#include "AciculaOcote.h"
// Dormir con Z: acostarse, el fundido a negro y donde se puede dormir.
#include "Dormir.h"
// Las estadisticas del jugador, por mundo (el boton ESTADISTICAS de la pausa).
#include "Estadisticas.h"
#include "SiluetaItem.h"   // modelo 3D de items finos a partir de su PNG
#include "ModeloItem3D.h"  // y su forma de verdad: la silueta inflada
#include "render/MallaChunk.h"  // geometria de chunk SIN OpenGL (movible entre hilos)
#include "render/PerfilRendimiento.h"  // que maquina es esta y cuanto aguanta
#include "render/BordeVecinos.h"       // copia del borde de los 4 chunks vecinos
// --- Streaming de chunks (logica pura, sin OpenGL; ver tests/test_streaming.cpp) ---
#include "render/EstadoChunk.h"        // maquina de estados: en que punto esta un chunk
#include "render/PrioridadChunk.h"     // que chunk va primero: anillos + prediccion
#include "render/VigilanteChunk.h"     // ningun chunk se queda atascado + presupuesto
#include "render/RevisionMalla.h"      // una malla vieja no puede borrar una edicion nueva
#include "render/TexturaTuna.h"        // que imagen usa una tuna (precarga y mesher, misma lista)
#include "render/TinteBioma.h"         // el pasto toma el color de su bioma
#include "render/MataPasto.h"          // la mata 3D (hierba, helecho, hojitas) sobre cada bloque de pasto
#include "render/CespedDenso.h"         // 10 000 fibras por bloque de pasto, instancing por anillos
#include "render/MusgoEnredadera.h"     // musgo y enredaderas 3D en troncos, piedras y cuevas
#include "render/MusgoGPU.h"            // musgo y enredaderas: 9000 fibras en la GPU, formas y crecimiento en el shader
#include "render/CalidadAdaptativa.h"     // densidad de fibras que se adapta al tiempo de cuadro
#include "render/AguaTipo.h"           // mar, rio, lago, charco o estancada: color y transparencia del agua
#include "SueltoEnSuelo.h"             // piedritas y palos caidos: cuantos se ven = cuantos se recogen
#include "render/EspacioJugador.h"     // nada se materializa dentro del jugador
#include "terrain/Hidrografia.h"        // PHWE: que cuerpo de agua cubre cada columna, su superficie y su fondo
#include "Oleaje.h"                    // el oleaje del mar: niveles de agua que suben y bajan
#include "OceanoMundo.h"               // ⭐ el oceano nuevo: olas de Gerstner, luna, marea, mascara de mar
#include "render/OceanoGL.h"           // ⭐ la malla del oceano (muchos poligonos) que sigue a la camara
#include "terrain/Aparicion.h"         // donde aparece el jugador en un mundo nuevo: tierra firme
#include "Espuma.h"                    // la espuma: copos que van con la corriente y gotas que salpican
#include "render/Flora3D.h"            // las flores en 3D de verdad: tallo, hojas y petalos (2026-12-13)
#include "render/Follaje3D.h"          // las hojas de los arboles, hojas de verdad con sus ramitas (2026-12-13)
#include "FollajeArbol.h"              // las hojas ya no son bloques: el follaje del arbol (2026-12-20)
#include "CrecimientoArbol.h"          // los arboles de hoja ancha CRECEN (colonizacion del espacio, 2026-12-13)
#include "GranizoSuelo.h"
#include "render/ChorroAgua.h"              // el granizo se acumula en el suelo y se derrite en 10 min (2026-12-13)
#include "Chapuzon.h"                  // lo que salpica al caer al agua, por densidad y peso (2026-12-13)
#include "VHFE.h"                      // el motor hidraulico: volumen continuo, presion, regiones activas
#include "AguaFlujo.h"                 // las reglas del agua
#include "ui/Opciones.h"               // las 16 opciones del menu de pausa
#include "render/Atmosfera.h"           // los colores del cielo
#include "render/PencaDelJugador.h"    // ¿la penca la puso el jugador o un nopal?
#include "render/DistanciaVision.h"    // barra 2-100 y difuminado progresivo
#include "render/TerrenoGL.h"          // array de texturas + shader del terreno
#include "render/CieloBarato.h"        // el cielo a media resolucion (4 veces menos pixeles)
#include "render/PaseSaturacion.h"     // la saturacion, sobre la imagen entera
#include "render/NubesGL.h"            // las nubes: impostores de esfera
#include "render/Precipitacion.h"      // lluvia, granizo, nieve y polvo
#include "render/HojasSecas.h"         // hojas secas que caen y se amontonan
#include "Clima.h"                     // el tiempo que hace: lluvias y tormentas

// ⭐ FILTRADO ANISOTROPICO
//
// Con solo trilineal, el suelo visto en angulo (que es casi siempre: el
// jugador mira hacia delante, no hacia abajo) se emborrona a pocos metros,
// porque la GPU elige el mipmap por la direccion en la que la textura se
// comprime MAS. El anisotropico toma varias muestras a lo largo de esa
// direccion y deja la textura nitida hasta lejos. 8x es donde la mejora se
// deja de ver y lo que la HD 4000 sostiene sin notarse.
//
// Es una extension (GL_EXT_texture_filter_anisotropic); si el driver no la
// tiene no se hace nada. Solo tiene sentido en texturas con mipmaps.
inline void aplicarAnisotropia(GLenum destino) {
    static float maximo = -1.0f;
    if (maximo < 0.0f) {
        maximo = 0.0f;
        const char* ext = (const char*)glGetString(GL_EXTENSIONS);
        if (ext && std::strstr(ext, "GL_EXT_texture_filter_anisotropic"))
            glGetFloatv(0x84FF /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT */, &maximo);
    }
    if (maximo > 1.0f)
        glTexParameterf(destino, 0x84FE /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, maximo < 8.0f ? maximo : 8.0f);
}
// La saturacion de las opciones, aplicada a todo al final del frame.
inline Render::PaseSaturacion g_paseSaturacion;
// La hora del oleaje, UNA por cuadro (ver el pase del agua).
inline float g_tiempoDeOla = 0.0f;
// ⭐ EL OCEANO NUEVO (OceanoOlas.h, OceanoMundo.h, render/OceanoGL.h). La
// logica vive en "⭐ EL OCEANO: OLAS, LUNA Y MAREA" (junto a la espuma); aqui
// solo el estado, que tambien lo leen el pase del agua y la fisica.
inline bool g_oceanoActivo = false;            // VOXELWORLD_OCEANO=0 lo apaga
inline Oceano::Mascara g_oceanoMascara;
inline Oceano::Region g_oceanoRegion;
inline Oceano::Estado g_oceanoEstado;
inline Render::OceanoGL::Malla g_oceanoMalla;
inline float g_oceanoDerivaX = 0.0f, g_oceanoDerivaZ = 0.0f;   // lo que el mar arrastra al jugador (con inercia)
void dibujarOceanoEnPasada(float scrollU, float scrollV);         // (definida con el resto del oceano)
bool oceanoNivelBloque(BlockType b, int x, int y, int z, float& nivel);   // lo que llena el mar esa celda
// ¿Hay mar con olas en (x, z)? La misma cuenta que el shader (OceanoMundo.h).
inline bool oceanoAguaEn(double x, double z, Oceano::Agua& a) {
    return g_oceanoActivo && Oceano::aguaEn(g_oceanoMascara, g_oceanoRegion, g_oceanoEstado, x, z, a);
}
inline Render::CieloBarato g_cieloBarato;
// 0,5 mientras el cielo se dibuja reducido: los puntos (estrellas) se encogen
// lo mismo, para que al estirarlo no salgan el doble de gordos.
inline float g_escalaCielo = 1.0f;
// Cada cuanto se recalculan las nubes (segundos): ocho veces por segundo.
constexpr double NUBES_CADA_S_FABRICA = 0.125;
inline double NUBES_CADA_S = NUBES_CADA_S_FABRICA;   // OPCIONES lo ajusta
#include "BlockCompat.h"   // traduce IDs de mundos guardados con el orden viejo
#include "BloqueCompuesto.h" // bloques con estado y varias partes en un voxel
#include "WorldName.h"

// ============================================================================
// SISTEMA DE RAREZA DE MINERALES: RETIRADO CON LOS BLOQUES DE VETA
// ============================================================================
// Aqui vivian `enum MineralRarity`, `struct MineralInfo` y la tabla
// `MINERAL_DATA` con las siete vetas, su probabilidad y su franja de altura.
//
// Se borra entera por dos motivos, y el segundo es el importante:
//
//   1. Los bloques que describia ya no existen.
//   2. NADIE la leia. Verificado antes de borrarla: cero referencias a
//      MINERAL_DATA, MineralInfo, MineralRarity y RARITY_* en todo el arbol.
//      La generacion de vetas usaba GetOre() en DecorationSystem.h, con sus
//      propias cifras -- asi que esta tabla llevaba tiempo siendo una segunda
//      fuente de verdad que no gobernaba nada, del mismo tipo que las dos
//      tablas de drops que la auditoria ya senyalo.
//
// Los guijarros (BLOCK_PEDAZO_*) no pasaban por aqui: se siembran en la
// decoracion del terreno con su propio reparto por bioma.

inline void getBlockColor(BlockType type, float& r, float& g, float& b) {
    type = plantaSeca(type);
    if (Formas::esPieza(type)) type = Formas::materialBloque(type);   // el color de su material
    if (esNivelParcial(type)) type = bloqueBaseDe(type);
    // Una celda de capas (mixta o pila) toma el color de su capa de abajo.
    if (esCeldaDeCapas(type)) type = materialAbajo(type);

    // ⭐ UN BLOQUE COMPUESTO TOMA EL COLOR DE SU PLANTA
    //
    // Sin esto caia al default (blanco puro), asi que romper un maguey
    // soltaba una nube de particulas BLANCAS en vez de verdes -- se veia como
    // si estuviera hecho de nieve.
    if (Compuesto::esCompuesto(type)) {
        switch (Compuesto::familiaDe(type)) {
            case Compuesto::FAM_MAGUEY:
                // El verde azulado del agave, mas apagado que la hierba.
                r = 0.28f; g = 0.45f; b = 0.26f;
                return;
            case Compuesto::FAM_AGAVE_AZUL:
                // El azul plateado de la cera del tequilana. Le faltaba su
                // rama: caia al default y sus particulas salian BLANCAS, el
                // mismo sintoma que este bloque existe para evitar.
                r = 0.52f; g = 0.62f; b = 0.58f;
                return;
            case Compuesto::FAM_AGAVE_ABISAII:
                // Verde glauco: mas claro y mas gris que el pulquero, pero
                // sin llegar al azul del tequilana.
                r = 0.42f; g = 0.54f; b = 0.38f;
                return;
            case Compuesto::FAM_MAGUEY_ESPADIN:
                // Verde azulado y grisaceo: el de su hoja.
                r = 0.30f; g = 0.47f; b = 0.36f;
                return;
            case Compuesto::FAM_AGAVE_ALBOMARGINATA:
                // Verde con el amarillo palido de la linea central.
                r = 0.36f; g = 0.52f; b = 0.30f;
                return;
            case Compuesto::FAM_MAGUEY_SALMIANA:
                // Verde oscuro y grisaceo.
                r = 0.26f; g = 0.46f; b = 0.32f;
                return;
            case Compuesto::FAM_AGAVE_POTATORUM:
                // Glauco, casi plateado por la pruina.
                r = 0.46f; g = 0.60f; b = 0.56f;
                return;
            case Compuesto::FAM_AGAVE_KARWINSKII:
            case Compuesto::FAM_MAGUEY_MADRECUIXE:
            case Compuesto::FAM_MAGUEY_CUISHE:
            case Compuesto::FAM_MAGUEY_CIRIAL:
                // Verde azulado.
                r = 0.32f; g = 0.50f; b = 0.42f;
                return;
            case Compuesto::FAM_AGAVE_FOURCROYDES:
                // Verde grisaceo.
                r = 0.40f; g = 0.55f; b = 0.47f;
                return;
            case Compuesto::FAM_MAGUEY_TOBAZICHE:
                // Verde hondo, algo azulado.
                r = 0.30f; g = 0.50f; b = 0.38f;
                return;
            case Compuesto::FAM_AGAVE_AMERICANA:
                // Verde azulado, con su velo gris.
                r = 0.34f; g = 0.54f; b = 0.50f;
                return;
            case Compuesto::FAM_MAGUEY_SISAL:
                // Verde glauco: palido, tirando a gris azulado.
                r = 0.44f; g = 0.60f; b = 0.50f;
                return;
            case Compuesto::FAM_CRISTAL_MINERAL:
                switch (Mineral::especieDe(type)) {
                    case Mineral::CARBON:    r = 0.10f; g = 0.10f; b = 0.11f; return;
                    case Mineral::HEMATITA:  r = 0.42f; g = 0.22f; b = 0.20f; return;
                    case Mineral::MAGNETITA: r = 0.16f; g = 0.16f; b = 0.19f; return;
                    case Mineral::GOETHITA:  r = 0.38f; g = 0.25f; b = 0.12f; return;
                    case Mineral::LIMONITA:  r = 0.74f; g = 0.54f; b = 0.18f; return;
                    case Mineral::PIRITA:    r = 0.82f; g = 0.70f; b = 0.30f; return;
                    case Mineral::COBRE:     r = 0.72f; g = 0.42f; b = 0.28f; return;
                    case Mineral::SMITHSONITA: r = 0.40f; g = 0.72f; b = 0.66f; return;
                    case Mineral::HIERRO:    r = 0.50f; g = 0.36f; b = 0.30f; return;
                    case Mineral::VANADIO:   r = 0.36f; g = 0.30f; b = 0.38f; return;
                    case Mineral::MANGANESO: r = 0.26f; g = 0.20f; b = 0.28f; return;
                    case Mineral::COBALTO:   r = 0.26f; g = 0.30f; b = 0.72f; return;
                    default:                 r = 0.60f; g = 0.61f; b = 0.64f; return;     // los grises de metal
                }
            case Compuesto::FAM_PLANTA_FLOR:
                // El color de sus petalos si ya abrio; si no, el de la mata.
                if (!Compuesto::Flor::abierta(type)) { r = 0.30f; g = 0.55f; b = 0.25f; return; }
                switch (Compuesto::Flor::especieDe(type)) {
                    case Compuesto::Flor::CEMPASUCHIL: r = 0.98f; g = 0.55f; b = 0.05f; return;
                    case Compuesto::Flor::NOCHEBUENA:  r = 0.86f; g = 0.08f; b = 0.10f; return;
                    case Compuesto::Flor::COSMOS:      r = 0.88f; g = 0.20f; b = 0.60f; return;
                    default:                           r = 0.82f; g = 0.12f; b = 0.34f; return;
                }
            case Compuesto::FAM_NOPAL:
                // El verde del cladodio de Opuntia: mas vivo y amarillento que
                // el del agave. Es el mismo que ya usan los IDs del enum
                // (BLOCK_NOPAL_CLADODIO), y se repite aqui a proposito para que
                // la mata compuesta y la penca suelta no se vean de dos colores.
                r = 0.35f; g = 0.62f; b = 0.30f;
                return;
            default:
                break;
        }
    }
    switch (type) {
        case BLOCK_GRASS:     r = 0.3f; g = 0.8f; b = 0.2f; break;
        case BLOCK_DIRT:      r = 0.6f; g = 0.4f; b = 0.2f; break;
        case BLOCK_STONE:     r = 0.5f; g = 0.5f; b = 0.5f; break;
        case BLOCK_WOOD:      r = 0.4f; g = 0.25f; b = 0.1f; break;   // pino
        case BLOCK_LEAVES:    r = 0.2f; g = 0.6f; b = 0.2f; break;    // pino
        case BLOCK_WOOD_ENCINO:   r = 0.45f; g = 0.30f; b = 0.14f; break;
        case BLOCK_LEAVES_ENCINO: r = 0.25f; g = 0.55f; b = 0.18f; break;
        case BLOCK_WOOD_OYAMEL:   r = 0.35f; g = 0.22f; b = 0.12f; break;
        case BLOCK_LEAVES_OYAMEL: r = 0.16f; g = 0.45f; b = 0.28f; break;
        // Ocote: corteza cafe oscuro en placas y acicula verde azulada.
        case BLOCK_WOOD_OCOTE:        r = 0.30f; g = 0.19f; b = 0.11f; break;
        case BLOCK_WOOD_OCOTE_DENTRO: r = 0.72f; g = 0.52f; b = 0.26f; break;
        case BLOCK_LEAVES_OCOTE:
        case BLOCK_LEAVES_OCOTE_RAMA: r = 0.20f; g = 0.44f; b = 0.32f; break;
        // El ocote CHINO: corteza mas rojiza y corte mas oscuro y cerrado.
        case BLOCK_WOOD_OCOTE_CHINO:        r = 0.34f; g = 0.17f; b = 0.10f; break;
        case BLOCK_WOOD_OCOTE_CHINO_DENTRO: r = 0.55f; g = 0.33f; b = 0.19f; break;
        case BLOCK_LEAVES_OCOTE_CHINO:
        case BLOCK_LEAVES_OCOTE_CHINO_RAMA: r = 0.17f; g = 0.40f; b = 0.27f; break;
        // ⭐ LOS CUATRO PINOS NUEVOS.
        // Colores de respaldo: solo se ven si falta la textura, pero cada uno
        // lleva el suyo porque de lo contrario caerian al gris del `default` y
        // un fallo de carga dejaria cuatro arboles identicos y sin color.
        // El patula: corteza rojiza papiracea, acicula larga verde claro.
        case BLOCK_WOOD_PARKINSONIA:        r = 0.42f; g = 0.50f; b = 0.24f; break;
        case BLOCK_WOOD_PARKINSONIA_DENTRO: r = 0.80f; g = 0.72f; b = 0.46f; break;
        case BLOCK_LEAVES_PARKINSONIA:      r = 0.36f; g = 0.56f; b = 0.20f; break;
        case BLOCK_PLANKS_PARKINSONIA:      r = 0.78f; g = 0.66f; b = 0.40f; break;
        case BLOCK_WOOD_GUAYACAN:           r = 0.44f; g = 0.38f; b = 0.30f; break;
        case BLOCK_WOOD_GUAYACAN_DENTRO:    r = 0.46f; g = 0.36f; b = 0.16f; break;
        case BLOCK_LEAVES_GUAYACAN:         r = 0.18f; g = 0.42f; b = 0.18f; break;
        case BLOCK_PLANKS_GUAYACAN:         r = 0.42f; g = 0.32f; b = 0.16f; break;
        case BLOCK_BASALTO:                 r = 0.20f; g = 0.20f; b = 0.22f; break;
        case BLOCK_PLANKS_MEZQUITE:        r = 0.62f; g = 0.30f; b = 0.14f; break;
        case BLOCK_WOOD_DALBERGIA:         r = 0.42f; g = 0.26f; b = 0.20f; break;
        case BLOCK_WOOD_DALBERGIA_DENTRO:  r = 0.74f; g = 0.30f; b = 0.28f; break;
        case BLOCK_LEAVES_DALBERGIA:       r = 0.26f; g = 0.48f; b = 0.16f; break;
        case BLOCK_PLANKS_DALBERGIA:       r = 0.62f; g = 0.20f; b = 0.16f; break;
        case BLOCK_WOOD_CAMPECHE:          r = 0.40f; g = 0.28f; b = 0.24f; break;
        case BLOCK_WOOD_CAMPECHE_DENTRO:   r = 0.26f; g = 0.30f; b = 0.56f; break;
        case BLOCK_LEAVES_CAMPECHE:        r = 0.24f; g = 0.46f; b = 0.14f; break;
        case BLOCK_PLANKS_CAMPECHE:        r = 0.36f; g = 0.14f; b = 0.26f; break;
        case BLOCK_WOOD_MEZQUITE:        r = 0.36f; g = 0.24f; b = 0.17f; break;
        case BLOCK_WOOD_MEZQUITE_DENTRO: r = 0.72f; g = 0.42f; b = 0.20f; break;
        case BLOCK_LEAVES_MEZQUITE:      r = 0.24f; g = 0.42f; b = 0.18f; break;
        case BLOCK_WOOD_PATULA:        r = 0.45f; g = 0.24f; b = 0.15f; break;
        case BLOCK_WOOD_PATULA_DENTRO: r = 0.76f; g = 0.58f; b = 0.34f; break;
        case BLOCK_LEAVES_PATULA:      r = 0.22f; g = 0.46f; b = 0.26f; break;
        case BLOCK_PLANKS_PATULA:      r = 0.74f; g = 0.55f; b = 0.33f; break;
        // El piñonero: corteza gris agrietada, acicula corta verde azulada.
        case BLOCK_WOOD_PINONERO:        r = 0.38f; g = 0.33f; b = 0.27f; break;
        case BLOCK_WOOD_PINONERO_DENTRO: r = 0.78f; g = 0.63f; b = 0.42f; break;
        case BLOCK_LEAVES_PINONERO:      r = 0.28f; g = 0.44f; b = 0.34f; break;
        case BLOCK_PLANKS_PINONERO:      r = 0.76f; g = 0.60f; b = 0.40f; break;
        // El de las alturas: corteza gruesa y oscura, acicula verde intenso.
        case BLOCK_WOOD_ALTURAS:        r = 0.26f; g = 0.20f; b = 0.15f; break;
        case BLOCK_WOOD_ALTURAS_DENTRO: r = 0.70f; g = 0.52f; b = 0.30f; break;
        case BLOCK_LEAVES_ALTURAS:      r = 0.16f; g = 0.38f; b = 0.23f; break;
        case BLOCK_PLANKS_ALTURAS:      r = 0.68f; g = 0.50f; b = 0.30f; break;
        // El pseudostrobus: corteza lisa pardo grisacea, acicula colgante.
        case BLOCK_WOOD_PSEUDOSTROBUS:        r = 0.36f; g = 0.28f; b = 0.21f; break;
        case BLOCK_WOOD_PSEUDOSTROBUS_DENTRO: r = 0.80f; g = 0.64f; b = 0.40f; break;
        case BLOCK_LEAVES_PSEUDOSTROBUS:      r = 0.20f; g = 0.42f; b = 0.28f; break;
        case BLOCK_PLANKS_PSEUDOSTROBUS:      r = 0.78f; g = 0.62f; b = 0.38f; break;
        case BLOCK_SAND:      r = 0.9f; g = 0.85f; b = 0.6f; break;
        case BLOCK_WATER:     r = 0.2f; g = 0.4f; b = 0.8f; break;
        case BLOCK_TALLGRASS: r = 0.4f; g = 0.9f; b = 0.3f; break;
        case BLOCK_BEDROCK:   r = 0.2f; g = 0.2f; b = 0.2f; break;
        case BLOCK_GRAVEL:    r = 0.5f; g = 0.5f; b = 0.5f; break;
        case BLOCK_CLAY:      r = 0.62f; g = 0.65f; b = 0.70f; break; // Arcilla - gris azulado
        case BLOCK_ORANGE_FLOWER: r = 1.0f; g = 0.6f; b = 0.0f; break; // Color naranja
        case BLOCK_SNOW:      r = 0.95f; g = 0.95f; b = 1.0f; break;  // Color blanco con tono azul
        case BLOCK_GRANIZO:   r = 0.88f; g = 0.93f; b = 1.0f; break;  // hielo, algo mas azul
        case BLOCK_COBBLESTONE: r = 0.4f; g = 0.4f; b = 0.4f; break;  // Gris oscuro
        case BLOCK_PLANKS:    r = 0.6f; g = 0.4f; b = 0.2f; break;    // Marrón claro
        case BLOCK_PLANKS_ENCINO: r = 0.55f; g = 0.36f; b = 0.18f; break; // Encino - algo más oscuro
        case BLOCK_PLANKS_OYAMEL: r = 0.68f; g = 0.50f; b = 0.30f; break; // Oyamel - más claro
        case BLOCK_PLANKS_OCOTE:  r = 0.74f; g = 0.55f; b = 0.28f; break; // Ocote - ámbar resinoso
        case BLOCK_LIMESTONE: r = 0.85f; g = 0.83f; b = 0.75f; break;  // Caliza - crema
        case BLOCK_CLAY_DIRT: r = 0.52f; g = 0.40f; b = 0.28f; break;  // Tierra arcillosa
        case BLOCK_CLAY_SAND: r = 0.80f; g = 0.72f; b = 0.55f; break;  // Arena arcillosa
        case BLOCK_NOPAL_BASE_PASTO:
        case BLOCK_NOPAL_BASE_TIERRA:
        case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA:
        case BLOCK_NOPAL_BASE_A_ARCILLA:
        case BLOCK_NOPAL_TALLO:
        case BLOCK_NOPAL_CLADODIO:
        case BLOCK_NOPAL_CLADODIO_X2:
        case BLOCK_NOPAL_CLADODIO_X3:
        case BLOCK_NOPAL_CLADODIO_Z2:
        case BLOCK_NOPAL_CLADODIO_Z3:
        case BLOCK_NOPAL_CLADODIO_DIAG: r = 0.35f; g = 0.62f; b = 0.30f; break; // Verde nopal
        case BLOCK_RAMA_PINO:
        case BLOCK_RAMA_ENCINO:
        case BLOCK_RAMA_OYAMEL:
        case BLOCK_RAMA_OCOTE: r = 0.34f; g = 0.22f; b = 0.12f; break; // Corteza
        case BLOCK_RAIZ_PEQUENA:
        case BLOCK_RAIZ_MEDIANA:
        case BLOCK_RAIZ_GRANDE:
        case BLOCK_RAIZ_ENORME: r = 0.28f; g = 0.19f; b = 0.10f; break; // Raiz
        case BLOCK_NOPAL_MOJADO: r = 0.24f; g = 0.55f; b = 0.22f; break; // Mojado
        case BLOCK_NOPAL_TIRAS:  r = 0.26f; g = 0.60f; b = 0.24f; break;
        case BLOCK_NOPAL_SIN_BABA: r = 0.30f; g = 0.66f; b = 0.28f; break;
        case BLOCK_NOPAL_BABA:   r = 0.55f; g = 0.80f; b = 0.45f; break;
        case BLOCK_IXTLE_TALLO:
        case BLOCK_IXTLE_TALLO_ARENA: r = 0.22f; g = 0.42f; b = 0.14f; break;
        case BLOCK_IXTLE_PEQUENA:
        case BLOCK_IXTLE_GRANDE:
        case BLOCK_IXTLE_ENORME: r = 0.18f; g = 0.36f; b = 0.11f; break;
        case BLOCK_PEDAZO_PIEDRA: r = 0.33f; g = 0.32f; b = 0.33f; break;
        case BLOCK_PEDAZO_GRAVA:  r = 0.42f; g = 0.40f; b = 0.38f; break;
        case BLOCK_PEDAZO_PEDERNAL: r = 0.16f; g = 0.15f; b = 0.16f; break;
        case BLOCK_PEDAZO_OBSIDIANA:
        case BLOCK_OBSIDIANA_AFILADA: r = 0.06f; g = 0.05f; b = 0.08f; break;     // negro vidrioso
        case BLOCK_PEDAZO_CALIZA: r = 0.72f; g = 0.70f; b = 0.62f; break;
        case BLOCK_PEDAZO_TIERRA: r = 0.45f; g = 0.32f; b = 0.20f; break;
        case BLOCK_PEDAZO_COBRE:  r = 0.60f; g = 0.30f; b = 0.18f; break;
        // Los tres hierros: del ocre de la limonita al rojo del hematite.
        case BLOCK_PEDAZO_GOETHITA: r = 0.45f; g = 0.28f; b = 0.14f; break;
        case BLOCK_PEDAZO_HEMATITE: r = 0.52f; g = 0.20f; b = 0.16f; break;
        case BLOCK_PEDAZO_LIMONITA: r = 0.72f; g = 0.52f; b = 0.20f; break;
        case BLOCK_PEDAZO_NIEVE:  r = 0.94f; g = 0.96f; b = 0.99f; break;
        case BLOCK_IXTLE_HOJA:
        case BLOCK_IXTLE_PUNTA:
        case BLOCK_IXTLE_CON_HIERBA:
        case BLOCK_IXTLE_CON_FLOR:
        case BLOCK_IXTLE_DOBLE:  r = 0.18f; g = 0.36f; b = 0.11f; break;
        case BLOCK_TUNA:      r = 0.42f; g = 0.66f; b = 0.30f; break; // Tuna verde
        case BLOCK_TUNA_AMARILLA: r = 0.93f; g = 0.74f; b = 0.19f; break;
        case BLOCK_TUNA_ROJA: r = 0.78f; g = 0.20f; b = 0.20f; break;
        // Los seis colores de las vetas (carbon, hierro, oro, plata, diamante y
        // desecho) estaban aqui. Retirados con sus bloques: un ID reservado que
        // llegase a esta funcion cae por el default, y de todas formas no llega
        // -- al cargar el chunk ya es piedra.
        case BLOCK_LAVA:      r = 1.0f; g = 0.4f; b = 0.0f; break;    // Naranja brillante (lava)
        case BLOCK_DIRT_POWDER: r = 0.7f; g = 0.5f; b = 0.3f; break;  // Polvo de tierra - marrón claro
        case BLOCK_STICK:     r = 0.6f; g = 0.4f; b = 0.2f; break;    // Palo - marrón
        case BLOCK_HOE:       r = 0.5f; g = 0.3f; b = 0.15f; break;   // Hoz - marrón oscuro
        case BLOCK_COAL_ITEM: r = 0.1f; g = 0.1f; b = 0.1f; break;    // Carbón - negro
        case BLOCK_RAW_ZINC:  r = 0.7f; g = 0.75f; b = 0.8f; break;   // Zinc crudo - gris azulado
        case BLOCK_RAW_COPPER: r = 0.9f; g = 0.5f; b = 0.3f; break;   // Cobre crudo - naranja rojizo
        default:              r = 1.0f; g = 1.0f; b = 1.0f; break;
    }
}

// ============================================================================
// VEGETACIÓN EN CRUZ (sprites)
// ============================================================================
// Bloques que NO se dibujan como cubo, sino como dos quads verticales
// cruzados en X. Se define en un solo sitio para que el mesher, la colisión
// y el resto del motor coincidan siempre.
// El NOPAL tambien se dibuja como sprite, pero con GROSOR: en vez de dos
// planos cruzados de espesor cero, sus quads se separan 5 pixeles (5/16 de
// bloque), asi que la planta tiene volumen real al mirarla de lado.
inline bool isNopal(BlockType type) {
    type = plantaSeca(type);
    return type == BLOCK_NOPAL_BASE_PASTO ||
           type == BLOCK_NOPAL_BASE_TIERRA ||
           type == BLOCK_NOPAL_BASE_ARENA ||
           type == BLOCK_NOPAL_BASE_T_ARCILLA ||
           type == BLOCK_NOPAL_BASE_A_ARCILLA ||
           type == BLOCK_NOPAL_TALLO ||
           esCladodio(type) ||
           esNopalDeCastilla(type) ||
           type == BLOCK_NOPAL_MOJADO;
}

// Las BASES y el TALLO son bloques COMPLETOS (solidos, con sus seis caras).
// Solo el CLADODIO es un sprite 3D atravesable.
inline bool isNopalSolido(BlockType type) {
    return isNopal(type) && !esCladodio(type);
}

bool isRama(BlockType type);   // definida mas abajo

bool isCrossSpriteCalculo(BlockType type);
// Con memoria: es pura y el mallador la llama por celda y vecino (ver MemoBloque).
inline bool isCrossSprite(BlockType type) {
    static MemoBloque::Tabla m;
    return m((int)type, [type] { return isCrossSpriteCalculo(type); });
}
inline bool isCrossSpriteCalculo(BlockType type) {
    type = plantaSeca(type);
    // Las ramas tienen su propia geometria en el mesher, pero comparten con
    // los sprites que NO llenan el voxel: no tapan las caras del vecino y se
    // pueden atravesar.
    if (isRama(type) || esRaiz(type)) return true;
    // Una flor no llena su celda ni frena a nadie.
    if (Compuesto::Flor::esFlor(type)) return true;
    // Un cristal de mineral tampoco: sobresale de la roca en una casilla de aire.
    if (Mineral::esCristal(type)) return true;
    // Hierba corta, CLADODIO y FRUTO del nopal. Las bases y el tallo del
    // nopal son bloques completos, no sprites. BLOCK_ORANGE_FLOWER se retiró.
    // ⭐ LAS ACICULAS DEL OCOTE, LAS DOS ESPECIES.
    //
    // Dejaron de ser cubos: ahora son mechones 2.5D repartidos por la celda
    // (ver AciculaOcote.h). Como cualquier sprite, no llenan el voxel, no
    // tapan las caras del vecino y se atraviesan -- que es lo que hace que una
    // copa de pino deje pasar la luz en vez de ser una pared verde.
    //
    // Las variantes _RAMA ya entraban por esCompartido(), pero se nombran
    // igual: quien lea esto no tiene por que saber ese detalle.
    if (Acicula::esAciculaOcote(type)) return true;

    return type == BLOCK_TALLGRASS ||
           // Del ixtle solo la HOJA y la PUNTA son sprites. El TALLO es el
           // SUELO de la mata: un bloque macizo con sus seis caras.
           esIxtleHoja(type) || type == BLOCK_IXTLE_PUNTA ||
           esCompartido(type) || esGuijarro(type) ||
           esCladodio(type) ||
           esNopalDeCastilla(type) ||
           type == BLOCK_NOPAL_MOJADO ||
           type == BLOCK_NOPAL_TIRAS ||
           type == BLOCK_NOPAL_SIN_BABA ||
           esPiezaPosada(type) ||
           type == BLOCK_NOPAL_BABA ||
           // La penca SECA es la misma pieza que la mojada, solo que sin
           // agua: mismo sprite, otra textura.
           type == BLOCK_NOPAL_SECO ||
           // La punta gruesa del maguey maduro y el tocon que queda al
           // caparla son parte de la planta: sprites, no cubos.
           type == BLOCK_MAGUEY_PUNTA ||
           type == BLOCK_MAGUEY_HUECO ||
           type == BLOCK_AGUAMIEL ||
           esTuna(type);
}

// ⭐ PUENTE PARA LA FISICA DE CAIDA
//
// FisicaCaida.h declara Fisica::isCrossSprite porque esSueloFirme() la
// necesita para excluir la vegetacion, pero no puede incluir main.cpp. El
// JUEGO la resuelve aqui, reenviando a la de arriba; los TESTS aportan la
// suya (ver tests/test_derrumbe.cpp).
//
// Es una linea de reenvio y no un `using` porque la declaracion vive dentro
// del namespace: el enlazador busca el simbolo Fisica::isCrossSprite y aqui
// es donde se le da cuerpo.
namespace Fisica {
    inline bool isCrossSprite(BlockType type) { return ::isCrossSprite(type); }

    // Mismo puente para las ramas: aplastablePorArbol() las necesita para no
    // machacar el ramaje del propio arbol al aterrizar.
    inline bool esRamaParaFisica(BlockType type) { return ::isRama(type); }
}

// Suelos en los que arraiga el NOPAL: cualquier terreno natural blando.
// Se define por EXCLUSION (todo menos roca y minerales) para que un bloque
// natural nuevo herede el comportamiento sin tener que acordarse de anadirlo.
inline bool esSueloParaNopal(BlockType type) {
    // ⭐ UN NIVEL PARCIAL SIRVE DE SUELO IGUAL QUE SU BLOQUE ENTERO
    //
    // Una capa de tierra de 8 px sigue siendo tierra: si no se tradujera
    // aqui, las plantas dejarian de crecer justo donde el terreno tiene
    // relieve fino, que es casi todas partes.
    if (esNivelParcial(type)) type = bloqueBaseDe(type);
    // En una celda de capas la planta se apoya en la capa de ARRIBA, la que
    // toca el aire.
    if (esCeldaDeCapas(type)) type = materialArriba(type);
    switch (type) {
        // Roca y minerales: el nopal NO crece aqui.
        case BLOCK_STONE:
        case BLOCK_COBBLESTONE:
        case BLOCK_LIMESTONE:
        case BLOCK_BEDROCK:
        // Los seis minerales de veta estaban listados aqui uno por uno. Ya no
        // hace falta: retirados, y lo que ocupaba su sitio en el terreno de los
        // mundos guardados es BLOCK_STONE, que es el primer caso de esta lista.
        // Tampoco en lo que no es suelo.
        case BLOCK_AIR:
        case BLOCK_WATER:
        case BLOCK_LAVA:
        case BLOCK_SNOW:
        case BLOCK_TALLGRASS:
        case BLOCK_NOPAL_BASE_PASTO:
        case BLOCK_NOPAL_BASE_TIERRA:
        case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA:
        case BLOCK_NOPAL_BASE_A_ARCILLA:
        case BLOCK_NOPAL_TALLO:
        case BLOCK_NOPAL_CLADODIO:
        // Ni sobre madera, hojas o construcciones.
        case BLOCK_WOOD:
        case BLOCK_WOOD_ENCINO:
        case BLOCK_WOOD_OYAMEL:
        case BLOCK_LEAVES:
        case BLOCK_LEAVES_ENCINO:
        case BLOCK_LEAVES_OYAMEL:
        case BLOCK_PLANKS:
        case BLOCK_PLANKS_ENCINO:
        case BLOCK_PLANKS_OYAMEL:
        // El ocote, igual: un nopal no arraiga en madera. Va aqui porque el
        // `default` de abajo dice que si, asi que olvidar una especie la
        // convierte en maceta.
        case BLOCK_WOOD_OCOTE:
        case BLOCK_WOOD_OCOTE_DENTRO:
        case BLOCK_LEAVES_OCOTE:
        case BLOCK_PLANKS_OCOTE:
        case BLOCK_PLANKS_PATULA: case BLOCK_PLANKS_PINONERO: case BLOCK_PLANKS_ALTURAS:
        case BLOCK_PLANKS_PSEUDOSTROBUS: case BLOCK_PLANKS_MEZQUITE: case BLOCK_PLANKS_DALBERGIA:
        case BLOCK_PLANKS_CAMPECHE: case BLOCK_PLANKS_PARKINSONIA: case BLOCK_PLANKS_GUAYACAN:
        case BLOCK_BRICKS:
        case BLOCK_GLASS:
            return false;

        // Pasto, tierra, arena, grava, arcilla, tierra/arena arcillosa...
        default:
            return true;
    }
}

// ============================================================================
// FORMAS DE CONEXION DEL CLADODIO
// ============================================================================
// Un cladodio no es una pieza suelta: se une a los cladodios, al tallo y a
// los frutos que tiene alrededor, y su geometria cambia en consecuencia. De
// ahi salen las 600 formas distintas:
//
//   100 PATRONES DE VECINDAD x 6 ORIENTACIONES = 600
//
// El patron sale de que vecinos hay conectados (6 direcciones -> 64
// combinaciones) combinado con la variante de crecimiento del propio bloque
// (2 por combinacion, salvo en las que no admiten variante), lo que da los
// 100 patrones. La orientacion son los 3 ejes x 2 sentidos.
//
// El resultado es DETERMINISTA: la misma posicion da siempre la misma forma,
// asi que la planta no parpadea al reconstruirse el chunk.
struct NopalForma {
    // Conexiones con los SEIS vecinos. Un cladodio puede unirse a los seis a
    // la vez, y de esa combinacion sale su forma.
    bool uneXp, uneXm;       // este / oeste
    bool uneZp, uneZm;       // sur / norte
    bool uneArriba, uneAbajo;

    // Caja del bloque cuando NO hay continuacion por ese lado. Segun la
    // orientacion, la penca es una losa vertical (fina en X o en Z), una losa
    // horizontal (fina en Y) o un bloque achatado.
    float minX, maxX, minY, maxY, minZ, maxZ;

    bool ejeX;               // compatibilidad: la penca se alarga en X
    bool unePlus, uneMenos;  // compatibilidad: continua por el eje largo
    int  patron;             // 0..99
    int  orientacion;        // 0..5
    int  forma;              // 0..599
    BlockType tipo;          // que variante de penca es (apilada, diagonal...)

    // Inclinacion de la penca diagonal: cuanto se desplaza su parte alta
    // respecto a la baja, en fraccion de bloque. 0 = recta.
    float inclina;
    bool  inclinaEnX;        // se dobla en X (true) o en Z (false)

    // Rumbo de la penca en el plano horizontal, en 8 direcciones:
    //   0 N   1 NE   2 E   3 SE   4 S   5 SO   6 O   7 NO
    int giro;

    // Progreso de la caida: 0 = de pie, 1 = tumbada del todo, -1 = quieta.
    float cayendo;

    // ⭐ CUBO TOTAL. PEDIDO: "cambia que los nopales de Castilla sean cubos
    // totales con espinas realistas". Las piezas de la PLANTA (cladodios y
    // pencas) llenan su casilla entera; ver nopalEsCuboTotal.
    bool cuboTotal;

    // ========================================================================
    // VARIACION DE SILUETA: CADA PENCA CON SU PROPIA FORMA
    // ========================================================================
    // Antes el perfil obovado era una tabla `static const` en el mesher,
    // IDENTICA en las 609 plantas del mundo. La silueta era botanicamente
    // correcta pero clonada: una nopalera se veia como el mismo recorte
    // repetido, que a distancia se lee como un patron y rompe el realismo
    // justo donde mas se nota, en el conjunto.
    //
    // En la planta real la variacion es grande y esta MEDIDA: largo 37.13 cm
    // con desviacion estandar 5.23, ancho 16.64 con DE 2.89 (n=108,
    // Ramirez-Castano et al. 2023). O sea un +-14% en largo y +-17% en ancho
    // de un cladodio a otro, sin contar que unos son mas obovados y otros casi
    // elipticos.
    //
    // Estos tres numeros salen del hash de la posicion, asi que son estables
    // (no bailan al recargar el chunk) pero distintos en cada penca.

    // Escala del ancho maximo, ~0.83..1.17 (la DE medida del ancho).
    float escalaAncho;

    // Donde cae el punto MAS ANCHO a lo largo de la penca, 0..1 desde la base.
    // Medido 0.58-0.60; aqui se reparte 0.50..0.68 para que convivan pencas
    // claramente obovadas (punto alto) con otras casi elipticas (punto medio).
    float alturaMaxAncho;

    // Cuanto se cierra el cuello de insercion, ~0.18..0.34 del ancho maximo
    // (medido 20-30%). Es el rasgo que mas distingue una penca de un cubo.
    float cuello;

    // Angulo de giro real en el plano, en radianes. Distinto de `giro`: ese es
    // un rumbo de 8 pasos que solo desplazaba las rodajas; este ROTA de verdad
    // las cuatro esquinas de cada rodaja, asi que la penca puede quedar
    // cruzada a 23 grados y no solo a 0 o 45.
    float anguloY;
};

// Texturas que pueden dibujarse giradas. Se llena en la precarga y solo se
// consulta durante el mallado (ver emitQuad).
inline std::set<GLuint> g_texturasGirables;

// Reloj del mundo, en segundos de juego. Se declara aqui porque la
// animacion de caida de la penca lo necesita y va antes en el archivo.
inline double g_tiempoJugadoSegundos = 0.0;

// Los golpes a un animal, para que el brazo elija su animacion (ver
// ModeloJugador::aplicarDisparo). Los cuenta updateMining al acertar.
inline int g_golpesAAnimal = 0;
// Las veces que se recogio algo con F: el brazo hace el gesto de recoger.
inline int g_recogidas = 0;

// ============================================================================
// CICLO DE DIA Y NOCHE
// ============================================================================
// Un dia completo dura 24 minutos reales: 12 de luz y 12 de oscuridad. Como
// el dia del juego tiene 24 horas, cada MINUTO real es una HORA de juego.
//
//     minuto  0 -> las 00:00, medianoche
//     minuto  6 -> las 06:00, amanece
//     minuto 12 -> las 12:00, mediodia
//     minuto 18 -> las 18:00, anochece
//
// EL RELOJ ES DEL MUNDO, NO DEL JUGADOR.
//
// Antes la hora se sacaba de `tiempoJugadoSegundos`, el contador que tambien
// da los corazones. Eso ataba dos cosas independientes: al cargar una partida
// con muchas horas jugadas, la hora del mundo salia de donde tocase.
//
// Ahora hay un reloj propio, `g_horaDelMundoSegundos`, que:
//   - arranca SIEMPRE de dia en un mundo nuevo (ver HORA_DE_INICIO),
//   - avanza solo mientras se juega en ese mundo,
//   - se guarda y se carga en el level.dat DE ESE mundo.
//
// Asi dos partidas pueden estar a horas distintas y ninguna hereda la del
// otro mundo ni la del contador de vida.
constexpr double MINUTOS_POR_DIA = 24.0;                     // 12 dia + 12 noche
constexpr double SEGUNDOS_POR_DIA = MINUTOS_POR_DIA * 60.0;  // 1440 s

// A que hora empieza un mundo recien creado: las 07:00.
//
// Es el primer instante de PLENO DIA. A las 6 el sol aun esta saliendo y la
// luz va a la mitad (0.50 medido), asi que el mundo abriria en penumbra; a
// las 7 la luz ya vale 1.0 y queda la jornada entera por delante, en vez de
// empezar a mediodia y perder media tarde.
constexpr double HORA_DE_INICIO = 7.0;

// El reloj del mundo, en segundos de juego desde la medianoche del dia 0.
// Empieza de dia; al cargar una partida se sobrescribe con la hora guardada.
inline double g_horaDelMundoSegundos = HORA_DE_INICIO / 24.0 * SEGUNDOS_POR_DIA;

// ============================================================================
// ⭐ EL RELOJ DE LAS ANIMACIONES, QUE SE PARA EN PAUSA
// ============================================================================
// Las animaciones visuales (el scroll del agua, las olas) se calculaban desde
// `glfwGetTime()`, el reloj absoluto de la aplicacion. Eso significa que seguian
// corriendo con el juego pausado: se abria el menu y el mar continuaba
// desplazandose de fondo.
//
// Este reloj solo avanza mientras se juega. Al pausar se congela y al reanudar
// sigue donde estaba, sin el salto que daria volver a un reloj absoluto (que
// habria acumulado todo el tiempo de la pausa).
//
// No sustituye a `g_horaDelMundoSegundos`: aquel es la HORA del mundo (se
// guarda con la partida, decide si es de dia o de noche); este es solo un
// contador monotono para animar, y no se guarda.
inline double g_relojMundo = 0.0;

// ⭐ EL MODO DE JUEGO, ACCESIBLE DESDE ABAJO DEL ARCHIVO.
//
// `GameState::currentGameMode` es el dato bueno, pero GameState se define muy
// abajo en este archivo y la fisica del jugador --que necesita saber si se
// puede volar-- esta por encima. Esta copia se mantiene al dia desde el unico
// sitio donde el modo cambia (al entrar a un mundo).
//
// 0 = supervivencia, 1 = creativo. Mismo criterio que currentGameMode.
inline int g_modoJuegoActual = 0;

// ⭐ LO QUE MARCA LA BARRA DE DISTANCIA, ACCESIBLE DESDE EL RENDER.
//
// Mismo motivo que g_modoJuegoActual: `GameState::renderDistance` es el dato
// bueno, pero GameState se define mucho mas abajo que World::render, que es
// quien necesita saber la barra para calcular el difuminado por distancia.
//
// Se mantiene al dia desde los tres sitios donde la barra cambia (arrastre,
// clic y carga de world.cfg).
inline int g_barraDistancia = 8;

// Las opciones del menu de pausa. Se guardan aparte de los mundos, en
// %LOCALAPPDATA%\VoxelWorld\opciones.txt (la distancia no: va con cada mundo).
inline Opciones::Valores g_opciones;
// Atajos para leer una opcion donde se usa: un porcentaje como factor (100 %
// = 1), un SI/NO como bool y un numero tal cual.
inline float opF(int id) { return Opciones::f(g_opciones, id); }
inline bool opSi(int id) { return Opciones::si(g_opciones, id); }
inline int opN(int id) { return g_opciones[id]; }
inline std::string rutaOpciones() {
    const char* base = getenv("LOCALAPPDATA");
    return (base && *base) ? std::string(base) + "\\VoxelWorld\\opciones.txt"
                           : std::string("opciones.txt");
}

// ============================================================================
// ⭐ ESTA ESCRITURA LA HA HECHO EL JUGADOR
// ============================================================================
// Por `World::setBlock` pasa TODO lo que modifica el mundo: el jugador
// colocando y rompiendo, pero tambien el agua fluyendo, las plantas creciendo,
// los bloques que caen y la generacion de terreno en los workers.
//
// Solo lo del jugador merece adelantar en la cola de mallado. El resto son
// decenas de escrituras por segundo: marcarlas todas como urgentes vaciaria el
// significado de la marca -- si todo es urgente, nada lo es.
//
// `thread_local` porque la generacion llama a setBlock desde los hilos de
// trabajo, y alli tiene que valer false siempre.
inline thread_local bool t_accionDelJugador = false;

// Coste medio de recalcular la luz al modificar un bloque. Sale en [STREAM] y
// es la telemetria que delato los dos cuellos de esta ruta: la costura (4,2 ms,
// ahora aplazada) y la busqueda del techo de zona (que ahora usa la paleta).
inline long long g_usLuzLocal = 0, g_nLuzLocal = 0;

// ⭐ CUANTO TARDA EN VERSE LO QUE EL JUGADOR ROMPE O COLOCA.
//
// Telemetria permanente: es la medida directa del sintoma "rompo un bloque y
// tarda en aparecer". Sale en [STREAM] y fue lo que delato el bug de los
// descartes (el 61% de estas mallas se tiraba y habia que rehacerla).
//
// `descUrg` es el contador que importa vigilar: si vuelve a subir, el ciclo de
// descarte ha vuelto.
inline double    g_msEsperaJugador = 0.0, g_msPeorEsperaJugador = 0.0;
inline long long g_nEsperaJugador  = 0, g_nEsperaPorTextura = 0;
inline long long g_nDescarteUrgente = 0;

// Mallas que llegaron describiendo un contenido ya superado: el jugador
// escribio mientras el worker trabajaba. No es un error -- la malla se integra
// igual y el chunk se remalla -- pero si sube mucho indica que la ventana entre
// encolar y entregar se ha hecho demasiado larga.
inline long long g_nMallaDesfasada = 0;

// ⭐ POR QUE UN CHUNK NO SE FUNDE EN UN SOLO RANGO DE DIBUJO.
//
// Fundir exige que TODOS los batches del chunk tengan capa en el array de
// texturas. Basta una textura fuera para tumbar el chunk entero al camino
// lento (~10 rangos en vez de 3).
//
// `g_texSinCapa` guarda la PRIMERA culpable: es el dato que convierte "el
// render va lento" en "esta textura concreta es la que falta".
inline long long g_nBatchSinCapa   = 0;
inline long long g_nChunkSinFundir = 0;
inline unsigned  g_texSinCapa      = 0;

// Guard RAII: enciende la bandera mientras dura el ambito y la apaga al salir,
// tambien si hay un `return` a mitad o salta una excepcion. Se anida sin
// problema (guarda y restaura el valor anterior).
struct AccionDelJugador {
    bool previo;
    AccionDelJugador() : previo(t_accionDelJugador) { t_accionDelJugador = true; }
    ~AccionDelJugador() { t_accionDelJugador = previo; }
};

// Hora del mundo en 0..24.
inline double horaDelMundo() {
    double t = g_horaDelMundoSegundos / SEGUNDOS_POR_DIA;
    t -= (double)(long long)t;          // parte fraccionaria del dia
    if (t < 0.0) t += 1.0;
    return t * 24.0;
}

// ============================================================================
// EL ESTADO QUE MUEVE LAS HOJAS
// ============================================================================
// El follaje del ocote se dobla con la brisa y se aparta cuando el jugador lo
// atraviesa (ver Acicula::DesplazarHoja). Las dos cosas dependen de datos que
// el mesher no tiene a mano: el reloj y donde esta el jugador.
//
// ⚠️ POR QUE SON GLOBALES Y NO PARAMETROS.
//
// La deformacion se aplica DENTRO de buildChunkMesh, a 6.000 lineas de
// distancia de quien conoce esos dos datos, y en una rama que ya recibe una
// docena de valores por captura. Pasarlos por la cadena entera obligaria a
// tocar firmas por todo el mesher para transportar dos floats que no cambian
// durante la construccion de una malla.
//
// El motor ya resuelve asi lo equivalente: `g_horaDelMundoSegundos` alimenta
// el color de la luz por el mismo camino.
//
// ⚠️ Y POR QUE SON SEGUROS DE LEER DESDE UN WORKER.
//
// El mallado puede correr fuera del hilo principal. Estos dos valores se
// escriben una vez por frame desde el bucle principal y se leen sin sincronizar
// -- lo que en el peor caso da un valor un frame viejo. Para una hoja que
// oscila eso es INVISIBLE: la diferencia entre dos frames consecutivos es una
// fraccion de milimetro. No hay estructura que corromper porque son escalares,
// no punteros ni contenedores.
inline float g_hojaTiempo = 0.0f;                     // reloj de la oscilacion, en s
inline bool  g_aguaAlFinal = false;   // el agua se dibuja tras items y cuerpo (World::pasadasAgua)
// La mata de pasto que se aparta (TerrenoGL.h, uEmpuje): quien la empuja este
// cuadro (x,y,z = pies, w = radio). Lo rellena main antes de world.render().
inline float g_empujeMata[24 * 4] = {};   // hasta 24 (el terreno usa los 16 primeros: los mas cercanos)
// La hitbox del cuerpo para la vegetacion: una esfera por hueso (x,y,z,radio),
// del esqueleto que se dibujo el ultimo cuadro. Ver "LA HITBOX CON LA FORMA".
inline float  g_cuerpoEsferas[12 * 4] = {};
inline int    g_nCuerpoEsferas = 0;
inline double g_cuerpoEsferasT = -1.0;
inline int   g_nEmpujeMata = 0;
// ⭐ LA FORMA DE CADA EMPUJE (el cesped denso): (medio ancho, medio alto, medio
// largo, cos del giro; el signo del medio alto es el del seno) si es una CAJA;
// x = 0 si no (esfera o cilindro).
inline float g_formaMata[24 * 4] = {};
inline float g_tiempoMata = 0.0f;
inline int   g_cespedBloquesCuadro = 0;   // bloques de cesped denso dibujados este cuadro (para el registro)
// El cesped denso funciona (shader enlazado y sin VW_SIN_CESPED): el mallador
// deja entonces las briznas del anillo cercano a la GPU.
inline std::atomic<bool> g_cespedActivo{false};
// ⭐ Sube cuando cambia la textura de un bloque (el cesped horneado sustituye a
// los PNG de pasto): las caches por hilo de getBlockTextureCache se vacian.
inline std::atomic<unsigned> g_generacionTexturas{0};
// ⭐ LA NIEBLA DE GL, PARA LOS SHADERS PROPIOS (cesped y musgo). Se lee el
// estado de GL_FOG como hace el terreno (dibujarTerrenoConShader): asi el pasto
// lleva la MISMA niebla que los bloques, y bajo el agua, su filtro azul.
struct NieblaShader {
    GLint color = -1, ini = -1, fin = -1, modo = -1, dens = -1;
    void cargar(GLuint p) {
        color = Render::pglGetUniformLocation(p, "uNieblaColor");
        ini   = Render::pglGetUniformLocation(p, "uNieblaIni");
        fin   = Render::pglGetUniformLocation(p, "uNieblaFin");
        modo  = Render::pglGetUniformLocation(p, "uNieblaModo");
        dens  = Render::pglGetUniformLocation(p, "uNieblaDensidad");
    }
    void poner() const {
        GLfloat c[4] = { 0.5f, 0.7f, 1.0f, 1.0f };
        GLfloat a = 0.0f, b = 1.0f, d = 0.0f;
        GLint m = GL_LINEAR;
        glGetFloatv(GL_FOG_COLOR, c); glGetFloatv(GL_FOG_START, &a);
        glGetFloatv(GL_FOG_END, &b);  glGetFloatv(GL_FOG_DENSITY, &d);
        glGetIntegerv(GL_FOG_MODE, &m);
        int k = 3;
        if (glIsEnabled(GL_FOG)) k = m == GL_LINEAR ? 0 : (m == GL_EXP ? 1 : (m == GL_EXP2 ? 2 : 3));
        Render::pglUniform3f(color, c[0], c[1], c[2]);
        Render::pglUniform1f(ini, a); Render::pglUniform1f(fin, b);
        Render::pglUniform1f(dens, d); Render::pglUniform1i(modo, k);
    }
};

// ⭐ La calidad adaptativa del cesped y el musgo (render/CalidadAdaptativa.h), y
// una version que sube cada vez que algun chunk cambia su cesped: mientras no
// cambie y la camara no se mueva, la lista de instancias de la GPU se reutiliza.
inline CalidadAdaptativa::Control g_calidadCesped;
inline std::atomic<unsigned> g_cespedVersion{0};
inline float g_hojaJugadorX = 0.0f;                   // donde esta el jugador...
inline float g_hojaJugadorY = 0.0f;
inline float g_hojaJugadorZ = 0.0f;

// Cuanta luz del sol hay, de 0 (noche cerrada) a 1 (mediodia).
//
// No es un interruptor: el sol sube y baja, asi que entre las 5 y las 7 de la
// manana la luz crece poco a poco, y lo mismo al reves al atardecer. Ese
// margen es lo que hace que amanecer y anochecer se vean como tales y no como
// un cambio brusco.
inline float luzSolar() {
    const double h = horaDelMundo();
    constexpr double AMANECE = 5.0, DIA = 7.0, ATARDECE = 17.0, NOCHE = 19.0;
    if (h < AMANECE || h >= NOCHE) return 0.0f;                 // noche
    if (h >= DIA && h < ATARDECE)  return 1.0f;                 // pleno dia
    if (h < DIA)  return (float)((h - AMANECE) / (DIA - AMANECE));
    return (float)((NOCHE - h) / (NOCHE - ATARDECE));
}

// ============================================================================
// LA ATMOSFERA DE ESTE FRAME
// ============================================================================
// Se calcula UNA vez por frame, al dibujar el cielo --que va antes que el
// terreno--, y la leen la niebla, el color de fondo y el shader del terreno.
// Antes cada uno pedia cieloPara() por su cuenta, y el fondo usaba incluso una
// paleta distinta (colorDelCielo, retirada).
struct AtmosferaFrame {
    Atmosfera::Cielo cielo = Atmosfera::cieloPara(1.0f);
    float solOjo[3] = { 0.0f, 0.0f, -1.0f };   // el sol en espacio de ojo
    // Bajo el agua o en lava la niebla es la del liquido, sin brillo del sol.
    bool nieblaDelCielo = true;
};
inline AtmosferaFrame g_atmosfera;

// ============================================================================
// EL CLIMA DE ESTE FRAME (ver Clima.h)
// ============================================================================
// Lo calcula `actualizarClima` una vez por frame, donde esta el jugador. Lo
// leen el cielo, las nubes, la luz del terreno, la niebla, la lluvia y el
// sonido.
struct ClimaFrame {
    Clima::Perfil p;              // lo que hace ahora mismo
    int tipo = Clima::DESPEJADO;  // el que mas pesa
    float destello = 0.0f;        // 0..1, la luz del rayo de este instante
    Clima::Lugar lugar;           // la temperatura y la humedad del bioma
    double tLugar = -1.0e9;       // cuando se leyo el bioma
    double tAnterior = -1.0;      // el frame anterior, para los truenos
    Clima::Rayo rayosVivos[8];    // los rayos que se ven ahora
    int nRayosVivos = 0;
    int forzado = -1;             // VOXELWORLD_CLIMA: un tiempo fijo, para probar
    // ⭐ LO QUE TIENE ENCIMA EL JUGADOR (ver Nubes::lluviaEn). El clima dice
    // que cae; esto, si cae AQUI: solo bajo las nubes grandes.
    float bajoNube = 1.0f;        // 0..1: cuanto llueve justo aqui
    float cercaNube = 1.0f;       // 0..1: cuanto llueve alrededor (el sonido de lejos)
    float sombraNube = 1.0f;      // 0..1: cuanta nube hay encima (la luz)
};
inline ClimaFrame g_clima;
// ⭐ Lo mojado por la lluvia (ver Charcos.h): de 0 a 1, y el paso con el que
// se dibuja. El dibujo de los chunks lee el paso; lo actualiza el juego.
inline float g_mojadoLluvia = 0.0f;
inline int g_mojadoPaso = 0;

// ============================================================================
// EL CORAZON Y LA TEMPERATURA DEL JUGADOR (ver player/Corazon.h y
// player/Temperatura.h). Los actualiza actualizarVidaCuerpo cada frame; los
// dibuja renderVidaCuerpo en el HUD; sus efectos los aplican la camara, el
// cuerpo y el velo de pantalla.
// ============================================================================
inline CorazonJugador::Corazon g_corazon;
inline BarrasJugador::Estado g_barras;      // vida, resistencia y energia (ver player/Barras.h)
inline float g_desmayo = 0.0f;              // segundos que quedan del aviso "TE DESMAYASTE"
inline TemperaturaJugador::Estado g_temperatura;

// ⭐ LAS ESTADISTICAS DEL MUNDO ABIERTO (ver Estadisticas.h). Se leen al
// entrar al mundo y se escriben al guardarlo, en saves/<mundo>/estadisticas.txt.
inline Estadisticas::Registro g_estad;
inline std::string g_estadMundo;            // de que mundo son las que hay en memoria
inline void cargarEstadisticas(const std::string& mundo) {
    g_estad.reiniciar();
    g_estadMundo = mundo;
    if (FILE* f = fopen(("saves/" + mundo + "/estadisticas.txt").c_str(), "rb")) {
        std::string s;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
        fclose(f);
        g_estad.leer(s);
    }
    g_estad.contar(Estadisticas::SESIONES);
}
inline void guardarEstadisticas(const std::string& mundo) {
    if (mundo.empty() || mundo != g_estadMundo) return;     // nunca las de otro mundo
    if (FILE* f = fopen(("saves/" + mundo + "/estadisticas.txt").c_str(), "wb")) {
        const std::string s = g_estad.texto();
        fwrite(s.data(), 1, s.size(), f);
        fclose(f);
    }
}
// ⭐ LO ENTRENADO (la resistencia y lo que lleva corrido y nadado, ver
// player/Barras.h): saves/<mundo>/entrenamiento.txt. Se lee al entrar al mundo
// y se escribe al guardarlo, como las estadisticas. Las barras en si (vida,
// energia) no se guardan: se entra con ellas llenas.
// PEDIDO: "has que la resistencia al principio este en 0": un mundo recien
// creado empieza en 0; uno de antes de esto, sin el archivo, con la
// resistencia que da el maximo de energia de 100 que tenia
// (RESISTENCIA_MUNDO_VIEJO).
inline std::string g_barrasMundo;           // de que mundo es lo entrenado que hay en memoria
inline std::string g_mundoRecienCreado;     // el que acaba de crear createNewWorld
inline void cargarEntrenamiento(const std::string& mundo) {
    g_barrasMundo = mundo;
    std::string s;
    if (FILE* f = fopen(("saves/" + mundo + "/entrenamiento.txt").c_str(), "rb")) {
        char buf[1024];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && s.size() < 65536) s.append(buf, n);
        fclose(f);
    }
    if (!s.empty()) {
        g_barras.empezar(0.0f);
        g_barras.leer(s);
        g_barras.energia = g_barras.energiaMax();
    } else {
        g_barras.empezar(mundo == g_mundoRecienCreado ? 0.0f : BarrasJugador::RESISTENCIA_MUNDO_VIEJO);
    }
}
inline void guardarEntrenamiento(const std::string& mundo) {
    if (mundo.empty() || mundo != g_barrasMundo) return;    // nunca lo de otro mundo
    if (FILE* f = fopen(("saves/" + mundo + "/entrenamiento.txt").c_str(), "wb")) {
        const std::string s = g_barras.texto();
        fwrite(s.data(), 1, s.size(), f);
        fclose(f);
    }
}
// ⭐ AVATAR, GUARDADO PERO SIN USAR. PEDIDO: "elimina la modificacion de
// Avatar, pero solo guardalo para no usarlo". El editor y su codigo siguen
// aqui; con esto en false no se entra a el (ni desde el menu principal ni
// desde la pausa) y el jugador se dibuja con el modelo tal cual viene, sin
// las proporciones, la forma ni los colores del avatar. Poner true lo
// devuelve todo como estaba.
constexpr bool AVATAR_ACTIVO = false;
inline TemperaturaJugador::Efectos g_efectosTemp;

// ============================================================================
// EL AVATAR (ver player/Avatar.h): los ajustes del cuerpo y los genes
// ============================================================================
// Uno para todo el juego, como las opciones: se guarda en avatar.txt junto a
// opciones.txt. El pelo, la barba y las unas crecen con los dias del mundo.
inline Avatar::Datos g_avatar;
inline int g_subMenuPrincipal = 0;      // 1 Opciones, 2 Avatar abiertos desde el menu principal
inline double g_ruedaAvatar = 0.0;       // la rueda del raton en la pantalla de avatar
inline bool g_gestoPedido = false;
       // la tecla G: hacer el gesto elegido en Avatar > MOVIMIENTO

// Las animaciones: las del juego y las de la carpeta animaciones/ (*.txt).
// Se leen una vez; el boton RECARGAR de la pantalla de avatar las relee.
inline std::vector<Movimiento::Animacion>& animacionesTodas(bool recargar = false) {
    static std::vector<Movimiento::Animacion> v;
    static bool leidas = false;
    if (leidas && !recargar) return v;
    leidas = true;
    v = Movimiento::incluidas();
    std::error_code ec;
    if (std::filesystem::is_directory("animaciones", ec)) {
        for (const auto& e : std::filesystem::directory_iterator("animaciones", ec)) {
            if (e.path().extension() != ".txt") continue;
            std::ifstream in(e.path(), std::ios::binary);
            const std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            for (Movimiento::Animacion& a : Movimiento::leerVarias(s, e.path().filename().string())) {
                // Una del jugador con el nombre de otra la sustituye.
                bool puesta = false;
                for (Movimiento::Animacion& b : v) if (b.nombre == a.nombre) { b = a; puesta = true; }
                if (!puesta) v.push_back(a);
            }
        }
    }
    return v;
}
// ============================================================================
// EL CUERPO DEL JUGADOR SE GENERA EN OTRO HILO
// ============================================================================
// Medido en la partida: generar la malla del cuerpo (14.000 vertices con el
// detalle alto: tubos, dedos, unas, venas) costaba 6-8 ms de cada frame en el
// hilo principal, mas que dibujar todo el mundo. Ahora la genera un hilo
// aparte mientras el principal dibuja el terreno; se dibuja la del frame
// anterior (16 ms de retraso en la pose, que no se ve) con SU esqueleto, asi
// que el item de la mano y el anclaje del cuello siguen cuadrando con ella.
class CuerpoEnHilo {
public:
    struct Pedido {
        ModeloJugador::Esqueleto esq;
        ModeloJugador::Pose pose;
        ModeloJugador::Piel piel;
        ModeloJugador::Fisiologia fis;
        ModeloJugador::Calidad q;
    };
    ~CuerpoEnHilo() {
        { std::lock_guard<std::mutex> l(mx); salir = true; }
        cv.notify_all();
        if (hilo.joinable()) hilo.join();
    }
    // Pide la malla de esta pose (si habia una pedida sin empezar, la
    // sustituye: solo importa la ultima).
    void pedir(Pedido p) {
        if (!hilo.joinable()) hilo = std::thread([this] { bucle(); });
        { std::lock_guard<std::mutex> l(mx); pedido = std::move(p); hayPedido = true; }
        cv.notify_one();
    }
    // Si hay una malla nueva terminada, la pasa a malla, esq y pose.
    // La primera vez espera a tenerla: el cuerpo nunca sale vacio.
    void recoger(ModeloJugador::Malla& malla, ModeloJugador::Esqueleto& esq, ModeloJugador::Pose& pose) {
        std::unique_lock<std::mutex> l(mx);
        if (!primeraRecogida) cv.wait(l, [&] { return lista || salir; });
        if (!lista) return;
        std::swap(malla, hecha);
        esq = esqHecha;
        pose = poseHecha;
        lista = false;
        primeraRecogida = true;
    }

private:
    void bucle() {
        ModeloJugador::Malla trabajo;
        for (;;) {
            Pedido p;
            {
                std::unique_lock<std::mutex> l(mx);
                cv.wait(l, [&] { return hayPedido || salir; });
                if (salir) return;
                p = std::move(pedido);
                hayPedido = false;
            }
            ModeloJugador::generar(p.esq, p.pose, p.piel, p.fis, p.q, trabajo);
            {
                std::lock_guard<std::mutex> l(mx);
                std::swap(trabajo, hecha);
                esqHecha = p.esq;
                poseHecha = p.pose;
                lista = true;
            }
            cv.notify_all();
        }
    }
    std::thread hilo;
    std::mutex mx;
    std::condition_variable cv;
    Pedido pedido;
    bool hayPedido = false, lista = false, salir = false, primeraRecogida = false;
    ModeloJugador::Malla hecha;
    ModeloJugador::Esqueleto esqHecha;
    ModeloJugador::Pose poseHecha;
};

// ⭐ EL MODELO REALISTA DEL JUGADOR (ver player/MallaImportada.h). Si existe
// resourcepacks/Modelos/jugador.vwm se usa en vez del cuerpo procedural; si
// no, queda el de siempre. Se carga una vez.
//
// ⭐ PRECARGA EN UN HILO. PEDIDO: "que mejore ... el tiempo de carga".
// MEDIDO ([CARGA] "modelo del jugador leido", banco): leer jugador.vwm y atar
// la malla al esqueleto cuesta 0,6-1,4 s de CPU, y se hacia en el PRIMER
// cuadro dentro del mundo. Ahora empieza en un hilo al empezar la carga del
// mundo (precargarModeloImportado) y el primer uso solo espera a que acabe.
// La carga no toca nada global (solo el archivo y su propia malla); el hilo
// principal no la mira hasta el join.
void marcaDeArranque(const char* paso);   // el cronometro del arranque (mas abajo)
struct ModeloImportadoConHilo {
    ModeloJugador::MallaImportada m;
    std::thread hilo;
    bool intentado = false;                         // solo desde el hilo principal
    // Si se sale antes de usarlo, se espera al hilo (si no, std::terminate);
    // el cuerpo del destructor va antes de destruir la malla.
    ~ModeloImportadoConHilo() { if (hilo.joinable()) hilo.join(); }
};
inline ModeloImportadoConHilo& estadoModeloImportado() {
    static ModeloImportadoConHilo e;
    return e;
}
inline void cargarModeloImportado() {
    estadoModeloImportado().m.cargar(gamePath("resourcepacks/Modelos/jugador.vwm"));
}
inline void precargarModeloImportado() {
    ModeloImportadoConHilo& e = estadoModeloImportado();   // construido aqui, no en el hilo
    if (e.intentado || e.hilo.joinable()) return;
    e.hilo = std::thread(cargarModeloImportado);
}
inline ModeloJugador::MallaImportada& modeloImportado() {
    ModeloImportadoConHilo& e = estadoModeloImportado();
    if (!e.intentado) {
        e.intentado = true;
        if (e.hilo.joinable()) e.hilo.join();
        else cargarModeloImportado();
        if (e.m.cargada)
            std::cout << "[JUGADOR] Modelo importado: " << e.m.base.size() << " vertices, "
                      << e.m.indices.size() / 3 << " triangulos" << std::endl;
        marcaDeArranque("  modelo del jugador listo (jugador.vwm)");
    }
    return e.m;
}

// Las proporciones del esqueleto con el modelo importado: las que encajan
// en la malla, por las que pida el avatar.
inline void proporcionesConModelo(ModeloJugador::Proporciones& p) {
    const ModeloJugador::Proporciones m = modeloImportado().proporciones();
    p.torso *= m.torso; p.brazo *= m.brazo; p.antebrazo *= m.antebrazo;
    p.muslo *= m.muslo; p.pierna *= m.pierna; p.hombroY *= m.hombroY;
}
// El avatar sobre el modelo importado: la forma de la cara y el cuerpo, y los
// tintes. Solo rehace la malla si algo cambio.
inline void avatarAlModelo(const ModeloJugador::Proporciones& prop) {
    ModeloJugador::AjustesMalla aj;
    if (AVATAR_ACTIVO) ModeloJugador::aplicarAvatarMalla(g_avatar, aj);
    modeloImportado().aplicarAjustes(aj, prop);
}
// El modelo importado en la GPU: shader, texturas (de resourcepacks/Modelos)
// y malla. Se prepara una vez; si algo falla, se dibuja en la CPU.
// ⭐ LA CACHE DEL CUERPO SE LLENA EN OTRO HILO, MIENTRAS SE CARGA (2026-12-20).
// PEDIDO: "mejora el rendimiento,tiempo de carga".
// MEDIDO ([CARGA] "cuerpo del jugador en la GPU", banco, UHD 620): sin la
// cache de texturas comprimidas (la primera vez, otro driver, o la cache
// borrada) eran 3,4-4,8 s en el hilo principal justo antes del primer cuadro:
// el driver comprimiendo a DXT1 las tres de 2048x2048 y sus mipmaps.
// Ahora, si falta alguna en la cache, en cuanto hay ventana se abre un
// contexto GL COMPARTIDO (una ventana oculta) en otro hilo que hace
// exactamente lo mismo que subirTextura (mismo glTexImage2D a DXT1, mismo
// glGenerateMipmap, del mismo driver) y lo guarda con CacheTexturas::guardar.
// Cuando el cuerpo se prepara, espera a ese hilo y lo lee de la cache, que es
// lo mismo que hace siempre que la cache ya esta: el resultado es identico.
// Con la cache llena no se hace nada (ni ventana ni hilo).
// VW_CUERPO_SIN_FONDO=1 lo apaga (A/B en el mismo .exe).
namespace CuerpoEnFondo {
    inline GLFWwindow* ventana = nullptr;
    inline std::thread hilo;
    inline int pendientes = 0;
    // Las tres que van a DXT1 (la mascara es RGBA y no se comprime).
    inline const char* const ARCHIVOS[3] = { "jugador_color.jpg", "jugador_normal.png", "jugador_rugosidad.jpg" };

    inline void empezar(GLFWwindow* principal) {
        if (std::getenv("VW_CUERPO_SIN_FONDO") || !Render::pglGenerateMipmap) return;
        const char* ext = (const char*)glGetString(GL_EXTENSIONS);
        if (!ext || !std::strstr(ext, "GL_EXT_texture_compression_s3tc")) return;
        struct Trabajo { std::string archivo, cache; };
        std::vector<Trabajo> trabajos;
        for (const char* a : ARCHIVOS) {
            const std::string archivo = gamePath(std::string("resourcepacks/Modelos/") + a);
            // La clave, con el contexto PRINCIPAL (su GL_RENDERER y GL_VERSION).
            const std::string cache = CuerpoGL::CacheTexturas::ruta(archivo);
            std::error_code ec;
            if (!cache.empty() && !std::filesystem::exists(cache, ec)) trabajos.push_back({ archivo, cache });
        }
        if (trabajos.empty()) return;
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        ventana = glfwCreateWindow(16, 16, "", nullptr, principal);
        glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
        if (!ventana) return;
        pendientes = (int)trabajos.size();
        hilo = std::thread([trabajos] {
            glfwMakeContextCurrent(ventana);
            for (const Trabajo& t : trabajos) {
                int w = 0, h = 0, c = 0;
                unsigned char* px = StbVolteo::cargar(t.archivo.c_str(), &w, &h, &c, 3, false);   // como prepararCuerpoGPU
                if (!px) continue;
                GLuint tex = 0;
                glGenTextures(1, &tex);
                glBindTexture(GL_TEXTURE_2D, tex);
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage2D(GL_TEXTURE_2D, 0, (GLint)CuerpoGL::DXT1, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, px);
                stbi_image_free(px);
                Render::pglGenerateMipmap(GL_TEXTURE_2D);
                while (glGetError() != GL_NO_ERROR) {}
                CuerpoGL::CacheTexturas::guardar(t.cache, w, h);
                glBindTexture(GL_TEXTURE_2D, 0);
                glDeleteTextures(1, &tex);
            }
            glFinish();
            glfwMakeContextCurrent(nullptr);
        });
    }
    // Espera al hilo (si lo hay) y cierra su ventana. En el hilo principal.
    inline void esperar() {
        if (hilo.joinable()) hilo.join();
        if (ventana) { glfwDestroyWindow(ventana); ventana = nullptr; }
    }
}

inline bool prepararCuerpoGPU() {
    static int estado = 0;               // 0 sin probar, 1 listo, -1 no se puede
    if (estado != 0) return estado > 0;
    estado = -1;
    // Si la cache se estaba llenando en otro hilo, se espera a que acabe.
    if (CuerpoEnFondo::pendientes > 0) {
        CuerpoEnFondo::esperar();
        marcaDeArranque("    cuerpo: espera al hilo de la cache comprimida");
    }
    if (!modeloImportado().cargada || modeloImportado().formato != 2 || !CuerpoGL::iniciar()) return false;
    struct { CuerpoGL::Textura t; const char* archivo; int canales; bool comprimir; } T[] = {
        { CuerpoGL::T_COLOR, "jugador_color.jpg", 3, true },
        { CuerpoGL::T_NORMAL, "jugador_normal.png", 3, true },
        { CuerpoGL::T_MASCARA, "jugador_mascara.png", 4, false },
        { CuerpoGL::T_RUGOSIDAD, "jugador_rugosidad.jpg", 3, true },
    };
    for (const auto& x : T) {
        // ⭐ Con la cache de texturas comprimidas (ver CuerpoGL::CacheTexturas):
        // solo se decodifica (y el driver comprime) si no esta en la cache.
        const std::string archivo = gamePath(std::string("resourcepacks/Modelos/") + x.archivo);
        const bool ok = CuerpoGL::subirTexturaArchivo(x.t, archivo, x.canales, x.comprimir,
            [&](int& w, int& h) {
                int c = 0;
                // Sin voltear: las uv del modelo (glTF) tienen el origen arriba, como
                // la imagen. El motor deja el volteo puesto; se vuelve a dejar asi.
                // (El volteo del HILO: ver render/StbVolteo.h.)
                unsigned char* px = StbVolteo::cargar(archivo.c_str(), &w, &h, &c, x.canales, false);
                return px;
            },
            [](unsigned char* px) { stbi_image_free(px); });
        if (!ok) { std::cout << "[CUERPO] Falta " << x.archivo << std::endl; return false; }
    }
    estado = 1;
    marcaDeArranque("  cuerpo del jugador en la GPU (shader y 4 texturas)");
    return true;
}

inline const Movimiento::Animacion* animacionLlamada(const std::string& nombre) {
    for (const Movimiento::Animacion& a : animacionesTodas()) if (a.nombre == nombre) return &a;
    return nullptr;
}

inline void guardarAvatar() {
    if (FILE* f = fopen("avatar.txt", "wb")) {
        const std::string s = g_avatar.texto();
        fwrite(s.data(), 1, s.size(), f);
        fclose(f);
    }
}
inline void cargarAvatar() {
    static bool hecho = false;
    if (hecho) return;
    hecho = true;
    if (FILE* f = fopen("avatar.txt", "rb")) {
        std::string s;
        char buf[4096];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
        fclose(f);
        g_avatar.leer(s);
    }
}
// Cuanto tapan el cielo las nubes de tormenta: 0 despejado, 1 manto cerrado.
// Bajo un claro entre las nubes se esta menos a oscuras que bajo la masa.
inline float mantoClima() {
    return g_clima.p.cobertura * g_clima.p.oscuridad * (0.40f + 0.60f * g_clima.sombraNube);
}
// Lo que de verdad cae donde esta el jugador.
inline float aguaAqui() { return g_clima.p.agua * g_clima.bajoNube; }
inline float granizoAqui() { return g_clima.p.granizo * g_clima.bajoNube; }
inline float nieveAqui() { return g_clima.p.nieve * g_clima.bajoNube; }
// Lo que queda de la luz del cielo bajo las nubes (los rayos aparte).
inline float factorLuzClima() { return 1.0f - 0.62f * mantoClima(); }
// luzSolar() con el clima: la usan el cuerpo, los items y los animales, para
// que se apaguen igual que el terreno cuando se nubla y se enciendan con el
// rayo.
inline float luzSolarClima() {
    const float v = luzSolar() * factorLuzClima() + g_clima.destello * 0.6f;
    return v > 1.0f ? 1.0f : v;
}
// Cuanto se ve el sol, la luna y las estrellas a traves de las nubes.
inline float tapaCielo() { return 1.0f - 0.97f * Clima::suave(0.55f, 0.95f, g_clima.p.cobertura); }

// El cielo bajo el clima: gris y apagado con nubes de tormenta, blanquecino
// con neblina o nieve, pardo en una tolvanera, y encendido por un rayo. Como
// el cielo es tambien el color de la niebla y del fondo, todo lo sigue.
inline void cieloConClima(Atmosfera::Cielo& c, const Clima::Perfil& p, float destello) {
    const float manto = p.cobertura * p.oscuridad;
    const float apaga = 1.0f - 0.60f * manto;
    auto agrisar = [&](float* v, float cuanto) {
        cuanto = cuanto > 1.0f ? 1.0f : cuanto;
        const float l = 0.30f * v[0] + 0.59f * v[1] + 0.11f * v[2];
        for (int k = 0; k < 3; ++k) v[k] = (v[k] + (l - v[k]) * cuanto) * apaga;
    };
    agrisar(c.cenit, 0.85f * manto + 0.35f * p.niebla);
    agrisar(c.horizonte, 0.80f * manto + 0.35f * p.niebla);
    // La tolvanera: el aire se vuelve pardo, mas cuanto mas claro es.
    static const float PARDO[3] = { 0.80f, 0.60f, 0.38f };
    const float lh = 0.30f * c.horizonte[0] + 0.59f * c.horizonte[1] + 0.11f * c.horizonte[2];
    for (int k = 0; k < 3; ++k) {
        c.horizonte[k] += (PARDO[k] * (0.3f + 1.1f * lh) - c.horizonte[k]) * 0.85f * p.polvo;
        c.cenit[k] += (PARDO[k] * (0.2f + 0.9f * lh) - c.cenit[k]) * 0.55f * p.polvo;
    }
    // Las nubes tapan el halo del sol y los colores del ocaso.
    const float tapa = 1.0f - Clima::suave(0.0f, 0.8f, manto + 0.3f * p.niebla + 0.5f * p.polvo);
    for (int k = 0; k < 3; ++k) {
        c.halo[k] *= tapa;
        c.resplandor[k] *= tapa;
        c.contraluz[k] *= tapa;
        c.arco[k] *= tapa;
        c.brilloNocturno[k] *= tapa;
    }
    // El rayo: todo el cielo se enciende un instante, frio.
    static const float RAYO[3] = { 0.42f, 0.46f, 0.55f };
    for (int k = 0; k < 3; ++k) {
        c.cenit[k] += destello * RAYO[k];
        c.horizonte[k] += destello * RAYO[k] * 0.8f;
    }
}


// ============================================================================
// PENCAS CAYENDO
// ============================================================================
// Una penca recien colocada sobre el suelo no aparece tumbada de golpe: cae
// girando, como una pieza plana que se vence por su peso.
//
// La geometria se calcula al MALLAR el chunk, no cada frame, asi que animar
// significa remallar. Por eso la animacion dura poco y se apunta solo la
// penca concreta que esta cayendo: se remalla su chunk unas pocas veces y
// luego para. Una penca quieta no cuesta nada.
//
// `progreso` va de 0 (de pie) a 1 (tumbada del todo).
struct PencaCayendo {
    int x, y, z;
    double t0;          // cuando empezo, en segundos de juego
};
inline std::vector<PencaCayendo> g_pencasCayendo;

// ============================================================================
// TIRAS DESBABANDOSE
// ============================================================================
// Unas tiras de nopal metidas en agua sueltan la baba: es el paso que se hace
// al cocinarlo, dejarlas en remojo para que pierdan la viscosidad.
//
// Tarda 10 segundos, asi que no basta con mojarlas de pasada. Al cumplirse el
// plazo el bloque se convierte en TIRAS SIN BABA y ademas suelta la baba
// aparte, que queda como item recogible.
struct TirasDesbabando {
    int x, y, z;
    double t0;          // cuando se metieron en agua
};
inline std::vector<TirasDesbabando> g_tirasDesbabando;

// ============================================================================
// PASTO TAPADO: SE MUERE Y SE VUELVE TIERRA
// ============================================================================
// La hierba necesita luz. Si se le pone algo encima, en un minuto se seca y
// el bloque pasa a ser TIERRA, como en cualquier juego del genero.
//
// Se guarda la posicion y el momento en que se tapo. La lista suele estar
// vacia, asi que no cuesta nada: solo hay entradas mientras haya pasto
// esperando a morir.
struct PastoTapado {
    int x, y, z;
    double t0;
};
inline std::vector<PastoTapado> g_pastoTapado;

// ============================================================================
// ⭐ NIVELES APILADOS POR EL JUGADOR
// ============================================================================
// EL BUG QUE ESTO CORRIGE: picar el suelo intacto daba material GRATIS.
//
// La regla "un nivel suelta tantos items como octavos tiene" se escribio
// para el APILADO: pones tierra tres veces, queda una capa de nivel 3, la
// picas y recuperas tus 3 tierras. El material se conserva y apilar no es ni
// un exploit ni una perdida.
//
// Pero los niveles NO son solo del jugador. El generador los usa en TODA la
// superficie del mundo: la altura del terreno no se redondea a bloques
// enteros, y la parte decimal se convierte en el nivel de la capa de arriba
// (ver "EL NIVEL SALE DE LA ALTURA REAL DEL TERRENO"). Una loma que sube 2,4
// bloques son dos bloques enteros y una capa de nivel 4.
//
// Resultado: picar una loma natural de nivel 7 daba SIETE bloques de tierra
// de un solo golpe, sin haber puesto nada. Y como casi toda la superficie
// del mundo tiene nivel parcial, era material infinito a ras de suelo.
//
// LA REGLA CORRECTA es la que se pidio: la multiplicacion se aplica SOLO a
// lo que el jugador apilo. Un nivel natural suelta UN item, como cualquier
// otro bloque del terreno.
//
// POR QUE UN SET Y NO UN CAMPO EN EL BLOQUE: el nivel viaja dentro del ID
// del bloque y no quedan bits libres; anadir uno cambiaria el formato de
// guardado y rompria los mundos existentes. Un registro aparte no toca el
// formato.
//
// POR QUE SE PURGA AL CONSUMIRLO: es la leccion de `lavaLevels` (ver
// PENDIENTES.md, "un std::map por coordenada que nadie purga, asi que crece
// toda la sesion"). Aqui la entrada se BORRA en cuanto se rompe la celda, y
// ademas hay un tope: si alguien apila medio mundo, se deja de registrar en
// vez de comerse la memoria. Perder el registro degrada al comportamiento
// natural (1 item), que es el lado seguro del fallo.
struct CeldaApilada {
    int x, y, z;
    bool operator<(const CeldaApilada& o) const {
        if (x != o.x) return x < o.x;
        if (y != o.y) return y < o.y;
        return z < o.z;
    }
};
inline std::set<CeldaApilada> g_nivelesDelJugador;

// Tope de seguridad. 200.000 entradas son ~5 MB: muy por encima de lo que
// apila una partida normal y aun asi acotado.
constexpr size_t MAX_NIVELES_JUGADOR = 200000;

// Apunta que esta celda la apilo el jugador. La llaman las rutas de colocado
// que suben el nivel de una celda.
inline void marcarNivelDelJugador(int x, int y, int z) {
    if (g_nivelesDelJugador.size() >= MAX_NIVELES_JUGADOR) return;
    g_nivelesDelJugador.insert({x, y, z});
}

// ¿Esta capa la puso el jugador? Consulta y OLVIDA: quien pregunta es la
// rotura, y una vez rota la celda la entrada ya no vale para nada.
inline bool consumirNivelDelJugador(int x, int y, int z) {
    auto it = g_nivelesDelJugador.find({x, y, z});
    if (it == g_nivelesDelJugador.end()) return false;
    g_nivelesDelJugador.erase(it);
    return true;
}

// Los niveles tapados por un bloque entero: siguen ahi, sin verse, y vuelven
// al romper el bloque (ver NivelesCubiertos.h).
inline NivelesCubiertos::Registro g_nivelesCubiertos;

// ⭐⭐ CELDAS JUNTAS (ver CeldasJuntas.h): lo que se ha juntado a una casilla,
// ademas del bloque que ya habia en ella. PEDIDO: "que los bloques de la mesa
// de refineria no se repelan de los niveles y se junten sin predominar uno".
inline CeldasJuntas::Registro g_celdasJuntas;

// ¿Puede compartir casilla? Las piezas de la mesa, los niveles y las casillas
// de capas que no llegan al techo.
inline bool cosaQueSeJunta(BlockType t) {
    if (Formas::esPieza(t) || esNivelParcial(t)) return true;
    return esCeldaDeCapas(t) && octavosOcupados(t) < 8;
}
// Las cajas de una de esas cosas, apoyada a la altura `y0` de su casilla.
inline int cajasDeCosa(BlockType t, float y0, CeldasJuntas::Caja out[4]) {
    if (Formas::esPieza(t)) {
        float c[4][6];
        const int n = Formas::cajasDePieza(t, c);
        for (int i = 0; i < n; ++i)
            out[i] = { c[i][0], c[i][1] + y0, c[i][2], c[i][3], c[i][4] + y0, c[i][5] };
        return n;
    }
    float h = alturaDe(t);
    if (h <= 0.0f || h > 1.0f) h = 1.0f;
    out[0] = { 0.0f, y0, 0.0f, 1.0f, y0 + h, 1.0f };
    return 1;
}

// --- Recarga manual de chunks (tecla R) ---
// El mallado va repartido en varios frames, así que el resultado no se puede
// mirar en el mismo frame en que se pulsa R: se apunta aquí y se revisa unos
// frames después. Es lo que permite decir si la recarga ARREGLÓ los chunks
// invisibles (fallo de mallado) o no (fallo en los datos).
inline bool g_recargaPendiente = false;
inline int  g_recargaSinMallaAntes = 0;
inline int  g_recargaAtrapadosAntes = 0;
inline int  g_recargaFrames = 0;

// Un minuto de juego.
constexpr double PASTO_MUERE_SEG_FABRICA = 60.0;
inline double PASTO_MUERE_SEG = PASTO_MUERE_SEG_FABRICA;   // OPCIONES lo ajusta

// ============================================================================
// LAS HOJAS SEPARADAS DEL ARBOL SE PUDREN
// ============================================================================
// Una hoja no se sostiene sola en el aire: vive del tronco. Al talar un arbol,
// la copa que queda flotando se va deshaciendo poco a poco y suelta lo que
// dejaria una hoja rota.
//
// ----------------------------------------------------------------------------
// COMO SE DECIDE QUE UNA HOJA ESTA SEPARADA
// ----------------------------------------------------------------------------
// No basta con mirar los seis vecinos: una copa entera desconectada del suelo
// seguiria sosteniendose a si misma, hoja contra hoja, para siempre.
//
// La regla es la del genero: la hoja busca un TRONCO siguiendo cadenas de
// HOJAS, hasta HOJA_ALCANCE bloques de distancia. Si lo encuentra, esta viva;
// si no, se pudre. Asi:
//
//   - Una copa intacta nunca se cae sola: cada hoja tiene su tronco cerca.
//   - Talado el tronco, la copa entera se queda sin referencia y se deshace.
//   - Y una hoja colocada a mano lejos de un arbol tampoco aguanta.
//
// ----------------------------------------------------------------------------
// POR QUE CON RETARDO Y NO DE GOLPE
// ----------------------------------------------------------------------------
// Un arbol grande tiene cientos de hojas. Romperlas todas en el mismo frame
// es un pico de trabajo (cada rotura toca el mundo, marca el chunk para
// remallar y puede soltar un item) justo en el momento en que el jugador
// acaba de talar, que es cuando menos se perdona un tiron.
//
// Cada hoja recibe un plazo repartido entre HOJA_PUDRIR_MIN y _MAX, sacado de
// un hash de su posicion. Ademas de repartir el coste, se VE mejor: la copa
// se deshace en cascada en vez de desaparecer de una pieza.
struct HojaPudriendose {
    int x, y, z;
    double t0;          // cuando se quedo sin soporte
    double plazo;       // cuanto aguanta esta hoja en concreto
};
inline std::vector<HojaPudriendose> g_hojasPudriendose;

// A cuantos bloques puede estar el tronco, siguiendo hojas.
//
// 4 es el valor del genero y encaja con la copa de este motor: los generadores
// reparten las hojas en radios de 2 a 4 bloques alrededor del eje, asi que
// con 4 toda copa sana se sostiene y ninguna copa huerfana sobrevive.
constexpr int HOJA_ALCANCE = 4;

// Reparto del plazo, en segundos de juego. La copa tarda unos 4 segundos en
// deshacerse del todo: se ve caer, sin que el jugador tenga que esperar.
constexpr double HOJA_PUDRIR_MIN_FABRICA = 1.0;
inline double HOJA_PUDRIR_MIN = HOJA_PUDRIR_MIN_FABRICA;   // OPCIONES lo ajusta
constexpr double HOJA_PUDRIR_MAX_FABRICA = 4.0;
inline double HOJA_PUDRIR_MAX = HOJA_PUDRIR_MAX_FABRICA;   // OPCIONES lo ajusta

// Tope de hojas en cola. Un arbol grande ronda las 300; con 4096 caben varios
// arboles talados a la vez y aun asi la lista no puede dispararse si alguien
// arrasa un bosque.
constexpr size_t MAX_HOJAS_PUDRIENDOSE = 4096;

// ¿Este bloque ahoga al pasto?
//
// Las RAMAS y las RAICES no: son parte de un arbol, no llenan el voxel y
// dejan pasar la luz, asi que la hierba sigue viva debajo -- que es lo que
// se pidio. Tampoco la vegetacion suelta ni el aire.
inline bool ahogaAlPasto(BlockType encima) {
    if (encima == BLOCK_AIR || encima == BLOCK_WATER) return false;
    if (isRama(encima) || esRaiz(encima)) return false;   // la excepcion
    if (encima == BLOCK_TALLGRASS) return false;
    if (Compuesto::Flor::esFlor(encima)) return false;     // una flor no tapa el sol
    if (esIxtle(encima) || esCladodio(encima)) return false;
    if (esGuijarro(encima)) return false;
    // Un nivel parcial tampoco tapa del todo: deja hueco por arriba.
    if (esNivelParcial(encima)) return false;
    return true;
}

// Cuanto tarda el desbabado, en segundos.
constexpr double TIRAS_DESBABAR_SEG_FABRICA = 10.0;
inline double TIRAS_DESBABAR_SEG = TIRAS_DESBABAR_SEG_FABRICA;   // OPCIONES lo ajusta

// ============================================================================
// LA PENCA LIMPIA SE SECA
// ============================================================================
// Una penca mojada y sin espinas, dejada al aire, pierde el agua y queda
// seca. Veinte segundos: lo justo para que se note que es un proceso y no un
// cambio instantaneo, sin que el jugador se quede mirando.
//
// Mismo patron que el desbabado: se apunta donde y cuando, y si el bloque
// deja de estar ahi (el jugador lo rompio o lo movio) el temporizador se
// descarta en vez de convertir algo ajeno.
struct PencaSecandose {
    int x, y, z;
    double t0;
};
inline std::vector<PencaSecandose> g_pencasSecandose;
constexpr double PENCA_SECAR_SEG_FABRICA = 20.0;
inline double PENCA_SECAR_SEG = PENCA_SECAR_SEG_FABRICA;   // OPCIONES lo ajusta

// ============================================================================
// ⭐ LA PENCA PLANTADA CRECE HASTA SER UN NOPAL ADULTO
// ============================================================================
// PEDIDO: "que el nopal suelte un item de Penca de Nopal y al plantarlo, tarde
// 3 dias del juego en poco a poco crecer a un adulto".
//
// La penca puesta sobre tierra, pasto o arena se vuelve la BASE de un nopal
// nuevo. El adulto que va a ser es el mismo que sembraria la generacion del
// mundo en esa casilla (generarNopal con `plan`, que apunta en vez de poner),
// y sus piezas se van colocando en orden -- primero el tallo, luego las
// pencas de los lados -- repartidas en 3 dias de juego (72 minutos).
//
// Se guarda en nopales.dat del mundo: salir y volver no le quita lo crecido,
// porque lo que manda es el reloj de juego, que tambien se guarda.
struct CeldaNopal { int x, y, z; BlockType b; };
struct NopalCreciendo { int x, y, z; double t0; };
inline std::vector<NopalCreciendo> g_nopalesCreciendo;

// ============================================================================
// ⭐ LOS HORNOS DEL MUNDO
// ============================================================================
// Lo que hay DENTRO de cada horno (ingredientes, combustible, productos y el
// fuego) no cabe en el bloque: se lleva aqui, por posicion, y se guarda en
// hornos.dat con el mundo. Las reglas estan en Horno.h. Un horno vacio y
// apagado no ocupa entrada.
//
// g_hornosQuitados: World::setBlock apunta aqui cada horno que deja de serlo
// (lo pican, se derrumba...) y actualizarHornos() tira al suelo lo que tenia.
inline std::map<Vec3i, Horno::Estado> g_hornos;
inline std::vector<Vec3i> g_hornosQuitados;
inline std::mutex g_hornosQuitadosMutex;
// Lo mismo para los cristales de mineral: cada casilla que pasa a ser aire se
// apunta, y actualizarCristales() suelta los que estaban agarrados a ella
// ("si [rompes la piedra] te da todos los cristales").
inline std::vector<Vec3i> g_rocaQuitada;
// Medidas de la pasada de minerales (para el banco de fotos).
inline std::atomic<long long> g_minMicros{0}, g_minCristales{0}, g_minChunks{0};
inline std::atomic<long long> g_minSinTextura{0}, g_minExcepciones{0}, g_minDibujados{0};
inline std::atomic<int> g_minEspecieSinTextura{-1};
// Los tramos de World::updateChunks, para saber cual pesa (banco de fotos):
// 0 integrar y costuras, 1 escanear y encolar generacion, 2 descargar,
// 3 lista de remallado y recoger, 4 subir a GPU, 5 encolar mallado.
struct TramoStream {
    double ms[6] = { 0, 0, 0, 0, 0, 0 };
    double peor[6] = { 0, 0, 0, 0, 0, 0 };
    long long n = 0;
    std::chrono::high_resolution_clock::time_point t;
    // ⭐ SOLO SE CUENTA ENTRE empezar() Y EL ULTIMO corte (2026-12-20).
    // El "hud" del [STREAM] salia de cientos de segundos por cuadro: su corte
    // corre tambien en el menu y en la pantalla de carga, donde no hay
    // empezar(), y medía desde un `t` viejo (o sin poner: el cero del reloj,
    // que es el arranque de Windows). `ultimo` cierra el tramo del cuadro.
    bool abierto = false;
    void empezar() { t = std::chrono::high_resolution_clock::now(); ++n; abierto = true; }
    void corte(int k, bool ultimo = false) {
        if (!abierto) return;
        if (ultimo) abierto = false;
        const auto ahora = std::chrono::high_resolution_clock::now();
        const double d = std::chrono::duration<double, std::milli>(ahora - t).count();
        ms[k] += d;
        if (d > peor[k]) peor[k] = d;
        t = ahora;
    }
};
inline TramoStream g_tramoStream;
// Y lo que se dibuja DESPUES del mundo (no entra en render_ms): 1 hasta la fauna,
// 2 fauna, 3 cuerpo e items, 4 juntos, lluvia y selector, 5 HUD.
inline TramoStream g_tramoDibujo;
inline long long g_malladosPorDistancia[5] = { 0, 0, 0, 0, 0 };
inline long long g_encargosEvitados = 0;       // fotos del borde que ya no se hacen en balde
inline long long g_malladosAplazados = 0;      // los que esperaron a un vecino en camino
// Lo que cuesta dibujar la lluvia y la nieve (va fuera de los tramos medidos).
inline long long g_usPrecipitacion = 0, g_nPrecipitacion = 0;
struct HornoUI { bool abierto = false; Vec3i pos; };
inline HornoUI g_hornoUI;
// El catalogo del creativo (CatalogoCreativo.h): lo que hay, y por donde va el jugador.
struct CatalogoUI {
    Catalogo::Datos datos;
    Catalogo::Indice indice;
    bool indexado = false;
    Catalogo::Estado e;
};
inline CatalogoUI g_catalogo;
constexpr double NOPAL_CRECER_SEG = 3.0 * SEGUNDOS_POR_DIA;

// ============================================================================
// EL AGUAMIEL DEL MAGUEY CAPADO
// ============================================================================
// Cortada la punta, el maguey suelta su jugo en el hueco. Siete minutos por
// tazon: es una espera larga a proposito, porque un maguey real da aguamiel
// dos veces al dia durante meses. Aqui se comprime, pero la idea es la
// misma: se capa una vez y luego se vuelve a recoger cada tanto.
struct MagueyManando {
    int x, y, z;
    double t0;          // cuando se corto (o cuando se recogio la ultima vez)
};
inline std::vector<MagueyManando> g_magueyesManando;
constexpr double AGUAMIEL_SEG_FABRICA = 600.0;
inline double AGUAMIEL_SEG = AGUAMIEL_SEG_FABRICA;   // OPCIONES lo ajusta   // 10 minutos

// ⭐ CADA CUANTO CRECE UNA BIZNAGA
//
// 48 minutos de juego por etapa: de pequena a mediana, y de mediana a
// adulta. Son dos horas y media largas para ver una hecha del todo, que es
// mucho -- y es a proposito: una biznaga de verdad tarda decadas, asi que
// encontrarse una grande tiene que seguir siendo un hallazgo.
constexpr double BIZNAGA_CRECER_SEG = 48.0 * 60.0;
inline double g_ultimoCrecerBiznagas = 0.0;

// ⭐ EL LLENADO GRADUAL DE LOS MAGUEYES COMPUESTOS
//
// Un punto de jugo cada 40 s. Un productor cabe 15, asi que llenarlo entero
// son 10 minutos -- el mismo ritmo de antes, pero repartido: el jugador ve el
// nivel subir en el cajete en vez de encontrarse el tazon lleno de golpe.
constexpr double AGUAMIEL_PASO_SEG = 40.0;

// ============================================================================
// BLOQUES QUE ESTAN CAYENDO AHORA MISMO
// ============================================================================
// Mientras cae, un bloque NO esta en el mundo: se saca de su celda y vive en
// esta lista, con su posicion y velocidad propias. Al aterrizar vuelve a ser
// un bloque normal.
//
// La lista suele estar VACIA, asi que no cuesta nada: solo hay entradas
// mientras algo esta en el aire, y eso dura uno o dos segundos.
//
// La fisica (gravedad, arrastre, densidades) vive en FisicaCaida.h; aqui solo
// esta la parte que toca el mundo.
inline std::vector<Fisica::BloqueCayendo> g_bloquesCayendo;

// Y las ESTRUCTURAS enteras: un arbol, una columna, un puente. Todo lo que
// esta pegado cae junto, como una sola pieza.
inline std::vector<Fisica::PiezaCayendo> g_piezasCayendo;

// Topes de seguridad. Derrumbar una montana entera podria meter miles de
// bloques a la vez y hundir el frame; pasados estos numeros, lo que quede se
// queda quieto hasta que haya sitio.
constexpr size_t MAX_BLOQUES_CAYENDO = 512;
constexpr size_t MAX_PIEZAS_CAYENDO  = 32;

// ============================================================================
// ⭐ LA ARENA CAE SIEMPRE: LA COLA DE REVISION GRANULAR
// ============================================================================
// Celdas que hay que mirar para ver si su contenido es arido suelto y se ha
// quedado sin suelo. La llena `apuntarGranular` y la vacia
// `actualizarGranulares`, una vez por frame.
//
// POR QUE UNA COLA Y NO RESOLVERLO EN EL ACTO, dentro de setBlock:
//
//   1. UNA COLUMNA ES UNA CASCADA. Al caer el grano de abajo, el de encima se
//      queda sin suelo, y asi sucesivamente. Resolverlo dentro de setBlock
//      seria recursion de profundidad indefinida (una duna son decenas de
//      bloques) dentro de la ruta critica de colocar un bloque.
//
//   2. CADA CAIDA ES UN setBlock. Y setBlock invalida la malla del chunk. Sin
//      cola, romper un bloque bajo una duna remallaria el chunk una vez por
//      cada grano y en el mismo frame.
//
//   3. SE PUEDE PRESUPUESTAR. La cola se atiende con un tope por frame, asi
//      que una duna grande se desmorona a lo largo de varios frames en vez de
//      hundir uno.
//
// Es el mismo patron que ya usan `g_sueltasPendientes` y `g_pastoTapado`.
//
// ⚠️ SE COMPRUEBA AL VACIARLA, NO AL LLENARLA. Se apunta la celda sin mirar
// que hay en ella: entre el apunte y el proceso pueden pasar cosas (el jugador
// tapa el hueco, otro grano ocupa la celda), asi que la unica lectura que vale
// es la del momento de procesar.
struct RevisionGranular { int x, y, z; };
inline std::vector<RevisionGranular> g_granularesPendientes;

// Tope de la cola. Una duna entera desmoronandose cabe de sobra; mas alla de
// esto se descarta lo nuevo, y el vigilante de abajo lo recupera porque cada
// grano que cae vuelve a apuntar a su vecino de arriba.
constexpr size_t MAX_GRANULARES_PENDIENTES = 4096;

// Cuantas celdas se resuelven por frame. Una duna de 16x16 son 256 columnas;
// a 256 por frame el desmoronamiento se ve fluido sin que el frame lo note
// (cada una es leer un bloque y, como mucho, dos setBlock).
constexpr int MAX_GRANULARES_POR_FRAME = 256;

// ============================================================================
// ⭐ LO QUE SE DESPRENDE SE CONVIERTE EN ITEMS, NO EN UNA PIEZA QUE CAE
// ============================================================================
// Se pidio que al romper el bloque de abajo, el arbol NO se venga abajo como
// una pieza solida: que los bloques desaparezcan y solo queden los items por
// el suelo, como cuando se rompe un bloque a mano.
//
// POR QUE UNA COLA Y NO UNA LLAMADA DIRECTA.
//
// `desprenderEstructura` recibe `World&`, no `GameState&`, y quien crea los
// items es `GameState::spawnItem`. Los tres sitios que llaman a
// `revisarSoporte` tampoco tienen GameState a mano (uno de ellos esta dentro
// de la propia fisica de caida).
//
// Pasar GameState por toda esa cadena obligaria a que el modulo de soporte
// estructural conociera el inventario, las particulas y el jugador -- que es
// justo lo que hoy NO sabe, y por eso se puede llamar desde donde sea.
//
// Con la cola, el desprendimiento solo APUNTA que hay que soltar algo, y el
// bucle principal --que si tiene GameState-- lo convierte en items. Es el
// mismo patron que ya usan `g_pencasCayendo` y `g_pastoTapado`.
struct SueltaPendiente {
    int x, y, z;
    BlockType tipo;
};
inline std::vector<SueltaPendiente> g_sueltasPendientes;

// Tope por si alguien derriba un bosque entero de una vez: mas alla de esto
// los items se pierden, pero el frame no se hunde intentando crear miles de
// entidades a la vez.
constexpr size_t MAX_SUELTAS_PENDIENTES = 2048;

// ⭐ HACIA DONDE CAE EL ARBOL
//
// Un arbol talado se vence hacia el lado CONTRARIO al hachazo: si le pegas
// desde el sur, cae hacia el norte, como al talar de verdad.
//
// Lo apunta updateMining justo antes de romper el bloque, y lo lee el
// desprendimiento. Es una global y no un parametro porque el camino que va de
// romper a desprender pasa por revisarSoporte, que es generico y no deberia
// saber nada de hachazos ni de arboles.
inline int g_golpeDirX = 0;
inline int g_golpeDirZ = 0;

// Se define mucho mas abajo (necesita World completo), pero se llama desde
// updateMining, que va antes.
class World;
void revisarSoporte(World& world, int x, int y, int z);

// Cuanto dura la caida. Corta a proposito: es un gesto, no una escena.
constexpr double PENCA_CAIDA_SEG = 0.40;

// Progreso de la caida de la penca que hay en esa posicion, o -1 si no esta
// cayendo. Lo consulta el mesher para inclinarla.
inline float pencaCaidaProgreso(int x, int y, int z) {
    for (const PencaCayendo& p : g_pencasCayendo) {
        if (p.x != x || p.y != y || p.z != z) continue;
        const double dt = g_tiempoJugadoSegundos - p.t0;
        if (dt < 0.0) return 0.0f;
        if (dt >= PENCA_CAIDA_SEG) return -1.0f;   // ya termino
        return (float)(dt / PENCA_CAIDA_SEG);
    }
    return -1.0f;
}

// ============================================================================
// ¿ESTE BLOQUE SOSTIENE UNA PENCA?
// ============================================================================
// Una penca suelta apoyada en algo solido no se queda de pie: es una pieza
// plana y pesada, sin nada que la sujete, asi que se tumba.
//
// ⭐ POR QUE ES UNA FUNCION Y NO UNA LAMBDA DENTRO DEL MESHER.
//
// La respuesta la necesitan DOS sitios:
//
//   - el MESHER, para decidir si dibuja la penca tumbada o de pie
//   - la COLOCACION, para decidir si lanza la animacion de caida
//
// Estaban separados, con listas de excepciones distintas escritas a mano. El
// resultado era el peor posible: sobre un bloque que estuviera en una lista y
// no en la otra, la animacion se disparaba y al terminar el mesher dejaba la
// penca DE PIE -- se caia y se volvia a levantar sola.
//
// Con una sola funcion no pueden discrepar.
//
// LO QUE NO SOSTIENE, y por que:
//   aire, agua, lava    no hay nada donde apoyarse
//   nopal               la penca encadena con la planta, no se tumba sobre ella
//   hojas, hierba,      ceden: una penca no se queda plana sobre follaje
//   ramas, raices
//
// LOS NIVELES DE BLOQUE SI SOSTIENEN, y es deliberado: media losa de piedra es
// una superficie tan firme como el bloque entero. No aparecen en las
// excepciones, asi que entran por la regla general.
inline bool nopalTieneApoyo(BlockType b) {
    return b != BLOCK_AIR && b != BLOCK_WATER && b != BLOCK_LAVA &&
           b != BLOCK_TALLGRASS && !isNopal(b) && !isRama(b) &&
           !esRaiz(b) &&
           b != BLOCK_LEAVES && b != BLOCK_LEAVES_ENCINO &&
           b != BLOCK_LEAVES_OYAMEL && b != BLOCK_LEAVES_OCOTE;
}


// ¿Este bloque encadena con un cladodio? Se unen entre si y con el resto de
// la planta, para que una penca pegada al tallo no deje costura.
// `propio` es el bloque que PREGUNTA. Hace falta porque una penca no encadena
// con otra penca: cada una es una pieza suelta y tiene que conservar su forma.
// Si se unieran, la caja se estiraria hacia la vecina y las dos acabarian
// pareciendo un solo bloque verde.
inline bool nopalEncadena(BlockType b, BlockType propio = BLOCK_AIR) {
    // PENCA CON PENCA: NO. Se pueden poner pegadas, pero cada una mantiene su
    // silueta en vez de fundirse con la de al lado.
    if (propio == BLOCK_NOPAL_FRUTO && b == BLOCK_NOPAL_FRUTO) return false;

    // LA QUE PONE EL JUGADOR NO ES PLANTA. PEDIDO: el item Nopal de Castilla
    // hace todo lo del nopal "excepto que se junte y una como la planta". Ni
    // ella se estira hacia la mata ni (porque abajo no aparece en la lista) la
    // mata se estira hacia ella. La mojada tampoco: sale siempre de un item.
    if (propio == BLOCK_NOPAL_PUESTO || propio == BLOCK_NOPAL_MOJADO) return false;

    // La TUNA queda FUERA a proposito: es un bloque independiente que se
    // apoya en la penca, no una parte de ella. Si encadenara, la penca se
    // estiraria hacia el fruto y perderia su forma.
    //
    // Las BASES si entran: una penca que nace a ras de suelo tiene que
    // soldarse con la base igual que con el tallo, o queda una costura de
    // aire justo en el arranque de la planta.
    return esCladodio(b) ||
           b == BLOCK_NOPAL_FRUTO ||
           b == BLOCK_NOPAL_TALLO ||
           b == BLOCK_NOPAL_BASE_PASTO || b == BLOCK_NOPAL_BASE_TIERRA ||
           b == BLOCK_NOPAL_BASE_ARENA || b == BLOCK_NOPAL_BASE_T_ARCILLA ||
           b == BLOCK_NOPAL_BASE_A_ARCILLA;
}

// ============================================================================
// ⭐ ¿ESTA PENCA LA PUSO EL JUGADOR, O LA GENERO UN NOPAL?
// ============================================================================
// Se pidio que la penca quede acostada SOLO cuando la coloca el jugador, y que
// las nacidas de un nopal conserven su forma de siempre.
//
// LAS DOS SON EL MISMO BLOQUE (BLOCK_NOPAL_FRUTO), asi que el ID no distingue.
// Pero hay una diferencia real en el mundo: la generacion SOLO coloca pencas
// PEGADAS a un cladodio -- comprueba `tocaCladodio` antes de escribir cada una
// -- mientras que la que pone el jugador cae donde el apunte.
//
// O sea: "pegada a la planta" = generada, "suelta" = puesta a mano. No es una
// marca guardada en el bloque, es una propiedad del sitio donde esta, y por
// eso sobrevive a guardar y cargar el mundo sin ocupar un solo byte.
//
// ⚠️ TIENE QUE SER UNA FUNCION Y NO ESTAR ESCRITA EN CADA SITIO. La responden
// CUATRO sitios --la orientacion de la forma, la caja de colision, el dibujo
// de la losa y el estirado hacia vecinos-- y si discreparan, la penca se veria
// plana y se colisionaria como un cubo, o al reves. Es el mismo patron que ya
// ha producido varios bugs aqui.
//
// ⚠️⚠️ Y MIRA TAMBIEN LAS DIAGONALES. Esto empezo mirando solo las seis caras
// rectas, y eso la dejaba EN DESACUERDO con `sueltaEnPlanta` --la condicion
// que usa la orientacion-- que si cuenta las diagonales a media fuerza.
//
// El desacuerdo se veia en un caso concreto y nada raro: una penca en diagonal
// a un cladodio, que es justo como sale un brote del borde superior de otra.
// `sueltaEnPlanta` la daba por pegada a la mata (se quedaba de pie) y esta
// funcion por suelta (el mesher le dibujaba la losa plana). O sea: de pie por
// dentro, tumbada por fuera.
//
// Un brote en diagonal ES parte de la planta, asi que la respuesta correcta
// para las dos es "pegada". Por eso se miran las 18 vecindades que mira
// `sueltaEnPlanta`: las 6 caras, las 8 diagonales verticales y las 4 esquinas
// del plano.
// La LISTA de vecindades vive en render/PencaDelJugador.h, junto a la
// explicacion de por que son esas 18 y no las 6 rectas. Aqui solo se le aplica
// `nopalEncadena`, que es lo que necesita conocer BlockType.
template <typename TGet>
inline bool pencaPuestaPorJugador(BlockType tipo, TGet get) {
    tipo = plantaSeca(tipo);
    // La hoja de maguey colocada siempre va acostada.
    if (esPiezaPosada(tipo)) return true;
    if (!esNopalDeCastilla(tipo) && tipo != BLOCK_NOPAL_MOJADO) return false;

    return Render::pencaSuelta([&](int dx, int dy, int dz) {
        return nopalEncadena(get(dx, dy, dz), tipo);
    });
}

constexpr int NOPAL_PATRONES      = 100;
constexpr int NOPAL_ORIENTACIONES = 6;
constexpr int NOPAL_FORMAS        = NOPAL_PATRONES * NOPAL_ORIENTACIONES;

// Calcula la forma a partir de los vecinos REALES. `get(dx,dy,dz)` devuelve
// el BlockType vecino.
//
// La ORIENTACION decide en que eje es fina la penca:
//   0,1 -> fina en Z  : losa VERTICAL mirando al norte/sur
//   2,3 -> fina en X  : losa VERTICAL mirando al este/oeste
//   4   -> fina en Y  : losa HORIZONTAL (una penca tumbada)
//   5   -> achatada   : algo mas gruesa en los tres ejes
// Si hay vecinos, mandan ellos: la penca se alinea con la direccion en la que
// la planta continua, que es lo que hace que las piezas encajen.
// ⭐ QUE PIEZAS DEL NOPAL SON UN CUBO ENTERO.
// PEDIDO: "cambia que los nopales de Castilla sean cubos totales con espinas
// realistas". Las piezas de la planta viva: el cladodio (en todas sus
// variantes) y la penca. No lo son la penca que el jugador deja en el suelo
// (esa conserva su forma de hoja caida; lo decide calcularFormaNopalCon), ni
// la mojada, ni las tunas.
inline bool nopalEsCuboTotal(BlockType t) {
    return esCladodio(t) || t == BLOCK_NOPAL_FRUTO;
}

// Cuanto ha crecido la tuna de esa casilla, de 0 (recien brotada) a 1 (hecha).
float tunaCrecimiento(int fx, int fy, int fz);

template <typename TGet>
NopalForma calcularFormaNopalCon(TGet get, int wx, int wy, int wz,
                                 BlockType tipo = BLOCK_NOPAL_CLADODIO) {
    NopalForma f{};
    f.tipo = tipo;

    f.uneXp     = nopalEncadena(get( 1, 0, 0), tipo);
    f.uneXm     = nopalEncadena(get(-1, 0, 0), tipo);
    f.uneZp     = nopalEncadena(get( 0, 0, 1), tipo);
    f.uneZm     = nopalEncadena(get( 0, 0,-1), tipo);
    f.uneArriba = nopalEncadena(get( 0, 1, 0), tipo);
    f.uneAbajo  = nopalEncadena(get( 0,-1, 0), tipo);

    unsigned h = (unsigned)(wx * 73856093) ^ (unsigned)(wy * 19349663) ^
                 (unsigned)(wz * 83492791);
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;

    int enX = (f.uneXp ? 1 : 0) + (f.uneXm ? 1 : 0);
    int enZ = (f.uneZp ? 1 : 0) + (f.uneZm ? 1 : 0);
    const int enY = (f.uneArriba ? 1 : 0) + (f.uneAbajo ? 1 : 0);

    // --- CONEXION EN DIAGONAL ---
    // Antes la penca solo miraba sus 6 caras rectas, asi que una vecina en
    // diagonal (arriba y al lado, que es como sale un brote real del borde
    // superior) no contaba para nada: la penca se orientaba al azar y las dos
    // quedaban cruzadas, sin continuidad.
    //
    // Ahora las diagonales tambien pesan, con la mitad de fuerza que una cara
    // entera: no llegan a estirar la caja (dos cubos en diagonal solo comparten
    // una arista y estirarlos dejaria un hueco), pero SI inclinan la
    // orientacion hacia ese lado, que es lo que hace que la mata fluya en vez
    // de verse a trozos.
    {
        int diagX = 0, diagZ = 0;
        for (int dy = -1; dy <= 1; dy += 2) {
            if (nopalEncadena(get( 1, dy, 0), tipo)) ++diagX;
            if (nopalEncadena(get(-1, dy, 0), tipo)) ++diagX;
            if (nopalEncadena(get( 0, dy, 1), tipo)) ++diagZ;
            if (nopalEncadena(get( 0, dy,-1), tipo)) ++diagZ;
        }
        // Diagonales del plano horizontal: brotes que salen de una esquina.
        if (nopalEncadena(get( 1, 0, 1), tipo) || nopalEncadena(get(-1, 0,-1), tipo) ||
            nopalEncadena(get( 1, 0,-1), tipo) || nopalEncadena(get(-1, 0, 1), tipo)) {
            // Una esquina no decanta ningun eje por si sola; suma a los dos
            // para que la penca prefiera alinearse antes que quedar suelta.
            ++diagX; ++diagZ;
        }
        enX += diagX / 2;
        enZ += diagZ / 2;
    }

    // ========================================================================
    // ORIENTACION SEGUN EL SITIO DONDE ESTA
    // ========================================================================
    // La penca no siempre cuelga igual: se adapta a donde la pongas.
    //
    //   PEGADA A UNA PARED  -> se apoya contra ella como una repisa, con la
    //                          cara ancha paralela al muro.
    //   TIRADA EN EL SUELO  -> queda tumbada, como una penca caida.
    //   COLGANDO DEL TECHO  -> igual que en el suelo pero por arriba.
    //   AL AIRE             -> de pie, que es como crece en la planta.
    //
    // El apoyo se busca en CUALQUIER bloque solido, no solo en los del nopal:
    // eso es lo que permite construir con ellas contra piedra, madera o lo
    // que sea.
    //
    // Prioridad: manda la planta (si encadena con otras pencas, se alinea con
    // ellas para no romper la mata) y solo si esta suelta decide el entorno.
    // Un bloque sirve de apoyo si es macizo: aire, agua, lava y la propia
    // vegetacion no sujetan nada. `isBlockSolid` esta definida mas abajo en el
    // archivo, asi que aqui va el mismo criterio en corto.
    // La regla vive en `nopalTieneApoyo` (declarada mas arriba) y no en una
    // lambda local: la usan TAMBIEN la colocacion --para decidir si lanza la
    // animacion de caida-- y los tests. Tenerla en dos sitios era el bug de
    // "la penca se cae y se vuelve a levantar sola".
    auto esApoyo = [](BlockType b) { return nopalTieneApoyo(b); };
    const bool apoyoAbajo  = esApoyo(get( 0,-1, 0));
    const bool apoyoArriba = esApoyo(get( 0, 1, 0));
    const bool paredXm     = esApoyo(get(-1, 0, 0));
    const bool paredXp     = esApoyo(get( 1, 0, 0));
    const bool paredZm     = esApoyo(get( 0, 0,-1));
    const bool paredZp     = esApoyo(get( 0, 0, 1));
    const bool hayPared    = paredXm || paredXp || paredZm || paredZp;
    const bool sueltaEnPlanta = (enX == 0 && enZ == 0 && enY == 0);

    // LA PENCA CAIDA MANDA SOBRE TODO.
    //
    // Una penca suelta apoyada en el suelo no se queda de pie: se cae. Es una
    // pieza plana y pesada, sin nada que la sujete, asi que queda TUMBADA con
    // su eje corto en vertical (orientacion 4, losa horizontal).
    //
    // Va lo primero porque tiene que ganar incluso a la pared: una penca en el
    // suelo pegada a un muro sigue estando en el suelo, y quedaria absurdo que
    // se levantara de canto solo por tener piedra al lado.
    //
    // Solo aplica a la PENCA suelta (BLOCK_NOPAL_FRUTO). Los cladodios de una
    // mata siguen de pie aunque toquen el suelo: los sujeta la planta.
    // ========================================================================
    // ⭐⭐ CAIDA SOLO SI ESTA SUELTA. LA DE LA MATA CONSERVA SU FORMA.
    // ========================================================================
    // Se pidio que la penca quede acostada SOLO cuando la coloca el jugador, y
    // que las generadas por un nopal conserven su forma de siempre.
    //
    // COMO SE DISTINGUEN, SI SON EL MISMO BLOQUE. Las dos son
    // BLOCK_NOPAL_FRUTO, asi que el ID no sirve. Pero hay una diferencia real
    // en el mundo: la generacion SOLO coloca pencas pegadas a un cladodio
    // --comprueba `tocaCladodio` antes de escribir cada una-- mientras que la
    // que pone el jugador cae donde el apunte, casi siempre lejos de la mata.
    //
    // La pregunta la responde `pencaPuestaPorJugador`, que es LA MISMA que
    // usan el mesher y la caja de colision.
    //
    // ⚠️ ANTES AQUI SE USABA `sueltaEnPlanta`, Y NO ERA EQUIVALENTE. Esa
    // variable cuenta las diagonales a media fuerza (ver enX/enZ mas arriba);
    // la funcion miraba solo las seis caras rectas. El desacuerdo se veia en
    // un caso nada raro -- una penca en diagonal a un cladodio, que es justo
    // como sale un brote del borde de otra: quedaba DE PIE por la orientacion
    // y TUMBADA por el dibujo.
    //
    // Ahora las dos preguntan a la misma funcion, asi que no pueden discrepar.
    //
    // Y manda sobre el resto de la cadena:
    //
    //   PEGADA A LA MATA  -> sigue la cadena de orientacion de siempre, que es
    //                        la que la alinea con sus vecinas y con el tallo.
    //   SUELTA            -> caida, como las tiras de nopal. Sin excepciones:
    //                        ni pared, ni diagonales, ni el hash del final
    //                        pueden levantarla.
    //
    // Lo que se conserva en los dos casos: el GIRO en el plano (el rumbo de
    // las 8 direcciones, mas abajo), asi que dos pencas tiradas juntas no
    // salen clonadas.
    //
    // ⚠️ NO SE MIRA EL APOYO. Una penca suelta EN EL AIRE tambien sale caida,
    // y es lo correcto: el jugador no puede colocar nada flotando (placeBlock
    // lo impide) y las que caen ya pasan por la animacion. Exigir apoyo aqui
    // reabriria el caso de "la penca se cae y se vuelve a levantar sola",
    // porque este mesher y la colocacion tendrian que coincidir en que es
    // suelo firme -- que es justo el bug que costo separar en su dia.
    const bool pencaCaida = pencaPuestaPorJugador(f.tipo, get);

    // Progreso de la caida, si esta cayendo ahora mismo. -1 = quieta.
    f.cayendo = pencaCaidaProgreso(wx, wy, wz);

    if (pencaCaida) {
        f.orientacion = 4;                          // tumbada, fina en Y
    } else if (pencasApiladas(f.tipo) > 1) {
        // Las pencas APILADAS mandan sobre todo lo demas: el jugador eligio al
        // colocarlas si las juntaba a lo ancho o a lo largo, y esa decision no
        // puede cambiarla el vecindario.
        f.orientacion = apiladoEnX(f.tipo) ? 2 : 0;
    } else if (enX > enZ && enX >= enY) {
        f.orientacion = 2 + (int)(h & 1u);          // se alarga en X
    } else if (enZ > enX && enZ >= enY) {
        f.orientacion = (int)(h & 1u);              // se alarga en Z
    } else if (enY > enX && enY > enZ) {
        f.orientacion = 4;                          // columna: losa tumbada
    } else if (sueltaEnPlanta && (apoyoAbajo || apoyoArriba) && !hayPared) {
        // EN EL SUELO (o pegada al techo) y sin pared cerca: se tumba.
        f.orientacion = 4;                          // losa horizontal
    } else if (sueltaEnPlanta && hayPared) {
        // CONTRA UNA PARED: la cara ancha se pone paralela al muro, como una
        // plataforma que sale de el. Si el muro esta al este u oeste, la penca
        // queda fina en X; si al norte o sur, fina en Z.
        f.orientacion = (paredXm || paredXp) ? 2 : 0;
    } else {
        // ====================================================================
        // ⭐ LA PENCA QUE BROTA HACIA ARRIBA SE QUEDA DE PIE
        // ====================================================================
        // Aqui caen las pencas que NO encadenan por ningun eje: tipicamente la
        // que acaba de brotar del arco superior de otra (toca a su padre solo
        // por la cara de abajo, que no cuenta como cadena).
        //
        // Antes esto era `h % 6`: SEIS orientaciones a cara o cruz, de las
        // cuales dos son tumbadas. O sea que un tercio de los brotes nuevos
        // salian ACOSTADOS en pleno aire, a media altura de la planta, sin
        // nada que los sostuviera. Es el rasgo que hacia que una nopalera se
        // viera como un monton de laminas tiradas en distintos angulos en vez
        // de una planta.
        //
        // La botanica no deja eso al azar: un cladodio nuevo crece en el plano
        // vertical, erguido, porque busca luz. Lo unico que varia de verdad es
        // HACIA DONDE mira su cara ancha -- y eso ya lo decide el `giro` de
        // mas abajo, que usa el vecindario real.
        //
        // Asi que aqui solo queda elegir en que eje es fina, y se hace con el
        // hash para que dos pencas contiguas no salgan clonadas:
        //
        //     0/1 -> losa vertical fina en Z      2/3 -> losa vertical fina en X
        //
        // Nunca 4 ni 5 (las tumbadas): una penca solo se acuesta si esta
        // TIRADA (la rama `pencaCaida` de arriba, que manda sobre todo) o si
        // corona una columna (`enY`), no por casualidad del hash.
        f.orientacion = (h & 2u) ? (2 + (int)(h & 1u)) : (int)(h & 1u);
    }

    // ========================================================================
    // LAS OCHO DIRECCIONES DEL PLANO
    // ========================================================================
    // La orientacion de arriba dice en que EJE es fina la penca, pero no si
    // esta mirando al norte, al noroeste o al sureste. Eso lo decide aqui el
    // GIRO, que es el rumbo de la penca en el plano horizontal:
    //
    //     0 = norte      1 = noreste    2 = este       3 = sureste
    //     4 = sur        5 = suroeste   6 = oeste      7 = noroeste
    //
    // Se saca de hacia donde tiene vecinos: la penca "apunta" al lado por el
    // que la planta continua. Si tiene vecinos en dos lados contiguos (por
    // ejemplo norte y este), el rumbo es la diagonal entre ambos (noreste),
    // que es lo que permite matas dobladas en vez de solo cruces rectas.
    {
        // Peso de cada rumbo cardinal segun los vecinos que hay por ese lado,
        // contando tambien los de arriba y abajo (un brote que sale en
        // diagonal cuenta para su lado).
        int pN = 0, pS = 0, pE = 0, pO = 0;
        for (int dy = -1; dy <= 1; ++dy) {
            if (nopalEncadena(get( 0, dy, 1), tipo)) pN += (dy == 0) ? 2 : 1;
            if (nopalEncadena(get( 0, dy,-1), tipo)) pS += (dy == 0) ? 2 : 1;
            if (nopalEncadena(get( 1, dy, 0), tipo)) pE += (dy == 0) ? 2 : 1;
            if (nopalEncadena(get(-1, dy, 0), tipo)) pO += (dy == 0) ? 2 : 1;
        }
        // Las esquinas del plano reparten su peso entre los dos rumbos que
        // las forman: asi una vecina al noreste inclina hacia el noreste.
        if (nopalEncadena(get( 1, 0, 1), tipo)) { ++pN; ++pE; }
        if (nopalEncadena(get( 1, 0,-1), tipo)) { ++pS; ++pE; }
        if (nopalEncadena(get(-1, 0, 1), tipo)) { ++pN; ++pO; }
        if (nopalEncadena(get(-1, 0,-1), tipo)) { ++pS; ++pO; }

        const int ejeNS = pN - pS;    // >0 mira al norte, <0 al sur
        const int ejeEO = pE - pO;    // >0 mira al este,  <0 al oeste

        if (ejeNS == 0 && ejeEO == 0) {
            // ================================================================
            // ⭐ LA PENCA SUELTA MIRA AL NORTE
            // ================================================================
            // PEDIDO: "que el item de nopal este mirando el norte".
            //
            // Antes el rumbo salia de un hash de la posicion
            // (`(h >> 5) % 8`), asi que una penca tirada en el suelo apuntaba
            // a una de las ocho direcciones segun la casilla donde cayera. El
            // motivo original era evitar que dos pencas contiguas salieran
            // calcadas -- que tiene sentido para la VEGETACION GENERADA, donde
            // la repeticion se nota.
            //
            // Pero una penca SUELTA no es vegetacion generada: es un objeto
            // que el jugador tiro o coloco, y ahi la regularidad es una
            // virtud. Un item que apunta a un lado distinto en cada casilla se
            // lee como un fallo, no como variedad.
            //
            // El norte (giro 0) es el rumbo de referencia del motor: es el +Z,
            // el mismo que usa la tabla de las ocho direcciones documentada
            // arriba. Elegirlo hace que todas las pencas del suelo queden
            // alineadas entre si.
            //
            // ⚠️ ESTO SOLO AFECTA AL CASO SIN VECINOS. Una penca que forma
            // parte de una mata sigue orientandose por donde continua la
            // planta (la rama `else`), que es lo que suelda la nopalera y no
            // se toca.
            f.giro = 0;   // 0 = norte
        } else {
            // Se traduce el par (NS, EO) al rumbo de 8 direcciones. Cuando los
            // dos ejes tienen peso parecido sale una DIAGONAL; cuando uno
            // domina, sale el cardinal.
            const int aNS = ejeNS < 0 ? -ejeNS : ejeNS;
            const int aEO = ejeEO < 0 ? -ejeEO : ejeEO;
            const bool diagonal = (aNS > 0 && aEO > 0);

            if (diagonal) {
                if (ejeNS > 0) f.giro = (ejeEO > 0) ? 1 : 7;   // NE o NO
                else           f.giro = (ejeEO > 0) ? 3 : 5;   // SE o SO
            } else if (aNS >= aEO) {
                f.giro = (ejeNS > 0) ? 0 : 4;                  // N o S
            } else {
                f.giro = (ejeEO > 0) ? 2 : 6;                  // E u O
            }
        }
    }

    // --- CAJA segun la orientacion ---
    // GROSOR de UNA penca. Al apilar varias en el mismo voxel el bloque se
    // ensancha: 5 px una, 10 dos, 15 tres. Es lo que permite juntar hasta
    // tres pencas sin gastar tres bloques.
    //
    // Dato de campo: una penca real mide 30-60 cm de largo por 1.9-2.8 cm de
    // grosor, o sea una relacion de ~1:20 (FAO/ICARDA, INIFAP). A escala de
    // voxel eso seria menos de un pixel, asi que 5 px es ya una concesion
    // generosa a la legibilidad; apilarlas es lo que acerca el volumen del
    // conjunto al de una mata real.
    // Al apilar varias pencas en el mismo voxel el grosor crece, con tope de
    // 15 px para que tres nunca se salgan del bloque.
    //
    // La PENCA suelta es mas PLANA que el cladodio de la mata: es una pieza
    // sola, no un grupo apretado de varias. El cladodio conserva sus 7 px.
    // ========================================================================
    // MEDIDAS DE LA PENCA: 15 de largo x 8 de ancho x 13 de grosor
    // ========================================================================
    // Son medidas de DISENO, elegidas para que la penca se lea bien como
    // bloque. No siguen la proporcion de la planta: de referencia, un
    // cladodio maduro real mide (108 ejemplares, Ramirez-Castano et al. 2023,
    // Rev. Col. Inv. Agroindustriales 10(2):88):
    //
    //     largo  37.13 cm (DE 5.23)
    //     ancho  16.64 cm (DE 2.89)
    //     grosor  1.15 cm (DE 0.22) en los lados
    //
    // A escala fiel eso daria 15 x 6.7 x 0.46 px: una lamina muy plana y
    // estrecha, que en la rejilla del voxel casi no se veria.
    //
    // Aqui la pieza queda MAS GRUESA QUE ANCHA (13 contra 8), justo al reves
    // que en la planta, donde el cladodio es catorce veces mas ancho que
    // grueso. Es intencionado: asi la penca se ve maciza en el voxel.
    //
    // El cladodio de la MATA conserva las suyas (8 de ancho, 7 de grosor):
    // no es una penca sola sino un grupo apretado de varias.
    const int nPencas = pencasApiladas(f.tipo);
    const bool esPencaSuelta = (esNopalDeCastilla(f.tipo) ||
                                f.tipo == BLOCK_NOPAL_MOJADO);

    constexpr float PENCA_LARGO  = 15.00f / 16.0f;
    constexpr float PENCA_ANCHO2 =  8.00f / 16.0f;
    constexpr float PENCA_GRUESO = 13.00f / 16.0f;
    constexpr float MATA_ANCHO   =  8.00f / 16.0f;
    constexpr float MATA_GRUESO  =  7.00f / 16.0f;

    const float anchoBase  = esPencaSuelta ? PENCA_ANCHO2 : MATA_ANCHO;
    const float grosorBase = esPencaSuelta ? PENCA_GRUESO : MATA_GRUESO;

    float GROSOR = grosorBase * (float)nPencas;
    if (GROSOR > 15.0f / 16.0f) GROSOR = 15.0f / 16.0f;
    const float c0 = 0.5f - GROSOR * 0.5f;
    const float c1 = 0.5f + GROSOR * 0.5f;
    const float M  = 0.5f - anchoBase * 0.5f;   // margen del lado ancho
    const float A0 = M, A1 = 1.0f - M;

    // ⭐ NINGUNA cara puede caer EXACTAMENTE en 0.0 o 1.0: ahi coincidiria de
    // plano con la cara del bloque vecino y las dos pelearian en el depth
    // buffer, de modo que segun el angulo de camara desaparece una u otra.
    // Ese es el motivo de que "al mirar desde arriba falte la cara norte".
    // Un margen de medio milesimo es invisible y separa los planos.
    constexpr float EPS_Y = 0.0005f;
    // El LARGO de la penca: 15 px, centrado en el bloque. El cladodio de la
    // mata sigue ocupando todo el alto, porque encadena con los de arriba y
    // abajo y un hueco rompería la columna.
    const float largoBase = esPencaSuelta ? PENCA_LARGO : (1.0f - 2.0f * EPS_Y);
    const float Y0 = 0.5f - largoBase * 0.5f;
    const float Y1 = 0.5f + largoBase * 0.5f;

    switch (f.orientacion) {
        case 0: case 1:   // losa VERTICAL fina en Z
            f.minX = A0; f.maxX = A1;
            f.minY = Y0; f.maxY = Y1;
            f.minZ = c0; f.maxZ = c1;
            break;
        case 2: case 3:   // losa VERTICAL fina en X
            f.minX = c0; f.maxX = c1;
            f.minY = Y0; f.maxY = Y1;
            f.minZ = A0; f.maxZ = A1;
            break;
        case 4: {         // losa HORIZONTAL (tumbada)
            f.minX = A0; f.maxX = A1;
            f.minY = c0; f.maxY = c1;
            f.minZ = A0; f.maxZ = A1;

            // ⭐⭐ LA PENCA TIRADA ES UNA LAMINA, NO UN LADRILLO DE CANTO.
            //
            // "ESTA LEVANTADO EL NOPAL LA PENCA", y con razon: el GROSOR de la
            // penca suelta es de 13 px, y en esta orientacion el grosor es
            // justo lo que va en VERTICAL. O sea que la penca "tumbada" medía
            // 13 de alto por 8 de ancho -- MAS ALTA QUE ANCHA. No parecia
            // tirada en el suelo: parecia un ladrillo puesto de canto.
            //
            // Los 13 px vienen de la penca DE PIE, donde tienen sentido: ahi
            // el grosor es la profundidad y hace que la pieza se vea maciza en
            // el voxel. Al tumbarla, ese mismo numero es lo que la levanta.
            //
            // La referencia que se pidio son las TIRAS de nopal, que usan 3 px
            // de alto (ver BLOCK_NOPAL_TIRAS en el mesher). Y coincide con el
            // dato real: un cladodio mide 1,15 cm de grosor sobre 37 de largo
            // (108 ejemplares, Ramirez-Castano et al. 2023) -- una PLACA, con
            // una relacion de 1:32. A escala de voxel eso es medio pixel.
            //
            // 5 px es el compromiso: se lee como lamina echada en el suelo y
            // conserva canto suficiente para verse desde un lado. Sigue siendo
            // cuatro veces mas gruesa que la tira, porque una penca entera
            // tiene mas cuerpo que unas tiras cortadas.
            //
            // ⚠️ Y LA CAJA TIENE QUE SER LA DE LA LOSA QUE SE DIBUJA.
            //
            // El mesher dibuja la penca tirada con la MISMA geometria que las
            // tiras de nopal: un cuadrado de 14 px (M..1-M) por 5 de alto.
            // Aqui la caja salia de A0..A1, que son 8 px de ancho.
            //
            // Con los dos valores distintos volvia el tiron: la animacion
            // acababa en 8 px de ancho y el dibujo de reposo la ponia en 14.
            // Es la MISMA clase de fallo que este archivo ya ha tenido tres
            // veces -- dos sitios calculando la misma forma por separado --
            // asi que aqui se toman literalmente las constantes del mesher.
            if (esNopalDeCastilla(f.tipo) || f.tipo == BLOCK_NOPAL_MOJADO) {
                constexpr float GRUESO_TIRADA = 5.0f / 16.0f;
                constexpr float MARGEN_LOSA   = 1.0f / 16.0f;
                f.minX = MARGEN_LOSA;  f.maxX = 1.0f - MARGEN_LOSA;
                f.minZ = MARGEN_LOSA;  f.maxZ = 1.0f - MARGEN_LOSA;
                f.minY = EPS_Y;
                f.maxY = EPS_Y + GRUESO_TIRADA;
            }

            // ⭐ SI DEBAJO HAY UN NIVEL, LA PENCA SE POSA ENCIMA DE EL.
            //
            // Un nivel parcial no llena su voxel: media losa llega a 0.5, no a
            // 1.0. La penca tumbada se dibuja centrada en SU voxel, asi que
            // sobre medio bloque quedaba flotando en el aire con el hueco a la
            // vista.
            //
            // Es el mismo ajuste que ya hacen los guijarros (ver la caja de
            // esGuijarro): la pieza BAJA hasta apoyarse en la cara de arriba
            // del nivel. `alturaDe` da esa altura en fraccion de voxel, y al
            // restarle 1 queda el desplazamiento negativo que hay que aplicar.
            {
                const BlockType debajo = get(0, -1, 0);
                if (esNivelParcial(debajo)) {
                    const float baja = 1.0f - alturaDe(debajo);
                    f.minY -= baja;
                    f.maxY -= baja;
                }
            }
            break;
        }
        default: {        // bloque ACHATADO
            const float g = GROSOR * 1.6f;
            const float d0 = 0.5f - g * 0.5f, d1 = 0.5f + g * 0.5f;
            f.minX = d0; f.maxX = d1;
            f.minY = Y0; f.maxY = Y1;
            f.minZ = d0; f.maxZ = d1;
            break;
        }
    }

    // --- PENCA INCLINADA (diagonal) ---
    // Un nopal real no es una reja de pencas verticales: se dobla. Medido en
    // Opuntia puberula, el 95% de los cladodios tienen menos de 50 grados de
    // inclinacion respecto a la vertical, y el angulo baja cuanto menos luz
    // hay (Sortibran et al. 2005, Am. J. Bot. 92:700).
    //
    // Aqui la penca diagonal se dibuja tumbada ~45 grados: es el valor central
    // de ese rango y el que mas se nota en una rejilla de voxeles. `inclina`
    // dice cuanto se desplaza la parte alta respecto a la baja, y el mesher lo
    // aplica al emitir las caras.
    f.inclina = 0.0f;
    if (f.tipo == BLOCK_NOPAL_CLADODIO_DIAG) {
        // El sentido depende de la posicion, para que dos pencas contiguas no
        // se doblen siempre igual y la mata quede con forma natural.
        f.inclina = ((h >> 7) & 1u) ? 0.42f : -0.42f;
        // Se dobla en el eje ANCHO de la losa, que es donde tiene recorrido.
        f.inclinaEnX = (f.orientacion == 0 || f.orientacion == 1);
    }

    // ========================================================================
    // LA CAIDA: DE PIE A TUMBADA
    // ========================================================================
    // Mientras cae, la caja se interpola entre la penca DE PIE (larga en Y,
    // fina en su eje corto) y la penca TUMBADA (fina en Y, larga en el plano).
    // Es lo que da la sensacion de que se vence por su peso.
    //
    // La curva no es lineal: t*t hace que arranque despacio y acelere, que es
    // como cae algo por gravedad. Una interpolacion recta se ve mecanica.
    if (f.cayendo >= 0.0f) {
        const float t = f.cayendo * f.cayendo;      // gravedad: acelera

        // De pie: larga en Y, del grosor en los otros dos ejes.
        const float dePieY0 = 0.5f - PENCA_LARGO * 0.5f;
        const float dePieY1 = 0.5f + PENCA_LARGO * 0.5f;
        const float dePieA0 = 0.5f - PENCA_ANCHO2 * 0.5f;
        const float dePieA1 = 0.5f + PENCA_ANCHO2 * 0.5f;
        const float dePieG0 = 0.5f - PENCA_GRUESO * 0.5f;
        const float dePieG1 = 0.5f + PENCA_GRUESO * 0.5f;

        // ====================================================================
        // ⭐ LA CAIDA TIENE QUE ACABAR EXACTAMENTE EN LA CAJA DE REPOSO
        // ====================================================================
        // BUG QUE ESTO CORRIGE: al colocar una penca "se estiraba mucho y
        // luego volvia a su forma". Era literal, y el salto estaba medido en
        // el propio codigo sin que nadie lo cruzara:
        //
        //   La animacion terminaba en   X = 15 px  (PENCA_LARGO)
        //   El reposo (orientacion 4) es X =  8 px  (A0..A1)
        //
        // O sea que la penca crecia hasta casi el doble de ancha durante los
        // 0,40 s de la caida y, al acabar, pegaba un tiron de vuelta a su
        // tamano real. Lo mismo en Y: la animacion la dejaba apoyada en el
        // suelo del voxel (EPS_Y) y el reposo la pone CENTRADA (c0..c1).
        //
        // La causa es que las dos formas se escribieron por separado: la
        // animacion interpolaba hacia "una penca tumbada" imaginaria en vez de
        // hacia LA penca tumbada que el mesher dibuja un momento despues.
        //
        // Ahora el destino se toma de las MISMAS constantes que usa
        // `case 4`, asi que por construccion no puede haber salto: en t=1 la
        // caja de la animacion y la de reposo son la misma.
        //
        // ⚠️ Se usan A0/A1 y c0/c1, no valores nuevos. Si alguien cambia el
        // tamano de la penca en un sitio, los dos cambian juntos.
        float finX0 = A0, finX1 = A1;   // identico a `case 4`
        float finY0 = c0, finY1 = c1;
        float finZ0 = A0, finZ1 = A1;

        // Y la penca suelta acaba siendo la LOSA que dibuja el mesher: 14 px
        // de lado por 5 de alto, la misma geometria que las tiras de nopal.
        // Mismos valores que `case 4`, por la razon de siempre: si los dos no
        // coinciden, vuelve el tiron del final.
        if (esNopalDeCastilla(f.tipo) || f.tipo == BLOCK_NOPAL_MOJADO) {
            constexpr float GRUESO_TIRADA = 5.0f / 16.0f;
            constexpr float MARGEN_LOSA   = 1.0f / 16.0f;
            finX0 = MARGEN_LOSA;  finX1 = 1.0f - MARGEN_LOSA;
            finZ0 = MARGEN_LOSA;  finZ1 = 1.0f - MARGEN_LOSA;
            finY0 = EPS_Y;
            finY1 = EPS_Y + GRUESO_TIRADA;
        }

        // Y el mismo descenso si debajo hay un nivel parcial, por la misma
        // razon: si la animacion acabara centrada y el reposo bajado, el
        // tiron reaparece -- solo que en vertical en vez de en anchura.
        {
            const BlockType debajoCae = get(0, -1, 0);
            if (esNivelParcial(debajoCae)) {
                const float baja = 1.0f - alturaDe(debajoCae);
                finY0 -= baja;
                finY1 -= baja;
            }
        }

        auto mezcla = [t](float a, float b) { return a + (b - a) * t; };

        f.minY = mezcla(dePieY0, finY0);
        f.maxY = mezcla(dePieY1, finY1);
        f.minX = mezcla(dePieA0, finX0);
        f.maxX = mezcla(dePieA1, finX1);
        f.minZ = mezcla(dePieG0, finZ0);
        f.maxZ = mezcla(dePieG1, finZ1);
        return f;   // la caida manda: nada mas puede tocar la caja
    }

    // ========================================================================
    // ENSANCHAR EN TODO EJE CON VECINO
    // ========================================================================
    // La orientacion elige UN eje fino, pero un cladodio puede tener vecinos
    // en VARIOS a la vez (una L, una T, una columna con brazo...). Si el eje
    // fino coincide con uno de esos, la penca se queda estrecha justo por
    // donde deberia unirse y aparece un escalon o un hueco.
    //
    // Solucion: la caja se ESTIRA hasta el borde por el lado que tiene
    // vecino, para que las dos piezas se toquen.
    //
    // BUG QUE ESTO CORRIGE: antes se ensanchaba el EJE ENTERO, poniendo los
    // dos extremos en 0.07 y 0.93 en cuanto hubiera vecino por UN lado. Una
    // penca rodeada acababa midiendo 13.8 x 16 x 13.8 px, o sea el voxel casi
    // completo: se veia como un CUBO VERDE liso, sin silueta ni espinas.
    //
    // Ahora la pieza se DESPLAZA hacia el vecino en vez de estirarse: se
    // corre hasta que su cara toca el borde, conservando su tamano. La union
    // se ve igual de continua -- lo que importa es que la cara TOQUE -- y la
    // penca sigue midiendo lo que debe.
    //
    // Solo cuando hay vecino a AMBOS lados del mismo eje hay que estirar, y
    // ahi no queda otra: la pieza tiene que cubrir el hueco entero.
    constexpr float BORDE = 0.0005f;

    // Estira o desplaza un eje segun por donde tenga vecinos.
    auto ajustar = [BORDE](bool haciaMenos, bool haciaMas, float& lo, float& hi) {
        const float tam = hi - lo;
        if (haciaMenos && haciaMas) {          // los dos lados: hay que estirar
            lo = BORDE; hi = 1.0f - BORDE;
        } else if (haciaMenos) {               // solo uno: se desplaza
            lo = BORDE; hi = BORDE + tam;
        } else if (haciaMas) {
            hi = 1.0f - BORDE; lo = hi - tam;
        }
    };

    // ⭐ LA PENCA CAIDA NO SE ESTIRA HACIA NADIE.
    //
    // Este ajuste existe para los cladodios de una MATA: son piezas de una
    // misma planta y tienen que soldarse entre si o queda costura.
    //
    // Una penca TIRADA EN EL SUELO no es eso. Es una pieza cortada y suelta,
    // como las tiras de nopal, y tiene que conservar su silueta: si se
    // estirara hacia el vecino, dos pencas contiguas se fundirian en una losa
    // verde continua y se perderia que son dos objetos.
    //
    // Es ademas lo que la protege de deformarse: sin esto, la caja recien
    // interpolada por la caida se estiraba acto seguido hacia los lados con
    // vecino, que es otra via para el mismo "se estira" que se reporto.
    if (!pencaCaida) {
        ajustar(f.uneXm,    f.uneXp,     f.minX, f.maxX);
        ajustar(f.uneZm,    f.uneZp,     f.minZ, f.maxZ);
        ajustar(f.uneAbajo, f.uneArriba, f.minY, f.maxY);
    }

    // --- LLEGAR HASTA LA TUNA ---
    // La tuna se queda dentro de SU voxel, asi que si la penca tampoco llega
    // al suyo queda un hilo de aire entre las dos. La penca es la que cede:
    // se estira hasta el borde por el lado donde tiene fruto.
    //
    // Solo se ALARGA hacia ese lado, nunca se encoge, asi que la silueta se
    // conserva. Y como sigue sin salirse del voxel, lo que se ve es
    // exactamente lo que se puede seleccionar.
    //
    // Tampoco se aplica a la penca CAIDA: una penca tirada en el suelo no
    // sostiene ningun fruto, asi que no tiene a que llegar -- y estirarse
    // seria deformarla por otra via.
    if (!pencaCaida) {
        auto hayTuna = [&](int dx, int dy, int dz) {
            return esTuna(get(dx, dy, dz));
        };
        if (hayTuna(-1, 0, 0) && f.minX > BORDE) f.minX = BORDE;
        if (hayTuna( 1, 0, 0) && f.maxX < 1.0f - BORDE) f.maxX = 1.0f - BORDE;
        if (hayTuna( 0, 0,-1) && f.minZ > BORDE) f.minZ = BORDE;
        if (hayTuna( 0, 0, 1) && f.maxZ < 1.0f - BORDE) f.maxZ = 1.0f - BORDE;
        if (hayTuna( 0,-1, 0) && f.minY > BORDE) f.minY = BORDE;
        if (hayTuna( 0, 1, 0) && f.maxY < 1.0f - BORDE) f.maxY = 1.0f - BORDE;
    }

    // Compatibilidad con el codigo que razona en "eje largo".
    f.ejeX     = (f.orientacion == 2 || f.orientacion == 3);
    f.unePlus  = f.ejeX ? f.uneXp : f.uneZp;
    f.uneMenos = f.ejeX ? f.uneXm : f.uneZm;

    // --- PATRON (0..99) ---
    // 64 combinaciones de vecindad + 36 variantes de crecimiento.
    const int bits = (f.uneXp ? 1 : 0) | (f.uneXm ? 2 : 0) |
                     (f.uneZp ? 4 : 0) | (f.uneZm ? 8 : 0) |
                     (f.uneArriba ? 16 : 0) | (f.uneAbajo ? 32 : 0);
    const int variante = (int)((h >> 4) % 36u);
    f.patron = bits;
    if (bits >= 28) f.patron = 64 + variante;
    if (f.patron >= NOPAL_PATRONES) f.patron = NOPAL_PATRONES - 1;

    f.forma = f.patron * NOPAL_ORIENTACIONES + f.orientacion;

    // ========================================================================
    // LA SILUETA PROPIA DE ESTA PENCA
    // ========================================================================
    // Tres numeros sacados del hash de la posicion. Se usan BITS DISTINTOS de
    // `h` para cada uno: compartirlos los correlacionaria y las pencas anchas
    // saldrian siempre tambien las de cuello mas cerrado, que es un patron
    // visible. Es la misma precaucion que el generador de terreno toma con sus
    // seeds derivados (ver ClimateGenerator).
    {
        // Ancho: 0.83..1.17 (la DE medida del ancho, +-17%).
        const unsigned a = (h >> 7) % 35u;
        f.escalaAncho = 0.83f + (float)a * 0.01f;

        // Punto mas ancho: 0.50..0.68 del largo desde la base. Por encima de
        // 0.58 la penca se lee claramente obovada; hacia 0.50 queda eliptica.
        const unsigned b = (h >> 13) % 19u;
        f.alturaMaxAncho = 0.50f + (float)b * 0.01f;

        // Cuello de insercion: 0.18..0.34 del ancho maximo (medido 20-30%).
        const unsigned c = (h >> 19) % 17u;
        f.cuello = 0.18f + (float)c * 0.01f;

        // ====================================================================
        // EL ANGULO DE VERDAD, NO UN RUMBO DE OCHO PASOS
        // ====================================================================
        // `giro` daba 8 rumbos y el mesher los conseguia DESPLAZANDO cada
        // rodaja en el eje perpendicular: el conjunto subia torcido pero cada
        // rodaja seguia siendo una caja alineada con los ejes del mundo. A 45
        // grados eso no es una penca cruzada, es una escalera de cajas.
        //
        // Aqui el angulo es continuo y el mesher ROTA las cuatro esquinas de
        // cada rodaja. Dos consecuencias:
        //
        //   - Los rumbos intermedios se ven de verdad (una penca a 23 grados).
        //   - Dos pencas contiguas ya no salen paralelas, que era lo que hacia
        //     que una mata se leyera como una reja.
        //
        // Se ancla al rumbo de 8 para no pelearse con el: el rumbo sigue
        // decidiendo HACIA DONDE mira la penca (eso lo dicta la vecindad, y es
        // lo que mantiene la mata coherente), y el angulo anade el desvio fino
        // de +-22 grados alrededor de el. Asi la planta sigue fluyendo y
        // ademas ninguna pieza queda clavada en la rejilla.
        const float rumbo = (float)f.giro * 0.7853982f;      // giro * 45 grados
        const unsigned d = (h >> 23) % 45u;                  // 0..44
        const float desvio = ((float)d - 22.0f) * 0.0174533f; // +-22 grados
        f.anguloY = rumbo + desvio;
    }

    // ⭐ CUBO TOTAL: la pieza de la planta llena su casilla. Va al final para
    // que mande sobre todo lo anterior (losa, giro, inclinacion): la caja es
    // la del voxel, y es la misma para dibujar, chocar y seleccionar.
    if (nopalEsCuboTotal(tipo) && !pencaCaida) {
        f.cuboTotal = true;
        f.minX = f.minY = f.minZ = 0.0f;
        f.maxX = f.maxY = f.maxZ = 1.0f;
        f.inclina = 0.0f;
        f.anguloY = 0.0f;
    }

    return f;
}

// ============================================================================
// HITBOX DE LOS BLOQUES CON FORMA PROPIA
// ============================================================================
// ============================================================================
// GEOMETRIA DE LAS TUNAS
// ============================================================================
// La tuna no es un bloque: es un bulto de 6x4x4 pixeles que sale del filo
// superior del cladodio. Como la dibuja el mesher Y ademas tiene colision,
// las dos partes tienen que calcular EXACTAMENTE lo mismo o el jugador
// chocaria donde no ve nada (o atravesaria lo que si ve).
//
// Por eso el reparto vive aqui, en un solo sitio, y lo llaman los dos.
// `salida(i, tx0,tx1, ty0,ty1, tz0,tz1)` recibe cada tuna encontrada.
constexpr float TUNA_ALTO    = 6.0f / 16.0f;
constexpr float TUNA_ANCHO   = 4.0f / 16.0f;
constexpr float TUNA_EMPOTRE = 1.5f / 16.0f;
constexpr int   TUNA_MAX     = 3;

// Cuanto se rebaja el filo superior de la penca cuando lleva fruto. La tuna
// se planta en ese hueco y asoma por encima del filo: ese contraste es lo que
// hace que se vea en relieve, sin que la caja tenga que salirse del voxel.
constexpr float TUNA_HUECO   = 4.0f / 16.0f;

template <typename TSalida>
void tunasDelCladodio(int wx, int wy, int wz,
                      float bx0, float bx1, float by0, float by1,
                      float bz0, float bz1, float eps, TSalida salida) {
    // La tuna crece HACIA ARRIBA, de pie sobre el filo superior de la penca:
    // es como cuelga el fruto en un nopal real, con su eje largo vertical.
    //
    // El fruto ocupa 6 px de alto, asi que la penca le cede esos 6 px de su
    // parte alta: la tuna arranca dentro de ella (empotrada, sin junta a la
    // vista) y sobresale por encima del filo. Como el voxel mide 16 y la
    // penca llega arriba del todo, el fruto se planta ligeramente mas abajo
    // para que quepa entero sin recortarse contra el techo.
    const float grosorX = bx1 - bx0;
    const float grosorZ = bz1 - bz0;
    const bool  finaEnZ = grosorZ <= grosorX;   // losa vertical mirando N/S

    // Se reparten a lo largo del filo (el eje largo de la penca).
    const float largo = finaEnZ ? grosorX : grosorZ;
    int nTunas = (int)(largo / (TUNA_ANCHO * 1.6f));
    if (nTunas > TUNA_MAX) nTunas = TUNA_MAX;
    if (nTunas < 1) nTunas = 1;

    // Altura: la tuna se planta DE PIE, con su tope en el techo del voxel.
    //
    // Podria pensarse en dejarla asomar al voxel de arriba para que
    // sobresalga mas, pero seria un error: tanto la colision como el raycast
    // recorren el mundo celda a celda y consultan la caja de CADA celda, asi
    // que la parte que invadiera la celda vecina no se detectaria desde ella
    // y el jugador la atravesaria justo por donde asoma. La caja tiene que
    // quedarse dentro de su voxel.
    //
    // Para que aun asi se vea en relieve, quien dibuja la penca le recorta el
    // filo superior (ver TUNA_HUECO) y ahi es donde se planta el fruto: la
    // tuna sobresale sobre la penca, no sobre el bloque.
    const float ty1 = 1.0f - eps;
    const float ty0 = ty1 - TUNA_ALTO;
    if (ty0 < by0) return;                      // penca sin sitio: sin fruto

    for (int i = 0; i < nTunas; ++i) {
        unsigned ht = (unsigned)(wx * 374761393) ^ (unsigned)(wy * 668265263)
                    ^ (unsigned)(wz * 2246822519u) ^ (unsigned)(i * 83492791);
        ht ^= ht >> 15; ht *= 2654435761u; ht ^= ht >> 13;
        if ((int)(ht % 100u) >= 42) continue;   // no todos los sitios dan fruto

        // Posicion a lo largo del filo.
        const float t = (nTunas == 1) ? 0.5f
                                      : (0.22f + 0.56f * i / (float)(nTunas - 1));

        // El fruto se centra en el grosor de la penca: al ser esta mas fina
        // (5 px) que la tuna (4), queda montado sobre ella sin volar.
        if (finaEnZ) {
            const float ex = bx0 + grosorX * t;
            const float cz = (bz0 + bz1) * 0.5f;
            salida(i, ex - TUNA_ANCHO * 0.5f, ex + TUNA_ANCHO * 0.5f,
                      ty0, ty1,
                      cz - TUNA_ANCHO * 0.5f, cz + TUNA_ANCHO * 0.5f);
        } else {
            const float ez = bz0 + grosorZ * t;
            const float cx = (bx0 + bx1) * 0.5f;
            salida(i, cx - TUNA_ANCHO * 0.5f, cx + TUNA_ANCHO * 0.5f,
                      ty0, ty1,
                      ez - TUNA_ANCHO * 0.5f, ez + TUNA_ANCHO * 0.5f);
        }
    }
}

// ============================================================================
// CAJA DE LA TUNA, CONECTADA A LA PENCA
// ============================================================================
// La tuna mantiene su tamano de fruto (6 de alto x 4x4) pero se ESTIRA hacia
// los cladodios que tiene al lado, para que las dos piezas se toquen y no
// quede un hueco de aire entre el fruto y la planta.
//
// Se estira, no se mueve: asi el fruto conserva su volumen y su silueta, y
// sigue siendo seleccionable con su propia caja. Como el estiramiento llega
// justo al borde del voxel, la cara de la tuna queda pegada a la de la penca.
//
// El EPS impide que las dos caras caigan en el MISMO plano: dos superficies
// coplanares pelean en el depth buffer y, segun el angulo de camara,
// desaparece una u otra. Es el mismo motivo por el que la penca nunca toca
// 0.0 ni 1.0 exactos.
// `empotrar` = true solo para DIBUJAR: mete el fruto 2 px dentro de la penca
// para que la union no deje aire a la vista. Para colisionar y seleccionar va
// en false, porque una caja que se sale del voxel no se detecta desde la celda
// vecina (el motor recorre el mundo celda a celda) y el jugador la
// atravesaria justo por donde sobresale.
// ⭐ `crecida` (0..1): LA TUNA CRECE. PEDIDO: "que las tunas crezcan mejor".
// Antes el fruto media lo mismo desde que brotaba hasta que maduraba; solo
// cambiaba de color. Ahora nace como un boton (la mitad de ancho y menos de la
// mitad de largo) y engorda hasta su tamano, siempre pegado a la penca.
template <typename TGet>
void tunaCajaCon(TGet get,
                 float& minX, float& minY, float& minZ,
                 float& maxX, float& maxY, float& maxZ,
                 bool empotrar = false, float crecida = 1.0f) {
    constexpr float EPS = 0.0005f;
    if (crecida < 0.0f) crecida = 0.0f;
    if (crecida > 1.0f) crecida = 1.0f;
    const float TUNA_ALTO  = ::TUNA_ALTO  * (0.42f + 0.58f * crecida);
    const float TUNA_ANCHO = ::TUNA_ANCHO * (0.50f + 0.50f * crecida);
    const float a0 = 0.5f - TUNA_ANCHO * 0.5f;
    const float a1 = 0.5f + TUNA_ANCHO * 0.5f;

    // ========================================================================
    // ORIENTACION DE LA TUNA SEGUN DONDE ESTA APOYADA
    // ========================================================================
    // El fruto mide 6 px en su eje largo por 4x4 en los otros dos. Ese eje
    // largo NO es siempre la vertical: apunta hacia AFUERA del bloque que lo
    // sostiene, que es como cuelga una tuna de verdad.
    //
    //   apoyo debajo  -> de pie, creciendo hacia arriba (lo normal)
    //   apoyo encima  -> colgando hacia abajo
    //   apoyo al lado -> saliendo en horizontal de esa pared
    // ⭐ PRIMERO, EL NOPAL. La tuna nace de una penca, y es ESA la que decide
    // hacia donde apunta. Antes se miraba "cualquier bloque", empezando por el
    // de debajo: una tuna que salia del costado de una penca, con tierra o
    // con otra cosa debajo, se dibujaba de pie sobre eso y separada de su
    // penca -- un fruto suelto en el aire junto a la planta. Solo si no hay
    // nopal en ninguna cara (una tuna que puso el jugador) se usa lo que haya.
    auto esDeNopal = [&](int dx, int dy, int dz) {
        const BlockType b = get(dx, dy, dz);
        // (BLOCK_NOPAL_TALLO: la pieza de un nopal plantado que esta creciendo.)
        return esCladodio(b) || esNopalDeCastilla(b) || b == BLOCK_NOPAL_TALLO;
    };
    const bool hayNopal = esDeNopal(0, -1, 0) || esDeNopal(0, 1, 0) || esDeNopal(-1, 0, 0) ||
                          esDeNopal(1, 0, 0) || esDeNopal(0, 0, -1) || esDeNopal(0, 0, 1);
    auto sostiene = [&](int dx, int dy, int dz) {
        if (hayNopal) return esDeNopal(dx, dy, dz);
        const BlockType b = get(dx, dy, dz);
        return b != BLOCK_AIR && b != BLOCK_WATER && b != BLOCK_LAVA &&
               !esTuna(b);
    };

    if (sostiene(0, -1, 0)) {                 // se apoya en el suelo: de pie
        minX = a0;   maxX = a1;
        minZ = a0;   maxZ = a1;
        minY = EPS;  maxY = EPS + TUNA_ALTO;
    } else if (sostiene(0, 1, 0)) {           // colgada del techo
        minX = a0;   maxX = a1;
        minZ = a0;   maxZ = a1;
        maxY = 1.0f - EPS;  minY = maxY - TUNA_ALTO;
    } else if (sostiene(-1, 0, 0)) {          // sale de una pared al oeste
        minX = EPS;  maxX = EPS + TUNA_ALTO;
        minY = a0;   maxY = a1;
        minZ = a0;   maxZ = a1;
    } else if (sostiene(1, 0, 0)) {           // pared al este
        maxX = 1.0f - EPS;  minX = maxX - TUNA_ALTO;
        minY = a0;   maxY = a1;
        minZ = a0;   maxZ = a1;
    } else if (sostiene(0, 0, -1)) {          // pared al sur
        minZ = EPS;  maxZ = EPS + TUNA_ALTO;
        minX = a0;   maxX = a1;
        minY = a0;   maxY = a1;
    } else if (sostiene(0, 0, 1)) {           // pared al norte
        maxZ = 1.0f - EPS;  minZ = maxZ - TUNA_ALTO;
        minX = a0;   maxX = a1;
        minY = a0;   maxY = a1;
    } else {                                   // sin apoyo: de pie, centrada
        minX = a0;   maxX = a1;
        minZ = a0;   maxZ = a1;
        minY = EPS;  maxY = EPS + TUNA_ALTO;
    }

    // ========================================================================
    // LA TUNA SOLO SE UNE POR SU POLO SUR
    // ========================================================================
    // El fruto NO se combina con nada por sus otras caras: ni con otra tuna,
    // ni con la penca de al lado. Solo se suelda por UNA cara, la de su polo
    // sur, y siempre contra el soporte del que nace.
    //
    // Como la orientacion de arriba ya giro la tuna para que su eje largo
    // apunte hacia afuera del soporte, el extremo que toca la planta es
    // justamente ese polo: basta con estirarlo hasta el borde del voxel para
    // que las dos piezas se toquen sin junta.
    //
    // Asi un racimo nunca se cierra sobre si mismo: las tunas contiguas se
    // ven como frutos sueltos y no como un bloque macizo.
    auto sostenido = [&](int dx, int dy, int dz) {
        const BlockType b = get(dx, dy, dz);
        return esCladodio(b) || esNopalDeCastilla(b);
    };

    // PEGADA A LA PENCA, PERO SIN SALIRSE DE SU VOXEL.
    //
    // El fruto se ESTIRA hasta el borde de su propio bloque por el lado que
    // toca la planta. Asi la union queda pegada -- las dos caras se tocan, sin
    // aire entre medias -- y a la vez la caja no invade la celda vecina.
    //
    // BUG QUE ESTO CORRIGE: antes el dibujo sobresalia 2 px FUERA del voxel
    // para tapar el hueco, pero la caja de seleccion se quedaba dentro. El
    // resultado eran 2 px de tuna visibles que el rayo no encontraba: se veia
    // el fruto pero no se podia romper por esa zona. Y como el motor recorre
    // el mundo celda a celda, lo que sobresale al vecino tampoco se detecta
    // desde el.
    //
    // Ahora dibujo y seleccion usan EXACTAMENTE la misma caja, asi que lo que
    // se ve es justo lo que se toca.
    (void)empotrar;   // ya no hace falta distinguir dibujar de seleccionar

    if      (sostenido(0, -1, 0)) minY = EPS;            // nace del suelo
    else if (sostenido(-1, 0, 0) && sostiene(-1, 0, 0) && !sostiene(0, 1, 0)) minX = EPS;
    else if (sostenido(0,  1, 0)) maxY = 1.0f - EPS;     // cuelga del techo
    else if (sostenido(-1, 0, 0)) minX = EPS;            // sale al oeste
    else if (sostenido( 1, 0, 0)) maxX = 1.0f - EPS;     // sale al este
    else if (sostenido(0, 0, -1)) minZ = EPS;            // sale al sur
    else if (sostenido(0, 0,  1)) maxZ = 1.0f - EPS;     // sale al norte
}

// Caja de colision en coordenadas LOCALES (0..1), o false si el bloque no
// necesita una caja especial. Se calcula con la MISMA funcion que usa el
// mesher, asi que la forma que se ve y la que se toca no pueden
// desincronizarse.
// ============================================================================
// DOS BLOQUES EN LA MISMA CELDA: LA CAJA DE CADA UNO
// ============================================================================
// Las dos piezas que comparten un voxel no se pisan: cada una vive en su
// parte de la celda, y sus cajas son DISJUNTAS. De ahi sale la propiedad
// pedida -- que se puedan seleccionar por separado aunque esten juntas --
// sin cambiar como el chunk guarda los bloques.
//
//   segunda = false -> el IXTLE: el centro de la celda, donde nace la roseta
//   segunda = true  -> la ACOMPANANTE: una esquina, fuera del paso del ixtle
//
// El raycast prueba las dos y se queda con la que el rayo entra ANTES, que
// es la que el jugador esta mirando.
inline void cajaDePieza(BlockType compuesto, bool segunda,
                        float& x0, float& y0, float& z0,
                        float& x1, float& y1, float& z1);

// ⭐ LA MISMA CAJA, PEDIDA POR INDICE
//
// Es la puerta por la que el motor recorre N piezas sin saber cuantas hay.
// Sirve para las celdas compartidas de siempre (dos piezas) y para los
// BLOQUES COMPUESTOS, que declaran sus componentes segun su estado.
inline void cajaDePiezaN(BlockType compuesto, int i,
                         float& x0, float& y0, float& z0,
                         float& x1, float& y1, float& z1) {
    // ---- BLOQUES COMPUESTOS: una caja por COMPONENTE ----
    //
    // Las medidas tienen que cuadrar con las que dibuja el mesher, o el
    // jugador apuntaria a un sitio y seleccionaria otro. Son envolventes: la
    // del cuerpo cubre la roseta, la de las puntas la corona de espinas y la
    // del fluido el interior del cajete.
    if (Compuesto::esCompuesto(compuesto)) {
        if (Compuesto::familiaDe(compuesto) == Compuesto::FAM_MAGUEY) {
            namespace M = Compuesto::Maguey;
            const float esc = M::escalaDeEtapa(M::etapaDe(compuesto));
            const Compuesto::Componente c =
                Compuesto::componenteN(compuesto, i);

            // ⭐ LAS MEDIDAS SALEN DE BloqueCompuesto.h.
            //
            // Antes estaban copiadas aqui a mano, y las mismas formulas se
            // repetian en el mesher: tres copias que habia que cambiar a la
            // vez. Ahora hay una sola definicion, asi que lo que se dibuja y
            // lo que se selecciona no pueden separarse.
            namespace MG = Compuesto::Maguey;
            const float altHoja = MG::altoHoja(esc);

            if (c == Compuesto::COMP_FLUIDO) {
                // El jugo, dentro del cuenco. Es la caja mas cercana al ojo
                // cuando te asomas por arriba, asi que mirar dentro
                // selecciona el liquido -- que es lo que se quiere recoger.
                const float cy0 = MG::alturaCajete(esc);
                const float cR  = MG::radioCajete(esc);
                const float cP  = 0.05f;
                const float cH  = MG::hondoCajete(esc);
                x0 = 0.5f - cR + cP;  x1 = 0.5f + cR - cP;
                y0 = cy0 + cP;        y1 = cy0 + cH;
                z0 = 0.5f - cR + cP;  z1 = 0.5f + cR - cP;
                return;
            }

            if (c == Compuesto::COMP_ADORNO) {
                // La corona de espinas: el anillo por donde asoman, que nace
                // en la PUNTA DE LAS HOJAS y no a media altura.
                const float rad = 0.17f + 0.15f * esc + 0.05f;
                float m = rad;  if (m > 0.5f) m = 0.5f;
                x0 = 0.5f - m;  x1 = 0.5f + m;
                y0 = MG::alturaEspina(esc);
                y1 = 1.0f;
                z0 = 0.5f - m;  z1 = 0.5f + m;
                return;
            }

            // El CUERPO: la roseta entera, desde el SUELO. Arrancar en y=0 es
            // lo que hace que la planta este conectada al terreno y no
            // flotando: el jugador la selecciona apuntando a su base, como a
            // cualquier mata.
            //
            // El ancho se queda dentro del voxel para poder pasar al lado.
            const float mm = MG::medioAnchoCuerpo(esc);
            x0 = 0.5f - mm;  x1 = 0.5f + mm;
            y0 = 0.0f;
            y1 = altHoja;
            z0 = 0.5f - mm;  z1 = 0.5f + mm;
            return;
        }
    }

    // Los magueyes de roseta rigida y el abisaii: se apunte a la pieza que
    // se apunte, la caja es el trozo del modelo que cae en esa celda.
    if (Compuesto::esCompuesto(compuesto) &&
        (Compuesto::AgaveRigido::esRigido(Compuesto::familiaDe(compuesto)) ||
         Compuesto::familiaDe(compuesto) == Compuesto::FAM_AGAVE_ABISAII)) {
        const Compuesto::CajaDeModelo c = Compuesto::cajaDeCeldaDeMaguey(compuesto);
        x0 = 0.5f - c.radio;  x1 = 0.5f + c.radio;
        y0 = 0.0f;            y1 = c.alto;
        z0 = 0.5f - c.radio;  z1 = 0.5f + c.radio;
        return;
    }
    cajaDePieza(compuesto, i >= 1, x0, y0, z0, x1, y1, z1);
}

inline void cajaDePieza(BlockType compuesto, bool segunda,
                        float& x0, float& y0, float& z0,
                        float& x1, float& y1, float& z1) {
    constexpr float PX = 1.0f / 16.0f;

    // ⭐ EL MAGUEY CAPADO: EL CUENCO Y EL JUGO DE DENTRO
    //
    // Las dos piezas ocupan el MISMO voxel pero cajas distintas, y por eso se
    // pueden seleccionar por separado: el rayo entra antes en una o en otra
    // segun a donde apunte el jugador.
    //
    //   PRIMERA (el cajete): el borde de maguey. Es todo el voxel MENOS el
    //   agujero de dentro, asi que apuntar al canto selecciona la planta.
    //
    //   SEGUNDA (el aguamiel): solo el agujero, y sin llegar al borde. Es lo
    //   que se ve al asomarse por arriba, que es justo cuando se quiere
    //   recoger con el tazon.
    //
    // Como el rayo elige la caja en la que entra ANTES, mirar el cuenco desde
    // arriba da SIEMPRE el liquido (esta mas cerca del ojo que el fondo), que
    // es el comportamiento pedido.
    if (compuesto == BLOCK_AGUAMIEL) {
        if (!segunda) {
            // El cuenco entero: la caja exterior.
            x0 = 0.0f; y0 = 0.0f; z0 = 0.0f;
            x1 = 1.0f; y1 = 1.0f; z1 = 1.0f;
        } else {
            // El jugo: dentro del agujero, hundido respecto al borde.
            x0 = CAJETE_PARED;  x1 = 1.0f - CAJETE_PARED;
            y0 = CAJETE_SUELO;  y1 = AGUAMIEL_ALTO;
            z0 = CAJETE_PARED;  z1 = 1.0f - CAJETE_PARED;
        }
        return;
    }

    if (!segunda) {
        // El ixtle: columna central. La roseta se dibuja mucho mas ancha,
        // pero lo que se SELECCIONA es su corazon, que es donde de verdad
        // esta la planta.
        x0 = 4.0f * PX;  x1 = 12.0f * PX;
        y0 = 0.0f;       y1 = 1.0f;
        z0 = 4.0f * PX;  z1 = 12.0f * PX;
    } else {
        // La acompanante: pegada a una esquina, sin invadir el centro.
        x0 = 0.0f;       x1 = 4.0f * PX;
        y0 = 0.0f;       y1 = 12.0f * PX;
        z0 = 0.0f;       z1 = 4.0f * PX;
    }
}

template <typename TGet>
bool nopalHitboxCon(BlockType type, TGet get, int wx, int wy, int wz,
                    float& minX, float& minY, float& minZ,
                    float& maxX, float& maxY, float& maxZ) {
    type = plantaSeca(type);
    // --- LA TUNA: bloque propio, conectado a la penca ---
    // Sigue siendo un bulto de 6x4x4 con su propia caja: se selecciona y se
    // arranca por separado. Pero NO queda suelta en medio del voxel: se
    // ESTIRA hacia el cladodio con el que linda, de modo que las dos piezas
    // se tocan y no se ve un hueco de aire entre el fruto y la penca.
    //
    // Se calcula igual aqui y en el mesher (esta funcion la usan los dos), de
    // forma que lo que se ve y lo que se toca coinciden siempre.
    if (esTuna(type)) {
        tunaCajaCon(get, minX, minY, minZ, maxX, maxY, maxZ,
                    /*empotrar=*/false, tunaCrecimiento(wx, wy, wz));
        return true;
    }

    // --- IXTLE: la roseta ---
    // Una mata de lechuguilla es baja y no llena el voxel. La caja cubre el
    // circulo que abarcan las hojas y llega hasta donde llegan las puntas,
    // de modo que el jugador la selecciona donde la ve.
    // --- NIVELES: LA CAJA MIDE LO QUE SE VE ---
    //
    // Un bloque de nivel 5 ocupa 8 px de alto, y su caja mide exactamente
    // eso. De ahi sale lo que se pidio: si encima se pone otro bloque, se
    // apoya en la cara de arriba REAL y no flota, porque lo que se ve y lo
    // que se toca son lo mismo.
    // ⭐⭐ Y LAS CELDAS MIXTAS A MEDIO LLENAR ENTRAN POR AQUI TAMBIEN.
    //
    // BUG QUE ESTO CORRIGE: "las hitboxes de los niveles se convierten en la
    // hitbox de bloque completo".
    //
    // La condicion era solo `esNivelParcial(type)`, y una celda MIXTA no es
    // un nivel parcial: es su propia categoria. Asi que al combinar dos
    // materiales --3 de tierra + 2 de arena = 5 octavos-- la celda se escapaba
    // de esta rama y caia al caso por defecto, que da la caja del CUBO
    // ENTERO.
    //
    // El resultado era el reportado: lo que se VE son 5 octavos, pero lo que
    // se TOCA es un bloque completo. El jugador se sube a una altura que no
    // existe, el raycast marca aire y lo que se pone encima flota.
    //
    // Con `alturaDe` ya devolviendo la altura real de una mixta (las dos
    // capas sumadas), basta con dejarlas entrar: la caja sale correcta sola.
    //
    // ⚠️ Una mixta LLENA sigue midiendo 1.0, asi que pasa por aqui y obtiene
    // exactamente la caja de siempre. No se rompe nada de lo que ya andaba.
    // (Una PILA de varias capas mide lo mismo que sus capas sumadas: alturaDe
    // ya lo cuenta, asi que entra igual que la mixta.)
    if (esNivelParcial(type) || esCeldaDeCapas(type)) {
        // ⭐ LA CAJA SE CALCULA CON LOS TRES EJES DEL NIVEL
        //
        // Antes solo el ALTO seguia al nivel; el ancho y el grosor se
        // quedaban en el voxel entero. Resultado: un nivel 1 -- una lamina
        // de 3 px -- se seleccionaba con una caja tan ancha como un bloque
        // completo, y apuntando al aire de al lado ya se marcaba.
        //
        // Ahora los tres ejes se derivan del mismo nivel:
        //
        //   ALTO   = la altura del nivel (3, 4, 5, 6, 8, 10, 13 o 16 px)
        //   ANCHO  = el voxel entero: una capa de terreno cubre su celda de
        //            lado a lado, igual que el bloque del que viene
        //   GROSOR = idem
        //
        // El ancho y el grosor NO se estrechan a proposito: una capa de
        // tierra es una capa, no una columna. Lo que la hace distinta de un
        // cubo es la altura, y eso es exactamente lo que refleja la caja.
        //
        // El centrado si cambia con el nivel: la capa se apoya en el suelo
        // de su celda, asi que la caja arranca en 0 y sube lo que mida.
        const float altoNivel = alturaDe(type);

        minX = 0.0f;  maxX = 1.0f;
        minZ = 0.0f;  maxZ = 1.0f;

        // ⭐ EL TECHO DE HOJAS CUELGA DEL TECHO DE SU CELDA
        //
        // Su geometria se dibuja pegada ARRIBA (ver el mesher, "EL TECHO DE
        // HOJAS CUELGA, NO SE APOYA"), asi que su caja tiene que ir al mismo
        // sitio. Si se dejara abajo, el jugador chocaria contra aire a ras de
        // suelo y atravesaria la lamina que si se ve.
        //
        // Esta funcion la usan la COLISION y el RESALTADO al apuntar, de modo
        // que con esto las tres cosas --lo que se ve, lo que frena y lo que se
        // puede picar-- vuelven a coincidir.
        // ⚠️ SOLO CUELGA SI OCUPA LA CELDA EN EXCLUSIVA.
        //
        // BUG QUE ESTO CORRIGE: colocar niveles sobre un techo de hojas daba
        // un salto visual. El techo SUELTO cuelga (va de 16-h a 16), pero en
        // cuanto comparte celda con otro material el mesher lo dibuja
        // APOYADO, como cualquier relleno. Si la caja siguiera colgandolo,
        // la mixta se veria abajo y frenaria arriba.
        //
        // La condicion tiene que ser la MISMA que usa el mesher (ver "EL
        // TECHO DE HOJAS CUELGA, NO SE APOYA", que esta dentro de la rama
        // `!deCapas`): cuelga solo cuando esta solo.
        if (!esCeldaDeCapas(type) && esTechoColgante(type)) {
            minY = 1.0f - altoNivel;  maxY = 1.0f;
        } else {
            minY = 0.0f;              maxY = altoNivel;
        }
        return true;
    }

    // --- PEDAZOS DE PIEDRA ---
    // Los guijarros ocupan el suelo de la celda. La caja es baja pero
    // SOLIDA: el jugador no los atraviesa, se sube encima como en un
    // escalon bajo.
    if (esGuijarro(type)) {
        constexpr float PX = 1.0f / 16.0f;
        // La caja BAJA con el guijarro: si debajo hay una capa parcial, el
        // monton se posa en su cara de arriba, y la colision tiene que
        // seguirlo o el jugador chocaria contra aire.
        float apoyo = 0.0f;
        const BlockType abajo = get(0, -1, 0);
        if (esNivelParcial(abajo)) apoyo = alturaDe(abajo) - 1.0f;

        minX = 0.0f;  maxX = 1.0f;
        minY = apoyo;  maxY = apoyo + 6.0f * PX;   // lo que levanta el monton
        minZ = 0.0f;  maxZ = 1.0f;
        return true;
    }

    // ------------------------------------------------------------------
    // CELDA COMPARTIDA: LA CAJA DEPENDE DE QUE PIEZA SE MIRA
    // ------------------------------------------------------------------
    // Aqui conviven dos bloques. Cada uno tiene SU caja, y son disjuntas:
    // el ixtle se queda en el centro y la acompanante ocupa una esquina.
    // Por eso se pueden seleccionar por separado aunque compartan celda.
    //
    // Esta funcion devuelve la caja de la celda ENTERA (la union de las
    // dos), que es lo que necesitan la colision y el resaltado general.
    // Quien quiera una pieza concreta usa cajaDePieza().
    // ⭐ EL MAGUEY CAPADO: FRENA EL CUENCO, NO EL JUGO.
    //
    // El aguamiel es un LIQUIDO y se atraviesa, pero el borde de maguey que
    // lo rodea es solido: el jugador se apoya en el. Por eso la celda declara
    // las cinco cajas del cuenco (fondo + cuatro paredes) y NINGUNA para el
    // liquido -- el hueco de dentro queda libre y se cruza sin frenar.
    //
    // Va antes del caso general de las compartidas, que devuelve el voxel
    // entero: con esa caja se chocaria contra el jugo.
    if (type == BLOCK_AGUAMIEL) {
        // La union de las paredes: el cuenco visto por fuera. La colision
        // real, pieza a pieza, la resuelve formaDeBloque().
        minX = 0.0f;  maxX = 1.0f;
        minY = 0.0f;  maxY = 1.0f;
        minZ = 0.0f;  maxZ = 1.0f;
        return true;
    }

    if (esCompartido(type)) {
        minX = 0.0f;  maxX = 1.0f;
        minY = 0.0f;  maxY = 1.0f;
        minZ = 0.0f;  maxZ = 1.0f;
        return true;
    }

    // El TALLO ya no es un bloque: se pinta como una cara sobre el terreno,
    // asi que aqui solo entran la HOJA y la PUNTA.
    if (esIxtleHoja(type) || type == BLOCK_IXTLE_PUNTA) {
        constexpr float PX = 1.0f / 16.0f;

        // ⭐ LA CAJA SIGUE AL TAMANO DE LA MATA
        //
        // El maguey viene en cuatro tamanos -- brote, mediana, grande y
        // ejemplar viejo -- y sus hojas se abren mas o menos segun cual sea.
        // La caja usaba el voxel entero para los cuatro, asi que un brote
        // pequeno se seleccionaba apuntando muy lejos de el.
        //
        // Ahora el ancho y el grosor salen de la MISMA escala que usa el
        // mesher para dibujar la roseta, de modo que lo que se marca es lo
        // que se ve.
        const float escalaMata = escalaIxtle(type);
        // La roseta abierta llega a ~2.3 bloques en la mediana; la caja se
        // queda dentro del voxel (un jugador tiene que poder pasar al lado),
        // pero se estrecha en las matas pequenas.
        const float medioAncho =
            (escalaMata >= 1.0f) ? 0.5f : (0.5f * escalaMata + 0.12f);

        minX = 0.5f - medioAncho;   maxX = 0.5f + medioAncho;
        minZ = 0.5f - medioAncho;   maxZ = 0.5f + medioAncho;

        // ALTO. La hoja mide 50 px y se dibuja de una pieza, pero su CAJA
        // se queda en un bloque: si midiera los 50 px reales, el jugador
        // chocaria contra ella tres bloques por encima del suelo y no
        // podria pasar por al lado de una mata.
        //
        // Es la misma solucion que ya usan las pencas del nopal: lo que se
        // selecciona es el bloque, no la silueta entera de la planta.
        //
        // Pero el ALTO si sigue al tamano: un brote no llega tan arriba como
        // un ejemplar viejo, y la caja tiene que notarlo o se estaria
        // marcando aire por encima de la planta.
        //
        // Se limita a un bloque: la roseta se dibuja mas alta, pero si la
        // caja midiera lo mismo el jugador chocaria con ella muy por encima
        // del suelo.
        const float altoMata = (escalaMata >= 1.0f)
                             ? 1.0f
                             : (0.55f + 0.45f * escalaMata);

        // La PUNTA es el remate: ocupa la parte alta y es mas corta.
        const float alto = (type == BLOCK_IXTLE_PUNTA)
                         ? (13.0f * PX) : altoMata;

        minY = 0.0f;
        maxY = alto;
        return true;
    }

    // --- MAGUEY COMPUESTO: LA CAJA DE LA ROSETA ---
    //
    // Lo que frena al jugador es el CUERPO de la mata, no la corona de puntas
    // ni el jugo: se puede pasar rozando las espinas, como en una planta de
    // verdad.
    //
    // ⚠️ LA CAJA NO PUEDE SEGUIR A LA SILUETA. AQUI ESTABA EL BUG.
    //
    // La version anterior derivaba la caja de las medidas del DIBUJO: radio
    // del anillo exterior, alto del central. Suena razonable, pero desde que
    // la planta se sale del voxel a proposito (un ejemplar viejo mide 3
    // bloques de alto) esas cuentas superan siempre el bloque, se topaban a
    // 0.5 x 1.0 y la caja acababa siendo EL VOXEL ENTERO.
    //
    // Resultado: el jugador chocaba contra un cubo macizo donde veia una
    // roseta abierta -- y con la textura de la hoja encima, se leia como si
    // el maguey fuese un bloque solido de hojas.
    //
    // Una hitbox NO PUEDE salirse de su celda: el motor la consulta voxel a
    // voxel, asi que lo que se declare fuera no existe para la fisica. Lo
    // unico que se puede hacer es describir la parte de la planta QUE ESTA
    // DENTRO de este bloque.
    //
    // Y esa parte es el COGOLLO: el tronco central del que salen las hojas.
    // Las hojas se abren hacia fuera y hacia arriba, cruzando a los vecinos,
    // pero son laminas de 2 px -- no frenan a nadie, igual que no frena la
    // hierba alta. Lo que de verdad estorba al andar es el corazon de la
    // mata, y eso es lo que se declara aqui.
    if (Compuesto::esCompuesto(type)) {
        if (Compuesto::familiaDe(type) == Compuesto::FAM_MAGUEY) {
            const float esc = Compuesto::Maguey::escalaDeEtapa(
                Compuesto::Maguey::etapaDe(type));

            // El cogollo: estrecho y proporcional a la mata, pero SIEMPRE
            // dentro del voxel. Una mata pequeña casi no estorba; una grande
            // ocupa la mitad del bloque, que es lo que se siente al pasar
            // junto a un agave hecho.
            // ⚠️ LA CAJA SALE DE LAS MISMAS MEDIDAS QUE EL DIBUJO.
            //
            // Antes se calculaba con `escalaDeEtapa`, que ya NO es de donde
            // el mesher saca su geometria: el modelo se rehizo sobre
            // alturaReal()/radioDeCeldas() y la caja se quedo con la formula
            // vieja. Resultado: se apuntaba a un sitio y se seleccionaba
            // otro, y el jugador chocaba donde no veia nada.
            //
            // Ahora las dos leen de BloqueCompuesto.h, asi que no pueden
            // desincronizarse: cambiar la planta cambia su caja.
            namespace MG = Compuesto::Maguey;
            const int   celdas = MG::celdasDeEtapa(MG::etapaDe(type));
            const float radioPlanta = MG::radioDeCeldas(celdas);
            const float altoPlanta  = MG::alturaReal(celdas);

            // LA PIÑA es lo que frena. En el mesher su radio es
            // RADIO * 0.52 y su altura altoHoja(esc) * 0.30 (buscar
            // "LA PIÑA" en buildChunkMesh).
            //
            // Las HOJAS no frenan a proposito: asoman de la celda y el motor
            // consulta la colision celda a celda, asi que lo que se declare
            // fuera no existe. Y tampoco debe frenar -- en el campo se pasa
            // rozando las pencas de un agave, lo que no se atraviesa es su
            // corazon. Se cruzan como la hierba alta.
            float r = radioPlanta * 0.52f;
            // Sin salirse de la celda: la colision no puede.
            if (r > 0.46f) r = 0.46f;

            // Alto de la piña, con la misma cuenta que el dibujo. Se le suma
            // el arranque de las hojas para que el jugador se apoye en el
            // cogollo entero y no solo en el bulbo.
            float alto = MG::altoHoja(esc) * 0.30f + altoPlanta * 0.16f;
            if (alto > 0.96f) alto = 0.96f;

            // ⭐ LAS CELDAS DE ARRIBA DE UNA PLANTA ALTA.
            //
            // Una mata grande ocupa varias celdas. Las de arriba son hojas
            // abiertas, no el cogollo: estorban menos y ademas el jugador
            // tiene que poder meterse entre ellas. Se estrechan con la
            // altura, y la de mas arriba casi no frena.
            const uint16_t seg = Compuesto::Maguey::segmentoDe(type);
            if (seg > 0) {
                r *= (0.72f - 0.14f * (float)(seg - 1));
                if (r < 0.06f) r = 0.06f;
                alto = 1.0f;   // la hoja cruza la celda entera
            }

            // ⭐ LA CAJA BAJA CON EL DIBUJO.
            //
            // El modelo se posa sobre el nivel parcial que tenga debajo (ver
            // POSADA en el mesher). Si la caja no bajara igual, el jugador
            // chocaria contra aire por arriba y atravesaria la planta por
            // abajo: se veria una mata pero se sentiria otra.
            //
            // Solo la celda BASE: las de arriba van pegadas a ella.
            float posada = 0.0f;
            if (seg == 0) {
                const BlockType abajo = get(wx, wy - 1, wz);
                if (abajo != BLOCK_AIR) {
                    const float h = alturaDe(abajo);
                    if (h > 0.0f && h < 1.0f) posada = 1.0f - h;
                }
            }

            minX = 0.5f - r;   maxX = 0.5f + r;
            // La caja puede empezar bajo el suelo de su celda: es donde de
            // verdad se apoya la planta.
            minY = -posada;    maxY = alto - posada;
            minZ = 0.5f - r;   maxZ = 0.5f + r;
            return true;
        }

        // ⭐ LOS MAGUEYES DE ROSETA RIGIDA Y EL ABISAII: EL TROZO DEL MODELO
        // QUE CAE EN ESTA CELDA. No tenian caja propia y caian al cubo
        // entero: se chocaba con aire alrededor de una mata chica y se
        // seleccionaba apuntando lejos de ella.
        if (Compuesto::AgaveRigido::esRigido(Compuesto::familiaDe(type)) ||
            Compuesto::familiaDe(type) == Compuesto::FAM_AGAVE_ABISAII) {
            const Compuesto::CajaDeModelo c = Compuesto::cajaDeCeldaDeMaguey(type);
            minX = 0.5f - c.radio;  maxX = 0.5f + c.radio;
            minY = 0.0f;            maxY = c.alto;
            minZ = 0.5f - c.radio;  maxZ = 0.5f + c.radio;
            return true;
        }

        // ⭐ UN CRISTAL DE MINERAL: su caja, pegada a la cara de roca que lo
        // sostiene y del tamano del cristal. Es lo que se apunta y se pica.
        if (Mineral::esCristal(type)) {
            const Mineral::Caja cm = Mineral::cajaDe(type);
            minX = cm.x0; maxX = cm.x1;
            minY = cm.y0; maxY = cm.y1;
            minZ = cm.z0; maxZ = cm.z1;
            return true;
        }

        // ⭐ UNA FLOR: una caja delgada con su alto de ahora. Solo para
        // apuntarle y recogerla: no frena (ver isBlockSolid).
        if (Compuesto::Flor::esFlor(type)) {
            const float alto = Compuesto::Flor::altoDe(type);
            float r = 0.10f + 0.24f * alto;
            if (r > 0.42f) r = 0.42f;
            minX = 0.5f - r;  maxX = 0.5f + r;
            minY = 0.0f;      maxY = alto > 1.0f ? 1.0f : (alto < 0.14f ? 0.14f : alto);
            minZ = 0.5f - r;  maxZ = 0.5f + r;
            return true;
        }

        // ⭐ LA BIZNAGA: una bola achatada apoyada en el suelo.
        //
        // No es un cubo: es un barril mas ancho que alto, y su caja tiene que
        // coincidir con lo que se ve. Una biznaga pequena apenas estorba al
        // caminar; una adulta llena casi el voxel.
        if (Compuesto::familiaDe(type) == Compuesto::FAM_BIZNAGA) {
            const float esc = Compuesto::Biznaga::escalaDeEtapa(
                Compuesto::Biznaga::etapaDe(type));
            const float r = esc * 0.5f;
            minX = 0.5f - r;  maxX = 0.5f + r;
            minY = 0.0f;
            // Achatada: mide en alto ~0.75 de lo que mide de ancho, que es la
            // proporcion de un Ferocactus real.
            maxY = esc * 0.75f;
            minZ = 0.5f - r;  maxZ = 0.5f + r;
            return true;
        }
    }

    // --- LA PUNTA DEL MAGUEY: EL CONO ---
    //
    // Sin esto caia al cubo completo por defecto, y la COLISION (un cubo) no
    // coincidia con lo que se DIBUJA y se SELECCIONA (un cono escalonado): el
    // jugador chocaba con aire en las esquinas de arriba.
    //
    // Se declara la caja del escalon MAS ANCHO, que es la base. Es la
    // envolvente del cono, asi que el contacto cae donde de verdad hay
    // planta; el detalle escalonado lo resuelve formaDeBloque().
    if (type == BLOCK_MAGUEY_PUNTA) {
        constexpr float A = (12.0f / 16.0f) * 0.5f;   // medio ancho de la base
        minX = 0.5f - A;  maxX = 0.5f + A;
        minY = 0.0f;      maxY = 1.0f;
        minZ = 0.5f - A;  maxZ = 0.5f + A;
        return true;
    }

    // --- TIRAS Y BABA: la losa tumbada ---
    // Las mismas medidas que dibuja el mesher, para que el jugador toque y
    // seleccione justo donde ve la pieza.
    //
    // ⭐ Y LA PENCA SUELTA CUANDO ESTA EN EL SUELO: misma losa, misma caja.
    //
    // Tiene que ir junto a las tiras y no en su propia rama, porque lo que se
    // DIBUJA para las dos es la misma geometria (ver el mesher). Si la caja de
    // colision se calculara aparte, el jugador chocaria con aire por encima de
    // una pieza plana y el resaltado marcaria un cubo donde se ve una losa.
    {
        // Solo la penca SUELTA (la que puso el jugador) es una losa plana. La
        // que nace de un nopal conserva su forma de pieza de la planta.
        const bool pencaTirada = pencaPuestaPorJugador(type, get);

        if (type == BLOCK_NOPAL_TIRAS || type == BLOCK_NOPAL_SIN_BABA ||
            type == BLOCK_NOPAL_BABA || pencaTirada) {
            constexpr float EPS = 0.0005f;
            const float ALTO = pencaTirada ? (5.0f / 16.0f) : (3.0f / 16.0f);
            constexpr float M = 1.0f / 16.0f;

            // Baja con el nivel parcial de debajo, igual que el dibujo.
            float baja = 0.0f;
            const BlockType abajoLosa = get(0, -1, 0);
            if (esNivelParcial(abajoLosa)) baja = 1.0f - alturaDe(abajoLosa);

            minX = M;          maxX = 1.0f - M;
            minY = EPS - baja; maxY = EPS + ALTO - baja;
            minZ = M;          maxZ = 1.0f - M;
            return true;
        }
    }

    if (!esCladodio(type) && !esNopalDeCastilla(type) &&
        type != BLOCK_NOPAL_MOJADO) return false;

    const NopalForma f = calcularFormaNopalCon(get, wx, wy, wz, type);

    // ⭐ LA PENCA SUELTA USA SU CAJA TAL CUAL.
    //
    // El estirado a 0.0/1.0 es para los cladodios de una mata, que se sueldan
    // entre si. Una penca tirada en el suelo esta CAIDA y conserva su silueta
    // (ver `pencaCaida`), asi que si la caja de colision se estirara al voxel
    // entero, el jugador chocaria con aire por encima de una pieza plana --
    // y el resaltado marcaria un cubo donde se ve una losa.
    //
    // Es la misma regla que ya siguen las TIRAS de nopal: su caja es su forma,
    // sin ajustes por vecindad.
    if (esNopalDeCastilla(type)) {
        minX = f.minX;  maxX = f.maxX;
        minY = f.minY;  maxY = f.maxY;
        minZ = f.minZ;  maxZ = f.maxZ;
        return true;
    }

    minX = f.uneXm ? 0.0f : f.minX;   maxX = f.uneXp ? 1.0f : f.maxX;
    minY = f.uneAbajo ? 0.0f : f.minY; maxY = f.uneArriba ? 1.0f : f.maxY;
    minZ = f.uneZm ? 0.0f : f.minZ;   maxZ = f.uneZp ? 1.0f : f.maxZ;

    // La TUNA ya no forma parte de esta caja: es un bloque aparte, con la
    // suya. Asi el jugador la selecciona y la arranca sin tocar la penca, y
    // la penca conserva su forma limpia.
    return true;
}

// ============================================================================
// FORMA DE UN BLOQUE: LISTA DE CAJAS
// ============================================================================
// PROBLEMA QUE RESUELVE
// ---------------------
// nopalHitboxCon() -- el proveedor de formas que ya usaban el raycast, la
// colision y el resaltado -- devuelve UNA sola caja por bloque. Para un cubo
// o una losa basta, pero una escalera, una valla o un nopal con brotes son
// VARIAS piezas, y con un solo AABB el contorno acaba siendo el cubo entero
// que envuelve a todas.
//
// Aqui se extiende a una LISTA de cajas. No se duplica geometria: la lista
// se arma llamando al mismo proveedor de siempre, asi que cualquier bloque
// que ya tuviera forma la conserva, y uno nuevo la hereda sin tocar nada.
//
// COMO SE ANADE UNA FORMA NUEVA
// -----------------------------
// No hace falta un `if` por bloque en el selector. Basta con que el bloque
// tenga su caja en nopalHitboxCon(), que es donde ya se declaran todas. El
// selector, la colision y el raycast la recogen solos.
//
// Para un bloque de VARIAS piezas se anade un caso en formaDeBloque(), que
// es el unico sitio que sabe de piezas multiples.
// Declaraciones adelantadas: formaDeBloque() las usa y se definen mas abajo.
bool ramaEncadena(BlockType b);
bool raizEncadena(BlockType b);

struct CajaForma {
    float x0, y0, z0, x1, y1, z1;
};

// Cuantas piezas puede tener un bloque como mucho. Ocho cubre escaleras
// (2), vallas (5: poste + 4 brazos) y el nopal con sus brotes.
constexpr int MAX_PIEZAS_FORMA = 24;      // con lo que se le haya juntado a la casilla

struct FormaBloque {
    CajaForma piezas[MAX_PIEZAS_FORMA];
    int n;

    FormaBloque() : n(0) {}
    void anadir(float x0,float y0,float z0,float x1,float y1,float z1) {
        if (n >= MAX_PIEZAS_FORMA) return;
        piezas[n++] = { x0,y0,z0,x1,y1,z1 };
    }
};

// Las cajas de lo que se haya JUNTADO a la casilla (wx, wy, wz), ademas de las
// del bloque: para apuntarles y marcarlas igual que a el.
inline void anadirJuntos(FormaBloque& f, int wx, int wy, int wz) {
    for (const CeldasJuntas::Junto& j : g_celdasJuntas.de(wx, wy, wz)) {
        CeldasJuntas::Caja c[4];
        const int n = cajasDeCosa(j.tipo, j.y0, c);
        for (int i = 0; i < n; ++i) f.anadir(c[i].x0, c[i].y0, c[i].z0, c[i].x1, c[i].y1, c[i].z1);
    }
}
// Devuelve TODAS las piezas de un bloque, en coordenadas locales (0..1).
//
// Es la unica funcion que el selector necesita conocer: le da igual si el
// bloque es un cubo, una losa o una planta. Y como se apoya en
// nopalHitboxCon(), hereda automaticamente la forma de todo lo que ya
// estaba declarado ahi.
template <typename TGet>
FormaBloque formaDeBloque(BlockType type, TGet get, int wx, int wy, int wz) {
    type = plantaSeca(type);
    FormaBloque f;

    // --- LAS PIEZAS DE LA MESA DE REFINERIA: sus cajas, tal cual ---
    // Las mismas que dibuja el mesher (Formas::cajasDePieza): por una escalera
    // se sube peldano a peldano, bajo un techo se pasa y a una columna se la
    // rodea.
    if (Formas::esPieza(type)) {
        float c[MAX_PIEZAS_FORMA][6];
        const int n = Formas::cajasDeChoque(type, get, c, MAX_PIEZAS_FORMA);      // con esquinas y diagonal
        for (int i = 0; i < n; ++i) f.anadir(c[i][0], c[i][1], c[i][2], c[i][3], c[i][4], c[i][5]);
        return f;
    }

    // --- EL MAGUEY CAPADO CON JUGO: SOLIDO SOLO EL CUENCO ---
    //
    // Va antes del caso general de las compartidas porque su forma NO es la
    // union de sus dos piezas: el liquido se atraviesa, asi que no aporta
    // colision. Se declaran las cinco cajas del cuenco (fondo + 4 paredes) y
    // el hueco de dentro queda libre.
    //
    // La SELECCION del jugo no se pierde por esto: la resuelve el raycast con
    // cajaDePiezaN(), que si prueba las dos piezas.
    if (type == BLOCK_AGUAMIEL) {
        f.anadir(0.0f, 0.0f, 0.0f, 1.0f, CAJETE_SUELO, 1.0f);        // fondo
        f.anadir(0.0f, CAJETE_SUELO, 0.0f, CAJETE_PARED, 1.0f, 1.0f); // -X
        f.anadir(1.0f - CAJETE_PARED, CAJETE_SUELO, 0.0f, 1.0f, 1.0f, 1.0f); // +X
        f.anadir(CAJETE_PARED, CAJETE_SUELO, 0.0f,
                 1.0f - CAJETE_PARED, 1.0f, CAJETE_PARED);            // -Z
        f.anadir(CAJETE_PARED, CAJETE_SUELO, 1.0f - CAJETE_PARED,
                 1.0f - CAJETE_PARED, 1.0f, 1.0f);                    // +Z
        return f;
    }

    // --- CELDA COMPARTIDA: varios bloques en el mismo voxel ---
    // Cada uno con su caja, que es lo que ya permitia seleccionarlos por
    // separado. El contorno tiene que mostrarlas todas.
    if (esCompartido(type)) {
        const int n = piezasDe(type);
        for (int i = 0; i < n; ++i) {
            float a0,b0,c0,a1,b1,c1;
            cajaDePiezaN(type, i, a0,b0,c0, a1,b1,c1);
            f.anadir(a0,b0,c0, a1,b1,c1);
        }
        return f;
    }

    // --- RAMAS Y RAICES: nucleo + un brazo por conexion ---
    // Su forma ya se deduce de los vecinos en el mesher; aqui se replica
    // con cajas para que el contorno siga los brazos en vez de envolverlos
    // en un cubo.
    if (isRama(type) || esRaiz(type)) {
        const float G = esRaiz(type)
                      ? (float)grosorRaiz(type) / 16.0f
                      : 4.0f / 16.0f;
        const float n0 = 0.5f - G * 0.5f;
        const float n1 = 0.5f + G * 0.5f;

        auto enlaza = [&](int dx,int dy,int dz) {
            const BlockType v = get(dx,dy,dz);
            if (esRaiz(type)) return raizEncadena(v);
            return ramaEncadena(v);
        };

        // El nucleo, siempre.
        f.anadir(n0,n0,n0, n1,n1,n1);
        // Un brazo por cada lado conectado.
        if (enlaza(-1,0,0)) f.anadir(0.0f,n0,n0, n0,n1,n1);
        if (enlaza( 1,0,0)) f.anadir(n1,n0,n0, 1.0f,n1,n1);
        if (enlaza(0,-1,0)) f.anadir(n0,0.0f,n0, n1,n0,n1);
        if (enlaza(0, 1,0)) f.anadir(n0,n1,n0, n1,1.0f,n1);
        if (enlaza(0,0,-1)) f.anadir(n0,n0,0.0f, n1,n1,n0);
        if (enlaza(0,0, 1)) f.anadir(n0,n0,n1, n1,n1,1.0f);
        return f;
    }

    // --- LA PUNTA DEL MAGUEY: EL CONO ESCALONADO ---
    //
    // La misma pila de cajas que dibuja el mesher, para que el contorno de
    // seleccion siga la forma del cono en vez de envolverlo en un cubo. Las
    // medidas tienen que coincidir con las de alli.
    if (type == BLOCK_MAGUEY_PUNTA) {
        static const float ANCHO[5] =
            { 12.0f/16.0f, 9.0f/16.0f, 6.0f/16.0f, 4.0f/16.0f, 2.0f/16.0f };
        for (int e = 0; e < 5; ++e) {
            const float a = ANCHO[e] * 0.5f;
            f.anadir(0.5f - a, (float)e / 5.0f,       0.5f - a,
                     0.5f + a, (float)(e + 1) / 5.0f, 0.5f + a);
        }
        return f;
    }

    // --- EL MAGUEY CAPADO: UN CAJETE CON AGUAMIEL DENTRO ---
    //
    // El tocon no es un cubo: es un cuenco. Las cuatro paredes y el suelo son
    // maguey, y en medio hay un agujero cuadrado donde se junta el jugo.
    //
    // Se describe con CINCO cajas (suelo + 4 paredes) en vez de una, para que
    // la seleccion y el contorno sigan el borde real del cuenco y no envuelvan
    // el hueco como si fuera macizo.
    if (type == BLOCK_MAGUEY_HUECO) {
        f.anadir(0.0f, 0.0f, 0.0f, 1.0f, CAJETE_SUELO, 1.0f);        // fondo
        f.anadir(0.0f, CAJETE_SUELO, 0.0f, CAJETE_PARED, 1.0f, 1.0f); // -X
        f.anadir(1.0f - CAJETE_PARED, CAJETE_SUELO, 0.0f, 1.0f, 1.0f, 1.0f); // +X
        f.anadir(CAJETE_PARED, CAJETE_SUELO, 0.0f,
                 1.0f - CAJETE_PARED, 1.0f, CAJETE_PARED);            // -Z
        f.anadir(CAJETE_PARED, CAJETE_SUELO, 1.0f - CAJETE_PARED,
                 1.0f - CAJETE_PARED, 1.0f, 1.0f);                    // +Z
        return f;
    }

    // --- EL AGUAMIEL: EL LIQUIDO DENTRO DEL CAJETE ---
    //
    // Ocupa SOLO el agujero, no el voxel entero. Asi el jugador ve —y
    // selecciona— el charco de jugo que hay dentro del cuenco, que es
    // exactamente lo que va a recoger con el tazon.
    //
    // Su caja es la del hueco interior, un poco mas baja que el borde: el
    // liquido no llega a rebosar.
    if (type == BLOCK_AGUAMIEL) {
        f.anadir(CAJETE_PARED, CAJETE_SUELO, CAJETE_PARED,
                 1.0f - CAJETE_PARED, AGUAMIEL_ALTO, 1.0f - CAJETE_PARED);
        return f;
    }

    // --- EL RESTO: una caja, la que ya declaraba el proveedor ---
    float x0,y0,z0,x1,y1,z1;
    if (nopalHitboxCon(type, get, wx, wy, wz, x0,y0,z0, x1,y1,z1)) {
        f.anadir(x0,y0,z0, x1,y1,z1);
        return f;
    }

    // --- Bloque cubico normal ---
    f.anadir(0.0f,0.0f,0.0f, 1.0f,1.0f,1.0f);
    return f;
}

// ⭐ LA FORMA QUE SE MARCA: UN MAGUEY, UNA SOLA CAJA.
//
// PEDIDO: "que los magueyes tengan una sola caja de casilla". Una mata alta
// ocupa varias celdas, y cada una traia la suya: al apuntar se marcaba un
// trozo de la planta, y otro distinto al subir la vista. Ahora el selector y
// las grietas reciben UNA caja que va del suelo a la ultima celda de la mata,
// se apunte a la que se apunte.
//
// Solo cambia lo que se MARCA. La colision y el raycast siguen celda a celda
// con formaDeBloque(): el motor los consulta por voxel y una caja no puede
// salirse del suyo.
template <typename TGet>
FormaBloque formaDeSeleccion(BlockType type, TGet get, int wx, int wy, int wz) {
    FormaBloque f = formaDeBloque(type, get, wx, wy, wz);
    anadirJuntos(f, wx, wy, wz);
    const BlockType aqui = plantaSeca(type);
    const int seg = Compuesto::segmentoDeMaguey(aqui);
    if (seg < 0 || f.n <= 0) return f;
    const Compuesto::Familia fam = Compuesto::familiaDe(aqui);
    auto esTrozo = [&](int dy, int segmento) {
        const BlockType b = plantaSeca(get(0, dy, 0));
        return Compuesto::esCompuesto(b) && Compuesto::familiaDe(b) == fam &&
               Compuesto::segmentoDeMaguey(b) == segmento;
    };
    int abajo = 0, arriba = 0;
    while (abajo < seg && esTrozo(-(abajo + 1), seg - abajo - 1)) ++abajo;
    while (arriba < 8 && esTrozo(arriba + 1, seg + arriba + 1)) ++arriba;

    // El ancho, el de la celda mas ancha de la mata; el alto, de la base a la
    // ultima celda.
    CajaForma c = f.piezas[0];
    for (int dy = -abajo; dy <= arriba; ++dy) {
        if (dy == 0) continue;
        const FormaBloque g = formaDeBloque(get(0, dy, 0),
            [&](int dx, int ddy, int dz) { return get(dx, dy + ddy, dz); },
            wx, wy + dy, wz);
        if (g.n <= 0) continue;
        const CajaForma& o = g.piezas[0];
        if (o.x0 < c.x0) c.x0 = o.x0;
        if (o.z0 < c.z0) c.z0 = o.z0;
        if (o.x1 > c.x1) c.x1 = o.x1;
        if (o.z1 > c.z1) c.z1 = o.z1;
        if (o.y0 + (float)dy < c.y0) c.y0 = o.y0 + (float)dy;
        if (o.y1 + (float)dy > c.y1) c.y1 = o.y1 + (float)dy;
    }
    // ⭐ Y ESA CAJA ES LA DEL MODELO. PEDIDO: "que la hitbox de casilla de los
    // magueyes este exactamente donde esta el modelo 3D". A lo ancho, el radio
    // de la mata (de punta a punta de las hojas, aunque se salgan de la
    // celda); a lo alto, del suelo a lo mas alto de la planta. Sale de las
    // mismas medidas con las que se dibuja (Compuesto::cajaDelModeloDeMaguey).
    const Compuesto::CajaDeModelo m = Compuesto::cajaDelModeloDeMaguey(plantaSeca(get(0, -abajo, 0)));
    if (m.vale) {
        c.x0 = 0.5f - m.radio;  c.x1 = 0.5f + m.radio;
        c.z0 = 0.5f - m.radio;  c.z1 = 0.5f + m.radio;
        const float tope = (float)(-abajo) + m.alto;
        // Con quiote (la vara floral del tequilana) la planta sigue mas
        // arriba de la roseta: ahi manda la ultima celda.
        const bool masAlta = (float)(abajo + arriba + 1) > m.alto + 1.0f;
        c.y1 = masAlta ? (c.y1 > tope ? c.y1 : tope) : tope;
    }
    f.n = 0;
    f.anadir(c.x0, c.y0, c.z0, c.x1, c.y1, c.z1);
    return f;
}

// ============================================================================
// RAMAS: PALOS DE 4x4 PIXELES QUE CONECTAN EN 6 DIRECCIONES
// ============================================================================
// Una rama NO llena su voxel: es un palo de 4/16 de bloque de grosor que
// atraviesa la celda. Su forma sale de QUE VECINOS TIENE, igual que el
// cladodio del nopal:
//
//   - Se dibuja un nucleo central de 4x4x4.
//   - Por cada direccion conectada (las 6 caras) se saca un brazo de 4x4 que
//     llega hasta el borde del voxel.
//
// De ahi salen las formas: un brazo = punta, dos opuestos = palo recto, dos
// perpendiculares = codo, tres = bifurcacion en T o en esquina, y asi hasta
// las seis. Son 2^6 = 64 combinaciones de conexion por bloque, y como una
// rama larga encadena muchos bloques, el numero de siluetas distintas de un
// arbol crece de forma exponencial: con solo 9 bloques de rama ya se superan
// las 100.000 formas (64^3 = 262.144 con tres bloques independientes).
//
// Coste: CERO memoria extra. No se guarda ningun dato de forma en el chunk;
// la geometria se deduce de los vecinos al construir el mesh, que es
// informacion que ya esta ahi.
inline bool isRama(BlockType type) {
    return type == BLOCK_RAMA_PINO ||
           type == BLOCK_RAMA_ENCINO ||
           type == BLOCK_RAMA_OYAMEL ||
           type == BLOCK_RAMA_OCOTE;
}

// Una rama enlaza con otras ramas, con el tronco y CON LAS HOJAS: asi la
// copa cuelga de la rama en todos los lados matematicamente posibles.
inline bool ramaEncadena(BlockType b) {
    return isRama(b) ||
           b == BLOCK_WOOD || b == BLOCK_WOOD_ENCINO || b == BLOCK_WOOD_OYAMEL ||
           b == BLOCK_WOOD_OCOTE || b == BLOCK_WOOD_OCOTE_DENTRO ||
           b == BLOCK_LEAVES || b == BLOCK_LEAVES_ENCINO ||
           b == BLOCK_LEAVES_OYAMEL || b == BLOCK_LEAVES_OCOTE;
}

// Una RAIZ enlaza con otras raices, con el tronco del que nace y CON EL SUELO
// que la rodea. Lo del suelo es lo que la hace parecer enterrada: sus brazos
// llegan hasta la tierra en vez de quedarse cortados en el aire, que es como
// se ve una raiz de verdad al descubrirla.
//
// Con las HOJAS no encadena: una raiz esta bajo tierra, no toca la copa.
inline bool raizEncadena(BlockType b) {
    if (esRaiz(b)) return true;
    if (b == BLOCK_WOOD || b == BLOCK_WOOD_ENCINO || b == BLOCK_WOOD_OYAMEL ||
        b == BLOCK_WOOD_OCOTE || b == BLOCK_WOOD_OCOTE_DENTRO)
        return true;
    // Suelo en el que se agarra.
    return b == BLOCK_DIRT || b == BLOCK_GRASS || b == BLOCK_SAND ||
           b == BLOCK_GRAVEL || b == BLOCK_CLAY || b == BLOCK_CLAY_DIRT ||
           b == BLOCK_CLAY_SAND || b == BLOCK_STONE;
}

inline bool seDejaComoCubo(BlockType t);   // definida mas abajo, junto a isPlaceableItem
inline bool isBlockSolid(BlockType type) {
    // La HIERBA no tiene colision: es una brizna, el jugador la atraviesa.
    // Las ramas y el nopal SI frenan: son madera y carne de planta. Su caja
    // no es el cubo entero, sino su forma real (ver nopalHitboxCon y
    // ramaHitbox), asi que el jugador choca justo donde ve el bloque.
    if (type == BLOCK_TALLGRASS || type == BLOCK_ORANGE_FLOWER) return false;

    // ⭐ EL FOLLAJE DEL ARBOL NO FRENA (FollajeArbol.h, 2026-12-20). PEDIDO:
    // "que las hojas no sean bloques [...] y no ocupen casillas". Un nodo de
    // la copa son ramillas y hojas: el jugador, los items y lo que cae la
    // atraviesan (y la apartan, en el shader). Con VOXELWORLD_HOJAS_BLOQUE=1,
    // como antes.
    if (Follaje::esNodoFollaje(type)) return false;

    // Los niveles parciales SI frenan: son terreno, solo que mas bajo. Su
    // caja la da nopalHitboxCon(), asi que el jugador se sube encima como en
    // un escalon en vez de atravesarlos.
    // Una celda MIXTA llega hasta arriba: frena como un bloque entero.
    if (esNivelParcial(type) || esCeldaDeCapas(type)) return true;

    // ⭐ EL AGUA CON VOLUMEN SE ATRAVIESA.
    //
    // Va ANTES de la regla de los compuestos: el agua vive en el rango
    // compuesto (para heredar el guardado del nivel), pero es un liquido y no
    // frena. Sin esta linea el jugador caminaria por encima del mar.
    if (Compuesto::Agua::esAgua(type) || esPlantaEnAgua(type)) return false;

    // ⭐ LAS FLORES SE ATRAVIESAN, como la hierba alta. Van ANTES de la regla
    // de los compuestos por lo mismo que el agua: viven en su rango.
    if (Compuesto::Flor::esFlor(type)) return false;
    // Los cristales de mineral, igual: se pican, no frenan.
    if (Mineral::esCristal(type)) return false;

    // ⭐ EL MAGUEY COMPUESTO: SOLIDO, pero solo donde hay planta.
    //
    // La caja real la da nopalHitboxCon() a partir de su etapa, asi que el
    // jugador choca con el tronco y no con el aire de alrededor.
    if (Compuesto::esCompuesto(type)) return true;

    // ⭐ EL AGUAMIEL SE ATRAVIESA, COMO EL AGUA.
    //
    // Es un liquido: la mano lo cruza. Pero OJO -- el ID BLOCK_AGUAMIEL es
    // una celda COMPARTIDA (cuenco + jugo), y el cuenco SI es solido: el
    // jugador tiene que poder apoyarse en su borde.
    //
    // Se resuelve con la colision por FORMA: la celda declara sus cajas en
    // formaDeBloque/nopalHitboxCon, y ahi solo se declaran las del maguey, no
    // la del liquido. Asi el borde frena y el jugo no. Por eso aqui se
    // devuelve true (la celda tiene algo solido dentro) y la forma se encarga
    // del detalle.
    if (type == BLOCK_AGUAMIEL) return true;

    return type != BLOCK_AIR && type != BLOCK_WATER && type != BLOCK_LAVA;
}

// ⭐ DONDE VIVE UNA FLOR: "en donde sea". Sobre cualquier bloque MACIZO y
// entero -- pasto, tierra, arena, grava, piedra, tablones --. No sobre otra
// planta, ni sobre una capa a medias, ni sobre el agua.
inline bool sueloDeFlor(BlockType b) {
    if (b == BLOCK_AIR || Compuesto::esCompuesto(b)) return false;
    if (esNivelParcial(b) || esCeldaDeCapas(b)) return false;
    return isBlockSolid(b) && !isCrossSprite(b);
}

bool isBlockOpaqueCalculo(BlockType type);
// Con memoria: pura, y la piden el mallador, la luz y la fisica (ver MemoBloque).
inline bool isBlockOpaque(BlockType type) {
    static MemoBloque::Tabla m;
    return m((int)type, [type] { return isBlockOpaqueCalculo(type); });
}
inline bool isBlockOpaqueCalculo(BlockType type) {
    // Un nivel parcial deja hueco por arriba, asi que no puede tapar la cara
    // del bloque de al lado: si lo hiciera, se verian agujeros.
    if (esNivelParcial(type)) return false;
    // ⭐ UNA CELDA MIXTA SOLO TAPA SI DE VERDAD ESTA LLENA.
    //
    // Antes se devolvia `true` sin mirar, porque el relleno llegaba siempre
    // al techo y una mixta era por definicion un voxel completo. Ya no: el
    // relleno lleva su propia altura, asi que "3 de pasto + 2 de arena" es
    // una mixta de 5 octavos con hueco por arriba.
    //
    // Si una mixta a medio llenar dijera que es opaca, taparia la cara del
    // bloque de al lado y se verian AGUJEROS -- el mismo motivo por el que un
    // nivel parcial tampoco tapa (la linea de aqui arriba).
    if (esCeldaDeCapas(type)) return octavosOcupados(type) >= 8;
    // Solo el CLADODIO es sprite: no tapa las caras vecinas. Las bases y el
    // tallo son bloques completos y si son opacos.
    if (esCladodio(type) || esNopalDeCastilla(type) ||
        type == BLOCK_NOPAL_MOJADO || type == BLOCK_NOPAL_TIRAS ||
        type == BLOCK_NOPAL_SIN_BABA || type == BLOCK_NOPAL_BABA ||
        esPiezaPosada(type) || esTuna(type)) return false;
    // El maguey capado es un CUENCO, no un cubo: por su agujero se ve el
    // interior, asi que no puede tapar las caras de sus vecinos (dejaria
    // huecos negros al mirar dentro). El aguamiel, por lo mismo: es una
    // lamina hundida dentro del cajete.
    //
    // Y la PUNTA es un cono escalonado: alrededor de ella se ve el cielo, asi
    // que tampoco puede tapar a nadie.
    if (type == BLOCK_MAGUEY_HUECO || type == BLOCK_AGUAMIEL ||
        type == BLOCK_MAGUEY_PUNTA) return false;

    // Un bloque COMPUESTO es una planta con huecos entre sus partes: por ahi
    // se ve el fondo, asi que no puede tapar las caras de sus vecinos.
    if (Compuesto::esCompuesto(type)) return false;
    return type != BLOCK_AIR && type != BLOCK_WATER && type != BLOCK_LAVA && type != BLOCK_ORANGE_FLOWER && type != BLOCK_TALLGRASS
        && type != BLOCK_LEAVES && type != BLOCK_LEAVES_ENCINO && type != BLOCK_LEAVES_OYAMEL
        && type != BLOCK_LEAVES_OCOTE;
}

// ============================================================================
// ¿ES UN CUBO MACIZO CON TEXTURA SIN HUECOS?
// ============================================================================
// Solo estos pueden dibujarse con el test de alfa APAGADO, que es lo que
// permite a la GPU descartar por early-Z los pixeles que quedan tapados (ver
// la nota del pase opaco en World::render). En una grafica integrada eso es
// la diferencia entre pagar o no el texturizado de todo el overdraw.
//
// Se apoya en isBlockOpaque(), que ya sabe quien llena su voxel y quien no:
// deja fuera hojas, hierba, flores, nopal, ramas y niveles parciales. A eso
// se le suman dos exclusiones propias:
//
//   - Las RAICES y las celdas MIXTAS: isBlockOpaque las da por opacas (y para
//     tapar caras vecinas lo son), pero no se dibujan como un cubo entero,
//     asi que su geometria deja hueco y necesita recorte.
//   - Las HERRAMIENTAS y los items: nunca son terreno.
//
// Ante la duda, devolver false: el bloque conserva el recorte y como mucho
// renuncia al early-Z. Devolver true de mas es lo que pintaria un cuadro
// negro alrededor de una planta.
inline bool esBloqueMacizoOpaco(BlockType type) {
    if (!isBlockOpaque(type)) return false;   // sprites, hojas, plantas...
    if (esCeldaDeCapas(type)) return false;   // varias capas: deja hueco
    if (esRaiz(type)) return false;           // forma propia, no un cubo
    if (isRama(type)) return false;
    if (esGuijarro(type)) return false;       // bulto pequeño en el suelo
    if (esNivelParcial(type)) return false;
    return true;
}

// ============================================================================
// ⭐⭐ ¿ESTE BLOQUE LLENA SU VOXEL DE CARA A UN LIQUIDO?
// ============================================================================
// Es la pregunta que decide, entre un bloque y el agua que lo toca, CUAL DE LOS
// DOS dibuja la cara que los separa. La respuesta correcta es siempre "el
// solido, y solo el solido": su textura es la buena, no es transparente, y es
// el que define el contorno que el jugador ve. El agua no dibuja nada contra
// el, porque su cara quedaria enterrada dentro de la roca.
//
// ----------------------------------------------------------------------------
// POR QUE NO SIRVE isBlockOpaque()
// ----------------------------------------------------------------------------
// Porque pregunta otra cosa. `isBlockOpaque` responde "¿deja pasar la luz?", y
// aqui lo que importa es "¿OCUPA EL VOLUMEN?". Son distintas, y la diferencia
// es justo la lista de bloques que producian el bug:
//
//   CRISTAL         se ve a traves, pero llena su cubo: tapa el agua entera.
//   CELDA MIXTA     isBlockOpaque ya la da por opaca, y aqui tambien: esta
//                   llena por definicion (dos capas de suelo a techo).
//   NIVEL LLENO     un nivel de 8/8 es un cubo macizo. `esNivelParcial` solo
//                   aparta los de 1..7, que es lo correcto: esos SI dejan
//                   hueco por arriba y el agua tiene que dibujarse ahi.
//   HOJAS, HIERBA   no llenan nada: el agua se ve entre ellas. Fuera.
//
// ----------------------------------------------------------------------------
// ANTE LA DUDA, FALSE
// ----------------------------------------------------------------------------
// Decir "no llena" de mas emite una cara de agua que quizas no se ve: coste de
// pixel y nada mas. Decir "llena" de mas SUPRIME una cara que si se veia, y eso
// deja un agujero por el que se ve el interior del mundo -- que es exactamente
// el sintoma que esto arregla.
inline bool llenaSuVoxelFrenteALiquido(BlockType type) {
    // El aire y los liquidos no tapan a nadie. El agua contra agua tiene su
    // propia regla por altura (deberiaDibujarCaraAgua), y la lava contra agua
    // se comporta como liquido: ninguno de los dos manda sobre el otro aqui.
    if (type == BLOCK_AIR) return false;
    if (esAguaCualquiera(type)) return false;
    if (type == BLOCK_LAVA) return false;

    // Los sprites en cruz (hierba alta, flores) no ocupan el voxel: el agua se
    // ve por los lados.
    if (isCrossSprite(type)) return false;

    // Las hojas dejan ver entre ellas.
    if (esHojaDeArbol(type)) return false;

    // Los NIVELES PARCIALES (1..7 octavos) dejan hueco por arriba, asi que el
    // agua que los toca si tiene que dibujarse. Un nivel LLENO no es parcial y
    // por tanto no entra aqui: cae al `return true` y tapa, como debe.
    if (esNivelParcial(type)) return false;

    // ⭐⭐ LAS CELDAS MIXTAS YA NO ESTAN LLENAS POR DEFINICION.
    //
    // BUG QUE ESTO CORRIGE: "al colocar bloques completos a los 4 lados de
    // niveles combinados, desaparecen las texturas de las caras que miran a
    // los niveles".
    //
    // Antes esto devolvia `true` sin mirar, porque el relleno llegaba siempre
    // al techo. Desde que lleva altura propia, "3 de tierra + 2 de arena" es
    // una mixta de 5 octavos con tres LIBRES por arriba.
    //
    // Y esta funcion es la que decide el face culling: si una mixta a medio
    // llenar dice "yo tapo", el bloque entero de al lado deja de emitir la
    // cara que da hacia ella. Pero la mixta es mas BAJA, asi que por esos
    // tres octavos se ve el interior del bloque -- o el cielo. Eso es lo que
    // se ve como caras que desaparecen.
    //
    // La cuenta de verdad la da `octavosOcupados`, la misma que usan la
    // fusion, las guardas de colocacion y la hitbox. Con esto las cuatro
    // dicen lo mismo.
    if (esCeldaDeCapas(type)) return octavosOcupados(type) >= 8;

    // Un COMPUESTO es una planta con huecos entre sus partes (maguey, biznaga,
    // agave): por ahi se ve el agua. La unica excepcion ya la aparto el
    // `esAguaCualquiera` de arriba.
    if (Compuesto::esCompuesto(type)) return false;

    // Formas propias que no llenan su cubo: el cuenco del maguey capado, la
    // lamina de aguamiel hundida en el, el cono de la punta, el nopal y sus
    // derivados, las raices, las ramas y los guijarros.
    if (type == BLOCK_MAGUEY_HUECO || type == BLOCK_AGUAMIEL ||
        type == BLOCK_MAGUEY_PUNTA) return false;
    if (esCladodio(type) || esNopalDeCastilla(type) ||
        type == BLOCK_NOPAL_MOJADO || type == BLOCK_NOPAL_TIRAS ||
        type == BLOCK_NOPAL_SIN_BABA || type == BLOCK_NOPAL_BABA ||
        esPiezaPosada(type) || esTuna(type)) return false;
    if (esRaiz(type)) return false;
    if (isRama(type)) return false;
    if (esGuijarro(type)) return false;

    // Lo que queda es terreno y bloques de construccion: piedra, tierra,
    // arena, troncos, tablones, cristal... todos llenan su cubo.
    return true;
}

// Obtener tiempo de rotura de un bloque en segundos (como Minecraft)
inline float getBlockBreakTime(BlockType type) {
    type = plantaSeca(type);
    // ⭐ UNA PIEZA DE LA MESA DE REFINERIA ES SU MATERIAL CON OTRA FORMA.
    // PEDIDO: "que tengan las mismas propiedades de los tablones de madera
    // enteros pero solo cambia su forma, hitbox y espacio [...] la misma
    // duracion y dureza de la madera, y los demas igual". Dureza, herramienta
    // que la corta, desgaste, particulas y sonido salen del bloque del que
    // esta hecha.
    if (Formas::esPieza(type)) type = Formas::materialBloque(type);
    // El AGUA no se rompe: se atraviesa. Va antes de la regla de los
    // compuestos porque vive en su rango, y sin esto se "picaria" como si
    // fuera una planta de 0.6 s.
    if (esAguaCualquiera(type)) return 0.0f;
    // Un bloque COMPUESTO cuesta lo que su planta: el maguey es fibra, no
    // roca, asi que se corta rapido. Sin esto caeria al default y se
    // comportaria como un bloque cualquiera.
    if (Compuesto::Flor::esFlor(type)) return 0.0f;        // una flor se arranca al instante
    if (Mineral::esCristal(type)) return Mineral::dureza(type);   // mas cuanto mas grande
    if (Compuesto::esCompuesto(type)) return 0.6f;
    // La tierra empapada cuesta lo mismo que la seca: mojarse no la endurece.
    if (estaMojado(type)) type = versionSeca(type);
    // Un nivel parcial cuesta lo mismo que su bloque entero.
    if (esNivelParcial(type)) type = bloqueBaseDe(type);
    // En una celda de capas lo que se pica es la capa de ARRIBA, asi que
    // cuesta lo que ese material.
    if (esCeldaDeCapas(type)) type = materialArriba(type);
    switch (type) {
        case BLOCK_DIRT:      return 0.5f;   // Tierra - rápido
        case BLOCK_GRASS:     return 0.6f;   // Pasto - rápido
        case BLOCK_SAND:      return 0.5f;   // Arena - rápido
        case BLOCK_TALLGRASS: return 0.0f;   // Pasto alto - instantáneo
        // El nopal es carnoso y espinoso: 3 segundos a mano.
        case BLOCK_NOPAL_BASE_PASTO:
        case BLOCK_NOPAL_BASE_TIERRA:
        case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA:
        case BLOCK_NOPAL_BASE_A_ARCILLA:
        case BLOCK_NOPAL_TALLO:
        case BLOCK_NOPAL_CLADODIO:
        case BLOCK_NOPAL_CLADODIO_X2:
        case BLOCK_NOPAL_CLADODIO_X3:
        case BLOCK_NOPAL_CLADODIO_Z2:
        case BLOCK_NOPAL_CLADODIO_Z3:
        case BLOCK_NOPAL_CLADODIO_DIAG: return 3.0f;
        // El nopal MOJADO ya esta limpio y blando: 1.5 s, la mitad que una
        // penca con espinas (3 s).
        case BLOCK_NOPAL_MOJADO: return 1.5f;
        case BLOCK_MAGUEY_PUESTO:
        case BLOCK_PENCA_NOPAL_PUESTA:
        case BLOCK_AGAVE_AZUL_PUESTO: return 1.5f;
        case BLOCK_NOPAL_TIRAS:
        case BLOCK_NOPAL_SIN_BABA:
        case BLOCK_NOPAL_BABA:   return 0.4f;
        // Ixtle: la fibra es muy resistente, de ahi que se use para
        // hacer cuerdas y costales.
        case BLOCK_IXTLE_TALLO:
        case BLOCK_IXTLE_TALLO_ARENA: return 1.2f;
        // Guijarros sueltos: se recogen del suelo, no hay que picar roca.
        case BLOCK_PEDAZO_PIEDRA:
        case BLOCK_PEDAZO_GRAVA:
        case BLOCK_PEDAZO_PEDERNAL:
        case BLOCK_PEDAZO_OBSIDIANA:
        case BLOCK_PEDAZO_CALIZA:
        case BLOCK_PEDAZO_TIERRA:
        case BLOCK_PEDAZO_COBRE:
        case BLOCK_PEDAZO_GOETHITA:
        case BLOCK_PEDAZO_HEMATITE:
        case BLOCK_PEDAZO_LIMONITA:
        case BLOCK_PEDAZO_NIEVE:  return 0.3f;
        case BLOCK_IXTLE_PEQUENA: return 0.4f;
        case BLOCK_IXTLE_GRANDE:  return 1.0f;
        case BLOCK_IXTLE_ENORME:  return 1.3f;
        case BLOCK_IXTLE_HOJA:
        case BLOCK_IXTLE_PUNTA:
        case BLOCK_IXTLE_CON_HIERBA:
        case BLOCK_IXTLE_CON_FLOR:
        case BLOCK_IXTLE_DOBLE:  return 0.8f;
        // La tuna se arranca de un tiron: es fruta, no carne de penca.
        case BLOCK_TUNA:
        case BLOCK_TUNA_AMARILLA:
        case BLOCK_TUNA_ROJA: return 0.4f;
        // Ramas: madera fina, se parten rapido.
        case BLOCK_RAMA_PINO:
        case BLOCK_RAMA_ENCINO:
        case BLOCK_RAMA_OYAMEL:
        case BLOCK_RAMA_OCOTE: return 0.8f;
        // Raices: madera, y cuanto mas gruesa mas cuesta.
        case BLOCK_RAIZ_PEQUENA: return 0.6f;
        case BLOCK_RAIZ_MEDIANA: return 0.9f;
        case BLOCK_RAIZ_GRANDE:  return 1.3f;
        case BLOCK_RAIZ_ENORME:  return 1.8f;
        case BLOCK_LEAVES:    return 0.2f;   // Hojas - muy rápido
        case BLOCK_LEAVES_ENCINO: return 0.2f;
        case BLOCK_LEAVES_OYAMEL:
        case BLOCK_LEAVES_OCOTE:
        // La celda con rama dentro del blanco: sigue siendo follaje.
        case BLOCK_LEAVES_OCOTE_RAMA:
        // Las del chino, y su celda con rama dentro: sigue siendo follaje.
        case BLOCK_LEAVES_OCOTE_CHINO:
        case BLOCK_LEAVES_OCOTE_CHINO_RAMA:
        // Las de los cuatro pinos nuevos: hoja es hoja.
        case BLOCK_LEAVES_PATULA:
        case BLOCK_LEAVES_PINONERO:
        case BLOCK_LEAVES_ALTURAS:
        case BLOCK_LEAVES_MEZQUITE:
        case BLOCK_LEAVES_DALBERGIA:
        case BLOCK_LEAVES_CAMPECHE:
        case BLOCK_LEAVES_PARKINSONIA:
        case BLOCK_LEAVES_GUAYACAN:
        case BLOCK_LEAVES_PSEUDOSTROBUS: return 0.2f;
        // La parkinsonia es madera ligera; el guayacan, de las mas duras que hay.
        case BLOCK_WOOD_PARKINSONIA:
        case BLOCK_WOOD_PARKINSONIA_DENTRO: return 1.8f;
        case BLOCK_WOOD_GUAYACAN:
        case BLOCK_WOOD_GUAYACAN_DENTRO: return 3.2f;
        // El basalto, mas duro que la piedra comun.
        case BLOCK_BASALTO: return 2.2f;
        // El mezquite es madera dura de verdad: algo mas que el pino. Y la
        // dalbergia y el campeche, maderas densas de tierra caliente, igual.
        case BLOCK_WOOD_DALBERGIA:
        case BLOCK_WOOD_DALBERGIA_DENTRO:
        case BLOCK_WOOD_CAMPECHE:
        case BLOCK_WOOD_CAMPECHE_DENTRO:
        case BLOCK_WOOD_MEZQUITE:
        case BLOCK_WOOD_MEZQUITE_DENTRO: return 2.6f;
        case BLOCK_WOOD:      return 2.0f;   // Madera - medio (ver nota abajo)
        case BLOCK_WOOD_ENCINO:   return 2.0f;
        case BLOCK_WOOD_OYAMEL:   return 2.0f;
        case BLOCK_WOOD_OCOTE:
        case BLOCK_WOOD_OCOTE_DENTRO: return 2.0f;
        // El ocote chino: misma madera de pino, misma dureza.
        case BLOCK_WOOD_OCOTE_CHINO:
        case BLOCK_WOOD_OCOTE_CHINO_DENTRO: return 2.0f;
        // ⭐ LOS CUATRO PINOS NUEVOS: misma madera de pino, misma dureza.
        // La hoja va con las demas hojas, arriba, en el mismo 0.2f.
        case BLOCK_WOOD_PATULA:
        case BLOCK_WOOD_PATULA_DENTRO:
        case BLOCK_WOOD_PINONERO:
        case BLOCK_WOOD_PINONERO_DENTRO:
        case BLOCK_WOOD_ALTURAS:
        case BLOCK_WOOD_ALTURAS_DENTRO:
        case BLOCK_WOOD_PSEUDOSTROBUS:
        case BLOCK_WOOD_PSEUDOSTROBUS_DENTRO: return 2.0f;
        case BLOCK_STONE:     return 1.5f;   // Piedra - medio-lento
        case BLOCK_BEDROCK:   return 999.0f; // Bedrock - irrompible
        case BLOCK_WATER:     return 0.0f;   // Agua - no se puede romper
        case BLOCK_GRAVEL:    return 0.6f;   // Grava - rápido
        case BLOCK_CLAY:      return 0.6f;   // Arcilla - blanda, como la grava
        case BLOCK_ORANGE_FLOWER: return 0.0f;   // Flor naranja - instantáneo
        // Las durezas de las vetas (3.0f para carbon, hierro, oro y diamante)
        // estaban aqui. Retiradas con los bloques.
        //
        // De paso queda constancia de por que una tabla asi se desincroniza: la
        // PLATA nunca estuvo en esta lista, asi que caia al `default` y se
        // rompia como un bloque cualquiera mientras sus cuatro hermanas costaban
        // 3.0f. Es el argumento de PENDIENTES 1.3 (una tabla BlockInfo[] en vez
        // de N switches) visto en la practica.
        case BLOCK_SNOW:      return 0.2f;   // Nieve - muy rápido
        case BLOCK_GRANIZO:   return 0.15f;  // Granizo suelto - se aparta con la mano
        case BLOCK_COBBLESTONE: return 2.0f; // Piedra labrada - medio
        case BLOCK_PLANKS:    return 2.0f;   // Tablones - medio
        case BLOCK_PLANKS_ENCINO: return 2.0f;
        case BLOCK_PLANKS_OYAMEL:
        case BLOCK_PLANKS_OCOTE:  return 2.0f;
        // Los tablones de las demas maderas no estaban: caian al `default` y
        // se rompian como un bloque cualquiera.
        case BLOCK_PLANKS_PATULA: case BLOCK_PLANKS_PINONERO: case BLOCK_PLANKS_ALTURAS:
        case BLOCK_PLANKS_PSEUDOSTROBUS: case BLOCK_PLANKS_MEZQUITE: case BLOCK_PLANKS_DALBERGIA:
        case BLOCK_PLANKS_CAMPECHE: case BLOCK_PLANKS_PARKINSONIA: case BLOCK_PLANKS_GUAYACAN:
            return 2.0f;
        case BLOCK_LIMESTONE: return 1.6f;   // caliza - mas blanda que la piedra
        case BLOCK_CLAY_DIRT: return 0.65f;  // tierra arcillosa - como la arcilla
        case BLOCK_CLAY_SAND: return 0.55f;  // arena arcillosa - blanda
        // El horno esta hecho de barro y piedra: cuesta como la piedra
        // labrada, encendido o apagado.
        // El techo de hojas es ramaje y follaje atado: se desarma rapido,
        // como las hojas de las que esta hecho.
        case BLOCK_TECHO_HOJAS:
        case BLOCK_TECHO_SUELO:      return 0.4f;
        case BLOCK_HORNO:            return 2.0f;
        case BLOCK_MESA_REFINERIA:   return 2.0f;
        case BLOCK_HORNO_ENCENDIDO:  return 2.0f;
        case BLOCK_HORNO_ESTE: case BLOCK_HORNO_SUR: case BLOCK_HORNO_OESTE:
        case BLOCK_HORNO_ENCENDIDO_ESTE: case BLOCK_HORNO_ENCENDIDO_SUR: case BLOCK_HORNO_ENCENDIDO_OESTE:
            return 2.0f;
        // La punta del maguey maduro: dura y fibrosa. El tiempo real lo
        // decide getBlockBreakTimeForMode segun la herramienta (13 minutos
        // sin el hacha de pedernal); esto es solo el valor base.
        case BLOCK_MAGUEY_PUNTA:     return 3.0f;
        case BLOCK_MAGUEY_HUECO:     return 0.5f;
        case BLOCK_AGUAMIEL:         return 0.0f;   // liquido: no se pica
        case BLOCK_NOPAL_SECO:       return 0.4f;
        case BLOCK_LAVA:      return 0.0f;   // Lava - no se puede romper
        default:              return 1.0f;   // Por defecto
    }
}

// ============================================================================
// TIEMPO DE ROTURA SEGÚN EL MODO DE JUEGO
// ============================================================================
// En SUPERVIVENCIA, el tronco tarda 8 minutos (480 s) en romperse a mano.
// Es un coste deliberado de diseño: talar sin herramienta debe ser inviable,
// de modo que conseguir madera exija fabricar un hacha primero.
//
// En CREATIVO se conserva el tiempo normal de la tabla: ahí el objetivo es
// construir, no sobrevivir, y esperar 8 minutos por bloque no tendría sentido.
//
// Se declara aparte en vez de tocar getBlockBreakTime porque esa función es
// una tabla PURA de propiedades del bloque, sin contexto de partida. Meterle
// el modo de juego la volvería dependiente del estado global y rompería su
// uso en otros sitios (por ejemplo, los tests o el cálculo de si un bloque
// es irrompible).
constexpr float SURVIVAL_WOOD_BREAK_TIME = 480.0f;   // 8 minutos

// ⭐ DIEZ MINUTOS A MANO
//
// Piedra, pasto, minerales y raices pasan a costar 600 segundos en
// supervivencia. La idea es la misma que la de los troncos: arrancar estas
// cosas con las manos desnudas no debe ser viable, y el jugador tiene que
// buscarse una herramienta.
//
// En CREATIVO no aplica: ahi se construye, y esperar diez minutos por
// bloque no tendria ningun sentido.
constexpr float SURVIVAL_HARD_BREAK_TIME = 600.0f;   // 10 minutos

// ¿Es uno de los bloques que cuestan 10 minutos a mano?
inline bool esBloqueDuroASurvival(BlockType type) {
    if (esNivelParcial(type)) type = bloqueBaseDe(type);
    switch (type) {
        // --- PIEDRA y sus formas labradas ---
        case BLOCK_STONE:
        case BLOCK_COBBLESTONE:
        case BLOCK_LIMESTONE:

        // --- PASTO (y la tierra que lleva debajo) ---
        case BLOCK_GRASS:

        // Los minerales de veta estaban aqui. Retirados; en los mundos
        // guardados su sitio lo ocupa BLOCK_STONE, que ya encabeza esta lista,
        // asi que picar donde habia una veta sigue costando lo mismo.

        // --- RAICES DE LOS ARBOLES (los cuatro grosores) ---
        case BLOCK_RAIZ_PEQUENA:
        case BLOCK_RAIZ_MEDIANA:
        case BLOCK_RAIZ_GRANDE:
        case BLOCK_RAIZ_ENORME:
            return true;
        default:
            return false;
    }
}

// ⭐ LA HERRAMIENTA DE LA MANO CAMBIA EL TIEMPO
//
// Cada herramienta es rápida en LO SUYO y lentísima en lo demás:
//
//   HACHA  1 s   en lo orgánico (madera, ramas, raíces, nopal, maguey)
//   PICO   1,5 s en la roca (piedra, caliza, minerales, grava, tierra...)
//   ambas  13 min fuera de su terreno
//
// Ese contraste es la recompensa de haber fabricado la herramienta correcta:
// un tronco que a mano son 8 minutos cae en un segundo con el hacha. Y los
// 13 minutos del caso contrario no son un castigo arbitrario, son la forma
// de que el jugador entienda solo que necesita la otra herramienta.
constexpr float HACHA_ORGANICO_BREAK_TIME = 1.0f;      // 1 segundo
constexpr float PICO_ROCA_BREAK_TIME      = 1.5f;      // 1,5 segundos
constexpr float PALA_TIERRA_BREAK_TIME    = 0.6f;      // la pala, en lo blando
constexpr float HERRAMIENTA_MAL_USADA_BREAK_TIME = 780.0f;  // 13 minutos
// Los tablones con hacha o martillo: menos de un segundo (ver esTablon abajo).
constexpr float TABLON_HERRAMIENTA_BREAK_TIME = 0.8f;

inline float getBlockBreakTimeForMode(BlockType type, int gameMode,
                               BlockType herramienta) {
    type = plantaSeca(type);
    if (Formas::esPieza(type)) type = Formas::materialBloque(type);   // como su material
    if (Quimica::enRango(type)) type = BLOCK_STONE;                   // los bloques de la quimica, como la piedra
    // gameMode: 0 = Survival, 1 = Creative, 2 = Adventure
    const bool isSurvival = (gameMode != 1);

    // ========================================================================
    // ⭐ EN CREATIVO SE ROMPE AL INSTANTE -- MENOS EL AGUA
    // ========================================================================
    // El creativo es para CONSTRUIR, asi que esperar a que caiga un bloque no
    // aporta nada: estorba. Antes esta funcion se saltaba todas las reglas de
    // herramienta (correcto) pero acababa devolviendo `getBlockBreakTime`, que
    // es el tiempo normal del material -- 2 s para la madera, 1,5 para la
    // piedra. O sea que en creativo se rompia mas rapido, pero no al instante.
    //
    // ⚠️ EL AGUA ES LA EXCEPCION, Y NO ES UN CAPRICHO.
    //
    // El agua de este motor no se "rompe": se RECOGE con un tazon o se
    // desplaza colocando un bloque dentro. Su volumen es finito y se conserva
    // -- mover agua es restar de una celda y sumar en otra (ver
    // updateWaterFlow). Dejar que un clic la borre al instante seria la unica
    // via del juego capaz de DESTRUIR agua, y con ella la invariante de que
    // un oceano no se puede vaciar a golpes.
    //
    // Devolviendo un tiempo enorme el agua queda fuera del alcance del pico
    // sin necesidad de un caso especial en updateMining: el jugador
    // simplemente ve que no pasa nada, que es el comportamiento correcto.
    if (!isSurvival) {
        if (esAguaCualquiera(type)) return HERRAMIENTA_MAL_USADA_BREAK_TIME;

        // ⭐ INSTANTANEO AL TOCAR, PERO CON RITMO AL MANTENER.
        //
        // Aqui se devuelve 0: el bloque al que apuntas cae en cuanto haces
        // clic, que es lo que hace comodo construir.
        //
        // Lo que evita que mantener pulsado abra un tunel incontrolado NO es
        // este numero, sino el `breakCooldown` de updateMining: un intervalo
        // entre roturas. Se hace asi, y no alargando el tiempo de rotura,
        // porque son dos cosas distintas -- una es "cuanto cuesta este
        // bloque" y la otra "cada cuanto puedo romper".
        //
        // Si fuera al reves (tiempo de rotura largo) el PRIMER clic tambien
        // tardaria, y eso se siente como lag.
        return 0.0f;
    }

    // ⭐ LOS TABLONES: SOLO CON HACHA O MARTILLO, Y EN MENOS DE UN SEGUNDO
    //
    // PEDIDO: "que los tablones de madera solo se puedan romper con el hacha
    // y el martillo en menos de un segundo". Es madera ya trabajada: el hacha
    // la parte y el martillo la desclava. Con cualquier otra cosa (la mano,
    // el pico, una lasca) cuesta 13 minutos, como toda herramienta mal usada:
    // no es irrompible, es inviable. Vale para las ocho maderas y sus niveles.
    // ⭐ LOS CRISTALES DE MINERAL: CON PICO (de piedra, pedernal, cobre o
    // hierro) cuestan su dureza; sin pico, Mineral::SIN_PICO veces mas.
    if (Mineral::esCristal(type))
        return esPico(herramienta) ? Mineral::dureza(type) : Mineral::dureza(type) * Mineral::SIN_PICO;
    if (esTablon(type)) {
        return (esHacha(herramienta) || esMartillo(herramienta))
                   ? TABLON_HERRAMIENTA_BREAK_TIME
                   : HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }

    // --- CON UNA HERRAMIENTA EN LA MANO ---
    // Manda sobre todo lo demás, porque la herramienta es justo lo que cambia
    // las reglas. En creativo no aplica: ahí se construye y todo es rápido.
    // ⭐ LA PUNTA DEL MAGUEY MADURO: SOLO EL HACHA DE PEDERNAL
    //
    // Es la punta gruesa de una planta de cinco años, dura y fibrosa. Con la
    // de piedra o a mano cuesta 13 minutos, igual que cualquier herramienta
    // mal usada: no es irrompible, es inviable, y el jugador entiende solo
    // que necesita el hacha buena.
    if (isSurvival && type == BLOCK_MAGUEY_PUNTA) {
        if (esHachaFina(herramienta)) return HACHA_ORGANICO_BREAK_TIME;

        // La lasca de piedra tambien la corta. Es la punta mas dura de la
        // planta, asi que cuesta mas que la hoja -- pero sigue siendo posible
        // sin herramienta montada, por el mismo motivo que el maguey entero:
        // lo primero que se corta en el juego no puede exigir un hacha que
        // todavia no se puede fabricar.
        if (herramienta == BLOCK_PEDAZO_PIEDRA ||
            herramienta == BLOCK_PEDAZO_PEDERNAL || herramienta == BLOCK_OBSIDIANA_AFILADA || esDaga(herramienta) ||
            herramienta == BLOCK_PEDAZO_CALIZA)
            return HACHA_ORGANICO_BREAK_TIME * 6.0f;

        return HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }

    // ⭐ EL MAGUEY COMPUESTO CUESTA SEGUN LO GRANDE QUE SEA
    //
    // BUG QUE ESTO CORRIGE: la regla de arriba solo mira el bloque VIEJO
    // (BLOCK_MAGUEY_PUNTA), asi que el maguey nuevo se rompia con cualquier
    // cosa en 0,6 s -- incluso a mano y siendo un ejemplar de cinco años. Se
    // habia perdido la mecanica de "necesitas el hacha buena".
    //
    // Ahora vuelve, pero graduada por etapa, que es lo justo: un brote se
    // arranca con la mano, y solo los ejemplares hechos exigen hacha.
    if (isSurvival && Compuesto::esCompuesto(type) &&
        Compuesto::familiaDe(type) == Compuesto::FAM_MAGUEY) {
        const uint16_t e = Compuesto::Maguey::etapaDe(type);

        // Brote y joven: tiernos, se arrancan con la mano.
        if (e <= Compuesto::Maguey::JOVEN) return 0.6f;

        // De adulto en adelante la fibra ya es dura: hace falta un filo.
        // La de pedernal va fina; la de piedra tambien sirve, pero cuesta.
        if (esHachaFina(herramienta))            return HACHA_ORGANICO_BREAK_TIME;
        if (esHacha(herramienta))                return HACHA_ORGANICO_BREAK_TIME * 2.0f;

        // ⭐ UN PEDAZO DE PIEDRA TAMBIEN CORTA, AUNQUE CUESTE.
        //
        // Es la herramienta de antes de la herramienta: una lasca con filo. El
        // agave se ha jimado con piedra desde mucho antes de que existiera el
        // metal, asi que exigir un hacha montada para tocar un maguey dejaba al
        // jugador sin la via mas basica -- y bloqueaba el arranque, porque el
        // ixtle del maguey es justo lo que hace falta para atar un hacha.
        //
        // Era un callejon sin salida: para hacer el hacha necesitas fibra, y
        // para la fibra necesitabas el hacha.
        //
        // Cuesta el CUADRUPLE que el hacha de pedernal (el doble que la de
        // piedra): con una lasca suelta en la mano se puede, pero se nota que
        // es el camino lento. La herramienta sigue mereciendo la pena.
        if (herramienta == BLOCK_PEDAZO_PIEDRA ||
            herramienta == BLOCK_PEDAZO_PEDERNAL || herramienta == BLOCK_OBSIDIANA_AFILADA || esDaga(herramienta) ||
            herramienta == BLOCK_PEDAZO_CALIZA)
            return HACHA_ORGANICO_BREAK_TIME * 4.0f;

        return HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }

    if (isSurvival && esHacha(herramienta)) {
        return esOrganicoParaHacha(type) ? HACHA_ORGANICO_BREAK_TIME
                                         : HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }

    // ⭐ LA PALA: cava lo blando en seguida (tierra, pasto, arena, grava,
    // arcilla, nieve, enteros o en niveles). Contra lo demas es como
    // cualquier herramienta mal usada.
    if (isSurvival && esPala(herramienta)) {
        return esTierraParaPala(type) ? PALA_TIERRA_BREAK_TIME
                                      : HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }
    if (isSurvival && esPico(herramienta)) {
        return (esRocaParaPico(type) || Mineral::esCristal(type)) ? PICO_ROCA_BREAK_TIME
                                    : HERRAMIENTA_MAL_USADA_BREAK_TIME;
    }

    // Los TRES troncos (pino, encino, oyamel) comparten el coste: talar a
    // mano debe ser inviable con cualquier especie.
    if (isSurvival && (type == BLOCK_WOOD ||
                       type == BLOCK_WOOD_ENCINO ||
                       type == BLOCK_WOOD_OYAMEL ||
                       type == BLOCK_WOOD_OCOTE ||
                       type == BLOCK_WOOD_OCOTE_DENTRO)) {
        return SURVIVAL_WOOD_BREAK_TIME;
    }

    // Piedra, pasto, minerales y raices: diez minutos a mano.
    if (isSurvival && esBloqueDuroASurvival(type)) {
        return SURVIVAL_HARD_BREAK_TIME;
    }

    return getBlockBreakTime(type);
}

inline bool shouldRenderFace(BlockType currentBlock, BlockType neighborBlock) {
    // Siempre renderizar si el vecino es aire
    if (neighborBlock == BLOCK_AIR) return true;

    // Un sprite en cruz no ocupa el volumen del voxel, así que NUNCA tapa la
    // cara del bloque contiguo: hay que dibujarla igual que si hubiera aire.
    // Sin esto, un bloque de tierra con hierba al lado perdería esa cara y se
    // vería un agujero a través del terreno.
    if (isCrossSprite(neighborBlock)) return true;

    // El propio sprite no emite caras de cubo (lo gestiona el mesher aparte).
    if (isCrossSprite(currentBlock)) return false;

    // Agua: renderizar todas las caras excepto si el vecino también es agua.
    //
    // ⭐ Con niveles hay una excepcion: dos celdas de agua a DISTINTA altura
    // si necesitan la cara que las separa, o el escalon entre una celda llena
    // y una a medias se veria como un corte transparente al vacio.
    //
    // ⚠️ ESTA VERSION NO SABE QUE CARA LE PIDEN, y por eso el agua tenia
    // caras que faltaban y otras que se veian del reves. La buena es
    // `deberiaDibujarCaraAgua()`, justo debajo, que si recibe la direccion.
    // Esta se conserva porque la llaman rutas que no son el mesher del agua
    // (y alli el resultado por altura es inofensivo), pero para el agua la
    // respuesta correcta depende de si la cara mira arriba, abajo o al lado.
    if (esAguaCualquiera(currentBlock)) {
        if (!esAguaCualquiera(neighborBlock)) {
            // ⭐ CONTRA UN SOLIDO QUE LLENA SU VOXEL, EL AGUA NO DIBUJA NADA.
            //
            // Su cara quedaria DENTRO de la roca. Antes se emitia igual, y era
            // la mitad del efecto espejo: la cara del solido y la del agua
            // ocupaban el mismo plano, sin orden definido entre ellas, asi que
            // segun el angulo de camara ganaba una o la otra. Cuando ganaba el
            // agua se veia el interior del terreno a traves de ella.
            //
            // La cara la dibuja el solido y solo el solido (ver la regla
            // simetrica unas lineas mas abajo).
            if (llenaSuVoxelFrenteALiquido(neighborBlock)) return false;
            return true;
        }
        return Compuesto::Agua::alturaVisual(currentBlock) !=
               Compuesto::Agua::alturaVisual(neighborBlock);
    }

    // ========================================================================
    // ⭐⭐ EL AGUA NO ES UNA VENTANA: TAPA LO QUE HAY DETRAS
    // ========================================================================
    // BUG REPORTADO: "el agua y sus niveles dejan ver otros bloques dentro,
    // como si fuera un espejo, y hay caras sin textura".
    //
    // LA CAUSA, y son DOS defectos que se suman en el mismo sitio.
    //
    // ------------------------------------------------------------------------
    // DEFECTO 1: la cara del bloque tapado por agua NO se emitia
    // ------------------------------------------------------------------------
    // Esta linea solo dibujaba la cara contra agua si el bloque era OPACO. Y
    // `isBlockOpaque` devuelve false para media docena de cosas que si ocupan
    // su voxel de cara a un liquido: los NIVELES PARCIALES (linea 3035), las
    // CELDAS MIXTAS pasan pero el maguey hueco, el aguamiel, la punta y
    // cualquier COMPUESTO no (3056). Todos esos caian al face culling de mas
    // abajo, donde la regla 3 (`isBlockOpaque(neighborBlock)`) tampoco los
    // salva porque el agua no es opaca... pero la regla 2
    // (`!isBlockOpaque(currentBlock) -> true`) si los dejaba pasar.
    //
    // Resultado: un lodo de casos donde la cara sumergida se emitia o no segun
    // por que rama cayera, y donde se emitia la emitian LAS DOS a la vez
    // (bloque y agua), dos superficies en el mismo plano peleando por el
    // z-buffer. Eso es el "espejo": segun el angulo gana una o la otra, y
    // cuando gana el agua se ve el interior del terreno.
    //
    // ------------------------------------------------------------------------
    // DEFECTO 2: el agua tapada por un solido tampoco se recortaba
    // ------------------------------------------------------------------------
    // El bloque de arriba (`esAguaCualquiera(currentBlock)`) devuelve `true`
    // contra CUALQUIER cosa que no sea agua -- incluida la piedra que la tapa
    // por completo. Una celda de agua enterrada emitia sus seis caras contra
    // roca maciza: geometria invisible que ademas se colaba por las rendijas
    // del z-fighting y pintaba agua DENTRO de la piedra.
    //
    // ------------------------------------------------------------------------
    // LA REGLA CORRECTA, y es simetrica
    // ------------------------------------------------------------------------
    // Entre un solido que llena su voxel y un liquido, la cara la dibuja UNO
    // SOLO de los dos: el SOLIDO. Es el que tiene textura buena, el que no es
    // transparente y el que define el contorno que el jugador ve. El agua no
    // dibuja nada contra el, porque su cara quedaria enterrada dentro de la
    // roca.
    //
    // `llenaSuVoxelFrenteALiquido` es la pregunta correcta, y NO es
    // `isBlockOpaque`: lo que importa aqui no es si deja pasar la luz, sino si
    // OCUPA EL VOLUMEN. Una celda mixta, un nivel lleno o un bloque de cristal
    // tapan el agua igual de bien aunque se vea a traves de ellos.
    if (esAguaCualquiera(neighborBlock) && llenaSuVoxelFrenteALiquido(currentBlock))
        return true;

    // ⭐ LAS CARAS TAPADAS NO SE DIBUJAN (face culling)
    //
    // La cara que separa dos bloques de tierra no se ve nunca, asi que
    // emitirla es trabajo tirado: memoria de vertices, tiempo de mallado y
    // pixeles dibujados para nada. Es la optimizacion clasica de un motor de
    // voxeles, y sin ella un bloque enterrado pasa de 0 caras a 6.
    //
    // (Hubo una epoca en que esto devolvia `true` sin mas y se dibujaba todo.
    // El comentario que lo explicaba sobrevivio al cambio y decia lo
    // contrario de lo que hace el codigo; queda corregido.)
    //
    // Las cuatro reglas, en orden:
    //   1. Dos bloques IGUALES no necesitan la cara entre ellos.
    //   2. Si YO no soy opaco (agua, hojas, cristal), mi cara se ve: va.
    //   3. Si mi VECINO es opaco, me tapa: fuera.
    //   4. En cualquier otro caso, se dibuja.
    if (currentBlock == neighborBlock) return false;

    // ========================================================================
    // ⭐ LA CARA ENTRE DOS HOJAS NO SE VE NUNCA, AUNQUE SEAN DE ESPECIES
    //    DISTINTAS
    // ========================================================================
    // MEDIDO: 733.000 caras con 46 chunks a la vista, o sea ~16.000 por chunk
    // cuando el terreno solo justifica 2.000-4.000. El frame estaba dominado
    // por `swap` (12 ms de 16): puro coste de pixel.
    //
    // De donde salia el exceso: la regla 1 tapa la cara entre dos hojas del
    // MISMO id, y la regla 2 deja pasar TODAS las demas porque una hoja no es
    // opaca. El interior de una copa esta lleno de fronteras entre ids
    // distintos que son follaje igual:
    //
    //     LEAVES_OCOTE  <->  LEAVES_OCOTE_RAMA          (la rama por dentro)
    //     LEAVES_OCOTE_CHINO <-> LEAVES_OCOTE_CHINO_RAMA
    //     y cualquier frontera entre dos especies con las copas tocandose
    //
    // Cada una de esas fronteras emitia DOS caras (una por lado) enterradas
    // dentro de la masa de follaje, donde no se ve nada: el ocote es la
    // especie que mas sufre, porque su copa son mechones de acicula y celdas
    // de hoja-con-rama alternadas.
    //
    // ⚠️ POR QUE NO BASTABA CON HACER LAS HOJAS OPACAS. Porque entonces
    // taparian tambien las caras del TRONCO y del cielo detras de la copa, y
    // una copa se veria como un cubo macizo. La hoja tiene que seguir siendo
    // transparente para todo lo demas -- solo deja de dibujar la cara que da
    // contra OTRA HOJA, que es la unica que es imposible de ver.
    //
    // Es la misma logica que la regla 1, solo que la identidad se compara por
    // FAMILIA (esHojaDeArbol) en vez de por id exacto.
    if (esHojaDeArbol(currentBlock) && esHojaDeArbol(neighborBlock))
        return false;

    // ========================================================================
    // ⭐⭐ DOS BLOQUES QUE LLENAN SU VOXEL NO NECESITAN LA CARA ENTRE ELLOS
    // ========================================================================
    // Las reglas 2 y 3 preguntan por `isBlockOpaque`, que responde "¿deja pasar
    // la luz?". Para decidir si una cara SE VE, la pregunta correcta es otra:
    // "¿hay algo macizo pegado al otro lado?".
    //
    // La diferencia no es teorica. Estos llenan su celda de suelo a techo pero
    // NO son `isBlockOpaque`:
    //
    //   CELDA MIXTA    dos capas de material, llena por definicion
    //   NIVEL LLENO    un 8/8 es un cubo; solo los 1..7 dejan hueco
    //   CRISTAL        se ve a traves, pero ocupa el voxel entero
    //
    // Con la regla vieja, la frontera entre dos de ellos --o entre uno de ellos
    // y un bloque normal-- emitia LAS DOS caras, enterradas una contra otra. No
    // se ven nunca (no hay hueco por donde mirar) pero se mallan, se suben a la
    // GPU y se sombrean.
    //
    // `llenaSuVoxelFrenteALiquido` ya responde exactamente eso --"¿ocupa el
    // volumen?"-- y se escribio para el agua. Aqui sirve igual: si mi vecino
    // llena su celda, me tapa, sea opaco o no.
    //
    // ⚠️ LO QUE NO CAMBIA, Y ES LO QUE PROTEGE EL RESTO DEL JUEGO.
    //
    // La funcion devuelve FALSE para todo lo que no llena su voxel: hojas,
    // hierba, flores, niveles parciales, plantas compuestas, nopal, raices,
    // ramas y guijarros. Para ellos la cara se sigue emitiendo igual que antes,
    // asi que no se cierra ni una copa ni se tapa un maguey.
    //
    // Y la regla 2 se mantiene por delante: si YO no lleno mi voxel, mi cara se
    // ve pase lo que pase (es el borde de una planta contra lo que sea).
    if (!llenaSuVoxelFrenteALiquido(currentBlock)) return true;
    if (llenaSuVoxelFrenteALiquido(neighborBlock)) return false;
    return true;
}

// ============================================================================
// ⭐⭐ QUE CARAS DEL AGUA SE DIBUJAN, SABIENDO CUAL ES CADA UNA
// ============================================================================
// BUG REPORTADO: "los niveles y bloques de agua, al verlos de frente o desde
// cualquier angulo, se ve a traves de ellos o desaparecen algunas caras".
//
// LA CAUSA. `shouldRenderFace` recibe SOLO los dos bloques: no sabe si le
// estan preguntando por la cara de arriba, la de abajo o un lateral. Para
// todo lo demas da igual --dos piedras no necesitan la cara entre ellas, mire
// donde mire-- pero el agua con niveles NO es simetrica: ocupa la parte baja
// del cubo y deja aire encima. La respuesta correcta depende de la direccion,
// y la version ciega se equivocaba en las tres a la vez:
//
//   ARRIBA. Con dos celdas del MISMO nivel devolvia false, asi que la
//   superficie de un mar plano no se dibujaba en ningun sitio... salvo que la
//   celda de encima fuese aire, donde el primer `if` ya devolvia true. El
//   resultado era una superficie que aparecia y desaparecia segun el vecino.
//
//   ABAJO. Una celda de agua sobre otra MENOS llena devolvia true --alturas
//   distintas-- y dibujaba un suelo de agua flotando DENTRO de la de abajo,
//   visible a traves de ella.
//
//   LADOS. Es el caso que se ve peor. Entre una celda llena y una a medias hay
//   un escalon de pared mojada que SI hay que dibujar; pero la version ciega
//   comparaba la altura sin mirar CUAL de las dos es mas alta, asi que las DOS
//   celdas emitian esa pared, una dentro de la otra. Dos caras en el mismo
//   plano con transparencia y sin orden definido: z-fighting, y el agua se ve
//   "a traves" segun el angulo. Eso es exactamente el sintoma reportado.
//
// LA REGLA, en una linea por caso:
//
//   ARRIBA  se dibuja si encima no hay agua que continue el volumen. Una
//           celda llena bajo otra llena no tiene superficie: es agua interior.
//   ABAJO   NUNCA contra otra agua. El fondo de una celda apoyada sobre agua
//           no existe; solo se ve el del fondo del todo, contra el terreno.
//   LADOS   solo la celda MAS ALTA dibuja el escalon, y solo la parte que
//           sobresale. La mas baja no dibuja nada: su pared esta sumergida.
//
// El `dy` distingue las tres: +1 arriba, -1 abajo, 0 lateral.
inline bool deberiaDibujarCaraAgua(BlockType agua, BlockType vecino, int dy) {
    // Contra cualquier cosa que no sea agua manda la regla de siempre.
    if (!esAguaCualquiera(vecino)) return shouldRenderFace(agua, vecino);

    const float hPropia = Compuesto::Agua::alturaVisual(agua);
    const float hVecina = Compuesto::Agua::alturaVisual(vecino);

    // --- ARRIBA ---
    // Solo hay superficie si esta celda esta llena y la de encima tambien
    // tiene agua: entonces el volumen continua y no hay lamina que pintar.
    // Si esta celda NO esta llena, su superficie queda por debajo del techo
    // del cubo y hay que dibujarla aunque arriba haya agua (puede ser una
    // celda de agua cayendo, que no llena su cubo).
    if (dy > 0) {
        constexpr float LLENA = 1.0f;
        return hPropia < LLENA;
    }

    // --- ABAJO ---
    // Contra otra agua no hay fondo que dibujar: seria una tapa metida dentro
    // del volumen de la celda inferior, visible a traves de ella.
    if (dy < 0) return false;

    // --- LATERALES ---
    // El escalon lo dibuja SOLO la celda mas alta, y solo si de verdad
    // sobresale. Con la desigualdad estricta, dos celdas iguales no emiten
    // nada (no hay pared entre dos aguas al mismo nivel) y de un par desigual
    // emite una sola: la alta. Sin esto las dos dibujaban la misma pared y
    // peleaban por el mismo plano.
    return hPropia > hVecina;
}

// ============================================================================
// MODERN RENDERING - VBO/VAO System
// ============================================================================

struct Vertex {
    float x, y, z;       // Position
    float r, g, b;       // Color
    float u, v;          // Texture coords

    Vertex(float x, float y, float z, float r, float g, float b, float u, float v)
        : x(x), y(y), z(z), r(r), g(g), b(b), u(u), v(v) {}
};

// ============================================================================
// FRUSTUM CULLING - Solo renderizar chunks en vista
// ============================================================================

struct Frustum {
    float planes[6][4];  // 6 planes: left, right, bottom, top, near, far

    void extractFromMatrix(const float* viewProj) {
        // Extract frustum planes from view-projection matrix
        // Left plane
        planes[0][0] = viewProj[3] + viewProj[0];
        planes[0][1] = viewProj[7] + viewProj[4];
        planes[0][2] = viewProj[11] + viewProj[8];
        planes[0][3] = viewProj[15] + viewProj[12];

        // Right plane
        planes[1][0] = viewProj[3] - viewProj[0];
        planes[1][1] = viewProj[7] - viewProj[4];
        planes[1][2] = viewProj[11] - viewProj[8];
        planes[1][3] = viewProj[15] - viewProj[12];

        // Bottom plane
        planes[2][0] = viewProj[3] + viewProj[1];
        planes[2][1] = viewProj[7] + viewProj[5];
        planes[2][2] = viewProj[11] + viewProj[9];
        planes[2][3] = viewProj[15] + viewProj[13];

        // Top plane
        planes[3][0] = viewProj[3] - viewProj[1];
        planes[3][1] = viewProj[7] - viewProj[5];
        planes[3][2] = viewProj[11] - viewProj[9];
        planes[3][3] = viewProj[15] - viewProj[13];

        // Near plane
        planes[4][0] = viewProj[3] + viewProj[2];
        planes[4][1] = viewProj[7] + viewProj[6];
        planes[4][2] = viewProj[11] + viewProj[10];
        planes[4][3] = viewProj[15] + viewProj[14];

        // Far plane
        planes[5][0] = viewProj[3] - viewProj[2];
        planes[5][1] = viewProj[7] - viewProj[6];
        planes[5][2] = viewProj[11] - viewProj[10];
        planes[5][3] = viewProj[15] - viewProj[14];

        // Normalize planes
        for (int i = 0; i < 6; i++) {
            float length = sqrtf(planes[i][0] * planes[i][0] +
                                planes[i][1] * planes[i][1] +
                                planes[i][2] * planes[i][2]);
            planes[i][0] /= length;
            planes[i][1] /= length;
            planes[i][2] /= length;
            planes[i][3] /= length;
        }
    }

    // `alturaMundo` es CHUNK_HEIGHT. Va por parametro y no como constante
    // porque esta clase se define ANTES que las medidas del chunk en este
    // archivo -- que es justo lo que llevo a escribir el numero a mano dos
    // veces, y a que las dos se quedaran viejas.
    bool isChunkVisible(float chunkX, float chunkY, float chunkZ, float chunkSize,
                        float alturaMundo) {
        // AABB (Axis-Aligned Bounding Box) test
        float minX = chunkX;
        float minY = chunkY;
        float minZ = chunkZ;
        float maxX = chunkX + chunkSize;
        // La caja tiene que medir lo que mide el chunk DE VERDAD.
        // Estaba en 256 cuando CHUNK_HEIGHT vale 128: la caja salia del
        // doble de alta, se salia por arriba del frustum y varios chunks
        // fuera de pantalla pasaban el test y se dibujaban igual.
        // ⚠️ SE DERIVA DE LA ALTURA REAL, NO ES UN LITERAL.
        //
        // El comentario de arriba cuenta la historia: estaba en 256 cuando la
        // altura era 128, y la caja del doble de alta dejaba pasar chunks que
        // no se veian. Se corrigio poniendo 128... otro literal, que al subir
        // la altura a 512 produce el fallo CONTRARIO y peor: la caja se queda
        // CORTA, asi que un chunk cuya parte visible este por encima de 128
        // --una montana, o cualquier cosa mirada desde el aire-- se descarta
        // por frustum y DESAPARECE de la pantalla.
        //
        // `alturaMundo` es el parametro que el llamante rellena con
        // CHUNK_HEIGHT, asi que el numero no puede volver a quedarse viejo.
        float maxY = chunkY + alturaMundo;
        float maxZ = chunkZ + chunkSize;

        for (int i = 0; i < 6; i++) {
            float px = (planes[i][0] > 0) ? maxX : minX;
            float py = (planes[i][1] > 0) ? maxY : minY;
            float pz = (planes[i][2] > 0) ? maxZ : minZ;

            float dot = planes[i][0] * px + planes[i][1] * py +
                       planes[i][2] * pz + planes[i][3];

            if (dot < 0) return false;  // Outside frustum
        }

        return true;
    }
};

// ============================================================================
// SISTEMA DE AUDIO (Sonidos del juego)
// ============================================================================

class SoundManager {
private:
    std::string soundPath;
    std::map<std::string, std::string> soundFiles;
    // Si el archivo de cada sonido existe. Se mira una vez, no en cada uso.
    std::map<std::string, bool> existe;
    float masterVolume;
    bool enabled;

    // Timers para evitar spam de sonidos
    double lastFootstepTime;
    double lastBreakTime;
    double lastPlaceTime;

public:
    SoundManager(const std::string& path = "")
        : soundPath(path.empty() ? gamePath("sounds/") : path), masterVolume(0.5f), enabled(true),
          lastFootstepTime(0), lastBreakTime(0), lastPlaceTime(0) {

        // ⭐ MEJORADO: Registrar archivos de sonido completos
        soundFiles["footstep_grass"] = soundPath + "footstep_grass.wav";
        soundFiles["footstep_stone"] = soundPath + "footstep_stone.wav";
        soundFiles["footstep_wood"] = soundPath + "footstep_wood.wav";
        soundFiles["footstep_sand"] = soundPath + "footstep_sand.wav";
        soundFiles["footstep_gravel"] = soundPath + "footstep_gravel.wav";
        soundFiles["footstep_leaves"] = soundPath + "footstep_leaves.wav";

        soundFiles["break_stone"] = soundPath + "break_stone.wav";
        soundFiles["break_grass"] = soundPath + "break_grass.wav";
        soundFiles["break_wood"] = soundPath + "break_wood.wav";
        soundFiles["break_sand"] = soundPath + "break_sand.wav";
        soundFiles["break_gravel"] = soundPath + "break_gravel.wav";
        soundFiles["break_leaves"] = soundPath + "break_leaves.wav";
        soundFiles["break_ore"] = soundPath + "break_ore.wav";

        soundFiles["breaking_loop"] = soundPath + "breaking_loop.wav"; // ⭐ Sonido continuo
        soundFiles["place_block"] = soundPath + "place_block.wav";
        soundFiles["menu_click"] = soundPath + "menu_click.wav";
        soundFiles["jump"] = soundPath + "jump.wav";
        soundFiles["land"] = soundPath + "land.wav";
        soundFiles["splash"] = soundPath + "splash.wav";
    }

    // Reproducir sonido de forma asíncrona
    void playSound(const std::string& soundName, bool async = true) {
        if (!enabled) return;

        // ====================================================================
        // ⭐ EL CONGELON AL COLOCAR BLOQUES ERA ESTO
        // ====================================================================
        // Aqui se abria el .wav con un ifstream en CADA llamada, y si no
        // existia se tocaba `Beep(440, 50)` como respaldo. Beep es SINCRONO:
        // no vuelve hasta que acaba el pitido. Y `place_block.wav` no existe
        // en el juego, asi que cada bloque colocado paraba el hilo principal
        // 50 ms -- seis frames a 120 FPS --, ademas de una consulta al disco.
        //
        // Ahora la existencia se mira UNA vez, al primer uso de cada sonido,
        // y un sonido sin archivo simplemente no suena. Nada en este camino
        // puede bloquear el frame.
        auto it = soundFiles.find(soundName);
        if (it == soundFiles.end()) return;

        const std::string& filepath = it->second;

        auto ex = existe.find(soundName);
        if (ex == existe.end()) {
            std::error_code ec;
            ex = existe.emplace(soundName,
                                std::filesystem::exists(filepath, ec)).first;
        }
        if (!ex->second) return;

        // Reproducir sonido
        #ifdef _WIN32
        DWORD flags = SND_FILENAME;
        if (async) flags |= SND_ASYNC;
        else flags |= SND_SYNC;

        PlaySoundA(filepath.c_str(), NULL, flags);
        #endif
    }

    // ⭐ MEJORADO: Reproducir sonido de paso con más variedad
    void playFootstep(BlockType blockType, double currentTime) {
        // Throttle: solo un sonido cada 0.3 segundos
        if (currentTime - lastFootstepTime < 0.3) return;
        lastFootstepTime = currentTime;

        // ⭐ Seleccionar sonido según el tipo de bloque (mejorado)
        std::string soundName = "footstep_grass"; // Default

        // Piedra y minerales
        // (Los seis minerales de veta se listaban aqui: retirados. Su sitio en
        // los mundos guardados es BLOCK_STONE, que ya suena a piedra.)
        if (blockType == BLOCK_STONE || blockType == BLOCK_COBBLESTONE ||
            blockType == BLOCK_LIMESTONE || blockType == BLOCK_BRICKS) {
            soundName = "footstep_stone";
        }
        // Madera
        // (Cualquier tablon y cualquier tronco: antes solo cuatro especies.)
        else if (esTablon(blockType) || esTroncoDeArbol(blockType)) {
            soundName = "footstep_wood";
        }
        // Arena
        else if (blockType == BLOCK_SAND) {
            soundName = "footstep_sand";
        }
        // Grava (sonido único)
        else if (blockType == BLOCK_GRAVEL) {
            soundName = "footstep_gravel";
        }
        // Hojas (sonido único)
        else if (blockType == BLOCK_LEAVES) {
            soundName = "footstep_leaves";
        }
        // Tierra y pasto
        else if (blockType == BLOCK_DIRT || blockType == BLOCK_GRASS) {
            soundName = "footstep_grass";
        }

        playSound(soundName, true);
    }

    // Reproducir sonido de colocar bloque (con throttling)
    void playPlaceBlock(double currentTime) {
        // Throttle: solo un sonido cada 0.1 segundos
        if (currentTime - lastPlaceTime < 0.1) return;
        lastPlaceTime = currentTime;

        playSound("place_block", true);
    }

    // Reproducir sonido de salto
    void playJump() {
        playSound("jump", true);
    }

    // Reproducir sonido de aterrizaje
    void playLand() {
        playSound("land", true);
    }

    // Reproducir sonido de menú/click
    void playMenuClick() {
        playSound("menu_click", true);
    }

    // Control de volumen (0.0 a 1.0)
    void setVolume(float volume) {
        masterVolume = fmaxf(0.0f, fminf(1.0f, volume));
    }

    // Habilitar/deshabilitar sonidos
    void setEnabled(bool enable) {
        enabled = enable;
    }

    bool isEnabled() const {
        return enabled;
    }
};

// Instancia global del SoundManager
inline SoundManager* g_soundManager = nullptr;

// ============================================================================
// SISTEMA DE GENERACIÓN PROCEDURAL AAA - NUEVO
// ============================================================================
// Pipeline completo: NoiseSystem -> ClimateGenerator -> BiomeGenerator ->
// TerrainGenerator (+ Mountain/Ocean/Beach/Decoration) -> CaveGenerator ->
// ChunkGenerator -> WorldGeneratorAAA
#include "terrain/WorldGeneratorAAA.h"

// ============================================================================
// FAUNA — PECARI DE COLLAR (Dicotyles tajacu)
// ============================================================================
// El primer animal del motor. Cuatro capas, todas header-only y todas
// testeables sin arrancar OpenGL:
//
//   PecariSpawn.h       donde viven las manadas (Poisson determinista)
//   PecariRepoblacion.h grupos de rescate al recargar chunks
//   PecariEntidad.h     estado, movimiento en manada y cuerpo 3D
//   PecariMundo.h       el registro que lo une todo
//
// Los datos biologicos salen de AI simulator/Mamiferos/Pecaris/, con cada numero
// marcado MEDIDO / DERIVADO / INFERIDO / ESTIMADO.
#include "fauna/PecariMundo.h"
#include "fauna/Colibri.h"          // el colibri: la primera criatura que vuela (generador + IA)
#include "fauna/ColibriGargantaRubi.h" // PEDIDO 2026-12-15: el garganta rubi, una fila de la tabla de especies
#include "fauna/ColibriPicoAncho.h"    // PEDIDO 2026-12-16: el pico ancho norteno, otra fila de la tabla
#include "fauna/ColibriBerilo.h"       // PEDIDO 2026-12-16: el berilo, otra fila de la tabla de especies
#include "fauna/ColibriAnim.h"         // PEDIDO 2026-12-17: animaciones y sonidos de los colibries
#include "fauna/ColibriCarga.h"        // 2026-12-22 (FPS): su carga, en un hilo de fondo (sin tiron al aparecer)

// ============================================================================
// PerlinNoise (LEGACY)
// ============================================================================
// Se conserva porque RidgedNoise (línea ~774) mantiene una referencia a él.
// El terreno real ya NO lo usa: lo genera TerrainGen::WorldGeneratorAAA.
//
// NOTA: la cabecera de esta clase se había perdido en una edición previa,
// dejando el cuerpo huérfano y rompiendo la compilación de todo el archivo
// (el parser perdía el tipo Chunk y cascadeaban >100 errores).
class PerlinNoise {
private:
    std::vector<int> p;

    float fade(float t) const {
        return t * t * t * (t * (t * 6 - 15) + 10);
    }

    float lerp(float t, float a, float b) const {
        return a + t * (b - a);
    }

    float grad(int hash, float x, float y, float z) const {
        int h = hash & 15;
        float u = h < 8 ? x : y;
        float v = h < 4 ? y : h == 12 || h == 14 ? x : z;
        return ((h & 1) == 0 ? u : -u) + ((h & 2) == 0 ? v : -v);
    }

public:
    PerlinNoise(unsigned int seed) {
        p.resize(256);
        for (int i = 0; i < 256; i++) p[i] = i;

        // ⭐ RNG LOCAL, NO srand()/rand() GLOBAL
        // (integrado desde Voxel-Genesis, fase 5e)
        //
        // Antes se barajaba con srand(seed)/rand(), lo que tenía tres efectos
        // colaterales graves:
        //   1. Reseteaba el RNG de TODO el proceso a un estado constante. El
        //      sistema de partículas usa rand() en 21 sitios, así que sus
        //      efectos se volvían repetitivos cada vez que se generaba terreno.
        //   2. Impedía generar chunks en worker threads: rand() no es
        //      thread-safe y el estado global sería una carrera de datos.
        //   3. Hacía la generación dependiente del orden de las llamadas.
        //
        // Un LCG local produce la misma calidad de barajado sin tocar el
        // estado global. La salida del terreno no cambia de forma perceptible
        // porque sigue siendo una permutación determinista de la semilla.
        uint32_t rng = seed ? seed : 1u;
        auto nextRand = [&rng]() -> uint32_t {
            rng = rng * 1664525u + 1013904223u;
            return rng >> 16;
        };

        for (int i = 255; i > 0; i--) {
            int j = (int)(nextRand() % (uint32_t)(i + 1));
            std::swap(p[i], p[j]);
        }

        p.insert(p.end(), p.begin(), p.end());
    }

    float noise(float x, float y, float z) const {
        int X = (int)floor(x) & 255;
        int Y = (int)floor(y) & 255;
        int Z = (int)floor(z) & 255;

        x -= floor(x);
        y -= floor(y);
        z -= floor(z);

        float u = fade(x);
        float v = fade(y);
        float w = fade(z);

        int A = p[X] + Y, AA = p[A] + Z, AB = p[A + 1] + Z;
        int B = p[X + 1] + Y, BA = p[B] + Z, BB = p[B + 1] + Z;

        return lerp(w, lerp(v, lerp(u, grad(p[AA], x, y, z), 
                                        grad(p[BA], x - 1, y, z)),
                              lerp(u, grad(p[AB], x, y - 1, z), 
                                      grad(p[BB], x - 1, y - 1, z))),
                       lerp(v, lerp(u, grad(p[AA + 1], x, y, z - 1), 
                                       grad(p[BA + 1], x - 1, y, z - 1)),
                              lerp(u, grad(p[AB + 1], x, y - 1, z - 1),
                                      grad(p[BB + 1], x - 1, y - 1, z - 1))));
    }

    float octaveNoise(float x, float y, float z, int octaves) const {
        float total = 0;
        float frequency = 1;
        float amplitude = 1;
        float maxValue = 0;

        for (int i = 0; i < octaves; i++) {
            total += noise(x * frequency, y * frequency, z * frequency) * amplitude;
            maxValue += amplitude;
            amplitude *= 0.5f;
            frequency *= 2.0f;
        }

        return total / maxValue;
    }
};

// ============================================================================
// ADVANCED NOISE SYSTEMS - Next-Gen Terrain Generation
// ============================================================================

// Worley Noise (Cellular/Voronoi) - Para continentes y estructuras celulares
class WorleyNoise {
private:
    unsigned int seed;

    // Hash function for cell points
    Vec3 hash3D(int x, int y, int z) const {
        unsigned int n = seed + x * 374761393 + y * 668265263 + z * 1274126177;
        n = (n ^ (n >> 13)) * 1274126177;
        n = n ^ (n >> 16);

        float fx = float(n & 0xFFFF) / 65536.0f;
        n = (n * 1103515245 + 12345);
        float fy = float(n & 0xFFFF) / 65536.0f;
        n = (n * 1103515245 + 12345);
        float fz = float(n & 0xFFFF) / 65536.0f;

        return Vec3(fx, fy, fz);
    }

public:
    WorleyNoise(unsigned int s) : seed(s) {}

    float noise(float x, float y, float z) const {
        int xi = (int)floor(x);
        int yi = (int)floor(y);
        int zi = (int)floor(z);

        float minDist = 10000.0f;

        // Check 3x3x3 neighboring cells
        for (int xo = -1; xo <= 1; xo++) {
            for (int yo = -1; yo <= 1; yo++) {
                for (int zo = -1; zo <= 1; zo++) {
                    Vec3 cellPoint = hash3D(xi + xo, yi + yo, zi + zo);
                    Vec3 cellPos = Vec3(xi + xo + cellPoint.x, yi + yo + cellPoint.y, zi + zo + cellPoint.z);
                    Vec3 diff = cellPos - Vec3(x, y, z);
                    float dist = sqrtf(diff.x * diff.x + diff.y * diff.y + diff.z * diff.z);

                    if (dist < minDist) {
                        minDist = dist;
                    }
                }
            }
        }

        return minDist;
    }

    float octaveNoise(float x, float y, float z, int octaves) const {
        float total = 0;
        float frequency = 1;
        float amplitude = 1;
        float maxValue = 0;

        for (int i = 0; i < octaves; i++) {
            total += noise(x * frequency, y * frequency, z * frequency) * amplitude;
            maxValue += amplitude;
            amplitude *= 0.5f;
            frequency *= 2.0f;
        }

        return total / maxValue;
    }
};

// Ridged Noise - Para montañas realistas con crestas afiladas
class RidgedNoise {
private:
    PerlinNoise& baseNoise;

public:
    RidgedNoise(PerlinNoise& noise) : baseNoise(noise) {}

    float noise(float x, float y, float z) const {
        // Ridged: 1.0 - abs(noise) crea crestas afiladas
        float n = baseNoise.noise(x, y, z);
        return 1.0f - fabsf(n);
    }

    float octaveNoise(float x, float y, float z, int octaves, float lacunarity = 2.0f, float gain = 0.5f) const {
        float total = 0;
        float frequency = 1;
        float amplitude = 1;
        float maxValue = 0;

        for (int i = 0; i < octaves; i++) {
            float n = noise(x * frequency, y * frequency, z * frequency);
            // Each octave is squared for sharper ridges
            n = n * n;
            total += n * amplitude;

            maxValue += amplitude;
            amplitude *= gain;
            frequency *= lacunarity;
        }

        return total / maxValue;
    }
};

// ============================================================================
// NEXT-GEN TERRAIN GENERATOR - Hierarchical Layer System
// ============================================================================

struct BiomeData {
    float temperature;      // -1 to 1
    float humidity;         // 0 to 1
    float continentalness;  // 0 to 1
    float erosion;          // 0 to 1
    float peaks;            // 0 to 1
    int biomeType;          // Enum del bioma final
};

enum BiomeType {
    BIOME_OCEAN_DEEP,
    BIOME_OCEAN,
    BIOME_BEACH,
    BIOME_RIVER,
    BIOME_LAKE,
    BIOME_PLAINS,
    BIOME_FOREST,
    BIOME_DENSE_FOREST,
    BIOME_HILLS,
    BIOME_MOUNTAINS,
    BIOME_MOUNTAINS_PEAKS,
    BIOME_DESERT,
    BIOME_SAVANNA,
    BIOME_TAIGA,
    BIOME_TUNDRA,
    BIOME_SWAMP
};

/* GENERADOR DE TERRENO ANTIGUO - DESACTIVADO
class NextGenTerrainGenerator {
private:
    PerlinNoise perlin;
    WorleyNoise worley;
    RidgedNoise ridged;
    unsigned int worldSeed;

public:
    NextGenTerrainGenerator(unsigned int seed)
        : perlin(seed), worley(seed), ridged(perlin), worldSeed(seed) {}

    // ========================================================================
    // LAYER 1: CONTINENTAL GENERATION (Worley + Perlin Hybrid)
    // ========================================================================
    float getContinentalness(float x, float z) const {
        // Worley noise creates natural continent-like structures
        float worleyValue = worley.octaveNoise(x * 0.0003f, 0, z * 0.0003f, 3);
        // Perlin adds variation
        float perlinValue = perlin.octaveNoise(x * 0.0005f, 0, z * 0.0005f, 4);

        // Hybrid: 70% Worley (continents) + 30% Perlin (variation)
        float continental = worleyValue * 0.7f + (perlinValue + 1.0f) * 0.5f * 0.3f;

        // Normalize to 0-1
        return fmaxf(0.0f, fminf(1.0f, continental));
    }

    // ========================================================================
    // LAYER 2: TEMPERATURE MAP
    // ========================================================================
    float getTemperature(float x, float z, float y) const {
        // Base temperature from climate noise
        float climateNoise = perlin.octaveNoise(x * 0.001f, 300, z * 0.001f, 3);

        // Altitude affects temperature (higher = colder)
        float altitudeFactor = -y * 0.004f;

        // Latitude simulation (distance from equator)
        float latitudeFactor = sinf(z * 0.00015f) * 0.5f;

        float temperature = latitudeFactor + altitudeFactor + climateNoise * 0.3f;

        return fmaxf(-1.0f, fminf(1.0f, temperature));
    }

    // ========================================================================
    // LAYER 3: HUMIDITY MAP
    // ========================================================================
    float getHumidity(float x, float z, float continentalness) const {
        // Base humidity from weather patterns
        float humidityNoise = perlin.octaveNoise(x * 0.002f, 400, z * 0.002f, 3);
        humidityNoise = (humidityNoise + 1.0f) * 0.5f; // 0-1

        // Coastal areas are more humid
        float coastalEffect = 1.0f - continentalness;
        coastalEffect = coastalEffect * coastalEffect; // Quadratic falloff

        float humidity = humidityNoise * 0.7f + coastalEffect * 0.3f;

        return fmaxf(0.0f, fminf(1.0f, humidity));
    }

    // ========================================================================
    // LAYER 4: EROSION MAP
    // ========================================================================
    float getErosion(float x, float z) const {
        float erosionNoise = perlin.octaveNoise(x * 0.003f, 100, z * 0.003f, 4);
        return (erosionNoise + 1.0f) * 0.5f; // Normalize to 0-1
    }

    // ========================================================================
    // LAYER 5: PEAKS AND VALLEYS (Ridged Noise)
    // ========================================================================
    float getPeaksAndValleys(float x, float z) const {
        // Ridged noise creates sharp mountain ridges
        return ridged.octaveNoise(x * 0.008f, 200, z * 0.008f, 5, 2.2f, 0.55f);
    }

    // ========================================================================
    // LAYER 6: BIOME DETERMINATION
    // ========================================================================
    BiomeData getBiomeData(float x, float z, float y) const {
        BiomeData data;

        data.continentalness = getContinentalness(x, z);
        data.temperature = getTemperature(x, z, y);
        data.humidity = getHumidity(x, z, data.continentalness);
        data.erosion = getErosion(x, z);
        data.peaks = getPeaksAndValleys(x, z);

        // Determine final biome type
        // ⭐ AJUSTADO: Océanos y planicies más comunes, desiertos raros, PLAYAS MUY COMUNES
        if (data.continentalness < 0.3f) {
            data.biomeType = data.continentalness < 0.15f ? BIOME_OCEAN_DEEP : BIOME_OCEAN;
        }
        else if (data.continentalness < 0.45f) {  // ⭐ Aumentado de 0.38 a 0.45 (playas casi 2x más comunes)
            data.biomeType = BIOME_BEACH;
        }
        else if (data.peaks > 0.65f && data.continentalness > 0.55f) {
            data.biomeType = data.peaks > 0.8f ? BIOME_MOUNTAINS_PEAKS : BIOME_MOUNTAINS;
        }
        else if (data.erosion > 0.5f && data.erosion < 0.75f) {
            data.biomeType = BIOME_HILLS;
        }
        else {
            // Temperature + Humidity based biomes
            // DESIERTOS MUY RAROS: Requieren temperatura MUY alta (>0.75) Y humedad MUY baja (<0.15)
            if (data.temperature > 0.75f && data.humidity < 0.15f) {
                data.biomeType = BIOME_DESERT;
            }
            // Savanna solo con temperatura muy alta
            else if (data.temperature > 0.6f && data.humidity < 0.4f) {
                data.biomeType = BIOME_SAVANNA;
            }
            else if (data.temperature < -0.3f) {
                data.biomeType = data.humidity < 0.4f ? BIOME_TUNDRA : BIOME_TAIGA;
            }
            else {
                // BOSQUES Y PLANICIES MÁS COMUNES
                if (data.humidity > 0.65f) {
                    data.biomeType = BIOME_DENSE_FOREST; // Bosque denso
                } else if (data.humidity > 0.35f) { // Reducido de 0.45 a 0.35
                    data.biomeType = BIOME_FOREST; // Bosque normal (más común)
                } else {
                    data.biomeType = BIOME_PLAINS; // Planicies (más comunes)
                }
            }
        }

        return data;
    }

    // ========================================================================
    // LAYER 6.5: BIOME BLENDING (ELIMINA CORTES ENTRE BIOMAS)
    // ========================================================================
    // ⭐⭐⭐ NUEVA FUNCIÓN: Calcula qué tan cerca estamos de un borde de bioma
    float getBiomeBlendFactor(float value, float threshold, float blendRadius) const {
        float distance = fabsf(value - threshold);
        if (distance >= blendRadius) return 0.0f; // Lejos del borde, sin blend

        // Cerca del borde, calcular factor de blend (0-1)
        float blend = 1.0f - (distance / blendRadius);

        // Smoothstep para transición ultra-suave
        blend = blend * blend * (3.0f - 2.0f * blend);

        return blend;
    }

    // ========================================================================
    // LAYER 6.6: BIOME CATEGORIZATION SYSTEM
    // ========================================================================
    enum BiomeCategory {
        CATEGORY_AQUATIC,      // Océanos, ríos, lagos
        CATEGORY_BEACH,        // Playas (zona de transición)
        CATEGORY_LOWLAND,      // Llanuras, bosques, sabanas
        CATEGORY_HIGHLAND,     // Colinas
        CATEGORY_MOUNTAIN,     // Montañas
        CATEGORY_COLD,         // Tundra, taiga (biomas fríos)
        CATEGORY_HOT_DRY       // Desiertos
    };

    BiomeCategory getBiomeCategory(BiomeType type) const {
        switch (type) {
            case BIOME_OCEAN_DEEP:
            case BIOME_OCEAN:
                return CATEGORY_AQUATIC;

            case BIOME_BEACH:
            case BIOME_RIVER:
                return CATEGORY_BEACH;

            case BIOME_PLAINS:
            case BIOME_FOREST:
            case BIOME_DENSE_FOREST:
            case BIOME_SAVANNA:
            case BIOME_SWAMP:
                return CATEGORY_LOWLAND;

            case BIOME_HILLS:
                return CATEGORY_HIGHLAND;

            case BIOME_MOUNTAINS:
            case BIOME_MOUNTAINS_PEAKS:
                return CATEGORY_MOUNTAIN;

            case BIOME_TUNDRA:
            case BIOME_TAIGA:
                return CATEGORY_COLD;

            case BIOME_DESERT:
                return CATEGORY_HOT_DRY;

            default:
                return CATEGORY_LOWLAND;
        }
    }

    // ⭐⭐⭐ NUEVO: Determinar si dos biomas son compatibles
    bool areBiomesCompatible(BiomeType type1, BiomeType type2) const {
        BiomeCategory cat1 = getBiomeCategory(type1);
        BiomeCategory cat2 = getBiomeCategory(type2);

        // Mismo bioma = siempre compatible
        if (type1 == type2) return true;

        // Reglas de compatibilidad
        // Acuático solo compatible con playa o acuático
        if (cat1 == CATEGORY_AQUATIC && cat2 != CATEGORY_BEACH && cat2 != CATEGORY_AQUATIC) return false;
        if (cat2 == CATEGORY_AQUATIC && cat1 != CATEGORY_BEACH && cat1 != CATEGORY_AQUATIC) return false;

        // Playa es compatible con todo (zona de transición universal)
        if (cat1 == CATEGORY_BEACH || cat2 == CATEGORY_BEACH) return true;

        // Desierto y biomas fríos son incompatibles directamente
        if (cat1 == CATEGORY_HOT_DRY && cat2 == CATEGORY_COLD) return false;
        if (cat1 == CATEGORY_COLD && cat2 == CATEGORY_HOT_DRY) return false;

        // Todo lo demás es compatible (con transición suave)
        return true;
    }

    // ⭐⭐⭐ NUEVO: Calcular intensidad de blend según categorías
    float getBlendIntensity(BiomeType type1, BiomeType type2, int heightDiff) const {
        BiomeCategory cat1 = getBiomeCategory(type1);
        BiomeCategory cat2 = getBiomeCategory(type2);

        // Sin diferencia de altura = poco blend
        if (heightDiff < 3) return 0.05f;

        // Transiciones especiales que necesitan mucho blend
        // Montaña-Tierra: blend intenso
        if ((cat1 == CATEGORY_MOUNTAIN && cat2 == CATEGORY_LOWLAND) ||
            (cat2 == CATEGORY_MOUNTAIN && cat1 == CATEGORY_LOWLAND)) {
            return 0.35f; // 35% de influencia
        }

        // Montaña-Colina: blend medio
        if ((cat1 == CATEGORY_MOUNTAIN && cat2 == CATEGORY_HIGHLAND) ||
            (cat2 == CATEGORY_MOUNTAIN && cat1 == CATEGORY_HIGHLAND)) {
            return 0.25f;
        }

        // Colina-Tierra: blend medio-bajo
        if ((cat1 == CATEGORY_HIGHLAND && cat2 == CATEGORY_LOWLAND) ||
            (cat2 == CATEGORY_HIGHLAND && cat1 == CATEGORY_LOWLAND)) {
            return 0.20f;
        }

        // Acuático-Playa: blend suave
        if ((cat1 == CATEGORY_AQUATIC && cat2 == CATEGORY_BEACH) ||
            (cat2 == CATEGORY_AQUATIC && cat1 == CATEGORY_BEACH)) {
            return 0.15f;
        }

        // Por defecto: blend moderado según diferencia de altura
        if (heightDiff > 15) return 0.30f;
        if (heightDiff > 10) return 0.25f;
        if (heightDiff > 7) return 0.20f;
        return 0.15f;
    }

    // ========================================================================
    // LAYER 6.75: AUTOMATIC BIOME TRANSITION BLENDING (MEJORADO)
    // ========================================================================
    // ⭐⭐⭐ MEJORADO: Sistema automático con detección de compatibilidad
    int getBlendedTerrainHeight(float x, float z) const {
        // Muestrear punto central
        BiomeData centerBiome = getBiomeData(x, z, 64);
        int centerHeight = getTerrainHeightInternal(x, z, centerBiome);

        // ⭐ MEJORADO: Radio adaptativo según el bioma
        BiomeCategory centerCategory = getBiomeCategory((BiomeType)centerBiome.biomeType);
        float sampleRadius = 6.0f; // Base

        // Montañas necesitan más radio de muestreo para transiciones suaves
        if (centerCategory == CATEGORY_MOUNTAIN) {
            sampleRadius = 12.0f;
        } else if (centerCategory == CATEGORY_HIGHLAND) {
            sampleRadius = 8.0f;
        }

        // ⭐ MEJORADO: 8 direcciones en lugar de 4 para mejor detección
        const int SAMPLES = 8;
        const float angleStep = 6.28318f / SAMPLES; // 2*PI / 8

        float totalWeight = 1.0f; // Peso del centro
        float weightedHeight = (float)centerHeight;

        for (int i = 0; i < SAMPLES; i++) {
            float angle = angleStep * i;
            float sampleX = x + cosf(angle) * sampleRadius;
            float sampleZ = z + sinf(angle) * sampleRadius;

            BiomeData neighborBiome = getBiomeData(sampleX, sampleZ, 64);

            // Si el bioma vecino es diferente
            if (neighborBiome.biomeType != centerBiome.biomeType) {
                // Verificar compatibilidad
                if (!areBiomesCompatible((BiomeType)centerBiome.biomeType, (BiomeType)neighborBiome.biomeType)) {
                    // Biomas incompatibles: forzar blend intenso para prevenir colisión abrupta
                    int neighborHeight = getTerrainHeightInternal(sampleX, sampleZ, neighborBiome);
                    float forceBlend = 0.40f; // Blend muy intenso
                    weightedHeight += (float)neighborHeight * forceBlend;
                    totalWeight += forceBlend;
                } else {
                    // Biomas compatibles: blend normal basado en diferencia de altura
                    int neighborHeight = getTerrainHeightInternal(sampleX, sampleZ, neighborBiome);
                    int heightDiff = abs(neighborHeight - centerHeight);

                    if (heightDiff > 3) {
                        float blendIntensity = getBlendIntensity(
                            (BiomeType)centerBiome.biomeType,
                            (BiomeType)neighborBiome.biomeType,
                            heightDiff
                        );

                        weightedHeight += (float)neighborHeight * blendIntensity;
                        totalWeight += blendIntensity;
                    }
                }
            }
        }

        // Promedio ponderado
        int blendedHeight = (int)(weightedHeight / totalWeight);

        return blendedHeight;
    }

    // ========================================================================
    // LAYER 7: TERRAIN HEIGHT CALCULATION (Internal - sin blending)
    // ========================================================================
    int getTerrainHeightInternal(float x, float z, const BiomeData& biome) const {
        const int SEA_LEVEL = 64;
        int height = SEA_LEVEL;

        // ⭐ MEJORADO: Multi-scale detail noise con más capas para relieve natural
        float largeDetail = (perlin.octaveNoise(x * 0.006f, 700, z * 0.006f, 4) + 1.0f) * 0.5f;
        float mediumDetail = (perlin.octaveNoise(x * 0.012f, 800, z * 0.012f, 3) + 1.0f) * 0.5f;
        float fineDetail = (perlin.octaveNoise(x * 0.025f, 900, z * 0.025f, 2) + 1.0f) * 0.5f;

        // ⭐ NUEVO: Ultra-fine detail para variación de 1-2 bloques (más desorden natural)
        float ultraFineDetail = (perlin.octaveNoise(x * 0.08f, 950, z * 0.08f, 2) + 1.0f) * 0.5f;

        // ⭐ NUEVO: Micro-bumps para superficie irregular (realismo)
        float microBumps = (perlin.octaveNoise(x * 0.15f, 1000, z * 0.15f, 1) + 1.0f) * 0.5f;

        switch (biome.biomeType) {
            case BIOME_OCEAN_DEEP:
                {
                    height = (int)(biome.continentalness * 40) + 20;
                    // ⭐ MEJORADO: Fondo oceánico con trincheras y montañas submarinas
                    height += (int)((mediumDetail - 0.5f) * 10);
                    height += (int)((fineDetail - 0.5f) * 6);

                    // ⭐ NUEVO: Trincheras oceánicas profundas
                    float trenchNoise = perlin.octaveNoise(x * 0.015f, 1560, z * 0.015f, 3);
                    if (trenchNoise < 0.3f) {
                        height -= (int)((0.3f - trenchNoise) * 40); // Trincheras hasta -12 bloques
                    }

                    // ⭐ NUEVO: Montañas submarinas
                    float seamountNoise = perlin.octaveNoise(x * 0.02f, 1580, z * 0.02f, 3);
                    if (seamountNoise > 0.7f) {
                        height += (int)((seamountNoise - 0.7f) * 50); // Montañas hasta +15 bloques
                    }
                }
                break;

            case BIOME_OCEAN:
                {
                    height = (int)(biome.continentalness * 50) + 25;
                    // ⭐ MEJORADO: Océanos con más características del fondo marino
                    height += (int)((largeDetail - 0.5f) * 12);
                    height += (int)((mediumDetail - 0.5f) * 8);

                    // ⭐ NUEVO: Colinas submarinas
                    float underwaterHills = perlin.octaveNoise(x * 0.03f, 1600, z * 0.03f, 2);
                    if (underwaterHills > 0.6f) {
                        height += (int)((underwaterHills - 0.6f) * 25); // Colinas hasta +10 bloques
                    }

                    // ⭐ NUEVO: Depresiones en el fondo
                    float underwaterValleys = perlin.octaveNoise(x * 0.035f, 1620, z * 0.035f, 2);
                    if (underwaterValleys < 0.4f) {
                        height -= (int)((0.4f - underwaterValleys) * 20); // Depresiones hasta -8 bloques
                    }
                }
                break;

            case BIOME_BEACH:
                {
                    height = SEA_LEVEL + (int)((biome.continentalness - 0.3f) * 20);
                    // ⭐ MEJORADO: Playas con dunas costeras realistas
                    height += (int)((mediumDetail - 0.5f) * 5);
                    height += (int)((fineDetail - 0.5f) * 4);
                    height += (int)((ultraFineDetail - 0.5f) * 2);

                    // ⭐ NUEVO: Dunas costeras (beach dunes)
                    float beachDunes = perlin.octaveNoise(x * 0.04f, 1640, z * 0.04f, 2);
                    if (beachDunes > 0.6f) {
                        height += (int)((beachDunes - 0.6f) * 18); // Dunas hasta +7 bloques
                    }

                    // ⭐ NUEVO: Depresiones en playas (tidal pools area)
                    float tidalPools = perlin.octaveNoise(x * 0.06f, 1660, z * 0.06f, 1);
                    if (tidalPools < 0.35f && height > SEA_LEVEL) {
                        height -= (int)((0.35f - tidalPools) * 8); // Pequeñas depresiones hasta -2 bloques
                    }
                }
                break;

            case BIOME_MOUNTAINS_PEAKS:
            case BIOME_MOUNTAINS:
                {
                    // ⭐⭐⭐ MONTAÑAS IMPRESIONANTES - Altitudes seguras (hasta Y=200 max)
                    // Ridged mountains with sharp peaks and natural slopes
                    float peakIntensity = (biome.peaks - 0.65f) / 0.35f; // 0-1 normalized
                    peakIntensity = fmaxf(0.0f, fminf(1.0f, peakIntensity));

                    // Base height with smooth ramp (erosion creates slopes)
                    float slopeTransition = biome.erosion; // High erosion = more slopes
                    float baseHeight = peakIntensity * (1.0f - slopeTransition * 0.3f);

                    // ⭐ AJUSTADO: Base controlada (85-160 base para evitar exceder límites)
                    height = (int)(baseHeight * 75) + 85;

                    // ⭐ AJUSTADO: Multi-scale relief pronunciado pero seguro
                    height += (int)((largeDetail - 0.5f) * 28);  // Controlado
                    height += (int)((mediumDetail - 0.5f) * 18); // Controlado
                    height += (int)((fineDetail - 0.5f) * 12);   // Controlado
                    height += (int)((ultraFineDetail - 0.5f) * 5); // Controlado

                    // ⭐ AJUSTADO: Sharp peaks only in low-erosion areas (seguro)
                    if (biome.biomeType == BIOME_MOUNTAINS_PEAKS && biome.erosion < 0.4f) {
                        height += (int)(peakIntensity * 30); // ⭐ Picos altos pero seguros (hasta Y=200)

                        // ⭐ AJUSTADO: Picos pronunciados controlados
                        float sharpPeaks = perlin.octaveNoise(x * 0.03f, 1050, z * 0.03f, 3);
                        if (sharpPeaks > 0.55f) { // ⭐ Threshold más bajo (más común)
                            height += (int)((sharpPeaks - 0.55f) * 40); // Spikes hasta +18 bloques
                        }
                    }

                    // ⭐ MEJORADO: Acantilados suavizados en zonas de alta erosión (evita cortes abruptos)
                    if (biome.erosion > 0.6f) {
                        float cliffNoise = perlin.octaveNoise(x * 0.04f, 1100, z * 0.04f, 2);
                        // ⭐ Usar interpolación suave en lugar de threshold duro
                        if (cliffNoise > 0.6f) { // Threshold más bajo para transición suave
                            float cliffAmount = (cliffNoise - 0.6f) / 0.4f; // 0-1 ramp
                            height += (int)(cliffAmount * cliffAmount * 22); // Curva cuadrática suavizada
                        }
                    }
                }
                break;

            case BIOME_HILLS:
                {
                    height = (int)(biome.erosion * 45) + 58; // ⭐ Controlado: 58-103
                    // ⭐ MEJORADO: Colinas con relieve más natural y variado
                    height += (int)((largeDetail - 0.5f) * 20);  // Controlado
                    height += (int)((mediumDetail - 0.5f) * 14); // Controlado
                    height += (int)((fineDetail - 0.5f) * 9);    // Controlado
                    height += (int)((ultraFineDetail - 0.5f) * 3); // Controlado

                    // ⭐ MEJORADO: Crestas suavizadas (hilltop ridges) - transiciones graduales
                    float ridgeNoise = perlin.octaveNoise(x * 0.035f, 1500, z * 0.035f, 2);
                    if (ridgeNoise > 0.60f) { // Threshold más bajo
                        // Rampa suave en lugar de threshold duro
                        float ridgeAmount = (ridgeNoise - 0.60f) / 0.40f; // 0-1 gradient
                        ridgeAmount = fmaxf(0.0f, fminf(1.0f, ridgeAmount)); // Clamp
                        ridgeAmount = ridgeAmount * ridgeAmount; // Curva cuadrática
                        height += (int)(ridgeAmount * 24); // Crestas controladas
                    }

                    // ⭐ MEJORADO: Valles suavizados entre colinas
                    float valleyNoise = perlin.octaveNoise(x * 0.04f, 1520, z * 0.04f, 2);
                    if (valleyNoise < 0.40f) { // Threshold ajustado
                        // Rampa suave
                        float valleyAmount = (0.40f - valleyNoise) / 0.40f; // 0-1 gradient
                        valleyAmount = fmaxf(0.0f, fminf(1.0f, valleyAmount)); // Clamp
                        valleyAmount = valleyAmount * valleyAmount; // Curva cuadrática
                        height -= (int)(valleyAmount * 18); // Valles controlados
                    }

                    // ⭐ MEJORADO: Mesetas suavizadas en cimas
                    float mesaNoise = perlin.octaveNoise(x * 0.025f, 1540, z * 0.025f, 3);
                    if (mesaNoise > 0.65f) { // Threshold más bajo
                        // Rampa suave
                        float mesaAmount = (mesaNoise - 0.65f) / 0.35f; // 0-1 gradient
                        mesaAmount = fmaxf(0.0f, fminf(1.0f, mesaAmount)); // Clamp
                        mesaAmount = mesaAmount * mesaAmount; // Curva cuadrática
                        height += (int)(mesaAmount * 16); // Mesetas controladas
                    }
                }
                break;

            case BIOME_PLAINS:
                height = SEA_LEVEL + 4;
                // ⭐ MEJORADO: Planicies con ondulaciones suaves (no planas)
                height += (int)((largeDetail - 0.5f) * 8);
                height += (int)((mediumDetail - 0.5f) * 4);
                height += (int)((fineDetail - 0.5f) * 2);
                height += (int)((ultraFineDetail - 0.5f) * 1); // ⭐ NUEVO: Variación mínima
                break;

            case BIOME_DESERT:
                {
                    height = SEA_LEVEL + 4;

                    // ⭐ MEJORADO: Sistema de dunas multicapa más realista (controlado)
                    // Capa 1: Dunas masivas (ondas largas)
                    float massiveDunes = perlin.octaveNoise(x * 0.008f, 1150, z * 0.008f, 3);
                    height += (int)((massiveDunes - 0.5f) * 16); // Controlado

                    // Capa 2: Dunas principales (forma típica de desierto)
                    height += (int)((largeDetail - 0.5f) * 12); // Controlado

                    // Capa 3: Dunas secundarias
                    height += (int)((mediumDetail - 0.5f) * 7); // Controlado

                    // Capa 4: Ondulaciones de arena
                    height += (int)((fineDetail - 0.5f) * 4); // Controlado
                    height += (int)((ultraFineDetail - 0.5f) * 2);

                    // ⭐ MEJORADO: Dunas en media luna suavizadas (barchan dunes)
                    float crescentDune = perlin.octaveNoise(x * 0.03f, 1180, z * 0.03f, 2);
                    float crescentDir = perlin.octaveNoise(x * 0.015f, 1200, z * 0.015f, 1);
                    if (crescentDune > 0.60f) { // Threshold más bajo
                        // Forma de media luna con transición suave
                        float crescentAmount = (crescentDune - 0.60f) / 0.40f; // 0-1 gradient
                        crescentAmount = fmaxf(0.0f, fminf(1.0f, crescentAmount)); // Clamp
                        crescentAmount = crescentAmount * crescentAmount; // Curva cuadrática

                        // Modificar según dirección del viento simulado (también suavizado)
                        float dirAmount = (crescentDir - 0.3f) / 0.7f; // Gradient más amplio
                        dirAmount = fmaxf(0.0f, fminf(1.0f, dirAmount)); // Clamp

                        height += (int)(crescentAmount * dirAmount * 15); // Controlado
                    }

                    // ⭐ MEJORADO: Crestas de dunas suavizadas (dune ridges)
                    float ridgeNoise = perlin.octaveNoise(x * 0.04f, 1220, z * 0.04f, 2);
                    float ridgeAlign = perlin.octaveNoise(x * 0.01f, 1250, z * 0.01f, 1);
                    if (ridgeNoise > 0.65f && ridgeAlign > 0.55f) { // Thresholds más bajos
                        // Transiciones suaves
                        float ridgeAmount = (ridgeNoise - 0.65f) / 0.35f;
                        float alignAmount = (ridgeAlign - 0.55f) / 0.45f;
                        ridgeAmount = fmaxf(0.0f, fminf(1.0f, ridgeAmount)); // Clamp
                        alignAmount = fmaxf(0.0f, fminf(1.0f, alignAmount)); // Clamp
                        ridgeAmount = ridgeAmount * ridgeAmount;
                        alignAmount = alignAmount * alignAmount;
                        height += (int)(ridgeAmount * alignAmount * 20); // Controlado
                    }

                    // ⭐ MEJORADO: Depresiones desérticas suavizadas (valles entre dunas)
                    float valleyNoise = perlin.octaveNoise(x * 0.025f, 1270, z * 0.025f, 2);
                    if (valleyNoise < 0.38f) { // Threshold ajustado
                        // Rampa suave
                        float valleyAmount = (0.38f - valleyNoise) / 0.38f;
                        valleyAmount = fmaxf(0.0f, fminf(1.0f, valleyAmount)); // Clamp
                        valleyAmount = valleyAmount * valleyAmount;
                        height -= (int)(valleyAmount * 15); // Controlado
                    }
                }
                break;

            case BIOME_SAVANNA:
                {
                    height = SEA_LEVEL + 4;
                    // ⭐ MEJORADO: Sabanas con colinas irregulares y kopjes
                    height += (int)((largeDetail - 0.5f) * 12);
                    height += (int)((mediumDetail - 0.5f) * 7);
                    height += (int)((fineDetail - 0.5f) * 4);
                    height += (int)((ultraFineDetail - 0.5f) * 2);

                    // ⭐ NUEVO: Kopjes (pequeñas colinas rocosas características de sabanas)
                    float kopjeNoise = perlin.octaveNoise(x * 0.035f, 1300, z * 0.035f, 2);
                    if (kopjeNoise > 0.7f) {
                        height += (int)((kopjeNoise - 0.7f) * 35); // Colinas hasta +10 bloques
                    }

                    // ⭐ NUEVO: Mesetas planas (flat-topped hills)
                    float plateauNoise = perlin.octaveNoise(x * 0.02f, 1320, z * 0.02f, 3);
                    if (plateauNoise > 0.65f) {
                        int plateauHeight = (int)((plateauNoise - 0.65f) * 25);
                        // Aplanar la cima
                        float flatness = perlin.octaveNoise(x * 0.1f, 1340, z * 0.1f, 1);
                        if (flatness > 0.6f) {
                            height += plateauHeight;
                        }
                    }
                }
                break;

            case BIOME_FOREST:
            case BIOME_DENSE_FOREST:
                {
                    height = SEA_LEVEL + 2;
                    // ⭐ MEJORADO: Bosques con terreno muy irregular y natural
                    height += (int)((largeDetail - 0.5f) * 12);
                    height += (int)((mediumDetail - 0.5f) * 8);
                    height += (int)((fineDetail - 0.5f) * 5);
                    height += (int)((ultraFineDetail - 0.5f) * 2);
                    height += (int)((microBumps - 0.5f) * 1);

                    // ⭐ NUEVO: Colinas forestales (montículos pequeños)
                    float forestHills = perlin.octaveNoise(x * 0.04f, 1360, z * 0.04f, 2);
                    if (forestHills > 0.6f) {
                        height += (int)((forestHills - 0.6f) * 18); // Colinas hasta +7 bloques
                    }

                    // ⭐ NUEVO: Depresiones naturales (pequeños valles)
                    float forestValley = perlin.octaveNoise(x * 0.05f, 1380, z * 0.05f, 2);
                    if (forestValley < 0.35f) {
                        height -= (int)((0.35f - forestValley) * 12); // Valles hasta -4 bloques
                    }

                    // ⭐ NUEVO: Afloramientos rocosos en bosques densos
                    if (biome.biomeType == BIOME_DENSE_FOREST) {
                        float rockOut = perlin.octaveNoise(x * 0.06f, 1400, z * 0.06f, 1);
                        if (rockOut > 0.75f) {
                            height += (int)((rockOut - 0.75f) * 16); // Rocas hasta +4 bloques
                        }
                    }
                }
                break;

            case BIOME_TAIGA:
            case BIOME_TUNDRA:
                {
                    height = SEA_LEVEL + 3;
                    // ⭐ MEJORADO: Taigas y tundras con relieve complejo
                    height += (int)((largeDetail - 0.5f) * 14);
                    height += (int)((mediumDetail - 0.5f) * 9);
                    height += (int)((fineDetail - 0.5f) * 5);
                    height += (int)((ultraFineDetail - 0.5f) * 2);

                    // ⭐ NUEVO: Colinas redondeadas glaciales
                    float glacialHills = perlin.octaveNoise(x * 0.025f, 1420, z * 0.025f, 3);
                    if (glacialHills > 0.55f) {
                        height += (int)((glacialHills - 0.55f) * 28); // Colinas hasta +12 bloques
                    }

                    // ⭐ NUEVO: Depresiones (antiguos lagos glaciales)
                    float glacialDepression = perlin.octaveNoise(x * 0.03f, 1440, z * 0.03f, 2);
                    if (glacialDepression < 0.4f) {
                        height -= (int)((0.4f - glacialDepression) * 10); // Depresiones hasta -4 bloques
                    }

                    // ⭐ NUEVO: Afloramientos rocosos en tundra (permafrost exposure)
                    if (biome.biomeType == BIOME_TUNDRA) {
                        float rockExposure = perlin.octaveNoise(x * 0.07f, 1460, z * 0.07f, 1);
                        if (rockExposure > 0.73f) {
                            height += (int)((rockExposure - 0.73f) * 15); // Rocas hasta +4 bloques
                        }
                    }

                    // ⭐ NUEVO: Crestas morrenas (glacial moraines) en taiga
                    if (biome.biomeType == BIOME_TAIGA) {
                        float moraineRidge = perlin.octaveNoise(x * 0.05f, 1480, z * 0.05f, 2);
                        if (moraineRidge > 0.68f && moraineRidge < 0.75f) {
                            height += (int)((moraineRidge - 0.68f) * 25); // Crestas hasta +5 bloques
                        }
                    }
                }
                break;

            default:
                height = SEA_LEVEL;
                break;
        }

        // ========================================================================
        // FOOTHILL TRANSITION RELIEF: Add depth and variation at mountain bases
        // ========================================================================
        if (isFoothillZone(biome)) {
            float foothillRelief = getFoothillRelief(x, z, biome);
            height += (int)foothillRelief;
        }

        return height;
    }

    // ⭐⭐⭐ NUEVA: Función pública que usa blending automático
    int getTerrainHeight(float x, float z, const BiomeData& biome) const {
        // Usar la versión con blending automático para transiciones suaves
        return getBlendedTerrainHeight(x, z);
    }

    // ========================================================================
    // MOUNTAIN FEATURES: Lakes and Rivers - SMOOTH GRADIENTS (no hard cuts)
    // ========================================================================
    // ⭐⭐⭐ NUEVO: Versiones graduales para transiciones suaves entre chunks
    float getMountainLakeStrength(float x, float z, const BiomeData& biome) const {
        // Only in mountains
        if (biome.biomeType != BIOME_MOUNTAINS && biome.biomeType != BIOME_MOUNTAINS_PEAKS) {
            return 0.0f;
        }

        // Lake noise (creates isolated pockets)
        float lakeNoise = perlin.octaveNoise(x * 0.015f, 1100, z * 0.015f, 3);
        lakeNoise = (lakeNoise + 1.0f) * 0.5f; // 0-1

        // ⭐ Transición SUAVE: En lugar de threshold duro, usar rampa gradual
        if (biome.erosion < 0.4f) return 0.0f;
        if (lakeNoise < 0.65f) return 0.0f;

        // Rampa suave desde el umbral (0.65-0.85 = transición, 0.85+ = lago completo)
        float strength = (lakeNoise - 0.65f) / 0.20f; // 0-1 gradient
        strength = fminf(1.0f, strength);

        // Aplicar curva smoothstep para transición ultra-suave
        strength = strength * strength * (3.0f - 2.0f * strength);

        return strength; // 0.0 = no lago, 1.0 = lago completo
    }

    float getMountainRiverStrength(float x, float z, const BiomeData& biome) const {
        // Only in mountains
        if (biome.biomeType != BIOME_MOUNTAINS && biome.biomeType != BIOME_MOUNTAINS_PEAKS) {
            return 0.0f;
        }

        // River noise (creates narrow lines)
        float river1 = perlin.octaveNoise(x * 0.008f, 1200, z * 0.008f, 4);
        float river2 = perlin.octaveNoise(x * 0.008f, 1300, z * 0.008f, 4);

        float riverValue = sqrtf(river1 * river1 + river2 * river2);

        // ⭐ Transición SUAVE: Rampa gradual en lugar de threshold duro
        if (biome.erosion < 0.35f) return 0.0f;
        if (riverValue > 0.30f) return 0.0f;

        // Rampa suave desde el borde del río (0.25-0.30 = orilla, 0-0.25 = río completo)
        float strength = (0.30f - riverValue) / 0.05f; // 0-1 gradient (5 bloques de transición)
        strength = fminf(1.0f, strength);

        // Aplicar curva smoothstep para transición ultra-suave
        strength = strength * strength * (3.0f - 2.0f * strength);

        return strength; // 0.0 = no río, 1.0 = río completo
    }

    // ⭐ Mantener versiones booleanas para compatibilidad (wrappers)
    bool isMountainLake(float x, float z, const BiomeData& biome) const {
        return getMountainLakeStrength(x, z, biome) > 0.5f;
    }

    bool isMountainRiver(float x, float z, const BiomeData& biome) const {
        return getMountainRiverStrength(x, z, biome) > 0.5f;
    }

    // ========================================================================
    // FOOTHILL FEATURES: Transition zones where mountains meet lowlands
    // ========================================================================

    // Detect if we're in a mountain foothill zone (transition area)
    bool isFoothillZone(const BiomeData& biome) const {
        // Foothills are transition zones where peaks value is medium (0.5-0.65)
        // and we're not in a full mountain but close to one
        return (biome.peaks > 0.5f && biome.peaks < 0.65f &&
                biome.continentalness > 0.45f &&
                biome.biomeType != BIOME_MOUNTAINS &&
                biome.biomeType != BIOME_MOUNTAINS_PEAKS);
    }

    // ⭐⭐⭐ NUEVO: Versiones graduales para foothill features (transiciones suaves)
    float getFoothillLakeStrength(float x, float z, const BiomeData& biome) const {
        if (!isFoothillZone(biome)) {
            return 0.0f;
        }

        // Lake noise (creates small isolated ponds)
        float lakeNoise = perlin.octaveNoise(x * 0.02f, 1400, z * 0.02f, 3);
        lakeNoise = (lakeNoise + 1.0f) * 0.5f; // 0-1

        // ⭐ Transición SUAVE: Rampa gradual
        if (lakeNoise < 0.70f) return 0.0f;

        // Rampa suave (0.70-0.80 = orilla, 0.80+ = lago completo)
        float strength = (lakeNoise - 0.70f) / 0.10f;
        strength = fminf(1.0f, strength);

        // Smoothstep para transición ultra-suave
        strength = strength * strength * (3.0f - 2.0f * strength);

        return strength;
    }

    float getFoothillStreamStrength(float x, float z, const BiomeData& biome) const {
        if (!isFoothillZone(biome)) {
            return 0.0f;
        }

        // Stream noise (creates winding paths)
        float stream1 = perlin.octaveNoise(x * 0.01f, 1500, z * 0.01f, 4);
        float stream2 = perlin.octaveNoise(x * 0.01f, 1600, z * 0.01f, 4);

        float streamValue = sqrtf(stream1 * stream1 + stream2 * stream2);

        // ⭐ Transición SUAVE: Rampa gradual
        if (streamValue > 0.35f) return 0.0f;

        // Rampa suave (0.30-0.35 = orilla, 0-0.30 = arroyo completo)
        float strength = (0.35f - streamValue) / 0.05f;
        strength = fminf(1.0f, strength);

        // Smoothstep para transición ultra-suave
        strength = strength * strength * (3.0f - 2.0f * strength);

        return strength;
    }

    // ⭐ Mantener versiones booleanas para compatibilidad
    bool isFoothillLake(float x, float z, const BiomeData& biome) const {
        return getFoothillLakeStrength(x, z, biome) > 0.5f;
    }

    bool isFoothillStream(float x, float z, const BiomeData& biome) const {
        return getFoothillStreamStrength(x, z, biome) > 0.5f;
    }

    // Get additional relief for foothill zones
    float getFoothillRelief(float x, float z, const BiomeData& biome) const {
        if (!isFoothillZone(biome)) {
            return 0.0f;
        }

        // Transition strength based on how close we are to mountains
        float transitionStrength = (biome.peaks - 0.5f) / 0.15f; // 0-1 as peaks go from 0.5 to 0.65
        transitionStrength = fmaxf(0.0f, fminf(1.0f, transitionStrength));

        // Extra noise for rolling hills and depth
        float rollingHills = perlin.octaveNoise(x * 0.01f, 1700, z * 0.01f, 4);
        rollingHills = (rollingHills + 1.0f) * 0.5f; // 0-1

        // Create valleys and rises with ridged noise
        float valleyNoise = ridged.octaveNoise(x * 0.012f, 1800, z * 0.012f, 3, 2.0f, 0.5f);

        // Combine for natural relief (±15 blocks at max)
        float relief = (rollingHills - 0.5f) * 20.0f + (valleyNoise - 0.5f) * 10.0f;

        return relief * transitionStrength;
    }

    // ========================================================================
    // LAYER 9: 3D CAVE DENSITY SYSTEM (Density Fields)
    // ========================================================================
    bool isCaveAt(float x, float y, float z, int terrainHeight, BiomeType biomeType) const {
        // No caves in oceans
        if (biomeType == BIOME_OCEAN_DEEP || biomeType == BIOME_OCEAN) {
            return false;
        }

        // ⭐ BUG FIX: Proteger las capas superiores del terreno (evitar bloques flotantes)
        // No generar cuevas en los últimos 6 bloques de la superficie
        if (y >= terrainHeight - 6) {
            return false;
        }

        bool isCave = false;

        // ========================================================================
        // CUEVAS HIPER COMUNES - Umbrales muy reducidos
        // ========================================================================

        // Small caves (worm caves - MUY COMUNES, connected tunnels)
        float smallCaveNoise = perlin.octaveNoise(x * 0.06f, y * 0.06f, z * 0.06f, 2);
        if (y > 5 && y < terrainHeight - 8 && smallCaveNoise > 0.3f) {
            isCave = true;
        }

        // Large caves (cheese caves - COMUNES, wide caverns)
        float largeCaveNoise = perlin.octaveNoise(x * 0.035f, y * 0.035f, z * 0.035f, 3);
        if (y > 10 && y < terrainHeight - 10 && largeCaveNoise > 0.35f) {
            isCave = true;
        }

        // Massive caves (huge vertical caverns - ahora COMUNES)
        float massiveCaveNoise = perlin.octaveNoise(x * 0.02f, y * 0.02f, z * 0.02f, 4);
        if (y > 15 && y < 90 && massiveCaveNoise > 0.45f) {
            float caveHeightNoise = perlin.octaveNoise(x * 0.02f, 700, z * 0.02f, 2);
            float caveHeight = (caveHeightNoise + 1.0f) * 0.5f;
            int caveTop = (int)(caveHeight * 50) + 40;
            int caveBottom = caveTop - 20;

            if (y >= caveBottom && y <= caveTop) {
                isCave = true;
            }
        }

        // Cave entrances (accessible from surface) - MUY COMUNES pero más profundas
        // ⭐ MODIFICADO: Entradas más profundas para evitar romper la superficie
        if (y >= terrainHeight - 15 && y < terrainHeight - 7) {
            float entranceNoise = perlin.octaveNoise(x * 0.04f, y * 0.04f, z * 0.04f, 2);
            if (entranceNoise > 0.25f) {
                isCave = true;
            }
        }

        // Cuevas adicionales en profundidad (nuevo sistema)
        if (y > 5 && y < 40) {
            float deepCaveNoise = perlin.octaveNoise(x * 0.08f, y * 0.08f, z * 0.08f, 3);
            if (deepCaveNoise > 0.35f) {
                isCave = true;
            }
        }

        return isCave;
    }

    // ========================================================================
    // LAYER 9B: RAVINE GENERATION (Dramatic Vertical Cuts)
    // ========================================================================
    bool isRavineAt(float x, float y, float z, int terrainHeight, BiomeType biomeType) const {
        // No ravines in water biomes (oceans, beaches, rivers, lakes)
        if (biomeType == BIOME_OCEAN_DEEP || biomeType == BIOME_OCEAN ||
            biomeType == BIOME_BEACH || biomeType == BIOME_RIVER || biomeType == BIOME_LAKE) {
            return false;
        }

        // Ravines are deep vertical cuts that go from surface to deep underground
        // Use worm-like 2D noise for ravine paths, then extend vertically

        // Generate ravine paths using ridged noise (creates sharp edges)
        float ravineNoise1 = ridged.octaveNoise(x * 0.008f, 5000, z * 0.008f, 3, 2.0f, 0.5f);
        float ravineNoise2 = ridged.octaveNoise(x * 0.008f, 5100, z * 0.008f, 3, 2.0f, 0.5f);

        // Combine for winding paths
        float ravineValue = sqrtf(ravineNoise1 * ravineNoise1 + ravineNoise2 * ravineNoise2);

        // Ravines are very rare (threshold 0.15)
        if (ravineValue > 0.15f) {
            return false;
        }

        // Width of ravine (narrower at edges, wider in center)
        float ravineWidth = (0.15f - ravineValue) / 0.15f; // 0-1
        ravineWidth = ravineWidth * ravineWidth; // Square for sharper edges

        if (ravineWidth < 0.3f) {
            return false;
        }

        // Vertical bounds: ravines go from surface down to Y=10
        int ravineTop = terrainHeight - 5;  // Start 5 blocks below surface
        int ravineBottom = 10;  // Stop at Y=10

        // Add vertical variation using noise
        float depthNoise = perlin.octaveNoise(x * 0.01f, 5200, z * 0.01f, 2);
        ravineBottom += (int)(depthNoise * 10);  // Vary bottom by ±10 blocks

        if (y > ravineTop || y < ravineBottom) {
            return false;
        }

        // Ravine depth variation (narrower near top and bottom)
        float depthRatio = (float)(y - ravineBottom) / (float)(ravineTop - ravineBottom);
        float depthFactor = sinf(depthRatio * 3.14159f); // 0 at top/bottom, 1 in middle

        return ravineWidth * depthFactor > 0.5f;
    }

    // ========================================================================
    // LAYER 9C: CAVE DECORATIONS (Stalactites & Stalagmites)
    // ========================================================================

    // Check if stalactite should spawn (hangs from ceiling)
    int getStalactiteLength(float x, float y, float z, bool isCeiling) const {
        // Use noise to determine if stalactite/stalagmite spawns here
        float formationNoise = perlin.octaveNoise(x * 0.25f, y * 0.25f, z * 0.25f, 2);
        formationNoise = (formationNoise + 1.0f) * 0.5f; // 0-1

        if (formationNoise < 0.7f) {
            return 0; // No formation
        }

        // Length varies from 1 to 4 blocks
        int maxLength = 1 + (int)((formationNoise - 0.7f) / 0.3f * 3);

        // Stalactites from ceiling point down, stalagmites from floor point up
        return maxLength;
    }

    // ========================================================================
    // LAYER 9D: BOULDER FIELDS (Surface Rock Formations)
    // ========================================================================
    bool shouldSpawnBoulder(float x, float z, BiomeType biomeType) const {
        // Boulder fields in mountains, hills, and tundra
        if (biomeType != BIOME_MOUNTAINS && biomeType != BIOME_MOUNTAINS_PEAKS &&
            biomeType != BIOME_HILLS && biomeType != BIOME_TUNDRA) {
            return false;
        }

        float boulderNoise = perlin.octaveNoise(x * 0.05f, 6000, z * 0.05f, 2);
        boulderNoise = (boulderNoise + 1.0f) * 0.5f; // 0-1

        return boulderNoise > 0.75f; // 25% chance in valid biomes
    }

    int getBoulderSize(float x, float z) const {
        float sizeNoise = perlin.octaveNoise(x * 0.1f, 6100, z * 0.1f, 1);
        sizeNoise = (sizeNoise + 1.0f) * 0.5f; // 0-1

        if (sizeNoise > 0.9f) return 4; // Huge boulder
        if (sizeNoise > 0.75f) return 3; // Large boulder
        if (sizeNoise > 0.5f) return 2; // Medium boulder
        return 1; // Small boulder
    }

    // ========================================================================
    // LAYER 10: FOREST DENSITY MAP (with Mountain Slope Support)
    // ========================================================================
    float getForestDensity(float x, float z, BiomeType biomeType, float erosion = 0.5f) const {
        // No trees in water or desert biomes
        if (biomeType == BIOME_OCEAN_DEEP || biomeType == BIOME_OCEAN ||
            biomeType == BIOME_BEACH || biomeType == BIOME_DESERT) {
            return 0.0f;
        }

        // Forest density noise
        float densityNoise = perlin.octaveNoise(x * 0.1f, 900, z * 0.1f, 2);
        densityNoise = (densityNoise + 1.0f) * 0.5f; // 0-1

        // Biome-specific density modifiers
        float baseDensity = 0.15f; // 15% tree coverage default

        switch (biomeType) {
            case BIOME_DENSE_FOREST:
                baseDensity = 0.35f; // 35% coverage
                break;
            case BIOME_FOREST:
                baseDensity = 0.25f; // 25% coverage
                break;
            case BIOME_TAIGA:
                baseDensity = 0.22f; // 22% coverage
                break;
            case BIOME_PLAINS:
                baseDensity = 0.08f; // 8% coverage (sparse)
                break;
            case BIOME_SAVANNA:
                baseDensity = 0.05f; // 5% coverage (very sparse)
                break;
            case BIOME_HILLS:
                baseDensity = 0.18f; // 18% coverage
                break;
            case BIOME_MOUNTAINS:
            case BIOME_MOUNTAINS_PEAKS:
                // MOUNTAIN SLOPES: More trees on slopes (high erosion)
                if (erosion > 0.5f) {
                    // Slopes have more trees (15% coverage)
                    baseDensity = 0.15f;
                } else {
                    // Rocky peaks have few trees (3% coverage)
                    baseDensity = 0.03f;
                }
                break;
            default:
                baseDensity = 0.1f;
                break;
        }

        return densityNoise * baseDensity;
    }
};
FIN GENERADOR ANTIGUO */

// ============================================================================
// RELOJ DEL MUNDO (para lo que crece con el tiempo)
// ============================================================================
// Copia del `tiempoJugadoSegundos` del GameState, accesible desde el mesher.
// Es el MISMO reloj del sistema de vida y se guarda con el mundo, asi que lo
// que madura no depende del reloj del ordenador y sobrevive a salir y volver
// a entrar en la partida.


// Horas de juego en las que una tuna pasa de brote verde a fruto maduro. Las
// maduraciones se reparten por ese rango, asi que la penca no cambia de golpe:
// unos frutos maduran antes que otros, como en una planta real.
constexpr float TUNA_HORAS_MADURAR_FABRICA = 3.0f;
inline float TUNA_HORAS_MADURAR = TUNA_HORAS_MADURAR_FABRICA;   // OPCIONES lo ajusta

// ⭐ CUANTO HA CRECIDO UNA TUNA (0..1), EN CUATRO ESCALONES.
// El mismo reparto que usa la madurez (TextureManager::getTexturaTuna): un
// tercio nacen hechas, y las demas tienen cada una su fecha, repartidas a lo
// largo de TUNA_HORAS_MADURAR. Aqui no se pregunta "¿ya?" sino "¿cuanto
// lleva?": el fruto engorda mientras llega su fecha y, al llegar, cambia de
// color. En escalones (y no continuo) porque el tamano solo se ve al remallar
// el chunk: con cuatro pasos basta un remallado de vez en cuando.
inline float tunaCrecimiento(int fx, int fy, int fz) {
    unsigned hf = (unsigned)(fx * 374761393) ^ (unsigned)(fy * 668265263)
                ^ (unsigned)(fz * 2246822519u);
    hf ^= hf >> 15; hf *= 2654435761u; hf ^= hf >> 13;
    constexpr float YA_MADURAS = 0.33f;
    const float r = (float)(hf % 1000u) / 1000.0f;
    if (r < YA_MADURAS) return 1.0f;
    const float plazo = (r - YA_MADURAS) / (1.0f - YA_MADURAS) * TUNA_HORAS_MADURAR;
    const float horas = (float)(g_tiempoJugadoSegundos / 3600.0);
    if (plazo <= 1e-4f || horas >= plazo) return 1.0f;
    const float f = horas / plazo;
    return floorf(f * 4.0f) / 4.0f;
}

// ============================================================================
// SISTEMA DE TEXTURAS - TextureManager
// ============================================================================

class TextureManager {
private:
    std::map<std::string, GLuint> textures;

    // ========================================================================
    // ⭐ EL CANDADO DEL MAPA DE TEXTURAS
    // ========================================================================
    // `textures` lo LEEN los tres workers de mallado (por getTexture, al que
    // llega el mesher a traves de texSegura) y lo ESCRIBE el hilo principal
    // al cargar una textura nueva. Un std::map reequilibra su arbol al
    // insertar: recorrerlo a la vez es comportamiento indefinido, y el
    // sintoma seria un cuelgue o una textura basura, no un error claro.
    //
    // No era teorico. Los items NO se precargan (ver la nota de
    // precargarTodasLasCaras), asi que la primera vez que el jugador saca un
    // item nuevo, loadTextureFromPath inserta en el mapa MIENTRAS los workers
    // lo estan leyendo. La cache negativa (guardar un 0 cuando el PNG no
    // existe) inserta tambien.
    //
    // El propio codigo ya lo tenia anotado: "ese mapa lo lee y muta el hilo
    // principal sin ningun mutex". Se habia cerrado la puerta de OpenGL
    // (puedeCargar) pero no la del mapa, que es la que rompe.
    //
    // Es un shared_mutex porque el reparto real es de muchas lecturas y muy
    // pocas escrituras: los tres workers leen sin estorbarse y solo se
    // exclusivizan durante la insercion, que ocurre un puñado de veces por
    // partida.
    mutable std::shared_mutex texturasMutex;

    std::string resourcePath;

    // ========================================================================
    // ⭐ LA BARRERA QUE PROTEGE EL CONTEXTO DE OPENGL
    // ========================================================================
    // getTexture() es caché-primero, pero si la textura NO está cargada llama
    // a loadTexture(), que hace DOS cosas prohibidas fuera del hilo principal:
    // lee un PNG del disco y crea una textura de OpenGL (glGenTextures +
    // glTexImage2D).
    //
    // Y el mesher pide texturas — nueve métodos distintos del gestor. Mientras
    // el mallado corría en el hilo principal eso era correcto. Al moverlo a un
    // worker, una sola textura que faltara metería llamadas de GL desde otro
    // hilo: comportamiento indefinido, y en la práctica el contexto corrupto o
    // el juego cerrándose.
    //
    // La precarga (loadAllBlockTextures + prewarmItemTextures) debería
    // cubrirlo todo, pero es una LISTA ESCRITA A MANO: basta una textura
    // nueva que alguien olvide añadir para que el fallo aparezca meses
    // después, de forma intermitente y solo en la máquina donde ese bloque
    // llegue a generarse.
    //
    // Así que no se confía en la lista: se cierra la puerta. Fuera del hilo
    // principal, una textura ausente devuelve 0 — que es el valor que el
    // mesher YA sabe interpretar ("textura no lista, reintentar el chunk en
    // el próximo frame"). El chunk se remalla cuando el hilo principal la haya
    // cargado, y nadie toca GL desde donde no debe.
    std::thread::id hiloPrincipal = std::this_thread::get_id();

public:
    // ⭐ CARGA DIFERIDA: PARA QUE EL MENU ABRA AL INSTANTE.
    //
    // PEDIDO: "arregla que tarda mucho el juego en abrir el menu principal, que
    // sea al instante". Las texturas de los bloques no hacen falta para ensenar
    // el menu: hacen falta para entrar a un mundo. Mientras este puntero no
    // sea nulo, loadTexture() y las cuatro animaciones NO cargan nada: apuntan
    // aqui lo que se les pidio y vuelven. Luego se cargan poco a poco, unas
    // cuantas por cuadro, con el menu ya en pantalla (ver CargaDeArranque).
    std::vector<std::string>* colaDiferida = nullptr;
    // La ruta en disco de una textura de bloque (para Predecod).
    std::string rutaCompleta(const std::string& archivo) const { return resourcePath + archivo; }
    void cargarLoApuntado(const std::string& que) {
        if (que == "#agua") loadWaterAnimation();
        else if (que == "#carga") loadCargaAnimation();
        else if (que == "#horno") loadHornoAnimation();
        else if (que == "#mata") cargarMataPasto();
        else if (que == "#grietas") loadDestroyStageTextures();
        else loadTexture(que);
    }
private:

    bool puedeCargar() const {
        return std::this_thread::get_id() == hiloPrincipal;
    }

    // OPTIMIZACIÓN: Cache del último bind para evitar binds redundantes
    GLuint lastBoundTexture;

    // ANIMACIÓN: Frames de agua animada
    std::vector<GLuint> waterFrames;
    int currentWaterFrame;
    double waterAnimTimer;
    const double WATER_ANIM_SPEED = 0.15; // Cambiar frame cada 150ms

    // ANIMACIÓN: Texturas de grietas de bloques (destroy stages)
    std::vector<GLuint> destroyStageTextures;

    // ⭐ ANIMACIÓN DEL FUEGO DEL HORNO
    //
    // Los frames NO son archivos sueltos: vienen de UNA tira horizontal
    // ("Horno encendido-sprite.png", 64x16 = 4 cuadros de 16x16) que se corta
    // al cargar. Es la forma habitual de entregar una animación de bloque, y
    // evita tener cuatro PNG de 16x16 sueltos con nombres correlativos.
    //
    // Estos handles SÍ son propiedad de este vector (los crea recortarTira,
    // no salen del mapa `textures`), así que hay que borrarlos al recargar.
    std::vector<GLuint> hornoFrames;
    int currentHornoFrame = 0;
    double hornoAnimTimer = 0.0;
    // El fuego va más vivo que el agua: 8 cuadros por segundo.
    const double HORNO_ANIM_SPEED = 0.125;

    // ========================================================================
    // ⭐ EL ARRAY DE TEXTURAS: TODAS LAS DE BLOQUE EN UN SOLO OBJETO
    // ========================================================================
    // Cada textura de 16x16 ocupa una CAPA. Con todas en el mismo sitio, un
    // chunk entero se dibuja con tres llamadas (macizo, recortado, agua) en
    // vez de una por textura. El porque de un array y no de un atlas esta
    // explicado en render/TerrenoGL.h: el greedy meshing tesela con
    // GL_REPEAT y un atlas se lo cargaria.
    //
    // `capaPorHandle` traduce el handle de textura de siempre a su capa. Es
    // un array plano y de tamaño fijo, no un mapa, POR LOS HILOS: los workers
    // de mallado lo leen mientras el hilo principal puede estar cargando una
    // textura nueva, y un std::map rehashado a media lectura seria un
    // desastre. Aqui el peor caso es leer un -1 que ya iba a ser -1: la
    // textura se registra ANTES de que su handle pueda llegar a un worker.
    static constexpr int MAX_CAPAS  = 256;   // el byte de la capa da para esto
    static constexpr int MAX_HANDLE = 4096;

    // ========================================================================
    // ⭐ RESOLUCION DEL ARRAY: LO QUE PERMITE TEXTURAS HD
    // ========================================================================
    // El array era de 16x16 fijos, y `registrarCapa` rechazaba cualquier otra
    // medida con un `return` mudo. Consecuencia: una textura de 2048x2048 se
    // cargaba bien como GL_TEXTURE_2D pero NO entraba al array.
    //
    // Y eso no era un detalle cosmetico. Basta con que UN batch de un chunk no
    // tenga capa para que ese chunk entero vuelva al dibujado por textura
    // (ver `fundir` en subirMallaAGPU): de 3 rangos a ~11. Como el pasto esta
    // en casi todos los chunks, una sola textura HD de pasto habria tirado el
    // mundo entero al camino lento.
    //
    // Ahora el array es de LADO_CAPA y las texturas de otro tamano se
    // REESCALAN al entrar. Asi:
    //   - de cerca se ve la textura completa (el GL_TEXTURE_2D de siempre)
    //   - de lejos, cuando el motor funde chunks, se ve la version del array
    //
    // 64 y no 16: es la resolucion a la que el array deja de ser el limite del
    // detalle visible a media distancia. Cuesta 16 veces mas VRAM que 16x16,
    // que en total son 256 capas * 64*64*4 = 4 MB. Despreciable frente a los
    // 16 MB que ocupa UNA SOLA textura de 2048x2048.
    //
    // ⭐ 128 Y NO 64. Con el filtrado anisotropico el suelo de media distancia
    // se ve en angulo y con todo su detalle, y ahi 64 texeles por bloque ya se
    // notaban (las texturas de los bloques son de 256 a 1254 de lado). 256
    // capas de 128x128 son 16 MB (21 con mipmaps): asumible incluso en la
    // HD 4000, que comparte la RAM.
    static constexpr int LADO_CAPA = 128;
    GLuint arrayTex = 0;
    int capasUsadas = 0;
    int capaPorHandle[MAX_HANDLE];
    bool arrayListo = false;

public:
    // Reserva el array. Se llama una vez, con el contexto de GL ya creado y
    // las funciones de TerrenoGL cargadas. Si falla, `arrayListo` se queda en
    // false y el motor dibuja como siempre.
    bool crearArrayTexturas() {
        if (arrayListo) return true;
        if (!Render::pglTexImage3D || !Render::pglTexSubImage3D) return false;

        while (glGetError() != GL_NO_ERROR) { /* descartar errores ajenos */ }
        glGenTextures(1, &arrayTex);
        if (arrayTex == 0) return false;

        glBindTexture(GL_TEXTURE_2D_ARRAY, arrayTex);
        Render::pglTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA,
                              LADO_CAPA, LADO_CAPA, MAX_CAPAS, 0,
                              GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        if (glGetError() != GL_NO_ERROR) {
            glDeleteTextures(1, &arrayTex);
            arrayTex = 0;
            return false;
        }
        // Mismos filtros que el resto del motor: pixel art nitido y repetido,
        // que es lo que el greedy necesita para teselar.
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

        arrayListo = true;

        // ⭐ CUANTAS CAPAS ADMITE ESTA GPU DE VERDAD.
        //
        // Se pedian 256 sin preguntar. El estandar garantiza al menos 256 desde
        // GL 3.0, asi que en teoria sobra -- pero "en teoria" no vale en una
        // integrada con driver de 2015, que es justo donde estas rutas fallan.
        // Queda en el log para que un fallo futuro sea diagnosticable en vez de
        // un cuelgue mudo.
        // El gl.h que trae Windows es de OpenGL 1.1: no conoce esta constante
        // (ni GL_TEXTURE_2D_ARRAY, que TerrenoGL.h define por lo mismo).
        #ifndef GL_MAX_ARRAY_TEXTURE_LAYERS
        #define GL_MAX_ARRAY_TEXTURE_LAYERS 0x88FF
        #endif
        GLint maxCapas = 0;
        glGetIntegerv(GL_MAX_ARRAY_TEXTURE_LAYERS, &maxCapas);
        std::cout << "[ARRAY] Listo: " << MAX_CAPAS << " capas de "
                  << LADO_CAPA << "x" << LADO_CAPA
                  << " (la GPU admite " << maxCapas << ")" << std::endl;
        return true;
    }
    void registrarCapa(GLuint handle, int w, int h, int channels,
                       const unsigned char* data, int capaDestino = -1);
    // Rehace los mipmaps del array de texturas (ver la nota de arriba).
    bool mipmapsPorTandas = false;
    bool mipmapsPendientes = false;
    static constexpr int MIPMAPS_CADA = 32;
    void rehacerMipmapsDelArray() {
        mipmapsPendientes = false;
        if (Render::pglGenerateMipmap && arrayTex != 0) {
            glBindTexture(GL_TEXTURE_2D_ARRAY, arrayTex);
            Render::pglGenerateMipmap(GL_TEXTURE_2D_ARRAY);
            if (glGetError() == GL_NO_ERROR) {
                glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER,
                                GL_LINEAR_MIPMAP_LINEAR);
                aplicarAnisotropia(GL_TEXTURE_2D_ARRAY);
            }
            glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        }
    }

    // El nombre de archivo de un handle, buscando en el cache al reves.
    //
    // Solo para DIAGNOSTICO: es una busqueda lineal sobre el mapa de texturas
    // y se llama como mucho una vez por partida, cuando se detecta la primera
    // textura sin capa. Un numero de handle no dice que arreglar; un nombre
    // de archivo si.
    std::string nombreDe(GLuint handle) const {
        std::shared_lock<std::shared_mutex> lock(texturasMutex);
        for (const auto& par : textures)
            if (par.second == handle) return par.first;
        return "(desconocida)";
    }

    // La capa de una textura, o -1 si no tiene. La leen los workers.
    int capaDe(GLuint handle) const {
        if (!arrayListo || handle == 0 || handle >= MAX_HANDLE) return -1;
        return capaPorHandle[handle];
    }

    GLuint getArrayTex() const { return arrayTex; }
    bool arrayDisponible() const { return arrayListo && capasUsadas > 0; }

    TextureManager(const std::string& resPath = "")
        : resourcePath(resPath.empty() ? gamePath("resourcepacks/Textures/Blocks/") : resPath), lastBoundTexture(0), currentWaterFrame(0), waterAnimTimer(0.0) {
        // -1 = esta textura no tiene capa en el array (ver capaPorHandle).
        for (int i = 0; i < MAX_HANDLE; ++i) capaPorHandle[i] = -1;
    }

    ~TextureManager() {
        if (aguaHilo.joinable()) aguaHilo.join();   // ver prepararAguaAnimadaEnFondo
        // Exclusivo aunque en teoria aqui ya no queda nadie leyendo: destruir
        // el gestor mientras un worker sigue vivo seria un fallo aparte, y
        // este candado al menos no lo empeora en silencio.
        std::unique_lock<std::shared_mutex> lock(texturasMutex);
        // Liberar todas las texturas de OpenGL
        for (auto& pair : textures) {
            glDeleteTextures(1, &pair.second);
        }
        textures.clear();
    }

    // ⭐ HEREDAR LA CAPA DE OTRA TEXTURA. El array tiene 256 capas (la capa va en
    // un byte del vertice) y esta lleno: el cesped horneado ocupa la capa del PNG
    // al que sustituye. MEDIDO: "[ARRAY] textura 299 (128x128) fuera del array:
    // array lleno", y una textura sin capa tira cada chunk con pasto al camino
    // lento (de 3 rangos de dibujo a ~11).
    void heredarCapa(GLuint nuevo, const std::string& viejo, int w, int h, const unsigned char* rgba) {
        if (!arrayListo || nuevo == 0 || nuevo >= MAX_HANDLE || capaPorHandle[nuevo] >= 0) return;
        const GLuint v = getTexture(viejo);
        if (v == 0 || v >= MAX_HANDLE || capaPorHandle[v] < 0) return;
        registrarCapa(nuevo, w, h, 4, rgba, capaPorHandle[v]);
    }

    // ⭐ UNA TEXTURA HECHA EN MEMORIA (RGBA, fila 0 = abajo, como OpenGL).
    //
    // Para las que se GENERAN en vez de leerse de un PNG (la mata de pasto,
    // ver render/MataPasto.h). Queda registrada con `nombre` en el mismo mapa
    // que las de archivo, asi que getTexture(nombre) la encuentra y el mesher
    // la trata como cualquier otra: mipmaps, anisotropia, capa del array.
    // Solo en el hilo principal (hace llamadas GL); fuera devuelve 0.
    GLuint loadTexturePixels(const std::string& nombre, int w, int h,
                             const unsigned char* rgba) {
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(nombre);
            if (it != textures.end() && it->second != 0) return it->second;
        }
        if (!puedeCargar() || !rgba || w <= 0 || h <= 0) return 0;
        while (glGetError() != GL_NO_ERROR) {}
        GLuint id = 0;
        glGenTextures(1, &id);
        if (id == 0) return 0;
        glBindTexture(GL_TEXTURE_2D, id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        registrarCapa(id, w, h, 4, rgba);
        bool conMipmaps = false;
        if (Render::pglGenerateMipmap) {
            Render::pglGenerateMipmap(GL_TEXTURE_2D);
            conMipmaps = (glGetError() == GL_NO_ERROR);
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        conMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
        if (conMipmaps) aplicarAnisotropia(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE (GL 1.2; gl.h de Windows es 1.1) */);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F /* GL_CLAMP_TO_EDGE (GL 1.2; gl.h de Windows es 1.1) */);
        lastBoundTexture = id;
        std::cout << "Textura generada: " << nombre << " (" << w << "x" << h << ")" << std::endl;
        std::unique_lock<std::shared_mutex> lock(texturasMutex);
        textures[nombre] = id;
        return id;
    }

    // La textura GENERADA de la mata de pasto (render/MataPasto.h). Respeta la
    // cola diferida como las demas: asi entra cuando el array de capas ya existe.
    void cargarMataPasto() {
        if (colaDiferida) { colaDiferida->push_back("#mata"); return; }
        std::vector<unsigned char> px;
        MataPasto::generar(px);
        loadTexturePixels(MataPasto::NOMBRE_TEXTURA, MataPasto::ANCHO, MataPasto::ALTO, px.data());
        // Y la de las briznas 3D: opaca (va en el programa macizo, sin recorte).
        std::vector<unsigned char> hoja;
        MataPasto::generarHoja(hoja);
        loadTexturePixels(MataPasto::NOMBRE_HOJA, MataPasto::LADO_HOJA, MataPasto::LADO_HOJA, hoja.data());
        // Y el atlas de las flores 3D (Flora3D.h): petalos, hojas, discos, tallo y boton.
        std::vector<unsigned char> flora;
        Flora3D::generarAtlas(flora);
        loadTexturePixels(Flora3D::NOMBRE_ATLAS, Flora3D::LADO, Flora3D::LADO, flora.data());
        // Y el de las hojas de los arboles (Follaje3D.h): la forma es suya, el
        // color y el grano salen de la textura de hojas de cada especie,
        // reducida a 32 x 32 y sin huecos (los huecos de la textura de bloque
        // eran el "aire" del cubo; aqui la forma ya la pone la hoja).
        {
            std::vector<unsigned char> patrones[Follaje3D::N_ESPECIES];
            const unsigned char* punteros[Follaje3D::N_ESPECIES] = {};
            for (int e = 0; e < Follaje3D::N_ESPECIES; ++e) {
                int w = 0, h = 0, ch = 0;
                unsigned char* d = stbi_load((resourcePath + Follaje3D::texturaDe(e)).c_str(), &w, &h, &ch, 4);
                if (!d) continue;
                std::vector<unsigned char> rgba(d, d + (size_t)w * h * 4);
                stbi_image_free(d);
                ModeloItem3D::rellenarTransparente(rgba, w, h);
                patrones[e].assign(32 * 32 * 4, 255);
                for (int j = 0; j < 32; ++j)
                    for (int i = 0; i < 32; ++i) {
                        const int sx = i * w / 32, sy = j * h / 32;
                        for (int k = 0; k < 3; ++k) patrones[e][((size_t)j * 32 + i) * 4 + k] = rgba[((size_t)sy * w + sx) * 4 + k];
                    }
                punteros[e] = patrones[e].data();
            }
            std::vector<unsigned char> follaje;
            Follaje3D::generarAtlas(follaje, punteros);
            loadTexturePixels(Follaje3D::NOMBRE_ATLAS, Follaje3D::LADO, Follaje3D::LADO, follaje.data());
        }
    }
    GLuint loadTexture(const std::string& filename);

    // Obtener textura ya cargada
    GLuint getTexture(const std::string& filename) {
        {
            std::shared_lock<std::shared_mutex> lock(texturasMutex);
            auto it = textures.find(filename);
            if (it != textures.end()) return it->second;
        }

        // ⭐ FUERA DEL HILO PRINCIPAL NO SE CARGA NADA (ver `puedeCargar`).
        //
        // Devolver 0 no es un fallo silencioso: es exactamente lo que el
        // mesher espera de "esta textura todavia no esta". Marca el chunk como
        // texturasFaltantes y lo reintenta, y para entonces el hilo principal
        // ya la habra cargado.
        if (!puedeCargar()) return 0;

        // Si no existe, intentar cargarla
        return loadTexture(filename);
    }

    // OPTIMIZADO: Bind textura solo si es diferente de la última
    void bindOptimized(GLuint textureID) {
        if (textureID != lastBoundTexture && textureID > 0) {
            glBindTexture(GL_TEXTURE_2D, textureID);
            lastBoundTexture = textureID;
        }
    }

    // Olvidar el bind cacheado cuando el id deja de ser válido (textura
    // borrada) o cuando algo externo pudo cambiar el bind real de GL.
    // Sin esto, el caché afirma que una textura ya está activa cuando en
    // realidad se borró, y el mesh se dibuja con la textura equivocada.
    void invalidateBindCache(GLuint textureID = 0) {
        if (textureID == 0 || textureID == lastBoundTexture) lastBoundTexture = 0;
    }

    // ⭐⭐⭐ BIND DIRECTO QUE MANTIENE EL CACHÉ SINCRONIZADO
    //
    // BUG QUE ESTO CORRIGE: el render del mundo usa bindOptimized(), que
    // omite el glBindTexture si cree que esa textura ya está activa. Pero la
    // UI (hotbar, inventario) llamaba a glBindTexture DIRECTAMENTE, sin
    // actualizar `lastBoundTexture`.
    //
    // Resultado: tras dibujar la hotbar, el caché seguía apuntando a la
    // última textura del MUNDO, mientras que la textura realmente activa en
    // GL era la del último icono. En el frame siguiente el mundo pedía esa
    // misma textura, el caché decía "ya está bindeada" y no hacía nada, así
    // que el terreno se dibujaba con la textura de un item — y los iconos de
    // la hotbar heredaban la textura del mundo (por eso TODOS los slots
    // salían con la misma textura de hierba).
    //
    // Cualquier código fuera del mesher debe usar ESTE método, no
    // glBindTexture a pelo.
    void bindForUI(GLuint textureID) {
        glBindTexture(GL_TEXTURE_2D, textureID);
        lastBoundTexture = textureID;   // mantener la coherencia del caché
    }

    // Bind textura para renderizado (legacy)
    void bind(const std::string& filename) {
        GLuint textureID = getTexture(filename);
        bindOptimized(textureID);
    }

    // Reset cache (llamar al inicio de cada frame/chunk)
    void resetBindCache() {
        lastBoundTexture = 0;
    }

    // ANIMACIÓN: Actualizar frame de agua
    void updateWaterAnimation(double deltaTime) {
        waterAnimTimer += deltaTime;
        if (waterAnimTimer >= WATER_ANIM_SPEED) {
            waterAnimTimer = 0.0;
            if (!waterFrames.empty()) {
                currentWaterFrame = (currentWaterFrame + 1) % waterFrames.size();
            }
        }
    }

    // ========================================================================
    // ⭐ EL AGUA, ANIMADA COMO SU BLOQUE (2026-12-17)
    // ========================================================================
    // PEDIDO: "has que el agua tenga todas sus texturas como un bloque". La
    // textura del bloque (Agua.gif) es un GIF de 16 cuadros, pero en el mundo se
    // veia SOLO el primero, deslizandose: el array de texturas esta lleno (256
    // capas, el byte de la capa no da para mas) y no hay sitio para 16 capas.
    // Se anima en SU capa: los 16 cuadros se reducen una vez al cargar (al lado
    // del array y con sus mipmaps: 16 x 87 KB) y, cuando toca otro cuadro, se
    // sube ese sobre la capa del agua. Al ritmo del GIF (~10 por segundo): unos
    // 0,9 MB/s de subida, nada para la GPU. Si algo falla (sin array, sin GIF),
    // se queda el primer cuadro, como antes.
    std::vector<unsigned char> aguaCuadros;      // todos los cuadros, cada uno con su cadena de mipmaps
    size_t aguaBytesCuadro = 0;
    int aguaNCuadros = 0, aguaNiveles = 0, aguaCuadroSubido = -1;
    double aguaRetardo = 0.1;
    bool aguaAnimPreparada = false;
    int aguaCuadroDe(double t) const {
        return AguaTipo::cuadroDeAnimacion(t, aguaRetardo, aguaNCuadros);
    }
    // ⭐ LOS CUADROS DEL AGUA SE PREPARAN EN OTRO HILO, MIENTRAS SE CARGA
    // (2026-12-20). PEDIDO: "mejora el rendimiento,tiempo de carga".
    // prepararAguaAnimada es solo CPU (descomprimir el GIF, reducir los 16
    // cuadros y sus mipmaps) y se hacia en el PRIMER cuadro dentro del mundo.
    // MEDIDO (sondas por tramo, banco, UHD 620): ese tramo del render del
    // primer cuadro, 156-388 ms. Ahora se lanza al acabar la carga de texturas
    // y animarAguaEnArray solo espera (join) si aun no ha acabado. Los cuadros
    // son los mismos bytes: el mismo codigo, en otro hilo.
    // `aguaHilo` solo lo toca el hilo principal; los datos, el hilo hasta el join.
    std::thread aguaHilo;
    void prepararAguaAnimadaEnFondo() {
        if (aguaAnimPreparada || aguaHilo.joinable() || !arrayListo || !Render::pglTexSubImage3D) return;
        aguaHilo = std::thread([this] { prepararAguaAnimada(true); });
    }
    void prepararAguaAnimada(bool enHilo = false);
    // Lo llama el render (con el contexto de GL), con el reloj del mundo.
    void animarAguaEnArray(double t) {
        if (!arrayListo || !Render::pglTexSubImage3D) return;
        if (aguaHilo.joinable()) aguaHilo.join();          // si se preparaba en otro hilo
        if (!aguaAnimPreparada) prepararAguaAnimada();
        const int capa = capaDe(getTexture("Agua.gif"));     // (sin cachear: al recargar el pack cambia)
        const int cuadro = aguaCuadroDe(t);
        if (capa < 0 || cuadro < 0 || cuadro == aguaCuadroSubido) return;
        aguaCuadroSubido = cuadro;
        glBindTexture(GL_TEXTURE_2D_ARRAY, arrayTex);
        const unsigned char* p = aguaCuadros.data() + aguaBytesCuadro * (size_t)cuadro;
        for (int k = 0, l = LADO_CAPA; k < aguaNiveles; ++k, l /= 2) {
            Render::pglTexSubImage3D(GL_TEXTURE_2D_ARRAY, k, 0, 0, capa, l, l, 1, GL_RGBA, GL_UNSIGNED_BYTE, p);
            p += (size_t)l * l * 4;
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }

    // ANIMACIÓN: Obtener frame actual de agua
    GLuint getCurrentWaterFrame() {
        if (waterFrames.empty()) {
            return getTexture("Agua.gif"); // Fallback
        }
        return waterFrames[currentWaterFrame];
    }

    // ANIMACIÓN: Obtener textura base del agua (para comparación en render)
    GLuint getWaterTexture() {
        return getTexture("Agua.gif");
    }

    // ANIMACIÓN: Cargar frames de agua animada (simulación procedural)
    void loadWaterAnimation() {
        if (colaDiferida) { colaDiferida->push_back("#agua"); return; }     // se cargara luego
        // ⭐ IDEMPOTENCIA: sin este clear, cada llamada añadía un frame más al
        // vector y nunca lo vaciaba. Como loadAllBlockTextures() se llamaba
        // repetidamente (incluso desde el bucle de render de la hotbar),
        // waterFrames crecía sin límite y getCurrentWaterFrame(), que hace
        // "% waterFrames.size()", degradaba la animación del agua además de
        // consumir memoria de forma indefinida.
        //
        // Los handles NO se borran con glDeleteTextures porque son propiedad
        // del mapa `textures` (getTexture los cachea ahí); borrarlos aquí
        // invalidaría la textura de agua del mundo.
        waterFrames.clear();

        GLuint waterTex = getTexture("Agua.gif");
        if (waterTex > 0) {
            waterFrames.push_back(waterTex);
            // En el futuro: cargar Agua_1.png, Agua_2.png, etc.
        }
    }
    std::vector<GLuint> recortarTira(const std::string& filename, int numFrames);
    std::vector<GLuint> cargarGifAnimado(const std::string& filename,
                                         double& retardoSegundos);

    // ---- Pantalla de carga ----
    std::vector<GLuint> cargaFrames;
    int currentCargaFrame = 0;
    double cargaAnimTimer = 0.0;
    double cargaFrameDelay = 0.1;

    void loadCargaAnimation() {
        if (colaDiferida) { colaDiferida->push_back("#carga"); return; }     // se cargara luego
        if (!cargaFrames.empty()) {
            glDeleteTextures((GLsizei)cargaFrames.size(), cargaFrames.data());
            cargaFrames.clear();
        }
        currentCargaFrame = 0;
        cargaAnimTimer = 0.0;
        cargaFrames = cargarGifAnimado("Animaciones/Animacion de Carga.gif",
                                       cargaFrameDelay);
    }

    void updateCargaAnimation(double deltaTime) {
        if (cargaFrames.empty()) return;
        cargaAnimTimer += deltaTime;
        if (cargaAnimTimer >= cargaFrameDelay) {
            cargaAnimTimer = 0.0;
            currentCargaFrame =
                (currentCargaFrame + 1) % (int)cargaFrames.size();
        }
    }

    GLuint getCurrentCargaFrame() {
        if (cargaFrames.empty())
            return getTexture("Animaciones/Animacion de Carga.gif");
        return cargaFrames[currentCargaFrame];
    }

    // ANIMACIÓN: cargar los cuadros del fuego del horno.
    void loadHornoAnimation() {
        if (colaDiferida) { colaDiferida->push_back("#horno"); return; }     // se cargara luego
        // Idempotencia: esto puede llamarse más de una vez (loadAllBlockTextures
        // se invoca desde varios sitios). Sin borrar antes, cada llamada
        // dejaría los handles viejos colgando en la VRAM.
        if (!hornoFrames.empty()) {
            glDeleteTextures((GLsizei)hornoFrames.size(), hornoFrames.data());
            hornoFrames.clear();
        }
        currentHornoFrame = 0;
        hornoAnimTimer = 0.0;

        hornoFrames = recortarTira("Horno encendido-sprite.png", 8);     // 8 cuadros del GIF de ChatGPT (tools/preparar_horno_fuego.py)
    }

    void updateHornoAnimation(double deltaTime) {
        if (hornoFrames.empty()) return;
        hornoAnimTimer += deltaTime;
        if (hornoAnimTimer >= HORNO_ANIM_SPEED) {
            hornoAnimTimer = 0.0;
            currentHornoFrame =
                (currentHornoFrame + 1) % (int)hornoFrames.size();
        }
    }

    // Cuadro que toca dibujar ahora. Si la tira no cargó, se cae al horno
    // apagado: mejor un horno quieto que un bloque sin textura.
    GLuint getCurrentHornoFrame() {
        if (hornoFrames.empty()) return getTexture("Horno de Barro.png");
        return hornoFrames[currentHornoFrame];
    }

    // Qué cuadro es. Lo usa el bucle para saber CUÁNDO ha cambiado y remallar
    // solo entonces, en vez de hacerlo todos los frames.
    int getHornoFrameIndex() const { return currentHornoFrame; }

    // ========================================================================
    // EL AGUAMIEL SE MUEVE
    // ========================================================================
    // El jugo del cajete es un liquido ESPESO, y su textura es un GIF con el
    // vaiven ya dibujado ("Aguamiel en el maguei.gif").
    //
    // Hasta ahora se pedia con getTexture(), que de un GIF solo devuelve el
    // PRIMER cuadro: el aguamiel se veia congelado. Aqui se cargan todos los
    // cuadros y se van sirviendo por turno, igual que hace el fuego del horno.
    //
    // Va MAS DESPACIO que el fuego a proposito: el aguamiel es denso, casi
    // almibar, y una animacion rapida lo haria parecer agua. Se fuerza un
    // minimo de 180 ms por cuadro aunque el GIF pida menos.
    std::vector<GLuint> aguamielFrames;
    int currentAguamielFrame = 0;
    double aguamielAnimTimer = 0.0;
    double aguamielFrameDelay = 0.18;

    void loadAguamielAnimation() {
        // Idempotencia: esto puede llamarse mas de una vez y cada llamada
        // pediria texturas nuevas a OpenGL sin soltar las viejas.
        if (!aguamielFrames.empty()) return;
        currentAguamielFrame = 0;
        aguamielAnimTimer = 0.0;
        aguamielFrames = cargarGifAnimado("Agua.gif",
                                          aguamielFrameDelay);
        // Un liquido espeso se mueve despacio.
        if (aguamielFrameDelay < 0.18) aguamielFrameDelay = 0.18;
    }

    void updateAguamielAnimation(double deltaTime) {
        if (aguamielFrames.empty()) return;
        aguamielAnimTimer += deltaTime;
        if (aguamielAnimTimer >= aguamielFrameDelay) {
            aguamielAnimTimer = 0.0;
            currentAguamielFrame =
                (currentAguamielFrame + 1) % (int)aguamielFrames.size();
        }
    }

    GLuint getCurrentAguamielFrame() {
        if (aguamielFrames.empty())
            return getTexture("Agua.gif");
        return aguamielFrames[currentAguamielFrame];
    }

    // Igual que el horno: el bucle compara este indice para remallar SOLO
    // cuando el cuadro cambia, no en cada frame.
    int getAguamielFrameIndex() const { return currentAguamielFrame; }
    void loadDestroyStageTextures();

    // Obtener textura de destrucción según nivel (0-100%)
    // Sistema de 10 etapas: 0-9
    GLuint getDestroyStageTexture(float progress) {
        if (destroyStageTextures.empty() || progress <= 0.0f) return 0;

        // Mapear progress (0.0-1.0) a índice (0-9)
        int index = (int)(progress * 10.0f);
        if (index > 9) index = 9;
        if (index < 0) index = 0;

        return destroyStageTextures[index];
    }
    void loadAllBlockTextures();
    void precargarTodasLasCaras();
    GLuint getTexturaTuna(BlockType tipo, int fx, int fy, int fz);
    GLuint cargarTunaSinHuecos(const char* clave, const std::string& ruta);

    // ========================================================================
    // RAICES QUE SE EXPANDEN: CONEXIONES Y ESQUINAS
    // ========================================================================
    // Ademas del bloque pegado al tronco, las raices se alargan 1 o 2 bloques
    // mas. Para que el dibujo no se corte a media raiz hacen falta piezas que
    // encajen entre si, igual que las vias de un tren:
    //
    //   RECTA     la raiz entra por un lado y sale por el opuesto (N-S u O-E)
    //   CODO      entra por un lado y gira 90 grados (N-O, N-E, S-O, S-E)
    //   GRUESA    tramo ancho y ramificado, con un borde lleno que empalma
    //   ESQUINA   solo un trocito en una esquina, para las diagonales
    //
    // Se midieron las 36 texturas pixel a pixel: cada tipo viene en sus 4
    // rotaciones, y el borde por el que la raiz sale lleno (16 px de ancho)
    // es justo el que tiene que tocar al vecino.
    //
    // `mascara` son los lados por los que ESTA raiz debe continuar:
    //     bit 0 = norte (-Z)   bit 1 = sur (+Z)
    //     bit 2 = oeste (-X)   bit 3 = este (+X)
    // `variante` desempata entre las texturas del mismo tipo (hay 2 juegos de
    // conexion gruesa por especie), para que un bosque no se vea calcado.
    //
    // Devuelve 0 si esa combinacion no tiene textura, y entonces el mesher
    // recurre a la raiz normal.
    static const int RAIZ_N = 1, RAIZ_S = 2, RAIZ_O = 4, RAIZ_E = 8;
    GLuint getTexturaRaicesConexion(BlockType encima, int mascara, int variante);

    // Obtener textura para un tipo de bloque y cara (con soporte de animación y rotación)
    // ========================================================================
    // VARIANTES VISUALES: SUELO CON RAICES
    // ========================================================================
    // Cuando un arbol o un nopal nace sobre pasto/tierra/arena, ese bloque de
    // suelo se dibuja con raices asomando. NO es un bloque nuevo: es el mismo
    // pasto o la misma tierra de siempre, solo que el mesher elige otra
    // textura al ver que tiene un tronco encima.
    //
    // Ventajas de hacerlo asi:
    //   - No gasta IDs de bloque ni ocupa sitio en el chunk.
    //   - Si el jugador rompe el arbol, el suelo vuelve solo a su aspecto
    //     normal: la variante depende del vecino, no de un dato guardado.
    //   - Cada especie y cada suelo tienen 4 variantes, que NO son adornos
    //     distintos: son la MISMA imagen girada 90 grados cada vez. Se
    //     comprobo pixel a pixel. Por eso hay que elegirlas por la direccion
    //     al tronco, no al azar: cada variante tiene un lado por el que la
    //     raiz entra (denso) y el opuesto por el que se desvanece (libre).
    //     Si se elige mal, la raiz sale huyendo del arbol en vez de nacer de
    //     el, y dos bloques vecinos no empalman.
    //
    // `dirTronco` dice hacia donde queda el arbol desde ESTE bloque de suelo:
    //     0 = norte (-Z)   1 = sur (+Z)   2 = oeste (-X)   3 = este (+X)
    //     -1 = el tronco esta justo encima (no hay direccion: da igual)
    //
    // Devuelve 0 si ese suelo no lleva raices (y entonces se usa la textura
    // normal del bloque).
    // ========================================================================
    // PASTO CON FLORES
    // ========================================================================
    // Algunos bloques de pasto salen floridos: pequenas margaritas de centro
    // amarillo repartidas por la hierba. NO es un bloque nuevo ni una planta
    // encima: es el MISMO pasto de siempre dibujado con otra textura en su
    // cara superior.
    //
    // Ventajas de hacerlo asi, igual que con las raices:
    //   - No gasta un ID de bloque ni ocupa sitio en el chunk.
    //   - No se puede recoger ni romper aparte: es pasto, sin mas.
    //   - Aparece y desaparece solo si el bloque cambia de tipo.
    //
    // Que bloques florecen lo decide su POSICION, asi que el reparto es
    // estable: un prado no cambia de sitio sus flores al recargar el chunk.
    //
    // Devuelve 0 si a ese bloque no le tocan flores, y entonces se usa la
    // textura normal del pasto.
    // ⭐ `cara` permite pedir la variante del LADO, no solo la de arriba.
    //
    // Las texturas nuevas traen las DOS versiones floridas: la de la cara
    // superior y la del costado. Antes solo existia la de arriba, asi que un
    // bloque florido se veia con flores en el techo y con el pasto liso en
    // los lados -- el corte se notaba justo en la arista.
    //
    // La decision de SI florece es la misma para las dos caras (mismo hash,
    // misma posicion), asi que un bloque florido lo es por completo.
    GLuint getTexturaPastoFlores(int wx, int wy, int wz, int cara = 0) {
        // ⭐ ELIMINADO (2026-12-06, PEDIDO: "elimina esta textura" -- Bloque de Pasto
        // Up v1 / Bloque de Pasto v1, el pasto florido). Ninguna cara de pasto usa
        // ya los PNG: lo que se ve es el cesped 3D. Se devuelve 0 = "sin variante".
        (void)wx; (void)wy; (void)wz; (void)cara;
        if (true) return 0;
        unsigned h = (unsigned)(wx * 374761393) ^ (unsigned)(wy * 668265263)
                   ^ (unsigned)(wz * 2246822519u);
        h ^= h >> 15; h *= 2654435761u; h ^= h >> 13;

        // Uno de cada ocho aproximadamente. Suficiente para que se vean
        // manchas de flores por el prado, pero sin que el campo entero
        // aparezca florido, que se veria artificial.
        if ((int)(h % 100u) >= 12) return 0;

        // cara 0 = arriba; 2..5 = los cuatro costados.
        if (cara == 0) return getTexture("Bloque de Pasto Up v1.png");
        return getTexture("Bloque de Pasto v1.png");
    }
    GLuint getTexturaRaices(BlockType suelo, BlockType encima, int wx, int wz,
                            int dirTronco = -1);

    // ⭐ LA MISMA RESPUESTA, SIN PASAR POR EL std::string
    //
    // getBlockTexture termina llamando a getTexture con el nombre del PNG:
    // construir el string y buscarlo en un std::map<std::string, GLuint>
    // comparando cadenas. El mesher lo pedia UNA VEZ POR CARA VISIBLE,
    // decenas de miles de veces por chunk, para obtener siempre el mismo
    // handle.
    //
    // Aqui se recuerda por (tipo, cara). Solo hay dos texturas que cambian
    // con el tiempo --el agua y el fuego del horno, que devuelven el cuadro
    // de animacion que toca-- y esas se piden siempre en directo. Un 0 (la
    // textura aun no esta cargada) tampoco se recuerda: el mesher lo usa
    // para reintentar mas tarde.
    //
    // Cache por hilo: el mesher corre en tres workers a la vez y un mapa
    // compartido necesitaria mutex. Los handles no cambian nunca (el mapa de
    // texturas solo crece), asi que no hay nada que invalidar.
    GLuint getBlockTextureCache(BlockType type, int face) {
        if (type == BLOCK_WATER || Compuesto::Agua::esAgua(type) ||
            esHornoEncendido(type)) {
            return getBlockTexture(type, face);
        }
        static thread_local std::unordered_map<uint64_t, GLuint> cache;
        static thread_local unsigned generacion = 0;
        if (generacion != g_generacionTexturas.load(std::memory_order_relaxed)) {
            cache.clear(); generacion = g_generacionTexturas.load(std::memory_order_relaxed);
        }
        const uint64_t clave = ((uint64_t)type << 3) | (uint64_t)(face & 7);
        auto it = cache.find(clave);
        if (it != cache.end()) return it->second;
        const GLuint t = getBlockTexture(type, face);
        if (t != 0) cache.emplace(clave, t);
        return t;
    }
    GLuint getBlockTexture(BlockType type, int face);

    // Función auxiliar para determinar si un bloque necesita rotación de textura
    bool needsTextureRotation(BlockType type, int face) {
        // Solo rotar texturas en caras laterales de troncos para variedad
        if (type == BLOCK_WOOD && face >= 2 && face <= 5) {
            return true;
        }
        return false;
    }

    // ⭐ Acceso público a la carga por ruta absoluta.
    // Lo usa ItemTextureManager durante la PRECARGA (nunca en el render).
    // Reutiliza el mismo caché que el resto del sistema, así que un PNG
    // compartido entre bloque e item no se carga dos veces en VRAM.
    GLuint loadItemTextureAbsolute(const std::string& fullPath) {
        return loadTextureFromPath(fullPath);
    }

    // ⭐ NUEVO: Obtener textura de item (busca en carpeta Items/)
    GLuint getItemTexture(BlockType type) {
        // Mapeo de items a texturas en la carpeta Items/
        switch (type) {
            case BLOCK_DIRT_POWDER:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/polvo de tierra.png"));

            case BLOCK_STICK:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/palo.png"));

            case BLOCK_COAL_ITEM:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/carbon.png"));

            case BLOCK_RAW_ZINC:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/Mineral de Zink.png"));

            case BLOCK_RAW_COPPER:
                return loadTextureFromPath(gamePath("resourcepacks/Textures/Items/cobre crudo.png"));

            default:
                // Si no hay textura de item, usar la textura de bloque (cara superior)
                return getBlockTexture(type, 0);
        }
    }

private:
    // Helper: Cargar textura desde path absoluto
    GLuint loadTextureFromPath(const std::string& fullPath);

public:
    // ========================================================================
    // HOJAS GENERATIVAS: VARIANTES A PARTIR DE LOS ESPACIOS VACIOS
    // ========================================================================
    // Una copa hecha con la misma imagen repetida en rejilla se nota: el ojo
    // detecta el patron y el arbol parece un muro de sellos iguales. Este
    // sistema rompe esa repeticion SIN dibujar ninguna textura nueva.
    //
    // La base son los ESPACIOS VACIOS de la propia hoja: entre el 32% y el
    // 48% de cada textura es transparente, y es ahi donde vive el "dibujo".
    // Reordenando donde caen esos huecos se obtienen copas distintas
    // conservando la esencia del bloque.
    //
    // REGLA DE ORO: no se inventa ni un pixel. Cada variante es una
    // PERMUTACION de la textura original:
    //
    //   1) las 8 simetrias del cuadrado (4 giros x 2 reflejos), y
    //   2) un desplazamiento CICLICO en X y en Y.
    //
    // Ambas conservan exactamente la paleta y el numero de huecos, asi que
    // los colores y las propiedades del bloque quedan intactos. Y como el
    // desplazamiento es ciclico (toroidal), la textura sigue teselando
    // consigo misma: no aparecen costuras entre bloques vecinos. Medido: el
    // salto de color maximo en la costura es el mismo que en el original.
    //
    // Con una textura de 16x16 salen 8 * 16 * 16 = 2048 variantes por
    // especie, verificadas todas distintas entre si.
    //
    // Coste: las variantes se generan UNA vez al pedirlas y se quedan
    // cacheadas como cualquier otra textura. No se guarda nada en el chunk:
    // la variante se deduce de la posicion del bloque.
    static constexpr int HOJA_VARIANTES = 2048;

    GLuint getTexturaHojaVariante(const char* base, int variante) {
        // ⭐ DESACTIVADO: las texturas de "Variantes vegetales" se borraron.
        //
        // Esta funcion buscaba ahi las hojas con rama dibujada. Sin los
        // archivos devolvia 0, y una textura 0 se dibuja como basura -- que
        // es lo que se veia en las capturas.
        //
        // Ahora se devuelve 0 EN SEGUIDA y quien llama usa la hoja normal,
        // que sigue existiendo. El generador de variantes se conserva
        // debajo por si se vuelven a anadir las texturas.
        (void)base; (void)variante;
        return 0;
    }
    GLuint getTexturaHojaVarianteDesactivada(const char* base, int variante);

    // Variante que le toca a un bloque de hoja por su posicion. Determinista:
    // el mismo bloque siempre da la misma, asi que la copa no parpadea al
    // reconstruirse el chunk.
    GLuint getTexturaHoja(BlockType tipo, int wx, int wy, int wz) {
        const char* base;
        switch (tipo) {
            case BLOCK_LEAVES_ENCINO: base = "Hojas de encino.png"; break;
            case BLOCK_LEAVES_OYAMEL: base = "Hojas de Oyame.png";  break;
            case BLOCK_LEAVES_OCOTE:  base = "Pinus montezumae hojas.png"; break;
            default:                  base = "Hojas de Pino.png";   break;
        }
        unsigned h = (unsigned)(wx * 73856093) ^ (unsigned)(wy * 19349663)
                   ^ (unsigned)(wz * 83492791);
        h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
        return getTexturaHojaVariante(base, (int)(h % (unsigned)HOJA_VARIANTES));
    }
};


// Instancia global del TextureManager
inline TextureManager* g_textureManager = nullptr;

// El programa de terreno (array de texturas + shader). Invalido = el motor
// dibuja por el camino de siempre. Ver render/TerrenoGL.h.
inline Render::ProgramaTerreno g_progTerreno;
// Los dos programas reales (TerrenoGL.h, crearPrograma): g_progTerreno es una
// COPIA del que este en uso. Macizo = sin discard (conserva el early-Z).
inline Render::ProgramaTerreno g_progMacizo, g_progConRecorte;

// ⭐ FPS (2026-12-22): ¿el follaje (Follaje3D) va de UNA cara? Con el shader, si: el
// batch se dibuja sin descarte de caras y el fragmento oscurece el dorso
// (uDorsoFollaje, TerrenoGL.h). La mitad de vertices que las dos copias de antes.
// VOXELWORLD_FOLLAJE_DOS_CARAS=1: las dos copias (A/B). Lo leen el mallador (en
// sus hilos), el pase del terreno y el uniform: tienen que decir lo mismo.
inline bool follajeDeUnaCara() {
    static const bool dosCaras = [] { const char* e = std::getenv("VOXELWORLD_FOLLAJE_DOS_CARAS"); return e && e[0] == '1'; }();
    return !dosCaras && g_progTerreno.valido() && g_progTerreno.uDorsoFollaje >= 0;
}
// ¿Esta textura se dibuja sin descarte de caras en un rango propio? (Ver
// TextureBatch::dosCaras.) Solo el atlas del follaje, y solo de una cara.
inline bool esDeDosCaras(GLuint tex) {
    if (tex == 0 || !g_textureManager || !follajeDeUnaCara()) return false;
    // Se busca una vez por gestor de texturas (si se rehace, se vuelve a buscar).
    static const TextureManager* de = nullptr;
    static GLuint atlas = 0;
    if (de != g_textureManager || atlas == 0) { de = g_textureManager; atlas = g_textureManager->getTexture(Follaje3D::NOMBRE_ATLAS); }
    return atlas != 0 && tex == atlas;
}

// ============================================================================
// SISTEMA DE TEXTURAS DE ITEMS (UI)
// ============================================================================
// Resuelve ItemID -> TextureID sin tocar el disco y sin poder devolver 0.
// Vive fuera de TextureManager a propósito: su ciclo de vida es el de la
// aplicación, así que sobrevive a chunks, cambios de mundo y resize.
inline UI::ItemTextureManager g_itemTextures;

// UI_DEBUG_HOTBAR: muestra ItemID, TextureID y estadísticas de caché.
// Se alterna con F6.
inline bool DEBUG_HOTBAR = false;

// ============================================================================
// EL PERFIL DE ESTA MAQUINA
// ============================================================================
// Se rellena una sola vez al arrancar, en cuanto hay contexto de OpenGL (ver
// main()). Antes de eso lleva valores prudentes, que es lo que corresponde a
// "todavia no se sabe que hardware es esto".
//
// Es global por la misma razon que g_textureManager: lo consultan el mundo, el
// regulador y la niebla, y pasarlo por parametro obligaria a tocar firmas por
// medio motor. Se escribe UNA vez y a partir de ahi solo se lee, asi que no
// tiene el problema de estado compartido mutable que si tiene g_gameState.
inline Render::Perfil g_perfil;

// --- Callbacks que el ItemTextureManager usa para hablar con OpenGL ---
// Se pasan como punteros a función para que el header de UI no dependa de GL.

inline UI::TextureHandle uiLoadTextureCB(void* ctx, const char* path) {
    TextureManager* tm = reinterpret_cast<TextureManager*>(ctx);
    if (!tm || !path) return 0;
    return (UI::TextureHandle)tm->loadItemTextureAbsolute(path);
}

inline UI::TextureHandle uiCreateTextureCB(void* ctx, const unsigned char* rgba,
                                           int w, int h) {
    if (!rgba || w <= 0 || h <= 0) return 0;

    GLuint id = 0;
    glGenTextures(1, &id);
    if (id == 0) return 0;

    // ⭐ Esta funcion hace glBindTexture A PELO (dos veces: la textura nueva y
    // luego 0). El TextureManager cachea cual es la textura activa para
    // ahorrarse binds, y ese cache NO se entera de estos cambios: se queda
    // creyendo que sigue activa la ultima textura del MUNDO cuando en realidad
    // el bind real es 0.
    //
    // Consecuencia: en el frame siguiente el terreno pide esa textura,
    // bindOptimized() responde "ya esta activa" y no hace nada, asi que MUCHOS
    // CHUNKS SE DIBUJAN SIN TEXTURA. Por eso hay que invalidar el cache al
    // terminar.
    TextureManager* tm = reinterpret_cast<TextureManager*>(ctx);

    glBindTexture(GL_TEXTURE_2D, id);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    // ⭐ Con mipmaps: estas texturas se dibujan mucho mas pequenas de lo que
    // miden (iconos de la hotbar), y sin ellos salian con dientes de sierra y
    // centelleaban al moverse.
    bool iconoConMipmaps = false;
    if (Render::pglGenerateMipmap) {
        Render::pglGenerateMipmap(GL_TEXTURE_2D);
        iconoConMipmaps = (glGetError() == GL_NO_ERROR);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    iconoConMipmaps ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    // GL_CLAMP (1.1) en vez de GL_CLAMP_TO_EDGE (1.2): los headers de
    // OpenGL de Windows solo declaran hasta 1.1. Para una textura 16x16
    // dibujada con UV exactas 0..1 el resultado es equivalente.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glBindTexture(GL_TEXTURE_2D, 0);

    // El bind real quedo en 0: sincronizar el cache o el mundo se quedara sin
    // texturas (ver comentario de arriba).
    if (tm) tm->invalidateBindCache();

    return (UI::TextureHandle)id;
}

// ============================================================================
// SISTEMA DE CHUNKS
// ============================================================================

// ============================================================================
// NEXT-GEN LIGHTING SYSTEM - RGB COLORED LIGHTING + SKYLIGHT + TORCHLIGHT
// ============================================================================

// Estructura de luz optimizada con bitfields (5 bits por canal)
// Total: 16 bits (2 bytes) por voxel
struct LightVoxel {
    uint16_t sunlight   : 5;  // 0-31 (usamos 0-18)
    uint16_t torchlight : 5;  // 0-31 (usamos 0-18)
    uint16_t red        : 2;  // 0-3 (RGB reducido para ahorrar espacio)
    uint16_t green      : 2;  // 0-3
    uint16_t blue       : 2;  // 0-3

    LightVoxel() : sunlight(0), torchlight(0), red(0), green(0), blue(0) {}

    // Obtener luz total (max de sunlight y torchlight)
    uint8_t getTotalLight() const {
        return (sunlight > torchlight) ? sunlight : torchlight;
    }

    // Obtener color de luz (0.0 - 1.0)
    void getLightColor(float& r, float& g, float& b) const {
        if (torchlight > 0) {
            // Luz de antorcha tiene color
            r = red / 3.0f;
            g = green / 3.0f;
            b = blue / 3.0f;
        } else {
            // Luz solar es blanca
            r = g = b = 1.0f;
        }
    }
};

const int CHUNK_SIZE = 16;
// ============================================================================
// ⭐ LA ALTURA DEL MUNDO: DE 128 A 512
// ============================================================================
// Cuatro veces mas alto. Lo que esto permite, que antes no cabia:
//
//   - MONTANAS DE VERDAD. Con 128 el techo blando estaba en 96 y el duro en
//     124, asi que una cordillera se comprimia contra el limite y todas las
//     cimas acababan a la misma cota.
//   - CUEVAS PROFUNDAS. Los pisos del sistema karstico tenian ~60 bloques
//     utiles entre la superficie y la bedrock.
//   - CIELO PARA VOLAR. 128 se alcanzan en unos segundos en creativo.
//
// ----------------------------------------------------------------------------
// POR QUE 512 Y NO 22.000
// ----------------------------------------------------------------------------
// Se pidieron 11.000 en cada sentido. No cabe, y no por pereza:
//
//   - `lightData` es un array POR CHUNK de LightVoxel (2 bytes). A 22.000 de
//     alto son 11 MB por columna; con 81 columnas cargadas, ~900 MB SOLO de
//     luz.
//   - `computeSkylight` declara su mapa de costes EN LA PILA. A 22.000 serian
//     5,6 MB por llamada: desbordamiento inmediato (el hilo tiene 1 MB).
//   - El flood-fill empaqueta la celda en 32 bits con 7 para Y. Con 22.000
//     harian falta 15, y hay que rehacer el empaquetado entero.
//
// 512 es el punto donde todo eso sigue siendo barato: lightData pasa de 64 KB
// a 256 KB por chunk -- cuatro veces mas, pero sobre una base pequeña -- y el
// mapa de costes de la pila se saca al heap (ver computeSkylight).
//
// Si algun dia hace falta mas, el camino esta abierto: lo unico que ata el
// numero es que `lightData` sea dueño de la columna entera. Cuando eso se
// mueva a los subchunks (que solo existen si tienen bloques), la altura deja
// de costar memoria y puede subir tanto como se quiera.
//
// ----------------------------------------------------------------------------
// ⚠️ ESTO ES FORMATO DE DISCO
// ----------------------------------------------------------------------------
// `BLOCKS_BYTES` se deriva de aqui, y es el tamaño del volcado que se escribe
// en cada chunk. Un mundo guardado con 128 tiene UN CUARTO de los bytes que
// espera la version nueva. La migracion vive en getOrCreateChunk: detecta el
// tamaño viejo y coloca esas 128 capas en la parte BAJA del mundo nuevo,
// dejando aire encima. Ver el comentario de ALTURA_LEGACY.
const int CHUNK_HEIGHT = 512;
const int SUBCHUNK_HEIGHT = 16; // ⭐ Altura de cada subchunk
const int SUBCHUNKS_PER_CHUNK = CHUNK_HEIGHT / SUBCHUNK_HEIGHT; // 512 / 16 = 32 subchunks

// La altura que tenian los mundos guardados antes de este cambio. Se conserva
// para poder reconocer y migrar sus chunks; no se usa para nada mas.
const int ALTURA_LEGACY = 128;

// ⭐⭐⭐ INCLUIR SISTEMA DE PALETAS ⭐⭐⭐
#include "PalettedStorage.h"

// Bytes que ocupan en la GPU las mallas de los chunks (sus vboUnico). Solo el hilo
// principal los toca. MEDIDO con esto el A/B del follaje (FollajeArbol.h, 2026-12-21).
inline long long g_bytesMallasGPU = 0;

struct Chunk {
    Vec3i position;

    // ⭐⭐⭐ SISTEMA DE PALETAS: SubChunks con compresión de paleta.
    // ÚNICA fuente de verdad de los bloques. Antes convivía con un array
    // crudo blocks[16][128][16] (128 KB por chunk) que solo era un espejo de
    // escritura y el buffer del guardado: getBlock() ya leía únicamente de
    // aquí. El guardado/carga usa ahora exportBlocks/importBlocks, que
    // producen exactamente el mismo layout que tenía el array, así que el
    // formato en disco no cambia y los mundos existentes siguen cargando.
    std::vector<PalettedSubChunk> subchunks; // 16 subchunks de 16x16x16

    LightVoxel lightData[CHUNK_SIZE][CHUNK_HEIGHT][CHUNK_SIZE]; // NEXT-GEN LIGHTING

    // Bytes del volcado crudo de bloques (el formato de guardado de siempre)
    static constexpr size_t BLOCKS_BYTES =
        sizeof(BlockType) * CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE;

    // VBO OPTIMIZATION: Múltiples VBOs por textura para renderizado correcto
    struct TextureBatch {
        // ⭐ UN SOLO VBO, ENTRELAZADO. Antes habia tres.
        //
        // `colorVBO` y `uvVBO` sobrevivieron a la migracion al formato
        // entrelazado como fantasmas: se creaban con glGenBuffers, se
        // validaban en cuatro sitios y se liberaban en seis, pero NUNCA
        // recibian un glBufferData ni se pasaban a un puntero de atributo. El
        // render dibuja exclusivamente desde `vbo` con
        // glInterleavedArrays(GL_T2F_C4F_N3F_V3F), que ya lleva UV y color
        // dentro.
        //
        // O sea: dos nombres de buffer reservados en el driver por cada batch,
        // con ~1.000 batches por frame, para no contener nada. Quitarlos elimina
        // dos glGenBuffers y dos glDeleteBuffers por batch en cada remallado.
        // ⭐ YA NO HAY UN BUFFER POR BATCH: HAY UNO POR CHUNK.
        //
        // Medido en esta maquina: el pase opaco costaba 9 µs por batch, y no
        // eran los binds de textura (agruparlos o no solo movia 0,8 ms de
        // 4,4). Eran las ~8 llamadas al driver que hacen glBindBuffer +
        // glInterleavedArrays, que hay que repetir EN CADA batch porque los
        // punteros de vertice cuelgan del buffer que este atado al llamarlos.
        //
        // Con toda la geometria del chunk en un solo buffer, esas 8 llamadas
        // se pagan una vez por chunk (35 veces) en lugar de una por batch
        // (401). El batch pasa a ser un RANGO dentro de ese buffer.
        int primerVertice;   // primer vertice del rango, dentro del VBO del chunk
        int vertexCount;     // cuantos vertices ocupa
        GLuint texture;

        // ⭐ ¿Este rango se dibuja con el array de texturas?
        //
        // Si es true, junta varias texturas y cada vertice lleva la suya en
        // su byte de capa: se dibuja con el shader y sin tocar el bind de
        // textura. Si es false, es un rango de UNA textura y se dibuja por el
        // camino de siempre. Ver render/TerrenoGL.h.
        bool porCapa = false;

        // ⭐ FPS (2026-12-22): ¿se dibuja SIN descarte de caras? El follaje de una
        // cara (follajeDeUnaCara): al fundir los rangos de un chunk todo lo recortado
        // iba junto y con el descarte puesto (la mitad de las tarjetas no se veia), asi
        // que va en su propio rango, marcado.
        bool dosCaras = false;

        // ⭐ ¿Este batch es agua/lava (se dibuja en el pase con blending)?
        //
        // Antes el render lo deducia comparando el ID de textura del batch
        // con getWaterTexture(). Eso es fragil: el mesher guarda el FRAME
        // ANIMADO del agua (getCurrentWaterFrame) mientras que el render
        // comparaba con la textura BASE ("Agua.gif"). En cuanto ambas dejan
        // de coincidir —basta con que la animacion tenga mas de un frame— el
        // agua no se reconoce como transparente y se dibuja en el pase
        // OPACO: aparecen placas azules solidas tapando el terreno.
        //
        // El tipo de bloque es el dato real, asi que se guarda al construir
        // el mesh y el render ya no tiene que adivinar nada.
        bool transparente;

        // ⭐ ¿Su textura tiene zonas que hay que RECORTAR (GL_ALPHA_TEST)?
        //
        // Distinto de `transparente`: eso es agua/lava, que se MEZCLA y va en
        // el pase 2. Esto es hierba, ramas o nopal: opacos donde pintan, pero
        // con fondo vacio en el PNG.
        //
        // El pase opaco dibuja con el test de alfa apagado (deja trabajar al
        // early-Z) y solo lo enciende para los batches con esta marca. Sin
        // ella habria que dejarlo encendido siempre y se perderia el early-Z
        // en todo el terreno.
        bool recortado;

        TextureBatch() : primerVertice(0), vertexCount(0), texture(0),
                         porCapa(false), transparente(false), recortado(false) {}

        // Sin destructor: un batch ya no posee ningun recurso de OpenGL. El
        // buffer es del chunk (vboUnico) y lo libera el.
    };

    std::vector<TextureBatch*> batches;  // Un rango por cada textura usada

    // La luz del sol con la que se horneo la malla que se esta dibujando.
    float solMallado = 1.0f;

    // El buffer con TODA la geometria del chunk. 0 = todavia no hay malla.
    // Solo lo tocan el hilo principal y solo con contexto de GL.
    GLuint vboUnico = 0;
    size_t bytesVbo = 0;   // lo que ocupa (para g_bytesMallasGPU)

    // Suelta la malla del chunk: los rangos y el buffer de la GPU.
    // Tiene que llamarse desde el hilo principal (borra un buffer de GL).
    void liberarMalla() {
        for (auto* b : batches) delete b;
        batches.clear();
        if (vboUnico) {
            glDeleteBuffers(1, &vboUnico);
            vboUnico = 0;
            g_bytesMallasGPU -= (long long)bytesVbo;
            bytesVbo = 0;
        }
    }

    bool needsRebuild;
    // VHFE: el agua de este chunk cambio de volumen y todavia no se ha pedido
    // el remallado (se pide espaciado: ver World::updateWaterFlow).
    bool aguaSucia = false;
    double aguaRemalladaEn = 0.0;
    bool isGenerated;
    bool needsLightUpdate;
    std::atomic<bool> isUpdatingMesh;  // ⭐ Flag para prevenir renderizado durante actualización
    bool waitingForNeighbors;  // ⭐ CRITICAL: Chunk esperando vecinos antes de construir mesh
    bool isModified;  // ⭐ Flag para saber si el chunk fue modificado por el jugador
    std::atomic<bool> isBeingGenerated;  // ⭐ Flag para prevenir liberación durante generación async
    int buildRetries;  // ⭐⭐⭐ Contador de reintentos de construcción

    // ⭐ Esperas por vecinos ANTES de encolar a un worker. Contador aparte.
    //
    // No se reutiliza buildRetries a proposito: ese ya lleva TRES frenos
    // distintos (espera de vecinos dentro del mesher, textura ausente, y el
    // rescate de subirMallaAGPU que se rinde a los 8). Sumarle un cuarto
    // significaria que esperar a un vecino acerca al chunk al limite de "no
    // pudo mallarse tras 8 intentos", que es otra cosa y ademas emite error.
    int esperasVecinos = 0;
    int framesConCandado;  // Frames seguidos con isUpdatingMesh puesto y sin mesh

    // ========================================================================
    // ⭐ REVISION DEL CONTENIDO: QUE EDICION VIO LA MALLA QUE SE ESTA HACIENDO
    // ========================================================================
    // BUG QUE ESTO CORRIGE: colocar un nivel y romperlo INMEDIATAMENTE dejaba
    // el bloque de debajo dibujado con la geometria vieja, y ahi se quedaba.
    //
    // LA CARRERA, PASO A PASO:
    //
    //   1. El jugador coloca el nivel  -> needsRebuild = true, y el chunk se
    //      encola a un worker.
    //   2. El worker coge el encargo y saca su FOTO de los bloques. Esa foto
    //      incluye el nivel.
    //   3. El jugador rompe el nivel   -> setBlock -> needsRebuild = true otra
    //      vez. Pero el worker ya tiene su foto: la malla que esta
    //      construyendo describe un mundo que ya no existe.
    //   4. El worker termina, subirMallaAGPU integra esa malla y al final hace
    //      `needsRebuild = false` SIN MIRAR NADA.
    //
    // El paso 4 borra la peticion del paso 3. El chunk queda en LISTO,
    // needsRebuild en false, y nadie vuelve a pedir el remallado: el nivel roto
    // se sigue viendo hasta que otra cosa invalide el chunk por casualidad.
    //
    // POR QUE NO SE ARREGLA MIRANDO `needsRebuild` EN EL WORKER: ya se intento
    // y es peor. El worker lo IGNORA a proposito (ver la nota larga en
    // buildChunkMesh): respetarlo hacia que el 61% de las mallas de chunks
    // recien tocados se descartaran, porque un mismo chunk entra varias veces
    // en la cola y el encargo de turno encuentra la bandera ya bajada.
    //
    // LA SOLUCION es distinguir las dos preguntas, que no son la misma:
    //
    //   needsRebuild  -> "hay trabajo pendiente"     (del hilo principal)
    //   revision      -> "QUE version del contenido" (viaja con el encargo)
    //
    // `revision` sube en cada escritura de bloque. El worker se lleva anotada
    // la que vio, y al integrar solo se baja `needsRebuild` si coincide. Si no
    // coincide, la malla se INTEGRA IGUAL --es mejor que la que hay-- pero la
    // bandera se queda puesta y el chunk se remalla con el contenido de verdad.
    //
    // Asi se conservan las dos propiedades: el worker nunca tira trabajo hecho,
    // y ninguna edicion del jugador se pierde.
    uint32_t revision = 0;

    // ========================================================================
    // ⭐ BIOMA POR COLUMNA: PARA QUE EL PASTO TENGA EL COLOR DE SU BIOMA
    // ========================================================================
    // 256 bytes por chunk (16x16 de uint8_t). Se rellena al generar, donde el
    // bioma YA esta calculado -- `columns[x][z].biome` -- asi que no cuesta
    // ni una evaluacion de ruido extra.
    //
    // POR QUE POR COLUMNA Y NO UNO POR CHUNK. Un chunk mide 16 bloques y las
    // fronteras entre biomas lo cruzan por la mitad continuamente. Con un solo
    // bioma por chunk, el color del pasto daria un salto CUADRADO de 16x16 en
    // cada frontera -- se verian los chunks, que es justo lo que ningun motor
    // quiere que se vea.
    //
    // POR QUE EN EL CHUNK Y NO CONSULTANDO EL GENERADOR AL MALLAR. El mesher
    // corre en WORKERS. GetBiomeAt() es const y solo hace ruido, asi que
    // llamarlo seria seguro, pero cuesta una evaluacion de clima completa por
    // consulta y el mesher pregunta una vez por CARA. Teniendolo aqui es una
    // lectura de un array.
    //
    // NO SE GUARDA EN DISCO, y es deliberado: el bioma es funcion determinista
    // de la semilla y la posicion, asi que al recargar un mundo se recalcula
    // identico. Guardarlo seria ocupar espacio para repetir un dato que ya se
    // sabe. Los chunks cargados de disco lo rellenan en la carga.
    uint8_t biomaColumna[CHUNK_SIZE][CHUNK_SIZE] = {};

    // La revision que tenia el chunk cuando se encolo el encargo que esta
    // ahora mismo en vuelo. La escribe el hilo principal al encolar y la lee
    // al integrar, asi que no necesita ser atomica: el candado
    // (isUpdatingMesh) garantiza que solo hay un encargo en vuelo por chunk.
    uint32_t revisionEnVuelo = 0;

    // ⭐ ESTA MALLA SE HIZO CON EL BORDE INCOMPLETO (deuda pendiente).
    //
    // La pone el mesher cuando agota las esperas y malla igual ("mejor visible
    // que invisible"). La geometria del interior es correcta; lo que puede
    // estar mal son las caras de la frontera, que se decidieron contra un
    // vecino que todavia no estaba cargado.
    //
    // Mientras este puesta, el chunk tiene una revision pendiente: en cuanto
    // sus cuatro vecinos esten generados, se remalla UNA vez con la foto buena
    // y la marca se baja. Ver revisarBordesProvisionales.
    //
    // Es lo que convierte "mejor visible que invisible" de una concesion
    // permanente en una PROVISIONAL: se sigue viendo terreno al instante, pero
    // la costura se corrige sola en vez de quedarse.
    bool bordeProvisional = false;

    // ⭐ EL JUGADOR ACABA DE TOCAR ESTE CHUNK.
    //
    // Lo pone `invalidarMalla(c, renuevaEsperas=true)`, que es la ruta por la
    // que pasan romper y colocar bloques. Sirve para UNA cosa: que el remallado
    // de lo que el jugador toca adelante a todo el terreno nuevo que haya en
    // cola.
    //
    // Se limpia en cuanto ese remallado entra (subirMallaAGPU), asi que la
    // marca dura lo que dura la urgencia -- no se queda pegada al chunk.
    //
    // ⚠️ NO es lo mismo que `isModified`. Aquel dice "hay que guardarlo en
    // disco" y se mantiene hasta que se guarda; este dice "el jugador esta
    // mirando este cambio AHORA" y se apaga al primer mallado.
    bool urgentePorJugador = false;

    // TEMPORAL (medicion): cuando se invalido por accion del jugador, para
    // medir cuanto tarda su malla en entrar.
    double tInvalidado = 0.0;

    // ========================================================================
    // ⭐ EL ESTADO EXPLICITO DEL CHUNK (Streaming::Estado)
    // ========================================================================
    // Hasta aqui, "en que punto esta este chunk" habia que deducirlo cruzando
    // SIETE banderas (las de arriba) con TRES conjuntos de World (genInFlight,
    // mallaInFlight, mallaDone). Catorce combinaciones alcanzables, seis con
    // sentido, y las otras ocho son la lista de bugs de chunks atrapados que
    // documentan los comentarios de este archivo.
    //
    // ⚠️ CONVIVE CON LAS BANDERAS, NO LAS SUSTITUYE (todavia).
    //
    // Las banderas siguen mandando sobre el pipeline: quitarlas de golpe
    // significaria reescribir a la vez el mesher, la descarga, el guardado y
    // la luz -- y sin poder bisectar si algo se rompe. El estado se mantiene
    // AL DIA junto a ellas y es lo que leen el vigilante, las metricas y el
    // overlay. Cuando la Fase 2 parta buildChunkMesh, las banderas se van y
    // este campo se queda como unica fuente de verdad.
    //
    // El coste de la convivencia es una linea de marcado en cada transicion;
    // el beneficio es que el vigilante y el diagnostico funcionan YA, y que
    // cada paso siguiente se puede verificar por separado.
    Streaming::Estado estado = Streaming::Estado::DESCARGADO;

    // Cuando se entro en el estado actual (glfwGetTime, segundos).
    //
    // Es lo que le faltaba al vigilante anterior para poder preguntar "¿cuanto
    // lleva este chunk sin avanzar?" sin inventarse una heuristica. Contar
    // frames no vale: a 200 FPS y a 20 FPS el mismo umbral significa cosas
    // distintas, y justo cuando el sistema va mal es cuando mas tardaba en
    // reaccionar.
    double tiempoEstado = 0.0;

    // Reintentos del vigilante (distinto de buildRetries y de esperasVecinos:
    // aquellos frenan el mallado, este cuenta rescates por trabajo perdido).
    int rescatesVigilante = 0;

    // ⭐ VERSION PARA CANCELAR TRABAJO OBSOLETO (§14, §55).
    //
    // Se incrementa cada vez que el chunk se invalida o se recicla del pool.
    // Los trabajos en vuelo llevan copia de la version con la que salieron;
    // al volver, si no coincide, el resultado se tira sin aplicarlo.
    //
    // Es lo que hace segura la cancelacion: sin esto, cancelar un trabajo
    // significa o esperar a que termine (bloquea) o arriesgarse a que un
    // resultado viejo pise datos nuevos. Con un contador, el trabajo obsoleto
    // se reconoce y se descarta al llegar.
    uint32_t version = 0;

    void cambiarEstado(Streaming::Estado nuevo, double ahora) {
        if (estado == nuevo) return;
        estado = nuevo;
        tiempoEstado = ahora;
    }

    // ⭐ ¿HAY FOLLAJE DE OCOTE AQUI DENTRO?
    //
    // Lo pone el mesher al construir la malla, que es cuando ya esta
    // recorriendo los bloques de todas formas: enterarse sale GRATIS ahi y
    // costaria 32.768 lecturas preguntarlo aparte.
    //
    // Sirve para que el refresco del follaje (ver actualizarHojasQueSeMueven)
    // pueda descartar de un vistazo los chunks sin una sola acicula, que en un
    // mundo normal son casi todos. Sin esto, andar por el desierto remallaria
    // nueve chunks por paso para no cambiar ni un vertice.
    bool tieneAciculas;
    // ⭐ LA HIERBA 3D (MataPasto.h): con que anillo de detalle se hizo la malla
    // (-1 = sin mallar) y si tiene alguna mata. World::actualizarDetalleMata
    // rehace el chunk cuando el jugador lo cambia de anillo.
    std::atomic<int> nivelMata{-1};
    bool tieneMata = false;
    // ⭐ EL CESPED DENSO (render/CespedDenso.h): los bloques de pasto del
    // anillo cercano, 8 floats cada uno (x, y de la cara de arriba, z, lados al aire, y el
    // color con la luz ya puesta). Lo escribe el mallador (otro hilo) y lo lee
    // el render: por eso el candado.
    std::mutex cespedMutex;
    std::vector<float> cesped;
    // ⭐ EL MUSGO Y LAS ENREDADERAS (render/MusgoGPU.h): una instancia de 12 floats
    // por cara cubierta. Mismo candado que el cesped.
    std::vector<float> musgo;
    // ⭐ 2026-12-06, PEDIDO: "que se actualice a la misma velocidad de un bloque en un
    // chunk". El mallador deja aqui lo nuevo y subirMallaAGPU lo pasa a `cesped` y
    // `musgo` en el MISMO instante en que cambia la malla: el pasto aparece, se va o
    // cambia con su bloque, sin un cuadro de adelanto ni de retraso.
    std::vector<float> cespedNuevo, musgoNuevo;
    bool cespedPendiente = false;
    double cespedNace = -1.0;   // cuando aparecio su cesped (crece desde el suelo, sin golpe)

    Chunk(Vec3i pos) : position(pos),
                       needsRebuild(true), isGenerated(false), needsLightUpdate(false),
                       isUpdatingMesh(false), waitingForNeighbors(false), isModified(false),
                       isBeingGenerated(false), buildRetries(0), esperasVecinos(0),
                       framesConCandado(0),
                       tieneAciculas(false) {
        // ⭐ INICIALIZAR SUBCHUNKS CON PALETAS (todos empiezan con BLOCK_AIR)
        subchunks.reserve(SUBCHUNKS_PER_CHUNK);
        for (int i = 0; i < SUBCHUNKS_PER_CHUNK; i++) {
            subchunks.emplace_back(static_cast<BlockType>(BLOCK_AIR)); // Subchunk optimizado: paleta de 1 elemento = 0 bits!
        }

        // Luz a cero (computeSkylight la sobrescribe entera al generar/cargar)
        for (int x = 0; x < CHUNK_SIZE; x++) {
            for (int y = 0; y < CHUNK_HEIGHT; y++) {
                for (int z = 0; z < CHUNK_SIZE; z++) {
                    lightData[x][y][z] = LightVoxel();
                }
            }
        }
    }

    ~Chunk() {
        // VBO CLEANUP: los rangos y el buffer del chunk
        liberarMalla();
    }

    // ⭐⭐⭐ OPTIMIZADO: Usar subchunks con paletas
    BlockType getBlock(int x, int y, int z) const {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_HEIGHT || z < 0 || z >= CHUNK_SIZE)
            return BLOCK_AIR;

        // Calcular qué subchunk contiene este bloque
        int subchunkIndex = y / SUBCHUNK_HEIGHT; // 0-15
        int localY = y % SUBCHUNK_HEIGHT;        // 0-15

        return subchunks[subchunkIndex].getBlock(x, localY, z);
    }

    // ⭐⭐⭐ OPTIMIZADO: Usar subchunks con paletas
    void setBlock(int x, int y, int z, BlockType type) {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_HEIGHT || z < 0 || z >= CHUNK_SIZE)
            return;

        // Verificar si realmente cambió
        BlockType oldType = getBlock(x, y, z);
        if (oldType == type) return; // No cambió

        // Calcular qué subchunk modificar
        int subchunkIndex = y / SUBCHUNK_HEIGHT;
        int localY = y % SUBCHUNK_HEIGHT;

        // Actualizar en el subchunk con paleta
        subchunks[subchunkIndex].setBlock(x, localY, z, type);

        needsRebuild = true;  // Rebuild porque cambió
    }

    // VHFE: agua que cambia de volumen. Se escribe SIN pedir el remallado: un
    // liquido que corre cambia en cada paso y remallar el chunk cada vez era
    // lo mas caro. Quien llama apunta el chunk y el mundo lo remalla espaciado.
    void ponerAguaSinRemallar(int x, int y, int z, BlockType type) {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_HEIGHT || z < 0 || z >= CHUNK_SIZE) return;
        subchunks[y / SUBCHUNK_HEIGHT].setBlock(x, y % SUBCHUNK_HEIGHT, z, type);
        aguaSucia = true;
    }

    // ⭐ VOLCADO CRUDO PARA GUARDAR/CARGAR
    // Mismo layout [x][y][z] que tenía el antiguo array blocks[][][], para
    // que el formato en disco no cambie: un save escrito con el array se lee
    // con esto y viceversa. El buffer debe medir BLOCKS_BYTES.
    void exportBlocks(BlockType* out) const {
        size_t i = 0;
        for (int x = 0; x < CHUNK_SIZE; x++)
            for (int y = 0; y < CHUNK_HEIGHT; y++)
                for (int z = 0; z < CHUNK_SIZE; z++)
                    out[i++] = getBlock(x, y, z);
    }

    void importBlocks(const BlockType* in) {
        size_t i = 0;
        for (int x = 0; x < CHUNK_SIZE; x++)
            for (int y = 0; y < CHUNK_HEIGHT; y++)
                for (int z = 0; z < CHUNK_SIZE; z++) {
                    subchunks[y / SUBCHUNK_HEIGHT].setBlock(x, y % SUBCHUNK_HEIGHT, z, in[i++]);
                }
        // needsLightUpdate = true;  // DESHABILITADO PARA 60 FPS
    }

    // ⭐ ILUMINACIÓN REACTIVADA (skylight por chunk)
    //
    // Esto devolvía la constante 18 ("LUZ FIJA MAXIMA") desde un intento
    // antiguo de subir FPS. La luz vuelve a ser real, pero solo el SUNLIGHT:
    // el torchlight nunca se calcula todavía, y su lightData contiene basura
    // de pool, así que leerlo (el max original) pintaría valores arbitrarios.
    //
    // El skylight se calcula por columna DENTRO del chunk (computeSkylight):
    // no toca ningún otro chunk, así que es seguro llamarlo desde los hilos
    // de generación.
    uint8_t getLightLevel(int x, int y, int z) const {
        return getSunlight(x, y, z);
    }

    // ¿Deja pasar la luz del cielo SIN atenuar? Aire y agua sí; también la
    // decoración de 1 bloque (hierba alta, flores), que de contar como sólida
    // dejaría un parche oscuro bajo cada planta.
    //
    // Las hojas NO están aquí: son un caso intermedio y se tratan aparte en
    // lightCost(), porque filtran la luz en vez de dejarla pasar o cortarla.
    static bool skyTransparent(BlockType b) {
        // Un bloque COMPUESTO es una planta abierta: entre el tronco, las
        // hojas y las puntas queda hueco de sobra, asi que el sol la
        // atraviesa igual que a cualquier vegetacion. De contarla como maciza
        // dejaria un parche de sombra cuadrado a sus pies.
        if (Compuesto::esCompuesto(b)) return true;

        // Bloques que no llenan su voxel: la luz del cielo los atraviesa.
        // La raiz ENORME (16 px) llena el voxel entero, asi que corta el sol
        // como un bloque macizo. Las mas finas si lo dejan pasar.
        if (esRaiz(b)) return grosorRaiz(b) < 16;

        // ⭐ LOS NIVELES PARCIALES DEJAN PASAR EL SOL
        //
        // Aqui estaba el bug de que un nivel SOMBREABA al de al lado. Un
        // nivel ocupa de 3 a 13 px, asi que por encima le sobra hueco: la
        // luz del cielo entra igual. Al no estar en esta lista se le trataba
        // como un bloque macizo, su celda se quedaba a oscuras, y como la
        // luz de las caras se toma del vecino, ese bloque negro se la
        // pasaba al de al lado.
        //
        // El nivel 8 no entra: ese SI llena el voxel y corta el sol, como
        // cualquier bloque entero.
        if (esNivelParcial(b)) return true;

        // Lo mismo para una celda de VARIAS capas (mixta o pila) que no
        // llega al techo: le sobra hueco por arriba y el sol entra. Llena
        // corta el sol como un bloque entero.
        if (esCeldaDeCapas(b)) return octavosOcupados(b) < 8;

        return b == BLOCK_AIR || b == BLOCK_WATER ||
               b == BLOCK_TALLGRASS || b == BLOCK_ORANGE_FLOWER ||
               Compuesto::Flor::esFlor(b) || Mineral::esCristal(b) ||
               // El tallo de ixtle NO: es macizo y corta el sol como
               // cualquier bloque de suelo.
               esIxtleHoja(b) || b == BLOCK_IXTLE_PUNTA ||
               esCompartido(b) || esGuijarro(b) ||
               isRama(b) ||
               esCladodio(b) || esNopalDeCastilla(b) ||
               b == BLOCK_NOPAL_MOJADO || b == BLOCK_NOPAL_TIRAS ||
               b == BLOCK_NOPAL_SIN_BABA || b == BLOCK_NOPAL_BABA ||
               esPiezaPosada(b) || esTuna(b);
    }

    // ========================================================================
    // FOLLAJE: TRANSMISIÓN PARCIAL DE LUZ
    // ========================================================================
    // Las hojas no son ni opacas ni transparentes: filtran la luz.
    //
    // La luz atraviesa una capa de hojas perdiendo LEAF_ATTENUATION niveles.
    // Como la pérdida es POR CAPA y se acumula, el resultado es exactamente
    // el efecto pedido:
    //
    //   1 capa de hojas  -> 18-3 = 15  (sombra tenue, casi claro)
    //   2 capas          -> 12         (visiblemente más oscuro)
    //   3 capas          -> 9          (penumbra)
    //   4 capas          ->  6         (oscuro)
    //   6 capas          ->  0         (opaco: el centro de una copa densa)
    //
    // Es decir: la luz sigue pasando siempre, pero cuantas más hojas haya
    // apiladas, más difuminada llega, hasta apagarse en el corazón de una
    // copa muy densa. Esa gradación es lo que produce la luz moteada bajo un
    // árbol en vez de una sombra plana.
    //
    // El valor 3 está elegido para que una copa normal (2-3 capas) quede en
    // penumbra agradable y solo las masas realmente densas lleguen a negro.
    // Con atenuación 1 (como el aire) las hojas no darían sombra apreciable;
    // con 6 o más, una sola capa ya oscurecería demasiado.
    static const uint8_t LEAF_ATTENUATION = 3;

    static bool isFoliage(BlockType b) {
        // ⭐ FALTABAN TRES DE LAS CUATRO VARIANTES DEL OCOTE.
        //
        // Estaba solo BLOCK_LEAVES_OCOTE. Las otras tres --las dos del ocote
        // chino y las dos celdas compartidas hoja+rama-- no entraban aqui, asi
        // que lightCost las mandaba al `return 0` del final: OPACAS.
        //
        // El efecto era exactamente el bug de la luz que se corta: una copa de
        // pino proyectaba la sombra de un bloque MACIZO, apagando por completo
        // todo lo que tuviera debajo, en vez de filtrar la luz como hace un
        // follaje poroso. Y como la copa del ocote es la mas tupida del motor,
        // era donde mas se notaba.
        //
        // Se usa el predicado que ya existe para reconocerlas todas, en vez de
        // listarlas otra vez: si manana se añade otra variante, entra sola.
        if (Acicula_esFollajeOcote(b)) return true;

        // ⭐ 2026-12-20: Y LAS OTRAS NUEVE (patula, pinonero, de las alturas,
        // pseudostrobus, mezquite, dalbergia, campeche, parkinsonia, guayacan).
        // Faltaban aqui, asi que caian al `return 0` de lightCost: OPACAS, la
        // sombra de un cubo macizo -- el mismo bug que el comentario de arriba
        // cuenta del ocote. Ahora que la copa es follaje de ramas y hojas
        // (FollajeArbol.h), filtra la luz como todas: bajo un mezquite hay
        // sombra (3 niveles por capa), no noche.
        return esHojaDeArbol(b);
    }

    // Coste de atravesar este bloque, en niveles de luz.
    // 0 = no atraviesa (bloque sólido); 1 = aire; LEAF_ATTENUATION = hojas.
    // ========================================================================
    // ATENUACION PROPORCIONAL AL VOLUMEN REAL DEL BLOQUE
    // ========================================================================
    // Un bloque macizo corta la luz del todo (coste 0 = opaco). El aire no
    // atenua nada (coste 1). Pero las ramas y el nopal no son ni una cosa ni
    // la otra: SI son solidos —el jugador choca con ellos— pero solo ocupan
    // una parte del voxel, asi que la luz les pasa por al lado.
    //
    // El coste sale de la fraccion del voxel que ocupan:
    //
    //   RAMA      4/16 de lado -> (4/16)^3 = 1.6% del volumen -> casi nada
    //   CLADODIO  losa de 5/16 -> ~27% de la seccion -> atenua un poco
    //   HOJAS     llenan el voxel pero son porosas -> LEAF_ATTENUATION (3)
    //
    // Asi la iluminacion es la de un bloque normal, pero ADAPTADA A SU FORMA:
    // una rama proyecta la sombra de una rama, no la de un cubo.
    static uint8_t lightCost(BlockType b) {
        if (isFoliage(b)) return LEAF_ATTENUATION;

        // ⭐ EL MAGUEY DA SOMBRA SEGUN LO GRANDE QUE SEA
        //
        // Sin esto caia al final y se trataba como aire (coste 1): un
        // productor de dos metros no proyectaba mas sombra que un brote
        // recien salido, y se veia raro tener una planta enorme encima de un
        // suelo a plena luz.
        //
        // Como la roseta es abierta -- entre hoja y hoja se ve el cielo -- no
        // llega a cortar el sol del todo ni siquiera la mas grande: atenua,
        // que es lo que hace una planta de verdad.
        if (Compuesto::esCompuesto(b)) {
            if (Compuesto::familiaDe(b) == Compuesto::FAM_MAGUEY) {
                const uint16_t e = Compuesto::Maguey::etapaDe(b);
                if (e >= Compuesto::Maguey::MADURO) return 3;  // copa densa
                if (e >= Compuesto::Maguey::ADULTO) return 2;
                return 1;                                      // brote y joven
            }
            return 1;
        }

        // Rama: 4x4 pixeles de seccion. Ocupa tan poco que la luz la rodea
        // casi por completo; atenua 1, como el aire.
        if (isRama(b)) return 1;
        // RAIZ: la luz se atenua segun SU GROSOR, no por ser raiz.
        //
        // Una raiz fina de 4 px deja pasar casi toda la luz, igual que una
        // rama; una de 16 llena el voxel entero y lo tapa como un bloque
        // macizo. Los grosores intermedios quedan en medio, asi que la sombra
        // que proyecta una raiz se corresponde con lo gruesa que se ve.
        //
        //   4 px  -> 1   (la luz la rodea)
        //   8 px  -> 2   (sombra suave)
        //  12 px  -> 3   (tapa bastante)
        //  16 px  -> 0   (opaca: llena el voxel)
        if (esRaiz(b)) {
            const int g = grosorRaiz(b);
            if (g >= 16) return 0;          // opaca
            if (g >= 12) return 3;
            if (g >= 8)  return 2;
            return 1;
        }

        // Cladodio y fruto: losas de 5/16 de grosor. Tapan mas que una rama
        // pero mucho menos que un cubo, asi que atenuan 2: se nota una sombra
        // suave bajo la penca sin que llegue a oscurecerla.
        if (esCladodio(b) || esNopalDeCastilla(b) ||
            b == BLOCK_NOPAL_MOJADO) return 2;

        // La TUNA es un bulto de 4x4 pixeles: ocupa aun menos que la penca,
        // asi que la luz la rodea igual que a una rama.
        if (esTuna(b)) return 1;

        // El TALLO y la BASE del nopal SI son bloques completos: opacos.
        if (b == BLOCK_NOPAL_TALLO ||
            b == BLOCK_NOPAL_BASE_PASTO || b == BLOCK_NOPAL_BASE_TIERRA ||
            b == BLOCK_NOPAL_BASE_ARENA || b == BLOCK_NOPAL_BASE_T_ARCILLA ||
            b == BLOCK_NOPAL_BASE_A_ARCILLA) return 0;

        if (skyTransparent(b)) return 1;
        return 0;   // opaco
    }
    void recalcularLuzLocal(int cx, int cy, int cz);

    // Skylight del chunk completo, en dos pasadas:
    //
    //  1) VERTICAL: cada columna recibe 18 desde el cielo hasta chocar con un
    //     sólido; debajo, 0. Esto da sombras duras (todo-o-nada).
    //
    //  2) PROPAGACIÓN (flood-fill, estilo Minecraft): la luz se derrama a las
    //     celdas transparentes vecinas perdiendo 1 nivel por bloque. Es lo
    //     que difumina los BORDES de las sombras: bajo un voladizo o la copa
    //     de un árbol la luz entra desde los lados en gradiente (17, 16,
    //     15…) en vez de cortarse en negro de golpe.
    //
    // Todo es LOCAL al chunk (no lee ni escribe vecinos), así que es seguro
    // desde los hilos de generación. El precio: la luz no se derrama a través
    // del borde entre chunks — un gradiente que naciera justo en la frontera
    // se corta ahí. Es la misma concesión que ya hace la generación (leer
    // fuera del chunk = aire) y en la práctica casi no se nota.
    //
    // Sobrescribe TODO el sunlight, así que la basura que un chunk reciclado
    // del pool traiga en lightData da igual. Se llama al final de la
    // generación (en el worker), tras cargar de disco y al modificar un
    // bloque, siempre con los bloques ya definitivos.
    // ⭐ EL TECHO DEL TERRENO: la primera Y por encima de la cual el chunk es
    // puro aire. Sale de la paleta en 32 comparaciones (un subchunk uniforme
    // de aire no tiene nada dentro), y ahorra recorrer las ~400 capas de
    // cielo de un chunk de 512 tanto a la luz como al mesher.
    int techoTerreno() const {
        int yTop = CHUNK_HEIGHT;
        while (yTop > 0) {
            const PalettedSubChunk& sc = subchunks[(yTop - 1) / SUBCHUNK_HEIGHT];
            if (!(sc.isUniform() && sc.getUniformBlock() == BLOCK_AIR)) break;
            yTop -= SUBCHUNK_HEIGHT;
        }
        return yTop;
    }

    // ⭐ EL SUELO DEL TERRENO: la primera Y que NO es aire, contando de abajo.
    //
    // El gemelo de techoTerreno(), y por el mismo motivo: acotar la caja del
    // chunk a lo que de verdad contiene. Arriba sobran las capas de cielo;
    // abajo no sobra casi nada (la bedrock empieza en 0), asi que este suele
    // devolver 0 -- pero no siempre: un chunk que solo contenga la copa de una
    // montana tiene cientos de capas de aire por debajo.
    //
    // Igual de barato: 32 comparaciones sobre la paleta, sin tocar bloques.
    int sueloTerreno() const {
        int yBase = 0;
        while (yBase < CHUNK_HEIGHT) {
            const PalettedSubChunk& sc = subchunks[yBase / SUBCHUNK_HEIGHT];
            if (!(sc.isUniform() && sc.getUniformBlock() == BLOCK_AIR)) break;
            yBase += SUBCHUNK_HEIGHT;
        }
        return yBase;
    }
    void computeSkylight();

    // Obtener sunlight
    uint8_t getSunlight(int x, int y, int z) const {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_HEIGHT || z < 0 || z >= CHUNK_SIZE)
            return 0;
        return lightData[x][y][z].sunlight;
    }

    // Obtener color de luz
    void getLightColor(int x, int y, int z, float& r, float& g, float& b) const {
        // ⭐⭐⭐ COLOR DE LUZ FIJO — BLANCO PURO
        //
        // BUG QUE ESTO CORRIGE (bloques que se ven casi negros):
        // El sistema de iluminación está DESACTIVADO en runtime
        // (processLightingQueue está comentado en el bucle principal), así
        // que `lightData` NUNCA se inicializa ni se calcula: contiene la
        // basura que hubiera en memoria, o los ceros de un chunk reciclado
        // del pool.
        //
        // LightVoxel::getLightColor devuelve `red/3.0f` cuando torchlight>0.
        // Con datos sin calcular eso daba colores arbitrarios y muy oscuros,
        // y el mesher los multiplica por el color del vértice: de ahí que
        // zonas enteras del terreno salieran negras.
        //
        // Mientras la iluminación siga desactivada, el color correcto es
        // blanco puro: deja la textura tal cual, que es justo lo que se
        // espera de un mundo sin luz calculada.
        //
        // Al reactivar el sistema de luz, sustituir por la línea comentada.
        (void)x; (void)y; (void)z;
        r = g = b = 1.0f;
        // lightData[x][y][z].getLightColor(r, g, b);
    }

    // Establecer sunlight
    void setSunlight(int x, int y, int z, uint8_t level) {
        if (x < 0 || x >= CHUNK_SIZE || y < 0 || y >= CHUNK_HEIGHT || z < 0 || z >= CHUNK_SIZE)
            return;
        if (level > 18) level = 18;
        lightData[x][y][z].sunlight = level;
        needsRebuild = true;
    }

    // ⭐ NINGUN BLOQUE EMITE LUZ.
    //
    // Aqui estaban getTorchlight/setTorchlight. Se quitaron con el sistema de
    // iluminacion global (ver World): sin un escritor de torchlight no hay
    // forma de que un bloque ilumine, y el lector (getLightLevel) solo mira
    // el sunlight. `LightVoxel` conserva sus bits para no cambiar el tamano
    // de lightData, pero nada los escribe ni los lee.

    // Legacy: setLightLevel (ahora usa sunlight)
    void setLightLevel(int x, int y, int z, uint8_t level) {
        setSunlight(x, y, z, level);
    }
};


// ============================================================================
// EL CANDADO DEL MALLADO, QUE SE SUELTA SOLO
// ============================================================================
// `isUpdatingMesh` impide dos cosas a la vez: que un chunk se malle dos veces
// en paralelo, y que se dibuje mientras se le cambian los batches. Se toma con
// compare_exchange al entrar en buildChunkMesh y se soltaba A MANO en tres
// puntos distintos.
//
// ----------------------------------------------------------------------------
// POR QUE SOLTARLO A MANO ES UN FALLO ESPERANDO
// ----------------------------------------------------------------------------
// Entre la toma y la suelta hay ~6.400 lineas que reservan vectores de
// vertices, colores y UV para cientos de miles de caras. Cualquier excepcion
// por el camino -- un bad_alloc en un chunk denso es el caso realista -- salta
// por encima de los tres puntos de suelta y deja el candado PUESTO PARA
// SIEMPRE.
//
// Y un candado filtrado no es un detalle cosmetico: cierra LAS DOS salidas del
// chunk a la vez.
//   - no se vuelve a mallar, porque el compare_exchange de la entrada falla
//   - no se dibuja, porque el render salta los chunks con el candado puesto
// El resultado es un agujero permanente en el mundo por el que se ve el
// interior del terreno.
//
// La red que lo salvaba es un vigilante en render() que cuenta 60 frames y
// fuerza la suelta. Eso es un TEMPORIZADOR, no una garantia: actua un segundo
// tarde, y solo si el chunk ademas se quedo sin batches.
//
// ----------------------------------------------------------------------------
// LO QUE HACE ESTE GUARD
// ----------------------------------------------------------------------------
// El destructor de un objeto local se ejecuta SIEMPRE: al salir por return, al
// llegar al final, y tambien cuando una excepcion desenrolla la pila. Con eso
// el candado se suelta solo y las tres sueltas manuales desaparecen.
//
// `entregar()` existe para el unico sitio que necesita conservarlo mas alla
// del guard: el swap de batches del final, que vuelve a armar el candado a
// proposito para protegerse y lo suelta el mismo. A partir de esa llamada el
// guard se desentiende.
//
// Esto ademas es requisito para sacar el mallado a un hilo de trabajo: con
// varios hilos mallando, un candado que se filtra deja de ser un chunk
// invisible y pasa a ser un chunk que nadie puede tocar nunca mas.
// ============================================================================
class GuardMallado {
    Chunk* chunk;
public:
    explicit GuardMallado(Chunk* c) : chunk(c) {}

    // Ni copiar ni mover: es un candado, y duplicarlo lo soltaria dos veces.
    GuardMallado(const GuardMallado&)            = delete;
    GuardMallado& operator=(const GuardMallado&) = delete;

    // A partir de aqui el guard no toca el candado: se hace cargo el llamador.
    void entregar() { chunk = nullptr; }

    ~GuardMallado() {
        if (chunk) chunk->isUpdatingMesh.store(false, std::memory_order_release);
    }
};

// ============================================================================
// JUGADOR CON FISICA DE GRAVEDAD (NO PUEDE FLOTAR)
// ============================================================================

struct Player {
    Vec3 position;
    Vec3 velocity;
    float yaw;
    float pitch;
    bool onGround;
    Vec3 previousPosition;  // Para carga predictiva de chunks
    bool isUnderwater;      // ⭐ NUEVO: Detecta si la cámara está bajo el agua
    bool isInWater;         // ⭐ NUEVO: Detecta si el jugador está tocando agua
    bool isFlying;          // ⭐⭐⭐ NUEVO: Modo vuelo libre en creativo (toggle con V)

    const float WALK_SPEED = 4.3f;
    const float FLY_SPEED = 10.0f;   // ⭐⭐⭐ NUEVO: Velocidad de vuelo (2.3x más rápido)
    const float JUMP_FORCE = 8.0f;
    const float GRAVITY = 20.0f;
    // OBSOLETAS: la física real la lleva PlayerSys::MovementConfig
    // (src/player/PlayerTypes.h), que usa width=0.6 y gestiona además la
    // altura agachado. Estas constantes solo sobreviven porque algunas
    // rutinas de render heredadas las leen; NO definen ya la hitbox.
    const float WIDTH = 0.5f;        // (sin efecto en la física)
    const float HEIGHT = 1.8f;       // (sin efecto en la física)
    const float EYE_HEIGHT = 1.62f;  // (la cámara usa CameraSystem)

    Player() : position(0, 100, 0), velocity(0, 0, 0), yaw(0), pitch(0), onGround(false),
               previousPosition(0, 100, 0), isUnderwater(false), isInWater(false), isFlying(false) {}

    Vec3 getEyePosition() const {
        return position + Vec3(0, EYE_HEIGHT, 0);
    }

    Vec3 getForward() const {
        // Vector forward que DEBE coincidir con glRotatef de OpenGL
        // OpenGL usa: glRotatef(-pitch, 1, 0, 0); glRotatef(-yaw, 0, 1, 0);
        // El vector inicial en OpenGL apunta hacia Z negativo: (0, 0, -1)

        float yawRad = yaw * 3.14159f / 180.0f;
        float pitchRad = pitch * 3.14159f / 180.0f;

        // Fórmula que funciona en la mayoría de direcciones
        Vec3 forward;
        forward.x = -sinf(yawRad) * cosf(pitchRad);
        forward.y = sinf(pitchRad);
        forward.z = -cosf(yawRad) * cosf(pitchRad);

        return forward.normalize();
    }

    Vec3 getMovementForward() const {
        // ⭐⭐⭐ SISTEMA FPS ESTÁNDAR (Minecraft/Quake/Unity)
        // Yaw 0° = Norte (-Z), crece en sentido horario
        float rad = yaw * 3.14159f / 180.0f;

        // W = adelante en dirección de la cámara
        return Vec3(sinf(rad), 0, -cosf(rad));
    }

    Vec3 getMovementRight() const {
        // ⭐⭐⭐ SISTEMA FPS ESTÁNDAR
        // D = derecha perpendicular a forward
        float rad = yaw * 3.14159f / 180.0f;

        return Vec3(cosf(rad), 0, sinf(rad));
    }
};

// ============================================================================
// SISTEMA DE ITEMS E INVENTARIO
// ============================================================================

// Item en el mundo (en el suelo)
struct ItemEntity {
    Vec3 position;
    Vec3 velocity;
    BlockType blockType;
    float lifetime;          // Tiempo de vida (para animación)
    float pickupDelay;       // Delay antes de poder recogerlo
    bool onGround;
    bool isBeingAttracted;   // ⭐ Si está siendo atraído por el jugador
    float floatOffset;       // ⭐ Offset para animación de flotación

    // ⭐ VIDA DE LA HERRAMIENTA QUE VIAJA EN EL SUELO, en medios puntos.
    //
    // Un hacha con 3 golpes de vida que se tira al suelo y se recoge tiene
    // que seguir teniendo 3 golpes. Antes no: el item suelto solo llevaba el
    // TIPO, asi que al recogerlo entraba al inventario como recien fabricada
    // y la durabilidad se reiniciaba sola. Tirar y recoger era una forma
    // gratuita de reparar cualquier herramienta.
    //
    // Se usa el mismo convenio que InventorySlot::vidaMedios para que el
    // valor se pueda pasar de uno a otro sin traducirlo: enteros en medios
    // puntos (el desgaste se cuenta en pasos de 0.5) y 0 = "sin estrenar",
    // que quien la reciba interpreta como vida completa.
    int vidaMedios;

    // ⭐ DEJADO A PROPOSITO (ver ItemsTirados.h): acostado donde el jugador lo
    // puso. No flota, no gira, no va hacia el jugador y no se recoge al pasar:
    // cae, se posa y se amontona con los demas, y se recoge con F. Su
    // `position.y` es su BASE (lo que toca el suelo), no su centro.
    bool tirado = false;
    // Solo el barro dejado (ver BarroAlSol.h): cuanto lo han aplastado (0..1)
    // y los segundos que lleva secandose al sol.
    float aplastado = 0.0f;
    float secado = 0.0f;
    float giro = 0.0f;       // grados, para que no queden todos iguales
    bool enAgua = false;     // ⭐ 2026-12-13: para salpicar SOLO al entrar (ver Chapuzon.h)

    ItemEntity(Vec3 pos, BlockType type, int vida = 0)
        : position(pos), velocity(0, 0, 0), blockType(type),
          lifetime(0), pickupDelay(0.5f), onGround(false),
          isBeingAttracted(false), floatOffset(0), vidaMedios(vida) {}

    void update(float deltaTime, Vec3 playerPos) {
        if (tirado) { lifetime += deltaTime; return; }    // su fisica es la de ItemsTirados
        lifetime += deltaTime;
        floatOffset += deltaTime * 3.0f;  // ⭐ Animación de flotación

        if (pickupDelay > 0) {
            pickupDelay -= deltaTime;
        }

        // ⭐⭐⭐ ATRACCIÓN MAGNÉTICA hacia el jugador
        if (pickupDelay <= 0) {
            Vec3 toPlayer = playerPos - position;
            float distToPlayer = toPlayer.length();

            // Si está dentro del rango de atracción (1.5 bloques)
            if (distToPlayer < 1.5f && distToPlayer > 0.01f) {
                isBeingAttracted = true;

                // ⭐ FUERZA DE ATRACCIÓN: Más fuerte mientras más cerca
                float attractionStrength = 12.0f + (1.5f - distToPlayer) * 8.0f;  // 12-20 según distancia
                Vec3 attractionForce = toPlayer.normalize() * attractionStrength;

                // ⭐ ANULAR GRAVEDAD cuando está siendo atraído
                velocity = attractionForce;

                // ⭐ Movimiento suave - interpolar hacia el jugador
                position = position + velocity * deltaTime;

                // ⭐ No aplicar física normal cuando está siendo atraído
                return;
            } else {
                isBeingAttracted = false;
            }
        }

        // ⭐ FÍSICA NORMAL (solo si NO está siendo atraído)
        // Aplicar gravedad mejorada si no está en el suelo
        if (!onGround && !isBeingAttracted) {
            velocity.y -= 20.0f * deltaTime;  // Gravedad más fuerte para caída más realista

            // Resistencia del aire (drag)
            velocity.x *= 0.98f;
            velocity.z *= 0.98f;
        }

        position = position + velocity * deltaTime;

        // ⭐ FLOTACIÓN SUAVE cuando está en el suelo (como Minecraft)
        if (onGround) {
            // Pequeña oscilación vertical
            float bobAmount = sin(floatOffset) * 0.08f;
            position.y += bobAmount * deltaTime * 2.0f;

            // Fricción en el suelo
            velocity.x *= 0.90f;  // Más fricción para que se detengan más rápido
            velocity.z *= 0.90f;
        }
    }
};

// Slot del inventario

// ============================================================================
// SISTEMA DE PARTÍCULAS (estilo Minecraft)
// ============================================================================

struct Particle {
    Vec3 position;
    Vec3 velocity;
    float r, g, b;
    float life;
    float maxLife;
    float size;

    Particle() : life(0), maxLife(0), size(0.05f) {}

    Particle(Vec3 pos, Vec3 vel, float red, float green, float blue, float lifetime = 1.0f)
        : position(pos), velocity(vel), r(red), g(green), b(blue), life(lifetime), maxLife(lifetime), size(0.05f) {}

    void update(float deltaTime) {
        life -= deltaTime;
        velocity.y -= 9.8f * opF(Opciones::PART_GRAVEDAD) * deltaTime; // Gravedad
        position = position + velocity * deltaTime;
    }

    bool isDead() const {
        return life <= 0;
    }
};

class ParticleSystem {
public:
    std::vector<Particle> particles;

    // Partículas pequeñas mientras se mina (progresivas)
    void spawnMiningParticles(Vec3 blockPos, BlockType blockType) {
        float r, g, b;
        getBlockColor(blockType, r, g, b);

        // Generar 2-4 partículas pequeñas (por PARTICULAS > AL PICAR)
        int count = (int)std::lround((2 + (rand() % 3)) * opF(Opciones::PART_MINAR));
        for (int i = 0; i < count; i++) {
            Vec3 pos = blockPos + Vec3(
                0.3f + (rand() % 100) / 250.0f,
                0.3f + (rand() % 100) / 250.0f,
                0.3f + (rand() % 100) / 250.0f
            );

            Vec3 vel = Vec3(
                ((rand() % 100) - 50) / 100.0f,
                ((rand() % 80) + 20) / 100.0f,
                ((rand() % 100) - 50) / 100.0f
            );

            // Variación de color
            float colorVar = 0.8f + (rand() % 40) / 100.0f;
            echar(pos, vel, r, g, b, colorVar, 0.3f + (rand() % 20) / 100.0f);
        }
    }

    // Una particula con las opciones de PARTICULAS: el impulso, la variedad
    // de color, la duracion y el maximo a la vez.
    void echar(Vec3 pos, Vec3 vel, float r, float g, float b, float colorVar, float vida) {
        const size_t maximo = Opciones::maxParticulas(g_opciones);
        if (maximo && particles.size() >= maximo) return;
        colorVar = 1.0f + (colorVar - 1.0f) * opF(Opciones::PART_COLOR);
        if (colorVar < 0.0f) colorVar = 0.0f;
        const float imp = opF(Opciones::PART_IMPULSO);
        particles.push_back(Particle(pos, Vec3(vel.x * imp, vel.y * imp, vel.z * imp),
                                     (std::min)(1.0f, r * colorVar), (std::min)(1.0f, g * colorVar),
                                     (std::min)(1.0f, b * colorVar), vida * opF(Opciones::PART_VIDA)));
    }

    // Partículas finales cuando se rompe el bloque (explosión)
    void spawnBlockBreakParticles(Vec3 blockPos, BlockType blockType) {
        float r, g, b;
        getBlockColor(blockType, r, g, b);

        // Generar 30-45 partículas (explosión final; por PARTICULAS > AL ROMPER)
        int count = (int)std::lround((30 + (rand() % 16)) * opF(Opciones::PART_ROMPER));
        for (int i = 0; i < count; i++) {
            Vec3 pos = blockPos + Vec3(
                0.3f + (rand() % 100) / 250.0f,
                0.3f + (rand() % 100) / 250.0f,
                0.3f + (rand() % 100) / 250.0f
            );

            Vec3 vel = Vec3(
                ((rand() % 200) - 100) / 100.0f,
                ((rand() % 150) + 50) / 100.0f,
                ((rand() % 200) - 100) / 100.0f
            );

            // Variación de color
            float colorVar = 0.8f + (rand() % 40) / 100.0f;
            echar(pos, vel, r, g, b, colorVar, 0.25f + (rand() % 25) / 100.0f);
        }
    }

    void update(float deltaTime) {
        for (auto& p : particles) {
            p.update(deltaTime);
        }

        // Eliminar partículas muertas
        particles.erase(
            std::remove_if(particles.begin(), particles.end(),
                [](const Particle& p) { return p.isDead(); }),
            particles.end()
        );
    }

    void render() {
        if (particles.empty()) return;

        glPointSize(4.0f * opF(Opciones::PART_TAMANO));
        // RENDER > PARTICULAS REDONDAS: puntos suavizados en vez de cuadrados.
        const bool redondas = opSi(Opciones::PARTICULAS_SUAVES);
        if (redondas) glEnable(GL_POINT_SMOOTH);
        glBegin(GL_POINTS);

        for (const auto& p : particles) {
            float alpha = p.life / p.maxLife;
            glColor4f(p.r, p.g, p.b, alpha);
            glVertex3f(p.position.x, p.position.y, p.position.z);
        }

        glEnd();
        if (redondas) glDisable(GL_POINT_SMOOTH);
        glPointSize(1.0f);
    }
};

#include "Inventory.h"
#include "ui/LibroRecetas.h"       // el libro de recetas: el emparejador, las variantes y el buscador
// El historial del libro: anota un resultado crafteado (definido con el libro).
void libroAnotarCrafteo(const std::string& mundo, BlockType t);

// ============================================================================
// ⭐⭐⭐ SISTEMA DE CRAFTEO 3x3 ⭐⭐⭐
// ============================================================================

// Grid de crafteo 3x3 (9 slots)
struct CraftingGrid {
    static const int SIZE = 9;  // 3x3 = 9 slots
    InventorySlot slots[SIZE];

    // Obtener slot en coordenadas 2D (0-2, 0-2)
    InventorySlot& getSlot(int x, int y) {
        return slots[y * 3 + x];
    }

    const InventorySlot& getSlot(int x, int y) const {
        return slots[y * 3 + x];
    }

    // Limpiar grid
    void clear() {
        for (int i = 0; i < SIZE; i++) {
            slots[i].blockType = BLOCK_AIR;
            slots[i].count = 0;
        }
    }

    // Verificar si el grid está vacío
    bool isEmpty() const {
        for (int i = 0; i < SIZE; i++) {
            if (!slots[i].isEmpty()) return false;
        }
        return true;
    }
};

// Receta de crafteo
struct CraftingRecipe {
    BlockType pattern[9];  // Patrón 3x3 (BLOCK_AIR = cualquier cosa)
    BlockType result;      // Bloque resultante
    int resultCount;       // Cantidad del resultado
    bool shapeless;        // Si es true, ignora posición (ej: 4 wood = 1 planks)

    CraftingRecipe() : result(BLOCK_AIR), resultCount(1), shapeless(false) {
        for (int i = 0; i < 9; i++) pattern[i] = BLOCK_AIR;
    }

    CraftingRecipe(BlockType res, int count, bool shape = false)
        : result(res), resultCount(count), shapeless(shape) {
        for (int i = 0; i < 9; i++) pattern[i] = BLOCK_AIR;
    }
};

// Sistema de crafteo
class CraftingSystem {
private:
    std::vector<CraftingRecipe> recipes;

public:
    CraftingSystem() {
        initializeRecipes();
    }
    void initializeRecipes();

    // Verificar si un grid coincide con una receta
    CraftingRecipe* matchRecipe(const CraftingGrid& grid) {
        for (auto& recipe : recipes) {
            if (matchesRecipe(grid, recipe)) {
                return &recipe;
            }
        }
        return nullptr;
    }

    // Toda la tabla, para el libro de recetas (solo lectura).
    const std::vector<CraftingRecipe>& todas() const { return recipes; }

    // ⭐ EL EMPAREJADOR ESTA EN ui/LibroRecetas.h (coincide), con sus tests.
    // PEDIDO: "esto es el hacha y su nuevo crafteo" -- el hacha volteada
    // izquierda-derecha es la misma hacha. Las recetas CON forma aceptan ahora
    // tambien su espejo (LibroRecetas::ACEPTA_ESPEJO), pero NO moverlas de
    // sitio: la columna distingue la pala del martillo. Las SIN forma, igual.
    // El libro filtra sus imagenes con esta misma funcion: no puede ensenar un
    // orden que la rejilla no acepte.
    static LibroRecetas::Rejilla rejillaDe(const CraftingGrid& grid) {
        LibroRecetas::Rejilla g;
        for (int i = 0; i < 9; i++)
            g[(size_t)i] = grid.slots[i].isEmpty() ? BLOCK_AIR : grid.slots[i].blockType;
        return g;
    }
    static LibroRecetas::Rejilla rejillaDe(const CraftingRecipe& recipe) {
        LibroRecetas::Rejilla p;
        for (int i = 0; i < 9; i++) p[(size_t)i] = recipe.pattern[i];
        return p;
    }

private:
    bool matchesRecipe(const CraftingGrid& grid, const CraftingRecipe& recipe) {
        return LibroRecetas::coincide(rejillaDe(grid), rejillaDe(recipe), recipe.shapeless);
    }
};


// ============================================================================
// CLASE WORLD - GESTION DE CHUNKS Y GENERACION PROCEDURAL
// ============================================================================

// Forward declaration para acceder a GameState en World::render()
struct GameState;
extern GameState* g_gameState;

// TEMPORAL (diagnostico): reparto del coste de la carga sincrona de un chunk.
// Se rellena en getOrCreateChunk y lo imprime updateChunks cuando pasa de 20 ms.
inline double g_perfCargaDisco   = 0.0;
inline double g_perfCargaLuz     = 0.0;
inline double g_perfCargaCostura = 0.0;

// TEMPORAL (diagnostico): chunks que el render se salta por tener el candado
// de mallado puesto. `SinDueno` = el candado esta puesto pero NADIE lo tiene
// (no esta en mallaInFlight), o sea que se filtro. `ConMalla` = ademas ya
// tenia geometria, que es el caso que el rescate de render() NO cubre.
inline long long g_diagSaltadosPorCandado = 0;
inline long long g_diagCandadoSinDueno    = 0;
inline long long g_diagCandadoConMalla    = 0;
inline int       g_diagTopeMallas         = 0;   // espejo de MAX_MESHES_PER_FRAME_DYNAMIC
inline std::atomic<long long> g_diagWorkerEntradas{0};  // veces que un worker cogio trabajo
inline std::atomic<long long> g_diagWorkerSalidas{0};   // veces que lo devolvio
inline std::atomic<long long> g_diagWorkerDentro{0};    // ahora mismo dentro del mesher
// ============================================================================
// BALIZAS DEL MESHER: UNA POR WORKER, NO UNA GLOBAL
// ============================================================================
// Sirven para localizar un cuelgue dentro del mesher sin depurador: si los
// contadores no cambian entre dos informes, ese worker no esta avanzando.
//
// ⭐ POR QUE SON POR WORKER Y ANTES ERAN GLOBALES.
//
// Con una sola baliza compartida, los tres hilos escribian encima del mismo
// dato, asi que el informe no distinguia dos situaciones muy distintas:
//
//     UN worker colgado y dos trabajando   -> degradacion, el mundo carga lento
//     TRES workers colgados                -> parada total, el mundo no carga
//
// Las dos se ven igual: `dentro=3` y unos contadores que no se mueven. Para
// saber cual era hubo que razonar indirectamente sobre la cola de entrada.
// Con una baliza por hilo la respuesta esta en el informe.
//
// ⭐ Y POR QUE LLEVAN MARCA DE TIEMPO.
//
// "El contador no cambia entre dos informes" solo se puede evaluar comparando
// dos informes a mano. Guardando CUANDO se actualizo por ultima vez, un solo
// informe ya dice cuantos segundos lleva parado cada worker — y eso es lo que
// permite que el vigilante actue solo, sin que nadie lea el log.
static constexpr int MAX_WORKERS_MALLA = 8;   // tope duro de hilos de mallado

// ⭐ alignas(64): UNA LINEA DE CACHE POR WORKER. Eran ~56 bytes seguidos en un
// array, asi que dos workers compartian linea y cada uno la escribia por celda:
// la linea rebotaba de nucleo a nucleo en cada escritura (false sharing).
struct alignas(64) BalizaWorker {
    std::atomic<int>       fase{0};       // 0=fuera 1=bucle 2=greedy 3=empaquetando
    std::atomic<long long> ticks{0};      // una por columna x del chunk
    std::atomic<long long> celdas{0};     // celdas procesadas
    std::atomic<int>       celda{-1};     // (x<<20)|(y<<8)|z
    std::atomic<int>       bloque{-1};    // BlockType en curso
    std::atomic<int>       chunkX{0}, chunkZ{0};
    std::atomic<double>    ultimoLatido{0.0};   // glfwGetTime del ultimo avance
    std::atomic<bool>      activo{false};       // dentro del mesher ahora mismo
};

inline BalizaWorker g_baliza[MAX_WORKERS_MALLA];

// TEMPORAL (medicion del parpadeo al caminar):
//   SinVecinos = veces que el mesher encontro la foto del borde incompleta.
//   BordeRoto  = veces que, agotados los 3 reintentos, mallo IGUAL con el
//                borde incompleto. Cada una de estas es una costura que
//                aparece y luego cambia: es el parpadeo que se ve al andar.
//   Remallados = remallados disparados por el refresco de follaje al caminar.
inline std::atomic<long long> g_diagMalladoSinVecinos{0};
inline std::atomic<long long> g_diagMalladoBordeRoto{0};
inline std::atomic<long long> g_diagRemalladoFollaje{0};
// Costuras provisionales que se corrigieron solas al llegar los vecinos.
inline long long g_diagBordesSaldados = 0;
// Chunks rescatados de un mundo guardado con la altura antigua (128).
// Atomico: la carga de disco corre tambien en los workers de generacion.
inline std::atomic<long long> g_migradosDeAlturaVieja{0};

// Coste del mallado medido DENTRO del worker, en microsegundos. Antes
// `metricas.msMallado` existia pero nadie lo escribia: el coste de la
// operacion mas cara del streaming no se veia en ningun sitio.
inline std::atomic<long long> g_usMalladoWorker{0};
inline std::atomic<int>       g_nMalladoWorker{0};
// Y su reparto por fase (microsegundos acumulados): pasada por celda
// (sprites, plantas, niveles), greedy, y empaquetado + entrelazado.
// Reparto de World::render por fases (microsegundos acumulados). Solo lo
// escribe el hilo principal, pero se declaran aqui junto al resto.
// Cuantas mallas se subieron a la GPU en el frame en curso. Lo usa el aviso
// de frame lento para saber si el tiron coincide con una subida.
inline int g_subidasEsteFrame = 0;
inline size_t g_bytesSubidosEsteFrame = 0;

inline long long g_usRenderCull = 0, g_usRenderOrden = 0,
                 g_usRenderPase1 = 0, g_usRenderPase2 = 0;
inline long long g_usRenderPasto = 0;   // MEDIDO: el cesped y el musgo, dentro de "opaco"
inline long long g_usPastoLista = 0, g_nPastoRehecho = 0;   // MEDIDO: armar la lista de bloques con pasto
inline long long g_nRenderFrames = 0;

inline std::atomic<long long> g_usMallaCeldas{0};
inline std::atomic<long long> g_usMallaGreedy{0};
inline std::atomic<long long> g_usMallaEmpaque{0};

// Cada hilo de mallado se queda con su hueco al arrancar. -1 = no es un worker
// de mallado (el hilo principal cuando malla por el camino sincrono), y en ese
// caso no se toca ninguna baliza: el hilo principal colgado no es un caso que
// el vigilante pueda arreglar, y ademas se veria como FPS cero.
inline thread_local int t_indiceWorkerMalla = -1;

// Los globales se conservan porque hay codigo de diagnostico que los imprime;
// ahora son la SUMA de los por-worker, que es lo que antes representaban de
// forma aproximada (el ultimo que escribiera).
inline std::atomic<int>       g_diagBalizaFase{0};
inline std::atomic<long long> g_diagBalizaTicks{0};
inline std::atomic<int>       g_diagBalizaCelda{-1};    // (x<<20)|(y<<8)|z
inline std::atomic<int>       g_diagBalizaBloque{-1};   // BlockType en curso
inline std::atomic<long long> g_diagBalizaCeldas{0};    // celdas procesadas
inline long long g_diagIntegradas         = 0;   // mallas subidas a GPU
inline long long g_diagDescartadasPos     = 0;   // descartadas: el chunk ya no esta
inline long long g_diagDescartadasNoOk    = 0;   // descartadas: !ok o !valida
// Sube cada vez que el mapa `chunks` de un World quita, vacia o cambia un
// chunk (ver World::getChunk): lo que recuerda la busqueda anterior ya no vale.
#include "UltimoBuscado.h"
inline std::atomic<uint32_t> g_epocaChunks{ 1 };

class World {
private:
    std::map<Vec3i, Chunk*> chunks;

    // ========================================================================
    // ESCRITURAS DIFERIDAS ENTRE CHUNKS (cascada de generación)
    // ========================================================================
    // Integrado desde Voxel-Genesis (fase 5d), donde se midió el problema:
    //
    // La vegetación coloca bloques con coordenadas de MUNDO, así que un árbol
    // pegado al borde escribe en el chunk vecino. Como World::setBlock
    // resolvía ese destino con getOrCreateChunk (que GENERA el chunk si no
    // existe), generar un chunk disparaba en cascada la generación de otros:
    //
    //   generateChunk(A) -> árbol en el borde -> setBlock -> getOrCreateChunk(B)
    //                    -> generateChunk(B) -> árbol en el borde -> ...
    //
    // Consecuencias medidas en el repositorio de origen:
    //   - una sola llamada a generateChunk tardaba 8,6 s
    //   - 1,7 FPS al entrar en territorio nuevo
    //   - el mundo era DEPENDIENTE DEL ORDEN: la misma seed daba terreno
    //     distinto según qué chunks se generaran primero
    //   - la profundidad de recursión no tenía límite
    //
    // SOLUCIÓN: mientras generateChunk está en marcha, setBlock NO crea
    // chunks que falten. Los bloques dirigidos a un chunk inexistente se
    // encolan aquí y se aplican al final de la generación de ESE chunk, en
    // el mismo orden en que se habrían escrito. Los chunks que ya existen se
    // escriben directamente, así que para ellos no cambia nada.
    //
    // Esto es MEJOR que la solución anterior de este repo (saltar la fase de
    // decoración en el chunk anidado): allí los árboles que cruzaban el borde
    // se perdían. Aquí no se pierde nada y la generación es determinista.
    struct PendingBlock { int localX, y, localZ; BlockType type; };
    std::map<Vec3i, std::vector<PendingBlock>> pendingBlocks;
    std::mutex pendingMutex;

    // Tope de seguridad: en un mundo infinito, los bloques pendientes de
    // chunks que el jugador nunca visite no deben crecer sin límite.
    static const size_t MAX_PENDING_CHUNKS = 4096;

public:
    // ⭐ CONTEXTO DE GENERACIÓN
    // Mientras se genera un chunk, setBlock/getBlock con coordenadas de mundo
    // se resuelven contra ese chunk en vez de contra el mapa global. Esto
    // (a) hace la generación autocontenida y determinista y (b) es lo que
    // permite ejecutarla fuera del hilo principal, porque deja de tocar
    // estructuras compartidas.
    //
    // Las lecturas fuera del chunk devuelven aire. Antes consultaban el mundo
    // vivo, así que el resultado dependía de si el vecino estaba cargado en ese
    // momento: era una fuente de indeterminismo, no una funcionalidad.
    struct GenContext {
        Chunk* chunk = nullptr;
        int baseX = 0, baseZ = 0;
        bool onMainThread = true;   // false en los hilos de generación
        std::map<Vec3i, std::vector<PendingBlock>> crossChunk;
    };

private:
    static thread_local GenContext* t_gen;
    static thread_local bool inWorkerThread;

    // ⭐ GENERACIÓN ASÍNCRONA
    // Generar un chunk es lo más caro del frame; hacerlo en el hilo de render
    // hunde los FPS mientras el jugador explora. Los hilos de trabajo producen
    // chunks desconectados del mundo (gracias a GenContext no tocan nada
    // compartido) y el hilo principal los integra en el mapa, que es donde
    // además hay que crear los VBOs porque OpenGL no es multihilo.
    // `fallido` marca un chunk cuya generacion lanzo una excepcion. El worker
    // NO puede liberarlo el mismo (deallocateChunk toca OpenGL, que es del
    // hilo principal), asi que lo entrega marcado y el hilo principal lo
    // devuelve al pool sin integrarlo en el mundo.
    struct GenResult { Vec3i pos; Chunk* chunk; bool fallido = false; };

    std::deque<Vec3i> genQueue;              // hilo principal -> workers
    std::mutex genQueueMutex;
    std::condition_variable genQueueCV;

    std::vector<GenResult> genDone;          // workers -> hilo principal
    std::mutex genDoneMutex;

    std::set<Vec3i> genInFlight;             // solo hilo principal
    std::vector<std::thread> genThreads;
    std::atomic<bool> genRunning{false};

    // Cuántos chunks puede haber encolados a la vez: más allá de esto solo se
    // acumula latencia, y al alejarse el jugador el trabajo ya no sirve.
    // ⭐ SUBE DE 24 A 64 AL PASAR A 4 HILOS DE MALLADO.
    //
    // 24 era el tope cuando la cola llena significaba "caer al camino sincrono"
    // -- o sea, cuanto mas corta, menos trabajo se colaba al hilo principal.
    // Ahora la cola llena hace ESPERAR (ver el encolado en updateChunks), asi
    // que una cola mas larga ya no tiene ese coste: solo da mas margen a los
    // workers para no quedarse sin trabajo entre frames.
    //
    // 64 son ~2,7 chunks por hilo con 4 hilos generando y mallando. Mas alla de
    // eso solo se acumula latencia: al moverse el jugador, el trabajo encolado
    // hace rato deja de servir.
    static const size_t MAX_GEN_QUEUE = 64;

    // ========================================================================
    // ⭐ EL MALLADO EN HILOS DE TRABAJO
    // ========================================================================
    // El problema que resuelve, MEDIDO en el juego real:
    //
    //     estado estacionario:  chunks = 0.02 ms   (nada)
    //     al explorar:          chunks = 5.8 ms    <- el tiron
    //
    // Generar terreno ya corre en hilos y cuesta 0.06 ms. Lo caro es MALLARLO,
    // y eso seguia en el hilo principal, de uno en uno, con un presupuesto de
    // 2.5 ms que un solo chunk puede desbordar entero (un chunk son ~330.000
    // iteraciones de celda).
    //
    // ------------------------------------------------------------------------
    // POR QUE AHORA SE PUEDE, Y ANTES NO
    // ------------------------------------------------------------------------
    // Hicieron falta tres piezas, y las tres estan ya puestas:
    //
    //   1. La FRONTERA CPU/GPU. buildChunkMesh acepta `salidaCPU` y se para
    //      justo donde acaba el trabajo de CPU. Las 6.324 lineas anteriores no
    //      tienen una sola llamada a OpenGL -- comprobado, no supuesto.
    //
    //   2. La FOTO DEL BORDE (BordeVecinos.h). Antes el mesher guardaba
    //      punteros crudos a los cuatro chunks vecinos. En un worker eso seria
    //      leer memoria que el hilo principal puede devolver al pool y
    //      reciclar como OTRO chunk.
    //
    //   3. La BARRERA DE TEXTURAS (TextureManager::puedeCargar). El mesher
    //      pide texturas, y pedir una que falta abria un PNG y creaba una
    //      textura de GL. Desde un worker eso corrompe el contexto.
    //
    // ------------------------------------------------------------------------
    // EL REPARTO DE TRABAJO
    // ------------------------------------------------------------------------
    //   hilo principal  ->  decide QUE chunks mallar y los encola
    //   workers         ->  construyen la geometria (lo caro)
    //   hilo principal  ->  sube los VBOs (lo unico que exige contexto GL)
    //
    // El hilo principal NUNCA espera a un worker: si la malla no esta lista,
    // el chunk se dibuja con la anterior y se recoge en otro frame.
    // ------------------------------------------------------------------------
    // QUE VIAJA EN LA COLA, Y POR QUE EL PUNTERO
    // ------------------------------------------------------------------------
    // La primera version encolaba la POSICION y el worker hacia getChunk()
    // para resolverla. Parecia lo prudente -- un puntero puede morir, una
    // posicion no -- pero es exactamente al reves:
    //
    //   getChunk() lee `chunks`, que es un std::map SIN proteger, y el hilo
    //   principal lo modifica constantemente (insert al generar, erase al
    //   descargar). Leer un map mientras otro hilo lo reestructura es
    //   comportamiento indefinido: el recorrido puede seguir un nodo a medio
    //   enlazar y devolver basura, o no volver nunca.
    //
    // El puntero, en cambio, es SEGURO aqui, y lo es por una razon concreta:
    // el chunk se encola con su candado (isUpdatingMesh) ya puesto, y la
    // descarga se salta todo chunk con el candado puesto. O sea que mientras
    // esta en la cola nadie puede liberarlo ni reciclarlo.
    //
    // El candado es lo que convierte el puntero en la opcion segura y el
    // getChunk() en la peligrosa.
    struct MallaPendiente {
        Chunk* chunk = nullptr;       // valido: lo protege el candado
        Vec3i pos;                    // para localizarlo al integrar
        Render::MallaChunk malla;     // la geometria ya construida
        bool ok = false;              // false = el worker no pudo terminarla
    };

    // Lo mismo en la cola de entrada: puntero + posicion.
    //
    // ⭐ Y LA FOTO DEL BORDE, TOMADA EN EL HILO PRINCIPAL.
    //
    // El encargo la trae ya hecha porque tomarla exige leer el mapa `chunks`
    // (para localizar a los cuatro vecinos) y desreferenciar sus punteros. Las
    // dos cosas son seguras aqui —el hilo principal es el unico que reestructura
    // el mapa y el unico que descarga chunks— y ninguna lo es dentro de un
    // worker. Ver capturarBorde().
    struct EncargoMalla {
        Chunk* chunk;
        Vec3i  pos;
        Render::BordeVecinos borde;   // foto ya tomada: el worker no consulta nada
        bool   vecinosCompletos;      // ¿estaban los cuatro al fotografiar?
    };

    std::deque<EncargoMalla> mallaQueue;          // principal -> workers
    std::mutex mallaQueueMutex;
    std::condition_variable mallaQueueCV;

    std::vector<MallaPendiente> mallaDone;        // workers -> principal
    std::mutex mallaDoneMutex;

    std::set<Vec3i> mallaInFlight;                // solo hilo principal
    std::vector<std::thread> mallaThreads;
    std::atomic<bool> mallaRunning{false};

    // Tope de la cola. Mas alla de esto el trabajo encolado ya no sirve: el
    // jugador se ha movido y esos chunks o se descargaron o cambiaron.
    static const size_t MAX_MALLA_QUEUE = 16;

public:
    // ========================================================================
    // ⭐ EL GESTOR DE STREAMING
    // ========================================================================
    // Lo que antes vivia disperso en variables `static` dentro de updateChunks
    // -- y por tanto NO se reiniciaba al cambiar de mundo, arrastrando el
    // estado del anterior -- vive aqui, como estado de World con vida propia.
    Streaming::Presupuesto presupuesto;      // ms por fase, adaptativo
    Streaming::ContextoJugador ctxJugador;   // posicion, velocidad, mirada
    Streaming::Plazos plazosVigilante;

    float msFrameSuavizado = 8.0f;           // EMA del tiempo de frame

    // ⭐ EMA del tiempo de **CPU** del frame (fisica + chunks + render), SIN el
    // swap. Es contra esto que se ajusta el presupuesto de streaming, porque es
    // lo unico con lo que el streaming compite de verdad: los dos usan el hilo
    // principal. El swap es la GPU dibujando, y recortar el streaming no la
    // acelera ni un microsegundo. Ver ajustarPresupuesto.
    //
    // Lo rellena el bucle principal cada frame (ver la llamada a
    // anotarTiempoCpu); si nadie lo rellena, se queda en un valor prudente y el
    // comportamiento es el de antes.
    float msCpuSuavizado = 4.0f;

    void anotarTiempoCpu(double physMs, double chunksMs, double renderMs) {
        const float cpu = (float)(physMs + chunksMs + renderMs);
        msCpuSuavizado = msCpuSuavizado * 0.9f + cpu * 0.1f;
    }
    double ultimoTiempoStreaming = 0.0;

    // ⭐ CANCELACION MASIVA POR SALTO DE POSICION (§55).
    //
    // Al teletransportarse, todo lo encolado deja de servir de golpe. El
    // sistema anterior no tenia forma de expresar eso: los 24 chunks del sitio
    // viejo se generaban enteros antes de que entrara uno solo del destino, y
    // como la cola llena corta el encolado, el mundo nuevo tardaba segundos en
    // empezar siquiera a pedirse.
    //
    // Subir esta epoca invalida de una vez todo el trabajo en vuelo sin
    // tener que recorrer ninguna cola ni esperar a ningun worker.
    uint32_t epocaStreaming = 0;

    // --- Metricas (§62) ---
    struct MetricasStreaming {
        int enEstado[(int)Streaming::Estado::_COUNT] = {0};
        int rescatados = 0;      // chunks que el vigilante desatasco
        int cancelados = 0;      // trabajos obsoletos descartados al volver
        int fallidos = 0;
        // Hilos de mallado que se quedaron muertos dentro del mesher. Cualquier
        // valor distinto de 0 es un BUG, no una condicion de carga: ver
        // vigilarWorkers y Streaming::workerColgado.
        int workersColgados = 0;
        double msGeneracion = 0.0, msMallado = 0.0, msSubida = 0.0;
        int    nGeneracion = 0,   nMallado = 0,    nSubida = 0;

        // Frame pacing (§52): la media no basta. Un juego a 140 FPS de media
        // con caidas a 20 se siente peor que uno clavado a 90.
        std::vector<float> muestrasFrame;

        void anotarFrame(float ms) {
            muestrasFrame.push_back(ms);
            if (muestrasFrame.size() > 2048) muestrasFrame.erase(muestrasFrame.begin());
        }

        // Percentil de los PEORES frames: p=0.01 devuelve el 1% low.
        float percentilPeor(float p) const {
            if (muestrasFrame.empty()) return 0.0f;
            std::vector<float> v = muestrasFrame;
            std::sort(v.begin(), v.end(), std::greater<float>());
            size_t n = (size_t)(v.size() * p);
            if (n >= v.size()) n = v.size() - 1;
            return v[n];
        }
        void limpiar() {
            for (int i = 0; i < (int)Streaming::Estado::_COUNT; ++i) enEstado[i] = 0;
        }
    } metricas;

    // ------------------------------------------------------------------------
    // Refrescar el contexto del jugador (posicion, velocidad REAL, mirada)
    // ------------------------------------------------------------------------
    // La velocidad se deriva del desplazamiento entre frames y NO se normaliza:
    // su magnitud es justo el dato que el sistema anterior tiraba (main.cpp
    // normalizaba moveDir, asi que volar a 50 m/s priorizaba igual que
    // caminar).
    void actualizarContextoJugador(const Vec3& pos, const Vec3& prev,
                                   float dt, float mirX, float mirZ) {
        ctxJugador.chunkX = (int)std::floor(pos.x / (float)CHUNK_SIZE);
        ctxJugador.chunkZ = (int)std::floor(pos.z / (float)CHUNK_SIZE);
        ctxJugador.distanciaRender = RENDER_DISTANCE;

        if (dt > 0.0001f) {
            // Suavizado: sin el, un solo frame largo dispara la velocidad
            // aparente y el corredor de precarga da un bandazo.
            const float vx = (pos.x - prev.x) / dt;
            const float vz = (pos.z - prev.z) / dt;
            ctxJugador.velX = ctxJugador.velX * 0.7f + vx * 0.3f;
            ctxJugador.velZ = ctxJugador.velZ * 0.7f + vz * 0.3f;
        }

        const float len = std::sqrt(mirX * mirX + mirZ * mirZ);
        if (len > 0.001f) {
            ctxJugador.miradaX = mirX / len;
            ctxJugador.miradaZ = mirZ / len;
        }

        // ⭐ DETECCION DE TELETRANSPORTE (§55).
        //
        // Un salto de mas de 8 chunks no lo produce ningun movimiento normal
        // (ni volando): es un teletransporte, una carga de partida o el rescate
        // anti-void. Todo lo encolado apunta al sitio viejo.
        static int ultimoCX = 0, ultimoCZ = 0;
        static bool primeraVez = true;
        if (!primeraVez) {
            const int sx = ctxJugador.chunkX - ultimoCX;
            const int sz = ctxJugador.chunkZ - ultimoCZ;
            if (sx * sx + sz * sz > 64) {
                cancelarTodoElTrabajo();
                ctxJugador.velX = ctxJugador.velZ = 0.0f;  // la velocidad vieja no vale
            }
        }
        primeraVez = false;
        ultimoCX = ctxJugador.chunkX;
        ultimoCZ = ctxJugador.chunkZ;
    }

    // ------------------------------------------------------------------------
    // Tirar todo el trabajo en vuelo (teletransporte / cambio de mundo)
    // ------------------------------------------------------------------------
    // ⚠️ NO se tocan los chunks que un worker esta usando: solo se vacian las
    // colas de ENTRADA y se sube la epoca. Los trabajos ya cogidos terminaran
    // solos y sus resultados se descartaran al llegar por no coincidir la
    // epoca. Interrumpir a un worker a media faena es justo la clase de cosa
    // que deja punteros colgando.
    void cancelarTodoElTrabajo() {
        ++epocaStreaming;

        std::vector<Vec3i> soltar;
        {
            std::lock_guard<std::mutex> lock(genQueueMutex);
            soltar.assign(genQueue.begin(), genQueue.end());
            genQueue.clear();
        }
        for (const Vec3i& p : soltar) genInFlight.erase(p);

        // La cola de mallado guarda punteros con el candado puesto: hay que
        // soltarlo o esos chunks quedan bloqueados para siempre.
        std::vector<Chunk*> soltarMalla;
        {
            std::lock_guard<std::mutex> lock(mallaQueueMutex);
            for (const auto& e : mallaQueue) soltarMalla.push_back(e.chunk);
            mallaQueue.clear();
        }
        for (Chunk* c : soltarMalla) {
            if (!c) continue;
            c->isUpdatingMesh.store(false, std::memory_order_release);
            c->needsRebuild = true;
            mallaInFlight.erase(c->position);
            c->cambiarEstado(Streaming::Estado::GENERADO, glfwGetTime());
        }

        metricas.cancelados += (int)(soltar.size() + soltarMalla.size());
        std::cout << "[STREAM] Salto de posicion: " << soltar.size()
                  << " generaciones y " << soltarMalla.size()
                  << " mallados cancelados (epoca " << epocaStreaming << ")"
                  << std::endl;
    }

    // ------------------------------------------------------------------------
    // ⭐ NIEBLA ADAPTATIVA: el anti-hole de la Fase 1 (§26)
    // ------------------------------------------------------------------------
    // Devuelve hasta donde se puede ver SIN que se vea el borde de lo cargado.
    //
    // El problema: la niebla se calculaba desde `g_gameState->renderDistance`,
    // un ajuste de usuario, mientras que lo que de verdad esta cargado lo
    // decide `RENDER_DISTANCE`, que el regulador mueve en caliente. Cuando el
    // regulador recorta la distancia por falta de FPS, la niebla NO le sigue:
    // se queda abierta mostrando exactamente la franja que se acaba de dejar
    // de cargar. Ese es el "borde recto de terreno" al fondo.
    //
    // Ademas, aunque coincidieran, el radio cargado no dice cuanto esta LISTO:
    // durante una carga fuerte hay chunks dentro del radio que todavia no
    // tienen geometria. Si la niebla se calibra contra el radio nominal, esos
    // huecos quedan a la vista.
    //
    // La solucion: medir el radio REALMENTE COMPLETO -- el mayor anillo en el
    // que todos los chunks estan LISTO -- y cerrar la niebla ahi. Cuando el
    // streaming se pone al dia, la niebla se abre sola.
    //
    // Se mueve despacio (0.02 por frame) a proposito: saltar de golpe seria un
    // parpadeo mucho mas visible que el hueco que se intenta tapar.
    float radioNieblaSuavizado = -1.0f;

    // ========================================================================
    // ⚠️ ESTA FUNCION PRODUCIA EL PARPADEO AL CAMINAR
    // ========================================================================
    // SINTOMA: al moverse, los chunks de alrededor del jugador desaparecian y
    // volvian a aparecer.
    //
    // CADENA COMPLETA: este radio alimenta `fogEnd`, y `fogEnd` decide en
    // World::render que chunks se DESCARTAN por estar detras de la niebla. Si
    // el radio se hunde un instante, los chunks de los anillos exteriores dejan
    // de dibujarse de golpe; cuando se recupera, vuelven. Eso es el parpadeo.
    //
    // Y se hundia constantemente por dos motivos que se reforzaban:
    //
    //   1. COLAPSABA AL PRIMER HUECO. El bucle hace `break` en cuanto un anillo
    //      no esta completo, asi que UN solo chunk a medio mallar en el anillo 1
    //      devolvia radio 2 -- aunque los anillos 3, 4 y 5 estuvieran perfectos.
    //      Caminando eso pasa CADA VEZ que se cruza una frontera de chunk, que
    //      es justo cuando el jugador se esta moviendo.
    //
    //   2. BAJABA TAN DEPRISA COMO SUBIA. El suavizado usaba 0.02 en los dos
    //      sentidos, asi que el radio perseguia cada bache.
    //
    // ------------------------------------------------------------------------
    // LO QUE HACE AHORA
    // ------------------------------------------------------------------------
    // - TOLERA HUECOS. Un anillo cuenta como bueno si la gran mayoria de sus
    //   chunks estan listos. Uno a medio cargar en el borde no puede tumbar la
    //   vista entera: la niebla lo tapa de todas formas.
    //
    // - SOLO CUENTA LO QUE TIENE GEOMETRIA. Un chunk con batches SE VE, este en
    //   el estado que este. Mirar solo `esDibujable(estado)` descartaba chunks
    //   perfectamente dibujados que iban de camino a ser remallados.
    //
    // - ES ASIMETRICA: sube deprisa y baja MUY despacio. Abrir la niebla de mas
    //   no cuesta nada (como mucho se dibuja terreno que iba a taparse);
    //   cerrarla de golpe es el parpadeo. Ante la duda, abrir.
    float radioVisibleSeguro() {
        int radioCompleto = 0;
        const int maxRadio = RENDER_DISTANCE;

        for (int r = 1; r <= maxRadio; ++r) {
            int total = 0, listos = 0;
            for (int dx = -r; dx <= r; ++dx) {
                for (int dz = -r; dz <= r; ++dz) {
                    if (std::abs(dx) != r && std::abs(dz) != r) continue;
                    if (dx * dx + dz * dz > r * r) continue;

                    ++total;
                    auto it = chunks.find(Vec3i(ctxJugador.chunkX + dx, 0,
                                                ctxJugador.chunkZ + dz));
                    // ⭐ "Se ve" = TIENE GEOMETRIA, no "esta en estado LISTO".
                    //
                    // Un chunk que ya tiene batches se dibuja aunque se le haya
                    // invalidado la malla y este esperando turno para
                    // remallarse. Exigir LISTO lo contaba como hueco y cerraba
                    // la niebla sobre terreno que el jugador VE.
                    if (it != chunks.end() && it->second &&
                        (!it->second->batches.empty() ||
                         Streaming::esDibujable(it->second->estado))) {
                        ++listos;
                    }
                }
            }

            if (total == 0) break;

            // Tolerancia: basta con el 80% del anillo. Los que falten son, por
            // construccion, los mas lejanos y los que la niebla mas difumina.
            if ((float)listos / (float)total < 0.80f) break;
            radioCompleto = r;
        }

        if (radioCompleto < 2) radioCompleto = 2;

        const float objetivo = (float)radioCompleto * (float)CHUNK_SIZE;
        if (radioNieblaSuavizado < 0.0f) {
            radioNieblaSuavizado = objetivo;
        } else if (objetivo > radioNieblaSuavizado) {
            // ABRIR: rapido. Lo peor que pasa es dibujar terreno de mas.
            radioNieblaSuavizado += (objetivo - radioNieblaSuavizado) * 0.10f;
        } else {
            // CERRAR: cinco veces mas despacio. Cerrar es lo que hace
            // desaparecer chunks, asi que solo se hace ante una caida
            // SOSTENIDA -- no ante el bache de cruzar una frontera.
            radioNieblaSuavizado += (objetivo - radioNieblaSuavizado) * 0.004f;
        }
        return radioNieblaSuavizado;
    }

    // ------------------------------------------------------------------------
    // ⭐ EL VIGILANTE (§5, §65): ningun chunk se queda atascado
    // ------------------------------------------------------------------------
    // Recorre los chunks vivos y desatasca los que llevan demasiado tiempo sin
    // avanzar. A diferencia del vigilante anterior (que contaba frames, miraba
    // un solo estado y podia soltar el candado de un chunk en uso), este mide
    // TIEMPO REAL, cubre todos los estados transitorios y respeta a los
    // workers.
    // ------------------------------------------------------------------------
    // ⭐ Y ALGUIEN TIENE QUE VIGILAR A LOS VIGILADOS (los workers)
    // ------------------------------------------------------------------------
    // Ver la nota larga de Streaming::workerColgado. En resumen: el vigilante
    // de chunks salta a proposito todo chunk que un worker tenga en las manos
    // (soltarle el candado autorizaria a reciclar memoria viva), asi que si el
    // que se cuelga es el WORKER no lo mira nadie y el mundo deja de cargar.
    //
    // Esto NO rescata: diagnostica. Un worker colgado es un fallo de
    // programacion -- alguien toco OpenGL o un mutex del hilo principal desde
    // un hilo de trabajo -- y lo unico util es dejar escrito DONDE, con el
    // chunk y el bloque exactos, en vez de dejar al jugador delante de un
    // mundo a medias sin ninguna pista.
    void vigilarWorkers(double ahora) {
        for (int i = 0; i < MAX_WORKERS_MALLA; ++i) {
            BalizaWorker& b = g_baliza[i];
            const bool activo = b.activo.load();
            const float sinLatir = (float)(ahora - b.ultimoLatido.load());

            if (!Streaming::workerColgado(activo, sinLatir)) {
                // Volvio a la vida: se rearma el aviso para que, si se cuelga
                // otra vez mas adelante, se vuelva a reportar.
                if (!activo) workerAvisado[i] = false;
                continue;
            }

            // Se avisa UNA VEZ por cuelgue, no cada frame: a 150 FPS serian
            // 150 lineas de log por segundo y el log dejaria de servir para
            // nada justo cuando hace falta leerlo.
            if (workerAvisado[i]) continue;
            workerAvisado[i] = true;
            metricas.workersColgados++;

            const int celda = b.celda.load();
            std::cerr << "[WORKER-COLGADO] hilo de mallado " << i << " lleva "
                      << sinLatir << "s sin avanzar. chunk ("
                      << b.chunkX.load() << "," << b.chunkZ.load()
                      << ") fase=" << b.fase.load()
                      << " celda=(" << ((celda >> 20) & 0xFFF) << ","
                      << ((celda >> 8) & 0xFFF) << "," << (celda & 0xFF) << ")"
                      << " bloque=" << b.bloque.load()
                      << " columnas=" << b.ticks.load()
                      << " celdas=" << b.celdas.load() << "\n"
                      << "[WORKER-COLGADO] NO se suelta el candado a proposito: "
                         "el hilo sigue vivo leyendo ese chunk. Esto es un fallo "
                         "de programacion (OpenGL o un mutex del hilo principal "
                         "tocados desde un worker), no algo transitorio.\n";
            std::cerr.flush();
        }
    }

    // Un aviso por cuelgue y por hilo. Solo lo toca el hilo principal.
    bool workerAvisado[MAX_WORKERS_MALLA] = { false };

    // ------------------------------------------------------------------------
    // ⭐ SALDAR LAS COSTURAS PENDIENTES (el parpadeo al caminar)
    // ------------------------------------------------------------------------
    // Un chunk que se mallo con el borde incompleto queda marcado
    // `bordeProvisional`. Aqui se le da la revision que se le debe, pero SOLO
    // cuando de verdad puede salir mejor: con los cuatro vecinos ya generados.
    //
    // ⚠️ LA CONDICION "LOS CUATRO VECINOS" ES LO QUE IMPIDE EL BUCLE.
    //
    // Sin ella, un chunk en el borde del mundo cargado -- donde el vecino NO
    // va a existir nunca, porque esta fuera del radio -- se remallaria cada
    // frame para volver a salir provisional. Seria un remallado infinito, y
    // ademas del chunk mas caro (los del borde son los que mas caras emiten).
    //
    // Con la condicion, ese chunk simplemente conserva su marca sin costar
    // nada, y la salda el dia que el jugador se acerque y el vecino se cargue.
    // Que es exactamente cuando importa: mientras el vecino no exista, no hay
    // costura visible que corregir -- no hay nada dibujado al otro lado.
    //
    // Se limita a unos pocos por frame por lo mismo que todo lo demas: un
    // remallado es caro, y saldar treinta deudas de golpe seria el tiron que se
    // intenta quitar.
    void revisarBordesProvisionales() {
        constexpr int MAX_REVISIONES_POR_FRAME = 2;
        int hechas = 0;

        for (auto& par : chunks) {
            if (hechas >= MAX_REVISIONES_POR_FRAME) break;
            Chunk* c = par.second;
            if (!c || !c->bordeProvisional) continue;
            if (!c->isGenerated) continue;

            // Ya hay trabajo en marcha para este chunk: no encolar otro encima.
            if (c->needsRebuild || c->isUpdatingMesh.load(std::memory_order_acquire))
                continue;
            if (mallaInFlight.count(c->position) || genInFlight.count(c->position))
                continue;

            // ¿Estan ya los cuatro? Si falta alguno, la revision saldria igual
            // de provisional: se deja la marca y se vuelve a mirar mas adelante.
            const Vec3i vecinos[4] = {
                Vec3i(c->position.x + 1, 0, c->position.z),
                Vec3i(c->position.x - 1, 0, c->position.z),
                Vec3i(c->position.x, 0, c->position.z + 1),
                Vec3i(c->position.x, 0, c->position.z - 1)
            };
            bool completos = true;
            for (const Vec3i& v : vecinos) {
                auto it = chunks.find(v);
                if (it == chunks.end() || !it->second || !it->second->isGenerated) {
                    completos = false;
                    break;
                }
            }
            if (!completos) continue;

            // Se salda la deuda: una revision y la marca baja. Si por lo que
            // sea volviera a salir provisional, el mesher la pondra otra vez.
            c->bordeProvisional = false;
            c->esperasVecinos = 0;      // con los cuatro presentes, sin excusa
            invalidarMalla(c);
            ++hechas;
            ++g_diagBordesSaldados;
        }
    }
    void pasarVigilante(double ahora);

private:   // se restaura la visibilidad que habia antes del bloque de streaming

    void generationWorker();

public:
    // ------------------------------------------------------------------------
    // MARCAR LOS CHUNKS QUE TIENEN TUNAS, PARA QUE MADUREN A LA VISTA
    // ------------------------------------------------------------------------
    // La madurez de un fruto la decide el mesher a partir del reloj del mundo,
    // asi que el cambio de verde a maduro no se ve hasta que su chunk se
    // reconstruye. Esto lo fuerza, pero SOLO en los chunks que de verdad
    // tienen fruto: recorrer los bloques es mucho mas barato que remallar, y
    // asi un mundo sin nopales no paga nada.
    // Marca para rehacer el chunk que contiene ese bloque. Lo usa la
    // animacion de caida de la penca: hay que rehacer el mesh para que se vea
    // girar, pero solo el chunk afectado y solo mientras dura la caida.
    // ⭐ INVALIDAR LA GEOMETRIA DE UN CHUNK (§58)
    //
    // Un solo punto de entrada para "esto hay que volver a mallarlo", de modo
    // que la bandera y el estado no puedan separarse. Vuelve a GENERADO, no a
    // SOLICITADO: el terreno sigue siendo bueno -- y regenerarlo borraria justo
    // la modificacion del jugador que provoco la invalidacion.
    // `renuevaEsperas` decide si el chunk recupera su paciencia con los vecinos.
    //
    // ⚠️ POR DEFECTO NO, Y ESO IMPORTA. Se probo lo contrario y el resultado
    // esta medido: devolver la paciencia en CADA invalidacion multiplico por
    // 4,5 el trabajo tirado del mesher (de 289 a 1.309 mallados con la foto
    // incompleta en 40 s de caminata). La razon es que la mayoria de las
    // invalidaciones son automaticas -- el vecino que entra, la luz que cambia,
    // el follaje -- y reiniciar el contador en todas ellas deja al chunk
    // reintentando indefinidamente contra un vecino que no esta.
    //
    // Solo la accion del JUGADOR la renueva: romper o colocar un bloque es un
    // evento nuevo y poco frecuente, y ahi si interesa volver a esperar para
    // que la cara del borde salga bien a la primera.
    void invalidarMalla(Chunk* c, bool renuevaEsperas = false) {
        if (!c || !c->isGenerated) return;
        c->needsRebuild = true;

        if (renuevaEsperas) {
            c->esperasVecinos = 0;
            if (c->tInvalidado == 0.0) c->tInvalidado = glfwGetTime();
            // `renuevaEsperas` solo lo pone la ruta del jugador (romper y
            // colocar), asi que es exactamente la señal que hace falta: este
            // chunk adelanta a todo el terreno nuevo en la cola de mallado.
            c->urgentePorJugador = true;
        }

        if (c->estado == Streaming::Estado::LISTO ||
            c->estado == Streaming::Estado::ESPERA_VECINO) {
            c->cambiarEstado(Streaming::Estado::GENERADO, glfwGetTime());
        }
    }

    // ⭐ EL JUGADOR ACABA DE TOCAR ESTE PUNTO: SU CHUNK ADELANTA EN LA COLA.
    //
    // Se llama desde placeBlock y breakBlock, que son las DOS unicas rutas por
    // las que el jugador modifica el mundo directamente.
    //
    // ⚠️ POR QUE NO SE HACE DENTRO DE setBlock, QUE SERIA LO OBVIO.
    //
    // Por setBlock no pasa solo el jugador: el agua fluyendo, las plantas
    // creciendo y los bloques que caen hacen decenas de escrituras por segundo.
    // Marcarlas todas como urgentes vaciaria el significado de la marca -- si
    // todo es urgente, nada lo es -- y ademas ya se midio el efecto de tratar
    // esas rutas como si fueran del jugador: multiplico por 4,5 el trabajo
    // tirado del mesher (ver la nota de invalidarMalla).
    //
    // Tambien marca a los vecinos si el bloque toca una frontera: su cara hacia
    // este chunk cambia, y verla actualizarse un segundo despues que el resto
    // es exactamente el tipo de retraso que se quiere quitar.
    void marcarUrgentePorJugador(int wx, int wy, int wz) {
        (void)wy;
        const int cx = (wx >= 0) ? (wx / CHUNK_SIZE)
                                 : ((wx - CHUNK_SIZE + 1) / CHUNK_SIZE);
        const int cz = (wz >= 0) ? (wz / CHUNK_SIZE)
                                 : ((wz - CHUNK_SIZE + 1) / CHUNK_SIZE);

        auto marcar = [&](int dx, int dz) {
            auto it = chunks.find(Vec3i(cx + dx, 0, cz + dz));
            if (it != chunks.end() && it->second && it->second->isGenerated)
                it->second->urgentePorJugador = true;
        };

        marcar(0, 0);

        const int lx = wx - cx * CHUNK_SIZE;
        const int lz = wz - cz * CHUNK_SIZE;
        if (lx == 0)              marcar(-1, 0);
        if (lx == CHUNK_SIZE - 1) marcar(+1, 0);
        if (lz == 0)              marcar(0, -1);
        if (lz == CHUNK_SIZE - 1) marcar(0, +1);
    }

    void marcarChunkDe(int wx, int wy, int wz) {
        (void)wy;
        const int cx = (wx >= 0) ? (wx / CHUNK_SIZE)
                                 : ((wx - CHUNK_SIZE + 1) / CHUNK_SIZE);
        const int cz = (wz >= 0) ? (wz / CHUNK_SIZE)
                                 : ((wz - CHUNK_SIZE + 1) / CHUNK_SIZE);
        auto it = chunks.find(Vec3i(cx, 0, cz));
        if (it != chunks.end() && it->second && it->second->isGenerated)
            invalidarMalla(it->second);

        // ⭐ Y EL VECINO, SI EL BLOQUE ESTA EN EL BORDE.
        //
        // Esto faltaba, y producia costuras reales: `setBlock` si remalla el
        // vecino cuando el bloque cae en la frontera (localX==0, etc), pero
        // esta ruta -- que usan varios sistemas de plantas y el horno -- solo
        // marcaba el chunk propio. La cara del vecino que da al bloque
        // modificado se quedaba con la geometria vieja hasta que ese vecino se
        // remallara por cualquier otro motivo, que podia no pasar nunca.
        const int lx = wx - cx * CHUNK_SIZE;
        const int lz = wz - cz * CHUNK_SIZE;
        auto marcarVecino = [&](int dx, int dz) {
            auto v = chunks.find(Vec3i(cx + dx, 0, cz + dz));
            if (v != chunks.end() && v->second && v->second->isGenerated)
                invalidarMalla(v->second);
        };
        if (lx == 0)              marcarVecino(-1, 0);
        if (lx == CHUNK_SIZE - 1) marcarVecino(+1, 0);
        if (lz == 0)              marcarVecino(0, -1);
        if (lz == CHUNK_SIZE - 1) marcarVecino(0, +1);
    }


    // ========================================================================
    // RECARGA MANUAL (tecla R): REHACER LAS MALLAS, NO EL MUNDO
    // ========================================================================
    // Fuerza a que TODOS los chunks cargados vuelvan a mallarse. Sirve para
    // dos cosas:
    //
    //   1. ARREGLAR EN EL ACTO lo que se vea mal. Si aparece un chunk
    //      invisible o un agujero, con pulsar R vuelve.
    //   2. CAZAR POR QUÉ PASA. Antes de remallar se hace un censo del estado
    //      de cada chunk (ver censoChunks), así que en el log queda escrito
    //      CUÁNTOS estaban rotos y EN QUÉ estado exacto. Si R los arregla,
    //      el fallo estaba en el mallado; si no, en los datos.
    //
    // NO TOCA EL MUNDO. Ni un setBlock, ni regeneración de terreno, ni
    // guardado: solo se limpia el estado de mallado y se piden mallas nuevas
    // de los MISMOS bloques. Lo que se ve después es exactamente el mismo
    // mundo, bien dibujado.
    //
    // Se limpian también los flags que atrapan a un chunk (ver el arreglo de
    // los chunks invisibles): así R saca a cualquiera de un estado sin salida
    // aunque quede alguno que no hayamos visto.
    int recargarMallas() {
        int n = 0;
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (!c || !c->isGenerated) continue;

            // ⚠️ UN CHUNK CON TRABAJO EN VUELO NO SE TOCA.
            //
            // El candado (`isUpdatingMesh`) es lo UNICO que impide que la
            // descarga por distancia se lleve un chunk que un worker esta
            // mallando: updateChunks salta los que lo tienen puesto. Soltarlo
            // aqui a ciegas abria este camino, con la tecla R como disparador:
            //
            //   1. un worker esta dentro de buildChunkMesh leyendo subchunks
            //   2. se pulsa R y el candado se suelta
            //   3. updateChunks ya no lo ve protegido -> chunks.erase +
            //      deallocateChunk -> el chunk vuelve al pool
            //   4. allocateChunk lo recicla y REASIGNA sus subchunks, con lo
            //      que el worker sigue leyendo memoria ya liberada
            //
            // Las otras dos rutas que sueltan candados -- el vigilante y el
            // rescate de los 60 frames -- ya hacian esta misma comprobacion;
            // esta se habia quedado sin ella.
            //
            // No se pierde nada saltandolos: el trabajo en vuelo termina solo
            // y deja el chunk mallado, que es justo lo que R pedia.
            if (mallaInFlight.count(par.first) || genInFlight.count(par.first))
                continue;

            c->waitingForNeighbors = false;
            c->buildRetries = 0;
            c->framesConCandado = 0;
            c->isUpdatingMesh.store(false, std::memory_order_release);
            c->needsRebuild = true;
            ++n;
        }
        return n;
    }

    // Censo del estado de los chunks cargados. Es la parte de "cazar el
    // fallo": deja por escrito cuántos hay en cada estado, y sobre todo
    // cuántos están INVISIBLES (generados y sin malla) y con qué banderas.
    struct CensoChunks {
        int total = 0;
        int sinMalla = 0;          // generados pero sin batches: INVISIBLES
        int pendientes = 0;        // needsRebuild
        int esperandoVecinos = 0;
        int conCandado = 0;        // isUpdatingMesh puesto
        int atrapados = 0;         // sin malla Y sin forma de reintentar
        int reintentosAltos = 0;   // buildRetries >= 3
    };

    CensoChunks censoChunks() const {
        CensoChunks c;
        for (const auto& par : chunks) {
            const Chunk* ch = par.second;
            if (!ch || !ch->isGenerated) continue;
            ++c.total;

            const bool sinMalla = ch->batches.empty();
            const bool candado  = ch->isUpdatingMesh.load(std::memory_order_acquire);

            if (sinMalla) ++c.sinMalla;
            if (ch->needsRebuild) ++c.pendientes;
            if (ch->waitingForNeighbors) ++c.esperandoVecinos;
            if (candado) ++c.conCandado;
            if (ch->buildRetries >= 3) ++c.reintentosAltos;

            // ATRAPADO: no se ve y nada lo va a reconstruir.
            if (sinMalla && !ch->needsRebuild && !candado) ++c.atrapados;
        }
        return c;
    }

    // Las posiciones de los chunks que no se ven, para poder ir a mirarlas.
    std::vector<Vec3i> chunksInvisibles() const {
        std::vector<Vec3i> out;
        for (const auto& par : chunks) {
            const Chunk* ch = par.second;
            if (ch && ch->isGenerated && ch->batches.empty())
                out.push_back(ch->position);
        }
        return out;
    }

    // ========================================================================
    // ⭐ LAS BIZNAGAS CRECEN
    // ========================================================================
    // Cada 48 minutos de juego, toda biznaga que no sea adulta pasa a la
    // siguiente etapa: pequena -> mediana -> adulta.
    //
    // Se recorren los chunks CARGADOS, no el mundo entero: una biznaga que
    // nadie ha visto no necesita crecer, y cuando el jugador vuelva por alli
    // el chunk se regenera con la etapa que le tocara por su hash. El coste
    // es proporcional a lo que hay cargado, y solo se paga una vez cada 48
    // minutos.
    // ========================================================================
    // ⭐ LAS COPAS CRECEN (2026-12-13). PEDIDO: "y crezcan incluso".
    // ========================================================================
    // Un "tick al azar" como el de Minecraft, pero solo donde hay arboles:
    // cada llamada visita UN chunk cercano (por turno) y, en sus subchunks
    // cuya paleta lleva hojas 3D (Follaje3D), prueba unas celdas al azar. Una
    // hoja echa una hoja nueva en una celda de aire de al lado si:
    //   * va hacia arriba o de lado (no baja: el fuste de abajo sigue limpio,
    //     la copa no se escurre tronco abajo),
    //   * hay MADERA del arbol a 2 bloques o menos (la hoja nueva cuelga de
    //     una rama, como exige Follaje3D: la copa engorda alrededor de su
    //     ramaje y se para sola cuando lo ha cubierto),
    //   * debajo no hay suelo (no tapiza la hierba) y no es donde esta el
    //     jugador.
    // MEDIDO por diseno: 1 chunk por llamada, 64 sondeos por subchunk con
    // hojas y 3 hojas como mucho: una copa tarda dias de juego en cerrarse.
    // Pasa por setBlock: la hoja nueva se guarda, se ilumina y se remalla.
    // ========================================================================
    // ⭐ EL GRANIZO EN EL SUELO (GranizoSuelo.h). PEDIDO: "que el granizo pueda
    // acumularse en el suelo o zonas, pero cuando deja de llover, poco a poco
    // se derrita en 10 minutos, y tengan colision".
    // ========================================================================
    // `intensidad`: el granizo que cae donde esta el jugador (granizoAqui()).
    // Mientras cae, columnas al azar en RADIO reciben un nivel en lo primero
    // que hay al cielo. Cuando para, se cuentan los segundos y cada tick se
    // repasan unos chunks cercanos (por turno, solo los subchunks cuya paleta
    // lleva granizo) bajando cada celda al nivel que le toca.
    double granizoSinCaer = 0.0;   // al cargar, lo que quede tarda sus 10 minutos (no se va de golpe)
    size_t cursorGranizo = 0;
    float granizoResto = 0.0f;
    int granizoPuestas = 0, granizoFundidas = 0, granizoSinBase = 0;   // para el log (MEDIDO)
    static BlockType nivelGranizo(int n) {
        if (n <= 0) return BLOCK_AIR;
        return (BlockType)((int)BLOCK_GRANIZO_L1 + (n > 7 ? 6 : n - 1));
    }
    static bool baseParaGranizo(BlockType t) {
        if (t == BLOCK_AIR || esHojaDeArbol(t) || isRama(t) || isCrossSprite(t)) return false;
        if (Compuesto::esCompuesto(t) || esNivelParcial(t) || esCeldaDeCapas(t)) return false;
        return isBlockSolid(t) && alturaDe(t) >= 0.999f;
    }
    void granizoEnSuelo(const Vec3& jugador, float intensidad, float dt);

    size_t cursorCopas = 0;
    int crecerCopas(const Vec3& jugador) {
        const int pcx = (int)std::floor(jugador.x / (float)CHUNK_SIZE);
        const int pcz = (int)std::floor(jugador.z / (float)CHUNK_SIZE);
        static std::vector<Chunk*> cerca;
        cerca.clear();
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (!c || !c->isGenerated) continue;
            if (std::abs(par.first.x - pcx) > 3 || std::abs(par.first.z - pcz) > 3) continue;
            cerca.push_back(c);
        }
        if (cerca.empty()) return 0;
        Chunk* c = cerca[cursorCopas++ % cerca.size()];
        static uint32_t azar = 0x1234567u;
        auto dado = [&]() { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5; return azar; };
        const int ox = c->position.x * CHUNK_SIZE, oz = c->position.z * CHUNK_SIZE;
        int puestas = 0;
        for (size_t s = 0; s < c->subchunks.size() && puestas < 3; ++s) {
            const PalettedSubChunk& sc = c->subchunks[s];
            bool conHojas = false;
            for (size_t i = 0; i < sc.getPaletteSize() && !conHojas; ++i)
                conHojas = Follaje3D::especieDe(sc.tipoDePaleta(i)) >= 0;
            if (!conHojas) continue;
            for (int sondeo = 0; sondeo < 64 && puestas < 3; ++sondeo) {
                const uint32_t r = dado();
                const int lx = (int)(r & 15u), lz = (int)((r >> 4) & 15u), ly = (int)((r >> 8) & 15u);
                const BlockType hoja = sc.getBlock(lx, ly, lz);
                if (Follaje3D::especieDe(hoja) < 0) continue;
                static const int DIR[5][3] = { { 0, 1, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                const int* d = DIR[(r >> 12) % 5u];
                const int x = ox + lx + d[0], y = (int)s * SUBCHUNK_HEIGHT + ly + d[1], z = oz + lz + d[2];
                if (y < 2 || y >= CHUNK_HEIGHT - 1) continue;
                if (getBlock(x, y, z) != BLOCK_AIR) continue;
                if (((r >> 16) & 3u) != 0u) continue;                     // 1 de cada 4: crece despacio
                const BlockType abajo = getBlock(x, y - 1, z);
                if (abajo != BLOCK_AIR && !esHojaDeArbol(abajo) && !esTroncoDeArbol(abajo) && !isRama(abajo)) continue;
                if (std::fabs((float)x + 0.5f - jugador.x) < 1.2f && std::fabs((float)z + 0.5f - jugador.z) < 1.2f &&
                    (float)y > jugador.y - 1.0f && (float)y < jugador.y + 2.2f) continue;
                bool rama = false;
                for (int dx = -2; dx <= 2 && !rama; ++dx)
                    for (int dy = -2; dy <= 2 && !rama; ++dy)
                        for (int dz = -2; dz <= 2 && !rama; ++dz) {
                            const BlockType m = getBlock(x + dx, y + dy, z + dz);
                            rama = esTroncoDeArbol(m) || isRama(m);
                        }
                if (!rama) continue;
                setBlock(x, y, z, hoja);
                ++puestas;
            }
        }
        return puestas;
    }

    void crecerBiznagas() {
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (!c || !c->isGenerated) continue;

            bool alguna = false;

            for (int x = 0; x < CHUNK_SIZE; ++x)
                for (int z = 0; z < CHUNK_SIZE; ++z)
                    for (int y = 1; y < CHUNK_HEIGHT; ++y) {
                        const BlockType b = c->getBlock(x, y, z);
                        if (!Compuesto::Biznaga::esBiznaga(b)) continue;
                        if (Compuesto::Biznaga::estaHecha(b)) continue;

                        c->setBlock(x, y, z, Compuesto::Biznaga::crecida(b));
                        alguna = true;
                    }

            // Solo se rehace la malla si de verdad crecio alguna: si no,
            // remallar seria trabajo tirado.
            if (alguna) {
                c->needsRebuild = true;
                c->isModified = true;
            }
        }
    }

    void marcarChunksConTunas() {
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (c == nullptr || !c->isGenerated || c->needsRebuild) continue;

            bool tiene = false;
            for (int x = 0; x < CHUNK_SIZE && !tiene; ++x)
                for (int z = 0; z < CHUNK_SIZE && !tiene; ++z)
                    for (int y = 0; y < CHUNK_HEIGHT; ++y)
                        if (esTuna(c->getBlock(x, y, z))) { tiene = true; break; }

            if (tiene) c->needsRebuild = true;
        }
    }

    // ========================================================================
    // ⭐ QUE EL FUEGO DEL HORNO SE VEA MOVER
    // ========================================================================
    // El mesher decide la textura de cada cara EN EL MOMENTO DE MALLAR, así
    // que un horno encendido se queda con el cuadro que hubiera entonces: el
    // fuego saldría congelado. Para animarlo hay que remallar su chunk cada
    // vez que cambia el cuadro.
    //
    // El fuego cambia 8 veces por segundo. Escanear los 32.768 bloques de
    // cada chunk a ese ritmo (que es lo que hace marcarChunksConTunas, donde
    // el cambio es de minutos) costaría carísimo. Aquí se lleva una LISTA de
    // qué chunks tienen horno, que se actualiza sola al poner o quitar uno
    // (ver setBlock), así que el tick por cuadro solo recorre esa lista.
    //
    // Un mundo sin hornos no paga absolutamente nada: la lista está vacía.
    std::set<Vec3i> chunksConHorno;

    // Apunta o borra el chunk de la lista según lo que se acabe de colocar.
    // Lo llama setBlock, que es por donde pasan todos los cambios de bloque.
    void anotarHorno(const Vec3i& chunkPos, BlockType puesto, BlockType habia) {
        if (esHornoEncendido(puesto)) {
            chunksConHorno.insert(chunkPos);
        } else if (esHornoEncendido(habia)) {
            // Se quitó uno: puede que el chunk ya no tenga ninguno, pero
            // comprobarlo exigiría recorrerlo entero. Se deja en la lista y
            // ya se depura sola en el siguiente tick (ver marcarChunksConHorno),
            // que es donde el recorrido sale gratis porque hay que mirar el
            // chunk de todas formas.
            (void)habia;
        }
    }

    void marcarChunksConHorno() {
        if (chunksConHorno.empty()) return;

        for (auto it = chunksConHorno.begin(); it != chunksConHorno.end(); ) {
            auto ic = chunks.find(*it);
            if (ic == chunks.end() || !ic->second || !ic->second->isGenerated) {
                // El chunk se descargó: fuera de la lista.
                it = chunksConHorno.erase(it);
                continue;
            }

            Chunk* c = ic->second;

            // Comprobar que de verdad sigue habiendo un horno encendido. Es
            // lo que depura la lista cuando el jugador apaga o pica uno.
            bool tiene = false;
            for (int x = 0; x < CHUNK_SIZE && !tiene; ++x)
                for (int z = 0; z < CHUNK_SIZE && !tiene; ++z)
                    for (int y = 0; y < CHUNK_HEIGHT; ++y)
                        if (esHornoEncendido(c->getBlock(x, y, z))) {
                            tiene = true; break;
                        }

            if (!tiene) { it = chunksConHorno.erase(it); continue; }

            if (!c->needsRebuild) c->needsRebuild = true;
            ++it;
        }
    }

    // ⭐ REHACER LA LUZ AL CAMBIAR LA HORA
    //
    // El brillo de cada cara se calcula al construir el mesh, asi que si no se
    // rehacen los chunks la noche no se notaria: el mundo se quedaria con la
    // luz que tenia cuando se malló.
    //
    // No se puede remallar el mundo entero cada vez que cambia la hora: son
    // cientos de chunks y daria un tiron. Se hace por PASOS:
    //
    //   - Solo cuando la luz cambia de verdad (un escalon de 1/32). Entre
    //     escalones no se toca nada, y en pleno dia o plena noche, cuando
    //     luzSolar() es constante, no se remalla NUNCA.
    //   - Y aun entonces, un puñado de chunks por vez, empezando por los mas
    //     cercanos al jugador: son los que se ven.
    //
    // Con el dia de 12 minutos, la transicion de amanecer dura 2 minutos de
    // reloj, asi que los 32 escalones se reparten a uno cada ~4 segundos: el
    // cambio se ve gradual y nunca hay dos remallados seguidos.
    float luzYaMallada = -1.0f;

    // Desde donde se refresco el follaje por ultima vez (ver
    // actualizarHojasQueSeMueven). Se arranca muy lejos para que la primera
    // pasada siempre entre.
    float hojasUltimaX = -1e9f;
    float hojasUltimaZ = -1e9f;

    void actualizarLuzDelCielo(const Vec3& posJugador) {
        const float ahora = luzSolar();

        // Cuantizar a 32 escalones: por debajo de eso el cambio de brillo es
        // invisible y remallar seria trabajo tirado.
        // Cuantos escalones, lo decide la opcion SUAVIDAD DE LUZ.
        const float pasos = (float)Opciones::pasosDeLuz(g_opciones);
        const float paso = floorf(ahora * pasos) / pasos;
        if (paso == luzYaMallada) return;
        luzYaMallada = paso;

        // Ordenar por cercania al jugador y marcar solo los primeros.
        const int cjx = (int)floorf(posJugador.x) / CHUNK_SIZE;
        const int cjz = (int)floorf(posJugador.z) / CHUNK_SIZE;

        std::vector<std::pair<int, Chunk*>> cerca;
        cerca.reserve(chunks.size());
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (c == nullptr || !c->isGenerated || c->needsRebuild) continue;
            const int dx = par.first.x - cjx, dz = par.first.z - cjz;
            cerca.emplace_back(dx * dx + dz * dz, c);
        }
        std::sort(cerca.begin(), cerca.end(),
                  [](const std::pair<int, Chunk*>& a,
                     const std::pair<int, Chunk*>& b) {
                      return a.first < b.first;
                  });

        // Presupuesto por escalon. Con 32 escalones repartidos en la
        // transicion, da tiempo de sobra a cubrir lo que se ve.
        constexpr size_t POR_PASO = 24;
        const size_t n = cerca.size() < POR_PASO ? cerca.size() : POR_PASO;
        for (size_t i = 0; i < n; ++i) cerca[i].second->needsRebuild = true;
    }

    // ========================================================================
    // ⭐ QUE EL FOLLAJE SE MUEVA: REMALLAR LO QUE EL JUGADOR ROZA
    // ========================================================================
    // La deformacion de la hoja se calcula en el mesher (ver quadLibre), asi
    // que para que se VEA moverse hay que rehacer la malla. Esto decide cuando
    // y de que chunks, y es donde se controla el coste entero del efecto.
    //
    // ----------------------------------------------------------------------
    // POR QUE NO SE REMALLA SIEMPRE NI DE TODO
    // ----------------------------------------------------------------------
    // Remallar un chunk cuesta milisegundos. Hacerlo de los ~113 cargados en
    // cada frame es sencillamente imposible dentro del presupuesto. Pero es
    // que ademas no hace falta, por dos razones que se ven en el juego:
    //
    //   1. EL EMPUJE SOLO LLEGA A 1.6 BLOQUES. Un chunk a 40 bloques no tiene
    //      una sola hoja dentro del radio del jugador: rehacerlo daria una
    //      malla identica a la que ya tiene.
    //   2. LA BRISA ES DE 4 CENTIMETROS. A distancia no se distingue, y lo que
    //      no se distingue no se paga.
    //
    // Asi que se remalla un anillo corto alrededor del jugador --RADIO_HOJAS
    // chunks-- y solo cuando el jugador se ha MOVIDO de verdad.
    //
    // ----------------------------------------------------------------------
    // EL UMBRAL DE MOVIMIENTO ES LO QUE HACE QUE ESTO SEA BARATO
    // ----------------------------------------------------------------------
    // Un jugador quieto no mueve nada, asi que no se remalla NADA: mirar
    // alrededor sin andar cuesta cero. Solo se paga mientras se camina, que es
    // justo cuando el efecto se ve.
    //
    // Y la brisa se refresca a un ritmo suelto (INTERVALO_BRISA) para que el
    // follaje no se quede congelado del todo estando parado.
    // ⭐ EL DETALLE DE LA HIERBA 3D SIGUE AL JUGADOR (MataPasto.h, nivelPorDistancia).
    // Cada chunk se mallo con un anillo de detalle; cuando el jugador se acerca
    // o se aleja lo bastante, se pide rehacerlo. Con histeresis (4 bloques para
    // subir, 8 para bajar) para que pasear por un borde no lo rehaga en bucle.
    // Solo se mira cada 2 bloques andados: parado cuesta cero.
    float mataUltimaX = 1e9f, mataUltimaZ = 1e9f;
    // ⭐ LO QUE VE LA CAMARA: los 6 planos del frustum, sacados de las matrices
    // fijas de GL (proyeccion x vista). Un bloque cuya esfera cae entera fuera
    // de alguno no se manda a la GPU. (Antes solo se quitaba lo de DETRAS:
    // los lados de la pantalla se dibujaban igual. MEDIDO en el resumen.)
    struct VistaGL {
        float p[6][4];
        void tomar() {
            float pr[16], mv[16], m[16];
            glGetFloatv(GL_PROJECTION_MATRIX, pr);
            glGetFloatv(GL_MODELVIEW_MATRIX, mv);
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r) {
                    float s = 0.0f;
                    for (int k = 0; k < 4; ++k) s += pr[k * 4 + r] * mv[c * 4 + k];
                    m[c * 4 + r] = s;
                }
            auto fila = [&](int r, float* o) { o[0] = m[r]; o[1] = m[4 + r]; o[2] = m[8 + r]; o[3] = m[12 + r]; };
            float f0[4], f1[4], f2[4], f3[4];
            fila(0, f0); fila(1, f1); fila(2, f2); fila(3, f3);
            for (int i = 0; i < 4; ++i) {
                p[0][i] = f3[i] + f0[i]; p[1][i] = f3[i] - f0[i];
                p[2][i] = f3[i] + f1[i]; p[3][i] = f3[i] - f1[i];
                p[4][i] = f3[i] + f2[i]; p[5][i] = f3[i] - f2[i];
            }
            for (int k = 0; k < 6; ++k) {
                const float l = std::sqrt(p[k][0] * p[k][0] + p[k][1] * p[k][1] + p[k][2] * p[k][2]);
                if (l > 1e-6f) for (int i = 0; i < 4; ++i) p[k][i] /= l;
            }
        }
        bool ve(float x, float y, float z, float r) const {
            for (int k = 0; k < 6; ++k)
                if (p[k][0] * x + p[k][1] * y + p[k][2] * z + p[k][3] < -r) return false;
            return true;
        }
    };

    // ⭐ CADA ANILLO, SOLO LOS EMPUJES QUE LE LLEGAN. Todos los vertices de todas
    // las fibras recorrian los 24 empujes; un anillo a 20 m no puede tocar el
    // pie del jugador. Se copian a `out` los que alcanzan la banda [lo, hi] (en
    // metros desde los ojos, en planta) y se devuelve cuantos.
    static int empujesDeBanda(float lo, float hi, float px, float pz, float* out, float* forma = nullptr) {
        int n = 0;
        const int total = (std::min)(g_nEmpujeMata, 24);
        for (int i = 0; i < total; ++i) {
            const float* e = &g_empujeMata[i * 4];
            const float r = std::fabs(e[3]) + 1.0f;     // + lo que mide la fibra mas larga
            const float dx = e[0] - px, dz = e[2] - pz;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (d + r < lo || d - r > hi) continue;
            for (int k = 0; k < 4; ++k) out[n * 4 + k] = e[k];
            if (forma) for (int k = 0; k < 4; ++k) forma[n * 4 + k] = g_formaMata[i * 4 + k];
            ++n;
        }
        return n;
    }

    // ⭐⭐ EL CESPED DENSO (render/CespedDenso.h): 100 000 fibras arriba y 1000 en
    // cada pared al aire, nacidas de los pixeles verdes de la textura del pasto,
    // en todo el pasto hasta 40 m. Un VBO con el parche, subido una vez, y otro
    // con las INSTANCIAS de este cuadro (8 floats por bloque); dos llamadas por
    // anillo de distancia (arriba y paredes). Sin instancing en el driver, una
    // llamada por bloque (los mas cercanos) con la instancia como atributo
    // constante. Va tras el pase opaco del terreno, con su profundidad escrita.
    // VW_SIN_CESPED=1 lo apaga (A/B de rendimiento en la misma build).
    //
    // ⭐ EL CESPED 3D SE PREPARA ANTES DE MALLAR, NO EN EL PRIMER CUADRO
    // (2026-12-17). PEDIDO: "has un agente que mejore el rendiminto y tiempo de
    // carga y actualizacion".
    // Antes se preparaba en el primer cuadro dentro del mundo: ese cuadro se
    // alargaba (shader, tres PNG, el suelo horneado, dos capas del array), y
    // al acabar marcaba para REMALLAR todos los chunks ya hechos en la pantalla
    // de carga (salian con la cara verde del PNG y las briznas del mallador).
    // O sea: todo lo cargado se mallaba dos veces justo cuando el jugador
    // empieza a moverse, y se veia el cambio de la cara verde a la tierra.
    // Ahora se prepara en cuanto se sabe que se entra a un mundo (la pantalla
    // de carga, o la carga directa antes de mallar nada): cada chunk se malla
    // UNA vez, ya con el cesped activo. Lo que se ve al final es lo mismo.
    // Con DETALLE = 0 o VW_SIN_CESPED no hace nada, igual que el dibujo.
    // MEDIDO (banco, UHD 620, A/B intercalado, mediana de 3): chunks a
    // remallar al activarse 0 (antes todos los cargados, ~130); primer cuadro
    // dentro del mundo 4,62 -> 3,27 s junto con los iconos y Predecod.
    void prepararCespedDenso() { dibujarCespedDenso(true); }
    void dibujarCespedDenso(bool soloPreparar = false);

    // ⭐⭐ EL MUSGO Y LAS ENREDADERAS (render/MusgoGPU.h): 9000 fibras por cara,
    // forma y crecimiento en el shader. Igual que el cesped: un parche fijo en
    // la GPU, una instancia por cara cubierta, por anillos de distancia.
    // Solo lo de una vez (programa, parche), sin dibujar: la pantalla de
    // carga lo adelanta para que no caiga en el primer cuadro del mundo.
    void prepararMusgoGPU() { dibujarMusgoGPU(true); }
    void dibujarMusgoGPU(bool soloPreparar = false);

    void actualizarDetalleMata(const Vec3& posJugador) {
        const float mx = posJugador.x - mataUltimaX, mz = posJugador.z - mataUltimaZ;
        if (mx * mx + mz * mz < 4.0f) return;
        mataUltimaX = posJugador.x; mataUltimaZ = posJugador.z;
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (!c || !c->isGenerated || c->needsRebuild || !c->tieneMata) continue;
            const int hecho = c->nivelMata.load();
            if (hecho < 0) continue;
            const float dx = (float)(c->position.x * CHUNK_SIZE) + 8.0f - posJugador.x;
            const float dz = (float)(c->position.z * CHUNK_SIZE) + 8.0f - posJugador.z;
            const float d = std::sqrt(dx * dx + dz * dz);
            if (MataPasto::nivelPorDistancia(d, -4.0f) > hecho ||
                MataPasto::nivelPorDistancia(d, +8.0f) < hecho)
                c->needsRebuild = true;
        }
    }
    void actualizarHojasQueSeMueven(const Vec3& posJugador);

    void startGenerationWorkers() {
        if (genRunning.load()) return;
        unsigned hw = std::thread::hardware_concurrency();
        int count = (hw >= 4) ? 2 : 1;   // dejar núcleos libres para render y audio
        genRunning.store(true);
        for (int i = 0; i < count; i++) {
            genThreads.emplace_back(&World::generationWorker, this);
        }
        std::cout << "⚡ Generacion asincrona: " << count << " hilos" << std::endl;
    }
    int integrarMallasDeWorkers(int tope);
    bool capturarBorde(Chunk* chunk, Render::BordeVecinos& borde);
    void mallaWorker(int indice);

    void startMallaWorkers() {
        if (mallaRunning.load()) return;

        // Los hilos salen del perfil de la maquina, que ya reserva uno para el
        // hilo principal (que dibuja) y otro para el sistema.
        //
        // ⭐ EL TOPE SUBE DE 3 A 4.
        //
        // El razonamiento viejo decia "a partir de 3 el cuello deja de ser
        // construir la geometria y pasa a ser subirla a la GPU". Es cierto como
        // limite teorico, pero el numero estaba puesto a ojo -- y en esta
        // maquina (i7 de 4 nucleos, 8 hilos) deja la mitad de la CPU parada.
        //
        // Con 4 hilos de mallado mas 2 de generacion mas el principal son 7 de
        // 8 logicos: uno libre para el sistema, que es justo lo que hace falta.
        // El reparto sigue saliendo del perfil, asi que una maquina de 4 hilos
        // logicos seguira usando 2 y no se ahoga.
        //
        // ⚠️ Esto NO arregla por si solo la cola de salida (se midieron 437
        // mallas terminadas esperando con los 3 workers ociosos): eso es el
        // ritmo de subida a GPU, que se trata aparte. Mas hilos ayudan cuando
        // el cuello es construir; cuando es integrar, hay que integrar mas.
        int count = g_perfil.hilosTrabajo - 2;
        if (count < 1) count = 1;
        if (count > 4) count = 4;
        // Nunca mas hilos que huecos de baliza: el indice se usa para indexar
        // g_baliza sin comprobar nada mas alla de esto.
        if (count > MAX_WORKERS_MALLA) count = MAX_WORKERS_MALLA;

        // Las balizas arrancan limpias. Importa al reabrir un mundo: una baliza
        // heredada de la partida anterior, con `activo` puesto y un latido
        // viejisimo, dispararia el vigilante en el primer frame.
        for (int i = 0; i < MAX_WORKERS_MALLA; ++i) {
            g_baliza[i].activo.store(false);
            g_baliza[i].fase.store(0);
            g_baliza[i].ticks.store(0);
            g_baliza[i].celdas.store(0);
            g_baliza[i].ultimoLatido.store(glfwGetTime());
        }

        mallaRunning.store(true);
        for (int i = 0; i < count; i++) {
            mallaThreads.emplace_back(&World::mallaWorker, this, i);
        }
        std::cout << "⚡ Mallado asincrono: " << count << " hilos" << std::endl;
    }

    void stopMallaWorkers() {
        if (!mallaRunning.load()) return;
        mallaRunning.store(false);
        mallaQueueCV.notify_all();
        for (auto& t : mallaThreads) {
            if (t.joinable()) t.join();
        }
        mallaThreads.clear();

        {
            std::lock_guard<std::mutex> lock(mallaQueueMutex);
            mallaQueue.clear();
        }
        // ⭐ HAY QUE SOLTAR EL CANDADO DE LO QUE QUEDO A MEDIAS.
        //
        // Un chunk encolado tiene isUpdatingMesh puesto. Si se descarta su
        // malla sin soltarlo, ese chunk queda bloqueado para siempre: ni se
        // malla ni se dibuja. Es el mismo agujero que cerro el guard RAII,
        // por otra puerta.
        //
        // ⚠️ LAS POSICIONES SE COPIAN Y EL LOCK SE SUELTA ANTES DE USARLAS.
        //
        // Llamar a getChunk() con mallaDoneMutex tomado es pedir un
        // interbloqueo: getChunk toca el mapa de chunks y el cache, que otros
        // caminos tocan en el orden contrario. El sintoma fue exactamente ese
        // -- el juego se colgaba al cargar un mundo, sin error ni crash, con
        // el log cortado justo despues de arrancar los hilos.
        std::vector<Chunk*> aSoltar;
        {
            std::lock_guard<std::mutex> lock(mallaDoneMutex);
            aSoltar.reserve(mallaDone.size());
            for (auto& r : mallaDone) aSoltar.push_back(r.chunk);
            mallaDone.clear();
        }

        // Los hilos ya estan parados (el join de arriba), asi que estos
        // punteros no los esta tocando nadie y sus chunks siguen vivos: la
        // descarga no puede haberlos soltado porque el candado estaba puesto.
        for (Chunk* c : aSoltar) {
            if (c) {
                c->isUpdatingMesh.store(false, std::memory_order_release);
                c->needsRebuild = true;
            }
        }
        mallaInFlight.clear();
    }

    void stopGenerationWorkers() {
        if (!genRunning.load()) return;
        genRunning.store(false);
        genQueueCV.notify_all();
        for (auto& t : genThreads) {
            if (t.joinable()) t.join();
        }
        genThreads.clear();

        // Descartar lo que quedara a medias
        {
            std::lock_guard<std::mutex> lock(genQueueMutex);
            genQueue.clear();
        }
        std::lock_guard<std::mutex> lock(genDoneMutex);
        for (auto& r : genDone) {
            if (r.chunk) deallocateChunk(r.chunk);
        }
        genDone.clear();
        genInFlight.clear();
    }

private:
    // Integra en el mundo los chunks que los workers hayan terminado.
    bool coserLuzEntre(Chunk* a, Chunk* b, int dx, int dz,
                       int yDesde = 0, int yHasta = CHUNK_HEIGHT - 1);

    // ========================================================================
    // ⭐ EL AGUA QUE NACE SIN SUELO SE PONE A CAER SOLA
    // ========================================================================
    // LO QUE ESTO ARREGLA: un rio que pasa sobre una cueva.
    //
    // La proteccion de CaveGenerator::LOSA_LECHO impide que la generacion abra
    // el suelo JUSTO bajo un cauce, pero no puede cubrir todos los casos: un
    // mundo ya guardado con el bug, una galeria que llega por un lado, o el
    // propio jugador picando bajo el rio. En cualquiera de esos, queda agua
    // apoyada en nada.
    //
    // Y el motor no la tira, porque su simulacion es PEREZOSA a proposito: la
    // cola de agua solo se llena cuando el jugador toca algo (es lo que hace
    // que un oceano intacto no gaste un ciclo de CPU). Un rio sobre un vacio se
    // queda flotando indefinidamente porque nadie lo ha empujado.
    //
    // Esto lo despierta al integrar el chunk: se busca agua con aire debajo y
    // se encola. A partir de ahi el flujo normal hace el resto -- el agua cae,
    // y si abajo hay una galeria, entra en ella. Eso ES la cascada que se
    // pidio: no hay codigo de "cascada", hay agua a la que se deja caer.
    //
    // ------------------------------------------------------------------------
    // POR QUE ES BARATO
    // ------------------------------------------------------------------------
    // Solo se mira la franja de alturas donde puede haber rios (por encima del
    // nivel del mar), y solo las celdas que YA son agua. En un chunk sin agua
    // en esa franja no se encola nada y el barrido es una pasada de lecturas
    // de paleta, sin escribir.
    //
    // ⭐ 2026-12-17: Y EL AGUA QUE ESPERABA EN LA FRONTERA. PEDIDO: "arregla que las
    // cascadas no se actualizan de verdad, si un bloque detecta minimo un espacio de
    // aire, lo rellenara de todas las maneras fisicas posibles [...] y esto debe ser
    // realista y veloz". MEDIDO (banco 'C' con el censo, VOXELWORLD_BENCH_AGUA_CENSO):
    // 648 celdas de agua dormidas en el borde de un chunk frente a aire del vecino. El
    // motor no cruza a lo que no esta cargado; el agua que llegaba alli se paraba y, al
    // llegar el vecino, nadie la despertaba. Ahora el motor apunta esa agua
    // (VHFE::Motor::despertarFrontera) y el chunk que llega la despierta: solo la que
    // se estaba moviendo.
    // Lo de abajo (el agua sin suelo) queda como estaba, con su franja y su tope, a
    // proposito. MEDIDO: despertar al cargar TODA el agua con aire al lado llevo el
    // motor a 41.000 celdas activas en 24 s (el agua de cuevas y barrancos que deja el
    // generador, inundandolos), una ola tardaba 1,9 s en vez de 1,2 ms, la cascada que
    // abre el jugador tardaba 20 s en vez de 1 y el juego bajaba de 110 a 30 FPS; solo
    // la de cielo abierto, 2.222 celdas y lo mismo; y quitando solo la franja del mar,
    // un paseo del banco de cada dos acababa con 14.000 activas y 30 FPS. El agua que
    // el generador deja quieta sigue perezosa, como el oceano: se despierta cuando
    // alguien toca algo a su lado (romper, poner, quitar el suelo).
    void despertarAguaSinSuelo(Chunk* c) {
        if (!c || !c->isGenerated) return;
        const size_t esperaban = vhfe.esperanEnFrontera();
        vhfe.despertarFrontera(c->position.x * CHUNK_SIZE, c->position.z * CHUNK_SIZE, CHUNK_SIZE);
        aguaDespiertaAlCargar += (long long)(esperaban - vhfe.esperanEnFrontera());

        // La franja util: del nivel del mar hacia arriba. Por debajo esta el
        // oceano, que se sostiene solo y no hay que tocar -- despertarlo seria
        // justo lo que la simulacion perezosa evita.
        const int yMin = TerrainGen::ChunkGenerator::SEA_LEVEL + 1;

        const int baseX = c->position.x * CHUNK_SIZE;
        const int baseZ = c->position.z * CHUNK_SIZE;

        int encoladas = 0;
        // Tope por chunk: si un mundo viejo tiene mucha agua colgando, se
        // despierta a lo largo de varios frames en vez de llenar la cola de
        // golpe. La simulacion ya reencola lo que quede pendiente.
        constexpr int MAX_POR_CHUNK = 64;

        for (int x = 0; x < CHUNK_SIZE && encoladas < MAX_POR_CHUNK; ++x)
            for (int z = 0; z < CHUNK_SIZE && encoladas < MAX_POR_CHUNK; ++z)
                for (int y = yMin; y < CHUNK_HEIGHT - 1; ++y) {
                    const BlockType b = c->getBlock(x, y, z);
                    if (!esAguaCualquiera(b)) continue;

                    // ¿Que hay debajo? Si es aire, esta agua no se sostiene. Y
                    // la que fluye tiene que comprobar que algo la alimenta:
                    // cubre tambien un flujo que se guardo a medias.
                    const BlockType abajo = c->getBlock(x, y - 1, z);
                    if (abajo != BLOCK_AIR && AguaFlujo::esFuente(b)) continue;

                    scheduleWaterUpdate(baseX + x, y, baseZ + z);
                    if (++encoladas >= MAX_POR_CHUNK) break;
                }
    }

    // Cose un chunk con sus cuatro vecinos, en los DOS sentidos.
    //
    // Los dos sentidos importan: al llegar un chunk nuevo puede tanto RECIBIR
    // luz de un vecino ya iluminado como DARSELA (si el nuevo es un claro y el
    // viejo estaba a oscuras contra el vacio). Coser en un solo sentido dejaria
    // la mitad de los bordes mal.
    // `soloLado` acota la costura a las fronteras que de verdad pueden haber
    // cambiado. -1 = las cuatro (lo que hace falta al integrar un chunk nuevo).
    //
    // ⭐ POR QUE IMPORTA, MEDIDO: coser los cuatro lados cuesta 4,2 ms -- mas
    // que recalcular la luz entera del bloque (2,6 ms). Son ocho pasadas (cuatro
    // vecinos, en los dos sentidos) y cada una recorre una pared de 16x512.
    //
    // Pero al colocar o romper UN bloque, solo puede cambiar la luz de la
    // frontera que ese bloque toca -- y solo si esta pegado a ella. Un bloque en
    // el centro del chunk no afecta a ninguna: son 4,2 ms de trabajo cuyo
    // resultado es siempre "no ha cambiado nada".
    // `yDesde..yHasta` acota las alturas de la pared que se recorren. Por
    // defecto, todas (un chunk nuevo hay que coserlo entero).
    void coserLuzConVecinos(const Vec3i& pos, int soloLado = -1,
                            int yDesde = 0, int yHasta = CHUNK_HEIGHT - 1) {
        Chunk* c = getChunk(pos);
        if (!c || !c->isGenerated) return;

        static const int DIRS[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };

        for (int i = 0; i < 4; ++i) {
            if (soloLado >= 0 && i != soloLado) continue;
            const auto& d = DIRS[i];

            Chunk* v = getChunk(Vec3i(pos.x + d[0], 0, pos.z + d[1]));
            if (!v || !v->isGenerated) continue;

            // El vecino le da luz a este...
            if (coserLuzEntre(c, v, d[0], d[1], yDesde, yHasta)) c->needsRebuild = true;
            // ...y este al vecino.
            if (coserLuzEntre(v, c, -d[0], -d[1], yDesde, yHasta)) v->needsRebuild = true;
        }
    }
    void integrateGeneratedChunks();
    TerrainGen::WorldGeneratorAAA* worldGen;  // Nuevo generador AAA
    int seed;
    // ========================================================================
    // ⭐ LA DISTANCIA DE RENDER YA NO ES UNA CONSTANTE
    // ========================================================================
    // Era `const int RENDER_DISTANCE = 5`, con esta justificacion: "bajado de
    // 6 a 5 para sostener 26 FPS. Medido: con 6 el circulo abarca ~113 chunks
    // y el juego caia a 12-19 FPS en los tramos malos".
    //
    // El razonamiento era correcto PARA ESTA MAQUINA. El problema es que el
    // numero se aplicaba igual a todas: una integrada de 2012 y una RTX de
    // 2024 cargaban los mismos 78 chunks. La primera iba a tirones y la
    // segunda desperdiciaba tarjeta viendo cerca.
    //
    // Ahora lo decide PerfilRendimiento.h al arrancar, mirando la GPU, los
    // nucleos y la RAM, y el regulador adaptativo lo afina en caliente segun
    // los FPS que se esten dando de verdad.
    //
    // Sigue siendo una sola variable leida desde muchos sitios, asi que el
    // resto del motor no se entera del cambio.
    int RENDER_DISTANCE = 4;
    bool isGeneratingInitialWorld;  // Flag para evitar reconstrucciones durante generación inicial
    std::string currentWorldPath;  // Ruta del mundo actual para guardar/cargar chunks

    // ⭐⭐⭐ AAA SAVE SYSTEM ⭐⭐⭐
    std::unique_ptr<WorldSaveManager> saveManager;
    std::string saveManagerRuta;   // el mundo para el que se creo saveManager
    bool useAAASystem;  // Flag to use new save system

    // ⭐ ¿Este mundo se guardo con los IDs de bloque ANTIGUOS (antes de
    // reordenarlos)? Si es asi, hay que traducirlos al cargar cada chunk o el
    // mundo apareceria con unos bloques cambiados por otros.
    bool legacyBlockIds = false;

    // ⭐ ¿Y con las CELDAS MIXTAS del formato viejo (el relleno sin altura
    // propia)? Va aparte de `legacyBlockIds` porque son dos cambios de
    // version distintos: un mundo v3 tiene los IDs de bloque buenos pero las
    // mixtas viejas.
    bool mixtoSinAltura = false;

    // ⭐⭐⭐ ADVANCED CHUNK CACHING SYSTEM ⭐⭐⭐
    struct ChunkCacheEntry {
        Chunk* chunk;
        uint64_t lastAccessTime;
        bool isPinned;  // Los chunks visibles no se descargan
    };
    std::map<Vec3i, ChunkCacheEntry> chunkCache;
    const size_t MAX_CACHED_CHUNKS = 1024;  // ⭐⭐⭐ AUMENTADO de 512 a 1024 - más chunks en RAM = menos regeneración
    uint64_t currentFrameTime = 0;

    // ⭐⭐⭐ CHUNK POOL FOR REUSE (Evita allocaciones) ⭐⭐⭐
    std::vector<Chunk*> chunkPool;
    const size_t CHUNK_POOL_SIZE = 100;  // ⭐⭐⭐ AUMENTADO de 50 a 100 para mejor rendimiento
    std::mutex poolMutex;

    // ⭐⭐⭐ BATCH SAVING SYSTEM ⭐⭐⭐
    std::vector<Vec3i> pendingSaveChunks;
    std::mutex saveMutex;
    std::atomic<int> totalChunksSaved{0};
    std::atomic<int> totalChunksLoaded{0};

    // ⭐⭐⭐ PERFORMANCE METRICS ⭐⭐⭐
    struct PerformanceMetrics {
        float avgLoadTimeMs = 0.0f;
        float avgSaveTimeMs = 0.0f;
        int chunksLoadedThisSecond = 0;
        int chunksSavedThisSecond = 0;
        float cacheHitRate = 0.0f;
        int cacheHits = 0;
        int cacheMisses = 0;
        float avgGenerationTimeMs = 0.0f;
        float avgMeshBuildTimeMs = 0.0f;
    };
    PerformanceMetrics perfMetrics;

    // ⭐⭐⭐ TIME BUDGET SYSTEM ⭐⭐⭐
    const float MAX_GENERATION_TIME_MS = 4.0f;   // Máximo 4ms para generación por frame
    const float MAX_MESH_BUILD_TIME_MS = 8.0f;   // Máximo 8ms para meshes por frame
    const float TARGET_FRAME_TIME_MS = 16.67f;   // 60 FPS target

    // Generar semilla aleatoria basada en el tiempo (función estática)
    static int generarSemillaAleatoria() {
        auto now = std::chrono::high_resolution_clock::now();
        auto duration = now.time_since_epoch();
        auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(duration).count();
        return static_cast<int>(millis % 2147483647); // Limitar a int positivo
    }

    // Calcular la semilla final (aleatorio o especificado)
    static int calcularSemilla(int worldSeed) {
        return (worldSeed == -1) ? generarSemillaAleatoria() : worldSeed;
    }
    Chunk* allocateChunk(const Vec3i& pos);

    void deallocateChunk(Chunk* chunk) {
        if (!chunk) return;

        std::lock_guard<std::mutex> lock(poolMutex);

        // ⭐ PROTECCIÓN CRÍTICA: Verificar que el chunk es válido
        if (!chunk) return;

        try {
            // ⭐ EL VBO LO LIBERA EL DESTRUCTOR DE TextureBatch, Y SOLO EL.
            //
            // Aqui se liberaba a mano y ACTO SEGUIDO se hacia `delete batch`,
            // cuyo destructor vuelve a liberar el mismo nombre. El segundo
            // glDeleteBuffers recibe un nombre ya borrado; hoy es inofensivo
            // (OpenGL ignora nombres desconocidos en silencio), pero si el
            // driver hubiera reciclado ese nombre para otro buffer entre medias
            // se estaria borrando geometria viva de otro chunk.
            //
            // Con un solo dueño esa ventana desaparece. `delete batch` basta.
            if (chunkPool.size() < CHUNK_POOL_SIZE) {
                chunk->liberarMalla();
                chunkPool.push_back(chunk);
            } else {
                // Si el pool está lleno, eliminar el chunk
                chunk->liberarMalla();
                delete chunk;
            }
        } catch (const std::exception& e) {
            std::cerr << "⚠️ Error al liberar chunk: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "⚠️ Error desconocido al liberar chunk" << std::endl;
        }
    }

    // ⭐⭐⭐ ADVANCED CHUNK CACHE ⭐⭐⭐
    Chunk* getFromCache(const Vec3i& pos) {
        auto it = chunkCache.find(pos);
        if (it != chunkCache.end()) {
            // Cache HIT
            it->second.lastAccessTime = currentFrameTime;
            perfMetrics.cacheHits++;
            return it->second.chunk;
        }

        // Cache MISS
        perfMetrics.cacheMisses++;
        return nullptr;
    }

    void addToCache(const Vec3i& pos, Chunk* chunk, bool pinned = false) {
        // Si el caché está lleno, eliminar el chunk menos recientemente usado (LRU)
        if (chunkCache.size() >= MAX_CACHED_CHUNKS) {
            evictLRUChunk();
        }

        ChunkCacheEntry entry;
        entry.chunk = chunk;
        entry.lastAccessTime = currentFrameTime;
        entry.isPinned = pinned;

        chunkCache[pos] = entry;
    }

    void evictLRUChunk() {
        // ⚠️ HACE FALTA SABER SI SE ENCONTRO CANDIDATO, NO SOLO CUAL.
        //
        // Antes esto era `Vec3i oldestPos;` a secas. Vec3i se construye por
        // defecto en (0,0,0), asi que cuando el bucle NO encontraba ningun
        // chunk no-pinned --que pasa siempre que el jugador esta quieto, porque
        // updateCachePinning pinnea todo lo que tiene cerca-- se caia al final
        // con oldestPos = (0,0,0) y se BORRABA DEL CACHE EL CHUNK DEL SPAWN,
        // que no tenia nada que ver.
        //
        // Eso rompe la invariante que el propio proyecto declara obligatoria:
        // el cache guarda punteros a chunks que viven en `chunks`, y las dos
        // estructuras tienen que ir a la par. Desincronizarlas es el camino a
        // los chunks duplicados y la doble liberacion que ya se sufrio una vez.
        bool hallado = false;
        Vec3i oldestPos;
        uint64_t oldestTime = UINT64_MAX;

        // Encontrar el chunk no-pinned más antiguo
        for (auto& pair : chunkCache) {
            if (!pair.second.isPinned && pair.second.lastAccessTime < oldestTime) {
                oldestTime = pair.second.lastAccessTime;
                oldestPos = pair.first;
                hallado = true;
            }
        }

        // Si TODOS estan pinned no hay nada que desalojar. Se sale sin tocar
        // nada, que es lo correcto: el cache crecera un poco por encima del
        // tope hasta que el jugador se mueva y algo se despinnee.
        if (!hallado) return;

        // Eliminar del caché (pero mantener en chunks si está ahí)
        auto it = chunkCache.find(oldestPos);
        if (it != chunkCache.end()) {
            // No eliminar el chunk, solo sacarlo del caché
            chunkCache.erase(it);
        }
    }

    void updateCachePinning(const Vec3& playerPos) {
        Vec3i playerChunk = worldToChunkPos(playerPos);

        // Despinnear todos los chunks
        for (auto& pair : chunkCache) {
            pair.second.isPinned = false;
        }

        // Pinnear solo chunks cercanos al jugador
        for (int x = -RENDER_DISTANCE; x <= RENDER_DISTANCE; x++) {
            for (int z = -RENDER_DISTANCE; z <= RENDER_DISTANCE; z++) {
                Vec3i chunkPos(playerChunk.x + x, 0, playerChunk.z + z);
                auto it = chunkCache.find(chunkPos);
                if (it != chunkCache.end()) {
                    it->second.isPinned = true;
                }
            }
        }
    }

public:
    World(int worldSeed = -1) : seed(calcularSemilla(worldSeed)), isGeneratingInitialWorld(true), useAAASystem(true) {
        worldGen = new TerrainGen::WorldGeneratorAAA(seed);

        // Pre-allocar pool de chunks
        std::cout << "⚡ Inicializando Chunk Pool (" << CHUNK_POOL_SIZE << " chunks)..." << std::endl;
        chunkPool.reserve(CHUNK_POOL_SIZE);

        // ⭐ ASYNC DESHABILITADO - causaba crashes
        // Worker threads desactivados, usando generación sincrónica
        std::cout << "✅ Sistema de chunks inicializado (modo sincrónico)" << std::endl;
    }

    // ------------------------------------------------------------------------
    // ⭐ ADOPTAR EL PERFIL DE LA MAQUINA
    // ------------------------------------------------------------------------
    // Se llama una vez, desde main(), en cuanto se ha detectado el hardware.
    //
    // No se hace en el constructor a proposito: el World se crea ANTES de que
    // exista contexto de OpenGL, y sin contexto glGetString devuelve nullptr,
    // asi que ahi todavia no hay nada que adoptar.
    void aplicarPerfil(const Render::Perfil& p) {
        RENDER_DISTANCE = Render::acotarDistancia(p.distanciaRender);
    }

    // La distancia que se esta usando ahora mismo. La consultan la niebla (que
    // tiene que apagarse justo en el borde de lo cargado) y el regulador.
    int distanciaRender() const { return RENDER_DISTANCE; }

    // ------------------------------------------------------------------------
    // ⭐ MOVER LA DISTANCIA EN CALIENTE
    // ------------------------------------------------------------------------
    // Lo usa el regulador adaptativo. Devuelve true si cambio de verdad, que
    // es lo que permite al llamador avisar solo cuando hay noticia.
    //
    // Bajarla NO descarga chunks aqui: de eso ya se encarga updateChunks en su
    // barrido normal, comparando contra el radio actual. Subirla tampoco carga
    // nada de golpe -- los chunks nuevos entran por la cola de generacion, con
    // su presupuesto de siempre. Es lo que evita que un cambio de distancia
    // produzca justo el tiron que se intenta evitar.
    bool ajustarDistancia(int nueva) {
        // Clavada para medir: ni el regulador ni nadie la mueve. Se comprueba
        // AQUI porque es el unico sitio por el que pasan tanto el que sube
        // como el que baja (ver distanciaClavada).
        if (distanciaClavada) return false;
        const int d = Render::acotarDistancia(nueva);
        if (d == RENDER_DISTANCE) return false;
        RENDER_DISTANCE = d;
        return true;
    }

    // ⭐ DISTANCIA CLAVADA, SOLO PARA MEDIR
    //
    // El regulador automatico reparte el rendimiento que sobra en ver mas
    // lejos, y eso IMPIDE comparar dos versiones: una version mas rapida
    // acaba dibujando mas mundo, y el frame vuelve a costar lo mismo. Medido
    // de verdad: el mismo mundo y la misma vista daban 35 chunks y 288.000
    // caras con una version y 59 chunks y 643.000 con la siguiente, solo
    // porque la segunda aguantaba distancia 7 donde la primera cayo a 5.
    //
    // Con esto clavada, las dos versiones dibujan LO MISMO y la diferencia
    // que salga es del codigo. No afecta al juego normal: sin la variable
    // puesta, el regulador manda como siempre.
    bool distanciaClavada = false;

    // Clava la distancia en `d`. Se llama desde el arranque de bench con
    // VOXELWORLD_BENCH_DISTANCIA.
    void clavarDistancia(int d) {
        distanciaClavada = false;          // para que ajustarDistancia deje
        ajustarDistancia(d);
        distanciaClavada = true;
    }

    // ⭐ HASTA DONDE PUEDE SUBIR EL REGULADOR AUTOMATICO.
    //
    // Es lo que el jugador tenga puesto en la barra (traducido a radio real por
    // DistanciaVision), o el perfil de hardware si aun no ha tocado nada.
    //
    // Se define aqui, en World, y no se lee g_gameState directamente desde el
    // regulador porque en este punto del archivo GameState todavia no esta
    // definido -- el mismo motivo que ya obligaba a usar RENDER_DISTANCE para
    // la niebla en vez del ajuste del usuario.
    int techoDistanciaUsuario = 0;   // 0 = sin tocar: manda el perfil

    int techoDistanciaJugador() const {
        return (techoDistanciaUsuario > 0) ? techoDistanciaUsuario
                                           : g_perfil.distanciaRender;
    }

    // ========================================================================
    // ⭐ RECARGA URGENTE: EL JUGADOR ACABA DE MOVER LA BARRA
    // ========================================================================
    // Cambiar la distancia de render no es como caminar. Al caminar entran
    // unos pocos chunks por segundo y el streaming va sobrado; al subir la
    // barra de 4 a 12 entran de golpe CIENTOS, y el jugador esta mirando el
    // menu esperando ver el resultado.
    //
    // El regulador adaptativo hace justo lo contrario de lo que hace falta
    // ahi: ve que el frame se carga, recorta el presupuesto a su suelo
    // (`presup gen=0.5`) y la recarga se arrastra durante medio minuto.
    //
    // Mientras esta marca esta puesta, el presupuesto se fija al MAXIMO y el
    // regulador no lo toca. Es una ventana corta y acotada: se apaga sola en
    // cuanto no queda nada que cargar, o a los SEGUNDOS_URGENCIA como tope
    // duro por si algo se atasca.
    //
    // ⚠️ NO se toca el numero de hilos ni el coste de un chunk. Mallar uno
    // cuesta ~9 ms MEDIDOS (2,4 de celdas + 5,1 de greedy + 1,5 de empaque) y
    // eso no lo cambia ningun presupuesto: lo unico que se hace es dejar de
    // frenar el pipeline mientras dura la avalancha.
    // ⭐ COSTURAS DE LUZ APLAZADAS AL SIGUIENTE FRAME.
    //
    // Coser la luz con los vecinos cuesta 4,2 ms MEDIDOS, y hacerlo dentro de
    // `setBlock` significa pagarlo en el frame en que el jugador coloca el
    // bloque -- justo cuando mas importa la respuesta.
    //
    // Es un mapa por chunk, asi que construir veinte bloques seguidos en el
    // mismo chunk produce UNA costura, no veinte. Eso solo ya es la mayor
    // parte del ahorro cuando el jugador esta construyendo de verdad.
    //
    // ⭐ Y GUARDA LA FRANJA DE ALTURAS QUE SE TOCO (ver FranjaCostura).
    struct FranjaCostura { int yDesde, yHasta; };
    std::map<Vec3i, FranjaCostura> costurasPendientes;

    // Apunta una costura pendiente, ensanchando la franja si ya habia una.
    void apuntarCostura(const Vec3i& pos, int yDesde, int yHasta) {
        auto it = costurasPendientes.find(pos);
        if (it == costurasPendientes.end()) {
            costurasPendientes.emplace(pos, FranjaCostura{ yDesde, yHasta });
        } else {
            if (yDesde < it->second.yDesde) it->second.yDesde = yDesde;
            if (yHasta > it->second.yHasta) it->second.yHasta = yHasta;
        }
    }

    bool   recargaUrgente     = false;
    double urgenciaHasta      = 0.0;
    static constexpr double SEGUNDOS_URGENCIA = 12.0;

    void pedirRecargaUrgente() {
        recargaUrgente = true;
        urgenciaHasta  = glfwGetTime() + SEGUNDOS_URGENCIA;

        // El presupuesto salta al maximo AHORA, sin esperar a la siguiente
        // revision del regulador (que llega cada 12 frames).
        presupuesto.generacionMs = 4.0f;
        presupuesto.malladoMs    = 5.0f;
        presupuesto.subidaMs     = 4.0f;
        presupuesto.descargaMs   = 2.0f;
    }

    int getSeed() const { return seed; }

    // ⭐ Acceso al generador para sistemas que necesitan CONSULTAR el terreno
    // sin generarlo: la fauna pregunta altura, bioma y pendiente para decidir
    // donde puede vivir. Solo lectura; nadie mas debe escribir por aqui.
    TerrainGen::WorldGeneratorAAA* getWorldGen() const { return worldGen; }

    // ⭐ Chunks cargados, solo lectura. La fauna los recorre para saber que
    // zonas del mundo estan activas y poblarlas. No permite modificarlos.
    const std::map<Vec3i, Chunk*>& getChunks() const { return chunks; }

    // ⭐ Nivel de luz (0-15) en una posicion del mundo.
    //
    // Lo necesitan las entidades para iluminarse como el terreno: un animal
    // de noche o dentro de una cueva tiene que verse oscuro. Sin esto, la
    // fauna saldria con su color de mediodia a cualquier hora, que es el
    // fallo tipico al meter entidades en un motor de voxeles.
    //
    // Si el chunk no esta cargado devuelve luz plena en vez de 0: es mejor
    // que un animal al borde del mundo cargado se vea de mas que verlo como
    // una silueta negra.
    uint8_t getLightAt(int x, int y, int z) const {
        if (y < 0 || y >= CHUNK_HEIGHT) return 15;

        const int cx = (x >= 0) ? (x / CHUNK_SIZE) : ((x - CHUNK_SIZE + 1) / CHUNK_SIZE);
        const int cz = (z >= 0) ? (z / CHUNK_SIZE) : ((z - CHUNK_SIZE + 1) / CHUNK_SIZE);

        auto it = chunks.find(Vec3i(cx, 0, cz));
        if (it == chunks.end() || it->second == nullptr) return 15;

        return it->second->getLightLevel(x - cx * CHUNK_SIZE, y, z - cz * CHUNK_SIZE);
    }

    // ⭐⭐⭐ NUEVO: Establecer semilla del mundo (para cargar mundos guardados)
    void setSeed(int newSeed) {
        // ⭐ Parar los workers antes de tocar worldGen: están usándolo, y
        // cualquier chunk a medias correspondería a la semilla anterior.
        bool wasRunning = genRunning.load();
        if (wasRunning) stopGenerationWorkers();

        seed = newSeed;
        // ⭐ CRÍTICO: Regenerar el generador de terreno con la nueva semilla
        if (worldGen) {
            delete worldGen;
        }
        worldGen = new TerrainGen::WorldGeneratorAAA(seed);
        std::cout << "✅ Semilla del mundo establecida: " << seed << std::endl;

        if (wasRunning) startGenerationWorkers();
    }

    // Establecer la ruta del mundo actual para guardar/cargar chunks
    // Ruta del mundo actualmente abierto ("" si no hay ninguno).
    const std::string& getWorldPath() const { return currentWorldPath; }
    void setWorldPath(const std::string& path);

    // Marcar que la generación inicial del mundo ha terminado
    void finishInitialGeneration() {
        isGeneratingInitialWorld = false;
        std::cout << "Generacion inicial completada - rebuilds inmediatos activados" << std::endl;

        // A partir de aquí los chunks se generan en hilos de trabajo. La
        // generación inicial se hace sincrónica a propósito: el jugador no
        // puede entrar al mundo hasta que esté lista.
        startGenerationWorkers();

        // ⭐ Y el MALLADO tambien. Va despues de la generacion inicial a
        // proposito: durante la carga interesa que el hilo principal malle en
        // serie con su barra de progreso, no repartir un trabajo que de todas
        // formas hay que terminar antes de entrar.
        startMallaWorkers();
    }

    // ========================================================================
    // CERRAR EL MUNDO ACTUAL (sin destruir el objeto World)
    // ========================================================================
    // Imprescindible antes de BORRAR un mundo del disco: mientras el
    // WorldSaveManager siga vivo mantiene abiertos los archivos de region y
    // dos hilos de guardado escribiendo en ellos. Windows no deja borrar un
    // archivo abierto, asi que remove_all fallaba con ERROR_SHARING_VIOLATION
    // y el borrado no funcionaba por muchos reintentos que se hicieran.
    //
    // `descartarCambios` evita volcar a disco lo que esta en memoria: si el
    // mundo se va a borrar, guardar antes es trabajo inutil que ademas
    // recrea los archivos que acabamos de intentar eliminar.
    void closeWorld(bool descartarCambios) {
        // 1) Parar los hilos de generacion: siguen tocando el pool y el mapa.
        // El mallado va PRIMERO: sus workers leen chunks que la parada de
        // generacion puede devolver al pool.
        stopMallaWorkers();
        stopGenerationWorkers();

        // 2) Cerrar el sistema de guardado (cierra los ficheros de region).
        if (saveManager) {
            if (!descartarCambios) {
                flushPendingSaves();
                saveManager->shutdown();      // vuelca lo pendiente
            } else {
                saveManager->abandon();       // cierra SIN escribir
            }
            saveManager.reset();
        }

        // 3) Soltar los chunks en memoria.
        for (auto& pair : chunks) delete pair.second;
        chunks.clear();
        g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk
        chunkCache.clear();
        {
            std::lock_guard<std::mutex> lock(pendingMutex);
            pendingBlocks.clear();
        }

        currentWorldPath.clear();
        legacyBlockIds = false;
    }

    ~World() {
        // ⭐ Parar los hilos de generación ANTES de tocar nada más: siguen
        // usando worldGen, el pool de chunks y el mapa de pendientes.
        stopMallaWorkers();
        stopGenerationWorkers();

        // ⭐ Guardar chunks pendientes antes de cerrar
        std::cout << "\n⚡ Guardando chunks pendientes..." << std::endl;
        flushPendingSaves();

        // ⭐ Shutdown AAA Save System (saves all dirty chunks)
        if (saveManager) {
            std::cout << "⭐ Shutting down AAA Save System..." << std::endl;
            saveManager->shutdown();
            saveManager.reset();
        }

        // Limpiar chunks activos
        for (auto& pair : chunks) {
            delete pair.second;
        }
        chunks.clear();
        g_epocaChunks.fetch_add(1, std::memory_order_relaxed);   // ver World::getChunk

        // Limpiar caché de chunks
        chunkCache.clear();

        // Limpiar pool de chunks
        for (Chunk* chunk : chunkPool) {
            delete chunk;
        }
        chunkPool.clear();

        delete worldGen;

        // Mostrar estadísticas finales
        std::cout << "\n📊 Estadísticas finales:" << std::endl;
        std::cout << "   Total chunks cargados: " << totalChunksLoaded.load() << std::endl;
        std::cout << "   Total chunks guardados: " << totalChunksSaved.load() << std::endl;
        std::cout << "   Tasa de cache hit: " << (perfMetrics.cacheHitRate * 100.0f) << "%" << std::endl;
        std::cout << "   Tiempo promedio generación: " << perfMetrics.avgGenerationTimeMs << " ms" << std::endl;
        std::cout << "   Tiempo promedio mesh build: " << perfMetrics.avgMeshBuildTimeMs << " ms" << std::endl;
    }

    Vec3i worldToChunkPos(const Vec3& worldPos) const {
        return Vec3i(
            (int)floor(worldPos.x / CHUNK_SIZE),
            0,
            (int)floor(worldPos.z / CHUNK_SIZE)
        );
    }

    // ⭐ EL ULTIMO CHUNK BUSCADO SE RECUERDA (2026-12-20, ver UltimoBuscado.h).
    // PEDIDO: "mejora el rendimiento". MEDIDO (VW_MUESTREO, vuelo del banco):
    // esta busqueda, dentro de World::getBlock, era la linea mas vista del
    // hilo principal (2,35 %) mas el _Find del arbol (0,8 %).
    // Por hilo; vale mientras no cambie g_epocaChunks, que sube en cada
    // erase/clear/asignacion de `chunks`. Devuelve lo mismo que el find.
    Chunk* getChunk(const Vec3i& chunkPos) {
        thread_local UltimoBuscado<Vec3i, Chunk> ultimo;
        return ultimo.buscar(chunks, this, g_epocaChunks.load(std::memory_order_relaxed), chunkPos);
    }

    // ¿Este chunk se grabo con el generador que escribia bloques
    // equivocados? Se busca un patron IMPOSIBLE en terreno sano.
    //
    // Un arbol normal tiene unas decenas de bloques de tronco en un chunk.
    // El generador roto usaba el tronco de oyamel COMO RELLENO DE TERRENO
    // (creia que el id 6 era arena), asi que aparecian miles, y ademas
    // enterrados: con bloques solidos justo encima, cosa que a un tronco de
    // arbol no le pasa.
    //
    // El umbral es deliberadamente ALTO para no tocar jamas un mundo sano ni
    // una construccion de madera del jugador.
    static bool chunkTerrenoCorrupto(const std::vector<BlockType>& raw) {
        auto idx = [](int x, int y, int z) {
            return (x * CHUNK_HEIGHT + y) * CHUNK_SIZE + z;
        };

        // Se cuenta el VOLUMEN TOTAL de troncos del chunk. Un bosque, por
        // denso que sea, deja unos cientos de bloques de tronco; el generador
        // roto rellenaba el subsuelo entero con ellos, lo que da decenas de
        // miles. Entre ambos casos hay dos ordenes de magnitud, asi que el
        // umbral no necesita ser fino.
        long troncos = 0;
        long troncosBajoTierra = 0;   // por debajo de y=40 no crecen arboles

        for (int x = 0; x < CHUNK_SIZE; ++x) {
            for (int z = 0; z < CHUNK_SIZE; ++z) {
                for (int y = 0; y < CHUNK_HEIGHT; ++y) {
                    const BlockType b = raw[idx(x, y, z)];
                    if (b != BLOCK_WOOD_OYAMEL && b != BLOCK_WOOD_ENCINO &&
                        b != BLOCK_WOOD) continue;
                    ++troncos;
                    if (y < 40) ++troncosBajoTierra;
                }
            }
        }

        // Dos señales independientes, ambas imposibles en un mundo sano:
        //  - Un macizo enorme de madera (el subsuelo relleno de troncos).
        //  - Troncos a profundidad de roca madre, donde no crece nada.
        // Una construccion del jugador no llega a estas cifras salvo que
        // llene un chunk entero de madera a mano, y ni asi bajo tierra.
        return troncos > 3000 || troncosBajoTierra > 1500;
    }
    bool cargarChunkDeDisco(const Vec3i& chunkPos, Chunk* chunk,
                            double* msDisco = nullptr, double* msLuz = nullptr);
    Chunk* getOrCreateChunk(const Vec3i& chunkPos);

    // ========================================================================
    // WRITER DE VOXELES PARA EL GENERADOR AAA
    // ========================================================================
    // Adapta el sistema de generación al layout real del Chunk.
    //
    // Escribe a través de Chunk::setBlock(), que actualiza los subchunks
    // paletizados: la única fuente de verdad de los bloques (el antiguo
    // array espejo blocks[][][] ya no existe).
    //
    // Las guardas de rango viven aquí y en setBlock(), de modo que es
    // imposible que el generador escriba fuera del chunk.
    struct ChunkVoxelWriter {
        Chunk* chunk;
        explicit ChunkVoxelWriter(Chunk* c) : chunk(c) {}

        // ⭐ El tipo sale de Blocks::Id (ver BiomeTypes.h), que hoy son 32
        // bits. Tiene que ser EL MISMO: si aqui se estrechara, el generador
        // podria escribir un ID que este Set trunca en silencio -- que es
        // exactamente como desaparecio la pirita del mundo entero.
        //
        // 32 bits es lo que permite que el generador escriba AGUA CON NIVEL,
        // cuyos IDs viven por encima de 100.000.
        inline void Set(int lx, int y, int lz, TerrainGen::Blocks::Id block) {
            if (lx < 0 || lx >= CHUNK_SIZE) return;
            if (y  < 0 || y  >= CHUNK_HEIGHT) return;
            if (lz < 0 || lz >= CHUNK_SIZE) return;
            chunk->setBlock(lx, y, lz, (BlockType)block);
        }
    };
    void generateChunk(Chunk* chunk);

    // ========================================================================
    // SISTEMA AVANZADO DE ÁRBOLES CON ESPECIES
    // ========================================================================

    // Especies de árboles
    enum TreeSpecies {
        TREE_OAK,        // Roble: Copa ancha y llena
        TREE_PINE,       // Pino: Forma cónica
        TREE_BIRCH,      // Abedul: Alto y delgado
        TREE_WILLOW,     // Sauce: Ramas caídas
        TREE_SMALL_OAK,  // Roble pequeño
        TREE_MOUNTAIN    // Árbol de montaña: Resistente, bajo
    };

    // Generar árbol de roble (forma clásica con copa redondeada) - ULTRA MEJORADO
    // ========================================================================
    // ÁRBOL PEQUEÑO — FORMA FIJA (piramidal de 3 niveles)
    // ========================================================================
    // Silueta exacta pedida, vista desde arriba:
    //
    //   Nivel 0 (base):        Nivel 1:            Nivel 2 (cima):
    //     . # # # .              . . . . .            . . . . .
    //     # # # # #              . # # # .            . . . . .
    //     # # T # #              . # T # .            . . # . .
    //     # # # # #              . # # # .            . . . . .
    //     . # # # .              . . . . .            . . . . .
    //
    // Es decir: anillo de 5x5 con las esquinas recortadas, encima un 3x3
    // macizo, y encima un único bloque de remate. Siempre igual: sin
    // aleatoriedad, para que todos los árboles pequeños compartan silueta.
    //
    // El tronco mide 3 bloques y la copa arranca en el 2º, de modo que el
    // tronco asoma por debajo como en las capturas.
    void generarRobleP(int worldX, int baseY, int worldZ) {
        const int TRUNK_H = 3;

        // ---- TRONCO ----
        for (int i = 0; i < TRUNK_H; ++i) {
            setBlock(worldX, baseY + i, worldZ, BLOCK_WOOD);
        }

        const int topY = baseY + TRUNK_H - 1;   // cota de la copa baja

        // ---- NIVEL 0 y 1: anillo 5x5 sin esquinas ----
        // Se dibuja en dos alturas para dar cuerpo a la copa.
        for (int level = 0; level < 2; ++level) {
            const int y = topY - 1 + level;
            for (int dx = -2; dx <= 2; ++dx) {
                for (int dz = -2; dz <= 2; ++dz) {
                    // Recortar las 4 esquinas del 5x5 -> silueta redondeada
                    if (abs(dx) == 2 && abs(dz) == 2) continue;

                    // No sustituir el tronco
                    if (dx == 0 && dz == 0) continue;

                    if (getBlock(worldX + dx, y, worldZ + dz) == BLOCK_AIR) {
                        setBlock(worldX + dx, y, worldZ + dz, BLOCK_LEAVES);
                    }
                }
            }
        }

        // ---- NIVEL 2: 3x3 macizo ----
        const int y2 = topY + 1;
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dz = -1; dz <= 1; ++dz) {
                if (getBlock(worldX + dx, y2, worldZ + dz) == BLOCK_AIR) {
                    setBlock(worldX + dx, y2, worldZ + dz, BLOCK_LEAVES);
                }
            }
        }

        // ---- NIVEL 3: remate de un bloque ----
        if (getBlock(worldX, y2 + 1, worldZ) == BLOCK_AIR) {
            setBlock(worldX, y2 + 1, worldZ, BLOCK_LEAVES);
        }
    }
    void generarRoble(int worldX, int baseY, int worldZ, int altura);

    // Generar pino (forma cónica como abeto) - ULTRA MEJORADO
    // ========================================================================
    // RAMAS DE LOS ARBOLES
    // ========================================================================
    // Brotan del TERCIO SUPERIOR del tronco —que es donde estan en un arbol
    // real— y se alejan en linea quebrada, subiendo poco a poco. Cada rama
    // avanza EN UN SOLO EJE por paso, nunca en diagonal, para que los bloques
    // se toquen por una cara y el mesher pueda unirlos.
    //
    // CUANTAS FORMAS SALEN: cada bloque de rama se dibuja segun sus vecinos,
    // y hay 2^6 = 64 combinaciones posibles por bloque. Un arbol lleva del
    // orden de 20-40 bloques de rama, asi que el numero de siluetas es
    // astronomico (64^3 = 262.144 ya con solo tres bloques independientes).
    // Y no cuesta memoria: la forma NO se guarda, se deduce al mallar.
    //
    // `tipoRama` es el bloque de la especie; `tipoHoja`, para colgar follaje
    // de las puntas.
    // ========================================================================
    // RAMAS SEGUN LA BOTANICA REAL DE CADA ESPECIE
    // ========================================================================
    // Los tres arboles se ramifican de forma MUY distinta en la naturaleza, y
    // eso es lo que los hace reconocibles de un vistazo. Datos tomados de
    // fuentes botanicas (CONABIO/EncicloVida, The Gymnosperm Database,
    // Jardin Botanico del IB-UNAM):
    //
    //   OYAMEL (Abies religiosa)
    //     - El mas ESTRECHO: copa de 5-8 m en un arbol de 30-40 m -> ~1:5.
    //     - Ramas VERTICILADAS: salen en pisos regulares, uno por ano, con
    //       4-6 ramas por piso.
    //     - Salen a 90 grados (horizontales). La "ramificacion en cruz" es el
    //       origen del epiteto religiosa.
    //     - Gradiente por altura: ascendentes arriba, horizontales en medio,
    //       colgantes abajo. De ahi el perfil conico clasico.
    //     - Follaje denso y OPACO: no se ve el tronco a traves de la copa.
    //
    //   PINO (Pinus montezumae / hartwegii / patula)
    //     - Poda natural intensa: la copa viva ocupa solo el TERCIO SUPERIOR,
    //       asi que el 60-65% del tronco va limpio.
    //     - Pocas ramas, GRUESAS y largas, casi horizontales, muy separadas.
    //     - Las aciculas se agrupan en PENACHOS en las puntas: ramas desnudas
    //       que acaban en pompones, con huecos de cielo entre ellos.
    //
    //   ENCINO (Quercus rugosa / laurina)
    //     - Tan ANCHO como alto (~1:1): copa de 12 m en un arbol de 15 m.
    //     - Se BIFURCA bajo y PIERDE EL EJE CENTRAL: no hay lider dominante.
    //     - Ramas alternas, irregulares, SINUOSAS y retorcidas. Sin simetria.
    //     - Follaje muy denso, de borde grumoso.
    //
    // La forma final de cada rama la calcula el mesher a partir de sus
    // vecinos (2^6 = 64 combinaciones por bloque), asi que estas reglas
    // deciden DONDE va la madera y el numero de siluetas sigue siendo
    // astronomico sin gastar memoria.
    enum EspecieRama { RAMA_OYAMEL_ = 0, RAMA_PINO_ = 1, RAMA_ENCINO_ = 2 };
    void generarRaicesArbol(int worldX, int baseY, int worldZ, int altura,
                            int semillaExtra);
    void generarRamasArbol(int worldX, int baseY, int worldZ, int altura,
                           BlockType tipoRama, BlockType tipoHoja,
                           int semillaExtra);
    void generarPino(int worldX, int baseY, int worldZ, int altura);
    void generarAbedul(int worldX, int baseY, int worldZ, int altura);

    // Generar sauce (ramas que caen)
    void generarSauce(int worldX, int baseY, int worldZ, int altura) {
        // Tronco
        for (int y = 0; y < altura; y++) {
            setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);
        }

        // Copa superior
        int copaBase = baseY + altura - 2;

        for (int dx = -2; dx <= 2; dx++) {
            for (int dz = -2; dz <= 2; dz++) {
                int dist = dx * dx + dz * dz;
                if (dist <= 4) {
                    if (getBlock(worldX + dx, copaBase, worldZ + dz) == BLOCK_AIR) {
                        setBlock(worldX + dx, copaBase, worldZ + dz, BLOCK_LEAVES);
                    }
                }
            }
        }

        // Ramas caídas (4 direcciones principales)
        int ramaDirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};

        for (int i = 0; i < 4; i++) {
            int dx = ramaDirs[i][0];
            int dz = ramaDirs[i][1];

            // Rama que cae 3-5 bloques
            for (int dy = 0; dy < 5; dy++) {
                int ramX = worldX + dx;
                int ramY = copaBase - dy;
                int ramZ = worldZ + dz;

                if (getBlock(ramX, ramY, ramZ) == BLOCK_AIR) {
                    setBlock(ramX, ramY, ramZ, BLOCK_LEAVES);
                }
            }
        }
    }

    // Árbol de montaña (bajo, resistente, adaptado al viento)
    void generarArbolMontana(int worldX, int baseY, int worldZ) {
        // Tronco corto y grueso (solo 4-6 bloques)
        int altura = 4 + (worldX + worldZ) % 3;

        for (int y = 0; y < altura; y++) {
            setBlock(worldX, baseY + y, worldZ, BLOCK_WOOD);
        }

        // Copa compacta y extendida hacia los lados (resistente al viento)
        for (int dy = -1; dy <= 2; dy++) {
            int leafY = baseY + altura + dy;
            int radius = (dy == -1 || dy == 2) ? 1 : 2;

            for (int dx = -radius; dx <= radius; dx++) {
                for (int dz = -radius; dz <= radius; dz++) {
                    if (dx == 0 && dz == 0 && dy < 1) continue;

                    int dist = dx * dx + dz * dz;
                    if (dist <= radius * radius + 1) {
                        if (getBlock(worldX + dx, leafY, worldZ + dz) == BLOCK_AIR) {
                            setBlock(worldX + dx, leafY, worldZ + dz, BLOCK_LEAVES);
                        }
                    }
                }
            }
        }
    }
    void generarEncino(int worldX, int baseY, int worldZ, int altura);
    void generarOyamel(int worldX, int baseY, int worldZ, int altura);

    // ========================================================================
    // OCOTE (Pinus montezumae) -- el pino de Moctezuma
    // ========================================================================
    // Es la tercera conifera del motor y NO se parece a las otras dos. La
    // diferencia se ve de lejos y sale toda de la descripcion botanica:
    //
    //   COPA. "Densa, amplia y REDONDEADA o conica ancha, situada
    //   principalmente en la PARTE SUPERIOR del arbol". O sea lo contrario del
    //   oyamel, que es un cono estrecho que empieza a media altura: el ocote
    //   lleva un fuste largo y limpio y toda la masa arriba, como una escoba.
    //
    //   TRONCO. "Recto, grueso y MONOPODICO" -- un solo eje bien definido que
    //   llega hasta arriba. Por eso el tronco sube entero hasta la punta y no
    //   se disuelve dentro de la copa.
    //
    //   RAMAS. "Horizontales y fuertes", en pisos. Son las que sostienen los
    //   penachos de aciculas.
    //
    //   HOJAS. Aciculas de 30-35 cm agrupadas de CINCO en cinco, finas y
    //   flexibles, que CUELGAN. Ahi esta la clave del modelo: en el oyamel las
    //   hojas forman placas planas; aqui forman penachos que se descuelgan por
    //   debajo de cada rama. Eso se consigue colgando hojas HACIA ABAJO desde
    //   cada piso, con la longitud del mechon decidida por la posicion -- que
    //   es lo que da los "niveles" de la copa.
    // `chino` elige la ESPECIE. Las dos comparten estructura --tronco
    // monopodico, ramas en pisos y aciculas colgando de cada una-- porque son
    // dos pinos del mismo grupo; lo que cambia son los bloques y lo tupida
    // que queda la copa.
    //
    // Se parametriza en vez de duplicar la funcion: son ~130 lineas de
    // geometria fina, y dos copias se habrian separado al primer retoque.
    // ⭐ LAS SEIS ESPECIES QUE PASAN POR AQUI.
    //
    // Antes era un `bool chino`, que valia mientras hubiera DOS pinos. Con
    // seis, un bool por especie serian 2^6 combinaciones imposibles de leer,
    // asi que se nombra la especie y se decide todo a partir de ella.
    //
    // Las seis comparten la misma ESTRUCTURA --tronco monopodico, ramas en
    // pisos y aciculas colgando de cada una-- porque todas son pinos del
    // mismo grupo. Lo que cambia es el porte y los bloques.
    enum class EspeciePino {
        MONTEZUMAE,     // el ocote blanco: el grande, fuste largo
        LEIOPHYLLA,     // el ocote chino: mas bajo, copa tupida
        PATULA,         // el pino llorón: alto y esbelto, acicula pendula
        PINONERO,       // Pinus cembroides: el pequeño de zona seca
        ALTURAS,        // Pinus hartwegii: achaparrado por el viento
        PSEUDOSTROBUS   // el pino liso: fuste recto y muy limpio
    };
    void generarOcote(int worldX, int baseY, int worldZ, int altura,
                      EspeciePino especie = EspeciePino::MONTEZUMAE);

    // ========================================================================
    // NOPAL DE CASTILLA
    // ========================================================================
    // Estructura de la planta real:
    //   - BASE: un bloque a ras de suelo, con la textura que se funde con el
    //     terreno sobre el que crece.
    //   - TALLO: 3 a 6 bloques de alto encima de la base.
    //   - CLADODIOS: las pencas ovaladas. Brotan a los lados del tallo y
    //     miden de 1 a 3 bloques. Cada cladodio puede a su vez sacar otro,
    //     que es como se ramifica un nopal de verdad.
    //
    // Todo son sprites con grosor: la planta se atraviesa, pero se ve
    // volumetrica.
    // Base que corresponde a cada suelo. La textura de la base lleva el
    // terreno incrustado, asi que el bloque se elige AL GENERAR (no al
    // dibujar): un nopal en arena guarda su base de arena para siempre.
    static BlockType baseParaSuelo(BlockType suelo) {
        switch (suelo) {
            case BLOCK_GRASS:      return BLOCK_NOPAL_BASE_PASTO;
            case BLOCK_DIRT:       return BLOCK_NOPAL_BASE_TIERRA;
            case BLOCK_SAND:       return BLOCK_NOPAL_BASE_ARENA;
            case BLOCK_CLAY_DIRT:  return BLOCK_NOPAL_BASE_T_ARCILLA;
            case BLOCK_CLAY_SAND:  return BLOCK_NOPAL_BASE_A_ARCILLA;
            // Grava, arcilla y cualquier otro suelo blando: se usa la
            // variante de tierra, que es la mas neutra.
            default:               return BLOCK_NOPAL_BASE_TIERRA;
        }
    }
    void generarIxtle(int worldX, int baseY, int worldZ);
    void generarNopal(int worldX, int baseY, int worldZ,
                      std::vector<CeldaNopal>* plan = nullptr);
    void generarArbol(int worldX, int baseY, int worldZ, int tipoArbol, int alturaVariante = 0);

    // ⭐ UN ARBOL QUE CRECE (CrecimientoArbol.h). PEDIDO: "con una tecnologia de
    // creacion de formas aleatoria en cada arbol diferente, que si afectara en
    // como la vida real crece". Colonizacion del espacio: las ramas van hacia la
    // luz y se reparten el hueco. La semilla sale de la posicion: el mismo arbol
    // se genera igual siempre (y en el chunk vecino, igual).
    //
    // La madera entra donde haya aire, hierba o hojas (las suyas o las de otro
    // arbol: la rama atraviesa la copa vecina); las hojas, solo en aire.
    void generarCrecido(int worldX, int baseY, int worldZ, BlockType TRONCO, BlockType HOJA,
                        const Crecimiento::Especie& e, uint32_t sal) {
        const uint32_t s = Crecimiento::semillaDe(worldX, worldZ, sal);
        const Crecimiento::Arbol a = Crecimiento::crecer(e, s);
        Crecimiento::voxelizar(a, e, s, [&](int dx, int dy, int dz, bool madera) {
            const int x = worldX + dx, y = baseY + dy, z = worldZ + dz;
            if (y < 1 || y >= CHUNK_HEIGHT - 1) return;
            const BlockType hay = getBlock(x, y, z);
            if (madera) {
                if (hay == BLOCK_AIR || hay == BLOCK_TALLGRASS || esHojaDeArbol(hay)) setBlock(x, y, z, TRONCO);
            } else if (hay == BLOCK_AIR && y > baseY + 1) {
                setBlock(x, y, z, HOJA);
            }
        });
    }

    // ⭐ UN ARBOL DE HOJA ANCHA, A MEDIDA. (Hasta 2026-12-13 lo usaban la
    // dalbergia, el campeche, el palo verde y el guayacan; hoy crecen con
    // generarCrecido. Se conserva como la forma fija de referencia.) PEDIDO: "actualice y anadi mas cosas,
    // agregalas" (la dalbergia y el campeche). Un fuste de `fuste` a
    // `fuste + mas` bloques --que se tuerce a media altura si es `torcido`--,
    // dos o tres ramas cortas arriba y una copa redondeada de radio `radio`,
    // mas ancha que alta y deshilachada por el borde. Sale de la posicion:
    // el mismo arbol se genera igual siempre.
    void generarFrondosa(int worldX, int baseY, int worldZ, BlockType TRONCO, BlockType HOJA,
                         int fuste, int mas, int radio, bool torcido) {
        uint32_t h = (uint32_t)worldX * 83492791u ^ (uint32_t)worldZ * 2971215073u ^ (uint32_t)TRONCO * 97u;
        auto dado = [&h]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return h; };
        dado();
        auto pon = [&](int x, int y, int z, BlockType b, bool soloAire) {
            if (y < 1 || y >= CHUNK_HEIGHT - 1) return;
            const BlockType hay = getBlock(x, y, z);
            if (soloAire ? hay == BLOCK_AIR : (hay == BLOCK_AIR || hay == HOJA || hay == BLOCK_TALLGRASS))
                setBlock(x, y, z, b);
        };
        const int alto = fuste + (int)(dado() % (uint32_t)(mas + 1));
        int cx = worldX, cz = worldZ;
        const int codo = torcido ? 1 + (int)(dado() % 2u) : alto + 9;
        for (int i = 0; i < alto; ++i) {
            if (i == codo) {
                pon(cx, baseY + i, cz, TRONCO, false);       // el codo, con sus dos piezas
                cx += (int)(dado() % 3u) - 1; cz += (int)(dado() % 3u) - 1;
            }
            pon(cx, baseY + i, cz, TRONCO, false);
        }
        // Ramas: dos o tres, cortas, hacia fuera y hacia arriba.
        const int ramas = 2 + (int)(dado() % 2u);
        static const int DIR[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
        const int giro = (int)(dado() % 4u);
        for (int k = 0; k < ramas; ++k) {
            const int* d = DIR[(giro + k) % 4];
            pon(cx + d[0], baseY + alto - 1, cz + d[1], TRONCO, false);
            pon(cx + d[0] * 2, baseY + alto, cz + d[1] * 2, TRONCO, false);
        }
        pon(cx, baseY + alto, cz, TRONCO, false);
        // La copa: un elipsoide achatado, centrado un poco por encima del fuste.
        const int cy = baseY + alto + 1;
        const int rv = radio - 1 < 2 ? 2 : radio - 1;          // medio alto
        for (int dy = -1; dy <= rv; ++dy)
            for (int dx = -radio; dx <= radio; ++dx)
                for (int dz = -radio; dz <= radio; ++dz) {
                    const float fx = (float)dx / ((float)radio + 0.4f), fz = (float)dz / ((float)radio + 0.4f);
                    const float fy = (float)dy / ((float)rv + 0.4f);
                    const float d2 = fx * fx + fz * fz + fy * fy;
                    if (d2 > 1.0f) continue;
                    if (d2 > 0.62f && (dado() % (torcido ? 3u : 4u)) == 0u) continue;     // el borde, ralo
                    pon(cx + dx, cy + dy, cz + dz, HOJA, true);
                }
    }

    // ⭐ EL MEZQUITE (Prosopis). PEDIDO: "anade este arbol: Mezquite".
    //
    // Nada que ver con un pino: es bajo (de 4 a 7 bloques), con el tronco
    // corto y TORCIDO que se abre pronto en dos o tres brazos, y una copa
    // mucho mas ancha que alta, abierta y aparasolada, que deja pasar la luz.
    // Todo sale de la posicion, asi que el mismo arbol se genera igual siempre.
    void generarMezquite(int worldX, int baseY, int worldZ) {
        uint32_t h = (uint32_t)worldX * 73856093u ^ (uint32_t)worldZ * 19349663u;
        auto dado = [&h]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return h; };
        dado();
        auto pon = [&](int x, int y, int z, BlockType b, bool soloAire) {
            if (y < 1 || y >= CHUNK_HEIGHT - 1) return;
            const BlockType hay = getBlock(x, y, z);
            if (soloAire ? hay == BLOCK_AIR : (hay == BLOCK_AIR || hay == BLOCK_LEAVES_MEZQUITE || hay == BLOCK_TALLGRASS))
                setBlock(x, y, z, b);
        };
        // El tronco: corto, y a media altura se tuerce un bloque.
        const int alto = 2 + (int)(dado() % 2u);            // 2 o 3 de fuste
        const int tx = (int)(dado() % 3u) - 1, tz = (int)(dado() % 3u) - 1;
        int cx = worldX, cz = worldZ;
        for (int i = 0; i < alto; ++i) pon(cx, baseY + i, cz, BLOCK_WOOD_MEZQUITE, false);
        cx += tx; cz += tz;
        pon(cx, baseY + alto - 1, cz, BLOCK_WOOD_MEZQUITE, false);     // el codo
        pon(cx, baseY + alto, cz, BLOCK_WOOD_MEZQUITE, false);
        // Los brazos: dos o tres, que suben abriendose.
        const int brazos = 2 + (int)(dado() % 2u);
        const int copaY = baseY + alto + 2;
        static const int DIR[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
        const int giro = (int)(dado() % 8u);
        int puntas[3][2];
        for (int k = 0; k < brazos; ++k) {
            const int* d = DIR[(giro + k * 3) % 8];
            const int largo = 2 + (int)(dado() % 2u);
            int bx = cx, bz = cz, by = baseY + alto;
            for (int s = 0; s < largo; ++s) {
                bx += d[0]; bz += d[1];
                if (s % 2 == 0) ++by;
                pon(bx, by, bz, BLOCK_WOOD_MEZQUITE, false);
            }
            puntas[k][0] = bx; puntas[k][1] = bz;
        }
        // La copa: un parasol ancho y bajo sobre cada brazo y sobre el centro,
        // rala por los bordes (el mezquite da sombra clara).
        auto parasol = [&](int ox, int oz, int oy, int radio) {
            for (int dy = 0; dy <= 2; ++dy) {
                const int r = dy == 0 ? radio : (dy == 1 ? radio - 1 : radio - 2);
                if (r < 0) continue;
                for (int dx = -r; dx <= r; ++dx)
                    for (int dz = -r; dz <= r; ++dz) {
                        const int d2 = dx * dx + dz * dz;
                        if (d2 > r * r + 1) continue;
                        // El borde, deshilachado.
                        if (d2 >= r * r - 1 && (dado() % 3u) == 0u) continue;
                        pon(ox + dx, oy + dy, oz + dz, BLOCK_LEAVES_MEZQUITE, true);
                    }
            }
        };
        parasol(cx, cz, copaY, 2);
        for (int k = 0; k < brazos; ++k) parasol(puntas[k][0], puntas[k][1], copaY, 2 + (int)(dado() % 2u));
    }
    void poblacion(Chunk* chunk);

    // ========================================================================
    // MODO LOTE: MUCHOS BLOQUES DE GOLPE, UNA SOLA PASADA DE LUZ
    // ========================================================================
    // Colocar un bloque recalcula la luz de su chunk. Esta bien para uno,
    // pero cuando aterriza un arbol de 200 bloques son 200 recalculos en el
    // mismo frame, y 199 de ellos los pisa el ultimo.
    //
    // Entre abrirLote() y cerrarLote() los setBlock solo APUNTAN que chunk
    // hay que rehacer; al cerrar se hace una pasada por chunk tocado.
    bool lotePendiente = false;
    // Por chunk, la franja de alturas que el lote toco (ver cerrarLote).
    std::map<Vec3i, FranjaCostura> chunksDelLote;

    void abrirLote() {
        lotePendiente = true;
        chunksDelLote.clear();
    }

    // Para no anidar: quien encuentra un lote ya abierto se suma a el. Abrir
    // otro vaciaria la lista del de fuera y su luz no se recalcularia nunca.
    bool enLote() const { return lotePendiente; }

    void cerrarLote() {
        lotePendiente = false;
        // ====================================================================
        // ⭐ UNA PASADA DE LUZ POR CHUNK, Y SOLO DONDE HACE FALTA
        // ====================================================================
        // Antes se rehacia la luz del chunk ENTERO (computeSkylight) y se
        // cosian sus cuatro paredes completas aqui mismo: unos 7 ms por chunk
        // pagados en el frame de talar el arbol.
        //
        // Si todo lo que toco el lote cabe en la franja que rehace la luz
        // local (36 alturas: el radio de derrame a cada lado), basta con
        // ella, centrada en la franja -- que es lo que pasa al talar un arbol
        // normal o al caer un trozo de techo. Si no cabe, el recalculo
        // completo de siempre.
        //
        // Y la costura NO se hace aqui: se apunta, con su franja, igual que
        // al colocar un bloque. La resuelve updateChunks el frame siguiente,
        // repartida, y fuera del frame en que el jugador dio el golpe.
        for (const auto& par : chunksDelLote) {
            Chunk* c = getChunk(par.first);
            if (!c) continue;
            const FranjaCostura& f = par.second;
            if (f.yHasta - f.yDesde <= 36) {
                c->recalcularLuzLocal(CHUNK_SIZE / 2, (f.yDesde + f.yHasta) / 2,
                                      CHUNK_SIZE / 2);
                apuntarCostura(par.first, f.yDesde - 19, f.yHasta + 19);
            } else {
                c->computeSkylight();
                apuntarCostura(par.first, 0, CHUNK_HEIGHT - 1);
            }
        }
        chunksDelLote.clear();
    }

    BlockType getBlock(int x, int y, int z) {
        if (y < 0 || y >= CHUNK_HEIGHT) return BLOCK_AIR;

        Vec3i chunkPos(
            (int)floor((float)x / CHUNK_SIZE),
            0,
            (int)floor((float)z / CHUNK_SIZE)
        );

        // ⭐ Durante la generación solo es visible el chunk en curso: fuera de
        // él se devuelve aire (ver GenContext). Consultar el mundo vivo desde
        // aquí haría el resultado dependiente de qué vecinos estén cargados.
        if (t_gen) {
            if (chunkPos != t_gen->chunk->position) return BLOCK_AIR;
            int lx = x - t_gen->baseX;
            int lz = z - t_gen->baseZ;
            return t_gen->chunk->getBlock(lx, y, lz);
        }

        Chunk* chunk = getChunk(chunkPos);
        if (!chunk) return BLOCK_AIR;

        int localX = x - chunkPos.x * CHUNK_SIZE;
        int localZ = z - chunkPos.z * CHUNK_SIZE;

        if (localX < 0) localX += CHUNK_SIZE;
        if (localZ < 0) localZ += CHUNK_SIZE;

        return chunk->getBlock(localX, y, localZ);
    }
    void setBlock(int x, int y, int z, BlockType type);

    BlockType getBlockInChunk(int x, int y, int z) {
        if (y < 0 || y >= CHUNK_HEIGHT) return BLOCK_AIR;

        int cx = (int)floor((float)x / CHUNK_SIZE);
        int cz = (int)floor((float)z / CHUNK_SIZE);

        Vec3i chunkPos(cx, 0, cz);
        Chunk* chunk = getChunk(chunkPos);
        if (!chunk || !chunk->isGenerated) return BLOCK_AIR;

        int localX = ((x % CHUNK_SIZE) + CHUNK_SIZE) % CHUNK_SIZE;
        int localZ = ((z % CHUNK_SIZE) + CHUNK_SIZE) % CHUNK_SIZE;

        return chunk->getBlock(localX, y, localZ);
    }

    // ========================================================================
    // ⭐⭐⭐ SISTEMA AVANZADO DE FLUIDOS - Estilo Minecraft Mejorado ⭐⭐⭐
    // ========================================================================
private:
    // Cola de celdas de agua pendientes. `aguaEnCola` evita repetirlas: una
    // celda con varios vecinos cambiando se recalcula una sola vez por tick.
    struct PendienteAgua {
        int x, y, z;
    };
    std::queue<PendienteAgua> waterUpdateQueue;
    std::set<Vec3i> aguaEnCola;
    const int MAX_WATER_UPDATES_PER_TICK = 128;

    // ========================================================================
    // ⭐ LAS OLAS: COLA PROPIA, PRESUPUESTO PROPIO
    // ========================================================================
    // Las celdas de orilla se mueven SOLAS y sin parar -- que es justo lo
    // contrario de la regla que sostiene el rendimiento del agua ("nadie
    // despierta al mar", ver updateWaterFlow).
    //
    // ⚠️ POR ESO NO COMPARTEN COLA CON EL AGUA NORMAL.
    //
    // Si las olas entraran en `waterUpdateQueue`, una playa de 200 celdas
    // saturaria sola el presupuesto de 50/tick y el resto del agua del mundo
    // -- un tazon derramado, un rio que abriste -- dejaria de simularse. Con
    // dos colas separadas, cada sistema tiene su cuota y ninguno puede ahogar
    // al otro por muy larga que sea la costa cargada.
    // (Estas viven en la seccion privada donde se declaran; los metodos que
    // las usan se exponen mas abajo.)
    std::vector<Vec3i> celdasOrilla;         // las que oscilan, sin duplicados
    std::set<Vec3i>    orillaRegistrada;     // para no registrar dos veces
    const size_t MAX_CELDAS_ORILLA = 3000;   // techo duro de coste

    // Cuantas celdas de orilla se actualizan por tick. Es independiente del
    // presupuesto del agua normal.
    const int MAX_OLAS_POR_TICK = 220;

    // Por donde va el barrido de la orilla, para repartir el trabajo entre
    // ticks en vez de hacer las 3000 de golpe.
    size_t cursorOrilla = 0;

    // ⭐ EL NIVEL DEL AGUA YA NO VIVE AQUI.
    //
    // Antes habia un `std::map<tuple<x,y,z>, int> waterLevels` con el nivel de
    // cada celda. Se borro, y con el tres fallos de raiz:
    //
    //   1. NO SE GUARDABA. El mapa vive en RAM y el save solo escribe IDs de
    //      bloque: al recargar el mundo toda el agua volvia a ser fuente.
    //   2. NO SE PURGABA al descargar chunks (apuntado en PENDIENTES 3-bis):
    //      crecia toda la sesion, y al volver a una zona devolvia el nivel
    //      rancio de antes.
    //   3. UN OCEANO NO CABIA: millones de nodos de mapa con su asignacion.
    //
    // Ahora el nivel viaja DENTRO del ID del bloque
    // (Compuesto::Agua, en BloqueCompuesto.h), igual que el estado del maguey.
    // Se guarda solo, se descarga con su chunk y no ocupa memoria aparte.

    // ========================================================================
    // SISTEMA DE LAVA
    // ========================================================================
    // Mismo modelo que el agua pero MUCHO más lento y de menor alcance, que
    // es lo que la hace sentirse densa y peligrosa en vez de un líquido
    // ligero. Tres diferencias deliberadas:
    //
    //   1. CADENCIA: la lava solo avanza cada LAVA_TICK_INTERVAL segundos,
    //      frente a los 0.5 s del agua. Se controla con su propio acumulador.
    //   2. CAUDAL: 6 bloques por tick frente a los 50 del agua.
    //   3. ALCANCE: se extiende 3 bloques desde la fuente (nivel máximo 3),
    //      no 7 como el agua. Un charco de lava es compacto.
    //
    // Se mantiene una cola y un mapa de niveles SEPARADOS del agua: si
    // compartieran estructura, un bloque de agua podría heredar el nivel de
    // una lava vecina y el flujo se corrompería.
    std::queue<std::tuple<int, int, int>> lavaUpdateQueue;
    std::map<std::tuple<int, int, int>, int> lavaLevels;

    // Caudal por tick. Muy bajo: la lava se arrastra.
    static const int MAX_LAVA_UPDATES_PER_TICK = 6;
    // Alcance horizontal máximo desde la fuente.
    static const int LAVA_MAX_SPREAD = 3;

public:
    // ========================================================================
    // NIVELES DE AGUA: LEER Y ESCRIBIR CUANTA HAY
    // ========================================================================
    // El nivel va en octavos: 8 es una celda llena y 1 la lamina mas fina.
    // Se lee del propio ID del bloque, no de una tabla lateral.
    //
    // Se conserva el nombre getWaterLevel/setWaterLevel para no tocar los
    // sitios que ya los llamaban, pero la ESCALA se invirtio: antes 0 era la
    // fuente y 7 el hilo mas fino; ahora mas numero es mas agua. El sentido
    // nuevo es el que permite sumar y restar niveles conservando el volumen,
    // que es de lo que depende que el mar no se drene solo.

    // Cuanta agua hay aqui, en octavos. 0 = no hay agua.
    int getWaterLevel(int x, int y, int z) {
        return (int)Compuesto::Agua::nivelDe(getBlock(x, y, z));
    }

    // ¿Hay agua aqui? Reconoce tanto el agua con volumen como el BLOCK_WATER
    // de los mundos viejos, que se sigue leyendo como una celda llena.
    bool esCeldaDeAgua(BlockType b) const {
        return Compuesto::Agua::esAgua(b) || b == BLOCK_WATER;
    }
    bool hayAgua(int x, int y, int z) {
        return esCeldaDeAgua(getBlock(x, y, z));
    }

    // Cuanta agua tiene una celda, contando el agua vieja como celda llena.
    //
    // Esto es lo que hace que los mundos guardados ANTES de este sistema
    // sigan funcionando: sus mares son BLOCK_WATER, y aqui valen 8 octavos.
    // No hay migracion que escribir: el agua vieja se convierte en agua con
    // nivel la primera vez que el flujo la toca.
    int aguaDe(int x, int y, int z) {
        const BlockType b = getBlock(x, y, z);
        if (b == BLOCK_WATER) return (int)Compuesto::Agua::LLENA;
        return (int)Compuesto::Agua::nivelDe(b);
    }

    // Añadir bloque de agua a la cola de actualización
    // ========================================================================
    // ⭐ ¿ESTA CARGADO EL CHUNK DE ESTA POSICION?
    // ========================================================================
    // ESTA FUNCION CIERRA EL CRASH QUE CERRABA EL JUEGO EN PLENO MUNDO.
    //
    // El problema, en tres pasos:
    //
    //   1. Las colas de fluidos guardan COORDENADAS, no punteros. Al
    //      descargar un chunk por distancia, nadie las purga -- la descarga
    //      borra de `chunks`, borra de `chunkCache` y devuelve al pool, pero
    //      las coordenadas siguen en la cola.
    //
    //   2. Al llegarles el turno, el flujo llama a setBlock() con esas
    //      coordenadas.
    //
    //   3. Y setBlock hace getOrCreateChunk(), que NO comprueba si el chunk
    //      estaba cargado: lo REGENERA entero, con su generateChunk() y su
    //      poblacion(). Fuera del radio de render, para nadie.
    //
    // El resultado era una cascada: el chunk resucitado se descarga otra vez
    // al frame siguiente, vuelve a resucitar, y mientras tanto poblacion()
    // llama a mas setBlock que crean MAS chunks. Peor aun, getOrCreateChunk
    // inserta en `chunks`, asi que si esto ocurre mientras se esta recorriendo
    // ese mapa, lo invalida en mitad de la iteracion.
    //
    // De ahi que el log se cortara justo despues de "Chunks descargados".
    //
    // La regla es simple: EL AGUA NO SIMULA DONDE NO HAY MUNDO. Un chunk
    // descargado no tiene fisica; cuando el jugador vuelva, el agua se
    // recalcula desde el estado guardado.
    bool chunkCargadoEn(int x, int z) {
        return getChunk(worldToChunkPos(Vec3((float)x, 0.0f, (float)z)))
               != nullptr;
    }

    // ⭐ ¿SE PUEDE JUGAR YA? Todos los chunks a `radio` o menos del jugador
    // estan cargados y con geometria (o dibujables). Es lo que decide el fin
    // de la pantalla de carga (ver SCREEN_LOADING en main): antes era un
    // reloj fijo de 10 s.
    bool alrededorListo(const Vec3& pos, int radio) {
        const Vec3i c = worldToChunkPos(Vec3(pos.x, 0.0f, pos.z));
        for (int dx = -radio; dx <= radio; ++dx)
            for (int dz = -radio; dz <= radio; ++dz) {
                if (dx * dx + dz * dz > radio * radio) continue;
                auto it = chunks.find(Vec3i(c.x + dx, c.y, c.z + dz));
                if (it == chunks.end() || !it->second) return false;
                if (it->second->batches.empty() && !Streaming::esDibujable(it->second->estado))
                    return false;
            }
        return true;
    }

    // Encolar una celda.
    // ⭐ VHFE (VHFE.h): EL MOTOR HIDRAULICO.
    // La cola de antes (waterUpdateQueue) ya no se usa: las celdas despiertas
    // las lleva el motor, en regiones dispersas que salen de un pool.
    VHFE::Motor vhfe;
    long long aguaDespiertaAlCargar = 0;    // celdas despertadas al llegar chunks (despertarAguaSinSuelo)

    // ⭐ EL PASTO TAPADO SE MUERE. PEDIDO: "si pones un nivel o bloque encima
    // de un bloque o nivel de pasto, este en 1 minuto se vuelve tierra".
    // Se apunta al tapar y se mira al minuto; si sigue tapado, pasa a tierra
    // conservando su altura (y si estaba mojado, a tierra mojada).
    struct PastoTapado { int x, y, z; double cuando; };
    std::vector<PastoTapado> pastoTapado;
    static bool esPastoVivo(BlockType b) { return b == BLOCK_GRASS_MOJADA || bloqueBaseDe(b) == BLOCK_GRASS; }
    static bool tapaElPasto(BlockType b) {
        return b != BLOCK_AIR && !esAguaCualquiera(b) && (isBlockSolid(b) || esNivelParcial(b));
    }
    void revisarPastoTapado(double ahoraT) {
        for (size_t i = 0; i < pastoTapado.size();) {
            const PastoTapado p = pastoTapado[i];
            if (ahoraT < p.cuando) { ++i; continue; }
            pastoTapado[i] = pastoTapado.back();
            pastoTapado.pop_back();
            if (!chunkCargadoEn(p.x, p.z)) continue;
            const BlockType b = getBlock(p.x, p.y, p.z);
            if (!esPastoVivo(b) || !tapaElPasto(getBlock(p.x, p.y + 1, p.z))) continue;
            const BlockType tierra = b == BLOCK_GRASS_MOJADA ? BLOCK_DIRT_MOJADA
                                   : conNivel(BLOCK_DIRT, esNivelParcial(b) ? nivelDe(b) : 8);
            setBlock(p.x, p.y, p.z, tierra);
        }
    }
    std::vector<Vec3i> chunksConAguaSucia;
    bool vhfeDesplazando = false;
    int vhfePresupuesto = 1200;             // celdas por paso; se ajusta solo al tiempo medido
    double vhfeMs = 0.0, vhfeMsPeor = 0.0;
    long long vhfeCeldas = 0;
    int vhfePasos = 0;
    double vhfeInforme = 0.0;
    double vhfeDespiertaDesde = -1.0;       // desde cuando hay agua moviendose sin parar
    double vhfeReloj = 0.0;                 // los segundos de agua que se deben (ver VHFE_TICK_S)
    double vhfeUltimaLlamada = -1.0;
    double vhfeUltimoRemallado = 0.0;       // el ultimo chunk remallado por agua (en inundacion)

    // El mundo, visto por el motor.
    //
    // ⚡ CON MEMORIA DE CHUNK Y DE CELDA. El motor pregunta por la misma celda
    // tres veces seguidas (¿pasa?, ¿es manantial?, ¿cuanto tiene?) y por celdas
    // del mismo chunk casi siempre. Ir a `getBlock` cada vez eran tres busquedas
    // en el mapa de chunks por pregunta: medido, ~5 us por celda. Esto guarda
    // los ultimos chunks y la ultima celda leida. Vale solo durante un paso (en
    // el hilo principal nadie descarga chunks a mitad), y se crea uno por paso.
    struct MundoVHFE {
        World* w;
        // ⭐ 2026-12-20, PEDIDO: "mejora el rendimiento [...] y la velocidad de expancion
        // del agua, aumentala un 250%". MEDIDO (escena 'D' del banco, un derrame de 96
        // bloques): 48 lecturas por celda y ola, a ~240 ns cada una -- el 80 % del tiempo
        // del agua (14 us por celda; en las pruebas, con una rejilla, 1-4 us). Dos culpas:
        //   - el chunk de cada lectura salia de una tabla de 16 ranuras por hash: en un
        //     derrame que pisa 4 x 4 chunks dos de ellos chocaban en la misma ranura y
        //     cada lectura alterna volvia a buscar el chunk en el mapa del mundo (dos
        //     busquedas). Ahora la ranura es (cx & 7, cz & 7): dentro de una ventana de
        //     8 x 8 chunks no choca ninguno;
        //   - cada celda se vuelve a leer varias veces por ola (ella, sus vecinas, la de
        //     debajo de cada vecina, la busqueda de caidas...). Ahora las lecturas pasan
        //     por un cache de celdas (4096, por coordenada) que vale durante el reparto
        //     de un fotograma: `poner` lo corrige, y nadie mas escribe mientras tanto.
        static constexpr int RANURAS = 64;
        int cxDe[RANURAS], czDe[RANURAS];
        Chunk* chunkDe[RANURAS];
        bool cargadoDe[RANURAS];
        bool hay[RANURAS];
        int ux = 0, uy = -1, uz = 0;        // la ultima celda leida
        BlockType ub = BLOCK_AIR;
        struct Leida { int x, y, z; uint32_t gen; BlockType b; };
        static constexpr int CELDAS_CACHE = 4096;
        static inline Leida cache[CELDAS_CACHE] = {};
        static inline uint32_t generacion = 0;   // un cache nuevo por fotograma sin borrar nada
        const uint32_t gen;

        explicit MundoVHFE(World* mundo) : w(mundo), gen(++generacion == 0 ? ++generacion : generacion) { for (int i = 0; i < RANURAS; ++i) hay[i] = false; }
        static int celdaCache(int x, int y, int z) { return ((x & 15) << 8) | ((y & 15) << 4) | (z & 15); }

        static bool esLiquida(BlockType b) { return b == BLOCK_WATER || Compuesto::Agua::esAgua(b); }
        int ranura(int cx, int cz) {
            const int r = ((cx & 7) << 3) | (cz & 7);
            if (!hay[r] || cxDe[r] != cx || czDe[r] != cz) {
                hay[r] = true; cxDe[r] = cx; czDe[r] = cz;
                chunkDe[r] = w->getChunk(Vec3i(cx, 0, cz));
                cargadoDe[r] = chunkDe[r] != nullptr && w->chunkCargadoEn(cx * CHUNK_SIZE, cz * CHUNK_SIZE);
            }
            return r;
        }
        BlockType leer(int x, int y, int z) {
            if (x == ux && y == uy && z == uz) return ub;
            ux = x; uy = y; uz = z;
            Leida& e = cache[celdaCache(x, y, z)];
            if (e.gen == gen && e.x == x && e.y == y && e.z == z) { ub = e.b; return ub; }
            const int r = ranura(x >> 4, z >> 4);
            ub = chunkDe[r] ? chunkDe[r]->getBlock(x & 15, y, z & 15) : BLOCK_AIR;
            e = Leida{ x, y, z, gen, ub };
            return ub;
        }
        int volumen(int x, int y, int z) {
            if (y < 0 || y >= CHUNK_HEIGHT) return 0;
            const BlockType b = leer(x, y, z);
            return esLiquida(b) ? Compuesto::Agua::volumenDe(b) : 0;
        }
        bool pasa(int x, int y, int z) {
            if (y < 0 || y >= CHUNK_HEIGHT) return false;
            const BlockType b = leer(x, y, z);
            return b == BLOCK_AIR || esLiquida(b);
        }
        // El cauce de los rios y la orilla del mar: frontera de nivel fijo.
        bool manantial(int x, int y, int z) {
            if (y < 0 || y >= CHUNK_HEIGHT) return false;
            const BlockType b = leer(x, y, z);
            return Compuesto::Agua::esAgua(b) && (Compuesto::Agua::tieneCorriente(b) || Compuesto::Agua::esOrilla(b));
        }
        // ⭐ LA BARRERA DE LA ARENA Y LA GRAVA (ver VHFE::capacidadDe).
        // Sobre arena o grava de la superficie -- la celda que tiene arena o
        // grava justo debajo y nada de agua encima -- solo cabe UNA lamina, la
        // del nivel minimo. No es un bloque ni se ve: es un tope del motor. El
        // agua no se amontona en una playa ni en la orilla de un rio; el fondo
        // de un rio o de un lago (con agua encima) no cuenta, es agua honda.
        static bool esArenaOGrava(BlockType b) {
            if (b == BLOCK_SAND || b == BLOCK_GRAVEL || b == BLOCK_SAND_MOJADA || b == BLOCK_CLAY_SAND) return true;
            if (esNivelParcial(b)) { const BlockType base = bloqueBaseDe(b); return base == BLOCK_SAND || base == BLOCK_GRAVEL; }
            return false;
        }
        int capacidad(int x, int y, int z) {
            if (y <= 0 || y + 1 >= CHUNK_HEIGHT) return VHFE::LLENO;
            // Con agua honda encima esto es el FONDO de un rio o un lago, no la orilla.
            {
                const BlockType arriba = leer(x, y + 1, z);
                if (esLiquida(arriba) && Compuesto::Agua::volumenDe(arriba) >= VHFE::LLENO / 2) return VHFE::LLENO;
            }
            // Se mira hacia abajo, a traves del aire y de las laminas: si lo
            // primero que hay es arena o grava, esta celda esta sobre una
            // playa. Pegada a ella cabe la lamina; mas arriba, nada (el agua
            // no se amontona encima de la lamina ni pasa volando por encima).
            // ⭐ 2026-12-17: hasta 2 y no hasta 6 (ver VHFE::sitioCaida). Encima de la
            // lamina, una celda que es DE PASO (0: por los lados no entra, pero se cae a
            // traves); mas arriba, aire normal: una cascada que cae sobre la playa ya no
            // se queda colgada a 6 bloques del suelo.
            for (int k = 1; k <= 2 && y - k >= 0; ++k) {
                const BlockType b = leer(x, y - k, z);
                if (esArenaOGrava(b)) return k == 1 ? Compuesto::Agua::LAMINA : 0;
                if (b != BLOCK_AIR && !(esLiquida(b) && Compuesto::Agua::volumenDe(b) <= Compuesto::Agua::LAMINA)) return VHFE::LLENO;
            }
            return VHFE::LLENO;
        }
        void poner(int x, int y, int z, int v) {
            const int r = ranura(x >> 4, z >> 4);
            if (chunkDe[r]) w->ponerVolumenDeAguaEn(chunkDe[r], Vec3i(x >> 4, 0, z >> 4), x, y, z, v);
            uy = -1;                        // lo leido ya no vale
            cache[celdaCache(x, y, z)].gen = 0;          // ni lo del cache: esta celda y la de debajo (que se moja)
            cache[celdaCache(x, y - 1, z)].gen = 0;
        }
        bool cargado(int x, int z) { return cargadoDe[ranura(x >> 4, z >> 4)]; }
    };
    static_assert(CHUNK_SIZE == 16, "MundoVHFE supone chunks de 16");

    void apuntarAguaSucia(const Vec3i& pos) {
        Chunk* c = getChunk(pos);
        if (!c || c->aguaSucia) return;
        c->aguaSucia = true;
        chunksConAguaSucia.push_back(pos);
    }

    void scheduleWaterUpdate(int x, int y, int z) {
        if (!chunkCargadoEn(x, z)) return;
        vhfe.despertar(x, y, z);
    }

public:
    const VHFE::Motor& motorHidraulico() const { return vhfe; }

    // ⭐ EL CENSO DEL AGUA COLGADA (banco, 2026-12-17). PEDIDO: "arregla que las
    // cascadas no se actualizan de verdad, si un bloque detecta minimo un espacio
    // de aire, lo rellenara". Cuenta, en todo lo cargado, el agua DORMIDA que
    // tiene un hueco de aire al que deberia ir: aire debajo, una cornisa (aire al
    // lado y sin suelo debajo de el) o aire al lado con agua de sobra (mas que una
    // lamina). Es la prueba de que el agua no se queda colgada: tras el arreglo,
    // cero fuera de los manantiales. Solo para el banco (VOXELWORLD_BENCH_AGUA_CENSO).
    struct CensoAgua {
        long long agua = 0, colgadas = 0, abajoAire = 0, cornisa = 0, ladoLleno = 0;
        long long manantiales = 0, barrera = 0, bordeChunk = 0, despiertas = 0;
    };
    CensoAgua censarAguaColgada(std::vector<std::string>* ejemplos, int maxEjemplos) {
        CensoAgua c;
        MundoVHFE m(this);
        static const int LAT[4][2] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };
        for (const auto& par : chunks) {
            Chunk* ch = par.second;
            if (!ch || !ch->isGenerated) continue;
            const int bx = par.first.x * CHUNK_SIZE, bz = par.first.z * CHUNK_SIZE;
            for (int s = 0; s < SUBCHUNKS_PER_CHUNK; ++s) {
                const auto& sub = ch->subchunks[(size_t)s];
                bool hay = false;
                for (size_t p = 0; p < sub.getPaletteSize() && !hay; ++p) hay = esAguaCualquiera(sub.tipoDePaleta(p));
                if (!hay) continue;
                for (int ly = 0; ly < SUBCHUNK_HEIGHT; ++ly)
                    for (int lx = 0; lx < CHUNK_SIZE; ++lx)
                        for (int lz = 0; lz < CHUNK_SIZE; ++lz) {
                            const int y = s * SUBCHUNK_HEIGHT + ly;
                            const BlockType b = ch->getBlock(lx, y, lz);
                            if (!MundoVHFE::esLiquida(b)) continue;
                            ++c.agua;
                            const int x = bx + lx, z = bz + lz;
                            const int v = Compuesto::Agua::volumenDe(b);
                            const bool abajo = y > 0 && m.leer(x, y - 1, z) == BLOCK_AIR;
                            bool cornisa = false, lado = false, barrera = false, borde = false;
                            for (const auto& d : LAT) {
                                const int ax = x + d[0], az = z + d[1];
                                if (!m.cargado(ax, az) || m.leer(ax, y, az) != BLOCK_AIR) continue;
                                const bool sinSuelo = y > 0 && m.pasa(ax, y - 1, az) && m.volumen(ax, y - 1, az) < 224;
                                if (sinSuelo) cornisa = true;
                                else if (v > 48) lado = true;
                                else continue;
                                if (m.capacidad(ax, y, az) == 0) barrera = true;
                                if ((ax >> 4) != (x >> 4) || (az >> 4) != (z >> 4)) borde = true;
                            }
                            if (!abajo && !cornisa && !lado) continue;
                            if (vhfe.despierta(x, y, z)) { ++c.despiertas; continue; }
                            if (m.manantial(x, y, z)) { ++c.manantiales; continue; }
                            ++c.colgadas;
                            if (abajo) ++c.abajoAire;
                            if (cornisa) ++c.cornisa;
                            if (lado) ++c.ladoLleno;
                            if (barrera) ++c.barrera;
                            if (borde) ++c.bordeChunk;
                            if (ejemplos && (int)ejemplos->size() < maxEjemplos) {
                                char t[200];
                                std::snprintf(t, sizeof(t), "(%d,%d,%d) v=%d abajoAire=%d cornisa=%d lado=%d barrera=%d borde=%d agua=%s",
                                              x, y, z, v, (int)abajo, (int)cornisa, (int)lado, (int)barrera, (int)borde,
                                              b == BLOCK_WATER ? "BLOCK_WATER" : "compuesta");
                                ejemplos->push_back(t);
                            }
                        }
            }
        }
        return c;
    }

    // Dejar `v` (de 256) de agua en una celda. Entre agua y agua, o entre agua
    // y aire, no cambia la luz (el agua compuesta deja pasar el cielo igual que
    // el aire), asi que se escribe por el camino rapido: sin recalcular la luz
    // y sin remallar al momento.
    void ponerVolumenDeAgua(int x, int y, int z, int v) {
        if (y < 0 || y >= CHUNK_HEIGHT) return;
        if (t_gen) { setBlock(x, y, z, Compuesto::Agua::conVolumen(getBlock(x, y, z), v)); return; }
        const Vec3i chunkPos((int)floor((float)x / CHUNK_SIZE), 0, (int)floor((float)z / CHUNK_SIZE));
        Chunk* chunk = getChunk(chunkPos);
        if (chunk) ponerVolumenDeAguaEn(chunk, chunkPos, x, y, z, v);
    }
    // Lo mismo cuando ya se sabe el chunk (el motor lo lleva en su memoria).
    // ⭐ ESCRIBIR SIN TOCAR LA LUZ (2026-12-15). PEDIDO: "arregla que al moverse el
    // agua, buguea la luz a su alrededor y que va super lento y con entrecortes".
    // MEDIDO en el codigo: el motor del agua ya escribia en crudo, pero mojar el
    // suelo (absorberDebajo) y las olas de la orilla (updateOlas, ~220 celdas por
    // paso) pasaban por setBlock, que recalcula la luz en una caja alrededor y
    // remalla al momento: parpadeo de luz y tirones con cada celda.
    // Ninguno de los dos cambia la luz (el agua deja pasar el sol; tierra y
    // tierra mojada son igual de opacas), asi que van en crudo y el chunk se
    // remalla espaciado, como el resto del agua.
    void escribirSinLuz(int x, int y, int z, BlockType b) {
        if (y < 0 || y >= CHUNK_HEIGHT) return;
        const Vec3i cp(x >> 4, 0, z >> 4);
        Chunk* c = getChunk(cp);
        if (!c) { setBlock(x, y, z, b); return; }
        const int lx = x - cp.x * CHUNK_SIZE, lz = z - cp.z * CHUNK_SIZE;
        const bool yaSucia = c->aguaSucia;
        c->ponerAguaSinRemallar(lx, y, lz, b);
        c->isModified = true;
        if (!yaSucia) chunksConAguaSucia.push_back(cp);
        if (lx == 0) apuntarAguaSucia(Vec3i(cp.x - 1, 0, cp.z));
        if (lx == CHUNK_SIZE - 1) apuntarAguaSucia(Vec3i(cp.x + 1, 0, cp.z));
        if (lz == 0) apuntarAguaSucia(Vec3i(cp.x, 0, cp.z - 1));
        if (lz == CHUNK_SIZE - 1) apuntarAguaSucia(Vec3i(cp.x, 0, cp.z + 1));
    }

    void ponerVolumenDeAguaEn(Chunk* chunk, const Vec3i& chunkPos, int x, int y, int z, int v) {
        if (y < 0 || y >= CHUNK_HEIGHT) return;
        const int localX = x - chunkPos.x * CHUNK_SIZE, localZ = z - chunkPos.z * CHUNK_SIZE;
        const BlockType habia = chunk->getBlock(localX, y, localZ);
        const BlockType nueva = Compuesto::Agua::conVolumen(habia, v);
        if (nueva == habia) return;
        if (!(habia == BLOCK_AIR || Compuesto::Agua::esAgua(habia))) { setBlock(x, y, z, nueva); return; }
        const bool yaSucia = chunk->aguaSucia;
        chunk->ponerAguaSinRemallar(localX, y, localZ, nueva);
        chunk->isModified = true;
        if (!yaSucia) chunksConAguaSucia.push_back(chunkPos);
        // En el borde, la superficie del chunk de al lado tambien cambia (las esquinas se interpolan).
        if (localX == 0) apuntarAguaSucia(Vec3i(chunkPos.x - 1, 0, chunkPos.z));
        if (localX == CHUNK_SIZE - 1) apuntarAguaSucia(Vec3i(chunkPos.x + 1, 0, chunkPos.z));
        if (localZ == 0) apuntarAguaSucia(Vec3i(chunkPos.x, 0, chunkPos.z - 1));
        if (localZ == CHUNK_SIZE - 1) apuntarAguaSucia(Vec3i(chunkPos.x, 0, chunkPos.z + 1));
        if (habia == BLOCK_AIR) absorberDebajo(x, y, z);          // el suelo de debajo se moja
    }

private:

    // ========================================================================
    // ⭐ EL FLUJO DEL AGUA: LAS REGLAS DE MINECRAFT
    // ========================================================================
    // Las reglas viven en AguaFlujo.h. Aqui solo se aplican al mundo.
    //
    // La cola solo se llena cuando algo cambia: colocar agua, romper un bloque
    // junto a ella o cargar un chunk con agua sin apoyo. Un oceano intacto no
    // gasta nada, porque nadie lo despierta.
public:
    // ========================================================================
    // ⭐ REGISTRAR UNA CELDA DE ORILLA
    // ========================================================================
    // La llama el integrador de chunks al cargar terreno con playa. Es la
    // unica puerta de entrada al sistema de olas.
    void registrarOrilla(int x, int y, int z) {
        if (celdasOrilla.size() >= MAX_CELDAS_ORILLA) return;
        const Vec3i p(x, y, z);
        if (orillaRegistrada.count(p)) return;
        orillaRegistrada.insert(p);
        celdasOrilla.push_back(p);
    }

    // Al descargar un chunk hay que olvidar sus celdas de orilla, o la lista
    // crece toda la sesion y se simulan olas de playas que ya no existen --
    // que es exactamente la fuga que sufre `lavaLevels`.
    void olvidarOrillaDeChunk(const Vec3i& chunkPos) {
        const int x0 = chunkPos.x * CHUNK_SIZE, x1 = x0 + CHUNK_SIZE;
        const int z0 = chunkPos.z * CHUNK_SIZE, z1 = z0 + CHUNK_SIZE;

        size_t escribe = 0;
        for (size_t lee = 0; lee < celdasOrilla.size(); ++lee) {
            const Vec3i& c = celdasOrilla[lee];
            const bool dentro = (c.x >= x0 && c.x < x1 && c.z >= z0 && c.z < z1);
            if (dentro) {
                orillaRegistrada.erase(c);
            } else {
                celdasOrilla[escribe++] = c;
            }
        }
        celdasOrilla.resize(escribe);
        if (cursorOrilla > celdasOrilla.size()) cursorOrilla = 0;
    }

    // ========================================================================
    // ⭐ LAS OLAS
    // ========================================================================
    // Cada celda de orilla sube y baja de nivel siguiendo una onda. Lo que se
    // pidio: "que baje de niveles hasta el minimo, muy rapido, y pueda
    // regresar".
    //
    // ------------------------------------------------------------------------
    // COMO SE DECIDE EL NIVEL
    // ------------------------------------------------------------------------
    // No hay estado por celda: el nivel sale de una FUNCION del tiempo y de la
    // posicion. Eso tiene tres ventajas sobre guardar la fase en cada celda:
    //
    //   1. No gasta memoria ni se guarda en disco.
    //   2. Es determinista: dos jugadores verian la misma ola.
    //   3. La ola AVANZA sola, porque la fase depende de la posicion: las
    //      celdas vecinas van un pelo desfasadas y el ojo lee eso como una
    //      cresta que se desplaza hacia la playa.
    //
    // ------------------------------------------------------------------------
    // POR QUE ESTO NO ROMPE LA CONSERVACION DEL AGUA
    // ------------------------------------------------------------------------
    // El resto del motor mueve agua REPARTIENDOLA (restar de una celda y sumar
    // lo mismo en otra), y por eso el agua es finita. Las olas NO reparten:
    // reescriben el nivel de una franja marcada.
    //
    // Es seguro porque esa franja es CERRADA y esta marcada por el generador:
    // el agua de la ola nunca sale de ella (no fluye a celdas sin marca), y
    // ninguna otra parte del motor le quita volumen (la arena no bebe de la
    // orilla, ver absorberDebajo). O sea que la franja oscila entre sus
    // propios limites sin intercambiar agua con el mar. El mar de al lado
    // sigue siendo finito y conservado como siempre.
    void updateOlas(double tiempo) {
        if (celdasOrilla.empty()) return;
        PROFILE_SCOPE("World::updateOlas");

        namespace A = Compuesto::Agua;

        // Periodo de la ola, en segundos. 3.4 s es el ritmo de una rompiente
        // suave: lo bastante lento para que se lea el vaiven, lo bastante
        // rapido para que la playa no parezca congelada.
        constexpr double PERIODO = 3.4;
        constexpr double DOS_PI  = 6.283185307;

        // Cuantas celdas se tocan este tick. Reparte el trabajo: con 3000
        // celdas y 220 por tick, la playa entera se refresca en ~14 ticks.
        int quedan = MAX_OLAS_POR_TICK;
        const size_t total = celdasOrilla.size();

        while (quedan-- > 0 && total > 0) {
            if (cursorOrilla >= total) cursorOrilla = 0;
            const Vec3i c = celdasOrilla[cursorOrilla++];

            const BlockType actual = getBlock(c.x, c.y, c.z);
            // Si el jugador la tapo o la vacio, deja de ser orilla.
            if (!A::esOrilla(actual)) continue;

            // ⭐ LA FASE DEPENDE DE LA POSICION: ASI LA OLA AVANZA.
            //
            // Sin este termino todas las celdas subirian y bajarian a la vez y
            // la playa entera pulsaria como un solo bloque. Con el, la cresta
            // recorre la costa.
            const double avance = (c.x * 0.35 + c.z * 0.35);
            const double fase   = (tiempo / PERIODO) * DOS_PI + avance;

            // Onda en [0,1].
            const double onda = 0.5 + 0.5 * sin(fase);

            // ⭐ BAJA HASTA EL MINIMO Y VUELVE, MAS RAPIDO AL RETIRARSE.
            //
            // Una ola real no es una sinusoide: sube deprisa al romper y se
            // retira mas despacio, o al reves segun la playa. Aqui se eleva la
            // onda a una potencia < 1, lo que aplasta la parte alta y alarga
            // la baja: la celda pasa MAS tiempo con poca agua, que es lo que
            // hace que se vea la arena entre ola y ola.
            const double perfil = pow(onda, 0.65);

            // Nivel resultante: de 1 (minimo visible, lamina mojada) a 8.
            int nivel = 1 + (int)(perfil * 7.0 + 0.5);
            if (nivel < 1) nivel = 1;
            if (nivel > (int)A::LLENA) nivel = (int)A::LLENA;

            if ((int)A::nivelDe(actual) == nivel) continue;   // ya esta asi

            // Se conserva la marca de orilla: es lo que mantiene la celda en
            // el sistema para el siguiente ciclo.
            BlockType nueva = A::conNivel(actual, (uint16_t)nivel);
            nueva = A::conOrilla(nueva, true);
            escribirSinLuz(c.x, c.y, c.z, nueva);   // sin recalcular la luz (ver escribirSinLuz)
        }
    }

    // ⭐ EL MOTOR HIDRAULICO, A TODO LO QUE DA EL TIEMPO.
    //
    // PEDIDO: "haz que en microsegundos se mueva y expanda o fluya el agua,
    // super rapido". Se daba UN paso 20 veces por segundo, y en un paso el agua
    // avanza una casilla: el frente de una inundacion iba a 20 bloques por
    // segundo aunque el paso costase unas decimas de milisegundo y sobrara
    // casi todo el tiempo. Ahora, cada vez que se llama (una por fotograma) da
    // PASOS SEGUIDOS -- hasta VHFE_PASOS_MAX -- mientras quede agua despierta
    // y no se pase de VHFE_MS_TOPE: un charco pequeno se asienta en un par de
    // fotogramas, y una inundacion grande usa su milisegundo y medio y sigue
    // en el siguiente, sin tirar los FPS.
    //
    // Solo trabaja el agua DESPIERTA; un lago quieto no pasa por aqui.
    //
    // ⭐ Y SIN COMERSE LOS FPS. PEDIDO: "arregla que el agua consume muchos fps
    // [...] que el agua se mantenga super bien y no gaste nada". MEDIDO en un
    // mundo inundado (34.000 celdas despiertas que no acaban nunca): el agua
    // gastaba de 2 a 2,6 ms de CADA fotograma, siempre, mas un remallado de
    // chunk cada pocos fotogramas.
    //   - Mover una celda era diez veces mas caro en el juego que en las
    //     pruebas, por la paleta del subchunk (ver PalettedStorage::compactar).
    //   - El tope de tiempo era el mismo durara lo que durara. Ahora hay una
    //     RAFAGA: los primeros VHFE_RAFAGA_S segundos de un movimiento van a
    //     todo el tope (romper una presa, vaciar un cubo: se nota al momento);
    //     si el agua sigue sin parar pasado ese tiempo -- una inundacion --,
    //     el tope baja a VHFE_MS_SOSTENIDO. Y con el fotograma apurado, la
    //     mitad.
    //   - En una inundacion se remalla UN chunk cada decima de segundo, no
    //     uno por fotograma.
    static constexpr int VHFE_PASOS_MAX = 12;
    // ⭐ 2026-12-22, PEDIDO: que los derrames grandes tambien vayan 3,5 veces mas
    // rapido. MEDIDO (escena D): con 2 ms el derrame grande solo ganaba x1,1-1,3 porque
    // el tope de tiempo mandaba antes que el reloj de 420 olas/s. Los dos topes x3,5
    // (2 -> 7 ms, 0,90 -> 3,15 ms). Coste aceptado por el usuario: menos FPS mientras
    // dura el derrame. Con el fotograma apurado (VHFE_CPU_APURADA_MS) se sigue a la mitad.
    static constexpr double VHFE_MS_TOPE = 7.0;        // 2026-12-15: 1.2 -> 2.0; 2026-12-22: -> 7.0
    static constexpr double VHFE_MS_SOSTENIDO = 3.15;  // 2026-12-15: 0.40 -> 0.90; 2026-12-22: -> 3.15
    static constexpr double VHFE_RAFAGA_S = 2.0;
    static constexpr float VHFE_CPU_APURADA_MS = 13.0f;
    // ⭐ EL AGUA, AL RITMO DE MINECRAFT (2026-12-13). PEDIDO: "debe ser a la
    // velocidad que va por ejemplo el codigo de agua de minecraft". Alli el agua
    // se actualiza cada 5 ticks de juego (20 por segundo): un bloque cada 0,25 s,
    // 4 bloques por segundo de lado y al caer. Aqui un paso del motor (una ola,
    // ver VHFE::Motor::tanda) mueve el frente una celda, asi que se da UNA ola
    // cada VHFE_TICK_S, troceada en los fotogramas que haga falta.
    // (Lo de antes -- hasta 12 pasos por fotograma, el agua "en microsegundos"
    // -- iba a cientos de bloques por segundo.) Ademas gasta mucho menos: cuatro
    // olas por segundo en vez de cientos.
    // ⭐ 2026-12-15, PEDIDO (el ultimo, que manda): "se expande super lento el agua,
    // cada 3 segundos, debe ser cada milisegundo". Un paso por FOTOGRAMA (1/120 s):
    // el frente avanza tan rapido como se dibuja. El tope de tiempo de arriba sigue
    // protegiendo los FPS: lo que no quepa en un fotograma sigue en el siguiente.
    // ⭐ 2026-12-20, PEDIDO: "mejora el rendimiento,tiempo de carga y la velocidad de
    // expancion del agua, aumentala un 250%". +250 % = 3,5 veces: 420 olas por segundo
    // en vez de 120. Cada ola mueve el frente una celda de lado y una hacia abajo, asi que
    // el avance, el llenado y la caida van 3,5 veces mas deprisa en todo lo que quepa en
    // el tope de tiempo de arriba (que no cambia: los FPS siguen igual de protegidos).
    // MEDIDO (escena 'D' del banco, un derrame de 96 bloques, en esta maquina cargada):
    // el reparto si llega al tope; ahi lo que gana es el cache de lecturas (MundoVHFE).
    // ⭐ 2026-12-22, PEDIDO: "la velocidad de los Hz a 500" (el agua, elegido por el
    // usuario: 420 -> 500 olas por segundo, +19 %). Los topes de tiempo NO cambian (los
    // FPS mandan): lo pequeno gana el +19 % entero; un derrame grande, lo que quepa.
    static constexpr double VHFE_TICK_S = 1.0 / 500.0;
    // Lo que se puede deber de olas. Era 2 olas: a 420 por segundo un fotograma de 60 FPS
    // ya debe 7, y con ese tope el agua se quedaba en 2 por fotograma (120 a 60 FPS: lo
    // mismo que antes). Ahora hasta 34 ms de reloj; el tope de tiempo sigue mandando.
    static constexpr double VHFE_RELOJ_MAX_S = 0.034;
    // 2026-12-15: 400 -> 120. MEDIDO: una tanda de 400 llego a 21 ms en un fotograma (el
    // tope de tiempo solo se mira ENTRE tandas): eran los entrecortes.
    static constexpr int VHFE_TANDA = 120;     // celdas por trozo de ola
    void updateWaterFlow();

    // ------------------------------------------------------------------------
    // LA TIERRA SE MOJA
    // ------------------------------------------------------------------------
    // El bloque de debajo pasa a su version mojada. No le cuesta agua a nadie.
    bool absorberDebajo(int x, int y, int z) {
        // La franja de orilla no moja la playa (ver Agua::ORILLA).
        if (Compuesto::Agua::esOrilla(getBlock(x, y, z))) return false;

        const BlockType b = getBlock(x, y - 1, z);
        const BlockType mojado = versionMojada(b);
        if (mojado == b) return false;      // no absorbe (o ya esta saturado)

        // Misma opacidad: la luz no cambia, se escribe en crudo (ver escribirSinLuz).
        if (isBlockOpaque(mojado) == isBlockOpaque(b)) escribirSinLuz(x, y - 1, z, mojado);
        else setBlock(x, y - 1, z, mojado);
        return true;
    }

    // Despertar a los vecinos de una celda que acaba de cambiar, para que
    // recalculen su reparto. Sin esto, el agua se queda a medias: nadie le
    // dice al de al lado que ahora tiene un hueco al que fluir.
    void despertarVecinos(int x, int y, int z) {
        const int dirs[6][3] = {{1,0,0}, {-1,0,0}, {0,1,0},
                                {0,-1,0}, {0,0,1}, {0,0,-1}};
        for (int i = 0; i < 6; i++) {
            const int nx = x + dirs[i][0];
            const int ny = y + dirs[i][1];
            const int nz = z + dirs[i][2];
            if (ny < 0 || ny >= CHUNK_HEIGHT) continue;
            if (hayAgua(nx, ny, nz)) scheduleWaterUpdate(nx, ny, nz);
        }
    }

    // Llamar cuando se coloca agua para iniciar la propagación. El agua
    // colocada es una fuente: un bloque completo que no se gasta.
    void notifyWaterPlaced(int x, int y, int z) {
        if (!Compuesto::Agua::esAgua(getBlock(x, y, z))) {
            setBlock(x, y, z, Compuesto::Agua::nuevo(Compuesto::Agua::LLENA));
        }
        scheduleWaterUpdate(x, y, z);
        despertarVecinos(x, y, z);
    }

    // Llamar cuando se destruye agua.
    void notifyWaterRemoved(int x, int y, int z) {
        despertarVecinos(x, y, z);
    }

    // ========================================================================
    // FLUJO DE LAVA (lento)
    // ========================================================================

    int getLavaLevel(int x, int y, int z) {
        auto it = lavaLevels.find(std::make_tuple(x, y, z));
        return (it != lavaLevels.end()) ? it->second : -1;
    }

    void setLavaLevel(int x, int y, int z, int level) {
        if (level < 0) lavaLevels.erase(std::make_tuple(x, y, z));
        else           lavaLevels[std::make_tuple(x, y, z)] = level;
    }

    void scheduleLavaUpdate(int x, int y, int z) {
        // Mismo guardian que el agua: no encolar lo que ya no existe.
        if (!chunkCargadoEn(x, z)) return;
        // Cola más pequeña que la del agua: la lava se mueve poco, y una cola
        // grande solo acumularía trabajo que tardaría minutos en drenarse.
        if (lavaUpdateQueue.size() < 1500) {
            lavaUpdateQueue.push(std::make_tuple(x, y, z));
        }
    }
    void updateLavaFlow();

    // Llamar al colocar lava.
    void notifyLavaPlaced(int x, int y, int z) {
        setLavaLevel(x, y, z, 0);   // lo colocado a mano es fuente
        scheduleLavaUpdate(x, y, z);
        scheduleLavaUpdate(x, y - 1, z);
    }

    // Llamar al retirar un bloque junto a lava, para que vuelva a fluir.
    void notifyLavaRemoved(int x, int y, int z) {
        const int dirs[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        for (int i = 0; i < 6; ++i) {
            const int nx = x + dirs[i][0];
            const int ny = y + dirs[i][1];
            const int nz = z + dirs[i][2];
            if (getBlock(nx, ny, nz) == BLOCK_LAVA) {
                scheduleLavaUpdate(nx, ny, nz);
            }
        }
    }


    // ========================================================================
    // EL MALLADO, EN DOS MITADES
    // ========================================================================
    // `salidaCPU` es lo que parte esta funcion en dos:
    //
    //   nullptr  -> comportamiento de siempre: construye la geometria Y la
    //               sube a la GPU. Es lo que usa el hilo principal.
    //
    //   != null  -> se para JUSTO donde acaba el trabajo de CPU, deja ahi la
    //               malla y no toca OpenGL. Es lo que usa un hilo de trabajo.
    //
    // Se hace asi, con un parametro, y no duplicando la funcion: las 6.300
    // lineas de geometria son las mismas en los dos caminos, y tener dos
    // copias garantizaria que se separaran a la primera correccion que alguien
    // aplicara solo a una.
    //
    // La frontera existe de verdad y esta comprobada: de las 6.324 lineas que
    // hay hasta ese punto, NINGUNA llama a OpenGL. Todas las llamadas de GL
    // (glGenBuffers, glBufferData, glDeleteBuffers) viven en las ~200 finales.
    //
    // `bordePrehecho` cierra la ultima carrera del mallado en hilos: la foto
    // del borde se toma con getChunk(), que lee el mapa `chunks` sin proteger
    // mientras el hilo principal lo modifica. Cuando la foto viene ya hecha
    // desde el hilo principal, el worker no toca el mapa NI UNA VEZ.
    //
    // ⭐ YA ESTA CABLEADO. Durante un tiempo este parametro existio y nadie lo
    // pasaba (mallaWorker llamaba con nullptr), asi que la carrera que describe
    // seguia abierta: el worker hacia sus cuatro getChunk() igual. Ahora
    // updateChunks toma la foto con capturarBorde() antes de encolar y viaja
    // dentro del EncargoMalla.
    //
    // `vecinosCompletos` acompaña a la foto porque la respuesta a "¿estaban los
    // cuatro vecinos?" tiene que salir de la MISMA foto que se va a usar para
    // mallar. Deducirlo despues volveria a exigir consultar el mapa, que es
    // justo lo que se esta evitando.
    // ------------------------------------------------------------------------
    // BIOMA DE UNA COLUMNA QUE CAE FUERA DEL CHUNK
    // ------------------------------------------------------------------------
    // Lo necesita la mezcla de tintes: el degradado entre biomas se calcula con
    // una vecindad de 5x5 columnas, y en los bordes del chunk esa vecindad se
    // sale. Cortarla ahi dejaria el degradado interrumpido justo en la juntura
    // -- o sea, volveria a verse la cuadricula de chunks.
    //
    // ⚠️ SE LLAMA DESDE WORKERS. Por eso NO mira el mapa `chunks` (eso solo
    // puede hacerlo el hilo principal) sino que pregunta al generador, que es
    // `const` y solo evalua ruido. Es la misma razon por la que el mesher
    // recibe la foto del borde ya hecha en vez de buscar los vecinos el mismo.
    TerrainGen::BiomeType biomaVecinoParaTinte(int wx, int wz) const {
        if (!worldGen) return TerrainGen::BIOME_PLAINS;
        return worldGen->GetBiomeAt(wx, wz);
    }
    void buildChunkMesh(Chunk* chunk,
                        Render::MallaChunk* salidaCPU = nullptr,
                        const Render::BordeVecinos* bordePrehecho = nullptr,
                        bool vecinosCompletosPrehecho = false);
    void subirMallaAGPU(Chunk* chunk,
                        Render::MallaChunk& mallaCPU,
                        bool texturasFaltantes,
                        GuardMallado& guardCandado);

    // ¿Existe ya este chunk guardado? Si sí conviene cargarlo (rápido) en vez
    // de encolarlo para regenerarlo (lento) — y además el disco manda.
    bool chunkExistsOnDisk(const Vec3i& pos) {
        if (useAAASystem && saveManager) {
            return saveManager->chunkExists(pos.x, pos.z);
        }
        if (currentWorldPath.empty()) return false;
        std::filesystem::path p = std::filesystem::path(currentWorldPath) / "chunks" /
            ("chunk_" + std::to_string(pos.x) + "_" + std::to_string(pos.z) + ".dat");
        std::error_code ec;
        return std::filesystem::exists(p, ec);
    }
    void updateChunks(const Vec3& playerPos, const Vec3& previousPos, float deltaTime = 0.016f);
    void generateInitialChunks(int radius, GLFWwindow* window = nullptr);
    void buildAllPendingMeshes(GLFWwindow* window = nullptr);

    // Para el arranque por pasos (ver CargaDeArranque): construye UNA malla
    // pendiente, la mas cercana al origen. Devuelve false cuando no queda
    // ninguna. Es buildAllPendingMeshes() de una en una, para no parar el menu.
    bool construirUnaMallaPendiente() {
        Chunk* mejor = nullptr;
        long mejorD = 0;
        for (auto& par : chunks) {
            Chunk* c = par.second;
            if (c == nullptr || !c->needsRebuild || !c->isGenerated) continue;
            const long d = (long)c->position.x * c->position.x + (long)c->position.z * c->position.z;
            if (mejor == nullptr || d < mejorD) { mejor = c; mejorD = d; }
        }
        if (mejor == nullptr) return false;
        buildChunkMesh(mejor);
        return true;
    }

    // Obtener numero de chunks cargados
    int getChunkCount() const {
        return chunks.size();
    }

    // ⭐ NUEVO: Obtener estadísticas detalladas de chunks
    struct ChunkStats {
        int totalChunks;
        int modifiedChunks;
        int chunksNeedingRebuild;
        int chunksWithMesh;
        float memoryUsageMB;
    };

    ChunkStats getChunkStats() const {
        ChunkStats stats;
        stats.totalChunks = chunks.size();
        stats.modifiedChunks = 0;
        stats.chunksNeedingRebuild = 0;
        stats.chunksWithMesh = 0;

        for (const auto& pair : chunks) {
            if (pair.second->isModified) stats.modifiedChunks++;
            if (pair.second->needsRebuild) stats.chunksNeedingRebuild++;
            if (!pair.second->batches.empty()) stats.chunksWithMesh++;
        }

        // Calcular uso aproximado de memoria
        // Cada chunk: blocks array + mesh data (aproximado)
        size_t blockArraySize = CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE * sizeof(BlockType);
        size_t lightDataSize = CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE * sizeof(LightVoxel);
        size_t perChunkSize = blockArraySize + lightDataSize + sizeof(Chunk);

        stats.memoryUsageMB = (stats.totalChunks * perChunkSize) / (1024.0f * 1024.0f);

        return stats;
    }

    // ========================================================================
    // ⭐ LOS PUNTEROS DE VERTICE, EN LOS DOS CAMINOS
    // ========================================================================
    // El reparto de bytes es el MISMO para los dos (ver MallaChunk.h):
    //     0 pos (3 floats) | 12 uv (2 floats) | 20 color (3 bytes) | 23 capa
    //
    // Con shader se colocan los cuatro atributos. Sin el, se colocan los tres
    // punteros de la tuberia fija y el byte de la capa simplemente no se lee
    // (por eso el color se pide de 3 componentes y no de 4).
    //
    // Antes esto era un glInterleavedArrays(GL_T2F_C4UB_V3F), que ya no vale
    // porque ese formato exige el orden uv-color-posicion y ahora la posicion
    // va primera. Se colocan a mano, que ademas es una llamada menos.
    void atarPunteros(bool porCapa) {
        const GLsizei paso = (GLsizei)Render::BatchCPU::BYTES_POR_VERTICE;
        if (porCapa) {
            Render::pglVertexAttribPointer(Render::ATRIB_POS, 3, GL_FLOAT, GL_FALSE,
                                           paso, (const void*)Render::BatchCPU::OFF_POS);
            Render::pglVertexAttribPointer(Render::ATRIB_UV, 2, GL_FLOAT, GL_FALSE,
                                           paso, (const void*)Render::BatchCPU::OFF_UV);
            Render::pglVertexAttribPointer(Render::ATRIB_COLOR, 3, GL_UNSIGNED_BYTE, GL_TRUE,
                                           paso, (const void*)Render::BatchCPU::OFF_COLOR);
            // Sin normalizar: es un indice de capa, no un color.
            Render::pglVertexAttribPointer(Render::ATRIB_CAPA, 1, GL_UNSIGNED_BYTE, GL_FALSE,
                                           paso, (const void*)Render::BatchCPU::OFF_CAPA);
        } else {
            glVertexPointer(3, GL_FLOAT, paso, (const void*)Render::BatchCPU::OFF_POS);
            glTexCoordPointer(2, GL_FLOAT, paso, (const void*)Render::BatchCPU::OFF_UV);
            glColorPointer(3, GL_UNSIGNED_BYTE, paso, (const void*)Render::BatchCPU::OFF_COLOR);
        }
    }

    // Enciende el programa de terreno y le pasa lo que no cambia por chunk:
    // el array de texturas, la niebla y el desplazamiento del agua.
    //
    // La niebla se LEE DEL ESTADO DE OPENGL en vez de recibirse por parametro.
    // Asi el shader pinta exactamente la misma niebla que el resto del motor
    // (cielo, agua, mano) sin que haya dos sitios donde ajustarla: el sistema
    // de niebla sigue llamando a glFog* como siempre y esto lo copia.
    // ⭐ LA LUZ DEL DIA, IGUAL EN TODOS LOS CHUNKS
    //
    // La luz del sol se hornea en los vertices al mallar, y al cambiar la hora
    // los chunks se remallan de poco en poco (actualizarLuzDelCielo). Mientras
    // tanto, cada chunk se veia con la luz de cuando se mallo: al anochecer el
    // mundo quedaba a parches, unos chunks mas claros que otros.
    //
    // Ahora el shader recibe, por chunk, el cielo con el que se horneo y el
    // de ahora, y corrige la luz de lo que esta al cielo (ver uSolMalla en
    // TerrenoGL.h). Todos los chunks se ven con la luz de este instante, y la
    // transicion es continua aunque el remallado vaya por detras.
    void pasarSolMalla(const Chunk* c) {
        if (g_progTerreno.uSolMalla < 0) return;
        auto cielo = [](float sol) {
            sol = sol < 0.0f ? 0.0f : (sol > 1.0f ? 1.0f : sol);
            return LUZ_DE_LUNA_CIELO + (1.0f - LUZ_DE_LUNA_CIELO) * sol;
        };
        static const Chunk* ultimo = nullptr;
        static float ultimoAhora = -1.0f;
        // Con el clima: las nubes de tormenta apagan lo que esta al cielo y
        // el rayo lo enciende un instante.
        float ahora = cielo(luzSolar()) * factorLuzClima() + g_clima.destello * 0.7f;
        if (ahora > 1.0f) ahora = 1.0f;
        if (c == ultimo && ahora == ultimoAhora) return;
        ultimo = c; ultimoAhora = ahora;
        Render::pglUniform2f(g_progTerreno.uSolMalla, cielo(c->solMallado), ahora);
    }
    void prepararShaderTerreno(bool agua, float scrollU = 0.0f, float scrollV = 0.0f);

    // Devuelve el estado a como lo espera todo lo demas (HUD, mano, menus),
    // que sigue dibujandose con la tuberia fija.
    void terminarShaderTerreno() {
        Render::pglDisableVertexAttribArray(Render::ATRIB_POS);
        Render::pglDisableVertexAttribArray(Render::ATRIB_UV);
        Render::pglDisableVertexAttribArray(Render::ATRIB_COLOR);
        Render::pglDisableVertexAttribArray(Render::ATRIB_CAPA);
        Render::pglUseProgram(0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        // El bind de textura 2D cacheado ya no vale: el shader ha estado
        // usando otra unidad y otro destino.
        g_textureManager->invalidateBindCache();
    }

    // ========================================================================
    // ⭐ LAS DOS PASADAS DEL AGUA, COMO FUNCION APARTE (2026-12-05)
    // ========================================================================
    // PEDIDO: "el agua no renderiza items sueltos, el cuerpo del jugador,
    // arreglalo para que si lo haga".
    //
    // LA CAUSA: la pasada A escribe la profundidad de la lamina (para que no se
    // encimen las laminas de un rio, ver abajo). Los items y el cuerpo se
    // dibujan DESPUES de render(), asi que todo lo que estaba bajo la
    // superficie fallaba la prueba de profundidad contra el agua y no salia.
    //
    // LA SOLUCION: dentro del juego, render() ya no dibuja el agua; apunta los
    // chunks (de lejos a cerca) y main la dibuja con dibujarAguaDiferida()
    // DESPUES de la fauna, el cuerpo y los items. Asi el agua es lo ultimo
    // transparente del mundo y lo de debajo ya esta en el z-buffer: se ve a
    // traves de ella, tenido por su color. Fuera del juego (menus) sigue igual.
    std::vector<Chunk*> aguaPendiente;
    float aguaOffU = 0.0f, aguaOffV = 0.0f;
    // ⭐ true SOLO mientras dura el prepase de profundidad del agua (2026-12-15).
    // El prepase corria el shader ENTERO (textura, luz, niebla, espuma) para
    // tirar el color, que va enmascarado. Ahora el mismo programa sale en la
    // primera linea (uSoloProf en TerrenoGL.h): mismo vertex shader, asi que
    // la profundidad es identica y el GL_EQUAL del segundo pase no cambia.
    // MEDIDO (UHD 620, VW_GPU=1, A/B alternando cuadro a cuadro en la MISMA vista,
    // 22 informes por lado): con mar a la vista el agua bajo de 3,03 a 1,92 ms de
    // GPU y el cuadro entero de 9,08 a 8,02 ms (-12 %). Volando sobre tierra,
    // con poca agua: 0,72 -> 0,52 ms. Sin agua no cambia nada.
    bool soloProfAgua = false;
    void pasadasAgua(const std::vector<Chunk*>& lista, float waterOffsetU, float waterOffsetV);

    // La llama main despues de items y cuerpo (ver pasadasAgua). Pone el estado
    // que render() tenia al llegar al agua y lo deja como render() al salir.
    void dibujarAguaDiferida() {
        if (aguaPendiente.empty()) return;
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_FOG);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, 0.1f);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        if (g_textureManager) g_textureManager->invalidateBindCache();
        pasadasAgua(aguaPendiente, aguaOffU, aguaOffV);
        aguaPendiente.clear();
        glDepthMask(GL_TRUE);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_BLEND);
        glDisable(GL_FOG);
        if (g_textureManager) g_textureManager->invalidateBindCache();
    }
    void render(const Vec3& playerPos = Vec3(0, 0, 0));

    // ========================================================================
    // SISTEMA DE GUARDADO DE CHUNKS (ESTILO MINECRAFT)
    // ========================================================================

    // ⭐⭐⭐ Guardar un chunk individual a disco (MEJORADO - siempre guarda si isGenerated)
    void saveChunk(Chunk* chunk, const std::string& worldPath) {
        if (!chunk || !chunk->isGenerated) return;  // ⭐ Cambio: guardar si está generado (no solo si está modificado)

        try {
            // Crear directorio de chunks si no existe
            std::filesystem::path chunksDir = std::filesystem::path(worldPath) / "chunks";
            std::filesystem::create_directories(chunksDir);

            // Nombre del archivo: chunk_X_Z.dat
            std::string filename = "chunk_" + std::to_string(chunk->position.x) + "_" + std::to_string(chunk->position.z) + ".dat";
            std::filesystem::path chunkPath = chunksDir / filename;

            std::ofstream file(chunkPath, std::ios::binary);
            if (!file.is_open()) {
                std::cerr << "❌ ERROR: No se pudo abrir " << filename << " para guardar" << std::endl;
                return;
            }

            // Guardar posición del chunk
            file.write((char*)&chunk->position, sizeof(Vec3i));

            // ⭐ Volcado crudo desde la paleta (mismo layout del formato de siempre)
            std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
            chunk->exportBlocks(raw.data());
            file.write((const char*)raw.data(), Chunk::BLOCKS_BYTES);

            file.close();
        } catch (const std::exception& e) {
            std::cerr << "⚠️ Error al guardar chunk (" << chunk->position.x << ", " << chunk->position.z << "): " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "⚠️ Error desconocido al guardar chunk (" << chunk->position.x << ", " << chunk->position.z << ")" << std::endl;
        }
    }
    bool loadChunk(Vec3i chunkPos, const std::string& worldPath);

    // ⭐ GUARDAR UN CHUNK QUE ESTÁ A PUNTO DE DESCARGARSE
    //
    // Se llama con el chunk TODAVÍA VIVO, justo antes de sacarlo del mapa y
    // devolverlo al pool. Copia sus bloques a un buffer propio y se los pasa
    // al guardado; a partir de ahí el chunk puede morir tranquilo.
    //
    // Esto es lo que arregla la pérdida silenciosa: la cola de guardado
    // apuntaba solo la posición y buscaba el chunk más tarde, cuando ya no
    // existía.
    void guardarChunkAhora(Chunk* chunk) {
        if (!chunk || !chunk->isGenerated) return;

        std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
        chunk->exportBlocks(raw.data());

        if (useAAASystem && saveManager) {
            ChunkMetadata metadata;
            metadata.isDirty = true;
            metadata.isGenerated = true;
            metadata.lastModified = std::time(nullptr);
            metadata.hasEntities = false;
            metadata.hasLighting = false;
            metadata.modificationCount = 1;
            metadata.blockChanges = 0;
            metadata.uuid = 0;

            saveManager->saveChunkAsync(chunk->position.x, chunk->position.z,
                                        raw.data(), Chunk::BLOCKS_BYTES,
                                        metadata);
        } else if (!currentWorldPath.empty()) {
            saveChunk(chunk, currentWorldPath);
        }

        chunk->isModified = false;   // ya está a salvo
    }

    // Guardar todos los chunks modificados
    // ⭐⭐⭐ BATCH SAVING SYSTEM - Guardar múltiples chunks eficientemente ⭐⭐⭐
    void queueChunkForSave(const Vec3i& chunkPos) {
        std::lock_guard<std::mutex> lock(saveMutex);

        // Verificar si ya está en la cola
        for (const Vec3i& pos : pendingSaveChunks) {
            if (pos == chunkPos) {
                return;  // Ya está en cola
            }
        }

        pendingSaveChunks.push_back(chunkPos);
    }

    void flushPendingSaves() {
        if (pendingSaveChunks.empty()) return;

        std::lock_guard<std::mutex> lock(saveMutex);
        auto saveStart = std::chrono::high_resolution_clock::now();

        int savedCount = 0;
        std::cout << "\n⚡ Guardando " << pendingSaveChunks.size() << " chunks en lote..." << std::endl;

        // Guardar todos los chunks pendientes
        for (const Vec3i& pos : pendingSaveChunks) {
            Chunk* chunk = getChunk(pos);
            // ⭐ CRÍTICO: Guardar si está generado (no solo si está modificado)
            if (chunk && chunk->isGenerated) {
                if (useAAASystem && saveManager) {
                    ChunkMetadata metadata;
                    metadata.isDirty = true;
                    metadata.isGenerated = chunk->isGenerated;
                    metadata.lastModified = std::time(nullptr);
                    metadata.hasEntities = false;
                    metadata.hasLighting = false;
                    metadata.modificationCount = 1;
                    metadata.blockChanges = 0;
                    metadata.uuid = 0;

                    std::vector<BlockType> raw(CHUNK_SIZE * CHUNK_HEIGHT * CHUNK_SIZE);
                    chunk->exportBlocks(raw.data());
                    saveManager->saveChunkAsync(pos.x, pos.z,
                        raw.data(), Chunk::BLOCKS_BYTES, metadata);
                    savedCount++;
                } else if (!currentWorldPath.empty()) {
                    saveChunk(chunk, currentWorldPath);
                    savedCount++;
                }

                chunk->isModified = false;  // Marcar como guardado
                totalChunksSaved++;
            }
        }

        // Flush del sistema AAA
        if (useAAASystem && saveManager) {
            saveManager->saveAllDirtyChunks();
        }

        // Calcular tiempo de guardado
        auto saveEnd = std::chrono::high_resolution_clock::now();
        float saveTimeMs = std::chrono::duration<float, std::milli>(saveEnd - saveStart).count();
        perfMetrics.avgSaveTimeMs = (perfMetrics.avgSaveTimeMs * 0.95f) + (saveTimeMs * 0.05f);

        std::cout << "✅ Guardados " << savedCount << " chunks en " << saveTimeMs << " ms" << std::endl;
        std::cout << "   Promedio: " << (saveTimeMs / (savedCount > 0 ? savedCount : 1)) << " ms/chunk" << std::endl;

        pendingSaveChunks.clear();
    }
    void saveWorld(const std::string& worldPath, bool asyncOnlyModified = false);

    // Cargar chunks guardados en el área del jugador
    void loadWorld(const std::string& worldPath) {
        std::filesystem::path chunksDir = std::filesystem::path(worldPath) / "chunks";
        if (!std::filesystem::exists(chunksDir)) return;

        // No cargar todos los chunks, solo los que el jugador necesita
        // Los chunks se cargarán bajo demanda cuando el jugador se acerque
        std::cout << "Sistema de carga de chunks listo" << std::endl;
    }

    // ========================================================================
    // LUZ DEL CIELO EN COORDENADAS DE MUNDO
    // ========================================================================
    // La unica luz del motor es la del cielo, calculada por chunk
    // (computeSkylight / recalcularLuzLocal). Ningun bloque emite luz.
    //
    // Aqui vivia el sistema de iluminacion global antiguo (hilo propio,
    // torchlight y una tabla de bloques emisores en la que la PIEDRA brillaba
    // como placeholder). Nadie lo llamaba, pero bastaba descomentar una linea
    // para que los bloques empezaran a dar luz y para reintroducir una
    // carrera sobre `chunks` desde otro hilo. Se borro entero
    // (docs/PENDIENTES.md, 2.2).

    unsigned char getLightLevel(int x, int y, int z) {
        if (y < 0 || y >= CHUNK_HEIGHT) return 0;

        Vec3i chunkPos(
            (int)floor((float)x / CHUNK_SIZE),
            0,
            (int)floor((float)z / CHUNK_SIZE)
        );

        Chunk* chunk = getChunk(chunkPos);
        if (!chunk) return 0;

        int localX = x - chunkPos.x * CHUNK_SIZE;
        int localZ = z - chunkPos.z * CHUNK_SIZE;

        if (localX < 0) localX += CHUNK_SIZE;
        if (localZ < 0) localZ += CHUNK_SIZE;

        return chunk->getLightLevel(localX, y, localZ);
    }

// ============================================================================
};


// Contexto de generación por hilo (ver World::GenContext)
inline thread_local World::GenContext* World::t_gen = nullptr;
inline thread_local bool World::inWorkerThread = false;

// ============================================================================
// SISTEMA DE MOVIMIENTO - Instancias globales
// ============================================================================
// El PlayerController es la FUENTE DE VERDAD de la física del jugador.
// El struct Player del motor pasa a ser un espejo de solo lectura que se
// sincroniza tras cada update (ver PlayerSys::pushToEngine), de modo que los
// ~190 usos existentes de player.position/velocity/yaw siguen funcionando.
//
// BLOCK_LADDER no existe todavía en el enum de bloques: se pasa BLOCK_AIR con
// el flag `hasLadder=false`, así que isClimbable() siempre devuelve false y el
// sistema de escaleras queda inerte pero listo. Cuando se añada el bloque,
// basta cambiar estos dos argumentos.
typedef PlayerSys::EngineWorldQuery<World, BlockType> EngineWorldAdapter;

inline EngineWorldAdapter*            g_worldQuery       = nullptr;
inline PlayerSys::PlayerController*   g_playerController = nullptr;

// Cuanto gasta cada tramo de la fase que el log [FPS] llama `render`, que ademas
// de dibujar simula el agua, la fauna, la luz... Sale en el log como [TRAMOS].
enum TramoFrame { T_AGUA, T_ITEMS, T_FAUNA, T_CAIDAS, T_LUZ, T_HOJAS, T_ANIM, T_MINADO,
                  T_PARTICULAS, T_CIELO, T_MUNDO, T_NUM_TRAMOS };
inline double g_tramosMs[T_NUM_TRAMOS] = {};
struct MedirTramo {
    TramoFrame t;
    std::chrono::high_resolution_clock::time_point ini =
        std::chrono::high_resolution_clock::now();
    explicit MedirTramo(TramoFrame tramo) : t(tramo) {}
    ~MedirTramo() {
        g_tramosMs[t] += std::chrono::duration<double, std::milli>(
            std::chrono::high_resolution_clock::now() - ini).count();
    }
};

// EL OJO DEL JUGADOR, EL MISMO PARA LA CAMARA Y PARA EL RAYO.
//
// Player::getEyePosition() usa una altura fija de 1.62, y la camara la real
// (0.80 agachado). Con el rayo saliendo de la fija, agachado se seleccionaba
// lo que estaba 0.82 bloques por encima del punto de mira.
//
// ⭐ PEDIDO: "que la camara este en la misma posicion de los ojos y acomodada
// a la cabeza". Con el modelo realista el cuerpo va centrado en su hitbox y la
// camara se pone en SUS ojos: g_ojoCuerpo es lo que hay del ojo de la
// capsula al de la cabeza del modelo (lo calcula el cuerpo en cada frame).
// La camara y el rayo de apuntar usan el mismo, asi la cruz no se desvia.
inline Vec3 g_ojoCuerpo(0.0f, 0.0f, 0.0f);
inline Vec3 ojoDeLaCapsula(const Player& player) {
    if (g_playerController) {
        const PlayerSys::MoveVec3 e = g_playerController->getEyePosition();
        return Vec3(e.x, e.y, e.z);
    }
    return player.getEyePosition();
}
inline Vec3 ojoDelJugador(const Player& player) {
    const Vec3 e = ojoDeLaCapsula(player);
    return Vec3(e.x + g_ojoCuerpo.x, e.y + g_ojoCuerpo.y, e.z + g_ojoCuerpo.z);
}

inline PlayerSys::PlayerDebug         g_playerDebug;

// ---- AUDIO ----
inline Audio::AudioMixer      g_audioMixer;
inline Audio::FootstepSystem  g_footsteps;
inline Audio::SonidosDeBloque g_sonidosBloque;      // colocar, golpear y romper
inline Audio::Musica          g_musica;
// true en cuanto el hilo que abre el dispositivo (waveOutOpen) ha terminado y
// se ha recogido (ver AudioDeArranque, junto a main). Antes, nadie toca el
// mezclador: el hilo lo esta escribiendo.
inline std::atomic<bool>      g_audioListo{ false };

// ⭐ EL CLIC DE LOS BOTONES (ver audio/ClicBoton.h). Quien DIBUJA un boton con
// el raton encima llama a `ratonSobreBoton()`; el clic izquierdo suena solo si
// eso paso hace un instante. Asi no hay que tocar cada manejador de clic, y un
// clic en el vacio del menu no suena.
inline double g_tRatonSobreBoton = -1.0e9;
inline double g_tUltimoClicBoton = -1.0e9;
inline void ratonSobreBoton() { g_tRatonSobreBoton = glfwGetTime(); }
inline void sonarClicDeBoton() {
    static Audio::SoundBuffer clic;
    if (clic.samples.empty()) {
        clic.samples = Audio::ClicBoton::generar(Audio::AudioMixer::SAMPLE_RATE);
        clic.sampleRate = Audio::AudioMixer::SAMPLE_RATE;
    }
    const double ahora = glfwGetTime();
    if (!Audio::ClicBoton::debeSonar(ahora, g_tRatonSobreBoton, g_tUltimoClicBoton)) return;
    g_tUltimoClicBoton = ahora;
    if (!opSi(Opciones::CLIC)) return;                 // SONIDO > CLIC DE BOTONES
    if (!g_audioListo.load()) return;                  // el dispositivo aun se esta abriendo
    g_audioMixer.play(&clic, Audio::ClicBoton::VOLUMEN * opF(Opciones::CLIC_VOLUMEN), 1.0f);
}

// Traduce un bloque del juego al material acústico correspondiente.
// ⭐ LA IDENTIDAD DE UN BLOQUE PARA SU VOZ (ver audio/SonidoBloque.h).
// PEDIDO: "que sea unico y diferente cada bloque". El numero del que sale el
// tono, el brillo y la resonancia de un bloque. Un nivel de tierra tiene la voz
// de la tierra y una pieza de pino la del pino; cada especie de planta, la suya.
inline uint32_t idDeVoz(BlockType b) {
    b = plantaSeca(b);
    if (Formas::esPieza(b)) b = Formas::materialBloque(b);
    if (esNivelParcial(b)) b = bloqueBaseDe(b);
    else if (esCeldaDeCapas(b)) b = bloqueBaseDe(materialAbajo(b));
    if (Compuesto::esCompuesto(b)) {
        uint32_t id = 100000u + (uint32_t)Compuesto::familiaDe(b) * 16u;
        if (Compuesto::Flor::esFlor(b)) id += 1u + (uint32_t)Compuesto::Flor::especieDe(b);
        return id;
    }
    return (uint32_t)(int)b;
}
inline Audio::StepMaterial blockToStepMaterial(BlockType b) {
    if (Formas::esPieza(b)) b = Formas::materialBloque(b);    // suena como su material
    // Un nivel o una casilla de capas suena como el bloque del que esta hecho
    // (lo de arriba, que es lo que se pisa y se golpea); una planta, a hoja.
    if (esNivelParcial(b)) b = bloqueBaseDe(b);
    else if (esCeldaDeCapas(b)) b = bloqueBaseDe(materialAbajo(b));
    if (Compuesto::esCompuesto(b)) return Audio::StepMaterial::Leaves;
    // 2026-12-12: materiales propios para lo que antes sonaba a otra cosa.
    if (b == BLOCK_CLAY || b == BLOCK_CLAY_DIRT || b == BLOCK_DIRT_MOJADA || b == BLOCK_PEDAZO_BARRO)
        return Audio::StepMaterial::Clay;                  // barro: sordo y pegajoso
    if (b == BLOCK_GLASS) return Audio::StepMaterial::Glass;
    if ((b >= BLOCK_LINGOTE_COBRE && b <= BLOCK_LINGOTE_ACERO) ||
        (b >= BLOCK_ACERO_HEMATITA_MAGNETITA && b <= BLOCK_ACERO_PIRITA_LIMONITA))
        return Audio::StepMaterial::Metal;
    if (b == BLOCK_BRICKS || b == BLOCK_LADRILLO_BARRO || b == BLOCK_MORTERO || b == BLOCK_HORNO ||
        b == BLOCK_HORNO_ENCENDIDO || b == BLOCK_HORNO_ESTE || b == BLOCK_HORNO_SUR)
        return Audio::StepMaterial::Ceramic;               // barro cocido
    switch (b) {
        case BLOCK_STONE:
        case BLOCK_BASALTO:
        case BLOCK_COBBLESTONE:
        case BLOCK_BEDROCK:
            // Los minerales de veta sonaban aqui como piedra, que es lo que
            // eran por debajo. Retirados del juego.
            return Audio::StepMaterial::Stone;

        case BLOCK_SAND:
        case BLOCK_CLAY_SAND:
            return Audio::StepMaterial::Sand;

        case BLOCK_GRAVEL:
            return Audio::StepMaterial::Gravel;

        case BLOCK_WOOD:
        case BLOCK_PLANKS:
        case BLOCK_PLANKS_ENCINO:
        case BLOCK_PLANKS_OYAMEL:
        case BLOCK_PLANKS_OCOTE:
        case BLOCK_WOOD_ENCINO:
        case BLOCK_WOOD_OYAMEL:
        case BLOCK_WOOD_OCOTE:
        case BLOCK_WOOD_OCOTE_DENTRO:
        case BLOCK_RAMA_PINO:
        case BLOCK_RAMA_ENCINO:
        case BLOCK_RAMA_OYAMEL:
        case BLOCK_RAMA_OCOTE:
            return Audio::StepMaterial::Wood;

        case BLOCK_SNOW:
        case BLOCK_GRANIZO:
            return Audio::StepMaterial::Snow;

        case BLOCK_DIRT:
            return Audio::StepMaterial::Dirt;

        case BLOCK_LEAVES:
            return Audio::StepMaterial::Leaves;

        case BLOCK_GRASS:
        case BLOCK_TALLGRASS:
            return Audio::StepMaterial::Grass;

        default:
            // Todos los demas bloques, por familia: cada uno suena a lo que es.
            if (esHojaDeArbol(b)) return Audio::StepMaterial::Leaves;
            if (esTablon(b) || esTroncoDeArbol(b)) return Audio::StepMaterial::Wood;
            if (esRocaParaPico(b)) return Audio::StepMaterial::Stone;
            return Audio::StepMaterial::Grass;
    }
}


// ============================================================================
// ⭐ LA VOZ FISICA DE CADA BLOQUE (2026-12-12)
// ============================================================================
// PEDIDO: "mejores todos los sonidos, cada bloque con sus sonidos unicos".
// Antes la voz de un bloque salia SOLO de un dado (vozDeBloque(id)): unica,
// pero al azar -- el basalto podia sonar mas agudo que la caliza. Ahora manda
// lo que el bloque ES: densidad (grave y con cuerpo), dureza (brillo), si esta
// suelto (cola de escombro), si es hueco. El dado queda a media fuerza encima,
// para que dos bloques parecidos sigan sin sonar identicos.
//   rasgo    tono   brillo  cuerpo  cola
struct RasgoSonido { float tono = 1, brillo = 1, cuerpo = 1, cola = 1; };
inline RasgoSonido rasgoSonido(BlockType b) {
    switch (b) {
        // Rocas: de la mas densa a la mas porosa.
        case BLOCK_BEDROCK:     return { 0.72f, 0.80f, 1.35f, 0.80f };
        case BLOCK_BASALTO:     return { 0.82f, 0.85f, 1.25f, 0.90f };   // volcanica, densa y oscura
        case BLOCK_STONE:       return { 1.00f, 1.00f, 1.00f, 1.00f };
        case BLOCK_LIMESTONE:   return { 1.10f, 1.05f, 0.85f, 1.15f };   // caliza: porosa, se desmorona
        case BLOCK_COBBLESTONE: return { 0.96f, 1.08f, 1.00f, 1.35f };   // piedras sueltas que traquetean
        case BLOCK_PIRITA:      return { 1.15f, 1.20f, 0.90f, 1.00f };
        case BLOCK_PEDAZO_OBSIDIANA: case BLOCK_OBSIDIANA_AFILADA:
                                return { 1.25f, 1.30f, 0.80f, 1.10f };   // vidrio volcanico
        // Barro cocido.
        case BLOCK_BRICKS:          return { 1.00f, 1.00f, 1.00f, 1.00f };
        case BLOCK_LADRILLO_BARRO:  return { 0.92f, 0.90f, 1.05f, 1.05f };
        case BLOCK_MORTERO:         return { 1.05f, 0.85f, 0.90f, 1.10f };
        case BLOCK_HORNO: case BLOCK_HORNO_ENCENDIDO: case BLOCK_HORNO_ESTE: case BLOCK_HORNO_SUR:
                                    return { 0.85f, 0.92f, 1.30f, 1.00f };   // hueco: retumba
        // Metales: el cobre es calido, el laton y el acero brillan.
        case BLOCK_LINGOTE_COBRE:   return { 0.90f, 0.95f, 1.05f, 1.00f };
        case BLOCK_LINGOTE_ZINC:    return { 1.05f, 0.95f, 0.95f, 0.90f };
        case BLOCK_LINGOTE_LATON:   return { 1.10f, 1.10f, 1.00f, 1.10f };
        case BLOCK_LINGOTE_HIERRO:  return { 0.95f, 0.90f, 1.15f, 1.00f };
        case BLOCK_LINGOTE_ACERO:   return { 1.05f, 1.15f, 1.10f, 1.15f };
        // Lo mojado: mas oscuro y con menos cola.
        case BLOCK_SAND_MOJADA:     return { 0.95f, 0.80f, 1.10f, 0.80f };
        case BLOCK_GRASS_MOJADA:    return { 0.95f, 0.85f, 1.05f, 0.90f };
        case BLOCK_DIRT_MOJADA:     return { 0.92f, 0.85f, 1.10f, 0.90f };
        case BLOCK_CLAY_SAND:       return { 0.95f, 0.90f, 1.05f, 0.95f };
        case BLOCK_CLAY:            return { 1.05f, 1.00f, 0.95f, 0.90f };
        default: break;
    }
    if (b >= BLOCK_ACERO_HEMATITA_MAGNETITA && b <= BLOCK_ACERO_PIRITA_LIMONITA)
        return { 1.02f + 0.02f * (float)(b - BLOCK_ACERO_HEMATITA_MAGNETITA), 1.15f, 1.10f, 1.15f };
    // Maderas: duras (mezquite, guayacan, encino, palo de rosa, campeche,
    // parkinsonia) mas agudas y brillantes; blandas (oyamel y pinos) mas sordas.
    if (esTroncoDeArbol(b) || esTablon(b)) {
        RasgoSonido r = esTroncoDeArbol(b) ? RasgoSonido{ 0.88f, 0.95f, 1.20f, 0.95f }   // tronco: macizo
                                           : RasgoSonido{ 1.06f, 1.02f, 0.95f, 1.10f };  // tablon: mas hueco
        switch (b) {
            case BLOCK_WOOD_MEZQUITE: case BLOCK_PLANKS_MEZQUITE: case BLOCK_WOOD_GUAYACAN: case BLOCK_PLANKS_GUAYACAN:
            case BLOCK_WOOD_DALBERGIA: case BLOCK_PLANKS_DALBERGIA: case BLOCK_WOOD_CAMPECHE: case BLOCK_PLANKS_CAMPECHE:
            case BLOCK_WOOD_ENCINO: case BLOCK_PLANKS_ENCINO: case BLOCK_WOOD_PARKINSONIA: case BLOCK_PLANKS_PARKINSONIA:
                r.tono *= 1.12f; r.brillo *= 1.12f; break;
            case BLOCK_WOOD_OYAMEL: case BLOCK_PLANKS_OYAMEL: case BLOCK_WOOD_PATULA: case BLOCK_PLANKS_PATULA:
            case BLOCK_WOOD_PSEUDOSTROBUS: case BLOCK_PLANKS_PSEUDOSTROBUS: case BLOCK_WOOD_ALTURAS: case BLOCK_PLANKS_ALTURAS:
                r.tono *= 0.94f; r.brillo *= 0.90f; break;
            default: break;
        }
        return r;
    }
    return {};
}

// El bloque que de verdad suena (el mismo criterio que idDeVoz).
inline BlockType bloqueQueSuena(BlockType b) {
    b = plantaSeca(b);
    if (Formas::esPieza(b)) b = Formas::materialBloque(b);
    if (esNivelParcial(b)) b = bloqueBaseDe(b);
    else if (esCeldaDeCapas(b)) b = bloqueBaseDe(materialAbajo(b));
    return b;
}

// La voz con la que suena: lo que el bloque ES, y su dado a media fuerza.
inline Audio::VozDeBloque vozDeBloqueReal(BlockType b) {
    const Audio::VozDeBloque d = Audio::vozDeBloque(idDeVoz(b));
    const RasgoSonido r = rasgoSonido(bloqueQueSuena(b));
    Audio::VozDeBloque v;
    v.tono   = (1.0f + (d.tono - 1.02f) * 0.5f) * r.tono;
    v.brillo = (1.0f + (d.brillo - 1.00f) * 0.5f) * r.brillo;
    v.cuerpo = (1.0f + (d.cuerpo - 1.00f) * 0.5f) * r.cuerpo;
    v.peso   = d.peso;
    v.cola   = (1.0f + (d.cola - 1.025f) * 0.5f) * r.cola;
    return v;
}

// ============================================================================
// ⭐ LA DENSIDAD DE UN ITEM SUELTO (2026-12-13, ver Chapuzon.h)
// ============================================================================
// PEDIDO: "un nuevo parametro de items que calcular, su densidad y peso". Un
// bloque usa la de su material (Fisica::densidadDe: granito 2650, pino 449...).
// Lo que no es un bloque se mira por lo que es: una herramienta es mango de
// madera con cabeza de piedra o metal; un lingote, metal macizo; la fruta y la
// carne de planta, casi agua.
inline float densidadDeItem(BlockType t) {
    if (t >= BLOCK_LINGOTE_COBRE && t <= BLOCK_LINGOTE_ACERO) return t == BLOCK_LINGOTE_ZINC ? 7140.0f : 8000.0f;
    if (t >= BLOCK_ACERO_HEMATITA_MAGNETITA && t <= BLOCK_ACERO_PIRITA_LIMONITA) return 7850.0f;
    if (t == BLOCK_HACHA_COBRE || t == BLOCK_PICO_COBRE || t == BLOCK_MARTILLO_COBRE) return 2600.0f;   // mango + cabeza de cobre
    if (esHerramientaGastable(t)) return 1350.0f;                     // mango de madera + cabeza de piedra
    if (t == BLOCK_STICK || isRama(t)) return 600.0f;
    if (t == BLOCK_PINA_PINO) return 520.0f;                          // la pina seca flota
    if (t == BLOCK_HOJA_ARBOL) return 650.0f;                         // la hoja flota
    if (t == BLOCK_HILO_IXTLE) return 1300.0f;
    if (t == BLOCK_GLASS) return 2500.0f;
    if (t == BLOCK_COAL_ITEM) return 1350.0f;
    if (t == BLOCK_CENIZA || t == BLOCK_CAL || t == BLOCK_DIRT_POWDER) return 900.0f;   // polvo: flota un rato
    if (esTuna(t)) return 960.0f;
    if (esHojaDeArbol(t)) return 650.0f;
    return Fisica::densidadDe(t);
}
// La salpicadura (definida con la espuma, mas abajo).
void chapuzonEn(float x, float y, float z, const Chapuzon::Cuerpo& c, float velocidadMs);

// Colocar, golpear o romper un bloque: suena con su material y con SU voz.
inline void sonarBloque(Audio::GestoBloque gesto, BlockType b, float volumen) {
    if (b == BLOCK_AIR || !g_audioListo.load() || !g_audioMixer.isReady()) return;
    volumen *= opF(Opciones::GOLPES_VOLUMEN);          // SONIDO > GOLPES Y BLOQUES
    if (volumen <= 0.0f) return;
    g_sonidosBloque.sonar(g_audioMixer, gesto, blockToStepMaterial(b), vozDeBloqueReal(b), volumen);
}

// ----------------------------------------------------------------------------
// SINCRONIZACIÓN TRAS UN TELETRANSPORTE
// ----------------------------------------------------------------------------
// El motor mueve player.position directamente en varios sitios (spawn seguro,
// carga de mundo, rescate anti-void). El controlador debe ADOPTAR esa posición;
// si no, seguiría simulando desde la anterior y en el siguiente frame
// devolvería al jugador al punto de partida, deshaciendo el teletransporte.
//
// Llamar SIEMPRE después de escribir player.position a mano.
// Se declara aquí y se define tras GameState (que aún no está completo).
void syncControllerFromPlayer();

// Forward declaration
struct GameState;

// ⭐ SISTEMA DE TIRAR ITEMS: Tirar el item seleccionado con Q (como Minecraft)
void dropSelectedItem(GameState* state);  // Declaración forward

// `durmiendo` llega por PARAMETRO y no se lee de g_gameState porque en este
// punto del archivo GameState todavia no esta definido (solo declarado). Es la
// misma razon por la que `keys` y `player` tambien vienen por parametro.
//
// Y `menuAbierto` llega por la misma via y por la misma razon: dice si el
// inventario o la pausa estan abiertos, para que SHIFT y CTRL no lleguen al
// personaje mientras el jugador esta usando un menu. Ver la nota de
// "CON EL INVENTARIO ABIERTO, SHIFT NO AGACHA" mas abajo.
inline void updatePlayerPhysics(Player& player, World& world, float deltaTime,
                         bool keys[256], bool durmiendo,
                         bool menuAbierto = false) {
    // ========================================================================
    // DELEGACION AL CHARACTER CONTROLLER MODULAR
    // ========================================================================
    // Esta funcion conserva su firma original para no tocar el punto de
    // llamada del game loop, pero ya NO implementa fisica: traduce el estado
    // de teclado al InputManager, avanza el PlayerController (que integra con
    // pasos de tiempo FIJOS) y copia el resultado al struct Player heredado.
    //
    // La fisica antigua (asignacion directa de velocidad, integracion con dt
    // variable, sin aceleracion ni friccion) queda sustituida por:
    //   MovementSystem  - aceleracion/friccion exponencial independiente del FPS
    //   GravitySystem   - gravedad asimetrica configurable
    //   JumpSystem      - altura derivada de la fisica, coyote time, buffer
    //   CollisionSystem - resolucion por eje, step-up, deslizamiento
    //   PhysicsSystem   - acumulador de tiempo fijo (120 Hz)
    if (g_playerController == nullptr) return;

    // El mundo puede haber cambiado (cargar/crear partida).
    if (g_worldQuery) g_worldQuery->setWorld(&world);

    PlayerSys::InputManager& im = g_playerController->getInput();

    // ---- RELOJ PARA LA DETECCIÓN DE DOBLE TOQUE ----
    // Debe fijarse ANTES de setForward(), que es quien mide el intervalo
    // entre los dos toques de W.
    im.setTime(glfwGetTime());

    // ---- DURMIENDO NO SE ANDA ----
    //
    // Se corta la INTENCION, no la fisica: la gravedad y las colisiones siguen
    // corriendo, asi que el jugador se queda apoyado en el suelo como debe. Si
    // se cortara la simulacion entera, dormir en el borde de un saliente lo
    // dejaria flotando.
    //
    // El corte se aplica al leer el teclado, mas abajo, para que ninguna tecla
    // llegue a registrarse: asi tampoco se acumula un salto en el buffer que
    // se dispararia al despertar.

    // ---- TRADUCIR TECLADO -> INTENCION ----
    // El motor mantiene keys[] en minusculas (ver keyCallback).
    im.setForward(!durmiendo && keys[(unsigned char)'w']);
    im.setBack   (!durmiendo && keys[(unsigned char)'s']);
    im.setLeft   (!durmiendo && keys[(unsigned char)'a']);
    im.setRight  (!durmiendo && keys[(unsigned char)'d']);
    const bool espacioPulsado = !durmiendo && keys[(unsigned char)' '];

    // SHIFT y CTRL se consultan directamente porque no estan en keys[].
    GLFWwindow* win = glfwGetCurrentContext();
    bool shiftDown = false, ctrlDown = false;
    if (win) {
        shiftDown = (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT)   == GLFW_PRESS) ||
                    (glfwGetKey(win, GLFW_KEY_RIGHT_SHIFT)  == GLFW_PRESS);
        ctrlDown  = (glfwGetKey(win, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) ||
                    (glfwGetKey(win, GLFW_KEY_RIGHT_CONTROL)== GLFW_PRESS);
    }

    // ========================================================================
    // ⭐ CON EL INVENTARIO ABIERTO, SHIFT NO AGACHA
    // ========================================================================
    // BUG REPORTADO: al estar en el inventario y pulsar SHIFT, el personaje se
    // agachaba detras del menu.
    //
    // POR QUE SE ESCAPABA ESTA TECLA Y NO LAS DEMAS. El resto del movimiento
    // (WASD, salto) pasa por `keys[]`, y `keyCallback` tiene esta guarda:
    //
    //     if (isPaused || inventoryOpen) return;   // no procesar movimiento
    //
    // asi que esas teclas ni llegan a registrarse. Pero SHIFT y CTRL NO estan
    // en keys[]: se leen aqui directamente con glfwGetKey, que pregunta al
    // sistema operativo por el estado fisico del teclado. Esa via se salta la
    // guarda entera.
    //
    // Y SHIFT es justo la tecla que MAS se usa dentro de un inventario: es el
    // modificador de "mover la pila entera" en cualquier juego del genero. O
    // sea que el jugador lo pulsa constantemente mientras ordena cosas, y el
    // personaje se agachaba cada vez.
    //
    // ⚠️ CTRL ENTRA TAMBIEN. Tiene el mismo problema por la misma via -- se
    // lee igual y tampoco esta en keys[] -- y correr con el inventario abierto
    // es igual de absurdo que agacharse. Arreglar solo SHIFT dejaria la mitad
    // del fallo en pie.
    //
    // La pausa ya paraba el juego entero, asi que ahi no se notaba; se incluye
    // de todas formas por coherencia con la guarda de keyCallback.
    // La regla vive en player/TeclasDeMenu.h. Las dos teclas pasan por la
    // MISMA funcion a proposito: cuando el filtro se escribe dos veces, tarde
    // o temprano una de las dos se queda sin actualizar.
    shiftDown = PlayerSys::teclaParaElPersonaje(shiftDown, menuAbierto, false);
    ctrlDown  = PlayerSys::teclaParaElPersonaje(ctrlDown,  menuAbierto, false);

    // CTRL = correr, SHIFT = agacharse (convencion estandar de sandbox voxel).
    // En vuelo, SHIFT desciende.

    // SHIFT y ESPACIO como interruptores de postura (ver player/Postura.h):
    // SHIFT de pie -> agachado -> tumbado; ESPACIO tumbado -> agachado -> de
    // pie, y solo salta si ya esta de pie. Volando, nadando o en la escalera
    // SHIFT se mantiene, como siempre, para bajar.
    {
        static PlayerSys::ControlPostura postura;
        const PlayerSys::MovementState& ms = g_playerController->getState();
        const bool libre = !player.isFlying && !ms.isInWater && !ms.isOnLadder;
        // CTRL tocado una vez pone el sigilo; mantenido con W, corre.
        const PlayerSys::ControlPostura::Salida sal =
            postura.avanzar(!durmiendo && shiftDown, espacioPulsado, libre,
                            !durmiendo && ctrlDown, !durmiendo && keys[(unsigned char)'w'],
                            glfwGetTime());
        im.setJump(sal.saltar);
        im.setCrouch(sal.agachar);
        im.setProne(sal.tumbar);
        im.setSprint(sal.correr);
        im.setSigilo(sal.sigilo);
        im.setInspeccion(sal.inspeccion);
    }

    // ---- MANTENER SINCRONIZADO EL MODO VUELO ----
    // La tecla V la gestiona keyCallback sobre player.isFlying.
    //
    // ⭐ Y EN SUPERVIVENCIA NO SE VUELA, PASE LO QUE PASE.
    //
    // La tecla V ya lo impide, pero eso solo cubre la via normal. El vuelo
    // podia llegar aqui heredado de OTRO MUNDO: salir volando de un creativo,
    // crear uno de supervivencia, y seguir volando -- que es el bug reportado.
    //
    // Esta guarda corre cada frame y cierra la clase entera de fallo: da igual
    // como se colara el vuelo, en supervivencia se apaga. Es la red; el reseteo
    // al entrar al mundo es la correccion de fondo.
    if (g_modoJuegoActual != 1 && player.isFlying) {
        player.isFlying = false;
    }

    if (player.isFlying != g_playerController->isFlying()) {
        g_playerController->setFlying(player.isFlying);
    }

    // ---- AVANZAR LA SIMULACION ----
    g_playerController->update(deltaTime);

    // ---- COPIAR EL RESULTADO AL STRUCT HEREDADO ----
    PlayerSys::pushToEngine(*g_playerController, player);
}

// ============================================================================
// GAME STATE
// ============================================================================

enum PauseMenuState {
    PAUSE_MENU_MAIN,
    PAUSE_MENU_GRAPHICS,
    PAUSE_MENU_SENSITIVITY,
    // Las pantallas de dentro del menu de 20 botones (ver ui/MenuPausa.h).
    // Van AL FINAL: el menu principal reutiliza GRAPHICS y SENSITIVITY para
    // sus propios submenus y los compara por valor.
    PAUSE_MENU_ESTADISTICAS,
    PAUSE_MENU_LOGROS,
    PAUSE_MENU_BUGS,
    PAUSE_MENU_INFO_MUNDO,
    PAUSE_MENU_CONTROLES,
    PAUSE_MENU_ACERCA
};

enum GameScreenState {
    SCREEN_MAIN_MENU,         // Menú principal
    SCREEN_WORLD_SELECT,      // Selección de mundos
    SCREEN_WORLD_CREATE,      // ⭐⭐⭐ NUEVA: Configuración de nuevo mundo
    SCREEN_LOADING,           // Pantalla de carga
    SCREEN_IN_GAME            // Jugando
};

// ⭐⭐⭐ ESTRUCTURA DE INFORMACIÓN DE MUNDO (MEJORADO - Inspirado en Minecraft level.dat pero MEJOR) ⭐⭐⭐
struct WorldInfo {
    // Información básica
    std::string name;
    std::string folderPath;

    // Timestamps
    long long creationDate;    // ⭐ NUEVO: Cuándo se creó el mundo
    long long lastPlayed;      // Cuándo se jugó por última vez

    // Estadísticas de juego
    float totalPlaytime;       // ⭐ NUEVO: Tiempo total jugado en segundos
    long long worldSizeBytes;  // ⭐ NUEVO: Tamaño del mundo en bytes

    // ⭐ HORA DEL MUNDO, INDEPENDIENTE DEL TIEMPO JUGADO
    //
    // Antes el ciclo de dia y noche se sacaba de totalPlaytime, y eso ataba
    // dos cosas que no tienen por que ir juntas: los corazones que se ganan
    // por hora jugada y la hora que es en el mundo.
    //
    // Ahora cada mundo lleva SU reloj: se guarda aqui, se carga de aqui y
    // avanza solo mientras se juega EN ESE mundo. Dos partidas distintas
    // pueden estar a horas distintas, como debe ser.
    //
    // Se mide en segundos desde la medianoche del dia 0 del mundo.
    double worldTime;

    // Información del mundo
    unsigned int seed;         // ⭐ NUEVO: Semilla del mundo (para mostrar en UI)
    std::string versionCreated;// ⭐ NUEVO: Versión con la que se creó

    // Punto de spawn del mundo (no del jugador)
    int spawnX, spawnY, spawnZ; // ⭐ NUEVO: Spawn point del mundo

    // Futuro: Game mode, difficulty, etc.
    int gameMode;              // ⭐ NUEVO: 0=Survival, 1=Creative, 2=Adventure

    // ⭐ El mundo empieza a las 06:00, con el sol saliendo. Ver
    // HORA_DE_INICIO, mas abajo, para por que a esa hora y no a las 00:00.
    WorldInfo() : name(""), folderPath(""), creationDate(0), lastPlayed(0),
                  totalPlaytime(0), worldSizeBytes(0), worldTime(7.0*60.0),
                  seed(0),
                  versionCreated("1.0.0"), spawnX(0), spawnY(128), spawnZ(0),
                  gameMode(0) {}

    WorldInfo(const std::string& n, const std::string& path, long long time)
        : name(n), folderPath(path), creationDate(time), lastPlayed(time),
          totalPlaytime(0), worldSizeBytes(0), worldTime(7.0*60.0), seed(0),
          versionCreated("1.0.0"), spawnX(0), spawnY(128), spawnZ(0),
          gameMode(0) {}
};

// La carpeta de un mundo de la lista (el ultimo tramo de su ruta): lo que lo
// identifica. Su `name` es solo el titulo, y puede repetirse o cambiar.
inline std::string carpetaDe(const WorldInfo& w) {
    return std::filesystem::path(w.folderPath).filename().string();
}

struct Button {
    float x, y, width, height;
    const char* text;
    bool isHovered;

    Button() : x(0), y(0), width(0), height(0), text(""), isHovered(false) {}

    Button(float x, float y, float w, float h, const char* txt)
        : x(x), y(y), width(w), height(h), text(txt), isHovered(false) {}

    bool contains(float mouseX, float mouseY) const {
        const bool dentro = mouseX >= x && mouseX <= x + width &&
                            mouseY >= y && mouseY <= y + height;
        if (dentro && width > 0.0f) ratonSobreBoton();   // para el clic (ClicBoton.h)
        return dentro;
    }
};

// ============================================================================
// ADAPTADOR DEL MUNDO PARA LA FAUNA
// ============================================================================
// Traduce las preguntas de la fauna a las consultas que el motor ya sabe
// responder. Es la misma idea que EngineAdapter.h hace con la fisica del
// jugador: una capa delgada para que el sistema de fauna NO conozca World.
//
// Gracias a esto, toda la fauna se testea contra un mundo sintetico sin
// arrancar OpenGL — que es exactamente lo que pide 01_ARQUITECTURA con su
// principio de inversion de dependencias.
class AdaptadorMundoFauna : public Fauna::IPecariMundo {
private:
    TerrainGen::WorldGeneratorAAA* gen;
    World* mundo;   // puede ser nullptr: ver esSolido

public:
    AdaptadorMundoFauna(TerrainGen::WorldGeneratorAAA* g, World* w = nullptr)
        : gen(g), mundo(w) {}

    // ========================================================================
    // ⭐⭐ LA ALTURA SALE DEL MUNDO REAL, NO DEL RELIEVE GENERADO
    // ========================================================================
    // DOS BUGS QUE ESTO CIERRA, Y LOS DOS TENIAN LA MISMA CAUSA:
    //
    //   "los pecaris FLOTAN cuando caminan en niveles del 1 al 3 o 4"
    //   "cuando caminan por una cueva expuesta NO CAEN"
    //
    // Esto devolvia `GetTerrainHeight`, que es la altura del RELIEVE GENERADO:
    // una consulta de ruido que no sabe nada de lo que hay de verdad en el
    // mundo. Para ella no existen:
    //
    //   - los NIVELES PARCIALES. Una capa de 3/8 le llega al animal al
    //     tobillo, pero el terreno base sigue estando donde estaba: el pecari
    //     se posaba a la altura del bloque ENTERO y quedaba flotando sobre la
    //     losa. Justo los niveles 1 a 4, como se reporto -- del 5 en adelante
    //     `esSolido` ya los cuenta como suelo y el efecto se disimula.
    //
    //   - las CUEVAS. Un hueco excavado bajo tierra no cambia el ruido del
    //     relieve, asi que seguia diciendo "el suelo esta arriba". El animal
    //     caminaba sobre el techo de la cueva como si el agujero no existiera.
    //
    //   - y lo que CONSTRUYE el jugador, por lo mismo.
    //
    // Ahora se busca el suelo REAL bajando desde la posicion del animal con
    // `esSolido`, que SI entiende niveles, vegetacion y cuevas (y que ya se
    // arreglo en su dia por este mismo motivo). El relieve generado se
    // conserva solo como respaldo: fuera de los chunks cargados no hay bloques
    // que mirar, y es lo unico que se puede contestar.
    //
    // ⚠️ EL BARRIDO ESTA ACOTADO. Sin tope, una consulta sobre una columna de
    // aire recorreria los 512 bloques de alto del mundo. 24 cubre de sobra
    // cualquier caida que un animal pueda dar sin morirse, y por debajo de eso
    // se cae de verdad -- que es lo que debe pasar al asomarse a una sima.
    // ⚠️⚠️ CONTRATO: DEVUELVE LA SUPERFICIE PISABLE, NO EL INDICE DEL BLOQUE.
    //
    // O sea la Y donde se apoyan las pezunas. Sobre un bloque entero en y=64
    // eso es 65.0; sobre media losa en y=64, 64.5.
    //
    // ESTO CAMBIO Y ROMPIO A SUS CUATRO LLAMANTES. Antes devolvia
    // `GetTerrainHeight`, que es el INDICE del ultimo bloque solido, y todos
    // sus llamantes le sumaban 1 para obtener la superficie. Al pasar a
    // devolver ya la superficie, ese `+1` heredado convirtio el suelo en un
    // bloque de aire: el animal caminaba flotando un bloque por encima de la
    // hierba, con las patas colgando -- exactamente lo que se reporto.
    //
    // El `+1` ya esta quitado de los cuatro sitios. Quien anada un llamante
    // nuevo: NO sumes nada, esto ya es la superficie.
    float alturaSuelo(int x, int z) const override {
        if (!gen) return 64.0f;

        // OJO: GetTerrainHeight da el INDICE del ultimo solido, asi que su
        // superficie esta un bloque mas arriba. Se convierte aqui para que el
        // respaldo cumpla el mismo contrato que el camino normal -- si no, un
        // animal fuera de los chunks cargados se hundiria medio cuerpo.
        const int idxBase = gen->GetTerrainHeight(x, z);
        const float base  = (float)idxBase + 1.0f;

        if (mundo == nullptr) return base;

        // Solo dentro de lo cargado: fuera no hay bloques que consultar.
        const Vec3i cp = mundo->worldToChunkPos(
            Vec3((float)x, base, (float)z));
        if (mundo->getChunk(cp) == nullptr) return base;

        // Se empieza un poco POR ENCIMA del relieve, para no perderse lo que
        // el jugador haya construido sobre el terreno.
        constexpr int ARRIBA = 6;
        constexpr int ABAJO  = 24;

        // Se barre desde el INDICE del relieve, no desde su superficie: lo que
        // se busca son bloques, y `idxBase` es el ultimo solido conocido.
        const int desde = idxBase + ARRIBA;
        const int hasta = idxBase - ABAJO;

        for (int y = desde; y >= hasta && y > 0; --y) {
            // ⭐ LOS NIVELES BAJOS (1 a 4) TAMBIEN SON SUELO.
            //
            // `esSolido` no los cuenta --no estorban el paso, se suben--, y
            // por eso el barrido los atravesaba y posaba al animal en el
            // bloque de DEBAJO: el cuerpo quedaba hundido en la losa.
            // Se pisan: la superficie es su cara de arriba.
            const BlockType bn = mundo->getBlock(x, y, z);
            if (esNivelParcial(bn)) return (float)y + alturaDe(bn);
            if (!esSolido(x, y, z)) continue;

            // Encontrado el primer bloque solido bajando. La superficie que
            // pisa el animal es su CARA DE ARRIBA.
            //
            // ⭐ Y SI ES UN NIVEL PARCIAL, esa cara no esta en y+1 sino mas
            // abajo: media losa llega a y+0.5. Devolver y+1 es exactamente lo
            // que hacia flotar al animal.
            const BlockType b = mundo->getBlock(x, y, z);
            if (esNivelParcial(b)) return (float)y + alturaDe(b);

            return (float)y + 1.0f;
        }

        // Nada solido en todo el barrido: se responde el relieve base, que es
        // lo que hacia antes. Un animal aqui esta cayendo, y eso es correcto.
        return base;
    }

    TerrainGen::BiomeType biomaEn(int x, int z) const override {
        if (!gen) return TerrainGen::BIOME_PLAINS;
        return gen->GetBiomeAt(x, z);
    }

    float pendienteEn(int x, int z) const override {
        if (!gen) return 0.0f;
        return gen->GetColumnData(x, z).slope;
    }

    // ========================================================================
    // ⭐ ¿HAY ALGO SOLIDO AQUI? AHORA SE MIRA EL MUNDO DE VERDAD
    // ========================================================================
    // ESTE ERA EL BUG DE "EL PECARI ATRAVIESA LOS BLOQUES".
    //
    // Antes esto era una sola linea:
    //
    //     return (float)y < alturaSuelo(x, z);
    //
    // O sea: "es solido si esta por debajo de la superficie del TERRENO
    // GENERADO". Eso convierte en invisible todo lo que no sea relieve base:
    //
    //   - Lo que construye el JUGADOR. Una casa de piedra no existia para el
    //     animal: la cruzaba como si fuera aire.
    //   - Los arboles, el nopal, el maguey: estan POR ENCIMA de la superficie.
    //   - Y al reves, las CUEVAS daban falso positivo: un hueco bajo tierra se
    //     reportaba como roca maciza.
    //
    // Ahora se consulta el chunk. Y con dos matices que el motor ya sabe y la
    // fauna ignoraba por completo:
    //
    //   NIVELES PARCIALES. Una capa de tierra de 3/8 no es un cubo: si se
    //   tratara como macizo, el animal chocaria contra una losa que en
    //   pantalla le llega al tobillo.
    //
    //   VEGETACION. La hierba, las flores y las pencas se atraviesan. Que un
    //   pecari no pueda cruzar un matojo seria peor que el bug original --
    //   ademas de que el nopal es su comida.
    //
    // FUERA DE LOS CHUNKS CARGADOS se vuelve a la altura del terreno. No es
    // una concesion: es lo unico que se puede contestar, porque ahi no hay
    // bloques que mirar. Los animales lejanos siguen sin caerse del mundo, y
    // los cercanos --que son los que el jugador ve-- chocan de verdad.
    bool esSolido(int x, int y, int z) const override {
        if (mundo != nullptr) {
            const BlockType b = mundo->getBlock(x, y, z);

            if (b != BLOCK_AIR) {
                // Lo que se atraviesa no frena a nadie.
                if (esAguaCualquiera(b) || b == BLOCK_LAVA) return false;
                if (isCrossSprite(b)) return false;

                // Una capa parcial solo estorba si es lo bastante alta. El
                // corte en la mitad es el mismo criterio que usa el resto del
                // motor para decidir si una loncha "cuenta" como suelo.
                if (esNivelParcial(b)) return nivelDe(b) > 4;

                return true;
            }

            // Aire de verdad DENTRO de un chunk cargado: no hay nada. Esto es
            // lo que abre las cuevas y los interiores.
            //
            // Se distingue "aire de verdad" de "chunk que no esta cargado"
            // porque getBlock devuelve AIRE en los dos casos, y confundirlos
            // haria que el animal cayera por el mundo al asomarse al borde de
            // lo cargado.
            const Vec3i cp = mundo->worldToChunkPos(
                Vec3((float)x, (float)y, (float)z));
            if (mundo->getChunk(cp) != nullptr) return false;
        }

        // Sin mundo o fuera de lo cargado: el relieve base es lo unico que hay.
        return (float)y < alturaSuelo(x, z);
    }

    // Cuanto de la celda ocupa lo que hay, desde abajo: 0 libre, 1 macizo, y
    // la altura del nivel si es una losa. Es lo que usa el cadaver para
    // apoyarse SOBRE los niveles en vez de colarse en ellos.
    float alturaCelda(int x, int y, int z) const override {
        if (mundo != nullptr) {
            const BlockType b = mundo->getBlock(x, y, z);
            if (esNivelParcial(b)) return alturaDe(b);
        }
        return esSolido(x, y, z) ? 1.0f : 0.0f;
    }
};

// El mundo visto por los colibries (fauna/Colibri.h). A nivel de archivo porque
// lo usan su actualizacion (actualizarFauna) y el GENERADOR del creativo, que
// suelta uno a mano (placeBlock).
struct AdaptadorColibri : Colibries::IMundo {
    World* w = nullptr; TerrainGen::WorldGeneratorAAA* g = nullptr;
    BlockType bloque(int x, int y, int z) const override { return w->getBlock(x, y, z); }
    bool cargado(int x, int z) const override {
        Chunk* c = w->getChunk(w->worldToChunkPos(Vec3((float)x, 0.0f, (float)z)));
        return c != nullptr && c->isGenerated;
    }
    int sueloEn(int x, int z) const override {
        const int h = g ? g->GetTerrainHeight(x, z) : 64;
        for (int y = h + 14; y > h - 24 && y > 0; --y)
            if (Colibries::solido(w->getBlock(x, y, z))) return y;
        return -1;
    }
    // El habitat de cada especie (tabla de fauna/Colibri.h).
    int bioma(int x, int z) const override { return g ? (int)g->GetBiomeAt(x, z) : -1; }
    // EL TIEMPO (2026-12-17, la vida de los colibries): la temperatura del
    // sitio en la escala del jugador (-5..+5, player/Temperatura.h) pasada a
    // grados: T = 20 + 4 x ambiente (~0..40 C; ESTIMADO). A cielo abierto.
    float temperaturaC(float, float y, float, float hora) const override {
        TemperaturaJugador::Entorno e;
        e.bioma = g_clima.lugar.temperatura; e.hora = hora; e.altura = y; e.cielo = 1.0f;
        e.lluvia = aguaAqui(); e.nieve = nieveAqui(); e.viento = g_clima.p.viento; e.nubes = g_clima.p.cobertura;
        return 20.0f + 4.0f * TemperaturaJugador::ambiente(e);
    }
    float lluvia() const override { return aguaAqui(); }
    float viento() const override { return g_clima.p.viento; }
};

struct GameState {
    Player player;
    World world;
    ParticleSystem particles;
    Inventory inventory;
    CraftingGrid craftingGrid;      // ⭐⭐⭐ Grid de crafteo 3x3
    CraftingSystem craftingSystem;  // ⭐⭐⭐ Sistema de recetas
    InventorySlot craftingResult;   // ⭐⭐⭐ Slot de resultado del crafteo
    InventorySlot heldSlot;         // ⭐⭐⭐ Item que el jugador tiene en el cursor
    std::vector<ItemEntity> items;

    // ------------------------------------------------------------------------
    // FAUNA
    // ------------------------------------------------------------------------
    // Puntero y no valor porque necesita la seed del mundo, que no se conoce
    // hasta cargar o crear la partida. Se construye en iniciarFauna().
    std::unique_ptr<Fauna::MundoPecaries> pecaries;
    Colibries::Mundo colibries;   // ⭐ los colibries (fauna/Colibri.h); no se guardan, se re-derivan

    // Acumulador de tiempo de juego, en segundos. Lo consume la ventana
    // temporal de la repoblacion, que es lo que impide farmear pecaries
    // recargando el mismo chunk.
    double tiempoJuegoFauna = 0.0;
    bool keys[256];
    double lastMouseX;
    double lastMouseY;
    bool firstMouse;
    bool cursorLocked;
    bool isPaused;
    bool inventoryOpen;
    PauseMenuState pauseMenuState;
    GameScreenState screenState;  // Estado actual de la pantalla

    // Sistema de mundos
    std::vector<WorldInfo> savedWorlds;
    // ⭐ currentWorldName es la CARPETA del mundo abierto (saves/<esto>): su
    // identidad, que no cambia nunca. Lo que el jugador ve y puede cambiar
    // cuando quiera es currentWorldTitle (ver WorldName::limpiarTitulo).
    std::string currentWorldName;
    std::string currentWorldTitle;
    std::string avisoNombre;             // por que no se guardo el nombre que se escribio
    bool renombrandoEnPausa = false;     // el cuadro de CAMBIAR NOMBRE, en la pausa

    // ⭐ MODO DE JUEGO DEL MUNDO ACTUAL: 0=Survival, 1=Creative, 2=Adventure
    // Se lee del level.dat al entrar al mundo. Antes se leía en una variable
    // local que se perdía, así que en tiempo de juego no había forma de saber
    // el modo (y por eso la tecla V permitía volar también en supervivencia).
    int currentGameMode = 0;

    // ========================================================================
    // SISTEMA DE VIDA (SUPERVIVENCIA)
    // ========================================================================
    // Primera version: la barra de corazones EXISTE y se ve, pero todavia no
    // hace nada. No hay dano ni muerte: el jugador gana un corazon por cada
    // hora jugada y ya esta. Es el cimiento sobre el que se montara el dano
    // mas adelante, y de momento sirve para que el HUD ya tenga su sitio.
    //
    // La vida se guarda en MEDIOS corazones porque las texturas incluyen la
    // mitad: asi el sistema ya soporta 1/2 sin cambiar el formato cuando se
    // añada el dano.
    static constexpr int MEDIOS_POR_CORAZON = 2;
    static constexpr int CORAZONES_INICIALES = 1;
    static constexpr int CORAZONES_MAX = 20;      // tope de la fila del HUD

    int vidaMedios = CORAZONES_INICIALES * MEDIOS_POR_CORAZON;
    int vidaMaxMedios = CORAZONES_INICIALES * MEDIOS_POR_CORAZON;

    // Tiempo jugado EN ESTE MUNDO, en segundos. De aqui salen los corazones:
    // uno por hora. Se acumula solo dentro de la partida, no en los menus.
    double tiempoJugadoSegundos = 0.0;

    int selectedWorldIndex;
    bool isEditingWorldName;
    std::string editingWorldNewName;
    bool confirmingDelete;  // Estado de confirmación de borrado

    // Botones del menú principal
    Button btnMundosSolitarios;
    Button btnOpciones;
    Button btnSalir;
    Button btnAvatar;

    // Botones de selección de mundos
    Button btnCrearMundo;
    Button btnVolverMenu;
    std::vector<Button> worldButtons;

    // Botones de gestión de mundos (solo visibles cuando hay un mundo seleccionado)
    Button btnJugarMundo;
    Button btnEditarMundo;
    Button btnBorrarMundo;
    Button btnRespaldoMundo;

    // Botones de edición de nombre (solo visibles en modo edición)
    Button btnGuardarNombre;
    Button btnCancelarEdicion;

    // ⭐⭐⭐ NUEVA PANTALLA: Configuración de creación de mundo
    std::string newWorldName;           // Nombre del nuevo mundo
    std::string newWorldSeed;           // Semilla del nuevo mundo (texto)
    int newWorldGameMode;               // 0=Survival, 1=Creative
    bool isEditingNewWorldName;         // Si está editando el nombre
    bool isEditingNewWorldSeed;         // Si está editando la semilla
    Button btnCreateWorldConfirm;       // Botón "Crear Mundo"
    Button btnCreateWorldCancel;        // Botón "Cancelar"
    Button btnGameModeSurvival;         // Botón modo Survival
    Button btnGameModeCreative;         // Botón modo Creativo

    // Configuraciones
    int renderDistance;
    // ⭐ ¿Se esta arrastrando la barra de distancia de render?
    //
    // Sin esto la barra solo respondería al clic inicial: habria que soltar y
    // volver a pulsar para cada valor, lo que en un rango de 2 a 100 es
    // inusable. Lo pone el clic y lo quita soltar el boton.
    bool arrastrandoBarraRender = false;
    float mouseSensitivity;
    bool invertYAxis;  // ⭐ NUEVO: Invertir eje Y del mouse (para quien prefiera controles de avión)

    // ⭐⭐⭐ SISTEMA DE MOVIMIENTO CON DIRECCIÓN BLOQUEADA
    // Cuando presionas WASD, capturas la dirección mundial y la mantienes hasta soltar
    Vec3 lockedForwardDir;   // Dirección capturada cuando presionaste W (primera vez)
    Vec3 lockedBackwardDir;  // Dirección capturada cuando presionaste S
    Vec3 lockedRightDir;     // Dirección capturada cuando presionaste D
    Vec3 lockedLeftDir;      // Dirección capturada cuando presionaste A
    bool wPressed;           // Si W está actualmente presionada
    bool sPressed;           // Si S está actualmente presionada
    bool dPressed;           // Si D está actualmente presionada
    bool aPressed;           // Si A está actualmente presionada

    // ⭐⭐⭐ SISTEMA DE NIEBLA VOLUMÉTRICA AVANZADO
    VoxelFog::FogSystem fogSystem;

    // Timers para evitar spam
    float breakCooldown;
    float placeCooldown;

    // Sistema de minado progresivo (como Minecraft)
    bool isMining;
    Vec3i miningBlockPos;
    float miningProgress;
    float miningParticleTimer;  // Timer para partículas de minado
    bool mouseLeftPressed;

    // ========================================================================
    // ⭐ COLOCAR EN CONTINUO MANTENIENDO EL CLIC DERECHO
    // ========================================================================
    // Antes, colocar era un bloque POR CLIC: construir una pared de treinta
    // bloques eran treinta clics. El minado ya funcionaba manteniendo pulsado
    // desde hace tiempo; colocar se habia quedado atras sin ninguna razon.
    //
    // Se copia EXACTAMENTE el mismo patron que el minado, incluido su freno:
    //   - el boton guarda su estado (pulsado / suelto) en vez de actuar en el
    //     evento de PRESS
    //   - un temporizador limita el ritmo, para que no dependa del framerate
    //
    // POR QUE HACE FALTA EL FRENO, Y NO ES OPCIONAL. Sin el se colocaria UN
    // BLOQUE POR FRAME: a 130 FPS son 130 bloques por segundo, asi que un roce
    // del raton levantaria una torre de veinte antes de poder reaccionar. Y
    // seria distinto en cada maquina -- el mismo gesto construiria el doble en
    // un PC rapido. Es el mismo fallo que ya se corrigio en el excavado.
    // ⚠️ EL TEMPORIZADOR YA EXISTIA: es `placeCooldown`, declarado mas arriba.
    //
    // placeBlock() lo pone a 0.25 s en cada colocacion y sale por lo alto si
    // aun corre. O sea que el freno del ritmo YA ESTABA -- lo unico que
    // faltaba era que algo volviera a llamar a placeBlock mientras el boton
    // sigue pulsado. Anadir un segundo temporizador habria sido duplicar
    // logica y arriesgarse a que los dos se desincronizaran.
    bool mouseRightPressed = false;

    // ⭐ ¿Esta el golpe rearmado?
    //
    // El minado es continuo (mantener pulsado pica), pero ATACAR no puede
    // serlo: a 120 fps, medio segundo con el boton dado seria medio centenar
    // de golpes. Esto obliga a soltar entre golpe y golpe.
    bool golpeSoltado = true;

    // Alcance del golpe a un animal, en bloques. Algo mas corto que el de
    // picar (5): hay que acercarse de verdad, y eso es lo que da la
    // oportunidad de que el animal reaccione antes.
    static constexpr float ALCANCE_GOLPE_FAUNA = 3.2f;

    // ⭐⭐⭐ Sistema de acumulación de items en hotbar
    int lastPressedSlot;        // Último slot presionado
    double lastSlotPressTime;   // Tiempo del último press

    // ========================================================================
    // DORMIR (tecla Z)
    // ========================================================================
    // Ver src/Dormir.h para las reglas del refugio y la forma de las curvas.
    // Aqui solo vive el ESTADO: cuanto lleva durmiendo y que aviso mostrar.
    bool  durmiendo = false;
    float tiempoDurmiendo = 0.0f;   // segundos reales desde que se tumbo

    // El aviso de "no puedes dormir aqui", con su cuenta atras. Se guarda el
    // motivo y no el texto ya formado para que la traduccion viva en un solo
    // sitio (Dormir::TextoDeMotivo).
    Dormir::Motivo motivoNoDormir = Dormir::Motivo::PUEDE;
    float avisoDormirTimer = 0.0f;

    // Sistema de guardado
    bool isSaving;
    float savingTimer;
    bool returnToMenuAfterSave;

    // ⭐ Cerrar la aplicación cuando termine el guardado en curso.
    // Lo activa el callback de cierre de ventana: la X estando en un mundo
    // no cierra de golpe, sino que dispara el guardado y sale al acabar.
    bool quitAfterSave = false;

    // ⭐ Sistema de auto-guardado periódico
    float autoSaveTimer;
    float autoSaveInterval;  // Guardar cada X segundos
    bool showSavingIndicator;
    float savingIndicatorTimer;

    // ⭐⭐⭐ NUEVO: Sistema de tracking de tiempo de juego (para level.dat)
    float sessionStartTime;     // Cuando se cargó el mundo
    float currentSessionTime;   // Tiempo de la sesión actual

    // ⭐⭐⭐ NUEVO: Sistema de repetición de BACKSPACE (borrado rápido)
    bool backspacePressed;          // Si BACKSPACE está presionado
    double backspaceFirstPressTime; // Tiempo del primer press
    double backspaceLastRepeatTime; // Tiempo de la última repetición
    float backspaceRepeatDelay;     // Delay inicial antes de empezar a repetir (0.5s)
    float backspaceRepeatRate;      // Velocidad de repetición (0.05s entre borrados)

    // Sistema de carga
    bool isLoading;
    float loadingStartTime;
    float loadingDuration;  // Duración de la carga (10 segundos)
    Vec3 targetSpawnPosition;
    bool spawnFound;

    GameState() : firstMouse(true), cursorLocked(false), isPaused(false), inventoryOpen(false),
                  pauseMenuState(PAUSE_MENU_MAIN), screenState(SCREEN_MAIN_MENU),
                  currentWorldName(""), selectedWorldIndex(-1),
                  isEditingWorldName(false), editingWorldNewName(""), confirmingDelete(false),
                  newWorldName("Nuevo Mundo"), newWorldSeed(""), newWorldGameMode(0),
                  isEditingNewWorldName(false), isEditingNewWorldSeed(false),
                  renderDistance(8), mouseSensitivity(0.15f), invertYAxis(false),
                  lockedForwardDir(0, 0, 0), lockedBackwardDir(0, 0, 0),
                  lockedRightDir(0, 0, 0), lockedLeftDir(0, 0, 0),
                  wPressed(false), sPressed(false), dPressed(false), aPressed(false),
                  breakCooldown(0), placeCooldown(0),
                  isMining(false), miningBlockPos(0, 0, 0), miningProgress(0.0f),
                  miningParticleTimer(0.0f), mouseLeftPressed(false),
                  lastPressedSlot(-1), lastSlotPressTime(0.0),
                  isSaving(false), savingTimer(0.0f), returnToMenuAfterSave(false),
                  // Guardado cada 30 s en vez de cada 2 minutos: se pidio
                  // "graba siempre mis partidas". Solo escribe los chunks
                  // MODIFICADOS y sin bloquear el frame, asi que salir mas a
                  // menudo cuesta poco y se pierde mucho menos si algo falla.
                  autoSaveTimer(0.0f), autoSaveInterval(30.0f), showSavingIndicator(false), savingIndicatorTimer(0.0f),
                  sessionStartTime(0.0f), currentSessionTime(0.0f),  // ⭐ NUEVO: Session tracking
                  backspacePressed(false), backspaceFirstPressTime(0.0), backspaceLastRepeatTime(0.0),
                  backspaceRepeatDelay(0.5f), backspaceRepeatRate(0.05f),  // ⭐ NUEVO: Backspace repeat
                  isLoading(false), loadingStartTime(0.0f), loadingDuration(10.0f),
                  targetSpawnPosition(0, 100, 0), spawnFound(false) {
        for (int i = 0; i < 256; i++) keys[i] = false;
    }
    BlockType getDroppedItem(BlockType brokenBlock);
    void spawnItem(Vec3 position, BlockType blockType, int vidaMedios = 0);

    // ⭐ DEJAR UN ITEM EN EL SUELO (ver ItemsTirados.h): el nopal y el maguey
    // ya no se convierten en bloque. `donde` es de donde sale y `impulso` la
    // velocidad con la que se suelta (un empujoncito hacia donde se mira).
    // `vida` = el desgaste de la herramienta que se deja (0 = sin estrenar):
    // dejarla y recogerla no la repara.
    void dejarItem(Vec3 donde, BlockType tipo, Vec3 impulso = Vec3(0.0f, 0.0f, 0.0f), int vida = 0) {
        ItemEntity it(donde, tipo, vida);
        it.tirado = true;
        it.pickupDelay = 0.0f;
        it.giro = (float)(rand() % 360);
        it.velocity = impulso;
        items.push_back(it);
    }
    // El mundo para la fisica de los items dejados: lo que mide de alto lo
    // macizo de una celda (0 = vacia, 1 = bloque entero, una capa de 3 px lo
    // suyo) y negativo donde no hay mundo cargado (ahi no hay fisica).
    // Lo que llena el agua una celda (0..1), para que los items floten o se hundan.
    float aguaParaItem(int x, int y, int z) {
        if (y < 0 || y >= CHUNK_HEIGHT || !world.chunkCargadoEn(x, z)) return 0.0f;
        const BlockType b = world.getBlock(x, y, z);
        { float n; if (oceanoNivelBloque(b, x, y, z, n)) return n; }   // ⭐ el oceano: flota en la ola
        if (!esAguaCualquiera(b)) return 0.0f;
        if (esAguaCualquiera(world.getBlock(x, y + 1, z))) return 1.0f;
        return (std::max)(0.05f, Compuesto::Agua::alturaVisual(b));
    }
    float celdaParaItem(int x, int y, int z) {
        if (y < 0) return 0.0f;
        if (y >= CHUNK_HEIGHT) return 0.0f;
        if (!world.chunkCargadoEn(x, z)) return -1.0f;
        const BlockType b = world.getBlock(x, y, z);
        if (!(isBlockSolid(b) || esNivelParcial(b))) return 0.0f;
        if (Formas::esPieza(b)) return (std::max)(0.05f, Formas::altoDePieza(b));     // no flota sobre un piso fino
        return (std::min)(1.0f, (std::max)(0.05f, alturaDe(b)));
    }
    void updateItems(float deltaTime);

    // ========================================================================
    // FAUNA — PECARI DE COLLAR
    // ========================================================================

    // Arranca (o reinicia) la poblacion. Se llama al entrar a un mundo, con
    // la semilla ya fijada: la generacion de manadas es determinista respecto
    // a ella, igual que el terreno.
    void iniciarFauna() {
        pecaries = std::make_unique<Fauna::MundoPecaries>(world.getSeed());
        colibries = Colibries::Mundo();   // los del mundo anterior no pasan a este
        tiempoJuegoFauna = 0.0;
    }

    // Puebla un chunk recien cargado. La llama el motor una vez por chunk.
    void poblarChunkConFauna(int chunkX, int chunkZ) {
        if (!pecaries) return;
        TerrainGen::WorldGeneratorAAA* gen = world.getWorldGen();
        if (!gen) return;

        AdaptadorMundoFauna adaptador(gen, &world);

        // Distancia del centro del chunk al jugador. Es lo que hace cumplir
        // la regla "no aparecer a la vista del jugador": la repoblacion se
        // niega a instanciar nada dentro del radio visible.
        const float centroX = (float)(chunkX * CHUNK_SIZE + CHUNK_SIZE / 2);
        const float centroZ = (float)(chunkZ * CHUNK_SIZE + CHUNK_SIZE / 2);
        const float dx = centroX - player.position.x;
        const float dz = centroZ - player.position.z;
        const float distancia = std::sqrt(dx*dx + dz*dz);

        pecaries->alCargarChunk(chunkX, chunkZ, adaptador, distancia, tiempoJuegoFauna);
    }
    void actualizarFauna(float deltaTime);

    // ⭐⭐⭐ CRAFTEO: Actualizar el slot de resultado cuando cambia el grid
    void updateCraftingResult() {
        CraftingRecipe* recipe = craftingSystem.matchRecipe(craftingGrid);

        if (recipe != nullptr) {
            // Hay una receta válida, mostrar resultado
            craftingResult.blockType = recipe->result;
            craftingResult.count = recipe->resultCount;
        } else {
            // No hay receta válida, limpiar resultado
            craftingResult.blockType = BLOCK_AIR;
            craftingResult.count = 0;
        }
    }
    bool executeCrafting();
};
void syncControllerFromPlayer();

// Variables globales para pantalla completa
inline bool g_isFullscreen = false;
void alternarPantallaCompleta(GLFWwindow* window);

// ⭐ LO QUE ENCIENDEN Y APAGAN LOS BOTONES DEL MENU DE PAUSA.
inline bool g_hudOculto = false;        // HUD: sin hotbar, corazon ni avisos
inline bool g_capturaPedida = false;    // CAPTURA: el siguiente frame se guarda en PNG
inline int g_paginaEstad = 0;           // ESTADISTICAS: la pagina que se ve

// Cuanto mas adelante que la palma va lo que se lleva en la mano (metros).
// PEDIDO: "pon un poco mas adelante las herramientas y mas adelante los items
// y items de bloques". Las herramientas iban a 5 cm y pasan a 8; los items y
// los bloques iban en la palma (0) y pasan a 6.
constexpr float HERRAMIENTA_ADELANTE = 0.08f;
constexpr float ITEM_ADELANTE = 0.06f;
// ⭐ LAS PENCAS DE NOPAL COLOCADAS QUE HAY CERCA DEL JUGADOR.
//
// PEDIDO: "que al colocarlo sea su forma de antes, no un bloque" -- el mismo
// modelo 3D que el item en la mano y tirado en el suelo. Ese modelo sale de la
// silueta del PNG del item y se pinta con su textura; el mallado de chunks no
// puede llevarlo (su geometria va con el array de texturas del terreno). Asi
// que la penca colocada no se malla y se dibuja aparte, cada frame, como los
// items sueltos.
//
// Para saber cuales hay sin recorrer el mundo entero cada frame, se barre una
// capa horizontal por frame alrededor del jugador (la lista entera se renueva
// en 17 frames) y la que se acaba de colocar se apunta en el acto.
inline std::vector<Vec3i> g_pencasPuestas;
constexpr int PENCAS_RADIO = 20, PENCAS_ALTO = 8;      // bloques alrededor del jugador

// La penca de nopal en la mano: cuanto se corre a la derecha (metros) y a que
// escala se dibuja.
constexpr float PENCA_A_LA_DERECHA = 0.06f, PENCA_TAMANO = 0.70f;

// ============================================================================
// SISTEMA DE RAYCAST PARA BLOQUES
// ============================================================================

struct RaycastResult {
    bool hit;
    Vec3i blockPos;
    Vec3i previousPos;  // Posición anterior (para colocar bloques)
    Vec3i normal;       // Normal de la cara del bloque
    float distance;

    // ⭐ QUE PIEZA se ha tocado, cuando la celda es COMPARTIDA.
    //
    // Es un INDICE (0 = la principal, 1.. = las acompañantes), no un bool,
    // para que el sistema admita celdas de tres o mas piezas sin tocar el
    // raycast. `piezaSegunda` se conserva como atajo del caso de dos, que es
    // lo que usa casi todo el motor.
    int  piezaIndice;
    bool piezaSegunda;

    // ⭐ LA COPA QUE CRUZA LA MIRADA (FollajeArbol.h, 2026-12-20). El follaje
    // ya no detiene el rayo: se pica y se coloca A TRAVES de el. Pero se
    // apunta el primer nodo cruzado, para recoger sus hojas si es lo primero
    // que hay delante (updateMining).
    bool  follaje = false;
    Vec3i follajePos{0, 0, 0};
    float follajeDist = 0.0f;
    // ¿Lo primero que se tiene delante es la copa?
    bool copaDelante() const { return follaje && (!hit || follajeDist < distance); }

    RaycastResult() : hit(false), blockPos(0, 0, 0), previousPos(0, 0, 0),
                      normal(0, 0, 0), distance(0),
                      piezaIndice(0), piezaSegunda(false) {}
};
RaycastResult raycastBlock(World& world, Vec3 origin, Vec3 direction, float maxDistance);

// ⭐ SISTEMA DE DROPS: Determinar qué item(s) dropea un bloque al minarlo
struct BlockDrop {
    BlockType itemType;
    int count;
    float chance;  // Probabilidad de drop (0.0 - 1.0)
};

// ⭐ La POSICION es opcional, y solo la usan los minerales.
//
// Hace falta porque la ley del bloque --cuanto mineral da-- depende de los
// cristales que tenga, y esos salen de un hash de su posicion. Sin ella, un
// bloque con veta rica daria lo mismo que uno con un cristal suelto, y la
// diferencia que el jugador VE antes de picar no significaria nada.
//
// Por defecto (0,0,0) para no tocar las llamadas que no son de mineral: hay
// cuatro repartidas por la rotura de columnas y la vegetacion.
std::vector<BlockDrop> getBlockDropsBase(BlockType blockType, int bx, int by, int bz);

// ⭐ CUANTOS SE VEN, CUANTOS SE RECOGEN (SueltoEnSuelo.h). PEDIDO: "dependiendo
// de cuantos palos se ven en el modelo, el jugador obtendra esa cantidad de
// items, si se ven 3, le dara 3, y lo mismo con las piedritas y pedernal".
// Solo cuando se sabe DONDE estaba (la posicion es la semilla del dibujo):
// sin posicion, una pieza, como antes.
constexpr int DROP_SIN_POSICION = INT_MIN;
std::vector<BlockDrop> getBlockDrops(BlockType blockType,
                                     int bx = DROP_SIN_POSICION, int by = 0, int bz = 0);
std::vector<BlockDrop> getBlockDropsBase(BlockType blockType, int bx, int by, int bz);
Fauna::CacheMallas& cacheFauna();
GLuint texturaPecari(int especieAtlas);

// Liga el atlas del pecari sin descuadrar la cache de ligado del mundo.
inline void ligarAtlasPecari(GLuint t) {
    if (g_textureManager) g_textureManager->bindForUI(t);
    else glBindTexture(GL_TEXTURE_2D, t);
}
GLuint texturaHerida();

void contarMinado(GameState* state, BlockType b, int x, int y, int z);   // estadisticas, mas abajo
void updateMining(GameState* state, float deltaTime);
bool pedazoMirado(GameState* state, Vec3i& pos);
int cadaverMirado(GameState* state);
bool recogerCadaverMirado(GameState* state);
int cadaverColibriMirado(GameState* state);
bool recogerCadaverColibriMirado(GameState* state);
int itemTiradoMirado(GameState* state);
bool recogerItemTirado(GameState* state);
void recogerPedazoMirado(GameState* state);

void renderText(const char* text, float x, float y, float size);
void renderChar(char c, float x, float y, float size);

// El modelo inflado de cada textura (ver ModeloItem3D.h), hecho una vez.
// ⭐ EL DETALLE DEL MODELO DE UN ITEM, SEGUN LO LEJOS QUE ESTE.
// MEDIDO (HD 4000, nota del banco): 19 items sueltos costaban 24 ms por cuadro,
// mas que el mundo entero: cada uno es su silueta levantada en una rejilla de
// 64 x 64 (hasta ~16.000 triangulos) y se dibujaban TODOS, estuvieran donde
// estuvieran. De lejos un item ocupa unos pocos pixeles: con una rejilla de
// 10 x 10 se ve igual, y de cerca basta un punto por pixel en vez de cuatro.
// 0 = entero (el que se lleva en la mano), 1 = suelto y cerca (cuatro veces
// menos triangulos), 2 = suelto y lejos (cien veces menos).
inline int g_item3dLod = 0;
const ModeloItem3D::Malla& modeloInflado(const std::string& ruta, ModeloItem3D::Forma forma);

// ⭐ LA TEXTURA DEL MODELO 3D, RELLENA (ModeloItem3D::rellenarTransparente).
// Una por PNG, hecha la primera vez. Los pixeles transparentes toman el color
// del opaco mas cercano: el modelo se dibuja macizo, sin prueba de alfa, y ni
// el contorno ni el canto tienen agujeros. 0 si no se pudo leer (se usa la de
// siempre).
#ifndef GL_GENERATE_MIPMAP
#define GL_GENERATE_MIPMAP 0x8191      // OpenGL 1.4 (el gl.h de Windows se quedo en 1.1)
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F        // OpenGL 1.2
#endif
GLuint texturaModelo3D(const std::string& ruta);

// ============================================================================
// UN ITEM EN 3D, CON SU TEXTURA
// ============================================================================
// Lo que dibujaba el bucle de los items sueltos, sacado a una funcion para
// que la mano del jugador use EXACTAMENTE el mismo modelo (ver el cuerpo del
// jugador): silueta de la textura con grosor para herramientas, pencas,
// pedacitos y demas; cubo con las texturas de cada cara para los bloques.
//
// Se dibuja en el origen de la matriz actual, con semilado 0.2 (0.45 las
// pencas de nopal); quien llama pone la posicion, el giro y la escala.
// `luzIt` es el brillo del sitio donde esta, como en todo lo demas.
// `enMano`: lo lleva el jugador. Las piezas planas (herramientas, pencas,
// pedacitos) se giran 45 grados para que el mango, que en las texturas va de
// la esquina de abajo a la de arriba, cruce el puno y la cabeza salga por el
// lado del pulgar; los bloques se apoyan en la palma, mas pequenos.
// ⭐ LOS ITEMS SUELTOS SE DIBUJAN DE UNA LISTA YA HECHA.
//
// MEDIDO en la HD 4000: con CUATRO pinas de pino dejadas en el suelo, dibujar
// los items sueltos costaba 10-14 ms por cuadro (unos 3 ms cada una), mas que
// el mundo entero. Cada item es un modelo de miles de vertices (su silueta
// levantada pixel a pixel) y se mandaba a OpenGL vertice a vertice, entero, en
// cada cuadro. El modelo no cambia: solo cambia con que luz se ve.
//
// Ahora, la primera vez que se dibuja un item con una luz se graba en una
// lista de OpenGL (una por tipo de item y escalon de luz, 21 escalones), y a
// partir de ahi dibujarlo es UNA llamada. El que va en la mano sigue como
// antes (se deforma al usarlo). El primer dibujo de cada tipo va directo, sin
// grabar: es el que carga la textura, y eso no puede quedar dentro de la lista.
bool isPlaceableItem(BlockType type);   // definida mas abajo
// ¿Este item, dejado en el mundo, es un CUBO? Lo son los bloques macizos que
// se colocan (tierra, piedra, troncos, tablones...). No lo son los items, ni
// lo que se deja acostado desde siempre (pencas, barro...), ni la quimica, que
// tiene su propio modelo por clase de materia.
inline bool seDejaComoCubo(BlockType t) {
    return isPlaceableItem(t) && isBlockSolid(t) && !seTiraAlColocar(t) && !Quimica::enRango(t);
}
void dibujarItem3DDirecto(BlockType tipoItem, float luzIt, bool enMano);
// ============================================================================
// ⭐ LA FORMA DE LA MATERIA (MateriaItem.h)
// ============================================================================
// Un item con clase de materia no se dibuja como la silueta de su icono: lleva
// el modelo de su clase (un monton, un racimo de cubos, un canto, una barra, un
// guijarro, un frasco) con la textura de SU icono pintada encima.
//
// `g_itemTumbado`: quien llama lo ha tumbado ya (los dejados en el suelo van
// girados para que el plano del dibujo quede horizontal). El modelo de materia
// tiene volumen y su propio "arriba", asi que hay que saberlo.
inline bool g_itemTumbado = false;
// De que trozo del icono sale la textura: un cuadrado centrado en la figura y
// todo el dentro de ella, para no pintar el modelo con el fondo transparente.
struct MuestraDeIcono { float u = 0.5f, v = 0.5f, ru = 0.0f, rv = 0.0f; bool hay = false; };
void dibujarItem3D(BlockType tipoItem, float luzIt, bool enMano);
bool dibujarAnimalComoItem(BlockType t, float luzIt, bool enMano);   // ver abajo (2026-12-22)
void dibujarItem3DDirecto(BlockType tipoItem, float luzIt, bool enMano);
void renderAvisoRecoger(GameState* state, int width, int height);
void breakBlock(GameState* state);
void dropSelectedItem(GameState* state);

// ============================================================================
// RENDERIZADO DE HOTBAR (estilo Minecraft)
// Declaraciones forward
void renderText(const char* text, float x, float y, float size);
void renderChar(char c, float x, float y, float size);

// ============================================================================

// ============================================================================
// PRECARGA DE TEXTURAS DE ITEMS
// ============================================================================
// Se llama UNA vez tras inicializar TextureManager. Registra el handle de
// cada BlockType en el ItemTextureManager, de modo que el render posterior
// resuelva siempre por caché.
//
// Es idempotente: registerItem/registerItemHandle ignoran los items ya
// resueltos, así que llamarla de nuevo (p.ej. tras cambiar de mundo) no crea
// recursos nuevos ni provoca I/O.
// ⭐ A RATOS. Cargar los ~230 iconos de golpe eran 2,5 s de menu congelado
// (medido). Con `g_prewarmLimite` puesto, la funcion carga hasta esa hora y
// vuelve con `g_prewarmFalta`; la siguiente llamada sigue donde iba.
// `g_prewarmListar` solo apunta las rutas, sin cargar nada (para Predecod).
inline double g_prewarmLimite = 0.0;
inline bool g_prewarmFalta = false;
inline std::vector<std::string>* g_prewarmListar = nullptr;
void prewarmItemTextures();

// ============================================================================
// ICONO DE ITEM (3D isométrico para bloques, plano para items)
// ============================================================================
// Dibuja el icono de un item centrado en (cx, cy) con el tamaño dado.
//
// - BLOQUES colocables -> cubo isométrico 3D con sus tres caras visibles
//   (superior, izquierda y derecha), cada una con su textura real y su
//   propio sombreado.
// - ITEMS puros (palo, carbón, polvo...) -> sprite plano, como antes: un
//   palo dibujado como cubo se vería absurdo.
//
// Se proyectan los vértices a mano en 2D en vez de usar una cámara 3D real:
// así el icono no depende del depth buffer, del culling ni del FOV, y no hay
// cambios de matriz por icono (serían 54 por frame entre hotbar e inventario).
bool isPlaceableItem(BlockType type);   // definida más abajo
void drawInfinitySymbol(float cx, float cy, float size);
void dibujarIconoDePieza(BlockType pieza, float cx, float cy, float size);
GLuint subirAtlasColibri(const unsigned char* px, int w, int h);
bool decodificarAtlasColibri(const std::string& ruta, Colibries::ImagenRGBA& out);
GLuint cargarAtlasColibri(const std::string& ruta);

// ⭐ FPS (2026-12-22): LA PRECARGA DE LOS COLIBRIES (fauna/ColibriCarga.h).
// PEDIDO: "mejora la calidad, fps". MEDIDO (escena H, 3 corridas por lado): la
// primera vez que aparecia un colibri, cargarlo EN EL DIBUJO costaba 167-674 ms
// (el cuadro entero, 239-929 ms). Con esto: 6-13 ms en el dibujo (crear las
// texturas y el VBO). (Los cuadros de 1,2-2,8 s al entrar al mundo no son de
// los colibries: salen igual antes y despues, y antes de que aparezcan.) Ahora sus OBJ,
// atlas, islas y rigs se leen en UN hilo de fondo que arranca con la pantalla
// de carga del mundo (loadWorld / createNewWorld) o, si no, con el primer ave;
// el dibujo solo crea las texturas cuando su especie esta lista.
// VOXELWORLD_COLIBRI_SINCRONO=1: como antes, todo en el dibujo (A/B del tiron).
inline Colibries::CargaEspecies g_cargaColibries;
bool colibriCargaSincrona();
bool colibriInmediato();
std::string carpetaColibri(int id);
void cargarDatosColibri(int id, Colibries::DatosEspecie& D);
void iniciarPrecargaColibries();
void dibujarIconoColibri(int especie, float cx, float cy, float tam, bool muerto = false);
Fauna::CacheMallas& cacheIconosAnimal();
bool dibujarAnimalComoItem(BlockType t, float luzIt, bool enMano);
void drawItemIcon(BlockType blockType, float cx, float cy, float size);

// ============================================================================
// CAIDA DE BLOQUES SIN SOPORTE
// ============================================================================
// Un bloque al que se le quita el suelo se cae. Con la gravedad de verdad
// (9.80665 m/s^2) y frenado por el aire segun su densidad -- ver
// FisicaCaida.h, donde estan los numeros y de donde salen.
//
// El bloque se SACA del mundo mientras vuela y se devuelve al aterrizar. Es
// lo que permite verlo caer suave en vez de a saltos de voxel.


// ⭐ QUE CAE Y QUE ES CIMIENTO: viven en FisicaCaida.h.
//
// Se movieron alli porque son logica pura sobre BlockType y porque tienen que
// responder de forma COHERENTE entre si (lo que sujeta no cae). Estando
// juntas y con tests que comprueban la invariante, ya no pueden contradecirse
// -- que es lo que produjo el bug de los parches de piedra sobre el pasto.
// El header declara Fisica::isCrossSprite y la usa desde esSueloFirme. La
// implementacion de verdad es la del motor, que vive fuera del namespace
// (arriba, con el resto de predicados de bloque). El puente que le da cuerpo
// esta junto a esa implementacion, en cuanto isCrossSprite existe: definirlo
// aqui abajo dejaba el simbolo sin cuerpo para las ~19.000 lineas de en medio.
using Fisica::puedeCaer;
using Fisica::esSueloFirme;

// ¿Hay algo debajo que lo sujete?
//
// Sujeta cualquier bloque que no sea aire ni liquido. Un nivel parcial
// sujeta: es terreno, solo que mas bajo.
inline bool tieneApoyo(World& world, int x, int y, int z) {
    if (y <= 0) return true;   // el fondo del mundo sujeta siempre
    const BlockType abajo = world.getBlock(x, y - 1, z);
    if (abajo == BLOCK_AIR) return false;
    if (abajo == BLOCK_WATER || abajo == BLOCK_LAVA) return false;
    return true;
}
bool desprenderEstructura(World& world, int x, int y, int z);
bool hojaTieneSoporte(World& world, int x, int y, int z);
void apuntarHojaPudriendose(int x, int y, int z);
void revisarHojasSueltas(World& world, int x, int y, int z);
void apuntarGranular(int x, int y, int z);
void actualizarGranulares(GameState* state);
bool sujetaTecho(BlockType v);
bool techoSostenido(World& world, int x, int y, int z,
                    std::vector<Fisica::CeldaTecho>& grupo);
void revisarTechos(World& world, int x, int y, int z);
void revisarSoporte(World& world, int x, int y, int z);
void actualizarPiezasCayendo(GameState* state, float deltaTime);
void actualizarBloquesCayendo(GameState* state, float deltaTime);

// ============================================================================
// SISTEMA DE VIDA: UN CORAZON POR HORA
// ============================================================================
// Primera version del sistema. La barra se ve y crece con el tiempo jugado,
// pero TODAVIA NO HACE NADA: no hay dano, ni muerte, ni curacion. Es la base
// sobre la que se montara el combate mas adelante.
//
// Solo cuenta en SUPERVIVENCIA: en creativo la vida no pinta nada.
// ⭐ LO QUE CRECE DE UN NOPAL PLANTADO SON CUBOS ENTEROS.
//
// PEDIDO: "que lo que crece del nopal de castilla sean bloques". La planta que
// genera el mundo esta hecha de cladodios y pencas: cajas estrechas que se
// sueldan entre si. La que crece de una penca que planto el jugador usa el
// mismo plano (generarNopal), pero cada casilla de cladodio o de penca se pone
// como BLOCK_NOPAL_TALLO: el cubo completo de nopal, con su misma piel, macizo
// y que al romperlo devuelve una penca. Las tunas siguen siendo tunas.
//
// BLOCK_NOPAL_TALLO estaba "retirado" de la generacion (hacia que el nopal
// silvestre pareciera un arbolito), pero su dibujo, su dureza y su drop siguen
// vivos para los mundos que ya lo tenian: aqui vuelve a tener uso. Los nopales
// silvestres no cambian.
inline BlockType bloqueDeNopalQueCrece(BlockType plano) {
    if (esCladodio(plano) || esNopalDeCastilla(plano) || Compuesto::Nopal::esNopal(plano))
        return BLOCK_NOPAL_TALLO;
    return plano;
}
void actualizarVida(GameState* state, float deltaTime);
void actualizarEstadisticas(GameState* state, float dt, float rapidez, bool enAgua,
                            const TemperaturaJugador::Entorno& e, float amenaza);
void contarMinado(GameState* state, BlockType b, int x, int y, int z);
void contarColocado(BlockType b);
void actualizarVidaCuerpo(GameState* state, float dt);
void renderVeloDeDano(int width, int height);

// ⭐ LAS BARRAS DEL JUGADOR Y LA DE TEMPERATURA.
//
// (El corazon que latia encima de la casilla 5, con sus pulsaciones y su
// causa, se quito: PEDIDO "elimina el corazon". El pulso se sigue calculando
// -- lo usan las estadisticas --, pero ya no se dibuja. En su lugar estan las
// tres barras de arriba a la izquierda: ver renderBarrasJugador.)
//
// La temperatura: una linea gruesa con tres bolas (frio, templado, calor) y
// un marcador que se mueve por ella con el color del nivel; encima, el nombre.

// ============================================================================
// LA BRUJULA
// ============================================================================
// PEDIDO: "anade una linea que este hasta arriba, entre las estadisticas de
// salud, resistencia etc y [la] temperatura; sera blanca y mostrara los puntos
// cardinales completos, de forma uniforme y profesional".
//
// Una cinta: la linea blanca con una marca cada 15 grados (mas larga cada 45)
// y los ocho rumbos (N, NE, E, SE, S, SO, O, NO) que se deslizan al girar. En el
// centro, fija, la senal de hacia donde se mira, y debajo el rumbo en grados.
// Los extremos se desvanecen. +X es el este y +Z el sur, como en todo el juego.
// ⭐ REDISENADA. PEDIDO: "mejora el diseno de los puntos cardinales para que
// sea mas comodo a la vista y uniforme". Lo que cansaba: letras de dos tamanos
// que no quedaban centradas sobre su marca, marcas de dos gruesos, un fondo en
// degradado que cambiaba con el cielo y demasiados rumbos a la vez.
// Ahora es una placa como las de las barras y el termometro (fondo oscuro
// parejo y borde fino), y dentro TODO mide lo mismo: los ocho rumbos con la
// misma letra, centrados al pixel sobre su marca y a la misma altura; las
// marcas del mismo grueso (solo cambia el largo: 15, 45 y 90 grados); se ven
// 75 grados a cada lado en vez de 100, asi que hay aire entre rumbo y rumbo.
// Los cardinales van en blanco pleno, los intermedios mas apagados y el norte
// en rojo suave. En el centro, una muesca fija arriba y abajo, y los grados.
// ============================================================================
// ⭐ EL INSPECTOR HIDROGRAFICO (F8) — PHWE
// ============================================================================
// PEDIDO: "permite inspeccionar cualquier posicion del mundo y determinar si
// contiene agua, a que cuerpo pertenece y cual es su profundidad real".
// La respuesta sale de PHWE::consultar (terrain/Hidrografia.h): del generador,
// no de los bloques, asi que es lo que el mundo DEBERIA tener ahi; al lado va
// lo que hay de verdad en los bloques, para ver si coinciden.
inline bool g_hidroDebug = false;
void renderVidaCuerpo(GameState* state, int width, int height, float dt);
void renderVeloTemperatura(int width, int height);

void renderHotbarDirecto(Inventory* inventory, int width, int height);
void renderHotbar(Inventory* inventory, int width, int height);
void renderHotbarDirecto(Inventory* inventory, int width, int height);
void renderBlockOutline(Vec3i blockPos, Vec3 cameraPos, Vec3i normal);
void renderBlockCrack(Vec3i blockPos, float progress);
bool isPlaceableItem(BlockType type);
bool esMacizoSinCapas(BlockType t);
BlockType pegarEncimaDeCapas(BlockType enMano, BlockType tocado);
BlockType enteroQueSustituyeNivel(BlockType enMano, BlockType nivel);

void abrirRefineria(GameState* state);   // definida mas abajo, con la pantalla de la mesa
void abrirHorno(GameState* state, const Vec3i& pos);   // idem, con la del horno
void placeBlock(GameState* state);
void renderChar(char c, float x, float y, float size);
void dibujarGlifoBits(unsigned cp, float x, float y, float size);
void renderText(const char* text, float x, float y, float size);
void renderTextoTal(const char* text, float x, float y, float size);
void renderTextoTalConSombra(const char* text, float x, float y);

// ============================================================================
// CALLBACKS DE GLFW
// ============================================================================

// Forward declarations
bool renameWorld(GameState* state, int worldIndex, const std::string& newName);
bool confirmarNombreEditado(GameState* state, int worldIndex);
void cancelarNombreEditado(GameState* state);
int indiceDelMundoAbierto(GameState* state);

// Cambia SOLO el `LevelName=` de un level.dat, sin tocar el resto del archivo.
// Se define mas abajo, junto a saveLevelDat, pero renameWorld la necesita
// antes. Ver su nota: renombrar no puede alterar los datos del mundo.
bool renombrarEnLevelDat(const std::string& worldPath,
                         const std::string& nombreNuevo);

// Rehace los botones de la lista de mundos. Se define mas abajo, pero el
// teclado la necesita al confirmar un renombrado con ENTER.
void initWorldSelectButtons(GameState* state, int screenWidth, int screenHeight);
// isAutoSave: solo chunks modificados, sin bloquear el frame (el default vive
// aquí; las demás declaraciones deben ir sin él para no duplicarlo).
void saveWorld(GameState* state, bool isAutoSave = false);

// La pantalla de la cuenta (definida mas abajo, junto al menu principal).
// Mientras no se haya entrado, el teclado y el raton son suyos.
bool cuentaPideEntrada();
bool opcionesEscVuelveALaPared();     // pantalla de opciones (mas abajo)
void cuentaChar(unsigned int codepoint);
void cuentaTecla(int key, int action);
void cuentaClic(float mx, float my, int width, int height);
bool cuentaClicInsignia(float mx, float my, int width, int height);

// ⭐ EL LIBRO DE RECETAS (ui/LibroRecetas.h): su estado en pantalla. Se
// dibuja y se clica mas abajo (dibujarLibro, clicLibro); aqui va solo lo que
// el teclado necesita ver antes.
struct LibroUI {
    bool abierto = false;
    bool escribiendo = false;               // el buscador tiene el teclado
    std::string busca;
    std::string buscaHecha = "\x01";        // distinto de todo: filtra la 1.a vez
    uint32_t versionHecha = 0;              // del historial, al filtrar
    float scroll = 0.0f;                    // en pixeles de la pantalla de diseno
    bool arrastrando = false;               // la barra de scroll, cogida
    double abiertoEn = 0.0;                 // el ciclo de variantes empieza al abrir
    double avisoHasta = 0.0;                // "FALTAN MATERIALES"...
    const char* aviso = "";
    bool armado = false;
    std::vector<LibroRecetas::Entrada> entradas;
    std::vector<int> visibles;
    GLuint texBoton = 0;
    bool texIntentada = false;
};
inline LibroUI g_libro;
void charCallback(GLFWwindow* window, unsigned int codepoint);

// ============================================================================
// CERRAR EL INVENTARIO
// ============================================================================
// Lo comparten E y ESC: las dos teclas cierran el inventario EXACTAMENTE igual.
// Si cada una tuviera su copia, la que se quedara atras perderia el item que el
// jugador llevaba en el cursor o dejaria el raton suelto.
// ============================================================================
// ⭐ LA PANTALLA DE LA MESA DE REFINERIA
// ============================================================================
// PEDIDO: "al interactuar con el, dandole clic derecho, te llevara a un
// apartado con [...] 3 slots: 1 para el bloque/item que coloques, el 2 para la
// herramienta que quieras y el 3 te dara un bloque o item de nuevo de ese
// bloque/item inicial; abajo el inventario y arriba los 3 slots, y al lado
// izquierdo una seccion que dira (refinar y crear) que solo se vera cuando hay
// un item/bloque en el slot 1".
//
// Es el inventario de siempre con otra cabecera: en vez de la rejilla de
// crafteo hay tres casillas ARRIBA (bloque, herramienta, resultado) y, a la
// IZQUIERDA, el panel REFINAR Y CREAR con las cinco clases (escalera, pared,
// piso, techo, columna) y las diez formas de la clase elegida.
//
// REGLAS
//   - Solo se refinan los bloques enteros de Formas::bloqueDeMaterial (madera,
//     tierra, piedra). Con otra cosa el panel lo dice.
//   - Hace falta una herramienta (hacha, pico o martillo). No se consume: se
//     gasta un uso por cada bloque refinado.
//   - De un bloque salen tantas piezas como caben en el (Formas::rinde): 4
//     pisos, 4 columnas, pero una sola escalera.
//   - Al cerrar, lo que quede en las casillas vuelve al inventario.
struct Refineria {
    bool abierta = false;
    InventorySlot entrada, herramienta;
    int clase = 0, opcion = 0;
};
inline Refineria g_refineria;

struct RefineriaUI {
    float sx[3], sy, lado;                 // las tres casillas
    float px, py, pw, ph;                  // el panel de la izquierda
    float tabW, tabY, tabH;                // las cinco pestanas
    float opX[2], opY0, opW, opH, opPaso;  // las diez opciones, en dos columnas
};
void drawItemIcon(BlockType blockType, float cx, float cy, float size);

// ============================================================================
// ⭐ EL CATALOGO DEL CREATIVO, EN PANTALLA
// ============================================================================
// PEDIDO: "que redisenes el orden del inventario solo en modo creativo, que
// este dividido en 5 secciones y cada seccion tiene 100 bloques [...] y anade
// un buscador que funciona como los demas botones de escribir".
//
// Un panel a la IZQUIERDA del inventario (que se queda donde estaba, con su
// crafteo): cinco pestanas, la caja de buscar, la cabecera -- con las flechas
// de las mini secciones en los metales -- y una pagina de 10 x 10. Que hay en
// cada seccion y como se busca esta en CatalogoCreativo.h, con sus tests.
// ⭐ LA ESCALA DE LA PANTALLA DEL INVENTARIO (InventarioLayout::escalaPantalla).
// PEDIDO (2026-12-12): "has mas grande el HUD del inventario de creativo, el
// inventario, la seccion de crafteo y todo adaptado a mas grande". Se fija al
// dibujar el inventario; todo lo que se dibuja dentro (catalogo, horno,
// refineria, el item en el cursor, la etiqueta) lee el raton por aqui, ya en
// las coordenadas de DISENO.
inline float g_escalaInv = 1.0f;
void cursorInventario(GLFWwindow* window, double* x, double* y);
float escalaInventarioDe(GLFWwindow* window, int& ancho, int& alto);
bool catalogoBajoCursor(float mx, float my, int width, BlockType& tipo, float& x, float& y, float& lado);
void dibujarCatalogo(GLFWwindow* window, int width);
bool clicCatalogo(float mx, float my, int width, bool mayus);
bool ruedaCatalogo(float mx, float my, int width, double yoffset);

// ============================================================================
// ⭐⭐ EL LIBRO DE RECETAS EN PANTALLA (HISTORIAL DE CRAFTEOS)
// ============================================================================
// PEDIDO: "anade un boton [el libro azul]. y este al presionarlo, se muestra
// debajo de la parte de crafteos, una seccion de Historial de Crafteos, osea,
// un libro de recetas. y podras hacer scroll, tendra un buscador y quiero que
// tomes foto de los items y bloques de cada item en la seccion de crafteo en
// sus ordenes posibles [...] y que intercambie de orden posible en la imagen
// de la receta".
//
//   - El BOTON es el libro azul (resourcepacks/Textures/UI/Libro de crafteos
//     Boton.png, 256 px; la original de 1254 px esta en _hd_original/UI), sobre
//     la casilla del resultado.
//   - El PANEL va debajo de la rejilla de crafteo, hasta el borde de abajo:
//     titulo, buscador y la lista con scroll (rueda y barra).
//   - Cada receta es la "foto" de la rejilla 3x3 con los iconos de verdad (los
//     mismos de las casillas, drawItemIcon), la flecha y el resultado. Si la
//     receta admite varios ordenes, la foto CAMBIA cada 1,5 s entre ellos
//     (LibroRecetas::variantes, filtradas con el emparejador real).
//   - Lo ya crafteado en este mundo va PRIMERO y marcado en dorado.
//   - CLIC en una receta: si la rejilla esta vacia y hay material, la pone
//     en la rejilla tal cual se ve en ese momento.
//
// MEDIDO: cerrado, el libro cuesta un quad con textura (el boton) y nada mas.
// Abierto: las entradas se arman UNA vez (variantes, nombres partidos, clave
// de busqueda); el filtro solo se rehace al cambiar el texto o el historial
// (reutiliza su vector); y solo se dibujan las 4-5 recetas que se ven.
struct LibroPanel {
    float bx, by, bl;               // el boton
    float x, y, w, h;               // el panel
    float buscaY, buscaH;
    float listaY, listaH;
    float barraX, barraW;
    float paso;                     // alto de cada receta
};
void libroAnotarCrafteo(const std::string& mundo, BlockType t);
void libroGuardarHistorial(const std::string& mundo);
void libroAbrir(bool abrir);

// Donde va cada cosa de la receta k de la lista visible (para dibujar y para
// el nombre flotante).
struct LibroFila { float y, gx, gy, celda, hueco, rx, ry, rl, tx; };
void dibujarLibro(GLFWwindow* window, int width, int height, int altoReal);
bool clicLibro(float mx, float my, int width, int height, bool izquierdo);
bool ruedaLibro(float mx, float my, int width, int height, double yoffset);
bool libroBajoCursor(float mx, float my, int width, int height, BlockType& tipo, float& x, float& y, float& lado);
void dibujarRefineria(GLFWwindow* window, int width, int height);
void clicRefineria(float mx, float my, int width, int height, bool izquierdo);
void abrirRefineria(GameState* state);

// ============================================================================
// ⭐ LA PANTALLA DEL HORNO
// ============================================================================
// PEDIDO: "que al darle clic derecho te abra una seccion donde tenga 6
// casillas, 3 del lado derecho y las otras 3 del lado izquierdo": a la DERECHA
// los dos ingredientes y, debajo, el combustible; a la IZQUIERDA los tres
// productos. Va donde la rejilla de crafteo, al lado del inventario.
//
// El horno guarda lo suyo (g_hornos) y sigue cociendo con la pantalla cerrada:
// al cerrarla no vuelve nada al inventario.
static_assert(Horno::TOPE_PILA == MAX_STACK_SIZE, "la casilla del horno cabe lo que una del inventario");
struct HornoLayout {
    float xSal, xEnt, y[3], lado;
};
void dibujarHorno(GLFWwindow* window, int width, int height);
void clicHorno(float mx, float my, int width, bool izquierdo);
void abrirHorno(GameState* state, const Vec3i& pos);
std::string censoItemsBanco(GameState* state);
void actualizarCristales(GameState* state);

// ============================================================================
// ⭐ EL SONIDO DEL HORNO COCIENDO
// ============================================================================
// PEDIDO: "anade este sonido al horno cuando esta cocinando [...] y
// conviertelo en mp3". El sonido es sounds/efectos/horno cocinando.mp3 (sacado
// del video con tools/mp4_a_mp3.ps1). Suena en bucle mientras haya un horno
// COCIENDO cerca, mas fuerte cuanto mas cerca, y se apaga al acabar o alejarse.
// Va por MCI, como la musica (los codecs de mp3 del sistema), con su alias.
// `cerrar`: al salir del juego.
constexpr float HORNO_SE_OYE_A_FABRICA = 14.0f;
inline float HORNO_SE_OYE_A = HORNO_SE_OYE_A_FABRICA;   // OPCIONES lo ajusta      // bloques
constexpr float HORNO_VOLUMEN_FABRICA = 0.70f;
inline float HORNO_VOLUMEN = HORNO_VOLUMEN_FABRICA;   // OPCIONES lo ajusta
inline float volumenDeHorno(float distancia) {
    if (distancia >= HORNO_SE_OYE_A) return 0.0f;
    const float k = 1.0f - distancia / HORNO_SE_OYE_A;
    return k * k * (3.0f - 2.0f * k) * HORNO_VOLUMEN;
}
void sonarHornos(GameState* state, float dt, bool cerrar);
void actualizarHornos(GameState* state, float dt);
void cerrarInventario(GLFWwindow* window);
bool campoDeTextoActivo(const GameState* s);
void soltarCamposDeTexto(GameState* s);

// ============================================================================
// ⭐ LAS TECLAS A LA MEDIDA (OPCIONES > TECLAS y ATAJOS)
// ============================================================================
// El juego entero esta escrito con las teclas de fabrica (W, E, F3...). En vez
// de tocar cada sitio, aqui se TRADUCE la tecla pulsada a la de fabrica de la
// accion que el jugador le dio: si INVENTARIO va en la I, pulsar I llega como
// E. Y la tecla de fabrica de una accion movida deja de hacer nada (llega como
// GLFW_KEY_UNKNOWN), para que la E no siga abriendo el inventario.
// Solo se traduce jugando: escribiendo un nombre, las letras son letras.
inline int g_traduceTecla[GLFW_KEY_LAST + 1];
inline bool g_traduceTeclaListo = false;
void rehacerTeclas();
void anotarOpcion(int id, int valor);
void anotarDepuracion();
void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods);

// Forward declarations para funciones de menú y guardado
void updateButtonHover(GameState* state, float mouseX, float mouseY);
void handleMainMenuClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight);
void handleWorldSelectClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime);
void handleWorldCreateClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime);  // ⭐ NUEVO
bool loadWorldData(GameState* state, const std::string& worldName);
void saveWorld(GameState* state, bool isAutoSave);

// ⭐ Forward declarations para sistema level.dat
long long calculateWorldSize(const std::string& worldPath);
std::string formatFileSize(long long bytes);
std::string formatPlaytime(float seconds);
std::string formatTimestamp(long long timestamp);
void saveLevelDat(const std::string& worldPath, const WorldInfo& worldInfo, float sessionPlaytime);
bool loadLevelDat(const std::string& worldPath, WorldInfo& worldInfo);
void scrollCallback(GLFWwindow* window, double xoffset, double yoffset);
inline int g_seccionOpciones = -1;          // -1 = la pared; 0..31 = una seccion abierta

struct CeldaUI { float x, y, w, h; };

struct DisposicionOpciones {
    // La pared.
    CeldaUI ladrillo[Opciones::NUM_SECCIONES];
    CeldaUI muro;                         // el fondo de mortero
    float letraLadrillo;
    // La seccion.
    CeldaUI celda[Opciones::POR_SECCION];
    CeldaUI restablecer;
    // Las dos.
    CeldaUI volver;
    float tituloY;
};
DisposicionOpciones disponerOpciones(int width, int height);
bool dentro(const CeldaUI& c, float x, float y);
void aplicarDistanciaBarra(int nuevo);

void aplicarOpcionEnVivo(int id);    // lo que no se lee cada frame (mas abajo)
void opcionCambiada(int id);
void aplicarAjustes();
void aplicarOpcionEnVivo(int id);
void arrastrarOpcion(float x, int width, int height);
bool opcionesEscVuelveALaPared();
void clicOpciones(float x, float y, int width, int height);
void rectUI(float x0, float y0, float x1, float y1);
void bordeUI(const CeldaUI& c);
void textoCentrado(const std::string& s, float cx, float y, float size);
void renderOpciones(int width, int height, float mx, float my);
bool escribirFrameEnPNG(GLFWwindow* window, const std::string& ruta);
void guardarCapturaSiSePidio(GLFWwindow* window);
void botonDePausa(const MenuPausa::Rect& r, const std::string& rotulo, float letraMax,
                         bool hover, float cr, float cg, float cb);
void renderMenuPausa(int width, int height, float mx, float my);

typedef std::vector<std::pair<std::string, std::string>> FilasDePausa;

// Donde va cada cosa del cuadro de CAMBIAR NOMBRE de la pausa: lo usan el
// dibujo y el clic, para que el boton este donde se ve.
struct CuadroDeNombre { MenuPausa::Rect abrir, caja, campo, guardar, cancelar; };
void renderPantallaDePausa(int width, int height, float mx, float my);
void clicPantallaDePausa(float x, float y, int width, int height);
void clicMenuPausa(GLFWwindow* window, float x, float y, int width, int height);
void mouseCallback(GLFWwindow* window, double xpos, double ypos);
void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods);
void renderAvatar(GLFWwindow* window, int width, int height, float mx, float my);

// ============================================================================
// SISTEMA DE MENÚS Y MUNDOS
// ============================================================================

namespace fs = std::filesystem;
void scanSavedWorlds(GameState* state);
void initMainMenuButtons(GameState* state, int screenWidth, int screenHeight);
void initWorldSelectButtons(GameState* state, int screenWidth, int screenHeight);
void renderBitmapChar(char c, float x, float y, float size);
void renderText(const char* text, float x, float y, int screenWidth, int screenHeight);

// Renderizar menú principal
// ============================================================================
// ⭐ LA CUENTA: SIN ENTRAR NO SE JUEGA
// ============================================================================
// PEDIDO: "antes de que inicies el juego te pedira poner en una mini seccion tu
// nombre, cuenta, contrasena, autenticador y si todo esta en orden te deja
// jugar y te dira que tienes una cuenta registrada, con un circulo con la foto
// de tu cuenta y tu nombre a un lado, a la derecha abajo".
//
// La seguridad esta en Cuenta.h (con sus pruebas). Aqui esta la pantalla:
//
//   SIN CUENTA EN EL EQUIPO   se crea con nombre, cuenta (@gmail.com) y
//                             contrasena. Tambien se puede IMPORTAR la que
//                             crea la pagina web (es el mismo archivo).
//   CON CUENTA                cuenta y contrasena.
//
// (Antes pedia ademas el codigo de un autenticador; se quito a peticion.)
//
// Va DENTRO del menu principal, sobre su fondo: mientras `dentro` sea false no
// se dibujan sus botones ni se atienden, asi que no hay manera de llegar a los
// mundos sin pasar por aqui. Una vez dentro, la insignia de abajo a la derecha
// lleva la foto (clic para cambiarla), el nombre y "CUENTA REGISTRADA".
struct PantallaCuenta {
    bool leida = false, hay = false, dentro = false;
    Cuenta::Registro reg;
    int foco = 0;
    std::string nombre, usuario, clave, aviso;
    bool avisoBueno = false;
    std::string fotoElegida;       // al crear: la que se eligio (ruta completa)
    bool creandoOtra = false;      // habia cuenta y se pidio CREAR OTRA (Esc vuelve)
    GLuint texFoto = 0;
    bool fotoMirada = false;
};
bool cuentaPideEntrada();
struct LayoutCuenta { MenuPausa::Rect panel, campo[3], principal, izq, der; float yTitulo; };
void cuentaChar(unsigned int cp);
void cuentaTecla(int key, int action);
void cuentaClic(float mx, float my, int width, int height);
void dibujarCuenta(GLFWwindow* window, int width, int height);

// La insignia: el circulo con la foto, el nombre y "CUENTA REGISTRADA", abajo
// a la derecha del menu principal.
struct InsigniaCuenta { float cx, cy, r, x0, x1; };
bool cuentaClicInsignia(float mx, float my, int width, int height);
void dibujarInsigniaDeCuenta(int width, int height);

void marcaDeArranque(const char* paso);
inline int g_marcarPrimerCuadroDelMundo = 0;   // cuadros hasta la marca del primer cuadro dentro (ver el swap)
void renderMainMenu(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window);
bool deleteWorld(GameState* state, int worldIndex);
bool backupWorld(GameState* state, int worldIndex);
bool renameWorld(GameState* state, int worldIndex, const std::string& newName);
int indiceDelMundoAbierto(GameState* state);
void cancelarNombreEditado(GameState* state);
bool confirmarNombreEditado(GameState* state, int worldIndex);
void renderWorldSelect(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window);
void renderWorldCreateScreen(GameState* state, int screenWidth, int screenHeight, GLFWwindow* window);
void renderLoadingScreen(GameState* state, int screenWidth, int screenHeight, float currentTime);
Vec3 elegirSitioDeAparicion(World& world);
Vec3 findSafeSpawn(World& world, const Vec3& sitio);
int stringToSeed(const std::string& seedString);
void createNewWorld(GameState* state, float currentTime);
void loadWorld(GameState* state, int worldIndex, float currentTime);
void handleWorldCreateClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime);
void handleMainMenuClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight);
void handleWorldSelectClick(GameState* state, float mouseX, float mouseY, int screenWidth, int screenHeight, float currentTime);
void updateButtonHover(GameState* state, float mouseX, float mouseY);
long long calculateWorldSize(const std::string& worldPath);
std::string formatFileSize(long long bytes);
std::string formatPlaytime(float seconds);
std::string formatTimestamp(long long timestamp);
bool renombrarEnLevelDat(const std::string& worldPath,
                         const std::string& nombreNuevo);
void saveLevelDat(const std::string& worldPath, const WorldInfo& worldInfo, float sessionPlaytime);
bool loadLevelDat(const std::string& worldPath, WorldInfo& worldInfo);
void saveWorld(GameState* state, bool isAutoSave);
bool loadWorldData(GameState* state, const std::string& worldName);
void emergencySaveHandler(int signal);
LONG WINAPI filtroExcepcion(EXCEPTION_POINTERS* info);
void setupSignalHandlers();
bool nopalHitboxMundo(BlockType type, int x, int y, int z,
                      float& minX, float& minY, float& minZ,
                      float& maxX, float& maxY, float& maxZ);
void actualizarClima();
float celdaParaHoja(int x, int y, int z);
void actualizarHojasSecas(float dt, float viento, float racha);
// El mundo, visto por la espuma.
struct MundoDeEspuma {
    World& w;
    BlockType en(int x, int y, int z) { return w.chunkCargadoEn(x, z) ? w.getBlock(x, y, z) : BLOCK_AIR; }
    bool esAgua(int x, int y, int z) { return esAguaCualquiera(en(x, y, z)); }
    bool esSolido(int x, int y, int z) {
        const BlockType b = en(x, y, z);
        return b != BLOCK_AIR && !esAguaCualquiera(b) && !isCrossSprite(b);
    }
    float altura(int x, int y, int z) { return Compuesto::Agua::alturaVisual(en(x, y, z)); }
    // Cuanto oleaje tiene el agua de esa celda (0..1): la misma cuenta que el mallador.
    float oleaje(int x, int y, int z) {
        int fondo = 0;
        while (fondo < Oleaje::FONDO_PLENO && esAgua(x, y - 1 - fondo, z)) ++fondo;
        return Oleaje::amplitudDeColumna(fondo, Compuesto::Agua::tieneCorriente(en(x, y, z)), Oleaje::esCotaDeMar(y));
    }
    // La corriente de esa celda: la que lleva grabada el rio, o el caudal
    // que mide el motor hidraulico. false = agua quieta.
    bool corriente(int x, int y, int z, float& vx, float& vz) {
        const BlockType b = en(x, y, z);
        vx = vz = 0.0f;
        switch (Compuesto::Agua::corrienteDe(b)) {
            case Compuesto::Agua::HACIA_NORTE: vz = -1.3f; return true;
            case Compuesto::Agua::HACIA_SUR:   vz = 1.3f;  return true;
            case Compuesto::Agua::HACIA_ESTE:  vx = 1.3f;  return true;
            case Compuesto::Agua::HACIA_OESTE: vx = -1.3f; return true;
            default: break;
        }
        float fx = 0.0f, fz = 0.0f;
        w.motorHidraulico().flujoEn(x, y, z, fx, fz);
        vx = fx * 9.0f; vz = fz * 9.0f;
        const float v = std::sqrt(vx * vx + vz * vz);
        if (v < 0.08f) { vx = vz = 0.0f; return false; }
        if (v > 2.6f) { vx *= 2.6f / v; vz *= 2.6f / v; }
        return true;
    }
};

struct MundoDeOceano {
    World& w;
    bool cargado(int x, int z) { return w.chunkCargadoEn(x, z); }
    bool agua(int x, int y, int z) { return esAguaCualquiera(w.getBlock(x, y, z)); }
    bool aguaDeMar(int x, int y, int z) {
        const BlockType b = w.getBlock(x, y, z);
        return esAguaCualquiera(b) && !Compuesto::Agua::tieneCorriente(b) &&
               Compuesto::Agua::alturaVisual(b) >= 0.99f;
    }
    bool solido(int x, int y, int z) {
        const BlockType b = w.getBlock(x, y, z);
        return b != BLOCK_AIR && !esAguaCualquiera(b) && isBlockSolid(b);
    }
};
bool oceanoNivelBloque(BlockType b, int x, int y, int z, float& nivel);
void actualizarOceano(float dt);
void dibujarOceanoEnPasada(float scrollU, float scrollV);
float nivelDeLiquidoMundo(World* w, int x, int y, int z);
bool corrienteDeLiquidoMundo(World* w, int x, int y, int z, float& vx, float& vz);
void chapuzonEn(float x, float y, float z, const Chapuzon::Cuerpo& c, float velocidadMs);
void actualizarEspuma(float dt);
void dibujarEspuma();
void dibujarHojasSecas();
void dibujarPrecipitacion();
void dibujarCieloYAstros();

// ⭐ LAS CAJAS CON LAS QUE SE CHOCA EN UNA CASILLA, UNA A UNA.
//
// PEDIDO: "arregla que donde un bloque modificado tenga vacio, no contara como
// bloque completo y el jugador puede pasar libre". Una pieza de la mesa de
// refineria da SUS cajas (los peldanos de la escalera, los dos lados de la
// puerta, el fuste de la columna); lo demas, la unica de siempre. Y lo que se
// haya juntado a la casilla, cada cosa con las suyas.
bool nopalHitboxMundo(BlockType type, int x, int y, int z,
                      float& minX, float& minY, float& minZ,
                      float& maxX, float& maxY, float& maxZ);
int cajasDeCeldaMundo(BlockType type, int x, int y, int z, float cajas[][6], int maximo);
bool cajaDeCeldaMundo(BlockType type, int x, int y, int z,
                      float& minX, float& minY, float& minZ,
                      float& maxX, float& maxY, float& maxZ);
void marcaDeArranque(const char* paso);
void prewarmItemTextures();

// ============================================================================
// ⭐ LAS TEXTURAS SE CARGAN CON EL MENU YA ABIERTO
// ============================================================================
// Antes el juego cargaba TODAS las texturas (bloques, caras, items) antes de
// ensenar la primera imagen: unos tres segundos de ventana en blanco. El menu
// no las necesita, asi que ahora se abre primero y esto se reparte despues:
// unos milisegundos por cuadro, mientras el menu ya se ve y responde.
//
// Lo mismo con el terreno de alrededor del origen, que tambien se generaba y se
// mallaba entero antes de ensenar nada: casi otro segundo.
//
// Si el jugador sale del menu antes de que termine (o se entra directo a un
// mundo, como hace el banco de pruebas), se acaba lo que falte de una vez:
// a un mundo nunca se entra con texturas a medias.
struct CargaDeArranque {
    std::vector<std::string> apuntadas;    // lo que pidio loadAllBlockTextures
    size_t siguiente = 0;
    int idCaras = 1;                       // por que bloque va la precarga de caras
    std::vector<Vec3i> porGenerar;         // los chunks de alrededor del origen
    size_t iGenerar = 0;
    bool listaHecha = false;
    int mallasHechas = 0;
    int fase = 0;
    bool hecha = false;

    void preparar() {
        g_textureManager->colaDiferida = &apuntadas;
        g_textureManager->loadAllBlockTextures();      // solo apunta
        g_textureManager->colaDiferida = nullptr;
        // Mientras dura la carga, los mipmaps del array se rehacen por tandas
        // (ver rehacerMipmapsDelArray): es lo que mas trababa el menu.
        g_textureManager->mipmapsPorTandas = true;
        // El otro hilo empieza ya a descomprimir, en el orden en que se piden.
        std::vector<std::string> rutas;
        for (const std::string& a : apuntadas)
            if (!a.empty() && a[0] != '#') rutas.push_back(g_textureManager->rutaCompleta(a));
        g_prewarmListar = &rutas;
        prewarmItemTextures();
        g_prewarmListar = nullptr;
        Predecod::empezar(std::move(rutas));
    }
    // `enMenu`: se carga a ratos con el menu abierto. Entonces NO se genera el
    // terreno de alrededor del origen (fases 4 y 5): eran 13 chunks de ~100 ms
    // cada uno a costa del menu, y entrar a un mundo los tira (World vacia sus
    // chunks al cargar la partida).
    bool paso(double segundos, bool enMenu = false) {
        if (hecha) return true;
        const double t0 = glfwGetTime();
        do {
            const double tPaso = glfwGetTime();
            const int faseAntes = fase;
            const size_t sigAntes = siguiente;
            struct AlSalir {
                double t; int f; size_t s; CargaDeArranque* c;
                ~AlSalir() {
                    // Un paso que tarda se apunta: es un tiron en el menu.
                    if (glfwGetTime() - t > 0.040) {
                        char b[160];
                        snprintf(b, sizeof(b), "  paso lento: fase %d, %s", f,
                                 (f == 0 && s < c->apuntadas.size()) ? c->apuntadas[s].c_str() : "-");
                        marcaDeArranque(b);
                    }
                }
            } alSalir{ tPaso, faseAntes, sigAntes, this };
            if (fase == 0) {
                if (siguiente < apuntadas.size()) {
                    // Si el otro hilo aun la esta descomprimiendo, este cuadro no espera.
                    if (enMenu && apuntadas[siguiente][0] != '#' &&
                        Predecod::falta(g_textureManager->rutaCompleta(apuntadas[siguiente]))) return false;
                    g_textureManager->cargarLoApuntado(apuntadas[siguiente++]);
                }
                else fase = 1;
            } else if (fase == 1) {
                // Las seis caras de cada bloque, de uno en uno.
                if (idCaras <= BLOCK_TYPE_MAX) {
                    for (int cara = 0; cara < 6; ++cara) g_textureManager->getBlockTexture((BlockType)idCaras, cara);
                    ++idCaras;
                } else fase = 2;
            } else if (fase == 2) {
                g_textureManager->precargarTodasLasCaras();     // lo que quede (las tunas...)
                fase = 3;
            } else if (fase == 3) {
                // ⭐ LOS ICONOS TAMBIEN VAN CON LOS MIPMAPS POR TANDAS (2026-12-17).
                // PEDIDO: "has un agente que mejore el rendiminto y tiempo de
                // carga y actualizacion".
                // Antes `mipmapsPorTandas` se apagaba ANTES de los iconos, y
                // cada icono (~230, casi todos con capa en el array) rehacia
                // los mipmaps del array ENTERO: una espera a la GPU por icono
                // (NtGdiDdDDIWaitForSynchronizationObject en VW_MUESTREO).
                // Ahora se apaga DESPUES: se rehacen cada MIPMAPS_CADA capas y
                // una ultima vez aqui, con todas las capas ya puestas. El array
                // queda identico (glGenerateMipmap parte siempre del nivel 0).
                // MEDIDO ([CARGA] "fase 3: iconos", banco, UHD 620, A/B
                // intercalado, mediana de 3): 738 -> 157 ms.
                g_prewarmLimite = enMenu ? t0 + segundos : 0.0;
                prewarmItemTextures();
                g_prewarmLimite = 0.0;
                if (!enMenu) marcaDeArranque("  fase 3: iconos de los items (prewarm)");
                if (g_prewarmFalta) return false;
                // Ya estan todas las texturas de bloque e iconos: los mipmaps,
                // al dia, y desde aqui cada textura que llegue tarde los rehace
                // como siempre.
                g_textureManager->mipmapsPorTandas = false;
                if (g_textureManager->mipmapsPendientes) g_textureManager->rehacerMipmapsDelArray();
                if (!enMenu) marcaDeArranque("  fase 3: mipmaps del array");
                // Los 16 cuadros del agua, en otro hilo desde ya (ver
                // TextureManager::prepararAguaAnimadaEnFondo).
                g_textureManager->prepararAguaAnimadaEnFondo();
                // Entrando directo a un mundo: el cesped 3D antes de mallar
                // nada (ver World::prepararCespedDenso). Despues de los iconos:
                // el del bloque de pasto sigue siendo su PNG, como siempre.
                if (!enMenu && g_gameState) g_gameState->world.prepararCespedDenso();
                // ⭐ EL ORIGEN YA NO SE GENERA AQUI, EN SERIE (2026-12-17).
                // PEDIDO: "has un agente que mejore el rendiminto y tiempo de
                // carga". Las fases 4 y 5 generaban y mallaban los chunks de
                // alrededor de (0,0,0) en ESTE hilo, uno detras de otro, con los
                // hilos de trabajo aun parados (arrancan en la fase 6). Y solo
                // sirven si el jugador esta en el origen: en un mundo guardado
                // lejos de alli eran trabajo tirado. Ahora se salta a la 6 (como
                // ya hacia el menu): los hilos generan, en paralelo y por
                // prioridad, lo que rodea al jugador de verdad. Mismo generador,
                // mismo terreno. VW_CARGA_ORIGEN=1 deja lo de antes (A/B).
                // MEDIDO (banco, entrada directa, mismo .exe, mediana de 3):
                // texturas listas 2260 -> 1731 ms, chunks de alrededor listos
                // 2934 -> 2770 ms, primer cuadro 3575 -> 3313 ms.
                static const bool conOrigen = getenv("VW_CARGA_ORIGEN") != nullptr;
                fase = enMenu ? 6 : 4;
                if (!conOrigen) fase = 6;
            } else if (fase == 4) {
                // El terreno de alrededor del origen, chunk a chunk (lo que
                // hacia generateInitialChunks(2) de un tiron, con la ventana
                // todavia en blanco).
                if (porGenerar.empty() && !listaHecha) {
                    listaHecha = true;
                    const int R = 2;
                    porGenerar.push_back(Vec3i(0, 0, 0));
                    for (int r = 1; r <= R; ++r)
                        for (int x = -r; x <= r; ++x)
                            for (int z = -r; z <= r; ++z)
                                if ((std::abs(x) == r || std::abs(z) == r) && x * x + z * z <= R * R)
                                    porGenerar.push_back(Vec3i(x, 0, z));
                }
                if (iGenerar < porGenerar.size()) {
                    try { g_gameState->world.getOrCreateChunk(porGenerar[iGenerar]); } catch (...) {}
                    ++iGenerar;
                } else fase = 5;
            } else if (fase == 5) {
                // Y sus mallas, de una en una (como mucho 20, igual que antes).
                bool queda = false;
                if (mallasHechas < 20) {
                    try { queda = g_gameState->world.construirUnaMallaPendiente(); } catch (...) {}
                    ++mallasHechas;
                }
                if (!queda) fase = 6;
            } else if (fase == 6) {
                g_gameState->world.finishInitialGeneration();      // arranca los hilos de trabajo
                fase = 7;
            } else {
                hecha = true;
                Predecod::cerrar();
                marcaDeArranque("texturas y terreno inicial listos (con el menu ya abierto)");
                return true;
            }
            // Cada fase que acaba, al cronometro (solo fuera del menu: ahi se
            // reparte por cuadros y la marca no diria nada).
            if (fase != faseAntes && !enMenu) {
                char b[48];
                snprintf(b, sizeof(b), "  fase %d terminada", faseAntes);
                marcaDeArranque(b);
            }
        } while (glfwGetTime() - t0 < segundos);
        return false;
    }
    void todo() { while (!paso(1e9)) {} }
};
void marcaDeArranque(const char* paso);

// ⭐ EL AUDIO SE RECOGE CUANDO ESTA LISTO, NO ANTES DEL MENU (2026-12-20).
// PEDIDO: "mejora el rendimiento,tiempo de carga". El dispositivo ya se abria
// en otro hilo (waveOutOpen), pero el principal lo esperaba (join) antes de
// ensenar el menu.
// MEDIDO ([CARGA] "mezclador (espera al hilo de waveOutOpen)", banco, base
// actual): esa espera fue de 0,6 s y hasta de 1,8 s, y varia mucho de un
// arranque a otro (es el servicio de audio de Windows, no el juego).
// Ahora el menu sale sin esperarlo: cada cuadro se mira si el hilo acabo y,
// en cuanto acaba, se recoge y se hace lo de siempre (volumen, musica, pasos).
// Entrando a un mundo se espera, para que el mundo tenga sonido desde el
// primer cuadro, como antes. Hasta entonces g_audioListo es false y nadie
// toca el mezclador (el clic de un boton en ese medio segundo no suena).
struct AudioDeArranque {
    std::thread hilo;
    std::atomic<bool> hecho{ false };
    bool abierto = false;
    bool recogido = false;
    void empezar() {
        hilo = std::thread([this] { abierto = g_audioMixer.init(); hecho.store(true); });
    }
    // Lo recoge si ya acabo (o, con `esperar`, esperandolo). true si ya esta.
    bool recoger(bool esperar) {
        if (recogido) return true;
        if (!esperar && !hecho.load()) return false;
        if (hilo.joinable()) hilo.join();
        recogido = true;
        if (abierto) {
            marcaDeArranque("mezclador (hilo de waveOutOpen recogido)");
            g_audioMixer.setMasterVolume(0.85f);   // con el limitador suave del mezclador
            // La musica: las piezas de sounds/Music, barajadas distinto cada vez.
            g_musica.iniciar(gamePath("sounds/Music"), (uint32_t)time(nullptr));
            marcaDeArranque("mezclador y musica");
            std::cout << "[MUSICA] " << g_musica.cuantas() << " piezas" << std::endl;
            g_footsteps.init(&g_audioMixer);
            std::cout << "Audio inicializado (waveOut " << Audio::AudioMixer::SAMPLE_RATE
                      << " Hz, pasos sintetizados)" << std::endl;
            g_audioListo.store(true);
        } else {
            std::cout << "AVISO: no se pudo abrir el dispositivo de audio." << std::endl;
        }
        return true;
    }
    ~AudioDeArranque() { if (hilo.joinable()) hilo.join(); }
};
int main();

// ⭐ LA VERSION DEL JUEGO (motor/Version.cpp). Version.h cambia en cada build
// (lleva la hora): si lo incluyera esta cabecera, o cualquier modulo, cada build
// recompilaria ese modulo aunque no se hubiera tocado nada.
const char* versionDelJuego();   // GAME_VERSION_STRING
const char* fechaDelBuild();     // GAME_BUILD_DATE
