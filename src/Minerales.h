#pragma once

#include <cstdint>

#include "BlockType.h"
#include "BloqueCompuesto.h"

// ============================================================================
// ⭐ LOS MINERALES: CRISTALES EN 3D PEGADOS A LA ROCA
// ============================================================================
// PEDIDO: "anade el mineral de carbon, todos los minerales oxidados de hierro,
// pirita y solo esos, y que sean diferentes a antes: que sean cristales en 3D
// incrustados a la piedra aleatoriamente, pero estudia como en la vida real
// aparecen los minerales, en que terrenos aparecen mas o menos y a que
// profundidad son comunes o raros". Y despues: "los minerales no tienes que
// romper el bloque de piedra donde esten; si lo haces te da todos los
// cristales, pero puedes romper cada cristal por separado y dependiendo de que
// tan pequeno o grande te dara diferente cantidad del mineral".
//
// COMO ES
//   Un cristal ocupa SU casilla (la de aire pegada a la roca) y esta agarrado
//   a una cara de la piedra: al suelo, al techo o a una pared. Se pica solo,
//   sin tocar la piedra, y da mas cuanto mas grande es. Si se rompe la piedra
//   que lo sostiene, caen todos los que tenia agarrados, con lo suyo.
//
// LAS SEIS ESPECIES (y solo esas)
//   CARBON      roca organica, no un cristal: terrones negros y angulosos.
//   HEMATITA    oxido de hierro (Fe2O3): rosetas de laminas, gris acero y rojo.
//   MAGNETITA   oxido de hierro (Fe3O4): octaedros negros.
//   GOETHITA    oxido-hidroxido (FeO·OH): haces de agujas pardo oscuro.
//   LIMONITA    oxidos hidratados sin cristalizar: costras y bolas ocres.
//   PIRITA      sulfuro (FeS2): cubos dorados.
//
// DONDE SALE CADA UNA (lo que se sabe de los yacimientos de verdad)
//   CARBON      Se forma en CUENCAS SEDIMENTARIAS: antiguos pantanos y
//               llanuras de inundacion, en mantos. Es de tierras bajas y de
//               cuencas de rio, casi no existe en roca ignea de montana.
//               Somero a medio: los mantos explotables estan a poca hondura.
//   LIMONITA    Es producto de la INTEMPERIE: el agua con oxigeno oxida el
//               hierro cerca de la superficie ("hierro de pantano" en cienagas
//               y orillas, y el "sombrero de hierro" de los filones). La mas
//               superficial de todas; mas en lo humedo, poca en el desierto.
//   GOETHITA    Tambien de la zona de oxidacion, algo mas honda que la
//               limonita (que en buena parte ES goethita mal cristalizada).
//               Humedad y roca partida.
//   HEMATITA    El oxido mas repartido: capas rojas de los climas ARIDOS y
//               formaciones de hierro bandeado. De somera a media hondura;
//               mas en lo seco y en la sierra.
//   MAGNETITA   Mineral de ALTA temperatura: rocas igneas y metamorficas.
//               HONDA y de montana y volcan; rara en la llanura sedimentaria
//               y casi ausente arriba, donde se oxida a hematita.
//   PIRITA      El sulfuro mas comun: filones hidrotermales (sierra) y tambien
//               con el carbon. En la superficie NO aguanta: se oxida a
//               limonita y goethita. Por eso arriba no hay y abajo es comun.
// ============================================================================
namespace Mineral {

using Compuesto::Campo;

// ⭐ ONCE MAS. PEDIDO: "anade estos items de minerales [...] y nuevos
// minerales": cobre, zinc, smithsonita, mena de hierro, escandio, titanio,
// vanadio, cromo, manganeso, cobalto y niquel. Van DETRAS de los seis primeros:
// el numero de la especie viaja en cada cristal ya generado.
enum Especie : uint16_t {
    CARBON = 0, HEMATITA, MAGNETITA, GOETHITA, LIMONITA, PIRITA,
    COBRE, ZINC, SMITHSONITA, HIERRO, ESCANDIO, TITANIO, VANADIO, CROMO, MANGANESO, COBALTO, NIQUEL,
    N_ESPECIES
};
enum Tamano : uint16_t { PEQUENO = 0, MEDIANO, GRANDE, N_TAMANOS };
// A que cara de la roca esta agarrado, dicho por donde le queda la roca.
enum Agarre : uint16_t { SUELO = 0, TECHO, PARED_XN, PARED_XP, PARED_ZN, PARED_ZP, N_AGARRES };

constexpr Campo ESPECIE  = { 0, 3 };
constexpr Campo TAMANO   = { 3, 2 };
constexpr Campo AGARRE   = { 5, 3 };
constexpr Campo VARIANTE = { 8, 2 };   // cual de sus modelos y como va girado
// ⭐ LO QUE DA, DE 1 A 10. PEDIDO: "haz que los minerales suelten dependiendo
// del tamano de sus cristales la cantidad de items, desde 1-10". Cada cristal
// lleva escrita su cantidad, y de ella sale lo que MIDE: el que da 10 es el
// mas grande que hay y el que da 1, una esquirla. Asi se ve antes de picar.
// (0 = un cristal de antes de este campo: da lo de su tamano, 2, 5 u 8.)
constexpr Campo CANTIDAD = { 10, 4 };
// La especie no cabia ya en sus tres bits (eran seis; son diecisiete): los dos
// de arriba van aqui. En los cristales de antes valen 0, asi que se leen igual.
constexpr Campo ESPECIE_ALTA = { 14, 2 };
constexpr int CANTIDAD_MAX = 10;

constexpr int VARIANTES = 4;

inline bool esCristal(BlockType t) {
    return Compuesto::esCompuesto(t) && Compuesto::familiaDe(t) == Compuesto::FAM_CRISTAL_MINERAL;
}
// El tamano (pequeno, mediano, grande) que corresponde a una cantidad, y la
// cantidad tipica de cada tamano.
inline uint16_t tamanoDeCantidad(int cantidad) {
    return cantidad <= 3 ? (uint16_t)PEQUENO : (cantidad <= 6 ? (uint16_t)MEDIANO : (uint16_t)GRANDE);
}
inline int cantidadDeTamano(uint16_t tamano) {
    return tamano == PEQUENO ? 2 : (tamano == MEDIANO ? 5 : 8);
}
// Un cristal que da `cantidad` (1..10): su tamano sale de ella.
inline BlockType crearCon(uint16_t especie, int cantidad, uint16_t agarre, uint16_t variante) {
    if (cantidad < 1) cantidad = 1;
    if (cantidad > CANTIDAD_MAX) cantidad = CANTIDAD_MAX;
    uint16_t e = 0;
    especie = (uint16_t)(especie % N_ESPECIES);
    e = Compuesto::escribir(e, ESPECIE, (uint16_t)(especie & 7u));
    e = Compuesto::escribir(e, ESPECIE_ALTA, (uint16_t)(especie >> 3));
    e = Compuesto::escribir(e, TAMANO, tamanoDeCantidad(cantidad));
    e = Compuesto::escribir(e, AGARRE, (uint16_t)(agarre % N_AGARRES));
    e = Compuesto::escribir(e, VARIANTE, (uint16_t)(variante & 3u));
    e = Compuesto::escribir(e, CANTIDAD, (uint16_t)cantidad);
    return Compuesto::hacer(Compuesto::FAM_CRISTAL_MINERAL, e);
}
// Por su tamano: da lo tipico de ese tamano (2, 5 u 8).
inline BlockType crear(uint16_t especie, uint16_t tamano, uint16_t agarre, uint16_t variante) {
    return crearCon(especie, cantidadDeTamano(tamano < N_TAMANOS ? tamano : (uint16_t)GRANDE), agarre, variante);
}
inline uint16_t especieDe(BlockType t) {
    const uint16_t st = Compuesto::estadoDe(t);
    return (uint16_t)((Compuesto::leer(st, ESPECIE) | (Compuesto::leer(st, ESPECIE_ALTA) << 3)) % N_ESPECIES);
}
inline uint16_t tamanoDe(BlockType t) {
    const uint16_t v = Compuesto::leer(Compuesto::estadoDe(t), TAMANO);
    return v < N_TAMANOS ? v : (uint16_t)GRANDE;
}
inline uint16_t agarreDe(BlockType t) { return (uint16_t)(Compuesto::leer(Compuesto::estadoDe(t), AGARRE) % N_AGARRES); }
inline uint16_t varianteDe(BlockType t) { return Compuesto::leer(Compuesto::estadoDe(t), VARIANTE); }

inline const char* nombreDe(uint16_t especie) {
    switch (especie % N_ESPECIES) {
        case CARBON:    return "CARBON";
        case HEMATITA:  return "HEMATITA";
        case MAGNETITA: return "MAGNETITA";
        case GOETHITA:  return "GOETHITA";
        case LIMONITA:  return "LIMONITA";
        case PIRITA:    return "PIRITA";
        case COBRE:     return "COBRE";
        case ZINC:      return "ZINC";
        case SMITHSONITA: return "SMITHSONITA";
        case HIERRO:    return "HIERRO";
        case ESCANDIO:  return "ESCANDIO";
        case TITANIO:   return "TITANIO";
        case VANADIO:   return "VANADIO";
        case CROMO:     return "CROMO";
        case MANGANESO: return "MANGANESO";
        case COBALTO:   return "COBALTO";
        default:        return "NIQUEL";
    }
}
// Con que modelo se dibuja (los seis de CristalesModelos.h: 0 terrones, 1
// laminas, 2 octaedros, 3 agujas, 4 bolas, 5 cubos), segun como cristaliza:
//   cobre nativo y manganeso (pirolusita), en masas; la mena de hierro y el
//   titanio (ilmenita), en laminas; el cromo (cromita), en octaedros; el
//   escandio (thortveitita) y el vanadio (vanadinita), en prismas; la
//   smithsonita, arrinonada, y el zinc (esfalerita) en bolas; el cobalto
//   (cobaltita) y el niquel (pentlandita), en cubos.
inline int modeloDe(uint16_t especie) {
    switch (especie % N_ESPECIES) {
        case COBRE: case MANGANESO:    return CARBON;
        case HIERRO: case TITANIO:     return HEMATITA;
        case CROMO:                    return MAGNETITA;
        case ESCANDIO: case VANADIO:   return GOETHITA;
        case SMITHSONITA: case ZINC:   return LIMONITA;
        case COBALTO: case NIQUEL:     return PIRITA;
        default:                       return (int)(especie % N_ESPECIES);      // los seis primeros, el suyo
    }
}
// La textura de su cristal (en Textures/Blocks).
inline const char* texturaDe(uint16_t especie) {
    switch (especie % N_ESPECIES) {
        case CARBON:    return "Cristal de carbon.png";
        case HEMATITA:  return "Hematita.png";
        case MAGNETITA: return "Magnetita.png";
        case GOETHITA:  return "Siderita.png";
        case LIMONITA:  return "Limonita.png";
        case PIRITA:    return "Mineral de Pirita 3D.png";
        case COBRE:     return "Cristal Cobre.png";
        case ZINC:      return "Cristal Zinc.png";
        case SMITHSONITA: return "Cristal Smithsonita.png";
        case HIERRO:    return "Cristal Hierro.png";
        case ESCANDIO:  return "Cristal Escandio.png";
        case TITANIO:   return "Cristal Titanio.png";
        case VANADIO:   return "Cristal Vanadio.png";
        case CROMO:     return "Cristal Cromo.png";
        case MANGANESO: return "Cristal Manganeso.png";
        case COBALTO:   return "Cristal Cobalto.png";
        default:        return "Cristal Niquel.png";
    }
}
inline const char* nombreDeCristal(uint16_t especie) {
    switch (especie % N_ESPECIES) {
        case CARBON:    return "MINERAL DE CARBON";
        case HEMATITA:  return "CRISTAL DE HEMATITA";
        case MAGNETITA: return "CRISTAL DE MAGNETITA";
        case GOETHITA:  return "CRISTAL DE GOETHITA";
        case LIMONITA:  return "COSTRA DE LIMONITA";
        case PIRITA:    return "CRISTAL DE PIRITA";
        case COBRE:     return "MINERAL DE COBRE";
        case ZINC:      return "MINERAL DE ZINC";
        case SMITHSONITA: return "CRISTAL DE SMITHSONITA";
        case HIERRO:    return "MINERAL DE HIERRO";
        case ESCANDIO:  return "MINERAL DE ESCANDIO";
        case TITANIO:   return "MINERAL DE TITANIO";
        case VANADIO:   return "MINERAL DE VANADIO";
        case CROMO:     return "MINERAL DE CROMO";
        case MANGANESO: return "MINERAL DE MANGANESO";
        case COBALTO:   return "MINERAL DE COBALTO";
        default:        return "MINERAL DE NIQUEL";
    }
}

// ---------------------------------------------------------------------------
// LO QUE DA AL PICARLO
// ---------------------------------------------------------------------------
inline BlockType itemDe(uint16_t especie) {
    switch (especie % N_ESPECIES) {
        case CARBON:    return BLOCK_COAL_ITEM;
        case HEMATITA:  return BLOCK_PEDAZO_HEMATITE;
        case MAGNETITA: return BLOCK_PEDAZO_MAGNETITA;
        case GOETHITA:  return BLOCK_PEDAZO_GOETHITA;
        case LIMONITA:  return BLOCK_PEDAZO_LIMONITA;
        case PIRITA:    return BLOCK_PIRITA;
        case COBRE:     return BLOCK_RAW_COPPER;
        case ZINC:      return BLOCK_RAW_ZINC;
        case SMITHSONITA: return BLOCK_SMITHSONITA;
        case HIERRO:    return BLOCK_MINERAL_HIERRO;
        case ESCANDIO:  return BLOCK_MINERAL_ESCANDIO;
        case TITANIO:   return BLOCK_MINERAL_TITANIO;
        case VANADIO:   return BLOCK_MINERAL_VANADIO;
        case CROMO:     return BLOCK_MINERAL_CROMO;
        case MANGANESO: return BLOCK_MINERAL_MANGANESO;
        case COBALTO:   return BLOCK_MINERAL_COBALTO;
        default:        return BLOCK_MINERAL_NIQUEL;
    }
}
// Mas cuanto mas grande, de 1 a 10: lo que lleva escrito el cristal (o lo
// tipico de su tamano, si es de los de antes).
inline int cuantoDa(uint16_t tamano) { return cantidadDeTamano(tamano); }
inline int cuantoDa(BlockType t) {
    const int q = (int)Compuesto::leer(Compuesto::estadoDe(t), CANTIDAD);
    if (q >= 1) return q > CANTIDAD_MAX ? CANTIDAD_MAX : q;
    return cantidadDeTamano(tamanoDe(t));
}
// ⭐ LOS MINERALES SE SACAN CON PICO. PEDIDO: "haz que se puedan obtener los
// minerales con un pico de piedra, pedernal y hierro". Con cualquier pico
// (piedra, pedernal, cobre o hierro) un cristal cuesta su `dureza`: de medio
// segundo la esquirla a casi dos el de diez; los de metal, menos. Sin pico
// tambien sale, pero cuesta SIN_PICO veces mas: a mano se arranca, no se pica.
constexpr float SIN_PICO = 6.0f;
// Lo que cuesta picarlo con un pico, en segundos.
inline float dureza(BlockType t) {
    // De 0,5 s la esquirla a 1,8 s el de diez.
    const float porTamano = 0.5f + 0.145f * (float)(cuantoDa(t) - 1);
    return especieDe(t) == CARBON || especieDe(t) == LIMONITA ? porTamano * 0.7f : porTamano;
}

// ---------------------------------------------------------------------------
// SU SITIO EN LA CASILLA
// ---------------------------------------------------------------------------
// Lo que sobresale de la roca y su medio ancho, en bloques.
inline float largoDe(uint16_t tamano) {
    switch (tamano) {
        case PEQUENO: return 0.26f;
        case MEDIANO: return 0.44f;
        default:      return 0.68f;
    }
}
inline float medioAnchoDe(uint16_t tamano) {
    switch (tamano) {
        case PEQUENO: return 0.15f;
        case MEDIANO: return 0.24f;
        default:      return 0.34f;
    }
}
// La casilla de la roca que lo sostiene, vista desde la suya.
inline void rocaDe(uint16_t agarre, int& dx, int& dy, int& dz) {
    dx = dy = dz = 0;
    switch (agarre % N_AGARRES) {
        case SUELO:    dy = -1; break;
        case TECHO:    dy = 1; break;
        case PARED_XN: dx = -1; break;
        case PARED_XP: dx = 1; break;
        case PARED_ZN: dz = -1; break;
        default:       dz = 1; break;
    }
}
// El agarre de un cristal que esta en la casilla (dx,dy,dz) vista desde la
// roca: el contrario.
inline uint16_t agarreHacia(int dx, int dy, int dz) {
    if (dy > 0) return SUELO;       // el cristal esta encima de la roca
    if (dy < 0) return TECHO;
    if (dx > 0) return PARED_XN;
    if (dx < 0) return PARED_XP;
    if (dz > 0) return PARED_ZN;
    return PARED_ZP;
}
// Lo que mide ESTE cristal, segun lo que da: de la esquirla (1) al mas grande (10).
// PEDIDO: "haz mucho mas grandes las hitboxes y tamanos de los cristales". El
// mas chico mide ya media casilla y el de diez la llena entera (antes iban de
// 0,20 a 0,70 de largo y de 0,24 a 0,69 de ancho). No pasan de la casilla
// porque la mirada los busca casilla a casilla.
inline float largoDeCristal(BlockType t) { return 0.50f + 0.055f * (float)(cuantoDa(t) - 1); }       // 0,50 .. 0,995
inline float medioAnchoDeCristal(BlockType t) { return 0.27f + 0.025f * (float)(cuantoDa(t) - 1); }  // 0,27 .. 0,495
struct Caja { float x0, y0, z0, x1, y1, z1; };
// La caja para apuntarle y picarlo: pegada a su cara de roca.
inline Caja cajaDe(BlockType t) {
    const float L = largoDeCristal(t), w = medioAnchoDeCristal(t);
    Caja c = { 0.5f - w, 0.5f - w, 0.5f - w, 0.5f + w, 0.5f + w, 0.5f + w };
    switch (agarreDe(t)) {
        case SUELO:    c.y0 = 0.0f; c.y1 = L; break;
        case TECHO:    c.y1 = 1.0f; c.y0 = 1.0f - L; break;
        case PARED_XN: c.x0 = 0.0f; c.x1 = L; break;
        case PARED_XP: c.x1 = 1.0f; c.x0 = 1.0f - L; break;
        case PARED_ZN: c.z0 = 0.0f; c.z1 = L; break;
        default:       c.z1 = 1.0f; c.z0 = 1.0f - L; break;
    }
    return c;
}
// Del espacio del modelo (la base en y = 0, centrada; crece hacia +y, todo en
// -0,5..0,5 de ancho y 0..1 de alto) al de la casilla, segun el agarre, el
// tamano y el giro de su variante.
inline void aLaCasilla(BlockType t, float mx, float my, float mz, float& x, float& y, float& z) {
    const float L = largoDeCristal(t), w = 2.0f * medioAnchoDeCristal(t);
    // Girado sobre su eje: cuatro posturas.
    const uint16_t g = (uint16_t)(varianteDe(t) & 3u);
    float ax = mx, az = mz;
    if (g == 1) { ax = -mz; az = mx; }
    else if (g == 2) { ax = -mx; az = -mz; }
    else if (g == 3) { ax = mz; az = -mx; }
    const float a = ax * w, b = az * w, h = my * L;
    switch (agarreDe(t)) {
        case SUELO:    x = 0.5f + a; y = h;        z = 0.5f + b; break;
        case TECHO:    x = 0.5f + a; y = 1.0f - h; z = 0.5f - b; break;
        case PARED_XN: x = h;        y = 0.5f + a; z = 0.5f + b; break;
        case PARED_XP: x = 1.0f - h; y = 0.5f + a; z = 0.5f - b; break;
        case PARED_ZN: x = 0.5f + b; y = 0.5f + a; z = h;        break;
        default:       x = 0.5f - b; y = 0.5f + a; z = 1.0f - h; break;
    }
}

// ---------------------------------------------------------------------------
// DONDE APARECE: EL TERRENO Y LA PROFUNDIDAD
// ---------------------------------------------------------------------------
struct Terreno {
    bool sierra = false;    // montana, risco o volcan: roca ignea y partida
    bool arido = false;     // desierto
    bool humedo = false;    // cauce de rio, orilla, bosque
    bool cuenca = false;    // llanura: la cuenca sedimentaria
};

// Un trapecio: 0 fuera de [a,d], 1 entre b y c, y rampas entre medias.
inline float trapecio(float x, float a, float b, float c, float d) {
    if (x < a || x > d) return 0.0f;
    if (x < b) return b > a ? (x - a) / (b - a) : 1.0f;
    if (x > c) return d > c ? (d - x) / (d - c) : 1.0f;
    return 1.0f;
}

// Lo comun que es esa especie a `hondura` bloques bajo la superficie (0 = a
// flor de tierra) en ese terreno. 0 = no sale; 1 = lo normal en su mejor sitio.
inline float abundancia(uint16_t especie, int hondura, const Terreno& t) {
    const float h = (float)(hondura < 0 ? 0 : hondura);
    float p = 0.0f, k = 1.0f;
    switch (especie % N_ESPECIES) {
        case CARBON:
            p = 1.00f * trapecio(h, 3.0f, 8.0f, 40.0f, 70.0f);
            if (t.cuenca) k *= 1.6f;
            if (t.humedo) k *= 1.4f;
            if (t.sierra) k *= 0.35f;
            if (t.arido) k *= 0.8f;
            break;
        case LIMONITA:
            p = 0.65f * trapecio(h, 0.0f, 0.0f, 8.0f, 16.0f);
            if (t.humedo) k *= 2.0f;
            if (t.arido) k *= 0.5f;
            break;
        case GOETHITA:
            p = 0.60f * trapecio(h, 0.0f, 2.0f, 18.0f, 30.0f);
            if (t.humedo) k *= 1.5f;
            if (t.sierra) k *= 1.2f;
            if (t.arido) k *= 0.7f;
            break;
        case HEMATITA:
            p = 0.70f * trapecio(h, 2.0f, 10.0f, 45.0f, 80.0f);
            if (t.arido) k *= 1.6f;
            if (t.sierra) k *= 1.3f;
            break;
        case MAGNETITA:
            p = 0.45f * trapecio(h, 25.0f, 45.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.8f;
            if (t.cuenca) k *= 0.5f;
            break;
        case PIRITA:
            p = 0.50f * trapecio(h, 12.0f, 25.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.4f;
            if (t.cuenca) k *= 1.1f;     // la que acompana al carbon
            break;
        // ---------------------------------------------------------------
        // LOS ONCE NUEVOS (como salen de verdad)
        // ---------------------------------------------------------------
        // COBRE: filones hidrotermales y su zona de oxidacion (de ahi el
        // verde de la malaquita). Medio; mas en la sierra y en lo arido.
        case COBRE:
            p = 0.45f * trapecio(h, 5.0f, 15.0f, 50.0f, 85.0f);
            if (t.sierra) k *= 1.5f;
            if (t.arido) k *= 1.3f;
            break;
        // ZINC (esfalerita): sulfuro de filon, con el plomo y la pirita.
        // Medio a hondo; de sierra.
        case ZINC:
            p = 0.35f * trapecio(h, 15.0f, 30.0f, 90.0f, 140.0f);
            if (t.sierra) k *= 1.5f;
            break;
        // SMITHSONITA: lo que queda del zinc al oxidarse cerca de la
        // superficie, sobre todo en caliza y clima seco. Somera.
        case SMITHSONITA:
            p = 0.30f * trapecio(h, 2.0f, 6.0f, 25.0f, 40.0f);
            if (t.arido) k *= 1.5f;
            if (t.sierra) k *= 1.2f;
            break;
        // HIERRO (mena): el mineral de hierro de toda la vida, en capas; de
        // todas partes y a casi cualquier hondura.
        case HIERRO:
            p = 0.50f * trapecio(h, 5.0f, 15.0f, 60.0f, 110.0f);
            break;
        // ESCANDIO: rarisimo; pegmatitas de granito. Hondo y de sierra.
        case ESCANDIO:
            p = 0.07f * trapecio(h, 40.0f, 60.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 2.0f;
            if (t.cuenca) k *= 0.5f;
            break;
        // TITANIO (ilmenita, rutilo): roca ignea. Medio a hondo; de sierra.
        case TITANIO:
            p = 0.20f * trapecio(h, 20.0f, 40.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.6f;
            break;
        // VANADIO (vanadinita): zona de oxidacion de filones en clima ARIDO.
        // Somero, y casi solo en el desierto.
        case VANADIO:
            p = 0.12f * trapecio(h, 3.0f, 8.0f, 30.0f, 50.0f);
            if (t.arido) k *= 2.2f;
            if (t.humedo) k *= 0.4f;
            break;
        // CROMO (cromita): rocas ultramaficas, del fondo. Muy hondo.
        case CROMO:
            p = 0.14f * trapecio(h, 50.0f, 70.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.8f;
            break;
        // MANGANESO (pirolusita): sedimentario y de oxidacion; costras
        // negras. Somero a medio; cuencas y humedad.
        case MANGANESO:
            p = 0.28f * trapecio(h, 3.0f, 10.0f, 40.0f, 70.0f);
            if (t.cuenca) k *= 1.4f;
            if (t.humedo) k *= 1.3f;
            break;
        // COBALTO: filones hidrotermales hondos, con el niquel. Escaso.
        case COBALTO:
            p = 0.11f * trapecio(h, 35.0f, 55.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.6f;
            break;
        default:    // NIQUEL: magmatico, del fondo.
            p = 0.13f * trapecio(h, 45.0f, 65.0f, 1000.0f, 1000.0f);
            if (t.sierra) k *= 1.7f;
            break;
    }
    return p * k;
}

// (Medido: con 0,030 y 0,0016 salian unos 340 cristales por chunk, y dibujar
// tantos atascaba la carga del mundo; con 0,0045 aun eran 50 y el juego se
// trababa al andar. Con estos quedan unos veinte.)
//
// LA PUERTA: la generacion no mira las seis caras de CADA piedra del chunk
// (eran de 2 a 6 ms por chunk): solo las de una de cada PUERTA_CARAS, y la
// densidad se multiplica por lo mismo, asi que sale la misma cantidad.
constexpr uint32_t PUERTA_CARAS = 8u;
constexpr uint32_t PUERTA_BOLSADA = 64u;
// Cuantas caras de roca a la vista llevan cristal cuando la abundancia suma 1,
// y cuantas piedras macizas esconden uno dentro (una bolsada).
constexpr float POR_CARA = 0.0018f;
constexpr float POR_BOLSADA = 0.00012f;

inline uint32_t revolver(uint32_t h) {
    h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;
    return h;
}
inline uint32_t dado(int x, int y, int z, uint32_t semilla, uint32_t sal) {
    return revolver((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u ^
                    semilla * 2654435761u ^ sal);
}

// ¿Que especie sale aqui? N_ESPECIES si ninguna. `azar` reparte (un dado de 32
// bits); `densidad` es POR_CARA o POR_BOLSADA.
inline uint16_t especieAqui(int hondura, const Terreno& t, uint32_t azar, float densidad) {
    float w[N_ESPECIES];
    float total = 0.0f;
    for (int e = 0; e < (int)N_ESPECIES; ++e) {
        w[e] = abundancia((uint16_t)e, hondura, t);
        total += w[e];
    }
    if (total <= 0.0f) return N_ESPECIES;
    const float u = (float)(azar & 0xFFFFFFu) / 16777216.0f;      // 0..1
    float sale = total * densidad;
    if (sale > 1.0f) sale = 1.0f;
    if (u >= sale) return N_ESPECIES;
    // Dentro de lo que sale, a cada una su parte.
    float r = u / sale * total;
    for (int e = 0; e < (int)N_ESPECIES; ++e) {
        if (r < w[e]) return (uint16_t)e;
        r -= w[e];
    }
    return (uint16_t)(N_ESPECIES - 1);
}
// Cuanto da el que nace aqui, de 1 a 10: la mayoria poco, y el de diez es raro
// (18, 17, 15, 12, 10, 8, 7, 6, 4 y 3 de cada cien).
inline int cantidadAlAzar(uint32_t azar) {
    static const uint8_t HASTA[10] = { 18, 35, 50, 62, 72, 80, 87, 93, 97, 100 };
    const uint32_t d = (azar >> 8) % 100u;
    for (int q = 0; q < 10; ++q) if (d < HASTA[q]) return q + 1;
    return 10;
}
// El tamano: la mayoria pequenos, pocos grandes.
inline uint16_t tamanoAlAzar(uint32_t azar) {
    const uint32_t d = (azar >> 8) % 100u;
    return d < 55u ? (uint16_t)PEQUENO : (d < 87u ? (uint16_t)MEDIANO : (uint16_t)GRANDE);
}

}  // namespace Mineral
