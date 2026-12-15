#pragma once
// ============================================================================
// ⭐ EL OCEANO, DIBUJADO: UNA MALLA DE MUCHOS POLIGONOS QUE SIGUE A LA CAMARA
// ============================================================================
// PEDIDO (2026-12-15): olas "de muchos poligonos y no tan planas y con
// espuma". PRIORIDAD: optimizacion, FPS y control.
//
// POR QUE UNA MALLA APARTE Y NO MAS VERTICES EN EL MALLADOR
// ----------------------------------------------------------------------------
// El mallador pone UN quad por celda de agua: una ola de 8 m con un vertice
// por metro se veria a dientes, y subdividir cada celda multiplicaria por 4
// o 16 los vertices de todos los chunks con mar (y el remallado). Aqui va una
// sola rejilla fija en la GPU (un VBO que no cambia nunca), centrada en la
// camara y DEFORMADA: densa cerca (~0,35 bloques entre vertices con calidad
// media) y mas rala lejos (~1,7). El shader de vertices la sube con las
// mismas olas de Gerstner que usa la fisica (OceanoOlas.h).
//
// COMO CONVIVE CON EL AGUA DEL MALLADOR (sin tocar su codigo de caras)
// ----------------------------------------------------------------------------
// Las dos leen la MISMA mascara (OceanoMundo.h, una textura de 256x256):
//   - el shader del terreno DESCARTA los fragmentos de la lamina de mar del
//     mallador en las columnas que la mascara marca como mar dentro de la
//     region (render/TerrenoGL.h, uOceano);
//   - esta malla DESCARTA todo lo que no sea mar (o playa inundada por la
//     marea).
// La prueba es por columna entera (floor de x, z) y con la misma region, asi
// que son complementarias: ni agujeros ni dos laminas. Fuera de la region
// (y mientras una columna no esta medida) sigue el agua de siempre.
//
// COSTE. Los indices son fijos y van por teselas de 16x16 cuadros; solo se
// dibujan las teselas que tocan mar (en tierra, nada). Se eligen de nuevo
// cuando el centro salta (cada 8 bloques) o cuando una columna cambia de
// clase. Va en las dos pasadas del agua (profundidad y
// color) con el mismo programa y uniformes: la cota sale identica y el
// GL_EQUAL de la pasada B la acepta.
// ============================================================================

#include <windows.h>
#include <GL/gl.h>
#include <cmath>
#include <string>
#include <utility>
#include <vector>
#include "TerrenoGL.h"
#include "../OceanoOlas.h"
#include "../OceanoMundo.h"

namespace Render {

#ifndef GL_ARRAY_BUFFER
#define GL_ARRAY_BUFFER 0x8892
#endif
#ifndef GL_ELEMENT_ARRAY_BUFFER
#define GL_ELEMENT_ARRAY_BUFFER 0x8893
#endif
#ifndef GL_STATIC_DRAW
#define GL_STATIC_DRAW 0x88E4
#endif
#ifndef GL_DYNAMIC_DRAW
#define GL_DYNAMIC_DRAW 0x88E8
#endif
#ifndef GL_TEXTURE1
#define GL_TEXTURE1 0x84C1
#endif

namespace OceanoGL {

typedef void (APIENTRY *PFN_GenBuffers)(GLsizei, GLuint*);
typedef void (APIENTRY *PFN_BindBuffer)(GLenum, GLuint);
typedef void (APIENTRY *PFN_BufferData)(GLenum, ptrdiff_t, const void*, GLenum);
typedef void (APIENTRY *PFN_DeleteBuffers)(GLsizei, const GLuint*);
typedef void (APIENTRY *PFN_Uniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);

inline const char* VS_CUERPO = R"(
in vec2 aLocal;
uniform vec2  uCentro;      // el centro de la region (mundo)
uniform vec4  uFase;        // la fase de cada ola en el centro (OceanoOlas.h)
uniform float uH;           // la H del mar abierto
uniform float uMarea;
uniform float uRadio;
uniform sampler2D uMascara;
out vec3  vOjo;
out vec3  vNormal;
out float vNy;          // la normal en el mundo (y): las laderas, mas oscuras
out vec2  vBase;
out vec2  vPosXZ;      // donde ACABA el vertice (la ola lo mueve tambien en horizontal)
out float vEspuma;
out float vHondo;
out float vCota;

void main() {
    vec2 w = uCentro + aLocal;
    float codL = texture(uMascara, w / 256.0).r * 255.0;   // GL_LINEAR: el fondo suave
    float fondo = max(codL - 1.0, 0.0);
    float m = max(abs(aLocal.x), abs(aLocal.y));
    float borde = 1.0 - smoothstep(0.75 * uRadio, uRadio, m);
    float libre = uH * factorFondo(fondo);
    float h = alturaLocal(uH, fondo) * borde;
    vec3 n;
    vec3 d = olaGerstner(aLocal, uFase, h, n);
    vec3 p = vec3(w.x + d.x, 63.0 + uMarea + d.y, w.y + d.z);
    // LA ESPUMA: lo alto de las crestas grandes, donde la ola rompe y una
    // franja en la orilla que va y viene con la marea y las olas.
    // (Solo el tercio alto de la cresta y con olas de verdad: un mar de 8 m con
    // espuma en toda la ladera parecia nieve. MEDIDO en las fotos del parche.)
    float alto = h > 0.05 ? d.y / (0.5 * h) : 0.0;
    float cresta = smoothstep(0.45, 0.88, alto);
    float rompe = fondo > 0.0 ? clamp((libre / (ROMPE * fondo) - 0.55) / 0.45, 0.0, 1.0) * borde : 0.0;
    float orilla = (1.0 - smoothstep(0.3, 2.2, fondo)) * step(0.05, codL - 1.0);
    vEspuma = max(cresta * cresta * smoothstep(1.5, 6.0, h) * 0.85, rompe * cresta);
    vEspuma = max(vEspuma, orilla * (0.35 + 0.45 * max(alto, 0.0)));
    vHondo = clamp(fondo / 12.0, 0.0, 1.0);
    vBase = w;
    vPosXZ = p.xz;
    vCota = p.y;
    vec4 ojo = gl_ModelViewMatrix * vec4(p, 1.0);
    vOjo = ojo.xyz;
    vNormal = gl_NormalMatrix * n;
    vNy = n.y;
    gl_Position = gl_ProjectionMatrix * ojo;
}
)";

inline const char* FS = R"(#version 130
uniform sampler2DArray uTexturas;
uniform sampler2D uMascara;
uniform float uCapaAgua;
uniform vec2  uScroll;
uniform vec4  uRegion;       // cx, cz, radio, -
uniform vec3  uLuz;          // la luz del cielo de ahora (con el color del sol)
uniform vec3  uCielo;        // lo que refleja (el color de la niebla/cielo)
uniform vec3  uSolOjo;
uniform float uSolBrilla;    // 0 de noche
uniform float uTiempo;
uniform vec3  uNieblaColor;
uniform float uNieblaIni;
uniform float uNieblaFin;
uniform int   uNieblaModo;
uniform float uNieblaDensidad;
in vec3  vOjo;
in vec3  vNormal;
in float vNy;
in vec2  vBase;
in vec2  vPosXZ;
in float vEspuma;
in float vHondo;
in float vCota;
out vec4 colorSalida;

void main() {
    // LA MISMA PRUEBA POR COLUMNA QUE EL SHADER DEL TERRENO (complementaria).
    // ⭐ 2026-12-15, BUG ("el agua se ve horrible y deja vacio el modelo"): la
    // prueba iba con la columna de ORIGEN del vertice (vBase), pero Gerstner lo
    // mueve tambien en horizontal (hasta ~H/2). En la costa, fragmentos de
    // "tierra" (descartados) caian sobre columnas de mar, donde el terreno ya
    // habia quitado su lamina: huecos grises a escalones. Con la posicion REAL
    // (la misma que mira el terreno) las dos pruebas vuelven a ser complementarias.
    vec2 celda = floor(vPosXZ);
    vec2 rel = celda - uRegion.xy;
    if (any(lessThan(rel, vec2(-uRegion.z))) || any(greaterThanEqual(rel, vec2(uRegion.z)))) discard;
    float cod = texelFetch(uMascara, ivec2(mod(celda, 256.0)), 0).r * 255.0;
    if (cod < 0.5) discard;                         // tierra, rio, sin medir
    if (cod < 1.5 && vCota < 63.03) discard;        // playa: solo si la marea la cubre

    vec4 t = texture(uTexturas, vec3(vBase + uScroll, uCapaAgua));
    vec3 n = normalize(vNormal);
    vec3 v = normalize(-vOjo);
    if (dot(n, v) < 0.0) n = -n;                    // vista desde abajo (buceando)
    float fres = 0.03 + 0.97 * pow(1.0 - max(dot(n, v), 0.0), 5.0);
    float dif = 0.62 + 0.38 * max(dot(n, uSolOjo), 0.0);
    vec3 base = t.rgb * mix(1.0, 0.58, vHondo);
    // Las laderas de la ola, mas oscuras que la cresta y el valle: es lo que
    // deja leer el relieve con cielo cubierto (sin sol no hay brillo que lo haga).
    float ladera = mix(0.52, 1.05, smoothstep(0.78, 1.0, vNy));
    vec3 c = base * uLuz * dif * ladera;
    c = mix(c, uCielo * max(uLuz.g, 0.15) * 1.1 * ladera, clamp(fres, 0.0, 0.65));
    float spec = pow(max(dot(reflect(-v, n), uSolOjo), 0.0), 80.0) * uSolBrilla;
    c += vec3(spec * 0.9);
    float alfa = mix(0.50, 0.84, vHondo) + 0.25 * fres;

    // LA ESPUMA: granos de un cuarto de bloque que se renuevan (burbujas),
    // mezclados con manchas de un bloque: borde suave, no sal y pimienta.
    if (vEspuma > 0.02) {
        float paso = floor(uTiempo * 2.0) * 3.7;
        float r1 = fract(sin(dot(floor(vBase * 4.0), vec2(12.9898, 78.233)) + paso) * 43758.5453);
        float r2 = fract(sin(dot(floor(vBase), vec2(39.3468, 11.135))) * 24634.6345);
        float r = 0.55 * r1 + 0.45 * r2;
        float blanco = smoothstep(r - 0.12, r + 0.12, vEspuma * 1.1);
        c = mix(c, min(uLuz * 1.05, vec3(1.0)), blanco * 0.92);
        alfa = mix(alfa, 0.95, blanco);
    }

    float dist = length(vOjo);
    float f = 0.0;
    if (uNieblaModo == 0) f = smoothstep(0.0, 1.0, (dist - uNieblaIni) / max(uNieblaFin - uNieblaIni, 0.001));
    else if (uNieblaModo == 1) f = 1.0 - exp(-uNieblaDensidad * dist);
    else if (uNieblaModo == 2) { float d = uNieblaDensidad * dist; f = 1.0 - exp(-d * d); }
    f = clamp(f, 0.0, 1.0);
    colorSalida = vec4(mix(c, uNieblaColor, f), clamp(alfa, 0.0, 1.0));
}
)";

struct Malla {
    // GL
    PFN_GenBuffers genBuffers = nullptr; PFN_BindBuffer bindBuffer = nullptr;
    PFN_BufferData bufferData = nullptr; PFN_DeleteBuffers deleteBuffers = nullptr;
    PFN_Uniform4f uniform4f = nullptr;
    GLuint prog = 0, vbo = 0, ibo = 0, texMascara = 0;
    GLint uCentro = -1, uFase = -1, uH = -1, uMarea = -1, uRadio = -1, uMascara = -1;
    GLint uTexturas = -1, uCapaAgua = -1, uScroll = -1, uRegion = -1, uLuz = -1, uCielo = -1;
    GLint uSolOjo = -1, uSolBrilla = -1, uTiempo = -1;
    GLint uNieblaColor = -1, uNieblaIni = -1, uNieblaFin = -1, uNieblaModo = -1, uNieblaDensidad = -1;
    bool fallo = false;

    // La rejilla
    int lado = 0;                       // vertices por lado (2M+1)
    std::vector<float> local;           // xz de cada vertice, relativos al centro
    std::vector<unsigned short> indices;
    int nIndices = 0;
    int ultimoCx = 1 << 30, ultimoCz = 1 << 30;
    unsigned ultimaVersion = ~0u;
    float ultimoRadio = -1.0f;
    int cuadrosDibujados = 0;

    bool listo() const { return prog != 0 && !fallo; }

    bool iniciar() {
        if (prog || fallo) return listo();
        auto get = [](const char* n) { return (void*)wglGetProcAddress(n); };
        genBuffers = (PFN_GenBuffers)get("glGenBuffers");
        bindBuffer = (PFN_BindBuffer)get("glBindBuffer");
        bufferData = (PFN_BufferData)get("glBufferData");
        deleteBuffers = (PFN_DeleteBuffers)get("glDeleteBuffers");
        uniform4f = (PFN_Uniform4f)get("glUniform4f");
        if (!genBuffers || !bindBuffer || !bufferData || !uniform4f || !pglCreateProgram) { fallo = true; return false; }
        const std::string vs = std::string("#version 130\n") + Oceano::fuenteGLSL() + VS_CUERPO;
        GLuint v = compilar(GL_VERTEX_SHADER, vs.c_str(), "oceano (vertices)");
        if (!v) { fallo = true; return false; }
        GLuint f = compilar(GL_FRAGMENT_SHADER, FS, "oceano (fragmentos)");
        if (!f) { pglDeleteShader(v); fallo = true; return false; }
        prog = pglCreateProgram();
        pglAttachShader(prog, v); pglAttachShader(prog, f);
        pglBindAttribLocation(prog, 0, "aLocal");
        pglLinkProgram(prog);
        pglDeleteShader(v); pglDeleteShader(f);
        GLint ok = 0; pglGetProgramiv(prog, GL_LINK_STATUS, &ok);
        if (!ok) { prog = 0; fallo = true; return false; }
        auto U = [&](const char* n) { return pglGetUniformLocation(prog, n); };
        uCentro = U("uCentro"); uFase = U("uFase"); uH = U("uH"); uMarea = U("uMarea");
        uRadio = U("uRadio"); uMascara = U("uMascara"); uTexturas = U("uTexturas");
        uCapaAgua = U("uCapaAgua"); uScroll = U("uScroll"); uRegion = U("uRegion");
        uLuz = U("uLuz"); uCielo = U("uCielo"); uSolOjo = U("uSolOjo"); uSolBrilla = U("uSolBrilla");
        uTiempo = U("uTiempo"); uNieblaColor = U("uNieblaColor"); uNieblaIni = U("uNieblaIni");
        uNieblaFin = U("uNieblaFin"); uNieblaModo = U("uNieblaModo"); uNieblaDensidad = U("uNieblaDensidad");
        pglUseProgram(prog);
        pglUniform1i(uTexturas, 0);
        pglUniform1i(uMascara, 1);
        pglUseProgram(0);

        genBuffers(1, &vbo); genBuffers(1, &ibo);
        glGenTextures(1, &texMascara);
        glBindTexture(GL_TEXTURE_2D, texMascara);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        std::vector<unsigned char> cero(Oceano::MASCARA_N * Oceano::MASCARA_N, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, Oceano::MASCARA_N, Oceano::MASCARA_N, 0,
                     GL_LUMINANCE, GL_UNSIGNED_BYTE, cero.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        std::cout << "[OCEANO] Malla del oceano lista" << std::endl;
        return true;
    }

    // ⭐ LA REJILLA DEFORMADA. M = vertices por medio lado (calidad). La
    // distancia al centro va como R * (a |u| + (1 - a) u^2): densa cerca.
    // Los indices son FIJOS y van por TESELAS de TESELA x TESELA cuadros: cada
    // cuadro solo elige que teselas dibuja (rangos contiguos del mismo buffer).
    // MEDIDO (2026-12-15): rehacer y subir los indices cuadro a cuadro costaba
    // 2-7 ms cada vez que el centro saltaba (2-3 veces por segundo volando);
    // elegir teselas cuesta ~0,2 ms y no sube nada a la GPU.
    static constexpr int TESELA = 16;
    struct Tesela { int primero = 0, cuenta = 0; float x0 = 0, x1 = 0, z0 = 0, z1 = 0; };
    std::vector<Tesela> teselas;
    std::vector<std::pair<int, int>> rangos;     // (primer indice, cuantos) a dibujar
    void construirRejilla(int M, float radio) {
        if (M < 16) M = 16;
        if (M > 127) M = 127;               // indices de 16 bits: (2M+1)^2 < 65536
        lado = 2 * M + 1;
        const float a = 0.35f;
        local.resize((size_t)lado * lado * 2);
        std::vector<float> eje(lado);
        for (int i = 0; i < lado; ++i) {
            const float u = (float)(i - M) / (float)M;
            const float au = std::fabs(u);
            eje[i] = (u < 0 ? -1.0f : 1.0f) * radio * (a * au + (1.0f - a) * au * au);
        }
        for (int j = 0; j < lado; ++j)
            for (int i = 0; i < lado; ++i) {
                local[((size_t)j * lado + i) * 2 + 0] = eje[i];
                local[((size_t)j * lado + i) * 2 + 1] = eje[j];
            }
        bindBuffer(GL_ARRAY_BUFFER, vbo);
        bufferData(GL_ARRAY_BUFFER, (ptrdiff_t)(local.size() * sizeof(float)), local.data(), GL_STATIC_DRAW);
        bindBuffer(GL_ARRAY_BUFFER, 0);
        // Los indices, tesela a tesela.
        const int Q = lado - 1, nT = (Q + TESELA - 1) / TESELA;
        indices.clear();
        teselas.clear();
        for (int tj = 0; tj < nT; ++tj)
            for (int ti = 0; ti < nT; ++ti) {
                Tesela t;
                t.primero = (int)indices.size();
                const int i0 = ti * TESELA, i1 = (std::min)(Q, i0 + TESELA);
                const int j0 = tj * TESELA, j1 = (std::min)(Q, j0 + TESELA);
                for (int j = j0; j < j1; ++j)
                    for (int i = i0; i < i1; ++i) {
                        const unsigned short p = (unsigned short)(j * lado + i), b = (unsigned short)(p + 1);
                        const unsigned short c = (unsigned short)(p + lado), d = (unsigned short)(c + 1);
                        indices.push_back(p); indices.push_back(c); indices.push_back(b);
                        indices.push_back(b); indices.push_back(c); indices.push_back(d);
                    }
                t.cuenta = (int)indices.size() - t.primero;
                t.x0 = eje[i0]; t.x1 = eje[i1]; t.z0 = eje[j0]; t.z1 = eje[j1];
                teselas.push_back(t);
            }
        bindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        bufferData(GL_ELEMENT_ARRAY_BUFFER, (ptrdiff_t)(indices.size() * sizeof(unsigned short)),
                   indices.data(), GL_STATIC_DRAW);
        bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        nIndices = (int)indices.size();
        ultimoRadio = radio;
        ultimoCx = 1 << 30;                 // elegir de nuevo las teselas
    }

    // Sube la mascara si cambio.
    void subirMascara(Oceano::Mascara& m) {
        if (!m.sucia || !texMascara) return;
        glBindTexture(GL_TEXTURE_2D, texMascara);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Oceano::MASCARA_N, Oceano::MASCARA_N,
                        GL_LUMINANCE, GL_UNSIGNED_BYTE, m.cod.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
        m.sucia = false;
    }

    // Que teselas tocan una columna de mar (o playa): una tabla de sumas de la
    // region y una consulta O(1) por tesela. Si solo cambio la mascara (no el
    // centro), como mucho cada `ESPERA` llamadas.
    std::vector<int> suma;
    int esperando = 0;
    static constexpr int ESPERA = 15;
    bool rehacerIndices(const Oceano::Mascara& m, const Oceano::Region& r) {
        const bool centro = r.cx != ultimoCx || r.cz != ultimoCz;
        if (!centro && m.version == ultimaVersion) return false;
        if (!centro && ++esperando < ESPERA) return false;
        esperando = 0;
        ultimoCx = r.cx; ultimoCz = r.cz; ultimaVersion = m.version;
        // La tabla cubre [c - R - 2, c + R + 2) en las dos direcciones.
        const int R = (int)r.radio + 2, L = 2 * R + 1;
        suma.assign((size_t)(L + 1) * (L + 1), 0);
        for (int j = 0; j < L; ++j) {
            int fila = 0;
            for (int i = 0; i < L; ++i) {
                fila += m.en(r.cx - R + i, r.cz - R + j) != Oceano::COD_NADA ? 1 : 0;
                suma[(size_t)(j + 1) * (L + 1) + (i + 1)] = suma[(size_t)j * (L + 1) + (i + 1)] + fila;
            }
        }
        auto hayEn = [&](int x0, int z0, int x1, int z1) {   // columnas de mundo, inclusivas
            int a0 = x0 - (r.cx - R), b0 = z0 - (r.cz - R), a1 = x1 - (r.cx - R) + 1, b1 = z1 - (r.cz - R) + 1;
            a0 = a0 < 0 ? 0 : a0; b0 = b0 < 0 ? 0 : b0; a1 = a1 > L ? L : a1; b1 = b1 > L ? L : b1;
            if (a1 <= a0 || b1 <= b0) return false;
            const size_t W = (size_t)L + 1;
            return suma[b1 * W + a1] - suma[b0 * W + a1] - suma[b1 * W + a0] + suma[b0 * W + a0] > 0;
        };
        rangos.clear();
        cuadrosDibujados = 0;
        for (const Tesela& t : teselas) {
            // Un pelo de margen: la ola mueve el vertice de lado.
            if (!hayEn(r.cx + (int)std::floor(t.x0) - 1, r.cz + (int)std::floor(t.z0) - 1,
                       r.cx + (int)std::floor(t.x1) + 1, r.cz + (int)std::floor(t.z1) + 1)) continue;
            if (!rangos.empty() && rangos.back().first + rangos.back().second == t.primero)
                rangos.back().second += t.cuenta;          // contigua: un solo dibujo
            else
                rangos.push_back({ t.primero, t.cuenta });
            cuadrosDibujados += t.cuenta / 6;
        }
        return true;
    }

    struct Luz {
        float luz[3] = { 1, 1, 1 }, cielo[3] = { 0.5f, 0.7f, 1.0f }, solOjo[3] = { 0, 1, 0 };
        float solBrilla = 1.0f;
        float niebla[3] = { 0.5f, 0.7f, 1.0f };
        float nieblaIni = 0, nieblaFin = 1, nieblaDensidad = 0;
        int nieblaModo = 3;
    };

    // Dibuja (con el estado de la pasada del agua ya puesto: blend, mascara de
    // profundidad y funcion de profundidad las decide quien llama).
    void dibujar(const Oceano::Region& r, const Oceano::Estado& e, GLuint texArray, int capaAgua,
                 float scrollU, float scrollV, const Luz& l) {
        if (!listo() || rangos.empty() || !texArray) return;
        pglUseProgram(prog);
        pglActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texMascara);
        pglActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, texArray);
        pglUniform2f(uCentro, (float)r.cx, (float)r.cz);
        uniform4f(uFase, e.faseCentro[0], e.faseCentro[1], e.faseCentro[2], e.faseCentro[3]);
        pglUniform1f(uH, e.hAbierto);
        pglUniform1f(uMarea, e.marea);
        pglUniform1f(uRadio, r.radio);
        uniform4f(uRegion, (float)r.cx, (float)r.cz, r.radio, 0.0f);
        pglUniform1f(uCapaAgua, (float)capaAgua);
        pglUniform2f(uScroll, scrollU, scrollV);
        pglUniform3f(uLuz, l.luz[0], l.luz[1], l.luz[2]);
        pglUniform3f(uCielo, l.cielo[0], l.cielo[1], l.cielo[2]);
        pglUniform3f(uSolOjo, l.solOjo[0], l.solOjo[1], l.solOjo[2]);
        pglUniform1f(uSolBrilla, l.solBrilla);
        pglUniform1f(uTiempo, e.tiempo);
        pglUniform3f(uNieblaColor, l.niebla[0], l.niebla[1], l.niebla[2]);
        pglUniform1f(uNieblaIni, l.nieblaIni);
        pglUniform1f(uNieblaFin, l.nieblaFin);
        pglUniform1i(uNieblaModo, l.nieblaModo);
        pglUniform1f(uNieblaDensidad, l.nieblaDensidad);

        // Los arrays de la tuberia fija, apagados mientras: si quedan
        // encendidos el driver lee punteros viejos (ver terminarShaderTerreno).
        const GLboolean vA = glIsEnabled(GL_VERTEX_ARRAY), cA = glIsEnabled(GL_COLOR_ARRAY),
                        tA = glIsEnabled(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        bindBuffer(GL_ARRAY_BUFFER, vbo);
        bindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
        pglEnableVertexAttribArray(0);
        pglVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void*)0);
        for (const auto& rg : rangos)
            glDrawElements(GL_TRIANGLES, rg.second, GL_UNSIGNED_SHORT, (const void*)(size_t)(rg.first * sizeof(unsigned short)));
        pglDisableVertexAttribArray(0);
        bindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        bindBuffer(GL_ARRAY_BUFFER, 0);
        if (vA) glEnableClientState(GL_VERTEX_ARRAY);
        if (cA) glEnableClientState(GL_COLOR_ARRAY);
        if (tA) glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        pglActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, 0);
        pglActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
        pglUseProgram(0);
    }

    // Para el shader del terreno: la mascara en la unidad 1.
    void atarMascara() const {
        if (!texMascara) return;
        pglActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, texMascara);
        pglActiveTexture(GL_TEXTURE0);
    }
};

}  // namespace OceanoGL
}  // namespace Render
