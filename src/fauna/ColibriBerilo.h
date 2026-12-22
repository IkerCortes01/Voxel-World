#pragma once
// ============================================================================
// ⭐ COLIBRI BERILO (Saucerottia beryllina): SU FILA EN LA TABLA
// ============================================================================
// PEDIDO (2026-12-16): "ahora implementa este" -- la ficha del colibri berilo:
// "un colibri mediano y muy comun en Mexico -- uno de los residentes mas
// faciles de ver en zonas arboladas y jardines urbanos -- que destaca por su
// plumaje verde brillante con reflejos cobrizos o rojizos en alas y cola",
// con 'Colibri berilo Texture Map.webp'.
//
// El motor es el de fauna/Colibri.h; aqui solo van los NUMEROS de la especie
// (AI simulator/Mamiferos/Colibris/50-53_COLIBRI_BERILO_*.json) y se registra
// en la tabla. El modelo y los atlas los genera
// tools/colibri_berilo/ConstruirBerilo.ps1 a partir de la lamina del usuario
// (medidas en AI simulator/Mamiferos/Colibris/BeriloModelo3D.h).
//
// Confianza de cada numero (la regla de siempre: no se inventa conducta):
//   MEDIDO   Birds of the World (Weller y Kirwan 2021, berhum.01.1), IUCN 2021
//            y la ficha del pedido.
//   DERIVADO calculado de lo medido.   INFERIDO de la familia (Trochilidae).
//   ESTIMADO decision de juego, documentada.   AUSENTE no publicado.
// ============================================================================

#include "Colibri.h"
#include "../terrain/BiomeTypes.h"

namespace Colibries {

// Datos documentales de la especie que la tabla no necesita (tests e informe).
namespace Berilo {
constexpr float LARGO_MIN_M = 0.080f, LARGO_MAX_M = 0.100f;              // MEDIDO
constexpr float ENVERGADURA_MIN_M = 0.100f, ENVERGADURA_MAX_M = 0.130f;  // MEDIDO
constexpr float MASA_MACHO_G = 4.4f, MASA_HEMBRA_G = 4.0f;               // MEDIDO
constexpr int   HUEVOS_POR_PUESTA = 2;        // MEDIDO (blancos; incuba solo la hembra)
constexpr int   DIAS_INCUBACION = 16;         // INFERIDO (AUSENTE en la especie; 15-19 en Amazilia)
constexpr int   DIAS_HASTA_VOLANTON = 20;     // MEDIDO
constexpr float ALTITUD_COMUN_MIN_M = 500.0f, ALTITUD_COMUN_MAX_M = 1800.0f;   // MEDIDO
} // namespace Berilo

inline Especie especieBerilo() {
    Especie e;
    e.id = "berilo";
    e.nombre = "Colibri berilo";
    e.cientifico = "Saucerottia beryllina";
    e.carpeta = "ColibriBerilo";
    e.mallas[P_PERCHADO]     = "berilo_perchado.obj";
    e.mallas[P_ESTACIONARIO] = "berilo_vuelo_estacionario.obj";   // trae el grupo "borron"
    e.mallas[P_DIRECCIONAL]  = "berilo_vuelo_direccional.obj";    // trae el grupo "borron"
    e.mallas[P_TORPOR]       = "berilo_torpor.obj";
    // Residente en Mexico: AQUI anida (copa de fibras y telarana con liquen
    // sobre una rama horizontal, dos huevos blancos; MEDIDO).
    e.mallaNido = "berilo_nido.obj";

    // --- DIMORFISMO LEVE (ficha: "machos y hembras se parecen bastante,
    // aunque las hembras suelen verse mas apagadas o palidas en garganta y
    // vientre") ---
    // Macho: garganta y pecho verde esmeralda que destella con el sol y se
    // apaga a contraluz; corona y dorso verde bronceado con reflejos cobrizos
    // en alas y cola (los pesos "dorso" de las mallas cubren el verde del dorso
    // y el cobre/bronce de alas y cola; el destello purpura de la cola va en
    // el mismo canal: no hay un tercero).
    e.macho.atlas = "berilo_macho_atlas.png";
    e.macho.escala = 1.0f;
    e.macho.gorguera.activa = true;
    e.macho.gorguera.sol[0] = 1.15f; e.macho.gorguera.sol[1] = 1.65f; e.macho.gorguera.sol[2] = 1.30f;
    e.macho.gorguera.sombra[0] = 0.32f; e.macho.gorguera.sombra[1] = 0.40f; e.macho.gorguera.sombra[2] = 0.36f;
    e.macho.gorguera.exponente = 2.0f;     // ESTIMADO (como el rubi: cono ancho de destello)
    e.macho.dorso.activa = true;
    e.macho.dorso.sol[0] = 1.45f; e.macho.dorso.sol[1] = 1.45f; e.macho.dorso.sol[2] = 1.15f;   // destello verde-cobrizo (la corona del atlas es verde oscuro: el sol la enciende)
    e.macho.dorso.sombra[0] = 0.86f; e.macho.dorso.sombra[1] = 0.88f; e.macho.dorso.sombra[2] = 0.82f;   // el dorso se apaga poco (la cabeza ya es verde oscuro en el atlas)
    e.macho.dorso.exponente = 2.0f;
    // Hembra: atlas propio (garganta y vientre mas palidos y grises, pico
    // oscuro: MEDIDO); su garganta brilla menos. Algo MENOR que el macho.
    e.hembra.atlas = "berilo_hembra_atlas.png";
    e.hembra.escala = 0.97f;               // DERIVADO: (4,0 / 4,4)^(1/3)
    e.hembra.gorguera.activa = true;
    e.hembra.gorguera.sol[0] = 1.02f; e.hembra.gorguera.sol[1] = 1.16f; e.hembra.gorguera.sol[2] = 1.06f;
    e.hembra.gorguera.sombra[0] = 0.62f; e.hembra.gorguera.sombra[1] = 0.66f; e.hembra.gorguera.sombra[2] = 0.63f;
    e.hembra.gorguera.exponente = 2.0f;
    e.hembra.dorso = e.macho.dorso;
    e.fraccionMachos = 0.5f;               // INFERIDO (sin sesgo publicado)

    // --- VUELO ---
    // Sin medida de la especie: 35-45 Hz INFERIDO de la alometria de la
    // familia (4,4 g frente a 3 g del rubi, que bate 55-75). Igual de
    // imposible de dibujar: el ala en vuelo es un BORRON en la malla.
    e.aleteo = Aleteo::BORRON;
    e.aleteoRealMinHz = 35.0f; e.aleteoRealMaxHz = 45.0f;
    e.sombreado = true;
    // Mas pesado que el generico y persigue con fuerza (ver abajo): crucero
    // el del generico (AUSENTE), algo mas agil al perseguir (ESTIMADO x1,2).
    e.velCrucero = VEL_CRUCERO;
    e.velHuida = VEL_HUIDA;
    e.agilidad = 7.0f;
    e.frenado = 3.5f;
    e.retrocedeDeLaFlor = false;           // AUSENTE: no se describe para la especie

    // --- CONDUCTA ---
    // MEDIDO: "domina a la mayoria de las otras especies de colibri en los
    // arboles en flor y a menudo defiende territorios de alimentacion".
    // PEDIDO: "bastante territorial; suele ahuyentar con agresividad a otros
    // colibries alrededor de buenos comederos o flores". Radio ESTIMADO
    // x1,4 el del generico (8): echa a los rivales desde mas lejos.
    e.radioTerritorio = 11.0f;
    // MEDIDO: caza artropodos al vuelo desde la percha y los recoge de
    // telaranas (PEDIDO: "insectos pequenos, afidos y aranas"). Frecuencia
    // AUSENTE: 1,0 salidas por minuto de percha (ESTIMADO, algo menos que el
    // rubi: el berilo es mas de nectar).
    e.cazaPorMinuto = 1.0f;
    // MEDIDO: generalista de nectar "en todos los estratos del bosque", con
    // flores nativas e introducidas: sin preferencia de color ni de flor.
    e.preferenciaFlor[Compuesto::Flor::CEMPASUCHIL] = 1.0f;
    e.preferenciaFlor[Compuesto::Flor::NOCHEBUENA]  = 1.0f;
    e.preferenciaFlor[Compuesto::Flor::COSMOS]      = 1.0f;
    e.preferenciaFlor[Compuesto::Flor::DALIA]       = 1.0f;
    e.preferenciaInflorescencia = 1.0f;    // ixtle/agave en flor (calidadDe ya da 1,4)
    e.alturaPercha = 0.02f;                // centro del cuerpo ~1,2 cm sobre la rama (patas del modelo 53_)

    // --- DONDE Y CUANDO ---
    // MEDIDO: "mayormente sedentario" (residente todo el ano en Mexico).
    e.migratoria = false;
    e.anidaEnMexico = true;
    // MEDIDO: bosque de encino y pino-encino, matorral, bosque caducifolio,
    // de galeria, cafetales, parques y jardines; mas comun a 500-1800 m.
    // Traduccion a los biomas del juego (ESTIMADO): bosque, los tres ocotales
    // (pino-encino de cota media y alta), laderas y canones (montanas) y
    // planicies (matorral, jardines). No en playa, desierto ni picos nevados.
    e.biomas = (1u << TerrainGen::BIOME_FOREST) | (1u << TerrainGen::BIOME_OCOTAL_MIXTO) |
               (1u << TerrainGen::BIOME_OCOTAL_CHINO) | (1u << TerrainGen::BIOME_OCOTAL_BLANCO) |
               (1u << TerrainGen::BIOME_MOUNTAINS) | (1u << TerrainGen::BIOME_PLAINS);
    // PEDIDO: "muy comun en Mexico, uno de los residentes mas faciles de ver".
    // ESTIMADO: 1,5 veces el peso del generico al sortear la especie.
    e.abundancia = 1.5f;

    // --- ANIMACION (2026-12-17, PEDIDO: "DALE ANIMACIONES Y SONIDOS A LOS
    // COLIBRIS"). Posturas de sus mallas: 53_ ANATOMIA ("posturas").
    e.anim.cabeceoMalla[P_ESTACIONARIO] = 60.0f;
    e.anim.cabezaMalla[P_ESTACIONARIO] = -50.0f;
    // Aleteo: el medio de aleteoRealMin/MaxHz (35-45 Hz) = 40 Hz.
    e.anim.largoAlaM = 0.0514f;            // largo_extendida_m (DERIVADO, 53_)
    // Muy territorial y dominante en los comederos (birda): persigue con mas
    // brio y vigila mas (ESTIMADO).
    e.anim.factorPersecucion = 1.18f;
    e.anim.vigilanciaHz = 1.6f;
    // Despliegue de cortejo: AUSENTE en lo consultado: no se inventa.

    // --- SONIDO (audio/ColibriSonido.h). Llamadas duras y zumbantes
    // "dzzzzir"/"drrzzzt" y un "dzzzzrrt" liquido repetido (birda); Xeno-canto
    // las anota como "buzzy calls" y "mobbing calls" (REFERENCIA). Cifras ESTIMADO.
    e.sonido.chipHz = 4200.0f; e.sonido.chipFinHz = 3400.0f; e.sonido.chipMs = 140.0f;
    e.sonido.chipArmonico = 0.5f; e.sonido.chipZumbido = 0.8f; e.sonido.chipZumbidoHz = 90.0f;
    e.sonido.chipsPorMinuto = 3.0f;
    e.sonido.parloteoNotasS = 10.0f; e.sonido.parloteoMs = 1000.0f; e.sonido.parloteoHz = 5000.0f;
    e.sonido.parloteoVariacion = 0.10f;
    e.sonido.alarmaHz = 6000.0f; e.sonido.alarmaFinHz = 5000.0f; e.sonido.alarmaMs = 150.0f;
    e.sonido.caidaArmonicos = 0.55f; e.sonido.ruido = 0.22f;
    // --- LA VIDA (2026-12-17; 50_/51_ JSON, seccion "vida") ---
    e.vida.masaMachoG = Berilo::MASA_MACHO_G; e.vida.masaHembraG = Berilo::MASA_HEMBRA_G;   // MEDIDO
    // Domina a la mayoria de los colibries con que coincide (MEDIDO, 51_ IA);
    // la ventaja numerica, ESTIMADO.
    e.vida.dominancia = 1.5f;
    e.vida.longevidadMaxAnos = 8.8f;                           // INFERIDO (AUSENTE: la del pico ancho)
    e.vida.supervivenciaMacho = 0.30f; e.vida.supervivenciaHembra = 0.43f;   // INFERIDO
    e.vida.huevos = Berilo::HUEVOS_POR_PUESTA;                 // MEDIDO
    e.vida.incubacionDias = (float)Berilo::DIAS_INCUBACION;    // INFERIDO
    e.vida.polloMinDias = 18.0f; e.vida.polloMaxDias = 22.0f;  // MEDIDO 20 (+-2 ESTIMADO)
    e.vida.intentosPorTemporada = 2;                           // INFERIDO
    e.vida.temporadaNidoIni = 152; e.vida.temporadaNidoFin = 304;   // junio-octubre, pico en septiembre (MEDIDO, Oaxaca)
    e.vida.alturaNidoM = 2.0f;                                 // ESTIMADO (AUSENTE: rama horizontal)
    return e;
}

// El registro: una fila mas en la tabla de fauna/Colibri.h.
inline const int ID_BERILO = registrarEspecie(especieBerilo());

} // namespace Colibries
