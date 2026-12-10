#pragma once
// ============================================================================
// EL SONIDO DEL AGUA
// ============================================================================
// PEDIDO: "anade sonidos del agua en movimiento, corriente, olas etc".
//
// Como el viento y la lluvia: no es un archivo en bucle, se SINTETIZA muestra a
// muestra en el hilo de audio. El juego solo dice dos cosas, de 0 a 1:
//
//   CORRIENTE  cuanta agua se MUEVE cerca (un rio, una cascada, un deposito
//              vaciandose). Suena a agua que corre: ruido por una banda media
//              (~700 a 2.600 Hz) que burbujea -- la banda se mueve sola, a
//              saltos pequenos y rapidos -- con un fondo grave para el caudal
//              grande. Mas corriente = mas volumen y mas grave.
//   OLAS       cuanta agua ABIERTA y quieta hay cerca (un lago, el mar). Es el
//              vaiven: ruido grave y suave que sube y baja despacio, con dos
//              periodos desacompasados (7 y 11 s) para que no se repita, y la
//              rompiente -- un "shhh" mas agudo -- justo al subir cada ola.
//
// Las dos intensidades se suavizan aqui, asi que el juego puede cambiarlas de
// golpe sin que se oiga un corte.
//
// Sin dependencias: se prueba en los tests sin abrir el audio.
// ============================================================================

#include <cmath>
#include <cstdint>

namespace Audio {

struct GeneradorAgua {
    uint32_t azar = 0x9E3779B9u;
    float corriente = 0.0f, olas = 0.0f;        // las suavizadas
    double fase = 0.0;
    // la corriente
    float cb1 = 0.0f, cb2 = 0.0f;               // pasa-banda del chorro
    float gb1 = 0.0f, gb2 = 0.0f;               // pasa-banda del burbujeo
    float centro = 1200.0f, destino = 1200.0f;  // por donde anda el burbujeo
    float grave = 0.0f;
    int hastaSalto = 0;
    // las olas
    float marron = 0.0f, rb1 = 0.0f, rb2 = 0.0f;

    float blanco() {
        azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
        return (float)(azar & 0xFFFFFFu) / 8388607.5f - 1.0f;
    }
    static float banda(float x, float f, float q, float& lp, float& bp) {
        const float hp = x - lp - q * bp;
        bp += f * hp;
        lp += f * bp;
        return bp;
    }

    // Suma `n` muestras a `salida` (escala de int16).
    void llenar(float* salida, int n, int frecuencia, float objCorriente, float objOlas) {
        auto recorta = [](float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); };
        objCorriente = recorta(objCorriente);
        objOlas = recorta(objOlas);
        const float dt = 1.0f / (float)frecuencia;
        const float suaviza = 1.0f - std::exp(-dt / 0.6f);
        for (int i = 0; i < n; ++i) {
            corriente += (objCorriente - corriente) * suaviza;
            olas += (objOlas - olas) * suaviza;
            fase += dt;
            if (corriente < 1e-4f && olas < 1e-4f) continue;
            const float w = blanco();
            float v = 0.0f;

            if (corriente >= 1e-4f) {
                // El burbujeo: cada pocos milisegundos la banda salta a otra nota.
                if (--hastaSalto <= 0) {
                    destino = 700.0f + 1900.0f * (0.5f + 0.5f * blanco());
                    hastaSalto = (int)((0.012f + 0.045f * (0.5f + 0.5f * blanco())) * (float)frecuencia);
                }
                centro += (destino - centro) * (dt * 90.0f);
                const float fg = 2.0f * std::sin(3.14159265f * centro * dt);
                const float burbuja = banda(w, fg, 0.22f, gb1, gb2);
                // El chorro: una banda ancha y fija, mas grave cuanto mas caudal.
                const float fc = 2.0f * std::sin(3.14159265f * (1500.0f - 600.0f * corriente) * dt);
                const float chorro = banda(w, fc, 1.1f, cb1, cb2);
                grave = grave * 0.995f + w * 0.035f;
                v += (chorro * 900.0f + burbuja * 420.0f + grave * 2600.0f * corriente) * corriente;
            }
            if (olas >= 1e-4f) {
                // El vaiven: dos ritmos lentos que no coinciden.
                const float a = 0.5f + 0.5f * (float)std::sin(fase * 2.0 * 3.14159265 / 7.0);
                const float b = 0.5f + 0.5f * (float)std::sin(fase * 2.0 * 3.14159265 / 11.0 + 1.9);
                const float vaiven = 0.25f + 0.75f * a * (0.55f + 0.45f * b);
                marron = marron * 0.996f + w * 0.04f;
                // La rompiente: solo en lo alto de la ola.
                const float cresta = vaiven > 0.62f ? (vaiven - 0.62f) / 0.38f : 0.0f;
                const float fr = 2.0f * std::sin(3.14159265f * 2200.0f * dt);
                const float rompe = banda(w, fr, 1.4f, rb1, rb2);
                v += (marron * 3600.0f * vaiven + rompe * 520.0f * cresta * cresta) * olas;
            }
            salida[i] += v;
        }
    }
};

} // namespace Audio
