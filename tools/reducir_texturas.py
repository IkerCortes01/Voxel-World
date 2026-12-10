"""Deja las imagenes de items y de bloques al tamano que usa el juego.

PEDIDO: "arregla que va demasiado lento el menu principal y muy lagueado".

MEDIDO (arranque.log y log.txt): al arrancar, con el menu ya abierto, el juego
carga los iconos de todos los items de una vez, y eso tardaba de 12 a 25
segundos de pantalla congelada. La causa: 32 imagenes de item de 1536x1024
(81 MB de PNG entre todas) que hay que descomprimir enteras para ensenarlas en
una casilla de 50 pixeles o en un item de un palmo.

Este script las reduce a 256 px de lado mayor (conservando la proporcion y la
transparencia) y guarda la original, intacta, en Textures/_hd_original/. Los
bloques, igual: su textura en el juego es de 256x256.

No toca lo que ya mide 256 o menos. Se puede volver a correr cuando se anadan
imagenes nuevas:

    python tools/reducir_texturas.py
"""
import os
import shutil
import sys

from PIL import Image

TEX = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resourcepacks', 'Textures')
LADO = 256


def reducir(carpeta):
    origen = os.path.join(TEX, carpeta)
    hd = os.path.join(TEX, '_hd_original', carpeta)
    hechas, ahorro = 0, 0
    for nombre in sorted(os.listdir(origen)):
        ruta = os.path.join(origen, nombre)
        if not os.path.isfile(ruta) or not nombre.lower().endswith(('.png', '.jpg', '.jpeg')):
            continue
        try:
            im = Image.open(ruta)
            im.load()
        except Exception:
            continue
        if max(im.size) <= LADO:
            continue
        os.makedirs(hd, exist_ok=True)
        guardada = os.path.join(hd, nombre)
        if not os.path.exists(guardada):
            shutil.copyfile(ruta, guardada)
        antes = os.path.getsize(ruta)
        if nombre.lower().endswith('.png'):
            chica = im.convert('RGBA') if im.mode in ('RGBA', 'LA', 'P') else im.convert('RGB')
            chica.thumbnail((LADO, LADO), Image.LANCZOS)
            chica.save(ruta, optimize=True)
        else:
            chica = im.convert('RGB')
            chica.thumbnail((LADO, LADO), Image.LANCZOS)
            chica.save(ruta, quality=92)
        hechas += 1
        ahorro += antes - os.path.getsize(ruta)
    print('%-7s %3d imagenes reducidas, %.1f MB menos' % (carpeta, hechas, ahorro / 1e6))


def main():
    reducir('Items')
    reducir('Blocks')
    return 0


if __name__ == '__main__':
    sys.exit(main())
