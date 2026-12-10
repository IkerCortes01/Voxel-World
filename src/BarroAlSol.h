#pragma once

// ============================================================================
// ⭐ EL BARRO DEJADO EN EL SUELO: SE APLASTA AL PISARLO Y SE SECA AL SOL
// ============================================================================
// PEDIDO: "agrega que puedas colocar el barro creado en el suelo como el
// maguey y nopal, pero [...] que sea igual su modelo 3D como su textura y que
// cuando lo pisas tiene fisicas que se deforma como el barro real, y si lo
// dejas 2 minutos al sol en el suelo, se convierte en ladrillos con las mismas
// fisicas pero no se deforman, solo los puedes empujar; ademas haz que ambos
// items en 3D colocados sean de tamano un poco grande".
//
// El barro y el ladrillo dejados son items tirados (ItemsTirados.h): caen, se
// posan, se amontonan y se empujan. Aqui esta lo que tienen de propio, sin
// mundo ni OpenGL para poder probarlo:
//
//   APLASTADO  de 0 (recien puesto) a 1 (una torta). Sube mientras alguien lo
//              pisa y NO vuelve: el barro no recupera la forma. Aplastado es
//              mas bajo y mas ancho, con el mismo volumen.
//   SECADO     los segundos que lleva al sol. A los 120 es un ladrillo: duro,
//              ya no se aplasta. A la sombra, de noche o mojado no avanza.
// ============================================================================
namespace BarroAlSol {

constexpr float SEGUNDOS_AL_SOL = 120.0f;     // dos minutos
constexpr float TAMANO = 1.35f;               // "un poco grande", los dos
constexpr float SEGUNDOS_EN_APLASTARSE = 0.45f;
constexpr float ALTO_MINIMO = 0.35f;          // lo que queda de alto, aplastado del todo
constexpr float HORA_SALE_EL_SOL = 7.0f;
constexpr float HORA_SE_PONE = 18.0f;

// ¿Lo esta pisando alguien? `dx,dz`: de su centro a quien pisa; `piesSobreBase`:
// la altura de los pies sobre la base del barro; `alto`: lo que mide ahora.
// Cuenta estar encima y tambien meter el pie de lado.
inline bool pisado(float dx, float dz, float piesSobreBase, float alto, float medioLado, float radioPie) {
    const float alcance = medioLado + radioPie;
    if (dx * dx + dz * dz > alcance * alcance) return false;
    return piesSobreBase > -0.30f && piesSobreBase < alto + 0.25f;
}

inline float aplastadoTras(float aplastado, bool pisandolo, float dt) {
    if (pisandolo) aplastado += dt / SEGUNDOS_EN_APLASTARSE;
    return aplastado < 0.0f ? 0.0f : (aplastado > 1.0f ? 1.0f : aplastado);
}

// Como queda: mas bajo y mas ancho, sin perder volumen (alto * lado^2 = 1).
inline float escalaAlto(float aplastado) {
    const float a = aplastado < 0.0f ? 0.0f : (aplastado > 1.0f ? 1.0f : aplastado);
    return 1.0f - (1.0f - ALTO_MINIMO) * a;
}
inline float escalaLado(float aplastado) {
    const float h = escalaAlto(aplastado);
    // 1/sqrt(h), por Newton desde 1 (h esta entre 0,35 y 1: converge de sobra).
    float x = 1.0f;
    for (int i = 0; i < 6; ++i) x = x * (1.5f - 0.5f * h * x * x);
    return x;
}

// ¿Le da el sol? De dia, a cielo abierto y sin lluvia.
inline bool alSol(float hora, bool cieloAbierto, bool mojado) {
    return cieloAbierto && !mojado && hora >= HORA_SALE_EL_SOL && hora < HORA_SE_PONE;
}
// ⭐ O EN UN LUGAR SECO. PEDIDO: "el barro colocado al sol o en un lugar seco
// sin agua por 2 minutos, se convierte en ladrillos de barro". Ya no hace
// falta el sol: se seca en cualquier sitio (tambien bajo techo y de noche)
// mientras no tenga agua pegada ni le este lloviendo encima.
inline bool seSeca(bool aguaCerca, bool llueveEncima) { return !aguaCerca && !llueveEncima; }
inline float secadoTras(float secado, bool sol, float dt) {
    if (sol) secado += dt;
    return secado < 0.0f ? 0.0f : secado;
}
inline bool yaEsLadrillo(float secado) { return secado >= SEGUNDOS_AL_SOL; }

}  // namespace BarroAlSol
