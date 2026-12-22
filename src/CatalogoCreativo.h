#pragma once
// ============================================================================
// EL CATALOGO DEL MODO CREATIVO
// ============================================================================
// PEDIDO: "que redisenes el orden del inventario solo en modo creativo, que
// este dividido en 5 secciones y cada seccion tiene 100 bloques, items etc":
//
//   1  NATURAL       bloques e items naturales
//   2  CONSTRUCCION  de construccion, y los items que ayudan a construir
//   3  VEGETACION    arboles y plantas: lo que en supervivencia no se consigue
//                    a mano
//   4  ELEMENTOS     (se llamaba METALES; PEDIDO: "cambia [el nombre] de la
//                    seccion de Metales, llamada Elementos")
//                    "empezando desde minerales hasta las sustancias": del
//                    natural al mas sintetico, con MINI SECCIONES que bajan
//                    una por una, la primera la del hidrogeno "y de ahi hasta
//                    el elemento mas pesado del juego"
//   5  VARIOS        lo que no es de ninguna de las otras (recipientes, fauna)
//
// "y anade un buscador [...] te permite explorar un bloque/item buscado o
// asociado a ese nombre".
//
// Antes el creativo era el inventario mismo, con sus mas de 30.000 casillas en
// fila por orden de ID. Ahora el inventario del jugador es el de siempre (45
// casillas) y esto es un CATALOGO aparte del que se coge.
//
// Aqui va lo que se puede probar sin abrir la ventana: que hay en cada
// seccion, en que orden, el buscador y donde cae cada casilla del panel.
// ============================================================================

#include "BlockType.h"
#include "Quimica.h"
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace Catalogo {

enum Seccion : int { NATURAL = 0, CONSTRUCCION, VEGETACION, METALES, VARIOS, N_SECCIONES };
constexpr int COLUMNAS = 10, FILAS = 10;
constexpr int POR_PAGINA = COLUMNAS * FILAS;        // los 100 del pedido

inline const char* nombreCorto(int s) {
    static const char* N[N_SECCIONES] = { "NATURAL", "CONSTRUIR", "VEGETAL", "ELEMENTOS", "VARIOS" };
    return N[s < 0 ? 0 : (s >= N_SECCIONES ? N_SECCIONES - 1 : s)];
}
inline const char* nombreLargo(int s) {
    static const char* N[N_SECCIONES] = { "BLOQUES E ITEMS NATURALES", "CONSTRUCCION Y HERRAMIENTAS",
                                          "ARBOLES Y VEGETACION", "ELEMENTOS Y SUSTANCIAS", "RECIPIENTES Y FAUNA" };
    return N[s < 0 ? 0 : (s >= N_SECCIONES ? N_SECCIONES - 1 : s)];
}

// Los bloques e items de SIEMPRE (los del enum) que son de un metal: su mena,
// sus pedazos, su lingote. Van en la mini seccion de su elemento. -1 = no es.
inline int elementoDeBloque(BlockType t) {
    auto E = [](const char* s) { return Quimica::elementoDeSimbolo(s, (int)std::strlen(s)); };
    switch ((int)t) {
        case BLOCK_COAL_ITEM: return E("C");
        case BLOCK_MINERAL_ESCANDIO: return E("Sc");
        case BLOCK_MINERAL_TITANIO: return E("Ti");
        case BLOCK_MINERAL_VANADIO: return E("V");
        case BLOCK_MINERAL_CROMO: return E("Cr");
        case BLOCK_MINERAL_MANGANESO: return E("Mn");
        case BLOCK_IRON_ORE: case BLOCK_MINERAL_HIERRO: case BLOCK_PEDAZO_GOETHITA: case BLOCK_PEDAZO_HEMATITE:
        case BLOCK_PEDAZO_LIMONITA: case BLOCK_PIRITA: case BLOCK_PEDAZO_MAGNETITA: case BLOCK_LINGOTE_HIERRO:
        case BLOCK_LINGOTE_ACERO: case BLOCK_ACERO_HEMATITA_MAGNETITA: case BLOCK_ACERO_LIMONITA_HEMATITA:
        case BLOCK_ACERO_LIMONITA_MAGNETITA: case BLOCK_ACERO_MAGNETITA_PIRITA: case BLOCK_ACERO_PIRITA_LIMONITA:
            return E("Fe");
        case BLOCK_MINERAL_COBALTO: return E("Co");
        case BLOCK_MINERAL_NIQUEL: return E("Ni");
        case BLOCK_PEDAZO_COBRE: case BLOCK_RAW_COPPER: case BLOCK_LINGOTE_COBRE: case BLOCK_LINGOTE_LATON:
            return E("Cu");
        case BLOCK_RAW_ZINC: case BLOCK_SMITHSONITA: case BLOCK_LINGOTE_ZINC: return E("Zn");
        default: return -1;
    }
}

// En que seccion va cada cosa.
inline int seccionDe(BlockType t) {
    if (Quimica::enRango(t) || elementoDeBloque(t) >= 0) return METALES;

    // Construccion: las herramientas y armas, y lo que se fabrica para levantar algo.
    if (esHerramientaGastable(t) || esHacha(t) || esPico(t) || esPala(t) || esMartillo(t) || esArma(t)) return CONSTRUCCION;
    if (esTablon(t) || esTechoDeHojas(t) || esHorno(t)) return CONSTRUCCION;
    switch ((int)t) {
        case BLOCK_COBBLESTONE: case BLOCK_BRICKS: case BLOCK_GLASS: case BLOCK_LADRILLO_BARRO: case BLOCK_MORTERO:
        case BLOCK_CAL: case BLOCK_CENIZA: case BLOCK_TECHO_HOJAS: case BLOCK_TECHO_SUELO: case BLOCK_HORNO:
        case BLOCK_MESA_REFINERIA: case BLOCK_STICK: case BLOCK_HILO_IXTLE:
        case BLOCK_PEDERNAL_AFILADO: case BLOCK_OBSIDIANA_AFILADA:
            return CONSTRUCCION;
        default: break;
    }

    // Recipientes y fauna.
    if (esTazon(t) || esHuevoDeSpawn(t) || esCadaverDePecari(t) || esCadaverColibri(t) || t == BLOCK_AGUAMIEL) return VARIOS;

    // Vegetacion: arboles enteros y plantas.
    if (esTroncoDeArbol(t) || esHojaDeArbol(t) || esRaiz(t) || esItemDeFlor(t) || esPencaDeMaguey(t) ||
        esPencaDeNopal(t) || esIxtle(t) || esCladodio(t) || esTuna(t))
        return VEGETACION;
    switch ((int)t) {
        case BLOCK_RAMA_PINO: case BLOCK_RAMA_ENCINO: case BLOCK_RAMA_OYAMEL: case BLOCK_RAMA_OCOTE:
        case BLOCK_TALLGRASS: case BLOCK_ORANGE_FLOWER: case BLOCK_PINA_PINO:
        case BLOCK_HOJA_ARBOL:      // la Hoja, item (2026-12-20: las hojas ya no son bloques)
        case BLOCK_NOPAL_BASE_PASTO: case BLOCK_NOPAL_BASE_TIERRA: case BLOCK_NOPAL_BASE_ARENA:
        case BLOCK_NOPAL_BASE_T_ARCILLA: case BLOCK_NOPAL_BASE_A_ARCILLA: case BLOCK_NOPAL_TALLO:
        case BLOCK_NOPAL_FRUTO: case BLOCK_NOPAL_MOJADO: case BLOCK_NOPAL_TIRAS: case BLOCK_NOPAL_SIN_BABA:
        case BLOCK_NOPAL_BABA: case BLOCK_NOPAL_SECO: case BLOCK_ESPINAS_NOPAL: case BLOCK_NOPAL_PUESTO:
        case BLOCK_PENCA_NOPAL_PUESTA: case BLOCK_MAGUEY_PUNTA: case BLOCK_MAGUEY_HUECO: case BLOCK_MAGUEY_PUESTO:
        case BLOCK_AGAVE_AZUL_PUESTO: case BLOCK_LEAVES_OCOTE_CHINO_RAMA: case BLOCK_LEAVES_OCOTE_RAMA:
            return VEGETACION;
        default: break;
    }
    return NATURAL;
}

// Una mini seccion de los metales: lo de un elemento (o, la ultima, las
// sustancias calculadas, con elemento -1).
struct Mini {
    int elemento = -1;
    std::vector<BlockType> items;
    std::string titulo;         // las que no son de un elemento se llaman por esto
};

// Lo que se come o se bebe: para la mini seccion de COMIDA.
inline bool esComida(BlockType t) {
    if (esTuna(t) || esTazonConAgua(t) || esTazonConAguamiel(t)) return true;
    switch ((int)t) {
        case BLOCK_NOPAL_FRUTO: case BLOCK_NOPAL_TIRAS: case BLOCK_NOPAL_SIN_BABA: case BLOCK_NOPAL_BABA:
        case BLOCK_NOPAL_CLADODIO: case BLOCK_PINA_PINO: case BLOCK_CADAVER_PECARI: case BLOCK_CADAVER_PECARI_LABIOS: case BLOCK_PENCA_AGAVE_AZUL:
            return true;
        default: return false;
    }
}
// Los aniones organicos: sus sales van con los compuestos organicos.
inline bool esAnionOrganico(int an) {
    using namespace Quimica;
    switch (an) {
        case A_ACETATO: case A_OXALATO: case A_FORMIATO: case A_CITRATO: case A_TARTRATO: case A_ESTEARATO:
        case A_BENZOATO: case A_LACTATO: case A_GLUCONATO: case A_PALMITATO: case A_LAURATO: case A_OLEATO:
        case A_SALICILATO: case A_ACETILACETONATO:
            return true;
        default: return false;
    }
}

struct Datos {
    std::vector<BlockType> seccion[N_SECCIONES];    // la de METALES no se usa: va en `minis`
    std::vector<Mini> minis;                        // del hidrogeno al mas pesado, y al final las calculadas
    // ⭐ LAS TRES DE VEGETAL. PEDIDO: "anade en Vegetal nuevas 2 minisecciones
    // aparte de la original, una de Comida de todo, otra de compuestos y
    // sustancias organicas". La 0 es la de siempre (arboles y plantas).
    std::vector<Mini> minisVeg;

    // Las mini secciones de una pestana, o nullptr si no tiene.
    const std::vector<Mini>* minisDe(int s) const {
        if (s == METALES && !minis.empty()) return &minis;
        if (s == VEGETACION && !minisVeg.empty()) return &minisVeg;
        return nullptr;
    }
    std::vector<BlockType> sueltos[Quimica::N_ELEMENTOS];   // los del enum, hasta que se arman las minis

    void limpiar() {
        for (auto& s : seccion) s.clear();
        for (auto& s : sueltos) s.clear();
        minis.clear();
        minisVeg.clear();
    }

    // Uno de los bloques o items de siempre.
    void poner(BlockType t) {
        if (t == BLOCK_TALLGRASS) return;   // retirada (2026-12-05): el pasto lleva su mata 3D
        const int e = elementoDeBloque(t);
        if (e >= 0) { sueltos[e].push_back(t); return; }
        const int s = seccionDe(t);
        seccion[s == METALES ? VARIOS : s].push_back(t);
    }

    // Arma las mini secciones de los metales. La tabla de elementos va por
    // numero atomico, asi que recorrerla es ir del hidrogeno al uranio. Dentro
    // de cada una, "del natural al mas sintetico":
    //
    //   las menas que salen en la roca -> sus bloques y pedazos de siempre ->
    //   el elemento (mineral, pepita, puro, polvo, bloque) -> el polvo y el
    //   bloque de sus minerales -> sus compuestos -> sus hidratos -> su otro
    //   estado de oxidacion -> los minerales que solo se sintetizan -> sus
    //   aleaciones de dos metales -> sus aleaciones con nombre propio.
    //
    // Una aleacion de dos metales sale en la mini seccion de LOS DOS.
    void ponerQuimica() {
        using namespace Quimica;
        minis.clear();
        std::vector<std::vector<int>> naturalesDeE((size_t)N_ELEMENTOS), propiasDeE((size_t)N_ELEMENTOS);
        for (int k = 0; k < numNaturales(); ++k) {
            const Formula& f = formulaDeNatural(k);
            if (f.n > 0 && f.e[0] < N_ELEMENTOS) naturalesDeE[f.e[0]].push_back(k);
        }
        for (int k = 0; k < numPropias(); ++k) {
            const Formula& f = formulaDePropia(k);
            if (f.n > 0 && f.e[0] < N_ELEMENTOS) propiasDeE[f.e[0]].push_back(k);
        }
        auto sintetico = [](int k) { const char c = natural(k).tex; return c >= 'a' && c <= 'z'; };
        // Los 900 del tercer reparto (QuimicaReparto900.h), en la de su elemento principal.
        std::vector<std::vector<int>> extrasDeE((size_t)N_ELEMENTOS);
        for (int k = 0; k < N_EXTRAS; ++k) {
            const Formula& f = formulaDeExtra(k);
            if (f.n > 0 && f.e[0] < N_ELEMENTOS) extrasDeE[f.e[0]].push_back(k);
        }

        for (int e = 0; e < N_ELEMENTOS; ++e) {
            Mini m;
            m.elemento = e;
            auto mete = [&](BlockType t) { if (t != BLOCK_AIR && es(t)) m.items.push_back(t); };

            for (int k : naturalesDeE[(size_t)e]) if (!sintetico(k)) mete(deNatural(k, MINERAL));
            for (BlockType t : sueltos[e]) m.items.push_back(t);
            for (Forma f : { MINERAL, PEPITA, PURO, POLVO, BLOQUE }) mete(deElemento(e, f));
            for (int k : naturalesDeE[(size_t)e]) if (!sintetico(k)) { mete(deNatural(k, POLVO)); mete(deNatural(k, BLOQUE)); }
            // Los minerales naturales de los 900 van con los demas naturales.
            for (int k : extrasDeE[(size_t)e])
                if (extraEsNatural(k)) for (Forma f : { MINERAL, POLVO, BLOQUE }) mete(deExtra(k, f));

            const int cat = cationDeElemento(e);
            if (cat >= 0) {
                for (int an = 0; an < N_ANIONES_HAY; ++an)
                    for (Forma f : { MINERAL, POLVO, BLOQUE }) mete(deCompuesto(cat, an, f));
                for (int an = 0; an < N_ANIONES_HAY; ++an) mete(deHidrato(cat, an));
                for (int an = 0; an < N_ANIONES_HAY; ++an) { mete(deEstado2(cat, an, MINERAL)); mete(deEstado2(cat, an, POLVO)); }
            }
            for (int k : naturalesDeE[(size_t)e])
                if (sintetico(k)) for (Forma f : { MINERAL, POLVO, BLOQUE }) mete(deNatural(k, f));
            // Y los de laboratorio de los 900, detras de los sinteticos.
            for (int k : extrasDeE[(size_t)e])
                if (!extraEsNatural(k)) for (Forma f : { MINERAL, POLVO, BLOQUE }) mete(deExtra(k, f));

            const int i = aleanteDeElemento(e);
            if (i >= 0)
                for (int j = 0; j < N_ALEANTES; ++j) {
                    if (j == i) continue;
                    const int a = i < j ? i : j, b = i < j ? j : i;
                    mete(deAleacionDe(a, b, PURO));
                    mete(deAleacionDe(a, b, BLOQUE));
                }
            for (int k : propiasDeE[(size_t)e]) { mete(dePropia(k, PURO)); mete(dePropia(k, BLOQUE)); }

            if (!m.items.empty()) minis.push_back(std::move(m));
        }

        // Y una MUESTRA de las sustancias calculadas (Moleculas.h): son mas de
        // cien millones, asi que las demas se hacen en el horno.
        Mini calc;
        for (int fam = 0; fam < Mol::N_FAMILIAS; ++fam) {
            int puestas = 0;
            for (uint32_t p = 0; p < (1u << 24) && puestas < 160; p += 977u) {
                const BlockType t = Mol::nueva(fam, p);
                if (t != BLOCK_AIR) { calc.items.push_back(t); ++puestas; }
            }
        }
        if (!calc.items.empty()) minis.push_back(std::move(calc));
        armarVegetal();
    }

    // Las tres mini secciones de VEGETAL. Va despues de poner todo lo demas.
    void armarVegetal() {
        using namespace Quimica;
        minisVeg.clear();
        Mini plantas, comida, organicos;
        plantas.titulo = "ARBOLES Y VEGETACION";
        plantas.items = seccion[VEGETACION];
        // COMIDA "de todo": lo que se come o se bebe, este en la seccion que este.
        comida.titulo = "COMIDA";
        for (int s = 0; s < N_SECCIONES; ++s)
            for (BlockType t : seccion[s]) if (esComida(t)) comida.items.push_back(t);
        // ORGANICOS, del natural al mas sintetico: el carbon -> una muestra de
        // las moleculas organicas (alcanos, alcoholes, acidos...), sus sales y
        // los polimeros -> las sales organicas de cada metal (acetatos,
        // oxalatos, citratos, estearatos...).
        organicos.titulo = "COMPUESTOS Y SUSTANCIAS ORGANICAS";
        organicos.items.push_back(BLOCK_COAL_ITEM);
        for (int fam : { (int)Mol::ORGANICO, (int)Mol::ORGANICO2, (int)Mol::SAL_ORGANICA, (int)Mol::POLIMERO }) {
            int puestas = 0;
            for (uint32_t p = 0; p < (1u << 24) && puestas < 300; p += 331u) {
                const BlockType t = Mol::nueva(fam, p);
                if (t != BLOCK_AIR) { organicos.items.push_back(t); ++puestas; }
            }
        }
        for (int an = 0; an < N_ANIONES_HAY; ++an) {
            if (!esAnionOrganico(an)) continue;
            for (int cat = 0; cat < N_CATIONES; ++cat)
                for (Forma f : { MINERAL, POLVO, BLOQUE }) {
                    const BlockType t = deCompuesto(cat, an, f);
                    if (t != BLOCK_AIR && es(t)) organicos.items.push_back(t);
                }
        }
        minisVeg.push_back(std::move(plantas));
        minisVeg.push_back(std::move(comida));
        minisVeg.push_back(std::move(organicos));
    }

    size_t total() const {
        size_t n = 0;
        for (const auto& s : seccion) n += s.size();
        for (const auto& m : minis) n += m.items.size();
        return n;
    }
};

inline std::string tituloDeMini(const Mini& m) {
    if (!m.titulo.empty()) return m.titulo;
    if (m.elemento < 0) return "SUSTANCIAS CALCULADAS";
    const Quimica::Elemento& e = Quimica::elemento(m.elemento);
    return std::string(e.simbolo) + "  " + e.nombre;
}

// ----------------------------------------------------------------------------
// EL BUSCADOR
// ----------------------------------------------------------------------------
// Para comparar: en mayusculas y sin acentos ("Óxido" = "OXIDO", "ñ" = "N").
inline std::string normal(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c == 0xC3 && i + 1 < s.size()) {
            unsigned char d = (unsigned char)s[++i];
            if (d >= 0xA0) d = (unsigned char)(d - 0x20);          // minuscula -> mayuscula
            char r = '?';
            if (d >= 0x80 && d <= 0x85) r = 'A';
            else if (d == 0x87) r = 'C';
            else if (d >= 0x88 && d <= 0x8B) r = 'E';
            else if (d >= 0x8C && d <= 0x8F) r = 'I';
            else if (d == 0x91) r = 'N';
            else if (d >= 0x92 && d <= 0x96) r = 'O';
            else if (d >= 0x99 && d <= 0x9C) r = 'U';
            o += r;
        } else if (c >= 'a' && c <= 'z') o += (char)(c - 32);
        else if (c < 0x80) o += (char)c;
    }
    while (!o.empty() && o.front() == ' ') o.erase(o.begin());
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

// Todo lo del catalogo con su nombre ya normalizado, una vez.
struct Indice {
    std::vector<BlockType> id;
    std::vector<std::string> nombre;
};
inline void indexar(const Datos& d, Indice& ix, const char* (*nombreDe)(BlockType)) {
    ix.id.clear();
    ix.nombre.clear();
    std::unordered_set<int> visto;
    auto mete = [&](BlockType t) {
        if (!visto.insert((int)t).second) return;
        const char* n = nombreDe(t);
        ix.id.push_back(t);
        ix.nombre.push_back(n ? normal(n) : std::string());
    };
    for (const auto& s : d.seccion) for (BlockType t : s) mete(t);
    for (const auto& m : d.minis) for (BlockType t : m.items) mete(t);
    for (const auto& m : d.minisVeg) for (BlockType t : m.items) mete(t);
}

// Lo que responde a un texto, lo mas parecido primero:
//   el nombre exacto -> los que EMPIEZAN asi -> los que lo contienen -> los que
//   tienen todas sus palabras -> y lo ASOCIADO: si el texto es un elemento (su
//   nombre o su simbolo), toda su mini seccion, aunque el nombre no lo diga
//   (buscar "cobre" trae tambien el laton y la calcopirita).
inline std::vector<BlockType> buscar(const Datos& d, const Indice& ix, const std::string& texto, size_t maximo = 600) {
    std::vector<BlockType> salida;
    const std::string q = normal(texto);
    if (q.empty()) return salida;
    std::vector<std::string> palabras;
    for (size_t i = 0; i < q.size();) {
        while (i < q.size() && q[i] == ' ') ++i;
        size_t j = i;
        while (j < q.size() && q[j] != ' ') ++j;
        if (j > i) palabras.push_back(q.substr(i, j - i));
        i = j;
    }
    std::vector<BlockType> cubo[4];
    for (size_t k = 0; k < ix.id.size(); ++k) {
        const std::string& n = ix.nombre[k];
        if (n.empty()) continue;
        const size_t p = n.find(q);
        if (p == 0) cubo[n.size() == q.size() ? 0 : 1].push_back(ix.id[k]);
        else if (p != std::string::npos) cubo[2].push_back(ix.id[k]);
        else if (palabras.size() > 1) {
            bool todas = true;
            for (const auto& w : palabras) if (n.find(w) == std::string::npos) { todas = false; break; }
            if (todas) cubo[3].push_back(ix.id[k]);
        }
    }
    std::unordered_set<int> visto;
    auto mete = [&](BlockType t) { if (salida.size() < maximo && visto.insert((int)t).second) salida.push_back(t); };
    for (const auto& c : cubo) for (BlockType t : c) mete(t);
    // Lo asociado al elemento.
    for (const auto& m : d.minis) {
        if (m.elemento < 0) continue;
        const Quimica::Elemento& e = Quimica::elemento(m.elemento);
        const std::string nom = normal(e.nombre), sim = normal(e.simbolo);
        const bool esEste = q == sim || (q.size() >= 3 && nom.compare(0, q.size(), q) == 0);
        if (esEste) for (BlockType t : m.items) mete(t);
    }
    return salida;
}

// ----------------------------------------------------------------------------
// EL PANEL: a la izquierda del inventario, que se queda donde estaba
// ----------------------------------------------------------------------------
// Pestanas, buscador, cabecera (con las flechas de las mini secciones) y la
// cuadricula de 10 x 10. `inventarioX` es donde empieza la parrilla del
// inventario (InventarioLayout::startX).
struct Panel {
    float x = 0, ancho = 0, lado = 0, paso = 0;
    float tabY = 120.0f, tabH = 22.0f, tabW = 0, tabPaso = 0;
    float buscaY = 146.0f, buscaH = 22.0f;
    float cabY = 172.0f, cabH = 20.0f;
    float gridY = 196.0f;
    float pieY = 0;
};
inline Panel panel(float inventarioX) {
    Panel p;
    p.paso = 37.0f;
    const float sitio = inventarioX - 14.0f;
    if (sitio < p.paso * COLUMNAS) p.paso = sitio / COLUMNAS;
    if (p.paso < 22.0f) p.paso = 22.0f;
    p.lado = p.paso - 3.0f;
    p.ancho = p.paso * COLUMNAS - 3.0f;
    p.x = inventarioX - 20.0f - p.ancho;
    if (p.x < 6.0f) p.x = 6.0f;
    p.tabPaso = (p.ancho + 3.0f) / N_SECCIONES;
    p.tabW = p.tabPaso - 3.0f;
    p.pieY = p.gridY + p.paso * FILAS + 2.0f;
    return p;
}
inline bool enPanel(const Panel& p, float mx, float my) {
    return mx >= p.x - 4.0f && mx <= p.x + p.ancho + 4.0f && my >= p.tabY - 4.0f && my <= p.pieY + 18.0f;
}
// La pestana bajo el raton, o -1.
inline int pestanaEn(const Panel& p, float mx, float my) {
    if (my < p.tabY || my > p.tabY + p.tabH) return -1;
    for (int s = 0; s < N_SECCIONES; ++s) {
        const float x = p.x + s * p.tabPaso;
        if (mx >= x && mx <= x + p.tabW) return s;
    }
    return -1;
}
inline bool enBuscador(const Panel& p, float mx, float my) {
    return mx >= p.x && mx <= p.x + p.ancho && my >= p.buscaY && my <= p.buscaY + p.buscaH;
}
// Las flechas de la cabecera: -1 la de la izquierda, +1 la de la derecha, 0 ninguna.
inline int flechaEn(const Panel& p, float mx, float my) {
    if (my < p.cabY || my > p.cabY + p.cabH) return 0;
    if (mx >= p.x && mx <= p.x + 24.0f) return -1;
    if (mx >= p.x + p.ancho - 24.0f && mx <= p.x + p.ancho) return 1;
    return 0;
}
// La casilla de la cuadricula bajo el raton (0..99), o -1.
inline int celdaEn(const Panel& p, float mx, float my) {
    if (mx < p.x || my < p.gridY) return -1;
    const int col = (int)((mx - p.x) / p.paso), fila = (int)((my - p.gridY) / p.paso);
    if (col < 0 || col >= COLUMNAS || fila < 0 || fila >= FILAS) return -1;
    if (mx - (p.x + col * p.paso) > p.lado || my - (p.gridY + fila * p.paso) > p.lado) return -1;
    return fila * COLUMNAS + col;
}
// Hasta donde baja la rueda con `n` cosas: en filas.
inline int topeDeScroll(size_t n) {
    const int filas = (int)((n + COLUMNAS - 1) / COLUMNAS);
    return filas > FILAS ? filas - FILAS : 0;
}

// ----------------------------------------------------------------------------
// EL ESTADO: en que seccion se esta, por donde va la rueda y que se busca
// ----------------------------------------------------------------------------
struct Estado {
    int seccion = NATURAL;
    int scroll = 0;         // filas bajadas
    int mini = 0;           // la mini seccion de los elementos
    int miniVeg = 0;        // y la de vegetal
    std::string busca;
    bool escribiendo = false;
    std::vector<BlockType> hallados;
    std::string buscaHecha;

    const std::vector<BlockType>& lista(const Datos& d) const {
        static const std::vector<BlockType> nada;
        if (!busca.empty()) return hallados;
        if (const std::vector<Mini>* ms = d.minisDe(seccion)) return (*ms)[(size_t)miniAqui(d)].items;
        (void)nada;
        return d.seccion[seccion];
    }
    // La mini seccion en la que se esta dentro de la pestana actual (0 si no tiene).
    int& miniRef() { return seccion == VEGETACION ? miniVeg : mini; }
    int miniAqui(const Datos& d) const {
        const std::vector<Mini>* ms = d.minisDe(seccion);
        if (!ms) return 0;
        const int m = seccion == VEGETACION ? miniVeg : mini;
        return m < 0 ? 0 : (m >= (int)ms->size() ? (int)ms->size() - 1 : m);
    }
    void irA(int s) {
        seccion = s < 0 ? 0 : (s >= N_SECCIONES ? N_SECCIONES - 1 : s);
        scroll = 0;
        busca.clear();
        escribiendo = false;
    }
    // Cambia de mini seccion; devuelve false si no hay mas por ese lado.
    bool otraMini(const Datos& d, int paso) {
        const std::vector<Mini>* ms = d.minisDe(seccion);
        if (!ms) return false;
        const int n = miniAqui(d) + paso;
        if (n < 0 || n >= (int)ms->size()) return false;
        miniRef() = n;
        scroll = 0;
        return true;
    }
    // La rueda: baja o sube filas; en los metales, al acabarse una mini
    // seccion se pasa a la siguiente ("que bajan una por una").
    void rueda(const Datos& d, int filas) {
        const bool porMinis = busca.empty() && d.minisDe(seccion) != nullptr;
        const int antes = scroll;
        const int tope = topeDeScroll(lista(d).size());
        scroll += filas;
        if (scroll > tope) {
            // Primero se llega al final de esta; el siguiente toque ya cambia.
            if (antes < tope || !porMinis || !otraMini(d, +1)) scroll = tope;
        } else if (scroll < 0) {
            if (antes > 0 || !porMinis || !otraMini(d, -1)) scroll = 0;
            else scroll = topeDeScroll(lista(d).size());
        }
    }
};

} // namespace Catalogo
