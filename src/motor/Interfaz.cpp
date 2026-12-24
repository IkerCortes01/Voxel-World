// ============================================================================
// ⭐ INTERFAZ -- TEXTO, CATALOGO, LIBRO DE RECETAS, REFINERIA Y HORNO
// ============================================================================
// Parte del motor (ver Motor.h). PEDIDO: "refines la estructura del motor
// para que sea mas compacto y eficiente": el codigo es el mismo de antes,
// movido tal cual desde el main.cpp unico.
// ============================================================================
#include "../Motor.h"

// ============================================================================
// SISTEMA DE RENDERIZADO DE TEXTO SIMPLE
// ============================================================================

// Función para renderizar un carácter simple en estilo bitmap
void renderChar(char c, float x, float y, float size) {
    float w = size * 0.6f;  // Ancho de carácter
    float h = size;          // Alto de carácter
    float t = size * 0.15f;  // Grosor de línea

    glBegin(GL_QUADS);

    switch(c) {
        case 'A':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal media
            glVertex2f(x + t, y + h * 0.4f); glVertex2f(x + w - t, y + h * 0.4f);
            glVertex2f(x + w - t, y + h * 0.4f + t); glVertex2f(x + t, y + h * 0.4f + t);
            break;

        case 'B':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x, y + t);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w - t, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w - t, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            // Curva superior derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h * 0.5f); glVertex2f(x + w - t, y + h * 0.5f);
            // Curva inferior derecha
            glVertex2f(x + w - t, y + h * 0.5f); glVertex2f(x + w, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'C':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x + t, y + h);
            break;

        case 'D':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x, y + t);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x, y + h);
            // Curva derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            break;

        case 'E':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w * 0.8f, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w * 0.8f, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case 'F':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w * 0.8f, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w * 0.8f, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            break;

        case 'G':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x + t, y + h);
            // Barra vertical derecha (mitad inferior)
            glVertex2f(x + w - t, y + h * 0.5f); glVertex2f(x + w, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal media
            glVertex2f(x + w * 0.5f, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x + w * 0.5f, y + h * 0.5f + t * 0.5f);
            break;

        case 'H':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal media
            glVertex2f(x + t, y + h * 0.5f - t * 0.5f); glVertex2f(x + w - t, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w - t, y + h * 0.5f + t * 0.5f); glVertex2f(x + t, y + h * 0.5f + t * 0.5f);
            break;

        case 'I':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical central
            glVertex2f(x + w * 0.5f - t * 0.5f, y); glVertex2f(x + w * 0.5f + t * 0.5f, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x + w * 0.5f - t * 0.5f, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case 'J':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical derecha
            glVertex2f(x + w * 0.5f - t * 0.5f, y); glVertex2f(x + w * 0.5f + t * 0.5f, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h - t); glVertex2f(x + w * 0.5f - t * 0.5f, y + h - t);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w * 0.5f + t * 0.5f, y + h - t);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x, y + h);
            // Barra vertical izquierda inferior
            glVertex2f(x, y + h * 0.7f); glVertex2f(x + t, y + h * 0.7f);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            break;

        case 'K':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Diagonal superior
            glVertex2f(x + t, y + h * 0.5f); glVertex2f(x + t * 2, y + h * 0.5f);
            glVertex2f(x + w, y); glVertex2f(x + w - t, y);
            // Diagonal inferior
            glVertex2f(x + t, y + h * 0.5f); glVertex2f(x + t * 2, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'L':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case 'M':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Diagonal izquierda
            glVertex2f(x, y); glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f); glVertex2f(x + t, y);
            // Diagonal derecha
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f); glVertex2f(x + w - t, y);
            glVertex2f(x + w, y); glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'N':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Diagonal
            glVertex2f(x, y); glVertex2f(x + t * 2, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t * 2, y + h);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'O':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            break;

        case 'P':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x, y + t);
            // Barra vertical derecha (mitad superior)
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h * 0.5f); glVertex2f(x + w - t, y + h * 0.5f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            break;

        case 'Q':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            // Diagonal de la cola (Q)
            glVertex2f(x + w * 0.5f, y + h * 0.6f); glVertex2f(x + w * 0.5f + t, y + h * 0.6f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'R':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x, y + t);
            // Barra vertical derecha (mitad superior)
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h * 0.5f); glVertex2f(x + w - t, y + h * 0.5f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Diagonal
            glVertex2f(x + w * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f + t, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'S':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical izquierda superior
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h * 0.5f); glVertex2f(x, y + h * 0.5f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra vertical derecha inferior
            glVertex2f(x + w - t, y + h * 0.5f); glVertex2f(x + w, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case 'T':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical central
            glVertex2f(x + w * 0.5f - t * 0.5f, y); glVertex2f(x + w * 0.5f + t * 0.5f, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x + w * 0.5f - t * 0.5f, y + h);
            break;

        case 'U':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            break;

        case 'V':
            // Diagonal izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x + w * 0.5f - t * 0.5f, y + h);
            // Diagonal derecha
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h); glVertex2f(x + w * 0.5f + t * 0.5f, y + h);
            glVertex2f(x + w, y); glVertex2f(x + w - t, y);
            break;

        case 'W':
            // Barra vertical izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Diagonal izquierda (hacia centro inferior)
            glVertex2f(x, y + h); glVertex2f(x + t, y + h);
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f - t * 1.5f, y + h * 0.5f);
            // Diagonal derecha (desde centro inferior)
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f + t * 1.5f, y + h * 0.5f);
            glVertex2f(x + w - t, y + h); glVertex2f(x + w, y + h);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case 'X':
            // Diagonal de arriba-izquierda a abajo-derecha
            glVertex2f(x, y); glVertex2f(x + t * 1.5f, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t * 1.5f, y + h);
            // Diagonal de arriba-derecha a abajo-izquierda
            glVertex2f(x + w - t * 1.5f, y); glVertex2f(x + w, y);
            glVertex2f(x + t * 1.5f, y + h); glVertex2f(x, y + h);
            break;

        case 'Y':
            // Diagonal izquierda
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f);
            // Diagonal derecha
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f);
            glVertex2f(x + w, y); glVertex2f(x + w - t, y);
            // Barra vertical central inferior
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.5f); glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.5f);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x + w * 0.5f - t * 0.5f, y + h);
            break;

        case 'Z':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Diagonal
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case '%':
            // Dos puntos y una diagonal en escalones.
            glVertex2f(x, y); glVertex2f(x + t * 1.6f, y);
            glVertex2f(x + t * 1.6f, y + t * 1.6f); glVertex2f(x, y + t * 1.6f);
            glVertex2f(x + w - t * 1.6f, y + h - t * 1.6f); glVertex2f(x + w, y + h - t * 1.6f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t * 1.6f, y + h);
            for (int i = 0; i < 5; ++i) {
                const float py = y + h * (0.1f + 0.16f * i);
                const float px = x + w - t - (w - t) * (0.1f + 0.2f * i);
                glVertex2f(px, py); glVertex2f(px + t, py);
                glVertex2f(px + t, py + h * 0.18f); glVertex2f(px, py + h * 0.18f);
            }
            break;

        case '+':
            // Barra horizontal
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra vertical
            glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.2f); glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.2f);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h * 0.8f); glVertex2f(x + w * 0.5f - t * 0.5f, y + h * 0.8f);
            break;

        case '-':
            // Barra horizontal
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            break;

        // ⭐ Los signos de la pantalla de AVATAR (cifras con decimales,
        // genotipos "G / A", cambios "C>T", cromosomas "16Q24.3").
        case '.':
            glVertex2f(x + w * 0.35f, y + h - t * 1.3f); glVertex2f(x + w * 0.35f + t * 1.3f, y + h - t * 1.3f);
            glVertex2f(x + w * 0.35f + t * 1.3f, y + h); glVertex2f(x + w * 0.35f, y + h);
            break;
        case ',':
            glVertex2f(x + w * 0.35f, y + h - t * 1.3f); glVertex2f(x + w * 0.35f + t * 1.3f, y + h - t * 1.3f);
            glVertex2f(x + w * 0.25f + t, y + h + t * 1.5f); glVertex2f(x + w * 0.25f, y + h + t * 1.5f);
            break;
        case ':':
            glVertex2f(x + w * 0.35f, y + h * 0.25f); glVertex2f(x + w * 0.35f + t * 1.3f, y + h * 0.25f);
            glVertex2f(x + w * 0.35f + t * 1.3f, y + h * 0.25f + t * 1.3f); glVertex2f(x + w * 0.35f, y + h * 0.25f + t * 1.3f);
            glVertex2f(x + w * 0.35f, y + h - t * 1.3f); glVertex2f(x + w * 0.35f + t * 1.3f, y + h - t * 1.3f);
            glVertex2f(x + w * 0.35f + t * 1.3f, y + h); glVertex2f(x + w * 0.35f, y + h);
            break;
        case '/':
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            break;
        case '(':
            glVertex2f(x + w * 0.55f, y); glVertex2f(x + w * 0.55f + t, y);
            glVertex2f(x + w * 0.25f + t, y + h * 0.3f); glVertex2f(x + w * 0.25f, y + h * 0.3f);
            glVertex2f(x + w * 0.25f, y + h * 0.3f); glVertex2f(x + w * 0.25f + t, y + h * 0.3f);
            glVertex2f(x + w * 0.25f + t, y + h * 0.7f); glVertex2f(x + w * 0.25f, y + h * 0.7f);
            glVertex2f(x + w * 0.25f, y + h * 0.7f); glVertex2f(x + w * 0.25f + t, y + h * 0.7f);
            glVertex2f(x + w * 0.55f + t, y + h); glVertex2f(x + w * 0.55f, y + h);
            break;
        case ')':
            glVertex2f(x + w * 0.30f, y); glVertex2f(x + w * 0.30f + t, y);
            glVertex2f(x + w * 0.60f + t, y + h * 0.3f); glVertex2f(x + w * 0.60f, y + h * 0.3f);
            glVertex2f(x + w * 0.60f, y + h * 0.3f); glVertex2f(x + w * 0.60f + t, y + h * 0.3f);
            glVertex2f(x + w * 0.60f + t, y + h * 0.7f); glVertex2f(x + w * 0.60f, y + h * 0.7f);
            glVertex2f(x + w * 0.60f, y + h * 0.7f); glVertex2f(x + w * 0.60f + t, y + h * 0.7f);
            glVertex2f(x + w * 0.30f + t, y + h); glVertex2f(x + w * 0.30f, y + h);
            break;
        case '>':
            glVertex2f(x + w * 0.15f, y + h * 0.15f); glVertex2f(x + w * 0.15f + t, y + h * 0.15f);
            glVertex2f(x + w * 0.85f, y + h * 0.5f + t * 0.5f); glVertex2f(x + w * 0.85f - t, y + h * 0.5f + t * 0.5f);
            glVertex2f(x + w * 0.85f - t, y + h * 0.5f - t * 0.5f); glVertex2f(x + w * 0.85f, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w * 0.15f + t, y + h * 0.85f); glVertex2f(x + w * 0.15f, y + h * 0.85f);
            break;

        case '0':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            break;

        case '1':
            // Barra vertical central
            glVertex2f(x + w * 0.5f - t * 0.5f, y); glVertex2f(x + w * 0.5f + t * 0.5f, y);
            glVertex2f(x + w * 0.5f + t * 0.5f, y + h); glVertex2f(x + w * 0.5f - t * 0.5f, y + h);
            // Diagonal superior izquierda
            glVertex2f(x + w * 0.2f, y + h * 0.2f); glVertex2f(x + w * 0.5f, y);
            glVertex2f(x + w * 0.5f, y + t); glVertex2f(x + w * 0.2f, y + h * 0.2f + t);
            break;

        case '2':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical derecha superior
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h * 0.5f); glVertex2f(x + w - t, y + h * 0.5f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra vertical izquierda inferior
            glVertex2f(x, y + h * 0.5f); glVertex2f(x + t, y + h * 0.5f);
            glVertex2f(x + t, y + h); glVertex2f(x, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case '3':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal media
            glVertex2f(x + w * 0.3f, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x + w * 0.3f, y + h * 0.5f + t * 0.5f);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case '4':
            // Barra vertical izquierda superior
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h * 0.6f); glVertex2f(x, y + h * 0.6f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.6f - t * 0.5f); glVertex2f(x + w, y + h * 0.6f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.6f + t * 0.5f); glVertex2f(x, y + h * 0.6f + t * 0.5f);
            // Barra vertical derecha
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            break;

        case '5':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Barra vertical izquierda superior
            glVertex2f(x, y); glVertex2f(x + t, y);
            glVertex2f(x + t, y + h * 0.5f); glVertex2f(x, y + h * 0.5f);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra vertical derecha inferior
            glVertex2f(x + w - t, y + h * 0.5f); glVertex2f(x + w, y + h * 0.5f);
            glVertex2f(x + w, y + h); glVertex2f(x + w - t, y + h);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w, y + h - t);
            glVertex2f(x + w, y + h); glVertex2f(x, y + h);
            break;

        case '6':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal media
            glVertex2f(x, y + h * 0.5f - t * 0.5f); glVertex2f(x + w - t, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w - t, y + h * 0.5f + t * 0.5f); glVertex2f(x, y + h * 0.5f + t * 0.5f);
            // Barra vertical derecha inferior
            glVertex2f(x + w - t, y + h * 0.5f); glVertex2f(x + w, y + h * 0.5f);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            break;

        case '7':
            // Barra horizontal superior
            glVertex2f(x, y); glVertex2f(x + w, y);
            glVertex2f(x + w, y + t); glVertex2f(x, y + t);
            // Diagonal
            glVertex2f(x + w - t, y); glVertex2f(x + w, y);
            glVertex2f(x + w * 0.3f, y + h); glVertex2f(x + w * 0.3f - t, y + h);
            break;

        case '8':
            // Barra vertical izquierda
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h - t); glVertex2f(x, y + h - t);
            // Barra vertical derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal media
            glVertex2f(x + t, y + h * 0.5f - t * 0.5f); glVertex2f(x + w - t, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w - t, y + h * 0.5f + t * 0.5f); glVertex2f(x + t, y + h * 0.5f + t * 0.5f);
            // Barra horizontal inferior
            glVertex2f(x + t, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x + t, y + h);
            break;

        case '9':
            // Barra vertical izquierda superior
            glVertex2f(x, y + t); glVertex2f(x + t, y + t);
            glVertex2f(x + t, y + h * 0.5f); glVertex2f(x, y + h * 0.5f);
            // Barra vertical derecha
            glVertex2f(x + w - t, y + t); glVertex2f(x + w, y + t);
            glVertex2f(x + w, y + h - t); glVertex2f(x + w - t, y + h - t);
            // Barra horizontal superior
            glVertex2f(x + t, y); glVertex2f(x + w - t, y);
            glVertex2f(x + w - t, y + t); glVertex2f(x + t, y + t);
            // Barra horizontal media
            glVertex2f(x + t, y + h * 0.5f - t * 0.5f); glVertex2f(x + w, y + h * 0.5f - t * 0.5f);
            glVertex2f(x + w, y + h * 0.5f + t * 0.5f); glVertex2f(x + t, y + h * 0.5f + t * 0.5f);
            // Barra horizontal inferior
            glVertex2f(x, y + h - t); glVertex2f(x + w - t, y + h - t);
            glVertex2f(x + w - t, y + h); glVertex2f(x, y + h);
            break;

        case ' ':
            // Espacio - no dibujar nada
            break;

        default:
            // Carácter desconocido - dibujar rectángulo pequeño
            glVertex2f(x + w * 0.25f, y + h * 0.25f);
            glVertex2f(x + w * 0.75f, y + h * 0.25f);
            glVertex2f(x + w * 0.75f, y + h * 0.75f);
            glVertex2f(x + w * 0.25f, y + h * 0.75f);
            break;
    }

    glEnd();
}

// Función para renderizar una cadena de texto
// ============================================================================
// ⭐ TODO EL TECLADO: MINUSCULAS, ACENTOS, ARROBA Y SIGNOS
// ============================================================================
// PEDIDO: "agrega en todo Voxel World que puedas escribir con minusculas, poner
// acentos, simbolos, signos y poner manual mayusculas y el @, y otros mas".
//
// La fuente de arriba (renderChar) esta dibujada a mano y solo tiene A-Z, 0-9
// y diez signos; lo demas no se dibujaba (un ":" o un "=" de un rotulo salian
// en blanco, y una minuscula se pintaba como mayuscula). Los 180 glifos que
// faltan estan en ui/FuenteBits.h como mapas de bits de 10 x 20.
//
// Hay dos maneras de escribir un texto:
//
//   renderText       los ROTULOS del juego, en mayusculas como siempre: sus
//                    letras siguen siendo las de la fuente dibujada a mano, y
//                    lo que esa fuente no tiene (acentos, ":", "@"...) sale
//                    ahora de los mapas de bits en vez de quedarse en blanco.
//   renderTextoTal   lo que ESCRIBE EL JUGADOR (su nombre, su cuenta, el
//                    nombre de un mundo): tal cual lo tecleo, con sus
//                    mayusculas y minusculas, todo con los mapas de bits para
//                    que se vea parejo.
//
// Las dos leen UTF-8 y avanzan lo mismo por caracter (0,7 del tamano), asi que
// los anchos de siempre siguen valiendo.

// Un glifo de los mapas de bits. `y` es el borde de arriba de una mayuscula,
// como en renderChar: los acentos suben por encima y los rabos bajan.
void dibujarGlifoBits(unsigned cp, float x, float y, float size) {
    if (!FuenteBits::tiene(cp)) return;
    const uint16_t* g = FuenteBits::glifo(cp);
    const float px = size * 0.7f / (float)FuenteBits::ANCHO;
    const float py = size / (float)FuenteBits::MAYUSCULA;
    const float arriba = y - (float)FuenteBits::ARRIBA * py;
    glBegin(GL_QUADS);
    for (int f = 0; f < FuenteBits::ALTO; ++f) {
        const unsigned fila = g[f];
        if (!fila) continue;
        // Cada tramo seguido de pixeles encendidos, un rectangulo.
        for (int c = 0; c < FuenteBits::ANCHO;) {
            if (!(fila >> (FuenteBits::ANCHO - 1 - c) & 1u)) { ++c; continue; }
            int fin = c;
            while (fin < FuenteBits::ANCHO && (fila >> (FuenteBits::ANCHO - 1 - fin) & 1u)) ++fin;
            const float x0 = x + (float)c * px, x1 = x + (float)fin * px;
            const float y0 = arriba + (float)f * py, y1 = y0 + py;
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
            c = fin;
        }
    }
    glEnd();
}
// ¿Lo dibuja la fuente hecha a mano?
static bool glifoDeSiempre(unsigned cp) {
    if ((cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == ' ') return true;
    for (const char* q = "%+-.,'/()>"; *q; ++q) if (cp == (unsigned char)*q) return true;
    return false;
}

// Los rotulos: en mayusculas, con la fuente de siempre y lo que le falta.
void renderText(const char* text, float x, float y, float size) {
    if (!text) return;
    const float charWidth = size * 0.7f;  // Ancho total incluyendo espacio
    float currentX = x;
    const std::string s(text);
    // ⭐ UNA LLAMADA POR TEXTO, NO UNA POR LETRA. renderChar y dibujarGlifoBits
    // solo hacen glBegin/glVertex/glEnd (verificado), asi que sus cuadros se
    // pueden juntar. Ver render/Inmediato.h, "LA REGLA DEL GRUPO".
    Render::Inmediato::Grupo lote(Render::Inmediato::grabadora());
    for (size_t i = 0; i < s.size();) {
        const unsigned cp = Utf8::mayuscula(Utf8::leer(s, i));
        if (glifoDeSiempre(cp)) renderChar((char)cp, currentX, y, size);
        else dibujarGlifoBits(cp, currentX, y, size);
        currentX += charWidth;
    }
}
// Lo que escribe el jugador: tal cual, con sus mayusculas y minusculas.
void renderTextoTal(const char* text, float x, float y, float size) {
    if (!text) return;
    const float charWidth = size * 0.7f;
    float currentX = x;
    const std::string s(text);
    Render::Inmediato::Grupo lote(Render::Inmediato::grabadora());   // una llamada por texto
    for (size_t i = 0; i < s.size();) {
        dibujarGlifoBits(Utf8::leer(s, i), currentX, y, size);
        currentX += charWidth;
    }
}
// Lo mismo, con su sombra y a 20 px, para las pantallas de mundos (que usan
// la otra fuente, la de 5 x 7).
void renderTextoTalConSombra(const char* text, float x, float y) {
    GLfloat color[4];
    glGetFloatv(GL_CURRENT_COLOR, color);
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.0f, 0.0f, 0.0f, 0.9f);
    renderTextoTal(text, x + 2.0f, y + 2.0f, 20.0f);
    glColor4f(color[0], color[1], color[2], color[3]);
    renderTextoTal(text, x, y, 20.0f);
}

// Callback para entrada de caracteres (para el campo de texto)
void charCallback(GLFWwindow* window, unsigned int codepoint) {
    if (!g_gameState) return;
    if (cuentaPideEntrada()) { cuentaChar(codepoint); return; }

    // El buscador del catalogo creativo: lo que se teclea va a su caja.
    if (g_catalogo.e.escribiendo && g_gameState->inventoryOpen && g_gameState->screenState == SCREEN_IN_GAME) {
        if (Utf8::largo(g_catalogo.e.busca) < 28 && Utf8::seEscribe(codepoint))
            Utf8::anadir(g_catalogo.e.busca, codepoint);
        return;
    }
    // Y el del libro de recetas, igual.
    if (g_libro.escribiendo && g_gameState->inventoryOpen && g_gameState->screenState == SCREEN_IN_GAME) {
        if (Utf8::largo(g_libro.busca) < 24 && Utf8::seEscribe(codepoint))
            Utf8::anadir(g_libro.busca, codepoint);
        return;
    }

    // Solo procesar si estamos editando el nombre del mundo
    if ((g_gameState->isEditingWorldName && g_gameState->screenState == SCREEN_WORLD_SELECT) ||
        (g_gameState->renombrandoEnPausa && g_gameState->isPaused)) {
        // Limitar la longitud del nombre
        // Todo el teclado (minusculas, acentos, arroba, signos), en UTF-8.
        if (Utf8::largo(g_gameState->editingWorldNewName) < WorldName::MAX_LENGTH && Utf8::seEscribe(codepoint)) {
            Utf8::anadir(g_gameState->editingWorldNewName, codepoint);
            g_gameState->avisoNombre.clear();
        }
        if (g_gameState->renombrandoEnPausa) return;
    }

    // ⭐⭐⭐ NUEVO: Editar nombre en pantalla de creación de mundo
    if (g_gameState->isEditingNewWorldName && g_gameState->screenState == SCREEN_WORLD_CREATE) {
        // Todo el teclado: el nombre que se ve es este, tal cual. (La CARPETA
        // del mundo se sigue haciendo con lo que vale como ruta: ver
        // createNewWorld.)
        if (Utf8::largo(g_gameState->newWorldName) < WorldName::MAX_LENGTH && Utf8::seEscribe(codepoint))
            Utf8::anadir(g_gameState->newWorldName, codepoint);
    }

    // ⭐⭐⭐ NUEVO: Editar semilla en pantalla de creación de mundo
    if (g_gameState->isEditingNewWorldSeed && g_gameState->screenState == SCREEN_WORLD_CREATE) {
        if (g_gameState->newWorldSeed.length() < 30) {  // ⭐ Aumentado a 30 para semillas alfanuméricas
            char c = (char)codepoint;
            // ⭐⭐⭐ NUEVO: Permitir letras (a-z, A-Z), números (0-9) y guiones
            if (isalnum(c) || c == '-' || c == '_') {
                g_gameState->newWorldSeed += c;
            }
        }
    }
}
static RefineriaUI refineriaUI(int width, int height) {
    using namespace InventarioLayout;
    RefineriaUI u;
    const float x0 = startX((float)width);
    u.lado = SLOT_SIZE;
    u.sy = 58.0f;
    u.sx[0] = x0 + 70.0f;
    u.sx[1] = x0 + 70.0f + 110.0f;
    u.sx[2] = x0 + 70.0f + 300.0f;
    u.px = (std::max)(8.0f, x0 - 340.0f);
    u.pw = x0 - 14.0f - u.px;
    u.py = START_Y;
    u.ph = (std::min)((float)height - START_Y - 110.0f, 5.0f * (SLOT_SIZE + SPACING));
    u.tabW = u.pw / 5.0f;
    u.tabY = u.py + 34.0f;
    u.tabH = 24.0f;
    u.opW = (u.pw - 18.0f) / 2.0f;
    u.opX[0] = u.px + 6.0f;
    u.opX[1] = u.px + 12.0f + u.opW;
    u.opY0 = u.tabY + u.tabH + 10.0f;
    u.opPaso = (std::max)(26.0f, (u.py + u.ph - u.opY0 - 6.0f) / 5.0f);
    u.opH = u.opPaso - 5.0f;
    return u;
}
// Lo que saldria ahora mismo: la pieza y cuantas. BLOCK_AIR si no hay nada
// que dar (falta el bloque, no es refinable o falta la herramienta).
static BlockType resultadoDeRefineria(int& cuantas) {
    cuantas = 0;
    const Refineria& r = g_refineria;
    if (r.entrada.isEmpty() || r.herramienta.isEmpty()) return BLOCK_AIR;
    if (!esHerramientaGastable(r.herramienta.blockType)) return BLOCK_AIR;
    const int mat = Formas::materialDe(r.entrada.blockType);
    if (mat < 0) return BLOCK_AIR;
    const int f = r.clase * Formas::POR_CLASE + r.opcion;
    cuantas = Formas::rinde(f);
    return Formas::pieza(mat, f, 0);
}
static void rectRef(float x0, float y0, float x1, float y1) {
    glBegin(GL_QUADS);
    glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
}
static void bordeRef(float x0, float y0, float x1, float y1) {
    glBegin(GL_LINE_LOOP);
    glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
}
void cursorInventario(GLFWwindow* window, double* x, double* y) {
    glfwGetCursorPos(window, x, y);
    *x /= g_escalaInv; *y /= g_escalaInv;
}
// Para los clics y la rueda: la escala y el tamano de la pantalla de diseno.
float escalaInventarioDe(GLFWwindow* window, int& ancho, int& alto) {
    glfwGetWindowSize(window, &ancho, &alto);
    const float s = InventarioLayout::escalaPantalla((float)ancho, (float)alto);
    ancho = (std::max)(1, (int)std::lround(ancho / s));
    alto  = (std::max)(1, (int)std::lround(alto / s));
    return s;
}
static Catalogo::Panel panelCatalogo(int width) {
    return Catalogo::panel(InventarioLayout::startX((float)width));
}
// La busqueda se rehace solo cuando cambia el texto.
static void catalogoAlDia() {
    Catalogo::Estado& e = g_catalogo.e;
    if (e.busca == e.buscaHecha) return;
    if (!g_catalogo.indexado) {
        Catalogo::indexar(g_catalogo.datos, g_catalogo.indice, NombreItem::nombreDeItem);
        g_catalogo.indexado = true;
    }
    e.hallados = Catalogo::buscar(g_catalogo.datos, g_catalogo.indice, e.busca);
    e.buscaHecha = e.busca;
    e.scroll = 0;
}
// Lo que hay en el catalogo bajo el raton (para el nombre flotante).
bool catalogoBajoCursor(float mx, float my, int width, BlockType& tipo, float& x, float& y, float& lado) {
    const Catalogo::Panel p = panelCatalogo(width);
    const int celda = Catalogo::celdaEn(p, mx, my);
    if (celda < 0) return false;
    const std::vector<BlockType>& lista = g_catalogo.e.lista(g_catalogo.datos);
    const size_t i = (size_t)g_catalogo.e.scroll * Catalogo::COLUMNAS + (size_t)celda;
    if (i >= lista.size()) return false;
    tipo = lista[i];
    x = p.x + (float)(celda % Catalogo::COLUMNAS) * p.paso;
    y = p.gridY + (float)(celda / Catalogo::COLUMNAS) * p.paso;
    lado = p.lado;
    return true;
}
void dibujarCatalogo(GLFWwindow* window, int width) {
    catalogoAlDia();
    Catalogo::Estado& e = g_catalogo.e;
    const Catalogo::Datos& d = g_catalogo.datos;
    const Catalogo::Panel p = panelCatalogo(width);
    double mxd = 0.0, myd = 0.0;
    cursorInventario(window, &mxd, &myd);
    const float mx = (float)mxd, my = (float)myd;
    const bool buscando = !e.busca.empty();

    glDisable(GL_TEXTURE_2D);
    glLineWidth(1.0f);
    glColor4f(0.05f, 0.05f, 0.08f, 0.82f);
    rectRef(p.x - 6.0f, p.tabY - 6.0f, p.x + p.ancho + 6.0f, p.pieY + 20.0f);
    glColor4f(0.55f, 0.55f, 0.60f, 0.9f);
    bordeRef(p.x - 6.0f, p.tabY - 6.0f, p.x + p.ancho + 6.0f, p.pieY + 20.0f);

    // Las cinco pestanas.
    const int encima = Catalogo::pestanaEn(p, mx, my);
    for (int s = 0; s < Catalogo::N_SECCIONES; ++s) {
        const float x = p.x + (float)s * p.tabPaso;
        const bool activa = !buscando && s == e.seccion;
        if (activa) glColor4f(0.62f, 0.52f, 0.18f, 1.0f);
        else if (s == encima) glColor4f(0.36f, 0.36f, 0.42f, 1.0f);
        else glColor4f(0.22f, 0.22f, 0.26f, 1.0f);
        rectRef(x, p.tabY, x + p.tabW, p.tabY + p.tabH);
        glColor4f(0.85f, 0.85f, 0.85f, 1.0f);
        bordeRef(x, p.tabY, x + p.tabW, p.tabY + p.tabH);
        const char* n = Catalogo::nombreCorto(s);
        const float tam = 10.0f;
        if (activa) glColor4f(1.0f, 1.0f, 1.0f, 1.0f); else glColor4f(0.82f, 0.82f, 0.82f, 1.0f);
        renderText(n, x + (p.tabW - InventarioLayout::anchoTexto((int)strlen(n), tam)) * 0.5f, p.tabY + 6.0f, tam);
        glDisable(GL_TEXTURE_2D);
    }

    // La caja de buscar.
    glColor4f(0.10f, 0.10f, 0.13f, 1.0f);
    rectRef(p.x, p.buscaY, p.x + p.ancho, p.buscaY + p.buscaH);
    if (e.escribiendo) glColor4f(1.0f, 0.82f, 0.25f, 1.0f); else glColor4f(0.70f, 0.70f, 0.74f, 1.0f);
    bordeRef(p.x, p.buscaY, p.x + p.ancho, p.buscaY + p.buscaH);
    if (!buscando && !e.escribiendo) {
        glColor4f(0.55f, 0.55f, 0.58f, 1.0f);
        renderText("BUSCAR (CLIC AQUI PARA ESCRIBIR)", p.x + 8.0f, p.buscaY + 6.0f, 11.0f);
    } else {
        std::string s = e.busca;
        if (e.escribiendo && std::fmod(glfwGetTime(), 1.0) < 0.5) s += "_";
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderText(s.c_str(), p.x + 8.0f, p.buscaY + 5.0f, 12.0f);
    }
    glDisable(GL_TEXTURE_2D);

    // La cabecera: que se esta viendo, y las flechas de las mini secciones.
    const std::vector<BlockType>& lista = e.lista(d);
    const std::vector<Catalogo::Mini>* minisAqui = d.minisDe(e.seccion);
    const bool porMinis = !buscando && minisAqui != nullptr;
    char titulo[160];
    if (buscando) snprintf(titulo, sizeof(titulo), "RESULTADOS  %d", (int)lista.size());
    else if (porMinis) {
        const int m = e.miniAqui(d);
        snprintf(titulo, sizeof(titulo), "%s  %d/%d", Catalogo::tituloDeMini((*minisAqui)[(size_t)m]).c_str(), m + 1, (int)minisAqui->size());
    } else snprintf(titulo, sizeof(titulo), "%s  %d", Catalogo::nombreLargo(e.seccion), (int)lista.size());
    glColor4f(1.0f, 0.82f, 0.30f, 1.0f);
    {
        const float tam = 11.0f;
        renderText(titulo, p.x + (p.ancho - InventarioLayout::anchoTexto((int)strlen(titulo), tam)) * 0.5f, p.cabY + 5.0f, tam);
    }
    glDisable(GL_TEXTURE_2D);
    if (porMinis) {
        const int f = Catalogo::flechaEn(p, mx, my);
        for (int lado = -1; lado <= 1; lado += 2) {
            const float x0 = lado < 0 ? p.x : p.x + p.ancho - 24.0f;
            if (f == lado) glColor4f(0.62f, 0.52f, 0.18f, 1.0f); else glColor4f(0.24f, 0.24f, 0.28f, 1.0f);
            rectRef(x0, p.cabY, x0 + 24.0f, p.cabY + p.cabH);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderText(lado < 0 ? "<" : ">", x0 + 8.0f, p.cabY + 4.0f, 12.0f);
            glDisable(GL_TEXTURE_2D);
        }
    }

    // La pagina: 10 x 10.
    const int celdaEncima = Catalogo::celdaEn(p, mx, my);
    const size_t primero = (size_t)e.scroll * Catalogo::COLUMNAS;
    for (int k = 0; k < Catalogo::POR_PAGINA; ++k) {
        const float x = p.x + (float)(k % Catalogo::COLUMNAS) * p.paso;
        const float y = p.gridY + (float)(k / Catalogo::COLUMNAS) * p.paso;
        const size_t i = primero + (size_t)k;
        const bool hay = i < lista.size();
        glDisable(GL_TEXTURE_2D);
        if (hay && k == celdaEncima) glColor4f(0.50f, 0.50f, 0.56f, 0.95f);
        else if (hay) glColor4f(0.28f, 0.28f, 0.31f, 0.92f);
        else glColor4f(0.15f, 0.15f, 0.17f, 0.85f);
        rectRef(x, y, x + p.lado, y + p.lado);
        if (hay) {
            drawItemIcon(lista[i], x + p.lado * 0.5f, y + p.lado * 0.5f, p.lado * 0.78f);
            glDisable(GL_TEXTURE_2D);
        }
    }

    // El pie: por donde se va.
    {
        char pie[120];
        const int n = (int)lista.size();
        const int a = n > 0 ? (int)primero + 1 : 0;
        const int b = (std::min)(n, (int)primero + Catalogo::POR_PAGINA);
        snprintf(pie, sizeof(pie), "%d-%d DE %d   RUEDA: BAJAR   MAYUS+CLIC: A LA BARRA", a, b, n);
        glColor4f(0.72f, 0.72f, 0.72f, 1.0f);
        renderText(pie, p.x, p.pieY + 5.0f, 9.0f);
        glDisable(GL_TEXTURE_2D);
    }
}
// Un clic en el panel. Devuelve true si era suyo.
bool clicCatalogo(float mx, float my, int width, bool mayus) {
    Catalogo::Estado& e = g_catalogo.e;
    const Catalogo::Datos& d = g_catalogo.datos;
    const Catalogo::Panel p = panelCatalogo(width);
    if (!Catalogo::enPanel(p, mx, my)) { e.escribiendo = false; return false; }
    const int s = Catalogo::pestanaEn(p, mx, my);
    if (s >= 0) { e.irA(s); return true; }
    if (Catalogo::enBuscador(p, mx, my)) { e.escribiendo = true; return true; }
    e.escribiendo = false;
    if (e.busca.empty() && d.minisDe(e.seccion) != nullptr) {
        const int f = Catalogo::flechaEn(p, mx, my);
        if (f != 0) { e.otraMini(d, f); return true; }
    }
    const int celda = Catalogo::celdaEn(p, mx, my);
    if (celda < 0) return true;
    InventorySlot& mano = g_gameState->heldSlot;
    // Con algo en el cursor, soltarlo sobre el catalogo es DESECHARLO.
    if (!mano.isEmpty()) { mano.vaciar(); return true; }
    const std::vector<BlockType>& lista = e.lista(d);
    const size_t i = (size_t)e.scroll * Catalogo::COLUMNAS + (size_t)celda;
    if (i >= lista.size()) return true;
    if (mayus) {
        // Directo a la primera casilla libre (la barra va primero).
        Inventory& inv = g_gameState->inventory;
        for (int k = 0; k < Inventory::SLOTS && k < inv.total(); ++k)
            if (inv.slots[(size_t)k].isEmpty()) {
                inv.slots[(size_t)k].blockType = lista[i];
                inv.slots[(size_t)k].count = INFINITE_COUNT;
                inv.slots[(size_t)k].vidaMedios = 0;
                break;
            }
    } else {
        mano.blockType = lista[i];
        mano.count = INFINITE_COUNT;
        mano.vidaMedios = 0;
    }
    return true;
}
// La rueda sobre el panel. Devuelve true si era suya.
bool ruedaCatalogo(float mx, float my, int width, double yoffset) {
    const Catalogo::Panel p = panelCatalogo(width);
    if (!Catalogo::enPanel(p, mx, my)) return false;
    catalogoAlDia();
    if (yoffset != 0.0) g_catalogo.e.rueda(g_catalogo.datos, yoffset > 0.0 ? -2 : 2);
    return true;
}
static constexpr int LIBRO_ANCHO_RENGLON = 19;   // caracteres del nombre por renglon
static LibroPanel libroPanel(int width, int height) {
    using namespace InventarioLayout;
    LibroPanel p;
    p.bl = 40.0f;
    p.bx = resultadoX((float)width) + (CRAFT_SLOT_SIZE - p.bl) * 0.5f;
    p.by = CRAFT_START_Y - p.bl - 8.0f;
    p.x = craftStartX((float)width) - 10.0f;
    const float derecha = (std::min)((float)width - 6.0f, resultadoX((float)width) + CRAFT_SLOT_SIZE + 10.0f);
    p.w = derecha - p.x;
    // Debajo de la ayuda "Coloca items aqui / para craftear".
    p.y = CRAFT_START_Y + CRAFT_GRID_SIZE + 46.0f;
    p.h = (std::max)(120.0f, (float)height - 8.0f - p.y);
    p.buscaY = p.y + 24.0f;
    p.buscaH = 22.0f;
    p.listaY = p.buscaY + p.buscaH + 6.0f;
    p.listaH = p.y + p.h - 6.0f - p.listaY;
    p.barraW = 7.0f;
    p.barraX = p.x + p.w - 5.0f - p.barraW;
    p.paso = 76.0f;
    return p;
}
static bool libroDentro(float mx, float my, float x, float y, float w, float h) {
    return mx >= x && mx <= x + w && my >= y && my <= y + h;
}

// El historial es del mundo abierto: se lee la primera vez que hace falta.
static void libroHistorialAlDia(const std::string& mundo) {
    LibroRecetas::Historial& h = LibroRecetas::historial();
    if (h.mundo == mundo) return;
    h.reiniciar();
    h.mundo = mundo;
    if (mundo.empty()) return;
    if (FILE* f = fopen(("saves/" + mundo + "/recetas.txt").c_str(), "rb")) {
        std::string s;
        char buf[1024];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
        fclose(f);
        h.leer(s);
    }
}
void libroAnotarCrafteo(const std::string& mundo, BlockType t) {
    libroHistorialAlDia(mundo);
    LibroRecetas::historial().marcar(t);
}
// Junto a estadisticas.txt, al guardar el mundo (y solo si cambio algo).
void libroGuardarHistorial(const std::string& mundo) {
    LibroRecetas::Historial& h = LibroRecetas::historial();
    if (mundo.empty() || h.mundo != mundo || !h.sucio) return;
    if (FILE* f = fopen(("saves/" + mundo + "/recetas.txt").c_str(), "wb")) {
        const std::string s = h.texto();
        fwrite(s.data(), 1, s.size(), f);
        fclose(f);
        h.sucio = false;
    }
}

// Las entradas, UNA vez: cada receta de la tabla con sus variantes aceptadas
// por el emparejador REAL (LibroRecetas::coincide, el de matchesRecipe), en el
// orden de la tabla (la primera que casa gana, como en matchRecipe). De paso
// se revisa la tabla entera: una variante que la receta acepta pero que da
// OTRA receta es un choque, y sale en el log.
static void libroArmar() {
    if (g_libro.armado || !g_gameState) return;
    g_libro.armado = true;
    const auto t0 = std::chrono::steady_clock::now();
    CraftingSystem& cs = g_gameState->craftingSystem;
    const std::vector<CraftingRecipe>& tabla = cs.todas();
    std::vector<LibroRecetas::Rejilla> patrones;
    std::vector<uint8_t> sinForma;
    patrones.reserve(tabla.size());
    sinForma.reserve(tabla.size());
    for (const CraftingRecipe& r : tabla) {
        patrones.push_back(CraftingSystem::rejillaDe(r));
        sinForma.push_back(r.shapeless ? 1 : 0);
    }
    LibroRecetas::Indice indice;
    indice.armar(patrones, sinForma);

    std::vector<LibroRecetas::Entrada> entradas;
    entradas.reserve(tabla.size());
    int sinVariante = 0, choques = 0, desacuerdos = 0;
    for (size_t i = 0; i < tabla.size(); ++i) {
        const CraftingRecipe& r = tabla[i];
        const LibroRecetas::Rejilla& p = patrones[i];
        // El indice tiene que decir lo mismo que matchRecipe: se comprueba
        // con la receta tal cual (580 llamadas, una vez).
        {
            CraftingGrid cg;
            for (int k = 0; k < 9; ++k) { cg.slots[k].blockType = p[(size_t)k]; cg.slots[k].count = p[(size_t)k] == BLOCK_AIR ? 0 : 1; }
            const CraftingRecipe* q = cs.matchRecipe(cg);
            const int j = indice.primeraQueCasa(p);
            if ((q ? (int)(q - tabla.data()) : -1) != j) ++desacuerdos;
        }
        LibroRecetas::Entrada e;
        e.receta = (int)i;
        e.resultado = r.result;
        e.cantidad = r.resultCount;
        e.sinForma = r.shapeless;
        e.variantes = LibroRecetas::variantesAceptadas(p, r.shapeless, [&](const LibroRecetas::Rejilla& g) {
            const int j = indice.primeraQueCasa(g);
            if (j < 0) return false;
            const CraftingRecipe& q = tabla[(size_t)j];
            const bool mismo = q.result == r.result && q.resultCount == r.resultCount;
            if (!mismo && LibroRecetas::coincide(g, p, r.shapeless)) {
                if (choques < 12) {
                    const char* a = NombreItem::nombreDeItem(r.result);
                    const char* b = NombreItem::nombreDeItem(q.result);
                    std::cout << "[LIBRO] choque: la receta " << i << " (" << (a ? a : "?") << ")"
                              << (g == p ? " TAL CUAL" : " en otro orden") << " da " << (b ? b : "?")
                              << " (receta " << j << ")" << std::endl;
                }
                ++choques;
            }
            return mismo;
        });
        if (e.variantes.empty()) { ++sinVariante; continue; }
        entradas.push_back(std::move(e));
    }
    LibroRecetas::agrupar(entradas);
    int imagenes = 0;
    for (LibroRecetas::Entrada& e : entradas) {
        imagenes += (int)e.variantes.size();
        LibroRecetas::completarEntrada(e, NombreItem::nombreDeItem, LIBRO_ANCHO_RENGLON);
    }
    g_libro.entradas = std::move(entradas);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "[LIBRO] " << tabla.size() << " recetas, " << g_libro.entradas.size() << " entradas, "
              << sinVariante << " sin variante, " << choques << " choques, " << desacuerdos
              << " desacuerdos con matchRecipe, " << imagenes << " imagenes, " << ms << " ms" << std::endl;
}

// El filtro, solo cuando cambia el texto o el historial.
static void libroAlDia() {
    libroArmar();
    libroHistorialAlDia(g_gameState ? g_gameState->currentWorldName : std::string());
    const LibroRecetas::Historial& h = LibroRecetas::historial();
    if (g_libro.busca == g_libro.buscaHecha && h.version == g_libro.versionHecha) return;
    if (g_libro.busca != g_libro.buscaHecha) g_libro.scroll = 0.0f;
    g_libro.buscaHecha = g_libro.busca;
    g_libro.versionHecha = h.version;
    LibroRecetas::filtrar(g_libro.entradas, h, LibroRecetas::normalizar(g_libro.busca), g_libro.visibles);
}
static float libroScrollMax(const LibroPanel& p) {
    return (std::max)(0.0f, (float)g_libro.visibles.size() * p.paso - p.listaH);
}
void libroAbrir(bool abrir) {
    g_libro.abierto = abrir;
    g_libro.escribiendo = false;
    g_libro.arrastrando = false;
    if (abrir) g_libro.abiertoEn = glfwGetTime();
}

// El PNG del boton, la primera vez que se dibuja. 0 si no esta (se dibuja
// un recuadro azul en su lugar: el boton sigue funcionando).
static GLuint libroTexBoton() {
    if (g_libro.texIntentada) return g_libro.texBoton;
    g_libro.texIntentada = true;
    const std::string ruta = gamePath("resourcepacks/Textures/UI/Libro de crafteos Boton.png");
    int w = 0, h = 0, c = 0;
    // Sin voltear: se dibuja con (0,0) arriba a la izquierda, como el PNG.
    // (Con el volteo del HILO: ver render/StbVolteo.h.)
    unsigned char* px = StbVolteo::cargar(ruta.c_str(), &w, &h, &c, STBI_rgb_alpha, false);
    if (!px) {
        std::cout << "[LIBRO] no se encontro " << ruta << std::endl;
        return 0;
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F /* GL_CLAMP_TO_EDGE */);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F /* GL_CLAMP_TO_EDGE */);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    if (Render::pglGenerateMipmap) {
        // 256 px dibujado a 40-100: sin mipmaps el borde pixelado del dibujo
        // parpadea.
        Render::pglGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
    stbi_image_free(px);
    g_libro.texBoton = tex;
    return tex;
}

static void dibujarBotonLibro(float mx, float my, const LibroPanel& p) {
    const bool sobre = libroDentro(mx, my, p.bx, p.by, p.bl, p.bl);
    glDisable(GL_TEXTURE_2D);
    if (g_libro.abierto || sobre) {
        // Un halo dorado detras: abierto, fijo; con el raton encima, mas tenue.
        glColor4f(1.0f, 0.80f, 0.25f, g_libro.abierto ? 0.85f : 0.45f);
        rectRef(p.bx - 3.0f, p.by - 3.0f, p.bx + p.bl + 3.0f, p.by + p.bl + 3.0f);
    }
    const GLuint tex = libroTexBoton();
    if (tex) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex);
        const float k = sobre ? 1.0f : 0.92f;
        glColor4f(k, k, k, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(p.bx, p.by);
        glTexCoord2f(1.0f, 0.0f); glVertex2f(p.bx + p.bl, p.by);
        glTexCoord2f(1.0f, 1.0f); glVertex2f(p.bx + p.bl, p.by + p.bl);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(p.bx, p.by + p.bl);
        glEnd();
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);
    } else {
        glColor4f(0.10f, 0.22f, 0.55f, 1.0f);
        rectRef(p.bx, p.by, p.bx + p.bl, p.by + p.bl);
        glColor4f(1.0f, 0.85f, 0.4f, 1.0f);
        renderText("R", p.bx + 14.0f, p.by + 12.0f, 16.0f);
        glDisable(GL_TEXTURE_2D);
    }
    if (sobre && !g_libro.abierto) {
        // Que se sepa que es, sin abrirlo. A la izquierda: debajo esta la
        // casilla del resultado.
        const char* t = "RECETAS";
        const float tam = 10.0f;
        const float ancho = InventarioLayout::anchoTexto((int)strlen(t), tam);
        const float tx = p.bx - 8.0f - ancho;
        glColor4f(0.04f, 0.04f, 0.08f, 0.88f);
        rectRef(tx - 5.0f, p.by + 12.0f, tx + ancho + 5.0f, p.by + 28.0f);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderText(t, tx, p.by + 15.0f, tam);
        glDisable(GL_TEXTURE_2D);
    }
}
static LibroFila libroFila(const LibroPanel& p, size_t k) {
    LibroFila f;
    f.y = p.listaY + (float)k * p.paso - g_libro.scroll;
    f.celda = 20.0f;
    f.hueco = 2.0f;
    f.gx = p.x + 10.0f;
    f.gy = f.y + (p.paso - 4.0f - (3.0f * f.celda + 2.0f * f.hueco)) * 0.5f;
    f.rl = 34.0f;
    f.rx = f.gx + 3.0f * f.celda + 2.0f * f.hueco + 32.0f;
    f.ry = f.y + (p.paso - 4.0f - f.rl) * 0.5f;
    f.tx = f.rx + f.rl + 8.0f;
    return f;
}
// La variante que se ensena ahora de una entrada.
static const LibroRecetas::Rejilla& libroVarianteAhora(const LibroRecetas::Entrada& e) {
    return e.variantes[(size_t)LibroRecetas::varianteEn(glfwGetTime() - g_libro.abiertoEn, e.variantes.size())];
}

void dibujarLibro(GLFWwindow* window, int width, int height, int altoReal) {
    const LibroPanel p = libroPanel(width, height);
    double mxd = 0.0, myd = 0.0;
    cursorInventario(window, &mxd, &myd);
    const float mx = (float)mxd, my = (float)myd;
    dibujarBotonLibro(mx, my, p);
    if (!g_libro.abierto) return;
    libroAlDia();
    const LibroRecetas::Historial& hist = LibroRecetas::historial();

    // La barra, cogida: sigue al raton mientras el boton siga apretado.
    const float maxScroll = libroScrollMax(p);
    if (g_libro.arrastrando) {
        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) != GLFW_PRESS) g_libro.arrastrando = false;
        else if (p.listaH > 1.0f) g_libro.scroll = (my - p.listaY) / p.listaH * (maxScroll + p.listaH) - p.listaH * 0.5f;
    }
    g_libro.scroll = (std::max)(0.0f, (std::min)(g_libro.scroll, maxScroll));

    glDisable(GL_TEXTURE_2D);
    glLineWidth(1.0f);
    // El fondo: el del catalogo del creativo, con el azul del crafteo en el borde.
    glColor4f(0.05f, 0.05f, 0.08f, 0.86f);
    rectRef(p.x, p.y, p.x + p.w, p.y + p.h);
    glColor4f(0.6f, 0.8f, 1.0f, 0.9f);
    bordeRef(p.x, p.y, p.x + p.w, p.y + p.h);

    // El titulo y cuantas hay.
    glColor4f(1.0f, 0.82f, 0.30f, 1.0f);
    renderText("HISTORIAL DE CRAFTEOS", p.x + 8.0f, p.y + 7.0f, 11.0f);
    {
        char n[32];
        snprintf(n, sizeof(n), "%d", (int)g_libro.visibles.size());
        glColor4f(0.65f, 0.65f, 0.70f, 1.0f);
        renderText(n, p.x + p.w - 8.0f - InventarioLayout::anchoTexto((int)strlen(n), 10.0f), p.y + 8.0f, 10.0f);
    }
    glDisable(GL_TEXTURE_2D);

    // El buscador (como el del catalogo).
    glColor4f(0.10f, 0.10f, 0.13f, 1.0f);
    rectRef(p.x + 6.0f, p.buscaY, p.x + p.w - 6.0f, p.buscaY + p.buscaH);
    if (g_libro.escribiendo) glColor4f(1.0f, 0.82f, 0.25f, 1.0f); else glColor4f(0.70f, 0.70f, 0.74f, 1.0f);
    bordeRef(p.x + 6.0f, p.buscaY, p.x + p.w - 6.0f, p.buscaY + p.buscaH);
    if (g_libro.busca.empty() && !g_libro.escribiendo) {
        glColor4f(0.55f, 0.55f, 0.58f, 1.0f);
        renderText("BUSCAR RECETA (CLIC AQUI)", p.x + 12.0f, p.buscaY + 6.0f, 10.0f);
    } else {
        // Sin reservar: el texto y el cursor en un bufer de la pila.
        char s[96];
        const bool cursor = g_libro.escribiendo && std::fmod(glfwGetTime(), 1.0) < 0.5;
        snprintf(s, sizeof(s), "%s%s", g_libro.busca.c_str(), cursor ? "_" : "");
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        renderText(s, p.x + 12.0f, p.buscaY + 5.0f, 12.0f);
    }
    glDisable(GL_TEXTURE_2D);

    // La lista, recortada a su hueco (glScissor va en pixeles REALES).
    const float s = g_escalaInv;
    glEnable(GL_SCISSOR_TEST);
    glScissor((int)std::floor(p.x * s), (int)std::floor((float)altoReal - (p.listaY + p.listaH) * s),
              (int)std::ceil(p.w * s), (int)std::ceil(p.listaH * s));
    if (g_libro.visibles.empty()) {
        glColor4f(0.65f, 0.65f, 0.70f, 1.0f);
        renderText("NO HAY RECETAS CON ESO", p.x + 12.0f, p.listaY + 10.0f, 11.0f);
        glDisable(GL_TEXTURE_2D);
    }
    const size_t primera = (size_t)(std::max)(0.0f, std::floor(g_libro.scroll / p.paso));
    const bool ratonEnLista = libroDentro(mx, my, p.x, p.listaY, p.barraX - p.x - 2.0f, p.listaH);
    for (size_t k = primera; k < g_libro.visibles.size(); ++k) {
        const LibroFila f = libroFila(p, k);
        if (f.y > p.listaY + p.listaH) break;
        const LibroRecetas::Entrada& e = g_libro.entradas[(size_t)g_libro.visibles[k]];
        const bool hecha = hist.esta(e.resultado);
        const bool sobre = ratonEnLista && my >= f.y && my < f.y + p.paso - 4.0f;
        glDisable(GL_TEXTURE_2D);
        if (sobre) glColor4f(0.30f, 0.32f, 0.38f, 0.95f);
        else glColor4f(0.16f, 0.17f, 0.21f, 0.92f);
        rectRef(p.x + 5.0f, f.y, p.barraX - 4.0f, f.y + p.paso - 4.0f);
        if (hecha) {
            // Lo ya crafteado: una franja dorada a la izquierda.
            glColor4f(1.0f, 0.78f, 0.25f, 1.0f);
            rectRef(p.x + 5.0f, f.y, p.x + 8.0f, f.y + p.paso - 4.0f);
        }

        // La foto de la rejilla, en el orden que toca ahora.
        const LibroRecetas::Rejilla& g = libroVarianteAhora(e);
        for (int i = 0; i < 9; ++i) {
            const float cx = f.gx + (float)(i % 3) * (f.celda + f.hueco);
            const float cy = f.gy + (float)(i / 3) * (f.celda + f.hueco);
            glDisable(GL_TEXTURE_2D);
            glColor4f(0.2f, 0.3f, 0.4f, 0.9f);
            rectRef(cx, cy, cx + f.celda, cy + f.celda);
            glColor4f(0.45f, 0.62f, 0.80f, 1.0f);
            bordeRef(cx, cy, cx + f.celda, cy + f.celda);
            if (g[(size_t)i] != BLOCK_AIR) {
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                drawItemIcon(g[(size_t)i], cx + f.celda * 0.5f, cy + f.celda * 0.5f, f.celda * 0.82f);
            }
        }
        // La flecha y el resultado.
        glDisable(GL_TEXTURE_2D);
        glColor4f(1.0f, 0.8f, 0.2f, 1.0f);
        renderText("=>", f.gx + 3.0f * f.celda + 2.0f * f.hueco + 8.0f, f.ry + 10.0f, 13.0f);
        glDisable(GL_TEXTURE_2D);
        glColor4f(0.2f, 0.6f, 0.2f, 0.9f);
        rectRef(f.rx, f.ry, f.rx + f.rl, f.ry + f.rl);
        glColor4f(0.4f, 1.0f, 0.4f, 1.0f);
        bordeRef(f.rx, f.ry, f.rx + f.rl, f.ry + f.rl);
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        drawItemIcon(e.resultado, f.rx + f.rl * 0.5f, f.ry + f.rl * 0.5f, f.rl * 0.74f);
        glDisable(GL_TEXTURE_2D);
        if (e.cantidad > 1) {
            char c[12];
            snprintf(c, sizeof(c), "%d", e.cantidad);
            glColor4f(0.0f, 0.0f, 0.0f, 0.9f);
            renderText(c, f.rx + 3.0f, f.ry + f.rl - 11.0f, 10.0f);
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            renderText(c, f.rx + 2.0f, f.ry + f.rl - 12.0f, 10.0f);
            glDisable(GL_TEXTURE_2D);
        }

        // El nombre y, debajo, que es: ya crafteada, cuantos ordenes, sin forma.
        glColor4f(hecha ? 1.0f : 0.92f, hecha ? 0.86f : 0.92f, hecha ? 0.45f : 0.92f, 1.0f);
        for (int r = 0; r < e.renglones; ++r)
            renderText(e.renglon[r].c_str(), f.tx, f.y + 6.0f + (float)r * 13.0f, 10.0f);
        glDisable(GL_TEXTURE_2D);
        char info[40];
        if (e.variantes.size() > 1)
            snprintf(info, sizeof(info), "ORDEN %d DE %d",
                     LibroRecetas::varianteEn(glfwGetTime() - g_libro.abiertoEn, e.variantes.size()) + 1,
                     (int)e.variantes.size());
        else
            snprintf(info, sizeof(info), "UN SOLO ORDEN");
        glColor4f(0.55f, 0.70f, 0.85f, 1.0f);
        renderText(info, f.tx, f.y + p.paso - 4.0f - 26.0f, 8.0f);
        if (hecha) {
            glColor4f(0.45f, 0.95f, 0.45f, 1.0f);
            renderText("YA CRAFTEADA", f.tx, f.y + p.paso - 4.0f - 14.0f, 8.0f);
        } else if (e.sinForma) {
            glColor4f(0.60f, 0.60f, 0.64f, 1.0f);
            renderText("SIN FORMA", f.tx, f.y + p.paso - 4.0f - 14.0f, 8.0f);
        }
        glDisable(GL_TEXTURE_2D);
    }
    glDisable(GL_SCISSOR_TEST);

    // La barra de scroll.
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.12f, 0.12f, 0.15f, 1.0f);
    rectRef(p.barraX, p.listaY, p.barraX + p.barraW, p.listaY + p.listaH);
    if (maxScroll > 0.0f) {
        const float total = maxScroll + p.listaH;
        const float alto = (std::max)(24.0f, p.listaH * p.listaH / total);
        const float y = p.listaY + (p.listaH - alto) * (g_libro.scroll / maxScroll);
        const bool sobreBarra = g_libro.arrastrando || libroDentro(mx, my, p.barraX - 3.0f, p.listaY, p.barraW + 6.0f, p.listaH);
        if (sobreBarra) glColor4f(1.0f, 0.82f, 0.30f, 1.0f); else glColor4f(0.6f, 0.8f, 1.0f, 0.9f);
        rectRef(p.barraX, y, p.barraX + p.barraW, y + alto);
    }

    // El aviso de un clic que no pudo rellenar la rejilla.
    if (glfwGetTime() < g_libro.avisoHasta) {
        const float tam = 10.0f;
        const float ancho = InventarioLayout::anchoTexto((int)strlen(g_libro.aviso), tam);
        const float ax = p.x + (p.w - ancho) * 0.5f, ay = p.y + p.h - 26.0f;
        glColor4f(0.35f, 0.08f, 0.06f, 0.95f);
        rectRef(ax - 8.0f, ay - 5.0f, ax + ancho + 8.0f, ay + 15.0f);
        glColor4f(1.0f, 0.9f, 0.8f, 1.0f);
        renderText(g_libro.aviso, ax, ay, tam);
        glDisable(GL_TEXTURE_2D);
    }
}

// Un clic: el boton, o dentro del panel. Devuelve true si era suyo.
bool clicLibro(float mx, float my, int width, int height, bool izquierdo) {
    const LibroPanel p = libroPanel(width, height);
    if (libroDentro(mx, my, p.bx - 3.0f, p.by - 3.0f, p.bl + 6.0f, p.bl + 6.0f)) {
        if (izquierdo) libroAbrir(!g_libro.abierto);
        return true;
    }
    if (!g_libro.abierto) return false;
    if (!libroDentro(mx, my, p.x, p.y, p.w, p.h)) { g_libro.escribiendo = false; return false; }
    libroAlDia();
    if (libroDentro(mx, my, p.x + 6.0f, p.buscaY, p.w - 12.0f, p.buscaH)) {
        g_libro.escribiendo = true;
        return true;
    }
    g_libro.escribiendo = false;
    if (libroDentro(mx, my, p.barraX - 3.0f, p.listaY, p.barraW + 6.0f, p.listaH)) {
        g_libro.arrastrando = izquierdo && libroScrollMax(p) > 0.0f;
        return true;
    }
    if (!izquierdo || !libroDentro(mx, my, p.x, p.listaY, p.barraX - p.x, p.listaH)) return true;
    const float rel = my - p.listaY + g_libro.scroll;
    const size_t k = (size_t)(std::max)(0.0f, std::floor(rel / p.paso));
    if (k >= g_libro.visibles.size() || rel - (float)k * p.paso > p.paso - 4.0f) return true;
    // ⭐ CLIC EN UNA RECETA: se pone en la rejilla tal cual se ve ahora.
    const LibroRecetas::Entrada& e = g_libro.entradas[(size_t)g_libro.visibles[k]];
    GameState& st = *g_gameState;
    if (!st.heldSlot.isEmpty() || !st.craftingGrid.isEmpty()) {
        g_libro.aviso = "VACIA LA REJILLA PRIMERO";
        g_libro.avisoHasta = glfwGetTime() + 2.0;
        return true;
    }
    if (LibroRecetas::rellenarRejilla(st.inventory.slots, st.inventory.total(), st.craftingGrid.slots,
                                      libroVarianteAhora(e))) {
        st.updateCraftingResult();
    } else {
        g_libro.aviso = "FALTAN MATERIALES";
        g_libro.avisoHasta = glfwGetTime() + 2.0;
    }
    return true;
}
// La rueda sobre el panel. Devuelve true si era suya.
bool ruedaLibro(float mx, float my, int width, int height, double yoffset) {
    if (!g_libro.abierto) return false;
    const LibroPanel p = libroPanel(width, height);
    if (!libroDentro(mx, my, p.x, p.y, p.w, p.h)) return false;
    libroAlDia();
    g_libro.scroll -= (float)yoffset * p.paso * 0.5f;
    g_libro.scroll = (std::max)(0.0f, (std::min)(g_libro.scroll, libroScrollMax(p)));
    return true;
}
// El item bajo el raton en el libro (para el nombre flotante).
bool libroBajoCursor(float mx, float my, int width, int height, BlockType& tipo, float& x, float& y, float& lado) {
    if (!g_libro.abierto || !g_libro.armado) return false;
    const LibroPanel p = libroPanel(width, height);
    if (!libroDentro(mx, my, p.x, p.listaY, p.barraX - p.x, p.listaH)) return false;
    const float rel = my - p.listaY + g_libro.scroll;
    const size_t k = (size_t)(std::max)(0.0f, std::floor(rel / p.paso));
    if (k >= g_libro.visibles.size()) return false;
    const LibroRecetas::Entrada& e = g_libro.entradas[(size_t)g_libro.visibles[k]];
    const LibroFila f = libroFila(p, k);
    if (libroDentro(mx, my, f.rx, f.ry, f.rl, f.rl)) {
        tipo = e.resultado; x = f.rx; y = f.ry; lado = f.rl;
        return true;
    }
    const LibroRecetas::Rejilla& g = libroVarianteAhora(e);
    for (int i = 0; i < 9; ++i) {
        const float cx = f.gx + (float)(i % 3) * (f.celda + f.hueco);
        const float cy = f.gy + (float)(i / 3) * (f.celda + f.hueco);
        if (g[(size_t)i] != BLOCK_AIR && libroDentro(mx, my, cx, cy, f.celda, f.celda)) {
            tipo = g[(size_t)i]; x = cx; y = cy; lado = f.celda;
            return true;
        }
    }
    return false;
}

void dibujarRefineria(GLFWwindow* window, int width, int height) {
    const RefineriaUI u = refineriaUI(width, height);
    Refineria& r = g_refineria;
    double mxd, myd;
    cursorInventario(window, &mxd, &myd);
    const float mx = (float)mxd, my = (float)myd;
    auto dentro = [&](float x, float y, float w, float h) { return mx >= x && mx <= x + w && my >= y && my <= y + h; };
    auto texto = [](const char* t, float x, float y, float tam) { renderText(t, x, y, tam); };
    auto centrado = [&](const char* t, float cx, float y, float tam) {
        renderText(t, cx - (float)strlen(t) * tam * 0.35f, y, tam);
    };
    glDisable(GL_TEXTURE_2D);

    // La cabecera: tapa el titulo del inventario y pone el suyo.
    glColor4f(0.07f, 0.06f, 0.05f, 1.0f);
    rectRef(0.0f, 0.0f, (float)width, InventarioLayout::START_Y - 6.0f);
    glColor4f(1.0f, 0.78f, 0.35f, 1.0f);
    centrado("MESA DE REFINERIA", width / 2.0f, 14.0f, 22.0f);

    // Las tres casillas.
    int cuantas = 0;
    const BlockType sale = resultadoDeRefineria(cuantas);
    static const char* const ROTULO[3] = { "BLOQUE", "HERRAMIENTA", "RESULTADO" };
    for (int i = 0; i < 3; ++i) {
        const float x = u.sx[i], y = u.sy, L = u.lado;
        const bool sobre = dentro(x, y, L, L);
        glDisable(GL_TEXTURE_2D);
        glColor4f(sobre ? 0.34f : 0.20f, sobre ? 0.30f : 0.18f, sobre ? 0.24f : 0.15f, 0.96f);
        rectRef(x, y, x + L, y + L);
        glColor4f(i == 2 ? 1.0f : 0.75f, i == 2 ? 0.80f : 0.72f, i == 2 ? 0.35f : 0.65f, 1.0f);
        glLineWidth(2.0f);
        bordeRef(x, y, x + L, y + L);
        glLineWidth(1.0f);
        glColor4f(0.85f, 0.82f, 0.74f, 1.0f);
        centrado(ROTULO[i], x + L / 2.0f, y - 13.0f, 9.0f);
        const InventorySlot* s = i == 0 ? &r.entrada : (i == 1 ? &r.herramienta : nullptr);
        BlockType tipo = s ? s->blockType : sale;
        int n = s ? s->count : cuantas;
        if (tipo != BLOCK_AIR && n > 0) {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            drawItemIcon(tipo, x + L / 2.0f, y + L / 2.0f, L * 0.7f);
            glDisable(GL_TEXTURE_2D);
            if (n > 1) {
                char b[16];
                snprintf(b, sizeof(b), "%d", n);
                glColor4f(0.0f, 0.0f, 0.0f, 0.9f);
                texto(b, x + L - (float)strlen(b) * 8.4f - 3.0f, y + L - 14.0f, 12.0f);
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                texto(b, x + L - (float)strlen(b) * 8.4f - 4.0f, y + L - 15.0f, 12.0f);
            }
        }
    }
    // El signo + y la flecha entre casillas.
    glDisable(GL_TEXTURE_2D);
    glColor4f(0.85f, 0.82f, 0.74f, 1.0f);
    centrado("+", (u.sx[0] + u.lado + u.sx[1]) / 2.0f, u.sy + 16.0f, 20.0f);
    {
        const float a = u.sx[1] + u.lado + 22.0f, b = u.sx[2] - 22.0f, cy = u.sy + u.lado / 2.0f;
        rectRef(a, cy - 3.0f, b - 12.0f, cy + 3.0f);
        glBegin(GL_TRIANGLES);
        glVertex2f(b, cy); glVertex2f(b - 14.0f, cy - 10.0f); glVertex2f(b - 14.0f, cy + 10.0f);
        glEnd();
    }

    // El panel REFINAR Y CREAR: solo con algo en la primera casilla.
    if (!r.entrada.isEmpty()) {
        glColor4f(0.09f, 0.08f, 0.07f, 0.95f);
        rectRef(u.px, u.py, u.px + u.pw, u.py + u.ph);
        glColor4f(0.80f, 0.62f, 0.32f, 1.0f);
        bordeRef(u.px, u.py, u.px + u.pw, u.py + u.ph);
        glColor4f(1.0f, 0.78f, 0.35f, 1.0f);
        centrado("REFINAR Y CREAR", u.px + u.pw / 2.0f, u.py + 9.0f, 15.0f);
        const bool refinable = Formas::materialDe(r.entrada.blockType) >= 0;
        if (!refinable) {
            glColor4f(0.95f, 0.55f, 0.45f, 1.0f);
            centrado("ESTO NO SE PUEDE REFINAR", u.px + u.pw / 2.0f, u.py + 60.0f, 11.0f);
            glColor4f(0.80f, 0.78f, 0.72f, 1.0f);
            centrado("PON UN BLOQUE ENTERO DE", u.px + u.pw / 2.0f, u.py + 84.0f, 10.0f);
            centrado("MADERA, TIERRA O PIEDRA", u.px + u.pw / 2.0f, u.py + 100.0f, 10.0f);
        } else {
            for (int k = 0; k < Formas::NUM_CLASES; ++k) {
                const float x = u.px + u.tabW * k;
                const bool sel = k == r.clase, sobre = dentro(x, u.tabY, u.tabW, u.tabH);
                glColor4f(sel ? 0.62f : (sobre ? 0.34f : 0.20f), sel ? 0.42f : (sobre ? 0.28f : 0.17f),
                          sel ? 0.16f : (sobre ? 0.20f : 0.13f), 1.0f);
                rectRef(x + 1.0f, u.tabY, x + u.tabW - 1.0f, u.tabY + u.tabH);
                const char* t = Formas::nombreDeClase(k);
                const float tam = (std::min)(10.0f, (u.tabW - 6.0f) / ((float)strlen(t) * 0.7f));
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                centrado(t, x + u.tabW / 2.0f, u.tabY + (u.tabH - tam) / 2.0f, tam);
            }
            for (int k = 0; k < Formas::POR_CLASE; ++k) {
                const float x = u.opX[k / 5], y = u.opY0 + (k % 5) * u.opPaso;
                const bool sel = k == r.opcion, sobre = dentro(x, y, u.opW, u.opH);
                glColor4f(sel ? 0.25f : (sobre ? 0.30f : 0.16f), sel ? 0.48f : (sobre ? 0.27f : 0.15f),
                          sel ? 0.24f : (sobre ? 0.22f : 0.13f), 1.0f);
                rectRef(x, y, x + u.opW, y + u.opH);
                glColor4f(sel ? 0.70f : 0.45f, sel ? 1.0f : 0.42f, sel ? 0.65f : 0.36f, 1.0f);
                bordeRef(x, y, x + u.opW, y + u.opH);
                const char* t = Formas::forma(r.clase * Formas::POR_CLASE + k).nombre;
                const float tam = (std::min)(11.0f, (u.opW - 10.0f) / ((float)strlen(t) * 0.7f));
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                centrado(t, x + u.opW / 2.0f, y + (u.opH - tam) / 2.0f, tam);
            }
            if (r.herramienta.isEmpty()) {
                glColor4f(0.95f, 0.75f, 0.45f, 1.0f);
                centrado("FALTA LA HERRAMIENTA", u.px + u.pw / 2.0f, u.py + u.ph + 6.0f, 10.0f);
            }
        }
    } else {
        glColor4f(0.80f, 0.78f, 0.72f, 1.0f);
        centrado("PON UN BLOQUE EN LA PRIMERA CASILLA", width / 2.0f, 36.0f, 10.0f);
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

// Un clic en la pantalla de la mesa (fuera de las casillas del inventario).
void clicRefineria(float mx, float my, int width, int height, bool izquierdo) {
    const RefineriaUI u = refineriaUI(width, height);
    Refineria& r = g_refineria;
    InventorySlot& mano = g_gameState->heldSlot;
    auto dentro = [&](float x, float y, float w, float h) { return mx >= x && mx <= x + w && my >= y && my <= y + h; };
    // Dejar o coger en una casilla: con el izquierdo todo, con el derecho uno.
    auto mover = [&](InventorySlot& casilla) {
        if (izquierdo || mano.isEmpty()) {
            if (!mano.isEmpty() && !casilla.isEmpty() && mano.blockType == casilla.blockType &&
                !esHerramientaGastable(mano.blockType)) {
                const int cabe = (std::min)(MAX_STACK_SIZE - casilla.count, mano.count);
                casilla.count += cabe;
                mano.count -= cabe;
            } else {
                std::swap(mano, casilla);
            }
        } else if (casilla.isEmpty() || (casilla.blockType == mano.blockType && casilla.count < MAX_STACK_SIZE &&
                                         !esHerramientaGastable(mano.blockType))) {
            const BlockType t = mano.blockType;
            if (casilla.isEmpty()) { casilla = mano; casilla.count = 0; }
            casilla.blockType = t;
            casilla.count += 1;
            mano.count -= 1;
        }
        mano.normalizar();
        casilla.normalizar();
    };
    if (dentro(u.sx[0], u.sy, u.lado, u.lado)) { mover(r.entrada); return; }
    if (dentro(u.sx[1], u.sy, u.lado, u.lado)) {
        // Aqui solo entra una herramienta (o se saca la que hay).
        if (mano.isEmpty() || esHerramientaGastable(mano.blockType)) mover(r.herramienta);
        return;
    }
    if (dentro(u.sx[2], u.sy, u.lado, u.lado)) {
        int cuantas = 0;
        const BlockType sale = resultadoDeRefineria(cuantas);
        if (sale == BLOCK_AIR) return;
        if (!mano.isEmpty() && (mano.blockType != sale || mano.count + cuantas > MAX_STACK_SIZE)) return;
        if (mano.isEmpty()) { mano = InventorySlot(); mano.blockType = sale; mano.count = 0; }
        mano.count += cuantas;
        // Se gasta un bloque y un uso de la herramienta.
        r.entrada.count -= 1;
        r.entrada.normalizar();
        InventorySlot& h = r.herramienta;
        if (h.vidaMedios <= 0) h.vidaMedios = vidaMaximaHerramienta(h.blockType);
        h.vidaMedios -= 2;
        if (h.vidaMedios <= 0) { h.vidaMedios = 0; h.count -= 1; }
        h.normalizar();
        g_estad.sumar(Estadisticas::ITEMS_FABRICADOS, cuantas);
        return;
    }
    if (r.entrada.isEmpty() || Formas::materialDe(r.entrada.blockType) < 0) return;
    for (int k = 0; k < Formas::NUM_CLASES; ++k)
        if (dentro(u.px + u.tabW * k, u.tabY, u.tabW, u.tabH)) { r.clase = k; r.opcion = 0; return; }
    for (int k = 0; k < Formas::POR_CLASE; ++k)
        if (dentro(u.opX[k / 5], u.opY0 + (k % 5) * u.opPaso, u.opW, u.opH)) { r.opcion = k; return; }
}

// Abre la mesa (el inventario con su cabecera).
void abrirRefineria(GameState* state) {
    GLFWwindow* window = glfwGetCurrentContext();
    g_refineria.abierta = true;
    state->inventoryOpen = true;
    if (g_playerController) g_playerController->getInput().cancelDoubleTapSprint();
    state->cursorLocked = false;
    if (window) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    state->mouseLeftPressed = false;
    state->mouseRightPressed = false;
}
static HornoLayout hornoLayout(int width) {
    using namespace InventarioLayout;
    HornoLayout u;
    u.lado = CRAFT_SLOT_SIZE;
    u.xSal = craftStartX((float)width);
    u.xEnt = u.xSal + 170.0f;
    u.y[0] = CRAFT_START_Y;
    u.y[1] = CRAFT_START_Y + 65.0f;
    u.y[2] = CRAFT_START_Y + 130.0f;
    return u;
}
static const char* nombreDeIngrediente(int ing) {
    switch (ing) {
        case Horno::CUALQUIER_TRONCO: return "TRONCO";
        case Horno::CUALQUIER_TABLON: return "TABLONES";
        case Horno::CUALQUIER_HOJA:   return "HOJAS";
        case Horno::CUALQUIER_RAMA:   return "RAMA";
        default:                      return NombreItem::nombreDeItem((BlockType)ing);
    }
}

void dibujarHorno(GLFWwindow* window, int width, int height) {
    (void)height;
    const HornoLayout u = hornoLayout(width);
    Horno::Estado& e = g_hornos[g_hornoUI.pos];
    double mxd, myd;
    cursorInventario(window, &mxd, &myd);
    const float mx = (float)mxd, my = (float)myd;
    auto dentro = [&](float x, float y, float w, float h) { return mx >= x && mx <= x + w && my >= y && my <= y + h; };
    auto centrado = [&](const char* t, float cx, float y, float tam) {
        renderText(t, cx - (float)strlen(t) * tam * 0.35f, y, tam);
    };
    const float L = u.lado;
    glDisable(GL_TEXTURE_2D);

    // La cabecera: tapa el titulo del inventario y pone el suyo.
    glColor4f(0.07f, 0.06f, 0.05f, 1.0f);
    rectRef(0.0f, 0.0f, (float)width, InventarioLayout::START_Y - 6.0f);
    glColor4f(1.0f, 0.60f, 0.25f, 1.0f);
    centrado("HORNO DE BARRO", width / 2.0f, 40.0f, 24.0f);

    // El fondo del panel.
    const float px0 = u.xSal - 14.0f, px1 = u.xEnt + L + 14.0f;
    const float py0 = u.y[0] - 34.0f, py1 = u.y[2] + L + 12.0f;
    glColor4f(0.10f, 0.07f, 0.05f, 0.95f);
    rectRef(px0, py0, px1, py1);
    glColor4f(0.80f, 0.45f, 0.22f, 1.0f);
    bordeRef(px0, py0, px1, py1);

    auto casilla = [&](const Horno::Pila& p, float x, float y, const char* rotulo, bool esSalida) {
        const bool sobre = dentro(x, y, L, L);
        glDisable(GL_TEXTURE_2D);
        glColor4f(sobre ? 0.36f : 0.22f, sobre ? 0.28f : 0.17f, sobre ? 0.20f : 0.13f, 0.96f);
        rectRef(x, y, x + L, y + L);
        if (esSalida) glColor4f(1.0f, 0.80f, 0.35f, 1.0f);
        else glColor4f(0.78f, 0.66f, 0.55f, 1.0f);
        glLineWidth(2.0f);
        bordeRef(x, y, x + L, y + L);
        glLineWidth(1.0f);
        if (rotulo) {
            glColor4f(0.88f, 0.82f, 0.72f, 1.0f);
            centrado(rotulo, x + L / 2.0f, y - 12.0f, 8.0f);
        }
        if (!p.vacia()) {
            glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
            drawItemIcon(p.tipo, x + L / 2.0f, y + L / 2.0f, L * 0.7f);
            glDisable(GL_TEXTURE_2D);
            if (p.n > 1) {
                char b[16];
                snprintf(b, sizeof(b), "%d", p.n);
                glColor4f(0.0f, 0.0f, 0.0f, 0.9f);
                renderText(b, x + L - (float)strlen(b) * 8.4f - 3.0f, y + L - 14.0f, 12.0f);
                glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
                renderText(b, x + L - (float)strlen(b) * 8.4f - 4.0f, y + L - 15.0f, 12.0f);
            }
        }
    };
    // A la IZQUIERDA lo que sale; a la DERECHA lo que entra y el combustible.
    for (int i = 0; i < Horno::SALIDAS; ++i) casilla(e.salida[i], u.xSal, u.y[i], i == 0 ? "RESULTADO" : nullptr, true);
    casilla(e.entrada[0], u.xEnt, u.y[0], "COMBINAR", false);
    casilla(e.entrada[1], u.xEnt, u.y[1], "CON", false);
    casilla(e.combustible, u.xEnt, u.y[2], "COMBUSTIBLE", false);

    // La flecha, de derecha a izquierda, que se llena segun cuece.
    const int ir = Horno::recetaDe(e);
    const Horno::Aviso aviso = Horno::avisoDe(e);
    glDisable(GL_TEXTURE_2D);
    {
        const float a = u.xSal + L + 16.0f, b = u.xEnt - 12.0f;
        const float cy = (u.y[0] + u.y[1] + L) / 2.0f;
        glColor4f(0.30f, 0.26f, 0.22f, 1.0f);
        rectRef(a + 14.0f, cy - 4.0f, b, cy + 4.0f);
        glBegin(GL_TRIANGLES);
        glVertex2f(a, cy); glVertex2f(a + 16.0f, cy - 12.0f); glVertex2f(a + 16.0f, cy + 12.0f);
        glEnd();
        if (ir >= 0 && e.avance > 0.0f) {
            float k = e.avance / Horno::receta(ir).segundos;
            k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
            const float hasta = b - (b - a) * k;
            glColor4f(1.0f, 0.62f, 0.18f, 1.0f);
            rectRef((std::max)(hasta, a + 14.0f), cy - 4.0f, b, cy + 4.0f);
            if (hasta < a + 16.0f) {
                glBegin(GL_TRIANGLES);
                glVertex2f(a, cy); glVertex2f(a + 16.0f, cy - 12.0f); glVertex2f(a + 16.0f, cy + 12.0f);
                glEnd();
            }
        }
    }
    // La llama: una barra junto al combustible que baja segun se consume, del
    // color del calor que da (rojo bajo, naranja medio, amarillo claro alto).
    {
        const float x0 = u.xEnt - 26.0f, x1 = u.xEnt - 12.0f, y0 = u.y[2], y1 = u.y[2] + L;
        glColor4f(0.20f, 0.16f, 0.13f, 1.0f);
        rectRef(x0, y0, x1, y1);
        if (e.ardiendo() && e.fuegoTotal > 0.0f) {
            float k = e.fuego / e.fuegoTotal;
            k = k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
            if (e.calor >= Horno::CALOR_ALTO) glColor4f(1.0f, 0.92f, 0.45f, 1.0f);
            else if (e.calor == Horno::CALOR_MEDIO) glColor4f(1.0f, 0.58f, 0.15f, 1.0f);
            else glColor4f(0.88f, 0.28f, 0.12f, 1.0f);
            rectRef(x0, y1 - (y1 - y0) * k, x1, y1);
        }
        glColor4f(0.80f, 0.45f, 0.22f, 1.0f);
        bordeRef(x0, y0, x1, y1);
    }

    // Debajo: que pasa y por que.
    const float tx = px0, ty = py1 + 10.0f;
    char linea[160];
    if (e.ardiendo()) {
        snprintf(linea, sizeof(linea), "FUEGO: CALOR %s, %d S", Horno::nombreDeCalor(e.calor), (int)(e.fuego + 0.99f));
        glColor4f(1.0f, 0.70f, 0.30f, 1.0f);
    } else {
        const Horno::Combustible c = Horno::combustibleDe(e.combustible.tipo);
        if (!e.combustible.vacia() && c.sirve())
            snprintf(linea, sizeof(linea), "%s: CALOR %s, %d S CADA UNO", c.mineral ? "MINERAL" : "VEGETAL",
                     Horno::nombreDeCalor(c.calor), (int)c.segundos);
        else
            snprintf(linea, sizeof(linea), "APAGADO");
        glColor4f(0.78f, 0.74f, 0.68f, 1.0f);
    }
    renderText(linea, tx, ty, 10.0f);

    if (ir >= 0) {
        const Horno::Receta& r = Horno::receta(ir);
        snprintf(linea, sizeof(linea), "SALE: %s X%d (CALOR %s)", NombreItem::nombreDeItem(r.sale), r.cuantas,
                 Horno::nombreDeCalor(r.calor));
        glColor4f(0.70f, 1.0f, 0.65f, 1.0f);
        renderText(linea, tx, ty + 16.0f, 10.0f);
    }
    const char* msg = nullptr;
    switch (aviso) {
        case Horno::FALTA_INGREDIENTE: msg = (e.entrada[0].vacia() && e.entrada[1].vacia())
                                                 ? "PON DOS COSAS PARA COMBINAR" : nullptr; break;
        case Horno::NO_COMBINAN:       msg = "ESTAS DOS COSAS NO COMBINAN"; break;
        case Horno::FALTA_COMBUSTIBLE: msg = "FALTA COMBUSTIBLE"; break;
        case Horno::FALTA_CALOR:       msg = "FALTA CALOR: USA UN COMBUSTIBLE MAS FUERTE"; break;
        case Horno::SALIDA_LLENA:      msg = "NO CABE: RECOGE EL RESULTADO"; break;
        default: break;
    }
    if (msg) {
        glColor4f(0.98f, 0.62f, 0.45f, 1.0f);
        renderText(msg, tx, ty + (ir >= 0 ? 32.0f : 16.0f), 10.0f);
    }
    // Con un solo ingrediente puesto: con que se puede combinar.
    if (e.entrada[0].vacia() != e.entrada[1].vacia()) {
        const BlockType puesto = e.entrada[0].vacia() ? e.entrada[1].tipo : e.entrada[0].tipo;
        float y = ty + 16.0f;
        int n = 0;
        std::vector<std::string> dichas;
        for (int i = 0; i < Horno::NUM_RECETAS && n < 8; ++i) {
            const Horno::Receta& r = Horno::receta(i);
            int otro = 0;
            if (Horno::casa(r.a, puesto)) otro = r.b;
            else if (Horno::casa(r.b, puesto)) otro = r.a;
            else continue;
            if (n == 0) {
                glColor4f(0.88f, 0.82f, 0.72f, 1.0f);
                renderText("COMBINA CON:", tx, y, 10.0f);
                y += 15.0f;
            }
            snprintf(linea, sizeof(linea), "%s = %s", nombreDeIngrediente(otro), NombreItem::nombreDeItem(r.sale));
            // El cobre crudo y el del suelo se llaman igual: una linea basta.
            if (std::find(dichas.begin(), dichas.end(), std::string(linea)) != dichas.end()) continue;
            dichas.push_back(linea);
            glColor4f(0.70f, 0.90f, 1.0f, 1.0f);
            renderText(linea, tx, y, 9.0f);
            y += 13.0f;
            ++n;
        }
        if (n == 0) {
            glColor4f(0.98f, 0.62f, 0.45f, 1.0f);
            renderText("ESTO NO SE COMBINA CON NADA", tx, y, 10.0f);
        }
    }
    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
}

// Un clic en la pantalla del horno (fuera de las casillas del inventario).
void clicHorno(float mx, float my, int width, bool izquierdo) {
    const HornoLayout u = hornoLayout(width);
    Horno::Estado& e = g_hornos[g_hornoUI.pos];
    InventorySlot& mano = g_gameState->heldSlot;
    const float L = u.lado;
    auto dentro = [&](float x, float y) { return mx >= x && mx <= x + L && my >= y && my <= y + L; };
    // Dejar o coger en una casilla de entrada: con el izquierdo todo, con el
    // derecho de uno en uno. Las herramientas no entran al horno.
    auto mover = [&](Horno::Pila& c) {
        if (!mano.isEmpty() && esHerramientaGastable(mano.blockType)) return;
        if (izquierdo || mano.isEmpty()) {
            if (!mano.isEmpty() && !c.vacia() && mano.blockType == c.tipo) {
                const int cabe = (std::min)(Horno::TOPE_PILA - c.n, mano.count);
                c.n += cabe;
                mano.count -= cabe;
            } else {
                const Horno::Pila vieja = c;
                c = Horno::Pila();
                if (!mano.isEmpty()) { c.tipo = mano.blockType; c.n = mano.count; }
                mano = InventorySlot();
                if (!vieja.vacia()) { mano.blockType = vieja.tipo; mano.count = vieja.n; }
            }
        } else if (c.vacia() || (c.tipo == mano.blockType && c.n < Horno::TOPE_PILA)) {
            if (c.vacia()) { c.tipo = mano.blockType; c.n = 0; }
            c.n += 1;
            mano.count -= 1;
        }
        mano.normalizar();
        c.normalizar();
    };
    // De una casilla de resultado solo se saca.
    auto sacar = [&](Horno::Pila& c) {
        if (c.vacia()) return;
        if (mano.isEmpty()) {
            mano = InventorySlot();
            mano.blockType = c.tipo;
            mano.count = c.n;
            c = Horno::Pila();
        } else if (mano.blockType == c.tipo) {
            const int cabe = (std::min)(MAX_STACK_SIZE - mano.count, c.n);
            mano.count += cabe;
            c.n -= cabe;
            c.normalizar();
        }
    };
    for (int i = 0; i < Horno::SALIDAS; ++i)
        if (dentro(u.xSal, u.y[i])) { sacar(e.salida[i]); return; }
    for (int i = 0; i < Horno::ENTRADAS; ++i)
        if (dentro(u.xEnt, u.y[i])) { mover(e.entrada[i]); return; }
    if (dentro(u.xEnt, u.y[2])) {
        // Aqui solo entra algo que arda (o se saca lo que hay).
        if (mano.isEmpty() || Horno::combustibleDe(mano.blockType).sirve()) mover(e.combustible);
    }
}

// Abre el horno de esa casilla (el inventario con su panel).
void abrirHorno(GameState* state, const Vec3i& pos) {
    GLFWwindow* window = glfwGetCurrentContext();
    g_hornoUI.abierto = true;
    g_hornoUI.pos = pos;
    g_hornos[pos];   // que exista
    state->inventoryOpen = true;
    if (g_playerController) g_playerController->getInput().cancelDoubleTapSprint();
    state->cursorLocked = false;
    if (window) glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    state->mouseLeftPressed = false;
    state->mouseRightPressed = false;
}

// Los cristales de mineral que se quedan sin su roca: caen, con todo lo suyo.
// PEDIDO: "los minerales no tienes que romper el bloque de piedra donde esten;
// si lo haces te da todos los cristales".
// Para el banco: los tres tipos de item suelto mas repetidos, y cuantos son dejados.
std::string censoItemsBanco(GameState* state) {
    std::map<int, int> c;
    int tirados = 0;
    for (const ItemEntity& it : state->items) { ++c[(int)it.blockType]; if (it.tirado) ++tirados; }
    std::vector<std::pair<int, int>> v;
    for (const auto& par : c) v.push_back({ par.second, par.first });
    std::sort(v.rbegin(), v.rend());
    std::string s = "dejados " + std::to_string(tirados);
    for (size_t i = 0; i < v.size() && i < 4; ++i) {
        const char* n = NombreItem::nombreDeItem((BlockType)v[i].second);
        s += ", " + std::to_string(v[i].first) + " " + (n ? n : "?");
    }
    return s;
}

void actualizarCristales(GameState* state) {
    std::vector<Vec3i> quitadas;
    {
        std::lock_guard<std::mutex> lk(g_hornosQuitadosMutex);
        if (g_rocaQuitada.empty()) return;
        quitadas.swap(g_rocaQuitada);
    }
    static const int D[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const Vec3i& p : quitadas) {
        for (const auto& d : D) {
            const int cx = p.x + d[0], cy = p.y + d[1], cz = p.z + d[2];
            const BlockType b = state->world.getBlock(cx, cy, cz);
            if (!Mineral::esCristal(b)) continue;
            int rx, ry, rz;
            Mineral::rocaDe(Mineral::agarreDe(b), rx, ry, rz);
            if (cx + rx != p.x || cy + ry != p.y || cz + rz != p.z) continue;     // agarrado a otra
            const Vec3 pos((float)cx + 0.5f, (float)cy + 0.5f, (float)cz + 0.5f);
            for (int i = 0; i < Mineral::cuantoDa(b); ++i)
                state->spawnItem(pos, Mineral::itemDe(Mineral::especieDe(b)));
            state->world.setBlock(cx, cy, cz, BLOCK_AIR);
        }
    }
}
void sonarHornos(GameState* state, float dt, bool cerrar) {
    static bool abierto = false, sinArchivo = false;
    static float nivel = 0.0f;
    static int ultimoVolumen = -1;
    auto apagar = [&]() {
        if (!abierto) return;
        mciSendStringW(L"stop vw_horno", nullptr, 0, nullptr);
        mciSendStringW(L"close vw_horno", nullptr, 0, nullptr);
        abierto = false;
        ultimoVolumen = -1;
    };
    if (cerrar || !state) { apagar(); return; }

    // El horno que esta cociendo mas cerca.
    float objetivo = 0.0f;
    if (state->screenState == SCREEN_IN_GAME && !state->isPaused) {
        const Vec3 pj = state->player.position;
        for (const auto& h : g_hornos) {
            if (!h.second.ardiendo() || Horno::avisoDe(h.second) != Horno::COCIENDO) continue;
            const float dx = (float)h.first.x + 0.5f - pj.x, dy = (float)h.first.y + 0.5f - (pj.y + 1.0f),
                        dz = (float)h.first.z + 0.5f - pj.z;
            const float v = volumenDeHorno(std::sqrt(dx * dx + dy * dy + dz * dz));
            if (v > objetivo) objetivo = v;
        }
    }
    // Sube y baja suave, no de golpe.
    const float paso = dt * 3.0f;
    if (nivel < objetivo) nivel = (std::min)(objetivo, nivel + paso);
    else nivel = (std::max)(objetivo, nivel - paso);

    if (nivel > 0.0f && !abierto && !sinArchivo) {
        const std::wstring ruta = std::filesystem::path(gamePath("sounds/efectos/horno cocinando.mp3")).wstring();
        std::error_code ec;
        if (!std::filesystem::exists(ruta, ec)) { sinArchivo = true; return; }
        const std::wstring abrir = L"open \"" + ruta + L"\" type mpegvideo alias vw_horno";
        if (mciSendStringW(abrir.c_str(), nullptr, 0, nullptr) != 0) { sinArchivo = true; return; }
        abierto = true;
        mciSendStringW(L"setaudio vw_horno volume to 0", nullptr, 0, nullptr);
        mciSendStringW(L"play vw_horno repeat", nullptr, 0, nullptr);
    }
    if (!abierto) return;
    if (nivel <= 0.0f) { apagar(); return; }
    const int mil = (int)(nivel * 1000.0f);
    if (mil != ultimoVolumen) {
        ultimoVolumen = mil;
        const std::wstring cmd = L"setaudio vw_horno volume to " + std::to_wstring(mil);
        mciSendStringW(cmd.c_str(), nullptr, 0, nullptr);
    }
}

// Los hornos, `dt` segundos despues: cuecen (tambien con la pantalla cerrada),
// el bloque se enciende o se apaga con su fuego, y el que ya no es un horno
// suelta lo que tenia dentro.
void actualizarHornos(GameState* state, float dt) {
    if (dt <= 0.0f) return;
    if (dt > 1.0f) dt = 1.0f;
    std::vector<Vec3i> quitados;
    {
        std::lock_guard<std::mutex> lk(g_hornosQuitadosMutex);
        quitados.swap(g_hornosQuitados);
    }
    for (const Vec3i& p : quitados) {
        auto it = g_hornos.find(p);
        if (it == g_hornos.end()) continue;
        const Vec3 donde((float)p.x + 0.5f, (float)p.y + 0.5f, (float)p.z + 0.5f);
        auto tirar = [&](const Horno::Pila& pila) {
            for (int i = 0; i < pila.n && !pila.vacia(); ++i) state->spawnItem(donde, pila.tipo);
        };
        for (const Horno::Pila& pila : it->second.entrada) tirar(pila);
        tirar(it->second.combustible);
        for (const Horno::Pila& pila : it->second.salida) tirar(pila);
        g_hornos.erase(it);
        if (g_hornoUI.abierto && g_hornoUI.pos == p) g_hornoUI.abierto = false;
    }
    for (auto it = g_hornos.begin(); it != g_hornos.end();) {
        Horno::Estado& e = it->second;
        const Vec3i p = it->first;
        const int hechas = Horno::paso(e, dt);
        if (hechas > 0) g_estad.sumar(Estadisticas::ITEMS_FABRICADOS, hechas);
        const BlockType b = state->world.getBlock(p.x, p.y, p.z);
        // Se enciende o se apaga SIN cambiar hacia donde mira.
        if (esHorno(b) && esHornoEncendido(b) != e.ardiendo())
            state->world.setBlock(p.x, p.y, p.z, hornoCon(giroDeHorno(b), e.ardiendo()));
        const bool abierto = g_hornoUI.abierto && g_hornoUI.pos == p;
        if (e.vacio() && !e.ardiendo() && !abierto) it = g_hornos.erase(it);
        else ++it;
    }
}

void cerrarInventario(GLFWwindow* window) {
    g_gameState->inventoryOpen = false;
    // El horno se queda con lo suyo: solo se cierra su pantalla.
    g_hornoUI.abierto = false;

    // Al cerrar la mesa de refineria, lo que quede en sus casillas vuelve al
    // inventario (o cae al suelo si no cabe): no se pierde nada.
    if (g_refineria.abierta) {
        for (InventorySlot* s : { &g_refineria.entrada, &g_refineria.herramienta }) {
            if (s->isEmpty()) continue;
            bool guardado = false;
            if (esHerramientaGastable(s->blockType)) {
                g_gameState->inventory.addHerramienta(s->blockType, s->vidaMedios);
                guardado = true;
            } else {
                guardado = g_gameState->inventory.addItem(s->blockType, s->count);
            }
            if (!guardado)
                for (int i = 0; i < s->count; ++i)
                    g_gameState->spawnItem(g_gameState->player.position, s->blockType);
            *s = InventorySlot();
        }
        g_refineria.abierta = false;
    }

    // Al cerrar el inventario, devolver el item del cursor al inventario
    // (Una pila INFINITA del creativo no pasa por addItem: repartiria un
    // millon de unidades en mas de cinco mil casillas. Va a la primera libre
    // de las 45, y si no hay, se suelta sin mas: en el catalogo sigue.)
    if (isInfiniteStack(g_gameState->heldSlot.count)) {
        Inventory& inv = g_gameState->inventory;
        for (int k = 0; k < Inventory::SLOTS && k < inv.total(); ++k)
            if (inv.slots[(size_t)k].isEmpty()) { inv.slots[(size_t)k] = g_gameState->heldSlot; break; }
        g_gameState->heldSlot.vaciar();
    }
    if (!g_gameState->heldSlot.isEmpty()) {
        if (!g_gameState->inventory.addItem(g_gameState->heldSlot.blockType, g_gameState->heldSlot.count)) {
            // Si no cabe en el inventario, hacer spawn del item en el mundo
            for (int i = 0; i < g_gameState->heldSlot.count; i++) {
                g_gameState->spawnItem(g_gameState->player.position, g_gameState->heldSlot.blockType);
            }
        }
        g_gameState->heldSlot.blockType = BLOCK_AIR;
        g_gameState->heldSlot.count = 0;
    }

    g_gameState->cursorLocked = true;
    g_gameState->firstMouse = true;
    glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
}

// ¿Se esta escribiendo en un campo de texto de un menu? Cada bandera solo vale
// en la pantalla donde esta su campo: fuera de ella es un resto y no cuenta.
bool campoDeTextoActivo(const GameState* s) {
    if (!s) return false;
    if (s->isEditingWorldName && s->screenState == SCREEN_WORLD_SELECT) return true;
    if ((s->isEditingNewWorldName || s->isEditingNewWorldSeed) && s->screenState == SCREEN_WORLD_CREATE) return true;
    return false;
}
// Al entrar a un mundo no queda ningun campo de texto "abierto".
void soltarCamposDeTexto(GameState* s) {
    if (!s) return;
    s->isEditingWorldName = false;
    s->isEditingNewWorldName = false;
    s->isEditingNewWorldSeed = false;
    s->renombrandoEnPausa = false;
    s->backspacePressed = false;
    g_catalogo.e.escribiendo = false;
    g_libro.escribiendo = false;
}

void rehacerTeclas() {
    for (int k = 0; k <= GLFW_KEY_LAST; ++k) g_traduceTecla[k] = k;
    static const int ACCIONES[] = {
        Opciones::T_ADELANTE, Opciones::T_ATRAS, Opciones::T_IZQUIERDA, Opciones::T_DERECHA,
        Opciones::T_SALTAR, Opciones::T_INVENTARIO, Opciones::T_SOLTAR, Opciones::T_RECOGER,
        Opciones::T_GESTO, Opciones::T_DORMIR, Opciones::T_VOLAR, Opciones::T_RECARGAR,
        Opciones::T_PANTALLA, Opciones::T_OCULTAR_HUD, Opciones::T_DEPURAR, Opciones::T_HITBOX,
        Opciones::T_HOTBAR_DEBUG, Opciones::T_RENDIMIENTO, Opciones::T_AGUA };
    // 1) La tecla de fabrica de cada accion movida se queda muda...
    for (int id : ACCIONES) {
        const int fabrica = Opciones::codigoTecla(Opciones::def(id).porDefecto);
        const int elegida = Opciones::tecla(g_opciones, id);
        if (elegida != fabrica && fabrica >= 0 && fabrica <= GLFW_KEY_LAST)
            g_traduceTecla[fabrica] = GLFW_KEY_UNKNOWN;
    }
    // 2) ...y la elegida hace lo que hacia aquella.
    for (int id : ACCIONES) {
        const int fabrica = Opciones::codigoTecla(Opciones::def(id).porDefecto);
        const int elegida = Opciones::tecla(g_opciones, id);
        if (elegida != fabrica && elegida >= 0 && elegida <= GLFW_KEY_LAST)
            g_traduceTecla[elegida] = fabrica;
    }
    g_traduceTeclaListo = true;
}

// Las teclas de depuracion y F11 cambian cosas que tambien estan en las
// opciones: se anotan alli para que el boton diga lo mismo que el juego.
void anotarOpcion(int id, int valor) {
    if (g_opciones[id] == valor) return;
    g_opciones.v[id] = valor;
    Opciones::guardar(g_opciones, rutaOpciones());
}
void anotarDepuracion() {
    anotarOpcion(Opciones::DBG_HITBOX, g_playerDebug.showHitbox ? 1 : 0);
    anotarOpcion(Opciones::DBG_VELOCIDAD, g_playerDebug.showVelocity ? 1 : 0);
    anotarOpcion(Opciones::DBG_NORMALES, g_playerDebug.showNormals ? 1 : 0);
    anotarOpcion(Opciones::DBG_DIRECCION, g_playerDebug.showMoveDir ? 1 : 0);
    anotarOpcion(Opciones::DBG_ESTADO, g_playerDebug.showStateText ? 1 : 0);
    anotarOpcion(Opciones::DBG_RENDIMIENTO, Profiler::isVisible() ? 1 : 0);
    anotarOpcion(Opciones::DBG_AGUA, g_hidroDebug ? 1 : 0);
    anotarOpcion(Opciones::DBG_HOTBAR, DEBUG_HOTBAR ? 1 : 0);
}
