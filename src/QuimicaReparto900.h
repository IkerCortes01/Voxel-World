// ============================================================================
// QUIMICA: EL REPARTO DE LOS 900 (para los elementos que casi no tenian nada)
// ============================================================================
// PEDIDO: "anade 900 objetos y bloques a todos los elementos que tienen muy
// pocos items y bloques". Se generan en codigo, con quimica de verdad.
//
// MEDIDO (2026-12-06, contando en Quimica.h cada item y bloque en el que
// entra el elemento: sus cinco formas, los compuestos donde es cation o va en
// el anion, las aleaciones de dos, las de varios y los minerales naturales;
// 30.903 en total):
//
//   At 5   Po 5   Pa 5   Ac 5   Ra 5   Fr 5          <- solo sus cinco formas
//   Ru 195 Rh 196 Os 199 Ir 233 Pd 242 Pt 248 Au 258 Te 286
//   Pr 464 Lu 464 Tm 464 Rb 464 Ho 464 Er 464 ... (el resto, de 466 a 17.598)
//
// Los seis radiactivos no son cationes ni se alean, asi que solo tenian sus
// cinco formas. Los metales nobles tienen 9 aniones de los 102 (existe() les
// quita los demas) y el telurio no es cation. Por eso el reparto va asi (ver
// el recuento en tests/test_quimica_900.cpp):
//
//   * los RADIACTIVOS: sus sales y compuestos de verdad (cloruro de radio,
//     dioxido de polonio, polonuros, oxihaluros de actinio, haluros de
//     protactinio IV y V, las sales de francio que se coprecipitan con las de
//     cesio, los astaturos), sus isotopos y sus fuentes de neutrones;
//   * los METALES DEL PLATINO Y EL ORO: los compuestos que no estaban (los
//     tetroxidos, los hexafluoruros, los complejos clorados, los catalizadores
//     con nombre: Wilkinson, Grubbs, Vaska, Karstedt, el cisplatino...), sus
//     minerales con nombre, y las formas en que se venden de verdad: alambre,
//     lamina, granalla, esponja, negro, sobre carbono, malla, crisol, quilates;
//   * el TELURIO: sus oxidos, haluros, acidos y teluratos, y sus minerales;
//   * los siguientes mas pobres (tierras raras, rubidio, hafnio, galio):
//     materiales con nombre (vidrio de didimio, centelleador LSO, Ho:YAG...).
//
// Cada entrada da de UNO a TRES IDs (bits de `formas`): la pieza, su polvo y
// su bloque (MENA si es un mineral natural, BLOQUE si es de laboratorio).
//
// ⚠️ EL PUESTO EN LA TABLA VIAJA EN LOS MUNDOS GUARDADOS: lo nuevo se anade AL
// FINAL, y no se quita ni se reordena nada. Los 900 son justos: un
// static_assert en Quimica.h lo comprueba.
#pragma once
#include <cstdint>

namespace Quimica {

// pieza: la clase de materia del item (MateriaItem.h)
//   'S' cristal (SAL)   'R' roca   'P' polvo   'L' pieza de metal (lingote:
//   alambre, lamina, malla...)   'G' granalla (PEPITA)   'F' frasco (liquido o
//   gas)   'A' aleacion: la pieza se llama "LINGOTE DE ..."
// tex: como el de Natural ('R' roca, 'C' cristal, 'M' metal, 'T' terron; en
//   minuscula, de laboratorio).
// formas: 1 la pieza, 2 su polvo, 4 su bloque.
struct Extra {
    const char* nombre;
    const char* formula;
    uint8_t r, g, b;
    char tex;
    char pieza;
    uint8_t formas;
};
enum : uint8_t { X_PIEZA = 1, X_POLVO = 2, X_BLOQUE = 4, X_TODO = 7 };

inline constexpr Extra EXTRAS[] = {
    // ======================= RADIO =======================
    { "CLORURO DE RADIO",            "Ra Cl",      235, 235, 225, 'c', 'S', 7 },
    { "BROMURO DE RADIO",            "Ra Br",      235, 215, 185, 'c', 'S', 7 },
    { "YODURO DE RADIO",             "Ra I",       230, 210, 150, 'c', 'S', 7 },
    { "FLUORURO DE RADIO",           "Ra F",       225, 230, 240, 'c', 'S', 7 },
    { "NITRATO DE RADIO",            "Ra N O",     240, 240, 235, 'c', 'S', 7 },
    { "SULFATO DE RADIO",            "Ra S O",     235, 240, 240, 't', 'R', 7 },
    { "CARBONATO DE RADIO",          "Ra C O",     235, 235, 225, 't', 'R', 7 },
    { "HIDROXIDO DE RADIO",          "Ra O H",     230, 235, 230, 't', 'R', 7 },
    { "OXIDO DE RADIO",              "Ra O",       220, 220, 210, 't', 'R', 7 },
    { "NITRURO DE RADIO",            "Ra N",        60,  65,  70, 'r', 'R', 7 },
    { "YODATO DE RADIO",             "Ra I O",     235, 230, 220, 'c', 'S', 7 },
    { "CROMATO DE RADIO",            "Ra Cr O",    240, 190,  40, 'c', 'S', 7 },
    { "CLORURO DE RADIO HIDRATADO",  "Ra Cl O H",  225, 235, 245, 'c', 'S', 1 },
    { "BROMURO DE RADIO HIDRATADO",  "Ra Br O H",  230, 225, 215, 'c', 'S', 1 },
    { "PINTURA LUMINOSA DE RADIO",   "Ra Zn S",    170, 230, 120, 'c', 'F', 1 },
    { "POLVO LUMINOSO DE RADIO",     "Ra Zn S Cu", 160, 225, 110, 'c', 'P', 1 },
    { "FUENTE DE NEUTRONES RADIO-BERILIO", "Ra Be", 170, 190, 170, 'm', 'L', 1 },
    { "AGUJA DE RADIO",              "Ra Pt Ir",   205, 210, 215, 'm', 'L', 1 },
    { "SOLUCION DE CLORURO DE RADIO", "Ra Cl O H", 200, 230, 225, 'c', 'F', 1 },
    { "AMALGAMA DE RADIO",           "Ra Hg",      200, 205, 210, 'm', 'L', 1 },
    { "MUESTRA DE RADIO 223",        "Ra",         150, 220, 170, 'c', 'S', 1 },
    { "MUESTRA DE RADIO 224",        "Ra",         155, 225, 175, 'c', 'S', 1 },
    { "MUESTRA DE RADIO 225",        "Ra",         145, 215, 165, 'c', 'S', 1 },
    { "MUESTRA DE RADIO 226",        "Ra",         160, 230, 180, 'c', 'S', 1 },
    { "MUESTRA DE RADIO 228",        "Ra",         140, 210, 160, 'c', 'S', 1 },
    { "SULFATO DE BARIO Y RADIO",    "Ra Ba S O",  235, 235, 230, 't', 'R', 7 },
    { "CLORURO DE BARIO Y RADIO",    "Ra Ba Cl",   235, 240, 235, 'c', 'S', 7 },
    { "BROMURO DE BARIO Y RADIO",    "Ra Ba Br",   235, 225, 200, 'c', 'S', 7 },

    // ======================= POLONIO =======================
    { "DIOXIDO DE POLONIO",          "Po O",       235, 220,  90, 't', 'R', 7 },
    { "MONOXIDO DE POLONIO",         "Po O",        50,  50,  50, 't', 'R', 7 },
    { "CLORURO DE POLONIO II",       "Po Cl",      150,  50,  60, 'c', 'S', 7 },
    { "CLORURO DE POLONIO IV",       "Po Cl",      235, 215,  60, 'c', 'S', 7 },
    { "BROMURO DE POLONIO II",       "Po Br",      110,  50,  70, 'c', 'S', 7 },
    { "BROMURO DE POLONIO IV",       "Po Br",      200,  60,  40, 'c', 'S', 7 },
    { "YODURO DE POLONIO IV",        "Po I",        40,  35,  35, 'c', 'S', 7 },
    { "FLUORURO DE POLONIO IV",      "Po F",       230, 230, 225, 'c', 'S', 7 },
    { "SULFURO DE POLONIO",          "Po S",        35,  35,  40, 'r', 'R', 7 },
    { "SULFATO DE POLONIO",          "Po S O",     225, 230, 200, 't', 'R', 7 },
    { "NITRATO DE POLONIO",          "Po N O",     235, 235, 225, 'c', 'S', 7 },
    { "HIDROXIDO DE POLONIO",        "Po O H",     230, 215, 140, 't', 'R', 7 },
    { "HIDRURO DE POLONIO",          "Po H",       200, 205, 190, 'c', 'F', 1 },
    { "POLONURO DE PLOMO",           "Po Pb",      110, 115, 125, 'm', 'R', 7 },
    { "POLONURO DE SODIO",           "Po Na",      180, 175, 160, 'm', 'R', 7 },
    { "POLONURO DE ZINC",            "Po Zn",      140, 150, 155, 'm', 'R', 7 },
    { "POLONURO DE MERCURIO",        "Po Hg",       90,  90, 100, 'm', 'R', 7 },
    { "POLONURO DE CALCIO",          "Po Ca",      180, 180, 170, 'm', 'R', 7 },
    { "POLONURO DE BERILIO",         "Po Be",      150, 160, 150, 'm', 'R', 7 },
    { "POLONURO DE PLATINO",         "Po Pt",      170, 170, 175, 'm', 'R', 7 },
    { "POLONURO DE BARIO",           "Po Ba",      170, 175, 165, 'm', 'R', 7 },
    { "POLONURO DE MAGNESIO",        "Po Mg",      165, 170, 160, 'm', 'R', 7 },
    { "POLONURO DE NIQUEL",          "Po Ni",      150, 150, 140, 'm', 'R', 7 },
    { "POLONURO DE CADMIO",          "Po Cd",      140, 140, 130, 'm', 'R', 7 },
    { "FUENTE DE NEUTRONES POLONIO-BERILIO", "Po Be", 150, 170, 140, 'm', 'L', 1 },
    { "CEPILLO ANTIESTATICO DE POLONIO", "Po Ag",  190, 190, 185, 'm', 'L', 1 },
    { "MUESTRA DE POLONIO 208",      "Po",         125, 145, 115, 'c', 'S', 1 },
    { "MUESTRA DE POLONIO 209",      "Po",         130, 150, 120, 'c', 'S', 1 },
    { "MUESTRA DE POLONIO 210",      "Po",         135, 155, 125, 'c', 'S', 1 },

    // ======================= ACTINIO =======================
    { "OXIDO DE ACTINIO",            "Ac O",       235, 235, 230, 't', 'R', 7 },
    { "FLUORURO DE ACTINIO",         "Ac F",       230, 235, 240, 'c', 'S', 7 },
    { "CLORURO DE ACTINIO",          "Ac Cl",      235, 240, 235, 'c', 'S', 7 },
    { "BROMURO DE ACTINIO",          "Ac Br",      235, 230, 215, 'c', 'S', 7 },
    { "YODURO DE ACTINIO",           "Ac I",       230, 220, 180, 'c', 'S', 7 },
    { "OXIFLUORURO DE ACTINIO",      "Ac O F",     225, 230, 230, 't', 'R', 7 },
    { "OXICLORURO DE ACTINIO",       "Ac O Cl",    225, 230, 225, 't', 'R', 7 },
    { "OXIBROMURO DE ACTINIO",       "Ac O Br",    225, 220, 205, 't', 'R', 7 },
    { "SULFURO DE ACTINIO",          "Ac S",        70,  65,  60, 'r', 'R', 7 },
    { "FOSFATO DE ACTINIO",          "Ac P O",     225, 235, 225, 't', 'R', 7 },
    { "HIDROXIDO DE ACTINIO",        "Ac O H",     235, 240, 240, 't', 'R', 7 },
    { "HIDRURO DE ACTINIO",          "Ac H",        80,  85,  90, 'r', 'R', 7 },
    { "OXALATO DE ACTINIO",          "Ac C O",     240, 240, 235, 't', 'R', 7 },
    { "NITRATO DE ACTINIO",          "Ac N O",     240, 240, 240, 'c', 'S', 7 },
    { "FUENTE DE NEUTRONES ACTINIO-BERILIO", "Ac Be", 140, 180, 200, 'm', 'L', 1 },
    { "MUESTRA DE ACTINIO 225",      "Ac",         135, 185, 215, 'c', 'S', 1 },
    { "MUESTRA DE ACTINIO 227",      "Ac",         145, 195, 225, 'c', 'S', 1 },
    { "SOLUCION DE NITRATO DE ACTINIO", "Ac N O H", 190, 220, 235, 'c', 'F', 1 },

    // ======================= PROTACTINIO =======================
    { "OXIDO DE PROTACTINIO V",      "Pa O",       235, 235, 230, 't', 'R', 7 },
    { "OXIDO DE PROTACTINIO IV",     "Pa O",        40,  40,  45, 'r', 'R', 7 },
    { "FLUORURO DE PROTACTINIO IV",  "Pa F",       200, 160, 110, 'c', 'S', 7 },
    { "FLUORURO DE PROTACTINIO V",   "Pa F",       235, 235, 235, 'c', 'S', 7 },
    { "CLORURO DE PROTACTINIO IV",   "Pa Cl",      220, 200,  90, 'c', 'S', 7 },
    { "CLORURO DE PROTACTINIO V",    "Pa Cl",      235, 230, 150, 'c', 'S', 7 },
    { "BROMURO DE PROTACTINIO IV",   "Pa Br",      200, 120,  60, 'c', 'S', 7 },
    { "BROMURO DE PROTACTINIO V",    "Pa Br",      200,  70,  40, 'c', 'S', 7 },
    { "YODURO DE PROTACTINIO III",   "Pa I",        30,  30,  35, 'c', 'S', 7 },
    { "YODURO DE PROTACTINIO IV",    "Pa I",        40,  35,  30, 'c', 'S', 7 },
    { "YODURO DE PROTACTINIO V",     "Pa I",        50,  40,  30, 'c', 'S', 7 },
    { "HIDRURO DE PROTACTINIO",      "Pa H",        45,  45,  50, 'r', 'R', 7 },
    { "CARBURO DE PROTACTINIO",      "Pa C",        70,  75,  80, 'r', 'R', 7 },
    { "OXICLORURO DE PROTACTINIO",   "Pa O Cl",    225, 225, 200, 't', 'R', 7 },
    { "OXIBROMURO DE PROTACTINIO",   "Pa O Br",    220, 200, 160, 't', 'R', 7 },
    { "HEPTAFLUOROPROTACTINATO DE POTASIO", "Pa K F", 230, 235, 240, 'c', 'S', 3 },
    { "MUESTRA DE PROTACTINIO 231",  "Pa",         130, 160, 150, 'c', 'S', 1 },
    { "MUESTRA DE PROTACTINIO 233",  "Pa",         120, 150, 140, 'c', 'S', 1 },

    // ======================= FRANCIO =======================
    // (solo se tiene en traza: son las sales con las que se coprecipita con las de cesio)
    { "CLORURO DE FRANCIO",          "Fr Cl",      235, 235, 230, 'c', 'S', 7 },
    { "BROMURO DE FRANCIO",          "Fr Br",      235, 225, 205, 'c', 'S', 7 },
    { "YODURO DE FRANCIO",           "Fr I",       230, 215, 170, 'c', 'S', 7 },
    { "FLUORURO DE FRANCIO",         "Fr F",       230, 230, 240, 'c', 'S', 7 },
    { "HIDROXIDO DE FRANCIO",        "Fr O H",     235, 235, 225, 't', 'R', 7 },
    { "PERCLORATO DE FRANCIO",       "Fr Cl O",    240, 240, 240, 'c', 'S', 7 },
    { "CLOROPLATINATO DE FRANCIO",   "Fr Pt Cl",   230, 200,  60, 'c', 'S', 7 },
    { "YODATO DE FRANCIO",           "Fr I O",     235, 230, 220, 'c', 'S', 7 },
    { "CARBONATO DE FRANCIO",        "Fr C O",     235, 235, 230, 't', 'R', 7 },
    { "SULFATO DE FRANCIO",          "Fr S O",     235, 240, 240, 'c', 'S', 7 },
    { "NITRATO DE FRANCIO",          "Fr N O",     240, 240, 235, 'c', 'S', 7 },
    { "SILICOTUNGSTATO DE FRANCIO",  "Fr Si W O",  235, 235, 215, 'c', 'S', 7 },
    { "TARTRATO DE FRANCIO",         "Fr C H O",   240, 235, 225, 'c', 'S', 7 },
    { "MUESTRA DE FRANCIO 221",      "Fr",         165, 125, 105, 'c', 'S', 1 },
    { "MUESTRA DE FRANCIO 223",      "Fr",         175, 135, 115, 'c', 'S', 1 },

    // ======================= ASTATO =======================
    { "ASTATURO DE HIDROGENO",       "At H",       150, 140, 150, 'c', 'F', 1 },
    { "ASTATURO DE SODIO",           "At Na",      120, 110, 120, 'c', 'S', 7 },
    { "ASTATURO DE PLATA",           "At Ag",       90,  85,  80, 'c', 'S', 7 },
    { "ASTATURO DE TALIO",           "At Tl",       80,  75,  85, 'c', 'S', 7 },
    { "ASTATURO DE POTASIO",         "At K",       125, 115, 125, 'c', 'S', 7 },
    { "YODURO DE ASTATO",            "At I",        70,  50,  80, 'c', 'S', 1 },
    { "BROMURO DE ASTATO",           "At Br",      110,  60,  50, 'c', 'S', 1 },
    { "CLORURO DE ASTATO",           "At Cl",      120, 130,  90, 'c', 'S', 1 },
    { "ASTATATO DE PLATA",           "At Ag O",    200, 195, 185, 'c', 'S', 7 },
    { "PERASTATATO DE POTASIO",      "At K O",     220, 215, 220, 'c', 'S', 7 },
    { "ASTATOMETANO",                "At C H",     190, 180, 190, 'c', 'F', 1 },
    { "ASTATOBENCENO",               "At C H",     200, 190, 170, 'c', 'F', 1 },
    { "MUESTRA DE ASTATO 210",       "At",          85,  75,  85, 'c', 'S', 1 },
    { "MUESTRA DE ASTATO 211",       "At",          95,  85,  95, 'c', 'S', 1 },

    // ======================= RUTENIO =======================
    { "TETROXIDO DE RUTENIO",        "Ru O",       230, 200,  60, 'c', 'S', 7 },
    { "HEXAFLUORURO DE RUTENIO",     "Ru F",        60,  50,  40, 'c', 'S', 7 },
    { "PENTAFLUORURO DE RUTENIO",    "Ru F",        60,  80,  60, 'c', 'S', 7 },
    { "RUTENATO DE POTASIO",         "Ru K O",      40,  80,  40, 'c', 'S', 7 },
    { "PERRUTENATO DE POTASIO",      "Ru K O",      30,  30,  35, 'c', 'S', 7 },
    { "RUTENATO DE ESTRONCIO",       "Ru Sr O",     40,  40,  45, 'r', 'R', 7 },
    { "RUTENATO DE CALCIO",          "Ru Ca O",     50,  50,  50, 'r', 'R', 7 },
    { "HEXACLORORRUTENATO DE AMONIO", "Ru N H Cl",  90,  30,  40, 'c', 'S', 7 },
    { "HEXACLORORRUTENATO DE POTASIO", "Ru K Cl",  100,  35,  45, 'c', 'S', 7 },
    { "ACETILACETONATO DE RUTENIO",  "Ru C H O",   140,  30,  40, 'c', 'S', 7 },
    { "NITROSILNITRATO DE RUTENIO",  "Ru N O",     110,  40,  40, 'c', 'S', 7 },
    { "ROJO DE RUTENIO",             "Ru N H Cl O", 160, 30,  60, 'c', 'S', 7 },
    { "DODECACARBONILO DE TRIRRUTENIO", "Ru C O",  220, 120,  30, 'c', 'S', 7 },
    { "RUTENOCENO",                  "Ru C H",     230, 220, 170, 'c', 'S', 7 },
    { "CLORURO DE RUTENIO TRISBIPIRIDINA", "Ru C H N Cl", 200, 60, 30, 'c', 'S', 7 },
    { "CATALIZADOR DE GRUBBS",       "Ru C H Cl P", 150, 70, 130, 'c', 'S', 7 },
    { "CATALIZADOR DE GRUBBS II",    "Ru C H Cl P N", 170, 110, 60, 'c', 'S', 7 },
    { "CATALIZADOR DE HOVEYDA-GRUBBS", "Ru C H Cl N O", 60, 120, 60, 'c', 'S', 7 },
    { "RUTENIO NATIVO",              "Ru",         145, 150, 160, 'M', 'R', 7 },
    { "RUTENARSENITA",               "Ru Ni As",   160, 150, 150, 'M', 'R', 7 },
    { "ANDUOITA",                    "Ru Os As",   150, 150, 155, 'M', 'R', 7 },
    { "ESPONJA DE RUTENIO",          "Ru",         110, 115, 125, 'm', 'R', 1 },
    { "GRANALLA DE RUTENIO",         "Ru",         140, 145, 155, 'm', 'G', 1 },
    { "NEGRO DE RUTENIO",            "Ru",          40,  40,  45, 't', 'P', 1 },
    { "RUTENIO SOBRE CARBONO",       "Ru C",        45,  45,  50, 't', 'P', 1 },
    { "RUTENIO SOBRE ALUMINA",       "Ru Al O",    150, 150, 155, 't', 'G', 1 },

    // ======================= RODIO =======================
    { "NITRATO DE RODIO",            "Rh N O",     150,  70,  40, 'c', 'S', 7 },
    { "SULFATO DE RODIO",            "Rh S O",     200, 150,  50, 'c', 'S', 7 },
    { "ACETATO DE RODIO",            "Rh C H O",    40, 110,  60, 'c', 'S', 7 },
    { "ACETILACETONATO DE RODIO",    "Rh C H O",   220, 170,  50, 'c', 'S', 7 },
    { "HEXAFLUORURO DE RODIO",       "Rh F",        30,  30,  30, 'c', 'S', 7 },
    { "PENTAFLUORURO DE RODIO",      "Rh F",       150,  50,  50, 'c', 'S', 7 },
    { "DIOXIDO DE RODIO",            "Rh O",        40,  40,  40, 'r', 'R', 7 },
    { "HEXACLORORRODATO DE SODIO",   "Rh Na Cl",   150,  40,  60, 'c', 'S', 7 },
    { "HEXACLORORRODATO DE AMONIO",  "Rh N H Cl",  160,  50,  70, 'c', 'S', 7 },
    { "HEXACLORORRODATO DE POTASIO", "Rh K Cl",    170,  50,  60, 'c', 'S', 7 },
    { "CATALIZADOR DE WILKINSON",    "Rh Cl P C H", 140, 40,  50, 'c', 'S', 7 },
    { "DODECACARBONILO DE TETRARRODIO", "Rh C O",  200,  60,  30, 'c', 'S', 7 },
    { "HEXADECACARBONILO DE HEXARRODIO", "Rh C O",  60,  50,  45, 'c', 'S', 7 },
    { "DICARBONILACETILACETONATO DE RODIO", "Rh C H O", 90, 110, 60, 'c', 'S', 7 },
    { "CLORURO DE CLOROPENTAAMINORRODIO", "Rh N H Cl", 235, 220, 120, 'c', 'S', 7 },
    { "DIMERO CLORO CICLOOCTADIENO RODIO", "Rh C H Cl", 230, 170, 40, 'c', 'S', 7 },
    { "RODIO NATIVO",                "Rh",         200, 195, 200, 'M', 'R', 7 },
    { "MIASSITA",                    "Rh S",       150, 150, 155, 'M', 'R', 7 },
    { "CUPRORRODSITA",               "Rh Cu S",    120, 125, 130, 'M', 'R', 7 },
    { "RODARSENIDA",                 "Rh Pd As",   190, 190, 195, 'M', 'R', 7 },
    { "ALAMBRE DE RODIO",            "Rh",         205, 200, 205, 'm', 'L', 1 },
    { "LAMINA DE RODIO",             "Rh",         210, 205, 210, 'm', 'L', 1 },
    { "GRANALLA DE RODIO",           "Rh",         195, 190, 195, 'm', 'G', 1 },
    { "ESPONJA DE RODIO",            "Rh",         150, 145, 150, 'm', 'R', 1 },
    { "NEGRO DE RODIO",              "Rh",          45,  40,  45, 't', 'P', 1 },
    { "RODIO SOBRE CARBONO",         "Rh C",        50,  45,  50, 't', 'P', 1 },
    { "RODIO SOBRE ALUMINA",         "Rh Al O",    170, 165, 170, 't', 'G', 1 },

    // ======================= OSMIO =======================
    { "TETROXIDO DE OSMIO",          "Os O",       240, 235, 190, 'c', 'S', 7 },
    { "HEXAFLUORURO DE OSMIO",       "Os F",       220, 230, 120, 'c', 'S', 7 },
    { "PENTAFLUORURO DE OSMIO",      "Os F",        50,  60, 110, 'c', 'S', 7 },
    { "TETRACLORURO DE OSMIO",       "Os Cl",       90,  40,  40, 'c', 'S', 7 },
    { "TRICLORURO DE OSMIO",         "Os Cl",       50,  45,  40, 'c', 'S', 7 },
    { "OSMIATO DE POTASIO",          "Os K O",     160,  60, 140, 'c', 'S', 7 },
    { "OSMIAMATO DE POTASIO",        "Os K N O",   230, 210,  60, 'c', 'S', 7 },
    { "HEXACLOROOSMATO DE POTASIO",  "Os K Cl",    170,  60,  40, 'c', 'S', 7 },
    { "HEXACLOROOSMATO DE AMONIO",   "Os N H Cl",  180,  80,  40, 'c', 'S', 7 },
    { "HEXACLOROOSMATO DE SODIO",    "Os Na Cl",   190,  90,  50, 'c', 'S', 7 },
    { "DODECACARBONILO DE TRIOSMIO", "Os C O",     235, 220, 100, 'c', 'S', 7 },
    { "OSMOCENO",                    "Os C H",     235, 235, 225, 'c', 'S', 7 },
    { "TETROXIDO DE OSMIO EN SOLUCION", "Os O H",  235, 235, 210, 'c', 'F', 1 },
    { "OSMIO NATIVO",                "Os",         120, 140, 170, 'M', 'R', 7 },
    { "OSARSITA",                    "Os As S",    140, 145, 155, 'M', 'R', 7 },
    { "OMEIITA",                     "Os As",      150, 155, 165, 'M', 'R', 7 },
    { "ESPONJA DE OSMIO",            "Os",          90, 105, 130, 'm', 'R', 1 },
    { "GRANALLA DE OSMIO",           "Os",         115, 135, 165, 'm', 'G', 1 },

    // ======================= IRIDIO =======================
    { "HEXAFLUORURO DE IRIDIO",      "Ir F",       230, 220,  80, 'c', 'S', 7 },
    { "PENTAFLUORURO DE IRIDIO",     "Ir F",       220, 230, 120, 'c', 'S', 7 },
    { "HEXACLOROIRIDATO DE POTASIO", "Ir K Cl",     40,  30,  30, 'c', 'S', 7 },
    { "HEXACLOROIRIDATO DE SODIO",   "Ir Na Cl",    60,  30,  30, 'c', 'S', 7 },
    { "HEXACLOROIRIDATO DE AMONIO",  "Ir N H Cl",   50,  35,  35, 'c', 'S', 7 },
    { "ACIDO HEXACLOROIRIDICO",      "Ir H Cl O",   70,  40,  30, 'c', 'S', 7 },
    { "ACETILACETONATO DE IRIDIO",   "Ir C H O",   230, 180,  60, 'c', 'S', 7 },
    { "DODECACARBONILO DE TETRAIRIDIO", "Ir C O",  235, 220, 120, 'c', 'S', 7 },
    { "COMPLEJO DE VASKA",           "Ir Cl C O P H", 235, 210, 50, 'c', 'S', 7 },
    { "CATALIZADOR DE CRABTREE",     "Ir C H N P F", 220, 140, 40, 'c', 'S', 7 },
    { "IRIDATO DE ESTRONCIO",        "Ir Sr O",     40,  40,  45, 'r', 'R', 7 },
    { "IRIDIO TRISFENILPIRIDINA",    "Ir C H N",   240, 200,  40, 'c', 'S', 7 },
    { "DIMERO CLORO CICLOOCTADIENO IRIDIO", "Ir C H Cl", 220, 100, 40, 'c', 'S', 7 },
    { "IRIDIO NATIVO",               "Ir",         205, 205, 195, 'M', 'R', 7 },
    { "CUPROIRIDSITA",               "Ir Cu S",    130, 130, 135, 'M', 'R', 7 },
    { "KASHINITA",                   "Ir S",       120, 120, 125, 'M', 'R', 7 },
    { "CHENGDEITA",                  "Ir Fe",      180, 180, 175, 'M', 'R', 7 },
    { "RUTENIRIDOSMINA",             "Ir Os Ru",   190, 195, 200, 'M', 'R', 7 },
    { "IRIDARSENITA",                "Ir As",      175, 175, 180, 'M', 'R', 7 },
    { "ALAMBRE DE IRIDIO",           "Ir",         210, 210, 200, 'm', 'L', 1 },
    { "LAMINA DE IRIDIO",            "Ir",         215, 215, 205, 'm', 'L', 1 },
    { "GRANALLA DE IRIDIO",          "Ir",         200, 200, 190, 'm', 'G', 1 },
    { "ESPONJA DE IRIDIO",           "Ir",         160, 160, 155, 'm', 'R', 1 },
    { "NEGRO DE IRIDIO",             "Ir",          40,  40,  40, 't', 'P', 1 },
    { "CRISOL DE IRIDIO",            "Ir",         210, 210, 205, 'm', 'L', 1 },
    { "ELECTRODO DE IRIDIO",         "Ir",         205, 205, 200, 'm', 'L', 1 },

    // ======================= PALADIO =======================
    { "NITRATO DE PALADIO",          "Pd N O",     140,  70,  30, 'c', 'S', 7 },
    { "SULFATO DE PALADIO",          "Pd S O",     150,  90,  40, 'c', 'S', 7 },
    { "ACETATO DE PALADIO",          "Pd C H O",   180, 110,  40, 'c', 'S', 7 },
    { "ACETILACETONATO DE PALADIO",  "Pd C H O",   220, 190,  60, 'c', 'S', 7 },
    { "TRIFLUOROACETATO DE PALADIO", "Pd C F O",   150,  90,  50, 'c', 'S', 7 },
    { "TETRACLOROPALADATO DE SODIO", "Pd Na Cl",   120,  70,  40, 'c', 'S', 7 },
    { "TETRACLOROPALADATO DE POTASIO", "Pd K Cl",  160, 110,  50, 'c', 'S', 7 },
    { "TETRACLOROPALADATO DE AMONIO", "Pd N H Cl", 130, 120,  60, 'c', 'S', 7 },
    { "HEXACLOROPALADATO DE POTASIO", "Pd K Cl",   170,  60,  40, 'c', 'S', 7 },
    { "TETRAQUIS TRIFENILFOSFINA PALADIO", "Pd P C H", 235, 220, 60, 'c', 'S', 7 },
    { "TRIS-DIBENCILIDENACETONA DIPALADIO", "Pd C H O", 90, 40, 70, 'c', 'S', 7 },
    { "DICLORODIAMINPALADIO",        "Pd N H Cl",  235, 215,  90, 'c', 'S', 7 },
    { "HIDRURO DE PALADIO",          "Pd H",       160, 160, 160, 'm', 'R', 7 },
    { "ESTIBIOPALADINITA",           "Pd Sb",      190, 185, 180, 'M', 'R', 7 },
    { "PALADOARSENIDA",              "Pd As",      185, 185, 190, 'M', 'R', 7 },
    { "VYSOTSKITA",                  "Pd Ni S",    170, 170, 165, 'M', 'R', 7 },
    { "MERENSKYITA",                 "Pd Te",      200, 200, 195, 'M', 'R', 7 },
    { "KOTULSKITA",                  "Pd Te",      190, 185, 175, 'M', 'R', 7 },
    { "SOBOLEVSKITA",                "Pd Bi",      185, 180, 185, 'M', 'R', 7 },
    { "FROODITA",                    "Pd Bi",      195, 190, 195, 'M', 'R', 7 },
    { "ZVYAGINTSEVITA",              "Pd Pb",      180, 180, 185, 'M', 'R', 7 },
    { "MAJAKITA",                    "Pd Ni As",   175, 170, 165, 'M', 'R', 7 },
    { "MERTIEITA",                   "Pd Sb As",   185, 180, 170, 'M', 'R', 7 },
    { "TEMAGAMITA",                  "Pd Hg Te",   190, 190, 190, 'M', 'R', 7 },
    { "PALADSEITA",                  "Pd Se",      170, 170, 175, 'M', 'R', 7 },
    { "ALAMBRE DE PALADIO",          "Pd",         200, 200, 192, 'm', 'L', 1 },
    { "LAMINA DE PALADIO",           "Pd",         205, 205, 198, 'm', 'L', 1 },
    { "GRANALLA DE PALADIO",         "Pd",         190, 190, 182, 'm', 'G', 1 },
    { "ESPONJA DE PALADIO",          "Pd",         150, 150, 145, 'm', 'R', 1 },
    { "NEGRO DE PALADIO",            "Pd",          35,  35,  35, 't', 'P', 1 },
    { "PALADIO SOBRE CARBONO",       "Pd C",        40,  40,  42, 't', 'P', 1 },
    { "PALADIO SOBRE ALUMINA",       "Pd Al O",    160, 160, 158, 't', 'G', 1 },
    { "MALLA DE PALADIO",            "Pd",         195, 195, 188, 'm', 'L', 1 },
    { "PALADIO SOBRE SULFATO DE BARIO", "Pd Ba S O", 120, 120, 120, 't', 'P', 1 },
    { "CATALIZADOR DE LINDLAR",      "Pd Ca C O Pb", 110, 105, 100, 't', 'P', 1 },

    // ======================= PLATINO =======================
    { "ACIDO HEXACLOROPLATINICO",    "Pt H Cl O",  220, 170,  40, 'c', 'S', 7 },
    { "HEXACLOROPLATINATO DE POTASIO", "Pt K Cl",  235, 200,  50, 'c', 'S', 7 },
    { "HEXACLOROPLATINATO DE SODIO", "Pt Na Cl",   230, 180,  60, 'c', 'S', 7 },
    { "HEXACLOROPLATINATO DE AMONIO", "Pt N H Cl", 240, 210,  70, 'c', 'S', 7 },
    { "TETRACLOROPLATINATO DE POTASIO", "Pt K Cl", 180,  60,  50, 'c', 'S', 7 },
    { "CISPLATINO",                  "Pt N H Cl",  235, 225,  90, 'c', 'S', 7 },
    { "TRANSPLATINO",                "Pt N H Cl",  240, 230, 120, 'c', 'S', 7 },
    { "CARBOPLATINO",                "Pt N H C O", 240, 240, 235, 'c', 'S', 7 },
    { "OXALIPLATINO",                "Pt N C H O", 240, 240, 240, 'c', 'S', 7 },
    { "SAL DE ZEISE",                "Pt K Cl C H", 230, 200, 60, 'c', 'S', 7 },
    { "SAL VERDE DE MAGNUS",         "Pt N H Cl",   60, 140,  70, 'c', 'S', 7 },
    { "HEXAFLUORURO DE PLATINO",     "Pt F",        90,  30,  40, 'c', 'S', 7 },
    { "PENTAFLUORURO DE PLATINO",    "Pt F",       150,  40,  50, 'c', 'S', 7 },
    { "ACETILACETONATO DE PLATINO",  "Pt C H O",   230, 220,  80, 'c', 'S', 7 },
    { "TETRAQUIS TRIFENILFOSFINA PLATINO", "Pt P C H", 235, 230, 120, 'c', 'S', 7 },
    { "CATALIZADOR DE KARSTEDT",     "Pt Si O C H", 220, 215, 170, 'c', 'S', 7 },
    { "CATALIZADOR DE ADAMS",        "Pt O H",      60,  55,  50, 't', 'P', 5 },
    { "TETRAFERROPLATINO",           "Pt Fe",      180, 180, 175, 'M', 'R', 7 },
    { "TULAMEENITA",                 "Pt Fe Cu",   190, 185, 180, 'M', 'R', 7 },
    { "MONCHEITA",                   "Pt Te",      195, 195, 200, 'M', 'R', 7 },
    { "GEVERSITA",                   "Pt Sb",      185, 185, 190, 'M', 'R', 7 },
    { "INSIZWAITA",                  "Pt Bi",      200, 195, 205, 'M', 'R', 7 },
    { "HONGSHIITA",                  "Pt Cu",      210, 190, 170, 'M', 'R', 7 },
    { "MALANITA",                    "Pt Cu Ir S", 140, 140, 145, 'M', 'R', 7 },
    { "ALAMBRE DE PLATINO",          "Pt",         215, 217, 220, 'm', 'L', 1 },
    { "LAMINA DE PLATINO",           "Pt",         220, 222, 225, 'm', 'L', 1 },
    { "GRANALLA DE PLATINO",         "Pt",         205, 207, 210, 'm', 'G', 1 },
    { "ESPONJA DE PLATINO",          "Pt",         160, 160, 160, 'm', 'R', 1 },
    { "NEGRO DE PLATINO",            "Pt",          30,  30,  32, 't', 'P', 1 },
    { "PLATINO SOBRE CARBONO",       "Pt C",        35,  35,  38, 't', 'P', 1 },
    { "PLATINO SOBRE ALUMINA",       "Pt Al O",    170, 170, 172, 't', 'G', 1 },
    { "MALLA DE PLATINO-RODIO",      "Pt Rh",      210, 210, 212, 'm', 'L', 1 },
    { "CRISOL DE PLATINO",           "Pt",         215, 215, 218, 'm', 'L', 1 },
    { "CRISOL DE PLATINO-ORO",       "Pt Au",      220, 215, 200, 'm', 'L', 1 },
    { "ELECTRODO DE PLATINO",        "Pt",         210, 212, 215, 'm', 'L', 1 },
    { "ALAMBRE DE PLATINO-IRIDIO",   "Pt Ir",      212, 212, 210, 'm', 'L', 1 },
    { "TERMOPAR DE PLATINO-RODIO",   "Pt Rh",      208, 208, 210, 'm', 'L', 1 },
    { "ASBESTO PLATINIZADO",         "Pt Mg Si O H", 120, 120, 115, 't', 'P', 1 },

    // ======================= ORO =======================
    { "ACIDO TETRACLOROAURICO",      "Au H Cl O",  240, 200,  40, 'c', 'S', 7 },
    { "TETRACLOROAURATO DE SODIO",   "Au Na Cl",   235, 190,  50, 'c', 'S', 7 },
    { "TETRACLOROAURATO DE POTASIO", "Au K Cl",    230, 180,  50, 'c', 'S', 7 },
    { "DICIANOAURATO DE POTASIO",    "Au K C N",   240, 240, 235, 'c', 'S', 7 },
    { "PENTAFLUORURO DE ORO",        "Au F",       200, 100,  40, 'c', 'S', 7 },
    { "SULFITO DE ORO Y SODIO",      "Au Na S O",  235, 230, 200, 'c', 'S', 7 },
    { "TIOSULFATO DE ORO Y SODIO",   "Au Na S O",  240, 240, 230, 'c', 'S', 7 },
    { "AUROTIOMALATO DE SODIO",      "Au Na S C H O", 235, 225, 150, 'c', 'S', 7 },
    { "AURANOFINA",                  "Au S P C H O", 240, 240, 240, 'c', 'S', 7 },
    { "CLORURO DE TRIFENILFOSFINA ORO", "Au Cl P C H", 240, 240, 235, 'c', 'S', 7 },
    { "ORO FULMINANTE",              "Au N H O",   150, 110,  40, 't', 'P', 1 },
    { "ANYUIITA",                    "Au Pb",      220, 200, 150, 'M', 'R', 7 },
    { "TETRAAURICUPRIDA",            "Au Cu",      230, 180,  90, 'M', 'R', 7 },
    { "UYTENBOGAARDTITA",            "Au Ag S",     80,  80,  85, 'M', 'R', 7 },
    { "PETROVSKAITA",                "Au Ag S",    100,  95,  90, 'M', 'R', 7 },
    { "NAGYAGITA",                   "Au Pb Te Sb S", 110, 110, 115, 'M', 'R', 7 },
    { "MUTHMANNITA",                 "Au Ag Te",   210, 200, 170, 'M', 'R', 7 },
    { "KOSTOVITA",                   "Au Cu Te",   200, 195, 180, 'M', 'R', 7 },
    { "MONTBRAYITA",                 "Au Te",      225, 215, 180, 'M', 'R', 7 },
    { "FISCHESSERITA",               "Au Ag Se",   120, 120, 125, 'M', 'R', 7 },
    { "AURIESTIBITA",                "Au Sb",      200, 190, 190, 'M', 'R', 7 },
    { "WEISHANITA",                  "Au Ag Hg",   220, 200, 120, 'M', 'R', 7 },
    { "ALAMBRE DE ORO",              "Au",         240, 195,  55, 'm', 'L', 1 },
    { "LAMINA DE ORO",               "Au",         245, 200,  60, 'm', 'L', 1 },
    { "GRANALLA DE ORO",             "Au",         235, 190,  50, 'm', 'G', 1 },
    { "HOJA DE ORO",                 "Au",         250, 210,  80, 'm', 'L', 1 },
    { "ORO COLOIDAL",                "Au",         180,  30,  60, 'c', 'F', 1 },
    { "NANOVARILLAS DE ORO",         "Au",          90,  40, 120, 'c', 'F', 1 },
    { "PURPURA DE CASSIUS",          "Au Sn O",    130,  30,  90, 't', 'P', 1 },
    { "ORO DE 22 QUILATES",          "Au Ag Cu",   235, 190,  55, 'm', 'A', 5 },
    { "ORO DE 18 QUILATES",          "Au Ag Cu",   230, 180,  60, 'm', 'A', 5 },
    { "ORO DE 14 QUILATES",          "Au Ag Cu",   220, 170,  70, 'm', 'A', 5 },
    { "ORO DE 10 QUILATES",          "Au Ag Cu",   210, 165,  80, 'm', 'A', 5 },
    { "ORO DE 9 QUILATES",           "Au Ag Cu",   205, 160,  85, 'm', 'A', 5 },

    // ======================= TELURIO =======================
    { "DIOXIDO DE TELURIO",          "Te O",       235, 235, 230, 'c', 'S', 7 },
    { "TRIOXIDO DE TELURIO",         "Te O",       220, 170,  60, 't', 'R', 7 },
    { "TETRACLORURO DE TELURIO",     "Te Cl",      235, 235, 200, 'c', 'S', 7 },
    { "DICLORURO DE TELURIO",        "Te Cl",       40,  40,  45, 'c', 'S', 7 },
    { "TETRABROMURO DE TELURIO",     "Te Br",      220, 160,  60, 'c', 'S', 7 },
    { "TETRAYODURO DE TELURIO",      "Te I",        40,  35,  40, 'c', 'S', 7 },
    { "ACIDO TELURICO",              "Te O H",     240, 240, 240, 'c', 'S', 7 },
    { "ACIDO TELUROSO",              "Te O H",     235, 235, 230, 't', 'R', 7 },
    { "TELURATO DE SODIO",           "Te Na O",    240, 240, 235, 'c', 'S', 7 },
    { "TELURITO DE SODIO",           "Te Na O",    235, 235, 230, 'c', 'S', 7 },
    { "TELURATO DE POTASIO",         "Te K O",     240, 240, 238, 'c', 'S', 7 },
    { "TELURITO DE POTASIO",         "Te K O",     235, 232, 228, 'c', 'S', 7 },
    { "HEXAFLUORURO DE TELURIO",     "Te F",       225, 235, 245, 'c', 'F', 1 },
    { "TELURURO DE HIDROGENO",       "Te H",       210, 215, 220, 'c', 'F', 1 },
    { "DIMETILTELURO",               "Te C H",     230, 220, 160, 'c', 'F', 1 },
    { "PARATELURITA",                "Te O",       225, 220, 180, 'C', 'S', 7 },
    { "TELUROBISMUTITA",             "Te Bi",      180, 180, 185, 'M', 'R', 7 },
    { "EMMONSITA",                   "Te Fe O H",  200, 220,  80, 'C', 'S', 7 },
    { "MONTANITA",                   "Te Bi O H",  225, 225, 170, 'T', 'R', 7 },
    { "RICKARDITA",                  "Te Cu",      140,  70, 120, 'M', 'R', 7 },
    { "MELONITA",                    "Te Ni",      180, 170, 160, 'M', 'R', 7 },
    { "FROHBERGITA",                 "Te Fe",      175, 165, 170, 'M', 'R', 7 },
    { "STUTZITA",                    "Te Ag",      130, 130, 135, 'M', 'R', 7 },
    { "PILSENITA",                   "Te Bi",      190, 190, 195, 'M', 'R', 7 },
    { "VOLYNSKITA",                  "Te Ag Bi",   160, 160, 165, 'M', 'R', 7 },
    { "OBLEA DE TELURURO DE CADMIO", "Te Cd",       45,  45,  50, 'c', 'S', 1 },
    { "TELURIO AMORFO",              "Te",          60,  55,  50, 't', 'P', 1 },
    { "GRANALLA DE TELURIO",         "Te",         175, 175, 170, 'm', 'G', 1 },

    // ============ LOS SIGUIENTES MAS POBRES (tierras raras, rubidio...) ============
    { "ALUMBRE DE RUBIDIO",          "Rb Al S O H", 240, 240, 240, 'c', 'S', 7 },
    { "YODURO DE RUBIDIO Y PLATA",   "Rb Ag I",    225, 220, 190, 'c', 'S', 7 },
    { "LAMPARA DE RUBIDIO",          "Rb",         200, 120, 140, 'm', 'L', 1 },
    { "CELDA DE VAPOR DE RUBIDIO",   "Rb",         210, 150, 170, 'c', 'F', 1 },
    { "VIDRIO DE DIDIMIO",           "Pr Nd Si O", 200, 170, 200, 'c', 'S', 7 },
    { "AMARILLO DE PRASEODIMIO",     "Pr Zr Si O", 235, 220,  60, 't', 'P', 5 },
    { "VIDRIO DE ERBIO",             "Er Si O",    235, 170, 190, 'c', 'S', 7 },
    { "FIBRA DOPADA CON ERBIO",      "Er Si O",    235, 200, 210, 'm', 'L', 1 },
    { "CRISTAL DE ER-YAG",           "Er Y Al O",  240, 190, 200, 'c', 'S', 1 },
    { "CRISTAL DE HO-YAG",           "Ho Y Al O",  235, 205, 160, 'c', 'S', 1 },
    { "VIDRIO DE OXIDO DE HOLMIO",   "Ho Si O",    230, 200, 160, 'c', 'S', 7 },
    { "CRISTAL DE TM-YAG",           "Tm Y Al O",  190, 225, 205, 'c', 'S', 1 },
    { "FUENTE DE TULIO 170",         "Tm",         160, 215, 190, 'm', 'L', 1 },
    { "OXIORTOSILICATO DE LUTECIO",  "Lu Si O",    230, 235, 240, 'c', 'S', 7 },
    { "CENTELLEADOR LYSO",           "Lu Y Si O",  225, 235, 245, 'c', 'S', 1 },
    { "MUESTRA DE LUTECIO 177",      "Lu",         180, 185, 195, 'c', 'S', 1 },
    { "OXISULFURO DE GADOLINIO CON TERBIO", "Tb Gd O S", 190, 230, 180, 't', 'P', 1 },
    { "NITRURO DE GALIO E INDIO",    "Ga In N",    180, 170, 120, 'c', 'S', 3 },
    { "CARBURO DE TANTALO Y HAFNIO", "Hf Ta C",     90,  95, 100, 'r', 'R', 7 },
};
constexpr int N_EXTRAS = (int)(sizeof(EXTRAS) / sizeof(EXTRAS[0]));

// Cuantos IDs da la tabla entera (una entrada da de uno a tres).
constexpr int idsDeExtras() {
    int n = 0;
    for (int k = 0; k < N_EXTRAS; ++k) {
        const int f = EXTRAS[k].formas;
        n += (f & 1) + ((f >> 1) & 1) + ((f >> 2) & 1);
    }
    return n;
}

} // namespace Quimica
