"""Hace los iconos de las sustancias calculadas (src/Moleculas.h).

Son mas de cien millones y no puede haber un PNG por cada una: el juego elige
uno de estos 1.944 segun la FORMA (cristal, lingote, roca, frasco de liquido,
frasco de gas y los cuatro cubos de bloque) y el COLOR redondeado a 6 x 6 x 6.

    python tools/preparar_moleculas.py

Deja resourcepacks/Textures/Moleculas/<forma>_<color>.png (64 px, en paleta).
El numero del color es r6 * 36 + g6 * 6 + b6, igual que Mol::rutaDeIcono.
"""
import os
import sys

from PIL import Image

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
import preparar_quimica as pq  # noqa: E402

SALIDA = os.path.join(pq.TEX, 'Moleculas')


def main():
    os.makedirs(SALIDA, exist_ok=True)
    I, B = os.path.join(pq.TEX, 'Items'), os.path.join(pq.TEX, 'Blocks')
    HD = os.path.join(pq.TEX, '_hd_original', 'Items')

    def mejor(nombre):
        hd = os.path.join(HD, nombre)
        return hd if os.path.exists(hd) else os.path.join(I, nombre)

    cristal = pq.plantilla(mejor('Smithsonita.png'))
    lingote = pq.plantilla(mejor('Lingote de hierro.png'))
    roca = pq.plantilla(mejor('Mineral de Hierro.png'))
    cubos = {
        'cubometal': Image.open(os.path.join(B, 'Quimica metal.png')),
        'cubocristal': Image.open(os.path.join(B, 'Quimica cristal.png')),
        'cuboroca': Image.open(os.path.join(B, 'Quimica roca.png')),
        'cuboterron': Image.open(os.path.join(B, 'Quimica terron.png')),
    }
    hechos = 0
    for r6 in range(6):
        for g6 in range(6):
            for b6 in range(6):
                i = r6 * 36 + g6 * 6 + b6
                # El centro del cubo de color.
                color = tuple(int((v + 0.5) * 256 / 6) for v in (r6, g6, b6))
                formas = {
                    'cristal': pq.tenir(cristal, color, brillo=1.12),
                    'lingote': pq.tenir(lingote, color, brillo=1.05, metalico=True),
                    'roca': pq.tenir(roca, color, veta=tuple(min(255, int(v * 1.2) + 15) for v in color), brillo=1.05),
                    'liquido': pq.frasco(color, 0.9),
                    'gas': pq.frasco(tuple((v + 255 * 2) // 3 for v in color), 0.35),
                }
                for nombre, tex in cubos.items():
                    formas[nombre] = pq.cubo(tex, color)
                for nombre, im in formas.items():
                    im.quantize(colors=64, method=2, dither=Image.Dither.NONE).save(
                        os.path.join(SALIDA, '%s_%d.png' % (nombre, i)), optimize=True)
                    hechos += 1
    print('%d iconos en %s' % (hechos, SALIDA))
    return 0


if __name__ == '__main__':
    sys.exit(main())
