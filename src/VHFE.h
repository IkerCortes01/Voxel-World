// ============================================================================
// VHFE — VOXEL HYDRAULIC FLUID ENGINE
// ============================================================================
// PEDIDO: "elimina que el agua sea un bloque [...] un liquido continuo,
// dinamico, realista, interactivo y extremadamente optimizado [...] No quiero
// una imitacion del agua tradicional de Minecraft."
//
// QUE CAMBIA RESPECTO AL AGUA DE ANTES (AguaFlujo.h, las reglas de Minecraft)
//
//   ANTES                                  AHORA
//   8 niveles por celda                    256: el nivel es continuo
//   una FUENTE crea agua sin fin           el volumen SE CONSERVA: lo que sale
//                                          de un sitio es lo que llega a otro
//   el agua llega a 7 bloques y se acaba   corre hasta nivelarse
//   no sabe de presion                     carga hidraulica: vasos comunicantes,
//                                          una presa rota vacia el embalse
//   cubos                                  superficie continua (el mesher
//                                          interpola la altura en las esquinas)
//
// COMO ESTA HECHO
//
//   * EL AGUA DORMIDA no ocupa nada aqui. Vive comprimida en la paleta de su
//     chunk (Compuesto::Agua, con el volumen en el estado), se guarda y se
//     descarga con el: un oceano quieto cuesta CERO simulacion y CERO memoria
//     de este motor. Es el "nivel 0" del pedido.
//   * EL AGUA DESPIERTA es la unica que tiene datos propios: REGIONES dispersas
//     de 16 x 16 x 16 (Region), sacadas de un pool y devueltas a el cuando se
//     duermen, en estructura de arrays (flujo en X y en Z, cuenta de quietud) y
//     con un bitset de ocupacion. Una cola de celdas activas; nada de recorrer
//     el mundo.
//   * SE DESPIERTA POR EVENTOS (despertar): romper o poner un bloque, agua que
//     llega o se va. Se duerme sola cuando deja de moverse.
//   * EL PASO es conservativo: cada movimiento quita N de una celda y pone N en
//     otra, en enteros. No hay redondeo que cree ni destruya agua.
//       A. gravedad: baja lo que quepa debajo;
//       B. flujo lateral con CANTIDAD DE MOVIMIENTO: cada cara entre dos celdas
//          guarda su caudal; la diferencia de altura (presion) lo acelera y la
//          viscosidad lo frena. El agua tiene inercia y hace olas;
//       C. presion: si no pudo moverse, busca por el agua conectada un punto
//          con menos carga (altura * 256 + volumen) y manda alli. Eso sube el
//          agua por el otro brazo de un tubo en U.
//     Una lamina muy fina sobre suelo llano no se extiende (tension
//     superficial): un charco se queda charco.
//   * LOS MANANTIALES (el cauce de los rios y la orilla del mar, que marca el
//     generador) son frontera fija: ni dan ni reciben. Asi un rio no se vacia
//     cuesta abajo ni inunda la ladera.
//
// Sin mundo ni OpenGL: el mundo se le pasa como un objeto con cinco funciones
// (ver `paso`), asi que las pruebas ejecutan ESTE codigo sobre una rejilla.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace VHFE {

constexpr int LLENO = 256;              // una celda llena
constexpr int LADO = 16;                // la region: 16 x 16 x 16 celdas
constexpr int CELDAS = LADO * LADO * LADO;

// ---------------------------------------------------------------------------
// LOS LIQUIDOS
// ---------------------------------------------------------------------------
// La arquitectura admite otros; de momento solo se simula el agua. Los numeros
// son del liquido real a temperatura ambiente (o a la suya, en los fundidos).
struct Liquido {
    const char* nombre;
    float densidad;          // kg/m3
    float viscosidad;        // mPa*s (el agua, 1)
    float temperatura;       // grados C a la que se maneja
    float transparencia;     // 0 opaco .. 1 cristalino
    uint8_t r, g, b;
    float fluidez;           // 0..1: la parte del desnivel que reparte en cada paso
    float pelicula;          // el volumen (de 256) que se queda sin extenderse
    float conductividad;     // W/(m*K)
    float solidifica;        // grados C a los que se hace solido
    bool simulado;
};
enum : int { AGUA_DULCE = 0, AGUA_SALADA, AGUA_TURBIA, LAVA, PETROLEO, BARRO, METAL_FUNDIDO, ACEITE, RESINA, N_LIQUIDOS };
inline const Liquido& liquido(int i) {
    static const Liquido L[N_LIQUIDOS] = {
        { "AGUA DULCE",    1000.0f,     1.0f,   20.0f, 0.85f,  50, 130, 210, 0.80f, 40.0f, 0.60f,    0.0f, true  },
        { "AGUA SALADA",   1025.0f,     1.1f,   20.0f, 0.80f,  40, 115, 190, 0.80f, 12.0f, 0.60f,   -2.0f, false },
        { "AGUA TURBIA",   1050.0f,     1.3f,   20.0f, 0.35f, 120, 105,  70, 0.75f, 14.0f, 0.60f,    0.0f, false },
        { "LAVA",          2600.0f, 100000.0f, 1100.0f, 0.00f, 230,  90,  20, 0.10f, 40.0f, 1.50f,  700.0f, false },
        { "PETROLEO",       870.0f,    10.0f,   20.0f, 0.05f,  25,  20,  15, 0.45f, 20.0f, 0.13f,  -30.0f, false },
        { "BARRO",         1700.0f,  5000.0f,   20.0f, 0.00f, 110,  80,  50, 0.15f, 48.0f, 1.00f,    0.0f, false },
        { "METAL FUNDIDO", 7000.0f,     6.0f, 1500.0f, 0.00f, 255, 170,  60, 0.60f, 24.0f, 30.0f, 1400.0f, false },
        { "ACEITE",         920.0f,    80.0f,   20.0f, 0.60f, 210, 180,  60, 0.30f, 20.0f, 0.17f,  -10.0f, false },
        { "RESINA",        1070.0f, 10000.0f,   20.0f, 0.55f, 200, 140,  50, 0.08f, 56.0f, 0.20f,   60.0f, false },
    };
    return L[i < 0 ? 0 : (i >= N_LIQUIDOS ? 0 : i)];
}

// ---------------------------------------------------------------------------
// LAS REGIONES ACTIVAS
// ---------------------------------------------------------------------------
struct Region {
    uint64_t clave = 0;
    uint64_t activa[CELDAS / 64];       // bitset: la celda esta despierta (y en la cola)
    int8_t flujoX[CELDAS];              // el caudal por la cara +X de cada celda (con signo)
    int8_t flujoZ[CELDAS];              // y por la cara +Z
    uint8_t quieta[CELDAS];             // pasos seguidos sin moverse
    int nActivas = 0;
    bool usada = false;
};
struct Celda { int x, y, z; };

struct Estadisticas {
    long long pasos = 0;                // celdas procesadas desde el principio
    long long movido = 0;               // volumen movido (de 256 por celda)
    long long dormidas = 0;             // celdas que se han dormido
    long long busquedas = 0;            // busquedas de presion
    long long emitido = 0;              // volumen que han dado los manantiales
    long long perdidoAlDesplazar = 0;   // lo que no cupo al poner un bloque en el agua
    long long infiltrado = 0;           // lo que se ha bebido la playa (ver `sitioCaida`)
};

class Motor {
public:
    Estadisticas est;
    int liquidoActual = AGUA_DULCE;

    int celdasActivas() const { return (int)(cola.size() + (ahora.size() - olaPos)); }
    // ¿Hay una ola (un paso repartido en tandas, ver `tanda`) a medias?
    bool olaEnCurso() const { return olaPos < ahora.size(); }
    uint32_t olasDadas() const { return tic; }   // las olas terminadas desde el principio (para el banco)
    int regionesActivas() const { return (int)indice.size(); }
    int regionesReservadas() const { return (int)pool.size(); }
    size_t memoria() const {
        return pool.capacity() * sizeof(Region) + cola.capacity() * sizeof(Celda) * 2 + indice.size() * 32;
    }

    // Despertar una celda (un evento: se rompio algo al lado, llego agua...).
    void despertar(int x, int y, int z) {
        if (y < 0) return;
        Region& r = region(x, y, z);
        const int i = indiceLocal(x, y, z);
        const uint64_t bit = 1ull << (i & 63);
        if (r.activa[i >> 6] & bit) return;
        r.activa[i >> 6] |= bit;
        ++r.nActivas;
        cola.push_back({ x, y, z });
    }
    // ¿Esta despierta (en la cola) esa celda? (Para el censo del banco y las pruebas.)
    bool despierta(int x, int y, int z) const {
        if (y < 0) return false;
        const auto it = indice.find(claveDe(x, y, z));
        if (it == indice.end()) return false;
        const int i = indiceLocal(x, y, z);
        return (pool[(size_t)it->second].activa[i >> 6] >> (i & 63)) & 1ull;
    }
    // ⭐ EL AGUA QUE ESPERA EN LA FRONTERA DE LO CARGADO (2026-12-17). PEDIDO: "arregla
    // que las cascadas no se actualizan de verdad". MEDIDO (censo del banco 'C'): 648
    // celdas de agua dormidas en el borde de un chunk frente a aire del vecino. El motor
    // no cruza a un chunk sin cargar (`cargado`): el agua que llegaba alli se paraba,
    // se dormia, y cuando el vecino llegaba nadie la despertaba. Ahora la celda que se
    // queda sin poder pasar se apunta aqui y el chunk que llega la despierta
    // (despertarFrontera, desde World). Solo la que el motor movio: el agua del
    // generador sigue perezosa (despertarla toda al cargar llevo el motor a 41.000
    // celdas activas y el juego de 110 a 30 FPS: ver World::despertarAguaSinSuelo).
    void despertarFrontera(int x0, int z0, int lado) {
        size_t k = 0;
        for (size_t j = 0; j < esperan.size(); ++j) {
            const Celda c = esperan[j];
            if (c.x >= x0 - 1 && c.x <= x0 + lado && c.z >= z0 - 1 && c.z <= z0 + lado) despertar(c.x, c.y, c.z);
            else esperan[k++] = c;
        }
        esperan.resize(k);
    }
    size_t esperanEnFrontera() const { return esperan.size(); }
    // Ella y las seis de alrededor.
    void despertarZona(int x, int y, int z) {
        despertar(x, y, z);
        despertar(x + 1, y, z); despertar(x - 1, y, z);
        despertar(x, y + 1, z); despertar(x, y - 1, z);
        despertar(x, y, z + 1); despertar(x, y, z - 1);
    }
    // Olvidarlo todo (al cambiar de mundo).
    void vaciar() {
        cola.clear(); ahora.clear(); olaPos = 0; indice.clear(); libres.clear(); esperan.clear();
        ultimoPuesto = -1;
        for (size_t i = 0; i < pool.size(); ++i) { pool[i].usada = false; libres.push_back((int)i); }
    }
    // Hacia donde corre el agua aqui (para empujar al que nada); 0 si duerme.
    void flujoEn(int x, int y, int z, float& fx, float& fz) const {
        fx = fz = 0.0f;
        const auto it = indice.find(claveDe(x, y, z));
        if (it == indice.end()) return;
        const Region& r = pool[(size_t)it->second];
        const int i = indiceLocal(x, y, z);
        // El caudal de sus caras +X y +Z, en celdas de agua por paso.
        fx = (float)r.flujoX[i] / (float)LLENO;
        fz = (float)r.flujoZ[i] / (float)LLENO;
    }

    // -----------------------------------------------------------------------
    // UN PASO
    // -----------------------------------------------------------------------
    // Procesa, como mucho, `maximo` de las celdas que estaban despiertas al
    // empezar; las que se despierten ahora esperan al siguiente. `M` es el
    // mundo:
    //     int  volumen(x, y, z)    0..256; 0 si no hay agua
    //     bool pasa(x, y, z)       ¿cabe agua? (aire o agua; no un solido)
    //     bool manantial(x, y, z)  agua de nivel fijo (rio, orilla)
    //     void poner(x, y, z, v)   dejar ese volumen (0 = aire)
    //     bool cargado(x, z)       ¿esta cargada esa columna?
    // Devuelve cuantas ha procesado.
    template <class M>
    int paso(M& m, int maximo) {
        ahora.clear();
        ahora.swap(cola);
        int hechas = 0;
        const size_t n = ahora.size();
        size_t k = 0;
        for (; k < n && hechas < maximo; ++k) {
            const Celda c = ahora[k];
            dormirBit(c.x, c.y, c.z);
            if (!m.cargado(c.x, c.z)) continue;         // se quedo fuera: esperara dormida
            if (celda(m, c.x, c.y, c.z)) ++hechas;      // (las de aire no cuentan)
        }
        // Lo que no dio tiempo sigue despierto, por delante de lo nuevo.
        if (k < n) {
            const size_t nuevas = cola.size();
            cola.insert(cola.end(), ahora.begin() + (long long)k, ahora.end());
            if (nuevas > 0) std::rotate(cola.begin(), cola.begin() + (long long)nuevas, cola.end());
        }
        est.pasos += hechas;
        ++tic;
        ahora.clear();
        olaPos = 0;
        liberarVacias();
        return hechas;
    }

    // -----------------------------------------------------------------------
    // ⭐ UN PASO EN TANDAS: EL AGUA AL RITMO DE MINECRAFT (2026-12-13)
    // -----------------------------------------------------------------------
    // PEDIDO: "debe ser a la velocidad que va por ejemplo el codigo de agua de
    // minecraft". En Minecraft el agua avanza UN bloque cada 5 ticks (0,25 s):
    // 4 bloques por segundo, de lado y al caer. Aqui un paso mueve el frente
    // una celda, asi que el juego da un paso cada 0,25 s. Pero un paso de una
    // inundacion son miles de celdas: si se hiciera de golpe cada 0,25 s
    // seria un tiron. `tanda` hace el MISMO paso (la misma ola de celdas, las
    // que estaban despiertas al empezarlo) en trozos de `maximo`, repartidos en
    // los fotogramas que haga falta; las que se despiertan mientras esperan a
    // la ola siguiente. Asi el frente va a 4 bloques por segundo por mucho que
    // se trocee, y el coste por fotograma tiene tope.
    // Devuelve las celdas procesadas; `acabada` dice si la ola termino.
    template <class M>
    int tanda(M& m, int maximo, bool& acabada) {
        if (olaPos >= ahora.size()) {               // empieza una ola nueva
            ahora.clear();
            ahora.swap(cola);
            olaPos = 0;
        }
        int hechas = 0;
        const size_t n = ahora.size();
        while (olaPos < n && hechas < maximo) {
            const Celda c = ahora[olaPos++];
            dormirBit(c.x, c.y, c.z);
            if (!m.cargado(c.x, c.z)) continue;
            if (celda(m, c.x, c.y, c.z)) ++hechas;
        }
        est.pasos += hechas;
        acabada = olaPos >= n;
        if (acabada) {
            ahora.clear();
            olaPos = 0;
            ++tic;
            liberarVacias();
        }
        return hechas;
    }

    // -----------------------------------------------------------------------
    // PONER UN BLOQUE DONDE HABIA AGUA
    // -----------------------------------------------------------------------
    // El agua no desaparece: se reparte por los huecos de alrededor (arriba y a
    // los lados primero). Devuelve lo que no cupo en ningun sitio.
    template <class M>
    int desplazar(M& m, int x, int y, int z, int volumen) {
        Celda vistas[96];
        int nv = 0, cab = 0;
        static const int D[6][3] = { {0,1,0}, {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}, {0,-1,0} };
        auto vista = [&](int ax, int ay, int az) {
            for (int i = 0; i < nv; ++i) if (vistas[i].x == ax && vistas[i].y == ay && vistas[i].z == az) return true;
            return false;
        };
        vistas[nv++] = { x, y, z };
        while (cab < nv && volumen > 0) {
            const Celda c = vistas[cab++];
            for (int d = 0; d < 6 && volumen > 0; ++d) {
                const int ax = c.x + D[d][0], ay = c.y + D[d][1], az = c.z + D[d][2];
                if (ay < 0 || !m.cargado(ax, az) || !m.pasa(ax, ay, az) || vista(ax, ay, az)) continue;
                if (nv < 96) vistas[nv++] = { ax, ay, az };
                if (m.manantial(ax, ay, az)) continue;
                const int va = m.volumen(ax, ay, az);
                const int cabe = sitio(m, ax, ay, az, va);
                const int t = volumen < cabe ? volumen : cabe;
                if (t <= 0) continue;
                m.poner(ax, ay, az, va + t);
                volumen -= t;
                despertarZona(ax, ay, az);
            }
        }
        est.perdidoAlDesplazar += volumen;
        return volumen;
    }

private:
    std::unordered_map<uint64_t, int> indice;       // clave de region -> puesto en el pool
    std::vector<Region> pool;
    std::vector<int> libres;
    std::vector<Celda> cola, ahora;
    std::vector<uint64_t> porLiberar;
    uint32_t tic = 0;
    size_t olaPos = 0;                  // por donde va la ola en curso (ver `tanda`)
    uint64_t ultimaClave = 0;           // la ultima region pedida (ahorra la busqueda)
    int ultimoPuesto = -1;

    static uint64_t claveDe(int x, int y, int z) {
        const uint64_t cx = (uint64_t)(uint32_t)((x >> 4) + (1 << 20)) & 0x1FFFFFu;
        const uint64_t cz = (uint64_t)(uint32_t)((z >> 4) + (1 << 20)) & 0x1FFFFFu;
        const uint64_t cy = (uint64_t)(uint32_t)(y >> 4) & 0xFFFFu;
        return (cx << 37) | (cz << 16) | cy;
    }
    static int indiceLocal(int x, int y, int z) { return ((x & 15) << 8) | ((y & 15) << 4) | (z & 15); }
    Region& region(int x, int y, int z) {
        const uint64_t clave = claveDe(x, y, z);
        // Casi siempre se pide la misma region que la vez anterior.
        if (ultimoPuesto >= 0 && clave == ultimaClave) return pool[(size_t)ultimoPuesto];
        const auto it = indice.find(clave);
        if (it != indice.end()) { ultimaClave = clave; ultimoPuesto = it->second; return pool[(size_t)it->second]; }
        int i;
        if (!libres.empty()) { i = libres.back(); libres.pop_back(); }
        else { i = (int)pool.size(); pool.emplace_back(); }
        Region& r = pool[(size_t)i];
        std::memset(r.activa, 0, sizeof(r.activa));
        std::memset(r.flujoX, 0, sizeof(r.flujoX));
        std::memset(r.flujoZ, 0, sizeof(r.flujoZ));
        std::memset(r.quieta, 0, sizeof(r.quieta));
        r.nActivas = 0;
        r.clave = clave;
        r.usada = true;
        indice.emplace(clave, i);
        ultimaClave = clave;
        ultimoPuesto = i;
        return r;
    }
    void dormirBit(int x, int y, int z) {
        // (Casi siempre es la region de la celda anterior: sin buscarla.)
        const uint64_t clave = claveDe(x, y, z);
        int puesto;
        if (ultimoPuesto >= 0 && clave == ultimaClave) puesto = ultimoPuesto;
        else {
            const auto it = indice.find(clave);
            if (it == indice.end()) return;
            puesto = it->second;
            ultimaClave = clave;
            ultimoPuesto = puesto;
        }
        Region& r = pool[(size_t)puesto];
        const int i = indiceLocal(x, y, z);
        const uint64_t bit = 1ull << (i & 63);
        if (!(r.activa[i >> 6] & bit)) return;
        r.activa[i >> 6] &= ~bit;
        --r.nActivas;
    }
    std::vector<Celda> esperan;        // agua parada frente a un chunk sin cargar (despertarFrontera)
    static constexpr size_t MAX_ESPERAN = 1u << 16;
    // Las regiones sin ninguna celda despierta vuelven al pool.
    void liberarVacias() {
        if ((tic & 15u) != 0u && !cola.empty()) return;
        porLiberar.clear();
        ultimoPuesto = -1;
        for (const auto& par : indice) if (pool[(size_t)par.second].nActivas <= 0) porLiberar.push_back(par.first);
        for (uint64_t clave : porLiberar) {
            const auto it = indice.find(clave);
            pool[(size_t)it->second].usada = false;
            libres.push_back(it->second);
            indice.erase(it);
        }
        // ⭐ CON TODA EL AGUA DORMIDA, EL MOTOR NO GUARDA NADA. PEDIDO: "[que] no
        // gaste memoria ni RAM". Las regiones (13 KB cada una) se quedaban
        // reservadas para la proxima vez: tras una inundacion grande eran
        // megas parados. Ahora, cuando no queda ninguna celda despierta, se
        // devuelve todo; la proxima agua que se mueva vuelve a pedir lo suyo.
        if (indice.empty() && cola.empty() && (!pool.empty() || cola.capacity() > 0)) {
            std::vector<Region>().swap(pool);
            std::vector<int>().swap(libres);
            std::vector<Celda>().swap(cola);
            std::vector<Celda>().swap(ahora);
            std::vector<uint64_t>().swap(porLiberar);
            ultimoPuesto = -1;
        }
    }

    // ⭐ LO QUE CABE EN UNA CELDA. PEDIDO: "que haya una barrera invisible solo
    // de codigo, no afecta a nada mas, que solo permite una sola capa de agua
    // del minimo nivel a la altura y nivel de la arena, grava de la superficie".
    // El mundo puede decir (es opcional) cuanta agua admite una celda:
    //     int capacidad(x, y, z)   0..256
    // Si no lo dice, cabe una celda llena. Es un tope de ENTRADA: no quita el
    // agua que ya hubiera, solo impide que entre mas.
    template <class M>
    static auto capacidadDe(M& m, int x, int y, int z, int) -> decltype(m.capacidad(x, y, z)) { return m.capacidad(x, y, z); }
    template <class M>
    static int capacidadDe(M&, int, int, int, long) { return LLENO; }
    template <class M>
    static int sitio(M& m, int x, int y, int z, int v) {
        const int s = capacidadDe(m, x, y, z, 0) - v;
        return s > 0 ? s : 0;
    }
    // ⭐ CAER NO ES SUBIR POR LOS LADOS (2026-12-17). PEDIDO: "si un bloque detecta
    // minimo un espacio de aire, lo rellenara de todas las maneras fisicas posibles,
    // cayendo y creando cascadas". MEDIDO (escena 'C' del banco, estacion B): la
    // barrera de la playa daba capacidad 0 a TODO el aire hasta 6 bloques por encima
    // de arena o grava, y la gravedad la respetaba: una cascada que caia sobre una
    // playa se quedaba COLGADA en el aire a 6 bloques del suelo, y el agua al borde
    // de un acantilado sobre arena no podia ni asomarse. Ahora el mundo da 0 solo a
    // la celda de encima de la lamina (la que haria "subir" el agua por la playa) y
    // ese 0 significa DE PASO: por los lados no entra nada (la barrera sigue igual
    // para el agua que rebosa de una pila), pero desde arriba el agua cae a traves.
    // Lo que llega cayendo y no cabe en la lamina se lo bebe la arena (ver
    // EMPAPA, en `celda`): sobre una playa no se forma un estanque, como antes,
    // pero tampoco queda agua flotando.
    template <class M>
    static int sitioCaida(M& m, int x, int y, int z, int v) {
        const int c = capacidadDe(m, x, y, z, 0);
        const int s = (c == 0 ? LLENO : c) - v;
        return s > 0 ? s : 0;
    }
    static constexpr int EMPAPA = LLENO / 4;     // lo que la arena se bebe por paso (de una celda de paso)

    // ⭐ EL APOYO: SOBRE AGUA CASI LLENA YA SE ESTA APOYADO (2026-12-15). PEDIDO:
    // "correguir que cuando cae de gran altura, toma esta figura, y no debe ser
    // asi" (la captura: el agua de un pozo hondo, en ESCALERA). MEDIDO (prueba
    // "la caida alta" de tests/test_vhfe.cpp, el mismo motor): con el apoyo solo
    // sobre agua LLENA (256), al pie del chorro el estanque crecia en escalones.
    // La capa de arriba no podia extenderse hasta que la de debajo estuviera
    // llena del todo, y la de debajo nunca lo estaba (reparte lo que le llega
    // hacia los lados): el agua se apilaba 4,6 capas de media sobre el resto del
    // estanque, en una escalera pegada a la pared. Con 7/8 lo que falta abajo lo
    // rellena la gravedad en el mismo paso (va antes que el reparto lateral) y la
    // capa corre: 2,8 capas de media (3,3 con un chorro el doble de grande,
    // antes 6,1), y por encima del estanque ya no queda agua fuera del chorro.
    // (Pedir ademas que el de debajo este apoyado a su vez lo empeoraba: 5,0.)
    static constexpr int CASI_LLENA = LLENO - LLENO / 8;
    // (Una lamina, en cambio, solo se queda quieta sobre agua LLENA del todo: si
    // debajo de la vecina falta algo, se vierte ahi. Sin esto, gotas de 5 a 10 se
    // quedaban dormidas encima de un recipiente con huecos de 3 debajo: MEDIDO en
    // "VHFE 1", desnivel 0,055 en vez de 0,027; con esto 0,031.)
    template <class M>
    static bool sobreLleno(M& m, int x, int y, int z) {
        return y <= 0 || !m.pasa(x, y - 1, z) || m.manantial(x, y - 1, z) || m.volumen(x, y - 1, z) >= LLENO;
    }
    template <class M>
    static bool apoyada(M& m, int x, int y, int z) {
        if (y <= 0) return true;
        if (!m.pasa(x, y - 1, z)) return true;
        if (m.manantial(x, y - 1, z)) return true;
        return m.volumen(x, y - 1, z) >= CASI_LLENA;
    }

    // El caudal que cruza una cara. Cada celda guarda el de sus caras +X y +Z
    // (flujoX, flujoZ); la -X de una celda es la +X de su vecina.
    int caudal(int x, int y, int z, int eje) {
        const Region& r = region(x, y, z);
        const int i = indiceLocal(x, y, z);
        return eje == 0 ? r.flujoX[i] : r.flujoZ[i];
    }
    void ponCaudal(int x, int y, int z, int eje, int f) {
        Region& r = region(x, y, z);
        const int i = indiceLocal(x, y, z);
        (eje == 0 ? r.flujoX[i] : r.flujoZ[i]) = (int8_t)(f > 120 ? 120 : (f < -120 ? -120 : f));
    }

    // Devuelve true si la celda tenia agua (las de aire no gastan presupuesto).
    template <class M>
    bool celda(M& m, int x, int y, int z) {
        int v = m.volumen(x, y, z);
        if (v <= 0 || !m.pasa(x, y, z)) return false;
        const Liquido& L = liquido(liquidoActual);
        static const int LAT[4][2] = { {1, 0}, {0, 1}, {-1, 0}, {0, -1} };
        const int i = indiceLocal(x, y, z);
        int quieta;
        { const Region& r0 = region(x, y, z); quieta = r0.quieta[i]; }

        // ---- un manantial: frontera fija ----
        // ⚠️ NI DA NI RECIBE. Antes daba agua (sin gastarse) hacia abajo y a los
        // lados, y un rio en ladera o la orilla de un lago alto vertian sin fin:
        // una pared de agua bajando por el monte. El agua que pone el generador
        // en rios y orillas se queda como esta; lo que se simula es lo demas.
        if (m.manantial(x, y, z)) return true;

        bool cambio = false;
        const int antes = v;

        // ---- A. gravedad ----
        if (y > 0 && m.pasa(x, y - 1, z) && !m.manantial(x, y - 1, z)) {
            const int vb = m.volumen(x, y - 1, z);
            const int cabe = sitioCaida(m, x, y - 1, z, vb);
            const int t = v < cabe ? v : cabe;
            if (t > 0) {
                m.poner(x, y - 1, z, vb + t);
                v -= t;
                est.movido += t;
                cambio = true;
                despertarZona(x, y - 1, z);
            }
        }
        // ---- A2. la playa se bebe lo que cae en una celda de paso (ver sitioCaida) ----
        if (v > 0 && capacidadDe(m, x, y, z, 0) == 0) {
            const int t = v < EMPAPA ? v : EMPAPA;
            v -= t;
            est.infiltrado += t;
            cambio = true;
        }

        // ---- B. el flujo lateral, CON CANTIDAD DE MOVIMIENTO ----
        // PEDIDO: "lo mas parecido a un simulador de agua realista que sigue
        // las leyes de Newton".
        //
        // Cada cara entre dos celdas es un tubo con su caudal. La diferencia de
        // altura a los dos lados es la fuerza (presion) que lo ACELERA; la
        // viscosidad lo frena; y lo que pasa por el es lo que cambia de celda.
        // Como el caudal se recuerda, el agua tiene inercia: sigue corriendo
        // cuando ya se ha igualado, se pasa, vuelve... y hace olas que se
        // amortiguan solas. Es el modelo de aguas someras por columnas.
        const bool apoyo = v > 0 && apoyada(m, x, y, z);
        // ⭐ LA PROFUNDIDAD: ¿HACIA DONDE ESTA LA CAIDA MAS CERCANA? (2026-12-13)
        // PEDIDO: "analizara [...] la profundidad, analiza a cuantos bloques o
        // desniveles esta para crear una cascada o una corriente en -Y". Como
        // en Minecraft, el agua apoyada de la superficie mira hasta ALCANCE_CAIDA
        // celdas en cada direccion buscando un hueco por donde caer, y corre
        // hacia el mas cercano: hace corriente hacia el borde y, al llegar, la
        // cascada. Hacia ahi, ni la tension superficial la para (una lamina
        // sigue hasta el labio y cae). Solo la superficie: en el fondo de un
        // lago no hay nada que buscar y es donde estan casi todas las celdas.
        int distCaida[4] = { 99, 99, 99, 99 };
        int caidaMin = 99;
        if (apoyo && m.volumen(x, y + 1, z) <= 0) caidaMin = buscarCaidas(m, x, y, z, distCaida);
        const int giro = (int)((uint32_t)(x * 7 + z * 13 + y * 3) + tic) & 3;
        for (int q = 0; q < 4; ++q) {
            const int d = (q + giro) & 3;
            const int ax = x + LAT[d][0], az = z + LAT[d][1];
            const int eje = LAT[d][0] != 0 ? 0 : 1;
            const bool positiva = LAT[d][0] > 0 || LAT[d][1] > 0;
            // La cara vive en la celda de coordenada menor.
            const int gx = positiva ? x : ax, gz = positiva ? z : az;
            const int signo = positiva ? 1 : -1;
            if (v > 0 && !m.cargado(ax, az) && esperan.size() < MAX_ESPERAN &&
                (esperan.empty() || esperan.back().x != x || esperan.back().y != y || esperan.back().z != z))
                esperan.push_back({ x, y, z });
            if (!m.cargado(ax, az) || !m.pasa(ax, y, az) || m.manantial(ax, y, az)) {
                if (m.cargado(gx, gz)) ponCaudal(gx, y, gz, eje, 0);
                continue;
            }
            const int va = m.volumen(ax, y, az);
            const bool apoyoA = apoyada(m, ax, y, az);
            int f = signo * caudal(gx, y, gz, eje);          // de esta celda a la vecina
            const bool parada = f == 0;                      // esta cara no llevaba caudal
            f = (int)((float)f * (0.40f + 0.20f * L.fluidez));                // la viscosidad frena lo que ya corria
            const int dif = v - va;
            if (!apoyo && !(va > 0 && apoyoA)) {
                f = 0;                                        // las dos en el aire: caen, no se empujan
            } else if (apoyo && !apoyoA) {
                f += (v > 8 ? v / 2 : v);                     // el labio de una cascada: se vierte
            } else if (!apoyo) {
                f = f < 0 ? f : 0;                            // esta cae: solo puede recibir
            } else {
                // La presion acelera el caudal. Con un desnivel pequeno empuja
                // lo minimo (1), para que la superficie acabe plana del todo.
                // 2026-12-06, PEDIDO: "que se expanda [...] instantaneo pero fluido y muy
                // veloz": la presion acelera un tercio del desnivel por paso (antes un cuarto).
                int a = dif / 3;
                if (a == 0 && (dif >= 2 || dif <= -2)) a = dif > 0 ? 1 : -1;
                f += a;
            }
            // Hacia la caida mas cercana: corriente cuesta abajo (mas cuanto mas cerca).
            const bool haciaCaida = caidaMin < 99 && distCaida[d] == caidaMin && apoyo && apoyoA && v > 0;
            if (haciaCaida && f >= 0) {
                const int empuje = v / (2 + 2 * caidaMin);
                f += empuje > 1 ? empuje : 1;
            }
            // (El labio de una cascada nunca esta "en calma": la ultima gota tambien cae.)
            const bool labio = apoyo && !apoyoA;
            if (!haciaCaida && !labio && dif < 2 && dif > -2 && f <= 1 && f >= -1) f = 0;  // en calma
            // HISTERESIS: una cara parada no arranca por un desnivel minimo (menos de
            // 5/256, milimetros). Sin esto dos celdas casi iguales se pasaban una
            // gota la una a la otra sin fin: el agua no se dormia nunca y el chunk
            // se remallaba una y otra vez (se veia parpadear la superficie).
            if (!haciaCaida && parada && apoyo && apoyoA && dif < 5 && dif > -5) f = 0;
            if (!haciaCaida && f > 0 && va == 0 && v <= (int)L.pelicula && apoyoA && sobreLleno(m, ax, y, az)) f = 0;    // una lamina no se extiende
            if (f < 0 && v == 0 && va <= (int)L.pelicula) f = 0;
            if (f < 0 && !apoyoA) f = 0;
            if (f > 0) {
                if (f > v) f = v;
                const int cabe = sitio(m, ax, y, az, va);
                if (f > cabe) f = cabe;
            } else if (f < 0) {
                if (-f > va) f = -va;
                const int cabe = sitio(m, x, y, z, v);
                if (-f > cabe) f = -cabe;
            }
            if (f > 120) f = 120;
            if (f < -120) f = -120;
            ponCaudal(gx, y, gz, eje, signo * f);
            if (f == 0) continue;
            m.poner(ax, y, az, va + f);
            v -= f;
            est.movido += f > 0 ? f : -f;
            cambio = true;
            despertarZona(ax, y, az);
        }
        if (v != antes) m.poner(x, y, z, v);

        // ---- C. presion: la carga hidraulica busca salida ----
        // Solo la superficie, solo cuando esta a punto de dormirse, y solo si
        // tiene una pared al lado: en mitad de un lago el flujo de arriba ya
        // basta, y la busqueda es lo mas caro del paso.
        if (!cambio && v > 0 && quieta == 1 && m.volumen(x, y + 1, z) <= 0) {
            bool encajonada = false;
            for (int d = 0; d < 4 && !encajonada; ++d)
                encajonada = !m.pasa(x + LAT[d][0], y, z + LAT[d][1]) && m.cargado(x + LAT[d][0], z + LAT[d][1]);
            if (encajonada && presion(m, x, y, z, v)) cambio = true;
        }

        if (cambio) {
            quieta = 0;
            despertarZona(x, y, z);
        } else if (++quieta < 3) {
            despertar(x, y, z);                 // un par de pasos de gracia antes de dormirse
        } else {
            quieta = 0;
            ++est.dormidas;
        }
        region(x, y, z).quieta[i] = (uint8_t)quieta;
        return true;
    }

    // La distancia (1..ALCANCE_CAIDA) a la caida mas cercana en cada una de las
    // cuatro direcciones (99 = no hay), en linea recta por celdas que dejan
    // pasar el agua. Una caida es una celda sin apoyo: aire, o agua a medias,
    // debajo. Devuelve la menor.
    static constexpr int ALCANCE_CAIDA = 4;     // el de Minecraft
    template <class M>
    static int buscarCaidas(M& m, int x, int y, int z, int dist[4]) {
        static const int LAT[4][2] = { {1, 0}, {0, 1}, {-1, 0}, {0, -1} };
        int menor = 99;
        for (int d = 0; d < 4; ++d) {
            for (int s = 1; s <= ALCANCE_CAIDA; ++s) {
                const int ax = x + LAT[d][0] * s, az = z + LAT[d][1] * s;
                if (!m.cargado(ax, az) || !m.pasa(ax, y, az) || m.manantial(ax, y, az)) break;
                if (!apoyada(m, ax, y, az)) { dist[d] = s; break; }
            }
            if (dist[d] < menor) menor = dist[d];
        }
        return menor;
    }

    // Recorre el agua conectada (pocas celdas) buscando donde hay menos carga.
    template <class M>
    bool presion(M& m, int x, int y, int z, int v) {
        constexpr int TOPE = 128;
        Celda vis[TOPE];
        int nv = 0, cab = 0;
        // Las ya vistas, en una tabla de direccion abierta (sin reservar memoria).
        constexpr int RANURAS = 512;
        int32_t tabla[RANURAS];
        std::memset(tabla, 0xFF, sizeof(tabla));
        auto llave = [&](int ax, int ay, int az) {
            return (int32_t)(((ax - x + 256) & 1023) | (((ay - y + 256) & 1023) << 10) | (((az - z + 256) & 1023) << 20));
        };
        // Devuelve true si YA estaba; si no, la apunta.
        auto vista = [&](int ax, int ay, int az) {
            const int32_t k = llave(ax, ay, az);
            uint32_t h = ((uint32_t)k * 2654435761u) >> 23;
            for (;;) {
                if (tabla[h] == k) return true;
                if (tabla[h] == -1) { tabla[h] = k; return false; }
                h = (h + 1) & (RANURAS - 1);
            }
        };
        static const int D[6][3] = { {0,-1,0}, {1,0,0}, {-1,0,0}, {0,0,1}, {0,0,-1}, {0,1,0} };
        const int carga = y * LLENO + v;
        int mejor = carga - 8, bx = 0, by = 0, bz = 0;
        bool hay = false;
        ++est.busquedas;
        vista(x, y, z);
        vis[nv++] = { x, y, z };
        while (cab < nv) {
            const Celda c = vis[cab++];
            const bool llenaC = (c.x == x && c.y == y && c.z == z) ? v >= LLENO : m.volumen(c.x, c.y, c.z) >= LLENO;
            for (int d = 0; d < 6; ++d) {
                const int ax = c.x + D[d][0], ay = c.y + D[d][1], az = c.z + D[d][2];
                if (ay < 0 || !m.cargado(ax, az) || !m.pasa(ax, ay, az) || m.manantial(ax, ay, az)) continue;
                if (ax == x && ay == y && az == z) continue;
                if (D[d][1] > 0 && !llenaC) continue;                   // hacia arriba, solo desde una celda llena
                const int va = m.volumen(ax, ay, az);
                if (va < LLENO && sitio(m, ax, ay, az, va) > 0 && (va > 0 || (D[d][1] > 0 && llenaC)) && !(ax == x && az == z && ay == y + 1) &&
                    apoyada(m, ax, ay, az)) {
                    const int ca = ay * LLENO + va;
                    if (ca + 1 < mejor) { mejor = ca + 1; bx = ax; by = ay; bz = az; hay = true; }
                }
                if (va > 0 && nv < TOPE && !vista(ax, ay, az)) vis[nv++] = { ax, ay, az };
            }
        }
        if (!hay) return false;
        const int vb = m.volumen(bx, by, bz);
        int t = (carga - (by * LLENO + vb)) / 2;
        if (t > 96) t = 96;
        if (t > v) t = v;
        { const int cabe = sitio(m, bx, by, bz, vb); if (t > cabe) t = cabe; }
        if (t <= 0) return false;
        m.poner(bx, by, bz, vb + t);
        m.poner(x, y, z, v - t);
        est.movido += t;
        despertarZona(bx, by, bz);
        return true;
    }
};

} // namespace VHFE
