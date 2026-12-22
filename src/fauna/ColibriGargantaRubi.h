#pragma once
// ============================================================================
// ⭐ COLIBRI GARGANTA RUBI (Archilochus colubris): SU FILA EN LA TABLA
// ============================================================================
// PEDIDO (2026-12-15): "quiero que implementes un nuevo mob: [El colibri
// garganta rubi (Archilochus colubris) es un colibri pequeno y muy agil -mide
// unos 7 a 9.5 cm, pesa entre 2 y 6 g y bate las alas unas 55 a 75 veces por
// segundo- ...] y con este texture map".
//
// El motor es el de fauna/Colibri.h; aqui solo van los NUMEROS de la especie
// (AI simulator/Mamiferos/Colibris/24-27_COLIBRI_GARGANTA_RUBI_*.json) y se
// registra en la tabla. El modelo y el atlas los generan
// AI simulator/Mamiferos/Colibris/ColibriGargantaRubiModelo3D.h y
// tools/colibri/ConstruirGargantaRubi.ps1 a partir de la lamina del usuario.
// ============================================================================

#include "Colibri.h"
#include "../terrain/BiomeTypes.h"

namespace Colibries {

inline Especie especieGargantaRubi() {
    Especie e;
    e.id = "garganta_rubi";
    e.nombre = "Colibri garganta rubi";
    e.cientifico = "Archilochus colubris";
    e.carpeta = "ColibriGargantaRubi";
    e.mallas[P_PERCHADO]     = "garganta_rubi_perchado.obj";
    e.mallas[P_ESTACIONARIO] = "garganta_rubi_vuelo_estacionario.obj";
    e.mallas[P_DIRECCIONAL]  = "garganta_rubi_vuelo_direccional.obj";
    e.mallas[P_TORPOR]       = "garganta_rubi_torpor.obj";
    e.mallaNido = "garganta_rubi_nido.obj";

    // --- DIMORFISMO (ficha del usuario; 24_ BIOLOGIA) ---
    // Macho: gorguera roja iridiscente que "a contraluz o sin sol directo
    // puede verse negra"; espalda y cabeza verde metalico. La hembra es
    // algo MAYOR (MEDIDO: 3,4 g contra 3,8 g de media; ala del macho 0,87 de
    // la de la hembra).
    e.macho.atlas = "garganta_rubi_atlas_macho.png";
    e.macho.escala = 1.0f;
    e.macho.gorguera.activa = true;
    e.macho.gorguera.sol[0] = 1.35f; e.macho.gorguera.sol[1] = 1.10f; e.macho.gorguera.sol[2] = 1.05f;
    e.macho.gorguera.sombra[0] = 0.13f; e.macho.gorguera.sombra[1] = 0.07f; e.macho.gorguera.sombra[2] = 0.08f;
    e.macho.gorguera.exponente = 2.0f;      // ESTIMADO: el destello se ve en un cono ancho de angulos (con 3, en el banco, casi siempre negra)
    e.macho.dorso.activa = true;
    e.macho.dorso.sol[0] = 1.08f; e.macho.dorso.sol[1] = 1.22f; e.macho.dorso.sol[2] = 1.02f;
    e.macho.dorso.sombra[0] = 0.66f; e.macho.dorso.sombra[1] = 0.70f; e.macho.dorso.sombra[2] = 0.60f;
    e.macho.dorso.exponente = 2.0f;
    // Hembra y joven: garganta blanco grisacea (el atlas ya la trae sin rojo):
    // sin gorguera iridiscente; el dorso verde si brilla.
    e.hembra.atlas = "garganta_rubi_atlas_hembra.png";
    e.hembra.escala = 1.04f;               // DERIVADO de la razon de masas (3,8/3,4)^(1/3)
    e.hembra.dorso = e.macho.dorso;
    e.fraccionMachos = 0.5f;               // AUSENTE para invernantes en Mexico: se toma 1:1

    // --- VUELO ---
    // 55-75 Hz (MEDIDO, ficha): imposible de dibujar a 60-120 FPS sin
    // aliasing: el ala en vuelo es un BORRON (abanico translucido) en la malla.
    e.aleteo = Aleteo::BORRON;
    e.aleteoRealMinHz = 55.0f; e.aleteoRealMaxHz = 75.0f;
    e.sombreado = true;
    // "frena en seco en el aire y vuela hacia atras o de lado con mucha
    // precision" (ficha): mas agil y con frenado mas corto que el generico
    // (ESTIMADO: x1,5 y x1,7). Crucero el del generico (AUSENTE en la literatura).
    e.velCrucero = VEL_CRUCERO;
    e.velHuida = VEL_HUIDA;
    e.agilidad = 9.0f;
    e.frenado = 5.0f;
    e.retrocedeDeLaFlor = true;

    // --- CONDUCTA ---
    // "territorial con flores y bebederos" (ficha). En invierno defiende
    // parches de flores (MEDIDO cualitativo); radio ESTIMADO como el generico.
    e.radioTerritorio = 8.0f;
    // "tambien caza mosquitos, pulgones, aranas y otros insectos" (ficha):
    // salidas de caza al vuelo desde la percha. Frecuencia AUSENTE: 1,2 por
    // minuto de percha (ESTIMADO, para que se vea en unos minutos de juego).
    e.cazaPorMinuto = 1.2f;
    // "flores tubulares (sobre todo rojas o naranjas)". El juego no tiene
    // flores tubulares; se pondera por COLOR y por lo que se sabe de cada una:
    //   nochebuena: bracteas rojas, florece en invierno y sus ciatios dan
    //               nectar; visitada por colibries en Mexico (INFERIDO) -> 1,5
    //   dalia:      la silvestre (Dahlia coccinea) es roja/naranja y la
    //               visitan colibries (INFERIDO) -> 1,2
    //   cempasuchil: naranja pero cabezuela de asterácea, poco nectar
    //               accesible a un pico largo (INFERIDO) -> 0,7
    //   cosmos:     rosa/morado, de insectos (INFERIDO) -> 0,4
    e.preferenciaFlor[Compuesto::Flor::CEMPASUCHIL] = 0.7f;
    e.preferenciaFlor[Compuesto::Flor::NOCHEBUENA]  = 1.5f;
    e.preferenciaFlor[Compuesto::Flor::COSMOS]      = 0.4f;
    e.preferenciaFlor[Compuesto::Flor::DALIA]       = 1.2f;
    e.preferenciaInflorescencia = 1.0f;    // ixtle/agave en flor (calidadDe ya da 1,4)
    e.alturaPercha = 0.03f;                // centro del cuerpo ~1,8 cm sobre la rama (modelo 27_)

    // --- DONDE Y CUANDO ---
    // "anida en el este de Norteamerica en verano y pasa el invierno en
    // Mexico, Centroamerica y zonas tropicales/secas" (ficha). En Mexico es
    // INVERNANTE: no anida (el nido y los huevos quedan documentados y en
    // garganta_rubi_nido.obj, sin usarse). Fechas (INFERIDO de Journey North /
    // Audubon / Wikipedia): llega de septiembre a octubre, se va de mediados de
    // febrero a finales de abril.
    e.migratoria = true;
    e.llegadaIni = 243;    // 1 de septiembre
    e.llegadaFin = 293;    // 21 de octubre
    e.salidaIni  = 45;     // 15 de febrero
    e.salidaFin  = 115;    // 25 de abril
    e.anidaEnMexico = false;
    // Habitat invernal: bordes de bosque, jardines, matorral tropical y seco;
    // tierras bajas y medias (INFERIDO). No en los pinares altos ni en picos.
    e.biomas = (1u << TerrainGen::BIOME_PLAINS) | (1u << TerrainGen::BIOME_FOREST) | (1u << TerrainGen::BIOME_DESERT) |
               (1u << TerrainGen::BIOME_BEACH) | (1u << TerrainGen::BIOME_MOUNTAINS);
    // Uno de los invernantes mas comunes en el sur de Mexico (INFERIDO):
    // tan abundante como el generico residente.
    e.abundancia = 1.0f;

    // --- ANIMACION (2026-12-17, PEDIDO: "DALE ANIMACIONES Y SONIDOS A LOS
    // COLIBRIS"; 25_ IA y 27_ ANATOMIA, seccion "animacion_y_sonido") ---
    // Lo horneado en sus mallas (ColibriGargantaRubiModelo3D.h, poseDe).
    e.anim.cabeceoMalla[P_PERCHADO] = 34.0f; e.anim.cabeceoMalla[P_ESTACIONARIO] = 40.0f;
    e.anim.cabeceoMalla[P_DIRECCIONAL] = 8.0f; e.anim.cabeceoMalla[P_TORPOR] = 30.0f;
    e.anim.cabezaMalla[P_PERCHADO] = -12.0f; e.anim.cabezaMalla[P_ESTACIONARIO] = -30.0f;
    e.anim.cabezaMalla[P_DIRECCIONAL] = -6.0f; e.anim.cabezaMalla[P_TORPOR] = 35.0f;
    // Aleteo en cernido: ~53 Hz (MEDIDO: National Geographic; Audubon da ~50).
    // El macho, de alas mas cortas (ala 0,87 de la hembra, 24_), bate mas
    // rapido: x1,15 = 61 Hz (ESTIMADO; dentro de los 55-75 Hz de la ficha).
    e.anim.aleteoCernidoHz = 53.0f;
    e.anim.factorMacho = 1.15f;
    e.anim.largoAlaM = 0.041f;             // Medidas::ALA_M del modelo (27_)
    // Cortejo: U ancha en pendulo delante de la hembra, con zumbido en cada
    // picado (MEDIDO cualitativo: Audubon / Birds of the World). Medidas
    // ESTIMADO. En Mexico NO anida (anidaEnMexico = false): no se ve en el
    // juego salvo forzado en el banco. Temporada documental: abril-julio.
    e.anim.cortejo = Cortejo::U;
    e.anim.cortejoAncho = 5.0f; e.anim.cortejoAlto = 3.0f; e.anim.cortejoPeriodo = 1.4f;
    e.anim.cortejoDiaIni = 91; e.anim.cortejoDiaFin = 212;

    // --- SONIDO (audio/ColibriSonido.h). Llamadas de los mas GRAVES del
    // grupo, descendentes y con muchos armonicos (comparacion de
    // espectrogramas, earbirding.com; Xeno-canto como REFERENCIA); "chirridos
    // rapidos y chillones" de amenaza (Audubon). Cifras ESTIMADO.
    e.sonido.chipHz = 3600.0f; e.sonido.chipFinHz = 2600.0f; e.sonido.chipMs = 45.0f;
    e.sonido.chipArmonico = 0.6f; e.sonido.chipsPorMinuto = 2.0f;
    e.sonido.parloteoNotasS = 12.0f; e.sonido.parloteoMs = 900.0f; e.sonido.parloteoHz = 4200.0f;
    e.sonido.parloteoVariacion = 0.15f;
    e.sonido.alarmaHz = 5200.0f; e.sonido.alarmaFinHz = 4600.0f; e.sonido.alarmaMs = 120.0f;
    e.sonido.cortejoHz = 4500.0f; e.sonido.cortejoFinHz = 3500.0f; e.sonido.cortejoMs = 120.0f;
    e.sonido.cortejoAlas = 0.9f;
    // El macho adulto tiene las primarias internas estrechas y de punta
    // sinuosa (MEDIDO: Western Birds). Que eso le de un zumbido mas agudo es
    // INFERIDO (no se encontro medida): un parcial extra en el armonico 36
    // (~2,2 kHz a 61 Hz), ESTIMADO.
    e.sonido.silbidoMacho = 0.35f; e.sonido.silbidoArmonico = 36.0f;
    // --- LA VIDA (2026-12-17; 24_/25_ JSON, seccion "vida") ---
    e.vida.masaMachoG = 3.4f; e.vida.masaHembraG = 3.8f;       // MEDIDO
    e.vida.longevidadMaxAnos = 9.1f;                           // MEDIDO (record de anillamiento)
    e.vida.supervivenciaMacho = 0.30f;                         // MEDIDO (Hilton y Miller 2003, Condor 105:54)
    e.vida.supervivenciaHembra = 0.43f;                        // MEDIDO (idem; inmaduros = adultos)
    e.vida.fidelidadInvernal = 0.54f;                          // DERIVADO: 19,4 % de regreso aparente / ~0,36 de supervivencia
    // No anida en Mexico (anidaEnMexico = false): sin temporada de nido aqui.
    e.vida.temporadaNidoIni = 0; e.vida.temporadaNidoFin = -1;
    return e;
}

// El registro: una fila mas en la tabla de fauna/Colibri.h.
inline const int ID_GARGANTA_RUBI = registrarEspecie(especieGargantaRubi());

} // namespace Colibries
