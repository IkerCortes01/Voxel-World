#pragma once

#include <cstdio>
#include <fstream>
#include <string>

// ============================================================================
// LAS OPCIONES: 32 SECCIONES DE 10
// ============================================================================
// PEDIDO: "en las opciones optimizala para 32 botones en forma de pared de
// ladrillo, y que tenga todos los botones una seccion propia que te lleva a
// cada uno una seccion con 10 botones [...] desde el HUD, vision, brillo etc".
//
// Cada opcion es UN parametro que ya existia en el motor (una constante, un
// multiplicador, un interruptor o una tecla): ninguna esta de adorno. Aqui
// vive lo que son, que valores admiten, como se escriben en pantalla y como se
// guardan. Lo que HACE cada una lo aplica el motor (aplicarOpcionEnVivo en
// main.cpp y los lugares que leen g_opciones cada frame).
//
// Las ids van en orden de seccion: la seccion s tiene las ids s*10 .. s*10+9.
// Las claves de opciones.txt de las 16 opciones de antes no cambian, asi que
// lo que el jugador ya tenia guardado se sigue leyendo.
//
// Sin OpenGL ni mundo, para que los tests puedan comprobarlas.
// ============================================================================

namespace Opciones {

constexpr int NUM_SECCIONES = 32;
constexpr int POR_SECCION = 10;

enum Seccion {
    S_IMAGEN, S_RENDER, S_RENDIMIENTO, S_HUD, S_MIRA, S_BARRAS, S_BRUJULA, S_TERMOMETRO,
    S_HOTBAR, S_PANTALLA, S_CAMARA, S_MOVIMIENTO, S_SALTO, S_NADO, S_SONIDO, S_PASOS,
    S_AMBIENTE, S_CLIMA, S_CIELO, S_PRECIPITACION, S_DORMIR, S_VIDA, S_ENERGIA, S_TEMPERATURA,
    S_MINADO, S_PARTICULAS, S_MUNDO, S_FAUNA, S_PECARIES, S_TECLAS, S_ATAJOS, S_DEPURACION,
};

enum Id {
    // 0 IMAGEN
    BRILLO, OSCURIDAD, SATURACION, INTENSIDAD_LUZ, SUAVIDAD_LUZ,
    DIFUMINADO, ATMOSFERA, VSYNC, PANTALLA_COMPLETA, FILTRO_AGUA,
    // 1 RENDER
    VELOCIDAD_RENDER, FLUIDEZ_ANIMALES, DISTANCIA, RAPIDEZ_DISTANCIA, DETALLE,
    NIEBLA_PIXEL, HOJAS_AL_ANDAR, PLANO_LEJANO, PLANO_CERCANO, PARTICULAS_SUAVES,
    // 2 RENDIMIENTO
    FPS_MINIMO, OPTIMIZACION, CARGA_CHUNKS, FPS_EN_PAUSA, PRESUPUESTO_MALLA,
    SUBIDAS_GPU, DESCARGAS, COSTURAS, FAUNA_CHUNKS, NUBES_HZ,
    // 3 HUD
    ESCALA_HUD, HUD_HOTBAR, HUD_BARRAS, HUD_BRUJULA, HUD_TERMOMETRO,
    HUD_AVISO, HUD_AVISO_DORMIR, HUD_GUARDADO, HUD_DANO, HUD_DESMAYO,
    // 4 MIRA
    MIRA_VER, MIRA_TAMANO, MIRA_GROSOR, MIRA_HUECO, MIRA_PUNTO,
    MIRA_SOMBRA, MIRA_ROJO, MIRA_VERDE, MIRA_AZUL, MIRA_OPACIDAD,
    // 5 BARRAS
    BARRAS_ANCHO, BARRAS_ALTO, BARRAS_SEPARACION, BARRAS_PANEL, BARRAS_PARPADEO,
    BARRAS_UMBRAL, BARRAS_NUMEROS, BARRAS_NOMBRES, BARRAS_ESTELA, BARRAS_MARCAS,
    // 6 BRUJULA
    BRUJULA_GRADOS, BRUJULA_ANCHO, BRUJULA_ALTO, BRUJULA_PLACA, BRUJULA_BORDE,
    BRUJULA_MARCAS, BRUJULA_INTERMEDIOS, BRUJULA_NORTE_ROJO, BRUJULA_NUMERO, BRUJULA_LETRA,
    // 7 TERMOMETRO
    TERMO_ANCHO, TERMO_ALTO, TERMO_PANEL, TERMO_FILO, TERMO_MARCAS,
    TERMO_ICONOS, TERMO_NOMBRE, TERMO_AGUJA, TERMO_ALTURA, TERMO_MARGEN,
    // 8 HOTBAR
    HOTBAR_CASILLA, HOTBAR_SEPARACION, HOTBAR_ALTURA, HOTBAR_FONDO, HOTBAR_SELECCION,
    HOTBAR_BORDES, HOTBAR_ICONO, HOTBAR_NUMEROS, HOTBAR_CANTIDAD, HOTBAR_DESGASTE,
    // 9 PANTALLA
    PARPADEO_OJOS, PARPADEO_BORDE, VELO_TEMPERATURA, VINETA, DORMIR_OSCURO,
    OSCURO_GUARDAR, GUARDADO_SEG, AVISO_DORMIR_FONDO, FILTRO_TEXTURA, FILTRO_TINTE,
    // 10 CAMARA
    FOV, SENSIBILIDAD, INVERTIR_Y, PITCH_MAX, SUAVIZADO,
    TIEMPO_ESCALON, RITMO_POSTURA, TEMBLOR_FRIO, ONDULACION_CALOR, FOV_TEMPERATURA,
    // 11 MOVIMIENTO
    CAMINAR, CORRER, AGACHADO, SIGILO, TUMBADO,
    INSPECCION, NADAR, VUELO, VUELO_RAPIDO, ESCALERA,
    // 12 SALTO
    SALTO_ALTURA, IMPULSO_CORRER, GRAVEDAD, CAIDA_MULT, CAIDA_MAX,
    COYOTE, SALTO_ANTICIPADO, ACELERACION, FRICCION, CONTROL_AIRE,
    // 13 NADO
    NADO_SUBIR, GRAVEDAD_AGUA, ACEL_AGUA, FRENO_AGUA, VADEO_FRENO,
    CORRIENTE, ESCALON, AGUA_TIEMPO, OLEAJE, ESPUMA,
    // 14 SONIDO
    VOLUMEN_GENERAL, MUSICA_VOLUMEN, MUSICA, MUSICA_DORMIDO, MUSICA_MENU,
    CLIC_VOLUMEN, CLIC, GOLPES_VOLUMEN, HORNO_VOLUMEN, SILENCIO_SIN_FOCO,
    // 15 PASOS
    PASOS_CAMINAR, PASOS_CORRER, PASOS_AGACHADO, PASOS_ATERRIZAJE, ZANCADA,
    ZANCADA_CORRER, ZANCADA_AGACHADO, PASOS_TONO, PASOS_VARIACION, CAIDA_QUE_SUENA,
    // 16 AMBIENTE
    VIENTO_SON, CORRIENTE_SON, OLAS_SON, HOJAS_SON, PAJAROS,
    GRILLOS, LLUVIA_SON, GRANIZO_SON, TRUENOS, HORNO_DISTANCIA,
    // 17 CLIMA
    CLIMA_FIJO, LLUVIA, GRANIZO, NIEVE, POLVO,
    VIENTO, NIEBLA_CLIMA, RAYOS, NUBLADO, DESTELLO,
    // 18 CIELO
    ESTRELLAS, ESTRELLAS_TAM, TITILEO, VIA_LACTEA, FUGACES,
    SOL_TAM, LUNA_TAM, HALO_SOL, HALO_LUNA, NUBES,
    // 19 PRECIPITACION
    GOTAS, BOLAS_GRANIZO, COPOS, GRANOS_POLVO, CAIDA_VELOCIDAD,
    GOTA_LARGO, GOTAS_OPACIDAD, DERIVA, MECEO_NIEVE, GOTAS_NOCHE,
    // 20 DORMIR
    DURACION_SUENO, SUENO_MINIMO, BAJADA_CAMARA, INCLINACION, FUNDIDO_INICIO,
    FUNDIDO_FIN, HORA_DESPERTAR, HORA_TEMPRANO, SIESTA, SIESTA_CORTA,
    // 21 VIDA
    CAIDA_LIBRE, DANO_CAIDA, AIRE, AHOGO, LAVA,
    FUEGO, ESPERA_CURAR, CURACION, CURA_DORMIDO, DANO_RECIBIDO,
    // 22 ENERGIA
    GASTO_CORRER, GASTO_NADAR, GASTO_GOLPEAR, GASTO_SALTO, RECARGA_PARADO,
    RECARGA_DORMIDO, RECARGA_SIGILO, ENERGIA_CURAR, ENERGIA_CORRER, RECUPERAR_AIRE,
    // 23 TEMPERATURA
    TEMP_RAPIDEZ, TEMP_MOJADO, TEMP_SECADO, TEMP_FUEGO, TEMP_ALTURA,
    TEMP_LLUVIA, TEMP_AGUA, TEMP_MOVERSE, TEMP_DANO, TEMP_EXTREMO,
    // 24 MINADO
    VELOCIDAD_MINADO, RITMO_COLOCAR, ALCANCE_FAUNA, COBRE_RAPIDEZ, GRIETAS,
    CONTORNO, CONTORNO_OPACIDAD, CONTORNO_GROSOR, VISTA_PIEZA, VISTA_PIEZA_OPACIDAD,
    // 25 PARTICULAS
    PART_ROMPER, PART_MINAR, PART_VIDA, PART_TAMANO, PART_GRAVEDAD,
    PART_IMPULSO, PART_COLOR, PART_MAX, HOJAS_SECAS, SALPICADURA,
    // 26 MUNDO
    VELOCIDAD_TIEMPO, NOCHES, HORA_INICIO, AUTOGUARDADO, PASTO_MUERE,
    HOJAS_PUDRIR, TIRAS_DESBABAR, PENCA_SECAR, AGUAMIEL, TUNAS,
    // 27 FAUNA
    RADIO_ANIMALES, LOD_CERCA, LOD_MEDIO, LOD_LEJOS, DANO_ANIMALES,
    POBLACION, DECISION, DEAMBULAR, CONFIANZA, EMBESTIDA,
    // 28 PECARIES
    PEC_ANDAR, PEC_TROTAR, PEC_HUIR, PEC_GIRO, PEC_ACELERACION,
    PEC_DISTANCIA_HUIDA, PEC_ALARMA, PEC_ALERTA, PEC_DEFENSA, PEC_CRIAS,
    // 29 TECLAS
    T_ADELANTE, T_ATRAS, T_IZQUIERDA, T_DERECHA, T_SALTAR,
    T_INVENTARIO, T_SOLTAR, T_RECOGER, T_GESTO, T_DORMIR,
    // 30 ATAJOS
    T_VOLAR, T_RECARGAR, T_PANTALLA, T_OCULTAR_HUD, T_DEPURAR,
    T_HITBOX, T_HOTBAR_DEBUG, T_RENDIMIENTO, T_AGUA, DOBLE_TOQUE,
    // 31 DEPURACION
    DBG_HITBOX, DBG_VELOCIDAD, DBG_NORMALES, DBG_DIRECCION, DBG_ESTADO,
    DBG_RENDIMIENTO, DBG_AGUA, DBG_HOTBAR, LOG_LENTO, LOG_FPS,
    NUM
};
static_assert(NUM == NUM_SECCIONES * POR_SECCION, "32 secciones de 10");

// PORCENTAJE y NUMERO se ajustan tambien arrastrando; LISTA va de etiqueta en
// etiqueta.
enum Tipo { PORCENTAJE, NUMERO, LISTA };

struct Def {
    const char* clave;      // en opciones.txt
    const char* nombre;     // en pantalla (la fuente solo tiene A-Z, 0-9, + - %)
    int seccion;
    Tipo tipo;
    int min, max, paso, porDefecto;
    const char* const* etiquetas;   // solo LISTA: una por valor, de min a max
};

inline const char* const NO_SI[]        = { "NO", "SI" };
inline const char* const DIFUMINADO_E[] = { "SIN NIEBLA", "BAJO", "NORMAL", "ALTO" };
inline const char* const SUAVIDAD_E[]   = { "BAJA", "MEDIA", "ALTA", "ULTRA" };
// PEDIDO: "que este por defecto a 200-100 fps". El tope de fabrica es 200 (el
// suelo, 100, es FPS MINIMO). La clave en opciones.txt cambio de
// "velocidad_render" a "limite_fps": un archivo viejo con SIN LIMITE no pisa
// el nuevo valor de fabrica.
// 2026-12-06, PEDIDO: "que vaya a 300 fps o mas". Con el tope de fabrica en 200
// nunca podia pasar de 200 por mucho que se optimizara: ahora hay 300 y 360, y
// el de fabrica es 300. La clave cambio otra vez ("tope_fps"): el indice viejo
// significaria otra cosa con la lista nueva, asi que se ignora.
// 2026-12-06, PEDIDO: "as que valla a 500 fps". Se anade 500 y es el de fabrica;
// clave nueva ("tope_fps_500") para que el 300 guardado no lo tape.
// 2026-12-08, PEDIDO: "optimizalo tanto que valla a 1000 fps maximo". Se anade 1000
// y es el de fabrica (clave "tope_fps_1000"): el tope ya no frena antes de 1000.
inline const char* const LIMITE_E[]     = { "60", "90", "120", "144", "200", "240", "300", "360", "500", "1000", "SIN LIMITE" };
inline const char* const FLUIDEZ_E[]    = { "20 HZ", "30 HZ", "60 HZ", "MAXIMA" };
inline const char* const VELOCIDAD_E[]  = { "BAJA", "NORMAL", "ALTA" };
inline const char* const DETALLE_E[]    = { "BAJO", "MEDIO", "ALTO" };
// PEDIDO: "mejora la optimizacion a 100 fps por defecto para siempre". El 100
// es el valor de fabrica (indice 4). Un opciones.txt antiguo con el indice 4
// (que era 120) pasa a 100, que es justo lo pedido.
inline const char* const FPS_MIN_E[]    = { "30", "45", "60", "90", "100", "120" };
inline const char* const CERCANO_E[]    = { "2 CM", "5 CM", "10 CM", "20 CM" };
inline const char* const FPS_PAUSA_E[]  = { "IGUAL", "30", "60" };
inline const char* const NUBES_HZ_E[]   = { "2 POR SEGUNDO", "4 POR SEGUNDO", "8 POR SEGUNDO", "16 POR SEGUNDO" };
inline const char* const GROSOR_E[]     = { "FINA", "NORMAL", "GRUESA", "MUY GRUESA" };
// La primera es el clima de siempre; las demas, los tipos de Clima.h en orden.
inline const char* const CLIMA_E[]      = { "AUTOMATICO", "DESPEJADO", "NUBLADO", "NEBLINA", "LLOVIZNA",
                                            "LLUVIA", "AGUACERO", "TORMENTA", "TORMENTA ELECTRICA",
                                            "GRANIZADA", "TORMENTA TROPICAL", "NEVADA", "VENTISCA", "TOLVANERA" };
inline const char* const HORA_TEMPRANO_E[] = { "4 00", "4 30", "5 00", "5 30", "6 00", "6 30", "7 00" };
inline const char* const PART_MAX_E[]   = { "250", "500", "1000", "2000", "SIN LIMITE" };
inline const char* const TIEMPO_E[]     = { "PARADO", "MUY LENTO", "LENTO", "NORMAL", "RAPIDO", "MUY RAPIDO" };
inline const char* const NOCHES_E[]     = { "NORMALES", "CORTAS", "MUY CORTAS" };
inline const char* const AUTOGUARDADO_E[] = { "NUNCA", "15 S", "30 S", "1 MIN", "2 MIN", "5 MIN" };
inline const char* const DOBLE_TOQUE_E[] = { "NO", "RAPIDO", "NORMAL", "LENTO" };
inline const char* const LOG_LENTO_E[]  = { "NO", "DESDE 50 MS", "DESDE 100 MS", "DESDE 200 MS" };
// Las teclas que se pueden asignar: las letras, el espacio y F1 a F12.
inline const char* const TECLAS_E[]     = {
    "A", "B", "C", "D", "E", "F", "G", "H", "I", "J", "K", "L", "M",
    "N", "O", "P", "Q", "R", "S", "T", "U", "V", "W", "X", "Y", "Z",
    "ESPACIO", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12" };
constexpr int NUM_TECLAS = 39;
// El codigo de GLFW de cada una (GLFW_KEY_A = 65, SPACE = 32, F1 = 290).
inline int codigoTecla(int indice) {
    if (indice < 0 || indice >= NUM_TECLAS) return -1;
    if (indice < 26) return 65 + indice;
    if (indice == 26) return 32;
    return 290 + (indice - 27);
}
// Indices de fabrica, para leer la tabla.
enum : int { K_A = 0, K_D = 3, K_E = 4, K_F = 5, K_G = 6, K_Q = 16, K_R = 17, K_S = 18, K_V = 21,
             K_W = 22, K_Z = 25, K_ESPACIO = 26, K_F1 = 27, K_F3 = 29, K_F4 = 30, K_F6 = 32,
             K_F7 = 33, K_F8 = 34, K_F11 = 37 };

constexpr Tipo P = PORCENTAJE, N = NUMERO, L = LISTA;

inline const Def& def(int id) {
    static const Def D[NUM] = {
        // ---- 0 IMAGEN ----
        { "brillo",            "BRILLO",               S_IMAGEN, P, 50, 150, 10, 100, nullptr },
        { "oscuridad",         "OSCURIDAD",            S_IMAGEN, P,  0, 100, 10,  50, nullptr },
        { "saturacion",        "SATURACION",           S_IMAGEN, P,  0, 200, 10, 100, nullptr },
        { "intensidad_luz",    "INTENSIDAD DE LUZ",    S_IMAGEN, P, 50, 150, 10, 100, nullptr },
        { "suavidad_luz",      "SUAVIDAD DE LUZ",      S_IMAGEN, L,  0,   3,  1,   2, SUAVIDAD_E },
        { "difuminado",        "DIFUMINADO",           S_IMAGEN, L,  0,   3,  1,   2, DIFUMINADO_E },
        { "atmosfera",         "MEJORA ATMOSFERICA",   S_IMAGEN, P,  0, 100, 10, 100, nullptr },
        { "vsync",             "VSYNC",                S_IMAGEN, L,  0,   1,  1,   0, NO_SI },
        { "pantalla_completa", "PANTALLA COMPLETA",    S_IMAGEN, L,  0,   1,  1,   0, NO_SI },
        { "filtro_agua",       "FILTRO BAJO EL AGUA",  S_IMAGEN, P,  0, 200, 10, 100, nullptr },
        // ---- 1 RENDER ----
        { "tope_fps_1000",     "LIMITE DE FPS",        S_RENDER, L,  0,  10,  1,   9, LIMITE_E },
        { "fluidez_animales",  "FLUIDEZ DE ANIMALES",  S_RENDER, L,  0,   3,  1,   3, FLUIDEZ_E },
        { "distancia",         "DISTANCIA DE RENDER",  S_RENDER, N,  2, 100,  1,   8, nullptr },
        // 2026-12-12, PEDIDO: "mejora la velocidad estandar de chunks": ALTA de
        // fabrica (el doble de presupuesto de mallado y subida por cuadro cuando
        // hay chunks esperando). Misma clave: quien ya la eligio la conserva.
        { "rapidez_distancia", "RAPIDEZ A DISTANCIA",  S_RENDER, L,  0,   2,  1,   2, VELOCIDAD_E },
        { "detalle",           "DETALLE",              S_RENDER, L,  0,   2,  1,   2, DETALLE_E },
        { "niebla_pixel",      "NIEBLA FINA",          S_RENDER, L,  0,   1,  1,   0, NO_SI },
        { "hojas_al_andar",    "HOJAS QUE SE MUEVEN",  S_RENDER, L,  0,   1,  1,   1, NO_SI },
        { "plano_lejano",      "PLANO LEJANO",         S_RENDER, P, 50, 200, 10, 100, nullptr },
        { "plano_cercano",     "PLANO CERCANO",        S_RENDER, L,  0,   3,  1,   1, CERCANO_E },
        { "particulas_suaves", "PARTICULAS REDONDAS",  S_RENDER, L,  0,   1,  1,   0, NO_SI },
        // ---- 2 RENDIMIENTO ----
        { "fps_minimo",        "FPS MINIMO",           S_RENDIMIENTO, L, 0,   5,  1,   4, FPS_MIN_E },
        { "optimizacion",      "OPTIMIZACION POTENTE", S_RENDIMIENTO, L, 0,   1,  1,   1, NO_SI },
        { "carga_chunks",      "CARGA DE CHUNKS",      S_RENDIMIENTO, L, 0,   2,  1,   1, VELOCIDAD_E },
        { "fps_pausa",         "FPS EN PAUSA",         S_RENDIMIENTO, L, 0,   2,  1,   2, FPS_PAUSA_E },
        { "presupuesto_malla", "TIEMPO DE MALLADO",    S_RENDIMIENTO, P, 25, 400, 25, 100, nullptr },
        { "subidas_gpu",       "SUBIDAS A LA GPU",     S_RENDIMIENTO, N, 8, 256,  8,  64, nullptr },
        { "descargas",         "DESCARGAS POR FRAME",  S_RENDIMIENTO, N, 1,  16,  1,   4, nullptr },
        { "costuras",          "COSTURAS POR FRAME",   S_RENDIMIENTO, N, 1,   8,  1,   2, nullptr },
        { "fauna_chunks",      "FAUNA POR FRAME",      S_RENDIMIENTO, N, 1,  16,  1,   4, nullptr },
        { "nubes_hz",          "REFRESCO DE NUBES",    S_RENDIMIENTO, L, 0,   3,  1,   2, NUBES_HZ_E },
        // ---- 3 HUD ----
        { "tamano_hud",        "TAMANO DEL HUD",       S_HUD, P, 75, 200,  5, 150, nullptr },   // PEDIDO: "aumenta de tamano el HUD" (clave nueva: 125 guardado no pisa)
        { "hud_hotbar",        "VER HOTBAR",           S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_barras",        "VER BARRAS",           S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_brujula",       "VER BRUJULA",          S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_termometro",    "VER TERMOMETRO",       S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_aviso",         "AVISO DE RECOGER",     S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_aviso_dormir",  "AVISO DE DORMIR",      S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_guardado",      "AVISO DE GUARDADO",    S_HUD, L,  0,   1,  1,   1, NO_SI },
        { "hud_dano",          "VELO DE DANO",         S_HUD, P,  0, 200, 10, 100, nullptr },
        { "hud_desmayo",       "VELO DE DESMAYO",      S_HUD, P,  0, 100, 10, 100, nullptr },
        // ---- 4 MIRA ----
        { "mira_ver",          "VER MIRA",             S_MIRA, L,  0,   1,  1,   1, NO_SI },
        { "mira_tamano",       "TAMANO",               S_MIRA, N,  2,  20,  1,   5, nullptr },
        { "mira_grosor",       "GROSOR",               S_MIRA, L,  0,   3,  1,   1, GROSOR_E },
        { "mira_hueco",        "HUECO CENTRAL",        S_MIRA, N,  0,  10,  1,   0, nullptr },
        { "mira_punto",        "PUNTO CENTRAL",        S_MIRA, L,  0,   1,  1,   0, NO_SI },
        { "mira_sombra",       "SOMBRA",               S_MIRA, L,  0,   1,  1,   0, NO_SI },
        { "mira_rojo",         "ROJO",                 S_MIRA, N,  0, 255,  5, 255, nullptr },
        { "mira_verde",        "VERDE",                S_MIRA, N,  0, 255,  5, 255, nullptr },
        { "mira_azul",         "AZUL",                 S_MIRA, N,  0, 255,  5, 255, nullptr },
        { "mira_opacidad",     "OPACIDAD",             S_MIRA, P, 10, 100, 10, 100, nullptr },
        // ---- 5 BARRAS ----
        { "barras_ancho",      "ANCHO",                S_BARRAS, N, 150, 400, 10, 260, nullptr },
        { "barras_alto",       "ALTO",                 S_BARRAS, N,  12,  36,  2,  20, nullptr },
        { "barras_separacion", "SEPARACION",           S_BARRAS, N,   0,  20,  1,   7, nullptr },
        { "barras_panel",      "FONDO",                S_BARRAS, P,   0, 100,  5,  50, nullptr },
        { "barras_parpadeo",   "PARPADEO SI QUEDA POCO", S_BARRAS, L, 0,   1,  1,   1, NO_SI },
        { "barras_umbral",     "POCO ES MENOS DE",     S_BARRAS, N,   5,  50,  5,  25, nullptr },
        { "barras_numeros",    "NUMEROS",              S_BARRAS, L,   0,   1,  1,   1, NO_SI },
        { "barras_nombres",    "NOMBRES",              S_BARRAS, L,   0,   1,  1,   1, NO_SI },
        { "barras_estela",     "ESTELA AL BAJAR",      S_BARRAS, L,   0,   1,  1,   1, NO_SI },
        { "barras_marcas",     "MARCAS CADA 25",       S_BARRAS, L,   0,   1,  1,   1, NO_SI },
        // ---- 6 BRUJULA ----
        { "brujula_grados",    "GRADOS A CADA LADO",   S_BRUJULA, N,  30, 150,  5,  75, nullptr },
        { "brujula_ancho",     "ANCHO MAXIMO",         S_BRUJULA, N, 120, 400, 10, 250, nullptr },
        { "brujula_alto",      "ALTO",                 S_BRUJULA, N,  20,  50,  2,  30, nullptr },
        { "brujula_placa",     "FONDO",                S_BRUJULA, P,   0, 100,  5,  55, nullptr },
        { "brujula_borde",     "BORDE",                S_BRUJULA, P,   0, 100,  4,  28, nullptr },
        { "brujula_marcas",    "MARCAS CADA 15",       S_BRUJULA, L,   0,   1,  1,   1, NO_SI },
        { "brujula_intermedios", "NE NO SE SO",        S_BRUJULA, L,   0,   1,  1,   1, NO_SI },
        { "brujula_norte_rojo", "NORTE EN ROJO",       S_BRUJULA, L,   0,   1,  1,   1, NO_SI },
        { "brujula_numero",    "RUMBO EN GRADOS",      S_BRUJULA, L,   0,   1,  1,   1, NO_SI },
        { "brujula_letra",     "TAMANO DE LETRA",      S_BRUJULA, N,   8,  20,  1,  12, nullptr },
        // ---- 7 TERMOMETRO ----
        { "termo_ancho",       "ANCHO",                S_TERMOMETRO, N, 100, 300, 10, 170, nullptr },
        { "termo_alto",        "ALTO",                 S_TERMOMETRO, N,   5,  20,  1,   9, nullptr },
        { "termo_panel",       "FONDO",                S_TERMOMETRO, P,   0, 100,  2,  62, nullptr },
        { "termo_filo",        "BORDE DE COLOR",       S_TERMOMETRO, L,   0,   1,  1,   1, NO_SI },
        { "termo_marcas",      "MARCAS",               S_TERMOMETRO, L,   0,   1,  1,   1, NO_SI },
        { "termo_iconos",      "COPO Y LLAMA",         S_TERMOMETRO, L,   0,   1,  1,   1, NO_SI },
        { "termo_nombre",      "NOMBRE DEL NIVEL",     S_TERMOMETRO, L,   0,   1,  1,   1, NO_SI },
        { "termo_aguja",       "AGUJA",                S_TERMOMETRO, L,   0,   1,  1,   1, NO_SI },
        { "termo_altura",      "ALTURA",               S_TERMOMETRO, N,  40, 200,  2,  74, nullptr },
        { "termo_margen",      "MARGEN DERECHO",       S_TERMOMETRO, N,   0, 100,  2,  30, nullptr },
        // ---- 8 HOTBAR ----
        { "hotbar_casilla",    "TAMANO DE CASILLA",    S_HOTBAR, N,  36,  72,  2,  50, nullptr },
        { "hotbar_separacion", "SEPARACION",           S_HOTBAR, N,   0,  12,  1,   4, nullptr },
        { "hotbar_altura",     "ALTURA DESDE ABAJO",   S_HOTBAR, N,  40, 200,  2,  80, nullptr },
        { "hotbar_fondo",      "FONDO",                S_HOTBAR, P,   0, 100,  5,  70, nullptr },
        { "hotbar_seleccion",  "FONDO DE LA ELEGIDA",  S_HOTBAR, P,   0, 100,  5,  80, nullptr },
        { "hotbar_bordes",     "BORDES",               S_HOTBAR, L,   0,   1,  1,   1, NO_SI },
        { "hotbar_icono",      "TAMANO DEL ICONO",     S_HOTBAR, P,  50, 100,  5,  80, nullptr },
        { "hotbar_numeros",    "NUMERO DE CASILLA",    S_HOTBAR, L,   0,   1,  1,   1, NO_SI },
        { "hotbar_cantidad",   "CANTIDAD",             S_HOTBAR, L,   0,   1,  1,   1, NO_SI },
        { "hotbar_desgaste",   "VIDA DE HERRAMIENTA",  S_HOTBAR, L,   0,   1,  1,   1, NO_SI },
        // ---- 9 PANTALLA ----
        { "parpadeo_ojos",     "PARPADEO",             S_PANTALLA, L,  0,   1,  1,   1, NO_SI },
        { "parpadeo_borde",    "BORDE DEL PARPADO",    S_PANTALLA, P,  0, 300, 10, 100, nullptr },
        { "velo_temperatura",  "VELO DE TEMPERATURA",  S_PANTALLA, P,  0, 200, 10, 100, nullptr },
        { "vineta",            "BORDES OSCUROS",       S_PANTALLA, P,  0, 200, 10, 100, nullptr },
        { "dormir_oscuro",     "NEGRO AL DORMIR",      S_PANTALLA, P,  0, 100, 10, 100, nullptr },
        { "oscuro_guardar",    "FONDO AL GUARDAR",     S_PANTALLA, P,  0, 100,  2,  72, nullptr },
        { "guardado_seg",      "SEGUNDOS DEL AVISO",   S_PANTALLA, N,  1,  10,  1,   3, nullptr },
        { "aviso_dormir_fondo", "FONDO AVISO DORMIR",  S_PANTALLA, P,  0, 100,  5,  55, nullptr },
        { "filtro_textura",    "TEXTURA BAJO EL AGUA", S_PANTALLA, L,  0,   1,  1,   1, NO_SI },
        { "filtro_tinte",      "TINTE BAJO EL AGUA",   S_PANTALLA, L,  0,   1,  1,   1, NO_SI },
        // ---- 10 CAMARA ----
        { "fov",               "CAMPO DE VISION",      S_CAMARA, N, 50, 110,  1,  70, nullptr },
        { "sensibilidad",      "SENSIBILIDAD",         S_CAMARA, P, 25, 300,  5, 100, nullptr },
        { "invertir_y",        "INVERTIR EJE Y",       S_CAMARA, L,  0,   1,  1,   0, NO_SI },
        { "pitch_max",         "INCLINACION MAXIMA",   S_CAMARA, N, 45,  90,  5,  90, nullptr },
        { "suavizado",         "SUAVIZADO DE CAMARA",  S_CAMARA, L,  0,   1,  1,   1, NO_SI },
        { "tiempo_escalon",    "SUAVIDAD EN ESCALON",  S_CAMARA, P,  0, 300, 10, 100, nullptr },
        { "ritmo_postura",     "RITMO DE POSTURA",     S_CAMARA, P, 25, 300, 25, 100, nullptr },
        { "temblor_frio",      "TEMBLOR CON FRIO",     S_CAMARA, P,  0, 200, 10, 100, nullptr },
        { "ondulacion_calor",  "MAREO CON CALOR",      S_CAMARA, P,  0, 200, 10, 100, nullptr },
        { "fov_temperatura",   "VISION CON TEMPERATURA", S_CAMARA, P, 0, 200, 10, 100, nullptr },
        // ---- 11 MOVIMIENTO ----
        { "caminar",           "CAMINAR",              S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "correr",            "CORRER",               S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "agachado",          "AGACHADO",             S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "sigilo",            "SIGILO",               S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "tumbado",           "ARRASTRARSE",          S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "inspeccion",        "INSPECCIONAR",         S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "nadar",             "NADAR",                S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        { "vuelo",             "VOLAR",                S_MOVIMIENTO, P, 50, 300, 10, 100, nullptr },
        { "vuelo_rapido",      "VOLAR RAPIDO",         S_MOVIMIENTO, P, 50, 300, 10, 100, nullptr },
        { "escalera",          "ESCALERA",             S_MOVIMIENTO, P, 50, 200,  5, 100, nullptr },
        // ---- 12 SALTO ----
        { "salto_altura",      "ALTURA DE SALTO",      S_SALTO, P, 50, 250,  5, 100, nullptr },
        { "impulso_correr",    "IMPULSO CORRIENDO",    S_SALTO, P,  0, 300, 10, 100, nullptr },
        { "gravedad",          "GRAVEDAD",             S_SALTO, P, 25, 200,  5, 100, nullptr },
        { "caida_mult",        "GRAVEDAD AL CAER",     S_SALTO, P, 50, 200,  5, 100, nullptr },
        { "caida_max",         "VELOCIDAD TERMINAL",   S_SALTO, P, 25, 200,  5, 100, nullptr },
        { "coyote",            "MARGEN EN EL BORDE",   S_SALTO, P,  0, 300, 10, 100, nullptr },
        { "salto_anticipado",  "SALTO ANTICIPADO",     S_SALTO, P,  0, 300, 10, 100, nullptr },
        { "aceleracion",       "ACELERACION",          S_SALTO, P, 25, 300,  5, 100, nullptr },
        { "friccion",          "FRENADO",              S_SALTO, P, 25, 300,  5, 100, nullptr },
        { "control_aire",      "CONTROL EN EL AIRE",   S_SALTO, P,  0, 300, 10, 100, nullptr },
        // ---- 13 NADO ----
        { "nado_subir",        "IMPULSO AL NADAR",     S_NADO, P, 25, 300,  5, 100, nullptr },
        { "gravedad_agua",     "HUNDIRSE",             S_NADO, P,  0, 300, 10, 100, nullptr },
        { "acel_agua",         "RESPUESTA EN EL AGUA", S_NADO, P, 25, 300,  5, 100, nullptr },
        { "freno_agua",        "FRENO DEL AGUA",       S_NADO, P, 25, 300,  5, 100, nullptr },
        { "vadeo_freno",       "FRENO AL VADEAR",      S_NADO, P,  0, 180, 10, 100, nullptr },
        { "corriente",         "ARRASTRE DE CORRIENTE", S_NADO, P, 0, 200, 10, 100, nullptr },
        { "escalon",           "ALTURA DE ESCALON",    S_NADO, P, 50, 115,  5, 100, nullptr },
        { "agua_tiempo",       "TIEMPO PARA EL AGUA",  S_NADO, P, 25, 400, 25, 100, nullptr },
        { "oleaje",            "OLEAJE",               S_NADO, P,  0, 300, 10, 100, nullptr },
        { "espuma",            "ESPUMA",               S_NADO, L,  0,   1,  1,   1, NO_SI },
        // ---- 14 SONIDO ----
        { "volumen_general",   "VOLUMEN GENERAL",      S_SONIDO, P,  0, 150,  5, 100, nullptr },
        { "musica_volumen",    "VOLUMEN DE MUSICA",    S_SONIDO, P,  0, 200, 10, 100, nullptr },
        { "musica",            "MUSICA",               S_SONIDO, L,  0,   1,  1,   1, NO_SI },
        { "musica_dormido",    "MUSICA AL DORMIR",     S_SONIDO, L,  0,   1,  1,   0, NO_SI },
        { "musica_menu",       "MUSICA EN MENUS",      S_SONIDO, L,  0,   1,  1,   0, NO_SI },
        { "clic_volumen",      "VOLUMEN DEL CLIC",     S_SONIDO, P,  0, 200, 10, 100, nullptr },
        { "clic",              "CLIC DE BOTONES",      S_SONIDO, L,  0,   1,  1,   1, NO_SI },
        { "golpes_volumen",    "GOLPES Y BLOQUES",     S_SONIDO, P,  0, 200, 10, 100, nullptr },
        { "horno_volumen",     "VOLUMEN DEL HORNO",    S_SONIDO, P,  0, 140, 10, 100, nullptr },
        { "silencio_sin_foco", "SILENCIO EN 2 PLANO",  S_SONIDO, L,  0,   1,  1,   0, NO_SI },
        // ---- 15 PASOS ----
        { "pasos_caminar",     "AL CAMINAR",           S_PASOS, P,  0, 200, 10, 100, nullptr },
        { "pasos_correr",      "AL CORRER",            S_PASOS, P,  0, 200, 10, 100, nullptr },
        { "pasos_agachado",    "AGACHADO",             S_PASOS, P,  0, 200, 10, 100, nullptr },
        { "pasos_aterrizaje",  "AL ATERRIZAR",         S_PASOS, P,  0, 200, 10, 100, nullptr },
        { "zancada",           "LARGO DE ZANCADA",     S_PASOS, P, 50, 200, 10, 100, nullptr },
        { "zancada_correr",    "ZANCADA CORRIENDO",    S_PASOS, P, 50, 200, 10, 100, nullptr },
        { "zancada_agachado",  "ZANCADA AGACHADO",     S_PASOS, P, 50, 200, 10, 100, nullptr },
        { "pasos_tono",        "TONO",                 S_PASOS, P, 50, 150,  5, 100, nullptr },
        { "pasos_variacion",   "VARIEDAD",             S_PASOS, P,  0, 300, 10, 100, nullptr },
        { "caida_que_suena",   "CAIDA QUE SUENA",      S_PASOS, P, 25, 300, 25, 100, nullptr },
        // ---- 16 AMBIENTE ----
        { "viento_son",        "VIENTO",               S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "corriente_son",     "RIOS",                 S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "olas_son",          "OLAS",                 S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "hojas_son",         "HOJAS",                S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "pajaros",           "PAJAROS",              S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "grillos",           "GRILLOS",              S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "lluvia_son",        "LLUVIA",               S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "granizo_son",       "GRANIZO",              S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "truenos",           "TRUENOS",              S_AMBIENTE, P, 0, 200, 10, 100, nullptr },
        { "horno_distancia",   "HORNO SE OYE A",       S_AMBIENTE, P, 25, 300, 25, 100, nullptr },
        // ---- 17 CLIMA ----
        { "clima_fijo",        "CLIMA",                S_CLIMA, L,  0,  13,  1,   0, CLIMA_E },
        { "lluvia",            "CANTIDAD DE LLUVIA",   S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "granizo",           "CANTIDAD DE GRANIZO",  S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "nieve",             "CANTIDAD DE NIEVE",    S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "polvo",             "CANTIDAD DE POLVO",    S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "viento",            "FUERZA DEL VIENTO",    S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "niebla_clima",      "NIEBLA DEL CLIMA",     S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "rayos",             "RAYOS",                S_CLIMA, P,  0, 300, 10, 100, nullptr },
        { "nublado",           "NUBOSIDAD",            S_CLIMA, P,  0, 200, 10, 100, nullptr },
        { "destello",          "DESTELLO DE RAYOS",    S_CLIMA, P,  0, 100, 10, 100, nullptr },
        // ---- 18 CIELO ----
        { "estrellas",         "BRILLO DE ESTRELLAS",  S_CIELO, P,  0, 200, 10, 100, nullptr },
        { "estrellas_tam",     "TAMANO DE ESTRELLAS",  S_CIELO, P, 50, 300, 10, 100, nullptr },
        { "titileo",           "TITILEO",              S_CIELO, P,  0, 200, 10, 100, nullptr },
        { "via_lactea",        "VIA LACTEA",           S_CIELO, P,  0, 300, 10, 100, nullptr },
        { "fugaces",           "ESTRELLAS FUGACES",    S_CIELO, L,  0,   1,  1,   1, NO_SI },
        { "sol_tam",           "TAMANO DEL SOL",       S_CIELO, P, 50, 200, 10, 100, nullptr },
        { "luna_tam",          "TAMANO DE LA LUNA",    S_CIELO, P, 50, 200, 10, 100, nullptr },
        { "halo_sol",          "HALO DEL SOL",         S_CIELO, P,  0, 200, 10, 100, nullptr },
        { "halo_luna",         "HALO DE LA LUNA",      S_CIELO, P,  0, 200, 10, 100, nullptr },
        { "nubes",             "VER NUBES",            S_CIELO, L,  0,   1,  1,   1, NO_SI },
        // ---- 19 PRECIPITACION ----
        { "gotas",             "GOTAS DE LLUVIA",      S_PRECIPITACION, P,  0, 200, 10, 100, nullptr },
        { "bolas_granizo",     "BOLAS DE GRANIZO",     S_PRECIPITACION, P,  0, 200, 10, 100, nullptr },
        { "copos",             "COPOS DE NIEVE",       S_PRECIPITACION, P,  0, 200, 10, 100, nullptr },
        { "granos_polvo",      "GRANOS DE POLVO",      S_PRECIPITACION, P,  0, 200, 10, 100, nullptr },
        { "caida_velocidad",   "VELOCIDAD DE CAIDA",   S_PRECIPITACION, P, 50, 200, 10, 100, nullptr },
        { "gota_largo",        "LARGO DE LA GOTA",     S_PRECIPITACION, P, 25, 300, 25, 100, nullptr },
        { "gotas_opacidad",    "OPACIDAD",             S_PRECIPITACION, P, 10, 150, 10, 100, nullptr },
        { "deriva",            "ARRASTRE DEL VIENTO",  S_PRECIPITACION, P,  0, 300, 10, 100, nullptr },
        { "meceo_nieve",       "VAIVEN DE LA NIEVE",   S_PRECIPITACION, P,  0, 300, 10, 100, nullptr },
        { "gotas_noche",       "SE VEN DE NOCHE",      S_PRECIPITACION, P,  0, 100,  5,  25, nullptr },
        // ---- 20 DORMIR ----
        { "duracion_sueno",    "DURACION DEL SUENO",   S_DORMIR, P, 30, 300, 10, 100, nullptr },
        { "sueno_minimo",      "SUENO QUE CUENTA",     S_DORMIR, P, 20, 200, 10, 100, nullptr },
        { "bajada_camara",     "BAJADA DE CAMARA",     S_DORMIR, P, 25, 300, 25, 100, nullptr },
        { "inclinacion",       "MIRAR ARRIBA AL TUMBARSE", S_DORMIR, P, 0, 120, 10, 100, nullptr },
        { "fundido_inicio",    "EMPIEZA A OSCURECER",  S_DORMIR, P,  0, 300, 10, 100, nullptr },
        { "fundido_fin",       "NEGRO DEL TODO",       S_DORMIR, P, 25, 200, 25, 100, nullptr },
        { "hora_despertar",    "HORA DE DESPERTAR",    S_DORMIR, N,  4,  11,  1,   7, nullptr },
        { "hora_temprano",     "DESPERTAR CORTADO",    S_DORMIR, L,  0,   6,  1,   3, HORA_TEMPRANO_E },
        { "siesta",            "SIESTA",               S_DORMIR, P, 25, 300, 25, 100, nullptr },
        { "siesta_corta",      "SIESTA CORTADA",       S_DORMIR, P, 25, 300, 25, 100, nullptr },
        // ---- 21 VIDA ----
        { "caida_libre",       "ALTURA SIN DANO",      S_VIDA, P, 50, 300, 10, 100, nullptr },
        { "dano_caida",        "DANO POR CAIDA",       S_VIDA, P,  0, 300, 10, 100, nullptr },
        { "aire",              "AIRE BAJO EL AGUA",    S_VIDA, P, 25, 400, 25, 100, nullptr },
        { "ahogo",             "DANO POR AHOGO",       S_VIDA, P,  0, 300, 10, 100, nullptr },
        { "lava",              "DANO DE LAVA",         S_VIDA, P,  0, 300, 10, 100, nullptr },
        { "fuego",             "DANO DE FUEGO",        S_VIDA, P,  0, 300, 10, 100, nullptr },
        { "espera_curar",      "ESPERA PARA CURAR",    S_VIDA, P,  0, 300, 10, 100, nullptr },
        { "curacion",          "CURACION",             S_VIDA, P,  0, 500, 25, 100, nullptr },
        { "cura_dormido",      "CURA DURMIENDO",       S_VIDA, P,  0, 500, 25, 100, nullptr },
        { "dano_recibido",     "DANO RECIBIDO",        S_VIDA, P,  0, 300, 10, 100, nullptr },
        // ---- 22 ENERGIA ----
        { "gasto_correr",      "GASTO AL CORRER",      S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "gasto_nadar",       "GASTO AL NADAR",       S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "gasto_golpear",     "GASTO AL GOLPEAR",     S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "gasto_salto",       "GASTO AL SALTAR",      S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "recarga_parado",    "RECARGA PARADO",       S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "recarga_dormido",   "RECARGA DURMIENDO",    S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "recarga_sigilo",    "RECARGA CON SIGILO",   S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "energia_curar",     "ENERGIA PARA CURAR",   S_ENERGIA, P,  0, 300, 10, 100, nullptr },
        { "energia_correr",    "ENERGIA PARA CORRER",  S_ENERGIA, P,  0, 500, 25, 100, nullptr },
        { "recuperar_aire",    "RECUPERAR EL AIRE",    S_ENERGIA, P, 25, 400, 25, 100, nullptr },
        // ---- 23 TEMPERATURA ----
        { "temp_rapidez",      "RAPIDEZ DEL CUERPO",   S_TEMPERATURA, P, 25, 400, 25, 100, nullptr },
        { "temp_mojado",       "FRIO AL ESTAR MOJADO", S_TEMPERATURA, P,  0, 300, 10, 100, nullptr },
        { "temp_secado",       "SECADO",               S_TEMPERATURA, P, 25, 400, 25, 100, nullptr },
        { "temp_fuego",        "CALOR DEL FUEGO",      S_TEMPERATURA, P,  0, 300, 10, 100, nullptr },
        { "temp_altura",       "FRIO DE LA MONTANA",   S_TEMPERATURA, P,  0, 300, 10, 100, nullptr },
        { "temp_lluvia",       "FRIO DE LLUVIA Y VIENTO", S_TEMPERATURA, P, 0, 300, 10, 100, nullptr },
        { "temp_agua",         "FRIO DEL AGUA",        S_TEMPERATURA, P,  0, 300, 10, 100, nullptr },
        { "temp_moverse",      "CALOR AL MOVERSE",     S_TEMPERATURA, P,  0, 300, 10, 100, nullptr },
        { "temp_dano",         "DANO POR FRIO O CALOR", S_TEMPERATURA, P, 0, 300, 10, 100, nullptr },
        { "temp_extremo",      "UMBRAL EXTREMO",       S_TEMPERATURA, P, 50, 110,  5, 100, nullptr },
        // ---- 24 MINADO ----
        { "velocidad_minado",  "RAPIDEZ AL PICAR",     S_MINADO, P, 25, 500, 25, 100, nullptr },
        { "ritmo_colocar",     "RAPIDEZ AL COLOCAR",   S_MINADO, P, 25, 400, 25, 100, nullptr },
        { "alcance_fauna",     "ALCANCE A ANIMALES",   S_MINADO, P, 50, 200, 10, 100, nullptr },
        { "cobre_rapidez",     "VENTAJA DEL METAL",    S_MINADO, P,  0, 300, 10, 100, nullptr },
        { "grietas",           "GRIETAS AL PICAR",     S_MINADO, L,  0,   1,  1,   1, NO_SI },
        { "contorno",          "CONTORNO DEL BLOQUE",  S_MINADO, L,  0,   1,  1,   1, NO_SI },
        { "contorno_opacidad", "OPACIDAD DEL CONTORNO", S_MINADO, P, 0, 200, 10, 100, nullptr },
        { "contorno_grosor",   "GROSOR DEL CONTORNO",  S_MINADO, L,  0,   3,  1,   1, GROSOR_E },
        { "vista_pieza",       "VISTA DE LA PIEZA",    S_MINADO, L,  0,   1,  1,   1, NO_SI },
        { "vista_pieza_opacidad", "OPACIDAD DE LA VISTA", S_MINADO, P, 10, 100, 5, 55, nullptr },
        // ---- 25 PARTICULAS ----
        { "part_romper",       "AL ROMPER",            S_PARTICULAS, P,  0, 200, 10, 100, nullptr },
        { "part_minar",        "AL PICAR",             S_PARTICULAS, P,  0, 300, 10, 100, nullptr },
        { "part_vida",         "DURACION",             S_PARTICULAS, P, 25, 300, 25, 100, nullptr },
        { "part_tamano",       "TAMANO",               S_PARTICULAS, P, 25, 300, 25, 100, nullptr },
        { "part_gravedad",     "GRAVEDAD",             S_PARTICULAS, P,  0, 200, 10, 100, nullptr },
        { "part_impulso",      "IMPULSO",              S_PARTICULAS, P,  0, 300, 10, 100, nullptr },
        { "part_color",        "VARIEDAD DE COLOR",    S_PARTICULAS, P,  0, 200, 10, 100, nullptr },
        { "part_max",          "MAXIMO A LA VEZ",      S_PARTICULAS, L,  0,   4,  1,   4, PART_MAX_E },
        { "hojas_secas",       "HOJAS CON EL VIENTO",  S_PARTICULAS, L,  0,   1,  1,   1, NO_SI },
        { "salpicadura",       "SALPICADURAS",         S_PARTICULAS, P,  0, 200, 10, 100, nullptr },
        // ---- 26 MUNDO ----
        { "velocidad_tiempo",  "PASO DEL TIEMPO",      S_MUNDO, L,  0,   5,  1,   3, TIEMPO_E },
        { "noches",            "NOCHES",               S_MUNDO, L,  0,   2,  1,   0, NOCHES_E },
        { "hora_inicio",       "HORA EN MUNDO NUEVO",  S_MUNDO, N,  0,  23,  1,   7, nullptr },
        { "autoguardado",      "AUTOGUARDADO",         S_MUNDO, L,  0,   5,  1,   2, AUTOGUARDADO_E },
        { "pasto_muere",       "PASTO SIN LUZ MUERE",  S_MUNDO, P, 25, 400, 25, 100, nullptr },
        { "hojas_pudrir",      "HOJAS SE PUDREN",      S_MUNDO, P, 25, 400, 25, 100, nullptr },
        { "tiras_desbabar",    "TIRAS SE DESBABAN",    S_MUNDO, P, 25, 400, 25, 100, nullptr },
        { "penca_secar",       "PENCAS SE SECAN",      S_MUNDO, P, 25, 400, 25, 100, nullptr },
        { "aguamiel",          "AGUAMIEL TARDA",       S_MUNDO, P, 25, 400, 25, 100, nullptr },
        { "tunas",             "TUNAS MADURAN",        S_MUNDO, P, 25, 400, 25, 100, nullptr },
        // ---- 27 FAUNA ----
        { "radio_animales",    "RADIO DE ANIMALES",    S_FAUNA, P, 50, 200, 10, 100, nullptr },
        { "lod_cerca",         "DETALLE CERCA",        S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "lod_medio",         "DETALLE MEDIO",        S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "lod_lejos",         "DETALLE LEJOS",        S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "dano_animales",     "DANO DE ANIMALES",     S_FAUNA, P,  0, 300, 10, 100, nullptr },
        { "poblacion",         "POBLACION",            S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "decision",          "TIEMPO PARA DECIDIR",  S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "deambular",         "RADIO DE PASEO",       S_FAUNA, P, 25, 300, 25, 100, nullptr },
        { "confianza",         "DISTANCIA DE CONFIANZA", S_FAUNA, P, 25, 175, 25, 100, nullptr },
        { "embestida",         "ALCANCE DE EMBESTIDA", S_FAUNA, P, 50, 200, 10, 100, nullptr },
        // ---- 28 PECARIES ----
        { "pec_andar",         "AL ANDAR",             S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_trotar",        "AL TROTAR",            S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_huir",          "AL HUIR",              S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_giro",          "GIRO",                 S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_aceleracion",   "ACELERACION",          S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_distancia_huida", "DISTANCIA DE HUIDA", S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_alarma",        "RADIO DE ALARMA",      S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_alerta",        "TIEMPO DE ALERTA",     S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_defensa",       "TIEMPO DE DEFENSA",    S_PECARIES, P, 25, 300, 25, 100, nullptr },
        { "pec_crias",         "PROTEGE CRIAS A",      S_PECARIES, P, 25, 300, 25, 100, nullptr },
        // ---- 29 TECLAS ----
        { "t_adelante",        "ADELANTE",             S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_W, TECLAS_E },
        { "t_atras",           "ATRAS",                S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_S, TECLAS_E },
        { "t_izquierda",       "IZQUIERDA",            S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_A, TECLAS_E },
        { "t_derecha",         "DERECHA",              S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_D, TECLAS_E },
        { "t_saltar",          "SALTAR",               S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_ESPACIO, TECLAS_E },
        { "t_inventario",      "INVENTARIO",           S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_E, TECLAS_E },
        { "t_soltar",          "SOLTAR",               S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_Q, TECLAS_E },
        { "t_recoger",         "RECOGER",              S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_F, TECLAS_E },
        { "t_gesto",           "GESTO",                S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_G, TECLAS_E },
        { "t_dormir",          "DORMIR",               S_TECLAS, L, 0, NUM_TECLAS - 1, 1, K_Z, TECLAS_E },
        // ---- 30 ATAJOS ----
        { "t_volar",           "VOLAR EN CREATIVO",    S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_V, TECLAS_E },
        { "t_recargar",        "RECARGAR CHUNKS",      S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_R, TECLAS_E },
        { "t_pantalla",        "PANTALLA COMPLETA",    S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F11, TECLAS_E },
        { "t_ocultar_hud",     "OCULTAR EL HUD",       S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F1, TECLAS_E },
        { "t_depurar",         "DEPURAR JUGADOR",      S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F3, TECLAS_E },
        { "t_hitbox",          "CAJA DEL JUGADOR",     S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F4, TECLAS_E },
        { "t_hotbar_debug",    "DIAGNOSTICO HOTBAR",   S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F6, TECLAS_E },
        { "t_rendimiento",     "PANEL DE RENDIMIENTO", S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F7, TECLAS_E },
        { "t_agua",            "INSPECTOR DE AGUA",    S_ATAJOS, L, 0, NUM_TECLAS - 1, 1, K_F8, TECLAS_E },
        { "doble_toque",       "DOBLE TOQUE CORRE",    S_ATAJOS, L, 0,   3,  1,   2, DOBLE_TOQUE_E },
        // ---- 31 DEPURACION ----
        { "dbg_hitbox",        "CAJA DEL JUGADOR",     S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_velocidad",     "VECTOR DE VELOCIDAD",  S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_normales",      "NORMALES DE CHOQUE",   S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_direccion",     "DIRECCION DE MARCHA",  S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_estado",        "ESTADO DEL JUGADOR",   S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_rendimiento",   "PANEL DE RENDIMIENTO", S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_agua",          "INSPECTOR DE AGUA",    S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "dbg_hotbar",        "DIAGNOSTICO HOTBAR",   S_DEPURACION, L, 0, 1, 1, 0, NO_SI },
        { "log_lento",         "AVISO DE FRAME LENTO", S_DEPURACION, L, 0, 3, 1, 2, LOG_LENTO_E },
        { "log_fps",           "REGISTRO DE FPS",      S_DEPURACION, L, 0, 1, 1, 1, NO_SI },
    };
    return D[id];
}

inline const char* nombreSeccion(int s) {
    static const char* const S[NUM_SECCIONES] = {
        "IMAGEN", "RENDER", "RENDIMIENTO", "HUD", "MIRA", "BARRAS", "BRUJULA", "TERMOMETRO",
        "HOTBAR", "PANTALLA", "CAMARA", "MOVIMIENTO", "SALTO", "NADO", "SONIDO", "PASOS",
        "AMBIENTE", "CLIMA", "CIELO", "PRECIPITACION", "DORMIR", "VIDA", "ENERGIA", "TEMPERATURA",
        "MINADO", "PARTICULAS", "MUNDO", "FAUNA", "PECARIES", "TECLAS", "ATAJOS", "DEPURACION",
    };
    return s >= 0 && s < NUM_SECCIONES ? S[s] : "";
}

// La opcion k (0..9) de la seccion s, y al reves.
inline int opcionDeSeccion(int s, int k) { return s * POR_SECCION + k; }
inline int seccionDe(int id) { return id / POR_SECCION; }
inline int posicionEnSeccion(int id) { return id >= 0 && id < NUM ? id % POR_SECCION : -1; }

inline int acotar(int id, int v) {
    const Def& d = def(id);
    return v < d.min ? d.min : (v > d.max ? d.max : v);
}

struct Valores {
    int v[NUM];
    Valores() { for (int i = 0; i < NUM; ++i) v[i] = def(i).porDefecto; }
    int operator[](int id) const { return v[id]; }
    void poner(int id, int valor) { v[id] = acotar(id, valor); }

    // Las flechas: un paso, y las listas dan la vuelta.
    void siguiente(int id) {
        const Def& d = def(id);
        if (d.tipo == LISTA) v[id] = v[id] >= d.max ? d.min : v[id] + 1;
        else poner(id, v[id] + d.paso);
    }
    void anterior(int id) {
        const Def& d = def(id);
        if (d.tipo == LISTA) v[id] = v[id] <= d.min ? d.max : v[id] - 1;
        else poner(id, v[id] - d.paso);
    }
    // Arrastrar: t de 0 a 1 sobre la barra, redondeado al paso.
    void ponerFraccion(int id, float t) {
        const Def& d = def(id);
        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        const int pasos = (d.max - d.min) / d.paso;
        poner(id, d.min + (int)(t * pasos + 0.5f) * d.paso);
    }
    float fraccion(int id) const {
        const Def& d = def(id);
        return d.max == d.min ? 0.0f : (float)(v[id] - d.min) / (float)(d.max - d.min);
    }

    std::string texto(int id) const {
        const Def& d = def(id);
        if (d.tipo == LISTA) return d.etiquetas[v[id] - d.min];
        if (d.tipo == PORCENTAJE) return std::to_string(v[id]) + "%";
        return std::to_string(v[id]);
    }
};

// --- Lo que significa cada valor, para el motor ---

// Un porcentaje como factor (100 % = 1) y un SI/NO como bool.
inline float f(const Valores& o, int id) { return (float)o[id] / 100.0f; }
inline bool si(const Valores& o, int id) { return o[id] != 0; }
inline bool muestra(const Valores& o, int id) { return o[id] != 0; }

inline float escalaHud(const Valores& o) { return f(o, ESCALA_HUD); }

inline int limiteFps(const Valores& o) {           // 0 = sin limite
    static const int L_[] = { 60, 90, 120, 144, 200, 240, 300, 360, 500, 1000, 0 };
    return L_[o[VELOCIDAD_RENDER]];
}
inline int fpsEnPausa(const Valores& o) {          // 0 = el mismo que jugando
    static const int F[] = { 0, 30, 60 };
    return F[o[FPS_EN_PAUSA]];
}
inline int hzAnimales(const Valores& o) {          // 0 = cada frame
    static const int H[] = { 20, 30, 60, 0 };
    return H[o[FLUIDEZ_ANIMALES]];
}
inline int fpsMinimo(const Valores& o) {
    static const int F[] = { 30, 45, 60, 90, 100, 120 };
    return F[o[FPS_MINIMO]];
}
inline int pasosDeLuz(const Valores& o) {          // escalones del dia a la noche
    static const int P_[] = { 8, 16, 32, 64 };
    return P_[o[SUAVIDAD_LUZ]];
}
inline float factorVelocidad(int nivel) {          // BAJA, NORMAL, ALTA
    static const float F[] = { 0.5f, 1.0f, 2.0f };
    return F[nivel];
}
inline float radioAnimalesChunks(const Valores& o) {
    static const float R[] = { 3.0f, 5.0f, 8.0f };
    return R[o[DETALLE]] * f(o, RADIO_ANIMALES);
}
inline float planoCercano(const Valores& o) {
    static const float C[] = { 0.02f, 0.05f, 0.10f, 0.20f };
    return C[o[PLANO_CERCANO]];
}
inline float grosorLinea(int indice) {             // FINA, NORMAL, GRUESA, MUY GRUESA
    static const float G[] = { 1.0f, 1.5f, 2.5f, 3.5f };
    return G[indice < 0 ? 0 : (indice > 3 ? 3 : indice)];
}
inline double nubesCadaS(const Valores& o) {
    static const double S_[] = { 0.5, 0.25, 0.125, 0.0625 };
    return S_[o[NUBES_HZ]];
}
// -1 = el clima de siempre; si no, el tipo de Clima.h que se queda fijo.
inline int climaFijo(const Valores& o) { return o[CLIMA_FIJO] - 1; }
// Lo que corre el reloj del mundo respecto a lo normal.
inline double velocidadTiempo(const Valores& o) {
    static const double V[] = { 0.0, 0.25, 0.5, 1.0, 2.0, 4.0 };
    return V[o[VELOCIDAD_TIEMPO]];
}
inline double factorNoches(const Valores& o) {     // de noche el reloj va x1, x2 o x4
    static const double V[] = { 1.0, 2.0, 4.0 };
    return V[o[NOCHES]];
}
inline float autoguardadoSeg(const Valores& o) {   // 0 = nunca
    static const float S_[] = { 0.0f, 15.0f, 30.0f, 60.0f, 120.0f, 300.0f };
    return S_[o[AUTOGUARDADO]];
}
inline size_t maxParticulas(const Valores& o) {    // 0 = sin limite
    static const size_t M[] = { 250, 500, 1000, 2000, 0 };
    return M[o[PART_MAX]];
}
inline double dobleToque(const Valores& o) {       // la ventana del doble toque, s
    static const double D[] = { 0.0, 0.25, 0.35, 0.50 };
    return D[o[DOBLE_TOQUE]];
}
inline double umbralFrameLento(const Valores& o) { // 0 = no avisar
    static const double U[] = { 0.0, 0.05, 0.10, 0.20 };
    return U[o[LOG_LENTO]];
}
// Las horas de despertar: lo que se suma a las de Dormir.h (7 y 5,5).
inline double horaDespertarExtra(const Valores& o) { return (double)o[HORA_DESPERTAR] - 7.0; }
inline double horaTempranoExtra(const Valores& o) { return 4.0 + 0.5 * o[HORA_TEMPRANO] - 5.5; }
inline int tecla(const Valores& o, int id) { return codigoTecla(o[id]); }

// La luz del shader del terreno.
struct LuzShader {
    float brillo, luzMinima, gamma, intensidad, saturacion;
};
inline LuzShader luzShader(const Valores& o) {
    LuzShader l;
    l.brillo = o[BRILLO] / 100.0f;
    l.intensidad = o[INTENSIDAD_LUZ] / 100.0f;
    l.saturacion = o[SATURACION] / 100.0f;
    // OSCURIDAD 50 deja la luz como esta. Por debajo levanta las sombras (un
    // suelo de luz de hasta 0,3); por encima las hunde (gamma hasta 1,8).
    const int osc = o[OSCURIDAD];
    l.luzMinima = osc < 50 ? (50 - osc) / 50.0f * 0.30f : 0.0f;
    l.gamma = osc > 50 ? 1.0f + (osc - 50) / 50.0f * 0.8f : 1.0f;
    return l;
}

// Donde empieza la niebla, en fraccion del radio. -1 = sin niebla, 0 = el de la
// barra de distancia, sin tocar.
inline float inicioNiebla(const Valores& o) {
    switch (o[DIFUMINADO]) {
        case 0:  return -1.0f;
        case 1:  return 0.85f;
        case 3:  return 0.45f;
        default: return 0.0f;
    }
}

// --- Guardar y cargar: clave=valor, una por linea ---
// La distancia no va aqui: se guarda con cada mundo, como siempre.

inline bool guardar(const Valores& o, const std::string& ruta) {
    std::ofstream f_(ruta, std::ios::trunc);
    if (!f_) return false;
    for (int i = 0; i < NUM; ++i)
        if (i != DISTANCIA) f_ << def(i).clave << "=" << o[i] << "\n";
    return (bool)f_;
}

// Lo que falte o este mal se queda con su valor por defecto.
inline bool cargar(Valores& o, const std::string& ruta) {
    std::ifstream f_(ruta);
    if (!f_) return false;
    std::string linea;
    while (std::getline(f_, linea)) {
        const size_t igual = linea.find('=');
        if (igual == std::string::npos) continue;
        const std::string clave = linea.substr(0, igual);
        int valor = 0;
        if (std::sscanf(linea.c_str() + igual + 1, "%d", &valor) != 1) continue;
        for (int i = 0; i < NUM; ++i)
            if (i != DISTANCIA && clave == def(i).clave) o.poner(i, valor);
    }
    return true;
}

} // namespace Opciones
