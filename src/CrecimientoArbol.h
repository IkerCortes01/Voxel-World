#pragma once
// ============================================================================
// ⭐ CRECIMIENTO DE ARBOLES POR COLONIZACION DEL ESPACIO
// ============================================================================
//
// PEDIDO: "con una tecnologia de creacion de formas aleatoria en cada arbol
// diferente, que si afectara en como la vida real crece, se generara
// proceduralmente en chunks".
//
// QUE HACE UN ARBOL DE VERDAD
// Una yema crece hacia donde hay LUZ y ESPACIO libre. Si dos ramas compiten
// por el mismo hueco, la que llega antes se lo queda y la otra se detiene.
// La copa la decide el ambiente (un claro a un lado, la pendiente, el viento),
// no un plano fijo: por eso no hay dos encinos iguales.
//
// EL MODELO: colonizacion del espacio (Runions, Lane y Prusinkiewicz, 2007,
// "Modeling Trees with a Space Colonization Algorithm"). Se siembra la
// envolvente de la copa con PUNTOS DE LUZ. Cada punto tira de la yema mas
// cercana dentro de su radio de INFLUENCIA; la yema crece un paso hacia la
// media de los que tiran de ella, y un punto al que llega una rama a menos del
// radio de MUERTE se consume. Lo que sale no se dibuja a mano: las ramas se
// reparten el espacio igual que en la naturaleza, se bifurcan donde hay luz a
// los dos lados y dejan el interior de la copa vacio.
//
// LO QUE VARIA EN CADA ARBOL (todo de la semilla, que sale de la posicion):
//   * La envolvente: radios, estiramiento en X/Z y un lado con mas luz (el
//     claro del bosque): la copa crece mas hacia alli.
//   * El fuste: su altura y su inclinacion (los de zona seca se tuercen).
//   * Los puntos de luz, sembrados al azar: la ramificacion es unica.
//
// EL GROSOR (modelo de la tuberia, Shinozaki 1964): una rama es tan gruesa como
// las puntas que alimenta. En voxeles: las ramas que cargan con mas de la mitad
// de la copa cerca del suelo salen de 2x2 (el tronco de un arbol grande); el
// resto, de un bloque.
//
// LAS HOJAS van donde las pone el arbol: en las PUNTAS y las ramitas finas
// (pocas puntas detras), nunca en el interior junto al tronco. Cada celda de
// hoja queda a un bloque de su ramita, que es lo que Follaje3D necesita para
// unir sus ramitas 3D a la madera.
//
// MEDIDO (tests/test_crecimiento_arbol.cpp): un arbol de ~160 puntos y ~150
// nodos se genera en unos microsegundos; el cierre por punto se actualiza solo
// contra los nodos NUEVOS de cada vuelta (no contra todos), asi que el coste es
// lineal en puntos x nodos totales, no cuadratico por vuelta.
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>

namespace Crecimiento {

enum Copa : uint8_t {
    ELIPSOIDE,   // la copa redonda de un encino o una dalbergia
    PARASOL,     // ancha y achatada, mas densa arriba: mezquite, palo verde, campeche
};

struct Especie {
    float fuste;        // bloques de tronco limpio antes de la copa
    float fusteVar;     // + hasta esto, al azar
    float radio;        // semieje horizontal de la copa
    float radioVar;
    float alto;         // semieje vertical de la copa
    int   puntos;       // puntos de luz (densidad de ramaje)
    float influencia;   // radio al que una yema "ve" la luz
    float muerte;       // radio al que la consume
    float tropismo;     // tirón hacia arriba (+) o hacia abajo (-) de cada paso
    float inclinacion;  // cuanto se tuerce el fuste (zonas secas, viento)
    float hoja;         // radio del ramillete de hojas en cada punta
    Copa  forma;
};

// Especies de hoja ancha (las coniferas tienen sus pisos y penachos propios).
inline Especie encino(int altura) {
    const float a = (float)(altura < 5 ? 5 : (altura > 12 ? 12 : altura));
    return { 0.45f * a, 1.0f, 2.2f + 0.28f * a, 0.8f, 1.5f + 0.17f * a, 110 + (int)(9.0f * a),
             5.0f, 1.5f, 0.22f, 0.15f, 1.65f, ELIPSOIDE };
}
inline Especie mezquite()    { return { 1.6f, 1.0f, 5.0f, 0.9f, 1.8f, 170, 5.0f, 1.5f, 0.10f, 0.55f, 1.55f, PARASOL }; }
inline Especie dalbergia()   { return { 4.0f, 2.0f, 2.8f, 0.6f, 2.3f, 120, 4.5f, 1.4f, 0.25f, 0.10f, 1.60f, ELIPSOIDE }; }
inline Especie campeche()    { return { 2.0f, 1.0f, 4.0f, 0.7f, 1.9f, 130, 4.5f, 1.4f, 0.12f, 0.45f, 1.55f, PARASOL }; }
inline Especie parkinsonia() { return { 1.5f, 1.0f, 3.6f, 0.6f, 1.7f, 100, 4.5f, 1.5f, 0.15f, 0.45f, 1.45f, PARASOL }; }
inline Especie guayacan()    { return { 2.0f, 1.0f, 2.4f, 0.4f, 2.0f, 110, 4.0f, 1.3f, 0.25f, 0.10f, 1.70f, ELIPSOIDE }; }

struct Nodo {
    float x, y, z;
    int   padre;    // -1 en la base
    int   puntas;   // puntas que alimenta (modelo de la tuberia)
};

struct Arbol {
    std::vector<Nodo> nodos;
    int base = 0;   // nodos del fuste: los primeros `base`
};

struct Dado {
    uint32_t h;
    uint32_t operator()() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return h; }
    float u() { return (float)((*this)() & 0xFFFFFFu) / 16777216.0f; }     // [0,1)
};

inline uint32_t semillaDe(int x, int z, uint32_t sal) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)z * 19349663u ^ sal * 83492791u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h ? h : 1u;
}

// Hace crecer el arbol. Coordenadas relativas a la base del tronco (0,0,0).
inline Arbol crecer(const Especie& e, uint32_t semilla) {
    Dado d{ semilla ? semilla : 1u };
    for (int i = 0; i < 4; ++i) d();
    Arbol a;

    // --- El fuste: sube recto o se inclina hacia un lado (su "viento") ---
    const int fuste = (int)(e.fuste + d.u() * (e.fusteVar + 0.999f));
    const float angL = d.u() * 6.2831853f;
    const float lean = e.inclinacion * (0.4f + 0.6f * d.u());
    float x = 0, z = 0;
    for (int y = 0; y <= fuste; ++y) {
        a.nodos.push_back({ x, (float)y, z, y == 0 ? -1 : y - 1, 0 });
        if (y >= 1) { x += std::cos(angL) * lean; z += std::sin(angL) * lean; }
    }
    a.base = (int)a.nodos.size();

    // --- La envolvente de la copa, con su asimetria ---
    const float R  = e.radio + (d.u() * 2.0f - 1.0f) * e.radioVar;
    const float sx = R * (0.85f + 0.3f * d.u());
    const float sz = R * (0.85f + 0.3f * d.u());
    const float sy = e.alto * (0.85f + 0.3f * d.u());
    const float angLuz = d.u() * 6.2831853f;           // el lado del claro
    const float luzX = std::cos(angLuz), luzZ = std::sin(angLuz);
    const Nodo& cima = a.nodos.back();
    const float cx = cima.x + luzX * 0.35f * R, cz = cima.z + luzZ * 0.35f * R;
    const float cy = cima.y + (e.forma == PARASOL ? 0.55f * sy : 0.80f * sy);

    struct Punto { float x, y, z; int cerca; float d2; bool vivo; };
    std::vector<Punto> pts;
    pts.reserve((size_t)e.puntos);
    int intentos = 0;
    while ((int)pts.size() < e.puntos && intentos++ < e.puntos * 40) {
        const float u = d.u() * 2 - 1, v = d.u() * 2 - 1, w = d.u() * 2 - 1;
        float r2 = u * u + v * v + w * w;
        if (r2 > 1.0f) continue;
        if (e.forma == PARASOL) {
            if (v < -0.45f) continue;                            // el paraguas no cuelga
            if (r2 < 0.30f && d.u() < 0.75f) continue;           // hueco: la luz esta en la piel
        } else if (r2 < 0.12f && d.u() < 0.6f) continue;        // el centro de la copa, ralo
        // Mas luz del lado del claro: alli hay mas puntos.
        const float lado = u * luzX + w * luzZ;
        if (d.u() > 0.65f + 0.35f * lado) continue;
        pts.push_back({ cx + u * sx, cy + v * sy, cz + w * sz, -1, 1e30f, true });
    }

    // El cierre de cada punto contra los nodos que hay.
    auto acercar = [&](int desde) {
        for (Punto& p : pts) {
            if (!p.vivo) continue;
            for (int i = desde; i < (int)a.nodos.size(); ++i) {
                const Nodo& n = a.nodos[(size_t)i];
                const float dx = p.x - n.x, dy = p.y - n.y, dz = p.z - n.z;
                const float d2 = dx * dx + dy * dy + dz * dz;
                if (d2 < p.d2) { p.d2 = d2; p.cerca = i; }
            }
            if (p.d2 < e.muerte * e.muerte) p.vivo = false;
        }
    };
    // Solo las yemas del fuste ALTO brotan: abajo el tronco va limpio.
    acercar((int)(a.base * 0.6f));

    const float inf2 = e.influencia * e.influencia;
    std::vector<float> tir;
    for (int vuelta = 0; vuelta < 48 && a.nodos.size() < 900; ++vuelta) {
        tir.assign(a.nodos.size() * 4, 0.0f);
        bool alguno = false;
        for (const Punto& p : pts) {
            if (!p.vivo || p.cerca < 0 || p.d2 > inf2) continue;
            const Nodo& n = a.nodos[(size_t)p.cerca];
            const float dx = p.x - n.x, dy = p.y - n.y, dz = p.z - n.z;
            const float l = std::sqrt(dx * dx + dy * dy + dz * dz) + 1e-6f;
            float* t = &tir[(size_t)p.cerca * 4];
            t[0] += dx / l; t[1] += dy / l; t[2] += dz / l; t[3] += 1;
            alguno = true;
        }
        if (!alguno) break;
        const int antes = (int)a.nodos.size();
        for (int i = 0; i < antes; ++i) {
            const float* t = &tir[(size_t)i * 4];
            if (t[3] == 0) continue;
            float dx = t[0] / t[3], dy = t[1] / t[3] + e.tropismo, dz = t[2] / t[3];
            const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l < 1e-4f) continue;
            const Nodo n = a.nodos[(size_t)i];
            a.nodos.push_back({ n.x + dx / l, n.y + dy / l, n.z + dz / l, i, 0 });
        }
        if ((int)a.nodos.size() == antes) break;
        acercar(antes);
    }

    // Modelo de la tuberia: los hijos van despues que sus padres.
    for (int i = (int)a.nodos.size() - 1; i >= 0; --i) {
        Nodo& n = a.nodos[(size_t)i];
        if (n.puntas == 0) n.puntas = 1;
        if (n.padre >= 0) a.nodos[(size_t)n.padre].puntas += n.puntas;
    }
    return a;
}

// Puntas que tiene que alimentar un tramo para ser un bloque de madera.
constexpr int RAMA_MIN = 4;

inline int redondo(float v) { return (int)std::floor(v + 0.5f); }

// Pasa el arbol a bloques. `pon(dx, dy, dz, esMadera)`: relativo a la base.
// La madera va primero (manda), las hojas despues, solo donde haya aire.
template <class Pon>
void voxelizar(const Arbol& a, const Especie& e, uint32_t semilla, Pon pon) {
    if (a.nodos.empty()) return;
    const int total = a.nodos.front().puntas;
    Dado d{ semilla ^ 0x9E3779B9u };
    d();
    // Madera: cada tramo padre->hijo, conexo por caras (sin diagonales sueltas).
    //
    // ⭐ SOLO LA ESTRUCTURA ES MADERA (medido: con todas las ramitas en madera,
    // la copa salia maciza de troncos). Un tramo es madera si alimenta a
    // RAMA_MIN puntas o mas; las ramitas finas las pone Follaje3D DENTRO de las
    // celdas de hoja (sus ramitas 3D), que es la escala a la que existen.
    for (size_t i = 1; i < a.nodos.size(); ++i) {
        const Nodo& n = a.nodos[i];
        if (n.padre < 0) continue;
        if ((int)i >= a.base && n.puntas < RAMA_MIN) continue;
        const Nodo& p = a.nodos[(size_t)n.padre];
        int x = redondo(p.x), y = redondo(p.y), z = redondo(p.z);
        const int bx = redondo(n.x), by = redondo(n.y), bz = redondo(n.z);
        // Grueso (2x2) solo el tronco de un arbol grande, cerca del suelo.
        const bool grueso = total >= 70 && n.puntas * 2 > total && n.y < 4.5f;
        auto poner = [&](int px, int py, int pz) {
            pon(px, py, pz, true);
            if (grueso) { pon(px + 1, py, pz, true); pon(px, py, pz + 1, true); pon(px + 1, py, pz + 1, true); }
        };
        poner(x, y, z);
        for (int g = 0; g < 8 && (x != bx || y != by || z != bz); ++g) {
            const int ax = std::abs(bx - x), ay = std::abs(by - y), az = std::abs(bz - z);
            if (ay >= ax && ay >= az) y += by > y ? 1 : -1;
            else if (ax >= az)        x += bx > x ? 1 : -1;
            else                      z += bz > z ? 1 : -1;
            poner(x, y, z);
        }
    }
    // Hojas: alrededor de las puntas y las ramitas finas.
    const int r = (int)std::ceil(e.hoja);
    for (size_t i = (size_t)a.base; i < a.nodos.size(); ++i) {
        const Nodo& n = a.nodos[i];
        if (n.puntas >= RAMA_MIN + 2) continue;      // las ramas gruesas van desnudas por dentro
        const int nx = redondo(n.x), ny = redondo(n.y), nz = redondo(n.z);
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx)
                for (int dz = -r; dz <= r; ++dz) {
                    const float q = (float)(dx * dx + dz * dz) + 1.6f * (float)(dy * dy);   // ramillete achatado
                    if (q > e.hoja * e.hoja) continue;
                    if (q > 0.8f * e.hoja * e.hoja && (d() & 3u) == 0u) continue;          // borde deshilachado
                    pon(nx + dx, ny + dy, nz + dz, false);
                }
    }
}

} // namespace Crecimiento
