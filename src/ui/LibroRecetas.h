#pragma once

#include "../BlockType.h"
#include "../Inventory.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ============================================================================
// ⭐ EL LIBRO DE RECETAS (HISTORIAL DE CRAFTEOS)
// ============================================================================
// PEDIDO: "anade un boton [el libro azul] y este al presionarlo, se muestra
// debajo de la parte de crafteos, una seccion de Historial de Crafteos, osea,
// un libro de recetas. y podras hacer scroll, tendra un buscador y quiero que
// tomes foto de los items y bloques de cada item en la seccion de crafteo en
// sus ordenes posibles [...] esto es el hacha y su nuevo crafteo, y que
// intercambie de orden posible en la imagen de la receta".
//
// Aqui vive TODO lo que no es dibujo, para poder probarlo sin OpenGL:
//
//   1. EL EMPAREJADOR DE RECETAS (coincide). Es el que usa el juego de verdad:
//      CraftingSystem::matchesRecipe (main.cpp) lo llama. Asi el libro y la
//      rejilla no pueden discrepar: lo que el libro ensena, la rejilla lo
//      acepta, porque las variantes se FILTRAN con este mismo emparejador.
//   2. LAS VARIANTES de cada receta (sus "ordenes posibles"): con forma, la
//      receta y su espejo izquierda-derecha; sin forma, ademas, los
//      ingredientes intercambiados y movidos de sitio.
//   3. EL BUSCADOR: mayusculas y sin acentos ("hácha" = "HACHA").
//   4. EL HISTORIAL: que resultados ha crafteado ya el jugador en este mundo
//      (van primero y marcados). Se guarda en saves/<mundo>/recetas.txt.
//   5. RELLENAR LA REJILLA desde el inventario al hacer clic en una receta.

namespace LibroRecetas {

using Rejilla = std::array<BlockType, 9>;

inline Rejilla rejillaVacia() {
    Rejilla r;
    r.fill(BLOCK_AIR);
    return r;
}

// ----------------------------------------------------------------------------
// ⭐ 1. EL EMPAREJADOR
// ----------------------------------------------------------------------------
// ⭐ EL ESPEJO. PEDIDO: "[ . hilo obsidiana / . palo obsidiana / . palo . ] ,
// [ obsidiana hilo . / obsidiana palo . / . palo . ] esto es el hacha y su
// nuevo crafteo". El hacha volteada izquierda-derecha es la MISMA hacha:
// antes una receta con forma solo valia tal cual se escribio (el hacha de
// pedernal, con el filo a la derecha); ahora vale tambien su espejo. NO se
// acepta voltear de arriba abajo: el mango va debajo de la cabeza, siempre.
//
// ⚠️ Y NO SE ACEPTA MOVER LA FORMA DE SITIO. Se probo (desplazar + espejo,
// como Minecraft) y el banco lo cazo: "[LIBRO] choque: la receta 498 (PALA DE
// PIEDRA) TAL CUAL da MARTILLO DE PIEDRA". El juego distingue herramientas
// por la COLUMNA: piedra / hilo / palo en la columna izquierda es la pala y
// en la del centro el martillo. Con desplazamiento la pala no se podia
// craftear. El espejo no choca con nada (0 choques en las 580 recetas).
//
// Poner esto en false devuelve el emparejador de antes (casilla exacta); el
// libro se adapta solo, porque filtra sus variantes con este emparejador.
constexpr bool ACEPTA_ESPEJO = true;

// La caja que ocupa lo no vacio. false si no hay nada.
struct Caja { int c0 = 3, f0 = 3, c1 = -1, f1 = -1; };
inline bool cajaDe(const Rejilla& r, Caja& k) {
    k = Caja();
    for (int i = 0; i < 9; ++i) {
        if (r[(size_t)i] == BLOCK_AIR) continue;
        const int c = i % 3, f = i / 3;
        k.c0 = (std::min)(k.c0, c); k.c1 = (std::max)(k.c1, c);
        k.f0 = (std::min)(k.f0, f); k.f1 = (std::max)(k.f1, f);
    }
    return k.c1 >= 0;
}

// Sin forma: los mismos tipos en el mismo numero de CASILLAS (no de
// unidades), donde sea. Igual que el std::map de antes, sin reservar memoria.
inline bool coincideSinForma(const Rejilla& g, const Rejilla& p) {
    BlockType tipo[18];
    int enG[18], enP[18], n = 0;
    auto hueco = [&](BlockType t) {
        for (int i = 0; i < n; ++i) if (tipo[i] == t) return i;
        tipo[n] = t; enG[n] = 0; enP[n] = 0;
        return n++;
    };
    for (int i = 0; i < 9; ++i) {
        if (g[(size_t)i] != BLOCK_AIR) ++enG[hueco(g[(size_t)i])];
        if (p[(size_t)i] != BLOCK_AIR) ++enP[hueco(p[(size_t)i])];
    }
    for (int i = 0; i < n; ++i) if (enG[i] != enP[i]) return false;
    return true;
}

// El espejo izquierda-derecha de una rejilla (la columna central se queda).
inline Rejilla espejo(const Rejilla& r) {
    Rejilla o = rejillaVacia();
    for (int i = 0; i < 9; ++i) o[(size_t)((i / 3) * 3 + 2 - i % 3)] = r[(size_t)i];
    return o;
}

// Con forma: la forma tal cual (casilla exacta) o, con ACEPTA_ESPEJO, su
// espejo izquierda-derecha. Casilla por casilla, sin reservar memoria.
inline bool coincideConForma(const Rejilla& g, const Rejilla& p) {
    if (g == p) return true;
    if (!ACEPTA_ESPEJO) return false;
    for (int i = 0; i < 9; ++i)
        if (g[(size_t)i] != p[(size_t)((i / 3) * 3 + 2 - i % 3)]) return false;
    return true;
}

inline bool coincide(const Rejilla& g, const Rejilla& p, bool sinForma) {
    return sinForma ? coincideSinForma(g, p) : coincideConForma(g, p);
}

// ----------------------------------------------------------------------------
// ⭐ 2. LAS VARIANTES ("SUS ORDENES POSIBLES")
// ----------------------------------------------------------------------------
// Candidatas, en el orden en que el libro las ensena:
//   - la receta tal cual se escribio (siempre la primera);
//   - su espejo izquierda-derecha (el ejemplo del hacha del pedido);
//   - SIN FORMA, ademas: los ingredientes rotados entre sus casillas (eso es
//     "intercambiar de orden" de verdad) y el grupo movido a otros sitios de
//     la rejilla. Una receta CON forma no se mueve: ver ACEPTA_ESPEJO.
// Sin repetidas: una receta simetrica (el tazon, el martillo en columna) no
// ensena dos veces la misma imagen. Y al final solo quedan las que el
// emparejador acepta (variantesAceptadas).
//
// El libro guarda como mucho TOPE_VARIANTES por receta: a 1,5 s cada una,
// 12 s de ciclo.
constexpr size_t TOPE_VARIANTES = 8;
constexpr double SEGUNDOS_POR_VARIANTE = 1.5;

// La forma de `r` con su caja movida a (col, fila).
inline Rejilla mover(const Rejilla& r, const Caja& k, int col, int fila) {
    Rejilla o = rejillaVacia();
    for (int f = k.f0; f <= k.f1; ++f)
        for (int c = k.c0; c <= k.c1; ++c)
            o[(size_t)((fila + f - k.f0) * 3 + col + c - k.c0)] = r[(size_t)(f * 3 + c)];
    return o;
}

inline void anadirSinRepetir(std::vector<Rejilla>& v, const Rejilla& r) {
    if (std::find(v.begin(), v.end(), r) == v.end()) v.push_back(r);
}

inline std::vector<Rejilla> candidatas(const Rejilla& p, bool sinForma) {
    std::vector<Rejilla> v;
    v.reserve(24);
    v.push_back(p);
    Caja k;
    if (!cajaDe(p, k)) return v;
    const Rejilla e = espejo(p);
    anadirSinRepetir(v, e);
    if (!sinForma) return v;
    // Los ingredientes rotados entre las casillas que ocupan.
    {
        int pos[9], n = 0;
        for (int i = 0; i < 9; ++i) if (p[(size_t)i] != BLOCK_AIR) pos[n++] = i;
        for (int giro = 1; giro < n; ++giro) {
            Rejilla o = rejillaVacia();
            for (int j = 0; j < n; ++j) o[(size_t)pos[(j + giro) % n]] = p[(size_t)pos[j]];
            anadirSinRepetir(v, o);
        }
    }
    // Y el grupo en otros sitios de la rejilla.
    Caja ke;
    cajaDe(e, ke);
    const int w = k.c1 - k.c0, h = k.f1 - k.f0;
    for (int fila = 0; fila + h < 3; ++fila)
        for (int col = 0; col + w < 3; ++col) {
            anadirSinRepetir(v, mover(p, k, col, fila));
            anadirSinRepetir(v, mover(e, ke, col, fila));
        }
    return v;
}

// Las que el emparejador ACEPTA (`acepta(rejilla)` -> bool), hasta `tope`.
// El juego pasa aqui su matchRecipe real: si una variante diera OTRA receta
// (un choque en la tabla) o ninguna, no sale en el libro.
template <class Acepta>
inline std::vector<Rejilla> variantesAceptadas(const Rejilla& p, bool sinForma, Acepta acepta,
                                               size_t tope = TOPE_VARIANTES) {
    std::vector<Rejilla> v;
    for (const Rejilla& c : candidatas(p, sinForma)) {
        if (v.size() >= tope) break;
        if (acepta(c)) v.push_back(c);
    }
    return v;
}

// Con el emparejador de este fichero y nada mas (para los tests).
inline std::vector<Rejilla> variantes(const Rejilla& p, bool sinForma, size_t tope = TOPE_VARIANTES) {
    return variantesAceptadas(p, sinForma, [&](const Rejilla& g) { return coincide(g, p, sinForma); }, tope);
}

// ----------------------------------------------------------------------------
// ⭐ LA PRIMERA RECETA QUE CASA, SIN RECORRER LA TABLA ENTERA
// ----------------------------------------------------------------------------
// El matchRecipe del juego prueba las recetas en orden y se queda con la
// primera que casa. Para armar el libro hay que preguntarselo a cada variante
// candidata de cada receta.
// MEDIDO (banco, 580 recetas, ~1.900 candidatas): 119 ms recorriendo la tabla
// entera en cada pregunta -- un tiron al abrir el libro la primera vez.
// Solo pueden casar las recetas con los MISMOS ingredientes (el mismo
// multiconjunto de casillas, con forma o sin ella), asi que se agrupan por esa
// "firma" y se prueba solo su grupo, en el orden de la tabla: misma respuesta
// que matchRecipe (hay un test que lo compara con el recorrido completo).
using Firma = std::array<int, 9>;
inline Firma firmaDe(const Rejilla& r) {
    Firma f;
    for (size_t i = 0; i < 9; ++i) f[i] = (int)r[i];
    std::sort(f.begin(), f.end());
    return f;
}
struct Indice {
    std::vector<Rejilla> patron;
    std::vector<uint8_t> sinForma;
    std::vector<std::pair<Firma, std::vector<int>>> grupos;   // ordenado por firma

    void armar(const std::vector<Rejilla>& p, const std::vector<uint8_t>& sf) {
        patron = p;
        sinForma = sf;
        grupos.clear();
        std::vector<std::pair<Firma, int>> todo;
        todo.reserve(p.size());
        for (size_t i = 0; i < p.size(); ++i) todo.push_back({ firmaDe(p[i]), (int)i });
        std::stable_sort(todo.begin(), todo.end(),
                         [](const std::pair<Firma, int>& a, const std::pair<Firma, int>& b) { return a.first < b.first; });
        for (const auto& t : todo) {
            if (grupos.empty() || grupos.back().first != t.first) grupos.push_back({ t.first, {} });
            grupos.back().second.push_back(t.second);    // en orden de tabla (stable_sort)
        }
    }
    // Indice de la primera receta que casa con `g`, o -1.
    int primeraQueCasa(const Rejilla& g) const {
        const Firma f = firmaDe(g);
        auto it = std::lower_bound(grupos.begin(), grupos.end(), f,
                                   [](const std::pair<Firma, std::vector<int>>& a, const Firma& b) { return a.first < b; });
        if (it == grupos.end() || it->first != f) return -1;
        for (int i : it->second)
            if (coincide(g, patron[(size_t)i], sinForma[(size_t)i] != 0)) return i;
        return -1;
    }
    // El recorrido de siempre (para comparar en los tests).
    int primeraQueCasaLenta(const Rejilla& g) const {
        for (size_t i = 0; i < patron.size(); ++i)
            if (coincide(g, patron[i], sinForma[i] != 0)) return (int)i;
        return -1;
    }
};

// Cual se ensena ahora: cambia cada SEGUNDOS_POR_VARIANTE.
inline int varianteEn(double segundos, size_t n) {
    if (n <= 1 || segundos < 0.0) return 0;
    return (int)((long long)(segundos / SEGUNDOS_POR_VARIANTE) % (long long)n);
}

// ----------------------------------------------------------------------------
// ⭐ 3. EL BUSCADOR
// ----------------------------------------------------------------------------
// En mayusculas y sin acentos: "Óxido" = "OXIDO", "ñ" = "N". UTF-8 de entrada.
inline std::string normalizar(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        const bool utf8 = c == 0xC3 && i + 1 < s.size() &&
                          (unsigned char)s[i + 1] >= 0x80 && (unsigned char)s[i + 1] <= 0xBF;
        // Latin-1 suelto (un getenv de Windows da "h\xE1cha", no UTF-8): la
        // misma tabla, porque Latin-1 0xC0..0xFF = UTF-8 C3 80..BF.
        const bool latin1 = !utf8 && c >= 0xC0;
        if (utf8 || latin1) {
            unsigned char d = utf8 ? (unsigned char)s[++i] : (unsigned char)(c - 0x40);
            if (d >= 0xA0) d = (unsigned char)(d - 0x20);          // minuscula -> mayuscula
            char r = 0;
            if (d >= 0x80 && d <= 0x85) r = 'A';
            else if (d == 0x87) r = 'C';
            else if (d >= 0x88 && d <= 0x8B) r = 'E';
            else if (d >= 0x8C && d <= 0x8F) r = 'I';
            else if (d == 0x91) r = 'N';
            else if (d >= 0x92 && d <= 0x96) r = 'O';
            else if (d >= 0x99 && d <= 0x9C) r = 'U';
            if (r) o += r;
        } else if (c >= 'a' && c <= 'z') {
            o += (char)(c - 32);
        } else if (c < 0x80) {
            o += (char)c;
        }
    }
    while (!o.empty() && o.front() == ' ') o.erase(o.begin());
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

// ----------------------------------------------------------------------------
// ⭐ 4. EL HISTORIAL
// ----------------------------------------------------------------------------
// Por RESULTADO: craftear el hilo de ixtle con cualquier hoja marca las cuatro
// recetas del hilo. Uno por mundo, en saves/<mundo>/recetas.txt (una linea
// "hechas id id id"); un fichero aparte, como estadisticas.txt, para no tocar
// el formato de level.dat ni de player.dat.
struct Historial {
    std::vector<uint8_t> hecho;     // por id de bloque
    uint32_t version = 1;           // sube con cada cambio: el libro reordena
    bool sucio = false;             // hay algo que guardar
    std::string mundo;              // de que mundo es lo que hay en memoria

    bool esta(BlockType t) const {
        const size_t i = (size_t)t;
        return i < hecho.size() && hecho[i] != 0;
    }
    // true si es la primera vez.
    bool marcar(BlockType t) {
        if (t == BLOCK_AIR || esta(t)) return false;
        const size_t i = (size_t)t;
        if (i >= hecho.size()) hecho.resize(i + 1, 0);
        hecho[i] = 1;
        ++version;
        sucio = true;
        return true;
    }
    void reiniciar() {
        hecho.clear();
        ++version;
        sucio = false;
    }
    size_t cuantas() const {
        return (size_t)std::count(hecho.begin(), hecho.end(), (uint8_t)1);
    }
    std::string texto() const {
        std::string s = "hechas";
        char b[16];
        for (size_t i = 0; i < hecho.size(); ++i)
            if (hecho[i]) { snprintf(b, sizeof(b), " %u", (unsigned)i); s += b; }
        s += "\n";
        return s;
    }
    void leer(const std::string& s) {
        reiniciar();
        const size_t p = s.find("hechas");
        if (p == std::string::npos) return;
        const char* c = s.c_str() + p + 6;
        while (*c && *c != '\n') {
            while (*c == ' ' || *c == '\t' || *c == '\r') ++c;
            if (*c < '0' || *c > '9') break;
            unsigned long v = 0;
            while (*c >= '0' && *c <= '9') { v = v * 10 + (unsigned long)(*c - '0'); ++c; }
            if (v > 0 && v < 65536) marcar((BlockType)v);
        }
        sucio = false;
    }
};

inline Historial& historial() {
    static Historial h;
    return h;
}

// ----------------------------------------------------------------------------
// LAS ENTRADAS DEL LIBRO
// ----------------------------------------------------------------------------
// Se arman UNA vez (al abrir el libro por primera vez): las variantes, la
// clave de busqueda y el nombre ya partido en renglones. Al dibujar no se
// reserva nada.
constexpr int RENGLONES = 3;

struct Entrada {
    int receta = -1;                    // indice en la tabla del juego
    BlockType resultado = BLOCK_AIR;
    int cantidad = 1;
    bool sinForma = false;
    std::vector<Rejilla> variantes;
    std::string clave;                  // nombre + ingredientes, normalizados
    std::string renglon[RENGLONES];
    int renglones = 0;
};

// Parte `s` en renglones de hasta `ancho` caracteres, por palabras. El ultimo
// renglon que no cabe termina en "..".
inline int partirEnRenglones(const std::string& s, int ancho, std::string* out, int maxRenglones) {
    int n = 0;
    size_t i = 0;
    while (i < s.size() && n < maxRenglones) {
        while (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size()) break;
        size_t fin = i, ultimoCorte = std::string::npos;
        while (fin < s.size() && (int)(fin - i) < ancho) {
            if (s[fin] == ' ') ultimoCorte = fin;
            ++fin;
        }
        if (fin < s.size() && s[fin] != ' ' && ultimoCorte != std::string::npos) fin = ultimoCorte;
        out[n] = s.substr(i, fin - i);
        ++n;
        i = fin;
        if (n == maxRenglones && i < s.size()) {
            while (i < s.size() && s[i] == ' ') ++i;
            if (i < s.size()) {
                std::string& u = out[n - 1];
                if ((int)u.size() + 2 > ancho) u.resize((size_t)(std::max)(0, ancho - 2));
                u += "..";
            }
        }
    }
    return n;
}

// `nombre(t)` -> const char* (NombreItem::nombreDeItem en el juego).
template <class Nombre>
inline void completarEntrada(Entrada& e, Nombre nombre, int anchoRenglon) {
    const char* n = nombre(e.resultado);
    const std::string nom = n ? n : "?";
    e.renglones = partirEnRenglones(nom, anchoRenglon, e.renglon, RENGLONES);
    e.clave = normalizar(nom);
    // Los ingredientes tambien se buscan: "obsidiana" encuentra la daga Y el
    // pedernal afilado de obsidiana. Separados por '|' para no casar a caballo
    // entre dos nombres.
    // De TODAS las variantes: en una entrada agrupada cada foto puede llevar
    // otra hoja u otra madera.
    std::vector<BlockType> vistos;
    for (const Rejilla& v : e.variantes)
        for (BlockType t : v) {
            if (t == BLOCK_AIR || std::find(vistos.begin(), vistos.end(), t) != vistos.end()) continue;
            vistos.push_back(t);
            const char* ni = nombre(t);
            if (ni) { e.clave += '|'; e.clave += normalizar(ni); }
        }
}

// ⭐ UNA ENTRADA POR RESULTADO. La tabla tiene una receta por cada hoja que
// vale para el hilo de ixtle, por cada madera que da palos, por cada tazon
// con agua que hace barro... En el libro eran filas IDENTICAS a la vista (la
// primera foto del banco: cuatro "HILO DE IXTLE" seguidos). Se juntan las del
// mismo resultado y cantidad en una sola, y sus fotos se ALTERNAN: primero el
// orden de siempre con cada ingrediente posible, luego el siguiente orden...
// hasta TOPE_GRUPO fotos (a 1,5 s, 18 s de ciclo como mucho).
constexpr size_t TOPE_GRUPO = 12;
inline void agrupar(std::vector<Entrada>& e, size_t tope = TOPE_GRUPO) {
    std::vector<Entrada> out;
    out.reserve(e.size());
    std::vector<char> usada(e.size(), 0);
    for (size_t i = 0; i < e.size(); ++i) {
        if (usada[i]) continue;
        std::vector<size_t> miembros;
        for (size_t j = i; j < e.size(); ++j)
            if (!usada[j] && e[j].resultado == e[i].resultado && e[j].cantidad == e[i].cantidad) {
                miembros.push_back(j);
                usada[j] = 1;
            }
        Entrada g = std::move(e[i]);
        if (miembros.size() > 1) {
            std::vector<Rejilla> v;
            size_t ronda = 0;
            bool queda = true;
            while (queda && v.size() < tope) {
                queda = false;
                for (size_t m : miembros) {
                    const std::vector<Rejilla>& src = (m == i) ? g.variantes : e[m].variantes;
                    if (ronda < src.size()) {
                        queda = true;
                        if (v.size() < tope) anadirSinRepetir(v, src[ronda]);
                    }
                }
                ++ronda;
            }
            g.variantes = std::move(v);
        }
        out.push_back(std::move(g));
    }
    e = std::move(out);
}

// Las que se ven, en orden: primero las ya crafteadas, luego las demas, cada
// grupo en el orden de la tabla. `out` se reutiliza (clear no libera).
// Busca primero por el NOMBRE del resultado; los ingredientes van detras.
inline void filtrar(const std::vector<Entrada>& todas, const Historial& h, const std::string& buscaNorm,
                    std::vector<int>& out) {
    out.clear();
    for (int pasada = 0; pasada < 4; ++pasada) {
        const bool hechas = pasada % 2 == 0;
        const bool porNombre = pasada < 2;
        for (size_t i = 0; i < todas.size(); ++i) {
            const Entrada& e = todas[i];
            if (h.esta(e.resultado) != hechas) continue;
            if (buscaNorm.empty()) {
                if (!porNombre) continue;
            } else {
                const size_t donde = e.clave.find(buscaNorm);
                if (donde == std::string::npos) continue;
                const size_t finNombre = e.clave.find('|');
                const bool enNombre = finNombre == std::string::npos || donde < finNombre;
                if (enNombre != porNombre) continue;
            }
            out.push_back((int)i);
        }
    }
    // El orden de pasadas pone: hechas por nombre, no hechas por nombre,
    // hechas por ingrediente, no hechas por ingrediente. Sin busqueda solo
    // cuentan las dos primeras.
}

// ----------------------------------------------------------------------------
// ⭐ 5. RELLENAR LA REJILLA
// ----------------------------------------------------------------------------
// Clic en una receta: si la rejilla esta VACIA y el inventario tiene una
// unidad de cada ingrediente, se pone la variante que se esta viendo. Una
// herramienta (el martillo) viaja entera, con su desgaste. Lo infinito del
// creativo no se gasta. Devuelve false sin tocar nada si falta algo.
inline bool rellenarRejilla(std::vector<InventorySlot>& inv, int total, InventorySlot rejilla[9],
                            const Rejilla& r) {
    for (int i = 0; i < 9; ++i) if (!rejilla[i].isEmpty()) return false;
    const int n = (std::min)(total, (int)inv.size());
    // ¿Hay de todo? Por tipo, cuantas casillas lo piden y cuantas unidades hay.
    for (int i = 0; i < 9; ++i) {
        const BlockType t = r[(size_t)i];
        if (t == BLOCK_AIR) continue;
        int pide = 0;
        for (int j = 0; j < 9; ++j) pide += r[(size_t)j] == t ? 1 : 0;
        long long hay = 0;
        for (int k = 0; k < n; ++k)
            if (!inv[(size_t)k].isEmpty() && inv[(size_t)k].blockType == t)
                hay += isInfiniteStack(inv[(size_t)k].count) ? 1000 : inv[(size_t)k].count;
        if (hay < pide) return false;
    }
    for (int i = 0; i < 9; ++i) {
        const BlockType t = r[(size_t)i];
        if (t == BLOCK_AIR) continue;
        // Desde el final: la barra (las primeras casillas) se toca lo ultimo.
        for (int k = n - 1; k >= 0; --k) {
            InventorySlot& s = inv[(size_t)k];
            if (s.isEmpty() || s.blockType != t) continue;
            rejilla[i].blockType = t;
            rejilla[i].count = 1;
            rejilla[i].vidaMedios = s.vidaMedios;
            if (isInfiniteStack(s.count)) {
                // nada que gastar
            } else if (s.count == 1) {
                s.vaciar();
            } else {
                --s.count;
            }
            break;
        }
    }
    return true;
}

} // namespace LibroRecetas
