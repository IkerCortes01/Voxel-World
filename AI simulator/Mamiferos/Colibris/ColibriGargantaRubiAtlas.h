#pragma once
// ============================================================================
// ⭐ GENERADO por tools/colibri/ConstruirGargantaRubi.ps1 (AtlasGargantaRubi.cs).
// No editar a mano: se reescribe al reconstruir el atlas. Lo usa
// ColibriGargantaRubiModelo3D.h para llevar cada punto de la lamina del
// usuario (px de la fuente, 2048x2048) a la UV del atlas del motor.
// ============================================================================

namespace Fauna { namespace ColibriGargantaRubi { namespace AtlasGenerado {

constexpr int LADO_PX = 1024;

// Una isla: su caja en la fuente, la escala y donde quedo en el atlas.
struct Isla { float srcX0, srcY0, srcX1, srcY1, escala, ax, ay, aw, ah; };

constexpr Isla CUERPO = { 60.0f, 730.0f, 1983.0f, 1323.0f, 0.5f, 6.0f, 6.0f, 962.0f, 297.0f };
constexpr Isla CABEZA = { 91.0f, 188.0f, 1093.0f, 652.0f, 0.5f, 6.0f, 610.0f, 501.0f, 232.0f };
constexpr Isla ALA = { 65.0f, 1426.0f, 789.0f, 1963.0f, 0.5f, 183.0f, 315.0f, 362.0f, 269.0f };
constexpr Isla ALA_PLEGADA = { 0.0f, 0.0f, 669.0f, 132.0f, 0.5f, 378.0f, 854.0f, 335.0f, 66.0f };
constexpr Isla BORRON = { 0.0f, 0.0f, 750.0f, 1282.0f, 0.22f, 6.0f, 315.0f, 165.0f, 283.0f };
constexpr Isla COLA = { 1475.0f, 1549.0f, 1989.0f, 1966.0f, 0.5f, 519.0f, 610.0f, 257.0f, 209.0f };
constexpr Isla PICO = { 1207.0f, 182.0f, 1927.0f, 319.0f, 0.5f, 6.0f, 854.0f, 360.0f, 69.0f };
constexpr Isla PATA = { 1362.0f, 431.0f, 1464.0f, 634.0f, 0.5f, 788.0f, 610.0f, 51.0f, 102.0f };
constexpr Isla NIDO = { 0.0f, 0.0f, 96.0f, 96.0f, 1.0f, 851.0f, 610.0f, 96.0f, 96.0f };
constexpr Isla HUEVO = { 0.0f, 0.0f, 32.0f, 32.0f, 1.0f, 725.0f, 854.0f, 32.0f, 32.0f };

// Ala izquierda: el hombro (pivote) y la punta, en px de la fuente.
constexpr float ALA_HOMBRO_X = 758.0f, ALA_HOMBRO_Y = 1708.742f, ALA_PUNTA_X = 71.0f, ALA_PUNTA_Y = 1447.0f;
// El borron: lienzo con el hombro en (0, alto/2) y el ala apuntando a +x;
// amplitud de +-60 grados (ESTIMADO: golpe de ~120 grados en vuelo estacionario).
constexpr float BORRON_AMPLITUD_GRADOS = 60.0f;
// El ala plegada: lienzo con la raiz del borde de ataque en (0, ARRIBA) y la punta en (ancho, ARRIBA).
constexpr float PLEGADA_ARRIBA_PX = 14.0f;

// Cuerpo desdoblado: linea media y semiancho de la isla cada 16 px de x.
constexpr float CUERPO_LINEA_MEDIA_Y = 1025.719f;
constexpr int CUERPO_PERFIL_N = 121;
constexpr float CUERPO_PERFIL_PASO = 16.0f;
constexpr float CUERPO_PERFIL[CUERPO_PERFIL_N] = {
    4.5f, 105.5f, 51.0f, 56.0f, 70.0f, 87.5f, 86.5f, 88.0f, 89.5f, 95.0f, 92.0f, 87.5f,
    89.0f, 96.5f, 112.5f, 126.5f, 136.5f, 137.0f, 141.5f, 152.5f, 188.5f, 207.0f, 207.0f, 224.5f,
    230.5f, 241.5f, 262.0f, 261.5f, 259.0f, 278.0f, 278.0f, 267.5f, 279.5f, 290.5f, 291.0f, 291.5f,
    287.5f, 289.5f, 285.0f, 283.5f, 291.0f, 293.5f, 285.0f, 287.0f, 284.5f, 283.5f, 277.0f, 270.0f,
    263.0f, 275.5f, 273.0f, 264.0f, 260.5f, 207.0f, 175.0f, 172.5f, 165.5f, 157.5f, 149.5f, 145.5f,
    146.0f, 147.5f, 155.0f, 162.5f, 171.0f, 178.5f, 186.0f, 187.0f, 191.5f, 204.0f, 210.5f, 232.0f,
    251.5f, 258.0f, 259.0f, 272.0f, 272.5f, 260.0f, 251.5f, 241.0f, 257.0f, 262.0f, 274.0f, 274.0f,
    270.5f, 256.0f, 260.0f, 262.5f, 261.0f, 255.5f, 250.0f, 247.0f, 240.0f, 235.0f, 234.0f, 224.0f,
    221.5f, 211.5f, 201.0f, 199.0f, 199.0f, 176.0f, 143.0f, 128.5f, 121.5f, 119.5f, 112.5f, 132.5f,
    96.0f, 97.0f, 93.0f, 89.5f, 86.0f, 84.5f, 76.5f, 66.0f, 75.0f, 71.0f, 65.5f, 55.5f,
    3.5f, 
};

}}} // namespace Fauna::ColibriGargantaRubi::AtlasGenerado
