#pragma once
// ============================================================================
// ⭐ EL CHORRO DE AGUA QUE CAE, COMO UNA PARED DE AGUA (2026-12-15)
// ============================================================================
// PEDIDO: "arregla un bug del agua cayendo en vertical [...] quiero que se vea
// como nivel 1-8, pero que este como el modelo de las paredes pero de agua y
// que la animacion apunte hacia abajo y la espuma tambien etc y dependiendo
// del agua que este hacia atras para una cascada".
//
// MEDIDO (captura del usuario): el borde de la cascada se dibujaba como una
// lamina inclinada finisima. La celda del BORDE (el agua que corre sobre el
// vacio) tiene agua debajo -- la que ya cae -- y no contaba como "cae": se
// dibujaba como superficie, con sus esquinas promediadas con las vecinas.
//
// Ahora una celda de chorro es una PARED de agua:
//   - ancho: la casilla entera (las cascadas anchas quedan cosidas);
//   - grosor: el CAUDAL, en octavos: el nivel (1..8) del agua que la alimenta
//     arriba, en el borde. Un hilo de nivel 1 es una lamina de 1/8; una fuente
//     llena, un chorro de bloque entero;
//   - pegada ATRAS: del lado de donde viene el agua (el borde del que cae, que
//     es donde esta la pared del acantilado). Sin agua atras, a la pared maciza
//     que tenga al lado. Sin nada, cae por el centro.
// La textura corre hacia abajo con rayas de espuma (TerrenoGL.h, caeAgua).
//
// Es puro (sin OpenGL ni mundo): `get(dx, dy, dz)` responde por la celda
// relativa. Asi se prueba (tests/test_chorro_agua.cpp).

#include <cstdint>

namespace ChorroAgua {

enum Lado : int { NINGUNO = 0, X_MENOS = 1, X_MAS = 2, Z_MENOS = 3, Z_MAS = 4 };

struct Forma {
    int   nivel = 8;          // caudal 1..8
    int   atras = NINGUNO;    // a que lado se pega
    float grosor() const { return (float)nivel / 8.0f; }
};

constexpr int SUBIDA_MAX = 24;   // hasta donde se busca el borde (bloques)

// AguaInfo(b) -> {esAgua, cayendo, nivel 1..8}; Maciza(b) -> la pared tapa.
template <class Get, class EsAgua, class Cayendo, class Nivel, class Maciza>
Forma forma(Get get, EsAgua esAgua, Cayendo cayendo, Nivel nivel, Maciza maciza) {
    static const int L[4][3] = { {-1, X_MENOS, 0}, {+1, X_MAS, 0}, {0, Z_MENOS, -1}, {0, Z_MAS, +1} };
    Forma f;

    // 1) Subir por la columna mientras sea agua que cae: el BORDE es la primera
    //    celda que no cae (el agua que corre sobre el vacio) o, si no hay, la
    //    ultima que cae.
    //    ⭐ 2026-12-15, MEDIDO (foto del banco 'K'): el motor del agua deja caer el
    //    agua en PAQUETES con huecos de aire entre ellos. La subida cruza esos
    //    huecos (lo que no es agua ni macizo) hasta el borde: si no, cada paquete
    //    tomaba su propio poco caudal y salia una tablilla finisima.
    int k = 0;
    if (cayendo(get(0, 0, 0))) {
        for (int j = 1; j <= SUBIDA_MAX; ++j) {
            const auto c = get(0, j, 0);
            if (esAgua(c)) { k = j; if (!cayendo(c)) break; }   // el borde, que corre: ahi se para
            else if (maciza(c)) break;                         // techo: se acabo la columna
            // (aire: un hueco entre paquetes; se sigue subiendo)
        }
    }
    const auto borde = get(0, k, 0);
    int caudal = nivel(borde);

    // 2) Lo de ATRAS: en la altura del borde, el agua vecina que NO cae y con
    //    mas nivel es de donde viene la corriente.
    int mejor = 0;
    for (const auto& l : L) {
        const int dx = l[0], dz = l[2];   // {dx, lado, dz}
        const auto v = get(dx, k, dz);
        if (!esAgua(v) || cayendo(v)) continue;
        const int n = nivel(v);
        if (n > mejor) { mejor = n; f.atras = l[1]; }
    }
    // El caudal no puede ser mayor que lo que lo alimenta (la corriente pierde
    // un nivel por bloque); sin alimentacion lateral, el del propio borde.
    if (mejor > 0 && k > 0 && mejor < caudal) caudal = mejor;

    // 3) Sin agua atras: la pared maciza de al lado (a la altura de la celda).
    if (f.atras == NINGUNO) {
        for (const auto& l : L) {
            const int dx = l[0], dz = l[2];   // {dx, lado, dz}
            if (maciza(get(dx, 0, dz))) { f.atras = l[1]; break; }
        }
    }
    f.nivel = caudal < 1 ? 1 : (caudal > 8 ? 8 : caudal);
    return f;
}

// Los recortes de la casilla (cuanto se mete cada lado) para un grosor y lado.
// Pegada a un lado: ancho entero a lo largo, `grosor` hacia fuera. En el
// centro: columna cuadrada de lado `grosor`.
struct Recorte { float xa = 0, xb = 0, za = 0, zb = 0; };

inline Recorte recorte(const Forma& f) {
    Recorte r;
    const float sobra = 1.0f - f.grosor();
    switch (f.atras) {
        case X_MENOS: r.xb = sobra; break;
        case X_MAS:   r.xa = sobra; break;
        case Z_MENOS: r.zb = sobra; break;
        case Z_MAS:   r.za = sobra; break;
        default: r.xa = r.xb = r.za = r.zb = 0.5f * sobra; break;
    }
    return r;
}

// ⭐ EL PIE DEL CHORRO TOCA EL ESTANQUE (2026-12-17). PEDIDO: "cayendo y creando
// cascadas, y esto debe ser realista y veloz". Un paquete que cae se ESTIRA hacia
// abajo tapando el aire que tiene debajo (hasta HUECO_MAX): asi los paquetes del
// motor se ven como un chorro continuo. MEDIDO (escena 'P' del banco, perfil del
// pozo): debajo del ultimo hueco suele estar la SUPERFICIE de un estanque a medio
// llenar ("...|333|888"), y el estiramiento acababa en lo alto de su casilla: el
// pie del chorro quedaba flotando 5/8 de bloque por encima del agua. Ahora, si lo
// que hay debajo del hueco es la superficie de un estanque, baja tambien hasta
// ella. (Agua que cae debajo no: esa se dibuja llena y ya toca.)
//   esAire(dy)     -> ¿aire en la celda dy (negativa) de la columna?
//   superficie(dy) -> la altura visual (0..1) si esa celda es la superficie de
//                     un estanque (agua que no cae); negativo si no lo es.
// Devuelve cuanto baja el fondo del chorro por debajo de su casilla, en bloques.
constexpr int HUECO_MAX = 6;
template <class EsAire, class Superficie>
float puenteAbajo(EsAire esAire, Superficie superficie, bool* pieEnAgua = nullptr) {
    int hueco = 0;
    while (hueco < HUECO_MAX && esAire(-1 - hueco)) ++hueco;
    if (pieEnAgua) *pieEnAgua = false;
    if (hueco == 0) return 0.0f;
    const float h = superficie(-1 - hueco);
    if (h < 0.0f) return (float)hueco;
    if (pieEnAgua) *pieEnAgua = true;
    return (float)hueco + (h < 1.0f ? 1.0f - h : 0.0f);
}

} // namespace ChorroAgua
