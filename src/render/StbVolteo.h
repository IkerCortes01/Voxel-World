#pragma once

// ============================================================================
// ⭐ EL VOLTEO DE STB, SIEMPRE DEL HILO QUE CARGA (2026-12-22)
// ============================================================================
// PEDIDO: "mejora la calidad" -> arreglar el bug latente de los cargadores que
// usaban stbi_set_flip_vertically_on_load (el GLOBAL).
//
// COMO DECIDE STB SI VOLTEA (external/stb/stb_image.h, linea ~1131):
//
//     voltear = (este hilo llamo alguna vez a ..._thread) ? el valor del hilo
//                                                         : el global
//
// y la marca "este hilo llamo" NO se borra nunca. Dos consecuencias, las dos
// reales en este motor:
//
//   1. EN EL HILO PRINCIPAL EL GLOBAL DEJA DE CONTAR. El cesped 3D (al primer
//      cuadro dentro del mundo) y el atlas del pecari ponen el valor DEL HILO.
//      Desde ese momento un `stbi_set_flip_vertically_on_load(false)` en el
//      principal no hace nada: la imagen que se queria al derecho sale
//      VOLTEADA. MEDIDO (2026-12-21): asi se volteaba el atlas del pecari. Lo
//      mismo les pasaba, segun lo que se cargara antes, a la textura y a la
//      silueta de los items 3D, al boton del libro y a los GIF.
//   2. EN OTRO HILO, EL GLOBAL ES DE TODOS. Cambiarlo desde un hilo de carga
//      voltea (o deja de voltear) la imagen que el principal este decodificando
//      en ese mismo instante.
//
// LA REGLA: se pone SIEMPRE el valor del hilo, se carga y se deja en 1.
// 1 es el valor de reposo del motor (el global vale 1 todo el tiempo: cada
// `false` iba seguido de su `true`), asi que dejar el hilo en 1 equivale a lo
// de antes para todo lo que se carga volteado, y lo que se pide al derecho
// sale al derecho en cualquier hilo y a cualquier hora.
//
// COSTE: cero. Son dos escrituras de una variable thread_local por imagen.
// ============================================================================

// Solo las declaraciones (la implementacion la pone main.cpp; en las pruebas,
// test_items_sueltos.cpp). OJO: la IMPLEMENTACION de stb_image va FUERA de su
// guarda, asi que si quien incluye ya lo trajo (con STB_IMAGE_IMPLEMENTATION
// puesto) no se vuelve a incluir: saldria todo definido dos veces.
#ifndef STBI_INCLUDE_STB_IMAGE_H
#include "stb/stb_image.h"
#endif

namespace StbVolteo {

// El valor de reposo del motor: OpenGL cuenta las filas de abajo arriba.
constexpr int REPOSO = 1;

// Deja el volteo de ESTE hilo en el valor de reposo. Para quien llama a otra
// funcion de stb (o a Predecod) que lee el volteo del hilo.
inline void reposo() { stbi_set_flip_vertically_on_load_thread(REPOSO); }

// El GLOBAL, a su valor de reposo. Se llama UNA vez al arrancar (main.cpp,
// antes de la primera imagen) y no se vuelve a tocar: lo leen solo los hilos
// que nunca pusieron el suyo, y para ellos sigue valiendo lo de siempre.
inline void iniciarGlobal() { stbi_set_flip_vertically_on_load(REPOSO); }

// stbi_load con el volteo pedido, solo para este hilo, y el hilo de vuelta en
// el reposo.
inline unsigned char* cargar(const char* ruta, int* w, int* h, int* canales,
                             int canalesPedidos, bool voltear) {
    stbi_set_flip_vertically_on_load_thread(voltear ? 1 : 0);
    unsigned char* px = stbi_load(ruta, w, h, canales, canalesPedidos);
    reposo();
    return px;
}

// Lo mismo para un GIF animado en memoria (todos sus cuadros).
inline unsigned char* cargarGif(const unsigned char* datos, int tam, int** retardos,
                                int* w, int* h, int* cuadros, int* canales,
                                int canalesPedidos, bool voltear) {
    stbi_set_flip_vertically_on_load_thread(voltear ? 1 : 0);
    unsigned char* px = stbi_load_gif_from_memory(datos, tam, retardos, w, h, cuadros,
                                                  canales, canalesPedidos);
    reposo();
    return px;
}

} // namespace StbVolteo
