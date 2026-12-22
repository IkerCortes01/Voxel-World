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
// COSTE. Como mucho MAX_VIVOS a la vez EN DETALLE (pocos: son solitarios y
// territoriales), los mas cercanos al jugador. Logica O(n^2) con n <= 8 y un
// sondeo de flores acotado por cuadro.
//
// ⭐ LA VIDA (PEDIDO 2026-12-17: "dales inteligencia artificial a los
// colibris, que sea identicos a como reaccionan los de la vida real, y que
// siempre esten vivos y puedan dormir morir y tener cadaveres y
// reproducirse"). Desde aqui cada colibri es un INDIVIDUO que no desaparece:
//   * POBLACION PERSISTENTE: `aves` son los de cerca (detalle, IA completa) y
//     `lejos` los demas (un resumen barato por tick lento, sin chunks): nadie
//     se borra por alejarse. Los migratorios (garganta rubi) se van a `fuera`
//     (Norteamerica) y vuelven en su temporada. Se guarda con el mundo
//     (fauna/ColibriGuardado.h, saves/<mundo>/colibries.dat).
//   * DORMIR: percha nocturna normotermica y TORPOR por ADIPOSTATO (entra
//     cuando la grasa baja de su punto; profundo o superficial), sin torpor
//     nuevo pasado el 75 % de la noche, despertar 1 h antes del alba con 25 s
//     de recalentamiento (sin poder huir) y el pulso de coste.
//   * MORIR: inanicion (azucar y grasa a cero: el frio sin torpor suficiente
//     llega por aqui), vejez (tope = longevidad maxima de la especie), la
//     mortalidad de fondo medida (depredacion y accidentes: en el juego no hay
//     depredadores) y el jugador. Deja un CADAVER que cae y se descompone.
//   * REPRODUCIRSE: solo las que anidan en Mexico y en su temporada: cortejo,
//     copula, la hembra sola hace el nido, pone 2 huevos, incuba (60 % de cada
//     hora en el nido), ceba a los pollos, salen los volantones, dependen unos
//     dias y se dispersan. Puede fracasar (fallo diario medido, abandono, frio).
// Los tiempos de VIDA (edad, nido, temporadas) van x8 (FACTOR_DEMOGRAFICO, el
// mismo que el pecari); los de ENERGIA (dia, noche, torpor) sin comprimir:
// 21_COLIBRI_IA.json, "DECISION_DE_DOS_EJES". Cada numero, con su etiqueta y
// su fuente, en los JSON IA/BIOLOGIA de cada especie (seccion "vida").
// ============================================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <algorithm>
#include "../terrain/BiomeTypes.h"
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

// ---- LA VIDA (2026-12-17) ----
// Factor demografico: MISMO que el pecari (21_COLIBRI_IA.json, escala_temporal,
// ESTIMADO: decision de ritmo de juego). Un ano biologico = 365/8 dias de juego.
constexpr double FACTOR_DEMOGRAFICO = 8.0;
constexpr double DIAS_ANO_JUEGO     = 365.0 / FACTOR_DEMOGRAFICO;   // 45,6 dias de juego
constexpr float  RADIO_DETALLE      = 48.0f;      // entra en detalle a menos de esto (y si cabe)
constexpr int    MAX_POBLACION      = 4096;       // tope duro de individuos (memoria acotada)
constexpr int    MAX_CADAVERES      = 64;
constexpr int    MAX_NIDOS          = 256;
constexpr float  CELDA              = 64.0f;      // bloques: la rejilla de colonizacion y censo
constexpr float  TICK_LENTO         = 2.0f;       // s reales (= min de juego) entre pasos del resumen de los de lejos

// El reloj del sol (latitud 23, declinacion 8: ver direccionDelSol). Alba y
// ocaso del cielo del juego, en horas (DERIVADO de la misma geometria).
constexpr float HORA_ALBA  = 5.77f;
constexpr float HORA_OCASO = 18.23f;
// Empiezan a comer ~20 min ANTES del alba y empiezan el ayuno nocturno ~13 min
// DESPUES del ocaso (MEDIDO, Calder 1975, Auk 92:81, Selasphorus platycercus).
constexpr float HORA_PRIMERA_COMIDA = HORA_ALBA - 20.0f / 60.0f;
constexpr float HORA_ULTIMA_COMIDA  = HORA_OCASO + 13.0f / 60.0f;
inline bool horaActiva(float hora) { return hora >= HORA_PRIMERA_COMIDA && hora < HORA_ULTIMA_COMIDA; }
// Horas de la noche (de la ultima comida a la primera), y que fraccion ya paso.
inline float horasDeNoche() { return 24.0f - HORA_ULTIMA_COMIDA + HORA_PRIMERA_COMIDA; }
inline float fraccionDeNoche(float hora) {
    float h = hora - HORA_ULTIMA_COMIDA; if (h < 0) h += 24.0f;
    const float f = h / horasDeNoche();
    return f < 0 ? 0 : (f > 1 ? 1 : f);
}
// Horas hasta la primera comida (de noche).
inline float horasHastaAlba(float hora) { float h = HORA_PRIMERA_COMIDA - hora; if (h < 0) h += 24.0f; return h; }

// Coste por estado (x tasa en percha). 21_COLIBRI_IA.json, MEDIDO.
// CAZA y RETROCESO (2026-12-15): la caza al vuelo son salidas rapidas con
// quiebros, como la persecucion (12, INFERIDO); el retroceso es cernido (10).
// CORTEJO (2026-12-17, PEDIDO: "cortejo del macho: despliegue en pendulo/U"):
// el macho vuela arcos delante de una hembra posada; cuesta como la persecucion.
// INCUBANDO (2026-12-17): la hembra sentada en el nido; como posada (1,
// ESTIMADO), y de noche el nido abriga (ver costeNocturno).
// BANO (2026-12-17): se moja cerniendo sobre agua somera; como el cernido (10).
enum Estado : uint8_t { PERCHADO, ESTACIONARIO, DIRECCIONAL, PERSECUCION, TORPOR, HUIDA, CAZA, RETROCESO, CORTEJO,
                        INCUBANDO, BANO };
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
        case INCUBANDO:    return 1.0f;
        case BANO:         return 10.0f;
    }
    return 1.0f;
}
inline bool estadoDeVuelo(Estado e) { return e != PERCHADO && e != TORPOR && e != INCUBANDO; }

// Cual de las cuatro mallas (OBJ) lleva cada estado.
enum Pose : uint8_t { P_PERCHADO = 0, P_ESTACIONARIO, P_DIRECCIONAL, P_TORPOR, N_POSES };
inline Pose poseDe(Estado e) {
    switch (e) {
        case PERCHADO:     return P_PERCHADO;
        case TORPOR:       return P_TORPOR;
        case ESTACIONARIO: return P_ESTACIONARIO;
        case RETROCESO:    return P_ESTACIONARIO;
        case BANO:         return P_ESTACIONARIO;
        case INCUBANDO:    return P_PERCHADO;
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
// ----------------------------------------------------------------------------
// ⭐ LA VIDA DE UNA ESPECIE (2026-12-17): demografia, nido y fisiologia
// ----------------------------------------------------------------------------
// Dias y anos REALES: el motor los pasa a dias de juego con FACTOR_DEMOGRAFICO.
// Los valores por defecto son los de Cynanthus latirostris (20_/21_ JSON) o,
// si faltan, los del garganta rubi (Hilton y Miller 2003); cada especie pone
// los suyos con su etiqueta en su header y en sus JSON.
struct ParamVida {
    float masaMachoG = 3.4f, masaHembraG = 3.2f;   // el RHP y el umbral de torpor
    float dominancia = 1.0f;          // multiplica el RHP contra OTRAS especies (berilo 1,5)
    float longevidadMaxAnos = 8.8f;   // MEDIDO (C. latirostris, BBL via AnAge): tope duro
    float madurezDias = 365.0f;       // MEDIDO (AnAge): ambos sexos al ano
    // Supervivencia aparente ANUAL (adultos; sin diferencia con los inmaduros):
    // MEDIDO en A. colubris, Carolina del Sur, 18 anos de anillamiento
    // (Hilton y Miller 2003, Condor 105:54): machos 0,30, hembras 0,43.
    float supervivenciaMacho = 0.30f, supervivenciaHembra = 0.43f;
    // Nido
    int   huevos = 2;                 // MEDIDO (toda la familia)
    float construccionDias = 6.0f;    // ESTIMADO (AUSENTE en las tres)
    float puestaDias = 2.0f;          // entre el primer huevo y el segundo (INFERIDO: dias alternos)
    float incubacionDias = 17.0f;     // MEDIDO (C. latirostris, AnAge)
    float polloMinDias = 21.0f, polloMaxDias = 26.0f;   // MEDIDO (C. latirostris)
    float dependenciaMinDias = 10.0f, dependenciaMaxDias = 14.0f;   // MEDIDO secundario (Stiles 1973)
    int   intentosPorTemporada = 2;   // MEDIDO (C. latirostris en el norte del rango)
    // Exito del nido por intento: ~26 % en tres residentes del oeste de Mexico
    // (MEDIDO, Nunez-Rosas et al. 2021, Wilson J Ornithol 133). Se reparte como
    // un fallo DIARIO constante sobre la exposicion (puesta + incubacion + pollo).
    float exitoNido = 0.26f;
    int   temporadaNidoIni = 0, temporadaNidoFin = -1;   // dia del ano; Fin < Ini = no anida aqui
    float alturaNidoM = 1.1f;         // MEDIDO (C. latirostris, media; max 2 m)
    // Migratorias: fidelidad al sitio de invernada de los que sobreviven.
    // A. colubris, Carolina del Sur: aparente 19,4 % (MEDIDO, Wilson J Ornithol
    // 126(4)) / supervivencia ~0,36 = ~0,54 (DERIVADO).
    float fidelidadInvernal = 0.54f;
    // Punto del ADIPOSTATO (grasa 0..1 bajo la que entra en torpor). ESTIMADO,
    // calibrado contra el reparto MEDIDO de la noche de un ave de ~3 g (49 %
    // profundo, 34 % normotermia: A. alexandri, Shankar et al. 2022). Se
    // escala con la masa (MEDIDO: el torpor profundo cae con la masa).
    float puntoTorpor = 0.55f;          // en reserva (azucar + 0,85 grasa)
    float puntoTorporIncubando = 0.20f;   // INFERIDO: criando, solo con grasa < ~5 % de la masa (eLife 2021, A. colubris)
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
    // --- la vida (2026-12-17) ---
    ParamVida vida;
};
// La especie anida HOY (dia del ano)? Solo las que anidan en Mexico.
inline bool temporadaDeNido(const Especie& e, float dia) {
    if (!e.anidaEnMexico || e.vida.temporadaNidoFin < e.vida.temporadaNidoIni) return false;
    if (dia < 0) return true;
    const int d = (int)dia % 365;
    return d >= e.vida.temporadaNidoIni && d <= e.vida.temporadaNidoFin;
}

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
// desde el reloj del mundo empezando en DIA_INICIAL. Si algun dia hay
// estaciones, basta con pasar su dia del ano en Mundo::diaDelAno.
//
// ⚠️ 2026-12-17 (LA VIDA): el calendario va en el EJE DEMOGRAFICO, x8 (1 dia de
// juego = 8 dias de calendario). Antes iba 1:1 y un ano duraba 365 dias de
// juego, pero la vida va x8 (la longevidad maxima, 8,8 anos, son ~400 dias de
// juego): con el calendario 1:1 un colibri viviria un solo ano, criaria una
// temporada y la supervivencia ANUAL medida no tendria sentido. Asi todo lo
// del ciclo de vida (edad, nido, temporada de cria, migracion) usa el mismo
// ano: 45,6 dias de juego (~18 h reales). La energia del dia y la noche sigue
// sin comprimir (21_COLIBRI_IA.json, "DECISION_DE_DOS_EJES").
constexpr int DIAS_POR_ANO = 365;
// Mundo nuevo: 16 de noviembre (ESTIMADO, decision de juego): pleno invierno
// para las migratorias, que asi se ven desde el principio.
constexpr int DIA_INICIAL = 319;
inline float diaDelAnoDeJuego(double diasDelMundo) {
    double d = std::fmod((double)DIA_INICIAL + (diasDelMundo < 0 ? 0.0 : diasDelMundo) * FACTOR_DEMOGRAFICO,
                         (double)DIAS_POR_ANO);
    return (float)d;
}
// Dias REALES de la vida -> dias de juego.
inline double diasDeJuego(double diasReales) { return diasReales / FACTOR_DEMOGRAFICO; }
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
    // El tiempo (2026-12-17). Por defecto, un dia templado sin lluvia ni viento.
    virtual float temperaturaC(float /*x*/, float /*y*/, float /*z*/, float /*hora*/) const { return 20.0f; }
    virtual float lluvia() const { return 0.0f; }     // 0..1, la que cae (Clima::Perfil::agua)
    virtual float viento() const { return 0.0f; }     // 0..1
    // DONDE SE POSA Y DONDE ANIDA (2026-12-17). Aislado aqui a proposito: hoy
    // se buscan hojas/ramas como BLOQUES (implementacion por defecto, abajo);
    // si el follaje deja de ser bloques (puntos de rama), el juego solo tiene
    // que sobrescribir estas dos y la IA no cambia.
    //   perchaCerca: un sitio para posarse cerca de la columna (fx, fz), mejor
    //     en lo alto de una hoja/rama de arbol; devuelve la SUPERFICIE donde
    //     apoya las patas (px, py, pz). `suelo` = sueloEn(fx, fz).
    //   sitioNidoCerca: una rama con aire encima cerca de (x, y, z), a la
    //     altura sobre el suelo mas parecida a `alturaBloques`; devuelve la
    //     base de la taza.
    // `azar` es el generador del ave (determinista).
    virtual bool perchaCerca(int fx, int fz, int suelo, uint32_t& azar, float& px, float& py, float& pz) const;
    virtual bool sitioNidoCerca(float x, float y, float z, float alturaBloques, uint32_t& azar,
                                float& nx, float& ny, float& nz) const;
};
inline bool solido(BlockType t) {
    return t != BLOCK_AIR && t != BLOCK_WATER && !daNectar(t) && t != BLOCK_TALLGRASS &&
           !Compuesto::Flor::esFlor(t);
}
namespace detalleSitio {
inline float azar01(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s & 0xFFFFFF) / (float)0x1000000; }
} // namespace detalleSitio
// Por defecto: lo mas alto con hueco cerca de (fx, fz); mejor una hoja de
// arbol (donde se posan de verdad), si no un arbusto o nopal.
inline bool IMundo::perchaCerca(int fx, int fz, int suelo, uint32_t& azar, float& px, float& py, float& pz) const {
    int mejor = -1;
    for (int k = 0; k < 14; ++k) {
        const int x = fx + (int)(detalleSitio::azar01(azar) * 9.0f) - 4, z = fz + (int)(detalleSitio::azar01(azar) * 9.0f) - 4;
        const int s = sueloEn(x, z);
        if (s > suelo && s < suelo + 9 && bloque(x, s + 1, z) == BLOCK_AIR) {
            const int puntos = esHojaDeArbol(bloque(x, s, z)) ? 2 : 1;
            if (puntos > mejor) {
                mejor = puntos; px = x + 0.5f; py = (float)s + 1.0f; pz = z + 0.5f;
                if (puntos == 2) break;
            }
        }
    }
    return mejor >= 0;
}
// Por defecto: lo alto de un bloque macizo (mejor hoja) con aire encima, a
// menos de 5 bloques, buscando la altura sobre el suelo pedida.
inline bool IMundo::sitioNidoCerca(float x, float y, float z, float alturaBloques, uint32_t& azar,
                                   float& nx, float& ny, float& nz) const {
    float mejor = 1e9f;
    for (int k = 0; k < 24; ++k) {
        const int px = (int)std::floor(x + (detalleSitio::azar01(azar) - 0.5f) * 10.0f);
        const int pz = (int)std::floor(z + (detalleSitio::azar01(azar) - 0.5f) * 10.0f);
        if (!cargado(px, pz)) continue;
        const int y0 = (int)std::floor(y) + 4;
        for (int py = y0; py > y0 - 12; --py) {
            const BlockType b = bloque(px, py, pz);
            if (!solido(b) || bloque(px, py + 1, pz) != BLOCK_AIR) continue;
            // El suelo: el mas bajo de los vecinos a 2 bloques (troncos y ramas
            // son finos; bajar por la columna confundiria el tronco con el suelo).
            const int g = (std::min)((std::min)(sueloEn(px + 2, pz), sueloEn(px - 2, pz)), (std::min)(sueloEn(px, pz + 2), sueloEn(px, pz - 2)));
            const float h = (float)(py - g);                 // bloques sobre el suelo
            if (h < 1.0f) break;                             // en el suelo no
            const float pena = std::fabs(h - alturaBloques) - (esHojaDeArbol(b) ? 0.5f : 0.0f);
            if (pena < mejor) { mejor = pena; nx = px + 0.5f; ny = (float)py + 1.0f; nz = pz + 0.5f; }
            break;
        }
    }
    return mejor < 1e8f;
}
inline bool habitatAdmite(const Especie& e, int bioma) {
    if (e.biomas == 0 || bioma < 0 || bioma >= 32) return true;
    return (e.biomas >> bioma) & 1u;
}

// ----------------------------------------------------------------------------
// UNA FLOR RECORDADA
// ----------------------------------------------------------------------------
// `periodo` (2026-12-17): la recarga que el ave CREE que tiene esa flor (s de
// juego); la APRENDE visitandola (21_COLIBRI_IA.json: "periodo_recarga_estimado
// APRENDIDO por experiencia, no dado"; MEDIDO que aprenden recargas de 10-40 min).
struct Flor { int x, y, z; float calidad; double ultimaVisita; float periodo = 25.0f; };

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

    // ---- LA VIDA (2026-12-17) ----
    double nacido = -1e9;    // dia de juego en que salio del huevo (-1e9 = sin asignar)
    float proteina = 0.6f;   // tercer deposito: solo de insectos (21_ IA, MEDIDO que es obligatoria)
    float masa = 3.3f;       // g (su RHP y su punto de torpor)
    float agresividad = 0.5f;   // 0..1 (ESTIMADO: rasgo de diseno, 21_ IA)
    uint8_t torpor = 0;      // 0 no, 1 superficial, 2 profundo (con estado TORPOR)
    float recalentar = 0;    // s que le faltan para recalentarse (no puede volar ni huir)
    float entrandoTorpor = 0;   // s desde que empezo a enfriarse (transicion, ~0,45 C/min MEDIDO)
    bool dormido = false;    // posado de noche, normotermico
    bool mojado = false;     // le llovio encima: se sacude al escampar
    uint32_t nido = 0;       // id del nido que lleva (hembra), 0 = ninguno
    bool fecundada = false;  // copulo y aun no ha puesto
    int8_t intentos = 0;     // nidos empezados esta temporada
    int16_t temporada = -1;  // el ano de juego al que se refiere `intentos`
    uint32_t madre = 0;      // del volanton: ident de su madre mientras depende
    double independiente = -1e9;   // dia de juego en que deja de depender
    float calidad = 0.6f;    // 0..1: lo que rinde su territorio (resumen de lejos)
    float sinTerritorio = 0; // dias de juego como flotante (sin territorio propio)
    double salida = -1, llegada = -1;   // migratorias: dias del ano de su viaje este ciclo
    bool migrando = false;   // se esta yendo (vuela hacia el norte y desaparece lejos)
    // Puesto a mano (huevo del creativo, banco): SIN TOPE (PEDIDO 2026-12-20,
    // "elimina cualquier limite de generar"). Cerca del jugador siempre va en
    // detalle aunque haya mas de MAX_VIVOS, y nunca se olvida por memoria.
    bool aMano = false;
    float tCurioso = 0;      // s que lleva investigando lo que tiene el jugador en la mano
    uint8_t destino = 0;     // a donde vuela con DIRECCIONAL (Destino)
    uint8_t causa = 0;       // de que murio (Causa), si murio
    bool perchaProvisional = false;   // la puso el resumen de lejos sin mundo cargado: se elige al llegar
    float tTolera = 0;       // s que aun tolera intrusos (decidio no defender)
    float disp = 1.0f;       // nectar que encontro en la flor que liba (0..1)

    float r01() { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
                  return (float)(azar & 0xFFFFFF) / (float)0x1000000; }
};

// A donde va un DIRECCIONAL (Ave::destino). El de antes: flor si florObjetivo
// >= 0, si no la percha; lo demas es nuevo (2026-12-17).
enum Destino : uint8_t { D_PERCHA = 0, D_FLOR, D_NIDO, D_JUGADOR, D_AGUA, D_FUERA, D_VISITA };   // D_VISITA: a otro sitio y se posa alli un rato
// De que muere (Ave::causa y Mundo::muertes).
enum Causa : uint8_t { C_NINGUNA = 0, C_INANICION, C_FRIO, C_VEJEZ, C_FONDO, C_JUGADOR, C_SIN_TERRITORIO, C_NIDO, N_CAUSAS };
inline const char* nombreCausa(int c) {
    static const char* const N[N_CAUSAS] = { "ninguna", "inanicion", "frio", "vejez", "depredacion/accidente (fondo)",
                                             "el jugador", "sin territorio", "en el nido" };
    return c >= 0 && c < N_CAUSAS ? N[c] : "?";
}
// Edad en dias REALES (la escala de la biologia).
inline double edadReal(const Ave& a, double diaMundo) { return (diaMundo - a.nacido) * FACTOR_DEMOGRAFICO; }
inline bool esAdulto(const Ave& a, const Especie& E, double diaMundo) { return edadReal(a, diaMundo) >= E.vida.madurezDias; }

// ----------------------------------------------------------------------------
// ⭐ EL NIDO (2026-12-17)
// ----------------------------------------------------------------------------
// La taza de la especie (Especie::mallaNido) en una rama a ~1,1 m. La hembra
// sola la construye, pone, incuba y ceba. Si la empezo estando lejos (sin
// chunks), va en su posadero; si no, en el sitio que da IMundo::sitioNidoCerca.
enum EtapaNido : uint8_t { N_CONSTRUYENDO = 0, N_PUESTA, N_INCUBACION, N_POLLOS, N_VACIO };
struct Nido {
    uint32_t id = 0;
    float x = 0, y = 0, z = 0;        // centro de la base de la taza (bloques)
    uint8_t especie = 0;
    uint32_t madre = 0;               // ident de la hembra
    uint8_t etapa = N_CONSTRUYENDO;
    uint8_t huevos = 0, pollos = 0;
    double tEtapa = 0;                // dia de juego en que empezo la etapa
    double durEtapa = 0;              // dias de juego que dura
    float sinMadre = 0;               // dias de juego sin que la madre lo atienda
    bool fracasado = false;
    float giro = 0;                   // yaw de la taza (para que no todas miren igual)
    double tVisita = -1e9;            // ultima vez que la madre estuvo (reloj del Mundo, s)
    float percha0[3] = {};            // el posadero de la madre antes del nido (lo recupera al acabar)
};

// ----------------------------------------------------------------------------
// ⭐ EL CADAVER (2026-12-17)
// ----------------------------------------------------------------------------
// Cae al suelo y se queda de lado, con las alas plegadas. Persistencia de un
// ave pequena en el campo: media ~1 dia (DERIVADO de Balcomb 1986, Auk 103:817,
// 1,6 y 0,9 dias en paseriformes; Ravache et al. 2026, mediana 1,91 dias);
// no se comprime (es el carronero, no la vida del ave).
struct Cadaver {
    float x = 0, y = 0, z = 0, yaw = 0, vy = 0;
    uint8_t especie = 0;
    bool macho = true, joven = false;
    bool enSuelo = false;
    double muerto = 0;                // dia de juego
    float vida = 1.0f;                // dias de juego que durara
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
// LOS HUEVOS DE LA MALLA DEL NIDO (2026-12-17)
// ----------------------------------------------------------------------------
// El OBJ del nido trae la taza Y sus 2 huevos en un solo grupo. Para dibujar
// 0, 1 o 2 huevos (o pollos en su lugar) hay que saber que triangulo es de
// que: los huevos estan en el centro de la taza, arriba, y usan TODOS la
// misma isla del atlas (la "huevo", blanca). Regla: entre los triangulos del
// centro, la UV (redondeada) mas repetida es la del huevo; luego se parten
// en dos por el eje en que mas se separan. tag: 0 taza, 1 huevo A, 2 huevo B.
// Devuelve cuantos huevos hallo (0 o 2). cx/cy/cz: el centro de cada huevo.
inline int separarHuevos(const Malla& M, std::vector<uint8_t>& tag, float cen[2][3]) {
    const size_t nt = M.triangulos();
    tag.assign(nt, 0);
    if (nt == 0) return 0;
    float y0 = 1e9f, y1 = -1e9f, r1 = 0;
    for (size_t i = 0; i < nt * 3; ++i) {
        const float* v = &M.v[i * 5];
        y0 = (std::min)(y0, v[1]); y1 = (std::max)(y1, v[1]);
        r1 = (std::max)(r1, std::sqrt(v[0] * v[0] + v[2] * v[2]));
    }
    auto centro = [&](size_t t, float* c, float* uv) {
        c[0] = c[1] = c[2] = uv[0] = uv[1] = 0;
        for (int q = 0; q < 3; ++q) { const float* v = &M.v[(t * 3 + q) * 5]; for (int e = 0; e < 3; ++e) c[e] += v[e] / 3; uv[0] += v[3] / 3; uv[1] += v[4] / 3; }
    };
    std::unordered_map<int, int> cuenta;
    auto claveUV = [](const float* uv) { return (int)std::floor(uv[0] * 20.0f) * 64 + (int)std::floor(uv[1] * 20.0f); };
    std::vector<char> central(nt, 0);
    for (size_t t = 0; t < nt; ++t) {
        float c[3], uv[2]; centro(t, c, uv);
        if (std::sqrt(c[0] * c[0] + c[2] * c[2]) < 0.45f * r1 && c[1] > y0 + 0.3f * (y1 - y0)) { central[t] = 1; ++cuenta[claveUV(uv)]; }
    }
    int mejor = -1, mejorN = 0;
    for (const auto& kv : cuenta) if (kv.second > mejorN) { mejorN = kv.second; mejor = kv.first; }
    if (mejorN < 8) return 0;
    // Eje de mas separacion (x o z) y corte en la mediana.
    std::vector<std::pair<float, size_t>> h;
    float mn[2] = { 1e9f, 1e9f }, mx[2] = { -1e9f, -1e9f };
    for (size_t t = 0; t < nt; ++t) {
        if (!central[t]) continue;
        float c[3], uv[2]; centro(t, c, uv);
        if (claveUV(uv) != mejor) continue;
        h.push_back({ 0.0f, t });
        mn[0] = (std::min)(mn[0], c[0]); mx[0] = (std::max)(mx[0], c[0]);
        mn[1] = (std::min)(mn[1], c[2]); mx[1] = (std::max)(mx[1], c[2]);
    }
    const int eje = (mx[0] - mn[0]) >= (mx[1] - mn[1]) ? 0 : 2;
    for (auto& p : h) { float c[3], uv[2]; centro(p.second, c, uv); p.first = c[eje]; }
    std::sort(h.begin(), h.end());
    float suma[2][4] = {};
    for (size_t k = 0; k < h.size(); ++k) {
        const int g = k < h.size() / 2 ? 0 : 1;
        tag[h[k].second] = (uint8_t)(g + 1);
        float c[3], uv[2]; centro(h[k].second, c, uv);
        for (int e = 0; e < 3; ++e) suma[g][e] += c[e];
        suma[g][3] += 1;
    }
    for (int g = 0; g < 2; ++g) for (int e = 0; e < 3; ++e) cen[g][e] = suma[g][3] > 0 ? suma[g][e] / suma[g][3] : 0;
    return 2;
}

// ----------------------------------------------------------------------------
// ⭐ LA VIDA: CONSTANTES DEL MODELO (2026-12-17)
// ----------------------------------------------------------------------------
// Cada una con su etiqueta; las fuentes, en 21_COLIBRI_IA.json ("vida").
namespace Vida {
// Gasto base: en percha vaciaria el azucar en ~6 h de juego (la tasa de siempre).
constexpr float BASE = 1.0f / (6.0f * 3600.0f * (SEG_DIA / 86400.0f));   // por s real
constexpr float GRASA_POR_AZUCAR = 0.85f;
// ADIPOSTATO (21_ IA, "adipostato"): de dia guardan poca grasa y engordan al
// final de la tarde (patron MEDIDO; niveles ESTIMADO).
constexpr float GRASA_DIA = 0.35f, GRASA_OCASO = 0.75f, HORAS_ENGORDE = 1.5f;
// TORPOR (21_ IA, "espectro_torpor"):
constexpr float COSTE_TORPOR_SUPERFICIAL = 0.4f;    // MEDIDO
constexpr float TRANSICION_S = 55.0f;               // ~55 min de juego: enfria ~0,45 C/min (MEDIDO)
constexpr float RECALENTAR_PROFUNDO_S = 25.0f;      // 20-30 min (MEDIDO)
constexpr float RECALENTAR_SUPERFICIAL_S = 5.0f;    // < 5 min (MEDIDO)
constexpr float PULSO_PROFUNDO = 0.15f, PULSO_SUPERFICIAL = 0.03f;   // ESTIMADO (21_ IA)
constexpr float RESERVA_PARA_PROFUNDO = 0.30f;      // ESTIMADO: lo que cuesta salir (pulso + recalentar + madrugada)
constexpr float RESERVA_EMERGENCIA = 0.12f;        // ESTIMADO
constexpr float AISLAMIENTO_NIDO = 0.5f;            // ESTIMADO: la taza abriga a la hembra
constexpr float NOCHE_SIN_TORPOR_NUEVO = 0.75f;     // MEDIDO (Eberts et al. 2021, eLife)
constexpr float HORAS_DESPERTAR = 0.67f;            // ~1 h antes del alba (MEDIDO, Proc R Soc B 2023)
// Frio: gasto en reposo por debajo de 20 C (ESTIMADO, lineal) y torpor que
// defiende su temperatura minima por debajo de 8 C (ESTIMADO).
inline float factorFrio(float T) { return T < 20.0f ? 1.0f + 0.03f * (20.0f - T) : 1.0f; }
inline float costeTorporProfundo(float T) { return 0.013f * (T < 8.0f ? 1.0f + 0.25f * (8.0f - T) : 1.0f); }
// Vuelo con lluvia fuerte: +9 % a +57 % de potencia (MEDIDO, Ortega-Jimenez y
// Dudley 2012, PNAS). Lluvia ligera: efecto marginal (MEDIDO). Viento: ESTIMADO.
inline float factorVuelo(float lluvia, float viento) {
    float k = 1.0f;
    if (lluvia >= 0.6f) k *= 1.09f + 0.48f * (std::min)(1.0f, (lluvia - 0.6f) / 0.4f);
    return k * (1.0f + 0.3f * viento);
}
// Poblacion
constexpr float T_INMIGRACION_DIAS = 1.0f;     // una vacante se llena en ~1 dia de juego (INFERIDO: reocupacion rapida)
constexpr float CAPACIDAD_MAX_CELDA = 4.0f;    // ESTIMADO
constexpr float FLORES_POR_TERRITORIO = 40.0f; // ESTIMADO
constexpr float RIESGO_FLOTANTE = 3.0f;        // ESTIMADO: sin territorio el riesgo se triplica
constexpr float FIN_NIDO_VACIO_DIAS = 3.0f;    // ESTIMADO: la taza vacia aguanta unos dias
// Intervalo de visitas a una flor que se rellena (s de juego = min). MEDIDO
// que aprenden recargas de 10-40 min (21_ IA, "trapline"); cada flor, la suya.
inline float periodoRecarga(BlockType t) { return 15.0f + (float)(((uint32_t)t * 2654435761u) >> 27) * 0.65f; }
} // namespace Vida

// ----------------------------------------------------------------------------
// EL JUGADOR, COMO LO VEN LOS COLIBRIES (2026-12-17)
// ----------------------------------------------------------------------------
struct Jugador {
    float x = 0, y = 0, z = 0;
    float velocidad = 0;     // bloques/s (horizontal)
    bool vistoso = false;    // lleva en la mano algo de color vivo (una flor...)
};
// Distancia de huida (bloques). AUSENTE en colibries. ESTIMADO: 3 bloques
// (~1,8 m) ante alguien quieto, hasta 5 (~3 m) si viene deprisa (la regla
// general en aves: huyen antes cuanto mas rapido se acerca la amenaza, INFERIDO).
inline float distanciaHuida(float vel) { return 3.0f + 2.0f * (std::min)(1.0f, (std::max)(0.0f, vel) / 4.0f); }

// Densidad relativa por bioma (21_COLIBRI_IA.json, "densidad_por_bioma").
inline float densidadBioma(int b) {
    using namespace TerrainGen;
    switch (b) {
        case BIOME_FOREST:    return 1.0f;
        case BIOME_PLAINS:    return 0.7f;
        case BIOME_DESERT:    return 0.6f;
        case BIOME_MOUNTAINS: return 0.4f;
        case BIOME_BEACH:     return 0.1f;
        case BIOME_OCEAN: case BIOME_OCEAN_DEEP: case BIOME_MOUNTAIN_PEAKS: return 0.0f;
        default:              return 0.7f;   // ESTIMADO: biomas que el JSON no lista
    }
}

// ----------------------------------------------------------------------------
// LA REJILLA DE POBLACION: celdas de 64x64 bloques
// ----------------------------------------------------------------------------
// Se SIEMBRA una vez, la primera vez que el jugador anda cerca: cuantas flores
// tiene (muestreo) x la densidad del bioma = cuantos territorios caben. Desde
// entonces lleva la cuenta: las vacantes (muertes, migracion) las llenan los
// jovenes que se dispersan y, si no, inmigrantes de fuera del mundo simulado.
struct Celda {
    int32_t cx = 0, cz = 0;
    uint8_t capacidad = 0;
    int16_t bioma = -1;
    uint8_t nSitios = 0;
    int32_t sitio[6][3] = {};    // flores halladas al sembrar: centros de territorio
    uint16_t ocupantes = 0;      // (transitorio) cuantos tienen aqui su percha
};
inline int64_t claveCelda(int cx, int cz) { return (int64_t)(((uint64_t)(uint32_t)cx << 32) | (uint32_t)cz); }
inline int celdaDe(float v) { return (int)std::floor(v / CELDA); }

inline float reserva(const Ave& a) { return a.azucar + Vida::GRASA_POR_AZUCAR * a.grasa; }
inline void gastar(Ave& a, float x) {
    a.azucar -= x;
    if (a.azucar < 0) { a.grasa += a.azucar / Vida::GRASA_POR_AZUCAR; a.azucar = 0; }
    if (a.grasa < 0) a.grasa = 0;
}

// ----------------------------------------------------------------------------
// EL GENERADOR, LA POBLACION Y LA IA
// ----------------------------------------------------------------------------
class Mundo {
public:
    std::vector<Ave> aves;           // EN DETALLE: los de cerca (naturales <= MAX_VIVOS; a mano, sin tope), IA completa
    std::vector<Ave> lejos;          // el resto de la poblacion: resumen barato
    std::vector<Ave> fuera;          // migratorios fuera de Mexico (vuelven en su temporada)
    std::vector<Nido> nidos;
    std::vector<Cadaver> cadaveres;
    std::unordered_map<int64_t, Celda> celdas;
    double reloj = 0;                // segundos de juego de esta sesion (memoria de flores)
    double dias = 0;                 // dias de juego vividos por esta poblacion (se guarda)
    float tSondeo = 0;               // (compatibilidad)
    float diaDelAno = -1.0f;         // del calendario (ver arriba); -1 = sin calendario
    bool pausaIA = false;            // solo para las fotos del banco: quietos donde estan
    bool siembra = true;             // poblacion natural; forzar() la apaga (escenas aisladas)
    uint32_t siguienteIdent = 1;     // identidad de cada ave (su voz de zumbido)
    uint32_t siguienteNido = 1;
    uint32_t rng = 0x2545F491u;
    // El tiempo de este cuadro (lo da IMundo).
    float temperatura = 20.0f, lluvia = 0.0f, viento = 0.0f;
    // Estadisticas de la sesion (no se guardan).
    uint32_t muertes[N_CAUSAS] = {};
    uint32_t volantones = 0, inmigrantes = 0, nidosExitosos = 0, nidosFracasados = 0, idas = 0, regresos = 0;

    // hora: 0..24. jx,jy,jz: el jugador (quieto, sin nada en la mano).
    void actualizar(float dt, const IMundo& m, float hora, float jx, float jy, float jz) {
        Jugador j; j.x = jx; j.y = jy; j.z = jz;
        actualizar(dt, m, hora, j);
    }
    void actualizar(float dt, const IMundo& m, float hora, const Jugador& j) {
        if (dt <= 0) return;
        if (dt > 0.1f) dt = 0.1f;
        if (pausaIA) return;
        reloj += dt;
        dias += dt / SEG_DIA;
        temperatura = m.temperaturaC(j.x, j.y, j.z, hora);
        lluvia = m.lluvia(); viento = m.viento();
        // 1. Lo lento: los de lejos, los de fuera, los nidos, la siembra.
        tLento_ += dt;
        if (tLento_ >= TICK_LENTO) { const float paso = tLento_; tLento_ = 0; pasoLento(paso, m, hora, j); }
        // 2. Quien va en detalle.
        tReparto_ -= dt;
        if (tReparto_ <= 0) { tReparto_ = 0.5f; repartir(m, hora, j); }
        // 3. La IA de detalle.
        for (size_t i = 0; i < aves.size(); ++i) pensar(aves[i], (int)i, dt, m, hora, j);
        retirarMuertosDeCerca();
        // 4. Los cadaveres caen y se los llevan.
        actualizarCadaveres(dt, m);
    }

    size_t poblacion() const { return aves.size() + lejos.size(); }
    int anoDeJuego() const { return (int)std::floor(((double)DIA_INICIAL + dias * FACTOR_DEMOGRAFICO) / DIAS_POR_ANO); }

    // Que especie aparece aqui y ahora: sorteo por abundancia x presencia
    // (estacion) entre las que admiten el bioma. -1 si ninguna.
    int elegirEspecie(int bioma) { return sortearEspecie(bioma, true); }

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
    // a poner mas, ya no me deja, elimina cualquier limite de generar"). El
    // jugador suelta cuantos quiera (aMano): cerca van todos en detalle;
    // MAX_VIVOS solo frena a la poblacion NATURAL que sube a detalle (si ya hay
    // muchos soltados a mano, no aparecen mas por su cuenta).
    //
    // Es un INDIVIDUO NUEVO de la poblacion (adulto, sexo al azar con la
    // fraccionMachos de su especie): vive, come, duerme y muere como los demas
    // y se guarda con el mundo. Se queda un segundo cerniendo donde lo soltaron
    // (mirando al jugador) y luego se va a su posadero; de ahi, a buscar flores.
    // DOS AJUSTES para que eso se vea: 2 s de CALMA y su posadero ~5 bloques
    // MAS ALLA, en la linea jugador->ave (si no, se posaba junto al jugador,
    // huia, volvia... sin fin).
    int soltar(const IMundo& m, int especie, float x, float y, float z, float yaw, float jx, float jz) {
        if (especie <= 0 || especie >= numEspecies()) return -1;
        const Especie& E = especieDe(especie);
        Ave a = nuevoIndividuo(especie, -1, nacidoAdulto(especie, -1));
        a.aMano = true;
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
        a.destino = D_PERCHA;
        cambiar(a, ESTACIONARIO, 1.0f);
        aves.push_back(a);
        return (int)aves.size() - 1;
    }

    // Pone un ave a mano (banco de fotos, pruebas). Devuelve su indice.
    // Apaga la poblacion natural: las escenas forzadas van aisladas.
    int forzar(int especie, bool macho, float x, float y, float z, Estado e, float yaw) {
        siembra = false;
        Ave a = nuevoIndividuo(especie, macho ? 1 : 0, nacidoAdulto(especie, macho ? 1 : 0));
        a.aMano = true;
        a.x = x; a.y = y; a.z = z; a.yaw = yaw;
        a.percheX = x; a.percheY = y; a.percheZ = z;
        a.tx = x; a.ty = y; a.tz = z;
        cambiar(a, e, 1e9f);
        aves.push_back(a);
        return (int)aves.size() - 1;
    }

    // Un nido a mano (banco y pruebas): en (x, y, z) = la base de la taza.
    // Si `madre` >= 0 (indice en aves), es suyo y ella lo atiende.
    int forzarNido(int especie, float x, float y, float z, EtapaNido etapa, int madre = -1) {
        Nido n;
        n.id = siguienteNido++;
        n.x = x; n.y = y; n.z = z; n.especie = (uint8_t)especie;
        n.etapa = (uint8_t)etapa;
        const ParamVida& V = especieDe(especie).vida;
        n.huevos = etapa == N_PUESTA ? 1 : (etapa == N_INCUBACION ? (uint8_t)V.huevos : 0);
        n.pollos = etapa == N_POLLOS ? (uint8_t)V.huevos : 0;
        n.tEtapa = dias;
        n.durEtapa = duracionEtapa(V, etapa, 0.5f);
        n.giro = (float)(semilla() % 628u) * 0.01f;
        n.tVisita = reloj;
        if (madre >= 0 && madre < (int)aves.size()) {
            Ave& h = aves[(size_t)madre];
            n.madre = h.ident;
            n.percha0[0] = h.percheX; n.percha0[1] = h.percheY; n.percha0[2] = h.percheZ;
            h.nido = n.id;
            h.percheX = x; h.percheY = y + especieDe(h.especie).alturaPercha; h.percheZ = z;
        }
        nidos.push_back(n);
        return (int)nidos.size() - 1;
    }

    Nido* nidoPorId(uint32_t id) {
        if (!id) return nullptr;
        for (Nido& n : nidos) if (n.id == id) return &n;
        return nullptr;
    }
    // Lo que crece un volanton hasta el tamano adulto (ESTIMADO; salen del
    // nido casi con la masa adulta, MEDIDO cualitativo).
    float escalaEdad(const Ave& a) const {
        const double e = edadReal(a, dias);
        return e >= 40.0 ? 1.0f : 0.9f + 0.1f * (float)(std::max)(0.0, e) / 40.0f;
    }

    // ---- EL JUGADOR: golpear y recoger ----
    // Indice del ave de cerca que cruza el rayo, o -1.
    int aveApuntada(float ox, float oy, float oz, float dx, float dy, float dz, float alcance) const {
        int mejor = -1; float mejorT = alcance;
        for (size_t i = 0; i < aves.size(); ++i) {
            const float t = rayoEsfera(ox, oy, oz, dx, dy, dz, aves[i].x, aves[i].y, aves[i].z, 0.35f);
            if (t >= 0 && t < mejorT) { mejorT = t; mejor = (int)i; }
        }
        return mejor;
    }
    // Muere el ave `i` (de cerca) y deja su cadaver.
    bool matarAve(int i, Causa c = C_JUGADOR) {
        if (i < 0 || i >= (int)aves.size()) return false;
        morir(aves[(size_t)i], c);
        retirarMuertosDeCerca();
        return true;
    }
    int cadaverApuntado(float ox, float oy, float oz, float dx, float dy, float dz, float alcance) const {
        int mejor = -1; float mejorT = alcance;
        for (size_t i = 0; i < cadaveres.size(); ++i) {
            const Cadaver& c = cadaveres[i];
            const float t = rayoEsfera(ox, oy, oz, dx, dy, dz, c.x, c.y + 0.1f, c.z, 0.4f);
            if (t >= 0 && t < mejorT) { mejorT = t; mejor = (int)i; }
        }
        return mejor;
    }
    Cadaver retirarCadaver(int i) {
        Cadaver c;
        if (i < 0 || i >= (int)cadaveres.size()) return c;
        c = cadaveres[(size_t)i];
        cadaveres.erase(cadaveres.begin() + i);
        return c;
    }
    // Tirar uno del inventario: cae donde lo suelta y vuelve a contar su tiempo.
    void soltarCadaver(float x, float y, float z, float yaw, int especie, bool macho) {
        Cadaver c;
        c.x = x; c.y = y; c.z = z; c.yaw = yaw;
        c.especie = (uint8_t)especie; c.macho = macho;
        c.muerto = dias;
        c.vida = vidaCadaver();
        meterCadaver(c);
    }

    // ---- GUARDAR / CARGAR (saves/<mundo>/colibries.dat) ----
    // Binario, versionado. Determinista: lo mismo cargado y vuelto a guardar
    // da los mismos bytes (las aves se guardan en orden de identidad, las de
    // cerca "posadas" en su percha, como las ve el resumen de lejos).
    static constexpr uint32_t MAGIA = 0x564C4F43u;   // "COLV"
    static constexpr uint32_t VERSION = 1;
    void guardar(std::vector<uint8_t>& out) const;
    bool cargar(const uint8_t* d, size_t n);
    bool guardarArchivo(const std::string& ruta) const {
        std::vector<uint8_t> b; guardar(b);
        std::FILE* f = std::fopen(ruta.c_str(), "wb");
        if (!f) return false;
        const bool ok = std::fwrite(b.data(), 1, b.size(), f) == b.size();
        std::fclose(f);
        return ok;
    }
    // Sin archivo (mundo viejo o nuevo): devuelve false y la poblacion se
    // siembra sola segun el jugador explora (la que generaria el bioma).
    bool cargarArchivo(const std::string& ruta) {
        std::FILE* f = std::fopen(ruta.c_str(), "rb");
        if (!f) return false;
        std::vector<uint8_t> b;
        uint8_t buf[65536];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) b.insert(b.end(), buf, buf + n);
        std::fclose(f);
        return cargar(b.data(), b.size());
    }

private:
    float tLento_ = 0, tReparto_ = 0;
    std::unordered_map<uint32_t, Ave*> indice_;           // ident -> ave (en el paso lento)
    std::unordered_map<int64_t, uint32_t> machos_;        // celda -> especies con macho adulto (bits)
    std::unordered_map<int64_t, double> vaciada_;         // flor -> cuando la vaciaron (reloj)
    std::vector<Ave> nuevos_;                             // nacidos/llegados en este paso lento

    uint32_t semilla() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
    float azar01() { return (float)(semilla() & 0xFFFFFF) / (float)0x1000000; }
    static float expo(float u, float media) { return -std::log(1.0f - 0.999f * u) * media; }

    static float rayoEsfera(float ox, float oy, float oz, float dx, float dy, float dz,
                            float cx, float cy, float cz, float r) {
        const float lx = cx - ox, ly = cy - oy, lz = cz - oz;
        const float t = lx * dx + ly * dy + lz * dz;
        if (t < 0) return -1;
        const float px = lx - dx * t, py = ly - dy * t, pz = lz - dz * t;
        return (px * px + py * py + pz * pz) <= r * r ? t : -1;
    }

    // ---- individuos ----
    int sortearEspecie(int bioma, bool conEstacion) {
        float total = 0;
        const int n = numEspecies();
        for (int i = 0; i < n; ++i) {
            const Especie& e = especieDe(i);
            if (!habitatAdmite(e, bioma)) continue;
            total += e.abundancia * (conEstacion ? presencia(e, diaDelAno) : 1.0f);
        }
        if (total <= 0) return -1;
        float r = (float)(semilla() % 100000u) * 1e-5f * total;
        for (int i = 0; i < n; ++i) {
            const Especie& e = especieDe(i);
            if (!habitatAdmite(e, bioma)) continue;
            const float p = e.abundancia * (conEstacion ? presencia(e, diaDelAno) : 1.0f);
            if (p <= 0) continue;
            if (r < p) return i;
            r -= p;
        }
        return n - 1;
    }
    // Supervivencia anual por sexo -> riesgo por dia de juego.
    static float riesgoDiario(const Especie& E, bool macho) {
        const float s = macho ? E.vida.supervivenciaMacho : E.vida.supervivenciaHembra;
        return -std::log((std::max)(0.01f, s)) / (float)DIAS_ANO_JUEGO;
    }
    // Edad de un adulto al azar (distribucion estable con supervivencia constante).
    double nacidoAdulto(int especie, int sexo) {
        const Especie& E = especieDe(especie);
        const bool macho = sexo == 1 || (sexo < 0 && azar01() < 0.5f);
        const float s = macho ? E.vida.supervivenciaMacho : E.vida.supervivenciaHembra;
        float anos = E.vida.madurezDias / 365.0f + expo(azar01(), 1.0f / -std::log((std::max)(0.01f, s)));
        anos = (std::min)(anos, E.vida.longevidadMaxAnos - 0.5f);
        return dias - diasDeJuego(anos * 365.0);
    }
    Ave nuevoIndividuo(int especie, int sexo, double nacido) {
        const Especie& E = especieDe(especie);
        Ave a;
        a.azar = semilla() | 1u;
        a.fase = (float)(semilla() % 628u) * 0.01f;
        a.especie = (uint8_t)especie;
        a.macho = sexo < 0 ? a.r01() < E.fraccionMachos : sexo == 1;
        a.ident = siguienteIdent++;
        a.masa = (a.macho ? E.vida.masaMachoG : E.vida.masaHembraG) * (0.95f + 0.1f * a.r01());
        // Agresividad: rasgo individual (ESTIMADO), algo mayor en los machos.
        a.agresividad = (std::max)(0.0f, (std::min)(1.0f, (a.macho ? 0.6f : 0.4f) + (a.r01() - 0.5f) * 0.4f));
        a.nacido = nacido;
        a.azucar = 0.5f + 0.2f * a.r01();
        a.grasa = 0.4f + 0.2f * a.r01();
        a.proteina = 0.6f + 0.2f * a.r01();
        a.calidad = 0.7f;
        a.temporada = (int16_t)anoDeJuego();
        if (E.migratoria) asignarSalida(a, E);
        return a;
    }
    // Migratorias: el dia de salida de cada uno. Los machos primero (protandria,
    // MEDIDO en la llegada de primavera; aplicada a la salida: INFERIDO).
    static void asignarSalida(Ave& a, const Especie& E) {
        const float span = (float)diasHasta((float)E.salidaIni, (float)E.salidaFin);
        const float u = a.macho ? a.r01() * 0.6f : 0.4f + a.r01() * 0.6f;
        a.salida = std::fmod((double)E.salidaIni + u * span, 365.0);
        a.llegada = -1;
    }
    bool debeIrse(Ave& a, const Especie& E) {
        if (diaDelAno < 0 || !E.migratoria) return false;
        if (a.salida < 0) asignarSalida(a, E);
        return diasHasta((float)a.salida, diaDelAno) < diasHasta((float)a.salida, (float)E.llegadaIni);
    }
    bool puedeVolver(const Ave& a, const Especie& E) const {
        if (diaDelAno < 0) return true;
        return diasHasta((float)a.llegada, diaDelAno) < diasHasta((float)a.llegada, (float)E.salidaIni);
    }
    bool hembraApta(const Ave& a, const Especie& E) const {
        return a.vivo && !a.macho && E.anidaEnMexico && temporadaDeNido(E, diaDelAno) && esAdulto(a, E, dias) &&
               a.nido == 0 && a.madre == 0 && a.sinTerritorio <= 0 && a.intentos < E.vida.intentosPorTemporada &&
               a.proteina >= 0.5f && !a.migrando;
    }
    // Lo que vale en una pelea (RHP, 21_ IA): masa x agresividad x energia, y
    // la dominancia de la especie contra OTRAS (el berilo domina: MEDIDO).
    static float rhp(const Ave& a, const Especie& E, bool otraEspecie) {
        float r = a.masa * (0.5f + a.agresividad) * (0.6f + 0.4f * (std::min)(1.0f, reserva(a)));
        if (otraEspecie) r *= E.vida.dominancia;
        return r;
    }
    float riquezaTerritorio(const Ave& a) const {
        float s = 0;
        for (int i = 0; i < a.nMemoria; ++i) s += a.memoria[i].calidad;
        return s;
    }

    static double duracionEtapa(const ParamVida& V, EtapaNido e, float u) {
        switch (e) {
            case N_CONSTRUYENDO: return diasDeJuego(V.construccionDias);
            case N_PUESTA:       return diasDeJuego(V.puestaDias);
            case N_INCUBACION:   return diasDeJuego(V.incubacionDias);
            case N_POLLOS:       return diasDeJuego(V.polloMinDias + u * (V.polloMaxDias - V.polloMinDias));
            default:             return diasDeJuego(Vida::FIN_NIDO_VACIO_DIAS * FACTOR_DEMOGRAFICO);
        }
    }

    // ---- muerte y cadaveres ----
    void morir(Ave& a, Causa c) {
        if (!a.vivo) return;
        a.vivo = false; a.causa = (uint8_t)c;
        ++muertes[c];
    }
    float vidaCadaver() {
        const float v = expo(azar01(), 1.0f);    // dias de juego, media 1 (DERIVADO)
        return (std::max)(0.5f, (std::min)(3.0f, v));
    }
    void meterCadaver(const Cadaver& c) {
        if ((int)cadaveres.size() >= MAX_CADAVERES) cadaveres.erase(cadaveres.begin());
        cadaveres.push_back(c);
    }
    void hacerCadaver(const Ave& a) {
        Cadaver c;
        c.x = a.x; c.y = a.y; c.z = a.z; c.yaw = a.yaw;
        c.especie = a.especie; c.macho = a.macho;
        c.joven = edadReal(a, dias) < especieDe(a.especie).vida.madurezDias;
        c.muerto = dias; c.vida = vidaCadaver();
        meterCadaver(c);
    }
    void actualizarCadaveres(float dt, const IMundo& m) {
        for (size_t i = 0; i < cadaveres.size();) {
            Cadaver& c = cadaveres[i];
            if (dias - c.muerto > c.vida) { cadaveres.erase(cadaveres.begin() + (long)i); continue; }
            if (!c.enSuelo && m.cargado((int)std::floor(c.x), (int)std::floor(c.z))) {
                c.vy -= 16.0f * dt;                  // 9,8 m/s2 en bloques de 0,6 m
                const float ny = c.y + c.vy * dt;
                const int by = (int)std::floor(ny);
                if (solido(m.bloque((int)std::floor(c.x), by, (int)std::floor(c.z))) || ny < -64.0f) {
                    c.y = (float)by + 1.0f; c.vy = 0; c.enSuelo = true;
                } else c.y = ny;
            }
            ++i;
        }
    }
    // Quita un ave de `aves` arreglando los indices de rival.
    void quitarDeAves(size_t i) {
        const int ult = (int)aves.size() - 1;
        for (Ave& o : aves) {
            if (o.rival == (int)i) {
                o.rival = -1;
                if (o.estado == PERSECUCION || o.estado == CORTEJO) irAPercha(o, 8.0f);
            } else if (o.rival == ult) o.rival = (int)i;
        }
        if ((int)i != ult) aves[i] = aves[(size_t)ult];
        aves.pop_back();
    }
    void retirarMuertosDeCerca() {
        for (size_t i = 0; i < aves.size();) {
            if (!aves[i].vivo) { hacerCadaver(aves[i]); quitarDeAves(i); } else ++i;
        }
    }

    // ---- celdas ----
    Celda* celdaEn(float x, float z) {
        auto it = celdas.find(claveCelda(celdaDe(x), celdaDe(z)));
        return it == celdas.end() ? nullptr : &it->second;
    }
    // Pone la percha del ave junto a un sitio (flor) de la celda.
    void colocarEnCelda(Ave& a, const Celda& c, const IMundo& m) {
        const Especie& E = especieDe(a.especie);
        a.nMemoria = 0;
        if (c.nSitios == 0) {
            a.percheX = c.cx * CELDA + CELDA * 0.5f; a.percheZ = c.cz * CELDA + CELDA * 0.5f; a.percheY = 80.0f;
            a.perchaProvisional = true;
        } else {
            const int k = (int)(semilla() % c.nSitios);
            const int fx = c.sitio[k][0] + (int)(semilla() % 7u) - 3, fy = c.sitio[k][1], fz = c.sitio[k][2] + (int)(semilla() % 7u) - 3;
            if (m.cargado(fx, fz)) {
                const int s = m.sueloEn(fx, fz);
                elegirPercha(m, a, fx, fz, s > 0 ? s : fy - 1, E);
                a.perchaProvisional = false;
                const BlockType b = m.bloque(c.sitio[k][0], fy, c.sitio[k][2]);
                if (daNectar(b)) { a.memoria[0] = { c.sitio[k][0], fy, c.sitio[k][2], calidadPara(E, b), -1e9, Vida::periodoRecarga(b) }; a.nMemoria = 1; }
            } else {
                a.percheX = fx + 0.5f; a.percheY = fy + 1.6f; a.percheZ = fz + 0.5f;
                a.perchaProvisional = true;
            }
        }
        a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
        a.tx = a.x; a.ty = a.y; a.tz = a.z;
        a.calidad = (std::min)(1.0f, 0.5f + 0.125f * c.capacidad);
        a.sinTerritorio = 0;
    }
    bool buscarVacante(Ave& a, const IMundo& m, int radio) {
        const int cx0 = celdaDe(a.percheX), cz0 = celdaDe(a.percheZ);
        Celda* mejor = nullptr; float mejorD = 1e9f;
        for (int dz = -radio; dz <= radio; ++dz)
            for (int dx = -radio; dx <= radio; ++dx) {
                auto it = celdas.find(claveCelda(cx0 + dx, cz0 + dz));
                if (it == celdas.end()) continue;
                Celda& c = it->second;
                if (c.capacidad <= c.ocupantes || !habitatAdmite(especieDe(a.especie), c.bioma)) continue;
                const float d = (float)(dx * dx + dz * dz) + azar01() * 0.5f;
                if (d < mejorD) { mejorD = d; mejor = &c; }
            }
        if (!mejor) return false;
        colocarEnCelda(a, *mejor, m);
        ++mejor->ocupantes;
        return true;
    }
    void recontar() {
        for (auto& kv : celdas) kv.second.ocupantes = 0;
        machos_.clear();
        indice_.clear();
        auto contar = [&](std::vector<Ave>& v) {
            for (Ave& a : v) {
                if (!a.vivo) continue;
                indice_[a.ident] = &a;
                if (a.sinTerritorio > 0 || a.madre) continue;
                const int64_t k = claveCelda(celdaDe(a.percheX), celdaDe(a.percheZ));
                auto it = celdas.find(k);
                if (it != celdas.end()) ++it->second.ocupantes;
                if (a.macho && esAdulto(a, especieDe(a.especie), dias)) machos_[k] |= 1u << (a.especie & 31);
            }
        };
        contar(aves);
        contar(lejos);
    }
    bool hayMachoCerca(const Ave& a) const {
        const int cx = celdaDe(a.percheX), cz = celdaDe(a.percheZ);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                auto it = machos_.find(claveCelda(cx + dx, cz + dz));
                if (it != machos_.end() && (it->second & (1u << (a.especie & 31)))) return true;
            }
        return false;
    }

    // ⭐ LA SIEMBRA: la primera vez que el jugador anda cerca de una celda, se
    // cuentan sus flores (96 columnas) y se pone la poblacion que cabe.
    void sembrarCerca(const IMundo& m, float hora, const Jugador& j) {
        const int pcx = celdaDe(j.x), pcz = celdaDe(j.z);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if (celdas.count(claveCelda(pcx + dx, pcz + dz))) continue;
                if (sembrarCelda(m, pcx + dx, pcz + dz, hora)) return;   // una por paso lento
            }
    }
    bool sembrarCelda(const IMundo& m, int cx, int cz, float hora) {
        Celda c; c.cx = cx; c.cz = cz;
        int cargadas = 0, flores = 0;
        const int N = 96;
        for (int k = 0; k < N; ++k) {
            const int x = cx * (int)CELDA + (int)(semilla() % (uint32_t)CELDA);
            const int z = cz * (int)CELDA + (int)(semilla() % (uint32_t)CELDA);
            if (!m.cargado(x, z)) continue;
            ++cargadas;
            const int s = m.sueloEn(x, z);
            if (s <= 0) continue;
            for (int y = s + 1; y <= s + 3; ++y)
                if (daNectar(m.bloque(x, y, z))) {
                    ++flores;
                    if (c.nSitios < 6) { c.sitio[c.nSitios][0] = x; c.sitio[c.nSitios][1] = y; c.sitio[c.nSitios][2] = z; ++c.nSitios; }
                    break;
                }
        }
        if (cargadas < N * 3 / 4) return false;            // aun no: se siembra cuando cargue
        c.bioma = (int16_t)m.bioma(cx * (int)CELDA + (int)CELDA / 2, cz * (int)CELDA + (int)CELDA / 2);
        const float estimadas = (float)flores / (float)cargadas * CELDA * CELDA;
        float cap = (std::min)(Vida::CAPACIDAD_MAX_CELDA, estimadas / Vida::FLORES_POR_TERRITORIO) * densidadBioma(c.bioma);
        if (flores == 0) cap = 0;                          // regla dura: sin flor no hay colibri
        c.capacidad = (uint8_t)std::floor(cap + azar01());
        if (c.capacidad > 0 && sortearEspecie(c.bioma, false) < 0) c.capacidad = 0;
        celdas[claveCelda(cx, cz)] = c;
        const Celda& cc = celdas[claveCelda(cx, cz)];
        for (int i = 0; i < cc.capacidad; ++i) {
            const int esp = sortearEspecie(cc.bioma, false);
            if (esp < 0) break;
            const Especie& E = especieDe(esp);
            Ave a = nuevoIndividuo(esp, -1, 0);
            a.nacido = nacidoAdulto(esp, a.macho ? 1 : 0);
            colocarEnCelda(a, cc, m);
            if (!horaActiva(hora)) { a.dormido = true; a.grasa = 0.6f; }
            if (E.migratoria && presencia(E, diaDelAno) < 0.5f) {
                // Esta en Norteamerica: vuelve a esta celda en su temporada.
                a.llegada = std::fmod((double)E.llegadaIni + a.r01() * diasHasta((float)E.llegadaIni, (float)E.llegadaFin), 365.0);
                fuera.push_back(a);
            } else lejos.push_back(a);
        }
        return true;
    }
    void inmigrar(double dD, const IMundo& m) {
        for (auto& kv : celdas) {
            Celda& c = kv.second;
            if (c.capacidad <= c.ocupantes) continue;
            const int vac = c.capacidad - c.ocupantes;
            const double p = 1.0 - std::exp(-(double)vac * dD / Vida::T_INMIGRACION_DIAS);
            if (azar01() >= (float)p) continue;
            const int esp = sortearEspecie(c.bioma, true);
            if (esp < 0) continue;
            // Los que llegan suelen ser jovenes dispersandose (INFERIDO).
            const Especie& E = especieDe(esp);
            Ave a = nuevoIndividuo(esp, -1, dias - diasDeJuego(E.vida.madurezDias * (0.6 + 0.8 * azar01())));
            colocarEnCelda(a, c, m);
            ++c.ocupantes;
            nuevos_.push_back(a);
            ++inmigrantes;
        }
    }
    // Tope de memoria: si la poblacion pasa de MAX_POBLACION, se olvidan las
    // celdas mas lejanas del jugador (se re-siembran si vuelve).
    void olvidarLejanas(const Jugador& j) {
        int vueltas = 0;
        while (poblacion() > (size_t)(MAX_POBLACION * 9 / 10) && !celdas.empty() && vueltas++ < 64) {
            int64_t peor = 0; float peorD = -1;
            for (auto& kv : celdas) {
                const float dx = (kv.second.cx + 0.5f) * CELDA - j.x, dz = (kv.second.cz + 0.5f) * CELDA - j.z;
                const float d = dx * dx + dz * dz;
                if (d > peorD) { peorD = d; peor = kv.first; }
            }
            for (size_t i = 0; i < lejos.size();) {
                if (!lejos[i].aMano && claveCelda(celdaDe(lejos[i].percheX), celdaDe(lejos[i].percheZ)) == peor) { lejos[i] = lejos.back(); lejos.pop_back(); }
                else ++i;
            }
            celdas.erase(peor);
        }
    }

    // ---- detalle <-> lejos ----
    static float dist2(const Ave& a, const Jugador& j) { const float dx = a.x - j.x, dz = a.z - j.z; return dx * dx + dz * dz; }
    static void posarParaResumen(Ave& a) {
        if (estadoDeVuelo(a.estado)) {
            a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
            cambiar(a, PERCHADO, 3.0f);
        }
        a.vx = a.vy = a.vz = 0;
        a.rival = -1; a.florObjetivo = -1; a.destino = D_PERCHA; a.tramosCaza = 0;
        a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
    }
    void repartir(const IMundo& m, float hora, const Jugador& j) {
        const float rSal = RADIO_DETALLE + 8.0f;
        for (size_t i = 0; i < aves.size();) {
            Ave& a = aves[i];
            const float d2 = dist2(a, j);
            if (a.migrando && d2 > RADIO_DETALLE * RADIO_DETALLE) {
                irseFuera(a); posarParaResumen(a); fuera.push_back(a); quitarDeAves(i); continue;
            }
            if (d2 > rSal * rSal || !m.cargado((int)std::floor(a.x), (int)std::floor(a.z))) {
                if (a.nMemoria > 0) a.calidad = (std::min)(1.0f, riquezaTerritorio(a) / 4.0f);
                posarParaResumen(a); lejos.push_back(a); quitarDeAves(i); continue;
            }
            ++i;
        }
        // Los puestos a mano que estan cerca suben TODOS (sin tope).
        for (size_t k = 0; k < lejos.size();) {
            const Ave& a = lejos[k];
            const float dx = a.percheX - j.x, dz = a.percheZ - j.z;
            if (a.aMano && a.vivo && dx * dx + dz * dz < RADIO_DETALLE * RADIO_DETALLE &&
                m.cargado((int)std::floor(a.percheX), (int)std::floor(a.percheZ))) {
                Ave b = a; lejos[k] = lejos.back(); lejos.pop_back(); subirADetalle(b, m, hora);
            } else ++k;
        }
        // Los naturales: los mas cercanos, hasta MAX_VIVOS en detalle.
        for (int vuelta = 0; vuelta < MAX_VIVOS; ++vuelta) {
            int mejor = -1; float mejorD = RADIO_DETALLE * RADIO_DETALLE;
            for (size_t k = 0; k < lejos.size(); ++k) {
                const Ave& a = lejos[k];
                if (!a.vivo || a.aMano) continue;
                const float dx = a.percheX - j.x, dz = a.percheZ - j.z, d = dx * dx + dz * dz;
                if (d < mejorD && m.cargado((int)std::floor(a.percheX), (int)std::floor(a.percheZ))) { mejorD = d; mejor = (int)k; }
            }
            if (mejor < 0) break;
            if ((int)aves.size() >= MAX_VIVOS) {
                // Lleno: cambia por el mas lejano si el nuevo esta bastante mas cerca.
                // (Nunca un puesto a mano: esos se quedan.)
                size_t peor = 0; float peorD = -1;
                for (size_t i = 0; i < aves.size(); ++i) { if (aves[i].aMano) continue; const float d = dist2(aves[i], j); if (d > peorD) { peorD = d; peor = i; } }
                if (peorD < 0 || std::sqrt(mejorD) + 8.0f >= std::sqrt(peorD)) break;
                Ave& p = aves[peor];
                posarParaResumen(p); lejos.push_back(p); quitarDeAves(peor);
            }
            Ave a = lejos[(size_t)mejor];
            lejos[(size_t)mejor] = lejos.back(); lejos.pop_back();
            subirADetalle(a, m, hora);
        }
    }
    void subirADetalle(Ave a, const IMundo& m, float hora) {
        const Especie& E = especieDe(a.especie);
        if (a.perchaProvisional) {
            const int fx = (int)std::floor(a.percheX), fz = (int)std::floor(a.percheZ);
            const int s = m.sueloEn(fx, fz);
            if (s > 0) { elegirPercha(m, a, fx, fz, s, E); a.perchaProvisional = false; }
        }
        a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
        a.tx = a.x; a.ty = a.y; a.tz = a.z;
        a.vx = a.vy = a.vz = 0;
        a.rival = -1; a.florObjetivo = -1; a.destino = D_PERCHA;
        const Nido* n = a.nido ? nidoPorId(a.nido) : nullptr;
        const bool criando = n && n->etapa >= N_PUESTA && n->etapa <= N_POLLOS;
        if (a.estado != TORPOR) {
            if (criando) cambiar(a, INCUBANDO, 5.0f + a.r01() * 15.0f);
            else cambiar(a, PERCHADO, 2.0f + a.r01() * 6.0f);
        }
        if (!horaActiva(hora)) a.dormido = true;
        a.anim.iniciada = false;
        aves.push_back(a);
    }
    void irseFuera(Ave& a) {
        const Especie& E = especieDe(a.especie);
        a.migrando = false;
        a.llegada = std::fmod((double)E.llegadaIni + a.r01() * diasHasta((float)E.llegadaIni, (float)E.llegadaFin), 365.0);
        ++idas;
    }

    // ---- el paso lento ----
    void pasoLento(float paso, const IMundo& m, float hora, const Jugador& j) {
        const double dD = paso / SEG_DIA;
        const int ano = anoDeJuego();
        recontar();
        for (Ave& a : lejos) vivirLejos(a, paso, dD, hora);
        for (Ave& a : aves) cicloDeVida(a, dD, m, hora, ano, true);
        for (Ave& a : lejos) cicloDeVida(a, dD, m, hora, ano, false);
        avanzarNidos(dD, hora);
        migrar(dD, m);
        if (siembra) { sembrarCerca(m, hora, j); inmigrar(dD, m); }
        for (Ave& a : nuevos_) lejos.push_back(a);
        nuevos_.clear();
        // Los muertos de lejos: cadaver solo si caen cerca (si no, nadie lo veria).
        for (size_t i = 0; i < lejos.size();) {
            if (!lejos[i].vivo) {
                Ave& a = lejos[i];
                a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
                if (dist2(a, j) < 128.0f * 128.0f) hacerCadaver(a);
                lejos[i] = lejos.back(); lejos.pop_back();
            } else ++i;
        }
        if (poblacion() > (size_t)MAX_POBLACION) olvidarLejanas(j);
        if (vaciada_.size() > 2048) {
            for (auto it = vaciada_.begin(); it != vaciada_.end();) { if (reloj - it->second > 120.0) it = vaciada_.erase(it); else ++it; }
        }
    }
    bool muereDeFondo(Ave& a, const Especie& E, double dD) {
        // Mortalidad de fondo MEDIDA (supervivencia anual): depredacion y
        // accidentes, que en el juego no se ven. Solo fuera de la vista.
        float h = riesgoDiario(E, a.macho);
        Causa c = C_FONDO;
        if (a.sinTerritorio > 5.0f) {
            h *= Vida::RIESGO_FLOTANTE;
            if (azar01() < 2.0f / 3.0f) c = C_SIN_TERRITORIO;
        }
        if (azar01() < 1.0f - (float)std::exp(-h * dD)) { morir(a, c); return true; }
        if (edadReal(a, dias) > E.vida.longevidadMaxAnos * 365.0f) { morir(a, C_VEJEZ); return true; }
        return false;
    }
    void vivirLejos(Ave& a, float paso, double dD, float hora) {
        if (!a.vivo) return;
        const Especie& E = especieDe(a.especie);
        if (muereDeFondo(a, E, dD)) return;
        const Nido* n = a.nido ? nidoPorId(a.nido) : nullptr;
        const bool criando = n && n->etapa >= N_PUESTA && n->etapa <= N_POLLOS;
        if (!horaActiva(hora)) {
            if (a.estado != TORPOR) a.estado = criando ? INCUBANDO : PERCHADO;
            regimenNoche(a, paso, hora, criando);
        } else {
            if (a.estado == TORPOR) despertarDeDia(a, paso);
            else { a.dormido = false; a.estado = PERCHADO; }
            // El dia, resumido: lo que rinde su territorio.
            const float q = a.madre ? 1.0f : (a.sinTerritorio > 0 ? 0.3f : a.calidad);
            if (q >= 0.15f) {
                const float k = (std::min)(1.0f, paso / 60.0f);
                a.azucar += (0.6f - a.azucar) * k;
                const float gObj = (hora > HORA_ULTIMA_COMIDA - Vida::HORAS_ENGORDE ? Vida::GRASA_OCASO : Vida::GRASA_DIA) * (std::min)(1.0f, q / 0.5f);
                if (a.grasa < gObj) a.grasa += (gObj - a.grasa) * k;
                a.proteina += (0.8f - a.proteina) * (std::min)(1.0f, paso / 300.0f);
            } else {
                gastar(a, Vida::BASE * 3.0f * paso);   // buscando flores
                a.calidad = 0;
            }
        }
        if (reserva(a) <= 0.0f) morir(a, (!horaActiva(hora) && temperatura < 8.0f) ? C_FRIO : C_INANICION);
    }
    void cicloDeVida(Ave& a, double dD, const IMundo& m, float hora, int ano, bool detalle) {
        if (!a.vivo) return;
        const Especie& E = especieDe(a.especie);
        if (a.temporada != ano) { a.temporada = (int16_t)ano; a.intentos = 0; }
        a.proteina = (std::max)(0.0f, a.proteina - 0.5f * (float)dD);   // ESTIMADO: la repone cazando
        // Volanton: deja de depender y se dispersa a una vacante.
        if (a.madre && dias >= a.independiente) {
            a.madre = 0;
            if (!buscarVacante(a, m, 3)) a.sinTerritorio = 1e-4f;
        } else if (a.sinTerritorio > 0) {
            a.sinTerritorio += (float)dD;
            if (azar01() < (float)dD * 4.0f && buscarVacante(a, m, 2)) a.sinTerritorio = 0;
        } else if (!detalle && a.calidad < 0.15f && azar01() < 0.05f) {
            buscarVacante(a, m, 2);
        }
        if (!horaActiva(hora)) return;
        // Copula: de cerca la provoca el cortejo; de lejos (o sin macho a la
        // vista), si hay un macho adulto de su especie en las celdas vecinas:
        // ~1 al dia (ESTIMADO).
        if (hembraApta(a, E) && !a.fecundada && hayMachoCerca(a) && azar01() < 1.0f - (float)std::exp(-dD))
            a.fecundada = true;
        if (a.fecundada && a.nido == 0 && hembraApta(a, E) && (int)nidos.size() < MAX_NIDOS) empezarNido(a, m, detalle);
    }

    // ---- el nido ----
    bool empezarNido(Ave& a, const IMundo& m, bool detalle) {
        const Especie& E = especieDe(a.especie);
        float nx = a.percheX, ny = a.percheY - E.alturaPercha, nz = a.percheZ;
        const bool hayMundo = m.cargado((int)std::floor(a.percheX), (int)std::floor(a.percheZ));
        if (hayMundo) {
            if (!m.sitioNidoCerca(a.percheX, a.percheY, a.percheZ, E.vida.alturaNidoM / LADO_BLOQUE_M, a.azar, nx, ny, nz)) {
                // Sin rama adecuada: en su posadero, si tiene donde apoyarse.
                if (!solido(m.bloque((int)std::floor(nx), (int)std::floor(ny - 0.5f), (int)std::floor(nz)))) return false;
            }
        } else if (detalle) return false;
        Nido n;
        n.id = siguienteNido++;
        n.x = nx; n.y = ny; n.z = nz;
        n.especie = a.especie; n.madre = a.ident;
        n.etapa = N_CONSTRUYENDO; n.tEtapa = dias;
        n.durEtapa = duracionEtapa(E.vida, N_CONSTRUYENDO, 0);
        n.giro = a.r01() * 6.283f;
        n.tVisita = reloj;
        n.percha0[0] = a.percheX; n.percha0[1] = a.percheY; n.percha0[2] = a.percheZ;
        nidos.push_back(n);
        a.nido = n.id; a.fecundada = false; ++a.intentos;
        a.percheX = nx; a.percheY = ny + E.alturaPercha; a.percheZ = nz;
        return true;
    }
    void soltarNido(Nido& n, Ave* ma, bool exito) {
        n.etapa = N_VACIO; n.huevos = 0; n.pollos = 0; n.tEtapa = dias;
        n.durEtapa = duracionEtapa(especieDe(n.especie).vida, N_VACIO, 0);
        n.fracasado = !exito;
        if (exito) ++nidosExitosos; else ++nidosFracasados;
        if (ma && ma->nido == n.id) {
            ma->nido = 0;
            ma->percheX = n.percha0[0]; ma->percheY = n.percha0[1]; ma->percheZ = n.percha0[2];
        }
    }
    void avanzarNidos(double dD, float hora) {
        for (size_t i = 0; i < nidos.size();) {
            Nido& n = nidos[i];
            if (n.etapa == N_VACIO) {
                if (dias - n.tEtapa > n.durEtapa) { nidos.erase(nidos.begin() + (long)i); continue; }
                ++i; continue;
            }
            auto it = indice_.find(n.madre);
            Ave* ma = it == indice_.end() ? nullptr : it->second;
            if (!ma || !ma->vivo || ma->nido != n.id) { soltarNido(n, ma && ma->vivo ? ma : nullptr, false); ++i; continue; }   // abandono: la madre murio
            const Especie& E = especieDe(n.especie);
            const ParamVida& V = E.vida;
            const bool deCerca = ma >= aves.data() && ma < aves.data() + aves.size();
            if (!deCerca) n.tVisita = reloj;
            const bool activo = n.etapa >= N_PUESTA;
            if (activo) {
                // Abandono: sin atenderlo un cuarto de dia (ESTIMADO).
                if (reloj - n.tVisita > 360.0) n.sinMadre += (float)dD; else n.sinMadre = 0;
                if (n.sinMadre > 0.25f) { soltarNido(n, ma, false); ++i; continue; }
                // Fallo diario constante (depredacion: chara, serpiente; en el
                // juego no hay): exito por intento ~26 % (MEDIDO).
                const double expo = V.puestaDias + V.incubacionDias + 0.5 * (V.polloMinDias + V.polloMaxDias);
                const double pDia = 1.0 - std::pow((double)V.exitoNido, FACTOR_DEMOGRAFICO / expo);
                if (azar01() < (float)(1.0 - std::pow(1.0 - pDia, dD))) { soltarNido(n, ma, false); ++i; continue; }
                // Frio: la madre en torpor profundo deja enfriar huevos y pollos
                // (MEDIDO que las que crian lo evitan; el riesgo, ESTIMADO).
                if (!horaActiva(hora) && ma->estado == TORPOR && ma->torpor == 2 && temperatura < 10.0f &&
                    azar01() < (float)dD * 2.0f) { soltarNido(n, ma, false); ++i; continue; }
            }
            if (dias - n.tEtapa >= n.durEtapa) {
                n.tEtapa = dias;
                switch (n.etapa) {
                case N_CONSTRUYENDO:
                    n.etapa = N_PUESTA; n.huevos = 1; n.durEtapa = duracionEtapa(V, N_PUESTA, 0);
                    ma->proteina = (std::max)(0.0f, ma->proteina - 0.15f);
                    break;
                case N_PUESTA:
                    n.etapa = N_INCUBACION; n.huevos = (uint8_t)V.huevos; n.durEtapa = duracionEtapa(V, N_INCUBACION, 0);
                    ma->proteina = (std::max)(0.0f, ma->proteina - 0.15f);
                    break;
                case N_INCUBACION:
                    n.etapa = N_POLLOS; n.pollos = n.huevos; n.huevos = 0; n.durEtapa = duracionEtapa(V, N_POLLOS, azar01());
                    break;
                case N_POLLOS:
                    volar(n, *ma);
                    break;
                default: break;
                }
            }
            ++i;
        }
    }
    // Salen los volantones: individuos nuevos, especie de la madre, sexo al azar.
    void volar(Nido& n, Ave& ma) {
        const Especie& E = especieDe(n.especie);
        for (int k = 0; k < n.pollos; ++k) {
            Ave c = nuevoIndividuo(n.especie, -1, dias - n.durEtapa);
            c.percheX = n.x + (k == 0 ? -0.35f : 0.35f); c.percheY = n.y + E.alturaPercha; c.percheZ = n.z;
            c.x = c.percheX; c.y = c.percheY; c.z = c.percheZ;
            c.tx = c.x; c.ty = c.y; c.tz = c.z;
            c.madre = ma.ident;
            c.independiente = dias + diasDeJuego(E.vida.dependenciaMinDias + c.r01() * (E.vida.dependenciaMaxDias - E.vida.dependenciaMinDias));
            c.azucar = 0.6f; c.grasa = 0.4f; c.calidad = 1.0f;
            c.masa *= 0.9f;
            c.perchaProvisional = false;
            nuevos_.push_back(c);
            ++volantones;
        }
        soltarNido(n, &ma, true);
    }

    // ---- la migracion ----
    void migrar(double dD, const IMundo& m) {
        for (size_t i = 0; i < lejos.size();) {
            Ave& a = lejos[i];
            const Especie& E = especieDe(a.especie);
            if (a.vivo && E.migratoria && debeIrse(a, E)) {
                irseFuera(a); fuera.push_back(a);
                lejos[i] = lejos.back(); lejos.pop_back(); continue;
            }
            ++i;
        }
        for (size_t i = 0; i < fuera.size();) {
            Ave& a = fuera[i];
            const Especie& E = especieDe(a.especie);
            // Lejos tambien mueren (la supervivencia anual medida lo incluye todo).
            if (muereDeFondo(a, E, dD)) { fuera[i] = fuera.back(); fuera.pop_back(); continue; }
            if (puedeVolver(a, E)) {
                bool ok = false;
                // Fiel a su sitio de invernada (MEDIDO en el garganta rubi).
                Celda* c = celdaEn(a.percheX, a.percheZ);
                if (c && c->capacidad > c->ocupantes && a.r01() < E.vida.fidelidadInvernal) {
                    ++c->ocupantes; ok = true;
                    a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
                }
                if (!ok && azar01() < 0.05f) ok = buscarVacante(a, m, 3);
                if (ok) {
                    asignarSalida(a, E);
                    a.estado = PERCHADO; a.dormido = false;
                    lejos.push_back(a); ++regresos;
                    fuera[i] = fuera.back(); fuera.pop_back(); continue;
                }
                // Sin sitio en un mes: inverna en otra parte (sale del mundo simulado).
                if (diaDelAno >= 0 && diasHasta((float)a.llegada, diaDelAno) > 30.0f) { fuera[i] = fuera.back(); fuera.pop_back(); continue; }
            }
            ++i;
        }
    }

    // ---- la energia de detalle y la noche ----
    void engordar(Ave& a, float dt, float hora) {
        const float gObj = hora > HORA_ULTIMA_COMIDA - Vida::HORAS_ENGORDE ? Vida::GRASA_OCASO : Vida::GRASA_DIA;
        if (a.azucar > 0.8f && a.grasa < gObj) {
            const float pasa = (a.azucar - 0.8f) * 0.2f * dt;
            a.azucar -= pasa; a.grasa += pasa * Vida::GRASA_POR_AZUCAR;
        }
    }
    float horaDeDespertar(const Ave& a) const {
        // Los que van justos despiertan al alba o despues (MEDIDO); +-15 min de cada uno.
        if (reserva(a) < 0.15f) return 0.2f;
        return Vida::HORAS_DESPERTAR + 0.25f * (a.fase / 6.283f - 0.5f);
    }
    // ⭐ LA NOCHE (21_ IA, "espectro_torpor"): normotermico mientras le alcanza;
    // cuando la reserva baja de su punto (adipostato, mas alto con frio) entra
    // en torpor: ~55 min de transicion y profundo (o superficial si va justo o
    // queda poca noche). Nunca entra pasado el 75 % de la noche. ~1 h antes del
    // alba se recalienta (25 min el profundo, 5 el superficial) y paga el pulso.
    void regimenNoche(Ave& a, float dt, float hora, bool enNido) {
        const Especie& E = especieDe(a.especie);
        const float fT = Vida::factorFrio(temperatura);
        const float aisl = enNido ? Vida::AISLAMIENTO_NIDO : 1.0f;
        const float hh = horasHastaAlba(hora);
        const float normo = fT * aisl;
        float coste = normo;
        if (a.estado == TORPOR) {
            if (a.recalentar > 0) {
                a.recalentar -= dt;
                if (a.recalentar <= 0) {
                    a.recalentar = 0; a.torpor = 0; a.entrandoTorpor = 0; a.dormido = true;
                    a.estado = enNido ? INCUBANDO : PERCHADO; a.tEstado = 0; a.duracion = 3.0f;
                }
            } else if (hh <= horaDeDespertar(a)) {
                gastar(a, a.torpor == 2 ? Vida::PULSO_PROFUNDO : Vida::PULSO_SUPERFICIAL);
                a.recalentar = a.torpor == 2 ? Vida::RECALENTAR_PROFUNDO_S : Vida::RECALENTAR_SUPERFICIAL_S;
            } else {
                a.entrandoTorpor += dt;
                const float cT = a.torpor == 2 ? Vida::costeTorporProfundo(temperatura) : Vida::COSTE_TORPOR_SUPERFICIAL;
                const float u = (std::min)(1.0f, a.entrandoTorpor / Vida::TRANSICION_S);
                coste = normo + (cT - normo) * u;
            }
        } else {
            a.dormido = true;
            const float P = (enNido ? E.vida.puntoTorporIncubando : E.vida.puntoTorpor) * fT;
            // Torpor de EMERGENCIA: casi sin reserva entra a cualquier hora (superficial). ESTIMADO.
            if (reserva(a) < Vida::RESERVA_EMERGENCIA && hh > horaDeDespertar(a)) {
                a.torpor = 1; a.estado = TORPOR; a.tEstado = 0; a.duracion = 1e9f; a.entrandoTorpor = 0; a.recalentar = 0;
            } else if ((reserva(a) < P && fraccionDeNoche(hora) < Vida::NOCHE_SIN_TORPOR_NUEVO && hh > horaDeDespertar(a) + 0.5f) ||
                       // Incubando: aguanta normotermica (abriga los huevos) mientras le alcance
                       // para llegar al alba; si no, torpor ya (ESTIMADO: adipostato anticipado).
                       (enNido && reserva(a) < normo * hh / 6.0f + 0.1f && hh > horaDeDespertar(a) + 0.5f)) {
                a.torpor = (reserva(a) > Vida::RESERVA_PARA_PROFUNDO && hh > 2.5f) ? 2 : 1;
                a.estado = TORPOR; a.tEstado = 0; a.duracion = 1e9f;
                a.entrandoTorpor = 0; a.recalentar = 0;
            }
        }
        gastar(a, Vida::BASE * coste * dt);
    }
    // En torpor de dia (forzado o rezagado): se recalienta y sale.
    void despertarDeDia(Ave& a, float dt) {
        if (a.recalentar <= 0) {
            a.recalentar = a.torpor == 2 ? Vida::RECALENTAR_PROFUNDO_S : (a.torpor == 1 ? Vida::RECALENTAR_SUPERFICIAL_S : 4.0f);
            if (a.torpor) gastar(a, a.torpor == 2 ? Vida::PULSO_PROFUNDO : Vida::PULSO_SUPERFICIAL);
        }
        a.recalentar -= dt;
        gastar(a, Vida::BASE * dt);
        if (a.recalentar <= 0) {
            a.recalentar = 0; a.torpor = 0; a.entrandoTorpor = 0; a.dormido = false;
            cambiar(a, PERCHADO, 3.0f);
        }
    }

    // Su posadero: lo da el mundo (IMundo::perchaCerca: hoy, lo alto de una
    // hoja de arbol o arbusto; manana, puntos de rama). Si no hay nada, a metro
    // y medio sobre el suelo.
    static void elegirPercha(const IMundo& m, Ave& a, int fx, int fz, int suelo, const Especie& E) {
        float px, py, pz;
        if (m.perchaCerca(fx, fz, suelo, a.azar, px, py, pz)) {
            a.percheX = px; a.percheY = py + E.alturaPercha; a.percheZ = pz;
        } else {
            a.percheX = fx + 0.5f; a.percheZ = fz + 0.5f; a.percheY = (float)suelo + 2.6f;
        }
    }

    static void cambiar(Ave& a, Estado e, float dur) { a.estado = e; a.tEstado = 0; a.duracion = dur; }
    static void irAPercha(Ave& a, float dur) {
        a.florObjetivo = -1; a.destino = D_PERCHA; a.rival = -1;
        a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
        cambiar(a, DIRECCIONAL, dur);
    }
    static void huir(Ave& a, float fx, float fy, float fz) {
        const float dx = a.x - fx, dz = a.z - fz;
        (void)fy;
        const float d = std::sqrt(dx * dx + dz * dz) + 1e-3f;
        a.tx = a.x + dx / d * 8.0f; a.ty = a.y + 2.5f; a.tz = a.z + dz / d * 8.0f;
        a.florObjetivo = -1; a.destino = D_PERCHA; a.dormido = false;
        cambiar(a, HUIDA, 1.6f);
    }

    // Recuerda flores cerca de una posicion (sondeo barato: unas columnas).
    void explorar(Ave& a, const IMundo& m, float radio = 20.0f, int columnas = 6) {
        const Especie& E = especieDe(a.especie);
        for (int k = 0; k < columnas; ++k) {
            const int fx = (int)std::floor(a.percheX + (a.r01() - 0.5f) * radio);
            const int fz = (int)std::floor(a.percheZ + (a.r01() - 0.5f) * radio);
            if (!m.cargado(fx, fz)) continue;
            const int s = m.sueloEn(fx, fz);
            for (int y = s + 1; y <= s + 3; ++y) {
                const BlockType b = m.bloque(fx, y, fz);
                if (!daNectar(b)) continue;
                bool ya = false;
                for (int i = 0; i < a.nMemoria; ++i)
                    if (a.memoria[i].x == fx && a.memoria[i].y == y && a.memoria[i].z == fz) ya = true;
                if (ya) break;
                Flor f{ fx, y, fz, calidadPara(E, b), -1e9, Vida::periodoRecarga(b) };
                if (a.nMemoria < MEMORIA_FLORES) a.memoria[a.nMemoria++] = f;
                else a.memoria[(int)(a.r01() * MEMORIA_FLORES) % MEMORIA_FLORES] = f;
                break;
            }
        }
    }
    static int64_t claveFlor(int x, int y, int z) {
        return (int64_t)(((uint64_t)(uint32_t)x * 73856093u) ^ ((uint64_t)(uint32_t)y << 40) ^ ((uint64_t)(uint32_t)z << 20));
    }
    // Cuanto nectar le queda a una flor (0..1): la vacio cualquiera (todos
    // comparten las flores: el que llega tarde encuentra poco).
    float disponible(const IMundo& m, const Flor& f) const {
        auto it = vaciada_.find(claveFlor(f.x, f.y, f.z));
        if (it == vaciada_.end()) return 1.0f;
        const float per = Vida::periodoRecarga(m.bloque(f.x, f.y, f.z));
        return (float)(std::min)(1.0, (reloj - it->second) / per);
    }
    // ⭐ TRAPLINE: al irse de la flor, ajusta la recarga que cree que tiene
    // (media movil de lo que encontro frente al tiempo desde su visita).
    void registrarVisita(Ave& a, int i) {
        if (i < 0 || i >= a.nMemoria) return;
        Flor& f = a.memoria[i];
        const double e = reloj - f.ultimaVisita;
        if (f.ultimaVisita > -1e8 && e > 0) {
            const float obs = a.disp < 0.95f ? (float)e / (std::max)(0.05f, a.disp) : (std::min)(f.periodo, (float)e);
            f.periodo += 0.3f * (obs - f.periodo);
            f.periodo = (std::max)(8.0f, (std::min)(60.0f, f.periodo));
        }
        f.ultimaVisita = reloj;
        vaciada_[claveFlor(f.x, f.y, f.z)] = reloj;
    }

    // La mejor flor: U = recarga * calidad / (1 + coste del vuelo). La recarga,
    // con lo que el ave APRENDIO de esa flor (Flor::periodo).
    int elegirFlor(Ave& a, const IMundo& m, float umbral = 0.15f) {
        int mejor = -1; float mejorU = 0.0f;
        for (int i = 0; i < a.nMemoria; ++i) {
            Flor& f = a.memoria[i];
            if (!daNectar(m.bloque(f.x, f.y, f.z))) { f = a.memoria[--a.nMemoria]; --i; continue; }
            const float recarga = (float)std::fmin(1.0, (reloj - f.ultimaVisita) / (std::max)(1.0f, f.periodo));
            const float dx = f.x + 0.5f - a.x, dy = f.y + 0.5f - a.y, dz = f.z + 0.5f - a.z;
            const float coste = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.08f;
            const float U = recarga * f.calidad / (1.0f + coste);
            if (U > mejorU) { mejorU = U; mejor = i; }
        }
        return mejorU > umbral ? mejor : -1;
    }
    void irAFlor(Ave& a, int f) {
        a.florObjetivo = f; a.destino = D_FLOR;
        const Flor& fl = a.memoria[f];
        a.tx = fl.x + 0.5f - std::sin(a.yaw) * 0.35f;
        a.ty = fl.y + 0.75f;
        a.tz = fl.z + 0.5f - std::cos(a.yaw) * 0.35f;
        cambiar(a, DIRECCIONAL, 12.0f);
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
    void despuesDeLaFlor(Ave& a, const IMundo& m, float hora) {
        const float lleno = hora > HORA_ULTIMA_COMIDA - Vida::HORAS_ENGORDE ? 0.95f : 0.8f;
        const int f = (a.azucar < lleno) ? elegirFlor(a, m) : -1;
        if (f >= 0) {
            a.florObjetivo = f; a.destino = D_FLOR;
            const Flor& fl = a.memoria[f];
            a.tx = fl.x + 0.5f; a.ty = fl.y + 0.75f; a.tz = fl.z + 0.15f;
            cambiar(a, DIRECCIONAL, 10.0f);
        } else irAPercha(a, 10.0f);
    }
    bool cerca(const Ave& a, const Nido* n) const {
        if (!n) return false;
        const float dx = a.x - n->x, dz = a.z - n->z;
        return dx * dx + dz * dz < 0.5f * 0.5f && std::fabs(a.y - n->y) < 1.0f;
    }
    // Un sitio donde banarse: agua de un bloque de hondo (charca, arroyo) con
    // aire encima, a menos de 8 bloques.
    bool buscarAgua(Ave& a, const IMundo& m) {
        for (int k = 0; k < 12; ++k) {
            const int px = (int)std::floor(a.percheX + (a.r01() - 0.5f) * 16.0f);
            const int pz = (int)std::floor(a.percheZ + (a.r01() - 0.5f) * 16.0f);
            if (!m.cargado(px, pz)) continue;
            const int s = m.sueloEn(px, pz);
            if (m.bloque(px, s + 1, pz) == BLOCK_WATER && m.bloque(px, s + 2, pz) == BLOCK_AIR) {
                a.tx = px + 0.5f; a.ty = (float)s + 2.0f + 0.4f; a.tz = pz + 0.5f;
                return true;
            }
        }
        return false;
    }
    bool cieloAbierto(const Ave& a, const IMundo& m) const {
        const int x = (int)std::floor(a.x), z = (int)std::floor(a.z);
        for (int y = (int)std::floor(a.y) + 1; y <= (int)std::floor(a.y) + 8; ++y)
            if (solido(m.bloque(x, y, z))) return false;
        return true;
    }

    void pensar(Ave& a, int yo, float dt, const IMundo& m, float hora, const Jugador& j) {
        if (!a.vivo) return;
        const Especie& E = especieDe(a.especie);
        a.tEstado += dt;
        if (a.calma > 0.0f) a.calma -= dt;
        if (a.tTolera > 0.0f) a.tTolera -= dt;
        const bool activa = horaActiva(hora);
        Nido* nido = a.nido ? nidoPorId(a.nido) : nullptr;
        const bool criando = nido && nido->etapa >= N_PUESTA && nido->etapa <= N_POLLOS;
        const bool reposo = a.estado == PERCHADO || a.estado == INCUBANDO || a.estado == TORPOR;

        // ---- 1. Energia (por segundo de juego, escala del JSON) ----
        if (!activa && reposo) {
            regimenNoche(a, dt, hora, a.estado == INCUBANDO || (a.estado == TORPOR && criando && cerca(a, nido)));
        } else {
            if (a.estado == TORPOR) despertarDeDia(a, dt);
            else gastar(a, Vida::BASE * costeDe(a.estado) * dt *
                           (estadoDeVuelo(a.estado) ? Vida::factorVuelo(lluvia, viento) : Vida::factorFrio(temperatura)));
            engordar(a, dt, hora);
            if (activa) a.dormido = false;
        }
        a.proteina = (std::max)(0.0f, a.proteina - dt * 0.5f / SEG_DIA);
        if (a.madre && activa && a.azucar < 0.4f) a.azucar = 0.4f;     // la madre lo ceba (ESTIMADO)
        if (reserva(a) <= 0.0f) { morir(a, (!activa && temperatura < 8.0f) ? C_FRIO : C_INANICION); return; }
        if (!activa && reposo && edadReal(a, dias) > E.vida.longevidadMaxAnos * 365.0f) { morir(a, C_VEJEZ); return; }
        if (a.estado == INCUBANDO && nido) nido->tVisita = reloj;

        // ---- 2. De noche: a su percha (o al nido) y a dormir ----
        if (!activa) {
            if (reposo) {
                a.vx = a.vy = a.vz = 0;
                // Dormido (normotermico) solo huye de muy cerca; en torpor no
                // responde (MEDIDO: por eso es su momento vulnerable).
                const float dx = a.x - j.x, dy = a.y - (j.y + 1.6f), dz = a.z - j.z;
                if (a.estado != TORPOR && a.calma <= 0 && dx * dx + dy * dy + dz * dz < 1.5f * 1.5f) huir(a, j.x, j.y, j.z);
                return;
            }
            if (a.estado != HUIDA && !(a.estado == DIRECCIONAL && a.destino == D_PERCHA) && !a.migrando) irAPercha(a, 15.0f);
        }

        // ---- 3. El jugador asusta ----
        {
            const float dx = a.x - j.x, dy = a.y - (j.y + 1.6f), dz = a.z - j.z;
            const float d2 = dx * dx + dy * dy + dz * dz;
            float dH = distanciaHuida(j.velocidad);
            if (a.estado == INCUBANDO) dH = 1.5f;                          // se aprieta al nido (ESTIMADO)
            if (a.destino == D_JUGADOR && j.velocidad < 0.3f) dH = 0.8f;   // curioseando
            if (a.estado != TORPOR && a.estado != HUIDA && a.calma <= 0.0f && !a.migrando && d2 < dH * dH) {
                huir(a, j.x, j.y, j.z);
                // Si el jugador se planta junto a su posadero, se busca otro
                // (si no, huiria y volveria sin fin). ESTIMADO. La del nido, no.
                const float px = a.percheX - j.x, pz = a.percheZ - j.z, dp = std::sqrt(px * px + pz * pz);
                if (dp < dH + 1.0f && a.nido == 0) {
                    const float ux = dp > 0.1f ? px / dp : 1.0f, uz = dp > 0.1f ? pz / dp : 0.0f;
                    a.percheX = j.x + ux * 10.0f; a.percheZ = j.z + uz * 10.0f; a.perchaProvisional = true;
                }
            }
        }

        switch (a.estado) {
        case HUIDA:
            volarHacia(a, dt, E.velHuida, 0.4f, E.agilidad, E.frenado);
            if (a.tEstado > a.duracion) irAPercha(a, 8.0f);
            break;

        case TORPOR:
            a.vx = a.vy = a.vz = 0;
            break;

        case INCUBANDO:
            a.vx = a.vy = a.vz = 0;
            if (!criando) { cambiar(a, PERCHADO, 3.0f); break; }
            a.x = nido->x; a.y = nido->y + E.alturaPercha; a.z = nido->z;
            // Con hambre corta la sentada; al caer la tarde, sentadas cortas para engordar (ESTIMADO).
            if (a.tEstado > a.duracion || a.azucar < 0.25f || (hora > HORA_ULTIMA_COMIDA - Vida::HORAS_ENGORDE && a.tEstado > 6.0f && a.grasa < Vida::GRASA_OCASO)) {
                // Sale a comer o a cazar (proteina para huevos y pollos). De
                // paso mira si hay flores nuevas cerca (si no, solo conoceria las de antes).
                explorar(a, m);
                int f = elegirFlor(a, m, 0.05f);
                if (f < 0 && a.azucar < 0.5f) { explorar(a, m, 40.0f, 16); f = elegirFlor(a, m, 0.0f); }
                if (f >= 0 && (a.r01() < 0.6f || a.proteina > 0.7f || a.azucar < 0.5f)) irAFlor(a, f);
                else {
                    a.tramosCaza = (int8_t)(2 + (int)(a.r01() * 3.0f));
                    a.tx = a.percheX + (a.r01() - 0.5f) * 3.0f; a.ty = a.percheY + 0.5f + a.r01() * 1.5f; a.tz = a.percheZ + (a.r01() - 0.5f) * 3.0f;
                    cambiar(a, CAZA, 8.0f);
                }
            }
            break;

        case PERCHADO:
            posado(a, yo, dt, m, hora, j, nido, criando);
            break;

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
                    a.tramosCaza = 0;
                    a.proteina = (std::min)(1.0f, a.proteina + 0.06f);   // artropodos: proteina (ESTIMADO)
                    irAPercha(a, 8.0f);
                }
            }
            break;

        case DIRECCIONAL:
            if (a.destino == D_FUERA) {
                // Se va al norte (-Z) subiendo: sale del radio y pasa a "fuera".
                volarHacia(a, dt, E.velCrucero, 0.25f, E.agilidad, E.frenado);
                if (std::fabs(a.tz - a.z) < 20.0f) a.tz -= 400.0f;
                break;
            }
            if (volarHacia(a, dt, E.velCrucero, 0.25f, E.agilidad, E.frenado) || a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0) {
                    a.disp = a.florObjetivo < a.nMemoria ? disponible(m, a.memoria[a.florObjetivo]) : 1.0f;
                    cambiar(a, ESTACIONARIO, 1.5f + a.r01() * 1.5f + 2.5f * a.disp);
                } else if (a.destino == D_JUGADOR) {
                    cambiar(a, ESTACIONARIO, 2.0f + a.r01() * 2.0f);
                } else if (a.destino == D_AGUA) {
                    cambiar(a, BANO, 4.0f + a.r01() * 2.0f);
                } else if (a.destino == D_VISITA) {
                    a.destino = D_PERCHA;
                    cambiar(a, PERCHADO, 10.0f + a.r01() * 10.0f);
                } else {
                    a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ;
                    if (criando && activa) cambiar(a, INCUBANDO, nido->etapa == N_POLLOS ? 6.0f + a.r01() * 6.0f : 14.0f + a.r01() * 12.0f);
                    else if (criando) cambiar(a, INCUBANDO, 1e9f);
                    else cambiar(a, PERCHADO, 5.0f + a.r01() * 8.0f);
                }
            }
            break;

        case ESTACIONARIO: {
            if (a.destino == D_JUGADOR) {
                // ⭐ CURIOSIDAD: cierne delante de lo que lleva el jugador y lo
                // mira (MEDIDO: "investigan objetos de colores vivos", Condor 1971).
                a.yaw = std::atan2(j.x - a.x, j.z - a.z);
                a.vx = a.vy = a.vz = 0;
                if (a.tEstado > a.duracion || j.velocidad > 0.5f) irAPercha(a, 10.0f);
                break;
            }
            // Clavado delante de la flor, con un temblor de pocos centimetros.
            if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) {
                const Flor& fl = a.memoria[a.florObjetivo];
                const float t = (float)reloj * 2.3f + a.fase;
                a.x += ((a.tx + std::sin(t) * 0.04f) - a.x) * (1.0f - std::exp(-8.0f * dt));
                a.y += ((a.ty + std::sin(t * 1.7f) * 0.03f) - a.y) * (1.0f - std::exp(-8.0f * dt));
                a.z += ((a.tz + std::cos(t) * 0.04f) - a.z) * (1.0f - std::exp(-8.0f * dt));
                a.yaw = std::atan2(fl.x + 0.5f - a.x, fl.z + 0.5f - a.z);
                a.azucar = std::fmin(1.0f, a.azucar + 0.09f * a.disp * dt);   // ~44 % azucar el nectar
            }
            if (a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) registrarVisita(a, a.florObjetivo);
                a.florObjetivo = -1;
                if (E.retrocedeDeLaFlor) {
                    // Se aparta de la flor hacia ATRAS y algo de LADO sin dejar
                    // de mirarla, y solo despues gira y se va.
                    const float fx = std::sin(a.yaw), fz = std::cos(a.yaw);
                    const float lado = a.r01() < 0.5f ? -1.0f : 1.0f;
                    a.tx = a.x - fx * 0.5f + fz * 0.3f * lado;
                    a.ty = a.y + 0.08f;
                    a.tz = a.z - fz * 0.5f - fx * 0.3f * lado;
                    cambiar(a, RETROCESO, 0.9f);
                } else despuesDeLaFlor(a, m, hora);
            }
            break;
        }

        case RETROCESO:
            if (volarHacia(a, dt, 2.2f, 0.05f, E.agilidad, E.frenado, true) || a.tEstado > a.duracion)
                despuesDeLaFlor(a, m, hora);
            break;

        case BANO: {
            // Cierne sobre el agua y se moja a toques (INFERIDO: anecdotico).
            const float toque = (std::max)(0.0f, std::sin(a.tEstado * 2.6f + a.fase));
            const float k = 1.0f - std::exp(-8.0f * dt);
            a.x += (a.tx - a.x) * k; a.z += (a.tz - a.z) * k;
            a.y += ((a.ty - 0.4f * toque) - a.y) * k;
            a.vx = a.vy = a.vz = 0;
            if (toque > 0.9f) a.mojado = true;
            if (a.tEstado > a.duracion) irAPercha(a, 10.0f);
            break;
        }

        case CORTEJO: {
            // El despliegue: arcos de lado a lado delante de la hembra, mirandola
            // (la gorguera hacia ella). U ancha y alta (garganta rubi) o pendulo
            // corto (pico ancho). Medidas ESTIMADO.
            if (a.rival < 0 || a.rival >= (int)aves.size() || aves[(size_t)a.rival].estado == HUIDA) { irAPercha(a, 8.0f); break; }
            Ave& h = aves[(size_t)a.rival];
            const ParamAnim& P = E.anim;
            if (a.tEstado <= dt) { const float dx = a.x - h.x, dz = a.z - h.z, d = std::sqrt(dx * dx + dz * dz) + 1e-3f; a.tx = dx / d; a.tz = dz / d; }
            const float fx = a.tx, fz = a.tz;           // (tx,tz) guarda ese frente durante el cortejo
            const float periodo = P.cortejoPeriodo > 0.2f ? P.cortejoPeriodo : 2.0f;
            const float u = std::sin(a.tEstado * 3.14159265f / periodo + a.fase);
            const float lejosH = P.cortejo == Cortejo::U ? 1.6f : 0.9f;
            const float px = h.x + fx * lejosH + fz * u * P.cortejoAncho * 0.5f;
            const float pz = h.z + fz * lejosH - fx * u * P.cortejoAncho * 0.5f;
            const float py = h.y + 0.15f + P.cortejoAlto * u * u;
            const float k = 1.0f - std::exp(-12.0f * dt);
            const float nx = a.x + (px - a.x) * k, ny = a.y + (py - a.y) * k, nz = a.z + (pz - a.z) * k;
            a.vx = (nx - a.x) / dt; a.vy = (ny - a.y) / dt; a.vz = (nz - a.z) / dt;
            a.x = nx; a.y = ny; a.z = nz;
            a.yaw = std::atan2(h.x - a.x, h.z - a.z);
            if (a.tEstado > a.duracion) {
                // Ella se quedo hasta el final: copula (la hembra apta queda fecundada).
                if (h.vivo && h.estado == PERCHADO && h.especie == a.especie && hembraApta(h, especieDe(h.especie))) h.fecundada = true;
                irAPercha(a, 8.0f);
            }
            break;
        }

        case PERSECUCION: {
            if (a.rival < 0 || a.rival >= (int)aves.size()) { cambiar(a, PERCHADO, 3.0f); break; }
            Ave& o = aves[(size_t)a.rival];
            a.tx = o.x; a.ty = o.y + 0.2f; a.tz = o.z;
            volarHacia(a, dt, E.velHuida, 0.5f, E.agilidad, E.frenado);
            // El perseguido huye lejos del territorio y se muda (si puede).
            if (o.estado != HUIDA && o.estado != TORPOR) {
                const float dx = o.x - a.x, dz = o.z - a.z, d = std::sqrt(dx * dx + dz * dz) + 1e-3f;
                o.tx = o.x + dx / d * 14.0f; o.ty = o.y + 1.5f; o.tz = o.z + dz / d * 14.0f;
                o.florObjetivo = -1; o.destino = D_PERCHA;
                cambiar(o, HUIDA, 2.5f);
                if (o.nido == 0 && o.madre == 0) { o.percheX += dx / d * 14.0f; o.percheZ += dz / d * 14.0f; o.perchaProvisional = true; }
            }
            if (a.tEstado > a.duracion) irAPercha(a, 8.0f);
            break;
        }
        }

        // Nunca dentro de un bloque macizo: si choca, sube.
        if (solido(m.bloque((int)std::floor(a.x), (int)std::floor(a.y), (int)std::floor(a.z)))) a.y += 3.0f * dt + 0.05f;
    }

    // ---- PERCHADO de dia ----
    void posado(Ave& a, int yo, float dt, const IMundo& m, float hora, const Jugador& j, Nido* nido, bool criando) {
        const Especie& E = especieDe(a.especie);
        a.vx = a.vy = a.vz = 0;
        // Balanceo leve del posadero, y de vez en cuando mira alrededor.
        if (a.r01() < dt * 0.6f) a.yaw += (a.r01() - 0.5f) * 1.2f;
        // Percha provisional (llego de lejos sin mundo cargado): ahora la elige.
        if (a.perchaProvisional && a.r01() < dt) {
            const int fx = (int)std::floor(a.percheX), fz = (int)std::floor(a.percheZ);
            const int s = m.sueloEn(fx, fz);
            if (s > 0) { elegirPercha(m, a, fx, fz, s, E); a.perchaProvisional = false; irAPercha(a, 8.0f); return; }
        }
        // Lluvia: se moja si no tiene techo; se sacude al escampar (anim).
        if (lluvia >= 0.3f) { if (!a.mojado && a.r01() < dt * 0.5f && cieloAbierto(a, m)) a.mojado = true; }
        else if (a.mojado && lluvia < 0.1f && a.r01() < dt / 20.0f) a.mojado = false;
        // Migratoria: le toca irse.
        if (E.migratoria && !a.migrando && debeIrse(a, E)) {
            a.migrando = true; a.destino = D_FUERA; a.florObjetivo = -1;
            a.tx = a.x; a.ty = a.y + 14.0f; a.tz = a.z - 400.0f;
            cambiar(a, DIRECCIONAL, 1e9f);
            return;
        }
        // Con huevos o pollos: al nido.
        if (criando) {
            if (cerca(a, nido)) { cambiar(a, INCUBANDO, 14.0f + a.r01() * 12.0f); return; }
            if (a.tEstado > 1.0f) { irAPercha(a, 10.0f); return; }
        }
        const bool enSuPercha = std::fabs(a.x - a.percheX) + std::fabs(a.z - a.percheZ) < 1.0f;
        // Defensa del territorio: el que entra en su radio. Ni las que crian ni
        // los volantones defienden (MEDIDO: la hembra con nido no defiende).
        bool cortejada = false;
        if (!criando && a.madre == 0 && enSuPercha) {
            for (size_t k = 0; k < aves.size(); ++k) {
                if ((int)k == yo) continue;
                Ave& o = aves[k];
                const float dx = o.x - a.percheX, dz = o.z - a.percheZ;
                if (dx * dx + dz * dz >= E.radioTerritorio * E.radioTerritorio || o.estado == TORPOR || o.estado == INCUBANDO) continue;
                // A quien la esta cortejando no lo echa (se queda mirando).
                if (o.estado == CORTEJO && o.rival == yo) { cortejada = true; continue; }
                if (o.madre != 0 && o.especie == a.especie) continue;   // los volantones de su especie no molestan
                if (o.nido != 0) continue;   // ni la hembra que anida cerca (ESTIMADO: sin esto la acosa hasta matarla)
                // CORTEJO: un macho, ante una hembra de su especie posada en su
                // territorio y en temporada, se luce en vez de echarla.
                if (a.macho && !o.macho && o.especie == a.especie && o.estado == PERCHADO &&
                    temporadaDeCortejo(E) && a.r01() < 0.7f) {
                    a.rival = (int)k; a.tramosCaza = 0; cambiar(a, CORTEJO, 6.0f + a.r01() * 4.0f); return;
                }
                if (a.tTolera > 0) continue;
                // ¿Vale la pena? Defensa en U invertida segun la riqueza (21_ IA).
                const float r = (riquezaTerritorio(a) - 8.0f) / 6.0f;
                if (a.r01() >= 0.15f + 0.85f * std::exp(-r * r)) { a.tTolera = 5.0f + a.r01() * 5.0f; continue; }
                // La pelea: RHP con ventaja del residente (x1,3) y la dominancia
                // de la especie (el berilo, 1,5).
                const bool otra = o.especie != a.especie;
                const float ra = rhp(a, E, otra) * 1.3f, ro = rhp(o, especieDe(o.especie), otra);
                if (a.r01() < ra / (ra + ro) || o.madre != 0) {
                    a.rival = (int)k; cambiar(a, PERSECUCION, 3.0f + a.r01() * 2.0f); return;
                }
                // Pierde: le cede el posadero y se muda.
                o.percheX = a.percheX; o.percheY = a.percheY; o.percheZ = a.percheZ; o.perchaProvisional = false;
                const float dd = std::sqrt(dx * dx + dz * dz) + 1e-3f;
                a.percheX -= dx / dd * 14.0f; a.percheZ -= dz / dd * 14.0f; a.perchaProvisional = true;
                huir(a, o.x, o.y, o.z);
                return;
            }
        }
        if (cortejada) return;    // mientras la cortejan, mira y no se va
        // La hembra apta busca a un macho de su especie (MEDIDO: ella visita
        // los territorios de ellos); el cortejo lo hace el.
        if (!a.macho && !a.fecundada && hembraApta(a, E) && a.r01() < dt / 40.0f) {
            int mj = -1; float md = 32.0f * 32.0f;
            for (size_t k = 0; k < aves.size(); ++k) {
                const Ave& o = aves[k];
                if ((int)k == yo || !o.macho || o.especie != a.especie || !esAdulto(o, E, dias)) continue;
                const float dx = o.percheX - a.x, dz = o.percheZ - a.z, d = dx * dx + dz * dz;
                if (d < md) { md = d; mj = (int)k; }
            }
            if (mj >= 0) {
                const Ave& o = aves[(size_t)mj];
                a.tx = o.percheX + 0.9f; a.ty = o.percheY; a.tz = o.percheZ + 0.4f;
                a.destino = D_VISITA; a.florObjetivo = -1;
                cambiar(a, DIRECCIONAL, 12.0f);
                return;
            }
        }
        // Construyendo: viajes cortos por material (telarana, fibras).
        // (Solo bien comida: si no, primero come.)
        if (nido && nido->etapa == N_CONSTRUYENDO && a.azucar > 0.55f && a.r01() < dt / 20.0f) {
            a.tx = a.percheX + (a.r01() - 0.5f) * 8.0f; a.ty = a.percheY + (a.r01() - 0.3f) * 2.0f; a.tz = a.percheZ + (a.r01() - 0.5f) * 8.0f;
            a.destino = D_VISITA; a.florObjetivo = -1;
            cambiar(a, DIRECCIONAL, 6.0f);
            return;
        }
        const bool lluviaFuerte = lluvia >= 0.6f || viento >= 0.8f;
        // Caza al vuelo ("hawking"): salidas cortas desde la percha.
        if (!lluviaFuerte && E.cazaPorMinuto > 0 && a.r01() < dt * E.cazaPorMinuto / 60.0f) {
            a.tramosCaza = (int8_t)(2 + (int)(a.r01() * 3.0f));
            a.tx = a.percheX + (a.r01() - 0.5f) * 3.0f;
            a.ty = a.percheY + 0.5f + a.r01() * 1.5f;
            a.tz = a.percheZ + (a.r01() - 0.5f) * 3.0f;
            cambiar(a, CAZA, 8.0f);
            return;
        }
        // Curiosidad: el jugador quieto con algo de color vivo en la mano.
        if (j.vistoso && j.velocidad < 0.3f && a.r01() < dt / 20.0f) {
            const float dx = j.x - a.x, dz = j.z - a.z, d = std::sqrt(dx * dx + dz * dz);
            if (d > 3.0f && d < 12.0f) {
                a.tx = j.x - dx / d * 1.6f; a.ty = j.y + 1.3f; a.tz = j.z - dz / d * 1.6f;
                a.destino = D_JUGADOR; a.florObjetivo = -1; a.calma = 1.0f;
                cambiar(a, DIRECCIONAL, 8.0f);
                return;
            }
        }
        // Bano: dia calido, sin lluvia (INFERIDO, anecdotico).
        if (temperatura > 22.0f && lluvia < 0.1f && a.r01() < dt / 400.0f && buscarAgua(a, m)) {
            a.destino = D_AGUA; a.florObjetivo = -1;
            cambiar(a, DIRECCIONAL, 10.0f);
            return;
        }
        if (a.tEstado > a.duracion) {
            // Fuera de su percha (visita): vuelve.
            if (!enSuPercha) { irAPercha(a, 10.0f); return; }
            explorar(a, m);
            // Come cuando el azucar baja (o, al caer la tarde, para engordar);
            // con lluvia fuerte, solo si lo necesita.
            const bool tarde = hora > HORA_ULTIMA_COMIDA - Vida::HORAS_ENGORDE;
            const float hambre = lluviaFuerte ? 0.3f : (tarde ? 0.9f : 0.55f);
            if (a.azucar < hambre || (!lluviaFuerte && a.r01() < 0.15f)) {
                const int f = elegirFlor(a, m);
                if (f >= 0) { irAFlor(a, f); return; }
                // Hambre y nada conocido: busca mas lejos; si tampoco, se muda.
                if (a.azucar < 0.35f) {
                    explorar(a, m, 40.0f, 16);
                    if (a.nMemoria == 0 && !criando && a.nido == 0 && !a.aMano) {   // (el puesto a mano se queda donde lo pusieron)
                        const float ang = a.r01() * 6.283f;
                        a.percheX += std::cos(ang) * 25.0f; a.percheZ += std::sin(ang) * 25.0f; a.perchaProvisional = true;
                        a.percheY += 4.0f;
                        irAPercha(a, 20.0f);
                        return;
                    }
                }
            }
            a.duracion = (lluviaFuerte ? 10.0f : 4.0f) + a.r01() * 10.0f;
            a.tEstado = 0;
        }
    }
};

// ----------------------------------------------------------------------------
// GUARDAR / CARGAR (saves/<mundo>/colibries.dat, version 1)
// ----------------------------------------------------------------------------
namespace detalleGuardado {
struct Escribe {
    std::vector<uint8_t>& o;
    template <class T> void operator()(const T& v) { const uint8_t* b = (const uint8_t*)&v; o.insert(o.end(), b, b + sizeof(T)); }
};
struct Lee {
    const uint8_t* p; size_t n; size_t i = 0; bool ok = true;
    template <class T> void operator()(T& v) {
        if (i + sizeof(T) > n) { ok = false; v = T(); return; }
        std::memcpy(&v, p + i, sizeof(T)); i += sizeof(T);
    }
};
// Los campos de un ave que se guardan (los de la animacion y los de un
// instante -rival, calma...- no: al cargar estan posados en su percha).
template <class F, class A> void campos(F& f, A& a) {
    f(a.x); f(a.y); f(a.z); f(a.yaw); f(a.estado); f(a.tEstado); f(a.duracion);
    f(a.azucar); f(a.grasa); f(a.tx); f(a.ty); f(a.tz);
    f(a.percheX); f(a.percheY); f(a.percheZ);
    f(a.nMemoria);
    for (int i = 0; i < MEMORIA_FLORES; ++i) {
        f(a.memoria[i].x); f(a.memoria[i].y); f(a.memoria[i].z);
        f(a.memoria[i].calidad); f(a.memoria[i].ultimaVisita); f(a.memoria[i].periodo);
    }
    f(a.azar); f(a.fase); f(a.vivo); f(a.especie); f(a.macho); f(a.ident);
    f(a.nacido); f(a.proteina); f(a.masa); f(a.agresividad);
    f(a.torpor); f(a.recalentar); f(a.entrandoTorpor); f(a.dormido); f(a.mojado);
    f(a.nido); f(a.fecundada); f(a.intentos); f(a.temporada); f(a.madre); f(a.independiente);
    f(a.calidad); f(a.sinTerritorio); f(a.salida); f(a.llegada); f(a.migrando); f(a.perchaProvisional); f(a.aMano);
}
template <class F, class N> void camposNido(F& f, N& n) {
    f(n.id); f(n.x); f(n.y); f(n.z); f(n.especie); f(n.madre); f(n.etapa); f(n.huevos); f(n.pollos);
    f(n.tEtapa); f(n.durEtapa); f(n.sinMadre); f(n.fracasado); f(n.giro); f(n.tVisita);
    f(n.percha0[0]); f(n.percha0[1]); f(n.percha0[2]);
}
template <class F, class C> void camposCadaver(F& f, C& c) {
    f(c.x); f(c.y); f(c.z); f(c.yaw); f(c.vy); f(c.especie); f(c.macho); f(c.joven); f(c.enSuelo); f(c.muerto); f(c.vida);
}
template <class F, class C> void camposCelda(F& f, C& c) {
    f(c.cx); f(c.cz); f(c.capacidad); f(c.bioma); f(c.nSitios);
    for (int i = 0; i < 6; ++i) { f(c.sitio[i][0]); f(c.sitio[i][1]); f(c.sitio[i][2]); }
}
} // namespace detalleGuardado

inline void Mundo::guardar(std::vector<uint8_t>& out) const {
    using namespace detalleGuardado;
    out.clear();
    Escribe w{ out };
    const uint32_t magia = MAGIA, version = VERSION;
    w(magia); w(version); w(reloj); w(dias); w(rng); w(siguienteIdent); w(siguienteNido);
    auto lista = [&](std::vector<Ave> v) {
        for (Ave& a : v) posarParaResumen(a);
        std::sort(v.begin(), v.end(), [](const Ave& p, const Ave& q) { return p.ident < q.ident; });
        const uint32_t n = (uint32_t)v.size(); w(n);
        for (const Ave& a : v) campos(w, a);
    };
    std::vector<Ave> residentes;
    residentes.reserve(aves.size() + lejos.size());
    for (const Ave& a : aves) if (a.vivo) residentes.push_back(a);
    for (const Ave& a : lejos) if (a.vivo) residentes.push_back(a);
    lista(std::move(residentes));
    lista(fuera);
    std::vector<int64_t> claves;
    claves.reserve(celdas.size());
    for (const auto& kv : celdas) claves.push_back(kv.first);
    std::sort(claves.begin(), claves.end());
    const uint32_t nc = (uint32_t)claves.size(); w(nc);
    for (int64_t k : claves) camposCelda(w, celdas.at(k));
    const uint32_t nn = (uint32_t)nidos.size(); w(nn);
    for (const Nido& n : nidos) camposNido(w, n);
    const uint32_t nk = (uint32_t)cadaveres.size(); w(nk);
    for (const Cadaver& c : cadaveres) camposCadaver(w, c);
}

inline bool Mundo::cargar(const uint8_t* d, size_t n) {
    using namespace detalleGuardado;
    Lee r{ d, n };
    uint32_t magia = 0, version = 0;
    r(magia); r(version);
    if (!r.ok || magia != MAGIA || version != VERSION) return false;
    Mundo m;
    r(m.reloj); r(m.dias); r(m.rng); r(m.siguienteIdent); r(m.siguienteNido);
    auto lista = [&](std::vector<Ave>& v) {
        uint32_t k = 0; r(k);
        if (!r.ok || k > (1u << 22)) { r.ok = false; return; }   // cordura (los puestos a mano no tienen tope)
        v.resize(k);
        for (Ave& a : v) campos(r, a);
    };
    lista(m.lejos);
    lista(m.fuera);
    uint32_t nc = 0; r(nc);
    if (!r.ok || nc > 1000000u) return false;
    for (uint32_t i = 0; i < nc && r.ok; ++i) { Celda c; camposCelda(r, c); m.celdas[claveCelda(c.cx, c.cz)] = c; }
    uint32_t nn = 0; r(nn);
    if (!r.ok || nn > (uint32_t)MAX_NIDOS * 4) return false;
    m.nidos.resize(nn);
    for (Nido& x : m.nidos) camposNido(r, x);
    uint32_t nk = 0; r(nk);
    if (!r.ok || nk > (uint32_t)MAX_CADAVERES * 4) return false;
    m.cadaveres.resize(nk);
    for (Cadaver& c : m.cadaveres) camposCadaver(r, c);
    if (!r.ok || r.i != n) return false;
    // Se conserva lo de la sesion (calendario, pausa, siembra) y se cambia la poblacion.
    aves.clear();
    lejos = std::move(m.lejos); fuera = std::move(m.fuera);
    celdas = std::move(m.celdas); nidos = std::move(m.nidos); cadaveres = std::move(m.cadaveres);
    reloj = m.reloj; dias = m.dias; rng = m.rng; siguienteIdent = m.siguienteIdent; siguienteNido = m.siguienteNido;
    return true;
}

} // namespace Colibries
