"""Dibuja la imagen de la hoz (resourcepacks/Textures/Items/Hoz.png).

La hoz era el unico item que se lleva en la mano sin imagen propia: usaba la del
palo, asi que en la mano, tirada y en el inventario se veia como un palo. Con su
PNG el juego le levanta su modelo 3D como a las demas herramientas.

    python tools/preparar_hoz.py
"""
import math
import os

from PIL import Image, ImageDraw

SALIDA = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'resourcepacks', 'Textures', 'Items', 'Hoz.png')
S = 4            # se dibuja a 4x y se reduce: bordes limpios
L = 256 * S


def main():
    im = Image.new('RGBA', (L, L), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    # El mango: de abajo a la izquierda hacia el centro, como las demas herramientas.
    x0, y0, x1, y1 = 40 * S, 226 * S, 132 * S, 126 * S
    d.line((x0, y0, x1, y1), fill=(58, 38, 22, 255), width=30 * S)          # contorno
    d.line((x0, y0, x1, y1), fill=(134, 92, 52, 255), width=22 * S)
    d.line((x0 - 3 * S, y0 - 4 * S, x1 - 3 * S, y1 - 4 * S), fill=(170, 124, 76, 255), width=6 * S)   # brillo
    for k in range(4):                                                        # el amarre de ixtle
        t = 0.80 + 0.045 * k
        cx, cy = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
        d.line((cx - 13 * S, cy - 12 * S, cx + 13 * S, cy + 12 * S), fill=(214, 198, 150, 255), width=5 * S)
    # La hoja: una media luna de piedra que sale del final del mango.
    cx, cy, r_fuera, r_dentro = 181 * S, 77 * S, 70 * S, 44 * S
    fuera, dentro = [], []
    for i in range(0, 61):
        a = math.radians(128 + i * 3.3)          # de la base a la punta
        ancho = 1.0 - 0.75 * (i / 60.0) ** 1.6  # se afila hacia la punta
        rf = r_fuera
        rd = r_fuera - (r_fuera - r_dentro) * ancho
        fuera.append((cx + rf * math.cos(a), cy + rf * math.sin(a)))
        dentro.append((cx + rd * math.cos(a), cy + rd * math.sin(a)))
    hoja = fuera + dentro[::-1]
    d.polygon(hoja, fill=(52, 54, 60, 255))
    # Por dentro, mas clara, dejando el contorno oscuro.
    fuera2 = [(cx + (r_fuera - 4 * S) * math.cos(math.radians(128 + i * 3.3)),
               cy + (r_fuera - 4 * S) * math.sin(math.radians(128 + i * 3.3))) for i in range(2, 58)]
    dentro2 = []
    for i in range(2, 58):
        a = math.radians(128 + i * 3.3)
        ancho = 1.0 - 0.75 * (i / 60.0) ** 1.6
        rd = r_fuera - (r_fuera - r_dentro) * ancho + 4 * S
        dentro2.append((cx + rd * math.cos(a), cy + rd * math.sin(a)))
    d.polygon(fuera2 + dentro2[::-1], fill=(128, 132, 140, 255))
    # El filo (el borde de dentro), claro.
    d.line(dentro2, fill=(204, 208, 214, 255), width=4 * S)
    im = im.resize((256, 256), Image.LANCZOS)
    alfa = im.getchannel('A').point(lambda v: 255 if v > 110 else 0)
    im.putalpha(alfa)
    im.save(SALIDA, optimize=True)
    print('hecha', SALIDA)


if __name__ == '__main__':
    main()
