#pragma once
// ============================================================================
// ⭐ EL COLIBRI EN EL MUNDO: GENERADOR, IA Y MALLAS
// ============================================================================
// PEDIDO (2026-12-05): "implementa el generador de colibri".
//
// Es la PRIMERA criatura que vuela: el pecari pisa suelo (gravedad, escalon,
// pendiente) y nada de eso sirve aqui. Este archivo es independiente del motor
// (no hace GL ni lee el mundo directamente): el mundo entra por IMundo y el
// dibujo lo hace main.cpp con las mallas que deja preparadas Mallas.
//
// DE DONDE SALE CADA NUMERO ("AI simulator", la misma regla de siempre: no se
// inventa comportamiento; lo que la literatura no da se marca):
//
//   21_COLIBRI_IA.json
//     * Estados y su coste metabolico (x tasa en percha, MEDIDO):
//         PERCHADO 1.0 · VUELO_ESTACIONARIO 10 · VUELO_DIRECCIONAL 7 ·
//         PERSECUCION 12 · TORPOR (profundo) 0.013
//     * Tres reservas 0..1 (azucar, grasa); el azucar pasa a grasa al 85 %.
//       El torpor profundo se dispara con la grasa bajo 0.35.
//     * Memoria de flores: 12 plazas, utilidad U = recarga*calidad/(1+coste).
//     * Revisita de una flor: 10-40 min de juego (1 dia = 24 min reales).
//     * Solitario y territorial: aparece SOLO, nunca en grupo, y NUNCA donde
//       no hay flores (regla dura). Ventaja del residente: 1.3.
//   20_COLIBRI_BIOLOGIA.json
//     * Diurno, bimodal (alba y atardecer), y menos del 25 % del dia volando:
//       sale solo del balance de energia, no de un horario.
//   AI simulator/ColibriModelo3D.h
//     * 1 bloque = 0.60 m (LADO_BLOQUE_M). Las mallas vienen en metros.
//     * Inclinacion del cuerpo por postura y aleteo visual a 12 Hz.
//
//   AUSENTE en los JSON: la velocidad de crucero. Se toma 6 m/s (ESTIMADO, a
//   la baja de lo citado para troquilidos en vuelo directo, 8-12 m/s): el
//   jugador lo sigue con la vista y no cruza el mapa en un parpadeo.
//
// COSTE. Como mucho MAX_VIVOS a la vez (pocos: son solitarios y territoriales),
// todos cerca del jugador. Logica O(n^2) con n <= 8 y un sondeo de flores
// acotado por cuadro. Nada se guarda: se re-derivan como el pecari.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "../BlockType.h"
#include "../BloqueCompuesto.h"

namespace Colibries {

constexpr float LADO_BLOQUE_M   = 0.60f;          // ColibriModelo3D.h
constexpr int   MAX_VIVOS       = 8;
constexpr float RADIO_VIDA      = 64.0f;          // bloques: mas lejos, se retira
constexpr float RADIO_BUSCA     = 40.0f;          // donde mira flores para aparecer
constexpr float VEL_CRUCERO     = 6.0f / LADO_BLOQUE_M;    // ESTIMADO, ver arriba
constexpr float VEL_HUIDA       = 9.0f / LADO_BLOQUE_M;
constexpr float SEG_DIA         = 24.0f * 60.0f;  // 1 dia de juego = 24 min
constexpr int   MEMORIA_FLORES  = 12;             // 21_COLIBRI_IA.json

// Coste por estado (x tasa en percha). 21_COLIBRI_IA.json, MEDIDO.
enum Estado : uint8_t { PERCHADO, ESTACIONARIO, DIRECCIONAL, PERSECUCION, TORPOR, HUIDA };
inline float costeDe(Estado e) {
    switch (e) {
        case PERCHADO:     return 1.0f;
        case ESTACIONARIO: return 10.0f;
        case DIRECCIONAL:  return 7.0f;
        case PERSECUCION:  return 12.0f;
        case HUIDA:        return 12.0f;
        case TORPOR:       return 0.013f;
    }
    return 1.0f;
}

// Cual de las cuatro mallas (OBJ) lleva cada estado.
enum Pose : uint8_t { P_PERCHADO = 0, P_ESTACIONARIO, P_DIRECCIONAL, P_TORPOR, N_POSES };
inline Pose poseDe(Estado e) {
    switch (e) {
        case PERCHADO: return P_PERCHADO;
        case TORPOR:   return P_TORPOR;
        case ESTACIONARIO: return P_ESTACIONARIO;
        default:       return P_DIRECCIONAL;
    }
}

// ¿Da nectar este bloque? Flores abiertas del mundo y las inflorescencias del
// ixtle y del agave azul (el JSON nombra el ixtle en flor como fuente).
inline bool daNectar(BlockType t) {
    if (Compuesto::Flor::esFlor(t)) return Compuesto::Flor::etapaDe(t) == Compuesto::Flor::ABIERTA;
    return t == BLOCK_IXTLE_CON_FLOR || t == BLOCK_AGAVE_AZUL_FLOR;
}
// Calidad relativa del nectar (INFERIDO: las inflorescencias grandes dan mas).
inline float calidadDe(BlockType t) {
    return (t == BLOCK_IXTLE_CON_FLOR || t == BLOCK_AGAVE_AZUL_FLOR) ? 1.4f : 1.0f;
}

// ----------------------------------------------------------------------------
// EL MUNDO, VISTO DESDE EL COLIBRI
// ----------------------------------------------------------------------------
struct IMundo {
    virtual ~IMundo() = default;
    virtual BlockType bloque(int x, int y, int z) const = 0;
    virtual int sueloEn(int x, int z) const = 0;      // y del primer macizo bajando
    virtual bool cargado(int x, int z) const = 0;
};
inline bool solido(BlockType t) {
    return t != BLOCK_AIR && t != BLOCK_WATER && !daNectar(t) && t != BLOCK_TALLGRASS &&
           !Compuesto::Flor::esFlor(t);
}

// ----------------------------------------------------------------------------
// UNA FLOR RECORDADA
// ----------------------------------------------------------------------------
struct Flor { int x, y, z; float calidad; double ultimaVisita; };

struct Ave {
    float x, y, z;           // centro del cuerpo, en bloques
    float vx = 0, vy = 0, vz = 0;
    float yaw = 0;           // hacia donde apunta el pico (radianes, 0 = +Z)
    Estado estado = PERCHADO;
    float tEstado = 0;       // segundos en el estado actual
    float duracion = 3;      // cuanto quiere seguir en el
    float azucar = 0.6f, grasa = 0.6f;
    float tx = 0, ty = 0, tz = 0;   // objetivo
    int florObjetivo = -1;
    int rival = -1;
    float percheX, percheY, percheZ;   // su posadero (centro de su territorio)
    Flor memoria[MEMORIA_FLORES];
    int nMemoria = 0;
    uint32_t azar;
    float fase;              // de aleteo y balanceo, para que no vayan al unisono
    bool vivo = true;

    float r01() { azar ^= azar << 13; azar ^= azar >> 17; azar ^= azar << 5;
                  return (float)(azar & 0xFFFFFF) / (float)0x1000000; }
};

// ----------------------------------------------------------------------------
// LAS MALLAS: los cuatro OBJ de resourcepacks/Modelos/Animales/Colibri
// ----------------------------------------------------------------------------
// Sopa de triangulos (cada cara trae sus 3 vertices). Se guardan ya en
// BLOQUES y con la UV del atlas: x,y,z,u,v por vertice.
struct Malla { std::vector<float> v; };
inline bool cargarObj(const std::string& ruta, Malla& m) {
    FILE* f = std::fopen(ruta.c_str(), "rb");
    if (!f) return false;
    std::vector<float> P, T;
    m.v.clear();
    char linea[256];
    while (std::fgets(linea, sizeof(linea), f)) {
        if (linea[0] == 'v' && linea[1] == ' ') {
            float a, b, c; if (std::sscanf(linea + 2, "%f %f %f", &a, &b, &c) == 3) {
                P.push_back(a / LADO_BLOQUE_M); P.push_back(b / LADO_BLOQUE_M); P.push_back(c / LADO_BLOQUE_M); }
        } else if (linea[0] == 'v' && linea[1] == 't') {
            float a, b; if (std::sscanf(linea + 3, "%f %f", &a, &b) == 2) { T.push_back(a); T.push_back(b); }
        } else if (linea[0] == 'f' && linea[1] == ' ') {
            int p[3], t[3], n[3];
            if (std::sscanf(linea + 2, "%d/%d/%d %d/%d/%d %d/%d/%d",
                            &p[0], &t[0], &n[0], &p[1], &t[1], &n[1], &p[2], &t[2], &n[2]) == 9) {
                for (int k = 0; k < 3; ++k) {
                    const size_t ip = (size_t)(p[k] - 1) * 3, it = (size_t)(t[k] - 1) * 2;
                    if (ip + 2 >= P.size() || it + 1 >= T.size()) continue;
                    m.v.push_back(P[ip]); m.v.push_back(P[ip + 1]); m.v.push_back(P[ip + 2]);
                    m.v.push_back(T[it]); m.v.push_back(T[it + 1]);
                }
            }
        }
    }
    std::fclose(f);
    return !m.v.empty();
}

// ----------------------------------------------------------------------------
// EL GENERADOR Y LA IA
// ----------------------------------------------------------------------------
class Mundo {
public:
    std::vector<Ave> aves;
    double reloj = 0;                // segundos de juego
    float tSondeo = 0;

    // hora: 0..24. jx,jy,jz: el jugador.
    void actualizar(float dt, const IMundo& m, float hora, float jx, float jy, float jz) {
        if (dt <= 0) return;
        if (dt > 0.1f) dt = 0.1f;
        reloj += dt;
        const bool deDia = hora >= 5.5f && hora < 19.0f;

        // ---- Retirar a los que quedaron lejos o fuera de lo cargado ----
        for (Ave& a : aves) {
            const float dx = a.x - jx, dz = a.z - jz;
            if (dx * dx + dz * dz > RADIO_VIDA * RADIO_VIDA || !m.cargado((int)a.x, (int)a.z)) a.vivo = false;
        }
        for (size_t i = 0; i < aves.size();) {
            if (!aves[i].vivo) { aves[i] = aves.back(); aves.pop_back(); } else ++i;
        }

        // ---- EL GENERADOR: aparece uno donde haya flores sin dueno ----
        // De dia, cada ~2 s, prueba unas columnas al azar alrededor del
        // jugador. Regla dura del JSON: sin flor, no hay colibri. Y uno solo
        // por mancha: si ya hay otro a menos de 12 bloques, ese es el dueno.
        tSondeo -= dt;
        if (deDia && tSondeo <= 0 && (int)aves.size() < MAX_VIVOS) {
            tSondeo = 2.0f;
            for (int intento = 0; intento < 24; ++intento) {
                const float ang = (float)(semilla() % 6283u) * 0.001f;
                const float r = 16.0f + (float)(semilla() % 1000u) * 0.001f * (RADIO_BUSCA - 16.0f);
                const int fx = (int)std::floor(jx + std::cos(ang) * r);
                const int fz = (int)std::floor(jz + std::sin(ang) * r);
                if (!m.cargado(fx, fz)) continue;
                const int suelo = m.sueloEn(fx, fz);
                if (suelo <= 0) continue;
                int fy = -1;
                for (int y = suelo + 1; y <= suelo + 3; ++y) if (daNectar(m.bloque(fx, y, fz))) { fy = y; break; }
                if (fy < 0) continue;
                bool ocupada = false;
                for (const Ave& o : aves) {
                    const float dx = o.percheX - fx, dz = o.percheZ - fz;
                    if (dx * dx + dz * dz < 12.0f * 12.0f) { ocupada = true; break; }
                }
                if (ocupada) continue;
                nacer(m, fx, fy, fz, suelo);
                break;
            }
        }

        for (size_t i = 0; i < aves.size(); ++i) pensar(aves[i], (int)i, dt, m, deDia, jx, jy, jz);
    }

private:
    uint32_t s_ = 0x2545F491u;
    uint32_t semilla() { s_ ^= s_ << 13; s_ ^= s_ >> 17; s_ ^= s_ << 5; return s_; }

    void nacer(const IMundo& m, int fx, int fy, int fz, int suelo) {
        Ave a;
        a.azar = semilla() | 1u;
        a.fase = (float)(semilla() % 628u) * 0.01f;
        // Su posadero: lo mas alto con hueco cerca de la flor (rama, arbusto,
        // nopal); si no hay nada, a metro y medio sobre el suelo.
        a.percheX = fx + 0.5f; a.percheZ = fz + 0.5f; a.percheY = (float)suelo + 2.6f;
        for (int k = 0; k < 10; ++k) {
            const int px = fx + (int)(a.r01() * 9.0f) - 4, pz = fz + (int)(a.r01() * 9.0f) - 4;
            const int s = m.sueloEn(px, pz);
            if (s > suelo && s < suelo + 9 && m.bloque(px, s + 1, pz) == BLOCK_AIR) {
                a.percheX = px + 0.5f; a.percheY = (float)s + 1.05f; a.percheZ = pz + 0.5f; break;
            }
        }
        // Entra volando desde arriba, no aparece de la nada en la flor.
        a.x = a.percheX + (a.r01() - 0.5f) * 6.0f;
        a.z = a.percheZ + (a.r01() - 0.5f) * 6.0f;
        a.y = a.percheY + 4.0f;
        a.memoria[0] = { fx, fy, fz, calidadDe(m.bloque(fx, fy, fz)), -1e9 };
        a.nMemoria = 1;
        a.azucar = 0.35f + a.r01() * 0.3f;
        a.grasa = 0.5f + a.r01() * 0.3f;
        cambiar(a, DIRECCIONAL, 6.0f);
        a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
        aves.push_back(a);
    }

    static void cambiar(Ave& a, Estado e, float dur) { a.estado = e; a.tEstado = 0; a.duracion = dur; }

    // Recuerda flores cerca de una posicion (sondeo barato: unas columnas).
    void explorar(Ave& a, const IMundo& m) {
        for (int k = 0; k < 6; ++k) {
            const int fx = (int)std::floor(a.percheX + (a.r01() - 0.5f) * 20.0f);
            const int fz = (int)std::floor(a.percheZ + (a.r01() - 0.5f) * 20.0f);
            if (!m.cargado(fx, fz)) continue;
            const int s = m.sueloEn(fx, fz);
            for (int y = s + 1; y <= s + 3; ++y) {
                const BlockType b = m.bloque(fx, y, fz);
                if (!daNectar(b)) continue;
                bool ya = false;
                for (int i = 0; i < a.nMemoria; ++i)
                    if (a.memoria[i].x == fx && a.memoria[i].y == y && a.memoria[i].z == fz) ya = true;
                if (ya) break;
                Flor f{ fx, y, fz, calidadDe(b), -1e9 };
                if (a.nMemoria < MEMORIA_FLORES) a.memoria[a.nMemoria++] = f;
                else a.memoria[(int)(a.r01() * MEMORIA_FLORES) % MEMORIA_FLORES] = f;
                break;
            }
        }
    }

    // La mejor flor: U = recarga * calidad / (1 + coste del vuelo).
    int elegirFlor(Ave& a, const IMundo& m) {
        int mejor = -1; float mejorU = 0.0f;
        for (int i = 0; i < a.nMemoria; ++i) {
            Flor& f = a.memoria[i];
            if (!daNectar(m.bloque(f.x, f.y, f.z))) { f = a.memoria[--a.nMemoria]; --i; continue; }
            // Recarga: vacia al visitarla, llena a los ~25 min de juego
            // (centro de la ventana de revisita de 10-40 min del JSON).
            // Con 1 dia = 24 min reales, 1 minuto de juego = 1 s real: 25 s.
            const float recarga = (float)std::fmin(1.0, (reloj - f.ultimaVisita) / 25.0);
            const float dx = f.x + 0.5f - a.x, dy = f.y + 0.5f - a.y, dz = f.z + 0.5f - a.z;
            const float coste = std::sqrt(dx * dx + dy * dy + dz * dz) * 0.08f;
            const float U = recarga * f.calidad / (1.0f + coste);
            if (U > mejorU) { mejorU = U; mejor = i; }
        }
        return mejorU > 0.15f ? mejor : -1;
    }

    // Vuela hacia (tx,ty,tz). Devuelve true al llegar.
    static bool volarHacia(Ave& a, float dt, float vel, float llegada = 0.25f) {
        const float dx = a.tx - a.x, dy = a.ty - a.y, dz = a.tz - a.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < llegada) { a.vx = a.vy = a.vz = 0; return true; }
        // Frena al acercarse: el colibri se clava en el aire, no derrapa.
        const float v = std::fmin(vel, d * 3.0f + 0.5f);
        const float k = 1.0f - std::exp(-6.0f * dt);
        a.vx += (dx / d * v - a.vx) * k;
        a.vy += (dy / d * v - a.vy) * k;
        a.vz += (dz / d * v - a.vz) * k;
        a.x += a.vx * dt; a.y += a.vy * dt; a.z += a.vz * dt;
        if (std::fabs(a.vx) + std::fabs(a.vz) > 0.2f) {
            const float objetivo = std::atan2(a.vx, a.vz);
            float dYaw = objetivo - a.yaw;
            while (dYaw > 3.14159265f) dYaw -= 6.2831853f;
            while (dYaw < -3.14159265f) dYaw += 6.2831853f;
            a.yaw += dYaw * (1.0f - std::exp(-10.0f * dt));
        }
        return false;
    }

    void pensar(Ave& a, int yo, float dt, const IMundo& m, bool deDia, float jx, float jy, float jz) {
        a.tEstado += dt;
        // ---- Balance de energia (por segundo de juego, escala del JSON) ----
        // Tasa en percha: vaciaria el azucar en ~6 h de juego en reposo.
        const float base = 1.0f / (6.0f * 3600.0f * (SEG_DIA / 86400.0f));
        a.azucar -= base * costeDe(a.estado) * dt;
        if (a.azucar < 0) { a.grasa += a.azucar / 0.85f; a.azucar = 0; }
        if (a.azucar > 0.8f && a.grasa < 1.0f) {     // el sobrante pasa a grasa
            const float pasa = (a.azucar - 0.8f) * 0.1f * dt;
            a.azucar -= pasa; a.grasa += pasa * 0.85f;
        }
        if (a.grasa < 0) a.grasa = 0;

        // ---- El jugador asusta (a menos de 3 bloques y no en torpor) ----
        {
            const float dx = a.x - jx, dy = a.y - (jy + 1.6f), dz = a.z - jz;
            const float d2 = dx * dx + dy * dy + dz * dz;
            if (a.estado != TORPOR && a.estado != HUIDA && d2 < 9.0f) {
                const float d = std::sqrt(d2) + 1e-3f;
                a.tx = a.x + dx / d * 8.0f; a.ty = a.y + 2.5f; a.tz = a.z + dz / d * 8.0f;
                cambiar(a, HUIDA, 1.6f);
            }
        }

        switch (a.estado) {
        case HUIDA:
            volarHacia(a, dt, VEL_HUIDA, 0.4f);
            if (a.tEstado > a.duracion) { a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; a.florObjetivo = -1; cambiar(a, DIRECCIONAL, 8.0f); }
            break;

        case TORPOR:
            // Quieto en su posadero hasta el alba. Salir le cuesta (5-30 min
            // reales de la especie, comprimidos): espera a la luz.
            a.vx = a.vy = a.vz = 0;
            if (deDia && a.tEstado > 4.0f) cambiar(a, PERCHADO, 3.0f);
            break;

        case PERCHADO: {
            // Balanceo leve del posadero, y de vez en cuando mira alrededor.
            if (a.r01() < dt * 0.6f) a.yaw += (a.r01() - 0.5f) * 1.2f;
            if (!deDia) { if (a.grasa < 0.35f || a.tEstado > 2.0f) cambiar(a, TORPOR, 1e9f); break; }
            // Defensa del territorio: si otro anda cerca de su posadero, lo echa.
            for (size_t j = 0; j < aves.size(); ++j) {
                if ((int)j == yo) continue;
                const Ave& o = aves[j];
                const float dx = o.x - a.percheX, dz = o.z - a.percheZ;
                if (dx * dx + dz * dz < 8.0f * 8.0f && o.estado != TORPOR) {
                    a.rival = (int)j; cambiar(a, PERSECUCION, 3.0f + a.r01() * 2.0f); break;
                }
            }
            if (a.estado != PERCHADO) break;
            if (a.tEstado > a.duracion) {
                explorar(a, m);
                // Come cuando el azucar baja; si esta lleno, sigue en la percha
                // (por eso vuela menos del 25 % del dia: sale del balance).
                if (a.azucar < 0.55f || a.r01() < 0.15f) {
                    const int f = elegirFlor(a, m);
                    if (f >= 0) {
                        a.florObjetivo = f;
                        const Flor& fl = a.memoria[f];
                        a.tx = fl.x + 0.5f - std::sin(a.yaw) * 0.35f;
                        a.ty = fl.y + 0.75f;
                        a.tz = fl.z + 0.5f - std::cos(a.yaw) * 0.35f;
                        cambiar(a, DIRECCIONAL, 12.0f);
                        break;
                    }
                }
                a.duracion = 4.0f + a.r01() * 10.0f;
                a.tEstado = 0;
            }
            break;
        }

        case DIRECCIONAL:
            if (volarHacia(a, dt, VEL_CRUCERO) || a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0) cambiar(a, ESTACIONARIO, 2.5f + a.r01() * 3.0f);
                else { a.x = a.percheX; a.y = a.percheY; a.z = a.percheZ; cambiar(a, PERCHADO, 5.0f + a.r01() * 8.0f); }
            }
            break;

        case ESTACIONARIO: {
            // Clavado delante de la flor, con un temblor de pocos centimetros.
            if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) {
                const Flor& fl = a.memoria[a.florObjetivo];
                const float t = (float)reloj * 2.3f + a.fase;
                a.x += ((a.tx + std::sin(t) * 0.04f) - a.x) * (1.0f - std::exp(-8.0f * dt));
                a.y += ((a.ty + std::sin(t * 1.7f) * 0.03f) - a.y) * (1.0f - std::exp(-8.0f * dt));
                a.z += ((a.tz + std::cos(t) * 0.04f) - a.z) * (1.0f - std::exp(-8.0f * dt));
                a.yaw = std::atan2(fl.x + 0.5f - a.x, fl.z + 0.5f - a.z);
                a.azucar = std::fmin(1.0f, a.azucar + 0.09f * dt);   // ~44 % azucar el nectar
            }
            if (a.tEstado > a.duracion) {
                if (a.florObjetivo >= 0 && a.florObjetivo < a.nMemoria) a.memoria[a.florObjetivo].ultimaVisita = reloj;
                a.florObjetivo = -1;
                // A veces encadena otra flor; si no, vuelve a su percha.
                const int f = (a.azucar < 0.8f) ? elegirFlor(a, m) : -1;
                if (f >= 0) {
                    a.florObjetivo = f;
                    const Flor& fl = a.memoria[f];
                    a.tx = fl.x + 0.5f; a.ty = fl.y + 0.75f; a.tz = fl.z + 0.15f;
                    cambiar(a, DIRECCIONAL, 10.0f);
                } else {
                    a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ;
                    cambiar(a, DIRECCIONAL, 10.0f);
                }
            }
            break;
        }

        case PERSECUCION: {
            if (a.rival < 0 || a.rival >= (int)aves.size()) { cambiar(a, PERCHADO, 3.0f); break; }
            Ave& o = aves[a.rival];
            a.tx = o.x; a.ty = o.y + 0.2f; a.tz = o.z;
            volarHacia(a, dt, VEL_HUIDA, 0.5f);
            // El perseguido huye lejos del territorio (ventaja del residente).
            if (o.estado != HUIDA && o.estado != TORPOR) {
                const float dx = o.x - a.x, dz = o.z - a.z, d = std::sqrt(dx * dx + dz * dz) + 1e-3f;
                o.tx = o.x + dx / d * 14.0f; o.ty = o.y + 1.5f; o.tz = o.z + dz / d * 14.0f;
                cambiar(o, HUIDA, 2.5f);
                // Y se muda: su posadero se va con el.
                o.percheX += dx / d * 14.0f; o.percheZ += dz / d * 14.0f;
            }
            if (a.tEstado > a.duracion) {
                a.tx = a.percheX; a.ty = a.percheY; a.tz = a.percheZ; a.rival = -1;
                cambiar(a, DIRECCIONAL, 8.0f);
            }
            break;
        }
        }

        // Nunca dentro de un bloque macizo: si choca, sube.
        if (solido(m.bloque((int)std::floor(a.x), (int)std::floor(a.y), (int)std::floor(a.z)))) a.y += 3.0f * dt + 0.05f;
    }
};

} // namespace Colibries
