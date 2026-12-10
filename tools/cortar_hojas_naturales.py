"""Corta las hojas de MINERALES NATURALES (hechas con ChatGPT) en una imagen por mineral.

Cada hoja es una rejilla de 4 x 4 sobre fondo magenta, en el orden de
tools/quimica_hojas/naturales_orden.json (que sale de src/QuimicaTablas.h: 16
minerales por hoja, en el orden de la tabla). De
tools/quimica_hojas/naturales/naturales_hoja_<N>.png saca
tools/quimica_bases/naturales/<NOMBRE>.png (256 px, sin fondo), que es lo que
usa tools/preparar_quimica.py como icono del mineral.

    python tools/cortar_hojas_naturales.py
"""
import json
import os
import sys

from PIL import Image

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
from cortar_hojas_quimica import sin_fondo  # noqa: E402

HOJAS = os.path.join(AQUI, 'quimica_hojas', 'naturales')
ORDEN = os.path.join(AQUI, 'quimica_hojas', 'naturales_orden.json')
BASES = os.path.join(AQUI, 'quimica_bases', 'naturales')
LADO = 4


def main():
    os.makedirs(BASES, exist_ok=True)
    orden = json.load(open(ORDEN, encoding='utf-8'))
    hechas, faltan = 0, []
    for n, nombres in enumerate(orden, start=1):
        ruta = os.path.join(HOJAS, 'naturales_hoja_%d.png' % n)
        if not os.path.exists(ruta):
            faltan.append(n)
            continue
        hoja = Image.open(ruta).convert('RGB')
        cw, ch = hoja.width / float(LADO), hoja.height / float(LADO)
        for k, nombre in enumerate(nombres):
            c, f = k % LADO, k // LADO
            celda = hoja.crop((int(c * cw), int(f * ch), int((c + 1) * cw), int((f + 1) * ch)))
            im = sin_fondo(celda)
            caja = im.getchannel('A').point(lambda v: 255 if v > 128 else 0).getbbox()
            if not caja:
                print('vacia:', n, nombre)
                continue
            im = im.crop(caja)
            im.thumbnail((256, 256), Image.LANCZOS)
            im.save(os.path.join(BASES, nombre + '.png'), optimize=True)
            hechas += 1
    print('%d minerales con imagen en %s' % (hechas, BASES))
    if faltan:
        print('faltan las hojas', faltan)
    return 0


if __name__ == '__main__':
    sys.exit(main())
