#pragma once
// ============================================================================
// ⭐ EL GRABADOR DE DIBUJO INMEDIATO: LA COSTURA DEL MOTOR GRAFICO
// ============================================================================
// PEDIDO: "actualiza el motor grafico para vulkan y sea mas eficiente y mucho
// mas manejable y optimizado". Decidido con el jugador: POR ETAPAS. Esta es la
// etapa 1, la que hace posible la 2 (Vulkan) sin reescribir el juego.
//
// MEDIDO (script sobre src/, 2026-12-05):
//
//     3.613 llamadas OpenGL, 3.265 de ellas en main.cpp
//       161 glBegin / glEnd          (HUD, menus, letras, cielo, mano, items)
//     1.319 glVertex2f / glVertex3f  (uno por vertice, cada uno al driver)
//       511 glColor3f / glColor4f
//       158 glTexCoord2f
//
// Vulkan no tiene NADA de eso: ni glBegin, ni color "actual", ni QUADS. Un
// backend Vulkan solo sabe recibir LISTAS DE VERTICES con su topologia. Asi
// que el primer paso no es Vulkan: es que todo el dibujo inmediato del juego
// pase por UN sitio que lo convierta en listas. Ese sitio es este.
//
//     codigo del juego        glBegin / glColor / glVertex / glEnd  (igual que siempre)
//            |
//     Grabadora               apunta cada vertice con su color y su textura
//            |                y junta los lotes que se pueden juntar
//     Backend                 OpenGL hoy (InmediatoGL.h); Vulkan manana
//
// LO QUE SE GANA YA, CON OPENGL:
//   1. Un lote grande (las 1.400 estrellas, la via lactea, una letra de 30
//      vertices) sale en UNA llamada glDrawArrays en vez de una por vertice,
//      color y coordenada.
//   2. Dentro de un `Grupo` (las letras de un texto), los lotes del mismo tipo
//      se juntan: una frase de 40 letras es UNA llamada, no 40 glBegin.
//
// ⚠️ LA REGLA DEL GRUPO: dentro de un `Grupo` no puede cambiar NINGUN estado
// de OpenGL que no pase por aqui (textura, mezcla, matrices, grosor de linea),
// porque los vertices pendientes se dibujarian con el estado nuevo. Por eso
// solo se abre en bucles verificados que no hacen mas que glBegin/glVertex/
// glColor/glEnd (los de texto). El color SI puede cambiar: va en cada vertice.
//
// Este archivo NO incluye OpenGL: se prueba sin GPU (tests/test_inmediato.cpp)
// con un backend falso.
// ============================================================================

#include <cstdint>
#include <cstddef>
#include <vector>

namespace Render {
namespace Inmediato {

// Las mismas cifras que GL_POINTS, GL_LINES... para no traducir nada.
constexpr unsigned PUNTOS = 0x0000, LINEAS = 0x0001, LAZO = 0x0002, TIRA_LINEAS = 0x0003,
                   TRIANGULOS = 0x0004, TIRA_TRIANGULOS = 0x0005, ABANICO = 0x0006,
                   CUADROS = 0x0007, TIRA_CUADROS = 0x0008, POLIGONO = 0x0009;

// Solo las primitivas SUELTAS se pueden poner una detras de otra en la misma
// llamada: dos tiras o dos abanicos juntos se unirian por el medio.
inline bool sePuedeJuntar(unsigned m) {
    return m == PUNTOS || m == LINEAS || m == TRIANGULOS || m == CUADROS;
}

// Cuantos vertices tiene cada primitiva suelta (0 = las tiras, sin minimo fijo).
inline int verticesPorPrimitiva(unsigned m) {
    switch (m) {
        case PUNTOS: return 1;
        case LINEAS: return 2;
        case TRIANGULOS: return 3;
        case CUADROS: return 4;
        default: return 0;
    }
}

// 36 bytes. El color en float y no en 4 bytes: glColor4f admite valores que
// la tuberia fija recorta DESPUES de iluminar, y el lote tiene que dar
// exactamente la misma imagen que el dibujo inmediato.
struct Vertice {
    float x, y, z;
    float u, v;
    float r, g, b, a;
};

// Lo que el grabador necesita del API grafico. OpenGL en InmediatoGL.h; un
// backend Vulkan implementaria lo mismo (topologia + lista de vertices).
struct Backend {
    void* ctx = nullptr;
    // Dibuja `n` vertices con esa primitiva. Puede dejar el color y la
    // coordenada de textura "actuales" del API como quiera: despues de cada
    // llamada el grabador los vuelve a fijar.
    void (*dibujar)(void* ctx, unsigned modo, const Vertice* v, int n) = nullptr;
    // Lee el color y la coordenada actuales del API (solo cuando el grabador
    // no los conoce: al empezar, tras glPopAttrib o tras una lista).
    void (*leerActual)(void* ctx, float color[4], float tex[2]) = nullptr;
    void (*fijarColor)(void* ctx, const float c[4]) = nullptr;
    void (*fijarTex)(void* ctx, const float t[2]) = nullptr;
};

// Para el registro: lo que se pidio frente a lo que de verdad llego al API.
struct Estadisticas {
    uint32_t lotes = 0;       // glBegin pedidos
    uint32_t dibujos = 0;     // llamadas reales al backend
    uint32_t vertices = 0;
    uint32_t lecturas = 0;    // veces que hubo que preguntarle el estado al API
};

class Grabadora {
public:
    Backend backend;
    Estadisticas est;

    // ---- lo que sustituye a glBegin / glEnd ----
    void empezar(unsigned modo) {
        if (abierto_) terminar();            // un glBegin sin su glEnd: se cierra
        conocer();
        // Lo pendiente solo se queda si este lote puede ir detras.
        if (!pend_.empty() && (grupo_ == 0 || modo != modoPend_ || !sePuedeJuntar(modo)))
            vaciar();
        modoPend_ = modo;
        abierto_ = true;
        inicio_ = pend_.size();
        ++est.lotes;
    }

    void terminar() {
        if (!abierto_) return;
        abierto_ = false;
        // Una primitiva a medias (un cuadro con 3 vertices) OpenGL la ignora.
        // Juntada con otras desplazaria a todas las de detras: se quita.
        const int k = verticesPorPrimitiva(modoPend_);
        if (k > 1) {
            const size_t n = pend_.size() - inicio_;
            pend_.resize(inicio_ + n / (size_t)k * (size_t)k);
        }
        if (grupo_ == 0 || !sePuedeJuntar(modoPend_)) {
            vaciar();                        // ya deja el color y la textura fijados
        } else if (sucio_) {
            // Se queda pendiente; aun asi el color "actual" del API tiene que
            // ser el ultimo que se pidio, como despues de un glEnd de verdad.
            fijarActual();
        }
    }

    // ---- lo que sustituye a glColor / glTexCoord / glVertex ----
    void color(float r, float g, float b, float a) {
        color_[0] = r; color_[1] = g; color_[2] = b; color_[3] = a;
        colorConocido_ = true;
        if (abierto_) sucio_ = true;         // va en los vertices; al API, al cerrar
        else if (backend.fijarColor) backend.fijarColor(backend.ctx, color_);
    }

    void texCoord(float u, float v) {
        tex_[0] = u; tex_[1] = v;
        texConocida_ = true;
        if (abierto_) sucio_ = true;
        else if (backend.fijarTex) backend.fijarTex(backend.ctx, tex_);
    }

    void vertice(float x, float y, float z) {
        if (!abierto_) return;               // fuera de glBegin, OpenGL no hace nada
        pend_.push_back(Vertice{ x, y, z, tex_[0], tex_[1], color_[0], color_[1], color_[2], color_[3] });
    }

    // ---- el estado de fuera ----
    // Dibuja lo pendiente. Se llama antes de cualquier cambio de estado que el
    // grabador conozca (glPopAttrib, listas) y al cerrar un Grupo.
    void vaciar() {
        if (pend_.empty()) return;
        if (backend.dibujar) backend.dibujar(backend.ctx, modoPend_, pend_.data(), (int)pend_.size());
        ++est.dibujos;
        est.vertices += (uint32_t)pend_.size();
        pend_.clear();
        inicio_ = 0;
        fijarActual();
    }

    // El color y la textura del API pueden haber cambiado por debajo
    // (glPopAttrib, una lista): se volveran a leer al siguiente glBegin.
    void olvidar() {
        colorConocido_ = false;
        texConocida_ = false;
    }

    void abrirGrupo() { ++grupo_; }
    void cerrarGrupo() {
        if (grupo_ > 0 && --grupo_ == 0) vaciar();
    }

    bool abierto() const { return abierto_; }
    bool enGrupo() const { return grupo_ > 0; }
    size_t pendientes() const { return pend_.size(); }
    const float* colorActual() const { return color_; }
    const float* texActual() const { return tex_; }

private:
    void conocer() {
        if (colorConocido_ && texConocida_) return;
        float c[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, t[2] = { 0.0f, 0.0f };
        if (backend.leerActual) backend.leerActual(backend.ctx, c, t);
        ++est.lecturas;
        if (!colorConocido_) { color_[0] = c[0]; color_[1] = c[1]; color_[2] = c[2]; color_[3] = c[3]; }
        if (!texConocida_) { tex_[0] = t[0]; tex_[1] = t[1]; }
        colorConocido_ = texConocida_ = true;
    }

    void fijarActual() {
        if (backend.fijarColor) backend.fijarColor(backend.ctx, color_);
        if (backend.fijarTex) backend.fijarTex(backend.ctx, tex_);
        sucio_ = false;
    }

    std::vector<Vertice> pend_;
    unsigned modoPend_ = CUADROS;
    size_t inicio_ = 0;              // donde empieza el lote abierto dentro de pend_
    bool abierto_ = false;
    bool sucio_ = false;             // se pidio color/textura dentro y el API no lo sabe
    int grupo_ = 0;
    float color_[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float tex_[2] = { 0.0f, 0.0f };
    bool colorConocido_ = false, texConocida_ = false;
};

// Junta en una llamada los lotes del bloque. Ver "LA REGLA DEL GRUPO" arriba.
struct Grupo {
    Grabadora& g;
    explicit Grupo(Grabadora& gr) : g(gr) { g.abrirGrupo(); }
    ~Grupo() { g.cerrarGrupo(); }
    Grupo(const Grupo&) = delete;
    Grupo& operator=(const Grupo&) = delete;
};

} // namespace Inmediato
} // namespace Render
