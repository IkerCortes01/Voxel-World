# Genera jugar/texturas/atlas.png: las texturas del juego reducidas a 64 px
# en una rejilla de 8x8, para la version web / movil.
#
# Las texturas originales son de 256 px (~150 KB cada una). En un telefono
# bajar 35 de ellas son ~5 MB y 9 MB de VRAM; el atlas pesa una fraccion y
# el juego lo parte en capas de una TEXTURE_2D_ARRAY (sin sangrado entre
# celdas al hacer mipmaps).
#
# El ORDEN de esta lista es el indice de capa que usa jugar/js/bloques.js.
# Si se cambia aqui, se cambia alli.
#
# Uso:  powershell -ExecutionPolicy Bypass -File tools\generar_atlas_movil.ps1

Add-Type -AssemblyName System.Drawing
$raiz = Split-Path -Parent $PSScriptRoot
$tex  = Join-Path $raiz "resourcepacks\Textures"
$sal  = Join-Path $raiz "jugar\texturas\atlas.png"
$T = 64; $COLS = 8; $FILAS = 8

$capas = @(
  "Blocks\Bloque de pasto up.png",            # 0  pasto arriba
  "Blocks\Bloque de pasto.png",               # 1  pasto lado
  "Blocks\Bloque de Tierra.png",              # 2  tierra
  "Blocks\Piedra.png",                        # 3  piedra
  "Blocks\Arena.png",                         # 4  arena
  "Blocks\Agua.gif",                          # 5  agua (primer cuadro)
  "Blocks\Tronco de Pino corteza.png",        # 6
  "Blocks\Tronco de Pino por dentro.png",     # 7
  "Blocks\Hojas de Pino.png",                 # 8
  "Blocks\Troco de Encino Corteza.png",       # 9
  "Blocks\Tronco de Encino por dentro.png",   # 10
  "Blocks\Hojas de Encino.png",               # 11
  "Blocks\Tronco de Oyame Corteza.png",       # 12
  "Blocks\Tronco de Oyame por dentro.png",    # 13
  "Blocks\Hojas de Oyame.png",                # 14
  "Blocks\Tablones de Madera de Pino.png",    # 15
  "Blocks\Tablones de Madera de Encino.png",  # 16
  "Blocks\Tablones de Madera de Oyame.png",   # 17
  "Blocks\Piedra Labrada.png",                # 18
  "Blocks\Bloque de Arcilla.png",             # 19
  "Blocks\Piedra caliza.png",                 # 20
  "Blocks\Tierra arcillosa.png",              # 21
  "Blocks\Arena arcillosa.png",               # 22
  "Blocks\Grava.png",                         # 23
  "Blocks\nieve.png",                         # 24
  "Blocks\Pasto corto.png",                   # 25 cruz
  "Blocks\Penca de nopal de castilla.png",    # 26 cruz
  "Blocks\Penca de Maguey.png",               # 27 cruz
  "Items\Cempasuchil.png",                    # 28 cruz
  "Items\Dalia.png",                          # 29 cruz
  "Items\Nochebuena.png",                     # 30 cruz
  "Items\Cosmos.png",                         # 31 cruz
  "Blocks\Techo de Hojas.png",                # 32
  "Blocks\Biznaga.png",                       # 33 cruz
  "Blocks\Mineral de carbon 3D.png",          # 34
  "Blocks\Maguey de Tequilana azulado.png",   # 35 cruz
  "Blocks\Hojas de Pino de las alturas.png",  # 36
  "Blocks\Tronco de Pinus montezumae corteza.png",   # 37
  "Blocks\Tronco de Pinus montezumae por dentro.png" # 38
)

$atlas = New-Object System.Drawing.Bitmap ($T * $COLS), ($T * $FILAS), ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($atlas)
$g.Clear([System.Drawing.Color]::Transparent)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.PixelOffsetMode   = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
$g.CompositingMode   = [System.Drawing.Drawing2D.CompositingMode]::SourceCopy

for ($i = 0; $i -lt $capas.Count; $i++) {
  $ruta = Join-Path $tex $capas[$i]
  if (-not (Test-Path -LiteralPath $ruta)) { throw "Falta la textura: $ruta" }
  $img = [System.Drawing.Image]::FromFile($ruta)
  $x = ($i % $COLS) * $T; $y = [Math]::Floor($i / $COLS) * $T
  # Las de 16 px se escalan sin suavizar: son pixel art.
  if ($img.Width -le 32) { $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor }
  else { $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic }
  $g.DrawImage($img, (New-Object System.Drawing.Rectangle $x, $y, $T, $T))
  $img.Dispose()
}
$g.Dispose()
New-Item -ItemType Directory -Force (Split-Path $sal) | Out-Null
$atlas.Save($sal, [System.Drawing.Imaging.ImageFormat]::Png)
$atlas.Dispose()

# Iconos de la app instalable (Android pide 192 y 512).
$icono = [System.Drawing.Image]::FromFile((Join-Path $raiz "icono.png"))
foreach ($n in 192, 512) {
  $b = New-Object System.Drawing.Bitmap $n, $n
  $gi = [System.Drawing.Graphics]::FromImage($b)
  $gi.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
  $gi.DrawImage($icono, 0, 0, $n, $n); $gi.Dispose()
  $b.Save((Join-Path $raiz "jugar\texturas\icono-$n.png"), [System.Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
}
$icono.Dispose()
"Atlas: $sal ($((Get-Item $sal).Length) bytes, $($capas.Count) capas)"
