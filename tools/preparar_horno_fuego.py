"""Hace la tira animada del horno encendido a partir del GIF de ChatGPT.

    python tools/preparar_horno_fuego.py

De tools/horno_fuego/horno_fuego_2.gif (16 cuadros, hecho con ChatGPT a partir
de la textura del horno) saca resourcepacks/Textures/Blocks/Horno encendido-sprite.png:
8 cuadros de 256 px uno al lado del otro, que es lo que lee el juego
(TextureManager::loadHornoAnimation).
"""
import os
from PIL import Image

AQUI = os.path.dirname(os.path.abspath(__file__))
GIF = os.path.join(AQUI, 'horno_fuego', 'horno_fuego_2.gif')
SALIDA = os.path.join(AQUI, '..', 'resourcepacks', 'Textures', 'Blocks', 'Horno encendido-sprite.png')
CUADROS, LADO = 8, 256

im = Image.open(GIF)
paso = im.n_frames // CUADROS
tira = Image.new('RGBA', (LADO * CUADROS, LADO))
for k in range(CUADROS):
    im.seek(k * paso)
    tira.paste(im.convert('RGBA').resize((LADO, LADO), Image.LANCZOS), (k * LADO, 0))
tira.save(SALIDA, optimize=True)
print('hecha', SALIDA, tira.size, 'de', im.n_frames, 'cuadros')
