"""Hace los modelos 3D de las CLASES DE MATERIA de los items (src/MateriaItem.h).

PEDIDO: "crea una tecnologia que haga que los items en la mano y sueltos [...]
lo que sea sal, polvo, solidos etc tengan sus propias formas y fisicas".

Un item ya no es siempre la silueta de su dibujo con grosor: segun de que este
hecho tiene una FORMA propia --un monton si es polvo, un racimo de cubos si es
una sal, un canto si es roca, una barra si es un lingote, un guijarro si es una
pepita, un frasco si es un gas-- y se le pinta encima la textura de su icono.

De cada clase salen tres variantes (cada item usa siempre la misma). Escribe
src/MateriaModelos.h.

CON MODELOS DE MAGNIFIC: si en tools/modelos_materia/ hay un GLB de la clase
(polvo.glb, sal.glb, roca.glb, lingote.glb, pepita.glb, frasco.glb; con _2 y _3
para mas variantes) se usa ese, reducido, en vez del hecho aqui.

    python tools/preparar_materia.py
"""
import math
import os
import random
import sys

import numpy as np

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
import preparar_cristales as PC      # noqa: E402  (leer_glb y reducir)

GLBS = os.path.join(AQUI, 'modelos_materia')
SALIDA = os.path.join(AQUI, '..', 'src', 'MateriaModelos.h')
CLASES = ['POLVO', 'SAL', 'ROCA', 'LINGOTE', 'PEPITA', 'FRASCO']
VARIANTES = 3
CARAS_GLB = 260
LUZ = np.array([0.35, 0.80, 0.48])
LUZ = LUZ / np.linalg.norm(LUZ)
# Las partes de un modelo: lo que se pinta con la textura del item y lo que no.
MATERIA, VIDRIO, CORCHO = 0, 1, 2


def tri(a, b, c, parte=MATERIA):
    return (np.array(a, float), np.array(b, float), np.array(c, float), parte)


def rot_y(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])


def rot_x(a):
    c, s = math.cos(a), math.sin(a)
    return np.array([[1, 0, 0], [0, c, -s], [0, s, c]])


def caja(centro, medio, rot):
    cx, mx = np.array(centro, float), np.array(medio, float)
    v = [cx + rot @ (mx * np.array(s)) for s in
         [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]]
    caras = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (1, 2, 6, 5), (0, 4, 7, 3)]
    sal = []
    for a, b, c, d in caras:
        sal.append(tri(v[a], v[b], v[c]))
        sal.append(tri(v[a], v[c], v[d]))
    return sal


def icosfera(sub):
    t = (1 + 5 ** 0.5) / 2
    v = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
         (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    v = [np.array(p, float) / np.linalg.norm(p) for p in v]
    f = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
         (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10),
         (8, 6, 7), (9, 8, 1)]
    for _ in range(sub):
        medio, nf = {}, []

        def m(a, b):
            k = (min(a, b), max(a, b))
            if k not in medio:
                p = v[a] + v[b]
                v.append(p / np.linalg.norm(p))
                medio[k] = len(v) - 1
            return medio[k]
        for a, b, c in f:
            ab, bc, ca = m(a, b), m(b, c), m(c, a)
            nf += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        f = nf
    return v, f


def canto(rng, ruido, achatado, lados=(1.0, 1.0)):
    """Una bola con bultos: la roca (achatada, con base) y la pepita (redonda)."""
    v, f = icosfera(1)
    fases = [(rng.uniform(0, 6.28), rng.uniform(1.2, 2.6), rng.uniform(0, 6.28)) for _ in range(4)]
    out = []
    for p in v:
        k = 1.0
        for i, (a, fr, b) in enumerate(fases):
            k += ruido * math.sin(p[i % 3] * fr * 2.2 + a) * math.cos(p[(i + 1) % 3] * fr * 1.7 + b) / (1 + 0.5 * i)
        q = p * k
        q = np.array([q[0] * lados[0], q[1] * achatado, q[2] * lados[1]])
        out.append(q)
    base = min(q[1] for q in out)
    # La base, plana: lo que queda muy abajo se sube al suelo.
    out = [np.array([q[0], max(q[1], base + 0.16 * achatado), q[2]]) for q in out]
    return [tri(out[a], out[b], out[c]) for a, b, c in f]


def polvo(rng):
    """Un monton: un cono bajo y rugoso, mas tendido por un lado."""
    N = 14
    radios = [1.0, 0.72, 0.42, 0.16]
    alturas = [0.0, 0.20, 0.36, 0.44]
    sesgo = rng.uniform(0, 6.28)
    anillos = []
    for r, h in zip(radios, alturas):
        fila = []
        for s in range(N):
            a = s / N * 6.2832
            rr = r * (1.0 + 0.10 * math.sin(a * 3 + sesgo) + rng.uniform(-0.05, 0.05)) * (1.0 + 0.12 * math.cos(a - sesgo))
            hh = h * (1.0 + rng.uniform(-0.10, 0.10)) if h > 0 else 0.0
            fila.append(np.array([rr * math.cos(a), hh, rr * math.sin(a)]))
        anillos.append(fila)
    cima = np.array([0.05 * math.cos(sesgo), 0.47, 0.05 * math.sin(sesgo)])
    sal = []
    for k in range(len(anillos) - 1):
        for s in range(N):
            a, b = anillos[k][s], anillos[k][(s + 1) % N]
            c, d = anillos[k + 1][(s + 1) % N], anillos[k + 1][s]
            sal += [tri(a, d, c), tri(a, c, b)]
    for s in range(N):
        sal.append(tri(anillos[-1][s], cima, anillos[-1][(s + 1) % N]))
    return sal


def sal(rng):
    """Un racimo de cubos, como la sal gema: uno grande y varios encima y al lado."""
    piezas = []
    g = rng.uniform(0.30, 0.36)
    piezas += caja((0, g, 0), (g, g, g), rot_y(rng.uniform(0, 1.5)))
    for _ in range(4):
        a = rng.uniform(0, 6.28)
        m = rng.uniform(0.14, 0.24)
        d = rng.uniform(0.25, 0.42)
        alto = rng.choice([m, m, g * 1.6])
        rot = rot_y(rng.uniform(0, 1.5)) @ rot_x(rng.uniform(-0.35, 0.35))
        piezas += caja((d * math.cos(a), alto, d * math.sin(a)), (m, m, m), rot)
    return piezas


def lingote(rng):
    """Una barra de fundicion: mas ancha abajo, con las esquinas matadas."""
    L, A, H = 0.5, rng.uniform(0.22, 0.25), rng.uniform(0.21, 0.25)
    k = rng.uniform(0.70, 0.78)       # lo que encoge arriba
    abajo = [(-L, 0, -A), (L, 0, -A), (L, 0, A), (-L, 0, A)]
    medio = [(-L, H * 0.25, -A), (L, H * 0.25, -A), (L, H * 0.25, A), (-L, H * 0.25, A)]
    arriba = [(-L * k, H, -A * k), (L * k, H, -A * k), (L * k, H, A * k), (-L * k, H, A * k)]
    hueco = [(-L * k * 0.82, H * 0.93, -A * k * 0.70), (L * k * 0.82, H * 0.93, -A * k * 0.70),
             (L * k * 0.82, H * 0.93, A * k * 0.70), (-L * k * 0.82, H * 0.93, A * k * 0.70)]
    sal_ = []
    for a, b in ((abajo, medio), (medio, arriba)):
        for i in range(4):
            j = (i + 1) % 4
            sal_ += [tri(a[i], b[i], b[j]), tri(a[i], b[j], a[j])]
    for i in range(4):                  # el labio y la cara de arriba, un poco hundida
        j = (i + 1) % 4
        sal_ += [tri(arriba[i], hueco[i], hueco[j]), tri(arriba[i], hueco[j], arriba[j])]
    sal_ += [tri(hueco[0], hueco[3], hueco[2]), tri(hueco[0], hueco[2], hueco[1])]
    sal_ += [tri(abajo[0], abajo[1], abajo[2]), tri(abajo[0], abajo[2], abajo[3])]
    return sal_


def frasco(rng):
    """Un frasco de vidrio con su corcho; lo de dentro es la materia."""
    N = 12
    panza = rng.uniform(0.30, 0.34)
    perfil = [(0.0, 0.0, MATERIA), (panza * 0.86, 0.0, MATERIA), (panza, 0.10, MATERIA), (panza, 0.46, MATERIA),
              (panza, 0.50, VIDRIO), (panza * 0.80, 0.64, VIDRIO), (0.13, 0.74, VIDRIO), (0.13, 0.86, VIDRIO),
              (0.16, 0.86, CORCHO), (0.15, 1.0, CORCHO), (0.0, 1.0, CORCHO)]
    sal_ = []
    for k in range(len(perfil) - 1):
        r0, y0, _ = perfil[k]
        r1, y1, parte = perfil[k + 1]
        for s in range(N):
            a0, a1 = s / N * 6.2832, (s + 1) / N * 6.2832
            p00 = (r0 * math.cos(a0), y0, r0 * math.sin(a0))
            p01 = (r0 * math.cos(a1), y0, r0 * math.sin(a1))
            p10 = (r1 * math.cos(a0), y1, r1 * math.sin(a0))
            p11 = (r1 * math.cos(a1), y1, r1 * math.sin(a1))
            if r0 > 1e-6:
                sal_.append(tri(p00, p10, p11, parte))
            if r1 > 1e-6:
                sal_.append(tri(p00, p11, p01, parte))
    return sal_


HECHURAS = {
    'POLVO': polvo,
    'SAL': sal,
    'ROCA': lambda rng: canto(rng, 0.20, 0.72, (1.0, rng.uniform(0.75, 0.95))),
    'LINGOTE': lingote,
    'PEPITA': lambda rng: canto(rng, 0.14, 0.86),
    'FRASCO': frasco,
}


def acabar(tris):
    """Lo encaja en x,z de -0,5 a 0,5 con la base en 0, orienta las caras hacia
    fuera y le pone a cada una su luz (0..1)."""
    P = np.array([p for t in tris for p in t[:3]])
    mn, mx = P.min(axis=0), P.max(axis=0)
    ancho = max(mx[0] - mn[0], mx[2] - mn[2], 1e-9)
    centro = np.array([(mn[0] + mx[0]) / 2, mn[1], (mn[2] + mx[2]) / 2])
    medio = np.array([0.0, (mx[1] - mn[1]) / ancho * 0.5, 0.0])
    sal_ = []
    for a, b, c, parte in tris:
        a, b, c = (a - centro) / ancho, (b - centro) / ancho, (c - centro) / ancho
        n = np.cross(b - a, c - a)
        l = np.linalg.norm(n)
        if l < 1e-10:
            continue
        n = n / l
        if np.dot(n, (a + b + c) / 3 - medio) < 0:
            b, c = c, b
            n = -n
        luz = 0.58 + 0.42 * max(0.0, float(np.dot(n, LUZ)))
        sal_.append((a, b, c, luz, parte))
    return sal_


def de_glb(clase):
    sal_ = []
    for sufijo in ('', '_2', '_3'):
        ruta = os.path.join(GLBS, clase.lower() + sufijo + '.glb')
        if not os.path.exists(ruta):
            continue
        P, UV, T, im = PC.leer_glb(ruta)
        red = PC.reducir(P, UV, T, None, CARAS_GLB)
        tris = [tri(a, b, c) for a, b, c, _ in red]
        print('  %s: GLB de %d caras -> %d' % (os.path.basename(ruta), len(T), len(tris)))
        sal_.append(acabar(tris))
    return sal_


def main():
    lineas = ['#pragma once', '',
              '// GENERADO por tools/preparar_materia.py -- no editar a mano.',
              '// Los modelos 3D de las clases de materia de los items (ver MateriaItem.h):',
              '// la base en y = 0 y centrados, x,z en -0,5..0,5. Cada triangulo lleva su luz',
              '// (0..1) y su parte: 0 la materia (se pinta con la textura del item), 1 vidrio,',
              '// 2 corcho.',
              'namespace MateriaModelo {', '',
              'struct Tri { float p[9]; float luz; int parte; };',
              'struct Modelo { const Tri* tris; int n; float alto; };', '']
    tabla, magnific = [], []
    for clase in CLASES:
        modelos = de_glb(clase)
        magnific.append(1 if modelos else 0)
        if not modelos:
            for v in range(VARIANTES):
                rng = random.Random(7919 * CLASES.index(clase) + 31 * v + 3)
                modelos.append(acabar(HECHURAS[clase](rng)))
        nombres = []
        for v, tris in enumerate(modelos):
            nombre = 'M_%s_%d' % (clase, v)
            alto = max(max(a[1], b[1], c[1]) for a, b, c, _, _ in tris)
            lineas.append('static const Tri %s[] = {' % nombre)
            for a, b, c, luz, parte in tris:
                nums = ', '.join('%.4ff' % x for x in (*a, *b, *c))
                lineas.append('    { { %s }, %.3ff, %d },' % (nums, luz, parte))
            lineas.append('};')
            nombres.append((nombre, len(tris), alto))
            print('%-8s variante %d: %d triangulos, alto %.2f' % (clase, v, len(tris), alto))
        tabla.append(nombres)
    lineas.append('')
    lineas.append('constexpr int CLASES = %d;' % len(CLASES))
    lineas.append('// 1 = el modelo de esa clase viene de un GLB (Magnific); 0 = hecho por el script.')
    lineas.append('static const int DE_MAGNIFIC[CLASES] = { %s };' % ', '.join(str(x) for x in magnific))
    lineas.append('inline Modelo modelo(int clase, int variante) {')
    lineas.append('    if (variante < 0) variante = -variante;')
    lineas.append('    switch (clase) {')
    for i, nombres in enumerate(tabla):
        lineas.append('        case %d: {' % i)
        lineas.append('            static const Modelo M[] = { %s };' % ', '.join(
            '{ %s, %d, %.4ff }' % n for n in nombres))
        lineas.append('            return M[variante %% %d];' % len(nombres))
        lineas.append('        }')
    lineas.append('        default: return { nullptr, 0, 0.0f };')
    lineas.append('    }')
    lineas.append('}')
    lineas.append('')
    lineas.append('} // namespace MateriaModelo')
    with open(SALIDA, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lineas) + '\n')
    print('escrito', os.path.normpath(SALIDA))
    return 0


if __name__ == '__main__':
    sys.exit(main())
