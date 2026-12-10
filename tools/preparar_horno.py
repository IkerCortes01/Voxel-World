"""Las imagenes de lo que sale del horno, hechas a partir de las que hay.

PEDIDO: "anade el horno [...] y tu crearas 50 tipos de combinaciones de
metales, piedra, polvos, bloques".

Del horno salen nueve cosas nuevas y solo una tiene imagen propia (el lingote
de cobre). Las demas se hacen aqui:

  - los LINGOTES de zinc, laton, hierro y acero, y el LADRILLO cocido: el
    lingote de cobre con otro color (mismo relieve y brillo);
  - los POLVOS (cal, ceniza y mortero): el polvo de tierra con otro color.

El lingote de cobre original (1774 px) se guarda en _hd_original y el juego usa
una copia de 256 px, como el resto de items.

No toca ninguna imagen ya hecha: para rehacer una, se borra y se vuelve a
correr.
"""
import os
import shutil
import sys

from PIL import Image

TEX = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resourcepacks', 'Textures')
ITEMS = os.path.join(TEX, 'Items')
HD = os.path.join(TEX, '_hd_original', 'Items')
LADO = 256

# nombre: (color en lo oscuro, color en lo claro)
LINGOTES = {
    'Lingote de zinc.png':   ((58, 66, 78), (206, 216, 226)),
    'Lingote de laton.png':  ((96, 66, 14), (255, 224, 120)),
    'Lingote de hierro.png': ((30, 29, 31), (150, 148, 152)),
    'Lingote de acero.png':  ((62, 72, 88), (236, 242, 250)),
    'Ladrillo cocido.png':   ((112, 52, 34), (196, 112, 78)),
}
POLVOS = {
    'Cal.png':     ((150, 150, 142), (252, 252, 246)),
    'Ceniza.png':  ((52, 52, 55), (176, 176, 180)),
    'Mortero.png': ((104, 96, 86), (214, 204, 188)),
}


def recolorear(im, oscuro, claro):
    """La misma figura y el mismo relieve, con otro color."""
    im = im.convert('RGBA')
    gris = im.convert('L')
    pg, pa = gris.load(), im.getchannel('A').load()
    vals = sorted(pg[x, y] for y in range(im.height) for x in range(im.width) if pa[x, y] > 128)
    lo, hi = vals[len(vals) // 50], vals[-1 - len(vals) // 50]
    sal = im.copy()
    ps = sal.load()
    for y in range(im.height):
        for x in range(im.width):
            a = pa[x, y]
            if not a:
                continue
            t = min(1.0, max(0.0, (pg[x, y] - lo) / float(max(1, hi - lo))))
            ps[x, y] = tuple(int(oscuro[i] + (claro[i] - oscuro[i]) * t) for i in range(3)) + (a,)
    return sal


def main():
    cobre = os.path.join(ITEMS, 'Lingote de cobre.png')
    if not os.path.exists(cobre):
        print('FALTA', cobre)
        return 1
    im = Image.open(cobre).convert('RGBA')
    if im.width > LADO:
        os.makedirs(HD, exist_ok=True)
        if not os.path.exists(os.path.join(HD, 'Lingote de cobre.png')):
            shutil.copyfile(cobre, os.path.join(HD, 'Lingote de cobre.png'))
        # En un cuadro, centrado: los iconos del juego son cuadrados.
        im.thumbnail((LADO, LADO), Image.LANCZOS)
        cuadro = Image.new('RGBA', (LADO, LADO), (0, 0, 0, 0))
        cuadro.paste(im, ((LADO - im.width) // 2, (LADO - im.height) // 2))
        cuadro.save(cobre, optimize=True)
        im = cuadro
        print('reducido Lingote de cobre.png')
    for nombre, (oscuro, claro) in LINGOTES.items():
        ruta = os.path.join(ITEMS, nombre)
        if not os.path.exists(ruta):
            recolorear(im, oscuro, claro).save(ruta, optimize=True)
            print('hecho', nombre)
    polvo = Image.open(os.path.join(ITEMS, 'Polvo de Tierra.png')).convert('RGBA')
    for nombre, (oscuro, claro) in POLVOS.items():
        ruta = os.path.join(ITEMS, nombre)
        if not os.path.exists(ruta):
            recolorear(polvo, oscuro, claro).save(ruta, optimize=True)
            print('hecho', nombre)
    return 0


if __name__ == '__main__':
    sys.exit(main())
