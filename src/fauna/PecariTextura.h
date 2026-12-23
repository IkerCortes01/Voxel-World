#ifndef PECARI_TEXTURA_H
#define PECARI_TEXTURA_H

// ============================================================================
// ⭐ EL ATLAS DEL PECARI: QUE ESQUINA DE LA MALLA VA A QUE PIXEL (2026-12-17)
// ============================================================================
// PEDIDO: "has que el pecari tenga este texture map" (lamina "Pecari tajacu
// texture map.webp"), y despues "ahora anade otro, el Pecari de labios
// blancos" (su lamina, con las MISMAS islas).
//
// La lamina es una hoja de referencia, no UV de este modelo: la malla del
// pecari la genera AnimalMalla.h (tubos de anillos) y no trae coordenadas de
// textura. tools/pecari/ConstruirPecari.ps1 recorta las islas de la lamina,
// las limpia y las reempaqueta en un atlas de 1024 con una tabla de bordes
// (PecariAtlasDatos.h). Aqui se le da a cada ESQUINA de cada triangulo su UV,
// una vez por malla cacheada (especie, etapa, LOD):
//
//   TRONCO y CUELLO -> BODY DORSAL (mitad de arriba del anillo) y BODY
//                      VENTRAL (mitad de abajo). A lo largo, por marcas
//                      MEDIDAS en la lamina: nuca, glandula y grupa en la
//                      dorsal; hocico, patas delanteras, traseras y grupa en la
//                      ventral. A lo ancho, el angulo del anillo.
//   CABEZA          -> HEAD, desdoblada en abanico alrededor del hocico: la
//                      lamina es una cara de frente con la malla de alambre
//                      saliendo del morro, asi que el radio es "cuanto se
//                      aleja del morro" y el angulo, el del anillo. Calibrado
//                      para que el ojo de la malla caiga en el ojo pintado.
//   punta del morro -> SNOUT (el disco con las fosas), de frente.
//   OJOS            -> el ojo pintado de HEAD (iris, pupila y parpado).
//   OREJAS, COLA    -> sus islas, a lo largo y a lo ancho.
//   PATAS           -> FORELEGS / HIND LEGS, la cara de fuera en el centro.
//   PEZUNAS         -> la isla de la pezuna, de frente.
//   BOCA            -> LIPS.
//   CRIN            -> la linea media de la dorsal (la raya oscura del lomo).
// La muestra de cerdas (BRISTLE) va en el atlas pero ninguna pieza la usa:
// es una muestra de detalle de la lamina, no una parte del cuerpo.
//
// POR QUE POR ESQUINA Y NO POR VERTICE. En la costura de un anillo el mismo
// vertice es borde de la dorsal y de la ventral; con una UV por vertice el
// triangulo de la costura cruzaria el atlas entero. Por esquina cada triangulo
// lleva las UV de SU isla. MEDIDO: LOD 0 adulto ~3 700 triangulos -> 89 KB.
//
// NO CAMBIA LA GEOMETRIA: ni vertices ni indices, asi que pesos de hueso,
// heridas, cerdas, ragdoll y musculos siguen igual (son por indice de vertice).
// ============================================================================

#include <cmath>
#include <cstdint>
#include <vector>
#include "AnimalMalla.h"
#include "PecariAnatomia.h"

namespace Fauna {

enum IslaPecari : int {
    ISLA_CABEZA = 0, ISLA_DISCO, ISLA_LABIOS, ISLA_OREJA_I, ISLA_OREJA_D, ISLA_COLA,
    ISLA_PEZUNA, ISLA_DORSAL, ISLA_VENTRAL, ISLA_PATA_DI, ISLA_PATA_DD, ISLA_PATA_TI,
    ISLA_PATA_TD, ISLA_CERDAS, NUM_ISLAS_PECARI
};

constexpr int NPERFIL_PECARI = 64;

// ⭐ LA GANANCIA DEL ATLAS (2026-12-17). El vertice texturizado lleva solo la
// LUZ (f, de 0 a 1) y GL_MODULATE la multiplica por la lamina. MEDIDO: la isla
// dorsal del collar tiene media 64/255 (la de labios blancos, 44/255) y la luz
// del motor deja los costados en f~0.45 y el lomo en f~0.92: el animal salia
// en 29-59/255, casi negro, mas oscuro que la propia lamina. Con 1.4 el costado
// queda como la lamina y el lomo satura en 1 (GL recorta el color del vertice).
// Se usa en el mundo (main.cpp) y en el icono (IconoAnimal3D.h).
constexpr float GANANCIA_ATLAS_PECARI = 1.4f;

// ============================================================================
// ⭐ POR QUE SEGUIA CASI NEGRO CON LA GANANCIA, Y LOS DOS ARREGLOS (2026-12-22)
// ============================================================================
// PEDIDO: "mejora la calidad" -> "los pecaris se ven casi negros y no se
// distingue el collar ni los labios blancos".
//
// MEDIDO en los PNG (System.Drawing, media de cada isla): dorsal del collar
// 61/57/51, ventral 89/77/69, cara 86/77/69; labios blancos: dorsal 41/39/35,
// ventral 69/62/56. El fondo entre islas es gris 48 (opaco), asi que los
// mipmaps no oscurecen las islas: el problema no es la textura en la GPU.
// Tampoco el volteo (eso ya se arreglo, ver main.cpp texturaPecari).
//
// Son dos multiplicaciones que se apilan:
//   1. LA LAMINA ES OSCURA. Es una ilustracion y lleva su propio sombreado
//      pintado: el lomo esta en 61/255 (24 %), cuando un pecari de collar al
//      sol se lee gris pardo medio (~40 %). GL_MODULATE nunca puede pasar del
//      color de la lamina: el color del vertice se recorta a 1 en el pipeline
//      fijo, asi que la GANANCIA de 1.4 solo levantaba los costados, el lomo ya
//      estaba en el techo (61).
//   2. LA LUZ DEL MUNDO ES DURA PARA UNA PIEL YA SOMBREADA. A mediodia el
//      contraste del motor llega a 0.85: f = 1 - 0.85 (1 - n.l) deja el costado
//      en 0.45 y la panza en 0.15. Encima de la sombra PINTADA de la lamina,
//      los costados salian en 61*0.63 = 38/255 y la panza, donde esta el
//      blanco de los labios y el collar de abajo, en negro.
//
// ARREGLOS (los dos gratis por cuadro):
//   1. ACLARAR LA LAMINA AL CARGARLA, con una curva de gamma (sale = entra^g).
//      Levanta las sombras sin quemar los blancos: 61 -> 81, 89 -> 110,
//      200 (collar) -> 210, 255 -> 255. Una pasada por pixel al subir el atlas
//      (1 M de pixeles con una tabla de 256: ~3 ms una vez por especie).
//   2. LA SOMBRA DEL MUNDO, A DOS TERCIOS, SOLO CON ATLAS: la lamina ya trae su
//      volumen pintado, asi que el animal texturizado aplica una fraccion del
//      contraste (CONTRASTE_ATLAS_PECARI). Sin atlas (color por vertice) la luz
//      es la de siempre. Los bloques del mundo hacen lo mismo: su cara mas
//      oscura (abajo) queda en ~0.5, no en 0.15.
// ============================================================================
// MEDIDO en el banco (fotos de cerca a mediodia, VOXELWORLD_PECARI_GAMMA y
// VOXELWORLD_PECARI_CONTRASTE): con 0.70 / 0.55 salian gris plata, mas claros
// que un pecari de verdad; con 0.85 / 0.70, otra vez casi negros de lejos.
// 0.80 / 0.65 deja el gris pardo oscuro entrecano y el collar a la vista.
constexpr float GAMMA_ATLAS_PECARI = 0.80f;
constexpr float CONTRASTE_ATLAS_PECARI = 0.65f;
// Cuanto baja la isla DORSAL por debajo del ecuador del anillo, a cada lado
// (radianes; 0.40 = 23 grados). Ver `cuerpo` en CalcularUVPecari.
constexpr float COSTURA_PECARI = 0.40f;

// La tabla de la curva: tabla[v] = 255 * (v/255)^gamma, redondeada. Es
// monotona, deja el 0 en 0 y el 255 en 255.
inline void TablaAclaradoPecari(float gamma, uint8_t tabla[256]) {
    for (int v = 0; v < 256; ++v) {
        const float s = 255.0f * std::pow((float)v / 255.0f, gamma) + 0.5f;
        tabla[v] = (uint8_t)(s < 0.0f ? 0.0f : (s > 255.0f ? 255.0f : s));
    }
}

// Aclara un atlas RGBA en sitio: R, G y B por la tabla; el alfa no se toca.
inline void AclararAtlasPecari(uint8_t* rgba, size_t nPixeles, float gamma = GAMMA_ATLAS_PECARI) {
    if (!rgba || gamma == 1.0f) return;
    uint8_t tabla[256];
    TablaAclaradoPecari(gamma, tabla);
    for (size_t i = 0; i < nPixeles; ++i) {
        uint8_t* p = rgba + i * 4;
        p[0] = tabla[p[0]];
        p[1] = tabla[p[1]];
        p[2] = tabla[p[2]];
    }
}

// El contraste que aplica el animal: el del mundo si se dibuja con su color
// por vertice, una fraccion si lleva el atlas (que ya trae la sombra pintada).
inline float ContrasteDibujoPecari(float contrasteMundo, bool conAtlas,
                                   float fraccion = CONTRASTE_ATLAS_PECARI) {
    return conAtlas ? contrasteMundo * fraccion : contrasteMundo;
}


// Una isla del atlas (la escribe la herramienta; ver PecariAtlasDatos.h).
struct IslaAtlasPecari {
    float u0, v0, u1, v1;     // rectangulo en el atlas; v crece hacia ABAJO
    int   tipo;               // 0 filas, 1 columnas, 2 radial, 3 plana
    float cx, cy;             // centro (radial), normalizado a la caja de la isla
    float marcas[12];         // marcas de la lamina, normalizadas
    float perfil[NPERFIL_PECARI][2];
};

} // namespace Fauna

#include "PecariAtlasDatos.h"

namespace Fauna {

// La tabla de una especie de pecari (0 = collar, 1 = labios blancos).
inline const IslaAtlasPecari* AtlasPecariDe(int especieAtlas) {
    return especieAtlas == 1 ? ATLAS_PECARI_LABIOS : ATLAS_PECARI_COLLAR;
}

namespace TexturaPecari {

constexpr float PI  = 3.14159265f;
constexpr float TAU = 6.28318531f;

inline float lim(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

// (nx, ny) normalizados en la caja de la isla -> UV del atlas. Se mete un pelo
// hacia dentro para que el filtrado no lea el canal entre islas.
inline void aUV(const IslaAtlasPecari& I, float nx, float ny, float* uv) {
    nx = lim(nx, 0.003f, 0.997f);
    ny = lim(ny, 0.003f, 0.997f);
    uv[0] = I.u0 + nx * (I.u1 - I.u0);
    uv[1] = I.v0 + ny * (I.v1 - I.v0);
}

// Perfil interpolado en la posicion t (0..1) de sus 64 muestras.
inline void perfilEn(const IslaAtlasPecari& I, float t, float& a, float& b) {
    const float k = lim(t, 0.0f, 1.0f) * NPERFIL_PECARI - 0.5f;
    int i0 = (int)std::floor(k);
    const float f = k - (float)i0;
    int i1 = i0 + 1;
    if (i0 < 0) i0 = 0;
    if (i1 < 0) i1 = 0;
    if (i0 > NPERFIL_PECARI - 1) i0 = NPERFIL_PECARI - 1;
    if (i1 > NPERFIL_PECARI - 1) i1 = NPERFIL_PECARI - 1;
    a = I.perfil[i0][0] + (I.perfil[i1][0] - I.perfil[i0][0]) * f;
    b = I.perfil[i0][1] + (I.perfil[i1][1] - I.perfil[i0][1]) * f;
}

// Isla de FILAS: s = 0 borde izquierdo .. 1 derecho de la fila; t = 0 arriba .. 1 abajo.
inline void filas(const IslaAtlasPecari& I, float s, float t, float* uv) {
    float a, b;
    perfilEn(I, t, a, b);
    const float m = (b - a) * 0.05f;   // el borde de la isla es pelo deshilachado
    aUV(I, a + m + lim(s, 0.0f, 1.0f) * (b - a - 2.0f * m), t, uv);
}

// Isla de COLUMNAS: nx = posicion a lo largo (normalizada); c = 0 arriba .. 1 abajo.
inline void columnas(const IslaAtlasPecari& I, float nx, float c, float* uv) {
    float a, b;
    perfilEn(I, nx, a, b);
    const float m = (b - a) * 0.04f;
    aUV(I, nx, a + m + lim(c, 0.0f, 1.0f) * (b - a - 2.0f * m), uv);
}

// Borde de una isla RADIAL en el angulo `ang` (0 = derecha, pi/2 = ARRIBA en
// la imagen), en unidades del atlas (isotropas: el atlas es cuadrado).
inline void bordeRadial(const IslaAtlasPecari& I, float ang, float& bu, float& bv) {
    float k = ang / TAU;
    k -= std::floor(k);
    k *= (float)NPERFIL_PECARI;
    int i0 = (int)std::floor(k);
    const float f = k - (float)i0;
    i0 %= NPERFIL_PECARI;
    const int i1 = (i0 + 1) % NPERFIL_PECARI;
    const float nx = I.perfil[i0][0] + (I.perfil[i1][0] - I.perfil[i0][0]) * f;
    const float ny = I.perfil[i0][1] + (I.perfil[i1][1] - I.perfil[i0][1]) * f;
    bu = I.u0 + nx * (I.u1 - I.u0);
    bv = I.v0 + ny * (I.v1 - I.v0);
}

// Un punto normalizado de la isla, en unidades del atlas.
inline void puntoIsla(const IslaAtlasPecari& I, float nx, float ny, float& u, float& v) {
    u = I.u0 + nx * (I.u1 - I.u0);
    v = I.v0 + ny * (I.v1 - I.v0);
}

// Interpolacion lineal por tramos (xs crecientes).
inline float tramos(const float* xs, const float* ys, int n, float x) {
    if (x <= xs[0]) {
        const float m = (ys[1] - ys[0]) / (xs[1] - xs[0] + 1e-9f);
        return ys[0] + (x - xs[0]) * m;
    }
    for (int i = 0; i + 1 < n; ++i)
        if (x <= xs[i + 1]) {
            const float f = (x - xs[i]) / (xs[i + 1] - xs[i] + 1e-9f);
            return ys[i] + (ys[i + 1] - ys[i]) * f;
        }
    const float m = (ys[n - 1] - ys[n - 2]) / (xs[n - 1] - xs[n - 2] + 1e-9f);
    return ys[n - 1] + (x - xs[n - 1]) * m;
}

// Las cotas del animal (en metros, en reposo) que usan las islas. Salen de los
// mismos parametros que construyen la malla, ya con la edad aplicada.
struct Cotas {
    float zGrupa, zGlandula, zCraneo, zPunta, zHocico, zDiscoAtras;
    float zDelanteras, zTraseras;
    float ejeY, yHombro, yPie, yDisco, rDiscoX, rDiscoY;
    float anchoTorso, separacionPataX;
    float xOjo, yOjo, zOjo, rOjo;
    float zMandibula, zPuntaBoca, yBoca, grosorBoca;
};

inline Cotas CotasDe(const ParametrosPecari& p) {
    Cotas c;
    const float largoTronco = p.largoCuerpo * p.fraccionTronco;
    c.ejeY = p.alturaCruz - p.altoTorso * 0.5f;
    c.zGrupa = -largoTronco * 0.52f;
    c.zGlandula = p.posGlandulaZ;
    c.zCraneo = largoTronco * 0.48f + p.largoCuello;
    c.zHocico = c.zCraneo + p.largoCabeza;
    c.zPunta = c.zHocico + p.largoHocico;
    c.zDiscoAtras = c.zHocico + p.largoHocico * 0.82f;
    c.zDelanteras = p.patasDelanteZ;
    c.zTraseras = p.patasTraseraZ;
    c.yHombro = c.ejeY - p.altoTorso * 0.28f;
    c.yPie = p.altoPezuna;
    c.yDisco = c.ejeY + p.altoTorso * 0.12f - p.altoCabeza * 0.17f;
    c.rDiscoX = p.discoRinarial * 0.5f;
    c.rDiscoY = p.discoRinarial * 0.44f;
    c.anchoTorso = p.anchoTorso;
    c.separacionPataX = p.separacionPataX;
    const GeometriaCara cara = CaraDe(p);
    c.xOjo = cara.xOjo; c.yOjo = cara.yOjo; c.zOjo = cara.zOjo; c.rOjo = cara.rOjo;
    c.zMandibula = cara.zMandibula; c.zPuntaBoca = cara.zPuntaBoca; c.yBoca = cara.yBoca;
    c.grosorBoca = p.anchoHocico * 0.11f;
    return c;
}

} // namespace TexturaPecari

// ----------------------------------------------------------------------------
// CALCULAR LAS UV DE UNA MALLA DE PECARI
// ----------------------------------------------------------------------------
// `p` son los parametros CON LA EDAD YA APLICADA (los mismos con los que se
// genero la malla). Coste: una pasada por los triangulos al crear la entrada de
// la cache, nunca por cuadro.
inline void CalcularUVPecari(MallaAnimal& malla, const ParametrosPecari& p,
                             const IslaAtlasPecari* atlas) {
    using namespace TexturaPecari;
    const Cotas C = CotasDe(p);
    const size_t nV = malla.vertices.size();
    const size_t nI = malla.indices.size();
    std::vector<float>& esq = malla.uvEsquina;
    std::vector<float>& ver = malla.uvVertice;
    esq.assign(nI * 2, 0.0f);
    ver.assign(nV * 2, 0.0f);
    std::vector<uint8_t> verticeHecho(nV, 0);

    const IslaAtlasPecari& DOR = atlas[ISLA_DORSAL];
    const IslaAtlasPecari& VEN = atlas[ISLA_VENTRAL];
    const IslaAtlasPecari& CAB = atlas[ISLA_CABEZA];

    // --- A LO LARGO: z (m) -> x normalizada de la dorsal y de la ventral ---
    // Marcas de la dorsal: hocico, nuca, collar, glandula, grupa (pares x,y).
    // Marcas de la ventral: hocico, patas delanteras, traseras, grupa.
    const float zD[4]  = { C.zGrupa, C.zGlandula, C.zCraneo, C.zPunta };
    const float xD[4]  = { DOR.marcas[8], DOR.marcas[6], DOR.marcas[2], DOR.marcas[0] };
    const float zV[4]  = { C.zGrupa, C.zTraseras, C.zDelanteras, C.zPunta };
    const float xV[4]  = { VEN.marcas[6], VEN.marcas[4], VEN.marcas[2], VEN.marcas[0] };

    // El cuerpo: mitad de arriba del anillo a la dorsal, la de abajo a la ventral.
    // `ang` en radianes (0 = +X, pi/2 = arriba); `dorsal` lo decide el triangulo.
    // ⭐ LA COSTURA LOMO/VIENTRE, BAJO EL COSTADO (2026-12-22). PEDIDO: "mejora la
    // calidad". Antes la dorsal cubria justo la mitad de arriba del anillo y la
    // costura caia en el ECUADOR del costado (lo mas ancho, lo que mas se ve de
    // lado): pelo canoso de la dorsal contra el pardo rosado de la ventral (la
    // lamina: 61 contra 89 de luma), una raya horizontal a lo largo del animal.
    // En el pecari de verdad el costado es del pelo del lomo y la panza clara
    // solo se ve por debajo. La dorsal baja ahora COSTURA_PECARI por cada lado
    // (la costura queda a media altura de la panza, en sombra) y la ventral se
    // queda con el arco de abajo. Mismas islas, mismos bordes: solo cambia donde
    // empieza cada una.
    auto cuerpo = [&](float z, float ang, bool dorsal, float* uv) {
        if (dorsal) {
            if (ang > 1.5f * PI) ang -= TAU;
            // c = 0 en +X (izquierda del animal) -> borde de ABAJO de la isla
            // (visto desde arriba con el morro a la izquierda, su derecha queda arriba).
            const float c = lim((ang + COSTURA_PECARI) / (PI + 2.0f * COSTURA_PECARI), 0.0f, 1.0f);
            columnas(DOR, tramos(zD, xD, 4, z), 1.0f - c, uv);
        } else {
            if (ang < 0.5f * PI) ang += TAU;
            // c = 0 en -X (derecha del animal) -> borde de ARRIBA (visto desde abajo
            // con el morro a la derecha, su derecha queda arriba).
            const float c = lim((ang - PI - COSTURA_PECARI) / (PI - 2.0f * COSTURA_PECARI), 0.0f, 1.0f);
            columnas(VEN, tramos(zV, xV, 4, z), c, uv);
        }
    };

    // --- LA CARA: calibracion del abanico ---
    float cu, cv;
    puntoIsla(CAB, CAB.cx, CAB.cy, cu, cv);                     // el morro pintado
    float ojoU, ojoV;
    puntoIsla(CAB, CAB.marcas[2], CAB.marcas[3], ojoU, ojoV);   // ojo de la derecha de la imagen (+X)
    const float anchoCab = CAB.u1 - CAB.u0;
    const float rOjoAtlas = CAB.marcas[4] * anchoCab;
    const float rMorro = CAB.marcas[5] * anchoCab;
    const float angOjoImg = std::atan2(-(ojoV - cv), ojoU - cu);
    float bu, bv;
    bordeRadial(CAB, angOjoImg, bu, bv);
    const float distOjo = std::sqrt((ojoU - cu) * (ojoU - cu) + (ojoV - cv) * (ojoV - cv));
    const float distBordeOjo = std::sqrt((bu - cu) * (bu - cu) + (bv - cv) * (bv - cv));

    const float largoCara = C.zPunta - C.zCraneo;
    const float fMorro = (C.zPunta - C.zDiscoAtras) / largoCara;
    const float fOjo = (C.zPunta - C.zOjo) / largoCara;
    const float qOjoMalla = (fOjo - fMorro) / (1.0f - fMorro);
    const float qOjoImg = lim((distOjo - rMorro) / (distBordeOjo - rMorro + 1e-6f), 0.05f, 0.95f);

    // Angulo del ojo EN LA MALLA: el del vertice de la cabeza mas cercano al ojo
    // derecho de la imagen (+X). Se mide en la malla real, no se supone: la
    // cuadratura y el relieve mueven los vertices respecto al circulo.
    float angOjoMalla = 0.45f;
    {
        float mejor = 1e9f;
        for (const VerticeAnimal& v : malla.vertices) {
            if (v.pieza != PIEZA_CABEZA || v.anillo < 0.0f) continue;
            const float dx = v.pos.x - C.xOjo, dy = v.pos.y - C.yOjo, dz = v.pos.z - C.zOjo;
            const float d = dx * dx + dy * dy + dz * dz;
            if (d < mejor) { mejor = d; angOjoMalla = v.anillo * TAU; }
        }
        angOjoMalla = lim(angOjoMalla, 0.05f, 1.45f);
    }
    const float angIn[6]  = { 0.0f, angOjoMalla, 0.5f * PI, PI - angOjoMalla, PI, TAU };
    const float angOut[6] = { 0.0f, angOjoImg,   0.5f * PI, PI - angOjoImg,   PI, TAU };
    const float qIn[3] = { 0.0f, qOjoMalla, 1.0f };
    const float qOut[3] = { 0.0f, qOjoImg, 1.0f };

    // Cara en abanico: f = 0 en la punta del morro .. 1 en la nuca.
    auto cara = [&](float z, float ang, float* uv) {
        const float f = lim((C.zPunta - z) / largoCara, 0.0f, 1.0f);
        float a = ang - std::floor(ang / TAU) * TAU;
        a = tramos(angIn, angOut, 6, a);
        float bu2, bv2;
        bordeRadial(CAB, a, bu2, bv2);
        const float rb = std::sqrt((bu2 - cu) * (bu2 - cu) + (bv2 - cv) * (bv2 - cv));
        float rr;
        if (f <= fMorro) {
            rr = rMorro * (0.80f + 0.20f * f / (fMorro + 1e-6f));
        } else {
            const float q = tramos(qIn, qOut, 3, (f - fMorro) / (1.0f - fMorro));
            rr = rMorro + q * (rb - rMorro);
        }
        if (rr > rb * 0.96f) rr = rb * 0.96f;
        uv[0] = cu + std::cos(a) * rr;
        uv[1] = cv - std::sin(a) * rr;
    };

    // --- Cajas por pieza (orejas, pezunas: su propio alto) ---
    float yMin[16], yMax[16];
    for (int k = 0; k < 16; ++k) { yMin[k] = 1e9f; yMax[k] = -1e9f; }
    for (const VerticeAnimal& v : malla.vertices) {
        const int k = v.pieza & 15;
        if (v.pos.y < yMin[k]) yMin[k] = v.pos.y;
        if (v.pos.y > yMax[k]) yMax[k] = v.pos.y;
    }

    for (size_t t = 0; t + 2 < nI; t += 3) {
        const VerticeAnimal* V[3] = { &malla.vertices[malla.indices[t]],
                                      &malla.vertices[malla.indices[t + 1]],
                                      &malla.vertices[malla.indices[t + 2]] };
        const uint8_t pieza = V[0]->pieza;

        // Angulos del anillo, desenrollados para que la costura (0 = 1) no
        // parta el triangulo. Los centros de tapa (-1) toman el de sus vecinos.
        float an[3]; bool tapa = false;
        for (int k = 0; k < 3; ++k) { an[k] = V[k]->anillo; if (an[k] < 0.0f) tapa = true; }
        {
            float mn = 2.0f, mx = -1.0f;
            for (int k = 0; k < 3; ++k) if (an[k] >= 0.0f) { if (an[k] < mn) mn = an[k]; if (an[k] > mx) mx = an[k]; }
            if (mx - mn > 0.5f) for (int k = 0; k < 3; ++k) if (an[k] >= 0.0f && an[k] < 0.5f) an[k] += 1.0f;
            float suma = 0.0f; int n = 0;
            for (int k = 0; k < 3; ++k) if (an[k] >= 0.0f) { suma += an[k]; ++n; }
            const float media = n ? suma / (float)n : 0.25f;
            for (int k = 0; k < 3; ++k) if (an[k] < 0.0f) an[k] = media;
        }
        float zc = 0.0f;
        for (int k = 0; k < 3; ++k) zc += V[k]->pos.z;
        zc /= 3.0f;
        const float angMedio = (an[0] + an[1] + an[2]) / 3.0f * TAU;
        // Dorsal hasta COSTURA_PECARI por debajo del ecuador (ver `cuerpo`).
        const bool arriba = std::sin(angMedio) >= -std::sin(COSTURA_PECARI);

        float uv[3][2];
        for (int k = 0; k < 3; ++k) {
            const VerticeAnimal& v = *V[k];
            const float ang = an[k] * TAU;
            float* o = uv[k];
            switch (pieza) {
                case PIEZA_TRONCO:
                    cuerpo(v.pos.z, ang, arriba, o);
                    break;
                case PIEZA_CABEZA:
                    if (tapa && zc > C.zHocico) {
                        // La punta del morro: el DISCO de la lamina, de frente
                        // (+X a la derecha de la imagen, arriba arriba).
                        const IslaAtlasPecari& D = atlas[ISLA_DISCO];
                        const float dx = v.pos.x / (C.rDiscoX + 1e-6f);
                        const float dy = (v.pos.y - C.yDisco) / (C.rDiscoY + 1e-6f);
                        float a = std::atan2(dy, dx);
                        float r = lim(std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f) * 0.92f;
                        float pu, pv, qu, qv;
                        puntoIsla(D, D.cx, D.cy, pu, pv);
                        bordeRadial(D, a, qu, qv);
                        o[0] = pu + (qu - pu) * r;
                        o[1] = pv + (qv - pv) * r;
                    } else if (zc >= C.zCraneo) {
                        cara(v.pos.z, ang, o);
                    } else {
                        cuerpo(v.pos.z, ang, arriba, o);
                    }
                    break;
                case PIEZA_CRIN: {
                    // La raya del lomo: la linea media de la dorsal.
                    const float c = 0.5f - v.pos.x / (PI * C.anchoTorso * 0.5f);
                    float nx = tramos(zD, xD, 4, v.pos.z);
                    // ⭐ LAS RAYAS DE LA GRUPA (2026-12-22). PEDIDO: "mejora la
                    // calidad". La lamina pinta la GLANDULA (el ovalo rosado del
                    // lomo, marca 3 de la dorsal) justo en la linea media, y la
                    // crin es una aleta alta: toda su altura caia en esas pocas
                    // columnas y salia una raya clara estirada sobre la grupa.
                    // En el animal la glandula queda bajo el pelo de la crin, que
                    // es oscuro: la crin toma el pelo de justo antes de la
                    // glandula. El lomo (TRONCO) la sigue mostrando, como la lamina.
                    const float xG = DOR.marcas[6], RADIO_GLANDULA = 0.06f;
                    if (std::fabs(nx - xG) < RADIO_GLANDULA) nx = xG - RADIO_GLANDULA;
                    columnas(DOR, nx, 1.0f - lim(c, 0.0f, 1.0f), o);
                    break;
                }
                case PIEZA_PATA_DEL_DER: case PIEZA_PATA_DEL_IZQ:
                case PIEZA_PATA_TRA_DER: case PIEZA_PATA_TRA_IZQ: {
                    // La cara de FUERA de la pata en el centro de la isla; la
                    // costura queda por dentro, entre las dos patas.
                    const bool der = (pieza == PIEZA_PATA_DEL_DER || pieza == PIEZA_PATA_TRA_DER);
                    const bool del = (pieza == PIEZA_PATA_DEL_DER || pieza == PIEZA_PATA_DEL_IZQ);
                    const IslaAtlasPecari& I = atlas[del ? (der ? ISLA_PATA_DD : ISLA_PATA_DI)
                                                         : (der ? ISLA_PATA_TD : ISLA_PATA_TI)];
                    const float fuera = der ? PI : 0.0f;
                    float d = ang - fuera;
                    d -= std::floor((d + PI) / TAU) * TAU;          // -pi..pi
                    float s = 0.5f + d / TAU;
                    if (der) s = 1.0f - s;                          // espejo
                    const float tt = (C.yHombro - v.pos.y) / (C.yHombro - C.yPie + 1e-6f);
                    filas(I, s, 0.02f + lim(tt, 0.0f, 1.0f) * 0.84f, o);
                    break;
                }
                case PIEZA_PEZUNA: {
                    // La pezuna de frente: cada pie se proyecta sobre la isla
                    // por su X (a lo ancho del pie) y su altura.
                    const IslaAtlasPecari& I = atlas[ISLA_PEZUNA];
                    const float xPie = (v.pos.x < 0.0f ? -1.0f : 1.0f) * C.separacionPataX;
                    const float anchoPie = p.anchoPezuna * 1.6f;
                    const float s = 0.5f + (v.pos.x - xPie) / (2.0f * anchoPie);
                    const float tt = (yMax[PIEZA_PEZUNA] - v.pos.y) /
                                     (yMax[PIEZA_PEZUNA] - yMin[PIEZA_PEZUNA] + 1e-6f);
                    filas(I, s, 0.10f + lim(tt, 0.0f, 1.0f) * 0.88f, o);
                    break;
                }
                case PIEZA_COLA: {
                    const float tt = (C.zGrupa - v.pos.z) / (p.largoCola + 1e-6f);
                    filas(atlas[ISLA_COLA], 0.5f + 0.5f * std::cos(ang), 0.05f + lim(tt, 0.0f, 1.0f) * 0.9f, o);
                    break;
                }
                case PIEZA_OREJA_DER: case PIEZA_OREJA_IZQ: {
                    // De frente, la oreja derecha del animal queda a la IZQUIERDA.
                    const IslaAtlasPecari& I = atlas[pieza == PIEZA_OREJA_DER ? ISLA_OREJA_I : ISLA_OREJA_D];
                    const int k2 = pieza & 15;
                    const float tt = (yMax[k2] - v.pos.y) / (yMax[k2] - yMin[k2] + 1e-6f);
                    filas(I, 0.5f + 0.5f * std::cos(ang), lim(tt, 0.0f, 1.0f), o);
                    break;
                }
                case PIEZA_OJO: {
                    // El ojo pintado de la cara, visto de lado: lo que esta hacia
                    // el morro (+Z) va hacia el morro pintado. El parpado, piel
                    // de encima del ojo.
                    const bool derAnimal = v.pos.x < 0.0f;
                    float eu, ev;
                    puntoIsla(CAB, derAnimal ? CAB.marcas[0] : CAB.marcas[2],
                              derAnimal ? CAB.marcas[1] : CAB.marcas[3], eu, ev);
                    const float hacia = derAnimal ? 1.0f : -1.0f;   // el morro esta hacia el centro
                    float dz = (v.pos.z - C.zOjo) / (C.rOjo + 1e-6f);
                    float dy = (v.pos.y - C.yOjo) / (C.rOjo + 1e-6f);
                    if (v.zona == ZonaCuerpo::PARPADO) { dz *= 0.6f; dy = dy * 0.6f + 1.9f; }
                    o[0] = eu + hacia * dz * rOjoAtlas * 0.95f;
                    o[1] = ev - dy * rOjoAtlas * 0.95f;
                    break;
                }
                case PIEZA_NARIZ: {
                    // Las fosas: el centro oscuro de las del disco.
                    const IslaAtlasPecari& D = atlas[ISLA_DISCO];
                    const bool der = v.pos.x < 0.0f;
                    puntoIsla(D, der ? D.marcas[0] : D.marcas[2], der ? D.marcas[1] : D.marcas[3], o[0], o[1]);
                    break;
                }
                case PIEZA_BOCA: {
                    // Los labios de lado: la comisura a la derecha, la punta a la izquierda.
                    const float s = (C.zPuntaBoca - v.pos.z) / (C.zPuntaBoca - C.zMandibula + 1e-6f);
                    const float dy = (v.pos.y - C.yBoca) / (C.grosorBoca + 1e-6f);
                    aUV(atlas[ISLA_LABIOS], 0.08f + lim(s, 0.0f, 1.0f) * 0.52f, 0.5f - lim(dy, -1.0f, 1.0f) * 0.22f, o);
                    break;
                }
                case PIEZA_COLMILLO:
                    // Se dibujan SIN atlas (MallaAnimal::finAtlas): marfil por
                    // vertice. La UV solo tiene que ser valida: el centro de LABIOS.
                    aUV(atlas[ISLA_LABIOS], 0.5f, 0.5f, o);
                    break;
                default:
                    cuerpo(v.pos.z, ang, arriba, o);
                    break;
            }
        }
        for (int k = 0; k < 3; ++k) {
            esq[(t + k) * 2]     = uv[k][0];
            esq[(t + k) * 2 + 1] = uv[k][1];
            const uint16_t vi = malla.indices[t + k];
            if (vi < nV && !verticeHecho[vi]) {
                verticeHecho[vi] = 1;
                ver[vi * 2]     = uv[k][0];
                ver[vi * 2 + 1] = uv[k][1];
            }
        }
    }
}

} // namespace Fauna

#endif // PECARI_TEXTURA_H
