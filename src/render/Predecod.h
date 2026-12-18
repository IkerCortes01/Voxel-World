#pragma once
// ============================================================================
// ⭐ PREDECOD: LOS PNG DEL ARRANQUE SE DESCOMPRIMEN EN OTROS HILOS
// ============================================================================
// PEDIDO: "arregla que vaya a 60-120 fps el menu principal".
//
// MEDIDO (log.txt): el menu, ya cargado, va a ~270 FPS. Lo que lo hundia eran
// los seis primeros segundos, en los que el juego carga ~650 texturas con el
// menu abierto: cada una son de 10 a 20 ms de hilo principal (casi todo,
// descomprimir el PNG), o sea, 45 FPS con suerte y 6 FPS en la peor tanda.
//
// Aqui unos hilos van descomprimiendo por delante, en el mismo orden en que el
// principal las va a pedir, y el principal solo SUBE a la grafica lo que ya
// esta listo (si aun no lo esta, ese cuadro no carga nada y sigue dibujando).
// Solo se descomprime: OpenGL no se toca fuera del hilo principal.
//
// ⭐ VARIOS HILOS, NO UNO (2026-12-17). PEDIDO: "has un agente que mejore el
// rendiminto y tiempo de carga y actualizacion".
// Un solo hilo a ~3-5 ms por PNG de 256x256 marcaba el paso de toda la carga
// (~650 PNG): el principal acababa esperandolo en el menu o, entrando directo
// a un mundo, descomprimiendo el mismo lo que el hilo aun no tenia (y el hilo
// lo volvia a hacer en balde). Ahora:
//   - HILOS hilos (hardware - 2, de 1 a 3) se reparten la lista en orden;
//   - una imagen EN CURSO (estado 3) no se repite: si el principal la pide,
//     espera a que acabe en vez de descomprimirla otra vez.
// El resultado es byte a byte el mismo stbi_load (test_predecod).
// MEDIDO: ver el informe del parche (fase 0 de [CARGA], banco, UHD 620).
//
// Necesita las declaraciones de stb_image.h incluidas ANTES.
// ============================================================================

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Predecod {

struct Img { unsigned char* px = nullptr; int w = 0, h = 0, c = 0; };

// Cuantos hilos de descompresion: deja libres el principal y uno mas.
inline int hilosPorDefecto() {
    const unsigned hw = std::thread::hardware_concurrency();
    const int n = hw > 2 ? (int)hw - 2 : 1;
    return (std::max)(1, (std::min)(3, n));
}

class Cola {
public:
    static constexpr size_t TOPE = 32;   // cuantas descomprimidas esperan como mucho (~8 MB)
    // Estados de cada ruta.
    enum : int { EN_COLA = 0, LISTA = 1, FUERA = 2, EN_CURSO = 3 };

    void empezar(std::vector<std::string> rutas, int hilos = hilosPorDefecto()) {
        if (vivo_.load() || rutas.empty()) return;
        {
            std::lock_guard<std::mutex> l(m_);
            for (const std::string& r : rutas) como_.emplace(r, EN_COLA);
            cola_ = std::move(rutas);
            siguiente_ = 0;
        }
        hilos = (std::max)(1, hilos);
        vivo_ = true;
        hilosVivos_ = hilos;
        for (int k = 0; k < hilos; ++k) std::thread([this]() { trabajar(); }).detach();
    }

    // ¿Conviene esperar un cuadro a que los hilos acaben con esta?
    bool falta(const std::string& ruta) {
        if (!vivo_.load()) return false;
        std::lock_guard<std::mutex> l(m_);
        auto it = como_.find(ruta);
        if (it == como_.end()) return false;
        return it->second == EN_CURSO || (it->second == EN_COLA && listas_.size() < TOPE);
    }

    // Como stbi_load(..., STBI_rgb_alpha) con el volteo vertical puesto: da la
    // ya descomprimida si la hay; si un hilo la esta haciendo, la espera.
    unsigned char* cargar(const char* ruta, int* w, int* h, int* c) {
        {
            std::unique_lock<std::mutex> l(m_);
            auto it = como_.find(ruta);
            if (it != como_.end()) {
                cv_.wait(l, [&] { return como_[ruta] != EN_CURSO; });
                it = como_.find(ruta);
                if (it->second == LISTA) {
                    auto li = listas_.find(ruta);
                    const Img im = li->second;
                    listas_.erase(li);
                    it->second = FUERA;
                    *w = im.w; *h = im.h; *c = im.c;
                    l.unlock();
                    cv_.notify_all();          // hay sitio bajo el TOPE
                    return im.px;
                }
                it->second = FUERA;             // los hilos ya no la hacen
            }
        }
        return stbi_load(ruta, w, h, c, STBI_rgb_alpha);
    }

    void cerrar() {
        parar_ = true;
        {
            std::lock_guard<std::mutex> l(m_);
            for (auto& par : listas_) stbi_image_free(par.second.px);
            listas_.clear();
            for (auto& par : como_) par.second = FUERA;
        }
        cv_.notify_all();
    }

    bool vivo() const { return vivo_.load(); }
    // Solo para pruebas: espera a que salgan todos los hilos.
    void esperarFin() {
        std::unique_lock<std::mutex> l(m_);
        cv_.wait(l, [&] { return hilosVivos_.load() == 0; });
    }

private:
    void trabajar() {
        stbi_set_flip_vertically_on_load_thread(1);     // como las pide el principal
        for (;;) {
            const size_t i = siguiente_.fetch_add(1);
            if (i >= cola_.size() || parar_.load()) break;
            const std::string& r = cola_[i];
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [&] { return parar_.load() || como_[r] != EN_COLA || listas_.size() < TOPE; });
                if (parar_.load()) break;
                if (como_[r] != EN_COLA) continue;       // ya la pidio el principal
                como_[r] = EN_CURSO;
            }
            Img im;
            im.px = stbi_load(r.c_str(), &im.w, &im.h, &im.c, STBI_rgb_alpha);
            {
                std::lock_guard<std::mutex> l(m_);
                int& st = como_[r];
                if (st == EN_CURSO && im.px) { listas_[r] = im; st = LISTA; }
                else {
                    if (im.px) stbi_image_free(im.px);   // cerrada mientras tanto
                    st = FUERA;                           // o fallo: el principal lo dira
                }
            }
            cv_.notify_all();
        }
        {
            std::lock_guard<std::mutex> l(m_);
            if (--hilosVivos_ == 0) vivo_ = false;
        }
        cv_.notify_all();
    }

    std::mutex m_;
    std::condition_variable cv_;
    std::unordered_map<std::string, int> como_;
    std::unordered_map<std::string, Img> listas_;
    std::vector<std::string> cola_;
    std::atomic<size_t> siguiente_{ 0 };
    std::atomic<int> hilosVivos_{ 0 };
    std::atomic<bool> parar_{ false };
    std::atomic<bool> vivo_{ false };
};

// La del arranque. Se deja sin destruir a proposito: los hilos van sueltos y
// pueden seguir vivos cuando el programa se cierra.
inline Cola& est() { static Cola* e = new Cola(); return *e; }
inline void empezar(std::vector<std::string> rutas) { est().empezar(std::move(rutas)); }
inline bool falta(const std::string& ruta) { return est().falta(ruta); }
inline unsigned char* cargar(const char* ruta, int* w, int* h, int* c) { return est().cargar(ruta, w, h, c); }
inline void cerrar() { est().cerrar(); }

} // namespace Predecod
