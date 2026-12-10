// ============================================================================
// MATERIA: LA FORMA Y LA FISICA DE UN ITEM SEGUN DE QUE ESTA HECHO
// ============================================================================
// PEDIDO: "crea una tecnologia que haga que los items en la mano y sueltos
// [...] lo que sea sal, polvo, solidos etc tengan sus propias formas y
// fisicas".
//
// Hasta ahora todo item suelto era lo mismo: la silueta de su dibujo con
// grosor, que caia, rebotaba y resbalaba igual fuera un lingote o un punado de
// ceniza. Aqui cada item tiene una CLASE DE MATERIA, y de ella salen dos cosas:
//
//   * SU FORMA (MateriaModelos.h, que genera tools/preparar_materia.py o sale
//     de un GLB de Magnific): un monton el polvo, un racimo de cubos la sal, un
//     canto la roca, una barra el lingote, un guijarro la pepita, un frasco el
//     gas. Encima va la textura de su propio icono.
//   * SU FISICA (fisicaDe): el polvo cae sin rebotar y se desparrama; la sal
//     salta y se para; la roca rueda poco; el lingote pesa y casi no se mueve
//     al pisarlo; la pepita rebota y rueda lejos; el frasco bota.
//
// Los que no tienen clase (herramientas, pencas, tazones, bloques...) siguen
// como estaban.
#pragma once
#include <cstdint>
#include "BlockType.h"
#include "MateriaModelos.h"
#include "Quimica.h"

namespace Materia {

// El orden es el de MateriaModelos.h (CLASES de tools/preparar_materia.py).
enum Clase : int { POLVO = 0, SAL, ROCA, LINGOTE, PEPITA, FRASCO, NINGUNA };

inline Clase claseDe(BlockType t) {
    if (Quimica::enRango(t)) {
        const Quimica::Que q = Quimica::queEs(t);
        if (q.clase == Quimica::NADA || q.forma == Quimica::BLOQUE) return NINGUNA;
        if (q.clase == Quimica::MOLECULA) {
            // Las sustancias calculadas: los liquidos y los gases, en frasco.
            const int est = Quimica::Mol::estadoDe(t), fam = Quimica::Mol::familiaDe(t);
            if (est != Quimica::Mol::SOLIDO) return FRASCO;
            if (Quimica::Mol::esMetalica(fam)) return LINGOTE;
            return (fam == Quimica::Mol::POLIMERO || fam == Quimica::Mol::CERAMICA) ? ROCA : SAL;
        }
        if (q.clase == Quimica::ALEACION || q.clase == Quimica::PROPIA) return LINGOTE;
        if (q.clase == Quimica::EXTRA) {
            // Los 900 del tercer reparto: el polvo, polvo; la pieza, lo que diga su tabla.
            if (q.forma == Quimica::POLVO) return POLVO;
            switch (Quimica::extra(q.n).pieza) {
                case 'P':           return POLVO;
                case 'L': case 'A': return LINGOTE;
                case 'G':           return PEPITA;
                case 'F':           return FRASCO;
                case 'R':           return ROCA;
                default:            return SAL;
            }
        }
        if (q.clase == Quimica::NATURAL) {
            if (q.forma == Quimica::POLVO) return POLVO;
            return (Quimica::natural(q.n).tex == 'C' || Quimica::natural(q.n).tex == 'c') ? SAL : ROCA;
        }
        if (q.hidrato) return SAL;
        if (q.clase == Quimica::ELEMENTO) {
            const Quimica::Tipo tipo = Quimica::elemento(q.a).tipo;
            switch (q.forma) {
                case Quimica::MINERAL: return ROCA;
                case Quimica::PURO:    return tipo == Quimica::METAL ? LINGOTE : (tipo == Quimica::GAS ? FRASCO : SAL);
                case Quimica::POLVO:   return tipo == Quimica::GAS ? FRASCO : POLVO;
                default:               return tipo == Quimica::METAL ? PEPITA : SAL;      // la pepita
            }
        }
        if (q.forma == Quimica::POLVO) return POLVO;
        // Un compuesto en mineral: las sales, en cristales; lo demas, en roca.
        switch (q.b) {
            case Quimica::A_FLUORURO: case Quimica::A_CLORURO: case Quimica::A_BROMURO: case Quimica::A_YODURO:
            case Quimica::A_NITRATO: case Quimica::A_SULFATO: case Quimica::A_BORATO:
            case Quimica::A_ACETATO: case Quimica::A_PERCLORATO: case Quimica::A_CLORATO: case Quimica::A_BROMATO:
            case Quimica::A_YODATO: case Quimica::A_NITRITO: case Quimica::A_TIOSULFATO: case Quimica::A_CITRATO:
            case Quimica::A_TARTRATO: case Quimica::A_SELENIATO: case Quimica::A_FLUOROSILICATO:
                return SAL;
            default:
                return ROCA;
        }
    }
    switch (t) {
        case BLOCK_DIRT_POWDER: case BLOCK_CAL: case BLOCK_CENIZA:
            return POLVO;
        case BLOCK_LINGOTE_COBRE: case BLOCK_LINGOTE_ZINC: case BLOCK_LINGOTE_LATON: case BLOCK_LINGOTE_HIERRO:
        case BLOCK_LINGOTE_ACERO: case BLOCK_ACERO_HEMATITA_MAGNETITA: case BLOCK_ACERO_LIMONITA_HEMATITA:
        case BLOCK_ACERO_LIMONITA_MAGNETITA: case BLOCK_ACERO_MAGNETITA_PIRITA: case BLOCK_ACERO_PIRITA_LIMONITA:
            return LINGOTE;
        case BLOCK_PEDAZO_COBRE:
            return PEPITA;
        case BLOCK_SMITHSONITA: case BLOCK_PIRITA:
            return SAL;
        case BLOCK_COAL_ITEM: case BLOCK_RAW_COPPER: case BLOCK_RAW_ZINC:
        case BLOCK_PEDAZO_GOETHITA: case BLOCK_PEDAZO_HEMATITE: case BLOCK_PEDAZO_LIMONITA: case BLOCK_PEDAZO_MAGNETITA:
        case BLOCK_MINERAL_HIERRO: case BLOCK_MINERAL_ESCANDIO: case BLOCK_MINERAL_TITANIO: case BLOCK_MINERAL_VANADIO:
        case BLOCK_MINERAL_CROMO: case BLOCK_MINERAL_MANGANESO: case BLOCK_MINERAL_COBALTO: case BLOCK_MINERAL_NIQUEL:
            return ROCA;
        default:
            return NINGUNA;
    }
}
inline bool tieneForma(BlockType t) { return claseDe(t) != NINGUNA; }
inline const char* nombreDe(Clase c) {
    switch (c) {
        case POLVO: return "POLVO";
        case SAL: return "SAL";
        case ROCA: return "ROCA";
        case LINGOTE: return "LINGOTE";
        case PEPITA: return "PEPITA";
        case FRASCO: return "FRASCO";
        default: return "NINGUNA";
    }
}

// Cual de las variantes del modelo le toca a este item: siempre la misma.
inline int varianteDe(BlockType t) {
    const uint32_t h = (uint32_t)t * 2654435761u;
    return (int)((h >> 13) % 3u);
}
inline MateriaModelo::Modelo modeloDe(BlockType t) {
    const Clase c = claseDe(t);
    if (c == NINGUNA) return { nullptr, 0, 0.0f };
    return MateriaModelo::modelo((int)c, varianteDe(t));
}
// Lo que mide de ancho, en bloques: una pepita cabe en la mano, un monton de
// polvo se extiende.
inline float anchoDe(Clase c) {
    switch (c) {
        case POLVO:   return 0.52f;
        case SAL:     return 0.36f;
        case ROCA:    return 0.38f;
        case LINGOTE: return 0.50f;
        case PEPITA:  return 0.22f;
        case FRASCO:  return 0.24f;
        default:      return 0.40f;
    }
}

// ---------------------------------------------------------------------------
// LA FISICA
// ---------------------------------------------------------------------------
// Son factores sobre lo que hace un item cualquiera (ItemsTirados.h): 1 = igual.
struct Fisica {
    float rebote = 1.0f;     // lo que bota al caer y contra las paredes (0 = nada)
    float roce = 1.0f;       // lo que lo frena el suelo (menos = resbala o rueda mas)
    float empuje = 1.0f;     // lo que lo mueve quien lo pisa (menos = pesa mas)
    bool seDesparrama = false;   // al caer y al pisarlo se aplana y se extiende
    float gira = 0.0f;       // lo que gira al moverse por el suelo (rueda), grados por bloque
};
inline Fisica fisicaDe(Clase c) {
    switch (c) {
        //                rebote roce  empuje desparrama gira
        case POLVO:   return { 0.0f, 3.0f, 0.6f, true,  0.0f };
        case SAL:     return { 1.3f, 1.0f, 1.0f, false, 60.0f };
        case ROCA:    return { 0.8f, 1.3f, 0.8f, false, 40.0f };
        case LINGOTE: return { 0.3f, 1.8f, 0.35f, false, 0.0f };
        case PEPITA:  return { 1.6f, 0.40f, 1.3f, false, 220.0f };
        case FRASCO:  return { 1.7f, 0.65f, 1.2f, false, 120.0f };
        default:      return {};
    }
}
inline Fisica fisicaDe(BlockType t) { return fisicaDe(claseDe(t)); }

// El polvo: cuanto se aplana (0 = el monton recien hecho, 1 = extendido del
// todo) tras caer con rapidez `caida` (bloques/s, positiva) o al pisarlo.
inline float desparramadoAlCaer(float antes, float caida) {
    float d = antes + 0.045f * (caida > 0.0f ? caida : 0.0f);
    return d > 1.0f ? 1.0f : d;
}
inline float desparramadoAlPisar(float antes, float dt) {
    float d = antes + 2.2f * dt;
    return d > 1.0f ? 1.0f : d;
}
// Lo que mide el monton segun lo aplanado: mas ancho y mas bajo, con el mismo
// volumen (lado^2 * alto = 1).
inline float altoDelMonton(float aplanado) { return 1.0f - 0.72f * aplanado; }
inline float ladoDelMonton(float aplanado) {
    const float a = altoDelMonton(aplanado);
    float l = 1.0f;
    for (int i = 0; i < 6; ++i) l = 0.5f * (l + 1.0f / (a * l));      // raiz de 1/alto
    return l;
}

} // namespace Materia
