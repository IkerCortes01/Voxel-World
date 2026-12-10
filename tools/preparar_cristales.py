"""Los modelos 3D de los cristales de mineral -> src/CristalesModelos.h

PEDIDO: "que sean cristales en 3D incrustados a la piedra" y "usa magnific
para los modelos 3D de los cristales de mineral".

De cada especie salen sus modelos, en pocas caras (se dibujan dentro de la
malla del mundo, a miles):

  - Si en tools/modelos_cristales/ hay un GLB de esa especie (los que da el
    generador 3D de Magnific: carbon.glb, hematita.glb, magnetita.glb,
    goethita.glb, limonita.glb, pirita.glb; con _2, _3 para mas variantes), se
    usa ESE: se lee, se reduce de su millon de caras a un centenar y el color
    de cada cara se saca de su textura.
  - Si no lo hay, el modelo se construye aqui con la forma en que cristaliza
    de verdad cada una (cubos la pirita, octaedros la magnetita, rosetas de
    laminas la hematita, agujas la goethita, bolas la limonita y terrones el
    carbon).

El modelo va con la base en y = 0 y centrado: x,z en -0,5..0,5 y el alto en
0..1. Cada triangulo lleva su color ya sombreado (el juego lo multiplica por
la luz del sitio), y todos usan la misma textura clara, "Cristal.png".

Uso:  python tools/preparar_cristales.py
"""
import io
import json
import math
import os
import random
import struct
import sys

import numpy as np
from PIL import Image

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.join(AQUI, '..')
GLBS = os.path.join(AQUI, 'modelos_cristales')
SALIDA = os.path.join(RAIZ, 'src', 'CristalesModelos.h')
TEXTURA = os.path.join(RAIZ, 'resourcepacks', 'Textures', 'Blocks', 'Cristal.png')

ESPECIES = ['carbon', 'hematita', 'magnetita', 'goethita', 'limonita', 'pirita']
CARAS_MAX = 28           # por modelo (tambien al reducir un GLB de Magnific)
LUZ = np.array([0.35, 0.80, 0.48])
LUZ = LUZ / np.linalg.norm(LUZ)


# --------------------------------------------------------------------------
# Geometria de mano
# --------------------------------------------------------------------------
def giro(rng, cuanto):
    """Una rotacion al azar de hasta `cuanto` radianes por eje."""
    a, b, c = (rng.uniform(-cuanto, cuanto) for _ in range(3))
    rx = np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])
    ry = np.array([[math.cos(b), 0, math.sin(b)], [0, 1, 0], [-math.sin(b), 0, math.cos(b)]])
    rz = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    return rx @ ry @ rz


def giro_y(a):
    return np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])


def inclinar(eje_x, a):
    """Rotacion de `a` radianes en torno al eje X (inclina +Y hacia +Z)."""
    return np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])


def caja(centro, medio, rot, rng=None, meneo=0.0):
    v = []
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                p = np.array([sx * medio[0], sy * medio[1], sz * medio[2]], dtype=float)
                if rng is not None and meneo > 0:
                    p *= 1.0 + np.array([rng.uniform(-meneo, meneo) for _ in range(3)])
                v.append(rot @ p + centro)
    q = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    t = []
    for a, b, c, d in q:
        t.append((v[a], v[b], v[c]))
        t.append((v[a], v[c], v[d]))
    return t


def octaedro(centro, r, rot):
    p = [rot @ np.array(x, dtype=float) * r + centro for x in
         [(1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)]]
    caras = [(0, 2, 4), (4, 2, 1), (1, 2, 5), (5, 2, 0), (4, 3, 0), (1, 3, 4), (5, 3, 1), (0, 3, 5)]
    return [(p[a], p[b], p[c]) for a, b, c in caras]


def aguja(base, direccion, largo, grosor):
    d = direccion / np.linalg.norm(direccion)
    u = np.cross(d, [0.3, 1.0, 0.2])
    u = u / np.linalg.norm(u)
    w = np.cross(d, u)
    cuello = base + d * largo * 0.82
    punta = base + d * largo
    a = [base + (u * math.cos(k * math.pi / 2) + w * math.sin(k * math.pi / 2)) * grosor for k in range(4)]
    b = [cuello + (u * math.cos(k * math.pi / 2) + w * math.sin(k * math.pi / 2)) * grosor * 0.8 for k in range(4)]
    t = []
    for k in range(4):
        j = (k + 1) % 4
        t.append((a[k], a[j], b[j]))
        t.append((a[k], b[j], b[k]))
        t.append((b[k], b[j], punta))
    return t


def bola(centro, radios, rng, meneo):
    f = (1 + 5 ** 0.5) / 2
    p = [(-1, f, 0), (1, f, 0), (-1, -f, 0), (1, -f, 0), (0, -1, f), (0, 1, f), (0, -1, -f), (0, 1, -f),
         (f, 0, -1), (f, 0, 1), (-f, 0, -1), (-f, 0, 1)]
    caras = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2),
             (10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11),
             (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    v = []
    for x in p:
        q = np.array(x, dtype=float)
        q = q / np.linalg.norm(q) * (1.0 + rng.uniform(-meneo, meneo))
        v.append(q * radios + centro)
    return [(v[a], v[b], v[c]) for a, b, c in caras]


def normal(t):
    n = np.cross(t[1] - t[0], t[2] - t[0])
    l = np.linalg.norm(n)
    return n / l if l > 1e-12 else np.array([0.0, 1.0, 0.0])


def hacia_fuera(tris):
    """Que la normal de cada cara mire lejos del centro de su pieza."""
    c = np.mean([p for t in tris for p in t], axis=0)
    sal = []
    for t in tris:
        if np.dot(normal(t), np.mean(t, axis=0) - c) < 0:
            t = (t[0], t[2], t[1])
        sal.append(t)
    return sal


def encajar(piezas):
    """Todo el modelo a x,z en -0,5..0,5 y y en 0..1 (lo de bajo tierra, fuera)."""
    pts = np.array([p for pieza in piezas for t in pieza[0] for p in t])
    mn, mx = pts.min(axis=0), pts.max(axis=0)
    y0 = max(mn[1], 0.0)
    ancho = max(mx[0] - mn[0], mx[2] - mn[2], 1e-6)
    alto = max(mx[1] - y0, 1e-6)
    cx, cz = (mn[0] + mx[0]) / 2, (mn[2] + mx[2]) / 2
    sal = []
    for pieza in piezas:
        nt = []
        for t in pieza[0]:
            nt.append(tuple(np.array([(p[0] - cx) / ancho, max(0.0, (p[1] - y0) / alto), (p[2] - cz) / ancho])
                            for p in t))
        sal.append((nt,) + tuple(pieza[1:]))
    return sal


def sombrear(piezas, rng, brillo_metal):
    """[(tris, color)] -> [(p0,p1,p2,(r,g,b))], con la luz ya puesta en cada cara."""
    sal = []
    for pieza in piezas:
        tris, color = pieza[0], pieza[1]
        doble = len(pieza) > 2
        for t in (tris if doble else hacia_fuera(tris)):
            n = normal(t)
            k = 0.62 + 0.38 * max(0.0, float(np.dot(n, LUZ)))
            # El brillo de lo metalico: las caras que miran a la luz, mas claras.
            k += brillo_metal * max(0.0, float(np.dot(n, LUZ))) ** 6
            c = color(rng) if callable(color) else color
            # El color lo pone la textura de la roca de su especie: aqui solo va
            # la luz de la cara, con un pelo de variacion entre una y otra.
            v = 0.84 + 0.16 * rng.random()
            c = (v, v, v)
            sal.append((t[0], t[1], t[2], tuple(min(1.0, max(0.0, c[i] * k)) for i in range(3))))
    return sal


def entre(rng, a, b):
    t = rng.random()
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


# --------------------------------------------------------------------------
# Cada especie, con la forma en que cristaliza
# --------------------------------------------------------------------------
# ⭐ POCAS CARAS. Medido en el juego (HD 4000): con modelos de 60 a 108 caras y
# medio centenar de cristales por chunk, los cristales DOBLABAN los vertices
# de cada chunk, y generar, mallar y subir esas mallas trababa el juego al
# andar. Ahora cada modelo tiene de 16 a 24 caras: se lee igual la especie
# (cubos, octaedros, laminas, agujas, bolas, terrones) con la cuarta parte.
def lamina(centro, ancho, alto, rot):
    """Una lamina plana, por sus dos caras (4 triangulos)."""
    q = [rot @ np.array(x, dtype=float) + centro for x in
         [(-ancho, -alto, 0), (ancho, -alto, 0), (ancho, alto, 0), (-ancho, alto, 0)]]
    return [(q[0], q[1], q[2]), (q[0], q[2], q[3]), (q[0], q[2], q[1]), (q[0], q[3], q[2])]


def espina(base, direccion, largo, grosor):
    """Una aguja de tres caras, sin base (3 triangulos)."""
    d = direccion / np.linalg.norm(direccion)
    u = np.cross(d, [0.3, 1.0, 0.2])
    u = u / np.linalg.norm(u)
    w = np.cross(d, u)
    punta = base + d * largo
    a = [base + (u * math.cos(k * 2 * math.pi / 3) + w * math.sin(k * 2 * math.pi / 3)) * grosor for k in range(3)]
    return [(a[k], a[(k + 1) % 3], punta) for k in range(3)]


def carbon(rng):
    # Roca organica, sin cristal: dos terrones angulosos, negros.
    piezas = []
    for i in range(2):
        c = np.array([rng.uniform(-0.2, 0.2), rng.uniform(0.2, 0.45), rng.uniform(-0.2, 0.2)])
        m = np.array([rng.uniform(0.22, 0.34), rng.uniform(0.22, 0.36), rng.uniform(0.22, 0.34)])
        piezas.append((caja(c, m, giro(rng, 0.7), rng, 0.30), (1, 1, 1)))
    return piezas, 0.35


def pirita(rng):
    # Cubica: dos cubos dorados que se atraviesan.
    piezas = []
    for i in range(2):
        lado = 0.30 if i == 0 else rng.uniform(0.18, 0.24)
        c = np.array([rng.uniform(-0.2, 0.2), lado * rng.uniform(0.6, 1.0), rng.uniform(-0.2, 0.2)])
        piezas.append((caja(c, np.array([lado, lado, lado]), giro(rng, 0.45)), (1, 1, 1)))
    return piezas, 0.55


def magnetita(rng):
    # Cubica, de habito octaedrico: tres octaedros negros.
    piezas = []
    for i in range(3):
        r0 = (0.34, 0.24, 0.18)[i]
        c = np.array([rng.uniform(-0.22, 0.22), r0 * 0.75, rng.uniform(-0.22, 0.22)]) if i else np.array([0.0, 0.30, 0.0])
        piezas.append((octaedro(c, r0, giro(rng, 0.5)), (1, 1, 1)))
    return piezas, 0.50


def hematita(rng):
    # Roseta de laminas ("rosa de hierro"): seis hojas que se abren.
    piezas = []
    n = 6
    for k in range(n):
        a = 2 * math.pi * k / n + rng.uniform(-0.2, 0.2)
        alto = rng.uniform(0.30, 0.50)
        rot = giro_y(a) @ inclinar(0, rng.uniform(0.25, 0.75))
        c = rot @ np.array([0.0, alto * 0.8, 0.0])
        piezas.append((lamina(c, rng.uniform(0.16, 0.26), alto, rot), (1, 1, 1), 'doble'))
    return piezas, 0.45


def goethita(rng):
    # Un haz de siete agujas que se abren desde la base.
    piezas = []
    for k in range(7):
        a = rng.uniform(0, 2 * math.pi)
        abre = rng.uniform(0.05, 0.75)
        d = np.array([math.sin(abre) * math.cos(a), math.cos(abre), math.sin(abre) * math.sin(a)])
        base = np.array([rng.uniform(-0.10, 0.10), 0.0, rng.uniform(-0.10, 0.10)])
        piezas.append((espina(base, d, rng.uniform(0.55, 1.0), rng.uniform(0.05, 0.08)), (1, 1, 1)))
    return piezas, 0.25


def limonita(rng):
    # Sin cristalizar: tres bolas achatadas, mate.
    piezas = []
    for i in range(3):
        r0 = rng.uniform(0.20, 0.32)
        c = np.array([rng.uniform(-0.22, 0.22), r0 * rng.uniform(0.3, 0.6), rng.uniform(-0.22, 0.22)])
        piezas.append((octaedro(c, r0, giro(rng, 0.6)), (1, 1, 1)))
    return piezas, 0.0


HECHURAS = {'carbon': carbon, 'hematita': hematita, 'magnetita': magnetita, 'goethita': goethita,
            'limonita': limonita, 'pirita': pirita}
VARIANTES_HECHAS = 2


# --------------------------------------------------------------------------
# Un GLB (el de Magnific), reducido
# --------------------------------------------------------------------------
def leer_glb(ruta):
    with open(ruta, 'rb') as f:
        datos = f.read()
    magia, _, _ = struct.unpack_from('<4sII', datos, 0)
    if magia != b'glTF':
        raise ValueError('no es un GLB')
    n, _ = struct.unpack_from('<I4s', datos, 12)
    j = json.loads(datos[20:20 + n])
    m, _ = struct.unpack_from('<I4s', datos, 20 + n)
    bin0 = 28 + n
    if j.get('extensionsRequired'):
        raise ValueError('GLB comprimido (%s): no se sabe leer' % j['extensionsRequired'])

    def acc(i, cols, tipo):
        a = j['accessors'][i]
        bv = j['bufferViews'][a['bufferView']]
        off = bin0 + bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        paso = bv.get('byteStride', 0)
        dt = np.dtype(tipo)
        if paso and paso != dt.itemsize * cols:
            bruto = np.frombuffer(datos, dtype=np.uint8, count=paso * a['count'], offset=off).reshape(a['count'], paso)
            return np.frombuffer(bruto[:, :dt.itemsize * cols].tobytes(), dtype=dt).reshape(a['count'], cols)
        return np.frombuffer(datos, dtype=dt, count=a['count'] * cols, offset=off).reshape(a['count'], cols)

    TIPOS = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32}
    P, UV, T = [], [], []
    base = 0
    imagen = None
    for malla in j['meshes']:
        for pr in malla['primitives']:
            if pr.get('mode', 4) != 4:
                continue
            p = acc(pr['attributes']['POSITION'], 3, np.float32).astype(np.float64)
            if 'TEXCOORD_0' in pr['attributes']:
                uv = acc(pr['attributes']['TEXCOORD_0'], 2, np.float32).astype(np.float64)
            else:
                uv = np.zeros((len(p), 2))
            if 'indices' in pr:
                ia = j['accessors'][pr['indices']]
                ind = acc(pr['indices'], 1, TIPOS[ia['componentType']]).astype(np.int64).reshape(-1, 3)
            else:
                ind = np.arange(len(p), dtype=np.int64).reshape(-1, 3)
            P.append(p)
            UV.append(uv)
            T.append(ind + base)
            base += len(p)
            if imagen is None and 'material' in pr:
                mat = j['materials'][pr['material']].get('pbrMetallicRoughness', {})
                tex = mat.get('baseColorTexture')
                if tex is not None:
                    im = j['images'][j['textures'][tex['index']]['source']]
                    bv = j['bufferViews'][im['bufferView']]
                    off = bin0 + bv.get('byteOffset', 0)
                    imagen = Image.open(io.BytesIO(datos[off:off + bv['byteLength']])).convert('RGB')
    return np.vstack(P), np.vstack(UV), np.vstack(T), imagen


def reducir(P, UV, T, imagen, caras_max):
    """Agrupa los vertices en una rejilla y se queda con un punto por casilla.

    De cada triangulo que sobrevive, su color es el de la textura en su centro.
    """
    mn, mx = P.min(axis=0), P.max(axis=0)
    # De pie sobre su base: el eje mas... el GLB ya viene con Y hacia arriba.
    ancho = max(mx[0] - mn[0], mx[2] - mn[2], 1e-9)
    alto = max(mx[1] - mn[1], 1e-9)
    Q = np.empty_like(P)
    Q[:, 0] = (P[:, 0] - (mn[0] + mx[0]) / 2) / ancho
    Q[:, 1] = (P[:, 1] - mn[1]) / alto
    Q[:, 2] = (P[:, 2] - (mn[2] + mx[2]) / 2) / ancho

    if imagen is not None:
        pix = np.asarray(imagen.resize((256, 256), Image.LANCZOS), dtype=np.float64) / 255.0
    mejor = None
    for G in range(3, 40):
        celda = np.clip(((Q + [0.5, 0.0, 0.5]) * G).astype(np.int64), 0, G - 1)
        clave = celda[:, 0] * G * G + celda[:, 1] * G + celda[:, 2]
        _, inv = np.unique(clave, return_inverse=True)
        n = inv.max() + 1
        suma = np.zeros((n, 3))
        np.add.at(suma, inv, Q)
        cuenta = np.bincount(inv, minlength=n).astype(np.float64)
        rep = suma / cuenta[:, None]
        t = inv[T]
        vivo = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
        t = t[vivo]
        orig = T[vivo]
        orden = np.sort(t, axis=1)
        _, primero = np.unique(orden, axis=0, return_index=True)
        t = t[primero]
        orig = orig[primero]
        if len(t) > caras_max:
            break
        mejor = (rep, t, orig)
    if mejor is None:
        raise ValueError('no se pudo reducir')
    rep, t, orig = mejor
    sal = []
    for k in range(len(t)):
        a, b, c = rep[t[k, 0]], rep[t[k, 1]], rep[t[k, 2]]
        n = np.cross(b - a, c - a)
        l = np.linalg.norm(n)
        if l < 1e-9:
            continue
        n = n / l
        if imagen is not None:
            uv = UV[orig[k]].mean(axis=0)
            u = int(min(255, max(0, (uv[0] % 1.0) * 256)))
            v = int(min(255, max(0, (uv[1] % 1.0) * 256)))
            # Un poco de vecindad, para que una mota no decida la cara.
            col = pix[max(0, v - 2):v + 3, max(0, u - 2):u + 3].reshape(-1, 3).mean(axis=0)
        else:
            col = np.array([0.5, 0.5, 0.5])
        k_luz = 0.62 + 0.38 * max(0.0, float(np.dot(n, LUZ)))
        sal.append((a, b, c, tuple(min(1.0, float(x) * k_luz * 1.25) for x in col)))
    return sal


# --------------------------------------------------------------------------
def modelos_de(especie):
    sal = []
    for sufijo in ('', '_2', '_3', '_4'):
        ruta = os.path.join(GLBS, especie + sufijo + '.glb')
        if not os.path.exists(ruta):
            continue
        P, UV, T, im = leer_glb(ruta)
        tris = reducir(P, UV, T, im, CARAS_MAX)
        print('  %s: GLB de %d caras -> %d' % (os.path.basename(ruta), len(T), len(tris)))
        sal.append(tris)
    if sal:
        return sal, 'magnific'
    for v in range(VARIANTES_HECHAS):
        rng = random.Random(1000 * ESPECIES.index(especie) + 17 * v + 5)
        piezas, metal = HECHURAS[especie](rng)
        tris = sombrear(encajar(piezas), rng, metal)
        sal.append(tris)
    return sal, 'hecho aqui'


def main():
    lineas = []
    w = lineas.append
    w('#pragma once')
    w('')
    w('// GENERADO por tools/preparar_cristales.py -- no editar a mano.')
    w('// Los modelos 3D de los cristales de mineral (ver Minerales.h): la base en')
    w('// y = 0 y centrada, x,z en -0,5..0,5 y el alto en 0..1. Cada triangulo lleva')
    w('// su color ya sombreado.')
    w('namespace CristalModelo {')
    w('')
    w('struct Tri { float p[9]; float r, g, b; };')
    w('struct Modelo { const Tri* tris; int n; };')
    w('')
    indice = []
    origen = []
    for e, especie in enumerate(ESPECIES):
        modelos, de_donde = modelos_de(especie)
        origen.append(de_donde)
        print('%-10s %s, %s' % (especie, de_donde, [len(m) for m in modelos]))
        fila = []
        for v, tris in enumerate(modelos):
            nombre = 'M_%s_%d' % (especie.upper(), v)
            w('static const Tri %s[] = {' % nombre)
            for a, b, c, col in tris:
                w('    { { %s }, %.3ff, %.3ff, %.3ff },' % (
                    ', '.join('%.4ff' % float(x) for p in (a, b, c) for x in p), col[0], col[1], col[2]))
            w('};')
            fila.append((nombre, len(tris)))
        indice.append(fila)
    w('')
    w('constexpr int ESPECIES = %d;' % len(ESPECIES))
    w('// De donde salio cada uno: 1 = modelo de Magnific (GLB reducido), 0 = hecho por el script.')
    w('constexpr int DE_MAGNIFIC[ESPECIES] = { %s };' % ', '.join('1' if o == 'magnific' else '0' for o in origen))
    w('inline int variantesDe(int especie) {')
    w('    static const int N[ESPECIES] = { %s };' % ', '.join(str(len(f)) for f in indice))
    w('    return N[especie < 0 || especie >= ESPECIES ? 0 : especie];')
    w('}')
    w('inline Modelo modelo(int especie, int variante) {')
    w('    if (especie < 0 || especie >= ESPECIES) especie = 0;')
    w('    switch (especie) {')
    for e, fila in enumerate(indice):
        w('        case %d: {' % e)
        w('            static const Modelo M[] = { %s };' % ', '.join('{ %s, %d }' % f for f in fila))
        w('            return M[(variante < 0 ? 0 : variante) %% %d];' % len(fila))
        w('        }')
    w('    }')
    w('    return { nullptr, 0 };')
    w('}')
    w('')
    w('}  // namespace CristalModelo')
    with io.open(SALIDA, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lineas) + '\n')
    print('escrito', os.path.relpath(SALIDA, RAIZ))

    # La textura comun: clara, con un grano fino (el color va en cada cara).
    if not os.path.exists(TEXTURA):
        rng = random.Random(7)
        im = Image.new('RGBA', (64, 64))
        px = im.load()
        for y in range(64):
            for x in range(64):
                g = 232 + int(rng.uniform(-14, 14)) + (6 if (x + y) % 9 == 0 else 0)
                g = max(200, min(255, g))
                px[x, y] = (g, g, g, 255)
        im.save(TEXTURA, optimize=True)
        print('hecha', os.path.relpath(TEXTURA, RAIZ))
    return 0


if __name__ == '__main__':
    sys.exit(main())
