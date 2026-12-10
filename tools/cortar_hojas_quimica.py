"""Corta las hojas de minerales (hechas con ChatGPT) en una imagen por elemento.

Cada hoja es una rejilla de 4 x 3 sobre fondo magenta. De tools/quimica_hojas/
quimica_hoja_<N>.png saca tools/quimica_bases/<Simbolo>.png (256 px, con el
fondo quitado), que es lo que usa tools/preparar_quimica.py como imagen base
del elemento y de todos sus compuestos.

    python tools/cortar_hojas_quimica.py
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

AQUI = os.path.dirname(os.path.abspath(__file__))
HOJAS = os.path.join(AQUI, 'quimica_hojas')
BASES = os.path.join(AQUI, 'quimica_bases')

ORDEN = {
    1: ['Li', 'Be', 'B', 'C', 'Na', 'Mg', 'Al', 'Si', 'P', 'S', 'K', 'Ca'],
    2: ['Sc', 'Ti', 'V', 'Cr', 'Mn', 'Fe', 'Co', 'Ni', 'Cu', 'Zn', 'Ga', 'Ge'],
    3: ['As', 'Se', 'Rb', 'Sr', 'Y', 'Zr', 'Nb', 'Mo', 'Ru', 'Rh', 'Pd', 'Ag'],
    4: ['Cd', 'In', 'Sn', 'Sb', 'Te', 'I', 'Cs', 'Ba', 'La', 'Ce', 'Pr', 'Nd'],
    5: ['Sm', 'Eu', 'Gd', 'Tb', 'Dy', 'Ho', 'Er', 'Tm', 'Yb', 'Lu', 'Hf', 'Ta'],
    6: ['W', 'Re', 'Os', 'Ir', 'Pt', 'Au', 'Hg', 'Tl', 'Pb', 'Bi', 'Po', 'At'],
    7: ['Fr', 'Ra', 'Ac', 'Th', 'Pa', 'U', 'N', 'F', 'Cl', 'Br', 'H', 'O'],
}


def sin_fondo(celda):
    a = np.asarray(celda.convert('RGB')).astype(np.float32)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    # Lo magenta que es cada pixel: mucho rojo y azul, poco verde.
    mag = np.minimum(r, b) - g
    alfa = np.clip((150.0 - mag) / 70.0, 0.0, 1.0)
    # El borde se queda con un halo rosa: se le baja el rojo y el azul hasta el verde.
    borde = (alfa < 1.0) | (mag > 40.0)
    tope = g + 40.0
    r = np.where(borde, np.minimum(r, tope), r)
    b = np.where(borde, np.minimum(b, tope), b)
    im = Image.fromarray(np.dstack([r, g, b, alfa * 255.0]).astype(np.uint8), 'RGBA')
    # Un pixel menos de borde, que es donde queda el rosa.
    alfa_im = im.getchannel('A').filter(ImageFilter.MinFilter(3))
    im.putalpha(alfa_im)
    return im


def main():
    os.makedirs(BASES, exist_ok=True)
    hechas = 0
    for n, simbolos in ORDEN.items():
        ruta = os.path.join(HOJAS, 'quimica_hoja_%d.png' % n)
        if not os.path.exists(ruta):
            print('falta', ruta)
            continue
        hoja = Image.open(ruta).convert('RGB')
        cw, ch = hoja.width / 4.0, hoja.height / 3.0
        for k, sim in enumerate(simbolos):
            c, f = k % 4, k // 4
            celda = hoja.crop((int(c * cw), int(f * ch), int((c + 1) * cw), int((f + 1) * ch)))
            im = sin_fondo(celda)
            caja = im.getchannel('A').point(lambda v: 255 if v > 128 else 0).getbbox()
            if caja:
                im = im.crop(caja)
            im.thumbnail((256, 256), Image.LANCZOS)
            im.save(os.path.join(BASES, sim + '.png'), optimize=True)
            hechas += 1
    print('%d imagenes base en %s' % (hechas, BASES))
    return 0


if __name__ == '__main__':
    sys.exit(main())
