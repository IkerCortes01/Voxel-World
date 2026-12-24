// ============================================================================
// ⭐ LA VERSION DEL JUEGO, EN SU PROPIO ARCHIVO
// ============================================================================
// PEDIDO: "refines la estructura del motor para que sea mas compacto y
// eficiente". Version.h lo regenera CMake en CADA build y lleva la hora del
// build (GAME_BUILD_DATE, al minuto), asi que cambia casi siempre. MEDIDO:
// con el motor partido, cualquier build -- aunque no se hubiera tocado nada
// -- recompilaba main.cpp, Entrada.cpp y Menus.cpp solo por incluirlo (y
// antes, el main.cpp entero de ~68 700 lineas). Ahora solo lo incluye este
// archivo de diez lineas; el resto pregunta por la version con dos funciones.
// ============================================================================
#include "Version.h"   // generado por CMake en cada build (versión desde git)

// El valor bueno viene de Version.h. Esto es solo la red por si alguien
// compila sin CMake: mantenerlo al dia evita que un binario asi mienta sobre
// su version.
#ifndef GAME_VERSION_STRING
#define GAME_VERSION_STRING "260822a"
#endif
#ifndef GAME_BUILD_DATE
#define GAME_BUILD_DATE __DATE__
#endif

const char* versionDelJuego() { return GAME_VERSION_STRING; }
const char* fechaDelBuild()   { return GAME_BUILD_DATE; }
