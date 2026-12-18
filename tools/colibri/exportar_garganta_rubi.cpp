// ============================================================================
// ⭐ EXPORTA LAS MALLAS DEL COLIBRI GARGANTA RUBI (Archilochus colubris)
// ============================================================================
// Escribe un OBJ por postura (y el nido) en
// resourcepacks/Modelos/Animales/ColibriGargantaRubi/ a partir de
// AI simulator/Mamiferos/Colibris/ColibriGargantaRubiModelo3D.h.
//
// Orden de construccion:
//   1. powershell -File tools\colibri\ConstruirGargantaRubi.ps1   (atlas + ColibriGargantaRubiAtlas.h)
//   2. compilar y correr este archivo desde la raiz del proyecto:
//        cl /std:c++20 /O2 /EHsc tools\colibri\exportar_garganta_rubi.cpp
//        exportar_garganta_rubi.exe .
// tests/test_colibri_especies.cpp comprueba que los OBJ del disco son los que
// genera la cabecera (si alguien cambia el modelo y no re-exporta, falla).
// ============================================================================
#include "../../AI simulator/Mamiferos/Colibris/ColibriGargantaRubiModelo3D.h"
#include <cstdio>
#include <string>

int main(int argc, char** argv) {
    namespace CGR = Fauna::ColibriGargantaRubi;
    std::string raiz = argc > 1 ? argv[1] : ".";
    const std::string dir = raiz + "/resourcepacks/Modelos/Animales/ColibriGargantaRubi/";
    int total = 0;
    for (int p = 0; p < (int)CGR::Postura::CUENTA; ++p) {
        const auto postura = (CGR::Postura)p;
        const auto tris = CGR::generar(postura);
        if (!CGR::escribirObj(tris, (dir + CGR::nombreArchivo(postura)).c_str(), CGR::nombreArchivo(postura))) {
            std::printf("no se pudo escribir %s\n", CGR::nombreArchivo(postura));
            return 1;
        }
        std::printf("%-40s %4d triangulos\n", CGR::nombreArchivo(postura), (int)tris.size());
        total += (int)tris.size();
    }
    const auto nido = CGR::generarNido();
    CGR::escribirObj(nido, (dir + CGR::ARCHIVO_NIDO).c_str(), "nido con 2 huevos (no se usa en Mexico: alli inverna)");
    std::printf("%-40s %4d triangulos\n", CGR::ARCHIVO_NIDO, (int)nido.size());
    if (std::FILE* f = std::fopen((dir + "garganta_rubi.mtl").c_str(), "wb")) {
        std::fprintf(f, "# GENERADO por tools/colibri/exportar_garganta_rubi.cpp\n"
                        "newmtl garganta_rubi\nKd 1 1 1\nmap_Kd garganta_rubi_atlas_macho.png\n");
        std::fclose(f);
    }
    return 0;
}
