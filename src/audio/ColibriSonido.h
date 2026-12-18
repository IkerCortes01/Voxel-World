#pragma once
// ============================================================================
// ⭐ LOS SONIDOS DE LOS COLIBRIES: ZUMBIDO DE ALAS Y LLAMADAS, SINTETIZADOS
// ============================================================================
// PEDIDO (2026-12-17): "DALE ANIMACIONES Y SONIDOS A LOS COLIBRIS". Y del
// encargo: zumbido de alas por especie, espacial, cuyo tono depende de la
// frecuencia de aleteo y del estado; chips de contacto, parloteo agresivo en
// persecucion y llamadas de alarma, SINTETIZADOS (nada de grabaciones de
// terceros); un maximo de voces, distancia de audicion corta, sin clics y
// respetando el volumen general.
//
// Sin Windows ni OpenGL: lo usan el mezclador (AudioMixer.h, hilo de audio),
// la tabla de especies (fauna/Colibri.h, solo el struct de datos) y los tests.
//
// DE DONDE SALE EL TIMBRE
//   Zumbido. MEDIDO (Hightower et al. 2021, eLife 10:e63107, colibri de Anna
//   cerniendo): la fundamental del zumbido ES la frecuencia de aleteo; el
//   1.er y el 2.o armonico tienen casi la misma amplitud (el ala da
//   sustentacion en la bajada Y en la subida: dos pulsos de presion por
//   ciclo) y los siguientes caen, medidos hasta el 10.o. Aqui: tabla de onda
//   con 10 armonicos, a1 = a2 = 1 y a(k) = caida^(k-2) desde el 3.o, mas un
//   soplo de ruido modulado por el golpe (ESTIMADO).
//   Llamadas. Descritas (Xeno-canto / Macaulay / Audubon / Birds of the World
//   como REFERENCIA, sin descargar nada): notas cortas, de banda ancha y
//   descendentes (los chips del garganta rubi: de los mas GRAVES del grupo,
//   con muchos armonicos; earbirding.com comparando espectrogramas), el
//   parloteo seco "chi-dit" tipo reyezuelo del pico ancho (Audubon), y el
//   zumbido aspero "dzzzir" del berilo (birda / Xeno-canto: "buzzy calls").
//   Las cifras exactas de cada especie (Hz, ms, notas/s) son ESTIMADO a
//   partir de esas descripciones: ver la tabla de cada especie.
//
// COSTE (MEDIDO en tests/test_colibri_sonido.cpp, ver el informe): el
// zumbido es una lectura de tabla interpolada + ruido por muestra y voz; las
// llamadas se sintetizan UNA vez por especie y tipo (en el hilo del juego) y
// luego solo se copian.
// ============================================================================

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

namespace Audio {

// ----------------------------------------------------------------------------
// EL TIMBRE DE UNA ESPECIE (una fila mas de la tabla de fauna/Colibri.h)
// ----------------------------------------------------------------------------
// Valores por defecto NEUTROS: una especie que no los rellena suena como un
// colibri generico (chips medios, zumbido estandar). Asi entra una especie
// nueva sin tocar el motor.
struct TimbreColibri {
    // --- zumbido de alas ---
    float zumbidoGanancia = 1.0f;     // volumen relativo del zumbido
    float caidaArmonicos  = 0.62f;    // a(k) = caida^(k-2) desde el 3.er armonico
    float ruido           = 0.18f;    // soplo del golpe (0..1)
    // Silbido extra del ala del MACHO (primarias estrechas): un parcial agudo
    // en el armonico `silbidoArmonico` de la frecuencia de aleteo, con
    // amplitud `silbidoMacho` (0 = nada).
    float silbidoMacho    = 0.0f;
    float silbidoArmonico = 0.0f;
    // --- chip de contacto (una nota) ---
    float chipHz      = 5200.0f;      // frecuencia al empezar la nota
    float chipFinHz   = 4200.0f;      // al terminar (descendente: "downslurred")
    float chipMs      = 30.0f;
    float chipArmonico = 0.35f;       // amplitud del 2.o armonico (banda ancha)
    float chipZumbido  = 0.0f;        // 0..1: modulacion aspera ("dzzz"); 0 = limpio
    float chipZumbidoHz = 140.0f;     // pulsos por segundo de esa aspereza
    int   chipNotas   = 1;            // notas por llamada de contacto
    float chipPausaMs = 70.0f;        // entre notas
    float chipsPorMinuto = 2.0f;      // de contacto, posado (de dia)
    // --- parloteo agresivo (persecucion) ---
    float parloteoNotasS = 14.0f;     // notas por segundo
    float parloteoMs     = 700.0f;    // largo de la rafaga
    float parloteoHz     = 5800.0f;   // centro de cada nota
    float parloteoVariacion = 0.12f;  // +-fraccion de tono entre notas
    // --- alarma (huida) ---
    float alarmaHz  = 7200.0f;        // nota fina y alta
    float alarmaFinHz = 6600.0f;
    float alarmaMs  = 120.0f;
    int   alarmaNotas = 2;
    // --- cortejo del macho ---
    float cortejoHz = 0.0f;           // nota vocal del despliegue (0 = no canta)
    float cortejoFinHz = 0.0f;
    float cortejoMs = 0.0f;
    float cortejoAlas = 0.0f;         // 0..1: zumbido-silbido de alas en cada picado
};

// Tipos de sonido de las llamadas (los eventos que emite la animacion).
enum class Llamada : uint8_t { NINGUNA = 0, CHIP, PARLOTEO, ALARMA, CORTEJO, N };

// ----------------------------------------------------------------------------
// AZAR DETERMINISTA (la misma semilla da el mismo sonido)
// ----------------------------------------------------------------------------
struct AzarAudio {
    uint32_t s = 0x9E3779B9u;
    explicit AzarAudio(uint32_t semilla = 1u) : s(semilla ? semilla : 1u) {}
    uint32_t sig() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float u01() { return (float)(sig() & 0xFFFFFF) / (float)0x1000000; }
    float pm1() { return u01() * 2.0f - 1.0f; }
};

constexpr float PI_AUDIO = 3.14159265358979f;

// ----------------------------------------------------------------------------
// SINTESIS DE LAS LLAMADAS (una vez; en float -1..1)
// ----------------------------------------------------------------------------
// Una nota: barrido de f0 a f1 (fase integrada: sin saltos), 2.o armonico,
// aspereza opcional (AM por un tren de pulsos con ruido) y envolvente con
// ataque de 2 ms y caida suave: empieza y acaba en CERO (sin clics).
inline void sintetizarNota(std::vector<float>& out, int sr, float inicioS, float durS,
                           float f0, float f1, float armonico2, float zumbido, float zumbidoHz,
                           float amp, AzarAudio& az) {
    const int n0 = (int)(inicioS * sr), n = (std::max)(2, (int)(durS * sr));
    if ((int)out.size() < n0 + n) out.resize((size_t)(n0 + n), 0.0f);
    double fase = 0.0, faseZ = az.u01();
    const int ataque = (std::max)(1, (int)(0.002f * sr));
    for (int i = 0; i < n; ++i) {
        const float t = (float)i / (float)(n - 1);
        // barrido exponencial (oido logaritmico)
        const float f = f0 * std::pow(f1 / f0, t);
        fase += (double)f / sr;
        const float ph = (float)(fase - std::floor(fase)) * 2.0f * PI_AUDIO;
        float s = std::sin(ph) + armonico2 * std::sin(2.0f * ph);
        if (zumbido > 0.0f) {
            faseZ += (double)zumbidoHz / sr;
            const float pz = (float)(faseZ - std::floor(faseZ));
            // pulso estrecho + ruido: el "dzzz" aspero
            const float pulso = pz < 0.35f ? 1.0f : 0.15f;
            s *= (1.0f - zumbido) + zumbido * pulso * (0.75f + 0.25f * az.pm1());
        }
        float env = i < ataque ? (float)i / ataque : 1.0f;
        // caida en coseno alzado en el ultimo 35 %: llega a 0 en la ultima muestra
        if (t > 0.65f) env *= 0.5f + 0.5f * std::cos(PI_AUDIO * (t - 0.65f) / 0.35f);
        env *= (1.0f - t * 0.35f);
        out[(size_t)(n0 + i)] += amp * env * s / (1.0f + armonico2);
    }
}

// La llamada completa de un tipo y una especie. Determinista: semilla fija.
inline std::vector<float> sintetizarLlamada(const TimbreColibri& T, Llamada tipo, int sr, uint32_t semilla) {
    std::vector<float> out;
    AzarAudio az(semilla * 2654435761u + (uint32_t)tipo * 97u + 1u);
    switch (tipo) {
    case Llamada::CHIP: {
        const int n = (std::max)(1, T.chipNotas);
        for (int k = 0; k < n; ++k) {
            const float j = 1.0f + 0.04f * az.pm1();
            sintetizarNota(out, sr, k * (T.chipMs + T.chipPausaMs) * 0.001f, T.chipMs * 0.001f,
                           T.chipHz * j, T.chipFinHz * j, T.chipArmonico, T.chipZumbido, T.chipZumbidoHz, 0.8f, az);
        }
        break;
    }
    case Llamada::PARLOTEO: {
        const float paso = 1.0f / (std::max)(1.0f, T.parloteoNotasS);
        const int n = (std::max)(2, (int)(T.parloteoMs * 0.001f / paso));
        for (int k = 0; k < n; ++k) {
            const float f = T.parloteoHz * (1.0f + T.parloteoVariacion * az.pm1());
            const float dur = (std::min)(paso * 0.7f, 0.035f) * (0.8f + 0.4f * az.u01());
            // cada nota sube y baja un poco ("chi-dit"): barrido alterno
            const float f1 = (k & 1) ? f * 0.85f : f * 1.08f;
            sintetizarNota(out, sr, k * paso + 0.004f * az.u01(), dur, f, f1, T.chipArmonico,
                           T.chipZumbido, T.chipZumbidoHz, 0.75f, az);
        }
        break;
    }
    case Llamada::ALARMA: {
        const int n = (std::max)(1, T.alarmaNotas);
        for (int k = 0; k < n; ++k)
            sintetizarNota(out, sr, k * (T.alarmaMs + 60.0f) * 0.001f, T.alarmaMs * 0.001f,
                           T.alarmaHz, T.alarmaFinHz, 0.1f, T.chipZumbido * 0.5f, T.chipZumbidoHz, 0.6f, az);
        break;
    }
    case Llamada::CORTEJO: {
        float t0 = 0.0f;
        if (T.cortejoHz > 0.0f && T.cortejoMs > 0.0f) {
            sintetizarNota(out, sr, 0.0f, T.cortejoMs * 0.001f, T.cortejoHz, T.cortejoFinHz > 0 ? T.cortejoFinHz : T.cortejoHz,
                           0.25f, 0.25f, 60.0f, 0.7f, az);
            t0 = T.cortejoMs * 0.001f * 0.3f;
        }
        if (T.cortejoAlas > 0.0f) {
            // El silbido de alas del picado: ruido de banda alta que sube y
            // baja con el paso por el fondo de la U (~0,5 s).
            const int n0 = (int)(t0 * sr), n = (int)(0.55f * sr);
            if ((int)out.size() < n0 + n) out.resize((size_t)(n0 + n), 0.0f);
            float lp = 0.0f;
            double fase = 0.0;
            for (int i = 0; i < n; ++i) {
                const float t = (float)i / (float)(n - 1);
                const float env = std::sin(PI_AUDIO * t) * std::sin(PI_AUDIO * t);
                const float w = az.pm1();
                lp += (w - lp) * 0.12f;
                const float hp = w - lp;              // paso alto: el soplo agudo del ala
                fase += (double)(2400.0f + 1400.0f * std::sin(PI_AUDIO * t)) / sr;
                const float tono = std::sin((float)(fase - std::floor(fase)) * 2.0f * PI_AUDIO);
                out[(size_t)(n0 + i)] += T.cortejoAlas * env * (0.35f * hp + 0.25f * tono);
            }
        }
        break;
    }
    default: break;
    }
    // Normaliza al pico 0,9 (todas las especies al mismo nivel nominal).
    float pico = 0.0f;
    for (float s : out) pico = (std::max)(pico, std::fabs(s));
    if (pico > 1e-6f) for (float& s : out) s *= 0.9f / pico;
    return out;
}

// ----------------------------------------------------------------------------
// LA TABLA DE ONDA DEL ZUMBIDO (un ciclo de aleteo)
// ----------------------------------------------------------------------------
constexpr int ONDA_N = 1024;
inline void construirOnda(const TimbreColibri& T, bool macho, float* onda) {
    float a[16] = {};
    a[0] = 1.0f; a[1] = 1.0f;                                  // H1 = H2 (MEDIDO, Hightower 2021)
    for (int k = 2; k < 10; ++k) a[k] = std::pow(T.caidaArmonicos, (float)(k - 1));
    float pico = 0.0f;
    for (int i = 0; i < ONDA_N; ++i) {
        const float x = 2.0f * PI_AUDIO * (float)i / ONDA_N;
        float s = 0.0f;
        for (int k = 0; k < 10; ++k) s += a[k] * std::sin((float)(k + 1) * x + 0.7f * (float)k);
        if (macho && T.silbidoMacho > 0.0f && T.silbidoArmonico >= 1.0f) {
            const float h = std::floor(T.silbidoArmonico);
            s += T.silbidoMacho * std::sin(h * x) * (0.6f + 0.4f * std::sin(2.0f * x));
        }
        onda[i] = s;
        pico = (std::max)(pico, std::fabs(s));
    }
    for (int i = 0; i < ONDA_N; ++i) onda[i] /= (pico > 0 ? pico : 1.0f);
}

// ----------------------------------------------------------------------------
// LO QUE EL JUEGO PIDE CADA CUADRO
// ----------------------------------------------------------------------------
struct ObjetivoZumbido {
    uint32_t ave = 0;      // identidad estable del ave (0 = libre)
    int   timbre = 0;      // indice del timbre (especie*2 + macho)
    float hz = 50.0f;      // frecuencia de aleteo YA con Doppler
    float gananciaL = 0.0f, gananciaR = 0.0f;
};

// ----------------------------------------------------------------------------
// LA CAPA DE LOS COLIBRIES EN EL MEZCLADOR (estereo)
// ----------------------------------------------------------------------------
// Hilo del juego: registrarTimbre (una vez por especie/sexo), fijarZumbidos
// (cada cuadro), llamar (eventos). Hilo de audio: llenar. Un mutex propio
// corto protege el intercambio; el juego nunca espera al audio mas que eso.
// Sin clics: la ganancia y el tono de cada voz se suavizan POR MUESTRA (ms);
// una voz que se queda sin ave cae a cero antes de reutilizarse; una
// llamada robada se apaga en 5 ms.
class CapaColibries {
public:
    static constexpr int MAX_ZUMBIDOS = 4;    // voces de zumbido simultaneas
    static constexpr int MAX_LLAMADAS = 4;    // voces de llamada simultaneas
    static constexpr int MAX_TIMBRES  = 32;

    struct Zumbido {
        uint32_t ave = 0;
        int timbre = -1;
        double fase = 0.0;
        float hz = 50.0f, hzObj = 50.0f;
        float gL = 0.0f, gR = 0.0f, gLObj = 0.0f, gRObj = 0.0f;
        float lp = 0.0f;
        uint32_t ruido = 12345u;
    };
    struct VozLlamada {
        const std::vector<float>* buf = nullptr;
        double pos = 0.0;
        float paso = 1.0f, gL = 0.0f, gR = 0.0f;
        bool activa = false;
        uint64_t orden = 0;
    };

    explicit CapaColibries(int sampleRate = 22050) : sr_(sampleRate) {}

    int sampleRate() const { return sr_; }

    // Registra (o reutiliza) el timbre de una especie/sexo. Devuelve su indice.
    int registrarTimbre(int clave, const TimbreColibri& T, bool macho) {
        for (int i = 0; i < nTimbres_; ++i) if (claves_[i] == clave) return i;
        if (nTimbres_ >= MAX_TIMBRES) return 0;
        const int i = nTimbres_;
        construirOnda(T, macho, ondas_[(size_t)i].data());
        timbres_[(size_t)i] = T;
        ruidos_[(size_t)i] = T.ruido;
        ganancias_[(size_t)i] = T.zumbidoGanancia;
        for (int k = 1; k < (int)Llamada::N; ++k)
            llamadas_[(size_t)i][(size_t)k] = sintetizarLlamada(T, (Llamada)k, sr_, (uint32_t)clave + 7u);
        claves_[i] = clave;
        {
            std::lock_guard<SpinMutex> g(m_);
            nTimbres_ = i + 1;     // publicado despues de construir: el audio no ve medio timbre
        }
        return i;
    }
    int timbres() const { return nTimbres_; }
    const std::vector<float>& bufferLlamada(int timbre, Llamada t) const { return llamadas_[(size_t)timbre][(size_t)t]; }

    // Hilo del juego, cada cuadro: las voces que deben sonar (como mucho
    // MAX_ZUMBIDOS; el juego ya eligio las mas cercanas). Un ave que ya tenia
    // voz la conserva (sin saltos de fase); las que sobran caen a cero.
    void fijarZumbidos(const ObjetivoZumbido* obj, int n) {
        std::lock_guard<SpinMutex> g(m_);
        n = (std::min)(n, MAX_ZUMBIDOS);
        bool usada[MAX_ZUMBIDOS] = {};
        bool servido[MAX_ZUMBIDOS] = {};
        // 1) las aves que ya sonaban
        for (int k = 0; k < n; ++k)
            for (int v = 0; v < MAX_ZUMBIDOS; ++v)
                if (!usada[v] && z_[v].ave != 0 && z_[v].ave == obj[k].ave && z_[v].timbre == obj[k].timbre) {
                    aplicar(z_[v], obj[k]); usada[v] = true; servido[k] = true; break;
                }
        // 2) las nuevas, en voces ya calladas
        for (int k = 0; k < n; ++k) {
            if (servido[k]) continue;
            for (int v = 0; v < MAX_ZUMBIDOS; ++v) {
                if (usada[v]) continue;
                if (z_[v].ave != 0 && (z_[v].gL + z_[v].gR) > 1e-4f) continue;   // aun sonando: no se roba
                z_[v].ave = obj[k].ave; z_[v].timbre = obj[k].timbre;
                z_[v].hz = obj[k].hz; z_[v].gL = z_[v].gR = 0.0f;   // entra desde cero
                z_[v].fase = 0.0; z_[v].ruido = 0x9E37u + obj[k].ave * 2654435761u;
                aplicar(z_[v], obj[k]); usada[v] = true; servido[k] = true; break;
            }
        }
        // 3) las demas, a cero (y se liberan solas al llegar)
        for (int v = 0; v < MAX_ZUMBIDOS; ++v) if (!usada[v]) { z_[v].gLObj = 0.0f; z_[v].gRObj = 0.0f; }
    }

    // Una llamada (hilo del juego). gL/gR ya con distancia y paneo. Devuelve
    // false si se descarta (todas las voces ocupadas con algo mas fuerte).
    bool llamar(int timbre, Llamada tipo, float gL, float gR, float tono = 1.0f) {
        if (timbre < 0 || timbre >= nTimbres_ || tipo == Llamada::NINGUNA) return false;
        const std::vector<float>& b = llamadas_[(size_t)timbre][(size_t)tipo];
        if (b.empty()) return false;
        std::lock_guard<SpinMutex> g(m_);
        int slot = -1;
        for (int v = 0; v < MAX_LLAMADAS; ++v) if (!l_[v].activa) { slot = v; break; }
        if (slot < 0) {
            // Roba la mas floja, solo si la nueva suena mas.
            float min = 1e9f;
            for (int v = 0; v < MAX_LLAMADAS; ++v) { const float s = l_[v].gL + l_[v].gR; if (s < min) { min = s; slot = v; } }
            if (min >= gL + gR) return false;
            apagar(l_[slot]);
        }
        VozLlamada& v = l_[slot];
        v.buf = &b; v.pos = 0.0; v.paso = tono > 0.01f ? tono : 1.0f; v.gL = gL; v.gR = gR;
        v.activa = true; v.orden = ++orden_;
        return true;
    }

    int zumbidosSonando() const {
        int c = 0;
        for (int v = 0; v < MAX_ZUMBIDOS; ++v) if (z_[v].ave != 0 && (z_[v].gL + z_[v].gR + z_[v].gLObj + z_[v].gRObj) > 1e-4f) ++c;
        return c;
    }
    int llamadasSonando() const { int c = 0; for (int v = 0; v < MAX_LLAMADAS; ++v) c += l_[v].activa ? 1 : 0; return c; }

    // Hilo de audio: SUMA en L y R (n muestras).
    void llenar(float* L, float* R, int n) {
        std::lock_guard<SpinMutex> g(m_);
        // suavizado por muestra: ~15 ms la ganancia, ~40 ms el tono
        const float kg = 1.0f - std::exp(-1.0f / (0.015f * sr_));
        const float kf = 1.0f - std::exp(-1.0f / (0.040f * sr_));
        for (int v = 0; v < MAX_ZUMBIDOS; ++v) {
            Zumbido& z = z_[v];
            if (z.ave == 0 || z.timbre < 0 || z.timbre >= nTimbres_) continue;
            if (z.gL + z.gR + z.gLObj + z.gRObj < 1e-5f) { z.ave = 0; z.gL = z.gR = 0.0f; continue; }   // libre
            const float* onda = ondas_[(size_t)z.timbre].data();
            const float ruido = ruidos_[(size_t)z.timbre], gan = ganancias_[(size_t)z.timbre];
            for (int i = 0; i < n; ++i) {
                z.hz += (z.hzObj - z.hz) * kf;
                z.gL += (z.gLObj - z.gL) * kg;
                z.gR += (z.gRObj - z.gR) * kg;
                z.fase += (double)z.hz / sr_;
                if (z.fase >= 1.0) z.fase -= 1.0;
                const float p = (float)z.fase * ONDA_N;
                const int i0 = (int)p;
                const float fr = p - (float)i0;
                const float a = onda[i0 & (ONDA_N - 1)], b = onda[(i0 + 1) & (ONDA_N - 1)];
                float s = a + (b - a) * fr;
                // soplo: ruido filtrado, con dos pulsos por ciclo (bajada y subida)
                z.ruido ^= z.ruido << 13; z.ruido ^= z.ruido >> 17; z.ruido ^= z.ruido << 5;
                const float w = (float)(z.ruido & 0xFFFF) / 32768.0f - 1.0f;
                z.lp += (w - z.lp) * 0.35f;
                const float golpe = std::fabs(onda[(i0 * 2) & (ONDA_N - 1)]);
                s = s * (1.0f - ruido) + ruido * z.lp * (0.4f + golpe);
                s *= gan;
                L[i] += s * z.gL;
                R[i] += s * z.gR;
            }
        }
        for (int v = 0; v < MAX_LLAMADAS; ++v) {
            VozLlamada& c = l_[v];
            if (!c.activa || !c.buf) continue;
            const std::vector<float>& b = *c.buf;
            const size_t nb = b.size();
            for (int i = 0; i < n; ++i) {
                const size_t k = (size_t)c.pos;
                if (k + 1 >= nb) { c.activa = false; break; }
                const float fr = (float)(c.pos - (double)k);
                const float s = b[k] + (b[k + 1] - b[k]) * fr;
                L[i] += s * c.gL; R[i] += s * c.gR;
                c.pos += c.paso;
            }
        }
        // colas de las llamadas robadas (5 ms de caida)
        for (int i = 0; i < n && colaN_ > 0; ++i) { L[i] += colaL_[colaI_]; R[i] += colaR_[colaI_]; ++colaI_; --colaN_; }
    }

private:
    // Cerrojo minimo (sin depender de <mutex> en las pruebas ni de Windows).
    struct SpinMutex {
        std::atomic_flag f = ATOMIC_FLAG_INIT;
        void lock() { while (f.test_and_set(std::memory_order_acquire)) {} }
        void unlock() { f.clear(std::memory_order_release); }
    };
    static void aplicar(Zumbido& z, const ObjetivoZumbido& o) { z.hzObj = o.hz; z.gLObj = o.gananciaL; z.gRObj = o.gananciaR; }
    void apagar(VozLlamada& c) {
        // copia los proximos 5 ms con rampa a cero en la cola de salida
        const int n = (std::min)((int)(0.005f * sr_), (int)COLA);
        colaN_ = n; colaI_ = 0;
        for (int i = 0; i < n; ++i) {
            const size_t k = (size_t)(c.pos + (double)i * c.paso);
            const float s = (c.buf && k < c.buf->size()) ? (*c.buf)[k] : 0.0f;
            const float r = 1.0f - (float)(i + 1) / (float)n;
            colaL_[i] = s * c.gL * r; colaR_[i] = s * c.gR * r;
        }
        c.activa = false;
    }

    int sr_;
    SpinMutex m_;
    int nTimbres_ = 0;
    int claves_[MAX_TIMBRES] = {};
    std::array<std::array<float, ONDA_N>, MAX_TIMBRES> ondas_{};
    std::array<TimbreColibri, MAX_TIMBRES> timbres_{};
    std::array<float, MAX_TIMBRES> ruidos_{}, ganancias_{};
    std::array<std::array<std::vector<float>, (size_t)Llamada::N>, MAX_TIMBRES> llamadas_{};
    Zumbido z_[MAX_ZUMBIDOS];
    VozLlamada l_[MAX_LLAMADAS];
    uint64_t orden_ = 0;
    static constexpr int COLA = 256;
    float colaL_[COLA] = {}, colaR_[COLA] = {};
    int colaN_ = 0, colaI_ = 0;
};

// ----------------------------------------------------------------------------
// DISTANCIA Y PANEO (puros: los usa el juego y los tests)
// ----------------------------------------------------------------------------
// Ganancia por distancia (bloques): plena hasta `ref`, cae como 1/d y se
// funde a cero con suavidad en `max` (sin corte audible al cruzar el borde).
inline float atenuacion(float d, float ref, float max) {
    if (d >= max) return 0.0f;
    const float inv = d <= ref ? 1.0f : ref / d;
    const float t = d <= ref ? 0.0f : (d - ref) / (max - ref);
    const float borde = 1.0f - t * t * (3.0f - 2.0f * t);
    return inv * borde;
}
// Paneo de potencia constante. lado: -1 izquierda .. +1 derecha.
inline void paneo(float lado, float g, float& gL, float& gR) {
    lado = (std::max)(-1.0f, (std::min)(1.0f, lado));
    const float a = (lado + 1.0f) * 0.25f * PI_AUDIO;
    gL = g * std::cos(a); gR = g * std::sin(a);
}
// Doppler leve: vr = velocidad de acercamiento (m/s, > 0 se acerca).
inline float doppler(float vrMs) {
    const float c = 343.0f;
    vrMs = (std::max)(-60.0f, (std::min)(60.0f, vrMs));
    return c / (c - vrMs);
}

// Escribe un WAV estereo 16 bits (para escuchar las pruebas).
inline bool escribirWav(const char* ruta, const std::vector<float>& L, const std::vector<float>& R, int sr) {
    std::FILE* f = std::fopen(ruta, "wb");
    if (!f) return false;
    const uint32_t n = (uint32_t)(std::min)(L.size(), R.size());
    const uint32_t datos = n * 4u, total = 36u + datos;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(total); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)sr); u32((uint32_t)sr * 4u); u16(4); u16(16);
    std::fwrite("data", 1, 4, f); u32(datos);
    for (uint32_t i = 0; i < n; ++i) {
        const int16_t a = (int16_t)(std::max)(-32767.0f, (std::min)(32767.0f, L[i] * 32767.0f));
        const int16_t b = (int16_t)(std::max)(-32767.0f, (std::min)(32767.0f, R[i] * 32767.0f));
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
    return true;
}

} // namespace Audio
