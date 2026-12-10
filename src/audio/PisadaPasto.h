#pragma once
// ============================================================================
// ⭐⭐ LA PISADA EN EL PASTO, CON FISICA (sintesis, sin archivos)
// ============================================================================
// PEDIDO (2026-12-06): "has que el sonido de este pasto al ser pisado sea super
// realista y fisicamente correcto".
//
// Antes la pisada de pasto era una mezcla de capas de ruido iguales para todo
// el pasto. Ahora se SIMULA lo que pasa bajo el pie, en este orden:
//
//   1. EL PIE BAJA sobre el colchon de hojas (a v = 0.4 + 1.2 x fuerza m/s).
//      Cada hoja empieza a sonar cuando la suela llega a SU altura: primero las
//      mas altas, despues las bajas. Por eso en el pasto alto la pisada dura
//      mas y en el corto es un golpe seco: no es un ajuste, sale del calculo
//      t = (H - h) / v.
//   2. CADA HOJA, AL DOBLARSE, ROZA Y SE ATORA (stick-slip): 1 a 3 chasquidos
//      de 1-3 ms. Cada chasquido excita un resonador de banda: la hoja delgada
//      suena aguda (hasta 5.5 kHz), la gruesa mas grave; la seca, mas aguda y
//      viva; la mojada, mas grave y apagada (el agua amortigua).
//   3. HOJA CONTRA HOJA: mientras el colchon se aplasta, un roce continuo que
//      crece con la compresion y se para al tocar el suelo.
//   4. LAS QUE SE QUIEBRAN: con fuerza (correr, caer) o pasto seco, unos tallos
//      se doblan del todo y dan un "crac" de banda ancha.
//   5. EL TALON TOCA TIERRA a traves del colchon: un golpe sordo de 90-140 Hz.
//      Cuanto mas alto el pasto, mas amortiguado (el colchon frena el pie). Si
//      esta mojado, ademas chapotea un poco.
//   6. EL PIE SE LEVANTA y las hojas vuelven a su sitio: menos chasquidos, mas
//      suaves y algo mas agudos (la hoja vuelve sola, sin el peso).
//   7. LA PIERNA PASA ENTRE LAS HOJAS: en el pasto semi largo y muy largo, un
//      barrido de 150-300 ms (la espinilla abriendose paso).
//
// Todo depende de una semilla: dos pisadas nunca suenan igual, y la misma
// semilla da siempre la misma pisada (tests/test_pisada_pasto.cpp).
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace Audio {
namespace PisadaPasto {

struct Entrada {
    float fuerza  = 0.6f;   // 0.3 agachado, 0.6 andando, 0.85 corriendo, 1 caida
    float alto    = 1.0f;   // la zona de alto del pasto (Cesped::altoZona): 0.4 .. 1.85
    float humedad = 0.0f;   // 0 seco .. 1 mojado
    float seco    = 0.15f;  // fraccion de hojas secas (mas quebradizas)
};

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t x) : s(x * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; }
    uint32_t n() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float u() { return (float)(n() >> 8) / 16777216.0f; }
    float r(float a, float b) { return a + (b - a) * u(); }
    float ruido() { return u() * 2.0f - 1.0f; }
};

// Resonador de banda (RBJ, ganancia de pico constante).
struct Banda {
    float b0 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    Banda(float hz, float q, float sr) {
        const float w = 2.0f * 3.14159265f * (std::min)(hz, sr * 0.45f) / sr;
        const float al = std::sin(w) / (2.0f * q), a0 = 1.0f + al;
        b0 = al / a0; b2 = -al / a0; a1 = -2.0f * std::cos(w) / a0; a2 = (1.0f - al) / a0;
    }
    float operator()(float x) {
        const float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

// Devuelve la pisada en float, pico normalizado a `pico`.
inline std::vector<float> generar(const Entrada& e, uint32_t semilla, int sr = 22050, float pico = 0.8f) {
    Rng g(semilla);
    const float fuerza = (std::max)(0.05f, (std::min)(1.0f, e.fuerza));
    const float hum = (std::max)(0.0f, (std::min)(1.0f, e.humedad));
    const float H = 0.44f * (std::max)(0.2f, e.alto);          // alto medio del colchon (m)
    const float v = 0.4f + 1.2f * fuerza;                      // bajada del pie (m/s)
    const float tComp = (std::max)(0.015f, (std::min)(0.22f, H * 0.85f / v));   // hasta el suelo
    const float tApoyo = 0.10f + 0.12f * (1.0f - fuerza);      // pie apoyado
    const float tLevanta = tComp + tApoyo;
    const float barrido = e.alto > 1.0f ? (e.alto - 1.0f) : 0.0f;
    const float dur = tLevanta + 0.16f + 0.28f * (std::min)(1.0f, barrido);
    std::vector<float> s((size_t)(dur * sr) + 8, 0.0f);
    auto en = [&](float t) { return (int)(t * sr); };

    // Un chasquido de hoja: impulso por un resonador, que suena unos ms.
    auto chasquido = [&](float t, float hz, float q, float amp, float msCaida) {
        Banda b(hz, q, (float)sr);
        const int i0 = en(t), n = (int)(sr * msCaida * 0.006f) + 4;
        const float k = 1000.0f / (msCaida * (float)sr);
        for (int i = 0; i < n && i0 + i < (int)s.size(); ++i) {
            const float x = (i < 3 ? g.ruido() : g.ruido() * 0.15f) * std::exp(-(float)i * k);
            s[(size_t)(i0 + i)] += b(x) * amp;
        }
    };

    // 1-2. Las hojas, de la mas alta a la mas baja, con su stick-slip.
    const int nHojas = (int)(55.0f + 70.0f * (std::min)(1.6f, e.alto) * (0.6f + 0.5f * fuerza));
    for (int k = 0; k < nHojas; ++k) {
        const float h = H * g.r(0.35f, 1.25f);                  // la altura de esta hoja
        const float t = (std::max)(0.0f, (H * 1.25f - h) / v) * (tComp / (H * 0.9f / v));
        const bool seca = g.u() < e.seco;
        const float grosor = g.r(0.0f, 1.0f);                    // 0 delgada .. 1 gruesa
        float hz = 5500.0f - 3200.0f * grosor;
        if (seca) hz *= 1.25f;
        hz *= 1.0f - 0.35f * hum;
        const float q = (seca ? 7.0f : 4.0f) * (1.0f - 0.5f * hum);
        const float amp = (0.25f + 0.55f * grosor) * (0.45f + 0.75f * fuerza) * (1.0f - 0.5f * hum);
        const int slips = 1 + (int)(g.u() * (1.5f + 1.5f * fuerza));
        float ts = t;
        for (int j = 0; j < slips; ++j) {
            chasquido(ts, hz * g.r(0.9f, 1.1f), q, amp * (j == 0 ? 1.0f : 0.55f), g.r(1.0f, 3.0f));
            ts += g.r(0.001f, 0.004f);
        }
        // 4. Se quiebra: con fuerza o si esta seca.
        if (g.u() < (seca ? 0.35f : 0.04f) * fuerza * fuerza * 2.0f)
            chasquido(ts + g.r(0.0f, 0.01f), g.r(2500.0f, 4500.0f), 1.2f, amp * 1.6f, 1.2f);
        // 6. Al levantar el pie vuelve (el 40 %, mas suave y aguda).
        if (g.u() < 0.4f)
            chasquido(tLevanta + g.r(0.0f, 0.12f), hz * 1.12f, q, amp * 0.35f, g.r(1.0f, 2.5f));
    }

    // 3. Hoja contra hoja mientras se aplasta el colchon (y un poco al soltar).
    {
        Banda b(2600.0f * (1.0f - 0.3f * hum), 0.8f, (float)sr), b2(900.0f, 0.7f, (float)sr);
        const int i1 = en(tComp), i2 = en(tLevanta), i3 = en(tLevanta + 0.12f);
        for (int i = 0; i < (int)s.size() && i < i3; ++i) {
            float env;
            if (i < i1) env = (float)i / (float)(std::max)(1, i1);       // crece al apretar
            else if (i < i2) env = std::exp(-(float)(i - i1) / (sr * 0.012f)) * 0.6f;
            else env = 0.25f * (1.0f - (float)(i - i2) / (float)(std::max)(1, i3 - i2));
            const float x = g.ruido();
            s[(size_t)i] += (b(x) * 0.22f + b2(x) * 0.08f) * env * (0.4f + 0.6f * fuerza) * (0.5f + 0.4f * (std::min)(1.6f, e.alto));
        }
    }

    // 5. El talon en la tierra, amortiguado por el colchon.
    {
        const float amortigua = 1.0f / (1.0f + 1.2f * H / 0.44f);
        const float f0 = g.r(90.0f, 140.0f), w = 2.0f * 3.14159265f * f0 / sr;
        float lp = 0.0f;
        const int i0 = en(tComp);
        for (int i = 0; i < en(0.09f) && i0 + i < (int)s.size(); ++i) {
            const float t = (float)i / sr;
            lp += 0.08f * (g.ruido() - lp);
            float x = (std::sin(w * i) * 0.9f + lp * 2.5f) * std::exp(-t / 0.022f);
            if (hum > 0.0f)   // chapoteo: burbujas graves moduladas
                x += hum * std::sin(2.0f * 3.14159265f * (260.0f + 180.0f * std::sin(t * 90.0f)) * t)
                         * std::exp(-t / 0.035f) * 0.35f;
            s[(size_t)(i0 + i)] += x * fuerza * amortigua * 0.9f;
        }
    }

    // 7. La pierna abriendose paso en el pasto alto.
    if (barrido > 0.0f) {
        Banda b(g.r(900.0f, 1700.0f), 0.9f, (float)sr);
        const float t0 = tLevanta * 0.6f, t1 = dur - 0.01f;
        for (int i = en(t0); i < en(t1) && i < (int)s.size(); ++i) {
            const float f = (float)(i - en(t0)) / (float)(std::max)(1, en(t1) - en(t0));
            const float env = std::sin(3.14159265f * f) * (0.7f + 0.3f * std::sin(f * 23.0f + semilla));
            s[(size_t)i] += b(g.ruido()) * env * 0.35f * (std::min)(1.0f, barrido) * (0.5f + 0.5f * fuerza);
        }
    }

    // Normalizar el pico y suavizar los bordes.
    float m = 1e-6f;
    for (float x : s) m = (std::max)(m, std::fabs(x));
    const float k = pico / m;
    const size_t fade = (size_t)(sr * 0.01f);
    for (size_t i = 0; i < s.size(); ++i) {
        float x = s[i] * k;
        if (i + fade > s.size()) x *= (float)(s.size() - i) / (float)fade;
        s[i] = x;
    }
    return s;
}

} // namespace PisadaPasto
} // namespace Audio
