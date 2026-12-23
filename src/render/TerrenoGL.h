#pragma once

#include <windows.h>
#include <GL/gl.h>
#include <string>
#include <iostream>
#include <fstream>
#include <vector>
#include <filesystem>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

// ============================================================================
// EL CAMINO MODERNO PARA DIBUJAR EL TERRENO: ARRAY DE TEXTURAS + SHADER
// ============================================================================
// POR QUE EXISTE ESTE ARCHIVO
// ----------------------------------------------------------------------------
// El pase opaco costaba una llamada de dibujo POR TEXTURA Y POR CHUNK: unas
// once por chunk, ~400 por frame. Medido, cada una salia a 4,5 us de CPU en
// el driver, o sea ~1,8 ms de los 2,5 que costaba el frame entero.
//
// La solucion clasica es un ATLAS: meter las 73 texturas de bloque en una
// sola imagen grande y dibujar el chunk de una vez. AQUI NO SIRVE, y conviene
// dejarlo escrito para que nadie lo intente otra vez:
//
//     El greedy meshing fusiona caras vecinas en un solo rectangulo y emite
//     UV de 0 a 7 (o lo que mida la fusion), confiando en GL_REPEAT para
//     TESELAR la textura a lo largo del quad. Con un sub-rectangulo de atlas,
//     esas UV se salen de su casilla y barren el atlas entero: basura.
//
// La solucion que SI vale es un ARRAY DE TEXTURAS (GL_TEXTURE_2D_ARRAY): N
// capas de 16x16, cada textura en la suya. El repetido se aplica a s y t
// DENTRO de cada capa, asi que el greedy sigue funcionando exactamente igual,
// y un chunk entero se dibuja con tres llamadas (macizo, recortado, agua).
//
// Encaja porque TODAS las texturas que el mesher puede pedir son de 16x16:
// los bloques, las cinco de objetos que usan algunos bloques, y los cuadros
// de animacion del agua y del horno (que ya se cortan en trozos de 16x16 al
// cargarlos).
//
// Muestrear un array de texturas exige un shader, y por eso este archivo trae
// tambien el programa de terreno. El resto del motor (HUD, menus, la mano)
// sigue en fixed-function sin enterarse: el driver de esta maquina entrega un
// contexto 4.6 en modo COMPATIBILIDAD aunque el juego pida 2.1, asi que las
// dos cosas conviven.
//
// Si algo de esto falta en la maquina del jugador, `disponible()` devuelve
// false y el motor sigue por el camino de siempre. Nadie se queda sin jugar
// por no tener shaders.
// ============================================================================

namespace Render {

// Constantes que el gl.h de Windows (que se quedo en OpenGL 1.1) no declara.
#ifndef GL_TEXTURE_2D_ARRAY
#define GL_TEXTURE_2D_ARRAY 0x8C1A
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER   0x8B31
#define GL_COMPILE_STATUS  0x8B81
#define GL_LINK_STATUS     0x8B82
#define GL_INFO_LOG_LENGTH 0x8B84
#endif

typedef void (APIENTRY *PFN_glTexImage3D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*);
typedef void (APIENTRY *PFN_glTexSubImage3D)(GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei, GLenum, GLenum, const void*);
typedef void (APIENTRY *PFN_glActiveTexture)(GLenum);
typedef GLuint (APIENTRY *PFN_glCreateShader)(GLenum);
typedef void (APIENTRY *PFN_glShaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void (APIENTRY *PFN_glCompileShader)(GLuint);
typedef void (APIENTRY *PFN_glGetShaderiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRY *PFN_glGetShaderInfoLog)(GLuint, GLsizei, GLsizei*, char*);
typedef GLuint (APIENTRY *PFN_glCreateProgram)(void);
typedef void (APIENTRY *PFN_glAttachShader)(GLuint, GLuint);
typedef void (APIENTRY *PFN_glLinkProgram)(GLuint);
typedef void (APIENTRY *PFN_glGetProgramiv)(GLuint, GLenum, GLint*);
typedef void (APIENTRY *PFN_glGetProgramInfoLog)(GLuint, GLsizei, GLsizei*, char*);
typedef void (APIENTRY *PFN_glUseProgram)(GLuint);
typedef void (APIENTRY *PFN_glDeleteShader)(GLuint);
typedef GLint (APIENTRY *PFN_glGetUniformLocation)(GLuint, const char*);
typedef void (APIENTRY *PFN_glUniform1i)(GLint, GLint);
typedef void (APIENTRY *PFN_glUniform1f)(GLint, GLfloat);
typedef void (APIENTRY *PFN_glUniform2f)(GLint, GLfloat, GLfloat);
typedef void (APIENTRY *PFN_glUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRY *PFN_glUniform4fv)(GLint, GLsizei, const GLfloat*);
typedef void (APIENTRY *PFN_glBindAttribLocation)(GLuint, GLuint, const char*);
typedef void (APIENTRY *PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
typedef void (APIENTRY *PFN_glEnableVertexAttribArray)(GLuint);
typedef void (APIENTRY *PFN_glDisableVertexAttribArray)(GLuint);

// ⭐ LOS MIPMAPS, QUE ESTE MOTOR NO TENIA.
//
// Sin ellos, una textura mas grande que el area que ocupa en pantalla CENTELLEA
// al moverse: cada frame se muestrea un texel distinto de los muchos que caen
// dentro de un mismo pixel. Con 16x16 apenas se notaba; con una textura HD de
// 2048x2048 el suelo entero hierve.
//
// `glGenerateMipmap` es de GL 3.0, asi que va por wglGetProcAddress como todo
// lo demas de este header. Si la GPU no lo trae, se queda en nullptr y el motor
// sigue como siempre -- sin mipmaps, pero funcionando.
typedef void (APIENTRY *PFN_glGenerateMipmap)(GLenum);
typedef void (APIENTRY *PFN_glGetProgramBinary)(GLuint, GLsizei, GLsizei*, GLenum*, void*);
typedef void (APIENTRY *PFN_glProgramBinary)(GLuint, GLenum, const void*, GLsizei);
typedef void (APIENTRY *PFN_glProgramParameteri)(GLuint, GLenum, GLint);

inline PFN_glTexImage3D              pglTexImage3D = nullptr;
inline PFN_glTexSubImage3D           pglTexSubImage3D = nullptr;
inline PFN_glGenerateMipmap          pglGenerateMipmap = nullptr;
inline PFN_glGetProgramBinary        pglGetProgramBinary = nullptr;     // opcionales: la cache de programas
inline PFN_glProgramBinary           pglProgramBinary = nullptr;
inline PFN_glProgramParameteri       pglProgramParameteri = nullptr;
inline PFN_glActiveTexture           pglActiveTexture = nullptr;
inline PFN_glCreateShader            pglCreateShader = nullptr;
inline PFN_glShaderSource            pglShaderSource = nullptr;
inline PFN_glCompileShader           pglCompileShader = nullptr;
inline PFN_glGetShaderiv             pglGetShaderiv = nullptr;
inline PFN_glGetShaderInfoLog        pglGetShaderInfoLog = nullptr;
inline PFN_glCreateProgram           pglCreateProgram = nullptr;
inline PFN_glAttachShader            pglAttachShader = nullptr;
inline PFN_glLinkProgram             pglLinkProgram = nullptr;
inline PFN_glGetProgramiv            pglGetProgramiv = nullptr;
inline PFN_glGetProgramInfoLog       pglGetProgramInfoLog = nullptr;
inline PFN_glUseProgram              pglUseProgram = nullptr;
inline PFN_glDeleteShader            pglDeleteShader = nullptr;
inline PFN_glGetUniformLocation      pglGetUniformLocation = nullptr;
inline PFN_glUniform1i               pglUniform1i = nullptr;
inline PFN_glUniform1f               pglUniform1f = nullptr;
inline PFN_glUniform2f               pglUniform2f = nullptr;
inline PFN_glUniform3f               pglUniform3f = nullptr;
inline PFN_glUniform4fv              pglUniform4fv = nullptr;   // opcional (la mata que se mueve)
inline PFN_glBindAttribLocation      pglBindAttribLocation = nullptr;
inline PFN_glVertexAttribPointer     pglVertexAttribPointer = nullptr;
inline PFN_glEnableVertexAttribArray pglEnableVertexAttribArray = nullptr;
inline PFN_glDisableVertexAttribArray pglDisableVertexAttribArray = nullptr;

// ----------------------------------------------------------------------------
// EL VERTICE
// ----------------------------------------------------------------------------
// 24 bytes, los mismos que ocupaba el formato fijo GL_T2F_C4UB_V3F, pero el
// byte que alli era el alfa del color (siempre 1, nunca se leyo) pasa a ser
// la CAPA del array de texturas. O sea: se gana el array sin engordar ni un
// byte el trafico de vertices, que en una grafica integrada es lo que manda.
//
//     0  x,y,z    3 floats
//    12  u,v      2 floats   (pueden pasar de 1: el greedy tesela)
//    20  r,g,b    3 bytes    (la luz horneada de la cara)
//    23  capa     1 byte     (hasta 256 texturas distintas)
constexpr int ATRIB_POS   = 0;
constexpr int ATRIB_UV    = 1;
constexpr int ATRIB_COLOR = 2;
constexpr int ATRIB_CAPA  = 3;

inline const char* VERTEX_SHADER = R"(#version 130
in vec3  aPos;
in vec2  aUV;
in vec3  aColor;
in float aCapa;

out vec2 vUV;
out vec3 vColor;
flat out float vCapa;
out vec3 vOjo;
out float vEspuma;      // la espuma de la cresta de la ola (0 = nada)
out vec2 vMundo;        // donde cae el fragmento, para el grano de la espuma
out float vAlto;        // y su altura: el agua que cae se texturiza con la posicion (ver main)

// VHFE: el oleaje del agua. x = la altura de la ola en bloques (0 = no es el
// pase del agua), y = el tiempo.
uniform vec2 uOla;
// ⭐ EL OCEANO NUEVO (render/OceanoGL.h). uMareaOceano: lo que sube o baja el
// mar (bloques). vMarTop = 1 en la lamina de mar a la cota (62-63): el
// fragmento la descarta donde la malla del oceano dibuja su mar.
uniform float uMareaOceano;
out float vMarTop;

// La mata de pasto que se mueve (ver main).
uniform float uCapaMata;      // la capa de su textura en el array; -1 = no hay
uniform float uCapaHoja;      // la de las briznas 3D (#hoja_pasto); -1 = no hay
uniform float uCapaFlora;     // el atlas de las flores 3D (render/Flora3D.h); -1 = no hay
uniform float uCapaFollaje;   // el de las hojas de los arboles (render/Follaje3D.h); -1 = no hay
// ⭐ 2026-12-20: el follaje se mueve RIGIDO, ramillete a ramillete (FollajeArbol.h).
// 1 = la UV trae ancla + peso; 0 = el peso por vertice de antes (VOXELWORLD_HOJAS_BLOQUE=1).
uniform float uFollajeRigido;
uniform float uVientoFollaje; // el viento del clima, 0..1 (g_clima.p.viento)
uniform float uTiempoMata;
uniform int   uNumEmpuje;
uniform vec4  uEmpuje[16];    // quien la aparta: xyz y radio (radio < 0: esfera, el cuerpo hueso a hueso)

// ⭐ LA FLOR SE DOBLA COMO UN CUERPO (2026-12-15, ver Flora3D.h). PEDIDO: "que
// si reaccionen por el jugador y items etc, pero que su modelo no se deforme".
// Espejo EXACTO de Flora3D::doblar (test_flora3d.cpp lo comprueba): el eje se
// curva en arco hasta L0 y sigue recto; el vertice se lleva con el marco del
// eje en su ANCLA (rotacion + traslacion): las piezas no se estiran.
vec3 doblarFlor(vec3 o, float ancla, vec2 b) {
    float ang = length(b);
    vec2 d = ang > 1e-5 ? b / ang : vec2(1.0, 0.0);
    float kap = max(ang, 1e-5) / 0.45;          // Flora3D::L0_DOBLEZ
    float aa = min(ancla, 0.45);
    float phi = kap * aa;
    float sh = sin(0.5 * phi);
    float sp = sin(phi), cp = cos(phi);
    float resto = ancla - aa;
    float cd = 2.0 * sh * sh / kap + resto * sp;
    float cu = sp / kap + resto * cp;
    vec3 r = vec3(o.x, o.y - ancla, o.z);
    float od = dot(r.xz, d);
    vec2 l = r.xz - d * od;
    float od2 = od * cp + r.y * sp;
    float oy2 = r.y * cp - od * sp;
    return vec3(l.x + d.x * (cd + od2), cu + oy2, l.y + d.y * (cd + od2));
}

void main() {
    // Se usan las matrices de la tuberia fija: el resto del motor las sigue
    // moviendo con glTranslatef/glRotatef y asi no hay dos verdades sobre
    // donde esta la camara. En un contexto de compatibilidad siguen ahi.
    // Dos trenes de ola cruzados. Sus longitudes (8 y 16/3 bloques) caben un
    // numero entero de veces en un chunk, asi que la ola no se rompe en el
    // borde aunque la posicion venga en coordenadas del chunk.
    vec3 p = aPos;
    vec2 uv = aUV;
    vEspuma = 0.0;
    vMundo = aPos.xz;
    vAlto = aPos.y;

    // ⭐ LA MATA DE PASTO SE MUEVE (render/MataPasto.h). PEDIDO: "un modelo 3D
    // de hierba que reacciona al movimiento con el jugador, entidades [...] e
    // items". Solo la PUNTA (v = 1) se desplaza; la base queda clavada al
    // suelo, asi que la mata se dobla en vez de deslizarse. Brisa suave por
    // posicion + empuje radial de quien pase cerca (hasta 8: jugador, animales,
    // colibries, items). En la GPU: no hay que volver a mallar nada.
    // 2026-12-05: tambien las briznas 3D (uCapaHoja). El peso es la ALTURA en
    // la brizna (v: 0 base, 1 punta) al cuadrado: se curva como una hoja de
    // verdad, no se inclina rigida. Rafagas que viajan por el campo + temblor
    // propio de cada brizna. Y lo que pasa la aparta y la aplasta.
    // 2026-12-13: Y LAS FLORES 3D (Flora3D.h). Su UV es del atlas, asi que el
    // peso del viento (0 suelo .. 1 lo mas alto) viaja en la parte ENTERA de
    // la U (1..15) y se quita aqui, antes de muestrear.
    // 2026-12-15: las flores ya NO van por aqui (se deformaban: cada vertice se
    // apartaba por su cuenta). Ahora llevan su esqueleto (raiz + ancla) en la
    // U y se doblan enteras, mas abajo. El peso por vertice queda para el follaje.
    float pesoFlora = -1.0;
    if (uCapaFollaje >= 0.0 && abs(aCapa - uCapaFollaje) < 0.5 && uFollajeRigido > 0.5) {
        // ⭐ LA COPA SE MUEVE SIN PERDER LA FORMA (2026-12-20). PEDIDO: "se muevan
        // con el aire y con el jugador reaccionan sin perder su forma, solo
        // moviendose". ESPEJO EXACTO de Follaje::decodificar + Follaje::desplazar
        // (FollajeArbol.h; test_follaje_arbol.cpp). Todo se calcula en el ANCLA
        // del vertice (su nudo): las cuatro esquinas de un ramillete reciben el
        // mismo desplazamiento y el ramillete se traslada entero, rigido. Las
        // ramitas y las ramas llevan en cada punta el ancla de su nudo: se
        // tienden entre ellos, del tronco (peso 0, quieto) a la punta.
        float cod = floor(aUV.x);
        uv.x -= cod;
        cod -= 1.0;
        float qx = floor((cod + 0.5) / 16.0);
        float peso = (cod - qx * 16.0) / 15.0;
        float cv = floor(aUV.y);
        uv.y -= cv;
        float qz = floor((cv + 0.5) / 64.0);
        float qy = cv - qz * 64.0;
        vec3 A = floor(aPos) + (vec3(qx, qy, qz) - 32.0) / 16.0;
        vec2 dv = vec2(0.82, 0.57);
        float fase = fract(sin(dot(A, vec3(12.9898, 78.233, 37.719))) * 43758.5453) * 6.2831853;
        float raf = 0.5 + 0.5 * sin(dot(A.xz, dv) * 0.21 - uTiempoMata * 1.4);
        raf *= raf;
        float fuerza = 0.35 + 1.30 * uVientoFollaje;
        float empuja = (0.020 + 0.070 * raf) * fuerza;
        float tiembla = sin(uTiempoMata * (2.1 + 1.6 * uVientoFollaje) + fase) * (0.010 + 0.030 * uVientoFollaje);
        vec3 d = vec3(dv.x * empuja - dv.y * tiembla, 0.0, dv.y * empuja + dv.x * tiembla) * peso;
        d.y = sin(uTiempoMata * 2.7 + fase * 1.7) * (0.006 + 0.014 * uVientoFollaje) * peso;
        for (int i = 0; i < 16; ++i) {
            if (i >= uNumEmpuje) break;
            vec4 e = uEmpuje[i];
            vec3 q = A - e.xyz;
            float k = 0.0;
            vec2 fuera = vec2(0.0, 1.0);
            if (e.w > 0.0) {
                float dist = length(q.xz);
                if (dist < e.w && q.y > -0.8 && q.y < 2.2) {
                    k = 1.0 - dist / e.w;
                    if (dist > 0.001) fuera = q.xz / dist;
                }
            } else {
                float r = -e.w + 0.35;
                float dist = length(q);
                if (dist < r) {
                    k = 1.0 - dist / r;
                    float dh = length(q.xz);
                    if (dh > 0.001) fuera = q.xz / dh;
                }
            }
            if (k > 0.0) {
                k = k * k * (3.0 - 2.0 * k) * (0.25 + 0.75 * peso);
                d.xz += fuera * (k * 0.38);
                d.y += k * 0.10;
            }
        }
        p = aPos + d;
    } else if (uCapaFollaje >= 0.0 && abs(aCapa - uCapaFollaje) < 0.5) {
        float cod = floor(aUV.x);
        uv.x -= cod;
        pesoFlora = clamp((cod - 1.0) / 14.0, 0.0, 1.0);
    }
    if (uCapaFlora >= 0.0 && abs(aCapa - uCapaFlora) < 0.5) {
        // El esqueleto (Flora3D::uFlora/desFlora): u + 1 + ancla + 64 * desp.
        float cod = floor(aUV.x);
        uv.x -= cod;
        float c = cod - 1.0;
        float desp = floor((c + 0.5) / 64.0);
        float ancla = (c - desp * 64.0) * (1.0 / 32.0);
        float oy = floor((desp + 0.5) / 9.0);
        float r9 = desp - oy * 9.0;
        float oz = floor((r9 + 0.5) / 3.0);
        vec3 raiz = floor(aPos) - vec3(r9 - oz * 3.0, oy, oz) + vec3(1.5, 1.0, 1.5);
        // UNA flexion para toda la planta, medida en SU eje (no en el vertice):
        // el viento (rafagas que cruzan el campo + su temblor)...
        vec2 dirViento = vec2(0.82, 0.57);
        float rafaga = 0.5 + 0.5 * sin(dot(raiz.xz, dirViento) * 0.21 - uTiempoMata * 1.4);
        rafaga = rafaga * rafaga;
        float temblor = sin(uTiempoMata * 4.3 + raiz.x * 3.1 + raiz.z * 2.7);
        vec2 b = dirViento * (0.03 + 0.08 * rafaga) + vec2(-dirViento.y, dirViento.x) * (temblor * 0.025);
        // ...y quien la aparta: el punto del eje (0..1,1 bloques) mas cercano.
        // El margen (0,22) es lo que abren hojas y petalos alrededor del tallo.
        for (int i = 0; i < 16; ++i) {
            if (i >= uNumEmpuje) break;
            vec4 e = uEmpuje[i];
            vec3 q = vec3(raiz.x, raiz.y + clamp(e.y - raiz.y, 0.0, 1.1), raiz.z);
            vec2 dh = raiz.xz - e.xz;
            float dist = e.w > 0.0 ? length(dh) : length(q - e.xyz);
            float rad = abs(e.w) + 0.22;
            float alto = raiz.y - e.y;
            if (dist < rad && (e.w < 0.0 || (alto > -2.0 && alto < 2.2))) {
                float k = 1.0 - dist / rad;
                k = k * k * (3.0 - 2.0 * k);
                float lh = length(dh);
                // Justo encima (sin direccion): se tumba hacia un lado propio.
                vec2 fuera = lh > 0.01 ? dh / lh : vec2(cos(raiz.x * 7.1 + raiz.z * 3.7), sin(raiz.x * 7.1 + raiz.z * 3.7));
                b += fuera * (k * 1.25);
            }
        }
        float lb = length(b);
        if (lb > 1.30) b *= 1.30 / lb;             // Flora3D::DOBLEZ_MAX: casi tumbada, nunca dentro del suelo
        p = raiz + doblarFlor(aPos - raiz, ancla, b);
    }
    bool esMata = (uCapaMata >= 0.0 && abs(aCapa - uCapaMata) < 0.5) ||
                  (uCapaHoja >= 0.0 && abs(aCapa - uCapaHoja) < 0.5) || pesoFlora >= 0.0;
    if (esMata) {
        float h = pesoFlora >= 0.0 ? pesoFlora : clamp(aUV.y, 0.0, 1.0);
        float w2 = h * h;
        vec2 dirViento = vec2(0.82, 0.57);
        float rafaga = 0.5 + 0.5 * sin(dot(aPos.xz, dirViento) * 0.21 - uTiempoMata * 1.4);
        rafaga = rafaga * rafaga;
        float temblor = sin(uTiempoMata * 4.3 + aPos.x * 3.1 + aPos.z * 2.7);
        // 2026-12-06, "que no se mueva tan exagerado con el viento": la mitad.
        p.xz += dirViento * (0.015 + 0.045 * rafaga) * w2;
        p.xz += vec2(-dirViento.y, dirViento.x) * temblor * 0.008 * w2;
        for (int i = 0; i < 16; ++i) {
            if (i >= uNumEmpuje) break;
            vec4 e = uEmpuje[i];                  // xyz y radio
            float k = 0.0;
            vec2 fuera = vec2(0.0, 1.0);
            if (e.w > 0.0) {                      // cilindro: pies de items y animales
                vec2 d = aPos.xz - e.xz;
                float dist = length(d);
                float alto = aPos.y - e.y;
                if (dist < e.w && alto > -0.8 && alto < 2.2) {
                    k = 1.0 - dist / e.w;
                    if (dist > 0.001) fuera = d / dist;
                }
            } else {                              // esfera: el cuerpo del jugador, en 3D
                vec3 d = aPos - e.xyz;
                float dist = length(d);
                if (dist < -e.w) {
                    k = 1.0 + dist / e.w;
                    float dh = length(d.xz);
                    if (dh > 0.001) fuera = d.xz / dh;
                }
            }
            if (k > 0.0) {
                k = k * k * (3.0 - 2.0 * k);
                p.xz += fuera * k * 0.42 * (0.35 * h + 0.65 * w2);
                p.y  -= k * 0.30 * w2;            // aplastada bajo el pie
            }
        }
    }
    if (uOla.x > 0.0) {
        // EL OLEAJE DEL MAR (Oleaje.h; las mismas cifras que alli). El mallador
        // esconde en la U cuanto se mueve esta esquina: U + 8 * codigo (0..15).
        float codT = floor((aUV.x + 0.5) / 8.0);
        // Bit 16 del codigo: ESQUINA DE ORILLA (el mallador la bajo hasta el suelo).
        float orilla = floor(codT / 16.0);
        float cod = codT - 16.0 * orilla;
        uv.x -= 8.0 * codT;
        if (cod > 0.5) {
            float amp = cod / 15.0;
            float f = 0.52 * sin(0.39269908 * aPos.x - 0.9 * uOla.y)
                    + 0.28 * sin(0.39269908 * (aPos.x + 2.0 * aPos.z) - 1.3 * uOla.y)
                    + 0.20 * sin(0.39269908 * (aPos.z - 2.0 * aPos.x) + 1.1 * uOla.y);
            // A escalones de un pixel: son niveles de agua que suben y bajan.
            p.y += floor(amp * 0.34 * f * 16.0 + 0.5) / 16.0;
            vEspuma = amp * smoothstep(0.45, 0.90, f);
        } else if (orilla < 0.5 && fract(aPos.y) > 0.25) {
            // El agua sin oleaje solo se mece un poco. Ni el fondo (altura
            // entera) ni una lamina de pocos pixeles, que se metia en el suelo.
            p.y += uOla.x * 0.5 * (sin(aPos.x * 0.7853982 + uOla.y * 1.7) + sin(aPos.z * 1.1780972 - uOla.y * 1.3));
        }
        // ⭐ LA ORILLA: MAREA, RESACA Y ESPUMA. PEDIDO (2026-12-06): "y ahi el agua se
        // mueva, con corrientes y espuma que sale y levantamientos de marea y olas".
        // La marea sube y baja despacio (~1,5 min); encima, las olas que llegan a la
        // playa (frentes que avanzan por el mundo) suben la lamina por la arena y al
        // retirarse dejan espuma. Solo en las esquinas de orilla: el resto, igual.
        if (orilla > 0.5) {
            float marea = 0.5 + 0.5 * sin(uOla.y * 0.07);
            float frente = uOla.y * 1.15 - (aPos.x * 0.37 + aPos.z * 0.53);
            float llega = sin(frente);
            p.y += 0.03 + 0.09 * marea + 0.08 * max(llega, 0.0);
            vEspuma = max(vEspuma, 0.45 + 0.40 * max(-cos(frente), 0.0) + 0.15 * marea);
        }
    }
    vMarTop = 0.0;
    if (uOla.x > 0.0) {
        // El tipo de agua va en la parte entera de la V (0-1 = mar; +32 = la que cae).
        float tipoV = floor((aUV.y + 0.001) / 4.0);
        // ⭐ 2026-12-15: solo la cara de ARRIBA (sus cuatro vertices en ~63). Con
        // > 61.99 tambien se iban las caras de los lados (vertices en 62 y 63) y
        // la de abajo: agujeros en el agua de bloques junto al mar nuevo.
        if (tipoV < 1.5 && aPos.y > 62.5 && aPos.y < 63.6) {
            vMarTop = 1.0;
            // LA MAREA tambien en la lamina del mallador (fuera de la region del
            // oceano se ve esta): sube y baja con la misma cota que la malla.
            if (aPos.y > 62.5) p.y += uMareaOceano;
        }
    }
    vec4 ojo = gl_ModelViewMatrix * vec4(p, 1.0);
    gl_Position = gl_ProjectionMatrix * ojo;
    vUV    = uv;
    vColor = aColor;
    vCapa  = aCapa;
    vOjo   = ojo.xyz;
}
)";

inline const char* FRAGMENT_SHADER = R"(#version 130
uniform sampler2DArray uTexturas;
uniform vec2  uScroll;        // desplazamiento del agua
uniform float uRecorte;       // >0.5: descartar lo casi transparente
uniform vec3  uNieblaColor;
uniform float uNieblaIni;
uniform float uNieblaFin;
// 0 = lineal, 1 = exponencial, 2 = exponencial al cuadrado, 3 = sin niebla.
// Son los mismos modos que GL_FOG_MODE, y se copian del estado de OpenGL
// para que el terreno se difumine EXACTAMENTE igual que el resto del motor.
uniform int   uNieblaModo;
uniform float uNieblaDensidad;
// Las opciones de imagen (ver Opciones::luzShader).
uniform float uBrillo;
uniform float uLuzMin;
uniform float uGamma;
uniform float uIntensidad;
uniform float uSaturacion;
// La atmosfera (ver render/Atmosfera.h): el sol en espacio de ojo, los dos
// brillos del horizonte y el color de la luz del sol.
uniform vec3  uSolOjo;
uniform vec3  uResplandor;
uniform vec3  uContraluz;
uniform vec3  uLuzSol;
// x: el cielo con el que se horneo este chunk, y: el de ahora (ver
// pasarSolMalla en main.cpp). 0,0 sin fijar: no corrige nada.
uniform vec2  uSolMalla;
uniform vec2  uOla;           // VHFE: x > 0 en el pase del agua
// ⭐ EL OCEANO NUEVO: x, z = centro de la region, z = radio, w > 0.5 = activo.
// La mascara (unidad 1) dice que columnas son mar (codigo >= 2).
uniform vec4  uOceano;
uniform sampler2D uMascaraOceano;
in float vMarTop;
// ⭐ >0.5: PREPASE DE PROFUNDIDAD DEL AGUA (ver pasadasAgua en main.cpp). Ahi el
// color esta enmascarado y no hay recorte (uRecorte = 0): el fragmento solo
// sirve por su profundidad, que la pone el rasterizador. Se sale en seco.
uniform float uSoloProf;
// ⭐ FPS (2026-12-22): EL FOLLAJE DE UNA CARA (emitirFollaje en main.cpp). Cada
// tarjeta va una sola vez y su batch se dibuja sin descarte de caras: el dorso
// se oscurece aqui (> 0: el factor, Follaje3D::DORSO), lo que antes horneaba la
// segunda copia de la tarjeta en su color. 0 = las dos copias de antes.
uniform float uCapaFollaje;
uniform float uDorsoFollaje;

in vec2 vUV;
in vec3 vColor;
flat in float vCapa;
in vec3 vOjo;
in float vEspuma;
in vec2 vMundo;
in float vAlto;

out vec4 colorSalida;

void main() {
    if (uSoloProf > 0.5) { colorSalida = vec4(0.0); return; }
    // El repetido (GL_REPEAT) actua sobre s y t DENTRO de la capa, que es lo
    // que permite conservar el greedy meshing con UV de 0 a 7.
    // ⭐ EL AGUA, TEXTURIZADA COMO UN BLOQUE (2026-12-17). PEDIDO: "has que el agua
    // tenga todas sus texturas como un bloque". MEDIDO (foto del banco 'K',
    // casc10.png): habia dos agua distintas. La de la superficie y sus paredes
    // llevaban la UV de la malla (0..1 por cara: la pared de un escalon de 3 px
    // estiraba la textura ENTERA en esos 3 px) y el chorro, la del mundo con hilos
    // de espuma encima y un 55% de blanco en el vertice: se veian rayas blancas,
    // no agua. Ahora TODAS las caras del agua (arriba, abajo, los lados y el
    // chorro) toman la textura con su posicion, como un bloque: tapas en x y z,
    // paredes en la horizontal de su cara y la altura. Un texel mide lo mismo en
    // todas, un escalon muestra su trozo de bloque y las caras se cosen sin
    // costura (2026-12-15: ya se hacia asi solo en el chorro, por los paquetes
    // estirados de huecoChorro). Lo quieto se desliza despacio (uScroll, como
    // antes); el chorro corre hacia ABAJO. La textura es el GIF del bloque,
    // animado en su capa (TextureManager::animarAguaEnArray). (Solo en el pase
    // del agua: uOla es uniforme, asi que las derivadas no caen en una rama por
    // fragmento.)
    float caeAgua = 0.0;
    vec2 uvT = vUV + uScroll;
    if (uOla.x > 0.0) {
        caeAgua = step(7.5, floor((vUV.y + 0.001) / 4.0));
        vec3 pm = vec3(vMundo.x, vAlto, vMundo.y);
        vec3 nm = cross(dFdx(pm), dFdy(pm));
        float tapa = step(max(abs(nm.x), abs(nm.z)), abs(nm.y));     // arriba o abajo
        float caraX = step(abs(nm.z), abs(nm.x));                     // pared que mira a X
        vec2 uvBloque = mix(vec2(mix(pm.x, pm.z, caraX), pm.y), pm.xz, tapa);
        vec2 corre = mix(uScroll, vec2(0.0, uOla.y * 1.8), caeAgua * (1.0 - tapa));
        uvT = uvBloque + corre;
    }
    vec4 t = texture(uTexturas, vec3(uvT, vCapa));

    // ⭐ EL TIPO DE AGUA (render/AguaTipo.h): viaja en la parte entera de la V.
    // Fuera del mar se le quita el azul a la textura (se queda su luminancia)
    // y se tine con el del rio, lago o charca. El mar conserva su azul.
    float tipoAgua = 0.0;
    if (uOla.x > 0.0) {
        tipoAgua = floor((vUV.y + 0.001) / 4.0) - 8.0 * caeAgua;
        if (tipoAgua > 1.5) {
            vec3 tinte = vec3(1.0);
            if      (tipoAgua < 2.5) tinte = vec3(0.92, 0.97, 1.00);   // suelta: casi sin color
            else if (tipoAgua < 3.5) tinte = vec3(0.50, 0.78, 0.52);   // verde de plantas
            else if (tipoAgua < 4.5) tinte = vec3(0.52, 0.74, 0.98);   // azul frio de montana
            else if (tipoAgua < 5.5) tinte = vec3(0.42, 0.88, 0.86);   // turquesa de desierto
            else                     tinte = vec3(0.62, 0.60, 0.36);   // estancada: parda verdosa
            float lumT = dot(t.rgb, vec3(0.299, 0.587, 0.114));
            t.rgb = clamp(vec3(lumT) * tinte * 1.55, 0.0, 1.0);
        }
    }

    // Equivale al glAlphaFunc(GL_GREATER, 0.1) de la tuberia fija. Solo se
    // enciende para hierba y hojas: el terreno macizo se dibuja sin el para
    // no estorbar al early-Z.
    // ⭐ SOLO EN EL PROGRAMA DE RECORTE (ver crearPrograma). Un `discard` en el
    // shader, aunque no se ejecute, apaga el early-Z en el driver de Intel.
#ifdef RECORTE
    // ⭐ EL OCEANO NUEVO DIBUJA AQUI SU MAR: la lamina plana del mallador se
    // quita en las mismas columnas (misma prueba que render/OceanoGL.h).
    if (uOceano.w > 0.5 && vMarTop > 0.98) {
        vec2 celdaO = floor(vMundo);
        vec2 relO = celdaO - uOceano.xy;
        if (all(greaterThanEqual(relO, vec2(-uOceano.z))) && all(lessThan(relO, vec2(uOceano.z)))) {
            if (texelFetch(uMascaraOceano, ivec2(mod(celdaO, 256.0)), 0).r * 255.0 > 1.5) discard;
        }
    }
    if (uRecorte > 0.5 && t.a <= 0.1) discard;
#endif

    // La luz horneada, con las opciones: intensidad, un suelo para las
    // sombras y una curva que las hunde. Luego el brillo y la saturacion.
    // La luz del dia de ESTE instante, no la de cuando se mallo el chunk: lo
    // que esta al cielo se escala de la una a la otra (brilloDeLuz es lineal
    // en el cielo: 0.10 + 0.90 * cielo a la intemperie). Lo cerrado no cambia.
    vec3 colorV = vColor;
    if (uDorsoFollaje > 0.0 && !gl_FrontFacing && abs(vCapa - uCapaFollaje) < 0.5) colorV *= uDorsoFollaje;
    float lumHorneada = dot(colorV, vec3(0.333));
    float exteriorAlMallar = 0.10 + 0.90 * uSolMalla.x;
    float alCieloMalla = smoothstep(0.11, max(0.12, 0.55 * exteriorAlMallar), lumHorneada);
    float corrige = (0.10 + 0.90 * uSolMalla.y) / max(0.10 + 0.90 * uSolMalla.x, 0.001);
    vec3 horneada = colorV * mix(1.0, corrige, alCieloMalla);

    vec3 luz = max(horneada * uIntensidad, vec3(uLuzMin));
    luz = pow(luz, vec3(uGamma));

    // El color del sol solo tine lo que recibe cielo. La luz horneada ya lo
    // dice: el minimo ambiente (0.10) es lo que llega a un sitio cerrado, y
    // la intemperie de noche ronda 0.21. Entre los dos se reparte el tinte:
    // de noche la calle sale azulada y una cueva sigue igual de oscura.
    float alCielo = smoothstep(0.10, 0.20, dot(horneada, vec3(0.333)));
    luz *= mix(vec3(1.0), uLuzSol, alCielo);

    vec3 c = t.rgb * luz * uBrillo;
    float gris = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(gris), c, uSaturacion);

    // La misma niebla que aplicaba GL_FOG, en sus tres modos.
    float vDist = length(vOjo);
    float f = 0.0;
    if (uNieblaModo == 0) {
        // 2026-12-06, "que la niebla del horizonte no sea tan notoria": curva suave
        // (smoothstep), igual que el difuminado de los chunks (suavizar): casi no
        // tine al principio y cierra solo en el borde de lo cargado.
        f = smoothstep(0.0, 1.0, (vDist - uNieblaIni) / max(uNieblaFin - uNieblaIni, 0.001));
    } else if (uNieblaModo == 1) {
        f = 1.0 - exp(-uNieblaDensidad * vDist);
    } else if (uNieblaModo == 2) {
        float d = uNieblaDensidad * vDist;
        f = 1.0 - exp(-d * d);
    }
    f = clamp(f, 0.0, 1.0);

    // Y del color del cielo que hay DETRAS, no de uno solo: mirando al sol
    // poniente la niebla se vuelve naranja, y de espaldas, rosada. Es la
    // cuenta de Atmosfera::colorEn en el horizonte (s al cubo, e al cuadrado).
    float haciaSol = dot(vOjo / max(vDist, 0.001), uSolOjo);
    float s = max(haciaSol, 0.0);
    float e = max(-haciaSol, 0.0);
    vec3 niebla = min(uNieblaColor + uResplandor * (s * s * s) + uContraluz * (e * e),
                      vec3(1.0));
    // VHFE: EL AGUA SE VE MENOS CUANTO MAS HAY. PEDIDO: "semi transparente,
    // que [con] mas volumenes de agua, menos se ve y asi viceversa".
    // El vertice no lleva alfa, pero el mallador oscurece el verde del agua
    // con la hondura (verde/azul va de 0,85 en una lamina a ~0,5 en seis
    // bloques): de ahi se saca cuanto fondo se deja ver.
    float alfa = t.a;
    if (uOla.x > 0.0) {
        float hondo = clamp((0.85 - vColor.g / max(vColor.b, 0.004)) * 2.8, 0.0, 1.0);
        // Somera deja ver el fondo; con la hondura se va cerrando (y difuminando).
        // PEDIDO: "que siempre deje ver la textura [de] bajo". El agua nunca
        // llega a tapar: de casi cristalina en la orilla a un 80% en lo hondo.
        alfa = mix(0.36, 0.80, hondo * hondo * (3.0 - 2.0 * hondo)) * min(1.0, t.a * 1.4);
        // PEDIDO: el agua suelta, "79% transparente y deje ver todo desde su
        // superficie y dentro". La estancada es mas turbia que la que corre.
        if (tipoAgua > 1.5 && tipoAgua < 2.5) alfa = 0.21;
        else if (tipoAgua > 5.5) alfa = min(0.88, alfa + 0.12);
        // LA ESPUMA DE LA CRESTA. PEDIDO: "[que las olas] saquen espuma". En lo
        // alto de la ola el agua se vuelve blanca, a granos de un octavo de
        // bloque que cambian un par de veces por segundo (burbujas, no pintura).
        // La cascada: el agua aireada, apenas mas clara y algo mas opaca. Sin los
        // hilos de espuma de antes (2026-12-15): tapaban la textura del bloque
        // (2026-12-17, PEDIDO: "que el agua tenga todas sus texturas como un bloque").
        if (caeAgua > 0.5) {
            c = mix(c, min(luz * uBrillo, vec3(1.0)) * 0.97, 0.10);
            alfa = max(alfa, 0.66);
        }
        if (vEspuma > 0.02) {
            vec2 grano = floor(fract(vMundo / 64.0) * 512.0);
            float r = fract(sin(dot(grano, vec2(12.9898, 78.233)) + floor(uOla.y * 2.0) * 3.7) * 43758.5453);
            float blanco = step(r, vEspuma * 1.25);
            c = mix(c, min(luz * uBrillo, vec3(1.0)) * 0.97, blanco * 0.92);
            alfa = mix(alfa, 0.94, blanco);
        }
    }
    colorSalida = vec4(mix(c, niebla, f), alfa);
}
)";

// ----------------------------------------------------------------------------
// EL PROGRAMA DE TERRENO
// ----------------------------------------------------------------------------
struct ProgramaTerreno {
    GLuint id = 0;
    GLint uTexturas = -1, uScroll = -1, uRecorte = -1, uOla = -1;
    GLint uCapaHoja = -1, uCapaFlora = -1, uCapaFollaje = -1;
    GLint uFollajeRigido = -1, uVientoFollaje = -1;     // 2026-12-20: la copa rigida (FollajeArbol.h)
    GLint uDorsoFollaje = -1;   // 2026-12-22: el dorso del follaje de una cara (FPS)
    GLint uCapaMata = -1, uTiempoMata = -1, uNumEmpuje = -1, uEmpuje = -1;
    GLint uNieblaColor = -1, uNieblaIni = -1, uNieblaFin = -1;
    GLint uNieblaModo = -1, uNieblaDensidad = -1;
    GLint uBrillo = -1, uLuzMin = -1, uGamma = -1, uIntensidad = -1, uSaturacion = -1;
    GLint uSolOjo = -1, uResplandor = -1, uContraluz = -1, uLuzSol = -1;
    GLint uSolMalla = -1;
    GLint uSoloProf = -1;      // el prepase del agua: solo profundidad
    GLint uOceano = -1, uMareaOceano = -1, uMascaraOceano = -1;   // el oceano nuevo (OceanoGL.h)

    bool valido() const { return id != 0; }
};

// Carga los punteros. Devuelve false si falta algo: entonces el motor se
// queda en el camino de siempre y no pasa nada.
inline bool cargarFunciones() {
    auto get = [](const char* n) { return (void*)wglGetProcAddress(n); };
    pglTexImage3D    = (PFN_glTexImage3D)get("glTexImage3D");
    pglTexSubImage3D = (PFN_glTexSubImage3D)get("glTexSubImage3D");
    // ⚠️ NO entra en el `return` de abajo: los mipmaps son una MEJORA, no un
    // requisito. Sin ellos el motor dibuja igual (con centelleo en las
    // texturas grandes), asi que no puede tumbar el camino del shader.
    pglGenerateMipmap = (PFN_glGenerateMipmap)get("glGenerateMipmap");
    // Tampoco entran: sin ellas no hay cache de programas y se compila como siempre.
    pglGetProgramBinary  = (PFN_glGetProgramBinary)get("glGetProgramBinary");
    pglProgramBinary     = (PFN_glProgramBinary)get("glProgramBinary");
    pglProgramParameteri = (PFN_glProgramParameteri)get("glProgramParameteri");
    pglActiveTexture = (PFN_glActiveTexture)get("glActiveTexture");
    pglCreateShader  = (PFN_glCreateShader)get("glCreateShader");
    pglShaderSource  = (PFN_glShaderSource)get("glShaderSource");
    pglCompileShader = (PFN_glCompileShader)get("glCompileShader");
    pglGetShaderiv   = (PFN_glGetShaderiv)get("glGetShaderiv");
    pglGetShaderInfoLog = (PFN_glGetShaderInfoLog)get("glGetShaderInfoLog");
    pglCreateProgram = (PFN_glCreateProgram)get("glCreateProgram");
    pglAttachShader  = (PFN_glAttachShader)get("glAttachShader");
    pglLinkProgram   = (PFN_glLinkProgram)get("glLinkProgram");
    pglGetProgramiv  = (PFN_glGetProgramiv)get("glGetProgramiv");
    pglGetProgramInfoLog = (PFN_glGetProgramInfoLog)get("glGetProgramInfoLog");
    pglUseProgram    = (PFN_glUseProgram)get("glUseProgram");
    pglDeleteShader  = (PFN_glDeleteShader)get("glDeleteShader");
    pglGetUniformLocation = (PFN_glGetUniformLocation)get("glGetUniformLocation");
    pglUniform1i     = (PFN_glUniform1i)get("glUniform1i");
    pglUniform1f     = (PFN_glUniform1f)get("glUniform1f");
    pglUniform2f     = (PFN_glUniform2f)get("glUniform2f");
    pglUniform3f     = (PFN_glUniform3f)get("glUniform3f");
    pglUniform4fv    = (PFN_glUniform4fv)get("glUniform4fv");
    pglBindAttribLocation = (PFN_glBindAttribLocation)get("glBindAttribLocation");
    pglVertexAttribPointer = (PFN_glVertexAttribPointer)get("glVertexAttribPointer");
    pglEnableVertexAttribArray = (PFN_glEnableVertexAttribArray)get("glEnableVertexAttribArray");
    pglDisableVertexAttribArray = (PFN_glDisableVertexAttribArray)get("glDisableVertexAttribArray");

    return pglTexImage3D && pglTexSubImage3D && pglActiveTexture &&
           pglCreateShader && pglShaderSource && pglCompileShader &&
           pglGetShaderiv && pglCreateProgram && pglAttachShader &&
           pglLinkProgram && pglGetProgramiv && pglUseProgram &&
           pglGetUniformLocation && pglUniform1i && pglUniform1f &&
           pglUniform2f && pglUniform3f && pglBindAttribLocation &&
           pglVertexAttribPointer && pglEnableVertexAttribArray &&
           pglDisableVertexAttribArray;
}

inline GLuint compilar(GLenum tipo, const char* fuente, const char* nombre) {
    GLuint s = pglCreateShader(tipo);
    if (!s) return 0;
    pglShaderSource(s, 1, &fuente, nullptr);
    pglCompileShader(s);
    GLint ok = 0;
    pglGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048] = {0};
        if (pglGetShaderInfoLog) pglGetShaderInfoLog(s, sizeof(log) - 1, nullptr, log);
        std::cout << "[TERRENO] No compila el shader " << nombre << ": "
                  << log << std::endl;
        pglDeleteShader(s);
        return 0;
    }
    return s;
}

// Compila y enlaza. Devuelve un programa invalido si algo falla; el llamante
// se queda entonces con el camino de siempre.
// ⭐ DOS PROGRAMAS: MACIZO (sin discard) Y DE RECORTE (2026-12-05).
// PEDIDO: "elimina los bajones que pasan cuando miras abajo". MEDIDO con
// TiempoGPU (VW_GPU=1): mirando al suelo, el terreno OPACO costaba 10-37 ms de
// GPU por cuadro. Un shader que CONTIENE `discard` hace que el driver (Intel y
// muchos otros) apague la prueba de profundidad temprana: la GPU pinta tambien
// todas las capas tapadas -- cuevas, caras enterradas --, y mirando abajo hay
// muchas. El macizo se compila SIN la linea del discard.
// ============================================================================
// ⭐ CACHE DE PROGRAMAS YA ENLAZADOS (glGetProgramBinary / glProgramBinary)
// ============================================================================
// PEDIDO: "que mejore ... el tiempo de carga en microsegundos".
// MEDIDO ([CARGA] en log.txt, banco, UHD 620): compilar y enlazar los dos
// programas del terreno costaba 0,80-1,78 s en CADA arranque, lo mas caro
// antes del menu (la ventana entera, 0,13 s). El driver no guarda nada entre
// arranques; esto si: la primera vez se compila como siempre y se pide al
// driver el programa ya enlazado; las siguientes se le devuelve tal cual.
//
// La clave es un hash de las FUENTES y del driver (GL_RENDERER, GL_VERSION,
// GL_VENDOR): si cambia el shader o se actualiza el driver, la clave es otra
// y se compila de nuevo. Si el driver rechaza el binario (pasa tras algunas
// actualizaciones), se compila de nuevo y se reescribe. Va a
// %LOCALAPPDATA%\VoxelWorld\shaders (no a la carpeta del juego), unos 100 KB.
// VW_SIN_CACHE_SHADERS=1 la apaga (para medir A/B en el mismo .exe).
namespace CacheProgramas {
constexpr GLenum PROGRAM_BINARY_RETRIEVABLE_HINT = 0x8257;
constexpr GLenum PROGRAM_BINARY_LENGTH = 0x8741;

inline bool activa() {
    static const bool si = !std::getenv("VW_SIN_CACHE_SHADERS");
    return si && pglGetProgramBinary && pglProgramBinary && pglProgramParameteri;
}

inline std::string ruta(const std::string& vs, const std::string& fs, const char* nombre = "") {
    const char* base = std::getenv("LOCALAPPDATA");
    if (!base || !*base) return {};
    uint64_t h = 1469598103934665603ull;                   // FNV-1a de 64 bits
    auto mezclar = [&](const char* s) {
        for (; s && *s; ++s) { h ^= (unsigned char)*s; h *= 1099511628211ull; }
        h ^= 0xFF; h *= 1099511628211ull;                    // separador
    };
    mezclar((const char*)glGetString(GL_RENDERER));
    mezclar((const char*)glGetString(GL_VERSION));
    mezclar((const char*)glGetString(GL_VENDOR));
    mezclar(vs.c_str());
    mezclar(fs.c_str());
    mezclar(nombre);                                        // mismo codigo, otros atributos
    char hex[40];
    snprintf(hex, sizeof(hex), "%016llx.bin", (unsigned long long)h);
    return std::string(base) + "\\VoxelWorld\\shaders\\" + hex;
}

// Devuelve un programa ENLAZADO a partir de la cache, o 0 si no hay o no vale.
inline GLuint cargar(const std::string& archivo) {
    if (archivo.empty()) return 0;
    std::ifstream f(archivo, std::ios::binary);
    if (!f) return 0;
    uint32_t cab[3] = {};                                   // magia, formato, largo
    if (!f.read((char*)cab, sizeof(cab)) || cab[0] != 0x42535756u /*VWSB*/ ||
        cab[2] == 0 || cab[2] > (64u << 20)) return 0;
    std::vector<char> datos(cab[2]);
    if (!f.read(datos.data(), (std::streamsize)datos.size())) return 0;
    GLuint prog = pglCreateProgram();
    if (!prog) return 0;
    pglProgramBinary(prog, (GLenum)cab[1], datos.data(), (GLsizei)datos.size());
    GLint ok = 0;
    pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        // El driver ya no lo acepta: se borra el programa (y se recompila).
        typedef void (APIENTRY *PFN_Borrar)(GLuint);
        if (auto borrar = (PFN_Borrar)wglGetProcAddress("glDeleteProgram")) borrar(prog);
        return 0;
    }
    return prog;
}

inline void guardar(const std::string& archivo, GLuint prog) {
    if (archivo.empty()) return;
    GLint largo = 0;
    pglGetProgramiv(prog, PROGRAM_BINARY_LENGTH, &largo);
    if (largo <= 0) return;
    std::vector<char> datos((size_t)largo);
    GLenum formato = 0;
    GLsizei escrito = 0;
    pglGetProgramBinary(prog, largo, &escrito, &formato, datos.data());
    if (escrito <= 0) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(archivo).parent_path(), ec);
    std::ofstream f(archivo + ".tmp", std::ios::binary | std::ios::trunc);
    if (!f) return;
    const uint32_t cab[3] = { 0x42535756u, (uint32_t)formato, (uint32_t)escrito };
    f.write((const char*)cab, sizeof(cab));
    f.write(datos.data(), escrito);
    f.close();
    if (!f) return;
    std::filesystem::rename(archivo + ".tmp", archivo, ec);  // entero o nada
}
} // namespace CacheProgramas

// ⭐ COMPILAR Y ENLAZAR UN PROGRAMA, O SACARLO DE LA CACHE. Para todos los
// shaders del juego, no solo el del terreno: el cesped, el musgo, el cuerpo,
// las nubes y la saturacion se compilaban en su PRIMER uso, o sea, en el
// primer cuadro dentro del mundo. MEDIDO (banco): ese primer cuadro costaba
// 1,1-2,4 s ("pasto=" en la primera linea [GPU]), casi todo compilando.
// `antesDeEnlazar(prog)` es donde cada uno fija sus glBindAttribLocation.
// Devuelve 0 si algo falla (y lo explica en el log, como antes).
template <class F>
inline GLuint programaConCache(const char* vsFuente, const char* fsFuente, const char* nombre,
                               F antesDeEnlazar) {
    const bool conCache = CacheProgramas::activa();
    const std::string archivo = conCache ? CacheProgramas::ruta(vsFuente, fsFuente, nombre) : std::string();
    if (conCache) {
        if (GLuint p = CacheProgramas::cargar(archivo)) {
            std::cout << "[" << nombre << "] programa desde la cache de shaders" << std::endl;
            return p;
        }
    }
    const std::string nv = std::string(nombre) + " (vertices)";
    const std::string nf = std::string(nombre) + " (fragmentos)";
    const GLuint vs = compilar(GL_VERTEX_SHADER, vsFuente, nv.c_str());
    if (!vs) return 0;
    const GLuint fs = compilar(GL_FRAGMENT_SHADER, fsFuente, nf.c_str());
    if (!fs) { pglDeleteShader(vs); return 0; }
    const GLuint prog = pglCreateProgram();
    if (!prog) { pglDeleteShader(vs); pglDeleteShader(fs); return 0; }
    pglAttachShader(prog, vs);
    pglAttachShader(prog, fs);
    antesDeEnlazar(prog);
    if (conCache) pglProgramParameteri(prog, CacheProgramas::PROGRAM_BINARY_RETRIEVABLE_HINT, GL_TRUE);
    pglLinkProgram(prog);
    pglDeleteShader(vs);
    pglDeleteShader(fs);
    GLint ok = 0;
    pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = {0};
        if (pglGetProgramInfoLog) pglGetProgramInfoLog(prog, sizeof(log) - 1, nullptr, log);
        std::cout << "[" << nombre << "] No enlaza el programa: " << log << std::endl;
        return 0;
    }
    if (conCache) CacheProgramas::guardar(archivo, prog);
    return prog;
}

inline ProgramaTerreno crearPrograma(bool conRecorte = true) {
    ProgramaTerreno p;
    std::string fuenteF = FRAGMENT_SHADER;
    if (conRecorte) {
        const size_t nl = fuenteF.find('\n');
        fuenteF.insert(nl + 1, "#define RECORTE 1\n");
    }

    // ⭐ Compilar y enlazar, o sacarlo de la cache (ver programaConCache).
    const GLuint prog = programaConCache(VERTEX_SHADER, fuenteF.c_str(),
                                         conRecorte ? "TERRENO recorte" : "TERRENO macizo",
                                         [](GLuint pr) {
        // Los indices se fijan ANTES de enlazar, que es la forma que funciona en
        // GLSL 130 (los `layout(location=)` son de 330 en adelante).
        pglBindAttribLocation(pr, ATRIB_POS,   "aPos");
        pglBindAttribLocation(pr, ATRIB_UV,    "aUV");
        pglBindAttribLocation(pr, ATRIB_COLOR, "aColor");
        pglBindAttribLocation(pr, ATRIB_CAPA,  "aCapa");
    });
    if (!prog) return p;

    p.id           = prog;
    p.uTexturas    = pglGetUniformLocation(prog, "uTexturas");
    p.uScroll      = pglGetUniformLocation(prog, "uScroll");
    p.uOla         = pglGetUniformLocation(prog, "uOla");
    p.uRecorte     = pglGetUniformLocation(prog, "uRecorte");
    p.uCapaMata    = pglGetUniformLocation(prog, "uCapaMata");
    p.uCapaHoja    = pglGetUniformLocation(prog, "uCapaHoja");
    p.uCapaFlora   = pglGetUniformLocation(prog, "uCapaFlora");
    p.uCapaFollaje = pglGetUniformLocation(prog, "uCapaFollaje");
    p.uFollajeRigido = pglGetUniformLocation(prog, "uFollajeRigido");
    p.uVientoFollaje = pglGetUniformLocation(prog, "uVientoFollaje");
    p.uDorsoFollaje = pglGetUniformLocation(prog, "uDorsoFollaje");
    p.uTiempoMata  = pglGetUniformLocation(prog, "uTiempoMata");
    p.uNumEmpuje   = pglGetUniformLocation(prog, "uNumEmpuje");
    p.uEmpuje      = pglGetUniformLocation(prog, "uEmpuje");
    p.uNieblaColor = pglGetUniformLocation(prog, "uNieblaColor");
    p.uNieblaIni   = pglGetUniformLocation(prog, "uNieblaIni");
    p.uNieblaFin   = pglGetUniformLocation(prog, "uNieblaFin");
    p.uNieblaModo  = pglGetUniformLocation(prog, "uNieblaModo");
    p.uNieblaDensidad = pglGetUniformLocation(prog, "uNieblaDensidad");
    p.uBrillo      = pglGetUniformLocation(prog, "uBrillo");
    p.uLuzMin      = pglGetUniformLocation(prog, "uLuzMin");
    p.uGamma       = pglGetUniformLocation(prog, "uGamma");
    p.uIntensidad  = pglGetUniformLocation(prog, "uIntensidad");
    p.uSaturacion  = pglGetUniformLocation(prog, "uSaturacion");
    p.uSolOjo      = pglGetUniformLocation(prog, "uSolOjo");
    p.uResplandor  = pglGetUniformLocation(prog, "uResplandor");
    p.uContraluz   = pglGetUniformLocation(prog, "uContraluz");
    p.uLuzSol      = pglGetUniformLocation(prog, "uLuzSol");
    p.uSolMalla    = pglGetUniformLocation(prog, "uSolMalla");
    p.uSoloProf    = pglGetUniformLocation(prog, "uSoloProf");
    p.uOceano      = pglGetUniformLocation(prog, "uOceano");
    p.uMareaOceano = pglGetUniformLocation(prog, "uMareaOceano");
    p.uMascaraOceano = pglGetUniformLocation(prog, "uMascaraOceano");
    // La mascara del oceano va en la unidad 1: dos samplers de tipo distinto
    // en la misma unidad (el array esta en la 0) es un error al dibujar.
    if (p.uMascaraOceano >= 0) { pglUseProgram(prog); pglUniform1i(p.uMascaraOceano, 1); pglUseProgram(0); }
    return p;
}

} // namespace Render
