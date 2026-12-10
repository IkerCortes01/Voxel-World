#pragma once
// ============================================================================
// ⭐⭐ CALIDAD ADAPTATIVA DEL CESPED Y EL MUSGO
// ============================================================================
// PEDIDO (2026-12-06): "mejora la optimizacion y que el pasto no coma
// rendimiento [...] crea tecnologia para mantener calidad pero no gaste
// recurso".
//
// EL PROBLEMA. Un numero fijo de fibras es siempre un mal numero: en una GPU
// dedicada sobra potencia y se podria dibujar mas; en una integrada (la UHD
// 620 de esta maquina) 100 000 fibras por bloque cercano se comen el cuadro.
//
// LA TECNICA (la misma idea que la "resolucion dinamica" de las consolas, pero
// sobre la DENSIDAD de fibras en vez de sobre los pixeles):
//
//   1. Se mide el tiempo de cada cuadro (media movil, sin los tirones de carga).
//   2. Si va mas lento que el objetivo (FPS MINIMO de las opciones), la
//      calidad `q` baja un poco; si va holgado, sube. Pasos pequenos y una zona
//      muerta entre 0.85 y 1.05 del objetivo: no oscila.
//   3. Cada anillo dibuja q x sus fibras. El parche esta BARAJADO, asi que
//      cualquier principio del tramo es un muestreo uniforme del bloque: con
//      menos fibras no aparecen huecos, solo menos pelos.
//   4. Y para que el campo SE VEA IGUAL de lleno, cada fibra se ensancha en la
//      proporcion contraria (cobertura = numero x ancho). La GPU dibuja mucho
//      menos y la pantalla casi no cambia: es donde se "mantiene la calidad
//      sin gastar recurso".
//
//   5. Y SI EL CULPABLE NO ES EL PASTO, no se toca. Al empezar a bajar se apunta
//      el cuadro medio; si con la MITAD de fibras el cuadro no mejora ni un 8 %,
//      lo lento es otra cosa (la CPU, la bateria, los chunks): la calidad vuelve
//      a donde estaba y no se vuelve a probar en 10 s. MEDIDO: en bateria el
//      control bajaba el pasto al 8 % y el juego seguia a 30 FPS.
//
// Puro (sin OpenGL): lo prueba tests/test_calidad_adaptativa.cpp.
// ============================================================================

#include <algorithm>
#include <cmath>

namespace CalidadAdaptativa {

constexpr float ANCHO_MAX = 3.0f;    // ni fibras mas que 3 veces mas anchas
// Nunca menos de 1/ANCHO_MAX: hasta ahi el ensanchado tapa EXACTAMENTE lo que
// se quita, asi que el campo nunca se ve ralo ("mantener calidad"). MEDIDO: con
// el 8 % y la bateria metiendo ruido en los cuadros, se quedaba en 12-24 %.
constexpr float Q_MIN = 1.0f / ANCHO_MAX + 0.005f;

struct Control {
    float q = 1.0f;          // la calidad: fraccion de fibras que se dibujan
    float msMedio = 0.0f;    // el cuadro medio, en ms
    float qRef = -1.0f;      // la calidad y el cuadro cuando empezo a bajar
    float msRef = 0.0f;
    float pausa = 0.0f;      // segundos sin volver a bajar (el pasto no era el culpable)

    // Un cuadro mas: `dt` en segundos, `fpsObjetivo` el que no se quiere bajar.
    void cuadro(float dt, float fpsObjetivo) {
        if (dt <= 0.0f || dt > 0.25f) return;            // tirones de carga: no cuentan
        const float ms = dt * 1000.0f;
        msMedio = msMedio <= 0.0f ? ms : msMedio + 0.08f * (ms - msMedio);
        const float objetivo = 1000.0f / (std::max)(fpsObjetivo, 10.0f);
        const float r = msMedio / objetivo;              // > 1: va lento
        if (pausa > 0.0f) pausa -= dt;
        if (r > 1.05f && pausa <= 0.0f) {
            if (qRef < 0.0f) { qRef = q; msRef = msMedio; }
            q *= 1.0f - 0.03f * (std::min)(1.0f, (r - 1.0f) * 3.0f);
            if (q <= qRef * 0.5f || q <= Q_MIN) {
                if (msMedio > msRef * 0.92f) { q = qRef; pausa = 10.0f; }   // no sirvio: no era el pasto
                qRef = -1.0f;
            }
        } else {
            qRef = -1.0f;
            if (r < 0.85f) q *= 1.0f + 0.01f * (std::min)(1.0f, (0.85f - r) * 6.0f);
        }
        q = (std::max)(Q_MIN, (std::min)(1.0f, q));
    }

    // Cuantas fibras dibuja un tramo de `n` (al menos `minimo`).
    int fibras(int n, int minimo = 8) const {
        const int k = (int)std::lround((float)n * q);
        return (std::max)((std::min)(n, minimo), (std::min)(n, k));
    }
    // Cuanto se ensanchan sus fibras para cubrir lo mismo.
    float ancho(int n, int dibujadas) const {
        if (dibujadas <= 0 || dibujadas >= n) return 1.0f;
        return (std::min)(ANCHO_MAX, (float)n / (float)dibujadas);
    }
};

// ⭐ EL PASTO NO APARECE DE GOLPE: cuando un chunk recibe su cesped por primera
// vez, las fibras crecen desde el suelo en CRECER_S segundos (curva suave).
constexpr float CRECER_S = 0.6f;
inline float crecimiento(float segundosDesdeQueAparecio) {
    float t = segundosDesdeQueAparecio / CRECER_S;
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace CalidadAdaptativa
