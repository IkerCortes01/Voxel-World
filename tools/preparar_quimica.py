"""Hace los iconos de los 5000 items y bloques de la quimica (src/Quimica.h).

PEDIDO: "crea 5000 items y bloques [...] para cada metal y combinaciones de
ellos", con una imagen base por elemento y el resto derivado de ellas.

COMO SE USA
    1. La lista sale del propio juego (asi no hay dos tablas que mantener):
         set VOXEL_QUIMICA_TSV=build/quimica/lista.tsv
         build/bin/Release/voxel_tests.exe -tc="Quimica*"
    2. python tools/preparar_quimica.py

QUE HACE
    * resourcepacks/Textures/Quimica/q<N>.png  (64 px): el icono de cada uno.
        - mineral: una piedra (de las imagenes de mineral que ya hay, o la
          imagen base del elemento si esta en tools/quimica_bases/<Simbolo>.png)
          tenida del color del compuesto, con vetas del color del metal;
        - lingote, polvo, pepita: la forma de los que ya hay, tenida;
        - los gases: un frasco;
        - bloque: un cubo con la textura con que se ve colocado.
    * resourcepacks/Textures/Blocks/Quimica {metal,roca,cristal,terron}.png:
      las cuatro texturas grises que comparten los bloques (el juego las tine).

Las imagenes base por elemento son opcionales: sin ellas se usa una de las
piedras de siempre. Poner una y volver a correr rehace ese elemento y todos sus
compuestos.
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
TEX = os.path.join(RAIZ, 'resourcepacks', 'Textures')
SALIDA = os.path.join(TEX, 'Quimica')
BASES = os.path.join(RAIZ, 'tools', 'quimica_bases')
LISTA = os.path.join(RAIZ, 'build', 'quimica', 'lista.tsv')
LADO = 64

ELEMENTO, COMPUESTO, ALEACION, PROPIA, NATURAL = 0, 1, 2, 4, 5
MINERAL, PURO, POLVO, PEPITA, BLOQUE = 0, 1, 2, 3, 4
METAL, METALOIDE, NO_METAL, GAS = 0, 1, 2, 3


def abrir(ruta):
    """RGBA en 64 px, centrada, con el alfa duro (los PNG traen halo)."""
    im = Image.open(ruta).convert('RGBA')
    a = im.getchannel('A').point(lambda v: 255 if v > 128 else 0)
    caja = a.getbbox()
    if caja:
        im.putalpha(a)
        im = im.crop(caja)
    im.thumbnail((LADO - 4, LADO - 4), Image.LANCZOS)
    lienzo = Image.new('RGBA', (LADO, LADO), (0, 0, 0, 0))
    lienzo.paste(im, ((LADO - im.width) // 2, (LADO - im.height) // 2))
    return lienzo


def plantilla(ruta):
    """De una imagen: su luz (media 1 en lo visible), su saturacion y su alfa."""
    im = np.asarray(abrir(ruta)).astype(np.float32) / 255.0
    rgb, alfa = im[..., :3], im[..., 3]
    luz = rgb @ np.array([0.299, 0.587, 0.114], dtype=np.float32)
    mx, mn = rgb.max(axis=2), rgb.min(axis=2)
    sat = np.where(mx > 1e-4, (mx - mn) / np.maximum(mx, 1e-4), 0.0)
    vis = alfa > 0.5
    media = float(luz[vis].mean()) if vis.any() else 1.0
    luz = luz / max(media, 1e-3)
    # La saturacion, estirada: las vetas son lo que mas color tiene.
    if vis.any():
        lo, hi = np.percentile(sat[vis], 55), np.percentile(sat[vis], 97)
        sat = np.clip((sat - lo) / max(hi - lo, 1e-3), 0.0, 1.0)
    return luz, sat, alfa


def tenir(pl, color, veta=None, brillo=1.0, metalico=False):
    luz, sat, alfa = pl
    c = np.array(color, dtype=np.float32) / 255.0
    base = np.broadcast_to(c, luz.shape + (3,)).copy()
    if veta is not None:
        v = np.array(veta, dtype=np.float32) / 255.0
        base = base * (1.0 - sat[..., None]) + v * sat[..., None]
    sombra = np.clip(0.30 + 0.72 * luz, 0.0, 1.6) * brillo
    rgb = base * sombra[..., None]
    # Los brillos: lo muy claro de la plantilla tira a blanco (mas en metal).
    luces = np.clip((luz - 1.25) / 0.6, 0.0, 1.0) * (0.75 if metalico else 0.35)
    rgb = rgb * (1.0 - luces[..., None]) + luces[..., None]
    out = np.dstack([np.clip(rgb, 0.0, 1.0), alfa])
    return Image.fromarray((out * 255.0 + 0.5).astype(np.uint8), 'RGBA')


def frasco(color, lleno):
    """Los gases: un frasco de vidrio con su color dentro."""
    S = 4
    im = Image.new('RGBA', (LADO * S, LADO * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    r, g, b = color
    cuerpo = (14 * S, 22 * S, 50 * S, 58 * S)
    d.rounded_rectangle(cuerpo, radius=9 * S, fill=(215, 230, 235, 150), outline=(70, 85, 95, 255), width=2 * S)
    d.rectangle((26 * S, 10 * S, 38 * S, 24 * S), fill=(215, 230, 235, 150), outline=(70, 85, 95, 255), width=2 * S)
    d.rectangle((24 * S, 5 * S, 40 * S, 11 * S), fill=(150, 105, 70, 255), outline=(80, 55, 35, 255), width=S)
    alto = 58 - int(lleno * 32)
    d.rounded_rectangle((17 * S, alto * S, 47 * S, 55 * S), radius=6 * S, fill=(r, g, b, 235))
    d.ellipse((19 * S, 27 * S, 25 * S, 45 * S), fill=(255, 255, 255, 110))
    return im.resize((LADO, LADO), Image.LANCZOS)


def cubo(textura, color):
    """Un bloque visto en esquina, con su textura tenida."""
    t = np.asarray(textura.convert('RGB').resize((32, 32), Image.LANCZOS)).astype(np.float32) / 255.0
    c = np.array(color, dtype=np.float32) / 255.0

    def cara(luz):
        return Image.fromarray((np.clip(t * c * luz, 0, 1) * 255).astype(np.uint8), 'RGB').convert('RGBA')

    im = Image.new('RGBA', (LADO, LADO), (0, 0, 0, 0))
    cx, w, h = LADO // 2, 27, 14       # medio ancho y medio alto del rombo de arriba
    y0 = 4
    arriba = [(cx, y0), (cx + w, y0 + h), (cx, y0 + 2 * h), (cx - w, y0 + h)]
    alto = LADO - 4 - (y0 + 2 * h)
    izq = [(cx - w, y0 + h), (cx, y0 + 2 * h), (cx, y0 + 2 * h + alto), (cx - w, y0 + h + alto)]
    der = [(cx, y0 + 2 * h), (cx + w, y0 + h), (cx + w, y0 + h + alto), (cx, y0 + 2 * h + alto)]
    for poli, luz in ((arriba, 1.12), (izq, 0.78), (der, 0.58)):
        src = cara(luz)
        (x0, y0q), (x1, y1q), (x2, y2q), (x3, y3q) = poli
        # Afin: de (0,0),(32,0),(0,32) de la textura a tres esquinas de la cara.
        a = np.array([[x0, y0q, 1, 0, 0, 0], [0, 0, 0, x0, y0q, 1],
                      [x1, y1q, 1, 0, 0, 0], [0, 0, 0, x1, y1q, 1],
                      [x3, y3q, 1, 0, 0, 0], [0, 0, 0, x3, y3q, 1]], dtype=np.float64)
        bvec = np.array([0, 0, 32, 0, 0, 32], dtype=np.float64)
        coef = np.linalg.solve(a, bvec)
        capa = src.transform((LADO, LADO), Image.AFFINE, tuple(coef), Image.BILINEAR)
        mascara = Image.new('L', (LADO, LADO), 0)
        ImageDraw.Draw(mascara).polygon(poli, fill=255)
        im.paste(capa, (0, 0), mascara)
    return im


def gris(ruta, media=0.82, contraste=1.0, lado=128):
    im = Image.open(ruta).convert('L').resize((lado, lado), Image.LANCZOS)
    a = np.asarray(im).astype(np.float32) / 255.0
    a = (a - a.mean()) * contraste + media
    return Image.fromarray((np.clip(a, 0.25, 1.0) * 255).astype(np.uint8), 'L').convert('RGB')


def textura_metal(lado=128):
    rng = np.random.default_rng(7)
    a = np.full((lado, lado), 0.84, dtype=np.float32)
    a += rng.normal(0, 0.035, (lado, 1)).astype(np.float32)                 # cepillado
    a += rng.normal(0, 0.012, (lado, lado)).astype(np.float32)
    b = 10
    a[:b, :] += 0.10
    a[:, :b] += 0.06
    a[-b:, :] -= 0.16
    a[:, -b:] -= 0.10
    a[b + 4:b + 6, b + 4:-b - 4] -= 0.07
    a[-b - 6:-b - 4, b + 4:-b - 4] += 0.05
    return Image.fromarray((np.clip(a, 0.3, 1.0) * 255).astype(np.uint8), 'L').convert('RGB')


def main():
    if not os.path.exists(LISTA):
        print('Falta', LISTA, '(ver la cabecera de este script)')
        return 1
    os.makedirs(SALIDA, exist_ok=True)
    I, B = os.path.join(TEX, 'Items'), os.path.join(TEX, 'Blocks')
    HD = os.path.join(TEX, '_hd_original', 'Items')

    def mejor(nombre):
        hd = os.path.join(HD, nombre)
        return hd if os.path.exists(hd) else os.path.join(I, nombre)

    # Las cuatro texturas grises de los bloques.
    tex = {
        'Quimica roca.png': gris(os.path.join(B, 'Piedra.png'), 0.80, 1.1),
        'Quimica cristal.png': gris(os.path.join(B, 'Cristal Smithsonita.png'), 0.82, 1.2),
        'Quimica terron.png': gris(os.path.join(B, 'Bloque de Arcilla.png'), 0.84, 1.0),
        'Quimica metal.png': textura_metal(),
    }
    for nombre, im in tex.items():
        im.save(os.path.join(B, nombre), optimize=True)

    piedras = [plantilla(mejor(n)) for n in (
        'Mineral de Hierro.png', 'Mineral de Cobalto.png', 'Mineral de Cromo.png', 'Mineral de Escandio.png',
        'Mineral de Manganeso.png', 'Mineral de Niquel.png', 'Mineral de Titanio.png', 'Mineral de Vanadio.png',
        'Mineral de Zink.png', 'cobre crudo.png')]
    cristal = plantilla(mejor('Smithsonita.png'))
    lingote = plantilla(mejor('Lingote de hierro.png'))
    pepita = plantilla(mejor('Pepita de cobre.png'))
    polvo = plantilla(mejor('Cal.png'))
    ROCA = (112, 98, 86)

    propias = {}
    if os.path.isdir(BASES):
        for f in os.listdir(BASES):
            if f.lower().endswith('.png'):
                propias[os.path.splitext(f)[0]] = os.path.join(BASES, f)
    pl_propia = {s: plantilla(r) for s, r in propias.items()}
    # Los minerales naturales con imagen propia (hechas con ChatGPT y cortadas
    # por tools/cortar_hojas_naturales.py): tools/quimica_bases/naturales/<NOMBRE>.png
    NAT = os.path.join(BASES, 'naturales')
    de_natural = {}
    if os.path.isdir(NAT):
        for f in os.listdir(NAT):
            if f.lower().endswith('.png'):
                de_natural[os.path.splitext(f)[0]] = os.path.join(NAT, f)
    nombre_natural = {}
    con_imagen = 0

    def guardar(im, idx):
        # En paleta: 21.000 iconos a todo color pesaban el triple.
        im.quantize(colors=64, method=2, dither=Image.Dither.NONE).save(os.path.join(SALIDA, 'q%d.png' % idx), optimize=True)

    hechos = 0
    for linea in open(LISTA, encoding='utf-8'):
        p = linea.rstrip('\n').split('\t')
        idx, clase, forma = int(p[0]), int(p[1]), int(p[2])
        color = (int(p[3]), int(p[4]), int(p[5]))
        sim = p[6]
        ecolor = (int(p[7]), int(p[8]), int(p[9]))
        tipo, otro, textura = int(p[10]), int(p[11]), p[12]
        semilla = sum(ord(ch) for ch in sim) * 7 + (otro if otro >= 0 else 0)
        piedra = pl_propia.get(sim) or piedras[semilla % len(piedras)]

        hidrato = len(p) > 14 and p[14] == '1'
        if clase == NATURAL and forma == MINERAL:
            nombre_natural[otro] = p[13]
        if forma == BLOQUE:
            im = cubo(tex[textura], color)
        elif clase == NATURAL:
            propia_n = de_natural.get(nombre_natural.get(otro, ''))
            if forma == POLVO:
                im = tenir(polvo, color, brillo=1.05)
            elif propia_n:
                im = abrir(propia_n)
                con_imagen += 1
            elif textura == 'Quimica cristal.png':
                im = tenir(cristal, color, brillo=1.1)
            elif textura == 'Quimica metal.png':
                claro = tuple(min(255, int(v * 1.35) + 25) for v in color)
                im = tenir(piedras[(semilla + otro) % len(piedras)], color, veta=claro, brillo=1.1, metalico=True)
            else:
                im = tenir(piedras[(semilla + otro) % len(piedras)], color, veta=ecolor, brillo=1.05)
        elif clase == COMPUESTO and hidrato:
            im = tenir(cristal, color, brillo=1.15)
        elif clase == ALEACION or clase == PROPIA:
            im = tenir(lingote, color, brillo=1.05, metalico=True)
        elif clase == COMPUESTO:
            if forma == MINERAL:
                salina = textura == 'Quimica cristal.png'
                im = tenir(cristal if salina and sim not in pl_propia else piedra, color, veta=ecolor, brillo=1.05)
            else:
                im = tenir(polvo, color, brillo=1.05)
        elif forma == MINERAL and sim in propias:
            im = abrir(propias[sim])
        else:
            if tipo == GAS:
                im = frasco(color, 0.9 if forma == PURO else 0.45) if forma != PEPITA and forma != MINERAL \
                    else tenir(cristal, color, brillo=1.15)
            elif forma == MINERAL:
                if sim in propias:
                    im = abrir(propias[sim])
                else:
                    im = tenir(piedra, ROCA, veta=color, brillo=1.0)
            elif forma == PURO:
                im = tenir(lingote, color, brillo=1.05, metalico=True) if tipo == METAL \
                    else tenir(cristal, color, brillo=1.1)
            elif forma == POLVO:
                im = tenir(polvo, color, brillo=1.05)
            else:
                im = tenir(pepita if tipo == METAL else cristal, color, brillo=1.1, metalico=tipo == METAL)
        guardar(im, idx)
        hechos += 1
    print('%d iconos en %s (%d elementos y %d minerales naturales con imagen propia)' % (hechos, SALIDA, len(propias), con_imagen))
    return 0


if __name__ == '__main__':
    sys.exit(main())
