#pragma once
// ============================================================================
// ⭐⭐ LA CARGA DE LOS COLIBRIES, EN SEGUNDO PLANO (2026-12-22)
// ============================================================================
// PEDIDO: "mejora la calidad, fps". MEDIDO (antes): la primera vez que salia
// un colibri de una especie el dibujo se paraba 167-674 ms: cargaba
// ALLI MISMO, en el hilo principal, sus 4-5 OBJ (sscanf linea a linea), los
// dos atlas PNG de 1024x1024 (stbi), el JSON de islas y el rig de cada pose.
//
// AHORA, dos mitades:
//   1. LO DE DISCO Y CPU (todo lo de arriba menos OpenGL) va en UN hilo de
//      fondo que arranca al entrar al mundo y precarga TODAS las especies
//      (CargaEspecies). Si un ave aparece antes de que la suya este lista, se
//      salta ese cuadro (no se dibuja) y su especie pasa la primera de la cola.
//   2. LO DE OPENGL (crear las dos texturas desde los pixeles ya decodificados
//      y sus mipmaps) lo hace el hilo principal la primera vez que hace falta:
//      ~ milisegundos, no segundos.
//
// Puro: sin OpenGL ni stb. El decodificador de PNG lo pasa quien llama (main
// usa stbi con el volteo POR HILO; los tests, uno falso), asi que esto se
// prueba sin GPU (tests/test_colibri_carga.cpp).
// ============================================================================

#include "ColibriAnim.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Colibries {

// Un PNG ya decodificado (RGBA, 4 bytes por texel), listo para subir.
struct ImagenRGBA {
    std::vector<unsigned char> px;
    int w = 0, h = 0;
    bool ok() const { return w > 0 && h > 0 && px.size() == (size_t)w * (size_t)h * 4u; }
};

// Todo lo que el dibujo de una especie necesita, menos las texturas de OpenGL.
struct DatosEspecie {
    Malla mallas[N_POSES];
    Rig rigs[N_POSES];
    CartaAla carta[2];
    bool alas = false;
    bool mallasOk = false;
    bool hayIslas = false;
    // El nido: la taza y sus 2 huevos (separados por triangulo).
    Malla nido;
    std::vector<uint8_t> tagNido;
    float huevoC[2][3] = {};
    bool huevosNido = false;
    float medioAncho = 0.05f;    // de la malla de torpor: lo que sube tumbada de lado
    // Los atlas del macho [0] y de la hembra [1]; si comparten archivo, solo [0].
    ImagenRGBA atlas[2];
    bool mismoAtlas = false;
    double msCpu = 0.0;          // lo que costo todo esto (en el hilo que lo hizo)
};

// Decodifica el PNG de `ruta` (volteado: la uv del OBJ tiene el origen abajo).
using DecodificarPNG = std::function<bool(const std::string& ruta, ImagenRGBA& out)>;

// La carga de una especie. Exactamente lo que hacia antes `preparar` en el
// dibujo (main.cpp), menos las llamadas a OpenGL. `base` acaba en '/'.
inline void cargarDatosEspecie(const Especie& E, const std::string& base, const DecodificarPNG& decodificar,
                               DatosEspecie& D) {
    const auto t0 = std::chrono::steady_clock::now();
    bool ok = true;
    for (int i = 0; i < N_POSES; ++i) ok = cargarObj(base + E.mallas[i], D.mallas[i]) && ok;
    D.mallasOk = ok;
    D.mismoAtlas = std::strcmp(E.hembra.atlas, E.macho.atlas) == 0;
    if (decodificar) {
        decodificar(base + E.macho.atlas, D.atlas[0]);
        if (!D.mismoAtlas) decodificar(base + E.hembra.atlas, D.atlas[1]);
    }
    if (E.mallaNido && *E.mallaNido && cargarObj(base + E.mallaNido, D.nido))
        D.huevosNido = separarHuevos(D.nido, D.tagNido, D.huevoC) == 2;
    {
        float mn = 0.0f;
        const std::vector<float>& vt = D.mallas[P_TORPOR].v;
        for (size_t i = 0; i < vt.size(); i += 5) mn = (std::min)(mn, vt[i]);
        D.medioAncho = -mn;
    }
    // El rig: las islas del JSON del atlas de la especie (el "*_atlas.json" de
    // su carpeta) dicen que triangulo es cabeza, cola, ala, patas o borron.
    Islas islas;
    {
        std::error_code ec;
        for (const auto& fe : std::filesystem::directory_iterator(base, ec)) {
            const std::string nom = fe.path().filename().string();
            if (nom.size() > 11 && nom.compare(nom.size() - 11, 11, "_atlas.json") == 0 &&
                cargarIslas(fe.path().string(), islas)) { D.hayIslas = true; break; }
        }
    }
    for (int i = 0; i < N_POSES; ++i) construirRig(D.mallas[i], D.hayIslas ? &islas : nullptr, D.rigs[i]);
    ajustarHombros(D.rigs, E.anim);
    if (D.hayIslas)
        for (int l = 0; l < 2; ++l) D.carta[l] = construirCarta(islas, l, E.anim.largoAlaM / LADO_BLOQUE_M);
    D.alas = D.carta[0].ok && D.carta[1].ok;
    D.msCpu = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// ----------------------------------------------------------------------------
// ⭐ EL AVE DE LEJOS DESDE UN VBO (FPS, 2026-12-22)
// ----------------------------------------------------------------------------
// De lejos (a mas de 12 bloques) el ave se dibuja tal cual, sin posar: la
// malla de la pose, con el color plano, sin los triangulos de las piezas que
// la animacion oculta (D.ocultar) ni los marcados de borron (M.borron, que van
// aparte, con mezcla). Antes eso eran ~2.700 glVertex por ave y cuadro.
//
// Aqui se ordena la malla UNA vez por "tramo": el de su pieza, o N_PIEZAS si
// es de borron (ese no se dibuja nunca en el pase opaco). `ini[k]..ini[k+1]`
// son los vertices del tramo k. Dibujar = los tramos visibles seguidos, con
// una llamada por grupo (tramosVisibles). Puro: lo prueba
// tests/test_colibri_carga.cpp contra el filtro del dibujo de siempre.
inline int tramoDe(const Malla& M, const Rig& RG, size_t t) {
    if (!M.borron.empty() && M.borron[t]) return (int)N_PIEZAS;
    return t < RG.pieza.size() ? (int)RG.pieza[t] : (int)PZ_CUERPO;
}
// buf: x y z u v por vertice (como Malla::v). false si la malla no tiene rig.
inline bool ordenarPorTramo(const Malla& M, const Rig& RG, std::vector<float>& buf, uint32_t ini[N_PIEZAS + 2]) {
    const size_t nt = M.triangulos();
    buf.clear();
    if (nt == 0 || RG.pieza.size() != nt || M.v.size() < nt * 15) return false;
    buf.reserve(nt * 15);
    for (int k = 0; k <= (int)N_PIEZAS; ++k) {
        ini[k] = (uint32_t)(buf.size() / 5);
        for (size_t t = 0; t < nt; ++t)
            if (tramoDe(M, RG, t) == k) buf.insert(buf.end(), M.v.begin() + (ptrdiff_t)(t * 15), M.v.begin() + (ptrdiff_t)(t * 15 + 15));
    }
    ini[N_PIEZAS + 1] = (uint32_t)(buf.size() / 5);
    return true;
}
// Llama a dibujar(primero, cuantos) por cada grupo de tramos visibles seguidos.
template <class F>
inline void tramosVisibles(const uint32_t ini[N_PIEZAS + 2], const bool ocultar[N_PIEZAS], F&& dibujar) {
    int desde = -1, hasta = -1;
    for (int k = 0; k <= (int)N_PIEZAS; ++k) {
        const bool ve = k < (int)N_PIEZAS && !ocultar[k];   // el tramo N_PIEZAS (borron), nunca
        if (ve && desde < 0) desde = (int)ini[k];
        if (ve) hasta = (int)ini[k + 1];
        if (!ve && desde >= 0) {
            if (hasta > desde) dibujar(desde, hasta - desde);
            desde = -1;
        }
    }
}

// ----------------------------------------------------------------------------
// EL HILO DE FONDO
// ----------------------------------------------------------------------------
// Una cola de especies y un solo hilo que las carga una tras otra (no compite
// con los hilos del mallador mas que con uno). `listo(id)` no bloquea nunca;
// `priorizar(id)` pone esa especie la primera de la cola. Al destruirse
// termina la que este cargando y no empieza mas.
class CargaEspecies {
public:
    using Trabajo = std::function<void(int id, DatosEspecie& out)>;

    CargaEspecies() = default;
    CargaEspecies(const CargaEspecies&) = delete;
    CargaEspecies& operator=(const CargaEspecies&) = delete;
    ~CargaEspecies() { parar(); }

    // Arranca (una sola vez) con las especies `ids` en ese orden.
    void iniciar(const std::vector<int>& ids, Trabajo trabajo) {
        std::lock_guard<std::mutex> lk(m_);
        if (iniciado_) return;
        iniciado_ = true;
        trabajo_ = std::move(trabajo);
        int mx = 0;
        for (int id : ids) mx = (std::max)(mx, id + 1);
        slots_.resize((size_t)mx);
        for (auto& s : slots_) s = std::make_unique<Slot>();
        for (int id : ids) if (id >= 0) { cola_.push_back(id); slots_[(size_t)id]->pedido = true; }
        hilo_ = std::thread([this] { bucle(); });
    }
    bool iniciado() const { std::lock_guard<std::mutex> lk(m_); return iniciado_; }

    // ¿Ya estan sus datos? (No bloquea.)
    bool listo(int id) const {
        const Slot* s = slot(id);
        return s && s->listo.load(std::memory_order_acquire);
    }
    // Los datos de una especie lista (nullptr si aun no). El hilo ya no los toca.
    DatosEspecie* datos(int id) { Slot* s = slot(id); return s && s->listo.load(std::memory_order_acquire) ? &s->d : nullptr; }
    // La pone la primera de la cola (si aun no empezo).
    void priorizar(int id) {
        std::lock_guard<std::mutex> lk(m_);
        for (auto it = cola_.begin(); it != cola_.end(); ++it)
            if (*it == id) { cola_.erase(it); cola_.push_front(id); return; }
    }
    // Espera a que esten todas (solo para tests y herramientas).
    void esperarTodas() {
        std::unique_lock<std::mutex> lk(m_);
        cv_.wait(lk, [this] { return cola_.empty() && !trabajando_; });
    }
    void parar() {
        {
            std::lock_guard<std::mutex> lk(m_);
            salir_ = true;
            cola_.clear();
        }
        cv_.notify_all();
        if (hilo_.joinable()) hilo_.join();
    }

private:
    struct Slot {
        DatosEspecie d;
        std::atomic<bool> listo{ false };
        bool pedido = false;
    };
    Slot* slot(int id) const { return id >= 0 && (size_t)id < slots_.size() ? slots_[(size_t)id].get() : nullptr; }

    void bucle() {
        for (;;) {
            int id = -1;
            {
                std::lock_guard<std::mutex> lk(m_);
                if (salir_ || cola_.empty()) { trabajando_ = false; cv_.notify_all(); return; }
                id = cola_.front();
                cola_.pop_front();
                trabajando_ = true;
            }
            Slot* s = slot(id);
            if (s && trabajo_) trabajo_(id, s->d);
            if (s) s->listo.store(true, std::memory_order_release);
            {
                std::lock_guard<std::mutex> lk(m_);
                trabajando_ = false;
            }
            cv_.notify_all();
        }
    }

    mutable std::mutex m_;
    std::condition_variable cv_;
    std::deque<int> cola_;
    std::vector<std::unique_ptr<Slot>> slots_;
    Trabajo trabajo_;
    std::thread hilo_;
    bool iniciado_ = false, salir_ = false, trabajando_ = false;
};

} // namespace Colibries
