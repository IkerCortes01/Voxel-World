#pragma once
// ============================================================================
// ⭐ EL CIELO A MEDIA RESOLUCION
// ============================================================================
// PEDIDO: "mejora la optimizacion a 100 fps por defecto para siempre".
//
// MEDIDO (el perfil del propio juego, en la HD 4000, nevando y con el cielo
// cubierto): de los ~28 ms de cada cuadro, entre 7 y 17 eran del CIELO. No es
// CPU: son las nubes, cientos de bolas grandes y translucidas, una encima de
// otra, cada pixel con su ruido y su luz. Es relleno de pixeles puro.
//
// Las nubes son manchas suaves: a la mitad de ancho y de alto se ven igual, y
// son CUATRO veces menos pixeles que sombrear. Asi que el cielo entero se
// dibuja en una esquina de la pantalla, a media resolucion, se copia a una
// textura y esa textura se estira a toda la pantalla, de fondo. El mundo se
// dibuja despues, encima y a resolucion completa, como siempre.
//
// No usa framebuffers (el motor no los carga): solo glViewport y
// glCopyTexSubImage2D, que estan en cualquier OpenGL.
//
//     CieloBarato c;
//     if (c.empezar(ancho, alto)) { ...dibujar el cielo...; c.acabar(); }
// ============================================================================

#include "TerrenoGL.h"

namespace Render {

struct CieloBarato {
    GLuint tex = 0;
    int tw = 0, th = 0;         // lo que mide la textura
    int w = 0, h = 0;           // la pantalla
    int cw = 0, ch = 0;         // el trozo donde se dibuja el cielo

    // ⭐ CUANTO SE REDUCE, SEGUN LO QUE CUESTA. A la mitad (2) de entrada; si
    // aun asi el cielo se come el cuadro (medido en la UHD 620: 11-16 ms a la
    // mitad), pasa a un tercio: 9 veces menos pixeles que a tamano completo
    // en vez de 4. Las nubes son manchas suaves y se ven igual. Cuando sobra
    // tiempo vuelve a la mitad. Ver `regular`.
    static constexpr int DIVISOR_MIN = 2, DIVISOR_MAX = 3;
    int divisor = DIVISOR_MIN;
    double msMedio = 0.0;       // lo que cuesta el cielo, promediado
    int cuadros = 0;

    // Lo que mide el cielo reducido, sin bajar de un minimo.
    static void reducido(int ancho, int alto, int& cw, int& ch, int divisor = DIVISOR_MIN) {
        if (divisor < 1) divisor = 1;
        cw = (ancho + divisor - 1) / divisor;
        ch = (alto + divisor - 1) / divisor;
        if (cw < 1) cw = 1;
        if (ch < 1) ch = 1;
    }

    // Se le pasa lo que costo el cielo este cuadro (ms). Cada 60 cuadros mira
    // la media: por encima de 3 ms reduce mas, por debajo de 1 ms afloja.
    // Con ese hueco entre los dos umbrales no va y viene cuadro a cuadro.
    void regular(double ms) {
        msMedio += ms;
        if (++cuadros < 60) return;
        const double media = msMedio / cuadros;
        msMedio = 0.0;
        cuadros = 0;
        if (media > 3.0 && divisor < DIVISOR_MAX) ++divisor;
        else if (media < 1.0 && divisor > DIVISOR_MIN) --divisor;
    }

    // Deja el viewport en el trozo reducido. false = no se puede (se dibuja
    // el cielo normal, a resolucion completa).
    bool empezar(int ancho, int alto) {
        if (ancho < 64 || alto < 64) return false;
        if (tex == 0) glGenTextures(1, &tex);
        if (tex == 0) return false;
        w = ancho; h = alto;
        reducido(w, h, cw, ch, divisor);
        glViewport(0, 0, cw, ch);
        return true;
    }

    // Copia el trozo y lo estira a toda la pantalla. Deja el viewport entero.
    void acabar() {
        constexpr GLenum BORDE = 0x812F;          // GL_CLAMP_TO_EDGE
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_TEXTURE_BIT | GL_CURRENT_BIT);
        if (pglUseProgram) pglUseProgram(0);
        if (pglActiveTexture) pglActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, tex);
        if (cw != tw || ch != th) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, cw, ch, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, BORDE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, BORDE);
            tw = cw; th = ch;
        }
        glReadBuffer(GL_BACK);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, cw, ch);

        glViewport(0, 0, w, h);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_BLEND);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_FOG);
        glDisable(GL_LIGHTING);
        glEnable(GL_TEXTURE_2D);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);  glPushMatrix(); glLoadIdentity();
        glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        glBegin(GL_QUADS);
        glTexCoord2f(0.0f, 0.0f); glVertex2f(-1.0f, -1.0f);
        glTexCoord2f(1.0f, 0.0f); glVertex2f( 1.0f, -1.0f);
        glTexCoord2f(1.0f, 1.0f); glVertex2f( 1.0f,  1.0f);
        glTexCoord2f(0.0f, 1.0f); glVertex2f(-1.0f,  1.0f);
        glEnd();
        glMatrixMode(GL_PROJECTION); glPopMatrix();
        glMatrixMode(GL_MODELVIEW);  glPopMatrix();
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glPopAttrib();
        glDepthMask(GL_TRUE);
    }
};

}  // namespace Render
