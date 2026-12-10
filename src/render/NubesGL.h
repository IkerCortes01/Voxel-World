#pragma once
// ============================================================================
// EL DIBUJO DE LAS NUBES: IMPOSTORES DE ESFERA
// ============================================================================
// Cada bola de Nubes.h es un cuadro de cuatro vertices que mira a la camara.
// El shader de fragmentos hace el resto: dentro del circulo inscrito calcula
// la normal de la esfera (x, y, sqrt(1 - x2 - y2)) y la ilumina.
//
//   LUZ DEL SOL   envuelta (la mitad oscura no se queda negra: una nube deja
//                 pasar luz), del color de luzSol: blanca a mediodia, dorada
//                 al atardecer, casi nada de noche.
//   CIELO         lo que mira arriba recibe el azul del cenit; lo que mira
//                 abajo, el del horizonte, mas apagado. Eso es lo que da a la
//                 base del cumulo su gris azulado.
//   CONTRALUZ     mirando hacia el sol los bordes se encienden: el "borde de
//                 plata" de las nubes de verdad.
//   LEJANIA       las del horizonte se funden con su color.
//   BORDE SUAVE   la opacidad cae hacia el borde del circulo, asi que las bolas
//                 que se solapan se funden en una sola nube.
//   DESHILACHADO  dos octavas de un ruido de valor (cuatro senos por octava)
//                 comen el borde de cada bola de forma irregular y abollan su
//                 normal: el contorno deja de ser un circulo y la superficie
//                 tiene "coliflor". Cada bola lleva su semilla, asi que no hay
//                 dos iguales.
//
// Sin profundidad, como el cielo: van al fondo y el terreno las tapa. Si el
// driver no tiene GLSL, `listo()` da false y simplemente no hay nubes.
// ============================================================================

#include "TerrenoGL.h"
#include "Nubes.h"

#include <cmath>
#include <cstdint>
#include <vector>

namespace Render {

// ⭐ EL RUIDO DE LAS NUBES, EN UNA TEXTURA. PEDIDO: "mejora la calidad, fps y
// rendimiento ... que este por defecto a 200-100 fps".
//
// MEDIDO (log.txt, Intel UHD 620): de ~17 ms por cuadro, entre 11 y 16 eran
// del CIELO, y el cielo es sobre todo esto: miles de bolas translucidas, una
// encima de otra, y cada pixel calculaba dos octavas de ruido de valor --
// ocho `azar()` con su seno, su producto y su fract--. Es aritmetica pura por
// pixel, y en una integrada es lo mas caro que hay.
//
// El ruido no depende de nada del cuadro: es una funcion fija del plano. Asi
// que se calcula UNA vez, aqui, en una textura de 128 x 128 que se repite
// (32 celdas de red, 4 texeles por celda, ya suavizadas con la misma curva
// f*f*(3-2f)), y el shader la lee con dos texture2D. El filtro bilineal entre
// texeles hace el resto. Mismo tipo de ruido, una fraccion del coste.
constexpr int RUIDO_LADO = 128;      // texeles
constexpr int RUIDO_CELDAS = 32;     // celdas de la red en ese lado (periodo)

// El valor de la red en la celda (i, j), repetido cada RUIDO_CELDAS.
inline float azarRed(int i, int j) {
    i = ((i % RUIDO_CELDAS) + RUIDO_CELDAS) % RUIDO_CELDAS;
    j = ((j % RUIDO_CELDAS) + RUIDO_CELDAS) % RUIDO_CELDAS;
    uint32_t h = (uint32_t)i * 374761393u + (uint32_t)j * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFu) / 65535.0f;
}

// El ruido suave en (x, y), en unidades de celda: lo mismo que `ruido()` del
// shader de antes, pero periodico.
inline float ruidoRed(float x, float y) {
    const int i = (int)std::floor(x), j = (int)std::floor(y);
    float fx = x - (float)i, fy = y - (float)j;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float a = azarRed(i, j), b = azarRed(i + 1, j);
    const float c = azarRed(i, j + 1), d = azarRed(i + 1, j + 1);
    const float ab = a + (b - a) * fx, cd = c + (d - c) * fx;
    return ab + (cd - ab) * fy;
}

struct DibujoNubes {
    GLuint prog = 0;
    GLuint texRuido = 0;
    GLint uSol = -1, uArriba = -1, uLuz = -1, uCielo = -1, uSuelo = -1, uHorizonte = -1, uRuido = -1;
    bool intentado = false, ok = false;
    // Los cuatro vertices de cada bola, ya montados (ver `dibujar`).
    std::vector<float> vPos, vCol, vTex;
    int nMontadas = 0;

    bool listo() {
        if (intentado) return ok;
        intentado = true;
        if (!pglCreateProgram || !pglUseProgram || !pglUniform3f) return false;
        static const char* VS =
            "#version 120\n"
            "varying vec2 vUV;\n"
            "varying vec4 vDatos;\n"   // sombra, lejos, semilla, alfa
            "void main() {\n"
            "    vUV = gl_MultiTexCoord0.xy;\n"
            "    vDatos = gl_Color;\n"
            "    vec4 c = gl_ModelViewMatrix * gl_Vertex;\n"
            "    c.xy += gl_MultiTexCoord0.xy * gl_MultiTexCoord0.z;\n"
            "    gl_Position = gl_ProjectionMatrix * c;\n"
            "}\n";
        static const char* FS =
            "#version 120\n"
            "uniform vec3 uSol, uArriba, uLuz, uCielo, uSuelo, uHorizonte;\n"
            "uniform sampler2D uRuido;\n"   // el ruido ya hecho (ver RUIDO_LADO): 32 celdas por vuelta
            "varying vec2 vUV;\n"
            "varying vec4 vDatos;\n"
            "float ruido(vec2 p) { return texture2D(uRuido, p * (1.0 / 32.0)).r; }\n"
            "void main() {\n"
            "    float r2 = dot(vUV, vUV);\n"
            "    if (r2 >= 1.0) discard;\n"
            "    vec2 q = vUV + vDatos.z * 37.0;\n"
            "    float nz = ruido(q * 2.6) * 0.65 + ruido(q * 5.8 + 3.1) * 0.35;\n"
            "    float cuerpo = (1.0 - r2) - (nz - 0.5) * 0.6;\n"
            "    float a = vDatos.w * smoothstep(0.0, 0.75, cuerpo);\n"
            "    if (a < 0.004) discard;\n"
            "    vec3 n = normalize(vec3((vUV + (nz - 0.5) * 0.35) * 0.7, sqrt(1.0 - r2) + 0.3));\n"
            "    float envuelta = clamp(dot(n, uSol) * 0.6 + 0.4, 0.0, 1.0);\n"
            "    float arriba = dot(n, uArriba) * 0.5 + 0.5;\n"
            "    vec3 cielo = mix(uSuelo, uCielo, arriba);\n"
            "    float contra = max(-uSol.z, 0.0);\n"
            "    float plata = pow(1.0 - n.z, 3.0) * contra * contra;\n"
            "    vec3 c = cielo * 0.55\n"
            "           + uLuz * (0.30 + 0.70 * envuelta) * mix(0.75, 1.0, vDatos.x)\n"
            "           + uLuz * (plata * 0.9 + contra * contra * contra * 0.15);\n"
            "    c = mix(c, uHorizonte, vDatos.y * 0.75);\n"
            "    gl_FragColor = vec4(clamp(c, 0.0, 1.0), a);\n"
            "}\n";
        const GLuint vs = compilar(GL_VERTEX_SHADER, VS, "nubes/vertices");
        if (!vs) return false;
        const GLuint fs = compilar(GL_FRAGMENT_SHADER, FS, "nubes/fragmentos");
        if (!fs) { pglDeleteShader(vs); return false; }
        prog = pglCreateProgram();
        pglAttachShader(prog, vs);
        pglAttachShader(prog, fs);
        pglLinkProgram(prog);
        pglDeleteShader(vs);
        pglDeleteShader(fs);
        GLint enlazado = 0;
        pglGetProgramiv(prog, GL_LINK_STATUS, &enlazado);
        if (!enlazado) { prog = 0; return false; }
        uSol = pglGetUniformLocation(prog, "uSol");
        uArriba = pglGetUniformLocation(prog, "uArriba");
        uLuz = pglGetUniformLocation(prog, "uLuz");
        uCielo = pglGetUniformLocation(prog, "uCielo");
        uSuelo = pglGetUniformLocation(prog, "uSuelo");
        uHorizonte = pglGetUniformLocation(prog, "uHorizonte");
        uRuido = pglGetUniformLocation(prog, "uRuido");

        // La textura del ruido: se calcula una vez y se repite (GL_REPEAT).
        {
            std::vector<unsigned char> px((size_t)RUIDO_LADO * RUIDO_LADO);
            const float paso = (float)RUIDO_CELDAS / (float)RUIDO_LADO;
            for (int y = 0; y < RUIDO_LADO; ++y)
                for (int x = 0; x < RUIDO_LADO; ++x) {
                    const float v = ruidoRed((float)x * paso, (float)y * paso);
                    px[(size_t)y * RUIDO_LADO + x] = (unsigned char)(v * 255.0f + 0.5f);
                }
            GLint antes = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &antes);
            glGenTextures(1, &texRuido);
            glBindTexture(GL_TEXTURE_2D, texRuido);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE8, RUIDO_LADO, RUIDO_LADO, 0,
                         GL_LUMINANCE, GL_UNSIGNED_BYTE, px.data());
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
            glBindTexture(GL_TEXTURE_2D, (GLuint)antes);
        }
        if (texRuido == 0) { prog = 0; return false; }
        pglUseProgram(prog);
        if (uRuido >= 0 && pglUniform1i) pglUniform1i(uRuido, 0);   // unidad 0
        pglUseProgram(0);
        ok = true;
        return ok;
    }

    // Monta los vertices de `n` bolas ya ordenadas de atras hacia delante.
    //
    // ⭐ SE MONTAN UNA VEZ Y SE DIBUJAN MUCHAS. Medido en la HD 4000 con el
    // cielo cubierto: mandar las bolas una a una (glBegin, cuatro vertices por
    // bola, hasta 8192 bolas) y regenerarlas y ordenarlas en CADA cuadro eran
    // 12 ms, mas que todo el resto del juego junto. Las nubes se mueven a un
    // bloque por segundo y estan a cientos: no cambian de un cuadro al
    // siguiente. Ahora quien llama las regenera unas pocas veces por segundo
    // (`montar`) y cada cuadro solo se dibuja el arreglo ya hecho.
    void montar(const Nubes::Bola* b, int n) {
        constexpr float ESCALA = 0.35f;         // la misma de `dibujar`
        static const float ESQ[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
        if (n < 0) n = 0;
        vPos.resize((size_t)n * 12);
        vCol.resize((size_t)n * 16);
        vTex.resize((size_t)n * 12);
        for (int i = 0; i < n; ++i) {
            const Nubes::Bola& o = b[i];
            const float x = o.x * ESCALA, y = o.y * ESCALA, z = o.z * ESCALA, r = o.radio * ESCALA;
            for (int k = 0; k < 4; ++k) {
                float* p = &vPos[(size_t)(i * 4 + k) * 3];
                float* cc = &vCol[(size_t)(i * 4 + k) * 4];
                float* tx = &vTex[(size_t)(i * 4 + k) * 3];
                p[0] = x; p[1] = y; p[2] = z;
                cc[0] = o.sombra; cc[1] = o.lejos; cc[2] = o.semilla; cc[3] = o.alfa;
                tx[0] = ESQ[k][0]; tx[1] = ESQ[k][1]; tx[2] = r;
            }
        }
        nMontadas = n;
    }

    // Dibuja lo montado. Las direcciones van en espacio de ojo y normalizadas;
    // los colores, en 0..1. (Sin ningun VBO enlazado: quien llama lo suelta.)
    void dibujar(const float sol[3], const float arriba[3],
                 const float luz[3], const float cielo[3], const float suelo[3],
                 const float horizonte[3]) {
        const int n = nMontadas;
        if (n <= 0 || !listo()) return;
        glPushAttrib(GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_FOG);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        pglUseProgram(prog);
        // El ruido, en la unidad 0. Se deja atada la textura de antes al
        // acabar, para no enganar a la cache de "textura atada" del gestor.
        if (pglActiveTexture) pglActiveTexture(GL_TEXTURE0);
        GLint texAntes = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texAntes);
        glBindTexture(GL_TEXTURE_2D, texRuido);
        pglUniform3f(uSol, sol[0], sol[1], sol[2]);
        pglUniform3f(uArriba, arriba[0], arriba[1], arriba[2]);
        pglUniform3f(uLuz, luz[0], luz[1], luz[2]);
        pglUniform3f(uCielo, cielo[0], cielo[1], cielo[2]);
        pglUniform3f(uSuelo, suelo[0], suelo[1], suelo[2]);
        pglUniform3f(uHorizonte, horizonte[0], horizonte[1], horizonte[2]);

        // ⭐ TODO EL CIELO DE NUBES SE DIBUJA A ESCALA. Llegan hasta 640
        // bloques y el plano lejano puede estar en 256: se recortarian. Como
        // este pase no tiene profundidad ni traslacion, encoger posiciones y
        // radios por igual da EXACTAMENTE la misma imagen, ya dentro.
        // (La escala va ya en los vertices: ver `montar`.)
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glVertexPointer(3, GL_FLOAT, 0, vPos.data());
        glColorPointer(4, GL_FLOAT, 0, vCol.data());
        glTexCoordPointer(3, GL_FLOAT, 0, vTex.data());
        glDrawArrays(GL_QUADS, 0, n * 4);
        glPopClientAttrib();
        pglUseProgram(0);
        glBindTexture(GL_TEXTURE_2D, (GLuint)texAntes);
        glPopAttrib();
        glDepthMask(GL_FALSE);
    }
};

} // namespace Render
