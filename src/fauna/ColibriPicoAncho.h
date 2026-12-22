#pragma once
// ============================================================================
// ⭐ COLIBRI PICO ANCHO NORTENO (Cynanthus latirostris): SU FILA EN LA TABLA
// ============================================================================
// PEDIDO (2026-12-16): "ahora el [colibri pico ancho norteno]" con la ficha
// del usuario y su lamina de textura (la del MACHO).
//
// El motor es el de fauna/Colibri.h; aqui solo van los NUMEROS de la especie y
// se registra en la tabla. De donde sale cada uno (MEDIDO / DERIVADO /
// INFERIDO / ESTIMADO / AUSENTE):
//   AI simulator/60_COLIBRI_PICO_ANCHO_BIOLOGIA.json    ficha, Audubon, Cornell,
//                                                        USGS, Birdzilla, 20_
//   AI simulator/61_COLIBRI_PICO_ANCHO_IA.json          como entra en la IA
//   AI simulator/62_COLIBRI_PICO_ANCHO_TRAZABILIDAD.json cada numero de aqui
//   AI simulator/63_COLIBRI_PICO_ANCHO_ANATOMIA.json    lamina, hembra derivada,
//                                                        atlas, mallas, nido
// El modelo y los dos atlas los genera tools/colibri_pico_ancho/
// ConstruirPicoAncho.ps1 (comprobado contra AI simulator/ColibriPicoAnchoModelo3D.h).
// ============================================================================

#include "Colibri.h"
#include "../terrain/BiomeTypes.h"

namespace Colibries {

// ----------------------------------------------------------------------------
// Datos de la especie que la tabla aun no usa (documentales y para los tests).
// ----------------------------------------------------------------------------
namespace PicoAncho {
constexpr float LARGO_MIN_M = 0.09f, LARGO_MAX_M = 0.10f;   // MEDIDO (Audubon, ficha)
constexpr float MASA_G = 3.3f;                               // MEDIDO (AnAge)
constexpr float MASA_MIN_G = 3.0f, MASA_MAX_G = 6.0f;        // MEDIDO (Audubon, ficha)
// Dieta animal: insectos diminutos y aranas, al vuelo, en el follaje y robados
// de telaranas (tacticas MEDIDO por cita; reparto ESTIMADO). PENDIENTE en el
// motor: no hay insectos; la caza al vuelo se ve con cazaPorMinuto.
constexpr float CAZA_AL_VUELO = 0.45f, CAZA_EN_FOLLAJE = 0.40f, CAZA_TELARANA = 0.15f;
// Nido: la hembra sola, taza sencilla de fibras y telarana SIN liquenes, en
// arbusto a ~1,1 m; 2 huevos blancos de 12x8 mm (MEDIDO: 20_, Audubon).
constexpr bool  NIDO_CON_LIQUEN = false;
constexpr int   HUEVOS = 2;
constexpr float NIDO_ALTO_M = 0.025f, NIDO_DIAM_INT_M = 0.019f, NIDO_ALTURA_SUELO_M = 1.1f;
constexpr int   INCUBACION_DIAS = 17, POLLOS_MIN_DIAS = 21, POLLOS_MAX_DIAS = 26;
// Cria de enero a agosto en Mexico (MEDIDO, 20_). mes: 1..12.
constexpr int ANIDA_DESDE_MES = 1, ANIDA_HASTA_MES = 8;
constexpr bool temporadaDeNido(int mes) { return mes >= ANIDA_DESDE_MES && mes <= ANIDA_HASTA_MES; }
} // namespace PicoAncho

inline Especie especiePicoAncho() {
    Especie e;
    e.id = "pico_ancho";
    e.nombre = "Colibri pico ancho norteno";
    e.cientifico = "Cynanthus latirostris";
    e.carpeta = "ColibriPicoAncho";
    e.mallas[P_PERCHADO]     = "pico_ancho_perchado.obj";
    e.mallas[P_ESTACIONARIO] = "pico_ancho_vuelo_estacionario.obj";
    e.mallas[P_DIRECCIONAL]  = "pico_ancho_vuelo_direccional.obj";
    e.mallas[P_TORPOR]       = "pico_ancho_torpor.obj";
    e.mallaNido = "pico_ancho_nido.obj";     // taza + 2 huevos, 280 triangulos

    // --- DIMORFISMO FUERTE (ficha; 60_ BIOLOGIA) ---
    // Macho: verde azulado iridiscente que "a la distancia puede verse muy
    // oscuro", garganta azul zafiro, cola azul negruzca ligeramente
    // ahorquillada, infracaudales blancas, pico rojo con punta negra.
    // La GORGUERA de la malla es toda la zona VENTRAL iridiscente del macho
    // (garganta, pecho y vientre: lo que en la hembra es gris); el DORSO, el
    // verde de corona, espalda y coberteras (que en la hembra tambien brilla).
    // Colores ESTIMADO, como el rubi: al sol el azul se enciende; sin sol
    // directo o a contraluz, casi negro.
    e.macho.atlas = "pico_ancho_macho.png";
    e.macho.escala = 1.0f;
    e.macho.gorguera.activa = true;
    e.macho.gorguera.sol[0] = 1.10f; e.macho.gorguera.sol[1] = 1.18f; e.macho.gorguera.sol[2] = 1.45f;
    e.macho.gorguera.sombra[0] = 0.16f; e.macho.gorguera.sombra[1] = 0.18f; e.macho.gorguera.sombra[2] = 0.26f;
    e.macho.gorguera.exponente = 2.0f;
    e.macho.dorso.activa = true;
    e.macho.dorso.sol[0] = 1.05f; e.macho.dorso.sol[1] = 1.22f; e.macho.dorso.sol[2] = 1.15f;
    e.macho.dorso.sombra[0] = 0.42f; e.macho.dorso.sombra[1] = 0.48f; e.macho.dorso.sombra[2] = 0.50f;
    e.macho.dorso.exponente = 2.0f;
    // Hembra: dorso verdoso, partes inferiores gris uniforme, lista blanca
    // fina tras el ojo sobre una mejilla oscura, pico oscuro con la base
    // rojiza (el atlas ya lo trae: hembra DERIVADA, 63_). Sin gorguera
    // iridiscente; el dorso verde si brilla, algo menos que el del macho.
    e.hembra.atlas = "pico_ancho_hembra.png";
    e.hembra.escala = 0.97f;                // INFERIDO (machos algo mayores); valor ESTIMADO
    e.hembra.dorso.activa = true;
    e.hembra.dorso.sol[0] = 1.06f; e.hembra.dorso.sol[1] = 1.18f; e.hembra.dorso.sol[2] = 1.02f;
    e.hembra.dorso.sombra[0] = 0.70f; e.hembra.dorso.sombra[1] = 0.72f; e.hembra.dorso.sombra[2] = 0.66f;
    e.hembra.dorso.exponente = 2.0f;
    e.fraccionMachos = 0.5f;                // proporcion de sexos AUSENTE: 1:1

    // --- VUELO ---
    // Frecuencia de aleteo de la especie: AUSENTE (60_). Se dibuja como el
    // rubi, con un abanico translucido (grupo "borron" de las mallas de vuelo):
    // a 60-120 FPS ningun colibri se puede dibujar aleteando de verdad.
    e.aleteo = Aleteo::BORRON;
    e.sombreado = true;                     // las mallas traen normales
    // Velocidades, agilidad y frenado: AUSENTE para la especie (60_): las del generico.

    // --- CONDUCTA ---
    // Solitario y territorial con flores y bebederos (ficha; 20_): como el generico.
    e.radioTerritorio = 8.0f;
    // Caza insectos diminutos al vuelo (ficha, Audubon). Frecuencia AUSENTE:
    // 0,8 salidas por minuto de percha (ESTIMADO; algo menos que el rubi
    // porque parte de su caza es en el follaje y en telaranas, que el motor
    // aun no tiene).
    e.cazaPorMinuto = 0.8f;
    e.retrocedeDeLaFlor = false;            // no citado para la especie: no se inventa
    // Flores tubulares ROJAS y NARANJAS (muicle, salvias, madreselva; ficha).
    // El juego no tiene flores tubulares: se pondera por color (ESTIMADO):
    //   nochebuena roja 1,3 · cempasuchil naranja 1,0 · dalia 0,9 · cosmos 0,7
    e.preferenciaFlor[Compuesto::Flor::CEMPASUCHIL] = 1.0f;
    e.preferenciaFlor[Compuesto::Flor::NOCHEBUENA]  = 1.3f;
    e.preferenciaFlor[Compuesto::Flor::COSMOS]      = 0.7f;
    e.preferenciaFlor[Compuesto::Flor::DALIA]       = 0.9f;
    e.preferenciaInflorescencia = 1.0f;     // ixtle/agave en flor (calidadDe ya da 1,4; 20_: agave en invierno)
    // Centro del cuerpo sobre la rama: las patas de la malla perchada bajan
    // 1,31 cm (DERIVADO del modelo) = 0,022 bloques.
    e.alturaPercha = 0.022f;

    // --- DONDE Y CUANDO ---
    // Residente en gran parte de Mexico (ficha; 20_): todo el ano, y anida aqui.
    e.migratoria = false;
    e.anidaEnMexico = true;
    // Riberas, canadas, encinar abierto, matorral arido o espinoso y zonas
    // urbanas con flores (ficha; Audubon). Traduccion a biomas (INFERIDO):
    // desierto y planicie (matorral), bosque (encinar mixto) y montana (las
    // laderas con flores). No en pinares altos (OCOTAL_*), picos, playa ni mar.
    // La preferencia relativa entre esos biomas (desierto > planicie > bosque
    // > montana) y el "bono de ribera" no caben en la tabla: ver 61_.
    e.biomas = (1u << TerrainGen::BIOME_DESERT) | (1u << TerrainGen::BIOME_PLAINS) |
               (1u << TerrainGen::BIOME_FOREST) | (1u << TerrainGen::BIOME_MOUNTAINS);
    // Comun donde vive (Audubon: ~2,2 millones): tan abundante como el generico.
    e.abundancia = 1.0f;

    // --- ANIMACION (2026-12-17, PEDIDO: "DALE ANIMACIONES Y SONIDOS A LOS
    // COLIBRIS"; 61_ IA y 63_ ANATOMIA, seccion "animacion_y_sonido") ---
    // Mallas con las posturas del generico (los valores por defecto).
    // Aleteo: AUSENTE para la especie; 48 Hz ESTIMADO (masa ~3,3 g, como el
    // rubi). Macho x1,05 ESTIMADO.
    e.anim.aleteoCernidoHz = 48.0f;
    e.anim.factorMacho = 1.05f;
    e.anim.largoAlaM = 0.057f;             // ALA_LARGO_EXTENDIDA_M (DERIVADO, 63_)
    // Cortejo en PENDULO: el macho cierne ante la hembra y va de lado a lado
    // en arcos "como el reloj de bolsillo de un hipnotista" (birda / Cornell,
    // MEDIDO cualitativo). Medidas ESTIMADO. Anida en Mexico de enero a
    // agosto (PicoAncho::ANIDA_DESDE/HASTA_MES): dias 0-242.
    e.anim.cortejo = Cortejo::PENDULO;
    e.anim.cortejoAncho = 2.0f; e.anim.cortejoAlto = 0.7f; e.anim.cortejoPeriodo = 0.8f;
    e.anim.cortejoDiaIni = 0; e.anim.cortejoDiaFin = 242;

    // --- SONIDO (audio/ColibriSonido.h). Ambos sexos: un "chi-dit" rapido y
    // aspero como la nota del reyezuelo de corona rubi y un parloteo en las
    // persecuciones (Audubon; Macaulay/Xeno-canto como REFERENCIA); el macho
    // en el despliegue, un "zing" quejumbroso (birda/Cornell). Cifras ESTIMADO.
    e.sonido.chipNotas = 2; e.sonido.chipPausaMs = 45.0f;
    e.sonido.chipHz = 6500.0f; e.sonido.chipFinHz = 5200.0f; e.sonido.chipMs = 25.0f;
    e.sonido.chipArmonico = 0.35f; e.sonido.chipZumbido = 0.25f; e.sonido.chipZumbidoHz = 180.0f;
    e.sonido.chipsPorMinuto = 2.5f;
    e.sonido.parloteoNotasS = 16.0f; e.sonido.parloteoMs = 800.0f; e.sonido.parloteoHz = 6000.0f;
    e.sonido.alarmaHz = 7000.0f; e.sonido.alarmaFinHz = 6500.0f; e.sonido.alarmaMs = 100.0f;
    e.sonido.cortejoHz = 3500.0f; e.sonido.cortejoFinHz = 6500.0f; e.sonido.cortejoMs = 350.0f;
    e.sonido.cortejoAlas = 0.4f;
    // --- LA VIDA (2026-12-17; 60_/61_ JSON, seccion "vida") ---
    e.vida.masaMachoG = PicoAncho::MASA_G; e.vida.masaHembraG = PicoAncho::MASA_G * 0.95f;   // MEDIDO / ESTIMADO (hembra algo menor)
    e.vida.longevidadMaxAnos = 8.8f;                           // MEDIDO (AnAge)
    e.vida.supervivenciaMacho = 0.30f; e.vida.supervivenciaHembra = 0.43f;   // INFERIDO (las medidas del garganta rubi)
    e.vida.huevos = PicoAncho::HUEVOS;                         // MEDIDO
    e.vida.incubacionDias = (float)PicoAncho::INCUBACION_DIAS; // MEDIDO
    e.vida.polloMinDias = (float)PicoAncho::POLLOS_MIN_DIAS; e.vida.polloMaxDias = (float)PicoAncho::POLLOS_MAX_DIAS;   // MEDIDO
    e.vida.intentosPorTemporada = 2;                           // MEDIDO (dos nidadas en el norte del rango)
    e.vida.temporadaNidoIni = 0; e.vida.temporadaNidoFin = 242;   // enero-agosto (MEDIDO, = ANIDA_DESDE/HASTA_MES)
    e.vida.alturaNidoM = PicoAncho::NIDO_ALTURA_SUELO_M;       // MEDIDO
    return e;
}

// El registro: una fila mas en la tabla de fauna/Colibri.h.
inline const int ID_PICO_ANCHO = registrarEspecie(especiePicoAncho());

} // namespace Colibries
