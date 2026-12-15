#pragma once
// ============================================================================
// ⭐ EL RELOJ DE LA GPU: CUANTO TARDA DE VERDAD CADA FASE DEL CUADRO
// ============================================================================
// PEDIDO (2026-12-05): "elimina los bajones que pasan cuando miras abajo [...]
// y que al mirar arriba se suben agresivos los fps".
//
// MEDIDO antes de escribir esto (banco caminando, 25 s por toma):
//   mirando abajo  53-73 FPS, swap 6-13 ms
//   al frente      65-99 FPS, swap 1-5 ms
//   arriba        100-142 FPS, swap 1-3 ms
// con el render de CPU igual en las tres (~2-3 ms). O sea, el bajon es la GPU.
// Y apagar el cuerpo o las matas no lo explicaba (A/B dentro del ruido).
//
// El "swap" solo dice que la GPU iba atrasada, no EN QUE. Esto si: marcas de
// tiempo de la propia GPU (glQueryCounter + GL_TIMESTAMP, GL 3.3, que la UHD
// 620 tiene) en puntos fijos del cuadro. Se leen 3 cuadros despues, cuando ya
// estan listas, asi que medir no frena nada.
//
// Con VW_GPU=1 se activa; sin ella no crea ni una consulta.
// ============================================================================

#include <cstdint>
#include <cstdlib>
#ifndef APIENTRY
#define APIENTRY __stdcall
#endif

namespace TiempoGPU {

constexpr int MARCAS = 11;         // ver NOMBRES
constexpr int ANILLO = 4;          // cuadros en vuelo
// ⭐ 2026-12-15: el "opaco" de antes se parte en macizo / recorte / cesped / musgo,
// y "items+hud" en items / juntos+lluvia (ahi va el agua diferida) / hud.
// MEDIDO con esto (UHD 620, vista fija): el agua es ~3 ms de los ~8-11 del
// cuadro, y la mitad era su prepase de profundidad (ver parche 01); el
// macizo no es de relleno (a 640x360 baja solo un 20 %), son vertices; y con
// arboles y matas a la vista el recorte llega a 8-13 ms, lo mas caro de todo.
inline const char* NOMBRES[MARCAS - 1] = { "cielo+previo", "macizo", "recorte", "cesped", "musgo", "agua+resto", "fauna+cuerpo", "items", "juntos+lluvia", "hud" };

typedef void (APIENTRY* PFN_Gen)(int, unsigned*);
typedef void (APIENTRY* PFN_Contador)(unsigned, unsigned);
typedef void (APIENTRY* PFN_Res64)(unsigned, unsigned, unsigned long long*);
typedef void (APIENTRY* PFN_ResI)(unsigned, unsigned, int*);

struct Estado {
    bool activo = false, listo = false;
    PFN_Gen gen = nullptr; PFN_Contador contador = nullptr;
    PFN_Res64 res64 = nullptr; PFN_ResI resI = nullptr;
    unsigned q[ANILLO][MARCAS] = {};
    bool usada[ANILLO][MARCAS] = {};
    int cuadro = 0;
    double acum[MARCAS] = {};
    long long n = 0;
};
inline Estado& e() { static Estado s; return s; }

// `cargar` es glfwGetProcAddress (o equivalente).
template <class F>
inline void iniciar(F cargar) {
    Estado& s = e();
    const char* v = std::getenv("VW_GPU");
    if (!v || v[0] != '1') return;
    s.gen      = (PFN_Gen)cargar("glGenQueries");
    s.contador = (PFN_Contador)cargar("glQueryCounter");
    s.res64    = (PFN_Res64)cargar("glGetQueryObjectui64v");
    s.resI     = (PFN_ResI)cargar("glGetQueryObjectiv");
    if (!s.gen || !s.contador || !s.res64 || !s.resI) return;
    s.gen(ANILLO * MARCAS, &s.q[0][0]);
    s.activo = true;
}

inline void marca(int i) {
    Estado& s = e();
    if (!s.activo || i < 0 || i >= MARCAS) return;
    s.contador(s.q[s.cuadro][i], 0x8E28 /* GL_TIMESTAMP */);
    s.usada[s.cuadro][i] = true;
}

// Al final del cuadro: lee el cuadro mas viejo del anillo y avanza.
inline void finCuadro() {
    Estado& s = e();
    if (!s.activo) return;
    s.cuadro = (s.cuadro + 1) % ANILLO;
    const int k = s.cuadro;                       // el que se va a reutilizar
    bool todas = true;
    unsigned long long t[MARCAS] = {};
    for (int i = 0; i < MARCAS; ++i) {
        if (!s.usada[k][i]) { todas = false; break; }
        int lista = 0;
        s.resI(s.q[k][i], 0x8867 /* GL_QUERY_RESULT_AVAILABLE */, &lista);
        if (!lista) { todas = false; break; }
        s.res64(s.q[k][i], 0x8866 /* GL_QUERY_RESULT */, &t[i]);
    }
    if (todas) {
        for (int i = 0; i + 1 < MARCAS; ++i)
            s.acum[i] += (double)(t[i + 1] - t[i]) / 1e6;
        s.acum[MARCAS - 1] += (double)(t[MARCAS - 1] - t[0]) / 1e6;
        ++s.n;
    }
    for (int i = 0; i < MARCAS; ++i) s.usada[k][i] = false;
}

// Medias en ms desde el ultimo informe, y reinicia.
template <class Salida>
inline void informe(Salida& out) {
    Estado& s = e();
    if (!s.activo || s.n == 0) return;
    out << "[GPU](ms/cuadro)";
    for (int i = 0; i + 1 < MARCAS; ++i) out << " " << NOMBRES[i] << "=" << s.acum[i] / (double)s.n;
    out << " total=" << s.acum[MARCAS - 1] / (double)s.n << "\n";
    for (double& a : s.acum) a = 0;
    s.n = 0;
}

} // namespace TiempoGPU
