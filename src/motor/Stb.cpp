// ============================================================================
// ⭐ STB_IMAGE: LA IMPLEMENTACION, EN UN SOLO SITIO
// ============================================================================
// PEDIDO: "refina la estructura del motor para que sea mas compacto y
// eficiente". Con el motor partido en varios .cpp, la implementacion de
// stb_image (unas 7 000 lineas de C) no puede ir en la cabecera comun: se
// compilaria una vez por modulo y el enlazador veria los simbolos repetidos.
// Va aqui, una sola vez; Motor.h solo trae las declaraciones.
#define STB_IMAGE_IMPLEMENTATION
#include "../../external/stb_image.h"
