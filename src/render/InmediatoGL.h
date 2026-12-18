#pragma once
// ============================================================================
// ⭐ EL BACKEND OPENGL DEL GRABADOR (ver Inmediato.h)
// ============================================================================
// Se incluye en main.cpp JUSTO DESPUES de <gl/GL.h> y del bloque de los VBO.
// Al final de este archivo, siete macros desvian glBegin, glEnd, glVertex2f,
// glVertex3f, glColor3f, glColor4f y glTexCoord2f al grabador. Son las UNICAS
// variantes de dibujo inmediato que usa el juego (medido: no hay glVertex2i,
// glColor4ub, glNormal...). Si alguien anade otra, va directa al driver y
// sigue funcionando: solo que sin lote.
//
// Tambien pasan por aqui glPopAttrib, glNewList, glEndList y glCallList,
// porque cambian el color "actual" por debajo del grabador.
//
// LAS LISTAS DE OPENGL VAN TAL CUAL. Una lista grabada con glBegin y sin
// glColor dentro usa el color de quien la LLAMA (el tinte de un icono). Un
// lote mete el color en cada vertice, asi que lo "hornearia" al grabarla y el
// tinte dejaria de funcionar. Mientras se graba una lista, todo va directo.
//
// EL INTERRUPTOR: con la variable de entorno VW_SIN_LOTES=1 todo va directo
// al driver, como antes. Sirve para comparar los dos caminos con el [FPS] del
// registro, y de red si un driver hiciera algo raro.
// ============================================================================

#include <windows.h>
#include <GL/gl.h>
#include <cstdlib>
#include "Inmediato.h"

namespace Render {
namespace Inmediato {

// Hasta cuantos vertices sale mas barato reenviarlos uno a uno que montar los
// arrays. Un lote por arrays son ~14 llamadas fijas (guardar el estado de
// cliente, punteros, dibujar, restaurar); un cuadro suelto en inmediato son
// ~6-12. Por encima de 16 vertices los arrays ganan siempre.
constexpr int DIRECTO_HASTA = 16;

namespace gl {
// GL 1.5 / 2.0, por wglGetProcAddress (el gl.h de Windows se quedo en 1.1).
// Propios, para no depender del orden de las declaraciones de main.cpp.
typedef void (APIENTRY *PFN_BindBuffer)(GLenum, GLuint);
typedef void (APIENTRY *PFN_DisableVertexAttribArray)(GLuint);
inline PFN_BindBuffer bindBuffer = nullptr;
inline PFN_DisableVertexAttribArray disableAttrib = nullptr;
inline bool cargado = false;
constexpr GLenum BUFFER_ARRAY = 0x8892;      // GL_ARRAY_BUFFER

inline void cargar() {
    if (cargado) return;
    cargado = true;
    bindBuffer = (PFN_BindBuffer)wglGetProcAddress("glBindBuffer");
    disableAttrib = (PFN_DisableVertexAttribArray)wglGetProcAddress("glDisableVertexAttribArray");
}

inline void dibujar(void*, unsigned modo, const Vertice* v, int n) {
    if (n <= 0) return;
    if (n <= DIRECTO_HASTA) {
        // Pocos vertices: tal cual, sin repetir color ni coordenada iguales.
        ::glBegin(modo);
        float c[4] = { -1e30f, 0, 0, 0 }, t[2] = { -1e30f, 0 };
        for (int i = 0; i < n; ++i) {
            const Vertice& p = v[i];
            if (p.r != c[0] || p.g != c[1] || p.b != c[2] || p.a != c[3]) {
                c[0] = p.r; c[1] = p.g; c[2] = p.b; c[3] = p.a;
                ::glColor4f(p.r, p.g, p.b, p.a);
            }
            if (p.u != t[0] || p.v != t[1]) {
                t[0] = p.u; t[1] = p.v;
                ::glTexCoord2f(p.u, p.v);
            }
            ::glVertex3f(p.x, p.y, p.z);
        }
        ::glEnd();
        return;
    }
    cargar();
    // ⚠️ El estado de cliente se guarda entero: incluye el VBO atado y los
    // arrays genericos (el terreno usa el 0..3). Un array que se quedara
    // encendido de otro pase haria que el lote leyera de el.
    glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
    if (bindBuffer) bindBuffer(BUFFER_ARRAY, 0);      // punteros de memoria, no de VBO
    if (disableAttrib) for (GLuint a = 0; a < 4; ++a) disableAttrib(a);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_INDEX_ARRAY);
    glDisableClientState(GL_EDGE_FLAG_ARRAY);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    const GLsizei paso = (GLsizei)sizeof(Vertice);
    glVertexPointer(3, GL_FLOAT, paso, &v[0].x);
    glTexCoordPointer(2, GL_FLOAT, paso, &v[0].u);
    glColorPointer(4, GL_FLOAT, paso, &v[0].r);
    glDrawArrays(modo, 0, n);
    glPopClientAttrib();
}

inline void leerActual(void*, float color[4], float tex[2]) {
    GLfloat t[4] = { 0, 0, 0, 1 };
    glGetFloatv(GL_CURRENT_COLOR, color);
    glGetFloatv(GL_CURRENT_TEXTURE_COORDS, t);
    tex[0] = t[0];
    tex[1] = t[1];
}
inline void fijarColor(void*, const float c[4]) { ::glColor4f(c[0], c[1], c[2], c[3]); }
inline void fijarTex(void*, const float t[2]) { ::glTexCoord2f(t[0], t[1]); }
} // namespace gl

// El grabador del juego (un solo hilo: el de dibujo).
//
// ⭐ SIN "static" DENTRO DE LA FUNCION (2026-12-17). PEDIDO: "has un agente que
// mejore el rendiminto y tiempo de carga y actualizacion".
// grabadora() y desactivado() se llaman en CADA glVertex/glColor/glTexCoord
// (miles por cuadro: los colibries, la lluvia, el HUD). Con una variable
// "static" local, MSVC comprueba en cada llamada si ya esta inicializada (la
// guarda de los static con hilos: leer el TLS y comparar). MEDIDO (VW_MUESTREO,
// banco, escena H): desactivado() 1,8 % y grabadora() 1,0 % de las muestras del
// hilo principal, solo en esa comprobacion. Como variables "inline" del espacio
// de nombres se inicializan una vez antes de main y la llamada es una lectura.
// Mismo comportamiento: el mismo backend y el mismo VW_SIN_LOTES.
inline Grabadora crearGrabadora() {
    Grabadora r;
    r.backend.dibujar = &gl::dibujar;
    r.backend.leerActual = &gl::leerActual;
    r.backend.fijarColor = &gl::fijarColor;
    r.backend.fijarTex = &gl::fijarTex;
    return r;
}
inline Grabadora g_grabadora = crearGrabadora();
inline Grabadora& grabadora() { return g_grabadora; }

// Directo al driver: grabando una lista, o con VW_SIN_LOTES=1.
inline int g_listas = 0;
inline const bool g_sinLotes = [] {
    const char* e = std::getenv("VW_SIN_LOTES");
    return e && e[0] == '1';
}();
inline bool desactivado() { return g_sinLotes; }
inline bool directo() { return g_listas > 0 || desactivado(); }

// ---- las funciones a las que apuntan las macros ----
inline void glBegin_(GLenum m)                 { if (directo()) ::glBegin(m); else grabadora().empezar(m); }
inline void glEnd_()                           { if (directo()) ::glEnd(); else grabadora().terminar(); }
inline void glVertex3f_(float x, float y, float z) { if (directo()) ::glVertex3f(x, y, z); else grabadora().vertice(x, y, z); }
inline void glColor4f_(float r, float g, float b, float a) { if (directo()) ::glColor4f(r, g, b, a); else grabadora().color(r, g, b, a); }
inline void glTexCoord2f_(float u, float v)    { if (directo()) ::glTexCoord2f(u, v); else grabadora().texCoord(u, v); }

// Las mascaras de cada glPushAttrib: solo si guardo GL_CURRENT_BIT puede el
// glPopAttrib devolver otro color, y solo entonces hay que volver a leerlo
// (glGetFloatv es una consulta al driver: mejor no hacerla por nada).
inline GLbitfield g_mascaras[64];
inline int g_nMascaras = 0;
inline void glPushAttrib_(GLbitfield m) {
    if (g_nMascaras < 64) g_mascaras[g_nMascaras] = m;
    ++g_nMascaras;
    ::glPushAttrib(m);
}
inline void glPopAttrib_() {
    Grabadora& g = grabadora();
    g.vaciar();                  // lo pendiente, con el estado de ANTES
    ::glPopAttrib();
    bool tocaColor = true;       // pila desconocida: por si acaso
    if (g_nMascaras > 0) {
        --g_nMascaras;
        if (g_nMascaras < 64) tocaColor = (g_mascaras[g_nMascaras] & GL_CURRENT_BIT) != 0;
    }
    if (tocaColor) g.olvidar();
}
inline void glNewList_(GLuint lista, GLenum modo) {
    grabadora().vaciar();
    ::glNewList(lista, modo);
    ++g_listas;
}
inline void glEndList_() {
    ::glEndList();
    if (g_listas > 0) --g_listas;
    grabadora().olvidar();       // con GL_COMPILE los glColor no se ejecutaron
}
inline void glCallList_(GLuint lista) {
    Grabadora& g = grabadora();
    g.vaciar();
    ::glCallList(lista);
    g.olvidar();                 // la lista pudo cambiar el color
}

// Una vez por cuadro, para el registro: devuelve lo del cuadro y lo pone a 0.
inline Estadisticas tomarEstadisticas() {
    Grabadora& g = grabadora();
    g.vaciar();
    const Estadisticas e = g.est;
    g.est = Estadisticas{};
    return e;
}

} // namespace Inmediato
} // namespace Render

// ⭐ LAS MACROS. Despues de este punto, todo glBegin/glVertex/glColor/glEnd del
// juego pasa por el grabador. Para llamar al driver de verdad: ::glBegin(...)
// no sirve (la macro se expande igual); usar las de Render::Inmediato::gl.
#define glBegin(m)              ::Render::Inmediato::glBegin_(m)
#define glEnd()                 ::Render::Inmediato::glEnd_()
#define glVertex2f(x, y)        ::Render::Inmediato::glVertex3f_((float)(x), (float)(y), 0.0f)
#define glVertex3f(x, y, z)     ::Render::Inmediato::glVertex3f_((float)(x), (float)(y), (float)(z))
#define glColor3f(r, g, b)      ::Render::Inmediato::glColor4f_((float)(r), (float)(g), (float)(b), 1.0f)
#define glColor4f(r, g, b, a)   ::Render::Inmediato::glColor4f_((float)(r), (float)(g), (float)(b), (float)(a))
#define glTexCoord2f(u, v)      ::Render::Inmediato::glTexCoord2f_((float)(u), (float)(v))
#define glPushAttrib(m)         ::Render::Inmediato::glPushAttrib_((GLbitfield)(m))
#define glPopAttrib()           ::Render::Inmediato::glPopAttrib_()
#define glNewList(l, m)         ::Render::Inmediato::glNewList_((GLuint)(l), (GLenum)(m))
#define glEndList()             ::Render::Inmediato::glEndList_()
#define glCallList(l)           ::Render::Inmediato::glCallList_((GLuint)(l))
