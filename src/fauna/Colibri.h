#pragma once
// ============================================================================
// ⭐ EL COLIBRI EN EL MUNDO: GENERADOR, IA, TABLA DE ESPECIES Y MALLAS
// ============================================================================
// PEDIDO (2026-12-05): "implementa el generador de colibri".
// PEDIDO (2026-12-15): "quiero que implementes un nuevo mob: [colibri garganta
// rubi] y con este texture map". Desde aqui el motor es UNO y las especies son
// FILAS de una tabla (ver "LA TABLA DE ESPECIES" abajo): parametros de vuelo,
// territorio, flores preferidas, estacionalidad (residente o migratoria),
// habitat, nido, mallas y atlas por sexo, e iridiscencia por zona y sexo.
//
// Es la PRIMERA criatura que vuela: el pecari pisa suelo (gravedad, escalon,
// pendiente) y nada de eso sirve aqui. Este archivo es independiente del motor
// (no hace GL ni lee el mundo directamente): el mundo entra por IMundo y el
// dibujo lo hace main.cpp con las mallas que deja preparadas cargarObj.
//
// DE DONDE SALE CADA NUMERO ("AI simulator", la misma regla de siempre: no se
// inventa comportamiento; lo que la literatura no da se marca):
//
//   21_COLIBRI_IA.json
//     * Estados y su coste metabolico (x tasa en percha, MEDIDO):
//         PERCHADO 1.0 · VUELO_ESTACIONARIO 10 · VUELO_DIRECCIONAL 7 ·
//         PERSECUCION 12 · TORPOR (profundo) 0.013
//     * Tres reservas 0..1 (azucar, grasa); el azucar pasa a grasa al 85 %.
//       El torpor profundo se dispara con la grasa bajo 0.35.
//     * Memoria de flores: 12 plazas, utilidad U = recarga*calidad/(1+coste).
//     * Revisita de una flor: 10-40 min de juego (1 dia = 24 min reales).
//     * Solitario y territorial: aparece SOLO, nunca en grupo, y NUNCA donde
//       no hay flores (regla dura). Ventaja del residente: 1.3.
//   20_COLIBRI_BIOLOGIA.json
//     * Diurno, bimodal (alba y atardecer), y menos del 25 % del dia volando:
//       sale solo del balance de energia, no de un horario.
//   AI simulator/ColibriModelo3D.h
//     * 1 bloque = 0.60 m (LADO_BLOQUE_M). Las mallas vienen en metros.
//     * Inclinacion del cuerpo por postura y aleteo visual a 12 Hz.
//   AI simulator/Mamiferos/Colibris/24-27_COLIBRI_GARGANTA_RUBI_*.json
//     * Caza al vuelo desde la percha ("hawking"), retroceso al dejar la flor,
//       migracion (en Mexico es INVERNANTE) y dimorfismo: ver
//       fauna/ColibriGargantaRubi.h, que registra esa especie en la tabla.
//
//   AUSENTE en los JSON: la velocidad de crucero. Se toma 6 m/s (ESTIMADO, a
//   la baja de lo citado para troquilidos en vuelo directo, 8-12 m/s): el
//   jugador lo sigue con la vista y no cruza el mapa en un parpadeo.
//
// COSTE. Como mucho MAX_VIVOS a la vez (pocos: son solitarios y territoriales),
// todos cerca del jugador. Logica O(n^2) con n <= 8 y un sondeo de flores
// acotado por cuadro. Nada se guarda: se re-derivan como el pecari.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "../BlockType.h"
#include "../BloqueCompuesto.h"
#include "../audio/ColibriSonido.h"   // solo el struct TimbreColibri (datos)

namespace Colibries {

constexpr float LADO_BLOQUE_M   = 0.60f;          // ColibriModelo3D.h
constexpr int   MAX_VIVOS       = 8;
constexpr float RADIO_VIDA      = 64.0f;          // bloques: mas lejos, se retira
constexpr float RADIO_BUSCA     = 40.0f;          // donde mira flores para aparecer
constexpr float VEL_CRUCERO     = 6.0f / LADO_BLOQUE_M;    // ESTIMADO, ver arriba
constexpr float VEL_HUIDA       = 9.0f / LADO_BLOQUE_M;
constexpr float SEG_DIA         = 24.0f * 60.0f;  // 1 dia de juego = 24 min
constexpr int   MEMORIA_FLORES  = 12;             // 21_COLIBRI_IA.json

// Coste por estado (x tasa en percha). 21_COLIBRI_IA.json, MEDIDO.
// CAZA y RETROCESO (2026-12-15): la caza al vuelo son salidas rapidas con
// quiebros, como la persecucion (12, INFERIDO); el retroceso es cernido (10).
// CORTEJO (2026-12-17, PEDIDO: "cortejo del macho: despliegue en pendulo/U"):
// el macho vuela arcos delante de una hembra posada; cuesta como la persecucion.
enum Estado : uint8_t { PERCHADO, ESTACIONARIO, DIRECCIONAL, PERSECUCION, TORPOR, HUIDA, CAZA, RETROCESO, CORTEJO };
inline float costeDe(Estado e) {
    switch (e) {
        case PERCHADO:     return 1.0f;
        case ESTACIONARIO: return 10.0f;
        case DIRECCIONAL:  return 7.0f;
        case PERSECUCION:  return 12.0f;
        case HUIDA:        return 12.0f;
        case TORPOR:       return 0.013f;
        case CAZA:         return 12.0f;
        case RETROCESO:    return 10.0f;
        case CORTEJO:      return 12.0f;
    }
    return 1.0f;
}

// Cual de las cuatro mallas (OBJ) lleva cada estado.
enum Pose : uint8_t { P_PERCHADO = 0, P_ESTACIONARIO, P_DIRECCIONAL, P_TORPOR, N_POSES };
inline Pose poseDe(Estado e) {
    switch (e) {
        case PERCHADO:     return P_PERCHADO;
        case TORPOR:       return P_TORPOR;
        case ESTACIONARIO: return P_ESTACIONARIO;
        case RETROCESO:    return P_ESTACIONARIO;
        default:           return P_DIRECCIONAL;
    }
}

// ¿Da nectar este bloque? Flores abiertas del mundo y las inflorescencias del
// ixtle y del agave azul (el JSON nombra el ixtle en flor como fuente).
inline bool daNectar(BlockType t) {
    if (Compuesto::Flor::esFlor(t)) return Compuesto::Flor::etapaDe(t) == Compuesto::Flor::ABIERTA;
    return t == BLOCK_IXTLE_CON_FLOR || t == BLOCK_AGAVE_AZUL_FLOR;
}
// Calidad relativa del nectar (INFERIDO: las inflorescencias grandes dan mas).
inline float calidadDe(BlockType t) {
    return (t == BLOCK_IXTLE_CON_FLOR || t == BLOCK_AGAVE_AZUL_FLOR) ? 1.4f : 1.0f;
}

// ============================================================================
// ⭐ LA TABLA DE ESPECIES
// ============================================================================
// Una especie nueva es UNA FILA: se rellena un `Especie` y se registra con
// registrarEspecie() desde su propio header (ver fauna/ColibriGargantaRubi.h):
//
//     inline const int ID_MI_COLIBRI = Colibries::registrarEspecie(miColibri());
//
// El motor (IA, aparicion, dibujo) no se toca. Lo que es de FORMA (pico recto,
// curvo o ancho; cola ahorquillada o redonda; color del pico) vive en las
// mallas y el atlas de la especie: la tabla solo dice que archivos son.
//
// IRIDISCENCIA. Las mallas pueden traer dos pesos por vertice (extension
// "v x y z gorguera dorso" del OBJ). Cada zona multiplica el color del atlas
// por un color que va de `sombra` (contraluz, sin sol directo: la gorguera
// del rubi se ve NEGRA) a `sol` (reflejo especular hacia la camara: roja
// encendida), segun pow(max(0, N.H), exponente) con H = (sol + vista)/|..|.
// Con colores distintos sirve igual para el rojo del rubi, el verde del
// berilo o el azul zafiro del pico ancho.
struct Iridiscencia {
    bool  activa = false;
    float sol[3]    = { 1.0f, 1.0f, 1.0f };
    float sombra[3] = { 1.0f, 1.0f, 1.0f };
    float exponente = 4.0f;
};
// pow(s, e) para el brillo: con e entero (los de la tabla) son productos, no
// std::pow. MEDIDO (banco de CPU aparte, 782 triangulos, el color de cada
// vertice de un ave): 54-80 us con std::pow, 30-52 us con esto (maquina cargada).
inline float potencia(float s, float e) {
    const int n = (int)e;
    if ((float)n == e && n >= 0 && n <= 8) {
        float r = 1.0f;
        for (int i = 0; i < n; ++i) r *= s;
        return r;
    }
    return std::pow(s, e);
}
struct Aspecto {                    // lo que cambia con el sexo
    const char* atlas = "";         // PNG en la carpeta de la especie
    Iridiscencia gorguera, dorso;
    float escala = 1.0f;            // tamano relativo al modelo (hembra mayor en el rubi)
};
enum class Aleteo : uint8_t {
    ALTERNA_MALLAS,                 // el generico: alterna estacionario/direccional a aleteoVisualHz
    BORRON                          // la malla trae un abanico translucido (grupo "borron" del OBJ)
};

// ----------------------------------------------------------------------------
// ⭐ LA ANIMACION DE UNA ESPECIE (la usa fauna/ColibriAnim.h)
// ----------------------------------------------------------------------------
// PEDIDO (2026-12-17): "DALE ANIMACIONES Y SONIDOS A LOS COLIBRIS". Valores por
// defecto NEUTROS (los del generico y de Trochilidae en general): una especie
// que no los rellena se anima bien sin tocar el motor. Cada especie pone los
// suyos, con su origen (MEDIDO / ESTIMADO), en su header y en sus JSON IA/ANATOMIA.
enum class Cortejo : uint8_t { NINGUNO = 0, U = 1, PENDULO = 2 };
struct ParamAnim {
    // Lo que trae HORNEADO cada malla (grados; morro arriba > 0). La animacion
    // dibuja su propio cabeceo y gira cada malla por la diferencia: cambiar de
    // malla no da saltos. Por defecto, los de AI simulator/ColibriModelo3D.h.
    float cabeceoMalla[N_POSES]  = { 25.0f, 45.0f, 5.0f, 30.0f };
    float cabezaMalla[N_POSES]   = { -20.0f, -40.0f, 0.0f, 40.0f };
    float ahuecadoMalla[N_POSES] = { 1.0f, 1.0f, 1.0f, 1.12f };
    // Aleteo REAL (el del sonido y el de las alas dibujadas). 0 = el medio de
    // aleteoRealMin/MaxHz de la especie, o 45 Hz si tampoco hay.
    float aleteoCernidoHz = 0.0f;
    float factorMacho = 1.0f;          // el macho bate mas rapido (alas menores)
    float factorAvance = 1.0f;         // aleteo en vuelo directo respecto al cernido
    float factorPersecucion = 1.12f;   // en persecucion, huida y caza (ESTIMADO)
    // Cinematica: MEDIDO para Selasphorus rufus en cernido (Tobalske et al.
    // 2007, J Exp Biol 210: amplitud 111 +-2 grados, plano del golpe 15 +-4
    // grados); lo demas ESTIMADO.
    float amplitudGrados = 111.0f;
    float planoCernido = 15.0f, planoAvance = 55.0f;   // grados sobre la horizontal
    float ochoGrados = 9.0f;           // elevacion del ocho que traza la punta (INFERIDO)
    float ataqueGrados = 40.0f;        // angulo de ataque medio del ala (ESTIMADO)
    float largoAlaM = 0.045f;          // hombro-punta del ala abierta (m)
    // Conducta visible (ESTIMADO salvo nota)
    float vigilanciaHz = 1.2f;         // giros rapidos de cabeza por segundo, vigilando
    float acicalaPorMin = 1.0f, estiraPorMin = 0.5f, sacudePorMin = 0.5f;
    float colaMeneoPorMin = 20.0f;     // sube y baja de la cola, posado
    float respiraHz = 4.0f;            // posado y despierto
    float respiraTorporHz = 0.35f;     // en torpor, lenta
    // Cortejo del macho: solo si la especie anida en Mexico y en temporada.
    Cortejo cortejo = Cortejo::NINGUNO;
    float cortejoAncho = 3.0f, cortejoAlto = 2.0f;   // bloques del arco
    float cortejoPeriodo = 2.0f;                     // s por vaiven (ida o vuelta)
    int   cortejoDiaIni = 0, cortejoDiaFin = -1;     // dia del ano; Fin < Ini = nunca
    float cortejoPorMin = 0.8f;                      // intentos por minuto posado
};
struct Especie {
    const char* id = "";            // clave unica ("generico", "garganta_rubi", ...)
    const char* nombre = "";
    const char* cientifico = "";
    const char* carpeta = "";       // dentro de resourcepacks/Modelos/Animales/
    const char* mallas[N_POSES] = { "", "", "", "" };   // un OBJ por Pose
    const char* mallaNido = "";     // documental; solo se dibuja si anidaEnMexico
    Aspecto macho, hembra;
    float fraccionMachos = 0.5f;
    // --- vuelo ---
    Aleteo aleteo = Aleteo::ALTERNA_MALLAS;
    float aleteoVisualHz = 12.0f;   // el que se dibuja (a 60 FPS no se ve el real)
    float aleteoRealMinHz = 0.0f, aleteoRealMaxHz = 0.0f;   // documental (MEDIDO si se sabe)
    bool  sombreado = false;        // luz por normal en el dibujo (las mallas nuevas traen normales buenas)
    float velCrucero = VEL_CRUCERO, velHuida = VEL_HUIDA;   // bloques/s
    float agilidad = 6.0f;          // 1/s: lo rapido que iguala la velocidad deseada
    float frenado = 3.0f;           // v <= frenado*d + 0.5: cuanto antes se clava al llegar
    // --- conducta ---
    float radioTerritorio = 8.0f;   // bloques alrededor de su posadero
    float cazaPorMinuto = 0.0f;     // salidas de caza al vuelo desde la percha (de dia)
    bool  retrocedeDeLaFlor = false;   // al terminar, se aparta hacia atras y de lado antes de girar
    float preferenciaFlor[Compuesto::Flor::N_ESPECIES] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float preferenciaInflorescencia = 1.0f;   // ixtle y agave en flor
    float alturaPercha = 0.05f;     // bloques del centro del cuerpo sobre la cara de arriba del posadero
    // --- donde y cuando ---
    bool  migratoria = false;       // si no, residente todo el ano
    int   llegadaIni = 0, llegadaFin = 0, salidaIni = 0, salidaFin = 0;   // dia del ano 0..364
    bool  anidaEnMexico = true;
    uint32_t biomas = 0;            // bit (1 << BiomeType); 0 = cualquiera
    float abundancia = 1.0f;        // peso relativo al elegir que especie aparece
    // --- animacion y sonido (2026-12-17; ParamAnim arriba, audio/ColibriSonido.h) ---
    ParamAnim anim;
    Audio::TimbreColibri sonido;
};

inline const Aspecto& aspectoDe(const Especie& e, bool macho) { return macho ? e.macho : e.hembra; }

// El colibri de 2026-12-05 tal cual estaba (sus numeros no cambian).
inline Especie especieGenerica() {
    Especie e;
    e.id = "generico"; e.nombre = "Colibri"; e.cientifico = "Cynanthus latirostris (forma)";
    e.carpeta = "Colibri";
    e.mallas[P_PERCHADO] = "colibri_perchado.obj"; e.mallas[P_ESTACIONARIO] = "colibri_vuelo_estacionario.obj";
    e.mallas[P_DIRECCIONAL] = "colibri_vuelo_direccional.obj"; e.mallas[P_TORPOR] = "colibri_torpor.obj";
    e.macho.atlas = "colibri_atlas.png"; e.hembra.atlas = "colibri_atlas.png";
    e.preferenciaInflorescencia = 1.0f;   // calidadDe() ya da el 1.4 de las inflorescencias
    return e;
}

inline std::vector<Especie>& tablaEspecies() {
    static std::vector<Especie> t{ especieGenerica() };   // la 0 es siempre el generico
    return t;
}
// Registra (o reemplaza, si el id ya esta) y devuelve su indice.
inline int registrarEspecie(const Especie& e) {
    std::vector<Especie>& t = tablaEspecies();
    for (size_t i = 0; i < t.size(); ++i)
        if (std::strcmp(t[i].id, e.id) == 0) { t[i] = e; return (int)i; }
    t.push_back(e);
    return (int)t.size() - 1;
}
inline int numEspecies() { return (int)tablaEspecies().size(); }
inline const Especie& especieDe(int i) {
    const std::vector<Especie>& t = tablaEspecies();
    return t[(i >= 0 && i < (int)t.size()) ? (size_t)i : 0];
}
inline int buscarEspecie(const char* id) {
    const std::vector<Especie>& t = tablaEspecies();
    for (size_t i = 0; i < t.size(); ++i) if (std::strcmp(t[i].id, id) == 0) return (int)i;
    return -1;
}

// Calidad de una flor PARA UNA ESPECIE: la del nectar por su preferencia.
inline float calidadPara(const Especie& e, BlockType t) {
    if (Compuesto::Flor::esFlor(t)) return calidadDe(t) * e.preferenciaFlor[Compuesto::Flor::especieDe(t) % Compuesto::Flor::N_ESPECIES];
    return calidadDe(t) * e.preferenciaInflorescencia;
}

// ----------------------------------------------------------------------------
// EL CALENDARIO
// ----------------------------------------------------------------------------
// El juego NO tiene estaciones (el cielo usa una declinacion solar fija, ver
// dibujarCieloYAstros). Para la migracion hace falta un dia del ano: se cuenta
// desde el reloj del mundo (1 dia de juego = 1 dia de calendario, la misma
// escala que usa la IA) empezando en DIA_INICIAL. Si algun dia hay estaciones,
// basta con pasar su dia del ano en Mundo::diaDelAno.
constexpr int DIAS_POR_ANO = 365;
// Mundo nuevo: 16 de noviembre (ESTIMADO, decision de juego): pleno invierno
// para las migratorias, que asi se ven desde el principio.
constexpr int DIA_INICIAL = 319;
inline float diaDelAnoDeJuego(double diasDelMundo) {
    double d = std::fmod((double)DIA_INICIAL + (diasDelMundo < 0 ? 0.0 : diasDelMundo), (double)DIAS_POR_ANO);
    return (float)d;
}
// Distancia hacia delante en el anillo de dias (a -> b).
inline float diasHasta(float a, float b) {
    float d = b - a;
    while (d < 0) d += (float)DIAS_POR_ANO;
    while (d >= (float)DIAS_POR_ANO) d -= (float)DIAS_POR_ANO;
    return d;
}
// 0..1: cuanta de la poblacion invernante esta. Rampa de llegada, pleno,
// rampa de salida, ausente. Residentes (o sin calendario: dia < 0): 1.
inline float presencia(const Especie& e, float dia) {
    if (!e.migratoria || dia < 0) return 1.0f;
    const float dLleg = diasHasta((float)e.llegadaIni, dia);
    const float rampaL = (float)((e.llegadaFin - e.llegadaIni + DIAS_POR_ANO) % DIAS_POR_ANO);
    const float hastaSalidaFin = diasHasta((float)e.llegadaIni, (float)e.salidaFin);
    const float hastaSalidaIni = diasHasta((float)e.llegadaIni, (float)e.salidaIni);
    if (dLleg > hastaSalidaFin) return 0.0f;                       // fuera de temporada
    if (dLleg < rampaL) return rampaL > 0 ? dLleg / rampaL : 1.0f; // llegando
    if (dLleg <= hastaSalidaIni) return 1.0f;                      // pleno invierno
    const float rampaS = hastaSalidaFin - hastaSalidaIni;
    return rampaS > 0 ? 1.0f - (dLleg - hastaSalidaIni) / rampaS : 0.0f;   // se van
}

// ----------------------------------------------------------------------------
// EL SOL (para la iridiscencia)
// ----------------------------------------------------------------------------
// La misma geometria que dibujarCieloYAstros (latitud 23, declinacion 8,
// +X este, -Z norte... ver alli). Devuelve la direccion HACIA el sol.
inline void direccionDelSol(float hora, float& x, float& y, float& z) {
    const double G = 3.14159265358979 / 180.0, LAT = 23.0 * G, DEC = 8.0 * G;
    const double H = ((double)hora - 12.0) * 15.0 * G;
    const double senAlt = std::sin(LAT) * std::sin(DEC) + std::cos(LAT) * std::cos(DEC) * std::cos(H);
    const double alt = std::asin(senAlt < -1 ? -1 : (senAlt > 1 ? 1 : senAlt));
    double cosAz = (std::sin(DEC) - std::sin(alt) * std::sin(LAT)) / (std::cos(alt) * std::cos(LAT) + 1e-9);
    double az = std::acos(cosAz < -1 ? -1 : (cosAz > 1 ? 1 : cosAz));
    if (std::sin(H) > 0.0) az = 2.0 * 3.14159265358979 - az;
    x = (float)(std::cos(alt) * std::sin(az)); y = (float)std::sin(alt); z = (float)(-std::cos(alt) * std::cos(az));
}

// ----------------------------------------------------------------------------
// EL MUNDO, VISTO DESDE EL COLIBRI
// ----------------------------------------------------------------------------
struct IMundo {
    virtual ~IMundo() = default;
    virtual BlockType bloque(int x, int y, int z) const = 0;
    virtual int sueloEn(int x, int z) const = 0;      // y del primer macizo bajando
    virtual bool cargado(int x, int z) const = 0;
    virtual int bioma(int, int) const { return -1; }  // BiomeType; -1 = no se sabe
};
inline bool solido(BlockType t) {
    return t != BLOCK_AIR && t != BLOCK_WATER && !daNectar(t) && t != BLOCK_TALLGRASS &&
           !Compuesto::Flor::esFlor(t);
}
inline bool habitatAdmite(const Especie& e, int bioma) {
    if (e.biomas == 0 || bioma < 0 || bioma >= 32) return true;
    return (e.biomas >> bioma) & 1u;
}

// ----------------------------------------------------------------------------
// UNA FLOR RECORDADA
// ----------------------------------------------------------------------------
struct Flor { int x, y, z; float calidad; double ultimaVisita; };

// ----------------------------------------------------------------------------
// ⭐ EL ESTADO DE ANIMACION DE UN AVE (lo mueve fauna/ColibriAnim.h)
// ----------------------------------------------------------------------------
// Muelles (valor + velocidad) para que todo cambie sin tirones, el aleteo
// integrado y los gestos en curso. Solo datos: la IA no lo lee; el dibujo y
// el sonido si.
struct Muelle { float x = 0, v = 0; };
enum class Gesto : uint8_t { NINGUNO = 0, ACICALAR, ESTIRAR_ALA, SACUDIR };
struct Animacion {
    bool iniciada = false;
    Muelle cabeceo, alabeo, cabezaYaw, cabezaPitch, colaAbre, colaPitch, ahuecado, patas, alas, pico, gorguera;
    float faseAla = 0;         // ciclos (aleteo REAL integrado)
    float faseVisual = 0;      // ciclos (la que se dibuja: submuestreada sin aliasing)
    float pasoVisual = 0;      // ciclos que avanzo en el ultimo cuadro
    float hz = 0;              // aleteo real ahora
    float plano = 15.0f, amplitud = 0.0f;   // grados
    float yawDibujo = 0, giro = 0;          // el yaw que se dibuja (suave) y su giro, rad/s filtrado
    float reloj = 0;                        // segundos de animacion
    float vyFiltrada = 0, velFiltrada = 0;
    float respira = 0;         // fase (ciclos)
    float sacadaYaw = 0, sacadaPitch = 0, tSacada = 0;   // vigilancia: a donde mira y cuando cambia
    float tMeneo = 0, meneo = 0;            // cola posado
    Gesto gesto = Gesto::NINGUNO; float tGesto = 0, durGesto = 0; int8_t ladoGesto = 1;
    float tGestoProx = 2.0f;
    float tLlamada = 3.0f;     // proximo chip de contacto
    uint8_t estadoPrev = 255;
    uint8_t pose = 0;          // la malla que se dibuja (Pose), con histeresis en vuelo
    // Cambio de malla sin tirones: la anterior y cuanto se ha mezclado (0..1). La
    // cabeza de la nueva nace donde estaba la de la vieja y llega a la suya en
    // ~0,3 s (las mallas horneadas no coinciden: hasta 10 mm en el torpor).
    uint8_t poseAnt = 255; float mezclaPose = 1.0f;
    float tCabezaLenta = 0;    // al entrar o salir del torpor la cabeza se mueve despacio
    float tEnEstado = 0;
    float cortejoU = 0;        // -1..1: donde va en el arco (el silbido del fondo)
    uint8_t evento = 0;        // Audio::Llamada pendiente (el juego la consume y pone 0)
    float ox = 0, oy = 0, oz = 0;   // desplazamiento SOLO visual (bloques: picoteo de la flor)
    uint32_t azar = 0x1234567u;
};

struct Ave {
    float x, y, z;           // centro del cuerpo, en bloques
    float vx = 0, vy = 0, vz = 0;
    float yaw = 0;           // hacia donde apunta el pico (radianes, 0 = +Z)
    Estado estado = PERCHADO;
    float tEstado = 0;       // segundos en el estado actual
    float duracion = 3;      // cuanto quiere seguir en el
    float azucar = 0.6f, grasa = 0.6f;
    float tx = 0, ty = 0, tz = 0;   // objetivo
    int florObjetivo = -1;
    int rival = -1;
    float percheX, percheY, percheZ;   // su posadero (centro de su territorio)
    Flor memoria[MEMORIA_FLORES];
    int nMemoria = 0;
    uint32_t azar;
    float fase;              // de aleteo y balanceo, para que no vayan al unisono
    bool vivo = true;
    float calma = 0;           // s sin asustarse del jugador (el recien soltado a mano)
    uint8_t especie = 0;     // indice en la tabla de especies
    bool macho = true;
    int8_t tramosCaza = 0;   // quiebros que le quedan a la salida de caza
    uint32_t ident = 0;      // identidad estable (la voz de su zumbido); 0 = sin asignar
    Animacion anim;          // lo que se DIBUJA (fauna/ColibriAnim.h); la IA no lo lee

    float r01() { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
                  return (float)(azar & 0xFFFFFF) / (float)0x1000000; }
};

// ----------------------------------------------------------------------------
// LAS MALLAS: un OBJ por pose (resourcepacks/Modelos/Animales/<carpeta>/)
// ----------------------------------------------------------------------------
// Sopa de triangulos (cada cara trae sus 3 vertices). Se guardan ya en
// BLOQUES y con la UV del atlas: x,y,z,u,v por vertice. Si el OBJ las trae,
// tambien: normal (nx,ny,nz) y los dos pesos de iridiscencia (gorguera,
// dorso) por vertice, y el PASE de cada triangulo por su grupo ("g borron":
// el abanico translucido de las alas; lo demas, prueba de alfa).
struct Malla {
    std::vector<float> v;        // x,y,z,u,v
    std::vector<float> n;        // nx,ny,nz (vacia si el OBJ no trae normales)
    std::vector<float> w;        // gorguera,dorso
    std::vector<uint8_t> borron; // 1 por triangulo
    size_t triangulos() const { return v.size() / 15; }
};
inline bool cargarObj(const std::string& ruta, Malla& m) {
    FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    std::vector<float> P, T, N, W;
    m.v.clear(); m.n.clear(); m.w.clear(); m.borron.clear();
    bool grupoBorron = false, hayNormales = false;
    char linea[256];
    while (std::fgets(linea, sizeof(linea), f)) {
        if (linea[0] == 'v' && linea[1] == ' ') {
            float a, b, c, g = 0, d = 0;
            const int k = std::sscanf(linea + 2, "%f %f %f %f %f", &a, &b, &c, &g, &d);
            if (k >= 3) {
                P.push_back(a / LADO_BLOQUE_M); P.push_back(b / LADO_BLOQUE_M); P.push_back(c / LADO_BLOQUE_M);
                W.push_back(k >= 4 ? g : 0.0f); W.push_back(k >= 5 ? d : 0.0f);
            }
        } else if (linea[0] == 'v' && linea[1] == 't') {
            float a, b; if (std::sscanf(linea + 3, "%f %f", &a, &b) == 2) { T.push_back(a); T.push_back(b); }
        } else if (linea[0] == 'v' && linea[1] == 'n') {
            float a, b, c; if (std::sscanf(linea + 3, "%f %f %f", &a, &b, &c) == 3) { N.push_back(a); N.push_back(b); N.push_back(c); }
        } else if (linea[0] == 'g' && linea[1] == ' ') {
            grupoBorron = std::strncmp(linea + 2, "borron", 6) == 0;
        } else if (linea[0] == 'f' && linea[1] == ' ') {
            int p[3], t[3], n[3];
            if (std::sscanf(linea + 2, "%d/%d/%d %d/%d/%d %d/%d/%d",
                            &p[0], &t[0], &n[0], &p[1], &t[1], &n[1], &p[2], &t[2], &n[2]) == 9) {
                bool ok = true;
                for (int k = 0; k < 3; ++k)
                    if (p[k] < 1 || t[k] < 1 || (size_t)(p[k] - 1) * 3 + 2 >= P.size() || (size_t)(t[k] - 1) * 2 + 1 >= T.size()) ok = false;
                if (!ok) continue;
                for (int k = 0; k < 3; ++k) {
                    const size_t ip = (size_t)(p[k] - 1) * 3, it = (size_t)(t[k] - 1) * 2, in = (size_t)(n[k] - 1) * 3;
                    m.v.push_back(P[ip]); m.v.push_back(P[ip + 1]); m.v.push_back(P[ip + 2]);
                    m.v.push_back(T[it]); m.v.push_back(T[it + 1]);
                    m.w.push_back(W[(ip / 3) * 2]); m.w.push_back(W[(ip / 3) * 2 + 1]);
                    if (n[k] >= 1 && in + 2 < N.size()) {
                        hayNormales = true;
                        m.n.push_back(N[in]); m.n.push_back(N[in + 1]); m.n.push_back(N[in + 2]);
                    } else { m.n.push_back(0.0f); m.n.push_back(1.0f); m.n.push_back(0.0f); }
                }
                m.borron.push_back(grupoBorron ? 1 : 0);
            }
        }
    }
    std::fclose(f);
    if (!hayNormales) m.n.clear();
    return !m.v.empty();
}

// ----------------------------------------------------------------------------
// EL GENERADOR Y LA IA
// ----------------------------------------------------------------------------
class Mundo {
public:
    std::vector<Ave> aves;
    double reloj = 0;                // segundos de juego
    float tSondeo = 0;
    float diaDelAno = -1.0f;         // del calendario (ver arriba); -1 = sin calendario
    bool pausaIA = false;            // solo para las fotos del banco: quietos donde estan
    uint32_t siguienteIdent = 1;     // identidad de cada ave (su voz de zumbido)

    // hora: 0..24. jx,jy,jz: el jugador.
    void actualizar(float dt, const IMundo& m, float hora, float jx, float jy, float jz) {
        if (dt <= 0) return;
        if (dt > 0.1f) dt = 0.1f;
        if (pausaIA) return;
        reloj += dt;
        const bool deDia = hora >= 5.5f && hora < 19.0f;

        // ---- Retirar a los que quedaron lejos o fuera de lo cargado ----
        // y a los migratorios fuera de temporada (se van sin que se vea: lejos).
        for (Ave& a : aves) {
            const float dx = a.x - jx, dz = a.z - jz;
            const float d2 = dx * dx + dz * dz;
            if (d2 > RADIO_VIDA * RADIO_VIDA || !m.cargado((int)a.x, (int)a.z)) a.vivo = false;
            if (presencia(especieDe(a.especie), diaDelAno) <= 0.0f && d2 > 20.0f * 20.0f) a.vivo = false;
        }
        for (size_t i = 0; i < aves.size();) {
            if (!aves[i].vivo) { aves[i] = aves.back(); aves.pop_back(); } else ++i;
        }

        // ---- EL GENERADOR: aparece uno donde haya flores sin dueno ----
        // De dia, cada ~2 s, prueba unas columnas al azar alrededor del
        // jugador. Regla dura del JSON: sin flor, no hay colibri. Y uno solo
        // por mancha: si ya hay otro a menos de 12 bloques, ese es el dueno.
        tSondeo -= dt;
        if (deDia && tSondeo <= 0 && (int)aves.size() < MAX_VIVOS) {
            tSondeo = 2.0f;
            for (int intento = 0; intento < 24; ++intento) {
                const float ang = (float)(semilla() % 6283u) * 0.001f;
                const float r = 16.0f + (float)(semilla() % 1000u) * 0.001f * (RADIO_BUSCA - 16.0f);
                const int fx = (int)std::floor(jx + std::cos(ang) * r);
                const int fz = (int)std::floor(jz + std::sin(ang) * r);
                if (!m.cargado(fx, fz)) continue;
                const int suelo = m.sueloEn(fx, fz);
                if (suelo <= 0) continue;
                int fy = -1;
                for (int y = suelo + 1; y <= suelo + 3; ++y) if (daNectar(m.bloque(fx, y, fz))) { fy = y; break; }
                if (fy < 0) continue;
                bool ocupada = false;
                for (const Ave& o : aves) {
                    const float dx = o.percheX - fx, dz = o.percheZ - fz;
                    if (dx * dx + dz * dz < 12.0f * 12.0f) { ocupada = true; break; }
                }
                if (ocupada) continue;
                const int esp = elegirEspecie(m.bioma(fx, fz));
                if (esp < 0) continue;
                nacer(m, fx, fy, fz, suelo, esp);
                break;
            }
        }

        for (size_t i = 0; i < aves.size(); ++i) pensar(aves[i], (int)i, dt, m, deDia, jx, jy, jz);
    }

    // Que especie aparece aqui y ahora: sorteo por abundancia x presencia
    // (estacion) entre las que admiten el bioma. -1 si ninguna.
    int elegirEspecie(int bioma) {
        float total = 0;
        const int n = numEspecies();
        for (int i = 0; i < n; ++i) {
            const Especie& e = especieDe(i);
            if (!habitatAdmite(e, bioma)) continue;
            total += e.abundancia * presencia(e, diaDelAno);
        }
        if (total <= 0) return -1;
        float r = (float)(semilla() % 100000u) * 1e-5f * total;
        for (int i = 0; i < n; ++i) {
            const Especie& e = especieDe(i);
            if (!habitatAdmite(e, bioma)) continue;
            const float p = e.abundancia * presencia(e, diaDelAno);
            if (p <= 0) continue;
            if (r < p) return i;
            r -= p;
        }
        return n - 1;
    }

    // ¿Corteja hoy esta especie? Solo si anida en Mexico y el dia cae en su
    // temporada (ParamAnim). Sin calendario (diaDelAno < 0): si.
    bool temporadaDeCortejo(const Especie& E) const {
        const ParamAnim& P = E.anim;
        if (P.cortejo == Cortejo::NINGUNO || !E.anidaEnMexico || P.cortejoDiaFin < P.cortejoDiaIni) return false;
        if (diaDelAno < 0) return true;
        const int d = (int)diaDelAno % 365;
        return d >= P.cortejoDiaIni && d <= P.cortejoDiaFin;
    }

    // Banco y pruebas: el macho `m` corteja a la hembra `h` (indices en aves).
    void forzarCortejo(int m, int h, float dur = 1e9f) {
        if (m < 0 || h < 0 || m >= (int)aves.size() || h >= (int)aves.size()) return;
        aves[(size_t)m].rival = h;
        aves[(size_t)m].tramosCaza = 0;
        cambiar(aves[(size_t)m], CORTEJO, dur);
    }

    // ⭐ EL GENERADOR DEL CREATIVO (PEDIDO 2026-12-17: "anade el generador de
    // colibri"): suelta un colibri de la especie en (x, y, z), mirando con
    // `yaw` (hacia el jugador, que esta en jx, jz). Devuelve su indice, o -1 si
    // la especie no existe.
    //
    // ⭐ SIN TOPE (PEDIDO 2026-12-20: "cuando pongo muchos y paro y quiero volver
    // a poner mas, ya no me deja, elimina cualquier limite de generar"). Antes
    // devolvia -1 al llegar a MAX_VIVOS (8) y el huevo no hacia nada. Ahora el
    // jugador suelta cuantos quiera; MAX_VIVOS solo frena al generador NATURAL
    // (si ya hay muchos soltados a mano, no aparecen mas por su cuenta).
    //
    // Es uno NORMAL desde el primer cuadro: sexo al azar con la fraccionMachos
    // de su especie, su posadero buscado como el de los que nacen solos, y la
    // IA de siempre. Se queda un segundo cerniendo donde lo soltaron (mirando
    // al jugador) y luego se va a su posadero; de ahi, a buscar flores.
    //
    // DOS AJUSTES para que eso se vea (sin ellos huia en el primer cuadro: el
    // jugador asusta a menos de 3 bloques y lo suelta a 2):
    //   - 2 s de CALMA: no se asusta mientras cierne y se aparta;
    //   - su posadero se busca ~5 bloques MAS ALLA, en la linea jugador->ave:
    //     si no, se posaba junto al jugador, huia, volvia... sin fin.
    //
    // SIN FLORES NO DESAPARECE: la regla "sin flor no hay colibri" es solo del
    // GENERADOR natural (donde aparecen). A los vivos solo los retira la
    // distancia (RADIO_VIDA), lo no cargado y, a los migratorios fuera de
    // temporada, la distancia de 20 bloques. Un soltado a mano en un llano sin
    // flores explora, se posa y, de noche, entra en torpor como cualquiera.
    int soltar(const IMundo& m, int especie, float x, float y, float z, float yaw, float jx, float jz) {
        if (especie <= 0 || especie >= numEspecies()) return -1;
        const Especie& E = especieDe(especie);
        Ave a;
        a.azar = semilla() | 1u;
        a.fase = (float)(semilla() % 628u) * 0.01f;
        a.especie = (uint8_t)especie;
        a.macho = a.r01() < E.fraccionMachos;
        a.ident = siguienteIdent++;
        float lx = x - jx, lz = z - jz;
        const float ll = std::sqrt(lx * lx + lz * lz);
        if (ll > 0.01f) { lx /= ll; lz /= ll; } else { lx = 1.0f; lz = 0.0f; }
        const int fx = (int)std::floor(x + lx * 5.0f), fz = (int)std::floor(z + lz * 5.0f);
        const int suelo = m.sueloEn(fx, fz);
        elegirPercha(m, a, fx, fz, suelo >= 0 ? suelo : (int)std::floor(y) - 2, E);
        a.calma = 2.0f;
        a.x = x; a.y = y; a.z = z; a.yaw = yaw;
        a.tx = x; a.ty = y; a.tz = z;
        a.florObjetivo = -1;
        a.azucar = 0.35f + a.r01() * 0.3f;
        a.grasa = 0.5f + a.r01() * 0.3f;
        cambiar(a, ESTACIONARIO, 1.0f);
        aves.push_back(a);
        return (int)aves.size() - 1;
    }

    // Pone un ave a mano (banco de fotos, pruebas). Devuelve su indice.
    int forzar(int especie, bool macho, float x, float y, float z, Estado e, float yaw) {
        Ave a;
        a.azar = semilla() | 1u;
        a.fase = (float)(semilla() % 628u) * 0.01f;
        a.x = x; a.y = y; a.z = z; a.yaw = yaw;
        a.percheX = x; a.percheY = y; a.percheZ = z;
        a.tx = x; a.ty = y; a.tz = z;
        a.especie = (uint8_t)especie; a.macho = macho;
        a.ident = siguienteIdent++;
        cambiar(a, e, 1e9f);
        aves.push_back(a);
        return (int)aves.size() - 1;
    }

private:
    uint32_t s_ = 0x2545F491u;
    uint32_t semilla() { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return s_; }

    void nacer(const IMundo& m, int fx, int fy, int fz, int suelo, int especie) {
        const Especie& E = especieDe(especie);
        Ave a;
        a.azar = semilla() | 1u;
        a.fase = (float)(semilla() % 628u) * 0.01f;
        a.especie = (uint8_t)especie;
        a.macho = a.r01() < E.fraccionMachos;
        a.ident = siguienteIdent++;
        elegirPercha(m, a, fx, fz, suelo, E);
        // Entra volando desde arriba, no aparece de la nada en la flor.
        a.x = a.percheX + (a.r01() - 0.5f) * 6.0f;
        a.z = a.percheZ + (a.r01() - 0.5f) * 6.0f;
        a.y = a.percheY + 4.0f;
        a.memoria[0] = { fx, fy, fz, calidadPara(E, m.bloque(fx, fy, fz)), -1e9 };
        a.nMemoria = 1;
        a.azucar = 0.35f + a.r01() * 0.3f;
        a.grasa = 0.5f + a.r01() * 0.3f;
        cambiar(a, DIRECCIONAL, 6.0f);
        a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
        aves.push_back(a);
    }

    // Su posadero: lo mas alto con hueco cerca de (fx, fz); mejor una rama u
    // hoja de arbol (donde se posan de verdad), si no un arbusto o nopal; si
    // no hay nada, a metro y medio sobre el suelo.
    static void elegirPercha(const IMundo& m, Ave& a, int fx, int fz, int suelo, const Especie& E) {
        a.percheX = fx + 0.5f; a.percheZ = fz + 0.5f; a.percheY = (float)suelo + 2.6f;
        int mejor = -1;
        for (int k = 0; k < 14; ++k) {
            const int px = fx + (int)(a.r01() * 9.0f) - 4, pz = fz + (int)(a.r01() * 9.0f) - 4;
            const int s = m.sueloEn(px, pz);
            if (s > suelo && s < suelo + 9 && m.bloque(px, s + 1, pz) == BLOCK_AIR) {
                const BlockType b = m.bloque(px, s, pz);
                const int puntos = esHojaDeArbol(b) ? 2 : 1;
                if (puntos > mejor) {
                    mejor = puntos;
                    a.percheX = px + 0.5f; a.percheY = (float)s + 1.0f + E.alturaPercha; a.percheZ = pz + 0.5f;
                    if (puntos == 2) break;
                }
            }
        }
    }

    static void cambiar(Ave& a, Estado e, float dur) { a.estado = e; a.tEstado = 0; a.duracion = dur; }

    // Recuerda flores cerca de una posicion (sondeo barato: unas columnas).
    void explorar(Ave& a, const IMundo& m) {
        const Especie& E = especieDe(a.especie);
        for (int k = 0; k < 6; ++k) {
            const int fx = (int)std::floor(a.percheX + (a.r01() - 0.5f) * 20.0f);
            const int fz = (int)std::floor(a.percheZ + (a.r01() - 0.5f) * 20.0f);
            if (!m.cargado(fx, fz)) continue;
            const int s = m.sueloEn(fx, fz);
            for (int y = s + 1; y <= s + 3; ++y) {
                const BlockType b = m.bloque(fx, y, fz);
                if (!daNectar(b)) continue;
                bool ya = false;
                for (int i = 0; i < a.nMemoria; ++i)
                    if (a.memoria[i].x == fx && a.memoria[i].y == y && a.memoria[i].z == fz) ya = true;
                if (ya) break;
                Flor f{ fx, y, fz, calidadPara(E, b), -1e9 };
                if (a.nMemoria < MEMORIA_FLORES) a.memoria[a.nMemoria++] = f;
                else a.memoria[(int)(a.r01() * MEMORIA_FLORES) % MEMORIA_FLORES] = f;
                break;
            }
        }
    }

    // La mejor flor: U = recarga * calidad / (1 + coste del vuelo).
    int elegirFlor(Ave& a, const IMundo& m) {
        int mejor = -1; float mejorU = 0.0f;
        for (int i = 0; i < a.nMemoria; ++i) {
            Flor& f = a.memoria[i];
            if (!daNectar(m.bloque(f.x, f.y, f.z))) { f = a.memoria[--a.nMemoria]; --i; continue; }
            // Recarga: vacia al visitarla, llena a los ~25 min de juego
            // (centro de la ventana de revisita de 10-40 min del JSON).
            // Con 1 dia = 24 min reales, 1 minuto de juego = 1 s real: 25 s.
            const float recarga = (float)std::fmin(1.0, (reloj - f.ultimaVisita) / 25.0);
            const float dx = f.x + 0.5f - a.x, dy = f.y + 0.5f - a.y, dz = f.z + 0.5f - a.z;
            const float coste = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.08f;
            const float U = recarga * f.calidad / (1.0f + coste);
            if (U > mejorU) { mejorU = U; mejor = i; }
        }
        return mejorU > 0.15f ? mejor : -1;
    }

    // Vuela hacia (tx,ty,tz). Devuelve true al llegar. Con mantenerRumbo no
    // gira hacia donde va: el colibri vuela hacia atras y de lado.
    static bool volarHacia(Ave& a, float dt, float vel, float llegada = 0.25f,
                           float agilidad = 6.0f, float frenado = 3.0f, bool mantenerRumbo = false) {
        const float dx = a.tx - a.x, dy = a.ty - a.y, dz = a.tz - a.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < llegada) { a.vx = a.vy = a.vz = 0; return true; }
        // Frena al acercarse: el colibri se clava en el aire, no derrapa.
        const float v = std::fmin(vel, d * frenado + 0.5f);
        const float k = 1.0f - std::exp(-agilidad * dt);
        a.vx += (dx / d * v - a.vx) * k;
        a.vy += (dy / d * v - a.vy) * k;
        a.vz += (dz / d * v - a.vz) * k;
        a.x += a.vx * dt; a.y += a.vy * dt; a.z += a.vz * dt;
        if (!mantenerRumbo && std::fabs(a.vx) + std::fabs(a.vz) > 0.2f) {
            const float objetivo = std::atan2(a.vx, a.vz);
            float dYaw = objetivo - a.yaw;
            while (dYaw > 3.14159265f) dYaw -= 6.2831853f;
            while (dYaw < -3.14159265f) dYaw += 6.2831853f;
            a.yaw += dYaw * (1.0f - std::exp(-10.0f * dt));
        }
        return false;
    }

    // Despues de libar: encadena otra flor o vuelve a su percha.
    void despuesDeLaFlor(Ave& a, const IMundo& m) {
        const int f = (a.azucar < 0.8f) ? elegirFlor(a, m) : -1;
        if (f >= 0) {
            a.florObjetivo = f;
            const Flor& fl = a.memoria[f];
            a.tx = fl.x + 0.5f; a.ty = fl.y + 0.75f; a.tz = fl.z + 0.15f;
            cambiar(a, DIRECCIONAL, 10.0f);
        } else {
            a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
            cambiar(a, DIRECCIONAL, 10.0f);
        }
    }

    void pensar(Ave& a, int yo, float dt, const IMundo& m, bool deDia, float jx, float jy, float jz) {
        const Especie& E = especieDe(a.especie);
        a.tEstado += dt;
        // ---- Balance de energia (por segundo de juego, escala del JSON) ----
        // Tasa en percha: vaciaria el azucar en ~6 h de juego en reposo.
        const float base = 1.0f / (6.0f * 3600.0f * (SEG_DIA / 86400.0f));
        a.azucar -= base * costeDe(a.estado) * dt;
        if (a.azucar < 0) { a.grasa += a.azucar / 0.85f; a.azucar = 0; }
        if (a.azucar > 0.8f && a.grasa < 1.0f) {     // el sobrante pasa a grasa
            const float pasa = (a.azucar - 0.8f) * 0.1f * dt;
            a.azucar -= pasa; a.grasa += pasa * 0.85f;
        }
        if (a.grasa < 0) a.grasa = 0;

        // ---- El jugador asusta (a menos de 3 bloques y no en torpor) ----
        {
            const float dx = a.x - jx, dy = a.y - (jy + 1.6f), dz = a.z - jz;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (a.calma > 0.0f) a.calma -= dt;
            if (a.estado != TORPOR && a.estado != HUIDA && a.calma <= 0.0f && d2 < 9.0f) {
                const float d = std::sqrt(d2) + 1e-3f;
                a.tx = a.x + dx / d * 8.0f; a.ty = a.y + 2.5f; a.tz = a.z + dz / d * 8.0f;
                cambiar(a, HUIDA, 1.6f);
            }
        }

        switch (a.estado) {
        case HUIDA:
            volarHacia(a, dt, E.velHuida, 0.4f, E.agilidad, E.frenado);
            if (a.tEstado > a.duracion) { a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; a.florObjetivo = -1; cambiar(a, DIRECCIONAL, 8.0f); }
            break;

        case TORPOR:
            // Quieto en su posadero hasta el alba. Salir le cuesta (5-30 min
            // reales de la especie, comprimidos): espera a la luz.
            a.vx = a.vy = a.vz = 0;
            if (deDia && a.tEstado > 4.0f) cambiar(a, PERCHADO, 3.0f);
            break;

        case PERCHADO: {
            // Balanceo leve del posadero, y de vez en cuando mira alrededor.
            if (a.r01() < dt * 0.6f) a.yaw += (a.r01() - 0.5f) * 1.2f;
            if (!deDia) { if (a.grasa < 0.35f || a.tEstado > 2.0f) cambiar(a, TORPOR, 1e9f); break; }
            // Defensa del territorio: si otro anda cerca de su posadero, lo echa
            // (tambien a los de otra especie: los colibries no distinguen).
            bool cortejada = false;
            for (size_t j = 0; j < aves.size(); ++j) {
                if ((int)j == yo) continue;
                const Ave& o = aves[j];
                const float dx = o.x - a.percheX, dz = o.z - a.percheZ;
                if (dx * dx + dz * dz < E.radioTerritorio * E.radioTerritorio && o.estado != TORPOR) {
                    // A quien la esta cortejando no lo echa (se queda mirando).
                    if (o.estado == CORTEJO && o.rival == yo) { cortejada = true; continue; }
                    // CORTEJO (2026-12-17): un macho, ante una hembra de su especie
                    // posada en su territorio y en temporada, se luce en vez de echarla.
                    if (a.macho && !o.macho && o.especie == a.especie && o.estado == PERCHADO &&
                        temporadaDeCortejo(E) && a.r01() < 0.7f) {
                        a.rival = (int)j; cambiar(a, CORTEJO, 6.0f + a.r01() * 4.0f); break;
                    }
                    a.rival = (int)j; cambiar(a, PERSECUCION, 3.0f + a.r01() * 2.0f); break;
                }
            }
            if (a.estado != PERCHADO) break;
            if (cortejada) break;    // mientras la cortejan, mira y no se va
            // Caza al vuelo ("hawking"): salidas cortas desde la percha tras
            // mosquitos y pulgones. Sin entidades insecto en el juego, se
            // simula el vuelo: 2-4 quiebros rapidos cerca y vuelta a la percha.
            if (E.cazaPorMinuto > 0 && a.r01() < dt * E.cazaPorMinuto / 60.0f) {
                a.tramosCaza = (int8_t)(2 + (int)(a.r01() * 3.0f));
                a.tx = a.percheX + (a.r01() - 0.5f) * 3.0f;
                a.ty = a.percheY + 0.5f + a.r01() * 1.5f;
                a.tz = a.percheZ + (a.r01() - 0.5f) * 3.0f;
                cambiar(a, CAZA, 8.0f);
                break;
            }
            if (a.tEstado > a.duracion) {
                explorar(a, m);
                // Come cuando el azucar baja; si esta lleno, sigue en la percha
                // (por eso vuela menos del 25 % del dia: sale del balance).
                if (a.azucar < 0.55f || a.r01() < 0.15f) {
                    const int f = elegirFlor(a, m);
                    if (f >= 0) {
                        a.florObjetivo = f;
                        const Flor& fl = a.memoria[f];
                        a.tx = fl.x + 0.5f - std::sin(a.yaw) * 0.35f;
                        a.ty = fl.y + 0.75f;
                        a.tz = fl.z + 0.5f - std::cos(a.yaw) * 0.35f;
                        cambiar(a, DIRECCIONAL, 12.0f);
                        break;
                    }
                }
                a.duracion = 4.0f + a.r01() * 10.0f;
                a.tEstado = 0;
            }
            break;
        }

        case CAZA:
            // Muy agil: frena en seco en cada quiebro (la presa) y cambia de rumbo.
            if (volarHacia(a, dt, E.velHuida, 0.2f, E.agilidad * 1.5f, E.frenado * 1.5f) || a.tEstado > a.duracion) {
                if (--a.tramosCaza > 0 && a.tEstado <= a.duracion) {
                    a.tx = a.x + (a.r01() - 0.5f) * 2.0f;
                    a.ty = a.y + (a.r01() - 0.5f) * 1.2f;
                    a.tz = a.z + (a.r01() - 0.5f) * 2.0f;
                    // sin alejarse mas de 3 bloques de su percha
                    const float dx = a.tx - a.percheX, dz = a.tz - a.percheZ, d = std::sqrt(dx * dx + dz * dz);
                    if (d > 3.0f) { a.tx = a.percheX + dx / d * 3.0f; a.tz = a.percheZ + dz / d * 3.0f; }
                    if (a.ty < a.percheY) a.ty = a.percheY + 0.3f;
                } else {
                    a.tramosCaza = 0; a.florObjetivo = -1;
                    a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
                    cambiar(a, DIRECCIONAL, 8.0f);
                }
            }
            break;

        case DIRECCIONAL:
            if (volarHacia(a, dt, E.velCrucero, 0.25f, E.agilidad, E.frenado) || a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0) cambiar(a, ESTACIONARIO, 2.5f + a.r01() * 3.0f);
                else { a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ; cambiar(a, PERCHADO, 5.0f + a.r01() * 8.0f); }
            }
            break;

        case ESTACIONARIO: {
            // Clavado delante de la flor, con un temblor de pocos centimetros.
            if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) {
                const Flor& fl = a.memoria[a.florObjetivo];
                const float t = (float)reloj * 2.3f + a.fase;
                a.x += ((a.tx + std::sin(t) * 0.04f) - a.x) * (1.0f - std::exp(-8.0f * dt));
                a.y += ((a.ty + std::sin(t * 1.7f) * 0.03f) - a.y) * (1.0f - std::exp(-8.0f * dt));
                a.z += ((a.tz + std::cos(t) * 0.04f) - a.z) * (1.0f - std::exp(-8.0f * dt));
                a.yaw = std::atan2(fl.x + 0.5f - a.x, fl.z + 0.5f - a.z);
                a.azucar = std::fmin(1.0f, a.azucar + 0.09f * dt);   // ~44 % azucar el nectar
            }
            if (a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) a.memoria[a.florObjetivo].ultimaVisita = reloj;
                a.florObjetivo = -1;
                if (E.retrocedeDeLaFlor) {
                    // Se aparta de la flor hacia ATRAS y algo de LADO sin dejar
                    // de mirarla (ficha: "vuela hacia atras o de lado con mucha
                    // precision"), y solo despues gira y se va.
                    const float fx = std::sin(a.yaw), fz = std::cos(a.yaw);
                    const float lado = a.r01() < 0.5f ? -1.0f : 1.0f;
                    a.tx = a.x - fx * 0.5f + fz * 0.3f * lado;
                    a.ty = a.y + 0.08f;
                    a.tz = a.z - fz * 0.5f - fx * 0.3f * lado;
                    cambiar(a, RETROCESO, 0.9f);
                } else despuesDeLaFlor(a, m);
            }
            break;
        }

        case RETROCESO:
            if (volarHacia(a, dt, 2.2f, 0.05f, E.agilidad, E.frenado, true) || a.tEstado > a.duracion)
                despuesDeLaFlor(a, m);
            break;

        case CORTEJO: {
            // El despliegue: arcos de lado a lado delante de la hembra, mirandola
            // (la gorguera hacia ella). U ancha y alta (garganta rubi: Audubon,
            // "wide U-shaped pendulum arc") o pendulo corto (pico ancho: "como el
            // reloj de bolsillo de un hipnotista", birda/Cornell). Medidas ESTIMADO.
            if (a.rival < 0 || a.rival >= (int)aves.size() || aves[(size_t)a.rival].estado == HUIDA) {
                a.rival = -1; a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; cambiar(a, DIRECCIONAL, 8.0f); break;
            }
            const Ave& h = aves[(size_t)a.rival];
            const ParamAnim& P = E.anim;
            // Frente de la hembra: hacia donde estaba el macho al empezar.
            if (a.tEstado <= dt) { const float dx = a.x - h.x, dz = a.z - h.z, d = std::sqrt(dx * dx + dz * dz) + 1e-3f; a.tx = dx / d; a.tz = dz / d; }
            const float fx = a.tx, fz = a.tz;           // (tx,tz) guarda ese frente durante el cortejo
            const float periodo = P.cortejoPeriodo > 0.2f ? P.cortejoPeriodo : 2.0f;
            const float u = std::sin(a.tEstado * 3.14159265f / periodo + a.fase);
            const float lejos = P.cortejo == Cortejo::U ? 1.6f : 0.9f;
            const float px = h.x + fx * lejos + fz * u * P.cortejoAncho * 0.5f;
            const float pz = h.z + fz * lejos - fx * u * P.cortejoAncho * 0.5f;
            const float py = h.y + 0.15f + P.cortejoAlto * u * u;
            const float k = 1.0f - std::exp(-12.0f * dt);
            const float nx = a.x + (px - a.x) * k, ny = a.y + (py - a.y) * k, nz = a.z + (pz - a.z) * k;
            a.vx = (nx - a.x) / dt; a.vy = (ny - a.y) / dt; a.vz = (nz - a.z) / dt;
            a.x = nx; a.y = ny; a.z = nz;
            a.yaw = std::atan2(h.x - a.x, h.z - a.z);
            if (a.tEstado > a.duracion) {
                a.rival = -1; a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; cambiar(a, DIRECCIONAL, 8.0f);
            }
            break;
        }

        case PERSECUCION: {
            if (a.rival < 0 || a.rival >= (int)aves.size()) { cambiar(a, PERCHADO, 3.0f); break; }
            Ave& o = aves[a.rival];
            a.tx = o.x; a.ty = o.y + 0.2f; a.tz = o.z;
            volarHacia(a, dt, E.velHuida, 0.5f, E.agilidad, E.frenado);
            // El perseguido huye lejos del territorio (ventaja del residente).
            if (o.estado != HUIDA && o.estado != TORPOR) {
                const float dx = o.x - a.x, dz = o.z - a.z, d = std::sqrt(dx * dx + dz * dz) + 1e-3f;
                o.tx = o.x + dx / d * 14.0f; o.ty = o.y + 1.5f; o.tz = o.z + dz / d * 14.0f;
                cambiar(o, HUIDA, 2.5f);
                // Y se muda: su posadero se va con el.
                o.percheX += dx / d * 14.0f; o.percheZ += dz / d * 14.0f;
            }
            if (a.tEstado > a.duracion) {
                a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; a.rival = -1;
                cambiar(a, DIRECCIONAL, 8.0f);
            }
            break;
        }
        }

        // Nunca dentro de un bloque macizo: si choca, sube.
        if (solido(m.bloque((int)std::floor(a.x), (int)std::floor(a.y), (int)std::floor(a.z)))) a.y += 3.0f * dt + 0.05f;
    }
};

} // namespace Colibries
