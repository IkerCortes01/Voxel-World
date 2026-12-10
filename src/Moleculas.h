// ============================================================================
// MOLECULAS: MAS DE CIEN MILLONES DE SUSTANCIAS CALCULADAS
// ============================================================================
// PEDIDO: (con las listas del carbono, del hidrogeno y del litio) "crea
// millones o mil millones o billones de items, estados, bloques y toda una
// tecnologia por esto".
//
// Los 30.000 de Quimica.h tienen cada uno su numero y su icono. Aqui no cabe
// eso: son FAMILIAS de sustancias en las que el numero del item ES su formula.
// Nombre, color, estado, icono y recetas se CALCULAN del numero; no hay tabla.
//
//   ORGANICO       cadena de 1 a 40 carbonos x 24 grupos (alcano, alcohol,
//                  aldehido, cetona, acido, amina, nitrilo, tiol, halogenuros,
//                  esteres...) x posicion x sustituyente x insaturacion (eno,
//                  ino, ciclo) x ramificacion (iso, sec, terc) x deuterado
//   ORGANICO2      lo mismo con DOS sustituyentes
//   SAL_ORGANICA   metal x acido de 1 a 24 carbonos x tipo x hidratacion
//   LEY2           aleacion de dos metales CON SU LEY (1 a 99 %) y tratamiento
//   LEY3, LEY4     de tres (con su reparto) y de cuatro
//   SAL_DOBLE      dos metales y un anion (alumbres), con sus hidratos
//   SAL_MIXTA      un metal y dos aniones (hidroxicloruros...)
//   DOPADO         un compuesto con trazas de otro elemento (cristales laser)
//   INTERMETALICO  AxBy (Cu6Sn5, Li17Sn4...)
//   POLIMERO       48 plasticos x grado x refuerzo x color
//   SOLUCION       un compuesto disuelto, del 1 al 100 %, en ocho disolventes
//   CERAMICA       vidrios, ceramicas, vitroceramicas y esmaltes de 2-3 oxidos
//   COMPOSITE      un metal reforzado con un carburo, nitruro, boruro u oxido
//
// Y cada una en CUATRO ESTADOS: solido, liquido, gas y bloque colocable.
//
// EL NUMERO: 0x40000000 | familia << 26 | estado << 24 | parametros (24 bits).
// Por encima de todo lo demas (los bloques compuestos acaban mucho antes).
// ⚠️ Viaja en los mundos guardados: los campos de cada familia NO se mueven.
//
// Este archivo se incluye DENTRO de namespace Quimica (usa sus tablas).
#pragma once

namespace Mol {

constexpr int BASE_MOL = 0x40000000;
enum Estado : int { SOLIDO = 0, LIQUIDO, GAS, EN_BLOQUE };
enum Familia : int { ORGANICO = 0, ORGANICO2, SAL_ORGANICA, LEY2, LEY3, LEY4, SAL_DOBLE, SAL_MIXTA, DOPADO,
                     INTERMETALICO, POLIMERO, SOLUCION, CERAMICA, COMPOSITE, N_FAMILIAS };

inline bool enRango(BlockType t) { return (int)t >= BASE_MOL; }
inline int familiaDe(BlockType t) { return ((int)t >> 26) & 15; }
inline int estadoDe(BlockType t) { return ((int)t >> 24) & 3; }
inline uint32_t parametrosDe(BlockType t) { return (uint32_t)(int)t & 0xFFFFFFu; }
inline BlockType de(int fam, int estado, uint32_t p) {
    return (BlockType)(BASE_MOL | (fam << 26) | ((estado & 3) << 24) | (int)(p & 0xFFFFFFu));
}
// Un campo de los parametros: `b` bits a partir del `s`.
constexpr uint32_t campo(uint32_t p, int s, int b) { return (p >> s) & ((1u << b) - 1u); }
constexpr uint32_t pon(uint32_t p, int s, int b, uint32_t v) {
    return (p & ~(((1u << b) - 1u) << s)) | ((v & ((1u << b) - 1u)) << s);
}

// ---------------------------------------------------------------------------
// LOS ORGANICOS
// ---------------------------------------------------------------------------
constexpr int MAX_CARBONOS = 40;
enum Grupo : int { G_ALCANO = 0, G_ALCOHOL, G_ALDEHIDO, G_CETONA, G_ACIDO, G_ETER, G_AMINA, G_AMIDA, G_NITRILO,
                   G_TIOL, G_FLUORO, G_CLORO, G_BROMO, G_YODO, G_NITRO, G_SULFONICO, G_FOSFATO, G_SILANO, G_DIOL,
                   G_DIOICO, G_ESTER_METILICO, G_ESTER_ETILICO, G_PEROXIDO, G_ISOCIANATO, N_GRUPOS };
constexpr int N_PREFIJOS = 16;          // el 0 es "ninguno"
inline const char* raizDe(int n) {
    static const char* R[MAX_CARBONOS + 1] = { "", "MET", "ET", "PROP", "BUT", "PENT", "HEX", "HEPT", "OCT", "NON", "DEC",
        "UNDEC", "DODEC", "TRIDEC", "TETRADEC", "PENTADEC", "HEXADEC", "HEPTADEC", "OCTADEC", "NONADEC", "EICOS",
        "HENEICOS", "DOCOS", "TRICOS", "TETRACOS", "PENTACOS", "HEXACOS", "HEPTACOS", "OCTACOS", "NONACOS", "TRIACONT",
        "HENTRIACONT", "DOTRIACONT", "TRITRIACONT", "TETRATRIACONT", "PENTATRIACONT", "HEXATRIACONT", "HEPTATRIACONT",
        "OCTATRIACONT", "NONATRIACONT", "TETRACONT" };
    return R[n < 0 ? 0 : (n > MAX_CARBONOS ? MAX_CARBONOS : n)];
}
inline const char* prefijoDe(int k) {
    static const char* P[N_PREFIJOS] = { "", "HIDROXI", "AMINO", "FLUORO", "CLORO", "BROMO", "YODO", "NITRO", "OXO",
        "MERCAPTO", "CIANO", "METIL", "ETIL", "FENIL", "CARBOXI", "METOXI" };
    return P[k < 0 ? 0 : (k >= N_PREFIJOS ? 0 : k)];
}
// Campos de ORGANICO: carbonos 0-5, grupo 6-10, posicion 11-13, prefijo 14-17, (libre 18),
// insaturacion 19-20 (0 nada, 1 eno, 2 ino, 3 ciclo), deuterado 21, ramificacion 22-23.
// Campos de ORGANICO2: carbonos 0-5, grupo 6-10, posicion 11-13, prefijo 14-17, segundo prefijo 18-21 (>= el primero),
// insaturacion 22-23.
inline bool grupoVale(int g, int n, int u) {
    if (g < 0 || g >= N_GRUPOS) return false;
    if (g == G_CETONA && n < 3) return false;
    if ((g == G_DIOL || g == G_DIOICO) && n < 2) return false;
    if (u == 1 || u == 2) { if (n < 2) return false; }
    if (u == 3 && n < 3) return false;
    return true;
}
inline bool organicoVale(uint32_t p, bool doble) {
    const int n = (int)campo(p, 0, 6), g = (int)campo(p, 6, 5), pos = (int)campo(p, 11, 3), k = (int)campo(p, 14, 4);
    if (n < 1 || n > MAX_CARBONOS) return false;
    if (pos >= n) return false;
    if (doble) {
        const int k2 = (int)campo(p, 18, 4);
        return k >= 1 && k2 >= k && grupoVale(g, n, (int)campo(p, 22, 2));
    }
    const int u = (int)campo(p, 19, 2), r = (int)campo(p, 22, 2);
    if (campo(p, 18, 1) != 0) return false;
    if (r != 0 && n < 4) return false;
    return grupoVale(g, n, u);
}
inline std::string cuerpoOrganico(int n, int g, int u) {
    const std::string raiz = std::string(u == 3 ? "CICLO" : "") + raizDe(n);
    const std::string cad = raiz + (u == 1 ? "EN" : (u == 2 ? "IN" : "AN"));
    const std::string ilo = raiz + (u == 1 ? "EN" : (u == 2 ? "IN" : "")) + "ILO";
    switch (g) {
        case G_ALCOHOL:        return cad + "OL";
        case G_ALDEHIDO:       return cad + "AL";
        case G_CETONA:         return cad + "ONA";
        case G_ACIDO:          return "ACIDO " + cad + "OICO";
        case G_ETER:           return "ETER DI" + ilo + "ICO";
        case G_AMINA:          return cad + "AMINA";
        case G_AMIDA:          return cad + "AMIDA";
        case G_NITRILO:        return cad + "ONITRILO";
        case G_TIOL:           return cad + "OTIOL";
        case G_FLUORO:         return "FLUORO" + cad + "O";
        case G_CLORO:          return "CLORO" + cad + "O";
        case G_BROMO:          return "BROMO" + cad + "O";
        case G_YODO:           return "YODO" + cad + "O";
        case G_NITRO:          return "NITRO" + cad + "O";
        case G_SULFONICO:      return "ACIDO " + cad + "OSULFONICO";
        case G_FOSFATO:        return "FOSFATO DE " + ilo;
        case G_SILANO:         return ilo.substr(0, ilo.size() - 1) + "SILANO";
        case G_DIOL:           return cad + "ODIOL";
        case G_DIOICO:         return "ACIDO " + cad + "ODIOICO";
        case G_ESTER_METILICO: return cad + "OATO DE METILO";
        case G_ESTER_ETILICO:  return cad + "OATO DE ETILO";
        case G_PEROXIDO:       return "PEROXIDO DE " + ilo;
        case G_ISOCIANATO:     return "ISOCIANATO DE " + ilo;
        default:               return cad + "O";
    }
}
inline std::string nombreOrganico(uint32_t p, bool doble) {
    const int n = (int)campo(p, 0, 6), g = (int)campo(p, 6, 5), pos = (int)campo(p, 11, 3), k = (int)campo(p, 14, 4);
    std::string s;
    if (doble) {
        const int k2 = (int)campo(p, 18, 4);
        if (pos > 0) s += std::to_string(pos + 1) + "-";
        s += prefijoDe(k);
        s += "-";
        s += prefijoDe(k2);
        s += "-";
        return s + cuerpoOrganico(n, g, (int)campo(p, 22, 2));
    }
    const int u = (int)campo(p, 19, 2), r = (int)campo(p, 22, 2);
    if (campo(p, 21, 1)) s += "DEUTERO-";
    if (r == 1) s += "ISO-"; else if (r == 2) s += "SEC-"; else if (r == 3) s += "TERC-";
    if (pos > 0) s += std::to_string(pos + 1) + "-";
    if (k > 0) { s += prefijoDe(k); s += "-"; }
    return s + cuerpoOrganico(n, g, u);
}
inline Color colorDeGrupo(int g, int n) {
    static const uint8_t C[N_GRUPOS][3] = {
        { 225, 228, 220 }, { 215, 230, 240 }, { 235, 225, 195 }, { 225, 235, 235 }, { 240, 235, 210 }, { 220, 235, 225 },
        { 215, 220, 190 }, { 235, 235, 240 }, { 225, 215, 235 }, { 225, 220, 150 }, { 205, 235, 215 }, { 200, 230, 170 },
        { 215, 150, 100 }, { 150, 100, 160 }, { 235, 215, 110 }, { 215, 200, 170 }, { 180, 215, 190 }, { 195, 205, 225 },
        { 205, 225, 240 }, { 240, 240, 230 }, { 240, 220, 190 }, { 240, 210, 180 }, { 235, 240, 205 }, { 225, 205, 170 } };
    const int gg = g < 0 || g >= N_GRUPOS ? 0 : g;
    const int osc = 100 - (n > 20 ? 20 : n);                 // las cadenas largas (ceras), algo mas apagadas
    return { (uint8_t)(C[gg][0] * osc / 100), (uint8_t)(C[gg][1] * osc / 100), (uint8_t)(C[gg][2] * osc / 100) };
}

// ---------------------------------------------------------------------------
// LAS DEMAS FAMILIAS
// ---------------------------------------------------------------------------
inline const char* hidratoDe(int h) {
    static const char* H[8] = { "", " MONOHIDRATADO", " DIHIDRATADO", " TRIHIDRATADO", " TETRAHIDRATADO", " PENTAHIDRATADO",
                                " HEXAHIDRATADO", " HEPTAHIDRATADO" };
    return H[h & 7];
}
inline const char* tratamientoDe(int t) {
    static const char* T[8] = { "", " FORJADA", " TEMPLADA", " RECOCIDA", " LAMINADA", " SINTERIZADA", " COLADA", " PULIDA" };
    return T[t & 7];
}
inline const char* repartoDe(int k) {
    static const char* R[8] = { "34-33-33", "50-25-25", "25-50-25", "25-25-50", "60-30-10", "60-10-30", "10-60-30", "80-10-10" };
    return R[k & 7];
}
constexpr int N_POLIMEROS = 48;
inline const char* polimeroDe(int m) {
    static const char* P[N_POLIMEROS] = { "POLIETILENO", "POLIPROPILENO", "PVC", "PVC CLORADO", "POLIESTIRENO", "TEFLON",
        "PVDF", "PET", "PBT", "POLICARBONATO", "ACRILICO", "POLIACRILONITRILO", "ACETATO DE POLIVINILO",
        "ALCOHOL POLIVINILICO", "PVP", "ABS", "SAN", "POLIOXIMETILENO", "NAILON 6", "NAILON 66", "NAILON 11", "NAILON 12",
        "KEVLAR", "NOMEX", "POLIURETANO", "TPU", "RESINA EPOXI", "BAQUELITA", "RESINA DE MELAMINA", "RESINA DE UREA",
        "POLIESTER", "POLIETILENGLICOL", "PLA", "PHB", "POLICAPROLACTONA", "PEEK", "POLIETERIMIDA", "POLISULFONA",
        "PPS", "POLIBUTADIENO", "CAUCHO NATURAL", "CAUCHO SBR", "CAUCHO NITRILO", "NEOPRENO", "CAUCHO EPDM", "VITON",
        "POLIANILINA", "SILICONA" };
    return P[m < 0 ? 0 : (m >= N_POLIMEROS ? 0 : m)];
}
inline const char* gradoDe(int g) {
    static const char* G[8] = { "", " DE BAJA DENSIDAD", " DE ALTA DENSIDAD", " RETICULADO", " EXPANDIDO", " RECICLADO",
                                " ORIENTADO", " UHMW" };
    return G[g & 7];
}
inline const char* refuerzoDe(int r) {
    static const char* R[16] = { "", " CON FIBRA DE VIDRIO", " CON FIBRA DE CARBONO", " CON GRAFENO", " CON NANOTUBOS", " CON TALCO",
        " CON ARAMIDA", " CON CELULOSA", " CON SILICE", " CON NEGRO DE CARBONO", " CON ARCILLA", " CON CAUCHO", " CON MICA",
        " CON CARBONATO", " CON BASALTO", " CON LINO" };
    return R[r & 15];
}
struct Tinte { const char* nombre; uint8_t r, g, b; };
inline const Tinte& tinteDe(int c) {
    static const Tinte T[16] = { { "", 225, 225, 220 }, { " ROJO", 200, 50, 45 }, { " AZUL", 50, 90, 200 }, { " VERDE", 60, 160, 80 },
        { " AMARILLO", 235, 205, 60 }, { " NARANJA", 235, 140, 45 }, { " MORADO", 140, 70, 170 }, { " ROSA", 235, 150, 180 },
        { " NEGRO", 40, 40, 45 }, { " BLANCO", 245, 245, 245 }, { " GRIS", 140, 140, 145 }, { " CAFE", 120, 80, 50 },
        { " TURQUESA", 60, 190, 190 }, { " LIMA", 170, 215, 60 }, { " CELESTE", 140, 200, 240 }, { " TRANSPARENTE", 215, 235, 240 } };
    return T[c & 15];
}
inline const char* disolventeDe(int d) {
    static const char* D[8] = { "AGUA", "ETANOL", "METANOL", "ACETONA", "GLICERINA", "AMONIACO", "VINAGRE", "ETER" };
    return D[d & 7];
}
inline const char* ceramicaDe(int t) {
    static const char* C[4] = { "VIDRIO", "CERAMICA", "VITROCERAMICA", "ESMALTE" };
    return C[t & 3];
}
inline int refuerzoAnion(int k) {
    static const int A[4] = { A_CARBURO, A_NITRURO, A_BORURO, A_OXIDO };
    return A[k & 3];
}
inline std::string simboloMayus(int e) {
    std::string s = elemento(e).simbolo;
    for (char& ch : s) if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    return s;
}
inline std::string compuestoSimple(int cat, int an) { return std::string(anion(an).nombre) + " DE " + elemento(cation(cat)).nombre; }
inline Color mezclaCompuesto(int cat, int an) {
    const Elemento& e = elemento(cation(cat));
    const Anion& a = anion(an);
    const int w = a.peso;
    return { (uint8_t)((e.r * (100 - w) + a.r * w) / 100), (uint8_t)((e.g * (100 - w) + a.g * w) / 100),
             (uint8_t)((e.b * (100 - w) + a.b * w) / 100) };
}

// ¿Es de verdad una sustancia este numero? (solo cuentas: se pregunta mucho)
inline bool valido(int fam, uint32_t p) {
    switch (fam) {
        case ORGANICO:  return organicoVale(p, false);
        case ORGANICO2: return organicoVale(p, true);
        case SAL_ORGANICA: {    // cation 0-5, carbonos 6-11, tipo 12-14, hidrato 15-17, otro estado 18
            const int c = (int)campo(p, 0, 6), n = (int)campo(p, 6, 6);
            if (n < 1 || n > 24 || (p >> 19) != 0) return false;
            if (campo(p, 18, 1) && estado2DeElemento(cation(c)) < 0) return false;
            return true;
        }
        case LEY2: {            // a 0-6, b 7-13, ley de a 14-20, tratamiento 21-23
            const int a = (int)campo(p, 0, 7), b = (int)campo(p, 7, 7), pc = (int)campo(p, 14, 7);
            return a < b && b < N_ALEANTES && pc >= 1 && pc <= 99;
        }
        case LEY3: {            // a 0-6, b 7-13, c 14-20, reparto 21-23
            const int a = (int)campo(p, 0, 7), b = (int)campo(p, 7, 7), c = (int)campo(p, 14, 7);
            return a < b && b < c && c < N_ALEANTES;
        }
        case LEY4: {            // a, b, c, d de 6 bits (los 64 primeros que se alean)
            const int a = (int)campo(p, 0, 6), b = (int)campo(p, 6, 6), c = (int)campo(p, 12, 6), d = (int)campo(p, 18, 6);
            return a < b && b < c && c < d;
        }
        case SAL_DOBLE: {       // cation1 0-5, cation2 6-11, anion 12-18, hidrato 19-21
            const int c1 = (int)campo(p, 0, 6), c2 = (int)campo(p, 6, 6), an = (int)campo(p, 12, 7);
            return (p >> 22) == 0 && c1 < c2 && existe(c1, an) && existe(c2, an);
        }
        case SAL_MIXTA: {       // cation 0-5, anion1 6-12, anion2 13-19, hidrato 20-22
            const int c = (int)campo(p, 0, 6), a1 = (int)campo(p, 6, 7), a2 = (int)campo(p, 13, 7);
            return (p >> 23) == 0 && a1 < a2 && existe(c, a1) && existe(c, a2);
        }
        case DOPADO: {          // cation 0-5, anion 6-12, dopante 13-19, nivel 20-23 (0 trazas, 1 a 15 por ciento)
            const int c = (int)campo(p, 0, 6), an = (int)campo(p, 6, 7), e = (int)campo(p, 13, 7);
            return existe(c, an) && e < N_ELEMENTOS && e != cation(c);
        }
        case INTERMETALICO: {   // a 0-6, b 7-13, x-1 14-16, y-1 17-19
            const int a = (int)campo(p, 0, 7), b = (int)campo(p, 7, 7);
            return (p >> 20) == 0 && a < b && b < N_ALEANTES;
        }
        case POLIMERO:          // plastico 0-5, grado 6-8, refuerzo 9-12, color 13-16
            return (p >> 17) == 0 && (int)campo(p, 0, 6) < N_POLIMEROS;
        case SOLUCION: {        // cation 0-5, anion 6-12, disolvente 13-15, concentracion 16-22
            const int c = (int)campo(p, 0, 6), an = (int)campo(p, 6, 7), k = (int)campo(p, 16, 7);
            return (p >> 23) == 0 && existe(c, an) && k >= 1 && k <= 100;
        }
        case CERAMICA: {        // oxido1 0-5, oxido2 6-11, oxido3 12-17 (= al 2 si son dos), tipo 18-19
            const int c1 = (int)campo(p, 0, 6), c2 = (int)campo(p, 6, 6), c3 = (int)campo(p, 12, 6);
            return (p >> 20) == 0 && c1 < c2 && c3 >= c2 && !esNobleZ(cation(c1)) && !esNobleZ(cation(c2)) && !esNobleZ(cation(c3));
        }
        case COMPOSITE: {       // metal 0-6, cation del refuerzo 7-12, refuerzo 13-14, tanto por ciento 15-21
            const int m = (int)campo(p, 0, 7), c = (int)campo(p, 7, 6), pc = (int)campo(p, 15, 7);
            return (p >> 22) == 0 && m < N_ALEANTES && pc >= 1 && pc <= 99 && existe(c, refuerzoAnion((int)campo(p, 13, 2))) &&
                   metalDeAleacion(m) != cation(c);
        }
        default: return false;
    }
}
inline bool es(BlockType t) { return enRango(t) && valido(familiaDe(t), parametrosDe(t)); }

// El nombre de la sustancia (sin el estado).
inline std::string nombreSustancia(int fam, uint32_t p) {
    switch (fam) {
        case ORGANICO:  return nombreOrganico(p, false);
        case ORGANICO2: return nombreOrganico(p, true);
        case SAL_ORGANICA: {
            static const char* PRE[8] = { "", "", "HIDROXI", "", "AMINO", "OXO", "CLORO", "FENIL" };
            static const char* SUF[8] = { "ANOATO", "ENOATO", "ANOATO", "ANODIOATO", "ANOATO", "ANOATO", "ANOATO", "ANOATO" };
            const int c = (int)campo(p, 0, 6), n = (int)campo(p, 6, 6), a = (int)campo(p, 12, 3);
            std::string s = std::string(PRE[a]) + raizDe(n) + SUF[a] + " DE " + elemento(cation(c)).nombre;
            if (campo(p, 18, 1)) s += std::string(" ") + estado2(estado2DeElemento(cation(c))).romano;
            return s + hidratoDe((int)campo(p, 15, 3));
        }
        case LEY2: {
            const int pc = (int)campo(p, 14, 7);
            return std::string("ALEACION ") + elemento(metalDeAleacion((int)campo(p, 0, 7))).nombre + "-" +
                   elemento(metalDeAleacion((int)campo(p, 7, 7))).nombre + " " + std::to_string(pc) + "-" +
                   std::to_string(100 - pc) + tratamientoDe((int)campo(p, 21, 3));
        }
        case LEY3:
            return "ALEACION " + simboloMayus(metalDeAleacion((int)campo(p, 0, 7))) + "-" +
                   simboloMayus(metalDeAleacion((int)campo(p, 7, 7))) + "-" + simboloMayus(metalDeAleacion((int)campo(p, 14, 7))) +
                   " " + repartoDe((int)campo(p, 21, 3));
        case LEY4:
            return "ALEACION " + simboloMayus(metalDeAleacion((int)campo(p, 0, 6))) + "-" +
                   simboloMayus(metalDeAleacion((int)campo(p, 6, 6))) + "-" + simboloMayus(metalDeAleacion((int)campo(p, 12, 6))) +
                   "-" + simboloMayus(metalDeAleacion((int)campo(p, 18, 6)));
        case SAL_DOBLE:
            return std::string(anion((int)campo(p, 12, 7)).nombre) + " DE " + elemento(cation((int)campo(p, 0, 6))).nombre + " Y " +
                   elemento(cation((int)campo(p, 6, 6))).nombre + hidratoDe((int)campo(p, 19, 3));
        case SAL_MIXTA:
            return std::string(anion((int)campo(p, 6, 7)).nombre) + "-" + anion((int)campo(p, 13, 7)).nombre + " DE " +
                   elemento(cation((int)campo(p, 0, 6))).nombre + hidratoDe((int)campo(p, 20, 3));
        case DOPADO: {
            const int niv = (int)campo(p, 20, 4);
            return compuestoSimple((int)campo(p, 0, 6), (int)campo(p, 6, 7)) + " CON " + elemento((int)campo(p, 13, 7)).nombre +
                   (niv == 0 ? std::string(" EN TRAZAS") : " AL " + std::to_string(niv));
        }
        case INTERMETALICO: {
            const int x = (int)campo(p, 14, 3) + 1, y = (int)campo(p, 17, 3) + 1;
            return "INTERMETALICO " + simboloMayus(metalDeAleacion((int)campo(p, 0, 7))) + (x > 1 ? std::to_string(x) : "") +
                   simboloMayus(metalDeAleacion((int)campo(p, 7, 7))) + (y > 1 ? std::to_string(y) : "");
        }
        case POLIMERO:
            return std::string(polimeroDe((int)campo(p, 0, 6))) + gradoDe((int)campo(p, 6, 3)) + refuerzoDe((int)campo(p, 9, 4)) +
                   tinteDe((int)campo(p, 13, 4)).nombre;
        case SOLUCION:
            return "SOLUCION DE " + compuestoSimple((int)campo(p, 0, 6), (int)campo(p, 6, 7)) + " AL " +
                   std::to_string((int)campo(p, 16, 7)) + " EN " + disolventeDe((int)campo(p, 13, 3));
        case CERAMICA: {
            const int c1 = (int)campo(p, 0, 6), c2 = (int)campo(p, 6, 6), c3 = (int)campo(p, 12, 6);
            std::string s = std::string(ceramicaDe((int)campo(p, 18, 2))) + " DE OXIDOS " + simboloMayus(cation(c1)) + "-" +
                            simboloMayus(cation(c2));
            if (c3 != c2) s += "-" + simboloMayus(cation(c3));
            return s;
        }
        case COMPOSITE:
            return std::string("COMPOSITE ") + elemento(metalDeAleacion((int)campo(p, 0, 7))).nombre + "-" +
                   compuestoSimple((int)campo(p, 7, 6), refuerzoAnion((int)campo(p, 13, 2))) + " " +
                   std::to_string((int)campo(p, 15, 7));
        default: return "";
    }
}
inline std::string componerNombre(BlockType t) {
    if (!es(t)) return "";
    const std::string s = nombreSustancia(familiaDe(t), parametrosDe(t));
    switch (estadoDe(t)) {
        case LIQUIDO:   return s + " LIQUIDO";
        case GAS:       return s + " GAS";
        case EN_BLOQUE: return "BLOQUE " + s;
        default:        return s;
    }
}
// Guardado, pero solo los ultimos: son demasiados para tenerlos todos.
inline const char* nombre(BlockType t) {
    if (!es(t)) return nullptr;
    static thread_local std::map<int, std::string> N;
    const auto it = N.find((int)t);
    if (it != N.end()) return it->second.c_str();
    if (N.size() > 4096) N.clear();
    return (N[(int)t] = componerNombre(t)).c_str();
}

inline Color colorDe(BlockType t) {
    const int fam = familiaDe(t);
    const uint32_t p = parametrosDe(t);
    auto metal = [](int i) { const Elemento& e = elemento(metalDeAleacion(i)); return Color{ e.r, e.g, e.b }; };
    auto mez = [](Color a, Color b, int wa) {
        return Color{ (uint8_t)((a.r * wa + b.r * (100 - wa)) / 100), (uint8_t)((a.g * wa + b.g * (100 - wa)) / 100),
                      (uint8_t)((a.b * wa + b.b * (100 - wa)) / 100) };
    };
    switch (fam) {
        case ORGANICO: case ORGANICO2: return colorDeGrupo((int)campo(p, 6, 5), (int)campo(p, 0, 6));
        case SAL_ORGANICA: { const Elemento& e = elemento(cation((int)campo(p, 0, 6))); return mez({ e.r, e.g, e.b }, { 240, 238, 228 }, 40); }
        case LEY2: return mez(metal((int)campo(p, 0, 7)), metal((int)campo(p, 7, 7)), (int)campo(p, 14, 7));
        case LEY3: return mez(mez(metal((int)campo(p, 0, 7)), metal((int)campo(p, 7, 7)), 50), metal((int)campo(p, 14, 7)), 67);
        case LEY4: return mez(mez(metal((int)campo(p, 0, 6)), metal((int)campo(p, 6, 6)), 50),
                              mez(metal((int)campo(p, 12, 6)), metal((int)campo(p, 18, 6)), 50), 50);
        case SAL_DOBLE: return mez(mezclaCompuesto((int)campo(p, 0, 6), (int)campo(p, 12, 7)),
                                   mezclaCompuesto((int)campo(p, 6, 6), (int)campo(p, 12, 7)), 50);
        case SAL_MIXTA: return mez(mezclaCompuesto((int)campo(p, 0, 6), (int)campo(p, 6, 7)),
                                   mezclaCompuesto((int)campo(p, 0, 6), (int)campo(p, 13, 7)), 50);
        case DOPADO: {
            const Elemento& d = elemento((int)campo(p, 13, 7));
            return mez(mezclaCompuesto((int)campo(p, 0, 6), (int)campo(p, 6, 7)), { d.r, d.g, d.b }, 85 - 3 * (int)campo(p, 20, 4));
        }
        case INTERMETALICO: {
            const int x = (int)campo(p, 14, 3) + 1, y = (int)campo(p, 17, 3) + 1;
            return mez(metal((int)campo(p, 0, 7)), metal((int)campo(p, 7, 7)), 100 * x / (x + y));
        }
        case POLIMERO: { const Tinte& c = tinteDe((int)campo(p, 13, 4)); return { c.r, c.g, c.b }; }
        case SOLUCION: return mez(mezclaCompuesto((int)campo(p, 0, 6), (int)campo(p, 6, 7)), { 200, 225, 245 },
                                  20 + (int)campo(p, 16, 7) * 6 / 10);
        case CERAMICA: {
            auto ox = [](int c) { return mezclaCompuesto(c, A_OXIDO); };
            return mez(mez(ox((int)campo(p, 0, 6)), ox((int)campo(p, 6, 6)), 50), ox((int)campo(p, 12, 6)), 67);
        }
        case COMPOSITE: return mez(metal((int)campo(p, 0, 7)),
                                   mezclaCompuesto((int)campo(p, 7, 6), refuerzoAnion((int)campo(p, 13, 2))), 100 - (int)campo(p, 15, 7));
        default: return { 255, 255, 255 };
    }
}
// El estado en que sale al hacerla: los organicos cortos son gases; los medios, liquidos.
inline int estadoNatural(int fam, uint32_t p) {
    if (fam == SOLUCION) return LIQUIDO;
    if (fam == ORGANICO || fam == ORGANICO2) {
        const int n = (int)campo(p, 0, 6), g = (int)campo(p, 6, 5);
        const bool ligero = g == G_ALCANO || g == G_FLUORO || g == G_CLORO || g == G_ETER;
        if (fam == ORGANICO && ligero && n <= 4) return GAS;
        return n <= (ligero ? 16 : 11) ? LIQUIDO : SOLIDO;
    }
    return SOLIDO;
}
inline BlockType nueva(int fam, uint32_t p) { return valido(fam, p) ? de(fam, estadoNatural(fam, p), p) : BLOCK_AIR; }
inline bool esMetalica(int fam) { return fam == LEY2 || fam == LEY3 || fam == LEY4 || fam == INTERMETALICO || fam == COMPOSITE; }
inline bool esSal(int fam) { return fam == SAL_ORGANICA || fam == SAL_DOBLE || fam == SAL_MIXTA || fam == DOPADO; }
inline const char* texturaDeBloque(BlockType t) {
    const int fam = familiaDe(t);
    if (esMetalica(fam)) return "Quimica metal.png";
    if (esSal(fam) || fam == SOLUCION) return "Quimica cristal.png";
    if (fam == CERAMICA) return "Quimica roca.png";
    return "Quimica terron.png";
}
// El icono: uno de 1.944 (nueve formas por 216 colores), que hace tools/preparar_moleculas.py.
inline std::string rutaDeIcono(BlockType t) {
    const int fam = familiaDe(t);
    const char* forma = "cristal";
    switch (estadoDe(t)) {
        case LIQUIDO: forma = "liquido"; break;
        case GAS:     forma = "gas"; break;
        case EN_BLOQUE: {
            const std::string tx = texturaDeBloque(t);
            forma = tx == "Quimica metal.png" ? "cubometal" : (tx == "Quimica cristal.png" ? "cubocristal" :
                    (tx == "Quimica roca.png" ? "cuboroca" : "cuboterron"));
            break;
        }
        default: forma = esMetalica(fam) ? "lingote" : ((fam == POLIMERO || fam == CERAMICA) ? "roca" : "cristal"); break;
    }
    const Color c = colorDe(t);
    const int i = (c.r * 6 / 256) * 36 + (c.g * 6 / 256) * 6 + (c.b * 6 / 256);
    return std::string("Textures/Moleculas/") + forma + "_" + std::to_string(i) + ".png";
}

// Cuantas sustancias hay en una familia (contadas una a una; tarda: es para la prueba).
inline long long contar(int fam) {
    long long n = 0;
    for (uint32_t p = 0; p < (1u << 24); ++p) if (valido(fam, p)) ++n;
    return n;
}

} // namespace Mol
