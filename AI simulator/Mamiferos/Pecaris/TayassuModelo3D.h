#ifndef TAYASSU_MODELO_3D_H
#define TAYASSU_MODELO_3D_H

// ============================================================================
// ⭐ PECARI DE LABIOS BLANCOS (Tayassu pecari) — MEDIDAS DEL MODELO 3D
// ============================================================================
// PEDIDO (2026-12-17): "ahora añade otro, el Pecarí de labios blancos" ...
// "documentación ... BIOLOGIA/IA/TRAZABILIDAD/ANATOMIA + TayassuModelo3D.h".
//
// A diferencia de PecariModelo3D.h (el modelo de CAJAS del de collar), esta
// especie NO tiene un modelo propio: el juego la dibuja con la MISMA malla
// procedural que el de collar (src/fauna/PecariAnatomia.h, ConstructorPecari),
// con los parametros de Especies::pecariLabiado() y su atlas
// (resourcepacks/Modelos/Animales/Pecari/pecari_labios_blancos_atlas.png).
//
// Este header deja esas medidas escritas como constexpr y las ata a la ficha
// con static_assert: si alguien las mueve fuera del rango MEDIDO, no compila.
// Confianza de cada numero en 18_TAYASSU_ANATOMIA.json.
// ============================================================================

namespace Tayassu {

// --- Lo que dice la ficha (MEDIDO, ficha del usuario) ---
constexpr float LARGO_MIN_M = 0.90f, LARGO_MAX_M = 1.30f;   // hasta ~1.39 reportado
constexpr float CRUZ_MIN_M  = 0.50f, CRUZ_MAX_M  = 0.60f;
constexpr float MASA_MIN_KG = 25.0f, MASA_MAX_KG = 45.0f;

// --- Lo que usa el juego (Especies::pecariLabiado) ---
constexpr float LARGO_CUERPO_M = 1.10f;   // DERIVADO: centro del rango
constexpr float ALTURA_CRUZ_M  = 0.55f;   // DERIVADO: centro del rango
constexpr float ANCHO_TORSO_M  = 0.30f;   // ESTIMADO: "barril compacto"
constexpr float ALTO_TORSO_M   = 0.34f;   // ESTIMADO
constexpr float LARGO_CUELLO_M = 0.10f;   // ESTIMADO: "cuello corto" (de collar: 0.12)
constexpr float LARGO_COLA_M   = 0.020f;  // ESTIMADO: "vestigial", sin cifra en la ficha

// --- El de collar, para comparar (src/fauna/PecariAnatomia.h) ---
constexpr float COLLAR_LARGO_M = 0.95f;
constexpr float COLLAR_ANCHO_TORSO_M = 0.27f;
constexpr float COLLAR_CUELLO_M = 0.12f;

static_assert(LARGO_CUERPO_M >= LARGO_MIN_M && LARGO_CUERPO_M <= LARGO_MAX_M,
              "el largo debe caer dentro de la ficha (90-130 cm)");
static_assert(ALTURA_CRUZ_M >= CRUZ_MIN_M && ALTURA_CRUZ_M <= CRUZ_MAX_M,
              "la altura a la cruz debe caer dentro de la ficha (50-60 cm)");
static_assert(LARGO_CUERPO_M > COLLAR_LARGO_M,
              "es MAYOR que el pecari de collar");
static_assert(ANCHO_TORSO_M > COLLAR_ANCHO_TORSO_M,
              "barril mas ancho que el de collar");
static_assert(LARGO_CUELLO_M < COLLAR_CUELLO_M,
              "cuello mas corto que el de collar");
static_assert(LARGO_COLA_M < 0.03f,
              "cola vestigial: nada de cola de cerdo");

// --- Juego: manada y rareza (src/fauna/PecariEspecies.h) ---
constexpr int MANADA_JUEGO_MIN = 18;    // DECISION DE JUEGO
constexpr int MANADA_JUEGO_MAX = 30;    // tope de rendimiento: 17_TAYASSU_TRAZABILIDAD.json
constexpr int CELDA_MANADA_BLOQUES = 384;   // de collar: 96 -> 16 veces menos celdas
constexpr float PROBABILIDAD_CELDA = 0.35f;

static_assert(MANADA_JUEGO_MAX > 15, "su manada es mayor que la mayor del de collar (15)");

} // namespace Tayassu

#endif // TAYASSU_MODELO_3D_H
