#pragma once
// ============================================================================
// ⭐ EL PERFILADOR POR MUESTREO
// ============================================================================
// PEDIDO (RHCE, §2): "Identifica las funciones mas costosas [...] Registra
// metricas iniciales antes de comenzar el rediseno". Y la forma de trabajar
// del proyecto: medir antes de tocar.
//
// Los cronometros del motor ([TRAMOS], mallaMed) dicen CUANTO cuesta una fase,
// pero no DONDE: la malla de un chunk son 8.000 lineas y "greedy=22 ms" no
// dice cual de ellas. Para eso esta esto.
//
// COMO FUNCIONA. Con VW_MUESTREO=1, un hilo aparte, cada milisegundo, para un
// instante cada hilo del juego (SuspendThread), lee en que instruccion estaba
// (GetThreadContext) y lo suelta. Al cerrar el juego traduce las direcciones
// a funcion y linea con el .pdb (dbghelp) y escribe en el registro las mas
// vistas, por hilo. Cuantas mas veces se ve una linea, mas tiempo se pasa en
// ella: con miles de muestras, la proporcion es la del tiempo real.
//
// ⚠️ MIENTRAS UN HILO ESTA PARADO, ESTE NO RESERVA MEMORIA NI TOMA CANDADOS.
// Si el hilo parado tuviera el candado del heap y aqui se hiciera un `new`,
// se quedarian los dos esperando para siempre. Por eso la tabla de muestras
// es fija y se reserva al arrancar, y la lista de hilos se rehace con todos
// sueltos.
//
// Sin la variable no hace nada (ni hilo, ni memoria). Solo Windows x64.
// ============================================================================

#if defined(_WIN32) && defined(_M_X64)

#include <windows.h>
#include <tlhelp32.h>
#include <dbghelp.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <thread>
#include <vector>
#pragma comment(lib, "dbghelp.lib")

namespace Muestreo {

struct Entrada { uint64_t dir; uint32_t hilo; uint32_t n; };
constexpr size_t TABLA = (size_t)1 << 18;     // 262.144 sitios distintos (6 MB)

struct Estado {
    std::vector<Entrada> tabla;
    std::atomic<bool> seguir{false};
    std::thread hilo;
    uint64_t total = 0, perdidas = 0;
    DWORD propio = 0;
};
inline Estado& estado() { static Estado e; return e; }

// Inserta sin reservar nada (direccionamiento abierto).
inline void anotar(Estado& e, uint64_t dir, uint32_t hilo) {
    uint64_t h = (dir ^ ((uint64_t)hilo << 40)) * 0x9E3779B97F4A7C15ull;
    for (size_t k = 0; k < 64; ++k) {
        Entrada& en = e.tabla[(size_t)(h + k) & (TABLA - 1)];
        if (en.n == 0) { en.dir = dir; en.hilo = hilo; en.n = 1; return; }
        if (en.dir == dir && en.hilo == hilo) { ++en.n; return; }
    }
    ++e.perdidas;
}

inline void bucle() {
    Estado& e = estado();
    struct Hilo { DWORD id; HANDLE h; };
    std::vector<Hilo> hilos;
    hilos.reserve(256);
    DWORD ultimaLista = 0;
    const DWORD pid = GetCurrentProcessId();
    while (e.seguir.load(std::memory_order_relaxed)) {
        // La lista de hilos, cada medio segundo y con todos en marcha.
        if (GetTickCount() - ultimaLista > 500 || hilos.empty()) {
            for (Hilo& h : hilos) CloseHandle(h.h);
            hilos.clear();
            HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
            if (snap != INVALID_HANDLE_VALUE) {
                THREADENTRY32 te{}; te.dwSize = sizeof(te);
                for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
                    if (te.th32OwnerProcessID != pid || te.th32ThreadID == e.propio) continue;
                    HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION,
                                          FALSE, te.th32ThreadID);
                    if (h && hilos.size() < 256) hilos.push_back({ te.th32ThreadID, h });
                    else if (h) CloseHandle(h);
                }
                CloseHandle(snap);
            }
            ultimaLista = GetTickCount();
        }
        for (Hilo& h : hilos) {
            if (SuspendThread(h.h) == (DWORD)-1) continue;
            CONTEXT c{}; c.ContextFlags = CONTEXT_CONTROL;
            if (GetThreadContext(h.h, &c)) { anotar(e, c.Rip, h.id); ++e.total; }
            ResumeThread(h.h);
        }
        Sleep(1);
    }
    for (Hilo& h : hilos) CloseHandle(h.h);
}

inline bool activo() { return estado().seguir.load(); }

inline void arrancar() {
    const char* v = std::getenv("VW_MUESTREO");
    if (!v || v[0] != '1') return;
    Estado& e = estado();
    e.tabla.assign(TABLA, Entrada{ 0, 0, 0 });
    e.seguir = true;
    e.hilo = std::thread([] { estado().propio = GetCurrentThreadId(); bucle(); });
    std::cout << "[MUESTREO] activo: una muestra por hilo y milisegundo" << std::endl;
}

// Para el hilo y escribe el informe. Se llama al cerrar.
inline void informe(size_t cuantas = 30) {
    Estado& e = estado();
    if (!e.seguir.load()) return;
    e.seguir = false;
    if (e.hilo.joinable()) e.hilo.join();

    HANDLE proc = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES);
    SymInitialize(proc, nullptr, TRUE);

    // Por hilo: total de muestras, y por funcion y por linea.
    struct PorHilo { uint64_t n = 0; std::map<std::string, uint64_t> fun, lin; };
    std::map<uint32_t, PorHilo> hilos;
    alignas(SYMBOL_INFO) char buf[sizeof(SYMBOL_INFO) + 512];
    for (const Entrada& en : e.tabla) {
        if (en.n == 0) continue;
        PorHilo& ph = hilos[en.hilo];
        ph.n += en.n;
        SYMBOL_INFO* s = reinterpret_cast<SYMBOL_INFO*>(buf);
        s->SizeOfStruct = sizeof(SYMBOL_INFO);
        s->MaxNameLen = 511;
        DWORD64 desp = 0;
        std::string fun = SymFromAddr(proc, en.dir, &desp, s) ? std::string(s->Name, s->NameLen) : "?";
        ph.fun[fun] += en.n;
        IMAGEHLP_LINE64 l{}; l.SizeOfStruct = sizeof(l);
        DWORD dl = 0;
        if (SymGetLineFromAddr64(proc, en.dir, &dl, &l)) {
            std::string f = l.FileName ? l.FileName : "?";
            const size_t barra = f.find_last_of("\\/");
            if (barra != std::string::npos) f = f.substr(barra + 1);
            ph.lin[f + ":" + std::to_string(l.LineNumber) + "  (" + fun + ")"] += en.n;
        }
    }
    SymCleanup(proc);

    auto top = [&](const std::map<std::string, uint64_t>& m, uint64_t tot, const char* que) {
        std::vector<std::pair<uint64_t, std::string>> v;
        for (const auto& kv : m) v.push_back({ kv.second, kv.first });
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        std::cout << "    -- por " << que << " --" << std::endl;
        for (size_t i = 0; i < v.size() && i < cuantas; ++i)
            std::cout << "    " << (100.0 * (double)v[i].first / (double)tot) << "%  " << v[i].second << std::endl;
    };
    std::cout << "[MUESTREO] " << e.total << " muestras, " << e.perdidas << " perdidas, "
              << hilos.size() << " hilos" << std::endl;
    std::vector<std::pair<uint64_t, uint32_t>> orden;
    for (const auto& kv : hilos) orden.push_back({ kv.second.n, kv.first });
    std::sort(orden.rbegin(), orden.rend());
    for (const auto& o : orden) {
        const PorHilo& ph = hilos[o.second];
        if (ph.n * 50 < e.total) continue;            // menos del 2 %: fuera
        std::cout << "[MUESTREO] hilo " << o.second << ": " << ph.n << " muestras" << std::endl;
        top(ph.fun, ph.n, "funcion");
        top(ph.lin, ph.n, "linea");
    }
    std::cout << std::flush;
}

} // namespace Muestreo

#else
namespace Muestreo {
inline void arrancar() {}
inline void informe(unsigned = 30) {}
inline bool activo() { return false; }
}
#endif
