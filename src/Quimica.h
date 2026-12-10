// ============================================================================
// QUIMICA: LOS 5000 ITEMS Y BLOQUES DE LOS ELEMENTOS Y SUS COMPUESTOS
// ============================================================================
// PEDIDO: "crea 5000 items y bloques [...] para cada metal y combinaciones de
// ellos, o sea, minerales hechos en compuestos, y de todos los elementos
// excepto los nobles, los sinteticos", y despues: "me refiero a elementos de
// oxidos, yoduros, cloruros etc, todos los compuestos quimicos reales".
//
// QUE HAY (5000 justos, ver el static_assert del final):
//
//   * Los 84 ELEMENTOS naturales (del hidrogeno al uranio, sin los seis gases
//     nobles y sin tecnecio ni prometio, que son sinteticos), cada uno en
//     cinco formas: mineral, puro (lingote si es metal), polvo, pepita y
//     bloque. 420.
//   * Los COMPUESTOS: 64 metales y metaloides por 20 aniones (oxido, sulfuro,
//     fluoruro, cloruro, bromuro, yoduro, hidroxido, carbonato, sulfato,
//     nitrato, fosfato, silicato, seleniuro, telururo, nitruro, carburo,
//     hidruro, arseniato, borato y cromato), menos los que no existen (ver
//     existe()), cada uno en tres formas: mineral, polvo y bloque. 3606.
//   * Las ALEACIONES de dos metales, en lingote y en bloque. 974.
//
// POR QUE NO ESTAN EN EL ENUM BlockType: serian 5000 lineas y 5000 `case` en
// cada tabla. Viven en un RANGO propio de IDs (como las celdas mixtas y los
// bloques compuestos) y todo --nombre, color, forma-- se CALCULA del numero.
//
// ⚠️ EL NUMERO DE CADA COSA VIAJA EN LOS MUNDOS GUARDADOS. Las tablas de
// elementos, cationes, aniones y metales de aleacion NO se reordenan ni se
// les quita nada: cambiaria que es cada bloque ya colocado.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include "BlockType.h"
#include "QuimicaTablas.h"
#include "QuimicaReparto900.h"

namespace Quimica {

// El rango. Detras de las celdas mixtas (acaban en 29224) y delante de los
// bloques compuestos (100000).
constexpr int BASE = 40000;
static_assert(BASE > BLOCK_MIXTO_FIN, "La quimica pisa a las celdas mixtas");

// ---------------------------------------------------------------------------
// LOS ELEMENTOS
// ---------------------------------------------------------------------------
enum Tipo : uint8_t { METAL = 0, METALOIDE, NO_METAL, GAS };
// Lo comun que es en la corteza: de 4 (hierro, aluminio, calcio) a 1 (oro,
// tierras raras). 0 = no forma menas (los gases, los radiactivos de traza).
struct Elemento {
    const char* simbolo;
    const char* nombre;
    uint8_t r, g, b;        // el color de su mineral
    Tipo tipo;
    uint8_t abundancia;
};
constexpr int N_ELEMENTOS = 84;
inline const Elemento& elemento(int i) {
    static const Elemento E[N_ELEMENTOS] = {
        { "H",  "HIDROGENO",    205, 225, 245, GAS,       0 },
        { "Li", "LITIO",        215, 205, 210, METAL,     2 },
        { "Be", "BERILIO",      150, 190, 160, METAL,     1 },
        { "B",  "BORO",         110,  85,  70, METALOIDE, 2 },
        { "C",  "CARBONO",       45,  45,  50, NO_METAL,  3 },
        { "N",  "NITROGENO",    170, 190, 240, GAS,       0 },
        { "O",  "OXIGENO",      160, 205, 245, GAS,       0 },
        { "F",  "FLUOR",        215, 235, 150, GAS,       0 },
        { "Na", "SODIO",        235, 225, 200, METAL,     4 },
        { "Mg", "MAGNESIO",     205, 210, 200, METAL,     4 },
        { "Al", "ALUMINIO",     200, 205, 215, METAL,     4 },
        { "Si", "SILICIO",      120, 125, 140, METALOIDE, 4 },
        { "P",  "FOSFORO",      200,  90,  60, NO_METAL,  3 },
        { "S",  "AZUFRE",       235, 215,  60, NO_METAL,  3 },
        { "Cl", "CLORO",        175, 225, 120, GAS,       0 },
        { "K",  "POTASIO",      215, 200, 220, METAL,     4 },
        { "Ca", "CALCIO",       235, 232, 220, METAL,     4 },
        { "Sc", "ESCANDIO",     190, 195, 185, METAL,     1 },
        { "Ti", "TITANIO",      150, 155, 170, METAL,     3 },
        { "V",  "VANADIO",      125, 110, 150, METAL,     2 },
        { "Cr", "CROMO",         70, 150, 110, METAL,     2 },
        { "Mn", "MANGANESO",    150,  95, 130, METAL,     3 },
        { "Fe", "HIERRO",       165,  85,  60, METAL,     4 },
        { "Co", "COBALTO",       55,  85, 190, METAL,     2 },
        { "Ni", "NIQUEL",       110, 170, 110, METAL,     2 },
        { "Cu", "COBRE",        200, 115,  70, METAL,     3 },
        { "Zn", "ZINC",         155, 175, 185, METAL,     3 },
        { "Ga", "GALIO",        175, 190, 215, METAL,     1 },
        { "Ge", "GERMANIO",     140, 150, 150, METALOIDE, 1 },
        { "As", "ARSENICO",     130, 140, 120, METALOIDE, 2 },
        { "Se", "SELENIO",      160,  70,  65, NO_METAL,  1 },
        { "Br", "BROMO",        160,  60,  30, GAS,       0 },
        { "Rb", "RUBIDIO",      200, 170, 190, METAL,     1 },
        { "Sr", "ESTRONCIO",    225, 215, 170, METAL,     2 },
        { "Y",  "ITRIO",        180, 200, 205, METAL,     1 },
        { "Zr", "CIRCONIO",     185, 170, 150, METAL,     2 },
        { "Nb", "NIOBIO",       120, 150, 185, METAL,     1 },
        { "Mo", "MOLIBDENO",    115, 130, 150, METAL,     1 },
        { "Ru", "RUTENIO",      140, 145, 155, METAL,     1 },
        { "Rh", "RODIO",        200, 195, 200, METAL,     1 },
        { "Pd", "PALADIO",      195, 195, 185, METAL,     1 },
        { "Ag", "PLATA",        215, 218, 225, METAL,     1 },
        { "Cd", "CADMIO",       225, 190,  70, METAL,     1 },
        { "In", "INDIO",        170, 165, 200, METAL,     1 },
        { "Sn", "ESTANO",       175, 170, 160, METAL,     2 },
        { "Sb", "ANTIMONIO",    150, 155, 175, METALOIDE, 1 },
        { "Te", "TELURIO",      165, 150, 120, METALOIDE, 1 },
        { "I",  "YODO",          95,  55, 125, NO_METAL,  1 },
        { "Cs", "CESIO",        225, 200, 130, METAL,     1 },
        { "Ba", "BARIO",        215, 225, 190, METAL,     3 },
        { "La", "LANTANO",      200, 190, 170, METAL,     1 },
        { "Ce", "CERIO",        220, 195, 130, METAL,     1 },
        { "Pr", "PRASEODIMIO",  150, 200, 120, METAL,     1 },
        { "Nd", "NEODIMIO",     185, 140, 200, METAL,     1 },
        { "Sm", "SAMARIO",      220, 205, 150, METAL,     1 },
        { "Eu", "EUROPIO",      225, 180, 190, METAL,     1 },
        { "Gd", "GADOLINIO",    185, 195, 200, METAL,     1 },
        { "Tb", "TERBIO",       150, 210, 170, METAL,     1 },
        { "Dy", "DISPROSIO",    205, 215, 140, METAL,     1 },
        { "Ho", "HOLMIO",       230, 190, 150, METAL,     1 },
        { "Er", "ERBIO",        230, 160, 185, METAL,     1 },
        { "Tm", "TULIO",        160, 215, 190, METAL,     1 },
        { "Yb", "ITERBIO",      200, 205, 180, METAL,     1 },
        { "Lu", "LUTECIO",      180, 185, 195, METAL,     1 },
        { "Hf", "HAFNIO",       150, 160, 175, METAL,     1 },
        { "Ta", "TANTALO",      110, 120, 150, METAL,     1 },
        { "W",  "TUNGSTENO",     95, 100, 110, METAL,     1 },
        { "Re", "RENIO",        135, 140, 150, METAL,     1 },
        { "Os", "OSMIO",        120, 140, 170, METAL,     1 },
        { "Ir", "IRIDIO",       205, 205, 195, METAL,     1 },
        { "Pt", "PLATINO",      210, 212, 215, METAL,     1 },
        { "Au", "ORO",          235, 190,  50, METAL,     1 },
        { "Hg", "MERCURIO",     190,  60,  50, METAL,     1 },
        { "Tl", "TALIO",        140, 130, 145, METAL,     1 },
        { "Pb", "PLOMO",         95, 100, 115, METAL,     2 },
        { "Bi", "BISMUTO",      200, 150, 190, METAL,     1 },
        { "Po", "POLONIO",      130, 150, 120, METAL,     0 },
        { "At", "ASTATO",        90,  80,  90, METALOIDE, 0 },
        { "Fr", "FRANCIO",      170, 130, 110, METAL,     0 },
        { "Ra", "RADIO",        150, 220, 170, METAL,     0 },
        { "Ac", "ACTINIO",      140, 190, 220, METAL,     0 },
        { "Th", "TORIO",        120, 130, 110, METAL,     1 },
        { "Pa", "PROTACTINIO",  130, 160, 150, METAL,     0 },
        { "U",  "URANIO",       185, 205,  60, METAL,     1 },
    };
    return E[i < 0 ? 0 : (i >= N_ELEMENTOS ? N_ELEMENTOS - 1 : i)];
}
// Los indices que hacen falta por nombre (la posicion en la tabla de arriba).
enum : int {
    E_H = 0, E_C = 4, E_N = 5, E_O = 6, E_F = 7, E_S = 13, E_CL = 14, E_SE = 30, E_BR = 31,
    E_TE = 46, E_I = 47, E_HG = 72
};

// ---------------------------------------------------------------------------
// LOS COMPUESTOS: CATION x ANION
// ---------------------------------------------------------------------------
// Los 64 que hacen de cation: los metales y tres metaloides (germanio,
// arsenico, antimonio). Fuera, los radiactivos de traza.
constexpr int N_CATIONES = 64;
inline int cation(int i) {
    static const uint8_t C[N_CATIONES] = {
        1, 2, 8, 9, 10, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,      // Li .. As
        32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45,                          // Rb .. Sb
        48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,                  // Cs .. Lu
        64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75,                                  // Hf .. Bi
        81, 83                                                                           // Th, U
    };
    return C[i < 0 ? 0 : (i >= N_CATIONES ? N_CATIONES - 1 : i)];
}
struct Anion {
    const char* nombre;
    uint8_t r, g, b;
    uint8_t peso;       // cuanto manda su color sobre el del metal, de 0 a 100
    int8_t elemento;    // el elemento con el que se hace en el horno (-1 = no es binario)
    bool mena;          // sale en la roca
    bool noble = false; // (los del segundo reparto) lo forman tambien los metales nobles
};
// Los 20 del primer reparto (los 5000) y los 44 que vinieron despues, con la
// lista del cobre: fosfuros, acetatos, cianuros, percloratos, molibdatos...
constexpr int N_ANIONES = 20;
constexpr int N_ANIONES2 = 100;                             // el SITIO que tienen en el rango (sobra, para lo que venga)
constexpr int N_ANIONES_TODOS = N_ANIONES + N_ANIONES2;     // idem, contando los 20 primeros
constexpr int N_ANIONES_HAY = 102;                          // los que hay de verdad (los nuevos se anaden al final)
enum : int { A_OXIDO = 0, A_SULFURO, A_FLUORURO, A_CLORURO, A_BROMURO, A_YODURO, A_HIDROXIDO,
             A_CARBONATO, A_SULFATO, A_NITRATO, A_FOSFATO, A_SILICATO, A_SELENIURO, A_TELURURO,
             A_NITRURO, A_CARBURO, A_HIDRURO, A_ARSENIATO, A_BORATO, A_CROMATO,
             A_FOSFURO, A_ARSENIURO, A_ANTIMONIURO, A_SILICIURO, A_BORURO, A_PEROXIDO, A_ACETATO, A_OXALATO,
             A_CIANURO, A_TIOCIANATO, A_PERCLORATO, A_CLORATO, A_BROMATO, A_YODATO, A_MOLIBDATO, A_TUNGSTATO,
             A_SELENIATO, A_SELENITO, A_PIROFOSFATO, A_METABORATO, A_SULFITO, A_NITRITO, A_HIPOCLORITO,
             A_PERMANGANATO, A_DICROMATO, A_VANADATO, A_TITANATO, A_ALUMINATO, A_BICARBONATO, A_BISULFATO,
             A_TIOSULFATO, A_FORMIATO, A_CITRATO, A_TARTRATO, A_ESTEARATO, A_AZIDA, A_AMIDA, A_FERROCIANURO,
             A_ARSENITO, A_ANTIMONIATO, A_NIOBATO, A_TANTALATO, A_ESTANNATO, A_FLUOROSILICATO,
             // con las listas del hierro y del zinc
             A_FERRATO, A_OXICLORURO, A_OXIBROMURO, A_SULFATO_BASICO, A_CARBONATO_BASICO, A_NITRATO_BASICO,
             A_CARBONILO, A_FERRICIANURO, A_HIDROGENOFOSFATO, A_DIHIDROGENOFOSFATO, A_PIROVANADATO,
             A_HIDROGENOSULFURO, A_DITIONATO, A_PERSULFATO, A_BENZOATO, A_LACTATO, A_GLUCONATO, A_PALMITATO,
             A_LAURATO, A_OLEATO, A_SALICILATO, A_ACETILACETONATO, A_DISULFURO, A_CROMITO, A_FERRITO, A_ZINCATO,
             A_METASILICATO, A_OXIHIDROXIDO,
             // con la lista del estano
             A_ESTANNITO, A_TIOESTANNATO, A_HIDROXIESTANNATO, A_CLOROESTANNATO, A_FLUOROESTANNATO,
             A_BROMOESTANNATO, A_YODOESTANNATO, A_ESTANNURO, A_OXIFLUORURO, A_TIOFOSFATO };
static_assert(A_FOSFURO == N_ANIONES && A_FLUOROSILICATO == 63 && A_OXIHIDROXIDO == 91 && A_TIOFOSFATO == N_ANIONES_HAY - 1, "Los aniones no cuadran");
inline const Anion& anion(int i) {
    static const Anion A[N_ANIONES_HAY] = {
        { "OXIDO",     120,  60,  45, 35, E_O,  true  },
        { "SULFURO",    85,  80,  60, 50, E_S,  true  },
        { "FLUORURO",  200, 175, 235, 55, E_F,  true  },
        { "CLORURO",   235, 240, 230, 60, E_CL, true  },
        { "BROMURO",   235, 200, 160, 55, E_BR, false },
        { "YODURO",    225, 190,  90, 50, E_I,  false },
        { "HIDROXIDO", 215, 225, 215, 50, -1,   true  },
        { "CARBONATO", 235, 225, 195, 50, -1,   true  },
        { "SULFATO",   200, 225, 240, 50, -1,   true  },
        { "NITRATO",   240, 240, 240, 55, -1,   false },
        { "FOSFATO",   120, 185, 140, 45, -1,   true  },
        { "SILICATO",  130, 150, 125, 45, -1,   true  },
        { "SELENIURO", 130,  80,  85, 50, E_SE, false },
        { "TELURURO",  140, 145, 160, 50, E_TE, true  },
        { "NITRURO",    70,  85, 120, 50, E_N,  false },
        { "CARBURO",    50,  50,  55, 60, E_C,  false },
        { "HIDRURO",   190, 195, 200, 50, E_H,  false },
        { "ARSENIATO", 110, 175,  95, 45, -1,   true  },
        { "BORATO",    235, 235, 225, 55, -1,   true  },
        { "CROMATO",   240, 150,  30, 60, -1,   true  },
        // ---- el segundo reparto (no se reordena: el puesto viaja en los mundos) ----
        { "FOSFURO",         90,  85,  95, 50, 12, false, true  },
        { "ARSENIURO",      170, 170, 175, 50, 29, true,  true  },
        { "ANTIMONIURO",    160, 165, 180, 50, 45, true,  true  },
        { "SILICIURO",      100, 105, 120, 50, 11, false, true  },
        { "BORURO",          80,  70,  65, 55, 3,  false, true  },
        { "PEROXIDO",       240, 235, 200, 45, -1, false, false },
        { "ACETATO",        225, 235, 225, 45, -1, false, false },
        { "OXALATO",        230, 225, 205, 50, -1, false, false },
        { "CIANURO",        230, 230, 215, 50, -1, false, true  },
        { "TIOCIANATO",     235, 225, 190, 50, -1, false, false },
        { "PERCLORATO",     235, 240, 245, 55, -1, false, false },
        { "CLORATO",        230, 240, 220, 55, -1, false, false },
        { "BROMATO",        240, 225, 200, 55, -1, false, false },
        { "YODATO",         235, 220, 225, 55, -1, false, false },
        { "MOLIBDATO",      235, 200,  90, 55, -1, true,  false },
        { "TUNGSTATO",      225, 215, 160, 55, -1, true,  false },
        { "SELENIATO",      215, 225, 235, 50, -1, false, false },
        { "SELENITO",       225, 200, 200, 50, -1, false, false },
        { "PIROFOSFATO",    150, 200, 170, 45, -1, false, false },
        { "METABORATO",     225, 235, 230, 55, -1, false, false },
        { "SULFITO",        225, 230, 205, 50, -1, false, false },
        { "NITRITO",        240, 235, 200, 55, -1, false, false },
        { "HIPOCLORITO",    215, 240, 200, 55, -1, false, false },
        { "PERMANGANATO",   110,  30, 110, 70, -1, false, false },
        { "DICROMATO",      235, 100,  25, 65, -1, false, false },
        { "VANADATO",       200,  90,  40, 55, -1, true,  false },
        { "TITANATO",        90,  80,  90, 50, -1, true,  false },
        { "ALUMINATO",      120, 140, 160, 45, -1, true,  false },
        { "BICARBONATO",    240, 238, 228, 55, -1, false, false },
        { "BISULFATO",      220, 230, 235, 50, -1, false, false },
        { "TIOSULFATO",     230, 235, 215, 50, -1, false, false },
        { "FORMIATO",       230, 230, 220, 45, -1, false, false },
        { "CITRATO",        240, 235, 205, 50, -1, false, false },
        { "TARTRATO",       235, 225, 215, 50, -1, false, false },
        { "ESTEARATO",      240, 235, 220, 60, -1, false, false },
        { "AZIDA",          220, 225, 235, 50, -1, false, false },
        { "AMIDA",          215, 215, 200, 50, -1, false, false },
        { "FERROCIANURO",    40,  60, 150, 65, -1, false, false },
        { "ARSENITO",       140, 190, 110, 50, -1, false, false },
        { "ANTIMONIATO",    220, 200, 140, 50, -1, true,  false },
        { "NIOBATO",         80,  90, 110, 50, -1, true,  false },
        { "TANTALATO",       70,  65,  75, 50, -1, true,  false },
        { "ESTANNATO",      200, 195, 180, 50, -1, false, false },
        { "FLUOROSILICATO", 215, 225, 240, 55, -1, false, false },
        { "FERRATO",            110,  30,  70, 65, -1, false, false },
        { "OXICLORURO",         150,  90,  60, 45, -1, false, false },
        { "OXIBROMURO",         160, 100,  60, 45, -1, false, false },
        { "SULFATO BASICO",     200, 200, 150, 45, -1, true,  false },
        { "CARBONATO BASICO",   150, 200, 160, 45, -1, true,  false },
        { "NITRATO BASICO",     225, 230, 215, 50, -1, false, false },
        { "CARBONILO",          230, 200,  90, 50, -1, false, false },
        { "FERRICIANURO",       200,  60,  30, 65, -1, false, false },
        { "HIDROGENOFOSFATO",   200, 220, 200, 50, -1, false, false },
        { "DIHIDROGENOFOSFATO", 225, 235, 225, 50, -1, false, false },
        { "PIROVANADATO",       210, 150,  50, 55, -1, false, false },
        { "HIDROGENOSULFURO",   190, 190, 120, 50, -1, false, false },
        { "DITIONATO",          225, 230, 225, 50, -1, false, false },
        { "PERSULFATO",         235, 240, 235, 55, -1, false, false },
        { "BENZOATO",           235, 230, 215, 50, -1, false, false },
        { "LACTATO",            240, 238, 225, 50, -1, false, false },
        { "GLUCONATO",          238, 232, 215, 50, -1, false, false },
        { "PALMITATO",          240, 236, 222, 60, -1, false, false },
        { "LAURATO",            242, 238, 226, 60, -1, false, false },
        { "OLEATO",             235, 220, 170, 60, -1, false, false },
        { "SALICILATO",         235, 225, 225, 50, -1, false, false },
        { "ACETILACETONATO",    220, 200, 170, 45, -1, false, false },
        { "DISULFURO",          190, 170,  90, 55, -1, true,  false },
        { "CROMITO",             60,  55,  50, 55, -1, true,  false },
        { "FERRITO",             70,  45,  40, 55, -1, true,  false },
        { "ZINCATO",            205, 210, 215, 50, -1, false, false },
        { "METASILICATO",       150, 165, 150, 45, -1, true,  false },
        { "OXIHIDROXIDO",       150,  95,  45, 50, -1, true,  false },
        { "ESTANNITO",          190, 185, 170, 50, -1, false, false },
        { "TIOESTANNATO",       200, 170,  70, 55, -1, false, false },
        { "HIDROXIESTANNATO",   225, 225, 215, 50, -1, true,  false },
        { "CLOROESTANNATO",     230, 235, 225, 55, -1, false, false },
        { "FLUOROESTANNATO",    220, 225, 240, 55, -1, false, false },
        { "BROMOESTANNATO",     230, 200, 150, 55, -1, false, false },
        { "YODOESTANNATO",       60,  45,  60, 60, -1, false, false },
        { "ESTANNURO",          175, 175, 170, 50, 44, false, true  },
        { "OXIFLUORURO",        215, 220, 200, 45, -1, false, false },
        { "TIOFOSFATO",         215, 190,  90, 50, -1, false, false },
    };
    return A[i < 0 ? 0 : (i >= N_ANIONES_HAY ? N_ANIONES_HAY - 1 : i)];
}
// Los elementos que lleva cada anion (para saber de que esta hecho un compuesto).
inline const char* formulaDeAnion(int an) {
    static const char* F[N_ANIONES_HAY] = {
        "O", "S", "F", "Cl", "Br", "I", "O H", "C O", "S O", "N O", "P O", "Si O", "Se", "Te", "N", "C", "H",
        "As O", "B O", "Cr O",
        "P", "As", "Sb", "Si", "B", "O", "C H O", "C O", "C N", "S C N", "Cl O", "Cl O", "Br O", "I O", "Mo O",
        "W O", "Se O", "Se O", "P O", "B O", "S O", "N O", "Cl O", "Mn O", "Cr O", "V O", "Ti O", "Al O",
        "H C O", "H S O", "S O", "C H O", "C H O", "C H O", "C H O", "N", "N H", "Fe C N", "As O", "Sb O",
        "Nb O", "Ta O", "Sn O", "Si F",
        "Fe O", "O Cl", "O Br", "S O H", "C O H", "N O H", "C O", "Fe C N", "H P O", "H P O", "V O", "H S",
        "S O", "S O", "C H O", "C H O", "C H O", "C H O", "C H O", "C H O", "C H O", "C H O", "S", "Cr O",
        "Fe O", "Zn O", "Si O", "O H",
        "Sn O", "Sn S", "Sn O H", "Sn Cl", "Sn F", "Sn Br", "Sn I", "Sn", "O F", "P S",
    };
    return F[an < 0 ? 0 : (an >= N_ANIONES_HAY ? N_ANIONES_HAY - 1 : an)];
}
// ¿Existe de verdad? Los metales nobles (rutenio, rodio, paladio, osmio,
// iridio, platino, oro) no dan carbonatos, sulfatos, nitratos, fosfatos,
// silicatos, nitruros, carburos, hidruros, arseniatos, boratos ni cromatos
// estables; y el mercurio no da hidruro.
constexpr bool esNobleZ(int e) { return e == 38 || e == 39 || e == 40 || e == 68 || e == 69 || e == 70 || e == 71; }
inline bool existe(int cat, int an) {
    if (cat < 0 || cat >= N_CATIONES || an < 0 || an >= N_ANIONES_HAY) return false;
    if (an == A_ESTANNURO && cation(cat) == 44) return false;      // el estano consigo mismo
    const int e = cation(cat);
    if (an >= N_ANIONES) return !esNobleZ(e) || anion(an).noble;
    if (esNobleZ(e))
        return an == A_OXIDO || an == A_SULFURO || an == A_FLUORURO || an == A_CLORURO || an == A_BROMURO ||
               an == A_YODURO || an == A_HIDROXIDO || an == A_SELENIURO || an == A_TELURURO;
    if (e == E_HG && an == A_HIDRURO) return false;
    return true;
}
constexpr int COMPUESTOS_VALIDOS = N_CATIONES * N_ANIONES - 7 * 11 - 1;       // 1202

// ---------------------------------------------------------------------------
// LAS ALEACIONES: PAREJAS DE ESTOS 32 METALES, EN ESTE ORDEN
// ---------------------------------------------------------------------------
constexpr int N_METALES_ALEACION = 32;
inline int metalDeAleacion(int i) {
    static const uint8_t M[N_METALES_ALEACION] = {
        22, 25, 26, 44, 74, 10, 24, 23, 20, 21, 18, 41, 71, 70, 9, 66,       // Fe Cu Zn Sn Pb Al Ni Co Cr Mn Ti Ag Au Pt Mg W
        37, 19, 75, 45, 42, 43, 27, 72, 40, 35, 36, 65, 2, 1, 69, 39         // Mo V Bi Sb Cd In Ga Hg Pd Zr Nb Ta Be Li Ir Rh
    };
    // Detras de los 32 del primer reparto: los demas cationes y cuatro que no
    // lo son pero se alean (silicio, fosforo, carbono, boro). 68 en total.
    static uint8_t T[68];
    static bool hecho = false;
    if (!hecho) {
        int n = 0;
        for (int k = 0; k < N_METALES_ALEACION; ++k) T[n++] = M[k];
        for (int k = 0; k < N_CATIONES; ++k) {
            bool esta = false;
            for (int j = 0; j < N_METALES_ALEACION; ++j) if (M[j] == cation(k)) esta = true;
            if (!esta) T[n++] = (uint8_t)cation(k);
        }
        T[n++] = 11; T[n++] = 12; T[n++] = 4; T[n++] = 3;
        hecho = true;
    }
    return T[i < 0 ? 0 : (i >= 68 ? 67 : i)];
}
constexpr int N_ALEANTES = 68;
constexpr int N_PAREJAS2 = N_ALEANTES * (N_ALEANTES - 1) / 2;      // 2278

// ---------------------------------------------------------------------------
// EL REPARTO DEL RANGO
// ---------------------------------------------------------------------------
// PROPIA = aleacion de varios metales con nombre; NATURAL = mineral natural.
// MOLECULA = una de las sustancias calculadas de Moleculas.h.
// EXTRA = una de las 900 del tercer reparto (QuimicaReparto900.h). Va al final:
// el numero de cada clase no viaja en los mundos, pero asi no cambia ninguno.
enum Clase : uint8_t { ELEMENTO = 0, COMPUESTO, ALEACION, NADA, PROPIA, NATURAL, MOLECULA, EXTRA };
enum Forma : uint8_t { MINERAL = 0, PURO, POLVO, PEPITA, BLOQUE };
constexpr int FORMAS_ELEMENTO = 5;      // mineral, puro, polvo, pepita, bloque
constexpr int FORMAS_COMPUESTO = 3;     // mineral, polvo, bloque
constexpr int FORMAS_ALEACION = 2;      // lingote (PURO), bloque
constexpr int TOTAL = 5000;
constexpr int INI_COMPUESTOS = N_ELEMENTOS * FORMAS_ELEMENTO;                                   // 420
constexpr int INI_ALEACIONES = INI_COMPUESTOS + N_CATIONES * N_ANIONES * FORMAS_COMPUESTO;      // 4260
constexpr int N_ALEACIONES = (TOTAL - INI_COMPUESTOS - COMPUESTOS_VALIDOS * FORMAS_COMPUESTO) / FORMAS_ALEACION;   // 487
constexpr int RANGO = INI_ALEACIONES + N_ALEACIONES * FORMAS_ALEACION;
// ---- EL SEGUNDO REPARTO, detras de los 5000 (PEDIDO: la lista del cobre "de todos") ----
//   * las parejas de los 68 que se alean que no estaban (lingote y bloque);
//   * las aleaciones de varios metales (QuimicaTablas.h), lingote y bloque;
//   * los 64 cationes por los 44 aniones nuevos (mineral, polvo, bloque);
//   * el OTRO estado de oxidacion de los metales que tienen dos (cobre I,
//     hierro III...), con todos los aniones (mineral y polvo);
//   * los HIDRATOS de las sales que cristalizan con agua (un cristal);
//   * los MINERALES NATURALES (QuimicaTablas.h): mineral, polvo y mena.
// ---- Y EL TERCERO, detras de todo: los 900 de los elementos pobres (ver INI_EXTRAS) ----
constexpr int MAX_PROPIAS = 600;
constexpr int MAX_ESTADOS2 = 28;
constexpr int N_HIDRATABLES = 16;
constexpr int MAX_NATURALES = 1200;
constexpr int INI_ALE2 = RANGO;
constexpr int INI_PROPIAS = INI_ALE2 + N_PAREJAS2 * FORMAS_ALEACION;
constexpr int INI_COMP2 = INI_PROPIAS + MAX_PROPIAS * FORMAS_ALEACION;
constexpr int INI_ESTADO2 = INI_COMP2 + N_CATIONES * N_ANIONES2 * FORMAS_COMPUESTO;
constexpr int INI_HIDRATOS = INI_ESTADO2 + MAX_ESTADOS2 * N_ANIONES_TODOS * 2;
constexpr int INI_NATURALES = INI_HIDRATOS + N_CATIONES * N_HIDRATABLES;
// ⭐ EL TERCER REPARTO: LOS 900 DE LOS ELEMENTOS POBRES (QuimicaReparto900.h).
// PEDIDO: "anade 900 objetos y bloques a todos los elementos que tienen muy
// pocos items y bloques". MEDIDO antes de anadirlos: astato, polonio,
// protactinio, actinio, radio y francio tenian 5 cada uno (solo sus formas);
// rutenio 195, rodio 196, osmio 199, iridio 233, paladio 242, platino 248,
// oro 258, telurio 286; de ahi para arriba, 464 o mas (el oxigeno, 17.598).
// Van DETRAS de todo lo que habia (el fin de antes, 41534, es su inicio), asi
// que ningun ID de antes cambia. Son 900 justos, ni uno mas.
constexpr int INI_EXTRAS = INI_NATURALES + MAX_NATURALES * 3;
constexpr int N_IDS_EXTRAS = 900;
static_assert(INI_EXTRAS == 41534, "El tercer reparto movio lo de antes: los mundos guardados se romperian");
static_assert(idsDeExtras() == N_IDS_EXTRAS, "El tercer reparto tiene que dar 900 justos");
constexpr int RANGO_TODO = INI_EXTRAS + N_IDS_EXTRAS;
constexpr int FIN = BASE + RANGO_TODO;
static_assert(FIN < 100000, "La quimica pisa a los bloques compuestos");
static_assert(INI_COMPUESTOS + COMPUESTOS_VALIDOS * FORMAS_COMPUESTO + N_ALEACIONES * FORMAS_ALEACION == TOTAL,
              "No salen 5000 justos");
static_assert(N_ALEACIONES <= N_METALES_ALEACION * (N_METALES_ALEACION - 1) / 2, "Faltan metales de aleacion");

// (las sustancias calculadas de Moleculas.h viven mucho mas arriba, pero son de la quimica igual)
inline bool enRango(BlockType t) { return ((int)t >= BASE && (int)t < FIN) || (int)t >= 0x40000000; }

// La pareja de la aleacion numero k (en el orden i<j de metalDeAleacion).
inline void parejaDe(int k, int& a, int& b) {
    a = 0; b = 1;
    for (int i = 0; i < N_METALES_ALEACION; ++i) {
        const int fila = N_METALES_ALEACION - 1 - i;
        if (k < fila) { a = i; b = i + 1 + k; return; }
        k -= fila;
    }
}
inline int aleacionDePareja(int i, int j) {
    if (i == j || i < 0 || j < 0 || i >= N_METALES_ALEACION || j >= N_METALES_ALEACION) return -1;
    if (i > j) { const int t = i; i = j; j = t; }
    int k = 0;
    for (int f = 0; f < i; ++f) k += N_METALES_ALEACION - 1 - f;
    k += j - i - 1;
    return k < N_ALEACIONES ? k : -1;
}

// ---------------------------------------------------------------------------
// LAS TABLAS DEL SEGUNDO REPARTO
// ---------------------------------------------------------------------------
inline int cationDeElemento(int e);
inline int elementoDeSimbolo(const char* s, int largo) {
    for (int i = 0; i < N_ELEMENTOS; ++i) {
        const char* x = elemento(i).simbolo;
        int k = 0;
        while (k < largo && x[k] && x[k] == s[k]) ++k;
        if (k == largo && !x[k]) return i;
    }
    return -1;
}
// Un conjunto de elementos (los 84 caben en dos palabras).
struct Conj {
    uint64_t lo = 0, hi = 0;
    void mete(int e) { if (e >= 0 && e < 64) lo |= 1ull << e; else if (e >= 64 && e < 128) hi |= 1ull << (e - 64); }
    void mete(const Conj& o) { lo |= o.lo; hi |= o.hi; }
    bool operator==(const Conj& o) const { return lo == o.lo && hi == o.hi; }
    bool operator<(const Conj& o) const { return hi != o.hi ? hi < o.hi : lo < o.lo; }
    int cuantos() const {
        int n = 0;
        for (uint64_t v = lo; v; v &= v - 1) ++n;
        for (uint64_t v = hi; v; v &= v - 1) ++n;
        return n;
    }
};
// Una formula ("Cu Fe S") leida: los elementos en su orden y como conjunto.
struct Formula {
    int n = 0;
    uint8_t e[8] = {};
    Conj conj;
};
inline Formula leerFormula(const char* s) {
    Formula f;
    while (*s) {
        while (*s == ' ') ++s;
        int largo = 0;
        while (s[largo] && s[largo] != ' ') ++largo;
        if (largo == 0) break;
        const int el = elementoDeSimbolo(s, largo);
        if (el >= 0 && f.n < 8) { f.e[f.n++] = (uint8_t)el; f.conj.mete(el); }
        s += largo;
    }
    return f;
}
inline int numNaturales() { int n; naturales(n); return n < MAX_NATURALES ? n : MAX_NATURALES; }
inline const Natural& natural(int i) { int n; const Natural* N = naturales(n); return N[i < 0 ? 0 : (i >= n ? n - 1 : i)]; }
inline const Formula& formulaDeNatural(int i) {
    static std::vector<Formula> F;
    if (F.empty()) { const int n = numNaturales(); F.reserve((size_t)n); for (int k = 0; k < n; ++k) F.push_back(leerFormula(natural(k).formula)); }
    return F[(size_t)(i < 0 ? 0 : (i >= (int)F.size() ? (int)F.size() - 1 : i))];
}
inline int numPropias() { int n; propias(n); return n < MAX_PROPIAS ? n : MAX_PROPIAS; }
inline const Propia& propia(int i) { int n; const Propia* P = propias(n); return P[i < 0 ? 0 : (i >= n ? n - 1 : i)]; }
inline const Formula& formulaDePropia(int i) {
    static std::vector<Formula> F;
    if (F.empty()) { const int n = numPropias(); F.reserve((size_t)n); for (int k = 0; k < n; ++k) F.push_back(leerFormula(propia(k).formula)); }
    return F[(size_t)(i < 0 ? 0 : (i >= (int)F.size() ? (int)F.size() - 1 : i))];
}
// Los que tienen justo estos elementos (puede haber varios: calcocita, covelina...).
inline const std::vector<int>& naturalesDe(const Conj& c) {
    static std::map<Conj, std::vector<int>> M;
    static const std::vector<int> nada;
    if (M.empty()) for (int k = 0; k < numNaturales(); ++k) M[formulaDeNatural(k).conj].push_back(k);
    const auto it = M.find(c);
    return it == M.end() ? nada : it->second;
}
inline const std::vector<int>& propiasDe(const Conj& c) {
    static std::map<Conj, std::vector<int>> M;
    static const std::vector<int> nada;
    if (M.empty()) for (int k = 0; k < numPropias(); ++k) M[formulaDePropia(k).conj].push_back(k);
    const auto it = M.find(c);
    return it == M.end() ? nada : it->second;
}
// El tercer reparto: la entrada, su formula leida, y que ID es cada forma.
inline const Extra& extra(int k) { return EXTRAS[k < 0 ? 0 : (k >= N_EXTRAS ? N_EXTRAS - 1 : k)]; }
inline const Formula& formulaDeExtra(int k) {
    static const std::vector<Formula> F = [] {
        std::vector<Formula> v;
        v.reserve((size_t)N_EXTRAS);
        for (int i = 0; i < N_EXTRAS; ++i) v.push_back(leerFormula(EXTRAS[i].formula));
        return v;
    }();
    return F[(size_t)(k < 0 ? 0 : (k >= N_EXTRAS ? N_EXTRAS - 1 : k))];
}
// Cada uno de los 900, en orden: de que entrada es y cual de sus formas
// (0 la pieza, 1 el polvo, 2 el bloque); y el primer ID de cada entrada.
struct PuestoExtra { int16_t entrada; uint8_t cual; };
struct TablaExtras { PuestoExtra puesto[N_IDS_EXTRAS]; int16_t inicio[N_EXTRAS]; };
inline const TablaExtras& tablaExtras() {
    static const TablaExtras T = [] {
        TablaExtras t{};
        int i = 0;
        for (int k = 0; k < N_EXTRAS; ++k) {
            t.inicio[k] = (int16_t)i;
            for (int c = 0; c < 3; ++c)
                if ((EXTRAS[k].formas >> c) & 1) t.puesto[i++] = { (int16_t)k, (uint8_t)c };
        }
        return t;
    }();
    return T;
}
// Con el `tex` en mayuscula es un mineral natural (su bloque es una MENA); en minuscula, de laboratorio.
inline bool extraEsNatural(int k) { const char c = extra(k).tex; return c >= 'A' && c <= 'Z'; }

inline const Formula& formulaLeidaDeAnion(int an) {
    static std::vector<Formula> F;
    if (F.empty()) for (int k = 0; k < N_ANIONES_HAY; ++k) F.push_back(leerFormula(formulaDeAnion(k)));
    return F[(size_t)(an < 0 ? 0 : (an >= N_ANIONES_HAY ? N_ANIONES_HAY - 1 : an))];
}

// EL OTRO ESTADO DE OXIDACION. El de siempre no lleva numero ("CLORURO DE
// COBRE" es el cuprico); este lo lleva en romanos: "CLORURO DE COBRE I".
struct Estado2 { uint8_t elemento; const char* romano; };
constexpr int N_ESTADOS2 = 28;
static_assert(N_ESTADOS2 <= MAX_ESTADOS2, "No caben los estados");
inline const Estado2& estado2(int s) {
    static const Estado2 E[N_ESTADOS2] = {
        { 25, "I" },   { 22, "III" }, { 44, "IV" }, { 74, "IV" },  { 21, "IV" }, { 20, "VI" }, { 23, "III" },
        { 24, "III" }, { 72, "I" },   { 71, "I" },  { 73, "III" }, { 19, "V" },  { 18, "III" }, { 51, "IV" },
        { 55, "II" },  { 83, "VI" },  { 45, "V" },  { 29, "V" },   { 37, "IV" }, { 66, "IV" }, { 70, "IV" },
        { 40, "IV" },  { 75, "V" },   { 54, "II" }, { 62, "II" },  { 69, "IV" }, { 36, "III" }, { 67, "VII" },
    };
    return E[s < 0 ? 0 : (s >= N_ESTADOS2 ? N_ESTADOS2 - 1 : s)];
}
inline int estado2DeElemento(int e) {
    for (int s = 0; s < N_ESTADOS2; ++s) if (estado2(s).elemento == e) return s;
    return -1;
}
// LAS SALES QUE CRISTALIZAN CON AGUA.
inline int hidratable(int k) {
    static const uint8_t H[N_HIDRATABLES] = { A_CLORURO, A_BROMURO, A_YODURO, A_SULFATO, A_NITRATO, A_FOSFATO,
        A_CARBONATO, A_BORATO, A_ARSENIATO, A_CROMATO, A_ACETATO, A_OXALATO, A_PERCLORATO, A_SELENIATO,
        A_TIOSULFATO, A_CITRATO };
    return H[k < 0 ? 0 : (k >= N_HIDRATABLES ? N_HIDRATABLES - 1 : k)];
}
inline int puestoDeHidratable(int an) {
    for (int k = 0; k < N_HIDRATABLES; ++k) if (hidratable(k) == an) return k;
    return -1;
}
// Las parejas de los 68, en el orden i<j.
inline int pareja2De(int i, int j) {
    if (i == j || i < 0 || j < 0 || i >= N_ALEANTES || j >= N_ALEANTES) return -1;
    if (i > j) { const int x = i; i = j; j = x; }
    return i * (2 * N_ALEANTES - i - 1) / 2 + (j - i - 1);
}
inline void pareja2(int k, int& a, int& b) {
    a = 0; b = 1;
    for (int i = 0; i < N_ALEANTES; ++i) {
        const int fila = N_ALEANTES - 1 - i;
        if (k < fila) { a = i; b = i + 1 + k; return; }
        k -= fila;
    }
}
inline int aleacionDePareja(int i, int j);
inline bool parejaVieja(int i, int j) {
    return i >= 0 && j >= 0 && i < N_METALES_ALEACION && j < N_METALES_ALEACION && aleacionDePareja(i, j) >= 0;
}

struct Color { uint8_t r, g, b; };
} // namespace Quimica
#include <string>
namespace Quimica {
#include "Moleculas.h"

// Lo que ES un ID.
struct Que {
    Clase clase = NADA;
    Forma forma = MINERAL;
    int a = 0;      // elemento | cation (indice de cation) | primer metal (indice de metal de aleacion) | (natural) su elemento principal
    int b = 0;      // -        | anion                     | segundo metal
    int estado = 0;         // (compuesto) 1 = el otro estado de oxidacion
    bool hidrato = false;   // (compuesto) cristalizado con agua
    int n = -1;             // (PROPIA, NATURAL) su puesto en la tabla de QuimicaTablas.h
};
inline Que queEs(BlockType t) {
    Que q;
    if (!enRango(t)) return q;
    if (Mol::enRango(t)) {
        if (!Mol::es(t)) return q;
        q.clase = MOLECULA;
        q.forma = Mol::estadoDe(t) == Mol::EN_BLOQUE ? BLOQUE : MINERAL;
        return q;
    }
    const int i = (int)t - BASE;
    if (i < INI_COMPUESTOS) {
        q.clase = ELEMENTO; q.a = i / FORMAS_ELEMENTO; q.forma = (Forma)(i % FORMAS_ELEMENTO);
    } else if (i < INI_ALEACIONES) {
        const int k = i - INI_COMPUESTOS, par = k / FORMAS_COMPUESTO, f = k % FORMAS_COMPUESTO;
        q.a = par / N_ANIONES; q.b = par % N_ANIONES;
        if (!existe(q.a, q.b)) return q;        // un hueco del rango: no es nada
        q.clase = COMPUESTO;
        q.forma = f == 0 ? MINERAL : (f == 1 ? POLVO : BLOQUE);
    } else if (i < RANGO) {
        const int k = i - INI_ALEACIONES;
        q.clase = ALEACION; parejaDe(k / FORMAS_ALEACION, q.a, q.b);
        q.forma = (k % FORMAS_ALEACION) == 0 ? PURO : BLOQUE;
    } else if (i < INI_PROPIAS) {
        const int k = i - INI_ALE2;
        pareja2(k / FORMAS_ALEACION, q.a, q.b);
        if (parejaVieja(q.a, q.b)) return q;    // ya esta entre los 5000
        q.clase = ALEACION;
        q.forma = (k % FORMAS_ALEACION) == 0 ? PURO : BLOQUE;
    } else if (i < INI_COMP2) {
        const int k = i - INI_PROPIAS;
        if (k / FORMAS_ALEACION >= numPropias()) return q;
        q.clase = PROPIA; q.n = k / FORMAS_ALEACION;
        q.forma = (k % FORMAS_ALEACION) == 0 ? PURO : BLOQUE;
    } else if (i < INI_ESTADO2) {
        const int k = i - INI_COMP2, par = k / FORMAS_COMPUESTO, f = k % FORMAS_COMPUESTO;
        q.a = par / N_ANIONES2; q.b = N_ANIONES + par % N_ANIONES2;
        if (!existe(q.a, q.b)) return q;
        q.clase = COMPUESTO;
        q.forma = f == 0 ? MINERAL : (f == 1 ? POLVO : BLOQUE);
    } else if (i < INI_HIDRATOS) {
        const int k = i - INI_ESTADO2, par = k / 2;
        const int s = par / N_ANIONES_TODOS;
        if (s >= N_ESTADOS2) return q;
        q.a = cationDeElemento(estado2(s).elemento); q.b = par % N_ANIONES_TODOS;
        if (!existe(q.a, q.b)) return q;
        q.clase = COMPUESTO; q.estado = 1;
        q.forma = (k % 2) == 0 ? MINERAL : POLVO;
    } else if (i < INI_NATURALES) {
        const int k = i - INI_HIDRATOS;
        q.a = k / N_HIDRATABLES; q.b = hidratable(k % N_HIDRATABLES);
        if (!existe(q.a, q.b)) return q;
        q.clase = COMPUESTO; q.hidrato = true; q.forma = MINERAL;
    } else if (i < INI_EXTRAS) {
        const int k = i - INI_NATURALES;
        if (k / 3 >= numNaturales()) return q;
        q.clase = NATURAL; q.n = k / 3;
        q.a = formulaDeNatural(q.n).e[0];
        q.forma = (k % 3) == 0 ? MINERAL : ((k % 3) == 1 ? POLVO : BLOQUE);
    } else {
        // El tercer reparto: la pieza va como MINERAL (su materia la dice `pieza`).
        const PuestoExtra& p = tablaExtras().puesto[i - INI_EXTRAS];
        q.clase = EXTRA; q.n = p.entrada;
        q.a = formulaDeExtra(q.n).e[0];
        q.forma = p.cual == 0 ? MINERAL : (p.cual == 1 ? POLVO : BLOQUE);
    }
    return q;
}
// ¿Es uno de los 5000? (los huecos del rango no lo son)
inline bool es(BlockType t) { return enRango(t) && queEs(t).clase != NADA; }
inline bool esBloque(BlockType t) { return enRango(t) && queEs(t).clase != NADA && queEs(t).forma == BLOQUE; }
inline bool esItem(BlockType t) { return es(t) && !esBloque(t); }

inline BlockType deElemento(int e, Forma f) {
    if (e < 0 || e >= N_ELEMENTOS) return BLOCK_AIR;
    return (BlockType)(BASE + e * FORMAS_ELEMENTO + (int)f);
}
inline BlockType deCompuesto(int cat, int an, Forma f) {
    if (cat < 0 || cat >= N_CATIONES || an < 0 || an >= N_ANIONES_TODOS || !existe(cat, an)) return BLOCK_AIR;
    const int ff = f == MINERAL ? 0 : (f == POLVO ? 1 : 2);
    if (an >= N_ANIONES)
        return (BlockType)(BASE + INI_COMP2 + (cat * N_ANIONES2 + (an - N_ANIONES)) * FORMAS_COMPUESTO + ff);
    return (BlockType)(BASE + INI_COMPUESTOS + (cat * N_ANIONES + an) * FORMAS_COMPUESTO + ff);
}
inline BlockType deAleacion(int k, Forma f) {
    if (k < 0 || k >= N_ALEACIONES) return BLOCK_AIR;
    return (BlockType)(BASE + INI_ALEACIONES + k * FORMAS_ALEACION + (f == BLOQUE ? 1 : 0));
}
// La aleacion de dos de los 68, este en el reparto que este.
inline BlockType deAleacionDe(int i, int j, Forma f) {
    const int k2 = pareja2De(i, j);
    if (k2 < 0) return BLOCK_AIR;
    if (parejaVieja(i, j)) return deAleacion(aleacionDePareja(i, j), f);
    return (BlockType)(BASE + INI_ALE2 + k2 * FORMAS_ALEACION + (f == BLOQUE ? 1 : 0));
}
inline BlockType dePropia(int n, Forma f) {
    if (n < 0 || n >= numPropias()) return BLOCK_AIR;
    return (BlockType)(BASE + INI_PROPIAS + n * FORMAS_ALEACION + (f == BLOQUE ? 1 : 0));
}
inline BlockType deNatural(int n, Forma f) {
    if (n < 0 || n >= numNaturales()) return BLOCK_AIR;
    return (BlockType)(BASE + INI_NATURALES + n * 3 + (f == MINERAL ? 0 : (f == POLVO ? 1 : 2)));
}
// Una de las 900 (forma MINERAL = la pieza), o BLOCK_AIR si esa entrada no la tiene.
inline BlockType deExtra(int k, Forma f) {
    if (k < 0 || k >= N_EXTRAS) return BLOCK_AIR;
    const int c = f == POLVO ? 1 : (f == BLOQUE ? 2 : 0);
    if (!((EXTRAS[k].formas >> c) & 1)) return BLOCK_AIR;
    int i = tablaExtras().inicio[k];
    for (int j = 0; j < c; ++j) i += (EXTRAS[k].formas >> j) & 1;
    return (BlockType)(BASE + INI_EXTRAS + i);
}
inline BlockType deHidrato(int cat, int an) {
    const int k = puestoDeHidratable(an);
    if (k < 0 || !existe(cat, an)) return BLOCK_AIR;
    return (BlockType)(BASE + INI_HIDRATOS + cat * N_HIDRATABLES + k);
}
// El cation (indice) que es este elemento, o -1; y el metal de aleacion, o -1.
inline int cationDeElemento(int e) {
    static int8_t T[N_ELEMENTOS];
    static bool hecho = false;
    if (!hecho) {
        for (int i = 0; i < N_ELEMENTOS; ++i) T[i] = -1;
        for (int i = 0; i < N_CATIONES; ++i) T[cation(i)] = (int8_t)i;
        hecho = true;
    }
    return (e < 0 || e >= N_ELEMENTOS) ? -1 : T[e];
}
inline BlockType deEstado2(int cat, int an, Forma f) {
    const int s = cat >= 0 && cat < N_CATIONES ? estado2DeElemento(cation(cat)) : -1;
    if (s < 0 || !existe(cat, an)) return BLOCK_AIR;
    return (BlockType)(BASE + INI_ESTADO2 + (s * N_ANIONES_TODOS + an) * 2 + (f == POLVO ? 1 : 0));
}
// El puesto entre los 68 que se alean, o -1.
inline int aleanteDeElemento(int e) {
    static int8_t T[N_ELEMENTOS];
    static bool hecho = false;
    if (!hecho) {
        for (int i = 0; i < N_ELEMENTOS; ++i) T[i] = -1;
        for (int i = 0; i < N_ALEANTES; ++i) T[metalDeAleacion(i)] = (int8_t)i;
        hecho = true;
    }
    return (e < 0 || e >= N_ELEMENTOS) ? -1 : T[e];
}
inline int metalDeAleacionDeElemento(int e) {
    static int8_t T[N_ELEMENTOS];
    static bool hecho = false;
    if (!hecho) {
        for (int i = 0; i < N_ELEMENTOS; ++i) T[i] = -1;
        for (int i = 0; i < N_METALES_ALEACION; ++i) T[metalDeAleacion(i)] = (int8_t)i;
        hecho = true;
    }
    return (e < 0 || e >= N_ELEMENTOS) ? -1 : T[e];
}

// ---------------------------------------------------------------------------
// EL COLOR Y EL NOMBRE
// ---------------------------------------------------------------------------
inline Color colorDe(BlockType t) {
    if (Mol::enRango(t)) return Mol::colorDe(t);
    const Que q = queEs(t);
    if (q.clase == ELEMENTO) { const Elemento& e = elemento(q.a); return { e.r, e.g, e.b }; }
    if (q.clase == COMPUESTO) {
        const Elemento& e = elemento(cation(q.a));
        const Anion& a = anion(q.b);
        const int w = a.peso;
        int r = (e.r * (100 - w) + a.r * w) / 100, g = (e.g * (100 - w) + a.g * w) / 100,
            b = (e.b * (100 - w) + a.b * w) / 100;
        if (q.estado) { const int r2 = (r * 3 + b) / 4, g2 = (g * 3 + r) * 9 / 40, b2 = (b * 3 + g) / 4; r = r2; g = g2; b = b2; }
        if (q.hidrato) { r = (r * 65 + 200 * 35) / 100; g = (g * 65 + 225 * 35) / 100; b = (b * 65 + 245 * 35) / 100; }
        return { (uint8_t)r, (uint8_t)g, (uint8_t)b };
    }
    if (q.clase == NATURAL) { const Natural& m = natural(q.n); return { m.r, m.g, m.b }; }
    if (q.clase == EXTRA) { const Extra& m = extra(q.n); return { m.r, m.g, m.b }; }
    if (q.clase == PROPIA) {
        const Formula& f = formulaDePropia(q.n);
        int r = 0, g = 0, b = 0, w = 0;
        for (int k = 0; k < f.n; ++k) {
            const Elemento& e = elemento(f.e[k]);
            const int p = k == 0 ? 3 : 1;
            r += e.r * p; g += e.g * p; b += e.b * p; w += p;
        }
        if (w == 0) return { 200, 200, 200 };
        return { (uint8_t)(r / w), (uint8_t)(g / w), (uint8_t)(b / w) };
    }
    if (q.clase == ALEACION) {
        const Elemento& x = elemento(metalDeAleacion(q.a));
        const Elemento& y = elemento(metalDeAleacion(q.b));
        return { (uint8_t)((x.r * 3 + y.r * 2) / 5), (uint8_t)((x.g * 3 + y.g * 2) / 5), (uint8_t)((x.b * 3 + y.b * 2) / 5) };
    }
    return { 255, 255, 255 };
}
// Las aleaciones con nombre propio.
inline const char* nombrePropioDeAleacion(int ea, int eb) {
    struct Par { uint8_t a, b; const char* n; };
    static const Par P[] = {
        { 25, 26, "LATON" }, { 25, 44, "BRONCE" }, { 41, 71, "ELECTRO" }, { 44, 74, "SOLDADURA" },
        { 25, 24, "CUPRONIQUEL" }, { 22, 20, "ACERO INOXIDABLE" }, { 22, 21, "ACERO AL MANGANESO" },
        { 22, 24, "INVAR" }, { 22, 66, "ACERO AL TUNGSTENO" }, { 22, 19, "ACERO AL VANADIO" },
        { 22, 37, "ACERO AL MOLIBDENO" }, { 22, 23, "ACERO AL COBALTO" }, { 25, 10, "BRONCE DE ALUMINIO" },
        { 10, 9, "MAGNAL" }, { 44, 45, "PELTRE" }, { 41, 72, "AMALGAMA DE PLATA" }, { 71, 72, "AMALGAMA DE ORO" },
        { 25, 71, "ORO ROJO" }, { 71, 40, "ORO BLANCO" }, { 24, 20, "NICROMO" }, { 24, 18, "NITINOL" },
        { 25, 2, "COBRE AL BERILIO" }, { 10, 1, "ALUMINIO-LITIO" }, { 41, 25, "PLATA DE LEY" },
        // las del segundo reparto
        { 25, 12, "COBRE FOSFORADO" }, { 25, 29, "COBRE ARSENICAL" }, { 25, 11, "BRONCE DE SILICIO" },
        { 22, 4, "ACERO AL CARBONO" }, { 22, 11, "ACERO AL SILICIO" }, { 10, 11, "SILUMIN" }, { 8, 15, "NAK" },
        { 54, 23, "IMAN DE SAMARIO-COBALTO" }, { 22, 12, "FERROFOSFORO" }, { 22, 3, "FERROBORO" },
        { 10, 17, "ALUMINIO-ESCANDIO" }, { 74, 29, "PLOMO DE PERDIGON" }, { 66, 67, "TUNGSTENO-RENIO" },
        { 70, 38, "PLATINO-RUTENIO" }, { 68, 69, "OSMIRIDIO FUNDIDO" },
        { 22, 18, "FERROTITANIO" }, { 22, 36, "FERRONIOBIO" }, { 26, 72, "AMALGAMA DE ZINC" },
        { 44, 72, "AMALGAMA DE ESTANO" }, { 36, 44, "NIOBIO-ESTANO SUPERCONDUCTOR" },
    };
    for (const Par& p : P)
        if ((p.a == ea && p.b == eb) || (p.a == eb && p.b == ea)) return p.n;
    return nullptr;
}
// El nombre, con las letras que sabe dibujar la fuente del juego (A-Z, 0-9,
// espacio y guion).
inline std::string componerNombre(BlockType t) {
    const Que q = queEs(t);
    if (q.clase == ELEMENTO) {
        const Elemento& e = elemento(q.a);
        const std::string n = e.nombre;
        switch (q.forma) {
            case MINERAL: return "MINERAL DE " + n;
            case PURO:    return e.tipo == METAL ? "LINGOTE DE " + n : (e.tipo == GAS ? "FRASCO DE " + n : n + " PURO");
            case POLVO:   return e.tipo == GAS ? n + " LIQUIDO" : "POLVO DE " + n;
            case PEPITA:  return e.tipo == METAL ? "PEPITA DE " + n : (e.tipo == GAS ? "HIELO DE " + n : "CRISTAL DE " + n);
            default:      return "BLOQUE DE " + n;
        }
    }
    if (q.clase == COMPUESTO) {
        std::string n = std::string(anion(q.b).nombre) + " DE " + elemento(cation(q.a)).nombre;
        if (q.estado) n += std::string(" ") + estado2(estado2DeElemento(cation(q.a))).romano;
        if (q.hidrato) n += " HIDRATADO";
        return q.forma == MINERAL ? n : (q.forma == POLVO ? "POLVO DE " + n : "BLOQUE DE " + n);
    }
    if (q.clase == ALEACION) {
        const int ea = metalDeAleacion(q.a), eb = metalDeAleacion(q.b);
        const char* propio = nombrePropioDeAleacion(ea, eb);
        const std::string n = propio ? std::string(propio)
                                     : std::string("ALEACION ") + elemento(ea).nombre + "-" + elemento(eb).nombre;
        return q.forma == BLOQUE ? "BLOQUE DE " + n : (propio ? "LINGOTE DE " + n : n);
    }
    if (q.clase == PROPIA) {
        const std::string n = propia(q.n).nombre;
        return q.forma == BLOQUE ? "BLOQUE DE " + n : "LINGOTE DE " + n;
    }
    if (q.clase == NATURAL) {
        const std::string n = natural(q.n).nombre;
        const bool sintetico = natural(q.n).tex >= 'a';
        return q.forma == MINERAL ? n : (q.forma == POLVO ? "POLVO DE " + n : (sintetico ? "BLOQUE DE " : "MENA DE ") + n);
    }
    if (q.clase == EXTRA) {
        const Extra& x = extra(q.n);
        const std::string n = x.nombre;
        if (q.forma == POLVO) return "POLVO DE " + n;
        if (q.forma == BLOQUE) return (extraEsNatural(q.n) ? "MENA DE " : "BLOQUE DE ") + n;
        return x.pieza == 'A' ? "LINGOTE DE " + n : n;
    }
    return "";
}
// El mismo, guardado (lo pide el dibujado en cada cuadro).
inline const char* nombre(BlockType t) {
    if (!enRango(t)) return nullptr;
    if (Mol::enRango(t)) return Mol::nombre(t);
    static std::vector<std::string> N((size_t)RANGO_TODO);
    static std::vector<uint8_t> hecho((size_t)RANGO_TODO, 0);
    const size_t i = (size_t)((int)t - BASE);
    if (!hecho[i]) { N[i] = componerNombre(t); hecho[i] = 1; }
    return N[i].empty() ? nullptr : N[i].c_str();
}
// El archivo de su icono, dentro de resourcepacks/ (lo genera
// tools/preparar_quimica.py). Vale tambien de silueta del item tirado.
inline std::string rutaDeIconoExtra(BlockType t);
inline std::string rutaDeIcono(BlockType t) {
    if (Mol::enRango(t)) return Mol::rutaDeIcono(t);
    if ((int)t >= BASE + INI_EXTRAS && (int)t < FIN) return rutaDeIconoExtra(t);
    return "Textures/Quimica/q" + std::to_string((int)t - BASE) + ".png";
}
// La textura que comparten los bloques (se tine con colorDe): son cuatro, y
// no 1500, porque el array de texturas del mundo solo tiene 256 capas.
inline const char* texturaDeTex(char tex) {
    switch (tex) {
        case 'C': case 'c': return "Quimica cristal.png";
        case 'M': case 'm': return "Quimica metal.png";
        case 'T': case 't': return "Quimica terron.png";
        default:  return "Quimica roca.png";
    }
}
inline const char* texturaDeBloque(BlockType t) {
    if (Mol::enRango(t)) return Mol::texturaDeBloque(t);
    const Que q = queEs(t);
    if (q.clase == ALEACION || q.clase == PROPIA) return "Quimica metal.png";
    if (q.clase == NATURAL) return texturaDeTex(natural(q.n).tex);
    if (q.clase == EXTRA) return texturaDeTex(extra(q.n).tex);
    if (q.hidrato) return "Quimica cristal.png";
    if (q.clase == ELEMENTO) return elemento(q.a).tipo == METAL ? "Quimica metal.png" : "Quimica cristal.png";
    // Los compuestos: las sales, cristalinas; los demas, en roca.
    switch (q.b) {
        case A_FLUORURO: case A_CLORURO: case A_BROMURO: case A_YODURO: case A_NITRATO: case A_SULFATO: case A_BORATO:
        case A_ACETATO: case A_PERCLORATO: case A_CLORATO: case A_BROMATO: case A_YODATO: case A_NITRITO:
        case A_TIOSULFATO: case A_CITRATO: case A_TARTRATO: case A_SELENIATO: case A_FLUOROSILICATO:
            return "Quimica cristal.png";
        case A_HIDROXIDO: case A_HIDRURO: case A_CARBONATO:
        case A_PEROXIDO: case A_BICARBONATO: case A_AMIDA: case A_ESTEARATO: case A_OXALATO:
            return "Quimica terron.png";
        default:
            return "Quimica roca.png";
    }
}

// ⭐ EL ICONO DE LOS 900, SIN GENERADOR. Los de antes los dibujo
// tools/preparar_quimica.py, y en esta maquina ya no hay Python. Los 900 usan
// dibujos que YA estan en resourcepacks/:
//   * la pieza en cristal, roca, lingote o frasco, y el bloque: la paleta de
//     Moleculas.h (nueve formas x 216 colores, Textures/Moleculas/), con el
//     color mas cercano al suyo;
//   * el polvo y la granalla, que la paleta no tiene: el icono del polvo (o de
//     la pepita) de la quimica numerada con el color mas parecido.
// tests/test_quimica_900.cpp comprueba que el archivo de cada uno existe.
inline int puestoEnPaleta(Color c) { return (c.r * 6 / 256) * 36 + (c.g * 6 / 256) * 6 + (c.b * 6 / 256); }
inline BlockType masParecido(const std::vector<BlockType>& v, Color c) {
    BlockType mejor = v.empty() ? BLOCK_AIR : v[0];
    int dmin = 1 << 30;
    for (BlockType t : v) {
        const Color o = colorDe(t);
        const int dr = o.r - c.r, dg = o.g - c.g, db = o.b - c.b, d = dr * dr + dg * dg + db * db;
        if (d < dmin) { dmin = d; mejor = t; }
    }
    return mejor;
}
// Los polvos con icono propio: los de los elementos (no los gases), los de los
// compuestos del primer reparto y los de los minerales naturales.
inline const std::vector<BlockType>& polvosConIcono() {
    static const std::vector<BlockType> V = [] {
        std::vector<BlockType> v;
        for (int e = 0; e < N_ELEMENTOS; ++e) if (elemento(e).tipo != GAS) v.push_back(deElemento(e, POLVO));
        for (int cat = 0; cat < N_CATIONES; ++cat)
            for (int an = 0; an < N_ANIONES; ++an) { const BlockType t = deCompuesto(cat, an, POLVO); if (t != BLOCK_AIR) v.push_back(t); }
        for (int k = 0; k < numNaturales(); ++k) v.push_back(deNatural(k, POLVO));
        return v;
    }();
    return V;
}
inline const std::vector<BlockType>& pepitasConIcono() {
    static const std::vector<BlockType> V = [] {
        std::vector<BlockType> v;
        for (int e = 0; e < N_ELEMENTOS; ++e) if (elemento(e).tipo == METAL) v.push_back(deElemento(e, PEPITA));
        return v;
    }();
    return V;
}
inline std::string rutaDeIconoExtra(BlockType t) {
    const Que q = queEs(t);
    if (q.clase != EXTRA) return "Textures/Quimica/q" + std::to_string((int)t - BASE) + ".png";
    const Extra& x = extra(q.n);
    const Color c = { x.r, x.g, x.b };
    const char* forma = "cristal";
    if (q.forma == BLOQUE) {
        switch (x.tex) {
            case 'M': case 'm': forma = "cubometal"; break;
            case 'C': case 'c': forma = "cubocristal"; break;
            case 'T': case 't': forma = "cuboterron"; break;
            default:            forma = "cuboroca"; break;
        }
    } else if (q.forma == POLVO || x.pieza == 'P') {
        return rutaDeIcono(masParecido(polvosConIcono(), c));
    } else if (x.pieza == 'G') {
        return rutaDeIcono(masParecido(pepitasConIcono(), c));
    } else {
        switch (x.pieza) {
            case 'R':           forma = "roca"; break;
            case 'L': case 'A': forma = "lingote"; break;
            case 'F':           forma = "liquido"; break;
            default:            forma = "cristal"; break;
        }
    }
    return std::string("Textures/Moleculas/") + forma + "_" + std::to_string(puestoEnPaleta(c)) + ".png";
}

// ---------------------------------------------------------------------------
// EL HORNO: MAS DE 100.000 COMBINACIONES
// ---------------------------------------------------------------------------
// PEDIDO: "haz que se creen 100,000 combinaciones con metales, piedras,
// pedernal, hojas etc y metales entre metales".
//
// No hay tabla: lo que sale de cocer `x` con `y` (en cualquier orden) se
// DEDUCE de lo que son, con las reglas de abajo, que son quimica de verdad
// simplificada. Contadas una a una (tests/test_quimica.cpp) pasan de 100.000.
//
//   1. FUNDIR. Dos cosas del mismo elemento (su mineral, su polvo, su pepita,
//      su bloque, cualquiera de sus compuestos) dan el elemento PURO.
//   2. REDUCIR. Un mineral o compuesto con carbon (el del juego, o carbono o
//      hidrogeno puros) o con caliza de fundente da el elemento puro.
//   3. ALEAR. Dos metales, en la forma que sea, dan su aleacion.
//   4. COMBINAR. Un metal con un no metal (oxigeno, azufre, fluor, cloro,
//      bromo, yodo, selenio, telurio, nitrogeno, carbono, hidrogeno) da su
//      oxido, sulfuro, fluoruro...
//   5. SALES DE OXIDO. El oxido de un metal con carbono da su carbonato; con
//      azufre, sulfato; con nitrogeno, nitrato; con fosforo, fosfato; con
//      silicio, silicato; con arsenico, arseniato; con boro, borato; con
//      cromo, cromato; con hidrogeno, hidroxido.
//   6. DESPLAZAR. Un metal mas reactivo le quita el anion a uno menos
//      reactivo: potasio + cloruro de cobre -> cloruro de potasio (la serie de
//      reactividad, del cesio al oro, esta en reactividad()).
//   7. CON LO DEL MUNDO. Hojas, troncos y tablones son carbono vegetal: con
//      un metal dan su carburo y con su oxido, el carbonato. Piedra, grava,
//      arena, pedernal, obsidiana y basalto son silice: con un metal o con su
//      oxido dan el silicato.
enum Fuente : uint8_t { F_NADA = 0, F_REDUCTOR, F_VEGETAL, F_SILICE, F_AGUA };
inline Fuente fuenteDe(BlockType t) {
    if ((int)t <= 0 || (int)t > BLOCK_TYPE_MAX || esNivelParcial(t)) return F_NADA;
    switch (t) {
        case BLOCK_COAL_ITEM: case BLOCK_LIMESTONE: case BLOCK_PEDAZO_CALIZA: case BLOCK_CAL:
            return F_REDUCTOR;
        case BLOCK_STONE: case BLOCK_COBBLESTONE: case BLOCK_GRAVEL: case BLOCK_SAND: case BLOCK_BASALTO:
        case BLOCK_PEDAZO_PEDERNAL: case BLOCK_PEDERNAL_AFILADO: case BLOCK_PEDAZO_OBSIDIANA:
        case BLOCK_OBSIDIANA_AFILADA:
            return F_SILICE;
        case BLOCK_SNOW:
            return F_AGUA;          // la nieve: el agua con la que cristalizan los hidratos
        default: break;
    }
    if (esHojaDeArbol(t) || esTroncoDeArbol(t) || esTablon(t) || t == BLOCK_STICK) return F_VEGETAL;
    return F_NADA;
}
// ¿Entra en alguna combinacion de la quimica sin ser de ella?
inline bool esFuente(BlockType t) { return fuenteDe(t) != F_NADA; }
// El puesto de un metal en la serie de reactividad (0 = el que mas), o -1.
inline int reactividad(int e) {
    static const uint8_t SERIE[N_CATIONES] = {
        48, 32, 15, 49, 33, 16, 8, 1,                                   // Cs Rb K Ba Sr Ca Na Li
        50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,         // La .. Lu
        34, 17, 9, 81, 2, 83, 64, 10, 18, 35,                           // Y Sc Mg Th Be U Hf Al Ti Zr
        21, 19, 36, 26, 20, 27, 65, 22,                                 // Mn V Nb Zn Cr Ga Ta Fe
        42, 43, 73, 23, 24, 37, 44, 74, 66,                             // Cd In Tl Co Ni Mo Sn Pb W
        28, 45, 75, 29, 67, 25,                                         // Ge Sb Bi As Re Cu
        38, 41, 72, 39, 40, 68, 69, 70, 71                              // Ru Ag Hg Rh Pd Os Ir Pt Au
    };
    static int8_t puesto[N_ELEMENTOS];
    static bool hecho = false;
    if (!hecho) {
        for (int i = 0; i < N_ELEMENTOS; ++i) puesto[i] = -1;
        for (int i = 0; i < N_CATIONES; ++i) puesto[SERIE[i]] = (int8_t)i;
        hecho = true;
    }
    return (e < 0 || e >= N_ELEMENTOS) ? -1 : puesto[e];
}
// El anion que da un elemento con un metal (binario), o -1.
inline int anionBinarioDe(int e) {
    for (int an = 0; an < N_ANIONES; ++an) if (anion(an).elemento == e) return an;
    return -1;
}
// El anion que da un elemento con el OXIDO de un metal, o -1.
inline int anionDeOxidoCon(int e) {
    switch (e) {
        case E_C:  return A_CARBONATO;
        case E_S:  return A_SULFATO;
        case E_N:  return A_NITRATO;
        case 12:   return A_FOSFATO;      // fosforo
        case 11:   return A_SILICATO;     // silicio
        case 29:   return A_ARSENIATO;    // arsenico
        case 3:    return A_BORATO;       // boro
        case 20:   return A_CROMATO;      // cromo
        case E_H:  return A_HIDROXIDO;
        default:   return -1;
    }
}
struct Coccion { BlockType sale = BLOCK_AIR; int cuantas = 0; };
inline Coccion coccionBase(BlockType x, BlockType y) {
    Coccion c;
    const bool qx = es(x), qy = es(y);
    if (!qx && !qy) return c;
    auto da = [&c](BlockType sale, int cuantas) { if (sale != BLOCK_AIR) { c.sale = sale; c.cuantas = cuantas; } return c; };
    if (qx != qy) {
        // 2 y 7: con algo del mundo.
        const BlockType m = qx ? x : y;
        const Fuente f = fuenteDe(qx ? y : x);
        if (f == F_NADA || f == F_AGUA) return c;
        const Que q = queEs(m);
        if (q.clase == ALEACION) return c;
        if (f == F_REDUCTOR) {
            if (q.forma == PURO) return c;
            return da(deElemento(q.clase == ELEMENTO ? q.a : cation(q.a), PURO), q.forma == BLOQUE ? 4 : 1);
        }
        const int cat = q.clase == ELEMENTO ? cationDeElemento(q.a) : q.a;
        if (cat < 0) return c;
        if (q.clase == COMPUESTO && q.b != A_OXIDO) return c;
        if (f == F_SILICE) return da(deCompuesto(cat, A_SILICATO, MINERAL), 1);
        return da(deCompuesto(cat, q.clase == ELEMENTO ? A_CARBURO : A_CARBONATO, MINERAL), 1);
    }
    const Que a = queEs(x), b = queEs(y);
    if (a.clase == ALEACION || b.clase == ALEACION) return c;
    const int ea = a.clase == ELEMENTO ? a.a : cation(a.a), eb = b.clase == ELEMENTO ? b.a : cation(b.a);
    // 1: lo mismo, o dos cosas del mismo elemento.
    if (ea == eb) {
        if (x == y && a.forma == PURO) return c;
        return da(deElemento(ea, PURO), (a.forma == BLOQUE || b.forma == BLOQUE) ? 4 : 1);
    }
    if (a.clase == ELEMENTO && b.clase == ELEMENTO) {
        // 3: dos metales.
        const int ma = metalDeAleacionDeElemento(ea), mb = metalDeAleacionDeElemento(eb);
        if (ma >= 0 && mb >= 0) return da(deAleacion(aleacionDePareja(ma, mb), PURO), 2);
        // 4: metal con no metal.
        for (int vuelta = 0; vuelta < 2; ++vuelta) {
            const int cat = cationDeElemento(vuelta == 0 ? ea : eb), an = anionBinarioDe(vuelta == 0 ? eb : ea);
            if (cat >= 0 && an >= 0 && existe(cat, an)) return da(deCompuesto(cat, an, MINERAL), 2);
        }
        return c;
    }
    if (a.clase == COMPUESTO && b.clase == COMPUESTO) return c;
    // Un elemento con el compuesto de otro.
    const Que& el = a.clase == ELEMENTO ? a : b;
    const Que& co = a.clase == ELEMENTO ? b : a;
    const int e = el.a, catX = co.a;
    // 5: las sales del oxido.
    if (co.b == A_OXIDO) {
        const int an = anionDeOxidoCon(e);
        if (an >= 0 && existe(catX, an)) return da(deCompuesto(catX, an, MINERAL), 2);
    }
    // 6: el mas reactivo desplaza al menos.
    const int catY = cationDeElemento(e);
    if (catY >= 0 && el.forma != MINERAL && el.forma != BLOQUE) {
        const int ry = reactividad(e), rx = reactividad(cation(catX));
        if (ry >= 0 && rx >= 0 && ry < rx && existe(catY, co.b)) return da(deCompuesto(catY, co.b, MINERAL), 1);
    }
    // 2: carbono o hidrogeno puros reducen.
    if ((e == E_C || e == E_H) && el.forma == PURO)
        return da(deElemento(cation(catX), PURO), co.forma == BLOQUE ? 4 : 1);
    return c;
}


// ---------------------------------------------------------------------------
// EL HORNO, SEGUNDA PARTE: LO DEL SEGUNDO REPARTO
// ---------------------------------------------------------------------------
// Se mira ANTES que las siete reglas de arriba, y solo donde ellas no decian
// nada (o donde lo nuevo es mas fino), asi que lo de siempre sigue saliendo.
//
//   8.  ALEACIONES DE VARIOS. Una aleacion (o un metal) con otro metal u otra
//       aleacion: si entre los dos juntan justo los metales de una con nombre
//       (cobre-niquel + zinc = ALPACA), sale esa.
//   9.  PAREJAS NUEVAS. Dos de los 68 que se alean que no estaban: cobre +
//       rutenio, hierro + carbono (acero al carbono, los dos PUROS)...
//   10. BINARIOS NUEVOS. Un metal con fosforo, arsenico, antimonio, silicio o
//       boro que no vayan los dos puros: fosfuro, arseniuro, antimoniuro...
//   11. EL OTRO ESTADO. Un compuesto con una PEPITA de su mismo metal: el del
//       otro estado de oxidacion (cloruro de cobre + pepita de cobre = cloruro
//       de cobre I).
//   12. SALES NUEVAS. Un compuesto con un elemento (ver SALES): el oxido con
//       molibdeno da molibdato; el carburo con nitrogeno, cianuro; el cianuro
//       con azufre, tiocianato; el sulfato con hidrogeno, bisulfato... Los
//       metales, en MINERAL o en BLOQUE (en puro, polvo o pepita desplazan,
//       regla 6).
//   13. CON LO DEL MUNDO. El hidroxido con hojas da acetato; el carbonato,
//       oxalato; el acetato, citrato... Y con NIEVE, las sales cristalizan en
//       su HIDRATO.
//   14. MINERALES NATURALES. Dos compuestos distintos (o un metal en mineral o
//       bloque con un compuesto) que juntan justo los elementos de un mineral
//       natural lo forman: sulfuro de cobre + sulfuro de hierro = CALCOPIRITA;
//       carbonato de cobre + hidroxido de cobre = MALAQUITA (o AZURITA, segun
//       las formas que se pongan).
//   15. FUNDIR UN NATURAL. Con carbon, caliza o consigo mismo da su metal
//       principal; con piedra (fundente de silice), el SEGUNDO metal que
//       lleve; con hojas, su no metal (el azufre de la calcopirita).
inline int anionBinario2De(int e) {
    for (int an = A_FOSFURO; an <= A_BORURO; ++an) if (anion(an).elemento == e) return an;
    if (e == 44) return A_ESTANNURO;
    return -1;
}
struct Sal { uint8_t de; uint8_t con; uint8_t da; };
inline const Sal* sales(int& n) {
    static const Sal S[] = {
        { A_OXIDO, 37, A_MOLIBDATO }, { A_OXIDO, 66, A_TUNGSTATO }, { A_OXIDO, 19, A_VANADATO },
        { A_OXIDO, 18, A_TITANATO }, { A_OXIDO, 10, A_ALUMINATO }, { A_OXIDO, 36, A_NIOBATO },
        { A_OXIDO, 65, A_TANTALATO }, { A_OXIDO, 44, A_ESTANNATO }, { A_OXIDO, 45, A_ANTIMONIATO },
        { A_OXIDO, 21, A_PERMANGANATO }, { A_OXIDO, E_SE, A_SELENIATO }, { A_OXIDO, E_I, A_YODATO },
        { A_OXIDO, E_BR, A_BROMATO }, { A_OXIDO, E_CL, A_CLORATO }, { A_OXIDO, E_O, A_PEROXIDO },
        { A_CARBONATO, E_H, A_BICARBONATO }, { A_SULFATO, E_H, A_BISULFATO }, { A_SULFATO, E_S, A_TIOSULFATO },
        { A_SULFURO, E_O, A_SULFITO }, { A_NITRURO, E_O, A_NITRITO }, { A_CLORURO, E_O, A_HIPOCLORITO },
        { A_CLORATO, E_O, A_PERCLORATO }, { A_CARBURO, E_N, A_CIANURO }, { A_CIANURO, E_S, A_TIOCIANATO },
        { A_CIANURO, 22, A_FERROCIANURO }, { A_CROMATO, 20, A_DICROMATO }, { A_SELENIURO, E_O, A_SELENITO },
        { A_FOSFATO, 12, A_PIROFOSFATO }, { A_BORATO, 3, A_METABORATO }, { A_ARSENIATO, 29, A_ARSENITO },
        { A_NITRURO, E_H, A_AMIDA }, { A_NITRURO, E_N, A_AZIDA }, { A_SILICATO, E_F, A_FLUOROSILICATO },
        { A_HIDRURO, E_C, A_FORMIATO },
        // con las listas del hierro y del zinc
        { A_OXIDO, 22, A_FERRITO }, { A_OXIDO, 26, A_ZINCATO }, { A_FERRITO, E_O, A_FERRATO },
        { A_CROMATO, E_H, A_CROMITO }, { A_HIDROXIDO, E_CL, A_OXICLORURO }, { A_HIDROXIDO, E_BR, A_OXIBROMURO },
        { A_HIDROXIDO, E_S, A_SULFATO_BASICO }, { A_HIDROXIDO, E_C, A_CARBONATO_BASICO },
        { A_HIDROXIDO, E_N, A_NITRATO_BASICO }, { A_HIDROXIDO, E_O, A_OXIHIDROXIDO },
        { A_CARBURO, E_O, A_CARBONILO }, { A_FERROCIANURO, E_O, A_FERRICIANURO },
        { A_FOSFATO, E_H, A_HIDROGENOFOSFATO }, { A_HIDROGENOFOSFATO, E_H, A_DIHIDROGENOFOSFATO },
        { A_VANADATO, 19, A_PIROVANADATO }, { A_SULFURO, E_H, A_HIDROGENOSULFURO }, { A_SULFURO, E_S, A_DISULFURO },
        { A_SULFITO, E_S, A_DITIONATO }, { A_SULFATO, E_O, A_PERSULFATO }, { A_SILICATO, 11, A_METASILICATO },
        // con la lista del estano
        { A_ESTANNATO, E_H, A_ESTANNITO }, { A_SULFURO, 44, A_TIOESTANNATO }, { A_HIDROXIDO, 44, A_HIDROXIESTANNATO },
        { A_CLORURO, 44, A_CLOROESTANNATO }, { A_FLUORURO, 44, A_FLUOROESTANNATO }, { A_BROMURO, 44, A_BROMOESTANNATO },
        { A_YODURO, 44, A_YODOESTANNATO }, { A_FLUORURO, E_O, A_OXIFLUORURO }, { A_FOSFURO, E_S, A_TIOFOSFATO },
    };
    n = (int)(sizeof(S) / sizeof(S[0]));
    return S;
}
struct SalDelMundo { uint8_t de; Fuente con; uint8_t da; };
inline const SalDelMundo* salesDelMundo(int& n) {
    static const SalDelMundo S[] = {
        { A_HIDROXIDO, F_VEGETAL, A_ACETATO }, { A_CARBONATO, F_VEGETAL, A_OXALATO },
        { A_ACETATO, F_VEGETAL, A_CITRATO }, { A_OXALATO, F_VEGETAL, A_TARTRATO },
        { A_CITRATO, F_VEGETAL, A_ESTEARATO }, { A_CARBONATO, F_SILICE, A_SILICATO },
        { A_FLUORURO, F_SILICE, A_FLUOROSILICATO },
        // las sales organicas, una tras otra
        { A_ESTEARATO, F_VEGETAL, A_PALMITATO }, { A_PALMITATO, F_VEGETAL, A_LAURATO },
        { A_LAURATO, F_VEGETAL, A_OLEATO }, { A_TARTRATO, F_VEGETAL, A_LACTATO },
        { A_LACTATO, F_VEGETAL, A_GLUCONATO }, { A_GLUCONATO, F_VEGETAL, A_BENZOATO },
        { A_BENZOATO, F_VEGETAL, A_SALICILATO }, { A_SALICILATO, F_VEGETAL, A_ACETILACETONATO },
    };
    n = (int)(sizeof(S) / sizeof(S[0]));
    return S;
}
// De que esta hecho un compuesto.
inline Conj conjDeCompuesto(const Que& q) {
    Conj s;
    s.mete(cation(q.a));
    s.mete(formulaLeidaDeAnion(q.b).conj);
    if (q.hidrato) { s.mete(E_O); s.mete(E_H); }
    return s;
}
// El segundo metal de un natural, y su no metal (ni oxigeno ni hidrogeno); o -1.
inline int segundoMetalDeNatural(int n) {
    const Formula& f = formulaDeNatural(n);
    for (int k = 1; k < f.n; ++k) if (cationDeElemento(f.e[k]) >= 0 && elemento(f.e[k]).tipo == METAL) return f.e[k];
    return -1;
}
inline int noMetalDeNatural(int n) {
    const Formula& f = formulaDeNatural(n);
    for (int k = 1; k < f.n; ++k)
        if (cationDeElemento(f.e[k]) < 0 && f.e[k] != E_O && f.e[k] != E_H) return f.e[k];
    return -1;
}

// ---------------------------------------------------------------------------
// EL HORNO, TERCERA PARTE: LAS SUSTANCIAS CALCULADAS (Moleculas.h)
// ---------------------------------------------------------------------------
// Son mas de cien millones y no caben en ningun inventario creativo: se HACEN.
// Cada una sale de otra con un paso de horno, asi que a cualquiera se llega.
//
//   COMO EMPIEZAN (desde lo de siempre)
//     carbono + hidrogeno ...................... METANO
//     aleacion de dos + uno de sus metales ...... esa aleacion CON LEY (55-45)
//     dos compuestos del mismo anion ........... SAL DOBLE (dos oxidos: VIDRIO)
//     dos polvos del mismo metal ............... SAL MIXTA
//     bloque de compuesto + pepita de otro ..... el compuesto DOPADO
//     polvo de carburo, nitruro, boruro u
//       oxido + lingote de un metal ............ COMPOSITE
//     polvo de compuesto + nieve ............... SOLUCION al 10 en agua
//
//   COMO CAMBIAN (una sustancia calculada con...)
//     carbon o caliza (calor) .. funde y evapora: solido -> liquido -> gas -> solido
//     nieve (frio o agua) ...... las sales se hidratan; lo demas se enfria
//     hojas, lena .............. la variante: ramificacion, tratamiento, grado, disolvente...
//     piedra, pedernal ......... el ajuste fino: posicion, ley de 1 en 1, refuerzo, concentracion
//     ella misma (solida) ...... su BLOQUE
//     carbono .................. un carbono mas en la cadena (del metano al tetracontano)
//     oxigeno .................. alcohol -> aldehido -> cetona -> acido -> diol -> ...
//     nitrogeno, azufre, halogenos, fosforo, silicio: sus grupos (amina, tiol, cloro...)
//     hidrogeno ................ en frasco, la insaturacion (eno, ino, ciclo); en otra forma, deuterado
//     un metal ................. con un acido organico, su SAL; con una aleacion, sube
//                                o baja la ley, o entra de tercero (y de cuarto)
//     otro organico ............ un POLIMERO
inline bool cadenaDe(int e, const int*& grupos, int& ng, const int*& prefijos, int& np) {
    using namespace Mol;
    static const int GO[] = { G_ALCOHOL, G_ALDEHIDO, G_CETONA, G_ACIDO, G_DIOL, G_DIOICO, G_ETER, G_PEROXIDO,
                              G_ESTER_METILICO, G_ESTER_ETILICO };
    static const int GN[] = { G_AMINA, G_AMIDA, G_NITRILO, G_NITRO, G_ISOCIANATO };
    static const int GS[] = { G_TIOL, G_SULFONICO };
    static const int GF[] = { G_FLUORO }, GCL[] = { G_CLORO }, GBR[] = { G_BROMO }, GI[] = { G_YODO };
    static const int GP[] = { G_FOSFATO }, GSI[] = { G_SILANO };
    static const int PO[] = { 1, 8, 14, 15 }, PN[] = { 2, 7, 10 }, PS[] = { 9 }, PF[] = { 3 }, PCL[] = { 4 }, PBR[] = { 5 },
                     PI[] = { 6 }, PP[] = { 13 }, PSI[] = { 11, 12 };
    #define QUIMICA_CADENA(G, P) { grupos = G; ng = (int)(sizeof(G) / sizeof(G[0])); prefijos = P; np = (int)(sizeof(P) / sizeof(P[0])); return true; }
    switch (e) {
        case E_O:  QUIMICA_CADENA(GO, PO)
        case E_N:  QUIMICA_CADENA(GN, PN)
        case E_S:  QUIMICA_CADENA(GS, PS)
        case E_F:  QUIMICA_CADENA(GF, PF)
        case E_CL: QUIMICA_CADENA(GCL, PCL)
        case E_BR: QUIMICA_CADENA(GBR, PBR)
        case E_I:  QUIMICA_CADENA(GI, PI)
        case 12:   QUIMICA_CADENA(GP, PP)
        case 11:   QUIMICA_CADENA(GSI, PSI)
        default:   return false;
    }
    #undef QUIMICA_CADENA
}
inline Coccion coccionMol(BlockType x, BlockType y) {
    using namespace Mol;
    Coccion c;
    auto da = [&c](BlockType sale, int cuantas) { if (sale != BLOCK_AIR) { c.sale = sale; c.cuantas = cuantas; } return c; };
    const bool mx = Mol::es(x), my = Mol::es(y);
    if (mx && my) {
        if (x == y) {
            if (estadoDe(x) == SOLIDO) return da(de(familiaDe(x), EN_BLOQUE, parametrosDe(x)), 1);
            return c;
        }
        if (familiaDe(x) == ORGANICO && familiaDe(y) == ORGANICO) {
            const uint32_t a = parametrosDe(x), b = parametrosDe(y);
            const uint32_t m = (campo(a, 0, 6) + campo(b, 0, 6)) * 7u + campo(a, 6, 5) + campo(b, 6, 5) + campo(a, 19, 2) + campo(b, 19, 2);
            return da(nueva(POLIMERO, m % (uint32_t)N_POLIMEROS), 1);
        }
        return c;
    }
    if (!mx && !my) return c;
    const BlockType m = mx ? x : y, o = mx ? y : x;
    const int fam = familiaDe(m), est = estadoDe(m);
    const uint32_t p = parametrosDe(m);
    auto otra = [&](uint32_t q) { return (q != p && valido(fam, q)) ? de(fam, est, q) : BLOCK_AIR; };
    // Suma `paso` al campo, dando la vuelta, hasta dar con una que exista.
    auto ciclo = [&](int s, int b, int mod, int paso) {
        uint32_t v = campo(p, s, b);
        for (int k = 0; k < mod; ++k) {
            v = (v + (uint32_t)paso) % (uint32_t)mod;
            const uint32_t q = pon(p, s, b, v);
            if (q != p && valido(fam, q)) return de(fam, est, q);
        }
        return BLOCK_AIR;
    };
    const Fuente f = fuenteDe(o);
    if (f != F_NADA) {
        if (est == EN_BLOQUE) return f == F_REDUCTOR ? da(de(fam, SOLIDO, p), 2) : c;
        switch (f) {
            case F_REDUCTOR: return da(de(fam, (est + 1) % 3, p), 1);
            case F_AGUA:
                if (fam == SAL_ORGANICA) return da(ciclo(15, 3, 8, 1), 1);
                if (fam == SAL_DOBLE) return da(ciclo(19, 3, 8, 1), 1);
                if (fam == SAL_MIXTA) return da(ciclo(20, 3, 8, 1), 1);
                if (fam == LEY2) return da(nueva(INTERMETALICO, p & 0x3FFFu), 1);       // templada de golpe
                return da(de(fam, (est + 2) % 3, p), 1);
            case F_VEGETAL:
                switch (fam) {
                    case ORGANICO: return da(ciclo(22, 2, 4, 1), 1);
                    case ORGANICO2: return da(ciclo(18, 4, 16, 1), 1);
                    case SAL_ORGANICA: return da(ciclo(12, 3, 8, 1), 1);
                    case LEY2: case LEY3: return da(ciclo(21, 3, 8, 1), 1);
                    case DOPADO: return da(ciclo(20, 4, 16, 1), 1);
                    case POLIMERO: return da(ciclo(6, 3, 8, 1), 1);
                    case SOLUCION: return da(ciclo(13, 3, 8, 1), 1);
                    case CERAMICA: return da(ciclo(18, 2, 4, 1), 1);
                    case COMPOSITE: return da(ciclo(13, 2, 4, 1), 1);
                    default: return c;
                }
            case F_SILICE:
                switch (fam) {
                    case ORGANICO: case ORGANICO2: return da(ciclo(11, 3, 8, 1), 1);
                    case LEY2: return da(ciclo(14, 7, 128, 1), 1);
                    case POLIMERO: return da(ciclo(9, 4, 16, 1), 1);
                    case SOLUCION: return da(ciclo(16, 7, 128, 10), 1);
                    case COMPOSITE: return da(ciclo(15, 7, 128, 5), 1);
                    case INTERMETALICO: return da(ciclo(14, 3, 8, 1), 1);
                    default: return c;
                }
            default: return c;
        }
    }
    if (!Quimica::enRango(o) || Mol::enRango(o)) return c;
    const Que q = queEs(o);
    if (q.clase != ELEMENTO) return c;
    const int e = q.a, cat = cationDeElemento(e), ale = aleanteDeElemento(e);
    switch (fam) {
        case ORGANICO: {
            const int n = (int)campo(p, 0, 6), g = (int)campo(p, 6, 5), k = (int)campo(p, 14, 4), u = (int)campo(p, 19, 2);
            if (e == E_C) return da(otra(pon(p, 0, 6, (uint32_t)(n + 1))), 1);
            if (e == E_H) return q.forma == PURO ? da(ciclo(19, 2, 4, 1), 1) : da(otra(p ^ (1u << 21)), 1);
            if (cat >= 0 && g == G_ACIDO && n <= 24)
                return da(nueva(SAL_ORGANICA, (uint32_t)cat | ((uint32_t)n << 6) | (u == 1 ? (1u << 12) : 0u)), 1);
            const int *gs = nullptr, *ps = nullptr;
            int ng = 0, np = 0;
            if (!cadenaDe(e, gs, ng, ps, np)) return c;
            int en = -1;
            for (int i = 0; i < ng; ++i) if (gs[i] == g) en = i;
            if (g == G_ALCANO || en >= 0) {
                for (int i = 1; i <= ng; ++i) {
                    const BlockType s = otra(pon(p, 6, 5, (uint32_t)gs[(en + i + ng) % ng]));
                    if (s != BLOCK_AIR) return da(s, 1);
                }
                return c;
            }
            int ep = -1;
            for (int i = 0; i < np; ++i) if (ps[i] == k) ep = i;
            if (k == 0 || ep >= 0) return da(otra(pon(p, 14, 4, (uint32_t)ps[(ep + 1) % np])), 1);
            // Ya tenia un sustituyente de otro elemento: pasa a tener dos.
            const uint32_t k1 = (uint32_t)(k < ps[0] ? k : ps[0]), k2 = (uint32_t)(k < ps[0] ? ps[0] : k);
            return da(nueva(ORGANICO2, (p & 0x3FFFu) | (k1 << 14) | (k2 << 18)), 1);
        }
        case ORGANICO2:
            if (e == E_C) return da(otra(pon(p, 0, 6, campo(p, 0, 6) + 1u)), 1);
            if (e == E_O) return da(ciclo(6, 5, N_GRUPOS, 1), 1);
            return c;
        case SAL_ORGANICA:
            if (e == E_C) return da(otra(pon(p, 6, 6, campo(p, 6, 6) + 1u)), 1);
            if (e == E_O) return da(ciclo(12, 3, 8, 1), 1);
            if (cat == (int)campo(p, 0, 6)) return da(otra(p ^ (1u << 18)), 1);
            return c;
        case LEY2: {
            const int a = (int)campo(p, 0, 7), b = (int)campo(p, 7, 7), pc = (int)campo(p, 14, 7);
            if (ale == a) return da(otra(pon(p, 14, 7, (uint32_t)(pc + 5 > 99 ? 99 : pc + 5))), 1);
            if (ale == b) return da(otra(pon(p, 14, 7, (uint32_t)(pc - 5 < 1 ? 1 : pc - 5))), 1);
            if (ale < 0) return c;
            const int lo = ale < a ? ale : a, hi = ale > b ? ale : b, med = a + b + ale - lo - hi;
            return da(nueva(LEY3, (uint32_t)lo | ((uint32_t)med << 7) | ((uint32_t)hi << 14)), 1);
        }
        case LEY3: {
            int v[4] = { (int)campo(p, 0, 7), (int)campo(p, 7, 7), (int)campo(p, 14, 7), ale };
            if (ale < 0) return c;
            if (ale == v[0] || ale == v[1] || ale == v[2]) return da(ciclo(21, 3, 8, 1), 1);
            for (int i = 3; i > 0 && v[i] < v[i - 1]; --i) { const int t = v[i]; v[i] = v[i - 1]; v[i - 1] = t; }
            if (v[3] >= 64) return c;
            return da(nueva(LEY4, (uint32_t)v[0] | ((uint32_t)v[1] << 6) | ((uint32_t)v[2] << 12) | ((uint32_t)v[3] << 18)), 1);
        }
        case DOPADO:
            if (e == (int)campo(p, 13, 7)) return da(ciclo(20, 4, 16, 1), 1);
            return c;
        case INTERMETALICO:
            if (ale == (int)campo(p, 0, 7)) return da(ciclo(14, 3, 8, 1), 1);
            if (ale == (int)campo(p, 7, 7)) return da(ciclo(17, 3, 8, 1), 1);
            return c;
        case POLIMERO:
            if (e == E_C) return da(ciclo(0, 6, 64, 1), 1);
            if (cat >= 0) return da(ciclo(13, 4, 16, 1), 1);             // un pigmento
            return c;
        case CERAMICA: {
            const int c1 = (int)campo(p, 0, 6), c2 = (int)campo(p, 6, 6), c3 = (int)campo(p, 12, 6);
            if (e == E_O) return da(ciclo(18, 2, 4, 1), 1);
            if (cat < 0 || c3 != c2 || cat == c1 || cat == c2) return c;
            const int lo = cat < c1 ? cat : c1, hi = cat > c2 ? cat : c2, med = c1 + c2 + cat - lo - hi;
            return da(otra((p & ~0x3FFFFu) | (uint32_t)lo | ((uint32_t)med << 6) | ((uint32_t)hi << 12)), 1);
        }
        case COMPOSITE:
            if (ale == (int)campo(p, 0, 7)) return da(ciclo(15, 7, 128, 5), 1);
            for (int k = 0; k < 4; ++k)
                if (anion(refuerzoAnion(k)).elemento == e) return da(otra(pon(p, 13, 2, (uint32_t)k)), 1);
            return c;
        default:
            return c;
    }
}
inline Coccion coccion(BlockType x, BlockType y) {
    if (Mol::enRango(x) || Mol::enRango(y)) return coccionMol(x, y);
    Coccion c;
    const bool qx = es(x), qy = es(y);
    if (!qx && !qy) return c;
    auto da = [&c](BlockType sale, int cuantas) { if (sale != BLOCK_AIR) { c.sale = sale; c.cuantas = cuantas; } return c; };
    // El puesto de la forma, seguido (para elegir entre los que tienen la misma formula).
    auto ord = [](Forma f) { return f == MINERAL ? 0 : (f == POLVO ? 1 : (f == BLOQUE ? 2 : (f == PURO ? 3 : 4))); };
    if (qx != qy) {
        const Que q = queEs(qx ? x : y);
        const Fuente f = fuenteDe(qx ? y : x);
        if (f == F_NADA || q.clase == PROPIA) return c;
        // 17. LOS 900 (QuimicaReparto900.h): con carbon o caliza se reducen a
        // su elemento principal (el primero de la formula); con lo demas, nada.
        if (q.clase == EXTRA) return f == F_REDUCTOR ? da(deElemento(q.a, PURO), q.forma == BLOQUE ? 4 : 1) : c;
        if (q.clase == NATURAL) {
            // 15
            if (f == F_REDUCTOR) return da(deElemento(q.a, PURO), q.forma == BLOQUE ? 4 : 1);
            if (f == F_SILICE) return da(deElemento(segundoMetalDeNatural(q.n), PURO), 1);
            if (f == F_VEGETAL) return da(deElemento(noMetalDeNatural(q.n), PURO), 1);
            return c;
        }
        if (q.clase == COMPUESTO) {
            // 13
            if (f == F_AGUA) {
                if (q.hidrato || q.estado != 0) return c;
                da(deHidrato(q.a, q.b), 1);
                // Lo que no cristaliza con agua, en polvo, se disuelve.
                if (c.sale == BLOCK_AIR && q.forma == POLVO)
                    da(Mol::nueva(Mol::SOLUCION, (uint32_t)q.a | ((uint32_t)q.b << 6) | (10u << 16)), 1);
                return c;
            }
            int n; const SalDelMundo* S = salesDelMundo(n);
            for (int k = 0; k < n; ++k)
                if (S[k].de == q.b && S[k].con == f && existe(q.a, S[k].da)) return da(deCompuesto(q.a, S[k].da, MINERAL), 1);
        }
        if (f == F_AGUA) return c;
        return coccionBase(x, y);
    }
    const Que a = queEs(x), b = queEs(y);
    if (a.clase == EXTRA || b.clase == EXTRA) {
        // 17. Una de los 900 con otra de los 900, o con el elemento suelto, del
        // MISMO elemento principal: se funden en el elemento puro. Lo demas, nada
        // (asi ninguna receta de antes cambia).
        const int ea = (a.clase == EXTRA || a.clase == ELEMENTO) ? a.a : -1;
        const int eb = (b.clase == EXTRA || b.clase == ELEMENTO) ? b.a : -1;
        if (ea >= 0 && ea == eb) return da(deElemento(ea, PURO), (a.forma == BLOQUE || b.forma == BLOQUE) ? 4 : 1);
        return c;
    }
    if (a.clase == NATURAL || b.clase == NATURAL) {
        // 15
        const Que& m = a.clase == NATURAL ? a : b;
        const Que& o = a.clase == NATURAL ? b : a;
        if (o.clase == NATURAL) {
            if (o.n == m.n) return da(deElemento(m.a, PURO), (a.forma == BLOQUE || b.forma == BLOQUE) ? 4 : 1);
            return c;
        }
        if (o.clase == ELEMENTO && (o.a == E_C || o.a == E_H) && o.forma == PURO)
            return da(deElemento(m.a, PURO), m.forma == BLOQUE ? 4 : 1);
        return c;
    }
    if (a.clase == PROPIA || b.clase == PROPIA || a.clase == ALEACION || b.clase == ALEACION) {
        // 8
        auto conj = [](const Que& q, Conj& s) {
            if (q.clase == ALEACION) { s.mete(metalDeAleacion(q.a)); s.mete(metalDeAleacion(q.b)); return true; }
            if (q.clase == PROPIA) { s.mete(formulaDePropia(q.n).conj); return true; }
            if (q.clase == ELEMENTO && aleanteDeElemento(q.a) >= 0) { s.mete(q.a); return true; }
            return false;
        };
        Conj sa, sb;
        if (!conj(a, sa) || !conj(b, sb)) return c;
        Conj s = sa; s.mete(sb);
        // 16. LOS GRADOS. Una aleacion con nombre y MAS de uno de sus metales
        // pasa al siguiente grado de los mismos metales (el acero AISI 1006
        // con carbono da el 1008, y asi hasta el 1095), y del ultimo al primero.
        if ((a.clase == ALEACION) != (b.clase == ALEACION)) {
            // Una aleacion de dos con MAS de uno de sus metales: la misma, con su ley.
            const Que& al = a.clase == ALEACION ? a : b;
            const Que& ot = a.clase == ALEACION ? b : a;
            const int i = ot.clase == ELEMENTO ? aleanteDeElemento(ot.a) : -1;
            if (i >= 0 && (i == al.a || i == al.b)) {
                const int lo = al.a < al.b ? al.a : al.b, hi = al.a < al.b ? al.b : al.a;
                return da(Mol::nueva(Mol::LEY2, (uint32_t)lo | ((uint32_t)hi << 7) | ((uint32_t)(i == lo ? 55 : 45) << 14)), 1);
            }
        }
        if ((a.clase == PROPIA) != (b.clase == PROPIA)) {
            const Que& pr = a.clase == PROPIA ? a : b;
            const Que& ot = a.clase == PROPIA ? b : a;
            if (ot.clase == ELEMENTO && s == (a.clase == PROPIA ? sa : sb)) {
                const std::vector<int>& g = propiasDe(s);
                for (size_t k = 0; k < g.size() && g.size() > 1; ++k)
                    if (g[k] == pr.n) return da(dePropia(g[(k + 1) % g.size()], PURO), 1);
                return c;
            }
        }
        if (s.cuantos() < 3 || s == sa || s == sb) return c;
        const std::vector<int>& v = propiasDe(s);
        if (v.empty()) return c;
        // Donde hay muchos grados se empieza por el primero (a los demas se llega con la 16).
        if (v.size() > 3) return da(dePropia(v[0], PURO), 2);
        return da(dePropia(v[(size_t)((ord(a.forma) + ord(b.forma)) % (int)v.size())], PURO), 2);
    }
    if (a.clase == ELEMENTO && b.clase == ELEMENTO) {
        if (a.a == b.a) return coccionBase(x, y);
        // Carbono + hidrogeno: el metano, de donde salen todos los organicos.
        if ((a.a == E_C && b.a == E_H) || (a.a == E_H && b.a == E_C)) return da(Mol::nueva(Mol::ORGANICO, 1u), 2);
        // 9 y 10
        const int ia = aleanteDeElemento(a.a), ib = aleanteDeElemento(b.a);
        int cat = -1, an = -1;
        for (int vuelta = 0; vuelta < 2 && an < 0; ++vuelta) {
            const int e1 = a.a < b.a ? a.a : b.a, e2 = a.a < b.a ? b.a : a.a;     // siempre en el mismo orden
            const int c0 = cationDeElemento(vuelta == 0 ? e1 : e2), n0 = anionBinario2De(vuelta == 0 ? e2 : e1);
            if (c0 >= 0 && n0 >= 0 && existe(c0, n0)) { cat = c0; an = n0; }
        }
        const bool polvo = a.forma == POLVO || b.forma == POLVO;
        const bool puros = a.forma == PURO && b.forma == PURO;
        if (parejaVieja(ia, ib)) {
            if (an >= 0 && polvo) return da(deCompuesto(cat, an, MINERAL), 2);
            return coccionBase(x, y);
        }
        if (ia >= 0 && ib >= 0) {
            if (an >= 0 && !puros) return da(deCompuesto(cat, an, MINERAL), 2);
            if (!puros) { const Coccion v = coccionBase(x, y); if (v.sale != BLOCK_AIR) return v; }
            return da(deAleacionDe(ia, ib, PURO), 2);
        }
        if (an >= 0) return da(deCompuesto(cat, an, MINERAL), 2);
        return coccionBase(x, y);
    }
    if (a.clase == COMPUESTO && b.clase == COMPUESTO) {
        // 14
        if (x != y) {
            Conj s = conjDeCompuesto(a); s.mete(conjDeCompuesto(b));
            const std::vector<int>& v = naturalesDe(s);
            if (!v.empty())
                return da(deNatural(v[(size_t)((ord(a.forma) + ord(b.forma) + a.estado + b.estado +
                                               (a.hidrato ? 1 : 0) + (b.hidrato ? 1 : 0)) % (int)v.size())], MINERAL), 1);
            if (a.estado == 0 && b.estado == 0 && !a.hidrato && !b.hidrato) {
                if (a.a != b.a && a.b == b.b) {
                    // Dos metales con el mismo anion: la sal doble (o, si son dos oxidos, un vidrio).
                    const uint32_t c1 = (uint32_t)(a.a < b.a ? a.a : b.a), c2 = (uint32_t)(a.a < b.a ? b.a : a.a);
                    const BlockType r = a.b == A_OXIDO ? Mol::nueva(Mol::CERAMICA, c1 | (c2 << 6) | (c2 << 12))
                                                       : Mol::nueva(Mol::SAL_DOBLE, c1 | (c2 << 6) | ((uint32_t)a.b << 12));
                    if (r != BLOCK_AIR) return da(r, 1);
                }
                if (a.a == b.a && a.b != b.b && a.forma == POLVO && b.forma == POLVO) {
                    // Dos polvos del mismo metal: la sal mixta.
                    const uint32_t n1 = (uint32_t)(a.b < b.b ? a.b : b.b), n2 = (uint32_t)(a.b < b.b ? b.b : a.b);
                    const BlockType r = Mol::nueva(Mol::SAL_MIXTA, (uint32_t)a.a | (n1 << 6) | (n2 << 13));
                    if (r != BLOCK_AIR) return da(r, 1);
                }
            }
        }
        return coccionBase(x, y);
    }
    // Un elemento con un compuesto.
    const Que& el = a.clase == ELEMENTO ? a : b;
    const Que& co = a.clase == ELEMENTO ? b : a;
    const int e = el.a, ecat = cation(co.a);
    if (e == ecat) {
        // 11
        if (el.forma == PEPITA && co.estado == 0 && !co.hidrato && estado2DeElemento(ecat) >= 0)
            return da(deEstado2(co.a, co.b, MINERAL), 2);
        return coccionBase(x, y);
    }
    const bool metal = cationDeElemento(e) >= 0;
    const bool vale = metal ? (el.forma == MINERAL || el.forma == BLOQUE) : !((e == E_C || e == E_H) && el.forma == PURO);
    if (vale) {
        if (metal) {
            // 14
            Conj s = conjDeCompuesto(co); s.mete(e);
            const std::vector<int>& v = naturalesDe(s);
            if (!v.empty())
                return da(deNatural(v[(size_t)((ord(el.forma) + ord(co.forma) + co.estado) % (int)v.size())], MINERAL), 1);
        }
        // 12
        int n; const Sal* S = sales(n);
        for (int k = 0; k < n; ++k)
            if (S[k].de == co.b && S[k].con == e && existe(co.a, S[k].da)) return da(deCompuesto(co.a, S[k].da, MINERAL), 2);
    }
    const Coccion v = coccionBase(x, y);
    if (v.sale != BLOCK_AIR) return v;
    if (co.estado == 0 && !co.hidrato) {
        // Un bloque de compuesto con una pepita de otro elemento: el cristal dopado.
        if (co.forma == BLOQUE && el.forma == PEPITA)
            return da(Mol::nueva(Mol::DOPADO, (uint32_t)co.a | ((uint32_t)co.b << 6) | ((uint32_t)e << 13)), 1);
        // Polvo de carburo, nitruro, boruro u oxido en un lingote: el composite.
        const int i = aleanteDeElemento(e);
        if (co.forma == POLVO && el.forma == PURO && i >= 0)
            for (int k = 0; k < 4; ++k)
                if (Mol::refuerzoAnion(k) == co.b)
                    return da(Mol::nueva(Mol::COMPOSITE, (uint32_t)i | ((uint32_t)co.a << 7) | ((uint32_t)k << 13) | (10u << 15)), 1);
    }
    return c;
}

// ---------------------------------------------------------------------------
// EN LA ROCA
// ---------------------------------------------------------------------------
// La mena (un BLOQUE de compuesto) que esconde esta piedra, o BLOCK_AIR. Solo
// los aniones que forman minerales, y mas de los metales comunes que de los
// raros; los raros, ademas, solo en lo hondo.
inline BlockType menaAqui(int hondura, uint32_t azar) {
    if ((azar & 7u) == 1u) {
        // Otra de cada ocho: la mena de un MINERAL NATURAL (calcopirita, galena, cuarzo...).
        const int n = (int)((azar >> 3) % (uint32_t)numNaturales());
        if (natural(n).tex >= 'a') return BLOCK_AIR;            // los de laboratorio no salen en la roca
        int ab = elemento(formulaDeNatural(n).e[0]).abundancia;
        if (ab <= 0) ab = 1;
        if ((int)((azar >> 16) & 3u) >= ab) return BLOCK_AIR;
        if (ab == 1 && hondura < 30) return BLOCK_AIR;
        if (ab == 2 && hondura < 12) return BLOCK_AIR;
        return deNatural(n, BLOQUE);
    }
    if ((azar & 7u) != 0u) return BLOCK_AIR;                    // una de cada ocho de las que preguntan
    const int cat = (int)((azar >> 3) % (uint32_t)N_CATIONES);
    const int an = (int)((azar >> 10) % (uint32_t)N_ANIONES);
    if (!anion(an).mena || !existe(cat, an)) return BLOCK_AIR;
    const int ab = elemento(cation(cat)).abundancia;
    if (ab <= 0) return BLOCK_AIR;
    if ((int)((azar >> 16) & 3u) >= ab) return BLOCK_AIR;       // 4 siempre, 1 una de cada cuatro
    if (ab == 1 && hondura < 30) return BLOCK_AIR;
    if (ab == 2 && hondura < 12) return BLOCK_AIR;
    return deCompuesto(cat, an, BLOQUE);
}

} // namespace Quimica
