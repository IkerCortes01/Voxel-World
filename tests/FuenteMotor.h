#pragma once
// ============================================================================
// ⭐ EL TEXTO DEL MOTOR, PARA LOS TESTS QUE LEEN EL CODIGO
// ============================================================================
// PEDIDO (2026-12-23): "refines la estructura del motor para que sea mas
// compacto y eficiente". El motor ya no es un solo src/main.cpp: es
// src/Motor.h + src/motor/*.cpp + src/main.cpp. Los tests que comprueban el
// codigo como texto (que una constante sigue valiendo lo mismo, que una
// llamada sigue en su sitio...) leen ahora TODO el motor, en el orden del
// antiguo main.cpp, en vez de un archivo que ya solo tiene el arranque.
// Las comprobaciones no cambian: solo de donde sale el texto.
//
// Si se anade un modulo a src/motor/, se anade tambien aqui (y en
// CMakeLists.txt). test_estructura_motor.cpp comprueba que las dos listas
// coinciden.
// ============================================================================
#include <fstream>
#include <sstream>
#include <string>

namespace FuenteMotor {

inline const char* const ARCHIVOS[] = {
    "src/Motor.h",
    "src/motor/Texturas.cpp",
    "src/motor/MundoChunks.cpp",
    "src/motor/MundoGeneracion.cpp",
    "src/motor/MundoMallado.cpp",
    "src/motor/MundoRender.cpp",
    "src/motor/EstadoJuego.cpp",
    "src/motor/Interaccion.cpp",
    "src/motor/ItemsDibujo.cpp",
    "src/motor/Simulacion.cpp",
    "src/motor/Hud.cpp",
    "src/motor/Colocar.cpp",
    "src/motor/Interfaz.cpp",
    "src/motor/Entrada.cpp",
    "src/motor/Menus.cpp",
    "src/motor/Guardado.cpp",
    "src/motor/Ambiente.cpp",
    "src/main.cpp",
};

// leer(ruta relativa a la raiz) -> texto; se usa con el lector de cada test.
template <typename F>
std::string con(F&& leer) {
    std::string t;
    for (const char* a : ARCHIVOS) { t += leer(a); t += '\n'; }
    return t;
}

inline std::string leerArchivo(const std::string& ruta) {
    std::ifstream f(ruta, std::ios::binary);
    if (!f) return std::string();
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// raiz (con la barra final, como "C:/.../VoxelWorld/") -> el motor entero.
inline std::string leer(const std::string& raiz) {
    return con([&](const std::string& r) { return leerArchivo(raiz + r); });
}

// Lo que antes era `std::ifstream f(raiz + "src/main.cpp")`: un flujo con el
// motor entero, que FALLA (como el ifstream) si en esa raiz no hay main.cpp
// -- los tests que buscan la raiz probando carpetas dependen de eso.
struct Flujo : std::istringstream {
    explicit Flujo(const std::string& raiz, std::ios::openmode = std::ios::in)
        : std::istringstream(leer(raiz)) {
        if (!std::ifstream(raiz + "src/main.cpp").good()) setstate(std::ios::failbit);
    }
    bool is_open() const { return !fail(); }
};

}  // namespace FuenteMotor
